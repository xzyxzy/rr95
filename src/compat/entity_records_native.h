#ifndef RR95_COMPAT_ENTITY_RECORDS_NATIVE_H
#define RR95_COMPAT_ENTITY_RECORDS_NATIVE_H

#include "../game/ANIMCHAN.H"

/* In-memory snapshots only; network and saved payloads retain their own fixed
 * widths. Every position copy holds four 32-bit values and one native pointer. */
typedef struct RR95EntityPosition {
    int nZ, nRise, nHeight, nLane;
    BYTE *pTile;
} RR95EntityPosition;

STATIC_ASSERT(sizeof(RR95EntityPosition) == 0x18, NativeEntityPositionSize);
STATIC_ASSERT(sizeof(AnimChannel) == 0x30, NativeEntityChannelSize);
STATIC_ASSERT(offsetof(AnimChannel, ppSequences) == 0x10, NativeEntitySequencesOffset);
STATIC_ASSERT(offsetof(AnimChannel, pFrame) == 0x18, NativeEntityFrameOffset);
STATIC_ASSERT(offsetof(AnimChannel, dwDeadline) == 0x24, NativeEntityDeadlineOffset);
#endif
