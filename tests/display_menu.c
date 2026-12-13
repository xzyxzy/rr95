#include "../src/shim/shim.h"
#include "../src/features/vsync.h"
#include "../src/features/achievements_runtime.h"
#include "../src/app/display_options.h"
#include "../src/app/display_strings.h"
#include "../src/compat/display_menu_bridge.h"
#include "MENUINPUT.H"
#include "INPUT.H"
#include "GRAPHICSUI.H"
#include "SCREENSTATE.H"
#include "../src/features/language.h"
#include "../src/features/siren_3do.h"
#include "../src/features/options_shadow.h"
#include "../src/features/options_categories.h"
#include "../src/features/bike_colors.h"
#include "../src/features/cop_frequency.h"
#include "../src/features/cop_aggression.h"
#include "../src/features/rider_aggression.h"
#include "../src/features/rev_at_start.h"
#include "../src/features/rider_colors.h"
#include "../src/settings/feature_flags.h"

#include <stdarg.h>
#include <stdlib.h>
#include "gamepad_glyphs_stubs.h"
#include "ps1_controls_stubs.h"
#include "frame_limit_menu_stubs.h"
#include "display_look_menu_stubs.h"
#include "../src/features/sharp_text.h"
#include <stdio.h>
#include <string.h>

ShimState g_shim;
MenuControl g_graphicsControls[8], g_restroomControls[13], g_inputControls[CONTROL_CONFIG_COUNT];
static bool skip_intro, background_game, fail_feature;
static bool hq_music, hq_available = true;
static int hq_scans;
static bool hq_effects, effects_available = true;
static int effects_scans;
bool rr95_hq_effects_enabled(void) { return hq_effects; }
bool rr95_hq_effects_available(void) { return effects_available; }
void rr95_hq_effects_scan(void) { ++effects_scans; }
bool rr95_hq_effects_select(bool value)
{
    if (value) ++effects_scans;
    if (fail_feature || (value && !effects_available)) { fail_feature = false; return false; }
    hq_effects = value;
    return true;
}
bool rr95_hq_music_enabled(void) { return hq_music; }
bool rr95_hq_music_available(void) { return hq_available; }
void rr95_hq_music_scan(void) { ++hq_scans; }
bool rr95_hq_music_select(bool value)
{
    if (value) ++hq_scans;
    if (fail_feature || (value && !hq_available)) { fail_feature = false; return false; }
    hq_music = value;
    return true;
}
bool rr95_skip_intro_enabled(void) { return skip_intro; }
static bool odometer_remaining;
bool rr95_odometer_remaining(void) { return odometer_remaining; }
bool rr95_odometer_select_remaining(bool value)
{
    if (fail_feature) { fail_feature = false; return false; }
    odometer_remaining = value;
    return true;
}
bool rr95_background_game_enabled(void) { return background_game; }
bool rr95_skip_intro_select(bool value)
{
    if (fail_feature) { fail_feature = false; return false; }
    skip_intro = value;
    return true;
}
bool rr95_background_game_select(bool value)
{
    if (fail_feature) { fail_feature = false; return false; }
    background_game = value;
    return true;
}
static bool klub_grudge = true;
bool rr95_klub_grudge_enabled(void) { return klub_grudge; }
static int opponents = 14, start_place, fail_opponents;
static bool opponents_on;
bool rr95_opponents_enabled(void) { return opponents_on; }
int rr95_opponents_choice(void) { return opponents; }
int rr95_opponents_start_choice(void) { return start_place; }
bool rr95_opponents_select(int count)
{
    if (fail_opponents) { fail_opponents = 0; return false; }
    opponents = count;
    if (start_place > count + 1) start_place = count + 1;
    return true;
}
bool rr95_opponents_select_start(int start)
{
    if (fail_opponents) { fail_opponents = 0; return false; }
    start_place = start;
    return true;
}
int g_dwDialogControlCount;
static MenuControl *controls;
MenuScreenState g_aMenuScreens[MENU_SCREEN_COUNT];
static bool fail_language;
static bool music_enabled, fail_music, music_available = true;
static bool engine_sound, engine_available = true, fail_engine;
bool rr95_ps1_engines_enabled(void) { return engine_sound; }
bool rr95_ps1_engines_available(void) { return engine_available; }
bool rr95_ps1_engines_select(bool value)
{
    if (fail_engine || (value && !engine_available)) { fail_engine = false; return false; }
    engine_sound = value;
    return true;
}
static int siren_choice;
static bool siren_available = true, fail_siren;
int rr95_siren_choice(void) { return siren_choice; }
bool rr95_siren_3do_available(void) { return siren_available; }
bool rr95_siren_select(int value)
{
    if (fail_siren || (value && !siren_available)) { fail_siren = false; return false; }
    siren_choice = value;
    return true;
}
static bool ps1_music_enabled, ps1_music_available = true;
bool rr95_ps1_music_enabled(void) { return ps1_music_enabled; }
bool rr95_ps1_music_available(void) { return ps1_music_available; }
static int music_choice;
bool rr95_race_music_enabled(void) { return music_enabled; }
bool rr95_race_music_available(void) { return music_available; }
int rr95_race_music_choice(void) { return music_choice; }
DWORD g_aMixerRows[7][6] = {{0, 0, 0, 0, 100, 0}, {0, 0, 0, 0, 80, 0}, {0, 0, 0, 0, 80, 0}, {0, 0, 0, 0, 80, 0},
                            {0, 0, 0, 0, 80, 0}, {0, 0, 0, 0, 80, 0}, {0, 0, 0, 0, 80, 0}};
DWORD g_dwMusicThreadId;
UINT g_auMusicMessageIds[10];
static int menu_music = 100, pedestrians = 80, video_level = 80, mix_saves, fail_mix;
static bool menu_muted, pedestrian_muted, video_muted;
static HWND mouse_capture;
HWND g_hMousePressedWindow;
HWND shim_window_captured(void) { return mouse_capture; }
HWND shim_window_capture(HWND window) { HWND old = mouse_capture; mouse_capture = window; return old; }
void rr95_sharp_text_glyph(void *dc, const RRRect *rect, uint32_t glyph, uint32_t color, RRMenuGlyphPainter painter)
{
    COLORREF old = SetTextColor(dc, color);
    painter(dc, rect, glyph);
    SetTextColor(dc, old);
}
bool rr95_menu_music_muted(void) { return menu_muted; }
bool rr95_pedestrian_muted(void) { return pedestrian_muted; }
bool rr95_video_muted(void) { return video_muted; }
void rr95_sound_mix_mute(bool menu, bool voices, bool clips)
{ menu_muted = menu; pedestrian_muted = voices; video_muted = clips; }
int rr95_menu_music_volume(void) { return menu_music; }
int rr95_pedestrian_volume(void) { return pedestrians; }
int rr95_video_volume(void) { return video_level; }
void rr95_sound_mix_set(int menu, int voices, int clips)
{ menu_music = menu; pedestrians = voices; video_level = clips; }
bool rr95_sound_mix_save(void)
{
    if (fail_mix) { fail_mix = 0; return false; }
    ++mix_saves;
    return true;
}
static bool band_available = true;
bool rr95_band_songs_available(void) { return band_available; }
bool rr95_race_music_select(int choice)
{
    if (fail_music) { fail_music = false; return false; }
    music_choice = choice;
    return true;
}
static int showroom_choice = 2;
static unsigned showroom_missing;
static bool fail_showroom;
void rr95_showroom_scan(void) {}
bool rr95_showroom_enabled(void) { return true; }
bool rr95_showroom_available(int choice) { return !(showroom_missing & 1u << choice); }
int rr95_showroom_choice(void)
{
    if (!(showroom_missing & 1u << showroom_choice)) return showroom_choice;
    for (int i = 2; i >= 0; --i) if (!(showroom_missing & 1u << i)) return i;
    return 0;
}
bool rr95_showroom_select(int choice)
{
    if (fail_showroom) { fail_showroom = false; return false; }
    showroom_choice = choice;
    return true;
}
static bool videos_enabled, fail_videos;
static int videos_choice;
static unsigned videos_missing;
void rr95_videos_scan(void) {}
bool rr95_videos_available(int choice) { return !choice || !(videos_missing & 1u << (choice - 1)); }
bool rr95_videos_enabled(void) { return videos_enabled; }
int rr95_videos_choice(void) { return videos_choice; }
bool rr95_videos_select(int choice)
{
    if (fail_videos) { fail_videos = false; return false; }
    videos_choice = choice;
    return true;
}
static RRLanguage language_choice;
static RRUnits units_choice;
static bool fail_units;
RRUnits rr95_units_choice(void) { return units_choice; }
bool rr95_units_select(RRUnits choice)
{
    if (fail_units) { fail_units = false; return false; }
    units_choice = choice;
    return true;
}
char *rr95_units_name(RRUnits choice)
{
    static const char *const names[6][3] = {
        {"Automatic", "Metric", "Imperial"}, {"Automatisch", "Metrisch", "Imperial"},
        {"Automatique", "Métrique", "Impérial"}, {"Automatico", "Metrico", "Imperiale"},
        {"Automático", "Métrico", "Imperial"}, {"Automaattinen", "Metrinen", "Imperiaalinen"}
    };
    static char converted[3][64];
    rr_display_ansi(names[rr_display_language()][choice], converted[choice], sizeof converted[choice]);
    return converted[choice];
}
char *rr95_units_text(RRUnitsText text)
{
    static const char *const captions[6][2] = {
        {"Language & Units", "Units"}, {"Sprache & Einheiten", "Einheiten"}, {"Langue & Unités", "Unités"},
        {"Lingua & Unità", "Unità"}, {"Idioma & Unidades", "Unidades"}, {"Kieli & Yksiköt", "Yksiköt"}
    };
    static char converted[2][96];
    if (text <= RR_UNITS_LABEL) {
        rr_display_ansi(captions[rr_display_language()][text], converted[text], sizeof converted[text]);
        return converted[text];
    }
    return text == RR_UNITS_HELP ? "Automatic follows system units" : "Could not save units";
}
static unsigned language_mask = (1u << RR_LANGUAGE_COUNT) - 1;
static int language_lookups;
static int language_redraws;
char g_szTextInputBuffer[82];
static char *locale[600] = {"Native label"};
char **g_pLocaleStrings = locale;
MenuControl *g_pFocusedDialogItem;
MenuControl *g_apDialogControls[DIALOG_WINDOW_COUNT];
int g_dwCurrentScreen;
BYTE g_bHudPanelRestoreDue, g_nDialogCursorDepth, g_bPopupBoxVisible;
HFONT g_pFontItemBold;
DRAWTEXTPARAMS g_DialogTextParams = {sizeof(DRAWTEXTPARAMS), 4, 0, 0, 0};
static RRWindowSettings actual;
static bool maximized;
static int help_draws, unfocused_size_draws, window_changes;
static uint32_t last_help_label, last_help_id;
static bool integer_scaling = true, fail_window, fail_scaling;
static MenuControl *shown, *editing_control;
static char *edit_destination;
static int shown_count, focus_index, failures, redraws;
static uint32_t monitors = 20;

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)

void shim_log(const char *format, ...) { (void)format; }
static bool widescreen_on = true, menu_art_on = true, menu_art_available;
bool rr95_widescreen_enabled(void) { return widescreen_on; }
bool rr95_widescreen_select(bool enabled) { widescreen_on = enabled; return true; }
BYTE g_bHiRes, g_bInset;
static bool inset_wide_on, fail_inset;
static int resolution_mode;
bool rr95_inset_wide(void) { return inset_wide_on; }
bool rr95_inset_wide_select(bool wide)
{
    if (fail_inset) { fail_inset = false; return false; }
    inset_wide_on = wide;
    return true;
}
void __fastcall SetResolutionMode(int mode)
{
    resolution_mode = mode;
    g_bInset = mode == 2;
    g_bHiRes = mode == 3;
}
bool rr95_menu_art_available(void) { return menu_art_available; }
bool rr95_menu_art_enabled(void) { return menu_art_on; }
static bool sharp_on = true, fail_sharp;
bool rr95_sharp_text_enabled(void) { return sharp_on; }
bool rr95_sharp_text_select(bool value)
{
    if (fail_sharp) { fail_sharp = false; return false; }
    sharp_on = value;
    return true;
}
bool rr95_menu_art_select(bool enabled) { menu_art_on = enabled; return true; }
static bool vsync_on = true, fail_vsync;
bool rr95_vsync_enabled(void) { return vsync_on; }
bool rr95_vsync_select(bool value)
{
    if (fail_vsync) { fail_vsync = false; return false; }
    vsync_on = value;
    return true;
}
char *rr95_vsync_text(RRVsyncText text) { static char label[] = "Vsync: %s", help[] = "Wait for the monitor before each frame."; return text ? help : label; }
static bool rider_available;
static int rider_runs;
bool rr95_rider_colors_available(void) { return rider_available; }
bool rr95_rider_colors_screen_run(void) { ++rider_runs; return true; }
const char *rr95_rider_colors_row_text(void) { return "Custom Rider: On"; }
static int achievement_runs;
bool rr95_achievements_screen_run(void) { ++achievement_runs; return true; }
const char *rr95_achievements_text(RRAchievementText text) { return text == RR_ACH_TEXT_ROW ? "Achievements" : "Your achievements, and whether they pop up."; }
const char *rr95_rider_colors_text(RRRiderColorsText text)
{
    return text == RR_RIDER_ROW ? "Custom Rider" : text == RR_RIDER_HELP ? "Paint your own rider" : "";
}
static bool bike_available, fail_bikes;
static RRBikeColors bike_choice;
bool rr95_bike_colors_available(void) { return bike_available; }
RRBikeColors rr95_bike_colors_choice(void) { return bike_choice; }
bool rr95_bike_colors_select(RRBikeColors choice)
{
    if (fail_bikes) { fail_bikes = false; return false; }
    bike_choice = choice;
    return true;
}
char *rr95_bike_colors_text(RRBikeColorsText text, RRBikeColors choice)
{
    static const char *const rows[] = {"Bike Colors", "Motorradfarben", "Couleurs des motos",
                                       "Colori delle moto", "Colores de moto", "Pyörien värit"};
    static const char *const names[] = {"Original", "Fixed (Like 3DO)", "Saturn"};
    static char row[64];
    if (text == RR_BIKE_COLORS_ROW) {
        rr_display_ansi(rows[rr_display_language() % 6], row, sizeof row);
        return row;
    }
    if (text == RR_BIKE_COLORS_HELP) return "Bike and rider paint.";
    if (text == RR_BIKE_COLORS_ERROR) return "Could not save this choice.";
    return (char *)names[choice];
}
static bool fail_cops;
static RRCopFrequency cop_choice;
RRCopFrequency rr95_cop_frequency_choice(void) { return cop_choice; }
bool rr95_cop_frequency_select(RRCopFrequency choice)
{
    if (fail_cops) { fail_cops = false; return false; }
    cop_choice = choice;
    return true;
}
char *rr95_cop_frequency_text(RRCopFrequencyText text, RRCopFrequency choice)
{
    static char *const names[] = {"Normal", "More", "Lots", "Off"};
    if (text == RR_COP_FREQUENCY_ROW) return "Cop Frequency";
    if (text == RR_COP_FREQUENCY_HELP) return "How often a cop comes after you.";
    if (text == RR_COP_FREQUENCY_ERROR) return "Could not save this choice.";
    return names[choice];
}
static bool fail_cop_aggression;
static RRCopAggression cop_aggression_choice = RR_COP_AGGRESSION_NORMAL;
RRCopAggression rr95_cop_aggression_choice(void) { return cop_aggression_choice; }
bool rr95_cop_aggression_select(RRCopAggression choice)
{
    if (fail_cop_aggression) { fail_cop_aggression = false; return false; }
    cop_aggression_choice = choice;
    return true;
}
char *rr95_cop_aggression_text(RRCopAggressionText text, RRCopAggression choice)
{
    static char *const names[] = {"Calm", "Normal", "Mean"};
    if (text == RR_COP_AGGRESSION_ROW) return "Cop Aggression";
    if (text == RR_COP_AGGRESSION_HELP) return "How hard cops chase and fight you.";
    if (text == RR_COP_AGGRESSION_ERROR) return "Could not save this choice.";
    return names[choice];
}
static bool fail_aggression;
static RRRiderAggression aggression_choice = RR_RIDER_AGGRESSION_NORMAL;
RRRiderAggression rr95_rider_aggression_choice(void) { return aggression_choice; }
bool rr95_rider_aggression_select(RRRiderAggression choice)
{
    if (fail_aggression) { fail_aggression = false; return false; }
    aggression_choice = choice;
    return true;
}
char *rr95_rider_aggression_text(RRRiderAggressionText text, RRRiderAggression choice)
{
    static char *const names[] = {"Calm", "Normal", "Mean", "None"};
    if (text == RR_RIDER_AGGRESSION_ROW) return "Rider Aggression";
    if (text == RR_RIDER_AGGRESSION_HELP) return "How readily computer riders pick fights.";
    if (text == RR_RIDER_AGGRESSION_ERROR) return "Could not save this choice.";
    return names[choice];
}
static bool fail_rev;
static RRRevAtStart rev_choice = RR_REV_AT_START_ALL;
RRRevAtStart rr95_rev_at_start_choice(void) { return rev_choice; }
bool rr95_rev_at_start_select(RRRevAtStart choice)
{
    if (fail_rev) { fail_rev = false; return false; }
    rev_choice = choice;
    return true;
}
char *rr95_rev_at_start_text(RRRevAtStartText text)
{
    static const char *const words[6][3] = {
        {"Rev at Start", "Hold the gas during the countdown to rev your engine. All: nearby riders rev too.", "All"},
        {"Gas am Start", "Gib im Countdown Gas, damit der Motor aufheult. Alle: auch Fahrer in der Nähe.", "Alle"},
        {"Gaz au départ", "Accélérez pendant le compte à rebours pour faire rugir le moteur. Tous : les pilotes proches aussi.", "Tous"},
        {"Gas alla partenza", "Accelera durante il conto alla rovescia per far ruggire il motore. Tutti: anche i piloti vicini.", "Tutti"},
        {"Gas en la salida", "Acelera durante la cuenta atrás para revolucionar el motor. Todos: también los pilotos cercanos.", "Todos"},
        {"Kaasu lähdössä", "Pidä kaasua lähtölaskennan aikana, niin moottori ulvoo. Kaikki: myös lähellä olevat kuljettajat.", "Kaikki"}
    };
    static char out[3][256];
    rr_display_ansi(words[rr_display_language() % 6][text], out[text], sizeof out[text]);
    return out[text];
}
RRLanguage rr95_language_choice(void) { return language_choice; }
bool rr95_language_available(RRLanguage choice)
{
    ++language_lookups;
    return choice != RR_LANGUAGE_FRENCH && (language_mask & (1u << choice)) != 0;
}
bool rr95_language_select(RRLanguage choice)
{
    if (fail_language) { fail_language = false; return false; }
    language_choice = choice;
    return true;
}
bool rr95_language_apply(RRLanguage choice, RRUnits units)
{
    if (fail_units) { fail_units = false; return false; }
    if (!rr95_language_select(choice)) return false;
    units_choice = units;
    return true;
}
char *rr95_language_name(RRLanguage choice)
{
    static const char *const names[] = {"", "English", "Deutsch", "Français", "Italiano", "Español", "Suomi"};
    static const char *const automatic[] = {"Automatic", "Automatisch", "Automatique", "Automatico", "Automático", "Automaattinen"};
    static char converted[RR_LANGUAGE_COUNT][64];
    rr_display_ansi(choice ? names[choice] : automatic[rr_display_language()], converted[choice], sizeof converted[choice]);
    return converted[choice];
}
char *rr95_language_text(RRLanguageText text)
{
    static const char *const captions[] = {"Language", "Sprache", "Langue", "Lingua", "Idioma", "Kieli"};
    static char caption[64];
    if (text == RR_LANGUAGE_ROW) {
        rr_display_ansi(captions[rr_display_language()], caption, sizeof caption);
        return caption;
    }
    return text == RR_LANGUAGE_HELP ? "Choose with left/right, then Apply." : "Could not load or save this language.";
}
void __fastcall SwitchScreen(int screen)
{
    CHECK(screen == 0 && !shown);
    ++language_redraws;
    rr95_display_menu_prepare(MENU_SCREEN_GRAPHICS);
}
void shim_mark_display_dirty(void) { ++redraws; }
static const char *last_error(const RRPlatform *platform) { (void)platform; return "test failure"; }
static RRStatus query(RRWindow *window, RRWindowSettings *out) { (void)window; *out = actual; return RR_OK; }
static RRStatus configure(RRWindow *window, const RRWindowSettings *settings)
{
    (void)window;
    ++window_changes;
    if (fail_window) { fail_window = false; return RR_ERROR_BACKEND; }
    bool monitor_only = !actual.fullscreen && !settings->fullscreen && actual.width == settings->width &&
                        actual.height == settings->height && actual.monitor != settings->monitor;
    if (!monitor_only) maximized = false;
    actual = *settings;
    if (actual.monitor > monitors) actual.monitor = 0;
    return RR_OK;
}
static RRStatus get_maximized(RRWindow *window, bool *out)
{ (void)window; *out = maximized; return RR_OK; }
static RRStatus set_maximized(RRWindow *window, bool enabled)
{ (void)window; maximized = enabled; return RR_OK; }
static RRStatus set_scaling(RRRenderer *renderer, bool enabled)
{
    (void)renderer;
    if (fail_scaling) { fail_scaling = false; return RR_ERROR_BACKEND; }
    integer_scaling = enabled;
    return RR_OK;
}
static RRStatus count_displays(RRPlatform *platform, uint32_t *out)
{ (void)platform; *out = monitors; return RR_OK; }
static RRStatus info(RRPlatform *platform, uint32_t monitor, RRDisplayInfo *out)
{
    (void)platform;
    if (monitor > monitors) return RR_ERROR_NOT_FOUND;
    snprintf(out->name, sizeof out->name, "Test display %u", (unsigned)monitor);
    out->width = 1920;
    out->height = 1080;
    out->primary = monitor <= 1;
    return RR_OK;
}
static const RRPlatformApi platform_api = {
    .last_error = last_error, .window_query = query, .window_configure = configure,
    .display_count = count_displays, .display_info = info,
    .window_is_maximized = get_maximized, .window_set_maximized = set_maximized
};
static const RRRendererApi renderer_api = {.set_integer_scaling = set_scaling};

void __fastcall ArrangeDialogControls(int count, MenuControl *controls, int focus)
{
    shown = controls;
    shown_count = count;
    focus_index = focus;
    CHECK(count + (g_dwDialogControlCount ? g_dwDialogControlCount : 8) <= DIALOG_WINDOW_COUNT);
    CHECK(focus > 0 && focus < count);
    g_pFocusedDialogItem = &controls[focus];
    CHECK(controls[0].dwFlags == 0x8030);
    if (count > 6) {
        bool mixer = controls[1].dwCtrlId == 0x77000000;
        bool resolution = controls[1].dwCtrlId == 88 && controls[4].dwCtrlId == 89;
        bool own_help = mixer || controls[1].dwCtrlId == RR95_CD_LABEL_MODE;
        bool chooser = controls[1].dwCtrlId == 0x71000003u || controls[1].dwCtrlId == 0x71000007u;
        int min_y = mixer ? 200 : resolution ? 270 : 300;
        for (int i = 1; i < count; ++i) {
            CHECK(controls[i].nX >= (mixer ? 230 : 316) && controls[i].nX + controls[i].nW <= 640);
            CHECK(controls[i].nY >= min_y && controls[i].nY + controls[i].nH <= 480);
            uint32_t id = controls[i].dwCtrlId;
            bool no_focus = chooser && (id == 0x71000003u || id == 0x71000004u || id == 0x71000007u ||
                id == 0x71000008u || id == 0x71000009u || id == 0x7100000au || !controls[i].nW);
            CHECK(controls[i].dwFlags == (own_help ? 0x1cu : no_focus ? 0x10u | CONTROL_NO_FOCUS : 0x10u) &&
                  controls[i].dwDrawFlags == 0x4850);
            for (int j = 1; j < i; ++j)
                CHECK(controls[i].nY != controls[j].nY || controls[i].nX >= controls[j].nX + controls[j].nW ||
                      controls[i].nX + controls[i].nW <= controls[j].nX);
            for (int n = 0; n < 6; ++n) CHECK(controls[i].abNav[n] > 0 && controls[i].abNav[n] < count);
            RenderDialogItem(&controls[i], g_pFocusedDialogItem);
        }
        return;
    }
    bool slider = count == 6 && !strcmp(rr95_display_menu_text(controls[1].dwCtrlId), "<");
    bool video = controls[1].dwCtrlId == 0x7200000au || controls[1].dwCtrlId == 0x7200000bu;
    bool video_choices = (controls[1].dwCtrlId >= 0x72000002u && controls[1].dwCtrlId <= 0x72000005u) ||
        (controls[1].dwCtrlId >= 0x7200000eu && controls[1].dwCtrlId <= 0x72000011u);
    bool scaling = count == 6 && controls[1].dwCtrlId == 0x7000000bu;
    bool look_choices = controls[1].dwCtrlId == 0x7e000002u || controls[1].dwCtrlId == 0x7e000016u ||
        controls[1].dwCtrlId == 0x6f000102u;
    bool own_help = controls[1].dwCtrlId == 0x6f000102u || controls[1].dwCtrlId == 0x79000002u;
    const int x[] = {316, 316, 366, 546, 316, 316};
    const int y[] = {264, 300, 300, 300, 336, 372};
    const int widths[] = {280, 50, 180, 50, 280, 280};
    for (int i = 0; i < count; ++i) {
        CHECK(controls[i].nX == (slider ? x[i] : 316));
        CHECK(video || controls[i].nY == (slider ? y[i] : (scaling ? 242 : 264) + i * 36));
        CHECK(video || (controls[i].nW == (slider ? widths[i] : scaling || video_choices || look_choices ? 318 : 260) && controls[i].nH == 30));
        if (video && i) {
            CHECK(controls[i].nW >= 260 && controls[i].nW <= 318 && controls[i].nH >= 30);
            if (i > 1) CHECK(controls[i].nY >= controls[i - 1].nY + controls[i - 1].nH + 6);
        }
        CHECK(controls[i].nX + controls[i].nW <= 640 && controls[i].nY + controls[i].nH <= 480);
        if (i) CHECK(controls[i].dwFlags == (own_help ? 0x1cu : slider && (i == 1 || i == 3) ? 0x10 | CONTROL_NO_FOCUS : 0x10) &&
                     controls[i].dwDrawFlags == 0x4850);
        RenderDialogItem(&controls[i], g_pFocusedDialogItem);
    }
    if (slider) {
        CHECK(focus == 2);
        CHECK(controls[1].nX + controls[1].nW == controls[2].nX);
        CHECK(controls[2].nX + controls[2].nW == controls[3].nX);
        CHECK(controls[2].abNav[4] == 4 && controls[4].abNav[4] == 5 && controls[5].abNav[4] == 2);
        CHECK(controls[2].abNav[2] == 5 && controls[4].abNav[2] == 2 && controls[5].abNav[2] == 4);
    }
    for (int i = 1; i < count; ++i) {
        CHECK(controls[i].abNav[2] > 0 && controls[i].abNav[2] < count);
        CHECK(controls[i].abNav[3] > 0 && controls[i].abNav[3] < count);
    }
}
static int font_heading_redraws;
void RefreshDialogMessage(void) { ++font_heading_redraws; }
void __fastcall RefreshDialogFocus(HWND window) { (void)window; }
void ResetDialogFocus(void) { shown = NULL; shown_count = 0; }
void __fastcall RenderDialogItem(MenuControl *control, MenuControl *focused)
{
    char *text = rr95_display_menu_text(control->dwCtrlId);
    CHECK(text != NULL);
    if (control != focused && (!strncmp(text, "Width:", 6) || !strncmp(text, "Height:", 7)))
        ++unfocused_size_draws;
}
void __fastcall DrawControlHelpText(MenuControl *control)
{
    ++help_draws;
    last_help_label = control->dwCtrlId;
    last_help_id = control->dwHelpId;
    if (control->dwCtrlId == 0x7200000cu) {
        CHECK(shown && control == &shown[shown_count - 1] && *rr95_display_menu_text(control->dwHelpId));
        return;
    }
    if ((control->dwCtrlId & 0xff000000u) == 0x77000000u) return;
    CHECK(control >= controls && control < controls + g_aMenuScreens[MENU_SCREEN_GRAPHICS].nCount - 1);
    CHECK(control->dwDrawFlags == 0x4852 && (control->dwFlags & 8));
}
void __fastcall InitializeTextInput(MenuControl *control, char *destination, int capacity)
{
    CHECK(capacity == 7 || capacity == 4);
    editing_control = control;
    edit_destination = destination;
    snprintf(g_szTextInputBuffer, sizeof g_szTextInputBuffer, "%s|", destination);
    CHECK(rr95_display_menu_text(control->dwCtrlId) == g_szTextInputBuffer);
}
static void click(MenuControl *control) { ((MenuCallback)control->pCallback)(control); }
static MenuControl *find_row(uint32_t id);
static void enter(const char *text, bool accept)
{
    if (accept) strcpy(edit_destination, text);
    editing_control->dwDrawFlags = accept ? VK_RETURN : VK_ESCAPE;
    click(editing_control);
    CHECK(rr95_display_menu_text(editing_control->dwCtrlId) != g_szTextInputBuffer);
}

static void test_fixed_help_text(const char *font_directory)
{
    if (!font_directory) return;
    char path[MAX_PATH];
    snprintf(path, sizeof path, "%s/FUTR.DLL", font_directory);
    CHECK(AddFontResourceExA(path, FR_PRIVATE, NULL) > 0);
    HFONT font = CreateFontA(32, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, ANSI_CHARSET,
                            OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY, DEFAULT_PITCH,
                            "Futura Condensed Regular");
    HDC dc = CreateCompatibleDC(NULL);
    CHECK(font && dc);
    if (!font || !dc) {
        if (font) DeleteObject(font);
        if (dc) DeleteDC(dc);
        RemoveFontResourceExA(path, FR_PRIVATE, NULL);
        return;
    }
    HGDIOBJ previous = SelectObject(dc, font);
    char face[64];
    CHECK(GetTextFaceA(dc, sizeof face, face) && !strcmp(face, "Futura Condensed Regular"));
    const uint32_t languages[] = {0x409, 0x407, 0x40c, 0x410, 0x40a, 0x40b};
    for (unsigned language = 0; language < 6; ++language) {
        rr95_display_locale_loaded(languages[language], (void *)(uintptr_t)1);
        for (int id = 0; id < RR_DISPLAY_TEXT_COUNT; ++id) {
            /* Foreground starts at y 130. Leave two pixels for shadow and a six-pixel gap. */
            int limit = 300 - 132 - 6;
            if (id >= RR_TEXT_MIX_HELP && id <= RR_TEXT_MIX_ERROR) limit = 222 - 132 - 6;
            if (id == RR_TEXT_SCALING_HELP || id == RR_TEXT_WIDESCREEN_HELP || id == RR_TEXT_MENU_ART_HELP ||
                id == RR_TEXT_HIGH_RES_FONT_HELP || id == RR_TEXT_APPLY_ERROR || id == RR_TEXT_FEATURE_ERROR)
                limit = 278 - 132 - 6;
            RECT rect = {0, 0, 300, 0};
            int height = DrawTextExA(dc, rr_display_text((RRDisplayText)id), -1, &rect,
                                    DT_WORDBREAK | DT_EXPANDTABS | DT_NOPREFIX | DT_CALCRECT, NULL);
            if (height > limit || rect.right > 300)
                fprintf(stderr, "language %u, text %d: %ldx%d exceeds 300x%d\n", language, id, (long)rect.right, height, limit);
            CHECK(height <= limit && rect.right <= 300);
        }
    }
    SelectObject(dc, previous);
    DeleteDC(dc);
    DeleteObject(font);
    RemoveFontResourceExA(path, FR_PRIVATE, NULL);
    rr95_display_locale_loaded(0x409, (void *)(uintptr_t)1);
    puts("Six-language help checked at the original 32-pixel Futura size.");
}

static void test_translated_layout(void)
{
    const uint32_t languages[] = {0x409, 0x407, 0x40c, 0x410, 0x40a, 0x40b};
    const char *const labels[][2] = {
        {"Race Resolution", "Biker Resolution"},
        {"Rennauflösung", "Fahrerauflösung"},
        {"Résolution de la course", "Résolution du motard"},
        {"Risoluzione di gara", "Risoluzione dei piloti"},
        {"Resolución de Carrera", "Resolución del motorista"},
        {"Kilpailun tarkkuus", "Kuljettajan tarkkuus"}
    };
    char race[256], biker[256];
    char *old_race = locale[72], *old_biker = locale[396];
    g_pFontItemBold = CreateFontA(24, 8, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, ANSI_CHARSET,
                                OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
                                DEFAULT_PITCH, "Arial Narrow");
    HDC dc = CreateCompatibleDC(NULL);
    CHECK(g_pFontItemBold && dc);
    HGDIOBJ previous = SelectObject(dc, g_pFontItemBold);
    for (unsigned language = 0; language < 6; ++language) {
        rr95_display_locale_loaded(languages[language], (void *)(uintptr_t)1);
        rr_display_ansi(labels[language][0], race, sizeof race);
        rr_display_ansi(labels[language][1], biker, sizeof biker);
        locale[72] = race;
        locale[396] = biker;
        rr95_display_menu_prepare(MENU_SCREEN_RESTROOM);
        rr95_display_menu_prepare(MENU_SCREEN_GRAPHICS);
        CHECK(find_row(72) != NULL);
        CHECK(!strcmp(rr95_display_menu_text(controls[0].dwCtrlId), race));
        CHECK(!strcmp(rr95_display_menu_text(controls[1].dwCtrlId), biker));
        for (int inset = RR_TEXT_INSET_CLASSIC; inset <= RR_TEXT_INSET_WIDE; ++inset) {
            RECT rect = {25, 0, 260, 0};
            DRAWTEXTPARAMS params = g_DialogTextParams;
            int height = DrawTextExA(dc, rr_display_text((RRDisplayText)inset), -1, &rect, 0xcd0, &params);
            if (height + 4 > 30 || rect.right > 260)
                fprintf(stderr, "language %u, inset label %d: %ldx%d exceeds 260x26\n", language, inset, (long)rect.right, height);
            CHECK(height + 4 <= 30 && rect.right <= 260);
        }
        bool saw_skip = false, saw_background = false, saw_bike = false, saw_frame = false, saw_effects = false;
        for (int page = 0; page < 4; ++page) {
            rr95_display_menu_prepare(MENU_SCREEN_RESTROOM);
            rr95_display_menu_prepare(MENU_SCREEN_GRAPHICS);
            int screen = ((MenuCallback)controls[page].pCallback)(&controls[page]);
            rr95_display_menu_prepare(screen);
            int count = g_aMenuScreens[MENU_SCREEN_GRAPHICS].nCount - 1;
            for (int i = 0; i < count; ++i) {
                CHECK(controls[i].nW >= 180 && controls[i].nW <= 280);
                CHECK(controls[i].nY + controls[i].nH <= 480);
                if (i) CHECK(controls[i].nY >= controls[i - 1].nY + controls[i - 1].nH);
                char *text = rr95_display_menu_text(controls[i].dwCtrlId);
                if (controls[i].dwCtrlId == 0x79000000) { saw_frame = true; CHECK(page == 0); }
                if (controls[i].dwCtrlId == 0x7c000000) {
                    saw_effects = true;
                    CHECK(page == 1 && i > 0 && controls[i - 1].dwCtrlId == 0x78000000);
                }
                if (controls[i].dwCtrlId == 0x75000002) saw_skip = true;
                if (controls[i].dwCtrlId == 0x75000004) saw_background = true;
                if (controls[i].dwCtrlId == 0x73000000) {
                    saw_bike = true;
                    CHECK(!strcmp(text, rr95_bike_colors_text(RR_BIKE_COLORS_ROW, 0)));
                }
                CHECK(controls[i].dwCtrlId != 0x75000009 && controls[i].dwCtrlId != 0x7500000a);
                if (!text || !*text) continue;
                RECT rect = {25, 0, controls[i].nW, 0};
                DRAWTEXTPARAMS params = g_DialogTextParams;
                int height = DrawTextExA(dc, text, -1, &rect, 0xcd0, &params);
                CHECK(height + 4 <= controls[i].nH && rect.right <= controls[i].nW);
                CHECK(controls[i].abNav[3] < count);
            }
        }
        CHECK(saw_skip && saw_background && (!bike_available || saw_bike) && saw_effects && saw_frame);
        CHECK(g_DialogTextParams.uiLengthDrawn == 0);
    }
    locale[72] = old_race;
    locale[396] = old_biker;
    SelectObject(dc, previous);
    DeleteDC(dc);
    DeleteObject(g_pFontItemBold);
    g_pFontItemBold = NULL;
    rr95_display_locale_loaded(0x409, (void *)(uintptr_t)1);
    rr95_display_menu_prepare(MENU_SCREEN_GRAPHICS);
}

static void test_bike_colors(void)
{
    bike_available = true;
    rr95_display_menu_prepare(MENU_SCREEN_GRAPHICS);
    MenuControl *bikes = find_row(0x73000000);
    CHECK(bikes != NULL);
    if (!bikes) return;
    CHECK(!strcmp(rr95_display_menu_text(bikes->dwCtrlId), "Bike Colors"));
    click(bikes);
    CHECK(shown_count == 4 && focus_index == 1);
    CHECK(!shown[0].bEnabled && shown[0].nNextScreen == 0);
    CHECK(!strcmp(rr95_display_menu_text(shown[1].dwCtrlId), "Original"));
    CHECK(!strcmp(rr95_display_menu_text(shown[2].dwCtrlId), "Fixed (Like 3DO)"));
    CHECK(!strcmp(rr95_display_menu_text(shown[3].dwCtrlId), "Saturn"));
    for (int i = 1; i < shown_count; ++i) CHECK(shown[i].dwCtrlId != 0x7000000au);
    CHECK(!strcmp(rr95_display_menu_text(bikes->dwHelpId), "Bike and rider paint."));
    click(&shown[3]);
    CHECK(!shown && bike_choice == RR_BIKE_COLORS_SATURN);
    click(bikes);
    CHECK(focus_index == 3);
    fail_bikes = true;
    click(&shown[2]);
    CHECK(shown && bike_choice == RR_BIKE_COLORS_SATURN);
    CHECK(!strcmp(rr95_display_menu_text(bikes->dwHelpId), "Could not save this choice."));
    click(&shown[0]);
    CHECK(!shown && bike_choice == RR_BIKE_COLORS_SATURN);
    CHECK(!strcmp(rr95_display_menu_text(bikes->dwHelpId), "Bike and rider paint."));
    click(bikes);
    click(&shown[2]);
    CHECK(!shown && bike_choice == RR_BIKE_COLORS_FIXED);
    click(bikes);
    click(&shown[1]);
    CHECK(!shown && bike_choice == RR_BIKE_COLORS_ORIGINAL);
    g_dwDialogControlCount = 0;
    rr95_display_menu_prepare(MENU_SCREEN_RESTROOM);
    rr95_display_menu_prepare(MENU_SCREEN_GRAPHICS);
    test_translated_layout();
    bike_available = false;
    rr95_display_menu_prepare(MENU_SCREEN_GRAPHICS);
}

static void check_hotkey_saved(const char *path, const RRDisplaySettings *before)
{
    RRSettings *settings = NULL;
    RRDisplaySettings loaded;
    CHECK(rr_settings_open(path, &settings) == RR_OK);
    if (!settings) return;
    CHECK(rr_display_load(settings, &loaded) == RR_OK);
    CHECK(loaded.window.fullscreen == actual.fullscreen);
    CHECK(loaded.window.width == before->window.width && loaded.window.height == before->window.height);
    CHECK(loaded.window.monitor == before->window.monitor);
    CHECK(loaded.integer_scaling == before->integer_scaling);
    rr_settings_discard(settings);
}

static void test_hotkey(const char *path)
{
    RRDisplaySettings saved_before, saved_after;
    CHECK(rr_display_load(g_shim.settings, &saved_before) == RR_OK);
    g_shim.display.window.width = actual.width = 1700; /* Unsaved launch override. */
    bool initial_fullscreen = actual.fullscreen;
    uint32_t monitor = actual.monitor;
    bool scaling = integer_scaling;
    RREvent event;
    memset(&event, 0, sizeof event);
    event.window = g_shim.window;
    event.type = RR_EVENT_KEY_DOWN;
    event.data.key.key = RR_KEY_RETURN;
    event.data.key.modifiers = RR_MOD_LEFT_ALT;
    CHECK(rr95_display_hotkey(&event, false));
    CHECK(actual.fullscreen != initial_fullscreen && actual.width == 1700 && actual.monitor == monitor);
    CHECK(integer_scaling == scaling);
    check_hotkey_saved(path, &saved_before);
    event.data.key.repeat = true;
    CHECK(rr95_display_hotkey(&event, true));
    CHECK(rr95_display_hotkey(&event, true));
    CHECK(actual.fullscreen != initial_fullscreen);
    check_hotkey_saved(path, &saved_before);
    event.type = RR_EVENT_KEY_UP;
    event.data.key.modifiers = 0; /* Alt was released before Enter. */
    CHECK(rr95_display_hotkey(&event, false));
    event.type = RR_EVENT_KEY_DOWN;
    event.data.key.repeat = false;
    CHECK(!rr95_display_hotkey(&event, false));
    event.type = RR_EVENT_KEY_UP;
    CHECK(!rr95_display_hotkey(&event, false));
    event.type = RR_EVENT_KEY_DOWN;
    event.data.key.key = RR_KEY_KP_ENTER;
    event.data.key.modifiers = RR_MOD_RIGHT_ALT;
    CHECK(rr95_display_hotkey(&event, false));
    CHECK(actual.fullscreen == initial_fullscreen);
    check_hotkey_saved(path, &saved_before);
    event.type = RR_EVENT_KEY_UP;
    event.data.key.modifiers = 0;
    CHECK(rr95_display_hotkey(&event, false));

    event.type = RR_EVENT_KEY_DOWN;
    event.data.key.key = RR_KEY_RETURN;
    CHECK(rr95_display_hotkey(&event, true)); /* Also supports shim-tracked Alt. */
    check_hotkey_saved(path, &saved_before);
    event.type = RR_EVENT_FOCUS_LOST;
    CHECK(!rr95_display_hotkey(&event, false));
    event.type = RR_EVENT_KEY_DOWN;
    CHECK(!rr95_display_hotkey(&event, false)); /* A fresh Enter cannot remain swallowed. */
    event.type = RR_EVENT_KEY_UP;
    CHECK(!rr95_display_hotkey(&event, false));
    if (actual.fullscreen) {
        event.type = RR_EVENT_KEY_DOWN;
        CHECK(rr95_display_hotkey(&event, true));
        event.type = RR_EVENT_KEY_UP;
        CHECK(rr95_display_hotkey(&event, false));
    }
    maximized = true;
    fail_window = true;
    event.type = RR_EVENT_KEY_DOWN;
    CHECK(rr95_display_hotkey(&event, true)); /* A failed toggle must not activate a game control. */
    CHECK(!actual.fullscreen && actual.width == 1700 && maximized);
    event.type = RR_EVENT_KEY_UP;
    CHECK(rr95_display_hotkey(&event, false));
    CHECK(rr_display_load(g_shim.settings, &saved_after) == RR_OK);
    CHECK(saved_after.window.width == saved_before.window.width);
    CHECK(saved_after.window.height == saved_before.window.height);
    CHECK(saved_after.window.fullscreen == actual.fullscreen);
    CHECK(saved_after.window.monitor == saved_before.window.monitor);
    CHECK(saved_after.integer_scaling == saved_before.integer_scaling);
    check_hotkey_saved(path, &saved_before);

    fail_scaling = true;
    event.type = RR_EVENT_KEY_DOWN;
    CHECK(rr95_display_hotkey(&event, true));
    CHECK(!actual.fullscreen && actual.width == 1700 && maximized && integer_scaling == scaling);
    event.type = RR_EVENT_KEY_UP;
    CHECK(rr95_display_hotkey(&event, false));
    check_hotkey_saved(path, &saved_before);

    HANDLE locked = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    CHECK(locked != INVALID_HANDLE_VALUE);
    if (locked != INVALID_HANDLE_VALUE) {
        event.type = RR_EVENT_KEY_DOWN;
        CHECK(rr95_display_hotkey(&event, true));
        CHECK(!actual.fullscreen && !g_shim.display.window.fullscreen && actual.width == 1700 && maximized);
        event.type = RR_EVENT_KEY_UP;
        CHECK(rr95_display_hotkey(&event, false));
        CHECK(rr_display_load(g_shim.settings, &saved_after) == RR_OK && !saved_after.window.fullscreen);
        CloseHandle(locked);
        CHECK(rr_settings_flush(g_shim.settings) == RR_OK);
        check_hotkey_saved(path, &saved_before);
    }
}

static void alt_enter(void)
{
    RREvent event;
    memset(&event, 0, sizeof event);
    event.window = g_shim.window;
    event.type = RR_EVENT_KEY_DOWN;
    event.data.key.key = RR_KEY_RETURN;
    event.data.key.modifiers = RR_MOD_LEFT_ALT;
    CHECK(rr95_display_hotkey(&event, false));
    event.type = RR_EVENT_KEY_UP;
    event.data.key.modifiers = 0;
    CHECK(rr95_display_hotkey(&event, false));
}

static void store(uint32_t monitor)
{
    RRDisplaySettings stored;
    rr_display_defaults(&stored);
    stored.window.fullscreen = false;
    stored.window.monitor = monitor;
    CHECK(rr_display_save(g_shim.settings, &stored) == RR_OK);
    g_shim.display = stored;
    actual = stored.window;
    maximized = false;
}

static void test_saved_choices_only(void)
{
    RRDisplaySettings loaded;
    monitors = 20;
    store(2);
    g_shim.display.window.width = actual.width = 900; /* --window-size 900x600 for this run only. */
    g_shim.display.window.height = actual.height = 600;
    CHECK(rr95_select_scaling(false));
    CHECK(rr_display_load(g_shim.settings, &loaded) == RR_OK);
    CHECK(loaded.window.width == 1280 && loaded.window.height == 960);
    CHECK(!loaded.integer_scaling && !loaded.window.fullscreen && loaded.window.monitor == 2);
    CHECK(rr95_select_monitor(3));
    CHECK(rr_display_load(g_shim.settings, &loaded) == RR_OK);
    CHECK(loaded.window.width == 1280 && loaded.window.height == 960 && loaded.window.monitor == 3);
    CHECK(actual.width == 900 && actual.height == 600);

    store(2);
    CHECK(rr95_select_scaling(true));
    g_shim.display.window.width = actual.width = 900;
    g_shim.display.window.height = actual.height = 600;
    g_shim.display.window.monitor = actual.monitor = 4;
    g_shim.display.integer_scaling = integer_scaling = false;
    alt_enter();
    CHECK(actual.fullscreen && g_shim.display.window.fullscreen);
    CHECK(rr_display_load(g_shim.settings, &loaded) == RR_OK);
    CHECK(loaded.window.fullscreen && loaded.window.width == 1280 && loaded.window.height == 960);
    CHECK(loaded.window.monitor == 2 && loaded.integer_scaling);
    CHECK(actual.width == 900 && actual.height == 600 && actual.monitor == 4 && !integer_scaling);
    CHECK(rr95_select_scaling(false));
    CHECK(rr95_select_monitor(3));
    CHECK(rr_display_load(g_shim.settings, &loaded) == RR_OK);
    CHECK(loaded.window.fullscreen && !loaded.integer_scaling && loaded.window.monitor == 3);
    alt_enter();
    CHECK(!actual.fullscreen);
    CHECK(rr_display_load(g_shim.settings, &loaded) == RR_OK && !loaded.window.fullscreen);

    store(2);
    CHECK(rr95_select_scaling(true)); /* Preserve an explicit saved Integer choice. */
    g_shim.display.integer_scaling = false; /* --no-integer-scaling --monitor 4 for this run only. */
    g_shim.display.window.monitor = actual.monitor = 4;
    RRDisplaySettings draft = g_shim.display;
    draft.window.width = 1000;
    draft.window.height = 700;
    CHECK(rr95_apply_display(&draft));
    CHECK(rr_display_load(g_shim.settings, &loaded) == RR_OK);
    CHECK(loaded.window.width == 1000 && loaded.window.height == 700 && !loaded.window.fullscreen);
    CHECK(loaded.integer_scaling && loaded.window.monitor == 2);
}

static void test_missing_monitor(void)
{
    RRDisplaySettings loaded;
    monitors = 2;
    store(9);
    CHECK(configure(g_shim.window, &g_shim.display.window) == RR_OK); /* Startup falls back to the primary. */
    CHECK(query(g_shim.window, &g_shim.display.window) == RR_OK);
    CHECK(rr95_select_scaling(false));
    CHECK(rr_display_load(g_shim.settings, &loaded) == RR_OK);
    CHECK(loaded.window.monitor == 9 && !loaded.integer_scaling);
    RRDisplaySettings draft = g_shim.display;
    draft.window.width = 1100;
    CHECK(rr95_apply_display(&draft));
    CHECK(rr_display_load(g_shim.settings, &loaded) == RR_OK);
    CHECK(loaded.window.monitor == 9 && loaded.window.width == 1100);
    monitors = 20;
}

static void test_videos(void)
{
    videos_enabled = true;
    videos_missing = showroom_missing = 0;
    rr95_display_menu_prepare(MENU_SCREEN_GRAPHICS);
    const uint32_t languages[] = {0x409, 0x407, 0x40c, 0x410, 0x40a, 0x40b};
    for (unsigned language = 0; language < 6; ++language) {
        rr95_display_locale_loaded(languages[language], (void *)(uintptr_t)1);
        for (int showroom = 0; showroom < 2; ++showroom) {
            for (int choice = 0; choice < (showroom ? 3 : 4); ++choice) {
                videos_choice = showroom ? 1 : choice;
                showroom_choice = showroom ? choice : 2;
                MenuControl *parent = find_row(showroom ? 0x7200000bu : 0x7200000au);
                click(parent);
                CHECK(shown_count == (showroom ? 4 : 5) && focus_index == choice + 1);
                for (int i = 1; i < shown_count; ++i) {
                    CHECK(shown[i].bEnabled && shown[i].nY + shown[i].nH <= 480);
                    CHECK(*rr95_display_menu_text(shown[i].dwCtrlId));
                    CHECK(*rr95_display_menu_text(shown[i].dwHelpId));
                }
                CHECK(!rr95_display_menu_key(&shown[choice + 1], WM_KEYDOWN, VK_LEFT));
                click(&shown[(choice + 1) % (showroom ? 3 : 4) + 1]);
                CHECK(!shown);
                CHECK(videos_choice == (showroom ? 1 : (choice + 1) % 4));
                CHECK(showroom_choice == (showroom ? (choice + 1) % 3 : 2));
                click(parent); click(&shown[0]); CHECK(!shown);
            }
        }
    }
    rr95_display_locale_loaded(0x409, (void *)(uintptr_t)1);
    for (int showroom = 0; showroom < 2; ++showroom) {
        for (int missing = 0; missing < 8; ++missing) {
            videos_missing = showroom ? 0 : missing;
            showroom_missing = showroom ? missing : 0;
            click(find_row(showroom ? 0x7200000bu : 0x7200000au));
            for (int choice = 0; choice < 3; ++choice)
                CHECK(shown[choice + (showroom ? 1 : 2)].bEnabled == !(missing & (1 << choice)));
            click(&shown[0]); CHECK(!shown);
        }
    }
    videos_missing = showroom_missing = 0;
    videos_enabled = false;
    rr95_display_menu_prepare(MENU_SCREEN_GRAPHICS);
    MenuControl *original = find_row(0x7200000au);
    CHECK(original && original->dwHelpId == 432 && !original->pCallback);
}

static void test_music_popup(void)
{
    for (int language = 0; language < 2; ++language) {
        music_enabled = true;
        rr95_display_menu_prepare(MENU_SCREEN_GRAPHICS);
        controls = g_aMenuScreens[MENU_SCREEN_GRAPHICS].pControls;
        CHECK(g_aMenuScreens[MENU_SCREEN_GRAPHICS].nCount <= 15);
        MenuControl *music = find_row(0x74000000);
        CHECK(music != NULL);
        if (!music) continue;
        int parent = (int)(music - controls);
        CHECK(controls[parent + 1].dwCtrlId == RR95_CD_LABEL_PLAYER && controls[parent + 2].dwCtrlId == 0x78000000u);
        CHECK(!strcmp(rr95_display_menu_text(controls[parent].dwCtrlId), "Race Music"));
        music_choice = 0;
        click(&controls[parent]);
        CHECK(shown_count == 4 && focus_index == 1);
        CHECK(!strcmp(rr95_display_menu_text(shown[1].dwCtrlId), "PC MIDI"));
        CHECK(!strcmp(rr95_display_menu_text(shown[2].dwCtrlId), "3DO Music"));
        CHECK(!strcmp(rr95_display_menu_text(shown[3].dwCtrlId), "Band Songs"));
        CHECK(!strcmp(rr95_display_menu_text(shown[3].dwHelpId), "Play a random licensed band song each race, like the menus."));
        for (int i = 1; i < shown_count; ++i) CHECK(shown[i].dwCtrlId != 0x7000000au);
        click(&shown[0]); CHECK(!shown && music_choice == 0);
        click(&controls[parent]); click(&shown[3]); CHECK(!shown && music_choice == 2);
        click(&controls[parent]); CHECK(focus_index == 3);
        band_available = false;
        click(&shown[3]); CHECK(shown && !shown[3].bEnabled && music_choice == 2);
        click(&shown[0]);
        click(&controls[parent]); CHECK(!shown[3].bEnabled && focus_index == 1);
        click(&shown[0]); CHECK(!shown && music_choice == 2);
        band_available = true;
        music_choice = 0;
        click(&controls[parent]); click(&shown[2]); CHECK(!shown && music_choice == 1);
        click(&controls[parent]); CHECK(focus_index == 2);
        fail_music = true; click(&shown[1]);
        CHECK(shown && music_choice == 1);
        CHECK(strstr(rr95_display_menu_text(controls[parent].dwHelpId), "Could not save"));
        click(&shown[1]); CHECK(!shown && music_choice == 0);
        music_choice = 1;
        music_available = false;
        click(&controls[parent]);
        CHECK(!shown[2].bEnabled && focus_index == 1);
        click(&shown[2]); CHECK(shown && music_choice == 1);
        click(&shown[0]); CHECK(!shown && music_choice == 1);
        music_available = true;
        click(&controls[parent]);
        CHECK(shown[2].bEnabled && focus_index == 2);
        music_available = false;
        click(&shown[2]); CHECK(shown && !shown[2].bEnabled && music_choice == 1);
        click(&shown[0]);
        music_available = true;
        for (int i = 0; i < g_aMenuScreens[MENU_SCREEN_GRAPHICS].nCount - 1; ++i)
            CHECK(controls[i].abNav[3] < g_aMenuScreens[MENU_SCREEN_GRAPHICS].nCount - 1);
        ps1_music_enabled = true;
        click(&controls[parent]);
        CHECK(shown_count == 5);
        const char *order[] = {"PC MIDI", "3DO Music", "PS1 Music", "Band Songs"};
        for (int i = 0; i < 4; ++i) CHECK(!strcmp(rr95_display_menu_text(shown[i + 1].dwCtrlId), order[i]));
        CHECK(strstr(rr95_display_menu_text(shown[3].dwHelpId), "rr95data/PS1/MUSIC"));
        click(&shown[3]); CHECK(!shown && music_choice == 3);
        click(&controls[parent]); CHECK(focus_index == 3);
        fail_music = true; click(&shown[1]); CHECK(shown && music_choice == 3);
        click(&shown[0]);
        ps1_music_available = false;
        click(&controls[parent]); CHECK(!shown[3].bEnabled && focus_index == 1);
        click(&shown[3]); CHECK(shown && music_choice == 3);
        click(&shown[0]);
        ps1_music_available = true;
        click(&controls[parent]); click(&shown[4]); CHECK(!shown && music_choice == 2);
        click(&controls[parent]); CHECK(focus_index == 4);
        click(&shown[0]);
        ps1_music_enabled = false;
        click(&controls[parent]); CHECK(shown_count == 4 && focus_index == 3);
        click(&shown[0]);
        g_dwDialogControlCount = 0;
        rr95_display_menu_prepare(MENU_SCREEN_RESTROOM);
        rr95_display_menu_prepare(MENU_SCREEN_GRAPHICS);
        if (language) test_translated_layout();
    }
    music_enabled = false;
    rr95_display_menu_prepare(MENU_SCREEN_GRAPHICS);
    CHECK(g_aMenuScreens[MENU_SCREEN_GRAPHICS].pControls != g_graphicsControls);
}

static void test_feature_popups(void)
{
    const uint32_t languages[] = {0x409, 0x407, 0x40c, 0x410, 0x40a, 0x40b};
    const char *names[] = {"Options", "Optionen", "Options", "Opzioni", "Opciones", "Asetukset"};
    locale[394] = "Original graphics heading";
    for (unsigned language = 0; language < 6; ++language) {
        rr95_display_locale_loaded(languages[language], (void *)(uintptr_t)1);
        rr95_display_menu_prepare(MENU_SCREEN_RESTROOM);
        rr95_display_menu_prepare(MENU_SCREEN_GRAPHICS);
        CHECK(!strcmp(rr95_display_menu_heading(394), names[language]));
        CHECK(!strcmp(rr95_display_menu_text(g_restroomControls[4].dwCtrlId), names[language]));
        CHECK(!strcmp(locale[394], "Original graphics heading"));
        CHECK(rr95_display_menu_heading(0) == locale[0]);
        bool *values[] = {&skip_intro, &background_game, &hq_music};
        const uint32_t rows[] = {0x75000002u, 0x75000004u, 0x78000000u};
        for (int kind = 0; kind < 3; ++kind) {
            bool before[4] = {skip_intro, background_game, klub_grudge, hq_music}, initial = *values[kind];
            MenuControl *option = find_row(rows[kind]);
            CHECK(option != NULL);
            if (!option) continue;
            int parent = (int)(option - controls);
            CHECK(*rr95_display_menu_text(controls[parent].dwHelpId));
            click(&controls[parent]);
            CHECK(shown_count == 3 && focus_index == (initial ? 2 : 1));
            for (int i = 1; i < shown_count; ++i) CHECK(shown[i].dwCtrlId != 0x7000000au);
            CHECK(!strcmp(rr95_display_menu_text(shown[1].dwCtrlId), rr_display_text(kind == 2 ? RR_TEXT_HQ_ORIGINAL : RR_TEXT_OFF)));
            CHECK(!strcmp(rr95_display_menu_text(shown[2].dwCtrlId), rr_display_text(kind == 2 ? RR_TEXT_HQ_HIGH : RR_TEXT_ON)));
            click(&shown[0]);
            CHECK(!shown && *values[kind] == initial);
            click(&controls[parent]);
            fail_feature = true;
            click(&shown[initial ? 1 : 2]);
            CHECK(shown && *values[kind] == initial);
            CHECK(!strcmp(rr95_display_menu_text(controls[parent].dwHelpId), rr_display_text(RR_TEXT_FEATURE_ERROR)));
            click(&shown[initial ? 1 : 2]);
            CHECK(!shown && *values[kind] == !initial);
            click(&controls[parent]); CHECK(focus_index == (initial ? 1 : 2));
            click(&shown[initial ? 2 : 1]);
            CHECK(!shown && skip_intro == before[0] && background_game == before[1] &&
                  klub_grudge == before[2] && hq_music == before[3]);
        }
    }
    rr95_display_locale_loaded(0x409, (void *)(uintptr_t)1);
}

static MenuControl *find_row(uint32_t id)
{
    for (int page = -1; page <= 4; ++page) {
        if (page >= 0) {
            rr95_display_menu_prepare(MENU_SCREEN_RESTROOM);
            rr95_display_menu_prepare(MENU_SCREEN_GRAPHICS);
            if (page) {
                int screen = ((MenuCallback)controls[page - 1].pCallback)(&controls[page - 1]);
                rr95_display_menu_prepare(screen);
            }
        }
        controls = g_aMenuScreens[MENU_SCREEN_GRAPHICS].pControls;
        int count = g_aMenuScreens[MENU_SCREEN_GRAPHICS].nCount - 1;
        for (int i = 0; i < count; ++i) {
            if (controls[i].dwCtrlId == id) {
                g_dwDialogControlCount = count + 1;
                return &controls[i];
            }
        }
    }
    return NULL;
}

static void test_engine_popup(void)
{
    rr95_display_locale_loaded(0x409, (void *)(uintptr_t)1);
    music_enabled = true;
    rr95_display_menu_prepare(MENU_SCREEN_GRAPHICS);
    MenuControl *engine = find_row(0x7b000000u);
    CHECK(engine != NULL);
    if (!engine) return;
    CHECK(engine > controls && (engine - 1)->dwCtrlId == 0x7c000000u);
    CHECK(!strcmp(rr95_display_menu_text(engine->dwCtrlId), "Engine Sound"));
    click(engine);
    CHECK(shown_count == 3 && focus_index == 1);
    CHECK(!strcmp(rr95_display_menu_text(shown[1].dwCtrlId), "PC Sound"));
    CHECK(!strcmp(rr95_display_menu_text(shown[2].dwCtrlId), "PS1 Sound"));
    click(&shown[2]); CHECK(engine_sound && !shown);
    click(engine); CHECK(focus_index == 2);
    click(&shown[0]); CHECK(engine_sound && !shown);
    engine_available = false;
    click(engine); CHECK(focus_index == 1 && !shown[2].bEnabled);
    click(&shown[2]); CHECK(engine_sound && shown);
    click(&shown[1]); CHECK(!engine_sound && !shown);
    engine_available = true;
    click(engine); fail_engine = true;
    click(&shown[2]); CHECK(!engine_sound && shown);
    CHECK(!strcmp(rr95_display_menu_text(engine->dwHelpId), rr_display_text(RR_TEXT_FEATURE_ERROR)));
    click(&shown[0]); CHECK(!engine_sound && !shown);
    click(engine); engine_available = false;
    click(&shown[2]); CHECK(!engine_sound && shown && !shown[2].bEnabled);
    click(&shown[0]); engine_available = true;
    music_enabled = false;
    rr95_display_menu_prepare(MENU_SCREEN_GRAPHICS);
    CHECK(find_row(0x7b000000u) != NULL);
}

static void test_hq_popup(void)
{
    rr95_display_locale_loaded(0x409, (void *)(uintptr_t)1);
    MenuControl *hq = find_row(0x78000000u);
    CHECK(hq != NULL);
    if (!hq) return;
    CHECK(hq == &controls[music_enabled ? 1 : 0]);
    CHECK(!strcmp(rr95_display_menu_text(hq->dwCtrlId), "HQ Music"));
    int previous_source = music_choice;
    hq_available = false;
    hq_music = true;
    int scans = hq_scans;
    click(hq);
    CHECK(hq_scans == scans + 1 && shown_count == 3 && focus_index == 1 && !shown[2].bEnabled);
    CHECK(!strcmp(rr95_display_menu_text(shown[1].dwCtrlId), "Original PC Quality"));
    CHECK(!strcmp(rr95_display_menu_text(shown[2].dwCtrlId), "High Quality"));
    CHECK(!strcmp(rr95_display_menu_text(hq->dwHelpId), rr_display_text(RR_TEXT_HQ_MUSIC_MISSING)));
    for (int i = 1; i < shown_count; ++i) CHECK(shown[i].nNextScreen != 0);
    click(&shown[2]); CHECK(shown && hq_music);
    click(&shown[0]); CHECK(!shown && hq_music && music_choice == previous_source);
    hq_available = true;
    click(hq); click(&shown[1]); CHECK(!shown && !hq_music);
    click(hq);
    fail_feature = true;
    click(&shown[2]); CHECK(shown && !hq_music);
    CHECK(!strcmp(rr95_display_menu_text(hq->dwHelpId), rr_display_text(RR_TEXT_FEATURE_ERROR)));
    click(&shown[0]); CHECK(!shown && !hq_music);
    click(hq);
    hq_available = false;
    click(&shown[2]); CHECK(shown && !shown[2].bEnabled && !hq_music);
    click(&shown[0]);
    hq_available = true;
    scans = hq_scans;
    click(hq); click(&shown[2]); CHECK(!shown && hq_music && music_choice == previous_source);
    CHECK(hq_scans == scans + 2);
    click(hq); click(&shown[1]); CHECK(!shown && !hq_music && music_choice == previous_source);
}

static void test_effects_popup(void)
{
    rr95_display_locale_loaded(0x409, (void *)(uintptr_t)1);
    MenuControl *effects = find_row(0x7c000000u);
    CHECK(effects != NULL);
    if (!effects) return;
    CHECK(effects > controls && effects[-1].dwCtrlId == 0x78000000u);
    CHECK(!strcmp(rr95_display_menu_text(effects->dwCtrlId), "HQ Effects"));
    bool saved_music = hq_music, saved_engine = engine_sound;
    effects_available = false; hq_effects = true;
    int scans = effects_scans;
    click(effects);
    CHECK(effects_scans == scans + 1 && shown_count == 3 && focus_index == 1 && !shown[2].bEnabled);
    CHECK(!strcmp(rr95_display_menu_text(shown[1].dwCtrlId), "Original"));
    CHECK(!strcmp(rr95_display_menu_text(shown[2].dwCtrlId), "High Quality"));
    CHECK(!strcmp(rr95_display_menu_text(effects->dwHelpId), rr_display_text(RR_TEXT_HQ_EFFECTS_MISSING)));
    click(&shown[0]); CHECK(!shown && hq_effects);
    effects_available = true;
    click(effects); click(&shown[1]); CHECK(!shown && !hq_effects);
    click(effects); fail_feature = true; click(&shown[2]);
    CHECK(shown && !hq_effects);
    CHECK(!strcmp(rr95_display_menu_text(effects->dwHelpId), rr_display_text(RR_TEXT_FEATURE_ERROR)));
    click(&shown[0]);
    click(effects); effects_available = false; click(&shown[2]);
    CHECK(shown && !shown[2].bEnabled && !hq_effects); click(&shown[0]);
    effects_available = true;
    click(effects); click(&shown[2]); CHECK(!shown && hq_effects);
    click(effects); click(&shown[1]); CHECK(!shown && !hq_effects);
    CHECK(hq_music == saved_music && engine_sound == saved_engine);
}

static void test_ini_only_grudge(void)
{
    bool stored = true;
    CHECK(rr_feature_flag_load_default(g_shim.settings, "RR95KlubGrudgeFix", true, &stored));
    for (int value = 0; value <= 1; ++value) {
        CHECK(rr_feature_flag_save(g_shim.settings, "RR95KlubGrudgeFix", value != 0));
        rr95_display_menu_prepare(MENU_SCREEN_GRAPHICS);
        CHECK(find_row(0x7500000cu) == NULL);
        bool enabled = value == 0;
        CHECK(rr_feature_flag_load_default(g_shim.settings, "RR95KlubGrudgeFix", true, &enabled));
        CHECK(enabled == (value != 0));
    }
}

static int stop_cell(int value)
{
    char text[8];
    snprintf(text, sizeof text, "%d", value);
    for (int i = 1; i < shown_count; ++i)
        if (!strcmp(rr95_display_menu_text(shown[i].dwCtrlId), text)) return i;
    return -1;
}

static void test_opponents(void)
{
    opponents_on = true;
    music_enabled = true;
    bike_available = true;
    rr95_display_menu_prepare(MENU_SCREEN_GRAPHICS);
    controls = g_aMenuScreens[MENU_SCREEN_GRAPHICS].pControls;
    MenuControl *row = find_row(0x76000000);
    CHECK(row != NULL);
    if (!row) return;
    CHECK(g_aMenuScreens[MENU_SCREEN_GRAPHICS].nCount == 11);
    CHECK(!strcmp(rr95_display_menu_text(row->dwCtrlId), "Opponents"));
    CHECK(!strcmp(rr95_display_menu_text(row[1].dwCtrlId), "Grid Position"));
    CHECK(row[2].dwCtrlId == 0x73000000);
    CHECK(!strcmp(rr95_display_menu_text(row->dwHelpId), "Computer riders in single-player races. 14 is the original."));

    click(row);
    CHECK(shown_count == 15);
    CHECK(!strcmp(rr95_display_menu_text(shown[focus_index].dwCtrlId), "14"));
    const int stops[] = {0, 1, 3, 5, 10, 14, 20, 30, 50, 100, 150, 200, 250};
    for (int i = 0; i < 13; ++i) CHECK(atoi(rr95_display_menu_text(shown[i + 1].dwCtrlId)) == stops[i]);
    int exact = shown_count - 1;
    CHECK(!strcmp(rr95_display_menu_text(shown[exact].dwCtrlId), "Exact: 14"));
    CHECK(shown[exact].nX == 316 && shown[exact].nW == 260);
    for (int i = 1; i < shown_count; ++i) CHECK(shown[i].dwCtrlId != 0x7000000au);
    CHECK(shown[6].abNav[1] == 7 && shown[6].abNav[0] == 5 && shown[5].abNav[0] == 8);
    CHECK(shown[6].abNav[3] == 10 && shown[6].abNav[2] == 2 && shown[12].abNav[3] == 13);
    CHECK(shown[13].abNav[2] == 9 && shown[exact].abNav[3] == 2);
    click(&shown[stop_cell(250)]);
    CHECK(!shown && opponents == 250 && !strcmp(rr95_display_menu_text(row->dwCtrlId), "Opponents"));
    click(row);
    CHECK(!strcmp(rr95_display_menu_text(shown[focus_index].dwCtrlId), "250"));
    click(&shown[0]);
    CHECK(!shown && opponents == 250);

    click(row);
    click(&shown[exact]);
    CHECK(editing_control == &shown[exact] && !strcmp(edit_destination, "250"));
    enter("37", true);
    CHECK(!shown && opponents == 37);
    click(row);
    CHECK(!strcmp(rr95_display_menu_text(shown[focus_index].dwCtrlId), "Exact: 37"));
    click(&shown[exact]);
    enter("251", true);
    CHECK(shown && opponents == 37);
    CHECK(!strcmp(rr95_display_menu_text(row->dwHelpId), "The number must be from 0 to 250."));
    click(&shown[exact]);
    enter("1x", true);
    CHECK(shown && opponents == 37);
    click(&shown[exact]);
    enter("", true);
    CHECK(shown && opponents == 37);
    click(&shown[exact]);
    enter("0", false);
    CHECK(shown && opponents == 37);
    CHECK(!strcmp(rr95_display_menu_text(row->dwHelpId), "Computer riders in single-player races. 14 is the original."));
    fail_opponents = 1;
    click(&shown[stop_cell(0)]);
    CHECK(shown && opponents == 37);
    CHECK(!strcmp(rr95_display_menu_text(row->dwHelpId), rr_display_text(RR_TEXT_FEATURE_ERROR)));
    click(&shown[stop_cell(0)]);
    CHECK(!shown && opponents == 0);

    MenuControl *start = row + 1;
    opponents = 37;
    click(start);
    CHECK(shown_count == 5 && focus_index == 1);
    for (int i = 1; i < shown_count; ++i) CHECK(shown[i].dwCtrlId != 0x7000000au);
    CHECK(!strcmp(rr95_display_menu_text(shown[1].dwCtrlId), "Original"));
    CHECK(!strcmp(rr95_display_menu_text(shown[2].dwCtrlId), "First"));
    CHECK(!strcmp(rr95_display_menu_text(shown[3].dwCtrlId), "Last (38)"));
    CHECK(!strcmp(rr95_display_menu_text(shown[4].dwCtrlId), "Place: 38"));
    click(&shown[2]);
    CHECK(!shown && start_place == 1 && !strcmp(rr95_display_menu_text(start->dwCtrlId), "Grid Position"));
    click(start);
    CHECK(focus_index == 2);
    click(&shown[3]);
    CHECK(!shown && start_place == 38);
    click(start);
    CHECK(focus_index == 3);
    click(&shown[4]);
    CHECK(!strcmp(edit_destination, "38"));
    enter("12", true);
    CHECK(!shown && start_place == 12 && !strcmp(rr95_display_menu_text(start->dwCtrlId), "Grid Position"));
    click(start);
    CHECK(focus_index == 4 && !strcmp(rr95_display_menu_text(shown[4].dwCtrlId), "Place: 12"));
    CHECK(rr95_display_menu_pad_blocked(&shown[4]));
    CHECK(!rr95_display_menu_pad_blocked(&shown[1]) && !rr95_display_menu_pad_blocked(NULL));
    CHECK(rr95_display_menu_key(&shown[4], WM_KEYDOWN, VK_LEFT) && shown && start_place == 11);
    CHECK(rr95_display_menu_key(&shown[4], WM_KEYDOWN, VK_NUMPAD6) && shown && start_place == 12);
    fail_opponents = 1;
    CHECK(rr95_display_menu_key(&shown[4], WM_KEYDOWN, VK_RIGHT) && start_place == 12);
    CHECK(!strcmp(rr95_display_menu_text(start->dwHelpId), rr_display_text(RR_TEXT_FEATURE_ERROR)));
    CHECK(rr95_display_menu_key(&shown[4], WM_KEYDOWN, VK_RIGHT) && start_place == 13);
    for (int i = 0; i < 50; ++i) CHECK(rr95_display_menu_key(&shown[4], WM_KEYDOWN, VK_LEFT));
    CHECK(shown && start_place == 1 && !strcmp(rr95_display_menu_text(shown[4].dwCtrlId), "Place: 1"));
    for (int i = 0; i < 50; ++i) CHECK(rr95_display_menu_key(&shown[4], WM_KEYDOWN, VK_RIGHT));
    CHECK(shown && start_place == 38);
    click(&shown[4]);
    CHECK(!rr95_display_menu_key(&shown[4], WM_KEYDOWN, VK_LEFT));
    enter("12", true);
    click(start);
    click(&shown[4]);
    enter("39", true);
    CHECK(shown && start_place == 12);
    CHECK(!strcmp(rr95_display_menu_text(start->dwHelpId), "The place must be from 1 to 38."));
    click(&shown[4]);
    enter("0", true);
    CHECK(shown && start_place == 12);
    click(&shown[1]);
    CHECK(!shown && start_place == 0 && !strcmp(rr95_display_menu_text(start->dwCtrlId), "Grid Position"));
    click(start);
    click(&shown[0]);
    CHECK(!shown && start_place == 0);
    click(start);
    CHECK(rr95_display_menu_key(&shown[4], WM_KEYDOWN, VK_LEFT) && start_place == 37);
    click(&shown[0]);
    opponents = 0;
    start_place = 0;
    click(start);
    CHECK(rr95_display_menu_key(&shown[4], WM_KEYDOWN, VK_LEFT) && start_place == 1);
    CHECK(rr95_display_menu_key(&shown[4], WM_KEYDOWN, VK_RIGHT) && start_place == 1);
    click(&shown[0]);
    opponents = 37;

    start_place = 30;
    click(row);
    click(&shown[stop_cell(10)]);
    CHECK(opponents == 10 && start_place == 11);

    g_dwDialogControlCount = 12;
    click(row);
    CHECK(shown_count == 14 && stop_cell(14) > 0 && stop_cell(0) > 0 && stop_cell(250) > 0);
    CHECK(stop_cell(150) < 0 && stop_cell(30) > 0);
    click(&shown[0]);
    g_dwDialogControlCount = 0;

    const uint32_t languages[] = {0x407, 0x40c, 0x410, 0x40a, 0x40b, 0x409};
    for (unsigned i = 0; i < 6; ++i) {
        rr95_display_locale_loaded(languages[i], (void *)(uintptr_t)1);
        CHECK(strpbrk(rr95_display_menu_text(row->dwCtrlId), "0123456789%:") == NULL);
        CHECK(strpbrk(rr95_display_menu_text(start->dwCtrlId), "0123456789%:") == NULL);
        CHECK(*rr95_display_menu_text(start->dwCtrlId) && *rr95_display_menu_text(start->dwHelpId));
    }
    rr95_display_menu_prepare(MENU_SCREEN_RESTROOM);
    rr95_display_menu_prepare(MENU_SCREEN_GRAPHICS);
    test_translated_layout();
    opponents = 14;
    start_place = 0;
    opponents_on = false;
    bike_available = false;
    music_enabled = false;
    rr95_display_menu_prepare(MENU_SCREEN_GRAPHICS);
}

static void test_sound_mix_mouse(void)
{
    MenuControl *control = &shown[1];
    control->hWnd = (HWND)(uintptr_t)0x410004;
    for (int level = 0; level <= 100; ++level) {
        g_aMixerRows[0][4] = (DWORD)level;
        int thumb = 184 + 112 * level / 100;
        rr95_display_menu_mouse(control, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(thumb, 12));
        rr95_display_menu_mouse(control, WM_LBUTTONUP, 0, MAKELPARAM(thumb, 12));
        CHECK(g_aMixerRows[0][4] == (DWORD)level && !mouse_capture);
    }
    CHECK(rr95_display_menu_mouse(control, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(240, 12)));
    CHECK(g_aMixerRows[0][4] == 50 && !g_aMixerRows[0][5] && mouse_capture == control->hWnd);
    CHECK(rr95_display_menu_mouse(control, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(241, 12)));
    CHECK(g_aMixerRows[0][4] == 51);
    CHECK(rr95_display_menu_mouse(control, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(500, 80)));
    CHECK(g_aMixerRows[0][4] == 100);
    CHECK(rr95_display_menu_mouse(control, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM((WORD)-100, (WORD)-40)));
    CHECK(g_aMixerRows[0][4] == 0);
    CHECK(rr95_display_menu_mouse(control, WM_LBUTTONUP, 0, MAKELPARAM(240, 12)));
    CHECK(g_aMixerRows[0][4] == 50 && !g_aMixerRows[0][5] && !mouse_capture);
    CHECK(rr95_display_menu_mouse(control, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(242, 12)));
    CHECK(g_aMixerRows[0][4] == 50); /* Grabbing the thumb must not jump. */
    CHECK(rr95_display_menu_mouse(control, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(243, 12)));
    CHECK(g_aMixerRows[0][4] == 51);
    CHECK(rr95_display_menu_mouse(control, WM_LBUTTONUP, 0, MAKELPARAM(243, 12)));
    const int non_mute[] = {10, 312, 340, 360};
    for (unsigned i = 0; i < sizeof non_mute / sizeof non_mute[0]; ++i) {
        rr95_display_menu_mouse(control, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(non_mute[i], 12));
        rr95_display_menu_mouse(control, WM_LBUTTONUP, 0, MAKELPARAM(non_mute[i], 12));
        CHECK(!g_aMixerRows[0][5] && g_aMixerRows[0][4] == 51 && !mouse_capture);
    }
    rr95_display_menu_mouse(control, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(350, 12));
    rr95_display_menu_mouse(control, WM_LBUTTONUP, 0, MAKELPARAM(350, 12));
    CHECK(g_aMixerRows[0][5] == 1);
    rr95_display_menu_mouse(control, WM_RBUTTONDOWN, MK_RBUTTON, MAKELPARAM(350, 12));
    rr95_display_menu_mouse(control, WM_RBUTTONUP, 0, MAKELPARAM(350, 12));
    CHECK(g_aMixerRows[0][5] == 1);
    rr95_display_menu_mouse(control, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(350, 12));
    rr95_display_menu_mouse(control, WM_LBUTTONUP, 0, MAKELPARAM(10, 12));
    CHECK(g_aMixerRows[0][5] == 1); /* Releasing away from Mute cancels the toggle. */
    click(control);
    rr95_display_menu_mouse(control, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(240, 12));
    rr95_display_menu_mouse(control, WM_CANCELMODE, 0, 0);
    CHECK(!mouse_capture);
    rr95_display_menu_mouse(control, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(290, 12));
    CHECK(g_aMixerRows[0][4] == 51);
    for (int i = 1; i <= 10; ++i) {
        CHECK(rr95_display_menu_help_format(&shown[i]) == 0x4852 && (shown[i].dwFlags & 8));
    }
    DWORD level = g_aMixerRows[0][4], muted = g_aMixerRows[0][5];
    char *mute_word = locale[209];
    locale[209] = "Sans son";
    HDC dc = CreateCompatibleDC(NULL);
    SIZE size = {0};
    CHECK(dc && GetTextExtentPoint32A(dc, locale[209], (int)strlen(locale[209]), &size));
    if (dc) DeleteDC(dc);
    RR95MixColumns columns = rr95_sound_mix_columns(size.cx);
    CHECK(columns.mute_left < 344);
    g_aMixerRows[0][5] = 0;
    rr95_display_menu_mouse(control, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(columns.mute_left + 7, 12));
    rr95_display_menu_mouse(control, WM_LBUTTONUP, 0, MAKELPARAM(columns.mute_left + 7, 12));
    CHECK(g_aMixerRows[0][5] == 1);
    rr95_display_menu_mouse(control, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(columns.track_right, 12));
    rr95_display_menu_mouse(control, WM_LBUTTONUP, 0, MAKELPARAM(columns.track_right, 12));
    CHECK(g_aMixerRows[0][4] == 100);
    locale[209] = mute_word;
    g_aMixerRows[0][4] = level;
    g_aMixerRows[0][5] = muted;
}

static void test_sound_mix_columns(void)
{
    RR95MixColumns fits = rr95_sound_mix_columns(40);
    CHECK(fits.track_right == 296 && fits.value_left == 298 && fits.value_right == 336 && fits.mute_left == 344);
    RR95MixColumns short_word = rr95_sound_mix_columns(20);
    CHECK(!memcmp(&short_word, &fits, sizeof fits));
    RR95MixColumns wide = rr95_sound_mix_columns(50);
    CHECK(wide.track_right == 286 && wide.value_left == 288 && wide.value_right == 326 && wide.mute_left == 334);
    rr95_display_locale_loaded(0x407, (void *)(uintptr_t)1);
    CHECK(!strncmp(rr95_display_menu_text(0x77000000), "Gesamtlautst", 12));
    CHECK(!strcmp(rr_display_text(RR_TEXT_MIX_MUTE), "Stumm"));
    rr95_display_locale_loaded(0x40c, (void *)(uintptr_t)1);
    CHECK(rr95_display_menu_text(0x77000000) == locale[210]);
    rr95_display_locale_loaded(0x409, (void *)(uintptr_t)1);
    CHECK(!strcmp(rr95_display_menu_text(0x77000000), "Master Volume"));
}

static void test_sound_mix(void)
{
    const char *names[] = {"Mute", "Master volume", "Interface volume", "Game music", "Sound effects",
                           "Player's engine", "Other engines", "Police siren"};
    for (int i = 0; i < 8; ++i) locale[209 + i] = (char *)names[i];
    locale[86] = "Done";
    rr95_display_locale_loaded(0x409, (void *)(uintptr_t)1);
    CHECK(rr95_sound_mix_open(NULL));
    CHECK(shown_count == 11 && focus_index == 1 && !shown[0].bEnabled && shown[0].nNextScreen == 0);
    const char *order[] = {"Master Volume", "Menu Music", "Race Music", "Videos", "Player's Engine",
                           "Other Engines", "Police Siren", "Sound Effects", "Pedestrians", "Done"};
    for (int i = 0; i < 10; ++i) CHECK(!strcmp(rr95_display_menu_text(shown[i + 1].dwCtrlId), order[i]));
    CHECK(!strcmp(locale[210], "Master volume") && !strcmp(locale[213], "Sound effects"));
    const char *help[] = {"Left/Right sets the level. Enter mutes or unmutes.", "Music in the menus.",
                          "Music during races.", "Cutscenes, showroom videos and music videos.",
                          "Your own bike's engine.", "Engines of the other riders, cops and traffic.",
                          "The siren when a cop chases you.", "Crashes, fights, skids, horns and other race sounds.",
                          "Shouts and comments from people on the street."};
    uint32_t help_ids[9];
    for (int i = 0; i < 9; ++i) {
        help_ids[i] = shown[i + 1].dwHelpId;
        CHECK(!strcmp(rr95_display_menu_text(help_ids[i]), help[i]));
    }
    for (int i = 1; i <= 10; ++i) {
        CHECK(shown[i].abNav[3] == (i == 10 ? 1 : i + 1) && shown[i].abNav[2] == (i == 1 ? 10 : i - 1));
        if (i > 1) CHECK(shown[i - 1].nH == 25 && shown[i].nY == shown[i - 1].nY + 25);
        CHECK(shown[i].nY >= 222 && (shown[i].dwFlags & 4));
    }
    CHECK(shown[1].nY == 222 && shown[10].nH == 28 && shown[10].nY + shown[10].nH == 475);
    CHECK(rr95_display_menu_key(&shown[1], WM_KEYDOWN, VK_LEFT) && g_aMixerRows[0][4] == 99);
    CHECK(rr95_display_menu_key(&shown[1], WM_KEYDOWN, VK_RIGHT) && g_aMixerRows[0][4] == 100);
    CHECK(rr95_display_menu_key(&shown[1], WM_KEYDOWN, VK_RIGHT) && g_aMixerRows[0][4] == 100);
    CHECK(rr95_display_menu_key(&shown[2], WM_KEYDOWN, VK_LEFT) && menu_music == 99 && pedestrians == 80);
    CHECK(rr95_display_menu_key(&shown[3], WM_KEYDOWN, VK_NUMPAD4) && g_aMixerRows[4][4] == 79);
    CHECK(rr95_display_menu_key(&shown[4], WM_KEYDOWN, VK_LEFT) && video_level == 79 && menu_music == 99 &&
          pedestrians == 80 && g_aMixerRows[4][4] == 79);
    CHECK(rr95_display_menu_key(&shown[9], WM_KEYDOWN, VK_RIGHT) && pedestrians == 81 && menu_music == 99 &&
          video_level == 79);
    for (int i = 0; i < 110; ++i) rr95_display_menu_key(&shown[7], WM_KEYDOWN, VK_LEFT);
    CHECK(g_aMixerRows[6][4] == 0);
    for (int i = 0; i < 30; ++i) rr95_display_menu_key(&shown[4], WM_KEYDOWN, VK_RIGHT);
    CHECK(video_level == 100 && pedestrians == 81 && menu_music == 99);
    CHECK(!rr95_display_menu_key(&shown[1], WM_KEYDOWN, VK_UP) && !rr95_display_menu_key(&shown[1], WM_KEYUP, VK_LEFT));
    CHECK(!rr95_display_menu_key(&shown[10], WM_KEYDOWN, VK_LEFT));
    click(&shown[3]); CHECK(shown && g_aMixerRows[4][5] == 1);
    click(&shown[3]); CHECK(shown && g_aMixerRows[4][5] == 0);
    click(&shown[2]); CHECK(shown && menu_music == 99 && menu_muted);
    click(&shown[4]); CHECK(shown && video_level == 100 && video_muted && menu_muted && !pedestrian_muted);
    click(&shown[9]); CHECK(shown && pedestrians == 81 && pedestrian_muted && video_muted);
    click(&shown[8]); CHECK(shown && g_aMixerRows[3][5] == 1);
    test_sound_mix_mouse();
    int saves = mix_saves;
    click(&shown[0]);
    CHECK(!shown && mix_saves == saves && g_aMixerRows[0][4] == 100 && g_aMixerRows[4][4] == 80);
    CHECK(g_aMixerRows[6][4] == 80 && g_aMixerRows[3][5] == 0 && menu_music == 100 && pedestrians == 80);
    CHECK(!menu_muted && !pedestrian_muted && !mouse_capture && video_level == 80 && !video_muted);
    CHECK(rr95_sound_mix_open(NULL));
    rr95_display_menu_key(&shown[2], WM_KEYDOWN, VK_LEFT);
    rr95_display_menu_key(&shown[4], WM_KEYDOWN, VK_LEFT);
    click(&shown[5]);
    click(&shown[2]); click(&shown[4]); click(&shown[9]);
    fail_mix = 1;
    click(&shown[10]);
    CHECK(shown && mix_saves == saves);
    CHECK(!strcmp(rr95_display_menu_text(shown[10].dwHelpId), rr_display_text(RR_TEXT_MIX_ERROR)));
    click(&shown[10]);
    CHECK(!shown && mix_saves == saves + 1 && menu_music == 99 && g_aMixerRows[2][5] == 1);
    CHECK(menu_muted && pedestrian_muted && video_muted && video_level == 79);
    menu_muted = pedestrian_muted = video_muted = false;
    g_aMixerRows[2][5] = 0;
    menu_music = 100;
    video_level = 80;
    const uint32_t languages[] = {0x407, 0x40c, 0x410, 0x40a, 0x40b, 0x409};
    for (unsigned i = 0; i < 6; ++i) {
        rr95_display_locale_loaded(languages[i], (void *)(uintptr_t)1);
        for (int text = RR_TEXT_MIX_RACE_MUSIC; text <= RR_TEXT_MIX_ERROR; ++text) {
            CHECK(*rr_display_text((RRDisplayText)text));
            CHECK(strlen(rr_display_text((RRDisplayText)text)) <= 80);
        }
        for (int a = 0; a < 9; ++a)
            for (int b = a + 1; b < 9; ++b)
                CHECK(strcmp(rr95_display_menu_text(help_ids[a]), rr95_display_menu_text(help_ids[b])));
    }
}

static void test_window_stepping(void)
{
    RRDisplaySettings old = g_shim.display;
    const uint32_t values[][3] = {
        {320, 320, 640}, {640, 320, 1280}, {960, 640, 1280}, {1000, 640, 1280},
        {1280, 640, 1920}, {16000, 15360, 16384}, {16384, 16000, 16384},
        {240, 240, 480}, {480, 240, 960}, {720, 480, 960}, {700, 480, 960},
        {960, 480, 1440}, {16320, 15840, 16384}, {16384, 16320, 16384}
    };
    for (unsigned i = 0; i < sizeof values / sizeof values[0]; ++i) {
        bool width = i < 7;
        int row = width ? 2 : 3;
        g_shim.display.window.fullscreen = actual.fullscreen = false;
        g_shim.display.window.width = actual.width = width ? values[i][0] : 1280;
        g_shim.display.window.height = actual.height = width ? 960 : values[i][0];
        for (int direction = 0; direction < 2; ++direction) {
            click(find_row(0x70000000u));
            CHECK(rr95_display_menu_pad_blocked(&shown[row]));
            CHECK(!rr95_display_menu_pad_blocked(&shown[1]) && !rr95_display_menu_pad_blocked(&shown[4]));
            MenuControl *focus = g_pFocusedDialogItem = &shown[row];
            CHECK(!rr95_display_menu_key(focus, WM_KEYUP, VK_LEFT));
            CHECK(!rr95_display_menu_key(focus, WM_KEYDOWN, VK_UP));
            CHECK(rr95_display_menu_key(focus, WM_KEYDOWN, direction ? VK_NUMPAD6 : VK_LEFT));
            char text[48];
            snprintf(text, sizeof text, width ? "Width: %u" : "Height: %u", (unsigned)values[i][direction + 1]);
            CHECK(!strcmp(rr95_display_menu_text(focus->dwCtrlId), text));
            CHECK(g_pFocusedDialogItem == focus && (width ? actual.width : actual.height) == values[i][0]);
            click(&shown[5]);
        }
    }
    g_shim.display = old;
    actual = old.window;
    actual.fullscreen = g_shim.display.window.fullscreen = false;
    click(find_row(0x70000000u));
    click(&shown[2]);
    CHECK(!rr95_display_menu_key(&shown[2], WM_KEYDOWN, VK_RIGHT));
    enter("640", false);
    click(&shown[1]);
    CHECK(!shown[2].bEnabled && !rr95_display_menu_key(&shown[2], WM_KEYDOWN, VK_RIGHT));
    CHECK(!rr95_display_menu_key(&shown[3], WM_KEYDOWN, VK_LEFT));
    click(&shown[5]);
    click(find_row(0x70000000u));
    CHECK(rr95_display_menu_key(&shown[2], WM_KEYDOWN, VK_RIGHT));
    uint32_t width = (actual.width / 640 + 1) * 640;
    click(&shown[4]);
    CHECK(!shown && actual.width == width);
    CHECK(rr95_apply_display(&old));
}

static void test_frame_limit_popup(void)
{
    const uint32_t rates[] = {30, 60, 120};
    rr95_display_menu_prepare(MENU_SCREEN_RESTROOM);
    rr95_display_menu_prepare(MENU_SCREEN_GRAPHICS);
    controls = g_aMenuScreens[MENU_SCREEN_GRAPHICS].pControls;
    MenuControl *frame = find_row(0x79000000u);
    CHECK(frame != NULL);
    if (!frame) return;
    int parent = (int)(frame - controls);
    CHECK(!strcmp(rr95_display_menu_text(frame->dwCtrlId), "FPS Limit"));
    for (unsigned i = 0; i < 3; ++i) {
        frame_choice = rates[i];
        click(&controls[parent]);
        CHECK(shown_count == 5 && focus_index == (int)i + 1 && !shown[0].bEnabled);
        CHECK(shown[4].dwCtrlId == 0x7c000100u && shown[4].nY + shown[4].nH <= 480);
        for (int row = 1; row <= 3; ++row) {
            CHECK(shown[row].nNextScreen == (int)rates[row - 1] && shown[row].bEnabled);
            CHECK(shown[row].nY + shown[row].nH <= 480);
            CHECK(*rr95_display_menu_text(shown[row].dwHelpId));
            char label[16];
            snprintf(label, sizeof label, "%u FPS", (unsigned)rates[row - 1]);
            CHECK(!strcmp(rr95_display_menu_text(shown[row].dwCtrlId), label));
            CHECK(!rr95_display_menu_pad_blocked(&shown[row]));
            CHECK(shown[row].abNav[3] == row + 1);
        }
        click(&shown[0]);
        CHECK(!shown && frame_choice == rates[i]);
        click(&controls[parent]);
        click(&shown[(i + 1) % 3 + 1]);
        CHECK(!shown && frame_choice == rates[(i + 1) % 3]);
    }
    frame_choice = 60;
    click(&controls[parent]);
    fail_frame_limit = true;
    click(&shown[3]);
    CHECK(shown && frame_choice == 60 && *rr95_display_menu_text(shown[3].dwHelpId));
    CHECK(last_help_label == 0x79000000);
    click(&shown[3]);
    CHECK(!shown && frame_choice == 120);
    test_translated_layout();
    rr95_display_menu_prepare(MENU_SCREEN_RESTROOM);
    rr95_display_menu_prepare(MENU_SCREEN_GRAPHICS);
}

static void test_label_capitalization(void)
{
    const struct { RRDisplayText id; const char *text; } labels[] = {
        {RR_TEXT_INTEGER, "Integer (Whole Pixels)"}, {RR_TEXT_FIT, "Fit To Window"},
        {RR_TEXT_PREVIOUS, "Previous Monitors"}, {RR_TEXT_NEXT, "Next Monitors"},
        {RR_TEXT_VIDEO_OFF, "No Videos"}, {RR_TEXT_VIDEO_STANDARD, "Standard Videos"},
        {RR_TEXT_VIDEO_HI_RES, "Hi-Res Videos"}, {RR_TEXT_VIDEO_UPSCALED, "Hi-Res Upscaled Videos"},
        {RR_TEXT_MENU_ART, "Menu Art: %s"}, {RR_TEXT_RACE_MUSIC, "Race Music"},
        {RR_TEXT_3DO_MUSIC, "3DO Music"}, {RR_TEXT_SKIP_INTRO, "Skip Intro And Credits"},
        {RR_TEXT_BACKGROUND_GAME, "Game In Background"}, {RR_TEXT_MORE_OPTIONS, "More Options"},
        {RR_TEXT_PREVIOUS_OPTIONS, "Previous Options"}, {RR_TEXT_MIX_RACE_MUSIC, "Race Music"},
        {RR_TEXT_MIX_MENU_MUSIC, "Menu Music"}, {RR_TEXT_MIX_VIDEOS, "Videos"},
        {RR_TEXT_HQ_ORIGINAL, "Original PC Quality"},
        {RR_TEXT_HQ_HIGH, "High Quality"}, {RR_TEXT_HIGH_RES_FONT, "High Resolution Font: %s"},
        {RR_TEXT_FRAME_LIMIT, "FPS Limit"}
    };
    rr95_display_locale_loaded(0x409, (void *)(uintptr_t)1);
    for (unsigned i = 0; i < sizeof labels / sizeof labels[0]; ++i)
        CHECK(!strcmp(rr_display_text(labels[i].id), labels[i].text));
    CHECK(!strcmp(rr_display_text(RR_TEXT_FRAME_LIMIT_HELP),
                  "Choose the frame rate for races. Game speed is unchanged."));
    CHECK(!strcmp(rr_display_text(RR_TEXT_OPTIONS_PAGE_HELP), "Show the other options page."));
    CHECK(!strcmp(rr_display_text(RR_TEXT_HQ_MUSIC_HELP), "Choose original PC quality or high quality music."));
    CHECK(!strcmp(rr_display_text(RR_TEXT_MIX_HELP), "Left/Right sets the level. Enter mutes or unmutes."));
}

static void test_units_selector(void)
{
    int previous_redraws = language_redraws;
    units_choice = RR_UNITS_AUTO;
    language_choice = RR_LANGUAGE_AUTO;
    rr95_display_menu_prepare(MENU_SCREEN_GRAPHICS);
    MenuControl *parent = find_row(0x71000000u);
    CHECK(!strcmp(rr95_display_menu_text(parent->dwCtrlId), "Language & Units"));
    click(parent);
    CHECK(shown_count == 12 && focus_index == 2);
    CHECK(!strcmp(rr95_display_menu_text(shown[10].dwCtrlId), "Language:"));
    CHECK(!strcmp(rr95_display_menu_text(shown[11].dwCtrlId), "Units:"));
    CHECK(!shown[10].bEnabled && (shown[10].dwFlags & CONTROL_NO_FOCUS));
    CHECK(!shown[11].bEnabled && (shown[11].dwFlags & CONTROL_NO_FOCUS));
    CHECK(shown[10].nY == shown[2].nY && shown[11].nY == shown[6].nY);
    CHECK(shown[1].nX == shown[5].nX && shown[2].nX == shown[6].nX && shown[3].nX == shown[7].nX);
    CHECK(shown[6].nY == 336 && shown[8].nY == 372 && shown[9].nY == 408);
    CHECK(!strcmp(rr95_display_menu_text(shown[6].dwCtrlId), "Automatic"));
    for (int i = 1; i <= 3; ++i) {
        CHECK(shown[i].abNav[2] == 9 && shown[i].abNav[5] == 9);
        CHECK(shown[i].abNav[3] == 6 && shown[i].abNav[4] == 6);
        CHECK(shown[i + 4].abNav[2] == 2 && shown[i + 4].abNav[5] == 2);
        CHECK(shown[i + 4].abNav[3] == 8 && shown[i + 4].abNav[4] == 8);
    }
    CHECK(shown[8].abNav[3] == 9 && shown[9].abNav[3] == 2);
    for (int i = 1; i < shown_count; ++i) CHECK(shown[i].nY + shown[i].nH <= 480);
    CHECK(rr95_display_menu_key(&shown[6], WM_KEYDOWN, VK_RIGHT));
    CHECK(!strcmp(rr95_display_menu_text(shown[6].dwCtrlId), "Metric"));
    click(&shown[7]);
    CHECK(!strcmp(rr95_display_menu_text(shown[6].dwCtrlId), "Imperial"));
    click(&shown[7]);
    CHECK(!strcmp(rr95_display_menu_text(shown[6].dwCtrlId), "Automatic"));
    click(&shown[5]);
    CHECK(!strcmp(rr95_display_menu_text(shown[6].dwCtrlId), "Imperial"));
    click(&shown[3]);
    click(&shown[9]);
    CHECK(!shown && units_choice == RR_UNITS_AUTO && language_choice == RR_LANGUAGE_AUTO);
    click(parent);
    click(&shown[3]);
    click(&shown[7]);
    click(&shown[8]);
    CHECK(!shown && units_choice == RR_UNITS_METRIC && language_choice == RR_LANGUAGE_ENGLISH);
    click(find_row(0x71000000u));
    CHECK(!strcmp(rr95_display_menu_text(shown[6].dwCtrlId), "Metric"));
    click(&shown[7]);
    click(&shown[3]);
    fail_units = true;
    click(&shown[8]);
    CHECK(shown && units_choice == RR_UNITS_METRIC && language_choice == RR_LANGUAGE_ENGLISH);
    CHECK(strstr(rr95_display_menu_text(parent->dwHelpId), "Could not load") != NULL);
    fail_language = true;
    click(&shown[8]);
    CHECK(shown && units_choice == RR_UNITS_METRIC && language_choice == RR_LANGUAGE_ENGLISH);
    click(&shown[0]);
    CHECK(!shown && units_choice == RR_UNITS_METRIC && language_choice == RR_LANGUAGE_ENGLISH);
    units_choice = RR_UNITS_AUTO;
    language_choice = RR_LANGUAGE_AUTO;
    language_redraws = previous_redraws;
    rr95_display_menu_prepare(MENU_SCREEN_GRAPHICS);
}

static void test_language_popup_text_fit(const char *font_directory)
{
    if (!font_directory) return;
    char path[MAX_PATH];
    snprintf(path, sizeof path, "%s/FUTB.DLL", font_directory);
    CHECK(AddFontResourceExA(path, FR_PRIVATE, NULL) > 0);
    HFONT previous_font = g_pFontItemBold;
    g_pFontItemBold = CreateFontA(24, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, ANSI_CHARSET,
        OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY, DEFAULT_PITCH, "Futura Condensed Bold");
    HDC dc = CreateCompatibleDC(NULL);
    HGDIOBJ old = SelectObject(dc, g_pFontItemBold);
    const uint32_t languages[] = {0x409, 0x407, 0x40c, 0x410, 0x40a, 0x40b};
    RRLanguage old_language = language_choice;
    RRUnits old_choice = units_choice;
    language_choice = RR_LANGUAGE_AUTO;
    units_choice = RR_UNITS_AUTO;
    for (unsigned language = 0; language < 6; ++language) {
        rr95_display_locale_loaded(languages[language], (void *)(uintptr_t)1);
        rr95_display_menu_prepare(MENU_SCREEN_RESTROOM);
        rr95_display_menu_prepare(MENU_SCREEN_GRAPHICS);
        click(find_row(0x71000000u));
        CHECK(shown_count == 12);
        CHECK(shown[10].nY == shown[2].nY && shown[11].nY == shown[6].nY);
        CHECK(shown[10].nX + shown[10].nW == shown[1].nX);
        CHECK(shown[11].nX + shown[11].nW == shown[5].nX);
        for (int caption = 10; caption <= 11; ++caption) {
            const char *text = rr95_display_menu_text(shown[caption].dwCtrlId);
            SIZE extent = {0};
            CHECK(GetTextExtentPoint32A(dc, text, (int)strlen(text), &extent));
            int available = shown[caption].nW - 8 - g_DialogTextParams.iLeftMargin - g_DialogTextParams.iRightMargin - 2;
            if (extent.cx > available) fprintf(stderr, "language %u caption %s: %ld > %d\n", language, text, (long)extent.cx, available);
            CHECK(extent.cx <= available && extent.cy + 2 <= shown[caption].nH);
        }
        for (int value = 0; value < RR_LANGUAGE_COUNT + RR_UNITS_COUNT; ++value) {
            bool units = value >= RR_LANGUAGE_COUNT;
            const char *text = units ? rr95_units_name((RRUnits)(value - RR_LANGUAGE_COUNT)) : rr95_language_name((RRLanguage)value);
            const MenuControl *cell = &shown[units ? 6 : 2];
            SIZE extent = {0};
            CHECK(GetTextExtentPoint32A(dc, text, (int)strlen(text), &extent));
            int available = cell->nW - g_DialogTextParams.iLeftMargin - g_DialogTextParams.iRightMargin - 2;
            if (extent.cx > available) fprintf(stderr, "language %u value %s: %ld > %d\n", language, text, (long)extent.cx, available);
            CHECK(extent.cx <= available && extent.cy + 2 <= cell->nH);
        }
        click(&shown[9]);
    }
    language_choice = old_language;
    units_choice = old_choice;
    rr95_display_locale_loaded(0x409, (void *)(uintptr_t)1);
    SelectObject(dc, old); DeleteDC(dc); DeleteObject(g_pFontItemBold);
    g_pFontItemBold = previous_font;
    RemoveFontResourceExA(path, FR_PRIVATE, NULL);
    puts("All six language/unit captions and all chooser values fit at the original 24-pixel Futura size, with padding and no arrow overlap.");
}

static void category_transition(MenuControl *control)
{
    CHECK(control && control->pCallback);
    if (!control || !control->pCallback) return;
    int screen = ((MenuCallback)control->pCallback)(control);
    CHECK(screen == MENU_SCREEN_GRAPHICS);
    rr95_display_menu_prepare(screen);
    controls = g_aMenuScreens[MENU_SCREEN_GRAPHICS].pControls;
    g_dwDialogControlCount = g_aMenuScreens[MENU_SCREEN_GRAPHICS].nCount;
}

static void check_category_rows(const uint32_t *ids, int count, HDC dc)
{
    CHECK(g_aMenuScreens[MENU_SCREEN_GRAPHICS].nCount == count + 1);
    CHECK(controls[count - 1].dwFlags & CONTROL_CANCEL);
    for (int i = 0; i < count; ++i) {
        CHECK(controls[i].dwCtrlId == ids[i]);
        CHECK(controls[i].nW >= 180 && controls[i].nW <= 280);
        CHECK(controls[i].nY >= 134 && controls[i].nY + controls[i].nH <= 480);
        if (i) CHECK(controls[i].nY >= controls[i - 1].nY + controls[i - 1].nH);
        for (int n = 0; n < 6; ++n) CHECK(controls[i].abNav[n] < count);
        CHECK(controls[controls[i].abNav[3]].abNav[2] == i);
        CHECK(controls[i].dwCtrlId != 0x75000009u && controls[i].dwCtrlId != 0x7500000au);
        if (dc) {
            RECT rect = {25, 0, controls[i].nW, 0};
            DRAWTEXTPARAMS params = g_DialogTextParams;
            int height = DrawTextExA(dc, rr95_display_menu_text(controls[i].dwCtrlId), -1, &rect,
                                    DT_WORDBREAK | DT_EXPANDTABS | DT_TABSTOP | DT_NOPREFIX | DT_CALCRECT, &params);
            CHECK(rect.right <= controls[i].nW && height + 4 <= controls[i].nH);
            RECT line = {25, 0, controls[i].nW, 0};
            int single = DrawTextExA(dc, rr95_display_menu_text(controls[i].dwCtrlId), -1, &line,
                                     DT_SINGLELINE | DT_EXPANDTABS | DT_TABSTOP | DT_NOPREFIX | DT_CALCRECT, &params);
            CHECK(height == single || line.right > 280);
        }
    }
}

static void test_siren_popup(void)
{
    MenuControl *siren = find_row(0x81000000u);
    CHECK(siren != NULL);
    if (!siren) return;
    CHECK(siren > controls && (siren - 1)->dwCtrlId == 0x7b000010u && (siren + 1)->dwCtrlId == RR95_OPTIONS_DONE);
    CHECK(!strcmp(rr95_display_menu_text(siren->dwCtrlId), "Siren"));
    CHECK(!strcmp(rr95_display_menu_text(siren->dwHelpId), rr_display_text(RR_TEXT_SIREN_HELP)));
    siren_choice = RR_SIREN_PC;
    siren_available = true;
    click(siren);
    CHECK(shown_count == 3 && focus_index == 1);
    CHECK(!strcmp(rr95_display_menu_text(shown[1].dwCtrlId), "PC Siren"));
    CHECK(!strcmp(rr95_display_menu_text(shown[2].dwCtrlId), "3DO Siren"));
    CHECK(!strcmp(rr95_display_menu_text(shown[1].dwHelpId), rr_display_text(RR_TEXT_PC_SIREN_HELP)));
    CHECK(!strcmp(rr95_display_menu_text(shown[2].dwHelpId), rr_display_text(RR_TEXT_3DO_SIREN_HELP)));
    click(&shown[2]); CHECK(siren_choice == RR_SIREN_3DO && !shown);
    click(siren); CHECK(focus_index == 2);
    click(&shown[0]); CHECK(siren_choice == RR_SIREN_3DO && !shown);
    siren_available = false;
    click(siren); CHECK(focus_index == 1 && !shown[2].bEnabled);
    click(&shown[2]); CHECK(siren_choice == RR_SIREN_3DO && shown);
    click(&shown[1]); CHECK(siren_choice == RR_SIREN_PC && !shown);
    siren_available = true;
    click(siren); fail_siren = true;
    click(&shown[2]); CHECK(siren_choice == RR_SIREN_PC && shown);
    CHECK(!strcmp(rr95_display_menu_text(siren->dwHelpId), rr_display_text(RR_TEXT_FEATURE_ERROR)));
    click(&shown[0]); CHECK(siren_choice == RR_SIREN_PC && !shown);
}

static void test_options_categories(const char *font_directory)
{
    MenuControl original[8];
    memcpy(original, g_graphicsControls, sizeof original);
    CHECK(rr95_options_categories_text(0) == NULL);
    CHECK(rr95_options_categories_text(RR95_OPTIONS_VIDEO_CHOICES_HELP + 1) == NULL);
    music_enabled = opponents_on = videos_enabled = bike_available = true;
    menu_art_available = true;
    videos_missing = showroom_missing = 0;
    fail_feature = fail_sharp = false;
    static const uint32_t root[] = {RR95_OPTIONS_DISPLAY, RR95_OPTIONS_AUDIO, RR95_OPTIONS_GAMEPLAY,
        RR95_OPTIONS_VIDEOS, 0x6c000000u, 0x71000000u, RR95_OPTIONS_DONE};
    static const uint32_t display[] = {72, 396, 0x70000000u, 0x70000001u, 0x70000002u, 0x7e000008u,
        RR95_OPTIONS_WIDESCREEN, 0x7e000000u, RR95_OPTIONS_MENU_ART, RR95_OPTIONS_HIGH_RES_FONT, 0x79000000u,
        RR95_OPTIONS_DONE};
    static const uint32_t audio[] = {0x74000000u, RR95_CD_LABEL_PLAYER, 0x78000000u, 0x7c000000u, 0x7b000000u, 0x7b000010u,
        0x81000000u, RR95_OPTIONS_DONE};
    static const uint32_t gameplay[] = {0x76000000u, 0x76000002u, 0x73000000u, 0x7e00000cu, 0x73000100u, 0x6f000100u,
        0x6d000000u, 0x7f000000u, 0x7f000100u, 0x75000004u,
        RR95_OPTIONS_DONE};
    static const uint32_t videos[] = {0x7200000au, 0x7200000bu, 0x75000002u, RR95_OPTIONS_DONE};
    const uint32_t *const pages[] = {display, audio, gameplay, videos};
    const int counts[] = {12, 8, 11, 4};
    rider_available = true;
    const uint32_t languages[] = {0x409, 0x407, 0x40c, 0x410, 0x40a, 0x40b};
    const char *const labels[][2] = {
        {"Race Resolution", "Biker Resolution"}, {"Rennauflösung", "Fahrerauflösung"},
        {"Résolution de la course", "Résolution du motard"}, {"Risoluzione di gara", "Risoluzione dei piloti"},
        {"Resolución de Carrera", "Resolución del motorista"}, {"Kilpailun tarkkuus", "Kuljettajan tarkkuus"}
    };
    char race[128], biker[128], font_path[MAX_PATH] = "", help_path[MAX_PATH] = "";
    char *old_race = locale[72], *old_biker = locale[396];
    if (font_directory) {
        snprintf(font_path, sizeof font_path, "%s/FUTB.DLL", font_directory);
        snprintf(help_path, sizeof help_path, "%s/FUTR.DLL", font_directory);
        CHECK(AddFontResourceExA(font_path, FR_PRIVATE, NULL) > 0);
        CHECK(AddFontResourceExA(help_path, FR_PRIVATE, NULL) > 0);
    }
    HFONT previous_font = g_pFontItemBold;
    /* Keep the no-data fixture condensed even when Arial Narrow is unavailable. */
    g_pFontItemBold = CreateFontA(24, font_directory ? 0 : 8, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, ANSI_CHARSET,
        OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY, DEFAULT_PITCH,
        font_directory ? "Futura Condensed Bold" : "Arial Narrow");
    HFONT help_font = CreateFontA(32, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, ANSI_CHARSET,
        OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY, DEFAULT_PITCH,
        font_directory ? "Futura Condensed Regular" : "Arial Narrow");
    HDC dc = CreateCompatibleDC(NULL);
    CHECK(g_pFontItemBold && help_font && dc);
    HGDIOBJ font = SelectObject(dc, g_pFontItemBold);
    for (unsigned language = 0; language < 6; ++language) {
        rr95_display_locale_loaded(languages[language], (void *)(uintptr_t)1);
        SelectObject(dc, help_font);
        const uint32_t help_ids[] = {RR95_OPTIONS_DISPLAY_HELP, RR95_OPTIONS_AUDIO_HELP,
            RR95_OPTIONS_GAMEPLAY_HELP, RR95_OPTIONS_VIDEOS_HELP, RR95_OPTIONS_VIDEO_CHOICES_HELP};
        for (unsigned i = 0; i < sizeof help_ids / sizeof help_ids[0]; ++i) {
            RECT rect = {0, 0, 300, 0};
            int height = DrawTextExA(dc, rr95_options_categories_text(help_ids[i]), -1, &rect,
                                    DT_WORDBREAK | DT_NOPREFIX | DT_CALCRECT, NULL);
            CHECK(rect.right <= 300 && height <= 300 - 132 - 6);
        }
        SelectObject(dc, g_pFontItemBold);
        rr_display_ansi(labels[language][0], race, sizeof race);
        rr_display_ansi(labels[language][1], biker, sizeof biker);
        if (font_directory) {
            const char *const libraries[] = {"ENU", "DEU", "FRA", "ITA", "ESP", "FIN"};
            char library_path[MAX_PATH];
            snprintf(library_path, sizeof library_path, "%s/%s.DLL", font_directory, libraries[language]);
            HMODULE library = LoadLibraryExA(library_path, NULL, LOAD_LIBRARY_AS_DATAFILE);
            if (library) {
                CHECK(LoadStringA(library, 72, race, sizeof race) > 0);
                CHECK(LoadStringA(library, 396, biker, sizeof biker) > 0);
                FreeLibrary(library);
            }
        }
        locale[72] = race;
        locale[396] = biker;
        rr95_display_menu_prepare(MENU_SCREEN_RESTROOM);
        rr95_display_menu_prepare(MENU_SCREEN_GRAPHICS);
        controls = g_aMenuScreens[MENU_SCREEN_GRAPHICS].pControls;
        check_category_rows(root, 7, dc);
        CHECK(controls[6].nNextScreen == MENU_SCREEN_RESTROOM && !controls[6].pCallback);
        CHECK(!strcmp(rr95_display_menu_text(find_row(0x6c000000u)->dwCtrlId), "Achievements"));
        int runs = achievement_runs;
        click(find_row(0x6c000000u));
        CHECK(achievement_runs == runs + 1 && !shown);
        CHECK(!strcmp(rr95_display_menu_heading(394), rr_display_text(RR_TEXT_OPTIONS)));
        click(find_row(0x71000000u));
        CHECK(shown_count == 12 && focus_index == 2);
        click(&shown[9]);
        CHECK(!shown && !strcmp(rr95_display_menu_heading(394), rr_display_text(RR_TEXT_OPTIONS)));
        for (int page = 0; page < 4; ++page) {
            category_transition(&controls[page]);
            check_category_rows(pages[page], counts[page], dc);
            CHECK(!strcmp(rr95_display_menu_heading(394), rr95_options_categories_text(RR95_OPTIONS_DISPLAY + page)));
            for (int i = 0; i < counts[page]; ++i) CHECK(controls[i].dwCtrlId != 0x71000000u);
            CHECK(controls[counts[page] - 1].nNextScreen == 0);
            if (page == 1) {
                MenuControl *player = find_row(RR95_CD_LABEL_PLAYER);
                unsigned draws = cd_help_draws;
                CHECK(!rr95_display_menu_draw_help(NULL, 0x4852) && cd_help_draws == draws);
                CHECK(rr95_display_menu_draw_help(NULL, rr95_display_menu_help_format(player)) && cd_help_draws == draws + 1);
                click(player);
                CHECK(shown_count == 7 && focus_index == 1);
                MenuControl *mode = &shown[1];
                CHECK(mode->dwCtrlId == RR95_CD_LABEL_MODE && mode->dwHelpId == RR95_CD_HELP_PLAYER);
                for (int i = 1; i < 7; ++i) CHECK((shown[i].dwFlags & 0xc) == 0xc); /* Highlighting draws the row's help. */
                CHECK(rr95_display_menu_help_format(mode) == (RR95_CD_HELP_FORMAT | player->dwDrawFlags));
                for (int i = 2; i < 7; ++i) CHECK(rr95_display_menu_help_format(&shown[i]) == player->dwDrawFlags);
                CHECK(shown[2].dwHelpId == RR95_CD_HELP_BIND && shown[6].dwHelpId != RR95_CD_HELP_PLAYER);
                CHECK(!strcmp(rr95_display_menu_text(mode->dwCtrlId), "CD Player: Pop-up"));
                CHECK(rr95_display_menu_key(mode, WM_KEYDOWN, VK_RIGHT) && shown && cd_mode == RR95_CD_ALWAYS);
                CHECK(!strcmp(rr95_display_menu_text(mode->dwCtrlId), "CD Player: Always"));
                CHECK(rr95_display_menu_key(mode, WM_KEYDOWN, VK_RIGHT) && cd_mode == RR95_CD_OFF);
                CHECK(rr95_display_menu_key(mode, WM_KEYDOWN, VK_LEFT) && cd_mode == RR95_CD_ALWAYS);
                CHECK(rr95_display_menu_key(mode, WM_KEYDOWN, VK_NUMPAD4) && cd_mode == RR95_CD_POPUP);
                click(mode);
                CHECK(shown && cd_mode == RR95_CD_ALWAYS);
                CHECK(rr95_display_menu_key(mode, WM_KEYDOWN, VK_LEFT) && cd_mode == RR95_CD_POPUP);
                CHECK(!rr95_display_menu_key(mode, WM_KEYDOWN, VK_UP) && cd_mode == RR95_CD_POPUP);
                MenuControl *noise = &shown[3];
                CHECK(noise->dwCtrlId == RR95_CD_LABEL_SPIN_NOISE && noise->bEnabled);
                CHECK(!strcmp(rr95_display_menu_text(noise->dwCtrlId), "CD Spin Noise: Off"));
                click(noise);
                CHECK(shown && !strcmp(rr95_display_menu_text(noise->dwCtrlId), "CD Spin Noise: On"));
                CHECK(rr95_display_menu_key(noise, WM_KEYDOWN, VK_LEFT) && !cd_noise);
                CHECK(shown && !strcmp(rr95_display_menu_text(noise->dwCtrlId), "CD Spin Noise: Off"));
                MenuControl *settings = &shown[4], *song = &shown[5];
                CHECK(settings->dwCtrlId == RR95_CD_LABEL_REMEMBER_SETTINGS && song->dwCtrlId == RR95_CD_LABEL_REMEMBER_SONG);
                CHECK(settings->dwHelpId == RR95_CD_HELP_REMEMBER_SETTINGS && song->dwHelpId == RR95_CD_HELP_REMEMBER_SONG);
                CHECK(!strcmp(rr95_display_menu_text(settings->dwCtrlId), "Remember Settings: On"));
                CHECK(!strcmp(rr95_display_menu_text(song->dwCtrlId), "Remember Song: Off"));
                click(song);
                CHECK(shown && cd_remember[1] && cd_remember[0]);
                CHECK(rr95_display_menu_key(settings, WM_KEYDOWN, VK_RIGHT) && !cd_remember[0] && cd_remember[1]);
                CHECK(!strcmp(rr95_display_menu_text(settings->dwCtrlId), "Remember Settings: Off"));
                click(settings);
                click(song);
                CHECK(shown && cd_remember[0] && !cd_remember[1]);
                CHECK(shown[2].dwCtrlId == RR95_CD_LABEL_BIND);
                CHECK(shown[2].pCallback == (void *)rr95_cd_player_begin_capture);
                CHECK(!rr95_display_menu_key(&shown[2], WM_KEYDOWN, VK_RIGHT) && cd_mode == RR95_CD_POPUP);
                CHECK(!rr95_display_menu_key(&shown[6], WM_KEYDOWN, VK_RIGHT));
                for (int i = 1; i < 7; ++i) CHECK(shown[i].nY == 300 + (i - 1) * shown[i].nH && shown[i].nW == 318);
                click(&shown[6]);
                CHECK(!shown && !find_row(RR95_CD_LABEL_BIND) && cd_mode == RR95_CD_POPUP);
                click(find_row(RR95_CD_LABEL_PLAYER));
                CHECK(shown_count == 7 && focus_index == 1);
                click(&shown[0]);
                CHECK(!shown && !find_row(RR95_CD_LABEL_BIND));
            }
            if (!page) {
                CHECK(controls[0].dwCtrlId == original[0].dwCtrlId && controls[0].dwHelpId != original[0].dwHelpId &&
                      controls[0].pCallback != original[0].pCallback && controls[1].pCallback == original[1].pCallback);
                CHECK(controls[0].nH == controls[1].nH || abs(controls[0].nH - controls[1].nH) == 1);
                for (int i = 0; i < counts[page]; ++i) {
                    CHECK(controls[i].nY == 134 + (480 - 134) * i / counts[page]);
                    CHECK(controls[i].nH == (480 - 134) * (i + 1) / counts[page] - (480 - 134) * i / counts[page]);
                }
                click(find_row(0x70000002u));
                CHECK(shown_count == 3 && shown[1].dwCtrlId == 0x7000000bu && shown[2].dwCtrlId == 0x7000000cu);
                click(&shown[0]);
                const uint32_t look_rows[] = {0x7e000000u, 0x7e000008u, 0x7e000008u};
                const int look_counts[] = {5, 7, 7};
                race_twin = true;
                for (int look = 0; look < 3; ++look) {
                    sky_filter = look == 2 ? RR_SKY_FILTER_CRISP : RR_SKY_FILTER_SMOOTH;
                    draw_distance = look == 2 ? RR_DRAW_VERY_HIGH : RR_DRAW_NORMAL;
                    click(find_row(look_rows[look]));
                    CHECK(shown_count == look_counts[look]);
                    for (int i = 1; i < shown_count; ++i) {
                        CHECK(shown[i].bEnabled && *rr95_display_menu_text(shown[i].dwHelpId));
                        RECT rect = {25, 0, shown[i].nW, 0};
                        DRAWTEXTPARAMS params = g_DialogTextParams;
                        int height = DrawTextExA(dc, rr95_display_menu_text(shown[i].dwCtrlId), -1, &rect,
                            DT_WORDBREAK | DT_EXPANDTABS | DT_TABSTOP | DT_NOPREFIX | DT_CALCRECT, &params);
                        CHECK(rect.right <= shown[i].nW && height + 2 <= shown[i].nH);
                    }
                    click(&shown[0]);
                }
                sky_filter = RR_SKY_FILTER_SMOOTH;
                draw_distance = RR_DRAW_NORMAL;
            } else if (page == 1) {
                RRRevAtStart before = rev_choice;
                click(find_row(0x7b000010u));
                CHECK(shown_count == 4 && focus_index == (int)before + 1 && !shown[0].bEnabled);
                CHECK(*rr95_display_menu_text(0x7b000011u));
                for (int i = 1; i < shown_count; ++i) {
                    CHECK(shown[i].bEnabled && shown[i].dwCtrlId == 0x7b000011u + (uint32_t)i);
                    RECT rect = {25, 0, shown[i].nW, 0};
                    DRAWTEXTPARAMS params = g_DialogTextParams;
                    int height = DrawTextExA(dc, rr95_display_menu_text(shown[i].dwCtrlId), -1, &rect,
                        DT_WORDBREAK | DT_EXPANDTABS | DT_TABSTOP | DT_NOPREFIX | DT_CALCRECT, &params);
                    CHECK(rect.right <= shown[i].nW && height + 2 <= shown[i].nH);
                }
                CHECK(!strcmp(rr95_display_menu_text(shown[1].dwCtrlId), rr_display_text(RR_TEXT_OFF)));
                CHECK(!strcmp(rr95_display_menu_text(shown[2].dwCtrlId), rr_display_text(RR_TEXT_ON)));
                CHECK(!strcmp(rr95_display_menu_text(shown[3].dwCtrlId), rr95_rev_at_start_text(RR_REV_AT_START_ALL_NAME)));
                click(&shown[0]);
                CHECK(!shown && rev_choice == before);
            } else if (page == 3) {
                for (int showroom = 0; showroom < 2; ++showroom) {
                    click(find_row(showroom ? 0x7200000bu : 0x7200000au));
                    CHECK(shown_count == (showroom ? 4 : 5));
                    for (int i = 1; i < shown_count; ++i) {
                        RECT rect = {25, 0, shown[i].nW, 0};
                        DRAWTEXTPARAMS params = g_DialogTextParams;
                        int height = DrawTextExA(dc, rr95_display_menu_text(shown[i].dwCtrlId), -1, &rect,
                            DT_WORDBREAK | DT_EXPANDTABS | DT_TABSTOP | DT_NOPREFIX | DT_CALCRECT, &params);
                        CHECK(rect.right <= shown[i].nW && height + 2 <= shown[i].nH);
                    }
                    click(&shown[0]);
                }
            }
            category_transition(&controls[counts[page] - 1]);
            CHECK(g_aMenuScreens[MENU_SCREEN_GRAPHICS].nFocus == page);
            check_category_rows(root, 7, dc);
        }
    }
    SelectObject(dc, font);
    DeleteDC(dc);
    DeleteObject(g_pFontItemBold);
    DeleteObject(help_font);
    g_pFontItemBold = previous_font;
    if (*font_path) RemoveFontResourceExA(font_path, FR_PRIVATE, NULL);
    if (*help_path) RemoveFontResourceExA(help_path, FR_PRIVATE, NULL);
    locale[72] = old_race;
    locale[396] = old_biker;
    rr95_display_locale_loaded(0x409, (void *)(uintptr_t)1);
    rr95_display_menu_prepare(MENU_SCREEN_GRAPHICS);
    CHECK(!strcmp(rr95_display_menu_text(RR95_OPTIONS_DONE), "Done"));
    category_transition(find_row(RR95_OPTIONS_DISPLAY));
    CHECK(!strcmp(rr95_display_menu_text(find_row(0x79000000u)->dwCtrlId), "FPS Limit"));
    CHECK(!strcmp(rr95_display_menu_text(RR95_OPTIONS_HIGH_RES_FONT), "High-Res Font"));
    bool old_scaling = integer_scaling;
    widescreen_on = menu_art_on = sharp_on = true;
    click(find_row(RR95_OPTIONS_WIDESCREEN));
    CHECK(shown_count == 3 && focus_index == 2);
    click(&shown[1]);
    CHECK(!shown && !widescreen_on && menu_art_on && sharp_on && integer_scaling == old_scaling);
    click(find_row(RR95_OPTIONS_WIDESCREEN)); click(&shown[2]);
    CHECK(!shown && widescreen_on);
    category_transition(find_row(RR95_OPTIONS_DONE));
    category_transition(find_row(RR95_OPTIONS_AUDIO));
    MenuControl *rev = find_row(0x7b000010u);
    CHECK(rev && !strcmp(rr95_display_menu_text(rev->dwCtrlId), "Rev at Start"));
    if (rev) {
        CHECK(!strcmp(rr95_display_menu_text(rev->dwHelpId),
                      "Hold the gas during the countdown to rev your engine. All: nearby riders rev too."));
        click(rev); CHECK(focus_index == 3 && !strcmp(rr95_display_menu_text(shown[3].dwCtrlId), "All"));
        click(&shown[1]); CHECK(!shown && rev_choice == RR_REV_AT_START_OFF);
        click(rev); CHECK(focus_index == 1);
        fail_rev = true;
        click(&shown[2]); CHECK(shown && rev_choice == RR_REV_AT_START_OFF);
        CHECK(!strcmp(rr95_display_menu_text(rev->dwHelpId), rr_display_text(RR_TEXT_FEATURE_ERROR)));
        click(&shown[2]); CHECK(!shown && rev_choice == RR_REV_AT_START_ON);
        click(rev); click(&shown[3]); CHECK(!shown && rev_choice == RR_REV_AT_START_ALL);
    }
    category_transition(find_row(RR95_OPTIONS_DONE));
    category_transition(find_row(RR95_OPTIONS_DISPLAY));
    click(find_row(RR95_OPTIONS_MENU_ART)); click(&shown[1]);
    CHECK(!shown && !menu_art_on && widescreen_on && sharp_on);
    click(find_row(RR95_OPTIONS_MENU_ART)); click(&shown[2]);
    CHECK(!shown && menu_art_on);
    menu_art_available = false;
    click(find_row(RR95_OPTIONS_MENU_ART));
    CHECK(shown_count == 3 && !shown[2].bEnabled && shown[1].bEnabled);
    click(&shown[2]); CHECK(shown && menu_art_on);
    click(&shown[0]); CHECK(!shown && menu_art_on);
    int heading_redraws = font_heading_redraws;
    click(find_row(RR95_OPTIONS_HIGH_RES_FONT));
    fail_sharp = true;
    click(&shown[1]); CHECK(shown && sharp_on);
    CHECK(strstr(rr95_display_menu_text(find_row(RR95_OPTIONS_HIGH_RES_FONT)->dwHelpId), "Could not save"));
    click(&shown[1]);
    CHECK(!shown && !sharp_on && font_heading_redraws == heading_redraws + 1);
    click(find_row(RR95_OPTIONS_HIGH_RES_FONT)); click(&shown[2]);
    CHECK(!shown && sharp_on && font_heading_redraws == heading_redraws + 2);
    click(find_row(0x70000002u)); click(&shown[2]);
    CHECK(!shown && !integer_scaling && widescreen_on && menu_art_on && sharp_on);
    click(find_row(0x79000000u)); click(&shown[1]);
    CHECK(!shown && frame_choice == 30);
    click(find_row(0x79000000u));
    CHECK(shown && shown_count == 5 && shown[4].dwCtrlId == 0x7c000100u);
    CHECK(!strcmp(rr95_display_menu_text(0x7c000100u), "Vsync: On"));
    fail_vsync = true;
    click(&shown[4]); CHECK(shown && vsync_on);
    CHECK(strstr(rr95_display_menu_text(shown[4].dwHelpId), "Could not save"));
    click(&shown[4]); CHECK(shown && !vsync_on && frame_choice == 30);
    CHECK(!strcmp(rr95_display_menu_text(0x7c000100u), "Vsync: Off"));
    click(&shown[4]); CHECK(shown && vsync_on);
    click(&shown[0]); CHECK(!shown && vsync_on && frame_choice == 30);
    click(find_row(0x79000000u));
    for (int row = 1; row <= 4; ++row)
        CHECK((shown[row].dwFlags & 0xc) == 0xc && rr95_display_menu_help_format(&shown[row]) == 0x4852);
    for (int row = 1; row <= 3; ++row)
        CHECK(!strcmp(rr95_display_menu_text(shown[row].dwHelpId),
                      rr_display_text((RRDisplayText)(RR_TEXT_FRAME_30_HELP + row - 1))));
    CHECK(!strcmp(rr95_display_menu_text(shown[4].dwHelpId), "Wait for the monitor before each frame."));
    MenuControl *previous_focus = g_pFocusedDialogItem;
    g_pFocusedDialogItem = &shown[4];
    click(&shown[4]);
    CHECK(shown && !vsync_on && last_help_label == 0x79000000u);
    CHECK(!strcmp(rr95_display_menu_text(last_help_id), "Wait for the monitor before each frame."));
    g_pFocusedDialogItem = &shown[2];
    click(&shown[4]);
    CHECK(shown && vsync_on && last_help_label == 0x79000000u);
    CHECK(!strcmp(rr95_display_menu_text(last_help_id), rr_display_text(RR_TEXT_FRAME_60_HELP)));
    g_pFocusedDialogItem = previous_focus;
    click(&shown[0]); CHECK(!shown && vsync_on && frame_choice == 30);
    sky_style = RR_SKY_FLAT;
    sky_saturn_ready = true;
    clouds_setting = RR_CLOUDS_MOVING;
    clouds_missing = 0;
    MenuControl *sky = find_row(0x7e000000u);
    CHECK(sky && sky == find_row(RR95_OPTIONS_WIDESCREEN) + 1);
    CHECK(!strcmp(rr95_display_menu_text(sky->dwCtrlId), "Sky And Clouds"));
    CHECK(!strcmp(rr95_display_menu_text(sky->dwHelpId), rr_display_text(RR_TEXT_SKY_HELP)));
    click(sky);
    CHECK(shown_count == 5 && focus_index == 1 && shown[1].dwCtrlId == 0x7e000002u && shown[2].dwCtrlId == 0x7e000004u);
    CHECK(shown[3].dwCtrlId == 0x7e000013u && shown[4].dwCtrlId == 0x7e000006u);
    CHECK(shown[1].bEnabled && shown[2].bEnabled && shown[3].bEnabled && shown[4].bEnabled);
    CHECK(!strcmp(rr95_display_menu_text(shown[1].dwCtrlId), "Sky: Flat"));
    CHECK(!strcmp(rr95_display_menu_text(shown[2].dwCtrlId), "Clouds: Moving"));
    CHECK(!strcmp(rr95_display_menu_text(shown[3].dwCtrlId), "Distance Haze: Off"));
    CHECK(!strcmp(rr95_display_menu_text(shown[4].dwCtrlId), "Done"));
    CHECK(!strcmp(rr95_display_menu_text(shown[3].dwHelpId), rr_display_text(RR_TEXT_HAZE_HELP)));
    CHECK(!strcmp(rr95_display_menu_text(shown[1].dwHelpId), rr_display_text(RR_TEXT_SKY_STYLE_HELP)));
    CHECK(!strcmp(rr95_display_menu_text(shown[2].dwHelpId), rr_display_text(RR_TEXT_CLOUDS_HELP)));
    click(&shown[1]);
    CHECK(shown && sky_style == RR_SKY_SATURN && !strcmp(rr95_display_menu_text(shown[1].dwCtrlId), "Sky: Saturn Gradient"));
    CHECK(rr95_display_menu_key(&shown[1], WM_KEYDOWN, VK_LEFT) && sky_style == RR_SKY_FLAT);
    CHECK(rr95_display_menu_key(&shown[1], WM_KEYDOWN, VK_RIGHT) && sky_style == RR_SKY_SATURN);
    CHECK(!rr95_display_menu_key(&shown[1], WM_KEYDOWN, VK_UP) && sky_style == RR_SKY_SATURN);
    CHECK(!rr95_display_menu_key(&shown[4], WM_KEYDOWN, VK_LEFT) && sky_style == RR_SKY_SATURN);
    haze_setting = RR_DISTANCE_HAZE_OFF;
    click(&shown[3]);
    CHECK(shown && haze_setting == RR_DISTANCE_HAZE_3DO && !strcmp(rr95_display_menu_text(shown[3].dwCtrlId), "Distance Haze: 3DO"));
    CHECK(rr95_display_menu_key(&shown[3], WM_KEYDOWN, VK_LEFT) && haze_setting == RR_DISTANCE_HAZE_OFF);
    CHECK(rr95_display_menu_key(&shown[3], WM_KEYDOWN, VK_RIGHT) && haze_setting == RR_DISTANCE_HAZE_3DO);
    CHECK(!rr95_display_menu_key(&shown[3], WM_KEYDOWN, VK_UP) && haze_setting == RR_DISTANCE_HAZE_3DO);
    fail_look = true;
    click(&shown[3]);
    CHECK(shown && haze_setting == RR_DISTANCE_HAZE_3DO && strstr(rr95_display_menu_text(shown[3].dwHelpId), "Could not save"));
    click(&shown[3]);
    CHECK(haze_setting == RR_DISTANCE_HAZE_OFF && !strstr(rr95_display_menu_text(shown[3].dwHelpId), "Could not save"));
    CHECK(!strcmp(rr95_display_menu_text(shown[3].dwCtrlId), "Distance Haze: Off"));
    click(&shown[2]);
    CHECK(shown && clouds_setting == RR_CLOUDS_3DO && !strcmp(rr95_display_menu_text(shown[2].dwCtrlId), "Clouds: 3DO"));
    click(&shown[2]);
    CHECK(clouds_setting == RR_CLOUDS_ORIGINAL && !strcmp(rr95_display_menu_text(shown[2].dwCtrlId), "Clouds: Original"));
    CHECK(rr95_display_menu_key(&shown[2], WM_KEYDOWN, VK_LEFT) && clouds_setting == RR_CLOUDS_3DO);
    CHECK(rr95_display_menu_key(&shown[2], WM_KEYDOWN, VK_RIGHT) && clouds_setting == RR_CLOUDS_ORIGINAL);
    CHECK(rr95_display_menu_key(&shown[2], WM_KEYDOWN, VK_RIGHT) && clouds_setting == RR_CLOUDS_MOVING);
    fail_look = true;
    click(&shown[2]);
    CHECK(shown && clouds_setting == RR_CLOUDS_MOVING && strstr(rr95_display_menu_text(shown[2].dwHelpId), "Could not save"));
    click(&shown[2]);
    CHECK(clouds_setting == RR_CLOUDS_3DO && !strstr(rr95_display_menu_text(shown[2].dwHelpId), "Could not save"));
    click(&shown[4]);
    CHECK(!shown && sky_style == RR_SKY_SATURN && clouds_setting == RR_CLOUDS_3DO && haze_setting == RR_DISTANCE_HAZE_OFF);
    clouds_missing = 1u << RR_CLOUDS_3DO;
    sky_saturn_ready = false;
    int scans = clouds_scans;
    click(sky);
    CHECK(clouds_scans > scans && shown_count == 5 && focus_index == 1);
    CHECK(!strcmp(rr95_display_menu_text(shown[1].dwCtrlId), "Sky: Flat"));
    CHECK(!strcmp(rr95_display_menu_text(shown[2].dwCtrlId), "Clouds: Moving"));
    CHECK(!strcmp(rr95_display_menu_text(shown[1].dwHelpId), rr_display_text(RR_TEXT_SKY_MISSING)));
    CHECK(!strcmp(rr95_display_menu_text(shown[2].dwHelpId), rr_display_text(RR_TEXT_CLOUDS_MISSING)));
    CHECK(!strcmp(rr95_display_menu_text(sky->dwHelpId), rr_display_text(RR_TEXT_SKY_MISSING)));
    sky_saturn_ready = true;
    CHECK(!strcmp(rr95_display_menu_text(sky->dwHelpId), rr_display_text(RR_TEXT_CLOUDS_MISSING)));
    sky_saturn_ready = false;
    click(&shown[1]);
    CHECK(shown && sky_style == RR_SKY_SATURN && !strcmp(rr95_display_menu_text(shown[1].dwCtrlId), "Sky: Flat"));
    click(&shown[2]);
    CHECK(clouds_setting == RR_CLOUDS_ORIGINAL);
    click(&shown[2]);
    CHECK(clouds_setting == RR_CLOUDS_MOVING);
    CHECK(rr95_display_menu_key(&shown[2], WM_KEYDOWN, VK_LEFT) && clouds_setting == RR_CLOUDS_ORIGINAL);
    click(&shown[0]);
    CHECK(!shown);
    clouds_missing = (1u << RR_CLOUDS_3DO) | (1u << RR_CLOUDS_MOVING);
    click(sky);
    click(&shown[2]);
    CHECK(shown && clouds_setting == RR_CLOUDS_ORIGINAL && !strcmp(rr95_display_menu_text(shown[2].dwCtrlId), "Clouds: Original"));
    click(&shown[0]);
    clouds_missing = 0;
    sky_saturn_ready = true;
    sky_style = RR_SKY_FLAT;
    clouds_setting = RR_CLOUDS_MOVING;
    race_picture = RR_RACE_PICTURE_CRISP;
    MenuControl *picture = find_row(0x7e000008u);
    CHECK(picture && picture == find_row(0x70000002u) + 1);
    full_race_detail = true;
    race_twin = false;
    click(picture);
    CHECK(shown_count == 7 && focus_index == 1);
    CHECK(shown[6].nY + shown[6].nH <= 480);
    CHECK(!strcmp(rr95_display_menu_text(shown[1].dwCtrlId), "Filter: Crisp"));
    CHECK(!strcmp(rr95_display_menu_text(shown[2].dwCtrlId), "Full Race Detail: On"));
    CHECK(!strcmp(rr95_display_menu_text(shown[2].dwHelpId), rr_display_text(RR_TEXT_RACE_DETAIL_HELP)));
    CHECK(!strcmp(rr95_display_menu_text(shown[3].dwCtrlId), "Race Colors: 8-bit color"));
    CHECK(!strcmp(rr95_display_menu_text(shown[3].dwHelpId), rr_display_text(RR_TEXT_RACE_COLORS_HELP)));
    CHECK(!strcmp(rr95_display_menu_text(shown[4].dwCtrlId), "Sky Filter: Smooth"));
    CHECK(!strcmp(rr95_display_menu_text(shown[4].dwHelpId), rr_display_text(RR_TEXT_SKY_FILTER_HELP)));
    CHECK(!strcmp(rr95_display_menu_text(shown[6].dwCtrlId), "Done"));
    CHECK(!strcmp(rr95_display_menu_text(shown[5].dwCtrlId), "Draw Distance: Normal"));
    click(&shown[5]);
    CHECK(shown && !strcmp(rr95_display_menu_text(shown[5].dwCtrlId), "Draw Distance: High"));
    CHECK(rr95_display_menu_key(&shown[5], WM_KEYDOWN, VK_RIGHT));
    CHECK(!strcmp(rr95_display_menu_text(shown[5].dwCtrlId), "Draw Distance: Very High"));
    click(&shown[5]);
    CHECK(draw_distance == RR_DRAW_NORMAL);
    CHECK(rr95_display_menu_key(&shown[5], WM_KEYDOWN, VK_LEFT) && draw_distance == RR_DRAW_VERY_HIGH);
    fail_look = true;
    click(&shown[5]);
    CHECK(draw_distance == RR_DRAW_VERY_HIGH && !strcmp(rr95_display_menu_text(shown[5].dwHelpId), rr_display_text(RR_TEXT_FEATURE_ERROR)));
    click(&shown[5]);
    CHECK(draw_distance == RR_DRAW_NORMAL && !strcmp(rr95_display_menu_text(shown[5].dwHelpId), rr_display_text(RR_TEXT_DRAW_DISTANCE_HELP)));
    CHECK(!strcmp(rr95_display_menu_text(picture->dwHelpId), rr_display_text(RR_TEXT_RACE_PICTURE_MENU_HELP)));
    click(&shown[4]);
    CHECK(shown && sky_filter == RR_SKY_FILTER_CRISP && !race_twin && race_picture == RR_RACE_PICTURE_CRISP);
    CHECK(!strcmp(rr95_display_menu_text(shown[4].dwCtrlId), "Sky Filter: Crisp"));
    CHECK(rr95_display_menu_key(&shown[4], WM_KEYDOWN, VK_LEFT) && sky_filter == RR_SKY_FILTER_SMOOTH);
    CHECK(!strcmp(rr95_display_menu_text(shown[4].dwCtrlId), "Sky Filter: Smooth"));
    fail_look = true;
    CHECK(rr95_display_menu_key(&shown[4], WM_KEYDOWN, VK_RIGHT));
    CHECK(sky_filter == RR_SKY_FILTER_SMOOTH && !strcmp(rr95_display_menu_text(shown[4].dwHelpId), rr_display_text(RR_TEXT_FEATURE_ERROR)));
    CHECK(rr95_display_menu_key(&shown[4], WM_KEYDOWN, VK_RIGHT) && sky_filter == RR_SKY_FILTER_CRISP);
    CHECK(!strcmp(rr95_display_menu_text(shown[4].dwHelpId), rr_display_text(RR_TEXT_SKY_FILTER_HELP)));
    click(&shown[4]);
    CHECK(sky_filter == RR_SKY_FILTER_SMOOTH);
    click(&shown[3]);
    CHECK(shown && race_twin && full_race_detail && race_picture == RR_RACE_PICTURE_CRISP);
    CHECK(!strcmp(rr95_display_menu_text(shown[3].dwCtrlId), "Race Colors: 32-bit color"));
    CHECK(rr95_display_menu_key(&shown[3], WM_KEYDOWN, VK_LEFT));
    CHECK(!race_twin && !strcmp(rr95_display_menu_text(shown[3].dwCtrlId), "Race Colors: 8-bit color"));
    fail_look = true;
    CHECK(rr95_display_menu_key(&shown[3], WM_KEYDOWN, VK_RIGHT));
    CHECK(!race_twin && !strcmp(rr95_display_menu_text(shown[3].dwHelpId), rr_display_text(RR_TEXT_FEATURE_ERROR)));
    CHECK(rr95_display_menu_key(&shown[3], WM_KEYDOWN, VK_RIGHT));
    CHECK(race_twin && !strcmp(rr95_display_menu_text(shown[3].dwHelpId), rr_display_text(RR_TEXT_RACE_COLORS_HELP)));
    click(&shown[3]);
    CHECK(!race_twin);
    click(&shown[2]);
    CHECK(shown && !full_race_detail && race_picture == RR_RACE_PICTURE_CRISP);
    CHECK(!strcmp(rr95_display_menu_text(shown[2].dwCtrlId), "Full Race Detail: Off"));
    CHECK(rr95_display_menu_key(&shown[1], WM_KEYDOWN, VK_RIGHT));
    CHECK(!full_race_detail && race_picture == RR_RACE_PICTURE_SMOOTH);
    CHECK(!strcmp(rr95_display_menu_text(shown[1].dwCtrlId), "Filter: Smooth"));
    click(&shown[6]);
    CHECK(!shown);
    click(picture);
    CHECK(!strcmp(rr95_display_menu_text(shown[2].dwCtrlId), "Full Race Detail: Off"));
    fail_look = true;
    click(&shown[2]);
    CHECK(shown && !full_race_detail && !strcmp(rr95_display_menu_text(shown[2].dwHelpId), rr_display_text(RR_TEXT_FEATURE_ERROR)));
    CHECK(rr95_display_menu_key(&shown[2], WM_KEYDOWN, VK_LEFT));
    CHECK(full_race_detail && !strcmp(rr95_display_menu_text(shown[2].dwHelpId), rr_display_text(RR_TEXT_RACE_DETAIL_HELP)));
    click(&shown[1]);
    CHECK(full_race_detail && race_picture == RR_RACE_PICTURE_CRISP);
    CHECK(!rr95_display_menu_key(&shown[6], WM_KEYDOWN, VK_RIGHT));
    click(&shown[0]);
    CHECK(!shown);
    locale[73] = "Resolution help";
    locale[88] = "320x240 Full screen";
    locale[89] = "640x480 Full screen";
    MenuControl *resolution = find_row(72);
    CHECK(resolution && resolution == &controls[0]);
    g_bHiRes = g_bInset = 0;
    inset_wide_on = false;
    resolution_mode = 0;
    CHECK(!strcmp(rr95_display_menu_text(resolution->dwHelpId), "Resolution help"));
    click(resolution);
    CHECK(shown_count == 8 && focus_index == 1 && !shown[0].bEnabled);
    CHECK(!strcmp(rr95_display_menu_text(shown[5].dwCtrlId), "720x540"));
    CHECK(!strcmp(rr95_display_menu_text(shown[6].dwCtrlId), "960x720"));
    CHECK(!strcmp(rr95_display_menu_text(shown[7].dwCtrlId), "1440x1080"));
    CHECK(shown[6].abNav[3] == 7 && shown[7].abNav[2] == 6 && shown[7].abNav[3] == 1);
    CHECK(shown[1].dwCtrlId == 88 && shown[4].dwCtrlId == 89);
    CHECK(!strcmp(rr95_display_menu_text(shown[2].dwCtrlId), "320x240 Inset Classic"));
    CHECK(!strcmp(rr95_display_menu_text(shown[3].dwCtrlId), "320x240 Inset Wide"));
    CHECK(!strcmp(rr95_display_menu_text(shown[3].dwHelpId), rr_display_text(RR_TEXT_INSET_HELP)));
    for (int i = 1; i < shown_count; ++i) {
        CHECK(shown[i].bEnabled && shown[i].nY >= shown[i - 1].nY + shown[i - 1].nH);
        CHECK(shown[i].nY + shown[i].nH <= 480);
    }
    click(&shown[3]);
    CHECK(!shown && resolution_mode == 2 && g_bInset && !g_bHiRes && inset_wide_on);
    click(resolution);
    CHECK(focus_index == 3);
    fail_inset = true;
    click(&shown[2]);
    CHECK(shown && inset_wide_on && resolution_mode == 2 &&
          strstr(rr95_display_menu_text(shown[2].dwHelpId), "Could not save"));
    click(&shown[2]);
    CHECK(!shown && !inset_wide_on && g_bInset);
    click(resolution);
    CHECK(focus_index == 2);
    click(&shown[4]);
    CHECK(!shown && resolution_mode == 3 && g_bHiRes && !g_bInset && !inset_wide_on);
    click(resolution);
    CHECK(focus_index == 4);
    for (int i = 5; i <= 7; ++i) {
        click(&shown[i]);
        CHECK(!shown && resolution_mode == 3 && g_bHiRes && !g_bInset);
        CHECK(high_resolution == (RRRaceResolution)(i - 4));
        click(resolution);
        CHECK(focus_index == i && shown[i].nY + shown[i].nH <= 480);
        CHECK(shown[i].dwFlags == shown[4].dwFlags && shown[i].dwHelpId == shown[4].dwHelpId);
        CHECK(!strcmp(rr95_display_menu_text(shown[i].dwHelpId), rr_display_text(RR_TEXT_INSET_HELP)));
    }
    fail_look = true;
    click(&shown[4]);
    CHECK(shown && high_resolution == RR_RACE_1080P && strstr(rr95_display_menu_text(shown[4].dwHelpId), "Could not save"));
    click(&shown[4]);
    CHECK(!shown && high_resolution == RR_RACE_480P);
    extended_resolutions = false;
    click(resolution);
    CHECK(shown_count == 5 && focus_index == 4);
    click(&shown[1]);
    extended_resolutions = true;
    CHECK(!shown && resolution_mode == 1 && !g_bHiRes && !g_bInset);
    CHECK(!strcmp(rr95_display_menu_text(resolution->dwHelpId), "Resolution help"));
    click(resolution);
    CHECK(focus_index == 1);
    click(&shown[0]);
    CHECK(!shown && resolution_mode == 1);
    category_transition(find_row(RR95_OPTIONS_DONE));
    category_transition(find_row(RR95_OPTIONS_AUDIO));
    CHECK(!strcmp(rr95_display_menu_text(find_row(0x78000000u)->dwCtrlId), "HQ Music"));
    CHECK(!strcmp(rr95_display_menu_text(find_row(0x7c000000u)->dwCtrlId), "HQ Effects"));
    click(find_row(0x74000000u)); CHECK(shown && shown_count >= 4); click(&shown[0]);
    click(find_row(0x78000000u)); CHECK(shown_count == 3); click(&shown[0]);
    click(find_row(0x7c000000u)); CHECK(shown_count == 3); click(&shown[0]);
    click(find_row(0x7b000000u)); CHECK(shown_count == 3); click(&shown[0]);
    test_siren_popup();
    for (int i = 0; i < g_aMenuScreens[MENU_SCREEN_GRAPHICS].nCount - 1; ++i) {
        const char *label = rr95_display_menu_text(controls[i].dwCtrlId);
        CHECK(!label || !strstr(label, "In Background"));
    }
    category_transition(find_row(RR95_OPTIONS_DONE));
    category_transition(find_row(RR95_OPTIONS_GAMEPLAY));
    click(find_row(0x76000000u)); CHECK(shown); click(&shown[0]);
    click(find_row(0x76000002u)); CHECK(shown_count == 5); click(&shown[0]);
    click(find_row(0x73000000u)); CHECK(shown_count == 4); click(&shown[0]);
    bike_shadows = RR_BIKE_SHADOWS_3DO;
    MenuControl *shadows = find_row(0x7e00000cu);
    CHECK(shadows && shadows == find_row(0x73000000u) + 1);
    click(shadows);
    CHECK(shown_count == 3 && focus_index == 2 && shown[1].dwCtrlId == 0x7e00000eu && shown[2].dwCtrlId == 0x7e00000fu);
    CHECK(!strcmp(rr95_display_menu_text(shown[1].dwCtrlId), "Solid"));
    CHECK(!strcmp(rr95_display_menu_text(shown[2].dwCtrlId), "3DO"));
    CHECK(!strcmp(rr95_display_menu_text(shadows->dwCtrlId), "Bike Shadows"));
    CHECK(!strcmp(rr95_display_menu_text(shadows->dwHelpId),
                  "3DO: see-through shadows that darken the road. Solid is the original."));
    click(&shown[1]);
    CHECK(!shown && bike_shadows == RR_BIKE_SHADOWS_SOLID);
    click(shadows);
    CHECK(focus_index == 1);
    fail_look = true;
    click(&shown[2]);
    CHECK(shown && bike_shadows == RR_BIKE_SHADOWS_SOLID && strstr(rr95_display_menu_text(0x7e00000du), "Could not save"));
    click(&shown[2]);
    CHECK(!shown && bike_shadows == RR_BIKE_SHADOWS_3DO);
    MenuControl *cops = find_row(0x6f000100u);
    CHECK(cops && !strcmp(rr95_display_menu_text(cops->dwCtrlId), "Cops"));
    if (cops) {
        cop_choice = RR_COP_FREQUENCY_NORMAL;
        cop_aggression_choice = RR_COP_AGGRESSION_NORMAL;
        click(cops);
        CHECK(shown_count == 4 && focus_index == 1 && !shown[0].bEnabled);
        CHECK(!strcmp(rr95_display_menu_text(shown[1].dwCtrlId), "Cop Frequency: Normal"));
        CHECK(!strcmp(rr95_display_menu_text(shown[2].dwCtrlId), "Cop Aggression: Normal"));
        CHECK(!strcmp(rr95_display_menu_text(shown[3].dwCtrlId), "Done"));
        for (int row = 1; row < 4; ++row)
            CHECK(rr95_display_menu_help_format(&shown[row]) == 0x4852);
        MenuControl *previous_focus = g_pFocusedDialogItem;
        g_pFocusedDialogItem = &shown[2];
        click(&shown[2]);
        CHECK(!strcmp(rr95_display_menu_text(last_help_id), "How hard cops chase and fight you."));
        click(&shown[2]); click(&shown[2]);
        g_pFocusedDialogItem = &shown[1];
        click(&shown[1]); click(&shown[1]); click(&shown[1]); click(&shown[1]);
        CHECK(!strcmp(rr95_display_menu_text(last_help_id), "How often a cop comes after you."));
        g_pFocusedDialogItem = previous_focus;
        CHECK(cop_choice == RR_COP_FREQUENCY_NORMAL && cop_aggression_choice == RR_COP_AGGRESSION_NORMAL);
        click(&shown[1]); CHECK(shown && cop_choice == RR_COP_FREQUENCY_MORE);
        click(&shown[1]); CHECK(shown && cop_choice == RR_COP_FREQUENCY_LOTS);
        click(&shown[1]); CHECK(shown && cop_choice == RR_COP_FREQUENCY_OFF);
        CHECK(!strcmp(rr95_display_menu_text(shown[1].dwCtrlId), "Cop Frequency: Off"));
        click(&shown[1]); CHECK(shown && cop_choice == RR_COP_FREQUENCY_NORMAL);
        fail_cops = true;
        click(&shown[1]); CHECK(shown && cop_choice == RR_COP_FREQUENCY_NORMAL);
        CHECK(!strcmp(rr95_display_menu_text(shown[1].dwHelpId), "Could not save this choice."));
        click(&shown[2]); CHECK(shown && cop_aggression_choice == RR_COP_AGGRESSION_MEAN);
        CHECK(!strcmp(rr95_display_menu_text(shown[2].dwCtrlId), "Cop Aggression: Mean"));
        click(&shown[2]); CHECK(shown && cop_aggression_choice == RR_COP_AGGRESSION_CALM);
        fail_cop_aggression = true;
        click(&shown[2]); CHECK(shown && cop_aggression_choice == RR_COP_AGGRESSION_CALM);
        click(&shown[2]); CHECK(shown && cop_aggression_choice == RR_COP_AGGRESSION_NORMAL);
        click(&shown[3]); CHECK(!shown && cop_choice == RR_COP_FREQUENCY_NORMAL);
        CHECK(!strcmp(rr95_display_menu_text(cops->dwHelpId), "How often cops show up and how hard they chase you."));
    }
    CHECK(find_row(0x73000100u) == find_row(0x7e00000cu) + 1);
    CHECK(!strcmp(rr95_display_menu_text(find_row(0x73000100u)->dwCtrlId), "Custom Rider: On"));
    CHECK(!strcmp(rr95_display_menu_text(find_row(0x73000100u)->dwHelpId), "Paint your own rider"));
    click(find_row(0x73000100u)); CHECK(rider_runs == 1 && !shown);
    rider_available = false;
    MenuControl *fights = find_row(0x6d000000u);
    CHECK(fights && !strcmp(rr95_display_menu_text(fights->dwCtrlId), "Rider Aggression"));
    const RRRiderAggression chosen[] = {RR_RIDER_AGGRESSION_NONE, RR_RIDER_AGGRESSION_CALM, RR_RIDER_AGGRESSION_NORMAL,
                                        RR_RIDER_AGGRESSION_MEAN};
    const int aggression_rows[] = {2, 3, 4, 1};
    for (int pick = 4; fights && pick >= 1; --pick) {
        click(fights);
        CHECK(shown_count == 5 && focus_index == aggression_rows[aggression_choice] && !shown[0].bEnabled);
        CHECK(!strcmp(rr95_display_menu_text(shown[1].dwCtrlId), "None"));
        CHECK(!strcmp(rr95_display_menu_text(shown[2].dwCtrlId), "Calm"));
        CHECK(!strcmp(rr95_display_menu_text(shown[3].dwCtrlId), "Normal"));
        CHECK(!strcmp(rr95_display_menu_text(shown[4].dwCtrlId), "Mean"));
        click(&shown[pick]);
        CHECK(!shown && aggression_choice == chosen[pick - 1]);
    }
    if (fights) {
        click(fights);
        click(&shown[3]);
        CHECK(!shown && aggression_choice == RR_RIDER_AGGRESSION_NORMAL);
        click(fights);
        fail_aggression = true;
        click(&shown[4]);
        CHECK(shown && aggression_choice == RR_RIDER_AGGRESSION_NORMAL);
        CHECK(!strcmp(rr95_display_menu_text(fights->dwHelpId), "Could not save this choice."));
        click(&shown[0]);
        CHECK(!shown && aggression_choice == RR_RIDER_AGGRESSION_NORMAL);
        CHECK(!strcmp(rr95_display_menu_text(fights->dwHelpId), "How readily computer riders pick fights."));
    }
    CHECK(!strcmp(rr95_display_menu_text(0x7f000000u), "Course Map"));
    course_map = RR95_MAP_OFF;
    click(find_row(0x7f000000u)); CHECK(shown_count == 4 && focus_index == 1 && !shown[0].bEnabled);
    CHECK(!strcmp(rr95_display_menu_text(shown[1].dwCtrlId), "Off"));
    CHECK(!strcmp(rr95_display_menu_text(shown[2].dwCtrlId), "This Race"));
    CHECK(!strcmp(rr95_display_menu_text(shown[3].dwCtrlId), "Whole Course"));
    CHECK(!strcmp(rr95_display_menu_text(shown[2].dwHelpId), "Only this race's route, from the start to the finish."));
    CHECK(!strcmp(rr95_display_menu_text(shown[3].dwHelpId), "The whole course, with this race's route lit."));
    click(&shown[2]); CHECK(!shown && course_map == RR95_MAP_RACE);
    click(find_row(0x7f000000u)); CHECK(shown_count == 4 && focus_index == 2);
    click(&shown[3]); CHECK(!shown && course_map == RR95_MAP_WHOLE);
    click(find_row(0x7f000000u)); CHECK(shown_count == 4 && focus_index == 3);
    fail_course_map = true;
    click(&shown[1]); CHECK(shown && course_map == RR95_MAP_WHOLE);
    CHECK(!strcmp(rr95_display_menu_text(shown[3].dwHelpId), rr_display_text(RR_TEXT_FEATURE_ERROR)));
    click(&shown[1]); CHECK(!shown && course_map == RR95_MAP_OFF);
    CHECK(!strcmp(rr95_display_menu_text(0x7f000100u), "Odometer"));
    odometer_remaining = false;
    click(find_row(0x7f000100u)); CHECK(shown_count == 3 && focus_index == 1);
    CHECK(!strcmp(rr95_display_menu_text(shown[1].dwCtrlId), "Distance Ridden"));
    CHECK(!strcmp(rr95_display_menu_text(shown[2].dwCtrlId), "Distance Remaining"));
    fail_feature = true;
    click(&shown[2]); CHECK(shown && !odometer_remaining);
    click(&shown[2]); CHECK(!shown && odometer_remaining);
    click(find_row(0x7f000100u)); CHECK(shown_count == 3 && focus_index == 2);
    click(&shown[1]); CHECK(!shown && !odometer_remaining);
    CHECK(!strcmp(rr95_display_menu_text(0x7f000001u), rr_display_text(RR_TEXT_COURSE_MAP_HELP)));
    MenuControl *background = find_row(0x75000004u);
    CHECK(background && background == find_row(0x7f000000u) + 2 && background[1].dwCtrlId == RR95_OPTIONS_DONE);
    click(background); CHECK(shown_count == 3); click(&shown[0]);
    CHECK(!strcmp(rr95_display_menu_text(background->dwCtrlId), "Game In Background"));
    CHECK(!strcmp(rr95_display_menu_text(background->dwHelpId), rr_display_text(RR_TEXT_BACKGROUND_GAME_HELP)));
    int background_rows = 0;
    for (int i = 0; i < g_aMenuScreens[MENU_SCREEN_GRAPHICS].nCount - 1; ++i) {
        const char *label = rr95_display_menu_text(controls[i].dwCtrlId);
        if (label && strstr(label, "In Background")) ++background_rows;
    }
    CHECK(background_rows == 1);
    category_transition(find_row(RR95_OPTIONS_DONE));
    category_transition(find_row(RR95_OPTIONS_VIDEOS));
    videos_choice = 1;
    showroom_choice = 0;
    for (int choice = 0; choice < 4; ++choice) {
        videos_choice = choice;
        click(find_row(0x7200000au));
        CHECK(shown_count == 5 && focus_index == choice + 1);
        for (int i = 1; i < shown_count; ++i) {
            CHECK(shown[i].dwCtrlId == 0x72000001u + i && shown[i].nNextScreen == i);
            CHECK(rr95_display_menu_help_format(&shown[i]) == 0x4850);
        }
        CHECK(!rr95_display_menu_key(&shown[1], WM_KEYDOWN, VK_RIGHT));
        CHECK(!rr95_display_menu_mouse(&shown[1], WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(200, 20)));
        CHECK(videos_choice == choice && showroom_choice == 0);
        click(&shown[0]); CHECK(!shown && videos_choice == choice);
    }
    videos_choice = 1;
    click(find_row(0x7200000au));
    fail_videos = true;
    click(&shown[3]); CHECK(shown && videos_choice == 1 && showroom_choice == 0);
    CHECK(strstr(rr95_display_menu_text(find_row(0x7200000au)->dwHelpId), "Could not save"));
    click(&shown[3]); CHECK(!shown && videos_choice == 2 && showroom_choice == 0);
    for (int choice = 0; choice < 3; ++choice) {
        showroom_choice = choice;
        click(find_row(0x7200000bu));
        CHECK(shown_count == 4 && focus_index == choice + 1);
        for (int i = 1; i < shown_count; ++i)
            CHECK(shown[i].dwCtrlId == 0x7200000du + i && shown[i].nNextScreen == i);
        CHECK(!rr95_display_menu_key(&shown[1], WM_KEYDOWN, VK_RIGHT));
        click(&shown[0]); CHECK(!shown && showroom_choice == choice && videos_choice == 2);
    }
    showroom_choice = 0;
    click(find_row(0x7200000bu));
    fail_showroom = true;
    click(&shown[2]); CHECK(shown && showroom_choice == 0 && videos_choice == 2);
    CHECK(strstr(rr95_display_menu_text(find_row(0x7200000bu)->dwHelpId), "Could not save"));
    click(&shown[2]); CHECK(!shown && showroom_choice == 1 && videos_choice == 2);
    click(find_row(0x7200000bu)); click(&shown[3]);
    CHECK(!shown && showroom_choice == 2 && videos_choice == 2);
    showroom_missing = 6;
    click(find_row(0x7200000bu));
    CHECK(shown_count == 4 && shown[1].dwCtrlId == 0x7200000eu && focus_index == 1);
    CHECK(shown[1].bEnabled && !shown[2].bEnabled && !shown[3].bEnabled);
    click(&shown[2]); CHECK(shown && showroom_choice == 2);
    click(&shown[3]); CHECK(shown && showroom_choice == 2);
    click(&shown[0]); CHECK(!shown && showroom_choice == 2);
    showroom_missing = 7;
    click(find_row(0x7200000bu));
    CHECK(shown_count == 5 && focus_index == 4 && shown[4].dwCtrlId == RR95_OPTIONS_DONE);
    for (int i = 1; i <= 3; ++i) CHECK(!shown[i].bEnabled && shown[i].dwCtrlId == 0x7200000du + i);
    click(&shown[1]); CHECK(shown && showroom_choice == 2);
    click(&shown[4]); CHECK(!shown && showroom_choice == 2);
    showroom_missing = 0;
    videos_missing = 7;
    click(find_row(0x7200000au));
    CHECK(shown_count == 5 && shown[1].dwCtrlId == 0x72000002u && focus_index == 1);
    CHECK(shown[1].bEnabled && !shown[2].bEnabled && !shown[3].bEnabled && !shown[4].bEnabled);
    click(&shown[3]); CHECK(shown && videos_choice == 2);
    click(&shown[0]); CHECK(!shown && videos_choice == 2);
    click(find_row(0x7200000au)); click(&shown[1]); CHECK(!shown && videos_choice == 0);
    videos_missing = 0;
    click(find_row(0x7200000au));
    videos_missing = 2;
    click(&shown[3]); CHECK(shown && videos_choice == 0);
    videos_missing = 0;
    click(&shown[3]); CHECK(!shown && videos_choice == 2 && showroom_choice == 2);
    click(find_row(0x75000002u)); CHECK(shown_count == 3); click(&shown[0]);
    category_transition(find_row(RR95_OPTIONS_DONE));
    CHECK(g_aMenuScreens[MENU_SCREEN_GRAPHICS].nCount == 8 && find_row(0x71000000u));
    CHECK(!strcmp(rr95_display_menu_text(find_row(0x71000000u)->dwCtrlId), "Language & Units"));
    click(find_row(0x71000000u)); CHECK(shown_count == 12); click(&shown[9]);
    opponents_on = bike_available = false;
    category_transition(find_row(RR95_OPTIONS_GAMEPLAY));
    CHECK(g_aMenuScreens[MENU_SCREEN_GRAPHICS].nCount == 8 && controls[0].dwCtrlId == 0x7e00000cu &&
          controls[1].dwCtrlId == 0x6f000100u && controls[2].dwCtrlId == 0x6d000000u &&
          controls[3].dwCtrlId == 0x7f000000u && controls[4].dwCtrlId == 0x7f000100u &&
          controls[5].dwCtrlId == 0x75000004u && controls[6].dwCtrlId == RR95_OPTIONS_DONE);
    category_transition(&controls[6]);
    category_transition(find_row(RR95_OPTIONS_DISPLAY));
    rr95_display_menu_prepare(MENU_SCREEN_RESTROOM);
    rr95_display_menu_prepare(MENU_SCREEN_GRAPHICS);
    CHECK(controls[0].dwCtrlId == RR95_OPTIONS_DISPLAY);
    CHECK(!memcmp(original, g_graphicsControls, sizeof original));
    CHECK(controls[0].dwCtrlId == RR95_OPTIONS_DISPLAY && find_row(0x71000000u));
    puts("Four options categories, standalone Language & Units, Done navigation, independent display/video settings and six-language layouts checked.");
}

int main(int argc, char **argv)
{
    const char *path = argc > 1 ? argv[1] : "display-menu-test.ini";
    const uint32_t languages[] = {0x409, 0x407, 0x40c, 0x410, 0x40a, 0x40b};
    for (unsigned i = 0; i < sizeof languages / sizeof languages[0]; ++i) {
        CHECK(rr95_display_locale_loaded(languages[i], (void *)(uintptr_t)1) == (void *)(uintptr_t)1);
        for (int text = 0; text < RR_DISPLAY_TEXT_COUNT; ++text) {
            CHECK(*rr_display_text((RRDisplayText)text));
            CHECK(strlen(rr_display_text((RRDisplayText)text)) < 512);
        }
        CHECK(!strcmp(rr_display_text(RR_TEXT_WIDTH) + strlen(rr_display_text(RR_TEXT_WIDTH)) - 2, "%u"));
        if (i) CHECK(strcmp(rr_display_text(RR_TEXT_WINDOW), "Window") != 0);
        CHECK(strpbrk(rr_display_text(RR_TEXT_FRAME_LIMIT), "0123456789%:") == NULL);
        CHECK(strpbrk(rr_display_text(RR_TEXT_OPPONENTS), "0123456789%:") == NULL);
        CHECK(strpbrk(rr_display_text(RR_TEXT_START), "0123456789%:") == NULL);
        for (int text = RR_TEXT_FRAME_LIMIT; text <= RR_TEXT_FRAME_LIMIT_ERROR; ++text) {
            CHECK(strstr(rr_display_text((RRDisplayText)text), "Hz") == NULL);
            CHECK(strstr(rr_display_text((RRDisplayText)text), "Network") == NULL);
        }
    }
    rr95_display_locale_loaded(0x407, (void *)(uintptr_t)1);
    CHECK(!strcmp(rr_display_text(RR_TEXT_WINDOW), "Fenster"));
    CHECK(rr95_display_locale_loaded(0x409, NULL) == NULL);
    CHECK(!strcmp(rr_display_text(RR_TEXT_WINDOW), "Fenster"));
    rr95_display_locale_loaded(0x409, (void *)(uintptr_t)1);
    CHECK(!strcmp(rr_display_text(RR_TEXT_WINDOW), "Window"));
    remove(path);
    CHECK(rr_settings_open(path, &g_shim.settings) == RR_OK);
    rr_display_defaults(&g_shim.display);
    g_shim.display.window.fullscreen = false;
    actual = g_shim.display.window;
    g_shim.platform_api = &platform_api;
    g_shim.renderer_api = &renderer_api;
    g_shim.window = (RRWindow *)(uintptr_t)1;
    g_shim.renderer = (RRRenderer *)(uintptr_t)1;
    for (int i = 0; i < 8; ++i) {
        g_graphicsControls[i].nW = 180;
        g_graphicsControls[i].nH = 48;
        g_graphicsControls[i].nY = 134 + i * 48;
    }
    g_graphicsControls[0].dwCtrlId = 72;
    g_graphicsControls[0].dwHelpId = 73;
    g_graphicsControls[0].dwFlags = 0xc;
    g_graphicsControls[0].dwDrawFlags = 0x4852;
    g_graphicsControls[0].bEnabled = true;
    g_graphicsControls[1].dwCtrlId = 396;
    g_graphicsControls[3].dwCtrlId = 431;
    g_graphicsControls[3].dwHelpId = 432;
    g_graphicsControls[3].dwFlags = 0xc;
    g_graphicsControls[3].dwDrawFlags = 0x4852;
    g_graphicsControls[6].dwCtrlId = 86;
    g_graphicsControls[6].dwFlags = 0x800c;
    g_graphicsControls[6].dwDrawFlags = 0x4852;
    g_graphicsControls[6].bEnabled = true;
    g_graphicsControls[6].nNextScreen = MENU_SCREEN_RESTROOM;
    rr95_display_menu_prepare(MENU_SCREEN_GRAPHICS);
    controls = g_aMenuScreens[MENU_SCREEN_GRAPHICS].pControls;
    CHECK(g_aMenuScreens[MENU_SCREEN_GRAPHICS].nCount == 8 && controls != g_graphicsControls);
    CHECK(controls[6].dwCtrlId == RR95_OPTIONS_DONE && controls[6].nNextScreen == MENU_SCREEN_RESTROOM);
    for (int i = 0; i < 7; ++i) {
        CHECK(controls[i].nY + controls[i].nH <= 480);
        CHECK(controls[i].abNav[2] < 7 && controls[i].abNav[3] < 7);
        CHECK(controls[controls[i].abNav[3]].abNav[2] == i);
        if (i) CHECK(controls[i].nY >= controls[i - 1].nY + controls[i - 1].nH);
    }
    CHECK(controls[0].dwCtrlId == RR95_OPTIONS_DISPLAY && controls[3].dwCtrlId == RR95_OPTIONS_VIDEOS);
    CHECK(!strcmp(rr95_display_menu_text(0), "Native label"));
    CHECK(!strcmp(rr95_display_menu_text(find_row(0x71000000u)->dwCtrlId), "Language & Units"));
    test_bike_colors();
    test_translated_layout();
    test_videos();
    click(find_row(0x71000000u));
    CHECK(shown_count == 12 && focus_index == 2);
    CHECK(!strcmp(rr95_display_menu_text(shown[1].dwCtrlId), "<"));
    CHECK(!strcmp(rr95_display_menu_text(shown[2].dwCtrlId), "Automatic"));
    CHECK(!strcmp(rr95_display_menu_text(shown[3].dwCtrlId), ">"));
    int lookups = language_lookups;
    click(&shown[3]); click(&shown[3]);
    CHECK(!strcmp(rr95_display_menu_text(shown[2].dwCtrlId), "Deutsch"));
    CHECK(rr95_display_menu_key(&shown[2], WM_KEYDOWN, VK_RIGHT));
    CHECK(!strcmp(rr95_display_menu_text(shown[2].dwCtrlId), "Italiano"));
    CHECK(!rr95_display_menu_key(&shown[2], WM_KEYUP, VK_RIGHT));
    CHECK(!rr95_display_menu_key(&shown[8], WM_KEYDOWN, VK_RIGHT));
    g_nDialogCursorDepth = 1;
    CHECK(!rr95_display_menu_key(&shown[2], WM_KEYDOWN, VK_RIGHT));
    g_nDialogCursorDepth = 0;
    for (int i = 0; i < 3; ++i) CHECK(rr95_display_menu_key(&shown[2], WM_KEYDOWN, VK_RIGHT));
    CHECK(!strcmp(rr95_display_menu_text(shown[2].dwCtrlId), "Automatic"));
    click(&shown[1]);
    CHECK(!strcmp(rr95_display_menu_text(shown[2].dwCtrlId), "Suomi"));
    click(&shown[2]);
    CHECK(shown && language_choice == RR_LANGUAGE_AUTO && language_redraws == 0);
    CHECK(language_lookups == lookups);
    click(&shown[9]);
    CHECK(!shown && language_choice == RR_LANGUAGE_AUTO && language_redraws == 0);
    click(find_row(0x71000000u));
    click(&shown[3]); click(&shown[3]); click(&shown[8]);
    CHECK(!shown && language_choice == RR_LANGUAGE_GERMAN && language_redraws == 1);
    click(find_row(0x71000000u));
    CHECK(focus_index == 2 && !strcmp(rr95_display_menu_text(shown[2].dwCtrlId), "Deutsch"));
    click(&shown[3]); click(&shown[9]);
    CHECK(language_choice == RR_LANGUAGE_GERMAN && language_redraws == 1);
    click(find_row(0x71000000u)); click(&shown[1]);
    fail_language = true; click(&shown[8]);
    CHECK(shown && language_redraws == 1 && language_choice == RR_LANGUAGE_GERMAN);
    CHECK(strstr(rr95_display_menu_text(find_row(0x71000000u)->dwHelpId), "Could not load") != NULL);
    click(&shown[1]);
    CHECK(strstr(rr95_display_menu_text(find_row(0x71000000u)->dwHelpId), "Could not load") == NULL);
    click(&shown[8]);
    CHECK(!shown && language_choice == RR_LANGUAGE_AUTO && language_redraws == 2);
    language_mask = 1;
    click(find_row(0x71000000u));
    CHECK(!shown[1].bEnabled && !shown[3].bEnabled && shown[2].bEnabled);
    CHECK(rr95_display_menu_key(&shown[2], WM_KEYDOWN, VK_RIGHT));
    CHECK(!strcmp(rr95_display_menu_text(shown[2].dwCtrlId), "Automatic"));
    click(&shown[9]);
    language_mask = (1u << RR_LANGUAGE_COUNT) - 1;
    language_choice = RR_LANGUAGE_FRENCH;
    click(find_row(0x71000000u));
    CHECK(!strcmp(rr95_display_menu_text(shown[2].dwCtrlId), "Automatic"));
    click(&shown[9]);
    CHECK(language_choice == RR_LANGUAGE_FRENCH);
    language_choice = RR_LANGUAGE_AUTO;
    test_units_selector();
    help_draws = 0;

    click(find_row(0x70000001u));
    CHECK(shown && shown_count == 5);
    click(&shown[3]); /* Select the second monitor while still windowed. */
    CHECK(!actual.fullscreen && actual.monitor == 2 && actual.width == 1280 && actual.height == 960);
    int initial_redraws = redraws;
    click(&controls[2]);
    CHECK(shown_count == 6 && focus_index == 1);
    CHECK(unfocused_size_draws >= 2);
    CHECK(help_draws == 0); /* Opening/hovering popup rows must preserve the parent help. */
    click(&shown[2]); enter("1000", true);
    click(&shown[3]); enter("700", true);
    click(&shown[5]);
    CHECK(!shown && actual.width == 1280 && actual.height == 960 && redraws == initial_redraws);
    click(&controls[2]);
    click(&shown[2]); enter("1000", true);
    click(&shown[3]); enter("700", true);
    click(&shown[4]);
    CHECK(!shown && actual.width == 1000 && actual.height == 700 && redraws == initial_redraws + 1);
    click(&controls[2]);
    click(&shown[2]); enter("abc", true);
    click(&shown[4]);
    CHECK(shown && actual.width == 1000);
    CHECK(strstr(rr95_display_menu_text(controls[2].dwHelpId), "must be a number") != NULL);
    click(&shown[2]); enter("640", false);
    click(&shown[5]);
    CHECK(actual.width == 1000);

    click(&controls[2]);
    click(&shown[1]);
    CHECK(!shown[2].bEnabled && !shown[3].bEnabled);
    click(&shown[4]);
    CHECK(actual.fullscreen && controls[4].bEnabled);
    click(find_row(0x70000001u));
    CHECK(shown_count <= 6);
    CHECK(strstr(rr95_display_menu_text(shown[1].dwCtrlId), "Automatic") != NULL);
    click(&shown[shown_count - 1]);
    CHECK(strstr(rr95_display_menu_text(shown[2].dwCtrlId), "3:") != NULL);
    click(&shown[2]);
    CHECK(!shown && actual.monitor == 3 && actual.fullscreen);
    click(find_row(0x70000002u));
    CHECK(shown_count == 3);
    CHECK(!strcmp(rr95_display_menu_text(shown[1].dwCtrlId), "Integer (Whole Pixels)"));
    CHECK(!strcmp(rr95_display_menu_text(shown[2].dwCtrlId), "Fit To Window"));
    click(&shown[2]);
    CHECK(!integer_scaling && !g_shim.display.integer_scaling);
    click(&controls[2]);
    click(&shown[1]); click(&shown[4]);
    CHECK(!actual.fullscreen && actual.width == 1000 && actual.height == 700);
    CHECK(controls[4].bEnabled);

    monitors = 2;
    maximized = true;
    click(find_row(0x70000001u));
    CHECK(shown_count == 4);
    CHECK(strstr(rr95_display_menu_text(shown[2].dwCtrlId), "1:") != NULL);
    CHECK(strstr(rr95_display_menu_text(shown[3].dwCtrlId), "2:") != NULL);
    click(&shown[3]);
    CHECK(actual.monitor == 2 && !actual.fullscreen && maximized);
    CHECK(actual.width == 1000 && actual.height == 700);
    int changes = window_changes;
    CHECK(rr95_select_monitor(2));
    CHECK(window_changes == changes && maximized);
    CHECK(rr95_select_scaling(true));
    CHECK(window_changes == changes && maximized);
    CHECK(rr95_select_scaling(false));
    CHECK(window_changes == changes && maximized);
    monitors = 7;
    click(find_row(0x70000001u));
    for (int page = 0; page < 4; ++page) click(&shown[shown_count - 1]);
    CHECK(strstr(rr95_display_menu_text(shown[2].dwCtrlId), "1:") != NULL);
    click(&shown[0]);
    monitors = 20;
    RRDisplaySettings resized = g_shim.display;
    resized.window.width = 1200;
    resized.window.height = 800;
    CHECK(rr95_apply_display(&resized));
    CHECK(!maximized && actual.width == 1200 && actual.height == 800);
    resized.window.width = 1000;
    resized.window.height = 700;
    CHECK(rr95_apply_display(&resized));

    RRDisplaySettings candidate = g_shim.display;
    candidate.window.width = 1600;
    fail_window = true;
    CHECK(!rr95_apply_display(&candidate));
    CHECK(actual.width == 1000 && g_shim.display.window.width == 1000);
    fail_scaling = true;
    maximized = true;
    CHECK(!rr95_apply_display(&candidate));
    CHECK(actual.width == 1000 && !integer_scaling && maximized);
    RRDisplaySettings before_failure;
    CHECK(rr_display_load(g_shim.settings, &before_failure) == RR_OK);
    g_shim.display.window.width = actual.width = 1100; /* A session-only launch override. */
    fail_window = true;
    CHECK(!rr95_apply_display(&candidate));
    RRDisplaySettings after_failure;
    CHECK(rr_display_load(g_shim.settings, &after_failure) == RR_OK);
    CHECK(after_failure.window.width == before_failure.window.width);
    CHECK(actual.width == 1100);
    g_shim.display.window.width = actual.width = 1000;
    HANDLE locked = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    CHECK(locked != INVALID_HANDLE_VALUE);
    if (locked != INVALID_HANDLE_VALUE) {
        candidate.window.width = 1600;
        CHECK(!rr95_apply_display(&candidate));
        CHECK(actual.width == 1000);
        CHECK(rr_display_load(g_shim.settings, &after_failure) == RR_OK);
        CHECK(after_failure.window.width == before_failure.window.width);
        CloseHandle(locked);
    }
    candidate.window.fullscreen = true;
    candidate.window.monitor = 200;
    CHECK(rr95_apply_display(&candidate));
    CHECK(g_shim.display.window.monitor == 0 && actual.fullscreen);
    RRDisplaySettings saved;
    CHECK(rr_display_load(g_shim.settings, &saved) == RR_OK);
    CHECK(saved.window.width == 1600 && saved.window.fullscreen && saved.window.monitor == 2);
    test_hotkey(path);
    test_saved_choices_only();
    test_missing_monitor();
    rr95_display_menu_prepare(MENU_SCREEN_GRAPHICS);
    bike_available = true;
    rr95_display_menu_prepare(MENU_SCREEN_GRAPHICS);
    controls = g_aMenuScreens[MENU_SCREEN_GRAPHICS].pControls;
    CHECK(controls != g_graphicsControls);
    CHECK(find_row(0x73000000u) != NULL);
    for (int i = 0; i < g_aMenuScreens[MENU_SCREEN_GRAPHICS].nCount - 1; ++i)
        CHECK(controls[i].nY + controls[i].nH <= 480);
    click(find_row(0x73000000u));
    click(&shown[3]);
    CHECK(!shown && bike_choice == RR_BIKE_COLORS_SATURN);
    bike_available = false;
    rr95_display_menu_prepare(MENU_SCREEN_GRAPHICS);
    CHECK(g_aMenuScreens[MENU_SCREEN_GRAPHICS].pControls != g_graphicsControls);
    CHECK(find_row(0x73000000u) == NULL);
    CHECK(g_graphicsControls[0].dwCtrlId == 72 && g_graphicsControls[6].dwCtrlId == 86);
    test_hq_popup();
    test_effects_popup();
    test_engine_popup();
    test_feature_popups();
    test_music_popup();
    test_opponents();
    test_sound_mix();
    test_sound_mix_columns();
    test_label_capitalization();
    test_frame_limit_popup();
    test_window_stepping();
    test_ini_only_grudge();
    test_fixed_help_text(argc > 2 ? argv[2] : NULL);
    test_language_popup_text_fit(argc > 2 ? argv[2] : NULL);
    test_options_categories(argc > 2 ? argv[2] : NULL);
    CHECK(rr_settings_close(g_shim.settings) == RR_OK);
    remove(path);
    puts("Display menu drafts, input, monitor paging, persistence and rollback checked.");
    return failures ? 1 : 0;
}
