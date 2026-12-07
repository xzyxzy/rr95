#include <windows.h>

// Existing unidentified allocation at 0x004c8080, retained by COMMON_KEEP.
// Name-hash order places it after the readiness word and thread handle.
// Deleting this allocation shifts every later global.
BYTE g_abUnused4c8080[8];

// VIDEO.C/MUSICTHREAD.C's startup state; the adjacent placeholder stays unidentified.
#include "../MUSICMSG.H"
#include <mmsystem.h>
#include <unknwn.h>
#include <string.h>
#include <conio.h>
#include "../MENUINPUT.H"

// GLOBAL: ROADRASH 0x004c8078
DWORD g_bDirectSoundReady;
// GLOBAL: ROADRASH 0x004c807c
HANDLE g_hMusicStreamThread;
