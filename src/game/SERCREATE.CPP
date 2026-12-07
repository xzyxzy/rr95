#include "SERIAL.H"
#include "NETXMIT.H"

extern "C" {
int __fastcall ResetAllNetworkClients(const DWORD *pId, int nServer);
void __fastcall ResetClientConnection(int nClient);

}

// CreateSerialConnection @ 0x004339e0 -- __fastcall(ECX = COM handle).
// The original new-expression frees the object on constructor unwind. A nonnull
// object counts as success even when its constructor recorded a serial error.
// FUNCTION: ROADRASH 0x004339e0
int __fastcall CreateSerialConnection(HANDLE hPort)
{
    if (!g_pSerialPort) {
        g_pSerialPort = (DWORD *)new SerialPort(hPort, 2500, 32000);
        if (g_pSerialPort) {
            ResetAllNetworkClients((const DWORD *)"IDLE", g_bIsNetworkHost);
            ResetClientConnection(g_bIsNetworkHost);
            return 1;
        }
    }
    return 0;
}
