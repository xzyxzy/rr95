#ifndef MIXERUI_H
#define MIXERUI_H

#include <windows.h>

#ifndef STATIC_ASSERT
#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
#define STATIC_ASSERT(cond, name) _Static_assert(cond, #name)
#else
#define STATIC_ASSERT(cond, name) typedef char name[(cond) ? 1 : -1]
#endif
#endif

enum {
    MIXER_ROW_COUNT = 7,
    MIXER_DIALOG_RESOURCE = 300,
    MIXER_MASTER_MUTE = 3004,
    MIXER_SONG_MUTE = 3009,
    MIXER_SWAP_SPEAKERS_CONTROL = 3036
};

// A g_aMixerRows row: the edit, slider, mute check box and caption ids, the level and the mute flag.
struct MixerRow {
    int nEditId;      // 0x00
    int nSliderId;    // 0x04
    int nCheckId;     // 0x08
    DWORD dwLabelId;  // 0x0c, the caption control, 3001 for "Master volume"; never read
    DWORD dwLevel;    // 0x10
    BYTE bMuted;      // 0x14
    BYTE abPad15[3];  // 0x15
};

#pragma pack(push, 1)
typedef struct MixerDialogControl {
    WORD wX; // 0x00
    WORD wY; // 0x02
    WORD wWidth; // 0x04
    WORD wHeight; // 0x06
    int nControlId; // 0x08
    int nTextId; // 0x0c
} MixerDialogControl;
#pragma pack(pop)
STATIC_ASSERT(sizeof(MixerDialogControl) == 0x10, MixerDialogControlSize);

extern DWORD g_aMixerRows[MIXER_ROW_COUNT][6];
extern MixerDialogControl g_aMixerDialogLayout[48];
#if defined(_WIN64)
INT_PTR CALLBACK MixerDialogProc(HWND hWnd, UINT uMessage, WPARAM wParam, LPARAM lParam);
#else
BOOL CALLBACK MixerDialogProc(HWND hWnd, UINT uMessage, WPARAM wParam, LPARAM lParam);
#endif
BOOL __fastcall SetupMixerDialog(HWND hWnd, WPARAM wParam, LPARAM lParam);
void __fastcall UpdateMixerSlider(HWND hSlider, int nRow, LPARAM nPosition);
BOOL __fastcall ProcessMixerDialog(HWND hWnd, int nControlId, HWND hControl, int nNotification);
BOOL __fastcall HandleMixerScroll(HWND hWnd, HWND hSlider, int nCode, LPARAM nPosition);

#endif
