#include "display_options.h"
#include "display_strings.h"
#include "../compat/display_menu_bridge.h"
#include "../shim/shim.h"
#include "MENUINPUT.H"
#include "INPUT.H"
#include "GRAPHICSUI.H"
#include "SCREENSTATE.H"
#include "../features/odometer.h"
#include "../features/language.h"
#include "../features/anniversary_videos.h"
#include "../features/showroom_videos.h"
#include "../features/widescreen.h"
#include "../features/bike_colors.h"
#include "../features/cop_frequency.h"
#include "../features/rider_colors.h"
#include "../features/rider_colors_screen.h"
#include "../features/achievements_runtime.h"
#include "../features/achievements_screen.h"
#include "../features/cop_aggression.h"
#include "../features/rider_aggression.h"
#include "../features/race_music.h"
#include "../features/cd_player.h"
#include "../features/ps1_music.h"
#include "../features/ps1_engines.h"
#include "../features/rev_at_start.h"
#include "../features/siren_3do.h"
#include "../features/hq_music.h"
#include "../features/hq_effects.h"
#include "../features/skip_intro_credits.h"
#include "../features/background_play.h"
#include "../features/opponents.h"
#include "../features/sound_mix.h"
#include "../features/sharp_text.h"
#include "../features/options_shadow.h"
#include "../features/options_categories.h"
#include "../features/gamepad_glyphs.h"
#include "../features/ps1_controls.h"
#include "../features/vibration.h"
#include "../features/taunt.h"
#include "../features/frame_limit.h"
#include "../features/clouds.h"
#include "../features/sky_gradient.h"
#include "../features/distance_haze.h"
#include "../features/race_picture.h"
#include "../features/vsync.h"
#include "../features/race_resolution.h"
#include "../features/race_detail.h"
#include "../features/draw_distance.h"
#include "../features/full_color_twin.h"
#include "../features/full_color_sky.h"
#include "../features/bike_shadows.h"
#include "../features/course_map.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    LABEL_WINDOW = 0x70000000, LABEL_MONITOR, LABEL_SCALING, HELP_WINDOW, HELP_MONITOR, HELP_SCALING,
    LABEL_MODE, LABEL_WIDTH, LABEL_HEIGHT, LABEL_APPLY, LABEL_CANCEL, LABEL_INTEGER, LABEL_FIT,
    LABEL_PREVIOUS, LABEL_NEXT, LABEL_DISPLAY_BASE,
    LABEL_WIDESCREEN = LABEL_DISPLAY_BASE + 8, LABEL_MENU_ART, HELP_WIDESCREEN, HELP_MENU_ART,
    LABEL_HIGH_RES_FONT, HELP_HIGH_RES_FONT, MONITORS_PER_PAGE = 2
};

enum { LABEL_LANGUAGE = 0x71000000, HELP_LANGUAGE, LABEL_LANGUAGE_VALUE, LABEL_LANGUAGE_PREVIOUS, LABEL_LANGUAGE_NEXT,
       LABEL_UNITS, LABEL_UNITS_VALUE, LABEL_UNITS_PREVIOUS, LABEL_UNITS_NEXT,
       LABEL_LANGUAGE_CAPTION, LABEL_UNITS_CAPTION };
enum { LABEL_VIDEOS = 0x72000000, HELP_VIDEOS, LABEL_VIDEO_OFF, LABEL_VIDEO_STANDARD,
       LABEL_VIDEO_HI_RES, LABEL_VIDEO_UPSCALED, HELP_VIDEO_OFF, HELP_VIDEO_STANDARD,
       HELP_VIDEO_HI_RES, HELP_VIDEO_UPSCALED, LABEL_CUTSCENES, LABEL_SHOWROOM_VIDEOS, LABEL_VIDEO_DONE,
       HELP_VIDEO_SLIDER, LABEL_SHOWROOM_ORIGINAL, LABEL_SHOWROOM_RESTORED, LABEL_SHOWROOM_UPSCALED };
enum { LABEL_BIKE_COLORS = 0x73000000, HELP_BIKE_COLORS, LABEL_BIKE_COLORS_BASE };
enum { HELP_COP_FREQUENCY = 0x6f000001 };
enum { LABEL_RIDER_COLORS = 0x73000100, HELP_RIDER_COLORS };
enum { LABEL_ACHIEVEMENTS = 0x6c000000, HELP_ACHIEVEMENTS };
enum { HELP_COP_AGGRESSION = 0x6e000001 };
enum { LABEL_COPS = 0x6f000100, HELP_COPS, LABEL_COPS_FREQUENCY, LABEL_COPS_AGGRESSION };
static const char *const cops_words[6][2] = {
    {"Cops", "How often cops show up and how hard they chase you."},
    {"Polizei", "Wie oft Polizisten auftauchen und wie hart sie dich jagen."},
    {"Flics", "La fréquence des flics et leur acharnement à vous poursuivre."},
    {"Polizia", "Quanto spesso arriva la polizia e quanto ti insegue."},
    {"Policía", "Con qué frecuencia aparece la policía y cuánto te persigue."},
    {"Poliisit", "Kuinka usein poliiseja tulee ja kuinka kovaa ne jahtaavat."}
};
enum { LABEL_RIDER_AGGRESSION = 0x6d000000, HELP_RIDER_AGGRESSION, LABEL_RIDER_AGGRESSION_BASE };
enum { LABEL_RACE_MUSIC = 0x74000000, HELP_RACE_MUSIC, LABEL_PC_MIDI, LABEL_3DO_MUSIC,
       HELP_PC_MIDI, HELP_3DO_MUSIC, LABEL_BAND_SONGS, HELP_BAND_SONGS, LABEL_PS1_MUSIC, HELP_PS1_MUSIC };
enum { LABEL_OPTIONS = 0x75000000, HELP_OPTIONS, LABEL_SKIP_INTRO, HELP_SKIP_INTRO,
       LABEL_BACKGROUND_GAME, HELP_BACKGROUND_GAME, LABEL_OFF, LABEL_ON, HELP_FEATURE_ERROR,
       LABEL_MORE_OPTIONS, LABEL_PREVIOUS_OPTIONS, HELP_OPTIONS_PAGE };
enum { LABEL_OPPONENTS = 0x76000000, HELP_OPPONENTS, LABEL_START, HELP_START, LABEL_OPPONENTS_EXACT,
       LABEL_START_ORIGINAL, LABEL_START_FIRST, LABEL_START_LAST, LABEL_START_EXACT, LABEL_OPPONENTS_STOP };
enum { LABEL_MIX = 0x77000000, HELP_MIX = 0x77000010, LABEL_MIX_DONE = 0x77000020, HELP_MIX_DONE,
       MIX_ROWS = 9, MIX_MENU_MUSIC = -1, MIX_PEDESTRIANS = -2, MIX_VIDEOS = -3, MIX_STEP = 1,
       MIX_LEFT = 236, MIX_TOP = 222, MIX_ROW_HEIGHT = 25, MIX_ROW_WIDTH = 400, MIX_SCREEN_WIDTH = 640,
       MIX_TRACK_LEFT = 184, MIX_TRACK_RIGHT = 296, MIX_VALUE_LEFT = 298, MIX_VALUE_RIGHT = 336,
       MIX_MUTE_LEFT = 344, MIX_MUTE_GAP = 18, MIX_SHADOW = 2 };
enum { LABEL_HQ_MUSIC = 0x78000000, HELP_HQ_MUSIC, LABEL_HQ_ORIGINAL, LABEL_HQ_HIGH };
enum { LABEL_FRAME_LIMIT = 0x79000000, HELP_FRAME_LIMIT, LABEL_FRAME_30, LABEL_FRAME_60, LABEL_FRAME_120,
       HELP_FRAME_30, HELP_FRAME_60, HELP_FRAME_120, ERROR_FRAME_LIMIT };
enum { LABEL_ENGINE_SOUND = 0x7b000000, HELP_ENGINE_SOUND, LABEL_PC_SOUND, LABEL_PS1_SOUND, HELP_PC_SOUND, HELP_PS1_SOUND };
enum { LABEL_REV_AT_START = 0x7b000010, HELP_REV_AT_START, LABEL_REV_BASE };
enum { LABEL_SIREN = 0x81000000, HELP_SIREN, LABEL_PC_SIREN, LABEL_3DO_SIREN, HELP_PC_SIREN, HELP_3DO_SIREN };
enum { LABEL_HQ_EFFECTS = 0x7c000000, HELP_HQ_EFFECTS, LABEL_EFFECTS_ORIGINAL, LABEL_EFFECTS_HIGH };
enum { LABEL_VSYNC = 0x7c000100, HELP_VSYNC };
enum { LABEL_SKY = 0x7e000000, HELP_SKY, LABEL_SKY_STYLE, HELP_SKY_STYLE, LABEL_SKY_CLOUDS, HELP_SKY_CLOUDS,
       LABEL_SKY_DONE, HELP_SKY_DONE, LABEL_RACE_PICTURE, HELP_RACE_PICTURE, LABEL_CRISP, LABEL_SMOOTH,
       LABEL_BIKE_SHADOWS, HELP_BIKE_SHADOWS, LABEL_SHADOWS_SOLID, LABEL_SHADOWS_3DO,
       LABEL_INSET_CLASSIC, LABEL_INSET_WIDE, HELP_RESOLUTION, LABEL_SKY_HAZE, HELP_SKY_HAZE,
       HELP_RACE_PICTURE_MENU, LABEL_PICTURE_FILTER, LABEL_FULL_RACE_DETAIL, HELP_FULL_RACE_DETAIL,
       LABEL_RACE_COLORS, HELP_RACE_COLORS, LABEL_SKY_FILTER, HELP_SKY_FILTER,
       LABEL_DRAW_DISTANCE, HELP_DRAW_DISTANCE, LABEL_540P, LABEL_720P, LABEL_1080P, LABEL_LOOK_LAST = LABEL_1080P };
enum { NATIVE_RESOLUTION_HELP = 73, NATIVE_LOW_RES = 88, NATIVE_HIGH_RES = 89 };
enum { LABEL_COURSE_MAP = 0x7f000000, HELP_COURSE_MAP, LABEL_MAP_WHOLE, LABEL_MAP_RACE, HELP_MAP_WHOLE, HELP_MAP_RACE };
enum { LABEL_ODOMETER = 0x7f000100, HELP_ODOMETER, LABEL_ODO_RIDDEN, LABEL_ODO_REMAINING };
static const char *const odometer_words[6][4] = {
    {"Odometer", "What the dashboard counts during a race.", "Distance Ridden", "Distance Remaining"},
    {"Streckenzähler", "Was das Armaturenbrett im Rennen zählt.", "Gefahrene Strecke", "Reststrecke"},
    {"Compteur", "Ce que le tableau de bord compte pendant la course.", "Distance parcourue", "Distance restante"},
    {"Contachilometri", "Cosa conta il cruscotto durante la gara.", "Distanza percorsa", "Distanza rimanente"},
    {"Cuentakilómetros", "Lo que cuenta el salpicadero durante la carrera.", "Distancia recorrida", "Distancia restante"},
    {"Matkamittari", "Mitä mittaristo laskee kisan aikana.", "Ajettu matka", "Jäljellä oleva matka"}
};
enum { POPUP_NONE, POPUP_WINDOW, POPUP_MONITOR, POPUP_SCALING, POPUP_LANGUAGE,
       POPUP_BIKE_COLORS, POPUP_RACE_MUSIC, POPUP_SKIP_INTRO, POPUP_BACKGROUND_GAME, POPUP_ODOMETER, POPUP_OPPONENTS, POPUP_START,
       POPUP_SOUND_MIX, POPUP_HQ_MUSIC, POPUP_FRAME_LIMIT, POPUP_ENGINE_SOUND, POPUP_HQ_EFFECTS,
       POPUP_WIDESCREEN, POPUP_MENU_ART, POPUP_HIGH_RES_FONT, POPUP_CUTSCENES, POPUP_SHOWROOM, POPUP_SKY,
       POPUP_RACE_PICTURE, POPUP_COPS, POPUP_BIKE_SHADOWS, POPUP_RESOLUTION, POPUP_REV_AT_START, POPUP_SIREN,
       POPUP_RIDER_AGGRESSION, POPUP_COURSE_MAP, POPUP_CD_PLAYER };
enum { CD_ROW_MODE = 1, CD_ROW_BIND, CD_ROW_NOISE, CD_ROW_SETTINGS, CD_ROW_SONG, CD_ROW_DONE, CD_ROWS };
enum { MAX_OPTIONS = 19, BASE_OPTIONS = 6, FIRST_PAGE_OPTIONS = 8, POPUP_ROWS = 16, EDIT_ACTION = -3, STOP_COLUMNS = 4 };
static const int opponent_stops[] = {0, 1, 3, 5, 10, 14, 20, 30, 50, 100, 150, 200, 250};
static const int stop_priority[] = {14, 0, 250, 1, 50, 100, 5, 20, 10, 200, 3, 30, 150};
enum { STOP_COUNT = sizeof opponent_stops / sizeof opponent_stops[0] };
static int shown_stops[STOP_COUNT], shown_stop_count;
static MenuControl graphics[MAX_OPTIONS + 1];
static MenuControl *graphics_controls = graphics;
static int graphics_rows, bike_row, rev_row, music_row, language_row, feature_row, opponents_row, start_row, cop_row,
    rider_aggression_row;
static RROptionsPage options_page;
static int window_row = 2, video_parent = 3;
static int monitor_row = 5, scaling_row = 6, frame_row;
static char exact_label[48], place_label[48], last_label[48];
static char stop_labels[STOP_COUNT][8], number_text[8];
extern MenuControl g_restroomControls[];
static MenuControl original_video;
static bool video_remembered;
static RRLanguage language_draft;
static RRUnits units_draft;
static int language_value, units_value, language_apply, language_cancel;
static char language_help[1024], language_caption[96], units_caption[96];
static bool language_available[RR_LANGUAGE_COUNT];
static int popup_kind;
static bool cd_help_visible;
static RRDisplaySettings draft;
static MenuControl popup[POPUP_ROWS];
static int popup_count;
static int music_sources[RR_RACE_MUSIC_COUNT + 1];
static uint32_t monitor_count, monitor_page;
static bool editing;
static uint32_t editing_id;
static bool clouds_3do_ready;
static char sky_label[96], clouds_label[96], haze_label[96], filter_label[96], detail_label[96], colors_label[96],
    sky_filter_label[96], distance_label[96];
static char width_text[16], height_text[16], error_text[160];
static char mode_text[96], width_label[48], height_label[48], switch_label[96];
static char monitor_labels[MONITORS_PER_PAGE + 1][96];
extern char g_szTextInputBuffer[82];
extern BYTE g_bHudPanelRestoreDue;
extern HFONT g_pFontItemBold;
extern DWORD g_aMixerRows[7][6];
extern DWORD g_dwMusicThreadId;
extern UINT g_auMusicMessageIds[10];
static const int mix_source[MIX_ROWS] = {0, MIX_MENU_MUSIC, 4, MIX_VIDEOS, 2, 5, 6, 3, MIX_PEDESTRIANS};
static const uint32_t mix_label[7] = {210, 211, 214, 213, 212, 215, 216};
static const RRDisplayText mix_help[7] = {
    RR_TEXT_MIX_HELP, RR_TEXT_MIX_MENU_MUSIC_HELP, RR_TEXT_MIX_ENGINE_HELP, RR_TEXT_MIX_EFFECTS_HELP,
    RR_TEXT_MIX_RACE_MUSIC_HELP, RR_TEXT_MIX_OTHER_ENGINES_HELP, RR_TEXT_MIX_SIREN_HELP
};
static DWORD mix_saved_rows[7][2];
static int mix_saved_menu, mix_saved_pedestrians, mix_saved_videos;
static bool mix_saved_menu_muted, mix_saved_pedestrian_muted, mix_saved_video_muted;
static MenuControl *mix_pressed;
static bool mix_dragging, mix_pressed_mute;
static int mix_drag_bias;
static char mix_value[8], mix_labels[7][64];
extern DRAWTEXTPARAMS g_DialogTextParams;
void __fastcall DrawControlHelpText(MenuControl *control);
void RefreshDialogMessage(void);
void __fastcall RefreshDialogFocus(HWND window);

static int __fastcall activate(MenuControl *control);
static void mix_release(void);
static int __fastcall edit_done(MenuControl *control);
static int __fastcall open_window(MenuControl *control);
static int __fastcall open_monitor(MenuControl *control);
static int __fastcall open_scaling(MenuControl *control);
static int __fastcall open_frame_limit(MenuControl *control);
static int __fastcall open_language(MenuControl *control);
static int __fastcall open_videos(MenuControl *control);
static int __fastcall open_bike_colors(MenuControl *control);
static int __fastcall open_cops(MenuControl *control);
static int __fastcall open_rider_aggression(MenuControl *control);
static int __fastcall open_rev_at_start(MenuControl *control);
static int __fastcall open_cd_player(MenuControl *control);
static int __fastcall open_course_map(MenuControl *control);
static int __fastcall open_rider_colors(MenuControl *control);
static int __fastcall open_achievements(MenuControl *control);
static int __fastcall open_race_music(MenuControl *control);
static int __fastcall open_feature(MenuControl *control);
static int __fastcall open_opponents(MenuControl *control);
static int __fastcall open_start(MenuControl *control);
static int __fastcall open_sky(MenuControl *control);
static int __fastcall open_race_picture(MenuControl *control);
static int __fastcall open_bike_shadows(MenuControl *control);
static int __fastcall open_resolution(MenuControl *control);
void __fastcall SwitchScreen(int screen);
extern BYTE g_bHiRes, g_bInset;

MenuControl *rr95_display_input_controls(void)
{
    MenuControl *controls = g_aMenuScreens[MENU_SCREEN_INPUT].pControls;
    return controls ? controls : g_inputControls;
}

MenuControl *rr95_display_menu_control(void *window)
{
    SetLastError(0);
    WORD index = GetWindowWord(window, 0);
    return !GetLastError() && index < DIALOG_WINDOW_COUNT ? g_apDialogControls[index] : NULL;
}

static int mix_level(int row)
{
    int source = mix_source[row];
    if (source == MIX_MENU_MUSIC) return rr95_menu_music_volume();
    if (source == MIX_PEDESTRIANS) return rr95_pedestrian_volume();
    if (source == MIX_VIDEOS) return rr95_video_volume();
    return (int)g_aMixerRows[source][4];
}

static bool mix_muted(int row)
{
    int source = mix_source[row];
    if (source == MIX_MENU_MUSIC) return rr95_menu_music_muted();
    if (source == MIX_PEDESTRIANS) return rr95_pedestrian_muted();
    if (source == MIX_VIDEOS) return rr95_video_muted();
    return (BYTE)g_aMixerRows[source][5] != 0;
}

static void mix_apply(void)
{
    if (g_dwMusicThreadId) PostThreadMessageA(g_dwMusicThreadId, g_auMusicMessageIds[3], 0, 0);
}

static void mix_set(int row, int level)
{
    if (level < 0) level = 0;
    if (level > 100) level = 100;
    int source = mix_source[row];
    if (source == MIX_MENU_MUSIC) rr95_sound_mix_set(level, rr95_pedestrian_volume(), rr95_video_volume());
    else if (source == MIX_PEDESTRIANS) rr95_sound_mix_set(rr95_menu_music_volume(), level, rr95_video_volume());
    else if (source == MIX_VIDEOS) rr95_sound_mix_set(rr95_menu_music_volume(), rr95_pedestrian_volume(), level);
    else g_aMixerRows[source][4] = (DWORD)level;
    mix_apply();
}

static int mix_row(const MenuControl *control)
{
    if (popup_kind != POPUP_SOUND_MIX) return -1;
    for (int i = 0; i < MIX_ROWS; ++i)
        if (control == &popup[i + 1]) return i;
    return -1;
}

static void mix_text(HDC dc, const char *text, RECT rect, uint32_t color, UINT flags)
{
    DRAWTEXTPARAMS params = g_DialogTextParams;
    RECT shadow = rect;
    OffsetRect(&shadow, MIX_SHADOW, MIX_SHADOW);
    SetTextColor(dc, 0);
    DrawTextExA(dc, (char *)text, -1, &shadow, flags, &params);
    SetTextColor(dc, color);
    DrawTextExA(dc, (char *)text, -1, &rect, flags, &params);
}

static void mix_rectangle(void *context, const RRRect *rect, uint32_t glyph)
{
    (void)glyph;
    HDC dc = context;
    RECT box = {rect->x, rect->y, rect->x + (LONG)rect->width, rect->y + (LONG)rect->height};
    HBRUSH brush = CreateSolidBrush(GetTextColor(dc));
    if (brush) {
        FillRect(dc, &box, brush);
        DeleteObject(brush);
    }
}

static void mix_fill(HDC dc, int left, int top, int right, int bottom, COLORREF color)
{
    if (right <= left || bottom <= top) return;
    RRRect box = {left, top, (uint32_t)(right - left), (uint32_t)(bottom - top)};
    rr95_sharp_text_glyph(dc, &box, 0, color, mix_rectangle);
}

RR95MixColumns rr95_sound_mix_columns(int mute_width)
{
    int overflow = MIX_LEFT + MIX_MUTE_LEFT + MIX_MUTE_GAP + mute_width + MIX_SHADOW - MIX_SCREEN_WIDTH;
    if (overflow < 0) overflow = 0;
    return (RR95MixColumns){MIX_TRACK_RIGHT - overflow, MIX_VALUE_LEFT - overflow, MIX_VALUE_RIGHT - overflow,
                            MIX_MUTE_LEFT - overflow};
}

static const char *mix_mute_word(void)
{
    return rr_display_language() == RR_DISPLAY_GERMAN ? rr_display_text(RR_TEXT_MIX_MUTE) : g_pLocaleStrings[209];
}

static RR95MixColumns mix_columns(HDC dc, SIZE *size)
{
    const char *word = mix_mute_word();
    SIZE extent = {0};
    if (dc && word) GetTextExtentPoint32A(dc, word, (int)strlen(word), &extent);
    if (size) *size = extent;
    return rr95_sound_mix_columns(extent.cx);
}

static RR95MixColumns mix_measure(SIZE *size)
{
    HDC dc = CreateCompatibleDC(NULL);
    HGDIOBJ font = dc ? SelectObject(dc, g_pFontItemBold) : NULL;
    RR95MixColumns columns = mix_columns(dc, size);
    if (dc) {
        SelectObject(dc, font);
        DeleteDC(dc);
    }
    return columns;
}

static int draw_mix_row(HDC dc, RECT rect, uint32_t color, int row, const char *label)
{
    int level = mix_level(row);
    bool muted = mix_muted(row);
    COLORREF ink = (COLORREF)color;
    HGDIOBJ font = SelectObject(dc, g_pFontItemBold);
    RR95MixColumns columns = mix_columns(dc, NULL);
    int mode = SetBkMode(dc, TRANSPARENT);
    COLORREF previous = SetTextColor(dc, 0);
    UINT flags = DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX;
    RECT part = rect;
    part.left += 4;
    part.right = rect.left + 178;
    mix_text(dc, label, part, ink, flags | DT_LEFT | DT_END_ELLIPSIS);
    int middle = (rect.top + rect.bottom) / 2;
    int left = rect.left + MIX_TRACK_LEFT, right = rect.left + columns.track_right;
    mix_fill(dc, left - 1, middle - 5, right + 1, middle + 5, RGB(0, 0, 0));
    mix_fill(dc, left, middle - 4, right, middle + 4, RGB(64, 64, 64));
    int fill = left + (right - left) * level / 100;
    mix_fill(dc, left, middle - 4, fill, middle + 4, muted ? RGB(110, 110, 110) : ink);
    mix_fill(dc, fill - 3, middle - 9, fill + 3, middle + 9, RGB(0, 0, 0));
    mix_fill(dc, fill - 2, middle - 8, fill + 2, middle + 8, muted ? RGB(150, 150, 150) : RGB(255, 255, 255));
    snprintf(mix_value, sizeof mix_value, "%d", level);
    part.left = rect.left + columns.value_left;
    part.right = rect.left + columns.value_right;
    mix_text(dc, mix_value, part, ink, flags | DT_RIGHT);
    int box = rect.left + columns.mute_left;
    mix_fill(dc, box, middle - 7, box + 14, middle + 7, RGB(0, 0, 0));
    mix_fill(dc, box + 2, middle - 5, box + 12, middle + 5, muted ? ink : RGB(64, 64, 64));
    part.left = box + MIX_MUTE_GAP;
    part.right = rect.right;
    mix_text(dc, mix_mute_word(), part, ink, flags | DT_LEFT);
    SetTextColor(dc, previous);
    SetBkMode(dc, mode);
    SelectObject(dc, font);
    return 1;
}

int rr95_display_menu_draw_text(void *window, void *context, uint32_t color, char *text)
{
    if (rr95_gamepad_glyphs_draw(window, context, color)) return 1;
    if (rr95_taunt_draw(window, context, color)) return 1;
    MenuControl *control = rr95_display_menu_control(window);
    if (popup_kind == POPUP_CD_PLAYER && control == &popup[CD_ROW_BIND])
        rr95_cd_player_draw(window, context, color);
    int mix = mix_row(control);
    if (mix >= 0) {
        RECT rect;
        if (!text || !context || !GetWindowRect(window, &rect)) return 1;
        return draw_mix_row(context, rect, color, mix, text);
    }
    bool language_selector = language_value && (control == &popup[language_value - 1] ||
        control == &popup[language_value] || control == &popup[language_value + 1]);
    bool units_selector = units_value && (control == &popup[units_value - 1] ||
        control == &popup[units_value] || control == &popup[units_value + 1]);
    bool caption = control && (control->dwCtrlId == LABEL_LANGUAGE_CAPTION || control->dwCtrlId == LABEL_UNITS_CAPTION);
    if (popup_kind != POPUP_LANGUAGE || !control || (!language_selector && !units_selector && !caption)) return 0;
    HDC dc = context;
    RECT rect;
    if (!text || !dc || !GetWindowRect(window, &rect)) return 1;
    if (caption) rect.left += 8;
    bool arrow = !caption && control != &popup[language_selector ? language_value : units_value];
    if (arrow) color = control->bEnabled ? 0xffff : 0xa0a0a0;
    HGDIOBJ font = SelectObject(dc, g_pFontItemBold);
    int mode = SetBkMode(dc, TRANSPARENT);
    COLORREF previous = SetTextColor(dc, 0);
    DRAWTEXTPARAMS params = g_DialogTextParams;
    UINT flags = (caption ? DT_LEFT : DT_CENTER) | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX;
    RECT shadow = rect;
    OffsetRect(&shadow, 2, 2);
    DrawTextExA(dc, text, -1, &shadow, flags, &params);
    SetTextColor(dc, color);
    DrawTextExA(dc, text, -1, &rect, flags, &params);
    SetTextColor(dc, previous);
    SetBkMode(dc, mode);
    SelectObject(dc, font);
    return 1;
}

char *rr95_display_menu_heading(uint32_t id)
{
    if (id != 394) return g_pLocaleStrings[id];
    return options_page != RR_OPTIONS_ROOT ?
        rr95_options_categories_text(RR95_OPTIONS_DISPLAY + options_page - RR_OPTIONS_DISPLAY) :
        rr_display_text(RR_TEXT_OPTIONS);
}

static char *opponents_text(uint32_t id)
{
    int count = rr95_opponents_choice(), start = rr95_opponents_start_choice();
    bool edit = editing && editing_id == id;
    switch (id) {
    case LABEL_OPPONENTS: return rr_display_text(RR_TEXT_OPPONENTS);
    case HELP_OPPONENTS: return *error_text ? error_text : rr_display_text(RR_TEXT_OPPONENTS_HELP);
    case LABEL_START: return rr_display_text(RR_TEXT_START);
    case HELP_START: return *error_text ? error_text : rr_display_text(RR_TEXT_START_HELP);
    case LABEL_OPPONENTS_EXACT:
        if (edit) return g_szTextInputBuffer;
        snprintf(exact_label, sizeof exact_label, rr_display_text(RR_TEXT_EXACT), count);
        return exact_label;
    case LABEL_START_ORIGINAL: return rr_display_text(RR_TEXT_START_ORIGINAL);
    case LABEL_START_FIRST: return rr_display_text(RR_TEXT_START_FIRST);
    case LABEL_START_LAST:
        snprintf(last_label, sizeof last_label, rr_display_text(RR_TEXT_START_LAST), count + 1);
        return last_label;
    case LABEL_START_EXACT:
        if (edit) return g_szTextInputBuffer;
        snprintf(place_label, sizeof place_label, rr_display_text(RR_TEXT_START_PLACE), start ? start : count + 1);
        return place_label;
    default:
        if (id >= LABEL_OPPONENTS_STOP && id < LABEL_OPPONENTS_STOP + STOP_COUNT) {
            int stop = (int)(id - LABEL_OPPONENTS_STOP);
            snprintf(stop_labels[stop], sizeof stop_labels[stop], "%d", opponent_stops[stop]);
            return stop_labels[stop];
        }
        return "";
    }
}

static char *mix_text_for(uint32_t id)
{
    if (id == LABEL_MIX_DONE) return g_pLocaleStrings[86];
    if (id == HELP_MIX_DONE) return *error_text ? error_text : rr_display_text(RR_TEXT_MIX_DONE_HELP);
    if (id >= HELP_MIX && id < HELP_MIX + MIX_ROWS) {
        int source = mix_source[id - HELP_MIX];
        return rr_display_text(source == MIX_MENU_MUSIC ? RR_TEXT_MIX_MENU_MUSIC_HELP :
                               source == MIX_PEDESTRIANS ? RR_TEXT_MIX_PEDESTRIANS_HELP :
                               source == MIX_VIDEOS ? RR_TEXT_MIX_VIDEOS_HELP : mix_help[source]);
    }
    int source = mix_source[id - LABEL_MIX];
    if (source == MIX_MENU_MUSIC) return rr_display_text(RR_TEXT_MIX_MENU_MUSIC);
    if (source == MIX_PEDESTRIANS) return rr_display_text(RR_TEXT_MIX_PEDESTRIANS);
    if (source == MIX_VIDEOS) return rr_display_text(RR_TEXT_MIX_VIDEOS);
    if (source == 4) return rr_display_text(RR_TEXT_MIX_RACE_MUSIC);
    if (source == 0 && rr_display_language() == RR_DISPLAY_GERMAN) return rr_display_text(RR_TEXT_MIX_MASTER);
    char *text = g_pLocaleStrings[mix_label[source]];
    if (rr_display_language() || !text) return text;
    snprintf(mix_labels[source], sizeof mix_labels[source], "%s", text);
    bool word = true;
    for (char *p = mix_labels[source]; *p; ++p) {
        if (word && *p >= 'a' && *p <= 'z') *p += 'A' - 'a';
        word = *p == ' ' || *p == '\t' || *p == '(';
    }
    return mix_labels[source];
}

static RRSkyStyle shown_sky(void)
{
    RRSkyStyle style = rr95_sky_style_choice();
    return rr95_sky_style_available(style) ? style : RR_SKY_FLAT;
}

static char *look_text(uint32_t id)
{
    switch (id) {
    case LABEL_SKY: return rr_display_text(RR_TEXT_SKY);
    case HELP_SKY:
        if (*error_text) return error_text;
        return rr_display_text(!rr95_sky_style_available(RR_SKY_SATURN) ? RR_TEXT_SKY_MISSING :
                               !clouds_3do_ready ? RR_TEXT_CLOUDS_MISSING : RR_TEXT_SKY_HELP);
    case LABEL_SKY_STYLE:
        snprintf(sky_label, sizeof sky_label, rr_display_text(RR_TEXT_SKY_ROW),
                 rr_display_text(shown_sky() == RR_SKY_SATURN ? RR_TEXT_SKY_SATURN : RR_TEXT_SKY_FLAT));
        return sky_label;
    case HELP_SKY_STYLE:
        return *error_text ? error_text :
            rr_display_text(rr95_sky_style_available(RR_SKY_SATURN) ? RR_TEXT_SKY_STYLE_HELP : RR_TEXT_SKY_MISSING);
    case LABEL_SKY_CLOUDS:
        snprintf(clouds_label, sizeof clouds_label, rr_display_text(RR_TEXT_CLOUDS_ROW),
                 rr_display_text((RRDisplayText)(RR_TEXT_CLOUDS_ORIGINAL + rr95_clouds_mode())));
        return clouds_label;
    case HELP_SKY_CLOUDS:
        return *error_text ? error_text : rr_display_text(clouds_3do_ready ? RR_TEXT_CLOUDS_HELP : RR_TEXT_CLOUDS_MISSING);
    case LABEL_SKY_HAZE:
        snprintf(haze_label, sizeof haze_label, rr_display_text(RR_TEXT_HAZE_ROW),
                 rr_display_text(rr95_distance_haze_choice() == RR_DISTANCE_HAZE_3DO ? RR_TEXT_CLOUDS_3DO : RR_TEXT_OFF));
        return haze_label;
    case HELP_SKY_HAZE: return *error_text ? error_text : rr_display_text(RR_TEXT_HAZE_HELP);
    case LABEL_SKY_DONE: return rr95_options_categories_text(RR95_OPTIONS_DONE);
    case HELP_SKY_DONE: return *error_text ? error_text : rr_display_text(RR_TEXT_SKY_DONE_HELP);
    case LABEL_RACE_PICTURE: return rr_display_text(RR_TEXT_RACE_PICTURE);
    case HELP_RACE_PICTURE_MENU: return *error_text ? error_text : rr_display_text(RR_TEXT_RACE_PICTURE_MENU_HELP);
    case HELP_RACE_PICTURE: return *error_text ? error_text : rr_display_text(RR_TEXT_RACE_PICTURE_HELP);
    case LABEL_PICTURE_FILTER:
        snprintf(filter_label, sizeof filter_label, rr_display_text(RR_TEXT_PICTURE_FILTER_ROW),
                 rr_display_text(rr95_race_picture_choice() == RR_RACE_PICTURE_SMOOTH ? RR_TEXT_SMOOTH : RR_TEXT_CRISP));
        return filter_label;
    case LABEL_FULL_RACE_DETAIL:
        snprintf(detail_label, sizeof detail_label, rr_display_text(RR_TEXT_RACE_DETAIL_ROW),
                 rr_display_text(rr95_race_detail_enabled() ? RR_TEXT_ON : RR_TEXT_OFF));
        return detail_label;
    case HELP_FULL_RACE_DETAIL: return *error_text ? error_text : rr_display_text(RR_TEXT_RACE_DETAIL_HELP);
    case LABEL_RACE_COLORS:
        snprintf(colors_label, sizeof colors_label, rr_display_text(RR_TEXT_RACE_COLORS_ROW),
                 rr_display_text(rr95_twin_enabled() ? RR_TEXT_COLOR_32BIT : RR_TEXT_COLOR_8BIT));
        return colors_label;
    case HELP_RACE_COLORS: return *error_text ? error_text : rr_display_text(RR_TEXT_RACE_COLORS_HELP);
    case LABEL_SKY_FILTER:
        snprintf(sky_filter_label, sizeof sky_filter_label, rr_display_text(RR_TEXT_SKY_FILTER_ROW),
                 rr_display_text(rr95_sky_filter_choice() == RR_SKY_FILTER_CRISP ? RR_TEXT_CRISP : RR_TEXT_SMOOTH));
        return sky_filter_label;
    case HELP_SKY_FILTER: return *error_text ? error_text : rr_display_text(RR_TEXT_SKY_FILTER_HELP);
    case LABEL_DRAW_DISTANCE:
        snprintf(distance_label, sizeof distance_label, rr_display_text(RR_TEXT_DRAW_DISTANCE_ROW),
                 rr_display_text((RRDisplayText)(RR_TEXT_DRAW_NORMAL + rr95_draw_distance_choice())));
        return distance_label;
    case HELP_DRAW_DISTANCE: return *error_text ? error_text : rr_display_text(RR_TEXT_DRAW_DISTANCE_HELP);
    case LABEL_CRISP: return rr_display_text(RR_TEXT_CRISP);
    case LABEL_BIKE_SHADOWS: return rr_display_text(RR_TEXT_BIKE_SHADOWS);
    case HELP_BIKE_SHADOWS: return *error_text ? error_text : rr_display_text(RR_TEXT_BIKE_SHADOWS_HELP);
    case LABEL_SHADOWS_SOLID: return rr_display_text(RR_TEXT_SHADOWS_SOLID);
    case LABEL_SHADOWS_3DO: return rr_display_text(RR_TEXT_SHADOWS_3DO);
    case LABEL_540P: return "720x540";
    case LABEL_720P: return "960x720";
    case LABEL_1080P: return "1440x1080";
    case LABEL_INSET_CLASSIC: return rr_display_text(RR_TEXT_INSET_CLASSIC);
    case LABEL_INSET_WIDE: return rr_display_text(RR_TEXT_INSET_WIDE);
    case HELP_RESOLUTION:
        return *error_text ? error_text : popup_kind == POPUP_RESOLUTION ? rr_display_text(RR_TEXT_INSET_HELP) :
               g_pLocaleStrings[NATIVE_RESOLUTION_HELP];
    default: return rr_display_text(RR_TEXT_SMOOTH);
    }
}

char *rr95_display_menu_text(uint32_t id)
{
    if (id >= LABEL_SKY && id <= LABEL_LOOK_LAST) return look_text(id);
    if (id == LABEL_COURSE_MAP) return rr_display_text(RR_TEXT_COURSE_MAP);
    if (id == HELP_COURSE_MAP) return *error_text ? error_text : rr_display_text(RR_TEXT_COURSE_MAP_HELP);
    if (id >= LABEL_ODOMETER && id <= LABEL_ODO_REMAINING) {
        if (id == HELP_ODOMETER && *error_text) return error_text;
        unsigned language = rr_display_language();
        static char odometer_text[4][128];
        int which = (int)(id - LABEL_ODOMETER);
        rr_display_ansi(odometer_words[language < 6 ? language : 0][which], odometer_text[which],
                        sizeof odometer_text[which]);
        return odometer_text[which];
    }
    if (id >= LABEL_MAP_WHOLE && id <= HELP_MAP_RACE) {
        if (*error_text && id >= HELP_MAP_WHOLE) return error_text;
        return rr_display_text((RRDisplayText)(RR_TEXT_MAP_WHOLE + id - LABEL_MAP_WHOLE));
    }
    char *ps1 = rr95_ps1_controls_text(id);
    if (ps1) return ps1;
    char *vibration = rr95_vibration_text(id);
    if (vibration) return vibration;
    if (*error_text && (id == RR95_CD_HELP_PLAYER || id == RR95_CD_HELP_SPIN_NOISE ||
                        id == RR95_CD_HELP_REMEMBER_SETTINGS || id == RR95_CD_HELP_REMEMBER_SONG)) return error_text;
    char *cd_player = rr95_cd_player_text(id);
    if (cd_player) return cd_player;
    char *taunt = rr95_taunt_text(id);
    if (taunt) return taunt;
    if (id == RR95_OPTIONS_VIDEO_CHOICES_HELP && *error_text) return error_text;
    char *category = rr95_options_categories_text(id);
    if (category) return category;
    if (id >= LABEL_ENGINE_SOUND && id <= HELP_PS1_SOUND) {
        if (*error_text && (id == HELP_ENGINE_SOUND || id == HELP_PC_SOUND || id == HELP_PS1_SOUND))
            return error_text;
        return rr_display_text((RRDisplayText)(RR_TEXT_ENGINE_SOUND + id - LABEL_ENGINE_SOUND));
    }
    if (id >= LABEL_SIREN && id <= HELP_3DO_SIREN) {
        if (*error_text && (id == HELP_SIREN || id == HELP_PC_SIREN || id == HELP_3DO_SIREN))
            return error_text;
        return rr_display_text((RRDisplayText)(RR_TEXT_SIREN + id - LABEL_SIREN));
    }
    if (id >= LABEL_FRAME_LIMIT && id <= ERROR_FRAME_LIMIT) {
        if (id == LABEL_FRAME_LIMIT) return rr_display_text(RR_TEXT_FRAME_LIMIT);
        if (*error_text && (id == HELP_FRAME_LIMIT || id >= HELP_FRAME_30)) return error_text;
        return rr_display_text((RRDisplayText)(RR_TEXT_FRAME_LIMIT + id - LABEL_FRAME_LIMIT));
    }
    if (id == LABEL_HQ_EFFECTS) return rr95_options_categories_text(RR95_OPTIONS_HQ_EFFECTS);
    if (id == LABEL_EFFECTS_ORIGINAL) return rr_display_text(RR_TEXT_EFFECTS_ORIGINAL);
    if (id == LABEL_EFFECTS_HIGH) return rr_display_text(RR_TEXT_EFFECTS_HIGH);
    if (id == HELP_HQ_EFFECTS) return *error_text ? error_text :
        rr_display_text(rr95_hq_effects_available() ? RR_TEXT_HQ_EFFECTS_HELP : RR_TEXT_HQ_EFFECTS_MISSING);
    if (id == LABEL_HQ_MUSIC) return rr95_options_categories_text(RR95_OPTIONS_HQ_MUSIC);
    if (id == LABEL_HQ_ORIGINAL) return rr_display_text(RR_TEXT_HQ_ORIGINAL);
    if (id == LABEL_HQ_HIGH) return rr_display_text(RR_TEXT_HQ_HIGH);
    if (id == HELP_HQ_MUSIC) return *error_text ? error_text :
        rr_display_text(rr95_hq_music_available() ? RR_TEXT_HQ_MUSIC_HELP : RR_TEXT_HQ_MUSIC_MISSING);
    if ((id >= LABEL_MIX && id < LABEL_MIX + MIX_ROWS) || (id >= HELP_MIX && id < HELP_MIX + MIX_ROWS) ||
        id == LABEL_MIX_DONE || id == HELP_MIX_DONE) return mix_text_for(id);
    if (id >= LABEL_OPPONENTS && id < LABEL_OPPONENTS_STOP + STOP_COUNT) return opponents_text(id);
    if (id >= LABEL_OPTIONS && id <= HELP_OPTIONS_PAGE) {
        if (*error_text && (id == HELP_SKIP_INTRO || id == HELP_BACKGROUND_GAME || id == HELP_FEATURE_ERROR))
            return error_text;
        static const RRDisplayText texts[] = {
            RR_TEXT_OPTIONS, RR_TEXT_OPTIONS_HELP, RR_TEXT_SKIP_INTRO, RR_TEXT_SKIP_INTRO_HELP,
            RR_TEXT_BACKGROUND_GAME, RR_TEXT_BACKGROUND_GAME_HELP, RR_TEXT_OFF, RR_TEXT_ON,
            RR_TEXT_FEATURE_ERROR, RR_TEXT_MORE_OPTIONS, RR_TEXT_PREVIOUS_OPTIONS, RR_TEXT_OPTIONS_PAGE_HELP
        };
        return rr_display_text(texts[id - LABEL_OPTIONS]);
    }
    if (id == LABEL_CUTSCENES) return rr_display_text(RR_TEXT_CUTSCENES);
    if (id == LABEL_SHOWROOM_VIDEOS) return rr_display_text(RR_TEXT_SHOWROOM);
    if (id >= LABEL_SHOWROOM_ORIGINAL && id <= LABEL_SHOWROOM_UPSCALED)
        return rr_display_text((RRDisplayText)(RR_TEXT_SHOWROOM_ORIGINAL + id - LABEL_SHOWROOM_ORIGINAL));
    if (id == LABEL_VIDEO_DONE) return rr_display_text(RR_TEXT_VIDEO_DONE);
    if (id == HELP_VIDEO_SLIDER) return *error_text ? error_text : rr_display_text(RR_TEXT_VIDEO_SLIDER_HELP);
    if (id >= LABEL_VIDEOS && id <= HELP_VIDEO_UPSCALED) {
        if (*error_text && (id == HELP_VIDEOS || id >= HELP_VIDEO_OFF)) return error_text;
        return rr_display_text((RRDisplayText)(RR_TEXT_VIDEOS + id - LABEL_VIDEOS));
    }
    if (id == LABEL_BAND_SONGS) return rr_display_text(RR_TEXT_BAND_SONGS);
    if (id == HELP_BAND_SONGS) return *error_text ? error_text : rr_display_text(RR_TEXT_BAND_SONGS_HELP);
    if (id == LABEL_PS1_MUSIC) return rr_display_text(RR_TEXT_PS1_MUSIC);
    if (id == HELP_PS1_MUSIC) return *error_text ? error_text : rr_display_text(RR_TEXT_PS1_MUSIC_HELP);
    if (id >= LABEL_RACE_MUSIC && id <= HELP_3DO_MUSIC) {
        if (*error_text && (id == HELP_RACE_MUSIC || id >= HELP_PC_MIDI)) return error_text;
        return rr_display_text((RRDisplayText)(RR_TEXT_RACE_MUSIC + id - LABEL_RACE_MUSIC));
    }
    switch (id) {
    case LABEL_WINDOW: return rr_display_text(RR_TEXT_WINDOW);
    case LABEL_MONITOR: return rr_display_text(RR_TEXT_MONITOR);
    case LABEL_SCALING: return rr_display_text(RR_TEXT_SCALING);
    case HELP_WINDOW: return *error_text ? error_text : rr_display_text(RR_TEXT_WINDOW_HELP);
    case HELP_MONITOR: return *error_text ? error_text : rr_display_text(RR_TEXT_MONITOR_HELP);
    case HELP_SCALING: return *error_text ? error_text : rr_display_text(RR_TEXT_SCALING_HELP);
    case LABEL_MODE:
        snprintf(mode_text, sizeof mode_text, rr_display_text(RR_TEXT_MODE),
                 rr_display_text(draft.window.fullscreen ? RR_TEXT_BORDERLESS : RR_TEXT_WINDOWED));
        return mode_text;
    case LABEL_WIDTH:
        if (editing && editing_id == id) return g_szTextInputBuffer;
        snprintf(width_label, sizeof width_label, rr_display_text(RR_TEXT_WIDTH), (unsigned)draft.window.width);
        return width_label;
    case LABEL_HEIGHT:
        if (editing && editing_id == id) return g_szTextInputBuffer;
        snprintf(height_label, sizeof height_label, rr_display_text(RR_TEXT_HEIGHT), (unsigned)draft.window.height);
        return height_label;
    case LABEL_APPLY: return rr_display_text(RR_TEXT_APPLY);
    case LABEL_CANCEL: return rr_display_text(RR_TEXT_CANCEL);
    case LABEL_INTEGER: return rr_display_text(RR_TEXT_INTEGER);
    case LABEL_FIT: return rr_display_text(RR_TEXT_FIT);
    case LABEL_PREVIOUS: return rr_display_text(RR_TEXT_PREVIOUS);
    case LABEL_NEXT: return rr_display_text(RR_TEXT_NEXT);
    case LABEL_WIDESCREEN:
    case LABEL_MENU_ART:
        snprintf(switch_label, sizeof switch_label,
                 rr_display_text(id == LABEL_WIDESCREEN ? RR_TEXT_WIDESCREEN : RR_TEXT_MENU_ART),
                 rr_display_text((id == LABEL_WIDESCREEN ? rr95_widescreen_enabled() : rr95_menu_art_enabled())
                                 ? RR_TEXT_ON : RR_TEXT_OFF));
        return switch_label;
    case LABEL_HIGH_RES_FONT:
        snprintf(switch_label, sizeof switch_label, rr_display_text(RR_TEXT_HIGH_RES_FONT),
                 rr_display_text(rr95_sharp_text_enabled() ? RR_TEXT_ON : RR_TEXT_OFF));
        return switch_label;
    case HELP_HIGH_RES_FONT: return *error_text ? error_text : rr_display_text(RR_TEXT_HIGH_RES_FONT_HELP);
    case LABEL_VSYNC:
        snprintf(switch_label, sizeof switch_label, rr95_vsync_text(RR_VSYNC_LABEL),
                 rr_display_text(rr95_vsync_enabled() ? RR_TEXT_ON : RR_TEXT_OFF));
        return switch_label;
    case HELP_VSYNC: return *error_text ? error_text : rr95_vsync_text(RR_VSYNC_HELP);
    case HELP_WIDESCREEN: return *error_text ? error_text : rr_display_text(RR_TEXT_WIDESCREEN_HELP);
    case HELP_MENU_ART: return *error_text ? error_text : rr_display_text(RR_TEXT_MENU_ART_HELP);
    case LABEL_LANGUAGE:
        return rr95_units_text(RR_UNITS_MENU);
    case HELP_LANGUAGE:
        if (*error_text) return error_text;
        snprintf(language_help, sizeof language_help, "%s %s",
                 rr95_language_text(RR_LANGUAGE_HELP), rr95_units_text(RR_UNITS_HELP));
        return language_help;
    case LABEL_LANGUAGE_CAPTION:
        snprintf(language_caption, sizeof language_caption, "%s:", rr95_language_text(RR_LANGUAGE_ROW));
        return language_caption;
    case LABEL_UNITS_CAPTION:
        snprintf(units_caption, sizeof units_caption, "%s:", rr95_units_text(RR_UNITS_LABEL));
        return units_caption;
    case LABEL_LANGUAGE_VALUE: return rr95_language_name(language_draft);
    case LABEL_LANGUAGE_PREVIOUS:
    case LABEL_UNITS_PREVIOUS: return "<";
    case LABEL_LANGUAGE_NEXT:
    case LABEL_UNITS_NEXT: return ">";
    case LABEL_UNITS: return rr95_units_text(RR_UNITS_LABEL);
    case LABEL_UNITS_VALUE: return rr95_units_name(units_draft);
    case LABEL_BIKE_COLORS: return rr95_bike_colors_text(RR_BIKE_COLORS_ROW, 0);
    case HELP_BIKE_COLORS: return *error_text ? error_text : rr95_bike_colors_text(RR_BIKE_COLORS_HELP, 0);
    case HELP_COP_FREQUENCY: return *error_text ? error_text : rr95_cop_frequency_text(RR_COP_FREQUENCY_HELP, 0);
    case HELP_COP_AGGRESSION: return *error_text ? error_text : rr95_cop_aggression_text(RR_COP_AGGRESSION_HELP, 0);
    case LABEL_COPS:
    case HELP_COPS: {
        if (id == HELP_COPS && *error_text) return error_text;
        unsigned language = rr_display_language();
        static char cops_text[2][160];
        int which = id == HELP_COPS;
        rr_display_ansi(cops_words[language < 6 ? language : 0][which], cops_text[which], sizeof cops_text[which]);
        return cops_text[which];
    }
    case LABEL_COPS_FREQUENCY:
        snprintf(switch_label, sizeof switch_label, "%s: %s", rr95_cop_frequency_text(RR_COP_FREQUENCY_ROW, 0),
                 rr95_cop_frequency_text(RR_COP_FREQUENCY_NAME, rr95_cop_frequency_choice()));
        return switch_label;
    case LABEL_COPS_AGGRESSION: {
        static char aggression_label[96];
        snprintf(aggression_label, sizeof aggression_label, "%s: %s", rr95_cop_aggression_text(RR_COP_AGGRESSION_ROW, 0),
                 rr95_cop_aggression_text(RR_COP_AGGRESSION_NAME, rr95_cop_aggression_choice()));
        return aggression_label;
    }
    case LABEL_RIDER_AGGRESSION: return rr95_rider_aggression_text(RR_RIDER_AGGRESSION_ROW, 0);
    case HELP_RIDER_AGGRESSION: return *error_text ? error_text : rr95_rider_aggression_text(RR_RIDER_AGGRESSION_HELP, 0);
    case LABEL_REV_AT_START: return rr95_rev_at_start_text(RR_REV_AT_START_ROW);
    case HELP_REV_AT_START: return *error_text ? error_text : rr95_rev_at_start_text(RR_REV_AT_START_HELP);
    case LABEL_REV_BASE + RR_REV_AT_START_OFF: return rr_display_text(RR_TEXT_OFF);
    case LABEL_REV_BASE + RR_REV_AT_START_ON: return rr_display_text(RR_TEXT_ON);
    case LABEL_REV_BASE + RR_REV_AT_START_ALL: return rr95_rev_at_start_text(RR_REV_AT_START_ALL_NAME);
    case LABEL_RIDER_COLORS: return (char *)rr95_rider_colors_row_text();
    case LABEL_ACHIEVEMENTS: return (char *)rr95_achievements_text(RR_ACH_TEXT_ROW);
    case HELP_ACHIEVEMENTS: return (char *)rr95_achievements_text(RR_ACH_TEXT_HELP);
    case HELP_RIDER_COLORS: return (char *)rr95_rider_colors_text(RR_RIDER_HELP);
    default:
        if (id >= LABEL_BIKE_COLORS_BASE && id < LABEL_BIKE_COLORS_BASE + RR_BIKE_COLORS_COUNT)
            return rr95_bike_colors_text(RR_BIKE_COLORS_NAME, (RRBikeColors)(id - LABEL_BIKE_COLORS_BASE));
        if (id >= LABEL_RIDER_AGGRESSION_BASE && id < LABEL_RIDER_AGGRESSION_BASE + RR_RIDER_AGGRESSION_COUNT)
            return rr95_rider_aggression_text(RR_RIDER_AGGRESSION_NAME,
                                              (RRRiderAggression)(id - LABEL_RIDER_AGGRESSION_BASE));
        if (id >= LABEL_DISPLAY_BASE && id <= LABEL_DISPLAY_BASE + MONITORS_PER_PAGE)
            return monitor_labels[id - LABEL_DISPLAY_BASE];
        return g_pLocaleStrings[id];
    }
}

static bool measure_graphics(HDC dc, int width, int heights[MAX_OPTIONS], bool *wrapped)
{
    int total = 0;
    *wrapped = false;
    for (int i = 0; i < graphics_rows; ++i) {
        heights[i] = 24;
        char *text = rr95_display_menu_text(graphics[i].dwCtrlId);
        if (dc && text && *text) {
            /* DrawTextWithEffects reserves 25 pixels for the arrow, then draws
             * a two-pixel shadow and the label using this native item font. */
            RECT rect = {25, 0, width, 0};
            DRAWTEXTPARAMS params = g_DialogTextParams;
            int height = DrawTextExA(dc, text, -1, &rect,
                                    DT_WORDBREAK | DT_EXPANDTABS | DT_TABSTOP | DT_NOPREFIX | DT_CALCRECT,
                                    &params);
            if (rect.right > width) return false;
            RECT line = {25, 0, width, 0};
            int single = DrawTextExA(dc, text, -1, &line,
                                     DT_SINGLELINE | DT_EXPANDTABS | DT_TABSTOP | DT_NOPREFIX | DT_CALCRECT, &params);
            if (height > single) *wrapped = true;
            if (height + 4 > heights[i]) heights[i] = height + 4;
        }
        total += heights[i];
    }
    return total <= 480 - 134;
}

static bool layout_graphics(void)
{
    int heights[MAX_OPTIONS] = {0}, width = 180;
    int measured[MAX_OPTIONS] = {0};
    HDC dc = g_pFontItemBold ? CreateCompatibleDC(NULL) : NULL;
    HGDIOBJ previous = dc ? SelectObject(dc, g_pFontItemBold) : NULL;
    bool fits = false, single = false, wrapped = false;
    for (int candidate = 180; candidate <= 280; candidate += 20) {
        if (measure_graphics(dc, candidate, measured, &wrapped) && !wrapped) {
            memcpy(heights, measured, sizeof heights);
            if (rr95_options_shadow_spacing(1, graphics_rows, 480 - 134, heights) >= 0) {
                width = candidate;
                fits = single = true;
                break;
            }
        }
    }
    for (int candidate = 180; candidate <= 280 && !single; candidate += 20) {
        if (measure_graphics(dc, candidate, measured, &wrapped)) {
            memcpy(heights, measured, sizeof heights);
            width = candidate;
            fits = true;
            if (rr95_options_shadow_spacing(1, graphics_rows, 480 - 134, heights) >= 0) break;
        }
    }
    if (dc) {
        SelectObject(dc, previous);
        DeleteDC(dc);
    }
    if (!fits) return false;
    int remaining = 480 - 134;
    for (int i = 0; i < graphics_rows; ++i) remaining -= heights[i];
    for (int i = 0; i < graphics_rows; ++i) {
        int extra = remaining / (graphics_rows - i);
        heights[i] += extra;
        remaining -= extra;
    }
    int y = 134;
    for (int i = 0; i < graphics_rows; ++i) {
        graphics[i].nY = y;
        graphics[i].nH = heights[i];
        graphics[i].nW = width;
        y += heights[i];
    }
    return true;
}

static void option(MenuControl *control, uint32_t label, uint32_t help, MenuCallback callback)
{
    *control = g_graphicsControls[2];
    control->dwCtrlId = label;
    control->dwHelpId = help;
    control->dwFlags = 0xc;
    control->dwDrawFlags = 0x4852;
    control->bEnabled = true;
    control->pCallback = (void *)callback;
}

static int __fastcall open_category(MenuControl *control)
{
    options_page = (RROptionsPage)(RR_OPTIONS_DISPLAY + control->dwCtrlId - RR95_OPTIONS_DISPLAY);
    g_aMenuScreens[MENU_SCREEN_GRAPHICS].nFocus = 0;
    g_pFocusedDialogItem = NULL;
    return MENU_SCREEN_GRAPHICS;
}

static int __fastcall close_category(MenuControl *control)
{
    (void)control;
    g_aMenuScreens[MENU_SCREEN_GRAPHICS].nFocus = options_page - RR_OPTIONS_DISPLAY;
    options_page = RR_OPTIONS_ROOT;
    g_pFocusedDialogItem = NULL;
    return MENU_SCREEN_GRAPHICS;
}

static void prepare_categories(void)
{
    int count = 0;
    switch (options_page) {
    case RR_OPTIONS_ROOT:
        for (int i = 0; i < 4; ++i)
            option(&graphics[count++], RR95_OPTIONS_DISPLAY + i, RR95_OPTIONS_DISPLAY_HELP + i, open_category);
        option(&graphics[count++], LABEL_ACHIEVEMENTS, HELP_ACHIEVEMENTS, open_achievements);
        option(&graphics[count++], LABEL_LANGUAGE, HELP_LANGUAGE, open_language);
        break;
    case RR_OPTIONS_DISPLAY:
        graphics[count] = g_graphicsControls[0];
        graphics[count].dwHelpId = HELP_RESOLUTION;
        graphics[count++].pCallback = (void *)open_resolution;
        graphics[count++] = g_graphicsControls[1];
        option(&graphics[count++], LABEL_WINDOW, HELP_WINDOW, open_window);
        option(&graphics[count++], LABEL_MONITOR, HELP_MONITOR, open_monitor);
        option(&graphics[count++], LABEL_SCALING, HELP_SCALING, open_scaling);
        option(&graphics[count++], LABEL_RACE_PICTURE, HELP_RACE_PICTURE_MENU, open_race_picture);
        option(&graphics[count++], RR95_OPTIONS_WIDESCREEN, HELP_WIDESCREEN, open_feature);
        option(&graphics[count++], LABEL_SKY, HELP_SKY, open_sky);
        clouds_3do_ready = rr95_clouds_available(RR_CLOUDS_3DO);
        option(&graphics[count++], RR95_OPTIONS_MENU_ART, HELP_MENU_ART, open_feature);
        option(&graphics[count++], RR95_OPTIONS_HIGH_RES_FONT, HELP_HIGH_RES_FONT, open_feature);
        option(&graphics[count++], LABEL_FRAME_LIMIT, HELP_FRAME_LIMIT, open_frame_limit);
        break;
    case RR_OPTIONS_AUDIO:
        if (rr95_race_music_enabled()) {
            option(&graphics[count++], LABEL_RACE_MUSIC, HELP_RACE_MUSIC, open_race_music);
            option(&graphics[count++], RR95_CD_LABEL_PLAYER, RR95_CD_HELP_PLAYER, open_cd_player);
        }
        option(&graphics[count++], LABEL_HQ_MUSIC, HELP_HQ_MUSIC, open_feature);
        option(&graphics[count++], LABEL_HQ_EFFECTS, HELP_HQ_EFFECTS, open_feature);
        option(&graphics[count++], LABEL_ENGINE_SOUND, HELP_ENGINE_SOUND, open_feature);
        option(&graphics[count++], LABEL_REV_AT_START, HELP_REV_AT_START, open_rev_at_start);
        option(&graphics[count++], LABEL_SIREN, HELP_SIREN, open_feature);
        break;
    case RR_OPTIONS_GAMEPLAY:
        if (rr95_opponents_enabled()) {
            option(&graphics[count++], LABEL_OPPONENTS, HELP_OPPONENTS, open_opponents);
            option(&graphics[count++], LABEL_START, HELP_START, open_start);
        }
        if (rr95_bike_colors_available())
            option(&graphics[count++], LABEL_BIKE_COLORS, HELP_BIKE_COLORS, open_bike_colors);
        option(&graphics[count++], LABEL_BIKE_SHADOWS, HELP_BIKE_SHADOWS, open_bike_shadows);
        if (rr95_rider_colors_available())
            option(&graphics[count++], LABEL_RIDER_COLORS, HELP_RIDER_COLORS, open_rider_colors);
        option(&graphics[count++], LABEL_COPS, HELP_COPS, open_cops);
        option(&graphics[count++], LABEL_RIDER_AGGRESSION, HELP_RIDER_AGGRESSION, open_rider_aggression);
        option(&graphics[count++], LABEL_COURSE_MAP, HELP_COURSE_MAP, open_course_map);
        option(&graphics[count++], LABEL_ODOMETER, HELP_ODOMETER, open_feature);
        option(&graphics[count++], LABEL_BACKGROUND_GAME, HELP_BACKGROUND_GAME, open_feature);
        break;
    case RR_OPTIONS_VIDEOS:
        if (rr95_videos_enabled())
            option(&graphics[count++], LABEL_CUTSCENES, RR95_OPTIONS_VIDEO_CHOICES_HELP, open_videos);
        else {
            graphics[count] = original_video;
            graphics[count++].dwCtrlId = LABEL_CUTSCENES;
        }
        if (rr95_showroom_enabled())
            option(&graphics[count++], LABEL_SHOWROOM_VIDEOS, RR95_OPTIONS_VIDEO_CHOICES_HELP, open_videos);
        option(&graphics[count++], LABEL_SKIP_INTRO, HELP_SKIP_INTRO, open_feature);
        break;
    }
    graphics[count] = g_graphicsControls[6];
    graphics[count].dwCtrlId = RR95_OPTIONS_DONE;
    if (options_page != RR_OPTIONS_ROOT) {
        graphics[count].nNextScreen = 0;
        graphics[count].dwHelpId = HELP_OPTIONS;
        graphics[count].pCallback = (void *)close_category;
    }
    graphics_rows = count + 1;
    if (!layout_graphics())
        shim_log("options menu: category labels exceed the available space");
}

void rr95_display_menu_prepare(int screen)
{
    cd_help_visible = false;
    rr95_vibration_prepare(screen);
    rr95_gamepad_glyphs_prepare(screen);
    rr95_ps1_controls_prepare(screen);
    rr95_vibration_navigation(screen);
    rr95_taunt_prepare(screen);
    g_restroomControls[4].dwCtrlId = LABEL_OPTIONS;
    g_restroomControls[4].dwHelpId = HELP_OPTIONS;
    if (screen != MENU_SCREEN_GRAPHICS) {
        popup_kind = POPUP_NONE;
        options_page = RR_OPTIONS_ROOT;
        return;
    }
    if (!video_remembered) {
        original_video = g_graphicsControls[3];
        video_remembered = true;
    }
    HWND windows[MAX_OPTIONS + 1];
    for (int i = 0; i <= MAX_OPTIONS; ++i) windows[i] = graphics[i].hWnd;
    prepare_categories();
    graphics[graphics_rows] = g_graphicsControls[7];
    for (int i = 0; i <= graphics_rows; ++i) {
        graphics[i].hWnd = windows[i];
        if (windows[i]) EnableWindow(windows[i], graphics[i].bEnabled);
    }
    for (int i = 0; i < graphics_rows; ++i) {
        graphics[i].abNav[0] = graphics[i].abNav[1] = (BYTE)i;
        graphics[i].abNav[2] = graphics[i].abNav[5] = (BYTE)(i ? i - 1 : graphics_rows - 1);
        graphics[i].abNav[3] = graphics[i].abNav[4] = (BYTE)(i == graphics_rows - 1 ? 0 : i + 1);
        if (graphics[i].dwCtrlId == LABEL_WINDOW) window_row = i;
        if (graphics[i].dwCtrlId == LABEL_MONITOR) monitor_row = i;
        if (graphics[i].dwCtrlId == LABEL_SCALING) scaling_row = i;
        if (graphics[i].dwCtrlId == LABEL_FRAME_LIMIT) frame_row = i;
        if (graphics[i].dwCtrlId == LABEL_RACE_MUSIC) music_row = i;
        if (graphics[i].dwCtrlId == LABEL_LANGUAGE) language_row = i;
        if (graphics[i].dwCtrlId == LABEL_BIKE_COLORS) bike_row = i;
        if (graphics[i].dwCtrlId == LABEL_REV_AT_START) rev_row = i;
        if (graphics[i].dwCtrlId == LABEL_OPPONENTS) opponents_row = i;
        if (graphics[i].dwCtrlId == LABEL_START) start_row = i;
        if (graphics[i].dwCtrlId == LABEL_COPS) cop_row = i;
        if (graphics[i].dwCtrlId == LABEL_RIDER_AGGRESSION) rider_aggression_row = i;
    }
    g_aMenuScreens[MENU_SCREEN_GRAPHICS].pControls = graphics_controls;
    g_aMenuScreens[MENU_SCREEN_GRAPHICS].nCount = graphics_rows + 1;
    if (g_aMenuScreens[MENU_SCREEN_GRAPHICS].nFocus >= graphics_rows)
        g_aMenuScreens[MENU_SCREEN_GRAPHICS].nFocus = 0;
}

static void row(int i, uint32_t label, int action, uint32_t help, bool enabled)
{
    if (i < 0 || i >= (int)(sizeof popup / sizeof popup[0])) return;
    MenuControl *control = &popup[i];
    memset(control, 0, sizeof *control);
    control->dwCtrlId = label;
    control->nNextScreen = action;
    /* Match the original Race Resolution popup, including its preserved help. */
    control->nX = 316;
    control->nY = 264 + i * 36;
    control->nW = 260;
    control->nH = 30;
    /* The disabled header keeps action 0 and CONTROL_CANCEL for Escape/controller back. */
    control->dwFlags = i ? 0x10 : 0x8030;
    control->dwHelpId = help;
    control->dwDrawFlags = 0x4850;
    control->bEnabled = enabled;
    control->pCallback = (void *)activate;
}

static int nearest_in_row(int count, int from, int row_y)
{
    int best = 0, distance = 0, center = popup[from].nX + popup[from].nW / 2;
    for (int i = 1; i < count; ++i) {
        if (popup[i].nY != row_y) continue;
        int gap = abs(popup[i].nX + popup[i].nW / 2 - center);
        if (!best || gap < distance) best = i, distance = gap;
    }
    return best;
}

static void grid_nav(int count)
{
    int top = popup[1].nY, bottom = popup[count - 1].nY;
    for (int i = 1; i < count; ++i) {
        int y = popup[i].nY, first = i, last = i;
        while (first > 1 && popup[first - 1].nY == y) --first;
        while (last < count - 1 && popup[last + 1].nY == y) ++last;
        popup[i].abNav[0] = (BYTE)(i == first ? last : i - 1);
        popup[i].abNav[1] = (BYTE)(i == last ? first : i + 1);
        int above = y == top ? bottom : popup[first - 1].nY;
        int below = y == bottom ? top : popup[last + 1].nY;
        popup[i].abNav[2] = (BYTE)nearest_in_row(count, i, above);
        popup[i].abNav[3] = (BYTE)nearest_in_row(count, i, below);
    }
}

static void show(int count, int focus)
{
    if (count < 2 || count > (int)(sizeof popup / sizeof popup[0])) return;
    for (int i = 1; i < count; ++i) {
        int previous = i == 1 ? count - 1 : i - 1;
        int next = i == count - 1 ? 1 : i + 1;
        popup[i].abNav[0] = popup[i].abNav[1] = (BYTE)i;
        popup[i].abNav[2] = popup[i].abNav[5] = (BYTE)previous;
        popup[i].abNav[3] = popup[i].abNav[4] = (BYTE)next;
    }
    if (popup_kind == POPUP_LANGUAGE) {
        int first = language_value ? language_value : units_value;
        int last = units_value ? units_value : language_value;
        const int values[] = {language_value, units_value};
        for (int v = 0; v < 2; ++v) {
            int value = values[v];
            if (value < 2 || value >= count - 1) continue;
            MenuControl *selector = &popup[value - 1];
            BYTE previous = (BYTE)(value == first ? language_cancel : first);
            BYTE next = (BYTE)(value == last ? language_apply : last);
            for (int i = 0; i < 3; ++i) {
                selector[i].abNav[2] = selector[i].abNav[5] = previous;
                selector[i].abNav[3] = selector[i].abNav[4] = next;
            }
        }
        popup[language_apply].abNav[2] = popup[language_apply].abNav[5] = (BYTE)last;
        popup[language_apply].abNav[3] = popup[language_apply].abNav[4] = (BYTE)language_cancel;
        popup[language_cancel].abNav[2] = popup[language_cancel].abNav[5] = (BYTE)language_apply;
        popup[language_cancel].abNav[3] = popup[language_cancel].abNav[4] = (BYTE)first;
    }
    if (popup_kind == POPUP_OPPONENTS) grid_nav(count);
    popup_count = count;
    ArrangeDialogControls(count, popup, focus);
}

static void redraw_popup(void)
{
    int parent = popup_kind == POPUP_WINDOW ? window_row : popup_kind == POPUP_MONITOR ? monitor_row :
                 popup_kind == POPUP_FRAME_LIMIT ? frame_row :
                 popup_kind == POPUP_LANGUAGE ? language_row :
                 popup_kind == POPUP_CUTSCENES || popup_kind == POPUP_SHOWROOM ? video_parent :
                 popup_kind == POPUP_BIKE_COLORS ? bike_row : popup_kind == POPUP_COPS ? cop_row :
                 popup_kind == POPUP_RIDER_AGGRESSION ? rider_aggression_row :
                 popup_kind == POPUP_REV_AT_START ? rev_row :
                 popup_kind == POPUP_RACE_MUSIC ? music_row :
                 popup_kind == POPUP_SKIP_INTRO || popup_kind == POPUP_BACKGROUND_GAME || popup_kind == POPUP_ODOMETER ||
                 popup_kind == POPUP_WIDESCREEN || popup_kind == POPUP_MENU_ART || popup_kind == POPUP_HIGH_RES_FONT ||
                 popup_kind == POPUP_HQ_MUSIC || popup_kind == POPUP_ENGINE_SOUND || popup_kind == POPUP_HQ_EFFECTS ||
                 popup_kind == POPUP_SIREN || popup_kind == POPUP_CD_PLAYER ||
                 popup_kind == POPUP_SKY || popup_kind == POPUP_RACE_PICTURE ||
                 popup_kind == POPUP_BIKE_SHADOWS || popup_kind == POPUP_RESOLUTION || popup_kind == POPUP_COURSE_MAP ?
                 feature_row :
                 popup_kind == POPUP_OPPONENTS ? opponents_row : popup_kind == POPUP_START ? start_row : scaling_row;
    MenuControl *help = popup_kind == POPUP_SOUND_MIX ? &popup[MIX_ROWS + 1] : &graphics_controls[parent];
    uint32_t previous_help = help->dwHelpId;
    MenuControl *focus = g_pFocusedDialogItem;
    if (popup_kind == POPUP_CD_PLAYER && focus >= &popup[CD_ROW_MODE] && focus <= &popup[CD_ROW_DONE])
        help->dwHelpId = focus->dwHelpId;
    if ((popup_kind == POPUP_COPS && focus > &popup[0] && focus < &popup[popup_count]) ||
        (popup_kind == POPUP_FRAME_LIMIT && focus >= &popup[1] && focus <= &popup[4]))
        help->dwHelpId = focus->dwHelpId;
    DrawControlHelpText(help);
    help->dwHelpId = previous_help;
    g_bHudPanelRestoreDue = true;
    /* Help restoration must not erase any unfocused popup labels. */
    for (int i = 1; i < popup_count; ++i) RenderDialogItem(&popup[i], g_pFocusedDialogItem);
}

static void begin(int kind)
{
    mix_release();
    popup_kind = kind;
    draft = g_shim.display;
    if (g_shim.window) g_shim.platform_api->window_query(g_shim.window, &draft.window);
    editing = false;
    *error_text = 0;
}

static int __fastcall open_window(MenuControl *control)
{
    (void)control;
    begin(POPUP_WINDOW);
    row(0, 0, 0, HELP_WINDOW, false);
    row(1, LABEL_MODE, 1, HELP_WINDOW, true);
    row(2, LABEL_WIDTH, 2, HELP_WINDOW, !draft.window.fullscreen);
    row(3, LABEL_HEIGHT, 3, HELP_WINDOW, !draft.window.fullscreen);
    row(4, LABEL_APPLY, 4, HELP_WINDOW, true);
    row(5, LABEL_CANCEL, 0, HELP_WINDOW, true);
    show(6, 1);
    return 0;
}

static void show_monitors(void)
{
    row(0, 0, 0, HELP_MONITOR, false);
    RRDisplayInfo info;
    char display_name[256];
    snprintf(monitor_labels[0], sizeof monitor_labels[0], "%s", rr_display_text(RR_TEXT_AUTOMATIC));
    row(1, LABEL_DISPLAY_BASE, 1, HELP_MONITOR, true);
    int count = 2, focus = 1;
    for (uint32_t i = 0; i < MONITORS_PER_PAGE && monitor_page + i < monitor_count; ++i) {
        uint32_t monitor = monitor_page + i + 1;
        if (g_shim.platform_api->display_info(g_shim.platform, monitor, &info) != RR_OK) continue;
        rr_display_ansi(info.name, display_name, sizeof display_name);
        snprintf(monitor_labels[count - 1], sizeof monitor_labels[0], rr_display_text(RR_TEXT_MONITOR_FORMAT),
                 (unsigned)monitor, display_name);
        row(count, LABEL_DISPLAY_BASE + count - 1, (int)monitor + 1, HELP_MONITOR, true);
        if (monitor == draft.window.monitor) focus = count;
        ++count;
    }
    if (monitor_count > MONITORS_PER_PAGE) row(count++, LABEL_NEXT, -2, HELP_MONITOR, true);
    show(count, focus);
}

static int __fastcall open_monitor(MenuControl *control)
{
    (void)control;
    begin(POPUP_MONITOR);
    monitor_page = 0;
    if (g_shim.platform_api->display_count(g_shim.platform, &monitor_count) != RR_OK) monitor_count = 0;
    if (monitor_count > 255) monitor_count = 255;
    if (draft.window.monitor && draft.window.monitor <= monitor_count)
        monitor_page = (draft.window.monitor - 1) / MONITORS_PER_PAGE * MONITORS_PER_PAGE;
    show_monitors();
    return 0;
}

static int __fastcall open_frame_limit(MenuControl *control)
{
    (void)control;
    begin(POPUP_FRAME_LIMIT);
    row(0, 0, 0, HELP_FRAME_LIMIT, false);
    row(1, LABEL_FRAME_30, 30, HELP_FRAME_30, true);
    row(2, LABEL_FRAME_60, 60, HELP_FRAME_60, true);
    row(3, LABEL_FRAME_120, 120, HELP_FRAME_120, true);
    row(4, LABEL_VSYNC, 1, HELP_VSYNC, true);
    for (int i = 1; i <= 4; ++i) popup[i].dwFlags |= 0xc;
    uint32_t choice = rr95_frame_limit_choice();
    show(5, choice == 30 ? 1 : choice == 60 ? 2 : 3);
    return 0;
}

static int __fastcall open_scaling(MenuControl *control)
{
    (void)control;
    begin(POPUP_SCALING);
    row(0, 0, 0, HELP_SCALING, false);
    row(1, LABEL_INTEGER, 1, HELP_SCALING, true);
    row(2, LABEL_FIT, 2, HELP_SCALING, true);
    show(3, draft.integer_scaling ? 1 : 2);
    return 0;
}

static int __fastcall open_videos(MenuControl *control)
{
    bool showroom = control->dwCtrlId == LABEL_SHOWROOM_VIDEOS;
    video_parent = (int)(control - graphics_controls);
    begin(showroom ? POPUP_SHOWROOM : POPUP_CUTSCENES);
    if (showroom) rr95_showroom_scan();
    else rr95_videos_scan();
    int current = showroom ? rr95_showroom_choice() : rr95_videos_choice();
    int count = 1, focus = 0, first_available = 0;
    row(0, 0, 0, RR95_OPTIONS_VIDEO_CHOICES_HELP, false);
    for (int choice = 0; choice < (showroom ? RR95_SHOWROOM_TYPES : 4); ++choice) {
        bool available = showroom ? rr95_showroom_available(choice) : rr95_videos_available(choice);
        row(count, (showroom ? LABEL_SHOWROOM_ORIGINAL : LABEL_VIDEO_OFF) + choice, choice + 1,
            RR95_OPTIONS_VIDEO_CHOICES_HELP, available);
        if (available) {
            if (!first_available) first_available = count;
            if (choice == current) focus = count;
        }
        ++count;
    }
    if (!first_available) {
        focus = count;
        row(count++, RR95_OPTIONS_DONE, 0, RR95_OPTIONS_VIDEO_CHOICES_HELP, true);
    } else if (!focus) focus = first_available;
    for (int i = 0; i < count; ++i) popup[i].nW = 318;
    show(count, focus);
    return 0;
}

static int __fastcall open_bike_colors(MenuControl *control)
{
    (void)control;
    begin(POPUP_BIKE_COLORS);
    row(0, 0, 0, HELP_BIKE_COLORS, false);
    for (int i = 0; i < RR_BIKE_COLORS_COUNT; ++i)
        row(i + 1, LABEL_BIKE_COLORS_BASE + (uint32_t)i, i + 1, HELP_BIKE_COLORS, true);
    show(RR_BIKE_COLORS_COUNT + 1, (int)rr95_bike_colors_choice() + 1);
    return 0;
}

static int __fastcall open_cd_player(MenuControl *control)
{
    feature_row = (int)(control - graphics_controls);
    begin(POPUP_CD_PLAYER);
    row(0, 0, 0, RR95_CD_HELP_PLAYER, false);
    row(CD_ROW_MODE, RR95_CD_LABEL_MODE, CD_ROW_MODE, RR95_CD_HELP_PLAYER, true);
    row(CD_ROW_BIND, RR95_CD_LABEL_BIND, 0, RR95_CD_HELP_BIND, true);
    popup[CD_ROW_BIND].pCallback = (void *)rr95_cd_player_begin_capture;
    row(CD_ROW_NOISE, RR95_CD_LABEL_SPIN_NOISE, CD_ROW_NOISE, RR95_CD_HELP_SPIN_NOISE, true);
    row(CD_ROW_SETTINGS, RR95_CD_LABEL_REMEMBER_SETTINGS, CD_ROW_SETTINGS, RR95_CD_HELP_REMEMBER_SETTINGS, true);
    row(CD_ROW_SONG, RR95_CD_LABEL_REMEMBER_SONG, CD_ROW_SONG, RR95_CD_HELP_REMEMBER_SONG, true);
    row(CD_ROW_DONE, LABEL_SKY_DONE, CD_ROW_DONE, HELP_SKY_DONE, true);
    for (int i = 0; i < CD_ROWS; ++i) {
        popup[i].nW = 318;
        if (i) {
            popup[i].nY = 300 + (i - 1) * popup[i].nH;
            popup[i].dwFlags |= 0xc;
        }
    }
    show(CD_ROWS, CD_ROW_MODE);
    return 0;
}

static void change_cd_row(int which, int direction)
{
    bool saved = which == CD_ROW_NOISE ? rr95_cd_player_toggle_noise() :
                 which == CD_ROW_SETTINGS || which == CD_ROW_SONG ? rr95_cd_player_toggle_remember(which == CD_ROW_SONG) :
                 rr95_cd_player_select((RRCdMode)(((int)rr95_cd_player_mode() + direction + RR95_CD_MODES) % RR95_CD_MODES));
    snprintf(error_text, sizeof error_text, "%s", saved ? "" : rr_display_text(RR_TEXT_FEATURE_ERROR));
    redraw_popup();
}

static const RRCourseMapMode map_rows[RR95_MAP_MODES] = {RR95_MAP_OFF, RR95_MAP_RACE, RR95_MAP_WHOLE};

static int __fastcall open_course_map(MenuControl *control)
{
    feature_row = (int)(control - graphics_controls);
    begin(POPUP_COURSE_MAP);
    row(0, 0, 0, HELP_COURSE_MAP, false);
    row(1, LABEL_OFF, 1, HELP_COURSE_MAP, true);
    row(2, LABEL_MAP_RACE, 2, HELP_MAP_RACE, true);
    row(3, LABEL_MAP_WHOLE, 3, HELP_MAP_WHOLE, true);
    int focus = 1;
    for (int i = 0; i < RR95_MAP_MODES; ++i)
        if (map_rows[i] == rr95_course_map_mode()) focus = i + 1;
    show(RR95_MAP_MODES + 1, focus);
    return 0;
}

static int __fastcall open_rider_colors(MenuControl *control)
{
    (void)control;
    rr95_rider_colors_screen_run();
    return 0;
}

static int __fastcall open_achievements(MenuControl *control)
{
    (void)control;
    rr95_achievements_screen_run();
    return 0;
}

static int __fastcall open_cops(MenuControl *control)
{
    (void)control;
    begin(POPUP_COPS);
    row(0, 0, 0, HELP_COPS, false);
    row(1, LABEL_COPS_FREQUENCY, 1, HELP_COP_FREQUENCY, true);
    row(2, LABEL_COPS_AGGRESSION, 2, HELP_COP_AGGRESSION, true);
    row(3, LABEL_SKY_DONE, 3, HELP_COPS, true);
    for (int i = 0; i < 4; ++i) popup[i].nW = 318;
    for (int i = 1; i < 4; ++i) popup[i].dwFlags |= 0xc;
    show(4, 1);
    return 0;
}

static void cycle_cops(int which, int direction)
{
    bool saved;
    if (which == 1) {
        int row = (rr_cop_frequency_row(rr95_cop_frequency_choice()) + direction + RR_COP_FREQUENCY_COUNT) %
                  RR_COP_FREQUENCY_COUNT;
        saved = rr95_cop_frequency_select(rr_cop_frequency_shown(row));
        if (!saved) snprintf(error_text, sizeof error_text, "%s", rr95_cop_frequency_text(RR_COP_FREQUENCY_ERROR, 0));
    } else {
        int next = ((int)rr95_cop_aggression_choice() + direction + RR_COP_AGGRESSION_COUNT) % RR_COP_AGGRESSION_COUNT;
        saved = rr95_cop_aggression_select((RRCopAggression)next);
        if (!saved) snprintf(error_text, sizeof error_text, "%s", rr95_cop_aggression_text(RR_COP_AGGRESSION_ERROR, 0));
    }
    if (saved) *error_text = 0;
    redraw_popup();
}

static int __fastcall open_rider_aggression(MenuControl *control)
{
    (void)control;
    begin(POPUP_RIDER_AGGRESSION);
    row(0, 0, 0, HELP_RIDER_AGGRESSION, false);
    for (int i = 0; i < RR_RIDER_AGGRESSION_COUNT; ++i)
        row(i + 1, LABEL_RIDER_AGGRESSION_BASE + (uint32_t)rr_rider_aggression_shown(i), i + 1, HELP_RIDER_AGGRESSION,
            true);
    show(RR_RIDER_AGGRESSION_COUNT + 1, rr_rider_aggression_row(rr95_rider_aggression_choice()) + 1);
    return 0;
}

static int __fastcall open_rev_at_start(MenuControl *control)
{
    (void)control;
    begin(POPUP_REV_AT_START);
    row(0, 0, 0, HELP_REV_AT_START, false);
    for (int i = 0; i < RR_REV_AT_START_COUNT; ++i)
        row(i + 1, LABEL_REV_BASE + (uint32_t)i, i + 1, HELP_REV_AT_START, true);
    show(RR_REV_AT_START_COUNT + 1, (int)rr95_rev_at_start_choice() + 1);
    return 0;
}

static bool music_source_available(int source)
{
    return source == RR_RACE_MUSIC_3DO ? rr95_race_music_available() :
           source == RR_RACE_MUSIC_PS1 ? rr95_ps1_music_available() :
           source == RR_RACE_MUSIC_BAND ? rr95_band_songs_available() : source == RR_RACE_MUSIC_PC_MIDI;
}

static int __fastcall open_race_music(MenuControl *control)
{
    (void)control;
    begin(POPUP_RACE_MUSIC);
    row(0, 0, 0, HELP_RACE_MUSIC, false);
    static const int order[] = {RR_RACE_MUSIC_PC_MIDI, RR_RACE_MUSIC_3DO, RR_RACE_MUSIC_PS1, RR_RACE_MUSIC_BAND};
    static const uint32_t labels[] = {LABEL_PC_MIDI, LABEL_3DO_MUSIC, LABEL_BAND_SONGS, LABEL_PS1_MUSIC};
    static const uint32_t help[] = {HELP_PC_MIDI, HELP_3DO_MUSIC, HELP_BAND_SONGS, HELP_PS1_MUSIC};
    int count = 1, focus = 1;
    for (unsigned i = 0; i < sizeof order / sizeof order[0]; ++i) {
        int source = order[i];
        if (source == RR_RACE_MUSIC_PS1 && !rr95_ps1_music_enabled()) continue;
        bool available = music_source_available(source);
        music_sources[count] = source;
        row(count, labels[source], count, help[source], available);
        if (source == rr95_race_music_choice() && available) focus = count;
        ++count;
    }
    show(count, focus);
    return 0;
}

static bool feature_enabled(int kind)
{
    return kind == POPUP_SKIP_INTRO ? rr95_skip_intro_enabled() :
           kind == POPUP_WIDESCREEN ? rr95_widescreen_enabled() :
           kind == POPUP_MENU_ART ? rr95_menu_art_enabled() :
           kind == POPUP_HIGH_RES_FONT ? rr95_sharp_text_enabled() :
           kind == POPUP_ENGINE_SOUND ? rr95_ps1_engines_enabled() :
           kind == POPUP_SIREN ? rr95_siren_choice() == RR_SIREN_3DO :
           kind == POPUP_HQ_EFFECTS ? rr95_hq_effects_enabled() :
           kind == POPUP_HQ_MUSIC ? rr95_hq_music_enabled() :
           kind == POPUP_ODOMETER ? rr95_odometer_remaining() : rr95_background_game_enabled();
}

static bool feature_select(int kind, bool enabled)
{
    return kind == POPUP_SKIP_INTRO ? rr95_skip_intro_select(enabled) :
           kind == POPUP_WIDESCREEN ? rr95_widescreen_select(enabled) :
           kind == POPUP_MENU_ART ? rr95_menu_art_select(enabled) :
           kind == POPUP_HIGH_RES_FONT ? rr95_sharp_text_select(enabled) :
           kind == POPUP_ENGINE_SOUND ? rr95_ps1_engines_select(enabled) :
           kind == POPUP_SIREN ? rr95_siren_select(enabled ? RR_SIREN_3DO : RR_SIREN_PC) :
           kind == POPUP_HQ_EFFECTS ? rr95_hq_effects_select(enabled) :
           kind == POPUP_HQ_MUSIC ? rr95_hq_music_select(enabled) :
           kind == POPUP_ODOMETER ? rr95_odometer_select_remaining(enabled) : rr95_background_game_select(enabled);
}

static int __fastcall open_feature(MenuControl *control)
{
    int kind = control->dwCtrlId == LABEL_SKIP_INTRO ? POPUP_SKIP_INTRO :
               control->dwCtrlId == RR95_OPTIONS_WIDESCREEN ? POPUP_WIDESCREEN :
               control->dwCtrlId == RR95_OPTIONS_MENU_ART ? POPUP_MENU_ART :
               control->dwCtrlId == RR95_OPTIONS_HIGH_RES_FONT ? POPUP_HIGH_RES_FONT :
               control->dwCtrlId == LABEL_ENGINE_SOUND ? POPUP_ENGINE_SOUND :
               control->dwCtrlId == LABEL_SIREN ? POPUP_SIREN :
               control->dwCtrlId == LABEL_HQ_EFFECTS ? POPUP_HQ_EFFECTS :
               control->dwCtrlId == LABEL_HQ_MUSIC ? POPUP_HQ_MUSIC :
               control->dwCtrlId == LABEL_ODOMETER ? POPUP_ODOMETER : POPUP_BACKGROUND_GAME;
    feature_row = (int)(control - graphics_controls);
    begin(kind);
    if (kind == POPUP_HQ_MUSIC) rr95_hq_music_scan();
    if (kind == POPUP_HQ_EFFECTS) rr95_hq_effects_scan();
    bool available = kind == POPUP_ENGINE_SOUND ? rr95_ps1_engines_available() :
                     kind == POPUP_SIREN ? rr95_siren_3do_available() :
                     kind == POPUP_MENU_ART ? rr95_menu_art_available() :
                     kind == POPUP_HQ_EFFECTS ? rr95_hq_effects_available() :
                     kind != POPUP_HQ_MUSIC || rr95_hq_music_available();
    uint32_t help = control->dwHelpId;
    row(0, 0, 0, help, false);
    row(1, kind == POPUP_ENGINE_SOUND ? LABEL_PC_SOUND : kind == POPUP_SIREN ? LABEL_PC_SIREN :
        kind == POPUP_HQ_MUSIC ? LABEL_HQ_ORIGINAL : kind == POPUP_HQ_EFFECTS ? LABEL_EFFECTS_ORIGINAL :
        kind == POPUP_ODOMETER ? LABEL_ODO_RIDDEN : LABEL_OFF,
        1, kind == POPUP_ENGINE_SOUND ? HELP_PC_SOUND : kind == POPUP_SIREN ? HELP_PC_SIREN : help, true);
    row(2, kind == POPUP_ENGINE_SOUND ? LABEL_PS1_SOUND : kind == POPUP_SIREN ? LABEL_3DO_SIREN :
        kind == POPUP_HQ_MUSIC ? LABEL_HQ_HIGH : kind == POPUP_HQ_EFFECTS ? LABEL_EFFECTS_HIGH :
        kind == POPUP_ODOMETER ? LABEL_ODO_REMAINING : LABEL_ON,
        2, kind == POPUP_ENGINE_SOUND ? HELP_PS1_SOUND : kind == POPUP_SIREN ? HELP_3DO_SIREN : help, available);
    show(3, feature_enabled(kind) && available ? 2 : 1);
    return 0;
}

static int __fastcall open_sky(MenuControl *control)
{
    feature_row = (int)(control - graphics_controls);
    begin(POPUP_SKY);
    clouds_3do_ready = rr95_clouds_available(RR_CLOUDS_3DO);
    row(0, 0, 0, HELP_SKY_DONE, false);
    row(1, LABEL_SKY_STYLE, 1, HELP_SKY_STYLE, true);
    row(2, LABEL_SKY_CLOUDS, 2, HELP_SKY_CLOUDS, true);
    row(3, LABEL_SKY_HAZE, 3, HELP_SKY_HAZE, true);
    row(4, LABEL_SKY_DONE, 4, HELP_SKY_DONE, true);
    for (int i = 0; i < 5; ++i) popup[i].nW = 318;
    show(5, 1);
    return 0;
}

static void cycle_look(int which, int direction)
{
    bool saved = true, changed = false;
    if (popup_kind == POPUP_RACE_PICTURE) {
        if (which == 1) saved = rr95_race_picture_select(rr95_race_picture_choice() == RR_RACE_PICTURE_CRISP ?
                                                        RR_RACE_PICTURE_SMOOTH : RR_RACE_PICTURE_CRISP);
        else if (which == 2) saved = rr95_race_detail_select(!rr95_race_detail_enabled());
        else if (which == 4) saved = rr95_sky_filter_select(rr95_sky_filter_choice() == RR_SKY_FILTER_CRISP ?
                                                            RR_SKY_FILTER_SMOOTH : RR_SKY_FILTER_CRISP);
        else if (which == 5) {
            int next = ((int)rr95_draw_distance_choice() + direction + RR_DRAW_DISTANCE_COUNT) % RR_DRAW_DISTANCE_COUNT;
            saved = rr95_draw_distance_select((RRDrawDistance)next);
        }
        else saved = rr95_twin_select(!rr95_twin_enabled());
        changed = saved;
    } else if (which == 1) {
        RRSkyStyle next = shown_sky() == RR_SKY_FLAT ? RR_SKY_SATURN : RR_SKY_FLAT;
        if (rr95_sky_style_available(next)) {
            saved = rr95_sky_style_select(next);
            changed = true;
        }
    } else if (which == 3) {
        saved = rr95_distance_haze_select(rr95_distance_haze_choice() == RR_DISTANCE_HAZE_3DO ?
                                          RR_DISTANCE_HAZE_OFF : RR_DISTANCE_HAZE_3DO);
        changed = saved;
    } else {
        clouds_3do_ready = rr95_clouds_available(RR_CLOUDS_3DO);
        int current = (int)rr95_clouds_mode(), choice = current;
        for (int i = 0; i < RR_CLOUDS_COUNT; ++i) {
            choice = (choice + direction + RR_CLOUDS_COUNT) % RR_CLOUDS_COUNT;
            if (choice == RR_CLOUDS_3DO ? clouds_3do_ready : rr95_clouds_available((RRClouds)choice)) break;
        }
        if (choice != current) {
            saved = rr95_clouds_select((RRClouds)choice);
            changed = true;
        }
    }
    if (!saved) snprintf(error_text, sizeof error_text, "%s", rr_display_text(RR_TEXT_FEATURE_ERROR));
    else if (changed) *error_text = 0;
    redraw_popup();
}

static int __fastcall open_race_picture(MenuControl *control)
{
    feature_row = (int)(control - graphics_controls);
    begin(POPUP_RACE_PICTURE);
    row(0, 0, 0, HELP_RACE_PICTURE_MENU, false);
    row(1, LABEL_PICTURE_FILTER, 1, HELP_RACE_PICTURE, true);
    row(2, LABEL_FULL_RACE_DETAIL, 2, HELP_FULL_RACE_DETAIL, true);
    row(3, LABEL_RACE_COLORS, 3, HELP_RACE_COLORS, true);
    row(4, LABEL_SKY_FILTER, 4, HELP_SKY_FILTER, true);
    row(5, LABEL_DRAW_DISTANCE, 5, HELP_DRAW_DISTANCE, true);
    row(6, LABEL_SKY_DONE, 6, HELP_SKY_DONE, true);
    for (int i = 0; i < 7; ++i) {
        popup[i].nW = 318;
        popup[i].nY = 300 + (i - 1) * popup[i].nH;
    }
    show(7, 1);
    return 0;
}

static int __fastcall open_bike_shadows(MenuControl *control)
{
    feature_row = (int)(control - graphics_controls);
    begin(POPUP_BIKE_SHADOWS);
    row(0, 0, 0, HELP_BIKE_SHADOWS, false);
    row(1, LABEL_SHADOWS_SOLID, 1, HELP_BIKE_SHADOWS, true);
    row(2, LABEL_SHADOWS_3DO, 2, HELP_BIKE_SHADOWS, true);
    show(3, rr95_bike_shadows_choice() == RR_BIKE_SHADOWS_3DO ? 2 : 1);
    return 0;
}

static int __fastcall open_resolution(MenuControl *control)
{
    feature_row = (int)(control - graphics_controls);
    begin(POPUP_RESOLUTION);
    row(0, 0, 0, HELP_RESOLUTION, false);
    row(1, NATIVE_LOW_RES, 1, HELP_RESOLUTION, true);
    row(2, LABEL_INSET_CLASSIC, 2, HELP_RESOLUTION, true);
    row(3, LABEL_INSET_WIDE, 3, HELP_RESOLUTION, true);
    row(4, NATIVE_HIGH_RES, 4, HELP_RESOLUTION, true);
    int count = 5;
    if (rr95_race_resolution_enabled()) {
        row(5, LABEL_540P, 5, HELP_RESOLUTION, true);
        row(6, LABEL_720P, 6, HELP_RESOLUTION, true);
        row(7, LABEL_1080P, 7, HELP_RESOLUTION, true);
        count = 8;
        for (int i = 0; i < count; ++i) popup[i].nY = 480 - (count - i) * popup[i].nH;
    }
    show(count, g_bHiRes ? 4 + rr95_race_resolution_choice() : !g_bInset ? 1 : rr95_inset_wide() ? 3 : 2);
    return 0;
}

static int __fastcall open_opponents(MenuControl *control)
{
    (void)control;
    begin(POPUP_OPPONENTS);
    int room = DIALOG_WINDOW_COUNT - g_dwDialogControlCount - 2;
    if (room > STOP_COUNT) room = STOP_COUNT;
    if (room < 0) room = 0;
    bool keep[STOP_COUNT] = {false};
    for (int i = 0; i < room; ++i)
        for (int j = 0; j < STOP_COUNT; ++j)
            if (opponent_stops[j] == stop_priority[i]) keep[j] = true;
    int focus = 0, current = rr95_opponents_choice();
    shown_stop_count = 0;
    row(0, 0, 0, HELP_OPPONENTS, false);
    for (int j = 0; j < STOP_COUNT; ++j) {
        if (!keep[j]) continue;
        int i = ++shown_stop_count;
        shown_stops[i - 1] = opponent_stops[j];
        row(i, LABEL_OPPONENTS_STOP + (uint32_t)j, i, HELP_OPPONENTS, true);
        popup[i].nX = 316 + (i - 1) % STOP_COLUMNS * 66;
        popup[i].nY = 300 + (i - 1) / STOP_COLUMNS * 36;
        popup[i].nW = 62;
        if (opponent_stops[j] == current) focus = i;
    }
    int y = 300 + (shown_stop_count + STOP_COLUMNS - 1) / STOP_COLUMNS * 36;
    int exact = shown_stop_count + 1;
    row(exact, LABEL_OPPONENTS_EXACT, EDIT_ACTION, HELP_OPPONENTS, true);
    popup[exact].nY = y;
    show(exact + 1, focus ? focus : exact);
    return 0;
}

static int __fastcall open_start(MenuControl *control)
{
    (void)control;
    begin(POPUP_START);
    int start = rr95_opponents_start_choice(), last = rr95_opponents_choice() + 1;
    row(0, 0, 0, HELP_START, false);
    row(1, LABEL_START_ORIGINAL, 1, HELP_START, true);
    row(2, LABEL_START_FIRST, 2, HELP_START, true);
    row(3, LABEL_START_LAST, 3, HELP_START, true);
    row(4, LABEL_START_EXACT, EDIT_ACTION, HELP_START, true);
    show(5, !start ? 1 : start == 1 ? 2 : start == last ? 3 : 4);
    return 0;
}

static bool parse_count(const char *text, int high, int *value)
{
    if (!*text || strlen(text) > 3) return false;
    int number = 0;
    for (const char *p = text; *p; ++p) {
        if (*p < '0' || *p > '9') return false;
        number = number * 10 + (*p - '0');
    }
    if (number > high) return false;
    *value = number;
    return true;
}

static bool choose_opponents(int kind, int value)
{
    bool saved = kind == POPUP_OPPONENTS ? rr95_opponents_select(value) : rr95_opponents_select_start(value);
    if (!saved) {
        snprintf(error_text, sizeof error_text, "%s", rr_display_text(RR_TEXT_FEATURE_ERROR));
        return false;
    }
    popup_kind = POPUP_NONE;
    *error_text = 0;
    ResetDialogFocus();
    return true;
}

static void cycle_language(int direction)
{
    int choice = language_draft;
    for (int i = 0; i < RR_LANGUAGE_COUNT; ++i) {
        choice += direction;
        if (choice < 0) choice = RR_LANGUAGE_COUNT - 1;
        if (choice >= RR_LANGUAGE_COUNT) choice = 0;
        if (language_available[choice]) break;
    }
    language_draft = (RRLanguage)choice;
    *error_text = 0;
    SetFocus(popup[language_value].hWnd);
    redraw_popup();
}

static void cycle_units(int direction)
{
    units_draft = (RRUnits)((units_draft + RR_UNITS_COUNT + direction) % RR_UNITS_COUNT);
    *error_text = 0;
    SetFocus(popup[units_value].hWnd);
    redraw_popup();
}

int rr95_sound_mix_open(MenuControl *control)
{
    (void)control;
    begin(POPUP_SOUND_MIX);
    for (int row = 0; row < 7; ++row) {
        mix_saved_rows[row][0] = g_aMixerRows[row][4];
        mix_saved_rows[row][1] = g_aMixerRows[row][5];
    }
    mix_saved_menu = rr95_menu_music_volume();
    mix_saved_pedestrians = rr95_pedestrian_volume();
    mix_saved_videos = rr95_video_volume();
    mix_saved_menu_muted = rr95_menu_music_muted();
    mix_saved_pedestrian_muted = rr95_pedestrian_muted();
    mix_saved_video_muted = rr95_video_muted();
    row(0, 0, 0, HELP_MIX_DONE, false);
    popup[0].nX = MIX_LEFT;
    popup[0].nY = MIX_TOP;
    popup[0].nW = popup[0].nH = 0;
    for (int i = 1; i <= MIX_ROWS; ++i) {
        row(i, LABEL_MIX + (uint32_t)i - 1, i, HELP_MIX + (uint32_t)i - 1, true);
        popup[i].nX = MIX_LEFT;
        popup[i].nY = MIX_TOP + (i - 1) * MIX_ROW_HEIGHT;
        popup[i].nW = MIX_ROW_WIDTH;
        popup[i].nH = MIX_ROW_HEIGHT;
        popup[i].dwFlags |= 0xc;
    }
    row(MIX_ROWS + 1, LABEL_MIX_DONE, MIX_ROWS + 1, HELP_MIX_DONE, true);
    popup[MIX_ROWS + 1].nX = MIX_LEFT;
    popup[MIX_ROWS + 1].nY = MIX_TOP + MIX_ROWS * MIX_ROW_HEIGHT;
    popup[MIX_ROWS + 1].nW = MIX_ROW_WIDTH;
    popup[MIX_ROWS + 1].nH = 28;
    popup[MIX_ROWS + 1].dwFlags |= 0xc;
    show(MIX_ROWS + 2, 1);
    /* The first help redraw can erase this row while clearing the previous help box. */
    RenderDialogItem(&popup[1], g_pFocusedDialogItem);
    return 1;
}

static int mix_key(MenuControl *control, uint32_t message, uintptr_t key)
{
    int mix = mix_row(control);
    if (mix < 0 || g_nDialogCursorDepth || message != WM_KEYDOWN) return 0;
    int direction = key == VK_LEFT || key == VK_NUMPAD4 ? -1 : key == VK_RIGHT || key == VK_NUMPAD6 ? 1 : 0;
    if (!direction) return 0;
    mix_set(mix, mix_level(mix) + direction * MIX_STEP);
    *error_text = 0;
    RenderDialogItem(control, g_pFocusedDialogItem);
    return 1;
}

static void mix_restore(void)
{
    mix_release();
    for (int row = 0; row < 7; ++row) {
        g_aMixerRows[row][4] = mix_saved_rows[row][0];
        g_aMixerRows[row][5] = mix_saved_rows[row][1];
    }
    rr95_sound_mix_set(mix_saved_menu, mix_saved_pedestrians, mix_saved_videos);
    rr95_sound_mix_mute(mix_saved_menu_muted, mix_saved_pedestrian_muted, mix_saved_video_muted);
    mix_apply();
}

static int mix_activate(MenuControl *control, int action)
{
    if (action >= 1 && action <= MIX_ROWS) {
        int source = mix_source[action - 1];
        if (source == MIX_MENU_MUSIC)
            rr95_sound_mix_mute(!rr95_menu_music_muted(), rr95_pedestrian_muted(), rr95_video_muted());
        else if (source == MIX_PEDESTRIANS)
            rr95_sound_mix_mute(rr95_menu_music_muted(), !rr95_pedestrian_muted(), rr95_video_muted());
        else if (source == MIX_VIDEOS)
            rr95_sound_mix_mute(rr95_menu_music_muted(), rr95_pedestrian_muted(), !rr95_video_muted());
        else g_aMixerRows[source][5] = (BYTE)g_aMixerRows[source][5] ? 0 : 1;
        mix_apply();
        *error_text = 0;
        RenderDialogItem(control, g_pFocusedDialogItem);
        return 0;
    }
    mix_release();
    if (!rr95_sound_mix_save()) {
        snprintf(error_text, sizeof error_text, "%s", rr_display_text(RR_TEXT_MIX_ERROR));
        redraw_popup();
        return 0;
    }
    popup_kind = POPUP_NONE;
    *error_text = 0;
    ResetDialogFocus();
    return 0;
}

unsigned rr95_display_menu_help_format(MenuControl *control)
{
    if (popup_kind == POPUP_CD_PLAYER && control > &popup[0] && control < &popup[CD_ROWS]) {
        unsigned format = graphics_controls[feature_row].dwDrawFlags;
        return control->dwHelpId == RR95_CD_HELP_PLAYER && !*error_text ? RR95_CD_HELP_FORMAT | format : format;
    }
    if (control->dwHelpId == RR95_CD_HELP_PLAYER && !*error_text) return RR95_CD_HELP_FORMAT | control->dwDrawFlags;
    if (popup_kind == POPUP_SOUND_MIX && (mix_row(control) >= 0 || control == &popup[MIX_ROWS + 1]))
        return 0x4852;
    if ((popup_kind == POPUP_COPS && control > &popup[0] && control < &popup[popup_count]) ||
        (popup_kind == POPUP_FRAME_LIMIT && control >= &popup[1] && control <= &popup[4]))
        return 0x4852;
    return control->dwDrawFlags;
}

int rr95_display_menu_draw_help(void *window, unsigned format)
{
    cd_help_visible = (format & RR95_CD_HELP_FORMAT) && rr95_cd_player_draw_help(window);
    return cd_help_visible;
}

void rr95_display_menu_refresh_cd_help(void)
{
    MenuControl *control = g_pFocusedDialogItem;
    if (!cd_help_visible || !g_bHudPanelRestoreDue || *error_text || g_dwCurrentScreen != MENU_SCREEN_GRAPHICS || !control)
        return;
    if (!g_bPopupBoxVisible && control->dwCtrlId == RR95_CD_LABEL_PLAYER)
        RenderDialogItem(control, control);
    else if (g_bPopupBoxVisible && popup_kind == POPUP_CD_PLAYER)
        redraw_popup();
}

static void mix_release(void)
{
    HWND window = mix_pressed ? mix_pressed->hWnd : NULL;
    mix_pressed = NULL;
    mix_dragging = mix_pressed_mute = false;
    if (window && shim_window_captured() == window) shim_window_capture(NULL);
}

static bool mix_mute_hit(MenuControl *control, POINT point)
{
    int middle = control->nH / 2;
    SIZE size;
    RR95MixColumns columns = mix_measure(&size);
    RECT box = {columns.mute_left, middle - 7, columns.mute_left + 14, middle + 7};
    if (PtInRect(&box, point)) return true;
    box = (RECT){columns.mute_left + MIX_MUTE_GAP, middle - size.cy / 2,
                 columns.mute_left + MIX_MUTE_GAP + size.cx, middle + (size.cy + 1) / 2};
    if (box.right > control->nW) box.right = control->nW;
    return PtInRect(&box, point);
}

static void mix_mouse_level(MenuControl *control, int x)
{
    int width = mix_measure(NULL).track_right - MIX_TRACK_LEFT;
    int value = (x - MIX_TRACK_LEFT) * 100 + mix_drag_bias;
    int level = value <= 0 ? 0 : value >= width * 100 ? 100 : (value + width / 2) / width;
    if (level == mix_level(mix_row(control))) return;
    mix_set(mix_row(control), level);
    *error_text = 0;
    RenderDialogItem(control, g_pFocusedDialogItem);
}

int rr95_display_menu_mouse(MenuControl *control, uint32_t message, uintptr_t buttons, intptr_t position)
{
    if (message == WM_CAPTURECHANGED || message == WM_CANCELMODE || message == WM_DESTROY) {
        if (mix_pressed == control) mix_release();
        return 0;
    }
    int index = mix_row(control);
    if (index < 0 || g_nDialogCursorDepth) return 0;
    POINT point = {(short)LOWORD(position), (short)HIWORD(position)};
    if (message == WM_LBUTTONDOWN) {
        mix_release();
        g_hMousePressedWindow = NULL;
        SetFocus(control->hWnd);
        mix_pressed = control;
        mix_pressed_mute = mix_mute_hit(control, point);
        int middle = control->nH / 2;
        int track_right = mix_measure(NULL).track_right;
        int thumb = MIX_TRACK_LEFT + (track_right - MIX_TRACK_LEFT) * mix_level(index) / 100;
        RECT handle = {thumb - 3, middle - 9, thumb + 3, middle + 9};
        RECT track = {MIX_TRACK_LEFT - 1, middle - 5, track_right + 1, middle + 5};
        bool on_thumb = PtInRect(&handle, point);
        mix_dragging = on_thumb || PtInRect(&track, point);
        mix_drag_bias = on_thumb ? mix_level(index) * (track_right - MIX_TRACK_LEFT) -
                                   (point.x - MIX_TRACK_LEFT) * 100 : 0;
        shim_window_capture(control->hWnd);
        if (mix_dragging && !on_thumb) mix_mouse_level(control, point.x);
        return 1;
    }
    if (message == WM_MOUSEMOVE && mix_pressed == control) {
        if (!(buttons & MK_LBUTTON)) mix_release();
        else if (mix_dragging) mix_mouse_level(control, point.x);
        return 1;
    }
    if (message == WM_LBUTTONUP) {
        bool mute = mix_pressed == control && mix_pressed_mute && mix_mute_hit(control, point);
        if (mix_pressed == control && mix_dragging) mix_mouse_level(control, point.x);
        mix_release();
        if (mute) mix_activate(control, index + 1);
        return 1;
    }
    if (message == WM_RBUTTONDOWN || message == WM_MBUTTONDOWN) {
        g_hMousePressedWindow = NULL;
        SetFocus(control->hWnd);
        return 1;
    }
    return message == WM_RBUTTONUP || message == WM_MBUTTONUP;
}

int rr95_display_menu_pad_blocked(MenuControl *control)
{
    if (!control) return 0;
    return (popup_kind == POPUP_WINDOW && (control == &popup[2] || control == &popup[3])) ||
           (popup_kind == POPUP_START && control == &popup[4]);
}

static int number_key(MenuControl *control, uint32_t message, uintptr_t key)
{
    if (!rr95_display_menu_pad_blocked(control) || !control->bEnabled || editing || g_nDialogCursorDepth ||
        message != WM_KEYDOWN) return 0;
    int direction = key == VK_LEFT || key == VK_NUMPAD4 ? -1 : key == VK_RIGHT || key == VK_NUMPAD6 ? 1 : 0;
    if (!direction) return 0;
    if (popup_kind == POPUP_WINDOW) {
        bool width = control->dwCtrlId == LABEL_WIDTH;
        uint32_t *value = width ? &draft.window.width : &draft.window.height;
        uint32_t step = width ? 640 : 480, minimum = width ? 320 : 240;
        uint32_t next = direction > 0 ? (*value / step + 1) * step : (*value - 1) / step * step;
        *value = next < minimum ? minimum : next > 16384 ? 16384 : next;
        *error_text = 0;
    } else {
        int current = rr95_opponents_start_choice(), high = rr95_opponents_choice() + 1;
        int next = (current ? current : high) + direction;
        if (next < 1) next = 1;
        if (next > high) next = high;
        if (next != current && !rr95_opponents_select_start(next))
            snprintf(error_text, sizeof error_text, "%s", rr_display_text(RR_TEXT_FEATURE_ERROR));
        else *error_text = 0;
    }
    redraw_popup();
    return 1;
}

int rr95_display_menu_key(MenuControl *control, uint32_t message, uintptr_t key)
{
    if (number_key(control, message, key)) return 1;
    if (popup_kind == POPUP_SOUND_MIX) {
        if (message == WM_KEYDOWN) mix_release();
        return mix_key(control, message, key);
    }
    bool look_row = (popup_kind == POPUP_SKY && (control == &popup[1] || control == &popup[2] || control == &popup[3])) ||
                    (popup_kind == POPUP_RACE_PICTURE && control >= &popup[1] && control < &popup[popup_count - 1]);
    if (look_row && !g_nDialogCursorDepth && (message == WM_KEYDOWN || message == WM_SYSKEYDOWN)) {
        int direction = key == VK_LEFT || key == VK_NUMPAD4 ? -1 : key == VK_RIGHT || key == VK_NUMPAD6 ? 1 : 0;
        if (!direction) return 0;
        cycle_look((int)(control - popup), direction);
        return 1;
    }
    bool cops_key = popup_kind == POPUP_COPS && (control == &popup[1] || control == &popup[2]);
    if (cops_key && !g_nDialogCursorDepth && (message == WM_KEYDOWN || message == WM_SYSKEYDOWN)) {
        int direction = key == VK_LEFT || key == VK_NUMPAD4 ? -1 : key == VK_RIGHT || key == VK_NUMPAD6 ? 1 : 0;
        if (!direction) return 0;
        cycle_cops((int)(control - popup), direction);
        return 1;
    }
    bool cd_row = popup_kind == POPUP_CD_PLAYER && (control == &popup[CD_ROW_MODE] ||
                  (control >= &popup[CD_ROW_NOISE] && control <= &popup[CD_ROW_SONG]));
    if (cd_row && !g_nDialogCursorDepth && !rr95_cd_player_capturing() &&
        (message == WM_KEYDOWN || message == WM_SYSKEYDOWN)) {
        int direction = key == VK_LEFT || key == VK_NUMPAD4 ? -1 : key == VK_RIGHT || key == VK_NUMPAD6 ? 1 : 0;
        if (!direction) return 0;
        change_cd_row((int)(control - popup), direction);
        return 1;
    }
    if (popup_kind != POPUP_LANGUAGE || g_nDialogCursorDepth ||
        (message != WM_KEYDOWN && message != WM_SYSKEYDOWN)) return 0;
    if (key != VK_LEFT && key != VK_RIGHT) return 0;
    int direction = key == VK_LEFT ? -1 : 1;
    if (language_value && (control == &popup[language_value - 1] || control == &popup[language_value] ||
                           control == &popup[language_value + 1])) cycle_language(direction);
    else if (units_value && (control == &popup[units_value - 1] || control == &popup[units_value] ||
                             control == &popup[units_value + 1])) cycle_units(direction);
    else return 0;
    return 1;
}

static void selector_rows(int value, uint32_t previous, uint32_t label, uint32_t next, int y, bool arrows)
{
    row(value - 1, previous, -1, HELP_LANGUAGE, arrows);
    row(value, label, 1, HELP_LANGUAGE, true);
    row(value + 1, next, -2, HELP_LANGUAGE, arrows);
    const int x[] = {416, 446, 596}, widths[] = {30, 150, 30};
    for (int i = 0; i < 3; ++i) {
        popup[value - 1 + i].nX = x[i];
        popup[value - 1 + i].nY = y;
        popup[value - 1 + i].nW = widths[i];
    }
    popup[value - 1].dwFlags |= CONTROL_NO_FOCUS;
    popup[value + 1].dwFlags |= CONTROL_NO_FOCUS;
}

static int __fastcall open_language(MenuControl *control)
{
    (void)control;
    begin(POPUP_LANGUAGE);
    language_value = 2;
    units_value = 6;
    language_apply = language_value && units_value ? 8 : 4;
    language_cancel = language_apply + 1;
    row(0, 0, 0, HELP_LANGUAGE, false);
    popup[0].nW = 310;
    if (language_value) {
        int count = 0;
        for (int i = 0; i < RR_LANGUAGE_COUNT; ++i) {
            language_available[i] = i == RR_LANGUAGE_AUTO || rr95_language_available((RRLanguage)i);
            if (language_available[i]) ++count;
        }
        language_draft = rr95_language_choice();
        if ((unsigned)language_draft >= RR_LANGUAGE_COUNT || !language_available[language_draft])
            language_draft = RR_LANGUAGE_AUTO;
        selector_rows(language_value, LABEL_LANGUAGE_PREVIOUS, LABEL_LANGUAGE_VALUE, LABEL_LANGUAGE_NEXT, 300, count > 1);
    }
    if (units_value) {
        units_draft = rr95_units_choice();
        if ((unsigned)units_draft >= RR_UNITS_COUNT) units_draft = RR_UNITS_AUTO;
        if (language_value) {
            row(4, 0, 0, HELP_LANGUAGE, false);
            popup[4].dwFlags |= CONTROL_NO_FOCUS;
            popup[4].nW = popup[4].nH = 0;
        }
        selector_rows(units_value, LABEL_UNITS_PREVIOUS, LABEL_UNITS_VALUE, LABEL_UNITS_NEXT, language_value ? 336 : 300, true);
    }
    row(language_apply, LABEL_APPLY, 2, HELP_LANGUAGE, true);
    row(language_cancel, LABEL_CANCEL, 0, HELP_LANGUAGE, true);
    popup[language_apply].nY = language_value && units_value ? 372 : 336;
    popup[language_cancel].nY = popup[language_apply].nY + 36;
    popup[language_apply].nW = popup[language_cancel].nW = 310;
    int count = language_cancel + 1;
    const int values[] = {language_value, units_value};
    const uint32_t labels[] = {LABEL_LANGUAGE_CAPTION, LABEL_UNITS_CAPTION};
    for (int i = 0; i < 2; ++i) {
        if (!values[i]) continue;
        row(count, labels[i], 0, HELP_LANGUAGE, false);
        popup[count].dwFlags |= CONTROL_NO_FOCUS;
        popup[count].nX = 316;
        popup[count].nY = popup[values[i]].nY;
        popup[count++].nW = 100;
    }
    show(count, language_value ? language_value : units_value);
    return 0;
}

static int __fastcall edit_done(MenuControl *control)
{
    if (popup_kind == POPUP_OPPONENTS || popup_kind == POPUP_START) {
        bool enter = control->dwDrawFlags == VK_RETURN;
        int kind = popup_kind, value = 0;
        int high = kind == POPUP_OPPONENTS ? 250 : rr95_opponents_choice() + 1;
        editing = false;
        control->pCallback = (void *)activate;
        control->dwDrawFlags = 0x4850;
        *error_text = 0;
        if (enter && parse_count(number_text, high, &value) && (kind == POPUP_OPPONENTS || value >= 1)) {
            if (choose_opponents(kind, value)) return 0;
        } else if (enter) {
            if (kind == POPUP_OPPONENTS)
                snprintf(error_text, sizeof error_text, "%s", rr_display_text(RR_TEXT_OPPONENTS_ERROR));
            else
                snprintf(error_text, sizeof error_text, rr_display_text(RR_TEXT_PLACE_ERROR), high);
        }
        redraw_popup();
        return 0;
    }
    if (control->dwDrawFlags == VK_RETURN) {
        uint32_t value;
        bool width = control->dwCtrlId == LABEL_WIDTH;
        if (rr_display_parse_dimension(width ? width_text : height_text, width ? 320 : 240, &value)) {
            if (width) draft.window.width = value;
            else draft.window.height = value;
            *error_text = 0;
        } else snprintf(error_text, sizeof error_text, "%s",
                        rr_display_text(width ? RR_TEXT_WIDTH_ERROR : RR_TEXT_HEIGHT_ERROR));
    } else if (control->dwDrawFlags == VK_ESCAPE) {
        *error_text = 0;
    }
    editing = false;
    control->pCallback = (void *)activate;
    control->dwDrawFlags = 0x4850;
    redraw_popup();
    return 0;
}

static int __fastcall activate(MenuControl *control)
{
    int action = control->nNextScreen;
    if (action && !control->bEnabled) return 0;
    if (popup_kind == POPUP_SOUND_MIX && !action) mix_restore();
    else if (popup_kind == POPUP_SOUND_MIX) return mix_activate(control, action);
    if (!action) {
        editing = false;
        popup_kind = POPUP_NONE;
        *error_text = 0;
        ResetDialogFocus();
        return 0;
    }
    if (popup_kind == POPUP_FRAME_LIMIT && action == 1) {
        if (rr95_vsync_select(!rr95_vsync_enabled())) *error_text = 0;
        else snprintf(error_text, sizeof error_text, "%s", rr_display_text(RR_TEXT_FEATURE_ERROR));
        redraw_popup();
        return 0;
    }
    if (popup_kind == POPUP_FRAME_LIMIT) {
        if (!rr95_frame_limit_select((uint32_t)action)) {
            snprintf(error_text, sizeof error_text, "%s", rr_display_text(RR_TEXT_FRAME_LIMIT_ERROR));
            redraw_popup();
            return 0;
        }
        popup_kind = POPUP_NONE;
        *error_text = 0;
        ResetDialogFocus();
        return 0;
    }
    if (popup_kind == POPUP_OPPONENTS || popup_kind == POPUP_START) {
        if (action == EDIT_ACTION) {
            int current = rr95_opponents_choice(), start = rr95_opponents_start_choice();
            snprintf(number_text, sizeof number_text, "%d",
                     popup_kind == POPUP_OPPONENTS ? current : start ? start : current + 1);
            editing = true;
            editing_id = control->dwCtrlId;
            control->pCallback = (void *)edit_done;
            InitializeTextInput(control, number_text, 4);
            return 0;
        }
        int value = popup_kind == POPUP_OPPONENTS ? shown_stops[action - 1]
                  : action == 1 ? 0 : action == 2 ? 1 : rr95_opponents_choice() + 1;
        if (!choose_opponents(popup_kind, value)) redraw_popup();
        return 0;
    }
    if (popup_kind == POPUP_SKIP_INTRO || popup_kind == POPUP_BACKGROUND_GAME || popup_kind == POPUP_ODOMETER ||
        popup_kind == POPUP_WIDESCREEN || popup_kind == POPUP_MENU_ART || popup_kind == POPUP_HIGH_RES_FONT ||
        popup_kind == POPUP_HQ_MUSIC || popup_kind == POPUP_ENGINE_SOUND || popup_kind == POPUP_HQ_EFFECTS ||
        popup_kind == POPUP_SIREN) {
        bool redraw_fonts = popup_kind == POPUP_HIGH_RES_FONT;
        if (!feature_select(popup_kind, action == 2)) {
            if (action == 2 && ((popup_kind == POPUP_HQ_MUSIC && !rr95_hq_music_available()) ||
                                (popup_kind == POPUP_HQ_EFFECTS && !rr95_hq_effects_available()) ||
                                (popup_kind == POPUP_MENU_ART && !rr95_menu_art_available()) ||
                                (popup_kind == POPUP_ENGINE_SOUND && !rr95_ps1_engines_available()) ||
                                (popup_kind == POPUP_SIREN && !rr95_siren_3do_available()))) {
                popup[2].bEnabled = false;
                EnableWindow(popup[2].hWnd, FALSE);
                SetFocus(popup[1].hWnd);
                *error_text = 0;
            } else snprintf(error_text, sizeof error_text, "%s", rr_display_text(RR_TEXT_FEATURE_ERROR));
            redraw_popup();
            return 0;
        }
        popup_kind = POPUP_NONE;
        *error_text = 0;
        ResetDialogFocus();
        if (redraw_fonts) {
            RefreshDialogMessage();
            RefreshDialogFocus(NULL);
        }
        return 0;
    }
    if (popup_kind == POPUP_SKY || popup_kind == POPUP_RACE_PICTURE) {
        if (control != &popup[popup_count - 1]) {
            cycle_look(action, 1);
            return 0;
        }
        popup_kind = POPUP_NONE;
        *error_text = 0;
        ResetDialogFocus();
        return 0;
    }
    if (popup_kind == POPUP_RESOLUTION) {
        if (action < 1 || action >= popup_count) return 0;
        if (((action == 2 || action == 3) && !rr95_inset_wide_select(action == 3)) ||
            (action >= 4 && !rr95_race_resolution_select((RRRaceResolution)(action - 4)))) {
            snprintf(error_text, sizeof error_text, "%s", rr_display_text(RR_TEXT_FEATURE_ERROR));
            redraw_popup();
            return 0;
        }
        SetResolutionMode(action == 1 ? 1 : action >= 4 ? 3 : 2);
        popup_kind = POPUP_NONE;
        *error_text = 0;
        ResetDialogFocus();
        return 0;
    }
    if (popup_kind == POPUP_BIKE_SHADOWS) {
        if (action < 1 || action > RR_BIKE_SHADOWS_COUNT) return 0;
        if (!rr95_bike_shadows_select((RRBikeShadows)(action - 1))) {
            snprintf(error_text, sizeof error_text, "%s", rr_display_text(RR_TEXT_FEATURE_ERROR));
            redraw_popup();
            return 0;
        }
        popup_kind = POPUP_NONE;
        *error_text = 0;
        ResetDialogFocus();
        return 0;
    }
    if (popup_kind == POPUP_RACE_MUSIC) {
        if (action < 1 || action >= popup_count) return 0;
        int source = music_sources[action];
        if (!music_source_available(source)) {
            popup[action].bEnabled = false;
            EnableWindow(popup[action].hWnd, FALSE);
            SetFocus(popup[1].hWnd);
            *error_text = 0;
            redraw_popup();
            return 0;
        }
        if (!rr95_race_music_select(source)) {
            snprintf(error_text, sizeof error_text, "%s", rr_display_text(RR_TEXT_RACE_MUSIC_ERROR));
            redraw_popup();
            return 0;
        }
        popup_kind = POPUP_NONE;
        *error_text = 0;
        ResetDialogFocus();
        return 0;
    }
    if (popup_kind == POPUP_CUTSCENES || popup_kind == POPUP_SHOWROOM) {
        bool showroom = popup_kind == POPUP_SHOWROOM;
        if (action < 1 || action > (showroom ? RR95_SHOWROOM_TYPES : 4)) return 0;
        int choice = action - 1;
        bool available = showroom ? rr95_showroom_available(choice) : rr95_videos_available(choice);
        if (!available || !(showroom ? rr95_showroom_select(choice) : rr95_videos_select(choice))) {
            snprintf(error_text, sizeof error_text, "%s", rr_display_text(RR_TEXT_VIDEO_ERROR));
            redraw_popup();
            return 0;
        }
        popup_kind = POPUP_NONE;
        *error_text = 0;
        ResetDialogFocus();
        return 0;
    }
    if (popup_kind == POPUP_CD_PLAYER) {
        if (action != CD_ROW_DONE) {
            if (action >= CD_ROW_MODE && action < CD_ROW_DONE) change_cd_row(action, 1);
            return 0;
        }
        popup_kind = POPUP_NONE;
        *error_text = 0;
        ResetDialogFocus();
        return 0;
    }
    if (popup_kind == POPUP_COURSE_MAP) {
        if (action < 1 || action > RR95_MAP_MODES) return 0;
        if (!rr95_course_map_select(map_rows[action - 1])) {
            snprintf(error_text, sizeof error_text, "%s", rr_display_text(RR_TEXT_FEATURE_ERROR));
            redraw_popup();
            return 0;
        }
        popup_kind = POPUP_NONE;
        *error_text = 0;
        ResetDialogFocus();
        return 0;
    }
    if (popup_kind == POPUP_REV_AT_START) {
        if (!rr95_rev_at_start_select((RRRevAtStart)(action - 1))) {
            snprintf(error_text, sizeof error_text, "%s", rr_display_text(RR_TEXT_FEATURE_ERROR));
            redraw_popup();
            return 0;
        }
        popup_kind = POPUP_NONE;
        *error_text = 0;
        ResetDialogFocus();
        return 0;
    }
    if (popup_kind == POPUP_BIKE_COLORS) {
        if (!rr95_bike_colors_select((RRBikeColors)(action - 1))) {
            snprintf(error_text, sizeof error_text, "%s", rr95_bike_colors_text(RR_BIKE_COLORS_ERROR, 0));
            redraw_popup();
            return 0;
        }
        popup_kind = POPUP_NONE;
        *error_text = 0;
        ResetDialogFocus();
        return 0;
    }
    if (popup_kind == POPUP_COPS) {
        if (control != &popup[popup_count - 1]) {
            cycle_cops(action, 1);
            return 0;
        }
        popup_kind = POPUP_NONE;
        *error_text = 0;
        ResetDialogFocus();
        return 0;
    }
    if (popup_kind == POPUP_RIDER_AGGRESSION) {
        if (!rr95_rider_aggression_select(rr_rider_aggression_shown(action - 1))) {
            snprintf(error_text, sizeof error_text, "%s", rr95_rider_aggression_text(RR_RIDER_AGGRESSION_ERROR, 0));
            redraw_popup();
            return 0;
        }
        popup_kind = POPUP_NONE;
        *error_text = 0;
        ResetDialogFocus();
        return 0;
    }
    if (popup_kind == POPUP_LANGUAGE) {
        if (action < 0) {
            if (control->dwCtrlId == LABEL_UNITS_PREVIOUS || control->dwCtrlId == LABEL_UNITS_NEXT)
                cycle_units(action == -1 ? -1 : 1);
            else cycle_language(action == -1 ? -1 : 1);
            return 0;
        }
        if (action == 1) return 0;
        if (!rr95_language_apply(language_draft, units_draft)) {
            snprintf(error_text, sizeof error_text, "%s", rr95_language_text(RR_LANGUAGE_ERROR));
            redraw_popup();
            return 0;
        }
        ResetDialogFocus();
        popup_kind = POPUP_NONE;
        *error_text = 0;
        SwitchScreen(0);
        return 0;
    }
    if (popup_kind == POPUP_WINDOW) {
        if (action == 1) {
            draft.window.fullscreen = !draft.window.fullscreen;
            for (int i = 2; i <= 3; ++i) {
                popup[i].bEnabled = !draft.window.fullscreen;
                EnableWindow(popup[i].hWnd, popup[i].bEnabled);
                RenderDialogItem(&popup[i], control);
            }
            redraw_popup();
            return 0;
        }
        if (action == 2 || action == 3) {
            bool width = action == 2;
            char *text = width ? width_text : height_text;
            snprintf(text, 16, "%u", (unsigned)(width ? draft.window.width : draft.window.height));
            editing = true;
            editing_id = control->dwCtrlId;
            control->pCallback = (void *)edit_done;
            InitializeTextInput(control, text, 7);
            return 0;
        }
        if (*error_text) { redraw_popup(); return 0; }
    } else if (popup_kind == POPUP_MONITOR) {
        if (action < 0) {
            ResetDialogFocus();
            monitor_page += MONITORS_PER_PAGE;
            if (monitor_page >= monitor_count) monitor_page = 0;
            show_monitors();
            return 0;
        }
        draft.window.monitor = (uint32_t)(action - 1);
    } else if (popup_kind == POPUP_SCALING) {
        draft.integer_scaling = action == 1;
    } else return 0;
    bool applied = popup_kind == POPUP_MONITOR ? rr95_select_monitor(draft.window.monitor)
                 : popup_kind == POPUP_SCALING ? rr95_select_scaling(draft.integer_scaling)
                 : rr95_apply_display(&draft);
    if (!applied) {
        snprintf(error_text, sizeof error_text, "%s", rr_display_text(RR_TEXT_APPLY_ERROR));
        redraw_popup();
        return 0;
    }
    popup_kind = POPUP_NONE;
    *error_text = 0;
    ResetDialogFocus();
    return 0;
}
