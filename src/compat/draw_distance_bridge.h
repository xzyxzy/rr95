#ifndef RR95_DRAW_DISTANCE_BRIDGE_H
#define RR95_DRAW_DISTANCE_BRIDGE_H

struct RenderSlot;
struct RenderBucket;
struct RenderContext;
struct RingSegment;
struct RoadTile;
struct HazardActor;
struct TileView;
enum { RR95_DRAW_NORMAL_TILES = 32, RR95_DRAW_MAX_TILES = 64 };
extern int rr95_draw_tiles;
extern struct RenderSlot *const rr95_draw_slots;
extern struct RenderBucket *const rr95_draw_buckets;
extern int rr95_draw_ramp[RR95_DRAW_MAX_TILES + 1];
struct RenderBucket *rr95_draw_bucket(int tile, int count, int branch);
void rr95_draw_distance_begin(void);
void rr95_draw_distance_end(void);
void rr95_draw_step_to_merge(struct RenderContext *contexts, const struct RingSegment *single);
void *rr95_draw_art(const struct RoadTile *tile, unsigned sprite, unsigned table, int group, int leaf);
int rr95_draw_far_actor(const struct HazardActor *actor, struct TileView *view);

/* The retail table samples every two depth units. Continue from its last
   sample with reciprocal perspective, including the horizon's far edge. */
extern int g_anPerspectiveScale[0x1100];
static inline int rr95_draw_scale(int depth)
{
    enum { LAST = sizeof g_anPerspectiveScale / sizeof g_anPerspectiveScale[0] - 1 };
    int index = depth > 0 ? depth / 2 : 0;
    if (index <= LAST) return g_anPerspectiveScale[index];
    return g_anPerspectiveScale[LAST] * LAST / index;
}

#endif
