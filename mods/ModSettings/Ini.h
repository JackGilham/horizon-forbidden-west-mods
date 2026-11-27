#pragma once
#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace mod_settings {
struct IniKey {
    std::wstring section, name, value, comment;
    size_t begin, end;  // Value span inside the decoded, original document.
    wchar_t quote;
};

struct IniFile {
    std::filesystem::path path;
    bool exists = false;
    std::uint64_t volume = 0, file_id = 0;
    std::string bytes;
    std::wstring text;
    unsigned encoding = 65001;
    size_t bom = 0;
    std::vector<IniKey> keys;
    std::vector<std::pair<std::wstring, size_t>> sections;
    std::wstring notes;
    std::map<std::wstring, std::wstring> section_notes;
    std::wstring newline = L"\r\n";
};

// Failures throw std::exception with a player-facing UTF-8 message.
IniFile read_ini(const std::filesystem::path &path, const std::filesystem::path &root, bool optional);
std::wstring new_value(const IniFile &file, const IniKey &key, const std::wstring &value);
std::wstring add_value(const IniFile &file, const IniKey &key, const std::wstring &value);
void save_ini(const IniFile &snapshot, const std::wstring &text, const std::filesystem::path &root);
std::string utf8(const std::wstring &value);
std::wstring from_utf8(const std::string &value);
}
