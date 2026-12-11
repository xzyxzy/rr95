// COURSE.C's uninitialized globals, in retail's order.
#include <windows.h>
#include "../ASSETTAB.H"
#include "../RENDERREC.H"
#include "../RENDERVIEW.H"
#include <stddef.h>

// Keep binary-layout guards in this data-only owner, outside the callers' declaration contexts.
#if defined(_WIN64)
STATIC_ASSERT(sizeof(struct CrossStreetShapes) == 0x28, CrossStreetShapesSize);
#else
STATIC_ASSERT(sizeof(struct CrossStreetShapes) == 0x14, CrossStreetShapesSize);
#endif
STATIC_ASSERT(offsetof(struct CrossStreetShapes, pIntersectionRoadShape) == 0x00, CrossStreetIntersectionOffset);
#if defined(_WIN64)
STATIC_ASSERT(offsetof(struct CrossStreetShapes, pUnused) == 0x08, CrossStreetGapOffset);
STATIC_ASSERT(offsetof(struct CrossStreetShapes, apStripShapeTable) == 0x10, CrossStreetStripsOffset);
#else
STATIC_ASSERT(offsetof(struct CrossStreetShapes, pUnused) == 0x04, CrossStreetGapOffset);
STATIC_ASSERT(offsetof(struct CrossStreetShapes, apStripShapeTable) == 0x08, CrossStreetStripsOffset);
#endif

// GLOBAL: ROADRASH 0x004c3cb0
struct CrossStreetShapes g_CrossStreetSurfaceShapes;
// GLOBAL: ROADRASH 0x004c3cc4
void *g_pCrossStreetLeadStripShape;
