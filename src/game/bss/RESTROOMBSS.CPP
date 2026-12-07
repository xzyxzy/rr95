// RESTROOM.C's uninitialized globals, in retail's order.
extern "C" {
#include "../RESTROOM.H"
#include <string.h>
#include "../PHONEBOOK.H"
#include "../RESULT.H"
#include "../JUKEBOX.H"
#include "../LOBBY.H"
#include "../UIRENDER.H"
#include <stdio.h>
#include "../MUSICMSG.H"
#include "../GRAPHICSUI.H"
#include "../VIDEO.H"
#include "../SAVEGAME.H"
#include "../SCREENFLOW.H"

// Each label occupies the 32 bytes before the adjacent file-dialog/apply storage.
// GLOBAL: ROADRASH 0x0049e018
char g_szDuelVideoLabel[32];
// GLOBAL: ROADRASH 0x0049e038
OPENFILENAME g_SaveFileDialog;
}
