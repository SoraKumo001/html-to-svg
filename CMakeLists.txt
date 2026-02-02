cmake_minimum_required(VERSION 3.10)
project(html-to-svg)

set(CMAKE_CXX_STANDARD 17)

# --- Force Static Runtime and Libraries ---
if(MSVC)
    # Use static runtime library (/MT) instead of DLL (/MD)
    set(variables 
        CMAKE_C_FLAGS_RELEASE 
        CMAKE_C_FLAGS_DEBUG 
        CMAKE_CXX_FLAGS_RELEASE 
        CMAKE_CXX_FLAGS_DEBUG
    )
    foreach(variable ${variables})
        if(${variable} MATCHES "/MD")
            string(REGEX REPLACE "/MD" "/MT" ${variable} "${${variable}}")
        endif()
    endforeach()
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
    target_compile_options(litehtml PRIVATE /permissive- /utf-8 /MT)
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
    target_compile_options(satori PRIVATE /utf-8 /MT)
    target_compile_definitions(satori PUBLIC CAIRO_WIN32_STATIC_BUILD)
endif()

# --- Main executable ---
add_executable(html-to-svg src/main.cpp)
target_link_libraries(html-to-svg PRIVATE satori pixman wininet)

# --- Test executable ---
add_executable(test_simple_jp test_simple_jp.cpp)
target_link_libraries(test_simple_jp PRIVATE satori pixman wininet)

if(MSVC)
    target_compile_options(html-to-svg PRIVATE /utf-8 /MT)
    target_compile_options(test_simple_jp PRIVATE /utf-8 /MT)
endif()