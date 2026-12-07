#ifndef RR_NETPUBLISH_H
#define RR_NETPUBLISH_H

// The 24-byte tag 1 (bike) and tag 2 (rider) position packet. NETDIRTY.C writes it into
// g_abNetSendBikePos and g_abNetSendRiderPos; LoadRacerPositionData reads the received copy.
// PublishWeaponHandover (FRAMEPUBLISH.C) writes bWeapon and bDonor into the tag 1 bike packet only and marks
// the handover pending in its byte at 0x00498cd8, which SyncRacerPosition moves into bit 0 of that slot's
// next packet, bike or rider.
#pragma pack(push, 1)
// nLane through nRise, the values a receiver copies into its sample.
#define RACER_POSITION_VALUE_BYTES 16
struct RacerPositionPacket {
    BYTE bRacer : 4;           /* 0x00, low nibble */
    BYTE bTag : 4;             /* 0x00, high nibble */
    DWORD dwFrame;             /* 0x01 */
    signed char bHeading;      /* 0x05, entity nHeading */
    signed char bLean;         /* 0x06, entity nLean */
    BYTE bHandoverPending : 1; /* 0x07, bit 0, a weapon handover to apply */
    BYTE bWeapon : 3;          /* 0x07, bits 1..3 */
    BYTE bDonor : 4;           /* 0x07, bits 4..7 */
    int nLane;                 /* 0x08, entity nLane */
    int nPosition;             /* 0x0c, entity nZ */
    DWORD dwOffset : 24;       /* 0x10 */
    DWORD dwSegment : 8;       /* 0x13, segment id - 1 */
    int nRise;                 /* 0x14, entity nRise */
};
#pragma pack(pop)

#endif
