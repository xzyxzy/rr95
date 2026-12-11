#include "../compat/display_menu_bridge.h"
// Native mixer handlers and their settings/layout tables, 0x00401df0..0x00402370.
#include "MIXERUI.H"
#include "MENU.H"
#include <commctrl.h>

extern HWND g_dwMainWindow;
extern char **g_pLocaleStrings;
extern BYTE g_bSwapSpeakers, g_bMixerHeader;
extern DWORD g_aMixerRows[MIXER_ROW_COUNT][6], g_dwMusicThreadId;
// Slots 3, 6 and 7 are MUSICMSG.H's MUSIC_MSG_VOLUME, MUSIC_MSG_SLIDERS and MUSIC_MSG_MUTE_BOXES; that
// header moves MixerDialogProc.
extern UINT g_auMusicMessageIds[10];
void PushDialogCursor(void);
void PopDialogCursor(void);
void __fastcall SetControlFont(HWND hWnd);

// RestroomOpenSoundMixDialog @ 0x00401df0 -- __fastcall(ECX = unused menu control).
// The original uses the executable's native resource 300, not a MenuControl screen.
// FUNCTION: ROADRASH 0x00401df0
DWORD __fastcall RestroomOpenSoundMixDialog(MenuControl *pControl)
{
    if (rr95_sound_mix_open(pControl)) return 0; PushDialogCursor();
    DialogBoxParam(0, MAKEINTRESOURCE(MIXER_DIALOG_RESOURCE), g_dwMainWindow, MixerDialogProc, 0);
    PopDialogCursor();
    return 0;
}

// MixerDialogProc @ 0x00401e20 -- __stdcall(HWND, message, WPARAM, LPARAM), RET 16.
// Scroll positions are signed 16-bit; command notification codes are unsigned.
// FUNCTION: ROADRASH 0x00401e20
#if defined(_WIN64)
INT_PTR CALLBACK MixerDialogProc(HWND hWnd, UINT uMessage, WPARAM wParam, LPARAM lParam)
#else
BOOL CALLBACK MixerDialogProc(HWND hWnd, UINT uMessage, WPARAM wParam, LPARAM lParam)
#endif
{
    switch (uMessage) {
    case WM_INITDIALOG:
        return SetupMixerDialog(hWnd, wParam, lParam);
    case WM_COMMAND:
        ProcessMixerDialog(hWnd, LOWORD(wParam), (HWND)lParam, HIWORD(wParam));
        return 0;
    case WM_HSCROLL:
        HandleMixerScroll(hWnd, (HWND)lParam, LOWORD(wParam), (short)HIWORD(wParam));
        return 0;
    case WM_VSCROLL:
        HandleMixerScroll(hWnd, (HWND)lParam, LOWORD(wParam), (short)HIWORD(wParam));
        return 0;
    }
    return 0;
}

// SetupMixerDialog @ 0x00401ee0 -- __fastcall(ECX = dialog, EDX = unused WPARAM), stack = unused LPARAM, RET 4.
// The final layout record has id zero and sizes the dialog itself. A leading '+'
// on localized text moves that control up eight pixels and adds eight to its height.
// Local declaration order keeps the row cursor in EBX and layout cursor in EDI.
// FUNCTION: ROADRASH 0x00401ee0
BOOL __fastcall SetupMixerDialog(HWND hWnd, WPARAM wParam, LPARAM lParam)
{
    int nRow;
    struct MixerRow *pRow = (struct MixerRow *)g_aMixerRows[0];
    MixerDialogControl *pControl = g_aMixerDialogLayout;
    HWND hControl;
    int *pControlId;

    do {
        pControlId = &pControl->nControlId;
        hControl = hWnd;
        if (*pControlId) hControl = GetDlgItem(hWnd, *pControlId);
        SetControlFont(hControl);
        if (pControl->wWidth) {
            if (pControl->nTextId) {
                const char *pszText = g_pLocaleStrings[pControl->nTextId];
                if (*pszText == '+') {
                    SetWindowText(hControl, pszText + 1);
                    MoveWindow(hControl, pControl->wX, pControl->wY - 8,
                               pControl->wWidth, pControl->wHeight + 8, 0);
                    ShowWindow(hControl, SW_SHOWNORMAL);
                    continue;
                }
                SetWindowText(hControl, pszText);
            }
            MoveWindow(hControl, pControl->wX, pControl->wY,
                       pControl->wWidth, pControl->wHeight, 0);
            ShowWindow(hControl, SW_SHOWNORMAL);
        } else {
            ShowWindow(hControl, SW_HIDE);
        }
    } while ((pControl++)->nControlId);

    for (nRow = 0; nRow < MIXER_ROW_COUNT; ++nRow) {
        SendMessage(GetDlgItem(hWnd, pRow->nEditId), EM_LIMITTEXT, 3, 0);
        SetDlgItemInt(hWnd, pRow->nEditId, pRow->dwLevel, 0);
        UpdateMixerSlider(GetDlgItem(hWnd, pRow->nSliderId), nRow, 100 - pRow->dwLevel);
        CheckDlgButton(hWnd, pRow->nCheckId, pRow->bMuted);
        ++pRow;
    }
    CheckDlgButton(hWnd, MIXER_SWAP_SPEAKERS_CONTROL, g_bSwapSpeakers);
    return 1;
}

// UpdateMixerSlider @ 0x00402040 -- __fastcall(ECX = slider, EDX = row), stack = position, RET 4.
// FUNCTION: ROADRASH 0x00402040
void __fastcall UpdateMixerSlider(HWND hSlider, int nRow, LPARAM nPosition)
{
    SendMessage(hSlider, TBM_SETRANGE, 1, MAKELONG(0, 100));
    SendMessage(hSlider, TBM_SETPAGESIZE, 0, 10);
    SendMessage(hSlider, TBM_SETSEL, 0, MAKELONG(0, 100));
    if (nRow) SendMessage(hSlider, TBM_SETTICFREQ, 20, 0);
    else SendMessage(hSlider, TBM_SETTICFREQ, 10, 0);
    SendMessage(hSlider, TBM_SETPOS, 1, nPosition);
}

// ProcessMixerDialog @ 0x004020a0 -- __fastcall(ECX = dialog, EDX = id), stack = control, notification, RET 8.
// Only OK commits seven level/mute pairs to the globals and the 64-byte registry image.
// Cancel still asks the music worker to restore the committed volume settings.
// FUNCTION: ROADRASH 0x004020a0
BOOL __fastcall ProcessMixerDialog(HWND hWnd, int nControlId, HWND hControl, int nNotification)
{
    int nRow;
    struct MixerRow *pRow;

    switch (nControlId) {
    default:
        pRow = (struct MixerRow *)g_aMixerRows[0];
        if (nNotification == EN_CHANGE) {
            for (nRow = 0; nRow < MIXER_ROW_COUNT; ++nRow, ++pRow) {
                if (GetDlgItem(hWnd, pRow->nEditId) == hControl) {
                    UINT nLevel = GetDlgItemInt(hWnd, pRow->nEditId, 0, 0);
                    int nPosition = 100 - nLevel;
                    SendMessage(GetDlgItem(hWnd, pRow->nSliderId), TBM_SETPOS, 1, nPosition);
                    break;
                }
            }
        } else if (nNotification == EN_KILLFOCUS) {
            for (nRow = MIXER_ROW_COUNT; nRow; --nRow) {
                if (GetDlgItem(hWnd, pRow->nEditId) == hControl) {
                    SetDlgItemInt(hWnd, pRow->nEditId, 100 - SendMessage(GetDlgItem(hWnd, pRow->nSliderId), TBM_GETPOS, 0, 0), 0);
                }
                ++pRow;
            }
        }
        PostThreadMessage(g_dwMusicThreadId, g_auMusicMessageIds[6], (WPARAM)hWnd, 0);
        break;
    case IDOK: {
        HKEY hKey;
        DWORD adwSettings[16];
        DWORD *pSetting;

        pRow = (struct MixerRow *)g_aMixerRows[0];
        g_bSwapSpeakers = (BYTE)IsDlgButtonChecked(hWnd, MIXER_SWAP_SPEAKERS_CONTROL);
        adwSettings[0] = g_bMixerHeader;
        adwSettings[1] = g_bSwapSpeakers;
        pSetting = adwSettings + 2;
        for (nRow = MIXER_ROW_COUNT; nRow; --nRow) {
            pRow->dwLevel = 100 - SendMessage(GetDlgItem(hWnd, pRow->nSliderId), TBM_GETPOS, 0, 0);
            *pSetting++ = pRow->dwLevel;
            pRow->bMuted = (BYTE)IsDlgButtonChecked(hWnd, pRow->nCheckId);
            *pSetting++ = pRow->bMuted;
            ++pRow;
        }
        if (!RegOpenKeyEx(HKEY_LOCAL_MACHINE, "SOFTWARE\\Electronic Arts\\RoadRash 95", 0, KEY_ALL_ACCESS, &hKey)) {
            RegSetValueEx(hKey, "Mixer", 0, REG_BINARY, (BYTE *)adwSettings, sizeof(adwSettings));
            RegCloseKey(hKey);
        }
    }
    case IDCANCEL:
        PostThreadMessage(g_dwMusicThreadId, g_auMusicMessageIds[3], 0, 0);
        EndDialog(hWnd, nControlId);
        break;
    case MIXER_MASTER_MUTE:
    case MIXER_SONG_MUTE:
        PostThreadMessage(g_dwMusicThreadId, g_auMusicMessageIds[7], (WPARAM)hWnd, 0);
        break;
    case MIXER_SWAP_SPEAKERS_CONTROL:
        break;
    }
    return 1;
}

// HandleMixerScroll @ 0x004022d0 -- __fastcall(ECX = dialog, EDX = slider), stack = code, position, RET 8.
// Only thumb tracking consumes the supplied position; other codes query the slider.
// FUNCTION: ROADRASH 0x004022d0
BOOL __fastcall HandleMixerScroll(HWND hWnd, HWND hSlider, int nCode, LPARAM nPosition)
{
    struct MixerRow *pRow = (struct MixerRow *)g_aMixerRows[0];
    int nRow;

    if (nCode == TB_THUMBTRACK) SendMessage(hSlider, TBM_SETPOS, 1, nPosition);
    else nPosition = SendMessage(hSlider, TBM_GETPOS, 0, 0);
    for (nRow = 0; nRow < MIXER_ROW_COUNT; ++nRow, ++pRow) {
        if (GetDlgItem(hWnd, pRow->nSliderId) == hSlider) {
            SetDlgItemInt(hWnd, pRow->nEditId, 100 - nPosition, 0);
            break;
        }
    }
    PostThreadMessage(g_dwMusicThreadId, g_auMusicMessageIds[6], (WPARAM)hWnd, 0);
    return 1;
}

// LoadMixerSettings @ 0x00402370 -- __fastcall(ECX = registry key).
// Follows the mixer dialog handlers in retail, sharing their seven-row table.
// FUNCTION: ROADRASH 0x00402370
void __fastcall LoadMixerSettings(HKEY hKey)
{
    DWORD nBytes = 64;
    DWORD aValues[16];
    int nCount;
    DWORD *pValue;
    struct MixerRow *pSetting;

    if (!RegQueryValueEx(hKey, "Mixer", 0, 0, (BYTE *)aValues, &nBytes)) {
        pSetting = (struct MixerRow *)g_aMixerRows[0];
        pValue = aValues;
        g_bMixerHeader = (BYTE)*pValue++;
        g_bSwapSpeakers = (BYTE)*pValue++;
        for (nCount = 7; nCount; nCount--) {
            pSetting->dwLevel = *pValue++;
            pSetting->bMuted = (BYTE)*pValue++;
            ++pSetting;
        }
    }
}

// LoadMixerSettings @ 0x00402370 and SetupMixerDialog @ 0x00401ee0 share
// the first initialized-data run, 0x00463030..0x004633df. Native C data
// alignment places the byte defaults four bytes apart and the geometry
// immediately after the seven 0x18-byte mixer rows. Keep the definitions
// after the handlers to preserve their declaration context; the fixed data
// still precedes the pooled registry strings in the compiled object.
// GLOBAL: ROADRASH 0x00463030
BYTE g_bSwapSpeakers = 0;
// GLOBAL: ROADRASH 0x00463034
BYTE g_bMixerHeader = 0;
// GLOBAL: ROADRASH 0x00463038
DWORD g_aMixerRows[MIXER_ROW_COUNT][6] = {
    {3002, 3003, 3004, 3001, 100, 0},
    {3007, 3008, 3009, 3006, 80, 0},
    {3017, 3018, 3019, 3016, 80, 0},
    {3027, 3028, 3029, 3026, 80, 0},
    {3012, 3013, 3014, 3011, 80, 0},
    {3022, 3023, 3024, 3021, 80, 0},
    {3032, 3033, 3034, 3031, 80, 0}
};

// SetupMixerDialog @ 0x00401ee0 walks 0x10-byte records through the zero-id terminator.
// GLOBAL: ROADRASH 0x004630e0
MixerDialogControl g_aMixerDialogLayout[48] = {
    {256, 380, 100, 32, 1, 205},
    {376, 380, 100, 32, 2, 204},
    {8, 20, 118, 48, 3001, 210},
    {50, 72, 30, 20, 3002, 0},
    {46, 92, 41, 256, 3003, 0},
    {16, 352, 108, 18, 3004, 209},
    {84, 74, 16, 20, 3005, 0},
    {128, 20, 118, 48, 3006, 211},
    {170, 72, 30, 20, 3007, 0},
    {166, 92, 41, 80, 3008, 0},
    {136, 172, 108, 18, 3009, 209},
    {204, 74, 16, 20, 3010, 0},
    {128, 200, 118, 48, 3011, 212},
    {170, 252, 30, 20, 3012, 0},
    {166, 272, 41, 80, 3013, 0},
    {136, 352, 108, 18, 3014, 209},
    {204, 254, 16, 20, 3015, 0},
    {248, 20, 118, 48, 3016, 214},
    {290, 72, 30, 20, 3017, 0},
    {286, 92, 41, 80, 3018, 0},
    {256, 172, 108, 18, 3019, 209},
    {324, 74, 16, 20, 3020, 0},
    {248, 200, 118, 48, 3021, 215},
    {290, 252, 30, 20, 3022, 0},
    {286, 272, 41, 80, 3023, 0},
    {256, 352, 108, 18, 3024, 209},
    {324, 254, 16, 20, 3025, 0},
    {368, 20, 118, 48, 3026, 213},
    {410, 72, 30, 20, 3027, 0},
    {406, 92, 41, 80, 3028, 0},
    {376, 172, 108, 18, 3029, 209},
    {444, 74, 16, 20, 3030, 0},
    {368, 200, 118, 48, 3031, 216},
    {410, 252, 30, 20, 3032, 0},
    {406, 272, 41, 80, 3033, 0},
    {376, 352, 108, 18, 3034, 209},
    {444, 254, 16, 20, 3035, 0},
    {16, 372, 110, 40, 3036, 208},
    {6, 13, 2, 401, 3037, 0},
    {126, 13, 2, 401, 3038, 0},
    {366, 13, 2, 361, 3040, 0},
    {486, 13, 2, 361, 3041, 0},
    {7, 12, 481, 2, 3042, 0},
    {127, 192, 361, 2, 3043, 0},
    {246, 13, 2, 361, 3039, 0},
    {127, 372, 361, 2, 3044, 0},
    {7, 412, 121, 2, 3045, 0},
    {70, 12, 500, 456, 0, 82}
};
