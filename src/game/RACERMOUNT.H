#ifndef RR_RACERMOUNT_H
#define RR_RACERMOUNT_H

#include "BIKECONTROL.H"

enum { RACER_NITRO_ACTIVE = 0x20, EVENT_NITRO_ON = 14, EVENT_NITRO_OFF = 21 };

extern int g_anNitroParams[6], g_nNitroCharge;
void __fastcall UpdateBikeAnimation(struct Racer *pBike);
void __fastcall ActivateNitroBoost(struct Racer *pBike);
void __fastcall DeactivateNitroBoost(struct Racer *pBike);
void __fastcall UpdateNitroBoost(struct Racer *pBike);

#endif
