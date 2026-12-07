#ifndef RR_RACERCONTROL_H
#define RR_RACERCONTROL_H

#include "RACEWIRE.H"

enum {
    RACER_STATE_CRUISE = 1, RACER_STATE_AHEAD = 2, RACER_STATE_ATTACK = 3,
    RACER_STATE_COMBAT_FOLLOW = 4, RACER_STATE_BLOCK = 5,
    RACER_STATE_REMOUNT = 8, RACER_STATE_THROWN = 9,
    BIKE_MOUNTED = 0, BIKE_THROWN = 1, BIKE_FALLEN = 2, BIKE_REMOUNTING = 3,
    RIDER_ANIM_IDLE = 2, RIDER_ANIM_WAIT = 37, RIDER_ANIM_WALK = 38, RIDER_ANIM_REMOUNT = 41,
    RIDER_WALK_FORWARD = 0x0800, RIDER_WALK_BACKWARD = 0x1000,
    RIDER_WALK_RIGHT = 0x2000, RIDER_WALK_LEFT = 0x4000, RIDER_WALK_MASK = 0x7800,
    RACER_FLAG_10 = 0x10
};

extern int g_anAttackChanceByLevel[LEVEL_COUNT];
extern DWORD g_dwInputMask;

void __fastcall SelectRacerState(struct Racer *pBike);
void __fastcall CommitRacerStateTransition(struct Racer *pBike, int nState, struct Racer *pTarget);
char __fastcall CheckRacerAhead(struct Racer *pBike, struct Racer *pTarget);
char __fastcall CanRiderStartAttack(struct Racer *pBike, struct Racer *pTarget);
char __fastcall CheckRacerCloseBehind(struct Racer *pBike, struct Racer *pTarget);
struct Racer *__fastcall FindCopInBustRange(struct Racer *pBike);
void ResetCopAfterBust(void);
void __fastcall SendRacerUpdate(struct Racer *pBike);
void __fastcall ResetRiderState(struct Racer *pBike);
int __fastcall GetRiderWalkSpeed(struct Racer *pBike);
void __fastcall UpdateRemoteFallenRiderWalk(struct Racer *pBike);
void __fastcall UpdateFallenRiderRemount(struct Racer *pBike);

#endif
