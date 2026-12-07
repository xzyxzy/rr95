// COURSE.C/RANDOM.C's uninitialized globals, in retail's order.
extern "C" {
#include <windows.h>
#include <stdlib.h>
#include "../MENU.H"
#include "../ASSETTAB.H"
#include "../RENDERREC.H"
#include "../RENDERVIEW.H"

// GLOBAL: ROADRASH 0x0049bce8
int g_dwFixedRandomSeed;
// GLOBAL: ROADRASH 0x0049bcec
void *g_pGlobalRscArchive;
// GLOBAL: ROADRASH 0x0049bcf0
void *g_pCourseArchive;
}
