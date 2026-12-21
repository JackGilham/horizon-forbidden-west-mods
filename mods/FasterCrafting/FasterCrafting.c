#define MOD_LOG_NAME L"HFW-FasterCrafting.log"
#include "../GameBuild.h"
#include "../FloatSetting.h"
#include "../Inventory.h"
#include <limits.h>
#include <stdbool.h>
#include <MinHook.h>

enum { TOOLS = 1, AMMO = 3, CATEGORY = 0xd2, MAX_BATCHES = 64 };
typedef struct {
    float speed;
    bool fill;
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

static CraftOptions read_options(const wchar_t *section)
{
    const wchar_t *file = L"FasterCrafting.ini";
    float speed = read_finite_setting(file, section, L"SpeedMultiplier", 2.0f);
    wchar_t value[32];
    /* Require an explicit On before spending ingredients on extra batches. */
    bool fill = read_setting_text(file, section, L"CraftToLimit", value, ARRAYSIZE(value)) &&
                !_wcsicmp(value, L"On");
    return (CraftOptions){speed > 0 ? speed : 2.0f, fill};
}

static CraftOptions read_workbench(void)
{
    /* Missing defaults to On. A truncated or unrecognized value disables it. */
    wchar_t value[32] = {0};
    bool enabled = read_setting_text(L"FasterCrafting.ini", L"Workbench", L"Enabled", value, ARRAYSIZE(value))
                 ? !_wcsicmp(value, L"On") : !value[0];
    return enabled ? read_options(L"Workbench") : (CraftOptions){1.0f, false};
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

static bool accepts_surplus(Object actor, Object item)
{
    Object stash = find_component(actor + 0xa0, game + 0x21e3620);
    return stash && can_stash(stash, item);
}

/* The controller has already authorized the first batch. Each stock call
   charges one recipe and splits the result between inventory and stash.
   Its return value includes accepted overflow, so check actual room as well. */
static int fill_pouch(Object component, Object item, Object actor, Object context)
{
    Object inventory = find_component(actor + 0xa0, game + 0x21e41d0);
    int room = inventory ? room_for(inventory, item) : 0;
    int made = stock_craft(component, item, context);
    int total = made;
    if (room == INT_MAX) return total; /* No capacity handler answered. */

    for (int batches = 1; batches < MAX_BATCHES && made > 0 && room > made; ++batches) {
        if (ref_at(component, 0x48) != actor ||
            find_component(actor + 0xa0, game + 0x21e41d0) != inventory)
            break;
        int remaining = room_for(inventory, item);
        /* The menu checks player eligibility. Also check the recipe actually
           charged when the workbench supplies a separate context. */
        if (remaining != room - made || can_craft(component, item, actor, NULL) != 0 ||
            (context != actor && can_craft(component, item, context, NULL) != 0))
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
    /* CraftEntity passes the workbench owner as the recipe context. The
       crafting component still belongs to the player who receives the items. */
    if (item && component && context) {
        bool bench = caller == game + 0x15941d5 && workbench.fill &&
                     (item[CATEGORY] == AMMO || item[CATEGORY] == TOOLS);
        bool field = (caller == game + 0x12271c0 && ammo.fill && item[CATEGORY] == AMMO) ||
                     (caller == game + 0x157b194 && tools.fill && item[CATEGORY] == TOOLS);
        if (!bench && !field) return stock_craft(component, item, context);
        Object actor = ref_at(component, 0x48);
        if (actor && (bench || actor == context))
            return fill_pouch(component, item, actor, context);
    }
    return stock_craft(component, item, context);
}

static int craft(Object component, Object item, Object context)
{
    return craft_from(component, item, context, __builtin_return_address(0));
}

static bool matching_sites(Object image, bool scale, bool scale_bench, bool fill)
{
    if (scale && memcmp(image + 0x104b6e0, "\x48\x89\x5c\x24\x08\x48\x89\x74\x24\x10", 10))
        return false;
    if (scale_bench && (memcmp(image + 0x392e40, "\x40\x53\x48\x83\xec\x40\x48\x8b\x02\x48\x8b\xd9", 12) ||
                        memcmp(image + 0x3a061d, "\x49\x8b\x47\x68\x49\x89\x46\x60", 8) ||
                        memcmp(image + 0x3a06bf, "\x48\x8d\x0d\x7a\x27\xff\xff", 7)))
        return false;
    return !fill || (!memcmp(image + 0x104b2b0, "\x40\x53\x56\x57\x41\x57\x48\x81\xec\x88\x00\x00\x00", 13) &&
                     (!ammo.fill || !memcmp(image + 0x12271bb, "\xe8\xf0\x40\xe2\xff", 5)) &&
                     (!tools.fill || !memcmp(image + 0x157b18f, "\xe8\x1c\x01\xad\xff", 5)) &&
                     (!workbench.fill || !memcmp(image + 0x15941d0, "\xe8\xdb\x70\xab\xff", 5)));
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
    craft_settings = (void *)(game + 0x100cf60);
    batch_size = (void *)(game + 0x123c560);
    can_stash = (void *)(game + 0x120d220);
    if ((scale && MH_CreateHook(game + 0x104b6e0, duration, (void **)&stock_duration) != MH_OK) ||
        (scale_bench && MH_CreateHook(game + 0x392e40, workbench_hold, (void **)&stock_hold) != MH_OK) ||
        (fill && MH_CreateHook(game + 0x104b2b0, craft, (void **)&stock_craft) != MH_OK) ||
        MH_EnableHook(MH_ALL_HOOKS) != MH_OK) {
        MH_Uninitialize();
        report("Could not install crafting hooks.\r\n");
        return;
    }
    report("Faster Crafting initialized.\r\n");
}

__declspec(dllexport) void plugin_initialize(struct LoaderCallbacks *callbacks)
{
    if (callbacks) callbacks->on_win_main = start;
}
