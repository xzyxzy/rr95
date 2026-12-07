#include "shim.h"
#include "../app/game_folder.h"
#include "../features/ps1_engines.h"
#include "../features/siren_3do.h"
#include "../platform/sdl3/platform_sdl3.h"
#include "../features/language.h"
#include "../features/units.h"
#include "../features/anniversary_videos.h"
#include "../features/showroom_videos.h"
#include "../video/mp4.h"
#include "../features/bike_colors.h"
#include "../features/rider_colors.h"
#include "../features/clouds_race.h"
#include "../features/race_music.h"
#include "../features/hq_music.h"
#include "../features/hq_effects.h"
#include "../features/jessie_video_audio.h"
#include "../features/skip_intro_credits.h"
#include "../features/klub_grudge.h"
#include "../features/lean_fix.h"
#include "../features/punch_shadow_fix.h"
#include "../features/odometer.h"
#include "../features/building_end_faces.h"
#include "../features/far_texture_colors.h"
#include "../features/course_map.h"
#include "../features/bike_menu_order.h"
#include "../features/restroom_pictures.h"
#include "../features/feature_files.h"
#include "../features/native_120hz.h"
#include "../features/race_detail.h"
#include "../features/draw_distance.h"
#include "../features/frame_limit.h"
#include "../features/vsync.h"
#include "../features/symmetric_steering.h"
#include "../features/fork_cop_fix.h"
#include "../features/city_pedestrian_fix.h"
#include "../features/rev_at_start.h"
#include "../features/menu_navigation.h"
#include "../features/gamepad_glyphs.h"
#include "../features/sharp_text.h"
#include "../features/ps1_controls.h"
#include "../features/vibration.h"
#include "../features/cd_player.h"
#include "../features/fast_midi_changes.h"
#include "../features/skip_music_silence.h"
#include "../features/taunt.h"
#include "../features/race_pause_controls.h"
#include "../features/sound_mix.h"
#include "../features/background_audio.h"
#include "../features/background_play.h"
#include "../features/opponents.h"
#include "../features/cop_frequency.h"
#include "../features/cop_aggression.h"
#include "../features/rider_aggression.h"
#include "../features/lan_adapter.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

ShimState g_shim;

static CRITICAL_SECTION log_lock;
static bool log_ready;

static void write_log(const char *prefix, const char *format, va_list args)
{
    if (!log_ready) {
        InitializeCriticalSection(&log_lock);
        log_ready = true;
    }
    EnterCriticalSection(&log_lock);
    fprintf(stderr, "rr95: %s", prefix);
    vfprintf(stderr, format, args);
    fputc('\n', stderr);
    fflush(stderr);
    LeaveCriticalSection(&log_lock);
}

void shim_log(const char *format, ...)
{
    va_list args;
    va_start(args, format);
    write_log("", format, args);
    va_end(args);
}

void shim_trace(const char *format, ...)
{
    if (!g_shim.config.trace) {
        return;
    }
    va_list args;
    va_start(args, format);
    write_log("trace: ", format, args);
    va_end(args);
}

typedef struct Reported {
    char key[160];
} Reported;

void shim_not_implemented(const char *function, const char *detail)
{
    static Reported reported[256];
    static int count;
    char key[160];
    snprintf(key, sizeof key, "%s|%s", function, detail ? detail : "");
    for (int i = 0; i < count; ++i) {
        if (!strcmp(reported[i].key, key)) {
            return;
        }
    }
    if (count < (int)(sizeof reported / sizeof reported[0])) {
        snprintf(reported[count++].key, sizeof reported[0].key, "%s", key);
    }
    shim_log("not implemented yet: %s (%s)", function, detail ? detail : "");
}

static bool under_data_directory(const char *path)
{
    char full[MAX_PATH];
    DWORD length = GetFullPathNameA(path, sizeof full, full, NULL);
    size_t root = strlen(g_shim.data_directory);
    if (!length || length >= sizeof full || !root) {
        return true;
    }
    for (char *p = full; *p; ++p) {
        if (*p == '/') *p = '\\';
    }
    return !_strnicmp(full, g_shim.data_directory, root) && (full[root] == '\\' || full[root] == 0);
}

static HANDLE WINAPI shim_CreateFileA(LPCSTR path, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES security,
                                      DWORD disposition, DWORD flags, HANDLE template_file)
{
    static HANDLE (WINAPI *native)(LPCSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);
    if (!native) {
        native = (void *)GetProcAddress(GetModuleHandleA("kernel32.dll"), "CreateFileA");
    }
    bool writes = (access & (GENERIC_WRITE | GENERIC_ALL | FILE_WRITE_DATA | FILE_APPEND_DATA | DELETE)) ||
                  disposition == CREATE_ALWAYS || disposition == CREATE_NEW ||
                  disposition == TRUNCATE_EXISTING || disposition == OPEN_ALWAYS;
    bool device = path && !strncmp(path, "\\\\.\\", 4);
    if (writes && path && !device && under_data_directory(path)) {
        shim_log("refused to write \"%s\": the game data folder is read only", path);
        SetLastError(ERROR_ACCESS_DENIED);
        return INVALID_HANDLE_VALUE;
    }
    return native(path, access, share, security, disposition, flags, template_file);
}
SHIM_IMPORT(CreateFileA, 28);

static void WINAPI shim_Sleep(DWORD milliseconds)
{
    if (GetCurrentThreadId() == g_shim.main_thread) {
        shim_present_if_dirty();
        shim_pump_platform_events();
    }
    SleepEx(milliseconds, FALSE);
}
SHIM_IMPORT(Sleep, 4);

LONGLONG shim_native_performance_counter(void)
{
    static BOOL (WINAPI *native)(LARGE_INTEGER *);
    if (!native) {
        native = (void *)GetProcAddress(GetModuleHandleA("kernel32.dll"), "QueryPerformanceCounter");
    }
    LARGE_INTEGER now;
    native(&now);
    return now.QuadPart;
}

static BOOL WINAPI shim_QueryPerformanceCounter(LARGE_INTEGER *out)
{
    static LONGLONG origin;
    if (!out) {
        return FALSE;
    }
    LONGLONG now = shim_native_performance_counter();
    if (!origin) {
        origin = now;
    }
    uint32_t speed = g_shim.config.race_speed > 1 ? g_shim.config.race_speed : 1;
    out->QuadPart = origin + (now - origin) * (LONGLONG)speed;
    return TRUE;
}
SHIM_IMPORT(QueryPerformanceCounter, 4);

static DWORD WINAPI shim_WaitForSingleObject(HANDLE handle, DWORD milliseconds)
{
    static DWORD (WINAPI *native)(HANDLE, DWORD);
    if (!native) {
        native = (void *)GetProcAddress(GetModuleHandleA("kernel32.dll"), "WaitForSingleObject");
    }
    if (GetCurrentThreadId() != g_shim.main_thread || !milliseconds) {
        return native(handle, milliseconds);
    }
    ULONGLONG start = GetTickCount64();
    for (;;) {
        shim_present_if_dirty();
        DWORD slice = 4;
        if (milliseconds != INFINITE) {
            ULONGLONG spent = GetTickCount64() - start;
            if (spent >= milliseconds) {
                return native(handle, 0);
            }
            if (milliseconds - spent < slice) {
                slice = (DWORD)(milliseconds - spent);
            }
        }
        DWORD result = native(handle, slice);
        if (result != WAIT_TIMEOUT) {
            return result;
        }
    }
}
SHIM_IMPORT(WaitForSingleObject, 8);

static HMODULE WINAPI shim_LoadLibraryA(LPCSTR path)
{
    HMODULE module = LoadLibraryExA(path, NULL, LOAD_LIBRARY_AS_DATAFILE);
    if (module) {
        shim_log("loaded \"%s\" as a resource-only module", path);
    }
    return module;
}
SHIM_IMPORT(LoadLibraryA, 4);

static int WINAPI shim_AddFontResourceA(LPCSTR path)
{
    int fonts = AddFontResourceExA(path, FR_PRIVATE, NULL);
    shim_trace("AddFontResourceExA(%s, FR_PRIVATE) -> %d", path ? path : "(null)", fonts);
    return fonts;
}
SHIM_IMPORT(AddFontResourceA, 4);

static BOOL WINAPI shim_RemoveFontResourceA(LPCSTR path)
{
    return RemoveFontResourceExA(path, FR_PRIVATE, NULL);
}
SHIM_IMPORT(RemoveFontResourceA, 4);

static void canonical_directory(const char *input, char *output, size_t size)
{
    DWORD length = GetFullPathNameA(input, (DWORD)size, output, NULL);
    if (!length || length >= size) {
        snprintf(output, size, "%s", input);
    }
    for (char *p = output; *p; ++p) {
        if (*p == '/') *p = '\\';
    }
    size_t end = strlen(output);
    while (end > 3 && output[end - 1] == '\\') {
        output[--end] = 0;
    }
}

static void settings_utf8(const char *input, char *out, int size)
{
    WCHAR wide[RR95_PATH_MAX + 128];
    if (!MultiByteToWideChar(CP_ACP, 0, input, -1, wide, (int)(sizeof wide / sizeof wide[0])) ||
        !WideCharToMultiByte(CP_UTF8, 0, wide, -1, out, size, NULL, NULL)) {
        snprintf(out, (size_t)size, "%s", input);
    }
}

static void settings_problem(const ShimConfig *config, const char *detail, bool writing)
{
    static const struct { LANGID language; const char *text; } texts[] = {
        {LANG_GERMAN, "Road Rash kann seine Einstellungsdatei nicht lesen:\n\n%s\n\n%s\n\n"
                      "Korrigiere diese Zeile oder lösche die Datei, um mit den Standardeinstellungen neu zu beginnen."},
        {LANG_FRENCH, "Road Rash ne peut pas lire son fichier de réglages :\n\n%s\n\n%s\n\n"
                      "Corrigez cette ligne ou supprimez le fichier pour repartir avec les réglages par défaut."},
        {LANG_ITALIAN, "Road Rash non riesce a leggere il file delle impostazioni:\n\n%s\n\n%s\n\n"
                       "Correggi quella riga oppure elimina il file per ripartire con le impostazioni predefinite."},
        {LANG_SPANISH, "Road Rash no puede leer su archivo de configuración:\n\n%s\n\n%s\n\n"
                       "Corrige esa línea o elimina el archivo para empezar de nuevo con la configuración predeterminada."},
        {LANG_FINNISH, "Road Rash ei pysty lukemaan asetustiedostoaan:\n\n%s\n\n%s\n\n"
                       "Korjaa kyseinen rivi tai poista tiedosto, niin peli aloittaa oletusasetuksilla."},
    };
    const char *format;
    char reason[3 * (RR95_PATH_MAX + 128)];
    if (writing) {
        format = "Road Rash could not save its settings file:\n\n%s\n\n%s\n\n"
                 "Make the folder writable, or use --settings <file> to choose a writable location.";
        settings_utf8(detail, reason, sizeof reason);
        detail = reason;
    } else {
        format = "Road Rash cannot read its settings file:\n\n%s\n\n%s\n\n"
                 "Correct that line, or delete the file to start again with default settings.";
        LANGID language = PRIMARYLANGID(GetUserDefaultUILanguage());
        for (size_t i = 0; i < sizeof texts / sizeof texts[0]; ++i) {
            if (texts[i].language == language) format = texts[i].text;
        }
    }
    char path[MAX_PATH * 3];
    settings_utf8(config->settings_path, path, sizeof path);
    char text[sizeof path + sizeof reason + 256];
    snprintf(text, sizeof text, format, path, detail);
    if (config->log_dialogs) {
        shim_log("message box \"RR95\": %s", text);
        return;
    }
    if (g_shim.platform_api->show_error(g_shim.platform, NULL, "RR95", text) != RR_OK) {
        shim_log("message box failed: %s", g_shim.platform_api->last_error(g_shim.platform));
    }
}

bool shim_startup(const ShimConfig *config, bool create_settings_parent, const char *settings_fallback)
{
    g_shim.config = *config;
    g_shim.main_thread = GetCurrentThreadId();
    canonical_directory(config->data_directory, g_shim.data_directory, sizeof g_shim.data_directory);
    g_shim.platform_api = rr_platform_sdl3();
    g_shim.renderer_api = rr_renderer_sdl3();
    RRPlatformDesc desc = {g_shim.data_directory};
    RRStatus status = g_shim.platform_api->initialize(&desc, &g_shim.platform);
    if (status != RR_OK) {
        shim_log("platform initialization failed (status %d)", (int)status);
        return false;
    }
    g_shim.start_ms = g_shim.platform_api->ticks_ms(g_shim.platform);
    RRStartupSettings settings;
    status = rr95_prepare_startup_settings(config->settings_path, settings_fallback, g_shim.data_directory,
                                           create_settings_parent, &settings);
    if (settings.path != config->settings_path) {
        shim_log("settings: could not save %s; %s Documents settings at %s",
                 config->settings_path, status == RR_OK ? "using" : "could not use", settings.path);
    }
    g_shim.config.settings_path = settings.path;
    if (status != RR_OK) {
        if (settings.write_failed) shim_log("writing settings failed: %s", settings.error);
        else shim_log("cannot open settings %s: %s (status %d)", settings.path, settings.error, (int)status);
        settings_problem(&g_shim.config, settings.error, settings.write_failed);
        return false;
    }
    g_shim.settings = settings.store;
    for (size_t i = 0; i < rr_settings_warning_count(g_shim.settings); ++i) {
        shim_log("settings: %s", rr_settings_warning(g_shim.settings, i));
    }
    shim_registry_startup();
    status = rr_display_load_initial(g_shim.settings, &g_shim.display, &g_shim.default_window_size);
    if (status != RR_OK) {
        shim_log("cannot load display settings (status %d)", (int)status);
        return false;
    }
    if (!rr95_units_startup(g_shim.settings)) {
        shim_log("cannot load unit settings");
        return false;
    }
    if (!rr95_language_startup(g_shim.settings, g_shim.data_directory)) {
        shim_log("cannot load language settings");
        return false;
    }
    if (!rr95_showroom_startup(g_shim.settings,
                              g_shim.platform_api->executable_directory(g_shim.platform), g_shim.data_directory)) {
        shim_log("cannot load showroom video settings");
        return false;
    }
    if (!rr95_videos_startup(g_shim.settings, g_shim.data_directory)) {
        shim_log("cannot load video quality settings");
        return false;
    }
    if (!rr95_jessie_audio_startup(g_shim.settings)) {
        shim_log("cannot load Jessie video audio settings");
        return false;
    }
    char warm[MAX_PATH];
    if (rr95_videos_warm_path(warm, sizeof warm)) rr_mp4_warm(warm);
    if (!rr95_bike_colors_startup(g_shim.settings)) {
        shim_log("cannot load bike color settings");
        return false;
    }
    if (!rr95_rider_colors_startup(g_shim.settings, g_shim.data_directory)) {
        shim_log("cannot load rider color settings");
        return false;
    }
    if (!rr95_clouds_race_startup(g_shim.settings)) {
        shim_log("cannot load cloud settings");
        return false;
    }
    if (!rr95_skip_intro_startup(g_shim.settings)) {
        shim_log("cannot load intro settings");
        return false;
    }
    rr95_background_audio_startup();
    if (!rr95_background_play_startup(g_shim.settings)) {
        shim_log("cannot load game in background settings");
        return false;
    }
    if (!rr95_opponents_startup(g_shim.settings)) {
        shim_log("cannot load opponent settings");
        return false;
    }
    if (!rr95_cop_frequency_startup(g_shim.settings)) {
        shim_log("cannot load cop frequency settings");
        return false;
    }
    if (!rr95_cop_aggression_startup(g_shim.settings)) {
        shim_log("cannot load cop aggression settings");
        return false;
    }
    if (!rr95_rider_aggression_startup(g_shim.settings)) {
        shim_log("cannot load rider aggression settings");
        return false;
    }
    if (!rr95_klub_grudge_startup(g_shim.settings)) {
        shim_log("cannot load Klub grudge settings");
        return false;
    }
    if (!rr95_native120_startup(g_shim.settings)) {
        shim_log("cannot load native 120 Hz settings");
        return false;
    }
    if (!rr95_race_detail_startup(g_shim.settings)) {
        shim_log("cannot load race detail setting");
        return false;
    }
    if (!rr95_draw_distance_startup(g_shim.settings)) {
        shim_log("cannot load draw distance setting");
        return false;
    }
    if (!rr95_frame_limit_startup(g_shim.settings)) {
        shim_log("cannot load frame limiter settings");
        return false;
    }
    if (!rr95_vsync_startup(g_shim.settings)) {
        shim_log("cannot load vsync setting");
        return false;
    }
    if (!rr95_lean_fix_startup(g_shim.settings)) {
        shim_log("cannot load lean fix settings");
        return false;
    }
    if (!rr95_punch_shadow_fix_startup(g_shim.settings)) {
        shim_log("cannot load punch shadow fix settings");
        return false;
    }
    if (!rr95_odometer_startup(g_shim.settings)) {
        shim_log("cannot load odometer settings");
        return false;
    }
    if (!rr95_far_texture_colors_startup(g_shim.settings)) {
        shim_log("cannot load far texture colors settings");
        return false;
    }
    char texture_cache_dir[MAX_PATH];
    if (!rr95_exe_path(texture_cache_dir, sizeof texture_cache_dir, "rr95data") ||
        under_data_directory(texture_cache_dir)) texture_cache_dir[0] = 0;
    rr95_far_texture_colors_cache_in(texture_cache_dir);
    if (!rr95_building_end_faces_startup(g_shim.settings)) {
        shim_log("cannot load tiled building ends settings");
        return false;
    }
    if (!rr95_bike_menu_order_startup(g_shim.settings)) {
        shim_log("cannot load bike menu order settings");
        return false;
    }
    if (!rr95_symmetric_steering_startup(g_shim.settings)) {
        shim_log("cannot load symmetric steering settings");
        return false;
    }
    if (!rr95_fork_cop_fix_startup(g_shim.settings)) {
        shim_log("cannot load fork cop fix settings");
        return false;
    }
    if (!rr95_city_pedestrian_fix_startup(g_shim.settings)) {
        shim_log("cannot load City pedestrian fix settings");
        return false;
    }
    if (!rr95_rev_at_start_startup(g_shim.settings)) {
        shim_log("cannot load rev at start settings");
        return false;
    }
    if (!rr95_course_map_startup(g_shim.settings)) {
        shim_log("cannot load course map settings");
        return false;
    }
    char restroom_art[MAX_PATH];
    if (!rr95_exe_path(restroom_art, sizeof restroom_art, "rr95data\\IMAGES\\")) restroom_art[0] = 0;
    if (!rr95_restroom_pictures_startup(g_shim.settings, restroom_art)) {
        shim_log("cannot load restroom picture settings");
        return false;
    }
    shim_log("restroom pictures: %s, %d of 6 offered", rr95_restroom_pictures_enabled() ? "every one" : "original two",
             rr95_restroom_pictures_offered());
    if (!rr95_menu_nav_startup(g_shim.settings)) {
        shim_log("cannot load menu navigation settings");
        return false;
    }
    rr95_gamepad_glyphs_startup(g_shim.settings);
    if (!rr95_ps1_controls_startup(g_shim.settings)) {
        shim_log("cannot load PlayStation control settings");
        return false;
    }
    if (!rr95_vibration_startup(g_shim.settings)) {
        shim_log("cannot load vibration settings");
        return false;
    }
    if (!rr95_fast_midi_startup(g_shim.settings) || !rr95_music_silence_startup(g_shim.settings) ||
        !rr95_cd_player_startup(g_shim.settings)) {
        shim_log("cannot load CD player settings");
        return false;
    }
    if (!rr95_taunt_startup(g_shim.settings)) {
        shim_log("cannot load taunt settings");
        return false;
    }
    rr95_race_pause_startup();
    if (!rr95_sound_mix_startup(g_shim.settings)) {
        shim_log("cannot load sound mix settings");
        return false;
    }
    if (!rr95_lan_startup(g_shim.settings)) {
        shim_log("cannot load LAN adapter settings");
        return false;
    }
    rr_display_override(&g_shim.display, &config->display_overrides, config->display_override_mask);
    shim_log("data folder %s, settings %s", g_shim.data_directory, g_shim.config.settings_path);
    return true;
}

void shim_shutdown(void)
{
    shim_mci_shutdown();
    rr95_jessie_audio_shutdown();
    shim_midi_shutdown();
    rr95_ps1_engines_shutdown();
    rr95_siren_3do_shutdown();
    rr95_race_music_shutdown();
    rr95_hq_music_shutdown();
    rr95_hq_effects_shutdown();
    shim_audio_shutdown();
    shim_registry_shutdown();
    rr95_race_pause_shutdown();
    rr95_ps1_controls_shutdown();
    rr95_gamepad_glyphs_shutdown();
    rr95_vibration_shutdown();
    rr95_cd_player_shutdown();
    rr95_taunt_shutdown();
    rr95_language_shutdown();
    shim_window_shutdown();
    if (g_shim.settings) {
        RRStatus status = rr_settings_close(g_shim.settings);
        if (status != RR_OK) {
            shim_log("saving settings failed: %s", rr_settings_last_error(g_shim.settings));
        }
        g_shim.settings = NULL;
    }
    if (g_shim.platform) {
        g_shim.platform_api->shutdown(g_shim.platform);
        g_shim.platform = NULL;
    }
    rr95_sharp_text_shutdown();
    shim_log("shut down cleanly");
}
