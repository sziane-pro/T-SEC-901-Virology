#pragma once
#include <string>

// Encodage Base64 standard (RFC 4648) : alphabet A-Za-z0-9+/, padding '='.
// Utilise pour transporter des donnees binaires dans un champ JSON.
std::string base64_encode(const unsigned char* data, size_t len);
std::string base64_encode(const std::string& data);

// Decodage Base64. Retourne false si l'entree est invalide (caractere
// hors alphabet, longueur incorrecte, padding mal place).
bool base64_decode(const std::string& input, std::string& output);