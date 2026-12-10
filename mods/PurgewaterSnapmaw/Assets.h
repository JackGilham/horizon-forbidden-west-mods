#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#define PWS_SNAPMAW_STREAM "package.40.00.core.stream"
#define PWS_WIDEMAW_STREAM "package.40.01.core.stream"
#define PWS_WIDE_LITERAL(s) L##s
#define PWS_WIDEN(s) PWS_WIDE_LITERAL(s)

/* Both locations are explicit so the exact same installer can run in a scratch directory. */
BOOL pws_prepare(HMODULE resources, const wchar_t *stock, const wchar_t *private_dir);
void pws_log(const char *format, ...);
