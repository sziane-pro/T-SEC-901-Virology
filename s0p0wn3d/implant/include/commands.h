#pragma once
#include <map>
#include <string>

// Session implicite de l'agent : un seul client par implant, donc pas de
// session_id dans le protocole. Le cwd et l'environnement sont propres a
// cette session et ne touchent jamais l'etat global du processus.
struct Session {
    std::string cwd;
    std::map<std::string, std::string> env;   // noms normalises en majuscules
    std::string session_token;                // jeton C2 courant
};

std::string execute_command(Session& session, const std::string& command);