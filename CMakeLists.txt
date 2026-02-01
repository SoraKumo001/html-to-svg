cmake_minimum_required(VERSION 3.10)
project(html-to-svg)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(MSVC)
    add_compile_options(/utf-8 /W4)
    # Gumbo warnings
    add_compile_options(/wd4244 /wd4267)
else()
    add_compile_options(-Wall -Wextra)
endif()

# Build Pixman from source
add_subdirectory(pixman)

# Build FreeType from source
set(FT_DISABLE_ZLIB ON CACHE BOOL "" FORCE)
set(FT_DISABLE_BZIP2 ON CACHE BOOL "" FORCE)
set(FT_DISABLE_PNG ON CACHE BOOL "" FORCE)
set(FT_DISABLE_HARFBUZZ ON CACHE BOOL "" FORCE)
set(FT_DISABLE_BROTLI ON CACHE BOOL "" FORCE)
add_subdirectory(freetype)

# Build Cairo from source
add_subdirectory(cairo)

# LiteHTML and Gumbo Sources
set(LITEHTML_DIR src/libs/litehtml)
set(GUMBO_DIR ${LITEHTML_DIR}/src/gumbo)

set(SOURCE_GUMBO
    ${GUMBO_DIR}/attribute.c
    ${GUMBO_DIR}/char_ref.c
    ${GUMBO_DIR}/error.c
    ${GUMBO_DIR}/parser.c
    ${GUMBO_DIR}/string_buffer.c
    ${GUMBO_DIR}/string_piece.c
    ${GUMBO_DIR}/tag.c
    ${GUMBO_DIR}/tokenizer.c
    ${GUMBO_DIR}/utf8.c
    ${GUMBO_DIR}/util.c
    ${GUMBO_DIR}/vector.c
)

set(SOURCE_LITEHTML
    ${LITEHTML_DIR}/src/codepoint.cpp
    ${LITEHTML_DIR}/src/css_length.cpp
    ${LITEHTML_DIR}/src/css_selector.cpp
    ${LITEHTML_DIR}/src/css_tokenizer.cpp
    ${LITEHTML_DIR}/src/css_parser.cpp
    ${LITEHTML_DIR}/src/document.cpp
    ${LITEHTML_DIR}/src/document_container.cpp
    ${LITEHTML_DIR}/src/el_anchor.cpp
    ${LITEHTML_DIR}/src/el_base.cpp
    ${LITEHTML_DIR}/src/el_before_after.cpp
    ${LITEHTML_DIR}/src/el_body.cpp
    ${LITEHTML_DIR}/src/el_break.cpp
    ${LITEHTML_DIR}/src/el_cdata.cpp
    ${LITEHTML_DIR}/src/el_comment.cpp
    ${LITEHTML_DIR}/src/el_div.cpp
    ${LITEHTML_DIR}/src/element.cpp
    ${LITEHTML_DIR}/src/el_font.cpp
    ${LITEHTML_DIR}/src/el_image.cpp
    ${LITEHTML_DIR}/src/el_link.cpp
    ${LITEHTML_DIR}/src/el_para.cpp
    ${LITEHTML_DIR}/src/el_script.cpp
    ${LITEHTML_DIR}/src/el_space.cpp
    ${LITEHTML_DIR}/src/el_style.cpp
    ${LITEHTML_DIR}/src/el_table.cpp
    ${LITEHTML_DIR}/src/el_td.cpp
    ${LITEHTML_DIR}/src/el_text.cpp
    ${LITEHTML_DIR}/src/el_title.cpp
    ${LITEHTML_DIR}/src/el_tr.cpp
    ${LITEHTML_DIR}/src/encodings.cpp
    ${LITEHTML_DIR}/src/html.cpp
    ${LITEHTML_DIR}/src/html_tag.cpp
    ${LITEHTML_DIR}/src/html_microsyntaxes.cpp
    ${LITEHTML_DIR}/src/iterators.cpp
    ${LITEHTML_DIR}/src/media_query.cpp
    ${LITEHTML_DIR}/src/style.cpp
    ${LITEHTML_DIR}/src/stylesheet.cpp
    ${LITEHTML_DIR}/src/table.cpp
    ${LITEHTML_DIR}/src/tstring_view.cpp
    ${LITEHTML_DIR}/src/url.cpp
    ${LITEHTML_DIR}/src/url_path.cpp
    ${LITEHTML_DIR}/src/utf8_strings.cpp
    ${LITEHTML_DIR}/src/web_color.cpp
    ${LITEHTML_DIR}/src/num_cvt.cpp
    ${LITEHTML_DIR}/src/strtod.cpp
    ${LITEHTML_DIR}/src/string_id.cpp
    ${LITEHTML_DIR}/src/css_properties.cpp
    ${LITEHTML_DIR}/src/line_box.cpp
    ${LITEHTML_DIR}/src/css_borders.cpp
    ${LITEHTML_DIR}/src/render_item.cpp
    ${LITEHTML_DIR}/src/render_block_context.cpp
    ${LITEHTML_DIR}/src/render_block.cpp
    ${LITEHTML_DIR}/src/render_inline_context.cpp
    ${LITEHTML_DIR}/src/render_table.cpp
    ${LITEHTML_DIR}/src/render_flex.cpp
    ${LITEHTML_DIR}/src/render_image.cpp
    ${LITEHTML_DIR}/src/formatting_context.cpp
    ${LITEHTML_DIR}/src/flex_item.cpp
    ${LITEHTML_DIR}/src/flex_line.cpp
    ${LITEHTML_DIR}/src/background.cpp
    ${LITEHTML_DIR}/src/gradient.cpp
)

add_library(litehtml STATIC ${SOURCE_LITEHTML} ${SOURCE_GUMBO})

if(MSVC)
    target_compile_options(litehtml PRIVATE /permissive-)
endif()

target_include_directories(litehtml PUBLIC
    ${LITEHTML_DIR}/include
    ${GUMBO_DIR}/include
)

target_include_directories(litehtml PRIVATE
    ${LITEHTML_DIR}/include/litehtml
    ${GUMBO_DIR}/include/gumbo
    ${LITEHTML_DIR}/src
    ${GUMBO_DIR}/src
)

if(MSVC)
    target_include_directories(litehtml PRIVATE ${GUMBO_DIR}/visualc/include)
endif()

# Main Executable
add_executable(html-to-svg src/main.cpp)

# Important for static Cairo on Windows
target_compile_definitions(html-to-svg PRIVATE CAIRO_WIN32_STATIC_BUILD)

target_link_libraries(html-to-svg
    PRIVATE
        litehtml
        cairo
        pixman
        freetype
)

target_include_directories(html-to-svg PRIVATE
    cairo/src
    freetype/include
    ${LITEHTML_DIR}/include
    pixman/pixman
)