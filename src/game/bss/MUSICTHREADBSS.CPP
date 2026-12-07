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
BYTE g_MusicStream[72]; // MUSICTHREAD.C's MusicStream record
// GLOBAL: ROADRASH 0x0047ea38
void *g_pMusicBuffer; // MUSICTHREAD.C's MusicBuffer
}
