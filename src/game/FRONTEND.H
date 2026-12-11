#ifndef FRONTEND_H
#define FRONTEND_H

#include "SCREENFLOW.H"

extern MenuControl g_characterPickerControls[9], g_streetControls[3], g_klubControls[7], g_olleysControls[7];
extern MenuControl g_ratShowroomControls[6], g_sportShowroomControls[6], g_superShowroomControls[6], g_bikeShowcaseControls[7], g_schmoozeControls[2];
// These addresses are fields of existing blocks, not independent globals.
#define g_dwSelectedBikeLocaleId (g_aMenuScreens[MENU_SCREEN_BIKE].nTextId)
#define g_dwBikeShowcaseMessageFlags (g_aMenuScreens[MENU_SCREEN_BIKE].dwFlags)
#define g_nBikeShowcaseFocus (g_aMenuScreens[MENU_SCREEN_BIKE].nFocus)
extern DWORD g_dwChatCount;
extern MenuControl g_quickChatControls[18];
// SESSIONROSTER.H's values, repeated: including that header changes OnShowroomBikeSelected (CHARMENU.C).
#define NETWORK_CLIENT_COUNT 8
#define SESSION_STRIDE 0x20
#define SESSION_PENDING_ACKS (NETWORK_CLIENT_COUNT * SESSION_STRIDE)
#define SESSION_ROSTER_SIZE (SESSION_PENDING_ACKS + 8)
extern BYTE g_abSessionRoster[SESSION_ROSTER_SIZE];
#if !defined(_WIN64)
#define g_pQuickChatRow (*(MenuControl **)(g_abSessionRoster + SESSION_PENDING_ACKS + 4))
#endif

DWORD __fastcall OnRosterSpacerControl(MenuControl *pControl);
DWORD __fastcall OnSelectRosterRacer(MenuControl *pControl);
DWORD OnKlubSchmooze(void);
DWORD OnChatLeave(void);
DWORD __fastcall OnBuyBike(MenuControl *pControl);
DWORD __fastcall OnLeaveBikeShowcase(MenuControl *pControl);
DWORD __fastcall OnShowroomBikeSelected(MenuControl *pControl);
DWORD __fastcall EditChatMessage(MenuControl *pControl);
DWORD __fastcall SaveChatMessage(MenuControl *pControl);
void __fastcall MarkDialogDirty(MenuControl *pControl);

#endif
