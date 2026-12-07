#ifndef RR95_RENDER_COORDINATES_H
#define RR95_RENDER_COORDINATES_H

#include <limits.h>
#include <stddef.h>
struct RenderSlot;
struct RenderContext;
struct TileView;
struct RenderNode;
#include "RENDERVIEW.H"

_Static_assert(sizeof(int) == 4 && sizeof(LONG) == 4 && INT_MIN == LONG_MIN && INT_MAX == LONG_MAX,
               "render coordinates require signed 32-bit int and LONG");
_Static_assert(sizeof(POINT) == 8 && offsetof(POINT, x) == 0 && offsetof(POINT, y) == 4,
               "render points require adjacent 32-bit coordinates");

static inline void rr95_world_to_screen_point(int x, int y, DWORD depth, POINT *point)
{
    int coordinates[2];
    WorldToScreenCoord(x, y, depth, coordinates);
    point->x = coordinates[0];
    point->y = coordinates[1];
}

#endif
