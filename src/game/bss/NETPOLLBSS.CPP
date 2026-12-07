// NETACK.C/NETXMIT.C/RXSTATE.CPP/RXTYPE.CPP/TIMER.C's uninitialized globals, in retail's order.
extern "C" {
#include <windows.h>
#include <string.h>
#include <stdlib.h>
#include "../NETFRAME.H"
#include "../NETXMIT.H"
#include "../NETSESSION.H"
#include <time.h>
#include <mmsystem.h>
#include "../SESSIONROSTER.H"

// The network timeout in timer ticks, seconds times 30, initially zero in the retail
// image. Kept unsigned to match the existing caller declaration and preserve the
// low-dword product for all inputs.
// GLOBAL: ROADRASH 0x004977c8
DWORD g_dwNetworkIdleTimeoutTicks;
// GLOBAL: ROADRASH 0x004977cc
DWORD DAT_004977cc;
// GLOBAL: ROADRASH 0x004977d0
char g_bTapiRxPacketType;
// GLOBAL: ROADRASH 0x004977d8
DWORD g_adwSerialReceiveStage[NETWORK_CLIENT_COUNT];
// GLOBAL: ROADRASH 0x004977f8
int g_nActiveSerialRxFrameBytes;
// GLOBAL: ROADRASH 0x00497800
DWORD g_adwTxIdleTicks[NETWORK_CLIENT_COUNT];
// GLOBAL: ROADRASH 0x00497820
BYTE g_bNetTick;
// Multimedia timer event id, initially zero in the retail image.
// GLOBAL: ROADRASH 0x00497824
UINT g_uNetworkTimer;
}
