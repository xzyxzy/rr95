#ifndef GRAPHICSUI_H
#define GRAPHICSUI_H

#include "RESTROOM.H"

extern MenuControl g_popupRaceResolution[4], g_popupBikerResolution[3], g_popupVideoMode[4], g_graphicsControls[8];
DWORD __fastcall OpenGraphicsResolutionPopup(MenuControl *pControl);
void __fastcall SetResolutionMode(int nMode);
DWORD __fastcall OpenBikerResolutionPopup(MenuControl *pControl);
void __fastcall SetHiResBikers(int nMode);
DWORD __fastcall OpenVideoModePopup(MenuControl *pControl);
void __fastcall SaveVideoMode(int nMode);

#endif
