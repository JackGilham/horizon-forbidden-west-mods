#include "Runtime.h"
#include <MinHook.h>
#include <math.h>
#include <string.h>

static float (*stock_stat)(GhostObject, GhostObject, float);
static void (*stock_changed)(GhostObject, BYTE, GhostObject, BYTE, GhostObject);
static bool stat_hook, health_hook;

static GhostObject combat_settings(void)
{
    GhostObject root = ghost_ref(ghost_image, 0x8983150);
    GhostObject rules = root ? ghost_ref(root, 0x50) : NULL;
    return rules ? ghost_ref(rules, 0x68) : NULL;
}

static GhostObject identifier(GhostObject settings, int stat)
{
    GhostObject id = ghost_ref(settings, ghost_options[stat].settings_offset);
    if (id && stat == GHOST_STAMINA_REGEN) return ghost_ref(id, 0x28);
    return id;
}

static float modified_stat(GhostObject combat, GhostObject id, float base)
{
    float value = stock_stat(combat, id, base);
    if (!ghost_active() || !combat || !id || !(base > 0) || !isfinite(value)) return value;
    GhostObject settings = combat_settings();
    if (!settings) return value;
    for (int i = 0; i < GHOST_STAT_COUNT; ++i) {
        if (!ghost_options[i].settings_offset || id != identifier(settings, i)) continue;
        int rank = ghost_player_rank(ghost_ref(combat, 0x48), i);
        if (!rank) break;
        double bonus = ghost_bonus(i, rank);
        return i == GHOST_HEALTH ? value + (float)bonus : value + (float)(base * bonus / 100.0);
    }
    return value;
}

static float base_health(GhostObject destructibility)
{
    float (*get)(GhostObject) = (void *)(ghost_image + 0x935680);
    return get(destructibility);
}

/* The health update inlines the otherwise shared stat getter. Its original
   handler owns the fill policy, damage caps, health bar and notifications. */
static void character_changed(GhostObject manager, BYTE kind, GhostObject id, BYTE fill, GhostObject amount)
{
    if (ghost_active() && kind == 0x0b && manager && amount) {
        GhostObject actor = ghost_ref(manager, 0x28);
        int rank = ghost_player_rank(actor, GHOST_HEALTH);
        GhostObject health = rank ? ghost_ref(actor, 0xd0) : NULL;
        if (health && ghost_ref(health, 0x30)) {
            float base = base_health(health);
            float total = (base + *(float *)(amount + 0x38)) * *(float *)(amount + 0x34);
            _Alignas(16) BYTE adjusted[0x3c];
            memcpy(adjusted, amount, sizeof adjusted);
            *(float *)(adjusted + 0x34) = 1.0f;
            *(float *)(adjusted + 0x38) = total - base + (float)ghost_bonus(GHOST_HEALTH, rank);
            stock_changed(manager, kind, id, fill, adjusted);
            return;
        }
    }
    stock_changed(manager, kind, id, fill, amount);
}

bool ghost_refresh_stat(GhostObject actor, int stat)
{
    if (stat != GHOST_HEALTH && stat != GHOST_CONCENTRATION && stat != GHOST_CONCENTRATION_REGEN &&
        stat != GHOST_MEDICINE) return true;
    GhostObject settings = combat_settings();
    GhostObject combat = ghost_component(actor, 0x2179e50);
    GhostObject id = settings ? identifier(settings, stat) : NULL;
    if (!id || !combat) return false;
    if (stat == GHOST_HEALTH) {
        GhostObject health = ghost_ref(actor, 0xd0);
        GhostObject definition = health ? ghost_ref(health, 0x30) : NULL;
        if (!definition) return false;
        float current_max = *(float *)(definition + 0x24) + *(float *)(health + 0x84);
        float desired = stock_stat(combat, id, base_health(health)) + (float)ghost_bonus(stat, ghost_player_rank(actor, stat));
        if (!(current_max > 0 && desired > 0) || !isfinite(desired) || !isfinite(current_max)) return false;
        float delta = desired - current_max;
        if (fabsf(delta) < 0.001f) return true;
        void (*adjust)(GhostObject, float, BYTE) = (void *)(ghost_image + (delta > 0 ? 0x935800 : 0x935910));
        adjust(health, fabsf(delta), 2); /* KeepFraction */
    } else {
        bool medicine = stat == GHOST_MEDICINE;
        GhostObject meter = ghost_component(actor, medicine ? 0x21c3510 : 0x2196cd0);
        if (!meter || !ghost_ref(meter, 0x30) || (!medicine && !(*(float *)(meter + 0x58) > 0))) return false;
        _Alignas(16) BYTE changed[0x28] = {0};
        *(GhostObject *)changed = ghost_image + 0x1913470;
        changed[0x10] = medicine ? 0x0f : (stat == GHOST_CONCENTRATION ? 0x12 : 0x13);
        *(GhostObject *)(changed + 0x18) = id;
        changed[0x20] = 2;
        void (*refresh)(GhostObject, GhostObject) = (void *)(ghost_image + (medicine ? 0x10adc80 : 0xee2d00));
        refresh(meter, changed);
    }
    return true;
}

bool ghost_prepare_effects(void)
{
    GhostObject stat = ghost_image + 0xe75660, health = ghost_image + 0xe74520;
    if (memcmp(stat, "\x48\x89\x5c\x24\x10\x57\x48\x83\xec\x30", 10) ||
        memcmp(health, "\x48\x89\x5c\x24\x08\x48\x89\x6c\x24\x10", 10)) return false;
    stat_hook = MH_CreateHook(stat, (void *)modified_stat, (void **)&stock_stat) == MH_OK;
    health_hook = stat_hook && MH_CreateHook(health, (void *)character_changed, (void **)&stock_changed) == MH_OK;
    return health_hook && MH_QueueEnableHook(stat) == MH_OK && MH_QueueEnableHook(health) == MH_OK;
}

void ghost_remove_effects(void)
{
    if (health_hook) MH_RemoveHook(ghost_image + 0xe74520);
    if (stat_hook) MH_RemoveHook(ghost_image + 0xe75660);
}
