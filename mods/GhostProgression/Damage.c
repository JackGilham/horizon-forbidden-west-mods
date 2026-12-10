#include "Runtime.h"
#include <MinHook.h>
#include <float.h>
#include <math.h>
#include <string.h>

/* Stock damage families from the arrow, Elite Tear and elemental coils,
   spear Damage panel, and the StealthKillDamageTypeResources array. */
static const char impact[] = "\x10\x6c\xd4\xdd\xdf\x4d\x4e\x09\x9b\x77\x5c\xaf\xc4\x03\xba\x5c";
static const char melee[] = "\x4e\xb9\xab\x2a\x12\x4f\x49\xb8\x9b\x31\x31\x1d\x81\x04\x4b\x5d";
static const char tear[] = "\xa3\x24\x6a\x38\x70\xed\x4e\xe7\x9d\x5a\x37\xe5\x17\x6a\x7a\xc9";
static const char stealth[] = "\xa7\xf3\xb6\x9b\xe7\x97\x4c\x15\x86\xbd\x5f\x16\xe6\x6d\x10\xa2";
static const char elements[][17] = {
    "\x01\x3e\xa4\x33\xd5\x33\x4b\x48\xa7\xac\x32\xb2\x98\xb1\x3a\x95",
    "\xce\x65\x23\xfd\x75\x82\x44\x88\x92\xd7\xd9\x94\x13\xb9\x57\x88",
    "\x7f\x33\x9b\xd4\x9e\x60\x41\x1e\x90\xdf\xae\xc7\x39\xea\x29\x5e",
    "\xbe\x40\x5a\x8c\x4a\xdd\x40\x30\x96\x1d\x20\x38\xcc\x6a\x36\x50",
    "\x87\xba\x67\xc3\xdb\x38\x42\x0c\x8e\x4a\xb5\x34\x0b\x7b\x25\xe3",
    "\xe9\x04\x8d\xbe\x39\x38\x4d\xef\xbe\x4f\xef\xf0\xc4\xcf\x4a\x63",
    "\x95\xb6\x20\xdd\x4e\x7d\x4b\x1d\x8a\x3d\xec\xb0\xe1\xad\x1e\x98",
    "\xa0\x31\xed\x4f\x9a\x79\x48\xb6\x9d\x98\x0d\xb8\x04\xb8\x94\x37"
};
static const char bows[][17] = {
    "\x43\x07\x17\xe0\x58\xa8\x45\x6c\xb3\x0b\x6e\xc0\x6f\xd7\x4b\x4f",
    "\x28\x5e\xb5\x84\x43\x14\x4e\xed\xbe\x4f\x96\x77\x6c\x7b\xb0\x10",
    "\x5d\x14\x51\x6f\x6c\x3c\x46\xeb\x8f\xbf\x34\x98\x1a\x15\xd7\xe1"
};

static const char tripcaster[][17] = {"\x4d\x78\xa9\xc9\x32\xb0\x44\x43\xb4\xa7\x80\xd6\xe2\x14\x44\x44"};

/* GetWeaponResource returns an EntityResource. Its inventory template owns
   the tags. Runtime InventoryItemResource has a different layout. */
static GhostObject inventory_template(GhostObject weapon)
{
    if (!weapon) return NULL;
    int count = *(int *)(weapon + 0x48);
    GhostObject *components = (GhostObject *)ghost_ref(weapon, 0x50);
    if (!components || count <= 0 || count > 256 || count > *(int *)(weapon + 0x4c)) return NULL;
    for (int i = 0; i < count; ++i) {
        GhostObject component = components[i];
        if (!component) continue;
        GhostObject (*type)(GhostObject) = *(void **)ghost_ref(component, 0);
        if (type(component) == ghost_image + 0x21e4cd0) return component;
    }
    return NULL;
}

static bool weapon_family(GhostObject inventory, const char ids[][17], size_t families)
{
    if (!inventory) return false;
    int count = *(int *)(inventory + 0xa0);
    GhostObject *tags = (GhostObject *)ghost_ref(inventory, 0xa8);
    if (!tags || count <= 0 || count > 128 || count > *(int *)(inventory + 0xa4)) return false;
    for (int i = 0; i < count; ++i)
        for (size_t j = 0; tags[i] && j < families; ++j)
            if (!memcmp(tags[i] + 8, ids[j], 16)) return true;
    return false;
}

static int attack_stat(GhostObject type, GhostObject weapon)
{
    /* Stock ancestry is at most three nodes. Test the most specific first. */
    for (int depth = 0; type && depth < 4; ++depth, type = ghost_ref(type, 0x20)) {
        const BYTE *id = type + 8;
        if (!memcmp(id, stealth, 16)) return GHOST_SILENT;
        if (!memcmp(id, melee, 16)) return GHOST_SPEAR;
        if (!memcmp(id, impact, 16)) return weapon ? GHOST_KNOCKDOWN : -1;
        if (!weapon) continue;
        if (!memcmp(id, tear, 16)) return GHOST_TEAR;
        for (size_t i = 0; i < ARRAYSIZE(elements); ++i)
            if (!memcmp(id, elements[i], 16)) return GHOST_ELEMENT;
    }
    return -1;
}

static void scale_damage(GhostObject params, int stat, int rank)
{
    if (rank <= 0) return;
    static const unsigned amount[] = {0x78, 0x80, 0x84}, severity[] = {0x88, 0x90};
    bool buildup = stat == GHOST_TEAR || stat == GHOST_ELEMENT || stat == GHOST_KNOCKDOWN;
    const unsigned *fields = buildup ? severity : amount;
    size_t count = buildup ? ARRAYSIZE(severity) : ARRAYSIZE(amount);
    if (*(float *)(params + fields[0]) == FLT_MAX) return;
    double multiplier = 1.0 + ghost_bonus(stat, rank) / 100.0;
    for (size_t i = 0; i < count; ++i) {
        float *field = (float *)(params + fields[i]);
        double scaled = *field * multiplier;
        if (*field > 0 && *field < FLT_MAX && scaled < FLT_MAX) *field = (float)scaled;
    }
}

static void process_hit(GhostObject victim, GhostObject params)
{
    if (!params || !victim || (*(unsigned *)(params + 8) & 0x42)) return;
    GhostObject link_ref = ghost_ref(params, 0x20);
    if (!link_ref) return;
    GhostObject (*context_for_link)(GhostObject) = (void *)(ghost_image + 0x9281d0);
    GhostObject context = context_for_link(link_ref - 0x20);
    if (!context) return;
    GhostObject (*entity_for_instigator)(GhostObject) = (void *)(ghost_image + 0x90eb90);
    GhostObject source = entity_for_instigator(context + 0x90);
    GhostObject player = ghost_actor();
    if (!source || !player || victim == player) return;
    if (source == player) {
        GhostObject (*weapon_for_context)(GhostObject) = (void *)(ghost_image + 0x928310);
        GhostObject weapon = weapon_for_context(context);
        int stat = attack_stat(ghost_ref(params, 0), weapon);
        if (stat >= 0) scale_damage(params, stat, ghost_player_rank(player, stat));
        int bow_rank = stat == GHOST_KNOCKDOWN ? ghost_player_rank(player, GHOST_BOW) : 0;
        int wire_rank = ghost_player_rank(player, GHOST_TRIPCASTER);
        GhostObject inventory = bow_rank || wire_rank ? inventory_template(weapon) : NULL;
        if (bow_rank && weapon_family(inventory, bows, ARRAYSIZE(bows)))
            scale_damage(params, GHOST_BOW, bow_rank);
        if (wire_rank && weapon_family(inventory, tripcaster, ARRAYSIZE(tripcaster)))
            scale_damage(params, GHOST_TRIPCASTER, wire_rank);
    } else {
        int rank = ghost_player_rank(player, GHOST_MACHINE);
        if (!rank) return;
        GhostObject (*hacker)(GhostObject) = (void *)(ghost_image + 0x10b4310);
        BYTE (*is_hacked)(GhostObject) = (void *)(ghost_image + 0x10b42e0);
        if (hacker(source) == player && is_hacked(source))
            scale_damage(params, GHOST_MACHINE, rank);
    }
}

static void (*stock_queue)(GhostObject, GhostObject, GhostObject);
static bool created;
static void queue_hit(GhostObject manager, GhostObject victim, GhostObject params)
{
    /* Only the local final queue consumes this synchronous, per-hit copy.
       Other callers retain their own unmodified parameters. */
    if (ghost_active() && __builtin_return_address(0) == ghost_image + 0xd5bf3b)
        process_hit(victim, params);
    stock_queue(manager, victim, params);
}

bool ghost_prepare_damage(void)
{
    GhostObject queue = ghost_image + 0x9046c0;
    if (memcmp(queue, "\x48\x8b\xc4\x53\x48\x83\xec\x70", 8) ||
        memcmp(ghost_image + 0xd5bf36, "\xe8\x85\x87\xba\xff", 5)) return false;
    created = MH_CreateHook(queue, (void *)queue_hit, (void **)&stock_queue) == MH_OK;
    return created && MH_QueueEnableHook(queue) == MH_OK;
}

void ghost_remove_damage(void)
{
    if (created) MH_RemoveHook(ghost_image + 0x9046c0);
}
