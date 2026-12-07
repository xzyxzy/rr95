#include <stdarg.h>
#include <stdio.h>
#include "RACEFADE.H"
#include "SOUND.H"
#include "MIDIPLAY.H"

#include "MENUINPUT.H"
extern int g_nCountdownRemaining;
extern signed char g_bMiniDash;
extern BYTE g_bSnapshotRequest;
extern char g_szHudRaceMessage[256];
void __fastcall CaptureJoystick(HWND, UINT);
void __fastcall ReleaseJoystick(UINT);
void RenderGameScreen(void);
void PauseAudioStreams(void);
void ResumeAudioStreams(void);

extern BYTE g_bGamePaused;
extern BYTE g_bSuppressFramesCatchUp;

enum { PAUSE_ABORT = 1, PAUSE_RESUME = 2, PAUSE_WAIT = 4 };

// PauseGameLoop @ 0x004431d0 -- __cdecl(choice, format, ...).
// Any key-up but F10 (cycles g_bMiniDash) and Print Screen (sets g_bSnapshotRequest) ends the private loop, as does a
// joystick button read on WM_TIMER; with bChoice, Escape aborts. Messages are removed, never dispatched.
// Aborting leaves streams paused and the dim palette installed. Both exits force
// the next game iteration to discard accumulated catch-up ticks.
// FUNCTION: ROADRASH 0x004431d0
int __cdecl PauseGameLoop(int bChoice, const char *pszFormat, ...)
{
    int nResult = PAUSE_WAIT;
    MSG message;
    JOYINFOEX joystick;
    va_list args;

    va_start(args, pszFormat);
    vsprintf(g_szHudRaceMessage, pszFormat, args);
    va_end(args);
    if (g_SoundEffectTable.bMidiLoaded) PauseMidiStream();
    PauseAudioStreams();
    g_bGamePaused = 1;
    if (!g_nCountdownRemaining)
        IDirectDrawPalette_SetEntries(g_pScreenPalette, 0, 0, 256, RACE_DIM_PALETTE);
    CaptureJoystick(g_dwMainWindow, 0);

    do {
        RenderGameScreen();
        while (PeekMessage(&message, 0, 0, 0, PM_REMOVE)) {
            if (message.message == WM_TIMER) {
                joystick.dwSize = sizeof(joystick);
                joystick.dwFlags = JOY_RETURNBUTTONS;
                if (!joyGetPosEx(0, &joystick) && joystick.dwButtons) {
                    nResult = PAUSE_RESUME;
                    break;
                }
            } else if (message.message == WM_KEYUP || message.message == WM_SYSKEYUP) {
                if (message.wParam == VK_F10) {
                    if (++g_bMiniDash > 2) g_bMiniDash = 0;
                } else if (message.wParam == VK_SNAPSHOT) {
                    g_bSnapshotRequest = 1;
                } else {
                    nResult = bChoice ? (message.wParam == VK_ESCAPE ? PAUSE_ABORT : PAUSE_RESUME) : PAUSE_RESUME;
                    break;
                }
            }
        }
    } while (nResult == PAUSE_WAIT);

    ReleaseJoystick(0);
    g_bGamePaused = 0;
    if (nResult == PAUSE_RESUME) {
        if (!g_nCountdownRemaining)
            IDirectDrawPalette_SetEntries(g_pScreenPalette, 0, 0, 256, RACE_FULL_PALETTE);
        ResumeAudioStreams();
        if (g_SoundEffectTable.bMidiLoaded) ResumeMidiStream();
    }
    g_bSuppressFramesCatchUp = 1;
    return nResult;
}
