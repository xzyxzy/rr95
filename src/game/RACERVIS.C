#if defined(_WIN64)
#include "../compat/animation_archive_native.h"
#endif
#include "../compat/opponents_bridge.h"
#include "../compat/upstream_declarations.h"
#include "RACERVIS.H"
#define RR_ANIMLOOK_CLIENT_RECORDS
#include "ANIMLOOK.H"
#include "RACEWIRE.H"
#include "RACERCONTROL.H"
#include <stdlib.h>
#include "SKINBLIT.H"
#include "ANIMIDS.H"

// The two animation sets, the rider's and the cop's, and the slots of each set's sequence table.
#define RACER_ANIM_SETS 2
#define ANIM_SEQUENCE_SLOTS 52
// Past this draw heading a rider's sprite angle is held within RIDER_TILT_MAX.
#define RIDER_TILT_HEADING (14 * ANGLE_BYTE_STEP)
#define RIDER_TILT_MAX (5 * ANGLE_BYTE_STEP)

extern AnimChunkPair g_adwRacerAnimChunks[RACER_ANIM_SETS];
extern AnimChunkPair g_adwRacerShadowChunks[RACER_ANIM_SETS];

extern AnimFrame g_aRiderAnimClubBackhandLeft[3];
extern AnimFrame g_aRiderAnimSta[5];
extern AnimFrame g_aCopAnimHit[2];
extern AnimFrame g_aRiderAnimScL[2];
extern AnimFrame g_aRiderAnimClubLeft[3];
extern AnimFrame g_aRiderAnimBStR[1];
extern AnimFrame g_aRiderAnimClubRight[3];
extern AnimFrame g_aRiderAnimKickLeft[2];
extern AnimFrame g_aRiderAnimRide[1];
extern AnimFrame g_aRiderAnimBSpR[4];
extern AnimFrame g_aRiderAnimClubScR[2];
extern AnimFrame g_aRiderAnimKickRight[2];
extern AnimFrame g_aRiderAnimSml1[1];
extern AnimFrame g_aRiderAnimPunchRight[3];
extern AnimFrame g_aCopAnimClubRight[3];
extern AnimFrame g_aRiderAnimClubBackhandRight[3];
extern AnimFrame g_aRiderAnimArm[2];
extern AnimFrame g_aRiderAnimSml2[1];
extern AnimFrame g_aRiderAnimPunchLeft[3];
extern AnimFrame g_aRiderAnimArmB[1];
extern AnimFrame g_aRiderAnimTuck[1];
extern AnimFrame g_aCopAnimSprk[4];
extern AnimFrame g_aRiderAnimLan[4];
extern AnimFrame g_aRiderAnimRol[8];
extern AnimFrame g_aRiderAnimSprk[4];
extern AnimFrame g_aCopAnimBStL[1];
extern AnimFrame g_aRiderAnimChainBackhandRight[5];
extern AnimFrame g_aRiderAnimChainRight[5];
extern AnimFrame g_aCopAnimBFl[5];
extern AnimFrame g_aRiderAnimSRo[4];
extern AnimFrame g_aRiderAnimMntR[5];
extern AnimFrame g_aRiderAnimFFl[7];
extern AnimFrame g_aRiderAnimScR[2];
extern AnimFrame g_aRiderAnimSSp[4];
extern AnimFrame g_aRiderAnimBFaL[3];
extern AnimFrame g_aRiderAnimChainLeft[5];
extern AnimFrame g_aRiderAnimChainBackhandLeft[5];
extern AnimFrame g_aRiderAnimWhee[1];
extern AnimFrame g_aCopAnimClubLeft[3];
extern AnimFrame g_aCopAnimRide[1];
extern AnimFrame g_aRiderAnimFal[2];
extern AnimFrame g_aRiderAnimHit[2];
extern AnimFrame g_aRiderAnimPunchBackhandRight[3];
extern AnimFrame g_aRiderAnim1Ar[2];
extern AnimFrame g_aCopAnimBFaL[3];
extern AnimFrame g_aRiderAnimPUpR[5];
extern AnimFrame g_aCopAnimFly[5];
extern AnimFrame g_aRiderAnimFly[5];
extern AnimFrame g_aRiderAnimRun[6];
extern AnimFrame g_aRiderAnimClubScL[2];
extern AnimFrame g_aRiderAnimBFl[5];
extern AnimFrame g_aCopAnimStop[1];
extern AnimFrame g_aRiderAnimPunchBackhandLeft[3];
extern AnimFrame g_aRiderAnimStop[1];
extern AnimFrame g_aRiderAnimMntL[5];
extern AnimFrame g_aRiderAnimBStL[1];
extern AnimFrame g_aRiderAnimPUpL[5];
extern AnimFrame g_aRiderAnimBSpL[4];
extern AnimFrame g_aRiderAnimBSp[4];
extern AnimFrame g_aRiderAnimBFaR[3];
extern AnimFrame g_aCopAnimFFl[7];

DWORD *__fastcall LoadTaggedChunk(DWORD dwTag, int nId, DWORD dwFlags);
struct AnimShape;
int __fastcall FixupRelativePointers(DWORD *pChunk);

// LoadRacerAnimations @ 0x00445a60 -- __cdecl, no arguments.
// Loads the rider and cop CANS/ANIM chunks and builds their animation
// sequences. Shadow chunks share each CANS.
// FUNCTION: ROADRASH 0x00445a60
void LoadRacerAnimations(void)
{
#if defined(_WIN64)
    extern void *g_pGlobalRscArchive; if (!rr95_bind_racer_animation_pairs(g_pGlobalRscArchive, g_adwRacerAnimChunks, g_adwRacerShadowChunks)) return;
#else
    signed char bKind;

    for (bKind = 0; bKind < 2; bKind++) {
        int nKind = bKind;
        DWORD *pAnim;

        if (!g_adwRacerAnimChunks[nKind].pCans) {
            g_adwRacerAnimChunks[nKind].pCans = LoadTaggedChunk(ANIM_TAG_CANS, nKind + 1, 8);
            g_adwRacerAnimChunks[nKind].pAnim = LoadTaggedChunk(ANIM_TAG_ANIM, nKind + 1, 8);
            g_adwRacerShadowChunks[nKind].pCans = g_adwRacerAnimChunks[nKind].pCans;
            g_adwRacerShadowChunks[nKind].pAnim = LoadTaggedChunk(ANIM_TAG_ANIM, nKind + 3, 8);
            pAnim = g_adwRacerAnimChunks[nKind].pAnim;
            if (*pAnim == ANIM_TAG_RRAN) FixupDataPointers((struct AnimShape *)pAnim);
            else if (*pAnim == ANIM_TAG_OFSS) FixupRelativePointers(pAnim);
            pAnim = g_adwRacerShadowChunks[nKind].pAnim;
            if (*pAnim == ANIM_TAG_RRAN) FixupDataPointers((struct AnimShape *)pAnim);
            else if (*pAnim == ANIM_TAG_OFSS) FixupRelativePointers(pAnim);
        }
    }
#endif

    BuildAnimTableFromIdList(&g_adwRacerAnimChunks[0], g_aRacerAnimIdsSml1, g_aRiderAnimSml1, 1);
    BuildAnimTableFromIdList(&g_adwRacerAnimChunks[0], g_aRacerAnimIdsSml2, g_aRiderAnimSml2, 1);
    BuildAnimTableFromIdList(&g_adwRacerAnimChunks[0], g_aRacerAnimIdsRide, g_aRiderAnimRide, 1);
    BuildAnimTableFromIdList(&g_adwRacerAnimChunks[0], g_aRacerAnimIdsTuck, g_aRiderAnimTuck, 1);
    BuildAnimTableFromIdList(&g_adwRacerAnimChunks[0], g_aRacerAnimIdsWhee, g_aRiderAnimWhee, 1);
    BuildAnimTableFromIdList(&g_adwRacerAnimChunks[0], g_aRacerAnimIdsArm, g_aRiderAnimArm, 2);
    BuildAnimTableFromIdList(&g_adwRacerAnimChunks[0], g_aRacerAnimIds1Ar, g_aRiderAnim1Ar, 2);
    BuildAnimTableFromIdList(&g_adwRacerAnimChunks[0], g_aRacerAnimIdsArmB, g_aRiderAnimArmB, 1);
    BuildAnimTableFromIdList(&g_adwRacerAnimChunks[0], g_aRacerAnimIdsStop, g_aRiderAnimStop, 1);
    BuildAnimTableFromIdList(&g_adwRacerAnimChunks[0], g_aRacerAnimIdsHit, g_aRiderAnimHit, 2);
    BuildAnimTableFromIdList(&g_adwRacerAnimChunks[0], g_aRacerAnimIdsChainLeft, g_aRiderAnimChainLeft, 5);
    BuildAnimTableFromIdList(&g_adwRacerAnimChunks[0], g_aRacerAnimIdsChainRight, g_aRiderAnimChainRight, 5);
    BuildAnimTableFromIdList(&g_adwRacerAnimChunks[0], g_aRacerAnimIdsChainBackhandLeft, g_aRiderAnimChainBackhandLeft, 5);
    BuildAnimTableFromIdList(&g_adwRacerAnimChunks[0], g_aRacerAnimIdsChainBackhandRight, g_aRiderAnimChainBackhandRight, 5);
    BuildAnimTableFromIdList(&g_adwRacerAnimChunks[0], g_aRacerAnimIdsScL, g_aRiderAnimScL, 2);
    BuildAnimTableFromIdList(&g_adwRacerAnimChunks[0], g_aRacerAnimIdsScR, g_aRiderAnimScR, 2);
    BuildAnimTableFromIdList(&g_adwRacerAnimChunks[0], g_aRacerAnimIdsClubLeft, g_aRiderAnimClubLeft, 3);
    BuildAnimTableFromIdList(&g_adwRacerAnimChunks[0], g_aRacerAnimIdsClubRight, g_aRiderAnimClubRight, 3);
    BuildAnimTableFromIdList(&g_adwRacerAnimChunks[0], g_aRacerAnimIdsClubBackhandLeft, g_aRiderAnimClubBackhandLeft, 3);
    BuildAnimTableFromIdList(&g_adwRacerAnimChunks[0], g_aRacerAnimIdsClubBackhandRight, g_aRiderAnimClubBackhandRight, 3);
    BuildAnimTableFromIdList(&g_adwRacerAnimChunks[0], g_aRacerAnimIdsPunchLeft, g_aRiderAnimPunchLeft, 3);
    BuildAnimTableFromIdList(&g_adwRacerAnimChunks[0], g_aRacerAnimIdsPunchRight, g_aRiderAnimPunchRight, 3);
    BuildAnimTableFromIdList(&g_adwRacerAnimChunks[0], g_aRacerAnimIdsPunchBackhandLeft, g_aRiderAnimPunchBackhandLeft, 3);
    BuildAnimTableFromIdList(&g_adwRacerAnimChunks[0], g_aRacerAnimIdsPunchBackhandRight, g_aRiderAnimPunchBackhandRight, 3);
    BuildAnimTableFromIdList(&g_adwRacerAnimChunks[0], g_aRacerAnimIdsKickLeft, g_aRiderAnimKickLeft, 2);
    BuildAnimTableFromIdList(&g_adwRacerAnimChunks[0], g_aRacerAnimIdsKickRight, g_aRiderAnimKickRight, 2);
    BuildAnimTableFromIdList(&g_adwRacerAnimChunks[0], g_aRacerAnimIdsFFl, g_aRiderAnimFFl, 7);
    BuildAnimTableFromIdList(&g_adwRacerAnimChunks[0], g_aRacerAnimIdsRol, g_aRiderAnimRol, 8);
    BuildAnimTableFromIdList(&g_adwRacerAnimChunks[0], g_aRacerAnimIdsSRo, g_aRiderAnimSRo, 4);
    BuildAnimTableFromIdList(&g_adwRacerAnimChunks[0], g_aRacerAnimIdsSSp, g_aRiderAnimSSp, 4);
    BuildAnimTableFromIdList(&g_adwRacerAnimChunks[0], g_aRacerAnimIdsBSp, g_aRiderAnimBSp, 4);
    BuildAnimTableFromIdList(&g_adwRacerAnimChunks[0], g_aRacerAnimIdsFly, g_aRiderAnimFly, 5);
    BuildAnimTableFromIdList(&g_adwRacerAnimChunks[0], g_aRacerAnimIdsLan, g_aRiderAnimLan, 4);
    BuildAnimTableFromIdList(&g_adwRacerAnimChunks[0], g_aRacerAnimIdsFal, g_aRiderAnimFal, 2);
    BuildAnimTableFromIdList(&g_adwRacerAnimChunks[0], g_aRacerAnimIdsSta, g_aRiderAnimSta, 5);
    BuildAnimTableFromIdList(&g_adwRacerAnimChunks[0], g_aRacerAnimIdsSprk, g_aRiderAnimSprk, 4);
    BuildAnimTableFromIdList(&g_adwRacerAnimChunks[0], g_aRacerAnimIdsRun, g_aRiderAnimRun, 6);
    BuildAnimTableFromIdList(&g_adwRacerAnimChunks[0], g_aRacerAnimIdsPUpL, g_aRiderAnimPUpL, 5);
    BuildAnimTableFromIdList(&g_adwRacerAnimChunks[0], g_aRacerAnimIdsPUpR, g_aRiderAnimPUpR, 5);
    BuildAnimTableFromIdList(&g_adwRacerAnimChunks[0], g_aRacerAnimIdsMntL, g_aRiderAnimMntL, 5);
    BuildAnimTableFromIdList(&g_adwRacerAnimChunks[0], g_aRacerAnimIdsMntR, g_aRiderAnimMntR, 5);
    BuildAnimTableFromIdList(&g_adwRacerAnimChunks[0], g_aRacerAnimIdsBFl, g_aRiderAnimBFl, 5);
    BuildAnimTableFromIdList(&g_adwRacerAnimChunks[0], g_aRacerAnimIdsBSpL, g_aRiderAnimBSpL, 4);
    BuildAnimTableFromIdList(&g_adwRacerAnimChunks[0], g_aRacerAnimIdsBSpR, g_aRiderAnimBSpR, 4);
    BuildAnimTableFromIdList(&g_adwRacerAnimChunks[0], g_aRacerAnimIdsBFaL, g_aRiderAnimBFaL, 3);
    BuildAnimTableFromIdList(&g_adwRacerAnimChunks[0], g_aRacerAnimIdsBFaR, g_aRiderAnimBFaR, 3);
    BuildAnimTableFromIdList(&g_adwRacerAnimChunks[0], g_aRacerAnimIdsBStL, g_aRiderAnimBStL, 1);
    BuildAnimTableFromIdList(&g_adwRacerAnimChunks[0], g_aRacerAnimIdsBStR, g_aRiderAnimBStR, 1);
    BuildAnimTableFromIdList(&g_adwRacerAnimChunks[1], g_aRacerAnimIdsRide, g_aCopAnimRide, 1);
    BuildAnimTableFromIdList(&g_adwRacerAnimChunks[1], g_aRacerAnimIdsStop, g_aCopAnimStop, 1);
    BuildAnimTableFromIdList(&g_adwRacerAnimChunks[1], g_aRacerAnimIdsHit, g_aCopAnimHit, 2);
    BuildAnimTableFromIdList(&g_adwRacerAnimChunks[1], g_aRacerAnimIdsClubLeft, g_aCopAnimClubLeft, 3);
    BuildAnimTableFromIdList(&g_adwRacerAnimChunks[1], g_aRacerAnimIdsClubRight, g_aCopAnimClubRight, 3);
    BuildAnimTableFromIdList(&g_adwRacerAnimChunks[1], g_aRacerAnimIdsFFl, g_aCopAnimFFl, 7);
    BuildAnimTableFromIdList(&g_adwRacerAnimChunks[1], g_aRacerAnimIdsFly, g_aCopAnimFly, 5);
    BuildAnimTableFromIdList(&g_adwRacerAnimChunks[1], g_aRacerAnimIdsBFl, g_aCopAnimBFl, 5);
    BuildAnimTableFromIdList(&g_adwRacerAnimChunks[1], g_aRacerAnimIdsBStL, g_aCopAnimBStL, 1);
    BuildAnimTableFromIdList(&g_adwRacerAnimChunks[1], g_aRacerAnimIdsBFaL, g_aCopAnimBFaL, 3);
    BuildAnimTableFromIdList(&g_adwRacerAnimChunks[1], g_aRacerAnimIdsSprk, g_aCopAnimSprk, 4);
}

// ClearRacerAnimChunks @ 0x00446030 -- no arguments, declared __cdecl.
// A signed byte counter walks both two-entry tables, clearing every pair so
// LoadRacerAnimations reopens its channels on the next race.
// FUNCTION: ROADRASH 0x00446030
void ClearRacerAnimChunks(void)
{
    char i;

    for (i = 0; i < RACER_ANIM_SETS; i++) {
        g_adwRacerAnimChunks[i].pCans = 0;
        g_adwRacerShadowChunks[i].pCans = 0;
        g_adwRacerAnimChunks[i].pAnim = 0;
        g_adwRacerShadowChunks[i].pAnim = 0;
    }
}
// Chunk-pair and sequence-table selector per racer kind, initialized below.
// Keep the declaration at this boundary for InitRacerAnimChannel's code generation.
extern signed char g_abRacerKindAnimSet[4];

extern AnimFrame *g_apRiderAnimSequences[ANIM_SEQUENCE_SLOTS];
extern AnimFrame *g_apCopAnimSequences[ANIM_SEQUENCE_SLOTS];
extern AnimFrame **g_apAnimSequenceSets[4];
// InitRacerAnimChannel @ 0x00446060 -- __fastcall(ECX = channel, EDX = racer kind).
// Binds the kind's chunk pair and sequence table, starts RIDER_ANIM_IDLE with it queued, and ticks once.
// FUNCTION: ROADRASH 0x00446060
void __fastcall InitRacerAnimChannel(AnimChannel *pChannel, int nKind)
{
    pChannel->chunks = g_adwRacerAnimChunks[g_abRacerKindAnimSet[nKind]];
    pChannel->ppSequences = g_apAnimSequenceSets[g_abRacerKindAnimSet[nKind]];
    SetRiderAnimSequence(pChannel, RIDER_ANIM_IDLE);
    SetRiderAnimNext(pChannel, RIDER_ANIM_IDLE);
    pChannel->pFrame = 0;
    TickAnimSequenceState(pChannel);
}
extern DWORD *g_pBikerSheetSentinel;

// LookupRiderRemapSlot @ 0x004460c0 -- __fastcall(ECX = rider), remap index in EAX.
// The rider roster is g_apRacers.apRiders. The last slot is reserved
// for the cop; local opponents exchange slot zero with the player's palette.
// FUNCTION: ROADRASH 0x004460c0
DWORD __fastcall LookupRiderRemapSlot(struct Rider *pRider)
{
    int nIndex;

    if (pRider->dwKind != ENTITY_KIND_RIDER) return (DWORD)-1;
    if (g_pCopRacer && g_pCopRacer->pRider == pRider) return BIKER_SPRITE_COP;
    if (g_bHasJoinedNetwork | g_bIsNetworkHost)
        return pRider->pBike->bSlot;
    if (rr95_opponents_big()) return rr95_opponents_rider_remap(pRider); if (pRider == g_apRacers.apRiders[0])
        return g_pPlayerRacer->pRider->pStats->bBikeType;
    nIndex = 1;
    if (RACERS_BELOW_COP > 1) {
        do {
            if (g_apRacers.apRiders[nIndex] == pRider)
                return (g_pPlayerRacer->pRider->pStats->bBikeType == (DWORD)nIndex) ? 0 : nIndex;
            ++nIndex;
        } while (RACERS_BELOW_COP > nIndex);
    }
    return (DWORD)-1;
}
// FindBikeRemapSlot @ 0x00446190 -- __fastcall(ECX = bike), remap index in EAX.
// Linked games use the signed racer-slot byte directly, including -1.
// FUNCTION: ROADRASH 0x00446190
DWORD __fastcall FindBikeRemapSlot(struct Racer *pBike)
{
    int nIndex;

    if (pBike->dwKind != ENTITY_KIND_BIKE) return (DWORD)-1;
    if (g_pCopRacer == pBike) return BIKER_SPRITE_COP;
    if (g_bHasJoinedNetwork | g_bIsNetworkHost) return pBike->bSlot;
    if (rr95_opponents_big()) return rr95_opponents_bike_remap(pBike); if (g_apRacers.apBikes[0] == pBike)
        return g_pPlayerRacer->pRider->pStats->bBikeType;
    nIndex = 1;
    if (RACERS_BELOW_COP > 1) {
        do {
            if (g_apRacers.apBikes[nIndex] == pBike)
                return (g_pPlayerRacer->pRider->pStats->bBikeType == (DWORD)nIndex) ? 0 : nIndex;
            ++nIndex;
        } while (RACERS_BELOW_COP > nIndex);
    }
    return (DWORD)-1;
}
// DrawBikeSpritePasses @ 0x00446250 -- __fastcall(ECX = bike, EDX = tile view).
// The shadow draws from g_adwRacerShadowChunks[1].pAnim for the cop, else [0].pAnim; the body keeps pDrawAnim.
// A missing shadow exits without restoring pDrawAnim; retain that retail behavior.
// FUNCTION: ROADRASH 0x00446250
void __fastcall DrawBikeSpritePasses(struct Racer *pBike, struct TileView *pView)
{
    void *pAnimation = pBike->pDrawAnim;
    struct SpriteState *pSprite;

    if (g_pCopRacer && g_pCopRacer->pRider == pBike->pRider)
        pBike->pDrawAnim = g_adwRacerShadowChunks[1].pAnim;
    else pBike->pDrawAnim = g_adwRacerShadowChunks[0].pAnim;
    SelectRacerAnimFrame((struct Entity *)pBike, pView);
    pSprite = (struct SpriteState *)&pBike->pSpriteShape;
    pBike->nSpriteAngle = 0;
#if defined(_WIN64)
    if (pSprite->pShape) {
#else
    if (!pSprite->pShape) return;
#endif
    ApplyRacerShadowRemap((struct Entity *)pBike);
    EmitTrackSpriteQuad(pView, pSprite, SPRITE_SCALE_DEFAULT, pBike->nDrawLane / 256,
                        pBike->nDrawHeight, (DWORD)pBike->nDrawZ, 0);
#if defined(_WIN64)
    }
#endif
    pBike->pDrawAnim = pAnimation;
    SelectRacerAnimFrame((struct Entity *)pBike, pView);
    pBike->nSpriteAngle = 0;
    // Read as a dword: at the field's type this read and the store below swap registers.
#if defined(_WIN64)
    if (!pSprite->pShape) return;
    if (pBike->pShapePalette) { pSprite->pShape->pPalette = pBike->pShapePalette; pSprite->pShape->dwPaletteCount = 0; }
#else
    if (!*(DWORD *)pSprite) return;
    if (pBike->dwShapePlut) pSprite->pShape->dwPlut = pBike->dwShapePlut;
#endif
    RefreshRacerSkinRemap((struct Entity *)pBike);
    EmitTrackSpriteQuad(pView, pSprite, SPRITE_SCALE_DEFAULT, pBike->nDrawLane / 256,
                        (pBike->nDrawRise >> 8) + pBike->nDrawHeight,
                        (DWORD)pBike->nDrawZ, 1);
}
// ApplyRacerShadowRemap @ 0x00446350 -- __fastcall(ECX = bike or rider).
// Maps the cop's page to BIKER_SPRITE_COP_SHADOW and every other page to the shared
// BIKER_SPRITE_SHADOW.
// FUNCTION: ROADRASH 0x00446350
void __fastcall ApplyRacerShadowRemap(struct Entity *pEntity)
{
    DWORD dwRemap = ResolveRacerRemapIndex(pEntity);
    BindSpriteRemapSurface(pEntity, dwRemap == BIKER_SPRITE_COP ? BIKER_SPRITE_COP_SHADOW : BIKER_SPRITE_SHADOW);
}
// ResolveRacerRemapIndex @ 0x00446380 -- __fastcall(ECX = entity), result in EAX.
// Try the rider shape first, falling through to the bike lookup on -1.
// FUNCTION: ROADRASH 0x00446380
DWORD __fastcall ResolveRacerRemapIndex(struct Entity *pEntity)
{
    DWORD dwRemap = LookupRiderRemapSlot((struct Rider *)pEntity);
    if (dwRemap == (DWORD)-1) dwRemap = FindBikeRemapSlot((struct Racer *)pEntity);
    return dwRemap;
}
// BindSpriteRemapSurface @ 0x004463a0 -- __fastcall(ECX = entity, EDX = remap page).
// The selected shape must exist: retail unconditionally writes its pSource and dwRemapIndex.
// FUNCTION: ROADRASH 0x004463a0
void __fastcall BindSpriteRemapSurface(struct Entity *pEntity, DWORD dwRemap)
{
    ((struct RenderNode *)pEntity->pSpriteShape)->pSource = g_pBikerSheetSentinel;
    ((struct RenderNode *)pEntity->pSpriteShape)->dwRemapIndex = dwRemap;
}
// RefreshRacerSkinRemap @ 0x004463c0 -- __fastcall(ECX = entity).
// FUNCTION: ROADRASH 0x004463c0
void __fastcall RefreshRacerSkinRemap(struct Entity *pEntity)
{
    DWORD dwRemap = ResolveRacerRemapIndex(pEntity);
    BindSpriteRemapSurface(pEntity, dwRemap);
}
// DrawRiderSpriteAndHazardEffect @ 0x004463e0 -- __fastcall(ECX = rider, EDX = tile view).
// Shadow selection is unguarded; body selection is guarded. On a mounted bike the channel bytes hold the
// struck road hazard's shape and its contact-effect frame 1..3: the effect matches the shape against
// pDrawTile's two hazards and uses the AnimShape in apHazardCache[4] or [5] when
// present. SelectShapeFrameRecord returns a distinct ShapeFrame with a node and anchor.
// The effect sprite's dwPlut is uninitialized in retail and never read by the emitter.
// The frame test is signed-byte-sized
// before widening; both anchor words load before either store.
// FUNCTION: ROADRASH 0x004463e0
void __fastcall DrawRiderSpriteAndHazardEffect(struct Rider *pRider, struct TileView *pView)
{
    void *pShadow;
    void *pAnimation = pRider->pDrawAnim;
    struct SpriteState *pSprite;
    struct ShapeFrame *pFrame;
    POINT *pAnchor;
    struct Racer *pBike;
    struct TileHazard *pTileHazard;
    signed char bEffectFrame;
    BYTE bHazardShape;
    int nEffectFrame, nHazard;
    DWORD dwPosition;
    struct SpriteState effect;

    if (g_pCopRacer && g_pCopRacer->pRider == pRider)
        pShadow = g_adwRacerShadowChunks[1].pAnim;
    else pShadow = g_adwRacerShadowChunks[0].pAnim;
    pRider->pDrawAnim = pShadow;
    SelectRacerAnimFrame((struct Entity *)pRider, pView);
    pSprite = (struct SpriteState *)&pRider->pSpriteShape;
    pRider->nSpriteAngle = 0;
#if defined(_WIN64)
    if (pSprite->pShape) {
#endif
    ApplyRacerShadowRemap((struct Entity *)pRider);
    EmitTrackSpriteQuad(pView, pSprite, SPRITE_SCALE_DEFAULT, pRider->nDrawLane / 256,
                        pRider->nDrawHeight, (DWORD)pRider->nDrawZ, 0);
#if defined(_WIN64)
    }
#endif
    pRider->pDrawAnim = pAnimation;
    SelectRacerAnimFrame((struct Entity *)pRider, pView);
    if (!pSprite->pShape) return;
#if defined(_WIN64)
    if (pRider->pShapePalette) { pSprite->pShape->pPalette = pRider->pShapePalette; pSprite->pShape->dwPaletteCount = 0; }
#else
    if (pRider->dwShapePlut) pSprite->pShape->dwPlut = pRider->dwShapePlut;
#endif
    if (abs(pRider->nDrawHeading) > RIDER_TILT_HEADING) {
        if (pRider->nSpriteAngle > RIDER_TILT_MAX) pRider->nSpriteAngle = RIDER_TILT_MAX;
        if (pRider->nSpriteAngle < -RIDER_TILT_MAX) pRider->nSpriteAngle = -RIDER_TILT_MAX;
    }
    RefreshRacerSkinRemap((struct Entity *)pRider);
    EmitTrackSpriteQuad(pView, pSprite, SPRITE_SCALE_DEFAULT, pRider->nDrawLane / 256,
                        (pRider->nDrawRise >> 8) + pRider->nDrawHeight,
                        (DWORD)pRider->nDrawZ, 1);
    pBike = pRider->pBike;
    if (pBike->pDrawFrame) return;
    bEffectFrame = pBike->bDrawFrame;
    if (bEffectFrame <= 0) return;
    nEffectFrame = bEffectFrame;
    bHazardShape = pBike->bDrawSeq;
    if ((DWORD)nEffectFrame > 3) return;
    pTileHazard = ((struct RoadTile *)pRider->pDrawTile)->aHazard;
    nHazard = 0;
    while (pTileHazard->bShape != bHazardShape) {
        if (nHazard == 1) return;
        ++pTileHazard;
        ++nHazard;
    }
    // Keep the shape input in the call: another local changes the earlier shadow
    // and sprite register allocation in VC4. The cache load still occurs once.
    if (!pView->pBucket->apHazardCache[4 + nHazard]) return;
    pFrame = SelectShapeFrameRecord(pView->pBucket->apHazardCache[4 + nHazard], nEffectFrame - 1);
    if (!pFrame || !pFrame->pNode) return;
    effect.pShape = pFrame->pNode;
    pAnchor = pFrame->pAnchor;
    if (pAnchor) {
        effect.ptAnchor = *pAnchor;
    } else {
        effect.ptAnchor.x = 0;
        effect.ptAnchor.y = 0;
    }
    effect.dwFlags = 0;
    effect.nAngle = 0;
    dwPosition = (DWORD)pRider->nDrawZ;
    if ((BYTE)dwPosition > 0x80) dwPosition = (dwPosition & 0xffffff80) | 0x80;
    EmitTrackSpriteQuad(pView, &effect, SPRITE_SCALE_DEFAULT, pRider->nDrawLane / 256,
                        (pRider->nDrawRise >> 8) + pRider->nDrawHeight, dwPosition, 1);
}

#include "ANIMCHAN.H"

// Rider animation data for LoadRacerAnimations and InitRacerAnimChannel. The four-byte kind
// map precedes the identifier lists in retail. Keeping them together gives this
// allocation eight-byte alignment and preserves the following traffic/HUD boundary.

// InitRacerAnimChannel @ 0x00446060 indexes this signed byte map with the racer kind
// in EDX, selecting both a chunk pair and a sequence table. Fresh image: 0, 0, 1, 0.
// GLOBAL: ROADRASH 0x004746b8
signed char g_abRacerKindAnimSet[4] = { 0, 0, 1, 0 };

// Rider identifier/flag pairs, image 0x004746c0 .. 0x00474bd7.
// Tags are big-endian FourCC integers.

// GLOBAL: ROADRASH 0x004746c0
int g_aRacerAnimIdsSml1[2] = {
    0x536d6c31, 0x00000100,
};

// GLOBAL: ROADRASH 0x004746c8
int g_aRacerAnimIdsSml2[2] = {
    0x536d6c32, 0x00000100,
};

// GLOBAL: ROADRASH 0x004746d0
int g_aRacerAnimIdsRide[2] = {
    0x52696465, 0x00000100,
};

// GLOBAL: ROADRASH 0x004746d8
int g_aRacerAnimIdsTuck[2] = {
    0x5475636b, 0x00000100,
};

// GLOBAL: ROADRASH 0x004746e0
int g_aRacerAnimIdsWhee[2] = {
    0x57686565, 0x00000100,
};

// GLOBAL: ROADRASH 0x004746e8
int g_aRacerAnimIdsArm[4] = {
    0x41726d30, 0x00000000,
    0x41726d31, 0x00000100,
};

// GLOBAL: ROADRASH 0x004746f8
int g_aRacerAnimIds1Ar[4] = {
    0x31417230, 0x00000000,
    0x31417231, 0x00000100,
};

// GLOBAL: ROADRASH 0x00474708
int g_aRacerAnimIdsArmB[2] = {
    0x41726d42, 0x00000100,
};

// GLOBAL: ROADRASH 0x00474710
int g_aRacerAnimIdsStop[2] = {
    0x53746f70, 0x00000100,
};

// GLOBAL: ROADRASH 0x00474718
int g_aRacerAnimIdsHit[4] = {
    0x48697430, 0x00000000,
    0x48697431, 0x00000200,
};

// GLOBAL: ROADRASH 0x00474728
int g_aRacerAnimIdsChainLeft[10] = {
    0x43684c30, 0x00000000,
    0x43684c31, 0x00000000,
    0x43684c32, 0x00000000,
    0x43684c33, 0x00000000,
    0x43684c34, 0x00000200,
};

// GLOBAL: ROADRASH 0x00474750
int g_aRacerAnimIdsChainRight[10] = {
    0x43685230, 0x00000000,
    0x43685231, 0x00000000,
    0x43685232, 0x00000000,
    0x43685233, 0x00000000,
    0x43685234, 0x00000200,
};

// GLOBAL: ROADRASH 0x00474778
int g_aRacerAnimIdsChainBackhandLeft[10] = {
    0x63684c30, 0x00000000,
    0x63684c31, 0x00000000,
    0x63684c32, 0x00000000,
    0x63684c33, 0x00000000,
    0x63684c34, 0x00000200,
};

// GLOBAL: ROADRASH 0x004747a0
int g_aRacerAnimIdsChainBackhandRight[10] = {
    0x63685230, 0x00000000,
    0x63685231, 0x00000000,
    0x63685232, 0x00000000,
    0x63685233, 0x00000000,
    0x63685234, 0x00000200,
};

// GLOBAL: ROADRASH 0x004747c8
int g_aRacerAnimIdsScL[4] = {
    0x53634c30, 0x00000000,
    0x53634c31, 0x00000200,
};

// GLOBAL: ROADRASH 0x004747d8
int g_aRacerAnimIdsScR[4] = {
    0x53635230, 0x00000000,
    0x53635231, 0x00000200,
};

// GLOBAL: ROADRASH 0x004747e8
int g_aRacerAnimIdsClubLeft[6] = {
    0x436c4c30, 0x00000000,
    0x436c4c31, 0x00000000,
    0x436c4c32, 0x00000200,
};

// GLOBAL: ROADRASH 0x00474800
int g_aRacerAnimIdsClubRight[6] = {
    0x436c5230, 0x00000000,
    0x436c5231, 0x00000000,
    0x436c5232, 0x00000200,
};

// GLOBAL: ROADRASH 0x00474818
int g_aRacerAnimIdsClubBackhandLeft[6] = {
    0x636c4c30, 0x00000000,
    0x636c4c31, 0x00000000,
    0x636c4c32, 0x00000200,
};

// GLOBAL: ROADRASH 0x00474830
int g_aRacerAnimIdsClubBackhandRight[6] = {
    0x636c5230, 0x00000000,
    0x636c5231, 0x00000000,
    0x636c5232, 0x00000200,
};

// The image repeats ScL/ScR here after the club lists. These copies have no xrefs;
// LoadRacerAnimations @ 0x00445a60 uses the earlier pair at 0x004747c8/0x004747d8.
// GLOBAL: ROADRASH 0x00474848
int DAT_00474848[4] = {0x53634c30, 0, 0x53634c31, 0x200};
// GLOBAL: ROADRASH 0x00474858
int DAT_00474858[4] = {0x53635230, 0, 0x53635231, 0x200};

// GLOBAL: ROADRASH 0x00474868
int g_aRacerAnimIdsPunchLeft[6] = {
    0x50754c30, 0x00000000,
    0x50754c31, 0x00000000,
    0x50754c32, 0x00000200,
};

// GLOBAL: ROADRASH 0x00474880
int g_aRacerAnimIdsPunchRight[6] = {
    0x50755230, 0x00000000,
    0x50755231, 0x00000000,
    0x50755232, 0x00000200,
};

// GLOBAL: ROADRASH 0x00474898
int g_aRacerAnimIdsPunchBackhandLeft[6] = {
    0x70754c30, 0x00000000,
    0x70754c31, 0x00000000,
    0x70754c32, 0x00000200,
};

// GLOBAL: ROADRASH 0x004748b0
int g_aRacerAnimIdsPunchBackhandRight[6] = {
    0x70755230, 0x00000000,
    0x70755231, 0x00000000,
    0x70755232, 0x00000200,
};

// GLOBAL: ROADRASH 0x004748c8
int g_aRacerAnimIdsKickLeft[4] = {
    0x4b694c30, 0x00000000,
    0x4b694c31, 0x00000200,
};

// GLOBAL: ROADRASH 0x004748d8
int g_aRacerAnimIdsKickRight[4] = {
    0x4b695230, 0x00000000,
    0x4b695231, 0x00000200,
};

// GLOBAL: ROADRASH 0x004748e8
int g_aRacerAnimIdsFFl[14] = {
    0x46466c30, 0x00000000,
    0x46466c31, 0x00000000,
    0x46466c32, 0x00000000,
    0x46466c33, 0x00000000,
    0x46466c34, 0x00000000,
    0x46466c35, 0x00000000,
    0x46466c36, 0x00000100,
};

// GLOBAL: ROADRASH 0x00474920
int g_aRacerAnimIdsRol[16] = {
    0x526f6c30, 0x00000000,
    0x526f6c31, 0x00000000,
    0x526f6c32, 0x00000000,
    0x526f6c33, 0x00000000,
    0x526f6c34, 0x00000000,
    0x526f6c35, 0x00000000,
    0x526f6c36, 0x00000000,
    0x526f6c37, 0x00000100,
};

// GLOBAL: ROADRASH 0x00474960
int g_aRacerAnimIdsSRo[8] = {
    0x53526f30, 0x00000000,
    0x53526f31, 0x00000000,
    0x53526f32, 0x00000000,
    0x53526f33, 0x00000100,
};

// GLOBAL: ROADRASH 0x00474980
int g_aRacerAnimIdsSSp[8] = {
    0x53537030, 0x00000000,
    0x53537031, 0x00000000,
    0x53537032, 0x00000000,
    0x53537033, 0x00000100,
};

// GLOBAL: ROADRASH 0x004749a0
int g_aRacerAnimIdsBSp[8] = {
    0x42537030, 0x00000000,
    0x42537031, 0x00000000,
    0x42537032, 0x00000000,
    0x42537033, 0x00000100,
};

// GLOBAL: ROADRASH 0x004749c0
int g_aRacerAnimIdsFly[10] = {
    0x466c7930, 0x00000000,
    0x466c7931, 0x00000000,
    0x466c7932, 0x00000000,
    0x466c7933, 0x00000000,
    0x466c7934, 0x00000100,
};

// GLOBAL: ROADRASH 0x004749e8
int g_aRacerAnimIdsLan[8] = {
    0x4c616e30, 0x00000000,
    0x4c616e31, 0x00000000,
    0x4c616e32, 0x00000000,
    0x4c616e33, 0x00000200,
};

// GLOBAL: ROADRASH 0x00474a08
int g_aRacerAnimIdsFal[4] = {
    0x46616c30, 0x00000000,
    0x46616c31, 0x00000200,
};

// GLOBAL: ROADRASH 0x00474a18
int g_aRacerAnimIdsSta[10] = {
    0x53746130, 0x00000000,
    0x53746131, 0x00000000,
    0x53746132, 0x00000000,
    0x53746133, 0x00000000,
    0x53746134, 0x00000200,
};

// GLOBAL: ROADRASH 0x00474a40
int g_aRacerAnimIdsSprk[8] = {
    0x5370726b, 0x00000000,
    0x5370726b, 0x00000001,
    0x5370726b, 0x00000002,
    0x5370726b, 0x00000103,
};

// GLOBAL: ROADRASH 0x00474a60
int g_aRacerAnimIdsRun[12] = {
    0x52756e30, 0x00000000,
    0x52756e31, 0x00000000,
    0x52756e32, 0x00000000,
    0x52756e33, 0x00000000,
    0x52756e34, 0x00000000,
    0x52756e35, 0x00000100,
};

// GLOBAL: ROADRASH 0x00474a90
int g_aRacerAnimIdsPUpL[10] = {
    0x5055704c, 0x00000000,
    0x5055704c, 0x00000001,
    0x5055704c, 0x00000002,
    0x5055704c, 0x00000003,
    0x5055704c, 0x00000204,
};

// GLOBAL: ROADRASH 0x00474ab8
int g_aRacerAnimIdsPUpR[10] = {
    0x50557052, 0x00000000,
    0x50557052, 0x00000001,
    0x50557052, 0x00000002,
    0x50557052, 0x00000003,
    0x50557052, 0x00000204,
};

// GLOBAL: ROADRASH 0x00474ae0
int g_aRacerAnimIdsMntL[10] = {
    0x4d6e744c, 0x00000000,
    0x4d6e744c, 0x00000001,
    0x4d6e744c, 0x00000002,
    0x4d6e744c, 0x00000003,
    0x4d6e744c, 0x00000204,
};

// GLOBAL: ROADRASH 0x00474b08
int g_aRacerAnimIdsMntR[10] = {
    0x4d6e7452, 0x00000000,
    0x4d6e7452, 0x00000001,
    0x4d6e7452, 0x00000002,
    0x4d6e7452, 0x00000003,
    0x4d6e7452, 0x00000204,
};

// GLOBAL: ROADRASH 0x00474b30
int g_aRacerAnimIdsBFl[10] = {
    0x42466c30, 0x00000000,
    0x42466c31, 0x00000000,
    0x42466c32, 0x00000000,
    0x42466c33, 0x00000000,
    0x42466c34, 0x00000100,
};

// GLOBAL: ROADRASH 0x00474b58
int g_aRacerAnimIdsBSpL[8] = {
    0x4253704c, 0x00000000,
    0x4253704c, 0x00000001,
    0x4253704c, 0x00000002,
    0x4253704c, 0x00000103,
};

// GLOBAL: ROADRASH 0x00474b78
int g_aRacerAnimIdsBSpR[8] = {
    0x42537052, 0x00000000,
    0x42537052, 0x00000001,
    0x42537052, 0x00000002,
    0x42537052, 0x00000103,
};

// GLOBAL: ROADRASH 0x00474b98
int g_aRacerAnimIdsBFaL[6] = {
    0x4246614c, 0x00000000,
    0x4246614c, 0x00000001,
    0x4246614c, 0x00000202,
};

// GLOBAL: ROADRASH 0x00474bb0
int g_aRacerAnimIdsBFaR[6] = {
    0x42466152, 0x00000000,
    0x42466152, 0x00000001,
    0x42466152, 0x00000202,
};

// GLOBAL: ROADRASH 0x00474bc8
int g_aRacerAnimIdsBStL[2] = {
    0x4253744c, 0x00000100,
};

// GLOBAL: ROADRASH 0x00474bd0
int g_aRacerAnimIdsBStR[2] = {
    0x42537452, 0x00000100,
};

#define ANIM_SEQUENCE_SLOTS 52

extern AnimFrame g_aRiderAnimSml1[1], g_aRiderAnimSml2[1], g_aRiderAnimRide[1], g_aRiderAnimTuck[1],
    g_aRiderAnimWhee[1], g_aRiderAnimArm[2], g_aRiderAnim1Ar[2], g_aRiderAnimArmB[1], g_aRiderAnimStop[1],
    g_aRiderAnimHit[2], g_aRiderAnimChainLeft[5], g_aRiderAnimChainRight[5], g_aRiderAnimChainBackhandLeft[5],
    g_aRiderAnimChainBackhandRight[5], g_aRiderAnimScL[2], g_aRiderAnimScR[2], g_aRiderAnimClubLeft[3],
    g_aRiderAnimClubRight[3], g_aRiderAnimClubBackhandLeft[3], g_aRiderAnimClubBackhandRight[3],
    g_aRiderAnimClubScL[2], g_aRiderAnimClubScR[2], g_aRiderAnimPunchLeft[3], g_aRiderAnimPunchRight[3],
    g_aRiderAnimPunchBackhandLeft[3], g_aRiderAnimPunchBackhandRight[3], g_aRiderAnimKickLeft[2],
    g_aRiderAnimKickRight[2], g_aRiderAnimFFl[7], g_aRiderAnimRol[8], g_aRiderAnimSRo[4], g_aRiderAnimSSp[4],
    g_aRiderAnimBSp[4], g_aRiderAnimFly[5], g_aRiderAnimLan[4], g_aRiderAnimFal[2], g_aRiderAnimSta[5],
    g_aRiderAnimSprk[4], g_aRiderAnimRun[6], g_aRiderAnimPUpL[5], g_aRiderAnimPUpR[5], g_aRiderAnimMntL[5],
    g_aRiderAnimMntR[5], g_aRiderAnimBFl[5], g_aRiderAnimBSpL[4], g_aRiderAnimBSpR[4], g_aRiderAnimBFaL[3],
    g_aRiderAnimBFaR[3], g_aRiderAnimBStL[1], g_aRiderAnimBStR[1], g_aCopAnimRide[1], g_aCopAnimStop[1],
    g_aCopAnimHit[2], g_aCopAnimClubLeft[3], g_aCopAnimClubRight[3], g_aCopAnimFFl[7], g_aCopAnimFly[5],
    g_aCopAnimSprk[4], g_aCopAnimBFl[5], g_aCopAnimBFaL[3], g_aCopAnimBStL[1];

// Sequence tables: one frame array per sequence slot, or zero where the slot is unused.
// GLOBAL: ROADRASH 0x00474bd8
AnimFrame *g_apRiderAnimSequences[ANIM_SEQUENCE_SLOTS] = {
    g_aRiderAnimSml1, g_aRiderAnimSml2, g_aRiderAnimRide, g_aRiderAnimTuck,
    g_aRiderAnimWhee, g_aRiderAnimArm, g_aRiderAnim1Ar, g_aRiderAnimArmB,
    g_aRiderAnimStop, g_aRiderAnimHit, g_aRiderAnimChainLeft, g_aRiderAnimChainRight,
    g_aRiderAnimChainBackhandLeft, g_aRiderAnimChainBackhandRight, g_aRiderAnimScL, g_aRiderAnimScR,
    g_aRiderAnimClubLeft, g_aRiderAnimClubRight, g_aRiderAnimClubBackhandLeft, g_aRiderAnimClubBackhandRight,
    g_aRiderAnimClubScL, g_aRiderAnimClubScR, g_aRiderAnimPunchLeft, g_aRiderAnimPunchRight,
    g_aRiderAnimPunchBackhandLeft, g_aRiderAnimPunchBackhandRight, g_aRiderAnimKickLeft, g_aRiderAnimKickRight,
    g_aRiderAnimFFl, g_aRiderAnimRol, g_aRiderAnimSRo, g_aRiderAnimSSp,
    g_aRiderAnimBSp, g_aRiderAnimFly, g_aRiderAnimLan, g_aRiderAnimFal,
    g_aRiderAnimSta, g_aRiderAnimSprk, g_aRiderAnimRun, g_aRiderAnimPUpL,
    g_aRiderAnimPUpR, g_aRiderAnimMntL, g_aRiderAnimMntR, g_aRiderAnimBFl,
    g_aRiderAnimBSpL, g_aRiderAnimBSpR, g_aRiderAnimBFaL, g_aRiderAnimBFaR,
    g_aRiderAnimBStL, g_aRiderAnimBStR, 0, 0
};
// GLOBAL: ROADRASH 0x00474ca8
AnimFrame *g_apCopAnimSequences[ANIM_SEQUENCE_SLOTS] = {
    0, 0, g_aCopAnimRide, 0,
    0, 0, 0, 0,
    g_aCopAnimStop, g_aCopAnimHit, 0, 0,
    0, 0, 0, 0,
    g_aCopAnimClubLeft, g_aCopAnimClubRight, 0, 0,
    0, 0, 0, 0,
    0, 0, 0, 0,
    g_aCopAnimFFl, 0, 0, 0,
    0, g_aCopAnimFly, 0, 0,
    0, g_aCopAnimSprk, 0, 0,
    0, 0, 0, g_aCopAnimBFl,
    0, 0, g_aCopAnimBFaL, 0,
    g_aCopAnimBStL, 0, 0, 0
};
// GLOBAL: ROADRASH 0x00474d78
AnimFrame **g_apAnimSequenceSets[4] = { g_apRiderAnimSequences, g_apCopAnimSequences, 0, 0 };
