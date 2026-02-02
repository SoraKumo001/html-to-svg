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

std::string convert_to_utf8(const std::string &str)
{
  if (str.empty())
    return "";
  int nw = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, str.c_str(), (int)str.size(), NULL, 0);
  if (nw > 0)
    return str;
  nw = MultiByteToWideChar(932, 0, str.c_str(), (int)str.size(), NULL, 0);
  if (nw > 0)
  {
    std::vector<wchar_t> wbuf(nw);
    MultiByteToWideChar(932, 0, str.c_str(), (int)str.size(), wbuf.data(), nw);
    int n8 = WideCharToMultiByte(CP_UTF8, 0, wbuf.data(), (int)wbuf.size(), NULL, 0, NULL, NULL);
    std::string res(n8, 0);
    WideCharToMultiByte(CP_UTF8, 0, wbuf.data(), (int)wbuf.size(), &res[0], n8, NULL, NULL);
    return res;
  }
  return str;
}

std::vector<unsigned char> read_font_file(const std::wstring &path)
{
  std::ifstream ifs(path, std::ios::binary);
  if (!ifs)
    return {};
  return std::vector<unsigned char>((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
}

std::wstring to_lower(std::wstring s)
{
  std::transform(s.begin(), s.end(), s.begin(), ::towlower);
  return s;
}

std::vector<std::wstring> split_families(const std::string &family)
{
  std::vector<std::wstring> result;
  std::wstring family_w;
  int n = MultiByteToWideChar(CP_UTF8, 0, family.c_str(), -1, NULL, 0);
  if (n <= 0)
    return result;
  family_w.assign(n, 0);
  MultiByteToWideChar(CP_UTF8, 0, family.c_str(), -1, &family_w[0], n);
  if (family_w.find(L'\0') != std::wstring::npos)
    family_w.erase(family_w.find(L'\0'));

  std::wstringstream ss(family_w);
  std::wstring item;
  const wchar_t *trim_chars = L" \t\r\n\"'";
  while (std::getline(ss, item, L','))
  {
    size_t first = item.find_first_not_of(trim_chars);
    if (std::wstring::npos == first)
      continue;
    size_t last = item.find_last_not_of(trim_chars);
    result.push_back(to_lower(item.substr(first, (last - first + 1))));
  }
  return result;
}

std::vector<unsigned char> try_load_font(HKEY hKey, const std::wstring &font_dir, const std::wstring &family, int weight, bool italic, bool exact_style)
{
  wchar_t vName[512], vData[1024];
  DWORD vNameSize, vDataSize, type;

  for (DWORD i = 0;; ++i)
  {
    vNameSize = 512;
    vDataSize = 1024 * sizeof(wchar_t);
    if (RegEnumValueW(hKey, i, vName, &vNameSize, NULL, &type, (LPBYTE)vData, &vDataSize) != ERROR_SUCCESS)
      break;

    std::wstring regName = to_lower(vName);
    if (regName.find(family) != std::wstring::npos)
    {
      if (exact_style)
      {
        bool has_bold = (regName.find(L"bold") != std::wstring::npos);
        bool has_italic = (regName.find(L"italic") != std::wstring::npos || regName.find(L"oblique") != std::wstring::npos);
        if (((weight > 500) == has_bold) && (italic == has_italic))
        {
          std::wstring file = vData;
          std::wstring full_path = file;
          if (file.find(L":") == std::wstring::npos)
            full_path = font_dir + file;
          auto data = read_font_file(full_path);
          if (!data.empty())
          {
            std::wcout << L"    -> Match: " << vName << std::endl;
            return data;
          }
        }
      }
      else
      {
        std::wstring file = vData;
        std::wstring full_path = file;
        if (file.find(L":") == std::wstring::npos)
          full_path = font_dir + file;
        auto data = read_font_file(full_path);
        if (!data.empty())
        {
          std::wcout << L"    -> Style-fallback: " << vName << std::endl;
          return data;
        }
      }
    }
  }
  return {};
}

std::vector<unsigned char> windows_font_loader(const std::string &family, int weight, bool italic)
{
  std::cout << "Request: " << family << " (w=" << weight << (italic ? ", i" : "") << ")" << std::endl;

  HKEY hKey;
  wchar_t bs = (wchar_t)0x5C;
  std::wstring keyPath = L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Fonts";
  if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, keyPath.c_str(), 0, KEY_READ, &hKey) != ERROR_SUCCESS)
    return {};

  wchar_t font_dir_buf[MAX_PATH];
  SHGetSpecialFolderPathW(NULL, font_dir_buf, CSIDL_FONTS, FALSE);
  std::wstring font_dir = font_dir_buf;
  if (font_dir.back() != bs)
    font_dir += bs;

  auto families = split_families(family);

  // Default fallbacks
  families.push_back(L"meiryo");
  families.push_back(L"yu gothic");
  families.push_back(L"ms gothic");
  families.push_back(L"ms mincho");

  std::vector<unsigned char> result;

  for (const auto &f : families)
  {
    std::wstring target = f;
    if (f == L"sans-serif" || f == L"arial" || f == L"helvetica")
      target = L"meiryo";
    else if (f == L"serif" || f == L"times new roman")
      target = L"ms mincho";
    else if (f == L"monospace" || f == L"courier new")
      target = L"ms gothic";

    result = try_load_font(hKey, font_dir, target, weight, italic, true);
    if (!result.empty())
      break;

    result = try_load_font(hKey, font_dir, target, weight, italic, false);
    if (!result.empty())
      break;
  }

  if (result.empty())
  {
    wchar_t vName[512], vData[1024];
    DWORD vNameSize, vDataSize, type;
    if (RegEnumValueW(hKey, 0, vName, &vNameSize, NULL, &type, (LPBYTE)vData, &vDataSize) == ERROR_SUCCESS)
    {
      std::wstring file = vData;
      std::wstring full_path = file;
      if (file.find(L":") == std::wstring::npos)
        full_path = font_dir + file;
      result = read_font_file(full_path);
      if (!result.empty())
        std::wcout << L"    -> Last resort: " << vName << std::endl;
    }
  }

  RegCloseKey(hKey);
  return result;
}

int main(int argc, char **argv)
{
  if (argc < 3)
    return 1;
  std::string in_f = argv[1], out_f = argv[2];
  std::ifstream ifs(in_f, std::ios::binary);
  if (!ifs)
    return 1;
  std::stringstream ss;
  ss << ifs.rdbuf();
  std::string html = convert_to_utf8(ss.str());

  satori_options opt;
  opt.width = argc > 3 ? std::stoi(argv[3]) : 1024;
  opt.height = argc > 4 ? std::stoi(argv[4]) : 0;
  opt.font_loader = windows_font_loader;

  std::string res = satori(html, opt);
  if (res.empty())
    return 1;

  std::ofstream ofs(out_f, std::ios::binary);
  ofs << res;
  return 0;
}
