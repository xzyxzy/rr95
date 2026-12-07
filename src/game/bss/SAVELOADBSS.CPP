// SAVELOAD.C's uninitialized globals, in retail's order.
extern "C" {
#include "../SAVEGAME.H"
#include <string.h>
#include "../SOUNDLOAD.H"
#include <windows.h>
#include "../NETSESSION.H"
#include "../PHONEFMT.H"

// GLOBAL: ROADRASH 0x00497090
DWORD g_aSaveFileImage[SAVE_IMAGE_WORDS];
}
