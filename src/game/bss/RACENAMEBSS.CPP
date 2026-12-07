// RACENAME.C/TEXVIEW.C's uninitialized globals, in retail's order.
extern "C" {
#include "../TEXTURE.H"
#include <stdlib.h>
#include <conio.h>
#include "../DYNFRAME.H"
#include "../MENU.H"
#include <stdio.h>

// GLOBAL: ROADRASH 0x00484280
TextureRow g_aTextureLeftEdge[TEXTURE_ROW_COUNT];
// GLOBAL: ROADRASH 0x00485900
char g_szPlayerCharacterAkaName[80];
// Shared name-buffer region: FormatNumberedPlayerName starts at +0, and the banner
// formatter starts at +0x20 (0x00485970), ending before the cache at 0x004859c0.
// GLOBAL: ROADRASH 0x00485950
char g_szPlayerNumberName[0x70];
}
