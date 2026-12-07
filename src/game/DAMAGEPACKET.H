#ifndef RR_DAMAGEPACKET_H
#define RR_DAMAGEPACKET_H

// The 24-byte tag 5 packet: a bike's health and its rider's health cap and health, written by
// SendRacerDamage and applied by ApplyRacerDamage.
#pragma pack(push, 1)
struct RacerDamagePacket {
    BYTE bRacer : 4;      /* 0x00, low nibble */
    BYTE bTag : 4;        /* 0x00, high nibble */
    DWORD dwFrame;        /* 0x01 */
    WORD wBikeHealth;     /* 0x05, bike nBikeHealth */
    WORD wHealthCap;      /* 0x07, rider stats nHealthCap */
    WORD wHealth;         /* 0x09, rider stats nHealth */
    BYTE abUnused0B[13];  /* 0x0b..0x17 */
};
#pragma pack(pop)

#endif
