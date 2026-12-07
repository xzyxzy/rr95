#ifndef MENUINPUT_H
#define MENUINPUT_H

#include "MENU.H"

// MENUSCREENS.C includes this header ahead of MainDialogProc's local copy of the guarded ids.
enum {
#ifndef RR_MENU_INPUT_IDS_DEFINED
    MENU_SCREEN_CREDITS = 7,
#endif
    MENU_SCREEN_LOADING = 8,
#ifndef RR_MENU_INPUT_IDS_DEFINED
    MENU_SCREEN_TRACKS = 10,
    MENU_SCREEN_NETWORK_TRACKS = 12,
    MENU_SCREEN_CHAT_MESSAGES = 13,
#endif
    MENU_SCREEN_STREET = 15,
    MENU_SCREEN_RESTROOM = 16,
    MENU_SCREEN_JUKEBOX = 17,
    MENU_SCREEN_INPUT = 18,
    MENU_SCREEN_GRAPHICS = 19,
    MENU_SCREEN_RAT = 21,
    MENU_SCREEN_SPORT = 22,
    MENU_SCREEN_SUPER = 23,
#ifndef RR_MENU_INPUT_IDS_DEFINED
    MENU_SCREEN_BULLETIN = 27,
#endif
    MENU_SCREEN_WRECK = 28,
    MENU_SCREEN_BUST = 29,
    MENU_SCREEN_WIN = 30,
    MENU_SCREEN_LOSE = 31,
    MENU_SCREEN_LEVEL = 32,
#ifndef RR_MENU_INPUT_IDS_DEFINED
    MENU_SCREEN_END_CREDITS = 35,
    CONTROL_CANCEL = 0x8000,
#endif
#ifndef RR_MENU_POPUP_BACKGROUND_DEFINED
    CONTROL_POPUP_BACKGROUND = 0x80000,
#define RR_MENU_POPUP_BACKGROUND_DEFINED
#endif
#ifndef RR_MENU_INPUT_IDS_DEFINED
    CONTROL_CITY = 16,
    CONTROL_SIERRA = 17,
    CONTROL_PENINSULA = 18,
    CONTROL_NAPA = 19,
    CONTROL_PCH = 20
#endif
};
#ifndef RR_MENU_INPUT_IDS_DEFINED
#define RR_MENU_INPUT_IDS_DEFINED
#endif

typedef int (__fastcall *MenuCallback)(MenuControl *);

extern int g_dwCurrentScreen;
extern BYTE g_nDialogCursorDepth;
extern BYTE g_bIsNetworkHost, g_bHasJoinedNetwork, g_bBindingAnyButtonPressed;
extern BYTE g_abLocalPlayer[32];
extern char **g_pLocaleStrings;
extern HWND g_dwMainWindow;
extern int g_nDialogControlBase, g_nDialogLastControl, g_dwDialogControlCount;
extern HWND g_ahDlgWindows[DIALOG_WINDOW_COUNT], g_hPopupPreviousFocus, g_hMousePressedWindow;
extern POINT g_LastCursorScreenPos;
extern MenuControl *g_apDialogControls[DIALOG_WINDOW_COUNT], *g_pFocusedDialogItem;
extern BYTE g_bPopupBoxVisible, g_bAlternateArtwork;

// Shared menu dispatch, text-entry and screen-art interface.
// SendRiderPacket @ 0x004305f0 -- __fastcall(ECX = chat text).
void __fastcall SendRiderPacket(const char *);
// RenderDialogItem @ 0x0041fc90 -- __fastcall(ECX = control, EDX = focused control).
void __fastcall RenderDialogItem(MenuControl *, MenuControl *);
// HandleDialogCommand @ 0x00423200 -- __fastcall(ECX = control).
void __fastcall HandleDialogCommand(MenuControl *);
// HandleDialogKeyboard @ 0x00415bb0 -- __fastcall(ECX = window, EDX = message), key on stack.
void __fastcall HandleDialogKeyboard(HWND, UINT, WPARAM);
// InitializeTextInput @ 0x00415d10 -- __fastcall(ECX = control, EDX = destination), capacity on stack.
void __fastcall InitializeTextInput(MenuControl *, char *, int);
// ArrangeDialogControls @ 0x004224b0 -- __fastcall(ECX = count, EDX = controls), focus on stack.
void __fastcall ArrangeDialogControls(int, MenuControl *, int);
// SelectRiderSlot @ 0x00430690 -- __fastcall(ECX = quick-chat slot).
void __fastcall SelectRiderSlot(UINT);
// GetSceneName @ 0x0041dbc0 -- __fastcall(ECX = screen, EDX = control), returns art name or null.
char *__fastcall GetSceneName(int, const MenuControl *);
// GetResultScreenArtName @ 0x0041d7d0 -- __fastcall(ECX = old screen, EDX = new screen), art index on stack.
char *__fastcall GetResultScreenArtName(int, int, UINT);

void ResetDialogFocus(void);

#endif
