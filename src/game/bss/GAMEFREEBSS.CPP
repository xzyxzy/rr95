// Shared locale, palette and screen-saver storage, in retail's order.
extern "C" {
#include <windows.h>
#include "../MENU.H"
#include "../SAVEGAME.H"
#include "../RENDERDD.H"
#include "../UIRENDER.H"
#include "../RACEFADE.H"

// The owned locale string buffer; consumers load one pointer.
// GLOBAL: ROADRASH 0x0049e130
char *g_pszLocaleBuffer;
// GLOBAL: ROADRASH 0x0049e138
PALETTEENTRY g_aInitialBlankPalette[256];
// Saved screen-saver state. SystemParametersInfo writes a four-byte BOOL;
// CleanupGameSubsystems @ 0x00449110 reads it to restore the original setting.
// The retail image initializes this slot to zero.
// GLOBAL: ROADRASH 0x0049e538
BOOL g_bScreenSaverWasActive;
}
