#include <windows.h>

// Retail keeps these viewport defaults at 0x00466674..0x0046667f, after the
// binding labels' run and ahead of RENDERLIST.C's race-loop DWORD. This unit
// links after REGKEYS.C, whose key class holds the space, separator and hotkey
// prefix's bytes, so the three words sit at retail. InitializeRenderResources
// (DISPCEL) reads the base width; the height and width have many readers.
// RENDERLIST.C owns the independent race-loop DWORD, not a viewport field.
// GLOBAL: ROADRASH 0x00466674
int g_nViewportBaseWidth = 320;
// GLOBAL: ROADRASH 0x00466678
int g_nViewHeight = 240;
// GLOBAL: ROADRASH 0x0046667c
int g_nViewWidth = 320;
