// RACELOAD.C's uninitialized globals, in retail's order.
#include <windows.h>
#include "../RACEWIRE.H"
#include "../RACEFADE.H"
#include "../RACEINPUT.H"
#include "../RACERCONTROL.H"
#include "../TAPICALL.H"
#include "../MENUINPUT.H"
#include <string.h>
#include "../TILENODE.H"
#include "../HUDDRAW.H"
#include <malloc.h>

// GLOBAL: ROADRASH 0x004c11f4
HGDIOBJ g_pFontNewCourier;
// GLOBAL: ROADRASH 0x004c11f8
HGDIOBJ g_pFontChat;
// GLOBAL: ROADRASH 0x004c1200
signed char g_abNetPaceCorrections[RACER_SLOT_COUNT];
// GLOBAL: ROADRASH 0x004c1210
HGDIOBJ g_pFontBadlocSmall;
