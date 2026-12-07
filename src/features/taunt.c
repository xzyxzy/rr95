#include "taunt.h"
#include "gamepad_glyphs.h"
#include "ps1_controls.h"
#include "sharp_text.h"
#include "../settings/feature_flags.h"
#include "../settings/settings_schema.h"
#include "../shim/shim.h"
#include "../shim/pad_map.h"
#include "../app/display_strings.h"
#include "../compat/display_menu_bridge.h"
#include "../compat/race_state.h"
#include "RECORDS.H"
#include "ANIMCHAN.H"
#include "RACERFLOW.H"
#include "RACERCONTROL.H"
#include "RACEWIRE.H"
#include "STREAMCTL.H"
#include "SOUND.H"
#include "RACEINPUT.H"
#include "MENUINPUT.H"
#include "SCREENSTATE.H"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    LABEL_TAUNT = 0x7a000004, HELP_TAUNT, CELL_TAUNT, VIBRATION_ROW = CONTROL_CONFIG_COUNT, TAUNT_ROW, TAUNT_CELL,
    FILL_CELL, DONE_ROW = 11, CLASSIC_ROW = 12, BINDING_BASE = 13, ACTION_ROWS = 9, ROW_TOP = 114, ROW_STEP = 28,
    MENU_BOTTOM = 480, POSE_FAR = 1, POSE_RIDE = 2, POSE_TUCK = 3, POSE_WHEELIE = 4, POSE_ONE_ARM = 6, POSE_STOP = 8,
    YELL_MALE = 7, YELL_FEMALE = 8, YELL_FREQUENCY = 0x2b11, YELL_SCALE = 160,
    MIX_EFFECTS_VOLUME = 2, MIX_EFFECTS_MUTED = 3, MIXER_MASTER = 0, MIXER_MUTED_WORD = 5,
    IDLE = 0, CAPTURE, DRAIN, RELEASE_MS = 100, TIMEOUT_MS = 10000, GLYPH_HEIGHT = 28
};

extern struct Racer *g_pPlayerRacer, *g_pCopRacer;
extern DWORD g_dwRaceLoopActive, g_dwPlayerVoiceOffset, g_adwRaceMixLevels[10], g_aMixerRows[7][6];
extern BYTE g_bGamePaused, g_bDemoMode, g_bRaceOver, g_bHasJoinedNetwork, g_bIsNetworkHost;
extern BYTE g_abControlByVk[256];
extern int g_bRaceSfxReady;
extern HFONT g_pFontSmallArial;
char __fastcall SetRacerAnimation(AnimChannel *channel, signed char sequence);
struct Racer *__fastcall FindRacerInProximity(struct Racer *racer, char ahead, int range);
void __fastcall ApplyAttitudeDelta(struct Racer *bike, struct Racer *source, int row);
void __fastcall SetScreenDirty(BYTE flags);

static const uint8_t defaults[RR95_TAUNT_SLOTS] = {'t', RR_JOY_BACK, RR_JOY_BACK};
enum { STORED_BYTES = RR95_TAUNT_SLOTS + 1, STORED_FORMAT = 1, OLD_STANDARD = 0x21, OLD_CLASSIC = RR_JOY_LEFT_STICK };
static RRSettings *store;
static uint8_t bindings[RR95_TAUNT_SLOTS];
static bool angers = true, focused = true, pad_focused = true, was_held, yell, neutral_seen;
static int hold, phase;
static uint64_t started, neutral_since;
static RRPadState current_pad, ignored_pad;
static BYTE ignored_keys[256];
static char help_text[256];
enum { SIDE_SLOTS = 8, TAUNT_FRAMES = 4 };
static struct TauntSide { const void *rider; bool right; } sides[SIDE_SLOTS];

static uint64_t now_ms(void)
{
    return g_shim.platform && g_shim.platform_api ? g_shim.platform_api->ticks_ms(g_shim.platform) : GetTickCount64();
}
static bool valid_pad(uint8_t code) { return code <= RR_JOY_BUTTON_COUNT || (code >= 0x21 && code <= 0x2a); }
static RRTauntSlot pad_slot(void) { return rr95_ps1_controls_enabled() ? RR95_TAUNT_CLASSIC : RR95_TAUNT_STANDARD; }
static bool network(void) { return (g_bHasJoinedNetwork | g_bIsNetworkHost) != 0; }

bool rr95_taunt_startup(RRSettings *settings)
{
    store = settings;
    memcpy(bindings, defaults, sizeof bindings);
    focused = pad_focused = true; was_held = yell = false; hold = 0; phase = IDLE;
    RRSettingsKey *key = NULL;
    if (settings && rr_settings_open_key(settings, RR_SCHEMA_KEY, false, &key) == RR_OK) {
        uint8_t value[STORED_BYTES] = {0};
        size_t size = sizeof value;
        RRSettingType type = RR_SETTING_BINARY;
        RRStatus result = rr_settings_get(key, "RR95TauntControls", &type, value, &size);
        bool current = size == STORED_BYTES && value[RR95_TAUNT_SLOTS] == STORED_FORMAT;
        if (result == RR_OK && type == RR_SETTING_BINARY && (current || size == RR95_TAUNT_SLOTS) &&
            valid_pad(value[RR95_TAUNT_STANDARD]) && valid_pad(value[RR95_TAUNT_CLASSIC])) {
            memcpy(bindings, value, sizeof bindings);
            if (!current && bindings[RR95_TAUNT_STANDARD] == OLD_STANDARD) bindings[RR95_TAUNT_STANDARD] = RR_JOY_BACK;
            if (!current && bindings[RR95_TAUNT_CLASSIC] == OLD_CLASSIC) bindings[RR95_TAUNT_CLASSIC] = RR_JOY_BACK;
        } else if (result != RR_ERROR_NOT_FOUND) shim_log("taunt: invalid bindings, using defaults");
        rr_settings_close_key(key);
    }
    return rr_feature_flag_load_default(settings, "RR95TauntAngersRiders", true, &angers);
}
void rr95_taunt_shutdown(void) { store = NULL; phase = IDLE; was_held = yell = false; hold = 0; memset(sides, 0, sizeof sides); }
uint8_t rr95_taunt_binding(RRTauntSlot slot) { return slot < RR95_TAUNT_SLOTS ? bindings[slot] : 0; }
bool rr95_taunt_angers(void) { return angers; }
bool rr95_taunt_busy(void) { return phase != IDLE; }

bool rr95_taunt_bind(RRTauntSlot slot, uint8_t code)
{
    if (slot >= RR95_TAUNT_SLOTS || (slot != RR95_TAUNT_KEYBOARD && !valid_pad(code))) return false;
    uint8_t value[STORED_BYTES], previous[STORED_BYTES];
    memcpy(previous, bindings, sizeof bindings);
    previous[RR95_TAUNT_SLOTS] = STORED_FORMAT;
    memcpy(value, previous, sizeof value);
    value[slot] = code;
    RRSettingsKey *key = NULL;
    if (!store || rr_settings_open_key(store, RR_SCHEMA_KEY, true, &key) != RR_OK) return false;
    RRStatus result = rr_settings_set(key, "RR95TauntControls", RR_SETTING_BINARY, value, sizeof value);
    if (result == RR_OK) result = rr_settings_flush(store);
    if (result != RR_OK) rr_settings_set(key, "RR95TauntControls", RR_SETTING_BINARY, previous, sizeof previous);
    rr_settings_close_key(key);
    if (result != RR_OK) return false;
    memcpy(bindings, value, sizeof bindings);
    shim_log("taunt: %s bound to 0x%02x", slot == RR95_TAUNT_KEYBOARD ? "key" : slot == RR95_TAUNT_CLASSIC ?
             "Classic button" : "button", code);
    return true;
}

bool rr95_taunt_pad_held(const RRPadState *pad, uint8_t code)
{
    if (!pad || !pad->connected || !code) return false;
    if (code <= RR_JOY_BUTTON_COUNT) return (rr_joy_buttons(pad) & RR_JOY_BIT(code)) != 0;
    if (code >= 0x21 && code <= 0x24) {
        static const RRPadButton directions[] = {RR_PAD_DPAD_UP, RR_PAD_DPAD_RIGHT, RR_PAD_DPAD_DOWN, RR_PAD_DPAD_LEFT};
        return (pad->buttons & (1u << directions[code - 0x21])) != 0;
    }
    RRJoyReading reading;
    rr_joy_from_pad(pad, true, &reading);
    switch (code) {
    case 0x25: return reading.y < 0x3fff; case 0x26: return reading.x > 0xbffd;
    case 0x27: return reading.y > 0xbffd; case 0x28: return reading.x < 0x3fff;
    case 0x29: return reading.r > 0xbffd; case 0x2a: return reading.r < 0x3fff;
    default: return false;
    }
}

uint32_t rr95_taunt_poll(uint32_t input)
{
    bool held = false;
    BYTE keys[256];
    if (focused && bindings[RR95_TAUNT_KEYBOARD] && !g_szChatDraftText[0] && GetKeyboardState(keys))
        for (int vk = 0; vk < 256 && !held; ++vk)
            held = (keys[vk] & 0x80) && g_abControlByVk[vk] == bindings[RR95_TAUNT_KEYBOARD];
    RRPadState pad = {0};
    if (pad_focused && !held && shim_joystick_state(&pad)) held = rr95_taunt_pad_held(&pad, bindings[pad_slot()]);
    if (held && !was_held) hold = RR95_TAUNT_HOLD_FRAMES;
    was_held = held;
    if (!held && !hold) return input;
    if (hold) --hold;
    return input | RR95_TAUNT_INPUT;
}

static bool free_pose(signed char sequence)
{
    return sequence == -1 || sequence == 0 || sequence == POSE_FAR || sequence == POSE_RIDE ||
           sequence == POSE_TUCK || sequence == POSE_WHEELIE || sequence == POSE_STOP;
}
static int grudge(struct Racer *target, int biker)
{
    const int *row = target->pRider->pSpec->aanAttitude[biker];
    return row[1] - row[0] + row[2];
}
static struct Racer *nearest(struct Racer *bike)
{
    struct Racer *ahead = FindRacerInProximity(bike, 1, RR95_TAUNT_RANGE);
    struct Racer *behind = FindRacerInProximity(bike, 0, RR95_TAUNT_RANGE);
    if (!ahead || !behind) return ahead ? ahead : behind;
    return abs(ahead->nZ - bike->nZ) <= abs(behind->nZ - bike->nZ) ? ahead : behind;
}
static void anger(struct Racer *bike, struct Racer *target)
{
    int biker = bike->pRider->pSpec->bBikerId;
    if (!angers || !target || biker < 0 || biker >= ATTITUDE_BIKERS) return;
    if (network() && (!g_pPlayerRacer || (BYTE)g_abNetworkRacerOwner[target->bSlot] != (BYTE)g_pPlayerRacer->bSlot)) return;
    int before = grudge(target, biker);
    ApplyAttitudeDelta(target, bike, 0);
    shim_log("taunt: rider %d's grudge against biker %d went from %d to %d", target->bSlot, biker, before,
             grudge(target, biker));
}

bool rr95_taunt_start(struct Racer *bike, bool local)
{
    if (!bike || !bike->pRider || bike->nMountState != BIKE_MOUNTED || (bike->bFlags & RACER_FLOW_FINISHED)) return false;
    AnimChannel *channel = (AnimChannel *)&bike->pRider->dwAnimCans;
    if (!free_pose((signed char)channel->bSeq) || !SetRacerAnimation(channel, POSE_ONE_ARM)) return false;
    if (local) yell = true;
    struct Racer *target = nearest(bike);
    if (target == bike) target = NULL;
    bool right = target ? target->nLane > bike->nLane : bike->nLean >= 0;
    struct TauntSide *slot = NULL;
    for (int i = 0; i < SIDE_SLOTS; ++i) {
        if (sides[i].rider == bike->pRider) { slot = &sides[i]; break; }
        if (!sides[i].rider && !slot) slot = &sides[i];
    }
    if (!slot) {
        memmove(sides, sides + 1, sizeof sides - sizeof *sides);
        slot = &sides[SIDE_SLOTS - 1];
    }
    *slot = (struct TauntSide){bike->pRider, right};
    shim_log("taunt: rider %d raises the %s arm toward %s", bike->bSlot, right ? "right" : "left",
             !target ? "its lean" : target == g_pCopRacer ? "the cop" :
             target->nRacerKind == RACER_KIND_OPPONENT ? "the nearest rider" : "another player");
    if (target && target->nRacerKind == RACER_KIND_OPPONENT && target != g_pCopRacer) anger(bike, target);
    return true;
}

static int side_of(const void *entity)
{
    for (int i = 0; i < SIDE_SLOTS; ++i) if (sides[i].rider && sides[i].rider == entity) return i;
    return -1;
}
int rr95_taunt_yaw(void *entity, const void *frame, int yaw)
{
    int i = side_of(entity);
    if (i < 0 || !frame) return yaw;
    const AnimChannel *channel = (const AnimChannel *)&((struct Rider *)entity)->dwAnimCans;
    const AnimFrame *taunt = channel->ppSequences ? channel->ppSequences[POSE_ONE_ARM] : NULL, *cel = frame;
    if (!taunt || cel < taunt || cel >= taunt + TAUNT_FRAMES) {
        if ((signed char)channel->bSeq != POSE_ONE_ARM) sides[i].rider = NULL;
        return yaw;
    }
    if (cel->bHasRoll || !cel->pFlagList) return yaw;
    int count = (signed char)cel->bYawSteps;
    if (count > (int)cel->pFlagList[0]) count = (int)cel->pFlagList[0];
    DWORD mirror = sides[i].right ? RR95_TAUNT_RIGHT_MIRROR : !RR95_TAUNT_RIGHT_MIRROR;
    for (int distance = 0; distance < count; ++distance)
        for (int sign = -1; sign <= 1; sign += 2) {
            int index = yaw + sign * distance;
            if (index >= 0 && index < count && (index != count / 2 || count < 3) && (cel->pFlagList[1 + index] & 1) == mirror)
                return index;
        }
    return yaw;
}
bool rr95_taunt_side(const void *rider, bool *right)
{
    int i = side_of(rider);
    if (i < 0) return false;
    if (right) *right = sides[i].right;
    return true;
}

static void play_yell(void)
{
    if (!yell) return;
    yell = false;
    if ((BYTE)g_aMixerRows[MIXER_MASTER][MIXER_MUTED_WORD] || !g_bRaceSfxReady || g_adwRaceMixLevels[MIX_EFFECTS_MUTED]) return;
    SoundEffect *track = g_SoundEffectTable.apTracks[g_dwPlayerVoiceOffset ? YELL_FEMALE : YELL_MALE];
    if (track) PlayAudioStream(track, (int)(g_adwRaceMixLevels[MIX_EFFECTS_VOLUME] * YELL_SCALE), 0, YELL_FREQUENCY, 0);
}

void rr95_taunt_player(struct Racer *bike, uint32_t input)
{
    if (!bike || bike != g_pPlayerRacer || !bike->pRider) return;
    AnimChannel *channel = (AnimChannel *)&bike->pRider->dwAnimCans;
    if ((signed char)channel->bSeq == POSE_ONE_ARM && (signed char)channel->bLoops >= RR95_TAUNT_LOOPS)
        SetRacerAnimation(channel, POSE_RIDE);
    if ((input & RR95_TAUNT_INPUT) && g_dwRaceLoopActive && g_nGameRaceState == RR95_RACE_ACTIVE &&
        !g_bGamePaused && !g_bDemoMode && !g_bRaceOver && rr95_taunt_start(bike, true))
        shim_trace("taunt: started");
    play_yell();
}

void rr95_taunt_remote(struct Racer *bike, uint32_t input)
{
    if ((input & RR95_TAUNT_INPUT) && bike && bike != g_pPlayerRacer) rr95_taunt_start(bike, false);
}

static void redraw(void)
{
    if (g_dwCurrentScreen == MENU_SCREEN_INPUT) { RefreshDialogFocus(NULL); SetScreenDirty(2); }
}
static void drain(const char *reason)
{
    if (reason) shim_log("taunt: %s", reason);
    phase = DRAIN;
    neutral_seen = false;
    redraw();
}
static int __fastcall begin_capture(MenuControl *control)
{
    if (phase != IDLE) return 0;
    MenuControl *input = rr95_display_input_controls();
    if (control && control->dwCtrlId == CELL_TAUNT && input && input[TAUNT_ROW].hWnd)
        RefreshDialogFocus(input[TAUNT_ROW].hWnd);
    phase = CAPTURE;
    started = now_ms();
    ignored_pad = current_pad;
    if (!GetKeyboardState(ignored_keys)) memset(ignored_keys, 0, sizeof ignored_keys);
    shim_log("taunt: capture, listening to keyboard and gamepad");
    redraw();
    return 0;
}
static void finish(RRTauntSlot slot, uint8_t code)
{
    drain(rr95_taunt_bind(slot, code) ? NULL : "saving failed, previous binding kept");
}
int rr95_taunt_message(MenuControl *control, unsigned message, uintptr_t key, intptr_t param)
{
    (void)control;
    if (phase == IDLE || g_dwCurrentScreen != MENU_SCREEN_INPUT) return 0;
    bool down = message == WM_KEYDOWN || message == WM_SYSKEYDOWN, up = message == WM_KEYUP || message == WM_SYSKEYUP;
    if (up && key < 256) ignored_keys[key] = 0;
    if (phase == CAPTURE && down && key == VK_ESCAPE) drain("capture canceled");
    else if (phase == CAPTURE && down && key < 256 && !(param & (1 << 30)) && !(ignored_keys[key] & 0x80)) {
        uint8_t code = g_abControlByVk[key];
        if (code && code != CONTROL_ESCAPE) finish(RR95_TAUNT_KEYBOARD, code);
    }
    return down || up || message == WM_LBUTTONDOWN || message == WM_LBUTTONUP || message == WM_MOUSEMOVE;
}

static uint8_t new_pad_code(const RRPadState *pad)
{
    ignored_pad.buttons &= pad->buttons;
    uint32_t buttons = rr_joy_buttons(pad) & ~rr_joy_buttons(&ignored_pad);
    for (int i = 0; i < RR_JOY_BUTTON_COUNT; ++i) if (buttons & (1u << i)) return (uint8_t)(i + 1);
    for (uint8_t code = 0x21; code <= 0x2a; ++code)
        if (rr95_taunt_pad_held(pad, code) && !rr95_taunt_pad_held(&ignored_pad, code)) return code;
    if (!rr95_taunt_pad_held(pad, 0x25) && !rr95_taunt_pad_held(pad, 0x26) && !rr95_taunt_pad_held(pad, 0x27) &&
        !rr95_taunt_pad_held(pad, 0x28) && !rr95_taunt_pad_held(pad, 0x29) && !rr95_taunt_pad_held(pad, 0x2a))
        memset(ignored_pad.axes, 0, sizeof ignored_pad.axes);
    return 0;
}
static bool neutral(const RRPadState *pad)
{
    BYTE keys[256];
    if (!GetKeyboardState(keys)) return false;
    for (int i = 0; i < 256; ++i) if (keys[i] & 0x80) return false;
    if (rr_joy_buttons(pad) || rr_joy_pov(pad) != RR_JOY_POV_CENTERED) return false;
    for (int i = 0; pad->connected && i < 4; ++i)
        if (pad->axes[i] < -RR_PAD_RIGHT_DEADZONE || pad->axes[i] > RR_PAD_RIGHT_DEADZONE) return false;
    return true;
}
void rr95_taunt_pad(const RRPadState *pad)
{
    current_pad = *pad;
    if (phase == IDLE) return;
    uint64_t now = now_ms();
    if (g_dwCurrentScreen != MENU_SCREEN_INPUT) { phase = IDLE; return; }
    if (phase == CAPTURE) {
        if (now - started >= TIMEOUT_MS) { drain("capture timed out"); return; }
        uint8_t code = focused && pad->connected ? new_pad_code(pad) : 0;
        if (code) finish(pad_slot(), code);
    } else if (!neutral(pad)) neutral_seen = false;
    else if (!neutral_seen) { neutral_seen = true; neutral_since = now; }
    else if (now - neutral_since >= RELEASE_MS) { phase = IDLE; redraw(); }
}
void rr95_taunt_pad_focus(bool value)
{
    pad_focused = value;
}
void rr95_taunt_focus(bool value)
{
    focused = pad_focused = value;
    was_held = false;
    hold = 0;
    if (!value && phase == CAPTURE) drain("capture canceled on focus loss");
}

static void place(MenuControl *control, int slot)
{
    control->nY = ROW_TOP + slot * ROW_STEP;
    control->nH = ROW_STEP;
}
void rr95_taunt_prepare(int screen)
{
    if (screen != MENU_SCREEN_INPUT || g_aMenuScreens[MENU_SCREEN_INPUT].nCount <= FILL_CELL) return;
    phase = IDLE;
    MenuControl *input = rr95_display_input_controls();
    HWND window = input[TAUNT_ROW].hWnd;
    input[TAUNT_ROW] = (MenuControl){
        .hWnd = window, .dwCtrlId = LABEL_TAUNT, .dwHelpId = HELP_TAUNT, .nW = 240,
        .abNav = {TAUNT_ROW, TAUNT_ROW, ACTION_ROWS - 1, 9, 9, ACTION_ROWS - 1, 0, 0},
        .bEnabled = true, .pCallback = (void *)begin_capture
    };
    window = input[TAUNT_CELL].hWnd;
    input[TAUNT_CELL] = (MenuControl){
        .hWnd = window, .dwCtrlId = CELL_TAUNT, .dwHelpId = HELP_TAUNT, .nX = 260, .nW = 360,
        .abNav = {TAUNT_ROW, TAUNT_ROW, ACTION_ROWS - 1, 9, 9, ACTION_ROWS - 1, 0, 0},
        .dwFlags = CONTROL_NO_FOCUS, .bEnabled = true, .pCallback = (void *)begin_capture
    };
    for (int i = 0; i < ACTION_ROWS; ++i) { place(&input[i], i); place(&input[BINDING_BASE + i], i); }
    place(&input[TAUNT_ROW], ACTION_ROWS);
    place(&input[TAUNT_CELL], ACTION_ROWS);
    for (int i = 9; i <= DONE_ROW; ++i) place(&input[i], i + 1);
    place(&input[CLASSIC_ROW], 10);
    place(&input[VIBRATION_ROW], 11);
    input[DONE_ROW].nH = MENU_BOTTOM - input[DONE_ROW].nY;
    window = input[FILL_CELL].hWnd;
    input[FILL_CELL] = (MenuControl){.hWnd = window, .nX = 260, .nW = 360, .dwFlags = CONTROL_NO_FOCUS};
    place(&input[FILL_CELL], 12);
    input[FILL_CELL].nH = MENU_BOTTOM - input[FILL_CELL].nY;
    input[ACTION_ROWS - 1].abNav[3] = input[ACTION_ROWS - 1].abNav[4] = TAUNT_ROW;
    input[9].abNav[2] = input[9].abNav[5] = TAUNT_ROW;
    input[CLASSIC_ROW].abNav[0] = 9;
    input[CLASSIC_ROW].abNav[2] = input[CLASSIC_ROW].abNav[5] = TAUNT_ROW;
    input[VIBRATION_ROW].abNav[3] = input[VIBRATION_ROW].abNav[4] = DONE_ROW;
    input[DONE_ROW].abNav[1] = DONE_ROW;
}

char *rr95_taunt_text(uint32_t id)
{
    static const char *const names[] = {"Taunt", "Verspotten", "Provoquer", "Provocare", "Provocar", "Pilkkaa"};
    static const char *const help[] = {
        "Taunt the nearest rider. Pick it, then press a key or button to change it.",
        "Verspottet den nächsten Fahrer. Auswählen, dann Taste oder Knopf drücken.",
        "Nargue le pilote le plus proche. Choisissez, puis appuyez sur une touche.",
        "Provoca il pilota più vicino. Selezionalo, poi premi un tasto o pulsante.",
        "Provoca al piloto más cercano. Selecciónalo y pulsa una tecla o botón.",
        "Pilkkaa lähintä kuljettajaa. Valitse ja paina näppäintä tai painiketta."
    };
    if (id == CELL_TAUNT) { help_text[0] = 0; return help_text; }
    if (id != LABEL_TAUNT && id != HELP_TAUNT) return NULL;
    unsigned language = rr_display_language();
    if (language >= 6) language = 0;
    rr_display_ansi(id == LABEL_TAUNT ? names[language] : help[language], help_text, sizeof help_text);
    return help_text;
}

static void paint_waiting(void *context, const RRRect *rect, uint32_t edge)
{
    HDC dc = context;
    RECT box = {rect->x, rect->y, rect->x + (LONG)rect->width, rect->y + (LONG)rect->height};
    HBRUSH brush = CreateSolidBrush(GetTextColor(dc));
    if (brush) { if (edge) FrameRect(dc, &box, brush); else FillRect(dc, &box, brush); DeleteObject(brush); }
}
static void draw_binding(HDC dc, int x, int right, int top, uint8_t code, bool keyboard, RRPadType type, bool align_right)
{
    int width = code ? rr95_gamepad_glyphs_width(code, keyboard, type, GLYPH_HEIGHT) : 0;
    if (width > right - x) width = right - x;
    if (width > 0) {
        RRRect rect = {align_right ? right - width : x, top + 1, (uint32_t)width, GLYPH_HEIGHT};
        rr95_gamepad_glyphs_badge(dc, code, keyboard, type, rect, false);
        return;
    }
    char name[48];
    rr95_gamepad_glyphs_format(code, keyboard, type, name, sizeof name);
    RECT part = {x, top, right, top + 30};
    int saved = SaveDC(dc);
    SetBkMode(dc, TRANSPARENT);
    if (g_pFontSmallArial) SelectObject(dc, g_pFontSmallArial);
    DrawTextA(dc, name, -1, &part, DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | (align_right ? DT_RIGHT : DT_LEFT));
    if (saved) RestoreDC(dc, saved);
}
int rr95_taunt_draw(void *window, void *context, uint32_t color)
{
    (void)color;
    MenuControl *control = rr95_display_menu_control(window);
    RECT rect;
    if (g_dwCurrentScreen != MENU_SCREEN_INPUT || !control || control->dwCtrlId != CELL_TAUNT || !context ||
        !GetWindowRect(window, &rect)) return 0;
    HDC dc = context;
    if (phase == CAPTURE) {
        RRRect bar = {rect.left + 4, rect.top, (uint32_t)control->nW - 8, (uint32_t)control->nH};
        rr95_sharp_text_glyph(dc, &bar, 0, RGB(64, 64, 22), paint_waiting);
        rr95_sharp_text_glyph(dc, &bar, 1, RGB(225, 225, 128), paint_waiting);
    }
    int half = control->nW / 2;
    draw_binding(dc, rect.left + 8, rect.left + half - 8, rect.top, bindings[RR95_TAUNT_KEYBOARD], true, current_pad.type, false);
    draw_binding(dc, rect.left + half + 8, rect.left + control->nW - 8, rect.top, bindings[pad_slot()], false, current_pad.type, false);
    return 1;
}
