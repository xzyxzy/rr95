// PHONEBOOK.C/TAPISESSION.C's uninitialized globals, in retail's order.
extern "C" {
#include <shlobj.h>
#include "../TAPIUI.H"
#include "../PHONEBOOK.H"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// GLOBAL: ROADRASH 0x00482130
PhonebookRecord g_CurrentPhonebookEntry;
// GLOBAL: ROADRASH 0x00482300
DWORD g_dwLineDevConfigSize;
}
