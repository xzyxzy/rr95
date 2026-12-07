#ifndef RR_HAZARDANIM_H
#define RR_HAZARDANIM_H

#include "ANIMLOOK.H"

extern int g_aHazardActorAnimIds[58];
void *__fastcall GetMafLeaf(DWORD dwEntry, DWORD dwTable, DWORD dwLeaf);

// A hazard actor's art is its entry in MAF table 2 (dwArt). Leaves 0 and 1 are its animation
// chunks, the RRAN shape and the CANS, and leaves 2 and 3 its voice cues.
#define MAF_TABLE_HAZARD 2
#define HAZARD_LEAF_ANIM 0
#define HAZARD_LEAF_CANS 1
#define HAZARD_LEAF_FALL_CUE 2
#define HAZARD_LEAF_GESTURE_CUE 3

// The frames a hazard actor waits after a voice cue before it plays another.
#define HAZARD_VOICE_COOLDOWN 180

// SetRiderAnimNext's argument for no queued sequence.
#define ANIM_SEQ_NONE (-1)

// A hazard actor's voice cue, its HAZARD_LEAF_FALL_CUE or HAZARD_LEAF_GESTURE_CUE. It holds the id
// of a voice clip in the sound effect table, which comes from Audio/Effects; the MAF file holds no
// audio.
struct HazardVoiceCue {
    DWORD dwTag;     /* 0x00, 'FORM' (0x464f524d) in every cue */
    DWORD dwSize;    /* 0x04, 12, the cue's size, in every cue */
    DWORD dwVoiceId; /* 0x08, big-endian; ProcessAudioEvents plays sound slot id - 68 */
};
#ifdef RR_RECORDS_H
void __fastcall InitializeHazardActorAnims(struct HazardActor *pActor);
#else
#endif
// void * for the TileView: some of the units that include this header see it before RENDERREC.H.
void __fastcall DrawHazardActor(struct HazardActor *pActor, void *pView);

#endif
