#ifndef SCREENSTATE_H
#define SCREENSTATE_H

#include "MENU.H"

enum { MENU_SCREEN_COUNT = 36 };
#pragma pack(push, 1)
typedef struct MenuScreenState {
    int nCount; // 0x00
    MenuControl *pControls; // 0x04
    int nTextId; // 0x08
    DWORD dwFlags; // 0x0c
    int nFocus; // 0x10
} MenuScreenState;
#pragma pack(pop)
STATIC_ASSERT(sizeof(MenuScreenState) == 0x14, MenuScreenStateSize);

extern MenuScreenState g_aMenuScreens[MENU_SCREEN_COUNT];
#define g_dwActiveDialogId (g_aMenuScreens[0].nTextId)
#define g_dwDialogFlags (g_aMenuScreens[0].dwFlags)

extern MenuControl g_trackPickerControls[6], g_characterPickerControls[9], g_schmoozeControls[2];
extern MenuControl g_LoadingControl, g_WinResultControl;
extern MenuControl g_manoControls[6];
#define g_nLoadingCourse (g_LoadingControl.nNextScreen)
#define g_bManoHostEnabled (g_manoControls[0].bEnabled)
#define g_bManoJoinEnabled (g_manoControls[1].bEnabled)
#define g_bManoBulletinEnabled (g_manoControls[2].bEnabled)
#define g_bManoDisconnectEnabled (g_manoControls[5].bEnabled)

#endif
