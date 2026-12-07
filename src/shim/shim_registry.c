#include "shim.h"
#include "registry_defaults.h"
#include "pad_map.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { MAX_KEYS = 64, KEY_BASE = 0x52520000 };

static RRSettingsKey *keys[MAX_KEYS];
static char key_paths[MAX_KEYS][512];
static bool modified;
static CRITICAL_SECTION lock;
static bool lock_ready;

static const char *root_name(HKEY root)
{
    if (root == HKEY_LOCAL_MACHINE) return "HKEY_LOCAL_MACHINE";
    if (root == HKEY_CURRENT_USER) return "HKEY_CURRENT_USER";
    if (root == HKEY_CLASSES_ROOT) return "HKEY_CLASSES_ROOT";
    if (root == HKEY_USERS) return "HKEY_USERS";
    return NULL;
}

static int slot_of(HKEY key)
{
    uintptr_t value = (uintptr_t)key;
    if (value < KEY_BASE + 1 || value > KEY_BASE + MAX_KEYS) return -1;
    int slot = (int)(value - KEY_BASE - 1);
    return keys[slot] ? slot : -1;
}

static bool resolve_path(HKEY parent, const char *sub, char *out, size_t size)
{
    const char *base = root_name(parent);
    if (!base) {
        int slot = slot_of(parent);
        if (slot < 0) return false;
        base = key_paths[slot];
    }
    char buffer[1100];
    int written = sub && *sub ? snprintf(buffer, sizeof buffer, "%s\\%s", base, sub)
                              : snprintf(buffer, sizeof buffer, "%s", base);
    if (written < 0 || (size_t)written >= sizeof buffer) return false;
    size_t used = 0;
    for (const char *p = buffer; *p && used + 1 < size; ++p) {
        char c = *p == '/' ? '\\' : *p;
        if (c == '\\' && (used == 0 || out[used - 1] == '\\')) continue;
        out[used++] = c;
    }
    while (used && out[used - 1] == '\\') --used;
    out[used] = 0;
    return used > 0;
}

static LONG status_to_error(RRStatus status)
{
    switch (status) {
    case RR_OK: return ERROR_SUCCESS;
    case RR_ERROR_NOT_FOUND: return ERROR_FILE_NOT_FOUND;
    case RR_ERROR_BUFFER_SIZE: return ERROR_MORE_DATA;
    case RR_ERROR_MEMORY: return ERROR_NOT_ENOUGH_MEMORY;
    case RR_ERROR_ARGUMENT: return ERROR_INVALID_PARAMETER;
    default: return ERROR_GEN_FAILURE;
    }
}

static LONG open_key(HKEY parent, const char *sub, bool create, PHKEY out, DWORD *disposition)
{
    char path[512];
    if (!out) return ERROR_INVALID_PARAMETER;
    *out = NULL;
    if (!resolve_path(parent, sub, path, sizeof path)) return ERROR_INVALID_HANDLE;
    if (!lock_ready) return ERROR_INVALID_HANDLE;
    EnterCriticalSection(&lock);
    RRSettingsKey *handle = NULL;
    bool existed = rr_settings_open_key(g_shim.settings, path, false, &handle) == RR_OK;
    RRStatus status = existed ? RR_OK : RR_ERROR_NOT_FOUND;
    if (!existed && create) {
        status = rr_settings_open_key(g_shim.settings, path, true, &handle);
        if (status == RR_OK) modified = true;
    }
    LONG result = status_to_error(status);
    if (status == RR_OK) {
        result = ERROR_NOT_ENOUGH_MEMORY;
        for (int i = 0; i < MAX_KEYS; ++i) {
            if (!keys[i]) {
                keys[i] = handle;
                snprintf(key_paths[i], sizeof key_paths[i], "%s", path);
                *out = (HKEY)(uintptr_t)(KEY_BASE + 1 + i);
                result = ERROR_SUCCESS;
                break;
            }
        }
        if (result != ERROR_SUCCESS) rr_settings_close_key(handle);
        if (disposition) *disposition = existed ? REG_OPENED_EXISTING_KEY : REG_CREATED_NEW_KEY;
    }
    LeaveCriticalSection(&lock);
    shim_trace("registry open %s%s -> %ld", path, create ? " (create)" : "", result);
    return result;
}

static LONG WINAPI shim_RegOpenKeyExA(HKEY parent, LPCSTR sub, DWORD options, REGSAM sam, PHKEY out)
{
    (void)options; (void)sam;
    return open_key(parent, sub, false, out, NULL);
}
SHIM_IMPORT(RegOpenKeyExA, 20);

static LONG WINAPI shim_RegCreateKeyExA(HKEY parent, LPCSTR sub, DWORD reserved, LPSTR cls, DWORD options,
                                        REGSAM sam, LPSECURITY_ATTRIBUTES security, PHKEY out, LPDWORD disposition)
{
    (void)reserved; (void)cls; (void)options; (void)sam; (void)security;
    return open_key(parent, sub, true, out, disposition);
}
SHIM_IMPORT(RegCreateKeyExA, 36);

static LONG flush_store(void)
{
    if (!modified) return ERROR_SUCCESS;
    RRStatus status = rr_settings_flush(g_shim.settings);
    if (status != RR_OK) {
        shim_log("writing settings failed: %s", rr_settings_last_error(g_shim.settings));
        return ERROR_WRITE_FAULT;
    }
    modified = false;
    return ERROR_SUCCESS;
}

static LONG WINAPI shim_RegCloseKey(HKEY key)
{
    if (root_name(key)) return ERROR_SUCCESS;
    EnterCriticalSection(&lock);
    int slot = slot_of(key);
    LONG result = ERROR_INVALID_HANDLE;
    if (slot >= 0) {
        rr_settings_close_key(keys[slot]);
        keys[slot] = NULL;
        result = flush_store();
    }
    LeaveCriticalSection(&lock);
    return result;
}
SHIM_IMPORT(RegCloseKey, 4);

static LONG WINAPI shim_RegFlushKey(HKEY key)
{
    if (!root_name(key) && slot_of(key) < 0) return ERROR_INVALID_HANDLE;
    EnterCriticalSection(&lock);
    LONG result = flush_store();
    LeaveCriticalSection(&lock);
    return result;
}
SHIM_IMPORT(RegFlushKey, 4);

static DWORD reg_type_of(RRSettingType type)
{
    switch (type) {
    case RR_SETTING_STRING: return REG_SZ;
    case RR_SETTING_UINT32: return REG_DWORD;
    default: return REG_BINARY;
    }
}

static LONG WINAPI shim_RegQueryValueExA(HKEY key, LPCSTR name, LPDWORD reserved, LPDWORD type, LPBYTE data,
                                         LPDWORD bytes)
{
    (void)reserved;
    if (data && !bytes) return ERROR_INVALID_PARAMETER;
    EnterCriticalSection(&lock);
    int slot = slot_of(key);
    LONG result = ERROR_INVALID_HANDLE;
    if (slot >= 0) {
        RRSettingType kind;
        size_t size = bytes ? *bytes : 0;
        RRStatus status = rr_settings_get(keys[slot], name ? name : "", &kind, data, &size);
        result = status_to_error(status);
        if (status == RR_OK || status == RR_ERROR_BUFFER_SIZE) {
            if (type) *type = reg_type_of(kind);
            if (bytes) *bytes = (DWORD)size;
        }
        if (status == RR_OK && data && size >= RR_CONTROL_BYTES && kind == RR_SETTING_BINARY && name &&
            !_stricmp(name, "Controls") && !_stricmp(key_paths[slot], RR95_GAME_KEY) &&
            rr_pad_apply_default_bindings(data)) {
            shim_log("Controls: no joystick bindings of the player's own, so the game reads the pad layout");
        }
        shim_trace("registry query %s\\%s -> %ld (%u bytes)", key_paths[slot], name ? name : "", result,
                   (unsigned)size);
    }
    LeaveCriticalSection(&lock);
    return result;
}
SHIM_IMPORT(RegQueryValueExA, 24);

static LONG WINAPI shim_RegSetValueExA(HKEY key, LPCSTR name, DWORD reserved, DWORD type, const BYTE *data,
                                       DWORD bytes)
{
    (void)reserved;
    RRSettingType kind;
    switch (type) {
    case REG_SZ: kind = RR_SETTING_STRING; break;
    case REG_DWORD: kind = RR_SETTING_UINT32; break;
    case REG_BINARY: kind = RR_SETTING_BINARY; break;
    default:
        shim_not_implemented("RegSetValueExA", "value types other than REG_SZ, REG_DWORD and REG_BINARY");
        return ERROR_INVALID_PARAMETER;
    }
    EnterCriticalSection(&lock);
    int slot = slot_of(key);
    LONG result = ERROR_INVALID_HANDLE;
    if (slot >= 0) {
        RRStatus status = rr_settings_set(keys[slot], name ? name : "", kind, data, bytes);
        result = status_to_error(status);
        if (status == RR_OK) modified = true;
        shim_trace("registry set %s\\%s (%lu bytes) -> %ld", key_paths[slot], name ? name : "", bytes, result);
    }
    LeaveCriticalSection(&lock);
    return result;
}
SHIM_IMPORT(RegSetValueExA, 24);

static LONG WINAPI shim_RegDeleteKeyA(HKEY parent, LPCSTR sub)
{
    char path[512];
    if (!sub || !*sub) return ERROR_INVALID_PARAMETER;
    if (!resolve_path(parent, sub, path, sizeof path)) return ERROR_INVALID_HANDLE;
    EnterCriticalSection(&lock);
    RRStatus status = rr_settings_delete_key(g_shim.settings, path);
    if (status == RR_OK) modified = true;
    LeaveCriticalSection(&lock);
    return status_to_error(status);
}
SHIM_IMPORT(RegDeleteKeyA, 8);

static LONG WINAPI shim_RegEnumKeyExA(HKEY key, DWORD index, LPSTR name, LPDWORD name_bytes, LPDWORD reserved,
                                      LPSTR cls, LPDWORD cls_bytes, PFILETIME written)
{
    (void)reserved; (void)cls; (void)written;
    if (!name || !name_bytes) return ERROR_INVALID_PARAMETER;
    EnterCriticalSection(&lock);
    int slot = slot_of(key);
    LONG result = ERROR_INVALID_HANDLE;
    if (slot >= 0) {
        size_t size = *name_bytes;
        RRStatus status = rr_settings_enum_key(keys[slot], index, name, &size);
        if (status == RR_ERROR_NOT_FOUND) {
            result = ERROR_NO_MORE_ITEMS;
        } else {
            result = status_to_error(status);
            if (status == RR_OK) *name_bytes = (DWORD)(size - 1);
        }
        if (cls_bytes) *cls_bytes = 0;
    }
    LeaveCriticalSection(&lock);
    return result;
}
SHIM_IMPORT(RegEnumKeyExA, 32);

static LONG WINAPI shim_RegEnumValueA(HKEY key, DWORD index, LPSTR name, LPDWORD name_bytes, LPDWORD reserved,
                                      LPDWORD type, LPBYTE data, LPDWORD data_bytes)
{
    (void)reserved;
    if (!name || !name_bytes) return ERROR_INVALID_PARAMETER;
    EnterCriticalSection(&lock);
    int slot = slot_of(key);
    LONG result = ERROR_INVALID_HANDLE;
    if (slot >= 0) {
        size_t name_size = *name_bytes;
        size_t data_size = data_bytes ? *data_bytes : 0;
        RRSettingType kind;
        RRStatus status = rr_settings_enum_value(keys[slot], index, name, &name_size, &kind, data,
                                                 data_bytes ? &data_size : NULL);
        if (status == RR_ERROR_NOT_FOUND) {
            result = ERROR_NO_MORE_ITEMS;
        } else {
            result = status_to_error(status);
            if (status == RR_OK) {
                *name_bytes = (DWORD)(name_size - 1);
                if (type) *type = reg_type_of(kind);
                if (data_bytes) *data_bytes = (DWORD)data_size;
            }
        }
    }
    LeaveCriticalSection(&lock);
    return result;
}
SHIM_IMPORT(RegEnumValueA, 32);

bool shim_registry_startup(void)
{
    InitializeCriticalSection(&lock);
    lock_ready = true;
    RRStatus status = rr95_seed_registry_defaults(g_shim.settings, g_shim.data_directory);
    if (status != RR_OK) {
        shim_log("seeding first-run settings failed: %s", rr_settings_last_error(g_shim.settings));
        return false;
    }
    status = rr_settings_flush(g_shim.settings);
    if (status != RR_OK) {
        shim_log("writing settings failed: %s", rr_settings_last_error(g_shim.settings));
        return false;
    }
    return true;
}

void shim_registry_shutdown(void)
{
    if (!lock_ready) return;
    EnterCriticalSection(&lock);
    for (int i = 0; i < MAX_KEYS; ++i) {
        if (keys[i]) {
            rr_settings_close_key(keys[i]);
            keys[i] = NULL;
        }
    }
    LeaveCriticalSection(&lock);
}
