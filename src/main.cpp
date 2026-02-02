#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <map>
#include <windows.h>
#include <wininet.h>
#include <shlobj.h>
#include "satori.h"

#pragma comment(lib, "wininet.lib")
#pragma comment(lib, "shell32.lib")

std::vector<unsigned char> download_url(const std::string& url, const std::string& user_agent = "Mozilla/5.0") {
    std::vector<unsigned char> data;
    HINTERNET hInternet = InternetOpenA(user_agent.c_str(), INTERNET_OPEN_TYPE_DIRECT, NULL, NULL, 0);
    if (!hInternet) return data;
    HINTERNET hUrl = InternetOpenUrlA(hInternet, url.c_str(), NULL, 0, INTERNET_FLAG_RELOAD, 0);
    if (!hUrl) { InternetCloseHandle(hInternet); return data; }
    char buffer[8192]; DWORD bytesRead = 0;
    while (InternetReadFile(hUrl, buffer, sizeof(buffer), &bytesRead) && bytesRead > 0) {
        data.insert(data.end(), (unsigned char*)buffer, (unsigned char*)buffer + bytesRead);
    }
    InternetCloseHandle(hUrl); InternetCloseHandle(hInternet);
    return data;
}

std::string convert_to_utf8(const std::string& str) {
    if (str.empty()) return "";
    int nw = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, str.c_str(), (int)str.size(), NULL, 0);
    if (nw > 0) return str;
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

std::vector<unsigned char> read_font_file(const std::wstring& path) {
    std::ifstream ifs(path, std::ios::binary);
    if (!ifs) return {};
    return std::vector<unsigned char>((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
}

void discover_system_fonts(satori_options& options) {
    HKEY hKey;
    wchar_t bs = (wchar_t)0x5C;
    std::wstring keyPath = L"SOFTWARE"; keyPath += bs; keyPath += L"Microsoft"; keyPath += bs;
    keyPath += L"Windows NT"; keyPath += bs; keyPath += L"CurrentVersion"; keyPath += bs; keyPath += L"Fonts";
    
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, keyPath.c_str(), 0, KEY_READ, &hKey) != ERROR_SUCCESS) return;

    wchar_t font_dir[MAX_PATH];
    SHGetSpecialFolderPathW(NULL, font_dir, CSIDL_FONTS, FALSE);
    std::wstring font_dir_s = font_dir;
    if (font_dir_s.back() != bs) font_dir_s += bs;

    wchar_t vName[512], vData[1024];
    DWORD vNameSize, vDataSize, type;

    for (DWORD i = 0; ; ++i) {
        vNameSize = 512; vDataSize = 1024 * sizeof(wchar_t);
        if (RegEnumValueW(hKey, i, vName, &vNameSize, NULL, &type, (LPBYTE)vData, &vDataSize) != ERROR_SUCCESS) break;

        std::wstring name = vName, file = vData;
        bool match = (name.find(L"Meiryo") != std::wstring::npos || name.find(L"MS Gothic") != std::wstring::npos || 
                     name.find(L"MS Mincho") != std::wstring::npos || name.find(L"Yu Gothic") != std::wstring::npos ||
                     name.find(L"Arial") != std::wstring::npos || name.find(L"Segoe UI") != std::wstring::npos);
        
        if (match) {
            std::wstring full_path = file;
            if (file.find(L":") == std::wstring::npos) full_path = font_dir_s + file;
            auto data = read_font_file(full_path);
            if (!data.empty()) {
                std::string family = "sans-serif";
                if (name.find(L"Meiryo") != std::wstring::npos) family = "Meiryo";
                else if (name.find(L"MS Gothic") != std::wstring::npos) family = "MS Gothic";
                else if (name.find(L"MS Mincho") != std::wstring::npos) family = "MS Mincho";
                else if (name.find(L"Yu Gothic") != std::wstring::npos) family = "Yu Gothic";
                else if (name.find(L"Arial") != std::wstring::npos) family = "Arial";
                else if (name.find(L"Segoe UI") != std::wstring::npos) family = "Segoe UI";

                int weight = (name.find(L"Bold") != std::wstring::npos) ? 700 : 400;
                options.fonts.push_back({family, data, weight, name.find(L"Italic") != std::wstring::npos});
            }
        }
    }
    RegCloseKey(hKey);
}

int main(int argc, char** argv) {
    if (argc < 3) return 1;
    std::string in_f = argv[1], out_f = argv[2];
    std::ifstream ifs(in_f, std::ios::binary);
    if (!ifs) return 1;
    std::stringstream ss; ss << ifs.rdbuf();
    std::string html = convert_to_utf8(ss.str());
    satori_options opt;
    opt.width = argc > 3 ? std::stoi(argv[3]) : 1024;
    opt.height = argc > 4 ? std::stoi(argv[4]) : 0;
    discover_system_fonts(opt);
    std::string res = satori(html, opt);
    if (res.empty()) return 1;
    std::ofstream ofs(out_f, std::ios::binary);
    ofs << res;
    return 0;
}
