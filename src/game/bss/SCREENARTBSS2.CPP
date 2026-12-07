// SCREENIMAGE.C's uninitialized globals, in retail's order.
extern "C" {
#include "../UIRENDER.H"
#include "../SCRATCH.H"
#include <malloc.h>
#include <string.h>
#include "../SCREENFLOW.H"
#include <stdio.h>
#include <stdlib.h>
#include "../MENUINPUT.H"

// GLOBAL: ROADRASH 0x00485cf0
char g_szChatArtName[MAX_PATH];
// GLOBAL: ROADRASH 0x00485df8
WORD g_awRgb555ToPixel[32768];
// GLOBAL: ROADRASH 0x00495df8
char g_szScreenArtName[MAX_PATH];
}
