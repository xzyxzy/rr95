#include "../compat/taunt_bridge.h"
#include "../compat/city_pedestrian_fix_bridge.h"
#include "../compat/native_120hz_bridge.h"
#include "../compat/vibration_bridge.h"
#include "RACERFLOW.H"
#include "BIKEIMPACT.H"
#include "TRAFFICVIEW.H"

extern int DAT_0046dcd8;
extern BYTE g_bDemoMode;
int __fastcall ClassifyRoadSurfaceZone(struct RoadTile *pTile, int nPosition);

// GLOBAL: ROADRASH 0x0046dce0
int g_nBalanceLossTicks = 0;
extern int g_anSurfaceTraction[4];
extern int g_anSurfaceSlideSteerGain[4];
extern int g_anSurfaceSlideLeanGain[4];
extern int g_anSurfaceSlideSpeedLoss[4];
// The intact table is defined later in this file, after the surface tables. Keep this declaration
// here: moving its storage must not change UpdateRacerSteering's code generation.
extern int g_anRoughSteerScale[8][4];

enum { STEER_BALANCE_LOST = 0x01, STEER_SLIDING = 0x04, STEER_POWER_SLIDE = 0x08, STEER_BRAKE_SLIDE = 0x10 };

// UpdateRacerSteering @ 0x00438c70 -- __fastcall(ECX = bike).
// Surface coefficients are copied from the image at 0x0046dce8..0x0046dda7.
// Each fixed-point product wraps before truncation toward zero. The slide amount
// narrows to a signed byte before the speed-loss test, and the player's balance
// timer can eject the rider through ThrowRiderFromBike. The DWORD-typed reads keep
// retail's separate loads of nGroundContact, nElapsed and nSpeed.
// The coefficient tables are read through a byte offset, which retail keeps in EBP.
// FUNCTION: ROADRASH 0x00438c70
void __fastcall UpdateRacerSteering(struct Racer *pBike)
{
    signed char bSurface = (signed char)ClassifyRoadSurfaceZone((struct RoadTile *)pBike->pTile, pBike->nLane);
    int nBase = g_anSurfaceTraction[bSurface];
    int nOffset = bSurface * 4;
    int nForce;
    BYTE bFlags;
    int nCapacity, nThrottle, nAngle, nThrottleMagnitude, nDemand, nSteer;

    if (*(DWORD *)&pBike->nGroundContact && !pBike->nMountState) {
        pBike->nSteerForce = 0;
        if (pBike->nSpeed <= 0) pBike->nSteerLean = 0;
        pBike->nGripLossTimer += rr95_native120_delta(pBike, RR120_GRIP, -(int)*(DWORD *)&pBike->nElapsed);
        if (pBike->nGripLossTimer < 0) pBike->nGripLossTimer = 0;
        if (pBike->bSkid) {
            nCapacity = ((pBike->nSlideGrip - (pBike->nGripLossTimer << 12) / 256) *
                         pBike->nGripScale) / 256 * nBase / 256 * pBike->nGroundContact / 256;
            if (nCapacity < 0) nCapacity = 0;
        } else {
            nCapacity = ((pBike->nGrip - (pBike->nGripLossTimer << 12) / 256) *
                         pBike->nGripScale) / 256 * nBase / 256 * pBike->nGroundContact / 256;
            if (nCapacity < 0) nCapacity = 0;
        }
        if (pBike == g_pPlayerRacer) { rr95_vibration_surface(pBike, bSurface);
            if (!g_bDemoMode && pBike->nFullLeanGripNeed > nCapacity &&
                abs(pBike->nSteerLean) >= pBike->nLeanLimit) {
                pBike->bSteerFlags = STEER_BALANCE_LOST;
                g_nBalanceLossTicks += rr95_native120_delta(pBike, RR120_BALANCE, pBike->nElapsed);
                if (g_nBalanceLossTicks > 25) {
                    int anRiderImpulse[3], anBikeImpulse[3];

                    anRiderImpulse[1] = 0;
                    anRiderImpulse[2] = 0;
                    anRiderImpulse[0] = -0x600;
                    anBikeImpulse[1] = 0;
                    anBikeImpulse[2] = 0;
                    anBikeImpulse[0] = 0x400;
                    ThrowRiderFromBike(pBike, anRiderImpulse, anBikeImpulse, IMPACT_FALL);
                }
            } else {
                pBike->bSteerFlags = 0;
                g_nBalanceLossTicks = 0; rr95_native120_clear(pBike, RR120_BALANCE);
            }
        } else pBike->bSteerFlags = 0;
        if (pBike->nDriveForce > pBike->nResistance)
            nThrottle = pBike->nDriveForce - pBike->nResistance;
        else if (pBike->nDriveForce > 0) nThrottle = 0;
        else nThrottle = ((pBike->nSpeed <= 0) - 1) & pBike->nDriveForce;
        nSteer = pBike->nSteerLean;
        nThrottleMagnitude = abs(nThrottle);
        nDemand = nThrottleMagnitude + abs((int)*(DWORD *)&pBike->nSpeed / 2048 * (nSteer >> 8));
        if (nCapacity < nDemand && (int)*(DWORD *)&pBike->nSpeed >= 0) {
            if (bSurface > 1) {
                // Storing through an alias keeps retail's load of the limit after the store.
                int *pSteer = &pBike->nSteerLean;

                *pSteer =
                    rr95_native120_rough_lean(pBike, nSteer, *(int *)((BYTE *)g_anRoughSteerScale[(*(DWORD *)&pBike->nZ & 0x700) >> 8] + nOffset));
                if (pBike->nSteerLean > pBike->nLeanLimit)
                    pBike->nSteerLean = pBike->nLeanLimit;
                else if (pBike->nSteerLean < -pBike->nLeanLimit)
                    pBike->nSteerLean = -pBike->nLeanLimit;
            }
            nSteer = rr95_native120_lean_rate(pBike->nSteerLean - pBike->nPrevSteerLean) *
                     *(int *)((BYTE *)g_anSurfaceSlideLeanGain + nOffset) / 256;
            nForce = *(int *)((BYTE *)g_anSurfaceSlideSteerGain + nOffset) * pBike->nSteerLean / 256 + nSteer;
            pBike->bSkid = (signed char)(nDemand - nCapacity);
            if (pBike->bSkid > 40) {
                pBike->nSpeed += rr95_native120_delta(pBike, RR120_SPEED, -*(int *)((BYTE *)g_anSurfaceSlideSpeedLoss + nOffset));
                if (pBike->nSpeed < 0) pBike->nSpeed = 0;
            }
            bFlags = pBike->bSteerFlags | STEER_SLIDING;
            pBike->bSteerFlags = bFlags;
            if (nCapacity < nThrottleMagnitude) {
                if (nThrottle > 0) pBike->bSteerFlags = bFlags | STEER_POWER_SLIDE;
                else pBike->bSteerFlags = bFlags | STEER_BRAKE_SLIDE;
            }
        } else {
            pBike->bSkid = 0;
            nForce = nSteer;
        }
        if (nThrottle < 0) nForce = pBike->nBrakeSteerScale * nForce / 256;
        pBike->nSteerForce += nForce >> 8;
        nSteer = pBike->nSteerLean;
        if (pBike->nSpeed < 4000) nSteer /= 2;
        else if (pBike->nSpeed > 8000) nSteer += nSteer / 8;
        nAngle = ComputeVectorAngle(DAT_0046dcd8, nSteer / 256) << ANGLE_BYTE_SHIFT;
        pBike->nLean = nAngle;
        if (nAngle > ANGLE_HALF_TURN) pBike->nLean = nAngle - ANGLE_FULL_TURN;
    } else {
        nAngle = ComputeVectorAngle(DAT_0046dcd8, pBike->nSteerLean / 256) << ANGLE_BYTE_SHIFT;
        pBike->nLean = nAngle;
        if (nAngle > ANGLE_HALF_TURN) pBike->nLean = nAngle - ANGLE_FULL_TURN;
        pBike->nDriveForce = 0;
        pBike->nSteerForce = 0;
        pBike->nLateralSpeed = 0;
        pBike->bSkid = 0;
    }
}

// The separate image word after the rough-steer table is defined at the end of this file.
extern int DAT_0046dda8;

#ifndef STATIC_ASSERT
#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
#define STATIC_ASSERT(cond, name) _Static_assert(cond, #name)
#else
#define STATIC_ASSERT(cond, name) typedef char name[(cond) ? 1 : -1]
#endif
#endif

#if defined(_WIN64)
STATIC_ASSERT(sizeof(struct Entity) == 0x238, EntitySize);
#else
STATIC_ASSERT(sizeof(struct Entity) == 0x1c0, EntitySize);
#endif

// GLOBAL: ROADRASH 0x0046dce4
signed char g_abSurfaceZoneDrag[4] = {0, 2, 20, 30};
extern int g_nRacerAcceleration;

// CalculateRacerSpeed @ 0x004390c0 -- __fastcall(ECX = entity), publishes the acceleration consumed by subsequent physics.
// Forward speed crossing zero becomes 100 only under positive throttle; reverse speed is capped at zero.
// FUNCTION: ROADRASH 0x004390c0
void __fastcall CalculateRacerSpeed(struct Entity *pEntity)
{
    int nMagnitude = abs(pEntity->nSpeed);
    int nSurfaceDrag, nDamping, nSpeed, nThrottle, nResistance, nDrag, nAcceleration;

    if (pEntity->nGroundContact) {
        nSurfaceDrag = g_abSurfaceZoneDrag[ClassifyRoadSurfaceZone((struct RoadTile *)pEntity->pTile, pEntity->nLane)];
        pEntity->nSurfaceDrag = nSurfaceDrag;
        nSurfaceDrag = (nSurfaceDrag * nMagnitude >> 14) + pEntity->nRollDrag;
    } else {
        nMagnitude >>= 2;
        nSurfaceDrag = 0;
    }
    nDrag = pEntity->nAirDrag * (nMagnitude >> 8) >> 8;
    pEntity->nResistance = nDrag;
    nResistance = nDrag + nSurfaceDrag;
    pEntity->nResistance = nResistance;
    nDamping = abs(pEntity->nSteerForce) / 16;
    nSpeed = pEntity->nSpeed;
    if (nSpeed >= 0) {
        nThrottle = pEntity->nDriveForce;
        nAcceleration = nThrottle - nResistance - nDamping;
        nSpeed += rr95_native120_delta(pEntity, RR120_SPEED, pEntity->nElapsed * nAcceleration);
        if (nSpeed <= 0) pEntity->nSpeed = ((nThrottle <= 0) - 1) & 100;
        else pEntity->nSpeed = nSpeed;
    } else {
        nAcceleration = pEntity->nDriveForce + abs(nDamping + nResistance);
        nSpeed += rr95_native120_delta(pEntity, RR120_SPEED, pEntity->nElapsed * nAcceleration);
        if (nSpeed > 0) pEntity->nSpeed = 0;
        else pEntity->nSpeed = nSpeed;
    }
    g_nRacerAcceleration = nAcceleration;
}

// Retail keeps the surface traction and slide tables right after the drag table.
// GLOBAL: ROADRASH 0x0046dce8
int g_anSurfaceTraction[4] = {256, 240, 128, 100};
// GLOBAL: ROADRASH 0x0046dcf8
int g_anSurfaceSlideSteerGain[4] = {230, 230, 128, 100};
// GLOBAL: ROADRASH 0x0046dd08
int g_anSurfaceSlideLeanGain[4] = {6, 5, 1, 1};
// GLOBAL: ROADRASH 0x0046dd18
int g_anSurfaceSlideSpeedLoss[4] = {12, 12, 0, 0};

// Rough-steering coefficients @ 0x0046dd28, after the surface tables
// as in retail. UpdateRacerSteering @ 0x00438c70 -- __fastcall(ECX = racer)
// indexes the eight rows with position bits 0x700 and the four columns with the
// road zone; its sole table load is at 0x00438ee8.
// GLOBAL: ROADRASH 0x0046dd28
int g_anRoughSteerScale[8][4] = {
    {256, 256, 247, 242}, {256, 256, 264, 269},
    {256, 256, 249, 244}, {256, 256, 268, 273},
    {256, 256, 243, 238}, {256, 256, 268, 273},
    {256, 256, 245, 240}, {256, 256, 264, 269}
};

// Separate, unreferenced 0x1010 image word (fresh Ghidra xref check), not another
// row of coefficients; retail keeps it right after the table.
// GLOBAL: ROADRASH 0x0046dda8
int DAT_0046dda8 = 0x1010;

#include "RACERCONTROL.H"
#include "NETSTATEIN.H"
#include "RACEMOVE.H"

// SPRITEQUAD.H brings RENDERREC.H in ahead of RACEMOVE.H, so these two are declared here. The second
// parameter is unnamed on purpose: named, it moves IntegrateStepCurveAndGrade and AdvanceRacerFrame.
void __fastcall UpdateRacerNode(struct Entity *pRacer, int);
void __fastcall LatchForkBranch(int nBranch);

enum { RACER_GEAR_LOWEST = 0, RACER_GEAR_HIGHEST = 6 };

// UpdateRacerGear @ 0x004391d0 -- __fastcall(ECX = bike).
// Clamp the current gear before indexing its 0x10-byte thresholds, then shift at most once.
// Equality at either threshold keeps the gear unchanged.
// FUNCTION: ROADRASH 0x004391d0
void __fastcall UpdateRacerGear(struct Racer *pBike)
{
    int nGear;

    if (pBike->nGear > RACER_GEAR_HIGHEST) pBike->nGear = RACER_GEAR_HIGHEST;
    else if (pBike->nGear < RACER_GEAR_LOWEST) pBike->nGear = RACER_GEAR_LOWEST;
    nGear = pBike->nGear;
    if (pBike->aanGear[nGear][2] < pBike->nSpeed) {
        pBike->nGear = nGear + 1;
        if (nGear + 1 > RACER_GEAR_HIGHEST) pBike->nGear = RACER_GEAR_HIGHEST;
    } else if (pBike->nSpeed < pBike->aanGear[nGear][3]) {
        pBike->nGear = nGear - 1;
        if (nGear - 1 < RACER_GEAR_LOWEST) pBike->nGear = RACER_GEAR_LOWEST;
    }
}

// ShiftRacerPosition @ 0x00439250 -- __fastcall(ECX = racer, EDX = distance), stack = integrate flag.
// FUNCTION: ROADRASH 0x00439250
void __fastcall ShiftRacerPosition(struct Entity *pRacer, int nDistance, BYTE bIntegrate)
{
    UpdateRacerNode(pRacer, nDistance);
    if (bIntegrate) IntegrateStepCurveAndGrade(pRacer);
}

// MoveRacerForward @ 0x00439270 -- __fastcall(ECX = racer, EDX = distance), stack = integrate flag.
// Multi-tile motion preserves the entry snapshot while accumulating each step's turn and rise.
// FUNCTION: ROADRASH 0x00439270
void __fastcall MoveRacerForward(struct Entity *pRacer, int nDistance, BYTE bIntegrate)
{
    int nStep, nOldPosition, nCrossings, nRemainder, nTurn, nRise, nSteps, nMagnitude;
    BYTE *pOldTile;

    if (!nDistance) {
        if (bIntegrate) {
            pRacer->nStepTurn = 0;
            pRacer->nStepRise = 0;
        }
        return;
    }
    nStep = MOVEMENT_TILE_SIZE;
    nOldPosition = pRacer->nZ;
    nCrossings = ((nOldPosition + nDistance) >> 8) - (nOldPosition >> 8);
    if (nCrossings < 0) {
        nCrossings = -nCrossings;
        nStep = -MOVEMENT_TILE_SIZE;
    }
    if (nCrossings > 1) {
        pOldTile = pRacer->pTile;
        nMagnitude = nDistance;
        if (nDistance < 0) {
            nDistance = -nDistance;
            nMagnitude = nDistance;
        }
        nRemainder = nMagnitude & 0xff;
        if (nStep < 0) nRemainder = -nRemainder;
        ShiftRacerPosition(pRacer, nRemainder, bIntegrate);
        nTurn = pRacer->nStepTurn;
        nRise = pRacer->nStepRise;
        if ((nMagnitude & ~0xff) > 0) {
            nSteps = nMagnitude >> 8;
            do {
                ShiftRacerPosition(pRacer, nStep, bIntegrate);
                nTurn += pRacer->nStepTurn;
                nRise += pRacer->nStepRise;
            } while (--nSteps);
        }
        pRacer->nStepFromZ = nOldPosition;
        pRacer->pStepFromTile = pOldTile;
        if (bIntegrate) {
            pRacer->nStepTurn = nTurn;
            pRacer->nStepRise = nRise;
            return;
        }
    } else {
        ShiftRacerPosition(pRacer, nDistance, bIntegrate);
    }
}

// UpdateRacerNode @ 0x00439390 -- __fastcall(ECX = racer, EDX = distance); sends branch records only forward.
// FUNCTION: ROADRASH 0x00439390
void __fastcall UpdateRacerNode(struct Entity *pRacer, int nDistance)
{
    int nOld = pRacer->nZ;
    int nNew = nOld + nDistance;
    struct RoadTile *pTile, *pSecond, *pFirst;

    pRacer->nStepFromZ = nOld;
    pRacer->nZ = nNew;
    pRacer->nStepToZ = nNew;
    if (!((nNew ^ nOld) & ~0xff)) return;
    pTile = (struct RoadTile *)pRacer->pStepToTile;
    pRacer->pStepFromTile = (BYTE *)pTile;
    if ((nNew & ~0xff) > (nOld & ~0xff)) {
        pFirst = pTile->apNext[0];
        pSecond = pTile->apNext[1];
        if (pFirst != pSecond) {
            if ((pRacer->nLane >> 8) < pFirst->anRoadEdge[1]) {
                if ((g_bHasJoinedNetwork | g_bIsNetworkHost) && !((struct Racer *)pRacer)->nRacerKind)
                    SendForkChoice((struct Racer *)pRacer, 0, nNew);
                if (pRacer == (struct Entity *)g_pPlayerRacer) LatchForkBranch(0);
            } else {
                pFirst = pSecond;
                if ((g_bHasJoinedNetwork | g_bIsNetworkHost) && !((struct Racer *)pRacer)->nRacerKind)
                    SendForkChoice((struct Racer *)pRacer, 1, nNew);
                if (pRacer == (struct Entity *)g_pPlayerRacer) LatchForkBranch(1);
            }
        }
    } else {
        pFirst = pTile->apPrev[0];
        pSecond = pTile->apPrev[1];
        if (pFirst != pSecond) {
            if ((pRacer->nLane >> 8) < pFirst->anRoadEdge[1]) {
                if (pRacer == (struct Entity *)g_pPlayerRacer) LatchForkBranch(0);
            } else {
                pFirst = pSecond;
                if (pRacer == (struct Entity *)g_pPlayerRacer) LatchForkBranch(1);
            }
        }
    }
    pRacer->pStepToTile = (BYTE *)pFirst;
    pRacer->pTile = (BYTE *)pFirst;
    if ((int)pRacer->dwKind == MOVEMENT_BIKE) {
#if defined(_WIN64)
        struct Racer *pBike = (struct Racer *)pRacer;
        pBike->pCourseNode = pFirst->pNode;
        pBike->nCourseOffset = pFirst->nNodePosition;
#else
        DWORD *pSnapshot = (DWORD *)&((struct Racer *)pRacer)->pCourseNode;
        DWORD dwFirst = (DWORD)pFirst->pNode;
        DWORD dwSecond;
#endif

        // Stepping the pointer to the second word keeps retail's load order.
#if !defined(_WIN64)
        pFirst = (struct RoadTile *)&pFirst->nNodePosition;
        dwSecond = *(DWORD *)pFirst;
        pSnapshot[0] = dwFirst;
        pSnapshot[1] = dwSecond;
#endif
    }
}

// IntegrateStepCurveAndGrade @ 0x004394c0 -- __fastcall(ECX = racer). Integrates the tiles' nCurveAngle, nCurve
// and nGrade over the step from nStepFromZ to nStepToZ into nTravelHeading, nStepTurn and nStepRise,
// split at the tile boundary.
// FUNCTION: ROADRASH 0x004394c0
void __fastcall IntegrateStepCurveAndGrade(struct Entity *pRacer)
{
    int nOld = pRacer->nStepFromZ;
    struct RoadTile *pOld = (struct RoadTile *)pRacer->pStepFromTile;
    int nNew = pRacer->nStepToZ;
    struct RoadTile *pNew = (struct RoadTile *)pRacer->pStepToTile;
    int nFirst, nSecond;

    if (!((nOld ^ nNew) & ~0xff)) {
        nNew -= nOld;
        pRacer->nTravelHeading -= ((pNew->nCurveAngle >> 8) * nNew) / 2;
        pRacer->nStepTurn = -(pNew->nCurve * nNew);
        pRacer->nStepRise = pNew->nGrade * nNew;
        return;
    }
    nFirst = nOld & 0xff;
    nSecond = nNew & 0xff;
    if (nNew >= nOld) nFirst = MOVEMENT_TILE_SIZE - nFirst;
    else {
        nFirst = -nFirst;
        nSecond -= MOVEMENT_TILE_SIZE;
    }
    pRacer->nTravelHeading -= ((pOld->nCurveAngle >> 8) * nFirst +
                                (pNew->nCurveAngle >> 8) * nSecond) / 2;
    pRacer->nStepTurn = -(pNew->nCurve * nSecond + pOld->nCurve * nFirst);
    pRacer->nStepRise = pNew->nGrade * nSecond + pOld->nGrade * nFirst;
}

// Unnamed arguments preserve the later functions' declaration context.

// AdvanceRacerFrame @ 0x004395e0 -- __fastcall(ECX = bike or rider).
// Snapshot-controlled actors replace the integrated position, but still save the
// previous five position words and traverse the real segment movement path.
// Heading wrap differs at exactly 0x800000 between the main and curve angles.
// FUNCTION: ROADRASH 0x004395e0
void __fastcall AdvanceRacerFrame(struct Racer *pEntity)
{
    // This pointer order retains retail's EDI, ESI and EBX allocation.
    int *pHeading;
    struct Racer *pBike;
    struct RacerSpec *pState;
    int nSpeed, nSide, nAngle, nDistance, nCurve, nKind;
    char bRemote = 0;
    BYTE bFlags;

    if (pEntity->dwKind == MOVEMENT_BIKE) pBike = pEntity;
    else pBike = ((struct Rider *)pEntity)->pBike;
    pState = pBike->pRider->pSpec;
    if (pEntity->nGroundContact > 0) pEntity->nHeldLateralSpeed = pEntity->nLateralSpeed;
    nSpeed = pEntity->nSpeed;
    nSide = pEntity->nHeldLateralSpeed;
    pEntity->nVelForward = nSpeed;
    pEntity->nVelLateral = nSide;
    pEntity->nVelVertical = 0;
    if ((g_bHasJoinedNetwork | g_bIsNetworkHost) &&
        pBike->nRacerKind == RACER_KIND_PLAYER && pBike->nMountState == BIKE_MOUNTED &&
        nSpeed > 0 && g_abNetPaceCorrections[0] > 0)
        pEntity->nVelForward = (g_abNetPaceCorrections[0] * nSpeed >> 8) + nSpeed;
    nSpeed = pEntity->nVelForward;
    pHeading = &pEntity->nHeading;
    if (nSpeed >= 0) {
        *pHeading = ComputeVectorAngle(nSpeed * 4, nSide) << ANGLE_BYTE_SHIFT;
    } else {
        *pHeading = ComputeVectorAngle(-(nSpeed * 4), -nSide) << ANGLE_BYTE_SHIFT;
    }
    if (*pHeading > ANGLE_HALF_TURN) *pHeading -= ANGLE_FULL_TURN;
    bFlags = pEntity->bSteerFlags;
    if (bFlags & 4) *pHeading = pEntity->nHeadingScaleSlide / 256 * *pHeading;
    else *pHeading = pEntity->nHeadingScale / 256 * *pHeading;
    if (bFlags & 1) *pHeading = *pHeading > 0 ? ANGLE_FULL_TURN / 4 - ANGLE_BYTE_STEP : -(ANGLE_FULL_TURN / 4 - ANGLE_BYTE_STEP);
    if (pEntity->nSpeed < 4000) {
        if (*pHeading > ANGLE_FULL_TURN * 3 / 32) *pHeading = ANGLE_FULL_TURN * 3 / 32;
        else if (*pHeading < -(ANGLE_FULL_TURN * 3 / 32)) *pHeading = -(ANGLE_FULL_TURN * 3 / 32);
    }
    nDistance = rr95_native120_forward(pEntity, ((pEntity->nVelForward * 2 - g_nRacerAcceleration * pEntity->nElapsed) *
                 pEntity->nElapsed) >> 1, g_nRacerAcceleration, 256);
    nKind = pBike->nRacerKind;
    // Separate arms and trailing flags preserve retail's register allocation and store order.
    if (nKind == RACER_KIND_REMOTE) {
        nDistance = (pState->nSnapForward - pBike->nZ) * 256;
        pEntity->nLane = pState->nSnapLateral;
        pEntity->nRise = pState->nSnapRise;
        pEntity->nPitch = pState->nSnapPitch;
        *pHeading = pState->nSnapHeading;
        pEntity->nLean = pState->nSnapLean;
        bRemote = 1;
    } else if ((nKind == RACER_KIND_OPPONENT || (g_pCopRacer && pBike == g_pCopRacer)) &&
               !((nKind == RACER_KIND_OPPONENT || (g_pCopRacer && pBike == g_pCopRacer)) &&
                 (BYTE)g_abNetworkRacerOwner[pBike->bSlot] == (BYTE)g_pPlayerRacer->bSlot) &&
               (BYTE)g_abNetworkRacerOwner[pBike->bSlot] != 0xff) {
        nDistance = (pState->nSnapForward - pBike->nZ) * 256;
        pEntity->nLane = pState->nSnapLateral;
        pEntity->nRise = pState->nSnapRise;
        pEntity->nPitch = pState->nSnapPitch;
        *pHeading = pState->nSnapHeading;
        pEntity->nLean = pState->nSnapLean;
        bRemote = 1;
    }

    memcpy(&pEntity->nPrevZ, &pEntity->nZ, ENTITY_POSITION_BYTES);
    MoveRacerForward((struct Entity *)pEntity, nDistance / 256, 1);
    nAngle = 0;
    nCurve = pEntity->nStepTurn;
    if (nCurve) {
        if ((pEntity->bSteerFlags & 4) && pEntity->bSkid > 50) {
            if (pEntity == g_pPlayerRacer && !g_bDemoMode) {
                pEntity->nVelLateral += rr95_native120_curve_speed(nCurve, 800, pEntity->nElapsed);
            } else {
                pEntity->nVelLateral += rr95_native120_curve_speed(nCurve, 600, pEntity->nElapsed);
            }
        } else {
            pEntity->nVelLateral += rr95_native120_curve_speed(nCurve, 400, pEntity->nElapsed);
        }
        nAngle = ComputeVectorAngle(nDistance, (nCurve * 400) / 256) << ANGLE_BYTE_SHIFT;
    }
    if (nAngle >= ANGLE_HALF_TURN) nAngle -= ANGLE_FULL_TURN;
    pEntity->nTravelHeading = nAngle;
    if (pEntity->nSpeed > 300) {
        pEntity->nLane += rr95_native120_delta(pEntity, RR120_LANE, pEntity->nElapsed * pEntity->nVelLateral);
        if (bRemote) pEntity->nLane = pState->nSnapLateral;
    }
}

// IntegratePassiveMotion @ 0x00439920 -- __fastcall(ECX = racer); remote rider ownership can override the integrated step.
// FUNCTION: ROADRASH 0x00439920
void __fastcall IntegratePassiveMotion(struct Entity *pRacer)
{
    int nStep, nKind;
    struct Racer *pBike;
    struct RacerSpec *pRemote;

    if (pRacer->bContactSides) {
        pRacer->nLateralSpeed += pRacer->nImpulseLateral / 2;
        pRacer->nVerticalSpeed += pRacer->nImpulseVertical / 2;
        pRacer->nSpeed += pRacer->nImpulseForward / 2;
        pRacer->nImpulseLateral = 0;
        pRacer->nImpulseVertical = 0;
        pRacer->nImpulseForward = 0;
    }
    if (!pRacer->nTravelHeading) {
        pRacer->nVelLateral = 0;
        pRacer->nVelForward = pRacer->nSpeed;
    } else {
        // Function-wide scope makes MSVC 4.0 reserve an extra unused stack slot.
        int nSin, nCos;

        GetSinCosForAngle(ANGLE_TO_SINE_INDEX(pRacer->nTravelHeading & 0xfff000), &nSin, &nCos);
        pRacer->nVelForward = ((nCos / 256) * pRacer->nSpeed) / 256;
        pRacer->nVelLateral = ((nSin / 256) * pRacer->nSpeed) / 256;
    }
    memcpy(&pRacer->nPrevZ, &pRacer->nZ, ENTITY_POSITION_BYTES);
    nStep = rr95_native120_forward(pRacer, ((pRacer->nVelForward * 2 - g_nRacerAcceleration * pRacer->nElapsed) *
             pRacer->nElapsed) >> 9, g_nRacerAcceleration, 1);
    if ((int)pRacer->dwKind == MOVEMENT_RIDER) {
        pRemote = ((struct Rider *)pRacer)->pSpec;
        pBike = ((struct Rider *)pRacer)->pBike;
        nKind = pBike->nRacerKind;
        do {
            if (nKind != -1) {
                if (nKind != 1 && (!g_pCopRacer || pBike != g_pCopRacer)) break;
                if ((nKind == 1 || (g_pCopRacer && pBike == g_pCopRacer)) &&
                    (BYTE)g_abNetworkRacerOwner[pBike->bSlot] == (BYTE)g_pPlayerRacer->bSlot) break;
                if (g_abNetworkRacerOwner[pBike->bSlot] == -1) break;
            }
            nStep = pRemote->nSnapForward - pRacer->nZ;
            pRacer->nLane = pRemote->nSnapLateral;
            pRacer->nRise = pRemote->nSnapRise;
        } while (0);
    }
    MoveRacerForward(pRacer, nStep, 1);
    pRacer->nLane += rr95_native120_delta(pRacer, RR120_LANE, pRacer->nElapsed * pRacer->nVelLateral);
}

// TILESTATE.C repeats it: a header for both moves GetSurfaceHeightAtOffset.
#define SURFACE_WALL 999

// GetSurfaceHeightAtOffset @ 0x00439b10 -- __fastcall(ECX = road tile, EDX = lane in 8.8),
// stack = track position, RET 4; EAX = height. Zero on the road (anRoadEdge); off it, bShape
// selects flat verges, ramps, a four-point verge profile blended toward the apNext[1] tile, or a
// gap, with SURFACE_WALL for a wall.
// FUNCTION: ROADRASH 0x00439b10
int __fastcall GetSurfaceHeightAtOffset(struct RoadTile *pTile, int nLane, int nZ)
{
    int nHi;
    int nRise;
    int nLeft;
    int nEdge;
    struct RoadTile *pNext;
    int nLo;
    int nValLo;
    int nSpan;
    int nRun;
    int nValHi;
    char bSeg;

    nLeft = pTile->anRoadEdge[0];
    nLane >>= 8;
    if (nLeft <= nLane && pTile->anRoadEdge[1] >= nLane) {
        return 0;
    }
    switch (pTile->bShape) {
    case 0:
        if (pTile->bEventFlags & 0x20) {
            return 0;
        }
        if (pTile->anRoadEdge[1] < nLane) {
            if (pTile->anOuterEdge[1] <= nLane && !(pTile->bEventFlags & 0x18) && pTile->abSideSprite[1] != 0xff) {
                return SURFACE_WALL;
            }
            return pTile->anShoulderHeight[1];
        }
        if (pTile->anOuterEdge[0] >= nLane && !(pTile->bEventFlags & 0x18) && pTile->abSideSprite[0] != 0xff) {
            return SURFACE_WALL;
        }
        return pTile->anShoulderHeight[0];
    case 1:
        nLo = pTile->anBank[1][0];
        if (nLo < nLane) {
            nHi = pTile->anBank[1][1];
            nLane -= nLo;
            nRise = pTile->anBank[1][2];
            nSpan = nRise;
            if (nRise < 0) {
                nSpan = -nSpan;
            }
            if (!nRise) {
                return 0;
            }
            nRun = nHi - nLo;
            if (nSpan * 2 >= nRun || nHi <= nLane) {
                return nRise;
            }
            return nRise * nLane / nRun;
        }
        nHi = pTile->anBank[0][0];
        if (nHi > nLane) {
            nLo = pTile->anBank[0][1];
            nLane = nHi - nLane;
            nRise = pTile->anBank[0][2];
            nSpan = nRise;
            if (nRise < 0) {
                nSpan = -nSpan;
            }
            if (!nRise) {
                return 0;
            }
            nRun = nHi - nLo;
            if (nSpan * 2 >= nRun || nLo >= nLane) {
                return nRise;
            }
            return (nLeft - nLane) * nRise / nRun;
        }
        return 0;
    case 3:
        if (nLeft >= nLane) {
            return pTile->anShoulderHeight[0];
        }
        return pTile->anShoulderHeight[1];
    case 4:
        nZ &= 0xff;
        pNext = pTile->apNext[1];
        nEdge = pTile->anRoadEdge[1];
        if (nEdge != pNext->anRoadEdge[1]) {
            nEdge += (pNext->anRoadEdge[1] - nEdge) * nZ / 256;
        }
        if (nEdge < nLane) {
            nEdge = pTile->anOuterEdge[1];
            if (nEdge != pNext->anOuterEdge[1]) {
                nEdge += (pNext->anOuterEdge[1] - nEdge) * nZ / 256;
            }
            if (nEdge > nLane) {
                return pTile->anShoulderHeight[1];
            }
            nHi = pTile->aptProfile[1].x;
            nHi += (pNext->aptProfile[1].x - nHi) * nZ / 256;
            if (nHi >= nLane) {
                nLo = nEdge;
                nValLo = pTile->anShoulderHeight[1];
                if (nValLo != pNext->anShoulderHeight[1]) {
                    nValLo += (pNext->anShoulderHeight[1] - nValLo) * nZ / 256;
                }
                nValHi = pTile->aptProfile[1].y;
                nValHi += (pNext->aptProfile[1].y - nValHi) * nZ / 256;
            } else {
                nLo = nHi;
                nHi = pTile->aptProfile[3].x;
                nHi += (pNext->aptProfile[3].x - nHi) * nZ / 256;
                if (nHi >= nLane) {
                    bSeg = 1;
                } else {
                    nLo = nHi;
                    nHi = pTile->aptProfile[5].x;
                    nHi += (pNext->aptProfile[5].x - nHi) * nZ / 256;
                    if (nHi < nLane) {
                        nValHi = pTile->aptProfile[5].y;
                        return nValHi + (pNext->aptProfile[5].y - nValHi) * nZ / 256;
                    }
                    bSeg = 2;
                }
                nValLo = pTile->aptProfile[bSeg * 2 - 1].y;
                nValLo += (pNext->aptProfile[bSeg * 2 - 1].y - nValLo) * nZ / 256;
                nValHi = pTile->aptProfile[bSeg * 2 + 1].y;
                nValHi += (pNext->aptProfile[bSeg * 2 + 1].y - nValHi) * nZ / 256;
            }
            return (nValHi - nValLo) * (nLane - nLo) / (nHi - nLo) + nValLo;
        }
        if (nLeft != pNext->anRoadEdge[0]) {
            nLeft += (pNext->anRoadEdge[0] - nLeft) * nZ / 256;
        }
        if (nLeft > nLane) {
            nEdge = pTile->anOuterEdge[0];
            if (nEdge != pNext->anOuterEdge[0]) {
                nEdge += (pNext->anOuterEdge[0] - nEdge) * nZ / 256;
            }
            if (nEdge < nLane) {
                return pTile->anShoulderHeight[0];
            }
            nHi = pTile->aptProfile[0].x;
            nHi += (pNext->aptProfile[0].x - nHi) * nZ / 256;
            if (nHi <= nLane) {
                nLo = nEdge;
                nValLo = pTile->anShoulderHeight[0];
                if (nValLo != pNext->anShoulderHeight[0]) {
                    nValLo += (pNext->anShoulderHeight[0] - nValLo) * nZ / 256;
                }
                nValHi = pTile->aptProfile[0].y;
                nValHi += (pNext->aptProfile[0].y - nValHi) * nZ / 256;
            } else {
                nLo = nHi;
                nHi = pTile->aptProfile[2].x;
                nHi += (pNext->aptProfile[2].x - nHi) * nZ / 256;
                if (nHi <= nLane) {
                    bSeg = 1;
                } else {
                    nLo = nHi;
                    nHi = pTile->aptProfile[4].x;
                    nHi += (pNext->aptProfile[4].x - nHi) * nZ / 256;
                    if (nHi > nLane) {
                        nValHi = pTile->aptProfile[4].y;
                        return nValHi + (pNext->aptProfile[4].y - nValHi) * nZ / 256;
                    }
                    bSeg = 2;
                }
                nValLo = pTile->aptProfile[bSeg * 2 - 2].y;
                nValLo += (pNext->aptProfile[bSeg * 2 - 2].y - nValLo) * nZ / 256;
                nValHi = pTile->aptProfile[bSeg * 2].y;
                nValHi += (pNext->aptProfile[bSeg * 2].y - nValHi) * nZ / 256;
            }
            return (nValHi - nValLo) * (nLane - nLo) / (nHi - nLo) + nValLo;
        }
        break;
    case 5:
        if (pTile->anBank[1][0] > nLane && pTile->anBank[0][0] < nLane) {
            return 0;
        }
        return SURFACE_WALL;
    }
    return 0;
}

// ClassifyRoadSurfaceZone @ 0x0043a0c0 -- __fastcall(ECX = road tile, EDX = fixed-point lateral position), zone in EAX.
// Road edges are exclusive; equality at the right road edge follows the left-side tests.
// FUNCTION: ROADRASH 0x0043a0c0
int __fastcall ClassifyRoadSurfaceZone(struct RoadTile *pTile, int nPosition)
{
    int nLeft = pTile->anRoadEdge[0];
    int nRight, nOuter, nLane;
    BYTE bFlags, bShape;
    enum {
        SURFACE_ZONE_ROAD, SURFACE_ZONE_EDGE, SURFACE_ZONE_ROUGH, SURFACE_ZONE_OUTER,
        SURFACE_SHAPE_UNIFORM_EDGE = 3, SURFACE_FORCE_ROAD = 0x20, SURFACE_EDGE_MASK = 0x18
    };

    nLane = nPosition >> 8;
    if (nLane > nLeft && nLane < pTile->anRoadEdge[1]) return SURFACE_ZONE_ROAD;
    bFlags = pTile->bEventFlags;
    if (bFlags) {
        if (bFlags & SURFACE_FORCE_ROAD) return SURFACE_ZONE_ROAD;
        if (bFlags & SURFACE_EDGE_MASK) return pTile->bShape ? SURFACE_ZONE_ROUGH : SURFACE_ZONE_EDGE;
    }
    bShape = pTile->bShape;
    if (bShape == SURFACE_SHAPE_UNIFORM_EDGE) return SURFACE_ZONE_EDGE;
    nRight = pTile->anRoadEdge[1];
    if (nLane > nRight) {
        nOuter = pTile->anOuterEdge[1];
        if (nLane < nOuter) {
            if (!bShape) return SURFACE_ZONE_EDGE;
            return ((nLane <= nRight + 0x30) - 1) & SURFACE_ZONE_ROUGH;
        }
        return SURFACE_ZONE_OUTER;
    }
    nOuter = pTile->anOuterEdge[0];
    if (nLane > nOuter) {
        if (!bShape) return SURFACE_ZONE_EDGE;
        return ((nLane >= nLeft - 0x30) - 1) & SURFACE_ZONE_ROUGH;
    }
    return SURFACE_ZONE_OUTER;
}

// The simulation drivers and bounds handler come later in this file, after
// UpdateRacerVerticalMotion @ 0x0043a190, as in the normal link.

#include "GAMEEVENT.H"

enum { ACCEL_BIKE = 0x04, ACCEL_RIDER = 0x08, ACCEL_ROADSIDE = 0x20, ACCEL_HARD_SURFACE = 1,
       ACCEL_AIRBORNE = 0x20, ACCEL_LANDING_EVENT = 20, ACCEL_RACE_OUTCOME = 5 };

// UpdateRacerVerticalMotion @ 0x0043a190 -- __fastcall(ECX = entity); ground contact, bounce and ejection update vertical motion.
// FUNCTION: ROADRASH 0x0043a190
void __fastcall UpdateRacerVerticalMotion(struct Entity *pRacer)
{
    int nCompression, nTerrainShift, nPrevious, nStep, nRise, nThreshold, nKind, nContact, nProduct;
    int nVelocity, nRoll;
    char bLanding;
    int nHeight, nLimit;

    if (rr95_native120_vertical(pRacer)) return; nHeight = GetSurfaceHeightAtOffset((struct RoadTile *)pRacer->pStepToTile, pRacer->nLane, pRacer->nStepToZ);
    nKind = (int)pRacer->dwKind;
    pRacer->nHeight = nHeight;
    if (nKind & ACCEL_ROADSIDE) {
        pRacer->nVerticalSpeed = 0;
        pRacer->nRise = 0;
        pRacer->nGroundContact = DAT_0046dcd8;
        return;
    }
    nTerrainShift = (nHeight - pRacer->nPrevHeight) * 256 + pRacer->nStepRise;
    nStep = pRacer->nElapsed;
    nCompression = pRacer->nVerticalSpeed * nStep - nTerrainShift + pRacer->nRise;
    nRise = (nCompression * 100) / 99;
    nVelocity = pRacer->nVerticalAccel * nStep + pRacer->nVerticalSpeed;
    nPrevious = pRacer->nPrevRise;
    pRacer->nVerticalSpeed = nVelocity;
    nThreshold = (nStep * 4 - 3) * pRacer->nContactSlack;
    if (nThreshold >= nCompression) {
        bLanding = nThreshold < nPrevious;
        if (bLanding && nVelocity < pRacer->nBounceSpeed) {
            if (nKind == ACCEL_BIKE) {
                nRoll = (((nVelocity < 0 ? -nVelocity : nVelocity) * ((struct Racer *)pRacer)->nSteerLean) >> 12) + 1;
                nLimit = ((struct Racer *)pRacer)->nLeanLimit * 2;
                ((struct Racer *)pRacer)->nSteerLean = nRoll;
                if (nLimit < nRoll || (nLimit = -nLimit) > nRoll) ((struct Racer *)pRacer)->nSteerLean = nLimit;
            }
            nProduct = -((pRacer->nBounceScale * nVelocity) / 256);
            pRacer->nVerticalSpeed = nProduct;
            if (pRacer->nSpeed >= 0)
                pRacer->nVerticalSpeed = (((struct RoadTile *)pRacer->pStepToTile)->nGrade + 5) *
                                          (pRacer->nSpeed >> 7) + nProduct;
            else
                pRacer->nVerticalSpeed = (-5 - ((struct RoadTile *)pRacer->pStepToTile)->nGrade) *
                                          (pRacer->nSpeed >> 7) + nProduct;
            pRacer->nVerticalAccel = pRacer->nGravity * -2;
            pRacer->nGroundContact = DAT_0046dcd8;
            pRacer->nRiseSmooth = -0x1000;
            if (pRacer == (struct Entity *)g_pPlayerRacer)
                QueueAudioEvent(ACCEL_LANDING_EVENT, (DWORD *)&pRacer->nZ, (DWORD *)&pRacer->nSpeed);
            else if (nKind == ACCEL_RIDER) {
                nRise = 0;
                goto publish;
            }
        } else {
            if (bLanding) pRacer->bSkid = 1;
            pRacer->nVerticalSpeed = nStep == 1 ? nTerrainShift : nStep == 16 ? nTerrainShift >> 4 : nTerrainShift / nStep;
            nContact = (((((struct RoadTile *)pRacer->pStepToTile)->nGrade - ((struct RoadTile *)pRacer->pStepFromTile)->nGrade) *
                         pRacer->nSpeed) / 256) / 8 + DAT_0046dcd8;
            pRacer->nGroundContact = nContact;
            if (nContact < 0) pRacer->nGroundContact = 0;
        }
        nRise = 0;
    } else {
        if (nKind == ACCEL_BIKE) ((struct Racer *)pRacer)->bSteerFlags |= ACCEL_AIRBORNE;
        if (nThreshold > nPrevious) {
            nLimit = pRacer->nGravity * pRacer->nRiseLimit;
            if (nLimit < nVelocity) pRacer->nVerticalSpeed = nLimit;
            if (nStep * 0x4600 <= nCompression) {
                int anBikeImpulse[3], anRiderImpulse[3];
                int *pRiderImpulse = anRiderImpulse, *pBikeImpulse = anBikeImpulse;

                if (nKind == ACCEL_BIKE) {
                    if (((struct RoadTile *)pRacer->pStepToTile)->bShape == ACCEL_HARD_SURFACE) {
                        ApplyBikeImpact((struct Racer *)pRacer, 0x2000000, 0x2000000, IMPACT_HARD);
                        if ((struct Racer *)pRacer == g_pPlayerRacer) EndRaceWithOutcome(ACCEL_RACE_OUTCOME, 180);
                    }
                    pRiderImpulse[1] = 0;
                    pBikeImpulse[1] = 0;
                    pRiderImpulse[2] = -80;
                    pBikeImpulse[2] = 80;
                    pRiderImpulse[0] = 0;
                    pBikeImpulse[0] = 0;
                    nRise = 0;
                    ThrowRiderFromBike((struct Racer *)pRacer, pRiderImpulse, pBikeImpulse, IMPACT_FALL);
                } else if (nKind == ACCEL_RIDER && ((struct RoadTile *)pRacer->pStepToTile)->bShape == ACCEL_HARD_SURFACE) {
                    ApplyBikeImpact(((struct Rider *)pRacer)->pBike, 0x2000000, 0x2000000, IMPACT_HARD);
                    if (((struct Rider *)pRacer)->pBike == g_pPlayerRacer) EndRaceWithOutcome(ACCEL_RACE_OUTCOME, 180);
                    pRiderImpulse[1] = 0;
                    pRiderImpulse[2] = -80;
                    pRiderImpulse[0] = 0;
                    pBikeImpulse[1] = 0;
                    pBikeImpulse[2] = 80;
                    pBikeImpulse[0] = 0;
                    nRise = 0;
                    ThrowRiderFromBike(((struct Rider *)pRacer)->pBike, pRiderImpulse, pBikeImpulse, IMPACT_FALL);
                }
            }
        }
        pRacer->nGroundContact = 0;
        pRacer->nVerticalAccel = -pRacer->nGravity;
    }
publish:
    nProduct = nRise - pRacer->nRiseSmooth;
    pRacer->nRise = nRise;
    nProduct = nProduct / 64 + pRacer->nRiseSmooth;
    pRacer->nRiseSmooth = nProduct;
    if (nProduct > 0x2000) pRacer->nRiseSmooth = 0x2000;
    else if (nProduct < -0x2000) pRacer->nRiseSmooth = -0x2000;
    pRacer->nRiseSmoothDelta = pRacer->nRiseSmooth - nRise;
}

extern int DAT_0046dcdc;

// The vertical step without the roadside, previous-sample and lean terms. EA's anniversary image keeps it at
// 0x0044bab0, directly after its copy of UpdateRacerVerticalMotion, and nothing in that image calls it. Its
// incremental link prunes nothing; retail's reference pass drops every procedure nothing calls. See
// tools/filecheck/racervariants/README.md for verification and limits.

// UpdateRacerVerticalBasic @ 0x0044bab0 (anniversary) -- __fastcall(ECX = entity).
// Samples the surface twice at one position: against the stored height for the terrain shift, then for the
// new height. The shift only counts while the racer is in ground contact, and the clearance is the rise less
// the new height, so nRise and nHeight stand where UpdateRacerVerticalMotion reads nPrevRise and nPrevHeight.
// The local declarations keep that function's order and the ejection block is its text.
void __fastcall UpdateRacerVerticalBasic(struct Entity *pRacer)
{
    int nClearance, nTerrainShift, nStep, nRise, nThreshold, nKind, nContact, nProduct;
    int nVelocity;
    char bLanding;
    int nHeight, nLimit;
    int nPosition;

    nPosition = pRacer->nStepToZ;
    nTerrainShift = (GetSurfaceHeightAtOffset((struct RoadTile *)pRacer->pStepToTile, pRacer->nLane, nPosition) -
                     pRacer->nHeight) * 256;
    nHeight = GetSurfaceHeightAtOffset((struct RoadTile *)pRacer->pStepToTile, pRacer->nLane, nPosition);
    nStep = pRacer->nElapsed;
    pRacer->nHeight = nHeight;
    nTerrainShift += pRacer->nStepRise;
    if (pRacer->nGroundContact) nRise = pRacer->nVerticalSpeed * nStep - nTerrainShift + pRacer->nRise;
    else nRise = pRacer->nVerticalSpeed * nStep - pRacer->nStepRise + pRacer->nRise;
    nClearance = nRise - nHeight * 256;
    nVelocity = pRacer->nVerticalAccel * nStep + pRacer->nVerticalSpeed;
    pRacer->nVerticalSpeed = nVelocity;
    nThreshold = (nStep * 4 - 3) * pRacer->nContactSlack;
    if (nThreshold >= nClearance) {
        bLanding = nThreshold < pRacer->nRise - nHeight * 256;
        if (bLanding && nVelocity < pRacer->nBounceSpeed) {
            nProduct = -((pRacer->nBounceScale * nVelocity) / 256);
            pRacer->nVerticalSpeed = nProduct;
            if (pRacer->nSpeed >= 0)
                pRacer->nVerticalSpeed = (((struct RoadTile *)pRacer->pStepToTile)->nGrade + 5) *
                                          (pRacer->nSpeed >> 7) + nProduct;
            else
                pRacer->nVerticalSpeed = (-5 - ((struct RoadTile *)pRacer->pStepToTile)->nGrade) *
                                          (pRacer->nSpeed >> 7) + nProduct;
            pRacer->nVerticalAccel = pRacer->nGravity * -2;
            pRacer->nGroundContact = DAT_0046dcd8;
            pRacer->nRiseSmooth = -0x1000;
            if (pRacer == (struct Entity *)g_pPlayerRacer)
                QueueAudioEvent(ACCEL_LANDING_EVENT, (DWORD *)&pRacer->nZ, (DWORD *)&pRacer->nSpeed);
        } else {
            if (bLanding) pRacer->bSkid = 1;
            pRacer->nVerticalSpeed = nStep == 1 ? nTerrainShift : nStep == 16 ? nTerrainShift >> 4 : nTerrainShift / nStep;
            nContact = (((((struct RoadTile *)pRacer->pStepToTile)->nGrade - ((struct RoadTile *)pRacer->pStepFromTile)->nGrade) *
                         pRacer->nSpeed) / 256) / 8 + DAT_0046dcd8;
            pRacer->nGroundContact = nContact;
            if (nContact < 0) pRacer->nGroundContact = 0;
        }
        nRise = 0;
    } else {
        nKind = (int)pRacer->dwKind;
        if (nKind == ACCEL_BIKE) ((struct Racer *)pRacer)->bSteerFlags |= ACCEL_AIRBORNE;
        if (nThreshold > pRacer->nRise) {
            nLimit = pRacer->nGravity * pRacer->nRiseLimit;
            if (nLimit < nVelocity) pRacer->nVerticalSpeed = nLimit;
            if (nStep * 0x4600 <= nClearance) {
                int anBikeImpulse[3], anRiderImpulse[3];
                int *pRiderImpulse = anRiderImpulse, *pBikeImpulse = anBikeImpulse;

                if (nKind == ACCEL_BIKE) {
                    if (((struct RoadTile *)pRacer->pStepToTile)->bShape == ACCEL_HARD_SURFACE) {
                        ApplyBikeImpact((struct Racer *)pRacer, 0x2000000, 0x2000000, IMPACT_HARD);
                        if ((struct Racer *)pRacer == g_pPlayerRacer) EndRaceWithOutcome(ACCEL_RACE_OUTCOME, 180);
                    }
                    pRiderImpulse[1] = 0;
                    pBikeImpulse[1] = 0;
                    pRiderImpulse[2] = -80;
                    pBikeImpulse[2] = 80;
                    pRiderImpulse[0] = 0;
                    pBikeImpulse[0] = 0;
                    nRise = 0;
                    ThrowRiderFromBike((struct Racer *)pRacer, pRiderImpulse, pBikeImpulse, IMPACT_FALL);
                } else if (nKind == ACCEL_RIDER && ((struct RoadTile *)pRacer->pStepToTile)->bShape == ACCEL_HARD_SURFACE) {
                    ApplyBikeImpact(((struct Rider *)pRacer)->pBike, 0x2000000, 0x2000000, IMPACT_HARD);
                    if (((struct Rider *)pRacer)->pBike == g_pPlayerRacer) EndRaceWithOutcome(ACCEL_RACE_OUTCOME, 180);
                    pRiderImpulse[1] = 0;
                    pRiderImpulse[2] = -80;
                    pRiderImpulse[0] = 0;
                    pBikeImpulse[1] = 0;
                    pBikeImpulse[2] = 80;
                    pBikeImpulse[0] = 0;
                    nRise = 0;
                    ThrowRiderFromBike(((struct Rider *)pRacer)->pBike, pRiderImpulse, pBikeImpulse, IMPACT_FALL);
                }
            }
        }
        pRacer->nGroundContact = 0;
        pRacer->nVerticalAccel = -pRacer->nGravity;
    }
    nProduct = nRise - pRacer->nRiseSmooth;
    pRacer->nRise = nRise;
    nProduct = nProduct / 64 + pRacer->nRiseSmooth;
    pRacer->nRiseSmooth = nProduct;
    if (nProduct > 0x2000) pRacer->nRiseSmooth = 0x2000;
    else if (nProduct < -0x2000) pRacer->nRiseSmooth = -0x2000;
    pRacer->nRiseSmoothDelta = pRacer->nRiseSmooth - nRise;
}


// These headers contribute 207 declaration IDs; the five named parameters
// below restore the remaining IDs of the removed 212-ID movement prefix.
// Without this context, the control and bounds routines change compiled bytes.
// The third, <time.h>, opens the file on purpose: here it moves TickAnimSequenceState.

// The parameter is unnamed on purpose: named, it moves ClampRacerToTrackBounds.

// UpdateRacerControlSim @ 0x0043a580 -- __fastcall(ECX = bike).
// Steering, speed, gear and integration always run. Only locally owned actors are
// clamped to the road envelope; remote snapshots still pass through acceleration.
// FUNCTION: ROADRASH 0x0043a580
void __fastcall UpdateRacerControlSim(struct Racer *pBike)
{
    int nKind;

    UpdateRacerSteering(pBike);
    CalculateRacerSpeed((struct Entity *)pBike);
    UpdateRacerGear(pBike);
    AdvanceRacerFrame(pBike);
    nKind = pBike->nRacerKind;
    if (!(nKind == RACER_KIND_REMOTE ||
          ((nKind == RACER_KIND_OPPONENT || (g_pCopRacer && pBike == g_pCopRacer)) &&
           !((nKind == RACER_KIND_OPPONENT || (g_pCopRacer && pBike == g_pCopRacer)) &&
             (BYTE)g_abNetworkRacerOwner[pBike->bSlot] == (BYTE)g_pPlayerRacer->bSlot) &&
           g_abNetworkRacerOwner[pBike->bSlot] != -1)))
        ClampRacerToTrackBounds((struct Entity *)pBike);
    UpdateRacerVerticalMotion((struct Entity *)pBike);
}

enum {
    BOUNDS_NONE = 0, BOUNDS_REFLECT = 1, BOUNDS_EDGE = 2, BOUNDS_RAIL = 3,
    BOUNDS_ROAD = 0, BOUNDS_HILL = 1, BOUNDS_TUNNEL = 3, BOUNDS_WALL = 5,
    BOUNDS_RAIL_EVENT = 5, BOUNDS_LEFT_RAIL = 0x1, BOUNDS_RIGHT_RAIL = 0x2,
    BOUNDS_CRASH_EVENT = 5
};

// ClampRacerToTrackBounds @ 0x0043a610 -- __fastcall(ECX = entity); previous-tile edges distinguish front impacts from lateral ones.
// A low-speed front impact clears the crash flag but still skips the lateral reflection and orientation reset.
// FUNCTION: ROADRASH 0x0043a610
void __fastcall ClampRacerToTrackBounds(struct Entity *pRacer)
{
    int nDelta, nSide, nHeight, nEdge, nRail, nLeft, nRight;
    char bFront;
    int nOldEdge, nHit;
    struct RoadTile *pTile;
    int nLane, nHalf;
    struct RoadTile *pPrevious;

    nLeft = (pRacer->nLane - pRacer->nHalfWidth) >> 8;
    nRight = (pRacer->nLane + pRacer->nHalfWidth) >> 8;
    pTile = (struct RoadTile *)pRacer->pTile;

    if (pTile->anRoadEdge[0] < nLeft && nRight < pTile->anRoadEdge[1]) return;
    nHit = BOUNDS_NONE;
    bFront = 0;
    if (pTile->bEventType == BOUNDS_RAIL_EVENT &&
        ((int)pRacer->dwKind == MOVEMENT_BIKE ||
         ((int)pRacer->dwKind == MOVEMENT_RIDER &&
          ((struct Rider *)pRacer)->pBike->nMountState == 1))) {
        nHeight = pTile->bRailFlags & ~(BOUNDS_LEFT_RAIL | BOUNDS_RIGHT_RAIL);
        nHeight = nHeight ? nHeight * 256 : 0x40;
        if (pRacer->nRise < nHeight) {
            if (pTile->bRailFlags & BOUNDS_LEFT_RAIL) {
                nRail = pTile->anOuterEdge[0];
                nDelta = pTile->apNext[0]->anOuterEdge[0] - nRail;
                if (nDelta) nRail += ((pRacer->nZ & 0xff) * nDelta) / 256;
                nRail -= pTile->bRailInset;
                if (nLeft < nRail && nRail < nRight) {
                    nHit = BOUNDS_REFLECT;
                    pPrevious = (struct RoadTile *)pRacer->pPrevTile;
                    nOldEdge = pPrevious->anOuterEdge[0];
                    nDelta = pPrevious->apNext[0]->anOuterEdge[0] - nOldEdge;
                    if (nDelta) nOldEdge += ((pRacer->nPrevZ & 0xff) * nDelta) / 256;
                    nOldEdge -= pPrevious->bRailInset;
                    if (pRacer->nPrevLane >= nOldEdge * 256)
                        nLane = (nRail + 4) * 256 + pRacer->nHalfWidth;
                    else
                        nLane = (nRail - 4) * 256 - pRacer->nHalfWidth;
                }
            }
            if (!nHit && (pTile->bRailFlags & BOUNDS_RIGHT_RAIL)) {
                nRail = pTile->anOuterEdge[1];
                nDelta = pTile->apNext[1]->anOuterEdge[1] - nRail;
                if (nDelta) nRail += ((pRacer->nZ & 0xff) * nDelta) / 256;
                nRail += pTile->bRailInset;
                if (nLeft < nRail && nRail < nRight) {
                    nHit = BOUNDS_REFLECT;
                    pPrevious = (struct RoadTile *)pRacer->pPrevTile;
                    nOldEdge = pPrevious->anOuterEdge[1];
                    nDelta = pPrevious->apNext[1]->anOuterEdge[1] - nOldEdge;
                    if (nDelta) nOldEdge += ((pRacer->nPrevZ & 0xff) * nDelta) / 256;
                    nOldEdge += pPrevious->bRailInset;
                    if (pRacer->nPrevLane <= nOldEdge * 256)
                        nLane = (nRail - 4) * 256 - pRacer->nHalfWidth;
                    else
                        nLane = pRacer->nHalfWidth + (nRail + 4) * 256;
                }
            }
        }
    }
    if (nHit) {
        if (!pRacer->nGroundContact) {
            nHeight = pTile->bRailFlags & ~(BOUNDS_LEFT_RAIL | BOUNDS_RIGHT_RAIL);
            nHeight = nHeight ? nHeight * 256 : 0x40;
            if (nHeight < pRacer->nHalfHeight + pRacer->nRise) {
                switch ((int)pRacer->dwKind) {
                case MOVEMENT_BIKE:
                    if (!((struct Racer *)pRacer)->nMountState) nHit = BOUNDS_RAIL;
                    break;
                case MOVEMENT_RIDER:
                    nHit = BOUNDS_NONE;
                    break;
                }
            }
        }
    } else {
        switch (pTile->bShape) {
        case BOUNDS_ROAD:
            if (pTile->bEventFlags & 0x38) return;
            nEdge = pTile->anOuterEdge[1];
            if (pTile->abSideSprite[1] == 0xff) nEdge += (((pRacer->nZ & 0xff) * 250) / 3) >> 8;
            if (nEdge < nRight) {
                nLane = nEdge * 256 - pRacer->nHalfWidth;
                nHit = BOUNDS_REFLECT;
                nSide = 1;
                nEdge = nRight - nEdge;
            } else {
                nEdge = pTile->anOuterEdge[0];
                if (pTile->abSideSprite[0] == 0xff) nEdge -= (((pRacer->nZ & 0xff) * 250) / 3) >> 8;
                if (nLeft < nEdge) {
                    nLane = pRacer->nHalfWidth + nEdge * 256;
                    nHit = BOUNDS_REFLECT;
                    nSide = 0;
                    nEdge -= nLeft;
                }
            }
            if (!nHit) return;
            pPrevious = (struct RoadTile *)pRacer->pPrevTile;
            if (((pPrevious->bEventFlags & 0x18) ||
                 (pTile->abSideSprite[nSide] != 0xff && pPrevious->abSideSprite[nSide] == 0xff)) &&
                ((pRacer->nHalfWidth + pRacer->nHalfWidth / 2) >> 8) < nEdge) {
                bFront = 1;
                if (nEdge < ((pRacer->nHalfWidth * 2) >> 8)) nHit = BOUNDS_EDGE;
            }
            break;
        case BOUNDS_HILL:
            if ((struct Racer *)pRacer == g_pPlayerRacer || g_pPlayerRacer->pRider == (struct Rider *)pRacer) {
                if (pTile->anBank[1][0] < nRight) {
                    if (pTile->anBank[1][2] > 0) {
                        nLane = pTile->anBank[1][0] * 256 - pRacer->nHalfWidth;
                    } else {
                        if (nRight <= pTile->anBank[1][1]) break;
                        nLane = pTile->anBank[1][1] * 256 - pRacer->nHalfWidth;
                    }
                    nHit = BOUNDS_REFLECT;
                } else {
                    if (nLeft >= pTile->anBank[0][0]) break;
                    if (pTile->anBank[0][2] > 0) {
                        nLane = pRacer->nHalfWidth + pTile->anBank[0][0] * 256;
                    } else {
                        if (nLeft >= pTile->anBank[0][1]) break;
                        nLane = pRacer->nHalfWidth + pTile->anBank[0][1] * 256;
                    }
                    nHit = BOUNDS_REFLECT;
                }
            } else if (pTile->anOuterEdge[1] < nRight) {
                nLane = pTile->anOuterEdge[1] * 256 - pRacer->nHalfWidth;
                nHit = BOUNDS_REFLECT;
            } else if (nLeft < pTile->anOuterEdge[0]) {
                nLane = pRacer->nHalfWidth + pTile->anOuterEdge[0] * 256;
                nHit = BOUNDS_REFLECT;
            }
            break;
        case BOUNDS_TUNNEL:
            if (pTile->anOuterEdge[1] < nRight) {
                nLane = pTile->anOuterEdge[1] * 256 - pRacer->nHalfWidth;
                nHit = BOUNDS_REFLECT;
                nEdge = nRight - pTile->anOuterEdge[1];
            } else if (nLeft < pTile->anOuterEdge[0]) {
                nLane = pRacer->nHalfWidth + pTile->anOuterEdge[0] * 256;
                nHit = BOUNDS_REFLECT;
                nEdge = pTile->anOuterEdge[0] - nLeft;
            }
            if (!nHit) return;
            if (!(((struct RoadTile *)pRacer->pPrevTile)->bEventFlags & 0x40)) {
                nHalf = pRacer->nHalfWidth / 2;
                if ((nHalf >> 8) < nEdge) {
                    bFront = 1;
                    if (nEdge < ((nHalf + pRacer->nHalfWidth) >> 8)) nHit = BOUNDS_EDGE;
                }
            }
            break;
        case BOUNDS_WALL:
            if (pTile->anBank[1][0] < nRight) {
                nLane = pTile->anBank[1][0] * 256 - pRacer->nHalfWidth;
                nHit = BOUNDS_REFLECT;
            } else if (nLeft < pTile->anBank[0][0]) {
                nLane = pRacer->nHalfWidth + pTile->anBank[0][0] * 256;
                nHit = BOUNDS_REFLECT;
            }
            break;
        default: return;
        }
    }
    if (!nHit) return;
    if (bFront) {
        if (abs(pRacer->nSpeed) < 2500) bFront = 0;
        else if (nHit != BOUNDS_EDGE) {
            pRacer->nSpeed = 0;
            MoveRacerForward(pRacer, pRacer->nPrevZ - pRacer->nZ, 0);
        }
    } else {
        switch (nHit) {
        case BOUNDS_REFLECT:
        case BOUNDS_EDGE:
            pRacer->nLateralSpeed = (pRacer->nLateralSpeed * -100) / 256;
            break;
        case BOUNDS_RAIL:
            if ((int)pRacer->dwKind == MOVEMENT_BIKE) {
                ThrowRiderFromBike((struct Racer *)pRacer, 0, 0, IMPACT_RAIL);
                nHeight = pTile->bRailFlags & ~(BOUNDS_LEFT_RAIL | BOUNDS_RIGHT_RAIL);
                nHeight = nHeight ? nHeight * 256 : 0x40;
                if (pRacer->nHalfHeight + pRacer->nRise < nHeight)
                    pRacer->nLateralSpeed = (pRacer->nLateralSpeed * -100) / 256;
                else
                    nLane = pRacer->nLane;
            }
            break;
        }
        pRacer->nLean = 0;
        switch ((int)pRacer->dwKind) {
        case MOVEMENT_BIKE:
            if (pRacer->nLateralSpeed > 0 && ((struct Racer *)pRacer)->nSteerLean > 0) ((struct Racer *)pRacer)->nSteerLean = 0;
            else if (pRacer->nLateralSpeed < 0 && ((struct Racer *)pRacer)->nSteerLean < 0) ((struct Racer *)pRacer)->nSteerLean = 0;
            pRacer->nHeading = 0;
            break;
        case MOVEMENT_RIDER:
            pRacer->nHeading = ((pRacer->nVelForward >= 0) - 1) & ANGLE_HALF_TURN;
            break;
        default:
            pRacer->nHeading = 0;
        }
    }
    if ((bFront || (abs(pRacer->nLateralSpeed) >= 2500 && nHit != BOUNDS_RAIL)) &&
        (int)pRacer->dwKind == MOVEMENT_BIKE) {
        int anBikeImpulse[3], anRiderImpulse[3];

        if (bFront && !((struct Racer *)pRacer)->nRacerKind)
            QueueAudioEvent(BOUNDS_CRASH_EVENT, (DWORD *)&pRacer->nZ, (DWORD *)&pRacer->nSpeed);
        anRiderImpulse[1] = 0;
        anBikeImpulse[1] = 0;
        anRiderImpulse[2] = 80;
        anBikeImpulse[2] = 16;
        anRiderImpulse[0] = 0;
        anBikeImpulse[0] = 0;
        ThrowRiderFromBike((struct Racer *)pRacer, anRiderImpulse, anBikeImpulse, IMPACT_FALL);
    }
    pRacer->nLane = nLane;
}

// UpdatePassiveEntityMotion @ 0x0043adc0 -- __fastcall(ECX = entity); contact loss clears controls before speed integration.
// FUNCTION: ROADRASH 0x0043adc0
void __fastcall UpdatePassiveEntityMotion(struct Entity *pRacer)
{
    if (!pRacer->nGroundContact) {
        pRacer->nDriveForce = 0;
        pRacer->nSteerForce = 0;
        pRacer->bSkid = 0;
    }
    CalculateRacerSpeed(pRacer);
    IntegratePassiveMotion(pRacer);
    ClampRacerToTrackBounds(pRacer);
    if ((int)pRacer->dwKind != 0x10) UpdateRacerVerticalMotion(pRacer);
}

#include "ANIMCHAN.H"

// SetRiderAnimSequence @ 0x0043ae10 -- __fastcall(ECX = channel, DL = sequence), result in AL.
// An empty sequence is refused; 0xff idles the channel for 3600 frames.
// FUNCTION: ROADRASH 0x0043ae10
char __fastcall SetRiderAnimSequence(AnimChannel *pChannel, char bSeq)
{
    if (bSeq != -1) {
        AnimFrame *pFrames = pChannel->ppSequences[(char)bSeq];
        if (!pFrames || !pFrames->pFlagList) return 0;
    }
    pChannel->bSeq = bSeq;
    pChannel->bFrame = 0;
    pChannel->bLoops = 0;
    if (bSeq != -1) {
        pChannel->dwDeadline = (DWORD)-1;
    } else {
        pChannel->dwDeadline = g_dwFrameCounter + 3600;
    }
    return 1;
}

// SetRiderAnimNext @ 0x0043ae60 -- __fastcall(ECX = channel, DL = sequence), result in AL.
// Queues the sequence that follows the current one; an empty sequence is refused.
// FUNCTION: ROADRASH 0x0043ae60
char __fastcall SetRiderAnimNext(AnimChannel *pChannel, char bSeq)
{
    if (bSeq != -1) {
        AnimFrame *pFrames = pChannel->ppSequences[(char)bSeq];
        if (!pFrames || !pFrames->pFlagList) return 0;
    }
    pChannel->bNextSeq = bSeq;
    return 1;
}

// TickAnimSequenceState @ 0x0043ae90 -- __fastcall(ECX = channel).
// Steps to the next frame once its deadline passes, looping or chaining to the queued sequence.
// FUNCTION: ROADRASH 0x0043ae90
void __fastcall TickAnimSequenceState(AnimChannel *pChannel)
{
    BYTE bSeq = pChannel->bSeq == 0xff ? 0 : pChannel->bSeq;
    AnimFrame *pFrame = pChannel->ppSequences[(char)bSeq] + pChannel->bFrame;
    DWORD dwDeadline;

    pChannel->pFrame = pFrame;
    if (!pFrame) return;
    if (pChannel->dwDeadline == (DWORD)-1) {
        pChannel->dwDeadline = pFrame->bTicks + g_dwFrameCounter;
    }
    dwDeadline = pChannel->dwDeadline;
    if (dwDeadline > g_dwFrameCounter) return;
    if ((pFrame->bTransition & 0xf) == 0) {
        pChannel->bFrame++;
    } else if ((pFrame->bTransition & 0xf) == 1 && pChannel->bNextSeq == 0xff) {
        pChannel->bFrame = (pFrame->bTransition >> 4) & 0xf;
        pChannel->bLoops++;
    } else {
        pChannel->bFrame = 0;
        pChannel->bLoops = 0;
        pChannel->bSeq = pChannel->bNextSeq;
        pChannel->bNextSeq = 0xff;
        bSeq = pChannel->bSeq == 0xff ? 0 : pChannel->bSeq;
    }
    pFrame = pChannel->ppSequences[(char)bSeq] + pChannel->bFrame;
    if (pFrame) {
        pChannel->dwDeadline = pFrame->bTicks + dwDeadline;
    }
}

#define RR_ANIMLOOK_CLIENT_RECORDS
#include "ANIMLOOK.H"

// The bits of a cel's flag word that SelectRacerAnimFrame reads. Bits 11 to 15 each add a fraction
// of a turn (ANGLE_FULL_TURN) to the roll correction and bit 4 negates it; bit 3, on the frame's first
// cel, turns the yaw half around.
#define CEL_YAW_REVERSED 0x8
#define CEL_ROLL_NEGATE 0x10
#define CEL_ROLL_96TH 0x800
#define CEL_ROLL_48TH 0x1000
#define CEL_ROLL_24TH 0x2000
#define CEL_ROLL_12TH 0x4000
#define CEL_ROLL_8TH 0x8000

// SelectRacerAnimFrame @ 0x0043af60 -- __fastcall(ECX = entity, EDX = tile view).
// Angular ranges, signed byte frame indices and flags select a real shape record;
// missing cels clear only pSpriteShape. The cel lookup returns ShapeFrame, whose
// node and optional POINT anchor are distinct from the AnimFrame selector above.
// FUNCTION: ROADRASH 0x0043af60
void __fastcall SelectRacerAnimFrame(struct Entity *pEntity, struct TileView *pView)
{
    AnimFrame *pFrame = (AnimFrame *)pEntity->pDrawFrame;
    int anAngles[3];
    int nYaw;
    int nRoll;
    int nStep;
    int nGroup;
    int nCorrection;
    DWORD dwFlags;
    DWORD *pFlags;
    struct ShapeFrame *pCel;
    POINT *pAnchor;

    if (!pFrame) {
        pEntity->pSpriteShape = 0;
        return;
    }
    ComputeRacerViewAngles(pEntity, anAngles, pView);
    pFlags = pFrame->pFlagList;
    if (pFlags && (pFlags[1] & CEL_YAW_REVERSED)) anAngles[1] += ANGLE_HALF_TURN - ANGLE_BYTE_STEP;
    if (anAngles[2] >= ANGLE_HALF_TURN - ANGLE_BYTE_STEP) anAngles[2] -= ANGLE_FULL_TURN - ANGLE_BYTE_STEP;
    if (anAngles[1] >= ANGLE_HALF_TURN - ANGLE_BYTE_STEP) anAngles[1] -= ANGLE_FULL_TURN - ANGLE_BYTE_STEP;
    if (anAngles[0] >= ANGLE_HALF_TURN - ANGLE_BYTE_STEP) anAngles[0] -= ANGLE_FULL_TURN - ANGLE_BYTE_STEP;
    if (pFrame->bYawRange) {
        if (pFrame->bYawRange < 250) {
            nYaw = (((int)(signed char)(pFrame->bYawSteps & 0xfe) << 12) / pFrame->bYawRange) *
                   ((pFrame->bYawRange * 256) / 2 + anAngles[1] / 256);
            nYaw = nYaw / 16 + 0x8000;
        } else {
            switch ((signed char)pFrame->bYawSteps) {
            case 2: nYaw = (anAngles[1] + ANGLE_HALF_TURN) / 128; break;
            case 4: nYaw = (anAngles[1] + ANGLE_HALF_TURN) / 64; break;
            case 8: nYaw = (anAngles[1] + ANGLE_HALF_TURN) / 32; break;
            default: nYaw = ((anAngles[1] + ANGLE_HALF_TURN) * (signed char)pFrame->bYawSteps) / 256;
            }
        }
        nYaw >>= 16;
        if (nYaw >= (signed char)pFrame->bYawSteps) nYaw = (signed char)pFrame->bYawSteps - 1;
        if (nYaw < 0) nYaw = 0;
    } else nYaw = 0; nYaw = rr95_taunt_yaw(pEntity, pFrame, nYaw);
#if defined(_WIN64)
    if (pFrame->bHasRoll && pFrame->bRollRange && (signed char)pFrame->bRollSteps > 1) {
#else
    if (pFrame->bHasRoll && (signed char)pFrame->bRollSteps > 1) {
#endif
        nStep = (pFrame->bRollRange << ANGLE_BYTE_SHIFT) / (signed char)pFrame->bRollSteps;
        nRoll = (signed char)((pFrame->bRollRange * 0x8000 + anAngles[2]) / nStep);
        if (nRoll > (signed char)pFrame->bRollSteps - 1) nRoll = (signed char)pFrame->bRollSteps - 1;
        else if (nRoll < 0) nRoll = 0;
#if defined(_WIN64)
        dwFlags = GetAnimFrameFlags((AnimChunkPair *)&pEntity->pDrawCans, pFrame->nGroup + nYaw, nRoll);
#else
        pFlags = pFrame->pFlagList;
        dwFlags = pFlags[(pFlags[0] + 1) * nYaw + nRoll + 1];
#endif
        nCorrection = ((dwFlags & CEL_ROLL_8TH) ? ANGLE_FULL_TURN / 8 : 0) +
                      ((dwFlags & CEL_ROLL_96TH) ? ANGLE_FULL_TURN / 96 : 0) +
                      ((dwFlags & CEL_ROLL_48TH) ? ANGLE_FULL_TURN / 48 : 0) +
                      ((dwFlags & CEL_ROLL_12TH) ? ANGLE_FULL_TURN / 12 : 0) +
                      ((dwFlags & CEL_ROLL_24TH) ? ANGLE_FULL_TURN / 24 : 0);
        if (nCorrection > 7) nCorrection = 7;
        else if (nCorrection < -7) nCorrection = -7;
        if (dwFlags & CEL_ROLL_NEGATE) nCorrection = -nCorrection;
        pEntity->nSpriteAngle = anAngles[2] - nCorrection;
    } else {
        pEntity->nSpriteAngle = anAngles[2];
        nRoll = 0;
    }
    nGroup = pFrame->nGroup;
    if (!pFrame->bHasRoll) {
        nRoll = nYaw;
        nYaw = 0;
    }
    pCel = ResolveAnimFrameCel((AnimChunkPair *)&pEntity->pDrawCans, nGroup + nYaw,
                              (signed char)pFrame->bFirstFrame + nRoll, (DWORD *)&pEntity->dwSpriteFlags);
    if (pCel) {
        pEntity->pSpriteShape = pCel->pNode;
        pAnchor = pCel->pAnchor; if (!pAnchor && rr95_city_pedestrian_anchor(pEntity, pCel)) return;
        if (pAnchor) {
            *(POINT *)&pEntity->nAnchorX = *pAnchor;
            return;
        }
        pEntity->pSpriteShape = 0;
        return;
    }
    pEntity->pSpriteShape = 0;
}
