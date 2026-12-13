#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

#include "rr95/settings.h"
#include "../src/app/game_folder.h"
#include "../src/shim/registry_defaults.h"

static int failures;

#define CHECK(condition)                                                        \
    do {                                                                        \
        if (!(condition)) {                                                     \
            fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #condition); \
            ++failures;                                                         \
        }                                                                       \
    } while (0)

static char base[MAX_PATH];

static const char *const game_files[] = {
    "TEXT\\ENU.DLL", "TEXT\\BADLOC.DLL", "TEXT\\FUTB.DLL", "TEXT\\FUTD.DLL", "TEXT\\FUTR.DLL",
    "DATA\\GLOBAL.RSC", "DATA\\FAMILIES.RSC", "DATA\\BIKESPEC.RSC", "DATA\\PALETTE.RAW",
    "IMAGES\\SPLASH.RRI", "IMAGES\\MAIN.RRI", "IMAGES\\MATTE.BOB",
};
static const char *const game_folders[] = {"TEXT", "DATA", "IMAGES", "AUDIO", "AUDIO\\MUSIC", "AUDIO\\EFFECTS"};

static const char *at(const char *relative)
{
    static char paths[64][2 * MAX_PATH];
    static int next;
    char *path = paths[next++ % 64];
    snprintf(path, 2 * MAX_PATH, "%s\\%s", base, relative);
    return path;
}

static void make_folder(const char *path)
{
    char partial[MAX_PATH];
    snprintf(partial, sizeof partial, "%s", path);
    for (char *p = partial + 3; *p; ++p) {
        if (*p == '\\') {
            *p = 0;
            CreateDirectoryA(partial, NULL);
            *p = '\\';
        }
    }
    CreateDirectoryA(partial, NULL);
}

static void write_file(const char *path, const char *text)
{
    char folder[MAX_PATH];
    snprintf(folder, sizeof folder, "%s", path);
    char *slash = strrchr(folder, '\\');
    if (slash) {
        *slash = 0;
        make_folder(folder);
    }
    FILE *file = fopen(path, "wb");
    CHECK(file != NULL);
    if (file) {
        fputs(text, file);
        fclose(file);
    }
}

static void make_game(const char *relative)
{
    char path[MAX_PATH];
    for (size_t i = 0; i < sizeof game_folders / sizeof game_folders[0]; ++i) {
        snprintf(path, sizeof path, "%s\\%s", at(relative), game_folders[i]);
        make_folder(path);
    }
    for (size_t i = 0; i < sizeof game_files / sizeof game_files[0]; ++i) {
        snprintf(path, sizeof path, "%s\\%s", at(relative), game_files[i]);
        write_file(path, "x");
    }
}

static void test_validation(void)
{
    char problem[512];
    make_game("valid");
    CHECK(rr95_check_game_folder(at("valid"), problem, sizeof problem));
    CHECK(problem[0] == 0);
    CHECK(!rr95_check_game_folder(at("nowhere"), problem, sizeof problem));
    CHECK(strstr(problem, "does not exist"));
    write_file(at("plain.txt"), "x");
    CHECK(!rr95_check_game_folder(at("plain.txt"), problem, sizeof problem));
    CHECK(strstr(problem, "is a file"));
    for (size_t i = 0; i < sizeof game_files / sizeof game_files[0]; ++i) {
        char name[64], path[MAX_PATH];
        snprintf(name, sizeof name, "missing%u", (unsigned)i);
        make_game(name);
        snprintf(path, sizeof path, "%s\\%s", at(name), game_files[i]);
        CHECK(DeleteFileA(path));
        CHECK(!rr95_check_game_folder(at(name), problem, sizeof problem));
        CHECK(strstr(problem, game_files[i]) != NULL);
    }
    make_game("enu_is_folder");
    CHECK(DeleteFileA(at("enu_is_folder\\TEXT\\ENU.DLL")));
    make_folder(at("enu_is_folder\\TEXT\\ENU.DLL"));
    CHECK(!rr95_check_game_folder(at("enu_is_folder"), problem, sizeof problem));
    CHECK(strstr(problem, "TEXT\\ENU.DLL"));
    make_game("music_is_file");
    CHECK(RemoveDirectoryA(at("music_is_file\\AUDIO\\MUSIC")));
    write_file(at("music_is_file\\AUDIO\\MUSIC"), "x");
    CHECK(!rr95_check_game_folder(at("music_is_file"), problem, sizeof problem));
    CHECK(strstr(problem, "AUDIO\\MUSIC folder"));
    make_game("no_effects");
    CHECK(RemoveDirectoryA(at("no_effects\\AUDIO\\EFFECTS")));
    CHECK(!rr95_check_game_folder(at("no_effects"), problem, sizeof problem));
    write_file(at("text_only\\TEXT\\ENU.DLL"), "x");
    CHECK(!rr95_check_game_folder(at("text_only"), problem, sizeof problem));
    CHECK(strstr(problem, "BADLOC"));

    char resolved[MAX_PATH];
    make_game("cd\\RoadRash");
    CHECK(rr95_resolve_game_folder(at("cd"), resolved, sizeof resolved, problem, sizeof problem));
    CHECK(!_stricmp(resolved, at("cd\\RoadRash")));
    CHECK(rr95_resolve_game_folder(at("valid\\"), resolved, sizeof resolved, problem, sizeof problem));
    CHECK(!_stricmp(resolved, at("valid")));
    char forward[MAX_PATH];
    snprintf(forward, sizeof forward, "%s", at("valid"));
    for (char *p = forward; *p; ++p) if (*p == '\\') *p = '/';
    CHECK(rr95_resolve_game_folder(forward, resolved, sizeof resolved, problem, sizeof problem));
    CHECK(!_stricmp(resolved, at("valid")));
    CHECK(!rr95_resolve_game_folder(at("text_only"), resolved, sizeof resolved, problem, sizeof problem));
    CHECK(!rr95_resolve_game_folder("", resolved, sizeof resolved, problem, sizeof problem));
}

static void test_steam_files(void)
{
    static const char libraries[] =
        "\"libraryfolders\"\n{\n"
        "\t\"0\"\n\t{\n\t\t\"path\"\t\t\"C:\\\\Program Files (x86)\\\\Steam\"\n\t\t\"label\"\t\t\"\"\n"
        "\t\t\"apps\"\n\t\t{\n\t\t\t\"228980\"\t\t\"230941598\"\n\t\t\t\"2448570\"\t\t\"99\"\n\t\t}\n\t}\n"
        "\t// a comment\n"
        "\t\"1\"\n\t{\n\t\t\"path\"\t\t\"D:\\\\SteamLibrary\"\n\t\t\"contentid\"\t\t\"5\"\n\t}\n"
        "}\n";
    char paths[8][RR95_PATH_MAX];
    CHECK(rr95_parse_steam_libraries(libraries, paths, 8) == 2);
    CHECK(!strcmp(paths[0], "C:\\Program Files (x86)\\Steam"));
    CHECK(!strcmp(paths[1], "D:\\SteamLibrary"));
    CHECK(rr95_parse_steam_libraries(libraries, paths, 1) == 1);

    static const char old_libraries[] =
        "\"LibraryFolders\"\n{\n\t\"TimeNextStatsReport\"\t\t\"1600000000\"\n"
        "\t\"ContentStatsID\"\t\t\"-123\"\n\t\"1\"\t\t\"E:\\\\Games\\\\Steam\"\n}\n";
    CHECK(rr95_parse_steam_libraries(old_libraries, paths, 8) == 1);
    CHECK(!strcmp(paths[0], "E:\\Games\\Steam"));
    CHECK(rr95_parse_steam_libraries("\"other\"\n{\n\t\"1\"\t\"F:\\\\x\"\n}\n", paths, 8) == 0);
    CHECK(rr95_parse_steam_libraries("\"libraryfolders\" { \"0\" { \"path\" ", paths, 8) == 0);
    CHECK(rr95_parse_steam_libraries(NULL, paths, 8) == 0);

    static const char manifest[] =
        "\"AppState\"\n{\n\t\"appid\"\t\t\"2448570\"\n\t\"name\"\t\t\"Road Rash 30th Anniversary Edition\"\n"
        "\t\"UserConfig\"\n\t{\n\t\t\"installdir\"\t\t\"wrong\"\n\t}\n"
        "\t\"installdir\"\t\t\"Road Rash 30th Anniversary Edition\"\n}\n";
    char installdir[RR95_PATH_MAX];
    CHECK(rr95_parse_steam_installdir(manifest, installdir, sizeof installdir));
    CHECK(!strcmp(installdir, "Road Rash 30th Anniversary Edition"));
    CHECK(!rr95_parse_steam_installdir("\"AppState\"\n{\n\t\"appid\"\t\"2448570\"\n}\n", installdir, sizeof installdir));
    CHECK(!rr95_parse_steam_installdir("\"AppState\"\n{\n\t\"installdir\"\t\"..\\\\..\\\\Windows\"\n}\n",
                                       installdir, sizeof installdir));
    CHECK(!rr95_parse_steam_installdir("\"AppState\"\n{\n\t\"installdir\"\t\"..\"\n}\n", installdir,
                                       sizeof installdir));
    CHECK(!rr95_parse_steam_installdir("\"Other\"\n{\n\t\"installdir\"\t\"x\"\n}\n", installdir, sizeof installdir));
}

typedef struct FakeRegistry {
    RRRegistryRoot root;
    const char *key;
    const char *value;
    char data[MAX_PATH];
} FakeRegistry;

typedef struct Fake {
    FakeRegistry registry[8];
    int registry_count;
    const char *env_names[4];
    char env_values[4][MAX_PATH];
    int env_count;
    char drives[4][RR95_PATH_MAX];
    int drive_count;
    char picks[4][MAX_PATH];
    RRPickResult pick_results[4];
    int pick_count;
    int picks_used;
    int tells;
    int logs;
    char last_log[1024];
} Fake;

static bool fake_registry(void *context, RRRegistryRoot root, const char *key, const char *value,
                          char *out, size_t size)
{
    Fake *fake = context;
    for (int i = 0; i < fake->registry_count; ++i) {
        FakeRegistry *entry = &fake->registry[i];
        if (entry->root == root && !_stricmp(entry->key, key) && !_stricmp(entry->value, value) &&
            strlen(entry->data) < size) {
            strcpy(out, entry->data);
            return true;
        }
    }
    return false;
}

static const char *fake_environment(void *context, const char *name)
{
    Fake *fake = context;
    for (int i = 0; i < fake->env_count; ++i) {
        if (!_stricmp(fake->env_names[i], name)) return fake->env_values[i];
    }
    return NULL;
}

static size_t fake_drives(void *context, char (*roots)[RR95_PATH_MAX], size_t max)
{
    Fake *fake = context;
    size_t count = 0;
    for (int i = 0; i < fake->drive_count && count < max; ++i) {
        strcpy(roots[count++], fake->drives[i]);
    }
    return count;
}

static void fake_tell(void *context, const char *message)
{
    (void)message;
    ++((Fake *)context)->tells;
}

static RRPickResult fake_pick(void *context, char *out, size_t size)
{
    Fake *fake = context;
    if (fake->picks_used >= fake->pick_count) return RR_PICK_CANCELED;
    int i = fake->picks_used++;
    snprintf(out, size, "%s", fake->picks[i]);
    return fake->pick_results[i];
}

static void fake_log(void *context, const char *line)
{
    Fake *fake = context;
    ++fake->logs;
    snprintf(fake->last_log, sizeof fake->last_log, "%s", line);
}

static RRFolderSystem fake_system(Fake *fake)
{
    RRFolderSystem system = {fake, fake_registry, fake_environment, fake_drives, fake_tell, fake_pick, fake_log, false};
    return system;
}

static void add_registry(Fake *fake, RRRegistryRoot root, const char *key, const char *value, const char *data)
{
    FakeRegistry *entry = &fake->registry[fake->registry_count++];
    entry->root = root;
    entry->key = key;
    entry->value = value;
    snprintf(entry->data, sizeof entry->data, "%s", data);
}

static void add_env(Fake *fake, const char *name, const char *value)
{
    fake->env_names[fake->env_count] = name;
    snprintf(fake->env_values[fake->env_count++], MAX_PATH, "%s", value);
}

static void add_pick(Fake *fake, RRPickResult result, const char *path)
{
    fake->pick_results[fake->pick_count] = result;
    snprintf(fake->picks[fake->pick_count++], MAX_PATH, "%s", path);
}

#define GOG_KEY "SOFTWARE\\GOG.com\\Games\\2141922451"
#define GOG_UNINSTALL "SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\2141922451_is1"
#define STEAM_UNINSTALL "SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\Steam App 2448570"

static void test_lookup_order(void)
{
    make_game("order\\cli");
    make_game("order\\ini");
    make_game("order\\exe");
    make_game("order\\gog_registry");
    make_game("order\\gog_uninstall");
    make_game("order\\sysdrive\\GOG Games\\Road Rash 30th Anniversary Edition");
    make_game("order\\library2\\steamapps\\common\\Road Rash 30th Anniversary Edition");
    make_game("order\\steam_uninstall");
    make_game("order\\disc\\RoadRash");
    make_game("order\\picked");
    make_folder(at("order\\empty"));
    char vdf[1024];
    char library2[MAX_PATH], escaped[2 * MAX_PATH];
    snprintf(library2, sizeof library2, "%s", at("order\\library2"));
    size_t e = 0;
    for (const char *p = library2; *p; ++p) {
        if (*p == '\\') escaped[e++] = '\\';
        escaped[e++] = *p;
    }
    escaped[e] = 0;
    snprintf(vdf, sizeof vdf,
             "\"libraryfolders\"\n{\n\t\"0\"\n\t{\n\t\t\"path\"\t\t\"C:\\\\nonexistent-steam-library\"\n\t}\n"
             "\t\"1\"\n\t{\n\t\t\"path\"\t\t\"%s\"\n\t}\n}\n", escaped);
    write_file(at("order\\steamroot\\steamapps\\libraryfolders.vdf"), vdf);
    write_file(at("order\\library2\\steamapps\\appmanifest_2448570.acf"),
               "\"AppState\"\n{\n\t\"appid\"\t\t\"2448570\"\n\t\"installdir\"\t\t\"Road Rash 30th Anniversary Edition\"\n}\n");

    RRFolderResult result;
    for (int stage = 0; stage <= 11; ++stage) {
        Fake fake;
        memset(&fake, 0, sizeof fake);
        RRFolderRequest request = {NULL, NULL, NULL};
        if (stage <= 0) request.command_line = at("order\\cli");
        if (stage <= 1) request.settings_value = at("order\\ini");
        else if (stage == 2) request.settings_value = at("order\\empty");
        request.exe_folder = stage <= 2 ? at("order\\exe") : at("order\\empty");
        if (stage <= 3) add_registry(&fake, RR_REGISTRY_MACHINE, GOG_KEY, "path", at("order\\gog_registry"));
        else if (stage == 4) add_registry(&fake, RR_REGISTRY_MACHINE, GOG_KEY, "path", at("order\\empty"));
        if (stage <= 4) add_registry(&fake, RR_REGISTRY_MACHINE, GOG_UNINSTALL, "InstallLocation", at("order\\gog_uninstall"));
        if (stage <= 5) add_env(&fake, "SystemDrive", at("order\\sysdrive"));
        add_env(&fake, "ProgramFiles(x86)", at("order\\empty"));
        if (stage <= 6) add_registry(&fake, RR_REGISTRY_USER, "Software\\Valve\\Steam", "SteamPath", at("order\\steamroot"));
        if (stage <= 7) add_registry(&fake, RR_REGISTRY_MACHINE, STEAM_UNINSTALL, "InstallLocation", at("order\\steam_uninstall"));
        if (stage <= 8) {
            snprintf(fake.drives[0], RR95_PATH_MAX, "%s\\", at("order\\empty"));
            snprintf(fake.drives[1], RR95_PATH_MAX, "%s\\", at("order\\disc"));
            fake.drive_count = 2;
        }
        if (stage == 9) {
            add_pick(&fake, RR_PICK_CHOSEN, at("order\\empty"));
            add_pick(&fake, RR_PICK_CHOSEN, at("order\\picked"));
        }
        if (stage == 11) add_pick(&fake, RR_PICK_FAILED, "");
        RRFolderSystem system = fake_system(&fake);
        bool found = rr95_find_game_folder(&request, &system, &result);
        static const RRFolderSource expected[] = {
            RR_FOLDER_COMMAND_LINE, RR_FOLDER_SETTINGS, RR_FOLDER_EXE, RR_FOLDER_GOG, RR_FOLDER_GOG, RR_FOLDER_GOG,
            RR_FOLDER_STEAM, RR_FOLDER_STEAM, RR_FOLDER_DRIVE, RR_FOLDER_PICKED, RR_FOLDER_NONE, RR_FOLDER_NONE,
        };
        static const char *const folders[] = {
            "order\\cli", "order\\ini", "order\\exe", "order\\gog_registry", "order\\gog_uninstall",
            "order\\sysdrive\\GOG Games\\Road Rash 30th Anniversary Edition",
            "order\\library2\\steamapps\\common\\Road Rash 30th Anniversary Edition", "order\\steam_uninstall",
            "order\\disc\\RoadRash", "order\\picked", NULL, NULL,
        };
        CHECK(found == (expected[stage] != RR_FOLDER_NONE));
        CHECK(result.source == expected[stage]);
        if (folders[stage]) {
            CHECK(!_stricmp(result.folder, at(folders[stage])));
            if (_stricmp(result.folder, at(folders[stage]))) {
                fprintf(stderr, "stage %d found %s (%s)\n", stage, result.folder, result.problem);
            }
            CHECK(result.how[0] != 0);
        }
        if (stage == 2) CHECK(fake.logs == 1 && strstr(fake.last_log, "data_folder in rr95.ini"));
        if (stage <= 8) CHECK(fake.tells == 0 && fake.picks_used == 0);
        if (stage == 9) CHECK(fake.tells == 2 && fake.picks_used == 2);
        if (stage == 10) CHECK(fake.tells == 1 && !strcmp(result.problem, "no Road Rash folder was chosen"));
        if (stage == 11) CHECK(!strcmp(result.problem, "the folder picker could not open"));
    }

    Fake fake;
    memset(&fake, 0, sizeof fake);
    add_registry(&fake, RR_REGISTRY_MACHINE, GOG_KEY, "path", at("order\\gog_registry"));
    RRFolderSystem system = fake_system(&fake);
    RRFolderRequest bad_cli = {at("order\\empty"), at("order\\ini"), at("order\\exe")};
    CHECK(!rr95_find_game_folder(&bad_cli, &system, &result));
    CHECK(result.source == RR_FOLDER_NONE && strstr(result.problem, "--data-dir") && strstr(result.problem, "TEXT"));
    CHECK(fake.tells == 0 && fake.picks_used == 0);
    RRFolderRequest cd_root = {at("order\\disc"), NULL, NULL};
    CHECK(rr95_find_game_folder(&cd_root, &system, &result));
    CHECK(!_stricmp(result.folder, at("order\\disc\\RoadRash")));

    system.pick_folder = NULL;
    system.tell = NULL;
    memset(&fake, 0, sizeof fake);
    RRFolderRequest nothing = {NULL, NULL, at("order\\empty")};
    CHECK(!rr95_find_game_folder(&nothing, &system, &result));
    CHECK(strstr(result.problem, "--data-dir") && strstr(result.problem, "data_folder"));

    system.verbose = true;
    CHECK(!rr95_find_game_folder(&nothing, &system, &result));
    CHECK(fake.logs >= 1 && strstr(fake.last_log, "skipped"));
}

#ifndef _WIN32
static const char *native(const char *path)
{
    static char out[MAX_PATH];
    const char *from = path + (path[1] == ':' ? 2 : 0);
    size_t i = 0;
    for (; from[i] && i + 1 < sizeof out; ++i) out[i] = from[i] == '\\' ? '/' : from[i];
    out[i] = 0;
    return out;
}

static void test_linux_launchers(void)
{
    make_game("heroic\\Games\\Heroic\\Road Rash 30th Anniversary Edition");
    make_game("steamhome\\.local\\share\\Steam\\steamapps\\common\\Road Rash 30th Anniversary Edition");
    write_file(at("steamhome\\.local\\share\\Steam\\steamapps\\appmanifest_2448570.acf"),
               "\"AppState\"\n{\n\t\"appid\"\t\t\"2448570\"\n\t\"installdir\"\t\t\"Road Rash 30th Anniversary Edition\"\n}\n");
    static const char *const homes[] = {"heroic", "steamhome"};
    static const RRFolderSource sources[] = {RR_FOLDER_GOG, RR_FOLDER_STEAM};
    static const char *const folders[] = {
        "heroic\\Games\\Heroic\\Road Rash 30th Anniversary Edition",
        "steamhome\\.local\\share\\Steam\\steamapps\\common\\Road Rash 30th Anniversary Edition",
    };
    for (int i = 0; i < 2; ++i) {
        Fake fake;
        memset(&fake, 0, sizeof fake);
        add_env(&fake, "HOME", native(at(homes[i])));
        RRFolderSystem system = fake_system(&fake);
        RRFolderRequest request = {NULL, NULL, at("order\\empty")};
        RRFolderResult result;
        CHECK(rr95_find_game_folder(&request, &system, &result));
        CHECK(result.source == sources[i]);
        CHECK(!_stricmp(result.folder, at(folders[i])));
        if (_stricmp(result.folder, at(folders[i]))) fprintf(stderr, "found %s (%s)\n", result.folder, result.problem);
    }
}
#endif

static void test_settings_paths(void)
{
    RRSettingsPaths paths;
    make_folder(at("exe_plain"));
    make_game("exe_game");
    make_folder(at("documents"));
    CHECK(rr95_choose_settings_paths(at("exe_plain"), NULL, NULL, &paths));
    CHECK(!_stricmp(paths.primary, at("exe_plain\\rr95.ini")) && !paths.fallback[0]);
    CHECK(rr95_choose_settings_paths(at("exe_game"), NULL, at("documents"), &paths));
    CHECK(!_stricmp(paths.primary, at("documents\\rr95\\rr95.ini")) && !paths.fallback[0]);
    CHECK(!rr95_choose_settings_paths(at("exe_game"), NULL, NULL, &paths));
    make_folder(at("exe_game\\tools"));
    CHECK(rr95_choose_settings_paths(at("exe_game\\tools"), at("exe_game"), at("documents"), &paths));
    CHECK(!_stricmp(paths.primary, at("documents\\rr95\\rr95.ini")) && !paths.fallback[0]);
    CHECK(rr95_choose_settings_paths(at("exe_plain"), at("exe_game"), at("documents"), &paths));
    CHECK(!_stricmp(paths.primary, at("exe_plain\\rr95.ini")) && !_stricmp(paths.fallback, at("documents\\rr95\\rr95.ini")));
    CHECK(!rr95_choose_settings_paths(at("exe_game"), NULL, at("exe_game"), &paths));
    CHECK(!rr95_choose_settings_paths(at("exe_game\\tools"), at("exe_game"), at("exe_game"), &paths));
    CHECK(rr95_choose_settings_paths(at("exe_game"), at("exe_game"), at("documents"), &paths));
    RRStartupSettings result;
    CHECK(rr95_prepare_startup_settings(paths.primary, paths.fallback, at("exe_game"), true, &result) == RR_OK);
    CHECK(result.store && result.path == paths.primary);
    rr_settings_discard(result.store);
    CHECK(GetFileAttributesA(at("exe_game\\rr95.ini")) == INVALID_FILE_ATTRIBUTES);

    const char *ini = at("saved.ini");
    char folder[MAX_PATH];
    memset(folder, 'x', sizeof folder);
    CHECK(!rr95_read_saved_game_folder(ini, folder, sizeof folder));
    CHECK(folder[0] == 0);
    CHECK(GetFileAttributesA(ini) == INVALID_FILE_ATTRIBUTES);
    static const char text[] = "; mine\r\n[Game files]\r\ndata_folder = D:\\Road Rash  ; note\r\n";
    write_file(ini, text);
    CHECK(rr95_read_saved_game_folder(ini, folder, sizeof folder));
    CHECK(!strcmp(folder, "D:\\Road Rash"));
    FILE *file = fopen(ini, "rb");
    char back[256] = {0};
    if (file) {
        CHECK(fread(back, 1, sizeof back - 1, file) == strlen(text));
        fclose(file);
    }
    CHECK(!strcmp(back, text));
    CHECK(GetFileAttributesA(at("saved.ini.tmp")) == INVALID_FILE_ATTRIBUTES);
    write_file(ini, "[Display]\nhigh_res_races = true\n");
    CHECK(!rr95_read_saved_game_folder(ini, folder, sizeof folder));
    CHECK(folder[0] == 0);
    write_file(ini, "[Game files]\ndata_folder = \n");
    CHECK(!rr95_read_saved_game_folder(ini, folder, sizeof folder));
}

static void write_saved(const char *ini, const char *folder)
{
    char text[3 * MAX_PATH];
    snprintf(text, sizeof text, "[Game files]\r\ndata_folder = %s\r\n", folder);
    write_file(ini, text);
}

static void test_remembered_folder(void)
{
    char folder[MAX_PATH];
    make_game("remember\\game");
    make_folder(at("remember\\game\\rr95"));
    make_folder(at("remember\\portable"));
    make_folder(at("remember\\documents"));
    const char *inside = at("remember\\game\\rr95");
    const char *portable = at("remember\\portable");
    const char *documents = at("remember\\documents");
    CHECK(!rr95_read_remembered_game_folder(inside, documents, folder, sizeof folder));
    CHECK(folder[0] == 0);
    write_saved(at("remember\\documents\\rr95\\rr95.ini"), at("remember\\game"));
    CHECK(rr95_read_remembered_game_folder(inside, documents, folder, sizeof folder));
    CHECK(!_stricmp(folder, at("remember\\game")));
    CHECK(rr95_read_remembered_game_folder(portable, documents, folder, sizeof folder));
    CHECK(!_stricmp(folder, at("remember\\game")));
    write_saved(at("remember\\portable\\rr95.ini"), at("remember\\other-game"));
    CHECK(rr95_read_remembered_game_folder(portable, documents, folder, sizeof folder));
    CHECK(!_stricmp(folder, at("remember\\other-game")));
    write_saved(at("remember\\game\\rr95.ini"), at("remember\\other-game"));
    CHECK(rr95_read_remembered_game_folder(at("remember\\game"), documents, folder, sizeof folder));
    CHECK(!_stricmp(folder, at("remember\\game")));
    CHECK(!rr95_read_remembered_game_folder(inside, NULL, folder, sizeof folder));
    CHECK(!rr95_read_remembered_game_folder(inside, documents, folder, 4));
}

static void test_settings_startup(void)
{
    make_game("startup\\game");
    make_folder(at("startup\\portable"));
    make_folder(at("startup\\blocked\\rr95.ini.tmp"));
    make_folder(at("startup\\documents"));
    make_folder(at("startup\\blocked-documents\\rr95\\rr95.ini.tmp"));
    const char *game = at("startup\\game");
    const char *portable = at("startup\\portable");
    const char *blocked = at("startup\\blocked");
    const char *documents = at("startup\\documents");
    const char *documents_ini = at("startup\\documents\\rr95\\rr95.ini");
    RRSettingsPaths paths;
    RRStartupSettings result;
    char folder[MAX_PATH];

    CHECK(rr95_choose_settings_paths(portable, game, documents, &paths));
    CHECK(!_stricmp(paths.primary, at("startup\\portable\\rr95.ini")) && !_stricmp(paths.fallback, documents_ini));
    CHECK(rr95_prepare_startup_settings(paths.primary, paths.fallback, game, true, &result) == RR_OK);
    CHECK(result.store && result.path == paths.primary);
    rr_settings_discard(result.store);
    CHECK(rr95_read_saved_game_folder(paths.primary, folder, sizeof folder) && !_stricmp(folder, game));
    CHECK(GetFileAttributesA(documents_ini) == INVALID_FILE_ATTRIBUTES);

    CHECK(rr95_choose_settings_paths(blocked, game, documents, &paths));
    CHECK(!_stricmp(paths.primary, at("startup\\blocked\\rr95.ini")) && !_stricmp(paths.fallback, documents_ini));
    CHECK(rr95_prepare_startup_settings(paths.primary, paths.fallback, game, true, &result) == RR_OK);
    CHECK(result.store && result.path == paths.fallback);
    rr_settings_discard(result.store);
    CHECK(GetFileAttributesA(paths.primary) == INVALID_FILE_ATTRIBUTES);
    CHECK(rr95_read_saved_game_folder(documents_ini, folder, sizeof folder) && !_stricmp(folder, game));
    CHECK(rr95_choose_settings_paths(blocked, game, documents, &paths));
    CHECK(!_stricmp(paths.primary, documents_ini) && !paths.fallback[0]);
    CHECK(rr95_read_remembered_game_folder(blocked, documents, folder, sizeof folder));
    CHECK(!_stricmp(folder, game));

    CHECK(rr95_choose_settings_paths(blocked, game, at("startup\\blocked-documents"), &paths));
    CHECK(paths.fallback[0]);
    CHECK(rr95_prepare_startup_settings(paths.primary, paths.fallback, game, true, &result) == RR_ERROR_IO);
    CHECK(!result.store && result.write_failed && result.path == paths.fallback);
    CHECK(strstr(result.error, "blocked-documents") && strstr(result.error, "rr95.ini.tmp"));

    CHECK(rr95_choose_settings_paths(blocked, game, game, &paths));
    CHECK(!paths.fallback[0]);
    CHECK(rr95_prepare_startup_settings(paths.primary, paths.fallback, game, true, &result) == RR_ERROR_IO);
    CHECK(!result.store && result.write_failed && result.path == paths.primary);
    CHECK(GetFileAttributesA(at("startup\\game\\rr95")) == INVALID_FILE_ATTRIBUTES);

    /* A caller supplying --settings must not be redirected even if its file is new. */
    const char *explicit_ini = at("startup\\blocked\\rr95.ini");
    CHECK(rr95_prepare_startup_settings(explicit_ini, documents_ini, game, false, &result) == RR_ERROR_IO);
    CHECK(!result.store && result.write_failed && result.path == explicit_ini);
    CHECK(GetFileAttributesA(explicit_ini) == INVALID_FILE_ATTRIBUTES);
}

static void check_file_text(const char *path, const char *expected)
{
    FILE *file = fopen(path, "rb");
    CHECK(file != NULL);
    if (!file) return;
    char text[3 * MAX_PATH];
    size_t size = fread(text, 1, sizeof text, file);
    CHECK(!ferror(file) && size == strlen(expected) && !memcmp(text, expected, size));
    fclose(file);
}

static void check_window_width(RRSettings *store, uint32_t expected)
{
    RRSettingsKey *key = NULL;
    CHECK(rr_settings_open_key(store, RR95_GAME_KEY, false, &key) == RR_OK);
    if (!key) return;
    uint32_t width;
    RRSettingType type;
    size_t size = sizeof width;
    CHECK(rr_settings_get(key, "RR95WindowWidth", &type, &width, &size) == RR_OK &&
          type == RR_SETTING_UINT32 && size == sizeof width && width == expected);
    rr_settings_close_key(key);
}

static void test_copy_blocked_portable_settings(void)
{
    make_folder(at("copy-profile\\documents"));
    const char *exe = at("copy-profile\\exe");
    const char *ini = at("copy-profile\\exe\\rr95.ini");
    const char *documents = at("copy-profile\\documents");
    const char *documents_ini = at("copy-profile\\documents\\rr95\\rr95.ini");
    const char *game = at("startup\\game");
    const char original[] = "[Display]\r\nwindow_width = 1024\r\n";
    write_file(ini, original);
    CHECK(SetFileAttributesA(ini, FILE_ATTRIBUTE_READONLY));
    RRSettingsPaths paths;
    CHECK(rr95_choose_settings_paths(exe, game, documents, &paths));
    CHECK(!_stricmp(paths.primary, ini) && !_stricmp(paths.fallback, documents_ini));
    RRStartupSettings result;
    CHECK(rr95_prepare_startup_settings(paths.primary, paths.fallback, game, true, &result) == RR_OK);
    CHECK(result.store && result.path == paths.fallback && !result.write_failed);
    check_window_width(result.store, 1024);
    RRSettingsKey *key = NULL;
    CHECK(rr_settings_open_key(result.store, RR95_GAME_KEY, false, &key) == RR_OK);
    if (key) {
        const uint32_t width = 1440;
        CHECK(rr_settings_set(key, "RR95WindowWidth", RR_SETTING_UINT32, &width, sizeof width) == RR_OK);
        rr_settings_close_key(key);
        CHECK(rr_settings_flush(result.store) == RR_OK);
    }
    rr_settings_discard(result.store);
    RRSettings *saved = NULL;
    CHECK(rr_settings_open(documents_ini, &saved) == RR_OK);
    check_window_width(saved, 1440);
    rr_settings_discard(saved);
    check_file_text(ini, original);
    CHECK(SetFileAttributesA(ini, FILE_ATTRIBUTE_NORMAL));
}

static void test_prefer_writable_settings(void)
{
    make_game("prefer-profile\\game");
    make_game("prefer-profile\\documents-game");
    const char *exe = at("prefer-profile\\exe");
    const char *ini = at("prefer-profile\\exe\\rr95.ini");
    const char *documents = at("prefer-profile\\documents");
    const char *documents_ini = at("prefer-profile\\documents\\rr95\\rr95.ini");
    const char *game = at("prefer-profile\\game");
    const char *documents_game = at("prefer-profile\\documents-game");
    char portable_text[3 * MAX_PATH], documents_text[3 * MAX_PATH];
    const char format[] = "[Game files]\ndata_folder = %s\n[Display]\nwindow_width = %u\n";
    snprintf(portable_text, sizeof portable_text, format, game, 1024u);
    snprintf(documents_text, sizeof documents_text, format, documents_game, 1600u);
    write_file(ini, portable_text);
    write_file(documents_ini, documents_text);

    /* A new-profile write cannot replace a Documents INI that appeared meanwhile. */
    RRSettings *snapshot = NULL;
    CHECK(rr_settings_open(ini, &snapshot) == RR_OK);
    CHECK(rr_settings_save_as_new(snapshot, documents_ini) == RR_ERROR_STATE);
    rr_settings_discard(snapshot);
    check_file_text(documents_ini, documents_text);

    RRSettingsPaths paths;
    char folder[MAX_PATH];
    CHECK(rr95_choose_settings_paths(exe, game, documents, &paths));
    CHECK(!_stricmp(paths.primary, ini) && !_stricmp(paths.fallback, documents_ini));
    CHECK(rr95_read_remembered_game_folder(exe, documents, folder, sizeof folder) && !_stricmp(folder, game));

    /* Deny the write after selection so the actual save, not just the probe, must fall back. */
    make_folder(at("prefer-profile\\exe\\rr95.ini.tmp"));
    RRStartupSettings result;
    CHECK(rr95_prepare_startup_settings(paths.primary, paths.fallback, documents_game, true, &result) == RR_OK);
    CHECK(result.store && result.path == paths.fallback);
    check_window_width(result.store, 1600);
    rr_settings_discard(result.store);
    check_file_text(ini, portable_text);

    CHECK(rr95_choose_settings_paths(exe, documents_game, documents, &paths));
    CHECK(!_stricmp(paths.primary, documents_ini) && !paths.fallback[0]);
    CHECK(rr95_read_remembered_game_folder(exe, documents, folder, sizeof folder) && !_stricmp(folder, documents_game));
    RRSettings *saved = NULL;
    CHECK(rr_settings_open(documents_ini, &saved) == RR_OK);
    check_window_width(saved, 1600);
    rr_settings_discard(saved);
}

static void test_paths(void)
{
    char previous[MAX_PATH], tap[MAX_PATH], frames[MAX_PATH], expected[MAX_PATH];
    CHECK(GetCurrentDirectoryA(sizeof previous, previous));
    make_folder(at("launch"));
    make_game("launch_game");
    CHECK(SetCurrentDirectoryA(at("launch")));
    CHECK(rr95_absolute_path("tap.wav", tap, sizeof tap));
    CHECK(rr95_absolute_path("out/frames/", frames, sizeof frames));
    CHECK(SetCurrentDirectoryA(at("launch_game")));
    CHECK(!_stricmp(tap, at("launch\\tap.wav")));
    CHECK(!_stricmp(frames, at("launch\\out\\frames")));
    CHECK(!rr95_path_inside(tap, at("launch_game")));
    CHECK(rr95_absolute_path("tap.wav", expected, sizeof expected));
    CHECK(rr95_path_inside(expected, at("launch_game")));
    CHECK(SetCurrentDirectoryA(previous));
    CHECK(!rr95_absolute_path("", tap, sizeof tap));
    CHECK(!rr95_absolute_path("C:\\x", tap, 3));

    CHECK(rr95_path_inside("C:\\Games\\RoadRash\\x.wav", "c:\\games\\roadrash"));
    CHECK(rr95_path_inside("C:\\Games\\RoadRash", "C:\\Games\\RoadRash\\"));
    CHECK(rr95_path_inside("C:/Games/RoadRash/Data/a", "C:\\Games\\RoadRash"));
    CHECK(!rr95_path_inside("C:\\Games\\RoadRash2\\x.wav", "C:\\Games\\RoadRash"));
    CHECK(!rr95_path_inside("C:\\Games\\Road", "C:\\Games\\RoadRash"));
    CHECK(rr95_path_inside("D:\\RoadRash\\x", "D:\\"));
    CHECK(!rr95_path_inside("E:\\RoadRash\\x", "D:\\"));
    CHECK(!rr95_path_inside("C:\\Games\\RoadRash\\..\\x.wav", "C:\\Games\\RoadRash"));
}

static void remove_tree(const char *path)
{
    char pattern[2 * MAX_PATH];
    snprintf(pattern, sizeof pattern, "%s\\*", path);
    WIN32_FIND_DATAA found;
    HANDLE search = FindFirstFileA(pattern, &found);
    if (search != INVALID_HANDLE_VALUE) {
        do {
            if (!strcmp(found.cFileName, ".") || !strcmp(found.cFileName, "..")) continue;
            char child[2 * MAX_PATH];
            snprintf(child, sizeof child, "%s\\%s", path, found.cFileName);
            if (found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                remove_tree(child);
            } else {
                SetFileAttributesA(child, FILE_ATTRIBUTE_NORMAL);
                DeleteFileA(child);
            }
        } while (FindNextFileA(search, &found));
        FindClose(search);
    }
    RemoveDirectoryA(path);
}

int main(int argc, char **argv)
{
    const char *directory = argc > 1 ? argv[1] : "game_folder_test";
    if (!GetFullPathNameA(directory, sizeof base, base, NULL)) {
        return 1;
    }
    remove_tree(base);
    make_folder(base);
    test_validation();
    test_steam_files();
    test_lookup_order();
#ifndef _WIN32
    test_linux_launchers();
#endif
    test_settings_paths();
    test_remembered_folder();
    test_settings_startup();
    test_copy_blocked_portable_settings();
    test_prefer_writable_settings();
    test_paths();
    if (failures) {
        fprintf(stderr, "%d game folder checks failed\n", failures);
        return 1;
    }
    puts("Game folder validation, the lookup order, Steam library files, rr95.ini placement and path resolution passed.");
    return 0;
}
