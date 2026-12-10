#pragma once
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

/* The bootstrap calls this once when playtest logging is enabled, with the
   image it verified. A telemetry failure only disables event observation. */
BOOL pws_enable_telemetry(BYTE *verified_image);

/* Provided by the playtest log writer. */
void pws_log(const char *format, ...);
