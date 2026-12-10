#include "RowInput.h"
#include <windows.h>
#include <MinHook.h>
#include <stdint.h>
#include <string.h>

typedef unsigned char *Object;
enum { mouse_one = 201, outside = -2 };
static const uint64_t closed_time = UINT64_C(0xffefffffffffffff);

static Object image;
static Object (*local_player)(int);
static int (*probe_row)(Object);
static void (*select_row)(Object, int);
static void (*stock_tick)(Object, Object);
static Object hover_call __attribute__((used)), after_hover __attribute__((used));
static Object action_call __attribute__((used));

static Object ptr(Object object, size_t offset) { return *(Object *)(object + offset); }

struct MouseHistory {
    Object controller;
    unsigned char actor[16];
    uint64_t opened;
    bool down, captured;
};
struct WheelFrame { Object controller; bool pointer, on_row, mouse_gesture, clicked_cell; };
static _Thread_local struct MouseHistory history;
static _Thread_local struct WheelFrame frame;

/* A press arriving on a gutter still belongs to the row. A drag retains
   ownership through its physical release, including a simultaneous wheel
   release. Opening the wheel with the button down cannot select a cell. */
static int sample_row(struct MouseHistory *h, struct WheelFrame *f, Object controller,
                      const unsigned char actor[16], uint64_t opened, int cell, bool down, bool pointer)
{
    bool same = h->controller == controller && h->opened == opened && !memcmp(h->actor, actor, 16);
    bool fresh_press = same && down && !h->down;
    bool captured = same && h->captured;
    bool over = pointer && cell >= -1;
    if (fresh_press && over) captured = true;
    bool clicked = fresh_press && pointer && cell >= 0;
    *f = (struct WheelFrame){controller, pointer, over, captured, clicked};
    h->controller = controller;
    memcpy(h->actor, actor, 16);
    h->opened = opened;
    h->down = down;
    h->captured = down && captured;
    return clicked ? cell : -1;
}

bool row_input_owns_mouse(Object controller)
{
    return controller && frame.controller == controller && frame.mouse_gesture;
}

bool row_input_clicked_cell(Object controller)
{
    return controller && frame.controller == controller && frame.clicked_cell;
}

/* The input update at 13635cb indexes 294 EButtons, with one 24-byte
   consumption record per physical source. Mode 3 is stock's unconditional
   claim (1363b23). 1362366 clears it after release. Other physical buttons
   for wheel actions and Activate keep their original states. */
static void consume_mouse(Object input)
{
    Object claim = input + 0x2aa8 + mouse_one * 24;
    claim[0] = 3;
    *(Object *)(claim + 8) = NULL;
    claim[0x10] = 0;
}

static void wheel_tick(Object controller, Object message)
{
    struct WheelFrame prior = frame;
    frame = (struct WheelFrame){0};
    Object actor = ptr(controller, 0x48);
    uint64_t opened = *(uint64_t *)(controller + 0x98);
    if (probe_row && message && actor && opened != closed_time && !controller[0xa0]) {
        Object player = local_player(0), input = ptr(message, 0x10);
        if (player && ptr(player, 0x48) == actor && input) {
            /* 13632ff reads the mapped EButton at input+4660+index. */
            bool down = input[0x4660 + mouse_one] != 0;
            bool pointer = input[0x4640 + 0x1b8] != 0;
            int cell = pointer ? probe_row(controller) : outside;
            int click = sample_row(&history, &frame, controller, actor + 8, opened, cell, down, pointer);
            if (frame.mouse_gesture) consume_mouse(input);
            if (click >= 0) select_row(controller, click);
        }
    }
    stock_tick(controller, message);
    if (history.controller == controller && *(uint64_t *)(controller + 0x98) == closed_time)
        history = (struct MouseHistory){0};
    frame = prior;
}

/* While the row owns the pointer, reserve stock's InventorySelection axis
   without aiming either wheel. Other stock handlers still process the wheel
   button, wheel techniques, surge hotkeys, crafting shortcuts and Activate. */
static __attribute__((used,noinline)) bool row_skips_hover(Object controller, Object input)
{
    if (frame.controller != controller || !frame.pointer || (!frame.on_row && !frame.mouse_gesture)) return false;
    Object settings = ptr(input, 0x4870);
    Object binding = settings ? ptr(settings, 0x88) : NULL;
    if (binding) {
        int stick = *(int *)(binding + 0x28);
        if (stick == 0 || stick == 1) {
            if (settings[0xc0] == 1 || (settings[0xc0] == 2 && input[0x4878])) stick = 1 - stick;
            ((int *)(input + 0x48b0))[stick] = 2;
        }
    }
    return true;
}

static __attribute__((used,noinline)) int row_close_action(Object controller, int action)
{
    if (frame.controller == controller && frame.pointer && (frame.on_row || frame.mouse_gesture) &&
        *(uint64_t *)(controller + 0x98) == closed_time && (action == 6 || action == 7))
        return 0;
    return action;
}

/* Both adapters run in the wheel update's aligned frame. Their original
   sites prepare volatile arguments immediately before a stock CALL. Keep
   those actual CALLs and their return addresses intact for Outfit Wheel. */
__attribute__((naked)) static void hover_arguments(void)
{
    __asm__("mov %rdi,%rcx\n\tmov %r14,%rdx\n\tcall row_skips_hover\n\t"
            "test %al,%al\n\tjnz 1f\n\tmov %rdi,%rcx\n\tmov %r14,%rdx\n\t"
            "jmp *hover_call(%rip)\n1:\tjmp *after_hover(%rip)");
}

__attribute__((naked)) static void action_arguments(void)
{
    __asm__("mov 0x34(%rsp),%edx\n\tmov %rdi,%rcx\n\tcall row_close_action\n\t"
            "mov %eax,%edx\n\tmov %rdi,%rcx\n\tjmp *action_call(%rip)");
}

bool row_input_matches(const unsigned char *game)
{
    return game &&
        !memcmp(game + 0x1226360, "\x48\x89\x54\x24\x10\x55\x57\x41\x57", 9) &&
        !memcmp(game + 0x12264e2, "\x4c\x8b\xb5\xf8\x01\x00\x00", 7) &&
        !memcmp(game + 0x1226bc2, "\x49\x8b\xd6\x48\x8b\xcf\xe8\x63\x51\x00\x00", 11) &&
        !memcmp(game + 0x1226d5f, "\x8b\x54\x24\x34\x48\x8b\xcf\xe8\x85\x44\x00\x00", 12) &&
        !memcmp(game + 0x13635d5, "\x4c\x8d\xae\xa8\x2a\x00\x00", 7) &&
        !memcmp(game + 0x1363b23, "\xc6\x44\x24\x20\x03\x48\x89\x74\x24\x28", 10);
}

static const struct { int offset; void *hook; } sites[] = {
    {0x1226360, (void *)wheel_tick}, {0x1226bc2, (void *)hover_arguments},
    {0x1226d5f, (void *)action_arguments}
};
static bool created[ARRAYSIZE(sites)];

bool row_input_prepare(Object game, int (*probe)(Object), void (*select_cell)(Object,int))
{
    if (image || !probe || !select_cell || !row_input_matches(game)) return false;
    image = game;
    local_player = (void *)(game + 0x9164b0);
    hover_call = game + 0x1226bc8;
    after_hover = game + 0x1226bcd;
    action_call = game + 0x1226d66;
    select_row = select_cell;
    for (size_t i = 0; i < ARRAYSIZE(sites); ++i) {
        if (MH_CreateHook(game + sites[i].offset, sites[i].hook, i ? NULL : (void **)&stock_tick) != MH_OK)
            return false;
        created[i] = true;
    }
    probe_row = probe;
    return true;
}

bool row_input_queue(void)
{
    for (size_t i = 0; i < ARRAYSIZE(sites); ++i)
        if (!created[i] || MH_QueueEnableHook(image + sites[i].offset) != MH_OK) return false;
    return true;
}

void row_input_remove(void)
{
    probe_row = NULL;
    for (int attempt = 0; image && attempt < 3; ++attempt) {
        bool restored = true;
        for (size_t i = 0; i < ARRAYSIZE(sites); ++i) {
            if (!created[i]) continue;
            MH_STATUS status = MH_RemoveHook(image + sites[i].offset);
            if (status == MH_OK || status == MH_ERROR_NOT_CREATED) created[i] = false;
            else restored = false;
        }
        if (restored) { image = NULL; return; }
    }
    if (image) OutputDebugStringA("Valor Surge Switcher: could not remove all row input hooks.");
}
