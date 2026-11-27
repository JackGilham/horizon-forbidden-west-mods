#include "Ini.h"
#include "Discovery.h"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <climits>
#include <cstring>
#include <stdexcept>

namespace mod_settings {
namespace fs = std::filesystem;
namespace {
struct File {
    HANDLE h;
    explicit File(HANDLE handle) : h(handle) {}
    File(const File &) = delete;
    File &operator=(const File &) = delete;
    ~File() { if (h != INVALID_HANDLE_VALUE) CloseHandle(h); }
};
struct Identity {
    std::uint64_t volume, id;
};
constexpr unsigned utf16le = 1200, utf16be = 1201;
[[noreturn]] void fail(const char *message) { throw std::runtime_error(message); }

Identity identity(HANDLE file)
{
    BY_HANDLE_FILE_INFORMATION info{};
    if (!GetFileInformationByHandle(file, &info))
        fail("Could not verify the configuration file identity.");
    return {info.dwVolumeSerialNumber, (static_cast<std::uint64_t>(info.nFileIndexHigh) << 32) | info.nFileIndexLow};
}

fs::path final_path(HANDLE h)
{
    DWORD size = GetFinalPathNameByHandleW(h, nullptr, 0, FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);
    if (!size) fail("Could not verify the configuration file location.");
    std::wstring path(size, 0);
    DWORD used = GetFinalPathNameByHandleW(h, path.data(), size, FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);
    if (!used || used >= size) fail("Could not verify the configuration file location.");
    path.resize(used);
    if (path.compare(0, 8, L"\\\\?\\UNC\\") == 0) return L"\\\\" + path.substr(8);
    if (path.compare(0, 4, L"\\\\?\\") == 0) path.erase(0, 4);
    return path;
}

std::string read_bytes(HANDLE h)
{
    LARGE_INTEGER size;
    if (!GetFileSizeEx(h, &size) || size.QuadPart < 0 || size.QuadPart > INT_MAX)
        fail("This file is too large for the text editor.");
    std::string bytes(static_cast<size_t>(size.QuadPart), '\0');
    DWORD read = 0;
    if (!bytes.empty() && (!ReadFile(h, bytes.data(), static_cast<DWORD>(bytes.size()), &read, nullptr)
                           || read != bytes.size()))
        fail("Could not read the entire configuration file.");
    return bytes;
}

std::wstring decode_mb(const std::string &bytes, unsigned cp, DWORD flags)
{
    if (bytes.empty()) return {};
    if (bytes.size() > INT_MAX) fail("This text is too large.");
    int len = static_cast<int>(bytes.size());
    int n = MultiByteToWideChar(cp, flags, bytes.data(), len, nullptr, 0);
    if (!n) fail("This file uses an unsupported text encoding.");
    std::wstring value(n, 0);
    if (MultiByteToWideChar(cp, flags, bytes.data(), len, value.data(), n) != n)
        fail("Could not decode this text.");
    return value;
}

std::string encode_mb(const std::wstring &text, unsigned cp)
{
    if (text.empty()) return {};
    if (text.size() > INT_MAX) fail("This text is too large.");
    int len = static_cast<int>(text.size());
    BOOL used = FALSE;
    BOOL *substitution = cp == CP_UTF8 ? nullptr : &used;
    DWORD flags = cp == CP_UTF8 ? WC_ERR_INVALID_CHARS : WC_NO_BEST_FIT_CHARS;
    int n = WideCharToMultiByte(cp, flags, text.data(), len, nullptr, 0, nullptr, substitution);
    if (!n || used) fail("This character cannot be saved in the file's encoding.");
    std::string result(n, 0);
    if (WideCharToMultiByte(cp, flags, text.data(), len, result.data(), n, nullptr, substitution) != n || used)
        fail("This character cannot be saved in the file's encoding.");
    return result;
}

std::string encode(const IniFile &file, const std::wstring &text)
{
    std::string out = file.bytes.substr(0, file.bom);
    if (file.encoding != utf16le && file.encoding != utf16be) return out + encode_mb(text, file.encoding);
    for (wchar_t ch : text) {
        char lo = static_cast<char>(ch & 255), hi = static_cast<char>(ch >> 8);
        out.push_back(file.encoding == utf16le ? lo : hi);
        out.push_back(file.encoding == utf16le ? hi : lo);
    }
    return out;
}

void decode(IniFile &f)
{
    const auto &s = f.bytes;
    if (s.compare(0, 2, "\xff\xfe") == 0 || s.compare(0, 2, "\xfe\xff") == 0) {
        if (s.size() % 2) fail("This UTF-16 file is incomplete.");
        f.bom = 2;
        f.encoding = static_cast<unsigned char>(s[0]) == 255 ? utf16le : utf16be;
        for (size_t i = 2; i < s.size(); i += 2) {
            unsigned a = static_cast<unsigned char>(s[i]), b = static_cast<unsigned char>(s[i + 1]);
            f.text.push_back(static_cast<wchar_t>(f.encoding == utf16le ? a | (b << 8) : (a << 8) | b));
        }
    } else {
        if (s.compare(0, 3, "\xef\xbb\xbf") == 0) f.bom = 3;
        try {
            f.text = decode_mb(s.substr(f.bom), CP_UTF8, MB_ERR_INVALID_CHARS);
        } catch (const std::runtime_error &) {
            if (f.bom) throw;
            f.encoding = GetACP();
            f.text = decode_mb(s, f.encoding, 0);
        }
    }
    if (f.text.find(L'\0') != std::wstring::npos || encode(f, f.text) != s)
        fail("This file cannot be edited without changing its encoding.");
}

bool space(wchar_t c) { return c == L' ' || c == L'\t'; }
bool marker(wchar_t c) { return c == L';' || c == L'#'; }
std::wstring trim(const std::wstring &s)
{
    size_t a = 0, b = s.size();
    while (a < b && space(s[a])) ++a;
    while (a < b && space(s[b - 1])) --b;
    return s.substr(a, b - a);
}
void append_comment(std::wstring &dst, const std::wstring &s)
{
    if (s.empty()) return;
    if (!dst.empty()) dst.push_back(L'\n');
    dst += s;
}

void parse(IniFile &f)
{
    const auto &text = f.text;
    std::wstring section, comments, paragraph;
    bool first_eol = true;
    auto attach_notes = [&]() {
        paragraph.clear();
        if (!comments.empty()) {
            append_comment(section.empty() ? f.notes : f.section_notes[section], comments);
            comments.clear();
        }
    };
    for (size_t line = 0; line < text.size();) {
        size_t end = text.find_first_of(L"\r\n", line);
        if (end == text.npos) end = text.size();
        size_t next = end;
        if (next < text.size() && text[next] == L'\r') ++next;
        if (next < text.size() && text[next] == L'\n') ++next;
        if (first_eol && end < next) {
            f.newline = text.substr(end, next - end);
            first_eol = false;
        }
        size_t start = line;
        line = next;
        while (start < end && space(text[start])) ++start;
        if (start == end) { attach_notes(); continue; }
        if (marker(text[start])) { append_comment(comments, trim(text.substr(start + 1, end - start - 1))); continue; }
        if (text[start] == L'[') {
            size_t close = start + 1;
            while (close < end && text[close] != L']') ++close;
            if (close < end) {
                section = trim(text.substr(start + 1, close - start - 1));
                f.sections.emplace_back(section, next);
                size_t rest = close + 1;
                while (rest < end && space(text[rest])) ++rest;
                if (rest < end && marker(text[rest]))
                    append_comment(comments, trim(text.substr(rest + 1, end - rest - 1)));
            }
            attach_notes();
            continue;
        }
        size_t delim = start;
        while (delim < end && text[delim] != L'=' && text[delim] != L':') ++delim;
        if (delim == end) { attach_notes(); continue; }
        std::wstring key = trim(text.substr(start, delim - start));
        if (key.empty()) { comments.clear(); continue; }
        if (!comments.empty()) paragraph = comments;
        else if (!paragraph.empty()) comments = L"Earlier in this section\n" + paragraph;
        size_t a = delim + 1, b = end;
        while (a < b && space(text[a])) ++a;
        if (a > delim + 1 && a + 1 < end && marker(text[a]) && space(text[a + 1])) {
            append_comment(comments, trim(text.substr(a + 1, end - a - 1)));
            f.keys.push_back({section, key, {}, comments, delim + 1, delim + 1, 0});
            comments.clear();
            continue;
        }
        wchar_t quoted = 0;
        for (size_t i = a; i < end; ++i) {
            if (i == a && (text[i] == L'"' || text[i] == L'\'')) {
                quoted = text[i];
            } else if (quoted && text[i] == quoted) {
                size_t slash = i;
                while (slash > a && text[slash - 1] == L'\\') --slash;
                if ((i - slash) % 2 == 0) quoted = 0;
            } else if (!quoted && i > a && space(text[i - 1]) && marker(text[i])) {
                append_comment(comments, trim(text.substr(i + 1, end - i - 1)));
                b = i;
                break;
            }
        }
        while (b > a && space(text[b - 1])) --b;
        wchar_t quote = 0;
        if (b >= a + 2 && (text[a] == L'"' || text[a] == L'\'') && text[b - 1] == text[a]) {
            quote = text[a++];
            --b;
        }
        f.keys.push_back({section, key, text.substr(a, b - a), comments, a, b, quote});
        comments.clear();
    }
    attach_notes();
}

bool write_contents(HANDLE file, const std::string &s)
{
    LARGE_INTEGER start = {};
    if (s.size() > MAXDWORD || !SetFilePointerEx(file, start, nullptr, FILE_BEGIN)) return false;
    DWORD written = 0;
    return (s.empty() || (WriteFile(file, s.data(), static_cast<DWORD>(s.size()), &written, nullptr) &&
                          written == s.size())) && SetEndOfFile(file) && FlushFileBuffers(file);
}
void discard(HANDLE file)
{
    FILE_DISPOSITION_INFO del = {TRUE};
    SetFileInformationByHandle(file, FileDispositionInfo, &del, sizeof del);
}
void verify_value(const std::wstring &value)
{
    if (value.find_first_of(L"\r\n") != value.npos || value.find(L'\0') != value.npos)
        fail("This INI value must fit on a single line.");
}
} // namespace

std::string utf8(const std::wstring &value) { return encode_mb(value, CP_UTF8); }
std::wstring from_utf8(const std::string &value) { return decode_mb(value, CP_UTF8, MB_ERR_INVALID_CHARS); }

IniFile read_ini(const fs::path &path, const fs::path &root, bool optional)
{
    IniFile file;
    file.path = path;
    File in(CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr));
    if (in.h == INVALID_HANDLE_VALUE) {
        if (optional && GetLastError() == ERROR_FILE_NOT_FOUND) return file;
        fail("Could not open this INI. Close other editors and reopen the file.");
    }
    if (!trusted_config_target(path, final_path(in.h), root)) fail("The INI link points outside this mod installation.");
    file.exists = true;
    const auto id = identity(in.h);
    file.volume = id.volume;
    file.file_id = id.id;
    file.bytes = read_bytes(in.h);
    decode(file);
    parse(file);
    return file;
}

std::wstring new_value(const IniFile &file, const IniKey &key, const std::wstring &value)
{
    verify_value(value);
    // Check just this line, including its original spacing and inline comment.
    // Try the author's quoting first. Some INI readers disagree on escaping,
    // so do not invent an escape sequence when no literal round trip exists.
    size_t begin = key.begin - (key.quote ? 1 : 0), end = key.end + (key.quote ? 1 : 0);
    size_t line = begin ? file.text.find_last_of(L"\r\n", begin - 1) : std::wstring::npos;
    line = line == std::wstring::npos ? 0 : line + 1;
    size_t eol = file.text.find_first_of(L"\r\n", end);
    if (eol == std::wstring::npos) eol = file.text.size();
    IniFile old;
    old.text = file.text.substr(line, eol - line);
    parse(old);
    if (old.keys.size() != 1) fail("Could not identify this INI line.");
    for (wchar_t quote : {key.quote, L'"', L'\'', L'\0'}) {
        std::wstring token;
        if (quote) token += quote;
        token += value;
        if (quote) token += quote;
        IniFile probe;
        probe.text = old.text;
        probe.text.replace(begin - line, end - begin, token);
        parse(probe);
        if (probe.keys.size() == 1 && probe.keys[0].value == value && probe.keys[0].comment == old.keys[0].comment) {
            std::wstring result = file.text;
            result.replace(begin, end - begin, token);
            return result;
        }
    }
    fail("This value cannot be represented on this INI line without changing its comment or meaning.");
}

std::wstring add_value(const IniFile &file, const IniKey &key, const std::wstring &value)
{
    verify_value(value);
    IniFile entry;
    entry.text = key.name + L"=";
    if (key.quote) entry.text.append(2, key.quote);
    parse(entry);
    if (entry.keys.size() != 1) fail("Could not create this personal override.");
    std::wstring pair = new_value(entry, entry.keys[0], value) + file.newline;
    for (const auto &s : file.sections) {
        if (CompareStringOrdinal(s.first.c_str(), -1, key.section.c_str(), -1, TRUE) != CSTR_EQUAL) continue;
        auto result = file.text;
        bool needs_eol = s.second && result[s.second - 1] != L'\r' && result[s.second - 1] != L'\n';
        result.insert(s.second, (needs_eol ? file.newline : L"") + pair);
        return result;
    }
    if (key.section.empty()) return pair + file.text;
    auto result = file.text;
    if (!result.empty() && result.back() != L'\n' && result.back() != L'\r') result += file.newline;
    if (!result.empty()) result += file.newline;
    return result + L"[" + key.section + L"]" + file.newline + pair;
}

void save_ini(const IniFile &snapshot, const std::wstring &text, const fs::path &root)
{
    std::string bytes = encode(snapshot, text);
    const auto &path = snapshot.path;
    if (!snapshot.exists && !trusted_config_target(path, path, root))
        fail("Could not verify the destination of the new personal INI.");
    // Write through the original file handle. This preserves Vortex symlinks,
    // hardlinks, permissions and streams and denies other writers during commit.
    DWORD access = GENERIC_READ | GENERIC_WRITE;
    if (!snapshot.exists) access |= DELETE;
    File out(CreateFileW(path.c_str(), access, 0, nullptr, snapshot.exists ? OPEN_EXISTING : CREATE_NEW,
                         FILE_ATTRIBUTE_NORMAL, nullptr));
    if (out.h == INVALID_HANDLE_VALUE) fail("Could not save. The file may be read-only, busy or replaced. Reopen it and try again.");
    const auto resolved = final_path(out.h);
    if (!trusted_config_target(path, resolved, root)) {
        if (!snapshot.exists) discard(out.h);
        fail("The INI link changed. Reopen the mod.");
    }
    if (snapshot.exists) {
        const auto id = identity(out.h);
        if (id.volume != snapshot.volume || id.id != snapshot.file_id || read_bytes(out.h) != snapshot.bytes)
            fail("The INI changed outside the menu. Reopen it before saving.");
    }
    if (snapshot.exists && bytes == snapshot.bytes) return;
    if (!snapshot.exists) {
        if (!write_contents(out.h, bytes)) { discard(out.h); fail("Could not save the new personal INI."); }
        return;
    }
    // Stage a durable recovery copy before modifying a linked file in place.
    // An incomplete write never discards the only copy of the old contents.
    fs::path backup_path = resolved;
    backup_path += L".modsettings-recovery";
    File backup(CreateFileW(backup_path.c_str(), GENERIC_WRITE | DELETE, 0, nullptr, CREATE_NEW,
                            FILE_ATTRIBUTE_NORMAL, nullptr));
    if (backup.h == INVALID_HANDLE_VALUE)
        fail("Could not create the recovery copy. Check for a previous .modsettings-recovery file beside this INI.");
    if (!write_contents(backup.h, snapshot.bytes)) {
        discard(backup.h);
        fail("Could not prepare the recovery copy. The original file is intact.");
    }
    if (!write_contents(out.h, bytes)) {
        if (write_contents(out.h, snapshot.bytes)) {
            discard(backup.h);
            fail("The save failed. The previous file contents were restored.");
        }
        fail("The save failed. The previous contents are in the adjacent .modsettings-recovery file.");
    }
    discard(backup.h);
}
} // namespace mod_settings
