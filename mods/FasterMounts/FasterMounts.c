#define MOD_LOG_NAME L"HFW-FasterMounts.log"
#include "../GameBuild.h"
#include "../FloatSetting.h"
#include <stdatomic.h>
#include <stdbool.h>
#include <stdio.h>
#include "Settings.h"
#include "Patches.h"

typedef struct { float x, y, z, w; } Velocity;
static BYTE *game;
static BYTE *(*local_player)(int);
static BYTE *(*component)(BYTE *, BYTE *);
static bool (*fact_is_set)(BYTE *, BYTE *, BYTE *);

static BYTE *ref(BYTE *object, size_t offset)
{
    return object ? *(BYTE **)(object + offset) : NULL;
}

/* One line per observed travel mode for playtests. Never retain an actor
   between calls, including on a reload, remount or race restart. */
static void note_mode(unsigned bit, const char *name, float factor)
{
    static atomic_uint seen;
    unsigned mask = 1u << bit;
    if ((atomic_load_explicit(&seen, memory_order_relaxed) & mask) ||
        (atomic_fetch_or_explicit(&seen, mask, memory_order_relaxed) & mask))
        return;
    char line[100];
    snprintf(line, sizeof line, "%s | %.3fx\r\n", name, (double)factor);
    write_mod_status(line, TRUE);
}

/* RiddenMountControllerComponent owns the rider. Both the ground and wing
   rider resources reference IsOnRaceMountFact (43237:0). Query it just like
   MountRiderComponent at 0x101fbc0, against the rider's entity ID. */
static bool player_riding(BYTE *state)
{
    BYTE *controller = ref(state, 0x50);
    BYTE *rider = ref(controller, 0x50);
    if (!rider || rider != ref(local_player(0), 0x48))
        return false;
    if (speeds.races)
        return true;
    BYTE *settings = ref(controller, 0x30);
    BYTE *riding = ref(settings, 0x20);
    BYTE *fact = ref(riding, 0x20);
    BYTE *manager = ref(game, 0x897a600);
    if (!fact || !manager) {
        note_mode(26, "Race status unavailable", 1);
        return false;
    }
    if (fact_is_set(manager, rider + 8, fact)) {
        note_mode(27, "Race rider", 1);
        return false;
    }
    return true;
}

#include "Ground.h"
#include "Flight.h"
#include "Skiff.h"

static void install_mounts(BYTE *image)
{
    game = image;
    speeds = read_settings();
    report("Faster Mounts 0.1.0 | Steam 1.5.80.0\r\n");
    if (MATCH(0x9164b0, "\x40\x57\x48\x83\xec\x30\x48\x63\xf9") &&
        MATCH(0x345df0, "\x48\x89\x5c\x24\x10\x48\x89\x6c\x24\x18\x48\x89\x74\x24\x20") &&
        MATCH(0x101fbc4, "\x48\x8b\x41\x30\x4c\x8b\x40\x20\x4d\x85\xc0") &&
        MATCH(0x102468d, "\x4c\x89\x7d\x50\x48\x8b\x50\x20")) {
        local_player = (void *)(image + 0x9164b0);
        component = (void *)(image + 0x8fa230);
        fact_is_set = (void *)(image + 0x345df0);
        install_ground(image);
        install_flight(image, false);
        install_flight(image, true);
    }
    char status[200];
    snprintf(status, sizeof status, "Boosts active (1 = yes) | Ground %d | Flight %d | Swim %d | Races allowed %d\r\n",
             (int)ground_ready, (int)air_ready, (int)swim_ready, speeds.races);
    write_mod_status(status, TRUE);
    install_skiff(image);
}

static void start(void)
{
    BYTE *image = supported_image();
    if (image && !game)
        install_mounts(image);
}

__declspec(dllexport) void plugin_initialize(struct LoaderCallbacks *callbacks)
{
    if (callbacks)
        callbacks->on_win_main = start;
}
