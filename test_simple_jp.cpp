#include <iostream>
#include "satori.h"

int main() {
    satori_options options;
    options.width = 400;
    options.height = 200;
    // No fonts, should use Meiryo
    
    std::string html = "<html><body><h1>日本語</h1></body></html>";
    std::string svg = satori(html, options);
    
    if (svg.empty()) {
        std::cerr << "Failed" << std::endl;
        return 1;
    }
    
    std::cout << "Success, size: " << svg.size() << std::endl;
    return 0;
}
