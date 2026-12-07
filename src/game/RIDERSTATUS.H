#ifndef RR_RIDERSTATUS_H
#define RR_RIDERSTATUS_H

// MESSAGE_RACE_RESULT, which SendRiderStatusMessage sends.
#pragma pack(push, 1)
struct RiderStatusPacket {
    DWORD dwTime;    /* 0x00 */
    BYTE bRacer;     /* 0x04 */
    BYTE bResult;    /* 0x05 */
    BYTE bPosition;  /* 0x06 */
    BYTE bClient;    /* 0x07, a client's racer rather than the computer's */
    char szName[32]; /* 0x08 */
};
#pragma pack(pop)

#endif
