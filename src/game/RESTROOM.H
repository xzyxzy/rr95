#ifndef RESTROOM_H
#define RESTROOM_H

#include "SAVEGAME.H"
#include "SCREENFLOW.H"

extern MenuControl g_restroomControls[RESTROOM_CONTROL_COUNT];
extern MenuControl g_popupGameMode[4], g_popupPlayerLevel[6], g_popupPlayerName[2];
extern void (__fastcall *g_pfnPopupApply)(int);

DWORD __fastcall PopupItemActivate(MenuControl *pControl);
DWORD __fastcall RestroomOpenGameModePopup(MenuControl *pControl);
DWORD __fastcall RestroomOpenPlayerLevelPopup(MenuControl *pControl);
DWORD __fastcall WriteRiderRegistry(MenuControl *pControl);
DWORD __fastcall RestroomOpenPlayerNamePopup(MenuControl *pControl);
DWORD __fastcall RestroomEnterJukebox(MenuControl *pControl);
DWORD __fastcall RestroomOpenSoundMixDialog(MenuControl *pControl);

#endif
