#include "../GameBuild.h"
#include "Preferences.h"
#include <MinHook.h>
#include <stdbool.h>

/* Steam 1.5.80.0 RTTI descriptors used by the stock wheel and weapon. */
enum {
    inventory_item_component = 0x21e3570, player_weapon_controller = 0x21e6c30,
    ammo_slots_component = 0x21f3c00, ability_component = 0x21fb4c0,
    wieldable_component = 0x2200ee0
};
struct AbilityList {
    int length, capacity;
    Object *resources;
};
static Object game;
static Object (*find_component)(Object, Object);
static Object (*local_player)(int);
static bool (*fact_is_set)(Object, Object, Object);
static struct AbilityList *(*supported_abilities)(Object);
static Object (*cached_ability_data)(Object);
static void (*stock_input)(Object, Object);
static Object (*stock_selected)(Object);
static Object (*stock_settings)(Object);
static void (*stock_update)(Object, Object);
static _Atomic bool ready;

static Object component(Object entity, int type)
{
    return entity ? find_component(entity + 0xa0, game + type) : NULL;
}

static Object player_actor(void)
{
    Object player = local_player(0);
    return player ? ref_at(player, 0x48) : NULL;
}

/* The name resource (ammo) and UI description (technique) identify the
   player's choice across weapon-specific assets and game languages. The
   native candidate, including its firing behavior, comes from this weapon. */
static ItemId resource_id(Object resource, size_t identity_offset)
{
    ItemId result = {0};
    if (resource) {
        Object identity = ref_at(resource, identity_offset);
        if (identity) memcpy(&result, identity + 8, sizeof result);
        if (!has_id(&result)) memcpy(&result, resource + 8, sizeof result);
    }
    return result;
}

static int slot_count(Object slots)
{
    if (!slots || !ref_at(slots, 0x60)) return 0;
    int count = *(int *)(slots + 0x58);
    return count > 0 && count <= max_slots ? count : 0;
}

static ItemId ammo_id(Object slots, int index)
{
    Object row = ref_at(slots, 0x60) + (size_t)index * 0x40;
    return resource_id(ref_at(row, 0x30), 0x48);
}

static BOOL usable_list(const struct AbilityList *list)
{
    return list && list->resources && list->length > 0 && list->length <= max_slots;
}

static BOOL unlocked(Object ability, Object actor)
{
    Object fact = ref_at(ability, 0x28);
    if (!fact) return TRUE;
    Object manager = ref_at(game, 0x897a600);
    return actor && manager && fact_is_set(manager, actor + 8, fact);
}

static Object matching_ability(const struct AbilityList *list, const ItemId *wanted, Object actor)
{
    if (!usable_list(list)) return NULL;
    for (int i = 0; i < list->length; ++i) {
        Object candidate = list->resources[i];
        ItemId id = resource_id(candidate, 0x20);
        if (candidate && !memcmp(&id, wanted, sizeof id) && unlocked(candidate, actor))
            return candidate;
    }
    return NULL;
}

struct WheelSlot {
    Object weapon, item, slots;
    int index;
    ItemId ammo;
};

static BOOL hovered_slot(Object controller, struct WheelSlot *hover)
{
    int weapon_index = *(int *)(controller + 0x8c);
    int ammo_index = *(int *)(controller + 0x90);
    Object weapons = ref_at(controller, 0xc0);
    if (!weapons || weapon_index < 0 || weapon_index >= *(int *)(controller + 0xb8) ||
        ammo_index < 0)
        return FALSE;
    Object weapon = ((Object *)weapons)[weapon_index];
    Object inventory = component(weapon, inventory_item_component);
    Object item = inventory ? ref_at(inventory, 0x50) : NULL;
    if (!item || ref_at(controller, 0x48) != ref_at(item, 0x58)) return FALSE;
    Object slots = component(weapon, ammo_slots_component);
    int count = slot_count(slots);
    if (!count) return FALSE;
    /* Stock displays and commits the last slot when a shorter wheel segment
       has fewer ammo choices than the radial position (0x1470204). */
    if (ammo_index >= count) ammo_index = count - 1;
    *hover = (struct WheelSlot){weapon, item, slots, ammo_index, ammo_id(slots, ammo_index)};
    return has_id(&hover->ammo);
}

/* All engine pointers here are borrowed for one synchronous stock input
   handler. No object pointers are retained across frames or save loads. */
struct Input {
    Object controller, stock_before, visible_before, live, pending_before;
    ItemId previous_technique;
    struct WheelSlot hover;
    const struct AbilityList *list;
    BOOL passed_weapon_check;
};
static _Thread_local struct Input *input;

static Object wheel_selection(Object item, Object original, BOOL editing)
{
    if (!item || (!editing && !any_preferences()) || !item_resource(item))
        return original;
    Object actor = player_actor();
    if (!actor || ref_at(item, 0x58) != actor) return original;
    Object controller = editing ? input->controller : component(actor, player_weapon_controller);
    struct WheelSlot hover;
    if (!controller || !hovered_slot(controller, &hover) || hover.item != item) return original;
    ItemId wanted;
    BOOL saved = preference_for(&hover.ammo, &wanted);
    if (!editing) {
        ItemId current = resource_id(original, 0x20);
        if (!saved || !memcmp(&current, &wanted, sizeof current)) return original;
    }
    const struct AbilityList *list = supported_abilities(item);
    Object visible = saved ? matching_ability(list, &wanted, actor) : NULL;
    if (!visible) visible = original;
    if (editing && usable_list(list)) {
        input->hover = hover;
        input->list = list;
        input->stock_before = original;
        input->previous_technique = resource_id(original, 0x20);
        input->visible_before = visible;
        input->live = component(ref_at(item, 0x88), ability_component);
        input->pending_before = input->live ? ref_at(input->live, 0x50) : NULL;
    }
    return visible;
}

static __attribute__((noinline)) Object get_selected(Object item)
{
    Object original = stock_selected(item);
    if (!ready) return original;
    const void *caller = __builtin_return_address(0);
    if (input && caller == game + 0x1227601) return wheel_selection(item, original, TRUE);
    if (caller == game + 0x14724bd) return wheel_selection(item, original, FALSE);
    return original;
}

static __attribute__((noinline)) Object get_settings(Object definition)
{
    Object settings = stock_settings(definition);
    /* This call at 0x1227ca9 is exclusive to a changed, unlocked choice.
       It follows the InventoryWeaponResource type check and supplies the
       exact list that stock checks before writing the pending selection. */
    if (input && settings && __builtin_return_address(0) == game + 0x1227cae &&
        (const void *)(settings + 0x28) == input->list)
        input->passed_weapon_check = TRUE;
    return settings;
}

static void finish_selection(const struct Input *frame)
{
    if (!frame->passed_weapon_check) return;
    /* Stock has delivered its change message. Reacquire from the controller
       in case a recipient changed the wheel or replaced the weapon. */
    struct WheelSlot hover;
    if (!hovered_slot(frame->controller, &hover) || hover.weapon != frame->hover.weapon ||
        hover.item != frame->hover.item || memcmp(&hover.ammo, &frame->hover.ammo, sizeof hover.ammo) ||
        !item_resource(hover.item)) return;
    const struct AbilityList *list = supported_abilities(hover.item);
    if (!usable_list(list) || list != frame->list) return;
    Object chosen = stock_selected(hover.item);
    if (!chosen || chosen == frame->visible_before) return;
    /* Verify the actual post-write value is one of this weapon's resources. */
    BOOL supported = FALSE, pending_valid = !frame->pending_before, stock_valid = !frame->stock_before;
    for (int i = 0; i < list->length; ++i) {
        Object entry = list->resources[i];
        if (entry == chosen) supported = TRUE;
        if (entry == frame->pending_before) pending_valid = TRUE;
        if (entry == frame->stock_before) stock_valid = TRUE;
    }
    if (!supported) return;
    struct Selection edit;
    edit.ammo = hover.ammo;
    edit.technique = resource_id(chosen, 0x20);
    edit.previous_technique = frame->previous_technique;
    edit.sibling_count = slot_count(hover.slots);
    for (int i = 0; i < edit.sibling_count; ++i)
        edit.siblings[i] = ammo_id(hover.slots, i);

    /* Browsing or editing another arrow must not leave that technique
       queued on the equipped arrow when the wheel closes or is cancelled. */
    Object entity = ref_at(hover.item, 0x88);
    if ((entity && entity != hover.weapon) || hover.index != *(int *)(hover.slots + 0x50)) {
        if (entity && frame->live && pending_valid && component(entity, ability_component) == frame->live)
            *(Object *)(frame->live + 0x50) = frame->pending_before;
        else if (!entity && !frame->live && stock_valid) {
            Object cached = cached_ability_data(hover.item);
            if (cached) *(Object *)(cached + 0x20) = frame->stock_before;
        }
    }
    remember_selection(&edit);
}

static void handle_input(Object controller, Object controls)
{
    struct Input frame = {.controller = controller};
    struct Input *previous = input;
    input = &frame;
    stock_input(controller, controls);
    input = previous;
    if (ready) finish_selection(&frame);
}

static void apply_to_equipped(Object ability)
{
    if (!any_preferences()) return;
    Object weapon = ref_at(ability, 0x48);
    Object wieldable = component(weapon, wieldable_component);
    Object actor = wieldable ? ref_at(wieldable, 0xb8) : NULL;
    if (!actor || actor != player_actor()) return;
    Object slots = component(weapon, ammo_slots_component);
    int count = slot_count(slots);
    if (!count) return;
    int index = *(int *)(slots + 0x50); /* accepted ammo, including quick swap */
    if (index < 0 || index >= count) return;
    ItemId ammo = ammo_id(slots, index), wanted;
    if (!preference_for(&ammo, &wanted)) return;

    Object active = ref_at(ability, 0x58);
    Object active_resource = active ? ref_at(active, 0x30) : NULL;
    Object pending = ref_at(ability, 0x50);
    ItemId current = resource_id(pending ? pending : active_resource, 0x20);
    if (!memcmp(&current, &wanted, sizeof current)) return;
    Object settings = ref_at(ability, 0x30);
    Object target = settings ? matching_ability((const void *)(settings + 0x28), &wanted, actor) : NULL;
    if (!target) return;
    /* The native update waits for an in-flight technique to finish, handles
       skill resets and creates the correct weapon-specific ability instance. */
    *(Object *)(ability + 0x50) = active_resource == target ? NULL : target;
}

static void update_weapon(Object ability, Object message)
{
    if (ready) apply_to_equipped(ability);
    stock_update(ability, message);
}

static BOOL install(void)
{
    struct Hook { size_t rva; BYTE head[5]; LPVOID replacement; LPVOID *original; };
    const struct Hook hooks[] = {
        {0x1227340, {0x40,0x55,0x53,0x56,0x57}, (LPVOID)handle_input, (LPVOID *)&stock_input},
        {0x12e3620, {0x48,0x83,0xec,0x28,0x48}, (LPVOID)get_selected, (LPVOID *)&stock_selected},
        {0x12e8fe0, {0x48,0x89,0x5c,0x24,0x08}, (LPVOID)get_settings, (LPVOID *)&stock_settings},
        {0x12e3790, {0x48,0x89,0x5c,0x24,0x10}, (LPVOID)update_weapon, (LPVOID *)&stock_update}
    };
    for (size_t i = 0; i < ARRAYSIZE(hooks); ++i)
        if (memcmp(game + hooks[i].rva, hooks[i].head, sizeof hooks[i].head)) return FALSE;
    if (memcmp(game + 0x12275fc, "\xe8\x1f\xc0\x0b\x00", 5) ||
        memcmp(game + 0x14724b8, "\xe8\x63\x11\xe7\xff", 5) ||
        memcmp(game + 0x1227ca9, "\xe8\x32\x13\x0c\x00", 5) ||
        memcmp(game + 0x1227d11, "\x48\x89\x78\x50", 4) ||
        memcmp(game + 0x1227d2c, "\x48\x89\x78\x20", 4)) return FALSE;
    MH_STATUS status = MH_Initialize();
    if (status != MH_OK && status != MH_ERROR_ALREADY_INITIALIZED) return FALSE;
    size_t created = 0;
    for (; created < ARRAYSIZE(hooks); ++created)
        if (MH_CreateHook(game + hooks[created].rva, hooks[created].replacement,
                          hooks[created].original) != MH_OK) break;
    if (created == ARRAYSIZE(hooks)) {
        size_t queued = 0;
        for (; queued < created; ++queued)
            if (MH_QueueEnableHook(game + hooks[queued].rva) != MH_OK) break;
        if (queued == created && MH_ApplyQueued() == MH_OK) return TRUE;
    }
    while (created) MH_RemoveHook(game + hooks[--created].rva);
    return FALSE;
}

static void start(void)
{
    if (ready || !(game = supported_image())) return;
    find_component = (void *)(game + 0x8fa230);
    local_player = (void *)(game + 0x9164b0);
    fact_is_set = (void *)(game + 0x345df0);
    supported_abilities = (void *)(game + 0x12e3740);
    cached_ability_data = (void *)(game + 0x12e90b0);
    if (!install()) return;
    open_preferences();
    ready = true;
}

__declspec(dllexport) void plugin_initialize(struct LoaderCallbacks *callbacks)
{
    if (callbacks) callbacks->on_win_main = start;
}
