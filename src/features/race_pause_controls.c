#include "race_pause_controls.h"
#include "gamepad_glyphs.h"
#include "ps1_controls.h"
#include "../compat/race_pause_bridge.h"
#include "../compat/race_state.h"
#include "../shim/input_source.h"
#include "../shim/shim.h"
#include "../shim/pad_map.h"
#include "../app/display_strings.h"
#include "INPUT.H"
#include "MENUINPUT.H"

#include <stdio.h>
#include <string.h>

extern DWORD g_dwRaceLoopActive, g_dwGameMode;
extern BYTE g_bGamePaused, g_bDemoMode, g_bRaceMessageIsPinned, g_bChatEscapeConsumed;
extern int g_nCountdownStart, g_nCountdownRemaining;
extern BYTE g_abControlByVk[256];
extern char g_szHudRaceMessage[256];
int __cdecl PauseGameLoop(int choice, const char *format, ...);
void __fastcall DrawTextShadow(HDC dc, const char *text, RECT *rect, UINT format, COLORREF color);

enum { ABORT = 1, RESUME = 2, WAIT = 4 };
static bool focused = true, pad_focused = true, dialog, lan_prompt, policy_race, previous_accelerate, shown_controller;
static uint32_t device, previous_buttons;
static int pending, policy_screen;
static BYTE blocked_keys[256];
static RRPadState current_pad;
static HDC prompt_dc;
static HBITMAP prompt_bitmap;
static HGDIOBJ prompt_original;
static uint32_t *prompt_pixels;
static uint32_t prompt_width_pixels, prompt_height_pixels;
static uint64_t prompt_generation = 1ull << 63;

static void close_lan_prompt(const char *why);

static void clear_layer(void)
{
    if (prompt_dc && prompt_original) SelectObject(prompt_dc, prompt_original);
    if (prompt_bitmap) DeleteObject(prompt_bitmap);
    if (prompt_dc) DeleteDC(prompt_dc);
    prompt_dc = NULL; prompt_bitmap = NULL; prompt_original = NULL; prompt_pixels = NULL;
    prompt_width_pixels = prompt_height_pixels = 0;
}

static bool prepare_layer(HDC game_dc, const RECT *area)
{
    BITMAP bitmap = {0};
    GetObjectA(GetCurrentObject(game_dc, OBJ_BITMAP), sizeof bitmap, &bitmap);
    uint32_t width = bitmap.bmWidth > 1 ? (uint32_t)bitmap.bmWidth : (uint32_t)area->right;
    uint32_t height = bitmap.bmHeight > 1 ? (uint32_t)bitmap.bmHeight : (uint32_t)area->bottom;
    if (!width || !height || width > 4096 || height > 4096) return false;
    if (!prompt_dc || width != prompt_width_pixels || height != prompt_height_pixels) {
        clear_layer();
        BITMAPINFO info = {0};
        info.bmiHeader.biSize = sizeof info.bmiHeader;
        info.bmiHeader.biWidth = (LONG)width;
        info.bmiHeader.biHeight = -(LONG)height;
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        info.bmiHeader.biCompression = BI_RGB;
        prompt_dc = CreateCompatibleDC(NULL);
        prompt_bitmap = CreateDIBSection(prompt_dc, &info, DIB_RGB_COLORS, (void **)&prompt_pixels, NULL, 0);
        if (!prompt_dc || !prompt_bitmap || !prompt_pixels) { clear_layer(); return false; }
        prompt_original = SelectObject(prompt_dc, prompt_bitmap);
        prompt_width_pixels = width; prompt_height_pixels = height;
    }
    GdiFlush();
    memset(prompt_pixels, 0, (size_t)width * height * 4);
    ++prompt_generation;
    return true;
}

static bool lan_prompt_live(void)
{
    if (lan_prompt && (!g_dwRaceLoopActive || g_dwGameMode != GAME_MODE_NETWORK ||
                       g_nGameRaceState != RR95_RACE_ACTIVE || !g_bRaceMessageIsPinned)) lan_prompt = false;
    return lan_prompt;
}

static bool prompt_shown(void)
{
    return (dialog && g_bGamePaused) || lan_prompt_live();
}

void rr95_race_pause_layer(RRPresentation *presentation)
{
    if (!presentation || presentation->menu || !prompt_shown() || !prompt_pixels) return;
    GdiFlush();
    presentation->text_pixels = prompt_pixels;
    presentation->text_width = prompt_width_pixels;
    presentation->text_height = prompt_height_pixels;
    presentation->text_generation = prompt_generation;
    presentation->text_native = true;
}


static const char *const warning[] = {
    "If you quit now, you'll lose the race!\nAre you sure you want to quit?",
    "Wenn du jetzt aufhörst, verlierst du das Rennen!\nWillst du wirklich aufhören?",
    "Si vous quittez maintenant, vous perdez la course !\nVoulez-vous vraiment quitter ?",
    "Se esci ora, perderai la gara!\nVuoi davvero uscire?",
    "¡Si sales ahora, perderás la carrera!\n¿Seguro que quieres salir?",
    "Jos lopetat nyt, häviät kilpailun!\nHaluatko varmasti lopettaa?"
};
static const char *const continues[] = {
    "The race continues.", "Das Rennen läuft weiter.", "La course continue.", "La gara continua.",
    "La carrera continúa.", "Kilpailu jatkuu."
};
static const char *const resume_label[] = {"Resume:", "Weiter:", "Reprendre :", "Riprendi:", "Continuar:", "Jatka:"};
static const char *const quit_label[] = {"Quit:", "Beenden:", "Quitter :", "Esci:", "Salir:", "Lopeta:"};

static unsigned language(void)
{
    unsigned value = rr_display_language();
    return value < 6 ? value : 0;
}

static uint8_t accelerate_binding(void)
{
    return rr95_ps1_controls_enabled() ? rr95_ps1_controls_accelerate_binding() : g_aControlBindings[0];
}

static bool accelerating(const RRPadState *pad)
{
    uint8_t code = accelerate_binding();
    if (!pad->connected || !code || code == RR_JOY_BACK || code == RR_JOY_START) return false;
    RRJoyReading reading;
    rr_joy_from_pad(pad, true, &reading);
    if (code <= RR_JOY_BUTTON_COUNT) return (reading.buttons & RR_JOY_BIT(code)) != 0;
    if (code >= 0x21 && code <= 0x24) return reading.pov == (uint32_t)(code - 0x21) * 9000;
    switch (code) {
    case 0x25: return reading.y <= 0x6fff;
    case 0x26: return reading.x >= 0x8fff;
    case 0x27: return reading.y >= 0x8fff;
    case 0x28: return reading.x <= 0x6fff;
    case 0x29: return reading.r >= 0x8fff;
    case 0x2a: return reading.r <= 0x6fff;
    default: return false;
    }
}

void rr95_race_pause_startup(void)
{
    rr95_race_pause_shutdown();
    focused = pad_focused = true;
}

void rr95_race_pause_shutdown(void)
{
    clear_layer();
    dialog = lan_prompt = policy_race = previous_accelerate = shown_controller = false;
    pending = policy_screen = 0;
    device = previous_buttons = 0;
    memset(&current_pad, 0, sizeof current_pad);
    memset(blocked_keys, 0, sizeof blocked_keys);
}

void rr95_race_pause_focus(bool value)
{
    focused = pad_focused = value;
    policy_race = false;
    pending = 0;
    if (value && dialog) GetKeyboardState(blocked_keys);
}

void rr95_race_pause_pad_focus(bool value)
{
    pad_focused = value;
    policy_race = false;
    pending = 0;
}

static void sync_hints(void)
{
    bool controller = rr_input_source_controller();
    if (shown_controller == controller) return;
    shown_controller = controller;
    if (dialog) shim_log("pause: showing %s hints", controller ? "controller" : "keyboard");
}

void rr95_race_pause_input(const RREvent *event)
{
    if (!pad_focused || !event) return;
    sync_hints();
}

bool rr95_race_pause_pad(const RRPadState *pad, uint32_t *game, uint32_t *capture)
{
    current_pad = *pad;
    if (pad_focused) sync_hints();
    bool race = g_dwRaceLoopActive != 0;
    bool credits = g_dwCurrentScreen == MENU_SCREEN_CREDITS || g_dwCurrentScreen == MENU_SCREEN_END_CREDITS;
    if ((!race && !credits) || (g_bGamePaused && !dialog)) {
        policy_race = false;
        return false;
    }
    *game = g_bGamePaused || rr95_ps1_controls_enabled() ? 0 : 0xffffffffu;
    *capture = 0;
    bool accelerate = accelerating(pad);
    if (!pad_focused || !pad->connected || rr95_gamepad_glyphs_busy() || !policy_race || device != pad->id ||
        policy_screen != g_dwCurrentScreen) {
        previous_buttons = pad->buttons;
        previous_accelerate = accelerate;
        device = pad->id;
        policy_screen = g_dwCurrentScreen;
        policy_race = pad_focused && pad->connected;
        return true;
    }
    uint32_t pressed = pad->buttons & ~previous_buttons;
    bool throttle_press = accelerate && !previous_accelerate;
    previous_buttons = pad->buttons;
    previous_accelerate = accelerate;
    if (credits) {
        if (pressed & ((1u << RR_PAD_START) | (1u << RR_PAD_BACK) | (1u << RR_PAD_SOUTH) | (1u << RR_PAD_EAST))) {
            shim_log("pause: credits skipped with controller");
            PostMessageA(g_dwMainWindow, WM_LBUTTONDOWN, 0, 0);
        }
    } else if (g_bGamePaused) {
        if (pressed & (1u << RR_PAD_BACK)) pending = ABORT;
        else if (pending != ABORT && ((pressed & (1u << RR_PAD_START)) || throttle_press)) pending = RESUME;
    } else if (pressed & (1u << RR_PAD_START)) {
        shim_log("pause: controller pause/demo exit");
        PostMessageA(g_dwMainWindow, WM_KEYUP, VK_ESCAPE, SHIM_KEY_UP_LPARAM);
    } else if ((pressed & (1u << RR_PAD_BACK)) && (g_bDemoMode || !g_dwGameMode || lan_prompt_live())) {
        shim_log("pause: controller quit/demo exit");
        PostMessageA(g_dwMainWindow, WM_KEYUP, VK_BACK, SHIM_KEY_UP_LPARAM);
    } else if (throttle_press && lan_prompt_live()) {
        close_lan_prompt("controller accelerate");
    }
    return true;
}

static void quit_race(void)
{
    lan_prompt = false;
    g_bRaceMessageIsPinned = 0;
    PostQuitMessage(0);
    rr95_race_abandon();
    shim_log("pause: race/demo exited");
}

static void open_lan_prompt(void)
{
    char text[512];
    snprintf(text, sizeof text, "%s\n%s", warning[language()], continues[language()]);
    rr_display_ansi(text, g_szHudRaceMessage, sizeof g_szHudRaceMessage);
    g_bRaceMessageIsPinned = 1;
    lan_prompt = true;
    previous_buttons = current_pad.buttons;
    previous_accelerate = accelerating(&current_pad);
    shim_log("pause: network race quit screen open, the race continues; Backspace/Select quits");
}

static void close_lan_prompt(const char *why)
{
    lan_prompt = false;
    g_bRaceMessageIsPinned = 0;
    shim_log("pause: network race quit screen closed by %s", why);
}

bool rr95_race_pause_holds_message(void) { return lan_prompt_live(); }

void rr95_race_pause_keydown(uintptr_t key, intptr_t data)
{
    if (!focused || !lan_prompt_live() || (data & (1 << 30)) || key >= 256) return;
    if (key == VK_BACK || key == VK_ESCAPE) return;
    uint8_t code = g_abControlByVk[key];
    if (code && code == g_aControlBindings[1]) close_lan_prompt("keyboard accelerate");
}

bool rr95_race_pause_root(uintptr_t key)
{
    if (!g_dwRaceLoopActive || (key != VK_ESCAPE && key != VK_BACK && key != VK_PAUSE)) return false;
    bool demo = g_bDemoMode || !g_dwGameMode;
    if (key == VK_BACK && lan_prompt_live()) {
        quit_race();
        return true;
    }
    if (key == VK_BACK && !demo) return false;
    if (key == VK_ESCAPE && g_bChatEscapeConsumed) {
        g_bChatEscapeConsumed = 0;
        return true;
    }
    if (g_nCountdownStart == g_nCountdownRemaining) return true;
    if (demo) {
        quit_race();
    } else if (g_dwGameMode != GAME_MODE_NETWORK && g_nGameRaceState == RR95_RACE_ACTIVE) {
        if (PauseGameLoop(1, g_pLocaleStrings[316]) == ABORT) quit_race();
    } else if (g_nGameRaceState == RR95_RACE_ACTIVE) {
        if (lan_prompt_live()) close_lan_prompt(key == VK_PAUSE ? "Pause" : "Escape/Start");
        else open_lan_prompt();
    } else if (key == VK_ESCAPE) {
        return false;
    } else g_bRaceMessageIsPinned = 0;
    return true;
}

void rr95_race_pause_begin(int choice, const char *format)
{
    dialog = choice || (g_pLocaleStrings && format == g_pLocaleStrings[317]);
    pending = 0;
    if (!dialog) return;
    if (rr95_ps1_controls_enabled()) rr95_ps1_controls_reset();
    memset(blocked_keys, 0, sizeof blocked_keys);
    GetKeyboardState(blocked_keys);
    previous_buttons = current_pad.buttons;
    previous_accelerate = accelerating(&current_pad);
    rr_display_ansi(warning[language()], g_szHudRaceMessage, sizeof g_szHudRaceMessage);
    shim_log("pause: Escape/Start or Accelerate resumes; Backspace/Select quits");
}

void rr95_race_pause_end(void)
{
    if (dialog && rr95_ps1_controls_enabled()) rr95_ps1_controls_reset();
    dialog = false;
    pending = 0;
}

int rr95_race_pause_poll(void)
{
    int result = dialog ? pending : 0;
    pending = 0;
    if (result) shim_log("pause: controller %s", result == ABORT ? "quit" : "resume");
    return result;
}

bool rr95_race_pause_legacy_pad(void) { return !dialog; }

bool rr95_race_pause_accelerate_press(uintptr_t key)
{
    if (!dialog || !focused || key >= 256 || key == VK_BACK || key == VK_ESCAPE) return false;
    uint8_t code = g_abControlByVk[key];
    if (!code || code != g_aControlBindings[1]) return false;
    shim_log("pause: keyboard accelerate resumes on press");
    return true;
}

int rr95_race_pause_key(int choice, uintptr_t key)
{
    if (!dialog) return choice && key == VK_ESCAPE ? ABORT : RESUME;
    if (key == VK_BACK) return ABORT;
    if (!focused) return WAIT;
    if (key < sizeof blocked_keys && (blocked_keys[key] & 0x80)) {
        blocked_keys[key] = 0;
        return WAIT;
    }
    if (key == VK_ESCAPE || key == VK_PAUSE) return RESUME;
    uint8_t code = key < 256 ? g_abControlByVk[key] : 0;
    return code && code == g_aControlBindings[1] ? RESUME : WAIT;
}

typedef struct PausePrompt { uint8_t code; bool keyboard; } PausePrompt;

static int prompt_width(PausePrompt prompt, RRPadType type, int height)
{
    return rr95_gamepad_glyphs_width(prompt.code, prompt.keyboard, type, (uint32_t)height);
}

static void draw_row(HDC dc, HDC images, const RECT *area, int y, int height, const char *label,
                     const PausePrompt *prompts, int count, RRPadType type, uint32_t color)
{
    char text[64];
    rr_display_ansi(label, text, sizeof text);
    SIZE size = {0};
    GetTextExtentPoint32A(dc, text, (int)strlen(text), &size);
    int gap = height / 3, slash = height / 2;
    int width = size.cx + gap;
    for (int i = 0; i < count; ++i) width += prompt_width(prompts[i], type, height) + (i ? gap * 2 + slash : 0);
    int x = area->left + (area->right - area->left - width) / 2;
    RECT rect = {x, y + (height - size.cy) / 2, x + size.cx + 2, y + height + size.cy};
    DrawTextShadow(dc, text, &rect, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX, color);
    x += size.cx + gap;
    for (int i = 0; i < count; ++i) {
        if (i) {
            x += gap;
            rect = (RECT){x, y + (height - size.cy) / 2, x + slash, y + height + size.cy};
            DrawTextShadow(dc, "/", &rect, DT_CENTER | DT_SINGLELINE | DT_NOPREFIX, color);
            x += slash + gap;
        }
        int icon_width = prompt_width(prompts[i], type, height);
        RRRect badge = {x, y, (uint32_t)icon_width, (uint32_t)height};
        HDC target = dc;
        if (images != dc) {
            /* Text uses HUD coordinates; the separate glyph bitmap uses race pixels. */
            POINT edges[2] = {{x, y}, {x + icon_width, y + height}};
            if (LPtoDP(dc, edges, 2)) {
                badge = (RRRect){edges[0].x, edges[0].y, (uint32_t)(edges[1].x - edges[0].x),
                                 (uint32_t)(edges[1].y - edges[0].y)};
                target = images;
            }
        }
        rr95_gamepad_glyphs_badge(target, prompts[i].code, prompts[i].keyboard, type, badge, false);
        x += icon_width;
    }
}

bool rr95_race_pause_draw(void *context, const RECT *area, unsigned format, uint32_t color)
{
    if (!prompt_shown() || !context || !area) return false;
    HDC dc = context;
    HDC images = prepare_layer(dc, area) ? prompt_dc : dc;
    RECT warning_rect = *area;
    warning_rect.left += 8;
    warning_rect.right -= 8;
    warning_rect.bottom = warning_rect.top;
    RECT measured = warning_rect;
    DrawTextA(dc, g_szHudRaceMessage, -1, &measured, format | DT_CALCRECT);
    warning_rect.bottom = measured.bottom;
    DrawTextShadow(dc, g_szHudRaceMessage, &warning_rect, format, color);
    SIZE metrics = {0};
    GetTextExtentPoint32A(dc, "M", 1, &metrics);
    int height = metrics.cy > 0 ? metrics.cy : 16;
    int y = warning_rect.bottom + height / 2;
    bool controller = rr_input_source_controller() && current_pad.connected;
    PausePrompt resume[2], quit[1];
    int resume_count = 1;
    if (controller) {
        resume[0] = (PausePrompt){RR_JOY_START, false};
        uint8_t code = accelerate_binding();
        if (code && code != RR_JOY_START && code != RR_JOY_BACK) resume[resume_count++] = (PausePrompt){code, false};
        quit[0] = (PausePrompt){RR_JOY_BACK, false};
    } else {
        resume[0] = (PausePrompt){CONTROL_ESCAPE, true};
        uint8_t key = g_aControlBindings[1];
        if (key && key != CONTROL_ESCAPE && key != VK_BACK) resume[resume_count++] = (PausePrompt){key, true};
        quit[0] = (PausePrompt){VK_BACK, true};
    }
    draw_row(dc, images, area, y, height, resume_label[language()], resume, resume_count, current_pad.type, color);
    draw_row(dc, images, area, y + height * 3 / 2, height, quit_label[language()], quit, 1, current_pad.type, color);
    return true;
}
