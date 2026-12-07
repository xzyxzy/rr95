#include <windows.h>

#include "../shim/shim.h"
#include "race_close.h"
#include "race_state.h"
#include "HUDDRAW.H"
#include "MENUINPUT.H"

enum { RACE_SCREEN_FIRST = 1, RACE_SCREEN_EXIT = 6 };

extern BYTE g_bGamePaused;
extern int g_nCountdownStart;
extern int g_nCountdownRemaining;

static bool race_quit_sent;
static bool pause_escape_sent;

ShimCloseAction rr95_race_close_hook(void)
{
    if (g_dwCurrentScreen < RACE_SCREEN_FIRST || g_dwCurrentScreen > RACE_SCREEN_EXIT) {
        race_quit_sent = false;
        pause_escape_sent = false;
        return SHIM_CLOSE_NOW;
    }
    if (!g_dwRaceLoopActive || race_quit_sent || g_nCountdownStart == g_nCountdownRemaining) {
        return SHIM_CLOSE_LATER;
    }
    if (g_bGamePaused) {
        if (!pause_escape_sent) {
            pause_escape_sent = true;
            shim_log("closing: leaving the pause through its quit control");
            PostMessageA(g_dwMainWindow, WM_KEYUP, VK_BACK, SHIM_KEY_UP_LPARAM);
        }
        return SHIM_CLOSE_LATER;
    }
    pause_escape_sent = false;
    race_quit_sent = true;
    shim_log("closing: ending the race the way Escape and Quit do");
    PostQuitMessage(0);
    rr95_race_abandon();
    return SHIM_CLOSE_LATER;
}
