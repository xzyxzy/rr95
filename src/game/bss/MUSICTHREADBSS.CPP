#if defined(_WIN64)
#include "../../compat/music_stream_native.h"
#endif
// MUSICTHREAD.C's uninitialized globals, in retail's order.
extern "C" {
#include <windows.h>
#include "../MUSICMSG.H"
#include <mmsystem.h>
#include <unknwn.h>
#include <string.h>
#include <conio.h>

// GLOBAL: ROADRASH 0x0047e9e8
int g_nStreamingSong;
// GLOBAL: ROADRASH 0x0047e9ec
BYTE g_bMusicOpen;
// GLOBAL: ROADRASH 0x0047e9f0
#if defined(_WIN64)
MusicStream g_MusicStream; // MUSICTHREAD.C's MusicStream record
#else
BYTE g_MusicStream[72]; // MUSICTHREAD.C's MusicStream record
#endif
// GLOBAL: ROADRASH 0x0047ea38
#if defined(_WIN64)
LPDIRECTSOUNDBUFFER g_pMusicBuffer; // MUSICTHREAD.C's MusicBuffer
#else
void *g_pMusicBuffer; // MUSICTHREAD.C's MusicBuffer
#endif
}
