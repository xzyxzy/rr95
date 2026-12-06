#include "VIDEO.H"
#include "MIXERUI.H"
#include "../src/compat/video_bridge.h"
#include "../src/shim/shim.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define REQUIRE(x) do { if (!(x)) { fprintf(stderr, "line %d: %s\n", __LINE__, #x); exit(1); } } while (0)

HWND g_hVideoWindow;
MCIDEVICEID g_dwAviDeviceId;
MCI_DGV_RECT_PARMS g_VideoNaturalRect;
int g_dwVideoMode, g_nVideoDriverOpen, g_nVideoPlayStarted, g_nVideoDestTopOffset;
char **g_pLocaleStrings;
DWORD g_aMixerRows[MIXER_ROW_COUNT][6];
static const char clip[] = "Videos/Start.AVI";
static unsigned step, audio_off;

void __cdecl ShowErrorMessage(const char *title, const char *message, ...)
{
    (void)title; (void)message;
    REQUIRE(0);
}

int rr95_videos_destination(unsigned id, void *rect)
{
    REQUIRE(id == 2 && rect);
    return 0;
}

static MCIERROR WINAPI shim_mciSendCommandA(MCIDEVICEID id, UINT command, DWORD_PTR flags, DWORD_PTR parameter)
{
    const DWORD_PTR callback = (DWORD_PTR)g_hVideoWindow & 0xffff;
    REQUIRE(parameter && step < 11);
#if defined(_WIN64)
    REQUIRE(parameter > UINT32_MAX);
#endif
    if (command == MCI_SET) {
        const MCI_SET_PARMS *set = (const MCI_SET_PARMS *)parameter;
        REQUIRE(id == 2 && step == 7 && flags == (MCI_SET_AUDIO | MCI_SET_OFF) && set->dwAudio == MCI_SET_AUDIO_ALL);
        ++audio_off;
        return 0;
    }
    switch (step++) {
    case 0: {
        MCI_DGV_OPEN_PARMSA *open = (MCI_DGV_OPEN_PARMSA *)parameter;
        REQUIRE(!id && command == MCI_OPEN && flags == MCI_OPEN_TYPE);
        REQUIRE(!strcmp(open->lpstrDeviceType, "avivideo"));
        open->wDeviceID = 1;
        break;
    }
    case 1: {
        MCI_DGV_OPEN_PARMSA *open = (MCI_DGV_OPEN_PARMSA *)parameter;
        REQUIRE(!id && command == MCI_OPEN && flags == (MCI_OPEN_ELEMENT | MCI_DGV_OPEN_WS | MCI_DGV_OPEN_PARENT));
        REQUIRE(open->lpstrElementName == clip && open->hWndParent == g_hVideoWindow);
        open->wDeviceID = 2;
        break;
    }
    case 2:
        REQUIRE(id == 2 && command == MCI_WINDOW && ((MCI_DGV_WINDOW_PARMSA *)parameter)->hWnd == g_hVideoWindow);
        break;
    case 3: {
        MCI_DGV_STATUS_PARMSA *status = (MCI_DGV_STATUS_PARMSA *)parameter;
        REQUIRE(id == 2 && command == MCI_STATUS && flags == MCI_STATUS_ITEM && status->dwItem == MCI_DGV_STATUS_HWND);
        status->dwReturn = (DWORD_PTR)g_hVideoWindow;
        break;
    }
    case 4:
        REQUIRE(id == 2 && command == MCI_WHERE && (void *)parameter == &g_VideoNaturalRect);
        g_VideoNaturalRect.rc = (RECT){0, 0, 16, 8};
        break;
    case 5: {
        RECT rect = ((MCI_DGV_RECT_PARMS *)parameter)->rc;
        REQUIRE(id == 2 && command == MCI_PUT && rect.left == 0 && rect.top == 20);
        REQUIRE(rect.right == 32 && rect.bottom == 16);
        break;
    }
    case 6:
        REQUIRE(id == 2 && command == MCI_CUE && flags == (MCI_DGV_CUE_OUTPUT | MCI_WAIT));
        REQUIRE(((MCI_DGV_CUE_PARMS *)parameter)->dwCallback == callback);
        break;
    case 7:
        REQUIRE(id == 2 && command == MCI_PLAY && flags == MCI_NOTIFY);
        REQUIRE(((MCI_PLAY_PARMS *)parameter)->dwCallback == callback);
        break;
    case 8: REQUIRE(id == 2 && command == MCI_STOP && flags == MCI_WAIT); break;
    case 9: REQUIRE(id == 2 && command == MCI_CLOSE && !flags); break;
    case 10: REQUIRE(id == 1 && command == MCI_CLOSE && !flags); break;
    }
    return 0;
}
SHIM_IMPORT(mciSendCommandA, 16);

static MCIDEVICEID WINAPI shim_mciGetDeviceIDA(LPCSTR name)
{
    REQUIRE(step == 10 && !strcmp(name, "avivideo"));
    return 1;
}
SHIM_IMPORT(mciGetDeviceIDA, 4);

int main(void)
{
    unsigned row;
#if defined(_WIN64)
    g_hVideoWindow = (HWND)(uintptr_t)UINT64_C(0x241000078);
#else
    g_hVideoWindow = (HWND)(uintptr_t)0x41000078;
#endif
    REQUIRE(!PlayVideoSequence(clip, VIDEO_FULLSCREEN));
    REQUIRE(step == 8 && g_nVideoDriverOpen && g_nVideoPlayStarted && g_nVideoDestTopOffset == 20 && !audio_off);
    ShutdownVideoSystem();
    REQUIRE(step == 11 && !g_nVideoDriverOpen && !g_nVideoPlayStarted);
    for (row = 0; row < 2; ++row) {
        step = 0;
        g_aMixerRows[row][5] = 1;
        REQUIRE(!PlayVideoSequence(clip, VIDEO_FULLSCREEN));
        REQUIRE(step == 8 && audio_off == row + 1 && g_nVideoPlayStarted);
        ShutdownVideoSystem();
        REQUIRE(step == 11 && !g_nVideoDriverOpen && !g_nVideoPlayStarted);
        g_aMixerRows[row][5] = 0;
    }
    puts("Game MCI parameters, notification token and lifecycle passed.");
    return 0;
}
