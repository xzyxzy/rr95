#include "internal.h"

#include <shlobj.h>
#include <pwd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "system_alloc.h"

static const char *home_folder(void)
{
    const char *home = getenv("HOME");
    if (home && *home) return home;
    struct passwd *entry = getpwuid(getuid());
    return entry && entry->pw_dir ? entry->pw_dir : "/tmp";
}

/* Shell folders always exist on Windows, so a missing XDG folder is made the way the XDG
 * specification asks: with its parents, private to the user. */
static void make_folders(const char *path)
{
    char partial[4096];
    snprintf(partial, sizeof partial, "%s", path);
    for (char *p = partial + 1; *p; ++p) {
        if (*p == '/') {
            *p = 0;
            mkdir(partial, 0700);
            *p = '/';
        }
    }
    mkdir(partial, 0700);
}

/* The XDG base directories stand in for the Windows shell folders. */
static bool folder_for(int csidl, char *out, size_t size)
{
    const char *variable = NULL, *fallback = NULL;
    switch (csidl & 0xff) {
    case CSIDL_PERSONAL:
        variable = "XDG_DOCUMENTS_DIR";
        fallback = "Documents";
        break;
    case CSIDL_APPDATA:
        variable = "XDG_CONFIG_HOME";
        fallback = ".config";
        break;
    case CSIDL_LOCAL_APPDATA:
    case CSIDL_COMMON_APPDATA:
        variable = "XDG_DATA_HOME";
        fallback = ".local/share";
        break;
    case CSIDL_DESKTOP:
        variable = "XDG_DESKTOP_DIR";
        fallback = "Desktop";
        break;
    default:
        return false;
    }
    const char *value = getenv(variable);
    if (value && value[0] == '/') {
        snprintf(out, size, "%s", value);
    } else {
        snprintf(out, size, "%s/%s", home_folder(), fallback);
    }
    make_folders(out);
    return true;
}

HRESULT WINAPI SHGetFolderPathA(HWND hwnd, int folder, HANDLE token, DWORD flags, LPSTR path)
{
    (void)hwnd;
    (void)token;
    (void)flags;
    char native[4096];
    if (!path || !folder_for(folder, native, sizeof native) || !rr95_windows_path(native, path, MAX_PATH)) {
        if (path) path[0] = 0;
        return E_FAIL;
    }
    return S_OK;
}

HRESULT WINAPI SHGetFolderPathW(HWND hwnd, int folder, HANDLE token, DWORD flags, LPWSTR path)
{
    (void)hwnd;
    (void)token;
    (void)flags;
    char native[4000], windows[4096];
    if (!path || !folder_for(folder, native, sizeof native)) {
        if (path) path[0] = 0;
        return E_FAIL;
    }
    snprintf(windows, sizeof windows, "%c:%s", RR95_DRIVE_LETTER, native);
    for (char *p = windows; *p; ++p) {
        if (*p == '/') *p = '\\';
    }
    if (!MultiByteToWideChar(CP_UTF8, 0, windows, -1, path, MAX_PATH)) {
        path[0] = 0;
        return E_FAIL;
    }
    return S_OK;
}
