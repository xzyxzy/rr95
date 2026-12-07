// TEXTINPUT.C's uninitialized globals, in retail's order.
extern "C" {
#include "../MENUINPUT.H"
#include <stdio.h>
#include <string.h>
#include "../LOBBY.H"

// GLOBAL: ROADRASH 0x00482340
char *g_pTextInputDest;
// GLOBAL: ROADRASH 0x00482344
UINT g_uTextInputMaxLength;
}
