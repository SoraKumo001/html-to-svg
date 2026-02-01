#include <cairo.h>
#include <cairo-win32.h>
#include <iostream>

int main() {
    cairo_surface_t* surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 100, 100);
    cairo_t* cr = cairo_create(surface);
    
    // Try a single font
    cairo_select_font_face(cr, "Meiryo", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_NORMAL);
    cairo_font_extents_t fe;
    cairo_font_extents(cr, &fe);
    std::cout << "Meiryo height: " << fe.height << std::endl;

    // Try multiple fonts (which should fail or fallback to a default)
    cairo_select_font_face(cr, "Meiryo, MS Gothic, sans-serif", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_NORMAL);
    cairo_font_extents(cr, &fe);
    std::cout << "Combined height: " << fe.height << std::endl;

    cairo_destroy(cr);
    cairo_surface_destroy(surface);
    return 0;
}
