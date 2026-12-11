#ifndef STATIC_ASSERT
#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
#define STATIC_ASSERT(cond, name) _Static_assert(cond, #name)
#else
#define STATIC_ASSERT(cond, name) typedef char name[(cond) ? 1 : -1]
#endif
#endif

// One frame is 640 by 480 at two bytes a pixel.
#define SCREEN_FRAME_BYTES 0x96000
#define SCREEN_CACHE_SLOTS 9

#if defined(_WIN64)
#pragma pack(push, 8)
#else
#pragma pack(push, 1)
#endif
typedef struct ScreenScratchRecord {
    int nRank; // 0x00
    void *pFrame; // 0x04
    char szName[0x58 - 8]; // 0x08
} ScreenScratchRecord;

typedef struct ScreenScratchState {
    ScreenScratchRecord records[SCREEN_CACHE_SLOTS]; // 0x000
#if !defined(_WIN64)
    int nStreetSlot; // 0x318
#endif
    void *pAllocation; // 0x31c
#if !defined(_WIN64)
    int nPostcardSlot; // 0x320
#endif
} ScreenScratchState;
#pragma pack(pop)
#if defined(_WIN64)
STATIC_ASSERT(sizeof(ScreenScratchRecord) == 0x60 && offsetof(ScreenScratchRecord, pFrame) == 0x08 && offsetof(ScreenScratchRecord, szName) == 0x10, ScreenScratchRecordSize);
STATIC_ASSERT(sizeof(ScreenScratchState) == 0x368 && offsetof(ScreenScratchState, pAllocation) == 0x360, ScreenScratchStateSize);
#else
STATIC_ASSERT(sizeof(ScreenScratchRecord) == 0x58, ScreenScratchRecordSize);
STATIC_ASSERT(sizeof(ScreenScratchState) == 0x324, ScreenScratchStateSize);
#endif
