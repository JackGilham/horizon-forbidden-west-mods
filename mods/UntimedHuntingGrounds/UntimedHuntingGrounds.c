#include "../GameBuild.h"

static const char *enable_hunting_medals(BYTE *game)
{
    static const BYTE success_gate[] = {0x80,0xfb,0x03,0x0f,0x85,0x3e,0x01,0x00,0x00};
    static const BYTE gold_resource[] = {0x4c,0x8b,0x80,0xc8,0,0,0,0x4d,0x85,0xc0,0x74,0x44};
    static const BYTE gold_decision[] = {0xc5,0xf8,0x2f,0xc6,0x72,0x0f,0x48,0x8b,0x03,
                                         0xc7,0x40,0x48,0x03,0,0,0,0xe9,0xb7,0,0,0};
    const IMAGE_DOS_HEADER *dos = (const IMAGE_DOS_HEADER *)game;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew < (LONG)sizeof *dos || dos->e_lfanew > 0x800)
        return "Skipped: unexpected game image.";
    const IMAGE_NT_HEADERS64 *pe = (const IMAGE_NT_HEADERS64 *)(game + dos->e_lfanew);
    if (pe->Signature != IMAGE_NT_SIGNATURE || pe->FileHeader.Machine != IMAGE_FILE_MACHINE_AMD64 ||
        pe->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC ||
        pe->FileHeader.TimeDateStamp != 0x667b1777 || pe->OptionalHeader.SizeOfImage != 0x949f000)
        return "Skipped: unsupported game build.";
    if (*(void **)(game + 0x1911618) != game + 0xe63d80 ||
        memcmp(game + 0xe63dac, success_gate, sizeof success_gate) ||
        memcmp(game + 0xe63de3, gold_resource, sizeof gold_resource) ||
        memcmp(game + 0xe63e17, gold_decision, sizeof gold_decision))
        return "Skipped: another change overlaps Hunting Grounds scoring.";

    /* Change the late-finish branch distance to zero. Both paths now reach the game's
       own gold award. Failure, elapsed time, and the highest-medal payout loop are separate. */
    volatile char *distance = (volatile char *)(game + 0xe63e1c);
    DWORD previous, ignored;
    if (!VirtualProtect((void *)distance, 1, PAGE_EXECUTE_READWRITE | PAGE_TARGETS_NO_UPDATE, &previous))
        return "Skipped: Windows denied access to Hunting Grounds scoring.";
    const char *status = "Skipped: Hunting Grounds scoring changed during startup.";
    if (__sync_val_compare_and_swap(distance, 15, 0) == 15) {
        status = "Active: successful Hunting Grounds trials receive Full Stripes.";
        if (!FlushInstructionCache(GetCurrentProcess(), (const void *)distance, 1)) {
            status = "Skipped: could not synchronize the change.";
            if (__sync_val_compare_and_swap(distance, 0, 15) != 0 ||
                !FlushInstructionCache(GetCurrentProcess(), (const void *)distance, 1))
                status = "Restart the game: the original scoring rule could not be restored.";
        }
    }
    if (previous & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY))
        previous |= PAGE_TARGETS_NO_UPDATE;
    if (!VirtualProtect((void *)distance, 1, previous, &ignored) &&
        !VirtualProtect((void *)distance, 1, previous, &ignored))
        status = "Restart the game: Windows could not restore the code page protection.";
    return status;
}

static void on_win_main(void)
{
    BYTE *game = supported_image();
    if (game)
        (void)enable_hunting_medals(game);
}

__declspec(dllexport) void plugin_initialize(struct LoaderCallbacks *callbacks)
{
    if (callbacks)
        callbacks->on_win_main = on_win_main;
}
