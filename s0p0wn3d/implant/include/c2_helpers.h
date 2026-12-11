#pragma once
#include "network.h"
#include <string>

// Helpers partages entre beacon.cpp et commands_upload.cpp.
// Extrait du namespace anonyme de beacon.cpp pour eviter la duplication
// entre le beacon principal et l'upload (qui doit aussi gerer les retries
// et l'arret).

// Vrai si l'event d'arret du service (ou de l'implant console) est signale.
bool stop_requested();

// Attend `delay` ms, mais retourne des que l'arret est demande.
// Retourne true si on doit continuer, false si arret demande.
bool interruptible_sleep(int delay);

// Attend un delai exponentiel avec jitter apres un echec reseau/HTTP.
// Logge le detail. Retourne false si l'arret est demande pendant l'attente.
bool wait_backoff(const HttpReply& reply, int& failures);

// Enregistre une session aupres du controleur et stocke le token dans
// `session_token`. Retourne true si l'enregistrement a reussi.
// En cas d'echec, `session_token` est vide et la fonction a logge la cause.
bool register_session(std::string& session_token);