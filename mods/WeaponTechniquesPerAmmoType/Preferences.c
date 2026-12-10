#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shlobj.h>
#include <stdint.h>
#include <string.h>
#include <wchar.h>
#include "Preferences.h"

/* Only deliberate changes on the wheel write to disk. Lookups from the
   gameplay/HUD threads are binary searches in this in-memory table. */
enum { max_choices = 384, hex_length = 32, row_length = 2 * hex_length + 2 };
enum Change { loaded, inherited, selected };
struct Entry {
    ItemId ammo, technique;
    enum Change change;
};
struct Table {
    struct Entry entries[max_choices];
    int count;
};
static struct Table choices;
static SRWLOCK state_lock = SRWLOCK_INIT, writer_lock = SRWLOCK_INIT;
static wchar_t path[MAX_PATH];
static const wchar_t section[] = L"Techniques";
static wchar_t rows[row_length * (max_choices + 1) + 1];
_Static_assert(sizeof rows <= 65535, "Windows profile section limit");

static int position(const struct Table *table, const ItemId *ammo)
{
    int lo = 0, hi = table->count;
    while (lo < hi) {
        int mid = lo + (hi - lo) / 2;
        if (memcmp(&table->entries[mid].ammo, ammo, sizeof *ammo) < 0)
            lo = mid + 1;
        else
            hi = mid;
    }
    return lo;
}

static BOOL same_key(const struct Table *table, int index, const ItemId *ammo)
{
    return index < table->count && !memcmp(&table->entries[index].ammo, ammo, sizeof *ammo);
}

static BOOL put(struct Table *table, const ItemId *ammo, const ItemId *technique, enum Change change)
{
    struct Entry *entries = table->entries;
    int i = position(table, ammo);
    if (same_key(table, i, ammo)) {
        if (change == inherited) return TRUE;
    } else {
        if (table->count == max_choices) return FALSE;
        memmove(&entries[i + 1], &entries[i], (size_t)(table->count - i) * sizeof entries[0]);
        ++table->count;
    }
    entries[i] = (struct Entry){*ammo, *technique, change};
    return TRUE;
}

static int nibble(wchar_t c)
{
    if (c >= L'0' && c <= L'9') return c - L'0';
    if (c >= L'a' && c <= L'f') return c - L'a' + 10;
    if (c >= L'A' && c <= L'F') return c - L'A' + 10;
    return -1;
}

static BOOL decode(const wchar_t *text, ItemId *id)
{
    for (size_t i = 0; i < sizeof id->bytes; ++i) {
        int hi = nibble(text[2*i]), lo = nibble(text[2*i+1]);
        if (hi < 0 || lo < 0) return FALSE;
        id->bytes[i] = (BYTE)((hi << 4) | lo);
    }
    return has_id(id);
}

static void encode(const ItemId *id, wchar_t *text)
{
    static const wchar_t hex[] = L"0123456789abcdef";
    for (size_t i = 0; i < sizeof id->bytes; ++i) {
        text[2*i] = hex[id->bytes[i] >> 4];
        text[2*i+1] = hex[id->bytes[i] & 15];
    }
    text[hex_length] = 0;
}

static BOOL read_choices(struct Table *table)
{
    table->count = 0;
    SetLastError(ERROR_SUCCESS);
    DWORD length = GetPrivateProfileSectionW(section, rows, ARRAYSIZE(rows), path);
    if (!length) {
        DWORD error = GetLastError();
        return error == ERROR_SUCCESS || error == ERROR_FILE_NOT_FOUND;
    }
    if (length >= ARRAYSIZE(rows) - 2) return FALSE;
    for (wchar_t *row = rows; *row; row += wcslen(row) + 1) {
        ItemId ammo, technique;
        if (wcslen(row) != 2 * hex_length + 1 || row[hex_length] != L'=' ||
            !decode(row, &ammo) || !decode(row + hex_length + 1, &technique) ||
            !put(table, &ammo, &technique, loaded)) return FALSE;
    }
    return TRUE;
}

static void load_choices(void)
{
    if (read_choices(&choices)) return;
    choices.count = 0;
    path[0] = 0;
}

void open_preferences(void)
{
    wchar_t local[MAX_PATH], folder[MAX_PATH];
    if (SHGetFolderPathW(NULL, CSIDL_LOCAL_APPDATA, NULL, SHGFP_TYPE_CURRENT, local) == S_OK &&
        swprintf(folder, ARRAYSIZE(folder), L"%ls\\HFW Weapon Techniques per Ammo Type", local) > 0 &&
        (CreateDirectoryW(folder, NULL) || GetLastError() == ERROR_ALREADY_EXISTS) &&
        swprintf(path, ARRAYSIZE(path), L"%ls\\choices.ini", folder) > 0) {
        load_choices();
        return;
    }
    path[0] = 0;
}

BOOL any_preferences(void)
{
    AcquireSRWLockShared(&state_lock);
    BOOL found = choices.count > 0;
    ReleaseSRWLockShared(&state_lock);
    return found;
}

BOOL preference_for(const ItemId *ammo, ItemId *technique)
{
    AcquireSRWLockShared(&state_lock);
    int i = position(&choices, ammo);
    BOOL found = same_key(&choices, i, ammo);
    if (found) *technique = choices.entries[i].technique;
    ReleaseSRWLockShared(&state_lock);
    return found;
}

/* Merge only session edits, so another running copy cannot overwrite a
   deliberate choice with an inherited default. Publish the changed arrow
   and its siblings in one Windows profile-section write. If saving fails,
   the pending edits stay in memory and the next selection retries them. */
static void save_changes(void)
{
    static struct Table merged;
    if (!read_choices(&merged)) return;
    for (int i = 0; i < choices.count; ++i) {
        const struct Entry *entry = &choices.entries[i];
        if (entry->change != loaded && !put(&merged, &entry->ammo, &entry->technique, entry->change))
            return;
    }
    wchar_t *out = rows;
    for (int i = 0; i < merged.count; ++i) {
        struct Entry *entry = &merged.entries[i];
        encode(&entry->ammo, out);
        out[hex_length] = L'=';
        encode(&entry->technique, out + hex_length + 1);
        out += row_length;
        entry->change = loaded;
    }
    *out = 0;
    if (!WritePrivateProfileSectionW(section, rows, path)) return;
    AcquireSRWLockExclusive(&state_lock);
    choices = merged;
    ReleaseSRWLockExclusive(&state_lock);
}

void remember_selection(const struct Selection *edit)
{
    if (!has_id(&edit->ammo) || !has_id(&edit->technique)) return;
    AcquireSRWLockExclusive(&writer_lock);
    struct Table updated = choices;
    BOOL fits = put(&updated, &edit->ammo, &edit->technique, selected);
    if (fits && has_id(&edit->previous_technique)) {
        for (int i = 0; i < edit->sibling_count; ++i)
            if (has_id(&edit->siblings[i]) &&
                !put(&updated, &edit->siblings[i], &edit->previous_technique, inherited))
                fits = FALSE;
    }
    if (!fits) {
        ReleaseSRWLockExclusive(&writer_lock);
        return;
    }
    AcquireSRWLockExclusive(&state_lock);
    choices = updated;
    ReleaseSRWLockExclusive(&state_lock);

    if (path[0]) {
        HANDLE mutex = CreateMutexW(NULL, FALSE, L"Local\\HFWWeaponTechniquesPerAmmoTypeChoices");
        if (mutex) {
            DWORD wait = WaitForSingleObject(mutex, 100);
            if (wait == WAIT_OBJECT_0 || wait == WAIT_ABANDONED) {
                save_changes();
                ReleaseMutex(mutex);
            }
            CloseHandle(mutex);
        }
    }
    ReleaseSRWLockExclusive(&writer_lock);
}
