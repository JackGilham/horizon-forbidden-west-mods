#include "../GameBuild.h"
#include "../Inventory.h"
#include "Shortlist.h"
#include "SkillMenu.h"
#include "Bindings.h"
#include "DetailsPanel.h"
#include "SurgeHover.h"
#include "SurgeRow.h"
#include "RowInput.h"
#include "WheelSound.h"
#include <MinHook.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>

/* Steam 1.5.80.0. "Combat Reward" is Decima's name for a Valor Surge. */
static Object game;
static Object (*player_for_index)(int);
static Object (*find_component)(Object, Object);
static int (*learned_rank)(Object, Object);
static void (*equip_reward)(Object, Object);
static int (*input_slot)(void *, int);
static bool (*read_buttons)(void *, int, BYTE *);
static void (*hud_parts)(Object, Object *, Object *);
static Object (*hud_find)(Object, Object);
static void (*stock_wheel_input)(Object, Object, int *);
static void (*stock_hud_update)(Object, Object);
static bool (*set_text)(Object, char **);
static void (*make_string)(char **, const char *);
static void (*release_string)(char **);
static char **(*dynamic_text)(Object, char **, Object);
static atomic_int prompt_device;

static bool wheel_open(Object controller)
{
    return controller && *(uint64_t *)(controller + 0x98) != UINT64_C(0xffefffffffffffff)
                      && !controller[0xa0];
}

static Object reward_level(Object reward, int rank)
{
    /* CombatRewardResource.CombatRewardLevels, 24-byte entries. */
    if (!reward || rank < 1 || rank > *(int *)(reward + 0x38)) return NULL;
    Object levels = ref_at(reward, 0x40);
    return levels ? ref_at(levels + (size_t)(rank - 1) * 24, 8) : NULL;
}

static Object requested_reward(Object combat)
{
    return ref_at(combat, combat[0x60] ? 0x58 : 0x68);
}

static Object *reward_catalogue(Object combat, int *count)
{
    Object config = ref_at(combat, 0x30);
    *count = config ? *(int *)(config + 0x68) : 0;
    if (*count <= 0 || *count > max_shortlist) return NULL;
    return (Object *)ref_at(config, 0x70);
}

static bool contains_reward(Object reward)
{
    return reward && is_shortlisted((const ItemId *)(reward + 8));
}

static Object next_reward(Object combat, Object current, int direction)
{
    Shortlist shortlist;
    read_shortlist(&shortlist);
    if (!shortlist.count) return NULL;
    int count;
    Object *all = reward_catalogue(combat, &count);
    if (!all) return NULL;
    int index = direction > 0 ? count - 1 : 0;
    for (int i = 0; i < count; ++i) {
        if (current && all[i] == current) { index = i; break; }
    }
    for (int i = 0; i < count; ++i) {
        index = (index + direction + count) % count;
        Object candidate = all[index];
        if (candidate && candidate != current &&
            shortlist_contains(&shortlist, (const ItemId *)(candidate + 8)) &&
            reward_level(candidate, learned_rank(combat, candidate))) return candidate;
    }
    return NULL;
}

/* Called only on a completed Skills hold. Native equip owns charge and the
   transition from a running surge to its replacement, including an empty slot. */
static bool toggle_reward(Object combat, Object reward)
{
    if (!combat || !reward || !reward_level(reward, learned_rank(combat, reward))) return false;
    bool add = !contains_reward(reward);
    if (!change_membership((const ItemId *)(reward + 8), add)) {
        OutputDebugStringA("Valor Surge Switcher: could not save shortlist.");
        return false;
    }
    Object requested = requested_reward(combat);
    if (add) {
        if (requested != reward) equip_reward(combat, reward);
        return true;
    }
    if (requested != reward) {
        if (ref_at(combat, 0x68) != reward) return true;
        /* Removing the running surge leaves a valid queued successor in place. */
        if (contains_reward(requested) && reward_level(requested, learned_rank(combat, requested)))
            return true;
    }
    Object next = next_reward(combat, reward, 1);
    if (next != requested) equip_reward(combat, next);
    return true;
}

struct KeyState {
    uint64_t wheel_time;
    ItemId actor;
    unsigned held;
    bool armed;
};
static struct KeyState keys;

static int press_direction(struct KeyState *state, uint64_t wheel_time,
                           const ItemId *actor, unsigned down)
{
    unsigned pressed = down & ~state->held;
    if (!state->armed || state->wheel_time != wheel_time ||
        memcmp(&state->actor, actor, sizeof *actor)) pressed = 0;
    state->armed = true;
    state->wheel_time = wheel_time;
    state->actor = *actor;
    state->held = down;
    if (down == 3) return 0;
    return pressed == 1 ? -1 : pressed == 2 ? 1 : 0;
}

static bool focused(void)
{
    DWORD pid = 0;
    HWND window = GetForegroundWindow();
    return window && GetWindowThreadProcessId(window, &pid) && pid == GetCurrentProcessId();
}

static void cycle_shortlist(Object combat, int direction)
{
    Object target = next_reward(combat, requested_reward(combat), direction);
    if (target) wheel_sound_request(combat, target);
}

static void cycle_from_input(Object controller)
{
    if (!wheel_open(controller) || !focused()) { keys.armed = false; return; }
    Object player = player_for_index(0);
    Object actor = ref_at(controller, 0x48);
    if (!player || !actor || actor != ref_at(player, 0x48)) { keys.armed = false; return; }
    BYTE buttons[0x1e0];
    int slot = input_slot(NULL, *(int *)(player + 0x70));
    if (slot < 0 || !read_buttons(NULL, slot, buttons)) { keys.armed = false; return; }
    if (row_input_owns_mouse(controller)) buttons[0x20 + 201] = 0;
    unsigned down = bound_directions(&bindings, buttons + 0x20);
    atomic_store_explicit(&prompt_device, buttons[0x1b8] ? keyboard_device : controller_device,
                          memory_order_relaxed);
    int direction = press_direction(&keys, *(uint64_t *)(controller + 0x98),
                                    (const ItemId *)(actor + 8), down);
    /* A simultaneous click and shortcut must never equip two surges. */
    if (!direction || row_input_clicked_cell(controller)) return;
    Object combat = find_component(actor + 0xa0, game + 0x21b5020);
    if (combat) cycle_shortlist(combat, direction);
}

static void wheel_input(Object controller, Object input, int *result)
{
    stock_wheel_input(controller, input, result);
    if (skill_menu_enabled()) cycle_from_input(controller);
}

static bool set_label(Object element, const char *text)
{
    char *value = NULL;
    make_string(&value, text);
    if (!value) return false;
    set_text(element, &value);
    release_string(&value);
    return true;
}

static char **localized(Object resource, char **out)
{
    typedef char **(*ReadText)(Object, char **);
    ReadText read = (ReadText)ref_at(ref_at(resource, 0), 0x20);
    return read(resource, out);
}

/* Rank text can contain several paragraphs and rich-text tags. The skill
   tree turns its delta spans into native emphasis for an acquired level. */
struct Details {
    char *data;
    size_t used, capacity;
};

static bool append(struct Details *out, const char *text, size_t size)
{
    size_t required = out->used + size + 1;
    if (required > out->capacity) {
        size_t capacity = required + 256;
        char *next = realloc(out->data, capacity);
        if (!next) return false;
        out->data = next;
        out->capacity = capacity;
    }
    memcpy(out->data + out->used, text, size);
    out->used += size;
    out->data[out->used] = 0;
    return true;
}

static bool add_effect(struct Details *out, const char *text)
{
    if (!text || !*text) return true;
    if (out->used && !append(out, "\n", 1)) return false;
    const char *start = text;
    for (const char *tag = strchr(start, '<'); tag; tag = strchr(tag + 1, '<')) {
        bool opening = !strncmp(tag, "<delta>", 7);
        if (!opening && strncmp(tag, "</delta>", 8)) continue;
        if (!append(out, start, (size_t)(tag - start)) ||
            !append(out, opening ? "<em>" : "</em>", opening ? 4 : 5)) return false;
        start = tag + (opening ? 7 : 8);
    }
    return append(out, start, strlen(start));
}

static bool collect_details(struct Details *details, Object actor, Object reward, Object level)
{
    char *value = NULL;
    Object summary = ref_at(reward, 0x30);
    bool ok = true;
    if (summary) {
        localized(summary, &value);
        ok = add_effect(details, value);
        if (value) release_string(&value);
    }
    int count = *(int *)(level + 0x20);
    Object *effects = *(Object **)(level + 0x28);
    if (count < 0 || count > 128 || (count && !effects)) ok = false;
    bool first_effect = true;
    for (int i = 0; ok && i < count; ++i) {
        if (!effects[i]) continue;
        value = NULL;
        dynamic_text(effects[i], &value, actor);
        if (value && *value) {
            if (first_effect && details->used) ok = append(details, "\n", 1);
            if (ok) ok = add_effect(details, value);
            first_effect = false;
        }
        if (value) release_string(&value);
    }
    return ok && details->used;
}

static const char *rank_numeral(int rank)
{
    static const char *const numerals[] = {"", "I", "II", "III"};
    return rank > 0 && rank < (int)ARRAYSIZE(numerals) ? numerals[rank] : "";
}

static void set_title(Object title, Object reward, int rank, enum PromptDevice device)
{
    Object name = reward ? ref_at(reward, 0x28) : NULL;
    if (!name) return;
    char *stock = NULL;
    localized(name, &stock);
    if (!stock) return;
    if (rank > 0) {
        const SurgeButton *pair = bindings.buttons[device];
        char left[64] = "", right[64] = "", line[1024];
        if (pair[previous_surge].code >= 0)
            snprintf(left, sizeof left, "<icon name=%s scale=75> ", pair[previous_surge].icon);
        if (pair[next_surge].code >= 0)
            snprintf(right, sizeof right, " <icon name=%s scale=75>", pair[next_surge].icon);
        int n = snprintf(line, sizeof line, "%s%s %s%s", left, stock, rank_numeral(rank), right);
        if (n <= 0 || (size_t)n >= sizeof line || !set_label(title, line))
            set_text(title, &stock);
    } else set_text(title, &stock);
    release_string(&stock);
}

struct Display {
    ItemId title, actor, reward;
    Object root, title_element, manager, controller, combat;
    Object *catalogue;
    int catalogue_count;
    uint64_t opened;
    int rank, language, font_size;
    Object preview, queued;
    int preview_rank;
    bool open, pending, status_panel;
    enum PromptDevice device;
    uintptr_t decorated_string;
    ULONGLONG retry_after;
};
static struct Display display;
static SRWLOCK display_lock = SRWLOCK_INIT;

/* Entries are in the same stock catalogue order as T/Y. Only stable IDs
   cross from a painted cell into a click; recheck the save before equipping. */
_Static_assert((int)max_shortlist <= (int)surge_row_capacity, "Every favourite must fit the row view");
static struct {
    Object rewards[max_shortlist];
    ItemId ids[max_shortlist];
    int count, hovered;
    unsigned revision;
    SurgeRowView view;
    ULONGLONG retry_after;
} favourites;

static ItemId display_id(Object object)
{
    ItemId id = {{0}};
    if (object) memcpy(&id, object + 8, sizeof id);
    return id;
}

static void read_favourites(Object combat)
{
    Shortlist list;
    favourites.revision = read_shortlist(&list);
    favourites.count = 0;
    favourites.hovered = -1;
    favourites.view.count = 0;
    favourites.view.row = NULL;
    favourites.retry_after = 0;
    int count;
    Object *all = reward_catalogue(combat, &count);
    for (int i = 0; list.count && all && i < count; ++i) {
        Object reward = all[i];
        if (!reward || !shortlist_contains(&list, (ItemId *)(reward + 8)) ||
            !reward_level(reward, learned_rank(combat, reward))) continue;
        int index = favourites.count++;
        favourites.ids[index] = display_id(reward);
        favourites.rewards[index] = reward;
    }
}

static bool same_opening(Object controller)
{
    return display.open && display.controller == controller && wheel_open(controller) &&
           display.opened == *(uint64_t *)(controller + 0x98);
}

/* During input a save load may already have destroyed the last HUD. Ask
   the current controller for its live wheel before reading any widgets. */
static int probe_visible_row(Object controller)
{
    if (!same_opening(controller) || !favourites.view.count) return -2;
    Object actor = ref_at(controller, 0x48);
    if (!actor || memcmp(&display.actor, actor + 8, sizeof display.actor)) return -2;
    Object manager = NULL, config = NULL;
    hud_parts(controller, &manager, &config);
    if (!manager || manager != display.manager || !config) return -2;
    Object resource = ref_at(config, 0x70);
    Object stock = resource ? hud_find(manager, resource) : NULL;
    Object anchor = surge_row_input_anchor(stock, &favourites.view);
    if (!anchor) return -2;
    SurgeRowHit hit = surge_row_hit(game, manager, anchor, favourites.view.row,
                                    favourites.view.cells, favourites.view.count);
    if (!hit.over_row) return -2;
    return favourites.revision == shortlist_revision() ? hit.cell : -1;
}

static _Thread_local struct { Object controller; uint64_t opening; ItemId id; int cell; } click_target;

static int row_probe(Object controller)
{
    AcquireSRWLockShared(&display_lock);
    int hit = probe_visible_row(controller);
    click_target.cell = hit;
    if (hit >= 0 && hit < favourites.view.count) {
        click_target.controller = controller;
        click_target.opening = display.opened;
        click_target.id = favourites.ids[hit];
    }
    ReleaseSRWLockShared(&display_lock);
    return hit;
}

static void row_select(Object controller, int index)
{
    AcquireSRWLockShared(&display_lock);
    bool valid = same_opening(controller) && index >= 0 && index < favourites.view.count &&
                 favourites.revision == shortlist_revision() && click_target.cell == index &&
                 click_target.controller == controller && click_target.opening == display.opened &&
                 !memcmp(&click_target.id, &favourites.ids[index], sizeof(ItemId));
    click_target.cell = -2;
    ItemId id = valid ? favourites.ids[index] : (ItemId){{0}};
    ItemId owner = display.actor;
    Object painted_combat = display.combat;
    ReleaseSRWLockShared(&display_lock);
    if (!valid) return;
    Object player = player_for_index(0);
    Object actor = ref_at(controller, 0x48);
    if (!player || !actor || actor != ref_at(player, 0x48) ||
        memcmp(&owner, actor + 8, sizeof owner)) return;
    Object combat = find_component(actor + 0xa0, game + 0x21b5020);
    if (!combat || combat != painted_combat || !is_shortlisted(&id)) return;
    int count;
    Object *all = reward_catalogue(combat, &count);
    for (int i = 0; all && i < count; ++i) {
        Object reward = all[i];
        if (!reward || memcmp(&id, reward + 8, sizeof id)) continue;
        if (requested_reward(combat) != reward && reward_level(reward, learned_rank(combat, reward)))
            wheel_sound_request(combat, reward);
        return;
    }
}

static bool append_name(struct Details *out, Object reward, int rank)
{
    Object name = ref_at(reward, 0x28);
    char *value = NULL;
    if (name) localized(name, &value);
    if (!value) return false;
    bool ok = append(out, value, strlen(value));
    release_string(&value);
    const char *numeral = rank_numeral(rank);
    return ok && (!*numeral || (append(out, " ", 1) && append(out, numeral, strlen(numeral))));
}

static const char *queue_caption(int language)
{
    /* ELanguage order, matching the localized Skills prompt. */
    static const char *const text[] = {
        "Queued", "Queued", "En attente", "En espera", "Vorgemerkt", "In attesa",
        "In wachtrij", "Em espera", "待切換", "대기 중", "В очереди", "W kolejce",
        "I kø", "Jonossa", "I kø", "I kö", "切り替え待ち", "En espera",
        "Em espera", "Sırada", "في الانتظار", "等待切换", "รอเปลี่ยน",
        "Várólistán", "Ve frontě", "Σε αναμονή", "等待切换"
    };
    return language > 0 && (unsigned)language < ARRAYSIZE(text) ? text[language] : text[0];
}

/* Full text follows the icon under the pointer. A pending empty slot
   (or a queued surge with no visible cell) still needs a status line. */
static bool render_panel(Object root, Object title, Object actor, Object preview, int rank,
                         bool status_panel, Object queued, int queued_rank, int language)
{
    struct Details status = {0}, heading = {0}, body = {0};
    bool ok = true;
    if (status_panel) {
        const char *caption = queue_caption(language);
        ok = append(&status, caption, strlen(caption)) && append(&status, "  ", 2);
        if (ok) ok = queued ? append_name(&status, queued, queued_rank) : append(&status, "—", 3);
    }
    if (preview && ok) {
        Object level = reward_level(preview, rank);
        ok = level && append_name(&heading, preview, rank) && collect_details(&body, actor, preview, level);
    }
    if (ok) ok = surge_panel_update(game, root, title, preview != NULL, status.data, heading.data, body.data);
    if (!ok) surge_panel_hide(root);
    free(status.data);
    free(heading.data);
    free(body.data);
    return ok;
}

static void close_display(Object root, Object title, Object reward)
{
    if (root && display.open) {
        surge_panel_hide(root);
        surge_row_hide(root);
        if (title && display.root == root && display.title_element == title &&
            !memcmp(&display.title, title + 8, sizeof display.title) &&
            (uintptr_t)ref_at(title, 0x140) == display.decorated_string)
            set_title(title, reward, 0, keyboard_device);
    }
    display.open = false;
    favourites.view.count = 0;
    favourites.view.row = NULL;
}

static void update_display(Object hud)
{
    Object root = ref_at(hud, 0xe8), title = ref_at(hud, 0xf0);
    Object manager = ref_at(hud, 0x18), actor = manager ? ref_at(manager, 0) : NULL;
    Object combat = ref_at(hud, 0xb0), reward = ref_at(hud, 0xb8);
    Object controller = actor && combat ? find_component(actor + 0xa0, game + 0x21e6c30) : NULL;
    if (!root || !title || !wheel_open(controller) || (reward && !root[0x78])) {
        close_display(root, title, reward);
        return;
    }
    ItemId reward_id = display_id(reward);
    bool new_owner = !same_opening(controller) || display.manager != manager || display.combat != combat ||
                     display.root != root || display.title_element != title ||
                     memcmp(&display.title, title + 8, sizeof display.title) ||
                     memcmp(&display.actor, actor + 8, sizeof display.actor);
    int catalogue_count;
    Object *catalogue = reward_catalogue(combat, &catalogue_count);
    bool rebuild = new_owner || favourites.revision != shortlist_revision() ||
                   display.catalogue != catalogue || display.catalogue_count != catalogue_count;
    if (rebuild) read_favourites(combat);
    int rank = reward ? learned_rank(combat, reward) : 0;
    enum PromptDevice device = atomic_load_explicit(&prompt_device, memory_order_relaxed);
    Object languages = game + 0x1feb920;
    int (*get_language)(Object) = (void *)ref_at(ref_at(languages, 0), 0xa0);
    int language = get_language(languages);
    bool pending = combat[0x60] && ref_at(combat, 0x58) != ref_at(combat, 0x68);
    Object queued = pending ? ref_at(combat, 0x58) : NULL;
    bool equipped_changed = new_owner || memcmp(&display.reward, &reward_id, sizeof reward_id) ||
                            display.rank != rank || display.language != language;
    if (reward && (equipped_changed || display.device != device ||
        (uintptr_t)ref_at(title, 0x140) != display.decorated_string))
        set_title(title, reward, reward_level(reward, rank) ? rank : 0, device);

    int hovered = -1;
    bool over_title = false;
    if (device == keyboard_device && (favourites.view.count || reward)) {
        SurgeRowHit hit = surge_wheel_hit(game, manager, title, favourites.view.row,
                                          favourites.view.cells, favourites.view.count, reward != NULL);
        hovered = hit.cell;
        over_title = hit.over_title;
    }
    bool queue_changed = new_owner || display.queued != queued || display.pending != pending;
    int font_size = *(int *)(title + 0x248);
    bool style_changed = display.font_size != font_size;
    if (rebuild || equipped_changed || queue_changed || style_changed || favourites.hovered != hovered ||
        (favourites.view.count && surge_row_layout_changed(hud, &favourites.view)) ||
        (favourites.retry_after && GetTickCount64() >= favourites.retry_after)) {
        if (!favourites.count) surge_row_hide(root);
        else if (!surge_row_update(game, hud, root, title, favourites.rewards, favourites.count, reward, queued,
                                   queue_caption(language), hovered, &favourites.view)) {
            favourites.view.count = 0;
            favourites.view.row = NULL;
            favourites.retry_after = GetTickCount64() + 500;
            hovered = -1;
        } else favourites.retry_after = 0;
        favourites.hovered = hovered;
    }
    bool status_panel = pending && (!favourites.view.count || !favourites.view.queued_label_visible);
    Object preview = NULL;
    if (hovered >= 0 && hovered < favourites.view.count) preview = favourites.rewards[hovered];
    else if (over_title) preview = reward;
    int preview_rank = preview ? (preview == reward ? rank : learned_rank(combat, preview)) : 0;
    if (new_owner || display.preview != preview || display.preview_rank != preview_rank ||
        display.status_panel != status_panel || (status_panel && queue_changed) ||
        display.language != language || style_changed ||
        (display.retry_after && GetTickCount64() >= display.retry_after)) {
        bool ok = true;
        if (preview || status_panel)
            ok = render_panel(root, title, actor, preview, preview_rank, status_panel, queued,
                              status_panel && queued ? learned_rank(combat, queued) : 0, language);
        else surge_panel_hide(root);
        display.retry_after = ok ? 0 : GetTickCount64() + 500;
    }
    display.root = root;
    display.controller = controller;
    display.opened = *(uint64_t *)(controller + 0x98);
    display.manager = manager;
    display.combat = combat;
    display.catalogue = catalogue;
    display.catalogue_count = catalogue_count;
    display.title_element = title;
    display.font_size = font_size;
    memcpy(&display.title, title + 8, sizeof display.title);
    memcpy(&display.actor, actor + 8, sizeof display.actor);
    display.reward = reward_id;
    display.queued = queued;
    display.pending = pending;
    display.preview = preview;
    display.preview_rank = preview_rank;
    display.status_panel = status_panel;
    display.open = true;
    display.rank = rank;
    display.language = language;
    display.device = device;
    display.decorated_string = (uintptr_t)ref_at(title, 0x140);
}

static void hud_update(Object hud, Object message)
{
    stock_hud_update(hud, message);
    if (skill_menu_enabled()) {
        AcquireSRWLockExclusive(&display_lock);
        update_display(hud);
        ReleaseSRWLockExclusive(&display_lock);
    }
}

static bool matching_sites(Object image, uintptr_t relocated_base)
{
    return !memcmp(image + 0x1228060, "\x48\x89\x5c\x24\x10\x55\x56\x57", 8) &&
           !memcmp(image + 0x1458980, "\x40\x53\x48\x83\xec\x30", 6) &&
           !memcmp(image + 0x1226d1e, "\xe8\x3d\x13\x00\x00", 5) &&
           (uintptr_t)ref_at(image, 0x221a3b8) == relocated_base + 0x1458980;
}

static void start(void)
{
    if (game || !(game = supported_image())) return;
    if (!matching_sites(game, (uintptr_t)game) || !surge_hover_matches(game) ||
        !row_input_matches(game) || !open_shortlist()) return;
    load_bindings(L"ValorSurgeSwitcher.ini", &bindings);
    player_for_index = (void *)(game + 0x9164b0);
    find_component = (void *)(game + 0x8fa230);
    input_slot = (void *)(game + 0xd36450);
    read_buttons = (void *)(game + 0xd36c50);
    hud_parts = (void *)(game + 0x122df30);
    hud_find = (void *)(game + 0x1438ff0);
    learned_rank = (void *)(game + 0xfff280);
    equip_reward = (void *)(game + 0xffec10);
    set_text = (void *)(game + 0x1441090);
    make_string = (void *)(game + 0x107750);
    release_string = (void *)(game + 0x107850);
    dynamic_text = (void *)(game + 0x14fac30);
    MH_STATUS status = MH_Initialize();
    if (status != MH_OK && status != MH_ERROR_ALREADY_INITIALIZED) return;
    Object input = game + 0x1228060, hud = game + 0x1458980;
    if (MH_CreateHook(input, (void *)wheel_input, (void **)&stock_wheel_input) != MH_OK) return;
    if (MH_CreateHook(hud, (void *)hud_update, (void **)&stock_hud_update) == MH_OK) {
        if (skill_menu_prepare(game, contains_reward, toggle_reward) && wheel_sound_prepare(game) &&
            row_input_prepare(game, row_probe, row_select) &&
            MH_QueueEnableHook(input) == MH_OK && MH_QueueEnableHook(hud) == MH_OK &&
            row_input_queue() && wheel_sound_queue() && skill_menu_enable()) return;
        row_input_remove();
        wheel_sound_remove();
        skill_menu_remove();
        MH_RemoveHook(hud);
    }
    MH_RemoveHook(input);
}

__declspec(dllexport) void plugin_initialize(struct LoaderCallbacks *callbacks)
{
    if (callbacks) callbacks->on_win_main = start;
}
