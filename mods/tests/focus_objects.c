#include "../ExtendedFocus/ObjectTags.c"
#undef NDEBUG
#include <assert.h>
#include <stdio.h>

static BYTE flower[0x80], cache[0x80], enemy[0x80], actor[3][0xb0], loot[0x50];
static BYTE focus[0x500], flower_resource[0x60], cache_resource[0x60], type[0x30], icon[0x30];
static BYTE palette[0x30], systems[0x260], manager[8], msg[0x38];
static int added, removed, linked, dropped, finished, cleared, visited;
static BOOL remaining, selection, fail_alloc, cancel_build, aware;
static void put(Obj object, size_t offset, Obj value) { *(Obj *)(object + offset) = value; }
static LONG refs(Obj object) { return *(LONG *)(object + 0x18); }
static void drop(Obj object) { assert(InterlockedDecrement((volatile LONG *)(object + 0x18)) >= 1); }

static BYTE select_target(Obj view, BYTE mode)
{
    assert(view == focus + 0x200 && !mode);
    ++visited;
    return (BYTE)selection;
}

static Obj lookup(Obj list, Obj descriptor)
{
    if (descriptor == image + 0x2197a90)
        return list == actor[2] + 0xa0 || (aware && list == actor[0] + 0xa0) ? enemy : NULL;
    assert(list == actor[1] + 0xa0);
    if (descriptor == image + 0x21cdc00) return loot;
    assert(descriptor == image + 0x21c0020);
    return cache;
}

static void stock_tag(Obj target, Obj message) { target[0x5a] = message[0x30]; }
static void stock_remove(Obj target, Obj message) { (void)target; (void)message; }
static void stock_finish(Obj l) { assert(l == loot); ++finished; }
static void query(Obj l, Obj answer) { assert(l == loot); answer[0x11] = (BYTE)remaining; }
static void clear(Obj m, Obj entity, BYTE value) { assert(m == manager && entity == actor[1] && !value); ++cleared; }
static void *alloc_anchor(size_t size) { assert(size == 0xa0); return fail_alloc ? NULL : malloc(size); }
static void weak(Obj handle)
{
    assert(ptr(handle, 0x18) == handle && !ptr(handle, 8) && !ptr(handle, 0x10));
    assert(!memcmp(handle - 0x1c, ptr(handle, 0) - 0x18, 16));
    ++linked;
}
static void settings_init(Obj settings)
{
    const size_t offsets[] = {0x18, 0x38, 0xc0, 0xc8};
    for (size_t i = 0; i < ARRAYSIZE(offsets); ++i) put(settings, offsets[i], type);
}
static void drop_text(Obj field) { assert(ptr(field, 0) == type); ++dropped; }
static void show(Obj native, Obj anchor, Obj t, Obj settings, void *option)
{
    assert(t == type && !option && refs(t) >= 3 && (settings[0x64] & 1));
    assert(ptr(settings, 0xd8) == (safe_icon ? palette : icon));
    put(native, 0, anchor);
    ++added;
    if (cancel_build) remove_marker(flower);
}
static void hide(Obj native, unsigned flags) { assert(!flags); free(ptr(native, 0)); ++removed; }

static void asset(Obj object, unsigned vt, const BYTE id[16])
{
    put(object, 0, image + vt);
    memcpy(object + 8, id, 16);
    *(LONG *)(object + 0x18) = 1;
}

/* Install the actual detours on private copies of this build's code pages,
   then call its hooked eligibility entry point with controlled game state. */
static void verify_sites(const char *path)
{
    HANDLE file = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE,
                              NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    assert(file != INVALID_HANDLE_VALUE);
    HANDLE map = CreateFileMappingW(file, NULL, PAGE_READONLY | SEC_IMAGE_NO_EXECUTE, 0, 0, NULL);
    assert(map);
    Obj stock = MapViewOfFile(map, FILE_MAP_READ, 0, 0, 0);
    Obj game = VirtualAlloc(NULL, 0x949f000, MEM_RESERVE, PAGE_NOACCESS);
    assert(stock && game);
    const unsigned pages[] = {0x106d000, 0x106e000, 0x1073000, 0x1085000, 0x1084000, 0x1094000, 0x1112000};
    for (size_t i = 0; i < ARRAYSIZE(pages); ++i) {
        Obj page = game + pages[i];
        assert(VirtualAlloc(page, 4096, MEM_COMMIT, PAGE_READWRITE));
        memcpy(page, stock + pages[i], 4096);
    }
    game[0x1094190] ^= 1;
    assert(!install_object_tags(game));
    game[0x1094190] ^= 1;
    game[0x106d2f3] ^= 1;
    assert(!install_object_tags(game));
    game[0x106d2f3] ^= 1;
    for (size_t i = 0; i < ARRAYSIZE(pages); ++i) {
        DWORD old;
        assert(VirtualProtect(game + pages[i], 4096, PAGE_EXECUTE_READ, &old));
    }
    assert(install_object_tags(game) && install_object_tags(game));
    /* Exercise the real stock predicate via its trampoline. Stub only the
       selection lookup called by both it and the expanded object check. */
    assert(MH_CreateHook(game + 0x10731c0, select_target, NULL) == MH_OK);
    assert(MH_EnableHook(game + 0x10731c0) == MH_OK);
    BYTE (*eligible)(Obj) = (void *)(game + 0x106e200);
    assert(!eligible(focus) && !visited);
    focus[0x4b0] = focus[0x177] = 1;
    assert(!eligible(focus) && !visited);
    focus[0x177] = 0;
    assert(!eligible(focus) && !visited);
    focus[0x164] = 4;
    assert(!eligible(focus) && visited == 1);
    selection = TRUE;
    assert(eligible(focus) && visited == 2);

    BYTE cube[0x80] = {0}, audio[8] = {0}, entry[0x20] = {0};
    BYTE handle[16] = {0}, target[0x28] = {0}, definition[0x60] = {0};
    put(focus, 0x378, handle); put(handle, 0, target); handle[15] = 8;
    put(target, 0x20, definition);
    put(focus, 0x3a8, cube);
    assert(eligible(focus) && visited == 3); /* Text only. */
    put(cube, 0x78, audio);
    assert(eligible(focus) && visited == 4);
    put(audio, 0, entry);
    assert(eligible(focus) && visited == 5); /* Empty streaming ID. */
    entry[0x10] = 1;
    assert(!eligible(focus) && visited == 6); /* Leave the shared button for playback. */
    entry[0x10] = 0; entry[0x1f] = 1;
    assert(!eligible(focus) && visited == 7);
    definition[0x58] = 1;
    assert(eligible(focus) && visited == 8); /* Stock explicitly allows tagging. */
    selection = FALSE;
    assert(!eligible(focus) && visited == 9);
    selection = TRUE; definition[0x58] = 0;
    put(focus, 0x3a8, NULL); put(focus, 0x378, NULL);
    assert(eligible(focus) && visited == 10); /* Back to an ordinary object. */
    assert(MH_Uninitialize() == MH_OK);
    for (size_t i = 0; i < ARRAYSIZE(pages); ++i)
        assert(!memcmp(stock + pages[i], game + pages[i], 4096));
    assert(VirtualAlloc(game + 0x8983000, 4096, MEM_COMMIT, PAGE_READWRITE));
    UnmapViewOfFile(stock);
    CloseHandle(map);
    CloseHandle(file);
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    verify_sites(argv[1]);
    component = lookup; tag_message = stock_tag; prepare_removal = stock_remove;
    finish_looting = stock_finish; query_loot = query; set_tag = clear;
    allocate = alloc_anchor; link_weak = weak; init_settings = settings_init;
    register_marker = show; unregister_marker = hide; release = drop; drop_string = drop_text;
    put(image, 0x8983150, systems); put(systems, 0x258, manager);
    Obj targets[] = {flower, cache, enemy};
    for (size_t i = 0; i < ARRAYSIZE(targets); ++i) {
        memset(actor[i] + 8, (int)i + 1, 16);
        put(targets[i], 0x48, actor[i]);
        targets[i][0x5d] = targets[i][0x5e] = 1;
    }
    const BYTE flower_id[] = {0x3f,0xdb,0x88,0xd8,0xef,0xd0,0x4b,0x9e,0x80,0xb4,0xba,0xa6,0x55,0x6f,0xd2,0x53};
    asset(cache_resource, 0x1941a20, cache_id);
    asset(flower_resource, 0x1941a20, flower_id);
    put(flower, 0x30, flower_resource); put(cache, 0x30, cache_resource); put(loot, 0x48, actor[1]);
    static Obj items[16087];
    cache_resource[0x29] = flower_resource[0x29] = 1;
    items[5] = flower_resource; observe_tag_assets(25, items);
    items[5] = cache_resource; observe_tag_assets(24, items);
    assert(flower_resource[0x29] && cache_resource[0x29]);
    observe_tag_assets(25, items);
    assert(!cache_resource[0x29] && !cache_resource[0x58] && flower_resource[0x29]);
    msg[0x30] = 1;
    on_tag(flower, msg); assert(!marker_count && !added);
    asset(type, 0x1986918, marker_id); items[1] = type; observe_tag_assets(2, items);
    asset(icon, 0x1843880, hud_icon_id);
    static BYTE rep[0x38];
    const BYTE rep_id[] = {0x77,0xbd,0xc7,0x36,0x83,0xf7,0x46,0xc4,0x8e,0xea,0xd3,0xc8,0x2f,0x0e,0x84,0xeb};
    asset(rep, 0x199d608, rep_id); put(rep, 0x20, type);
    items[10505] = rep; items[8492] = icon; observe_tag_assets(16087, items);
    assert(refs(type) == 2 && refs(icon) == 2);
    fail_alloc = TRUE; on_tag(flower, msg); fail_alloc = FALSE;
    assert(!marker_count && !added && refs(icon) == 2);
    on_tag(flower, msg); on_tag(flower, msg); on_tag(enemy, msg);
    assert(added == 1 && marker_count == 1 && refs(icon) == 3);
    aware = TRUE; on_tag(flower, msg); aware = FALSE;
    assert(!marker_count && removed == 1);
    cancel_build = TRUE; on_tag(flower, msg); cancel_build = FALSE;
    assert(!marker_count && added == removed);
    asset(palette, 0x1843880, safe_icon_id); items[3] = palette;
    observe_tag_assets(8, items); observe_tag_assets(8, items);
    remaining = TRUE; on_tag(cache, msg); on_tag(flower, msg);
    assert(marker_count == 2 && refs(palette) == 4);
    on_finish_looting(loot); assert(marker_count == 2 && !cleared && finished == 1);
    remaining = FALSE; on_finish_looting(loot);
    assert(marker_count == 1 && cleared == 1 && finished == 2);
    on_tag(cache, msg); assert(marker_count == 1 && cleared == 2);
    flower[0x5d] = 0; on_tag(flower, msg); assert(!marker_count);
    flower[0x5d] = 1; on_tag(flower, msg);
    msg[0x33] = 1; on_tag(flower, msg); assert(!marker_count);
    msg[0x33] = 0; on_tag(flower, msg);
    msg[0x30] = 0; on_tag(flower, msg); assert(!marker_count);
    msg[0x30] = 1; on_tag(flower, msg); on_removal(flower, msg); on_removal(flower, msg);
    assert(!marker_count && added == removed && added == linked && dropped == added * 4);
    assert(refs(type) == 2 && refs(icon) == 2 && refs(palette) == 2);
    VirtualFree(image, 0, MEM_RELEASE);
    puts("Audio log tag rules, Full Focus gates, Metal Flower and cache lifecycle, HUD refs and hooks passed.");
}
