// ASSETPATH.C's uninitialized globals, in retail's order.
extern "C" {
#include <windows.h>
#include <stdio.h>
#include <io.h>

// GLOBAL: ROADRASH 0x0049bed8
char g_szAssetPath[MAX_PATH];
}
