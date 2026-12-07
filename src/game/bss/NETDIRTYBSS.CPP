// LIGHTDIRTY.C/NETGLOBALS.C's uninitialized globals, in retail's order.
extern "C" {
#include <windows.h>
#include <string.h>
#include "../NETSTAGE.H"

// The tag-7 flags follow the tag-13 block at 0x00499d30+0x40.
// GLOBAL: ROADRASH 0x00499d70
BYTE g_abNetStageDirtyLight[NETWORK_CLIENT_COUNT];
// GLOBAL: ROADRASH 0x00499d78
RaceStatePacket g_abNetRelayOwnerAssign[NETWORK_CLIENT_COUNT * RACER_SLOT_COUNT];
}
