// NETPOLL.CPP/RXCLOSE.C/RXCOUNTERS.C/RXRESEND.C's uninitialized globals, in retail's order.
extern "C" {
#include "../NETFRAME.H"
#include "../NETSESSION.H"

// GLOBAL: ROADRASH 0x00497828
int g_nSerialRxMarkerCount;
// ResetAllNetworkClients @ 0x0043b2b0's biased stores reach into this preceding
// eight-byte array.
// GLOBAL: ROADRASH 0x00497830
BYTE g_abClientCloseScheduled[NETWORK_CLIENT_COUNT];
// The resend bytes at 0x00497838 immediately precede the frame counters.
// GLOBAL: ROADRASH 0x00497838
BYTE g_abResendTicks[NETWORK_CLIENT_COUNT];
// ResetAllNetworkClients @ 0x0043b2b0 clears both eight-client counter arrays.
// GLOBAL: ROADRASH 0x00497840
DWORD g_adwRxFrameCounts[NETWORK_CLIENT_COUNT];
// GLOBAL: ROADRASH 0x00497860
DWORD g_adwRxIdleTicks[NETWORK_CLIENT_COUNT];
}
