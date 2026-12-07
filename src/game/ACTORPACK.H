#ifndef RR_ACTORPACK_H
#define RR_ACTORPACK_H

// The 24-byte replication packets: tag 6 a traffic vehicle, tag 7 a pair of traffic lights,
// tag 8 a hazard actor. ACTORPACK.C writes them into the g_abNet*Records banks, and NETQUEUEIN.C
// copies each one it receives into the bank slot its bRacer names, for the receivers in
// ACTORNET.H and TRAFFICBUILD.H.
#pragma pack(push, 1)
struct TrafficReplicationPacket {
    BYTE bRacer : 4;              /* 0x00, low nibble, the recipient's slot */
    BYTE bTag : 4;                /* 0x00, high nibble */
    DWORD dwFrame;                /* 0x01 */
    int nNetId;                   /* 0x05 */
    BYTE bArtType;                /* 0x09 */
    BYTE bDirection;              /* 0x0a */
    signed char bLane;            /* 0x0b, the vehicle's lane index */
    int nPosition;                /* 0x0c */
    short nLightId;               /* 0x10, -1 without a light */
    short nVelocity;              /* 0x12, signed: nVelLateral when bDirection is odd, else nVelForward */
    int nLane;                    /* 0x14, its lateral position, entity nLane, read for crossing traffic */
};
struct LightReplicationPacket {
    BYTE bRacer : 4;              /* 0x00, low nibble, the recipient's slot */
    BYTE bTag : 4;                /* 0x00, high nibble */
    DWORD dwFrame;                /* 0x01 */
    BYTE bPhase : 4;              /* 0x05, low nibble */
    BYTE bFirstPhase : 4;         /* 0x05, high nibble */
    WORD wId;                     /* 0x06 */
    WORD wFirstId;                /* 0x08 */
    int nPhaseTime;               /* 0x0a */
    int nSetElapsed;              /* 0x0e */
    BYTE abUnused12[0x18 - 0x12]; /* 0x12..0x17 */
};
struct HazardReplicationPacket {
    BYTE bRacer : 4;              /* 0x00, low nibble, the recipient's slot */
    BYTE bTag : 4;                /* 0x00, high nibble */
    DWORD dwFrame;                /* 0x01 */
    BYTE bKind : 4;               /* 0x05, low nibble */
    BYTE bState : 4;              /* 0x05, high nibble */
    WORD wDirection : 4;          /* 0x06, low nibble */
    WORD wId : 12;                /* 0x06, high twelve bits */
    int nLane;                    /* 0x08 */
    int nTriggerZ;                /* 0x0c */
    int nPosition;                /* 0x10 */
    short nSpeed;                 /* 0x14 */
    BYTE abUnused16[0x18 - 0x16]; /* 0x16..0x17 */
};
#pragma pack(pop)

#endif
