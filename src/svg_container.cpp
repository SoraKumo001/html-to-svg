#include "svg_container.h"
#include "utf8_utils.h"
#include <cairo-ft.h>
#include <cmath>
#include <algorithm>
#include <iostream>
#include <ft2build.h>
#include FT_GLYPH_H
#include FT_OUTLINE_H
#include FT_SYNTHESIS_H
#include FT_MULTIPLE_MASTERS_H
#include FT_TRUETYPE_TABLES_H

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace satori_html
{
  static std::vector<unsigned char> decode_base64(const std::string& in) {
    std::vector<unsigned char> out;
    std::vector<int> T(256, -1);
    const char* chars = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    for (int i = 0; i < 64; i++) T[(unsigned char)chars[i]] = i;
    int val = 0, valb = -8;
    for (unsigned char c : in) {
      if (c == '=') break;
      if (T[c] == -1) continue;
      val = (val << 6) + T[c];
      valb += 6;
      if (valb >= 0) {
        out.push_back((unsigned char)((val >> valb) & 0xFF));
        valb -= 8;
      }
    }
    return out;
  }

  static bool get_png_size(const unsigned char* data, size_t size, int& w, int& h) {
    if (size < 24) return false;
    if (data[0] != 0x89 || data[1] != 'P' || data[2] != 'N' || data[3] != 'G') return false;
    w = (data[16] << 24) | (data[17] << 16) | (data[18] << 8) | (data[19]);
    h = (data[20] << 24) | (data[21] << 16) | (data[22] << 8) | (data[23]);
    return true;
  }

  static bool get_jpeg_size(const unsigned char* data, size_t size, int& w, int& h) {
    if (size < 2 || data[0] != 0xFF || data[1] != 0xD8) return false;
    size_t i = 2;
    while (i + 8 < size) {
      if (data[i] != 0xFF) return false;
      unsigned char marker = data[i + 1];
      if (marker == 0xD9) return false;
      if (marker >= 0xC0 && marker <= 0xC3) {
        h = (data[i + 5] << 8) | data[i + 6];
        w = (data[i + 7] << 8) | data[i + 8];
        return true;
      }
      size_t len = (data[i + 2] << 8) | data[i + 3];
      i += 2 + len;
    }
    return false;
  }

  svg_container::svg_container(cairo_t *cr, int width, int height, const std::string &default_font, font_loader_t loader, FT_Library ft_lib)
      : m_cr(cr), m_width(width), m_height(height), m_default_font(default_font), m_font_loader(loader), m_ft_lib(ft_lib) {}

  svg_container::~svg_container() {
    for (auto &pair : m_cache) { for (auto &inst : pair.second) { cairo_font_face_destroy(inst.face); } }
    for (auto &pair : m_images) { cairo_surface_destroy(pair.second.surface); }
  }

  litehtml::uint_ptr svg_container::create_font(const litehtml::font_description &desc, const litehtml::document *doc, litehtml::font_metrics *fm)
  {
    font_item *font = new font_item;
    font->family = desc.family;
    if (font->family == "sans-serif" || font->family == "serif" || font->family == "monospace" || font->family == "")
    {
      font->family = m_default_font;
    }
    font->size = (int)desc.size;
    font->style = desc.style;
    font->weight = desc.weight;
    font->decoration = desc.decoration_line;
    font->decoration_style = desc.decoration_style;
    font->decoration_color = desc.decoration_color;
    font->decoration_thickness = desc.decoration_thickness;
    font->underline_offset = desc.underline_offset;
    font->text_shadow = desc.text_shadow;

    if (m_font_loader)
    {
      bool italic = (font->style == litehtml::font_style_italic);
      auto &family_cache = m_cache[font->family];
      bool found = false;
      for (const auto &inst : family_cache)
      {
        if (inst.weight == font->weight && inst.italic == italic) { found = true; break; }
      }

      if (!found)
      {
        std::vector<unsigned char> data = m_font_loader(font->family, font->weight, italic);
        if (!data.empty())
        {
          FT_Face face;
          unsigned char *buf = new unsigned char[data.size()];
          memcpy(buf, data.data(), data.size());
          if (FT_New_Memory_Face(m_ft_lib, buf, (FT_Long)data.size(), 0, &face) == 0)
          {
            FT_MM_Var *mm_var = nullptr;
            if (FT_Get_MM_Var(face, &mm_var) == 0)
            {
              for (FT_UInt i = 0; i < mm_var->num_axis; ++i)
              {
                if (mm_var->axis[i].tag == FT_MAKE_TAG('w', 'g', 'h', 't'))
                {
                  FT_Fixed coords = (FT_Fixed)(font->weight << 16);
                  FT_Set_Var_Design_Coordinates(face, 1, &coords);
                  break;
                }
              }
              FT_Done_MM_Var(m_ft_lib, mm_var);
            }
            cairo_font_face_t *font_face = cairo_ft_font_face_create_for_ft_face(face, 0);
            static const cairo_user_data_key_t key = {0};
            cairo_font_face_set_user_data(font_face, &key, face, ft_done_face);
            family_cache.push_back({font_face, face, font->weight, italic});
          }
          else delete[] buf;
        }
      }
      font->instances = &family_cache;
    }

    cairo_save(m_cr);
    set_font_instance(font);
    cairo_scaled_font_t *scaled_font = cairo_get_scaled_font(m_cr);
    FT_Face ft_face = cairo_ft_scaled_font_lock_face(scaled_font);
    if (ft_face)
    {
      double scale = (double)font->size / (double)ft_face->units_per_EM;
      font->underline_position = (double)ft_face->underline_position * scale;
      font->underline_thickness = (double)ft_face->underline_thickness * scale;
      TT_OS2 *os2 = (TT_OS2 *)FT_Get_Sfnt_Table(ft_face, FT_SFNT_OS2);
      if (os2) { font->strikeout_position = (double)os2->yStrikeoutPosition * scale; font->strikeout_thickness = (double)os2->yStrikeoutSize * scale; }
      else { font->strikeout_position = (double)ft_face->ascender * 0.3 * scale; font->strikeout_thickness = font->underline_thickness; }
      cairo_ft_scaled_font_unlock_face(scaled_font);
    }
    cairo_font_extents_t fe;
    cairo_font_extents(m_cr, &fe);
    fm->ascent = (litehtml::pixel_t)fe.ascent;
    fm->descent = (litehtml::pixel_t)fe.descent;
    fm->height = (litehtml::pixel_t)(fe.ascent + fe.descent);
    fm->x_height = (litehtml::pixel_t)fe.max_x_advance;
    fm->font_size = (litehtml::pixel_t)font->size;
    cairo_restore(m_cr);
    return (litehtml::uint_ptr)font;
  }

  void svg_container::delete_font(litehtml::uint_ptr hFont) { if (hFont) delete (font_item *)hFont; }

  const font_instance *svg_container::get_best_instance(font_item *font)
  {
    if (!font->instances || font->instances->empty()) return nullptr;
    const font_instance *best = nullptr;
    int min_diff = 10000;
    for (const auto &inst : *font->instances)
    {
      int diff = std::abs(inst.weight - font->weight);
      if (diff < min_diff) { min_diff = diff; best = &inst; }
    }
    return best;
  }

  void svg_container::set_font_instance(font_item *font)
  {
    bool set = false;
    const font_instance *best = get_best_instance(font);
    if (best) { cairo_set_font_face(m_cr, best->face); set = true; } 
    if (!set)
    {
      cairo_select_font_face(m_cr, font->family.c_str(),
                             font->style == litehtml::font_style_italic ? CAIRO_FONT_SLANT_ITALIC : CAIRO_FONT_SLANT_NORMAL,
                             font->weight > 400 ? CAIRO_FONT_WEIGHT_BOLD : CAIRO_FONT_WEIGHT_NORMAL);
    }
    cairo_matrix_t font_matrix;
    cairo_matrix_init_scale(&font_matrix, (double)font->size, (double)font->size);
    if (font->style == litehtml::font_style_italic && (!best || !best->italic))
    {
      cairo_matrix_t shear; cairo_matrix_init_identity(&shear); shear.xy = -0.212;
      cairo_matrix_multiply(&font_matrix, &font_matrix, &shear);
    }
    cairo_set_font_matrix(m_cr, &font_matrix);
  }

  litehtml::pixel_t svg_container::text_width(const char *text, litehtml::uint_ptr hFont)
  {
    if (!hFont) return 0;
    font_item *font = (font_item *)hFont;
    cairo_save(m_cr);
    set_font_instance(font);
    double width = 0;
    const char *p = text;
    while (*p)
    {
      uint32_t unicode = decode_utf8(&p);
      cairo_glyph_t glyph;
      if (get_glyph(font, unicode, &glyph))
      {
        cairo_text_extents_t te;
        cairo_glyph_extents(m_cr, &glyph, 1, &te);
        width += te.x_advance;
      }
    }
    cairo_restore(m_cr);
    return (litehtml::pixel_t)width;
  }

  void svg_container::split_text(const char *text, const std::function<void(const char *)> &on_word, const std::function<void(const char *)> &on_space)
  {
    std::string word;
    const char *p = text;
    while (*p)
    {
      const char *prev_p = p;
      uint32_t c = decode_utf8(&p);
      std::string s(prev_p, p - prev_p);
      if (c <= ' ' && (c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f'))
      {
        if (!word.empty()) { on_word(word.c_str()); word.clear(); } 
        on_space(s.c_str());
      }
      else if (is_cjk(c))
      {
        if (is_no_break_before(c) && !word.empty()) word += s;
        else
        {
          if (!word.empty()) { on_word(word.c_str()); word.clear(); } 
          if (is_no_break_after(c)) word = s; else on_word(s.c_str());
        }
      }
      else word.append(s);
    }
    if (!word.empty()) on_word(word.c_str());
  }

  bool svg_container::get_glyph(font_item *font, uint32_t unicode, cairo_glyph_t *glyph)
  {
    const font_instance *best = get_best_instance(font);
    if (best && FT_Get_Char_Index(best->ft_face, unicode) != 0)
    {
      cairo_set_font_face(m_cr, best->face);
      glyph->index = FT_Get_Char_Index(best->ft_face, unicode);
      glyph->x = glyph->y = 0;
      return true;
    }
    cairo_select_font_face(m_cr, font->family.c_str(),
                           font->style == litehtml::font_style_italic ? CAIRO_FONT_SLANT_ITALIC : CAIRO_FONT_SLANT_NORMAL,
                           font->weight > 400 ? CAIRO_FONT_WEIGHT_BOLD : CAIRO_FONT_WEIGHT_NORMAL);
    cairo_scaled_font_t *scaled = cairo_get_scaled_font(m_cr);
    cairo_glyph_t *glyphs = NULL; int num_glyphs = 0;
    char utf8[5] = {0};
    if (unicode < 0x80) utf8[0] = unicode;
    else if (unicode < 0x800) { utf8[0] = 0xC0 | (unicode >> 6); utf8[1] = 0x80 | (unicode & 0x3F); }
    else if (unicode < 0x10000) { utf8[0] = 0xE0 | (unicode >> 12); utf8[1] = 0x80 | ((unicode >> 6) & 0x3F); utf8[2] = 0x80 | (unicode & 0x3F); }
    else { utf8[0] = 0xF0 | (unicode >> 18); utf8[1] = 0x80 | ((unicode >> 12) & 0x3F); utf8[2] = 0x80 | ((unicode >> 6) & 0x3F); utf8[3] = 0x80 | (unicode & 0x3F); } 
    if (cairo_scaled_font_text_to_glyphs(scaled, 0, 0, utf8, -1, &glyphs, &num_glyphs, NULL, NULL, NULL) == CAIRO_STATUS_SUCCESS)
    {
      if (num_glyphs > 0) { *glyph = glyphs[0]; cairo_glyph_free(glyphs); return true; } 
      cairo_glyph_free(glyphs);
    }
    return false;
  }

  void svg_container::draw_text(litehtml::uint_ptr hdc, const char *text, litehtml::uint_ptr hFont, litehtml::web_color color, const litehtml::position &pos)
  {
    if (!hFont) return;
    font_item *font = (font_item *)hFont;
    cairo_save(m_cr);
    cairo_font_extents_t fe;
    set_font_instance(font);
    cairo_font_extents(m_cr, &fe);
    const font_instance *best = get_best_instance(font);
    bool need_embolden = (font->weight > 500 && (!best || best->weight <= 500));

    auto draw_glyphs = [&](double off_x, double off_y, litehtml::web_color c) { 
      cairo_save(m_cr);
      cairo_set_source_rgba(m_cr, c.red / 255.0, c.green / 255.0, c.blue / 255.0, c.alpha / 255.0);
      double cur_x = (double)pos.x + off_x;
      double cur_y = (double)pos.y + fe.ascent + off_y;
      const char *p = text;
      while (*p)
      {
        uint32_t unicode = decode_utf8(&p);
        cairo_glyph_t glyph;
        if (get_glyph(font, unicode, &glyph))
        {
          glyph.x = cur_x; glyph.y = cur_y;
          if (need_embolden && best)
          {
            cairo_save(m_cr); cairo_glyph_path(m_cr, &glyph, 1); cairo_fill_preserve(m_cr);
            cairo_set_line_width(m_cr, (double)font->size * 0.04); cairo_stroke(m_cr);
            cairo_restore(m_cr);
          }
          else cairo_show_glyphs(m_cr, &glyph, 1);
          cairo_text_extents_t te;
          cairo_glyph_extents(m_cr, &glyph, 1, &te);
          cur_x += te.x_advance;
        }
      }
      cairo_restore(m_cr);
      return cur_x - off_x;
    };

    for (auto it = font->text_shadow.rbegin(); it != font->text_shadow.rend(); ++it)
    {
      const auto &shadow = *it;
      double blur = (double)shadow.blur.val(), off_x = (double)shadow.x.val(), off_y = (double)shadow.y.val();
      if (blur < 0.1) draw_glyphs(off_x, off_y, shadow.color);
      else
      {
        int steps = (int)std::clamp(blur * 1.5, 5.0, 20.0);
        for (int i = 0; i < steps; ++i)
        {
          double ratio = (double)i / (double)(steps - 1), x_val = (ratio * 2.0 - 1.0) * 1.5, weight = std::exp(-x_val * x_val);
          double alpha_scale = weight * (2.0 / steps);
          litehtml::web_color shadow_col = shadow.color;
          shadow_col.alpha = (unsigned char)std::clamp((double)shadow_col.alpha * alpha_scale, 0.0, 255.0);
          double total_ext = (ratio * 2.0 - 1.0) * blur;
          draw_glyphs(off_x + total_ext * 0.5, off_y + total_ext * 0.5, shadow_col);
        }
      }
    }
    double final_cur_x = draw_glyphs(0, 0, color);

    if (font->decoration != litehtml::text_decoration_line_none)
    {
      double line_thickness = std::abs(font->underline_thickness);
      if (line_thickness <= 0) line_thickness = std::max(1.0, (double)font->size / 15.0);
      if (!font->decoration_thickness.is_predefined()) line_thickness = font->decoration_thickness.val();
      cairo_set_line_width(m_cr, line_thickness);
      litehtml::web_color d_color = font->decoration_color;
      if (d_color == litehtml::web_color::current_color) d_color = color;
      cairo_set_source_rgba(m_cr, d_color.red / 255.0, d_color.green / 255.0, d_color.blue / 255.0, d_color.alpha / 255.0);
      if (font->decoration_style == litehtml::text_decoration_style_dotted) { double dashes[] = {line_thickness, line_thickness * 2.0}; cairo_set_dash(m_cr, dashes, 2, 0); cairo_set_line_cap(m_cr, CAIRO_LINE_CAP_ROUND); } 
      else if (font->decoration_style == litehtml::text_decoration_style_dashed) { double dashes[] = {line_thickness * 4.0, line_thickness * 2.0}; cairo_set_dash(m_cr, dashes, 2, 0); }
      auto draw_line = [&](double x1, double y1, double x2, double y2)
      {
        if (font->decoration_style == litehtml::text_decoration_style_double)
        {
          cairo_save(m_cr); cairo_move_to(m_cr, x1, y1 - line_thickness); cairo_line_to(m_cr, x2, y2 - line_thickness); cairo_stroke(m_cr);
          cairo_move_to(m_cr, x1, y1 + line_thickness); cairo_line_to(m_cr, x2, y2 + line_thickness); cairo_stroke(m_cr); cairo_restore(m_cr);
        }
        else { cairo_move_to(m_cr, x1, y1); cairo_line_to(m_cr, x2, y2); cairo_stroke(m_cr); } 
      };
      double cur_y = (double)pos.y + fe.ascent;
      if (font->decoration & litehtml::text_decoration_line_underline)
      {
        double offset = -font->underline_position; if (offset <= 0) offset = line_thickness * 1.5;
        if (!font->underline_offset.is_predefined()) offset = font->underline_offset.val();
        double underline_y = cur_y + offset; draw_line(pos.x, underline_y, final_cur_x, underline_y);
      }
      if (font->decoration & litehtml::text_decoration_line_overline) draw_line(pos.x, (double)pos.y, final_cur_x, (double)pos.y);
      if (font->decoration & litehtml::text_decoration_line_line_through)
      {
        double offset = font->strikeout_position; if (offset <= 0) offset = fe.ascent * 0.3;
        double strike_y = cur_y - offset; draw_line(pos.x, strike_y, final_cur_x, strike_y);
      }
    }
    cairo_restore(m_cr);
  }

  void svg_container::load_image(const char* src, const char* baseurl, bool redraw_on_ready) {
    if (!src) return;
    std::string s(src); if (m_images.count(s)) return;
    if (s.substr(0, 5) != "data:") return;
    size_t comma = s.find(','); if (comma == std::string::npos) return;
    std::string data_part = s.substr(comma + 1); std::vector<unsigned char> decoded = decode_base64(data_part); 
    if (decoded.empty()) return;
    int w = 0, h = 0;
    const char* mime = nullptr;
    if (get_png_size(decoded.data(), decoded.size(), w, h)) mime = CAIRO_MIME_TYPE_PNG;
    else if (get_jpeg_size(decoded.data(), decoded.size(), w, h)) mime = CAIRO_MIME_TYPE_JPEG;
    if (mime && w > 0 && h > 0) {
      cairo_surface_t* surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
      unsigned char* pix = cairo_image_surface_get_data(surface);
      if (pix) pix[3] = 1; 
      cairo_surface_mark_dirty(surface);
      auto& img = m_images[s];
      img.width = w; img.height = h;
      img.raw_data = std::move(decoded);
      img.surface = surface;
      cairo_surface_set_mime_data(img.surface, mime, img.raw_data.data(), (unsigned long)img.raw_data.size(), nullptr, nullptr);
    }
  }

  void svg_container::get_image_size(const char* src, const char* baseurl, litehtml::size& sz) {
    if (!src) return;
    auto it = m_images.find(src); if (it != m_images.end()) { sz.width = it->second.width; sz.height = it->second.height; }
  }

  void svg_container::draw_image(litehtml::uint_ptr hdc, const litehtml::background_layer& layer, const std::string& url, const std::string& base_url) {
    auto it = m_images.find(url); if (it == m_images.end()) return;
    cairo_save(m_cr); cairo_rectangle(m_cr, (double)layer.border_box.x, (double)layer.border_box.y, (double)layer.border_box.width, (double)layer.border_box.height); cairo_clip(m_cr);
    double sx = (double)layer.border_box.width / (double)it->second.width, sy = (double)layer.border_box.height / (double)it->second.height;
    cairo_translate(m_cr, (double)layer.border_box.x, (double)layer.border_box.y); cairo_scale(m_cr, sx, sy);
    cairo_set_source_surface(m_cr, it->second.surface, 0, 0); cairo_paint(m_cr); cairo_restore(m_cr);
  }

  litehtml::pixel_t svg_container::pt_to_px(float pt) const { return (litehtml::pixel_t)(pt * 1.33333333f); }
  litehtml::pixel_t svg_container::get_default_font_size() const { return 16; }
  const char *svg_container::get_default_font_name() const { return m_default_font.c_str(); }

  void svg_container::rounded_rectangle(cairo_t *cr, double x, double y, double w, double h, const litehtml::border_radiuses &radius)
  {
    if (w <= 0 || h <= 0) return;
    cairo_new_path(cr); add_rounded_path(cr, x, y, w, h, radius, true); cairo_close_path(cr);
  }

  void svg_container::add_rounded_path(cairo_t *cr, double x, double y, double w, double h, const litehtml::border_radiuses &radius, bool clockwise)
  {
    if (w <= 0 || h <= 0) return;
    double r_tl_x = std::min((double)radius.top_left_x, w / 2.0), r_tl_y = std::min((double)radius.top_left_y, h / 2.0);
    double r_tr_x = std::min((double)radius.top_right_x, w / 2.0), r_tr_y = std::min((double)radius.top_right_y, h / 2.0);
    double r_br_x = std::min((double)radius.bottom_right_x, w / 2.0), r_br_y = std::min((double)radius.bottom_right_y, h / 2.0);
    double r_bl_x = std::min((double)radius.bottom_left_x, w / 2.0), r_bl_y = std::min((double)radius.bottom_left_y, h / 2.0);
    auto add_arc = [&](double cx, double cy, double rx, double ry, double a1, double a2, bool cw)
    {
      if (rx <= 0 || ry <= 0) { cairo_line_to(cr, cx, cy); return; } 
      cairo_save(cr); cairo_translate(cr, cx, cy); cairo_scale(cr, rx, ry);
      if (cw) cairo_arc(cr, 0, 0, 1.0, a1, a2); else cairo_arc_negative(cr, 0, 0, 1.0, a1, a2);
      cairo_restore(cr);
    };
    if (clockwise)
    {
      cairo_move_to(cr, x + r_tl_x, y); add_arc(x + w - r_tr_x, y + r_tr_y, r_tr_x, r_tr_y, -M_PI / 2, 0, true);
      add_arc(x + w - r_br_x, y + h - r_br_y, r_br_x, r_br_y, 0, M_PI / 2, true);
      add_arc(x + r_bl_x, y + h - r_bl_y, r_bl_x, r_bl_y, M_PI / 2, M_PI, true);
      add_arc(x + r_tl_x, y + r_tl_y, r_tl_x, r_tl_y, M_PI, 3 * M_PI / 2, true);
    }
    else
    {
      cairo_move_to(cr, x + r_tl_x, y); add_arc(x + r_tl_x, y + r_tl_y, r_tl_x, r_tl_y, 3 * M_PI / 2, M_PI, false);
      add_arc(x + r_bl_x, y + h - r_bl_y, r_bl_x, r_bl_y, M_PI, M_PI / 2, false);
      add_arc(x + w - r_br_x, y + h - r_br_y, r_br_x, r_br_y, M_PI / 2, 0, false);
      add_arc(x + w - r_tr_x, y + r_tr_y, r_tr_x, r_tr_y, 0, -M_PI / 2, false);
    }
  }

  void svg_container::draw_solid_fill(litehtml::uint_ptr hdc, const litehtml::background_layer &layer, const litehtml::web_color &color)
  {
    cairo_save(m_cr); cairo_set_source_rgba(m_cr, color.red / 255.0, color.green / 255.0, color.blue / 255.0, color.alpha / 255.0);
    litehtml::position pos = layer.border_box; double bleed = 0.2; cairo_new_path(m_cr);
    rounded_rectangle(m_cr, (double)pos.x - bleed, (double)pos.y - bleed, (double)pos.width + bleed * 2.0, (double)pos.height + bleed * 2.0, layer.border_radius);
    cairo_fill(m_cr); cairo_restore(m_cr);
  }

  void svg_container::draw_borders(litehtml::uint_ptr hdc, const litehtml::borders &borders, const litehtml::position &draw_pos, bool root)
  {
    if (borders.top.width <= 0 && borders.bottom.width <= 0 && borders.left.width <= 0 && borders.right.width <= 0) return;
    cairo_save(m_cr); rounded_rectangle(m_cr, draw_pos.x, draw_pos.y, draw_pos.width, draw_pos.height, borders.radius);
    litehtml::border_radiuses inner_radius = borders.radius;
    inner_radius.top_left_x = std::max(0.0f, borders.radius.top_left_x - (float)borders.left.width);
    inner_radius.top_left_y = std::max(0.0f, borders.radius.top_left_y - (float)borders.top.width);
    inner_radius.top_right_x = std::max(0.0f, borders.radius.top_right_x - (float)borders.right.width);
    inner_radius.top_right_y = std::max(0.0f, borders.radius.top_right_y - (float)borders.top.width);
    inner_radius.bottom_left_x = std::max(0.0f, borders.radius.bottom_left_x - (float)borders.left.width);
    inner_radius.bottom_left_y = std::max(0.0f, borders.radius.bottom_left_y - (float)borders.bottom.width);
    inner_radius.bottom_right_x = std::max(0.0f, borders.radius.bottom_right_x - (float)borders.right.width);
    inner_radius.bottom_right_y = std::max(0.0f, borders.radius.bottom_right_y - (float)borders.bottom.width);
    add_rounded_path(m_cr, (double)draw_pos.x + borders.left.width, (double)draw_pos.y + borders.top.width, (double)draw_pos.width - borders.left.width - borders.right.width, (double)draw_pos.height - borders.top.width - borders.bottom.width, inner_radius, false);
    cairo_close_path(m_cr); cairo_clip(m_cr);
    double x = (double)draw_pos.x, y = (double)draw_pos.y, w = (double)draw_pos.width, h = (double)draw_pos.height, xc = x + w / 2.0, yc = y + h / 2.0;
    auto fill_side_quadrant = [&](const litehtml::border &side, double x1, double y1, double x2, double y2)
    {
      if (side.width <= 0) return;
      cairo_save(m_cr); cairo_new_path(m_cr); cairo_move_to(m_cr, x1, y1); cairo_line_to(m_cr, x2, y2); cairo_line_to(m_cr, xc, yc); cairo_close_path(m_cr); cairo_clip(m_cr);
      cairo_set_source_rgba(m_cr, side.color.red / 255.0, side.color.green / 255.0, side.color.blue / 255.0, side.color.alpha / 255.0);
      cairo_rectangle(m_cr, x, y, w, h); cairo_fill(m_cr); cairo_restore(m_cr);
    };
    fill_side_quadrant(borders.top, x, y, x + w, y); fill_side_quadrant(borders.right, x + w, y, x + w, y + h);
    fill_side_quadrant(borders.bottom, x + w, y + h, x, y + h); fill_side_quadrant(borders.left, x, y + h, x, y);
    cairo_restore(m_cr);
  }

  void svg_container::set_clip(const litehtml::position &pos, const litehtml::border_radiuses &bdr_radius)
  {
    cairo_save(m_cr); m_clip_stack.push_back({pos, bdr_radius});
    if (pos.x == 0 && pos.y == 0 && pos.width >= m_width && pos.height >= m_height) return;
    double exp = 0.5; litehtml::border_radiuses expanded_radius = bdr_radius;
    if (expanded_radius.top_left_x > 0) expanded_radius.top_left_x += (litehtml::pixel_t)exp;
    if (expanded_radius.top_left_y > 0) expanded_radius.top_left_y += (litehtml::pixel_t)exp;
    if (expanded_radius.top_right_x > 0) expanded_radius.top_right_x += (litehtml::pixel_t)exp;
    if (expanded_radius.top_right_y > 0) expanded_radius.top_right_y += (litehtml::pixel_t)exp;
    if (expanded_radius.bottom_left_x > 0) expanded_radius.bottom_left_x += (litehtml::pixel_t)exp;
    if (expanded_radius.bottom_left_y > 0) expanded_radius.bottom_left_y += (litehtml::pixel_t)exp;
    if (expanded_radius.bottom_right_x > 0) expanded_radius.bottom_right_x += (litehtml::pixel_t)exp;
    if (expanded_radius.bottom_right_y > 0) expanded_radius.bottom_right_y += (litehtml::pixel_t)exp;
    cairo_new_path(m_cr); rounded_rectangle(m_cr, (double)pos.x - exp, (double)pos.y - exp, (double)pos.width + exp * 2.0, (double)pos.height + exp * 2.0, expanded_radius);
    cairo_clip(m_cr);
  }

  void svg_container::del_clip() { if (!m_clip_stack.empty()) m_clip_stack.pop_back(); cairo_restore(m_cr); }
  void svg_container::get_viewport(litehtml::position &pos) const { pos.x = 0; pos.y = 0; pos.width = m_width; pos.height = m_height; }

  static void add_gradient_stops(cairo_pattern_t *pat, const litehtml::background_layer::gradient_base &grad)
  {
    for (const auto &stop : grad.color_points)
    {
      cairo_pattern_add_color_stop_rgba(pat, (double)stop.offset, stop.color.red / 255.0, stop.color.green / 255.0, stop.color.blue / 255.0, stop.color.alpha / 255.0);
    }
  }

  void svg_container::draw_linear_gradient(litehtml::uint_ptr hdc, const litehtml::background_layer &layer, const litehtml::background_layer::linear_gradient &gradient)
  {
    cairo_save(m_cr); litehtml::position pos = layer.border_box;
    cairo_pattern_t *pat = cairo_pattern_create_linear(gradient.start.x, gradient.start.y, gradient.end.x, gradient.end.y);
    add_gradient_stops(pat, gradient); cairo_pattern_set_extend(pat, CAIRO_EXTEND_PAD);
    rounded_rectangle(m_cr, pos.x, pos.y, pos.width, pos.height, layer.border_radius);
    cairo_set_source(m_cr, pat); cairo_fill(m_cr); cairo_pattern_destroy(pat); cairo_restore(m_cr);
  }

  void svg_container::draw_radial_gradient(litehtml::uint_ptr hdc, const litehtml::background_layer &layer, const litehtml::background_layer::radial_gradient &gradient)
  {
    cairo_save(m_cr); litehtml::position pos = layer.border_box;
    double cx = gradient.position.x, cy = gradient.position.y, rx = (double)gradient.radius.x, ry = (double)gradient.radius.y;
    if (rx > 0 && ry > 0)
    {
      cairo_pattern_t *pat = cairo_pattern_create_radial(0, 0, 0, 0, 0, 1.0);
      cairo_matrix_t mat; cairo_matrix_init_scale(&mat, 1.0 / rx, 1.0 / ry); cairo_matrix_translate(&mat, -cx, -cy);
      cairo_pattern_set_matrix(pat, &mat); add_gradient_stops(pat, gradient); cairo_pattern_set_extend(pat, CAIRO_EXTEND_PAD);
      rounded_rectangle(m_cr, pos.x, pos.y, pos.width, pos.height, layer.border_radius);
      cairo_set_source(m_cr, pat); cairo_fill(m_cr); cairo_pattern_destroy(pat);
    }
    cairo_restore(m_cr);
  }

  void svg_container::draw_conic_gradient(litehtml::uint_ptr hdc, const litehtml::background_layer &layer, const litehtml::background_layer::conic_gradient &gradient)
  {
    if (!gradient.color_points.empty()) draw_solid_fill(hdc, layer, gradient.color_points[0].color);
  }

  void svg_container::draw_box_shadow(litehtml::uint_ptr hdc, const litehtml::shadow_vector &shadows, const litehtml::position &pos, const litehtml::border_radiuses &radius, bool inset_pass)
  {
    if (shadows.empty()) return;
    for (const auto &shadow : shadows)
    {
      if (shadow.inset != inset_pass) continue;
      double blur = (double)shadow.blur.val(), spread = (double)shadow.spread.val(), off_x = (double)shadow.x.val(), off_y = (double)shadow.y.val();
      double r = shadow.color.red / 255.0, g = shadow.color.green / 255.0, b = shadow.color.blue / 255.0, a_orig = shadow.color.alpha / 255.0;    
      if (a_orig <= 0) continue;
      cairo_save(m_cr);
      if (shadow.inset) { rounded_rectangle(m_cr, (double)pos.x, (double)pos.y, (double)pos.width, (double)pos.height, radius); cairo_clip(m_cr); } 
      else
      {
        cairo_new_path(m_cr); cairo_set_fill_rule(m_cr, CAIRO_FILL_RULE_EVEN_ODD); double margin = blur + spread + 1000.0;
        cairo_rectangle(m_cr, (double)pos.x + off_x - margin, (double)pos.y + off_y - margin, (double)pos.width + margin * 2.0, (double)pos.height + margin * 2.0);
        add_rounded_path(m_cr, (double)pos.x, (double)pos.y, (double)pos.width, (double)pos.height, radius, true); cairo_clip(m_cr);
      }
      if (blur < 0.1)
      {
        cairo_set_source_rgba(m_cr, r, g, b, a_orig);
        if (shadow.inset)
        {
          cairo_set_fill_rule(m_cr, CAIRO_FILL_RULE_WINDING); cairo_rectangle(m_cr, (double)pos.x - 500.0, (double)pos.y - 500.0, (double)pos.width + 1000.0, (double)pos.height + 1000.0);
          double total_ext = spread, h_x = (double)pos.x + off_x + total_ext, h_y = (double)pos.y + off_y + total_ext, h_w = (double)pos.width - total_ext * 2.0, h_h = (double)pos.height - total_ext * 2.0;
          if (h_w > 0 && h_h > 0)
          {
            litehtml::border_radiuses sr = radius;
            sr.top_left_x = (litehtml::pixel_t)std::max(0.0, (double)radius.top_left_x - total_ext); sr.top_left_y = (litehtml::pixel_t)std::max(0.0, (double)radius.top_left_y - total_ext);
            sr.top_right_x = (litehtml::pixel_t)std::max(0.0, (double)radius.top_right_x - total_ext); sr.top_right_y = (litehtml::pixel_t)std::max(0.0, (double)radius.top_right_y - total_ext);
            sr.bottom_left_x = (litehtml::pixel_t)std::max(0.0, (double)radius.bottom_left_x - total_ext); sr.bottom_left_y = (litehtml::pixel_t)std::max(0.0, (double)radius.bottom_left_y - total_ext);
            sr.bottom_right_x = (litehtml::pixel_t)std::max(0.0, (double)radius.bottom_right_x - total_ext); sr.bottom_right_y = (litehtml::pixel_t)std::max(0.0, (double)radius.bottom_right_y - total_ext);
            add_rounded_path(m_cr, h_x, h_y, h_w, h_h, sr, false);
          }
          cairo_fill(m_cr);
        }
        else
        {
          double total_ext = spread, x = (double)pos.x + off_x - total_ext, y = (double)pos.y + off_y - total_ext, w = (double)pos.width + total_ext * 2.0, h = (double)pos.height + total_ext * 2.0;
          litehtml::border_radiuses sr = radius; sr.top_left_x += (litehtml::pixel_t)total_ext; sr.top_left_y += (litehtml::pixel_t)total_ext; sr.top_right_x += (litehtml::pixel_t)total_ext; sr.top_right_y += (litehtml::pixel_t)total_ext;
          sr.bottom_left_x += (litehtml::pixel_t)total_ext; sr.bottom_left_y += (litehtml::pixel_t)total_ext; sr.bottom_right_x += (litehtml::pixel_t)total_ext; sr.bottom_right_y += (litehtml::pixel_t)total_ext;
          add_rounded_path(m_cr, x, y, w, h, sr, true); cairo_fill(m_cr);
        }
      }
      else
      {
        int steps = (int)std::clamp(blur * 2.0, 10.0, 60.0);
        for (int i = 0; i < steps; ++i)
        {
          double ratio = (double)i / (double)(steps - 1), x_val = (ratio * 2.0 - 1.0) * 1.5, weight = std::exp(-x_val * x_val);
          double alpha = a_orig * weight * (3.0 / steps); if (alpha > a_orig) alpha = a_orig;
          double total_ext = spread + (ratio * 2.0 - 1.0) * blur; litehtml::border_radiuses sr = radius;
          if (shadow.inset)
          {
            cairo_set_source_rgba(m_cr, r, g, b, alpha); cairo_set_fill_rule(m_cr, CAIRO_FILL_RULE_WINDING); cairo_new_path(m_cr);
            cairo_rectangle(m_cr, (double)pos.x - 500.0, (double)pos.y - 500.0, (double)pos.width + 1000.0, (double)pos.height + 1000.0);
            double h_x = (double)pos.x + off_x + total_ext, h_y = (double)pos.y + off_y + total_ext, h_w = (double)pos.width - total_ext * 2.0, h_h = (double)pos.height - total_ext * 2.0;
            if (h_w > 0 && h_h > 0)
            {
              sr.top_left_x = (litehtml::pixel_t)std::max(0.0, (double)radius.top_left_x - total_ext); sr.top_left_y = (litehtml::pixel_t)std::max(0.0, (double)radius.top_left_y - total_ext);
              sr.top_right_x = (litehtml::pixel_t)std::max(0.0, (double)radius.top_right_x - total_ext); sr.top_right_y = (litehtml::pixel_t)std::max(0.0, (double)radius.top_right_y - total_ext);
              sr.bottom_left_x = (litehtml::pixel_t)std::max(0.0, (double)radius.bottom_left_x - total_ext); sr.bottom_left_y = (litehtml::pixel_t)std::max(0.0, (double)radius.bottom_left_y - total_ext);
              sr.bottom_right_x = (litehtml::pixel_t)std::max(0.0, (double)radius.bottom_right_x - total_ext); sr.bottom_right_y = (litehtml::pixel_t)std::max(0.0, (double)radius.bottom_right_y - total_ext);
              add_rounded_path(m_cr, h_x, h_y, h_w, h_h, sr, false);
            }
            cairo_fill(m_cr);
          }
          else
          {
            double x = (double)pos.x + off_x - total_ext, y = (double)pos.y + off_y - total_ext, w = (double)pos.width + total_ext * 2.0, h = (double)pos.height + total_ext * 2.0;
            sr.top_left_x = (litehtml::pixel_t)std::max(0.0, (double)radius.top_left_x + total_ext); sr.top_left_y = (litehtml::pixel_t)std::max(0.0, (double)radius.top_left_y + total_ext);
            sr.top_right_x = (litehtml::pixel_t)std::max(0.0, (double)radius.top_right_x + total_ext); sr.top_right_y = (litehtml::pixel_t)std::max(0.0, (double)radius.top_right_y + total_ext);
            sr.bottom_left_x = (litehtml::pixel_t)std::max(0.0, (double)radius.bottom_left_x + total_ext); sr.bottom_left_y = (litehtml::pixel_t)std::max(0.0, (double)radius.bottom_left_y + total_ext);
            sr.bottom_right_x = (litehtml::pixel_t)std::max(0.0, (double)radius.bottom_right_x + total_ext); sr.bottom_right_y = (litehtml::pixel_t)std::max(0.0, (double)radius.bottom_right_y + total_ext);
            cairo_set_source_rgba(m_cr, r, g, b, alpha); cairo_new_path(m_cr); add_rounded_path(m_cr, x, y, w, h, sr, true); cairo_fill(m_cr);
          }
        }
      }
      cairo_restore(m_cr);
    }
  }

  void svg_container::get_media_features(litehtml::media_features &features) const { features.type = litehtml::media_type_screen; features.width = (litehtml::pixel_t)m_width; features.height = (litehtml::pixel_t)m_height; }
  void svg_container::get_language(litehtml::string &language, litehtml::string &culture) const { language = "ja"; culture = "ja_JP"; }
}