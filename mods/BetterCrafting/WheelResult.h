#pragma once
#include <stdio.h>

/* The weapon controller can queue its success callback. Its dispatcher copies
   eight bytes of slot indices and a four-byte amount, even on the deferred
   path. Carry both counts in that copy and restore the original arguments
   before the game constructs MsgHUDQuickCraftSucceeded. */
typedef struct { int first, second; } WheelPair;
typedef void (*WheelCallback)(Object owner, const WheelPair *slots, int amount);
typedef struct { WheelCallback send; int adjustment, padding; } WheelMethod;
_Static_assert(sizeof(WheelPair) == 8 && sizeof(WheelMethod) == 16, "Steam wheel callback layout");

static void (*stock_dispatch)(Object controller, const WheelMethod *method, const WheelPair *pair, const int *amount);
static WheelCallback stock_success;
static const char **(*stock_format)(const char **out, const char **pattern, Object arguments);
static const char **(*make_label)(const char **out, const char *text);
static bool wheel_labels;

/* Pending lives only between the craft return and the dispatch on the same
   controller thread. Display lives inside the synchronous HUD message. */
typedef struct { int crafted, taken; } WheelCounts;
static __thread struct { Object actor, item; WheelCounts counts; } pending_wheel;
static __thread WheelCounts display_wheel;

static const char **format_from(const char **out, const char **pattern, Object arguments, const void *caller)
{
    WheelCounts counts = display_wheel;
    if (caller != game + 0x146edd7 || (!counts.crafted && !counts.taken))
        return stock_format(out, pattern, arguments);
    display_wheel = (WheelCounts){0};
    char label[64];
    if (counts.crafted && counts.taken)
        snprintf(label, sizeof label, "+%d Crafted, +%d from stash", counts.crafted, counts.taken);
    else if (counts.taken)
        snprintf(label, sizeof label, "+%d from stash", counts.taken);
    else
        snprintf(label, sizeof label, "+%d Crafted", counts.crafted);
    return make_label(out, label);
}

static const char **wheel_format(const char **out, const char **pattern, Object arguments)
{
    return format_from(out, pattern, arguments, __builtin_return_address(0));
}

static void wheel_success(Object owner, const WheelPair *counts, int packed_slots)
{
    int16_t indices[2];
    memcpy(indices, &packed_slots, sizeof indices);
    WheelPair slots = {indices[0], indices[1]};
    WheelCounts previous = display_wheel;
    display_wheel = (WheelCounts){counts->first, counts->second};
    stock_success(owner, &slots, counts->first + counts->second);
    display_wheel = previous;
}

static void dispatch_from(Object controller, const WheelMethod *method, const WheelPair *slots,
                          const int *amount, const void *caller)
{
    if (caller == game + 0x1227232) {
        WheelCounts counts = pending_wheel.counts;
        pending_wheel.counts = (WheelCounts){0};
        if (wheel_labels && controller && method && method->send == stock_success && !method->adjustment &&
            slots && amount && *amount > 0 && *amount == counts.crafted + counts.taken &&
            ref_at(controller, 0x48) == pending_wheel.actor && ref_at(controller, 0x168) == pending_wheel.item &&
            slots->first == (int16_t)slots->first && slots->second == (int16_t)slots->second) {
            int16_t indices[2] = {(int16_t)slots->first, (int16_t)slots->second};
            int packed;
            memcpy(&packed, indices, sizeof packed);
            WheelMethod result = {wheel_success, 0, 0};
            WheelPair pair = {counts.crafted, counts.taken};
            stock_dispatch(controller, &result, &pair, &packed);
            return;
        }
    }
    stock_dispatch(controller, method, slots, amount);
}

static void wheel_dispatch(Object controller, const WheelMethod *method, const WheelPair *slots, const int *amount)
{
    dispatch_from(controller, method, slots, amount, __builtin_return_address(0));
}

static bool prepare_wheel(void)
{
    /* Verify the call site, direct and queued callbacks, success message,
       quick-craft formatter and string constructor before installing either hook. */
    if (memcmp(game + 0x12271fe, "\x48\x8d\x05\x9b\x74\x00\x00", 7) ||
        memcmp(game + 0x122722d, "\xe8\xde\x0c\x01\x00", 5) ||
        memcmp(game + 0x1237f10, "\x40\x55\x41\x56\x41\x57\x48\x83\xec\x50", 10) ||
        memcmp(game + 0x1238156, "\xc4\xc1\x78\x10\x02\x45\x8b\x01", 8) ||
        memcmp(game + 0x123c0d5, "\xc4\xc1\x78\x10\x41\x30\x45\x8b\x41\x08", 10) ||
        memcmp(game + 0x122e6a0, "\x48\x83\xec\x48\x48\x8d\x05\x95\x66\x73\x00", 11) ||
        memcmp(game + 0x146edd2, "\xe8\xd9\x85\xfc\xff\x48\x8d\x4d\xff", 9) ||
        memcmp(game + 0x14373b0, "\x48\x89\x4c\x24\x08\x55\x53\x57\x41\x55", 10) ||
        memcmp(game + 0x107750, "\x40\x53\x48\x83\xec\x20\x48\x8b\xd9", 9))
        return false;
    stock_success = (WheelCallback)(game + 0x122e6a0);
    make_label = (void *)(game + 0x107750);
    return MH_CreateHook(game + 0x14373b0, wheel_format, (void **)&stock_format) == MH_OK &&
           MH_CreateHook(game + 0x1237f10, wheel_dispatch, (void **)&stock_dispatch) == MH_OK;
}
