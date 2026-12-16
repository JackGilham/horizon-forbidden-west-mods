#pragma once

static void (*stock_map)(Object);
static void (*stock_assign)(Object), (*stock_unassign)(Object);
static bool (*has_picker_focus)(Object);
static void (*refresh_slots)(Object);
static const char picker_page_key[]="second_weapon_wheel_page";
static Object (*model_child)(Object, Object, char **, int);
static void (*model_text)(Object, Object, char **);
static struct {
    Object menu, candidate;
    LONG epoch;
    bool down, pad, mask;
    ULONGLONG settle;
} picker;
/* A consumed hold belongs to the UI mapper until physical release, even if
   the game thread is saving a layout when the next input frame arrives. */
static _Thread_local const Binding *captured_binding;
static _Thread_local Object captured_menu;

static bool picker_sites(Object image)
{
    return !memcmp(image+0x3985a0, "\x4c\x8b\xdc\x56\x48\x81\xec\x80\x00\x00\x00", 11) &&
           !memcmp(image+0x398486, "\xe8\x15\x01\x00\x00", 5) &&
           !memcmp(image+0x3986f5, "\x48\x8b\x08\x80\x7c\x29\x20\x00", 8) &&
           !memcmp(image+0x15416e0, "\x48\x85\xc9\x0f\x84\xab\x00\x00\x00", 9) &&
           !memcmp(image+0x15870a0, "\x48\x8b\xc4\x48\x89\x58\x18\x55\x56", 9) &&
           !memcmp(image+0x1586177, "\xe8\x54\x07\x00\x00", 5) &&
           !memcmp(image+0x158677d, "\xe8\x1e\x02\xe0\xfe", 5);
}

static void init_picker(void)
{
    has_picker_focus = (void *)(game+0x3ba140);
    refresh_slots = (void *)(game + 0x15868d0);
    model_child = (void *)(game + 0x380460);
    model_text = (void *)(game + 0x3869a0);
}

/* Stock registers the picker input listener on open (1585fc8) and removes
   it on close (1586045). Validate the secondary vtable before subtracting
   its offset, since other registered listeners have different object layouts. */
static Object focused_picker(Object manager)
{
    int count = *(int *)(manager+0x4ab0);
    Object *list = (Object *)ref_at(manager, 0x4ab8);
    if (!list || count < 1 || count > 128 || count > *(int *)(manager+0x4ab4)) return NULL;
    for (int i = count-1; i >= 0; --i) {
        Object listener = list[i];
        if (listener && ref_at(listener, 0) == game+0x19ab730) {
            Object menu = listener-0xf0;
            if (ref_at(menu, 0) == game+0x19abc38 && menu[0xfc] && has_picker_focus(menu)) return menu;
        }
    }
    return NULL;
}

static Object field(Object model, Object parent, const char *name)
{
    char *key = NULL;
    make_string(&key, name);
    Object node = key ? model_child(model, parent, &key, 0) : NULL;
    if (key) release_string(&key);
    return node;
}

/* The wheel's centered text tag binds directly to this controller field. */
static bool picker_label(Object menu,const char *text)
{
    Object model=menu+0x100;
    Object node=field(model,menu+0x108,picker_page_key);
    char *value=NULL;
    if (node) make_string(&value,text);
    if (!value) return false;
    model_text(model,node,&value);
    release_string(&value);
    return true;
}

static bool equipment_context(Object equipment)
{
    Object player = local_player(0);
    Object actor = player ? ref_at(player, 0x48) : NULL;
    if (!equipment || !actor || !stable_context(actor, equipment)) return false;
    Object ctrl = component(actor + 0xa0, game + 0x21e6c30);
    if (!ctrl) return false;
    player_context(ctrl, actor, equipment);
    mouse_release_controller=NULL;
    pending = false;
    return synchronize(actor, equipment);
}

static const Binding *picker_input(Object manager, Object sample)
{
    Object menu = focused_picker(manager);
    if (!menu || !foreground()) { picker.menu = NULL; return NULL; }
    bool pad = !sample[0x1b8];
    const Binding *binding = &toggle[pad];
    bool down = held(sample, binding);
    Object candidate = ref_at(menu, 0x198);
    bool fresh = menu != picker.menu || candidate != picker.candidate || picker.epoch != load_generation;
    bool pressed = !fresh && pad == picker.pad && down && !picker.down;
    picker.menu = menu;
    picker.candidate = candidate;
    picker.epoch = load_generation;
    if (fresh || pad != picker.pad || !down) picker.mask = false;
    picker.pad = pad;
    picker.down = down;
    ULONGLONG now = GetTickCount64();
    if (fresh || (picker.settle && now>=picker.settle)) {
        bool bound=equipment_context(ref_at(menu,0x190));
        if (bound && picker_label(menu,session.pair.active ? "II" : "I")) picker.settle=0;
        else {
            picker_label(menu,session.notice ? session.notice : "");
            session.notice=NULL;
            picker.settle=now+500;
        }
    }
    if (pressed && candidate) {
        picker.mask = true;
        if (equipment_context(ref_at(menu, 0x190))) {
            switch_wheel(session.actor, session.equipment);
            /* Keep the candidate, redraw empty and occupied native sectors,
               and clear stale hover before the player confirms a position. */
            if (focused_picker(manager) != menu || ref_at(menu, 0x198) != candidate) return binding;
            refresh_slots(menu);
            bool (*select_sector)(Object, int) = (void *)ref_at(ref_at(menu, 0), 0x90);
            select_sector(menu, -1);
            if (session.notice) {
                picker_label(menu, session.notice);
                session.notice = NULL;
                picker.settle = now + 1800;
            } else picker.settle=picker_label(menu,session.pair.active ? "II" : "I") ? 0 : now+500;
        } else {
            picker_label(menu, "Loadout unavailable");
            picker.settle = now + 1800;
        }
    }
    return picker.mask && down ? binding : NULL;
}

static void map_picker(Object manager)
{
    Object links = ref_at(manager, 0x38d0);
    Object sample = links ? ref_at(links, 0) : NULL;
    if (!ready || !sample) {
        stock_map(manager);
        return;
    }
    const Binding *mask = NULL;
    if (take_wheel_lock()) {
        mask = picker_input(manager, sample);
        captured_binding = mask;
        captured_menu = mask ? picker.menu : NULL;
        leave_wheel_lock();
    } else if (captured_binding && held(sample, captured_binding) && focused_picker(manager) == captured_menu) {
        mask = captured_binding;
    } else captured_binding = NULL;
    if (!mask) { stock_map(manager); return; }
    /* The synchronous UI mapper reads its physical sample at links[0] and
       its mapping context at links[1]. Other input consumers keep the original
       sample, including releases, and other mapped buttons are preserved. */
    _Alignas(16) BYTE copy[0x1e0];
    memcpy(copy, sample, sizeof copy);
    Object local_links[2] = {copy, ref_at(links, 8)};
    for (unsigned i = 0; i < ARRAYSIZE(mask->code); ++i)
        if (mask->code[i] >= 0) copy[0x20+mask->code[i]] = 0;
    *(Object **)(manager+0x38d0) = local_links;
    stock_map(manager);
    *(Object *)(manager+0x38d0) = links;
}

/* Assignment closes its screen. Capture the observed native slots before
   returning, so a save/quit directly from Inventory retains that edit. */
static void edit_inventory(Object menu, size_t equipment_offset, void (*operation)(Object))
{
    if (!ready || !menu || !take_wheel_lock()) { operation(menu); return; }
    bool observed = equipment_context(ref_at(menu, equipment_offset));
    Object actor = session.actor, equipment = session.equipment;
    PageQuickSwap quick={0};
    if (observed) quick=capture_quick(&session.pair);
    LONG epoch = load_generation;
    operation(menu);
    if (observed && epoch == load_generation && stable_context(actor, equipment))
        synchronize_edit(actor,equipment,&quick);
    leave_wheel_lock();
}

static void assign_picker(Object menu)
{
    edit_inventory(menu, 0x190, stock_assign);
}

static void unassign_inventory(Object menu)
{
    edit_inventory(menu, 0x1b8, stock_unassign);
}
