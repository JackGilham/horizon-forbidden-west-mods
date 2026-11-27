#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../ModSettings/ControlsView.h"
#include "../ModSettings/MenuModel.h"

static int inside, editing, on, saved, reject, opens, closes;
static char value[9000], notes[1300];
static const char *status;
void ms_open(void) { ++opens; inside = editing = 0; status = ""; }
void ms_close(void) { ++closes; }
int ms_count(void) { return inside ? 2 : 11; }
const char *ms_title(void) { return inside ? "Settings" : "Mods"; }
const char *ms_status(void) { return status; }
MsRow ms_row(int index)
{
    if (!inside) return (MsRow){"Mod", "", "Group notes", MS_GROUP};
    if (index == 1) return (MsRow){"<material>", value, notes, MS_VALUE};
    return (MsRow){"Enabled", on ? "YES" : "NO", "A true/false setting", MS_BOOLEAN};
}
enum MsResult ms_activate(int index)
{
    if (!inside) { inside = 1; return MS_UPDATED; }
    if (index == 0) { on = !on; ++saved; return MS_UPDATED; }
    editing = 1;
    return MS_EDIT;
}
const char *ms_edit_value(void) { return value; }
enum MsResult ms_commit(const char *s)
{
    assert(editing);
    if (reject) { status = "File changed"; return MS_EDIT; }
    assert(strlen(s) < sizeof value);
    strcpy(value, s); ++saved; editing = 0;
    return MS_UPDATED;
}
void ms_cancel_edit(void) { editing = 0; status = ""; }
int ms_back(void) { if (!inside) return 0; inside = 0; return 1; }

static void accept(int i) { assert(mc_view_accept(i)); }
static const char *row(int i) { return mc_view_text(MC_ROW_TEXT, i); }

int main(void)
{
    memset(notes, 'a', sizeof notes - 1);
    memcpy(notes + 1210, "LAST SENTENCE", 13);
    memset(value, 'v', 8150); value[8150] = 0;
    assert(mc_view_bool(MC_ROW_VISIBLE, 0)); /* First focus before pane open. */
    mc_view_open(); mc_view_open(); assert(opens == 1);
    assert(!mc_view_back());
    accept(9); assert(mc_view_focus_slot() == 0 && mc_view_bool(MC_ROW_VISIBLE, 8));
    accept(1); assert(inside);
    assert(!mc_view_adjust(1, 1));
    assert(mc_view_adjust(0, 1) && saved == 1 && on);
    assert(mc_view_adjust(0, 1) && saved == 1 && on);
    assert(mc_view_adjust(0, 0) && saved == 2 && !on);
    accept(0); assert(on && saved == 3);
    assert(strstr(mc_view_text(MC_ROW_VALUE, 0), "On"));
    assert(strchr(row(1), '<') == NULL && strstr(row(1), "material"));
    assert(mc_view_select(1));
    accept(11);
    while (*row(1) && !strstr(mc_view_text(MC_COMMENT, 0), "LAST SENTENCE")) accept(1);
    assert(strstr(mc_view_text(MC_COMMENT, 0), "LAST SENTENCE"));
    assert(mc_view_back());
    accept(1); assert(editing && !strcmp(row(0), "New value") && mc_view_focus_slot() == 0);
    assert(strstr(mc_view_text(MC_TITLE, 0), "Edit ") && mc_view_bool(MC_ROW_VALUE_VISIBLE,0));
    assert(strstr(mc_view_text(MC_ROW_VALUE,0), "‹") && strstr(mc_view_text(MC_ROW_VALUE,0), "…"));
    accept(0); assert(editing && saved == 3);
    accept(1); assert(strlen(value) == 8150 && !editing);
    accept(1); assert(mc_view_key('4'));
    assert(!strcmp(mc_view_text(MC_ROW_VALUE,0), "4│"));
    reject = 1; accept(1); assert(editing && strstr(mc_view_text(MC_COMMENT,0), "File changed"));
    assert(mc_view_back()); assert(strlen(value) == 8150 && !editing); reject = 0;
    accept(1); accept(3); accept(4); /* Unicode U+1F98A. */
    accept(0); accept(1); accept(1); accept(7); accept(1); accept(1);
    accept(1); accept(0); accept(1); accept(2); accept(2);
    assert(!strcmp(row(0), "New value")); accept(1);
    assert(!strcmp(value, "\xf0\x9f\xa6\x8a"));
    accept(1); assert(mc_view_key(MK_END) && mc_view_key(MK_ERASE_LEFT));
    assert(strstr(mc_view_text(MC_ROW_VALUE,0), "(empty)"));
    accept(1); assert(!value[0]); /* Delete a four-byte scalar once. */
    accept(1); assert(mc_view_key('1') && mc_view_key('2') && mc_view_key('0'));
    assert(mc_view_key(MK_ENTER) && !strcmp(value, "120"));
    accept(1); assert(strstr(mc_view_text(MC_COMMENT, 0), "For a controller"));
    assert(mc_view_key('q') && mc_view_key('e') && !strcmp(mc_view_text(MC_ROW_VALUE,0), "qe│"));
    int before_cancel = saved;
    assert(mc_view_select(2) && mc_view_key(MK_ENTER));
    assert(!editing && saved == before_cancel && !strcmp(value, "120"));
    accept(1); assert(mc_view_select(3) && mc_view_key(MK_ENTER));
    assert(editing && !mc_view_typing() && !strcmp(row(0), "Numbers and signs") && saved == before_cancel);
    assert(mc_view_back() && mc_view_typing());
    assert(mc_view_key('6') && mc_view_select(1) && mc_view_key(MK_ENTER));
    assert(saved == before_cancel + 1 && !strcmp(value, "6"));
    accept(1); assert(mc_view_select(11) && mc_view_key(MK_ENTER));
    assert(editing && !mc_view_typing() && saved == before_cancel + 1);
    assert(mc_view_back() && mc_view_typing() && mc_view_key(MK_CANCEL));
    accept(1); assert(mc_view_key('9') && mc_view_key(MK_CANCEL) && !strcmp(value, "6"));
    accept(1); assert(mc_view_key(MK_HOME) && mc_view_key(0x1f98a) && mc_view_key(MK_END));
    assert(mc_view_key(MK_SELECT_ALL) && mc_view_key('5') && mc_view_key(MK_ENTER) && !strcmp(value, "5"));
    assert(mc_view_back() && !inside && mc_view_focus_slot() == 1);
    assert(mc_view_bool(MC_ROW_VISIBLE, 8) && !mc_view_bool(MC_ROW_VISIBLE, 9));
    mc_view_close(); assert(closes == 1);
    puts("Native menu view: navigation, booleans, notes, editor, conflict, Unicode and closure passed.");
    return 0;
}
