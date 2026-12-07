#include <windows.h>

// Existing unidentified allocation at 0x004c8068, retained by COMMON_KEEP.
// Name-hash order places it after the music primary buffer and its four-byte alignment gap.
// Deleting this allocation shifts every later global.
BYTE g_abUnused4c8068[8];

// SOUND.C's primary buffer, also consumed by the music worker; the placeholder stays unidentified.
#include <unknwn.h>
#include <mmreg.h>
#include <msacm.h>
#include <string.h>
#include "../SOUNDLOAD.H"
#include "../SOUND.H"
#include "../STREAMCTL.H"

// GLOBAL: ROADRASH 0x004c8060
IUnknown *g_pMusicPrimaryBuffer;
