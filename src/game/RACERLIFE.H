#ifndef RR_RACERLIFE_H
#define RR_RACERLIFE_H

#include "RACEWIRE.H"

extern int g_nRejoinSpeedAheadPercent, g_nRejoinSpeedBehindPercent;
void __fastcall HandleRacerBikeLeaveWorld(struct Racer *pBike, char bReason);
void __fastcall UpdateRacerReadyState(struct Racer *pBike, char bReady);
void __fastcall SendRacerStatus(struct Racer *pBike);
void __fastcall BuildRacerStatusPacket(struct Racer *pBike);
int __fastcall CalculateRacerPosition(struct Rider *pRider);
int __fastcall UpdateRacePosition(struct Rider *pRider);

#endif
