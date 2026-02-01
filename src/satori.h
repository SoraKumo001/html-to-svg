#ifndef SATORI_H
#define SATORI_H

#include <string>
#include <vector>

struct font_options {
    std::string name;       // Font family name
    std::vector<unsigned char> data; // Binary font data (TTF/OTF)
    int weight = 400;
    bool italic = false;
};

struct satori_options {
    int width = 0;          // 0 means auto-width
    int height = 0;         // 0 means auto-height
    std::vector<font_options> fonts;
};

std::string satori(const std::string& html, const satori_options& options);

#endif // SATORI_H