#include "../src/shim/shim.h"
#include "../src/features/achievements_runtime.h"
#include "../src/platform/sdl3/platform_sdl3.h"
#include "../src/app/display_strings.h"
#include "../src/compat/display_menu_bridge.h"
#include "../src/features/language.h"
#include "../src/features/siren_3do.h"
#include "../src/features/bike_colors.h"
#include "../src/features/cop_frequency.h"
#include "../src/features/cop_aggression.h"
#include "../src/features/rider_aggression.h"
#include "../src/features/rev_at_start.h"
#include "../src/features/rider_colors.h"
#include "../src/features/menu_navigation.h"
#include "../src/features/options_categories.h"
#include "../src/settings/feature_flags.h"
#include "MENUINPUT.H"
#include "SCREENSTATE.H"
#include "GRAPHICSUI.H"
#include "UIRENDER.H"
#include "RESULT.H"
#include "FRONTEND.H"
#include "CHATSTATE.H"

#include "ps1_controls_stubs.h"
#include "frame_limit_menu_stubs.h"
#include "display_look_menu_stubs.h"
#include "../src/features/gamepad_glyphs.h"
#include "../src/shim/pad_map.h"
#include "INPUT.H"
#include "../src/features/sharp_text.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

ShimState g_shim;
BYTE g_aControlBindings[40], g_abControlByVk[256], g_aKeyboardDefaultBindings[RR_CONTROL_BYTES];
MenuControl g_inputControls[CONTROL_CONFIG_COUNT];
void rr95_sharp_text_glyph(void *dc, const RRRect *rect, uint32_t glyph, uint32_t color, RRMenuGlyphPainter painter)
{ (void)dc; (void)rect; (void)glyph; (void)color; (void)painter; }
void rr95_sharp_text_image(void *dc, const RRRect *rect, const uint32_t *pixels, uint32_t width, uint32_t height)
{ (void)dc; (void)rect; (void)pixels; (void)width; (void)height; }
void DetectJoystick(void) {}
void __fastcall SetScreenDirty(BYTE flags) { (void)flags; }
MenuControl g_graphicsControls[8], g_restroomControls[13];
static bool skip_intro, background_game;
static bool hq_music, hq_available = true;
static bool hq_effects, effects_available = true;
bool rr95_hq_effects_enabled(void) { return hq_effects; }
bool rr95_hq_effects_available(void) { return effects_available; }
void rr95_hq_effects_scan(void) {}
bool rr95_hq_effects_select(bool value)
{
    if (value && !effects_available) return false;
    hq_effects = value;
    return true;
}
bool rr95_hq_music_enabled(void) { return hq_music; }
bool rr95_hq_music_available(void) { return hq_available; }
void rr95_hq_music_scan(void) {}
bool rr95_hq_music_select(bool value)
{
    if (value && !hq_available) return false;
    hq_music = value;
    return true;
}
bool rr95_skip_intro_enabled(void) { return skip_intro; }
bool rr95_background_game_enabled(void) { return background_game; }
bool rr95_skip_intro_select(bool value) { skip_intro = value; return true; }
bool rr95_background_game_select(bool value) { background_game = value; return true; }
bool rr95_odometer_remaining(void) { return false; }
bool rr95_odometer_select_remaining(bool value) { return value; }
static bool klub_grudge = true;
bool rr95_klub_grudge_enabled(void) { return klub_grudge; }
void rr95_background_audio_focus(bool value) { (void)value; }
MenuScreenState g_aMenuScreens[MENU_SCREEN_COUNT];
MenuControl *g_apDialogControls[DIALOG_WINDOW_COUNT], *g_pFocusedDialogItem;
HWND g_ahDlgWindows[DIALOG_WINDOW_COUNT], g_dwMainWindow, g_hPopupPreviousFocus, g_hMousePressedWindow;
HWND g_hSpaceDownButton, g_hReturnDownButton, g_hEscapeDownButton;
LPDIRECTDRAWSURFACE g_pPrimarySurface, g_pBackBuffer;
HFONT g_hFontQualifiedStamp, g_pFontItemBold;
HFONT g_pFontPrimary, g_pFontSmallArial, g_pFontHeader, g_pFontShadow;
char g_szDlgMessage[128], g_szChatLog[512], g_szHotkeyPrefix[2];
DRAWTEXTPARAMS g_DialogTextParams = {sizeof(DRAWTEXTPARAMS), 4, 0, 0, 0};
BYTE g_nDialogCursorDepth, g_bIsNetworkHost, g_bHasJoinedNetwork, g_bBindingAnyButtonPressed;
BYTE g_abLocalPlayer[32], g_bPopupBoxVisible, g_bAlternateArtwork, g_bScreenShiftHeld, g_bHudPanelRestoreDue;
int g_dwCurrentScreen = MENU_SCREEN_GRAPHICS;
int g_nDialogControlBase, g_nDialogLastControl, g_dwDialogControlCount, g_nSplashScrollStep;
DWORD g_dwMainThreadId;
POINT g_LastCursorScreenPos;
char g_szEmpty[1], g_szTextInputBuffer[82];
char *g_pVersionString = "test";
static char *locale[600] = {[72] = "Race Resolution", [396] = "Biker Resolution", [431] = "Videos", [86] = "Back"};
char **g_pLocaleStrings = locale;
static RRLanguage language_choice;
static RRUnits units_choice;
RRUnits rr95_units_choice(void) { return units_choice; }
bool rr95_units_select(RRUnits choice) { units_choice = choice; return true; }
char *rr95_units_name(RRUnits choice)
{
    static char *names[] = {"Automatic", "Metric", "Imperial"};
    return names[choice];
}
char *rr95_units_text(RRUnitsText text)
{
    static char *texts[] = {"Language & Units", "Units", "Automatic follows system units", "Could not save units"};
    return texts[text];
}
static bool music_enabled, music_available = true;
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
bool rr95_race_music_select(int choice) { music_choice = choice; return true; }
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
static int showroom_choice = 2;
static unsigned showroom_missing;
void rr95_showroom_scan(void) {}
bool rr95_showroom_enabled(void) { return true; }
bool rr95_showroom_available(int choice) { return !(showroom_missing & 1u << choice); }
int rr95_showroom_choice(void)
{
    if (!(showroom_missing & 1u << showroom_choice)) return showroom_choice;
    for (int i = 2; i >= 0; --i) if (!(showroom_missing & 1u << i)) return i;
    return 0;
}
bool rr95_showroom_select(int choice) { showroom_choice = choice; return true; }
static bool videos_enabled;
static int videos_choice;
static unsigned videos_missing;
void rr95_videos_scan(void) {}
bool rr95_videos_available(int choice) { return !choice || !(videos_missing & 1u << (choice - 1)); }
bool rr95_videos_enabled(void) { return videos_enabled; }
int rr95_videos_choice(void) { return videos_choice; }
bool rr95_videos_select(int choice) { videos_choice = choice; return true; }
static int failures, changes, screen_switches;
LRESULT CALLBACK MainDialogProc(HWND, UINT, WPARAM, LPARAM);
void __fastcall DrawTextWithEffects(HWND, HDC, COLORREF, char *);

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)

void shim_log(const char *format, ...) { (void)format; }
void shim_trace(const char *format, ...) { (void)format; }
void shim_not_implemented(const char *function, const char *detail) { (void)function; (void)detail; }
void shim_present_if_dirty(void) {}
void shim_mark_display_dirty(void) {}
void shim_joystick_pump(void) {}
void shim_joystick_event(const RREvent *event) { (void)event; }
void shim_mci_pump(void) {}
bool rr95_widescreen_enabled(void) { return true; }
void rr95_wide_menu_control(void *control) { (void)control; }
void rr95_wide_menu_effects(void *window, const RECT *rect) { (void)window; (void)rect; }
void rr95_wide_menu_stamp(void) {}
void rr95_wide_menu_clear(void) {}
bool rr95_widescreen_select(bool enabled) { return enabled; }
bool rr95_inset_wide(void) { return false; }
bool rr95_inset_wide_select(bool wide) { (void)wide; return true; }
BYTE g_bHiRes, g_bInset;
void __fastcall SetResolutionMode(int mode) { (void)mode; }
bool rr95_menu_art_available(void) { return false; }
bool rr95_menu_art_enabled(void) { return true; }
bool rr95_sharp_text_enabled(void) { return true; }
bool rr95_sharp_text_select(bool value) { (void)value; return true; }
bool rr95_menu_art_select(bool enabled) { return enabled; }
bool rr95_vsync_enabled(void) { return true; }
bool rr95_vsync_select(bool enabled) { return enabled; }
char *rr95_vsync_text(int text) { static char words[2][16] = {"Vsync: %s", "Vsync help"}; return words[text != 0]; }
static bool bike_available;
bool rr95_rider_colors_available(void) { return false; }
bool rr95_rider_colors_screen_run(void) { return false; }
const char *rr95_rider_colors_text(RRRiderColorsText text) { (void)text; return ""; }
const char *rr95_rider_colors_row_text(void) { return ""; }
bool rr95_achievements_screen_run(void) { return false; }
const char *rr95_achievements_text(RRAchievementText text) { (void)text; return ""; }
bool rr95_bike_colors_available(void) { return bike_available; }
RRBikeColors rr95_bike_colors_choice(void) { return RR_BIKE_COLORS_ORIGINAL; }
bool rr95_bike_colors_select(RRBikeColors choice) { (void)choice; ++changes; return true; }
char *rr95_bike_colors_text(RRBikeColorsText text, RRBikeColors choice)
{
    static char *texts[] = {"Bike Colors", "Bike and rider paint", "Could not save"};
    static char *names[] = {"Original", "Fixed (Like 3DO)", "Saturn"};
    return text == RR_BIKE_COLORS_NAME ? names[choice] : texts[text];
}
RRCopFrequency rr95_cop_frequency_choice(void) { return RR_COP_FREQUENCY_NORMAL; }
bool rr95_cop_frequency_select(RRCopFrequency choice) { (void)choice; ++changes; return true; }
char *rr95_cop_frequency_text(RRCopFrequencyText text, RRCopFrequency choice)
{
    static char *texts[] = {"Cop Frequency", "How often a cop comes after you", "Could not save"};
    static char *names[] = {"Normal", "More", "Lots", "Off"};
    return text == RR_COP_FREQUENCY_NAME ? names[choice] : texts[text];
}
RRCopAggression rr95_cop_aggression_choice(void) { return RR_COP_AGGRESSION_NORMAL; }
bool rr95_cop_aggression_select(RRCopAggression choice) { (void)choice; ++changes; return true; }
char *rr95_cop_aggression_text(RRCopAggressionText text, RRCopAggression choice)
{
    static char *texts[] = {"Cop Aggression", "How hard cops chase and fight you", "Could not save"};
    static char *names[] = {"Calm", "Normal", "Mean"};
    return text == RR_COP_AGGRESSION_NAME ? names[choice] : texts[text];
}
RRRiderAggression rr95_rider_aggression_choice(void) { return RR_RIDER_AGGRESSION_NORMAL; }
bool rr95_rider_aggression_select(RRRiderAggression choice) { (void)choice; ++changes; return true; }
char *rr95_rider_aggression_text(RRRiderAggressionText text, RRRiderAggression choice)
{
    static char *texts[] = {"Rider Aggression", "How readily computer riders pick fights", "Could not save"};
    static char *names[] = {"Calm", "Normal", "Mean", "None"};
    return text == RR_RIDER_AGGRESSION_NAME ? names[choice] : texts[text];
}
RRRevAtStart rr95_rev_at_start_choice(void) { return RR_REV_AT_START_ALL; }
bool rr95_rev_at_start_select(RRRevAtStart choice) { (void)choice; ++changes; return true; }
char *rr95_rev_at_start_text(RRRevAtStartText text)
{
    static char *texts[] = {"Rev at Start", "Hold the gas during the countdown to rev your engine.", "All"};
    return texts[text];
}
RRLanguage rr95_language_choice(void) { return language_choice; }
bool rr95_language_available(RRLanguage choice) { return choice != RR_LANGUAGE_FRENCH; }
bool rr95_language_select(RRLanguage choice) { language_choice = choice; ++changes; return true; }
bool rr95_language_apply(RRLanguage choice, RRUnits units)
{
    units_choice = units;
    return rr95_language_select(choice);
}
char *rr95_language_name(RRLanguage choice)
{
    static char *names[] = {"Automatic", "English", "Deutsch", "French", "Italiano", "Spanish", "Suomi"};
    return names[choice];
}
char *rr95_language_text(RRLanguageText text)
{
    static char *texts[] = {"Language", "Choose with left/right", "Could not change language"};
    return texts[text];
}
static void bind_screen(void);
void __fastcall SwitchScreen(int screen)
{
    ++screen_switches;
    if (screen == MENU_SCREEN_GRAPHICS || screen == MENU_SCREEN_INPUT) {
        g_dwCurrentScreen = screen;
        rr95_display_menu_prepare(screen);
        bind_screen();
    }
}
void __fastcall InvalidateWindowArea(HWND window, LPDIRECTDRAWSURFACE surface, const RECT *rect)
{ (void)window; (void)surface; (void)rect; }
static int mixer_focus_draws;
void __fastcall RenderDialogItem(MenuControl *control, MenuControl *focused)
{
    if (control && control->dwCtrlId) CHECK(rr95_display_menu_text(control->dwCtrlId) != NULL);
    if (control && control->dwCtrlId == 0x77000000u && control == focused) ++mixer_focus_draws;
}
void __fastcall DrawControlHelpText(MenuControl *control) { CHECK(control != NULL); }
void __fastcall InitializeTextInput(MenuControl *control, char *destination, int capacity)
{ (void)control; (void)destination; (void)capacity; }
char *__fastcall GetSceneName(int screen, const MenuControl *control)
{ (void)screen; CHECK(control != NULL); return NULL; }
char *__fastcall GetResultScreenArtName(int old, int screen, UINT art)
{ (void)old; (void)screen; (void)art; return NULL; }
void __fastcall RestoreBackBuffer(const char *art, LPDIRECTDRAWSURFACE surface)
{ (void)art; (void)surface; }
static HWND refreshed_focus;
void __fastcall RefreshDialogFocus(HWND window) { refreshed_focus = window; if (window && IsWindow(window)) SetFocus(window); }
void RefreshDialogMessage(void) {}
void __fastcall HandleDialogKeyboard(HWND window, UINT message, WPARAM key)
{ (void)window; (void)message; (void)key; }
void __fastcall SelectRiderSlot(UINT slot) { (void)slot; }

DWORD g_dwGameMode;
int g_nMaxRacerCount = 5;
char g_aszResultRowLines[RESULT_ROWS][64];
DWORD __fastcall AdvanceLevelOrGetModeScreen(MenuControl *control) { (void)control; return 0; }
char *GetPlayerDisplayName(void) { return "Local Rider"; }
char *__fastcall FormatFraction(const char *format, int value, int divisor)
{
    static char text[16];
    snprintf(text, sizeof text, format, value / divisor, '.', value % divisor);
    return text;
}
void __fastcall SendRiderStatusMessage(int racer, const char *name, BYTE result, BYTE position, DWORD time)
{
    (void)racer; (void)name; (void)result; (void)position; (void)time;
    CHECK(false); /* These results are local, never broadcast. */
}

static void test_result_rows(void)
{
    enum { ROW = 2 };
    MenuControl *control = &g_resultsControls[ROW];
    const BYTE nav[8] = {7, 6, 5, 4, 3, 2, 1, 0};
    memcpy(control->abNav, nav, sizeof nav);
    g_resultsControls[ROW - 1].dwFlags = 0x1234;
    g_resultsControls[ROW + 1].dwFlags = 0x5678;

    g_dwGameMode = GAME_MODE_THRASH;
    AddRaceResult(7, "Other Rider", 0, ROW, 615, 0);
    CHECK(control->dwFlags == RESULT_TEXT);
    CHECK(strstr(g_aszResultRowLines[ROW], "1:01.5") != NULL);
    CHECK(strstr(g_aszResultRowLines[ROW], "Other Rider") != NULL);

    g_dwGameMode = GAME_MODE_BIG_GAME;
    g_abLocalPlayer[PLAYER_LEVEL] = 1;
    g_aRaceResults[ROW].nPrize = 34;
    control->hWnd = g_ahDlgWindows[ROW];
    for (int i = 0; i < g_nMaxRacerCount - 1; ++i) g_resultsControls[i].bEnabled = 1;
    AddRaceResult(1, NULL, 0, ROW, 615, 1);
    CHECK(control->dwFlags == RESULT_LOCAL_TEXT);
    CHECK(g_aRaceResults[ROW].dwTime == 615 && g_aRaceResults[ROW].nRacer == 1);
    CHECK(strstr(g_aszResultRowLines[ROW], "$  68") != NULL);
    CHECK(strstr(g_aszResultRowLines[ROW], "Local Rider") != NULL);
    for (int i = 0; i < g_nMaxRacerCount - 1; ++i) CHECK(g_resultsControls[i].bEnabled == (i == ROW));
    CHECK(!memcmp(control->abNav, nav, sizeof nav));
    CHECK(g_resultsControls[ROW - 1].dwFlags == 0x1234 && g_resultsControls[ROW + 1].dwFlags == 0x5678);
    control->hWnd = NULL;
    g_abLocalPlayer[PLAYER_LEVEL] = 0;
}

BYTE g_abSessionRoster[SESSION_ROSTER_SIZE];
ChatRegistryState g_QuickChatRegistryState;
char g_szQuickChatValueName[] = "ChatF1";

static void test_quick_chat_cursor(void)
{
    enum { ROW = 3, EDIT = ROW + 10 };
    MenuControl *selected = &g_quickChatControls[ROW];
    MenuControl *editor = &g_quickChatControls[EDIT];
    BYTE roster[sizeof g_abSessionRoster];
    unsigned edit_id = editor->dwCtrlId;
    size_t unchanged = sizeof roster;
#if defined(_WIN64)
    CHECK((uintptr_t)selected > UINT32_MAX);
#else
    unchanged -= sizeof(void *); /* Retail stores the cursor in the last four bytes. */
#endif
    memset(roster, 0xc5, sizeof roster);
    memcpy(g_abSessionRoster, roster, sizeof roster);

    HWND windows[3] = {g_quickChatControls[0].hWnd, selected->hWnd, editor->hWnd};
    g_quickChatControls[0].hWnd = (HWND)(uintptr_t)0x5000;
    selected->hWnd = (HWND)(uintptr_t)0x5003;
    editor->hWnd = (HWND)(uintptr_t)0x500d;
    CHECK(!EditChatMessage(selected));
    CHECK(!selected->bEnabled && editor->bEnabled && refreshed_focus == editor->hWnd);
    editor->dwDrawFlags = VK_ESCAPE;
    CHECK(!SaveChatMessage(editor));
    CHECK(selected->bEnabled && !editor->bEnabled && editor->dwCtrlId == edit_id);
    CHECK(refreshed_focus == selected->hWnd);
    CHECK(!memcmp(g_abSessionRoster, roster, unchanged));
    g_quickChatControls[0].hWnd = windows[0]; selected->hWnd = windows[1]; editor->hWnd = windows[2];
}

void __stdcall CaptureScreen(void) {}
void __cdecl ShowErrorMessage(const char *caption, const char *format, ...)
{ (void)caption; (void)format; }

static LRESULT CALLBACK root_proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{ return DefWindowProcA(window, message, wparam, lparam); }
static RRStatus display_count(RRPlatform *platform, uint32_t *count)
{ (void)platform; *count = 20; return RR_OK; }
static RRStatus display_info(RRPlatform *platform, uint32_t number, RRDisplayInfo *info)
{
    (void)platform;
    *info = (RRDisplayInfo){0};
    snprintf(info->name, sizeof info->name, "Display %u", (unsigned)number);
    return RR_OK;
}
static void pump(void)
{
    MSG message;
    int count = 0;
    while (PeekMessageA(&message, NULL, 0, 0, PM_REMOVE)) {
        CHECK(++count < 500);
        if (count >= 500) break;
        DispatchMessageA(&message);
    }
}
static int find_parent(uint32_t id)
{
    for (int page = -1; page <= 4; ++page) {
        MenuScreenState *screen = &g_aMenuScreens[MENU_SCREEN_GRAPHICS];
        if (page >= 0) {
            rr95_display_menu_prepare(MENU_SCREEN_RESTROOM);
            SwitchScreen(MENU_SCREEN_GRAPHICS);
            if (page) HandleDialogCommand(&screen->pControls[page - 1]);
            pump();
        }
        for (int i = 0; i < screen->nCount - 1; ++i)
            if (screen->pControls[i].dwCtrlId == id) return i;
    }
    CHECK(false);
    return 0;
}

static void open_popup(int parent)
{
    MenuControl *controls = g_aMenuScreens[MENU_SCREEN_GRAPHICS].pControls;
    SetFocus(controls[parent].hWnd);
    CHECK(g_pFocusedDialogItem == &controls[parent]);
    HandleDialogCommand(&controls[parent]);
    CHECK(g_bPopupBoxVisible && g_nDialogControlBase == g_dwDialogControlCount);
    CHECK(GetFocus() == g_pFocusedDialogItem->hWnd);
}
static void check_closed(HWND parent, HWND removed)
{
    CHECK(!g_bPopupBoxVisible && g_nDialogControlBase == 0);
    CHECK(g_nDialogLastControl == g_dwDialogControlCount - 1);
    CHECK(GetFocus() == parent && g_pFocusedDialogItem && g_pFocusedDialogItem->hWnd == parent);
    for (int i = g_dwDialogControlCount; i < DIALOG_WINDOW_COUNT; ++i) CHECK(g_apDialogControls[i] == NULL);
    HWND previous = GetFocus();
    SetLastError(0);
    CHECK(SetFocus(removed) == NULL && GetLastError() == ERROR_INVALID_PARAMETER);
    CHECK(GetFocus() == previous);
}
static void cancel_popup(int parent, int method, bool page, bool stale)
{
    int previous_changes = changes, previous_switches = screen_switches;
    RRLanguage previous_language = language_choice;
    open_popup(parent);
    HWND previous = g_hPopupPreviousFocus;
    if (page) {
        if (g_aMenuScreens[MENU_SCREEN_GRAPHICS].pControls[parent].dwCtrlId == 0x71000000u) {
            SendMessageA(g_pFocusedDialogItem->hWnd, WM_KEYDOWN, VK_RIGHT, 0);
            SendMessageA(g_pFocusedDialogItem->hWnd, WM_KEYDOWN, VK_RIGHT, 0);
            CHECK(!strcmp(rr95_display_menu_text(g_pFocusedDialogItem->dwCtrlId), "Deutsch"));
        } else {
            int next_page = g_nDialogLastControl;
            if (!g_apDialogControls[next_page]->nNextScreen) --next_page;
            HandleDialogCommand(g_apDialogControls[next_page]);
        }
        CHECK(g_bPopupBoxVisible && g_hPopupPreviousFocus == previous);
    }
    MenuControl *cancel_control = NULL;
    for (int i = g_nDialogControlBase + 1; i <= g_nDialogLastControl; ++i)
        if (g_apDialogControls[i]->dwCtrlId == 0x7000000au) cancel_control = g_apDialogControls[i];
    bool visible_cancel = cancel_control != NULL;
    if (!visible_cancel) {
        CHECK(g_apDialogControls[g_nDialogControlBase]->dwFlags & CONTROL_CANCEL);
        for (int i = g_nDialogControlBase + 1; i <= g_nDialogLastControl; ++i)
            CHECK(g_apDialogControls[i]->dwCtrlId != 0x7000000au);
    }
    HWND cancel = visible_cancel ? cancel_control->hWnd : g_pFocusedDialogItem->hWnd;
    if (method == 0 && visible_cancel) {
        SendMessageA(cancel, WM_LBUTTONDOWN, MK_LBUTTON, 0);
        PostMessageA(cancel, WM_LBUTTONUP, 0, 0);
        if (stale) PostMessageA(cancel, WM_LBUTTONUP, 0, 0);
    } else {
        WPARAM key = method == 1 && visible_cancel ? VK_RETURN : VK_ESCAPE;
        SetFocus(cancel);
        SendMessageA(cancel, WM_KEYDOWN, key, 0);
        PostMessageA(cancel, WM_KEYUP, key, 0);
        if (stale) PostMessageA(cancel, WM_KEYUP, key, 0);
    }
    if (stale) {
        PostMessageA(cancel, WM_MOUSEMOVE, 0, 0);
        PostMessageA(cancel, WM_SETFOCUS, 0, 0);
    }
    pump();
    check_closed(previous, cancel);
    CHECK(changes == previous_changes && screen_switches == previous_switches && language_choice == previous_language);
}

static int color_bounds(const uint32_t *pixels, const RECT *area, uint32_t color, RECT *bounds)
{
    *bounds = (RECT){area->right, area->bottom, area->left, area->top};
    int count = 0;
    for (int y = area->top; y < area->bottom; ++y) {
        for (int x = area->left; x < area->right; ++x) {
            if ((pixels[y * 640 + x] & 0xffffff) != color) continue;
            if (x < bounds->left) bounds->left = x;
            if (x + 1 > bounds->right) bounds->right = x + 1;
            if (y < bounds->top) bounds->top = y;
            if (y + 1 > bounds->bottom) bounds->bottom = y + 1;
            ++count;
        }
    }
    return count;
}

static void test_selector_rendering(void)
{
    BITMAPINFO info = {0};
    info.bmiHeader.biSize = sizeof info.bmiHeader;
    info.bmiHeader.biWidth = 640;
    info.bmiHeader.biHeight = -480;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    uint32_t *pixels = NULL;
    HDC dc = CreateCompatibleDC(NULL);
    HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, (void **)&pixels, NULL, 0);
    HFONT font = CreateFontA(24, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, ANSI_CHARSET,
                             OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, NONANTIALIASED_QUALITY,
                             DEFAULT_PITCH, "Arial Narrow");
    CHECK(dc && bitmap && pixels && font);
    if (!dc || !bitmap || !pixels || !font) return;
    HGDIOBJ old_bitmap = SelectObject(dc, bitmap), old_font = SelectObject(dc, font);
    HFONT original_font = g_pFontItemBold;
    g_pFontItemBold = font;
    open_popup(find_parent(0x71000000u));
    RECT areas[3];
    for (int i = 0; i < 3; ++i) CHECK(GetWindowRect(g_apDialogControls[g_nDialogControlBase + i + 1]->hWnd, &areas[i]));
    CHECK((areas[1].left + areas[1].right) * 2 ==
          areas[0].left + areas[0].right + areas[2].left + areas[2].right);
    for (int choice = 0; choice < 6; ++choice) {
        memset(pixels, 0, 640 * 480 * sizeof *pixels);
        for (int i = 0; i < 3; ++i) {
            MenuControl *control = g_apDialogControls[g_nDialogControlBase + i + 1];
            DrawTextWithEffects(control->hWnd, dc, i == 1 ? 0x80e1e1 : 0x3264ff,
                                rr95_display_menu_text(control->dwCtrlId));
        }
        GdiFlush();
        RECT left, value, right, unwanted;
        CHECK(color_bounds(pixels, &areas[0], 0xffff00, &left) > 0);
        CHECK(color_bounds(pixels, &areas[2], 0xffff00, &right) > 0);
        CHECK(color_bounds(pixels, &areas[1], 0xe1e180, &value) > 0);
        CHECK(color_bounds(pixels, &areas[1], 0xffff00, &unwanted) == 0);
        CHECK(abs((value.left + value.right) * 2 - left.left - left.right - right.left - right.right) <= 8);
        HWND apply = g_apDialogControls[g_nDialogControlBase + 8]->hWnd;
        CHECK(!rr95_display_menu_draw_text(apply, dc, 0x80e1e1, "Apply"));
        HandleDialogCommand(g_apDialogControls[g_nDialogControlBase + 3]);
    }
    HandleDialogCommand(g_apDialogControls[g_nDialogLastControl]);
    g_pFontItemBold = original_font;
    SelectObject(dc, old_font);
    SelectObject(dc, old_bitmap);
    DeleteObject(font);
    DeleteObject(bitmap);
    DeleteDC(dc);
}

static void test_language_selector(void)
{
    open_popup(find_parent(0x71000000u));
    HWND parent = g_hPopupPreviousFocus;
    MenuControl *value = g_apDialogControls[g_nDialogControlBase + 2];
    HWND selector = value->hWnd;
    HWND next = g_apDialogControls[g_nDialogControlBase + 3]->hWnd;
    HWND apply = g_apDialogControls[g_nDialogControlBase + 8]->hWnd;
    HWND cancel = g_apDialogControls[g_nDialogControlBase + 9]->hWnd;
    CHECK(GetFocus() == selector);
    SendMessageA(selector, WM_KEYDOWN, VK_RIGHT, 0);
    CHECK(!strcmp(rr95_display_menu_text(value->dwCtrlId), "English"));
    SendMessageA(selector, WM_KEYDOWN, VK_RIGHT, 1 << 30);
    CHECK(!strcmp(rr95_display_menu_text(value->dwCtrlId), "Deutsch"));
    SendMessageA(selector, WM_KEYDOWN, VK_RIGHT, 0);
    CHECK(!strcmp(rr95_display_menu_text(value->dwCtrlId), "Italiano"));
    /* MM_JOY1MOVE posts these directional key-down messages to the focused control. */
    PostMessageA(selector, WM_KEYDOWN, VK_LEFT, 0);
    pump();
    CHECK(!strcmp(rr95_display_menu_text(value->dwCtrlId), "Deutsch"));
    SendMessageA(next, WM_LBUTTONDOWN, MK_LBUTTON, 0);
    SendMessageA(next, WM_LBUTTONUP, 0, 0);
    CHECK(GetFocus() == selector && !strcmp(rr95_display_menu_text(value->dwCtrlId), "Italiano"));
    SendMessageA(selector, WM_LBUTTONDOWN, MK_LBUTTON, 0);
    SendMessageA(selector, WM_LBUTTONUP, 0, 0);
    CHECK(GetFocus() == selector && g_bPopupBoxVisible);
    CHECK(language_choice == RR_LANGUAGE_AUTO && changes == 0 && screen_switches == 0);
    SendMessageA(selector, WM_KEYDOWN, VK_TAB, 0);
    CHECK(GetFocus() == g_apDialogControls[g_nDialogControlBase + 6]->hWnd);
    SendMessageA(GetFocus(), WM_KEYDOWN, VK_TAB, 0);
    CHECK(GetFocus() == apply);
    SendMessageA(apply, WM_KEYDOWN, VK_RIGHT, 0);
    CHECK(GetFocus() == apply && !strcmp(rr95_display_menu_text(value->dwCtrlId), "Italiano"));
    SendMessageA(apply, WM_KEYDOWN, VK_DOWN, 0);
    CHECK(GetFocus() == cancel);
    SendMessageA(cancel, WM_KEYDOWN, VK_TAB, 0);
    CHECK(GetFocus() == selector);
    SendMessageA(selector, WM_KEYDOWN, VK_UP, 0);
    CHECK(GetFocus() == cancel);
    SendMessageA(cancel, WM_LBUTTONDOWN, MK_LBUTTON, 0);
    SendMessageA(cancel, WM_LBUTTONUP, 0, 0);
    check_closed(parent, cancel);
    CHECK(language_choice == RR_LANGUAGE_AUTO && changes == 0);

    open_popup(find_parent(0x71000000u));
    selector = g_pFocusedDialogItem->hWnd;
    apply = g_apDialogControls[g_nDialogControlBase + 8]->hWnd;
    SendMessageA(selector, WM_KEYDOWN, VK_RIGHT, 0);
    SendMessageA(selector, WM_KEYDOWN, VK_DOWN, 0);
    CHECK(GetFocus() == g_apDialogControls[g_nDialogControlBase + 6]->hWnd);
    SendMessageA(GetFocus(), WM_KEYDOWN, VK_DOWN, 0);
    CHECK(GetFocus() == apply);
    SendMessageA(apply, WM_KEYDOWN, VK_RETURN, 0);
    SendMessageA(apply, WM_KEYUP, VK_RETURN, 0);
    check_closed(parent, apply);
    CHECK(language_choice == RR_LANGUAGE_ENGLISH && changes == 1 && screen_switches == 1);
    language_choice = RR_LANGUAGE_AUTO;
    changes = screen_switches = 0;
}

static void test_units_selector(void)
{
    units_choice = RR_UNITS_AUTO;
    rr95_display_menu_prepare(MENU_SCREEN_GRAPHICS);
    bind_screen();
    open_popup(find_parent(0x71000000u));
    HWND parent = g_hPopupPreviousFocus;
    MenuControl *language = g_apDialogControls[g_nDialogControlBase + 2];
    MenuControl *units = g_apDialogControls[g_nDialogControlBase + 6];
    HWND apply = g_apDialogControls[g_nDialogControlBase + 8]->hWnd;
    HWND cancel = g_apDialogControls[g_nDialogControlBase + 9]->hWnd;
    SendMessageA(language->hWnd, WM_KEYDOWN, VK_DOWN, 0);
    CHECK(GetFocus() == units->hWnd);
    PostMessageA(units->hWnd, WM_KEYDOWN, VK_RIGHT, 0);
    pump();
    CHECK(!strcmp(rr95_display_menu_text(units->dwCtrlId), "Metric"));
    SendMessageA(units->hWnd, WM_KEYDOWN, VK_TAB, 0);
    CHECK(GetFocus() == apply);
    SendMessageA(apply, WM_KEYDOWN, VK_DOWN, 0);
    CHECK(GetFocus() == cancel);
    SendMessageA(cancel, WM_KEYDOWN, VK_TAB, 0);
    CHECK(GetFocus() == language->hWnd);
    SendMessageA(language->hWnd, WM_KEYDOWN, VK_ESCAPE, 0);
    SendMessageA(language->hWnd, WM_KEYUP, VK_ESCAPE, 0);
    check_closed(parent, cancel);
    CHECK(units_choice == RR_UNITS_AUTO && language_choice == RR_LANGUAGE_AUTO);
    open_popup(find_parent(0x71000000u));
    language = g_apDialogControls[g_nDialogControlBase + 2];
    units = g_apDialogControls[g_nDialogControlBase + 6];
    apply = g_apDialogControls[g_nDialogControlBase + 8]->hWnd;
    HWND next = g_apDialogControls[g_nDialogControlBase + 7]->hWnd;
    SendMessageA(next, WM_LBUTTONDOWN, MK_LBUTTON, 0);
    SendMessageA(next, WM_LBUTTONUP, 0, 0);
    CHECK(GetFocus() == units->hWnd && !strcmp(rr95_display_menu_text(units->dwCtrlId), "Metric"));
    SendMessageA(language->hWnd, WM_KEYDOWN, VK_RIGHT, 0);
    SendMessageA(apply, WM_KEYDOWN, VK_RETURN, 0);
    SendMessageA(apply, WM_KEYUP, VK_RETURN, 0);
    check_closed(parent, apply);
    CHECK(units_choice == RR_UNITS_METRIC && language_choice == RR_LANGUAGE_ENGLISH);
    units_choice = RR_UNITS_AUTO;
    language_choice = RR_LANGUAGE_AUTO;
    changes = screen_switches = 0;
    rr95_display_menu_prepare(MENU_SCREEN_GRAPHICS);
    bind_screen();
}

static void test_video_popup(void)
{
    videos_enabled = true;
    for (int showroom = 0; showroom < 2; ++showroom) {
        for (int choice = 0; choice < (showroom ? 3 : 4); ++choice) {
            videos_choice = showroom ? 1 : choice;
            showroom_choice = showroom ? choice : 2;
            int parent = find_parent(showroom ? 0x7200000bu : 0x7200000au);
            open_popup(parent);
            HWND previous = g_hPopupPreviousFocus;
            CHECK(g_pFocusedDialogItem->nNextScreen == choice + 1);
            HWND selected = g_pFocusedDialogItem->hWnd;
            SendMessageA(selected, WM_KEYDOWN, VK_ESCAPE, 0);
            SendMessageA(selected, WM_KEYUP, VK_ESCAPE, 0);
            pump(); check_closed(previous, selected);
            CHECK(videos_choice == (showroom ? 1 : choice) && showroom_choice == (showroom ? choice : 2));
        }
    }
    videos_enabled = false;
    rr95_display_menu_prepare(MENU_SCREEN_RESTROOM);
    SwitchScreen(MENU_SCREEN_GRAPHICS);
}

static void test_music_popup(void)
{
    HFONT original_font = g_pFontItemBold;
    g_pFontItemBold = CreateFontA(28, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, ANSI_CHARSET,
                                OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
                                DEFAULT_PITCH, "Arial Narrow");
    music_enabled = true;
    CHECK(find_parent(0x74000000u) == 0);
    for (int method = 0; method < 3; ++method) cancel_popup(find_parent(0x74000000u), method, false, true);
    open_popup(find_parent(0x74000000u));
    HWND parent = g_hPopupPreviousFocus;
    HWND selected = g_apDialogControls[g_nDialogControlBase + 2]->hWnd;
    PostMessageA(g_pFocusedDialogItem->hWnd, WM_KEYDOWN, VK_DOWN, 0);
    pump();
    CHECK(GetFocus() == selected);
    SendMessageA(selected, WM_KEYDOWN, VK_RETURN, 0);
    SendMessageA(selected, WM_KEYUP, VK_RETURN, 0);
    pump();
    CHECK(!g_bPopupBoxVisible && GetFocus() == parent && music_choice == 1);
    open_popup(find_parent(0x74000000u));
    CHECK(g_pFocusedDialogItem->nNextScreen == 2);
    selected = g_apDialogControls[g_nDialogControlBase + 1]->hWnd;
    SendMessageA(selected, WM_LBUTTONDOWN, MK_LBUTTON, 0);
    SendMessageA(selected, WM_LBUTTONUP, 0, 0);
    pump();
    CHECK(!g_bPopupBoxVisible && GetFocus() == parent && music_choice == 0);
    music_choice = 1;
    music_available = false;
    open_popup(find_parent(0x74000000u));
    MenuControl *disabled = g_apDialogControls[g_nDialogControlBase + 2];
    CHECK(!disabled->bEnabled && !IsWindowEnabled(disabled->hWnd));
    CHECK(g_pFocusedDialogItem->nNextScreen == 1);
    SendMessageA(disabled->hWnd, WM_LBUTTONDOWN, MK_LBUTTON, 0);
    SendMessageA(disabled->hWnd, WM_LBUTTONUP, 0, 0);
    pump();
    CHECK(g_bPopupBoxVisible && music_choice == 1);
    PostMessageA(g_pFocusedDialogItem->hWnd, WM_KEYDOWN, VK_DOWN, 0);
    pump();
    CHECK(g_pFocusedDialogItem->nNextScreen == 3);
    PostMessageA(g_pFocusedDialogItem->hWnd, WM_KEYDOWN, VK_DOWN, 0);
    pump();
    CHECK(g_pFocusedDialogItem->nNextScreen == 1);
    SendMessageA(g_pFocusedDialogItem->hWnd, WM_KEYDOWN, VK_ESCAPE, 0);
    SendMessageA(g_pFocusedDialogItem->hWnd, WM_KEYUP, VK_ESCAPE, 0);
    pump();
    CHECK(!g_bPopupBoxVisible && music_choice == 1);
    music_available = true;
    open_popup(find_parent(0x74000000u));
    CHECK(g_pFocusedDialogItem->nNextScreen == 2);
    HandleDialogCommand(g_apDialogControls[g_nDialogControlBase]);
    open_popup(find_parent(0x74000000u));
    MenuControl *band = g_apDialogControls[g_nDialogControlBase + 3];
    CHECK(band->nNextScreen == 3 && band->bEnabled);
    SendMessageA(band->hWnd, WM_LBUTTONDOWN, MK_LBUTTON, 0);
    SendMessageA(band->hWnd, WM_LBUTTONUP, 0, 0);
    pump();
    CHECK(!g_bPopupBoxVisible && music_choice == 2);
    open_popup(find_parent(0x74000000u));
    CHECK(g_pFocusedDialogItem->nNextScreen == 3);
    HandleDialogCommand(g_apDialogControls[g_nDialogControlBase]);
    ps1_music_enabled = true;
    open_popup(find_parent(0x74000000u));
    MenuControl *ps1 = g_apDialogControls[g_nDialogControlBase + 3];
    CHECK(ps1->bEnabled && !strcmp(rr95_display_menu_text(ps1->dwCtrlId), "PS1 Music"));
    CHECK(!strcmp(rr95_display_menu_text(g_apDialogControls[g_nDialogControlBase + 4]->dwCtrlId), "Band Songs"));
    SendMessageA(ps1->hWnd, WM_LBUTTONDOWN, MK_LBUTTON, 0);
    SendMessageA(ps1->hWnd, WM_LBUTTONUP, 0, 0);
    pump();
    CHECK(!g_bPopupBoxVisible && music_choice == 3);
    open_popup(find_parent(0x74000000u));
    CHECK(g_pFocusedDialogItem->nNextScreen == 3);
    HandleDialogCommand(g_apDialogControls[g_nDialogControlBase]);
    ps1_music_available = false;
    open_popup(find_parent(0x74000000u));
    ps1 = g_apDialogControls[g_nDialogControlBase + 3];
    CHECK(!ps1->bEnabled && !IsWindowEnabled(ps1->hWnd) && g_pFocusedDialogItem->nNextScreen == 1);
    HandleDialogCommand(g_apDialogControls[g_nDialogControlBase]);
    CHECK(music_choice == 3);
    ps1_music_enabled = false; ps1_music_available = true;
    music_choice = 0;
    music_enabled = false;
    DeleteObject(g_pFontItemBold);
    g_pFontItemBold = original_font;
    rr95_display_menu_prepare(MENU_SCREEN_RESTROOM);
    rr95_display_menu_prepare(MENU_SCREEN_GRAPHICS);
    bind_screen();
}

static void bind_screen(void)
{
    MenuScreenState *screen = &g_aMenuScreens[g_dwCurrentScreen];
    g_dwDialogControlCount = screen->nCount;
    g_nDialogControlBase = 0;
    g_nDialogLastControl = screen->nCount - 1;
    for (int i = 0; i < DIALOG_WINDOW_COUNT; ++i) {
        g_apDialogControls[i] = i < screen->nCount ? &screen->pControls[i] : NULL;
        EnableWindow(g_ahDlgWindows[i], i < screen->nCount && screen->pControls[i].bEnabled);
        if (i < screen->nCount) {
            screen->pControls[i].hWnd = g_ahDlgWindows[i];
            MoveWindow(g_ahDlgWindows[i], screen->pControls[i].nX, screen->pControls[i].nY,
                       screen->pControls[i].nW, screen->pControls[i].nH, FALSE);
        }
    }
    g_pFocusedDialogItem = &screen->pControls[screen->nFocus];
    SetFocus(g_pFocusedDialogItem->hWnd);
}

static void test_hq_popup(void)
{
    MenuControl *music = &g_aMenuScreens[MENU_SCREEN_GRAPHICS].pControls[find_parent(0x78000000u)];
    CHECK(music->dwCtrlId == 0x78000000u);
    for (int method = 0; method < 3; ++method) cancel_popup(find_parent(0x78000000u), method, false, true);
    open_popup(find_parent(0x78000000u));
    HWND parent = g_hPopupPreviousFocus;
    HWND high = g_apDialogControls[g_nDialogControlBase + 2]->hWnd;
    CHECK(!strcmp(rr95_display_menu_text(g_apDialogControls[g_nDialogControlBase + 1]->dwCtrlId), "Original PC Quality"));
    CHECK(!strcmp(rr95_display_menu_text(g_apDialogControls[g_nDialogControlBase + 2]->dwCtrlId), "High Quality"));
    SendMessageA(high, WM_LBUTTONDOWN, MK_LBUTTON, 0);
    SendMessageA(high, WM_LBUTTONUP, 0, 0);
    pump();
    CHECK(!g_bPopupBoxVisible && hq_music && GetFocus() == parent);
    hq_available = false;
    open_popup(find_parent(0x78000000u));
    CHECK(g_pFocusedDialogItem->nNextScreen == 1);
    CHECK(!g_apDialogControls[g_nDialogControlBase + 2]->bEnabled);
    SendMessageA(g_pFocusedDialogItem->hWnd, WM_KEYDOWN, VK_ESCAPE, 0);
    SendMessageA(g_pFocusedDialogItem->hWnd, WM_KEYUP, VK_ESCAPE, 0);
    pump();
    CHECK(!g_bPopupBoxVisible && hq_music && GetFocus() == parent);
    hq_available = true;
    open_popup(find_parent(0x78000000u));
    HWND original = g_apDialogControls[g_nDialogControlBase + 1]->hWnd;
    SendMessageA(original, WM_KEYDOWN, VK_RETURN, 0);
    SendMessageA(original, WM_KEYUP, VK_RETURN, 0);
    pump();
    CHECK(!g_bPopupBoxVisible && !hq_music && GetFocus() == parent);
}

static void test_effects_popup(void)
{
    MenuControl *effects = &g_aMenuScreens[MENU_SCREEN_GRAPHICS].pControls[find_parent(0x7c000000u)];
    CHECK(effects->dwCtrlId == 0x7c000000u);
    for (int method = 0; method < 3; ++method) cancel_popup(find_parent(0x7c000000u), method, false, true);
    open_popup(find_parent(0x7c000000u));
    HWND parent = g_hPopupPreviousFocus;
    MenuControl *original = g_apDialogControls[g_nDialogControlBase + 1];
    MenuControl *high = g_apDialogControls[g_nDialogControlBase + 2];
    CHECK(!strcmp(rr95_display_menu_text(original->dwCtrlId), "Original"));
    CHECK(!strcmp(rr95_display_menu_text(high->dwCtrlId), "High Quality"));
    SendMessageA(high->hWnd, WM_KEYDOWN, VK_RETURN, 0);
    SendMessageA(high->hWnd, WM_KEYUP, VK_RETURN, 0); pump();
    CHECK(!g_bPopupBoxVisible && hq_effects && GetFocus() == parent);
    effects_available = false; open_popup(find_parent(0x7c000000u));
    CHECK(!g_apDialogControls[g_nDialogControlBase + 2]->bEnabled);
    SendMessageA(g_pFocusedDialogItem->hWnd, WM_KEYDOWN, VK_ESCAPE, 0);
    SendMessageA(g_pFocusedDialogItem->hWnd, WM_KEYUP, VK_ESCAPE, 0); pump();
    CHECK(!g_bPopupBoxVisible && hq_effects && GetFocus() == parent);
    effects_available = true; open_popup(find_parent(0x7c000000u));
    original = g_apDialogControls[g_nDialogControlBase + 1];
    SendMessageA(original->hWnd, WM_LBUTTONDOWN, MK_LBUTTON, 0);
    SendMessageA(original->hWnd, WM_LBUTTONUP, 0, 0); pump();
    CHECK(!g_bPopupBoxVisible && !hq_effects && GetFocus() == parent);
}

static void test_frame_limit_popup(void)
{
    rr95_display_menu_prepare(MENU_SCREEN_GRAPHICS);
    bind_screen();
    int parent = find_parent(0x79000000u);
    CHECK(parent >= 0);
    if (parent < 0) return;
    for (int method = 0; method < 3; ++method) cancel_popup(parent, method, false, true);
    frame_choice = 120;
    open_popup(parent);
    HWND previous = g_hPopupPreviousFocus;
    CHECK(g_pFocusedDialogItem->nNextScreen == 120);
    HWND thirty = g_apDialogControls[g_nDialogControlBase + 1]->hWnd;
    SendMessageA(thirty, WM_KEYDOWN, VK_RETURN, 0);
    SendMessageA(thirty, WM_KEYUP, VK_RETURN, 0);
    pump();
    CHECK(!g_bPopupBoxVisible && frame_choice == 30 && GetFocus() == previous);
    open_popup(parent);
    CHECK(g_pFocusedDialogItem->nNextScreen == 30);
    HWND full = g_apDialogControls[g_nDialogControlBase + 3]->hWnd;
    SendMessageA(full, WM_LBUTTONDOWN, MK_LBUTTON, 0);
    SendMessageA(full, WM_LBUTTONUP, 0, 0);
    pump();
    CHECK(!g_bPopupBoxVisible && frame_choice == 120 && GetFocus() == previous);
    open_popup(parent);
    fail_frame_limit = true;
    thirty = g_apDialogControls[g_nDialogControlBase + 1]->hWnd;
    SendMessageA(thirty, WM_KEYDOWN, VK_RETURN, 0);
    SendMessageA(thirty, WM_KEYUP, VK_RETURN, 0);
    pump();
    CHECK(g_bPopupBoxVisible && frame_choice == 120);
    SendMessageA(GetFocus(), WM_KEYDOWN, VK_ESCAPE, 0);
    SendMessageA(GetFocus(), WM_KEYUP, VK_ESCAPE, 0);
    pump();
    CHECK(!g_bPopupBoxVisible && GetFocus() == previous);
    rr95_display_menu_prepare(MENU_SCREEN_GRAPHICS);
    bind_screen();
}

static void test_feature_popups(void)
{
    bool *values[] = {&skip_intro, &background_game};
    const uint32_t ids[] = {0x75000002u, 0x75000004u};
    for (int i = 0; i < 2; ++i) {
        int parent = find_parent(ids[i]);
        bool *value = values[i];
        for (int method = 0; method < 3; ++method) cancel_popup(parent, method, false, true);
        open_popup(parent);
        HWND previous = g_hPopupPreviousFocus;
        HWND on = g_apDialogControls[g_nDialogControlBase + 2]->hWnd;
        SendMessageA(on, WM_LBUTTONDOWN, MK_LBUTTON, 0);
        SendMessageA(on, WM_LBUTTONUP, 0, 0);
        pump();
        CHECK(!g_bPopupBoxVisible && GetFocus() == previous);
        CHECK(*value);
        open_popup(parent);
        CHECK(g_pFocusedDialogItem->nNextScreen == 2);
        HWND off = g_apDialogControls[g_nDialogControlBase + 1]->hWnd;
        SendMessageA(off, WM_KEYDOWN, VK_RETURN, 0);
        SendMessageA(off, WM_KEYUP, VK_RETURN, 0);
        pump();
        CHECK(!g_bPopupBoxVisible && !*value);
    }
    for (int i = 0; i < g_aMenuScreens[MENU_SCREEN_GRAPHICS].nCount; ++i)
        CHECK(g_aMenuScreens[MENU_SCREEN_GRAPHICS].pControls[i].dwCtrlId != 0x7500000cu);
    CHECK(klub_grudge);
}

static void set_menu_navigation(bool enabled)
{
    CHECK(rr95_menu_nav_startup(g_shim.settings));
    CHECK(rr_feature_flag_save(g_shim.settings, "RR95MenuNavigation", enabled));
    CHECK(rr95_menu_nav_startup(g_shim.settings) && rr95_menu_nav_enabled() == enabled);
}

static void test_held_pace(void)
{
    find_parent(0x70000000u);
    MenuControl *controls = g_aMenuScreens[MENU_SCREEN_GRAPHICS].pControls;
    set_menu_navigation(true);
    SetFocus(controls[2].hWnd);
    SendMessageA(controls[2].hWnd, WM_KEYDOWN, VK_DOWN, 0);
    CHECK(GetFocus() == controls[3].hWnd);
    SendMessageA(controls[3].hWnd, WM_KEYDOWN, VK_DOWN, 1 << 30);
    CHECK(GetFocus() == controls[3].hWnd);
    Sleep(260);
    SendMessageA(controls[3].hWnd, WM_KEYDOWN, VK_DOWN, 1 << 30);
    CHECK(GetFocus() == controls[4].hWnd);
    SendMessageA(controls[4].hWnd, WM_KEYDOWN, VK_UP, 0);
    CHECK(GetFocus() == controls[3].hWnd);
    set_menu_navigation(false);
    SendMessageA(controls[3].hWnd, WM_KEYDOWN, VK_UP, 1 << 30);
    CHECK(GetFocus() == controls[2].hWnd);
}

static void test_numeric_pace(void)
{
    set_menu_navigation(true);
    open_popup(2);
    MenuControl *width = g_apDialogControls[g_nDialogControlBase + 2];
    MenuControl *height = g_apDialogControls[g_nDialogControlBase + 3];
    SetFocus(width->hWnd);
    CHECK(rr95_display_menu_pad_blocked(width) && rr95_display_menu_pad_blocked(height));
    SendMessageA(width->hWnd, WM_KEYDOWN, VK_LEFT, 0);
    CHECK(!strcmp(rr95_display_menu_text(width->dwCtrlId), "Width: 640") && GetFocus() == width->hWnd);
    SendMessageA(width->hWnd, WM_KEYDOWN, VK_LEFT, 1 << 30);
    CHECK(!strcmp(rr95_display_menu_text(width->dwCtrlId), "Width: 640"));
    Sleep(260);
    SendMessageA(width->hWnd, WM_KEYDOWN, VK_LEFT, 1 << 30);
    CHECK(!strcmp(rr95_display_menu_text(width->dwCtrlId), "Width: 320") && GetFocus() == width->hWnd);
    SendMessageA(width->hWnd, WM_KEYDOWN, VK_DOWN, 0);
    CHECK(GetFocus() == height->hWnd);
    SendMessageA(height->hWnd, WM_KEYDOWN, VK_NUMPAD6, 0);
    CHECK(!strcmp(rr95_display_menu_text(height->dwCtrlId), "Height: 1440") && GetFocus() == height->hWnd);
    SendMessageA(height->hWnd, WM_KEYDOWN, VK_ESCAPE, 0);
    SendMessageA(height->hWnd, WM_KEYUP, VK_ESCAPE, 0);
    pump();
    CHECK(!g_bPopupBoxVisible && !g_nDialogCursorDepth && !rr95_display_menu_pad_blocked(width));
    set_menu_navigation(false);
}

static void test_options_layout(void)
{
    DeleteObject(g_pFontItemBold);
    g_pFontItemBold = CreateFontA(30, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, ANSI_CHARSET,
                                OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
                                DEFAULT_PITCH, "Arial Narrow");
    rr95_display_menu_prepare(MENU_SCREEN_RESTROOM);
    SwitchScreen(MENU_SCREEN_GRAPHICS);
    CHECK(g_aMenuScreens[MENU_SCREEN_GRAPHICS].pControls[0].dwCtrlId == RR95_OPTIONS_DISPLAY);
    CHECK(find_parent(0x71000000u) == 5);
    for (int method = 0; method < 3; ++method) cancel_popup(find_parent(0x71000000u), method, false, true);
    bike_available = true;
    for (int method = 0; method < 3; ++method) cancel_popup(find_parent(0x73000000u), method, false, true);
    for (int i = 0; i < g_aMenuScreens[MENU_SCREEN_GRAPHICS].nCount - 1; ++i) {
        MenuControl *control = &g_aMenuScreens[MENU_SCREEN_GRAPHICS].pControls[i];
        CHECK(control->dwCtrlId != 0x75000009u && control->dwCtrlId != 0x7500000au);
        CHECK(control->nY + control->nH <= 480);
    }
}

static void input_tick(const RRPadState *pad)
{
    rr95_gamepad_glyphs_pad(pad);
    Sleep(110);
    rr95_gamepad_glyphs_pad(pad);
}

static int __fastcall begin_input(MenuControl *control)
{
    rr95_gamepad_glyphs_begin(control);
    return 0;
}

static void test_gamepad_glyphs(void)
{
    for (int i = 0; i < CONTROL_LABEL_COUNT; ++i) { locale[256 + i] = "Action"; locale[160 + i] = ""; }
    locale[382] = "Keyboard defaults"; locale[383] = "Joystick defaults";
    for (int i = 0; i < CONTROL_CONFIG_COUNT; ++i) {
        MenuControl *c = &g_inputControls[i];
        *c = (MenuControl){0};
        c->dwCtrlId = i < 9 ? 256 + i : i == 9 ? 382 : i == 10 ? 383 : i == 11 ? 86 : 0;
        c->nY = 120 + i * 30; c->nW = 240; c->nH = 30; c->bEnabled = i < 12;
        c->pCallback = i < 9 ? (void *)begin_input : NULL;
        c->abNav[0] = c->abNav[1] = (BYTE)i;
        c->abNav[2] = c->abNav[5] = (BYTE)(i ? i - 1 : 11);
        c->abNav[3] = c->abNav[4] = (BYTE)(i == 11 ? 0 : i + 1);
        if (i >= 13) {
            c->dwCtrlId = 160 + i - 13;
            c->nX = 260; c->nY = 120 + (i - 13) * 30; c->nW = 360; c->dwFlags = 0x10000;
        }
    }
    g_aMenuScreens[MENU_SCREEN_INPUT] = (MenuScreenState){CONTROL_CONFIG_COUNT,g_inputControls,84,0,0};
    rr95_gamepad_glyphs_startup(g_shim.settings);
    for (int i = 0; i < RR_CONTROL_SLOTS; ++i) {
        g_aControlBindings[i * 2] = rr_pad_default_joystick[i];
        g_aControlBindings[i * 2 + 1] = (BYTE)(0x80 + i);
        g_aKeyboardDefaultBindings[i * 2 + 1] = (BYTE)(0x80 + i);
    }
    g_abControlByVk['Z'] = 'z';
    RRPadState pad = {.connected = true, .type = RR_PAD_TYPE_PS5, .id = 1, .name = "DualSense fixture"};
    rr95_gamepad_glyphs_pad(&pad);
    SwitchScreen(MENU_SCREEN_INPUT);
    MenuControl *input = g_aMenuScreens[MENU_SCREEN_INPUT].pControls;
    CHECK(g_dwDialogControlCount == CONTROL_CONFIG_COUNT && input == g_inputControls);
    for (int i = 0; i < 12; ++i) CHECK(input[i].nX == 0 && input[i].nY == 120 + i * 30 && input[i].nW == 240);
    SendMessageA(input[0].hWnd, WM_KEYDOWN, VK_LEFT, 0);
    SendMessageA(input[0].hWnd, WM_KEYDOWN, VK_RETURN, 0);
    SendMessageA(input[0].hWnd, WM_KEYUP, VK_RETURN, 0);
    CHECK(rr95_gamepad_glyphs_busy());
    input_tick(&pad);
    SendMessageA(input[0].hWnd, WM_KEYDOWN, 'Z', 0);
    SendMessageA(input[0].hWnd, WM_KEYUP, 'Z', 0);
    SendMessageA(input[0].hWnd, WM_KEYUP, VK_RETURN, 0);
    CHECK(g_aControlBindings[1] == 'z' && g_aControlBindings[0] == RR_JOY_RIGHT_TRIGGER);
    CHECK(GetFocus() == input[0].hWnd);
    input_tick(&pad);
    CHECK(!rr95_gamepad_glyphs_busy());
    SendMessageA(input[0].hWnd, WM_KEYDOWN, VK_DOWN, 0);
    CHECK(GetFocus() == input[1].hWnd);
    SendMessageA(input[1].hWnd, WM_KEYDOWN, VK_TAB, 0);
    CHECK(GetFocus() == input[2].hWnd);
    SendMessageA(input[15].hWnd, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(35, 5));
    SendMessageA(input[15].hWnd, WM_LBUTTONUP, 0, MAKELPARAM(35, 5));
    CHECK(rr95_gamepad_glyphs_busy());
    SendMessageA(input[2].hWnd, WM_KEYDOWN, VK_ESCAPE, 0);
    SendMessageA(input[2].hWnd, WM_KEYUP, VK_ESCAPE, 0);
    input_tick(&pad);
    CHECK(!rr95_gamepad_glyphs_busy() && g_aControlBindings[2 * 2 + 1] == 0x82);
    SendMessageA(input[15].hWnd, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(235, 5));
    SendMessageA(input[15].hWnd, WM_LBUTTONUP, 0, MAKELPARAM(235, 5));
    CHECK(rr95_gamepad_glyphs_busy());
    input_tick(&pad);
    pad.buttons = 1u << RR_PAD_DPAD_LEFT;
    rr95_gamepad_glyphs_pad(&pad);
    CHECK(g_aControlBindings[2 * 2] == 0x28 && g_aControlBindings[9 * 2] == 0x26 && g_aControlBindings[2 * 2 + 1] == 0x82);
    pad.buttons = 0;
    input_tick(&pad);
    CHECK(!rr95_gamepad_glyphs_busy());
    SwitchScreen(MENU_SCREEN_GRAPHICS);
    CHECK(!rr95_gamepad_glyphs_busy());
}

static int mixer_event_index, mixer_captured_calls;
static const RREvent mixer_events[] = {
    {.type = RR_EVENT_MOUSE_DOWN, .data.button = {RR_MOUSE_LEFT, 1392, 468}},
    {.type = RR_EVENT_MOUSE_MOVE, .data.motion = {1640, 1000, 0, 0}},
    {.type = RR_EVENT_MOUSE_UP, .data.button = {RR_MOUSE_LEFT, 1392, 1000}}
};

static RRStatus mixer_poll_event(RRPlatform *platform, RREvent *out, bool *has_event)
{
    (void)platform;
    *has_event = mixer_event_index < 3;
    if (*has_event) *out = mixer_events[mixer_event_index++];
    return RR_OK;
}

static RRStatus mixer_window_to_logical(RRRenderer *renderer, float x, float y, float *out_x, float *out_y)
{
    (void)renderer;
    *out_x = y >= 444 && y < 494 ? x / 2 - 220 : -1;
    *out_y = y / 2;
    return RR_OK;
}

static RRStatus mixer_window_to_control(RRRenderer *renderer, const RRRect *control, float x, float y,
                                        float *out_x, float *out_y)
{
    (void)renderer;
    CHECK(control->x == 236 && control->y == 222 && control->width == 400 && control->height == 25);
    ++mixer_captured_calls;
    *out_x = x / 2 - 220;
    *out_y = y / 2;
    return RR_OK;
}

static void test_mixer_native_batch(MenuControl *row)
{
    const RRPlatformApi *previous_platform = g_shim.platform_api;
    const RRRendererApi *previous_renderer = g_shim.renderer_api;
    RRRenderer *previous = g_shim.renderer;
    RRPlatformApi platform = *previous_platform;
    platform.poll_event = mixer_poll_event;
    RRRendererApi renderer = {.window_to_logical = mixer_window_to_logical,
                              .window_to_control = mixer_window_to_control};
    g_shim.platform_api = &platform;
    g_shim.renderer_api = &renderer;
    g_shim.renderer = (RRRenderer *)(uintptr_t)1;
    mixer_event_index = mixer_captured_calls = 0;
    shim_pump_platform_events();
    CHECK(mixer_event_index == 3 && !shim_window_captured());
    pump();
    CHECK(mixer_captured_calls >= 2 && !shim_window_captured());
    CHECK(g_aMixerRows[0][4] == 50 && !g_aMixerRows[0][5] && GetFocus() == row->hWnd);
    g_shim.renderer = previous;
    g_shim.renderer_api = previous_renderer;
    g_shim.platform_api = previous_platform;
}

static void test_mixer_mouse(void)
{
    const char *names[] = {"Mute", "Master volume", "Interface volume", "Game music", "Sound effects",
                           "Player's engine", "Other engines", "Police siren"};
    for (int i = 0; i < 8; ++i) locale[209 + i] = (char *)names[i];
    int focus_draws = mixer_focus_draws;
    CHECK(rr95_sound_mix_open(NULL));
    /* Focus clears the old help box; redraw Master after the help has moved. */
    CHECK(mixer_focus_draws == focus_draws + 2);
    MenuControl *row = g_apDialogControls[g_nDialogControlBase + 1];
    HWND done = g_apDialogControls[g_nDialogControlBase + 10]->hWnd;
    int saves = mix_saves;
    test_mixer_native_batch(row);
    PostMessageA(row->hWnd, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(240, 12));
    PostMessageA(done, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM((WORD)-100, 12));
    pump();
    CHECK(g_aMixerRows[0][4] == 0 && shim_window_captured() == row->hWnd && !g_aMixerRows[0][5]);
    PostMessageA(done, WM_LBUTTONUP, 0, MAKELPARAM(350, 12));
    pump();
    CHECK(g_aMixerRows[0][4] == 100 && !shim_window_captured() && g_bPopupBoxVisible && mix_saves == saves);
    SendMessageA(row->hWnd, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(240, 12));
    SendMessageA(row->hWnd, WM_LBUTTONUP, 0, MAKELPARAM(240, 12));
    CHECK(g_aMixerRows[0][4] == 50 && !g_aMixerRows[0][5]);
    SendMessageA(row->hWnd, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(380, 12));
    SendMessageA(row->hWnd, WM_LBUTTONUP, 0, MAKELPARAM(380, 12));
    CHECK(g_aMixerRows[0][5] == 1); /* Mute text, not only the checkbox. */
    SendMessageA(row->hWnd, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(310, 12));
    SendMessageA(row->hWnd, WM_LBUTTONUP, 0, MAKELPARAM(310, 12));
    CHECK(g_aMixerRows[0][5] == 1 && g_aMixerRows[0][4] == 50);
    for (int i = 1; i <= 9; ++i) {
        MenuControl *control = g_apDialogControls[g_nDialogControlBase + i];
        SendMessageA(control->hWnd, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(350, 12));
        SendMessageA(control->hWnd, WM_LBUTTONUP, 0, MAKELPARAM(350, 12));
    }
    CHECK(menu_muted && pedestrian_muted && video_muted && video_level == 80);
    SendMessageA(row->hWnd, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(240, 12));
    shim_window_capture(done);
    CHECK(shim_window_captured() == done);
    shim_window_capture(NULL);
    SendMessageA(row->hWnd, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(280, 12));
    CHECK(g_aMixerRows[0][4] == 50);
    SendMessageA(GetFocus(), WM_KEYDOWN, VK_ESCAPE, 0);
    SendMessageA(GetFocus(), WM_KEYUP, VK_ESCAPE, 0);
    CHECK(!g_bPopupBoxVisible && !shim_window_captured() && !menu_muted && !pedestrian_muted && !video_muted);
    CHECK(g_aMixerRows[0][4] == 100 && !g_aMixerRows[0][5] && mix_saves == saves);
}

static void test_category_navigation(void)
{
    MenuControl input[CONTROL_CONFIG_COUNT];
    memcpy(input, g_inputControls, sizeof input);
    DeleteObject(g_pFontItemBold);
    g_pFontItemBold = CreateFontA(24, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, ANSI_CHARSET,
        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY, DEFAULT_PITCH, "Arial Narrow");
    g_graphicsControls[6].dwFlags |= CONTROL_CANCEL;
    music_enabled = videos_enabled = opponents_on = bike_available = true;
    rr95_display_menu_prepare(MENU_SCREEN_RESTROOM);
    SwitchScreen(MENU_SCREEN_GRAPHICS);
    for (int method = 0; method < 3; ++method) {
        for (int category = 0; category < 4; ++category) {
            MenuScreenState *screen = &g_aMenuScreens[MENU_SCREEN_GRAPHICS];
            CHECK(screen->nCount == 8 && screen->pControls[category].dwCtrlId == RR95_OPTIONS_DISPLAY + (unsigned)category);
            HWND selected = screen->pControls[category].hWnd;
            SetFocus(selected);
            SendMessageA(selected, WM_KEYDOWN, VK_RETURN, 0);
            SendMessageA(selected, WM_KEYUP, VK_RETURN, 0);
            pump();
            CHECK(!g_bPopupBoxVisible && !g_nDialogControlBase);
            CHECK(!strcmp(rr95_display_menu_heading(394), rr95_options_categories_text(RR95_OPTIONS_DISPLAY + category)));
            CHECK(g_pFocusedDialogItem == &screen->pControls[0]);
            MenuControl *done = &screen->pControls[screen->nCount - 2];
            CHECK(done->dwCtrlId == RR95_OPTIONS_DONE && (done->dwFlags & CONTROL_CANCEL));
            if (!method) {
                SendMessageA(done->hWnd, WM_LBUTTONDOWN, MK_LBUTTON, 0);
                SendMessageA(done->hWnd, WM_LBUTTONUP, 0, 0);
            } else {
                HWND target = method == 1 ? done->hWnd : GetFocus();
                WPARAM key = method == 1 ? VK_RETURN : VK_ESCAPE;
                SetFocus(target);
                SendMessageA(target, WM_KEYDOWN, key, 0);
                SendMessageA(target, WM_KEYUP, key, 0);
            }
            pump();
            CHECK(screen->nCount == 8 && screen->pControls[0].dwCtrlId == RR95_OPTIONS_DISPLAY);
            CHECK(g_pFocusedDialogItem == &screen->pControls[category] && GetFocus() == screen->pControls[category].hWnd);
            CHECK(!strcmp(rr95_display_menu_heading(394), rr_display_text(RR_TEXT_OPTIONS)));
        }
    }
    cancel_popup(find_parent(0x71000000u), 2, false, true);
    HandleDialogCommand(g_apDialogControls[0]);
    CHECK(!strcmp(rr95_display_menu_heading(394), "Display"));
    const uint32_t display_popups[] = {0x70000000u, 0x70000001u, 0x70000002u, 0x7e000008u, RR95_OPTIONS_WIDESCREEN,
        0x7e000000u, RR95_OPTIONS_MENU_ART, RR95_OPTIONS_HIGH_RES_FONT, 0x79000000u};
    const int display_choices[] = {6, 5, 3, 7, 3, 5, 3, 3, 5};
    for (unsigned i = 0; i < sizeof display_popups / sizeof display_popups[0]; ++i)
        cancel_popup(find_parent(display_popups[i]), 2, false, true);
    const uint32_t languages[] = {0x409, 0x407, 0x40c, 0x410, 0x40a, 0x40b};
    for (unsigned language = 0; language < 6; ++language) {
        rr95_display_locale_loaded(languages[language], (void *)(uintptr_t)1);
        for (unsigned i = 0; i < sizeof display_popups / sizeof display_popups[0]; ++i) {
            int parent = find_parent(display_popups[i]);
            open_popup(parent);
            HWND previous = g_hPopupPreviousFocus;
            CHECK(g_nDialogLastControl - g_nDialogControlBase + 1 == display_choices[i]);
            CHECK(g_nDialogLastControl < DIALOG_WINDOW_COUNT);
            for (int c = g_nDialogControlBase + 1; c <= g_nDialogLastControl; ++c) {
                MenuControl *choice = g_apDialogControls[c];
                CHECK(choice && rr95_display_menu_control(g_ahDlgWindows[c]) == choice);
                CHECK(choice && *rr95_display_menu_text(choice->dwCtrlId));
                CHECK(choice && choice->nY + choice->nH <= 480 && choice->nX + choice->nW <= 640);
            }
            HWND removed = g_pFocusedDialogItem->hWnd;
            HandleDialogCommand(g_apDialogControls[g_nDialogControlBase]);
            pump();
            check_closed(previous, removed);
        }
    }
    rr95_display_locale_loaded(0x409, (void *)(uintptr_t)1);
    HandleDialogCommand(g_apDialogControls[find_parent(RR95_OPTIONS_DONE)]);
    HandleDialogCommand(g_apDialogControls[3]);
    CHECK(!strcmp(rr95_display_menu_heading(394), "Videos"));
    for (int showroom = 0; showroom < 2; ++showroom) {
        int parent = find_parent(showroom ? 0x7200000bu : 0x7200000au);
        videos_choice = 1;
        showroom_choice = 0;
        open_popup(parent);
        HWND previous = g_hPopupPreviousFocus;
        CHECK(g_nDialogLastControl == g_nDialogControlBase + (showroom ? 3 : 4));
        CHECK(!rr95_display_menu_key(g_pFocusedDialogItem, WM_KEYDOWN, VK_RIGHT));
        CHECK(!rr95_display_menu_mouse(g_pFocusedDialogItem, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(200, 20)));
        CHECK(videos_choice == 1 && showroom_choice == 0);
        SendMessageA(GetFocus(), WM_KEYDOWN, VK_DOWN, 0);
        MenuControl *choice = g_pFocusedDialogItem;
        HWND removed = choice->hWnd;
        CHECK(choice->nNextScreen == (showroom ? 2 : 3));
        SendMessageA(choice->hWnd, WM_KEYDOWN, VK_RETURN, 0);
        PostMessageA(choice->hWnd, WM_KEYUP, VK_RETURN, 0);
        PostMessageA(choice->hWnd, WM_KEYUP, VK_RETURN, 0);
        pump();
        check_closed(previous, removed);
        CHECK(videos_choice == (showroom ? 1 : 2) && showroom_choice == (showroom ? 1 : 0));
        open_popup(parent);
        choice = g_apDialogControls[g_nDialogControlBase + 1];
        removed = choice->hWnd;
        CHECK(choice->nNextScreen == 1 && rr95_display_menu_help_format(choice) == 0x4850);
        SendMessageA(choice->hWnd, WM_LBUTTONDOWN, MK_LBUTTON, 0);
        PostMessageA(choice->hWnd, WM_LBUTTONUP, 0, 0);
        PostMessageA(choice->hWnd, WM_LBUTTONUP, 0, 0);
        pump();
        check_closed(previous, removed);
        CHECK(videos_choice == (showroom ? 1 : 0) && showroom_choice == 0);
        cancel_popup(parent, 2, false, true);
    }
    videos_missing = 2;
    videos_choice = 1;
    int parent = find_parent(0x7200000au);
    open_popup(parent);
    MenuControl *missing = g_apDialogControls[g_nDialogControlBase + 3];
    CHECK(missing->dwCtrlId == 0x72000004u && !missing->bEnabled && !IsWindowEnabled(missing->hWnd));
    SendMessageA(missing->hWnd, WM_LBUTTONDOWN, MK_LBUTTON, 0);
    SendMessageA(missing->hWnd, WM_LBUTTONUP, 0, 0);
    pump();
    CHECK(g_bPopupBoxVisible && videos_choice == 1);
    SetFocus(g_apDialogControls[g_nDialogControlBase + 2]->hWnd);
    SendMessageA(GetFocus(), WM_KEYDOWN, VK_DOWN, 0);
    CHECK(g_pFocusedDialogItem == g_apDialogControls[g_nDialogControlBase + 4]);
    SendMessageA(GetFocus(), WM_KEYDOWN, VK_UP, 0);
    CHECK(g_pFocusedDialogItem == g_apDialogControls[g_nDialogControlBase + 2]);
    HandleDialogCommand(g_apDialogControls[g_nDialogControlBase]);
    videos_missing = 0;
    showroom_missing = 7;
    showroom_choice = 2;
    parent = find_parent(0x7200000bu);
    open_popup(parent);
    HWND previous = g_hPopupPreviousFocus;
    CHECK(g_nDialogLastControl == g_nDialogControlBase + 4);
    for (int i = 1; i <= 3; ++i) {
        MenuControl *choice = g_apDialogControls[g_nDialogControlBase + i];
        CHECK(!choice->bEnabled && !IsWindowEnabled(choice->hWnd) && choice->dwCtrlId == 0x7200000du + i);
    }
    MenuControl *done = g_apDialogControls[g_nDialogLastControl];
    HWND removed = done->hWnd;
    CHECK(done->dwCtrlId == RR95_OPTIONS_DONE && g_pFocusedDialogItem == done);
    SendMessageA(done->hWnd, WM_KEYDOWN, VK_DOWN, 0);
    CHECK(g_pFocusedDialogItem == done);
    SendMessageA(done->hWnd, WM_KEYDOWN, VK_RETURN, 0);
    SendMessageA(done->hWnd, WM_KEYUP, VK_RETURN, 0);
    pump();
    check_closed(previous, removed);
    CHECK(showroom_choice == 2);
    showroom_missing = 0;
    HandleDialogCommand(g_apDialogControls[find_parent(RR95_OPTIONS_DONE)]);
    CHECK(!memcmp(input, g_inputControls, sizeof input));
    music_enabled = videos_enabled = opponents_on = bike_available = false;
    SwitchScreen(MENU_SCREEN_GRAPHICS);
    puts("Native category entry, mouse/Enter/Escape Done navigation, focus restoration and independent video selectors checked.");
}

typedef struct QueueWorker {
    HANDLE ready;
    UINT received;
} QueueWorker;

static DWORD WINAPI queue_worker(void *context)
{
    QueueWorker *worker = context;
    MSG msg;
    PeekMessageA(&msg, NULL, 0, 0, PM_NOREMOVE);
    SetEvent(worker->ready);
    if (GetMessageA(&msg, NULL, 0, 0)) worker->received = msg.message;
    return 0;
}

static void test_thread_queues(void)
{
    enum { THREADS = 48 };
    int delivered = 0;
    for (int i = 0; i < THREADS; ++i) {
        QueueWorker worker = {CreateEventA(NULL, FALSE, FALSE, NULL), 0};
        DWORD id = 0;
        HANDLE thread = CreateThread(NULL, 0, queue_worker, &worker, 0, &id);
        bool ready = thread && WaitForSingleObject(worker.ready, 2000) == WAIT_OBJECT_0;
        bool posted = ready && PostThreadMessageA(id, WM_USER + 1, 0, 0) &&
                      PostThreadMessageA(id, WM_USER + 2, 0, 0);
        bool finished = thread && WaitForSingleObject(thread, 2000) == WAIT_OBJECT_0;
        CloseHandle(worker.ready);
        if (!posted || !finished || worker.received != WM_USER + 1) {
            fprintf(stderr, "thread %d of %d lost its message queue\n", i + 1, THREADS);
            break;
        }
        CloseHandle(thread);
        ++delivered;
    }
    CHECK(delivered == THREADS);
    CHECK(!PostThreadMessageA(0, WM_USER, 0, 0));
    MSG msg;
    CHECK(PostThreadMessageA(GetCurrentThreadId(), WM_USER + 3, 0, 0));
    CHECK(PeekMessageA(&msg, NULL, WM_USER + 3, WM_USER + 3, PM_REMOVE) && msg.message == WM_USER + 3);
    printf("Message queues of %d short-lived threads recycled.\n", delivered);
}

int main(int argc, char **argv)
{
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    bool reproduce = argc > 1 && !strcmp(argv[1], "--reproduce");
    const char *path = argc > 1 && !reproduce ? argv[1] : "menu-runtime.ini";
    _putenv("SDL_VIDEO_DRIVER=offscreen");
    _putenv("SDL_AUDIO_DRIVER=dummy");
    rr_display_defaults(&g_shim.display);
    g_shim.display.window.fullscreen = false;
    CHECK(rr_settings_open(path, &g_shim.settings) == RR_OK);
    set_menu_navigation(false);
    CHECK(rr_display_save(g_shim.settings, &g_shim.display) == RR_OK);
    RRPlatformApi platform = *rr_platform_sdl3();
    platform.display_count = display_count;
    platform.display_info = display_info;
    g_shim.platform_api = &platform;
    g_shim.main_thread = g_dwMainThreadId = GetCurrentThreadId();
    RRPlatformDesc desc = {"."};
    CHECK(platform.initialize(&desc, &g_shim.platform) == RR_OK);
    g_shim.start_ms = platform.ticks_ms(g_shim.platform);
    g_pFontItemBold = CreateFontA(20, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, ANSI_CHARSET,
                                OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
                                DEFAULT_PITCH, "Arial Narrow");
    WNDCLASSA root = {0}, button = {0};
    root.lpfnWndProc = root_proc;
    root.lpszClassName = "MenuRuntimeRoot";
    button.lpfnWndProc = MainDialogProc;
    button.lpszClassName = "RashButton";
    button.cbWndExtra = 2;
    CHECK(RegisterClassA(&root) && RegisterClassA(&button));
    g_dwMainWindow = CreateWindowExA(0, root.lpszClassName, "Popup regression", WS_VISIBLE,
                                   0, 0, 640, 480, NULL, NULL, NULL, NULL);
    CHECK(g_dwMainWindow != NULL);
    if (!g_dwMainWindow) return 2;
    for (int i = 0; i < DIALOG_WINDOW_COUNT; ++i) {
        g_ahDlgWindows[i] = CreateWindowExA(0, button.lpszClassName, "", WS_CHILD | WS_VISIBLE | WS_DISABLED,
                                         0, 0, 0, 0, g_dwMainWindow, (HMENU)(uintptr_t)i, NULL, NULL);
        CHECK(g_ahDlgWindows[i] != NULL);
        SetWindowWord(g_ahDlgWindows[i], 0, (WORD)i);
    }
    for (int i = 0; i < 8; ++i) {
        g_graphicsControls[i].nW = 180;
        g_graphicsControls[i].nH = 48;
        g_graphicsControls[i].nY = 134 + i * 48;
        g_graphicsControls[i].bEnabled = i < 7;
    }
    g_graphicsControls[0].dwCtrlId = 72;
    g_graphicsControls[1].dwCtrlId = 396;
    g_graphicsControls[3].dwCtrlId = 431;
    g_graphicsControls[6].dwCtrlId = 86;
    rr95_display_menu_prepare(MENU_SCREEN_GRAPHICS);
    MenuScreenState *screen = &g_aMenuScreens[MENU_SCREEN_GRAPHICS];
    g_dwDialogControlCount = screen->nCount;
    g_nDialogLastControl = screen->nCount - 1;
    for (int i = 0; i < screen->nCount; ++i) {
        g_apDialogControls[i] = &screen->pControls[i];
        screen->pControls[i].hWnd = g_ahDlgWindows[i];
        MoveWindow(g_ahDlgWindows[i], screen->pControls[i].nX, screen->pControls[i].nY,
                   screen->pControls[i].nW, screen->pControls[i].nH, FALSE);
        EnableWindow(g_ahDlgWindows[i], screen->pControls[i].bEnabled);
    }
    HWND unused = g_ahDlgWindows[DIALOG_WINDOW_COUNT - 1];
    CHECK(rr95_display_menu_control(NULL) == NULL);
    SetWindowWord(unused, 0, DIALOG_WINDOW_COUNT);
    CHECK(rr95_display_menu_control(unused) == NULL);
    SendMessageA(unused, WM_SETFOCUS, 0, 0);
    SetWindowWord(unused, 0, 0xffff);
    CHECK(rr95_display_menu_control(unused) == NULL);
    SetWindowWord(unused, 0, DIALOG_WINDOW_COUNT - 1);
    if (reproduce) {
        fprintf(stderr, "Reproducing queued mouse-up after Cancel clears popup controls.\n");
        cancel_popup(find_parent(0x70000000u), 0, false, true);
    } else {
        test_result_rows();
        test_quick_chat_cursor();
        test_mixer_mouse();
        test_selector_rendering();
        test_language_selector();
        test_units_selector();
        test_video_popup();
        test_music_popup();
        test_hq_popup();
        test_effects_popup();
        test_feature_popups();
        test_frame_limit_popup();
        const uint32_t parents[] = {0x70000000u, 0x78000000u, 0x7c000000u, 0x70000001u,
                                    0x70000002u, 0x71000000u, 0x7b000000u, 0x75000002u, 0x75000004u};
        for (unsigned i = 0; i < sizeof parents / sizeof parents[0]; ++i)
            for (int method = 0; method < 3; ++method)
                cancel_popup(find_parent(parents[i]), method, false, true);
        cancel_popup(find_parent(0x70000001u), 0, true, true);
        cancel_popup(find_parent(0x71000000u), 2, true, true);
        for (int i = 0; i < 20; ++i)
            cancel_popup(find_parent(parents[i % (sizeof parents / sizeof *parents)]), i % 3, false, true);
        test_gamepad_glyphs();
        test_held_pace();
        test_numeric_pace();
        test_options_layout();
        test_category_navigation();
        test_thread_queues();
    }
    RRDisplaySettings saved;
    CHECK(rr_display_load(g_shim.settings, &saved) == RR_OK);
    CHECK(saved.window.width == 1280 && saved.window.height == 960 && !saved.window.fullscreen);
    CHECK(saved.window.monitor == 0 && !saved.integer_scaling);
    DestroyWindow(g_dwMainWindow);
    shim_window_shutdown();
    platform.shutdown(g_shim.platform);
    DeleteObject(g_pFontItemBold);
    CHECK(rr_settings_close(g_shim.settings) == RR_OK);
    remove(path);
    puts("Real popup teardown, stale input, focus restoration and Cancel persistence checked.");
    return failures ? 1 : 0;
}
