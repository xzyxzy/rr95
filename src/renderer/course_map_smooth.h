#ifndef RR95_COURSE_MAP_SMOOTH_H
#define RR95_COURSE_MAP_SMOOTH_H

#include <stdbool.h>
#include <stdint.h>

#include "course_map_shape.h"

/* The course map drawn at the window's resolution: premultiplied ARGB with smooth edges. Lengths are in
 * output pixels; unit is how many output pixels one row of a 480-row race picture covers. */
typedef struct RRMapCanvas {
    uint32_t *pixels;
    int width, height;
} RRMapCanvas;

typedef enum RRMapDot { RR_MAP_DOT_RIVAL, RR_MAP_DOT_COP, RR_MAP_DOT_PLAYER } RRMapDot;

enum { RR_MAP_SMOOTH_PAD = 4 };

int rr_course_map_smooth_size(const RRCourseMap *map, float scale, int *width, int *height);
bool rr_course_map_smooth_route(const RRCourseMap *map, float scale, float unit, RRMapCanvas *canvas);
void rr_course_map_smooth_dot(RRMapCanvas *canvas, float x, float y, float unit, RRMapDot kind);
float rr_course_map_dot_radius(RRMapDot kind, float unit);

#endif
