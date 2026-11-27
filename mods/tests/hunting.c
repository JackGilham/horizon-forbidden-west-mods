#include "../UntimedHuntingGrounds/UntimedHuntingGrounds.c"
#undef NDEBUG
#include <assert.h>

/* Treat the supplied Steam executable as read-only data. Exercise the actual mod
   against private copies of its three pages, without executing any game code. */
int main(int argc, char **argv)
{
    assert(argc == 2);
    HANDLE file = CreateFileA(argv[1], GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    assert(file != INVALID_HANDLE_VALUE);
    HANDLE mapping = CreateFileMappingW(file, NULL, PAGE_READONLY | SEC_IMAGE_NO_EXECUTE, 0, 0, NULL);
    assert(mapping);
    const BYTE *disk = MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, 0);
    assert(disk);
    const IMAGE_DOS_HEADER *dos = (const IMAGE_DOS_HEADER *)disk;
    const IMAGE_NT_HEADERS64 *pe = (const IMAGE_NT_HEADERS64 *)(disk + dos->e_lfanew);
    BYTE *model = VirtualAlloc(NULL, pe->OptionalHeader.SizeOfImage, MEM_RESERVE, PAGE_NOACCESS);
    assert(model);
    const size_t pages[] = {0, 0xe63000, 0x1911000};
    for (size_t i = 0; i < sizeof pages / sizeof *pages; ++i) {
        assert(VirtualAlloc(model + pages[i], 4096, MEM_COMMIT, PAGE_READWRITE));
        memcpy(model + pages[i], disk + pages[i], 4096);
    }
    uintptr_t fn = *(const uintptr_t *)(disk + 0x1911618);
    assert(fn == pe->OptionalHeader.ImageBase + 0xe63d80 || fn == (uintptr_t)(disk + 0xe63d80));
    *(BYTE **)(model + 0x1911618) = model + 0xe63d80;
    assert(!memcmp(model + 0xe63e1b, "\x72\x0f", 2));
    assert(!strncmp(enable_hunting_medals(model), "Active", 6));
    assert(!memcmp(model + 0xe63000, disk + 0xe63000, 0xe1c));
    assert(!memcmp(model + 0xe63e1d, disk + 0xe63e1d, 4096 - 0xe1d));
    assert(model[0xe63e1c] == 0 && disk[0xe63e1c] == 15);
    assert(!strncmp(enable_hunting_medals(model), "Skipped", 7));
    model[0xe63e1c] = 15;
    model[0xe63dac] ^= 1;
    assert(!strncmp(enable_hunting_medals(model), "Skipped", 7) && model[0xe63e1c] == 15);
    VirtualFree(model, 0, MEM_RELEASE);
    UnmapViewOfFile(disk);
    CloseHandle(mapping);
    CloseHandle(file);
    return 0;
}
