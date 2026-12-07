#ifndef RENDERVIEW_H
#define RENDERVIEW_H

#include <windows.h>

// Retail keeps the intersection shape and the strip table in one record: a separate 12-byte strip table
// would start on a 16-byte boundary, not at +8.
#pragma pack(push, 1)
struct CrossStreetShapes {
    void *pIntersectionRoadShape; // 0x00, CEL 5
    void *pUnused;                // 0x04, preserved image gap
    void *apStripShapeTable[3];   // 0x08, CEL 7..9, indexed by TILE_EVENT_HALF_MASK bits less one
};
#pragma pack(pop)
// Size/offset guards live in common/ROADBUCKETCOMMON.C to keep new typedefs out of callers.
extern struct CrossStreetShapes g_CrossStreetSurfaceShapes;
#define g_pCrossStreetStripShape1 (g_CrossStreetSurfaceShapes.apStripShapeTable[1])
#define g_pCrossStreetStripShape2 (g_CrossStreetSurfaceShapes.apStripShapeTable[2])
extern void *g_apCrossStreetRoadShapes[3], *g_apRoadShapes[3];
extern int g_nVisibleEntityCount, g_nEntityScanStart, g_nEntityScanResumeIndex;

// The asset bank tables the renderer resolves art from (the dwTable of GetMafEntry and its
// siblings): RROB scenery, the side sprites abSideSprite names, an event's art from bEventParam (the
// tunnel bore), hazard shapes, the edge sprites abEdgeSprite names, and a railed section's rail.
#define BANK_TABLE_SCENERY 0
#define BANK_TABLE_SIDE_SPRITES 1
#define BANK_TABLE_EVENT_ART 3
#define BANK_TABLE_HAZARDS 4
#define BANK_TABLE_EDGE_SPRITES 5
#define BANK_TABLE_RAILS 6

// The tunnel portal's wall and arch cross-sections, six points each.
#define PORTAL_POINT_COUNT 6

#ifdef RR_RENDERREC_H
void *__fastcall GetMafEntry(DWORD dwEntry, DWORD dwTable);
void *__fastcall GetRootFamilyEntry(DWORD dwIndex);
void *__fastcall GetMafGroupLeaf(DWORD dwEntry, DWORD dwTable, DWORD dwGroup, DWORD dwLeaf);
void __fastcall BuildWorldRenderList(DWORD dwPosition, struct RenderSlot *pSlots, int nCount, int *pCamera, int nBranch);
#else
#include "RENDERREC.H"
// GetMafEntry @ 0x0044ac00 -- __fastcall(ECX = packed bank/entry, EDX = table), borrowed pointer in EAX.
void *__fastcall GetMafEntry(DWORD, DWORD);
// GetRootFamilyEntry @ 0x0044aca0 -- __fastcall(ECX = entry index), borrowed root-table pointer in EAX.
void *__fastcall GetRootFamilyEntry(DWORD);
// GetMafGroupLeaf @ 0x0044ada0 -- __fastcall(ECX = packed bank/entry, EDX = table), group and leaf on stack.
void *__fastcall GetMafGroupLeaf(DWORD, DWORD, DWORD, DWORD);
// BuildWorldRenderList @ 0x00443d70 -- __fastcall(ECX = position, EDX = slots), count/camera/branch on stack.
void __fastcall BuildWorldRenderList(DWORD, struct RenderSlot *, int, int *, int);

#endif
void __fastcall SetupTileView(struct RoadTile *pTile, struct TileView *pView, struct RenderContext *pContext);
void __fastcall BindRoadsideSprites(struct RoadTile *pTile, struct TileView *pView);
int __fastcall ProjectHillProfile(struct TileView *pView);
void __fastcall BindRoadsideWallShapes(struct TileView *pView);
void __fastcall BindTunnelArchShapes(struct TileView *pView);
void ResetEntityScan(void);
void ResumeEntityScan(void);
struct RenderNode *__fastcall SelectRoadLaneShape(struct TileView *pView, int nUnused, int nFirstWidth, int nSecondWidth, int nColumn);
void __fastcall EmitRoadSurface(struct TileView *pView);
void __fastcall WorldToScreenCoord(int nX, int nY, DWORD dwDepth, int *pPoint);

#endif
