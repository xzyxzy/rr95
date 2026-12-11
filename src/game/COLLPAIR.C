#include "../compat/native_120hz_bridge.h"
#include "../compat/upstream_declarations.h"
#include "OBJPOOL.H"
#include "RENDERREC.H"
typedef struct CollisionBox {
    int nLeft;           // 0x00
    int nBottom;         // 0x04
    int nRight;          // 0x08
    int nTop;            // 0x0c
} CollisionBox;
#include "RACECOLL.H"

extern DWORD g_dwFrameCounter;


// DetectCollisions @ 0x004368f0 -- __fastcall(ECX = head-sentinel pointer address).
// Only entities updated this frame initiate tests. The second list is ordered
// along the road, so exceeding the combined longitudinal extent ends its scan.
// Both pfnCollide callbacks receive their own entity in ECX, not the other entity.
// FUNCTION: ROADRASH 0x004368f0
BYTE __fastcall DetectCollisions(ObjNode **ppHead)
{
    DWORD dwFrame = g_dwFrameCounter;
    struct Entity *pEntity;
    struct Entity *pOther;
    BYTE bBranches;
    CollisionCallback pfnCollision;

    g_bCollisionResolved = 0;
    pEntity = (struct Entity *)(*ppHead)->pNext;
    while (pEntity->pNext) {
        if (rr95_native120_updated(pEntity, dwFrame) && (pEntity->bFlags & 6) == 6) {
            if (abs((pEntity->nZ & 255) - 128) < pEntity->nHalfLength)
                CheckRoadsideObjectCollisions(pEntity);
            bBranches = ((struct RoadTile *)pEntity->pTile)->bLaneFlags;
            pOther = (struct Entity *)pEntity->pNext;
            while (pOther->pNext) {
                if ((pOther->bFlags & 5) == 5) {
                    if (abs(pEntity->nZ - pOther->nZ) >
                        pOther->nHalfLength + pEntity->nHalfLength) break;
                    if (abs(pEntity->nLane - pOther->nLane) <=
                        pOther->nHalfWidth + pEntity->nHalfWidth &&
                        (((struct RoadTile *)pOther->pTile)->bLaneFlags & bBranches & 3) &&
                        abs(pEntity->nRise - pOther->nRise -
                            pOther->nHalfHeight + pEntity->nHalfHeight) <=
                            pEntity->nHalfHeight + pOther->nHalfHeight) {
                        pEntity->pCollider = pOther;
                        pOther->pCollider = pEntity;
                        rr95_native120_contact(pEntity, pOther); ResolveCollision(pEntity, pOther);
                        pfnCollision = rr95_native120_contact_effects(pEntity, pOther) ? pEntity->pfnCollide : 0;
                        if (pfnCollision) pfnCollision(pEntity);
                        pfnCollision = rr95_native120_contact_effects(pEntity, pOther) ? pOther->pfnCollide : 0;
                        if (pfnCollision) pfnCollision(pOther); rr95_native120_contact_end(pEntity, pOther);
                    }
                }
                pOther = (struct Entity *)pOther->pNext;
            }
        }
        pEntity = (struct Entity *)pEntity->pNext;
    }
    return g_bCollisionResolved;
}

#include "RACEMOVE.H"
// Included on purpose: without these two headers ahead of it ResolveCollision moves off retail's registers.

// ResolveCollision @ 0x00436a40 -- __fastcall(ECX = first entity, EDX = second).
// nPrevZ starts the prior position snapshot, nHalfWidth/nHalfLength/nHalfHeight are the
// three extents, nImpulseForward..nImpulseVertical the impulses. Kind 1 divides the mass
// ratio BEFORE multiplying velocity; other kinds divide last.
// In the final pass each sign test is repeated in its else arm, the form that
// keeps retail's flag reads inside both arms.
// FUNCTION: ROADRASH 0x00436a40
void __fastcall ResolveCollision(struct Entity *pEntity, struct Entity *pOther)
{
    int nFirstMass, nSecondMass, nTotalMass, nSpeed, nImpact;
    int nDistance, nHalf, nImpulse, nDepth, nHeight;
    int nSecondSpeed, nSecondImpulse;
    BYTE bLift;
    BYTE bLiftFirst;

    if (pEntity->pPartner == pOther) return;
    if (pOther->pPartner == pEntity) return;
    nFirstMass = pOther->nOtherMass = pEntity->nMass;
    nSecondMass = pEntity->nOtherMass = pOther->nMass;
    nTotalMass = nFirstMass + nSecondMass;
    nSpeed = pEntity->nVelForward - pOther->nVelForward;
    nImpact = abs((nSpeed >> 9) + (nSpeed >> 12) + (nSpeed >> 7));
    pEntity->bContactSides = 0;
    pOther->bContactSides = 0;
    if (abs(pEntity->nPrevZ - pOther->nPrevZ) >
        pOther->nHalfLength + pEntity->nHalfLength) {
        if (pEntity->nHalfHeight < pOther->nHalfHeight / 2 && !pEntity->nRise) {
            bLift = 1;
            bLiftFirst = 0;
        } else if (pOther->nHalfHeight < pEntity->nHalfHeight / 2 && !pOther->nRise) {
            bLift = 1;
            bLiftFirst = 1;
        } else {
            bLift = 0;
            bLiftFirst = 0;
        }
        // Held in the dead nSpeed: retail loads this nLane before the nHalfWidth.
        nSpeed = pEntity->nLane;
        if (pOther->nLane - pOther->nHalfWidth < nSpeed - pEntity->nHalfWidth / 2 &&
            nSpeed + pEntity->nHalfWidth / 2 < pOther->nLane + pOther->nHalfWidth &&
            pOther->nHalfHeight > 0x2000) pEntity->bContactSides |= COLLISION_ENCLOSED;
        nHalf = pOther->nHalfWidth / 2;
        if (pEntity->nLane - pEntity->nHalfWidth < pOther->nLane - nHalf &&
            pOther->nLane + nHalf < pEntity->nLane + pEntity->nHalfWidth &&
            pEntity->nHalfHeight > 0x2000) pOther->bContactSides |= COLLISION_ENCLOSED;
        nDistance = pOther->nHalfLength - abs(pEntity->nZ - pOther->nZ) +
            8 + pEntity->nHalfLength;
        if (bLift) {
            // Retail reuses the speed pair as scratch for both lift sums.
            nSpeed = pEntity->nHalfHeight;
            nDepth = pOther->nHalfHeight;
            nSecondSpeed = pOther->nRise;
            nHeight = nDepth - abs(pEntity->nRise + nSpeed - nSecondSpeed - nDepth) + 0x800 + nSpeed;
            if (bLiftFirst) pEntity->nRise += nHeight + 3;
            else pOther->nRise = nSecondSpeed + nHeight + 3;
        }
        if (pOther->nPrevZ < pEntity->nPrevZ) {
            pEntity->bContactSides |= COLLISION_FRONT;
            pOther->bContactSides |= COLLISION_REAR;
            if (!bLift) {
                MoveRacerForward(pEntity, nDistance * nSecondMass / nTotalMass + 3, 0);
                if ((int)pEntity->dwKind != COLLISION_BIKE_KIND || nImpact < 20)
                    MoveRacerForward(pOther, -(nDistance * nFirstMass / nTotalMass) - 3, 0);
            }
        } else {
            pEntity->bContactSides |= COLLISION_REAR;
            pOther->bContactSides |= COLLISION_FRONT;
            if (!bLift) {
                if ((int)pEntity->dwKind != COLLISION_BIKE_KIND || nImpact < 20)
                    MoveRacerForward(pEntity, -(nDistance * nSecondMass / nTotalMass) - 3, 0);
                MoveRacerForward(pOther, nDistance * nFirstMass / nTotalMass + 3, 0);
            }
        }
        if ((int)pOther->dwKind == COLLISION_FIXED_KIND)
            nImpulse = (pOther->nVelForward - pEntity->nVelForward) * (nSecondMass * 2 / nTotalMass);
        else nImpulse = (pOther->nVelForward - pEntity->nVelForward) * nSecondMass * 2 / nTotalMass;
        pEntity->nImpulseForward = nImpulse;
        pOther->nImpulseForward = -nImpulse;
    } else {
        pEntity->nImpulseForward = 0;
        pOther->nImpulseForward = 0;
    }
    if (abs(pEntity->nPrevLane - pOther->nPrevLane) >
        pEntity->nHalfWidth + pOther->nHalfWidth) {
        nDistance = pOther->nHalfWidth - abs(pEntity->nLane - pOther->nLane) +
            0x800 + pEntity->nHalfWidth;
        if (pOther->nPrevLane < pEntity->nPrevLane) {
            pEntity->bContactSides |= COLLISION_RIGHT;
            pOther->bContactSides |= COLLISION_LEFT;
            pEntity->nLane += nDistance * nSecondMass / nTotalMass + 3;
            pOther->nLane -= nDistance * nFirstMass / nTotalMass + 3;
        } else {
            pEntity->bContactSides |= COLLISION_LEFT;
            pOther->bContactSides |= COLLISION_RIGHT;
            pEntity->nLane -= nDistance * nSecondMass / nTotalMass + 3;
            pOther->nLane += nDistance * nFirstMass / nTotalMass + 3;
        }
        if ((int)pOther->dwKind == COLLISION_FIXED_KIND)
            nImpulse = (pOther->nVelLateral - pEntity->nVelLateral) * (nSecondMass * 2 / nTotalMass);
        else nImpulse = (pOther->nVelLateral - pEntity->nVelLateral) * nSecondMass * 2 / nTotalMass;
        pEntity->nImpulseLateral = nImpulse;
        pOther->nImpulseLateral = -nImpulse;
    } else {
        pEntity->nImpulseLateral = 0;
        pOther->nImpulseLateral = 0;
    }
    nDepth = pEntity->nHalfHeight;
    nHeight = pOther->nHalfHeight;
    if (abs(pEntity->nPrevRise + nDepth - pOther->nPrevRise - nHeight) > nDepth + nHeight) {
        nDistance = nHeight - abs(pEntity->nRise - pOther->nRise - nHeight + nDepth) +
            0x800 + nDepth;
        if (pOther->nPrevRise < pEntity->nPrevRise) {
            pEntity->bContactSides |= COLLISION_ABOVE;
            pOther->bContactSides |= COLLISION_BELOW;
            pOther->bContactSides &= ~COLLISION_ENCLOSED;
            pEntity->nRise += nDistance * nSecondMass / nTotalMass + 3;
            pOther->nRise -= nDistance * nFirstMass / nTotalMass + 3;
            if (pOther->nRise < 0) {
                pEntity->nRise -= pOther->nRise;
                pOther->nRise = 0;
            }
        } else {
            pEntity->bContactSides |= COLLISION_BELOW;
            pEntity->bContactSides &= ~COLLISION_ENCLOSED;
            pOther->bContactSides |= COLLISION_ABOVE;
            pEntity->nRise -= nDistance * nSecondMass / nTotalMass + 3;
            pOther->nRise += nDistance * nFirstMass / nTotalMass + 3;
            if (pEntity->nRise < 0) {
                pOther->nRise -= pEntity->nRise;
                pEntity->nRise = 0;
            }
        }
        if ((int)pOther->dwKind == COLLISION_FIXED_KIND)
            nImpulse = (pOther->nVelVertical - pEntity->nVelVertical) * (nSecondMass * 2 / nTotalMass);
        else nImpulse = (pOther->nVelVertical - pEntity->nVelVertical) * nSecondMass * 2 / nTotalMass;
        pEntity->nImpulseVertical = nImpulse;
        pOther->nImpulseVertical = -nImpulse;
    } else {
        pEntity->nImpulseVertical = 0;
        pOther->nImpulseVertical = 0;
    }
    if (!pEntity->bContactSides) {
        nDepth = pOther->nHalfHeight;
        if (pEntity->nHalfHeight < nDepth / 2 && !pEntity->nRise) {
            bLift = 1;
            bLiftFirst = 0;
        } else if (nDepth < pEntity->nHalfHeight / 2 && !pOther->nRise) {
            bLift = 1;
            bLiftFirst = 1;
        } else {
            bLift = 0;
            bLiftFirst = 0;
        }
        if (bLift) {
            nSpeed = pEntity->nHalfHeight;
            nSecondSpeed = pOther->nRise;
            nHeight = nDepth - abs(pEntity->nRise + nSpeed - nSecondSpeed - nDepth) + 0x800 + nSpeed;
            if (bLiftFirst) pEntity->nRise += nHeight + 3;
            else pOther->nRise = nSecondSpeed + nHeight + 3;
        } else {
            if ((int)pOther->dwKind == COLLISION_FIXED_KIND)
                pEntity->nImpulseForward =
                    (pOther->nVelForward - pEntity->nVelForward) * (nSecondMass * 2 / nTotalMass);
            else pEntity->nImpulseForward =
                (pOther->nVelForward - pEntity->nVelForward) * nSecondMass * 2 / nTotalMass;
            nSpeed = pEntity->nImpulseForward;
            nSecondSpeed = -nSpeed;
            pOther->nImpulseForward = nSecondSpeed;
            if ((int)pOther->dwKind == COLLISION_FIXED_KIND)
                pEntity->nImpulseLateral =
                    (pOther->nVelLateral - pEntity->nVelLateral) * (nSecondMass * 2 / nTotalMass);
            else pEntity->nImpulseLateral =
                (pOther->nVelLateral - pEntity->nVelLateral) * nSecondMass * 2 / nTotalMass;
            nImpulse = pEntity->nImpulseLateral;
            nSecondImpulse = -nImpulse;
            pOther->nImpulseLateral = nSecondImpulse;
            if (abs(nSpeed / 4) >= abs(nImpulse) && pEntity->nVelForward < pEntity->nVelLateral) {
                if (!bLift) {
                    nDistance = pOther->nHalfLength - abs(pEntity->nZ - pOther->nZ) +
                        8 + pEntity->nHalfLength;
                    if (nSpeed >= 0) {
                        pEntity->bContactSides |= COLLISION_FRONT;
                        MoveRacerForward(pEntity, nDistance * nSecondMass / nTotalMass + 3, 0);
                    } else if (nSpeed < 0) {
                        pEntity->bContactSides |= COLLISION_REAR;
                        if ((int)pEntity->dwKind != COLLISION_BIKE_KIND || nImpact < 20)
                            MoveRacerForward(pEntity, -(nDistance * nSecondMass / nTotalMass) - 3, 0);
                    }
                    if (nSecondSpeed > 0) {
                        pOther->bContactSides |= COLLISION_FRONT;
                        MoveRacerForward(pOther, nDistance * nFirstMass / nTotalMass + 3, 0);
                    } else if (nSecondSpeed <= 0) {
                        pOther->bContactSides |= COLLISION_REAR;
                        if ((int)pOther->dwKind != COLLISION_BIKE_KIND || nImpact < 20)
                            MoveRacerForward(pOther, -(nDistance * nFirstMass / nTotalMass) - 3, 0);
                    }
                }
            } else if (!bLift) {
                nDistance = pOther->nHalfWidth - abs(pEntity->nLane - pOther->nLane) +
                    0x800 + pEntity->nHalfWidth;
                if ((int)pEntity->dwKind != COLLISION_BIKE_KIND) {
                    if (nImpulse >= 0) {
                        pEntity->bContactSides |= COLLISION_RIGHT;
                        pEntity->nLane += nDistance * nSecondMass / nTotalMass + 3;
                    } else if (nImpulse < 0) {
                        pEntity->bContactSides |= COLLISION_LEFT;
                        pEntity->nLane -= nDistance * nSecondMass / nTotalMass + 3;
                    }
                }
                if ((int)pOther->dwKind != COLLISION_BIKE_KIND) {
                    if (nSecondImpulse > 0) {
                        pOther->bContactSides |= COLLISION_RIGHT;
                        pOther->nLane += nDistance * nFirstMass / nTotalMass + 3;
                    } else if (nSecondImpulse <= 0) {
                        pOther->bContactSides |= COLLISION_LEFT;
                        pOther->nLane -= nDistance * nFirstMass / nTotalMass + 3;
                    }
                }
            }
        }
    }
    memcpy(&pEntity->nPrevZ, &pEntity->nZ, ENTITY_POSITION_BYTES);
    memcpy(&pOther->nPrevZ, &pOther->nZ, ENTITY_POSITION_BYTES);
    g_bCollisionResolved = 1;
}


// A lone scenery box this far out (8.8 lanes) is three times as wide, unless its frame flags hold
// SCENERY_KEEP_WIDTH.
#define SCENERY_FAR_LANE 1024
#define SCENERY_FAR_WIDEN 3
#define SCENERY_KEEP_WIDTH 0x4000

// CheckRoadsideObjectCollisions @ 0x004373f0 -- __fastcall(ECX = entity).
// Tests roadside placements before hazards and stops at the first overlap. A lone
// roadside box beyond +/-1023 expands its horizontal bounds unless flag 0x4000
// is set. The four-word rectangle passed on the stack is contiguous in assembly.
// FUNCTION: ROADRASH 0x004373f0
void __fastcall CheckRoadsideObjectCollisions(struct Entity *pEntity)
{
    struct RoadTile *pTile = (struct RoadTile *)pEntity->pStepToTile;
    int nPlacement, nBox, nOffset;
    CollisionBox *pBox;
    CollisionBox rect;

    if (!pTile->scenery.bCount && !pTile->bHazardCount) return;
    rect.nLeft = pEntity->nLane - pEntity->nHalfWidth;
    rect.nRight = pEntity->nLane + pEntity->nHalfWidth;
    rect.nBottom = pEntity->nRise - pEntity->nHalfHeight;
    rect.nTop = pEntity->nRise + pEntity->nHalfHeight;
    if (pTile->scenery.bCount) {
        for (nPlacement = 0; nPlacement < pTile->scenery.bCount; ++nPlacement) {
            for (nBox = 0; nBox < pTile->scenery.bBoxCount; ++nBox) {
                CollisionBox box;

                // Retail copies each roadside box through this pointer before scaling the copy.
                pBox = &box;
                *pBox = ((CollisionBox *)pTile->scenery.pBoxes)[nBox];
                nOffset = pTile->scenery.anLane[nPlacement] * 256;
                if (abs(pTile->scenery.anLane[nPlacement]) >= SCENERY_FAR_LANE && pTile->scenery.bBoxCount == 1 &&
                    !(pTile->scenery.dwFrameFlags & SCENERY_KEEP_WIDTH)) {
                    pBox->nRight *= SCENERY_FAR_WIDEN;
                    pBox->nLeft *= SCENERY_FAR_WIDEN;
                }
                if (pBox->nLeft + nOffset <= rect.nRight && rect.nLeft <= pBox->nRight + nOffset &&
                    pBox->nBottom <= rect.nTop && rect.nBottom < pBox->nTop) {
                    CollisionBox bounds;

                    bounds = *pBox;
                    bounds.nLeft += nOffset;
                    bounds.nRight += nOffset;
                    CollideWithFixedObstacle(pEntity, pTile->scenery.anLane[nPlacement], &bounds);
                    return;
                }
            }
        }
    }
    if (pTile->bHazardCount) {
        for (nPlacement = 0; nPlacement < pTile->bHazardCount; ++nPlacement) {
            for (nBox = 0; nBox < pTile->aHazard[nPlacement].bBoxCount; ++nBox) {
                nOffset = pTile->aHazard[nPlacement].nLane * 256;
                pBox = (CollisionBox *)pTile->aHazard[nPlacement].pBoxes + nBox;
                if (pBox->nLeft + nOffset <= rect.nRight && rect.nLeft <= pBox->nRight + nOffset &&
                    pBox->nBottom <= rect.nTop && rect.nBottom < pBox->nTop) {
                    CollisionBox bounds;

                    bounds = *pBox;
                    bounds.nLeft += nOffset;
                    bounds.nRight += nOffset;
                    HandleTileHazardCollision(pEntity, &pTile->aHazard[nPlacement], &bounds);
                    return;
                }
            }
        }
    }
}

// CollideWithFixedObstacle @ 0x00437660 -- __fastcall(ECX = entity, EDX = lane;
// stack = left/bottom/right/top rectangle). Builds a static obstacle body and
// feeds it through the same collision response and entity callback as traffic.
// FUNCTION: ROADRASH 0x00437660
void __fastcall CollideWithFixedObstacle(struct Entity *pEntity, int nLane, CollisionBox *pBounds)
{
    CollisionCallback pfnCollision;
    struct Entity *pBody = &g_SyntheticCollisionBody;

    pBody->nStepFromZ = pBody->nStepToZ = pBody->nZ = (pEntity->nZ & ~255) + 128;
    pBody->pStepToTile = pBody->pStepFromTile = pBody->pTile = pEntity->pStepToTile;
    pBody->nLane = nLane * 256;
    pBody->nRise = 0;
    memcpy(&pBody->nPrevZ, &pBody->nZ, ENTITY_POSITION_BYTES);
    pBody->dwKind = COLLISION_FIXED_KIND;
    pBody->nSpeed = 0;
    pBody->nVerticalSpeed = 0;
    pBody->nLateralSpeed = 0;
    pBody->nVelForward = 0;
    pBody->nVelVertical = 0;
    pBody->nVelLateral = 0;
    pBody->nHalfWidth = pBounds->nRight - pBounds->nLeft;
    pBody->nHalfHeight = pBounds->nTop - pBounds->nBottom;
    pBody->nHalfLength = 0;
    pBody->nImpulseScale = 0xc0;
    pBody->nMass = 0x1000000;
    pBody->pfnCollide = 0;
    pEntity->pCollider = pBody;
    rr95_native120_contact(pEntity, pBody); ResolveCollision(pEntity, pBody);
    pfnCollision = rr95_native120_contact_effects(pEntity, pBody) ? pEntity->pfnCollide : 0;
    if (pfnCollision) pfnCollision(pEntity); rr95_native120_contact_end(pEntity, pBody);
}

// A tile hazard's bKind. Traffic hits only kind 0, a full-height block; 1 and 2 are cut down to a
// low and a medium obstacle; 3 and up have no physical hit and only notify the entity.
#define TILE_HAZARD_LOW 1
#define TILE_HAZARD_MEDIUM 2
#define TILE_HAZARD_SLICK_FIRST 3
// The heights a low and a medium hazard's box are cut to.
#define TILE_HAZARD_LOW_HEIGHT 0x2000
#define TILE_HAZARD_MEDIUM_HEIGHT 0x3fff
// The synthetic body's kind when it only notifies the entity of a hazard.
#define COLLISION_HAZARD_KIND 0x02

// HandleTileHazardCollision @ 0x00437750 -- __fastcall(ECX = entity, EDX = hazard;
// stack = rectangle). Traffic ignores nonzero hazard kinds. Kinds >=3 notify the
// entity using a type-2 synthetic body without resolving a physical overlap.
// FUNCTION: ROADRASH 0x00437750
void __fastcall HandleTileHazardCollision(struct Entity *pEntity, struct TileHazard *pHazard, CollisionBox *pBounds)
{
    BYTE bKind;
    CollisionCallback pfnCollision;
    struct Entity *pBody = &g_SyntheticCollisionBody;

    if ((pEntity->dwKind & COLLISION_TRAFFIC_MASK) && pHazard->bKind) return;
    bKind = pHazard->bKind;
    if (bKind >= TILE_HAZARD_SLICK_FIRST) {
        pBody->dwKind = COLLISION_HAZARD_KIND;
        pBody->pHazard = (BYTE *)pHazard;
        pBody->pfnCollide = 0;
        pEntity->pCollider = pBody;
        pfnCollision = pEntity->pfnCollide;
        if (pfnCollision) pfnCollision(pEntity);
    } else {
        switch (bKind) {
        case TILE_HAZARD_LOW: pBounds->nBottom = pBounds->nTop - TILE_HAZARD_LOW_HEIGHT; break;
        case TILE_HAZARD_MEDIUM: pBounds->nBottom = pBounds->nTop - TILE_HAZARD_MEDIUM_HEIGHT; break;
        }
        CollideWithFixedObstacle(pEntity, pHazard->nLane, pBounds);
    }
}
