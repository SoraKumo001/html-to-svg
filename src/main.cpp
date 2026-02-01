#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <windows.h>
#include <wininet.h>
#include <regex>
#include "satori.h"

#pragma comment(lib, "wininet.lib")

std::vector<unsigned char> download_url(const std::string& url, const std::string& user_agent = "Mozilla/5.0") {
    std::vector<unsigned char> data;
    HINTERNET hInternet = InternetOpenA(user_agent.c_str(), INTERNET_OPEN_TYPE_DIRECT, NULL, NULL, 0);
    if (!hInternet) return data;
    HINTERNET hUrl = InternetOpenUrlA(hInternet, url.c_str(), NULL, 0, INTERNET_FLAG_RELOAD, 0);
    if (!hUrl) { InternetCloseHandle(hInternet); return data; }
    char buffer[8192]; DWORD bytesRead = 0;
    while (InternetReadFile(hUrl, buffer, sizeof(buffer), &bytesRead) && bytesRead > 0) {
        unsigned char* b = (unsigned char*)buffer;
        data.insert(data.end(), b, b + bytesRead);
    }
    InternetCloseHandle(hUrl); InternetCloseHandle(hInternet);
    return data;
}

std::string convert_to_utf8(const std::string& str) {
    if (str.empty()) return "";
    if (str.size() >= 3 && (unsigned char)str[0] == 0xEF && (unsigned char)str[1] == 0xBB && (unsigned char)str[2] == 0xBF) {
        return str.substr(3);
    }
    
    // Strict UTF-8 check
    int nw = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, str.c_str(), (int)str.size(), NULL, 0);
    if (nw > 0) return str;

    // Try CP932
    nw = MultiByteToWideChar(932, 0, str.c_str(), (int)str.size(), NULL, 0);
    if (nw > 0) {
        std::vector<wchar_t> wbuf(nw);
        MultiByteToWideChar(932, 0, str.c_str(), (int)str.size(), wbuf.data(), nw);
        int n8 = WideCharToMultiByte(CP_UTF8, 0, wbuf.data(), nw, NULL, 0, NULL, NULL);
        std::string res(n8, 0);
        WideCharToMultiByte(CP_UTF8, 0, wbuf.data(), nw, &res[0], n8, NULL, NULL);
        return res;
    }

    return str;
}

void discover_google_fonts(const std::string& html, satori_options& options) {
    static const std::regex link_regex(R"(<link[^>]+href=["'](https://fonts\.googleapis\.com/css2?[^"']+)["'])");
    static const std::regex face_regex(R"(@font-face\s*\{([^}]+)\})");
    static const std::regex family_regex(R"(font-family:\s*['"]?([^'";]+)['"]?)");
    static const std::regex url_regex(R"(src:\s*url\((https://[^)]+)\))");
    static const std::regex weight_regex(R"(font-weight:\s*(\d+))");

    auto words_begin = std::sregex_iterator(html.begin(), html.end(), link_regex);
    auto end_iter = std::sregex_iterator();

    for (std::sregex_iterator i = words_begin; i != end_iter; ++i) {
        std::string css_url = (*i)[1].str();
        // Use an old User Agent to force Google Fonts to return TTF instead of WOFF2
        // FreeType doesn't support WOFF2 by default without brotli.
        auto css_data = download_url(css_url, "Mozilla/4.0 (compatible; MSIE 8.0; Windows NT 6.0; Trident/4.0)");
        std::string css_content((const char*)css_data.data(), css_data.size());
        if (css_content.empty()) continue;

        auto face_begin = std::sregex_iterator(css_content.begin(), css_content.end(), face_regex);
        for (std::sregex_iterator j = face_begin; j != end_iter; ++j) {
            std::string block = (*j)[1].str();
            std::string family, url;
            int weight = 400;
            std::smatch m;
            if (std::regex_search(block, m, family_regex)) family = m[1].str();
            if (std::regex_search(block, m, url_regex)) url = m[1].str();
            if (std::regex_search(block, m, weight_regex)) weight = std::stoi(m[1].str());

            if (!family.empty() && !url.empty()) {
                auto data = download_url(url); // Fonts themselves can be downloaded with standard UA
                if (!data.empty()) options.fonts.push_back({family, data, weight, false});
                if (options.fonts.size() >= 100) return;
            }
        }
    }
}

int main(int argc, char** argv) {
    if (argc < 3) return 1;
    std::string input_file = argv[1];
    std::string output_file = argv[2];

    std::ifstream ifs(input_file, std::ios::binary);
    if (!ifs) return 1;
    std::stringstream ss; ss << ifs.rdbuf();
    std::string html = convert_to_utf8(ss.str());

    satori_options options;
    options.width = argc > 3 ? std::stoi(argv[3]) : 1024;
    options.height = argc > 4 ? std::stoi(argv[4]) : 0;

    discover_google_fonts(html, options);

    std::string result = satori(html, options);
    if (result.empty()) return 1;

    std::ofstream ofs(output_file, std::ios::binary);
    ofs << result;
    return 0;
}