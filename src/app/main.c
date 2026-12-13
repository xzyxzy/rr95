#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

#include "../platform/sdl3/platform_sdl3.h"
#include "../shim/shim.h"
#include "../compat/race_autopilot.h"
#include "../features/ps1_engines.h"
#include "../features/siren_3do.h"
#include "../compat/race_close.h"
#include "../compat/pad_controls.h"
#include "../features/sharp_text.h"
#ifdef RR95_PORTABLE_GDI
#include "../features/menu_fonts.h"
#endif
#include "../features/race_picture.h"
#include "../features/race_resolution.h"
#include "../features/bike_shadows.h"
#include "../features/full_color_twin.h"
#include "../features/distance_haze.h"
#include "../features/save_screen.h"
#include "../features/rider_colors_screen.h"
#include "../features/grudge_sheet.h"
#include "../features/lan_adapter.h"
#include "../features/lan_lobby_screen.h"
#include "../features/options_shadow.h"
#include "../features/options_categories.h"
#include "../features/gamepad_glyphs.h"
#include "../features/ps1_controls.h"
#include "../features/vibration.h"
#include "../features/cd_player.h"
#include "../features/course_map.h"
#include "../features/taunt.h"
#include "../features/race_pause_controls.h"
#include "../features/native_120hz.h"
#include "../features/background_play.h"
#include "../features/widescreen.h"
#include "../features/full_color_pictures.h"
#include "window_memory.h"
#include "../features/race_music.h"
#include "../features/hq_music.h"
#include "../features/hq_effects.h"
#ifndef _WIN32
#include "../compat/text_entry_bridge.h"
#endif
#include "../features/achievements.h"
#include "../features/achievements_runtime.h"
#include "../features/achievements_screen.h"
#include "folder_picker.h"
#include "game_folder.h"

int WINAPI WinMain(HINSTANCE instance, HINSTANCE previous, LPSTR command_line, int show);

static RRSettingsPaths settings_paths;

static void usage(void)
{
    fputs("usage: rr95 [--data-dir <Road Rash folder>] [options] [game arguments]\n"
          "  --data-dir <folder>      the game files; without it rr95 looks for them itself\n"
          "  --settings <file>        settings file (default: rr95.ini beside rr95.exe)\n"
          "  --window-size <WxH>     window client size, from 320x240 to 16384x16384\n"
          "  --windowed              use a resizable window\n"
          "  --fullscreen            borderless desktop fullscreen\n"
          "  --monitor <n>           fullscreen display; 0 follows the primary monitor\n"
          "  --integer-scaling       enlarge by whole pixels, with black borders\n"
          "  --no-integer-scaling    fit the picture to the window, keeping its aspect\n"
          "  --list-monitors         list displays without starting the game\n"
          "  --log <file>             write the port log to a file\n"
          "  --capture-frames <dir>   save each new presented frame as a PNG (debug)\n"
          "  --capture-max <n>        stop after n captured frames (default 8)\n"
          "  --capture-interval <ms>  save at most one frame per interval (debug)\n"
          "  --quit-after-ms <n>      close the window after n milliseconds (debug)\n"
          "  --log-dialogs            log message boxes instead of showing them (debug)\n"
          "  --press <ms>:<key>       queue a key press in SDL's event queue (debug; key is a\n"
          "                           letter, a digit, f1 to f12 or a name such as return,\n"
          "                           escape, space, up, insert or pageup)\n"
          "  --hold <ms>:<key>:<n>    queue a key down, then its key up n milliseconds later\n"
          "  --race-speed <n>         run the game's race clock n times faster, 1 to 20 (debug)\n"
          "  --render-fps <n>         limit managed race presentation to 1 to 120 FPS\n"
          "                           without slowing physics (debug)\n"
          "  --autopilot              hold the throttle and steer in races through SDL key\n"
          "                           events, for unattended race tests (debug)\n"
          "  --autopilot-left         take the left road at forks (debug; works with\n"
          "                           --pad-autopilot too)\n"
          "  --no-cops                with --autopilot, remove the cop when it appears in a\n"
          "                           race that is not a network race (debug)\n"
          "  --autopilot-idle         log races like --autopilot but leave the bike standing\n"
          "                           on the grid (debug)\n"
          "  --pad-autopilot          the same through a virtual game controller: right\n"
          "                           trigger and left stick (debug)\n"
          "  --focus <ms>:<lost|gained>  act as if the window lost or gained focus (debug)\n"
          "  --virtual-pad            attach a virtual game controller in SDL (debug)\n"
          "  --pad <ms>:<input>:<n>   press a virtual controller input for n milliseconds\n"
          "                           (debug; a b x y lb rb lt rt back start ls rs, dpad-up,\n"
          "                           dpad-down, dpad-left, dpad-right, or an axis lx, ly, rx\n"
          "                           or ry with a value, as lx@-32768)\n"
          "  --audio-tap <file.wav>   write the mixed SDL3 audio output to a WAV file and log\n"
          "                           its peak and RMS level each second (debug)\n"
          "  --trace                 log every window, registry and surface call (debug)\n"
          "  --twin-check             compare every race frame's full-color twin with the\n"
          "                           8-bit picture and log any pixel that differs (test)\n"
          "  --lan-loopback <1|2>     test only: LAN races between two copies on this PC,\n"
          "                           copy 1 on 127.0.0.1 and copy 2 on 127.0.0.2\n"
          "  --achievements-test      test only: races with the test switches above still\n"
          "                           count toward achievements\n"
          "  --achievements-event <[ms:]id>  test only: unlock an achievement, or champion<n>\n"
          "                           for character n, ms after start (repeatable)\n"
          "  --achievements-file <file>  test only: keep achievements in this file\n",
          stderr);
}

static void capture_ready(RRRenderer *renderer)
{
    RRStatus status = rr_renderer_sdl3_set_capture(renderer, g_shim.config.capture_directory,
                                                   g_shim.config.capture_max);
    if (status == RR_OK) {
        status = rr_renderer_sdl3_set_capture_interval(renderer, g_shim.config.capture_interval_ms);
    }
    if (status != RR_OK) {
        shim_log("frame capture could not start (status %d)", (int)status);
    }
}

static RRKey key_named(const char *name, size_t length)
{
    static const struct { const char *name; RRKey key; } names[] = {
        {"return", RR_KEY_RETURN}, {"escape", RR_KEY_ESCAPE}, {"space", RR_KEY_SPACE},
        {"tab", RR_KEY_TAB}, {"up", RR_KEY_UP}, {"down", RR_KEY_DOWN}, {"left", RR_KEY_LEFT},
        {"right", RR_KEY_RIGHT}, {"insert", RR_KEY_INSERT}, {"delete", RR_KEY_DELETE},
        {"home", RR_KEY_HOME}, {"end", RR_KEY_END}, {"pageup", RR_KEY_PAGE_UP},
        {"pagedown", RR_KEY_PAGE_DOWN}, {"pause", RR_KEY_PAUSE}, {"backspace", RR_KEY_BACKSPACE},
        {"lshift", RR_KEY_LEFT_SHIFT}, {"lctrl", RR_KEY_LEFT_CTRL}, {"lalt", RR_KEY_LEFT_ALT},
        {"kp0", RR_KEY_KP_0}, {"kpenter", RR_KEY_KP_ENTER},
    };
    if (length == 1 && name[0] >= 'a' && name[0] <= 'z') {
        return (RRKey)(RR_KEY_A + (name[0] - 'a'));
    }
    if (length == 1 && name[0] >= '1' && name[0] <= '9') {
        return (RRKey)(RR_KEY_1 + (name[0] - '1'));
    }
    if (length == 1 && name[0] == '0') {
        return RR_KEY_0;
    }
    if ((length == 2 || length == 3) && name[0] == 'f') {
        int number = atoi(name + 1);
        if (number >= 1 && number <= 12) {
            return (RRKey)(RR_KEY_F1 + number - 1);
        }
    }
    for (size_t i = 0; i < sizeof names / sizeof names[0]; ++i) {
        if (strlen(names[i].name) == length && !strncmp(name, names[i].name, length)) {
            return names[i].key;
        }
    }
    return RR_KEY_UNKNOWN;
}

static bool decimal(const char *text, uint32_t low, uint32_t high, uint32_t *out)
{
    uint64_t value = 0;
    if (!text || *text < '0' || *text > '9') return false;
    for (; *text >= '0' && *text <= '9'; ++text) {
        value = value * 10 + (uint64_t)(*text - '0');
        if (value > high) return false;
    }
    if (*text || value < low) return false;
    *out = (uint32_t)value;
    return true;
}

static bool parse_key_event(const char *text, bool hold, ShimKeyPress *out)
{
    char *end = NULL;
    unsigned long at = strtoul(text, &end, 10);
    if (!end || end == text || *end != ':') {
        return false;
    }
    const char *name = end + 1;
    const char *colon = strchr(name, ':');
    if (hold != (colon != NULL)) {
        return false;
    }
    size_t length = colon ? (size_t)(colon - name) : strlen(name);
    RRKey key = key_named(name, length);
    unsigned long duration = 0;
    if (hold) {
        duration = strtoul(colon + 1, &end, 10);
        if (!duration || *end) {
            return false;
        }
    }
    if (key == RR_KEY_UNKNOWN) {
        return false;
    }
    memset(out, 0, sizeof *out);
    out->at_ms = (uint32_t)at;
    out->hold_ms = (uint32_t)duration;
    out->key = key;
    return true;
}

static bool parse_focus_event(const char *text, ShimFocusChange *out)
{
    char *end = NULL;
    unsigned long at = strtoul(text, &end, 10);
    if (!end || end == text || *end != ':') return false;
    if (strcmp(end + 1, "lost") && strcmp(end + 1, "gained")) return false;
    *out = (ShimFocusChange){(uint32_t)at, !strcmp(end + 1, "gained"), false};
    return true;
}

static bool parse_pad_event(const char *text, ShimPadPress *out)
{
    static const struct { const char *name; bool is_axis; int index; int value; } inputs[] = {
        {"a", false, RR_PAD_SOUTH, 0}, {"b", false, RR_PAD_EAST, 0}, {"x", false, RR_PAD_WEST, 0},
        {"y", false, RR_PAD_NORTH, 0}, {"lb", false, RR_PAD_LEFT_SHOULDER, 0},
        {"rb", false, RR_PAD_RIGHT_SHOULDER, 0}, {"back", false, RR_PAD_BACK, 0},
        {"start", false, RR_PAD_START, 0}, {"ls", false, RR_PAD_LEFT_STICK, 0},
        {"rs", false, RR_PAD_RIGHT_STICK, 0}, {"dpad-up", false, RR_PAD_DPAD_UP, 0},
        {"dpad-down", false, RR_PAD_DPAD_DOWN, 0}, {"dpad-left", false, RR_PAD_DPAD_LEFT, 0},
        {"dpad-right", false, RR_PAD_DPAD_RIGHT, 0}, {"lt", true, RR_PAD_LEFT_TRIGGER, 32767},
        {"rt", true, RR_PAD_RIGHT_TRIGGER, 32767}, {"lx", true, RR_PAD_LEFT_X, 0},
        {"ly", true, RR_PAD_LEFT_Y, 0}, {"rx", true, RR_PAD_RIGHT_X, 0}, {"ry", true, RR_PAD_RIGHT_Y, 0},
    };
    char *end = NULL;
    unsigned long at = strtoul(text, &end, 10);
    if (!end || end == text || *end != ':') {
        return false;
    }
    const char *name = end + 1;
    const char *colon = strchr(name, ':');
    if (!colon) {
        return false;
    }
    const char *at_sign = memchr(name, '@', (size_t)(colon - name));
    size_t length = (size_t)((at_sign ? at_sign : colon) - name);
    unsigned long duration = strtoul(colon + 1, &end, 10);
    if (!duration || *end) {
        return false;
    }
    for (size_t i = 0; i < sizeof inputs / sizeof inputs[0]; ++i) {
        if (strlen(inputs[i].name) != length || strncmp(name, inputs[i].name, length)) {
            continue;
        }
        long value = inputs[i].value;
        if (at_sign) {
            value = strtol(at_sign + 1, &end, 10);
            if (!inputs[i].is_axis || end != colon || value < -32768 || value > 32767) {
                return false;
            }
        } else if (inputs[i].is_axis && !value) {
            return false;
        }
        memset(out, 0, sizeof *out);
        out->at_ms = (uint32_t)at;
        out->hold_ms = (uint32_t)duration;
        out->is_axis = inputs[i].is_axis;
        out->index = inputs[i].index;
        out->value = (int)value;
        return true;
    }
    return false;
}

static void at_exit(void)
{
    shim_shutdown();
}

typedef struct EarlyLog {
    char lines[16][1024];
    int count;
} EarlyLog;

static EarlyLog early_log;

static void remember_line(void *context, const char *line)
{
    (void)context;
    if (early_log.count < (int)(sizeof early_log.lines / sizeof early_log.lines[0])) {
        snprintf(early_log.lines[early_log.count++], sizeof early_log.lines[0], "%s", line);
    }
}

static void flush_early_log(void)
{
    for (int i = 0; i < early_log.count; ++i) {
        shim_log("%s", early_log.lines[i]);
    }
    early_log.count = 0;
}

static bool resolve_option(const char *option, const char **value, char *storage, size_t size)
{
    if (!*value) {
        return true;
    }
    if (!rr95_absolute_path(*value, storage, size)) {
        fprintf(stderr, "rr95: %s %s is not a usable path\n", option, *value);
        return false;
    }
    *value = storage;
    return true;
}

static bool outside_game_folder(const char *option, const char *path, const char *game_folder)
{
    if (path && rr95_path_inside(path, game_folder)) {
        fprintf(stderr, "rr95: %s %s is inside the game folder %s, which rr95 never writes to\n",
                option, path, game_folder);
        return false;
    }
    return true;
}

static int list_monitors(void)
{
    const RRPlatformApi *api = rr_platform_sdl3();
    RRPlatform *platform = NULL;
    RRPlatformDesc desc = {""};
    if (api->initialize(&desc, &platform) != RR_OK) return 1;
    uint32_t count = 0;
    RRStatus status = api->display_count(platform, &count);
    for (uint32_t i = 0; status == RR_OK && i <= count; ++i) {
        RRDisplayInfo info;
        status = api->display_info(platform, i, &info);
        if (status == RR_OK)
            printf("%u: %s (%ux%u)%s%s\n", (unsigned)i, info.name, (unsigned)info.width,
                   (unsigned)info.height, info.primary ? " [primary]" : "", i ? "" : " [automatic]");
    }
    if (status != RR_OK) fprintf(stderr, "rr95: monitor listing failed: %s\n", api->last_error(platform));
    api->shutdown(platform);
    return status == RR_OK ? 0 : 1;
}

static void controller_pump(const RRPadState *pad)
{
    rr95_gamepad_glyphs_pad(pad);
    rr95_vibration_pump(pad);
    rr95_taunt_pad(pad);
    rr95_cd_player_pad(pad);
#ifndef _WIN32
    extern BYTE g_nDialogCursorDepth, g_bChatEntryActive;
    static bool typed;
    bool typing = (rr95_text_entry_open() && (g_nDialogCursorDepth || g_shim.modal_panel)) || g_bChatEntryActive;
    if (typing != typed && rr_platform_sdl3_text_input(g_shim.window, typing) == RR_OK) {
        typed = typing;
        shim_log("text input %s", typing ? "on while a text field is open" : "off");
    }
#endif
}

static void race_layers(RRPresentation *presentation)
{
    rr95_race_pause_layer(presentation);
    rr95_course_map_layer(presentation);
    rr95_cd_player_layer(presentation);
}

static void controller_focus(bool focused)
{
    bool pad = rr95_background_play_runs(focused);
    g_shim.pad_blocked = !pad;
    rr95_vibration_focus(pad);
    rr95_taunt_focus(focused);
    rr95_taunt_pad_focus(pad);
    rr95_cd_player_focus(focused);
    rr95_cd_player_pad_focus(pad);
    rr95_gamepad_glyphs_focus(focused);
    rr95_ps1_controls_focus(pad);
    rr95_race_pause_focus(focused);
    rr95_race_pause_pad_focus(pad);
    rr95_native120_focus(pad);
    rr95_background_play_focus(focused);
}

int main(int argc, char **argv)
{
    ShimConfig config;
    bool autopilot = false;
    bool autopilot_idle = false;
    bool autopilot_left = false;
    bool no_cops = false;
    bool pad_autopilot = false;
    bool show_monitors = false;
    bool achievements_test = false;
    const char *achievements_file = NULL;
    memset(&config, 0, sizeof config);
    rr_display_defaults(&config.display_overrides);
    config.capture_max = 8;
    const char *log_path = NULL;
    char **game_argv = calloc((size_t)argc + 1, sizeof *game_argv);
    int game_argc = 0;
    if (!game_argv) {
        return 1;
    }
    game_argv[game_argc++] = argv[0];
    for (int i = 1; i < argc; ++i) {
        const char *arg = argv[i];
        bool has_value = i + 1 < argc;
        int display_option = rr_display_parse_option(argc, argv, &i, &config.display_overrides,
                                                     &config.display_override_mask);
        if (display_option < 0) {
            usage();
            free(game_argv);
            return 2;
        }
        if (display_option) continue;
        if (!strcmp(arg, "--list-monitors")) {
            show_monitors = true;
        } else if (!strcmp(arg, "--data-dir") && has_value) {
            config.data_directory = argv[++i];
        } else if (!strcmp(arg, "--settings") && has_value) {
            config.settings_path = argv[++i];
        } else if (!strcmp(arg, "--log") && has_value) {
            log_path = argv[++i];
        } else if (!strcmp(arg, "--capture-frames") && has_value) {
            config.capture_directory = argv[++i];
        } else if ((!strcmp(arg, "--capture-max") || !strcmp(arg, "--capture-interval") ||
                    !strcmp(arg, "--quit-after-ms")) && has_value) {
            uint32_t *value = !strcmp(arg, "--capture-max") ? &config.capture_max :
                              !strcmp(arg, "--capture-interval") ? &config.capture_interval_ms : &config.quit_after_ms;
            if (!decimal(argv[++i], 0, UINT32_MAX, value)) {
                usage();
                free(game_argv);
                return 2;
            }
        } else if ((!strcmp(arg, "--press") || !strcmp(arg, "--hold")) && has_value) {
            if (config.key_press_count == SHIM_MAX_KEY_PRESSES ||
                !parse_key_event(argv[i + 1], !strcmp(arg, "--hold"),
                                 &config.key_presses[config.key_press_count])) {
                usage();
                return 2;
            }
            ++config.key_press_count;
            ++i;
        } else if (!strcmp(arg, "--race-speed") && has_value) {
            if (!decimal(argv[++i], 1, 20, &config.race_speed)) {
                usage();
                return 2;
            }
        } else if (!strcmp(arg, "--render-fps") && has_value) {
            if (!decimal(argv[++i], 1, 120, &config.render_fps)) {
                usage();
                return 2;
            }
        } else if (!strcmp(arg, "--audio-tap") && has_value) {
            config.audio_tap_path = argv[++i];
        } else if (!strcmp(arg, "--pad") && has_value) {
            if (config.pad_press_count == SHIM_MAX_PAD_PRESSES ||
                !parse_pad_event(argv[++i], &config.pad_presses[config.pad_press_count])) {
                usage();
                return 2;
            }
            ++config.pad_press_count;
            config.virtual_pad = true;
        } else if (!strcmp(arg, "--focus") && has_value) {
            if (config.focus_change_count == SHIM_MAX_FOCUS_CHANGES ||
                !parse_focus_event(argv[++i], &config.focus_changes[config.focus_change_count])) {
                usage();
                return 2;
            }
            ++config.focus_change_count;
        } else if (!strcmp(arg, "--virtual-pad")) {
            config.virtual_pad = true;
        } else if (!strcmp(arg, "--pad-autopilot")) {
            pad_autopilot = true;
            config.virtual_pad = true;
        } else if (!strcmp(arg, "--autopilot")) {
            autopilot = true;
        } else if (!strcmp(arg, "--autopilot-left")) {
            autopilot = true;
            autopilot_left = true;
        } else if (!strcmp(arg, "--no-cops")) {
            no_cops = true;
        } else if (!strcmp(arg, "--autopilot-idle")) {
            autopilot = true;
            autopilot_idle = true;
        } else if (!strcmp(arg, "--log-dialogs")) {
            config.log_dialogs = true;
        } else if (!strcmp(arg, "--trace")) {
            config.trace = true;
        } else if (!strcmp(arg, "--twin-check")) {
            config.twin_check = true;
        } else if (!strcmp(arg, "--achievements-test")) {
            achievements_test = true;
        } else if (!strcmp(arg, "--achievements-file") && has_value) {
            achievements_file = argv[++i];
        } else if (!strcmp(arg, "--achievements-event") && has_value) {
            if (!rr95_achievements_add_event(argv[++i])) {
                usage();
                return 2;
            }
        } else if (!strcmp(arg, "--lan-loopback") && has_value) {
            const char *copy = argv[++i];
            if (strcmp(copy, "1") && strcmp(copy, "2")) {
                usage();
                return 2;
            }
            rr95_lan_set_loopback(copy[0] - '0');
        } else if (!strcmp(arg, "--help") || !strncmp(arg, "--", 2)) {
            usage();
            return !strcmp(arg, "--help") ? 0 : 2;
        } else {
            game_argv[game_argc++] = argv[i];
        }
    }

    if (show_monitors) {
        free(game_argv);
        return list_monitors();
    }
    static char log_storage[MAX_PATH], capture_storage[MAX_PATH], tap_storage[MAX_PATH], achievements_storage[MAX_PATH];
    bool default_settings = !config.settings_path;
    if (!resolve_option("--log", &log_path, log_storage, sizeof log_storage) ||
        !resolve_option("--capture-frames", &config.capture_directory, capture_storage, sizeof capture_storage) ||
        !resolve_option("--audio-tap", &config.audio_tap_path, tap_storage, sizeof tap_storage) ||
        !resolve_option("--achievements-file", &achievements_file, achievements_storage, sizeof achievements_storage) ||
        !resolve_option("--settings", &config.settings_path, settings_paths.primary, sizeof settings_paths.primary)) {
        return 2;
    }

    char exe_folder[MAX_PATH];
    DWORD length = GetModuleFileNameA(NULL, exe_folder, sizeof exe_folder);
    char *slash = length && length < sizeof exe_folder ? strrchr(exe_folder, '\\') : NULL;
    if (!slash) {
        fputs("rr95: cannot locate the executable folder\n", stderr);
        return 1;
    }
    *slash = 0;
    char documents[MAX_PATH] = "";
    char saved_folder[MAX_PATH];
    if (default_settings) {
        rr95_documents_folder(documents);
        rr95_read_remembered_game_folder(exe_folder, documents, saved_folder, sizeof saved_folder);
    } else {
        rr95_read_saved_game_folder(config.settings_path, saved_folder, sizeof saved_folder);
    }
    RRFolderSystem system;
    memset(&system, 0, sizeof system);
    rr95_folder_system_native(&system);
    system.log = remember_line;
    system.verbose = config.trace;
    rr95_folder_picker_attach(&system, config.log_dialogs);
    RRFolderRequest request = {config.data_directory, saved_folder, exe_folder};
    RRFolderResult found;
    bool have_folder = rr95_find_game_folder(&request, &system, &found);

    if (have_folder && default_settings) {
        if (!rr95_choose_settings_paths(exe_folder, found.folder, documents, &settings_paths)) {
            rr95_folder_picker_tell(config.log_dialogs, "Road Rash cannot choose a settings file outside the game folder.\n\n"
                                 "Use --settings <file> to choose a writable location.");
            flush_early_log();
            return 1;
        }
        config.settings_path = settings_paths.primary;
    }
    if (have_folder && (!outside_game_folder("--settings", config.settings_path, found.folder) ||
                        !outside_game_folder("--achievements-file", achievements_file, found.folder) ||
                        !outside_game_folder("--log", log_path, found.folder) ||
                        !outside_game_folder("--capture-frames", config.capture_directory, found.folder) ||
                        !outside_game_folder("--audio-tap", config.audio_tap_path, found.folder))) {
        return 2;
    }
    if (log_path && !freopen(log_path, "w", stderr)) {
        return 1;
    }
    if (!have_folder) {
        if (!config.data_directory && strcmp(found.problem, "no Road Rash folder was chosen")) {
            rr95_folder_picker_tell(config.log_dialogs, found.problem);
        }
        flush_early_log();
        shim_log("game folder: %s", found.problem);
        if (config.data_directory) {
            usage();
        }
        return 2;
    }
    flush_early_log();
    shim_log("game folder: %s, from %s (%s)", found.folder, rr95_folder_source_name(found.source), found.how);
    config.data_directory = found.folder;
    atexit(at_exit);
    if (!shim_startup(&config, default_settings, default_settings ? settings_paths.fallback : NULL)) {
        return 1;
    }
    config.settings_path = g_shim.config.settings_path;
    if (!rr95_ps1_engines_startup(g_shim.settings, exe_folder)) {
        shim_log("cannot load engine sound settings");
        return 1;
    }
    if (!rr95_siren_3do_startup(g_shim.settings, exe_folder)) {
        shim_log("cannot load siren settings");
        return 1;
    }
    if (!rr95_race_music_startup(g_shim.settings, exe_folder)) {
        shim_log("cannot load race music settings");
        return 1;
    }
    if (!rr95_hq_music_startup(g_shim.settings, exe_folder)) {
        shim_log("cannot load HQ music settings");
        return 1;
    }
    if (!rr95_hq_effects_startup(g_shim.settings, exe_folder)) {
        shim_log("cannot load HQ sound effects settings");
        return 1;
    }
    rr95_race_music_game_folder(g_shim.data_directory);
    g_shim.inject_key = rr_platform_sdl3_inject_key;
    g_shim.close_hook = rr95_race_close_hook;
    g_shim.pad_filter = rr95_cd_player_filter_pad;
    g_shim.pad_hook = rr95_pad_policy;
    g_shim.pad_pump_hook = controller_pump;
    g_shim.pad_read_hook = rr95_gamepad_glyphs_read;
    g_shim.focus_hook = controller_focus;
    g_shim.input_hook = rr95_race_pause_input;
    g_shim.presentation_hook = race_layers;
    g_shim.attach_virtual_pad = rr_platform_sdl3_attach_virtual_pad;
    g_shim.set_pad_button = rr_platform_sdl3_set_virtual_pad_button;
    g_shim.set_pad_axis = rr_platform_sdl3_set_virtual_pad_axis;
    rr95_pad_install_defaults();
    rr95_race_resolution_startup(g_shim.settings);
    rr95_widescreen_startup(g_shim.settings);
    rr95_full_color_pictures_startup(g_shim.settings);
    rr95_race_picture_startup(g_shim.settings);
    rr95_bike_shadows_startup(g_shim.settings);
    if (!rr95_twin_startup(g_shim.settings, config.twin_check)) shim_log("cannot load full-color twin settings");
    rr95_distance_haze_startup(g_shim.settings);
    rr95_distance_haze_race_startup();
#ifdef RR95_PORTABLE_GDI
    if (!rr95_menu_fonts_startup(g_shim.settings)) shim_log("cannot save the menu fonts setting");
#endif
    rr95_sharp_text_startup(g_shim.settings);
    rr95_save_screen_startup(config.settings_path);
    if (!rr95_grudge_sheet_startup(g_shim.settings)) shim_log("cannot load grudge sheet settings");
    rr95_lan_lobby_startup();
    rr95_rider_colors_screen_startup();
    if (!rr95_achievements_startup(g_shim.settings, config.settings_path, achievements_file))
        shim_log("achievements: no file beside the settings, nothing will be saved");
    rr95_achievements_screen_startup();
    rr95_window_memory_startup(g_shim.settings);
    if (autopilot || pad_autopilot) {
        rr95_autopilot_use_pad(pad_autopilot);
        rr95_autopilot_idle(autopilot_idle);
        rr95_autopilot_no_cops(no_cops);
        rr95_autopilot_left(autopilot_left);
        g_shim.pump_hook = rr95_autopilot_step;
    }
    if (config.race_speed > 1) {
        shim_log("--race-speed: the game's performance counter runs %u times faster", (unsigned)config.race_speed);
    }
    rr_ach_set_test(achievements_test, autopilot || pad_autopilot || no_cops || config.race_speed > 1);
    rr95_achievements_runtime_startup();
    if (config.capture_directory) {
        CreateDirectoryA(config.capture_directory, NULL);
        g_shim.renderer_ready = capture_ready;
    }
    __argc = game_argc;
    __argv = game_argv;
    shim_log("starting the original WinMain");
    return WinMain(GetModuleHandleA(NULL), NULL, GetCommandLineA(), SW_SHOWNORMAL);
}
