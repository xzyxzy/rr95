#include <windows.h>
#include <stdarg.h>
#include <stdio.h>
#include "RESULT.H"
#include "LOBBY.H"

// Window storage is native in GAMEFREE.C. Preserve this declaration's
// position so ShowErrorMessage @ 0x00443120 keeps its code generation.
extern HWND g_dwMainWindow;

char IsRaceActive(void);

// ShowErrorMessage @ 0x00443120 -- __cdecl variadic formatter.
// In a network race (IsRaceActive) it appends to the chat log; otherwise it restores focus around MessageBox.
// FUNCTION: ROADRASH 0x00443120
void __cdecl ShowErrorMessage(const char *pszCaption, const char *pszFormat, ...)
{
    char szMessage[256];
    va_list args;
    HWND hFocus;
    va_start(args, pszFormat);
    vsprintf(szMessage, pszFormat, args);
    va_end(args);
    if (g_bHasJoinedNetwork | g_bIsNetworkHost) {
        if (IsRaceActive()) {
            AppendChatLog(szMessage);
            return;
        }
    }
    hFocus = GetFocus();
    if (!pszCaption) {
        pszCaption = g_pLocaleStrings[371];
    }
    PushDialogCursor();
    MessageBox(g_dwMainWindow, szMessage, pszCaption, MB_ICONEXCLAMATION);
    PopDialogCursor();
    SetFocus(hFocus);
}
