#ifndef RR_BIKECONTROL_H
#define RR_BIKECONTROL_H

#include "NETSTATEIN.H"

extern RaceStatePacket g_abNetRecvRiderPos[RACER_SLOT_COUNT];
extern RaceStatePacket g_abNetRecvEjection[RACER_SLOT_COUNT * NETWORK_EJECTION_RECORDS];
extern RaceStatePacket g_abNetRecvRemount[RACER_SLOT_COUNT];
extern RaceStatePacket g_abNetRecvBikePos[RACER_SLOT_COUNT], g_abChallengeRecord;

void __fastcall ApplyReceivedRiderEjection(struct Racer *pBike);
char __fastcall ApplyRemoteRacerPrediction(struct Entity *pEntity, int *pForward, int *pLateral);
void __fastcall SteerRemoteRacer(struct Entity *pEntity);
// A binary angle, ANGLE_FULL_TURN per turn (RECORDS.H).
typedef int Angle;
// IntegrateBikeLeanAngle @ 0x0040af50 -- __fastcall(ECX = bike, EDX = angle), signed input on stack.
void __fastcall IntegrateBikeLeanAngle(struct Racer *, Angle nAngle, int nInput);
void SendRaceChallenge(void);
void BuildChallengePacket(void);
void __fastcall SetChallengePair(int nRacer, signed char bWeapon, int nPrevious);
// Unnamed parameters on purpose: they balance NETPUBLISH.H's two declarations; named, they move
// UpdateRacerMovement and fifteen other functions in six units.
#include "NETPUBLISH.H"
void __fastcall SetRacerStartPosition(struct Racer *pBike, struct RacerSpec *pState);
int *__fastcall PredictRemoteRacerState(signed char bRacer, int nFrame);
int __fastcall GetSineForAngle(DWORD dwAngle);

#endif
