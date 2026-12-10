#include "../ExtendedFocus/PartHold.c"
#undef NDEBUG
#include <assert.h>
#include <stdio.h>

static BYTE focus[0x600], actor[0x300], owner[0x60], machine[2][0x120], settings[0x80];
static BYTE message[0x28], input[0x300], action[0x40], hud[0x180], hud_msg[0x30];
static BYTE clock_data[0xb8], systems[0x260], binding[0x20], resource[0x40], flags;
static Obj vt[5];
static BYTE part[7][32];
static ScanPart list[7];
static int polls, singles, enumerations, frees, checks, sent, notified, renders, dispatched;
static int last_part, marked[2][8], queued[2][8], queries, triggered, resolves = 1, robot = 1, is_dead;
static int input_busy, change_identity, tag_target_won, binding_index = 2;
static int switch_during_send, fail_scan;
static float progress;
static const PartId *get_id(Obj p, PartId *out) { memcpy(out, p + 8, sizeof *out); return out; }
static Obj local(int n) { assert(!n); return owner; }
static Obj find(Obj object, Obj type)
{
    if (type == image + 0x21bc370) return object == actor + 0xa0 ? focus : NULL;
    assert(type == image + 0x21b3e40 || type == image + 0x21d2d10);
    return robot ? object : NULL;
}
static BYTE is_dead_target(Obj target) { assert(target); return (BYTE)is_dead; }
static BYTE can_tag(Obj scanner)
{
    ++checks;
    Obj p = ptr(scanner, 0x1e0);
    assert(ptr(scanner, 0x130) == ptr(focus, 0x330));
    return p && p[8] && p[8] != 4;
}
static BYTE tagged(Obj manager, Obj entity, const PartId *id)
{
    assert(manager == systems && entity + 0x20 == ptr(focus, 0x330));
    assert(!input_busy);
    ++queries;
    return (BYTE)marked[entity == machine[1]][id->bytes[0]];
}
static void enumerate(Obj manager, ScanParts *out, Obj entity)
{
    assert(manager == systems && entity + 0x20 == ptr(focus, 0x330));
    assert(!input_busy);
    *out = (ScanParts){fail_scan ? -1 : 7, 7, list};
    ++enumerations;
}
static void dispose(ScanParts *parts) { assert(parts->items == list); ++frees; }
static void send(Obj recipient, Obj msg, int mode)
{
    assert(!input_busy);
    if (mode == 1) {
        assert(recipient + 0x20 == ptr(focus, 0x330));
        assert(ptr(msg, 0) == image + 0x193e090 && msg[0x20] == 1);
        last_part = msg[0x10];
        assert(last_part >= 1 && last_part <= 3);
        int target = recipient == machine[1];
        assert(!marked[target][last_part] && !queued[target][last_part]);
        queued[target][last_part] = 1;
        ++sent;
    } else {
        assert(mode == 0 && recipient == actor && ptr(msg, 0) == image + 0x193dda8);
        assert(msg[0x10] == 1 && msg[0x28] == 1 && msg[0x18] == last_part);
        ++notified;
        if (switch_during_send) (ptr(focus, 0x330) - 0x20)[8]++;
    }
}
static void toggle(Obj f, Obj entity, Obj p)
{
    assert(f == focus && entity + 0x20 == ptr(focus, 0x330) && p == ptr(focus, 0x3e0));
    assert(!input_busy);
    int target = entity == machine[1];
    queued[target][p[8]] = marked[target][p[8]] ? -1 : 1;
    ++singles;
}
static Obj lookup(Obj device, Obj mapped, Obj used)
{
    assert(device == input && mapped == action && used == &flags);
    ++polls;
    *(int *)binding = resolves ? binding_index : -1;
    return binding;
}
static void stock_input(Obj f, Obj msg)
{
    assert(msg == message);
    ++input_busy;
    if (f[0x164] >= 4 && ptr(f, 0x330)) {
        assert(read_part_action(input, action, &flags, tag_target_won ? NULL : f) == binding);
        if (triggered && !tag_target_won) intercept_single(f, ptr(f, 0x330) - 0x20, ptr(f, 0x3e0));
        if (change_identity) (ptr(f, 0x330) - 0x20)[8]++;
    }
    --input_busy;
}
static void stock_query(Obj listeners, Obj lock, Obj msg, int mode)
{
    assert(listeners == actor + 0x2c0 && lock == actor + 0x298 && msg == hud_msg && mode == 0);
    ++dispatched;
}
static Obj construct_label(Obj descriptor) { assert(descriptor == image + 0x20d7d90); return resource; }
static void show_prompt(Obj wrapper, Obj text, Obj mapped, float fraction, BYTE usable)
{
    assert(wrapper == hud + 0xa0 && mapped == action && usable && dispatched);
    assert(text == resource && !strcmp((char *)ptr(text, 0x20), "Tag All Parts"));
    assert(*(WORD *)(text + 0x28) == strlen("Tag All Parts"));
    assert(fraction >= 0 && fraction <= 1);
    progress = fraction;
    ++renders;
}
static void tick(double now, int down, int prev, int second_bank)
{
    for (size_t i = 0; i < ARRAYSIZE(queued); ++i)
        for (size_t j = 0; j < ARRAYSIZE(queued[i]); ++j)
            if (queued[i][j]) {
                marked[i][j] = queued[i][j] > 0;
                queued[i][j] = 0;
            }
    *(double *)(clock_data + 0xa8) = now;
    Obj bank = input + 0x28 + binding_index * 36;
    memset(bank, 0, 36);
    bank[0] = (BYTE)second_bank;
    Obj state = bank + (second_bank ? 0x14 : 4);
    state[0] = (BYTE)down; state[8] = (BYTE)prev;
    triggered = down && !prev && ptr(focus, 0x3e0) && resolves;
    on_input(focus, message);
    prompt_query(actor + 0x2c0, actor + 0x298, hud_msg, 0);
}

/* Validate the installer and its rollback on private executable pages copied
   from the supported build. No live game process is opened. */
static void install_sites(const char *path)
{
    HANDLE file = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, NULL,
                              OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    assert(file != INVALID_HANDLE_VALUE);
    HANDLE map = CreateFileMappingW(file, NULL, PAGE_READONLY | SEC_IMAGE_NO_EXECUTE, 0, 0, NULL);
    assert(map);
    Obj original = MapViewOfFile(map, FILE_MAP_READ, 0, 0, 0);
    Obj game = VirtualAlloc(NULL, 0x949f000, MEM_RESERVE, PAGE_NOACCESS);
    assert(original && game);
    const unsigned pages[] = {0x106c000, 0x106e000, 0x1078000, 0x1474000};
    for (size_t i = 0; i < ARRAYSIZE(pages); ++i) {
        Obj page = game + pages[i];
        assert(VirtualAlloc(page, 4096, MEM_COMMIT, PAGE_READWRITE));
        memcpy(page, original + pages[i], 4096);
    }
    game[0x1474f48] ^= 1;
    install_part_hold(game);
    assert(!image);
    game[0x1474f48] ^= 1;
    for (size_t i = 0; i < ARRAYSIZE(pages); ++i) {
        DWORD old;
        assert(VirtualProtect(game + pages[i], 4096, PAGE_EXECUTE_READ, &old));
    }
    install_part_hold(game);
    assert(image == game && handle_input && single_part);
    assert(MH_Uninitialize() == MH_OK);
    for (size_t i = 0; i < ARRAYSIZE(pages); ++i)
        assert(!memcmp(original + pages[i], game + pages[i], 4096));
    assert(VirtualAlloc(game + 0x8982000, 8192, MEM_COMMIT, PAGE_READWRITE));
    UnmapViewOfFile(original); CloseHandle(map); CloseHandle(file);
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    install_sites(argv[1]);
    player = local; component = find; dead = is_dead_target; dispatch = stock_query;
    lookup_action = lookup; handle_input = stock_input; single_part = toggle;
    can_tag_part = can_tag; already_tagged = tagged; scan_parts = enumerate;
    free_parts = dispose; send_event = send; construct = construct_label; allocate = malloc;
    add_prompt = show_prompt;
    vt[4] = (Obj)get_id;
    const BYTE ids[] = {0, 1, 2, 3, 1, 4, 0};
    for (size_t i = 0; i < ARRAYSIZE(list); ++i) {
        put(part[i], 0, (Obj)vt); part[i][8] = ids[i];
        list[i].part = part[i];
    }
    marked[0][2] = marked[1][2] = 1;
    put(image, 0x8983150, systems); put(systems, 0x258, systems);
    put(image, 0x8982c40, clock_data);
    put(focus, 0x48, actor); put(owner, 0x48, actor); put(focus, 0x30, settings);
    put(settings, 0x70, action); put(focus, 0x330, machine[0] + 0x20);
    put(focus, 0x3e0, part[1]); focus[0x164] = 4; focus[0x3b1] = 3; focus[0x4b0] = 1;
    *(ScanParts *)(focus + 0x460) = (ScanParts){7, 7, list};
    *(int *)(hud + 0x90) = 4; put(hud_msg, 0x10, hud + 0xa0);

    tick(0, 0, 0, 0); assert(renders == 1 && !progress && !enumerations && checks == 1);
    tick(0.10, 1, 0, 0); tick(0.23, 1, 1, 0);
    assert(progress > .2f && progress < .3f && !singles && !enumerations);
    tick(0.25, 0, 1, 0); assert(singles == 1 && !progress && !enumerations);
    tick(0.35, 1, 0, 0); tick(0.42, 0, 1, 0); assert(singles == 2);
    binding_index = 8;
    tick(1, 1, 0, 1); tick(1.25, 1, 1, 1);
    int before = renders;
    assert(progress > .4f && progress < .5f);
    tick(1.6, 1, 1, 1);
    assert(renders == before && sent == 2 && notified == 2 && frees == 1 && singles == 2);
    int after_bulk = queries, stock_queries = dispatched;
    for (int i = 0; i < 60; ++i) tick(1.61 + i * .008, 1, 1, 1);
    tick(2.1, 0, 1, 1); tick(2.12, 0, 0, 1);
    assert(dispatched == stock_queries + 62 && renders == before && queries == after_bulk);
    assert(enumerations == 1 && singles == 2);
    put(focus, 0x330, NULL); tick(2.15, 0, 0, 0);
    put(focus, 0x330, machine[0] + 0x20); tick(2.20, 0, 0, 0); assert(renders == before);
    put(focus, 0x330, machine[1] + 0x20); tick(2.23, 0, 0, 0); assert(renders == ++before);
    put(focus, 0x330, machine[0] + 0x20); tick(2.26, 0, 0, 0); assert(renders == before);
    tick(3, 1, 0, 0); assert(renders == before);
    tick(3.10, 0, 1, 0); assert(renders == ++before && singles == 3 && queued[0][1] == -1);
    tick(3.2, 1, 0, 0); tick(3.70, 1, 1, 0); before = renders;
    tick(3.80, 0, 1, 0); assert(renders == before && enumerations == 2 && sent == 3 && singles == 3);
    tick(4, 1, 0, 0); put(focus, 0x330, machine[1] + 0x20);
    tick(4.61, 1, 1, 0); tick(4.7, 0, 1, 0);
    assert(singles == 3 && enumerations == 2);
    tick(5, 1, 0, 0); focus[0x164] = 0; tick(5.2, 1, 1, 0);
    focus[0x164] = 4; tick(6, 1, 1, 0); tick(6.1, 0, 1, 0);
    assert(singles == 3 && enumerations == 2);
    tick(7, 1, 0, 0); resolves = 0; tick(7.2, 1, 1, 0); resolves = 1;
    tick(7.8, 1, 1, 0); tick(7.9, 0, 1, 0); assert(enumerations == 2);
    tick(8, 1, 0, 0); put(focus, 0x3e0, part[2]); tick(8.1, 0, 1, 0);
    assert(singles == 3);
    put(focus, 0x3e0, NULL); tick(9, 1, 0, 0); tick(9.7, 1, 1, 0);
    assert(enumerations == 3 && sent == 5); tick(9.8, 0, 1, 0);
    before = renders;
    is_dead = 1; tick(10, 0, 0, 0); is_dead = 0;
    robot = 0; tick(10.1, 0, 0, 0); robot = 1;
    focus[0x3b1] = 1; tick(10.2, 0, 0, 0); focus[0x3b1] = 3;
    *(int *)(focus + 0x460) = 1; tick(10.3, 0, 0, 0);
    *(int *)(focus + 0x460) = 7; *(int *)(hud + 0xa8) = 4; tick(10.4, 0, 0, 0);
    *(int *)(hud + 0xa8) = 0; *(int *)(hud + 0xb8) = 3; *(int *)(hud + 0xc8) = 1;
    tick(10.5, 0, 0, 0); assert(renders == before);
    *(int *)(hud + 0xb8) = 0; *(int *)(hud + 0xc8) = 0;
    put(focus, 0x3e0, part[1]);
    tick(11, 1, 0, 0); change_identity = 1; tick(11.6, 1, 1, 0);
    change_identity = 0; tick(11.7, 0, 1, 0); assert(enumerations == 3);
    tick(12, 1, 0, 0); change_identity = 1; tick(12.1, 0, 1, 0);
    change_identity = 0; assert(singles == 3);
    tag_target_won = 1; tick(13, 1, 0, 0); tag_target_won = 0;
    tick(13.8, 1, 1, 0); tick(13.9, 0, 1, 0); assert(enumerations == 3 && singles == 3);
    tick(14, 1, 0, 0); tick(14.7, 1, 1, 0); tick(14.8, 0, 1, 0);
    assert(enumerations == 4 && sent == 5 && singles == 3);

    /* A missing part can appear before the next availability sample. A deliberate
       hold must still use fresh native state, even while the prompt is hidden. */
    before = renders;
    marked[1][3] = 0;
    tick(14.9, 1, 0, 1); tick(15.48, 0, 1, 1);
    assert(renders == before && enumerations == 5 && sent == 6 && singles == 3);

    tick(15.5, 1, 0, 1); tick(15.6, 0, 1, 1);
    assert(renders == ++before && queued[1][1] == -1 && singles == 4);
    tick(15.7, 1, 0, 1); before = renders; tick(15.8, 0, 1, 1);
    assert(renders == before && queued[1][1] == 1 && singles == 5);
    tick(16, 0, 0, 0); assert(renders == before);
    marked[1][1] = 0;
    tick(16.6, 0, 0, 0); assert(renders == ++before && enumerations == 5);
    tick(17, 1, 0, 0); before = renders;
    fail_scan = 1; tick(17.6, 1, 1, 0); fail_scan = 0;
    assert(renders == ++before && sent == 6); tick(17.7, 0, 1, 0);
    marked[1][3] = 0;
    tick(18, 1, 0, 0); switch_during_send = 1; before = renders;
    tick(18.6, 1, 1, 0); switch_during_send = 0;
    assert(renders == before && sent == 7);
    tick(18.7, 0, 1, 0); assert(renders == before + 1);
    assert(polls && dispatched > renders && sent == notified && frees == enumerations);
    free(ptr(resource, 0x20));
    assert(VirtualFree(image, 0, MEM_RELEASE));
    puts("Mapped tap and hold, native prompt dismissal and restoration, scan filtering and hook signatures passed.");
}
