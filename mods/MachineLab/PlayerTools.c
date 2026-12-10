#include "PlayerTools.h"
#include <string.h>

typedef unsigned char *Object;

static Object (*get_player)(int);
static Object *debug_settings;

/* An already-enabled game flag belongs to the game. Only undo a 0 -> 1
   transition we made, and only through a freshly resolved live object. */
static Object protected_actor, protected_health, ammo_settings;
static unsigned char protected_id[16];

static Object ref_at(const unsigned char *object, size_t offset)
{
    Object value;
    memcpy(&value, object + offset, sizeof value);
    return value;
}

bool machine_player_tools_init(unsigned char *supported_image)
{
    if (get_player) return true;
    if (!supported_image) return false;

    /* These retail paths consult the reserve-ammo flag after their weapon
       owner test and skip ammo consumption on success. The separate clip,
       stamina and crafting settings keep their ordinary game behavior. */
    static const unsigned char consume_shot[] = {
        0xe8,0x20,0x7a,0x05,0x00,0x84,0xc0,0x74,0x0d,0x48,0x8b,0x05,
        0xb5,0xe9,0x69,0x07,0x40,0x38,0x70,0x30,0x75,0x60
    };
    static const unsigned char consume_volley[] = {
        0xe8,0x88,0xaf,0x04,0x00,0x84,0xc0,0x74,0x0d,0x48,0x8b,0x05,
        0x1d,0x1f,0x69,0x07,0x40,0x38,0x68,0x30,0x75,0x61
    };
    static const unsigned char local_player[] = {0x40,0x57,0x48,0x83,0xec,0x30,0x48,0x63,0xf9};
    if (memcmp(supported_image + 0x12b981b, consume_shot, sizeof consume_shot) ||
        memcmp(supported_image + 0x12c62b3, consume_volley, sizeof consume_volley) ||
        memcmp(supported_image + 0x9164b0, local_player, sizeof local_player))
        return false;
    debug_settings = (Object *)(supported_image + 0x89581e0);
    get_player = (void *)(supported_image + 0x9164b0);
    return true;
}

MachinePlayerToolsState machine_player_tools_update(void *aloy, bool godmode, bool infinite_ammo)
{
    MachinePlayerToolsState state = {0};
    if (!get_player) return state;
    /* The enclosing update explicitly passes NULL during a world transition.
       Let the player manager finish rebuilding before resolving its entity. */
    Object player = aloy ? get_player(0) : NULL;
    Object actor = player ? ref_at(player, 0x48) : NULL;
    bool playing = actor && actor == aloy;

    Object health = actor ? ref_at(actor, 0xd0) : NULL;
    if (health && ref_at(health, 0x48) == actor && health[0x70] <= 1) {
        /* Re-instantiation on travel or loading can replace the component.
           Match the entity identity as well as the two object addresses. */
        if (protected_actor != actor || protected_health != health ||
            memcmp(protected_id, actor + 8, sizeof protected_id))
            protected_health = NULL;
        if (playing && godmode) {
            if (!health[0x70]) {
                health[0x70] = 1;
                protected_actor = actor;
                protected_health = health;
                memcpy(protected_id, actor + 8, sizeof protected_id);
            }
        } else if (protected_health) {
            health[0x70] = 0;
            protected_health = NULL;
        }
        state.god_available = playing;
        state.god_active = playing && health[0x70] != 0;
    }

    Object settings = *debug_settings;
    if (settings && settings[0x30] <= 1) {
        if (ammo_settings != settings) ammo_settings = NULL;
        if (playing && infinite_ammo) {
            if (!settings[0x30]) {
                settings[0x30] = 1;
                ammo_settings = settings;
            }
        } else if (ammo_settings) {
            settings[0x30] = 0;
            ammo_settings = NULL;
        }
        state.ammo_available = playing;
        state.ammo_active = playing && settings[0x30] != 0;
    }
    return state;
}
