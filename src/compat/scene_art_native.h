#ifndef RR95_SCENE_ART_NATIVE_H
#define RR95_SCENE_ART_NATIVE_H

struct HazardActor;
struct RoadTile;
struct SceneryList;
struct ShapeFrame;

/* Called inside a MAF borrow. A changed bank invalidates both snapshots. */
int rr95_hazard_art_current(struct HazardActor *actor);
void rr95_hazard_draw_snapshot(struct HazardActor *actor);

/* The renderer can return a bank before collision detection next uses the
 * tile. Store copies for that tile, not borrowed pointers into the bank. */
void rr95_scene_copy_collision(struct RoadTile *tile, unsigned index, int hazard,
                               struct SceneryList *list, const struct ShapeFrame *frame);
void rr95_scene_clear_collision(void);

#endif
