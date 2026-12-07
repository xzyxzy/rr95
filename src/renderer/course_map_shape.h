#ifndef RR95_COURSE_MAP_SHAPE_H
#define RR95_COURSE_MAP_SHAPE_H

#include <stdbool.h>
#include <stdint.h>

#include "../compat/race_resolution_limits.h"

enum {
    RR_MAP_ROAD = 0,
    RR_MAP_SPLIT = 1,
    RR_MAP_MERGE = 2,
    RR_MAP_MAX_NODES = 4096,
    RR_MAP_MAX_LEAVES = 512,
    RR_MAP_MAX_FORKS = 256,
    RR_MAP_MAX_POINTS = 2000000,
    RR_MAP_BOX_W = 150,
    RR_MAP_BOX_H = 230,
    RR_MAP_MAX_W = (RR_MAP_BOX_W * RR_RACE_MAX_HEIGHT + 240) / 480,
    RR_MAP_MAX_H = (RR_MAP_BOX_H * RR_RACE_MAX_HEIGHT + 240) / 480,
    RR_MAP_BOX_LEFT = 14,
    RR_MAP_BOX_TOP = 64,
    RR_MAP_MINIDASH_TOP = 24,
    RR_MAP_WIDE_SPAN = 1136,
    RR_MAP_SUPERSAMPLE = 4,
    RR_MAP_START_TILE = 50,
    RR_MAP_INSET_VIEW_WIDTH = 320,
    RR_MAP_NO_MARK = 0xff
};

typedef enum RRMapTone {
    RR_MAP_DARK, RR_MAP_DEEP,
    RR_MAP_LINE1, RR_MAP_LINE2, RR_MAP_LINE3, RR_MAP_LINE4,
    RR_MAP_FAINT1, RR_MAP_FAINT2, RR_MAP_FAINT3, RR_MAP_FAINT4,
    RR_MAP_DOT1, RR_MAP_DOT2, RR_MAP_DOT3, RR_MAP_DOT4,
    RR_MAP_BLACK, RR_MAP_RIVAL, RR_MAP_RIVAL_SOFT, RR_MAP_COP, RR_MAP_COP_SOFT,
    RR_MAP_TONE_COUNT
} RRMapTone;

typedef struct RRMapNode {
    int kind;
    int link[2];
    int trunk;
    int tiles;
    bool has_segment;
    const signed char *path;
    int path_count;
    int finish;
    int first_branch;
} RRMapNode;

typedef struct RRMapPoint {
    float x, y;
} RRMapPoint;

typedef struct RRMapLeaf {
    int node, first, tiles;
    float order, step;
    int prev;
} RRMapLeaf;

typedef struct RRMapFork {
    int a0, a1, b0, b1, first_is_left;
} RRMapFork;

typedef struct RRMapMark {
    short x, y;
    uint8_t tone;
} RRMapMark;

typedef struct RRMapGlide {
    int seen, leaf, towards, left, since;
    float goal, shown, speed;
} RRMapGlide;

typedef struct RRCourseMap {
    RRMapPoint *points;
    int point_count, point_cap;
    RRMapLeaf leaves[RR_MAP_MAX_LEAVES];
    int leaf_count, nodes_walked, fork_count;
    RRMapFork forks[RR_MAP_MAX_FORKS];
    int finish_leaf, finish_tile, start_leaf, start_tile, end_leaf;
    double end_x, end_y;
    float min_x, max_y, span_x, span_y;
    float route_from, route_to, route_min_x, route_max_y, route_span_x, route_span_y;
    int route_tiles;
    float left_x, top_y, kx, ky, pad_x, pad_y;
    int box_w, box_h, view_height;
    bool race_only;
    int mark_count;
    RRMapMark marks[RR_MAP_MAX_W * RR_MAP_MAX_H];
    uint8_t fine[RR_MAP_MAX_H * RR_MAP_SUPERSAMPLE][RR_MAP_MAX_W * RR_MAP_SUPERSAMPLE];
    uint8_t cell[RR_MAP_MAX_H][RR_MAP_MAX_W];
} RRCourseMap;

typedef struct RRMapColors {
    uint8_t lut[RR_MAP_TONE_COUNT][256];
    uint8_t seen[1024];
    uint8_t moving[256], used[256];
} RRMapColors;

static inline int rr_course_map_view_height(int height)
{
    if (height < 240) return 240;
    if (height > RR_RACE_MAX_HEIGHT) return RR_RACE_MAX_HEIGHT;
    return height;
}

void rr_course_map_clear(RRCourseMap *map);
void rr_course_map_free(RRCourseMap *map);
bool rr_course_map_walk(RRCourseMap *map, const RRMapNode *nodes, int count, int root);
int rr_course_map_leaf_of(const RRCourseMap *map, int node);
void rr_course_map_shape(RRCourseMap *map, int start_leaf, int start_tile);
void rr_course_map_layout(RRCourseMap *map, int height, bool race_only);
float rr_course_map_order(const RRCourseMap *map, int leaf, float tile);
RRMapPoint rr_course_map_spot(const RRCourseMap *map, int leaf, float tile);
RRMapPoint rr_course_map_to_box(const RRCourseMap *map, RRMapPoint point);
void rr_course_map_glide(const RRCourseMap *map, RRMapGlide *glide, int leaf, float tile, int ticks);
RRMapPoint rr_course_map_glide_box(const RRCourseMap *map, const RRMapGlide *glide);
RRMapPoint rr_course_map_mark(const RRCourseMap *map, int leaf, float tile);

void rr_course_map_colors(RRMapColors *colors, const uint8_t *palette);
bool rr_course_map_watch(RRMapColors *colors, const uint8_t *palette);

bool rr_course_map_origin(bool hires, bool inset, int inset_x, int inset_y, int surface_w, int surface_h,
                          int box_w, int box_h, int box_top, int *x, int *y);
void rr_course_map_paint(const RRCourseMap *map, const RRMapColors *colors, uint8_t *bits, int pitch, int x, int y);
void rr_course_map_paint_rider(const RRMapColors *colors, uint8_t *bits, int pitch, int width, int height, float cx,
                               float cy, float radius, bool cop);
void rr_course_map_paint_player(const RRMapColors *colors, uint8_t *bits, int pitch, int width, int height, float cx,
                                float cy, float radius);

#endif
