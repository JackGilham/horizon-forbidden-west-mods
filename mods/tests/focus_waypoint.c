#include "../ExtendedFocus/CompassWaypoint.c"
#undef NDEBUG
#include <assert.h>
#include <float.h>
#include <stdio.h>

static Object free_site __attribute__((used));
static BYTE manager[0x60], owner[0x240], sibling[0x240], poi[0x170], other[0x170];
static BYTE anchor[0xa0], other_anchor[0xa0], tag[0x20], location_tag[0x20], flag[0x20], group_id[1];
static Object owners[] = {owner, sibling};
static int added, removed, strings;
static CRITICAL_SECTION lock;
static void put(Object o, size_t n, Object v) { memcpy(o + n, &v, sizeof v); }

/* Enter the copied stock call site with its real stack layout and nonzero
   existing flag bits. Return both flag words after its displaced instructions. */
static __attribute__((naked)) unsigned run_free_site(void)
{
    __asm__("sub $0xa8, %rsp\n"
            "movw $0x1200, 0x5a(%rsp)\n movw $0x3400, 0x7a(%rsp)\n"
            "call *free_site(%rip)\n"
            "movzwl 0x5a(%rsp), %eax\n movzwl 0x7a(%rsp), %edx\n"
            "shl $16, %edx\n or %edx, %eax\n add $0xa8, %rsp\n ret\n");
}

static void load_sites(const char *path)
{
    HANDLE file = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE,
                              NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    assert(file != INVALID_HANDLE_VALUE);
    HANDLE mapping = CreateFileMappingW(file, NULL, PAGE_READONLY | SEC_IMAGE_NO_EXECUTE, 0, 0, NULL);
    assert(mapping);
    Object stock = MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, 0);
    Object copy = VirtualAlloc(NULL, 0x8990000, MEM_RESERVE, PAGE_NOACCESS);
    assert(stock && copy);
    unsigned pages[] = {0xe68000,0x1338000,0x1339000,0x133a000,0x138b000,0x13f0000,0x172f000,0x19c3000};
    for (size_t i = 0; i < ARRAYSIZE(pages); ++i) {
        Object page = copy + pages[i];
        assert(VirtualAlloc(page, 4096, MEM_COMMIT, PAGE_EXECUTE_READWRITE));
        memcpy(page, stock + pages[i], 4096);
    }
    free_site = copy + 0x133a35d;
    /* The private frame returns immediately before the registration call's
       remaining argument setup. The real settings constructor uses memset. */
    free_site[10] = 0xc3;
    Object fill = copy + 0x172f1c0;
    memcpy(fill, "\x48\xb8", 2);
    void *fill_function = (void *)memset;
    memcpy(fill + 2, &fill_function, 8);
    memcpy(fill + 10, "\xff\xe0", 2);
    assert(FlushInstructionCache(GetCurrentProcess(), NULL, 0));
    free_site[0] ^= 1;
    install_compass_waypoint(copy);
    assert(!image);
    free_site[0] ^= 1;
    assert(run_free_site() == 0x34001200);
    install_compass_waypoint(copy);
    assert(image == copy && run_free_site() == 0x34051205);
    install_compass_waypoint(copy);
    UnmapViewOfFile(stock);
    CloseHandle(mapping);
    CloseHandle(file);
}

static Object record_marker(Object slot, Object position, Object marker_type, Object settings, void *extra)
{
    assert(slot == owner + embedded_marker && position == anchor && marker_type == tag && !extra);
    assert(settings[0x32] == 5 && settings[0x52] == 5);
    assert(settings[0x10] == 0 && settings[0x64] == 0 && settings[0x74] == 0);
    assert(*(float *)(settings + 0x20) == 0 && *(float *)(settings + 0x24) == FLT_MAX);
    assert(*(float *)(settings + 0x40) == 0 && *(float *)(settings + 0x44) == FLT_MAX);
    assert(ptr(settings, 0xd8) == flag && ptr(settings, 0x110) == flag);
    for (int i = 0; i < 4; ++i) assert(((float *)(settings + 0x130))[i] == 1.0f);
    put(slot, 8, marker_type);
    ++added;
    return slot;
}

static void drop(Object string) { assert(ptr(string, 0)); ++strings; }
static void noop_attach(Object wrapper, Object source) { (void)wrapper; (void)source; }
static void clear_source(Object wrapper, Object source)
{
    if (ptr(wrapper, selected_source) == source) put(wrapper, selected_source, NULL);
}
static void remove_flag(Object slot, unsigned mode)
{
    assert(slot == owner + embedded_marker && !mode && !owner[owns_marker]);
    ++removed;
    on_source_removed(owner, slot); /* Native unregister notifies this listener too. */
}
static void select_poi(Object m, Object target, Object map)
{
    assert(m == manager && target == poi && !map);
    on_attach(sibling, other);
    on_attach(owner, poi);
    on_attach(owner, poi);
}

static void native_choices(Object group)
{
    Object *rows = *(Object **)(group + 0x50);
    put(group, 0x60, rows[0]);
    put(group, 0x68, rows[1]);
    put(group, 0x70, rows[0]);
    group[0x78] = 0x1f;
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    load_sites(argv[1]);
    InitializeCriticalSection(&lock);
    marker_lock = &lock;
    register_marker = record_marker;
    destroy_marker = remove_flag;
    select_marker = select_poi;
    attach_waypoint = noop_attach;
    source_removed = clear_source;
    drop_string = drop;
    choose_group_icons = native_choices;
    memcpy(tag + 8, waypoint_tag, 16);
    anchor[4] = 1;
    other_anchor[4] = 2;
    put(poi, 0, anchor); put(other, 0, other_anchor);
    put(poi, 8, location_tag); put(other, 8, location_tag);
    put(owner, 0x10, manager); put(sibling, 0x10, manager);
    put(owner, selected_source, poi); put(sibling, selected_source, other);
    put(manager, 0, tag); put(manager, 8, flag); put(manager, 0x10, flag);
    put(manager, 0x40, (Object)owners);
    *(int *)(manager + 0x38) = *(int *)(manager + 0x3c) = 2;
    put(manager, 0x48, group_id); put(poi, 0x160, group_id); put(other, 0x160, group_id);
    on_select(manager, poi, NULL);
    assert(added == 1 && !clicked_marker && owner[owns_marker] && !sibling[owns_marker]);

    BYTE group[0x80] = {0}, view[0x30] = {0}, poi_row[0x30] = {0}, flag_row[0x30] = {0};
    Object rows[] = {poi_row, flag_row};
    put(group, 0, view); put(group, 0x50, (Object)rows);
    put(poi_row, 0, poi); put(flag_row, 0, owner + embedded_marker);
    *(int *)(group + 0x48) = 2;
    view[8] = 1;
    on_choose_icons(group);
    assert(ptr(group, 0x60) == poi_row); /* Hidden flag. */
    flag_row[0x20] = 1;
    on_choose_icons(group);
    assert(ptr(group, 0x60) == flag_row && !ptr(group, 0x68) && !ptr(group, 0x70) && group[0x78] == 0x1c);
    *(int *)(group + 0x48) = 1;
    *(Rows *)(poi_row + 8) = (Rows){1, 1, rows + 1};
    on_choose_icons(group);
    assert(ptr(group, 0x60) == flag_row && !ptr(group, 0x68) && group[0x78] == 0x1c);
    view[8] = 0;
    on_choose_icons(group);
    assert(ptr(group, 0x60) == poi_row && group[0x78] == 0x1f);

    on_source_removed(owner, other);
    assert(!removed && owner[owns_marker]);
    on_source_removed(owner, poi);
    assert(removed == 1 && !owner[owns_marker] && !ptr(owner, selected_source));
    add_compass_flag(sibling, other, TRUE);
    assert(added == 1); /* Different destination in the same quest group. */
    put(owner, selected_source, poi);
    add_compass_flag(owner, poi, TRUE);
    assert(added == 2 && strings == 8);
    on_source_removed(owner, poi);
    assert(removed == 2);
    put(owner, selected_source, owner + embedded_marker);
    owner[owns_marker] = 1;
    on_source_removed(owner, owner + embedded_marker);
    assert(removed == 2 && owner[owns_marker]); /* Stock owns free-waypoint cleanup. */
    DeleteCriticalSection(&lock);
    puts("Compass waypoint hooks, native settings, POI grouping and removal passed.");
    return 0;
}
