#ifndef RR_SERIAL_H
#define RR_SERIAL_H

#include <windows.h>

#ifndef STATIC_ASSERT
#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
#define STATIC_ASSERT(cond, name) _Static_assert(cond, #name)
#else
#define STATIC_ASSERT(cond, name) typedef char name[(cond) ? 1 : -1]
#endif
#endif

// CreateSerialConnection @ 0x004339e0 allocates 0x178 bytes.
#if defined(_WIN64)
#pragma pack(push, 8)
#else
#pragma pack(push, 1)
#endif
typedef struct SerialPort {
    char szErrorText[0x12c];             // 0x000..0x12b
    short nError;                       // 0x12c
    BYTE abPad12E[0x130 - 0x12e];        // 0x12e..0x12f
    int bOpen;                           // 0x130
    DWORD dwUnused134;                   // 0x134
    HANDLE hPort;                       // 0x138
    short nComPort;                      // 0x13c
    BYTE abPad13E[0x140 - 0x13e];        // 0x13e..0x13f
    long nBaudRate;                      // 0x140
    short nDataFormat;                   // 0x144
    BYTE abPad146[0x148 - 0x146];        // 0x146..0x147
    OVERLAPPED overlapped;               // 0x148
    short nReadStatus;                   // 0x15c
    BYTE abPad15E[0x160 - 0x15e];        // 0x15e..0x15f
    BYTE *pReadBuffer;                   // 0x160
    int nReadPosition;                   // 0x164
    DWORD dwReadBytes;                   // 0x168
    BYTE *pQueuedData;                   // 0x16c
    int nQueueRead;                      // 0x170
    int nQueueWrite;                     // 0x174
#ifdef __cplusplus
    SerialPort(short nPort, long nBaud, short nFormat, DWORD dwReadSize, DWORD dwWriteSize);
    SerialPort(HANDLE hHandle, DWORD dwReadSize, DWORD dwWriteSize);
    void GetSerialErrorText(short nCode);
    void GetCommErrorText(short nCode);
    short WriteSerialData(LPCVOID pData, short nLength);
    int ReadSerialBuffer(void *pDest, int nCount);
    short EnableModemAutoAnswer(void);
    int HangUpModem(void);
    int CheckModemConnection(void);
    void FlushModemInput(void);
    short FindModemResponse(const char *pszText);
    short WriteModemString(const char *pszText);
    short DisableModemAutoAnswer(void);
    unsigned short ReadModemLine(char *pszOutput, int nLimit, int nPolls);
    int ResetModem(void);
    int SendModemCommand(const char *pszCommand);
#endif
} SerialPort;
#pragma pack(pop)
#if defined(_WIN64)
STATIC_ASSERT(sizeof(SerialPort) == 0x198 && offsetof(SerialPort, overlapped) == 0x150 && offsetof(SerialPort, pQueuedData) == 0x188, SerialPortSize);
#else
STATIC_ASSERT(sizeof(SerialPort) == 0x178, SerialPortSize);
#endif

#if defined(_WIN64)
#pragma pack(push, 8)
#else
#pragma pack(push, 1)
#endif
typedef struct SerialErrorEntry {
    WORD wCode;                         // 0x00
    WORD wReserved;                     // 0x02
    const char *pszText;                // 0x04
} SerialErrorEntry;
#pragma pack(pop)
#if defined(_WIN64)
STATIC_ASSERT(sizeof(SerialErrorEntry) == 0x10 && offsetof(SerialErrorEntry, pszText) == 0x08, SerialErrorEntrySize);
#else
STATIC_ASSERT(sizeof(SerialErrorEntry) == 8, SerialErrorEntrySize);
#endif

// The secondary-image modem family is implemented in SERIALMODEM.CPP. Keep its
// full interface together: the methods, helpers and real poll-state declaration
// preserve the existing callers' VC4 allocation order without dummy declarations.
#ifdef __cplusplus
void WaitForModemTick(void);
extern "C" int EnableSerialModemAutoAnswer(void);
extern "C" DWORD g_dwSerialModemTick;
#endif

#ifdef __cplusplus
extern "C" {
#endif

extern SerialErrorEntry g_aCommErrors[14];
#ifndef __cplusplus
// Declared on purpose: without either, HandleJoinPacket moves.
void __fastcall GetCommErrorText(SerialPort *pPort, DWORD dwUnusedEdx, short nCode);
short __fastcall WriteSerialData(SerialPort *pPort, DWORD dwUnusedEdx, LPCVOID pData, short nLength);
#endif
#ifdef __cplusplus
int __fastcall StartSerialRead(SerialPort *pPort);
int __fastcall CreateSerialConnection(HANDLE hPort);
int __fastcall CreateDirectConnection(short nPort);
}
#endif

#endif
