#include "../ExtendedFocus/PulseHighlights.c"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdio.h>
#include <stddef.h>

static BYTE actor[0x200], target[0x180], settings[0x30], model[0x80], mesh[3][0x140];
static BYTE info[0x60], eye[0xe0], horn[0xe0], canister[0xe0], body[0xe0], graph[0x80], frame[0x20];
static BYTE child[0x200], child_model[0x80], child_mesh[0x140];
static BYTE animal[0x200], animal_focus[0x180], animal_settings[0x30], animal_frame[0x20];
static Object fixture_occlusion;
static BYTE animal_shader[0x80], other_shader[0x80];
static Object current_animal_shader;
static BYTE local_player[0x50], aloy[0xc0], scanner[0x170];
static ScanPart listed[5];
static ScanModel group[5];
static int indices0[] = {0,0,-1,500}, indices1[] = {1}, indices2[] = {0};
static unsigned shader_on[256], shader_off[256];
static BOOL shader_lit[256];
static BOOL child_has_layers;
static float child_fade;
static BYTE layer_component[0x60], rep[0x60], owner[0x200], render_model[0x60], slots[3][0x1a0];
static BYTE visible_layers[3];
static struct { const char *name; LayerState stock; } entry;
static struct { Object entity; union { float delta; BYTE underwater; }; } ev;
static BOOL robot, marked, dead, stock_result, missing_focus;
static int shader_count, render_count, scheduled_commands, links, last_index, last_shader, last_layer;
static BYTE ids[7], native_weak_locks[64 * 64] __attribute__((aligned(64)));
static void put(Object o, size_t off, void *value) { memcpy(o + off, &value, sizeof value); }
static Object get_component(Object components, Object type)
{
    if (components == aloy + 0xa0) return type == game.player_focus ? scanner : NULL;
    if (components == child + 0xa0) return type == game.material && child_has_layers ? layer_component : NULL;
    if (components == animal + 0xa0) {
        if (type == game.focus) return animal_focus;
        if (type == ids + 5) return fixture_occlusion;
        if (type == ids + 6) return current_animal_shader;
        return type == game.material ? layer_component : NULL;
    }
    assert(components == actor + 0xa0);
    if (type == game.focus) return missing_focus ? NULL : target;
    if (type == game.material) return layer_component;
    return type == game.robot_catalog && robot ? actor : NULL;
}
static void request_update(Object e) { assert(e == actor || e == animal); }
static BYTE is_dead(Object e) { assert(e == actor || e == animal); return e == actor && dead; }
static Id *get_tag(Object part, Id *out) { memcpy(out, part + 0xa8, sizeof *out); return out; }
static int is_tagged(Object set, const Id *tag)
{
    assert(set == target + 0x108);
    return marked && tag->bytes[0] == 1 ? 0 : -1;
}
static void apply(Object r, const char **name, const LayerState *state)
{
    assert(r == rep && !strcmp(*name, "FocusHighlight"));
    ++render_count;
    last_index = state->length ? state->parts[0].index : -1;
    last_layer = state->length ? state->parts[0].enabled : state->whole == 1;
    int count = *(int *)(render_model + 0x40);
    assert(count >= 0 && count <= (int)ARRAYSIZE(visible_layers));
    if (state->whole) memset(visible_layers, state->whole == 1, (size_t)count);
    for (int i = 0; i < state->length; ++i) {
        int index = state->parts[i].index;
        assert(index >= 0 && index < count);
        visible_layers[index] = state->parts[i].enabled;
    }
}
static void schedule(Object c, const LayerCommand *cmd, const char **n, const int *i, const BYTE *on)
{
    assert(c == layer_component);
    ++scheduled_commands;
    cmd->call(rep, n, *i, *on);
}

static struct { RenderLayer call; char key[80]; int index; BYTE on; } queued_layer;
static void queue_animal_layer(Object c, const LayerCommand *cmd, const char **n, const int *i, const BYTE *on)
{
    assert(c == layer_component && !queued_layer.call && strlen(*n) < sizeof queued_layer.key);
    queued_layer.call = cmd->call;
    strcpy(queued_layer.key, *n);
    queued_layer.index = *i;
    queued_layer.on = *on;
}

static void render_queued_layer(void)
{
    assert(queued_layer.call);
    const char *key = queued_layer.key;
    queued_layer.call(rep, &key, queued_layer.index, queued_layer.on);
    queued_layer.call = NULL;
}
static const char **make_string(const char **out, const char *text) { *out = text; return out; }
static void drop_string(const char **out) { *out = NULL; }
static void shader(Object e, const char *n, float v, float speed, Object aux, const Id *id)
{
    assert((e == actor || e == child || e == animal) && !strcmp(n, "ComponentsHighlight") && !aux);
    if (speed) {
        assert(e == child && !v && speed > 0);
        child_fade = speed;
        return;
    }
    if (v) ++shader_on[id->bytes[0]]; else ++shader_off[id->bytes[0]];
    shader_lit[id->bytes[0]] = v != 0;
    last_shader = (int)v;
    ++shader_count;
}
static void link_entity(WeakEntity *w)
{ assert((w->target == actor + 0x20 || w->target == animal + 0x20) && w->self == w); ++links; }
static void unlink_entity(WeakEntity *w)
{ assert(w->target == actor + 0x20 || w->target == animal + 0x20); --links; }
static BYTE stock_event(Object e, Object context, Object f, Object g)
{ (void)e; (void)context; assert((f == frame || f == animal_frame) && g == graph); return stock_result; }
static void query(BYTE *out, Object f)
{ assert(f == frame || f == animal_frame); memset(out, 0, 11); out[2] = 1; }
static BOOL updates(void)
{
    BYTE out[11];
    on_query(out, frame);
    assert(out[2] == 1);
    return out[4];
}
static BYTE ping(BYTE underwater)
{ ev.underwater = underwater; return on_pulse((Object)&ev, NULL, frame, graph); }
static BYTE tick(float delta)
{ ev.delta = delta; return on_tick((Object)&ev, NULL, frame, graph); }

static unsigned native_scan_calls;
static BYTE stock_scan(Object event, Object context, Object f, Object g)
{
    assert(f == animal_frame && ptr(event, 0) == animal && context);
    animal_focus[0x60] = *context;
    ++native_scan_calls;
    return stock_event(event, context, f, g);
}

static BYTE stock_part_tag(Object event, Object context, Object f, Object g)
{
    assert(ptr(event, 0) == actor);
    marked = TRUE;
    *(int *)(target + 0x110) = 1;
    shader_lit[10] = TRUE;
    return stock_event(event, context, f, g);
}

static Object player_at(int index) { assert(index == 0); return local_player; }

static BYTE stock_fades_eye(Object event, Object context, Object f, Object g)
{
    assert(ptr(event, 0) == actor);
    shader_lit[10] = FALSE;
    note_pulse_stock_write(actor, mesh[0] + 0xd0);
    return stock_event(event, context, f, g);
}

static BYTE stock_lights_eye(Object event, Object context, Object f, Object g)
{
    shader_lit[10] = TRUE;
    note_pulse_stock_write(actor, mesh[0] + 0xd0);
    return stock_event(event, context, f, g);
}

static void test_mixed_targets(void)
{
    struct { Object entity; float delta; } animal_event = {animal, 0};
    BYTE scanned = 1, released = 0;
    put(animal_focus, 0x30, animal_settings); put(animal_focus, 0x48, animal);
    put(animal, 0xc8, model); animal[8] = 82;
    memcpy(animal_settings + 8, &wildlife, sizeof wildlife);
    originals[SCAN] = stock_scan;
    game.seconds = 5;

    assert(ping(0));
    unsigned eye_on = shader_on[10], eye_off = shader_off[10], wildlife_on = shader_on[0];
    /* The stock target is still scanned when the next tap reaches it. */
    on_scan((Object)&animal_event, &scanned, animal_frame, graph);
    assert(on_pulse((Object)&animal_event, NULL, animal_frame, graph));
    assert(links == 2 && shader_on[0] == wildlife_on);
    animal_event.delta = 3;
    on_tick((Object)&animal_event, NULL, animal_frame, graph);
    assert(shader_on[0] == wildlife_on);
    on_scan((Object)&animal_event, &released, animal_frame, graph);
    assert(native_scan_calls == 2 && shader_on[0] == wildlife_on + 1);
    assert(shader_on[10] == eye_on && shader_off[10] == eye_off && updates());
    animal_event.delta = 2;
    on_tick((Object)&animal_event, NULL, animal_frame, graph);
    assert(links == 1 && shader_off[0] && shader_off[10] == eye_off);
    assert(tick(5) && !links && shader_off[10] == eye_off + 1);

    /* Scanning that outlasts a pulse cannot revive it when the scan clears. */
    on_scan((Object)&animal_event, &scanned, animal_frame, graph);
    on_pulse((Object)&animal_event, NULL, animal_frame, graph);
    animal_event.delta = 5;
    on_tick((Object)&animal_event, NULL, animal_frame, graph);
    assert(!links);
    on_scan((Object)&animal_event, &released, animal_frame, graph);
    assert(!links && shader_on[0] == wildlife_on + 1);
    originals[SCAN] = stock_event;
}

static void test_native_visual_changes(void)
{
    struct { Object entity; float delta; } animal_event = {animal, 0};
    put(local_player, 0x48, aloy); put(scanner, 0x48, aloy);
    game.player_focus = ids + 4; game.player = player_at;
    game.seconds = 5;
    animal_focus[0x5b] = animal_focus[0x5f] = animal_focus[0x60] = animal_focus[0x61] = 1;
    for (BYTE mode = 0; mode <= 1; ++mode) {
        scanner[0x164] = mode;
        assert(on_pulse((Object)&animal_event, NULL, animal_frame, graph));
        assert(shader_lit[0]);
        animal_event.delta = 5;
        assert(on_tick((Object)&animal_event, NULL, animal_frame, graph));
        assert(!shader_lit[0] && !links);
    }
    animal_focus[0x5a] = 1;
    unsigned wildlife_on = shader_on[0], wildlife_off = shader_off[0];
    assert(on_pulse((Object)&animal_event, NULL, animal_frame, graph));
    assert(on_tick((Object)&animal_event, NULL, animal_frame, graph));
    assert(shader_on[0] == wildlife_on && shader_off[0] == wildlife_off);
    animal_focus[0x5a] = 0;

    assert(on_pulse((Object)&animal_event, NULL, animal_frame, graph));
    scanner[0x164] = 4;
    on_tick((Object)&animal_event, NULL, animal_frame, graph);
    assert(shader_lit[0] && shader_off[0] == wildlife_off);
    scanner[0x164] = 0;
    on_scan((Object)&animal_event, NULL, animal_frame, graph);
    assert(!links && shader_on[0] == wildlife_on + 1 && !shader_lit[0]);
    animal_focus[0x5b] = animal_focus[0x5f] = animal_focus[0x60] = animal_focus[0x61] = 0;

    /* A wildlife tag arriving during a pulse keeps its native visual until untagged. */
    assert(on_pulse((Object)&animal_event, NULL, animal_frame, graph));
    animal_focus[0x5a] = 1;
    on_tag((Object)&animal_event, NULL, animal_frame, graph);
    wildlife_off = shader_off[0];
    on_tick((Object)&animal_event, NULL, animal_frame, graph);
    BYTE subscriptions[11];
    on_query(subscriptions, animal_frame);
    assert(!subscriptions[4] && shader_lit[0] && shader_off[0] == wildlife_off);
    animal_focus[0x5a] = 0;
    on_tag((Object)&animal_event, NULL, animal_frame, graph);
    assert(!links && !shader_lit[0] && shader_off[0] == wildlife_off + 1);

    target[0x60] = 1;
    assert(ping(0) && shader_lit[10] && shader_lit[11]);
    target[0x60] = 0;
    unsigned eye_on = shader_on[10];
    originals[TICK] = stock_fades_eye;
    assert(!tick(1) && shader_lit[10] && shader_on[10] == eye_on + 1);
    originals[TICK] = stock_event;
    int draws = shader_count, renders = render_count;
    assert(!tick(1) && draws == shader_count && renders == render_count);

    /* A new native tag can reach the component before its graph notification. */
    marked = TRUE; *(int *)(target + 0x110) = 1;
    assert(tick(3) && !links);
    assert(shader_lit[10] && !shader_lit[11] && !shader_lit[12]);
    marked = FALSE; *(int *)(target + 0x110) = 0;
    assert(ping(0));
    originals[TICK] = stock_lights_eye;
    assert(tick(5) && !links && shader_lit[10] && !shader_lit[11]);
    originals[TICK] = stock_event;

    /* The native graph can notify us before its part registry is up to date. */
    struct { Object entity; Id tag; BYTE enabled; } tagged = {actor, {{1}}, 1};
    assert(ping(0));
    eye_on = shader_on[10];
    unsigned eye_off = shader_off[10];
    on_part_tag((Object)&tagged, NULL, frame, graph);
    assert(shader_on[10] == eye_on && shader_off[10] == eye_off);
    marked = TRUE; *(int *)(target + 0x110) = 1;
    target[0x59] = 1;
    assert(!tick(5) && updates() && shader_off[10] == eye_off);
    target[0x59] = 0;
    assert(tick(.1f) && !links && shader_lit[10] && !shader_lit[11]);
    marked = FALSE; *(int *)(target + 0x110) = 0;
    game.player = NULL;
}

static void test_wildlife_layer_after_focus(void)
{
    struct { Object entity; float delta; } hit = {animal, 0};
    LayerPart parts[] = {{0,0,{0}}, {1,1,{0}}, {2,0,{0}}, {-1,1,{0}}};
    LayerState previous = entry.stock;
    entry.stock = (LayerState){.whole = 2, .length = 4, .capacity = 4, .parts = parts};
    game.player = player_at;
    game.render_command = queue_animal_layer;
    scanner[0x164] = 4;
    animal_focus[0x5a] = animal_focus[0x5b] = 0;
    assert(on_pulse((Object)&hit, NULL, animal_frame, graph) && !queued_layer.call);
    scanner[0x164] = 0;
    on_tick((Object)&hit, NULL, animal_frame, graph);
    /* Full Focus has faded. The render job sees a shorter model than the one
       attached when it was queued, with mesh zero explicitly disabled. */
    *(int *)(render_model + 0x40) = 2;
    render_queued_layer();
    assert(visible_layers[0] && visible_layers[1] && !parts[0].enabled && parts[1].enabled);

    scanner[0x164] = 4;
    on_tick((Object)&hit, NULL, animal_frame, graph);
    render_queued_layer();
    assert(!visible_layers[0] && visible_layers[1]);
    scanner[0x164] = 0;
    on_tick((Object)&hit, NULL, animal_frame, graph);
    render_queued_layer();
    assert(visible_layers[0] && visible_layers[1]);
    hit.delta = game.seconds;
    on_tick((Object)&hit, NULL, animal_frame, graph);
    /* The game can change the per-mesh decisions before cleanup executes. */
    parts[0].enabled = 1; parts[1].enabled = 0;
    *(int *)(render_model + 0x40) = 3;
    render_queued_layer();
    assert(!links && visible_layers[0] && !visible_layers[1] && !visible_layers[2]);
    assert(entry.stock.whole == 2 && entry.stock.parts == parts && entry.stock.length == 4);
    entry.stock = previous;
    game.render_command = schedule;
    game.player = NULL;
}

static void test_wildlife_part_layers(void)
{
    LayerPart parts[] = {{0,0,{0}}, {1,1,{0}}, {5,0,{0}}};
    LayerState previous = entry.stock;
    entry.stock = (LayerState){.length = 3, .capacity = 3, .parts = parts};
    memset(visible_layers, 0, sizeof visible_layers);
    render_highlight(rep, &game.focus_layer, -1, TRUE);
    assert(visible_layers[0] && visible_layers[1] && !visible_layers[2]);
    render_highlight(rep, &game.focus_layer, -1, FALSE);
    assert(!visible_layers[0] && visible_layers[1] && !visible_layers[2]);
    assert(!parts[0].enabled && parts[1].enabled && !parts[2].enabled);
    entry.stock = previous;
}

static void test_wildlife_outline_timer(void)
{
    _Alignas(8) BYTE occlusion[0x80] = {0};
    float *fade = (float *)(occlusion + 0x6c);
    struct { Object entity; float delta; } hit = {animal, 0};
    put(occlusion, 0x48, animal); put(occlusion, 0x50, info);
    put(animal_focus, 0xa0, info);
    wildlife_occlusion_type = ids + 5;
    fixture_occlusion = occlusion;
    game.player = player_at;
    scanner[0x164] = 4;
    occlusion[0x68] = 1;
    occlusion[0x69] = 1;
    game.seconds = 5;
    assert(on_pulse((Object)&hit, NULL, animal_frame, graph));
    assert(occlusion[0x69] == 1 && !occlusion[0x71] && !*fade);
    /* The stock scan clears and its own fade reaches zero. */
    scanner[0x164] = 0; occlusion[0x69] = 0;
    hit.delta = 2;
    on_tick((Object)&hit, NULL, animal_frame, graph);
    assert(*fade == 3 && occlusion[0x71] && !occlusion[0x69]);
    *fade = .25f; occlusion[0x71] = 0;
    hit.delta = .5f;
    on_tick((Object)&hit, NULL, animal_frame, graph);
    assert(*fade == .25f && !occlusion[0x71]);
    assert(on_pulse((Object)&hit, NULL, animal_frame, graph));
    assert(*fade == 5 && occlusion[0x71]);
    *fade = 8; occlusion[0x71] = 0;
    assert(on_pulse((Object)&hit, NULL, animal_frame, graph));
    assert(*fade == 8 && !occlusion[0x71]);
    hit.delta = 5;
    on_tick((Object)&hit, NULL, animal_frame, graph);
    assert(!links && *fade == 8);

    *fade = 0; occlusion[0x69] = 1;
    show_wildlife_outline(animal, animal_focus, 5);
    assert(!*fade && occlusion[0x69] && !occlusion[0x71]);
    occlusion[0x69] = 0;
    put(occlusion, 0x48, actor);
    show_wildlife_outline(animal, animal_focus, 5);
    assert(!*fade && !occlusion[0x71]);
    put(occlusion, 0x48, animal); put(occlusion, 0x50, body);
    show_wildlife_outline(animal, animal_focus, 5);
    assert(!*fade && !occlusion[0x71]);
    fixture_occlusion = NULL;
    show_wildlife_outline(animal, animal_focus, 5);
    assert(!*fade && !occlusion[0x71]);
    wildlife_occlusion_type = NULL;
    game.player = NULL;
    put(animal_focus, 0xa0, NULL);
}

static int shader_refreshes;
static void capture_wildlife_refresh(Object shader_component, const WildlifeReplayRefresh *command)
{
    assert(shader_component == animal_shader && command == &wildlife_replay_refresh && !command->adjustment);
    assert(!wildlife_replay_owner(shader_component));
    ++shader_refreshes;
}

static void test_wildlife_replay_ownership(void)
{
    struct { Object entity; float delta; } event = {animal, 0};
    put(animal_shader, 0x48, animal);
    put(other_shader, 0x48, actor);
    wildlife_shader_type = ids + 6;
    queue_wildlife_replay = capture_wildlife_refresh;
    current_animal_shader = other_shader;
    refresh_wildlife_replay(animal);
    current_animal_shader = NULL;
    refresh_wildlife_replay(animal);
    current_animal_shader = animal_shader;
    assert(!shader_refreshes);
    wildlife_replay_installed = TRUE;
    game.player = player_at;
    game.seconds = 5;
    /* A finished Full Focus scan has no quick-pulse slot of its own. */
    scanner[0x164] = 4;
    on_scan((Object)&event, NULL, animal_frame, graph);
    assert(!wildlife_replay_owner(animal_shader));
    scanner[0x164] = 0;
    on_scan((Object)&event, NULL, animal_frame, graph);
    assert(!wildlife_replay_owner(animal_shader));
    assert(on_pulse((Object)&event, NULL, animal_frame, graph));
    assert(wildlife_replay_owner(animal_shader));
    int queued = scheduled_commands, writes = shader_count;
    event.delta = .06f;
    for (int i = 0; i < 4; ++i) on_tick((Object)&event, NULL, animal_frame, graph);
    assert(scheduled_commands == queued && shader_count == writes);
    assert(ping(0) && !wildlife_replay_owner(other_shader));
    assert(tick(5) && wildlife_replay_owner(animal_shader));

    event.delta = 4;
    on_tick((Object)&event, NULL, animal_frame, graph);
    assert(on_pulse((Object)&event, NULL, animal_frame, graph));
    on_tick((Object)&event, NULL, animal_frame, graph);
    assert(wildlife_replay_owner(animal_shader));
    event.delta = 1;
    on_tick((Object)&event, NULL, animal_frame, graph);
    assert(!wildlife_replay_owner(animal_shader) && !links);

    assert(on_pulse((Object)&event, NULL, animal_frame, graph));
    scanner[0x164] = 4;
    on_scan((Object)&event, NULL, animal_frame, graph);
    assert(!wildlife_replay_owner(animal_shader) && shader_refreshes == 1);
    scanner[0x164] = 0;
    on_scan((Object)&event, NULL, animal_frame, graph);
    assert(wildlife_replay_owner(animal_shader));
    animal_focus[0x5a] = 1;
    on_tag((Object)&event, NULL, animal_frame, graph);
    assert(!wildlife_replay_owner(animal_shader) && shader_refreshes == 2);
    animal_focus[0x5a] = 0;
    on_tag((Object)&event, NULL, animal_frame, graph);
    assert(wildlife_replay_owner(animal_shader));

    ActivePulse *slot = find_slot(bucket_for(animal_frame), animal_frame, animal, FALSE);
    assert(slot);
    slot->weak.target = NULL;
    links = 0; /* Native stream-out while the pulse is active. */
    assert(!wildlife_replay_owner(animal_shader));
    animal[8] = 83; /* The component and entity addresses are reused by a new animal. */
    assert(!wildlife_replay_owner(animal_shader));
    assert(on_pulse((Object)&event, NULL, animal_frame, graph));
    assert(wildlife_replay_owner(animal_shader));
    Object death_event[] = {NULL, animal};
    on_death((Object)death_event, NULL, animal_frame, graph);
    assert(!wildlife_replay_owner(animal_shader) && !links);
    animal[8] = 82;
    wildlife_replay_installed = FALSE;
    queue_wildlife_replay = NULL;
    wildlife_shader_type = NULL;
    current_animal_shader = NULL;
    game.player = NULL;
}

static void test_target_eligibility(void)
{
    stock_result = dead = robot = FALSE;
    ev.entity = NULL;
    assert(!ping(0) && !links);
    ev.entity = actor;
    dead = TRUE;
    assert(!ping(0) && !links);
    dead = FALSE;
    *(DWORD *)(actor + 0x98) = 0x80000000;
    assert(!ping(0) && !links);
    *(DWORD *)(actor + 0x98) = 0;
    missing_focus = TRUE;
    assert(!ping(0) && !links);
    missing_focus = FALSE;
    put(target, 0x48, animal);
    assert(!ping(0) && !links);
    put(target, 0x48, actor);
    put(target, 0x30, NULL);
    assert(!ping(0) && !links);
    put(target, 0x30, settings);
    memset(settings + 8, 0, sizeof(Id));
    assert(!ping(0) && !links);
    memcpy(settings + 8, &wildlife, sizeof wildlife);
    assert(ping(0) && links == 1);
    assert(tick(game.seconds) && !links);
}

int main(void)
{
    _Static_assert(offsetof(LayerState, parts) == 16, "layer layout");
    game.seconds = 5;
    game.focus = ids; game.material = ids + 1; game.robot_catalog = ids + 2;
    game.robot_state = ids + 3; game.focus_layer = "FocusHighlight";
    game.weak_stripes = (SRWLOCK *)native_weak_locks;
    game.component = get_component; game.dead = is_dead; game.request_update = request_update; game.tagged = is_tagged;
    game.render_command = schedule; game.apply_layer = apply;
    game.shader = shader; game.link = link_entity; game.unlink = unlink_entity;
    game.make_string = make_string; game.drop_string = drop_string;
    for (int i = 0; i < EVENT_COUNT; ++i) originals[i] = stock_event;
    original_query = query;
    ev.entity = actor;
    *(int *)(frame + 0xc) = 1; /* idle stock graph */
    put(actor, 0xc8, model); put(target, 0x30, settings); put(target, 0x48, actor);
    put(target, 0xa0, info); put(graph, 0x58, (void *)game.focus_layer);
    actor[8] = 80;
    child[8] = 81;
    put(actor, 0x88, child); put(child, 0xc8, child_model);
    *(int *)(child_model + 0x58) = 1; put(child_model, 0x60, child_mesh);
    child_mesh[0xd0] = 12;
    static PartTag vtable[5] = {[4] = get_tag};
    Object resources[] = {eye, horn, canister, body, eye};
    for (int i = 0; i < 5; ++i) {
        put(resources[i], 0, vtable);
        listed[i] = (ScanPart){.part = resources[i], .models = {&group[i],1,1}, .occupied = 1};
        group[i] = (ScanModel){.owner = *(Id *)(actor+8), .occupied = 1};
    }
    eye[0xcf] = 1; eye[0xa8] = 1; horn[0xce] = 1; horn[0xa8] = 2;
    canister[0xcc] = 1; canister[0xa8] = 3; /* distinct non-weak kinds */
    group[0].indices = (IndexArray){4,4,indices0};
    group[1].indices = (IndexArray){1,1,indices1};
    group[2].indices = (IndexArray){1,1,indices2}; group[2].owner = *(Id *)(child+8);
    /* Body description has no model index. The final duplicate shares a manually tagged eye. */
    group[4].indices = (IndexArray){1,1,indices2};
    *(ScanMap *)(target + 0x80) = (ScanMap){listed,5,5};
    *(int *)(model + 0x58) = 3; put(model, 0x60, mesh);
    mesh[0][0xd0] = 10; mesh[1][0xd0] = 11; mesh[2][0xd0] = 13;
    mesh[0][0x138] = 4; mesh[1][0x138] = 4;
    put(rep, 0x28, owner); put(owner, 0x90, render_model);
    *(int *)(render_model + 0x40) = 3; put(render_model, 0x48, slots);
    for (int i = 0; i < 3; ++i) put(slots[i], 0, mesh[i]);
    entry.name = game.focus_layer; entry.stock.whole = 2;
    *(int *)(rep + 0x30) = 1; put(rep, 0x38, &entry);
    assert(!updates() && !ping(0)); /* human */
    robot = TRUE;
    marked = TRUE; *(int *)(target + 0x110) = 1;
    assert(ping(0) && !shader_on[10] && shader_on[11] && shader_on[12]);
    assert(tick(6)); marked = FALSE; *(int *)(target + 0x110) = 0;
    target[0x59] = 1;
    int before = shader_count;
    assert(ping(0) && target[0x59] && updates() && links == 1 && before == shader_count);
    assert(!tick(.125f) && before == shader_count);
    target[0x59] = 0; /* The native game has now rebuilt the registry. */
    assert(!tick(.125f) && last_layer && shader_count == before + 3);
    assert(shader_on[10] == 1 && shader_on[11] == 2 && shader_on[12] == 2 && !shader_on[0]);
    assert(!tick(4) && updates());
    int draws = shader_count, renders = render_count;
    shader_lit[10] = shader_lit[11] = FALSE; /* The stock visual faded before the next tap. */
    assert(ping(0) && links == 1 && shader_count == draws + 3);
    assert(shader_on[10] == 2 && shader_on[11] == 3 && shader_on[12] == 3);
    assert(shader_lit[10] && shader_lit[11] && render_count == renders + 2);
    assert(fabsf(child_fade - 0.2f) < .00001f);
    assert(!tick(4) && updates());
    assert(tick(1) && !updates() && !links && !last_layer && !last_shader);
    game.seconds = 1.5f;
    assert(ping(1) && !tick(1) && tick(.5f));
    assert(ping(0));
    assert(!tick(1));
    originals[PART_TAG] = stock_part_tag;
    struct { Object entity; Id tag; BYTE enabled; } part_event = {actor, {{1}}, 1};
    on_part_tag((Object)&part_event, NULL, frame, graph);
    assert(marked && updates() && links == 1 && shader_lit[10] && shader_lit[11]);
    assert(tick(.5f) && !updates() && !links);
    assert(shader_lit[10] && !shader_lit[11] && !shader_lit[12]);
    originals[PART_TAG] = stock_event;
    marked = FALSE; *(int *)(target + 0x110) = 0;
    /* Neutral global layer with an explicit native mesh decision. */
    LayerPart native = {0, 1, {0}};
    entry.stock.parts = &native; entry.stock.length = 1; entry.stock.whole = 0;
    const char *old_mesh = "0a000000000000000000000000000000";
    render_highlight(rep, &old_mesh, 0, FALSE);
    assert(last_index == 0 && last_layer && entry.stock.parts == &native);
    entry.stock.length = 0; entry.stock.whole = 2;
    int rendered = render_count;
    put(slots[0], 0, mesh[2]); render_highlight(rep, &old_mesh, 0, TRUE);
    assert(render_count == rendered); put(slots[0], 0, mesh[0]);

    /* The old fixed-size list lost meshes after number 64. Child-local
       index zero is a distinct mesh even when the root also has index zero. */
    BYTE many[72][0x140] = {0}; int many_indices[72];
    for (int i = 0; i < 72; ++i) {
        many[i][0xd0] = (BYTE)(i+1);
        many_indices[i] = i;
    }
    put(model, 0x60, many); *(int *)(model + 0x58) = 72;
    group[0].indices = (IndexArray){72,72,many_indices};
    PulseTarget machine = inspect_target(actor);
    Selection *list = select_target(actor, &machine);
    assert(list && list->count == 73); release_selection(list);
    group[0].indices = (IndexArray){4,4,indices0};
    put(model, 0x60, mesh); *(int *)(model + 0x58) = 3;
    put(actor, 0x88, NULL);
    machine = inspect_target(actor);
    list = select_target(actor, &machine); assert(list && list->count == 2); release_selection(list);
    put(actor, 0x88, child);
    game.seconds = 7;
    assert(ping(0) && fabsf(child_fade - 1.0f/7) < .00001f);
    put(actor, 0x88, NULL); /* The native child fade persists beyond detachment. */
    unsigned child_clears = shader_off[12];
    assert(tick(7) && shader_off[12] == child_clears && !updates());
    put(actor, 0x88, child); game.seconds = 1.5f;
    test_mixed_targets();
    test_native_visual_changes();
    test_wildlife_layer_after_focus();
    test_wildlife_part_layers();
    test_wildlife_outline_timer();
    test_wildlife_replay_ownership();
    game.seconds = 1.5f;
    robot = FALSE; memcpy(settings + 8, &wildlife, sizeof wildlife);
    dead = TRUE; assert(!ping(0)); dead = FALSE;
    target[0x5a] = 1;
    unsigned wildlife_on = shader_on[0];
    assert(ping(0) && updates() && shader_on[0] == wildlife_on);
    assert(!tick(1) && shader_on[0] == wildlife_on);
    target[0x5a] = 0; on_tag((Object)&ev, NULL, frame, graph);
    assert(shader_on[0] == wildlife_on + 1 && tick(.5f) && !links);
    assert(ping(0) && last_index == -1 && last_shader && last_layer);
    shader_lit[0] = FALSE; renders = render_count;
    assert(ping(0) && shader_lit[0] && render_count == renders + 1);
    Object death_event[] = {NULL, actor};
    on_death((Object)death_event, NULL, frame, graph);
    assert(!updates() && !links && !last_shader && !last_layer);
    assert(ping(0));
    ActivePulse *old = find_slot(bucket_for(frame), frame, actor, FALSE);
    old->weak.target = NULL; links = 0; /* engine streamed this entity out */
    assert(!updates() && !tick(100));
    assert(ping(0) && updates() && tick(2));
    assert(!updates() && entry.stock.whole == 2);
    stock_result = TRUE; dead = TRUE;
    assert(ping(0) && tick(1) && !updates());
    test_target_eligibility();
    puts("Focus quick ping tests passed.");
}
