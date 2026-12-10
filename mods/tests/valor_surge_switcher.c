#define surge_wheel_hit fixture_wheel_hit
#define surge_row_hit fixture_row_hit
#define surge_row_update fixture_row_update
#define surge_row_hide fixture_row_hide
#define surge_row_input_anchor fixture_row_anchor
#define surge_row_layout_changed fixture_layout_changed
#define surge_panel_update fixture_panel_update
#define surge_panel_hide fixture_panel_hide
#define wheel_sound_request fixture_wheel_request
#include "../ValorSurgeSwitcher/ValorSurgeSwitcher.c"
#undef surge_wheel_hit
#undef surge_row_hit
#undef surge_row_update
#undef surge_row_hide
#undef surge_row_input_anchor
#undef surge_row_layout_changed
#undef surge_panel_update
#undef surge_panel_hide
#undef wheel_sound_request
#include "../ValorSurgeSwitcher/Shortlist.c"
#undef NDEBUG
#include <assert.h>

void test_skill_rollback(void);
void test_wheel_sound(void);
void test_valor_panel(void);
void test_valor_hover(void);
void test_valor_row(void);
void test_valor_row_input(void);
void test_valor_row_input_sites(const unsigned char *stock);

static BYTE combat[0xe8], config[0x80], rewards[4][0x50], levels[4][72], level[0x40];
static Object catalogue[] = {rewards[0], rewards[1], rewards[2], rewards[3]};
static int ranks[] = {1, 0, 3, 2};
static wchar_t test_folder[MAX_PATH];
static bool running, stop_on_switch;
static unsigned request_count;

static void begin_shortlist(void)
{
    wchar_t temp[MAX_PATH];
    DWORD size = GetTempPathW(ARRAYSIZE(temp), temp);
    assert(size && size < ARRAYSIZE(temp));
    assert(GetTempFileNameW(temp, L"vsf", 0, test_folder));
    assert(DeleteFileW(test_folder) && CreateDirectoryW(test_folder, NULL));
    assert(open_folder(test_folder));
}

/* Model the two game events independently. A deferred request neither
   changes the committed reward nor sends the HUD's equip event. */
static void request(Object owner, Object reward)
{
    assert(owner == combat);
    ++request_count;
    if (running && reward != ref_at(owner, 0x68) && !stop_on_switch) {
        *(Object *)(owner + 0x58) = reward;
        owner[0x60] = 1;
    } else {
        if (reward != ref_at(owner, 0x68)) running = false;
        *(Object *)(owner + 0x68) = reward;
        owner[0x60] = 0;
    }
}

static void finish_effect(void)
{
    running = false;
    if (combat[0x60]) *(Object *)(combat + 0x68) = ref_at(combat, 0x58);
    combat[0x60] = 0;
}

void fixture_wheel_request(Object owner, Object reward)
{
    request(owner, reward);
}

static int rank_of(Object owner, Object reward)
{
    assert(owner == combat);
    for (int i = 0; i < 4; ++i)
        if (reward == rewards[i]) return ranks[i];
    abort();
}

static void selection(void)
{
    learned_rank = rank_of;
    equip_reward = request;
    *(Object *)(combat + 0x30) = config;
    *(Object **)(config + 0x70) = catalogue;
    *(int *)(config + 0x68) = 4;
    for (int i = 0; i < 4; ++i) {
        rewards[i][8] = (BYTE)(i + 1);
        *(int *)(rewards[i] + 0x38) = 3;
        *(Object *)(rewards[i] + 0x40) = levels[i];
        for (int j = 0; j < 3; ++j) *(Object *)(levels[i] + j * 24 + 8) = level;
    }
    assert(!next_reward(combat, NULL, 1));
    *(Object *)(combat + 0x68) = rewards[0];
    assert(!toggle_reward(combat, rewards[1])); /* Locked on this save. */
    assert(toggle_reward(combat, rewards[0]) && request_count == 0);
    assert(!next_reward(combat, rewards[0], 1)); /* Unlisted learned surges skipped. */
    assert(toggle_reward(combat, rewards[2]) && ref_at(combat, 0x68) == rewards[2]);
    assert(next_reward(combat, NULL, 1) == rewards[0]);
    assert(next_reward(combat, NULL, -1) == rewards[2]);
    assert(next_reward(combat, rewards[2], 1) == rewards[0]);
    assert(next_reward(combat, rewards[2], -1) == rewards[0]);
    assert(open_folder(test_folder) && contains_reward(rewards[2]));
    ranks[2] = 0; /* Load a save where a shortlisted surge is locked. */
    assert(!next_reward(combat, rewards[0], 1) && contains_reward(rewards[2]));
    ranks[2] = 4; /* An invalid rank also has no usable level. */
    assert(!next_reward(combat, rewards[0], -1));
    ranks[2] = 3;
    running = true;
    assert(toggle_reward(combat, rewards[3]));
    assert(requested_reward(combat) == rewards[3] && ref_at(combat, 0x68) == rewards[2]);
    unsigned prior = request_count;
    assert(toggle_reward(combat, rewards[2])); /* Keep valid pending successor. */
    assert(request_count == prior && requested_reward(combat) == rewards[3]);
    assert(toggle_reward(combat, rewards[3])); /* Remove pending, wrap to the first. */
    assert(requested_reward(combat) == rewards[0] && ref_at(combat, 0x68) == rewards[2]);
    assert(toggle_reward(combat, rewards[2])); /* Re-add running surge, cancel pending. */
    assert(!combat[0x60] && ref_at(combat, 0x68) == rewards[2]);
    assert(toggle_reward(combat, rewards[2])); /* Remove current, queue the next. */
    assert(combat[0x60] && requested_reward(combat) == rewards[0]);
    assert(toggle_reward(combat, rewards[0])); /* Removing last queues an empty slot. */
    assert(combat[0x60] && !requested_reward(combat) && ref_at(combat, 0x68) == rewards[2]);
    finish_effect();
    assert(!ref_at(combat, 0x68));
    assert(open_folder(test_folder) && !next_reward(combat, NULL, 1));
    assert(toggle_reward(combat, rewards[0]) && toggle_reward(combat, rewards[2]));
    running = true;
    request(combat, rewards[0]);
    assert(next_reward(combat, requested_reward(combat), 1) == rewards[2]);
    assert(toggle_reward(combat, rewards[3]) && requested_reward(combat) == rewards[3]);
    prior = request_count;
    assert(toggle_reward(combat, rewards[0])); /* Unrelated removal preserves pending. */
    assert(request_count == prior && requested_reward(combat) == rewards[3]);
    finish_effect();
    assert(ref_at(combat, 0x68) == rewards[3]);

    HANDLE deny_write = CreateFileW(list_path, GENERIC_READ, FILE_SHARE_READ, NULL,
                                    OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    assert(deny_write != INVALID_HANDLE_VALUE);
    prior = request_count;
    assert(!toggle_reward(combat, rewards[3]));
    assert(request_count == prior && contains_reward(rewards[3]));
    CloseHandle(deny_write);
    assert(open_folder(test_folder) && contains_reward(rewards[3]));

    ranks[2] = 0;
    assert(toggle_reward(combat, rewards[3]));
    assert(!ref_at(combat, 0x68) && contains_reward(rewards[2]));
    ranks[2] = 3;
    assert(next_reward(combat, NULL, 1) == rewards[2]);
}

static void damaged_shortlist(void)
{
    HANDLE file = CreateFileW(list_path, GENERIC_WRITE, 0, NULL, TRUNCATE_EXISTING,
                              FILE_ATTRIBUTE_NORMAL, NULL);
    assert(file != INVALID_HANDLE_VALUE);
    DWORD incomplete[] = {format_tag, 2}, bytes;
    assert(WriteFile(file, incomplete, sizeof incomplete, &bytes, NULL) && bytes == sizeof incomplete);
    assert(CloseHandle(file));
    assert(!open_folder(test_folder));
    unsigned prior = request_count;
    assert(!toggle_reward(combat, rewards[3]) && prior == request_count);
    WIN32_FILE_ATTRIBUTE_DATA data;
    assert(GetFileAttributesExW(list_path, GetFileExInfoStandard, &data));
    assert(!data.nFileSizeHigh && data.nFileSizeLow == sizeof incomplete);
}

static void input_edges(void)
{
    ItemId first = {{1}}, second = {{2}};
    struct KeyState state = {0};
    assert(!press_direction(&state, 25, &first, 2));
    assert(!press_direction(&state, 25, &first, 0));
    assert(press_direction(&state, 25, &first, 1) == -1);
    assert(!press_direction(&state, 25, &first, 1));
    assert(!press_direction(&state, 25, &first, 3));
    assert(!press_direction(&state, 25, &first, 2));
    assert(!press_direction(&state, 26, &first, 1)); /* Held on reopening. */
    assert(!press_direction(&state, 26, &second, 2)); /* New save. */
    assert(!press_direction(&state, 26, &second, 0));
    assert(press_direction(&state, 26, &second, 2) == 1);
}

static BYTE actor[32], effect_resources[2][16], ordinary[16], label[32], name[16];
static char displayed[2048];
static int released;

static void expect_input(int code, unsigned directions)
{
    BYTE held[0x128] = {0};
    held[code] = 1;
    assert(bound_directions(&bindings, held) == directions);
}

static void configurable_bindings(void)
{
    /* The production reader loads beside its module. Use a unique fixture
       filename beside the test EXE, independent of cwd and the game install. */
    wchar_t folder[MAX_PATH], path[MAX_PATH];
    DWORD count = GetModuleFileNameW(NULL, folder, ARRAYSIZE(folder));
    assert(count && count < ARRAYSIZE(folder));
    wchar_t *slash = wcsrchr(folder, L'\\');
    assert(slash);
    slash[1] = 0;
    assert(GetTempFileNameW(folder, L"vsb", 0, path));
    const wchar_t *file = wcsrchr(path, L'\\') + 1;
    load_bindings(file, &bindings);
    expect_input(185, 1); expect_input(190, 2);
    expect_input(2, 1); expect_input(27, 1); expect_input(44, 1);
    expect_input(3, 2); expect_input(28, 2); expect_input(45, 2);

    assert(WritePrivateProfileStringW(L"Keyboard", L"PreviousSurge", L"mouse4", path));
    assert(WritePrivateProfileStringW(L"Keyboard", L"NextSurge", L"F12", path));
    assert(WritePrivateProfileStringW(L"Controller", L"PreviousSurge", L"DPadRight", path));
    assert(WritePrivateProfileStringW(L"Controller", L"NextSurge", L"nOrTh", path));
    load_bindings(file, &bindings);
    expect_input(204, 1); expect_input(155, 2); expect_input(185, 0); expect_input(190, 0);
    expect_input(0, 1); expect_input(25, 1); expect_input(42, 1);
    expect_input(4, 2); expect_input(29, 2); expect_input(46, 2);
    expect_input(2, 0); expect_input(28, 0); expect_input(45, 0);
    BYTE both[0x128] = {0};
    both[204] = both[29] = 1;
    assert(bound_directions(&bindings, both) == 3);
    set_title(label, rewards[0], 3, keyboard_device);
    assert(!strcmp(displayed, "<icon name=Mouse_XButton1 scale=75> Ranged Master III <icon name=Key_F12 scale=75>"));
    set_title(label, rewards[0], 3, controller_device);
    assert(!strcmp(displayed, "<icon name=Right scale=75> Ranged Master III <icon name=Triangle scale=75>"));

    assert(WritePrivateProfileStringW(L"Controller", L"PreviousSurge", L"North", path));
    assert(WritePrivateProfileStringW(L"Keyboard", L"PreviousSurge", L"None", path));
    load_bindings(file, &bindings);
    expect_input(185, 0); expect_input(204, 0); expect_input(155, 2); expect_input(29, 1);
    set_title(label, rewards[0], 1, controller_device);
    assert(!strcmp(displayed, "<icon name=Triangle scale=75> Ranged Master I"));
    set_title(label, rewards[0], 1, keyboard_device);
    assert(!strcmp(displayed, "Ranged Master I <icon name=Key_F12 scale=75>"));
    assert(WritePrivateProfileStringW(L"Keyboard", L"NextSurge", L"none", path));
    assert(WritePrivateProfileStringW(L"Controller", L"PreviousSurge", L"<icon name=Fake>", path));
    load_bindings(file, &bindings);
    expect_input(155, 0); expect_input(44, 1); expect_input(46, 2);
    set_title(label, rewards[0], 1, keyboard_device);
    assert(!strcmp(displayed, "Ranged Master I"));
    assert(DeleteFileW(path));
    load_bindings(file, &bindings);
    expect_input(185, 1); expect_input(190, 2); expect_input(154, 0);
}

static char **plain(Object resource, char **out)
{
    *out = _strdup(resource == name ? "Ranged Master" : "Boost ranged weapon damage.");
    return out;
}

static char **resolve_effect(Object resource, char **out, Object viewer)
{
    assert(viewer == actor);
    *out = _strdup(resource == effect_resources[0] ?
                   "Damage: <delta>25%</delta>\nHealing: <delta>10%</delta>" : "Recover stamina.");
    return out;
}

static void make(char **out, const char *text) { *out = _strdup(text); }
static void release(char **value) { free(*value); *value = NULL; ++released; }
static bool capture(Object element, char **str)
{
    assert(element == label && strlen(*str) < sizeof displayed);
    strcpy(displayed, *str);
    return true;
}

static void descriptions(void)
{
    void *vtable[5] = {0};
    vtable[4] = (void *)plain;
    *(void **)ordinary = *(void **)name = vtable;
    *(Object *)(rewards[0] + 0x30) = ordinary;
    *(Object *)(rewards[0] + 0x28) = name;
    Object effects[] = {effect_resources[0], effect_resources[1]};
    *(Object **)(level + 0x28) = effects;
    *(int *)(level + 0x20) = 2;
    make_string = make;
    release_string = release;
    dynamic_text = resolve_effect;
    set_text = capture;
    struct Details details = {0};
    assert(collect_details(&details, actor, rewards[0], level));
    assert(!strcmp(details.data, "Boost ranged weapon damage.\n\nDamage: <em>25%</em>\n"
                              "Healing: <em>10%</em>\nRecover stamina."));
    assert(released == 3);
    details.used = 0;
    *(int *)(level + 0x20) = 1;
    assert(collect_details(&details, actor, rewards[0], level));
    assert(!strstr(details.data, "stamina"));
    free(details.data);
    configurable_bindings();
    set_title(label, rewards[0], 3, keyboard_device);
    assert(strstr(displayed, "<icon name=Key_T scale=75>") && strstr(displayed, "Ranged Master III") &&
           strstr(displayed, "<icon name=Key_Y scale=75>"));
    set_title(label, rewards[0], 2, controller_device);
    assert(strstr(displayed, "<icon name=Up scale=75>") && strstr(displayed, "<icon name=Down scale=75>"));
    set_title(label, rewards[0], 0, controller_device);
    assert(!strcmp(displayed, "Ranged Master"));
}

static BYTE hud_actor[0xc0], wheel_controller[0xa8], title_element[0x250];
static BYTE hud_root[0x80], hud[0x100], owner[16], image_data[0x21e6c40], hud_config[0x80], player[0x80];
static char hud_title[512], hud_queue[512], hud_heading[512], hud_details[512];
static bool hovering, details_visible;
static unsigned panel_writes;
static unsigned row_writes;
static int pointer_cell = -2, shown_cells;
static bool caption_space = true, layout_dirty;
static Object row_equipped, row_queued;

static Object wheel_component(Object components, Object type)
{
    assert(components == hud_actor + 0xa0);
    if (type == game + 0x21e6c30) return wheel_controller;
    assert(type == game + 0x21b5020);
    return combat;
}

static Object fixture_player(int index) { assert(index == 0); return player; }
static void fixture_hud_parts(Object controller, Object *manager, Object *config_out)
{
    assert(controller == wheel_controller);
    *manager = owner;
    *config_out = hud_config;
}
static Object fixture_find(Object manager, Object resource)
{
    assert(manager == owner && resource == hud_root);
    return hud_root;
}

Object fixture_row_anchor(Object stock, const SurgeRowView *view)
{
    return stock == hud_root && view->row == hud_root ? hud_root : NULL;
}

bool fixture_layout_changed(Object owner_hud, const SurgeRowView *view)
{
    assert(owner_hud == hud && view->count == shown_cells);
    return layout_dirty;
}

bool fixture_row_update(Object module, Object owner_hud, Object root, Object title, Object const *entries,
                        int count, Object equipped, Object queued, const char *caption, int hover, SurgeRowView *view)
{
    assert(module == image_data && owner_hud == hud && root == hud_root && title == title_element);
    assert(count > 0 && (hover < 0 || hover < count) && !strcmp(caption, "Queued"));
    ++row_writes;
    row_equipped = equipped;
    row_queued = queued;
    shown_cells = count;
    view->row = hud_root;
    view->count = count;
    layout_dirty = false;
    view->queued_label_visible = false;
    for (int i = 0; i < count; ++i)
        if (queued == entries[i] && caption_space) view->queued_label_visible = true;
    memcpy(view->cells, entries, (size_t)count * sizeof(Object));
    return true;
}

void fixture_row_hide(Object root)
{
    assert(root == hud_root);
    shown_cells = 0;
}

SurgeRowHit fixture_row_hit(Object module, Object manager, Object anchor, Object row,
                            Object const *cells, int count)
{
    assert(module == image_data && manager == owner && (anchor == hud_root || anchor == title_element));
    assert(row == hud_root && cells && count == shown_cells);
    return (SurgeRowHit){.over_row = pointer_cell >= -1, .cell = pointer_cell < 0 || pointer_cell >= count ? -1 : pointer_cell};
}
static int language(Object languages)
{
    assert(languages == game + 0x1feb920);
    return 0;
}

static bool capture_hud(Object element, char **value)
{
    assert(element == title_element && strlen(*value) < sizeof hud_title);
    strcpy(hud_title, *value);
    return true;
}

SurgeRowHit fixture_wheel_hit(Object module, Object manager, Object title, Object row, Object const *cells,
                              int count, bool test_title)
{
    SurgeRowHit hit = {.cell = -1};
    if (row && count) hit = fixture_row_hit(module, manager, title, row, cells, count);
    hit.over_title = test_title && !hit.over_row && hovering;
    return hit;
}

bool fixture_panel_update(Object module, Object root, Object title, bool expanded,
                          const char *queued, const char *heading, const char *body)
{
    assert(module == image_data && root == hud_root && title == title_element);
    snprintf(hud_queue, sizeof hud_queue, "%s", queued ? queued : "");
    snprintf(hud_heading, sizeof hud_heading, "%s", heading ? heading : "");
    snprintf(hud_details, sizeof hud_details, "%s", body ? body : "");
    details_visible = expanded;
    ++panel_writes;
    return true;
}

void fixture_panel_hide(Object root)
{
    assert(root == hud_root);
    *hud_queue = *hud_heading = *hud_details = 0;
    details_visible = false;
}

static void committed_hud(void)
{
    void *language_methods[21] = {0}, *text_methods[5] = {0};
    game = image_data;
    language_methods[20] = (void *)language;
    *(void **)(game + 0x1feb920) = language_methods;
    hud_root[0x78] = 1;
    *(Object *)(owner + 0) = hud_actor;
    *(Object *)(wheel_controller + 0x48) = hud_actor;
    *(Object *)(player + 0x48) = hud_actor;
    *(Object *)(hud_config + 0x70) = hud_root;
    player_for_index = fixture_player;
    hud_parts = fixture_hud_parts;
    hud_find = fixture_find;
    *(Object *)(hud + 0x18) = owner;
    *(Object *)(hud + 0xb0) = combat;
    *(Object *)(hud + 0xe8) = hud_root;
    *(Object *)(hud + 0xf0) = title_element;
    find_component = wheel_component;
    set_text = capture_hud;
    text_methods[4] = (void *)plain;
    *(void **)name = *(void **)ordinary = text_methods;
    *(Object *)(rewards[3] + 0x28) = ordinary;
    *(Object *)(rewards[3] + 0x30) = name;
    *(int *)(level + 0x20) = 0;
    assert(toggle_reward(combat, rewards[2])); /* Clear the earlier fixture's remaining entry. */
    assert(toggle_reward(combat, rewards[3]) && toggle_reward(combat, rewards[0]));
    assert(ref_at(combat, 0x68) == rewards[0]);
    *(Object *)(hud + 0xb8) = rewards[0]; /* Value sent by the native equip event. */
    update_display(hud);
    assert(shown_cells == 2 && row_equipped == rewards[0] && row_queued == NULL);
    assert(favourites.view.cells[0] == rewards[0] && favourites.view.cells[1] == rewards[3]);
    assert(!details_visible && !*hud_queue && strstr(hud_title, "Ranged Master I "));
    hovering = true;
    update_display(hud);
    assert(details_visible && !strcmp(hud_heading, "Ranged Master I"));
    assert(!strcmp(hud_details, "Boost ranged weapon damage."));
    unsigned writes = panel_writes;
    update_display(hud);
    assert(panel_writes == writes); /* Stationary pointer does not rebuild the panel. */
    *(int *)(title_element + 0x248) = 19;
    update_display(hud);
    assert(details_visible && panel_writes == writes + 1);
    atomic_store(&prompt_device, controller_device);
    update_display(hud);
    assert(!details_visible && !*hud_details);

    running = true;
    cycle_shortlist(combat, 1);
    update_display(hud);
    assert(running && ref_at(combat, 0x68) == rewards[0] && requested_reward(combat) == rewards[3]);
    assert(!details_visible && !*hud_queue && row_equipped == rewards[0] && row_queued == rewards[3]);
    assert(strstr(hud_title, "Ranged Master I "));
    caption_space = false;
    layout_dirty = true;
    update_display(hud);
    assert(strstr(hud_queue,"Queued") && strstr(hud_queue,"Boost ranged weapon damage. II"));
    caption_space = true;
    layout_dirty = true;
    update_display(hud);
    assert(!*hud_queue && favourites.view.queued_label_visible);
    atomic_store(&prompt_device, keyboard_device);
    hovering = false;
    pointer_cell = 1;
    update_display(hud);
    assert(details_visible && !strcmp(hud_heading, "Boost ranged weapon damage. II") && !strcmp(hud_details, "Ranged Master"));
    pointer_cell = 0;
    update_display(hud);
    assert(details_visible && !strcmp(hud_heading, "Ranged Master I") && row_queued == rewards[3]);
    pointer_cell = -1;
    update_display(hud);
    assert(row_probe(wheel_controller) == -1 && !details_visible && !*hud_details && !*hud_queue);
    pointer_cell = 0;
    assert(row_probe(wheel_controller) == 0);
    row_select(wheel_controller, 0); /* Click the running surge to cancel the queue. */
    pointer_cell = -2;
    update_display(hud);
    assert(running && !combat[0x60] && !*hud_queue);
    cycle_shortlist(combat, 1);
    finish_effect();
    *(Object *)(hud + 0xb8) = ref_at(combat, 0x68);
    update_display(hud);
    assert(strstr(hud_title, "Boost ranged weapon damage. II ") && !*hud_queue);
    cycle_shortlist(combat, -1); /* New input also works after expiry. */
    *(Object *)(hud + 0xb8) = ref_at(combat, 0x68);
    update_display(hud);
    assert(!combat[0x60] && strstr(hud_title, "Ranged Master I "));

    running = true;
    request(combat, NULL);
    update_display(hud);
    assert(!strcmp(hud_queue, "Queued  —") && strstr(hud_title, "Ranged Master I "));
    finish_effect();
    *(Object *)(hud + 0xb8) = ref_at(combat, 0x68);
    update_display(hud);
    assert(!details_visible && !*hud_queue);
    /* An empty equipped slot can still show learned favourites on another save. */
    hud_root[0x78] = 0;
    pointer_cell = 1;
    update_display(hud);
    assert(!row_equipped && shown_cells == 2 && details_visible && !strcmp(hud_heading, "Boost ranged weapon damage. II"));
    unsigned before = request_count;
    assert(row_probe(wheel_controller) == 1);
    ranks[3] = 0;
    row_select(wheel_controller, 1);
    assert(request_count == before); /* A tile that lost its learned rank cannot equip. */
    ranks[3] = 2;
    assert(row_probe(wheel_controller) == 1);
    row_select(wheel_controller, 1);
    assert(request_count == before + 1 && ref_at(combat, 0x68) == rewards[3]);
    assert(row_probe(wheel_controller) == 1);
    row_select(wheel_controller, 1);
    assert(request_count == before + 1); /* Already equipped. */
    pointer_cell = -2;
    hud_root[0x78] = 1;
    /* Overshield's native stop-on-switch case can publish the next event at once. */
    running = stop_on_switch = true;
    *(Object *)(combat + 0x68) = rewards[0];
    request(combat, rewards[3]);
    assert(!running && !combat[0x60]);
    *(Object *)(hud + 0xb8) = ref_at(combat, 0x68);
    update_display(hud);
    assert(!details_visible && !*hud_queue && strstr(hud_title, " II "));
    hovering = true;
    update_display(hud);
    assert(details_visible && !strcmp(hud_heading, "Boost ranged weapon damage. II"));
    wheel_controller[0xa0] = 1;
    update_display(hud);
    assert(!details_visible && !*hud_queue && !strcmp(hud_title, "Boost ranged weapon damage."));
    assert(!shown_cells && row_probe(wheel_controller) == -2);
    strcpy(hud_details, "Previously visible on this HUD");
    hovering = false;
    wheel_controller[0xa0] = 0;
    update_display(hud);
    assert(!details_visible && !*hud_details);
    pointer_cell = 1;
    assert(row_probe(wheel_controller) == 1);
    *(Object *)(rewards[2] + 0x28) = name;
    *(Object *)(rewards[2] + 0x30) = ordinary;
    assert(toggle_reward(combat, rewards[2]));
    unsigned saved_count = request_count;
    row_select(wheel_controller, 1);
    assert(request_count == saved_count); /* Membership changed since hit testing. */
    *(Object *)(hud + 0xb8) = ref_at(combat, 0x68);
    update_display(hud);
    assert(shown_cells == 3 && favourites.view.cells[1] == rewards[2]);
    pointer_cell = 0;
    assert(row_probe(wheel_controller) == 0);
    row_select(wheel_controller, 0);
    *(Object *)(hud + 0xb8) = ref_at(combat, 0x68);
    update_display(hud);
    saved_count = request_count;
    pointer_cell = 2;
    update_display(hud);
    assert(details_visible && request_count == saved_count);
    assert(row_probe(wheel_controller) == 2);
    row_select(wheel_controller, 2);
    assert(request_count == saved_count + 1 && ref_at(combat, 0x68) == rewards[3]);
    pointer_cell = 0;
    assert(row_probe(wheel_controller) == 0);
    ++*(uint64_t *)(wheel_controller + 0x98);
    row_select(wheel_controller, 0);
    assert(request_count == saved_count + 1); /* Previous opening cannot be replayed. */
    stop_on_switch = false;
}

/* Map the installed file as read-only data. Compare the unrelocated handler
   pointer using its preferred base. No game code runs in this fixture. */
static void executable_sites(const char *path)
{
    HANDLE file = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE,
                              NULL, OPEN_EXISTING, 0, NULL);
    assert(file != INVALID_HANDLE_VALUE);
    HANDLE map = CreateFileMappingW(file, NULL, PAGE_READONLY | SEC_IMAGE_NO_EXECUTE, 0, 0, NULL);
    assert(map);
    Object image = MapViewOfFile(map, FILE_MAP_READ, 0, 0, 0);
    assert(image);
    IMAGE_DOS_HEADER *dos = (void *)image;
    IMAGE_NT_HEADERS64 *pe = (void *)(image + dos->e_lfanew);
    assert(pe->Signature == IMAGE_NT_SIGNATURE && matching_sites(image, pe->OptionalHeader.ImageBase));
    assert(skill_menu_matches(image, pe->OptionalHeader.ImageBase));
    assert(wheel_sound_matches(image, pe->OptionalHeader.ImageBase));
    assert(surge_hover_matches(image));
    assert(row_input_matches(image));
    test_valor_row_input_sites(image);
    UnmapViewOfFile(image);
    CloseHandle(map);
    CloseHandle(file);
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    executable_sites(argv[1]);
    test_skill_rollback();
    test_wheel_sound();
    test_valor_panel();
    test_valor_hover();
    test_valor_row();
    test_valor_row_input();
    assert(!strcmp(skill_menu_unequip_text(1), "Unequip"));
    assert(!strcmp(skill_menu_unequip_text(8), u8"取消裝備"));
    assert(!strcmp(skill_menu_unequip_text(26), u8"卸下"));
    assert(!strcmp(skill_menu_unequip_text(100), "Unequip"));
    begin_shortlist();
    selection();
    input_edges();
    descriptions();
    committed_hud();
    damaged_shortlist();
    assert(DeleteFileW(list_path) && RemoveDirectoryW(test_folder));
    puts("Passed native sites, favourites, direct clicks, row geometry, input isolation, deferred equip, rank text and audio.");
    return 0;
}
