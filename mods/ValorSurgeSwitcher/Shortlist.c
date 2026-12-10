#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shlobj.h>
#include <stdatomic.h>
#include <string.h>
#include <wchar.h>
#include "Shortlist.h"

/* One list per Windows account. Only stable CombatRewardResource IDs are
   persisted. Rank, charge and the equipped surge always belong to the save. */
static Shortlist current;
static SRWLOCK list_lock = SRWLOCK_INIT;
static atomic_uint revision;
static wchar_t list_folder[MAX_PATH], list_path[MAX_PATH];
static const DWORD format_tag = 0x31535748; /* HWS1 */

static int find_id(const Shortlist *list, const ItemId *id)
{
    for (DWORD i = 0; i < list->count; ++i)
        if (!memcmp(&list->ids[i], id, sizeof *id)) return (int)i;
    return -1;
}

bool shortlist_contains(const Shortlist *list, const ItemId *id)
{
    return find_id(list, id) >= 0;
}

bool is_shortlisted(const ItemId *id)
{
    AcquireSRWLockShared(&list_lock);
    bool found = shortlist_contains(&current, id);
    ReleaseSRWLockShared(&list_lock);
    return found;
}

static bool valid_id(const ItemId *id)
{
    static const ItemId empty = {{0}};
    return memcmp(id, &empty, sizeof *id) != 0;
}

static bool read_file(Shortlist *out)
{
    out->count = 0;
    HANDLE file = CreateFileW(list_path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE,
                              NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) return GetLastError() == ERROR_FILE_NOT_FOUND;
    DWORD header[2], bytes = 0;
    LARGE_INTEGER size;
    bool ok = GetFileSizeEx(file, &size) && ReadFile(file, header, sizeof header, &bytes, NULL) &&
              bytes == sizeof header && header[0] == format_tag && header[1] <= max_shortlist;
    if (ok) {
        DWORD wanted = header[1] * sizeof(ItemId);
        ok = size.QuadPart == (LONGLONG)(sizeof header + wanted) &&
             ReadFile(file, out->ids, wanted, &bytes, NULL) && bytes == wanted;
        for (DWORD i = 0; ok && i < header[1]; ++i) {
            ok = valid_id(&out->ids[i]) && !shortlist_contains(out, &out->ids[i]);
            ++out->count;
        }
    }
    CloseHandle(file);
    return ok;
}

static bool write_file(const Shortlist *list)
{
    wchar_t temp[MAX_PATH];
    if (!GetTempFileNameW(list_folder, L"vss", 0, temp)) return false;
    HANDLE file = CreateFileW(temp, GENERIC_WRITE, 0, NULL, TRUNCATE_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    bool ok = false;
    if (file != INVALID_HANDLE_VALUE) {
        DWORD bytes, length = list->count * sizeof(ItemId);
        DWORD header[] = {format_tag, list->count};
        ok = WriteFile(file, header, sizeof header, &bytes, NULL) && bytes == sizeof header &&
             WriteFile(file, list->ids, length, &bytes, NULL) && bytes == length && FlushFileBuffers(file);
        if (!CloseHandle(file)) ok = false;
        if (ok) ok = MoveFileExW(temp, list_path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
    }
    if (!ok) DeleteFileW(temp);
    return ok;
}

static void publish(const Shortlist *list)
{
    AcquireSRWLockExclusive(&list_lock);
    current = *list;
    atomic_fetch_add_explicit(&revision, 1, memory_order_release);
    ReleaseSRWLockExclusive(&list_lock);
}

static bool open_folder(const wchar_t *folder)
{
    if (wcslen(folder) + ARRAYSIZE(L"\\shortlist.dat") > ARRAYSIZE(list_path)) return false;
    if (!CreateDirectoryW(folder, NULL) && GetLastError() != ERROR_ALREADY_EXISTS) return false;
    wcscpy(list_folder, folder);
    swprintf(list_path, ARRAYSIZE(list_path), L"%ls\\shortlist.dat", folder);
    Shortlist list = {0};
    if (!read_file(&list)) return false;
    publish(&list);
    return true;
}

bool open_shortlist(void)
{
    wchar_t appdata[MAX_PATH], folder[MAX_PATH];
    if (SHGetFolderPathW(NULL, CSIDL_LOCAL_APPDATA, NULL, SHGFP_TYPE_CURRENT, appdata) != S_OK ||
        swprintf(folder, ARRAYSIZE(folder), L"%ls\\HFW Valor Surge Switcher", appdata) <= 0 ||
        !open_folder(folder)) {
        OutputDebugStringA("Valor Surge Switcher: could not load shortlist.");
        return false;
    }
    return true;
}

unsigned shortlist_revision(void)
{
    return atomic_load_explicit(&revision, memory_order_acquire);
}

unsigned read_shortlist(Shortlist *out)
{
    AcquireSRWLockShared(&list_lock);
    *out = current;
    unsigned value = shortlist_revision();
    ReleaseSRWLockShared(&list_lock);
    return value;
}

/* Commit the requested final membership against the latest complete file.
   A failed write must never trigger a potentially charge-losing equip. */
bool change_membership(const ItemId *id, bool selected)
{
    if (!list_path[0] || !valid_id(id)) return false;
    HANDLE mutex = CreateMutexW(NULL, FALSE, L"Local\\HFWValorSurgeSwitcherShortlist");
    if (!mutex) return false;
    DWORD acquired = WaitForSingleObject(mutex, 200);
    bool ok = false;
    if (acquired == WAIT_OBJECT_0 || acquired == WAIT_ABANDONED) {
        Shortlist list = {0};
        ok = read_file(&list);
        if (ok) {
            int i = find_id(&list, id);
            if (selected && i < 0) {
                if (list.count == max_shortlist) ok = false;
                else { list.ids[list.count++] = *id; ok = write_file(&list); }
            } else if (!selected && i >= 0) {
                --list.count;
                memmove(list.ids + i, list.ids + i + 1, (list.count - (DWORD)i) * sizeof *id);
                ok = write_file(&list);
            }
        }
        if (ok) publish(&list);
        ReleaseMutex(mutex);
    }
    CloseHandle(mutex);
    return ok;
}
