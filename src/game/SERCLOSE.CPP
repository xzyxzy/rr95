// Native serial code boundary; the original language and declaration context are retained.
#include "SERIAL.H"
#include <new.h>

extern "C" {

extern DWORD *g_pSerialPort;

void ResetGlobalNetworkState(void);
void __fastcall DestroySerialPort(SerialPort *);

void __fastcall DestroySerialPort(SerialPort *pPort);


// CloseSerialConnection @ 0x00433b70 -- __cdecl; resets the network clients, then destroys and
// deletes the port.
// FUNCTION: ROADRASH 0x00433b70
void CloseSerialConnection(void)
{
    if (g_pSerialPort) {
        SerialPort *pPort;
        ResetGlobalNetworkState();
        pPort = (SerialPort *)g_pSerialPort;
        if (pPort) {
            DestroySerialPort(pPort);
            ::operator delete(pPort);
        }
        g_pSerialPort = 0;
    }
}

}
