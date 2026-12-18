#pragma once
#include <string>
#include <windows.h>

// Credential Access — T1003.001 (LSASS Memory), T1003.002 (Security Account Manager),
// T1555 (Credentials from Password Stores).
//
// Trois modes, du plus detectable au plus discret :
//   - Classic  : MiniDumpWriteDump sur lsass.exe (dbghelp). Rapide, demontre
//                la capacite. Signature connue (Sysmon 10, Event 4656/4663).
//   - Stealth  : lecture directe du registre SAM/SECURITY (boot key + RC4/DES).
//                Pas d'acces a LSASS. Signature : acces registre SAM\SAM.
//   - List     : CredEnumerate (Credential Manager). Contexte utilisateur,
//                aucun privilege requis. Fallback si LSASS est protege.
//
// Ce module ne fait AUCUN upload ni logging : il produit un artefact local
// (ou un resume texte) et le handler `cmd::cred` se charge du transport.
// Separation des responsabilites : testable hors ligne, reutilisable.
namespace cred {

enum class Mode {
    Classic,   // MiniDumpWriteDump sur LSASS
    Stealth,   // Registre SAM/SECURITY
    List       // CredEnumerate (Credential Manager)
};

struct Result {
    bool         success = false;
    DWORD        error_code = 0;         // code Win32 (0 si succes)
    std::string  error_message;          // message lisible (UTF-8)
    std::string  artifact_path;          // chemin local du dump (Classic/Stealth), vide sinon
    std::string  summary;                // resume texte a renvoyer au C2 (toujours rempli)
};

// Execute le mode demande. Ne lance aucun upload, ne supprime rien.
// En cas d'echec, `error_message` contient le mapping lisible
// (ex: "LSASS protected (RunAsPPL / Credential Guard / ASR)").
Result dump(Mode mode);

// Supprime l'artefact local. Si le fichier est verrouille (scan AV en cours,
// handle ouvert par un autre process), programme la suppression au reboot
// via MoveFileExW(..., MOVEFILE_DELAY_UNTIL_REBOOT).
// Retourne true si le fichier est supprime immediatement ou programme.
bool cleanup_artifact(const std::string& path);

// Mapping partage : code Win32 -> message lisible pour le C2.
// Exporte pour que le handler puisse l'utiliser dans ses propres erreurs.
std::string describe_error(DWORD code);

}  // namespace cred