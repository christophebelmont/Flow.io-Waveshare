#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "HmiEventTypes.h"

namespace NextionTextEncoding {
// Decode one complete UTF-8 code point. A lone legacy Latin-9 byte is
// accepted for compatibility with old Flow.io month packets during OTA.
inline uint32_t next(const char*& p) {
    const auto first = static_cast<uint8_t>(*p++);
    if (first < 0x80U) return first;
    const unsigned n = first >= 0xC2U && first <= 0xDFU ? 1U :
                       first >= 0xE0U && first <= 0xEFU ? 2U :
                       first >= 0xF0U && first <= 0xF4U ? 3U : 0U;
    uint32_t cp = first & (0x7FU >> (n + 1U));
    for (unsigned i = 0; i < n; ++i) {
        const auto c = static_cast<uint8_t>(p[i]);
        if ((c & 0xC0U) != 0x80U) return first;
        cp = (cp << 6U) | (c & 0x3FU);
    }
    if (!n || (n == 1U && cp < 0x80U) || (n == 2U && cp < 0x800U) ||
        (n == 3U && cp < 0x10000U) || cp > 0x10FFFFU ||
        (cp >= 0xD800U && cp <= 0xDFFFU)) return first;
    p += n;
    return cp;
}

inline uint8_t latin9(uint32_t cp) {
    switch (cp) {
        case 0x20AC: return 0xA4; case 0x0160: return 0xA6;
        case 0x0161: return 0xA8; case 0x017D: return 0xB4;
        case 0x017E: return 0xB8; case 0x0152: return 0xBC;
        case 0x0153: return 0xBD; case 0x0178: return 0xBE;
        case 0xA4: case 0xA6: case 0xA8: case 0xB4:
        case 0xB8: case 0xBC: case 0xBD: case 0xBE: return '?';
        default: return cp <= 0xFFU ? static_cast<uint8_t>(cp) : '?';
    }
}

// Only the old Anim month font is Latin-9. All verified legacy Origin,
// keyboard and menu fonts already consume UTF-8 bytes, regardless of the
// project encoding. The old Anim water script strips the UTF-8 degree
// suffix and substitutes its Latin-9 glyph locally.
inline bool legacyLatinMonth(HmiHomeTextField field, bool selectedLegacyAnim, bool utf8Fonts) {
    return field == HmiHomeTextField::MonthText && selectedLegacyAnim && !utf8Fonts;
}

// Escape an entire code point at a time, never chop a UTF-8 sequence at the
// command buffer boundary. Optional Latin-9 output is for the old Anim font.
inline void sanitize(char* out, size_t capacity, const char* in, bool latin = false) {
    if (!out || !capacity) return;
    size_t pos = 0;
    if (!in) in = "";
    while (*in) {
        const uint32_t cp = next(in);
        if (cp < 32U) continue;
        char bytes[4]{};
        unsigned n = 1;
        if (latin) bytes[0] = static_cast<char>(latin9(cp));
        else if (cp < 0x80U) bytes[0] = static_cast<char>(cp);
        else if (cp < 0x800U) {
            n = 2; bytes[0] = static_cast<char>(0xC0U | (cp >> 6U));
            bytes[1] = static_cast<char>(0x80U | (cp & 0x3FU));
        } else if (cp < 0x10000U) {
            n = 3; bytes[0] = static_cast<char>(0xE0U | (cp >> 12U));
            bytes[1] = static_cast<char>(0x80U | ((cp >> 6U) & 0x3FU));
            bytes[2] = static_cast<char>(0x80U | (cp & 0x3FU));
        } else {
            n = 4; bytes[0] = static_cast<char>(0xF0U | (cp >> 18U));
            bytes[1] = static_cast<char>(0x80U | ((cp >> 12U) & 0x3FU));
            bytes[2] = static_cast<char>(0x80U | ((cp >> 6U) & 0x3FU));
            bytes[3] = static_cast<char>(0x80U | (cp & 0x3FU));
        }
        const bool escape = n == 1U && (bytes[0] == '"' || bytes[0] == '\\');
        if (pos + n + (escape ? 1U : 0U) >= capacity) break;
        if (escape) out[pos++] = '\\';
        for (unsigned i = 0; i < n; ++i) out[pos++] = bytes[i];
    }
    out[pos] = '\0';
}
// Construct the common UART .txt command, leaving the adapter to transmit it.
inline bool command(char* out, size_t capacity, const char* object, const char* value, bool latin = false) {
    if (!out || !capacity || !object || !object[0]) return false;
    char safe[96]{};
    sanitize(safe, sizeof(safe), value, latin);
    const size_t nameLen = strlen(object);
    const size_t safeLen = strlen(safe);
    constexpr char prefix[] = ".txt=\"";
    if (nameLen + safeLen + 8U >= capacity) return false;
    memcpy(out, object, nameLen);
    size_t pos = nameLen;
    memcpy(out + pos, prefix, sizeof(prefix)-1U);
    pos += sizeof(prefix)-1U;
    memcpy(out + pos, safe, safeLen);
    pos += safeLen;
    out[pos++] = '"';
    out[pos] = '\0';
    return true;
}
} // namespace NextionTextEncoding
