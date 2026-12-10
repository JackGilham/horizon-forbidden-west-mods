#include "../ValorSurgeSwitcher/DetailsPanel.c"
#undef NDEBUG
#include <assert.h>

static int font_changes;
static void fixture_font(Object label, int size) { *label = (BYTE)size; ++font_changes; }
static Size *fixture_size(Object label, Size *out)
{
    *out = (Size){296, *label * 50.0f};
    return out;
}

/* This fixture exercises the same resource ancestry and relative placement
   as group 4254. The game's executable and the player's HUD are untouched. */
void test_valor_panel(void)
{
    _Alignas(16) BYTE objects[6][0x100] = {0};
    _Alignas(16) BYTE configs[6][0x30] = {0};
    for (int i = 0; i < 6; ++i) {
        *(Object *)(objects[i] + 0x28) = configs[i];
        if (i < 5) *(Object *)(objects[i] + 0x40) = objects[i + 1];
    }
    memcpy(configs[0] + 8, valor_id, 16);
    memcpy(configs[3] + 8, wheel_id, 16);
    memcpy(configs[5] + 8, frame_id, 16);
    PanelHost host = locate(objects[0]);
    assert(host.wheel == objects[3] && host.frame == objects[5] && host.weapon_panel == objects[2]);
    configs[5][8] ^= 1;
    assert(!locate(objects[0]).wheel);
    assert(!locate(NULL).wheel);
    configs[5][8] ^= 1;
    /* Collapsing with no queued surge needs no new resources or engine call. */
    assert(surge_panel_update(objects[0], objects[0], NULL, false, "", "Surge", "Effects"));
    assert(!*(int *)(objects[3] + 0x48));
    image = NULL;

    char *text = compose(false, "Queued: Stealth Stalker", "Hunter's Mark III", "Effects");
    assert(text && !strcmp(text, "Queued: Stealth Stalker"));
    free(text);
    text = compose(true, "Queued: Empty", "Hunter's Mark III", "Summary\n<em>+30%</em>");
    assert(text && !strcmp(text, "Queued: Empty\n\nHunter's Mark III\nSummary\n<em>+30%</em>"));
    free(text);
    text = compose(true, NULL, "Hunter's Mark III", "Summary");
    assert(text && !strcmp(text, "Hunter's Mark III\nSummary"));
    free(text);

    PanelBox standard = panel_box((Size){1920,1080}, 320, 420.5f);
    assert(standard.left == 40 && standard.top == 96 && standard.size.height == 445);
    assert(standard.left + standard.size.width == 360);
    PanelBox large = panel_box((Size){1920,1080}, 320, 980);
    assert(large.top == 52 && large.top + large.size.height == 1056);

    BYTE size = 19;
    Size measured;
    fixture_size(&size, &measured);
    fit_height(&size, size, 960, &measured, fixture_font, fixture_size);
    assert(size == 19 && !font_changes);
    fit_height(&size, size, 749, &measured, fixture_font, fixture_size);
    assert(size == 14 && measured.height == 700 && font_changes <= 6);
    size = 128;
    fixture_size(&size, &measured);
    font_changes = 0;
    fit_height(&size, size, 50, &measured, fixture_font, fixture_size);
    assert(size == 1 && font_changes <= 8);
}
