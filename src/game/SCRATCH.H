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

#pragma pack(push, 1)
typedef struct ScreenScratchRecord {
    int nRank; // 0x00
    void *pFrame; // 0x04
    char szName[0x58 - 8]; // 0x08
} ScreenScratchRecord;

typedef struct ScreenScratchState {
    ScreenScratchRecord records[SCREEN_CACHE_SLOTS]; // 0x000
    int nStreetSlot; // 0x318
    void *pAllocation; // 0x31c
    int nPostcardSlot; // 0x320
} ScreenScratchState;
#pragma pack(pop)
STATIC_ASSERT(sizeof(ScreenScratchRecord) == 0x58, ScreenScratchRecordSize);
STATIC_ASSERT(sizeof(ScreenScratchState) == 0x324, ScreenScratchStateSize);
