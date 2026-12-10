#ifndef EXTENDED_FOCUS_PULSE_STOCK_WRITES_H
#define EXTENDED_FOCUS_PULSE_STOCK_WRITES_H

#include <windows.h>
#include <MinHook.h>
#include <string.h>

typedef struct PulseStockWriteScope {
    struct PulseStockWriteScope *previous;
    BYTE *entity;
    BOOL (*matches)(void *context, const BYTE *model_part);
    void *context;
    BOOL written;
} PulseStockWriteScope;

static _Thread_local PulseStockWriteScope *pulse_stock_scope;

static void begin_pulse_stock_writes(PulseStockWriteScope *scope, BYTE *entity)
{
    *scope = (PulseStockWriteScope){.previous = pulse_stock_scope, .entity = entity};
    pulse_stock_scope = scope;
}

static BOOL end_pulse_stock_writes(PulseStockWriteScope *scope)
{
    pulse_stock_scope = scope->previous;
    return scope->written;
}

static void __attribute__((used)) note_pulse_stock_write(BYTE *entity, const BYTE *model_part)
{
    PulseStockWriteScope *scope = pulse_stock_scope;
    if (scope && scope->entity == entity && !scope->written &&
        (!scope->matches || scope->matches(scope->context, model_part)))
        scope->written = TRUE;
}

/* Each site is the six-byte indirect CALL itself. The stock frame is already
   aligned for a Win64 call. Preserve its integer and floating-point arguments
   while the observer runs, then let MinHook execute the original instruction.
   The stock scalar setter takes the model-part UUID as its sixth argument.
   Both curve setter calls take it as their seventh. */
#define PULSE_WRITE_SITE(name, part_offset) \
    static void *name##_original __attribute__((used)); \
    static __attribute__((naked)) void name(void) \
    { \
        __asm__("sub $96, %rsp\n" \
                "mov %rcx, 32(%rsp)\n mov %rdx, 40(%rsp)\n" \
                "mov %r8, 48(%rsp)\n mov %r9, 56(%rsp)\n" \
                "movaps %xmm2, 64(%rsp)\n movaps %xmm3, 80(%rsp)\n" \
                "mov " #part_offset "(%rsp), %rdx\n call note_pulse_stock_write\n" \
                "movaps 80(%rsp), %xmm3\n movaps 64(%rsp), %xmm2\n" \
                "mov 56(%rsp), %r9\n mov 48(%rsp), %r8\n" \
                "mov 40(%rsp), %rdx\n mov 32(%rsp), %rcx\n" \
                "add $96, %rsp\n jmp *" #name "_original(%rip)"); \
    }
PULSE_WRITE_SITE(pulse_stock_curve_first, 144)
PULSE_WRITE_SITE(pulse_stock_scalar, 136)
PULSE_WRITE_SITE(pulse_stock_curve_last, 144)
#undef PULSE_WRITE_SITE

/* Called under the graph registration lock, after validating the graph table.
   Only the three ComponentsHighlight setters inside the stock FocusCharacters
   tick are observed. Other graphs and other uses of the setters stay native. */
static BOOL install_pulse_stock_writes(BYTE *base)
{
    static BYTE *installed;
    if (installed) return base == installed;
    struct Site { unsigned rva; BYTE call[6]; void *hook; void **original; };
    const struct Site sites[] = {
        {0x4eed6e3, {0xff,0x15,0x77,0xd0,0x63,0x0b}, pulse_stock_curve_first, &pulse_stock_curve_first_original},
        {0x4eed7d6, {0xff,0x15,0x74,0xcf,0x63,0x0b}, pulse_stock_scalar, &pulse_stock_scalar_original},
        {0x4eed97e, {0xff,0x15,0xdc,0xcd,0x63,0x0b}, pulse_stock_curve_last, &pulse_stock_curve_last_original}
    };
    if (!base || memcmp(base + 0x1009d1e4, "ComponentsHighlight", sizeof "ComponentsHighlight") ||
        memcmp(base + 0x4eed681, "\x4c\x8d\x25\x5c\xfb\x1a\x0b", 7) ||
        memcmp(base + 0x4eed6dd, "\x4c\x89\xe2\x45\x31\xc9", 6) ||
        memcmp(base + 0x4eed7c7, "\x48\x8d\x15\x16\xfa\x1a\x0b\xc5\xf8\x28\xd6\xc5\xf8\x28\xdf", 15) ||
        memcmp(base + 0x4eed974, "\x48\x8d\x15\x69\xf8\x1a\x0b\x45\x31\xc9", 10))
        return FALSE;
    for (size_t i = 0; i < ARRAYSIZE(sites); ++i)
        if (memcmp(base + sites[i].rva, sites[i].call, sizeof sites[i].call))
            return FALSE;

    size_t count = 0;
    for (; count < ARRAYSIZE(sites); ++count) {
        const struct Site *s = &sites[count];
        if (MH_CreateHook(base + s->rva, s->hook, s->original) != MH_OK) break;
    }
    if (count == ARRAYSIZE(sites)) {
        size_t i = 0;
        for (; i < count; ++i)
            if (MH_QueueEnableHook(base + sites[i].rva) != MH_OK) break;
        if (i == count && MH_ApplyQueued() == MH_OK) {
            installed = base;
            return TRUE;
        }
    }
    while (count) MH_RemoveHook(base + sites[--count].rva);
    return FALSE;
}

#endif
