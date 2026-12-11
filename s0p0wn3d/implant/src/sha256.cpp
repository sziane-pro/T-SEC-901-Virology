#include "sha256.h"
#include <windows.h>
#include <bcrypt.h>
#include <cstdio>

#pragma comment(lib, "bcrypt.lib")

namespace {

constexpr size_t kSha256DigestBytes = 32;

}  // namespace

Sha256::Sha256() : handle_(nullptr), finished_(false) {
    BCRYPT_ALG_HANDLE alg = nullptr;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) != 0) {
        return;
    }

    BCRYPT_HASH_HANDLE hash = nullptr;
    if (BCryptCreateHash(alg, &hash, nullptr, 0, nullptr, 0, 0) != 0) {
        BCryptCloseAlgorithmProvider(alg, 0);
        return;
    }

    handle_ = hash;
    // L'algorithme peut etre ferme une fois le hash cree : le hash garde
    // une reference interne. Mais par securite, on le ferme apres finish().
    BCryptCloseAlgorithmProvider(alg, 0);
}

Sha256::~Sha256() {
    if (handle_) {
        BCryptDestroyHash(static_cast<BCRYPT_HASH_HANDLE>(handle_));
    }
}

bool Sha256::update(const void* data, size_t len) {
    if (!handle_ || finished_) {
        return false;
    }
    if (len == 0) {
        return true;
    }
    return BCryptHashData(static_cast<BCRYPT_HASH_HANDLE>(handle_),
                          static_cast<PUCHAR>(const_cast<void*>(data)),
                          static_cast<ULONG>(len), 0) == 0;
}

bool Sha256::finish(std::string& hex_digest) {
    if (!handle_ || finished_) {
        return false;
    }
    finished_ = true;

    unsigned char digest[kSha256DigestBytes] = {};
    if (BCryptFinishHash(static_cast<BCRYPT_HASH_HANDLE>(handle_),
                         digest, kSha256DigestBytes, 0) != 0) {
        return false;
    }

    static const char hex[] = "0123456789abcdef";
    hex_digest.clear();
    hex_digest.reserve(kSha256DigestBytes * 2);
    for (unsigned char byte : digest) {
        hex_digest += hex[(byte >> 4) & 0x0F];
        hex_digest += hex[byte & 0x0F];
    }
    return true;
}