// FADEPALETTE.C/RACEFADE.C/TEXTINPUT.C's uninitialized globals, in retail's order.
extern "C" {
#include "../MENUINPUT.H"
#include <stdio.h>
#include <string.h>
#include "../LOBBY.H"
#include "../RACEFADE.H"

// GLOBAL: ROADRASH 0x00482348
char *g_pTextInputInsertPoint;
// GLOBAL: ROADRASH 0x0048234c
MenuControl *g_pTextInputControl;
// GLOBAL: ROADRASH 0x00482350
int g_nPaletteFadeStepsLeft;
// AnimatePaletteFadeOut @ 0x00415e90 walks this scratch palette up to the saved
// timeout at 0x00482758.
// GLOBAL: ROADRASH 0x00482358
PALETTEENTRY g_aFadePalette[RACE_PALETTE_ENTRIES];
}
