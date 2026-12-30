#pragma once

/* Only complete instruction windows from the supported build. Acquire all
   pages before changing any of a solver's velocity reads or writes. */
typedef struct {
    BYTE *address;
    const BYTE *expected;
    size_t length;
    BYTE replacement[40];
    DWORD protection;
} Site;

static bool apply_sites(Site *sites, size_t count)
{
    for (size_t i = 0; i < count; ++i) {
        Site *s = &sites[i];
        if (s->length > sizeof s->replacement || memcmp(s->address, s->expected, s->length))
            return false;
    }
    size_t writable = 0;
    while (writable < count) {
        Site *s = &sites[writable];
        if (!VirtualProtect(s->address, s->length, PAGE_EXECUTE_READWRITE | PAGE_TARGETS_NO_UPDATE, &s->protection))
            break;
        ++writable;
    }
    bool ok = writable == count;
    if (ok) {
        for (size_t i = 0; i < count; ++i) {
            Site *s = &sites[i];
            memcpy(s->address, s->replacement, s->length);
            if (!FlushInstructionCache(GetCurrentProcess(), s->address, s->length)) {
                ok = false;
                for (size_t j = 0; j <= i; ++j) {
                    Site *undo = &sites[j];
                    memcpy(undo->address, undo->expected, undo->length);
                    FlushInstructionCache(GetCurrentProcess(), undo->address, undo->length);
                }
                break;
            }
        }
    }
    /* Two windows can share one page. Restore the original protection last. */
    while (writable) {
        Site *s = &sites[--writable];
        DWORD ignored, protection = s->protection | PAGE_TARGETS_NO_UPDATE;
        if (!VirtualProtect(s->address, s->length, protection, &ignored) &&
            !VirtualProtect(s->address, s->length, protection, &ignored))
            ok = false;
    }
    return ok;
}

#define SITE(rva, bytes) {.address = image + (rva), .expected = (const BYTE *)(bytes), .length = sizeof(bytes) - 1}
#define MATCH(rva, bytes) (!memcmp(image + (rva), (bytes), sizeof(bytes) - 1))
