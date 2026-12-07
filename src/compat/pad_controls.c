#include <windows.h>

#include "../shim/shim.h"
#include "../shim/pad_map.h"
#include "pad_controls.h"
#include "../features/gamepad_glyphs.h"
#include "../features/ps1_controls.h"
#include "../features/race_pause_controls.h"
#include "../features/cd_player.h"
#include "../features/taunt.h"
#include "HUDDRAW.H"
#include "INPUT.H"
#include "MENUINPUT.H"

enum { RELEASE_BEFORE_RESUME_MS = 100 };

extern BYTE g_aJoystickDefaultBindings[CONTROL_BINDING_COUNT * sizeof(ControlBinding)];
extern BYTE g_aKeyboardDefaultBindings[CONTROL_BINDING_COUNT * sizeof(ControlBinding)];
extern BYTE g_bGamePaused;

static uint32_t previous;
static bool was_paused;
static bool hide_until_released;
static uint64_t released_at;

void rr95_pad_install_defaults(void)
{
    for (int slot = 0; slot < CONTROL_BINDING_COUNT; ++slot) {
        g_aJoystickDefaultBindings[slot * 2] = rr_pad_default_joystick[slot];
        g_aJoystickDefaultBindings[slot * 2 + 1] = g_aKeyboardDefaultBindings[slot * 2 + 1];
    }
    if (rr_pad_apply_default_bindings(g_aControlBindings)) {
        shim_log("pad: built-in controls take the 30th Anniversary Edition pad layout");
    }
}

static void post_escape_up(const char *why)
{
    shim_log("pad: %s, sending Escape", why);
    PostMessageA(g_dwMainWindow, WM_KEYUP, VK_ESCAPE, SHIM_KEY_UP_LPARAM);
}

static bool rebinding(void)
{
    return g_pRebindingItem && g_pRebindingItem->bEnabled;
}

ShimPadView rr95_pad_policy(const RRPadState *pad, uint32_t buttons)
{
    ShimPadView view = {0xffffffffu, RR_JOY_BIT(RR_JOY_A)};
    if (g_shim.modal_panel) {
        /* The panel owns ordered presses, including Back, in either controller layout. */
        previous = buttons;
        rr95_ps1_controls_consume_pad(pad);
        return (ShimPadView){0, 0};
    }
    if (rr95_race_pause_pad(pad, &view.game_buttons, &view.capture_buttons)) {
        rr95_ps1_controls_consume_pad(pad);
        previous = buttons;
        was_paused = false;
        return view;
    }
    if (rr95_ps1_controls_policy(pad, &view.game_buttons, &view.capture_buttons)) {
        previous = buttons;
        was_paused = false;
        return view;
    }
    uint32_t pressed = buttons & ~previous;
    previous = buttons;
    if (rr95_gamepad_glyphs_busy() || rr95_taunt_busy() || rr95_cd_player_capturing()) {
        view.game_buttons = view.capture_buttons = 0;
        return view;
    }
    if (!pad->connected) {
        return view;
    }
    if (g_bGamePaused) {
        uint64_t now = g_shim.platform_api->ticks_ms(g_shim.platform);
        if (!was_paused) {
            was_paused = true;
            hide_until_released = true;
            released_at = 0;
        }
        if (hide_until_released) {
            view.game_buttons = 0;
            if (buttons) {
                released_at = 0;
            } else if (!released_at) {
                released_at = now;
            } else if (now - released_at >= RELEASE_BEFORE_RESUME_MS) {
                hide_until_released = false;
                shim_log("pad: paused, A, B or Start continues and X quits");
            }
            return view;
        }
        view.game_buttons = RR_JOY_BIT(RR_JOY_A) | RR_JOY_BIT(RR_JOY_B) | RR_JOY_BIT(RR_JOY_START);
        if (pressed & RR_JOY_BIT(RR_JOY_X)) {
            post_escape_up("X while paused");
        }
        return view;
    }
    was_paused = false;
    if (g_dwRaceLoopActive) {
        if (pressed & RR_JOY_BIT(RR_JOY_START)) {
            post_escape_up("Start in a race");
        }
        return view;
    }
    if ((pressed & (RR_JOY_BIT(RR_JOY_B) | RR_JOY_BIT(RR_JOY_BACK))) && !rebinding() &&
        g_shim.inject_key && g_shim.window) {
        shim_log("pad: %s in a menu, sending Escape", pressed & RR_JOY_BIT(RR_JOY_B) ? "B" : "Back");
        g_shim.inject_key(g_shim.platform, g_shim.window, RR_KEY_ESCAPE, true, true);
        g_shim.inject_key(g_shim.platform, g_shim.window, RR_KEY_ESCAPE, false, true);
    }
    return view;
}
