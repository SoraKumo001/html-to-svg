#ifndef SATORI_H
#define SATORI_H

#include <string>
#include <vector>
#include <functional>

namespace satori_html {

// Callback type to get font data for a family/weight
using font_loader_t = std::function<std::vector<unsigned char>(const std::string& family, int weight, bool italic)>;

struct satori_options {
    int width = 0;
    int height = 0;
    font_loader_t font_loader;
};

} // namespace satori_html

std::string satori(const std::string& html, const satori_html::satori_options& options);

#endif // SATORI_H
