#include "../src/features/race_pause_controls.h"
#include "vibration_stubs.h"
#include "../src/compat/race_music_bridge.h"
#include "../src/compat/race_pause_bridge.h"
#include "../src/compat/pad_controls.h"
#include "../src/compat/race_close.h"
#include "../src/features/ps1_controls.h"
#include "../src/features/gamepad_glyphs.h"
#include "../src/shim/input_source.h"
#include "../src/shim/shim.h"
#include "../src/shim/pad_map.h"
#include "INPUT.H"
#include "MENUINPUT.H"
#include "SOUND.H"
#include "RACEFADE.H"

#include <stdio.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)
#define PAD(x) (1u << RR_PAD_##x)
int __cdecl PauseGameLoop(int choice, const char *format, ...);

ShimState g_shim;
DWORD g_dwRaceLoopActive, g_dwGameMode = GAME_MODE_THRASH;
BYTE g_bGamePaused, g_bDemoMode, g_bRaceMessageIsPinned, g_bChatEscapeConsumed;
BYTE g_aControlBindings[40], g_abControlByVk[256], g_aJoystickDefaultBindings[22], g_aKeyboardDefaultBindings[22];
BYTE g_bSnapshotRequest, g_bSuppressFramesCatchUp, g_abHalfBrightPalette[1024], g_abFullBrightPalette[1024];
signed char g_bMiniDash;
int g_dwCurrentScreen = 2, g_nGameRaceState = 1, g_nCountdownStart = 180, g_nCountdownRemaining;
HWND g_dwMainWindow;
MenuControl *g_pRebindingItem;
SoundStreamTable g_SoundEffectTable;
LPDIRECTDRAWPALETTE g_pScreenPalette;
char g_szHudRaceMessage[256];
static char *strings[600];
char **g_pLocaleStrings = strings;
static RRPadState pad = {.connected = true, .id = 1, .type = RR_PAD_TYPE_XBOX};
static BYTE keys[256];
static bool classic, busy, alternate_music;
static uint8_t classic_accelerate = RR_JOY_A;
static int failures, frame, pauses, resumes, midi_pauses, midi_resumes, releases, quits, injected;
static int music_pauses, music_resumes;
static unsigned injected_key, injected_message, locale;
static struct { unsigned key; uint32_t buttons; int axis, value; bool key_down; } script[12];
static int steps;
static uint64_t now;
static uint8_t badges[16];
static bool badge_keys[16];
static RRPadType badge_types[16];
static size_t badge_count;
static RRRect badge_rects[16];
static RECT warning_rect, resume_rect, slash_rect, quit_rect;
static int palette_dims, palette_restores;
static HRESULT WINAPI set_entries(IDirectDrawPalette *self, DWORD flags, DWORD first, DWORD count, PALETTEENTRY *entries)
{
    (void)self; (void)flags;
    CHECK(first == 0 && count == 256);
    if ((void *)entries == g_abHalfBrightPalette) ++palette_dims;
    else if ((void *)entries == g_abFullBrightPalette) ++palette_restores;
    else CHECK(false);
    return DD_OK;
}
static IDirectDrawPaletteVtbl palette_vtbl = {.SetEntries = set_entries};
static IDirectDrawPalette palette = {.lpVtbl = &palette_vtbl};

void shim_log(const char *format, ...) { (void)format; }
static uint64_t ticks(RRPlatform *platform) { (void)platform; return now; }
static const RRPlatformApi api = {.ticks_ms = ticks};
static BOOL WINAPI shim_GetKeyboardState(BYTE *out) { memcpy(out, keys, sizeof keys); return TRUE; }
SHIM_IMPORT(GetKeyboardState, 4);
static BOOL WINAPI shim_PostMessageA(HWND window, UINT message, WPARAM key, LPARAM param)
{
    (void)window;
    ++injected;
    injected_key = (unsigned)key;
    injected_message = message;
    return PostThreadMessageA(GetCurrentThreadId(), message, key, param);
}
SHIM_IMPORT(PostMessageA, 16);
static void WINAPI shim_PostQuitMessage(int result) { (void)result; ++quits; }
SHIM_IMPORT(PostQuitMessage, 4);
static MMRESULT WINAPI shim_joyGetPosEx(UINT id, JOYINFOEX *info)
{
    (void)id;
    info->dwButtons = rr_joy_buttons(&pad);
    return JOYERR_NOERROR;
}
SHIM_IMPORT(joyGetPosEx, 8);
unsigned rr_display_language(void) { return locale; }
void rr_display_ansi(const char *in, char *out, size_t size) { snprintf(out, size, "%s", in); }
bool rr95_ps1_controls_enabled(void) { return classic; }
void rr95_ps1_controls_reset(void) {}
uint8_t rr95_ps1_controls_accelerate_binding(void) { return classic_accelerate; }
bool rr95_ps1_controls_policy(const RRPadState *value, uint32_t *game, uint32_t *capture)
{ (void)value; (void)game; (void)capture; return false; }
static uint32_t consumed_buttons;
void rr95_ps1_controls_consume_pad(const RRPadState *value) { consumed_buttons = value->buttons; }
bool rr95_ps1_controls_pause_abort(void) { return false; }
bool rr95_gamepad_glyphs_busy(void) { return busy; }
int rr95_gamepad_glyphs_width(uint8_t code, bool keyboard, RRPadType type, uint32_t height)
{ (void)code; (void)type; return (int)height * (keyboard ? 2 : 1); }
void rr95_gamepad_glyphs_badge(void *dc, uint8_t code, bool keyboard, RRPadType type, RRRect rect, bool selected)
{
    (void)selected;
    BITMAP bitmap = {0};
    CHECK(GetObjectA(GetCurrentObject(dc, OBJ_BITMAP), sizeof bitmap, &bitmap));
    CHECK(rect.x >= 0 && rect.y >= 0 && rect.x + (int)rect.width <= bitmap.bmWidth && rect.y + (int)rect.height <= bitmap.bmHeight);
    CHECK(badge_count < sizeof badges);
    if (badge_count < sizeof badges) {
        badge_rects[badge_count] = rect;
        badges[badge_count] = code; badge_keys[badge_count] = keyboard; badge_types[badge_count++] = type;
    }
}
void __fastcall DrawTextShadow(HDC dc, const char *text, RECT *rect, UINT format, COLORREF color)
{
    (void)color;
    if (text == g_szHudRaceMessage) warning_rect = *rect;
    else if (!strcmp(text, "Resume:")) resume_rect = *rect;
    else if (!strcmp(text, "/")) slash_rect = *rect;
    else if (!strcmp(text, "Quit:")) quit_rect = *rect;
    DrawTextA(dc, text, -1, rect, format);
}
int rr95_race_music_pause(void) { music_pauses += alternate_music; return alternate_music; }
int rr95_race_music_resume(void) { music_resumes += alternate_music; return alternate_music; }
void PauseAudioStreams(void) { ++pauses; }
void ResumeAudioStreams(void) { ++resumes; }
void PauseMidiStream(void) { ++midi_pauses; }
void ResumeMidiStream(void) { ++midi_resumes; }
void __fastcall CaptureJoystick(HWND window, UINT id) { (void)window; (void)id; }
void __fastcall ReleaseJoystick(UINT id) { (void)id; ++releases; }
static void feed(const RREvent *event)
{
    rr_input_source_pad(&pad);
    rr_input_source_event(event);
    rr95_race_pause_input(event);
}

void RenderGameScreen(void)
{
    CHECK(frame < steps);
    if (frame >= steps) {
        PostThreadMessageA(GetCurrentThreadId(), WM_KEYUP, VK_BACK, 0);
        return;
    }
    pad.buttons = script[frame].buttons;
    if (script[frame].axis >= 0) pad.axes[script[frame].axis] = (int16_t)script[frame].value;
    rr95_pad_policy(&pad, rr_joy_buttons(&pad));
    if (script[frame].key) {
        RREvent event = {.type = RR_EVENT_KEY_DOWN};
        feed(&event);
        if (script[frame].key_down) keys[script[frame].key] = 0x80;
        PostThreadMessageA(GetCurrentThreadId(), script[frame].key_down ? WM_KEYDOWN : WM_KEYUP, script[frame].key, 0);
    }
    PostThreadMessageA(GetCurrentThreadId(), WM_TIMER, 0, 0);
    ++frame;
    now += 150;
}
static void drain(void)
{
    MSG message;
    while (PeekMessageA(&message, NULL, 0, 0, PM_REMOVE)) {}
}
static void fixture(void)
{
    rr95_race_pause_shutdown();
    rr_input_source_reset();
    rr95_race_pause_startup();
    memset(keys, 0, sizeof keys);
    memset(script, 0, sizeof script);
    for (size_t i = 0; i < sizeof script / sizeof *script; ++i) script[i].axis = -1;
    memset(pad.axes, 0, sizeof pad.axes);
    pad.buttons = 0; pad.connected = true; pad.id = 1; pad.type = RR_PAD_TYPE_XBOX;
    classic = busy = false;
    classic_accelerate = RR_JOY_A;
    g_aControlBindings[0] = RR_JOY_RIGHT_TRIGGER;
    g_aControlBindings[1] = 0x94;
    g_abControlByVk[VK_UP] = 0x94;
    g_abControlByVk['W'] = 'w';
    g_dwRaceLoopActive = 1; g_dwCurrentScreen = 2;
    g_bGamePaused = g_bDemoMode = g_bRaceMessageIsPinned = g_bChatEscapeConsumed = 0;
    g_nCountdownRemaining = 0; g_nGameRaceState = 1; g_dwGameMode = GAME_MODE_THRASH;
    frame = steps = pauses = resumes = releases = quits = injected = midi_pauses = midi_resumes = 0;
    alternate_music = false; music_pauses = music_resumes = 0;
    g_bMiniDash = 0; g_bSnapshotRequest = g_bSuppressFramesCatchUp = 0;
    g_SoundEffectTable.bMidiLoaded = 1;
    g_pScreenPalette = &palette; palette_dims = palette_restores = 0;
    rr95_pad_policy(&pad, 0);
    drain();
}
static void key_step(unsigned key)
{
    CHECK(steps < (int)(sizeof script / sizeof *script));
    script[steps++].key = key;
}
static void buttons_step(uint32_t buttons)
{
    CHECK(steps < (int)(sizeof script / sizeof *script));
    script[steps++].buttons = buttons;
}
static void axis_step(RRPadAxis axis, int value)
{
    CHECK(steps < (int)(sizeof script / sizeof *script));
    script[steps].axis = axis; script[steps++].value = value;
}
static void check_pause(int expected)
{
    bool midi = !alternate_music && g_SoundEffectTable.bMidiLoaded;
    CHECK(PauseGameLoop(1, strings[316]) == expected);
    CHECK(!g_bGamePaused && releases == 1 && pauses == 1 && g_bSuppressFramesCatchUp);
    CHECK(resumes == (expected == 2));
    CHECK(midi_pauses == midi && midi_resumes == (midi && expected == 2));
    CHECK(music_pauses == alternate_music && music_resumes == (alternate_music && expected == 2));
    CHECK(palette_dims == 1 && palette_restores == (expected == 2));
    drain();
}
static void music(void)
{
    fixture(); g_SoundEffectTable.bMidiLoaded = 0; alternate_music = true;
    key_step(VK_PAUSE); check_pause(2);
    fixture(); g_SoundEffectTable.bMidiLoaded = 0; alternate_music = true;
    key_step(VK_BACK); check_pause(1);
    fixture(); g_SoundEffectTable.bMidiLoaded = 0;
    key_step(VK_PAUSE); check_pause(2);
}
static void keyboard(void)
{
    fixture();
    key_step('Z'); key_step(VK_F10); key_step(VK_SNAPSHOT); key_step(VK_ESCAPE);
    check_pause(2); CHECK(frame == 4 && g_bMiniDash == 1 && g_bSnapshotRequest);
    CHECK(strstr(g_szHudRaceMessage, "If you quit now") && !strstr(g_szHudRaceMessage, "any other key"));
    fixture(); key_step(VK_BACK); check_pause(1);
    fixture(); key_step(VK_UP); check_pause(2);
    fixture(); key_step(VK_UP); script[0].key_down = true;
    check_pause(2); CHECK(frame == 1 && keys[VK_UP] == 0x80);
    fixture(); g_aControlBindings[1] = 'w'; key_step('W'); script[0].key_down = true;
    check_pause(2); CHECK(frame == 1 && keys['W'] == 0x80);
    fixture(); g_aControlBindings[1] = 'w'; key_step(VK_UP); key_step('W'); check_pause(2); CHECK(frame == 2);
    fixture(); keys[VK_UP] = 0x80; key_step(VK_UP); key_step(VK_UP); check_pause(2); CHECK(frame == 2);
    fixture(); key_step(VK_PAUSE); check_pause(2);
    fixture(); key_step('Z'); CHECK(PauseGameLoop(0, "Version %s", "1.0") == 2);
    CHECK(!strcmp(g_szHudRaceMessage, "Version 1.0")); drain();
    fixture(); key_step(VK_BACK); CHECK(PauseGameLoop(0, strings[317]) == 1); drain();
}
static void controllers(void)
{
    fixture(); buttons_step(PAD(WEST)); buttons_step(PAD(SOUTH)); buttons_step(PAD(START));
    check_pause(2); CHECK(frame == 3);
    fixture(); axis_step(RR_PAD_RIGHT_TRIGGER, 32767); check_pause(2);
    fixture(); buttons_step(PAD(BACK) | PAD(START)); check_pause(1);
    fixture(); g_aControlBindings[0] = RR_JOY_X;
    buttons_step(PAD(SOUTH)); buttons_step(PAD(WEST)); check_pause(2); CHECK(frame == 2);
    fixture(); classic = true;
    buttons_step(PAD(WEST)); buttons_step(PAD(SOUTH)); check_pause(2); CHECK(frame == 2);
    fixture(); classic = true; classic_accelerate = RR_JOY_LEFT_SHOULDER;
    buttons_step(PAD(SOUTH)); buttons_step(PAD(LEFT_SHOULDER)); check_pause(2); CHECK(frame == 2);
    fixture(); g_aControlBindings[0] = 0x21; buttons_step(PAD(DPAD_UP)); check_pause(2);
    fixture(); g_aControlBindings[0] = 0x26; axis_step(RR_PAD_LEFT_X, 32767); check_pause(2);
    fixture(); pad.axes[RR_PAD_RIGHT_TRIGGER] = 32767; rr95_pad_policy(&pad, rr_joy_buttons(&pad));
    axis_step(RR_PAD_RIGHT_TRIGGER, 32767); axis_step(RR_PAD_RIGHT_TRIGGER, 0); axis_step(RR_PAD_RIGHT_TRIGGER, 32767);
    check_pause(2); CHECK(frame == 3);
    fixture(); pad.buttons = PAD(START); rr95_pad_policy(&pad, rr_joy_buttons(&pad)); drain();
    buttons_step(PAD(START)); buttons_step(0); buttons_step(PAD(START)); check_pause(2); CHECK(frame == 3);
    fixture(); pad.connected = false; rr95_pad_policy(&pad, 0); pad.connected = true; pad.id = 2;
    buttons_step(PAD(START)); buttons_step(0); buttons_step(PAD(START)); check_pause(2); CHECK(frame == 3);
    fixture(); rr95_race_pause_focus(false); rr95_race_pause_pad_focus(true);
    buttons_step(PAD(START)); buttons_step(0); buttons_step(PAD(START)); check_pause(2); CHECK(frame == 3);
    fixture(); rr95_race_pause_focus(false); rr95_race_pause_pad_focus(true);
    key_step(VK_ESCAPE); buttons_step(PAD(START)); check_pause(2); CHECK(frame == 2);
    fixture(); rr95_race_pause_pad_focus(false); buttons_step(PAD(START)); buttons_step(0); buttons_step(PAD(START));
    key_step(VK_ESCAPE); check_pause(2); CHECK(frame == 4);
    fixture(); rr95_race_pause_focus(false); buttons_step(PAD(START)); buttons_step(PAD(BACK));
    rr95_race_pause_begin(1, strings[316]); g_bGamePaused = 1;
    RenderGameScreen(); RenderGameScreen(); CHECK(!rr95_race_pause_poll());
    rr95_race_pause_focus(true); rr95_pad_policy(&pad, rr_joy_buttons(&pad)); CHECK(!rr95_race_pause_poll());
    pad.buttons = 0; rr95_pad_policy(&pad, 0); pad.buttons = PAD(BACK); rr95_pad_policy(&pad, rr_joy_buttons(&pad));
    CHECK(rr95_race_pause_poll() == 1); rr95_race_pause_end(); g_bGamePaused = 0; drain();
}
static void pad_back_in_race(void)
{
    MSG message;
    for (int layout = 0; layout < 2; ++layout) {
        for (int quit = 0; quit < 2; ++quit) {
            fixture(); classic = layout != 0;
            pad.buttons = PAD(BACK);
            ShimPadView view = rr95_pad_policy(&pad, rr_joy_buttons(&pad));
            CHECK(!injected && !quits && !pauses);
            CHECK(!(view.game_buttons & RR_JOY_BIT(RR_JOY_BACK)) == classic);
            pad.buttons = 0; rr95_pad_policy(&pad, 0);
            pad.buttons = PAD(BACK); rr95_pad_policy(&pad, rr_joy_buttons(&pad)); CHECK(!injected);
            pad.buttons = PAD(START); rr95_pad_policy(&pad, rr_joy_buttons(&pad));
            CHECK(injected == 1 && injected_message == WM_KEYUP && injected_key == VK_ESCAPE);
            CHECK(PeekMessageA(&message, NULL, WM_KEYUP, WM_KEYUP, PM_REMOVE) && message.wParam == VK_ESCAPE);
            buttons_step(PAD(START)); buttons_step(0); buttons_step(quit ? PAD(BACK) : PAD(START));
            CHECK(rr95_race_pause_root(message.wParam));
            CHECK(pauses == 1 && frame == 3 && quits == quit && resumes == !quit && !g_bGamePaused); drain();
        }
        fixture(); classic = layout != 0; g_dwGameMode = GAME_MODE_NETWORK;
        for (int press = 0; press < 2; ++press) {
            pad.buttons = 0; rr95_pad_policy(&pad, 0);
            pad.buttons = PAD(BACK); rr95_pad_policy(&pad, rr_joy_buttons(&pad));
        }
        CHECK(!injected && !quits && !pauses && !g_bRaceMessageIsPinned); drain();
        for (int how = 0; how < 3; ++how) {
            fixture(); classic = layout != 0; g_dwGameMode = GAME_MODE_NETWORK; g_aControlBindings[0] = RR_JOY_A;
            pad.buttons = PAD(START); rr95_pad_policy(&pad, rr_joy_buttons(&pad));
            CHECK(injected == 1 && injected_key == VK_ESCAPE && rr95_race_pause_root(injected_key));
            CHECK(rr95_race_pause_holds_message() && g_bRaceMessageIsPinned && !g_bGamePaused && !pauses);
            pad.buttons = 0; rr95_pad_policy(&pad, 0);
            if (how == 0) {
                pad.buttons = PAD(BACK); rr95_pad_policy(&pad, rr_joy_buttons(&pad));
                CHECK(injected == 2 && injected_key == VK_BACK && rr95_race_pause_root(injected_key));
                CHECK(quits == 1 && g_nGameRaceState == 5 && !g_bRaceMessageIsPinned);
            } else if (how == 1) {
                pad.buttons = PAD(START); rr95_pad_policy(&pad, rr_joy_buttons(&pad));
                CHECK(injected == 2 && injected_key == VK_ESCAPE && rr95_race_pause_root(injected_key));
                CHECK(!quits && !rr95_race_pause_holds_message() && !g_bRaceMessageIsPinned);
            } else {
                pad.buttons = PAD(SOUTH); rr95_pad_policy(&pad, rr_joy_buttons(&pad));
                CHECK(injected == 1 && !quits && !rr95_race_pause_holds_message() && !g_bRaceMessageIsPinned);
            }
            drain();
        }
        fixture(); classic = layout != 0; g_dwGameMode = GAME_MODE_NETWORK; g_aControlBindings[0] = RR_JOY_A;
        pad.buttons = PAD(SOUTH); rr95_pad_policy(&pad, rr_joy_buttons(&pad));
        CHECK(rr95_race_pause_root(VK_ESCAPE)); rr95_pad_policy(&pad, rr_joy_buttons(&pad));
        CHECK(rr95_race_pause_holds_message());
        pad.buttons = 0; rr95_pad_policy(&pad, 0);
        CHECK(rr95_race_pause_holds_message());
        pad.buttons = PAD(SOUTH); rr95_pad_policy(&pad, rr_joy_buttons(&pad));
        CHECK(!rr95_race_pause_holds_message() && !quits); drain();
    }
}
static void lan(void)
{
    fixture(); g_dwGameMode = GAME_MODE_NETWORK;
    CHECK(rr95_race_pause_root(VK_ESCAPE) && rr95_race_pause_holds_message());
    CHECK(g_bRaceMessageIsPinned && !g_bGamePaused && !pauses && !quits);
    CHECK(strstr(g_szHudRaceMessage, "If you quit now") && strstr(g_szHudRaceMessage, "The race continues."));
    rr95_race_pause_keydown('W', 0); rr95_race_pause_keydown(VK_UP, 1 << 30);
    rr95_race_pause_keydown(VK_ESCAPE, 0); CHECK(rr95_race_pause_holds_message());
    HDC dc = CreateCompatibleDC(NULL);
    RECT area = {0, 120, 640, 480};
    badge_count = 0;
    CHECK(rr95_race_pause_draw(dc, &area, DT_CENTER | DT_WORDBREAK | DT_NOPREFIX, 0xffffff));
    const uint8_t expected[] = {27, 0x94, 8};
    CHECK(badge_count == sizeof expected && !memcmp(badges, expected, sizeof expected));
    RRPresentation layer = {0};
    rr95_race_pause_layer(&layer); CHECK(layer.text_pixels && layer.text_native);
    rr95_race_pause_keydown(VK_UP, 0);
    CHECK(!rr95_race_pause_holds_message() && !g_bRaceMessageIsPinned && !quits);
    CHECK(!rr95_race_pause_draw(dc, &area, 0, 0xffffff));
    layer = (RRPresentation){0}; rr95_race_pause_layer(&layer); CHECK(!layer.text_pixels);
    DeleteDC(dc);
    CHECK(!rr95_race_pause_root(VK_BACK) && !quits);
    CHECK(rr95_race_pause_root(VK_ESCAPE) && rr95_race_pause_root(VK_BACK) && quits == 1 && g_nGameRaceState == 5);
    fixture(); g_dwGameMode = GAME_MODE_NETWORK;
    CHECK(rr95_race_pause_root(VK_PAUSE) && rr95_race_pause_holds_message());
    CHECK(rr95_race_pause_root(VK_PAUSE) && !rr95_race_pause_holds_message() && !g_bRaceMessageIsPinned);
    fixture(); g_dwGameMode = GAME_MODE_NETWORK; rr95_race_pause_root(VK_ESCAPE);
    g_bRaceMessageIsPinned = 0; CHECK(!rr95_race_pause_holds_message());
    CHECK(!rr95_race_pause_root(VK_BACK) && !quits);
    fixture(); g_dwGameMode = GAME_MODE_NETWORK; rr95_race_pause_root(VK_ESCAPE);
    g_nGameRaceState = 2; CHECK(!rr95_race_pause_holds_message() && g_bRaceMessageIsPinned);
    CHECK(!rr95_race_pause_root(VK_ESCAPE) && !rr95_race_pause_root(VK_BACK) && !quits);
    fixture(); g_dwGameMode = GAME_MODE_NETWORK; g_bChatEscapeConsumed = 1;
    CHECK(rr95_race_pause_root(VK_ESCAPE) && !rr95_race_pause_holds_message());
    fixture(); g_dwGameMode = GAME_MODE_NETWORK; g_nCountdownRemaining = g_nCountdownStart;
    CHECK(rr95_race_pause_root(VK_ESCAPE) && !rr95_race_pause_holds_message());
}
static void roots(void)
{
    for (int layout = 0; layout < 2; ++layout) {
        fixture(); classic = layout != 0; g_bDemoMode = 1; g_dwGameMode = 0;
        pad.buttons = PAD(START); rr95_pad_policy(&pad, rr_joy_buttons(&pad));
        CHECK(injected == 1 && injected_key == VK_ESCAPE && rr95_race_pause_root(injected_key));
        CHECK(quits == 1 && g_nGameRaceState == 5 && !pauses); drain();
        fixture(); classic = layout != 0; g_bDemoMode = 1;
        pad.buttons = PAD(BACK); rr95_pad_policy(&pad, rr_joy_buttons(&pad));
        CHECK(injected == 1 && injected_key == VK_BACK && rr95_race_pause_root(injected_key)); CHECK(quits == 1); drain();
    }
    fixture(); key_step(VK_ESCAPE); CHECK(rr95_race_pause_root(VK_ESCAPE)); CHECK(!quits && resumes == 1); drain();
    fixture(); key_step(VK_BACK); CHECK(rr95_race_pause_root(VK_ESCAPE)); CHECK(quits == 1); drain();
    fixture(); CHECK(!rr95_race_pause_root(VK_BACK)); CHECK(!quits && !pauses && !injected);
    fixture(); g_nGameRaceState = 2;
    CHECK(!rr95_race_pause_root(VK_BACK) && !rr95_race_pause_root(VK_ESCAPE)); CHECK(!quits && !pauses);
    fixture(); g_bChatEscapeConsumed = 1; CHECK(rr95_race_pause_root(VK_ESCAPE)); CHECK(!pauses && !quits);
    fixture(); g_nCountdownRemaining = g_nCountdownStart;
    CHECK(rr95_race_pause_root(VK_ESCAPE) && !rr95_race_pause_root(VK_BACK) && !quits && !pauses);
    fixture(); g_dwGameMode = GAME_MODE_NETWORK;
    CHECK(!rr95_race_pause_root(VK_BACK) && !rr95_race_pause_root(VK_BACK) && !g_bRaceMessageIsPinned && !quits);
    for (int layout = 0; layout < 2; ++layout) {
        for (int screen = MENU_SCREEN_CREDITS; screen <= MENU_SCREEN_END_CREDITS; screen += 28) {
            fixture(); classic = layout != 0; g_dwRaceLoopActive = 0; g_dwCurrentScreen = screen;
            rr95_pad_policy(&pad, 0); pad.buttons = PAD(START);
            rr95_pad_policy(&pad, rr_joy_buttons(&pad));
            CHECK(injected == 1 && injected_message == WM_LBUTTONDOWN && !quits); drain();
            pad.buttons = 0; rr95_pad_policy(&pad, 0); pad.buttons = PAD(BACK);
            rr95_pad_policy(&pad, rr_joy_buttons(&pad)); CHECK(injected == 2);
            CHECK(consumed_buttons == PAD(BACK)); drain();
        }
    }
    fixture(); g_dwRaceLoopActive = 0; CHECK(!rr95_race_pause_root(VK_ESCAPE));
}
static void modal_panels(void)
{
    for (int layout = 0; layout < 2; ++layout) {
        fixture();
        classic = layout != 0;
        g_dwRaceLoopActive = 0;
        g_shim.modal_panel = true;
        for (int button = RR_PAD_SOUTH; button <= RR_PAD_DPAD_RIGHT; ++button) {
            pad.buttons = 1u << button;
            ShimPadView view = rr95_pad_policy(&pad, rr_joy_buttons(&pad));
            CHECK(!view.game_buttons && !view.capture_buttons && !injected);
            CHECK(consumed_buttons == pad.buttons);
            pad.buttons = 0;
            rr95_pad_policy(&pad, 0);
        }
        pad.buttons = PAD(BACK);
        rr95_pad_policy(&pad, rr_joy_buttons(&pad));
        g_shim.modal_panel = false;
        rr95_pad_policy(&pad, rr_joy_buttons(&pad));
        CHECK(!injected);
        drain();
    }
}

static void glyphs(void)
{
    HDC dc = CreateCompatibleDC(NULL);
    HFONT font = CreateFontA(24, 0, 0, 0, 0, 0, 0, 0, DEFAULT_CHARSET, 0, 0, 0, 0, "Arial");
    HGDIOBJ old = SelectObject(dc, font);
    RECT area = {0, 120, 640, 480};
    for (locale = 0; locale < 6; ++locale) {
        fixture(); classic = true; pad.type = RR_PAD_TYPE_PS5; classic_accelerate = RR_JOY_LEFT_SHOULDER;
        g_aControlBindings[1] = 'w'; rr95_pad_policy(&pad, 0);
        rr95_race_pause_begin(1, strings[316]); g_bGamePaused = 1; badge_count = 0;
        CHECK(rr95_race_pause_draw(dc, &area, DT_CENTER | DT_WORDBREAK | DT_NOPREFIX, 0xffffff));
        const uint8_t expected[] = {27, 'w', 8};
        CHECK(badge_count == sizeof expected && !memcmp(badges, expected, sizeof expected));
        CHECK(badge_keys[0] && badge_keys[1] && badge_keys[2]);
        CHECK(warning_rect.left == 8 && warning_rect.right == 632);
        RREvent event = {.type = RR_EVENT_PAD_INPUT, .data.pad = {pad.id, RR_PAD_WEST, 1, false}};
        feed(&event); badge_count = 0;
        CHECK(rr95_race_pause_draw(dc, &area, DT_CENTER | DT_WORDBREAK | DT_NOPREFIX, 0xffffff));
        const uint8_t controller[] = {10, 5, 9};
        CHECK(badge_count == sizeof controller && !memcmp(badges, controller, sizeof controller));
        CHECK(!badge_keys[0] && !badge_keys[1] && !badge_keys[2] && badge_types[1] == RR_PAD_TYPE_PS5);
        CHECK(!rr95_race_pause_poll());
        event = (RREvent){.type = RR_EVENT_KEY_DOWN, .data.key = {.key = RR_KEY_ESCAPE, .from_pad = true}};
        feed(&event); badge_count = 0;
        CHECK(rr95_race_pause_draw(dc, &area, DT_CENTER | DT_WORDBREAK | DT_NOPREFIX, 0xffffff));
        CHECK(badge_count == sizeof controller && !memcmp(badges, controller, sizeof controller));
        event = (RREvent){.type = RR_EVENT_KEY_DOWN};
        feed(&event); badge_count = 0;
        CHECK(rr95_race_pause_draw(dc, &area, DT_CENTER | DT_WORDBREAK | DT_NOPREFIX, 0xffffff));
        CHECK(badge_count == sizeof expected && !memcmp(badges, expected, sizeof expected));
        RRPresentation layer = {0};
        rr95_race_pause_layer(&layer);
        CHECK(layer.text_pixels && layer.text_width == 640 && layer.text_height == 480 && layer.text_native);
        CHECK(layer.text_generation >= (1ull << 63));
        RRPresentation menu = {.menu = true};
        rr95_race_pause_layer(&menu); CHECK(!menu.text_pixels);
        rr95_race_pause_end(); g_bGamePaused = 0;
        layer = (RRPresentation){0}; rr95_race_pause_layer(&layer); CHECK(!layer.text_pixels);
        CHECK(!rr95_race_pause_draw(dc, &area, 0, 0xffffff));
    }
    locale = 0;
    fixture(); pad.connected = false; rr95_pad_policy(&pad, 0);
    rr95_race_pause_begin(1, strings[316]); g_bGamePaused = 1; badge_count = 0;
    CHECK(rr95_race_pause_draw(dc, &area, DT_CENTER | DT_WORDBREAK, 0xffffff)); CHECK(badge_count == 3);
    rr95_race_pause_end(); g_bGamePaused = 0;
    SelectObject(dc, old); DeleteObject(font); DeleteDC(dc);
}
static void scaled_glyphs(void)
{
    const struct { int width, scale; } modes[] = {{640, 8}, {720, 9}, {960, 9}, {960, 12}, {1280, 12}};
    for (unsigned m = 0; m < sizeof modes / sizeof *modes; ++m) {
        int scale = modes[m].scale, width = modes[m].width, height = 480 * scale / 8;
        HDC dc = CreateCompatibleDC(NULL);
        HBITMAP bitmap = CreateBitmap(width, height, 1, 1, NULL);
        HGDIOBJ old = SelectObject(dc, bitmap);
        SetMapMode(dc, MM_ANISOTROPIC);
        SetWindowExtEx(dc, 8, 8, NULL);
        SetViewportExtEx(dc, scale, scale, NULL);
        RECT area = {0, 120, (width * 8 + scale / 2) / scale, 480};
        SIZE size;
        CHECK(GetTextExtentPoint32A(dc, "M", 1, &size));
        int h = size.cy;
        for (int controller = 0; controller <= 1; ++controller) {
            fixture();
            rr95_race_pause_begin(1, strings[316]); g_bGamePaused = 1;
            if (controller) {
                RREvent event = {.type = RR_EVENT_PAD_INPUT, .data.pad = {pad.id, RR_PAD_WEST, 1, false}};
                feed(&event);
            }
            badge_count = 0;
            CHECK(rr95_race_pause_draw(dc, &area, DT_CENTER | DT_WORDBREAK | DT_NOPREFIX, 0xffffff));
            CHECK(badge_count == 3 && badge_keys[0] == !controller);
            RRPresentation layer = {0};
            rr95_race_pause_layer(&layer);
            CHECK(layer.text_width == (unsigned)width && layer.text_height == (unsigned)height);
            for (int i = 0; i < 3; ++i) {
                int x = (i == 0 ? resume_rect.right - 2 : i == 1 ? slash_rect.right : quit_rect.right - 2) + h / 3;
                int y = warning_rect.bottom + h / 2 + (i == 2 ? h * 3 / 2 : 0);
                POINT ends[2] = {{x, y}, {x + (controller ? h : 2 * h), y + h}};
                CHECK(LPtoDP(dc, ends, 2));
                RRRect r = badge_rects[i];
                CHECK(r.x == ends[0].x && r.y == ends[0].y && (int)r.width == ends[1].x - ends[0].x &&
                      (int)r.height == ends[1].y - ends[0].y);
            }
            rr95_race_pause_end(); g_bGamePaused = 0;
        }
        SelectObject(dc, old); DeleteObject(bitmap); DeleteDC(dc);
    }
}

int main(void)
{
    rr95_race_pause_startup();
    strings[316] = "Old quit warning: Escape quits, any other key resumes.";
    strings[317] = "Old pause warning: any key resumes.";
    g_shim.platform_api = &api;
    keyboard(); music(); controllers(); pad_back_in_race(); lan(); roots();
    modal_panels(); glyphs(); scaled_glyphs();
    rr95_race_pause_shutdown(); drain();
    printf("race_pause: %d failures\n", failures);
    return failures ? 1 : 0;
}
