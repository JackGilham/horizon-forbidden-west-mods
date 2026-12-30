/* Build in a disposable directory. Pass the stock Steam EXE as read-only
   input. No game code is executed and no installed INI is opened for writing. */
#define WIN32_LEAN_AND_MEAN
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#include <windows.h>
#undef NDEBUG
#include <assert.h>

static int fail_flush;
static BOOL test_flush(HANDLE process, const void *address, SIZE_T size)
{
    if (fail_flush && !--fail_flush)
        return FALSE;
    return FlushInstructionCache(process, address, size);
}
#define FlushInstructionCache test_flush
#include "../../native/UntimedArena.c"
#undef FlushInstructionCache

static const DWORD pages[] = {
    0, 0x4f000, 0x50000, 0xe60000, 0xe61000, 0xe62000, 0xe63000, 0x190f000, 0x1911000
};
static const DWORD pointers[] = {
    0x190f6e8, 0x190fcf0, 0x190fd30, 0x190fd38, 0x190fd40,
    0x19115f8, 0x1911618, 0x1911658, 0x1911660, 0x1911668,
    0x1911858, 0x1911878, 0x19118b8, 0x19118c0, 0x19118c8
};
static BYTE *baseline, *model;

static DWORD protection(DWORD rva)
{
    return rva && rva < 0x190f000 ? PAGE_EXECUTE_READ : PAGE_READONLY;
}

static void reset_model(void)
{
    for (size_t i = 0; i < ARRAYSIZE(pages); ++i) {
        DWORD offset = pages[i], previous;
        assert(VirtualProtect(model + offset, 4096, PAGE_READWRITE, &previous));
        memcpy(model + offset, baseline + offset, 4096);
        assert(VirtualProtect(model + offset, 4096, protection(offset), &previous));
    }
}

static void verify(unsigned mask)
{
    for (size_t i = 0; i < ARRAYSIZE(pages); ++i) {
        DWORD offset = pages[i];
        MEMORY_BASIC_INFORMATION info;
        assert(VirtualQuery(model + offset, &info, sizeof info) == sizeof info);
        assert(info.Protect == protection(offset));
        BYTE expected[4096];
        memcpy(expected, baseline + offset, sizeof expected);
        if (offset == 0xe60000 && (mask & 1))
            memcpy(expected + 0x1cc, "\x90\x90", 2);
        if (offset == 0xe63000 && (mask & 4)) {
            expected[0xcdb] = 0xeb;
            expected[0xe1c] = 0;
        }
        if (offset == 0xe62000 && (mask & 16))
            memcpy(expected + 0x3f8, "\xbc\x23\xe6\x00", 4);
        const BYTE *hidden = model + 0x503c0;
        if (offset == 0x190f000 && (mask & 2))
            memcpy(expected + 0xd38, &hidden, sizeof hidden);
        if (offset == 0x1911000 && (mask & 8))
            memcpy(expected + 0x660, &hidden, sizeof hidden);
        if (offset == 0x1911000 && (mask & 32))
            memcpy(expected + 0x8c0, &hidden, sizeof hidden);
        assert(!memcmp(model + offset, expected, sizeof expected));
    }
}

static void configure(const wchar_t *ini, unsigned mask)
{
    const wchar_t *sections[] = {L"Arena", L"HuntingGrounds", L"MeleePits"};
    for (size_t i = 0; i < ARRAYSIZE(sections); ++i) {
        assert(WritePrivateProfileStringW(sections[i], L"Untimed", mask & 1 ? L"On" : L"Off", ini));
        assert(WritePrivateProfileStringW(sections[i], L"HideClock", mask & 2 ? L"On" : L"Off", ini));
        mask >>= 2;
    }
}

int wmain(int argc, wchar_t **argv)
{
    assert(argc == 2 && identify_game_file(argv[1]) == STOCK);
    HANDLE file = CreateFileW(argv[1], GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    assert(file != INVALID_HANDLE_VALUE);
    HANDLE mapping = CreateFileMappingW(file, NULL, PAGE_READONLY | SEC_IMAGE_NO_EXECUTE, 0, 0, NULL);
    assert(mapping);
    const BYTE *disk = MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, 0);
    assert(disk);
    const IMAGE_DOS_HEADER *dos = (const IMAGE_DOS_HEADER *)disk;
    const IMAGE_NT_HEADERS64 *pe = (const IMAGE_NT_HEADERS64 *)(disk + dos->e_lfanew);
    DWORD size = pe->OptionalHeader.SizeOfImage;
    baseline = VirtualAlloc(NULL, size, MEM_RESERVE, PAGE_NOACCESS);
    model = VirtualAlloc(NULL, size, MEM_RESERVE, PAGE_NOACCESS);
    assert(baseline && model);
    for (size_t i = 0; i < ARRAYSIZE(pages); ++i) {
        assert(VirtualAlloc(baseline + pages[i], 4096, MEM_COMMIT, PAGE_READWRITE));
        assert(VirtualAlloc(model + pages[i], 4096, MEM_COMMIT, PAGE_READWRITE));
        memcpy(baseline + pages[i], disk + pages[i], 4096);
    }
    for (size_t i = 0; i < ARRAYSIZE(pointers); ++i) {
        uintptr_t ptr = *(const uintptr_t *)(disk + pointers[i]);
        uintptr_t rva = ptr - pe->OptionalHeader.ImageBase;
        if (rva >= size)
            rva = ptr - (uintptr_t)disk;
        assert(rva < size);
        *(BYTE **)(baseline + pointers[i]) = model + rva;
    }
    assert(UnmapViewOfFile(disk) && CloseHandle(mapping) && CloseHandle(file));

    wchar_t ini[32768];
    DWORD length = GetModuleFileNameW(NULL, ini, ARRAYSIZE(ini));
    assert(length && length + 20 < ARRAYSIZE(ini));
    wcscpy(wcsrchr(ini, L'\\') + 1, L"UntimedArena.ini");
    HANDLE settings = CreateFileW(ini, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_TEMPORARY, NULL);
    assert(settings != INVALID_HANDLE_VALUE && CloseHandle(settings));
    reset_model();
    assert(!strncmp(start_in_game(argv[1], model), "Finished", 8));
    verify(63); /* Missing keys use the shipped defaults. */
    for (unsigned mask = 0; mask < 64; ++mask) {
        reset_model();
        configure(ini, mask);
        assert(!strncmp(apply_challenge_rules(model), "Finished", 8));
        verify(mask);
    }
    assert(WritePrivateProfileStringW(L"Arena", L"HideClock", L"oFf", ini));
    assert(WritePrivateProfileStringW(L"HuntingGrounds", L"Untimed", L"0", ini));
    assert(WritePrivateProfileStringW(L"MeleePits", L"Untimed", L"false", ini));
    reset_model();
    apply_challenge_rules(model);
    verify(1 | 8 | 32);
    assert(DeleteFileW(ini));

    /* An overlap cancels just that category, including its clock. */
    const DWORD conflicts[] = {0xe60196, 0xe63e1c, 0xe623f8, 0x190fd38, 0x1911660, 0x19118c0};
    for (size_t i = 0; i < ARRAYSIZE(conflicts); ++i) {
        baseline[conflicts[i]] ^= 1;
        reset_model();
        apply_challenge_rules(model);
        verify(63 ^ (3u << (2 * (i % 3))));
        baseline[conflicts[i]] ^= 1;
    }
    const Options both = {TRUE, TRUE};
    for (int failure = 1; failure <= 2; ++failure) {
        reset_model();
        fail_flush = failure;
        assert(apply_category(model, HUNTING, both) == FAILED);
        verify(0);
    }
    /* Simulate the separate Stripes DLL loading first. Its change survives
       both rollback and opting out of the combined mod's timing change. */
    baseline[0xe63e1c] = 0;
    reset_model();
    fail_flush = 1;
    assert(apply_category(model, HUNTING, both) == FAILED);
    verify(0);
    assert(apply_category(model, HUNTING, (Options){FALSE, FALSE}) == DISABLED);
    verify(0);
    assert(apply_category(model, HUNTING, both) == ACTIVE);
    verify(12);
    baseline[0xe63e1c] = 15;

    baseline[0] = 0;
    reset_model();
    assert(!strncmp(apply_challenge_rules(model), "Unrecognized", 12));
    verify(0);
    assert(VirtualFree(model, 0, MEM_RELEASE) && VirtualFree(baseline, 0, MEM_RELEASE));
    puts("Untimed Challenges: 64 INI combinations, defaults, overlaps, rollback and protection checks passed.");
    return 0;
}
