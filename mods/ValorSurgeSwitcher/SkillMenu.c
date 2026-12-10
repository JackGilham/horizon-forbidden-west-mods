#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <MinHook.h>
#include <stdatomic.h>
#include <string.h>
#include "SkillMenu.h"

typedef unsigned char *Object;
typedef unsigned char (*Evaluate)(Object, Object, Object, Object, Object);

static Object image;
static atomic_bool enabled;
static SkillMenuContains contains_reward;
static SkillMenuToggle toggle_reward;
static uintptr_t (*stock_event)(Object, Object);
static void (*stock_equip)(Object);
static void (*stock_tick)(Object, int);
static void (*stock_graph)(Object);

static Object ptr(Object object, size_t offset) { return *(Object *)(object + offset); }

/* Each binding keeps its native RTTI locator, destructor, reference counting and
   subscription methods. Only the six instances on the Skills hold action use
   these replacement tables. They stay valid for the lifetime of the plugin. */
typedef struct { uintptr_t locator, slot[7]; } BindingMethods;
static BindingMethods enabled_methods, text_methods;
static const unsigned char skill_id[16] = {
    0x8e,0x1d,0xe1,0xda,0xb5,0xe9,0x4c,0x24,0x99,0x25,0xf6,0x8d,0x1e,0xdc,0x87,0xf3
};
/* Stock group 71865, SkillGraph 380. Ordered by hold start, abort, finish. */
static const unsigned char enabled_ids[3][16] = {
    {0x45,0x13,0xa6,0x24,0x07,0x21,0x4b,0xa4,0xa6,0xa3,0xe4,0x9c,0x5b,0xbb,0x97,0x17},
    {0x3e,0x9a,0x44,0xd4,0xbe,0x01,0x41,0x40,0x88,0x0b,0x71,0x2f,0xe5,0xdf,0x83,0x31},
    {0x2f,0x14,0x0c,0x62,0x31,0xba,0x47,0xc0,0x93,0x23,0xdd,0x81,0xf7,0xfc,0x09,0xab}
};
static const unsigned char text_ids[3][16] = {
    {0x7c,0x8b,0x3f,0x70,0x70,0x4e,0x4e,0x50,0xbd,0x3c,0xdf,0x9a,0xd6,0x71,0xf5,0x4f},
    {0x8e,0x88,0xcc,0x35,0x12,0x93,0x47,0x6e,0xa5,0x17,0x4f,0x60,0x04,0xff,0xf0,0x6b},
    {0xb8,0x6c,0xc3,0x09,0xe9,0x13,0x46,0xcd,0xb1,0x7f,0x96,0x70,0x1a,0x96,0x0b,0x09}
};

static bool skill_resource(Object resource)
{
    return resource && ptr(resource, 0) == image + 0x19be7b8 &&
           !memcmp(resource + 8, skill_id, sizeof skill_id);
}

static Object selected_reward(Object tag)
{
    Object (*resolve)(Object, Object) = (void *)(image + 0x16046f0);
    return tag && ptr(tag, 0) == image + 0x19be6e8 ? resolve(tag, ptr(tag, 0x368)) : NULL;
}

static unsigned char evaluate_enabled(Object self, Object menu, Object tag, Object data, Object out)
{
    /* In all three Enabled resources the first term is selected_skill/can_equip.
       The second rejects the current surge. Evaluate just the first term through
       Decima's one-entry XPath path; the original array still owns both terms. */
    uintptr_t local[7];
    memcpy(local, self, sizeof local);
    int count = 1;
    memcpy((unsigned char *)local + 0x20, &count, sizeof count);
    Evaluate evaluate = (void *)(image + 0x384640);
    return evaluate((Object)local, menu, tag, data, out);
}

static unsigned char depends_on_skills(Object self, Object resource)
{
    (void)self;
    return skill_resource(resource);
}

const char *skill_menu_unequip_text(unsigned language)
{
    /* Stock generic Unequip, LocalizedTextResource 13631:4. The inventory
       resource is streamed separately from Skills. ELanguage assigns 1..26
       in this same order; the stock text renderer accepts UTF-8. */
    static const char *const labels[] = {
        "Unequip", "Unequip", u8"Déséquiper", "Quitar", "Ablegen", "Rimuovi",
        "Uit uitrusting", "Desequipar", u8"取消裝備", u8"장비 해제", u8"Убрать",
        u8"Odłóż", u8"Anvend ikke længere", "Poista", "Fjern", "Avrusta",
        u8"装備を外す", "Quitar", "Desequipar", u8"Çıkar", u8"إزالة",
        u8"卸下", u8"ถอด", u8"Elrakás", "Odebrat", u8"Βγάλε από τον εξοπλισμό", u8"卸下"
    };
    return language < sizeof labels / sizeof *labels ? labels[language] : labels[0];
}

static unsigned char evaluate_text(Object self, Object menu, Object tag, Object data, Object out)
{
    Object reward = selected_reward(tag);
    if (!reward || !contains_reward(reward)) {
        Evaluate stock = (void *)(image + 0x388a40);
        return stock(self, menu, tag, data, out);
    }
    Object languages = image + 0x1feb920;
    int (*current_language)(Object) = (void *)ptr(ptr(languages, 0), 0xa0);
    void (*make)(char **, const char *) = (void *)(image + 0x107750);
    void (*append)(Object, char **) = (void *)(image + 0x37e3f0);
    void (*release)(char **) = (void *)(image + 0x107850);
    char *text = NULL;
    make(&text, skill_menu_unequip_text((unsigned)current_language(languages)));
    append(out, &text);
    release(&text);
    return 1;
}

static bool attach_bindings(Object tag)
{
    Object resource = ptr(tag, 0x50);
    if (!skill_resource(resource) || *(int *)(resource + 0x1a0) < 13) return false;
    Object *events = (Object *)ptr(resource, 0x1a8);
    if (!events) return false;
    Object enabled[3], text[3];
    for (int i = 0; i < 3; ++i) {
        Object binding = events[10 + i];
        if (!binding || ptr(binding, 0) != image + 0x183d4a8) return false;
        enabled[i] = ptr(binding, 0x58);
        text[i] = ptr(binding, 0x70);
        if (!enabled[i] || !text[i] ||
            memcmp(enabled[i] + 8, enabled_ids[i], 16) || memcmp(text[i] + 8, text_ids[i], 16) ||
            (ptr(enabled[i], 0) != image + 0x183c098 && ptr(enabled[i], 0) != (Object)enabled_methods.slot) ||
            (ptr(text[i], 0) != image + 0x183d6e8 && ptr(text[i], 0) != (Object)text_methods.slot) ||
            *(int *)(enabled[i] + 0x20) != 2 || !ptr(enabled[i], 0x28) ||
            ptr(enabled[i], 0x30) != resource) return false;
    }
    for (int i = 0; i < 3; ++i) {
        *(uintptr_t **)enabled[i] = enabled_methods.slot;
        *(uintptr_t **)text[i] = text_methods.slot;
    }
    return true;
}

static uintptr_t skill_event(Object tag, Object event)
{
    /* Construction and PageOn precede the normal input legend registration. */
    if (skill_menu_enabled() && *(unsigned *)(event + 0x10) <= 1) attach_bindings(tag);
    return stock_event(tag, event);
}

static bool sync_committed(Object tag)
{
    Object combat = ptr(tag, 0x398);
    if (!combat || ptr(tag, 0x370) == ptr(combat, 0x68)) return false;
    *(Object *)(tag + 0x370) = ptr(combat, 0x68);
    return true;
}

static void draw_graph(Object tag)
{
    /* The separate purchase path can stamp the requested surge before this call. */
    if (skill_menu_enabled()) sync_committed(tag);
    stock_graph(tag);
}

static void redraw_skills(Object tag)
{
    void (*selected)(Object) = (void *)(image + 0x15ff190);
    void (*equipped)(Object) = (void *)(image + 0x1603ce0);
    stock_graph(tag);
    selected(tag);
    equipped(tag);
}

static void skill_tick(Object provider, int delta)
{
    stock_tick(provider, delta);
    if (!skill_menu_enabled()) return;
    Object tag = provider - 0xf0;
    if (tag[0x420] && sync_committed(tag)) redraw_skills(tag);
}

static void finish_hold(Object tag)
{
    if (!skill_menu_enabled() || !tag || !attach_bindings(tag)) {
        stock_equip(tag);
        return;
    }
    Object combat = ptr(tag, 0x398), reward = selected_reward(tag);
    bool changed = combat && reward && toggle_reward(combat, reward);
    /* Hold start preloads the highlighted surge even when removing it or when
       persistence fails. Stock cleanup preserves both committed and queued loads. */
    void (*stop_preloading)(Object) = (void *)(image + 0x160c1f0);
    stop_preloading(tag);
    if (!changed) return;
    sync_committed(tag);
    redraw_skills(tag);
    /* A shortlist-only edit can leave every stock data field unchanged.
       Explicitly reevaluate this tag's listeners, including the legend text. */
    Object menu = ptr(image, 0x897a660);
    void (*refresh)(Object, Object) = (void *)(image + 0x393e30);
    if (menu && ptr(menu, 0xa0)) refresh(ptr(menu, 0xa0), tag);
}

/* Two independent stock UI branches select the pending slot at +0x58 when
   opening Skills and reading the equipped pane rank. Retarget only their read
   operands to the committed slot at +0x68. Gameplay retains the pending state. */
typedef struct {
    unsigned offset;
    DWORD original_protection;
    bool touched;
} DisplayOperand;
static DisplayOperand read_operands[] = {{.offset = 0x15f988a}, {.offset = 0x1603ecb}};

static bool write_operand(DisplayOperand *operand, bool install)
{
    Object address = image + operand->offset;
    DWORD old_protection, unused;
    if (*address != 0x58 && (install || *address != 0x68)) return false;
    if (!VirtualProtect(address, 1, PAGE_EXECUTE_READWRITE, &old_protection)) return false;
    if (install) {
        operand->original_protection = old_protection;
        operand->touched = true;
    }
    *address = install ? 0x68 : 0x58;
    bool flushed = FlushInstructionCache(GetCurrentProcess(), address, 1) != 0;
    bool protected = VirtualProtect(address, 1, operand->original_protection, &unused) != 0;
    if (!install && flushed && protected) operand->touched = false;
    return flushed && protected;
}

bool skill_menu_matches(Object module, uintptr_t relocated_base)
{
    return module &&
        !memcmp(module + 0x15f92d0, "\x48\x89\x5c\x24\x08\x48\x89\x74\x24\x18", 10) &&
        !memcmp(module + 0x15fa870, "\x40\x53\x48\x81\xec\x90\x00\x00\x00", 9) &&
        !memcmp(module + 0x1602350, "\x40\x56\x41\x54\x41\x55\x41\x56", 8) &&
        !memcmp(module + 0x160c1f0, "\x48\x83\xec\x28\x48\x85\xc9\x74\x3e", 9) &&
        !memcmp(module + 0x160c260, "\x48\x85\xc9\x74\x68\x53\x48\x83\xec\x20", 10) &&
        !memcmp(module + 0x15f9881, "\x80\x78\x60\x00\x74\x06\x48\x8b\x48\x58\xeb\x04\x48\x8b\x48\x68", 16) &&
        !memcmp(module + 0x1603ec2, "\x40\x38\x78\x60\x74\x06\x48\x8b\x58\x58\xeb\x04\x48\x8b\x58\x68", 16) &&
        (uintptr_t)ptr(module, 0x183c0c8) == relocated_base + 0x384640 &&
        (uintptr_t)ptr(module, 0x183d718) == relocated_base + 0x388a40 &&
        (uintptr_t)ptr(module, 0x19be6b0) == relocated_base + 0x15fa870 &&
        (uintptr_t)ptr(module, 0x19be708) == relocated_base + 0x15f92d0;
}

typedef struct { unsigned offset; void *replacement; void **original; } Hook;
static const Hook hooks[] = {
    {0x15f92d0, (void *)skill_event, (void **)&stock_event},
    {0x15fa870, (void *)skill_tick, (void **)&stock_tick},
    {0x1602350, (void *)draw_graph, (void **)&stock_graph},
    {0x160c260, (void *)finish_hold, (void **)&stock_equip}
};
static bool created[ARRAYSIZE(hooks)];

bool skill_menu_prepare(Object module, SkillMenuContains contains, SkillMenuToggle toggle)
{
    if (image || !contains || !toggle || !skill_menu_matches(module, (uintptr_t)module)) return false;
    image = module;
    contains_reward = contains;
    toggle_reward = toggle;
    memcpy(&enabled_methods, image + 0x183c098 - sizeof(uintptr_t), sizeof enabled_methods);
    memcpy(&text_methods, image + 0x183d6e8 - sizeof(uintptr_t), sizeof text_methods);
    enabled_methods.slot[6] = (uintptr_t)evaluate_enabled;
    text_methods.slot[4] = (uintptr_t)(image + 0x503c0); /* IsConstant = false */
    text_methods.slot[5] = (uintptr_t)depends_on_skills;
    text_methods.slot[6] = (uintptr_t)evaluate_text;
    for (size_t i = 0; i < ARRAYSIZE(hooks); ++i) {
        const Hook *hook = &hooks[i];
        if (MH_CreateHook(image + hook->offset, hook->replacement, hook->original) != MH_OK) {
            return false;
        }
        created[i] = true;
    }
    return true;
}

bool skill_menu_enabled(void)
{
    return atomic_load_explicit(&enabled, memory_order_acquire);
}

bool skill_menu_enable(void)
{
    for (size_t i = 0; i < ARRAYSIZE(hooks); ++i)
        if (!created[i] || MH_QueueEnableHook(image + hooks[i].offset) != MH_OK) return false;
    for (size_t i = 0; i < ARRAYSIZE(read_operands); ++i)
        if (!write_operand(&read_operands[i], true)) return false;
    if (MH_ApplyQueued() != MH_OK) return false;
    atomic_store_explicit(&enabled, true, memory_order_release);
    return true;
}

void skill_menu_remove(void)
{
    /* MinHook can apply only part of a queue on error. Any surviving callback
       stays in stock pass-through mode and retains its original trampoline. */
    atomic_store_explicit(&enabled, false, memory_order_release);
    for (int attempt = 0; attempt < 2; ++attempt) {
        bool restored = true;
        for (size_t i = 0; i < ARRAYSIZE(read_operands); ++i)
            if (read_operands[i].touched && !write_operand(&read_operands[i], false)) restored = false;
        for (size_t i = 0; i < ARRAYSIZE(hooks); ++i) {
            if (!created[i]) continue;
            MH_STATUS status = MH_RemoveHook(image + hooks[i].offset);
            if (status == MH_OK || status == MH_ERROR_NOT_CREATED) created[i] = false;
            else restored = false;
        }
        if (restored) { image = NULL; return; }
    }
    OutputDebugStringA("Valor Surge Switcher: incomplete startup rollback. Hooks are inactive.");
}
