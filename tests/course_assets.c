/* Run the imported asset-table owners and loader. Archive/image parsers are
 * controlled dependencies; this tests native table strides, publication and reuse. */
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/game/ASSETTAB.H"
#include "../src/game/ARCHIVE.H"
#include "../src/game/RENDERREC.H"
#include "../src/game/RENDERVIEW.H"
#if defined(_WIN64)
#include "archive_native.h"
#include "animation_archive_native.h"
#include "cel_native.h"
#endif

#define REQUIRE(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); exit(1); } } while (0)

extern AssetTableEntry g_aCelAssetTable[15], g_aCourseAssetTable[3];
extern void *g_pCrossStreetLeadStripShape;
extern char *g_CourseDataNames[5];
struct TileNode *g_pCourseTree;
void *g_pCourseSgsChunk, *g_pCourseNodChunk;
void *g_apRoadShapes[3], *g_apCrossStreetRoadShapes[3];
void *g_pTrafficLightPoleShape, *g_apTrafficLightLampShape[3];
void *g_pGlobalRscArchive, *g_pCourseArchive;
struct RenderNode *g_pRoadsideFillCel, *g_pTerrainStripCel;
BYTE g_bPreferVxdAllocation;
DWORD g_nResourceOpenError;
char g_abRaceSelection[2];

struct Fixture {
    struct RenderNode nodes[18];
    DWORD chunks[18][8], palette[8], animation[8], sgs[8], nod[8], tree[8];
    struct IndexedArchive archives[2];
};
static struct Fixture *fixture;
static BYTE *fixture_base;
static unsigned reads, parses, anim_fixups, archive_opens, archive_closes, biker_loads, biker_releases;
static int missing_roadside, missing_sgs;
static char asset_path[128];

void InitializeGlobalAssets(void);
void ShutdownGlobalAssets(void);
struct TileNode *LoadCourseData(void);
void FreeCourseData(void);
struct AnimShape;

char *__fastcall BuildAssetPath(const char *directory, const char *name, const char *extension)
{
    REQUIRE(snprintf(asset_path, sizeof(asset_path), "%s%s%s", directory, name, extension) > 0);
    return asset_path;
}

struct IndexedArchive *__fastcall LoadPreparedArchive(const char *path, BYTE prefer_vxd)
{
    (void)prefer_vxd;
    ++archive_opens;
    if (!strcmp(path, "Data/Global.RSC")) return &fixture->archives[0];
    REQUIRE(!strcmp(path, "Data/Courses/Napa.CRS"));
    return &fixture->archives[1];
}

DWORD *__fastcall LoadTaggedChunk(DWORD tag, int id, DWORD flags)
{
    ++reads;
    REQUIRE(flags == ASSET_CHUNK_FLAGS);
    if (tag == ASSET_TAG_CEL) {
        REQUIRE(id > 0 && id < 18);
        if (missing_roadside && id == 17) return NULL;
        return fixture->chunks[id];
    }
    if (tag == ASSET_TAG_SGS) { REQUIRE(id == 1); return missing_sgs ? NULL : fixture->sgs; }
    if (tag == ASSET_TAG_NOD) { REQUIRE(id == 1); return fixture->nod; }
    if (tag == ASSET_TAG_PAL) { REQUIRE(id == 1); return fixture->palette; }
    REQUIRE(tag == ASSET_TAG_ANIM && id == 2);
    return fixture->animation;
}

struct RenderNode *__fastcall ParseDataChunks(DWORD *chunk, DWORD *palette)
{
    unsigned i;
    REQUIRE(!palette);
    ++parses;
    for (i = 1; i < 18; ++i) {
        if (chunk == fixture->chunks[i]) {
            fixture->nodes[i].pSource = chunk;
            return &fixture->nodes[i];
        }
    }
    REQUIRE(0 && "unexpected CEL chunk");
    return NULL;
}

#if defined(_WIN64)
static struct ResourceEntry loaded[20];
struct RenderNode *g_pDefaultRenderTemplate;

struct ResourceEntry *rr95_archive_prepared_entry(struct IndexedArchive *archive, DWORD tag, int id)
{
    struct ResourceEntry *entry;
    DWORD *data = LoadTaggedChunk(tag, id, ASSET_CHUNK_FLAGS);
    if (archive == &fixture->archives[0]) {
        REQUIRE(id > 0 && id < 18 && tag != ASSET_TAG_NOD && tag != ASSET_TAG_SGS);
        entry = &loaded[id];
    } else {
        REQUIRE(archive == &fixture->archives[1] && id == 1 && (tag == ASSET_TAG_NOD || tag == ASSET_TAG_SGS));
        entry = &loaded[tag == ASSET_TAG_SGS ? 18 : 19];
    }
    g_nResourceOpenError = data ? 0 : RR95_ARCHIVE_ENTRY_MISSING;
    if (!data) return NULL;
    entry->pPayload = data;
    entry->nSize = 32;
    return entry;
}

void *rr95_animation_entry(struct ResourceEntry *entry)
{
    REQUIRE(entry && entry->pPayload == fixture->animation && entry->nSize == 32);
    ++anim_fixups;
    return fixture->animation;
}

struct RR95Cel *rr95_cel_decode(const void *data, size_t size)
{
    REQUIRE(size == 32);
    return (struct RR95Cel *)ParseDataChunks((DWORD *)data, NULL);
}
struct RenderNode *rr95_cel_node(struct RR95Cel *cel) { return (struct RenderNode *)cel; }
void rr95_cel_destroy(void *cel) { REQUIRE(cel); }
void rr95_cel_set_frame_flags(struct RR95Cel *cel, DWORD flags)
{
    ((struct RenderNode *)cel)->pSource[3] |= flags;
}
#endif

void __fastcall FixupDataPointers(struct AnimShape *shape)
{
    REQUIRE((void *)shape == fixture->animation);
    ++anim_fixups;
}

void LoadRacerAnimations(void) {}
void ClearRacerAnimChunks(void) {}
int LoadBikerSpriteData(void) { ++biker_loads; return 0; }
int ReleaseBikerSpriteData(void) { ++biker_releases; return 0; }
int __fastcall ReleaseGameResources(int code) { (void)code; REQUIRE(0 && "unexpected asset failure"); return 0; }
struct TileNode *FinalizeCourseTree(void) { return (struct TileNode *)fixture->tree; }
/* This fixture controls finalization; course_runtime exercises the owned bridge. */
void rr95_release_course_runtime(void) {}
DWORD __fastcall FreeAssetCache(void *archive)
{
    REQUIRE(archive == &fixture->archives[0] || archive == &fixture->archives[1]);
#if defined(_WIN64)
    if (archive == &fixture->archives[0]) {
        REQUIRE(!g_pRoadsideFillCel && !g_pTerrainStripCel && !g_apCrossStreetRoadShapes[1]);
        for (unsigned i = 0; g_aCelAssetTable[i].ppDest; ++i) REQUIRE(!*g_aCelAssetTable[i].ppDest);
        for (unsigned i = 1; i < 18; ++i) {
            struct ResourceEntry *entry = &loaded[i];
            if (entry->pReleaseDerived) entry->pReleaseDerived(entry->pDerived);
            *entry = (struct ResourceEntry){0};
        }
    } else memset(&loaded[18], 0, 2 * sizeof(*loaded));
#endif
    ++archive_closes;
    return 0;
}

static void initialize_fixture(void)
{
    size_t size = sizeof(*fixture) + 64;
    unsigned i;
#if defined(__x86_64__)
    for (i = 0; i < 64 && !fixture_base; ++i) {
        uintptr_t hint = (uintptr_t)UINT64_C(0x789a000000) + ((uintptr_t)i << 20);
        fixture_base = VirtualAlloc((void *)hint, size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    }
    REQUIRE(fixture_base && (uintptr_t)fixture_base > UINT32_MAX);
    REQUIRE((uintptr_t)g_aCelAssetTable[0].ppDest > UINT32_MAX);
#else
    (void)i;
    fixture_base = malloc(size);
    REQUIRE(fixture_base);
#endif
    memset(fixture_base, 0xa5, size);
    fixture = (struct Fixture *)(fixture_base + 32);
    memset(fixture, 0, sizeof(*fixture));
}

static void global_assets(void)
{
    void **destinations[] = {
        &g_apRoadShapes[0], &g_apRoadShapes[1], &g_apRoadShapes[2],
        &g_apCrossStreetRoadShapes[0], &g_apCrossStreetRoadShapes[2],
        &g_CrossStreetSurfaceShapes.pIntersectionRoadShape, &g_pCrossStreetLeadStripShape,
        &g_CrossStreetSurfaceShapes.apStripShapeTable[0], &g_CrossStreetSurfaceShapes.apStripShapeTable[1],
        &g_CrossStreetSurfaceShapes.apStripShapeTable[2], &g_pTrafficLightPoleShape,
        &g_apTrafficLightLampShape[0], &g_apTrafficLightLampShape[1], &g_apTrafficLightLampShape[2]
    };
    unsigned i, before_reads = reads, before_parses = parses;
    for (i = 0; i < 14; ++i) {
        REQUIRE(g_aCelAssetTable[i].ppDest == destinations[i]);
        REQUIRE(g_aCelAssetTable[i].dwTag == ASSET_TAG_CEL && g_aCelAssetTable[i].nIndex == (int)i);
    }
    REQUIRE(!g_aCelAssetTable[14].ppDest);
    InitializeGlobalAssets();
    REQUIRE(!strcmp(asset_path, "Data/Global.RSC") && g_pGlobalRscArchive == &fixture->archives[0]);
    REQUIRE(reads == before_reads + 16 && parses == before_parses + 16);
    for (i = 0; i < 14; ++i) {
        REQUIRE(*destinations[i] == &fixture->nodes[i + 1]);
        REQUIRE(g_aCelAssetTable[i].pResource == fixture->chunks[i + 1]);
        REQUIRE(g_aCelAssetTable[i].pParsed == &fixture->nodes[i + 1]);
    }
    REQUIRE(!g_CrossStreetSurfaceShapes.pUnused);
    REQUIRE(g_pRoadsideFillCel == &fixture->nodes[16] && g_pTerrainStripCel == &fixture->nodes[17]);
    REQUIRE((fixture->chunks[16][3] & 0x20) && (fixture->chunks[17][3] & 0x20));
    ShutdownGlobalAssets();
    REQUIRE(!g_pRoadsideFillCel && !g_pTerrainStripCel);
    for (i = 0; i < 15; ++i) REQUIRE(!g_aCelAssetTable[i].pParsed && !g_aCelAssetTable[i].pResource);
}

static void alternate_tags(void)
{
    g_aCelAssetTable[0].dwTag = ASSET_TAG_PAL;
    g_aCelAssetTable[1].dwTag = ASSET_TAG_ANIM;
    missing_roadside = 1;
    InitializeGlobalAssets();
    REQUIRE(g_apRoadShapes[0] == (BYTE *)fixture->palette + 12);
    REQUIRE(g_apRoadShapes[1] == fixture->animation && anim_fixups == 1);
    REQUIRE(g_pRoadsideFillCel == &fixture->nodes[16] && !g_pTerrainStripCel);
    ShutdownGlobalAssets();
    g_aCelAssetTable[0].dwTag = g_aCelAssetTable[1].dwTag = ASSET_TAG_CEL;
    missing_roadside = 0;
}

static void course_assets(void)
{
    unsigned i;
    g_abRaceSelection[1] = 3;
    REQUIRE(!strcmp(g_CourseDataNames[3], "Napa"));
    REQUIRE(LoadCourseData() == (struct TileNode *)fixture->tree);
    REQUIRE(g_pCourseTree == (struct TileNode *)fixture->tree);
    REQUIRE(g_pCourseSgsChunk == fixture->sgs && g_pCourseNodChunk == fixture->nod);
    REQUIRE(g_pCourseArchive == &fixture->archives[1]);
    FreeCourseData();
    for (i = 0; i < 3; ++i) REQUIRE(!g_aCourseAssetTable[i].pResource && !g_aCourseAssetTable[i].pParsed);
    g_pCourseSgsChunk = g_pCourseNodChunk = NULL;
    missing_sgs = 1;
    REQUIRE(LoadCourseData() == (struct TileNode *)fixture->tree);
    REQUIRE(!g_pCourseSgsChunk && g_pCourseNodChunk == fixture->nod);
    FreeCourseData();
#if defined(__x86_64__)
    for (i = 0; i < 3; ++i) REQUIRE(!g_aCourseAssetTable[i].pResource && !g_aCourseAssetTable[i].pParsed);
#else
    /* The retained x86 walk stops at the first missing resource. Native cleanup
     * uses the destination sentinel so later entries cannot keep stale cache pointers. */
    REQUIRE(g_aCourseAssetTable[1].pParsed == fixture->nod);
    g_aCourseAssetTable[1].pResource = g_aCourseAssetTable[1].pParsed = NULL;
#endif
    missing_sgs = 0;
}

int main(void)
{
    unsigned i;
    REQUIRE(sizeof(AssetTableEntry) == 3 * sizeof(void *) + 8);
    REQUIRE(sizeof(struct CrossStreetShapes) == 5 * sizeof(void *));
    initialize_fixture();
    global_assets(); global_assets(); alternate_tags(); course_assets();
    REQUIRE(archive_opens == 5 && archive_closes == 5 && biker_loads == 3 && biker_releases == 3);
    for (i = 0; i < 32; ++i) {
        REQUIRE(fixture_base[i] == 0xa5);
        REQUIRE(fixture_base[32 + sizeof(*fixture) + i] == 0xa5);
    }
#if defined(__x86_64__)
    REQUIRE(VirtualFree(fixture_base, 0, MEM_RELEASE));
#else
    free(fixture_base);
#endif
    puts("Imported course asset tables, native pointer publication, CEL/PAL/ANIM paths and reloads passed.");
    return 0;
}
