#include "TRAFFICCONTROL.H"
// For bEventFlags' TILE_EVENT_START and TILE_EVENT_BEFORE_END, an event's first tile and its last.
#include "TILEGEOM.H"
#include <stdlib.h>

int __fastcall ComputeVectorAngle(int nX, int nY);

extern int g_nTrackScrollBase;
extern int g_nRenderFarClip;

// ApplyTrafficHeadingFromOffset @ 0x00449880 -- __fastcall(ECX = entity, EDX = offset); speed cap and acceleration on stack.
// FUNCTION: ROADRASH 0x00449880
void __fastcall ApplyTrafficHeadingFromOffset(struct Entity *pEntity, const int *pOffset, int nMaxSpeed, int nAcceleration)
{
    int nHeading = ComputeVectorAngle(pOffset[1], pOffset[0] >> 8) * ANGLE_BYTE_STEP;

    if (nHeading >= ANGLE_HALF_TURN) nHeading -= ANGLE_FULL_TURN;
    ApplyEntityHeadingAndSpeed(pEntity, nHeading, nMaxSpeed, nAcceleration);
}

// ApplyEntityHeadingAndSpeed @ 0x004498c0 -- __fastcall(ECX = entity, EDX = heading); speed cap and acceleration on stack.
// Reading through the integer address keeps the nTravelHeading reload after the speed write.
// FUNCTION: ROADRASH 0x004498c0
void __fastcall ApplyEntityHeadingAndSpeed(struct Entity *pEntity, int nHeading, int nMaxSpeed, int nAcceleration)
{
#if defined(_WIN64)
    struct Entity *dwEntity = pEntity;
#else
    DWORD dwEntity = (DWORD)pEntity;
#endif

    if (nHeading >= ANGLE_HALF_TURN) nHeading -= ANGLE_FULL_TURN;
    pEntity->nTravelHeading = nHeading;
    pEntity->nSpeed += pEntity->nElapsed * nAcceleration;
    if (nMaxSpeed < pEntity->nSpeed) pEntity->nSpeed = nMaxSpeed;
    pEntity->nHeading = ((struct Entity *)dwEntity)->nTravelHeading;
}

// StepTileByDistance @ 0x00449910 -- __fastcall(ECX = road tile, EDX = distance); tile in EAX.
// Walks whole tiles forward (apNext[2]) or back (apPrev[2]), clamped to the loaded road window.
// FUNCTION: ROADRASH 0x00449910
struct RoadTile *__fastcall StepTileByDistance(struct RoadTile *pTile, int nDistance)
{
    int nLimit;
    int nBase;

    nDistance /= 256;
    if (nDistance > 0) {
        nBase = pTile->pSegment->nPosition >> 8;
        nLimit = g_nRenderFarClip >> 8;
        if (nDistance + nBase >= nLimit) nDistance = nLimit - nBase - 1;
        while (nDistance--) pTile = pTile->apNext[2];
    } else if (nDistance < 0) {
        nBase = pTile->pSegment->nPosition >> 8;
        nLimit = g_nTrackScrollBase >> 8;
        if (nDistance + nBase < nLimit) nDistance = nLimit - nBase;
        while (nDistance++) pTile = pTile->apPrev[2];
    }
    return pTile;
}

// FindTileAtWorldZ @ 0x00449990 -- __fastcall(ECX = absolute road position, EDX = starting tile).
// Range gates use masked positions; traversal limits use signed division truncated toward zero.
// FUNCTION: ROADRASH 0x00449990
struct RoadTile *__fastcall FindTileAtWorldZ(int nPosition, struct RoadTile *pTile)
{
    int nWalked = 0;
    int nLimit, nTarget;

    if ((g_nRenderFarClip & ~255) <= nPosition || nPosition < (g_nTrackScrollBase & ~255)) return pTile;
    nLimit = pTile->pSegment->nPosition / 256 - g_nTrackScrollBase / 256;
    nTarget = nPosition / 256;
    while (nTarget < pTile->pSegment->nPosition / 256) {
        pTile = pTile->apPrev[2];
        ++nWalked;
        if (nLimit <= nWalked || pTile->apPrev[2] == pTile) break;
    }
    if (!nWalked) {
        nLimit = g_nRenderFarClip / 256 - pTile->pSegment->nPosition / 256 - 1;
        while (pTile->pSegment->nPosition / 256 < nTarget) {
            pTile = pTile->apNext[2];
            ++nWalked;
            if (nLimit <= nWalked || pTile->apNext[2] == pTile) break;
        }
    }
    return pTile;
}

// CalculateFollowSpeed @ 0x00449a80 -- __fastcall(ECX = position, EDX = current speed); eight stack arguments, RET 0x20.
// Separate POSITIVE and NEGATIVE arms put the REVERSE body ahead of the >> 12 body; VC4 merges the identical pair.
// FUNCTION: ROADRASH 0x00449a80
int __fastcall CalculateFollowSpeed(const int *pPosition, int nCurrent, int nMaximum, int nMinimum, const int *pTarget, int nTargetSpeed, int nStep, int nRange, int nOffset, DWORD dwDirection)
{
    int nSpeed = 0;

    switch (dwDirection) {
    case TRAFFIC_DIRECTION_FORWARD: nSpeed = (pTarget[POSITION_Z] - pPosition[POSITION_Z]) >> 4; break;
    case TRAFFIC_DIRECTION_POSITIVE: nSpeed = (pTarget[POSITION_LANE] - pPosition[POSITION_LANE]) >> 12; break;
    case TRAFFIC_DIRECTION_REVERSE: nSpeed = (pPosition[POSITION_Z] - pTarget[POSITION_Z]) >> 4; break;
    case TRAFFIC_DIRECTION_NEGATIVE: nSpeed = (pTarget[POSITION_LANE] - pPosition[POSITION_LANE]) >> 12; break;
    }
    nSpeed += nOffset;
    if (nSpeed > nRange) nSpeed = nMaximum;
    else if (-nSpeed > nRange) nSpeed = nMinimum;
    else {
        if (nSpeed < 0) nSpeed /= 8;
        nSpeed += nTargetSpeed;
        if (nSpeed > nMaximum) nSpeed = nMaximum;
        else if (nSpeed < nMinimum) nSpeed = nMinimum;
    }
    if (nSpeed - nCurrent > nStep) return nCurrent + nStep;
    if (nCurrent - nSpeed > nStep) return nCurrent - nStep;
    return nSpeed;
}

// AverageCurveAngle @ 0x00449b40 -- __fastcall(ECX = road tile, DL = count); mean curve in EAX.
// Sums the signed 24-bit nCurveAngle over up to count tiles along apNext[2], then divides by count.
// FUNCTION: ROADRASH 0x00449b40
int __fastcall AverageCurveAngle(struct RoadTile *pTile, char bCount)
{
    int nSum;
    int nCurve;
    char bLeft;

    nSum = 0;
    bLeft = bCount;
    while (pTile && bLeft--) {
        nCurve = pTile->nCurveAngle;
        if (nCurve >= 0x800000) nCurve -= 0x1000000;
        nSum += nCurve;
        pTile = pTile->apNext[2];
    }
    switch (bCount) {
    case 0:
        return 0;
    case 1:
        return nSum;
    case 2:
        return nSum / 2;
    case 4:
        return nSum / 4;
    case 8:
        return nSum / 8;
    case 16:
        return nSum / 16;
    default:
        return nSum / bCount;
    }
}

// AbsDifference @ 0x00449c20 -- __fastcall(ECX = a, EDX = b); |b - a| in EAX.
// FUNCTION: ROADRASH 0x00449c20
int __fastcall AbsDifference(int nA, int nB)
{
    return abs(nB - nA);
}

// GetDistanceToward @ 0x00449c30 -- __fastcall(ECX = position, EDX = target); direction on stack, signed scaled distance in EAX.
// FUNCTION: ROADRASH 0x00449c30
int __fastcall GetDistanceToward(const int *pPosition, const int *pTarget, DWORD dwDirection)
{
    if (dwDirection & 1) {
        if (dwDirection == TRAFFIC_DIRECTION_POSITIVE) return (pTarget[POSITION_LANE] - pPosition[POSITION_LANE]) >> 12;
        return (pPosition[POSITION_LANE] - pTarget[POSITION_LANE]) >> 12;
    }
    if (dwDirection == TRAFFIC_DIRECTION_REVERSE) return (pPosition[POSITION_Z] - pTarget[POSITION_Z]) >> 4;
    return (pTarget[POSITION_Z] - pPosition[POSITION_Z]) >> 4;
}

// FindNearestEntityOfKind @ 0x00449c80 -- __fastcall(ECX = entity, EDX = mask), range on stack; EAX = entity, RET 4.
// Both searches run, behind first; equal signed distances prefer the entity behind.
// FUNCTION: ROADRASH 0x00449c80
struct Entity *__fastcall FindNearestEntityOfKind(struct Entity *pEntity, DWORD dwMask, int nRange)
{
    struct Entity *pBehind = FindEntityOfKindAheadOrBehind(pEntity, dwMask, 0, nRange);
    struct Entity *pAhead = FindEntityOfKindAheadOrBehind(pEntity, dwMask, 1, nRange);
    int nPosition, nBehindDistance, nAheadDistance;

    if (!pBehind) return pAhead;
    if (!pAhead) return pBehind;
    nPosition = pEntity->nZ;
    nAheadDistance = AbsDifference(nPosition, pAhead->nZ);
    nBehindDistance = AbsDifference(nPosition, pBehind->nZ);
    if (nAheadDistance >= nBehindDistance) pAhead = pBehind;
    return pAhead;
}

// FindEntityOfKindAheadOrBehind @ 0x00449ce0 -- __fastcall(ECX = entity, EDX = mask), stack = ahead flag, range, RET 8.
// Walks the entity list forward (pNext) or back (pPrev) within range for the first entity whose dwKind
// flags match the mask and whose road branch bits (bLaneFlags) overlap the start's; a negative range is unlimited.
// FUNCTION: ROADRASH 0x00449ce0
struct Entity *__fastcall FindEntityOfKindAheadOrBehind(struct Entity *pNode, DWORD dwMask, char bAhead, int nRange)
{
    BYTE bBranches;
    int nPos;

    nPos = pNode->nZ;
    if (!pNode->pTile) return 0;
    bBranches = ((struct RoadTile *)pNode->pTile)->bLaneFlags;
    if (nRange < 0) nRange = 0x20000000;
    if (bAhead) {
        for (pNode = (struct Entity *)pNode->pNext; pNode->pNext; pNode = (struct Entity *)pNode->pNext) {
            if (pNode->nZ - nPos >= nRange) return 0;
            if (pNode->pTile && (pNode->dwKind & dwMask) && (((struct RoadTile *)pNode->pTile)->bLaneFlags & bBranches & 3)) return pNode;
        }
    } else {
        for (pNode = (struct Entity *)pNode->pPrev; pNode->pPrev; pNode = (struct Entity *)pNode->pPrev) {
            if (nPos - pNode->nZ >= nRange) return 0;
            if (pNode->pTile && (pNode->dwKind & dwMask) && (((struct RoadTile *)pNode->pTile)->bLaneFlags & bBranches & 3)) return pNode;
        }
    }
    return 0;
}

// FindEntityOfKindBeside @ 0x00449da0 -- __fastcall(ECX = entity, EDX = type mask); lateral side on stack, ties select ahead for positive and behind for negative.
// Only entities within half a tile of it in Z count.
// FUNCTION: ROADRASH 0x00449da0
struct Entity *__fastcall FindEntityOfKindBeside(struct Entity *pEntity, DWORD dwMask, char bPositive)
{
    struct Entity *pBehind = pEntity;
    struct Entity *pAhead = pEntity;
    char bAheadEqual;
    char bAheadLess;
    char bBehindEqual;
    char bBehindLess;

    do {
        pAhead = FindEntityOfKindAheadOrBehind(pAhead, dwMask, 1, pEntity->nZ - pAhead->nZ + 0x80);
        if (!pAhead) break;
        bAheadEqual = pEntity->nLane == pAhead->nLane;
        bAheadLess = pEntity->nLane < pAhead->nLane;
    } while (bAheadLess != bPositive || bAheadEqual);
    do {
        pBehind = FindEntityOfKindAheadOrBehind(pBehind, dwMask, 0, pBehind->nZ - pEntity->nZ + 0x80);
        if (!pBehind) break;
        bBehindEqual = pEntity->nLane == pBehind->nLane;
        bBehindLess = pEntity->nLane < pBehind->nLane;
    } while (bBehindLess != bPositive || bBehindEqual);
    if (!pAhead) return pBehind;
    if (!pBehind) return pAhead;
    if ((char)(pBehind->nLane < pAhead->nLane) != bPositive) pBehind = pAhead;
    return pBehind;
}

// FindEntityOfKindToward @ 0x00449e60 -- __fastcall(ECX = entity, EDX = mask); direction/range on stack, selected entity in EAX.
// FUNCTION: ROADRASH 0x00449e60
struct Entity *__fastcall FindEntityOfKindToward(struct Entity *pEntity, DWORD dwMask, DWORD dwDirection, int nRange)
{
    if (dwDirection & 1) return FindEntityOfKindBeside(pEntity, dwMask, (char)(dwDirection == TRAFFIC_DIRECTION_POSITIVE));
    return FindEntityOfKindAheadOrBehind(pEntity, dwMask, (char)(dwDirection == TRAFFIC_DIRECTION_FORWARD), nRange);
}

int __fastcall GetEntityAvoidanceWidth(struct Entity *pEntity);

// FindSoonestEntityInPath @ 0x00449e90 -- __fastcall(ECX = entity, EDX = excluded entity), six stack args, RET 24.
// A lateral miss terminates the search; zero relative speed publishes INT_MAX even beyond the time limit.
// FUNCTION: ROADRASH 0x00449e90
struct Entity *__fastcall FindSoonestEntityInPath(struct Entity *pEntity, struct Entity *pExclude, DWORD dwMask, DWORD dwDirection, int nMaxTime, int nRange, int nWidth, int *pnTime)
{
    int nTime;
    struct Entity *pBest = 0;
    struct Entity *pCandidate = pEntity;
    int nLeft = pEntity->nLane - nWidth / 2;
    int nRight = nLeft + nWidth;
    int nBestTime = nMaxTime + 1;
    int nSize, nCandidateLeft, nSpeed;

    for (;;) {
        pCandidate = FindEntityOfKindToward(pCandidate, dwMask, dwDirection, nRange);
        if (!pCandidate) break;
        if (pCandidate == pExclude) continue;
        nSize = GetEntityAvoidanceWidth(pCandidate);
        nCandidateLeft = pCandidate->nLane - nSize / 2;
        if (nCandidateLeft + nSize <= nLeft || nCandidateLeft >= nRight) break;
        nSpeed = (pCandidate->dwKind & 0x3c) ? pEntity->nVelForward - pCandidate->nVelForward
                                             : pEntity->nVelForward;
        if (!pBest || (nSpeed > 0 && pEntity->nZ < pCandidate->nZ) ||
            (nSpeed < 0 && pCandidate->nZ < pEntity->nZ)) {
            if (nSpeed) {
                nTime = (abs(pEntity->nZ - pCandidate->nZ) * 256) / abs(nSpeed);
                if (nTime <= nMaxTime && nTime < nBestTime) {
                    *pnTime = nTime;
                    nBestTime = nTime;
                    pBest = pCandidate;
                }
            } else {
                *pnTime = 0x7fffffff;
                pBest = pCandidate;
                nBestTime = 0x7fffffff;
            }
        }
    }
    return pBest;
}

// CalculateBearingToward @ 0x00449fe0 -- __fastcall(ECX = position, EDX = target); signed angle, not distance.
// FUNCTION: ROADRASH 0x00449fe0
int __fastcall CalculateBearingToward(const int *pPosition, const int *pTarget)
{
    int nForward = pTarget[POSITION_Z] - pPosition[POSITION_Z];
    int nLateral = pTarget[POSITION_LANE] - pPosition[POSITION_LANE];
    int nHeading = (ComputeVectorAngle(nForward, nLateral / 256) & 0xff) << ANGLE_BYTE_SHIFT;

    if (nHeading >= ANGLE_HALF_TURN) nHeading -= ANGLE_FULL_TURN;
    return nHeading;
}

// GetEntityLaneIndex @ 0x0044a020 -- __fastcall(ECX = entity, EDX = traffic direction), signed lane in AL.
// Negative offsets subtract one even at an exact lane boundary; the odd (sideways) directions bypass the entity entirely.
// FUNCTION: ROADRASH 0x0044a020
char __fastcall GetEntityLaneIndex(struct Entity *pEntity, DWORD dwDirection)
{
    enum { LANE_FIXED = 0x1, LANE_FIXED_ZERO = 0x3 };
    int nOffset;

    if (dwDirection & LANE_FIXED) return (char)((dwDirection == LANE_FIXED_ZERO) - 1);
    nOffset = pEntity->nLane - ((struct RoadTile *)pEntity->pTile)->nCenter * 256;
    return (char)(nOffset / 256 / 250) - (nOffset < 0);
}

// FindEntityOfKindInLane @ 0x0044a070 -- __fastcall(ECX = entity, DL = lane); direction/mask/range on stack, negative offsets subtract a lane even at exact multiples.
// The two sideways directions match an entity on the same tile instead of a lane.
// FUNCTION: ROADRASH 0x0044a070
struct Entity *__fastcall FindEntityOfKindInLane(struct Entity *pEntity, char bLane, DWORD dwDirection, DWORD dwMask, int nRange)
{
    DWORD dwPosition = (DWORD)pEntity->nZ;
    int nOffset;
    char bMatch;

    do {
        pEntity = FindEntityOfKindToward(pEntity, dwMask, dwDirection, nRange);
        if (!pEntity) return 0;
        if (dwDirection & 1) bMatch = !(((DWORD)pEntity->nZ ^ dwPosition) & 0xffffff00);
        else {
            nOffset = pEntity->nLane - ((struct RoadTile *)pEntity->pTile)->nCenter * 256;
            bMatch = nOffset / 256 / 250 - (nOffset < 0) == bLane;
        }
    } while (!bMatch);
    return pEntity;
}

// GetEntityAvoidanceWidth @ 0x0044a110 -- __fastcall(ECX = entity); exact type tags, not bit tests.
// FUNCTION: ROADRASH 0x0044a110
int __fastcall GetEntityAvoidanceWidth(struct Entity *pEntity)
{
    switch (pEntity->dwKind) {
    case 1: return 0x2000;
    case 2: return 0x2000;
    case 4: return 0x3000;
    case 8: return 0x3000;
    case 16: return 0x8000;
    case 32: return 0x3000;
    default: return 0x1000;
    }
}

// The MAF-only lock helpers @ 0x0044a1a0 / 0x0044a1c0 now open MAF.C.

// One procedure EA's anniversary image keeps among OBJQUERY.C's and retail does not. Its incremental
// link prunes nothing; retail's reference pass drops every procedure nothing calls. The address below
// belongs to the anniversary image; see tools/filecheck/maflookups/README.md for verification
// and limits.

// The most tiles either walk below steps over.
#define TILE_EVENT_WALK_LIMIT 127

// Where the event a tile lies in begins and ends, with the event's four bytes.
struct TileEventSpan {
    int nStart;              /* 0x000, the first tile's segment position */
    int nEnd;                /* 0x004, the last tile's */
    BYTE bEventType;         /* 0x008, the first tile's, as are the three below */
    BYTE bEventParam;        /* 0x009 */
    signed char bRailInset;  /* 0x00a */
    BYTE bRailFlags;         /* 0x00b */
};

// GetTileEventSpan @ 0x00461ec0 (anniversary) -- __fastcall(ECX = road tile, EDX = span to fill).
// Walks on along apNext[2] to the event's last tile, then back from it along apPrev[2] to its first.
// Either walk gives up after TILE_EVENT_WALK_LIMIT tiles and takes the tile it stopped on.
void __fastcall GetTileEventSpan(struct RoadTile *pTile, struct TileEventSpan *pSpan)
{
    struct RoadTile *pLast;
    int nLeft;

    nLeft = TILE_EVENT_WALK_LIMIT;
    while (!(pTile->bEventFlags & TILE_EVENT_BEFORE_END) && nLeft--) pTile = pTile->apNext[2];
    pLast = pTile;
    nLeft = TILE_EVENT_WALK_LIMIT;
    while (!(pTile->bEventFlags & TILE_EVENT_START) && nLeft--) pTile = pTile->apPrev[2];
    pSpan->nStart = pTile->pSegment->nPosition;
    pSpan->nEnd = pLast->pSegment->nPosition;
    pSpan->bEventType = pTile->bEventType;
    pSpan->bEventParam = pTile->bEventParam;
    pSpan->bRailInset = pTile->bRailInset;
    pSpan->bRailFlags = pTile->bRailFlags;
}
