#define _CRT_SECURE_NO_WARNINGS

#include "commands_internal.h"
#include "config.h"
#include "error.h"
#include "log.h"
#include <cstdio>
#include <cstring>
#include <string>
#include <windows.h>

namespace {

// "C:\Windows" -> "C:\Windows\*" ; "C:\" -> "C:\*" ; "C:" -> "C:\*"
std::string search_pattern(const std::string& base) {
    if (base.empty()) {
        return "*";
    }
    const char last = base.back();
    if (last == '\\' || last == '/' || last == ':') {
        return base + "*";
    }
    return base + "\\*";
}

std::string human_size(unsigned long long bytes) {
    char buffer[32];
    if (bytes < 1024ull) {
        snprintf(buffer, sizeof(buffer), "%llu o", bytes);
    }
    else if (bytes < 1024ull * 1024ull) {
        snprintf(buffer, sizeof(buffer), "%.1f Ko", bytes / 1024.0);
    }
    else if (bytes < 1024ull * 1024ull * 1024ull) {
        snprintf(buffer, sizeof(buffer), "%.1f Mo", bytes / (1024.0 * 1024.0));
    }
    else {
        snprintf(buffer, sizeof(buffer), "%.1f Go", bytes / (1024.0 * 1024.0 * 1024.0));
    }
    return buffer;
}

bool looks_binary(const std::string& data) {
    if (data.empty()) {
        return false;
    }
    size_t control = 0;
    for (const unsigned char c : data) {
        if (c == 0) {
            return true;
        }
        if (c < 9 || (c > 13 && c < 32)) {
            ++control;
        }
    }
    return control * 100 / data.size() > 30;
}

std::string hex_preview(const std::string& data, size_t max_bytes) {
    std::string output;
    const size_t count = data.size() < max_bytes ? data.size() : max_bytes;
    char byte[4];
    for (size_t i = 0; i < count; ++i) {
        snprintf(byte, sizeof(byte), "%02X ", static_cast<unsigned char>(data[i]));
        output += byte;
    }
    return output;
}

// --- classification des chemins --------------------------------------------
//
// On distingue QUATRE formes, parce que Windows les resout differemment et
// que seule la premiere est independante du cwd du processus :
//
//   X:\foo    X:/foo    \\srv\share\foo   -> absolu complet
//   \foo                                  -> racine du lecteur COURANT
//   D:foo                                 -> cwd courant sur D:
//   foo    .\foo    ..\foo                -> relatif au cwd courant
//
// Les trois dernieres formes dependent du cwd du processus si on les passe
// telles quelles a GetFullPathNameA. On les normalise donc NOUS-MEMES contre
// session.cwd avant d'appeler GetFullPathNameA, pour ne jamais laisser le
// process influencer la resolution.

bool is_fully_absolute(const std::string& path) {
    // X:\... ou X:/...
    if (path.size() >= 3 && path[1] == ':' &&
        (path[2] == '\\' || path[2] == '/')) {
        return true;
    }
    // UNC \\server\share...
    if (path.size() >= 2 && path[0] == '\\' && path[1] == '\\') {
        return true;
    }
    return false;
}

bool starts_with_root(const std::string& path) {
    // \foo mais PAS \\foo (UNC, deja traite comme absolu complet)
    return !path.empty() && path[0] == '\\' &&
           !(path.size() >= 2 && path[1] == '\\');
}

bool starts_with_drive_only(const std::string& path) {
    // D:foo (mais pas D:\foo ni D: tout court)
    return path.size() >= 2 && path[1] == ':' &&
           (path.size() == 2 || (path[2] != '\\' && path[2] != '/'));
}

// Normalise via GetFullPathNameA. Si `path` est deja absolu complet, le cwd
// du process n'intervient pas : la fonction ne fait que resoudre . et ..
std::string normalize_absolute(const std::string& path) {
    char buffer[MAX_PATH];
    const DWORD n = GetFullPathNameA(path.c_str(), MAX_PATH, buffer, nullptr);
    if (n == 0 || n >= MAX_PATH) {
        return path;
    }
    return buffer;
}

// Racine du lecteur d'un chemin absolu : "C:\Windows" -> "C:\",
// "D:" -> "D:\", "\\srv\share\x" -> "\\srv\share\"
std::string drive_root(const std::string& absolute) {
    if (absolute.size() >= 2 && absolute[1] == ':') {
        return absolute.substr(0, 2) + "\\";
    }
    if (absolute.size() >= 2 && absolute[0] == '\\' && absolute[1] == '\\') {
        const size_t share = absolute.find('\\', 2);
        if (share != std::string::npos) {
            return absolute.substr(0, share + 1);
        }
    }
    return "C:\\";
}

bool directory_exists(const std::string& path) {
    const DWORD attrs = GetFileAttributesA(path.c_str());
    return attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY);
}

std::string to_upper(const std::string& text) {
    std::string out = text;
    for (char& c : out) {
        if (c >= 'a' && c <= 'z') {
            c = static_cast<char>(c - 'a' + 'A');
        }
    }
    return out;
}

}  // namespace

namespace cmd {

std::string current_directory() {
    char buffer[MAX_PATH];
    if (GetCurrentDirectoryA(MAX_PATH, buffer) == 0) {
        return "C:\\";
    }
    return buffer;
}

std::string resolve_path(Session& session, const std::string& raw) {
    // Garde-fou : la session peut pointer sur un repertoire supprime
    // (rmdir du cwd, ou suppression par un autre process).
    if (!directory_exists(session.cwd)) {
        const std::string root = drive_root(session.cwd);
        log_line("cwd de session invalide (" + session.cwd + "), repli sur " + root);
        session.cwd = root;
    }

    if (raw.empty()) {
        return session.cwd;
    }

    // 1. Absolu complet : independant du cwd process.
    if (is_fully_absolute(raw)) {
        return normalize_absolute(raw);
    }

    // 2. \foo : racine du lecteur de session.
    if (starts_with_root(raw)) {
        const std::string root = drive_root(session.cwd);
        return normalize_absolute(root + raw.substr(1));
    }

    // 3. D:foo : racine du lecteur D: (comportement cmd.exe, pas "cwd sur D:").
    //    On ne consulte jamais le cwd process sur D:.
    if (starts_with_drive_only(raw)) {
        const std::string root = raw.substr(0, 2) + "\\";
        return normalize_absolute(root + raw.substr(2));
    }

    // 4. Relatif pur : prefixe par session.cwd puis normalise.
    return normalize_absolute(session.cwd + "\\" + raw);
}

std::string pwd(Session& session, const std::string&) {
    return "Repertoire courant : " + session.cwd;
}

std::string cd(Session& session, const std::string& args) {
    const std::string target = unquote(args);
    if (target.empty()) {
        return pwd(session, "");
    }

    const std::string resolved = resolve_path(session, target);
    if (!directory_exists(resolved)) {
        return "Erreur : repertoire introuvable : " + resolved;
    }

    session.cwd = resolved;
    return pwd(session, "");
}

std::string dir(Session& session, const std::string& args) {
    // Pagination : "dir <chemin> [offset]". Le dernier jeton, s'il est
    // purement numerique, est l'offset (0 = debut). Le resultat reste borne
    // a MaxListingEntries, mais on peut parcourir un repertoire entier.
    std::string target = args;
    size_t offset = 0;
    const size_t last_space = target.find_last_of(" \t");
    if (last_space != std::string::npos) {
        const std::string tail = trim(target.substr(last_space + 1));
        bool numeric = !tail.empty();
        size_t value = 0;
        for (const char c : tail) {
            if (c < '0' || c > '9') {
                numeric = false;
                break;
            }
            value = value * 10 + static_cast<size_t>(c - '0');
        }
        if (numeric) {
            offset = value;
            target = trim(target.substr(0, last_space));
        }
    }

    target = unquote(target);
    const std::string resolved = resolve_path(session, target);
    const std::string pattern = search_pattern(resolved);

    WIN32_FIND_DATAA data;
    HANDLE handle = FindFirstFileA(pattern.c_str(), &data);
    if (handle == INVALID_HANDLE_VALUE) {
        return format_last_error("impossible de lister " + resolved);
    }

    std::string result = "Repertoire de " + resolved + "\n\n";
    size_t index = 0;      // position absolue dans le repertoire
    size_t shown = 0;      // entrees de la page courante
    size_t files = 0;
    size_t folders = 0;
    bool more = false;

    do {
        const std::string name = data.cFileName;
        if (name == "." || name == "..") {
            continue;
        }

        if (index >= offset && shown < MaxListingEntries) {
            if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                result += "<DIR>          " + name + "\n";
                ++folders;
            }
            else {
                const unsigned long long size =
                    (static_cast<unsigned long long>(data.nFileSizeHigh) << 32) | data.nFileSizeLow;
                result += human_size(size) + "\t" + name + "\n";
                ++files;
            }
            ++shown;
        }
        else if (index >= offset) {
            more = true;   // il reste des entrees apres la page
        }
        ++index;
    } while (FindNextFileA(handle, &data));

    FindClose(handle);

    const std::string typed = target.empty() ? resolved : target;
    if (shown == 0) {
        result += "aucune entree a partir de l'offset " + std::to_string(offset) +
            " (" + std::to_string(index) + " entree(s) au total)";
        return result;
    }

    result += "\n" + std::to_string(files) + " fichier(s), " +
        std::to_string(folders) + " dossier(s)";
    result += "\nentrees " + std::to_string(offset + 1) + " a " +
        std::to_string(offset + shown) + " sur " + std::to_string(index);
    if (more) {
        result += "\nsuite : dir " + typed + " " + std::to_string(offset + shown);
    }
    return result;
}

std::string cat(Session& session, const std::string& args) {
    const std::string path = unquote(args);
    if (path.empty()) {
        return "Usage : cat <chemin>";
    }

    const std::string resolved = resolve_path(session, path);

    FILE* file = fopen(resolved.c_str(), "rb");
    if (!file) {
        return format_errno("impossible d'ouvrir " + resolved);
    }

    std::string content;
    char buffer[4096];
    while (content.size() < MaxReadBytes) {
        const size_t read = fread(buffer, 1, sizeof(buffer), file);
        if (read == 0) {
            break;
        }
        content.append(buffer, read);
    }
    const bool truncated = fgetc(file) != EOF;
    fclose(file);

    if (looks_binary(content)) {
        return "Fichier binaire (" + std::to_string(content.size()) + " octets lus" +
            (truncated ? ", tronque" : "") + ")\n" + hex_preview(content, 256);
    }

    if (content.empty()) {
        return "Fichier vide.";
    }
    if (truncated) {
        content += "\n... (tronque a " + std::to_string(MaxReadBytes) + " octets)";
    }
    return content;
}

std::string mkdir(Session& session, const std::string& args) {
    const std::string path = unquote(args);
    if (path.empty()) {
        return "Usage : mkdir <chemin>";
    }
    const std::string resolved = resolve_path(session, path);
    if (!CreateDirectoryA(resolved.c_str(), nullptr)) {
        return format_last_error("impossible de creer " + resolved);
    }
    return "Repertoire cree : " + resolved;
}

std::string rmdir(Session& session, const std::string& args) {
    const std::string path = unquote(args);
    if (path.empty()) {
        return "Usage : rmdir <chemin>";
    }
    const std::string resolved = resolve_path(session, path);
    if (!RemoveDirectoryA(resolved.c_str())) {
        return format_last_error("impossible de supprimer " + resolved);
    }
    return "Repertoire supprime : " + resolved;
}

// --- environnement de session ----------------------------------------------
//
// Chaque variable vit dans session.env, indexee par son nom en MAJUSCULES.
// On ne consulte jamais GetEnvironmentStringsA : le process ne doit pas
// fuiter dans la session (cf. ticket "session implicite"). Consequence :
// "set" sans argument et "env" affichent la meme chose (session uniquement).

std::string env(Session& session, const std::string&) {
    if (session.env.empty()) {
        return "(environnement de session vide)";
    }
    std::string result;
    for (const auto& kv : session.env) {
        result += kv.first + "=" + kv.second + "\n";
    }
    return result;
}

std::string set_var(Session& session, const std::string& args) {
    const std::string line = trim(args);

    // "set" sans argument : vue de la session (identique a "env").
    if (line.empty()) {
        return env(session, "");
    }

    const size_t eq = line.find('=');
    if (eq == std::string::npos) {
        return "Usage : set NOM=valeur";
    }

    const std::string name = to_upper(trim(line.substr(0, eq)));
    const std::string value = line.substr(eq + 1);   // pas de trim : on garde les espaces

    if (name.empty()) {
        return "Usage : set NOM=valeur";
    }

    if (value.empty()) {
        session.env.erase(name);
    }
    else {
        session.env[name] = value;
    }
    return "OK";
}

}  // namespace cmd