/* Run beside a disposable ShieldwingGlide.ini. Arguments are the retail
   executable and the expected forward, dive and hover factors (e.g. 1.25).
   The fixture runs local copies of the three instruction windows. Synthetic
   movers and solvers stand in for the rest of the game. */
#include "../ShieldwingGlide/ShieldwingGlide.c"
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

static BYTE *test_image, *actor;
static FlightVelocity physical, incoming, command;
static bool coast;
static int next_mode;
static unsigned calls[2];

/* Recreate each stock call site's register and shadow-space contract. The
   fixture epilogues below restore the caller's nonvolatile registers. */
__attribute__((naked)) static void *run_reader(BYTE *state, FlightVelocity *out, BYTE *entry)
{
    __asm__("push %rbp\n push %rbx\n push %r14\n sub $32,%rsp\n"
            "mov %rcx,%rbx\n lea 0x70(%rdx),%rbp\n xor %r14d,%r14d\n"
            "mov 0x48(%rbx),%rax\n mov %rax,%rcx\n jmp *%r8");
}

__attribute__((naked)) static void run_dispatch(BYTE *state, float seconds, BYTE *entry)
{
    __asm__("push %rdi\n sub $48,%rsp\n movaps %xmm7,32(%rsp)\n"
            "movaps %xmm1,%xmm7\n mov %rcx,%rdi\n jmp *%r8");
}

static FlightVelocity *get_physical(void *mover, FlightVelocity *out)
{
    assert(mover == *(void **)(actor + 0xc0));
    *out = physical;
    return out;
}

static void solve(BYTE *state, float seconds, bool hover)
{
    assert(seconds == 0.125f && state[0xf0] == hover);
    ++calls[hover];
    BYTE *read = test_image + (hover ? 0x1032e0a : 0x103188e);
    assert(run_reader(state, &incoming, read) == (hover ? actor + 0xd8 : NULL));
    memcpy(state + 0xe0, coast ? &incoming : &command, sizeof command);
    state[0xf0] = (BYTE)next_mode;
}

static void glide_solver(BYTE *state, float seconds) { solve(state, seconds, false); }
static void hover_solver(BYTE *state, float seconds) { solve(state, seconds, true); }

static void jump_to(BYTE *at, FlightUpdate solver)
{
    memcpy(at, "\x48\xb8", 2);
    memcpy(at + 2, &solver, sizeof solver);
    memcpy(at + 10, "\xff\xe0", 2);
}

static void close_vector(FlightVelocity actual, FlightVelocity wanted)
{
    assert(fabsf(actual.x - wanted.x) < 0.0001f && fabsf(actual.y - wanted.y) < 0.0001f);
    assert(fabsf(actual.z - wanted.z) < 0.0001f && actual.w == wanted.w);
}

static void frame(BYTE *state, int mode, int after)
{
    state[0xf0] = (BYTE)mode;
    next_mode = after;
    run_dispatch(state, 0.125f, test_image + (mode ? 0x1031530 : 0x103151f));
    memcpy(&physical, state + 0xe0, sizeof physical);
}

static void exercise(BYTE *state, FlightSpeeds speeds)
{
    FlightVelocity drift = {1, -2, 10, 0};
    memcpy(state + 0x2b0, &drift, sizeof drift);
    /* Absolute Z is positive; the mount is descending relative to drift. */
    command = (FlightVelocity){13, -6, 6, 17};
    FlightVelocity glide = {1 + 12*speeds.forward, -2 - 4*speeds.forward, 10 - 4*speeds.dive, 17};
    coast = false;
    frame(state, 0, 0);
    close_vector(physical, glide);
    coast = true;
    for (int i = 0; i < 600; ++i)
        frame(state, 0, 0);
    close_vector(incoming, command);
    close_vector(physical, glide);
    coast = false;
    frame(state, 0, 1);
    close_vector(physical, (FlightVelocity){13*speeds.hover,-6*speeds.hover,6*speeds.hover,17});
    coast = true;
    frame(state, 1, 1);
    close_vector(incoming, command);
    coast = false;
    command.z = 14;
    frame(state, 0, 0);
    glide.z = 14;
    close_vector(physical, glide);

    command = (FlightVelocity){3, -2, 4, 19};
    FlightVelocity hover = {3*speeds.hover, -2*speeds.hover, 4*speeds.hover, 19};
    frame(state, 1, 1);
    close_vector(physical, hover);
    coast = true;
    for (int i = 0; i < 600; ++i)
        frame(state, 1, 1);
    close_vector(incoming, command);
    close_vector(physical, hover);
    coast = false;
    command.z = -4;
    hover.z = -4*speeds.hover;
    frame(state, 1, 1);
    close_vector(physical, hover);
    /* Accelerating out of a hover crosses the stock threshold at 5. A 3x
       forward / 1x hover split must still enter glide with a native 5. */
    memset(state + 0x2b0, 0, sizeof drift); /* the native hover solver clears drift */
    command = (FlightVelocity){0,5,0,19};
    frame(state, 1, 0);
    close_vector(physical, (FlightVelocity){0,5*speeds.forward,0,19});
    coast = true;
    frame(state, 0, 0);
    close_vector(incoming, command);
    assert(incoming.y > 4);
    coast = false;
    frame(state, 1, 4); /* Landing takes ownership */
    close_vector(physical, command);
}

int main(int argc, char **argv)
{
    assert(argc == 5);
    FlightSpeeds expected = {strtof(argv[2], NULL), strtof(argv[3], NULL), strtof(argv[4], NULL)};
    bool enabled = expected.forward != 1 || expected.dive != 1 || expected.hover != 1;
    assert(flight_factor(L"ForwardSpeedPercent") == expected.forward);
    assert(flight_factor(L"DiveSpeedPercent") == expected.dive);
    assert(flight_factor(L"HoverSpeedPercent") == expected.hover);
    HANDLE file = CreateFileA(argv[1], GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE,
                              NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    assert(file != INVALID_HANDLE_VALUE);
    HANDLE section = CreateFileMappingW(file, NULL, PAGE_READONLY | SEC_IMAGE_NO_EXECUTE, 0, 0, NULL);
    BYTE *disk = section ? MapViewOfFile(section, FILE_MAP_READ, 0, 0, 0) : NULL;
    assert(disk);
    IMAGE_NT_HEADERS64 *nt = (void *)(disk + ((IMAGE_DOS_HEADER *)disk)->e_lfanew);
    test_image = VirtualAlloc(NULL, nt->OptionalHeader.SizeOfImage, MEM_RESERVE, PAGE_NOACCESS);
    assert(test_image);
    const size_t pages[] = {0x1031000, 0x1032000, 0x1035000, 0x193a000};
    for (unsigned i = 0; i < ARRAYSIZE(pages); ++i) {
        BYTE *p = test_image + pages[i];
        assert(VirtualAlloc(p, 4096, MEM_COMMIT, PAGE_READWRITE));
        memcpy(p, disk + pages[i], 4096);
    }
    uintptr_t *type = (uintptr_t *)(test_image + 0x193ab10);
    assert(*type == nt->OptionalHeader.ImageBase + 0x102f200 || *type == (uintptr_t)disk + 0x102f200);
    *type = (uintptr_t)test_image + 0x102f200;
    const BYTE read_return[] = {0x4c,0x89,0xf0,0x48,0x83,0xc4,0x20,0x41,0x5e,0x5b,0x5d,0xc3};
    const BYTE dispatch_return[] = {0x0f,0x28,0x7c,0x24,0x20,0x48,0x83,0xc4,0x30,0x5f,0xc3};
    memcpy(test_image + 0x10318a2, read_return, sizeof read_return);
    memcpy(test_image + 0x1032e21, read_return, sizeof read_return);
    memcpy(test_image + 0x103164d, dispatch_return, sizeof dispatch_return);
    jump_to(test_image + 0x10317f0, glide_solver);
    jump_to(test_image + 0x1032d90, hover_solver);
    /* A conflicting hook must leave all three sites alone. */
    test_image[0x1032e0a] ^= 1;
    install_flight(test_image);
    assert(!flight_ready && !memcmp(test_image + 0x103151f, disk + 0x103151f, sizeof flight_cases));
    assert(!memcmp(test_image + 0x103188e, disk + 0x103188e, sizeof glide_read));
    test_image[0x1032e0a] ^= 1;
    DWORD old;
    for (unsigned i = 0; i < 3; ++i)
        assert(VirtualProtect(test_image + pages[i], 4096, PAGE_EXECUTE_READ, &old));
    assert(FlushInstructionCache(GetCurrentProcess(), NULL, 0));
    install_flight(test_image);
    install_flight(test_image);
    assert(flight_ready == enabled);
    for (unsigned i = 0; i < 2; ++i) {
        MEMORY_BASIC_INFORMATION info;
        assert(VirtualQuery(test_image + pages[i], &info, sizeof info) && info.Protect == PAGE_EXECUTE_READ);
    }
    if (!enabled) {
        assert(!memcmp(test_image + 0x103151f, disk + 0x103151f, sizeof flight_cases));
        assert(!memcmp(test_image + 0x103188e, disk + 0x103188e, sizeof glide_read));
        assert(!memcmp(test_image + 0x1032e0a, disk + 0x1032e0a, sizeof hover_read));
    }

    _Alignas(16) BYTE state[0x2c0] = {0}, res[0x20] = {0}, owner[0x110] = {0};
    GetVelocity methods[26] = {[25] = get_physical}, *vtable = methods;
    actor = owner;
    *(void **)(state + 0x48) = actor;
    *(void **)(actor + 0xc0) = &vtable;
    *(void **)(state + 0x30) = res;
    *(void **)res = type;
    const BYTE ids[][16] = {{219,175,144,82,47,35,65,33,134,147,201,111,152,75,177,214},
                            {83,241,49,240,115,89,72,150,138,225,85,210,196,35,253,236}};
    for (unsigned i = 0; i < ARRAYSIZE(ids); ++i) {
        memcpy(res + 8, ids[i], 16);
        exercise(state, expected);
    }
    res[8] ^= 1;
    exercise(state, (FlightSpeeds){1,1,1});
    res[8] ^= 1;
    *(void **)res = NULL;
    exercise(state, (FlightSpeeds){1,1,1});
    assert(calls[0] && calls[1]);
    assert(VirtualFree(test_image, 0, MEM_RELEASE));
    UnmapViewOfFile(disk);
    CloseHandle(section);
    CloseHandle(file);
    puts("Flight dispatch, both solver read sites, independent speeds, transitions and repeated ticks passed.");
    return 0;
}
