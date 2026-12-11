#include "commands_internal.h"
#include "error.h"
#include <windows.h>
#include <string>

namespace {

// Plafond de sortie : le resultat voyage dans un champ JSON et traverse un
// long-poll. Au-dela, on tronque au lieu de saturer la reponse.
constexpr std::size_t MaxOutputBytes = 64 * 1024;

// Un `cmd.exe` bloque (programme interactif, ping -t, commande qui attend une
// entree) ne doit pas figer l'agent : on tue le processus apres ce delai.
constexpr DWORD ProcessTimeoutMs = 30000;

std::wstring to_wide(const std::string& utf8) {
    if (utf8.empty()) {
        return std::wstring();
    }
    const int size = MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(),
        static_cast<int>(utf8.size()), nullptr, 0);
    if (size <= 0) {
        return std::wstring();
    }
    std::wstring wide(static_cast<std::size_t>(size), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), static_cast<int>(utf8.size()),
        &wide[0], size);
    return wide;
}

// cmd.exe ecrit dans la page de code OEM du systeme, pas en UTF-8. Sans cette
// conversion, tout chemin accentue revient illisible.
std::string oem_to_utf8(const std::string& raw) {
    if (raw.empty()) {
        return std::string();
    }
    const int wide_size = MultiByteToWideChar(CP_OEMCP, 0, raw.c_str(),
        static_cast<int>(raw.size()), nullptr, 0);
    if (wide_size <= 0) {
        return raw;
    }
    std::wstring wide(static_cast<std::size_t>(wide_size), L'\0');
    MultiByteToWideChar(CP_OEMCP, 0, raw.c_str(), static_cast<int>(raw.size()),
        &wide[0], wide_size);

    const int utf8_size = WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), wide_size,
        nullptr, 0, nullptr, nullptr);
    if (utf8_size <= 0) {
        return raw;
    }
    std::string utf8(static_cast<std::size_t>(utf8_size), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), wide_size,
        &utf8[0], utf8_size, nullptr, nullptr);
    return utf8;
}

// Job object : quand il est ferme, tous les processus qu'il contient sont tues.
// Sans lui, un `cmd /c start ...` laisse des petits-enfants orphelins.
HANDLE create_kill_on_close_job() {
    HANDLE job = CreateJobObjectW(nullptr, nullptr);
    if (!job) {
        return nullptr;
    }
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (!SetInformationJobObject(job, JobObjectExtendedLimitInformation,
            &limits, sizeof(limits))) {
        CloseHandle(job);
        return nullptr;
    }
    return job;
}

}  // namespace

namespace cmd {

std::string exec(Session& session, const std::string& args) {
    if (args.empty()) {
        return "usage : exec <commande>";
    }

    // ComSpec plutot qu'un chemin en dur : fonctionne sur un Windows deplace
    // et evite de dependre du PATH.
    wchar_t comspec[MAX_PATH] = {};
    if (GetEnvironmentVariableW(L"ComSpec", comspec, MAX_PATH) == 0) {
        return format_last_error("ComSpec introuvable");
    }

    const std::wstring command_line = L"\"" + std::wstring(comspec) +
        L"\" /d /s /c \"" + to_wide(args) + L"\"";
    if (command_line.empty()) {
        return "Erreur : conversion de la commande impossible.";
    }

    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;

    HANDLE read_end = nullptr;
    HANDLE write_end = nullptr;
    if (!CreatePipe(&read_end, &write_end, &sa, 0)) {
        return format_last_error("CreatePipe");
    }
    // Le cote lecture ne doit pas etre herite, sinon le fils garde une copie
    // du pipe et la lecture ne voit jamais la fin du flux.
    SetHandleInformation(read_end, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.hStdOutput = write_end;
    si.hStdError  = write_end;   // stderr fusionne : evite le deadlock du
                                 // second pipe qui se remplit sans lecteur
    si.hStdInput  = nullptr;

    // Le repertoire de la session, s'il existe encore.
    const std::wstring cwd = to_wide(session.cwd);
    const wchar_t* working_directory = nullptr;
    if (!cwd.empty() &&
        GetFileAttributesW(cwd.c_str()) != INVALID_FILE_ATTRIBUTES) {
        working_directory = cwd.c_str();
    }

    PROCESS_INFORMATION pi{};
    // CREATE_SUSPENDED pour affecter le processus au job avant qu'il ne
    // puisse lancer ses propres enfants.
    if (!CreateProcessW(nullptr, const_cast<wchar_t*>(command_line.c_str()),
            nullptr, nullptr, TRUE, CREATE_NO_WINDOW | CREATE_SUSPENDED,
            nullptr, working_directory, &si, &pi)) {
        const std::string error = format_last_error("CreateProcess");
        CloseHandle(read_end);
        CloseHandle(write_end);
        return error;
    }
    CloseHandle(write_end);   // sinon la lecture ne voit jamais la fin du flux

    HANDLE job = create_kill_on_close_job();
    if (job) {
        AssignProcessToJobObject(job, pi.hProcess);   // best-effort
    }
    ResumeThread(pi.hThread);

    std::string output;
    bool truncated = false;
    bool timed_out = false;
    const DWORD deadline = GetTickCount() + ProcessTimeoutMs;

    for (;;) {
        DWORD available = 0;
        if (PeekNamedPipe(read_end, nullptr, 0, nullptr, &available, nullptr) &&
            available > 0) {
            char buffer[4096];
            DWORD read = 0;
            if (ReadFile(read_end, buffer, sizeof(buffer), &read, nullptr) &&
                read > 0) {
                if (output.size() + read > MaxOutputBytes) {
                    output.append(buffer, MaxOutputBytes - output.size());
                    truncated = true;
                    break;
                }
                output.append(buffer, read);
                continue;
            }
        }

        if (WaitForSingleObject(pi.hProcess, 0) == WAIT_OBJECT_0) {
            // Le processus est fini : on vide ce qui reste dans le pipe.
            for (;;) {
                DWORD left = 0;
                if (!PeekNamedPipe(read_end, nullptr, 0, nullptr, &left, nullptr) ||
                    left == 0) {
                    break;
                }
                char buffer[4096];
                DWORD read = 0;
                if (!ReadFile(read_end, buffer, sizeof(buffer), &read, nullptr) ||
                    read == 0) {
                    break;
                }
                if (output.size() + read > MaxOutputBytes) {
                    output.append(buffer, MaxOutputBytes - output.size());
                    truncated = true;
                    break;
                }
                output.append(buffer, read);
            }
            break;
        }

        if (GetTickCount() > deadline) {
            timed_out = true;
            break;
        }
        Sleep(20);
    }

    DWORD exit_code = 0;
    if (timed_out) {
        TerminateProcess(pi.hProcess, 1);
        WaitForSingleObject(pi.hProcess, 2000);
        exit_code = 1;
    } else {
        GetExitCodeProcess(pi.hProcess, &exit_code);
    }

    CloseHandle(read_end);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    if (job) {
        CloseHandle(job);   // KILL_ON_JOB_CLOSE : tue les enfants restants
    }

    std::string result = "[exec] " + args + "\n";
    result += oem_to_utf8(output);
    if (output.empty()) {
        result += "(pas de sortie)";
    }
    if (!result.empty() && result.back() != '\n') {
        result += "\n";
    }
    if (truncated) {
        result += "[sortie tronquee a 64 Ko]\n";
    }
    if (timed_out) {
        result += "[delai depasse : processus termine]\n";
    }
    result += "[exit " + std::to_string(static_cast<unsigned long>(exit_code)) + "]";
    return result;
}

}  // namespace cmd
