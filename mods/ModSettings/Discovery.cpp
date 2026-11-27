#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "Discovery.h"
#include <algorithm>
#include <climits>
#include <fstream>
#include <iterator>
#include <map>
#include <string_view>

namespace mod_settings {
namespace fs = std::filesystem;
namespace {
using View = std::wstring_view;
int compare(View a, View b) {
    if (a.empty() || b.empty())
        return a.empty() == b.empty() ? 0 : a.empty() ? -1 : 1;
    return CompareStringOrdinal(a.data(), static_cast<int>(a.size()), b.data(),
                                static_cast<int>(b.size()), TRUE) - CSTR_EQUAL;
}
struct Less {
    bool operator()(const std::wstring& a, const std::wstring& b) const { return compare(a,b) < 0; }
};
bool same(const fs::path& a, const fs::path& b) { return compare(a.native(),b.native()) == 0; }
bool plain_dir(const fs::path& p) {
    auto attr = GetFileAttributesW(p.c_str());
    return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY) && !(attr & FILE_ATTRIBUTE_REPARSE_POINT);
}
bool plain_file(const fs::path& p) {
    auto attr = GetFileAttributesW(p.c_str());
    return attr != INVALID_FILE_ATTRIBUTES && !(attr & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_DEVICE));
}
bool safe_relative(const fs::path& p) {
    if (p.empty() || p.has_root_path()) return false;
    for (const auto& part : p) {
        const auto& name = part.native();
        if (name.empty() || name.find(L':') != name.npos || name.back() == L'.' || name.back() == L' ')
            return false;
    }
    return true;
}

fs::path normalize(fs::path p) {
    auto text = p.native();
    if (text.compare(0,8,L"\\\\?\\UNC\\") == 0) text = L"\\\\" + text.substr(8);
    else if (text.compare(0,4,L"\\\\?\\") == 0) text.erase(0,4);
    auto result = fs::path(text).lexically_normal().make_preferred();
    if (result.has_relative_path() && result.filename().empty()) result = result.parent_path();
    return result;
}
fs::path below(const fs::path& root, const fs::path& p) {
    auto i = root.begin(), j = p.begin();
    for (; i != root.end(); ++i, ++j)
        if (j == p.end() || !same(*i,*j)) return {};
    fs::path rest;
    for (; j != p.end(); ++j) rest /= *j;
    return safe_relative(rest) ? rest : fs::path{};
}
bool native_file(const fs::path& rel) {
    if (!safe_relative(rel)) return false;
    auto first = rel.begin();
    const auto count = std::distance(first,rel.end());
    return (same(*first,L"plugins") && count >= 2) || (same(*first,L"nativemods") && count >= 3);
}
bool regular_parents(fs::path base, const fs::path& relative_file) {
    if (!plain_dir(base)) return false;
    for (const auto& piece : relative_file.parent_path()) {
        base /= piece;
        if (!plain_dir(base)) return false;
    }
    return true;
}
fs::path final_file(const fs::path& p) {
    HANDLE file = CreateFileW(p.c_str(),FILE_READ_ATTRIBUTES,FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                              nullptr,OPEN_EXISTING,0,nullptr);
    if (file == INVALID_HANDLE_VALUE) return {};
    std::wstring name(32768,L'\0');
    DWORD n = GetFinalPathNameByHandleW(file,name.data(),static_cast<DWORD>(name.size()),FILE_NAME_NORMALIZED);
    CloseHandle(file);
    if (!n || n >= name.size()) return {};
    name.resize(n);
    return normalize(fs::path(name));
}

// Vortex identifies its deployed files by source mod, relative filename and
// optional destination subdirectory. Only accept the exact manifest entry.
using Files = std::map<std::wstring,fs::path,Less>;
struct Deployment { fs::path staging; Files files; };
struct InvalidJson {};
class Json {
    View text;
    size_t pos = 0;
    wchar_t next() {
        if (pos == text.size()) throw InvalidJson{};
        return text[pos++];
    }
public:
    explicit Json(View input) : text(input) {}
    wchar_t peek() {
        pos = text.find_first_not_of(L" \r\n\t",pos);
        if (pos == View::npos) pos = text.size();
        return pos < text.size() ? text[pos] : 0;
    }
    bool take(wchar_t c) { if (peek() != c) return false; ++pos; return true; }
    void expect(wchar_t c) { if (!take(c)) throw InvalidJson{}; }
    std::wstring string() {
        expect(L'"');
        std::wstring value;
        for (wchar_t c = next(); c != L'"'; c = next()) {
            if (c < 0x20) throw InvalidJson{};
            if (c == L'\\') {
                c = next();
                if (c == L'u') {
                    unsigned code = 0;
                    for (int i = 0; i < 4; ++i) {
                        wchar_t digit = next();
                        auto n = View(L"0123456789abcdef").find(digit >= L'A' && digit <= L'F' ? digit + 32 : digit);
                        if (n == View::npos) throw InvalidJson{};
                        code = code * 16 + static_cast<unsigned>(n);
                    }
                    c = static_cast<wchar_t>(code);
                } else {
                    auto at = View(L"\"\\/bfnrt").find(c);
                    if (at == View::npos) throw InvalidJson{};
                    c = View(L"\"\\/\b\f\n\r\t")[at];
                }
            }
            if (!c) throw InvalidJson{};
            value.push_back(c);
        }
        return value;
    }
    template<class F> void object(F field) {
        expect(L'{');
        if (take(L'}')) return;
        do { auto key = string(); expect(L':'); field(key); } while (take(L','));
        expect(L'}');
    }
    template<class F> void array(F item) {
        expect(L'[');
        if (take(L']')) return;
        do { item(); } while (take(L','));
        expect(L']');
    }
    void skip(int depth = 0) {
        if (depth > 64) throw InvalidJson{};
        switch (peek()) {
        case L'{': object([&](const auto&) { skip(depth+1); }); break;
        case L'[': array([&]() { skip(depth+1); }); break;
        case L'"': string(); break;
        default: {
            auto end = text.find_first_of(L",}] \t\r\n",pos);
            if (end == pos || end == View::npos) throw InvalidJson{};
            pos = end;
        }
        }
    }
};
Deployment deployment(const fs::path& root) {
    const auto manifest = root / L"vortex.deployment.json";
    if (!plain_file(manifest)) return {};
    std::ifstream stream(manifest,std::ios::binary);
    std::string bytes{std::istreambuf_iterator<char>(stream), {}};
    if (bytes.empty() || bytes.size() > INT_MAX) return {};
    int count = MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,bytes.data(),static_cast<int>(bytes.size()),nullptr,0);
    if (!count) return {};
    std::wstring decoded(count,0);
    if (!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,bytes.data(),static_cast<int>(bytes.size()),decoded.data(),count)) return {};
    View text(decoded);
    if (text.front() == 0xfeff) text.remove_prefix(1);
    Json json(text);
    Deployment result;
    std::wstring game_id, target;
    try {
        json.object([&](const auto& key) {
            if (key == L"stagingPath") result.staging = normalize(json.string());
            else if (key == L"targetPath") target = json.string();
            else if (key == L"gameId") game_id = json.string();
            else if (key == L"files") json.array([&] {
                fs::path rel, source, subdir;
                json.object([&](const auto& field) {
                    if (field == L"relPath") rel = json.string();
                    else if (field == L"source") source = json.string();
                    else if (field == L"target") subdir = json.string();
                    else json.skip();
                });
                if ((!subdir.empty() && !safe_relative(subdir)) || !safe_relative(rel) ||
                    !safe_relative(source) || source.has_parent_path()) return;
                auto deployed = (subdir / rel).make_preferred();
                if (!native_file(deployed)) return;
                auto extension = deployed.extension();
                if (!same(extension,L".dll") && !same(extension,L".ini")) return;
                auto [it, inserted] = result.files.emplace(deployed.native(),source / rel);
                if (!inserted) it->second.clear();
            });
            else json.skip();
        });
        if (json.peek()) return {};
    } catch (const InvalidJson&) { return {}; }
    if (game_id != L"horizonforbiddenwest" || !same(normalize(target),root) ||
        !result.staging.is_absolute() || !plain_file(result.staging / L"__vortex_staging_folder"))
        return {};
    return result;
}

bool verified_file(const fs::path& root, const fs::path& p, const fs::path& resolved, const Deployment& vortex) {
    auto rel = below(root,p);
    if (!native_file(rel) || !regular_parents(root,rel) || resolved.empty() || !plain_file(resolved))
        return false;
    auto local = below(root,resolved);
    if (native_file(local) && same(p.extension(),resolved.extension()) && regular_parents(root,local))
        return true;
    auto it = vortex.files.find(rel.native());
    return it != vortex.files.end() && !it->second.empty() && same(vortex.staging / it->second,resolved) &&
           regular_parents(vortex.staging,it->second);
}
bool readable_file(const fs::path& root, const fs::path& p, const Deployment& vortex) {
    if (plain_file(p)) return true;
    return verified_file(root,p,final_file(p),vortex);
}

struct Folder { std::vector<fs::path> dlls, inis, dirs; };
Folder list(const fs::path& root, const fs::path& dir, const Deployment& vortex) {
    Folder result;
    if (!plain_dir(dir)) return result;
    std::error_code ec;
    for (fs::directory_iterator it(dir,ec), end; !ec && it != end; it.increment(ec)) {
        auto p = it->path();
        auto attr = GetFileAttributesW(p.c_str());
        if (attr == INVALID_FILE_ATTRIBUTES) continue;
        if (attr & FILE_ATTRIBUTE_DIRECTORY) {
            if (!(attr & FILE_ATTRIBUTE_REPARSE_POINT)) result.dirs.push_back(std::move(p));
        } else {
            bool dll = same(p.extension(),L".dll");
            if ((dll || same(p.extension(),L".ini")) && readable_file(root,p,vortex))
                (dll ? result.dlls : result.inis).push_back(std::move(p));
        }
    }
    return result;
}

void nested_inis(const fs::path& root, std::vector<fs::path> dirs, const Deployment& vortex, std::vector<fs::path>& out) {
    while (!dirs.empty()) {
        auto dir = dirs.back();
        dirs.pop_back();
        auto contents = list(root,dir,vortex);
        out.insert(out.end(),contents.inis.begin(),contents.inis.end());
        dirs.insert(dirs.end(),contents.dirs.begin(),contents.dirs.end());
    }
}

std::wstring fallback_name(const fs::path& dll) {
    const auto s = dll.stem().native();
    if (compare(s,L"UntimedArena") == 0) return L"Untimed Arena Medals";
    if (compare(s,L"UntimedHuntingGrounds") == 0) return L"Untimed Hunting Ground Stripes";
    std::wstring result;
    for (size_t i = 0; i < s.size(); ++i) {
        if (i && s[i] >= L'A' && s[i] <= L'Z' && s[i-1] >= L'a' && s[i-1] <= L'z') result += L' ';
        result += s[i];
    }
    return result;
}
void order_files(std::vector<ConfigFile>& files) {
    std::sort(files.begin(),files.end(),[](const auto& a,const auto& b) {
        return compare(a.path.native(),b.path.native()) < 0;
    });
}
void collect(const fs::path& dir, const std::vector<fs::path>& dlls, const std::vector<fs::path>& inis,
             bool private_folder, Discovery& result) {
    const size_t begin = result.mods.size();
    for (const auto& dll : dlls) result.mods.push_back({fallback_name(dll),dll,{}});
    auto find_dll = [&](const fs::path& stem) -> NativeMod* {
        for (auto i = begin; i < result.mods.size(); ++i)
            if (same(result.mods[i].dll.stem(),stem)) return &result.mods[i];
        return nullptr;
    };
    NativeMod* ranges = find_dll(L"SharpshotRange");
    const auto base = dir / L"WeaponRanges.ini";
    const auto local = dir / L"WeaponRanges.local.ini";
    auto contains = [&](const fs::path& file) {
        return std::any_of(inis.begin(),inis.end(),[&](const auto& p) { return same(p,file); });
    };
    bool personal = ranges && contains(base) && !find_dll(L"WeaponRanges");
    if (personal) ranges->name = L"Weapon Ranges";
    for (const auto& file : inis) {
        if (personal && same(file,local)) continue;
        ConfigFile config{below(dir,file).native(),file,{}};
        NativeMod* owner = nullptr;
        if (personal && same(file,base)) { owner = ranges; config.override_path = local; }
        else if (private_folder && dlls.size() == 1) owner = &result.mods[begin];
        else if (same(file.parent_path(),dir)) owner = find_dll(file.stem());
        else {
            auto rel = below(dir,file);
            if (!rel.empty()) owner = find_dll(*rel.begin());
        }
        if (personal && same(file,dir / L"SharpshotRange.ini")) owner = nullptr;
        if (owner) owner->files.push_back(std::move(config));
        else result.unassigned.push_back(std::move(config));
    }
}
}

Discovery discover(const fs::path& game_root) {
    Discovery result;
    std::error_code ec;
    const auto root = normalize(fs::absolute(game_root,ec));
    if (ec || !plain_dir(root)) return result;
    const auto vortex = deployment(root);
    auto legacy = root / L"plugins";
    auto common = list(root,legacy,vortex);
    // Legacy mods may keep additional INIs in dedicated or shared subfolders.
    nested_inis(root,std::move(common.dirs),vortex,common.inis);
    collect(legacy,common.dlls,common.inis,false,result);
    auto native = root / L"nativemods";
    for (const auto& dir : list(root,native,vortex).dirs) {
        auto files = list(root,dir,vortex);
        // Native Loader resolves nativemods/<folder>/<folder>.dll; helper DLLs
        // in the package are dependencies, not separate configurable mods.
        auto main = std::find_if(files.dlls.begin(),files.dlls.end(),[&](const auto& p) { return same(p.stem(),dir.filename()); });
        if (main == files.dlls.end()) continue;
        nested_inis(root,std::move(files.dirs),vortex,files.inis);
        collect(dir,{*main},files.inis,true,result);
    }
    std::sort(result.mods.begin(),result.mods.end(),[](const auto& a,const auto& b) {
        int order = compare(a.name,b.name);
        return order ? order < 0 : compare(a.dll.native(),b.dll.native()) < 0;
    });
    for (size_t first = 0; first < result.mods.size();) {
        size_t end = first + 1;
        while (end < result.mods.size() && compare(result.mods[first].name,result.mods[end].name) == 0)
            ++end;
        for (size_t i = first; i < end; ++i) {
            auto& mod = result.mods[i];
            if (end - first > 1) mod.name += L" (" + below(root,mod.dll).native() + L")";
            order_files(mod.files);
        }
        first = end;
    }
    for (auto& file : result.unassigned) file.name = below(root,file.path).native();
    order_files(result.unassigned);
    return result;
}

bool trusted_config_target(const fs::path& deployed_ini, const fs::path& resolved_target, const fs::path& game_root) {
    const auto root = normalize(game_root), p = normalize(deployed_ini), target = normalize(resolved_target);
    auto rel = below(root,p);
    if (!root.is_absolute() || !same(p.extension(),L".ini") || !native_file(rel) || !regular_parents(root,rel))
        return false;
    DWORD attr = GetFileAttributesW(p.c_str());
    if (attr == INVALID_FILE_ATTRIBUTES) {
        if (GetLastError() != ERROR_FILE_NOT_FOUND || !same(p,target) || !same(p.filename(),L"WeaponRanges.local.ini"))
            return false;
        const auto vortex = deployment(root);
        const auto directory = p.parent_path();
        return readable_file(root,directory/L"WeaponRanges.ini",vortex) &&
               readable_file(root,directory/L"SharpshotRange.dll",vortex) &&
               !readable_file(root,directory/L"WeaponRanges.dll",vortex);
    }
    auto actual = final_file(p);
    if (actual.empty() || !same(actual,target)) return false;
    if (plain_file(p) && same(p,target)) return true;
    return verified_file(root,p,target,deployment(root));
}
}
