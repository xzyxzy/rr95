#include "vibration.h"
#include "../settings/feature_flags.h"
#include "../shim/shim.h"
#include "../shim/input_source.h"
#include "../app/display_strings.h"
#include "../compat/display_menu_bridge.h"
#include "INPUT.H"
#include "MENUINPUT.H"
#include "SCREENSTATE.H"
#include "RACERFLOW.H"

#include <stdio.h>
#include <string.h>

/* Anniversary: pulse 00462d20, collision 00412d80, throw 00414320,
 * combat 00418d10, rough surface 0044bf90, toggle 00420600. */
enum { LABEL_VIBRATION = 0x7a000002, HELP_VIBRATION, CLASSIC_ROW = 12,
       VIBRATION_ROW = CONTROL_CONFIG_COUNT, PORT_ROWS = 4, ROUGH_LIMIT_MS = 20000 };
static RRSettings *store;
static bool enabled, focused = true, preview, rough, menu_installed;
static uint32_t device, observed_device, failed_device;
static uint64_t until, rough_since;
static MenuControl input[CONTROL_CONFIG_COUNT + PORT_ROWS];
static MenuScreenState original_screen;
static char label_text[128], help_text[256];

extern struct Racer *g_pPlayerRacer;
extern DWORD g_dwRaceLoopActive;
extern BYTE g_bGamePaused, g_bDemoMode, g_bRaceOver;
extern int g_nGameRaceState;
void __fastcall SetScreenDirty(BYTE flags);

static uint64_t now_ms(void)
{
    return g_shim.platform && g_shim.platform_api ? g_shim.platform_api->ticks_ms(g_shim.platform) : GetTickCount64();
}
static bool racing(void)
{
    return g_dwRaceLoopActive && g_nGameRaceState == 1 && !g_bGamePaused && !g_bDemoMode && !g_bRaceOver;
}
static void clear_pulse(void)
{
    if (device && g_shim.platform && g_shim.platform_api && g_shim.platform_api->pad_rumble)
        g_shim.platform_api->pad_rumble(g_shim.platform, device, 0, 0, 0);
    device = 0;
    until = 0;
    preview = false;
}
void rr95_vibration_stop(void)
{
    clear_pulse();
    rough = false;
    rough_since = 0;
}
static void pulse(uint16_t strength, uint32_t milliseconds, bool confirmation)
{
    if (!enabled || !focused || (!confirmation && !racing()) || !g_shim.platform ||
        !g_shim.platform_api || !g_shim.platform_api->pad_rumble) return;
    uint32_t id = rr_input_source_active_pad();
    if (!id) return;
    if (observed_device != id) {
        rr95_vibration_stop();
        observed_device = id;
        failed_device = 0;
    }
    if (id == failed_device) return;
    if (device && device != id) clear_pulse();
    RRStatus status = g_shim.platform_api->pad_rumble(g_shim.platform, id, strength, strength, milliseconds);
    if (status != RR_OK) {
        if (status != RR_ERROR_NOT_FOUND) {
            failed_device = id;
            shim_log("vibration: controller rumble unavailable (status %d)", (int)status);
        }
        return;
    }
    device = id;
    until = now_ms() + milliseconds;
    preview = confirmation;
    shim_trace("vibration: %u for %u ms", (unsigned)strength, (unsigned)milliseconds);
}
bool rr95_vibration_startup(RRSettings *settings)
{
    rr95_vibration_stop();
    store = settings;
    enabled = false;
    focused = true;
    observed_device = failed_device = 0;
    return rr_feature_flag_load(settings, "RR95Vibration", &enabled);
}
bool rr95_vibration_enabled(void) { return enabled; }
bool rr95_vibration_select(bool value)
{
    if (!rr_feature_flag_save(store, "RR95Vibration", value)) return false;
    rr95_vibration_stop();
    enabled = value;
    shim_log("vibration: %s", value ? "on" : "off");
    if (value) pulse(30000, 200, true);
    return true;
}
void rr95_vibration_focus(bool value)
{
    focused = value;
    if (!value) rr95_vibration_stop();
}
void rr95_vibration_pump(const RRPadState *pad)
{
    uint32_t id = pad && pad->connected ? pad->id : 0;
    if (id != observed_device) {
        rr95_vibration_stop();
        observed_device = id;
        failed_device = 0;
    }
    if (!id || id != rr_input_source_active_pad() || !enabled || !focused || (!preview && !racing())) {
        rr95_vibration_stop();
        return;
    }
    if (device && now_ms() >= until) clear_pulse();
}
void rr95_vibration_contact(void *bike, uint16_t strength, uint32_t milliseconds)
{
    if (bike && bike == g_pPlayerRacer) pulse(strength, milliseconds, false);
}
void rr95_vibration_collision(void *bike, int damage, int reason, uint32_t kind)
{
    if (reason != 0 && reason != 3) return;
    uint64_t strength = (uint64_t)(damage > 0 ? damage : 0) * 512 +
        (kind & 0x10 ? 40000u : kind & 0x2c ? 32000u : 22000u);
    rr95_vibration_contact(bike, (uint16_t)(strength > 55000 ? 55000 : strength), 250);
}
void rr95_vibration_combat(void *attacker, void *victim)
{
    if (attacker && attacker == g_pPlayerRacer) pulse(42000, 400, false);
    else if (victim && victim == g_pPlayerRacer) pulse(50000, 500, false);
}
void rr95_vibration_surface(void *entity, int surface)
{
    struct Racer *bike = entity;
    if (!bike || bike != g_pPlayerRacer || !enabled || !focused || !racing()) return;
    if (!surface || !rr_input_source_active_pad()) { rough = false; return; }
    if (!rough) { rough = true; rough_since = now_ms(); }
    if (now_ms() - rough_since < ROUGH_LIMIT_MS) pulse(26000, 150, false);
}

static int __fastcall toggle(MenuControl *control)
{
    (void)control;
    if (!rr95_vibration_select(!enabled)) shim_log("vibration: could not save setting, previous choice kept");
    RefreshDialogFocus(NULL);
    SetScreenDirty(2);
    return 0;
}
void rr95_vibration_prepare(int screen)
{
    if (screen != MENU_SCREEN_INPUT) return;
    if (!menu_installed) {
        original_screen = g_aMenuScreens[MENU_SCREEN_INPUT];
        memcpy(input, g_inputControls, sizeof g_inputControls);
        menu_installed = true;
    }
    g_aMenuScreens[MENU_SCREEN_INPUT].pControls = input;
    g_aMenuScreens[MENU_SCREEN_INPUT].nCount = CONTROL_CONFIG_COUNT + PORT_ROWS;
    HWND window = input[VIBRATION_ROW].hWnd;
    input[VIBRATION_ROW] = (MenuControl){
        .hWnd = window, .dwCtrlId = LABEL_VIBRATION, .dwHelpId = HELP_VIBRATION,
        .nX = 260, .nY = 420, .nW = 360, .nH = 30,
        .abNav = {10,VIBRATION_ROW,CLASSIC_ROW,11,11,CLASSIC_ROW,0,0},
        .bEnabled = true, .pCallback = (void *)toggle
    };
}
void rr95_vibration_navigation(int screen)
{
    if (screen != MENU_SCREEN_INPUT || !menu_installed) return;
    input[CLASSIC_ROW].abNav[3] = input[CLASSIC_ROW].abNav[4] = VIBRATION_ROW;
    input[10].abNav[1] = VIBRATION_ROW;
}
void rr95_vibration_rebind(bool capturing)
{
    if (!menu_installed) return;
    input[CLASSIC_ROW].bEnabled = !capturing;
    for (int i = VIBRATION_ROW; i < CONTROL_CONFIG_COUNT + PORT_ROWS; ++i) if (input[i].dwCtrlId) input[i].bEnabled = !capturing;
}
char *rr95_vibration_text(uint32_t id)
{
    static const char *const names[] = {"Vibration: %s", "Vibration: %s", "Vibrations : %s",
        "Vibrazione: %s", "Vibración: %s", "Värinä: %s"};
    static const char *const help[] = {
        "Controller vibration for rough ground, collisions, hits and crashes. Works with either control layout.",
        "Controller-Vibration bei unebenem Boden, Kollisionen, Treffern und Stürzen. Für beide Steuerungsarten.",
        "Vibrations sur terrain accidenté, lors des collisions, coups et chutes. Pour les deux commandes.",
        "Vibrazioni su terreno sconnesso, collisioni, colpi e cadute. Per entrambi i comandi.",
        "Vibración en terreno irregular, colisiones, golpes y caídas. Para ambos controles.",
        "Ohjaimen värinä epätasaisella maalla, törmäyksissä, iskuissa ja kaatumisissa. Molemmille ohjaustavoille."
    };
    unsigned language = rr_display_language();
    if (language >= 6) language = 0;
    if (id == HELP_VIBRATION) {
        rr_display_ansi(help[language], help_text, sizeof help_text);
        return help_text;
    }
    if (id != LABEL_VIBRATION) return NULL;
    char format[128];
    rr_display_ansi(names[language], format, sizeof format);
    snprintf(label_text, sizeof label_text, format, rr_display_text(enabled ? RR_TEXT_ON : RR_TEXT_OFF));
    return label_text;
}
void rr95_vibration_shutdown(void)
{
    rr95_vibration_stop();
    if (menu_installed) {
        int focus = g_aMenuScreens[MENU_SCREEN_INPUT].nFocus;
        g_aMenuScreens[MENU_SCREEN_INPUT] = original_screen;
        if (focus < CONTROL_CONFIG_COUNT) g_aMenuScreens[MENU_SCREEN_INPUT].nFocus = focus;
    }
    menu_installed = false;
    store = NULL;
    enabled = false;
    observed_device = failed_device = 0;
}
