#define MOD_LOG_NAME L"HFW-BetterCrafting.log"
#include "../GameBuild.h"
#include "../FloatSetting.h"
#include "../Inventory.h"
#include <limits.h>
#include <stdbool.h>
#include <MinHook.h>

enum { TOOLS = 1, AMMO = 3, CATEGORY = 0xd2, STACKABLE = 0xb1, MISSING_INGREDIENTS = 3,
       MAX_BATCHES = 64, MAX_STACKS = 64 };
typedef struct {
    float speed;
    bool fill, use_stash;
} CraftOptions;

static CraftOptions ammo, tools, workbench;
static Object game;
static float (*stock_duration)(Object component, Object item, int consecutive);
static void (*stock_hold)(Object hold, const void *value);
static int (*stock_craft)(Object component, Object item, Object context);
static BYTE (*can_craft)(Object component, Object item, Object context, void *requirements);
static Object (*find_component)(Object components, Object type);
static int (*room_for)(Object inventory, Object item);
static Object (*craft_settings)(Object item);
static int (*batch_size)(Object settings, Object actor);
static bool (*can_stash)(Object stash, Object item);
static int (*find_slot)(const InventoryMap *map, const ItemId *key);
static void (*take_ammo)(Object stash, Object stack, int quantity);
static void (*show_item)(Object hud, Object stack, Object notification, Object channel, int quantity, int held);
static const char **(*stock_item_name)(Object stack, const char **out, BYTE style, BYTE formatted);
static void (*append_string)(const char **text, const char *bytes, int length);
static __thread Object receipt_stack;

#include "WheelResult.h"

static bool pulls_ammo(CraftOptions options)
{
    return options.fill && options.use_stash;
}

/* Return addresses of the wheel start, update and HUD checks, then the
   workbench selection, row and two availability counts. */
static const int wheel_sites[] = {0x1225f4f, 0x122716e, 0x1470e43};
static const int bench_sites[] = {0x158a6ad, 0x1592903, 0x158e1a9, 0x158f8d9};

static CraftOptions read_options(const wchar_t *section)
{
    const wchar_t *file = L"BetterCrafting.ini";
    float speed = read_finite_setting(file, section, L"SpeedMultiplier", 2.0f);
    wchar_t value[32];
    /* Require an explicit On before spending ingredients on extra batches. */
    bool fill = read_setting_text(file, section, L"CraftToLimit", value, ARRAYSIZE(value)) &&
                !_wcsicmp(value, L"On");
    /* Earlier INIs have no UseStash key. Invalid explicit values disable withdrawal. */
    value[0] = 0;
    bool use_stash = _wcsicmp(section, L"Tools") &&
        (read_setting_text(file, section, L"UseStash", value, ARRAYSIZE(value))
         ? !wcscmp(value, L"1") : !value[0]);
    return (CraftOptions){speed > 0 ? speed : 2.0f, fill, use_stash};
}

static CraftOptions read_workbench(void)
{
    /* Missing defaults to On. A truncated or unrecognized value disables it. */
    wchar_t value[32] = {0};
    bool enabled = read_setting_text(L"BetterCrafting.ini", L"Workbench", L"Enabled", value, ARRAYSIZE(value))
                 ? !_wcsicmp(value, L"On") : !value[0];
    return enabled ? read_options(L"Workbench") : (CraftOptions){1.0f, false, false};
}

/* Scale the resolved time after the game applies consecutive-craft timings
   and character modifiers. The wheel reads it for both progress and completion.
   Zero completes immediately and a negative value means no recipe. */
static float duration(Object component, Object item, int consecutive)
{
    float seconds = stock_duration(component, item, consecutive);
    if (!(seconds > 0) || !item) return seconds;
    float speed;
    switch (item[CATEGORY]) {
        case AMMO: speed = ammo.speed; break;
        case TOOLS: speed = tools.speed; break;
        default: return seconds;
    }
    float scaled = seconds / speed;
    return scaled > 0 && isfinite(scaled) ? scaled : seconds;
}

/* The workbench uses menu holds. Match the PressHoldDuration resources of
   the three CraftEntity actions in group 72419. Upgrades also take 1.5 s. */
static bool workbench_binding(Object binding)
{
    if (!binding || ref_at(binding, 0) != game + 0x183e998) return false; /* MenuStringBinding */
    const BYTE *id = binding + 8;
    return !memcmp(id, "\x4e\x63\x92\x81\xf7\xb5\x4f\x81\xa8\xd7\xf6\x6c\x81\xd8\x31\xa4", 16) || /* ammo */
           !memcmp(id, "\x59\x83\x2b\xc8\x33\xbb\x4c\x24\xb8\x13\x9a\x1e\x7d\x51\x6a\xd5", 16) || /* potions */
           !memcmp(id, "\x92\x46\x1f\x3f\x4a\x77\x4a\x64\x8e\x29\x07\x8d\x77\x13\xcf\x1b", 16);   /* traps */
}

static void workbench_hold(Object hold, const void *value)
{
    stock_hold(hold, value); /* Reparse every time, including a refreshed binding. */
    int *ms = (int *)(hold + 0x58);
    if (*ms <= 0 || !workbench_binding(ref_at(hold, 0x60))) return;
    double scaled = *ms / (double)workbench.speed;
    /* Zero selects the menu's default duration. Keep a positive timer. */
    if (scaled <= INT_MAX) *ms = scaled < 1 ? 1 : (int)(scaled + 0.5);
}

/* A missing stack is normal. A mismatched or unloaded stack is unsafe for
   the game's transfer and merge routines, which dereference its resource. */
static bool lookup_stack(const InventoryMap *map, const ItemId *key, Object item, Object *stack)
{
    *stack = NULL;
    if (!map->slots) return !map->capacity && !map->used;
    if (map->capacity <= 0 || map->capacity > 65536 || (map->capacity & (map->capacity - 1)) ||
        map->used < 0 || map->used > map->capacity) return false;
    int index = find_slot(map, key);
    if (index == -1) return true;
    if (index < 0 || index >= map->capacity || !map->used) return false;
    const InventorySlot *slot = &map->slots[index];
    if (!slot->hash || memcmp(&slot->key, key, sizeof *key) || !slot->item ||
        item_resource(slot->item) != item || *(int *)(slot->item + 0x50) <= 0) return false;
    *stack = slot->item;
    return true;
}

static bool ammo_source(Object actor, Object inventory, Object stash, Object item, Object *stack)
{
    const ItemId *key = resource_key(item);
    Object held;
    return key && ref_at(stash, 0x48) == actor && ref_at(inventory, 0x48) == actor &&
           lookup_stack((const InventoryMap *)(stash + 0x58), key, item, stack) &&
           (!*stack || (!ref_at(*stack, 0x58) &&
            lookup_stack((const InventoryMap *)(inventory + 0x60), key, item, &held) && held != *stack));
}

static bool at_check(const void *caller, const int *sites, size_t count)
{
    for (size_t i = 0; i < count; ++i)
        if (caller == game + sites[i]) return true;
    return false;
}

/* Only the ingredient check can prevent starting a stash-only hold. The
   game checks capacity after ingredients, so check it here as well. */
static BYTE eligible_from(Object component, Object item, Object context, void *requirements, const void *caller)
{
    BYTE result = can_craft(component, item, context, requirements);
    if (result != MISSING_INGREDIENTS || !item || item[CATEGORY] != AMMO || !item[STACKABLE] ||
        !component || !context) return result;
    Object actor = ref_at(component, 0x48);
    bool wheel = pulls_ammo(ammo) && actor == context && at_check(caller, wheel_sites, ARRAYSIZE(wheel_sites));
    bool bench = pulls_ammo(workbench) && at_check(caller, bench_sites, ARRAYSIZE(bench_sites));
    if (!actor || (!wheel && !bench)) return result;

    CRITICAL_SECTION *access = (void *)(actor + 0x298);
    if (!TryEnterCriticalSection(access)) return result;
    Object stash = find_component(actor + 0xa0, game + 0x21e3620);
    Object inventory = find_component(actor + 0xa0, game + 0x21e41d0);
    Object stack;
    if (stash && inventory && ammo_source(actor, inventory, stash, item, &stack) && stack) {
        int room = room_for(inventory, item);
        if (room > 0 && room != INT_MAX) result = 0;
    }
    LeaveCriticalSection(access);
    return result;
}

static BYTE eligible_for_hold(Object component, Object item, Object context, void *requirements)
{
    return eligible_from(component, item, context, requirements, __builtin_return_address(0));
}

/* Called under the actor's inventory lock. A transfer can destroy its stack
   and resize both maps. Resolve the next stack only after confirming progress.
   On failure, stop this hold without spending ingredients or retrying. */
static bool withdraw_ammo(Object component, Object item, Object actor, Object inventory, int room, int *taken)
{
    Object stash = find_component(actor + 0xa0, game + 0x21e3620);
    if (!stash) return true;
    for (int i = 0; i < MAX_STACKS; ++i) {
        Object stack;
        if (!ammo_source(actor, inventory, stash, item, &stack)) return false;
        if (!stack) return true;
        int quantity = min(room, *(int *)(stack + 0x50));
        take_ammo(stash, stack, quantity);
        if (ref_at(component, 0x48) != actor ||
            find_component(actor + 0xa0, game + 0x21e41d0) != inventory ||
            find_component(actor + 0xa0, game + 0x21e3620) != stash ||
            ref_at(inventory, 0x48) != actor || ref_at(stash, 0x48) != actor) return false;
        int remaining = room_for(inventory, item);
        if (remaining != room - quantity) return false;
        *taken += quantity;
        if (!remaining) return true;
        room = remaining;
    }
    return false;
}

/* The HUD copies a temporary display name into its notification. Append to
   that string with the game's copy-on-write operation, once per receipt.
   Normal pickups, crafted batches and stash overflow use the same helper. */
static const char **name_from(Object stack, const char **out, BYTE style, BYTE formatted, const void *caller)
{
    bool receipt = caller == game + 0xf3c06d && stack && stack == receipt_stack;
    if (receipt) receipt_stack = NULL;
    const char **name = stock_item_name(stack, out, style, formatted);
    static const char suffix[] = " from stash";
    if (receipt && name == out && *name && **name)
        append_string(name, suffix, sizeof suffix - 1);
    return name;
}

static const char **item_name(Object stack, const char **out, BYTE style, BYTE formatted)
{
    return name_from(stack, out, style, formatted, __builtin_return_address(0));
}

/* Reacquire the carried stack while the actor is locked. The stash stack
   may have been merged or destroyed. Use the native ObtainedNotification
   with the amount withdrawn and the pouch count before any crafting. */
static void show_withdrawal(Object actor, Object inventory, Object item, int taken)
{
    if (!show_item || !taken) return;
    Object hud = find_component(actor + 0xa0, game + 0x21a1a80);
    if (!hud || ref_at(hud, 0) != game + 0x1927b10 || ref_at(hud, 0x48) != actor || hud[0x50]) return;
    Object settings = ref_at(hud, 0x30);
    const ItemId *key = resource_key(item);
    Object held;
    if (!settings || !ref_at(settings, 0x70) || !key ||
        !lookup_stack((const InventoryMap *)(inventory + 0x60), key, item, &held) ||
        !held || ref_at(held, 0x58) != actor || *(int *)(held + 0x50) < taken) return;
    Object previous = receipt_stack;
    receipt_stack = held;
    show_item(hud, held, ref_at(settings, 0x70), ref_at(settings, 0xb8), taken, *(int *)(held + 0x50));
    receipt_stack = previous;
}

static bool accepts_surplus(Object actor, Object item)
{
    Object stash = find_component(actor + 0xa0, game + 0x21e3620);
    return stash && can_stash(stash, item);
}

/* Only the controller checks can allow a stash-only hold. Use the original
   recipe checks before spending anything, even if the stash has since emptied. */
static bool recipe_allowed(Object component, Object item, Object actor, Object context)
{
    return can_craft(component, item, actor, NULL) == 0 &&
           (context == actor || can_craft(component, item, context, NULL) == 0);
}

static int fill_pouch(Object component, Object item, Object actor, Object context,
                      bool use_stash, int *taken)
{
    Object inventory;
    int room;
    int total = 0;
    if (item[CATEGORY] == AMMO && item[STACKABLE]) {
        CRITICAL_SECTION *access = (void *)(actor + 0x298);
        if (!TryEnterCriticalSection(access)) return 0;
        inventory = find_component(actor + 0xa0, game + 0x21e41d0);
        room = inventory && ref_at(component, 0x48) == actor && ref_at(inventory, 0x48) == actor
             ? room_for(inventory, item) : 0;
        bool ok = room > 0 && (!use_stash || room == INT_MAX ||
                              withdraw_ammo(component, item, actor, inventory, room, &total));
        *taken = total;
        if (ok) show_withdrawal(actor, inventory, item, total);
        LeaveCriticalSection(access);
        if (!ok || total == room) return total;
        if (!total && !recipe_allowed(component, item, actor, context)) return 0;
    } else {
        inventory = find_component(actor + 0xa0, game + 0x21e41d0);
        room = inventory ? room_for(inventory, item) : 0;
    }

    /* Without a withdrawal, preserve the game's first-batch overflow rules.
       After a withdrawal even the first recipe must fit the remaining space
       or have somewhere to put its surplus. */
    int batches = 0;
    int made = total;
    if (!total) {
        made = total = stock_craft(component, item, context);
        if (room == INT_MAX) return total;
        ++batches;
    }
    for (; batches < MAX_BATCHES && made > 0 && room > made; ++batches) {
        if (ref_at(component, 0x48) != actor ||
            find_component(actor + 0xa0, game + 0x21e41d0) != inventory)
            break;
        int remaining = room_for(inventory, item);
        if (remaining != room - made || !recipe_allowed(component, item, actor, context))
            break;
        Object settings = craft_settings(item);
        if (!settings) break;
        int amount = batch_size(settings, actor);
        if (amount <= 0 || amount > INT_MAX - total ||
            (amount > remaining && !accepts_surplus(actor, item)))
            break;
        room = remaining;
        made = stock_craft(component, item, context);
        if (made <= 0 || made > INT_MAX - total) break;
        total += made;
        if (made != amount) break;
    }
    return total;
}

static int craft_from(Object component, Object item, Object context, const void *caller)
{
    bool wheel = caller == game + 0x12271c0;
    if (wheel) pending_wheel.counts = (WheelCounts){0};
    /* CraftEntity passes the workbench owner as the recipe context. The
       crafting component still belongs to the player who receives the items. */
    if (item && component) {
        bool bench = caller == game + 0x15941d5 && workbench.fill &&
                     (item[CATEGORY] == AMMO || item[CATEGORY] == TOOLS);
        bool field = (wheel && ammo.fill && item[CATEGORY] == AMMO) ||
                     (caller == game + 0x157b194 && tools.fill && item[CATEGORY] == TOOLS);
        if (!bench && !field) return stock_craft(component, item, context);
        /* A missing bench owner selects the game's default recipe. The menu
           may still have admitted a stash-only hold, so check that recipe too. */
        bool refill = item[CATEGORY] == AMMO && item[STACKABLE];
        if (!context && !(bench && refill)) return stock_craft(component, item, context);
        Object actor = ref_at(component, 0x48);
        if (!actor && refill) return 0;
        if (actor && (bench || actor == context)) {
            int taken = 0;
            int total = fill_pouch(component, item, actor, context,
                                   bench ? workbench.use_stash : ammo.use_stash, &taken);
            if (wheel && wheel_labels && total > 0 && total >= taken) {
                pending_wheel.actor = actor;
                pending_wheel.item = item;
                pending_wheel.counts = (WheelCounts){total - taken, taken};
            }
            return total;
        }
    }
    return stock_craft(component, item, context);
}

static int craft(Object component, Object item, Object context)
{
    return craft_from(component, item, context, __builtin_return_address(0));
}

static bool matching_checks(Object image, const int *sites, size_t count)
{
    for (size_t i = 0; i < count; ++i) {
        Object next = image + sites[i];
        int32_t displacement;
        memcpy(&displacement, next - 4, sizeof displacement);
        if (next[-5] != 0xe8 || displacement != 0x104b590 - sites[i]) return false;
    }
    return true;
}

static bool matching_sites(Object image, bool scale, bool scale_bench, bool fill)
{
    if (scale && memcmp(image + 0x104b6e0, "\x48\x89\x5c\x24\x08\x48\x89\x74\x24\x10", 10))
        return false;
    if (scale_bench && (memcmp(image + 0x392e40, "\x40\x53\x48\x83\xec\x40\x48\x8b\x02\x48\x8b\xd9", 12) ||
                        memcmp(image + 0x3a061d, "\x49\x8b\x47\x68\x49\x89\x46\x60", 8) ||
                        memcmp(image + 0x3a06bf, "\x48\x8d\x0d\x7a\x27\xff\xff", 7)))
        return false;
    /* Smart Stash Restock can already own the transfer prologue. Check its
       stack membership call inside the function and call the public entry. */
    if ((ammo.fill || workbench.fill) &&
        (memcmp(image + 0x104b590, "\x48\x89\x5c\x24\x10\x48\x89\x74\x24\x18\x57\x41\x56", 13) ||
         memcmp(image + 0x348c40, "\x48\x89\x5c\x24\x08\x48\x89\x74\x24\x10\x48\x89\x7c\x24\x18", 15) ||
         memcmp(image + 0x120dd92, "\xe8\xf9\xf5\xff\xff\x84\xc0\x0f\x84\x9a\x01\x00\x00", 13) ||
         (ammo.fill && !matching_checks(image, wheel_sites, ARRAYSIZE(wheel_sites))) ||
         (workbench.fill && !matching_checks(image, bench_sites, ARRAYSIZE(bench_sites))))) return false;
    return !fill || (!memcmp(image + 0x104b2b0, "\x40\x53\x56\x57\x41\x57\x48\x81\xec\x88\x00\x00\x00", 13) &&
                     (!ammo.fill || !memcmp(image + 0x12271bb, "\xe8\xf0\x40\xe2\xff", 5)) &&
                     (!tools.fill || !memcmp(image + 0x157b18f, "\xe8\x1c\x01\xad\xff", 5)) &&
                     (!workbench.fill || !memcmp(image + 0x15941d0, "\xe8\xdb\x70\xab\xff", 5)));
}

/* A conflict on the display-name hook should only disable receipts. */
static bool prepare_receipts(void)
{
    if (memcmp(game + 0xf3b1b0, "\x48\x8d\x05\xc9\x68\x26\x01\xc3", 8) ||
        memcmp(game + 0xf3bfa0, "\x4d\x85\xc0\x0f\x84\xa3\x02\x00\x00\x53\x55\x41\x56\x41\x57", 15) ||
        memcmp(game + 0xf3c068, "\xe8\xe3\xd9\x2c\x00\x48\x8d\x15\x1c\xc9\xa1\x07", 12) ||
        memcmp(game + 0x1209a50, "\x48\x89\x5c\x24\x10\x48\x89\x6c\x24\x18", 10) ||
        memcmp(game + 0x108160, "\x48\x89\x5c\x24\x08\x48\x89\x74\x24\x10\x57\x48\x83\xec\x20", 15) ||
        MH_CreateHook(game + 0x1209a50, item_name, (void **)&stock_item_name) != MH_OK)
        return false;
    append_string = (void *)(game + 0x108160);
    show_item = (void *)(game + 0xf3bfa0);
    return true;
}

static void start(void)
{
    game = supported_image();
    if (!game) return;
    ammo = read_options(L"Ammo");
    tools = read_options(L"Tools");
    workbench = read_workbench();
    bool scale = ammo.speed != 1 || tools.speed != 1;
    bool scale_bench = workbench.speed != 1;
    bool fill = ammo.fill || tools.fill || workbench.fill;
    if (!scale && !scale_bench && !fill) {
        report("Stock speed and single batches selected.\r\n");
        return;
    }
    if (!matching_sites(game, scale, scale_bench, fill) || MH_Initialize() != MH_OK) {
        report("Could not initialize crafting hooks. Check for another crafting mod.\r\n");
        return;
    }
    find_component = (void *)(game + 0x8fa230);
    room_for = (void *)(game + 0x1206bb0);
    can_craft = (void *)(game + 0x104b590);
    find_slot = (void *)(game + 0x348c40);
    take_ammo = (void *)(game + 0x120dd80);
    craft_settings = (void *)(game + 0x100cf60);
    batch_size = (void *)(game + 0x123c560);
    can_stash = (void *)(game + 0x120d220);
    bool refill = pulls_ammo(ammo) || pulls_ammo(workbench);
    if ((scale && MH_CreateHook(game + 0x104b6e0, duration, (void **)&stock_duration) != MH_OK) ||
        (scale_bench && MH_CreateHook(game + 0x392e40, workbench_hold, (void **)&stock_hold) != MH_OK) ||
        (fill && MH_CreateHook(game + 0x104b2b0, craft, (void **)&stock_craft) != MH_OK) ||
        (refill && MH_CreateHook(game + 0x104b590, eligible_for_hold, (void **)&can_craft) != MH_OK)) {
        MH_Uninitialize();
        report("Could not prepare crafting hooks.\r\n");
        return;
    }
    bool receipts = refill && prepare_receipts();
    wheel_labels = ammo.fill && prepare_wheel();
    if (MH_EnableHook(MH_ALL_HOOKS) != MH_OK) {
        MH_Uninitialize();
        report("Could not install crafting hooks.\r\n");
        return;
    }
    report("Better Crafting 1.0.2 initialized.\r\n");
    if (ammo.fill) write_mod_status(wheel_labels ? "Wheel counts enabled.\r\n" :
                                                 "Wheel counts unavailable. Using stock text.\r\n", TRUE);
    if (refill) write_mod_status(receipts ? "Stash notifications enabled.\r\n" :
                                           "Stash notifications unavailable. Check for an item name mod.\r\n", TRUE);
}

__declspec(dllexport) void plugin_initialize(struct LoaderCallbacks *callbacks)
{
    if (callbacks) callbacks->on_win_main = start;
}
