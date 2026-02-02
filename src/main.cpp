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

// --- Utility Functions ---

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

std::wstring to_lower(std::wstring s) {
    std::transform(s.begin(), s.end(), s.begin(), ::towlower);
    return s;
}

// --- Font Cache System ---

struct CachedFont {
    std::wstring path;
    bool has_bold;
    bool has_italic;
};

class FontDatabase {
    std::map<std::wstring, std::vector<CachedFont>> m_families;
    std::map<std::wstring, std::vector<unsigned char>> m_file_cache;
    std::wstring m_font_dir;
    bool m_initialized = false;

public:
    void initialize() {
        if (m_initialized) return;

        wchar_t font_dir_buf[MAX_PATH];
        SHGetSpecialFolderPathW(NULL, font_dir_buf, CSIDL_FONTS, FALSE);
        m_font_dir = font_dir_buf;
        wchar_t bs = (wchar_t)0x5C;
        if (!m_font_dir.empty() && m_font_dir.back() != bs) m_font_dir += bs;

        HKEY hKey;
        std::wstring keyPath = L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Fonts";
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, keyPath.c_str(), 0, KEY_READ, &hKey) != ERROR_SUCCESS) return;

        wchar_t vName[512], vData[1024];
        DWORD vNameSize, vDataSize, type;

        for (DWORD i = 0; ; ++i) {
            vNameSize = 512; vDataSize = 1024 * sizeof(wchar_t);
            if (RegEnumValueW(hKey, i, vName, &vNameSize, NULL, &type, (LPBYTE)vData, &vDataSize) != ERROR_SUCCESS) break;

            std::wstring full_reg_name = to_lower(vName);
            std::wstring file_path = vData;
            if (file_path.find(L":") == std::wstring::npos) file_path = m_font_dir + file_path;

            CachedFont font;
            font.path = file_path;
            font.has_bold = (full_reg_name.find(L"bold") != std::wstring::npos);
            font.has_italic = (full_reg_name.find(L"italic") != std::wstring::npos || full_reg_name.find(L"oblique") != std::wstring::npos);

            // Split by '&' for combined entries (e.g. "MS Gothic & MS PGothic")
            std::vector<std::wstring> names;
            size_t start = 0, end;
            while ((end = full_reg_name.find(L" & ", start)) != std::wstring::npos) {
                names.push_back(full_reg_name.substr(start, end - start));
                start = end + 3;
            }
            names.push_back(full_reg_name.substr(start));

            for (auto& name : names) {
                std::wstring family = name;
                size_t paren = family.find(L'(');
                if (paren != std::wstring::npos) family = family.substr(0, paren);

                auto clean_family = [](std::wstring f) {
                    const wchar_t* styles[] = { L" bold", L" italic", L" regular", L" light", L" medium", L" black", L" semibold", L" thin", L" extra light" };
                    bool changed = true;
                    while (changed) {
                        changed = false;
                        for (auto s : styles) {
                            size_t pos = f.find(s);
                            if (pos != std::wstring::npos) {
                                f.erase(pos, wcslen(s));
                                changed = true;
                            }
                        }
                    }
                    while(!f.empty() && (f.back() == L' ' || f.back() == L'\t')) f.pop_back();
                    while(!f.empty() && (f.front() == L' ' || f.front() == L'\t')) f.erase(0, 1);
                    return f;
                };

                std::wstring clean = clean_family(family);
                if (!clean.empty()) {
                    m_families[clean].push_back(font);
                }
            }
        }

        RegCloseKey(hKey);
        m_initialized = true;
    }

    std::vector<unsigned char> load_file(const std::wstring& path) {
        if (m_file_cache.count(path)) return m_file_cache[path];

        std::ifstream ifs(path, std::ios::binary);
        if (!ifs) return {};
        std::vector<unsigned char> data((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
        m_file_cache[path] = data;
        return data;
    }

    std::vector<unsigned char> find_font(const std::wstring& family, int weight, bool italic) {
        if (!m_initialized) initialize();

        auto it = m_families.find(family);
        if (it == m_families.end()) return {};

        for (const auto& f : it->second) {
            bool is_bold = (weight > 500);
            if (f.has_bold == is_bold && f.has_italic == italic) {
                return load_file(f.path);
            }
        }
        return load_file(it->second[0].path);
    }
};

FontDatabase g_font_db;

std::vector<std::wstring> split_families(const std::string& family) {
    std::vector<std::wstring> result;
    std::wstring family_w;
    int n = MultiByteToWideChar(CP_UTF8, 0, family.c_str(), -1, NULL, 0);
    if (n <= 0) return result;
    family_w.assign(n, 0); MultiByteToWideChar(CP_UTF8, 0, family.c_str(), -1, &family_w[0], n);
    if (family_w.find(L'\0') != std::wstring::npos) family_w.erase(family_w.find(L'\0'));

    std::wstringstream ss(family_w);
    std::wstring item;
    const wchar_t* trim_chars = L" \t\r\n\"'" ;
    while (std::getline(ss, item, L',')) {
        size_t first = item.find_first_not_of(trim_chars);
        if (std::wstring::npos == first) continue;
        size_t last = item.find_last_not_of(trim_chars);
        result.push_back(to_lower(item.substr(first, (last - first + 1))));
    }
    return result;
}

std::vector<unsigned char> windows_font_loader(const std::string& family, int weight, bool italic) {
    static bool init_db = []() { g_font_db.initialize(); return true; }() ;
    std::cout << "Font Request: " << family << " (weight=" << weight << ")" << std::endl;

    auto families = split_families(family);
    families.push_back(L"meiryo");
    families.push_back(L"yu gothic");
    families.push_back(L"ms gothic");

    for (const auto& f : families) {
        std::wstring target = f;
        if (f == L"sans-serif" || f == L"arial" || f == L"helvetica") target = L"meiryo";
        else if (f == L"serif" || f == L"times new roman") target = L"ms mincho";
        else if (f == L"monospace" || f == L"courier new") target = L"ms gothic";

        auto data = g_font_db.find_font(target, weight, italic);
        if (!data.empty()) {
            std::wcout << L"  -> Selected: " << target << std::endl;
            return data;
        }
    }
    return {};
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