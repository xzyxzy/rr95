#include "TRAFFICART.H"
#include "MENU.H"
#include "TRAFFICBUILD.H"
#include "TRAFFICVIEW.H"
#include "RECORDS.H"

#include "RACESELECT.H"
extern BYTE g_bHiResCars, g_bPreferVxdAllocation;
extern char *g_CourseDataNames[COURSE_COUNT];
DWORD *__fastcall LoadTaggedChunk(DWORD dwTag, int nId, DWORD nFlags);
struct IndexedArchive;
struct IndexedArchive *__fastcall LoadPreparedArchive(const char *, BYTE bPreferVxd);
char *__fastcall BuildAssetPath(const char *pszDir, const char *pszName, const char *pszExt);
struct AnimShape;
void __fastcall FixupDataPointers(struct AnimShape *);
int __fastcall FixupRelativePointers(DWORD *pChunk);
DWORD __fastcall FreeAssetCache(void *pArchiveNode); // 0x004152a0

// The art requests and sequence tables are defined with the archive/count
// image after the functions, retaining these original declaration positions.
extern int g_TrafficAnimRequestCars[2];
extern int g_TrafficAnimRequestCar1[2];
extern DWORD g_TrafficAnimRequestCar2[16][2];
extern AnimFrame *g_aTrafficAnimSlotTriples[15][3];
extern AnimFrame **g_apTrafficAnimSlots[15];
// The three path strings are pooled literals in LoadCourseTrafficArt, not named
// arrays. Their four-byte COMDAT alignment matches 0x00474f24/0x00474f30/0x00474f40.
// Do not retain obsolete extern arrays here: the three added symbols change the
// loader's ESI/EDI allocation and ClearTrafficArtSlots' comparison operand order.
extern TrafficAnimFrame g_aTrafficAnimFrames[45];
extern DWORD g_adwTrafficTypeFlags[15];

// LoadCourseTrafficArt @ 0x004465f0 -- __cdecl, no arguments.
// Tries high then low resolution .CAR data. ANIM ids advance per type; CANS ids
// advance only when a new chunk exists. A missing CANS reuses the preceding pair's first word.
// Retail writes the loaded count only at the first absent ANIM, not at the cap.
// FUNCTION: ROADRASH 0x004465f0
#if !defined(_WIN64)
void LoadCourseTrafficArt(void)
{
    const char *pszPath = 0;
    const char *pszCourse = g_CourseDataNames[(signed char)g_bCurrentCourseIndex];
    signed char bType;
    signed char bCans;

    if (g_bHiResCars) pszPath = BuildAssetPath("Data/Cars/Hi", pszCourse, ".CAR");
    if (!pszPath) pszPath = BuildAssetPath("Data/Cars/", pszCourse, ".CAR");
    bType = 0;
    if (!pszPath) return;
    g_pTrafficArchive = LoadPreparedArchive(pszPath, g_bPreferVxdAllocation);
    if (!g_pTrafficArchive) return;

    bCans = 0;
    do {
        int nType = bType;
        DWORD *pAnim = LoadTaggedChunk(ANIM_TAG_ANIM, nType + 1, 8);
        DWORD *pCans;

        if (!pAnim) {
            g_nTrafficTypeCount = bType;
            return;
        }
        g_aTrafficArtRecords[nType][1] = (DWORD)pAnim;
        if (*pAnim == ANIM_TAG_RRAN) FixupDataPointers((struct AnimShape *)pAnim);
        else if (*pAnim == ANIM_TAG_OFSS) FixupRelativePointers(pAnim);
        pCans = LoadTaggedChunk(ANIM_TAG_CANS, bCans + 1, 8);
        if (!pCans) {
            g_aTrafficArtRecords[nType][0] = g_TrafficAnimRequestCar2[nType][0];
        } else {
            g_aTrafficArtRecords[nType][0] = (DWORD)pCans;
            bCans++;
        }
        if (!BuildAnimTableFromIdList((AnimChunkPair *)g_aTrafficArtRecords[nType], g_TrafficAnimRequestCars, g_apTrafficAnimSlots[nType][0], 1)) {
            *(DWORD *)g_apTrafficAnimSlots[nType][0] = (DWORD)-1;
        }
        if (!BuildAnimTableFromIdList((AnimChunkPair *)g_aTrafficArtRecords[nType], g_TrafficAnimRequestCar1, g_apTrafficAnimSlots[nType][1], 1)) {
            *(DWORD *)g_apTrafficAnimSlots[nType][1] = (DWORD)-1;
        }
        if (!BuildAnimTableFromIdList((AnimChunkPair *)g_aTrafficArtRecords[nType], (const int *)g_TrafficAnimRequestCar2[0], g_apTrafficAnimSlots[nType][2], 1)) {
            *(DWORD *)g_apTrafficAnimSlots[nType][2] = (DWORD)-1;
        }
        ResolveAnimFrameCel((AnimChunkPair *)g_aTrafficArtRecords[nType], 0, 0, &g_adwTrafficTypeFlags[nType]);
    } while (++bType < 15);
}
#endif

// GetTrafficVehicleFlags @ 0x00446790 -- __fastcall(CL = signed traffic art index), flags in EAX.
// FUNCTION: ROADRASH 0x00446790
DWORD __fastcall GetTrafficVehicleFlags(char bType)
{
    return g_adwTrafficTypeFlags[bType];
}

// ClearTrafficArtSlots @ 0x004467a0 -- no arguments, declared __cdecl.
// Zeroes each loaded slot's pair (second word first) under a signed byte
// counter, then releases the .CAR archive node without clearing its pointer.
// FUNCTION: ROADRASH 0x004467a0
#if defined(_WIN64)
void __fastcall InitializeTrafficVehicleAnim(AnimChannel *pChannel, signed char bType) {
    if (bType < 0 || bType >= g_nTrafficTypeCount) return; pChannel->chunks = g_aTrafficArtRecords[(unsigned)bType];
#else
void ClearTrafficArtSlots(void)
{
    char i;

    for (i = 0; i < g_nTrafficTypeCount; i++) {
        g_aTrafficArtRecords[i][1] = 0;
        g_aTrafficArtRecords[i][0] = 0;
    }
    FreeAssetCache(g_pTrafficArchive);
}

// InitializeTrafficVehicleAnim @ 0x004467e0 -- __fastcall(ECX = channel, DL = signed car type); resets and ticks the selected channel.
// FUNCTION: ROADRASH 0x004467e0
void __fastcall InitializeTrafficVehicleAnim(AnimChannel *pChannel, signed char bType)
{
    pChannel->chunks = *(AnimChunkPair *)g_aTrafficArtRecords[bType];
#endif
    pChannel->ppSequences = g_apTrafficAnimSlots[bType];
    SetRiderAnimSequence(pChannel, -1);
    SetRiderAnimNext(pChannel, -1);
    pChannel->pFrame = 0;
    TickAnimSequenceState(pChannel);
}

// DrawTrafficVehicleSprite @ 0x00446830 -- __fastcall(ECX = traffic vehicle, EDX = tile view).
// X divides toward zero but Y shifts toward negative infinity; the quad is drawn at SPRITE_SCALE_TRAFFIC with clipping on.
// FUNCTION: ROADRASH 0x00446830
void __fastcall DrawTrafficVehicleSprite(struct Entity *pEntity, struct TileView *pView)
{
    SelectRacerAnimFrame(pEntity, pView);
    if (pEntity->pSpriteShape) {
        EmitTrackSpriteQuad(pView, (struct SpriteState *)&pEntity->pSpriteShape, SPRITE_SCALE_TRAFFIC,
                            pEntity->nDrawLane / 256,
                            pEntity->nDrawRise >> 8,
                            pEntity->nDrawZ, 1);
    }
}

// Native traffic-art allocation. LoadCourseTrafficArt @ 0x004465f0 and
// ClearTrafficArtSlots @ 0x004467a0 own the archive; the signed type count also
// has traffic-spawn readers. Keep the definitions after the functions and ahead
// of the art requests, preserving their image order and earlier declarations.
// GLOBAL: ROADRASH 0x00474d88
char g_nTrafficTypeCount = 0;
// GLOBAL: ROADRASH 0x00474d8c
void *g_pTrafficArchive = 0;

// Unreferenced image string following g_pTrafficArchive; no loader use is known.
// GLOBAL: ROADRASH 0x00474d90
char DAT_00474d90[] = "Car.Opt";

// Unreferenced zero word after the image string; nothing reads it.
// GLOBAL: ROADRASH 0x00474d98
int DAT_00474d98 = 0;

// GLOBAL: ROADRASH 0x00474da0
int g_TrafficAnimRequestCars[2] = { 0x43617273, 0x100 };
// GLOBAL: ROADRASH 0x00474da8
int g_TrafficAnimRequestCar1[2] = { 0x43617231, 0x100 };
// GLOBAL: ROADRASH 0x00474db0
DWORD g_TrafficAnimRequestCar2[16][2] = { { 0x43617232, 0x100 } };

// Three sequences per traffic type.
// GLOBAL: ROADRASH 0x00474e30
AnimFrame *g_aTrafficAnimSlotTriples[15][3] = {
    { &g_aTrafficAnimFrames[10].frame, &g_aTrafficAnimFrames[2].frame, &g_aTrafficAnimFrames[3].frame },
    { &g_aTrafficAnimFrames[11].frame, &g_aTrafficAnimFrames[31].frame, &g_aTrafficAnimFrames[32].frame },
    { &g_aTrafficAnimFrames[12].frame, &g_aTrafficAnimFrames[41].frame, &g_aTrafficAnimFrames[42].frame },
    { &g_aTrafficAnimFrames[13].frame, &g_aTrafficAnimFrames[0].frame, &g_aTrafficAnimFrames[1].frame },
    { &g_aTrafficAnimFrames[18].frame, &g_aTrafficAnimFrames[14].frame, &g_aTrafficAnimFrames[15].frame },
    { &g_aTrafficAnimFrames[19].frame, &g_aTrafficAnimFrames[37].frame, &g_aTrafficAnimFrames[38].frame },
    { &g_aTrafficAnimFrames[20].frame, &g_aTrafficAnimFrames[8].frame, &g_aTrafficAnimFrames[9].frame },
    { &g_aTrafficAnimFrames[21].frame, &g_aTrafficAnimFrames[35].frame, &g_aTrafficAnimFrames[36].frame },
    { &g_aTrafficAnimFrames[22].frame, &g_aTrafficAnimFrames[43].frame, &g_aTrafficAnimFrames[44].frame },
    { &g_aTrafficAnimFrames[23].frame, &g_aTrafficAnimFrames[6].frame, &g_aTrafficAnimFrames[7].frame },
    { &g_aTrafficAnimFrames[24].frame, &g_aTrafficAnimFrames[16].frame, &g_aTrafficAnimFrames[17].frame },
    { &g_aTrafficAnimFrames[25].frame, &g_aTrafficAnimFrames[33].frame, &g_aTrafficAnimFrames[34].frame },
    { &g_aTrafficAnimFrames[26].frame, &g_aTrafficAnimFrames[39].frame, &g_aTrafficAnimFrames[40].frame },
    { &g_aTrafficAnimFrames[29].frame, &g_aTrafficAnimFrames[4].frame, &g_aTrafficAnimFrames[5].frame },
    { &g_aTrafficAnimFrames[30].frame, &g_aTrafficAnimFrames[27].frame, &g_aTrafficAnimFrames[28].frame }
};
// GLOBAL: ROADRASH 0x00474ee8
AnimFrame **g_apTrafficAnimSlots[15] = {
    g_aTrafficAnimSlotTriples[0], g_aTrafficAnimSlotTriples[1], g_aTrafficAnimSlotTriples[2], g_aTrafficAnimSlotTriples[3], g_aTrafficAnimSlotTriples[4],
    g_aTrafficAnimSlotTriples[5], g_aTrafficAnimSlotTriples[6], g_aTrafficAnimSlotTriples[7], g_aTrafficAnimSlotTriples[8], g_aTrafficAnimSlotTriples[9],
    g_aTrafficAnimSlotTriples[10], g_aTrafficAnimSlotTriples[11], g_aTrafficAnimSlotTriples[12], g_aTrafficAnimSlotTriples[13], g_aTrafficAnimSlotTriples[14]
};
