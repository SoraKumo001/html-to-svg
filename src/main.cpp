#include <iostream>
#include <fstream>
#include <sstream>
#include <vector>
#include <string>
#include <litehtml.h>
#include <litehtml/master_css.h>
#include <cairo.h>
#include <cairo-svg.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

struct font_item {
    std::string family;
    int size;
    litehtml::font_style style;
    int weight;
};

class svg_container : public litehtml::document_container {
    cairo_t* m_cr;

    void add_path_rounded_rect(const litehtml::position& pos, const litehtml::border_radiuses& radius) {
        double x = pos.x;
        double y = pos.y;
        double w = pos.width;
        double h = pos.height;

        cairo_new_sub_path(m_cr);
        cairo_arc(m_cr, x + w - radius.top_right_x, y + radius.top_right_y, (double)radius.top_right_x, -M_PI / 2, 0);
        cairo_arc(m_cr, x + w - radius.bottom_right_x, y + h - radius.bottom_right_y, (double)radius.bottom_right_x, 0, M_PI / 2);
        cairo_arc(m_cr, x + radius.bottom_left_x, y + h - radius.bottom_left_y, (double)radius.bottom_left_x, M_PI / 2, M_PI);
        cairo_arc(m_cr, x + radius.top_left_x, y + radius.top_left_y, (double)radius.top_left_x, M_PI, 3 * M_PI / 2);
        cairo_close_path(m_cr);
    }

    bool borders_equal(const litehtml::border& b1, const litehtml::border& b2) {
        return b1.width == b2.width && b1.style == b2.style && b1.color == b2.color;
    }

public:
    svg_container(cairo_t* cr) : m_cr(cr) {}

    litehtml::uint_ptr create_font(const litehtml::font_description& desc, const litehtml::document* doc, litehtml::font_metrics* fm) override {
        font_item* font = new font_item;
        font->family = desc.family;
        font->size = desc.size;
        font->style = desc.style;
        font->weight = desc.weight;

        cairo_save(m_cr);
        cairo_select_font_face(m_cr, font->family.c_str(), 
            font->style == litehtml::font_style_italic ? CAIRO_FONT_SLANT_ITALIC : CAIRO_FONT_SLANT_NORMAL,
            font->weight > 400 ? CAIRO_FONT_WEIGHT_BOLD : CAIRO_FONT_WEIGHT_NORMAL);
        cairo_set_font_size(m_cr, (double)font->size);
        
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

    void set_font(litehtml::uint_ptr hFont) {
        if (hFont) {
            font_item* font = (font_item*)hFont;
            cairo_select_font_face(m_cr, font->family.c_str(), 
                font->style == litehtml::font_style_italic ? CAIRO_FONT_SLANT_ITALIC : CAIRO_FONT_SLANT_NORMAL,
                font->weight > 400 ? CAIRO_FONT_WEIGHT_BOLD : CAIRO_FONT_WEIGHT_NORMAL);
            cairo_set_font_size(m_cr, (double)font->size);
        }
    }

    litehtml::pixel_t text_width(const char* text, litehtml::uint_ptr hFont) override {
        cairo_save(m_cr);
        set_font(hFont);
        cairo_text_extents_t te;
        cairo_text_extents(m_cr, text, &te);
        cairo_restore(m_cr);
        return (litehtml::pixel_t)te.x_advance;
    }

    void draw_text(litehtml::uint_ptr hdc, const char* text, litehtml::uint_ptr hFont, litehtml::web_color color, const litehtml::position& pos) override {
        cairo_save(m_cr);
        set_font(hFont);
        cairo_set_source_rgba(m_cr, color.red / 255.0, color.green / 255.0, color.blue / 255.0, color.alpha / 255.0);
        cairo_font_extents_t fe;
        cairo_font_extents(m_cr, &fe);
        cairo_move_to(m_cr, (double)pos.x, (double)pos.y + fe.ascent);
        cairo_show_text(m_cr, text);
        cairo_restore(m_cr);
    }

    litehtml::pixel_t pt_to_px(float pt) const override { return (litehtml::pixel_t)pt; }
    litehtml::pixel_t get_default_font_size() const override { return 16; }
    const char* get_default_font_name() const override { return "sans-serif"; }

    void draw_solid_fill(litehtml::uint_ptr hdc, const litehtml::background_layer& layer, const litehtml::web_color& color) override {
        cairo_save(m_cr);
        cairo_set_source_rgba(m_cr, color.red / 255.0, color.green / 255.0, color.blue / 255.0, color.alpha / 255.0);
        add_path_rounded_rect(layer.border_box, layer.border_radius);
        cairo_fill(m_cr);
        cairo_restore(m_cr);
    }

    void draw_borders(litehtml::uint_ptr hdc, const litehtml::borders& borders, const litehtml::position& draw_pos, bool root) override {
        if (borders.top.width > 0 && 
            borders_equal(borders.top, borders.bottom) && 
            borders_equal(borders.top, borders.left) && 
            borders_equal(borders.top, borders.right)) 
        {
            cairo_save(m_cr);
            cairo_set_source_rgba(m_cr, borders.top.color.red / 255.0, borders.top.color.green / 255.0, borders.top.color.blue / 255.0, borders.top.color.alpha / 255.0);
            cairo_set_line_width(m_cr, (double)borders.top.width);
            
            litehtml::position pos = draw_pos;
            pos.x += borders.top.width / 2;
            pos.y += borders.top.width / 2;
            pos.width -= borders.top.width;
            pos.height -= borders.top.width;
            
            add_path_rounded_rect(pos, borders.radius);
            cairo_stroke(m_cr);
            cairo_restore(m_cr);
        } else {
            auto draw_line = [&](float x1, float y1, float x2, float y2, const litehtml::border& side) { 
                if (side.width > 0) {
                    cairo_save(m_cr);
                    cairo_set_source_rgba(m_cr, side.color.red / 255.0, side.color.green / 255.0, side.color.blue / 255.0, side.color.alpha / 255.0);
                    cairo_set_line_width(m_cr, (double)side.width);
                    cairo_move_to(m_cr, (double)x1, (double)y1);
                    cairo_line_to(m_cr, (double)x2, (double)y2);
                    cairo_stroke(m_cr);
                    cairo_restore(m_cr);
                }
            };
            draw_line((float)draw_pos.x, (float)draw_pos.y, (float)draw_pos.x + (float)draw_pos.width, (float)draw_pos.y, borders.top);
            draw_line((float)draw_pos.x, (float)draw_pos.y + (float)draw_pos.height, (float)draw_pos.x + (float)draw_pos.width, (float)draw_pos.y + (float)draw_pos.height, borders.bottom);
            draw_line((float)draw_pos.x, (float)draw_pos.y, (float)draw_pos.x, (float)draw_pos.y + (float)draw_pos.height, borders.left);
            draw_line((float)draw_pos.x + (float)draw_pos.width, (float)draw_pos.y, (float)draw_pos.x + (float)draw_pos.width, (float)draw_pos.y + (float)draw_pos.height, borders.right);
        }
    }

    void draw_box_shadow(litehtml::uint_ptr hdc, const litehtml::shadow_vector& shadows, const litehtml::position& pos, const litehtml::border_radiuses& radius) override {
        for (const auto& s : shadows) {
            cairo_save(m_cr);
            double sx = s.x.val();
            double sy = s.y.val();
            double sblur = s.blur.val();
            double sspread = s.spread.val();

            litehtml::position shadow_pos = pos;
            shadow_pos.x += (litehtml::pixel_t)(sx - sspread);
            shadow_pos.y += (litehtml::pixel_t)(sy - sspread);
            shadow_pos.width += (litehtml::pixel_t)(sspread * 2);
            shadow_pos.height += (litehtml::pixel_t)(sspread * 2);

            if (sblur > 0) {
                for (int i = 1; i <= 3; ++i) {
                    double offset = (sblur * i) / 3.0;
                    double alpha = (s.color.alpha / 255.0) / 3.0;
                    cairo_set_source_rgba(m_cr, s.color.red / 255.0, s.color.green / 255.0, s.color.blue / 255.0, alpha);
                    litehtml::position bpos = shadow_pos;
                    bpos.x -= (litehtml::pixel_t)offset/2; bpos.y -= (litehtml::pixel_t)offset/2;
                    bpos.width += (litehtml::pixel_t)offset; bpos.height += (litehtml::pixel_t)offset;
                    add_path_rounded_rect(bpos, radius);
                    cairo_fill(m_cr);
                }
            } else {
                cairo_set_source_rgba(m_cr, s.color.red / 255.0, s.color.green / 255.0, s.color.blue / 255.0, s.color.alpha / 255.0);
                add_path_rounded_rect(shadow_pos, radius);
                cairo_fill(m_cr);
            }
            cairo_restore(m_cr);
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
        features.width = 1024;
        features.height = 1024;
    }
    void get_language(litehtml::string& language, litehtml::string& culture) const override {        
        language = "en"; culture = "en_US";
    }
    litehtml::string resolve_color(const litehtml::string& color) const override { return ""; }      
    void on_mouse_event(const litehtml::element::ptr& el, litehtml::mouse_event event) override {}   
    void get_viewport(litehtml::position& pos) const override {
        pos.x = 0; pos.y = 0; pos.width = 1024; pos.height = 1024;
    }
};

int main(int argc, char** argv) {
    if (argc < 3) {
        std::cout << "Usage: html-to-svg <input.html> <output.svg>" << std::endl;
        return 1;
    }
    std::string input_file = argv[1];
    std::string output_file = argv[2];
    std::ifstream ifs(input_file);
    if (!ifs) return 1;
    std::stringstream ss; ss << ifs.rdbuf();
    std::string html = ss.str();

    cairo_surface_t* surface = cairo_svg_surface_create(output_file.c_str(), 1024, 1024);
    cairo_t* cr = cairo_create(surface);
    svg_container container(cr);
    litehtml::document::ptr doc = litehtml::document::createFromString(html.c_str(), &container, litehtml::master_css);

    doc->render(1024);
    int height = (int)doc->height();

    cairo_set_source_rgb(cr, 1, 1, 1);
    cairo_rectangle(cr, 0, 0, 1024, (double)height);
    cairo_fill(cr);
    
    litehtml::position clip(0, 0, 1024, height);
    doc->draw(0, 0, 0, &clip);
    
    cairo_destroy(cr);
    cairo_surface_destroy(surface);
    return 0;
}