/* Pass the path to HorizonForbiddenWest.exe. The file is opened read-only.
   All changes are private to this test process. No game code is called. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <wchar.h>
#undef NDEBUG
#include <assert.h>

static BYTE *image;
static HMODULE ammo_module;
static const wchar_t *host = L"fixture.exe";
static HMODULE host_module(const wchar_t *name)
{
    if (name) {
        assert(!wcscmp(name, L"HFWAmmoSwap.dll"));
        return ammo_module;
    }
    return (HMODULE)image;
}

static DWORD host_path(HMODULE module, wchar_t *out, DWORD capacity)
{
    assert(!module && wcslen(host) < capacity);
    wcscpy(out, host);
    return (DWORD)wcslen(out);
}

/* Supply a host name independent of the file backing the test image. Keep
   the player's latest diagnostic log intact even when running from a shell. */
#define GetModuleFileNameW host_path
#define GetModuleHandleW host_module
#define GetTempPathW(capacity, buffer) 0
#include "../GhostProgression/GhostProgression.c"
#undef GetTempPathW
#undef GetModuleHandleW
#undef GetModuleFileNameW

static void check_unavailable(unsigned offset, DWORD protection)
{
    DWORD old, ignored;
    assert(VirtualProtect(image + offset, 1, protection, &old));
    assert(!mapped_sites(image));
    assert(VirtualProtect(image + offset, 1, old, &ignored));
}

static void simulated_ammo(void) { abort(); }

/* Ammo Swap 1.1.1 hook sites on Steam 1.5.80.0. No game or Ammo Swap
   routine runs. Only the existing jumps and their ownership matter here. */
static const unsigned ammo_sites[] = {
    0x120a8b0, 0x1233cd0, 0x38c410, 0x373030, 0x6bee20, 0x153b770, 0x15ac350, 0x1541ec0,
    0x153dbf0, 0x153eb60, 0x153dd20, 0x153e730, 0x153eac0, 0x1535cb0, 0x15ac490,
    0x15d9100, 0x15da500, 0x3c7e40, 0x3bf800, 0x12315b0, 0x1231660, 0x123e140,
    0x123e000, 0xe781e0, 0xe86af0
};

static void rebase_slot(unsigned slot, unsigned target)
{
    IMAGE_DOS_HEADER *dos = (void *)image;
    IMAGE_NT_HEADERS64 *pe = (void *)(image + dos->e_lfanew);
    BYTE **address = (void *)(image + slot);
    assert((uintptr_t)*address == pe->OptionalHeader.ImageBase + target || *address == image + target);
    DWORD old, ignored;
    assert(VirtualProtect(address, sizeof *address, PAGE_READWRITE, &old));
    *address = image + target;
    assert(VirtualProtect(address, sizeof *address, old, &ignored));
}

static void reject_reset_change(unsigned site)
{
    DWORD old, ignored;
    assert(VirtualProtect(image + site, 1, PAGE_EXECUTE_READWRITE, &old));
    image[site] ^= 1;
    start();
    assert(!ghost_active() && !ghost_image);
    image[site] ^= 1;
    assert(VirtualProtect(image + site, 1, old, &ignored));
}

int main(int argc, char **argv)
{
    wchar_t path[32768];
    bool ammo = argc == 3 && !strcmp(argv[2], "--ammo-swap");
    assert((argc == 2 || ammo) && MultiByteToWideChar(CP_UTF8, 0, argv[1], -1, path, ARRAYSIZE(path)));
    HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    assert(file != INVALID_HANDLE_VALUE);
    HANDLE mapping = CreateFileMappingW(file, NULL, PAGE_READONLY | SEC_IMAGE, 0, 0, NULL);
    assert(mapping);
    image = MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, 0);
    assert(image && mapped_sites(image) && progression_sites(image));

    struct LoaderCallbacks callbacks = {0};
    plugin_initialize(&callbacks);
    assert(callbacks.on_win_main);
    callbacks.on_win_main();
    assert(!ghost_image && !ghost_active());
    host = L"Z:\\ghost-fixture\\HorizonForbiddenWest.exe";
    assert(game_executable_path() && !supported_game(host));

    check_unavailable(0x337250, PAGE_READONLY);
    check_unavailable(0x18338f8, PAGE_NOACCESS);
    check_unavailable(0x3ba590, PAGE_READONLY);
    check_unavailable(0x1837d18, PAGE_NOACCESS);
    check_unavailable(0x2008f40, PAGE_READONLY | PAGE_GUARD);
    check_unavailable(0x897a600, PAGE_NOACCESS);
    check_unavailable(0x8983150, PAGE_NOACCESS);

    DWORD old, ignored;
    BYTE *write_site = image + 0x348940;
    assert(VirtualProtect(write_site, 1, PAGE_EXECUTE_READWRITE, &old));
    *write_site ^= 1;
    assert(mapped_sites(image) && !progression_sites(image));
    callbacks.on_win_main();
    assert(!ghost_image && !ghost_active());
    *write_site ^= 1;
    assert(VirtualProtect(write_site, 1, old, &ignored));

    /* MapViewOfFile does not run the loader's relocation pass. */
    rebase_slot(0x183d610, 0x384840);
    rebase_slot(0x18338f8, 0x373030);
    BYTE **factory = (void *)(image + 0x183d610);
    reject_reset_change(0x373030);
    reject_reset_change(0x18338f8);
    reject_reset_change(0x3ba593);
    BYTE patched[ARRAYSIZE(ammo_sites)][5], execute[32];
    if (ammo) {
        assert(MH_Initialize() == MH_OK);
        for (size_t i = 0; i < ARRAYSIZE(ammo_sites); ++i)
            assert(MH_CreateHook(image + ammo_sites[i], (void *)simulated_ammo, NULL) == MH_OK);
        assert(MH_EnableHook(MH_ALL_HOOKS) == MH_OK);
        for (size_t i = 0; i < ARRAYSIZE(ammo_sites); ++i)
            memcpy(patched[i], image + ammo_sites[i], 5);
        callbacks.on_win_main(); /* unknown hook */
        assert(!ghost_image && !ghost_active());
        ammo_module = (HMODULE)image; /* another module owns the detour */
        callbacks.on_win_main();
        assert(!ghost_image && !ghost_active());
        ammo_module = GetModuleHandleW(NULL);
        assert(ammo_swap_entry(image + 0x373030));
    }
    reject_reset_change(0x373035);
    memcpy(execute, image + 0x373030, sizeof execute);

    callbacks.on_win_main();
    assert(ghost_active() && ghost_image == image && *factory != image + 0x384840);
    assert(ghost_ref(image, 0x18338f8) == image + 0x373030);
    assert((void *)stock_menu_action == image + 0x373030 && confirm_methods.slots[4] == (uintptr_t)confirm_reset);
    assert(!memcmp(execute, image + 0x373030, sizeof execute));
    if (ammo) {
        for (size_t i = 0; i < ARRAYSIZE(ammo_sites); ++i) {
            assert(!memcmp(patched[i], image + ammo_sites[i], 5));
            assert(MH_EnableHook(image + ammo_sites[i]) == MH_ERROR_ENABLED);
        }
    } else assert(MH_EnableHook(image + 0x373030) == MH_ERROR_NOT_CREATED);
    const unsigned hooks[] = {0x337250, 0xee11b0, 0x336b50, 0xe75660, 0xe74520, 0x9046c0, 0x3be2f0};
    for (size_t i = 0; i < ARRAYSIZE(hooks); ++i)
        assert(MH_EnableHook(image + hooks[i]) == MH_ERROR_ENABLED);
    ghost_remove_dialog();
    assert(*factory == image + 0x384840 && MH_Uninitialize() == MH_OK);
    assert(UnmapViewOfFile(image) && CloseHandle(mapping) && CloseHandle(file));
    puts(ammo ? "Ghost startup preserved all 25 simulated Ammo Swap hooks and rejected unrelated detours." :
                "Ghost startup passed with stock menu dispatch, inaccessible pages and signature mismatch checks.");
    return 0;
}
