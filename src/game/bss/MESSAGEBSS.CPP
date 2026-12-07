// MESSAGE.C's uninitialized globals, in retail's order.
extern "C" {
#include <windows.h>
#include <stdio.h>
#include <stdarg.h>
#include "../PHONEBOOK.H"
#include "../LOBBY.H"

// GLOBAL: ROADRASH 0x0049bfdc
HWND g_hMessageDialog;
}
