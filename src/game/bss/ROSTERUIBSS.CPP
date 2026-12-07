// ROSTERUI.C's uninitialized globals, in retail's order.
extern "C" {
#include "../ROSTERUI.H"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <io.h>
#include "../TAPIDIAL.H"
#include <math.h>
#include <ctype.h>

// GLOBAL: ROADRASH 0x00482b70
IpxHostNode *g_pIpxHostHead;
// GLOBAL: ROADRASH 0x00482b74
BYTE g_bHaveIpxHosts;
// GLOBAL: ROADRASH 0x00482b78
RosterNode *g_pSelectedRosterNode;
// GLOBAL: ROADRASH 0x00482b7c
RosterNode *g_pRosterHead;
// GLOBAL: ROADRASH 0x00482b80
int g_nRosterHostFindMode;
// GLOBAL: ROADRASH 0x00482b88
IpxHostRecord g_CurrentIpxHostEdit;
// GLOBAL: ROADRASH 0x00482bf0
HWND g_hRosterListView;
}
