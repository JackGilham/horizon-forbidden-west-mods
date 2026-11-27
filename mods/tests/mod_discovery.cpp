#ifdef NDEBUG
#undef NDEBUG
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "../ModSettings/Discovery.h"
#include <algorithm>
#include <cassert>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace fs = std::filesystem;
using namespace mod_settings;

static void put(const fs::path& p,const std::string& content = {}) {
    fs::create_directories(p.parent_path());
    std::ofstream out(p,std::ios::binary);
    out << content;
    assert(out.good());
}
static const NativeMod& mod(const Discovery& result,const wchar_t* name) {
    const auto it = std::find_if(result.mods.begin(),result.mods.end(),[&](const auto& m) {return m.name == name;});
    assert(it != result.mods.end());
    return *it;
}
static std::string json_path(const fs::path& p) {
    auto text = p.generic_u8string();
    assert(text.find('"') == text.npos);
    return '"' + text + '"';
}
static void check_while_open(const fs::path& deployed,const fs::path& game,DWORD creation) {
    HANDLE handle = CreateFileW(deployed.c_str(),GENERIC_READ | GENERIC_WRITE,0,nullptr,creation,FILE_ATTRIBUTE_NORMAL,nullptr);
    assert(handle != INVALID_HANDLE_VALUE);
    wchar_t resolved[32768];
    DWORD length = GetFinalPathNameByHandleW(handle,resolved,static_cast<DWORD>(std::size(resolved)),FILE_NAME_NORMALIZED);
    assert(length && length < std::size(resolved));
    assert(trusted_config_target(deployed,fs::path(resolved),game));
    assert(CloseHandle(handle));
}
static void check(const fs::path& base) {
    auto game = base / L"game", legacy = game / L"plugins", newer = game / L"nativemods";
    auto a = legacy / L"Alpha.dll", b = legacy / L"Beta.DlL";
    auto ini = legacy / L"ALPHA.INI", general = legacy / L"shared.ini";
    auto w = legacy / L"WeaponRanges.ini", personal = legacy / L"WeaponRanges.local.ini";
    auto own = newer / L"Red Mod", nested = own / L"profiles" / L"controller.ini";
    for (const auto& p : {a,b,ini,general,w,legacy/L"SharpshotRange.dll",legacy/L"SharpshotRange.ini",
                           legacy/L"Beta"/L"input.InI",legacy/L"misc"/L"camera.ini",own/L"Red Mod.dll",
                           own/L"helper.dll",own/L"graphics.ini",nested,newer/L"Other"/L"unused.dll",
                           game/L"mods"/L"Old"/L"Old.dll",game/L"HorizonForbiddenWest.ini"}) put(p);
    auto d = discover(game);
    assert(d.mods.size() == 4 && d.unassigned.size() == 3);
    assert(discover(game/L"").mods.size() == d.mods.size());
    assert(mod(d,L"Alpha").files.at(0).path == ini);
    assert(mod(d,L"Beta").files.at(0).name == L"Beta\\input.InI");
    assert(mod(d,L"Red Mod").files.at(1).path == nested);
    assert(mod(d,L"Weapon Ranges").files.at(0).path == w && mod(d,L"Weapon Ranges").files.at(0).override_path == personal);
    assert(trusted_config_target(ini,ini,game) && trusted_config_target(personal,personal,game));
    assert(!trusted_config_target(legacy/L"missing.ini",legacy/L"missing.ini",game));
    assert(!trusted_config_target(game/L"HorizonForbiddenWest.ini",game/L"HorizonForbiddenWest.ini",game));
    assert(!trusted_config_target(ini,a,game) && !trusted_config_target(a,a,game));
    check_while_open(ini,game,OPEN_EXISTING);
    check_while_open(personal,game,CREATE_NEW);
    d = discover(game);
    assert(mod(d,L"Weapon Ranges").files.size() == 1 && d.unassigned.size() == 3);
    put(legacy/L"WeaponRanges.dll");
    d = discover(game);
    assert(mod(d,L"Sharpshot Range").files.at(0).name == L"SharpshotRange.ini");
    assert(mod(d,L"Weapon Ranges").files.at(0).override_path.empty());
    assert(d.unassigned.size() == 3); // the external mod has no declared .local override
    put(newer/L"Alpha"/L"Alpha.dll");
    put(newer/L"Alpha"/L"other.ini");
    d = discover(game);
    assert(mod(d,L"Alpha (plugins\\Alpha.dll)").files.size() == 1);
    assert(mod(d,L"Alpha (nativemods\\Alpha\\Alpha.dll)").files.size() == 1);

    auto staging = base / L"staging", staged_mod = staging / L"Alpha-package" / L"plugins";
    auto staged = staged_mod / L"profiles" / L"mapped.ini";
    auto mapped = legacy / L"profiles" / L"mapped.ini";
    auto outside = base / L"outside" / L"target.ini";
    auto trap = legacy / L"unrelated.ini", fake = legacy / L"fake.ini";
    put(staging/L"__vortex_staging_folder"); put(staged); put(outside); put(staged_mod/L"other.ini");
    fs::create_directories(mapped.parent_path());
    constexpr DWORD user_symlink = 2; // SYMBOLIC_LINK_FLAG_ALLOW_UNPRIVILEGED_CREATE
    if (!CreateSymbolicLinkW(mapped.c_str(),staged.c_str(),user_symlink)) {
        assert(GetLastError() == ERROR_PRIVILEGE_NOT_HELD);
        std::cout << "File symlink fixtures skipped (Windows symlink privilege).\n";
        return;
    }
    assert(CreateSymbolicLinkW(trap.c_str(),outside.c_str(),user_symlink));
    assert(CreateSymbolicLinkW(fake.c_str(),(staged_mod/L"other.ini").c_str(),user_symlink));
    assert(CreateSymbolicLinkW((legacy/L"directory-link").c_str(),outside.parent_path().c_str(),user_symlink|SYMBOLIC_LINK_FLAG_DIRECTORY));
    auto manifest = game / L"vortex.deployment.json";
    auto entry = R"({"relPath":"plugins\\profiles\\mapped.ini","source":"Alpha-package","target":"","time":42})";
    auto start = std::string(R"({"gameId":"horizonforbiddenwest","targetPath":)") + json_path(game) +
                 R"(,"stagingPath":)" + json_path(staging) + R"(,"files":[)";
    put(manifest,start+entry+"]}");
    assert(trusted_config_target(mapped,staged,game));
    check_while_open(mapped,game,OPEN_EXISTING);
    assert(!trusted_config_target(mapped,staged_mod/L"other.ini",game));
    assert(!trusted_config_target(trap,outside,game));
    assert(!trusted_config_target(fake,staged_mod/L"other.ini",game));
    d = discover(game);
    assert(d.unassigned.size() == 4);
    bool found_mapped = false;
    for (const auto& f : d.unassigned) {
        assert(f.path != fake && f.path != trap && f.path.parent_path() != legacy/L"directory-link");
        if (f.path == mapped) found_mapped = true;
    }
    assert(found_mapped);
    put(manifest,start+entry+","+entry+"]}");
    assert(!trusted_config_target(mapped,staged,game));
    put(manifest,"{malformed");
    assert(!trusted_config_target(mapped,staged,game));
    const auto hard_link = legacy/L"hard.ini";
    assert(CreateHardLinkW(hard_link.c_str(),outside.c_str(),nullptr));
    check_while_open(hard_link,game,OPEN_EXISTING);
}
int wmain(int argc,wchar_t** argv) {
    assert(argc == 3);
    const fs::path root = fs::absolute(argv[2]).lexically_normal().make_preferred();
    if (std::wstring_view(argv[1]) == L"--list") {
        auto result = discover(root);
        for (const auto& m : result.mods)
            std::wcout << m.name << L": " << m.files.size() << L" configs\n";
        std::wcout << L"Unassigned: " << result.unassigned.size() << L"\n";
        return 0;
    }
    if (std::wstring_view(argv[1]) != L"--fixture" || fs::exists(root)) return 2;
    check(root);
    std::cout << "Native mod configuration discovery checks passed.\n";
}
