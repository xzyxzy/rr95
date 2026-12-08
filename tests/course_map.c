#include <windows.h>
#include <ddraw.h>
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define RR_TRACK_RECORDS
#define RR_DISPLAY_RECORDS
#define RR_RENDERREC_TILES_ONLY
#include "RENDERREC.H"
#include "TRACKREC.H"
#include "DISPLIST.H"
#include "RECORDS.H"

#include "../src/features/course_map.h"
#include "../src/features/cd_player.h"
#include "../src/features/race_music.h"
#include "../src/renderer/course_map_shape.h"
#include "../src/compat/course_map_bridge.h"
#include "../src/compat/opponents_bridge.h"
#include "../src/settings/feature_flags.h"

static int failures;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)

BYTE g_bHiRes = 1, g_bInset, g_bBackBufferDDLocked;
signed char g_bMiniDash;
static RRCdMode cd_mode = RR95_CD_POPUP;
static bool race_music = true;
RRCdMode rr95_cd_player_mode(void) { return cd_mode; }
bool rr95_race_music_enabled(void) { return race_music; }
static bool sharp_text;
bool rr95_sharp_text_enabled(void) { return sharp_text; }
int g_dwInsetX, g_dwInsetY;
DWORD g_dwRaceLoopActive, g_dwFrameCounter;
BYTE g_abFullBrightPalette[0x400];
LPDIRECTDRAWSURFACE g_pBackBufferDDSurface;
struct Racer *g_pPlayerRacer, *g_pCopRacer;
struct RingSegment g_aRingSegments[128];
struct NodChunk *g_pCourseNodChunk;
static struct Racer *field_bikes[16];
RR95Field rr95_field = {field_bikes, NULL, 16};
static int wide_inset = -1;

void shim_log(const char *format, ...) { (void)format; }
int rr95_wide_scene_inset(int inset) { return wide_inset >= 0 ? wide_inset : inset; }

static RRCourseMap map;

static RRMapNode road(int tiles, const signed char *path, int next, int finish)
{
    RRMapNode n = {RR_MAP_ROAD, {next, -1}, -1, tiles, true, path, path ? tiles : 0, finish, 0};
    return n;
}

static RRMapPoint box_at(int leaf, float tile) { return rr_course_map_to_box(&map, rr_course_map_spot(&map, leaf, tile)); }

static bool in_view(float o) { return !map.race_only || (o >= map.route_from && o <= map.route_to); }

/* The shown road stays inside the margin, starts at the left margin and is as tall as the box allows
   or drawn at the largest scale. */
static bool fits_box(void)
{
    float lo_x = 1e30f, hi_x = -1e30f, lo_y = 1e30f, hi_y = -1e30f, room = 6.0f * map.view_height / 480.0f;
    for (int i = 0; i < map.leaf_count; i++)
        for (int t = 0; t <= map.leaves[i].tiles; t++) {
            if (!in_view(rr_course_map_order(&map, i, (float)t))) continue;
            RRMapPoint b = rr_course_map_to_box(&map, map.points[map.leaves[i].first + t]);
            lo_x = fminf(lo_x, b.x), hi_x = fmaxf(hi_x, b.x), lo_y = fminf(lo_y, b.y), hi_y = fmaxf(hi_y, b.y);
        }
    bool inside = lo_x >= room - 0.5f && hi_x <= map.box_w - room + 0.5f && lo_y >= room - 0.5f &&
                  hi_y <= map.box_h - room + 0.5f;
    bool tall = hi_y - lo_y >= map.box_h - 2 * room - 2.0f ||
                map.ky >= 1.0f / 256.0f * (map.view_height > 480 ? map.view_height / 480.0f : 1.0f) - 1e-9f;
    return inside && tall && fabsf(lo_x - room) < 0.5f && map.kx <= map.ky * 3.0f * (1.0f + 1e-5f);
}

static void test_straight_projection(void)
{
    RRMapNode nodes[] = {road(2000, NULL, -1, 1500)};
    CHECK(rr_course_map_walk(&map, nodes, 1, 0));
    CHECK(map.leaf_count == 1 && map.point_count == 2001 && map.fork_count == 0);
    CHECK(map.finish_leaf == 0 && map.finish_tile == 1500);
    CHECK(fabsf(map.points[2000].y - 2000 * 256.0f) < 1.0f && fabsf(map.points[2000].x) < 1e-3f);
    CHECK(rr_course_map_leaf_of(&map, 0) == 0 && rr_course_map_leaf_of(&map, 1) == -1);
    rr_course_map_shape(&map, -1, 0);
    CHECK(map.start_leaf == 0 && map.start_tile == RR_MAP_START_TILE);
    CHECK(map.route_tiles == 1500 - RR_MAP_START_TILE);
    for (int race = 0; race < 2; race++) {
        rr_course_map_layout(&map, 480, race);
        CHECK(map.box_w == 150 && map.box_h == 230 && map.view_height == 480 && map.race_only == race);
        RRMapPoint start = box_at(0, race ? (float)RR_MAP_START_TILE : 0.0f), end = box_at(0, race ? 1500.0f : 2000.0f);
        CHECK(start.y > end.y);
        CHECK(fabsf(start.y - (230 - 6)) < 1.0f && fabsf(end.y - 6) < 1.0f);
        CHECK(fabsf(start.x - end.x) < 0.01f);
        float last = 1e9f;
        for (int t = 0; t <= 2000; t += 50) {
            RRMapPoint b = box_at(0, (float)t);
            CHECK(b.y < last);
            last = b.y;
        }
    }
}

static void test_scaling(void)
{
    RRMapNode shortest[] = {road(100, NULL, -1, 90)};
    CHECK(rr_course_map_walk(&map, shortest, 1, 0));
    rr_course_map_shape(&map, -1, 0);
    rr_course_map_layout(&map, 480, false);
    CHECK(fabsf(map.ky - 1.0f / 256.0f) < 1e-7f);
    RRMapPoint a = box_at(0, 0.0f), b = box_at(0, 100.0f);
    CHECK(fabsf((a.y - b.y) - 100.0f) < 0.5f);
    CHECK(a.y < 230 && b.y > 0);

    static signed char wiggle[6000 * 2];
    for (int t = 0; t < 6000; t++) wiggle[t * 2] = (signed char)((t / 150) % 2 ? 40 : -40);
    RRMapNode longest[] = {road(6000, wiggle, -1, 5800)};
    CHECK(rr_course_map_walk(&map, longest, 1, 0));
    rr_course_map_shape(&map, -1, 0);
    const int heights[] = {240, 480, 540, 720, 1080};
    for (unsigned i = 0; i < sizeof heights / sizeof heights[0]; ++i) {
        int h = heights[i];
        for (int race = 0; race < 2; race++) {
            rr_course_map_layout(&map, h, race);
            CHECK(map.view_height == h);
            CHECK(map.box_w == (150 * h + 240) / 480 && map.box_h == (230 * h + 240) / 480);
            CHECK(fits_box() && map.mark_count > 0);
            bool inside = true;
            for (int k = 0; k < map.mark_count; k++)
                inside &= map.marks[k].x >= 0 && map.marks[k].y >= 0 && map.marks[k].x < map.box_w && map.marks[k].y < map.box_h;
            CHECK(inside);
        }
    }
    RRMapNode limit = road(RR_MAP_MAX_POINTS - 1, NULL, -1, 0);
    CHECK(rr_course_map_walk(&map, &limit, 1, 0) && map.point_count == RR_MAP_MAX_POINTS);
    ++limit.tiles;
    CHECK(!rr_course_map_walk(&map, &limit, 1, 0));
}

static void build_fork(RRMapNode *nodes, const signed char *bends, int first_branch)
{
    nodes[0] = road(300, bends, 1, 0);
    nodes[1] = (RRMapNode){RR_MAP_SPLIT, {2, 3}, -1, 0, false, NULL, 0, 0, first_branch};
    nodes[2] = road(240, bends, 4, 0);
    nodes[3] = road(160, bends ? bends + 600 : NULL, 4, 0);
    nodes[4] = (RRMapNode){RR_MAP_MERGE, {-1, -1}, 5, 0, false, NULL, 0, 0, 0};
    nodes[5] = road(500, bends, -1, 400);
}

/* Which side of the line from a to b the point p is on, in box pixels; negative is the left. */
static float side_of(RRMapPoint a, RRMapPoint b, RRMapPoint p)
{
    float dx = b.x - a.x, dy = b.y - a.y, len = sqrtf(dx * dx + dy * dy);
    return len > 0.0f ? (dx * (p.y - a.y) - dy * (p.x - a.x)) / len : 0.0f;
}

static void test_fork(void)
{
    RRMapNode nodes[6];
    static signed char bends[1200 * 2];
    for (int t = 0; t < 1200; t++) bends[t * 2] = (signed char)(t % 300 < 60 ? 12 : t % 300 >= 150 && t % 300 < 190 ? -15 : 0);
    build_fork(nodes, NULL, 0);
    CHECK(rr_course_map_walk(&map, nodes, 6, 0));
    CHECK(map.leaf_count == 4 && map.fork_count == 1);
    CHECK(map.forks[0].a0 == 1 && map.forks[0].a1 == 2 && map.forks[0].b0 == 2 && map.forks[0].b1 == 3);
    CHECK(map.forks[0].first_is_left == 1);
    int b1 = rr_course_map_leaf_of(&map, 2), b2 = rr_course_map_leaf_of(&map, 3), after = rr_course_map_leaf_of(&map, 5);
    CHECK(b1 == 1 && b2 == 2 && after == 3);
    CHECK(fabsf(rr_course_map_order(&map, b2, 160.0f) - rr_course_map_order(&map, b1, 240.0f)) < 1e-3f);
    CHECK(fabsf(map.leaves[b2].step - 1.5f) < 1e-6f);
    CHECK(map.finish_leaf == after && map.finish_tile == 400);
    for (int first = 0; first < 2; first++)
        for (int curved = 0; curved < 2; curved++) {
            build_fork(nodes, curved ? bends : NULL, first);
            CHECK(rr_course_map_walk(&map, nodes, 6, 0) && map.forks[0].first_is_left == !first);
            int left = rr_course_map_leaf_of(&map, 2), right = rr_course_map_leaf_of(&map, 3);
            float left_tiles = 240.0f, right_tiles = 160.0f;
            rr_course_map_shape(&map, -1, 0);
            for (int race = 0; race < 2; race++) {
                rr_course_map_layout(&map, 480, race);
                CHECK(fits_box());
                RRMapPoint s1 = box_at(left, 0.0f), s2 = box_at(right, 0.0f);
                RRMapPoint e1 = box_at(left, left_tiles), e2 = box_at(right, right_tiles);
                CHECK(fabsf(s1.x - s2.x) < 0.5f && fabsf(s1.y - s2.y) < 0.5f);
                CHECK(fabsf(e1.x - e2.x) < 0.5f && fabsf(e1.y - e2.y) < 0.5f);
                RRMapPoint m1 = rr_course_map_mark(&map, left, left_tiles / 2), m2 = rr_course_map_mark(&map, right, right_tiles / 2);
                CHECK(curved || (m1.x + 3.0f < m2.x && fabsf(m1.y - m2.y) < 2.0f));
                CHECK(side_of(s1, e1, m1) + 3.0f < side_of(s1, e1, m2));
            }
        }
}

typedef struct Course {
    const char *name;
    int finish[5];
} Course;

/* Finish lines as course orders. */
static const Course courses[] = {
    {"city", {1821, 2840, 3865, 4510, 5419}},
    {"penin", {1818, 2719, 3642, 4963, 5532}},
    {"pacific", {1862, 2719, 3685, 4215, 5361}},
    {"sierra", {1810, 2650, 3295, 4205, 5566}},
    {"napa", {1715, 2565, 3570, 4280, 6164}},
};

static bool at_order(int from, int to, float o, int *leaf, float *tile)
{
    for (int i = from; i < to; i++) {
        const RRMapLeaf *l = &map.leaves[i];
        if (o >= l->order && o <= l->order + l->step * l->tiles) {
            *leaf = i;
            *tile = (o - l->order) / l->step;
            return true;
        }
    }
    return false;
}

static RRMapNode dump_nodes[RR_MAP_MAX_NODES];
static signed char *dump_path[RR_MAP_MAX_LEAVES];
static int dump_tiles[RR_MAP_MAX_LEAVES], dump_prev[RR_MAP_MAX_LEAVES], dump_fork[RR_MAP_MAX_FORKS][5];
static double dump_order[RR_MAP_MAX_LEAVES], dump_step[RR_MAP_MAX_LEAVES];
static int dump_leaves, dump_forks, dump_start[2];

static int dump_child(int leaf)
{
    for (int i = 0; i < dump_leaves; i++)
        if (dump_prev[i] == leaf) return i;
    return -1;
}

static bool load_dump(const char *file)
{
    FILE *f = fopen(file, "r");
    if (!f) return false;
    char text[512];
    dump_leaves = dump_forks = 0;
    while (fgets(text, sizeof text, f)) {
        int a[6];
        double o, s;
        if (sscanf(text, "L %d node %*d tiles %d prev %d order %lf step %lf", &a[0], &a[1], &a[2], &o, &s) == 5 &&
            a[0] >= 0 && a[0] < RR_MAP_MAX_LEAVES && a[1] > 0) {
            dump_tiles[a[0]] = a[1], dump_prev[a[0]] = a[2], dump_order[a[0]] = o, dump_step[a[0]] = s;
            free(dump_path[a[0]]);
            dump_path[a[0]] = calloc((size_t)a[1] * 2, 1);
            if (a[0] + 1 > dump_leaves) dump_leaves = a[0] + 1;
        } else if (sscanf(text, "P %d %d %d", &a[0], &a[1], &a[2]) == 3 && a[0] >= 0 && a[0] < dump_leaves &&
                   dump_path[a[0]] && a[1] >= 0 && a[1] < dump_tiles[a[0]]) {
            dump_path[a[0]][a[1] * 2] = (signed char)a[2];
        } else if (sscanf(text, "K %d %d %d %d %d %d", &a[0], &a[1], &a[2], &a[3], &a[4], &a[5]) == 6 &&
                   dump_forks < RR_MAP_MAX_FORKS) {
            memcpy(dump_fork[dump_forks++], a + 1, sizeof dump_fork[0]);
        } else if (sscanf(text, "B leaves %*d forks %*d start %d %d", &a[0], &a[1]) == 2) {
            dump_start[0] = a[0], dump_start[1] = a[1];
        }
    }
    fclose(f);
    return dump_leaves > 0 && dump_leaves + 2 * dump_forks <= RR_MAP_MAX_NODES;
}

static void dump_tree(int finish_order)
{
    int fl = -1, ft = 0;
    for (int i = 0; i < dump_leaves && fl < 0; i++)
        if (fabs(dump_step[i] - 1.0) < 1e-4 && dump_order[i] <= finish_order && finish_order <= dump_order[i] + dump_tiles[i])
            fl = i, ft = (int)(finish_order - dump_order[i] + 0.5);
    for (int i = 0; i < dump_leaves; i++) {
        int next = dump_child(i);
        for (int k = 0; k < dump_forks; k++)
            if (dump_prev[dump_fork[k][0]] == i) next = dump_leaves + k;
        for (int k = dump_forks - 1; k >= 0; k--)
            if (i == dump_fork[k][1] - 1 || i == dump_fork[k][3] - 1) next = dump_leaves + dump_forks + k;
        dump_nodes[i] = road(dump_tiles[i], dump_path[i], next, i == fl ? ft : 0);
    }
    for (int k = 0; k < dump_forks; k++) {
        int pick = !dump_fork[k][4];
        RRMapNode split = {RR_MAP_SPLIT, {0, 0}, -1, 0, false, NULL, 0, 0, pick};
        split.link[pick] = dump_fork[k][0];
        split.link[1 - pick] = dump_fork[k][2];
        dump_nodes[dump_leaves + k] = split;
        dump_nodes[dump_leaves + dump_forks + k] =
            (RRMapNode){RR_MAP_MERGE, {-1, -1}, dump_child(dump_fork[k][1] - 1), 0, false, NULL, 0, 0, 0};
    }
}

/* A split's apLink[0] is the left road in the game. Checks that its arm is drawn left of the other arm
   all along each fork, with a player on either branch drawn on that branch's arm. */
static int check_fork_sides(const char *name, int level)
{
    int checked = 0;
    for (int k = 0; k < map.fork_count && k < RR_MAP_MAX_FORKS; k++) {
        const RRMapFork *f = &map.forks[k];
        const RRMapLeaf *last = &map.leaves[f->a1 - 1];
        float o0 = map.leaves[f->a0].order, o1 = last->order + last->step * last->tiles;
        bool a_left = f->a0 == (dump_fork[k][4] ? dump_fork[k][0] : dump_fork[k][2]);
        int left_from = a_left ? f->a0 : f->b0, left_to = a_left ? f->a1 : f->b1;
        int right_from = a_left ? f->b0 : f->a0, right_to = a_left ? f->b1 : f->a1;
        RRMapPoint s = box_at(f->a0, 0.0f), e = box_at(f->a1 - 1, (float)last->tiles);
        int wrong = 0, samples = 0;
        for (int i = 1; i < 20; i++) {
            float o = o0 + (o1 - o0) * i / 20.0f, lt, rt;
            int ll, rl;
            if (!at_order(left_from, left_to, o, &ll, &lt) || !at_order(right_from, right_to, o, &rl, &rt)) continue;
            if (!in_view(o)) continue;
            RRMapPoint on_left = rr_course_map_mark(&map, ll, lt), on_right = rr_course_map_mark(&map, rl, rt);
            samples++;
            wrong += !(side_of(s, e, on_left) < side_of(s, e, on_right));
        }
        if (wrong) fprintf(stderr, "%s level %d fork %d: left arm drawn right at %d of %d points\n", name, level + 1, k, wrong, samples);
        CHECK(wrong == 0);
        checked += samples > 0;
    }
    return checked;
}

/* RR95_COURSE_MAP_DUMPS names a folder of course map dumps (city.txt and so on).
   They hold game data, so they stay out of the repo. */
static void test_real_courses(void)
{
    const char *folder = getenv("RR95_COURSE_MAP_DUMPS");
    if (!folder || !*folder) {
        puts("Real course maps skipped: RR95_COURSE_MAP_DUMPS is not set.");
        return;
    }
    int races = 0, forks = 0;
    for (unsigned c = 0; c < sizeof courses / sizeof courses[0]; ++c) {
        char file[1024];
        snprintf(file, sizeof file, "%s/%s.txt", folder, courses[c].name);
        CHECK(load_dump(file));
        for (int level = 0; level < 5; level++) {
            dump_tree(courses[c].finish[level]);
            CHECK(rr_course_map_walk(&map, dump_nodes, dump_leaves + 2 * dump_forks, 0) && map.leaf_count == dump_leaves);
            rr_course_map_shape(&map, dump_start[0], dump_start[1]);
            CHECK(map.finish_leaf >= 0 && map.fork_count == dump_forks);
            for (int race = 0; race < 2; race++) {
                if (!race && level) continue;
                const int heights[] = {240, 480, 720};
                for (int h = 0; h < 3; h++) {
                    rr_course_map_layout(&map, heights[h], race);
                    CHECK(fits_box());
                    RRMapPoint start = box_at(map.start_leaf, (float)map.start_tile);
                    RRMapPoint finish = box_at(map.finish_leaf, (float)map.finish_tile);
                    CHECK(start.y > finish.y + (race ? map.box_h / 2 : 0));
                    int sides = check_fork_sides(courses[c].name, level);
                    if (race && h == 1) forks += sides;
                }
            }
            races++;
        }
    }
    for (int i = 0; i < RR_MAP_MAX_LEAVES; i++) {
        free(dump_path[i]);
        dump_path[i] = NULL;
    }
    printf("Real course maps: %d races on 5 courses and %d fork crossings checked, every arm on the game's side.\n",
           races, forks);
}

static void test_glide(void)
{
    RRMapNode nodes[] = {road(1000, NULL, -1, 900)};
    rr_course_map_walk(&map, nodes, 1, 0);
    rr_course_map_shape(&map, -1, 0);
    rr_course_map_layout(&map, 480, false);
    RRMapGlide g;
    memset(&g, 0, sizeof g);
    rr_course_map_glide(&map, &g, 0, 100.0f, 1);
    CHECK(g.seen && g.shown == 100.0f && g.goal == 100.0f);
    rr_course_map_glide(&map, &g, 0, 103.0f, 1);
    CHECK(g.shown > 100.0f && g.shown <= 103.0f);
    for (int i = 0; i < 40; i++) rr_course_map_glide(&map, &g, 0, 103.0f, 1);
    CHECK(g.shown == 103.0f);
    rr_course_map_glide(&map, &g, 0, 400.0f, 1);
    float first = g.shown;
    CHECK(first > 103.0f && first < 400.0f);
    for (int i = 0; i < 31; i++) rr_course_map_glide(&map, &g, 0, 400.0f, 1);
    CHECK(g.shown == 400.0f);
    RRMapPoint a = rr_course_map_glide_box(&map, &g), b = rr_course_map_to_box(&map, rr_course_map_spot(&map, 0, 400.0f));
    CHECK(fabsf(a.x - b.x) < 1e-3f && fabsf(a.y - b.y) < 1e-3f);
    RRMapPoint mid = rr_course_map_spot(&map, 0, 10.5f);
    CHECK(fabsf(mid.y - 10.5f * 256.0f) < 0.5f);
    RRMapPoint past = rr_course_map_spot(&map, 0, 5000.0f), last = map.points[1000];
    CHECK(past.x == last.x && past.y == last.y);
}

static int tone_count(int first, int last)
{
    int n = 0;
    for (int i = 0; i < map.mark_count; i++) n += map.marks[i].tone >= first && map.marks[i].tone <= last;
    return n;
}

static bool marks_inside(void)
{
    for (int i = 0; i < map.mark_count; i++)
        if (map.marks[i].x < 0 || map.marks[i].y < 0 || map.marks[i].x >= map.box_w || map.marks[i].y >= map.box_h)
            return false;
    return true;
}

static void test_room_and_race(void)
{
    static signed char bends[6000 * 2];
    for (int t = 0; t < 6000; t++) bends[t * 2] = (signed char)((t / 300) % 2 ? 30 : -30);
    RRMapNode nodes[] = {road(6000, bends, -1, 3000)};
    CHECK(rr_course_map_walk(&map, nodes, 1, 0));
    rr_course_map_shape(&map, 0, 100);
    CHECK(map.route_tiles == 2900 && map.route_from == 100.0f && map.route_to == 3000.0f);
    CHECK(map.route_span_y < map.span_y && map.route_span_y > 0.0f);

    rr_course_map_layout(&map, 480, false);
    CHECK(map.box_w == 150 && map.box_h == RR_MAP_BOX_H && !map.race_only && fits_box() && marks_inside());
    CHECK(tone_count(RR_MAP_FAINT1, RR_MAP_FAINT4) > 0 && tone_count(RR_MAP_LINE1, RR_MAP_LINE4) > 0);
    float whole_ky = map.ky;

    rr_course_map_layout(&map, 480, true);
    CHECK(map.race_only && map.box_w == 150 && map.box_h == RR_MAP_BOX_H && fits_box() && map.ky > 1.8f * whole_ky);
    CHECK(tone_count(RR_MAP_FAINT1, RR_MAP_FAINT4) == 0 && tone_count(RR_MAP_LINE1, RR_MAP_LINE4) > 0 && marks_inside());
    RRMapPoint start = rr_course_map_mark(&map, 0, 100.0f), finish = rr_course_map_mark(&map, 0, 3000.0f);
    CHECK(start.y > finish.y + 200.0f && start.y < map.box_h && finish.y > 0);
    RRMapPoint behind = rr_course_map_mark(&map, 0, 20.0f), past = rr_course_map_mark(&map, 0, 5000.0f);
    CHECK(behind.x == start.x && behind.y == start.y && past.x == finish.x && past.y == finish.y);
    RRMapGlide g;
    memset(&g, 0, sizeof g);
    rr_course_map_glide(&map, &g, 0, 40.0f, 1);
    RRMapPoint parked = rr_course_map_glide_box(&map, &g);
    CHECK(parked.x == start.x && parked.y == start.y);
    rr_course_map_layout(&map, 720, true);
    CHECK(map.box_h == RR_MAP_BOX_H * 3 / 2 && marks_inside() && fits_box());
    rr_course_map_layout(&map, 240, true);
    CHECK(map.box_h == (RR_MAP_BOX_H + 1) / 2 && marks_inside() && fits_box());

    RRMapNode shorter[] = {road(6000, bends, -1, 600)};
    CHECK(rr_course_map_walk(&map, shorter, 1, 0));
    rr_course_map_shape(&map, 0, 100);
    CHECK(map.route_tiles == 500);
    rr_course_map_layout(&map, 480, true);
    CHECK(marks_inside() && fits_box());
    RRMapNode tiny[] = {road(6000, bends, -1, 140)};
    CHECK(rr_course_map_walk(&map, tiny, 1, 0));
    rr_course_map_shape(&map, 0, 100);
    rr_course_map_layout(&map, 480, true);
    CHECK(fabsf(map.ky - 1.0f / 256.0f) < 1e-7f && marks_inside() && fits_box());
    RRMapNode open_end[] = {road(2000, NULL, -1, 0)};
    CHECK(rr_course_map_walk(&map, open_end, 1, 0));
    rr_course_map_shape(&map, 0, 500);
    CHECK(map.finish_leaf < 0 && map.route_tiles == 1500);
    rr_course_map_layout(&map, 480, true);
    RRMapPoint end = rr_course_map_mark(&map, 0, 2000.0f), before = rr_course_map_mark(&map, 0, 100.0f);
    CHECK(before.y > end.y && rr_course_map_mark(&map, 0, 500.0f).y == before.y && marks_inside());
}

static void test_origin(void)
{
    int x, y;
    CHECK(rr_course_map_origin(true, false, 0, 0, 640, 480, 150, 230, RR_MAP_BOX_TOP, &x, &y) && x == 14 && y == 64);
    CHECK(rr_course_map_origin(false, false, 0, 0, 320, 240, 75, 115, RR_MAP_BOX_TOP, &x, &y) && x == 7 && y == 32);
    CHECK(rr_course_map_origin(false, true, 160, 120, 640, 480, 75, 115, RR_MAP_BOX_TOP, &x, &y) && x == 167 && y == 152);
    CHECK(rr_course_map_origin(true, false, 0, 0, 853, 480, 150, 230, RR_MAP_MINIDASH_TOP, &x, &y) && x == 14 && y == 24);
    CHECK(rr_course_map_origin(true, false, 0, 0, 2048, 480, 150, 230, RR_MAP_BOX_TOP, &x, &y) && x == 14 + (2048 - 1136) / 2);
    CHECK(rr_course_map_origin(false, false, 0, 0, 1024, 240, 75, 115, RR_MAP_MINIDASH_TOP, &x, &y) && x == 7 + (1024 - 568) / 2 && y == 12);
    CHECK(!rr_course_map_origin(true, false, 0, 0, 160, 120, 150, 230, RR_MAP_BOX_TOP, &x, &y));
}

static void make_palette(uint8_t *pal)
{
    for (int i = 0; i < 256; i++) {
        int r = 0, g = 0, b = 0;
        if (i >= 1 && i < 217) {
            int k = i - 1;
            r = k / 36 * 51;
            g = k / 6 % 6 * 51;
            b = k % 6 * 51;
        } else if (i >= 217) {
            r = g = b = (i - 217) * 6;
        }
        pal[i * 4] = (uint8_t)r;
        pal[i * 4 + 1] = (uint8_t)g;
        pal[i * 4 + 2] = (uint8_t)b;
    }
}

static void test_colors(void)
{
    RRMapColors colors;
    uint8_t pal[1024];
    make_palette(pal);
    rr_course_map_colors(&colors, pal);
    uint8_t red = colors.lut[RR_MAP_DOT4][0];
    CHECK(pal[red * 4] > 200 && pal[red * 4 + 1] < 80 && pal[red * 4 + 2] < 60);
    uint8_t dark = colors.lut[RR_MAP_DARK][217 + 30];
    CHECK(pal[dark * 4] < pal[(217 + 30) * 4]);
    CHECK(!rr_course_map_watch(&colors, pal));
    pal[200 * 4] ^= 0x40;
    rr_course_map_watch(&colors, pal);
    CHECK(colors.moving[200] && !colors.moving[201]);
    rr_course_map_colors(&colors, pal);
    CHECK(!colors.moving[200]);
    uint8_t frame[64 * 64];
    memset(frame, 230, sizeof frame);
    rr_course_map_paint_rider(&colors, frame, 64, 64, 64, 2.0f, 2.0f, 1.9f, false);
    CHECK(frame[2 * 64 + 2] == colors.lut[RR_MAP_RIVAL][230]);
    CHECK(frame[40 * 64 + 40] == 230);
}

static uint8_t pixels[1080 * 1920];
static int surface_w = 640, surface_h = 480, locks;

static HRESULT WINAPI fake_lock(IDirectDrawSurface *self, LPRECT rect, LPDDSURFACEDESC desc, DWORD flags, HANDLE event)
{
    (void)self; (void)rect; (void)flags; (void)event;
    ++locks;
    desc->lpSurface = pixels;
    desc->lPitch = surface_w;
    desc->dwWidth = (DWORD)surface_w;
    desc->dwHeight = (DWORD)surface_h;
    desc->ddpfPixelFormat.dwRGBBitCount = 8;
    return DD_OK;
}

static HRESULT WINAPI fake_unlock(IDirectDrawSurface *self, LPVOID bits)
{
    (void)self; (void)bits;
    return DD_OK;
}

static IDirectDrawSurfaceVtbl surface_table;
static IDirectDrawSurface surface = {&surface_table};
static struct TileNode tree[6];
static struct CourseSegment segments[4];
static struct NodChunk chunk;
static struct Racer player, rivals[3], cop;
static unsigned char path_bytes[4][sizeof(struct PathChunk) + 2 * 600];

static void add_segment(int node, int segment, int tiles, int finish)
{
    struct PathChunk *path = (struct PathChunk *)path_bytes[segment];
    path->nCount = tiles;
    for (int t = 0; t < tiles; t++)
        path_bytes[segment][offsetof(struct PathChunk, abTile) + t * 2] = (unsigned char)(t / 40 % 2 ? 20 : -20);
    segments[segment].nLength = tiles;
    segments[segment].pPath = path;
    segments[segment].nFinishOffset = finish;
    tree[node].nType = COURSE_NODE_SEGMENT;
    tree[node].pSegment = &segments[segment];
    tree[node].nLength = tiles;
}

static void build_game_course(void)
{
    memset(tree, 0, sizeof tree);
    add_segment(0, 0, 300, 0);
    tree[0].apLink[0] = &tree[1];
    tree[1].nType = COURSE_NODE_SPLIT;
    tree[1].apLink[0] = &tree[2];
    tree[1].apLink[1] = &tree[3];
    add_segment(2, 1, 240, 0);
    tree[2].apLink[0] = &tree[4];
    add_segment(3, 2, 160, 0);
    tree[3].apLink[0] = &tree[4];
    tree[4].nType = COURSE_NODE_MERGE;
    tree[4].pTrunk = &tree[5];
    add_segment(5, 3, 500, 420);
    chunk.pRoot = &tree[0];
    g_pCourseNodChunk = &chunk;

    struct RingSegment *ring = &g_aRingSegments[3];
    ring->nPosition = 60 << 8;
    ring->aTiles[0].pNode = &tree[0];
    ring->aTiles[0].nNodePosition = 60 << 8;
    ring->aTiles[0].pSegment = ring;
    player.nZ = (60 << 8) + 128;
    player.pTile = (BYTE *)&ring->aTiles[0];
    g_pPlayerRacer = &player;
    for (int i = 0; i < 3; i++) {
        rivals[i].pCourseNode = &tree[i == 2 ? 3 : 5];
        rivals[i].nCourseOffset = (100 + i * 50) << 8;
        field_bikes[i + 1] = &rivals[i];
    }
    rivals[1].bFlags = 0x10;
    cop.pCourseNode = &tree[0];
    cop.nCourseOffset = 40 << 8;
    g_pCopRacer = &cop;
    rr95_field.nSlots = 16;
}

static int count_color(int x0, int y0, int w, int h, uint8_t color)
{
    int n = 0;
    for (int y = y0; y < y0 + h; y++)
        for (int x = x0; x < x0 + w; x++) n += pixels[y * surface_w + x] == color;
    return n;
}

static void test_smooth_drawing(const uint8_t *before)
{
    sharp_text = true;
    memset(pixels, 230, sizeof pixels);
    rr95_course_map_draw();
    CHECK(!memcmp(before, pixels, sizeof pixels));
    RRMapFrame f;
    CHECK(rr95_course_map_frame(&f) && f.map && f.x == 14 && f.picture_w == surface_w && f.picture_h == surface_h);
    if (!f.map) {
        sharp_text = false;
        return;
    }
    CHECK(f.y == 64 && f.map->box_h == RR_MAP_BOX_H && f.dot_count >= 3);
    CHECK(f.dots[f.dot_count - 1].kind == RR_MAP_DOT_PLAYER);
    int cops = 0, rivals_seen = 0;
    for (int i = 0; i < f.dot_count; i++) {
        cops += f.dots[i].kind == RR_MAP_DOT_COP;
        rivals_seen += f.dots[i].kind == RR_MAP_DOT_RIVAL;
        CHECK(f.dots[i].x >= 0 && f.dots[i].y >= 0 && f.dots[i].x <= f.map->box_w && f.dots[i].y <= f.map->box_h);
    }
    CHECK(cops == 1 && rivals_seen >= 2);

    float scale = 2.25f, unit = 2.25f;
    int w, h;
    rr_course_map_smooth_size(f.map, scale, &w, &h);
    CHECK(w == (int)ceilf(f.map->box_w * scale) + 2 * RR_MAP_SMOOTH_PAD &&
          h == (int)ceilf(f.map->box_h * scale) + 2 * RR_MAP_SMOOTH_PAD);
    uint32_t *art = calloc((size_t)w * h, sizeof *art);
    CHECK(art != NULL);
    if (!art) {
        sharp_text = false;
        return;
    }
    RRMapCanvas canvas = {art, w, h};
    CHECK(rr_course_map_smooth_route(f.map, scale, unit, &canvas));
    int light = 0, partial = 0;
    for (int i = 0; i < w * h; i++) {
        uint32_t a = art[i] >> 24;
        light += a == 255 && ((art[i] >> 16) & 0xff) > 200;
        partial += a > 0 && a < 255;
    }
    CHECK(light > 100 && partial > light / 2 && art[0] == 0 && art[w * h - 1] == 0);
    rr_course_map_smooth_dot(&canvas, 20, 20, unit, RR_MAP_DOT_PLAYER);
    uint32_t centre = art[(20 + RR_MAP_SMOOTH_PAD) * w + 20 + RR_MAP_SMOOTH_PAD];
    CHECK(centre >> 24 == 255 && ((centre >> 16) & 0xff) > 240 && ((centre >> 8) & 0xff) < 60);
    float rival = rr_course_map_dot_radius(RR_MAP_DOT_RIVAL, unit), player = rr_course_map_dot_radius(RR_MAP_DOT_PLAYER, unit);
    CHECK(player >= 2.4f * rival && rival < 3.0f && rr_course_map_dot_radius(RR_MAP_DOT_RIVAL, 0.5f) == 1.2f);
    memset(art, 0, (size_t)w * h * sizeof *art);
    rr_course_map_smooth_dot(&canvas, 40, 40, unit, RR_MAP_DOT_RIVAL);
    rr_course_map_smooth_dot(&canvas, 40 + 3.0f * rival, 40, unit, RR_MAP_DOT_RIVAL);
    int y = 40 + RR_MAP_SMOOTH_PAD, gap_x = (int)(40 + 1.5f * rival) + RR_MAP_SMOOTH_PAD;
    uint32_t between = art[y * w + gap_x], left = art[y * w + 40 + RR_MAP_SMOOTH_PAD];
    CHECK(((left >> 8) & 0xff) > 150 && ((between >> 8) & 0xff) < 100);
    free(art);
    sharp_text = false;
}

static void test_branch_dot(void)
{
    sharp_text = true;
    struct RingSegment *ring = &g_aRingSegments[3];
    struct RoadTile saved = ring->aTiles[0];
    int saved_position = ring->nPosition, saved_z = player.nZ;
    float drawn[2] = {0.0f, 0.0f};
    for (int branch = 0; branch < 2; branch++) {
        int node = 2 + branch, whole = branch ? 80 : 120;
        ring->nPosition = 400 << 8;
        ring->aTiles[0].pNode = &tree[node];
        ring->aTiles[0].nNodePosition = whole << 8;
        player.nZ = (400 << 8) + 128;
        rr95_course_map_draw();
        RRMapFrame f;
        CHECK(rr95_course_map_frame(&f) && f.map && f.dot_count > 0);
        if (!f.map || !f.dot_count) break;
        const RRMapDotAt *d = &f.dots[f.dot_count - 1];
        RRMapPoint want = rr_course_map_mark(f.map, rr_course_map_leaf_of(f.map, node), whole + 0.5f);
        CHECK(d->kind == RR_MAP_DOT_PLAYER && fabsf(d->x - want.x) < 1e-3f && fabsf(d->y - want.y) < 1e-3f);
        drawn[branch] = d->x;
    }
    CHECK(drawn[0] + 3.0f < drawn[1]);
    ring->aTiles[0] = saved;
    ring->nPosition = saved_position;
    player.nZ = saved_z;
    sharp_text = false;
}

static void test_1080p_drawing(uint8_t red)
{
    const int widths[] = {1440, 1920};
    int saved_w = surface_w, saved_h = surface_h;
    surface_h = 1080;
    for (unsigned i = 0; i < sizeof widths / sizeof widths[0]; ++i) {
        surface_w = widths[i];
        memset(pixels, 230, sizeof pixels);
        rr95_course_map_draw();
        RRMapFrame frame;
        CHECK(rr95_course_map_frame(&frame) && frame.map);
        if (!frame.map) continue;
        CHECK(frame.x == 32 && frame.y == 144 && frame.picture_w == surface_w && frame.picture_h == 1080);
        CHECK(frame.map->box_w == 338 && frame.map->box_h == 518 && frame.map->view_height == 1080);
        CHECK(count_color(frame.x, frame.y, 338, 518, red) > 10);
        CHECK(rr95_course_map_bottom(480, 171) == 295);

        unsigned serial = frame.layout_serial;
        sharp_text = true;
        memset(pixels, 230, sizeof pixels);
        rr95_course_map_draw();
        sharp_text = false;
        CHECK(rr95_course_map_frame(&frame) && frame.layout_serial == serial);
        if (frame.map) {
            int w, h;
            rr_course_map_smooth_size(frame.map, 480.0f / frame.picture_h, &w, &h);
            CHECK(abs(w - 2 * RR_MAP_SMOOTH_PAD - RR_MAP_BOX_W) <= 1);
            CHECK(abs(h - 2 * RR_MAP_SMOOTH_PAD - RR_MAP_BOX_H) <= 1);
        }
    }
    surface_w = saved_w;
    surface_h = saved_h;
}

static void test_game_drawing(const char *ini)
{
    surface_table.Lock = fake_lock;
    surface_table.Unlock = fake_unlock;
    g_pBackBufferDDSurface = &surface;
    make_palette(g_abFullBrightPalette);
    build_game_course();
    RRMapColors colors;
    rr_course_map_colors(&colors, g_abFullBrightPalette);
    uint8_t red = colors.lut[RR_MAP_DOT4][0], yellow = colors.lut[RR_MAP_RIVAL][0], blue = colors.lut[RR_MAP_COP][0];
    static uint8_t before[sizeof pixels];
    static struct TileNode tree_before[6];
    static struct Racer racers_before[5];

    remove(ini);
    RRSettings *settings = NULL;
    CHECK(rr_settings_open(ini, &settings) == RR_OK);
    CHECK(rr95_course_map_startup(settings) && !rr95_course_map_enabled());
    memset(pixels, 230, sizeof pixels);
    memcpy(before, pixels, sizeof pixels);
    g_dwRaceLoopActive = 1;
    rr95_course_map_draw();
    CHECK(locks == 0 && !memcmp(before, pixels, sizeof pixels));

    CHECK(rr95_course_map_select(RR95_MAP_WHOLE) && rr95_course_map_enabled() && rr95_course_map_mode() == RR95_MAP_WHOLE);
    g_dwRaceLoopActive = 0;
    rr95_course_map_draw();
    CHECK(locks == 0 && !memcmp(before, pixels, sizeof pixels));
    g_dwRaceLoopActive = 1;
    g_bBackBufferDDLocked = 1;
    rr95_course_map_draw();
    CHECK(locks == 0);
    g_bBackBufferDDLocked = 0;

    memcpy(tree_before, tree, sizeof tree);
    memcpy(&racers_before[0], &player, sizeof player);
    memcpy(&racers_before[1], rivals, sizeof rivals);
    memcpy(&racers_before[4], &cop, sizeof cop);
    rr95_course_map_draw();
    CHECK(locks == 1);
    CHECK(!memcmp(tree_before, tree, sizeof tree));
    CHECK(!memcmp(&racers_before[0], &player, sizeof player) && !memcmp(&racers_before[1], rivals, sizeof rivals) &&
          !memcmp(&racers_before[4], &cop, sizeof cop));
    int changed = 0, outside = 0;
    for (int y = 0; y < surface_h; y++)
        for (int x = 0; x < surface_w; x++) {
            bool differs = pixels[y * surface_w + x] != before[y * surface_w + x];
            changed += differs;
            outside += differs && (x < 14 - 6 || x >= 14 + 150 + 6 || y < 64 - 6 || y >= 64 + 230 + 6);
        }
    CHECK(changed > 300 && outside == 0);
    CHECK(count_color(14, 64, 150, 230, red) > 10);
    CHECK(count_color(14, 64, 150, 230, yellow) >= 2);
    CHECK(count_color(14, 64, 150, 230, blue) >= 1);

    /* All the same map pixels move up together in mini dash, including the start and rider dots. */
    memcpy(before, pixels, sizeof pixels);
    g_bMiniDash = 1;
    memset(pixels, 230, sizeof pixels);
    rr95_course_map_draw();
    int rise = RR_MAP_BOX_TOP - RR_MAP_MINIDASH_TOP;
    CHECK(!memcmp(pixels, before + rise * surface_w, (size_t)(surface_h - rise) * surface_w));
    CHECK(rr95_course_map_bottom(480, 171) == 255 && rr95_course_map_bottom(720, 256) == 383);
    cd_mode = RR95_CD_OFF;
    memset(pixels, 230, sizeof pixels);
    rr95_course_map_draw();
    CHECK(!memcmp(pixels, before, sizeof pixels));
    cd_mode = RR95_CD_ALWAYS;
    race_music = false;
    memset(pixels, 230, sizeof pixels);
    rr95_course_map_draw();
    CHECK(!memcmp(pixels, before, sizeof pixels));
    race_music = true;
    g_bMiniDash = 0;
    memset(before, 230, sizeof before);

    CHECK(rr95_course_map_select(RR95_MAP_RACE) && rr95_course_map_mode() == RR95_MAP_RACE);
    memset(pixels, 230, sizeof pixels);
    rr95_course_map_draw();
    int race_outside = 0;
    for (int y = 0; y < surface_h; y++)
        for (int x = 0; x < surface_w; x++)
            race_outside += pixels[y * surface_w + x] != 230 && (x < 14 - 6 || x >= 14 + 150 + 6 || y < 64 - 6 || y >= 64 + 230 + 6);
    CHECK(count_color(14, 64, 150, 230, red) > 10 && race_outside == 0);
    CHECK(rr95_course_map_select(RR95_MAP_WHOLE));
    test_smooth_drawing(before);
    test_branch_dot();
    test_1080p_drawing(red);

    memset(pixels, 230, sizeof pixels);
    rivals[0].bFlags = 0x10;
    rivals[2].bFlags = 0x10;
    rr95_course_map_draw();
    CHECK(count_color(14, 64, 150, 230, yellow) == 0 && count_color(14, 64, 150, 230, blue) >= 1);
    rivals[0].bFlags = rivals[2].bFlags = 0;

    g_bHiRes = 0;
    surface_w = 320;
    surface_h = 240;
    memset(pixels, 230, sizeof pixels);
    rr95_course_map_draw();
    CHECK(count_color(7, 32, 75, 115, red) > 3);
    CHECK(count_color(0, 0, 7, 240, red) == 0);

    g_bInset = 1;
    g_bMiniDash = 1;
    g_dwInsetX = 160;
    g_dwInsetY = 120;
    surface_w = 640;
    surface_h = 480;
    memset(pixels, 230, sizeof pixels);
    rr95_course_map_draw();
    CHECK(count_color(167, 132, 75, 115, red) > 3 && count_color(0, 0, 160, 480, red) == 0);
    CHECK(rr95_course_map_bottom(240, 86) == 128 && rr95_course_map_bottom(120, 43) == 64);
    g_bInset = 0;
    g_dwInsetX = g_dwInsetY = 0;
    g_bHiRes = 1;

    surface_w = 2048;
    memset(pixels, 230, sizeof pixels);
    rr95_course_map_draw();
    CHECK(count_color(470, 24, 150, 230, red) > 10 && count_color(0, 0, 470, 480, red) == 0);
    CHECK(rr95_course_map_bottom(480, 171) == 0);
    surface_w = 640;

    rr95_course_map_race_end();
    CHECK(rr95_course_map_bottom(480, 171) == 0);
    int before_locks = locks;
    CHECK(rr95_course_map_select(RR95_MAP_OFF) && !rr95_course_map_enabled());
    CHECK(!rr95_course_map_select(RR95_MAP_MODES) && !rr95_course_map_enabled());
    memset(pixels, 230, sizeof pixels);
    rr95_course_map_draw();
    CHECK(locks == before_locks && !memcmp(before, pixels, sizeof pixels));
    CHECK(rr95_course_map_select(RR95_MAP_WHOLE));
    CHECK(rr_settings_close(settings) == RR_OK);
    settings = NULL;
    CHECK(rr_settings_open(ini, &settings) == RR_OK);
    CHECK(rr95_course_map_startup(settings) && rr95_course_map_mode() == RR95_MAP_WHOLE);
    CHECK(rr95_course_map_select(RR95_MAP_RACE));
    CHECK(rr_settings_close(settings) == RR_OK);
    settings = NULL;
    CHECK(rr_settings_open(ini, &settings) == RR_OK);
    CHECK(rr95_course_map_startup(settings) && rr95_course_map_mode() == RR95_MAP_RACE);
    CHECK(rr95_course_map_select(RR95_MAP_OFF));
    CHECK(rr_settings_close(settings) == RR_OK);

    static const struct { const char *text; RRCourseMapMode mode; const char *written; } lines[] = {
        {"[Race]\ncourse_map = true\n", RR95_MAP_WHOLE, "course_map = true"},
        {"[Features]\ncourse_map = yes\n", RR95_MAP_WHOLE, "course_map = yes"},
        {"[Features]\ncourse_map = false\n", RR95_MAP_OFF, "course_map = false"},
        {"[Features]\ncourse_map = this_race\n", RR95_MAP_RACE, "course_map = this_race"},
        {"[Features]\ncourse_map = Whole_Course\n", RR95_MAP_WHOLE, "course_map = Whole_Course"},
        {"[Features]\ncourse_map = 2\n", RR95_MAP_RACE, "course_map = 2"},
        {"[Features]\ncourse_map = banana\n", RR95_MAP_OFF, "course_map = off"},
    };
    for (unsigned i = 0; i < sizeof lines / sizeof lines[0]; ++i) {
        FILE *prototype = fopen(ini, "w");
        CHECK(prototype != NULL);
        if (!prototype) continue;
        fputs(lines[i].text, prototype);
        fclose(prototype);
        settings = NULL;
        CHECK(rr_settings_open(ini, &settings) == RR_OK);
        CHECK(rr95_course_map_startup(settings) && rr95_course_map_mode() == lines[i].mode);
        CHECK(rr_settings_close(settings) == RR_OK);
        char text[4096] = {0};
        FILE *saved = fopen(ini, "r");
        if (saved) {
            size_t got = fread(text, 1, sizeof text - 1, saved);
            text[got] = 0;
            fclose(saved);
        }
        CHECK(strstr(text, lines[i].written) != NULL);
    }
    remove(ini);
}

int main(int argc, char **argv)
{
    test_straight_projection();
    test_scaling();
    test_fork();
    test_real_courses();
    test_glide();
    test_room_and_race();
    test_origin();
    test_colors();
    test_game_drawing(argc > 1 ? argv[1] : "course-map-test.ini");
    rr_course_map_free(&map);
    if (failures) return 1;
    puts("Course map projection, scaling, forks on the game's side, the player's branch, race-only maps, "
         "rider placement, colors, placement in every view, smooth drawing and the settings checked.");
    return 0;
}
