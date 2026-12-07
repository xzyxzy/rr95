#ifndef RR_BIKEIMPACT_H
#define RR_BIKEIMPACT_H

#include "RACEWIRE.H"

enum {
    IMPACT_NONE = 0, IMPACT_HARD = 2, IMPACT_RAIL = 3,
    IMPACT_COMBAT = 4, IMPACT_KNOCKBACK = 5, IMPACT_FALL = 6,
    IMPACT_ANIM_HIT = 9, IMPACT_ANIM_HARD = 29,
    IMPACT_ANIM_FALL = 33, IMPACT_ANIM_COMBAT = 35
};

#pragma pack(push, 1)
typedef struct RiderEjectionPacket {
    BYTE bRacer : 4;          // 0x00
    BYTE bTag : 4;            // 0x00
    DWORD dwFrame;           // 0x01
    BYTE bHasImpulse : 1;     // 0x05
    BYTE bPresent : 1;        // 0x05
    BYTE bReason : 6;         // 0x05
    int anRiderImpulse[3];    // 0x06
    int anBikeImpulse[3];     // 0x12
    int nLane;               // 0x1e
    int nPosition;           // 0x22
    BYTE abUnused26[0x30 - 0x26]; // 0x26..0x2f, never set or read: the tail of the second 24-byte record
} RiderEjectionPacket;
#pragma pack(pop)
STATIC_ASSERT(sizeof(RiderEjectionPacket) == 0x30, RiderEjectionPacketSize);

void __fastcall SendRiderEjection(struct Racer *pBike, const int *pRiderImpulse, const int *pBikeImpulse, int nReason);
void __fastcall SendRacerDamage(struct Racer *pBike);
int __fastcall ApplyRiderHealthDamage(struct Racer *pBike, int nDamage);
int __fastcall ApplyBikeHealthDamage(struct Racer *pBike, int nDamage);
void __fastcall ThrowRiderFromBike(struct Racer *pBike, const int *pRiderImpulse, const int *pBikeImpulse, int nReason);
char __fastcall ApplyBikeImpact(struct Racer *pBike, int nHealthDamage, int nBikeDamage, int nReason);
void __fastcall EndRaceWithOutcome(int nState, int nDelay);
void __fastcall UpdateRacerVerticalMotion(struct Entity *pRacer);

#endif
