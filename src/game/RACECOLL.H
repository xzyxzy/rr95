#ifndef RR_RACECOLL_H
#define RR_RACECOLL_H

#include "OBJPOOL.H"

enum {
    COLLISION_FIXED_KIND = 0x01, COLLISION_BIKE_KIND = 0x04, COLLISION_TRAFFIC_MASK = 0x10,
    COLLISION_FRONT = 0x01, COLLISION_REAR = 0x02,
    COLLISION_RIGHT = 0x04, COLLISION_LEFT = 0x08,
    COLLISION_BELOW = 0x10, COLLISION_ABOVE = 0x20, COLLISION_ENCLOSED = 0x40
};
typedef void (__fastcall *CollisionCallback)(struct Entity *pEntity);
extern BYTE g_bCollisionResolved;
// The static body CollideWithFixedObstacle and HandleTileHazardCollision fill for an obstacle.
// Its writers reach as far as pfnCollide; the zero image and untouched fields persist between
// collisions, not just frames. SOUND.C defines it.
extern struct Entity g_SyntheticCollisionBody;
BYTE __fastcall DetectCollisions(ObjNode **ppHead);
void __fastcall ResolveCollision(struct Entity *pEntity, struct Entity *pOther);
void __fastcall CheckRoadsideObjectCollisions(struct Entity *pEntity);
// CollideWithFixedObstacle @ 0x00437660 receives the lane in EDX and the
// four-word rectangle on the stack. HandleTileHazardCollision @ 0x00437750
// receives a 0x10-byte TileHazard in EDX and the same rectangle on the stack.
struct CollisionBox;
struct TileHazard;
void __fastcall CollideWithFixedObstacle(struct Entity *, int, struct CollisionBox *);

#endif
