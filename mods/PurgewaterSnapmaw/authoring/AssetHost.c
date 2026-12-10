/* Exercise the distributed DLL's embedded patches in a disposable directory.
 * Arguments: packaged DLL, installed stock package directory, scratch output. */
#include "../Assets.h"
#include <stdio.h>
#include <stdarg.h>

void pws_log(const char *format, ...)
{
    va_list args;
    va_start(args, format);
    vfprintf(stderr, format, args);
    va_end(args);
    fputc('\n', stderr);
}

int wmain(int argc, wchar_t **argv)
{
    if (argc != 4) return 2;
    HMODULE module = LoadLibraryExW(argv[1], NULL, LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE);
    if (!module) return 3;
    BOOL ok = pws_prepare(module, argv[2], argv[3]);
    FreeLibrary(module);
    return ok ? 0 : 1;
}
