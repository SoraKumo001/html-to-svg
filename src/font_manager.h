#ifndef FONT_MANAGER_H
#define FONT_MANAGER_H

#include <string>
#include <vector>
#include <map>
#include <cairo.h>
#include <ft2build.h>
#include FT_FREETYPE_H
#include <litehtml.h>

namespace satori_html
{

  struct font_instance
  {
    cairo_font_face_t *face;
    FT_Face ft_face;
    int weight;
    bool italic;
  };

  struct font_item
  {
    std::string family;
    int size;
    litehtml::font_style style;
    int weight;
    int decoration;
    litehtml::text_decoration_style decoration_style;
    litehtml::web_color decoration_color;
    litehtml::css_length decoration_thickness;
    litehtml::css_length underline_offset;
    
    // Metrics for accurate text decoration
    double underline_position = 0;
    double underline_thickness = 0;
    double strikeout_position = 0;
    double strikeout_thickness = 0;
    litehtml::shadow_vector text_shadow;

    const std::vector<font_instance> *instances = nullptr;
  };

  void ft_done_face(void *data);

} // namespace satori_html

#endif // FONT_MANAGER_H