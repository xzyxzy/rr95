#include <windows.h>
#include <stdio.h>
#include <stdarg.h>
#include "PHONEBOOK.H"
#include "LOBBY.H"

extern HWND g_dwMainWindow, g_hMessageDialog;
BOOL CALLBACK MessageDialogProc(HWND hWnd, UINT nMessage, WPARAM wParam, LPARAM lParam);

enum { MESSAGE_DIALOG_TEMPLATE = 200, MESSAGE_TEXT_CONTROL = 4007,
       MESSAGE_CANCEL_CONTROL = 3, MESSAGE_TIMER = 13,
       MESSAGE_CANCEL_RESULT = 2, MESSAGE_TIMEOUT_RESULT = 4 };

extern BYTE g_abMessageDialogBuffer[256];

// ShowMessageDialog @ 0x00443410 -- __cdecl variadic; restores the previous focus after modal teardown.
// FUNCTION: ROADRASH 0x00443410
int __cdecl ShowMessageDialog(BYTE bCancelable, const char *pszFormat, ...)
{
    HWND hFocus = GetFocus();
    int nResult;
    va_list args;

    va_start(args, pszFormat);
    vsprintf((char *)g_abMessageDialogBuffer + 1, pszFormat, args);
    va_end(args);
    g_abMessageDialogBuffer[0] = bCancelable;
    PushDialogCursor();
    nResult = DialogBoxParam(0, MAKEINTRESOURCE(MESSAGE_DIALOG_TEMPLATE), g_dwMainWindow,
                             (DLGPROC)MessageDialogProc, (LPARAM)g_abMessageDialogBuffer);
    KillTimer(g_hMessageDialog, MESSAGE_TIMER);
    g_hMessageDialog = 0;
    PopDialogCursor();
    SetFocus(hFocus);
    return nResult;
}

// MessageDialogProc @ 0x00443490 -- __stdcall dialog callback, RET 0x10.
// WM_COMMAND compares all of wParam; any WM_TIMER ends the published dialog with result 4.
// FUNCTION: ROADRASH 0x00443490
BOOL CALLBACK MessageDialogProc(HWND hWnd, UINT nMessage, WPARAM wParam, LPARAM lParam)
{
    BYTE bCancelable;
    const char *pszText;
    HWND hControl;

    switch (nMessage) {
    case WM_INITDIALOG:
        pszText = (const char *)lParam;
        bCancelable = *pszText;
        g_hMessageDialog = hWnd;
        MoveWindow(hWnd, 224, 208, 192, 84, 0);
        hControl = GetDlgItem(hWnd, MESSAGE_TEXT_CONTROL);
        SetControlFont(hControl);
        SetWindowText(hControl, pszText + 1);
        if (bCancelable) {
            MoveWindow(hControl, 0, 8, 192, 40, 1);
            hControl = GetDlgItem(hWnd, MESSAGE_CANCEL_CONTROL);
            SetControlFont(hControl);
            SetWindowText(hControl, g_pLocaleStrings[204]);
            MoveWindow(hControl, 48, 48, 96, 24, 1);
            ShowWindow(hControl, SW_SHOWNORMAL);
        } else {
            MoveWindow(hControl, 0, 32, 192, 84, 1);
            ShowWindow(GetDlgItem(hWnd, MESSAGE_CANCEL_CONTROL), SW_HIDE);
            SetTimer(g_hMessageDialog, MESSAGE_TIMER, 5000, 0);
        }
        return 1;
    case WM_COMMAND:
        if (wParam == MESSAGE_CANCEL_CONTROL) EndDialog(hWnd, MESSAGE_CANCEL_RESULT);
        return 1;
    case WM_TIMER:
        return EndDialog(g_hMessageDialog, MESSAGE_TIMEOUT_RESULT);
    }
    return 0;
}

extern HWND g_hMessageDialog;

// EndMessageDialog @ 0x004435f0 -- __fastcall(ECX = dialog result).
// FUNCTION: ROADRASH 0x004435f0
void __fastcall EndMessageDialog(int nResult)
{
    if (g_hMessageDialog) EndDialog(g_hMessageDialog, nResult);
}
