#ifndef RR95_CITY_PEDESTRIAN_FIX_BRIDGE_H
#define RR95_CITY_PEDESTRIAN_FIX_BRIDGE_H

#include <stdbool.h>

struct Entity;
struct ShapeFrame;
bool rr95_city_pedestrian_anchor(struct Entity *entity, const struct ShapeFrame *cel);

#endif
