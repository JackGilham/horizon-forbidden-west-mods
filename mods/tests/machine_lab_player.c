/* Exercise the native player ownership checks with distinct actors and health components. */
#include "../MachineLab/PlayerTools.c"
#include <assert.h>
#include <stdio.h>

static unsigned char player[128], aloy[400], other[400], health[256], other_health[256], settings[100];
static Object active_player;

static Object resolve_player(int index)
{
    assert(index == 0);
    return active_player;
}

static void set_ref(Object object, size_t offset, Object value)
{
    memcpy(object + offset, &value, sizeof value);
}

int main(void)
{
    assert(!machine_player_tools_init(NULL));
    assert(!machine_player_tools_update(NULL, true, true).god_available);
    Object settings_ref = settings;
    debug_settings = &settings_ref;
    get_player = resolve_player;
    active_player = player;
    set_ref(player, 0x48, aloy);
    set_ref(aloy, 0xd0, health);
    set_ref(other, 0xd0, other_health);
    set_ref(health, 0x48, aloy);
    set_ref(other_health, 0x48, other);
    health[0x71] = 0x55;
    settings[0x28] = 0x33;

    MachinePlayerToolsState state = machine_player_tools_update(aloy, true, true);
    assert(state.god_available && state.god_active && state.ammo_available && state.ammo_active);
    assert(health[0x70] && !other_health[0x70] && settings[0x30]);
    assert(health[0x71] == 0x55 && settings[0x28] == 0x33);
    state = machine_player_tools_update(other, true, true);
    assert(!state.god_active && !state.ammo_active && !health[0x70] && !other_health[0x70] && !settings[0x30]);

    health[0x70] = settings[0x30] = 1;
    machine_player_tools_update(aloy, true, true);
    state = machine_player_tools_update(aloy, false, false);
    assert(state.god_active && state.ammo_active);

    health[0x70] = settings[0x30] = 0;
    machine_player_tools_update(aloy, true, true);
    active_player = NULL;
    state = machine_player_tools_update(NULL, true, true);
    assert(!state.god_available && !state.ammo_available && !settings[0x30]);
    active_player = player;
    state = machine_player_tools_update(aloy, false, false);
    assert(!state.god_active && !state.ammo_active && !health[0x70]);

    set_ref(player, 0x48, other);
    state = machine_player_tools_update(other, true, false);
    assert(state.god_active && !state.ammo_active && other_health[0x70]);
    assert(!machine_player_tools_update(other, false, false).god_active && !other_health[0x70]);
    set_ref(other_health, 0x48, aloy);
    state = machine_player_tools_update(other, true, true);
    assert(!state.god_available && !other_health[0x70] && state.ammo_active);
    puts("Machine Lab player controls passed ownership, independent toggles, existing flags and world changes.");
    return 0;
}
