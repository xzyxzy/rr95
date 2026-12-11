#ifndef RR_ANIMCHAN_H
#define RR_ANIMCHAN_H

#include <windows.h>

#ifndef STATIC_ASSERT
#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
#define STATIC_ASSERT(cond, name) _Static_assert(cond, #name)
#else
#define STATIC_ASSERT(cond, name) typedef char name[(cond) ? 1 : -1]
#endif
#endif

// One animation frame: its hold time in frames, how the sequence continues, and its flag list.
typedef struct AnimFrame {
    int nGroup;               // 0x00, the middle view's group
    BYTE bFirstFrame;         // 0x04, signed first frame, from the id pair
    BYTE bRollSteps;          // 0x05, signed roll steps, 0 without roll
    BYTE bYawSteps;           // 0x06, signed yaw steps: groups with roll, frames without
    BYTE bRollRange;          // 0x07
    BYTE bYawRange;           // 0x08, 0: yaw does not select the cel
    BYTE bHasRoll;            // 0x09
    BYTE abVariant[2];        // 0x0a, the other two views' groups, relative to nGroup
    signed char bTicks;       // 0x0c, frames this cel is held
    char bTransition;         // 0x0d, low nibble 0 advance / 1 loop / else end; high nibble loop frame
    BYTE _pad0e[2];           // 0x0e
    DWORD *pFlagList;         // 0x10, count-prefixed per-cel flag words; zero on an empty sequence
} AnimFrame;
#if defined(_WIN64)
STATIC_ASSERT(sizeof(AnimFrame) == 0x18, AnimFrameSize);
#else
STATIC_ASSERT(sizeof(AnimFrame) == 0x14, AnimFrameSize);
#endif

// The CANS/ANIM chunk pair a channel draws from.
typedef struct AnimChunkPair {
    void *pCans;              // 0x00
    void *pAnim;              // 0x04, RRAN or OFSS, ANIMREC.H's struct AnimShape when RRAN
} AnimChunkPair;

// Animation channel embedded in the entity at dwAnimCans.
typedef struct AnimChannel {
    AnimChunkPair chunks;     // 0x00
    AnimFrame **ppSequences;  // 0x08, frame array per sequence slot
    AnimFrame *pFrame;        // 0x0c, current frame
    BYTE bSeq;                // 0x10, 0xff when idle
    signed char bFrame;       // 0x11
    BYTE bNextSeq;            // 0x12, 0xff when none is queued
    BYTE _pad13;              // 0x13
    DWORD dwDeadline;         // 0x14, frame counter at which the frame ends, -1 unset
    BYTE bLoops;              // 0x18
} AnimChannel;

char __fastcall SetRiderAnimSequence(AnimChannel *pChannel, char bSeq);   // 0x0043ae10
char __fastcall SetRiderAnimNext(AnimChannel *pChannel, char bSeq);       // 0x0043ae60
void __fastcall TickAnimSequenceState(AnimChannel *pChannel);             // 0x0043ae90
void __fastcall InitRacerAnimChannel(AnimChannel *pChannel, int nKind);   // 0x00446060

#endif
