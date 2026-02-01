cmake_minimum_required(VERSION 3.10)
project(html-to-svg)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(MSVC)
    add_compile_options(/utf-8 /W4)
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

# Build litehtml from source
set(LITEHTML_BUILD_TESTING OFF CACHE BOOL "" FORCE)
add_subdirectory(litehtml)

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
    litehtml/include
    pixman/pixman
)