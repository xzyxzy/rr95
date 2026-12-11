#if defined(_WIN64)
#include "../../compat/race_finish_entry.h"
#endif
// Uninitialized globals, in retail's order.
#include <windows.h>

// OBJSCHED.C's private record, repeated here deliberately: extracting its type
// into an included header changes six of that unit's VC4 function matches.
#if defined(_WIN64)
#include "../RECORDS.H"
#else
#pragma pack(push, 1)
typedef struct RaceFinishEntry {
    struct Rider *pRacer;  // 0x00
    int nFrame;            // 0x04, real or projected finish frame
} RaceFinishEntry;
#pragma pack(pop)
#endif
// C89 compile-time size check; do not add a header to OBJSCHED.C for this private type.
#if defined(_WIN64)
typedef char CommonRaceFinishEntrySize[(sizeof(RaceFinishEntry) == 0x10) ? 1 : -1];
#else
typedef char CommonRaceFinishEntrySize[(sizeof(RaceFinishEntry) == 0x08) ? 1 : -1];
#endif
enum { RACE_FINISH_SLOTS = 15 };

// GLOBAL: ROADRASH 0x004c3e10
RaceFinishEntry g_aRaceFinishOrder[RACE_FINISH_SLOTS];
// CalculateRaceStandings @ 0x00437990 stops here, after 15 records. Nothing refers to these 8 bytes, so the
// Makefile's COMMON_KEEP keeps them.
// GLOBAL: ROADRASH 0x004c3e88
BYTE DAT_004c3e88[8];
// ProcessAudioEvents @ 0x004351f0 reaches 0x004c3f50, inside this body, as the sound table minus 0x110.
// GLOBAL: ROADRASH 0x004c3e90
#if defined(_WIN64)
struct Entity g_SyntheticCollisionBody;
#else
int g_SyntheticCollisionBody[0x1a8 / 4];
#endif
