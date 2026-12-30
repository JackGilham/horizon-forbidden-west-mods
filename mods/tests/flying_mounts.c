/* Build beside a disposable FasterMounts.ini. Pass the paths to the retail
   executable and fullgame.dll, then "default", "custom" or "stock".
   Only local copies of the replaced instruction windows run, with synthetic
   actors, movement responses and curves. No game process is involved. */
#include "../FasterMounts/FasterMounts.c"
#undef NDEBUG
#include <assert.h>

static _Alignas(16) BYTE state[0xa20], resource[0x40], controller[0x80], player[0x50], rider[0x100];
static _Alignas(16) BYTE mount[0x100], mover[0x80], controls[0x38], riding[0x38], fact[0x20], manager[8];
static bool racing;
static Velocity physical, command;
static unsigned sampled;

static void put(BYTE *object, size_t offset, void *value)
{
    memcpy(object + offset, &value, sizeof value);
}

static void uuid(BYTE *object, const char *hex)
{
    for (int n = 0; n < 16; ++n) {
        unsigned value;
        assert(sscanf(hex + n*2, "%2x", &value) == 1);
        object[8+n] = (BYTE)value;
    }
}

static void near_value(float actual, float expected)
{
    assert(fabsf(actual - expected) < 0.0001f);
}

static void vector(Velocity actual, Velocity expected)
{
    near_value(actual.x, expected.x);
    near_value(actual.y, expected.y);
    near_value(actual.z, expected.z);
    assert(actual.w == expected.w);
}

static BYTE *fake_player(int slot) { assert(!slot); return player; }
static BYTE *fake_component(BYTE *components, BYTE *type)
{
    assert(components == mount + 0xa0 && type == game + 0x21b8140);
    return state;
}

static bool race_fact(BYTE *facts, BYTE *id, BYTE *key)
{
    assert(facts == manager && id == rider + 8 && key == fact);
    return racing;
}

static Velocity *get_physical(BYTE *body, Velocity *out)
{
    assert(body == mover);
    *out = physical;
    return out;
}

static void reply(BYTE *owner, BYTE *input)
{
    assert(owner == state);
    if (input[0x10] || !ref(controller, 0x50))
        return;
    input[0x10] = 1;
    memcpy(input + 0x50, &command, sizeof command);
}

static float curve(BYTE *asset, float speed)
{
    ++sampled;
    return asset[8] == 0x05 ? 10 + speed : -4 - speed;
}

/* Copy only the necessary pages. Rebase the checked vtable slots. */
static BYTE *copy_image(const char *path, const unsigned *pages, size_t count)
{
    HANDLE file = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE,
                              NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    assert(file != INVALID_HANDLE_VALUE);
    HANDLE section = CreateFileMappingW(file, NULL, PAGE_READONLY | SEC_IMAGE_NO_EXECUTE, 0, 0, NULL);
    assert(section);
    BYTE *disk = MapViewOfFile(section, FILE_MAP_READ, 0, 0, 0);
    assert(disk);
    IMAGE_NT_HEADERS64 *nt = (void *)(disk + ((IMAGE_DOS_HEADER *)disk)->e_lfanew);
    BYTE *image = VirtualAlloc(NULL, nt->OptionalHeader.SizeOfImage, MEM_RESERVE, PAGE_NOACCESS);
    assert(image);
    for (size_t i = 0; i < count; ++i) {
        BYTE *page = image + pages[i];
        assert(VirtualAlloc(page, 4096, MEM_COMMIT, PAGE_READWRITE));
        memcpy(page, disk + pages[i], 4096);
        if (pages[i] == 0x193a000 || pages[i] == 0x193b000) {
            const unsigned slots[] = {0x193a4a8, 0x193a880, 0x193ab10, 0x193b0a8};
            const unsigned methods[] = {0x102f400, 0x102f410, 0x102f200, 0x1042ee0};
            for (size_t j = 0; j < ARRAYSIZE(slots); ++j) {
                if ((slots[j] & ~4095u) != pages[i]) continue;
                uintptr_t saved = (uintptr_t)ref(disk, slots[j]);
                assert(saved == nt->OptionalHeader.ImageBase + methods[j] || saved == (uintptr_t)disk + methods[j]);
                put(image, slots[j], image + methods[j]);
            }
        }
    }
    UnmapViewOfFile(disk);
    CloseHandle(section);
    CloseHandle(file);
    return image;
}

static void protect(BYTE *image, const unsigned *pages, size_t count, bool verify)
{
    for (size_t i = 0; i < count; ++i) {
        BYTE *page = image + pages[i];
        if (verify) {
            MEMORY_BASIC_INFORMATION info;
            assert(VirtualQuery(page, &info, sizeof info) && info.Protect == PAGE_EXECUTE_READ);
        } else {
            DWORD old;
            assert(VirtualProtect(page, 4096, PAGE_EXECUTE_READ, &old));
            assert(FlushInstructionCache(GetCurrentProcess(), page, 4096));
        }
    }
}

__attribute__((naked)) static float run_ground(BYTE *body, BYTE *input, Velocity *delta, BYTE *entry)
{
    __asm__("push %rbp\n push %rsi\n push %rbx\n sub $32,%rsp\n"
            "mov %rcx,%rbx\n mov %rdx,%rsi\n lea -0x70(%r8),%rbp\n jmp *%r9");
}

__attribute__((naked)) static void *run_reader(BYTE *owner, Velocity *out, BYTE *entry)
{
    __asm__("push %rbp\n push %rbx\n push %r14\n push %rdi\n push %rsi\n sub $0x140,%rsp\n"
            "mov %rcx,%rbx\n mov %rdx,%rsi\n lea 0x70(%rdx),%rbp\n xor %r14d,%r14d\n"
            "mov 0x48(%rbx),%rax\n mov %rax,%rcx\n mov %rax,%rdi\n jmp *%r8");
}

static BYTE script_loader[0x88], source_name[8];
static bool name_set, load_ok;

static void assign_name(BYTE *dest, BYTE *source)
{
    assert(dest == script_loader + 0x28 && source == source_name);
    name_set = true;
}

static bool fake_load(BYTE *object)
{
    assert(name_set && object == script_loader);
    name_set = false;
    return load_ok;
}

static void stub(BYTE *address, uintptr_t target)
{
    memcpy(address, "\x48\xb8", 2);
    memcpy(address + 2, &target, sizeof target);
    memcpy(address + 10, "\xff\xe0", 2);
}

__attribute__((naked)) static void run_loader(BYTE *dest, BYTE *source, BYTE *entry)
{
    __asm__("sub $40,%rsp\n jmp *%r8");
}

static void loader_test(BYTE *image, BYTE *library)
{
    /* Simulate fullgame loading after the game's pre-WinMain callback. */
    DWORD old;
    BYTE *page = image + 0x6c7000;
    assert(VirtualProtect(page, 4096, PAGE_READWRITE, &old));
    stub(image + 0x6c7450, (uintptr_t)fake_load);
    memcpy(image + 0x6c7800, "\x48\x83\xc4\x28\xc3", 5);
    assert(VirtualProtect(page, 4096, PAGE_EXECUTE_READ, &old));
    assert(FlushInstructionCache(GetCurrentProcess(), page, 4096));
    put(script_loader, 0x40, library);
    run_loader(script_loader + 0x28, source_name, image + 0x6c77f3);
    assert(!name_set && !skiff_ready);
    load_ok = true;
    run_loader(script_loader + 0x28, source_name, image + 0x6c77f3);
    assert(!name_set && skiff_ready && scripts == library);
}

__attribute__((naked)) static uint64_t run_skiff(BYTE *params, float speed, BYTE *entry)
{
    __asm__("push %rdi\n sub $64,%rsp\n movaps %xmm10,32(%rsp)\n movaps %xmm11,48(%rsp)\n"
            "mov %rcx,%rdi\n movaps %xmm1,%xmm0\n jmp *%r8");
}

static void add_returns(BYTE *image, BYTE *library)
{
    stub(image + 0x107920, (uintptr_t)assign_name);
    const BYTE end_ground[] = {0x0f,0x28,0xc4, 0x48,0x83,0xc4,0x20, 0x5b,0x5e,0x5d,0xc3};
    memcpy(image + 0xfdbee0, end_ground, sizeof end_ground);
    const BYTE end_read[] = {0x4c,0x89,0xf0, 0x48,0x81,0xc4,0x40,0x01,0,0, 0x5e,0x5f,0x41,0x5e,0x5b,0x5d,0xc3};
    memcpy(image + 0x10318a2, end_read, sizeof end_read);
    memcpy(image + 0x1032e21, end_read, sizeof end_read);
    for (int hover = 0; hover < 2; ++hover) {
        BYTE *at = image + (hover ? 0x1044b58 : 0x1043d43);
        BYTE copy[] = {0x0f,0x10,0x84,0x24,0,0,0,0, 0x0f,0x11,0x06};
        unsigned offset = hover ? 0x110 : 0xe0;
        memcpy(copy + 4, &offset, sizeof offset);
        memcpy(at, copy, sizeof copy);
        memcpy(at + sizeof copy, end_read, sizeof end_read);
    }
    /* Return the forward and reverse values from XMM10 and XMM11. */
    const BYTE end_skiff[] = {0x45,0x0f,0x14,0xd3, 0x66,0x4c,0x0f,0x7e,0xd0,
                              0x44,0x0f,0x28,0x54,0x24,0x20, 0x44,0x0f,0x28,0x5c,0x24,0x30,
                              0x48,0x83,0xc4,0x40,0x5f,0xc3};
    memcpy(library + 0x6473eb1, end_skiff, sizeof end_skiff);
}

static void ground_frame(BYTE *input, float factor)
{
    Velocity delta = {3,-4,2,7};
    float squared = run_ground(mover, input, &delta, game + 0xfdbec5);
    vector(delta, (Velocity){3*factor,-4*factor,2,7});
    near_value(squared, 25*factor*factor+4);
}

static void ground_tests(void)
{
    static const char *const ids[] = {
        "bc1ac35a04a3393ab1686c6451927ea9", "70ce2aae125231e287986b96dd300139",
        "f632270ffae33bb7ab5d824ef94306b8", "5226f542778d4c4a8d1ce7c363b2515f",
        "98d71862834c46b1a1a50f7b7ccff49f", "a9d7b9fe28203fd2afaf6e466efd3a3e"
    };
    BYTE input[0xc0] = {[0x98]=1,[0x10]=1,[0x11]=1,[0x6f]=1};
    *(float *)(input + 0x28) = 4;
    put(state, 0, game + 0x193a880);
    put(resource, 0, game + 0x193a4a8);
    put(state, 0x9c8, mover);
    unsigned *gait = (unsigned *)(state + 0x7cc);
    for (unsigned i = 0; i < MOUNT_COUNT; ++i) {
        uuid(resource, ids[i]);
        for (*gait = 0; *gait < gait_count[i]; ++*gait) {
            float factor = 1 + (5*i + *gait + 1) / 16.0f;
            speeds.ground[i][*gait] = factor;
            ground_frame(input, factor);
        }
        ground_frame(input, 1);
    }
    *gait = 4;
    uuid(resource, ids[5]);
    speeds.races = false;
    ground_frame(input, 1);
    racing = true;
    ground_frame(input, 1);
    speeds.races = true;
    ground_frame(input, speeds.ground[0][4]);
    put(controller, 0x50, mount);
    ground_frame(input, 1);
    put(controller, 0x50, rider);
    speeds.races = false;
    uuid(resource, ids[0]);
    ground_frame(input, 1);
    racing = false;
    ground_frame(input, speeds.ground[0][4]);
    put(riding, 0x20, NULL);
    ground_frame(input, 1);
    put(riding, 0x20, fact);
    state[0x150] = 2;
    ground_frame(input, 1);
    state[0x150] = 0;
    input[0x98] = 0;
    ground_frame(input, 1);
    input[0x98] = 1;
    resource[8] ^= 1;
    ground_frame(input, 1);
}

static void fly(bool water, bool hover, FlightSpeeds expected)
{
    BYTE input[0xc0] = {0};
    MovementInput send = (MovementInput)(game + (water ? 0x104d850 : 0x104e630));
    BYTE *reader = game + (water ? (hover ? 0x1044b40 : 0x1043d2b) : (hover ? 0x1032e0a : 0x103188e));
    Velocity drift = {1,-2,10,0};
    memcpy(state + (water ? 0xa0 : 0x2b0), &drift, sizeof drift);
    state[water ? 0x78 : 0xf0] = water ? !hover : hover;
    for (int direction = -1; direction <= 1; direction += 2) {
        command = (Velocity){13,-6,10+direction*4,17};
        Velocity wanted = hover ? (Velocity){13*expected.hover,-6*expected.hover,command.z*expected.hover,17} :
            (Velocity){1+12*expected.forward,-2-4*expected.forward,
                       10+direction*4*(direction < 0 ? expected.dive : expected.climb),17};
        for (int i = 0; i < 600; ++i) {
            input[0x10] = 0;
            send(state, input);
            send(state, input);
            memcpy(&physical, input + 0x50, sizeof physical);
            vector(physical, wanted);
            assert(run_reader(state, &command, reader) == (hover && !water ? mount + 0xd8 : NULL));
            vector(command, (Velocity){13,-6,10+direction*4,17});
        }
    }
    state[water ? 0x78 : 0xf0] = 2;
    input[0x10] = 0;
    send(state, input);
    vector(*(Velocity *)(input + 0x50), command);
}

static void flight_tests(void)
{
    speeds.sunwing = (FlightSpeeds){1.25f,1.5f,1.75f,2};
    speeds.waterwing = (FlightSpeeds){2,1.75f,1.5f,1.25f};
    speeds.swim = (FlightSpeeds){3,1.5f,1,2.5f};
    FlightSpeeds stock = {1,1,1,1};
    stock_air_input = stock_swim_input = reply;
    put(resource, 0, game + 0x193ab10);
    uuid(resource, "dbaf90522f2341218693c96f984bb1d6");
    fly(false, false, speeds.sunwing);
    fly(false, true, speeds.sunwing);
    /* The next solver must get the native handoff speed after a mode change. */
    state[0xf0] = 0;
    memset(state + 0x2b0, 0, sizeof(Velocity));
    command = (Velocity){0,5,0,19};
    BYTE input[0xc0] = {0};
    ((MovementInput)(game + 0x104e630))(state, input);
    memcpy(&physical, input + 0x50, sizeof physical);
    vector(physical, (Velocity){0,6.25f,0,19});
    Velocity incoming;
    run_reader(state, &incoming, game + 0x103188e);
    vector(incoming, command);
    racing = true;
    fly(false, false, stock);
    racing = false;
    uuid(resource, "53f131f0735948968ae155d2c423fdec");
    fly(false, false, speeds.waterwing);
    fly(false, true, speeds.waterwing);
    put(resource, 0, game + 0x193b0a8);
    uuid(resource, "c067820c57254f01b639d2be809e0162");
    fly(true, false, speeds.swim);
    fly(true, true, speeds.swim);
    resource[8] ^= 1;
    fly(true, false, stock);
}

static void skiff_tests(BYTE *library)
{
    BYTE params[0x150] = {0}, forward[32] = {0}, reverse[32] = {0};
    uuid(forward, "05ddc53285414a328ebe62dee51cbdaa");
    uuid(reverse, "183eea86f90c484aae7c432bde1fca32");
    put(params, 0x140, forward);
    put(params, 0x148, reverse);
    speeds.skiff_forward = 1.5f;
    speeds.skiff_reverse = 2;
    for (int speed = 0; speed < 30; ++speed) {
        uint64_t pair = run_skiff(params, (float)speed, library + 0x6473e87);
        float result[2];
        memcpy(result, &pair, sizeof result);
        near_value(result[0], 15 + speed);
        near_value(result[1], -8 - speed);
    }
    forward[9] ^= 1;
    uint64_t pair = run_skiff(params, 5, library + 0x6473e87);
    float result[2];
    memcpy(result, &pair, sizeof result);
    near_value(result[0], 15);
    near_value(result[1], -9);
    assert(sampled == 62);
}

int main(int argc, char **argv)
{
    assert(argc == 4);
    static const unsigned pages[] = {
        0x107000,0x345000,0x6c7000,0x8fa000,0x916000,0xfdb000,0xfdc000,0x101f000,0x1024000,
        0x1031000,0x1032000,0x1035000,0x103b000,0x1043000,0x1044000,0x1046000,
        0x104d000,0x104e000,0x193a000,0x193b000,0x897a000
    };
    static const unsigned boat_pages[] = {0,0x6473000,0x6474000,0x100c6000,0x10527000};
    BYTE *image = copy_image(argv[1], pages, ARRAYSIZE(pages));
    BYTE *library = copy_image(argv[2], boat_pages, ARRAYSIZE(boat_pages));
    add_returns(image, library);
    put(image, 0x897a600, manager);
    put(library, 0x10527870, (void *)curve);
    /* Old Shieldwing 1.2 or another patch must not leave half a solver. */
    speeds.sunwing.forward = 1.5f;
    image[0x1032e0a] ^= 1;
    install_flight(image, false);
    assert(!air_ready && image[0x103188f] == 0x8b && image[0x104e630] == 0xe9);
    image[0x1032e0a] ^= 1;
    library[0x6473e92] ^= 1;
    assert(!patch_skiff(library) && library[0x6473e88] == 0x8b);
    library[0x6473e92] ^= 1;
    protect(image, pages, ARRAYSIZE(pages), false);
    protect(library, boat_pages, ARRAYSIZE(boat_pages), false);
    install_mounts(image);
    bool stock = !strcmp(argv[3], "stock");
    assert(ground_ready == !stock && air_ready == !stock && swim_ready == !stock);
    assert(image[0x6c77f3] == (stock ? 0xe8 : 0x48));
    if (!stock)
        loader_test(image, library);
    protect(image, pages, ARRAYSIZE(pages), true);
    protect(library, boat_pages, ARRAYSIZE(boat_pages), true);
    if (!strcmp(argv[3], "custom")) {
        assert(speeds.races && speeds.ground[CHARGER][4] == 3 && speeds.ground[BRISTLEBACK][1] == 1);
        assert(speeds.ground[CLAWSTRIDER][2] == 1.125f && speeds.sunwing.forward == 1.75f);
        assert(speeds.waterwing.forward == 1.3f && speeds.swim.dive == 1.5f && speeds.skiff_reverse == 2);
        assert(speeds.sunwing.dive == 1.3f && speeds.waterwing.climb == 1.3f && speeds.swim.hover == 1.3f);
    } else {
        float factor = stock ? 1 : 1.3f;
        assert(!speeds.races && speeds.skiff_forward == factor && speeds.skiff_reverse == factor);
        for (unsigned i = 0; i < MOUNT_COUNT; ++i)
            for (unsigned j = 0; j < gait_count[i]; ++j)
                assert(speeds.ground[i][j] == factor);
        FlightSpeeds modes[] = {speeds.sunwing,speeds.waterwing,speeds.swim};
        for (unsigned i = 0; i < ARRAYSIZE(modes); ++i)
            assert(modes[i].forward == factor && modes[i].climb == factor &&
                   modes[i].dive == factor && modes[i].hover == factor);
    }
    if (!stock) {
        local_player = fake_player;
        component = fake_component;
        fact_is_set = race_fact;
        put(controller, 0x30, controls);
        put(controls, 0x20, riding);
        put(riding, 0x20, fact);
        put(controller, 0x50, rider);
        put(player, 0x48, rider);
        put(state, 0x50, controller);
        put(state, 0x30, resource);
        put(state, 0x48, mount);
        put(mount, 0xc0, mover);
        put(mover, 0x48, mount);
        GetVelocity methods[26] = {[25] = get_physical};
        put(mover, 0, methods);
        ground_tests();
        flight_tests();
        skiff_tests(library);
    }
    assert(VirtualFree(library, 0, MEM_RELEASE) && VirtualFree(image, 0, MEM_RELEASE));
    printf("Faster Mounts %s checks passed.\n", argv[3]);
    return 0;
}
