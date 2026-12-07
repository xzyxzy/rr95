#include "course_map_shape.h"

#include <limits.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define TILE 256.0
#define PAD 6
#define MAX_PX_PER_TILE 1.0
#define PI 3.14159265358979
#define EASE_TILES 200.0
#define MAX_HEADING (55.0 * PI / 180.0)
#define COLUMN_WIDEN 3.0
#define FORK_FADE 0.12
#define FORK_POWER 0.6
#define FORK_GAP 6.0
#define FORK_WIDTH 46.0
#define FORK_BINS 64
#define SWING_ROWS 218
#define SWING_REACH 60
#define SWING_EASY 12.0
#define SWING_MOST 18.0
#define GLIDE_TICKS 32
#define GLIDE_FASTEST 3.0f
#define SS RR_MAP_SUPERSAMPLE

enum { LINE_R = 229, LINE_G = 225, LINE_B = 217, DOT_R = 251, DOT_G = 40, DOT_B = 0, FAINT_V = 150,
       RIVAL_R = 255, RIVAL_G = 205, RIVAL_B = 60, COP_R = 70, COP_G = 140, COP_B = 255 };

typedef struct Pen {
    double x, y, h, order;
    int leaf;
} Pen;

void rr_course_map_clear(RRCourseMap *map)
{
    map->point_count = 0;
    map->leaf_count = map->nodes_walked = map->fork_count = 0;
    map->finish_leaf = -1;
    map->finish_tile = 0;
    map->start_leaf = map->start_tile = 0;
    map->end_leaf = -1;
    map->end_x = map->end_y = 0.0;
    map->view_height = 0;
    map->mark_count = 0;
    map->route_tiles = 0;
    map->race_only = false;
}

void rr_course_map_free(RRCourseMap *map)
{
    free(map->points);
    map->points = NULL;
    map->point_cap = 0;
    rr_course_map_clear(map);
}

int rr_course_map_leaf_of(const RRCourseMap *map, int node)
{
    for (int i = 0; i < map->leaf_count; i++)
        if (map->leaves[i].node == node) return i;
    return -1;
}

static bool make_room(RRCourseMap *map, int tiles)
{
    /* Each stretch needs its starting point as well as one point per tile. */
    if (tiles <= 0 || tiles >= RR_MAP_MAX_POINTS - map->point_count) return false;
    int need = map->point_count + tiles + 1;
    if (need <= map->point_cap) return true;
    int cap = need + 4096;
    if (cap > RR_MAP_MAX_POINTS) cap = RR_MAP_MAX_POINTS;
    RRMapPoint *grown = realloc(map->points, (size_t)cap * sizeof *grown);
    if (!grown) return false;
    map->points = grown;
    map->point_cap = cap;
    return true;
}

static double next_heading(double h, double bend)
{
    if (bend == 0.0) return h;
    double t = fabs(h) / MAX_HEADING;
    if (t > 1.0) t = 1.0;
    double turn = (h * bend > 0.0 ? bend * (1.0 - t * t) : bend) - h / EASE_TILES;
    if (turn * bend < 0.0) turn = 0.0;
    return h + turn;
}

static bool add_leaf(RRCourseMap *map, const RRMapNode *node, int index, Pen *p)
{
    int tiles = node->tiles, have = node->path ? node->path_count : 0;
    if (!node->has_segment || map->leaf_count >= RR_MAP_MAX_LEAVES || !make_room(map, tiles))
        return false;
    RRMapLeaf *l = &map->leaves[map->leaf_count];
    l->node = index;
    l->first = map->point_count;
    l->tiles = tiles;
    l->order = (float)p->order;
    l->step = 1.0f;
    l->prev = p->leaf;
    p->leaf = map->leaf_count;
    map->points[map->point_count++] = (RRMapPoint){(float)p->x, (float)p->y};
    for (int t = 0; t < tiles; t++) {
        int bend = t < have ? node->path[t * 2] : 0;
        p->h = next_heading(p->h, bend / TILE);
        p->x += sin(p->h) * TILE;
        p->y += cos(p->h) * TILE;
        map->points[map->point_count++] = (RRMapPoint){(float)p->x, (float)p->y};
    }
    p->order += tiles;
    if (map->finish_leaf < 0 && node->finish) {
        map->finish_leaf = map->leaf_count;
        map->finish_tile = node->finish;
    }
    map->leaf_count++;
    return true;
}

static void fit_order(RRCourseMap *map, int from_leaf, const Pen *start, const Pen *second, const Pen *first)
{
    double total = second->order - start->order;
    if (total <= 0.0) return;
    double stretch = (first->order - start->order) / total;
    for (int i = from_leaf; i < map->leaf_count; i++) {
        map->leaves[i].order = (float)(start->order + (map->leaves[i].order - start->order) * stretch);
        map->leaves[i].step = (float)(map->leaves[i].step * stretch);
    }
}

static int walk(RRCourseMap *map, const RRMapNode *nodes, int count, int node, Pen *p)
{
    while (node >= 0 && node < count && map->nodes_walked++ < RR_MAP_MAX_NODES) {
        const RRMapNode *n = &nodes[node];
        if (n->kind == RR_MAP_ROAD) {
            if (rr_course_map_leaf_of(map, node) >= 0 || !add_leaf(map, n, node, p)) return -1;
            node = n->link[0];
        } else if (n->kind == RR_MAP_SPLIT) {
            int pick = n->first_branch & 1, first_leaf = map->leaf_count;
            Pen start = *p, other = *p;
            int merge = walk(map, nodes, count, n->link[pick], p);
            int from_leaf = map->leaf_count;
            int merge2 = walk(map, nodes, count, n->link[1 - pick], &other);
            if (map->fork_count < RR_MAP_MAX_FORKS) {
                RRMapFork *f = &map->forks[map->fork_count];
                f->a0 = first_leaf;
                f->a1 = f->b0 = from_leaf;
                f->b1 = map->leaf_count;
                f->first_is_left = !pick;
            }
            fit_order(map, from_leaf, &start, &other, p);
            map->fork_count++;
            if (merge < 0) merge = merge2;
            if (merge < 0) return -1;
            node = nodes[merge].trunk;
        } else if (n->kind == RR_MAP_MERGE) {
            return node;
        } else {
            return -1;
        }
    }
    return -1;
}

bool rr_course_map_walk(RRCourseMap *map, const RRMapNode *nodes, int count, int root)
{
    Pen p;
    memset(&p, 0, sizeof p);
    p.leaf = -1;
    rr_course_map_clear(map);
    walk(map, nodes, count, root, &p);
    map->end_leaf = p.leaf;
    map->end_x = p.x;
    map->end_y = p.y;
    return map->leaf_count > 0;
}

float rr_course_map_order(const RRCourseMap *map, int leaf, float tile)
{
    return map->leaves[leaf].order + map->leaves[leaf].step * tile;
}

RRMapPoint rr_course_map_spot(const RRCourseMap *map, int leaf, float tile)
{
    const RRMapLeaf *l = &map->leaves[leaf];
    if (tile < 0.0f) tile = 0.0f;
    if (tile > (float)l->tiles) tile = (float)l->tiles;
    int t = (int)tile;
    if (t >= l->tiles) t = l->tiles - 1;
    float f = tile - t;
    const RRMapPoint *a = &map->points[l->first + t], *b = a + 1;
    return (RRMapPoint){a->x + (b->x - a->x) * f, a->y + (b->y - a->y) * f};
}

static const RRMapPoint *arm_start(const RRCourseMap *map, int leaf) { return &map->points[map->leaves[leaf].first]; }

static const RRMapPoint *arm_end(const RRCourseMap *map, int leaf)
{
    return &map->points[map->leaves[leaf].first + map->leaves[leaf].tiles];
}

static void fit_second_arm(RRCourseMap *map, const RRMapFork *f)
{
    RRMapPoint s = *arm_start(map, f->a0), e = *arm_end(map, f->a1 - 1), b = *arm_end(map, f->b1 - 1);
    double y0 = s.y, rise = b.y - y0, fit = (e.y - y0) / rise;
    for (int leaf = f->b0; leaf < f->b1; leaf++)
        for (int i = 0; i <= map->leaves[leaf].tiles; i++) {
            RRMapPoint *q = &map->points[map->leaves[leaf].first + i];
            double y = q->y - y0;
            q->x = (float)(q->x + (e.x - b.x) * y / rise);
            q->y = (float)(y0 + y * fit);
        }
}

static void shift_by_height(RRCourseMap *map, double y0, double y1, double dx)
{
    for (int i = 0; i < map->point_count; i++) {
        double t = (map->points[i].y - y0) / (y1 - y0);
        map->points[i].x = (float)(map->points[i].x - dx * (t < 0.0 ? 0.0 : t > 1.0 ? 1.0 : t));
    }
}

static double fork_fade(double u)
{
    double t = (u < 1.0 - u ? u : 1.0 - u) / FORK_FADE;
    if (t <= 0.0) return 0.0;
    return t >= 1.0 ? 1.0 : t * t * (3.0 - 2.0 * t);
}

static double fork_bulge(double u) { return u <= 0.0 || u >= 1.0 ? 0.0 : pow(sin(PI * u), FORK_POWER); }

static void spread_arms(RRCourseMap *map, const RRMapFork *f, double gap, double width)
{
    RRMapPoint s = *arm_start(map, f->a0), e = *arm_end(map, f->a1 - 1);
    double y0 = s.y, span = e.y - y0, slope = (e.x - s.x) / span, step = 0.0, spread = gap * 0.5, wide = 1.0;
    double hi[FORK_BINS], lo[FORK_BINS];
    int left_from = f->first_is_left ? f->a0 : f->b0, left_to = f->first_is_left ? f->a1 : f->b1;
    int right_from = f->first_is_left ? f->b0 : f->a0, right_to = f->first_is_left ? f->b1 : f->a1;
    for (int leaf = f->a0; leaf < f->b1; leaf++)
        for (int i = 1; i <= map->leaves[leaf].tiles; i++) {
            double rise = map->points[map->leaves[leaf].first + i].y - map->points[map->leaves[leaf].first + i - 1].y;
            if (rise > step) step = rise;
        }
    int bins = step > 0.0 ? (int)(span / step) : 1;
    if (bins < 1) bins = 1;
    if (bins > FORK_BINS) bins = FORK_BINS;
    for (int k = 0; k < bins; k++) {
        hi[k] = -1e30;
        lo[k] = 1e30;
    }
    for (int pass = 0; pass < 2; pass++) {
        int from = pass ? right_from : left_from, to = pass ? right_to : left_to;
        for (int leaf = from; leaf < to; leaf++)
            for (int i = 0; i <= map->leaves[leaf].tiles; i++) {
                const RRMapPoint *q = &map->points[map->leaves[leaf].first + i];
                double u = (q->y - y0) / span, w = (q->x - s.x - slope * (q->y - y0)) * fork_fade(u);
                int k = (int)(u * bins);
                k = k < 0 ? 0 : k >= bins ? bins - 1 : k;
                if (!pass && w > hi[k]) hi[k] = w;
                if (pass && w < lo[k]) lo[k] = w;
            }
    }
    for (int k = 0; k < bins; k++) {
        double h = hi[k], l = lo[k];
        int edge = k < bins - 1 - k ? k : bins - 1 - k;
        if (k && hi[k - 1] > h) h = hi[k - 1];
        if (k < bins - 1 && hi[k + 1] > h) h = hi[k + 1];
        if (k && lo[k - 1] < l) l = lo[k - 1];
        if (k < bins - 1 && lo[k + 1] < l) l = lo[k + 1];
        if (h > l) {
            double need = gap * 0.5 + (h - l) / (2.0 * fork_bulge((edge ? edge : 0.5) / bins));
            if (need > spread) spread = need;
        }
    }
    for (int pass = 0; pass < 2; pass++) {
        int from = pass ? right_from : left_from, to = pass ? right_to : left_to;
        for (int leaf = from; leaf < to; leaf++)
            for (int i = 0; i <= map->leaves[leaf].tiles; i++) {
                const RRMapPoint *q = &map->points[map->leaves[leaf].first + i];
                double u = (q->y - y0) / span;
                double v = fabs((q->x - s.x - slope * (q->y - y0)) * fork_fade(u) + (pass ? spread : -spread) * fork_bulge(u));
                if (v > wide) wide = v;
            }
    }
    double shrink = width * 0.5 / wide;
    if (shrink > 1.0) shrink = 1.0;
    for (int pass = 0; pass < 2; pass++) {
        int from = pass ? right_from : left_from, to = pass ? right_to : left_to;
        for (int leaf = from; leaf < to; leaf++)
            for (int i = 0; i <= map->leaves[leaf].tiles; i++) {
                RRMapPoint *q = &map->points[map->leaves[leaf].first + i];
                double u = (q->y - y0) / span, axis = s.x + slope * (q->y - y0);
                q->x = (float)(axis + ((q->x - axis) * fork_fade(u) + (pass ? spread : -spread) * fork_bulge(u)) * shrink);
            }
    }
}

static void span_of(const RRCourseMap *map, float *min_x, float *max_x, float *min_y, float *max_y)
{
    *min_x = *min_y = 1e30f;
    *max_x = *max_y = -1e30f;
    for (int i = 0; i < map->point_count; i++) {
        float x = map->points[i].x, y = map->points[i].y;
        if (x < *min_x) *min_x = x;
        if (x > *max_x) *max_x = x;
        if (y < *min_y) *min_y = y;
        if (y > *max_y) *max_y = y;
    }
}

static int row_at(int k) { return k < 0 ? 0 : k > SWING_ROWS ? SWING_ROWS : k; }

static void blur_rows(float *v)
{
    float out[SWING_ROWS + 1];
    double sum = 0.0;
    for (int k = -SWING_REACH; k <= SWING_REACH; k++) sum += v[row_at(k)];
    for (int k = 0; k <= SWING_ROWS; k++) {
        out[k] = (float)(sum / (2 * SWING_REACH + 1));
        sum += v[row_at(k + SWING_REACH + 1)] - v[row_at(k - SWING_REACH)];
    }
    memcpy(v, out, sizeof out);
}

static void limit_swing(RRCourseMap *map, int last_leaf, double top, double kx)
{
    float middle[SWING_ROWS + 1];
    double easy = SWING_EASY / kx, most = SWING_MOST / kx;
    int leaf = last_leaf, t = map->leaves[leaf].tiles;
    for (int r = SWING_ROWS; r >= 0; r--) {
        double y = top * r / SWING_ROWS;
        while (map->points[map->leaves[leaf].first + t].y > y) {
            if (t > 0) t--;
            else if (map->leaves[leaf].prev >= 0) {
                leaf = map->leaves[leaf].prev;
                t = map->leaves[leaf].tiles;
            } else break;
        }
        middle[r] = map->points[map->leaves[leaf].first + t].x;
    }
    blur_rows(middle);
    blur_rows(middle);
    for (int i = 0; i < map->point_count; i++) {
        double f = map->points[i].y / top * SWING_ROWS;
        int k = f <= 0.0 ? 0 : f >= SWING_ROWS - 1 ? SWING_ROWS - 1 : (int)f;
        double c = middle[k] + (middle[k + 1] - middle[k]) * (f - k), off = map->points[i].x - c, away = fabs(off);
        if (away > easy) {
            away = easy + (most - easy) * tanh((away - easy) / (most - easy));
            map->points[i].x = (float)(c + (off < 0.0 ? -away : away));
        }
    }
}

static bool fork_usable(const RRMapFork *f) { return f->a0 < f->a1 && f->b0 < f->b1; }

static void route_span(RRCourseMap *map)
{
    float from = rr_course_map_order(map, map->start_leaf, (float)map->start_tile);
    float to = map->finish_leaf >= 0 ? rr_course_map_order(map, map->finish_leaf, (float)map->finish_tile) : 1e30f;
    float min_x = 1e30f, max_x = -1e30f, min_y = 1e30f, max_y = -1e30f, last = from;
    for (int i = 0; i < map->leaf_count; i++) {
        const RRMapLeaf *l = &map->leaves[i];
        for (int t = 0; t <= l->tiles; t++) {
            float o = l->order + l->step * t;
            if (o < from || o > to) continue;
            const RRMapPoint *p = &map->points[l->first + t];
            if (p->x < min_x) min_x = p->x;
            if (p->x > max_x) max_x = p->x;
            if (p->y < min_y) min_y = p->y;
            if (p->y > max_y) max_y = p->y;
            if (o > last) last = o;
        }
    }
    map->route_from = from;
    map->route_to = to;
    if (min_x > max_x) {
        map->route_min_x = map->min_x;
        map->route_max_y = map->max_y;
        map->route_span_x = map->span_x;
        map->route_span_y = map->span_y;
    } else {
        map->route_min_x = min_x;
        map->route_max_y = max_y;
        map->route_span_x = max_x - min_x;
        map->route_span_y = max_y - min_y;
    }
    map->route_tiles = (int)(last - from + 0.5f);
}

void rr_course_map_shape(RRCourseMap *map, int start_leaf, int start_tile)
{
    double end_x = map->end_x, kx, ky;
    float min_x, max_x, min_y, max_y;
    int forks = map->fork_count < RR_MAP_MAX_FORKS ? map->fork_count : RR_MAP_MAX_FORKS;
    if (start_leaf < 0 || start_leaf >= map->leaf_count) {
        start_leaf = 0;
        start_tile = map->leaves[0].tiles > RR_MAP_START_TILE ? RR_MAP_START_TILE : map->leaves[0].tiles;
    }
    map->start_leaf = start_leaf;
    map->start_tile = start_tile;
    for (int i = 0; i < forks; i++)
        if (fork_usable(&map->forks[i])) fit_second_arm(map, &map->forks[i]);
    for (int i = 0; i < forks; i++) {
        const RRMapFork *f = &map->forks[i];
        if (fork_usable(f)) {
            RRMapPoint s = *arm_start(map, f->a0), e = *arm_end(map, f->a1 - 1);
            shift_by_height(map, s.y, e.y, (double)e.x - s.x);
            end_x -= (double)e.x - s.x;
        }
    }
    if (map->end_y > 0.0) shift_by_height(map, 0.0, map->end_y, end_x);
    span_of(map, &min_x, &max_x, &min_y, &max_y);
    ky = (RR_MAP_BOX_H - 2.0 * PAD) / (max_y - min_y + 1.0);
    if (ky > MAX_PX_PER_TILE / TILE) ky = MAX_PX_PER_TILE / TILE;
    kx = (RR_MAP_BOX_W - 2.0 * PAD) / (max_x - min_x + 1.0);
    if (kx > ky * COLUMN_WIDEN) kx = ky * COLUMN_WIDEN;
    if (map->end_leaf >= 0 && map->end_y > 0.0) limit_swing(map, map->end_leaf, map->end_y, kx);
    for (int i = 0; i < forks; i++)
        if (fork_usable(&map->forks[i])) spread_arms(map, &map->forks[i], FORK_GAP / kx, FORK_WIDTH / kx);
    span_of(map, &map->min_x, &max_x, &min_y, &map->max_y);
    map->span_x = max_x - map->min_x;
    map->span_y = map->max_y - min_y;
    route_span(map);
    map->view_height = 0;
}

RRMapPoint rr_course_map_to_box(const RRCourseMap *map, RRMapPoint p)
{
    return (RRMapPoint){map->pad_x + (p.x - map->left_x) * map->kx, map->pad_y + (map->top_y - p.y) * map->ky};
}

static void stamp(RRCourseMap *map, float x, float y, int radius, uint8_t tone)
{
    int cx = (int)(x * SS), cy = (int)(y * SS);
    for (int dy = -radius; dy <= radius; dy++) {
        int reach = radius - (abs(dy) == radius && radius > 1 ? 1 : 0), yy = cy + dy;
        if (yy < 0 || yy >= map->box_h * SS) continue;
        for (int dx = -reach; dx <= reach; dx++) {
            int xx = cx + dx;
            if (xx < 0 || xx >= map->box_w * SS) continue;
            if (map->fine[yy][xx] < tone) map->fine[yy][xx] = tone;
        }
    }
}

static void plot(RRCourseMap *map, int x, int y, uint8_t tone)
{
    if (x >= 0 && y >= 0 && x < map->box_w && y < map->box_h) map->cell[y][x] = tone;
}

static void plot_halo(RRCourseMap *map, int x, int y)
{
    if (x >= 0 && y >= 0 && x < map->box_w && y < map->box_h && map->cell[y][x] >= RR_MAP_FAINT1)
        map->cell[y][x] = RR_MAP_DARK;
}

static void draw_finish(RRCourseMap *map, float fx, float fy, int cells, int cell)
{
    int size = cells * cell, x0 = (int)(fx + 0.5f) - size / 2, y0 = (int)(fy + 0.5f) - size / 2;
    for (int y = -1; y <= size; y++)
        for (int x = -1; x <= size; x++) {
            if (x < 0 || y < 0 || x >= size || y >= size) plot(map, x0 + x, y0 + y, RR_MAP_DEEP);
            else plot(map, x0 + x, y0 + y, ((x / cell + y / cell) & 1) ? RR_MAP_BLACK : RR_MAP_LINE4);
        }
}

static void draw_start(RRCourseMap *map, float sx, float sy, float radius)
{
    int reach = (int)(radius + 3.0f);
    for (int dy = -reach; dy <= reach; dy++)
        for (int dx = -reach; dx <= reach; dx++) {
            int x = (int)sx + dx, y = (int)sy + dy;
            float ex = x + 0.5f - sx, ey = y + 0.5f - sy, off = (float)fabs(sqrt(ex * ex + ey * ey) - radius);
            if (off < 0.5f) plot(map, x, y, RR_MAP_LINE4);
            else if (off < 1.0f) plot(map, x, y, RR_MAP_LINE2);
            else if (off < 1.8f) plot(map, x, y, RR_MAP_DEEP);
        }
}

void rr_course_map_layout(RRCourseMap *map, int height, bool race_only)
{
    if (height < 240) height = 240;
    if (height > 720) height = 720;
    int radius = (height + 120) / 240;
    float room = PAD * height / 480.0f;
    map->race_only = race_only;
    map->box_w = (RR_MAP_BOX_W * height + 240) / 480;
    map->box_h = (RR_MAP_BOX_H * height + 240) / 480;
    float span_x = race_only ? map->route_span_x : map->span_x, span_y = race_only ? map->route_span_y : map->span_y;
    map->left_x = race_only ? map->route_min_x : map->min_x;
    map->top_y = race_only ? map->route_max_y : map->max_y;
    float inner_w = map->box_w - 2.0f * room, inner_h = map->box_h - 2.0f * room;
    map->kx = inner_w / (span_x + 1.0f);
    map->ky = inner_h / (span_y + 1.0f);
    float max_ky = (float)(MAX_PX_PER_TILE / TILE) * (height > 480 ? height / 480.0f : 1.0f);
    if (map->ky > max_ky) map->ky = max_ky;
    if (map->kx > map->ky * (float)COLUMN_WIDEN) map->kx = map->ky * (float)COLUMN_WIDEN;
    map->pad_x = room;
    map->pad_y = room + (inner_h - span_y * map->ky) * 0.5f;
    float from = map->route_from, to = map->route_to;
    memset(map->fine, 0, sizeof map->fine);
    for (int i = 0; i < map->leaf_count; i++) {
        const RRMapLeaf *l = &map->leaves[i];
        float last_x = 0.0f, last_y = 0.0f;
        bool joined = false;
        for (int t = 0; t <= l->tiles; t++) {
            float o = l->order + l->step * t;
            uint8_t tone = o >= from && o <= to ? 2 : 1;
            if (race_only && tone == 1) {
                joined = false;
                continue;
            }
            int width = tone == 2 ? radius : 1;
            RRMapPoint b = rr_course_map_to_box(map, map->points[l->first + t]);
            if (joined) {
                float d = (float)(sqrt((b.x - last_x) * (b.x - last_x) + (b.y - last_y) * (b.y - last_y)) * SS);
                for (int k = 1; k < (int)d; k++)
                    stamp(map, last_x + (b.x - last_x) * k / d, last_y + (b.y - last_y) * k / d, width, tone);
            }
            stamp(map, b.x, b.y, width, tone);
            last_x = b.x;
            last_y = b.y;
            joined = true;
        }
    }
    memset(map->cell, RR_MAP_NO_MARK, sizeof map->cell);
    for (int y = 0; y < map->box_h; y++)
        for (int x = 0; x < map->box_w; x++) {
            int bright = 0, faint = 0, n;
            for (int j = 0; j < SS; j++)
                for (int i = 0; i < SS; i++) {
                    uint8_t v = map->fine[y * SS + j][x * SS + i];
                    bright += v == 2;
                    faint += v == 1;
                }
            n = (bright + faint) * 4 / (SS * SS);
            if (bright + faint && n < 1) n = 1;
            if (n) map->cell[y][x] = (uint8_t)((bright ? RR_MAP_LINE1 : RR_MAP_FAINT1) + (n > 4 ? 4 : n) - 1);
        }
    for (int y = 0; y < map->box_h; y++)
        for (int x = 0; x < map->box_w; x++) {
            if (map->cell[y][x] < RR_MAP_LINE1 || map->cell[y][x] > RR_MAP_LINE4) continue;
            for (int dy = -1; dy <= 1; dy++)
                for (int dx = -1; dx <= 1; dx++) plot_halo(map, x + dx, y + dy);
        }
    RRMapPoint s = rr_course_map_to_box(map, rr_course_map_spot(map, map->start_leaf, (float)map->start_tile));
    draw_start(map, s.x, s.y, height == 240 ? 2.0f : 3.5f * height / 480.0f);
    if (map->finish_leaf >= 0) {
        RRMapPoint f = rr_course_map_to_box(map, rr_course_map_spot(map, map->finish_leaf, (float)map->finish_tile));
        draw_finish(map, f.x, f.y, 4, radius);
    }
    map->mark_count = 0;
    for (int y = 0; y < map->box_h; y++)
        for (int x = 0; x < map->box_w; x++)
            if (map->cell[y][x] != RR_MAP_NO_MARK)
                map->marks[map->mark_count++] = (RRMapMark){(short)x, (short)y, map->cell[y][x]};
    map->view_height = height;
}

static bool in_leaf(const RRCourseMap *map, int leaf, float order)
{
    const RRMapLeaf *l = &map->leaves[leaf];
    return order >= l->order && order <= l->order + l->step * l->tiles;
}

void rr_course_map_glide(const RRCourseMap *map, RRMapGlide *g, int leaf, float tile, int ticks)
{
    float goal = rr_course_map_order(map, leaf, tile);
    if (!g->seen) {
        memset(g, 0, sizeof *g);
        g->seen = 1;
        g->leaf = g->towards = leaf;
        g->goal = g->shown = goal;
    }
    g->since += ticks;
    if (goal != g->goal) {
        float gap = goal - g->shown, reach = (float)fabs(gap) / GLIDE_FASTEST;
        int span = g->since < 1 ? 1 : g->since > GLIDE_TICKS ? GLIDE_TICKS : g->since;
        if ((float)span < reach) span = reach < GLIDE_TICKS ? (int)ceil(reach) : GLIDE_TICKS;
        g->goal = goal;
        g->towards = leaf;
        g->speed = gap / span;
        g->left = span;
        g->since = 0;
    }
    if (g->left > 0) {
        int step = ticks < g->left ? ticks : g->left;
        g->shown += g->speed * step;
        g->left -= step;
        if (!g->left) g->shown = g->goal;
    }
    if (!in_leaf(map, g->leaf, g->shown)) {
        int l = g->towards;
        for (int n = 0; l >= 0 && n < RR_MAP_MAX_LEAVES && !in_leaf(map, l, g->shown); n++) l = map->leaves[l].prev;
        g->leaf = l >= 0 ? l : g->towards;
    }
}

RRMapPoint rr_course_map_glide_box(const RRCourseMap *map, const RRMapGlide *g)
{
    if (map->race_only && g->shown < map->route_from)
        return rr_course_map_mark(map, map->start_leaf, (float)map->start_tile);
    if (map->race_only && g->shown > map->route_to && map->finish_leaf >= 0)
        return rr_course_map_mark(map, map->finish_leaf, (float)map->finish_tile);
    const RRMapLeaf *l = &map->leaves[g->leaf];
    return rr_course_map_to_box(map, rr_course_map_spot(map, g->leaf, (g->shown - l->order) / l->step));
}

RRMapPoint rr_course_map_mark(const RRCourseMap *map, int leaf, float tile)
{
    if (map->race_only) {
        float o = rr_course_map_order(map, leaf, tile);
        if (o < map->route_from) {
            leaf = map->start_leaf;
            tile = (float)map->start_tile;
        } else if (o > map->route_to && map->finish_leaf >= 0) {
            leaf = map->finish_leaf;
            tile = (float)map->finish_tile;
        }
    }
    return rr_course_map_to_box(map, rr_course_map_spot(map, leaf, tile));
}

static uint8_t nearest(RRMapColors *c, const uint8_t *pal, int r, int g, int b)
{
    int best = 255, best_err = INT_MAX;
    for (int i = 1; i < 256; i++) {
        if (c->moving[i]) continue;
        int er = pal[i * 4] - r, eg = pal[i * 4 + 1] - g, eb = pal[i * 4 + 2] - b;
        int e = er * er * 3 + eg * eg * 4 + eb * eb * 2;
        if (e < best_err) {
            best_err = e;
            best = i;
        }
    }
    c->used[best] = 1;
    return (uint8_t)best;
}

static void blend(RRMapColors *c, const uint8_t *pal, int out, const uint8_t *under, int r, int g, int b, double alpha)
{
    if (alpha >= 1.0) {
        memset(c->lut[out], nearest(c, pal, r, g, b), 256);
        return;
    }
    for (int i = 0; i < 256; i++) {
        int k = under ? under[i] : i;
        c->lut[out][i] = nearest(c, pal, (int)(pal[k * 4] * (1.0 - alpha) + r * alpha),
                                 (int)(pal[k * 4 + 1] * (1.0 - alpha) + g * alpha),
                                 (int)(pal[k * 4 + 2] * (1.0 - alpha) + b * alpha));
    }
}

static void build_luts(RRMapColors *c, const uint8_t *pal)
{
    memcpy(c->seen, pal, sizeof c->seen);
    memset(c->used, 0, sizeof c->used);
    blend(c, pal, RR_MAP_DARK, NULL, 0, 0, 0, 0.5);
    for (int i = 0; i < 256; i++) c->lut[RR_MAP_DEEP][i] = c->lut[RR_MAP_DARK][c->lut[RR_MAP_DARK][i]];
    for (int k = 0; k < 4; k++) {
        blend(c, pal, RR_MAP_LINE1 + k, c->lut[RR_MAP_DARK], LINE_R, LINE_G, LINE_B, (k + 1) / 4.0);
        blend(c, pal, RR_MAP_FAINT1 + k, NULL, FAINT_V, FAINT_V, FAINT_V, (k + 1) / 4.0);
        blend(c, pal, RR_MAP_DOT1 + k, c->lut[RR_MAP_DEEP], DOT_R, DOT_G, DOT_B, (k + 1) / 4.0);
    }
    blend(c, pal, RR_MAP_BLACK, NULL, 16, 16, 16, 1.0);
    blend(c, pal, RR_MAP_RIVAL, NULL, RIVAL_R, RIVAL_G, RIVAL_B, 1.0);
    blend(c, pal, RR_MAP_RIVAL_SOFT, c->lut[RR_MAP_DARK], RIVAL_R, RIVAL_G, RIVAL_B, 0.5);
    blend(c, pal, RR_MAP_COP, NULL, COP_R, COP_G, COP_B, 1.0);
    blend(c, pal, RR_MAP_COP_SOFT, c->lut[RR_MAP_DARK], COP_R, COP_G, COP_B, 0.5);
}

void rr_course_map_colors(RRMapColors *colors, const uint8_t *palette)
{
    memset(colors->moving, 0, sizeof colors->moving);
    build_luts(colors, palette);
}

bool rr_course_map_watch(RRMapColors *colors, const uint8_t *palette)
{
    bool rebuild = false;
    if (!memcmp(palette, colors->seen, sizeof colors->seen)) return false;
    for (int i = 0; i < 256; i++)
        if (memcmp(palette + i * 4, colors->seen + i * 4, 3)) {
            colors->moving[i] = 1;
            rebuild |= colors->used[i] != 0;
        }
    memcpy(colors->seen, palette, sizeof colors->seen);
    if (rebuild) build_luts(colors, palette);
    return rebuild;
}

bool rr_course_map_origin(bool hires, bool inset, int inset_x, int inset_y, int surface_w, int surface_h,
                          int box_w, int box_h, int box_top, int *x, int *y)
{
    int height = hires ? surface_h : 240;
    int view_w = inset ? RR_MAP_INSET_VIEW_WIDTH : surface_w, span = RR_MAP_WIDE_SPAN * height / 480;
    *x = (inset ? inset_x : 0) + (RR_MAP_BOX_LEFT * height + 240) / 480;
    *y = (inset ? inset_y : 0) + (box_top * height + 240) / 480;
    if (view_w > span) *x += (view_w - span) / 2;
    return *x >= 0 && *y >= 0 && *x + box_w <= surface_w && *y + box_h <= surface_h;
}

void rr_course_map_paint(const RRCourseMap *map, const RRMapColors *colors, uint8_t *bits, int pitch, int x, int y)
{
    for (int i = 0; i < map->mark_count; i++) {
        const RRMapMark *m = &map->marks[i];
        uint8_t *d = bits + (ptrdiff_t)(y + m->y) * pitch + x + m->x;
        *d = colors->lut[m->tone][*d];
    }
}

static void clip(int *x0, int *y0, int *x1, int *y1, int width, int height)
{
    if (*x0 < 0) *x0 = 0;
    if (*y0 < 0) *y0 = 0;
    if (*x1 >= width) *x1 = width - 1;
    if (*y1 >= height) *y1 = height - 1;
}

void rr_course_map_paint_rider(const RRMapColors *colors, uint8_t *bits, int pitch, int width, int height, float cx,
                               float cy, float radius, bool cop)
{
    int solid = cop ? RR_MAP_COP : RR_MAP_RIVAL, soft = cop ? RR_MAP_COP_SOFT : RR_MAP_RIVAL_SOFT;
    float core = radius - 0.4f > 0.71f ? radius - 0.4f : 0.71f;
    int x0 = (int)floor(cx - radius - 1.5f), x1 = (int)ceil(cx + radius + 1.5f);
    int y0 = (int)floor(cy - radius - 1.5f), y1 = (int)ceil(cy + radius + 1.5f);
    clip(&x0, &y0, &x1, &y1, width, height);
    for (int y = y0; y <= y1; y++) {
        uint8_t *row = bits + (ptrdiff_t)y * pitch;
        for (int x = x0; x <= x1; x++) {
            float ex = x + 0.5f - cx, ey = y + 0.5f - cy, d = ex * ex + ey * ey;
            if (d < core * core) row[x] = colors->lut[solid][row[x]];
            else if (d < (radius + 0.4f) * (radius + 0.4f)) row[x] = colors->lut[soft][row[x]];
            else if (d < (radius + 1.1f) * (radius + 1.1f)) row[x] = colors->lut[RR_MAP_DARK][row[x]];
        }
    }
}

void rr_course_map_paint_player(const RRMapColors *colors, uint8_t *bits, int pitch, int width, int height, float cx,
                                float cy, float radius)
{
    int x0 = (int)floor(cx - radius - 2.0f), x1 = (int)ceil(cx + radius + 2.0f);
    int y0 = (int)floor(cy - radius - 2.0f), y1 = (int)ceil(cy + radius + 2.0f);
    clip(&x0, &y0, &x1, &y1, width, height);
    for (int y = y0; y <= y1; y++) {
        uint8_t *row = bits + (ptrdiff_t)y * pitch;
        for (int x = x0; x <= x1; x++) {
            float ex = x + 0.5f - cx, ey = y + 0.5f - cy, d = (float)sqrt(ex * ex + ey * ey), inner = radius + 0.5f - d;
            if (inner > 0.0f) {
                int level = (int)(inner * 4.0f + 0.5f);
                row[x] = colors->lut[RR_MAP_DOT1 + (level > 3 ? 3 : level)][row[x]];
            } else if (d < radius + 1.5f) {
                row[x] = colors->lut[RR_MAP_DEEP][row[x]];
            }
        }
    }
}
