#ifndef RR_RACEINIT_H
#define RR_RACEINIT_H

#include <windows.h>

#ifndef STATIC_ASSERT
#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
#define STATIC_ASSERT(cond, name) _Static_assert(cond, #name)
#else
#define STATIC_ASSERT(cond, name) typedef char name[(cond) ? 1 : -1]
#endif
#endif

#include "SESSIONROSTER.H"
enum { BIKE_SPEC_COUNT = 15, RACER_SEGMENT_COUNT = 128 };

typedef struct RacerStart {
    int nRoadX;                   // 0x00
    DWORD dwRoadPos;              // 0x04, bits 8..14 select the track segment
} RacerStart;

typedef struct RosterEntry {
    int nKind;                    // 0x00, -1 remote player, 1 computer rider
    char bClient;                 // 0x04
    char bRacer;                  // 0x05
    BYTE _pad06[2];               // 0x06
} RosterEntry;

// Handling block shared by a SPEC chunk and the bike at +0x1c4.
typedef struct BikeHandling {
    int an[0x4c];
} BikeHandling;

// SPEC chunk for one bike type.
typedef struct BikeSpec {
    BYTE bClass;                  // 0x00
    BYTE _pad01[3];               // 0x01
    int nBounceSpeed;             // 0x04
    int nContactSlack;            // 0x08
    int nBounceScale;             // 0x0c
    int nGravity;                 // 0x10
    int nRiseLimit;               // 0x14
    int nMass;                    // 0x18
    BikeHandling handling;        // 0x1c, copied to bike +0x1c4
    DWORD adwNitro[6];            // 0x14c, published by PublishNitroParamsToGlobals
} BikeSpec;

STATIC_ASSERT(sizeof(RacerStart) == 0x08, RacerStartSize);
STATIC_ASSERT(sizeof(RosterEntry) == 0x08, RosterEntrySize);
STATIC_ASSERT(sizeof(BikeSpec) == 0x164, BikeSpecSize);

extern BikeSpec *g_apBikeTypeSpecChunks[BIKE_SPEC_COUNT]; // bss/RACERSBSS.CPP

void InitializeRace(void);                                                              // 0x00405600
struct Racer *__fastcall CreateBikeRiderPair(BYTE *pBikeTemplate, BYTE *pRiderTemplate, BYTE *pOwner,
                                         int nRoadX, int nKind, char bRacer, BYTE bSlot); // 0x00405990
void __fastcall InitializeRacerState(struct Racer *pRacer);                                     // 0x00405c80
void __fastcall SetupOpponentAI(struct Rider *pRider, int nStyle, int nRoadX, char bRacer);     // 0x00407990
void __fastcall BuildRosterTable(RosterEntry *pRoster);                                 // 0x004317a0
void ClearCopInWorldBits(void);                                                         // 0x00431920

#endif
