/* Arguments: installed Steam EXE, then DualSubtitles.dll from the built ZIP. */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include "../DualSubtitles/DualSubtitles.c"

static void verify_game(const wchar_t *path)
{
    assert(supported_game(path));
    HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    assert(file != INVALID_HANDLE_VALUE);
    HANDLE map = CreateFileMappingW(file, NULL, PAGE_READONLY | SEC_IMAGE_NO_EXECUTE, 0, 0, NULL);
    assert(map);
    BYTE *image = MapViewOfFile(map, FILE_MAP_READ, 0, 0, 0);
    assert(image);
    const IMAGE_DOS_HEADER *dos = (void *)image;
    const IMAGE_NT_HEADERS64 *pe = (void *)(image + dos->e_lfanew);

    /* Rebase the two pointers in private copies of the relevant pages. No
       writes to the installed image and no calls into game code. */
    game = VirtualAlloc(NULL, pe->OptionalHeader.SizeOfImage, MEM_RESERVE, PAGE_NOACCESS);
    assert(game);
    const DWORD pages[] = {0x1e6000, 0x6ab000, 0x188a000};
    for (size_t i = 0; i < ARRAYSIZE(pages); ++i) {
        BYTE *page = VirtualAlloc(game + pages[i], 4096, MEM_COMMIT, PAGE_READWRITE);
        assert(page);
        memcpy(page, image + pages[i], 4096);
    }
    const DWORD slots[] = {0x188a970 + 0x18, 0x188ae20 + 0x20};
    for (size_t i = 0; i < ARRAYSIZE(slots); ++i) {
        uintptr_t address = *(uintptr_t *)(image + slots[i]);
        assert(address >= pe->OptionalHeader.ImageBase &&
               address - pe->OptionalHeader.ImageBase < pe->OptionalHeader.SizeOfImage);
        *(BYTE **)(game + slots[i]) = game + (address - pe->OptionalHeader.ImageBase);
    }
    assert(supported_layout(game));
    game[0x6abb00] ^= 1;
    assert(!supported_layout(game));
    game[0x6abb00] ^= 1;
    DWORD protection;
    assert(VirtualProtect(game + 0x6ab000, 4096, PAGE_EXECUTE_READ, &protection));
    assert(MH_Initialize() == MH_OK);
    assert(MH_CreateHook(game + 0x6abb00, on_construct, NULL) == MH_OK);
    assert(MH_Uninitialize() == MH_OK);
    UnmapViewOfFile(image);
    CloseHandle(map);
    CloseHandle(file);
}

static const Listener *registered;
static BYTE manager[0xac0], *system_vtable;
static unsigned allocations, releases;
static BOOL fail;

static BYTE *construct(BYTE *self)
{
    assert(self == manager);
    *(BYTE ***)(self + 0xab8) = &system_vtable;
    return self;
}

static void subscribe(void *self, const Listener *listener)
{
    assert(self == &system_vtable && !registered);
    registered = listener;
}

static BYTE *reserve_text(size_t size)
{
    if (fail) return NULL;
    ++allocations;
    BYTE *data = malloc(size);
    assert(data);
    return data;
}

static void free_text(BYTE *data)
{
    assert(data);
    ++releases;
    free(data);
}

static void verify_events(void)
{
    construct_manager = construct;
    allocate = reserve_text;
    release = free_text;
    assert(on_construct(manager) == manager && !registered);
    system_vtable = game + 0x188a970;
    *(Subscribe *)(system_vtable + 0x18) = subscribe;
    assert(on_construct(manager) == manager && registered);

    /* Stock startup group 1, slot 84, in native UUID byte order. */
    const BYTE id[] = {0x47,0x08,0x3d,0xa3,0xc5,0x66,0x4f,0x7d,0xba,0x21,0x12,0xc3,0x78,0x6b,0x79,0x6a};
    BYTE object[0x38] = {0}, unrelated[0x38] = {0}, missing[0x38] = {0};
    *(BYTE **)object = *(BYTE **)missing = game + 0x188ae20;
    memcpy(object + 8, id, 16);
    memcpy(unrelated + 8, id, 16);
    BYTE **text = (BYTE **)(object + 0x20);
    WORD *length = (WORD *)(object + 0x28);
    *text = reserve_text(4);
    memcpy(*text, "Body", 4);
    *length = 4;
    BYTE *objects[] = {NULL, unrelated, missing, object};
    Group group = {4, 4, objects};
    GroupEvent finish = registered->events[0];
    registered->events[2](NULL, &group);
    registered->events[1](NULL, &group);
    finish(NULL, NULL);
    finish(NULL, &(Group){4, 3, objects});
    assert(!applied && allocations == 1 && releases == 0);
    fail = TRUE;
    finish(NULL, &group);
    assert(allocation_failed && !applied && !releases && *length == 4 && !memcmp(*text, "Body", 4));
    fail = FALSE;
    finish(NULL, &group);
    assert(applied && allocations == 2 && releases == 1 && *length == 5 && !memcmp(*text, "Corps", 5));
    assert(!*(BYTE **)(unrelated + 0x20) && !*(BYTE **)(missing + 0x20));
    finish(NULL, &group);
    assert(allocations == 2 && releases == 1);

    /* Exercise all binary-search positions and byte lengths, including
       accents, timing markup, and the longest multi-line lore entries. */
    for (DWORD i = 0; i < translations->count; ++i) {
        const Entry *entry = &translations->entries[i];
        memcpy(object + 8, entry->id, 16);
        assert(lookup(object + 8) == entry);
        finish(NULL, &group);
        assert(*length == entry->length);
        assert(!memcmp(*text, (const BYTE *)translations + entry->offset, *length));
    }
    free_text(*text);
    assert(allocations == releases);
}

int wmain(int argc, wchar_t **argv)
{
    assert(argc == 3);
    verify_game(argv[1]);
    HMODULE module = LoadLibraryExW(argv[2], NULL, LOAD_LIBRARY_AS_DATAFILE);
    assert(module);
    translations = load_table(module);
    assert(translations && translations->count == 57010);
    const Entry *last = &translations->entries[translations->count - 1];
    assert(!valid_table(translations, last->offset + last->length - 1));
    assert(!valid_table(translations, sizeof(Table)));
    verify_events();
    FreeLibrary(module);
    VirtualFree(game, 0, MEM_RELEASE);
    puts("Steam layout, hook relocation, streaming callbacks and 57010 packaged entries passed");
    return 0;
}
