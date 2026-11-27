#pragma once
#include <windows.h>

#ifdef __cplusplus
extern "C" {
#endif
/* Call from the native loader's pre-main callback after checking GameBuild. */
BOOL install_mod_pane(BYTE *supported_image);
#ifdef __cplusplus
}
#endif
