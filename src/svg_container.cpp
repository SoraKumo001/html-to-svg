#include "svg_container.h"
#include "utf8_utils.h"
#include <cairo-ft.h>
#include <cmath>
#include <algorithm>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace satori_html {

svg_container::svg_container(cairo_t* cr, int width, int height, const std::string& default_font, const std::map<std::string, std::vector<font_instance>>& custom_fonts)
    : m_cr(cr), m_width(width), m_height(height), m_default_font(default_font), m_custom_fonts(custom_fonts) {}

litehtml::uint_ptr svg_container::create_font(const litehtml::font_description& desc, const litehtml::document* doc, litehtml::font_metrics* fm) {
    font_item* font = new font_item;
    font->family = desc.family;
    if (font->family == "sans-serif" || font->family == "serif" || font->family == "monospace" || font->family == "") {
         font->family = m_default_font;
    }
    font->size = (int) desc.size;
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

void svg_container::delete_font(litehtml::uint_ptr hFont) {
    if (hFont) delete (font_item*)hFont;
}

void svg_container::set_font_instance(font_item* font) {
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
        cairo_select_font_face(m_cr, font->family.c_str(),
            font->style == litehtml::font_style_italic ? CAIRO_FONT_SLANT_ITALIC : CAIRO_FONT_SLANT_NORMAL,
            font->weight > 400 ? CAIRO_FONT_WEIGHT_BOLD : CAIRO_FONT_WEIGHT_NORMAL);

        if (cairo_status(m_cr) != CAIRO_STATUS_SUCCESS) {
             cairo_select_font_face(m_cr, "Meiryo",
                font->style == litehtml::font_style_italic ? CAIRO_FONT_SLANT_ITALIC : CAIRO_FONT_SLANT_NORMAL,
                font->weight > 400 ? CAIRO_FONT_WEIGHT_BOLD : CAIRO_FONT_WEIGHT_NORMAL);
        }
    }
    cairo_set_font_size(m_cr, (double)font->size);
}

litehtml::pixel_t svg_container::text_width(const char* text, litehtml::uint_ptr hFont) {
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

void svg_container::split_text(const char* text, const std::function<void(const char*)>& on_word, const std::function<void(const char*)>& on_space) {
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

bool svg_container::get_glyph(font_item* font, uint32_t unicode, cairo_glyph_t* glyph) {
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
    }

    cairo_select_font_face(m_cr, font->family.c_str(),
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

void svg_container::draw_text(litehtml::uint_ptr hdc, const char* text, litehtml::uint_ptr hFont, litehtml::web_color color, const litehtml::position& pos) {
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

    // Decorations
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

litehtml::pixel_t svg_container::pt_to_px(float pt) const {
    return (litehtml::pixel_t)(pt * 1.33333333f);
}

litehtml::pixel_t svg_container::get_default_font_size() const { return 16; }
const char* svg_container::get_default_font_name() const { return m_default_font.c_str(); }

void svg_container::rounded_rectangle(cairo_t* cr, double x, double y, double w, double h, const litehtml::border_radiuses& radius) {
    if (w <= 0 || h <= 0) return;
    cairo_new_path(cr);
    add_rounded_path(cr, x, y, w, h, radius, true);
    cairo_close_path(cr);
}

void svg_container::add_rounded_path(cairo_t* cr, double x, double y, double w, double h, const litehtml::border_radiuses& radius, bool clockwise) {
    if (w <= 0 || h <= 0) return;
    cairo_new_sub_path(cr);
    if (clockwise) {
        cairo_arc(cr, x + radius.top_left_x, y + radius.top_left_y, (double)radius.top_left_x, M_PI, 3 * M_PI / 2);
        cairo_arc(cr, x + w - radius.top_right_x, y + radius.top_right_y, (double)radius.top_right_x, -M_PI / 2, 0);
        cairo_arc(cr, x + w - radius.bottom_right_x, y + h - radius.bottom_right_y, (double)radius.bottom_right_x, 0, M_PI / 2);
        cairo_arc(cr, x + radius.bottom_left_x, y + h - radius.bottom_left_y, (double)radius.bottom_left_x, M_PI / 2, M_PI);
    } else {
        cairo_arc_negative(cr, x + radius.top_left_x, y + radius.top_left_y, (double)radius.top_left_x, 3 * M_PI / 2, M_PI);
        cairo_arc_negative(cr, x + radius.bottom_left_x, y + h - radius.bottom_left_y, (double)radius.bottom_left_x, M_PI, M_PI / 2);
        cairo_arc_negative(cr, x + w - radius.bottom_right_x, y + h - radius.bottom_right_y, (double)radius.bottom_right_x, M_PI / 2, 0);
        cairo_arc_negative(cr, x + w - radius.top_right_x, y + radius.top_right_y, (double)radius.top_right_x, 0, -M_PI / 2);
    }
    cairo_close_path(cr);
}

void svg_container::draw_solid_fill(litehtml::uint_ptr hdc, const litehtml::background_layer& layer, const litehtml::web_color& color) {
    cairo_save(m_cr);
    cairo_set_source_rgba(m_cr, color.red / 255.0, color.green / 255.0, color.blue / 255.0, color.alpha / 255.0);
    litehtml::position pos = layer.border_box;
    rounded_rectangle(m_cr, pos.x, pos.y, pos.width, pos.height, layer.border_radius);
    cairo_fill(m_cr);
    cairo_restore(m_cr);
}

void svg_container::draw_borders(litehtml::uint_ptr hdc, const litehtml::borders& borders, const litehtml::position& draw_pos, bool root) {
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

static void add_gradient_stops(cairo_pattern_t* pat, const litehtml::background_layer::gradient_base& grad) {
    for (const auto& stop : grad.color_points) {
        cairo_pattern_add_color_stop_rgba(pat, (double)stop.offset, 
            stop.color.red / 255.0, stop.color.green / 255.0, stop.color.blue / 255.0, stop.color.alpha / 255.0);
    }
}

void svg_container::draw_linear_gradient(litehtml::uint_ptr hdc, const litehtml::background_layer& layer, const litehtml::background_layer::linear_gradient& gradient) {
    cairo_save(m_cr);
    litehtml::position pos = layer.border_box;

    cairo_pattern_t* pat = cairo_pattern_create_linear(
        (double)pos.x + gradient.start.x, (double)pos.y + gradient.start.y,
        (double)pos.x + gradient.end.x, (double)pos.y + gradient.end.y);
    
    add_gradient_stops(pat, gradient);
    cairo_pattern_set_extend(pat, CAIRO_EXTEND_PAD);

    rounded_rectangle(m_cr, pos.x, pos.y, pos.width, pos.height, layer.border_radius);
    cairo_set_source(m_cr, pat);
    cairo_fill(m_cr);
    cairo_pattern_destroy(pat);
    cairo_restore(m_cr);
}

void svg_container::draw_radial_gradient(litehtml::uint_ptr hdc, const litehtml::background_layer& layer, const litehtml::background_layer::radial_gradient& gradient) {
    cairo_save(m_cr);
    litehtml::position pos = layer.border_box;

    double cx = (double)pos.x + gradient.position.x;
    double cy = (double)pos.y + gradient.position.y;
    double rx = (double)gradient.radius.x;
    double ry = (double)gradient.radius.y;

    if (rx > 0 && ry > 0) {
        // Create a unit radial pattern at the origin
        cairo_pattern_t* pat = cairo_pattern_create_radial(0, 0, 0, 0, 0, 1.0);
        
        // Matrix maps User Space -> Pattern Space.
        // Step 1: Translate to the gradient center (cx, cy)
        // Step 2: Scale by (rx, ry)
        // Inverse of this is: Translate(-cx, -cy) then Scale(1/rx, 1/ry)
        cairo_matrix_t mat;
        cairo_matrix_init_scale(&mat, 1.0 / rx, 1.0 / ry);
        cairo_matrix_translate(&mat, -cx, -cy);
        cairo_pattern_set_matrix(pat, &mat);

        add_gradient_stops(pat, gradient);
        cairo_pattern_set_extend(pat, CAIRO_EXTEND_PAD);

        rounded_rectangle(m_cr, pos.x, pos.y, pos.width, pos.height, layer.border_radius);
        cairo_set_source(m_cr, pat);
        cairo_fill(m_cr);
        cairo_pattern_destroy(pat);
    }
    cairo_restore(m_cr);
}

void svg_container::draw_conic_gradient(litehtml::uint_ptr hdc, const litehtml::background_layer& layer, const litehtml::background_layer::conic_gradient& gradient) {
    if (!gradient.color_points.empty()) {
        draw_solid_fill(hdc, layer, gradient.color_points[0].color);
    }
}

void svg_container::draw_box_shadow(litehtml::uint_ptr hdc, const litehtml::shadow_vector& shadows, const litehtml::position& pos, const litehtml::border_radiuses& radius, bool inset_pass) {
    if (shadows.empty()) return;

    for (const auto& shadow : shadows) {
        if (shadow.inset != inset_pass) continue;

        double blur = (double) shadow.blur.val();
        double spread = (double) shadow.spread.val();
        double off_x = (double) shadow.x.val();
        double off_y = (double) shadow.y.val();
        double r = shadow.color.red / 255.0;
        double g = shadow.color.green / 255.0;
        double b_color = shadow.color.blue / 255.0;
        double a_orig = shadow.color.alpha / 255.0;

        if (a_orig <= 0) continue;

        cairo_save(m_cr);
        if (shadow.inset) {
            rounded_rectangle(m_cr, (double)pos.x, (double)pos.y, (double)pos.width, (double)pos.height, radius);
            cairo_clip(m_cr);
        }

        if (blur < 0.1) {
            cairo_set_source_rgba(m_cr, r, g, b_color, a_orig);
            if (shadow.inset) {
                cairo_set_fill_rule(m_cr, CAIRO_FILL_RULE_WINDING);
                cairo_rectangle(m_cr, (double)pos.x - 500.0, (double)pos.y - 500.0, (double)pos.width + 1000.0, (double)pos.height + 1000.0);
                double h_x = (double)pos.x + off_x + spread;
                double h_y = (double)pos.y + off_y + spread;
                double h_w = (double)pos.width - spread * 2.0;
                double h_h = (double)pos.height - spread * 2.0;
                litehtml::border_radiuses sr = radius;
                auto adj = [&](litehtml::pixel_t rv) { return (litehtml::pixel_t)std::max(0.0, (double)rv - spread); };
                sr.top_left_x = adj(radius.top_left_x); sr.top_left_y = adj(radius.top_left_y);
                sr.top_right_x = adj(radius.top_right_x); sr.top_right_y = adj(radius.top_right_y);
                sr.bottom_left_x = adj(radius.bottom_left_x); sr.bottom_left_y = adj(radius.bottom_left_y);
                sr.bottom_right_x = adj(radius.bottom_right_x); sr.bottom_right_y = adj(radius.bottom_right_y);
                if (h_w > 0 && h_h > 0) add_rounded_path(m_cr, h_x, h_y, h_w, h_h, sr, false);
                cairo_fill(m_cr);
            } else {
                double x = (double)pos.x + off_x - spread;
                double y = (double)pos.y + off_y - spread;
                double w = (double)pos.width + spread * 2.0;
                double h = (double)pos.height + spread * 2.0;
                litehtml::border_radiuses sr = radius;
                auto adj_ext = [&](litehtml::pixel_t rv) { return (litehtml::pixel_t)std::max(0.0, (double)rv + spread); };
                sr.top_left_x = adj_ext(radius.top_left_x); sr.top_left_y = adj_ext(radius.top_left_y);
                sr.top_right_x = adj_ext(radius.top_right_x); sr.top_right_y = adj_ext(radius.top_right_y);
                sr.bottom_left_x = adj_ext(radius.bottom_left_x); sr.bottom_left_y = adj_ext(radius.bottom_left_y);
                sr.bottom_right_x = adj_ext(radius.bottom_right_x); sr.bottom_right_y = adj_ext(radius.bottom_right_y);
                add_rounded_path(m_cr, x, y, w, h, sr, true);
                cairo_fill(m_cr);
            }
        } else {
            int steps = (int)std::clamp(blur * 2.0, 10.0, 60.0);
            for (int i = 0; i < steps; ++i) {
                double ratio = (double)i / (double)(steps - 1);
                double x_val = (ratio * 2.0 - 1.0) * 1.5; 
                double weight = std::exp(-x_val * x_val);
                double alpha = a_orig * weight * (3.0 / steps);
                if (alpha > a_orig) alpha = a_orig;

                double current_blur_ext = (ratio * 2.0 - 1.0) * blur;
                double total_ext = spread + current_blur_ext;

                if (shadow.inset) {
                    cairo_set_source_rgba(m_cr, r, g, b_color, alpha);
                    cairo_set_fill_rule(m_cr, CAIRO_FILL_RULE_WINDING);
                    cairo_new_path(m_cr);
                    cairo_rectangle(m_cr, (double)pos.x - 500.0, (double)pos.y - 500.0, (double)pos.width + 1000.0, (double)pos.height + 1000.0);
                    double h_x = (double)pos.x + off_x + total_ext;
                    double h_y = (double)pos.y + off_y + total_ext;
                    double h_w = (double)pos.width - total_ext * 2.0;
                    double h_h = (double)pos.height - total_ext * 2.0;
                    if (h_w > 0 && h_h > 0) {
                         litehtml::border_radiuses sr = radius;
                         auto adj = [&](litehtml::pixel_t rv) { return (litehtml::pixel_t)std::max(0.0, (double)rv - total_ext); };
                         sr.top_left_x = adj(radius.top_left_x); sr.top_left_y = adj(radius.top_left_y);
                         sr.top_right_x = adj(radius.top_right_x); sr.top_right_y = adj(radius.top_right_y);
                         sr.bottom_left_x = adj(radius.bottom_left_x); sr.bottom_left_y = adj(radius.bottom_left_y);
                         sr.bottom_right_x = adj(radius.bottom_right_x); sr.bottom_right_y = adj(radius.bottom_right_y);
                         add_rounded_path(m_cr, h_x, h_y, h_w, h_h, sr, false);
                    }
                    cairo_fill(m_cr);
                } else {
                    double x = (double)pos.x + off_x - total_ext;
                    double y = (double)pos.y + off_y - total_ext;
                    double w = (double)pos.width + total_ext * 2.0;
                    double h = (double)pos.height + total_ext * 2.0;
                    litehtml::border_radiuses sr = radius;
                    auto adj_ext = [&](litehtml::pixel_t rv) { return (litehtml::pixel_t)std::max(0.0, (double)rv + total_ext); };
                    sr.top_left_x = adj_ext(radius.top_left_x); sr.top_left_y = adj_ext(radius.top_left_y);
                    sr.top_right_x = adj_ext(radius.top_right_x); sr.top_right_y = adj_ext(radius.top_right_y);
                    sr.bottom_left_x = adj_ext(radius.bottom_left_x); sr.bottom_left_y = adj_ext(radius.bottom_left_y);
                    sr.bottom_right_x = adj_ext(radius.bottom_right_x); sr.bottom_right_y = adj_ext(radius.bottom_right_y);
                    cairo_set_source_rgba(m_cr, r, g, b_color, alpha);
                    cairo_new_path(m_cr);
                    add_rounded_path(m_cr, x, y, w, h, sr, true);
                    cairo_fill(m_cr);
                }
            }
        }
        cairo_restore(m_cr);
    }
}

void svg_container::get_media_features(litehtml::media_features& features) const {
    features.type = litehtml::media_type_screen;
    features.width = (litehtml::pixel_t)m_width; features.height = (litehtml::pixel_t)m_height;
}

void svg_container::get_language(litehtml::string& language, litehtml::string& culture) const { language = "ja"; culture = "ja_JP"; }

void svg_container::get_viewport(litehtml::position& pos) const { pos.x = 0; pos.y = 0; pos.width = (litehtml::pixel_t)m_width; pos.height = (litehtml::pixel_t)m_height; }

} // namespace satori_html