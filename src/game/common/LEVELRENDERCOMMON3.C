// RACELOAD.C/LEVELRENDER.C's uninitialized globals, in retail's common-storage order.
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
#include "../RENDERVIEW.H"

// GLOBAL: ROADRASH 0x004c11e4
int g_nDepthRampLast;
// GLOBAL: ROADRASH 0x004c11e8
int g_nMatteLoadCount;
// GLOBAL: ROADRASH 0x004c11ec
HGDIOBJ g_pFontBadlocMedium;
// GLOBAL: ROADRASH 0x004c11f0
HGDIOBJ g_pFontGapArrow;
