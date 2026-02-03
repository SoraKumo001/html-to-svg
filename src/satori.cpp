#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "satori.h"
#include "svg_container.h"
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

const char* satori_master_css = R"##(
html { display: block; }
body { display: block; margin: 8px; line-height: 1.6; }
p { display: block; margin-top: 1.2em !important; margin-bottom: 1.2em !important; }
h1 { display: block; font-size: 2em; margin-top: 0.67em; margin-bottom: 0.67em; font-weight: bold; }
h2 { display: block; font-size: 1.5em; margin-top: 0.83em; margin-bottom: 0.83em; font-weight: bold; }
h3 { display: block; font-size: 1.17em; margin-top: 1em; margin-bottom: 1em; font-weight: bold; }
div { display: block; }
b, strong { font-weight: bold; }
i, em { font-style: italic; }
)##";

} // namespace satori_html

std::string satori(const std::string& html, const satori_html::satori_options& options) {
    using namespace satori_html;

    std::string svg_output;
    int initial_width = options.width > 0 ? options.width : 1024;
    int initial_height = options.height > 0 ? options.height : 1024;

    FT_Library ft_lib;
    if (FT_Init_FreeType(&ft_lib)) return "";

    double scale = 0.75;
    cairo_surface_t* temp_surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 1, 1);
    cairo_t* temp_cr = cairo_create(temp_surface);

    int final_height = initial_height;
    {
        svg_container container(temp_cr, initial_width, initial_height, "sans-serif", options.font_loader, ft_lib);
        litehtml::document::ptr doc = litehtml::document::createFromString(html.c_str(), &container, satori_master_css);
        if (doc) {
            doc->render((litehtml::pixel_t)initial_width);
            final_height = options.height > 0 ? options.height : (int)doc->height();
        }
    }
    cairo_destroy(temp_cr);
    cairo_surface_destroy(temp_surface);

    cairo_surface_t* surface = cairo_svg_surface_create_for_stream(write_to_string, &svg_output, (double)initial_width * scale, (double)final_height * scale);
    cairo_t* cr = cairo_create(surface);
    cairo_scale(cr, scale, scale);

    {
        svg_container container(cr, initial_width, final_height, "sans-serif", options.font_loader, ft_lib);
        litehtml::document::ptr doc = litehtml::document::createFromString(html.c_str(), &container, satori_master_css);
        if (doc) {
            doc->render((litehtml::pixel_t)initial_width);
            cairo_set_source_rgb(cr, 1, 1, 1);
            cairo_rectangle(cr, 0, 0, (double)initial_width, (double)final_height);
            cairo_fill(cr);
            litehtml::position clip(0, 0, (litehtml::pixel_t)initial_width, (litehtml::pixel_t)final_height);
            doc->draw(0, 0, 0, &clip);
        }
        
        // Ensure surface is finished BEFORE container (and its image data) is destroyed
        cairo_surface_finish(surface);
    }

    cairo_destroy(cr);
    cairo_surface_destroy(surface);
    FT_Done_FreeType(ft_lib);

    return svg_output;
}