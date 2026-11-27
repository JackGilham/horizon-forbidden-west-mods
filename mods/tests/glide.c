#include "../ShieldwingGlide/ShieldwingGlide.c"
#undef NDEBUG
#include <assert.h>
#include <stdlib.h>

/* Run in a temporary folder with a test INI beside the fixture executable.
   argv[1] is the read-only game executable, argv[2] the expected gravity.
   No code from the game is executed. */
static BYTE expected[0x220], state;
static unsigned creations;

static void *fixture_create(BYTE *resource)
{
    assert(memcmp(resource, expected, sizeof expected) == 0);
    ++creations;
    return &state;
}

int main(int argc, char **argv)
{
    assert(argc == 3);
    float value = strtof(argv[2], NULL);
    assert(configured_gravity() == value);
    HANDLE file = CreateFileA(argv[1], GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE,
                              NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    assert(file != INVALID_HANDLE_VALUE);
    HANDLE section = CreateFileMappingW(file, NULL, PAGE_READONLY | SEC_IMAGE_NO_EXECUTE, 0, 0, NULL);
    assert(section);
    BYTE *disk = MapViewOfFile(section, FILE_MAP_READ, 0, 0, 0);
    assert(disk);
    IMAGE_NT_HEADERS64 *nt = (void *)(disk + ((IMAGE_DOS_HEADER *)disk)->e_lfanew);
    BYTE *image = VirtualAlloc(NULL, nt->OptionalHeader.SizeOfImage, MEM_RESERVE, PAGE_NOACCESS);
    assert(image);
    const size_t pages[] = {0x195b000, 0x11ec000, 0x11c8000};
    for (size_t i = 0; i < ARRAYSIZE(pages); ++i) {
        assert(VirtualAlloc(image + pages[i], 4096, MEM_COMMIT, PAGE_READWRITE));
        memcpy(image + pages[i], disk + pages[i], 4096);
    }
    void **methods = (void **)(image + 0x195bb18);
    const size_t slots[] = {0, 5}, rvas[] = {0x11bd3a0, 0x11cb9a0};
    for (size_t i = 0; i < ARRAYSIZE(slots); ++i) {
        uintptr_t saved = (uintptr_t)methods[slots[i]];
        assert(saved == nt->OptionalHeader.ImageBase + rvas[i] || saved == (uintptr_t)disk + rvas[i]);
        methods[slots[i]] = image + rvas[i];
    }
    methods[5] = (void *)fixture_create;
    install_glide(image);
    assert(methods[5] == (void *)fixture_create && !stock_create);
    methods[5] = image + rvas[1];
    image[0x11c8e2a] ^= 1;
    install_glide(image);
    assert(methods[5] == image + rvas[1] && !stock_create);
    image[0x11c8e2a] ^= 1;
    DWORD previous;
    assert(VirtualProtect(methods, sizeof(void *) * 6, PAGE_READONLY, &previous));
    install_glide(image);
    install_glide(image);
    assert(methods[5] == (void *)create_glide_state && (void *)stock_create == image + rvas[1]);
    MEMORY_BASIC_INFORMATION info;
    assert(VirtualQuery(methods, &info, sizeof info) && info.Protect == PAGE_READONLY);

    BYTE resource[sizeof expected] __attribute__((aligned(8)));
    memset(resource, 0x5a, sizeof resource);
    memcpy(resource, &methods, sizeof methods);
    /* Stock resource UUID bytes in serialized order, independent of the production constant. */
    const BYTE id[] = {6,18,192,220,198,57,68,197,136,235,54,39,168,237,147,59};
    memcpy(resource+8, id, sizeof id);
    /* Start with the values from the unmodified game, including the adjacent
       HeadingSpeed and MaxAcceleration fields. Compare the entire result. */
    *(float *)(resource+0xd8) = 2;
    *(float *)(resource+0xe4) = 80;
    *(float *)(resource+0xe8) = -4;
    *(float *)(resource+0xf8) = 6;
    *(float *)(resource+0xfc) = 6;
    *(float *)(resource+0x100) = 6;
    *(float *)(resource+0x104) = 12;
    stock_create = fixture_create;
    CreateState create = (CreateState)methods[5];
    resource[8] ^= 1;
    memcpy(expected, resource, sizeof resource);
    assert(create(resource) == &state);
    resource[8] ^= 1;
    memset(resource, 0, sizeof methods);
    memcpy(expected, resource, sizeof resource);
    assert(create(resource) == &state);
    memcpy(resource, &methods, sizeof methods);
    memcpy(expected, resource, sizeof resource);
    memcpy(expected+0xd8, &(float){0}, sizeof(float));
    memcpy(expected+0xe8, &value, sizeof value);
    memcpy(expected+0xf8, &(float){1}, sizeof(float));
    memcpy(expected+0xfc, &(float){12}, sizeof(float));
    memcpy(expected+0x104, &(float){6}, sizeof(float));
    assert(create(resource) == &state);
    assert(create(resource) == &state && creations == 4);

    VirtualFree(image, 0, MEM_RELEASE);
    UnmapViewOfFile(disk);
    CloseHandle(section);
    CloseHandle(file);
    return 0;
}
