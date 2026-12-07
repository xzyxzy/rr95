// COPSTATE.C and serial-connection uninitialized state, in retail's order.
extern "C" {
#include "../SERIAL.H"
#include "../PENDINGCOP.H"

// GLOBAL: ROADRASH 0x00497638
struct PendingCopAnnouncement g_PendingCopAnnouncement;
// GLOBAL: ROADRASH 0x00497650
DWORD *g_pSerialPort;
}
