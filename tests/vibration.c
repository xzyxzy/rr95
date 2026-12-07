#include "../src/features/vibration.h"
#include "../src/settings/settings_schema.h"
#include "../src/shim/shim.h"
#include "../src/shim/input_source.h"
#include "../src/app/display_strings.h"
#include "INPUT.H"
#include "MENUINPUT.H"
#include "SCREENSTATE.H"
#include "RACERFLOW.H"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)
ShimState g_shim;
MenuControl *g_pRebindingItem;
MenuScreenState g_aMenuScreens[MENU_SCREEN_COUNT];
DWORD g_dwRaceLoopActive = 1;
BYTE g_bGamePaused, g_bDemoMode, g_bRaceOver;
int g_nGameRaceState = 1;
static struct Racer player, opponent;
struct Racer *g_pPlayerRacer = &player;
static RRPadState pad = {.connected = true, .id = 7, .type = RR_PAD_TYPE_PS5};
static uint64_t clock_ms;
static RRStatus backend_status;
static bool fail_save;
static int failures, calls;
static struct { uint32_t id, milliseconds; uint16_t low, high; } last;

RRStatus __real_rr_settings_flush(RRSettings *settings);
RRStatus __wrap_rr_settings_flush(RRSettings *settings)
{
    return fail_save ? RR_ERROR_IO : __real_rr_settings_flush(settings);
}
static uint64_t ticks(RRPlatform *platform) { (void)platform; return clock_ms; }
static RRStatus rumble(RRPlatform *platform, uint32_t id, uint16_t low, uint16_t high, uint32_t milliseconds)
{
    CHECK(platform == g_shim.platform);
    ++calls;
    last.id = id; last.low = low; last.high = high; last.milliseconds = milliseconds;
    if (!pad.connected || id != pad.id) return RR_ERROR_NOT_FOUND;
    return backend_status;
}
static const RRPlatformApi api = {.ticks_ms = ticks, .pad_rumble = rumble};
void shim_log(const char *format, ...) { (void)format; }
void shim_trace(const char *format, ...) { (void)format; }
void __fastcall RefreshDialogFocus(HWND window) { (void)window; }
void __fastcall SetScreenDirty(BYTE flags) { (void)flags; }
int rr95_gamepad_glyphs_begin(MenuControl *control) { (void)control; return 0; }
int __fastcall ApplyControlDefaults(MenuControl *control) { (void)control; return 0; }
struct MenuControl *rr95_display_input_controls(void)
{
    return g_aMenuScreens[MENU_SCREEN_INPUT].pControls ? g_aMenuScreens[MENU_SCREEN_INPUT].pControls : g_inputControls;
}
int __fastcall BeginControlRebind(MenuControl *control);
void EnableControlRebind(void);

static void check_pulse(unsigned strength, unsigned milliseconds)
{
    CHECK(last.id == pad.id && last.low == strength && last.high == strength && last.milliseconds == milliseconds);
}
static void pump(void)
{
    rr_input_source_pad(&pad);
    rr95_vibration_pump(&pad);
}
static void press_pad(void)
{
    RREvent event = {.type = RR_EVENT_PAD_INPUT, .data.pad = {.id = pad.id, .index = RR_PAD_SOUTH, .value = 1}};
    rr_input_source_event(&event);
}
static void throttle(int16_t value)
{
    pad.axes[RR_PAD_RIGHT_TRIGGER] = value;
    pump();
    RREvent event = {.type = RR_EVENT_PAD_INPUT, .data.pad = {pad.id, RR_PAD_RIGHT_TRIGGER, value, true}};
    rr_input_source_event(&event);
}
static void switch_inputs(void)
{
    pump();
    int before = calls;
    CHECK(rr95_vibration_select(true));
    rr95_vibration_contact(&player, 60000, 2000);
    CHECK(calls == before); /* A connected but untouched pad stays silent. */

    RREvent key = {.type = RR_EVENT_KEY_DOWN, .data.key = {.key = RR_KEY_UP}};
    rr_input_source_event(&key);
    pad.axes[RR_PAD_LEFT_X] = 100;
    pump();
    rr95_vibration_surface(&player, 1);
    rr95_vibration_collision(&player, 5, 0, 0);
    rr95_vibration_combat(&opponent, &player);
    CHECK(calls == before);

    clock_ms += 21000;
    throttle(24000);
    rr95_vibration_surface(&player, 1); check_pulse(26000, 150);
    rr95_vibration_contact(&player, 60000, 2000); check_pulse(60000, 2000);
    before = calls;
    rr_input_source_event(&key);
    pump(); check_pulse(0, 0);
    throttle(12000); /* Letting go of the trigger is not picking the controller back up. */
    rr95_vibration_contact(&player, 60000, 2000);
    throttle(0);
    rr95_vibration_surface(&player, 1);
    CHECK(calls == before + 1 && rr95_vibration_enabled());

    press_pad();
    rr95_vibration_combat(&player, &opponent); check_pulse(42000, 400);
    CHECK(rr95_vibration_select(false));
}
static void event_values(void)
{
    rr95_vibration_contact(&player, 16000, 150); check_pulse(16000, 150);
    rr95_vibration_contact(&player, 60000, 2000); check_pulse(60000, 2000);
    rr95_vibration_combat(&player, &opponent); check_pulse(42000, 400);
    rr95_vibration_combat(&opponent, &player); check_pulse(50000, 500);
    rr95_vibration_collision(&player, 5, 0, 0); check_pulse(24560, 250);
    rr95_vibration_collision(&player, 5, 3, 0x10); check_pulse(42560, 250);
    rr95_vibration_collision(&player, 5, 3, 4); check_pulse(34560, 250);
    rr95_vibration_collision(&player, INT_MAX, 0, 0); check_pulse(55000, 250);
    int previous = calls;
    rr95_vibration_collision(&player, 5, 1, 0);
    rr95_vibration_collision(&player, 5, 2, 0);
    rr95_vibration_contact(&opponent, 60000, 2000);
    rr95_vibration_contact(NULL, 60000, 2000);
    rr95_vibration_combat(&opponent, &opponent);
    CHECK(calls == previous);
}
static void rough_ground(void)
{
    rr95_vibration_stop(); calls = 0; clock_ms = 1000;
    rr95_vibration_surface(&opponent, 1); CHECK(!calls);
    rr95_vibration_surface(&player, 0); CHECK(!calls);
    rr95_vibration_surface(&player, 1); check_pulse(26000, 150); CHECK(calls == 1);
    clock_ms += 19999;
    rr95_vibration_surface(&player, 2); CHECK(calls == 2);
    ++clock_ms;
    rr95_vibration_surface(&player, 3); CHECK(calls == 2);
    clock_ms += 10000;
    rr95_vibration_surface(&player, 2); CHECK(calls == 2);
    rr95_vibration_surface(&player, 0);
    rr95_vibration_surface(&player, 1); CHECK(calls == 3);
}
static void lifecycle(void)
{
    rr95_vibration_stop(); calls = 0;
    rr95_vibration_contact(&player, 60000, 2000); CHECK(calls == 1);
    rr95_vibration_pump(&pad); CHECK(calls == 1);
    clock_ms += 1999; rr95_vibration_pump(&pad); CHECK(calls == 1);
    ++clock_ms; rr95_vibration_pump(&pad); CHECK(calls == 2); check_pulse(0, 0);
    rr95_vibration_pump(&pad); CHECK(calls == 2);
    rr95_vibration_contact(&player, 60000, 2000);
    rr95_vibration_focus(false); check_pulse(0, 0);
    int previous = calls;
    rr95_vibration_contact(&player, 60000, 2000); CHECK(calls == previous);
    rr95_vibration_focus(true);
    rr95_vibration_contact(&player, 60000, 2000);
    g_bGamePaused = 1; rr95_vibration_pump(&pad); check_pulse(0, 0);
    previous = calls; rr95_vibration_contact(&player, 60000, 2000); CHECK(calls == previous);
    g_bGamePaused = 0;
    rr95_vibration_contact(&player, 60000, 2000);
    g_bDemoMode = 1; rr95_vibration_pump(&pad); check_pulse(0, 0);
    previous = calls; rr95_vibration_combat(&player, &opponent); CHECK(calls == previous);
    g_bDemoMode = 0;
    rr95_vibration_contact(&player, 60000, 2000);
    g_nGameRaceState = 4; rr95_vibration_pump(&pad); check_pulse(0, 0);
    g_nGameRaceState = 1;
    rr95_vibration_contact(&player, 60000, 2000);
    g_dwRaceLoopActive = 0; rr95_vibration_pump(&pad); check_pulse(0, 0);
    g_dwRaceLoopActive = 1;
    rr95_vibration_contact(&player, 60000, 2000);
    pad.id = 8; pump();
    CHECK(last.id == 7 && !last.low && !last.high);
    previous = calls; pump();
    rr95_vibration_contact(&player, 16000, 150); CHECK(calls == previous);
    pad.type = RR_PAD_TYPE_XBOX;
    press_pad();
    rr95_vibration_contact(&player, 16000, 150); check_pulse(16000, 150);
    pad.connected = false; pump(); CHECK(!last.low && !last.high);
    previous = calls; rr95_vibration_contact(&player, 60000, 2000); CHECK(calls == previous);
    pad.connected = true; pump();
    press_pad();
    backend_status = RR_ERROR_UNSUPPORTED;
    previous = calls; rr95_vibration_contact(&player, 16000, 150); CHECK(calls == previous + 1);
    rr95_vibration_contact(&player, 16000, 150); CHECK(calls == previous + 1);
    ++pad.id; pump(); press_pad();
    rr95_vibration_contact(&player, 16000, 150); CHECK(calls == previous + 2);
    backend_status = RR_OK;
    ++pad.id; pump();
}
static void menu(void)
{
    g_aMenuScreens[MENU_SCREEN_INPUT] = (MenuScreenState){.pControls = g_inputControls, .nCount = CONTROL_CONFIG_COUNT};
    MenuControl original[CONTROL_CONFIG_COUNT]; memcpy(original, g_inputControls, sizeof original);
    rr95_vibration_prepare(MENU_SCREEN_RESTROOM);
    CHECK(g_aMenuScreens[MENU_SCREEN_INPUT].pControls == g_inputControls);
    rr95_vibration_prepare(MENU_SCREEN_INPUT);
    MenuControl *controls = rr95_display_input_controls();
    CHECK(controls != g_inputControls && g_aMenuScreens[MENU_SCREEN_INPUT].nCount == CONTROL_CONFIG_COUNT + 4);
    CHECK(!memcmp(controls, original, sizeof original));
    controls[12].dwCtrlId = 0x7a000000;
    controls[12].bEnabled = true;
    controls[23].dwCtrlId = 0x7a000004;
    controls[23].bEnabled = true;
    rr95_vibration_navigation(MENU_SCREEN_INPUT);
    CHECK(controls[22].nX == 260 && controls[22].nY == 420 && controls[22].nH == 30);
    CHECK(controls[12].abNav[3] == 22 && controls[12].abNav[4] == 22);
    CHECK(controls[22].abNav[2] == 12 && controls[22].abNav[3] == 11 && controls[10].abNav[1] == 22);
    CHECK(BeginControlRebind(&controls[2]) == 0);
    CHECK(g_pRebindingItem == &controls[15] && g_pRebindingItem->bEnabled);
    for (int i = 0; i < 12; ++i) CHECK(!controls[i].bEnabled);
    CHECK(!controls[12].bEnabled && !controls[22].bEnabled && !controls[23].bEnabled);
    EnableControlRebind();
    for (int i = 0; i < 12; ++i) CHECK(controls[i].bEnabled);
    CHECK(!controls[15].bEnabled && controls[12].bEnabled && controls[22].bEnabled && controls[23].bEnabled);
    for (unsigned language = 0; language < 6; ++language) {
        rr95_display_locale_loaded(language == 0 ? 0x409 : language == 1 ? 0x407 : language == 2 ? 0x40c :
                                   language == 3 ? 0x410 : language == 4 ? 0x40a : 0x40b, (void *)1);
        CHECK(rr95_vibration_text(controls[22].dwCtrlId) != NULL);
        CHECK(rr95_vibration_text(controls[22].dwHelpId) != NULL);
    }
    CHECK(rr95_vibration_text(1) == NULL);
    CHECK(!memcmp(g_inputControls, original, sizeof original));
    rr95_vibration_shutdown();
    CHECK(g_aMenuScreens[MENU_SCREEN_INPUT].pControls == g_inputControls);
    CHECK(g_aMenuScreens[MENU_SCREEN_INPUT].nCount == CONTROL_CONFIG_COUNT);
}
int main(int argc, char **argv)
{
    const char *path = argc > 1 ? argv[1] : "vibration-test.ini";
    remove(path);
    RRSettings *settings = NULL;
    CHECK(rr_settings_open(path, &settings) == RR_OK);
    g_shim.platform_api = &api;
    g_shim.platform = (RRPlatform *)&player;
    CHECK(rr95_vibration_startup(settings) && !rr95_vibration_enabled());
    rr95_vibration_contact(&player, 60000, 2000); CHECK(!calls);
    switch_inputs();
    g_dwRaceLoopActive = 0;
    CHECK(rr95_vibration_select(true)); check_pulse(30000, 200);
    int previous = calls; rr95_vibration_pump(&pad); CHECK(calls == previous);
    clock_ms += 200; rr95_vibration_pump(&pad); check_pulse(0, 0);
    g_dwRaceLoopActive = 1;
    event_values(); rough_ground(); lifecycle();
    fail_save = true;
    previous = calls;
    CHECK(!rr95_vibration_select(false) && rr95_vibration_enabled() && calls == previous);
    fail_save = false;
    CHECK(rr95_vibration_select(false) && !rr95_vibration_enabled());
    previous = calls; rr95_vibration_contact(&player, 60000, 2000); CHECK(calls == previous);
    CHECK(rr95_vibration_select(true));
    rr95_vibration_shutdown();
    CHECK(rr_settings_close(settings) == RR_OK);
    CHECK(rr_settings_open(path, &settings) == RR_OK);
    previous = calls;
    CHECK(rr95_vibration_startup(settings) && rr95_vibration_enabled() && calls == previous);
    RRSettingsKey *key = NULL;
    CHECK(rr_settings_open_key(settings, RR_SCHEMA_KEY, false, &key) == RR_OK);
    uint8_t invalid = 2;
    CHECK(rr_settings_set(key, "RR95Vibration", RR_SETTING_BINARY, &invalid, 1) == RR_OK);
    rr_settings_close_key(key);
    CHECK(rr95_vibration_startup(settings) && !rr95_vibration_enabled());
    menu();
    CHECK(rr_settings_close(settings) == RR_OK);
    remove(path);
    puts("Vibration pulses, mid-race input switching, rough-ground limit, settings, lifecycle and Configure Input checked.");
    return failures ? 1 : 0;
}
