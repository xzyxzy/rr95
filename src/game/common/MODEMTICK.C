#include <windows.h>

// WaitForModemTick @ 0x00478710 in the anniversary image uses the zero-initialized
// DWORD at 0x005d5188. Retail retains neither that method nor a proven address for
// its state. This reconstruction uses ordinary C common storage, pruned with the
// unused modem family; it is not a claimed original allocation or a layout pad.
// Do not add it to COMMON_KEEP. The link verifier requires no live storage change.
DWORD g_dwSerialModemTick;
