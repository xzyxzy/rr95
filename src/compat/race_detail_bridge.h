#ifndef RR95_RACE_DETAIL_BRIDGE_H
#define RR95_RACE_DETAIL_BRIDGE_H

#include <stdbool.h>

struct AnimChannel;
struct RenderNode;
struct QuadQueueNode;
/* Every PC render-pool emitter clears this bit when it reuses a slot. */
#define RR95_VEHICLE_ART_NODE 0x00100000u
void rr95_race_detail_mark_sprite(struct RenderNode *node, int base_scale);
int rr95_race_detail_vehicle_mip(const struct QuadQueueNode *quad, int width, int levels, int original);
bool rr95_race_detail_enabled(void);
bool rr95_race_detail_full_rate(unsigned kind);
bool rr95_race_detail_select_car(struct AnimChannel *channel);

#endif
