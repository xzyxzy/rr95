#include "SERIAL.H"
#include <string.h>

// SerialPort lifetime: constructors @ 0x004330a0/0x00433380 and teardown @ 0x004335b0.
// Initialized data retains its native order ahead of the constructor literals.
// SERIALIO.CPP owns error handling, I/O and CRC; keeping that compiler boundary
// lets ReadSerialBuffer match without unrelated lifecycle declarations.
// The network-facing factories and close are separate units: SERCREATE.CPP, SERDIRECTCREATE.CPP, SERCLOSE.CPP.

// Unreferenced strings between the OpenComm-style error text and its table.
// Preserve the image text; no call site proves a protocol role for either string.
// GLOBAL: ROADRASH 0x0046d570
char DAT_0046d570[] = "****&&&&^^^^";
// GLOBAL: ROADRASH 0x0046d580
char DAT_0046d580[] = "OK\r";

// GLOBAL: ROADRASH 0x0046d588
SerialErrorEntry g_aSerialOpenErrors[8] = {
    {0xffff, 0, "The device identifier is invalid or unsupported."},
    {0xfff4, 0, "The device's baud rate is unsupported."},
    {0xfff5, 0, "The specified byte size is invalid."},
    {0xfffb, 0, "The default parameters are in error."},
    {0xfff6, 0, "The hardware is not available (is locked by another device)."},
    {0xfffc, 0, "The function cannot allocate the queues."},
    {0xfffd, 0, "The device is not open."},
    {0xfffe, 0, "The device is already open."}
};

// Win16's CE_CTSTO, CE_DSRTO and CE_RLSDTO; this SDK's winbase.h does not define them.
#define SERIAL_CTS_TIMEOUT 0x20
#define SERIAL_DSR_TIMEOUT 0x40
#define SERIAL_RLSD_TIMEOUT 0x80

// GLOBAL: ROADRASH 0x0046d5c8
SerialErrorEntry g_aCommErrors[14] = {
    {CE_BREAK, 0, "Hardware detected a break condition."},
    {SERIAL_CTS_TIMEOUT, 0, "CTS (clear-to-send) timeout. While a character was being transmitted, CTS was low for the duration specified by the fCtsHold member of the COMSTAT structure."},
    {CE_DNS, 0, "Parallel device was not selected."},
    {SERIAL_DSR_TIMEOUT, 0, "DSR (data-set-ready) timeout. While a character was being transmitted, DSR was low for the duration specified by the fDsrHold member of COMSTAT."},
    {CE_FRAME, 0, "Hardware detected a framing error."},
    {CE_IOE, 0, "I/O error occurred during an attempt to communicate with a parallel device."},
    {CE_MODE, 0, "Requested mode is not supported, or the idComDev parameter is invalid. If set, CE_MODE is the only valid error."},
    {CE_OOP, 0, "Parallel device signaled that it is out of paper."},
    {CE_OVERRUN, 0, "Character was not read from the hardware before the next character arrived. The character was lost."},
    {CE_PTO, 0, "Timeout occurred during an attempt to communicate with a parallel device."},
    {SERIAL_RLSD_TIMEOUT, 0, "RLSD (receive-line-signal-detect) timeout. While a character was being transmitted, RLSD was low for the duration specified by the fRlsdHold member of COMSTAT."},
    {CE_RXOVER, 0, "Receiving queue overflowed. There was either no room in the input queue or a character was received after the end-of-file character was received."},
    {CE_RXPARITY, 0, "Hardware detected a parity error."},
    {CE_TXFULL, 0, "Transmission queue was full when a function attempted to queue a character."}
};

// The __thiscall constructor @ 0x004330a0 clamps the format to 1 or 2 before
// the load at 0x0043324a. Only these two pointers are accessed. Indexing by
// format - 1 reproduces the encoded 0x0046d634 displacement, which overlaps
// g_aCommErrors[13].pszText, without duplicating that error-text pointer.
// GLOBAL: ROADRASH 0x0046d638
const char *g_apszSerialDataFormats[2] = { "n,8,1", "e,7,1" };

// Known zero-filled .data range 0x0046d640..0x0046d647 before the CRC table.
// This is an unidentified layout placeholder, not a recovered variable, null
// terminator or original allocation boundary. No direct xrefs or relocation
// targets enter it; that does not rule out every possible indexed access.
// Keep it replaceable if evidence identifies padding or a containing object.
// GLOBAL: ROADRASH 0x0046d640
BYTE DAT_0046d640[8] = {0};

// ComputeChecksum @ 0x00433980 reads this table at the end of the initialized serial image.
// GLOBAL: ROADRASH 0x0046d648
extern "C" WORD g_awCrc16Table[256] = {
    0x0000, 0xc0c1, 0xc181, 0x0140, 0xc301, 0x03c0, 0x0280, 0xc241,
    0xc601, 0x06c0, 0x0780, 0xc741, 0x0500, 0xc5c1, 0xc481, 0x0440,
    0xcc01, 0x0cc0, 0x0d80, 0xcd41, 0x0f00, 0xcfc1, 0xce81, 0x0e40,
    0x0a00, 0xcac1, 0xcb81, 0x0b40, 0xc901, 0x09c0, 0x0880, 0xc841,
    0xd801, 0x18c0, 0x1980, 0xd941, 0x1b00, 0xdbc1, 0xda81, 0x1a40,
    0x1e00, 0xdec1, 0xdf81, 0x1f40, 0xdd01, 0x1dc0, 0x1c80, 0xdc41,
    0x1400, 0xd4c1, 0xd581, 0x1540, 0xd701, 0x17c0, 0x1680, 0xd641,
    0xd201, 0x12c0, 0x1380, 0xd341, 0x1100, 0xd1c1, 0xd081, 0x1040,
    0xf001, 0x30c0, 0x3180, 0xf141, 0x3300, 0xf3c1, 0xf281, 0x3240,
    0x3600, 0xf6c1, 0xf781, 0x3740, 0xf501, 0x35c0, 0x3480, 0xf441,
    0x3c00, 0xfcc1, 0xfd81, 0x3d40, 0xff01, 0x3fc0, 0x3e80, 0xfe41,
    0xfa01, 0x3ac0, 0x3b80, 0xfb41, 0x3900, 0xf9c1, 0xf881, 0x3840,
    0x2800, 0xe8c1, 0xe981, 0x2940, 0xeb01, 0x2bc0, 0x2a80, 0xea41,
    0xee01, 0x2ec0, 0x2f80, 0xef41, 0x2d00, 0xedc1, 0xec81, 0x2c40,
    0xe401, 0x24c0, 0x2580, 0xe541, 0x2700, 0xe7c1, 0xe681, 0x2640,
    0x2200, 0xe2c1, 0xe381, 0x2340, 0xe101, 0x21c0, 0x2080, 0xe041,
    0xa001, 0x60c0, 0x6180, 0xa141, 0x6300, 0xa3c1, 0xa281, 0x6240,
    0x6600, 0xa6c1, 0xa781, 0x6740, 0xa501, 0x65c0, 0x6480, 0xa441,
    0x6c00, 0xacc1, 0xad81, 0x6d40, 0xaf01, 0x6fc0, 0x6e80, 0xae41,
    0xaa01, 0x6ac0, 0x6b80, 0xab41, 0x6900, 0xa9c1, 0xa881, 0x6840,
    0x7800, 0xb8c1, 0xb981, 0x7940, 0xbb01, 0x7bc0, 0x7a80, 0xba41,
    0xbe01, 0x7ec0, 0x7f80, 0xbf41, 0x7d00, 0xbdc1, 0xbc81, 0x7c40,
    0xb401, 0x74c0, 0x7580, 0xb541, 0x7700, 0xb7c1, 0xb681, 0x7640,
    0x7200, 0xb2c1, 0xb381, 0x7340, 0xb101, 0x71c0, 0x7080, 0xb041,
    0x5000, 0x90c1, 0x9181, 0x5140, 0x9301, 0x53c0, 0x5280, 0x9241,
    0x9601, 0x56c0, 0x5780, 0x9741, 0x5500, 0x95c1, 0x9481, 0x5440,
    0x9c01, 0x5cc0, 0x5d80, 0x9d41, 0x5f00, 0x9fc1, 0x9e81, 0x5e40,
    0x5a00, 0x9ac1, 0x9b81, 0x5b40, 0x9901, 0x59c0, 0x5880, 0x9841,
    0x8801, 0x48c0, 0x4980, 0x8941, 0x4b00, 0x8bc1, 0x8a81, 0x4a40,
    0x4e00, 0x8ec1, 0x8f81, 0x4f40, 0x8d01, 0x4dc0, 0x4c80, 0x8c41,
    0x4400, 0x84c1, 0x8581, 0x4540, 0x8701, 0x47c0, 0x4680, 0x8641,
    0x8201, 0x42c0, 0x4380, 0x8341, 0x4100, 0x81c1, 0x8081, 0x4040
};

// SerialPort::SerialPort @ 0x004330a0 -- __thiscall(ECX = the 0x178-byte object), port, baud,
// format and queue sizes on stack, RET 0x14.
// The direct-port constructor clamps format/baud/port before CreateFile. It still
// configures an INVALID_HANDLE_VALUE result, and retains the signed-short BOOL tests.
// FUNCTION: ROADRASH 0x004330a0
SerialPort::SerialPort(short nPort, long nBaud, short nFormat, DWORD dwReadSize, DWORD dwWriteSize)
{
    DCB dcb;
    COMMTIMEOUTS timeouts;
    char szSettings[100];
    short nResult;

    dcb.DCBlength = sizeof(dcb);
    nError = 0;
    szErrorText[0] = 0;
    dwUnused134 = 0;
    bOpen = 0;
    nQueueWrite = 0;
    nQueueRead = 0;
    pQueuedData = new BYTE[16000];
    pReadBuffer = new BYTE[16000];
    if (!pQueuedData || !pReadBuffer) {
        nError = 0x1010;
        lstrcpy(szErrorText, "Memory allocation failed!");
        return;
    }
    nDataFormat = nFormat;
    if (nFormat != 2 && nFormat != 1) nDataFormat = 1;
    nBaudRate = nBaud;
    if (nBaud <= 14400) nBaudRate = 19200;
    nComPort = nPort;
    if (nPort < 1 || nPort > 9) nComPort = 1;
    wsprintf(szSettings, "COM%d", (int)nComPort);
    hPort = CreateFile(szSettings, GENERIC_READ | GENERIC_WRITE, 0, 0, OPEN_EXISTING,
                       FILE_FLAG_OVERLAPPED | FILE_ATTRIBUTE_NORMAL, 0);
    // Never true for a HANDLE and emits no code, but retail's register use depends on it.
    if (hPort < 0) {
        GetSerialErrorText((short)hPort);
        return;
    }
    SetCommMask(hPort, EV_RXCHAR);
    SetupComm(hPort, dwReadSize & 0xffff, dwWriteSize & 0xffff);
    memset(&timeouts, 0, sizeof(timeouts));
    timeouts.ReadIntervalTimeout = 0xffffffff;
    if (!SetCommTimeouts(hPort, &timeouts)) {
        GetLastError();
        CloseHandle(hPort);
        GetSerialErrorText(0);
        return;
    }
    wsprintf(szSettings, "COM%d:%ld,%s", (int)nComPort, nBaudRate, g_apszSerialDataFormats[nDataFormat - 1]);
    nResult = (short)BuildCommDCB(szSettings, &dcb);
    if (nResult < 0) {
        CloseHandle(hPort);
        GetSerialErrorText(nResult);
        return;
    }
    dcb.fBinary = 1;
    dcb.fParity = 0;
    dcb.fOutxCtsFlow = 0;
    dcb.fOutxDsrFlow = 0;
    dcb.fDtrControl = DTR_CONTROL_ENABLE;
    dcb.fDsrSensitivity = 0;
    dcb.fTXContinueOnXoff = 0;
    dcb.fOutX = 0;
    dcb.fInX = 0;
    dcb.fErrorChar = 0;
    dcb.fNull = 0;
    dcb.fRtsControl = RTS_CONTROL_ENABLE;
    dcb.fAbortOnError = 0;
    nResult = (short)SetCommState(hPort, &dcb);
    if (nResult < 0) {
        CloseHandle(hPort);
        GetSerialErrorText(nResult);
        return;
    }
    StartSerialRead(this);
    bOpen = 1;
}

#include "NETFRAME.H"
#include <string.h>

// SerialPort::SerialPort @ 0x00433380 -- __thiscall(ECX = the 0x178-byte object), COM handle and
// queue sizes on stack, RET 0xc.
// CreateSerialConnection's new-expression guards this call: if it throws, the unwind action at
// 0x00433a80 frees the 0x178-byte object. Both 16,000-byte buffers use the same operator new as retail.
// BOOL results below are deliberately truncated to signed short, not tested for zero.
// FUNCTION: ROADRASH 0x00433380
SerialPort::SerialPort(HANDLE hHandle, DWORD dwReadSize, DWORD dwWriteSize)
{
    DCB dcb;
    COMMTIMEOUTS timeouts;
    short nResult;

    nError = 0;
    szErrorText[0] = 0;
    dwUnused134 = 0;
    bOpen = 0;
    nQueueWrite = 0;
    nQueueRead = 0;
    pQueuedData = new BYTE[16000];
    pReadBuffer = new BYTE[16000];
    if (!pQueuedData || !pReadBuffer) {
        nError = 0x1010;
        lstrcpy(szErrorText, "Memory allocation failed!");
        return;
    }
    hPort = hHandle;
    nDataFormat = 1;
    nComPort = 1;
    nBaudRate = 19200;
    SetCommMask(hHandle, EV_RXCHAR);
    SetupComm(hPort, dwReadSize & 0xffff, dwWriteSize & 0xffff);
    memset(&timeouts, 0, sizeof(timeouts));
    timeouts.ReadIntervalTimeout = 0xffffffff;
    if (!SetCommTimeouts(hPort, &timeouts)) {
        GetLastError();
        CloseHandle(hPort);
        GetSerialErrorText(0);
        return;
    }
    nResult = (short)GetCommState(hPort, &dcb);
    if (nResult < 0) {
        CloseHandle(hPort);
        GetSerialErrorText(nResult);
        return;
    }
    nBaudRate = dcb.BaudRate;
    dcb.fBinary = 1;
    dcb.fParity = 0;
    dcb.fOutxCtsFlow = 0;
    dcb.fOutxDsrFlow = 0;
    dcb.fDtrControl = DTR_CONTROL_ENABLE;
    dcb.fDsrSensitivity = 0;
    dcb.fTXContinueOnXoff = 0;
    dcb.fOutX = 0;
    dcb.fInX = 0;
    dcb.fErrorChar = 0;
    dcb.fNull = 0;
    dcb.fRtsControl = RTS_CONTROL_ENABLE;
    dcb.fAbortOnError = 0;
    nResult = (short)SetCommState(hPort, &dcb);
    if (nResult < 0) {
        CloseHandle(hPort);
        GetSerialErrorText(nResult);
        return;
    }
    StartSerialRead(this);
    bOpen = 1;
}

#include "SERIAL.H"
#include <new.h>

extern "C" {

// DestroySerialPort @ 0x004335b0 -- __fastcall(ECX = serial object).
// Closes hPort if the port is open, then frees the queued-data and read buffers;
// the caller deletes the object itself.
// FUNCTION: ROADRASH 0x004335b0
void __fastcall DestroySerialPort(SerialPort *pPort)
{
    if (pPort->bOpen) {
        BOOL (WINAPI *pfnCloseHandle)(HANDLE) = CloseHandle;
        pfnCloseHandle(pPort->hPort);
    }
    if (pPort->pQueuedData) {
        ::operator delete(pPort->pQueuedData);
    }
    if (pPort->pReadBuffer) {
        ::operator delete(pPort->pReadBuffer);
    }
}
}
