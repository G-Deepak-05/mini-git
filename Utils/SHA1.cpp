#include "Utils/SHA1.h"
#include <array>
#include <cstdint>
#include <cstring>
#include <sstream>
#include <iomanip>

namespace minigit {
namespace {

uint32_t leftRotate(uint32_t value, int bits) {
    return (value << bits) | (value >> (32 - bits));
}

} // namespace

std::string sha1_hex(const std::string& data) {
    uint32_t h0 = 0x67452301, h1 = 0xEFCDAB89, h2 = 0x98BADCFE,
             h3 = 0x10325476, h4 = 0xC3D2E1F0;

    std::string message = data;
    uint64_t originalBitLen = static_cast<uint64_t>(message.size()) * 8;

    message.push_back(static_cast<char>(0x80));
    while (message.size() % 64 != 56) {
        message.push_back(static_cast<char>(0x00));
    }
    for (int i = 7; i >= 0; --i) {
        message.push_back(static_cast<char>((originalBitLen >> (i * 8)) & 0xFF));
    }

    for (size_t chunkStart = 0; chunkStart < message.size(); chunkStart += 64) {
        std::array<uint32_t, 80> w{};
        for (int i = 0; i < 16; ++i) {
            const unsigned char* p =
                reinterpret_cast<const unsigned char*>(message.data() + chunkStart + i * 4);
            w[i] = (static_cast<uint32_t>(p[0]) << 24) |
                   (static_cast<uint32_t>(p[1]) << 16) |
                   (static_cast<uint32_t>(p[2]) << 8) |
                   static_cast<uint32_t>(p[3]);
        }
        for (int i = 16; i < 80; ++i) {
            w[i] = leftRotate(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
        }

        uint32_t a = h0, b = h1, c = h2, d = h3, e = h4;

        for (int i = 0; i < 80; ++i) {
            uint32_t f, k;
            if (i < 20) {
                f = (b & c) | ((~b) & d);
                k = 0x5A827999;
            } else if (i < 40) {
                f = b ^ c ^ d;
                k = 0x6ED9EBA1;
            } else if (i < 60) {
                f = (b & c) | (b & d) | (c & d);
                k = 0x8F1BBCDC;
            } else {
                f = b ^ c ^ d;
                k = 0xCA62C1D6;
            }
            uint32_t temp = leftRotate(a, 5) + f + e + k + w[i];
            e = d;
            d = c;
            c = leftRotate(b, 30);
            b = a;
            a = temp;
        }

        h0 += a; h1 += b; h2 += c; h3 += d; h4 += e;
    }

    std::ostringstream out;
    out << std::hex << std::setfill('0');
    for (uint32_t h : {h0, h1, h2, h3, h4}) {
        out << std::setw(8) << h;
    }
    return out.str();
}

} // namespace minigit
