#include "utf8_utils.h"

namespace satori_html {

uint32_t decode_utf8(const char** ptr) {
    const unsigned char* p = (const unsigned char*)*ptr;
    if (!p || !*p) return 0;
    uint32_t res = 0;
    if (p[0] < 0x80) { res = p[0]; *ptr += 1; }
    else if ((p[0] & 0xE0) == 0xC0 && p[1]) { res = ((p[0] & 0x1F) << 6) | (p[1] & 0x3F); *ptr += 2; }
    else if ((p[0] & 0xF0) == 0xE0 && p[1] && p[2]) { res = ((p[0] & 0x0F) << 12) | ((p[1] & 0x3F) << 6) | (p[2] & 0x3F); *ptr += 3; }
    else if ((p[0] & 0xF8) == 0xF0 && p[1] && p[2] && p[3]) { res = ((p[0] & 0x07) << 18) | ((p[1] & 0x3F) << 12) | ((p[2] & 0x3F) << 6) | (p[3] & 0x3F); *ptr += 4; }
    else { res = p[0]; *ptr += 1; }
    return res;
}

bool is_cjk(uint32_t c) {
    return (c >= 0x3000 && c <= 0x30FF) || // Punctuation, Hiragana, Katakana
           (c >= 0x4E00 && c <= 0x9FFF) || // Kanji
           (c >= 0xFF00 && c <= 0xFFEF);   // Fullwidth / Halfwidth
}

bool is_no_break_before(uint32_t c) {
    switch(c) {
        case 0x3001: case 0x3002: case 0xFF01: case 0xFF1F: case 0xFF09: case 0xFF3D: case 0xFF5D:
        case 0x3009: case 0x300B: case 0x300D: case 0x300F: case 0x3011: case 0x3015: case 0x3017:
        case 0x30FC: case 0xFF0C: case 0xFF0E: case 0xFF1A: case 0xFF1B:
        case 0x0021: case 0x0029: case 0x002C: case 0x002E: case 0x003A: case 0x003B: case 0x003F:
        case 0x005D: case 0x007D:
        // Small kana
        case 0x3041: case 0x3043: case 0x3045: case 0x3047: case 0x3049: case 0x3063: case 0x3083: case 0x3085: case 0x3087: case 0x308E: 
        case 0x30A1: case 0x30A3: case 0x30A5: case 0x30A7: case 0x30A9: case 0x30C3: case 0x30E3: case 0x30E5: case 0x30E7: case 0x30EE: case 0x30F5: case 0x30F6:
            return true;
        default: return false;
    }
}

bool is_no_break_after(uint32_t c) {
    switch(c) {
        case 0xFF08: case 0xFF3B: case 0xFF5B: case 0x3008: case 0x300A: case 0x300C: case 0x300E:
        case 0x3010: case 0x3014: case 0x3016:
        case 0x0028: case 0x005B: case 0x007B:
            return true;
        default: return false;
    }
}

} // namespace satori_html