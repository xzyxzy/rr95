#include "ps1_controls.h"
#include "gamepad_glyphs.h"
#include "cd_player.h"
#include "taunt.h"
#include "../settings/feature_flags.h"
#include "../settings/settings_schema.h"
#include "../compat/widescreen_bridge.h"
#include "../shim/shim.h"
#include "../shim/pad_map.h"
#include "../app/display_strings.h"
#include "../compat/display_menu_bridge.h"
#include "../compat/race_state.h"
#include "RACEINPUT.H"
#include "RACERFLOW.H"
#include "AISTEER.H"
#include "MENUINPUT.H"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    THROTTLE = 0x001, BRAKE = 0x002, LEFT = 0x004, LEAN_LEFT = 0x008,
    NITRO = 0x010, SWING = 0x020, KICK = 0x040, BACKHAND = 0x080,
    DISMOUNT = 0x100, RIGHT = 0x200, LEAN_RIGHT = 0x400,
    LABEL_LAYOUT = 0x7a000000, HELP_LAYOUT, INPUT_LAYOUT_ROW = 12
};
#define PAD(button) (1u << RR_PAD_##button)

extern DWORD g_dwRaceLoopActive, g_dwFrameCounter, g_dwGameMode;
extern int g_nCountdownRemaining, g_nCountdownStart;
extern BYTE g_bGamePaused, g_bRaceOver, g_bDemoMode;
extern HFONT g_pFontSmallArial;
extern struct IDirectDrawSurface *g_pOverlaySurface;
void __fastcall InvalidateWindowArea(HWND window, struct IDirectDrawSurface *source, const RECT *rect);
void __fastcall SetScreenDirty(BYTE flags);
void __fastcall ApplyRacerDriveInput(struct Racer *bike, int input);
void __fastcall ActivateNitroBoost(struct Racer *bike);
void __fastcall DeactivateNitroBoost(struct Racer *bike);

static RRSettings *store;
static bool enabled, focused = true, sampled, have_tap, abort_pause;
static bool policy_race, policy_paused, block_start;
static uint32_t device, policy_device, previous_drive, previous_policy, keyboard_input, tap_tick;
static RRPadState current;
static MenuControl original_layout;
static bool layout_installed;
static BYTE original_right_nav[2];
static char layout_text[128], help_text[512];
static const uint8_t classic_defaults[RR_CONTROL_SLOTS] = {1,3,0x28,5,4,8,7,2,0,0x26,6};
static uint8_t bindings[RR_CONTROL_SLOTS];
enum { ACCELERATE_SLOT, BRAKE_SLOT, TURN_SLOT, LEAN_SLOT, NITRO_SLOT, SWING_SLOT,
    KICK_SLOT, COMBAT_SLOT, DISMOUNT_SLOT, TURN_RIGHT_SLOT, LEAN_RIGHT_SLOT,
    ALTERNATIVE = 0xfd, DOUBLE_TAP = 0xfe, COMBINATION = 0xff, DPAD_PROMPT = 0x30 };

static bool valid_binding(uint8_t code)
{
    return code <= RR_JOY_BUTTON_COUNT || (code >= 0x21 && code <= 0x2a);
}
static bool supported(const RRPadState *pad, uint8_t code)
{
    if (!code) return false;
    if (!pad->capabilities_known) return true;
    static const RRPadButton buttons[] = {RR_PAD_SOUTH,RR_PAD_EAST,RR_PAD_WEST,RR_PAD_NORTH,
        RR_PAD_LEFT_SHOULDER,RR_PAD_RIGHT_SHOULDER,RR_PAD_BACK,RR_PAD_START,RR_PAD_LEFT_STICK,RR_PAD_RIGHT_STICK};
    if (code <= RR_JOY_BUTTON_COUNT && code != 7 && code != 8)
        return (pad->available_buttons & (1u << buttons[code <= 6 ? code - 1 : code - 3])) != 0;
    if (code >= 0x21 && code <= 0x24) {
        static const RRPadButton directions[] = {RR_PAD_DPAD_UP,RR_PAD_DPAD_RIGHT,RR_PAD_DPAD_DOWN,RR_PAD_DPAD_LEFT};
        return (pad->available_buttons & (1u << directions[code - 0x21])) != 0;
    }
    int axis = code == 7 ? RR_PAD_LEFT_TRIGGER : code == 8 ? RR_PAD_RIGHT_TRIGGER :
        code == 0x25 || code == 0x27 ? RR_PAD_LEFT_Y : code == 0x26 || code == 0x28 ? RR_PAD_LEFT_X :
        code == 0x29 || code == 0x2a ? RR_PAD_RIGHT_Y : -1;
    return axis >= 0 && (pad->available_axes & (1u << axis));
}
static bool held(const RRPadState *pad, uint8_t code)
{
    if (!pad->connected || !supported(pad,code)) return false;
    if (code <= RR_JOY_BUTTON_COUNT) return (rr_joy_buttons(pad) & RR_JOY_BIT(code)) != 0;
    if (code >= 0x21 && code <= 0x24) {
        static const RRPadButton directions[] = {RR_PAD_DPAD_UP,RR_PAD_DPAD_RIGHT,RR_PAD_DPAD_DOWN,RR_PAD_DPAD_LEFT};
        return (pad->buttons & (1u << directions[code - 0x21])) != 0;
    }
    RRJoyReading reading;
    rr_joy_from_pad(pad,true,&reading);
    switch (code) {
    case 0x25: return reading.y < 0x6fff; case 0x26: return reading.x > 0x8fff;
    case 0x27: return reading.y > 0x8fff; case 0x28: return reading.x < 0x6fff;
    case 0x29: return reading.r > 0x8fff; case 0x2a: return reading.r < 0x6fff;
    default: return false;
    }
}
static uint8_t shortcut_code(const RRPadState *pad, int slot)
{
    uint8_t code = bindings[slot];
    static const int core[] = {ACCELERATE_SLOT,BRAKE_SLOT,TURN_SLOT,LEAN_SLOT,COMBAT_SLOT,TURN_RIGHT_SLOT,LEAN_RIGHT_SLOT};
    for (size_t i = 0; i < sizeof core / sizeof *core; ++i) if (code == bindings[core[i]]) return 0;
    return supported(pad,code) ? code : 0;
}
static bool horizontal_pair(void)
{
    uint8_t left = bindings[TURN_SLOT], right = bindings[TURN_RIGHT_SLOT];
    return ((left == 0x28 || left == 0x24) && (right == 0x26 || right == 0x22)) ||
        ((left == 0x26 || left == 0x22) && (right == 0x28 || right == 0x24));
}
static bool turn_held(const RRPadState *pad, uint8_t code)
{
    if (!horizontal_pair()) return held(pad,code);
    return code == 0x28 || code == 0x24 ? held(pad,0x28) || held(pad,0x24) : held(pad,0x26) || held(pad,0x22);
}
static void read_bindings(uint8_t *out) { memcpy(out,bindings,sizeof bindings); }
static bool save_bindings(const uint8_t *value)
{
    for (int i = 0; i < RR_CONTROL_SLOTS; ++i) if (!valid_binding(value[i])) return false;
    RRSettingsKey *key = NULL;
    if (!store || rr_settings_open_key(store,RR_SCHEMA_KEY,true,&key) != RR_OK) return false;
    size_t size = 0;
    RRSettingType type = RR_SETTING_BINARY;
    RRStatus old = rr_settings_get(key,"RR95ClassicControls",&type,NULL,&size);
    uint8_t *previous = old == RR_OK ? malloc(size ? size : 1) : NULL;
    if ((old != RR_OK && old != RR_ERROR_NOT_FOUND) ||
        (old == RR_OK && (!previous || rr_settings_get(key,"RR95ClassicControls",&type,previous,&size) != RR_OK))) {
        free(previous); rr_settings_close_key(key); return false;
    }
    RRStatus result = rr_settings_set(key,"RR95ClassicControls",RR_SETTING_BINARY,value,sizeof bindings);
    if (result == RR_OK) result = rr_settings_flush(store);
    if (result != RR_OK) {
        if (old == RR_OK) rr_settings_set(key,"RR95ClassicControls",type,previous,size);
        else rr_settings_delete_value(key,"RR95ClassicControls");
    }
    free(previous);
    rr_settings_close_key(key);
    if (result != RR_OK) return false;
    memcpy(bindings,value,sizeof bindings);
    rr95_ps1_controls_reset();
    shim_log("input: saved Classic gamepad bindings");
    return true;
}
static bool restore_bindings(void) { return save_bindings(classic_defaults); }
static const RRGamepadBindings classic_profile = {read_bindings,save_bindings,restore_bindings};

static bool pad_prompts(void *dc, int row, const RRPadState *pad, RRRect cell)
{
    return rr95_ps1_controls_labels(dc, row, cell.x, cell.y,
        cell.x + (int)cell.width, RGB(242,244,248), pad);
}

void rr95_ps1_controls_reset(void)
{
    sampled = have_tap = abort_pause = false;
    previous_drive = previous_policy = keyboard_input = 0;
    policy_race = policy_paused = block_start = false;
    device = policy_device = 0;
    memset(&current, 0, sizeof current);
}

bool rr95_ps1_controls_startup(RRSettings *settings)
{
    store = settings;
    enabled = false;
    focused = true;
    rr95_ps1_controls_reset();
    bool loaded = rr_feature_flag_load(settings, "RR95PS1Controls", &enabled);
    memcpy(bindings,classic_defaults,sizeof bindings);
    RRSettingsKey *key = NULL;
    if (rr_settings_open_key(settings,RR_SCHEMA_KEY,false,&key) == RR_OK) {
        uint8_t value[RR_CONTROL_SLOTS];
        size_t size = sizeof value;
        RRSettingType type = RR_SETTING_BINARY;
        RRStatus result = rr_settings_get(key,"RR95ClassicControls",&type,value,&size);
        bool valid = result == RR_OK && size == sizeof value && type == RR_SETTING_BINARY;
        if (valid) for (int i = 0; i < RR_CONTROL_SLOTS; ++i) if (!valid_binding(value[i])) valid = false;
        if (valid) memcpy(bindings,value,sizeof bindings);
        else if (result != RR_ERROR_NOT_FOUND) shim_log("input: invalid Classic bindings, using defaults");
        rr_settings_close_key(key);
    }
    rr95_gamepad_glyphs_bindings(enabled ? &classic_profile : NULL);
    rr95_gamepad_glyphs_pad_painter(pad_prompts);
    return loaded;
}

bool rr95_ps1_controls_enabled(void) { return enabled; }
uint8_t rr95_ps1_controls_accelerate_binding(void) { return bindings[ACCELERATE_SLOT]; }
uint8_t rr95_ps1_controls_binding(int slot) { return slot >= 0 && slot < RR_CONTROL_SLOTS ? bindings[slot] : 0; }

bool rr95_ps1_controls_set(bool value)
{
    if (!rr_feature_flag_save(store, "RR95PS1Controls", value)) return false;
    enabled = value;
    rr95_gamepad_glyphs_bindings(enabled ? &classic_profile : NULL);
    rr95_ps1_controls_reset();
    shim_log("pad: Classic controls %s", value ? "on" : "off");
    return true;
}

void rr95_ps1_controls_focus(bool value)
{
    focused = value;
    rr95_ps1_controls_reset();
}

void rr95_ps1_controls_shutdown(void)
{
    if (layout_installed) {
        HWND window = rr95_display_input_controls()[INPUT_LAYOUT_ROW].hWnd;
        rr95_display_input_controls()[INPUT_LAYOUT_ROW] = original_layout;
        rr95_display_input_controls()[INPUT_LAYOUT_ROW].hWnd = window;
        rr95_display_input_controls()[9].abNav[1] = original_right_nav[0];
        rr95_display_input_controls()[10].abNav[1] = original_right_nav[1];
    }
    rr95_gamepad_glyphs_pad_painter(NULL);
    rr95_gamepad_glyphs_bindings(NULL);
    layout_installed = false;
    store = NULL;
    enabled = false;
    rr95_ps1_controls_reset();
}

uint32_t rr95_ps1_controls_map(const RRPadState *pad)
{
    if (!pad->connected) return 0;
    uint32_t input = 0;
    if (held(pad,bindings[ACCELERATE_SLOT])) input |= THROTTLE;
    if (held(pad,bindings[BRAKE_SLOT])) input |= BRAKE;
    if (turn_held(pad,bindings[TURN_SLOT])) input |= LEFT;
    else if (turn_held(pad,bindings[TURN_RIGHT_SLOT])) input |= RIGHT;
    bool left = held(pad,bindings[LEAN_SLOT]);
    bool right = held(pad,bindings[LEAN_RIGHT_SLOT]);
    if (left && right) {
        if (held(pad,0x23)) input |= DISMOUNT;
    } else if (left) input |= LEAN_LEFT;
    else if (right) input |= LEAN_RIGHT;
    if (held(pad,shortcut_code(pad,DISMOUNT_SLOT))) input |= DISMOUNT;
    /* Direct Kick, then direct Swing, then the shared combat combinations. */
    if (held(pad,shortcut_code(pad,KICK_SLOT))) input |= KICK;
    else if (held(pad,shortcut_code(pad,SWING_SLOT))) input |= SWING;
    else if (held(pad,bindings[COMBAT_SLOT])) {
        if (held(pad,0x23)) input |= KICK;
        else if (held(pad,0x21)) input |= BACKHAND;
        else input |= SWING;
    }
    return input;
}

static uint32_t walk_input(const RRPadState *pad)
{
    uint32_t input = 0;
    if (held(pad,0x21) || held(pad,RR_JOY_STICK_UP))    input |= RIDER_WALK_FORWARD;
    if (held(pad,0x23) || held(pad,RR_JOY_STICK_DOWN))  input |= RIDER_WALK_BACKWARD;
    if (held(pad,0x24) || held(pad,RR_JOY_STICK_LEFT))  input |= RIDER_WALK_LEFT;
    if (held(pad,0x22) || held(pad,RR_JOY_STICK_RIGHT)) input |= RIDER_WALK_RIGHT;
    return input;
}

static bool active_race(void)
{
    return enabled && focused && sampled && current.connected && g_dwRaceLoopActive &&
        g_nGameRaceState == RR95_RACE_ACTIVE && !g_bGamePaused && !g_bDemoMode;
}

uint32_t rr95_ps1_controls_poll(uint32_t keyboard)
{
    if (!enabled) return keyboard;
    RRPadState pad = {0};
    if (focused && !g_bGamePaused) shim_joystick_state(&pad);
    if (pad.id != device || !pad.connected) {
        previous_drive = 0;
        have_tap = false;
        device = pad.id;
    }
    current = pad;
    sampled = true;
    keyboard_input = keyboard;
    if (active_race() && g_pPlayerRacer && g_pPlayerRacer->nMountState == BIKE_FALLEN)
        return keyboard | walk_input(&pad);
    uint32_t pad_input = rr95_ps1_controls_map(&pad), input = keyboard | pad_input;
    if (pad_input & THROTTLE) g_nJoyThrottleAxis = 0;
    if (pad_input & (LEFT | RIGHT)) {
        if (input & LEFT) g_nJoySteerAxis = 0;
        else if (input & RIGHT) g_nJoySteerAxis = 32;
        if (horizontal_pair() && !(pad.buttons & (PAD(DPAD_LEFT) | PAD(DPAD_RIGHT))) && !(keyboard & (LEFT | RIGHT))) {
            RRJoyReading reading;
            rr_joy_from_pad(&pad,true,&reading);
            uint32_t axis = reading.x;
            if (bindings[TURN_SLOT] == 0x26 || bindings[TURN_SLOT] == 0x22) axis = RR_JOY_AXIS_MAX - axis;
            g_nJoySteerAxis = (int)((axis * 32 + RR_JOY_AXIS_MAX / 2) / RR_JOY_AXIS_MAX);
        }
    }
    return input;
}

bool rr95_ps1_controls_repeat(uint32_t input)
{
    if (!active_race()) return (input & (SWING | BACKHAND)) != 0;
    /* The shared combat input chains attacks; its direct Swing shortcut does not. */
    return (keyboard_input & (SWING | BACKHAND)) || held(&current,bindings[COMBAT_SLOT]);
}

bool rr95_ps1_controls_backhand(uint32_t input)
{
    if (!active_race()) return (input & BACKHAND) && !(input & KICK);
    return ((keyboard_input & BACKHAND) && !(keyboard_input & KICK)) ||
        (held(&current,bindings[COMBAT_SLOT]) && !held(&current,0x23));
}

bool rr95_ps1_controls_drive(struct Racer *bike)
{
    if (!active_race() || bike != g_pPlayerRacer) return false;
    bool accelerate = held(&current,bindings[ACCELERATE_SLOT]);
    bool shortcut = held(&current,shortcut_code(&current,NITRO_SLOT));
    uint32_t drive = (accelerate ? THROTTLE : 0) | (shortcut ? NITRO : 0);
    uint32_t pressed = drive & ~previous_drive;
    bool throttle = accelerate || (keyboard_input & THROTTLE);
    bool boost = (pressed & NITRO) != 0;
    /* Compare logical Accelerate press-to-press simulation ticks with strict <. */
    if (pressed & THROTTLE) {
        boost |= have_tap && g_dwFrameCounter - tap_tick < (uint32_t)g_anNitroParams[5];
        tap_tick = g_dwFrameCounter;
        have_tap = true;
    }
    previous_drive = drive;
    if (throttle && (keyboard_input & NITRO)) boost = true;
    if (boost) ActivateNitroBoost(bike);
    if (throttle || shortcut) ApplyRacerDriveInput(bike, DRIVE_THROTTLE);
    else DeactivateNitroBoost(bike);
    if (held(&current,bindings[BRAKE_SLOT]) || (keyboard_input & BRAKE)) ApplyRacerDriveInput(bike, DRIVE_BRAKE);
    else if (!throttle && !shortcut) ApplyRacerDriveInput(bike, DRIVE_COAST);
    return true;
}

void rr95_ps1_controls_consume_pad(const RRPadState *pad)
{
    previous_policy = pad->buttons;
}

bool rr95_ps1_controls_policy(const RRPadState *pad, uint32_t *game, uint32_t *capture)
{
    if (!enabled) return false;
    *game = 0;
    *capture = RR_JOY_BIT(RR_JOY_A) | RR_JOY_BIT(RR_JOY_B);
    bool race = g_dwRaceLoopActive != 0, paused = g_bGamePaused != 0;
    if (!focused || !pad->connected || rr95_gamepad_glyphs_busy() || rr95_taunt_busy() || rr95_cd_player_capturing()) {
        rr95_ps1_controls_reset();
        *capture = 0;
        return true;
    }
    uint32_t buttons = pad->buttons;
    if (policy_device != pad->id || policy_race != race) {
        previous_policy = buttons;
        previous_drive = 0;
        have_tap = false;
        policy_device = pad->id;
        policy_race = race;
    }
    uint32_t pressed = buttons & ~previous_policy;
    previous_policy = buttons;
    if (paused != policy_paused) {
        previous_drive = 0;
        have_tap = false;
        block_start = paused;
        policy_paused = paused;
    }
    if (paused) {
        *capture = 0;
        if (pressed & PAD(BACK)) abort_pause = true;
        if (!(buttons & PAD(START))) block_start = false;
        if (!block_start && (buttons & PAD(START))) *game = RR_JOY_BIT(RR_JOY_START);
    } else if (race) {
        *capture = 0;
        if ((pressed & PAD(START)) && g_nCountdownRemaining != g_nCountdownStart &&
            (g_dwGameMode == GAME_MODE_THRASH || g_dwGameMode == GAME_MODE_BIG_GAME)) {
            if (buttons & PAD(BACK)) abort_pause = true;
            PostMessageA(g_dwMainWindow, WM_KEYUP, VK_PAUSE, SHIM_KEY_UP_LPARAM);
        }
    } else {
        *game = 0xffffffffu;
        uint32_t back = pressed & (g_shim.modal_panel ? PAD(BACK) | PAD(EAST) : PAD(BACK));
        if (back && !(g_pRebindingItem && g_pRebindingItem->bEnabled) && g_shim.inject_key && g_shim.window) {
            shim_log("pad: %s in a menu, sending Escape", back & PAD(BACK) ? "Back" : "B");
            g_shim.inject_key(g_shim.platform, g_shim.window, RR_KEY_ESCAPE, true, true);
            g_shim.inject_key(g_shim.platform, g_shim.window, RR_KEY_ESCAPE, false, true);
        }
    }
    return true;
}

bool rr95_ps1_controls_pause_abort(void)
{
    if (!enabled || !abort_pause) return false;
    abort_pause = false;
    g_bRaceOver = 1;
    rr95_race_abandon();
    return true;
}

static const char *const layout_names[] = {
    "Classic controls: %s", "Klassische Steuerung: %s", "Commandes classiques : %s",
    "Comandi classici: %s", "Controles clásicos: %s", "Klassiset ohjaimet: %s"
};
static const char *const layout_help[] = {
    "Backhand changes the shared combat button. Swing and Kick change their direct shortcuts. Nitro always supports double-tap Accelerate. Joystick defaults restores the combinations. Select: back. Start: pause/resume.",
    "Rückhand ändert die gemeinsame Kampftaste. Schlag und Tritt ändern die Direkttasten. Nitro: Gas zweimal drücken. Joystick-Standard stellt Kombinationen wieder her. Select: zurück. Start: Pause/weiter.",
    "Revers change le bouton de combat commun. Frappe et coup de pied changent les raccourcis. Nitro : accélérer deux fois. Défauts joystick restaure les combinaisons. Select : retour. Start : pause/reprise.",
    "Rovescio cambia il tasto di combattimento comune. Colpo e calcio cambiano le scorciatoie. Nitro: accelera due volte. Predefiniti joystick ripristina le combinazioni. Select: indietro. Start: pausa/riprendi.",
    "Revés cambia el botón de combate común. Golpe y patada cambian los atajos. Nitro: acelerar dos veces. Valores joystick restaura las combinaciones. Select: volver. Start: pausa/continuar.",
    "Rysty muuttaa yhteistä taistelupainiketta. Lyönti ja potku muuttavat pikapainikkeita. Nitro: paina kaasua kahdesti. Ohjaimen oletukset palauttaa yhdistelmät. Select: takaisin. Start: tauko/jatka."
};

char *rr95_ps1_controls_text(uint32_t id)
{
    unsigned language = rr_display_language();
    if (language >= 6) language = 0;
    if (id == HELP_LAYOUT) {
        rr_display_ansi(layout_help[language], help_text, sizeof help_text);
        return help_text;
    }
    if (id != LABEL_LAYOUT) return NULL;
    char format[128];
    rr_display_ansi(layout_names[language], format, sizeof format);
    snprintf(layout_text, sizeof layout_text, format, rr_display_text(enabled ? RR_TEXT_ON : RR_TEXT_OFF));
    return layout_text;
}

static int __fastcall toggle_layout(MenuControl *control)
{
    (void)control;
    if (!rr95_ps1_controls_set(!enabled)) shim_log("pad: could not save Classic controls, previous choice kept");
    RefreshDialogFocus(NULL);
    SetScreenDirty(2);
    return 0;
}

void rr95_ps1_controls_prepare(int screen)
{
    if (screen != MENU_SCREEN_INPUT) return;
    if (!layout_installed) {
        original_layout = rr95_display_input_controls()[INPUT_LAYOUT_ROW];
        original_right_nav[0] = rr95_display_input_controls()[9].abNav[1];
        original_right_nav[1] = rr95_display_input_controls()[10].abNav[1];
        layout_installed = true;
    }
    /* Reuse the noninteractive divider slot, leaving every retail left-menu row in place. */
    HWND window = rr95_display_input_controls()[INPUT_LAYOUT_ROW].hWnd;
    rr95_display_input_controls()[INPUT_LAYOUT_ROW] = (MenuControl){
        .hWnd = window, .dwCtrlId = LABEL_LAYOUT, .dwHelpId = HELP_LAYOUT,
        .nX = 260, .nY = 390, .nW = 360, .nH = 30,
        .abNav = {10,12,8,11,11,8,0,0}, .bEnabled = true, .pCallback = (void *)toggle_layout
    };
    rr95_display_input_controls()[9].abNav[1] = rr95_display_input_controls()[10].abNav[1] = INPUT_LAYOUT_ROW;
}

void rr95_ps1_controls_divider(MenuControl *control)
{
    if (!layout_installed || g_dwCurrentScreen != MENU_SCREEN_INPUT || !control || control->dwCtrlId != LABEL_LAYOUT) return;
    RECT strip = {original_layout.nX,original_layout.nY,
        original_layout.nX + original_layout.nW,original_layout.nY + original_layout.nH};
    rr95_wide_menu_clear();
    InvalidateWindowArea(NULL,g_pOverlaySurface,&strip);
}

static size_t prompt_codes(int row, const RRPadState *pad, uint8_t codes[12])
{
    size_t count = 0;
    uint8_t shared = bindings[COMBAT_SLOT];
    uint8_t shortcut = shortcut_code(pad,row);
    switch (row) {
    case ACCELERATE_SLOT: case BRAKE_SLOT: codes[count++] = bindings[row]; break;
    case TURN_SLOT:
        if (horizontal_pair()) {
            if (supported(pad,0x28)) codes[count++] = 0x28;
            if (supported(pad,0x24) || supported(pad,0x22)) {
                if (count) codes[count++] = ALTERNATIVE;
                codes[count++] = DPAD_PROMPT;
            }
        } else { codes[count++] = bindings[row]; codes[count++] = ALTERNATIVE; codes[count++] = bindings[TURN_RIGHT_SLOT]; }
        break;
    case LEAN_SLOT: codes[count++] = bindings[row]; codes[count++] = ALTERNATIVE; codes[count++] = bindings[LEAN_RIGHT_SLOT]; break;
    case NITRO_SLOT:
        codes[count++] = DOUBLE_TAP; codes[count++] = bindings[ACCELERATE_SLOT];
        if (shortcut) { codes[count++] = ALTERNATIVE; codes[count++] = shortcut; }
        break;
    case SWING_SLOT:
        if (shared) codes[count++] = shared;
        if (shortcut) { if (count) codes[count++] = ALTERNATIVE; codes[count++] = shortcut; }
        break;
    case KICK_SLOT:
        if (shortcut) codes[count++] = shortcut;
        if (shared) {
            if (count) codes[count++] = ALTERNATIVE;
            codes[count++] = shared; codes[count++] = COMBINATION; codes[count++] = 0x23;
        }
        break;
    case COMBAT_SLOT:
        if (shared) { codes[count++] = shared; codes[count++] = COMBINATION; codes[count++] = 0x21; }
        break;
    case DISMOUNT_SLOT:
        if (bindings[LEAN_SLOT] && bindings[LEAN_RIGHT_SLOT]) {
            codes[count++] = 0x23; codes[count++] = COMBINATION; codes[count++] = bindings[LEAN_SLOT];
            codes[count++] = COMBINATION; codes[count++] = bindings[LEAN_RIGHT_SLOT];
        }
        if (shortcut) { if (count) codes[count++] = ALTERNATIVE; codes[count++] = shortcut; }
        break;
    }
    return count;
}
static int prompt_width(uint8_t code)
{
    if (code == ALTERNATIVE) return 10;
    if (code == COMBINATION) return 14;
    if (code == DOUBLE_TAP) return 22;
    return (code >= 5 && code <= 10 ? 32 : 24) + 5;
}
bool rr95_ps1_controls_labels(void *context, int row, int left, int top, int right, uint32_t color, const RRPadState *pad)
{
    if (!enabled || row < 0 || row > 8) return false;
    uint8_t codes[12];
    size_t count = prompt_codes(row,pad,codes);
    int total = 0;
    for (size_t i = 0; i < count; ++i) total += prompt_width(codes[i]);
    int scale = total > right - left && total ? (right - left) * 256 / total : 256;
    HDC dc = context;
    int saved = SaveDC(dc);
    SetBkMode(dc, TRANSPARENT);
    if (g_pFontSmallArial) SelectObject(dc, g_pFontSmallArial);
    SetTextColor(dc, (COLORREF)color);
    for (size_t i = 0; i < count && left < right; ++i) {
        uint8_t code = codes[i];
        int width = prompt_width(code) * scale / 256;
        if (code >= ALTERNATIVE) {
            RECT part = {left,top,left + width,top + 30};
            const char *text = code == COMBINATION ? "+" : code == DOUBLE_TAP ? "2x" : "/";
            DrawTextA(dc,text,-1,&part,DT_SINGLELINE|DT_VCENTER|DT_CENTER|DT_NOPREFIX);
        } else {
            int height = 24 * scale / 256;
            rr95_gamepad_glyphs_badge(dc,code,false,pad->type,
                (RRRect){left,top + (30 - height) / 2,(uint32_t)(width - 5 * scale / 256),(uint32_t)height},false);
        }
        left += width;
    }
    if (saved) RestoreDC(dc, saved);
    return true;
}
