#include "base64.h"
#include <array>
#include <cstdint>

namespace {

constexpr char kAlphabet[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

// Table inverse : index -> valeur 0..63, ou 0xFF si caractere invalide.
// Construite une fois au premier appel (thread-safe en C++11).
const std::array<uint8_t, 256>& decode_table() {
    static const std::array<uint8_t, 256> table = [] {
        std::array<uint8_t, 256> t{};
        t.fill(0xFF);
        for (uint8_t i = 0; i < 64; ++i) {
            t[static_cast<uint8_t>(kAlphabet[i])] = i;
        }
        return t;
    }();
    return table;
}

}  // namespace

std::string base64_encode(const unsigned char* data, size_t len) {
    std::string out;
    out.reserve(((len + 2) / 3) * 4);

    size_t i = 0;
    while (i + 3 <= len) {
        const uint32_t n = (static_cast<uint32_t>(data[i]) << 16) |
                           (static_cast<uint32_t>(data[i + 1]) << 8) |
                            static_cast<uint32_t>(data[i + 2]);
        out += kAlphabet[(n >> 18) & 0x3F];
        out += kAlphabet[(n >> 12) & 0x3F];
        out += kAlphabet[(n >> 6) & 0x3F];
        out += kAlphabet[n & 0x3F];
        i += 3;
    }

    const size_t remaining = len - i;
    if (remaining == 1) {
        const uint32_t n = static_cast<uint32_t>(data[i]) << 16;
        out += kAlphabet[(n >> 18) & 0x3F];
        out += kAlphabet[(n >> 12) & 0x3F];
        out += "==";
    }
    else if (remaining == 2) {
        const uint32_t n = (static_cast<uint32_t>(data[i]) << 16) |
                           (static_cast<uint32_t>(data[i + 1]) << 8);
        out += kAlphabet[(n >> 18) & 0x3F];
        out += kAlphabet[(n >> 12) & 0x3F];
        out += kAlphabet[(n >> 6) & 0x3F];
        out += '=';
    }
    return out;
}

std::string base64_encode(const std::string& data) {
    return base64_encode(reinterpret_cast<const unsigned char*>(data.data()),
                         data.size());
}

bool base64_decode(const std::string& input, std::string& output) {
    output.clear();
    if (input.empty()) {
        return true;
    }
    if (input.size() % 4 != 0) {
        return false;
    }

    const auto& table = decode_table();
    output.reserve((input.size() / 4) * 3);

    for (size_t i = 0; i < input.size(); i += 4) {
        const uint8_t c0 = table[static_cast<uint8_t>(input[i])];
        const uint8_t c1 = table[static_cast<uint8_t>(input[i + 1])];
        const uint8_t c2 = (input[i + 2] == '=') ? 0 : table[static_cast<uint8_t>(input[i + 2])];
        const uint8_t c3 = (input[i + 3] == '=') ? 0 : table[static_cast<uint8_t>(input[i + 3])];

        if (c0 == 0xFF || c1 == 0xFF) return false;
        if (input[i + 2] != '=' && c2 == 0xFF) return false;
        if (input[i + 3] != '=' && c3 == 0xFF) return false;

        const uint32_t n = (static_cast<uint32_t>(c0) << 18) |
                           (static_cast<uint32_t>(c1) << 12) |
                           (static_cast<uint32_t>(c2) << 6) |
                            static_cast<uint32_t>(c3);

        output += static_cast<char>((n >> 16) & 0xFF);
        if (input[i + 2] != '=') output += static_cast<char>((n >> 8) & 0xFF);
        if (input[i + 3] != '=') output += static_cast<char>(n & 0xFF);
    }
    return true;
}