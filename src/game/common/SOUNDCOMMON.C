#include <windows.h>

// Existing unidentified allocation at 0x004c8040, retained by COMMON_KEEP.
// Name-hash order places it after the music format pointer and its 12-byte alignment gap.
// Deleting this allocation shifts every later global.
BYTE g_abUnused4c8040[32];

// SOUND.C's music format storage; the adjacent placeholder retains its unknown identity.
#include <unknwn.h>
#include <mmreg.h>
#include <msacm.h>
#include <string.h>
#include "../SOUNDLOAD.H"
#include "../SOUND.H"
#include "../STREAMCTL.H"

// GLOBAL: ROADRASH 0x004c8030
void *g_pMusicPrimaryFormat;
