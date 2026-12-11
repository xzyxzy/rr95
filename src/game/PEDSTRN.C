#if defined(_WIN64)
#include "../compat/entity_template_native.h"
#include "../compat/scene_art_native.h"
#endif
#include "../compat/native_120hz_bridge.h"
#include "../compat/draw_distance_bridge.h"
#include "TRAFFICVIEW.H"
#include "HAZARDANIM.H"
#include "RACERFLOW.H"
#include "RACERCONTROL.H"
#include "CAMERAFRAME.H"
#include "OBJPOOL.H"
#include "TRAFFICCONTROL.H"
#include "RACEMOVE.H"

extern ObjList *g_pHazardActorPool;
int GetRandomInt(void);
char __fastcall IsAttackAnimPlaying(struct Racer *pBike);
void __fastcall QueueAudioEvent(DWORD dwType, const DWORD *pPosition, const DWORD *pVelocity);
extern DWORD g_dwNextHazardActorNum;
// TRAFFICVIEW.H brings RENDERREC.H in first, so the last two are declared here.
struct EntityTemplate;
struct Entity *__fastcall CreateEntity(ObjList *pPool, struct EntityTemplate *pTemplate, int nLane, int nOffset, struct RoadTile *pOwner);
struct RoadTile *__fastcall StepTileByDistance(struct RoadTile *pTile, int nDistance);
void __fastcall UpdateHazardActor(struct HazardActor *pActor);
struct Entity *__fastcall FindEntityOfKindInLane(struct Entity *pEntity, char bLane, DWORD dwDirection, DWORD dwMask, int nRange);

// CreateHazardActorPool @ 0x00440640 -- no arguments; a pool of fifteen hazard actors.
// FUNCTION: ROADRASH 0x00440640
void CreateHazardActorPool(void)
{
    g_pHazardActorPool = CreateObjectPool(sizeof(struct HazardActor), 15, 0);
}

// ReleaseHazardActorPool @ 0x00440660 -- no arguments, declared __cdecl.
// Destroys the pool when present and clears the pointer inside that guard.
// FUNCTION: ROADRASH 0x00440660
void ReleaseHazardActorPool(void)
{
    if (g_pHazardActorPool) {
        DestroyObjectPool(g_pHazardActorPool);
        g_pHazardActorPool = 0;
    }
}

// DrawHazardActor @ 0x00440680 -- __fastcall(ECX = hazard actor, EDX = tile view).
// Both MAF leaves must still be resident even after initialization; the actor's vertical bias is added before emission.
// FUNCTION: ROADRASH 0x00440680
void __fastcall DrawHazardActor(struct HazardActor *pActorArg, void *pView)
{
    struct HazardActor *pActor = pActorArg;
    BYTE bResident;
#if defined(_WIN64)
    rr95_hazard_art_current(pActor);
#endif
    if (rr95_draw_far_actor(pActorArg, pView) || !rr95_native120_hazard_ready(pActorArg)) return;

    if (GetMafLeaf(pActor->dwArt, MAF_TABLE_HAZARD, HAZARD_LEAF_ANIM) &&
        GetMafLeaf(pActor->dwArt, MAF_TABLE_HAZARD, HAZARD_LEAF_CANS)) bResident = 1;
    else bResident = 0;
    if (!pActor->bAnimReady) { if (rr95_native120_active()) return;
        if (!bResident) return;
        InitializeHazardActorAnims(pActorArg);
    }
    if (bResident && pActor->bAnimReady) {
#if defined(_WIN64)
        rr95_hazard_draw_snapshot(pActor);
#endif
        SelectRacerAnimFrame((struct Entity *)pActor, pView);
        if (pActor->pSpriteShape) {
            EmitTrackSpriteQuad(pView, (struct SpriteState *)&pActor->pSpriteShape, SPRITE_SCALE_DEFAULT,
                                pActor->nDrawLane / 256, (pActor->nDrawRise >> 8) + pActor->nDrawHeight, pActor->nDrawZ, 1);
        }
    }
}

// ByteSwap32 @ 0x00440730 -- __fastcall(ECX = packed dword), reversed bytes in EAX.
// FUNCTION: ROADRASH 0x00440730
DWORD __fastcall ByteSwap32(DWORD dwValue)
{
    BYTE *pBytes = (BYTE *)&dwValue;
    BYTE bByte;

    bByte = pBytes[0];
    pBytes[0] = pBytes[3];
    pBytes[3] = bByte;
    bByte = pBytes[1];
    pBytes[1] = pBytes[2];
    pBytes[2] = bByte;
    return dwValue;
}

// HandleHazardActorImpact @ 0x00440760 -- __fastcall(ECX = hazard actor), collision-template callback.
// Only event word zero is initialized in retail; its two other position words are unspecified stack contents.
// FUNCTION: ROADRASH 0x00440760
void __fastcall HandleHazardActorImpact(struct HazardActor *pActorArg)
{
    // UpdateHazardActor, below, repeats these states and slots: one shared definition moves it.
    enum {
        HAZARD_DOWN = 2, HAZARD_GESTURE = 3, HAZARD_FALL_TIMER = 25,
        HAZARD_STAND_ANIM = 1, HAZARD_SHAKE_ANIM = 2, HAZARD_FALL_ANIM = 3,
        HAZARD_ATTACK_ANIM = 4, HAZARD_RUN_ANIM = 5, HAZARD_SOUND_EVENT = 22
    };
    struct HazardActor *pActor = pActorArg;
    AnimChannel *pChannel;
    struct Entity *pCollider;
    struct HazardVoiceCue *pCue;
    DWORD aEvent[5];
    int nDistance, nSpeed;

#if defined(_WIN64)
    if (!rr95_hazard_art_current(pActor) || !pActor->bAnimReady) return;
#else
    if (!pActor->bAnimReady) return;
#endif
    if (pActor->nState != HAZARD_DOWN) {
        if ((((struct Entity *)pActor->pCollider)->dwKind == ENTITY_KIND_BIKE &&
             IsAttackAnimPlaying((struct Racer *)pActor->pCollider)) ||
            (abs(((struct Entity *)pActor->pCollider)->nSpeed) > 1000 &&
             (((struct Entity *)pActor->pCollider)->dwKind != ENTITY_KIND_RIDER ||
              ((struct Rider *)pActor->pCollider)->pBike->nMountState != BIKE_FALLEN))) {
            nDistance = pActor->nZ - g_nCameraZ;
            if (nDistance >= 0 && nDistance <= 0x400 &&
                g_dwFrameCounter - pActor->dwVoiceFrame > HAZARD_VOICE_COOLDOWN) {
                pCue = GetMafLeaf(pActor->dwArt, MAF_TABLE_HAZARD, HAZARD_LEAF_FALL_CUE);
                if (pCue) {
                    aEvent[0] = ByteSwap32(pCue->dwVoiceId);
                    pActor->dwVoiceFrame = g_dwFrameCounter;
                    QueueAudioEvent(HAZARD_SOUND_EVENT, aEvent, 0);
                }
            }
            pChannel = (AnimChannel *)&pActor->dwAnimCans;
            pActor->nState = HAZARD_DOWN;
            SetRiderAnimSequence(pChannel, HAZARD_FALL_ANIM);
            SetRiderAnimNext(pChannel, ANIM_SEQ_NONE);
            pActor->nRollDrag = HAZARD_FALL_TIMER;
            ApplyEntityHeadingAndSpeed((struct Entity *)pActor, 0, 20000, 0);
        } else {
            pActor->nState = HAZARD_GESTURE;
            pChannel = (AnimChannel *)&pActor->dwAnimCans;
            if (pActor->apSequences[HAZARD_SHAKE_ANIM]) SetRiderAnimSequence(pChannel, HAZARD_SHAKE_ANIM);
            if (!pActor->apSequences[HAZARD_ATTACK_ANIM] ||
                (pActor->apSequences[HAZARD_RUN_ANIM] && !(GetRandomInt() & 7))) {
                if (pActor->apSequences[HAZARD_RUN_ANIM]) SetRiderAnimNext(pChannel, HAZARD_RUN_ANIM);
                else SetRiderAnimNext(pChannel, HAZARD_STAND_ANIM);
            } else {
                SetRiderAnimNext(pChannel, HAZARD_ATTACK_ANIM);
                if (g_dwFrameCounter - pActor->dwVoiceFrame > HAZARD_VOICE_COOLDOWN) {
                    pCue = GetMafLeaf(pActor->dwArt, MAF_TABLE_HAZARD, HAZARD_LEAF_GESTURE_CUE);
                    if (pCue) {
                        aEvent[0] = ByteSwap32(pCue->dwVoiceId);
                        pActor->dwVoiceFrame = g_dwFrameCounter;
                        QueueAudioEvent(HAZARD_SOUND_EVENT, aEvent, 0);
                    }
                }
            }
        }
    }
    pCollider = (struct Entity *)pActor->pCollider;
    nSpeed = pCollider->nSpeed;
    if (pActor->nState != HAZARD_DOWN) {
        pActor->nSpeed = nSpeed / 16;
        if (pActor->nSpeed < 0) pActor->nSpeed = 0;
        pActor->nTravelHeading = ((nSpeed > 0) - 1) & 0x7f;
    }
}

// MoveHazardActor @ 0x00440990 -- __fastcall(ECX = entity), g_adwHazardActorTemplate's move callback; keeps motion within 511 of its anchor.
// FUNCTION: ROADRASH 0x00440990
void __fastcall MoveHazardActor(struct HazardActor *pEntity)
{
    int nDistance, nCorrection;

    UpdatePassiveEntityMotion((struct Entity *)pEntity);
    nDistance = pEntity->nAnchorZ - pEntity->nZ;
    if (abs(nDistance) >= 512) {
        nCorrection = nDistance + 511;
        if (nDistance >= 0) nCorrection = nDistance - 511;
        MoveRacerForward((struct Entity *)pEntity, nCorrection, 1);
        pEntity->nSpeed = 0;
    }
}

// The 0x68-byte EntityTemplate (OBJSCHED.C) that SpawnHazardActor passes CreateEntity for each 0x468-byte HazardActor.
// GLOBAL: ROADRASH 0x0046dde0
#if defined(_WIN64)
EntityTemplate g_adwHazardActorTemplate[1] = {
#else
DWORD g_adwHazardActorTemplate[26] = {
#endif
    3, 0x20, 0x3c,                           // 0x00
#if defined(_WIN64)
    (RR95EntityDraw)DrawHazardActor,                  // 0x0c
    (RR95EntityUpdate)UpdateHazardActor,                // 0x10
    (RR95EntityUpdate)MoveHazardActor,                  // 0x14
#else
    (DWORD)DrawHazardActor,                  // 0x0c
    (DWORD)UpdateHazardActor,                // 0x10
    (DWORD)MoveHazardActor,                  // 0x14
#endif
    0, 0, 0, 0, 5, 37, (DWORD)-512, 256, 74,      // 0x18..0x3b
    1, 192, 4096, 16, 7680, 192, 100,        // 0x3c..0x57
#if defined(_WIN64)
    (RR95EntityUpdate)HandleHazardActorImpact,          // 0x58
#else
    (DWORD)HandleHazardActorImpact,          // 0x58
#endif
    0, 0, 0                                 // 0x5c..0x67
};

// SpawnHazardActor @ 0x004409e0 -- __fastcall(ECX = kind, EDX = sprite), lane/offset/tile on stack.
// Kinds below 11 create roadside actors. Cop triggers consume the announcement
// random draw before the independent track-distance draw, including existing-cop cases.
// FUNCTION: ROADRASH 0x004409e0
void __fastcall SpawnHazardActor(int nKind, int nSprite, int nLane, int nOffset, struct RoadTile *pTile)
{
    struct HazardActor *pActor;
    BYTE *pSpawn;
    AnimChannel *pChannel;
    int nPlayerPosition = g_pPlayerRacer ? g_pPlayerRacer->pRider->nZ : 0;
    int nAnnouncement;

    if (nKind >= 11) {
        if (g_pPlayerRacer) {
            nAnnouncement = (GetRandomInt() % 0x81 + 0x200) * 16;
            pSpawn = (BYTE *)StepTileByDistance((struct RoadTile *)g_pPlayerRacer->pTile, (GetRandomInt() % 0x81 + 0x200) * 16);
            SpawnCopRacer(pSpawn, nAnnouncement);
        }
        return;
    }
    pActor = (struct HazardActor *)(CreateEntity(g_pHazardActorPool, (struct EntityTemplate *)g_adwHazardActorTemplate, nLane, nOffset, pTile));
    if (!pActor) return;
    memcpy(&pActor->nAnchorZ, &pActor->nZ, ENTITY_POSITION_BYTES);
    pActor->dwArt = nSprite;
    pActor->nKind = nKind;
    pActor->nDirection = nLane > 0 ? 3 : 1;
    pActor->nActorHeading = 0;
    pActor->nWalkSpeed = 0;
    pActor->bUnusedJustSpawned = 1;
    pActor->dwVoiceFrame = 0;
    pActor->nTriggerZ = nPlayerPosition + GetRandomInt() % 0x4fb1;
    pActor->nState = 0;
    pActor->bAnimReady = 0;
    pActor->wId = (WORD)g_dwNextHazardActorNum;
    ++g_dwNextHazardActorNum;
    pActor->apSequences[0] = 0;
    pActor->apSequences[1] = 0;
    pActor->apSequences[2] = 0;
    pActor->apSequences[3] = 0;
    pActor->apSequences[4] = 0;
    pActor->apSequences[5] = 0;
    pActor->apSequences[6] = 0;
    pChannel = (AnimChannel *)&pActor->dwAnimCans;
    pChannel->chunks.pCans = 0;
    pChannel->chunks.pAnim = 0;
    pChannel->ppSequences = (AnimFrame **)pActor->apSequences;
    pChannel->pFrame = 0;
    // Retail stores both 0xff markers as a signed char.
    *(char *)&pChannel->bSeq = -1;
    pChannel->bFrame = 0;
    *(char *)&pChannel->bNextSeq = -1;
    pChannel->dwDeadline = 0;
    pChannel->bLoops = 0;
}

// Two ids per frame, one run per apSequences slot in order: walk (6 frames), stand (1), shake (2),
// fall (6), attack (2), run (6) and flag (6). Where each run after the first starts:
#define HAZARD_IDS_STAND 12
#define HAZARD_IDS_SHAKE 14
#define HAZARD_IDS_FALL 18
#define HAZARD_IDS_ATTACK 30
#define HAZARD_IDS_RUN 34
#define HAZARD_IDS_FLAG 46

// The apSequences slot of the standing frame, as HandleHazardActorImpact and UpdateHazardActor
// also name it in their local enums.
#define HAZARD_STAND_ANIM 1
// A frame array's length in AnimFrame records.
#define FRAME_COUNT(abFrames) ((int)(sizeof (abFrames) / sizeof(AnimFrame)))

// InitializeHazardActorAnims @ 0x00440b80 -- __fastcall(ECX = 0x468-byte hazard actor).
// Retail resets/ticks the channel both before and after resolving the seven tables; missing tables stay null.
// FUNCTION: ROADRASH 0x00440b80
void __fastcall InitializeHazardActorAnims(struct HazardActor *pActor)
{
    AnimChunkPair chunks;
    AnimFrame ***pppSequences;
    AnimFrame **ppFrame;
    AnimChannel *pChannel;

    if (pActor->bAnimReady) return;
    chunks.pAnim = GetMafLeaf(pActor->dwArt, MAF_TABLE_HAZARD, HAZARD_LEAF_ANIM);
    chunks.pCans = GetMafLeaf(pActor->dwArt, MAF_TABLE_HAZARD, HAZARD_LEAF_CANS);
    if (!chunks.pCans || !chunks.pAnim) return;
    pppSequences = (AnimFrame ***)&pActor->ppAnimSequences;
    pChannel = (AnimChannel *)&pActor->dwAnimCans;
    pChannel->chunks = chunks;
    *pppSequences = (AnimFrame **)pActor->apSequences;
    SetRiderAnimSequence(pChannel, HAZARD_STAND_ANIM);
    SetRiderAnimNext(pChannel, ANIM_SEQ_NONE);
    ppFrame = &pChannel->pFrame;
    *ppFrame = 0;
    TickAnimSequenceState(pChannel);
    if (!BuildAnimTableFromIdList(&chunks, g_aHazardActorAnimIds,
                                  (AnimFrame *)pActor->abWalkFrames, FRAME_COUNT(pActor->abWalkFrames)))
        pActor->apSequences[0] = 0;
    else pActor->apSequences[0] = pActor->abWalkFrames;
    if (!BuildAnimTableFromIdList(&chunks, g_aHazardActorAnimIds + HAZARD_IDS_STAND,
                                  (AnimFrame *)pActor->abStandFrames, FRAME_COUNT(pActor->abStandFrames)))
        pActor->apSequences[1] = 0;
    else pActor->apSequences[1] = pActor->abStandFrames;
    if (!BuildAnimTableFromIdList(&chunks, g_aHazardActorAnimIds + HAZARD_IDS_SHAKE,
                                  (AnimFrame *)pActor->abShakeFrames, FRAME_COUNT(pActor->abShakeFrames)))
        pActor->apSequences[2] = 0;
    else pActor->apSequences[2] = pActor->abShakeFrames;
    if (!BuildAnimTableFromIdList(&chunks, g_aHazardActorAnimIds + HAZARD_IDS_FALL,
                                  (AnimFrame *)pActor->abFallFrames, FRAME_COUNT(pActor->abFallFrames)))
        pActor->apSequences[3] = 0;
    else pActor->apSequences[3] = pActor->abFallFrames;
    if (!BuildAnimTableFromIdList(&chunks, g_aHazardActorAnimIds + HAZARD_IDS_ATTACK,
                                  (AnimFrame *)pActor->abAttackFrames, FRAME_COUNT(pActor->abAttackFrames)))
        pActor->apSequences[4] = 0;
    else pActor->apSequences[4] = pActor->abAttackFrames;
    if (!BuildAnimTableFromIdList(&chunks, g_aHazardActorAnimIds + HAZARD_IDS_RUN,
                                  (AnimFrame *)pActor->abRunFrames, FRAME_COUNT(pActor->abRunFrames)))
        pActor->apSequences[5] = 0;
    else pActor->apSequences[5] = pActor->abRunFrames;
    if (!BuildAnimTableFromIdList(&chunks, g_aHazardActorAnimIds + HAZARD_IDS_FLAG,
                                  (AnimFrame *)pActor->abFlagFrames, FRAME_COUNT(pActor->abFlagFrames)))
        pActor->apSequences[6] = 0;
    else pActor->apSequences[6] = pActor->abFlagFrames;
    pChannel->chunks = *(AnimChunkPair *)&chunks;
    *pppSequences = (AnimFrame **)pActor->apSequences;
    SetRiderAnimSequence(pChannel, HAZARD_STAND_ANIM);
    SetRiderAnimNext(pChannel, ANIM_SEQ_NONE);
    *ppFrame = 0;
    TickAnimSequenceState(pChannel);
    pActor->bAnimReady = 1;
}
#undef HAZARD_STAND_ANIM

// InitializeHazardActorAnims, above, builds its frame tables from these ids, two per frame.
// GLOBAL: ROADRASH 0x0046de48
int g_aHazardActorAnimIds[58] = {
    -0x4d6f7631, 0, 0x4d6f7632, 0, 0x4d6f7633, 0, 0x4d6f7634, 0, 0x4d6f7635, 0, 0x4d6f7636, 0x100,
    0x53746e64, 0x100,
    -0x53686b31, 0, 0x53686b32, 0x200,
    -0x46616c31, 0, 0x46616c32, 0, 0x46616c33, 0, 0x46616c34, 0, 0x46616c35, 0, 0x46616c36, 0x5100,
    -0x41746b31, 0, 0x41746b32, 0x200,
    -0x46737431, 0, 0x46737432, 0, 0x46737433, 0, 0x46737434, 0, 0x46737435, 0, 0x46737436, 0x100,
    -0x466c6731, 0, 0x466c6732, 0, 0x466c6733, 0, 0x466c6734, 0, 0x466c6735, 0, 0x466c6736, 0x100
};

#include "GAMEEVENT.H"

char __fastcall CheckHazardActorCrossedRoad(struct HazardActor *pActor);
char __fastcall CanHazardActorEnterLane(struct HazardActor *pActor, int nFootprint, int nLaneDelta);

#if defined(_WIN64)
STATIC_ASSERT(sizeof(struct HazardActor) == 0x580, HazardActorSize);
#else
STATIC_ASSERT(sizeof(struct HazardActor) == 0x468, HazardActorSize);
#endif

// GLOBAL: ROADRASH 0x0046df30
int g_anHazardActorHeadings[4] = {0, ANGLE_FULL_TURN / 4, -ANGLE_HALF_TURN, -(ANGLE_FULL_TURN / 4)};

// nWalkSpeed with the walk sequence and with the run sequence.
#define HAZARD_WALK_SPEED 4
#define HAZARD_RUN_SPEED 8

// UpdateHazardActor @ 0x00440dd0 -- __fastcall(ECX = 0x468-byte hazard actor).
// Lead positions are signed integers; down actors still validate and tick resident animation.
// FUNCTION: ROADRASH 0x00440dd0
void __fastcall UpdateHazardActor(struct HazardActor *pActorArg)
{
    // HandleHazardActorImpact, above, repeats some of these: one shared definition moves this function.
    enum {
        HAZARD_WAIT = 0, HAZARD_CROSS = 1, HAZARD_DOWN = 2, HAZARD_GESTURE = 3,
        HAZARD_ATTACK = 4, HAZARD_RUN = 5, HAZARD_WAVE = 7,
        HAZARD_KIND_FIXED_HEADING = 4, HAZARD_KIND_WIDE = 5,
        HAZARD_KIND_MEDIUM = 6, HAZARD_KIND_NARROW = 7, HAZARD_KIND_FLAG = 10,
        HAZARD_WALK_ANIM = 0, HAZARD_STAND_ANIM = 1, HAZARD_SHAKE_ANIM = 2,
        HAZARD_ATTACK_ANIM = 4, HAZARD_RUN_ANIM = 5, HAZARD_FLAG_ANIM = 6,
        HAZARD_CROSSING_PHASE = 2, HAZARD_SOUND_EVENT = 22, HAZARD_ANIM_TAG = ANIM_TAG_RRAN
    };
    BYTE bFootprint;
    AnimChannel *pChannel;
    int nLeadingZ;
    int nPhase;
    char bAtLight;
    DWORD aEvent[5];
    struct HazardVoiceCue *pCue;
    struct HazardActor *pActor = pActorArg;

    pChannel = (AnimChannel *)&pActor->dwAnimCans;
#if defined(_WIN64)
    rr95_hazard_art_current(pActor);
#endif
    if (g_pPlayerRacer) nLeadingZ = g_pPlayerRacer->pRider->nZ;
    else nLeadingZ = 0;
    bFootprint = 0;
    nPhase = GetNearbyTrafficLightPhase((struct Entity *)pActor);
    bAtLight = nPhase != -1;
    pActor->nWalkSpeed = 0;
    if (g_bHasJoinedNetwork | g_bIsNetworkHost) {
        struct Racer *pRemote;
        int nRange;

        nRange = pActor->nZ - pActor->nTriggerZ;
        // Retail shares this scratch word with the footprint argument and the later sound-event payload.
        aEvent[0] = 0;
        pRemote = (struct Racer *)FindEntityOfKindAheadOrBehind((struct Entity *)pActor, ENTITY_KIND_BIKE, 0, nRange);
        if (pRemote && pRemote->nRacerKind) aEvent[0] = (DWORD)pRemote->nZ;
        if (nLeadingZ < (int)aEvent[0]) nLeadingZ = (int)aEvent[0];
    }
    if (pActor->nState != HAZARD_DOWN) {
        pActor->nActorHeading = g_anHazardActorHeadings[pActor->nDirection];
        switch (pActor->nKind) {
        case HAZARD_KIND_FIXED_HEADING:
            pActor->nActorHeading = -(ANGLE_HALF_TURN - 0x800);
            break;
        case HAZARD_KIND_WIDE:
            bFootprint = 0x7f;
        case HAZARD_KIND_MEDIUM:
            bFootprint += 0x7f;
        case HAZARD_KIND_NARROW:
            ++bFootprint;
            if (pActor->nState == HAZARD_WAIT) {
                pActor->bLane = GetEntityLaneIndex((struct Entity *)pActor, 0);
                if ((!pActor->apSequences[HAZARD_WALK_ANIM] && !pActor->apSequences[HAZARD_RUN_ANIM] &&
                     pActor->bAnimReady) || pActor->nTriggerZ >= nLeadingZ) break;
                if (!(GetRandomInt() & 1) && !(g_bHasJoinedNetwork | g_bIsNetworkHost)) break;
                if ((bAtLight && nPhase == HAZARD_CROSSING_PHASE) ||
                    (!bAtLight && CanHazardActorEnterLane(pActor, aEvent[0] = bFootprint, 0) &&
                     CanHazardActorEnterLane(pActor, aEvent[0],
                         pActor->nDirection == TRAFFIC_DIRECTION_POSITIVE ? 1 : -1))) {
                    pActor->nState = HAZARD_CROSS;
                    pActor->nWalkSpeed = pActor->apSequences[HAZARD_WALK_ANIM] ? HAZARD_WALK_SPEED : HAZARD_RUN_SPEED;
                    if (pActor->bAnimReady) {
                        SetRiderAnimSequence(pChannel,
                            (char)(pActor->apSequences[HAZARD_WALK_ANIM] ? HAZARD_WALK_ANIM : HAZARD_RUN_ANIM));
                    } else SetRiderAnimSequence(pChannel, HAZARD_WALK_ANIM);
                }
            } else if (pActor->nState == HAZARD_CROSS) {
                if (pActor->apSequences[HAZARD_WALK_ANIM]) {
                    SetRiderAnimNext(pChannel, HAZARD_WALK_ANIM);
                    pActor->nWalkSpeed = HAZARD_WALK_SPEED;
                } else if (pActor->apSequences[HAZARD_RUN_ANIM]) {
                    SetRiderAnimNext(pChannel, HAZARD_RUN_ANIM);
                    pActor->nWalkSpeed = HAZARD_RUN_SPEED;
                } else if (!pActor->bAnimReady) {
                    pActor->nWalkSpeed = HAZARD_WALK_SPEED;
                } else {
                    SetRiderAnimNext(pChannel, HAZARD_STAND_ANIM);
                    pActor->nWalkSpeed = 0;
                }
                if (bAtLight || GetEntityLaneIndex((struct Entity *)pActor, 0) == (char)(BYTE)pActor->bLane) {
                    if (!(GetRandomInt() & 3) || CanHazardActorEnterLane(pActor, (bFootprint >> 2) + 0x10, 0)) {
                        if (CheckHazardActorCrossedRoad(pActor)) {
                            pActor->nState = HAZARD_WAIT;
                            SetRiderAnimNext(pChannel, HAZARD_STAND_ANIM);
                            pActor->nWalkSpeed = 0;
                            pActor->nTriggerZ = nLeadingZ + 0xa0;
                            pActor->nDirection = ((signed char)*(BYTE *)&pActor->nDirection + 2) & 3;
                        } else if (bAtLight && nPhase != HAZARD_CROSSING_PHASE &&
                                   pActor->apSequences[HAZARD_RUN_ANIM]) {
                            SetRiderAnimNext(pChannel, HAZARD_RUN_ANIM);
                        }
                    } else {
                        pActor->nState = HAZARD_GESTURE;
                        if (pActor->apSequences[HAZARD_SHAKE_ANIM]) SetRiderAnimSequence(pChannel, HAZARD_SHAKE_ANIM);
                        if (!pActor->apSequences[HAZARD_ATTACK_ANIM] ||
                            (pActor->apSequences[HAZARD_RUN_ANIM] && !(GetRandomInt() & 7))) {
                            if (pActor->apSequences[HAZARD_RUN_ANIM]) SetRiderAnimNext(pChannel, HAZARD_RUN_ANIM);
                        } else {
                            if (g_dwFrameCounter - pActor->dwVoiceFrame > HAZARD_VOICE_COOLDOWN) {
                                pCue = GetMafLeaf(pActor->dwArt, MAF_TABLE_HAZARD, HAZARD_LEAF_GESTURE_CUE);
                                if (pCue) {
                                    aEvent[0] = ByteSwap32(pCue->dwVoiceId);
                                    pActor->dwVoiceFrame = g_dwFrameCounter;
                                    QueueAudioEvent(HAZARD_SOUND_EVENT, aEvent, 0);
                                }
                            }
                            SetRiderAnimNext(pChannel, HAZARD_ATTACK_ANIM);
                        }
                    }
                } else {
                    pActor->bLane = GetEntityLaneIndex((struct Entity *)pActor, 0);
                    if (!CanHazardActorEnterLane(pActor, bFootprint, 0)) {
                        pActor->nState = HAZARD_WAIT;
                        SetRiderAnimSequence(pChannel, HAZARD_STAND_ANIM);
                        SetRiderAnimNext(pChannel, ANIM_SEQ_NONE);
                        pActor->nWalkSpeed = 0;
                    }
                }
            } else if (pActor->nState == HAZARD_GESTURE) {
                if (pChannel->bSeq == HAZARD_SHAKE_ANIM) break;
                if (pChannel->bSeq == HAZARD_ATTACK_ANIM) {
                    pActor->nState = HAZARD_ATTACK;
                    if (pActor->apSequences[HAZARD_WALK_ANIM]) SetRiderAnimNext(pChannel, HAZARD_WALK_ANIM);
                    else if (pActor->apSequences[HAZARD_RUN_ANIM]) SetRiderAnimNext(pChannel, HAZARD_RUN_ANIM);
                    else SetRiderAnimNext(pChannel, HAZARD_STAND_ANIM);
                } else if (pChannel->bSeq == HAZARD_RUN_ANIM) {
                    pActor->nState = HAZARD_RUN;
                    if (pActor->apSequences[HAZARD_WALK_ANIM]) SetRiderAnimNext(pChannel, HAZARD_WALK_ANIM);
                    else if (pActor->apSequences[HAZARD_RUN_ANIM]) SetRiderAnimNext(pChannel, HAZARD_RUN_ANIM);
                    else SetRiderAnimNext(pChannel, HAZARD_STAND_ANIM);
                } else if (pActor->apSequences[HAZARD_WALK_ANIM]) {
                    pActor->nState = HAZARD_CROSS;
                    pActor->nWalkSpeed = HAZARD_WALK_SPEED;
                    SetRiderAnimSequence(pChannel, HAZARD_WALK_ANIM);
                    SetRiderAnimNext(pChannel, ANIM_SEQ_NONE);
                } else if (pActor->apSequences[HAZARD_RUN_ANIM]) {
                    SetRiderAnimNext(pChannel, HAZARD_RUN_ANIM);
                } else {
                    pActor->nState = HAZARD_WAIT;
                    SetRiderAnimSequence(pChannel, HAZARD_STAND_ANIM);
                    SetRiderAnimNext(pChannel, ANIM_SEQ_NONE);
                    pActor->nWalkSpeed = 0;
                }
            } else if (pActor->nState == HAZARD_ATTACK) {
                if (pChannel->bSeq == HAZARD_ATTACK_ANIM) break;
                if (pActor->apSequences[HAZARD_WALK_ANIM]) {
                    pActor->nState = HAZARD_CROSS;
                    pActor->nWalkSpeed = HAZARD_WALK_SPEED;
                    SetRiderAnimSequence(pChannel, HAZARD_WALK_ANIM);
                    SetRiderAnimNext(pChannel, ANIM_SEQ_NONE);
                } else if (pActor->apSequences[HAZARD_RUN_ANIM]) {
                    SetRiderAnimNext(pChannel, HAZARD_RUN_ANIM);
                } else {
                    pActor->nState = HAZARD_WAIT;
                    SetRiderAnimSequence(pChannel, HAZARD_STAND_ANIM);
                    SetRiderAnimNext(pChannel, ANIM_SEQ_NONE);
                    pActor->nWalkSpeed = 0;
                }
            } else if (pActor->nState == HAZARD_RUN) {
                pActor->nWalkSpeed = HAZARD_RUN_SPEED;
                if (CanHazardActorEnterLane(pActor, bFootprint, 0)) {
                    if (pActor->apSequences[HAZARD_WALK_ANIM]) {
                        pActor->nState = HAZARD_CROSS;
                        pActor->nWalkSpeed = HAZARD_WALK_SPEED;
                        SetRiderAnimSequence(pChannel, HAZARD_WALK_ANIM);
                        SetRiderAnimNext(pChannel, ANIM_SEQ_NONE);
                    } else if (pActor->apSequences[HAZARD_RUN_ANIM]) {
                        SetRiderAnimNext(pChannel, HAZARD_RUN_ANIM);
                    } else {
                        pActor->nState = HAZARD_WAIT;
                        SetRiderAnimSequence(pChannel, HAZARD_STAND_ANIM);
                        SetRiderAnimNext(pChannel, ANIM_SEQ_NONE);
                        pActor->nWalkSpeed = 0;
                    }
                }
            }
            break;
        case HAZARD_KIND_FLAG:
            if (pActor->bAnimReady && pActor->nState != HAZARD_WAVE) {
                pActor->nState = HAZARD_WAVE;
                SetRiderAnimSequence(pChannel, HAZARD_FLAG_ANIM);
            }
            break;
        }
        pActor->bUnusedJustSpawned = 0;
        ApplyEntityHeadingAndSpeed((struct Entity *)pActor, pActor->nActorHeading,
            pActor->nWalkSpeed * 100, pActor->nWalkSpeed * 100);
    }
    if (pActor->bAnimReady) {
#if defined(_WIN64)
        if (rr95_hazard_art_current(pActor)) {
#else
        if (*(DWORD *)pChannel->chunks.pAnim == HAZARD_ANIM_TAG) {
#endif
            TickAnimSequenceState(pChannel);
            return;
        }
        pActor->bAnimReady = 0;
        pChannel->pFrame = 0;
        pChannel->chunks.pAnim = 0;
        pChannel->chunks.pCans = 0;
    }
}

// CheckHazardActorCrossedRoad @ 0x004414a0 -- __fastcall(ECX = hazard actor), result in AL.
// Shoulder sums wrap before signed division by two; equality has not crossed.
// FUNCTION: ROADRASH 0x004414a0
char __fastcall CheckHazardActorCrossedRoad(struct HazardActor *pActor)
{
    int *pPosition = &pActor->nZ;
    struct RoadTile *pTile;
    int nMidpoint;

    if (pActor->nDirection == TRAFFIC_DIRECTION_POSITIVE) {
        pTile = (struct RoadTile *)pActor->pTile;
        nMidpoint = (pTile->anRoadEdge[1] + pTile->anOuterEdge[1]) / 2;
        return (nMidpoint << 8) < pPosition[POSITION_LANE];
    }
    pTile = (struct RoadTile *)pActor->pTile;
    nMidpoint = (pTile->anRoadEdge[0] + pTile->anOuterEdge[0]) / 2;
    return (nMidpoint << 8) > pPosition[POSITION_LANE];
}

extern signed char g_bTrafficSpeed;

// CanHazardActorEnterLane @ 0x00441500 -- __fastcall(ECX = actor, EDX = footprint), lane delta on stack; AL result, RET 4.
// Search direction uses the full lane sum before byte narrowing; the footprint scale uses an unsigned shift.
// FUNCTION: ROADRASH 0x00441500
char __fastcall CanHazardActorEnterLane(struct HazardActor *pActor, int nFootprint, int nLaneDelta)
{
    enum { HAZARD_BLOCKERS = 0x14 };
    int nLane, nDirection;
    struct Entity *pBlocker;
    int nSpeed, nClearance, nDistance;

    nLane = GetEntityLaneIndex((struct Entity *)pActor, 0) + nLaneDelta;
    nDirection = ((nLane < 0) - 1) & 2;
    pBlocker = FindEntityOfKindInLane((struct Entity *)pActor, (char)nLane, nDirection, HAZARD_BLOCKERS, -1);
    if (!pBlocker) return 1;

    nSpeed = abs(pBlocker->nVelForward);
    nClearance = (((nSpeed & ~0xff0) >> 4) + ((nSpeed & ~0x1fe) >> 1) +
                  (nSpeed & ~0x7f) * 2) / (g_bTrafficSpeed + 1);
    nClearance *= (DWORD)(nFootprint * 0x191) >> 8;
    nDistance = abs(pActor->nZ - pBlocker->nZ);
    return ((nClearance & ~0xf0) >> 4) <= (nDistance & ~0xf);
}

// GetNearbyTrafficLightPhase @ 0x004415b0 -- __fastcall(ECX = roadside entity), phase or -1 in EAX.
// Ties select the light behind; the 0x1e0 list search and 0x800 final range check are distinct gates.
// FUNCTION: ROADRASH 0x004415b0
int __fastcall GetNearbyTrafficLightPhase(struct Entity *pEntity)
{
    enum { INTERSECTION_FLAGS = 0x18, SEARCH_RANGE = 0x1e0, MAX_DISTANCE = 0x800 };
    int nLane = GetEntityLaneIndex(pEntity, 0);
    int nKind = ((nLane >= 0) - 1) & 2;
    DWORD dwMask;
    struct TrafficLight *pAhead;
    struct TrafficLight *pBehind;
    int nPosition;

    if (((struct RoadTile *)pEntity->pTile)->bEventFlags & INTERSECTION_FLAGS) {
        dwMask = g_aTrafficLightKindFlags[(char)nKind];
        pAhead = (struct TrafficLight *)FindEntityOfKindAheadOrBehind(pEntity, dwMask, 1, SEARCH_RANGE);
        pBehind = (struct TrafficLight *)FindEntityOfKindAheadOrBehind(pEntity, dwMask, 0, SEARCH_RANGE);
        if (pBehind) {
            if (!pAhead) pAhead = pBehind;
            else {
                nPosition = pEntity->nZ;
                if (abs(pBehind->nZ - nPosition) <=
                    abs(pAhead->nZ - nPosition)) pAhead = pBehind;
            }
        }
        if (pAhead && abs(pAhead->nZ - pEntity->nZ) <= MAX_DISTANCE) {
            return pAhead->nPhase;
        }
    }
    return -1;
}
