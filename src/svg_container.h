#ifndef SVG_CONTAINER_H
#define SVG_CONTAINER_H

#include <litehtml.h>
#include <cairo.h>
#include <string>
#include <map>
#include <vector>
#include <functional>
#include "font_manager.h"
#include "satori.h"

namespace satori_html {

class svg_container : public litehtml::document_container {
    cairo_t* m_cr;
    int m_width;
    int m_height;
    std::string m_default_font;
    font_loader_t m_font_loader;
    std::map<std::string, std::vector<font_instance>> m_cache;
    struct image_data { cairo_surface_t* surface; int width; int height; std::vector<unsigned char> raw_data; };
    std::map<std::string, image_data> m_images;
    FT_Library m_ft_lib;

    // Track current clip for border rounding
    struct clip_node {
        litehtml::position pos;
        litehtml::border_radiuses radius;
    };
    std::vector<clip_node> m_clip_stack;

public:
    svg_container(cairo_t* cr, int width, int height, const std::string& default_font, font_loader_t loader, FT_Library ft_lib);
    virtual ~svg_container();

    litehtml::uint_ptr create_font(const litehtml::font_description& desc, const litehtml::document* doc, litehtml::font_metrics* fm) override;   
    void delete_font(litehtml::uint_ptr hFont) override;
    litehtml::pixel_t text_width(const char* text, litehtml::uint_ptr hFont) override;
    void draw_text(litehtml::uint_ptr hdc, const char* text, litehtml::uint_ptr hFont, litehtml::web_color color, const litehtml::position& pos) override;
    void split_text(const char* text, const std::function<void(const char*)>& on_word, const std::function<void(const char*)>& on_space) override;

    litehtml::pixel_t pt_to_px(float pt) const override;
    litehtml::pixel_t get_default_font_size() const override;
    const char* get_default_font_name() const override;

    void draw_list_marker(litehtml::uint_ptr hdc, const litehtml::list_marker& marker) override {}
    void load_image(const char* src, const char* baseurl, bool redraw_on_ready) override;
    void get_image_size(const char* src, const char* baseurl, litehtml::size& sz) override;
    void draw_image(litehtml::uint_ptr hdc, const litehtml::background_layer& layer, const std::string& url, const std::string& base_url) override;
    void draw_solid_fill(litehtml::uint_ptr hdc, const litehtml::background_layer& layer, const litehtml::web_color& color) override;
    void draw_linear_gradient(litehtml::uint_ptr hdc, const litehtml::background_layer& layer, const litehtml::background_layer::linear_gradient& gradient) override;
    void draw_radial_gradient(litehtml::uint_ptr hdc, const litehtml::background_layer& layer, const litehtml::background_layer::radial_gradient& gradient) override;
    void draw_conic_gradient(litehtml::uint_ptr hdc, const litehtml::background_layer& layer, const litehtml::background_layer::conic_gradient& gradient) override;
    void draw_borders(litehtml::uint_ptr hdc, const litehtml::borders& borders, const litehtml::position& draw_pos, bool root) override;
    void draw_box_shadow(litehtml::uint_ptr hdc, const litehtml::shadow_vector& shadows, const litehtml::position& pos, const litehtml::border_radiuses& radius, bool inset_pass) override;

    void set_caption(const char* caption) override {}
    void set_base_url(const char* base_url) override {}
    void link(const std::shared_ptr<litehtml::document>& doc, const litehtml::element::ptr& el) override {}
    void on_anchor_click(const char* url, const litehtml::element::ptr& el) override {}
    void on_mouse_event(const litehtml::element::ptr& el, litehtml::mouse_event event) override {}
    void set_cursor(const char* cursor) override {}
    void transform_text(litehtml::string& text, litehtml::text_transform tt) override {}
    void import_css(litehtml::string& text, const litehtml::string& url, litehtml::string& baseurl) override {}
    void set_clip(const litehtml::position& pos, const litehtml::border_radiuses& bdr_radius) override;
    void del_clip() override;
    void get_viewport(litehtml::position& pos) const override;
    std::shared_ptr<litehtml::element> create_element(const char* tag_name, const litehtml::string_map& attributes, const std::shared_ptr<litehtml::document>& doc) override { return nullptr; }

    void get_media_features(litehtml::media_features& features) const override;
    void get_language(litehtml::string& language, litehtml::string& culture) const override;

    void update_size(int width, int height) { m_width = width; m_height = height; }

private:
    const font_instance* get_best_instance(font_item* font);
    void set_font_instance(font_item* font);
    bool get_glyph(font_item* font, uint32_t unicode, cairo_glyph_t* glyph);
    void rounded_rectangle(cairo_t* cr, double x, double y, double w, double h, const litehtml::border_radiuses& radius);
    void add_rounded_path(cairo_t* cr, double x, double y, double w, double h, const litehtml::border_radiuses& radius, bool clockwise);
};

} // namespace satori_html

#endif // SVG_CONTAINER_H