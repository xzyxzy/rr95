#include "../compat/lean_fix_bridge.h"
#include "../compat/native_120hz_bridge.h"
#include "../compat/cop_aggression_bridge.h"
#include "../compat/vibration_bridge.h"
#include "../compat/rider_aggression_bridge.h"
#include "../compat/upstream_declarations.h"
#include "BIKEIMPACT.H"
#include "ATTACKANIM.H"
#include "SAVEGAME.H"
#include "RACERMOUNT.H"
#include "GAMEEVENT.H"
#include "ANIMCHAN.H"
#include "RACERFLOW.H"
#include "TRAFFICVIEW.H"
#include "CAMERAFRAME.H"
#include "AISTEER.H"

DWORD *__fastcall PoolAlloc(unsigned int nBytes);         // 0x00414910
int __fastcall ReleaseGameResources(int nCode);           // 0x00448080

void __fastcall SetupOpponentAI(struct Rider *pRider, int nStyle, int nRoadX, char bRacer);


enum { BIKE_STATE_THROWN = 1, BIKE_STATE_FALLEN = 2 };
enum { BIKE_ANIM_FALL_FIRST = 44, BIKE_ANIM_FALL_RANDOM = 46, BIKE_ANIM_REST = 48 };

char __fastcall SetRacerAnimation(AnimChannel *pChannel, signed char bSequence);
char __fastcall SetRacerNextAnimation(AnimChannel *pChannel, signed char bSequence);
int GetRandomInt(void);
void __fastcall StartRiderAttack(struct Racer *pBike, struct Entity *pTarget, BYTE bBackhand);

void __fastcall UpdateOpponentBehavior(struct Racer *pBike);

DWORD __fastcall TakeReceivedRacerInput(struct Racer *pBike);
char __fastcall IsAttackAnimPlaying(struct Racer *pBike);
struct Entity *__fastcall FindCombatTarget(struct Racer *pBike);
void __fastcall ProcessCombatInteraction(struct Racer *pBike);

enum {
    OPPONENT_COMMAND_SWING = 0x20, OPPONENT_COMMAND_KICK = 0x40,
    OPPONENT_COMMAND_BACKHAND = 0x80, OPPONENT_COMMAND_ATTACK = 0xe0,
    OPPONENT_ANIM_CHAIN_FIRST = 10, OPPONENT_ANIM_CHAIN_LAST = 13,
    OPPONENT_ANIM_LEFT_CLUB_BACKHAND = 18, OPPONENT_ANIM_RIGHT_CLUB_BACKHAND = 19,
    OPPONENT_ANIM_LEFT_PUNCH_BACKHAND = 24, OPPONENT_ANIM_RIGHT_PUNCH_BACKHAND = 25
};

extern BYTE g_bPlayerFinishPlace;
int __fastcall AbsDifference(int nA, int nB);
struct RoadTile *__fastcall StepTileByDistance(struct RoadTile *pTile, int nDistance);

struct Entity *__fastcall FindNearestEntityOfKind(struct Entity *pEntity, DWORD dwMask, int nRange);
char __fastcall ValidateCombatHit(struct Entity *pAttacker, struct Entity *pTarget, BYTE bRight, int nAttack);

// SelectRacerState @ 0x00408ad0 -- __fastcall(ECX = bike); dispatches state transitions, not state handlers.
// Lane selection subtracts one for every negative offset, including exact multiples of 64000.
// FUNCTION: ROADRASH 0x00408ad0
void __fastcall SelectRacerState(struct Racer *pBike)
{
    struct RacerSpec *pState = pBike->pRider->pSpec;
    struct Racer *pTarget = pState->pTarget;
    int nOffset;
    struct RoadTile *pTile;
    int nLane;

    if (!pBike->nMountState) {
        if (!pTarget || !pTarget->pTile) {
            if (pState->nState != RACER_STATE_CRUISE)
                CommitRacerStateTransition(pBike, RACER_STATE_CRUISE, 0);
            return;
        }
        if (IsAttackAnimPlaying(pBike)) return;
        switch (pState->nTargetGrade) {
        case 1:
            if (CheckRacerAhead(pBike, pTarget)) CommitRacerStateTransition(pBike, RACER_STATE_AHEAD, pTarget);
            else CommitRacerStateTransition(pBike, RACER_STATE_CRUISE, pTarget);
            return;
        case 2:
            pTile = (struct RoadTile *)pBike->pTile;
            nOffset = pBike->nLane - pTile->nCenter * 256;
            nLane = nOffset / 256 / 250 - (nOffset < 0);
            if (nLane >= 0 && nLane < pTile->nRightWidth / 256 && CanRiderStartAttack(pBike, pTarget)) {
                CommitRacerStateTransition(pBike, RACER_STATE_ATTACK, pTarget);
                return;
            }
            pTile = (struct RoadTile *)pTarget->pTile;
            nOffset = pTarget->nLane - pTile->nCenter * 256;
            nLane = nOffset / 256 / 250 - (nOffset < 0);
            if (nLane >= 0 && nLane < pTile->nRightWidth / 256 && CheckRacerCloseBehind(pBike, pTarget)) {
                CommitRacerStateTransition(pBike, RACER_STATE_BLOCK, pTarget);
                return;
            }
            CommitRacerStateTransition(pBike, RACER_STATE_CRUISE, pTarget);
            return;
        case 3:
            if (CanRiderStartAttack(pBike, pTarget)) CommitRacerStateTransition(pBike, RACER_STATE_ATTACK, pTarget);
            else CommitRacerStateTransition(pBike, RACER_STATE_COMBAT_FOLLOW, pTarget);
            return;
        }
    } else {
        if (pBike->nMountState == BIKE_FALLEN || pBike->nMountState == BIKE_REMOUNTING)
            CommitRacerStateTransition(pBike, RACER_STATE_REMOUNT, 0);
        else CommitRacerStateTransition(pBike, RACER_STATE_THROWN, 0);
    }
}

// RIVALAI.C's header/declaration order is retained for byte-exact code.

// Percentage added to a rival's nMaxSpeed by how far (in tiles) it is ahead of
// the player, indexed from -9 (well behind, +15%) to +10 (well ahead, -1%).
extern int g_anOpponentSpeedTable[20];

// RACEWIRE.H's type. RIVALAI.C keeps BYTE *: as struct Racer * its first g_pPlayerRacer compare swaps operands.
extern BYTE g_abLocalPlayer[32];
extern int g_nGameRaceState;

struct Entity;
struct Racer *__fastcall FindRacerInProximity(struct Racer *pRacer, char bAhead, int nRange); // 0x00408cd0
char __fastcall HasRaceInvitation(struct Racer *pRacer);                                 // 0x00432500
int __fastcall AverageCurveAngle(struct RoadTile *pTile, char bCount);                   // 0x00449b40
struct Entity *__fastcall FindEntityOfKindAheadOrBehind(struct Entity *pNode, DWORD dwMask, char bAhead, int nRange); // 0x00449ce0

#define AI_STATE(pRacer) ((pRacer)->pRider->pSpec)
#define IS_COP(pRacer) (g_pCopRacer && ((struct Racer *)g_pCopRacer)->pRider == (pRacer)->pRider)
#define PLAYER_PLACE (g_pPlayerRacer ? ((struct Racer *)g_pPlayerRacer)->pRider->nPlace : 15)
#define PODIUM_BONUS (PLAYER_PLACE < 4 ? 4 - PLAYER_PLACE : 0)
#define ATTITUDE_GAP(pRacer, c) \
    ((c) < ATTITUDE_BIKERS ? AI_STATE(pRacer)->aanAttitude[c][1] - AI_STATE(pRacer)->aanAttitude[c][0] + \
                AI_STATE(pRacer)->aanAttitude[c][2] : 0)
#define PLAYER_BEHIND(pRacer) (g_pPlayerRacer && ((struct Racer *)g_pPlayerRacer)->nZ < (pRacer)->nZ)

// FindRacerInProximity @ 0x00408cd0 -- __fastcall(ECX = racer, DL = ahead), stack = range, RET 4;
// EAX = the racer found, or null. Steps along the entity list until a rider sits inside its
// tile's road edges; the cop takes the first rider found whatever its lane.
// FUNCTION: ROADRASH 0x00408cd0
struct Racer *__fastcall FindRacerInProximity(struct Racer *pRacer, char bAhead, int nRange)
{
    struct Rider *pNode;
    BYTE bCop;
    struct RoadTile *pTile;

    pNode = pRacer->pRider;
    if (g_pCopRacer && ((struct Racer *)g_pCopRacer)->pRider == pNode) {
        bCop = 1;
    } else {
        bCop = 0;
    }
    do {
        pNode = (struct Rider *)FindEntityOfKindAheadOrBehind((struct Entity *)pNode, 8, bAhead, nRange);
        if (!pNode) return 0;
        pTile = (struct RoadTile *)pNode->pTile;
    } while ((pTile->anRoadEdge[0] >= pNode->nLane >> 8 || pTile->anRoadEdge[1] <= pNode->nLane >> 8) && !bCop);
    return pNode->pBike;
}

extern DWORD g_adwJitteredRacerSpecs[JITTERED_SPEC_COUNT * RACER_SPEC_DWORDS + 2];     // common/TEXVIEWCOMMON.C
extern BYTE g_abBikeSpecDataTable[RACER_SPEC_COUNT * RACER_SPEC_BYTES]; // 0x004c6b40, RANDTRACKCOMMON.C

// Word 1 - word 0 + word 2 of a spec's attitude row c and attitude goal row c, each zero outside the ten bikers.
#define SPEC_ATTITUDE_GAP(pSpec, c) \
    ((c) < ATTITUDE_BIKERS ? (pSpec)->aanAttitude[c][1] - (pSpec)->aanAttitude[c][0] + (pSpec)->aanAttitude[c][2] : 0)
#define SPEC_GOAL_GAP(pSpec, c) \
    ((c) < ATTITUDE_BIKERS ? (pSpec)->aanAttitudeGoal[c][2] - (pSpec)->aanAttitudeGoal[c][0] + (pSpec)->aanAttitudeGoal[c][1] : 0)

// ApplyAttitudeDelta @ 0x00408d50 -- __fastcall(ECX = destination bike, EDX = source bike), signed row on stack; RET 4.
// Adds aanAttitudeDelta row nRow to the destination spec's attitude triple for the source biker, clamped to
// ATTITUDE_LIMIT either way.
// Reload the source id after each store: the two spec records may overlap.
// FUNCTION: ROADRASH 0x00408d50
void __fastcall ApplyAttitudeDelta(struct Racer *pBike, struct Racer *pSource, int nRow)
{
    struct RacerSpec *pSpec = pBike->pRider->pSpec;
    struct RacerSpec *pSourceSpec = pSource->pRider->pSpec;
    char bRow = (char)nRow;
    char i;
    int *pValue;
    enum { COMBAT_BIKER_COUNT = 10, ATTITUDE_LIMIT = 0x100000 };

    if (pSourceSpec->bBikerId < COMBAT_BIKER_COUNT) {
        for (i = 0; i < ATTITUDE_WORDS; ++i) {
            pValue = pSpec->aanAttitude[pSourceSpec->bBikerId] + i;
            *pValue += pSpec->aanAttitudeDelta[(int)bRow][i];
            pValue = pSpec->aanAttitude[pSourceSpec->bBikerId] + i;
            if (*pValue > ATTITUDE_LIMIT) *pValue = ATTITUDE_LIMIT;
            pValue = pSpec->aanAttitude[pSourceSpec->bBikerId] + i;
            if (*pValue < -ATTITUDE_LIMIT) *pValue = -ATTITUDE_LIMIT;
        }
    }
}

// CommitRacerStateTransition @ 0x00408df0 -- __fastcall(ECX = bike, EDX = state), stack = target.
// An unchanged state preserves its timer and target; the timer index is the signed low byte of the new dword.
// FUNCTION: ROADRASH 0x00408df0
void __fastcall CommitRacerStateTransition(struct Racer *pBike, int nState, struct Racer *pTarget)
{
    struct RacerSpec *pState = pBike->pRider->pSpec;

    if (pState->nState != nState) {
        pState->nState = nState;
        pState->bUnused164 = 0;
        pState->anStateTicks[(signed char)*(BYTE *)&pState->nState] = 0;
        pState->pTarget = pTarget;
    }
}

// HandleRacerStateIdleNop @ 0x00408e30 -- state callback, ECX = bike; retail is a bare RET.
// FUNCTION: ROADRASH 0x00408e30
void __fastcall HandleRacerStateIdleNop(struct Racer *pBike) {}

// SetObstacleAvoidanceTargets @ 0x00408e40 -- __fastcall(ECX = bike); AL reports an obstacle-avoidance target.
// The lane index truncates to a signed byte before the road-envelope check.
// FUNCTION: ROADRASH 0x00408e40
char __fastcall SetObstacleAvoidanceTargets(struct Racer *pBike)
{
    struct Rider *pRider = pBike->pRider;
    struct RacerSpec *pState = pRider->pSpec;
    int *pPosition, *pTarget;
    int nTime, nOffset, nWidth, nLane, nLateral, nSpeed, nDistance;

    pState->pObstacle = (struct Entity *)FindSoonestEntityInPath((struct Entity *)pBike, (struct Entity *)pRider, 0x3f, 0, 150, 2400, 0xc000, &nTime);
    if (!pState->pObstacle || pState->pObstacle == (struct Entity *)pState->pTarget) {
        pState->pObstacle = 0;
        return 0;
    }
    nWidth = GetEntityAvoidanceWidth(pState->pObstacle);
    nWidth = (GetEntityAvoidanceWidth((struct Entity *)pBike) + nWidth) / 2 + 0x5000;
    nLateral = pState->pObstacle->nLane;
    if (pBike->nLane <= nLateral) nWidth = -nWidth;
    nOffset = nLateral - ((struct RoadTile *)pState->pObstacle->pTile)->nCenter * 256 + nWidth;
    nLane = (signed char)(nOffset / 256 / 250 - (nOffset < 0));
    if (nLane >= ((struct RoadTile *)pState->pObstacle->pTile)->nRightWidth / 256 ||
        nLane < -(((struct RoadTile *)pState->pObstacle->pTile)->nLeftWidth / 256)) nWidth = -nWidth;
    pState->nTargetForward = pState->pObstacle->nZ + 0x3c0;
    pState->nTargetLateral = pState->pObstacle->nLane + nWidth;
    pPosition = &pBike->nZ;
    pTarget = &pState->pObstacle->nZ;
    nDistance = abs(*pPosition - *pTarget);
    if (nTime >= 37 && nDistance >= 800) {
        if (nTime < 75) {
            nSpeed = CalculateCorneringSpeed(pBike);
            pState->nTargetSpeed = nSpeed;
            pState->nTargetSpeed = nSpeed - nSpeed / 4;
            return 1;
        }
        pState->nTargetSpeed = CalculateCorneringSpeed(pBike);
        return 1;
    }
    if (abs(CalculateBearingToward(pPosition, pTarget)) < 15)
        pState->nTargetSpeed = CalculateCorneringSpeed(pBike) / 2;
    return 1;
}

// HandleRacerStateCruise @ 0x00409000 -- __fastcall(ECX = bike); avoidance, lane selection, drive application.
// FUNCTION: ROADRASH 0x00409000
void __fastcall HandleRacerStateCruise(struct Racer *pBike)
{
    if (!SetObstacleAvoidanceTargets(pBike)) SetCorneringTargets(pBike);
    DriveRacerToTargets(pBike);
}

// RIVALAI.C's header/declaration order is retained for byte-exact code.

// Percentage added to a rival's nMaxSpeed by how far (in tiles) it is ahead of
// the player, indexed from -9 (well behind, +15%) to +10 (well ahead, -1%).

// RACEWIRE.H's type. RIVALAI.C keeps BYTE *: as struct Racer * its first g_pPlayerRacer compare swaps operands.


#define AI_STATE(pRacer) ((pRacer)->pRider->pSpec)
#define IS_COP(pRacer) (g_pCopRacer && ((struct Racer *)g_pCopRacer)->pRider == (pRacer)->pRider)
#define PLAYER_PLACE (g_pPlayerRacer ? ((struct Racer *)g_pPlayerRacer)->pRider->nPlace : 15)
#define PODIUM_BONUS (PLAYER_PLACE < 4 ? 4 - PLAYER_PLACE : 0)
#define ATTITUDE_GAP(pRacer, c) \
    ((c) < ATTITUDE_BIKERS ? AI_STATE(pRacer)->aanAttitude[c][1] - AI_STATE(pRacer)->aanAttitude[c][0] + \
                AI_STATE(pRacer)->aanAttitude[c][2] : 0)
#define PLAYER_BEHIND(pRacer) (g_pPlayerRacer && ((struct Racer *)g_pPlayerRacer)->nZ < (pRacer)->nZ)



// CalculateCorneringSpeed @ 0x00409020 -- __fastcall(ECX = racer); cornering target speed in EAX.
// Averages the curve of four tiles starting eight tiles ahead. Up to 0x30000 the full
// nMaxSpeed is returned; past it, 15/16 of it, falling linearly as the bend tightens.
// FUNCTION: ROADRASH 0x00409020
int __fastcall CalculateCorneringSpeed(struct Racer *pRacer)
{
    int nHalf;
    struct RacerSpec *pAI;
    int nCurve;
    int nSpeed;

    pAI = AI_STATE(pRacer);
    nCurve = abs(AverageCurveAngle(StepTileByDistance((struct RoadTile *)pRacer->pTile, 0x800), 4));
    nSpeed = pAI->nMaxSpeed - pAI->nMaxSpeed / 4;
    if (nCurve > 0x30000) {
        nHalf = nSpeed / 2;
        return nSpeed - (nHalf * 256 / 0x600 * (nCurve >> 8) >> 8) + nHalf;
    }
    return pAI->nMaxSpeed;
}


extern DWORD g_adwJitteredRacerSpecs[JITTERED_SPEC_COUNT * RACER_SPEC_DWORDS + 2];     // common/TEXVIEWCOMMON.C
extern BYTE g_abBikeSpecDataTable[RACER_SPEC_COUNT * RACER_SPEC_BYTES]; // 0x004c6b40, RANDTRACKCOMMON.C




// Word 1 - word 0 + word 2 of a spec's attitude row c and attitude goal row c, each zero outside the ten bikers.
#define SPEC_ATTITUDE_GAP(pSpec, c) \
    ((c) < ATTITUDE_BIKERS ? (pSpec)->aanAttitude[c][1] - (pSpec)->aanAttitude[c][0] + (pSpec)->aanAttitude[c][2] : 0)
#define SPEC_GOAL_GAP(pSpec, c) \
    ((c) < ATTITUDE_BIKERS ? (pSpec)->aanAttitudeGoal[c][2] - (pSpec)->aanAttitudeGoal[c][0] + (pSpec)->aanAttitudeGoal[c][1] : 0)







// SetCorneringTargets @ 0x004090a0 -- __fastcall(ECX = bike); curve-biased AI lane and speed targets.
// The early distance test compares separately shifted coordinates, not their shifted difference.
// FUNCTION: ROADRASH 0x004090a0
void __fastcall SetCorneringTargets(struct Racer *pBike)
{
    struct RacerSpec *pState = pBike->pRider->pSpec;
    struct RoadTile *pTile;
    int nCurve, nMagnitude, nSpeed, nTarget, nHalfWidth, nBase, nBias;

    if ((pBike->nZ >> 8) - (pState->nTargetForward >> 8) == -0x3c0) return;
    pTile = (struct RoadTile *)pBike->pTile;
    nCurve = AverageCurveAngle(pTile, 8);
    nMagnitude = abs(nCurve);
    if (nMagnitude < 0x30000) {
        SetLaneCruiseTargets(pBike);
        return;
    }
    nSpeed = (pBike->nSpeed >> 12) + (pBike->nSpeed >> 7) + (pBike->nSpeed >> 9);
    nTarget = CalculateCorneringSpeed(pBike);
    if (nSpeed < nTarget / 2) {
        SetLaneCruiseTargets(pBike);
        return;
    }
    nHalfWidth = (pTile->nRightWidth / 2) * 256;
    nBase = (pTile->anRoadEdge[0] + pTile->nLeftWidth) * 256;
    if (nMagnitude > 0x60000) nMagnitude = 0x60000;
    nBias = ((nMagnitude * 256 / 0x60000) * nHalfWidth) >> 8;
    if (nCurve < 0) nBias = -nBias;
    pState->nTargetForward = pBike->nZ + 0x3c0;
    pState->nTargetLateral = nBias + nBase + nHalfWidth;
    pState->nTargetSpeed = nTarget;
    if (nCurve > 0) {
        if (pState->nTargetLateral < pBike->nLane) pState->nTargetLateral = pBike->nLane;
    } else if (pBike->nLane < pState->nTargetLateral) {
        pState->nTargetLateral = pBike->nLane;
    }
}

// RIVALAI.C's header/declaration order is retained for byte-exact code.

// Percentage added to a rival's nMaxSpeed by how far (in tiles) it is ahead of
// the player, indexed from -9 (well behind, +15%) to +10 (well ahead, -1%).

// RACEWIRE.H's type. RIVALAI.C keeps BYTE *: as struct Racer * its first g_pPlayerRacer compare swaps operands.


#define AI_STATE(pRacer) ((pRacer)->pRider->pSpec)
#define IS_COP(pRacer) (g_pCopRacer && ((struct Racer *)g_pCopRacer)->pRider == (pRacer)->pRider)
#define PLAYER_PLACE (g_pPlayerRacer ? ((struct Racer *)g_pPlayerRacer)->pRider->nPlace : 15)
#define PODIUM_BONUS (PLAYER_PLACE < 4 ? 4 - PLAYER_PLACE : 0)
#define ATTITUDE_GAP(pRacer, c) \
    ((c) < ATTITUDE_BIKERS ? AI_STATE(pRacer)->aanAttitude[c][1] - AI_STATE(pRacer)->aanAttitude[c][0] + \
                AI_STATE(pRacer)->aanAttitude[c][2] : 0)
#define PLAYER_BEHIND(pRacer) (g_pPlayerRacer && ((struct Racer *)g_pPlayerRacer)->nZ < (pRacer)->nZ)

// SetLaneCruiseTargets @ 0x004091f0 -- __fastcall(ECX = racer); seeds the rival's steering targets.
// bLaneMode picks 0, half, or all of the next tile's lane span for the lateral
// target nTargetLateral, which also leans into the curve ahead; nTargetSpeed gets the cornering speed.
// FUNCTION: ROADRASH 0x004091f0
void __fastcall SetLaneCruiseTargets(struct Racer *pRacer)
{
    int nCurve;
    struct RacerSpec *pAI;
    struct RoadTile *pNextTile;
    int nLane;

    pAI = AI_STATE(pRacer);
    pNextTile = ((struct RoadTile *)pRacer->pTile)->apNext[2];
    switch (pAI->bLaneMode) {
    case 0:
        nLane = 0;
        break;
    case 1:
        nLane = (pNextTile->nRightWidth / 256 - 1) / 2;
        break;
    case 2:
        nLane = abs(pNextTile->nRightWidth / 256 - 1);
        break;
    default:
        nLane = 0;
        break;
    }
    pAI->nTargetForward = pRacer->nZ + 0x3c0;
    nCurve = AverageCurveAngle(pNextTile, 8);
    nCurve /= 8;
    nCurve += (pNextTile->nCenter + nLane * 250) * 256;
    nCurve += pAI->nRoadX;
    pAI->nTargetLateral = nCurve;
    pAI->nTargetSpeed = CalculateCorneringSpeed(pRacer);
}


extern DWORD g_adwJitteredRacerSpecs[JITTERED_SPEC_COUNT * RACER_SPEC_DWORDS + 2];     // common/TEXVIEWCOMMON.C
extern BYTE g_abBikeSpecDataTable[RACER_SPEC_COUNT * RACER_SPEC_BYTES]; // 0x004c6b40, RANDTRACKCOMMON.C




// Word 1 - word 0 + word 2 of a spec's attitude row c and attitude goal row c, each zero outside the ten bikers.
#define SPEC_ATTITUDE_GAP(pSpec, c) \
    ((c) < ATTITUDE_BIKERS ? (pSpec)->aanAttitude[c][1] - (pSpec)->aanAttitude[c][0] + (pSpec)->aanAttitude[c][2] : 0)
#define SPEC_GOAL_GAP(pSpec, c) \
    ((c) < ATTITUDE_BIKERS ? (pSpec)->aanAttitudeGoal[c][2] - (pSpec)->aanAttitudeGoal[c][0] + (pSpec)->aanAttitudeGoal[c][1] : 0)









// CheckRacerAhead @ 0x004092b0 -- __fastcall(ECX = bike, EDX = target), comparison result in AL only.
// FUNCTION: ROADRASH 0x004092b0
char __fastcall CheckRacerAhead(struct Racer *pBike, struct Racer *pTarget)
{
    return pTarget->nZ - pTarget->nHalfLength >
           pBike->nZ + pBike->nHalfLength;
}

// HandleRacerStateAhead @ 0x004092d0 -- __fastcall(ECX = bike); retail's state-2 tail jump.
// FUNCTION: ROADRASH 0x004092d0
void __fastcall HandleRacerStateAhead(struct Racer *pBike)
{
    HandleRacerStateCruise(pBike);
}


// CanRiderStartAttack @ 0x004092e0 -- __fastcall(ECX = bike, EDX = target); strict cooldown, predicted range and random gates.
// The cop additionally requires attack 1 (the club) and a favorable signed-id relation row; the random draw precedes those tests.
// FUNCTION: ROADRASH 0x004092e0
char __fastcall CanRiderStartAttack(struct Racer *pBike, struct Racer *pTarget)
{
    struct Rider *pRider = pBike->pRider;
    struct Rider *pOther;
    struct RacerSpec *pState;
    int nRange, nThreshold, nRoll;
    signed char bId;

    if (pRider->dwHitGuard < g_dwFrameCounter && !rr95_rider_aggression_refuse(pBike, pTarget)) {
        pOther = pTarget->pRider;
        if (pOther->dwHitGuard < g_dwFrameCounter) {
            nRange = pRider->pSpec->nAttackRange;
            if (abs(((pBike->nSpeed - pOther->nSpeed) >> 4) -
                    pOther->nZ + pBike->nZ) < nRange * 16 &&
                abs(pBike->nLane - pOther->nLane) < nRange * 0x2000) {
                nThreshold = rr95_rider_aggression_chance(pBike, g_anAttackChanceByLevel[g_abLocalPlayer[PLAYER_LEVEL]]) * pBike->nElapsed;
                nRoll = GetRandomInt() & 0xff;
                if (nThreshold > nRoll) {
                    if (!g_pCopRacer || g_pCopRacer->pRider != pRider) return 1;
                    if (pBike->pRider->nAttack != 1) return 0;
                    bId = pTarget->pRider->pSpec->bBikerId;
                    if (bId < ATTITUDE_BIKERS) {
                        pState = pRider->pSpec;
                        return pState->aanAttitude[bId][1] > pState->aanAttitudeGoal[bId][1];
                    }
                    return 0;
                }
            }
        }
    }
    return 0;
}

// FindCombatTarget @ 0x00409400 -- __fastcall(ECX = bike), non-rider target in EAX.
// A rider hit instead publishes its owner bike in the attacker's spec pTarget and returns null.
// FUNCTION: ROADRASH 0x00409400
struct Entity *__fastcall FindCombatTarget(struct Racer *pBike)
{
    struct Rider *pRider = pBike->pRider;
    BYTE *pHit = (BYTE *)FindNearestEntityOfKind((struct Entity *)pRider, 8, 0x1e0);
    struct Entity *pTarget;

    if (!pHit) {
        pTarget = FindNearestEntityOfKind((struct Entity *)pRider, 0x38, 0x1e0);
        pRider->pSpec->pTarget = 0;
    } else {
        pTarget = 0;
        pRider->pSpec->pTarget = ((struct Rider *)pHit)->pBike;
    }
    return pTarget;
}

// UpdateRacerAttackLaunch @ 0x00409460 -- __fastcall(ECX = bike); signed chance divisors consume separate random draws.
// FUNCTION: ROADRASH 0x00409460
void __fastcall UpdateRacerAttackLaunch(struct Racer *pBike)
{
    struct Rider *pRider = pBike->pRider;
    struct RacerSpec *pState = pRider->pSpec;
    BYTE bBackhand;

    HandleRacerStateCombatFollow(pBike);
    if (!IsAttackAnimPlaying(pBike)) {
        if (GetRandomInt() % pState->bKickOdds == 0 &&
            (!g_pCopRacer || g_pCopRacer->pRider != pRider)) {
            pBike->pRider->nAttack = 3;
            bBackhand = 0;
        } else {
            pBike->pRider->nAttack = pBike->pRider->nWeapon;
            bBackhand = GetRandomInt() % pState->bBackhandOdds == 0;
        }
        StartRiderAttack(pBike, 0, bBackhand);
        DriveRacerToTargets(pBike);
        return;
    }
    ProcessCombatInteraction(pBike);
    DriveRacerToTargets(pBike);
}

// The signed attack column (0 punch, 1 club, 2 chain, 3 kick) and current animation sequence of pBike's rider.
#define RIDER_ATTACK(pBike) ((signed char)(pBike)->pRider->nAttack)
#define RIDER_SEQUENCE(pBike) ((signed char)(pBike)->pRider->bAnimSeq)

// IsAttackAnimPlaying @ 0x00409510 -- __fastcall(ECX = bike), attack predicate in AL.
// Both the attack column and current rider sequence are signed bytes; 0xff is not an attack sentinel.
// FUNCTION: ROADRASH 0x00409510
char __fastcall IsAttackAnimPlaying(struct Racer *pBike)
{
    if (g_anRiderAnimMap[ATTACK_LEFT_PRIMARY + RIDER_ATTACK(pBike)] != RIDER_SEQUENCE(pBike) &&
        g_anRiderAnimMap[ATTACK_RIGHT_PRIMARY + RIDER_ATTACK(pBike)] != RIDER_SEQUENCE(pBike) &&
        g_anRiderAnimMap[ATTACK_LEFT_BACKHAND + RIDER_ATTACK(pBike)] != RIDER_SEQUENCE(pBike) &&
        g_anRiderAnimMap[ATTACK_RIGHT_BACKHAND + RIDER_ATTACK(pBike)] != RIDER_SEQUENCE(pBike)) return 0;
    return 1;
}

// IsAttackAnimLeftSide @ 0x00409560 -- __fastcall(ECX = bike), left-side predicate in AL.
// FUNCTION: ROADRASH 0x00409560
char __fastcall IsAttackAnimLeftSide(struct Racer *pBike)
{
    if (g_anRiderAnimMap[ATTACK_LEFT_PRIMARY + RIDER_ATTACK(pBike)] != RIDER_SEQUENCE(pBike) &&
        g_anRiderAnimMap[ATTACK_LEFT_BACKHAND + RIDER_ATTACK(pBike)] != RIDER_SEQUENCE(pBike)) return 0;
    return 1;
}

// IsAttackAnimRightSide @ 0x004095a0 -- __fastcall(ECX = bike), right-side predicate in AL.
// A rider local rather than the macros: they move IsAttackAnimRightSide off retail's registers.
// FUNCTION: ROADRASH 0x004095a0
char __fastcall IsAttackAnimRightSide(struct Racer *pBike)
{
    struct Rider *pRider = pBike->pRider;

    if (g_anRiderAnimMap[ATTACK_RIGHT_PRIMARY + (signed char)pRider->nAttack] != (signed char)pRider->bAnimSeq &&
        g_anRiderAnimMap[ATTACK_RIGHT_BACKHAND + (signed char)pRider->nAttack] != (signed char)pRider->bAnimSeq) return 0;
    return 1;
}

// StartRiderAttack @ 0x004095d0 -- __fastcall(ECX = bike, EDX = non-rider target), backhand flag on stack; RET 4.
// The backhand flag selects the backhand row, four words on in the shared animation-map image.
// FUNCTION: ROADRASH 0x004095d0
void __fastcall StartRiderAttack(struct Racer *pBike, struct Entity *pTarget, BYTE bBackhand)
{
    struct Rider *pRider = pBike->pRider;
    struct RacerSpec *pSpec = pRider->pSpec;
    int nAttack = pRider->nAttack;
    AnimChannel *pChannel = (AnimChannel *)&pRider->dwAnimCans;
    struct Racer *pOpponent = pSpec->pTarget;
    int nAnimation;
    char bRight;

    if (pTarget) bRight = pBike->nLane < pTarget->nLane;
    else if (pOpponent) bRight = pBike->nLane < pOpponent->pRider->nLane;
    else bRight = pBike->nLean >= 0;
    if (bRight) nAnimation = g_anRiderAnimMap[ATTACK_RIGHT_PRIMARY + (signed char)nAttack + bBackhand * ATTACK_WEAPON_COUNT];
    else nAnimation = g_anRiderAnimMap[ATTACK_LEFT_PRIMARY + (signed char)nAttack + bBackhand * ATTACK_WEAPON_COUNT];
    if (pOpponent && (signed char)pRider->bAnimSeq != nAnimation) {
        struct RacerSpec *pOtherSpec = pOpponent->pRider->pSpec;
        char bBiker = pSpec->bBikerId;
        if (bBiker < ATTITUDE_BIKERS && SPEC_GOAL_GAP(pOtherSpec, bBiker) == SPEC_ATTITUDE_GAP(pOtherSpec, bBiker)) {
            ApplyAttitudeDelta(pOpponent, pBike, 1);
        }
        ApplyAttitudeDelta(pOpponent, pBike, 0);
        ApplyAttitudeDelta(pBike, pOpponent, 3);
    }
    SetRacerAnimation(pChannel, (signed char)nAnimation);
}

void __fastcall ApplyAttackHitDamage(struct Racer *pAttacker, struct Racer *pVictim);
void __fastcall PublishWeaponHandover(struct Racer *pBike, struct Racer *pDonor);

char __fastcall IsAttackAnimBackhandOrKick(struct Racer *pBike);

// ProcessCombatInteraction @ 0x004096f0 -- __fastcall(ECX = attacking bike).
// Weapon theft checks the victim's swing side after clearing its weapon; the kick's shove also runs during hit cooldown.
// FUNCTION: ROADRASH 0x004096f0
void __fastcall ProcessCombatInteraction(struct Racer *pBike)
{
    enum { COMBAT_CEL_FLAGS = 0x600000, COMBAT_ACTIVE_FRAME = 2,
           COMBAT_HAZARD = 0x20, COMBAT_ANIM_RIDE = 2, COMBAT_ANIM_ONE_ARM = 6,
           COMBAT_ANIM_HIT = 9, COMBAT_TYPE1_SWING = 7, COMBAT_TYPE2_SWING = 6 };
    struct Rider *pRider = pBike->pRider;
    struct RacerSpec *pSpec = pRider->pSpec;
    AnimChannel *pChannel = (AnimChannel *)&pRider->dwAnimCans;
    struct Entity *pTarget;
    struct Racer *pVictim;
    struct Rider *pVictimRider;
    AnimChannel *pVictimChannel;
    int nLeft, nLimit;
    char bRight;

    if (!rr95_native120_legacy_tick()) return; if (!(pChannel->pFrame->pFlagList[1] & COMBAT_CEL_FLAGS) &&
        pChannel->bFrame != COMBAT_ACTIVE_FRAME) return;
    pTarget = FindCombatTarget(pBike);
    pVictim = pSpec->pTarget;
    if (pBike == g_pPlayerRacer || pVictim == g_pPlayerRacer) {
        switch (pRider->nAttack) {
        case 1: QueueAudioEvent(COMBAT_TYPE1_SWING, (DWORD *)&pBike->nZ, (DWORD *)&pBike->nSpeed); break;
        case 2: QueueAudioEvent(COMBAT_TYPE2_SWING, (DWORD *)&pBike->nZ, (DWORD *)&pBike->nSpeed); break;
        }
    }
    if (pVictim && !rr95_rider_aggression_refuse(pBike, pVictim)) {
        pVictimRider = pVictim->pRider;
        pVictimChannel = (AnimChannel *)&pVictimRider->dwAnimCans;
        if (pVictimChannel->bSeq == COMBAT_ANIM_HIT) return;
        if (!ValidateCombatHit((struct Entity *)pBike, (struct Entity *)pVictim->pRider, IsAttackAnimRightSide(pBike),
                               pRider->nAttack)) return;

        if (pVictim->pRider->dwWeaponGuard < g_dwFrameCounter &&
            pVictimChannel->bFrame <= 1 && !pBike->pRider->nAttack &&
            pVictim->pRider->nAttack &&
            pVictim->pRider->nAttack != 3 &&
            IsAttackAnimPlaying(pVictim) && (GetRandomInt() & 3) == 3) {
            pBike->pRider->nWeapon = pVictim->pRider->nWeapon;
            pBike->pRider->nAttack = pVictim->pRider->nWeapon;
            pVictim->pRider->nWeapon = 0;
            pVictim->pRider->nAttack = 0;
            pBike->pRider->dwWeaponGuard = g_dwFrameCounter + 300;
            PublishWeaponHandover(pBike, pVictim);
            nLeft = (BYTE)IsAttackAnimLeftSide(pVictim);
            SetRacerAnimation(pChannel, (signed char)g_anRiderAnimMap[ATTACK_STOLEN +
                pBike->pRider->nAttack + nLeft * ATTACK_WEAPON_COUNT]);
            SetRacerNextAnimation(pChannel, COMBAT_ANIM_RIDE);
            SetRacerAnimation(pVictimChannel, COMBAT_ANIM_RIDE);
            SetRacerNextAnimation(pVictimChannel, COMBAT_ANIM_RIDE);
            return;
        }
        bRight = IsAttackAnimRightSide(pBike);
        if (pVictim->pRider->dwHitGuard < g_dwFrameCounter) {
            ApplyAttackHitDamage(pBike, pVictim);
            ApplyAttitudeDelta(pVictim, pBike, 2);
            ApplyAttitudeDelta(pBike, pVictim, 4); rr95_vibration_combat(pBike, pVictim);
            if (GetRandomInt() % (6 - g_abLocalPlayer[PLAYER_LEVEL]) == 0) {
                SetRacerNextAnimation(pChannel, (signed char)pChannel->bSeq);
            } else if (pBike != g_pPlayerRacer && (GetRandomInt() & 3) == 2) {
                SetRacerNextAnimation(pChannel, COMBAT_ANIM_ONE_ARM);
            }
            pVictim->pRider->dwHitGuard = g_dwFrameCounter + rr95_rider_aggression_guard(pBike, (5 - g_abLocalPlayer[PLAYER_LEVEL]) * 6);
            if (IsAttackAnimBackhandOrKick(pBike)) {
                pVictim->nSpeed -= 300;
                pBike->nSpeed += 300;
            }
            pVictim->nSteerLean += bRight ? 3000 : -3000;
            pBike->nSteerLean += bRight ? -1000 : 1000;
        }
        if (pBike->pRider->nAttack == 3) {
            pVictim->nSteerLean += bRight ? 8000 : -8000;
        }
        nLimit = pBike->nLeanLimit;
        if (pBike->nSteerLean > nLimit) pBike->nSteerLean = nLimit;
        if (pBike->nSteerLean < -nLimit) pBike->nSteerLean = -nLimit;
        if (pVictim->nSteerLean > pVictim->nLeanLimit) {
            pVictim->nSteerLean = pVictim->nLeanLimit;
        }
        if (pVictim->nSteerLean < -pVictim->nLeanLimit) {
            pVictim->nSteerLean = -pVictim->nLeanLimit;
        }
    } else {
        if (pTarget && pTarget->dwKind == COMBAT_HAZARD &&
            ValidateCombatHit((struct Entity *)pBike, pTarget, IsAttackAnimRightSide(pBike), pRider->nAttack)) {
            pTarget->pCollider = (struct Entity *)pBike;
            if (pTarget->pfnCollide) {
                pTarget->pfnCollide(pTarget);
            }
        }
    }
}

extern int g_anAttackDamageScale[4];


// The handler for each RACER_STATE_ value, called by index from UpdateRacerStateMachine.

// ApplyAttackHitDamage @ 0x00409ad0 -- __fastcall(ECX = attacker bike, EDX = victim bike).
// The strength interpolation floors after a wrapped multiply; the attack scaling then truncates toward zero.
// FUNCTION: ROADRASH 0x00409ad0
void __fastcall ApplyAttackHitDamage(struct Racer *pAttacker, struct Racer *pVictim)
{
    struct Rider *pRider = pAttacker->pRider;
    struct RiderStats *pStats = pRider->pStats;
    int nBase = pStats->nHitStrength;
    int nDamage = (((pStats->nHealthCap << 8) / pStats->nHealthMax) * nBase) >> 8;
    int nMinimum = nBase / 2;
    int nBikeDamage;
    int nAttack;
    enum { HIT_PUNCH = 11, HIT_CLUB = 9, HIT_CHAIN = 8, HIT_KICK = 10 };

    if (nMinimum > nDamage) nDamage = nMinimum;
    nAttack = pRider->nAttack;
    nDamage = (g_anAttackDamageScale[nAttack] * nDamage) / 256;
    if (pAttacker == g_pPlayerRacer || pVictim == g_pPlayerRacer) {
        switch (nAttack) {
        case 0:
            QueueAudioEvent(HIT_PUNCH, (DWORD *)&pAttacker->nZ, (DWORD *)&pAttacker->nSpeed);
            break;
        case 1:
            QueueAudioEvent(HIT_CLUB, (DWORD *)&pAttacker->nZ, (DWORD *)&pAttacker->nSpeed);
            break;
        case 2:
            QueueAudioEvent(HIT_CHAIN, (DWORD *)&pAttacker->nZ, (DWORD *)&pAttacker->nSpeed);
            break;
        case 3:
            QueueAudioEvent(HIT_KICK + (g_dwFrameCounter & 1), (DWORD *)&pAttacker->nZ, (DWORD *)&pAttacker->nSpeed);
            break;
        }
    }
    if (pRider->nAttack == 3) nBikeDamage = nDamage / 4 + 1;
    else nBikeDamage = 0;
    ApplyBikeImpact(pVictim, nDamage, nBikeDamage, nBikeDamage ? IMPACT_KNOCKBACK : IMPACT_COMBAT);
}

// IsAttackAnimBackhandOrKick @ 0x00409bd0 -- __fastcall(ECX = bike), either-side backhand or kick predicate in AL.
// Column 3 of both backhand rows is the kick itself, so every kick matches.
// FUNCTION: ROADRASH 0x00409bd0
char __fastcall IsAttackAnimBackhandOrKick(struct Racer *pBike)
{
    if (g_anRiderAnimMap[ATTACK_LEFT_BACKHAND + RIDER_ATTACK(pBike)] != RIDER_SEQUENCE(pBike) &&
        g_anRiderAnimMap[ATTACK_RIGHT_BACKHAND + RIDER_ATTACK(pBike)] != RIDER_SEQUENCE(pBike)) return 0;
    return 1;
}

// math.h and stddef.h keep the entity-only record view at retail's VC4 register
// allocation order. No math-library call is added; the layout checks follow the body.
#include <stddef.h>

// ValidateCombatHit @ 0x00409c10 -- __fastcall(ECX = attacker, EDX = target), side/type on stack; AL result, RET 8.
// Every distance bound is exclusive; signed wrapped absolute differences preserve retail's INT_MIN behavior.
// The attacker bike and the rider/hazard target share Entity's nZ, nRise and nLane fields.
// FUNCTION: ROADRASH 0x00409c10
char __fastcall ValidateCombatHit(struct Entity *pAttacker, struct Entity *pTarget, BYTE bRight, int nAttack)
{
    int nRange, nDistance;

    if ((pTarget->nLane > pAttacker->nLane) == bRight &&
        abs(pAttacker->nZ - pTarget->nZ) < 0x40) {
        nDistance = abs(pAttacker->nLane - pTarget->nLane);
        nRange = 5;
        if (nAttack == 1) nRange = 7;
        else if (nAttack == 2) nRange = 8;
        if (nDistance < nRange * 0x1000) {
            return abs(pAttacker->nRise - pTarget->nRise) < 0x3000;
        }
    }
    return 0;
}

// After the body so the assertion names do not change its allocation order.
#define STATIC_ASSERT(cond, name) typedef char name[(cond) ? 1 : -1]
#if defined(_WIN64)
STATIC_ASSERT(sizeof(struct Entity) == 0x238, CombatEntitySize);
STATIC_ASSERT(offsetof(struct Entity, nZ) == 0x28, CombatPositionOffset);
STATIC_ASSERT(offsetof(struct Entity, nRise) == 0x2c, CombatRiseOffset);
STATIC_ASSERT(offsetof(struct Entity, nLane) == 0x34, CombatLaneOffset);
#else
STATIC_ASSERT(sizeof(struct Entity) == 0x1c0, CombatEntitySize);
STATIC_ASSERT(offsetof(struct Entity, nZ) == 0x1c, CombatPositionOffset);
STATIC_ASSERT(offsetof(struct Entity, nRise) == 0x20, CombatRiseOffset);
STATIC_ASSERT(offsetof(struct Entity, nLane) == 0x28, CombatLaneOffset);
#endif

#include "TRAFFICCONTROL.H"

// HandleRacerStateCombatFollow @ 0x00409ca0 -- __fastcall(ECX = bike); pursuit targets and cop catch-up speed.
// The initial distance is quantized to sixteenths before both separation tests.
// FUNCTION: ROADRASH 0x00409ca0
void __fastcall HandleRacerStateCombatFollow(struct Racer *pBike)
{
    struct Rider *pRider = pBike->pRider;
    struct RacerSpec *pState = pRider->pSpec;
    // This declaration order preserves VC4 C register allocation and operand order.
    int *pTargetPos;
    int nDistance;
    int *pPosition;
    struct Racer *pTarget;
    struct Rider *pTargetRider;
    int nDelta, nRange, nSeparation, nLane, nSpeed;

    if (pState->pTarget) {
        pPosition = &pBike->nZ;
        pTargetRider = pState->pTarget->pRider;
        pTargetPos = &pTargetRider->nZ;
        nDelta = *pTargetPos - *pPosition;
        nDistance = abs(nDelta) >> 4;
        if (g_pCopRacer && g_pCopRacer->pRider == pRider) nRange = rr95_cop_aggression_follow(500);
        else nRange = 160;
        if (nDelta > 0 && nDistance > nRange) {
            HandleRacerStateCruise(pBike);
            return;
        }
        if (!SetObstacleAvoidanceTargets(pBike)) {
            pTarget = pState->pTarget;
            if (RACER_IS_REMOTE(pTarget) || !pTarget->nRacerKind) nSpeed = pTargetRider->nVelForward;
            else nSpeed = pTargetRider->nSpeed;
            nSeparation = nDistance << 4;
            if (nSeparation < pBike->nHalfLength * 4) {
                nDistance = (nDistance << 12) + 14000;
                if (nDistance > 28000) nDistance = 28000;
                nLane = nDistance - ((struct RoadTile *)pTargetRider->pTile)->nCenter * 256 + pTargetPos[3];
                if (pTargetPos[3] < pPosition[3]) {
                    nLane = nLane / 256 / 250 - (nLane < 0);
                    if (nLane >= 0 && nLane < (*(struct RoadTile **)(pTargetPos + 4))->nRightWidth / 256) nDistance = -nDistance;
                }
                pState->nTargetForward = pTargetPos[0] + 0x3c0;
                pState->nTargetLateral = pTargetPos[3] - nDistance;
            } else {
                SetCorneringTargets(pBike);
            }
            pState->nTargetSpeed = CalculateFollowSpeed(pPosition,
                (pBike->nSpeed >> 12) + (pBike->nSpeed >> 7) + (pBike->nSpeed >> 9),
                pState->nMaxSpeed, pState->nMinSpeed, pTargetPos,
                (nSpeed >> 7) + (nSpeed >> 9) + (nSpeed >> 12), 5, nRange, 1, 0);
            if (abs(nSpeed - pBike->nSpeed) < 2000 && nSeparation < pBike->nHalfLength * 4 &&
                pBike->nSpeed > 4000) {
                pBike->nSpeed = pState->nTargetSpeed * 100;
            } else if (g_pCopRacer && g_pCopRacer->pRider == pRider) {
                pTarget = pRider->pSpec->pTarget;
                if (pTarget) {
                    if (pTarget->nMountState == BIKE_THROWN) pState->nTargetSpeed = 0;
                    else if (pTarget->nMountState) {
                        nSpeed = pState->nTargetSpeed;
                        if (nSpeed >= 20) nSpeed = 20;
                        pState->nTargetSpeed = nSpeed;
                    }
                }
            }
        }
        DriveRacerToTargets(pBike);
        return;
    }
    if (g_pCopRacer && g_pCopRacer->pRider == pRider) QueueAudioEvent(0x13, 0, 0);
    HandleRacerStateCruise(pBike);
}

extern DWORD g_adwJitteredRacerSpecs[JITTERED_SPEC_COUNT * RACER_SPEC_DWORDS + 2];     // common/TEXVIEWCOMMON.C
extern BYTE g_abBikeSpecDataTable[RACER_SPEC_COUNT * RACER_SPEC_BYTES]; // 0x004c6b40, RANDTRACKCOMMON.C

// Word 1 - word 0 + word 2 of a spec's attitude row c and attitude goal row c, each zero outside the ten bikers.
#define SPEC_ATTITUDE_GAP(pSpec, c) \
    ((c) < ATTITUDE_BIKERS ? (pSpec)->aanAttitude[c][1] - (pSpec)->aanAttitude[c][0] + (pSpec)->aanAttitude[c][2] : 0)
#define SPEC_GOAL_GAP(pSpec, c) \
    ((c) < ATTITUDE_BIKERS ? (pSpec)->aanAttitudeGoal[c][2] - (pSpec)->aanAttitudeGoal[c][0] + (pSpec)->aanAttitudeGoal[c][1] : 0)

// The signed attack column (0 punch, 1 club, 2 chain, 3 kick) and current animation sequence of pBike's rider.
#define RIDER_ATTACK(pBike) ((signed char)(pBike)->pRider->nAttack)
#define RIDER_SEQUENCE(pBike) ((signed char)(pBike)->pRider->bAnimSeq)


char __fastcall IsAttackAnimLeftSide(struct Racer *pBike);

char __fastcall IsAttackAnimRightSide(struct Racer *pBike);

// The handler for each RACER_STATE_ value, called by index from UpdateRacerStateMachine.



// DriveRacerToTargets @ 0x00409f70 -- __fastcall(ECX = bike); applies AI steering and drive inputs.
// The ownership gate and signed skid byte are checked before any steering or throttle writes.
// FUNCTION: ROADRASH 0x00409f70
void __fastcall DriveRacerToTargets(struct Racer *pBike)
{
    struct RacerSpec *pState = pBike->pRider->pSpec;
    char bSkidding = pBike->bSkid > 40;
    int nOwner = pBike->nRacerKind;
    int nForward, nOffset;
    Angle nHeading;
    int nSpeed, nTarget;

    if (nOwner == -1) return;
    if (nOwner == 1 || (g_pCopRacer && pBike == g_pCopRacer)) {
        // Retail tests the ownership gate a second time here.
        if (!((nOwner == 1 || (g_pCopRacer && pBike == g_pCopRacer)) &&
              g_abNetworkRacerOwner[pBike->bSlot] == g_pPlayerRacer->bSlot) &&
            g_abNetworkRacerOwner[pBike->bSlot] != -1) return;
    }
    nForward = pState->nTargetForward - pBike->nZ;
    nOffset = (-1 - pBike->nElapsed / 8) * (bSkidding ? 4 : 1) * pBike->nSteerLean * 4 -
              pBike->nLane + pState->nTargetLateral;
    nHeading = (ComputeVectorAngle(nForward, nOffset / 256) & 0xff) << ANGLE_BYTE_SHIFT;
    if (nHeading >= ANGLE_HALF_TURN) nHeading -= ANGLE_FULL_TURN;
    if (pBike->nGroundContact || abs(pBike->nLean) >= 14)
        IntegrateBikeLeanAngle(pBike, nHeading * 8, 0);
    nSpeed = (pBike->nSpeed >> 12) + (pBike->nSpeed >> 7) + (pBike->nSpeed >> 9);
    nTarget = pState->nTargetSpeed;
    if (nSpeed < nTarget && (!bSkidding || nSpeed < nTarget / 2)) {
        ApplyRacerDriveInput(pBike, DRIVE_THROTTLE);
        return;
    }
    if (nSpeed > nTarget) ApplyRacerDriveInput(pBike, DRIVE_BRAKE);
    else ApplyRacerDriveInput(pBike, DRIVE_COAST);
}

void __fastcall ApplyReceivedRemount(struct Racer *pBike);
int __fastcall GetCameraScrollBase(struct Racer *pBike);

// ApplyRemoteRacerPrediction @ 0x0040a100 -- __fastcall(ECX = entity, EDX = forward output), stack = lateral output; result in AL.
// Rider recovery can add the camera base twice; do not fold that branch into the common position update.
// FUNCTION: ROADRASH 0x0040a100
char __fastcall ApplyRemoteRacerPrediction(struct Entity *pEntity, int *pForward, int *pLateral)
{
    struct Racer *pBike;
    struct Rider *pRider;
    struct RacerSpec *pState;
    int nKind, nForward, nLateral, *pPrediction;
    BYTE bWideLean, bPending, bReset;

    nKind = pEntity->dwKind;
    if (nKind == NETWORK_ACTOR_BIKE) pBike = (struct Racer *)pEntity;
    else pBike = ((struct Rider *)pEntity)->pBike;
    pRider = pBike->pRider;
    pState = pRider->pSpec;
    bWideLean = pBike->bSkid > 40;
    bPending = ((RiderEjectionPacket *)g_abNetRecvEjection)[pBike->bSlot].bPresent;
    bReset = g_abNetRecvRemount[pBike->bSlot].abPayload[0];
    if (bPending && bReset && pRider->pBike->nMountState) ApplyReceivedRemount(pBike);
    if (bPending) {
        SetRacerStartPosition(pBike, pState);
    } else {
        if (nKind == NETWORK_ACTOR_BIKE) {
            if (LoadRacerPositionData((struct Entity *)pBike, pState)) return 0;
            if (pBike->nMountState != 2 && pBike->nMountState != 1) return 0;
        } else if (pRider->pBike->nMountState) {
            if (LoadRacerPositionData((struct Entity *)pEntity, pState) && !bReset) return 0;
            pState->nSnapForward += GetCameraScrollBase(pBike);
            if (bReset) {
                ApplyReceivedRemount(pBike);
                return 0;
            }
            if (pRider->pBike->nMountState) return 0;
        } else {
            if (LoadRacerPositionData((struct Entity *)pBike, pState)) return 0;
        }
    }
    pState->nSnapForward += GetCameraScrollBase(pBike);
    if (!bPending) {
        pPrediction = PredictRemoteRacerState(pBike->bSlot, g_dwFrameCounter);
        if (pPrediction) {
            pState->nSnapForward = pPrediction[2];
            pState->nSnapForward += GetCameraScrollBase(pBike);
            pState->nSnapLateral = pPrediction[0];
            pState->nSnapRise = pPrediction[1];
            pState->nSnapLateralSpeed = pPrediction[4];
            pState->nSnapVerticalSpeed = pPrediction[5];
            pState->nSnapSpeed = pPrediction[3];
        } else {
            return 0;
        }
    }
    nForward = pState->nSnapForward - pBike->nZ;
    nLateral = (-1 - pBike->nElapsed / 8) * (bWideLean ? 4 : 1) * pBike->nSteerLean * 4
               - pBike->nLane + pState->nSnapLateral;
    if (nForward > 0 && !pState->nSnapSpeed) pState->nSnapSpeed = 20000;
    if (pForward) *pForward = nForward;
    if (pLateral) *pLateral = nLateral;
    pBike->nLateralSpeed = pState->nSnapLateralSpeed;
    pBike->nVerticalSpeed = pState->nSnapVerticalSpeed;
    pBike->nSpeed = pState->nSnapSpeed;
    if (nForward <= 0) {
        if (bPending) ApplyReceivedRiderEjection(pBike);
        else {
            pState->nSnapSpeed = 0;
            pBike->nDriveLevel = 0;
            pBike->nSpeed = 0;
            pBike->nLateralSpeed = 0;
            pBike->nVerticalSpeed = 0;
            pBike->nDriveForce = 0;
            pBike->nSteerForce = 0;
            pBike->nVerticalAccel = 0;
        }
        return 0;
    }
    return 1;
}

// SteerRemoteRacer @ 0x0040a410 -- __fastcall(ECX = entity). The NOP at 0x0040a41c is the compiler's own,
// emitted from this source too; the body continues past it at 0x0040a41d.
// The byte angle becomes a signed binary angle before the lean integrator receives it scaled by eight.
// FUNCTION: ROADRASH 0x0040a410
void __fastcall SteerRemoteRacer(struct Entity *pEntity)
{
    struct Racer *pBike = (struct Racer *)pEntity;
    int nLateral, nForward;
    Angle nAngle;

    if (pEntity->dwKind != NETWORK_ACTOR_BIKE) pBike = ((struct Rider *)pEntity)->pBike;
    if (ApplyRemoteRacerPrediction(pEntity, &nForward, &nLateral)) {
        nAngle = (ComputeVectorAngle(nForward, nLateral / 256) & 0xff) * ANGLE_BYTE_STEP;
        if (nAngle >= ANGLE_HALF_TURN) nAngle -= ANGLE_FULL_TURN;
        if (pBike->nGroundContact || abs(pBike->nLean) >= 14)
            IntegrateBikeLeanAngle(pBike, nAngle * 8, 0);
    }
}

// CheckRacerCloseBehind @ 0x0040a4a0 -- __fastcall(ECX = bike, EDX = target); both separation bounds are exclusive.
// FUNCTION: ROADRASH 0x0040a4a0
char __fastcall CheckRacerCloseBehind(struct Racer *pBike, struct Racer *pTarget)
{
    int nBack = pBike->nZ - pBike->nHalfLength;
    int nFront = pTarget->nZ + pTarget->nHalfLength;

    if (nFront < nBack && nBack - nFront < 0xf0)
        return abs(pBike->nLane - pTarget->nLane) < 0x8000;
    return 0;
}

// HandleRacerStateBlock @ 0x0040a4f0 -- __fastcall(ECX = bike); follows target lateral position unless non-cop gap is too large.
// FUNCTION: ROADRASH 0x0040a4f0
void __fastcall HandleRacerStateBlock(struct Racer *pBike)
{
    struct Rider *pRider = pBike->pRider;
    struct RacerSpec *pState = pRider->pSpec;
    int nTarget;

    if (!SetObstacleAvoidanceTargets(pBike)) {
        SetLaneCruiseTargets(pBike);
        nTarget = pState->pTarget->nLane;
        if (abs(pState->nTargetLateral - nTarget) >= 0x9000 &&
            (!g_pCopRacer || g_pCopRacer->pRider != pRider)) {
            HandleRacerStateCruise(pBike);
            return;
        }
        pState->nTargetLateral = nTarget;
    }
    DriveRacerToTargets(pBike);
}

// HandleRacerStateChaseMaxSpeed @ 0x0040a560 -- __fastcall(ECX = bike); state 6, which no transition
// commits. Copies target coordinates and maximum speed.
// FUNCTION: ROADRASH 0x0040a560
void __fastcall HandleRacerStateChaseMaxSpeed(struct Racer *pBike)
{
    struct RacerSpec *pState = pBike->pRider->pSpec;

    if (!SetObstacleAvoidanceTargets(pBike)) {
        pState->nTargetSpeed = pState->nMaxSpeed;
        pState->nTargetForward = pState->pTarget->nZ;
        pState->nTargetLateral = pState->pTarget->nLane;
    }
    DriveRacerToTargets(pBike);
}

// HandleRacerStateChaseKeepSpeed @ 0x0040a5b0 -- __fastcall(ECX = bike); state 7, which no transition
// commits. Preserves target speed when aiming.
// FUNCTION: ROADRASH 0x0040a5b0
void __fastcall HandleRacerStateChaseKeepSpeed(struct Racer *pBike)
{
    struct RacerSpec *pState = pBike->pRider->pSpec;

    if (!SetObstacleAvoidanceTargets(pBike)) {
        pState->nTargetForward = pState->pTarget->nZ;
        pState->nTargetLateral = pState->pTarget->nLane;
    }
    DriveRacerToTargets(pBike);
}

extern BYTE g_bDemoMode;

// UpdateFallenRiderRemount @ 0x0040a600 -- __fastcall(ECX = bike); state-table slot 8 handles local recovery and remote dispatch.
// The player's walker checks both road envelopes on a bShape 1 tile; every local walker copies heading to
// the rider's nHeading; only this path resets a completed remount.
// FUNCTION: ROADRASH 0x0040a600
void __fastcall UpdateFallenRiderRemount(struct Racer *pBike)
{
    struct Rider *pRider = pBike->pRider;
    struct RacerSpec *pState = pRider->pSpec;
    AnimChannel *pChannel = (AnimChannel *)&pRider->dwAnimCans;
    struct RoadTile *pTile;
    int nForward, nLateral, nPosition;

    if (pBike->nRacerKind == RACER_KIND_REMOTE) {
        UpdateRemoteFallenRiderWalk(pBike);
        return;
    }
    if (pBike->nMountState == BIKE_FALLEN) {
        if (pState->anStateTicks[(signed char)*(BYTE *)&pState->nState] > 1200 &&
            (!g_pCopRacer || g_pCopRacer->pRider != pRider)) {
            if (!pBike->nBikeHealth) {
                if (g_pPlayerRacer == pBike) EndRaceWithOutcome(5, 180);
                pRider->nSpeed = 0;
                if ((signed char)pChannel->bSeq != RIDER_ANIM_WAIT) SetRacerAnimation(pChannel, RIDER_ANIM_WAIT);
            } else {
                SetRacerAnimation(pChannel, RIDER_ANIM_REMOUNT);
                SetRacerNextAnimation(pChannel, RIDER_ANIM_IDLE);
                pBike->nMountState = BIKE_REMOUNTING;
            }
        }
        if ((signed char)pChannel->bSeq == RIDER_ANIM_WALK) {
            if (g_pPlayerRacer == pBike && !(pRider->bFlags & RACER_FLAG_10)) {
                pTile = (struct RoadTile *)pBike->pStepToTile;
                if ((signed char)pTile->bShape == 1) {
                    nPosition = pBike->nLane >> 8;
                    if (nPosition < pTile->anBank[0][0] || pTile->anBank[1][0] < nPosition) {
                        EndRaceWithOutcome(5, 180);
                        pBike->nBikeHealth = 0;
                        return;
                    }
                    nPosition = pRider->nLane >> 8;
                    pTile = (struct RoadTile *)pRider->pStepToTile;
                    if (nPosition < pTile->anBank[0][0] || pTile->anBank[1][0] < nPosition) {
                        EndRaceWithOutcome(5, 180);
                        pBike->nBikeHealth = 0;
                        return;
                    }
                }
            }
            nForward = pBike->nZ - pRider->nZ;
            nLateral = pBike->nLane - pRider->nLane - 6000;
            if (abs(nForward) <= GetRiderWalkSpeed(pBike) / 128 && abs(nLateral) <= 6000) {
                if (!pBike->nBikeHealth) {
                    pRider->nSpeed = 0;
                    SetRacerAnimation(pChannel, RIDER_ANIM_WAIT);
                    return;
                }
                pRider->nLane += 6000;
                pBike->nLane = pRider->nLane;
                pRider->nSpeed = 0;
                SetRacerAnimation(pChannel, RIDER_ANIM_REMOUNT);
                SetRacerNextAnimation(pChannel, RIDER_ANIM_IDLE);
                pBike->nMountState = BIKE_REMOUNTING;
                return;
            }
            if ((g_dwInputMask & RIDER_WALK_MASK) && g_pPlayerRacer == pBike && !g_bDemoMode && g_nGameRaceState == 1) {
                if ((g_dwInputMask & RIDER_WALK_BACKWARD) && nForward < 0) nForward = -1;
                else if ((g_dwInputMask & RIDER_WALK_FORWARD) && nForward > 0) nForward = 1;
                else nForward = 0;
                if (g_dwInputMask & RIDER_WALK_LEFT) nLateral = -256;
                else nLateral = (g_dwInputMask & RIDER_WALK_RIGHT) >> 5;
                pState->anStateTicks[(signed char)*(BYTE *)&pState->nState] = 0;
            }
            pRider->nTravelHeading = (ComputeVectorAngle(nForward, nLateral / 256) & 0xff) * ANGLE_BYTE_STEP;
            if (pRider->nTravelHeading > ANGLE_HALF_TURN) pRider->nTravelHeading -= ANGLE_FULL_TURN;
            pRider->nSpeed = GetRiderWalkSpeed(pBike);
            pRider->nHeading = pRider->nTravelHeading;
            return;
        }
        if ((signed char)pChannel->bSeq == RIDER_ANIM_WAIT) {
            if (!pBike->nBikeHealth && AbsDifference(pRider->nZ, pBike->nZ) < 80) {
                if ((signed char)pChannel->bLoops < 1) return;
                if (g_pPlayerRacer == pBike && !(pRider->bFlags & RACER_FLAG_10)) {
                    EndRaceWithOutcome(5, 180);
                    return;
                }
                pBike->nBikeHealth = pBike->nBikeHealthMax / 4;
                return;
            }
            if ((signed char)pChannel->bLoops >= 2) SetRacerNextAnimation(pChannel, RIDER_ANIM_WALK);
        }
    } else if (pBike->nMountState == BIKE_REMOUNTING && (signed char)pChannel->bSeq != RIDER_ANIM_REMOUNT) {
        ResetRiderState(pBike);
    }
}

// GetRiderWalkSpeed @ 0x0040a9d0 -- __fastcall(ECX = bike, unused); every caller supplies the receiver.
// FUNCTION: ROADRASH 0x0040a9d0
int __fastcall GetRiderWalkSpeed(struct Racer *pBike)
{
    (void)pBike;
    return 1200;
}

// UpdateRemoteFallenRiderWalk @ 0x0040a9e0 -- __fastcall(ECX = bike); the remote fallen rider
// consumes its queued input. Heading 0x80 remains positive 0x00800000, and this remote path does
// not copy the target heading into the rider's nHeading.
// FUNCTION: ROADRASH 0x0040a9e0
void __fastcall UpdateRemoteFallenRiderWalk(struct Racer *pBike)
{
    struct Rider *pRider = pBike->pRider;
    struct RacerSpec *pState = pRider->pSpec;
    AnimChannel *pChannel = (AnimChannel *)&pRider->dwAnimCans;
    int nForward, nLateral, nHeading;
    DWORD dwInput;

    if (pBike->nMountState != BIKE_FALLEN) return;
    if (pState->anStateTicks[(signed char)pState->nState] > 1200 &&
        (!g_pCopRacer || g_pCopRacer->pRider != pRider)) {
        if (!pBike->nBikeHealth) {
            if (g_pPlayerRacer == pBike) EndRaceWithOutcome(5, 180);
            pRider->nSpeed = 0;
            if ((signed char)pChannel->bSeq != RIDER_ANIM_WAIT) SetRacerAnimation(pChannel, RIDER_ANIM_WAIT);
        } else {
            SetRacerAnimation(pChannel, RIDER_ANIM_REMOUNT);
            SetRacerNextAnimation(pChannel, RIDER_ANIM_IDLE);
            pBike->nMountState = BIKE_REMOUNTING;
        }
    }
    if ((signed char)pChannel->bSeq == RIDER_ANIM_WALK) {
        nForward = pBike->nZ - pRider->nZ;
        nLateral = pBike->nLane - pRider->nLane - 6000;
        if (abs(nForward) <= GetRiderWalkSpeed(pBike) / 128 && abs(nLateral) <= 6000) {
            if (!pBike->nBikeHealth) {
                pRider->nSpeed = 0;
                SetRacerAnimation(pChannel, RIDER_ANIM_WAIT);
                return;
            }
            pRider->nLane += 6000;
            pBike->nLane = pRider->nLane;
            pRider->nSpeed = 0;
            SetRacerAnimation(pChannel, RIDER_ANIM_REMOUNT);
            SetRacerNextAnimation(pChannel, RIDER_ANIM_IDLE);
            pBike->nMountState = BIKE_REMOUNTING;
            return;
        }
        dwInput = TakeReceivedRacerInput(pBike);
        if (dwInput & RIDER_WALK_MASK) {
            if ((dwInput & RIDER_WALK_BACKWARD) && nForward < 0) nForward = -1;
            else if ((dwInput & RIDER_WALK_FORWARD) && nForward > 0) nForward = 1;
            else nForward = 0;
            if (dwInput & RIDER_WALK_LEFT) nLateral = -256;
            else nLateral = (dwInput & RIDER_WALK_RIGHT) >> 5;
            pState->anStateTicks[(signed char)pState->nState] = 0;
        }
        nHeading = (ComputeVectorAngle(nForward, nLateral / 256) & 0xff) * ANGLE_BYTE_STEP;
        pRider->nTravelHeading = nHeading;
        if (nHeading > ANGLE_HALF_TURN) pRider->nTravelHeading = nHeading - ANGLE_FULL_TURN;
        pRider->nSpeed = GetRiderWalkSpeed(pBike);
        return;
    }
    if ((signed char)pChannel->bSeq == RIDER_ANIM_WAIT) {
        if (!pBike->nBikeHealth && AbsDifference(pRider->nZ, pBike->nZ) < 80) {
            if ((signed char)pChannel->bLoops < 1) return;
            pBike->nBikeHealth = pBike->nBikeHealthMax / 4;
            return;
        }
        if ((signed char)pChannel->bLoops >= 2) SetRacerNextAnimation(pChannel, RIDER_ANIM_WALK);
    }
}


// HandleRacerStateThrownNop @ 0x0040ac60 -- state callback, ECX = bike; retail is a bare RET.
// FUNCTION: ROADRASH 0x0040ac60
void __fastcall HandleRacerStateThrownNop(struct Racer *pBike) {}

// SetRacerAnimation @ 0x0040ac70 -- __fastcall(ECX = channel, DL = signed sequence), result in AL.
// The fallback is attempted only after rejection; sequence -1 succeeds before indexing this table.
// FUNCTION: ROADRASH 0x0040ac70
char __fastcall SetRacerAnimation(AnimChannel *pChannel, signed char bSequence)
{
    if (!SetRiderAnimSequence(pChannel, bSequence)) {
        return SetRiderAnimSequence(pChannel, (BYTE)g_anRiderAnimMap[bSequence]);
    }
    return 1;
}

// SetRacerNextAnimation @ 0x0040aca0 -- __fastcall(ECX = channel, DL = signed next sequence), result in AL.
// This sets the next sequence with fallback, not the current frame index.
// FUNCTION: ROADRASH 0x0040aca0
char __fastcall SetRacerNextAnimation(AnimChannel *pChannel, signed char bSequence)
{
    if (!SetRiderAnimNext(pChannel, bSequence)) {
        return SetRiderAnimNext(pChannel, (BYTE)g_anRiderAnimMap[bSequence]);
    }
    return 1;
}

extern BYTE g_bJoystickEnabled, g_bDemoMode;
extern int g_nJoyThrottleAxis, g_nJoySteerAxis;

// ApplyRacerDriveInput @ 0x0040acd0 -- __fastcall(ECX = bike, EDX = drive command).
// FUNCTION: ROADRASH 0x0040acd0
void __fastcall ApplyRacerDriveInput(struct Racer *pBike, int nInput)
{
    if (nInput == DRIVE_THROTTLE) {
        RampRacerThrottleToTarget(pBike, pBike->nThrottleMax);
        return;
    }
    if (nInput == DRIVE_BRAKE) {
        RampRacerBrakeToTarget(pBike, pBike->nBrakeMax);
        return;
    }
    if (pBike->nDriveLevel >= 0) RampRacerThrottleToTarget(pBike, 0);
    else RampRacerBrakeToTarget(pBike, 0);
}

// ApplyRacerJoystickThrottle @ 0x0040ad10 -- __fastcall(ECX = bike); tail call into the throttle ramp.
// The analog target is the full throttle nThrottleMax less the joystick throttle axis.
// FUNCTION: ROADRASH 0x0040ad10
void __fastcall ApplyRacerJoystickThrottle(struct Racer *pBike)
{
    RampRacerThrottleToTarget(pBike, pBike->nThrottleMax - g_nJoyThrottleAxis);
}

// ApplyRacerSteering @ 0x0040ad30 -- __fastcall(ECX = bike, EDX = direction), lean on stack, RET 4.
// A turn is a fixed 0x20 each way, or the joystick axis (less 0x20 to the left) while a joystick
// is enabled outside a demo race. With no turn the lean alone steers, then is negated.
// FUNCTION: ROADRASH 0x0040ad30
void __fastcall ApplyRacerSteering(struct Racer *pBike, int nDirection, int nLean)
{
    int nSteer;

    if (nDirection == STEER_LEFT) {
        if (g_bJoystickEnabled && !g_bDemoMode) nSteer = g_nJoySteerAxis - 0x20;
        else nSteer = -0x20;
    } else if (nDirection == STEER_RIGHT) {
        if (g_bJoystickEnabled && !g_bDemoMode) nSteer = g_nJoySteerAxis;
        else nSteer = 0x20;
    } else if (nLean) {
        nSteer = nLean << 5;
        nLean = -nLean;
    } else {
        nSteer = 0;
    }
    IntegrateBikeLeanAngle(pBike, nSteer << ANGLE_BYTE_SHIFT, nLean);
}

extern int g_nRaceEndDelay;

// RampRacerThrottleToTarget @ 0x0040adb0 -- __fastcall(ECX = bike, EDX = target); 32-bit wrapped products.
// FUNCTION: ROADRASH 0x0040adb0
void __fastcall RampRacerThrottleToTarget(struct Racer *pBike, int nTarget)
{
    if (rr95_native120_capture_throttle(pBike, nTarget)) return; BYTE bFlags = pBike->bFlags;
    int nThrottle, nStep, nLimit;

    if ((bFlags & RACER_FLOW_FINISHED) || (g_pPlayerRacer == pBike && g_nRaceEndDelay > 0)) {
        RampRacerBrakeToTarget(pBike, pBike->nBrakeMax);
        return;
    }
    nThrottle = pBike->nDriveLevel;
    nLimit = pBike->nThrottleMax;
    if (nTarget > nLimit) nTarget = nLimit;
    if (nThrottle < nTarget) {
        nStep = pBike->nElapsed * pBike->nThrottleRiseStep;
        if (nStep < nTarget - nThrottle) nThrottle += nStep;
        else nThrottle = nTarget;
    } else if (nThrottle > nTarget) {
        nStep = pBike->nElapsed * pBike->nThrottleFallStep;
        if (nStep < nThrottle - nTarget) nThrottle -= nStep;
        else nThrottle = nTarget;
    }
    if (!pBike->bDriveCut) {
        if (nThrottle > 0) {
#if defined(_WIN64)
            pBike->nDriveForce = (pBike->aanGear[pBike->nGear][1] * nThrottle) >> 16;
#else
            pBike->nDriveForce = (*(int *)(((BYTE *)pBike) + 0x1d0 + pBike->nGear * 16) * nThrottle) >> 16;
#endif
            if (bFlags & 0x20) pBike->nDriveForce = (pBike->nDriveForce * g_anNitroParams[1]) >> 8;
        } else {
            pBike->nDriveForce = nThrottle >> 8;
        }
    } else {
        pBike->nDriveForce = 0;
    }
    pBike->nDriveLevel = nThrottle;
}

// RampRacerBrakeToTarget @ 0x0040aea0 -- __fastcall(ECX = bike, EDX = target).
// Retail compares the release step with the current value, not its distance from the target.
// FUNCTION: ROADRASH 0x0040aea0
void __fastcall RampRacerBrakeToTarget(struct Racer *pBike, int nTarget)
{
    if (rr95_native120_capture_brake(pBike, nTarget)) return; int nSpeed = pBike->nSpeed;
    int nStep, nBrake;

    if (nSpeed) {
        nBrake = pBike->nDriveLevel;
        if (pBike->bFlags & 0x10) nTarget = (pBike->nBrakeMax * 0x180) / 256;
        else if (nTarget < pBike->nBrakeMax) nTarget = pBike->nBrakeMax;
        if (nBrake < nTarget) {
            nStep = pBike->nElapsed * pBike->nBrakeRiseStep;
            if (nStep < nBrake - nTarget) nBrake -= nStep;
            else nBrake = nTarget;
        } else if (nBrake > nTarget) {
            nStep = pBike->nElapsed * pBike->nBrakeFallStep;
            if (nBrake > nStep) nBrake += nStep;
            else nBrake = nTarget;
        }
    } else {
        nBrake = 0;
    }
    if (nSpeed < 0) {
        pBike->nDriveForce = -nBrake >> 8;
        pBike->nDriveLevel = nBrake;
    } else {
        pBike->nDriveForce = nBrake >> 8;
        pBike->nDriveLevel = nBrake;
    }
}

// Nitro tuning from the player's bike spec: charge rate, boost factor/256, capacity, charges left and fire
// threshold; nothing reads the sixth.
// GLOBAL: ROADRASH 0x00465a28
int g_anNitroParams[6] = {0x11, 0x180, 0x78, 0x64, 0x1e, 0x0f};

// The nitro routines follow IntegrateBikeLeanAngle @ 0x0040af50 below.
// The tuning image retains its original owner and link position here.


// IntegrateBikeLeanAngle @ 0x0040af50 -- __fastcall(ECX = bike, EDX = angle), stack = signed steering input.
// The angle is clamped to an eighth of a turn (45 degrees) and its sine sets the lean target.
// Divisions by 256 truncate toward zero (not >> 8). When the gap exceeds the step, input toward the target adds the gain
// step to the plain step (each else binds to the second if), unclamped, so the lean can pass the target.
// FUNCTION: ROADRASH 0x0040af50
void __fastcall IntegrateBikeLeanAngle(struct Racer *pBike, Angle nAngle, int nInput)
{
    int nSpeed, nTarget, nLimit, nStep, nLean, nExtra;

    if (rr95_native120_capture_lean(pBike, nAngle, nInput)) return; nSpeed = pBike->nSpeed;
    if (nSpeed <= 0) {
        pBike->nSteerForce = 0;
        pBike->nLateralSpeed = 0;
        return;
    }
    if (nAngle > ANGLE_FULL_TURN / 8) nAngle = ANGLE_FULL_TURN / 8;
    if (nAngle < -(ANGLE_FULL_TURN / 8)) nAngle = -(ANGLE_FULL_TURN / 8);
    nTarget = (GetSineForAngle(ANGLE_TO_SINE_INDEX(nAngle)) / 256 * nSpeed) / pBike->nLeanToLateral;
    nExtra = nInput ? pBike->nLeanLimit / 4 : 0;
    nLimit = nExtra + pBike->nLeanLimit;
    if (nLimit < nTarget) nTarget = nLimit;
    else if (nTarget < -nLimit) nTarget = -nLimit;
    nLean = pBike->nSteerLean;
    pBike->nPrevSteerLean = nLean;
    if (nTarget && abs(nTarget) > abs(nLean)) nStep = pBike->nLeanInStep;
    else nStep = pBike->nLeanOutStep;
    nStep *= pBike->nElapsed;
    if (nLean > nTarget) {
        if (nLean - nTarget > nStep) {
            if (nInput < 0) nLean -= pBike->nLeanGainWith * nStep / 256;
            if (nInput > 0) nLean -= pBike->nLeanGainAgainst * nStep / 256;
            else if (!rr95_lean_fix_enabled() || !nInput) nLean -= nStep;
        } else nLean = nTarget;
    } else if (nLean < nTarget) {
        if (nTarget - nLean > nStep) {
            if (nInput > 0) nLean += pBike->nLeanGainWith * nStep / 256;
            if (nInput < 0) nLean += pBike->nLeanGainAgainst * nStep / 256;
            else if (!rr95_lean_fix_enabled() || !nInput) nLean += nStep;
        } else nLean = nTarget;
    }
    pBike->nSteerLean = nLean;
    pBike->nLateralSpeed = nLean / 256 * pBike->nLeanToLateral;
}

// Nitro tuning from the player's bike spec: charge rate, boost factor/256, capacity, charges left and fire
// threshold; nothing reads the sixth.

// PublishNitroParamsToGlobals @ 0x0040b0e0 -- __fastcall(ECX = six spec dwords or null); the charge always restarts full.
// FUNCTION: ROADRASH 0x0040b0e0
void __fastcall PublishNitroParamsToGlobals(DWORD *pParams)
{
    if (pParams) memcpy(g_anNitroParams, pParams, sizeof(g_anNitroParams));
    g_nNitroCharge = g_anNitroParams[2] << 8;
}

// ActivateNitroBoost @ 0x0040b110 -- __fastcall(ECX = bike).
// Charge uses signed division by 256; activation consumes one remaining boost.
// FUNCTION: ROADRASH 0x0040b110
void __fastcall ActivateNitroBoost(struct Racer *pBike)
{
    if (!(pBike->bFlags & RACER_NITRO_ACTIVE) && g_anNitroParams[3] > 0 &&
        g_nNitroCharge / 256 >= g_anNitroParams[4]) {
        --g_anNitroParams[3];
        pBike->bFlags |= RACER_NITRO_ACTIVE;
        QueueAudioEvent(EVENT_NITRO_ON, (DWORD *)&pBike->nZ, (DWORD *)&pBike->nSpeed);
    }
}

// DeactivateNitroBoost @ 0x0040b170 -- __fastcall(ECX = bike).
// The event observes the active bit before it is cleared; charge is not reset.
// FUNCTION: ROADRASH 0x0040b170
void __fastcall DeactivateNitroBoost(struct Racer *pBike)
{
    if (pBike->bFlags & RACER_NITRO_ACTIVE) {
        QueueAudioEvent(EVENT_NITRO_OFF, (DWORD *)&pBike->nZ, (DWORD *)&pBike->nSpeed);
        pBike->bFlags &= ~RACER_NITRO_ACTIVE;
    }
}

// UpdateNitroBoost @ 0x0040b1a0 -- __fastcall(ECX = bike).
// Both exhaustion and recharge can overshoot; neither branch clamps charge.
// FUNCTION: ROADRASH 0x0040b1a0
void __fastcall UpdateNitroBoost(struct Racer *pBike)
{
    if (pBike->bFlags & RACER_NITRO_ACTIVE) {
        g_nNitroCharge -= pBike->nElapsed << 8;
        if (g_nNitroCharge <= 0) DeactivateNitroBoost(pBike);
    } else if (g_nNitroCharge / 256 < g_anNitroParams[2]) {
        g_nNitroCharge += pBike->nElapsed * g_anNitroParams[0];
    }
}
