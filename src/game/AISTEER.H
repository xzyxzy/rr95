#ifndef RR_AISTEER_H
#define RR_AISTEER_H

#include "RACERCONTROL.H"

enum { DRIVE_COAST, DRIVE_THROTTLE, DRIVE_BRAKE };
// ApplyRacerSteering's nDirection.
#define STEER_NONE 0
#define STEER_LEFT 1
#define STEER_RIGHT 2

extern int g_anNitroParams[6];
extern void (__fastcall *g_apRacerStateHandlers[10])(struct Racer *);

void __fastcall HandleRacerStateIdleNop(struct Racer *pBike);
char __fastcall SetObstacleAvoidanceTargets(struct Racer *pBike);
void __fastcall HandleRacerStateCruise(struct Racer *pBike);
int __fastcall CalculateCorneringSpeed(struct Racer *pBike);
void __fastcall SetCorneringTargets(struct Racer *pBike);
void __fastcall SetLaneCruiseTargets(struct Racer *pBike);
void __fastcall HandleRacerStateAhead(struct Racer *pBike);
void __fastcall UpdateRacerAttackLaunch(struct Racer *pBike);
void __fastcall HandleRacerStateCombatFollow(struct Racer *pBike);
void __fastcall DriveRacerToTargets(struct Racer *pBike);
void __fastcall HandleRacerStateBlock(struct Racer *pBike);
void __fastcall HandleRacerStateChaseMaxSpeed(struct Racer *pBike);
void __fastcall HandleRacerStateChaseKeepSpeed(struct Racer *pBike);
void __fastcall HandleRacerStateThrownNop(struct Racer *pBike);
void __fastcall ApplyRacerDriveInput(struct Racer *pBike, int nInput);
void __fastcall RampRacerThrottleToTarget(struct Racer *pBike, int nTarget);
void __fastcall RampRacerBrakeToTarget(struct Racer *pBike, int nTarget);
struct Entity *__fastcall FindSoonestEntityInPath(struct Entity *pEntity, struct Entity *pExclude, DWORD dwMask,
                                         DWORD dwDirection, int nMaxTime, int nRange,
                                         int nWidth, int *pnTime);
int __fastcall CalculateBearingToward(const int *pPosition, const int *pTarget);
int __fastcall GetEntityAvoidanceWidth(struct Entity *pEntity);

#endif
