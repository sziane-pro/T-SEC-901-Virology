#include "commands.h"
#include "commands_internal.h"
#include "cleaner.h"
#include <string>

namespace {

// uninstall n'a pas besoin de la session (il ne lit ni cwd ni env).
std::string uninstall_handler(Session&, const std::string&) {
    return cmd_uninstall();
}

struct Command {
    const char* name;
    std::string (*handler)(Session&, const std::string&);
    bool native = true;   // false : le handler peut creer un processus
};

// Une ligne par commande : ajouter une capacite ne touche pas au dispatch.
const Command Commands[] = {
    {"pwd",       cmd::pwd},
    {"cd",        cmd::cd},
    {"dir",       cmd::dir},
    {"ls",        cmd::dir},
    {"cat",       cmd::cat},
    {"type",      cmd::cat},
    {"mkdir",     cmd::mkdir},
    {"rmdir",     cmd::rmdir},
    {"set",       cmd::set_var},
    {"env",       cmd::env},
    {"whoami",    cmd::whoami},
    {"hostname",  cmd::hostname},
    {"ipconfig",  cmd::ipconfig},
    {"ps",        cmd::ps},
    {"exec",      cmd::exec, false},   // seul handler non natif
    {"upload",    cmd::upload},
    {"cred",      cmd::cred},
    {"uninstall", uninstall_handler},
};

}  // namespace

std::string execute_command(Session& session, const std::string& command) {
    const std::string line = cmd::trim(command);
    if (line.empty()) {
        return "";
    }

    const size_t separator = line.find_first_of(" \t");
    const std::string name = line.substr(0, separator);
    const std::string args = separator == std::string::npos
        ? ""
        : cmd::trim(line.substr(separator + 1));

    for (const Command& entry : Commands) {
        if (name == entry.name) {
            std::string output = entry.handler(session, args);
            // exec s'etiquette lui-meme : pas de prefixe en double.
            return entry.native ? "[natif] " + output : output;
        }
    }

    // Pas de repli automatique : une commande inconnue ne cree aucun processus.
    // L'operateur decide explicitement quand en creer un, avec `exec`.
    return "Commande inconnue : \"" + name + "\"\nEssayez : exec " + line;
}