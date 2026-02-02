#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <map>
#include <windows.h>
#include <shlobj.h>
#include <algorithm>
#include "satori.h"

using namespace satori_html;

std::string convert_to_utf8(const std::string& str) {
    if (str.empty()) return "";
    int nw = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, str.c_str(), (int)str.size(), NULL, 0);
    if (nw > 0) return str;
    nw = MultiByteToWideChar(932, 0, str.c_str(), (int)str.size(), NULL, 0);
    if (nw > 0) {
        std::vector<wchar_t> wbuf(nw);
        MultiByteToWideChar(932, 0, str.c_str(), (int)str.size(), wbuf.data(), nw);
        int n8 = WideCharToMultiByte(CP_UTF8, 0, wbuf.data(), (int)wbuf.size(), NULL, 0, NULL, NULL);
        std::string res(n8, 0);
        WideCharToMultiByte(CP_UTF8, 0, wbuf.data(), (int)wbuf.size(), &res[0], n8, NULL, NULL);
        return res;
    }
    return str;
}

std::vector<unsigned char> read_font_file(const std::wstring& path) {
    std::ifstream ifs(path, std::ios::binary);
    if (!ifs) return {};
    return std::vector<unsigned char>((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
}

std::wstring to_lower(std::wstring s) {
    std::transform(s.begin(), s.end(), s.begin(), ::towlower);
    return s;
}

std::vector<unsigned char> windows_font_loader(const std::string& family, int weight, bool italic) {
    std::cout << "Satori requested: " << family << " weight=" << weight << (italic ? " italic" : "") << std::endl;

    HKEY hKey;
    wchar_t bs = (wchar_t)0x5C;
    std::wstring keyPath = L"SOFTWARE"; keyPath += bs; keyPath += L"Microsoft"; keyPath += bs;
    keyPath += L"Windows NT"; keyPath += bs; keyPath += L"CurrentVersion"; keyPath += bs; keyPath += L"Fonts";
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, keyPath.c_str(), 0, KEY_READ, &hKey) != ERROR_SUCCESS) return {};

    wchar_t font_dir[MAX_PATH];
    SHGetSpecialFolderPathW(NULL, font_dir, CSIDL_FONTS, FALSE);
    std::wstring font_dir_s = font_dir; if (font_dir_s.back() != bs) font_dir_s += bs;

    std::wstring target_w;
    int n = MultiByteToWideChar(CP_UTF8, 0, family.c_str(), -1, NULL, 0);
    target_w.assign(n, 0); MultiByteToWideChar(CP_UTF8, 0, family.c_str(), -1, &target_w[0], n);
    if (target_w.find(L'\0') != std::wstring::npos) target_w.erase(target_w.find(L'\0'));

    // Map generic names to Windows Japanese fonts
    std::wstring effective_family = to_lower(target_w);
    if (effective_family == L"sans-serif" || effective_family == L"arial" || effective_family == L"helvetica") {
        effective_family = L"meiryo";
    } else if (effective_family == L"serif" || effective_family == L"times new roman") {
        effective_family = L"ms mincho";
    } else if (effective_family == L"monospace" || effective_family == L"courier new") {
        effective_family = L"ms gothic";
    }

    std::vector<unsigned char> result;
    wchar_t vName[512], vData[1024];
    DWORD vNameSize, vDataSize, type;

    // Pass 1: Try to find family + weight/italic match
    for (DWORD i = 0; ; ++i) {
        vNameSize = 512; vDataSize = 1024 * sizeof(wchar_t);
        if (RegEnumValueW(hKey, i, vName, &vNameSize, NULL, &type, (LPBYTE)vData, &vDataSize) != ERROR_SUCCESS) break;
        std::wstring regName = to_lower(vName);
        if (regName.find(effective_family) != std::wstring::npos) {
            bool has_bold = (regName.find(L"bold") != std::wstring::npos);
            bool has_italic = (regName.find(L"italic") != std::wstring::npos || regName.find(L"oblique") != std::wstring::npos);
            if (((weight > 500) == has_bold) && (italic == has_italic)) {
                std::wstring file = vData;
                std::wstring full_path = file;
                if (file.find(L":") == std::wstring::npos) full_path = font_dir_s + file;
                result = read_font_file(full_path);
                if (!result.empty()) {
                    std::wcout << L"  -> Found: " << vName << L" (" << file << L")" << std::endl;
                    break;
                }
            }
        }
    }

    // Pass 2: Try to find ANY match for the family
    if (result.empty()) {
        for (DWORD i = 0; ; ++i) {
            vNameSize = 512; vDataSize = 1024 * sizeof(wchar_t);
            if (RegEnumValueW(hKey, i, vName, &vNameSize, NULL, &type, (LPBYTE)vData, &vDataSize) != ERROR_SUCCESS) break;
            std::wstring regName = to_lower(vName);
            if (regName.find(effective_family) != std::wstring::npos) {
                std::wstring file = vData;
                std::wstring full_path = file;
                if (file.find(L":") == std::wstring::npos) full_path = font_dir_s + file;
                result = read_font_file(full_path);
                if (!result.empty()) {
                    std::wcout << L"  -> Found (Fallback): " << vName << L" (" << file << L")" << std::endl;
                    break;
                }
            }
        }
    }

    RegCloseKey(hKey);
    return result;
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
    opt.font_loader = windows_font_loader;

    std::string res = satori(html, opt);
    if (res.empty()) return 1;

    std::ofstream ofs(out_f, std::ios::binary);
    ofs << res;
    return 0;
}
