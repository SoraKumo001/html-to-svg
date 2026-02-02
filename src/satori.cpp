#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "satori.h"
#include <litehtml.h>
#include <litehtml/master_css.h>
#include <cairo.h>
#include <cairo-svg.h>
#include <cairo-ft.h>
#include <ft2build.h>
#include FT_FREETYPE_H
#include <iostream>
#include <map>
#include <vector>
#include <cmath>
#include <algorithm>
#include <set>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

struct font_instance {
    cairo_font_face_t* face;
    FT_Face ft_face;
    int weight;
    bool italic;
};

struct font_item {
    std::string family;
    int size;
    litehtml::font_style style;
    int weight;
    int decoration;
    const std::vector<font_instance>* instances = nullptr;
};

class svg_container : public litehtml::document_container {
    cairo_t* m_cr;
    int m_width;
    int m_height;
    std::string m_default_font;
    const std::map<std::string, std::vector<font_instance>>& m_custom_fonts;

public:
    svg_container(cairo_t* cr, int width, int height, const std::string& default_font, const std::map<std::string, std::vector<font_instance>>& custom_fonts)
        : m_cr(cr), m_width(width), m_height(height), m_default_font(default_font), m_custom_fonts(custom_fonts) {}

    litehtml::uint_ptr create_font(const litehtml::font_description& desc, const litehtml::document* doc, litehtml::font_metrics* fm) override {
        font_item* font = new font_item;
        font->family = desc.family;
        if (font->family == "sans-serif" || font->family == "serif" || font->family == "monospace" || font->family == "") {
             font->family = m_default_font;
        }
        font->size = desc.size;
        font->style = desc.style;
        font->weight = desc.weight;
        font->decoration = desc.decoration_line;

        auto it = m_custom_fonts.find(font->family);
        if (it != m_custom_fonts.end()) {
            font->instances = &it->second;
        }

        cairo_save(m_cr);
        set_font_instance(font);

        cairo_font_extents_t fe;
        cairo_font_extents(m_cr, &fe);
        fm->ascent = (litehtml::pixel_t)fe.ascent;
        fm->descent = (litehtml::pixel_t)fe.descent;
        fm->height = (litehtml::pixel_t)(fe.ascent + fe.descent);
        fm->x_height = (litehtml::pixel_t)fe.max_x_advance;

        cairo_restore(m_cr);
        return (litehtml::uint_ptr)font;
    }

    void delete_font(litehtml::uint_ptr hFont) override {
        if (hFont) delete (font_item*)hFont;
    }

    void set_font_instance(font_item* font) {
        bool set = false;
        if (font->instances && !font->instances->empty()) {
            const font_instance* best = nullptr;
            int min_diff = 10000;
            for (const auto& inst : *font->instances) {
                int diff = std::abs(inst.weight - font->weight);
                if (diff < min_diff) { min_diff = diff; best = &inst; }
            }
            if (best) {
                cairo_set_font_face(m_cr, best->face);
                set = true;
            }
        }
        if (!set) {
            cairo_select_font_face(m_cr, "Meiryo",
                font->style == litehtml::font_style_italic ? CAIRO_FONT_SLANT_ITALIC : CAIRO_FONT_SLANT_NORMAL,
                font->weight > 400 ? CAIRO_FONT_WEIGHT_BOLD : CAIRO_FONT_WEIGHT_NORMAL);
        }
        cairo_set_font_size(m_cr, (double)font->size);
    }

    litehtml::pixel_t text_width(const char* text, litehtml::uint_ptr hFont) override {
        if (!hFont) return 0;
        font_item* font = (font_item*)hFont;
        cairo_save(m_cr);
        set_font_instance(font);

        double width = 0;
        const char* p = text;
        while (*p) {
            uint32_t unicode = decode_utf8(&p);
            cairo_glyph_t glyph;
            if (get_glyph(font, unicode, &glyph)) {
                cairo_text_extents_t te;
                cairo_glyph_extents(m_cr, &glyph, 1, &te);
                width += te.x_advance;
            }
        }

        cairo_restore(m_cr);
        return (litehtml::pixel_t)width;
    }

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

    void split_text(const char* text, const std::function<void(const char*)>& on_word, const std::function<void(const char*)>& on_space) override {
        std::string word;
        const char* p = text;
        while (*p) {
            const char* prev_p = p;
            uint32_t c = decode_utf8(&p);
            std::string s(prev_p, p - prev_p);

            if (c <= ' ' && (c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f')) {
                if (!word.empty()) { on_word(word.c_str()); word.clear(); }
                on_space(s.c_str());
            } else if (is_cjk(c)) {
                if (is_no_break_before(c) && !word.empty()) {
                    word += s;
                } else {
                    if (!word.empty()) { on_word(word.c_str()); word.clear(); }
                    if (is_no_break_after(c)) {
                        word = s;
                    } else {
                        on_word(s.c_str());
                    }
                }
            } else {
                word.append(s);
            }
        }
        if (!word.empty()) on_word(word.c_str());
    }

    bool get_glyph(font_item* font, uint32_t unicode, cairo_glyph_t* glyph) {
        if (font->instances) {
            const font_instance* best = nullptr;
            int min_diff = 10000;
            for (const auto& inst : *font->instances) {
                int diff = std::abs(inst.weight - font->weight);
                if (diff < min_diff) { min_diff = diff; best = &inst; }
            }
            if (best && FT_Get_Char_Index(best->ft_face, unicode) != 0) {
                cairo_set_font_face(m_cr, best->face);
                glyph->index = FT_Get_Char_Index(best->ft_face, unicode);
                glyph->x = 0; glyph->y = 0;
                return true;
            }
            for (const auto& inst : *font->instances) {
                if (FT_Get_Char_Index(inst.ft_face, unicode) != 0) {
                    cairo_set_font_face(m_cr, inst.face);
                    glyph->index = FT_Get_Char_Index(inst.ft_face, unicode);
                    glyph->x = 0; glyph->y = 0;
                    return true;
                }
            }
        }
        cairo_select_font_face(m_cr, "Meiryo",
            font->style == litehtml::font_style_italic ? CAIRO_FONT_SLANT_ITALIC : CAIRO_FONT_SLANT_NORMAL,
            font->weight > 400 ? CAIRO_FONT_WEIGHT_BOLD : CAIRO_FONT_WEIGHT_NORMAL);

        cairo_scaled_font_t* scaled = cairo_get_scaled_font(m_cr);
        cairo_glyph_t* glyphs = NULL;
        int num_glyphs = 0;
        char utf8[5] = {0};
        if (unicode < 0x80) utf8[0] = unicode;
        else if (unicode < 0x800) { utf8[0] = 0xC0 | (unicode >> 6); utf8[1] = 0x80 | (unicode & 0x3F); }
        else if (unicode < 0x10000) { utf8[0] = 0xE0 | (unicode >> 12); utf8[1] = 0x80 | ((unicode >> 6) & 0x3F); utf8[2] = 0x80 | (unicode & 0x3F); }
        else { utf8[0] = 0xF0 | (unicode >> 18); utf8[1] = 0x80 | ((unicode >> 12) & 0x3F); utf8[2] = 0x80 | ((unicode >> 6) & 0x3F); utf8[3] = 0x80 | (unicode & 0x3F); }

        if (cairo_scaled_font_text_to_glyphs(scaled, 0, 0, utf8, -1, &glyphs, &num_glyphs, NULL, NULL, NULL) == CAIRO_STATUS_SUCCESS) {
            if (num_glyphs > 0) {
                *glyph = glyphs[0];
                cairo_glyph_free(glyphs);
                return true;
            }
            cairo_glyph_free(glyphs);
        }
        return false;
    }

    void draw_text(litehtml::uint_ptr hdc, const char* text, litehtml::uint_ptr hFont, litehtml::web_color color, const litehtml::position& pos) override {
        if (!hFont) return;
        font_item* font = (font_item*)hFont;

        cairo_save(m_cr);
        cairo_set_source_rgba(m_cr, color.red / 255.0, color.green / 255.0, color.blue / 255.0, color.alpha / 255.0);

        cairo_font_extents_t fe;
        set_font_instance(font);
        cairo_font_extents(m_cr, &fe);

        double cur_x = pos.x;
        double cur_y = (double)pos.y + fe.ascent;
        const char* p = text;
        while (*p) {
            uint32_t unicode = decode_utf8(&p);
            cairo_glyph_t glyph;
            if (get_glyph(font, unicode, &glyph)) {
                glyph.x = cur_x;
                glyph.y = cur_y;
                cairo_show_glyphs(m_cr, &glyph, 1);

                cairo_text_extents_t te;
                cairo_glyph_extents(m_cr, &glyph, 1, &te);
                cur_x += te.x_advance;
            }
        }

        // Draw decorations
        if (font->decoration & litehtml::text_decoration_line_underline) {
            double thickness = std::max(1.0, (double)font->size / 15.0);
            cairo_set_line_width(m_cr, thickness);
            cairo_move_to(m_cr, pos.x, cur_y + thickness * 1.5);
            cairo_line_to(m_cr, cur_x, cur_y + thickness * 1.5);
            cairo_stroke(m_cr);
        }
        if (font->decoration & litehtml::text_decoration_line_line_through) {
            double thickness = std::max(1.0, (double)font->size / 15.0);
            cairo_set_line_width(m_cr, thickness);
            double y_off = fe.ascent * 0.6;
            cairo_move_to(m_cr, pos.x, cur_y - y_off);
            cairo_line_to(m_cr, cur_x, cur_y - y_off);
            cairo_stroke(m_cr);
        }
        if (font->decoration & litehtml::text_decoration_line_overline) {
            double thickness = std::max(1.0, (double)font->size / 15.0);
            cairo_set_line_width(m_cr, thickness);
            cairo_move_to(m_cr, pos.x, (double)pos.y);
            cairo_line_to(m_cr, cur_x, (double)pos.y);
            cairo_stroke(m_cr);
        }

        cairo_restore(m_cr);
    }

    litehtml::pixel_t pt_to_px(float pt) const override { return (litehtml::pixel_t)pt; }
    litehtml::pixel_t get_default_font_size() const override { return 16; }
    const char* get_default_font_name() const override { return m_default_font.c_str(); }

    void rounded_rectangle(cairo_t* cr, double x, double y, double w, double h, const litehtml::border_radiuses& radius) {
        if (w <= 0 || h <= 0) return;
        cairo_new_sub_path(cr);
        cairo_arc(cr, x + radius.top_left_x, y + radius.top_left_y, (double)radius.top_left_x, M_PI, 3 * M_PI / 2);
        cairo_arc(cr, x + w - radius.top_right_x, y + radius.top_right_y, (double)radius.top_right_x, -M_PI / 2, 0);
        cairo_arc(cr, x + w - radius.bottom_right_x, y + h - radius.bottom_right_y, (double)radius.bottom_right_x, 0, M_PI / 2);
        cairo_arc(cr, x + radius.bottom_left_x, y + h - radius.bottom_left_y, (double)radius.bottom_left_x, M_PI / 2, M_PI);
        cairo_close_path(cr);
    }

    void draw_solid_fill(litehtml::uint_ptr hdc, const litehtml::background_layer& layer, const litehtml::web_color& color) override {
        cairo_save(m_cr);
        cairo_set_source_rgba(m_cr, color.red / 255.0, color.green / 255.0, color.blue / 255.0, color.alpha / 255.0);
        litehtml::position pos = layer.border_box;
        rounded_rectangle(m_cr, pos.x, pos.y, pos.width, pos.height, layer.border_radius);
        cairo_fill(m_cr);
        cairo_restore(m_cr);
    }

    void draw_borders(litehtml::uint_ptr hdc, const litehtml::borders& borders, const litehtml::position& draw_pos, bool root) override {
        auto border_eq = [](const litehtml::border& b1, const litehtml::border& b2) {
            return b1.width == b2.width && b1.style == b2.style && b1.color == b2.color;
        };
        if (borders.top.width > 0 && border_eq(borders.top, borders.bottom) && border_eq(borders.top, borders.left) && border_eq(borders.top, borders.right)) {
            if (borders.top.style == litehtml::border_style_solid) {
                cairo_save(m_cr);
                cairo_set_source_rgba(m_cr, borders.top.color.red / 255.0, borders.top.color.green / 255.0, borders.top.color.blue / 255.0, borders.top.color.alpha / 255.0);
                cairo_set_line_width(m_cr, borders.top.width);
                double offset = borders.top.width / 2.0;
                rounded_rectangle(m_cr, draw_pos.x + offset, draw_pos.y + offset, draw_pos.width - borders.top.width, draw_pos.height - borders.top.width, borders.radius);
                cairo_stroke(m_cr);
                cairo_restore(m_cr);
                return;
            }
        }
        auto draw_side = [&](const litehtml::border& side, double x1, double y1, double x2, double y2) {
            if (side.width <= 0 || side.style != litehtml::border_style_solid) return;
            cairo_save(m_cr);
            cairo_set_source_rgba(m_cr, side.color.red / 255.0, side.color.green / 255.0, side.color.blue / 255.0, side.color.alpha / 255.0);
            cairo_set_line_width(m_cr, side.width);
            cairo_move_to(m_cr, x1, y1); cairo_line_to(m_cr, x2, y2);
            cairo_stroke(m_cr);
            cairo_restore(m_cr);
        };
        draw_side(borders.top,    draw_pos.x, draw_pos.y + borders.top.width/2.0, draw_pos.right(), draw_pos.y + borders.top.width/2.0);
        draw_side(borders.bottom, draw_pos.x, draw_pos.bottom() - borders.bottom.width/2.0, draw_pos.right(), draw_pos.bottom() - borders.bottom.width/2.0);
        draw_side(borders.left,   draw_pos.x + borders.left.width/2.0, draw_pos.y, draw_pos.x + borders.left.width/2.0, draw_pos.bottom());
        draw_side(borders.right,  draw_pos.right() - borders.right.width/2.0, draw_pos.y, draw_pos.right() - borders.right.width/2.0, draw_pos.bottom());
    }

    void draw_box_shadow(litehtml::uint_ptr hdc, const litehtml::shadow_vector& shadows, const litehtml::position& pos, const litehtml::border_radiuses& radius, bool inset_pass) override {
        for (const auto& shadow : shadows) {
            if (shadow.inset != inset_pass) continue;
            double blur = shadow.blur.val();
            double spread = shadow.spread.val();
            double off_x = shadow.x.val(); double off_y = shadow.y.val();
            double r = shadow.color.red / 255.0; double g = shadow.color.green / 255.0; double b_color = shadow.color.blue / 255.0; double a = shadow.color.alpha / 255.0;
            if (shadow.inset) {
                cairo_save(m_cr);
                rounded_rectangle(m_cr, pos.x, pos.y, pos.width, pos.height, radius);
                cairo_clip(m_cr);
                int steps = (blur > 0.1) ? 15 : 1;
                for (int i = 0; i < steps; ++i) {
                    cairo_save(m_cr);
                    double ratio = (double)i / (double)steps;
                    double b_ext = (blur > 0.1) ? (blur * (1.0 - ratio)) : 0;
                    double current_alpha = (blur > 0.1) ? (a * (1.0 / steps) * (1.0 + ratio)) : a;
                    double hole_x = pos.x + off_x + spread - b_ext;
                    double hole_y = pos.y + off_y + spread - b_ext;
                    double hole_w = pos.width - (spread - b_ext) * 2;
                    double hole_h = pos.height - (spread - b_ext) * 2;
                    litehtml::border_radiuses sr = radius;
                    double r_growth = b_ext - spread;
                    sr.top_left_x = std::max(0.0f, sr.top_left_x + (float)r_growth); sr.top_left_y = std::max(0.0f, sr.top_left_y + (float)r_growth);
                    sr.top_right_x = std::max(0.0f, sr.top_right_x + (float)r_growth); sr.top_right_y = std::max(0.0f, sr.top_right_y + (float)r_growth);
                    sr.bottom_left_x = std::max(0.0f, sr.bottom_left_x + (float)r_growth); sr.bottom_left_y = std::max(0.0f, sr.bottom_left_y + (float)r_growth);
                    sr.bottom_right_x = std::max(0.0f, sr.bottom_right_x + (float)r_growth); sr.bottom_right_y = std::max(0.0f, sr.bottom_right_y + (float)r_growth);
                    cairo_set_source_rgba(m_cr, r, g, b_color, current_alpha);
                    cairo_set_fill_rule(m_cr, CAIRO_FILL_RULE_EVEN_ODD);
                    cairo_rectangle(m_cr, pos.x - 500, pos.y - 500, pos.width + 1000, pos.height + 1000);
                    rounded_rectangle(m_cr, hole_x, hole_y, hole_w, hole_h, sr);
                    cairo_fill(m_cr);
                    cairo_restore(m_cr);
                }
                cairo_restore(m_cr);
            } else {
                int steps = (blur > 0.1) ? 15 : 1;
                for (int i = 0; i < steps; ++i) {
                    cairo_save(m_cr);
                    double ratio = (double)i / (double)steps;
                    double b_ext = (blur > 0.1) ? (blur * (1.0 - ratio)) : 0;
                    double current_alpha = (blur > 0.1) ? (a * (1.0 / steps) * (1.0 + ratio)) : a;
                    double x = pos.x + off_x - spread - b_ext;
                    double y = pos.y + off_y - spread - b_ext;
                    double w = pos.width + (spread + b_ext) * 2;
                    double h = pos.height + (spread + b_ext) * 2;
                    litehtml::border_radiuses sr = radius;
                    double total_ext = spread + b_ext;
                    sr.top_left_x += (litehtml::pixel_t)total_ext; sr.top_left_y += (litehtml::pixel_t)total_ext;
                    sr.top_right_x += (litehtml::pixel_t)total_ext; sr.top_right_y += (litehtml::pixel_t)total_ext;
                    sr.bottom_left_x += (litehtml::pixel_t)total_ext; sr.bottom_left_y += (litehtml::pixel_t)total_ext;
                    sr.bottom_right_x += (litehtml::pixel_t)total_ext; sr.bottom_right_y += (litehtml::pixel_t)total_ext;
                    cairo_set_source_rgba(m_cr, r, g, b_color, current_alpha);
                    rounded_rectangle(m_cr, x, y, w, h, sr);
                    cairo_fill(m_cr);
                    cairo_restore(m_cr);
                }
            }
        }
    }

    void draw_image(litehtml::uint_ptr hdc, const litehtml::background_layer& layer, const std::string& src, const std::string& baseurl) override {}
    void draw_linear_gradient(litehtml::uint_ptr hdc, const litehtml::background_layer& layer, const litehtml::background_layer::linear_gradient& gradient) override {}
    void draw_radial_gradient(litehtml::uint_ptr hdc, const litehtml::background_layer& layer, const litehtml::background_layer::radial_gradient& gradient) override {}
    void draw_conic_gradient(litehtml::uint_ptr hdc, const litehtml::background_layer& layer, const litehtml::background_layer::conic_gradient& gradient) override {}
    void import_css(litehtml::string& text, const litehtml::string& url, litehtml::string& baseurl) override {}
    void draw_list_marker(litehtml::uint_ptr hdc, const litehtml::list_marker& marker) override {}
    void load_image(const char* src, const char* baseurl, bool redraw_on_ready) override {}
    void get_image_size(const char* src, const char* baseurl, litehtml::size& sz) override {}
    void set_caption(const char* caption) override {}
    void set_base_url(const char* base_url) override {}
    void link(const std::shared_ptr<litehtml::document>& doc, const litehtml::element::ptr& el) override {}
    void on_anchor_click(const char* url, const litehtml::element::ptr& el) override {}
    void set_cursor(const char* cursor) override {}
    void transform_text(litehtml::string& text, litehtml::text_transform tt) override {}
    void set_clip(const litehtml::position& pos, const litehtml::border_radiuses& bdr_radius) override {}
    void del_clip() override {}
    litehtml::element::ptr create_element(const char* tag_name, const litehtml::string_map& attributes, const std::shared_ptr<litehtml::document>& doc) override { return nullptr; }
    void get_media_features(litehtml::media_features& features) const override {
        features.type = litehtml::media_type_screen;
        features.width = m_width; features.height = m_height;
    }
    void get_language(litehtml::string& language, litehtml::string& culture) const override { language = "ja"; culture = "ja_JP"; }
    litehtml::string resolve_color(const litehtml::string& color) const override { return ""; }
    void on_mouse_event(const litehtml::element::ptr& el, litehtml::mouse_event event) override {}
    void get_viewport(litehtml::position& pos) const override { pos.x = 0; pos.y = 0; pos.width = m_width; pos.height = m_height; }
};

static cairo_status_t write_to_string(void* closure, const unsigned char* data, unsigned int length) {
    std::string* s = (std::string*)closure;
    s->append((const char*)data, length);
    return CAIRO_STATUS_SUCCESS;
}

static void ft_done_face(void* data) { FT_Face face = (FT_Face)data; FT_Done_Face(face); }

std::string satori(const std::string& html, const satori_options& options) {
    std::string svg_output;
    int width = options.width > 0 ? options.width : 1024;
    int initial_height = options.height > 0 ? options.height : 1024;
    FT_Library ft_lib;
    if (FT_Init_FreeType(&ft_lib)) return "";
    std::map<std::string, std::vector<font_instance>> custom_fonts;
    for (const auto& f : options.fonts) {
        if (!f.data.empty()) {
            FT_Face face;
            if (FT_New_Memory_Face(ft_lib, f.data.data(), (FT_Long)f.data.size(), 0, &face) == 0) {
                cairo_font_face_t* font_face = cairo_ft_font_face_create_for_ft_face(face, 0);
                if (cairo_font_face_status(font_face) == CAIRO_STATUS_SUCCESS) {
                    static const cairo_user_data_key_t key = {0};
                    cairo_font_face_set_user_data(font_face, &key, face, ft_done_face);
                    custom_fonts[f.name].push_back({font_face, face, f.weight, f.italic});
                } else {
                    FT_Done_Face(face); cairo_font_face_destroy(font_face);
                }
            }
        }
    }
    cairo_surface_t* surface = cairo_svg_surface_create_for_stream(write_to_string, &svg_output, (double)width, (double)initial_height);
    cairo_t* cr = cairo_create(surface);
    svg_container container(cr, width, initial_height, "sans-serif", custom_fonts);
    litehtml::document::ptr doc = litehtml::document::createFromString(html.c_str(), &container, litehtml::master_css);
    if (doc) {
        doc->render(width);
        int content_height = (int)doc->height();
        int final_height = options.height > 0 ? options.height : content_height;
        cairo_set_source_rgb(cr, 1, 1, 1);
        cairo_rectangle(cr, 0, 0, (double)width, (double)final_height);
        cairo_fill(cr);
        litehtml::position clip(0, 0, width, final_height);
        doc->draw(0, 0, 0, &clip);
    }
    cairo_destroy(cr); cairo_surface_finish(surface); cairo_surface_destroy(surface);
    for (auto& pair : custom_fonts) for (auto& inst : pair.second) cairo_font_face_destroy(inst.face);
    FT_Done_FreeType(ft_lib);
    return svg_output;
}
