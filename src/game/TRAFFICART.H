#ifndef RR_TRAFFICART_H
#define RR_TRAFFICART_H

#include "ANIMLOOK.H"

// The last traffic id pair immediately precedes the 15 CANS/ANIM pairs.
// LoadCourseTrafficArt @ 0x004465f0 reads the preceding pair's first word when
// a CANS lookup fails, including the Car2 tag for type zero. Keep the adjacency.
extern DWORD g_TrafficAnimRequestCar2[16][2];
#if defined(_WIN64)
extern AnimChunkPair g_aTrafficArtRecords[15];
#else
#define g_aTrafficArtRecords (g_TrafficAnimRequestCar2 + 1)
#endif
extern char g_nTrafficTypeCount;
extern void *g_pTrafficArchive;
extern int g_TrafficAnimRequestCars[2], g_TrafficAnimRequestCar1[2];

#pragma pack(push, 1)
typedef struct TrafficAnimFrame {
    AnimFrame frame;               // 0x00
#if defined(_WIN64)
    BYTE _pad18[0x20 - 0x18];      // 0x14 .. 0x1f, between 20-byte frame records
#else
    BYTE _pad14[0x20 - 0x14];      // 0x14 .. 0x1f, between 20-byte frame records
#endif
} TrafficAnimFrame;
#pragma pack(pop)
STATIC_ASSERT(sizeof(TrafficAnimFrame) == 0x20, TrafficAnimFrameSize);

extern TrafficAnimFrame g_aTrafficAnimFrames[45];
extern AnimFrame *g_aTrafficAnimSlotTriples[15][3];
extern AnimFrame **g_apTrafficAnimSlots[15];
extern DWORD g_adwTrafficTypeFlags[15];
void LoadCourseTrafficArt(void); // 0x004465f0

#endif
