#include "MENUINPUT.H"
#include "../compat/text_entry_bridge.h"
#include <stdio.h>
#include <string.h>
#include "LOBBY.H"

extern char *g_pTextInputDest;
extern UINT g_uTextInputMaxLength;
extern char *g_pTextInputInsertPoint;
extern MenuControl *g_pTextInputControl;
extern char g_szTextInputBuffer[82];
enum { TEXT_INPUT_BUFFER_SIZE = 82 };

// HandleDialogKeyboard @ 0x00415bb0 -- __fastcall(ECX = unused HWND, EDX = message), stack = key, RET 4.
// The trailing '|' occupies one input byte. Only WM_CHAR and WM_KEYDOWN are accepted,
// even though MainDialogProc also forwards the key-up and system-key messages.
// FUNCTION: ROADRASH 0x00415bb0
void __fastcall HandleDialogKeyboard(HWND hWnd, UINT nMessage, WPARAM nKey)
{
    if (nMessage == WM_CHAR) {
        switch (nKey) {
        case VK_BACK:
            if (g_pTextInputInsertPoint > g_szTextInputBuffer) {
                *g_pTextInputInsertPoint = 0;
                *--g_pTextInputInsertPoint = '|';
                RenderDialogItem(g_pTextInputControl, g_pTextInputControl);
            } else {
                MessageBeep(0);
            }
            return;
        case VK_RETURN:
            g_szTextInputBuffer[strlen(g_szTextInputBuffer) - 1] = 0;
            strcpy(g_pTextInputDest, g_szTextInputBuffer);
            break;
        case VK_ESCAPE:
            break;
        default:
            if (strlen(g_szTextInputBuffer) < g_uTextInputMaxLength) {
                *g_pTextInputInsertPoint++ = (char)nKey;
                *g_pTextInputInsertPoint = '|';
                RenderDialogItem(g_pTextInputControl, g_pTextInputControl);
            } else {
                MessageBeep(0);
            }
            return;
        }
        rr95_text_entry(0); g_pTextInputControl->dwDrawFlags = nKey;
        ((MenuCallback)g_pTextInputControl->pCallback)(g_pTextInputControl);
        ShowCursor(1);
        ShowCursor(1);
        PopDialogCursor();
    } else if (nMessage == WM_KEYDOWN && nKey == VK_DELETE) {
        memset(g_szTextInputBuffer, 0, TEXT_INPUT_BUFFER_SIZE);
        g_pTextInputInsertPoint = g_szTextInputBuffer;
        g_szTextInputBuffer[0] = '|';
        RenderDialogItem(g_pTextInputControl, g_pTextInputControl);
    }
}

// InitializeTextInput @ 0x00415d10 -- __fastcall(ECX = control, EDX = destination), stack = capacity, RET 4.
// The cursor is hidden twice in addition to PushDialogCursor; completion undoes both calls.
// FUNCTION: ROADRASH 0x00415d10
void __fastcall InitializeTextInput(MenuControl *pControl, char *pszDestination, int nCapacity)
{
    PushDialogCursor();
    ShowCursor(0);
    ShowCursor(0);
    memset(g_szTextInputBuffer, 0, TEXT_INPUT_BUFFER_SIZE);
    g_pTextInputDest = pszDestination;
    sprintf(g_szTextInputBuffer, "%s|", pszDestination);
    g_pTextInputControl = pControl;
    RenderDialogItem(pControl, pControl);
    g_pTextInputInsertPoint = g_szTextInputBuffer + strlen(pszDestination);
    g_uTextInputMaxLength = nCapacity - 1; rr95_text_entry(1);
}
