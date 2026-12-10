#include "../ExtendedFocus/PulseHighlights.c"
#undef NDEBUG
#include <assert.h>
#include <stdio.h>

static BYTE entity[0x200], focus[0x120], profile[0x60], frame[32], second[32], graph[0x80];
static BYTE model[0x80], local[0x60], aloy[0xc0], scanner[0x170], shader[0x60], kinds[4];
static BYTE material[0x60], loot[0x60], rep[0x40], actor[0x200], render_model[0x60];
static struct { const char *key; LayerState state; } layer;
static struct { Object entity; float delta; } msg;
static int calls, links, refreshes, queued, lit;
static BOOL stocked;
static void put(Object p, int off, void *value) { memcpy(p + off, &value, sizeof value); }
static Object find_component(Object list, Object type)
{
    if (list == aloy + 0xa0) return scanner;
    assert(list == entity + 0xa0);
    if (type == game.material) return material;
    if (type == game.focus) return focus;
    if (type == wildlife_shader_type) return shader;
    assert(type == object_loot_type);
    return loot;
}
static Object player(int index) { assert(index == 0); return local; }
static BYTE alive(Object e) { assert(e == entity); return 0; }
static void link_entity(WeakEntity *w) { assert(w->target == entity + 0x20); ++links; }
static void unlink_entity(WeakEntity *w) { assert(w->target == entity + 0x20); --links; }
static void wake(Object e) { assert(e == entity); }
static void query(Object component, Object answer) { assert(component == loot); answer[0x11] = stocked; }
static void refresh(Object s, const WildlifeReplayRefresh *cmd)
{ assert(s == shader && cmd == &wildlife_replay_refresh); ++refreshes; }
static void apply(Object r, const char **name, const LayerState *view)
{ assert(r == rep && name == &game.focus_layer); lit = view->whole == 1; }
static void queue(Object m, const LayerCommand *cmd, const char **name, const int *index, const BYTE *on)
{ assert(m == material && cmd->call == render_object_layer); ++queued; cmd->call(rep, name, *index, *on); }
static BYTE stock_event(Object e, Object c, Object f, Object g)
{ (void)e; (void)c; (void)f; assert(g == graph); ++calls; return FALSE; }
static void stock_query(BYTE *out, Object f) { (void)f; out[6] = 1; }
static BOOL updates(Object f)
{ BYTE out[11] = {0}; object_query(out, f); assert(out[6]); return out[4]; }
static void tick(float seconds, Object f)
{ msg.delta = seconds; object_update((Object)&msg, NULL, f, graph); }
static void ping(Object f) { msg.delta = 0; object_wave((Object)&msg, NULL, f, graph); }

static void test_object_graph(void)
{
    game.focus = kinds; game.material = kinds + 1; wildlife_shader_type = kinds + 2;
    object_loot_type = kinds + 3; game.player_focus = kinds;
    game.component = find_component; game.player = player; game.dead = alive;
    game.request_update = wake; game.link = link_entity; game.unlink = unlink_entity;
    game.render_command = queue; game.apply_layer = apply; game.focus_layer = "FocusHighlight";
    game.seconds = 5; queue_wildlife_replay = refresh; object_loot_query = query;
    for (size_t i = 0; i < ObjEventCount; ++i) object_original[i] = stock_event;
    object_query_original = stock_query;
    put(graph, 0x68, (void *)game.focus_layer); put(shader, 0x48, entity);
    put(local, 0x48, aloy); put(scanner, 0x48, aloy); put(focus, 0x48, entity);
    put(entity, 0xc8, model); put(focus, 0x30, profile); put(material, 0x48, entity);
    put(rep, 0x20, material); put(rep, 0x28, actor); put(actor, 0x90, render_model);
    *(int *)(rep + 0x30) = 1; put(rep, 0x38, &layer);
    layer.key = game.focus_layer; layer.state.whole = 2;
    msg.entity = entity; focus[0x5d] = focus[0x5e] = 1;
    profile[8] = 5; profile[0x29] = 1;
    object_init((Object)&msg, NULL, frame, graph);
    assert(object_profiles[5][0].first == 5);
    ping(frame); assert(lit && links == 1 && updates(frame) && calls == 2 && refreshes == 1);
    tick(4, frame); ping(frame); tick(4, frame); assert(lit && links == 1);
    ping(second); tick(1, frame); assert(lit && links == 1 && !updates(frame));
    tick(5, second); assert(!lit && !links && !updates(second));
    scanner[0x164] = 4; ping(frame); assert(!lit && updates(frame));
    scanner[0x164] = 0; focus[0x5b] = 1; tick(1, frame); assert(lit);
    focus[0x5a] = 1; object_tag((Object)&msg, NULL, frame, graph); assert(!lit);
    tick(8, frame); assert(!links && focus[0x5a] && focus[0x5b]);
    focus[0x5a] = focus[0x5b] = 0;
    memcpy(profile + 8, cache_id, sizeof cache_id);
    ping(frame); assert(!updates(frame) && !lit);
    stocked = TRUE; ping(frame); assert(lit);
    stocked = FALSE; tick(0.5f, frame); assert(!lit && !links);
    stocked = TRUE; ping(frame);
    Object death[] = {NULL, entity};
    object_death((Object)death, NULL, frame, graph); assert(!links && !lit);
    focus[0x5d] = 0; ping(frame); assert(!links && !lit);
    assert(queued == refreshes && layer.state.whole == 2);
}

static BYTE fx_resource[0x130], other_fx[0x130], pulse_fx[0x60], stock_fx[0x60], joint_asset[24];
static Object attached, native;
static unsigned created, removed, placements;
static BOOL expire_during_attach, enter_focus_during_attach;
static void real_tag(BYTE in_focus);
static Object lookup_id(Object owner, const Id *id)
{
    assert(owner == entity);
    return attached && equal_id(id, (const Id *)(attached + 8)) ? attached : NULL;
}
static Object lookup_resource(Object owner, Object res)
{
    assert(owner == entity && res == fx_resource);
    return native ? native : attached;
}
static Object attach_diamond(Object owner, Object res, const Id *id)
{
    assert(owner == entity && res == fx_resource && !attached && !native);
    ++created;
    memcpy(pulse_fx + 8, id, sizeof *id);
    put(pulse_fx, 0x48, owner); put(pulse_fx, 0x30, res);
    attached = pulse_fx;
    if (expire_during_attach) tick(5, frame);
    if (enter_focus_during_attach) { scanner[0x164] = 4; real_tag(1); }
    return attached;
}
static void remove_diamond(Object owner, Object fx)
{
    assert(owner == entity && fx == pulse_fx && fx == attached);
    attached = NULL;
    ++removed;
}
static const Id *get_joint(Object joint)
{
    assert(joint == ptr(graph, 0x50));
    return joint ? (const Id *)(joint + 8) : &whole_body;
}
static void set_joint(Object fx, const Id *joint)
{
    assert(fx == attached && equal_id(joint, get_joint(ptr(graph, 0x50))));
}
static void set_transform(Object fx, const DiamondTransform *transform, BYTE relative)
{
    const float identity[] = {1,0,0,0,1,0,0,0,1};
    assert(fx == attached && relative == 1 && transform->position[0] == 2.5 &&
           transform->position[1] == -3 && transform->position[2] == 4.25 &&
           !memcmp(transform->basis, identity, sizeof identity));
    ++placements;
}
static BYTE tagged(Object ev, Object ctx, Object f, Object g)
{
    (void)ctx;
    assert(g == graph);
    if (!f[4] || ev[9] != f[0]) {
        if (ev[9]) { assert(!attached || enter_focus_during_attach); native = stock_fx; }
        else { native = NULL; attached = NULL; } /* Native removal is by resource. */
    }
    f[4] = 1; f[0] = ev[9];
    return TRUE;
}
static void real_tag(BYTE in_focus)
{
    BYTE event[16] = {0};
    put(event, 0, entity); event[9] = in_focus; event[10] = 1;
    object_tag(event, NULL, frame, graph);
}
static void test_grapples(void)
{
    static GetJointId get = get_joint;
    static SetJoint joint = set_joint;
    static SetTransform placement = set_transform;
    diamond.by_id = lookup_id; diamond.by_resource = lookup_resource;
    diamond.attach = attach_diamond; diamond.remove = remove_diamond;
    diamond.joint_id = &get; diamond.set_joint = &joint; diamond.set_transform = &placement;
    object_original[ObjTag] = tagged;
    memcpy(fx_resource + 8, &diamond_effect, 16); put(graph, 0x28, fx_resource);
    const float offset[] = {2.5f, -3, 4.25f};
    memcpy(graph + 0x40, offset, sizeof offset);
    focus[0x5d] = 1;
    /* A cache (or any other target) can select the same diamond resource. */
    ping(frame); assert(lit && !created); tick(5, frame);
    memcpy(profile + 8, &grapple_point, 16);
    put(graph, 0x28, other_fx); ping(frame); assert(!created); tick(5, frame);
    put(graph, 0x28, fx_resource); put(entity, 0xc8, NULL);
    focus[0x5a] = 1;
    ping(frame); assert(!lit && attached && created == 1 && placements == 1);
    tick(4, frame); ping(frame); tick(4, frame);
    assert(attached && created == 1 && focus[0x5a]);
    ping(second);
    put(graph, 0x28, other_fx); tick(1, frame); assert(attached && created == 1);
    put(graph, 0x28, fx_resource);
    tick(5, second); assert(!attached && removed == 1 && !links);

    memcpy(profile + 8, &grapple_bolt, 16);
    joint_asset[8] = 9; put(graph, 0x50, joint_asset);
    focus[0x5a] = 0;
    ping(frame); assert(created == 2 && placements == 2);
    scanner[0x164] = 4; real_tag(1);
    assert(native && !attached && removed == 2);
    tick(2, frame); assert(native && !attached);
    scanner[0x164] = 0; real_tag(0);
    assert(!native && attached && created == 3 && placements == 3);
    tick(3, frame); assert(!attached && !native && !links);
    ping(frame); scanner[0x164] = 4; real_tag(1); tick(5, frame);
    assert(native && !attached && !links);
    scanner[0x164] = 0; real_tag(0); assert(!native && !attached);

    /* Never take over another component, even if its ID collides. */
    Id collision = pulse_diamond_id(entity);
    memcpy(pulse_fx + 8, &collision, 16); put(pulse_fx, 0x30, other_fx);
    attached = pulse_fx; unsigned prior = created;
    ping(frame); tick(5, frame); assert(created == prior && attached);
    attached = NULL; native = stock_fx;
    ping(frame); tick(5, frame); assert(created == prior && native);
    native = NULL;
    ping(frame); assert(attached);
    Object death[] = {NULL, entity};
    object_death((Object)death, NULL, frame, graph); assert(!attached && !links);
    prior = created;
    expire_during_attach = TRUE;
    ping(frame); assert(!attached && !links && !diamond_updates && created == prior + 1);
    expire_during_attach = FALSE;
    enter_focus_during_attach = TRUE;
    ping(frame); assert(!attached && native && links == 1 && !diamond_updates);
    enter_focus_during_attach = FALSE;
    real_tag(0); assert(!native && !attached);
    scanner[0x164] = 0; tick(1, frame); assert(attached);
    tick(4, frame); assert(!attached && !links);
}

/* Read the shipped script table as data. Its function pointers on disk
   refer to the preferred image base. Never load or execute game scripts. */
static void test_image(const char *path, BOOL scripts)
{
    HANDLE file = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE,
                              NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    assert(file != INVALID_HANDLE_VALUE);
    HANDLE mapping = CreateFileMappingW(file, NULL, PAGE_READONLY | SEC_IMAGE_NO_EXECUTE, 0, 0, NULL);
    assert(mapping);
    Object image = MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, 0);
    assert(image);
    if (!scripts) {
        assert(init_diamond_entity_api(image));
        assert(UnmapViewOfFile(image) && CloseHandle(mapping) && CloseHandle(file));
        return;
    }
    IMAGE_DOS_HEADER *dos = (void *)image;
    IMAGE_NT_HEADERS64 *pe = (void *)(image + dos->e_lfanew);
    size_t size = sizeof(GraphEntry) * EXPORT_COUNT;
    GraphEntry *table = malloc(size); assert(table);
    memcpy(table, image + TABLE_RVA, size);
    Object base = (Object)(uintptr_t)pe->OptionalHeader.ImageBase;
    assert(init_diamond_script_api(image));
    wildlife_replay_installed = TRUE;
    wrap_object_events(table, base);
    assert(table[53133].call == (void *)object_wave && table[10483].call == (void *)object_query);
    assert(table[74815].call == (void *)object_update && table[80930].call == (void *)object_init);
    assert(table[40730].call == (void *)object_death && table[90719].call == (void *)object_tag);
    assert(table[4810].call == (void *)object_state);
    memcpy(table, image + TABLE_RVA, size);
    table[4810].key.bytes[0] ^= 1;
    wrap_object_events(table, base);
    assert(table[53133].call == (void *)(base + 0xbf7393c));
    free(table);
    assert(UnmapViewOfFile(image) && CloseHandle(mapping) && CloseHandle(file));
}

int main(int argc, char **argv)
{
    assert(argc == 3);
    test_image(argv[1], TRUE);
    test_image(argv[2], FALSE);
    memset(&diamond, 0, sizeof diamond);
    test_object_graph();
    test_grapples();
    puts("Focus object exports, tint, grapple diamonds, handoff, expiry, refresh and cache tests passed.");
}
