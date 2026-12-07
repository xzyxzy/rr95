// Serial/modem routines reconstructed from EA's anniversary executable.
// These are secondary-image addresses, not surviving retail function addresses.
// The normal link discards this family; its input relocations still participate
// in LINK's reservation pass. See tools/filecheck/modem/README.md for evidence,
// paired tests, and the limits on original inlining and timer-storage provenance.
#include "SERIAL.H"
#include <string.h>

extern char DAT_0046d580[];
extern "C" {
extern DWORD *g_pSerialPort;
int __fastcall CheckSerialData(SerialPort *pPort);
}

enum {
    MODEM_POLL_MS = 33,
    MODEM_DRAIN_BYTES = 100,
    MODEM_RESPONSE_BYTES = 80,
    MODEM_CONNECT_POLLS = 30,
    MODEM_ESCAPE_POLLS = 54,
    MODEM_RETRY_POLLS = 18,
    MODEM_COMMAND_POLLS = 36
};

// EnableModemAutoAnswer @ 0x00477ab0 (anniversary) -- __thiscall(ECX = serial object).
// Return the original signed-short write result after draining pending input.
short SerialPort::EnableModemAutoAnswer(void)
{
    short nResult = WriteSerialData("ATS0=1\r", 7);
    FlushModemInput();
    return nResult;
}

// HangUpModem @ 0x00477ae0 (anniversary) -- __thiscall(ECX = serial object).
int SerialPort::HangUpModem(void)
{
    return SendModemCommand("ATH\r");
}

// CheckModemConnection @ 0x00477af0 (anniversary) -- __thiscall(ECX = serial object).
// The secondary method uses +0x134 as a connected latch; retail constructors
// only initialize that field to zero, so its existing layout/name is retained.
int SerialPort::CheckModemConnection(void)
{
    char szResponse[MODEM_RESPONSE_BYTES];
    if (!dwUnused134) {
        if (!ReadModemLine(szResponse, sizeof(szResponse), MODEM_CONNECT_POLLS) ||
            strncmp(szResponse, "CONNECT", 7)) return 0;
        dwUnused134 = 1;
    }
    return 1;
}

// FlushModemInput @ 0x00477c90 (anniversary) -- __thiscall(ECX = serial object).
// After each nonempty read, wait a poll interval and consume both receive queues.
void SerialPort::FlushModemInput(void)
{
    BYTE abDiscard[MODEM_DRAIN_BYTES];
    while (ReadSerialBuffer(abDiscard, sizeof(abDiscard))) {
        WaitForModemTick();
        nQueueRead = 0;
        nQueueWrite = 0;
        nReadPosition = dwReadBytes;
    }
}

// FindModemResponse @ 0x00477d90 (anniversary) -- __thiscall(ECX = object), RET 4.
// Text is on the stack. The strict end test deliberately skips a token whose
// final byte is the last queued byte; a successful result is the index plus one.
short SerialPort::FindModemResponse(const char *pszText)
{
    short nLength = (short)strlen(pszText);
    int nOffset;
    for (nOffset = nQueueRead; nOffset < nQueueWrite - nLength; ++nOffset) {
        if (!_strnicmp(pszText, (const char *)pQueuedData + nOffset, nLength))
            return (short)(nOffset + 1);
    }
    return 0;
}

// WriteModemString @ 0x00477e20 (anniversary) -- __thiscall(ECX = object), RET 4.
// strlen's result is narrowed to the writer's signed-short length.
short SerialPort::WriteModemString(const char *pszText)
{
    return WriteSerialData(pszText, (short)strlen(pszText));
}

// DisableModemAutoAnswer @ 0x00477e60 (anniversary) -- __thiscall(ECX = serial object).
short SerialPort::DisableModemAutoAnswer(void)
{
    short nResult = WriteSerialData("ATS0=0\r", 7);
    FlushModemInput();
    return nResult;
}

// ReadModemLine @ 0x00477e90 (anniversary) -- __thiscall(ECX = object), RET 12.
// Buffer, limit and poll count are on the stack. Discard LF but retain CR.
// Keep the post-decrement timeout and the binary's behavior at a one-byte limit.
unsigned short SerialPort::ReadModemLine(char *pszOutput, int nLimit, int nPolls)
{
    DWORD nLength = 0;
    for (;;) {
        if (ReadSerialBuffer(pszOutput + nLength, 1) == 1) {
            if (pszOutput[nLength] == '\n') continue;
            ++nLength;
            if (pszOutput[nLength - 1] == '\r' || (int)nLength >= nLimit - 1) break;
        } else {
            WaitForModemTick();
            if (nPolls-- <= 0) break;
        }
    }
    pszOutput[nLength] = 0;
    return (unsigned short)nLength;
}

// ResetModem @ 0x00477fb0 (anniversary) -- __thiscall(ECX = serial object).
int SerialPort::ResetModem(void)
{
    int nResult = SendModemCommand("ATZ\r");
    FlushModemInput();
    return nResult;
}

// SendModemCommand @ 0x00477fe0 (anniversary) -- __thiscall(ECX = object), RET 4.
// Escape, retry once if needed, drain, then issue the caller's command. DAT_0046d580
// is retail's retained "OK\r" image; its secondary counterpart is at 0x005a44d8.
int SerialPort::SendModemCommand(const char *pszCommand)
{
    int nPoll;
    FlushModemInput();
    WriteSerialData("+++", 3);
    for (nPoll = 0; nPoll < MODEM_ESCAPE_POLLS && !FindModemResponse(DAT_0046d580); ++nPoll) {
        CheckSerialData(this);
        WaitForModemTick();
    }
    if (!FindModemResponse(DAT_0046d580)) {
        FlushModemInput();
        WriteSerialData("+++", 3);
        for (nPoll = 0; nPoll < MODEM_RETRY_POLLS && !FindModemResponse(DAT_0046d580); ++nPoll) {
            CheckSerialData(this);
            WaitForModemTick();
        }
    }
    FlushModemInput();
    WriteModemString(pszCommand);
    for (nPoll = 0; nPoll < MODEM_COMMAND_POLLS && !FindModemResponse(DAT_0046d580); ++nPoll) {
        CheckSerialData(this);
        WaitForModemTick();
    }
    return FindModemResponse(DAT_0046d580) != 0;
}

// WaitForModemTick @ 0x00478710 (anniversary) -- __cdecl, no arguments.
// Narrow the elapsed time to a signed short, as the binary does, including wrap.
// The secondary state is at 0x005d5188; no corresponding retail address is asserted.
void WaitForModemTick(void)
{
    DWORD dwNow;
    short nElapsed;
    if (!g_dwSerialModemTick) g_dwSerialModemTick = GetTickCount();
    for (;;) {
        do {
            dwNow = GetTickCount();
            nElapsed = (short)(dwNow - g_dwSerialModemTick);
        } while (nElapsed <= 0);
        if (nElapsed >= MODEM_POLL_MS) break;
        Sleep(MODEM_POLL_MS - nElapsed);
    }
    g_dwSerialModemTick = dwNow;
}

// EnableSerialModemAutoAnswer @ 0x00478780 (anniversary) -- __cdecl, no arguments.
// Preserve the singleton wrapper's success test: a zero write result returns one.
extern "C" int EnableSerialModemAutoAnswer(void)
{
    if (!g_pSerialPort) return 0;
    return ((SerialPort *)g_pSerialPort)->EnableModemAutoAnswer() == 0;
}
