#ifndef UTF8_UTILS_H
#define UTF8_UTILS_H

#include <cstdint>

namespace satori_html {

uint32_t decode_utf8(const char** ptr);
bool is_cjk(uint32_t c);
bool is_no_break_before(uint32_t c);
bool is_no_break_after(uint32_t c);

} // namespace satori_html

#endif // UTF8_UTILS_H