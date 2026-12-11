#include "../compat/course_runtime_native.h"
#if defined(_WIN64)
#include "../compat/course_assets_native.h"
#endif
#include "ASSETTAB.H"
#include "RENDERREC.H"
#include "RENDERVIEW.H"

enum { ROADSIDE_CEL_FIRST = 16, CEL_FLAG_ROADSIDE = 0x20 };

extern char *g_CourseDataNames[5];
// InitializeGlobalAssets @ 0x00441770 is the sole reader. The named array
// precedes this file's path literals in the native image, after the asset tables.
// GLOBAL: ROADRASH 0x0046e0dc
char g_szGlobalArchiveName[] = "Global";
extern struct TileNode *g_pCourseTree;

#include "RACESELECT.H"
extern AssetTableEntry g_aCelAssetTable[15];      // 0x0046dfb0, below
extern BYTE g_bPreferVxdAllocation;               // 0x004753cc, GAMEFREE.C
extern void *g_pGlobalRscArchive;                        // GLOBAL.RSC node, below
extern DWORD g_nResourceOpenError;                // 0x004c5d84, common/TEXVIEWCOMMON.C
extern struct RenderNode *g_pRoadsideFillCel, *g_pTerrainStripCel; // roadside CEL pair, common/TEXVIEWCOMMON.C

struct RenderNode *__fastcall ParseDataChunks(DWORD *pChunk, DWORD *pPaletteOut); // 0x0040b800
int LoadBikerSpriteData(void);                                          // 0x00410160
struct IndexedArchive;
struct IndexedArchive *__fastcall LoadPreparedArchive(const char *pszPath, BYTE bPreferVxd); // 0x00414f90
DWORD *__fastcall LoadTaggedChunk(DWORD dwTag, int nId, DWORD dwFlags);                   // 0x004153a0
char *__fastcall BuildAssetPath(const char *pszDirectory, const char *pszName,
                               const char *pszExtension);              // 0x00443380
void LoadRacerAnimations(void);                                        // 0x00445a60
struct TileNode *FinalizeCourseTree(void);                              // 0x00448030
int __fastcall ReleaseGameResources(int nCode);                         // 0x00448080
void __fastcall FixupDataPointers(struct AnimShape *pChunk);                       // 0x0044a200
void LoadRoadsideCelPair(void);                                         // 0x00441870
// InitializeGlobalAssets @ 0x00441770 -- no arguments, declared __cdecl.
// Opens GLOBAL.RSC (fatal on failure), loads the racer animations and the roadside CEL pair,
// opens, parses and publishes every table chunk not yet loaded, then loads the biker sprites.
// FUNCTION: ROADRASH 0x00441770
void InitializeGlobalAssets(void)
{
    char *pszPath;
#if defined(_WIN64)
    int error; if (g_pGlobalRscArchive) ShutdownGlobalAssets();
#else
    int i;
#endif

    pszPath = BuildAssetPath("Data/", g_szGlobalArchiveName, ".RSC");
#if defined(_WIN64)
    g_pGlobalRscArchive = pszPath ? LoadPreparedArchive(pszPath, g_bPreferVxdAllocation) : 0;
#else
    g_pGlobalRscArchive = LoadPreparedArchive(pszPath, g_bPreferVxdAllocation);
#endif
    if (!g_pGlobalRscArchive) {
#if defined(_WIN64)
        ReleaseGameResources(pszPath ? g_nResourceOpenError : ERROR_FILE_NOT_FOUND); return;
#else
        ReleaseGameResources(g_nResourceOpenError);
#endif
    }
#if defined(_WIN64)
    error = rr95_load_asset_table(g_pGlobalRscArchive, g_aCelAssetTable, 1); if (!error) { LoadRacerAnimations(); error = g_nResourceOpenError; } if (error) { ShutdownGlobalAssets(); g_nResourceOpenError = error; ReleaseGameResources(error); return; }
#else
    LoadRacerAnimations();
#endif
    LoadRoadsideCelPair();
#if !defined(_WIN64)
    if (g_aCelAssetTable[0].ppDest) {
        i = 0;
        do {
            if (!g_aCelAssetTable[i].pParsed) {
                g_aCelAssetTable[i].pResource = LoadTaggedChunk(g_aCelAssetTable[i].dwTag,
                                                                g_aCelAssetTable[i].nIndex + 1,
                                                                ASSET_CHUNK_FLAGS);
                if (!g_aCelAssetTable[i].pResource) {
                    ReleaseGameResources(g_nResourceOpenError);
                } else {
                    g_aCelAssetTable[i].pParsed = g_aCelAssetTable[i].pResource;
                    if (!g_aCelAssetTable[i].pParsed) {
                        ReleaseGameResources(1);
                    }
                }
            }
            i++;
        } while (g_aCelAssetTable[i].ppDest);
    }
    for (i = 0; g_aCelAssetTable[i].ppDest; i++) {
        if (g_aCelAssetTable[i].dwTag == ASSET_TAG_CEL) {
            g_aCelAssetTable[i].pParsed = ParseDataChunks(g_aCelAssetTable[i].pParsed, 0);
            if (!g_aCelAssetTable[i].pParsed) {
                ReleaseGameResources(i + 1);
            }
        } else if (g_aCelAssetTable[i].dwTag == ASSET_TAG_ANIM) {
            FixupDataPointers(g_aCelAssetTable[i].pParsed);
        } else if (g_aCelAssetTable[i].dwTag == ASSET_TAG_PAL) {
            g_aCelAssetTable[i].pParsed = (BYTE *)g_aCelAssetTable[i].pParsed + 0xc;
        }
        *g_aCelAssetTable[i].ppDest = g_aCelAssetTable[i].pParsed;
    }
#endif
    LoadBikerSpriteData();
}

// LoadRoadsideCelPair @ 0x00441870 -- no arguments; parses CEL chunks 16 and 17
// and flags each as roadside art, clearing the slot when its chunk is missing.
// FUNCTION: ROADRASH 0x00441870
void LoadRoadsideCelPair(void)
{
#if defined(_WIN64)
    g_pRoadsideFillCel = rr95_load_roadside_cel(g_pGlobalRscArchive, ROADSIDE_CEL_FIRST, CEL_FLAG_ROADSIDE); g_pTerrainStripCel = rr95_load_roadside_cel(g_pGlobalRscArchive, ROADSIDE_CEL_FIRST + 1, CEL_FLAG_ROADSIDE);
#else
    DWORD *pChunk;

    pChunk = LoadTaggedChunk(ASSET_TAG_CEL, ROADSIDE_CEL_FIRST, ASSET_CHUNK_FLAGS);
    if (pChunk) {
        g_pRoadsideFillCel = ParseDataChunks(pChunk, 0);
        g_pRoadsideFillCel->pSource[3] |= CEL_FLAG_ROADSIDE;
    } else {
        g_pRoadsideFillCel = 0;
    }
    pChunk = LoadTaggedChunk(ASSET_TAG_CEL, ROADSIDE_CEL_FIRST + 1, ASSET_CHUNK_FLAGS);
    if (pChunk) {
        g_pTerrainStripCel = ParseDataChunks(pChunk, 0);
        g_pTerrainStripCel->pSource[3] |= CEL_FLAG_ROADSIDE;
    } else {
        g_pTerrainStripCel = 0;
    }
#endif
}

// TRAFFICLIGHT.C owns the publish slots named by the CEL table; keep the declarations here.
extern void *g_pTrafficLightPoleShape;
extern void *g_apTrafficLightLampShape[3];
// COURSETREE.C owns these exported SGS/NOD slots; retain the loader declarations here.
extern void *g_pCourseSgsChunk;
extern void *g_pCourseNodChunk;
extern void *g_pCrossStreetLeadStripShape;
extern void *g_apCrossStreetRoadShapes[3];
extern void *g_apRoadShapes[3];

extern AssetTableEntry g_aCourseAssetTable[3];

extern AssetTableEntry g_aCelAssetTable[15];

extern void *g_pGlobalRscArchive;
extern void *g_pCourseArchive;

DWORD __fastcall FreeAssetCache(void *pCache); // 0x004152a0
void ClearRacerAnimChunks(void);               // 0x00446030
int ReleaseBikerSpriteData(void);              // 0x00410210

// ShutdownGlobalAssets @ 0x004418f0 -- no arguments, declared __cdecl.
// Forgets every parsed CEL entry so the next race reopens its chunks, clears
// the roadside CEL pair and the racer animation chunks, frees GLOBAL.RSC and
// tail-jumps to the biker sprite release.
// FUNCTION: ROADRASH 0x004418f0
void ShutdownGlobalAssets(void)
{
#if defined(_WIN64)
    rr95_clear_asset_table(g_aCelAssetTable); g_apCrossStreetRoadShapes[1] = 0;
#else
    int i;
#endif

#if !defined(_WIN64)
    if (g_aCelAssetTable[0].pResource) {
        i = 0;
        do {
            if (g_aCelAssetTable[i].pParsed) {
                g_aCelAssetTable[i].pResource = 0;
                g_aCelAssetTable[i].pParsed = 0;
            }
            i++;
        } while (g_aCelAssetTable[i].pResource);
    }
#endif
    g_pRoadsideFillCel = 0;
    g_pTerrainStripCel = 0;
#if defined(_WIN64)
    if (!g_pGlobalRscArchive) return; ClearRacerAnimChunks();
    FreeAssetCache(g_pGlobalRscArchive); g_pGlobalRscArchive = 0;
#else
    ClearRacerAnimChunks();
    FreeAssetCache(g_pGlobalRscArchive);
#endif
    ReleaseBikerSpriteData();
}

// LoadCourseData @ 0x00441940 -- no arguments; EAX = the course tree root.
// Opens Data/Courses/<course>.CRS (fatal on failure), opens its SGS and NOD
// chunks, parses CELs and fixes up ANIMs, publishes each, then finalizes the
// course tree and returns its root, which it keeps in g_pCourseTree.
// FUNCTION: ROADRASH 0x00441940
struct TileNode *LoadCourseData(void)
{
    char *pszPath;
#if defined(_WIN64)
    int error;
#else
    int i;
    int j;
#endif
    if (g_pCourseArchive) FreeCourseData();

    // STRING: ROADRASH 0x0046e0e4
    // STRING: ROADRASH 0x0046e0f4
    pszPath = BuildAssetPath("Data/Courses/", g_CourseDataNames[(signed char)g_bCurrentCourseIndex], ".CRS");
    g_pCourseArchive = pszPath ? LoadPreparedArchive(pszPath, g_bPreferVxdAllocation) : NULL;
    if (!g_pCourseArchive) {
        ReleaseGameResources(pszPath ? g_nResourceOpenError : ERROR_FILE_NOT_FOUND); return NULL;
    }
#if defined(_WIN64)
    error = rr95_load_asset_table(g_pCourseArchive, g_aCourseAssetTable, 0); if (error) { FreeCourseData(); g_nResourceOpenError = error; ReleaseGameResources(error); return 0;
#else
    if (g_aCourseAssetTable[0].ppDest) {
        i = 0;
        do {
            if (!g_aCourseAssetTable[i].pParsed) {
                g_aCourseAssetTable[i].pResource = LoadTaggedChunk(g_aCourseAssetTable[i].dwTag,
                                                                   g_aCourseAssetTable[i].nIndex + 1,
                                                                   ASSET_CHUNK_FLAGS);
                if (g_aCourseAssetTable[i].pResource) {
                    g_aCourseAssetTable[i].pParsed = g_aCourseAssetTable[i].pResource;
                }
            }
            i++;
        } while (g_aCourseAssetTable[i].ppDest);
    }
    for (j = 0; g_aCourseAssetTable[j].ppDest; j++) {
        if (g_aCourseAssetTable[j].pParsed) {
            if (g_aCourseAssetTable[j].dwTag == ASSET_TAG_CEL) {
                g_aCourseAssetTable[j].pParsed = ParseDataChunks(g_aCourseAssetTable[j].pParsed, 0);
                if (!g_aCourseAssetTable[j].pParsed) {
                    ReleaseGameResources(j + 1);
                }
            } else if (g_aCourseAssetTable[j].dwTag == ASSET_TAG_ANIM) {
                FixupDataPointers(g_aCourseAssetTable[j].pParsed);
            }
            *g_aCourseAssetTable[j].ppDest = g_aCourseAssetTable[j].pParsed;
        }
#endif
    }
    g_pCourseTree = FinalizeCourseTree(); if (!g_pCourseTree) { DWORD status = g_nResourceOpenError; FreeCourseData(); g_nResourceOpenError = status; ReleaseGameResources(status); } return g_pCourseTree;
}

// FreeCourseData @ 0x00441a20 -- no arguments, declared __cdecl.
// The same walk over the course table, then a tail JMP releasing the .CRS node.
// FUNCTION: ROADRASH 0x00441a20
void FreeCourseData(void)
{
    int i; rr95_release_course_runtime();

    if (g_aCourseAssetTable[0].ppDest) {
        i = 0;
        do {
            *g_aCourseAssetTable[i].ppDest = NULL;
            g_aCourseAssetTable[i].pResource = NULL;
            g_aCourseAssetTable[i].pParsed = NULL;
            i++;
        } while (g_aCourseAssetTable[i].ppDest);
    }
    if (g_pCourseArchive) FreeAssetCache(g_pCourseArchive); g_pCourseArchive = NULL;
}
