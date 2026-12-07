#include <stdio.h>
#include <stdlib.h>
#include <windows.h>

#include "../shim/shim.h"
#include "excluded_units.h"

struct SerialPort;

char g_szEmpty[1] = {0};
DWORD g_dwModemMode = 1;

void rr95_excluded_transport(const char *function)
{
    shim_log("%s belongs to the excluded serial, modem and TAPI transports; this build cannot reach it", function);
    abort();
}

char *FindGameCdRoot(void)
{
    return g_shim.data_directory[0] ? g_shim.data_directory : NULL;
}

int ShutdownTelephonyLine(void)
{
    return 1;
}

int TeardownTelephonyLine(void)
{
    return 1;
}

DWORD InitiateNetworkConnection(void)
{
    rr95_excluded_transport("InitiateNetworkConnection");
    return 0;
}

int ShowNetworkSetupDialog(void)
{
    rr95_excluded_transport("ShowNetworkSetupDialog");
    return 0;
}

char *GetSelectedPhonebookName(void)
{
    rr95_excluded_transport("GetSelectedPhonebookName");
    return NULL;
}

void __fastcall AppendChecksum(BYTE *packet, int size)
{
    (void)packet; (void)size;
    rr95_excluded_transport("AppendChecksum");
}

int __fastcall VerifyChecksum(const BYTE *frame, int size)
{
    (void)frame; (void)size;
    rr95_excluded_transport("VerifyChecksum");
    return 0;
}

int __fastcall CheckSerialData(struct SerialPort *port)
{
    (void)port;
    rr95_excluded_transport("CheckSerialData");
    return 0;
}
