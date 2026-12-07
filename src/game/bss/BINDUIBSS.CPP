// INPUT.C/DECOMPRESS.C's uninitialized globals, in retail's order.
extern "C" {
#include <windows.h>
#include "../INPUT.H"
#include <stdio.h>
#include <string.h>
#include <process.h>
#include <stdlib.h>

// InitializeDecompressor @ 0x0040e4d0 sets this to min(input size, 0x2000);
// ReadDecompressorInput @ 0x0040e3c0 wraps the byte counter at that limit.
// GLOBAL: ROADRASH 0x00481bc0
DWORD g_dwDecompressReadWrapPoint;
// FormatControlBindingLabel @ 0x0040e7b0 folds label[-7] into 0x00481a08,
// inside the preceding Huffman workspace.
// These are independent buffers, not fields of a shared decoder structure.
// GLOBAL: ROADRASH 0x00481bc8
char g_aszControlLabels[CONTROL_LABEL_COUNT][64];
// GLOBAL: ROADRASH 0x00481e08
MenuControl *g_pRebindingItem;
// GLOBAL: ROADRASH 0x00481e10
JOYCAPS g_JoystickCaps;
}
