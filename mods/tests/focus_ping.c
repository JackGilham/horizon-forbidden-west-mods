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
static ScanPart listed[5];
static ScanModel group[5];
static int indices0[] = {0,0,-1,500}, indices1[] = {1}, indices2[] = {0};
static unsigned shader_on[256], shader_off[256];
static BOOL child_has_layers;
static float child_fade;
static BYTE layer_component[0x60], rep[0x60], owner[0x200], render_model[0x60], slots[3][0x1a0];
static struct { const char *name; LayerState stock; } entry;
static struct { Object entity; union { float delta; BYTE underwater; }; } ev;
static BOOL robot, marked, dead, stock_result;
static int shader_count, render_count, links, last_index, last_shader, last_layer;
static BYTE ids[6], native_weak_locks[64 * 64] __attribute__((aligned(64)));
static void put(Object o, size_t off, void *value) { memcpy(o + off, &value, sizeof value); }
static Object get_component(Object components, Object type)
{
    if (components == child + 0xa0) return type == game.material && child_has_layers ? layer_component : NULL;
    assert(components == actor + 0xa0);
    if (type == game.focus) return target;
    if (type == game.material) return layer_component;
    return type == game.robot_catalog && robot ? actor : NULL;
}
static void request_update(Object e) { assert(e == actor); }
static BYTE is_dead(Object e) { assert(e == actor); return dead; }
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
}
static void schedule(Object c, const LayerCommand *cmd, const char **n, const int *i, const BYTE *on)
{ assert(c == layer_component); cmd->call(rep, n, *i, *on); }
static const char **make_string(const char **out, const char *text) { *out = text; return out; }
static void drop_string(const char **out) { *out = NULL; }
static void shader(Object e, const char *n, float v, float speed, Object aux, const Id *id)
{
    assert((e == actor || e == child) && !strcmp(n, "ComponentsHighlight") && !aux);
    if (speed) {
        assert(e == child && !v && speed > 0);
        child_fade = speed;
        return;
    }
    if (v) ++shader_on[id->bytes[0]]; else ++shader_off[id->bytes[0]];
    last_shader = (int)v;
    ++shader_count;
}
static void link_entity(WeakEntity *w) { assert(w->target == actor + 0x20 && w->self == w); ++links; }
static void unlink_entity(WeakEntity *w) { assert(w->target == actor + 0x20); --links; }
static BYTE stock_event(Object e, Object context, Object f, Object g)
{ (void)e; (void)context; assert(f == frame && g == graph); return stock_result; }
static void query(BYTE *out, Object f) { assert(f == frame); memset(out, 0, 11); out[2] = 1; }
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
    target[0x60] = 1; assert(!ping(0)); target[0x60] = 0;
    target[0x59] = 1;
    int before = shader_count;
    assert(ping(0) && target[0x59] && updates() && links == 1 && before == shader_count);
    assert(!tick(.125f) && before == shader_count);
    target[0x59] = 0; /* The native game has now rebuilt the registry. */
    assert(!tick(.125f) && last_layer && shader_count == before + 3);
    assert(shader_on[10] == 1 && shader_on[11] == 2 && shader_on[12] == 2 && !shader_on[0]);
    assert(!tick(4) && updates());
    int draws = shader_count;
    assert(ping(0) && links == 1 && shader_count == draws + 1);
    assert(fabsf(child_fade - 0.2f) < .00001f);
    assert(!tick(4) && updates());
    assert(tick(1) && !updates() && !links && !last_layer && !last_shader);
    game.seconds = 1.5f;
    assert(ping(1) && !tick(1) && tick(.5f));
    assert(ping(0));
    on_part_tag((Object)&ev, NULL, frame, graph);
    assert(!updates() && !links && !last_shader);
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
    BOOL pending;
    Selection *list = select_target(actor, &pending);
    assert(list && list->count == 73); release_selection(list);
    group[0].indices = (IndexArray){4,4,indices0};
    put(model, 0x60, mesh); *(int *)(model + 0x58) = 3;
    put(actor, 0x88, NULL);
    list = select_target(actor, &pending); assert(list && list->count == 2); release_selection(list);
    put(actor, 0x88, child);
    game.seconds = 7;
    assert(ping(0) && fabsf(child_fade - 1.0f/7) < .00001f);
    put(actor, 0x88, NULL); /* The native child fade persists beyond detachment. */
    unsigned child_clears = shader_off[12];
    assert(tick(7) && shader_off[12] == child_clears && !updates());
    put(actor, 0x88, child); game.seconds = 1.5f;
    robot = FALSE; memcpy(settings + 8, &wildlife, sizeof wildlife);
    dead = TRUE; assert(!ping(0)); dead = FALSE;
    target[0x5a] = 1; assert(!ping(0)); target[0x5a] = 0;
    assert(ping(0) && last_index == -1 && last_shader && last_layer);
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
    puts("Focus quick ping tests passed.");
}
