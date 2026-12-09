#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace OtaSha256 {
inline constexpr size_t DigestSize = 32U;
inline int nibble(char c, bool allowUppercase) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (allowUppercase && c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}
inline bool parse(const char* text, uint8_t out[DigestSize], bool allowUppercase = true) {
    if (!text || !out || strlen(text) != DigestSize * 2U) return false;
    for (size_t i = 0; i < DigestSize; ++i) {
        const int high = nibble(text[i * 2U], allowUppercase);
        const int low = nibble(text[i * 2U + 1U], allowUppercase);
        if (high < 0 || low < 0) return false;
        out[i] = uint8_t((high << 4) | low);
    }
    return true;
}
inline bool matches(const uint8_t actual[DigestSize], const uint8_t expected[DigestSize]) {
    uint8_t difference = 0U;
    for (size_t i = 0; i < DigestSize; ++i) difference |= actual[i] ^ expected[i];
    return difference == 0U;
}
}
