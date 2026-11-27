#pragma once
#include "GameBuild.h"

/* HFW passes a borrowed Array<Ref<RTTIRefObject>> to each asset-load observer.
   Objects and array storage belong to the streaming system for this callback. */
struct AssetGroup {
    int length;
    int capacity;
    BYTE **objects;
};
typedef void (*GroupLoaded)(void *manager, const struct AssetGroup *group);
static GroupLoaded previous_group_loaded;
static void observe_group(const struct AssetGroup *group);

__declspec(dllexport) void HFWRangeOnLoadGroup(void *manager, const struct AssetGroup *group)
{
    if (previous_group_loaded)
        previous_group_loaded(manager, group);
    if (!group || !group->objects || group->length < 0 || group->length > group->capacity)
        return;
    observe_group(group);
}

/* The loader calls us before WinMain, prior to creation of the streaming manager.
   Install only over the original no-op or the other range mod's observer. */
static BOOL subscribe_assets(BYTE *game, const wchar_t *sibling)
{
    void **events = (void **)(game + 0x188a870);
    if (events[0] != game + 0x6ae940 || events[1] != game + 0x6ae980)
        return FALSE;
    if (previous_group_loaded)
        return TRUE;
    void *seen = events[2];
    if (seen == (void *)&HFWRangeOnLoadGroup)
        return TRUE;
    if (seen != game + 0x42700) {
        HMODULE module = GetModuleHandleW(sibling);
        if (!module || !seen || seen != (void *)GetProcAddress(module, "HFWRangeOnLoadGroup"))
            return FALSE;
    }
    DWORD protection, ignored;
    if (!VirtualProtect(&events[2], sizeof events[2], PAGE_READWRITE, &protection))
        return FALSE;
    previous_group_loaded = (GroupLoaded)seen;
    BOOL installed = InterlockedCompareExchangePointer(&events[2],
        (void *)&HFWRangeOnLoadGroup, seen) == seen;
    if (!installed)
        previous_group_loaded = NULL;
    if (!VirtualProtect(&events[2], sizeof events[2], protection, &ignored))
        return VirtualProtect(&events[2], sizeof events[2], protection, &ignored) && installed;
    return installed;
}
