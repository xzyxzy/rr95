// LINELOOP.C/PHONEBOOK.C/TAPISESSION.C's uninitialized globals, in retail's order.
extern "C" {
#include <windows.h>
#include <tapi.h>
#include "../TAPICALL.H"
#include "../TAPIDIAL.H"
#include "../PHONEBOOK.H"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../TAPIUI.H"
#include <conio.h>

// GLOBAL: ROADRASH 0x00482020
BYTE g_abLineDeviceRetired[256];
// GLOBAL: ROADRASH 0x00482120
PhonebookNode *g_pPhonebookHead;
// GLOBAL: ROADRASH 0x00482124
int g_nCallStateWaitDone;
// GLOBAL: ROADRASH 0x00482128
int g_nAwaitedLineRequest;
// GLOBAL: ROADRASH 0x0048212c
int g_nLineReplyWaitDone;
}
