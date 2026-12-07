#ifndef RR_RACESYNC_H
#define RR_RACESYNC_H

#include "RACEWIRE.H"

enum {
    NETWORK_TAG_RACE_SYNC = 12,
    RACE_SYNC_STATE_CHANGE = 4,
    RACE_SYNC_TRANSITION = 5
};

#pragma pack(push, 1)
typedef struct RaceSyncPacket {
    BYTE bRacer : 4;               // 0x00, low nibble
    BYTE bTag : 4;                 // 0x00, high nibble
    DWORD dwFrame;                // 0x01
    BYTE bKind;                   // 0x05, RACE_SYNC_*
    BYTE bSource;                 // 0x06, announcing racer
    DWORD dwValue;                // 0x07
    BYTE bCopName;                // 0x0b, police-name cursor
    BYTE abUnused0C[0x18 - 0x0c];  // 0x0c..0x17, never set or read: the rest of the 24-byte record
} RaceSyncPacket;
#pragma pack(pop)
STATIC_ASSERT(sizeof(RaceSyncPacket) == 0x18, RaceSyncPacketSize);

extern CRITICAL_SECTION g_RaceSyncLock;

char GetCopNameIndex(void);
void AdvanceCopNameIndex(void);
void __fastcall BuildStateChangePacket(DWORD dwValue, BYTE bSource, BYTE bCopName);
void __fastcall TransmitRosterUpdate(RaceSyncPacket *pPacket);
void __fastcall BroadcastStateChange(RaceSyncPacket *pPacket);
void __fastcall SetNetworkTransition(DWORD dwValue, BYTE bCopName, BYTE bSource);

#endif
