#include "../GameBuild.h"
#include "NativePane.h"

static void start(void)
{
    BYTE *game = supported_image();
    if (game)
        install_mod_pane(game);
}

__declspec(dllexport) void plugin_initialize(struct LoaderCallbacks *callbacks)
{
    if (callbacks)
        callbacks->on_win_main = start;
}
