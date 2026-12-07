// SURFLOCK.C's uninitialized globals, in retail's order.
extern "C" {
#include "../UIRENDER.H"
#include "../SCRATCH.H"
#include <malloc.h>
#include <string.h>

// GLOBAL: ROADRASH 0x00495f00
char g_pBackupBuffer[MAX_PATH];
}
