#ifndef RR95_BUILDING_END_FACES_H
#define RR95_BUILDING_END_FACES_H

#include "rr95/settings.h"
#include <stdbool.h>

enum { RR95_END_FACE_TILE_LENGTH = 256 };

bool rr95_building_end_faces_startup(RRSettings *settings);
bool rr95_building_end_faces_enabled(void);
int rr95_building_end_face_copies(int world_height);

#endif
