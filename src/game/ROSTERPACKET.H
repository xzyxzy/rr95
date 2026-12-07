#ifndef RR_ROSTERPACKET_H
#define RR_ROSTERPACKET_H

// What a host broadcasts about its session: BuildRosterStatus sends exactly 0x39 bytes, including eight ports.
#pragma pack(push, 1)
struct RosterPacket {
    BYTE abAddress[16];                 /* 0x00 */
    BYTE bLevel;                        /* 0x10 */
    BYTE bFreeSlots;                    /* 0x11 */
    BYTE bStatus;                       /* 0x12 */
    BYTE bMode;                         /* 0x13 */
    BYTE bCars;                         /* 0x14 */
    WORD awPorts[NETWORK_CLIENT_COUNT]; /* 0x15 */
    char szName[20];                    /* 0x25 */
};
#pragma pack(pop)

#endif
