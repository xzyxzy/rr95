#include "game_folder.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include <shlobj.h>

#include "../shim/registry_defaults.h"

#define GOG_FOLDER_NAME "Road Rash 30th Anniversary Edition"
#define MAX_PICKS 8

#ifndef LOAD_LIBRARY_SEARCH_SYSTEM32
#define LOAD_LIBRARY_SEARCH_SYSTEM32 0x00000800
#endif

static const char *const required_files[] = {
    "TEXT\\ENU.DLL", "TEXT\\BADLOC.DLL", "TEXT\\FUTB.DLL", "TEXT\\FUTD.DLL", "TEXT\\FUTR.DLL",
    "DATA\\GLOBAL.RSC", "DATA\\FAMILIES.RSC", "DATA\\BIKESPEC.RSC", "DATA\\PALETTE.RAW",
    "IMAGES\\SPLASH.RRI", "IMAGES\\MAIN.RRI", "IMAGES\\MATTE.BOB",
};
static const char *const required_folders[] = {"AUDIO\\MUSIC", "AUDIO\\EFFECTS"};

static void normalize(char *path)
{
    for (char *p = path; *p; ++p) {
        if (*p == '/') *p = '\\';
    }
    size_t end = strlen(path);
    while (end > 3 && path[end - 1] == '\\') {
        path[--end] = 0;
    }
}

bool rr95_absolute_path(const char *path, char *out, size_t size)
{
    if (!path || !*path || !out || !size) {
        return false;
    }
    char full[MAX_PATH];
    DWORD length = GetFullPathNameA(path, sizeof full, full, NULL);
    if (!length || length >= sizeof full || strlen(full) >= size) {
        return false;
    }
    strcpy(out, full);
    normalize(out);
    return true;
}

bool rr95_path_inside(const char *path, const char *folder)
{
    char full_path[MAX_PATH];
    char full_folder[MAX_PATH];
    if (!rr95_absolute_path(path, full_path, sizeof full_path) ||
        !rr95_absolute_path(folder, full_folder, sizeof full_folder)) {
        return false;
    }
    size_t root = strlen(full_folder);
    if (_strnicmp(full_path, full_folder, root)) {
        return false;
    }
    return full_path[root] == 0 || full_path[root] == '\\' || full_folder[root - 1] == '\\';
}

static bool join(char *out, size_t size, const char *folder, const char *name)
{
    size_t length = strlen(folder);
    const char *separator = length && (folder[length - 1] == '\\' || folder[length - 1] == '/') ? "" : "\\";
    int written = snprintf(out, size, "%s%s%s", folder, separator, name);
    return written > 0 && (size_t)written < size;
}

bool rr95_check_game_folder(const char *folder, char *problem, size_t size)
{
    char scratch[8];
    if (!problem) {
        problem = scratch;
        size = sizeof scratch;
    }
    DWORD attributes = folder && *folder ? GetFileAttributesA(folder) : INVALID_FILE_ATTRIBUTES;
    if (attributes == INVALID_FILE_ATTRIBUTES) {
        snprintf(problem, size, "%s does not exist", folder ? folder : "(none)");
        return false;
    }
    if (!(attributes & FILE_ATTRIBUTE_DIRECTORY)) {
        snprintf(problem, size, "%s is a file, not a folder", folder);
        return false;
    }
    char path[MAX_PATH];
    for (size_t i = 0; i < sizeof required_files / sizeof required_files[0]; ++i) {
        DWORD found = join(path, sizeof path, folder, required_files[i]) ? GetFileAttributesA(path)
                                                                           : INVALID_FILE_ATTRIBUTES;
        if (found == INVALID_FILE_ATTRIBUTES || (found & FILE_ATTRIBUTE_DIRECTORY)) {
            snprintf(problem, size, "%s has no %s", folder, required_files[i]);
            return false;
        }
    }
    for (size_t i = 0; i < sizeof required_folders / sizeof required_folders[0]; ++i) {
        DWORD found = join(path, sizeof path, folder, required_folders[i]) ? GetFileAttributesA(path)
                                                                             : INVALID_FILE_ATTRIBUTES;
        if (found == INVALID_FILE_ATTRIBUTES || !(found & FILE_ATTRIBUTE_DIRECTORY)) {
            snprintf(problem, size, "%s has no %s folder", folder, required_folders[i]);
            return false;
        }
    }
    problem[0] = 0;
    return true;
}

bool rr95_resolve_game_folder(const char *path, char *out, size_t size, char *problem, size_t problem_size)
{
    char full[MAX_PATH];
    if (!rr95_absolute_path(path, full, sizeof full)) {
        if (problem) snprintf(problem, problem_size, "%s is not a usable path", path ? path : "(none)");
        return false;
    }
    char inner[MAX_PATH];
    bool valid = rr95_check_game_folder(full, problem, problem_size);
    if (!valid && join(inner, sizeof inner, full, "RoadRash") && rr95_check_game_folder(inner, NULL, 0)) {
        strcpy(full, inner);
        valid = true;
    }
    if (!valid || strlen(full) >= size) {
        return false;
    }
    strcpy(out, full);
    if (problem && problem_size) problem[0] = 0;
    return true;
}

typedef enum VdfToken { VDF_END, VDF_STRING, VDF_OPEN, VDF_CLOSE } VdfToken;

static VdfToken vdf_next(const char **cursor, char *out, size_t size)
{
    const char *p = *cursor;
    for (;;) {
        while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') ++p;
        if (p[0] == '/' && p[1] == '/') {
            while (*p && *p != '\n') ++p;
            continue;
        }
        break;
    }
    if (!*p) {
        *cursor = p;
        return VDF_END;
    }
    if (*p == '{' || *p == '}') {
        *cursor = p + 1;
        return *p == '{' ? VDF_OPEN : VDF_CLOSE;
    }
    size_t length = 0;
    bool quoted = *p == '"';
    if (quoted) ++p;
    while (*p && (quoted ? *p != '"' : !strchr(" \t\r\n{}\"", *p))) {
        char c = *p++;
        if (quoted && c == '\\' && *p) {
            c = *p++;
            c = c == 'n' ? '\n' : c == 't' ? '\t' : c;
        }
        if (length + 1 < size) out[length++] = c;
    }
    if (quoted && *p == '"') ++p;
    out[length] = 0;
    *cursor = p;
    return VDF_STRING;
}

static bool all_digits(const char *text)
{
    if (!*text) return false;
    for (; *text; ++text) {
        if (*text < '0' || *text > '9') return false;
    }
    return true;
}

size_t rr95_parse_steam_libraries(const char *vdf, char (*paths)[RR95_PATH_MAX], size_t max)
{
    if (!vdf || !paths) return 0;
    char key[RR95_PATH_MAX];
    char value[RR95_PATH_MAX];
    const char *p = vdf;
    size_t count = 0;
    int depth = 0;
    bool in_root = false;
    bool library_block = false;
    for (;;) {
        VdfToken token = vdf_next(&p, key, sizeof key);
        if (token == VDF_END) break;
        if (token == VDF_CLOSE) {
            if (depth == 2) library_block = false;
            if (depth == 1) in_root = false;
            if (depth > 0) --depth;
            continue;
        }
        if (token == VDF_OPEN) {
            ++depth;
            continue;
        }
        const char *before = p;
        VdfToken next = vdf_next(&p, value, sizeof value);
        if (next == VDF_OPEN) {
            ++depth;
            if (depth == 1) in_root = !_stricmp(key, "libraryfolders");
            if (depth == 2) library_block = in_root && all_digits(key);
            continue;
        }
        if (next != VDF_STRING) {
            p = before;
            continue;
        }
        bool old_style = depth == 1 && in_root && all_digits(key);
        bool new_style = depth == 2 && library_block && !_stricmp(key, "path");
        if ((old_style || new_style) && *value && count < max) {
            snprintf(paths[count], RR95_PATH_MAX, "%s", value);
            normalize(paths[count]);
            ++count;
        }
    }
    return count;
}

bool rr95_parse_steam_installdir(const char *acf, char *out, size_t size)
{
    if (!acf || !out || !size) return false;
    char key[RR95_PATH_MAX];
    char value[RR95_PATH_MAX];
    const char *p = acf;
    int depth = 0;
    bool in_app = false;
    for (;;) {
        VdfToken token = vdf_next(&p, key, sizeof key);
        if (token == VDF_END) return false;
        if (token == VDF_CLOSE) {
            if (depth == 1) in_app = false;
            if (depth > 0) --depth;
            continue;
        }
        if (token == VDF_OPEN) {
            ++depth;
            continue;
        }
        const char *before = p;
        VdfToken next = vdf_next(&p, value, sizeof value);
        if (next == VDF_OPEN) {
            ++depth;
            if (depth == 1) in_app = !_stricmp(key, "AppState");
            continue;
        }
        if (next != VDF_STRING) {
            p = before;
            continue;
        }
        if (depth == 1 && in_app && !_stricmp(key, "installdir") && *value &&
            !strchr(value, '\\') && !strchr(value, '/') && strcmp(value, "..") && strlen(value) < size) {
            strcpy(out, value);
            return true;
        }
    }
}

const char *rr95_folder_source_name(RRFolderSource source)
{
    switch (source) {
    case RR_FOLDER_COMMAND_LINE: return "--data-dir";
    case RR_FOLDER_SETTINGS: return "rr95.ini";
    case RR_FOLDER_EXE: return "the rr95.exe folder";
    case RR_FOLDER_GOG: return "GOG";
    case RR_FOLDER_STEAM: return "Steam";
    case RR_FOLDER_DRIVE: return "a drive";
    case RR_FOLDER_PICKED: return "the folder picker";
    default: return "nothing";
    }
}

typedef struct Search {
    const RRFolderSystem *system;
    RRFolderResult *result;
} Search;

static void say(const Search *search, const char *format, ...)
{
    if (!search->system->log) return;
    char line[1024];
    va_list args;
    va_start(args, format);
    vsnprintf(line, sizeof line, format, args);
    va_end(args);
    search->system->log(search->system->context, line);
}

static bool try_folder(Search *search, RRFolderSource source, const char *path, const char *how)
{
    char problem[RR95_PATH_MAX + 96];
    if (!path || !*path) return false;
    if (!rr95_resolve_game_folder(path, search->result->folder, sizeof search->result->folder,
                                  problem, sizeof problem)) {
        if (search->system->verbose) say(search, "game folder: skipped %s (%s): %s", path, how, problem);
        snprintf(search->result->problem, sizeof search->result->problem, "%s", problem);
        return false;
    }
    search->result->source = source;
    snprintf(search->result->how, sizeof search->result->how, "%s", how);
    search->result->problem[0] = 0;
    return true;
}

static bool registry(const Search *search, RRRegistryRoot root, const char *key, const char *value,
                     char *out, size_t size)
{
    return search->system->registry_string &&
           search->system->registry_string(search->system->context, root, key, value, out, size) && *out;
}

static const char *env(const Search *search, const char *name)
{
    const char *value = search->system->environment ? search->system->environment(search->system->context, name)
                                                    : NULL;
    return value && *value ? value : NULL;
}

static bool find_gog(Search *search)
{
    static const char games_key[] = "SOFTWARE\\GOG.com\\Games\\" RR95_GOG_GAME_ID;
    static const char uninstall_key[] =
        "SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\" RR95_GOG_GAME_ID "_is1";
    char path[MAX_PATH];
    if (registry(search, RR_REGISTRY_MACHINE, games_key, "path", path, sizeof path) &&
        try_folder(search, RR_FOLDER_GOG, path, "registry HKLM\\SOFTWARE\\GOG.com\\Games\\" RR95_GOG_GAME_ID)) {
        return true;
    }
    if (registry(search, RR_REGISTRY_MACHINE, uninstall_key, "InstallLocation", path, sizeof path) &&
        try_folder(search, RR_FOLDER_GOG, path, "its uninstall entry " RR95_GOG_GAME_ID "_is1")) {
        return true;
    }
    static const struct { const char *variable; const char *rest; } defaults[] = {
        {"SystemDrive", "\\GOG Games\\" GOG_FOLDER_NAME},
        {"ProgramFiles(x86)", "\\GOG Galaxy\\Games\\" GOG_FOLDER_NAME},
        {"ProgramFiles", "\\GOG Galaxy\\Games\\" GOG_FOLDER_NAME},
#ifndef _WIN32
        {"HOME", "/Games/Heroic/" GOG_FOLDER_NAME},
        {"HOME", "/GOG Games/" GOG_FOLDER_NAME},
        {"HOME", "/Games/" GOG_FOLDER_NAME},
#endif
    };
    for (size_t i = 0; i < sizeof defaults / sizeof defaults[0]; ++i) {
        const char *base = env(search, defaults[i].variable);
        if (base && snprintf(path, sizeof path, "%s%s", base, defaults[i].rest) < (int)sizeof path &&
            try_folder(search, RR_FOLDER_GOG, path, "the default GOG folder")) {
            return true;
        }
    }
    return false;
}

static char *read_text(const char *path)
{
    FILE *file = fopen(path, "rb");
    if (!file) return NULL;
    char *text = NULL;
    if (!fseek(file, 0, SEEK_END)) {
        long length = ftell(file);
        if (length >= 0 && length < 4 * 1024 * 1024 && !fseek(file, 0, SEEK_SET)) {
            text = malloc((size_t)length + 1);
            if (text && fread(text, 1, (size_t)length, file) == (size_t)length) {
                text[length] = 0;
            } else {
                free(text);
                text = NULL;
            }
        }
    }
    fclose(file);
    return text;
}

static bool add_unique(char (*list)[RR95_PATH_MAX], size_t *count, size_t max, const char *path)
{
    char full[RR95_PATH_MAX];
    if (!rr95_absolute_path(path, full, sizeof full)) return false;
    for (size_t i = 0; i < *count; ++i) {
        if (!_stricmp(list[i], full)) return false;
    }
    if (*count == max) return false;
    strcpy(list[(*count)++], full);
    return true;
}

static bool find_steam(Search *search)
{
    enum { MAX_ROOTS = 6, MAX_LIBRARIES = 32 };
    char roots[MAX_ROOTS][RR95_PATH_MAX];
    size_t root_count = 0;
    char path[MAX_PATH];
    if (registry(search, RR_REGISTRY_USER, "Software\\Valve\\Steam", "SteamPath", path, sizeof path)) {
        add_unique(roots, &root_count, MAX_ROOTS, path);
    }
    if (registry(search, RR_REGISTRY_MACHINE, "SOFTWARE\\Valve\\Steam", "InstallPath", path, sizeof path)) {
        add_unique(roots, &root_count, MAX_ROOTS, path);
    }
    static const char *const program_files[] = {"ProgramFiles(x86)", "ProgramFiles"};
    for (size_t i = 0; i < sizeof program_files / sizeof program_files[0]; ++i) {
        const char *base = env(search, program_files[i]);
        if (base && snprintf(path, sizeof path, "%s\\Steam", base) < (int)sizeof path) {
            add_unique(roots, &root_count, MAX_ROOTS, path);
        }
    }
#ifndef _WIN32
    static const struct { const char *variable; const char *rest; } linux_roots[] = {
        {"HOME", "/.steam/steam"}, {"HOME", "/.local/share/Steam"}, {"XDG_DATA_HOME", "/Steam"},
        {"HOME", "/.var/app/com.valvesoftware.Steam/.local/share/Steam"},
        {"HOME", "/snap/steam/common/.local/share/Steam"},
    };
    for (size_t i = 0; i < sizeof linux_roots / sizeof linux_roots[0]; ++i) {
        const char *base = env(search, linux_roots[i].variable);
        if (base && *base == '/' && snprintf(path, sizeof path, "%s%s", base, linux_roots[i].rest) < (int)sizeof path) {
            add_unique(roots, &root_count, MAX_ROOTS, path);
        }
    }
#endif
    char (*libraries)[RR95_PATH_MAX] = calloc(MAX_LIBRARIES, sizeof *libraries);
    char (*listed)[RR95_PATH_MAX] = calloc(MAX_LIBRARIES, sizeof *listed);
    size_t library_count = 0;
    bool found = false;
    if (!libraries || !listed) goto done;
    for (size_t r = 0; r < root_count; ++r) {
        add_unique(libraries, &library_count, MAX_LIBRARIES, roots[r]);
        if (!join(path, sizeof path, roots[r], "steamapps\\libraryfolders.vdf")) continue;
        char *vdf = read_text(path);
        size_t listed_count = rr95_parse_steam_libraries(vdf, listed, MAX_LIBRARIES);
        free(vdf);
        for (size_t i = 0; i < listed_count; ++i) {
            add_unique(libraries, &library_count, MAX_LIBRARIES, listed[i]);
        }
    }
    for (size_t i = 0; i < library_count && !found; ++i) {
        char installdir[RR95_PATH_MAX];
        if (!join(path, sizeof path, libraries[i], "steamapps\\appmanifest_" RR95_STEAM_APP_ID ".acf")) continue;
        char *acf = read_text(path);
        bool named = rr95_parse_steam_installdir(acf, installdir, sizeof installdir);
        free(acf);
        char game[MAX_PATH];
        char how[RR95_PATH_MAX + 64];
        if (named && snprintf(game, sizeof game, "%s\\steamapps\\common\\%s", libraries[i], installdir) <
                         (int)sizeof game) {
            snprintf(how, sizeof how, "app %s in the library %s", RR95_STEAM_APP_ID, libraries[i]);
            found = try_folder(search, RR_FOLDER_STEAM, game, how);
        }
    }
    if (!found && registry(search, RR_REGISTRY_MACHINE,
                           "SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\Steam App " RR95_STEAM_APP_ID,
                           "InstallLocation", path, sizeof path)) {
        found = try_folder(search, RR_FOLDER_STEAM, path, "its uninstall entry Steam App " RR95_STEAM_APP_ID);
    }
done:
    free(libraries);
    free(listed);
    return found;
}

static bool find_drive(Search *search)
{
    if (!search->system->drive_roots) return false;
    char roots[26][RR95_PATH_MAX];
    size_t count = search->system->drive_roots(search->system->context, roots, 26);
    for (size_t i = 0; i < count; ++i) {
        char path[MAX_PATH];
        char how[RR95_PATH_MAX + 64];
        snprintf(how, sizeof how, "RoadRash\\TEXT\\ENU.DLL on %.259s", roots[i]);
        if (join(path, sizeof path, roots[i], "RoadRash\\TEXT\\ENU.DLL") &&
            GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES &&
            join(path, sizeof path, roots[i], "RoadRash") && try_folder(search, RR_FOLDER_DRIVE, path, how)) {
            return true;
        }
    }
    return false;
}

static bool ask_player(Search *search)
{
    const RRFolderSystem *system = search->system;
    if (!system->pick_folder) {
        return false;
    }
    if (system->tell) {
        system->tell(system->context,
                     "rr95 could not find your Road Rash game files.\n\n"
                     "Choose the Road Rash folder from your own copy: the 1996 CD, or the folder the "
                     "30th Anniversary Edition is installed in. It holds the DATA, IMAGES, AUDIO and TEXT folders.");
    }
    for (int attempt = 0; attempt < MAX_PICKS; ++attempt) {
        char picked[MAX_PATH];
        picked[0] = 0;
        RRPickResult pick = system->pick_folder(system->context, picked, sizeof picked);
        if (pick == RR_PICK_CANCELED) {
            snprintf(search->result->problem, sizeof search->result->problem, "no Road Rash folder was chosen");
            return false;
        }
        if (pick != RR_PICK_CHOSEN) {
            snprintf(search->result->problem, sizeof search->result->problem, "the folder picker could not open");
            return false;
        }
        if (try_folder(search, RR_FOLDER_PICKED, picked, "the folder picker")) {
            return true;
        }
        say(search, "game folder: the chosen folder was refused: %s", search->result->problem);
        if (system->tell) {
            char message[1024];
            snprintf(message, sizeof message,
                     "That folder is not a Road Rash folder: %s.\n\nChoose the folder that holds DATA, IMAGES, "
                     "AUDIO and TEXT.", search->result->problem);
            system->tell(system->context, message);
        }
    }
    snprintf(search->result->problem, sizeof search->result->problem, "no usable Road Rash folder was chosen");
    return false;
}

bool rr95_find_game_folder(const RRFolderRequest *request, const RRFolderSystem *system, RRFolderResult *result)
{
    memset(result, 0, sizeof *result);
    Search search = {system, result};
    if (request->command_line) {
        if (try_folder(&search, RR_FOLDER_COMMAND_LINE, request->command_line, "the command line")) {
            return true;
        }
        char problem[sizeof result->problem];
        snprintf(problem, sizeof problem, "%s", result->problem);
        snprintf(result->problem, sizeof result->problem, "--data-dir is not a Road Rash folder: %.300s", problem);
        return false;
    }
    if (request->settings_value && *request->settings_value) {
        if (try_folder(&search, RR_FOLDER_SETTINGS, request->settings_value, "data_folder in rr95.ini")) {
            return true;
        }
        say(&search, "game folder: data_folder in rr95.ini is not usable (%s), looking elsewhere", result->problem);
    }
    if (try_folder(&search, RR_FOLDER_EXE, request->exe_folder, "the folder rr95.exe is in") ||
        find_gog(&search) || find_steam(&search) || find_drive(&search) || ask_player(&search)) {
        return true;
    }
    if (!result->problem[0] || !system->pick_folder) {
        snprintf(result->problem, sizeof result->problem,
                 "no Road Rash folder was found; pass --data-dir or set data_folder in rr95.ini");
    }
    result->source = RR_FOLDER_NONE;
    result->folder[0] = 0;
    return false;
}

bool rr95_read_saved_game_folder(const char *settings_path, char *out, size_t size)
{
    if (!out || !size) {
        return false;
    }
    out[0] = 0;
    if (!settings_path || GetFileAttributesA(settings_path) == INVALID_FILE_ATTRIBUTES) {
        return false;
    }
    RRSettings *store = NULL;
    if (rr_settings_open(settings_path, &store) != RR_OK) {
        rr_settings_discard(store);
        return false;
    }
    bool found = false;
    RRSettingsKey *key = NULL;
    if (rr_settings_open_key(store, RR95_GAME_KEY, false, &key) == RR_OK) {
        RRSettingType type = RR_SETTING_BINARY;
        size_t bytes = size;
        found = rr_settings_get(key, "Path", &type, out, &bytes) == RR_OK && type == RR_SETTING_STRING &&
                bytes > 1 && bytes <= size && out[bytes - 1] == 0;
        rr_settings_close_key(key);
    }
    rr_settings_discard(store);
    if (!found) out[0] = 0;
    return found;
}

#ifdef _WIN32
#define SETTINGS_FALLBACK_FOLDER CSIDL_PERSONAL
#else
/* XDG_DATA_HOME, so the fallback settings land in $XDG_DATA_HOME/rr95. */
#define SETTINGS_FALLBACK_FOLDER CSIDL_LOCAL_APPDATA
#endif

bool rr95_documents_folder(char out[RR95_PATH_MAX])
{
    WCHAR wide[MAX_PATH] = {0};
    UINT code_page = GetACP();
    BOOL lossy = FALSE;
    if (FAILED(SHGetFolderPathW(NULL, SETTINGS_FALLBACK_FOLDER, NULL, SHGFP_TYPE_CURRENT, wide)) || !wide[0] ||
        !WideCharToMultiByte(code_page, code_page == CP_UTF8 ? 0 : WC_NO_BEST_FIT_CHARS, wide, -1,
                             out, RR95_PATH_MAX, NULL, code_page == CP_UTF8 ? NULL : &lossy) || lossy) {
        out[0] = 0;
        return false;
    }
    return true;
}

static bool file_missing_error(DWORD error)
{
    return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND;
}

static bool missing_settings_file(const char *path)
{
    return GetFileAttributesA(path) == INVALID_FILE_ATTRIBUTES && file_missing_error(GetLastError());
}

static bool settings_parent(const char *path, char folder[RR95_PATH_MAX])
{
    if (!rr95_absolute_path(path, folder, RR95_PATH_MAX)) return false;
    char *end = strrchr(folder, '\\');
    if (!end) return false;
    if (end == folder + 2 && folder[1] == ':') ++end;
    *end = 0;
    return true;
}

static bool can_open_existing(const char *path, DWORD access, DWORD flags)
{
    HANDLE handle = CreateFileA(path, access, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                NULL, OPEN_EXISTING, flags, NULL);
    if (handle == INVALID_HANDLE_VALUE) return false;
    CloseHandle(handle);
    return true;
}

/* Read-only probe: prefer a reusable profile without touching either file.
 * Startup still has to succeed at the actual atomic write. */
static bool writable_settings_file(const char *path)
{
    DWORD attrs = GetFileAttributesA(path);
    if (attrs == INVALID_FILE_ATTRIBUTES || attrs & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_READONLY) ||
        !can_open_existing(path, FILE_READ_DATA | FILE_WRITE_DATA | DELETE, FILE_ATTRIBUTE_NORMAL)) return false;

    char temporary[RR95_PATH_MAX + 4], parent[RR95_PATH_MAX];
    snprintf(temporary, sizeof temporary, "%s.tmp", path);
    attrs = GetFileAttributesA(temporary);
    if (attrs == INVALID_FILE_ATTRIBUTES) {
        if (!file_missing_error(GetLastError())) return false;
    } else if (attrs & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_READONLY | FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM) ||
               !can_open_existing(temporary, FILE_WRITE_DATA | DELETE, FILE_ATTRIBUTE_NORMAL)) {
        return false;
    }
    return settings_parent(path, parent) && can_open_existing(parent, FILE_ADD_FILE, FILE_FLAG_BACKUP_SEMANTICS);
}

static bool settings_under(const char *base, const char *game_folder, char path[RR95_PATH_MAX])
{
    char candidate[MAX_PATH];
    return base && *base && join(candidate, sizeof candidate, base, "rr95\\rr95.ini") &&
           !(game_folder && rr95_path_inside(candidate, game_folder)) &&
           rr95_absolute_path(candidate, path, RR95_PATH_MAX);
}

bool rr95_choose_settings_paths(const char *exe_folder, const char *game_folder, const char *documents,
                                RRSettingsPaths *paths)
{
    memset(paths, 0, sizeof *paths);
    char beside[MAX_PATH];
    bool exe_holds_game = exe_folder && rr95_check_game_folder(exe_folder, NULL, 0);
    if (exe_folder && !exe_holds_game && join(beside, sizeof beside, exe_folder, "rr95.ini") &&
        !(game_folder && rr95_path_inside(beside, game_folder))) {
        if (!rr95_absolute_path(beside, paths->primary, sizeof paths->primary)) return false;
        if (settings_under(documents, game_folder, paths->fallback)) {
            if (!_stricmp(paths->primary, paths->fallback)) paths->fallback[0] = 0;
            else if (writable_settings_file(paths->fallback) && !writable_settings_file(paths->primary)) {
                strcpy(paths->primary, paths->fallback);
                paths->fallback[0] = 0;
            }
        }
        return true;
    }
    return settings_under(documents, game_folder, paths->primary) &&
           (!exe_holds_game || !rr95_path_inside(paths->primary, exe_folder));
}

bool rr95_read_remembered_game_folder(const char *exe_folder, const char *documents, char *out, size_t size)
{
    if (!out || !size) return false;
    out[0] = 0;
    RRSettingsPaths paths;
    return rr95_choose_settings_paths(exe_folder, NULL, documents, &paths) &&
           rr95_read_saved_game_folder(paths.primary, out, size);
}

static void make_settings_parent(const char *path)
{
    char folder[RR95_PATH_MAX];
    if (!settings_parent(path, folder)) return;
    /* The actual open or write reports an error if the parent is still unusable. */
    CreateDirectoryA(folder, NULL);
}

static void settings_write_error(RRStartupSettings *result)
{
    result->write_failed = true;
    const char *error = rr_settings_last_error(result->store);
    snprintf(result->error, sizeof result->error, "%s", *error ? error : "Could not prepare the initial settings.");
}

static RRStatus prepare_settings(const char *path, const char *game_folder, bool create_parent,
                                 RRStartupSettings *result)
{
    *result = (RRStartupSettings){.path = path};
    if (create_parent) make_settings_parent(path);
    RRStatus status = rr_settings_open_reporting(path, &result->store, result->error, sizeof result->error);
    if (status != RR_OK) return status;
    status = rr95_seed_registry_defaults(result->store, game_folder);
    if (status == RR_OK) status = rr_settings_flush(result->store);
    if (status != RR_OK) settings_write_error(result);
    return status;
}

static RRStatus prepare_documents_settings(const char *fallback, const char *game_folder, RRStartupSettings *result)
{
    if (result->store && missing_settings_file(fallback)) {
        /* Keep the preferences already read, but never replace a Documents profile. */
        make_settings_parent(fallback);
        result->path = fallback;
        RRStatus status = rr_settings_save_as_new(result->store, fallback);
        if (status == RR_OK) {
            result->error[0] = 0;
            result->write_failed = false;
            return RR_OK;
        }
        if (status != RR_ERROR_STATE) {
            settings_write_error(result);
            return status;
        }
    }
    rr_settings_discard(result->store);
    return prepare_settings(fallback, game_folder, true, result);
}

RRStatus rr95_prepare_startup_settings(const char *primary, const char *fallback, const char *game_folder,
                                      bool create_parent, RRStartupSettings *result)
{
    bool can_fallback = create_parent && fallback && *fallback;
    bool creating = can_fallback && missing_settings_file(primary);
    RRStatus status = prepare_settings(primary, game_folder, create_parent, result);
    if (status == RR_ERROR_IO && can_fallback && (result->write_failed || (creating && missing_settings_file(primary))))
        status = prepare_documents_settings(fallback, game_folder, result);
    if (status != RR_OK) {
        rr_settings_discard(result->store);
        result->store = NULL;
    }
    return status;
}

typedef LONG (WINAPI *RegGetValueFn)(HKEY, LPCSTR, LPCSTR, DWORD, LPDWORD, PVOID, LPDWORD);

static bool native_registry(void *context, RRRegistryRoot root, const char *key, const char *value,
                            char *out, size_t size)
{
    (void)context;
    static RegGetValueFn get_value;
    if (!get_value) {
        HMODULE advapi = GetModuleHandleA("advapi32.dll");
        if (!advapi) advapi = LoadLibraryExA("advapi32.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
        get_value = advapi ? (RegGetValueFn)(void (*)(void))GetProcAddress(advapi, "RegGetValueA") : NULL;
        if (!get_value) return false;
    }
    static const DWORD views[] = {0x00020000, 0x00010000};
    HKEY hive = root == RR_REGISTRY_USER ? HKEY_CURRENT_USER : HKEY_LOCAL_MACHINE;
    for (size_t i = 0; i < sizeof views / sizeof views[0]; ++i) {
        DWORD bytes = (DWORD)size;
        if (get_value(hive, key, value, 0x00000002 | 0x00000004 | views[i], NULL, out, &bytes) == ERROR_SUCCESS) {
            return true;
        }
    }
    return false;
}

static const char *native_environment(void *context, const char *name)
{
    (void)context;
    return getenv(name);
}

static size_t native_drive_roots(void *context, char (*roots)[RR95_PATH_MAX], size_t max)
{
    (void)context;
    SetErrorMode(SetErrorMode(0) | SEM_FAILCRITICALERRORS);
    DWORD drives = GetLogicalDrives();
    size_t count = 0;
    for (char letter = 'C'; letter <= 'Z' && count < max; ++letter) {
        if (!(drives & (1u << (letter - 'A')))) continue;
        char root[4] = {letter, ':', '\\', 0};
        UINT type = GetDriveTypeA(root);
        if (type == DRIVE_CDROM || type == DRIVE_FIXED || type == DRIVE_REMOVABLE || type == DRIVE_RAMDISK) {
            strcpy(roots[count++], root);
        }
    }
    return count;
}

void rr95_folder_system_native(RRFolderSystem *system)
{
    system->registry_string = native_registry;
    system->environment = native_environment;
    system->drive_roots = native_drive_roots;
}
