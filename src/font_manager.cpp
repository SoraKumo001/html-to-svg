#include "font_manager.h"

namespace satori_html {

void ft_done_face(void* data) {
    FT_Face face = (FT_Face)data;
    FT_Done_Face(face);
}

} // namespace satori_html