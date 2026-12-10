#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <MinHook.h>
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef BYTE *Obj;
typedef struct { BYTE bytes[16]; } PartId;
typedef struct { Obj part; BYTE models[16]; } ScanPart;
typedef struct { int count, capacity; ScanPart *items; } ScanParts;
static Obj ptr(Obj obj, size_t off) { return *(Obj *)(obj + off); }
static void put(Obj obj, size_t off, Obj value) { *(Obj *)(obj + off) = value; }
static BOOL same_id(const PartId *a, const PartId *b) { return !memcmp(a, b, sizeof *a); }
static BOOL part_id(Obj part, PartId *out)
{
    static const PartId body;
    if (!part) return FALSE;
    const PartId *(*get_id)(Obj, PartId *) = (void *)ptr(ptr(part, 0), 0x20);
    PartId buffer;
    *out = *get_id(part, &buffer);
    return !same_id(out, &body);
}

static Obj image;
static Obj (*player)(int), (*component)(Obj, Obj), (*lookup_action)(Obj, Obj, Obj);
static BYTE (*dead)(Obj), (*can_tag_part)(Obj), (*already_tagged)(Obj, Obj, const PartId *);
static void (*scan_parts)(Obj, ScanParts *, Obj), (*free_parts)(ScanParts *);
static void (*send_event)(Obj, Obj, int), (*single_part)(Obj, Obj, Obj), (*handle_input)(Obj, Obj);
static void (*dispatch)(Obj, Obj, Obj, int), (*add_prompt)(Obj, Obj, Obj, float, BYTE);
static Obj (*construct)(Obj);
static void *(*allocate)(size_t);
static void (*release)(Obj);

static Obj tag_manager(void)
{
    Obj systems = ptr(image, 0x8983150);
    return systems ? ptr(systems, 0x258) : NULL;
}

static BOOL missing_part(Obj manager, Obj entity, Obj candidate, Obj part,
                         const PartId *queued_tag, PartId *id)
{
    if (!part_id(part, id) || (queued_tag && same_id(queued_tag, id)) ||
        already_tagged(manager, entity, id)) return FALSE;
    put(candidate, 0x1e0, part);
    return can_tag_part(candidate);
}

/* The scanner keeps the result of the native part enumeration at +0x460.
   Read this list only on the input thread, stopping at the first usable part. */
static BOOL has_missing_part(Obj focus, Obj entity, Obj manager, const PartId *queued_tag)
{
    const ScanParts *list = (const ScanParts *)(focus + 0x460);
    if (!manager || !list->items || list->count < 1 || list->count > list->capacity) return FALSE;
    _Alignas(16) BYTE candidate[0x1e8] = {0};
    put(candidate, 0x130, entity + 0x20);
    for (int i = 0; i < list->count; ++i) {
        PartId id;
        if (missing_part(manager, entity, candidate, list->items[i].part, queued_tag, &id)) return TRUE;
    }
    return FALSE;
}

static BOOL mark_all(Obj focus, Obj entity, Obj manager, const PartId *entity_id)
{
    if (!manager) return FALSE;
    ScanParts list = {0};
    scan_parts(manager, &list, entity); /* Current scanned root and linked components. */
    PartId *ids = NULL;
    int count = 0;
    if (list.items && list.count > 0 && list.count <= list.capacity)
        ids = calloc((size_t)list.count, sizeof *ids);
    if (ids) {
        /* The game's single-part predicate reads the target weak interface
           and the candidate resource. Its optional fallback has no mesh index.
           Keep the live reticle and selected scan card untouched. */
        _Alignas(16) BYTE candidate[0x1e8] = {0};
        put(candidate, 0x130, entity + 0x20);
        for (int i = 0; i < list.count; ++i) {
            Obj part = list.items[i].part;
            PartId id;
            if (!missing_part(manager, entity, candidate, part, NULL, &id)) continue;
            int j = 0;
            while (j < count && !same_id(&ids[j], &id)) ++j;
            if (j == count) ids[count++] = id;
        }
    }
    free_parts(&list);
    if (!ids) return FALSE;
    /* Gather IDs before notifying any scripts. The stock part button queues
       MsgFocusPartTagged to the machine and immediately notifies the player. */
    int i = 0;
    for (; i < count; ++i) {
        struct { Obj type; BYTE header[8]; PartId id; BYTE tagged, pad[7]; } target_message =
            {image + 0x193e090, {0}, ids[i], 1, {0}};
        struct { Obj type; BYTE header[8], part, pad[7]; PartId id; BYTE tagged, tail[7]; } player_message =
            {image + 0x193dda8, {0}, 1, {0}, ids[i], 1, {0}};
        if (ptr(focus, 0x330) != entity + 0x20 || focus[0x164] < 4 ||
            memcmp(entity + 8, entity_id, sizeof *entity_id)) break;
        send_event(entity, (Obj)&target_message, 1);
        send_event(ptr(focus, 0x48), (Obj)&player_message, 0);
    }
    free(ids);
    return i == count;
}

/* Only IDs and pointer identities survive an input event. Game objects are
   dereferenced again exclusively through that event's current selection. */
typedef struct {
    Obj focus, weak;
    PartId entity_id, tap_id;
    double start, last_check;
    BOOL holding, fired, tap, available;
} Hold;
static Hold hold;
enum Completion { NoCompletion, TogglePart, TagAllParts };
typedef struct {
    Obj focus, weak;
    BOOL observed, intercept, refresh;
    float progress;
    double now;
    enum Completion pending;
    PartId entity_id, tap_id;
} InputFrame;
static _Thread_local InputFrame *frame;

typedef struct { Obj actor, weak; float progress; } Prompt;
static Prompt prompt;
static SRWLOCK prompt_lock;
static void publish(Obj actor, Obj weak, float progress)
{
    AcquireSRWLockExclusive(&prompt_lock);
    prompt = (Prompt){actor, weak, progress};
    ReleaseSRWLockExclusive(&prompt_lock);
}

static Obj selected_machine(Obj focus)
{
    Obj weak = ptr(focus, 0x330), settings = ptr(focus, 0x30);
    if (!weak || !settings || focus[0x164] < 4 || !focus[0x4b0] || focus[0x177] ||
        focus[0x3b1] != 3 || !ptr(settings, 0x70)) return NULL;
    const ScanParts *parts = (const ScanParts *)(focus + 0x460);
    if (!parts->items || parts->count < 1 || parts->count > parts->capacity) return NULL;
    PartId id;
    if (parts->count == 1 && !part_id(parts->items[0].part, &id)) return NULL;
    Obj entity = weak - 0x20;
    if (dead(entity) || (!component(entity + 0xa0, image + 0x21b3e40) &&
                         !component(entity + 0xa0, image + 0x21d2d10))) return NULL;
    return entity;
}

/* UseTimeResource 5113:0 supplies the 0.56-second hold on a valuables cache. */
static const double hold_seconds = 0.56;
static void step(Obj focus, Obj entity, BOOL down, BOOL previous, double now)
{
    Obj weak = entity + 0x20;
    PartId id;
    memcpy(&id, entity + 8, sizeof id);
    if (hold.focus != focus || hold.weak != weak || !same_id(&hold.entity_id, &id)) {
        hold = (Hold){.focus = focus, .weak = weak, .entity_id = id};
        frame->refresh = TRUE;
    }
    /* A tap or a bulk action updates availability immediately. Reconcile
       occasional changes made by the game while this machine stays selected. */
    if (!hold.holding && (now < hold.last_check || now - hold.last_check >= 0.75))
        frame->refresh = TRUE;
    frame->now = now;
    frame->weak = weak;
    frame->entity_id = id;
    if (down && !previous) {
        hold.start = now;
        hold.holding = TRUE;
        hold.tap = hold.fired = FALSE;
    }
    float progress = 0;
    if (hold.holding) {
        frame->intercept = TRUE;
        if ((down || previous) && isfinite(now) && now >= hold.start) {
            progress = (float)fmin(1.0, (now - hold.start) / hold_seconds);
            if (progress >= 1 && !hold.fired) {
                hold.fired = TRUE;
                frame->pending = TagAllParts;
            }
        }
        if (!down) {
            /* A tap is replayed only if stock requested it at press time and
               the original part is still selected and taggable on release. */
            if (previous && hold.tap && !hold.fired) {
                frame->pending = TogglePart;
                frame->tap_id = hold.tap_id;
            }
            hold.holding = hold.tap = FALSE;
            if (!hold.fired) progress = 0;
        }
    }
    frame->progress = progress;
}

/* This is the original lookup at the exact point the Tag Part action has
   been enabled for this context and before vanilla consumes its press. */
static Obj __attribute__((used)) read_part_action(Obj input, Obj action, Obj flags, Obj focus)
{
    Obj binding = lookup_action(input, action, flags);
    if (!frame || frame->focus != focus || !binding || *(int *)binding < 0) return binding;
    Obj entity = selected_machine(focus);
    Obj clock = ptr(image, 0x8982c40);
    if (!entity || !clock) return binding;
    frame->observed = TRUE;
    Obj bank = input + 0x28 + (size_t)*(int *)binding * 36;
    Obj state = bank + (bank[0] ? 0x14 : 4);
    step(focus, entity, state[0] != 0, state[8] != 0, *(double *)(clock + 0xa8));
    return binding;
}

static void intercept_single(Obj focus, Obj entity, Obj part)
{
    if (frame && frame->focus == focus && frame->intercept) {
        if (hold.holding && !hold.fired) hold.tap = part_id(part, &hold.tap_id);
        return;
    }
    single_part(focus, entity, part);
}

static BOOL retain_selection(const InputFrame *current)
{
    Obj focus = current->focus;
    if (hold.focus != focus || hold.weak != current->weak ||
        !same_id(&hold.entity_id, &current->entity_id)) return FALSE;
    if (focus[0x164] >= 4 && ptr(focus, 0x330) == current->weak &&
        !memcmp(current->weak - 0x20 + 8, &current->entity_id, sizeof current->entity_id)) return TRUE;
    hold = (Hold){0};
    publish(NULL, NULL, 0);
    return FALSE;
}

/* Tag notifications can run scripts synchronously. Finish using the borrowed
   input binding before querying parts or sending any notifications. */
static void finish_input(const InputFrame *current)
{
    Obj focus = current->focus;
    if (!retain_selection(current)) return;
    Obj entity = current->weak - 0x20;
    BOOL available = hold.available;
    if (current->pending != NoCompletion && selected_machine(focus) != entity) {
        publish(NULL, NULL, 0);
        return;
    }
    if (current->pending == TagAllParts) {
        if (mark_all(focus, entity, tag_manager(), &current->entity_id)) available = FALSE;
    } else if (current->pending == TogglePart) {
        Obj part = ptr(focus, 0x3e0);
        PartId selected;
        if (part_id(part, &selected) && same_id(&selected, &current->tap_id) &&
            can_tag_part(focus + 0x200)) {
            Obj manager = tag_manager();
            /* The native toggle queues its change. An untag makes this part
               available; a tag leaves only the other parts to check. */
            if (manager) available = already_tagged(manager, entity, &selected) ||
                                     has_missing_part(focus, entity, manager, &selected);
            single_part(focus, entity, part);
        }
    } else if (current->refresh) {
        available = has_missing_part(focus, entity, tag_manager(), NULL);
    }
    if (current->pending != NoCompletion || current->refresh) {
        if (!retain_selection(current)) return;
        hold.available = available;
        hold.last_check = isfinite(current->now) ? current->now : 0;
    }
    publish(available ? ptr(focus, 0x48) : NULL, current->weak, current->progress);
}

static void on_input(Obj focus, Obj message)
{
    Obj local = player(0);
    if (!local || ptr(local, 0x48) != ptr(focus, 0x48)) {
        handle_input(focus, message);
        return;
    }
    InputFrame current = {.focus = focus}, *before = frame;
    frame = &current;
    handle_input(focus, message);
    frame = before;
    if (current.observed) {
        finish_input(&current);
    } else if (hold.focus) {
        hold = (Hold){0};
        publish(NULL, NULL, 0);
    }
}

static INIT_ONCE label_once = INIT_ONCE_STATIC_INIT;
static Obj label;
static BOOL CALLBACK create_label(PINIT_ONCE once, void *parameter, void **context)
{
    (void)once; (void)parameter; (void)context;
    static const char caption[] = "Tag All Parts";
    Obj resource = construct(image + 0x20d7d90);
    if (!resource) return FALSE;
    InterlockedIncrement((volatile LONG *)(resource + 0x18));
    char *bytes = allocate(sizeof caption);
    if (!bytes) { release(resource); return FALSE; }
    memcpy(bytes, caption, sizeof caption);
    put(resource, 0x20, (Obj)bytes);
    *(WORD *)(resource + 0x28) = sizeof caption - 1;
    label = resource; /* One localized-text resource for the plug-in's lifetime. */
    return TRUE;
}

static void __attribute__((used)) prompt_query(Obj listeners, Obj lock, Obj message, int mode)
{
    dispatch(listeners, lock, message, mode);
    AcquireSRWLockShared(&prompt_lock);
    Prompt p = prompt;
    ReleaseSRWLockShared(&prompt_lock);
    if (!p.actor || listeners != p.actor + 0x2c0) return;
    Obj wrapper = ptr(message, 0x10);
    if (!wrapper) return;
    Obj hud = wrapper - 0xa0;
    int used = *(int *)(wrapper + 8), capacity = *(int *)(hud + 0x90);
    int interact = *(int *)(hud + 0xb8), other = *(int *)(hud + 0xc8);
    if (used < 0 || capacity < 1 || used >= capacity || interact < 0 || other < 0 ||
        (int64_t)used + interact + other >= capacity) return;
    Obj focus = component(p.actor + 0xa0, image + 0x21bc370);
    if (!focus || focus[0x164] < 4 || !focus[0x4b0] || ptr(focus, 0x330) != p.weak) return;
    Obj resource = ptr(focus, 0x30);
    Obj action = resource ? ptr(resource, 0x70) : NULL;
    if (action && InitOnceExecuteOnce(&label_once, create_label, NULL, NULL))
        add_prompt(wrapper, label, action, p.progress, 1);
}

/* The two call sites already have aligned Win64 call frames. Preserve the
   original result and resume at the instruction immediately after the call. */
static Obj __attribute__((used)) after_read, after_prompt;
static __attribute__((naked)) void read_site(void)
{
    /* Stock gives Tag Target precedence on a shared binding. */
    __asm__("xor %r9d, %r9d\n test %r14b, %r14b\n cmovz %rdi, %r9\n"
            "call read_part_action\n jmp *after_read(%rip)");
}
static __attribute__((naked)) void prompt_site(void)
{
    __asm__("call prompt_query\n jmp *after_prompt(%rip)");
}

void install_part_hold(Obj game)
{
    if (image) return;
    struct Site { unsigned rva; const char *bytes; size_t length; void *hook; void **original; };
    const struct Site sites[] = {
        {0x106cf70, "\x40\x55\x56\x41\x56\x48\x8d\x6c\x24\xb9", 10, on_input, (void **)&handle_input},
        {0x106e81b, "\xe8\xa0\x51\x2f\x00\x48\x63\x10", 8, read_site, NULL},
        {0x106ec60, "\x48\x85\xd2\x0f\x84\x09\x02\x00\x00", 9, intercept_single, (void **)&single_part},
        {0x1474f48, "\xe8\x93\xac\x50\xff\x49\x8b\x45\x18", 9, prompt_site, NULL},
    };
    for (size_t i = 0; i < ARRAYSIZE(sites); ++i)
        if (memcmp(game + sites[i].rva, sites[i].bytes, sites[i].length)) return;
    if (memcmp(game + 0x1078fe0, "\xe9\x8b\x3f\xff\xff", 5) ||
        memcmp(game + 0x106c377, "\x48\x8b\x05\xc2\x68\x91\x07", 7) ||
        memcmp(game + 0x106ea32, "\xe8\x29\x02\x00\x00", 5) ||
        memcmp(game + 0x1474520, "\x48\x85\xc9\x0f\x84\xfc\x00\x00\x00", 9)) return;
    MH_STATUS status = MH_Initialize();
    if (status != MH_OK && status != MH_ERROR_ALREADY_INITIALIZED) return;
    image = game;
    player = (void *)(game + 0x9164b0);
    component = (void *)(game + 0x8fa230);
    dead = (void *)(game + 0x962220);
    lookup_action = (void *)(game + 0x13639c0);
    can_tag_part = (void *)(game + 0x1073380);
    already_tagged = (void *)(game + 0x10776c0);
    scan_parts = (void *)(game + 0x1077230);
    free_parts = (void *)(game + 0x107a2f0);
    send_event = (void *)(game + 0x94b880);
    dispatch = (void *)(game + 0x97fbe0);
    add_prompt = (void *)(game + 0x1474520);
    construct = (void *)(game + 0x2034a0);
    allocate = (void *)(game + 0x1e6100);
    release = (void *)(game + 0x2084c0);
    after_read = game + 0x106e820;
    after_prompt = game + 0x1474f4d;
    size_t count = 0;
    for (; count < ARRAYSIZE(sites); ++count) {
        const struct Site *s = &sites[count];
        if (MH_CreateHook(game + s->rva, s->hook, s->original) != MH_OK) break;
    }
    if (count == ARRAYSIZE(sites)) {
        size_t i = 0;
        for (; i < count; ++i)
            if (MH_QueueEnableHook(game + sites[i].rva) != MH_OK) break;
        if (i == count && MH_ApplyQueued() == MH_OK) return;
    }
    while (count) MH_RemoveHook(game + sites[--count].rva);
    image = NULL;
}
