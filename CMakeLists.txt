cmake_minimum_required(VERSION 3.15)
project(html-to-svg)

set(CMAKE_CXX_STANDARD 17)

# --- Force Static Runtime ---
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

if(MSVC)
    add_compile_options(/FS /utf-8)
    # Global warning suppressions for third-party code characteristics
    add_compile_options(/wd4267 /wd4244) # size_t to int, 64-bit to 32-bit conversion
endif()

# Global static settings
set(BUILD_SHARED_LIBS OFF)

# --- litehtml + gumbo integrated setup ---
set(LITEHTML_DIR ${CMAKE_CURRENT_SOURCE_DIR}/src/libs/litehtml)
set(GUMBO_DIR ${LITEHTML_DIR}/src/gumbo)

file(GLOB LITEHTML_SOURCES "${LITEHTML_DIR}/src/*.cpp")
file(GLOB GUMBO_SOURCES "${GUMBO_DIR}/*.c")

add_library(litehtml STATIC ${LITEHTML_SOURCES} ${GUMBO_SOURCES})

target_include_directories(litehtml PUBLIC
    ${LITEHTML_DIR}/include
    ${GUMBO_DIR}/include
)
target_include_directories(litehtml PRIVATE
    ${LITEHTML_DIR}/src
    ${LITEHTML_DIR}/include/litehtml
    ${GUMBO_DIR}/include/gumbo
    ${GUMBO_DIR}/visualc/include
)

if(MSVC)
    target_compile_options(litehtml PRIVATE /permissive- /utf-8)
endif()

# --- Dependencies ---
add_subdirectory(pixman)
add_subdirectory(freetype)
add_subdirectory(cairo)

# --- Satori Library ---
set(SATORI_SOURCES
    src/satori.cpp
    src/svg_container.cpp
    src/utf8_utils.cpp
    src/font_manager.cpp
)

add_library(satori STATIC ${SATORI_SOURCES})
target_link_libraries(satori PUBLIC litehtml cairo freetype)
target_include_directories(satori PUBLIC src ${LITEHTML_DIR}/include cairo/src)
if(MSVC)
    target_compile_options(satori PRIVATE /utf-8)
    target_compile_definitions(satori PUBLIC CAIRO_WIN32_STATIC_BUILD)
endif()

# --- Main executable ---
add_executable(html-to-svg src/main.cpp)
target_link_libraries(html-to-svg PRIVATE satori pixman wininet)
