#pragma once
#include <string>

// Wrapper Windows CNG pour SHA-256. Pas de code crypto maison :
// BCryptCreateHash / BCryptHashData / BCryptFinishHash sont fournis par
// l'OS et signes par Microsoft.
//
// Utilisation en streaming : on peut hacher un fichier chunk par chunk
// sans le charger entierement en memoire.
class Sha256 {
public:
    Sha256();
    ~Sha256();
    Sha256(const Sha256&) = delete;
    Sha256& operator=(const Sha256&) = delete;

    bool update(const void* data, size_t len);
    // Retourne le digest en hex (64 caracteres minuscules).
    // Apres finish(), l'objet ne peut plus etre utilise.
    bool finish(std::string& hex_digest);

private:
    void* handle_;   // BCRYPT_HASH_HANDLE, en void* pour ne pas inclure bcrypt.h ici
    bool  finished_;
};