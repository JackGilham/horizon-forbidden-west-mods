#include "../ValorSurgeSwitcher/RowInput.c"
#undef NDEBUG
#include <assert.h>

static _Alignas(16) unsigned char test_controller[0xa8], actor[0x20], player[0x78];
static _Alignas(16) unsigned char input[0x48c8], message[0x18], settings[0xd0], axis[0x30];
static int cell, clicks, hovered, action, received, expected_cell;
static bool close_wheel, present_outfit, outfit_equipped, mouse_owned, clicked_cell;

static Object test_player(int index) { assert(!index); return player; }
static int test_probe(Object controller) { assert(controller == test_controller); return cell; }
static void test_select(Object controller, int which)
{
    assert(controller == test_controller && which == expected_cell);
    ++clicks;
}

static void test_stock_tick(Object controller, Object event)
{
    assert(event == message);
    mouse_owned = row_input_owns_mouse(controller);
    clicked_cell = row_input_clicked_cell(controller);
    if (!close_wheel) {
        if (!row_skips_hover(controller, input)) ++hovered;
    } else *(uint64_t *)(controller + 0x98) = closed_time;
    received = row_close_action(controller, action);
    /* Outfit Wheel 0.1.2 only commits for a normal close with action 6 or 7. */
    if (present_outfit && close_wheel && (received == 6 || received == 7)) outfit_equipped = true;
}

static void tick(int over, bool down, int command, bool closing)
{
    cell = over;
    input[0x4660 + mouse_one] = (unsigned char)down;
    action = command;
    close_wheel = closing;
    wheel_tick(test_controller, message);
    assert(!row_input_owns_mouse(test_controller) && !row_input_clicked_cell(test_controller));
}

void test_valor_row_input(void)
{
    local_player = test_player;
    probe_row = test_probe;
    select_row = test_select;
    stock_tick = test_stock_tick;
    *(Object *)(test_controller + 0x48) = actor;
    *(Object *)(player + 0x48) = actor;
    *(Object *)(message + 0x10) = input;
    *(Object *)(input + 0x4870) = settings;
    *(Object *)(settings + 0x88) = axis;
    settings[0xc0] = 1;
    input[0x4640 + 0x1b8] = 1;
    for (int outfit = 0; outfit < 2; ++outfit) {
        present_outfit = outfit != 0;
        outfit_equipped = false;
        clicks = hovered = 0;
        *(uint64_t *)(test_controller + 0x98) = 150;
        tick(0, true, 0, false); /* already held on opening */
        assert(!clicks && !mouse_owned && !hovered && *(int *)(input + 0x48b4) == 2);
        tick(0, false, 0, false);
        expected_cell = 2;
        tick(2, true, 0, false);
        assert(clicks == 1 && mouse_owned && clicked_cell && !hovered);
        Object claim = input + 0x2aa8 + mouse_one*24;
        assert(claim[0] == 3 && !ptr(claim, 8) && !claim[0x10]);
        assert(!claim[-24] && !claim[24]);
        tick(3, true, 12, false); /* same press, distinct non-close action */
        assert(clicks == 1 && !clicked_cell && received == 12 && !hovered);
        tick(outside, true, 6, false); /* dragged over weapon/outfit */
        assert(mouse_owned && received == 6 && !hovered);
        tick(outside, false, 6, true); /* both buttons released on this input tick */
        assert(mouse_owned && received == 0 && !outfit_equipped);

        *(uint64_t *)(test_controller + 0x98) = 152;
        tick(outside, false, 0, false);
        tick(-1, true, 0, false);
        assert(clicks == 1 && mouse_owned && !clicked_cell);
        tick(-1, false, 7, true); /* gutter or no weapon sector */
        assert(received == 0 && !outfit_equipped);

        *(uint64_t *)(test_controller + 0x98) = 153;
        tick(outside, false, 0, false);
        tick(1, false, 7, true); /* release over icon without clicking */
        assert(!mouse_owned && received == 0 && !outfit_equipped);

        *(uint64_t *)(test_controller + 0x98) = 154;
        tick(outside, false, 0, false);
        tick(1, false, 5, true); /* non-selection/forced action remains stock */
        assert(received == 5);
        *(uint64_t *)(test_controller + 0x98) = 155;
        tick(outside, false, 0, false);
        tick(outside, false, 6, true);
        assert(received == 6 && outfit_equipped == present_outfit);
        *(uint64_t *)(test_controller + 0x98) = 156;
        tick(outside, false, 0, false);
        tick(2, true, 0, false);
        assert(clicked_cell);
        int was_hovered = hovered;
        input[0x4640 + 0x1b8] = 0;
        tick(2, true, 0, false); /* controller took over during a Mouse1 drag */
        assert(hovered == was_hovered + 1 && mouse_owned && !clicked_cell);
        tick(2, true, 6, true);
        assert(received == 6 && !clicked_cell);
        input[0x4640 + 0x1b8] = 1;
    }
    probe_row = NULL;
}

/* Install the three MinHook detours on private copies of the two relevant
   executable pages. Check the adjacent bytes inspected by Outfit Wheel and
   its real CALL addresses before and after installation. */
void test_valor_row_input_sites(const unsigned char *stock)
{
    assert(row_input_matches(stock));
    Object copy = VirtualAlloc(NULL, 0x1364000, MEM_RESERVE, PAGE_NOACCESS);
    assert(copy);
    const int pages[] = {0x1226000, 0x1363000};
    for (size_t i = 0; i < ARRAYSIZE(pages); ++i) {
        Object page = copy + pages[i];
        assert(VirtualAlloc(page, 4096, MEM_COMMIT, PAGE_READWRITE));
        memcpy(page, stock + pages[i], 4096);
        DWORD old;
        assert(VirtualProtect(page, 4096, PAGE_EXECUTE_READ, &old));
    }
    MH_STATUS init = MH_Initialize();
    assert(init == MH_OK || init == MH_ERROR_ALREADY_INITIALIZED);
    assert(row_input_prepare(copy, test_probe, test_select));
    assert(row_input_queue() && MH_ApplyQueued() == MH_OK);
    assert(memcmp(copy + 0x1226360, stock + 0x1226360, 5));
    assert(memcmp(copy + 0x1226bc2, stock + 0x1226bc2, 5));
    assert(memcmp(copy + 0x1226d5f, stock + 0x1226d5f, 5));
    assert(!memcmp(copy + 0x1226369, stock + 0x1226369, 15));
    assert(!memcmp(copy + 0x1226bc8, stock + 0x1226bc8, 5));
    assert(!memcmp(copy + 0x1226d66, stock + 0x1226d66, 5));
    row_input_remove();
    assert(!image && !memcmp(copy + 0x1226000, stock + 0x1226000, 4096));
    if (init == MH_OK) assert(MH_Uninitialize() == MH_OK);
    assert(VirtualFree(copy, 0, MEM_RELEASE));
}

#ifdef VALOR_ROW_INPUT_STANDALONE
int main(int argc, char **argv)
{
    test_valor_row_input();
    if (argc == 2) {
        HANDLE file = CreateFileA(argv[1], GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE,
                                  NULL, OPEN_EXISTING, 0, NULL);
        assert(file != INVALID_HANDLE_VALUE);
        HANDLE mapping = CreateFileMappingW(file, NULL, PAGE_READONLY | SEC_IMAGE_NO_EXECUTE, 0, 0, NULL);
        assert(mapping);
        Object stock = MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, 0);
        assert(stock);
        test_valor_row_input_sites(stock);
        assert(UnmapViewOfFile(stock) && CloseHandle(mapping) && CloseHandle(file));
    }
    return 0;
}
#endif
