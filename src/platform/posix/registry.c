#include "internal.h"
#include "system_alloc.h"

/* The game's registry lives in its settings file through the shim. These weak versions only
 * let programs without the shim link; they behave like an empty registry. */

RR95_WEAK LONG WINAPI RegOpenKeyExA(HKEY key, LPCSTR sub_key, DWORD options, REGSAM access, PHKEY out)
{
    (void)key, (void)sub_key, (void)options, (void)access;
    if (out) *out = NULL;
    return ERROR_FILE_NOT_FOUND;
}

LONG WINAPI RegOpenKeyA(HKEY key, LPCSTR sub_key, PHKEY out)
{
    return RegOpenKeyExA(key, sub_key, 0, KEY_ALL_ACCESS, out);
}

RR95_WEAK LONG WINAPI RegCreateKeyExA(HKEY key, LPCSTR sub_key, DWORD reserved, LPSTR class_name, DWORD options,
                                      REGSAM access, LPSECURITY_ATTRIBUTES security, PHKEY out, LPDWORD disposition)
{
    (void)key, (void)sub_key, (void)reserved, (void)class_name, (void)options, (void)access, (void)security;
    if (out) *out = NULL;
    if (disposition) *disposition = 0;
    return ERROR_ACCESS_DENIED;
}

LONG WINAPI RegCreateKeyA(HKEY key, LPCSTR sub_key, PHKEY out)
{
    return RegCreateKeyExA(key, sub_key, 0, NULL, 0, KEY_ALL_ACCESS, NULL, out, NULL);
}

RR95_WEAK LONG WINAPI RegQueryValueExA(HKEY key, LPCSTR name, LPDWORD reserved, LPDWORD type, LPBYTE data,
                                       LPDWORD size)
{
    (void)key, (void)name, (void)reserved, (void)type, (void)data, (void)size;
    return ERROR_FILE_NOT_FOUND;
}

RR95_WEAK LONG WINAPI RegSetValueExA(HKEY key, LPCSTR name, DWORD reserved, DWORD type, const BYTE *data, DWORD size)
{
    (void)key, (void)name, (void)reserved, (void)type, (void)data, (void)size;
    return ERROR_ACCESS_DENIED;
}

LONG WINAPI RegGetValueA(HKEY key, LPCSTR sub_key, LPCSTR value, DWORD flags, LPDWORD type, PVOID data, LPDWORD size)
{
    (void)key, (void)sub_key, (void)value, (void)flags, (void)type, (void)data, (void)size;
    return ERROR_FILE_NOT_FOUND;
}

LONG WINAPI RegDeleteValueA(HKEY key, LPCSTR name)
{
    (void)key, (void)name;
    return ERROR_FILE_NOT_FOUND;
}

RR95_WEAK LONG WINAPI RegDeleteKeyA(HKEY key, LPCSTR sub_key)
{
    (void)key, (void)sub_key;
    return ERROR_FILE_NOT_FOUND;
}

RR95_WEAK LONG WINAPI RegEnumKeyExA(HKEY key, DWORD index, LPSTR name, LPDWORD name_size, LPDWORD reserved,
                                    LPSTR class_name, LPDWORD class_size, PFILETIME last_write)
{
    (void)key, (void)index, (void)name, (void)name_size, (void)reserved, (void)class_name, (void)class_size;
    (void)last_write;
    return ERROR_NO_MORE_ITEMS;
}

RR95_WEAK LONG WINAPI RegEnumValueA(HKEY key, DWORD index, LPSTR name, LPDWORD name_size, LPDWORD reserved,
                                    LPDWORD type, LPBYTE data, LPDWORD data_size)
{
    (void)key, (void)index, (void)name, (void)name_size, (void)reserved, (void)type, (void)data, (void)data_size;
    return ERROR_NO_MORE_ITEMS;
}

RR95_WEAK LONG WINAPI RegFlushKey(HKEY key)
{
    (void)key;
    return ERROR_SUCCESS;
}

RR95_WEAK LONG WINAPI RegCloseKey(HKEY key)
{
    (void)key;
    return ERROR_SUCCESS;
}
