#include <stdio.h>
#include <string.h>
#include "../src/shim/shim.h"

static unsigned tick_calls, module_calls;

static DWORD WINAPI shim_GetTickCount(void)
{
    ++tick_calls;
    return UINT32_C(0xfedcba98);
}
SHIM_IMPORT(GetTickCount, 0);

static HMODULE WINAPI shim_GetModuleHandleA(LPCSTR name)
{
    ++module_calls;
    if (!name || strcmp(name, "rr95-import-test") != 0) return NULL;
    /* Exercise the upper pointer bits on x64, without dereferencing the handle. */
#if UINTPTR_MAX > UINT32_MAX
    return (HMODULE)(uintptr_t)UINT64_C(0x123456789abcdef0);
#else
    return (HMODULE)(uintptr_t)UINT32_C(0x12345678);
#endif
}
SHIM_IMPORT(GetModuleHandleA, 4);

int main(void)
{
    HMODULE expected = shim_GetModuleHandleA("rr95-import-test");
    module_calls = 0;
    if (GetTickCount() != UINT32_C(0xfedcba98) || tick_calls != 1 ||
        GetModuleHandleA("rr95-import-test") != expected || module_calls != 1) {
        fputs("Win32 calls did not bind to the architecture's shim import slots.\n", stderr);
        return 1;
    }
    puts("Win32 import interception preserves arguments and pointer-sized return values.");
    return 0;
}
