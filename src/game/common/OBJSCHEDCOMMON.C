// OBJSCHED.C's uninitialized globals, in retail's order.
#include <windows.h>
#include "../OBJPOOL.H"
#include "../RACERFLOW.H"
#include "../RACECOLL.H"
#include "../CAMERAFRAME.H"
#include "../RENDERVIEW.H"
#include <stdlib.h>
#include <string.h>
#include "../TILENODE.H"
#include "../RACETRIPLE.H"

#pragma pack(push, 1)
typedef struct RaceResultRow {
    int nBikerId;        // 0x00, -1 for a rider without pStats
    DWORD dwTime;        // 0x04, hundredths of a second
} RaceResultRow;
#pragma pack(pop)
STATIC_ASSERT(sizeof(RaceResultRow) == 0x08, CommonRaceResultRowSize);
enum { RACE_RESULT_ROWS = 4 };

// GLOBAL: ROADRASH 0x004c3cf0
ObjNode *g_pEntityMidBandCursor;
// GLOBAL: ROADRASH 0x004c3d00
RaceResultRow g_aTopFourRaceResults[RACE_RESULT_ROWS];
