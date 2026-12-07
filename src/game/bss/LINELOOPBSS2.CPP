// LINELOOP.C's uninitialized globals, in retail's order.
extern "C" {
#include <windows.h>
#include "../TAPIUI.H"
#include <conio.h>

// GLOBAL: ROADRASH 0x00482304
int g_nLineRequestResult;
// GLOBAL: ROADRASH 0x00482308
int g_nCallStateChanged;
// GLOBAL: ROADRASH 0x0048230c
int g_nLineReplyReceived;
}
