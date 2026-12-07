// SerialPort error handling, I/O and CRC @ 0x00433600..0x004339dc.
// Separate from construction/teardown so ReadSerialBuffer retains its native
// comparisons without unused or repeated lifecycle declarations.
#include "NETFRAME.H"
#include <string.h>

// The error table is defined with the serial image in SERIAL.CPP.
extern SerialErrorEntry g_aSerialOpenErrors[8];

// GetSerialErrorText @ 0x00433600 -- __thiscall(ECX = object), signed short on stack.
// The negative OpenComm-style codes use a word comparison, unlike GetCommErrorText.
// FUNCTION: ROADRASH 0x00433600
void SerialPort::GetSerialErrorText(short nCode)
{
    short nIndex;

    nError = nCode;
    nIndex = 0;
    do {
        if ((short)g_aSerialOpenErrors[nIndex].wCode == nCode) {
            lstrcpy(szErrorText, g_aSerialOpenErrors[nIndex].pszText);
            return;
        }
        ++nIndex;
    } while (nIndex < 8);
    lstrcpy(szErrorText, "Unknown error number.");
}

// GetCommErrorText @ 0x00433650 -- __thiscall(ECX = object), signed short on stack.
// The CE_* codes are zero-extended words compared with the sign-extended code.
// FUNCTION: ROADRASH 0x00433650
void SerialPort::GetCommErrorText(short nCode)
{
    short nIndex = 0;
    nError = nCode;
    do {
        if ((int)g_aCommErrors[nIndex].wCode == nCode) {
            lstrcpy(szErrorText, g_aCommErrors[nIndex].pszText);
            return;
        }
        ++nIndex;
    } while (nIndex < 14);
    lstrcpy(szErrorText, "Unknown error number.");
}

// WriteSerialData @ 0x004336b0 -- __thiscall(ECX = object), buffer and signed short length on stack, RET 8.
// Retail leaves OVERLAPPED uninitialized and tests the low signed word of WriteFile's result.
// FUNCTION: ROADRASH 0x004336b0
short SerialPort::WriteSerialData(LPCVOID pData, short nLength)
{
    DWORD dwWritten;
    OVERLAPPED overlapped;
    short nResult;
    HANDLE hHandle;
    SerialPort *pSerial = this;

    hHandle = pSerial->hPort;
    nError = 0;
    nResult = (short)WriteFile(hHandle, pData, nLength, &dwWritten, &overlapped);
    if (nResult < 0) {
        pSerial->GetCommErrorText(nResult);
        return (short)-nResult;
    }
    return nResult;
}

#include "NETFRAME.H"
#include <string.h>

// ProcessSerialBuffer @ 0x00433720 -- __fastcall(ECX = serial object); overflow discards the old 200-byte queue.
// FUNCTION: ROADRASH 0x00433720
void __fastcall ProcessSerialBuffer(SerialPort *pPort)
{
    int nCount = pPort->dwReadBytes - pPort->nReadPosition;
    if (nCount) {
        if (pPort->nQueueWrite - pPort->nQueueRead + nCount > SERIAL_QUEUE_LIMIT) {
            pPort->nQueueRead = 0;
            pPort->nQueueWrite = 0;
            nCount = nCount < SERIAL_QUEUE_LIMIT ? nCount : SERIAL_QUEUE_LIMIT;
        }
        memcpy(pPort->pQueuedData + pPort->nQueueWrite, pPort->pReadBuffer + pPort->nReadPosition, nCount);
        pPort->nReadPosition = pPort->dwReadBytes;
        pPort->nQueueWrite += nCount;
    }
}

#include "NETFRAME.H"
#include <string.h>

// StartSerialRead @ 0x004337c0 -- __fastcall(ECX = serial object); the result and last error are truncated to short.
// FUNCTION: ROADRASH 0x004337c0
int __fastcall StartSerialRead(SerialPort *pPort)
{
    memset(&pPort->overlapped, 0, sizeof(pPort->overlapped));
    pPort->nReadPosition = 0;
    pPort->dwReadBytes = 0;
    pPort->nReadStatus = (short)ReadFile(pPort->hPort, pPort->pReadBuffer, SERIAL_READ_CAPACITY,
                                      &pPort->dwReadBytes, &pPort->overlapped);
    if (!pPort->nReadStatus) {
        pPort->nReadStatus = (short)GetLastError();
        switch (pPort->nReadStatus) {
        case ERROR_IO_PENDING: pPort->nReadStatus = 1; break;
        default: GetLastError(); break;
        }
    }
    ProcessSerialBuffer(pPort);
    return pPort->nReadStatus;
}

#include "NETFRAME.H"
#include <string.h>

// CheckSerialData @ 0x00433850 -- __fastcall(ECX = serial object); nonzero status starts a new read, as in retail.
// FUNCTION: ROADRASH 0x00433850
int __fastcall CheckSerialData(SerialPort *pPort)
{
    if (pPort->nReadStatus) StartSerialRead(pPort);
    if (!pPort->nReadStatus) {
        pPort->nReadStatus = (short)GetOverlappedResult(pPort->hPort, &pPort->overlapped, &pPort->dwReadBytes, FALSE);
        if (!pPort->nReadStatus) {
            pPort->nReadStatus = (short)GetLastError();
            switch (pPort->nReadStatus) {
            case ERROR_IO_PENDING: pPort->nReadStatus = 1; break;
            default: GetLastError(); break;
            }
        }
    }
    ProcessSerialBuffer(pPort);
    return pPort->nQueueWrite - pPort->nQueueRead;
}

#include "NETFRAME.H"
#include <string.h>

// ReadSerialBuffer @ 0x004338e0 -- __thiscall(ECX = object), destination/count on stack, RET 8.
// FUNCTION: ROADRASH 0x004338e0
int SerialPort::ReadSerialBuffer(void *pDest, int nCount)
{
    DWORD dwAvailable = nQueueWrite - nQueueRead;
    if (nCount > (int)dwAvailable) dwAvailable = CheckSerialData(this);
    if (nCount >= (int)dwAvailable) nCount = dwAvailable;
    dwAvailable = nCount;
    memcpy(pDest, pQueuedData + nQueueRead, dwAvailable);
    nQueueRead += dwAvailable;
    if (nQueueWrite == nQueueRead) {
        nQueueWrite = 0;
        nQueueRead = 0;
    }
    return dwAvailable;
}

#include "NETXMIT.H"

// AppendChecksum @ 0x00433960 -- __fastcall(ECX = frame, EDX = size including the two-byte trailer).
// FUNCTION: ROADRASH 0x00433960
void __fastcall AppendChecksum(BYTE *pPacket, int nSize)
{
    nSize -= 2;
    *(WORD *)(pPacket + nSize) = ComputeChecksum(pPacket, nSize);
}

// ComputeChecksum @ 0x00433980 -- __fastcall(ECX = bytes, EDX = positive length); reflected CRC-16, seed 0xffff.
// Retail is inline assembly over the named parameters; the CRC returns through a word local.
// FUNCTION: ROADRASH 0x00433980
WORD __fastcall ComputeChecksum(const BYTE *pData, int nSize)
{
    WORD wCrc;

    __asm {
        mov esi, pData
        lea edi, g_awCrc16Table
        mov ecx, nSize
        xor edx, edx
        dec edx
    NextByte:
        xor eax, eax
        mov al, [esi]
        inc esi
        xor al, dl
        mov ax, [edi+eax*2]
        xor al, dh
        mov edx, eax
        dec ecx
        jne NextByte
        mov wCrc, dx
    }
    return wCrc;
}

#include "NETFRAME.H"

// VerifyChecksum @ 0x004339c0 -- __fastcall(ECX = frame, EDX = full frame size); returns a full EAX boolean.
// FUNCTION: ROADRASH 0x004339c0
int __fastcall VerifyChecksum(const BYTE *pFrame, int nSize)
{
    nSize -= 2;
    return ComputeChecksum(pFrame, nSize) == *(const WORD *)(pFrame + nSize);
}
