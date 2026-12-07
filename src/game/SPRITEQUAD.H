#ifndef RR_SPRITEQUAD_H
#define RR_SPRITEQUAD_H

#include <windows.h>

enum {
    SPRITE_MIRROR_X = 0x1, SPRITE_SCALE_DOUBLE = 0x10000, SPRITE_SCALE_QUADRUPLE = 0x20000,
    SPRITE_DYNAMIC_FRAME = 12345678, SPRITE_FRAME_FIXED_SIZE = 0x1,
    SPRITE_TUNNEL = 3, SPRITE_TUNNEL_BIAS = 0x01000001
};

#include "SPRITESTATE.H"

// The scale EmitTrackSpriteQuad draws riders, bikes, hazard actors and lights at (the hazard contact
// effect's call, never reached on the PC, passes it too), and the larger one for traffic.
#define SPRITE_SCALE_DEFAULT 0x200
#define SPRITE_SCALE_TRAFFIC 0x500

extern int g_anQuarterSine[1024];
// Keep the legacy declaration order only while the camera aliases are absent.
// With CAMERAFRAME.H already included, X/Y expand to snapshot[2]/snapshot[3];
// redeclaring them here would incorrectly declare two- and three-element arrays.
extern int g_nAutoScaleSpriteWidth
#ifndef RR_CAMERAFRAME_H
    , g_nRenderCameraX, g_nRenderCameraY
#endif
    ;
extern void *g_pTrafficLightPoleShape, *g_apTrafficLightLampShape[3];

#ifdef RR_RENDERREC_H
void __fastcall GetSinCosForAngle(DWORD dwAngle, int *pSin, int *pCos);
// Without these declarations, UpdateRacerMovement and DrawTrafficLight move.
void __fastcall FillNodeRectFromSpan(struct RenderNode *pNode, int *pSpan);
void __fastcall ComputeNodeStepsByReciprocal(struct RenderNode *pNode, int *pSpan);
struct RenderNode *__fastcall ReserveRenderPoolSlot(struct RenderNode *pTemplate);
void __fastcall RotateNodeQuadByAngle(struct RenderNode *pNode, int *pSpan, POINT *pAnchor, int nAngle);
#else
#include "RENDERREC.H"
// GetSinCosForAngle @ 0x0044f510 -- __fastcall(ECX = angle, EDX = sine output), cosine output on stack.
void __fastcall GetSinCosForAngle(DWORD, int *, int *);
// FillNodeRectFromSpan @ 0x0044fd30 -- __fastcall(ECX = optional node, EDX = top/left/bottom/right span).
void __fastcall FillNodeRectFromSpan(struct RenderNode *, int *);
// ComputeNodeStepsByReciprocal @ 0x0044fe30 -- __fastcall(ECX = optional node, EDX = span).
void __fastcall ComputeNodeStepsByReciprocal(struct RenderNode *, int *);
// ReserveRenderPoolSlot @ 0x00450470 -- __fastcall(ECX = optional template), reserved node in EAX.
struct RenderNode *__fastcall ReserveRenderPoolSlot(struct RenderNode *);
// RotateNodeQuadByAngle @ 0x00450ad0 -- __fastcall(ECX = optional node, EDX = span), anchor and angle on stack.
void __fastcall RotateNodeQuadByAngle(struct RenderNode *, int *, POINT *, int);
#endif
// EmitTrackSpriteQuad @ 0x0044ba40 -- __fastcall(ECX = view, EDX = sprite), scale/x/y/position/clip on stack.
void __fastcall EmitTrackSpriteQuad(struct TileView *pView, struct SpriteState *, int nScale, int nX, int nY, DWORD dwPosition, char bClip);
void __fastcall DrawTrafficLight(void *pEntity, struct TileView *pView);

#endif
