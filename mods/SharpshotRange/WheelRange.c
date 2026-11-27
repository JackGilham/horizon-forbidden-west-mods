#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <MinHook.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

float wheel_ammo_range(const BYTE *inventory, const BYTE *ammo);

static uintptr_t (*set_text)(void *, char **);
static char **(*join_string)(char **, const char *, int, const char *, int);
static void (*release_string)(char **);
static const BYTE *ammo_name_return;

/* The wheel rebuilds its localized markup every update. Retain one engine
   string per HUD thread and reuse it while the visible text and range match. */
static _Thread_local struct {
    char *text;
    int prefix_length;
    float metres;
} label;

static char **range_label(char **original, float metres)
{
    static const char start[] = "<line align=center>";
    static const char end[] = "</line>";
    const int end_length = sizeof end - 1;
    if (!original || !*original || !(metres > 0) || !isfinite(metres))
        return original;
    const char *text = *original;
    int length;
    memcpy(&length, text - 8, sizeof length);
    if (length <= (int)(sizeof start - 1) + end_length || length > 4096 ||
        memcmp(text, start, sizeof start - 1) || memcmp(text + length - end_length, end, end_length))
        return original;
    int prefix = length - end_length;
    if (label.text && label.prefix_length == prefix && label.metres == metres &&
        !memcmp(label.text, text, prefix))
        return &label.text;

    char tail[64];
    int count = snprintf(tail, sizeof tail, " \xC2\xB7 %.7g m%s", (double)metres, end);
    if (count <= 0 || count >= (int)sizeof tail)
        return original;
    char *next = NULL;
    join_string(&next, text, prefix, tail, count);
    if (!next)
        return original;
    if (label.text)
        release_string(&label.text);
    label.text = next;
    label.prefix_length = prefix;
    label.metres = metres;
    return &label.text;
}

static __attribute__((noinline)) uintptr_t wheel_text(void *element, char **text)
{
    if (__builtin_return_address(0) == ammo_name_return && text) {
        /* Steam 1.5.80.0: the same native frame passes &text at rsp+0x20
           and holds the hovered slot's loaded ammo at rsp+0x28 and item at rsp+0xe8. */
        const BYTE *inventory, *ammo;
        memcpy(&inventory, (const BYTE *)text + 0xc8, sizeof inventory);
        memcpy(&ammo, (const BYTE *)text + 8, sizeof ammo);
        text = range_label(text, wheel_ammo_range(inventory, ammo));
    }
    return set_text(element, text);
}

void install_wheel_range(BYTE *game)
{
    static const BYTE slot[] = {0x48,0x8b,0x54,0x01,0x38,0x48,0x8b,0x44,0x01,0x30,
                                0x48,0x89,0x84,0x24,0xe8,0,0,0,0x48,0x89,0x54,0x24,0x28};
    static const BYTE call[] = {0x49,0x8b,0x8f,0x18,1,0,0,0x48,0x8d,0x54,0x24,0x20,0xe8,0x64,0x34,0,0};
    static const BYTE reuse[] = {0x48,0x8b,0x9c,0x24,0xe8,0,0,0};
    static const BYTE setter[] = {0x48,0x89,0x5c,0x24,0x08};
    static const BYTE join[] = {0x48,0x89,0x5c,0x24,8,0x48,0x89,0x6c,0x24,0x10};
    static const BYTE release[] = {0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0x19};
    void *target = game + 0x1473a50;
    if (set_text || memcmp(game + 0x1470226, slot, sizeof slot) ||
        memcmp(game + 0x14705db, call, sizeof call) || memcmp(game + 0x14705f6, reuse, sizeof reuse) ||
        memcmp(target, setter, sizeof setter) || memcmp(game + 0x107790, join, sizeof join) ||
        memcmp(game + 0x107850, release, sizeof release))
        return;
    MH_STATUS status = MH_Initialize();
    if (status != MH_OK && status != MH_ERROR_ALREADY_INITIALIZED)
        return;
    ammo_name_return = game + 0x14705ec;
    join_string = (void *)(game + 0x107790);
    release_string = (void *)(game + 0x107850);
    if (MH_CreateHook(target, (LPVOID)wheel_text, (LPVOID *)&set_text) != MH_OK)
        return;
    if (MH_EnableHook(target) != MH_OK) {
        MH_RemoveHook(target);
        set_text = NULL;
    }
}
