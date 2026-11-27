#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ControlsView.h"
#include "MenuModel.h"

enum Screen { BROWSE, EDIT, EDIT_TOOLS, ALPHABET, CHARACTER, CODE, HEX_DIGIT, NOTE_TEXT };
enum { PAGE = 8, PREVIOUS = 8, NEXT = 9, UP = 10 };
enum { SAVE, CANCEL, TYPE, ERASE_LEFT, ERASE_RIGHT, LEFT, RIGHT, START, END, CLEAR, PASTE };
typedef struct Position { int first, selected; } Position;

static int opened, selected, first, depth;
static Position trail[16];
static enum Screen screen;
static int note_index, edit_slot;
static int note_slot;
static size_t note_offset, note_end;
static enum Screen note_return;
static char *draft;
static size_t length, capacity, cursor;
static int selected_all;
static char editor_name[240], editor_comment[420];
static const char *notice;
static int alphabet, letter_page, hex_page;
static unsigned codepoint, digits;
static char labels[MC_ROWS][400], heading[300], detail[1000];
static char draft_preview[800];
/* 0 = a non-boolean row, -1 = off, 1 = on. */
static signed char toggles[MC_ROWS];
static const char *const alphabets[] = {
    "012345.-6789+", "abcdefghijklmnopqrstuvwxyz", "ABCDEFGHIJKLMNOPQRSTUVWXYZ",
    " !\"#$%&'()*+,-./:;<=>?@[\\]^_`{|}~"
};
static const char *const alphabet_names[] = {
    "Numbers and signs", "Lowercase letters", "Uppercase letters", "Spaces and symbols"
};

/* Limits apply to displayed previews only. The staged UTF-8 string is independent.
   Use fullwidth punctuation for markup delimiters in native rich-text controls. */
static size_t next_boundary(const char *s, size_t at, size_t limit)
{
    if (at >= limit) return limit;
    ++at;
    while (at < limit && ((unsigned char)s[at] & 0xc0) == 0x80) ++at;
    return at;
}

static size_t previous_boundary(const char *s, size_t at)
{
    if (!at) return 0;
    --at;
    while (at && ((unsigned char)s[at] & 0xc0) == 0x80) --at;
    return at;
}

static const char *printable(unsigned char c)
{
    switch (c) {
    case '<': return "＜"; case '>': return "＞"; case '&': return "＆";
    case '{': return "｛"; case '}': return "｝"; case '[': return "［"; case ']': return "］";
    case '\r': case '\n': case '\t': return " ";
    default: return c < 32 || c == 127 ? "�" : NULL;
    }
}

static void append(char *out, size_t size, const char *text, size_t count)
{
    size_t used = strlen(out);
    for (size_t i = 0; i < count;) {
        size_t end = next_boundary(text, i, count);
        const char *sub = printable((unsigned char)text[i]);
        size_t bytes = sub ? strlen(sub) : end - i;
        if (bytes >= size - used) {
            if (size - used > 3) memcpy(out + used, "…", 4);
            return;
        }
        memcpy(out + used, sub ? sub : text + i, bytes);
        used += bytes;
        out[used] = 0;
        i = end;
    }
}

static void add(char *out, size_t size, const char *s)
{
    if (s) append(out, size, s, strlen(s));
}

static void separator(char *out, size_t size)
{
    if (*out) add(out, size, "   ·   ");
}

static int reserve(size_t n)
{
    if (n < capacity) return 1;
    if (n == SIZE_MAX) return 0;
    size_t wanted = n < SIZE_MAX / 2 ? n + n / 2 + 1 : n + 1;
    char *p = realloc(draft, wanted);
    if (!p) return 0;
    draft = p;
    capacity = wanted;
    return 1;
}

static void insert(const char *text, size_t count)
{
    size_t keep = selected_all ? 0 : length;
    if (count > SIZE_MAX - keep || !reserve(keep + count)) {
        notice = "Unable to allocate space for the value.";
        return;
    }
    if (selected_all) { length = cursor = 0; draft[0] = 0; selected_all = 0; }
    memmove(draft + cursor + count, draft + cursor, length - cursor + 1);
    memcpy(draft + cursor, text, count);
    cursor += count;
    length += count;
}

static void discard(void)
{
    free(draft);
    draft = NULL;
    length = capacity = cursor = 0;
    notice = NULL;
    screen = BROWSE;
}

static int begin_edit(const char *key, const char *comment)
{
    const char *value = ms_edit_value();
    if (!value) return 0;
    size_t n = strlen(value);
    if (!reserve(n)) return 0;
    memcpy(draft, value, n + 1);
    length = cursor = n;
    selected_all = 1;
    editor_name[0] = editor_comment[0] = 0;
    add(editor_name, sizeof editor_name, key);
    add(editor_comment, sizeof editor_comment, comment);
    screen = EDIT;
    return 1;
}

static void paste(void)
{
    if (!OpenClipboard(NULL)) { notice = "Clipboard unavailable."; return; }
    HANDLE h = GetClipboardData(CF_UNICODETEXT);
    const wchar_t *w = h ? GlobalLock(h) : NULL;
    if (!w) { CloseClipboard(); notice = "The clipboard contains no text."; return; }
    size_t limit = GlobalSize(h) / sizeof *w, n = 0;
    while (n < limit && w[n] && w[n] != L'\r' && w[n] != L'\n') ++n;
    if (n >= limit || n > INT_MAX || w[n]) {
        notice = "Paste a single line of text.";
    } else if (n) {
        int size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, w, (int)n, NULL, 0, NULL, NULL);
        char *utf8 = size > 0 ? malloc((size_t)size) : NULL;
        if (utf8 && WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, w, (int)n, utf8, size, NULL, NULL) == size)
            insert(utf8, (size_t)size);
        else
            notice = "Clipboard text could not be read.";
        free(utf8);
    }
    GlobalUnlock(h);
    CloseClipboard();
}

static void update_editor(void)
{
    static const char *const edit_items[] = {
        "Save value", "Cancel", "Insert character", "Delete previous character",
        "Delete next character", "Move cursor left", "Move cursor right",
        "Move to start", "Move to end", "Clear value", "Paste at cursor"
    };
    add(heading, sizeof heading, "Edit ");
    add(heading, sizeof heading, editor_name);
    if (screen == EDIT) {
        add(labels[0], sizeof labels[0], "New value");
        add(labels[1], sizeof labels[1], "Save value");
        add(labels[2], sizeof labels[2], "Cancel");
        add(labels[3], sizeof labels[3], "Controller keyboard");
        if (strlen(editor_comment) > 180) add(labels[11], sizeof labels[11], "Read full note");
    } else if (screen == EDIT_TOOLS) {
        for (size_t i = 0; i < sizeof edit_items / sizeof *edit_items; ++i)
            add(labels[i], sizeof labels[i], edit_items[i]);
        if (strlen(editor_comment) > 180) add(labels[11], sizeof labels[11], "Read full note");
    } else if (screen == ALPHABET) {
        for (int i = 0; i < 4; ++i) add(labels[i], sizeof labels[i], alphabet_names[i]);
        add(labels[4], sizeof labels[4], "Unicode code point");
        add(labels[5], sizeof labels[5], "Cursor and clipboard");
        add(labels[UP], sizeof labels[UP], "Back to editor");
    } else if (screen == CHARACTER) {
        size_t n = strlen(alphabets[alphabet]);
        for (int i = 0; i < PAGE && (size_t)(letter_page + i) < n; ++i) {
            char c = alphabets[alphabet][letter_page + i];
            if (c == ' ') add(labels[i], sizeof labels[i], "Space");
            else append(labels[i], sizeof labels[i], &c, 1);
        }
        if (letter_page) add(labels[PREVIOUS], sizeof labels[PREVIOUS], "Previous characters");
        if ((size_t)(letter_page + PAGE) < n) add(labels[NEXT], sizeof labels[NEXT], "More characters");
        add(labels[UP], sizeof labels[UP], "Back to character sets");
        add(labels[11], sizeof labels[11], "Back to editor");
    } else if (screen == CODE) {
        if (digits < 6) {
            add(labels[0], sizeof labels[0], "Add hex digit 0–7");
            add(labels[1], sizeof labels[1], "Add hex digit 8–F");
        }
        if (digits) {
            snprintf(labels[2], sizeof labels[2], "Insert U+%04X", codepoint);
            add(labels[3], sizeof labels[3], "Delete last digit");
        }
        add(labels[UP], sizeof labels[UP], "Back to character sets");
    } else {
        for (int i = 0; i < 8; ++i) snprintf(labels[i], sizeof labels[i], "%X", (unsigned)(i + hex_page));
        add(labels[UP], sizeof labels[UP], "Back to code point");
    }
    size_t start = cursor, end = cursor;
    int side = screen == EDIT ? 9 : 32;
    for (int i = 0; i < side && start; ++i) start = previous_boundary(draft, start);
    for (int i = 0; i < side && end < length; ++i) end = next_boundary(draft, end, length);
    if (selected_all) {
        start = end = 0;
        for (int i = 0; i < 2 * side && end < length; ++i) end = next_boundary(draft, end, length);
    }
    if (start) add(draft_preview, sizeof draft_preview, "…");
    if (selected_all) {
        add(draft_preview, sizeof draft_preview, "‹");
        append(draft_preview, sizeof draft_preview, draft, end);
        add(draft_preview, sizeof draft_preview, "›");
    } else {
        append(draft_preview, sizeof draft_preview, draft + start, cursor - start);
        add(draft_preview, sizeof draft_preview, "│");
        append(draft_preview, sizeof draft_preview, draft + cursor, end - cursor);
    }
    if (end < length) add(draft_preview, sizeof draft_preview, "…");
    if (!length) add(draft_preview, sizeof draft_preview, "  (empty)");
    if (screen == EDIT) {
        if (!selected) {
            add(detail, sizeof detail, selected_all ? "Type to replace the selected value. " : "");
            add(detail, sizeof detail, "Enter saves. Esc cancels. For a controller, choose Controller keyboard.");
        } else {
            add(detail, sizeof detail, "Enter activates the highlighted command. Esc cancels the edit.");
        }
    } else {
        add(detail, sizeof detail, "New value   ");
        add(detail, sizeof detail, draft_preview);
    }
    if (screen == CODE || screen == HEX_DIGIT) {
        char code[24];
        snprintf(code, sizeof code, "U+%0*X", digits ? (int)digits : 1, codepoint);
        separator(detail, sizeof detail);
        add(detail, sizeof detail, code);
    }
    if (notice && *notice) { separator(detail, sizeof detail); add(detail, sizeof detail, notice); }
    if (*editor_comment) { separator(detail, sizeof detail); add(detail, sizeof detail, editor_comment); }
}

static void update_notes(void)
{
    MsRow r = ms_row(note_index);
    add(heading, sizeof heading, r.label);
    const char *text = r.comment ? r.comment : "";
    size_t n = strlen(text);
    if (note_offset > n) note_offset = 0;
    note_end = note_offset;
    for (int i = 0; i < 185 && note_end < n; ++i) note_end = next_boundary(text, note_end, n);
    append(detail, sizeof detail, text + note_offset, note_end - note_offset);
    if (note_offset) add(labels[0], sizeof labels[0], "Previous page");
    if (note_end < n) add(labels[1], sizeof labels[1], "Next page");
    add(labels[UP], sizeof labels[UP], "Back");
}

static void draw(void)
{
    memset(labels, 0, sizeof labels);
    memset(toggles, 0, sizeof toggles);
    heading[0] = detail[0] = draft_preview[0] = 0;
    if (!opened) return;
    if (screen == NOTE_TEXT) { update_notes(); return; }
    if (screen != BROWSE) { update_editor(); return; }
    int count = ms_count();
    if (first >= count) first = count > 0 ? ((count - 1) / PAGE) * PAGE : 0;
    add(heading, sizeof heading, ms_title());
    for (int slot = 0; slot < PAGE && slot < count - first; ++slot) {
        MsRow row = ms_row(first + slot);
        add(labels[slot], sizeof labels[slot], row.label);
        if (row.kind == MS_BOOLEAN) {
            const char *v = row.value;
            int on = v && (!strcmp(v, "1") || !_stricmp(v, "on") || !_stricmp(v, "true") ||
                           !_stricmp(v, "enabled") || !_stricmp(v, "yes"));
            toggles[slot] = on ? 1 : -1;
        } else if (row.value && *row.value) {
            separator(labels[slot], sizeof labels[slot]);
            add(labels[slot], sizeof labels[slot], row.value);
        }
        if (slot == selected) note_slot = slot;
        if (slot == (selected == 11 ? note_slot : selected) && row.comment) {
            add(detail, sizeof detail, row.comment);
            if (strlen(row.comment) > 180) add(labels[11], sizeof labels[11], "Read full note");
        }
    }
    if (first) add(labels[PREVIOUS], sizeof labels[PREVIOUS], "Previous page");
    if (count - first > PAGE) add(labels[NEXT], sizeof labels[NEXT], "Next page");
    if (depth) add(labels[UP], sizeof labels[UP], "Back");
    const char *status = notice ? notice : ms_status();
    if (status && *status) { separator(detail, sizeof detail); add(detail, sizeof detail, status); }
    if (!depth) { separator(detail, sizeof detail); add(detail, sizeof detail, "To enable or disable mods, close Horizon, change them in Vortex and deploy."); }
}

static void update(void)
{
    draw();
    if (opened && !labels[selected][0]) {
        for (int i = 0; i < MC_ROWS; ++i) if (labels[i][0]) { selected = i; break; }
        if (screen == BROWSE) draw();
    }
}

void mc_view_open(void)
{
    if (opened) return;
    ms_open();
    opened = 1;
    first = selected = depth = 0;
    update();
}

void mc_view_close(void)
{
    if (!opened) return;
    if (screen != BROWSE) ms_cancel_edit();
    discard();
    opened = 0;
    ms_close();
    update();
}

static void paste_codepoint(void)
{
    wchar_t w[2];
    int size = 1;
    if (!codepoint || codepoint > 0x10ffff || (codepoint >= 0xd800 && codepoint <= 0xdfff)
        || codepoint == 10 || codepoint == 13) {
        notice = "Choose a valid single-line Unicode character.";
        return;
    }
    if (codepoint < 0x10000) w[0] = (wchar_t)codepoint;
    else {
        w[0] = (wchar_t)(0xd800 + ((codepoint - 0x10000) >> 10));
        w[1] = (wchar_t)(0xdc00 + ((codepoint - 0x10000) & 0x3ff));
        size = 2;
    }
    char utf8[4];
    int n = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, w, size, utf8, sizeof utf8, NULL, NULL);
    if (n > 0) { insert(utf8, (size_t)n); if (!notice) screen = EDIT; }
}

static void accept_editor(int slot)
{
    if (screen == EDIT && slot == TYPE) { screen = ALPHABET; return; }
    if (screen == EDIT || screen == EDIT_TOOLS) {
        size_t a = cursor, b = cursor;
        switch (slot) {
        case SAVE:
            if (ms_commit(draft) == MS_UPDATED) discard();
            else notice = ms_status();
            break;
        case CANCEL: ms_cancel_edit(); discard(); break;
        case TYPE: screen = ALPHABET; break;
        case ERASE_LEFT: case ERASE_RIGHT:
            if (selected_all) { a = 0; b = length; }
            else if (slot == ERASE_LEFT) a = previous_boundary(draft, a);
            else b = next_boundary(draft, b, length);
            selected_all = 0; break;
        case LEFT: cursor = selected_all ? 0 : previous_boundary(draft, cursor); selected_all = 0; break;
        case RIGHT: cursor = selected_all ? length : next_boundary(draft, cursor, length); selected_all = 0; break;
        case START: cursor = 0; selected_all = 0; break;
        case END: cursor = length; selected_all = 0; break;
        case CLEAR: length = cursor = 0; selected_all = 0; draft[0] = 0; break;
        case PASTE: paste(); break;
        case 11:
            note_index = first + edit_slot;
            note_return = screen; note_offset = 0; screen = NOTE_TEXT; break;
        }
        if (a != b) {
            memmove(draft + a, draft + b, length - b + 1);
            length -= b - a;
            cursor = a;
        }
    } else if (screen == ALPHABET) {
        if (slot == UP) screen = EDIT;
        else if (slot == 5) screen = EDIT_TOOLS;
        else if (slot == 4) { digits = codepoint = 0; screen = CODE; }
        else if (slot < 4) { alphabet = slot; letter_page = 0; screen = CHARACTER; }
    } else if (screen == CHARACTER) {
        if (slot == UP) screen = ALPHABET;
        else if (slot == 11) screen = EDIT;
        else if (slot == PREVIOUS) letter_page -= PAGE;
        else if (slot == NEXT) letter_page += PAGE;
        else if (slot < PAGE) insert(alphabets[alphabet] + letter_page + slot, 1);
    } else if (screen == CODE) {
        if (slot == UP) screen = ALPHABET;
        else if (slot == 0 || slot == 1) { hex_page = slot * 8; screen = HEX_DIGIT; }
        else if (slot == 2) paste_codepoint();
        else if (slot == 3) { codepoint >>= 4; --digits; }
    } else {
        if (slot < PAGE) { codepoint = (codepoint << 4) | (unsigned)(slot + hex_page); ++digits; }
        screen = CODE;
    }
}

int mc_view_select(int slot)
{
    if (!opened || slot < 0 || slot >= MC_ROWS || selected == slot || !labels[slot][0]) return 0;
    selected = slot;
    update();
    return 1;
}

int mc_view_accept(int slot)
{
    if (!opened || slot < 0 || slot >= MC_ROWS || !labels[slot][0]) return 0;
    selected = slot;
    notice = NULL;
    enum Screen previous = screen;
    if (screen == NOTE_TEXT) {
        if (slot == UP) return mc_view_back();
        if (slot == 1) note_offset = note_end;
        else {
            MsRow row = ms_row(note_index);
            for (int i = 0; i < 185 && note_offset; ++i) note_offset = previous_boundary(row.comment, note_offset);
        }
    } else if (screen == EDIT && slot < 4) {
        /* The field takes keyboard input immediately. Clicking it only
           focuses it. The remaining three rows are explicit commands. */
        if (slot > 0) accept_editor(slot - 1);
    } else if (screen != BROWSE) accept_editor(slot);
    else if (slot == PREVIOUS) first -= PAGE;
    else if (slot == NEXT) first += PAGE;
    else if (slot == UP) return mc_view_back();
    else if (slot == 11) {
        note_index = first + note_slot; note_offset = 0; note_return = BROWSE; screen = NOTE_TEXT;
    }
    else {
        MsRow row = ms_row(first + slot);
        enum MsKind kind = row.kind;
        char key[sizeof editor_name] = {0}, comment[sizeof editor_comment] = {0};
        if (kind == MS_VALUE) { add(key, sizeof key, row.label); add(comment, sizeof comment, row.comment); }
        enum MsResult result = ms_activate(first + slot);
        if (result == MS_EDIT) {
            edit_slot = slot;
            if (!begin_edit(key, comment)) {
                ms_cancel_edit(); notice = "Unable to open the value for editing.";
            }
        }
        if (result == MS_UPDATED && kind == MS_GROUP) {
            if (depth < (int)(sizeof trail / sizeof *trail)) trail[depth++] = (Position){first, selected};
            first = selected = 0;
        }
    }
    if (screen != previous)
        selected = screen == BROWSE && (previous == EDIT || previous == EDIT_TOOLS) ? edit_slot : 0;
    else if (screen == BROWSE && (slot == PREVIOUS || slot == NEXT)) selected = 0;
    update();
    return 1;
}

int mc_view_back(void)
{
    if (!opened) return 0;
    notice = NULL;
    switch (screen) {
    case NOTE_TEXT: screen = note_return; selected = screen == BROWSE ? note_index - first : 11; break;
    case HEX_DIGIT: screen = CODE; break;
    case CODE: case CHARACTER: screen = ALPHABET; break;
    case ALPHABET: screen = EDIT; break;
    case EDIT_TOOLS: screen = ALPHABET; break;
    case EDIT: ms_cancel_edit(); discard(); selected = edit_slot; break;
    case BROWSE:
        if (!ms_back()) return 0;
        if (depth) { Position pos = trail[--depth]; first = pos.first; selected = pos.selected; }
        break;
    }
    update();
    return 1;
}

int mc_view_adjust(int slot, int enabled)
{
    if (!opened || screen != BROWSE || slot < 0 || slot >= PAGE || !toggles[slot]) return 0;
    int on = toggles[slot] > 0;
    selected = slot;
    if (!!enabled != on) return mc_view_accept(slot);
    update();
    return 1;
}

const char *mc_view_text(enum McField field, int slot)
{
    switch (field) {
    case MC_TAB_LABEL: return "Mods";
    case MC_TITLE: return *heading ? heading : "Mods";
    case MC_COMMENT: return detail;
    case MC_ROW_VALUE:
        if (screen == EDIT && slot == 0) return draft_preview;
        if (slot < 0 || slot >= MC_ROWS || !toggles[slot]) return "";
        return toggles[slot] > 0 ? "‹  On  ›" : "‹  Off  ›";
    case MC_ROW_TEXT:
        if (!opened && slot == 0) return "Browse installed mods";
        return slot >= 0 && slot < MC_ROWS ? labels[slot] : "";
    default: return "";
    }
}

int mc_view_bool(enum McField field, int slot)
{
    if (!opened) return field == MC_ROW_VISIBLE && slot == 0;
    if (slot < 0 || slot >= MC_ROWS || !labels[slot][0]) return 0;
    if (field == MC_ROW_VALUE_VISIBLE) return toggles[slot] != 0 || (screen == EDIT && slot == 0);
    return field == MC_ROW_VISIBLE || (field == MC_ROW_FOCUSED && selected == slot);
}

int mc_view_focus_slot(void) { return selected; }

int mc_view_typing(void) { return opened && screen == EDIT; }

int mc_view_key(unsigned key)
{
    if (!mc_view_typing()) return 0;
    notice = NULL;
    if (key <= 0x10ffff) {
        if (key < 32 || key == 127 || (key >= 0xd800 && key <= 0xdfff)) return 0;
        char bytes[4];
        wchar_t w[2];
        int n = 1;
        if (key >= 0x10000) {
            w[0] = (wchar_t)(0xd800 + ((key - 0x10000) >> 10));
            w[1] = (wchar_t)(0xdc00 + ((key - 0x10000) & 1023));
            n = 2;
        } else w[0] = (wchar_t)key;
        int size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, w, n, bytes, sizeof bytes, NULL, NULL);
        if (size) insert(bytes, (size_t)size);
    } else if (key == MK_SELECT_ALL) selected_all = 1;
    else if (key == MK_INPUT_LOST) notice = "Input was interrupted. Check the value before saving.";
    else {
        static const int operations[] = {ERASE_LEFT, ERASE_RIGHT, LEFT, RIGHT, START, END};
        if (key <= MK_END) accept_editor(operations[key - MK_ERASE_LEFT]);
        else if (key == MK_PASTE) accept_editor(PASTE);
        else if (key == MK_ENTER) {
            if (selected) return mc_view_accept(selected);
            accept_editor(SAVE);
        }
        else if (key == MK_CANCEL) return mc_view_back();
        else return 0;
        if (screen == BROWSE) selected = edit_slot;
    }
    update();
    return 1;
}
