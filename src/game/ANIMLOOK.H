#ifndef RR_ANIMLOOK_H
#define RR_ANIMLOOK_H

#include "ANIMCHAN.H"

enum AnimChunkTag {
    ANIM_TAG_CANS = 0x43414e53,
    ANIM_TAG_ANIM = 0x414e494d,
    ANIM_TAG_RRAN = 0x5252414e,
    ANIM_TAG_OFSS = 0x4f465353
};

#ifdef RR_ANIMLOOK_RECORDS
// Only ANIMLOOK.C defines RR_ANIMLOOK_RECORDS.
#include "RENDERREC.H"
#include "ANIMREC.H"
char __fastcall ResolveAnimVariantSet(AnimChunkPair *pChunks, const int *pId, AnimFrame *pFrame); // 0x0040b200
struct AnimGroup *__fastcall FindAnimGroupByIndex(AnimChunkPair *pChunks, int nIndex);                         // 0x0040b5a0
DWORD *__fastcall FindAnimFlagListByIndex(AnimChunkPair *pChunks, int nIndex);                    // 0x0040b5f0
DWORD __fastcall GetAnimFrameFlags(AnimChunkPair *pChunks, int nIndex, int nFrame);                      // 0x0040b620
struct AnimEntry *__fastcall GetAnimEntryTableBase(AnimChunkPair *pChunks, int nIndex);                        // 0x0040b630
struct AnimCel *__fastcall GetAnimFrameRecord(AnimChunkPair *pChunks, int nIndex, int nFrame);               // 0x0040b730
struct ShapeFrame *__fastcall SelectShapeFrameRecord(struct AnimShape *pShape, int nFrame); // 0x0040b750
#else
// ResolveAnimFrameCel and SelectShapeFrameRecord return ANIMREC.H's struct ShapeFrame.
char __fastcall ResolveAnimVariantSet(AnimChunkPair *pChunks, const int *pId, AnimFrame *pFrame); // 0x0040b200
struct AnimGroup *__fastcall FindAnimGroupByIndex(AnimChunkPair *, int nIndex);                         // 0x0040b5a0
DWORD *__fastcall FindAnimFlagListByIndex(AnimChunkPair *pChunks, int nIndex);                   // 0x0040b5f0
DWORD __fastcall GetAnimFrameFlags(AnimChunkPair *pChunks, int nIndex, int nFrame);              // 0x0040b620
struct AnimEntry *__fastcall GetAnimEntryTableBase(AnimChunkPair *, int nIndex);                       // 0x0040b630
int __fastcall FindAnimEntryById(AnimChunkPair *pChunks, int nId, int nStart);                   // 0x0040b650
// The unnamed trailing parameters pay for the adjacent forward-declared record
// tags, keeping the following function symbols at their existing VC4 numbers.
char __fastcall BuildAnimTableFromIdList(AnimChunkPair *pChunks, const int *pIds, AnimFrame *pFrames, int); // 0x0040b6a0
struct ShapeFrame *__fastcall ResolveAnimFrameCel(AnimChunkPair *pChunks, int nIndex, int nFrame, DWORD *pFlags); // 0x0040b6f0
struct AnimCel *__fastcall GetAnimFrameRecord(AnimChunkPair *, int nIndex, int);                    // 0x0040b730
struct AnimShape;
#ifdef RR_ANIMLOOK_CLIENT_RECORDS
#include "ANIMREC.H"
#else
struct ShapeFrame *__fastcall SelectShapeFrameRecord(struct AnimShape *pShape, int nFrame); // 0x0040b750
#endif
#endif

#endif
