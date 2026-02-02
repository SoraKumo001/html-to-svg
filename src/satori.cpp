#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "satori.h"
#include "svg_container.h"
#include "font_manager.h"
#include <litehtml.h>
#include <litehtml/master_css.h>
#include <cairo-svg.h>
#include <cairo-ft.h>
#include <iostream>

namespace satori_html {

static cairo_status_t write_to_string(void* closure, const unsigned char* data, unsigned int length) {
    std::string* s = (std::string*)closure;
    s->append((const char*)data, length);
    return CAIRO_STATUS_SUCCESS;
}

} // namespace satori_html

std::string satori(const std::string& html, const satori_options& options) {
    using namespace satori_html;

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
                    FT_Done_Face(face);
                    cairo_font_face_destroy(font_face);
                }
            }
        }
    }

    // Use px as units. Cairo SVG surface units are pt (1/72 inch).
    // Browsers use 96 DPI for px. So 1px = 0.75pt.
    double scale = 0.75;
    
    // We create a temporary surface to measure the document height first
    cairo_surface_t* temp_surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 1, 1);
    cairo_t* temp_cr = cairo_create(temp_surface);
    
    int final_height = initial_height;
    {
        svg_container container(temp_cr, width, initial_height, "sans-serif", custom_fonts);
        litehtml::document::ptr doc = litehtml::document::createFromString(html.c_str(), &container, litehtml::master_css);
        if (doc) {
            doc->render((litehtml::pixel_t)width);
            final_height = options.height > 0 ? options.height : (int)doc->height();
        }
    }
    cairo_destroy(temp_cr);
    cairo_surface_destroy(temp_surface);

    // Now create the actual SVG surface with the correct height
    cairo_surface_t* surface = cairo_svg_surface_create_for_stream(write_to_string, &svg_output, (double)width * scale, (double)final_height * scale);
    cairo_t* cr = cairo_create(surface);
    cairo_scale(cr, scale, scale);

    {
        svg_container container(cr, width, final_height, "sans-serif", custom_fonts);
        litehtml::document::ptr doc = litehtml::document::createFromString(html.c_str(), &container, litehtml::master_css);
        if (doc) {
            doc->render((litehtml::pixel_t)width);

            // Draw white background
            cairo_set_source_rgb(cr, 1, 1, 1);
            cairo_rectangle(cr, 0, 0, (double)width, (double)final_height);
            cairo_fill(cr);

            litehtml::position clip(0, 0, (litehtml::pixel_t)width, (litehtml::pixel_t)final_height);
            doc->draw(0, 0, 0, &clip);
        }
    }

    cairo_destroy(cr);
    cairo_surface_finish(surface);
    cairo_surface_destroy(surface);

    for (auto& pair : custom_fonts) {
        for (auto& inst : pair.second) {
            cairo_font_face_destroy(inst.face);
        }
    }
    FT_Done_FreeType(ft_lib);

    return svg_output;
}