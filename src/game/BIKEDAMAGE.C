#include "../compat/vibration_bridge.h"
#include "../compat/upstream_declarations.h"
#include "BIKECONTROL.H"
#include "BIKEIMPACT.H"
#include "ANIMCHAN.H"
#include "GAMEEVENT.H"
#include "RACERCONTROL.H"

// RACERFLOW.H's racer kinds; including that header moves ThrowRiderFromBike.
#define RACER_KIND_REMOTE (-1)
#define RACER_KIND_PLAYER 0
#define RACER_KIND_OPPONENT 1
// nMountState: 0 while mounted, MOUNT_THROWN from the throw until the rider stops, then MOUNT_DOWN while
// off the bike; a received impulse-free fall (a dismount) goes straight to MOUNT_DOWN.
#define MOUNT_THROWN 1
#define MOUNT_DOWN 2
// The entity's five position fields, nZ to pTile, or their nPrev copies; and three ints: the speeds,
// the velocities, or nPitch with the heading and lean.
#if defined(_WIN64)
#include "RENDERREC.H"
#else
#define ENTITY_POSITION_SIZE (5 * sizeof(int))
#endif
#define ENTITY_VECTOR_SIZE (3 * sizeof(int))

// RANDTRACK.C owns both complete collision records.

char __fastcall SetRacerAnimation(AnimChannel *pChannel, signed char bSequence);
char __fastcall SetRacerNextAnimation(AnimChannel *pChannel, signed char bSequence);
int __fastcall UpdateRacerFinishDistance(struct Rider *pRider);

enum { REPLAY_FALL_ANIMATION = 38 };

#include "BIKEBOX.H"

// ThrowRiderFromBike @ 0x00403d60 -- __fastcall(ECX = bike, EDX = rider impulse), stack = bike impulse and reason.
// Ownership gates precede the network snapshot; impulses are applied only after copying bike motion to the rider.
// FUNCTION: ROADRASH 0x00403d60
void __fastcall ThrowRiderFromBike(struct Racer *pBike, const int *pRiderImpulse, const int *pBikeImpulse, int nReason)
{
    struct Rider *pRider = pBike->pRider;
    AnimChannel *pChannel = (AnimChannel *)&pRider->dwAnimCans;
    int nKind = pBike->nRacerKind;

    if (nKind == RACER_KIND_REMOTE) return;
    if ((nKind == RACER_KIND_OPPONENT || (g_pCopRacer && g_pCopRacer == pBike)) &&
        !((nKind == RACER_KIND_OPPONENT || (g_pCopRacer && g_pCopRacer == pBike)) &&
          (BYTE)g_abNetworkRacerOwner[pBike->bSlot] == (BYTE)g_pPlayerRacer->bSlot) &&
        g_abNetworkRacerOwner[pBike->bSlot] != -1) return;
    if (pBike->nMountState) return; rr95_vibration_contact(pBike, 60000, 2000);
    if (nKind == RACER_KIND_PLAYER ||
        ((nKind == RACER_KIND_OPPONENT || (g_pCopRacer && g_pCopRacer == pBike)) &&
         (BYTE)g_abNetworkRacerOwner[pBike->bSlot] == (BYTE)g_pPlayerRacer->bSlot)) {
        if (g_bHasJoinedNetwork | g_bIsNetworkHost)
            SendRiderEjection(pBike, pRiderImpulse, pBikeImpulse, nReason);
    }
    if (g_pCopRacer && g_pCopRacer->pRider == pRider)
        QueueAudioEvent(AUDIO_EVENT_COP_SIREN, 0, 0);

#if defined(_WIN64)
    memcpy(&pRider->nZ, &pBike->nZ, ENTITY_POSITION_BYTES);
    memcpy(&pRider->nPrevZ, &pBike->nPrevZ, ENTITY_POSITION_BYTES);
#else
    memcpy(&pRider->nZ, &pBike->nZ, ENTITY_POSITION_SIZE);
    memcpy(&pRider->nPrevZ, &pBike->nPrevZ, ENTITY_POSITION_SIZE);
#endif
    memcpy(&pRider->nPitch, &pBike->nPitch, ENTITY_VECTOR_SIZE);
    pRider->nLean = 0;
    pBike->nRollDrag = 0x5f;
    pRider->nRollDrag = 0x46;
    memcpy(&pRider->nSpeed, &pBike->nSpeed, ENTITY_VECTOR_SIZE);
    pRider->nHeldLateralSpeed = pBike->nHeldLateralSpeed;
    memcpy(&pRider->nVelForward, &pBike->nVelForward, ENTITY_VECTOR_SIZE);
    pRider->nSteerForce = 0;
    pRider->nVerticalAccel = 0;
    pRider->nDriveForce = 0;
    pRider->dwUnused120 = 0;
    pRider->pHazard = 0;
    pRider->nTravelHeading = 0;
    pRider->bSkid = 0;
    pRider->dwUnused198 = 0;
    pRider->bContactSides = 0;
    pRider->pCollider = 0;
    pRider->nStepRise = pBike->nStepRise;
    pRider->nStepTurn = pBike->nStepTurn;
    pRider->nStepFromZ = pBike->nStepFromZ;
    pRider->nStepToZ = pBike->nStepToZ;
    pRider->pStepFromTile = pBike->pStepFromTile;
    pRider->pStepToTile = pBike->pStepToTile;
    pRider->nSurfaceDrag = pBike->nSurfaceDrag;
    pRider->nGroundContact = pBike->nGroundContact;
    if (pRiderImpulse) {
        pRider->nLateralSpeed += pRiderImpulse[1];
        pRider->nVerticalSpeed += pRiderImpulse[2];
        pRider->nSpeed += pRiderImpulse[0];
    }
    if (pBikeImpulse) {
        pBike->nLateralSpeed += pBikeImpulse[1];
        pBike->nVerticalSpeed += pBikeImpulse[2];
        pBike->nSpeed += pBikeImpulse[0];
    }
    pRider->nRise += 0x4b00;
    pBike->nRise += pBike->nContactSlack;
    pBike->nThrowReason = nReason;
    pBike->nMountState = MOUNT_THROWN;
    pRider->bFlags |= 3;
    pBike->nSpriteAngle = 0;
    pBike->nSteerLean = 0;
    pBike->bDriveCut = 1;
    pBike->nHalfWidth = g_ThrownBikeCollisionShape.nHalfWidth;
    pBike->nHalfLength = g_ThrownBikeCollisionShape.nHalfLength;
    pBike->nHalfHeight = g_ThrownBikeCollisionShape.nHalfHeight;
    switch (nReason) {
    case IMPACT_HARD:
        SetRacerAnimation(pChannel, IMPACT_ANIM_HARD);
        SetRacerNextAnimation(pChannel, -1);
        break;
    case IMPACT_RAIL:
        SetRacerAnimation(pChannel, IMPACT_ANIM_FALL);
        SetRacerNextAnimation(pChannel, -1);
        break;
    case IMPACT_COMBAT:
    case IMPACT_KNOCKBACK:
        SetRacerAnimation(pChannel, IMPACT_ANIM_COMBAT);
        SetRacerNextAnimation(pChannel, -1);
        break;
    default:
        SetRacerAnimation(pChannel, IMPACT_ANIM_FALL);
        SetRacerNextAnimation(pChannel, -1);
    }
    UpdateRacerFinishDistance(pRider);
}

// ApplyReceivedRiderEjection @ 0x004040d0 -- __fastcall(ECX = bike); consumes the received ejection, including its impulse-free fall case.
// FUNCTION: ROADRASH 0x004040d0
void __fastcall ApplyReceivedRiderEjection(struct Racer *pBike)
{
    struct Rider *pRider;
    RiderEjectionPacket *pPacket;
    AnimChannel *pChannel;
    int anRiderImpulse[3], anBikeImpulse[3];
    int *pRiderImpulse, *pBikeImpulse;
    int nReason;

    if (!pBike) return;
    pPacket = (RiderEjectionPacket *)g_abNetRecvEjection + pBike->bSlot;
    nReason = pPacket->bReason;
    pRiderImpulse = pPacket->bHasImpulse ? anRiderImpulse : 0;
    pBikeImpulse = pPacket->bHasImpulse ? anBikeImpulse : 0;
    pRider = pBike->pRider;
    pChannel = (AnimChannel *)&pRider->dwAnimCans;
    if (pPacket->bHasImpulse) {
        pRiderImpulse[1] = pPacket->anRiderImpulse[1];
        pRiderImpulse[2] = pPacket->anRiderImpulse[2];
        pRiderImpulse[0] = pPacket->anRiderImpulse[0];
        pBikeImpulse[1] = pPacket->anBikeImpulse[1];
        pBikeImpulse[2] = pPacket->anBikeImpulse[2];
        pBikeImpulse[0] = pPacket->anBikeImpulse[0];
    }
    if (pBike->nMountState) return;
    pPacket->bPresent = 0;
    if (g_pCopRacer && g_pCopRacer->pRider == pRider)
        QueueAudioEvent(AUDIO_EVENT_COP_SIREN, 0, 0);
#if defined(_WIN64)
    memcpy(&pRider->nZ, &pBike->nZ, ENTITY_POSITION_BYTES);
    memcpy(&pRider->nPrevZ, &pBike->nPrevZ, ENTITY_POSITION_BYTES);
#else
    memcpy(&pRider->nZ, &pBike->nZ, ENTITY_POSITION_SIZE);
    memcpy(&pRider->nPrevZ, &pBike->nPrevZ, ENTITY_POSITION_SIZE);
#endif
    memcpy(&pRider->nPitch, &pBike->nPitch, ENTITY_VECTOR_SIZE);
    pRider->nLean = 0;
    pBike->nRollDrag = 0x5f;
    pRider->nRollDrag = 0x46;
    memcpy(&pRider->nSpeed, &pBike->nSpeed, ENTITY_VECTOR_SIZE);
    pRider->nHeldLateralSpeed = pBike->nHeldLateralSpeed;
    memcpy(&pRider->nVelForward, &pBike->nVelForward, ENTITY_VECTOR_SIZE);
    pRider->nSteerForce = 0;
    pRider->nVerticalAccel = 0;
    pRider->nDriveForce = 0;
    pRider->dwUnused120 = 0;
    pRider->pHazard = 0;
    pRider->nTravelHeading = 0;
    pRider->bSkid = 0;
    pRider->dwUnused198 = 0;
    pRider->bContactSides = 0;
    pRider->pCollider = 0;
    pRider->nStepRise = pBike->nStepRise;
    pRider->nStepTurn = pBike->nStepTurn;
    pRider->nStepFromZ = pBike->nStepFromZ;
    pRider->nStepToZ = pBike->nStepToZ;
    pRider->pStepFromTile = pBike->pStepFromTile;
    pRider->pStepToTile = pBike->pStepToTile;
    pRider->nSurfaceDrag = pBike->nSurfaceDrag;
    pRider->nGroundContact = pBike->nGroundContact;
    if (pRiderImpulse) {
        pRider->nLateralSpeed += pRiderImpulse[1];
        pRider->nVerticalSpeed += pRiderImpulse[2];
        pRider->nSpeed += pRiderImpulse[0];
    }
    if (pBikeImpulse) {
        pBike->nLateralSpeed += pBikeImpulse[1];
        pBike->nVerticalSpeed += pBikeImpulse[2];
        pBike->nSpeed += pBikeImpulse[0];
    }
    pRider->nRise += 0x4b00;
    pBike->nRise += pBike->nContactSlack;
    pBike->nThrowReason = nReason;
    pBike->nMountState = MOUNT_THROWN;
    pRider->bFlags |= 3;
    pBike->nSpriteAngle = 0;
    pBike->nSteerLean = 0;
    pBike->bDriveCut = 1;
    pBike->nHalfWidth = g_ThrownBikeCollisionShape.nHalfWidth;
    pBike->nHalfLength = g_ThrownBikeCollisionShape.nHalfLength;
    pBike->nHalfHeight = g_ThrownBikeCollisionShape.nHalfHeight;
    switch (nReason) {
    case IMPACT_HARD:
        SetRacerAnimation(pChannel, IMPACT_ANIM_HARD);
        SetRacerNextAnimation(pChannel, -1);
        break;
    case IMPACT_RAIL:
        SetRacerAnimation(pChannel, IMPACT_ANIM_FALL);
        SetRacerNextAnimation(pChannel, -1);
        break;
    case IMPACT_COMBAT:
    case IMPACT_KNOCKBACK:
        SetRacerAnimation(pChannel, IMPACT_ANIM_COMBAT);
        SetRacerNextAnimation(pChannel, -1);
        break;
    default:
        SetRacerAnimation(pChannel, IMPACT_ANIM_FALL);
        SetRacerNextAnimation(pChannel, -1);
    }
    UpdateRacerFinishDistance(pRider);
    if (!pRiderImpulse && !pBikeImpulse && nReason == IMPACT_FALL) {
        SetRacerAnimation(pChannel, REPLAY_FALL_ANIMATION);
        SetRacerNextAnimation(pChannel, REPLAY_FALL_ANIMATION);
        pBike->nMountState = MOUNT_DOWN;
        pBike->nLane -= 9000;
    }
}

enum { BIKE_RESET_ANIMATION = 0, BIKE_UPRIGHT_ROLL_DRAG = 0x8 };

// ApplyReceivedRemount @ 0x00404480 -- __fastcall(ECX = bike, nullable).
// Restores both animation channels and rider stats, clears transient state, then synchronizes motion and road distance.
// FUNCTION: ROADRASH 0x00404480
void __fastcall ApplyReceivedRemount(struct Racer *pBike)
{
    struct RiderStats *pStats;

    if (pBike) {
        g_abNetRecvRemount[pBike->bSlot].abPayload[0] = 0;
        *(DWORD *)&pBike->nMountState = 0;
        SetRacerAnimation((AnimChannel *)&pBike->dwAnimCans, BIKE_RESET_ANIMATION);
        SetRacerAnimation((AnimChannel *)&pBike->pRider->dwAnimCans, BIKE_RESET_ANIMATION);
        SetRacerNextAnimation((AnimChannel *)&pBike->dwAnimCans, BIKE_RESET_ANIMATION);
        SetRacerNextAnimation((AnimChannel *)&pBike->pRider->dwAnimCans, BIKE_RESET_ANIMATION);
        pBike->pAnimFrame = 0;
        *(DWORD *)&pBike->nRollDrag = BIKE_UPRIGHT_ROLL_DRAG;
        pStats = pBike->pRider->pStats;
        *(DWORD *)&pStats->nHealth = (DWORD)pStats->nHealthCap;
        pBike->pRider->bFlags &= 0xfc;
        pBike->bDriveCut = 0;
        *(DWORD *)&pBike->nDriveForce = 0;
        *(DWORD *)&pBike->nSteerForce = 0;
        *(DWORD *)&pBike->nLateralSpeed = 0;
        *(DWORD *)&pBike->nSteerLean = 0;
        *(DWORD *)&pBike->nHalfWidth = g_BikeCollisionShape.nHalfWidth;
        *(DWORD *)&pBike->nHalfLength = g_BikeCollisionShape.nHalfLength;
        *(DWORD *)&pBike->nHalfHeight = g_BikeCollisionShape.nHalfHeight;
        SyncRacerState(pBike);
        UpdateRacerFinishDistance(pBike->pRider);
    }
}

// ResetRiderState @ 0x00404560 -- __fastcall(ECX = bike); publishes locally owned remounts before restoring both actors.
// Unlike ApplyReceivedRemount, an offline call leaves the received reset byte untouched and does not accept a null bike.
// FUNCTION: ROADRASH 0x00404560
void __fastcall ResetRiderState(struct Racer *pBike)
{
    struct RiderStats *pStats;
    AnimChannel *pChannel;

    if ((g_bHasJoinedNetwork | g_bIsNetworkHost) &&
        (!pBike->nRacerKind ||
         ((pBike->nRacerKind == 1 || (g_pCopRacer && pBike == g_pCopRacer)) &&
          (BYTE)g_abNetworkRacerOwner[pBike->bSlot] == (BYTE)g_pPlayerRacer->bSlot)))
        SendRacerUpdate(pBike);
    if ((g_bHasJoinedNetwork | g_bIsNetworkHost) && g_abNetRecvRemount[pBike->bSlot].abPayload[0])
        g_abNetRecvRemount[pBike->bSlot].abPayload[0] = 0;
    pBike->nMountState = BIKE_MOUNTED;
    pChannel = (AnimChannel *)&pBike->dwAnimCans;
    SetRacerAnimation(pChannel, 0);
    SetRacerAnimation((AnimChannel *)&pBike->pRider->dwAnimCans, 0);
    SetRacerNextAnimation(pChannel, 0);
    SetRacerNextAnimation((AnimChannel *)&pBike->pRider->dwAnimCans, 0);
#if defined(_WIN64)
    pBike->pAnimFrame = 0;
#else
    *(int *)&pBike->pAnimFrame = 0;
#endif
    pBike->nRollDrag = 8;
    pStats = pBike->pRider->pStats;
    pStats->nHealth = pStats->nHealthCap;
    pBike->pRider->bFlags &= 0xfc;
    pBike->bDriveCut = 0;
    pBike->nDriveForce = 0;
    pBike->nSteerForce = 0;
    pBike->nLateralSpeed = 0;
    pBike->nSteerLean = 0;
    pBike->nHalfWidth = g_BikeCollisionShape.nHalfWidth;
    pBike->nHalfLength = g_BikeCollisionShape.nHalfLength;
    pBike->nHalfHeight = g_BikeCollisionShape.nHalfHeight;
    SyncRacerState(pBike);
    UpdateRacerFinishDistance(pBike->pRider);
}

#include "RACERCONTACT.H"

int GetRandomInt(void);
void __fastcall MoveRacerForward(struct Entity *pRacer, int nDistance, BYTE bIntegrate);

// HandleRiderCollisionResponse @ 0x004046b0 -- __fastcall(ECX = rider).
// The contact in pCollider may be its own bike. Even ignored contacts clear the
// three impulses and flag byte, clamp speed, and update unmounted road distance.
// All signed divisions truncate toward zero.
// Speed accesses through an integer address keep retail's reloads after stores.
// FUNCTION: ROADRASH 0x004046b0
void __fastcall HandleRiderCollisionResponse(struct Rider *pRider)
{
    AnimChannel *pAnimation = (AnimChannel *)&pRider->dwAnimCans;
    struct Entity *pOther = pRider->pCollider;
    int nSpeed;

    if ((int)pOther->dwKind != 2 &&
        !(pOther == (struct Entity *)pRider->pBike && pOther->nSpeed < 10 && !pOther->nRise)) {
        if (!pRider->pBike->nRacerKind)
            QueueAudioEvent(4, (DWORD *)&pRider->nZ, (DWORD *)&pRider->nSpeed);
        if (pRider->pBike->nMountState != 2 || pOther->nSpeed >= 1700) {
            if (pOther->dwKind & 0x15) pRider->nRise = pOther->nHalfHeight * 2;
            if (pRider->nRise > 0x5000) pRider->nRise = 0x5000;
            nSpeed = abs(pRider->nSpeed);
            if (nSpeed > 500) pRider->nVerticalSpeed = abs(pRider->nVerticalSpeed / 2) + nSpeed / 16;
            else pRider->nVerticalSpeed = 0;
#if defined(_WIN64)
            pRider->nSpeed -= pRider->nSpeed / 4;
#else
            *(int *)((int)pRider + FIELD_OFFSET(struct Rider, nSpeed)) -= *(int *)((int)pRider + FIELD_OFFSET(struct Rider, nSpeed)) / 4;
#endif
            if (pAnimation->bSeq != 33 && pAnimation->bSeq != 29) {
                SetRacerAnimation(pAnimation, 28);
                SetRacerNextAnimation(pAnimation, 28);
            }
            if (pRider->nVerticalSpeed > 0x150) pRider->nVerticalSpeed = 0x150;
            if (pRider->pBike->nMountState == 2 && pOther->nSpeed > 1700) {
#if defined(_WIN64)
                pRider->nSpeed += pOther->nSpeed / 4;
#else
                *(int *)((int)pRider + FIELD_OFFSET(struct Rider, nSpeed)) += pOther->nSpeed / 4;
#endif
                pRider->pBike->nMountState = 1;
                SetRacerAnimation(pAnimation, 34);
                SetRacerNextAnimation(pAnimation, 38);
            }
            if (pRider->pBike == g_pPlayerRacer) {
                if (pRider->nSpeed > 6000)
                    QueueAudioEvent((GetRandomInt() & 1) + 4, (DWORD *)&pRider->nZ, (DWORD *)&pRider->nSpeed);
                else if (pRider->nSpeed > 2000)
                    QueueAudioEvent((GetRandomInt() & 1) + 3, (DWORD *)&pRider->nZ, (DWORD *)&pRider->nSpeed);
            }
        }
        if (pRider->nVerticalSpeed < 3000) {
            if (pRider->pCollider->nLane < pRider->nLane)
                pRider->nLane += (pRider->nHalfWidth + pRider->pCollider->nHalfWidth) / 16 *
                                           pRider->pBike->nElapsed;
            else pRider->nLane -= (pRider->nHalfWidth + pRider->pCollider->nHalfWidth) / 16 *
                                            pRider->pBike->nElapsed;
            MoveRacerForward((struct Entity *)pRider, (DWORD)GetRandomInt() % 33 - 16, 1);
        }
    }
    pRider->nImpulseLateral = 0;
    pRider->nImpulseVertical = 0;
    pRider->nImpulseForward = 0;
    pRider->bContactSides = 0;
#if defined(_WIN64)
    if (pRider->nSpeed > 30000) pRider->nSpeed = 30000;
#else
    if (*(int *)((int)pRider + FIELD_OFFSET(struct Rider, nSpeed)) > 30000) pRider->nSpeed = 30000;
#endif
    if (pRider->nSpeed < -2000) pRider->nSpeed = -2000;
    if (pRider->nVerticalSpeed > 10000) pRider->nVerticalSpeed = 10000;
    if (pRider->nVerticalSpeed < -10000) pRider->nVerticalSpeed = -10000;
    if (pRider->pBike->nMountState) UpdateRacerFinishDistance(pRider);
}

// HandleBikeCollisionResponse @ 0x004049c0 -- __fastcall(ECX = bike).
// Contact impulses nImpulseForward, nImpulseLateral and nImpulseVertical are consumed
// once. Type-2 road contacts seed the temporary bike animation and skip the lean
// response; other types select impact, separation, ramp launch and lean response.
// Retail never sets nReference on the unmounted path; its slot still holds the damage
// magnitude there, so the lean test compares against that. The nRise update and the
// nLeanLimit read go through an integer address to keep retail's reload and its
// store-then-load order; the speed, contact and first nHalfHeight reads do so for
// retail's register choice in the lateral compare.
// FUNCTION: ROADRASH 0x004049c0
void __fastcall HandleBikeCollisionResponse(struct Racer *pBike)
{
    int *pImpulse;
    int nRoll;
    int nDamage;
    int nValue;
    char bThrown;
    int nReference;
#if defined(_WIN64)
    const struct TileHazard *pHazard;
#else
    BYTE *pHazard;
#endif
    int nLimit;
    int nSpeed;
    int nScale;
    struct Rider *pRider;
    struct Entity *pOther;
    int nReason;

    pRider = pBike->pRider;
#if defined(_WIN64)
    nSpeed = pBike->nSpeed;
#else
    nSpeed = *(int *)((int)pBike + FIELD_OFFSET(struct Racer, nSpeed));
#endif
    nScale = pBike->nImpulseScale;
#if defined(_WIN64)
    pOther = pBike->pCollider;
#else
    pOther = *(struct Entity **)((int)pBike + FIELD_OFFSET(struct Racer, pCollider));
#endif
    nReason = 6;
    pImpulse = &pBike->nImpulseForward;
    nDamage = (abs(pImpulse[0]) + abs(pImpulse[1]) + abs(pImpulse[2])) >> 10;
    bThrown = 0; nReference = nDamage;
    if (!(pOther == (struct Entity *)pRider && pBike->nSpeed < 10 && !pBike->nRise)) {
        if (!pBike->nMountState) {
            if ((int)pOther->dwKind == 2) {
#if defined(_WIN64)
                pHazard = (const struct TileHazard *)pOther->pHazard;
#else
                pHazard = pOther->pHazard;
#endif
                if ((pBike->nZ >> 8) != pRider->nContactTile) {
#if defined(_WIN64)
                    switch (pHazard->bKind) {
#else
                    switch (pHazard[2]) {
#endif
                    case 3: case 6: case 9: pBike->nGripLossTimer = 60; break;
                    case 4: case 7: case 10: pBike->nGripLossTimer = 120; break;
                    case 5: case 8: case 11: pBike->nGripLossTimer = 180; break;
                    }
                    if (nSpeed > 1000) {
#if defined(_WIN64)
                        pRider->bContactSeq = pHazard->bShape;
#else
                        pRider->bContactSeq = pHazard[0];
#endif
                        pRider->bContactFrame = 1;
                        pRider->dwContactTime = g_dwFrameCounter;
                        pRider->nContactTile = pBike->nZ >> 8;
                        pBike->bAnimFrame = pRider->bContactFrame;
                        pBike->bAnimSeq = pRider->bContactSeq;
                    }
                    pBike->nLateralSpeed = 0;
                    pBike->nSteerLean = pBike->nSteerLean / 2 + pBike->nSteerLean;
                }
                rr95_vibration_contact(pBike, 16000, 150); goto clamp;
            }
            pRider->bContactFrame = 0;
            if ((int)pOther->dwKind == 1)
                pBike->pCollider->nHalfHeight /= 2;
            if (pBike == g_pPlayerRacer) {
                nValue = abs(pImpulse[0]);
                if (nValue > 6000) {
                    if (!pBike->nMountState)
                        QueueAudioEvent(GetRandomInt() % 2 + 4, (DWORD *)&pBike->nZ, (DWORD *)&pBike->nSpeed);
                    QueueAudioEvent(GetRandomInt() % 2 + 1, (DWORD *)&pBike->nZ, (DWORD *)&pBike->nSpeed);
                } else if (nValue > 2000 || abs(pImpulse[1]) > 1000) {
                    if (!pBike->nMountState)
                        QueueAudioEvent(GetRandomInt() % 2 + 3, (DWORD *)&pBike->nZ, (DWORD *)&pBike->nSpeed);
                    QueueAudioEvent(GetRandomInt() % 2, (DWORD *)&pBike->nZ, (DWORD *)&pBike->nSpeed);
                }
            }
#if defined(_WIN64)
            if ((pBike->pCollider)->nHalfHeight < 0x2000) nReason = 0;
#else
            if ((*(struct Entity **)((int)pBike + FIELD_OFFSET(struct Racer, pCollider)))->nHalfHeight < 0x2000) nReason = 0;
#endif
            else if (pBike->bContactSides & 0x40) {
                if (pOther->nHalfHeight < 0x2800 && !(pOther->dwKind & 0x10)) nReason = 1;
                else nReason = 2;
            } else nReason = 3;
            rr95_vibration_collision(pBike, nDamage, nReason, pOther->dwKind); pImpulse[1] = pImpulse[1] * nScale / 256;
            pImpulse[2] = pImpulse[2] * nScale / 256;
            pImpulse[0] = pImpulse[0] * nScale / 256;
            nReference = pBike->nLateralSpeed;
            if (!nReason) {
                nValue = pBike->nSpeed;
                if (nValue < 300 && pBike->bContactSides == 0x20) {
                    MoveRacerForward((struct Entity *)pBike, pBike->nElapsed * 2, 0);
                    nReason = 6;
                } else if ((int)pOther->dwKind == 0x20 && ((struct HazardActor *)pOther)->nState != 2) {
                    if (nValue < 2000) nReason = 6;
                } else if (nValue < 500) nReason = 6;
                if (!nReason) {
#if defined(_WIN64)
                    pBike->nRise += pBike->pCollider->nHalfHeight / 2;
#else
                    *(int *)((int)pBike + FIELD_OFFSET(struct Racer, nRise)) += pBike->pCollider->nHalfHeight / 2;
#endif
                    nValue = pBike->pCollider->nHalfHeight * abs(pImpulse[0]) * 2;
                    pBike->nVerticalSpeed += nValue / 0x4000 / 16 * 4;
                    goto roll;
                }
            } else {
                if (pOther->dwKind & 0xc) bThrown = ApplyBikeImpact(pBike, 0, nDamage / 16, nReason);
                else bThrown = ApplyBikeImpact(pBike, nDamage, nDamage, nReason);
                if (nReason != 1 && nReason != 2) {
                    if (bThrown) {
                        pBike->nVerticalSpeed += abs(pImpulse[0]) / 256;
                    } else if (pBike->pCollider->nLane < pBike->nLane) {
                        if (pBike->nLateralSpeed < 0) pBike->nLateralSpeed = 0;
                        pBike->nLateralSpeed += abs(pImpulse[0]) / 2;
                        pBike->nSpeed -= abs(pImpulse[0]) / 4;
                        if (pBike->nSpeed < 0) pBike->nSpeed = 0;
                    } else {
                        if (pBike->nLateralSpeed > 0) pBike->nLateralSpeed = 0;
                        pBike->nLateralSpeed -= abs(pImpulse[0]) / 2;
                        pBike->nSpeed -= abs(pImpulse[0]) / 4;
                        if (pBike->nSpeed < 0) pBike->nSpeed = 0;
                    }
                } else if (!bThrown) {
                    if (pBike->nSpeed - pOther->nVelForward > 6000) {
                        int aRiderImpulse[3], aBikeImpulse[3];

                        aRiderImpulse[1] = 0;
                        aRiderImpulse[2] = 0x200;
                        aRiderImpulse[0] = 0;
                        aBikeImpulse[1] = 0;
                        aBikeImpulse[2] = 0x100;
                        aBikeImpulse[0] = 0;
                        ThrowRiderFromBike(pBike, aRiderImpulse, aBikeImpulse, nReason);
                    } else pBike->nSpeed += pImpulse[0];
                } else if (nReason == 2) pBike->nSpeed += pImpulse[0];
            }
        } else pBike->nVerticalSpeed += 0x150;
        if (nReason) {
            if (pBike->pCollider->nLane < pBike->nLane)
                pBike->nLane += (pBike->nHalfWidth + pBike->pCollider->nHalfWidth) / 16 * pBike->nElapsed;
            else pBike->nLane -= (pBike->nHalfWidth + pBike->pCollider->nHalfWidth) / 16 * pBike->nElapsed;
        }
roll:
        if (!bThrown && nReference != pBike->nLateralSpeed) {
            nReference = pBike->nLateralSpeed - nReference;
            nRoll = pBike->nSteerLean + pBike->nImpactRoll * nReference * 2 / 256;
            pBike->nSteerLean = nRoll;
#if defined(_WIN64)
            nLimit = pBike->nLeanLimit;
#else
            nLimit = *(int *)((int)pBike + FIELD_OFFSET(struct Racer, nLeanLimit));
#endif
            if (nLimit < nRoll) {
                pBike->nSteerLean = nLimit;
            } else {
                nLimit = -nLimit;
                if (nLimit > nRoll) pBike->nSteerLean = nLimit;
            }
        }
    }
clamp:
    if (pBike->nVerticalSpeed > 0x600) pBike->nVerticalSpeed = 0x600;
    pImpulse[1] = 0;
    pImpulse[2] = 0;
    pImpulse[0] = 0;
    pBike->bContactSides = 0;
    if (pBike->nSpeed > 30000) pBike->nSpeed = 30000;
    if (pBike->nSpeed < -1000) pBike->nSpeed = -1000;
    if (pBike->nVerticalSpeed > 10000) pBike->nVerticalSpeed = 10000;
    if (pBike->nVerticalSpeed < -10000) pBike->nVerticalSpeed = -10000;
    if (!pBike->nMountState) UpdateRacerFinishDistance(pBike->pRider);
}

// ApplyRiderHealthDamage @ 0x004050c0 -- __fastcall(ECX = bike, EDX = damage), remaining rider health in EAX.
// FUNCTION: ROADRASH 0x004050c0
int __fastcall ApplyRiderHealthDamage(struct Racer *pBike, int nDamage)
{
    int nKind = pBike->nRacerKind;
    struct Rider *pRider = pBike->pRider;
    struct RiderStats *pStats;
    int nMinimum;

    if (nKind != -1 &&
        ((nKind != 1 && (!g_pCopRacer || pBike != g_pCopRacer)) ||
         ((nKind == 1 || (g_pCopRacer && pBike == g_pCopRacer)) &&
          (BYTE)g_abNetworkRacerOwner[pBike->bSlot] == (BYTE)g_pPlayerRacer->bSlot) ||
         g_abNetworkRacerOwner[pBike->bSlot] == -1)) {
        pRider->pStats->nHealthCap -= nDamage * 4;
        pStats = pRider->pStats;
        nMinimum = pStats->nHealthMax / 2;
        if (pStats->nHealthCap < nMinimum) pStats->nHealthCap = nMinimum;
        pRider->pStats->nHealth -= nDamage * 64;
        if (pRider->pStats->nHealth <= 0)
            pRider->pStats->nHealth = 0;
        if (!pBike->nRacerKind ||
            ((pBike->nRacerKind == 1 || (g_pCopRacer && pBike == g_pCopRacer)) &&
             (BYTE)g_abNetworkRacerOwner[pBike->bSlot] == (BYTE)g_pPlayerRacer->bSlot)) {
            SendRacerDamage(pBike);
        }
        return pRider->pStats->nHealth;
    }
    return pRider->pStats->nHealth;
}

// ApplyBikeHealthDamage @ 0x004051e0 -- __fastcall(ECX = bike, EDX = damage), remaining health in EAX.
// FUNCTION: ROADRASH 0x004051e0
int __fastcall ApplyBikeHealthDamage(struct Racer *pBike, int nDamage)
{
    int nKind = pBike->nRacerKind;
    int nBikeHealth;

    if (nKind != -1 &&
        ((nKind != 1 && (!g_pCopRacer || g_pCopRacer != pBike)) ||
         ((nKind == 1 || (g_pCopRacer && g_pCopRacer == pBike)) &&
          (BYTE)g_abNetworkRacerOwner[pBike->bSlot] == (BYTE)g_pPlayerRacer->bSlot) ||
         g_abNetworkRacerOwner[pBike->bSlot] == -1)) {
        nBikeHealth = pBike->nBikeHealth - nDamage;
        pBike->nBikeHealth = nBikeHealth;
        if (nBikeHealth <= 0) pBike->nBikeHealth = 0;
        if (!nKind || ((nKind == 1 || (g_pCopRacer && g_pCopRacer == pBike)) &&
                      (BYTE)g_abNetworkRacerOwner[pBike->bSlot] == (BYTE)g_pPlayerRacer->bSlot)) {
            SendRacerDamage(pBike);
        }
        return pBike->nBikeHealth;
    }
    return pBike->nBikeHealth;
}

// ApplyBikeImpact @ 0x004052c0 -- __fastcall(ECX = bike, EDX = rider health damage), stack = bike health
// damage and reason; AL = dismounted.
// FUNCTION: ROADRASH 0x004052c0
char __fastcall ApplyBikeImpact(struct Racer *pBike, int nHealthDamage, int nBikeDamage, int nReason)
{
    int nHealth;
    int anImpulses[6];
    struct Rider *pRider = pBike->pRider;
    int nRoll, nLimit;

    switch (nReason) {
    case IMPACT_NONE: nBikeDamage = nHealthDamage = 0; break;
    case 1:
    case IMPACT_COMBAT:
    case IMPACT_KNOCKBACK: break;
    case IMPACT_HARD:
        nHealthDamage = (nHealthDamage * 7) / 4;
        nBikeDamage = (nBikeDamage * 7) / 4;
        break;
    case IMPACT_RAIL:
        nHealthDamage /= 8;
        nBikeDamage /= 8;
        break;
    default: nBikeDamage = nHealthDamage = 0;
    }
    nHealth = ApplyRiderHealthDamage(pBike, nHealthDamage);
    if (!ApplyBikeHealthDamage(pBike, nBikeDamage) || !nHealth) {
        if (nReason == IMPACT_COMBAT) {
            anImpulses[3] = -80;
            anImpulses[4] = 0;
            anImpulses[5] = 0;
            anImpulses[1] = 0;
            anImpulses[2] = 0;
            anImpulses[0] = 0;
        } else {
            anImpulses[5] = 0x700;
            anImpulses[3] = -0x100;
            anImpulses[2] = 0x400;
            anImpulses[4] = 0;
            anImpulses[1] = 0;
            anImpulses[0] = 0;
        }
        ThrowRiderFromBike(pBike, anImpulses + 3, anImpulses, nReason);
    }
    if (nReason == IMPACT_COMBAT && !pBike->nMountState) {
        SetRacerAnimation((AnimChannel *)&pRider->dwAnimCans, IMPACT_ANIM_HIT);
    } else if (nReason == IMPACT_KNOCKBACK) {
        pBike->nImpulseLateral *= nHealthDamage;
    }
    if (pBike->nImpulseLateral && !pBike->nMountState) {
        nRoll = pBike->nSteerLean + (pBike->nImpactRoll * pBike->nImpulseLateral) / 256;
        nLimit = pBike->nLeanLimit;
        pBike->nSteerLean = nRoll;
        if (nLimit < nRoll) {
            pBike->nSteerLean = nLimit;
        } else {
            nLimit = -nLimit;
            if (nLimit > nRoll) pBike->nSteerLean = nLimit;
        }
    }
    return pBike->nMountState != 0;
}
