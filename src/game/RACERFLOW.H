#if defined(_WIN64)
#include "../compat/entity_template_native.h"
#endif
#ifndef RR_RACERFLOW_H
#define RR_RACERFLOW_H

#include "RACEWIRE.H"

enum {
    RACER_FLOW_ACTIVE = 0x03, RACER_FLOW_FINISHED = 0x10,
    RACER_KIND_REMOTE = -1, RACER_KIND_PLAYER = 0, RACER_KIND_OPPONENT = 1,
    RACER_KIND_COP = 2, RACER_COP_SLOT = RACER_SLOT_COUNT - 1,
    RACER_OUTCOME_BUSTED = 4
};

#if defined(_WIN64)
extern EntityTemplate g_adwCopBikeTemplate[1], g_adwCopRiderTemplate[1];
#else
extern DWORD g_adwCopBikeTemplate[26], g_adwCopRiderTemplate[26];
#endif
void __fastcall UpdateRacerMovement(struct Entity *pEntity);
void __fastcall UpdateRacerPhysicsFrame(struct Rider *pRider);
void __fastcall SpawnCopRacer(BYTE *pTrack, DWORD dwAnnouncement);
// SearchTrackSegmentTree @ 0x004077b0 -- __fastcall(ECX = track node, EDX = zero-based segment id).
struct TileNode *__fastcall SearchTrackSegmentTree(struct TileNode *, int nId);
struct TileNode *__fastcall FindNextTrackSegment(struct TileNode *pTrack, int nId, struct Racer *pBike);
void __fastcall UpdateRacerStateMachine(struct Rider *pRider);
// Without UpdateRemoteRider's declaration, that function and AdvanceRacerFrame move.
void __fastcall UpdateRemoteRider(struct Rider *pRider);
void __fastcall UpdateRiderPoseAnimation(struct Racer *pBike);
void __fastcall MarkRacerFinished(struct Rider *pRider);
void __fastcall UpdateRacerSteering(struct Racer *pBike);
void __fastcall UpdateRacerGear(struct Racer *pBike);
void __fastcall AdvanceRacerFrame(struct Racer *pEntity);
void __fastcall UpdateRacerControlSim(struct Racer *pBike);
void __fastcall SyncRacerPosition(struct Entity *pEntity);
BYTE __fastcall GetWeaponHandoverPending(int nRacer);

#endif
