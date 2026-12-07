#include "SERIAL.H"

extern "C" {
extern DWORD *g_pSerialPort;
extern BYTE g_bIsNetworkHost;
int __fastcall ResetAllNetworkClients(const DWORD *pId, int nServer);
void __fastcall ResetClientConnection(int nClient);
}

// CreateDirectConnection @ 0x00433aa0 -- __fastcall(CX = COM port number).
// The new-expression has the same constructor-unwind ownership as the handle path.
// FUNCTION: ROADRASH 0x00433aa0
int __fastcall CreateDirectConnection(short nPort)
{
    if (!g_pSerialPort) {
        g_pSerialPort = (DWORD *)new SerialPort(nPort, 38400, 1, 2500, 32000);
        if (g_pSerialPort) {
            ResetAllNetworkClients((const DWORD *)"IDLE", g_bIsNetworkHost);
            ResetClientConnection(g_bIsNetworkHost);
            return 1;
        }
    }
    return 0;
}
