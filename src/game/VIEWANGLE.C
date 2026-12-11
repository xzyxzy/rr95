#include "../compat/native_120hz_bridge.h"
#include "TRAFFICVIEW.H"
#include "RECORDS.H"
#include "CAMERAFRAME.H"

// ComputeRacerViewAngles @ 0x00413ae0 -- __fastcall(ECX = entity, EDX = output triple), tile view on stack.
// A rider (ENTITY_KIND_RIDER) doubles depth; 0x800000 is retained while strictly greater angles wrap once.
// FUNCTION: ROADRASH 0x00413ae0
void __fastcall ComputeRacerViewAngles(struct Entity *pEntity, int *pAngles, struct TileView *pView)
{
    int nDepth;
    int nHeading;
    int nView;
    int nPitch;
    struct TileView *pTileView = pView;

    if (pEntity->dwKind == ENTITY_KIND_RIDER) {
        nDepth = pTileView->nDepth * 2 + (pEntity->nDrawZ & 255) * 2;
    } else {
        nDepth = (pEntity->nDrawZ & 255) + pTileView->nDepth;
    }
    nHeading = pEntity->nDrawHeading;
    nView = pTileView->nHeading;
    nPitch = ComputeVectorAngle(nDepth, pTileView->nWorldX + pEntity->nDrawLane / 256 - g_nRenderCameraX) * ANGLE_BYTE_STEP;
    if (nView > ANGLE_HALF_TURN) nView -= ANGLE_FULL_TURN;
    if (nPitch > ANGLE_HALF_TURN) nPitch -= ANGLE_FULL_TURN;
    nView -= nPitch;
    nView += nHeading;
    pAngles[1] = nView;
    rr95_native120_view_angle(pEntity, nPitch);
    pAngles[0] = 0;
    pAngles[2] = pEntity->nDrawLean;
}
