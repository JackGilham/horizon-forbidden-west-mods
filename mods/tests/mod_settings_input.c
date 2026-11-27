/* Build as a console host in a new temporary folder containing only these
   fixture plugins. Exercise the release view, model and filesystem together. */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../ModSettings/ControlsView.h"

static int find_row(const char *prefix)
{
    for (int i = 0; i < MC_ROWS; ++i)
        if (!strncmp(mc_view_text(MC_ROW_TEXT, i), prefix, strlen(prefix))) return i;
    fprintf(stderr, "Missing '%s' in %s\n", prefix, mc_view_text(MC_TITLE, 0));
    return -1;
}
static void choose(const char *prefix)
{
    int row = find_row(prefix);
    assert(row >= 0 && mc_view_accept(row));
}
static void file_equals(const char *path, const char *expected)
{
    FILE *fp = fopen(path, "rb");
    char value[256];
    assert(fp);
    size_t n = fread(value, 1, sizeof value, fp);
    assert(n == strlen(expected) && !memcmp(value, expected, n));
    fclose(fp);
}
int main(void)
{
    const char *focus = "plugins/ExtendedFocus.ini", *third = "plugins/ThirdParty.ini";
    const char *start_focus = "[Rangefinder]\n; Display distance\nEnabled=1\n";
    const char *start_third = "[General]\n; Item count\nLimit=3\n";
    /* Only run on these exact fixture bytes. */
    file_equals(focus, start_focus);
    file_equals(third, start_third);
    mc_view_open();
    choose("Extended Focus");
    int row = find_row("Enabled");
    assert(row >= 0 && mc_view_bool(MC_ROW_VALUE_VISIBLE, row));
    assert(strstr(mc_view_text(MC_ROW_VALUE, row), "On"));
    assert(strstr(mc_view_text(MC_COMMENT, row), "Display distance"));
    assert(mc_view_adjust(row, 0));
    assert(strstr(mc_view_text(MC_ROW_VALUE, row), "Off"));
    file_equals(focus, "[Rangefinder]\n; Display distance\nEnabled=0\n");
    assert(mc_view_adjust(row, 1)); file_equals(focus, start_focus);
    assert(mc_view_back() && !mc_view_back());
    choose("Third Party");
    choose("Limit"); assert(mc_view_key('7') && mc_view_key(MK_ENTER));
    file_equals(third, "[General]\n; Item count\nLimit=7\n");
    choose("Limit"); assert(mc_view_key('0') && mc_view_key(MK_CANCEL));
    file_equals(third, "[General]\n; Item count\nLimit=7\n");
    choose("Limit"); assert(mc_view_key('q') && mc_view_key('e'));
    assert(mc_view_select(find_row("Cancel")) && mc_view_key(MK_ENTER));
    file_equals(third, "[General]\n; Item count\nLimit=7\n");
    mc_view_close(); mc_view_open();
    choose("Third Party");
    assert(strstr(mc_view_text(MC_ROW_TEXT, find_row("Limit")), "7"));
    mc_view_close();
    puts("Native input + real discovery, edit, Save, Cancel, Back and reopen passed.");
}
