#define MOD_LOG_NAME L"MachineLab.log"
#include "../GameBuild.h"
#include "Panel.h"
#include "PlayerTools.h"
#include "Spawning.h"
#include <MinHook.h>
#include <stdio.h>

static SRWLOCK lock = SRWLOCK_INIT;
static LabView view;
static LabRequest request;
static BYTE *image, *last_actor;
static BYTE last_id[16];
static BYTE *(*local_player)(int);
static void (*stock_update_tail)(BYTE *);
static bool spawn_ready, tools_ready, held;
static unsigned settings_generation;
static unsigned world_revision;

void lab_view(LabView *output)
{
    AcquireSRWLockShared(&lock);
    *output = view;
    ReleaseSRWLockShared(&lock);
}

void lab_set_tool(bool godmode, bool enabled)
{
    AcquireSRWLockExclusive(&lock);
    if (view.in_world && (godmode ? view.god_available : view.ammo_available)) {
        if (godmode) view.want_god = enabled;
        else view.want_ammo = enabled;
        ++settings_generation;
        view.tools_pending = true;
    }
    ReleaseSRWLockExclusive(&lock);
}

bool lab_action(LabRequest command)
{
    AcquireSRWLockExclusive(&lock);
    bool accepted = view.in_world && view.epoch == command.epoch && !view.pending &&
        ((command.action == LAB_REMOVE && view.can_remove) ||
         (command.action == LAB_SPAWN && view.can_spawn && command.setup && command.root && command.name &&
          (!lab_changes(&command.build) || view.can_build) && (!command.build.ride || view.can_ride) &&
          (!has_donors(&command.build) || view.can_swap)) ||
         (command.action == LAB_MATERIAL && view.can_material && command.material &&
          command.quantity > 0 && command.quantity <= LAB_QUANTITY_LIMIT));
    if (accepted) {
        request = command;
        view.pending = true;
    }
    ReleaseSRWLockExclusive(&lock);
    return accepted;
}

static void log_event(const char *event)
{
    SYSTEMTIME now;
    char line[640];
    GetSystemTime(&now);
    snprintf(line, sizeof line, "%02u:%02u:%02u.%03uZ %s\r\n",
             now.wHour, now.wMinute, now.wSecond, now.wMilliseconds, event);
    write_mod_status(line, TRUE);
}

static void tick(BYTE *module)
{
    BYTE *player = *(int *)(module + 0x4b4) ? NULL : local_player(0);
    BYTE *actor = player ? *(BYTE **)(player + 0x48) : NULL;
    bool changed = actor != last_actor || (actor && memcmp(actor + 8, last_id, 16));
    if (changed) {
        last_actor = actor;
        if (actor) memcpy(last_id, actor + 8, 16);
        if (spawn_ready) ml_spawn_tick(NULL);
    }
    if (spawn_ready) {
        if (actor || !changed) ml_spawn_tick(actor);
        unsigned revision = ml_spawn_world_revision();
        if (revision != world_revision) changed = true;
        world_revision = revision;
    }
    AcquireSRWLockExclusive(&lock);
    if (changed) {
        ++view.epoch;
        view.pending = false;
    }
    view.in_world = actor != NULL;
    bool run = view.pending && actor && request.epoch == view.epoch;
    bool god = view.want_god, ammo = view.want_ammo;
    unsigned generation = settings_generation;
    // No new command is accepted before completion on this update.
    ReleaseSRWLockExclusive(&lock);

    if (run && spawn_ready) {
        if (request.action == LAB_SPAWN) {
            int changes = lab_changes(&request.build);
            bool accepted = changes || request.build.ride ? ml_build_request(request.setup, request.root, request.build) :
                                      ml_spawn_request(request.setup, request.root);
            char text[384];
            snprintf(text, sizeof text, "%s: %s | %d part changes%s", accepted ? "Requested spawn" : "Spawn declined",
                     request.name, changes, request.build.ride ? " | Mount requested" : "");
            log_event(text);
        } else if (request.action == LAB_MATERIAL) {
            bool accepted = ml_material_request(request.material, request.quantity);
            char text[384];
            snprintf(text, sizeof text, "%s %d x %s", accepted ? "Requested" : "Declined",
                     request.quantity, request.material->name);
            log_event(text);
        } else if (request.action == LAB_REMOVE) {
            log_event(ml_remove_last() ? "Requested removal of last lab spawn." : "No lab spawn available to remove.");
        }
    }
    MachinePlayerToolsState tools = {0};
    if (tools_ready) tools = machine_player_tools_update(actor, god, ammo);
    static bool last_god, last_ammo;
    if (last_god != tools.god_active || last_ammo != tools.ammo_active) {
        char message[96];
        snprintf(message, sizeof message, "Player controls | Godmode %s | Infinite ammo %s",
                 tools.god_active ? "on" : "off", tools.ammo_active ? "on" : "off");
        log_event(message);
        last_god = tools.god_active;
        last_ammo = tools.ammo_active;
    }
    const char *status = spawn_ready ? ml_spawn_status() : "Spawn service unavailable on this build.";
    static char old_status[480];
    bool status_changed = status && strcmp(old_status, status);
    if (status_changed) {
        snprintf(old_status, sizeof old_status, "%s", status);
        log_event(old_status);
    }
    char combat_summary[180];
    if (spawn_ready && ml_combat_report(combat_summary,sizeof combat_summary)) log_event(combat_summary);
    bool ready = spawn_ready && actor && ml_spawn_available();
    bool remove = ready && ml_spawn_can_remove();
    AcquireSRWLockExclusive(&lock);
    if (run) view.pending = false;
    view.can_spawn = ready;
    view.can_build = spawn_ready && ml_build_supported();
    view.can_swap = spawn_ready && ml_swap_supported();
    view.can_fire = spawn_ready && ml_fire_supported();
    view.can_tear = spawn_ready && ml_tear_supported();
    view.can_ride = spawn_ready && ml_riding_supported();
    view.can_material = ready && ml_material_supported();
    view.can_remove = remove;
    view.god_available = tools.god_available;
    view.ammo_available = tools.ammo_available;
    view.god_active = tools.god_active;
    view.ammo_active = tools.ammo_active;
    if (actor && generation == settings_generation) view.tools_pending = false;
    if (status_changed) {
        int count = (int)min(strlen(old_status), ARRAYSIZE(view.status) - 1);
        int written = MultiByteToWideChar(CP_UTF8, 0, old_status, count, view.status, ARRAYSIZE(view.status)-1);
        view.status[written] = 0;
    }
    ReleaseSRWLockExclusive(&lock);

    bool down = (GetAsyncKeyState(VK_F6) & 0x8000) != 0;
    if (down && !held) {
        HWND window = GetForegroundWindow();
        DWORD pid = 0;
        GetWindowThreadProcessId(window, &pid);
        if (pid == GetCurrentProcessId() && !GetWindow(window, GW_OWNER)) {
            AcquireSRWLockExclusive(&lock);
            view.custom_installed = GetModuleHandleW(L"PurgewaterSnapmaw.dll") != NULL;
            ReleaseSRWLockExclusive(&lock);
            lab_toggle(window);
        }
    }
    held = down;
}

static void __attribute__((noinline)) after_update_tail(BYTE *module)
{
    stock_update_tail(module);
    if (__builtin_return_address(0) == image + 0xd64f91) tick(module);
}

static void start(void)
{
    image = supported_image();
    if (!image) return;
    // Sole direct caller is the tail of the module's gameplay update. The
    // shopping list hooks the enclosing function and keeps this call intact.
    if (memcmp(image + 0xd64f89, "\x48\x8b\xcd\xe8\x4f\x93\x00\x00", 8) ||
        memcmp(image + 0xd6e2e0, "\x40\x53\x55\x56\x57\x48\x83\xec\x48", 9) ||
        memcmp(image + 0x9164b0, "\x40\x57\x48\x83\xec\x30\x48\x63\xf9", 9)) {
        report("Machine Lab: gameplay update differs from the supported build.\r\n");
        return;
    }
    MH_STATUS init = MH_Initialize();
    if (init != MH_OK && init != MH_ERROR_ALREADY_INITIALIZED) {
        report("Machine Lab: gameplay callback initialization failed.\r\n"); return;
    }
    local_player = (void *)(image + 0x9164b0);
    BYTE *target = image + 0xd6e2e0;
    if (MH_CreateHook(target, (void *)after_update_tail, (void **)&stock_update_tail) != MH_OK) {
        report("Machine Lab: gameplay callback unavailable.\r\n"); return;
    }
    if (MH_EnableHook(target) != MH_OK) {
        MH_RemoveHook(target);
        report("Machine Lab: gameplay callback unavailable.\r\n"); return;
    }
    ml_weapon_log(log_event);
    spawn_ready = ml_spawn_init(image);
    tools_ready = machine_player_tools_init(image);
    report("Machine Lab 0.5.1 | F6 opens the lab. F2 edits parts. F5 swaps components. F3 opens saved builds.\r\n");
    if (!spawn_ready) log_event("Machine streaming callbacks unavailable on this installation.");
    else if (!ml_build_supported()) log_event("Part controls unavailable on this installation.");
    else if (!ml_swap_supported()) log_event("Component replacement checks did not match this installation.");
    if (spawn_ready && !ml_fire_supported()) log_event("Donor fire unavailable. Weapon checks did not match.");
    if (spawn_ready && !ml_tear_supported()) log_event("Donor drops unavailable. Tear graph hooks inactive.");
    if (spawn_ready && !ml_material_supported()) log_event("Material inventory checks did not match this installation.");
    if (!tools_ready) log_event("Player control checks did not match this installation.");
}

__declspec(dllexport) void plugin_initialize(struct LoaderCallbacks *callbacks)
{
    if (callbacks) callbacks->on_win_main = start;
}
