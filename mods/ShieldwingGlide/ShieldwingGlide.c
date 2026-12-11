#include "../GameBuild.h"
#include "../FloatSetting.h"
#include "FlyingMounts.h"

/* The factory receives a deserialized HumanoidFastDescendStateResource. The
   stock caller retains it and assigns it to the new state's resource field. */
typedef void *(*CreateState)(BYTE *resource);
static CreateState stock_create;
static const void *glide_vtable;
static float gravity = -1.0f;
static const BYTE shieldwing_id[16] = {
    0x06,0x12,0xc0,0xdc,0xc6,0x39,0x44,0xc5,0x88,0xeb,0x36,0x27,0xa8,0xed,0x93,0x3b
};

/* Steam 1.5.80.0 HumanoidFastDescendStateResource member offsets. */
enum {
    ACTIVATION_COOLDOWN = 0xd8,
    GLIDE_GRAVITY = 0xe8,
    INPUT_SPEED_MIN = 0xf8,
    INPUT_SPEED_MAX = 0xfc,
    MAX_DECELERATION = 0x104
};

static void set_float(BYTE *resource, size_t offset, float value)
{
    LONG bits;
    _Static_assert(sizeof bits == sizeof value, "Expected a 32-bit game float");
    memcpy(&bits, &value, sizeof bits);
    InterlockedExchange((volatile LONG *)(resource + offset), bits);
}

static void *create_glide_state(BYTE *resource)
{
    if (resource && *(void **)resource == glide_vtable &&
        memcmp(resource + 8, shieldwing_id, sizeof shieldwing_id) == 0) {
        set_float(resource, ACTIVATION_COOLDOWN, 0.0f);
        set_float(resource, GLIDE_GRAVITY, gravity);
        set_float(resource, INPUT_SPEED_MIN, 1.0f);
        set_float(resource, INPUT_SPEED_MAX, 12.0f);
        set_float(resource, MAX_DECELERATION, 6.0f);
    }
    return stock_create(resource);
}

static float configured_gravity(void)
{
    return read_finite_setting(L"ShieldwingGlide.ini", L"Shieldwing", L"Gravity", -1.0f);
}

static void install_glide(BYTE *image)
{
    /* Check the factory's implicit resource argument and the stock gravity
       read passed to PlayerGravityOverrideComponent during glide activation. */
    static const BYTE create_call[] = {0x48,0x8b,0x01,0x48,0x8b,0xf2,0x48,0x8b,0xf9,0xff,0x50,0x28};
    static const BYTE use_gravity[] = {0x48,0x8b,0x4f,0x58,0xc5,0xfa,0x10,0x89,0xe8,0,0,0,
                                      0x48,0x8b,0xc8,0xe8,0xf2,0xa7,0xdb,0xff};
    void **methods = (void **)(image + 0x195bb18);
    void *original = image + 0x11cb9a0;
    if (methods[0] != image + 0x11bd3a0 || methods[5] != original ||
        memcmp(image + 0x11ecfbf, create_call, sizeof create_call) ||
        memcmp(image + 0x11c8e2a, use_gravity, sizeof use_gravity))
        return;

    float requested = configured_gravity();
    DWORD previous, ignored;
    if (!VirtualProtect(&methods[5], sizeof methods[5], PAGE_READWRITE, &previous))
        return;
    gravity = requested;
    glide_vtable = methods;
    stock_create = (CreateState)original;
    InterlockedCompareExchangePointer(&methods[5], (void *)create_glide_state, original);
    if (!VirtualProtect(&methods[5], sizeof methods[5], previous, &ignored) &&
        !VirtualProtect(&methods[5], sizeof methods[5], previous, &ignored)) {
        InterlockedCompareExchangePointer(&methods[5], original, (void *)create_glide_state);
        VirtualProtect(&methods[5], sizeof methods[5], previous, &ignored);
    }
}

static void start(void)
{
    BYTE *image = supported_image();
    if (image) {
        install_glide(image);
        install_flight(image);
    }
}

__declspec(dllexport) void plugin_initialize(struct LoaderCallbacks *callbacks)
{
    if (callbacks)
        callbacks->on_win_main = start;
}
