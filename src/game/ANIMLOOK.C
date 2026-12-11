#if defined(_WIN64)
#include "../compat/cans_native.h"
#endif
#define RR_ANIMLOOK_RECORDS
#include "ANIMLOOK.H"

#define ANIM_VARIANT_COUNT 3
extern DWORD g_adwReciprocalTable[1024];

int __fastcall FindAnimEntryById(AnimChunkPair *pChunks, int nId, int nStart);

// The head of each chunk in a CANS file. A version 1 CANS chunk has its entry count at anBody[8] and its first group
// at anBody[9]; the later versions have them at anBody[0] and anBody[1]. The flag lists and the directory start at anBody[0].
struct AnimChunk {
    DWORD dwTag;   /* 0x000 */
    int nSize;     /* 0x004, the next chunk is this far on */
    int nVersion;  /* 0x008 */
    int anBody[1]; /* 0x00c */
};
#define NEXT_ANIM_CHUNK(p) ((struct AnimChunk *)((BYTE *)(p) + (p)->nSize))

// ResolveAnimVariantSet @ 0x0040b200 -- __fastcall(ECX = chunk pair, EDX = id/flags pair), output on stack.
// Groups up to three consecutive view variants, then writes one 20-byte AnimFrame.
// The first three endpoint exchanges really omit the last XOR in retail. Keep the
// resulting XOR endpoint rather than silently repairing it into a complete swap.
// FUNCTION: ROADRASH 0x0040b200
char __fastcall ResolveAnimVariantSet(AnimChunkPair *pChunks, const int *pId, AnimFrame *pFrame)
{
    struct AnimGroup *pGroup;
    DWORD dwFlags;
#if defined(_WIN64)
    int anStart[ANIM_VARIANT_COUNT] = {-1, -1, -1};
    int anEnd[ANIM_VARIANT_COUNT] = {-1, -1, -1};
#else
    int anStart[ANIM_VARIANT_COUNT];
    int anEnd[ANIM_VARIANT_COUNT];
#endif
    int nNext;
    signed char bVariant;
    struct AnimEntry *pEntries;
    int nId = *pId;

#if defined(_WIN64)
    if (nId == INT_MIN) return 0; if (nId < 0) nId = -nId;
    if (!pChunks || !(pEntries = GetAnimEntryTableBase(pChunks, 0))) return 0; int nGroups = rr95_cans_group_count(pChunks->pCans);
#else
    if (nId < 0) nId = -nId;
    pEntries = GetAnimEntryTableBase(pChunks, 0);
#endif
    nNext = 0;
    bVariant = 0;
    do {
        anStart[bVariant] = FindAnimEntryById(pChunks, nId, nNext);
        if (anStart[bVariant] < 0) break;
        dwFlags = GetAnimFrameFlags(pChunks, anStart[bVariant], 0) & 6;
        anEnd[bVariant] = anStart[bVariant];
        do {
            anEnd[bVariant]++;
#if defined(_WIN64)
            if (anEnd[bVariant] >= nGroups || pEntries[anEnd[bVariant]].nId != nId) break;
#else
            if (pEntries[anEnd[bVariant]].nId != nId) break;
#endif
        } while ((GetAnimFrameFlags(pChunks, anEnd[bVariant], 0) & 6) == dwFlags);
        nNext = anEnd[bVariant];
        bVariant++;
    } while (bVariant < ANIM_VARIANT_COUNT);
    if (anStart[0] < 0) return 0;

    if (anStart[1] < 0) {
        anStart[1] = anStart[0];
        anEnd[1] = anEnd[0];
        anStart[0] = anStart[2] = -1;
    } else if (anStart[2] < 0) {
        if (GetAnimFrameFlags(pChunks, anStart[1], 0) & 6) {
            if (GetAnimFrameFlags(pChunks, anStart[1], 0) & 2) {
                anStart[0] ^= anStart[1];
                anStart[1] ^= anStart[0];
                anStart[0] ^= anStart[1];
                anEnd[0] ^= anEnd[1];
                anEnd[1] ^= anEnd[0];
            } else {
                anStart[2] = anStart[1];
                anStart[1] = anStart[0];
                anStart[0] = -1;
                anEnd[1] = anEnd[0];
            }
        }
    } else {
        if (!(GetAnimFrameFlags(pChunks, anStart[0], 0) & 2)) {
            if (GetAnimFrameFlags(pChunks, anStart[1], 0) & 2) {
                anStart[0] ^= anStart[1];
                anStart[1] ^= anStart[0];
                anStart[0] ^= anStart[1];
                anEnd[0] ^= anEnd[1];
                anEnd[1] ^= anEnd[0];
            } else {
                anStart[0] ^= anStart[2];
                anStart[2] ^= anStart[0];
                anStart[0] ^= anStart[2];
                anEnd[0] ^= anEnd[2];
                anEnd[2] ^= anEnd[0];
            }
        }
        if (GetAnimFrameFlags(pChunks, anStart[1], 0) & 4) {
            anStart[1] ^= anStart[2];
            anStart[2] ^= anStart[1];
            anStart[1] ^= anStart[2];
            anEnd[1] ^= anEnd[2];
            anEnd[2] ^= anEnd[1];
            anEnd[1] ^= anEnd[2];
        }
    }

    pGroup = FindAnimGroupByIndex(pChunks, anStart[1]);
#if defined(_WIN64)
    if (!pGroup) return 0;
#endif
    dwFlags = GetAnimFrameFlags(pChunks, anStart[1], 0);
    pFrame->nGroup = anStart[1];
    pFrame->bFirstFrame = (BYTE)pId[1];
    if (dwFlags & 0xf800) {
        pFrame->bHasRoll = 1;
        pFrame->bRollSteps = (BYTE)pGroup->nCelCount;
        pFrame->bYawSteps = (BYTE)(anEnd[1] - anStart[1]);
    } else {
        pFrame->bHasRoll = 0;
        pFrame->bRollSteps = 0;
        pFrame->bYawSteps = (BYTE)pGroup->nCelCount;
    }
    pFrame->bRollRange = (BYTE)((((dwFlags & 0x2000) ? 0xaaaaa : 0) +
                         ((dwFlags & 0x8000) ? 0x200000 : 0) +
                         ((dwFlags & 0x1000) ? 0x55555 : 0) +
                         ((dwFlags & 0x4000) ? 0x155555 : 0) +
                         ((dwFlags & 0x800) ? 0x2aaaa : 0)) >> 16) * 2;
    pFrame->bYawRange = (BYTE)((((dwFlags & 0x400) ? 0x400000 : 0) +
                         ((dwFlags & 0x40) ? 0x55555 : 0) +
                         ((dwFlags & 0x200) ? 0x2aaaaa : 0) +
                         ((dwFlags & 0x80) ? 0xaaaaa : 0) +
                         ((dwFlags & 0x20) ? 0x2aaaa : 0) +
                         ((dwFlags & 0x100) ? 0x155555 : 0)) >> 16) * 2;
    pFrame->abVariant[0] = anStart[0] < 0 ? 0 : (BYTE)(anStart[0] - anStart[1]);
    pFrame->abVariant[1] = anStart[2] < 0 ? 0 : (BYTE)(anStart[2] - anStart[1]);
    pFrame->bTicks = (signed char)(pGroup->nDuration / 20);
    pFrame->bTransition = ((const char *)pId)[5];
    pFrame->pFlagList = FindAnimFlagListByIndex(pChunks, anStart[1]);
    return 1;
}

// FindAnimGroupByIndex @ 0x0040b5a0 -- __fastcall(ECX = chunk pair, EDX = index).
// The CANS version selects the first group. Group ids are one-based; each
// variable-length group contains a 16-byte header and 28-byte frame records.
// FUNCTION: ROADRASH 0x0040b5a0
#if !defined(_WIN64)
struct AnimGroup *__fastcall FindAnimGroupByIndex(AnimChunkPair *pChunks, int nIndex)
{
    struct AnimChunk *pCans = pChunks->pCans;
    int nVersion = pCans->nVersion;
    struct AnimGroup *pGroup;

    switch (nVersion) {
    case 1:
        pGroup = (struct AnimGroup *)&pCans->anBody[9];
        break;
    case 2:
    case 3:
    case 4:
        pGroup = (struct AnimGroup *)&pCans->anBody[1];
        break;
    default:
        return 0;
    }
    while (pGroup->nId - nIndex != 1) {
        pGroup = (struct AnimGroup *)&pGroup->aCels[pGroup->nCelCount];
    }
    return pGroup;
}

// FindAnimFlagListByIndex @ 0x0040b5f0 -- __fastcall(ECX = chunk pair, EDX = index).
// Returns group nIndex's count-prefixed flag list: [0] its entry count, [1 + n]
// frame n's flag word.
// FUNCTION: ROADRASH 0x0040b5f0
DWORD *__fastcall FindAnimFlagListByIndex(AnimChunkPair *pChunks, int nIndex)
{
    struct AnimChunk *pChunk = pChunks->pCans;
    DWORD *pFlags;

    if (pChunk->nVersion != 1) pChunk = NEXT_ANIM_CHUNK(pChunk);
    pChunk = NEXT_ANIM_CHUNK(pChunk);
    pFlags = (DWORD *)pChunk->anBody;
    while (nIndex--) pFlags += pFlags[0] + 1;
    return pFlags;
}

// GetAnimFrameFlags @ 0x0040b620 -- __fastcall(ECX = chunk pair, EDX = index), frame on stack.
// FUNCTION: ROADRASH 0x0040b620
DWORD __fastcall GetAnimFrameFlags(AnimChunkPair *pChunks, int nIndex, int nFrame)
{
    return FindAnimFlagListByIndex(pChunks, nIndex)[nFrame + 1];
}

// GetAnimEntryTableBase @ 0x0040b630 -- __fastcall(ECX = chunk pair, EDX = index).
// Four relative chunk lengths lead to the 16-byte identifier directory.
// FUNCTION: ROADRASH 0x0040b630
struct AnimEntry *__fastcall GetAnimEntryTableBase(AnimChunkPair *pChunks, int nIndex)
{
    struct AnimChunk *pChunk = pChunks->pCans;

    pChunk = NEXT_ANIM_CHUNK(pChunk);
    pChunk = NEXT_ANIM_CHUNK(pChunk);
    pChunk = NEXT_ANIM_CHUNK(pChunk);
    pChunk = NEXT_ANIM_CHUNK(pChunk);
    return (struct AnimEntry *)pChunk->anBody + nIndex;
}

// FindAnimEntryById @ 0x0040b650 -- __fastcall(ECX = chunk pair, EDX = id), start on stack.
// Retail reads the directory sentinel before checking the count, including at nStart == count.
// FUNCTION: ROADRASH 0x0040b650
int __fastcall FindAnimEntryById(AnimChunkPair *pChunks, int nId, int nStart)
{
    struct AnimChunk *pCans = pChunks->pCans;
    int nCount;
    struct AnimEntry *pEntry;

    if (pCans->nVersion == 1) nCount = pCans->anBody[8];
    else nCount = pCans->anBody[0];
    pEntry = GetAnimEntryTableBase(pChunks, 0) + nStart;
    while (pEntry->nId != nId && nStart < nCount) {
        ++pEntry;
        nStart++;
    }
    return nStart < nCount ? nStart : -1;
}
#endif

// BuildAnimTableFromIdList @ 0x0040b6a0 -- __fastcall(ECX = chunk pair, EDX = id pairs).
// Output and count are stack arguments. AL is the result; stops at the first missing id.
// FUNCTION: ROADRASH 0x0040b6a0
char __fastcall BuildAnimTableFromIdList(AnimChunkPair *pChunks, const int *pIds, AnimFrame *pFrames, int nCount)
{
    int i = 0;

    while (nCount--) {
        if (!ResolveAnimVariantSet(pChunks, &pIds[i * 2], &pFrames[i])) return 0;
        i++;
    }
    return 1;
}

// ResolveAnimFrameCel @ 0x0040b6f0 -- __fastcall(ECX = chunk pair, EDX = group), frame and flags on stack.
// Publishes frame flags and returns the selected shape record in EAX, consumed by SelectRacerAnimFrame.
// FUNCTION: ROADRASH 0x0040b6f0
struct ShapeFrame *__fastcall ResolveAnimFrameCel(AnimChunkPair *pChunks, int nIndex, int nFrame, DWORD *pFlags)
{
    struct AnimCel *pRecord = GetAnimFrameRecord(pChunks, nIndex, nFrame);

#if defined(_WIN64)
    if (!pRecord) return 0;
#endif
    *pFlags = GetAnimFrameFlags(pChunks, nIndex, nFrame);
    return SelectShapeFrameRecord(pChunks->pAnim, pRecord->nShapeFrame - 1);
}

// GetAnimFrameRecord @ 0x0040b730 -- __fastcall(ECX = chunk pair, EDX = group), frame on stack.
// FUNCTION: ROADRASH 0x0040b730
#if !defined(_WIN64)
struct AnimCel *__fastcall GetAnimFrameRecord(AnimChunkPair *pChunks, int nIndex, int nFrame)
{
    return &FindAnimGroupByIndex(pChunks, nIndex)->aCels[nFrame];
}

// SelectShapeFrameRecord @ 0x0040b750 -- __fastcall(ECX = shape, EDX = frame).
// The active-frame bound gates only the final index write, not the earlier field updates.
// FUNCTION: ROADRASH 0x0040b750
struct ShapeFrame *__fastcall SelectShapeFrameRecord(struct AnimShape *pShape, int nFrame)
{
    struct RenderNode *pTemplate;
    struct ShapeFrame *pRecord;

    if (pShape) {
        pTemplate = (struct RenderNode *)(pShape->pCelChunk + SHAPE_CHUNK_HEAD_BYTES);
        pRecord = &pShape->aFrames[nFrame];
        pTemplate->pSource = pRecord->pSource;
        pTemplate->nWidth = g_adwReciprocalTable[pRecord->nWidth];
        pTemplate->nHeight = g_adwReciprocalTable[pRecord->nHeight];
        if (nFrame < pShape->pFrameInfo[SHAPE_INFO_FRAME_COUNT]) {
            pTemplate->dwFrameOrResource = nFrame;
        }
        return pRecord;
    }
    return 0;
}

// Two procedures EA's anniversary image keeps among ANIMLOOK.C's and retail does not. Its incremental
// link prunes nothing; retail's reference pass drops every procedure nothing calls. Addresses below
// belong to the anniversary image; see tools/filecheck/maflookups/README.md for verification
// and limits.

// One of the three packed image tags ParseDataChunks takes, and that chunk: a head, the image's size, then its data.
#define CHUNK_TDPR 0x52504454
struct TdprChunk {
    DWORD dwTag;       /* 0x000 */
    int nSize;         /* 0x004 */
    int nWidth;        /* 0x008 */
    int nHeight;       /* 0x00c */
    DWORD adwData[1];  /* 0x010 */
};

// A shape whose frames are TDPR chunks: a tag, then pointers, as FixupRelativePointers leaves an OFSS chunk.
struct TdprShape {
    DWORD dwTag;                  /* 0x000 */
    struct TdprChunk **apFrames;  /* 0x004 */
    POINT **apPoints;             /* 0x008, a point per frame, or zero */
    DWORD dwUnk0C;                /* 0x00c */
    BYTE *pCelChunk;              /* 0x010, render node template after its head */
    BYTE *pPlutChunk;             /* 0x014, palette after its head */
};

// What BindTdprFrame fills. Nothing else is known to read it; its size is not known past dwUnk38.
struct TdprFrame {
    struct RenderNode *pNode;  /* 0x000, zero when the frame is not a TDPR chunk */
    BYTE *pPalette;            /* 0x004 */
    DWORD *pSource;            /* 0x008 */
    POINT pt;                  /* 0x00c */
    DWORD dwUnk14;             /* 0x014, cleared */
    BYTE abUnk18[32];          /* 0x018, left alone */
    DWORD dwUnk38;             /* 0x038, cleared */
};

// BindTdprFrame @ 0x0041c5f0 (anniversary) -- __fastcall(ECX = shape, EDX = frame), record on stack, RET 4.
// Binds the shape's render node template to one frame, as SelectShapeFrameRecord does for an RRAN shape.
// The record's node and palette are set before the tag is tested; the frame index is not checked.
void __fastcall BindTdprFrame(struct TdprShape *pShape, int nFrame, struct TdprFrame *pFrame)
{
    struct TdprChunk *pChunk;

    pFrame->pNode = (struct RenderNode *)(pShape->pCelChunk + SHAPE_CHUNK_HEAD_BYTES);
    pFrame->pPalette = pShape->pPlutChunk + SHAPE_CHUNK_HEAD_BYTES;
    pChunk = pShape->apFrames[nFrame];
    if (pChunk->dwTag != CHUNK_TDPR) {
        pFrame->pNode = 0;
        return;
    }
    pFrame->pSource = pChunk->adwData;
    if (pShape->apPoints) {
        pFrame->pt = *pShape->apPoints[nFrame];
    } else {
        pFrame->pt.x = 0;
        pFrame->pt.y = 0;
    }
    pFrame->dwUnk14 = 0;
    pFrame->dwUnk38 = 0;
    pFrame->pNode->dwPlut = (DWORD)pFrame->pPalette;
    pFrame->pNode->pSource = pFrame->pSource;
    pFrame->pNode->nWidth = g_adwReciprocalTable[pChunk->nWidth];
    pFrame->pNode->nHeight = g_adwReciprocalTable[pChunk->nHeight];
}

// The 32 bytes GetAnimHeadRecord returns; what they hold is not known.
struct AnimHeadRecord {
    int anUnk00[8];  /* 0x000 */
};

// GetAnimHeadRecord @ 0x0041c6d0 (anniversary) -- __fastcall(ECX = chunk pair, EDX = index).
// A version 1 CANS chunk holds its one record at anBody[0], ahead of its entry count, and its version
// doubles as the count. The later versions keep a count and the records in the chunk after it, the one
// FindAnimFlagListByIndex steps over. A negative index passes the signed test.
struct AnimHeadRecord *__fastcall GetAnimHeadRecord(AnimChunkPair *pChunks, int nIndex)
{
    struct AnimChunk *pChunk = pChunks->pCans;

    if (pChunk->nVersion != 1) pChunk = NEXT_ANIM_CHUNK(pChunk);
    if (nIndex < pChunk->nVersion) return (struct AnimHeadRecord *)pChunk->anBody + nIndex;
    return 0;
}
#endif
