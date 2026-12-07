#include "ASSETTAB.H"
#include "RENDERVIEW.H"

extern void *g_pCourseSgsChunk, *g_pCourseNodChunk, *g_pCrossStreetLeadStripShape;
extern void *g_pTrafficLightPoleShape, *g_apTrafficLightLampShape[3], *g_apRoadShapes[3], *g_apCrossStreetRoadShapes[3];

// COURSE.C's course names open this unit: their pooled literals and the name table precede the
// asset tables in retail ("City" and "Napa" pool with RACESTART's copies).
// GLOBAL: ROADRASH 0x0046df58
char *g_CourseDataNames[5] = { "City", "Hiway", "Medly", "Napa", "Canyn" };
// Course table: the "SGS " and "NOD " chunks of the .CRS, then a terminator.
// GLOBAL: ROADRASH 0x0046df70
AssetTableEntry g_aCourseAssetTable[3] = {
    { &g_pCourseSgsChunk, ASSET_TAG_SGS, 0 },
    { &g_pCourseNodChunk, ASSET_TAG_NOD, 0 },
    { 0 }
};
// GLOBAL.RSC table: fourteen "CEL " chunks, then a terminator.
// GLOBAL: ROADRASH 0x0046dfb0
AssetTableEntry g_aCelAssetTable[15] = {
    { &g_apRoadShapes[0], ASSET_TAG_CEL, 0 },
    { &g_apRoadShapes[1], ASSET_TAG_CEL, 1 },
    { &g_apRoadShapes[2], ASSET_TAG_CEL, 2 },
    { &g_apCrossStreetRoadShapes[0], ASSET_TAG_CEL, 3 },
    { &g_apCrossStreetRoadShapes[2], ASSET_TAG_CEL, 4 },
    { &g_CrossStreetSurfaceShapes.pIntersectionRoadShape, ASSET_TAG_CEL, 5 },
    { &g_pCrossStreetLeadStripShape, ASSET_TAG_CEL, 6 },
    { &g_CrossStreetSurfaceShapes.apStripShapeTable[0], ASSET_TAG_CEL, 7 },
    { &g_pCrossStreetStripShape1, ASSET_TAG_CEL, 8 },
    { &g_pCrossStreetStripShape2, ASSET_TAG_CEL, 9 },
    { &g_pTrafficLightPoleShape, ASSET_TAG_CEL, 10 },
    { &g_apTrafficLightLampShape[0], ASSET_TAG_CEL, 11 },
    { &g_apTrafficLightLampShape[1], ASSET_TAG_CEL, 12 },
    { &g_apTrafficLightLampShape[2], ASSET_TAG_CEL, 13 },
    { 0 }
};
