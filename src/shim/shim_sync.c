#include "shim.h"

static FARPROC library_entry(const char *library, const char *name)
{
    HMODULE module = GetModuleHandleA(library);
    if (!module) {
        module = LoadLibraryExA(library, NULL, 0);
    }
    return module ? GetProcAddress(module, name) : NULL;
}

static HANDLE WINAPI shim_CreateEventA(LPSECURITY_ATTRIBUTES security, BOOL manual_reset, BOOL initial_state,
                                       LPCSTR name)
{
    static HANDLE (WINAPI *native)(LPSECURITY_ATTRIBUTES, BOOL, BOOL, LPCSTR);
    if (!native) {
        native = (void *)library_entry("kernel32.dll", "CreateEventA");
    }
    if (name) {
        shim_trace("event \"%s\" kept to this process", name);
    }
    return native(security, manual_reset, initial_state, NULL);
}
SHIM_IMPORT(CreateEventA, 16);

static HANDLE WINAPI shim_CreateSemaphoreA(LPSECURITY_ATTRIBUTES security, LONG initial_count, LONG maximum_count,
                                           LPCSTR name)
{
    static HANDLE (WINAPI *native)(LPSECURITY_ATTRIBUTES, LONG, LONG, LPCSTR);
    if (!native) {
        native = (void *)library_entry("kernel32.dll", "CreateSemaphoreA");
    }
    if (name) {
        shim_trace("semaphore \"%s\" kept to this process", name);
    }
    return native(security, initial_count, maximum_count, NULL);
}
SHIM_IMPORT(CreateSemaphoreA, 16);
