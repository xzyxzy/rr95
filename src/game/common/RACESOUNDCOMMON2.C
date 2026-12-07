// SOUND.C's uninitialized globals, in retail's order.
#include <windows.h>
#include <unknwn.h>
#include <mmreg.h>
#include <msacm.h>
#include <string.h>
#include "../SOUNDLOAD.H"
#include "../SOUND.H"
#include "../STREAMCTL.H"

// GLOBAL: ROADRASH 0x004c80a4
IUnknown *g_pRacePrimaryBuffer;
