#include <windows.h>
#include <ddraw.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>

#define RR_TRACK_RECORDS
#define RR_DISPLAY_RECORDS
#define RR_RENDERREC_TILES_ONLY
#include "RENDERREC.H"
#include "TRACKREC.H"
#include "DISPLIST.H"
#include "RECORDS.H"

#include "course_map.h"
#include "cd_player.h"
#include "race_music.h"
#include "../renderer/course_map_shape.h"
#include "sharp_text.h"
#include "../renderer/twin.h"
#include "../compat/course_map_bridge.h"
#include "../compat/opponents_bridge.h"
#include "../compat/widescreen_bridge.h"
#include "../settings/feature_flags.h"
#include "../settings/settings_schema.h"

void shim_log(const char *format, ...);

enum { RING_COUNT = 128, RIDER_FINISHED = 0x10, MAX_RIDERS = 256, STAT_FRAMES = 600, HASH_SIZE = 8192 };
#define RIVAL_DOT 1.25f
#define RIVAL_DOT_LOW 0.9f
#define PLAYER_DOT 3.2f
#define PLAYER_DOT_LOW 2.2f

extern BYTE g_bHiRes, g_bInset, g_bBackBufferDDLocked;
extern signed char g_bMiniDash;
extern int g_dwInsetX, g_dwInsetY;
extern DWORD g_dwRaceLoopActive, g_dwFrameCounter;
extern BYTE g_abFullBrightPalette[0x400];
extern LPDIRECTDRAWSURFACE g_pBackBufferDDSurface;
extern struct Racer *g_pPlayerRacer, *g_pCopRacer;
extern struct RingSegment g_aRingSegments[RING_COUNT];

static const char setting[] = "RR95CourseMap";
static const char *const mode_names[RR95_MAP_MODES] = {"off", "whole course", "this race"};
static RRSettings *store;
static RRCourseMapMode mode;
static RRCourseMap map;
static RRMapColors colors;
static RRMapNode nodes[RR_MAP_MAX_NODES];
static const struct TileNode *node_of[RR_MAP_MAX_NODES];
static int node_count, leaf_for_node[RR_MAP_MAX_NODES];
static const struct TileNode *hash_key[HASH_SIZE];
static short hash_index[HASH_SIZE];
static const struct NodChunk *built_for;
static bool ready, lock_failed_logged;
static int at_leaf, at_base, last_x = INT_MIN, last_y;
static DWORD last_frame;
static RRMapGlide glides[MAX_RIDERS + 1];
static RRMapDotAt dots[MAX_RIDERS + 2];
static int dot_count, picture_w, picture_h;
static unsigned layout_serial;
static bool frame_ready;
static LARGE_INTEGER stat_ticks, per_second;
static int stat_frames, stat_riders, stat_held;

bool rr95_course_map_startup(RRSettings *settings)
{
    store = settings;
    mode = RR95_MAP_OFF;
    RRSettingsKey *key = NULL;
    if (!settings || rr_settings_open_key(settings, RR_SCHEMA_KEY, true, &key) != RR_OK) return false;
    uint32_t value = 0;
    RRStatus status = rr_feature_value_get(key, setting, &value, true);
    if (status == RR_OK && value < RR95_MAP_MODES) mode = (RRCourseMapMode)value;
    else status = rr_feature_value_put(key, setting, RR95_MAP_OFF, true);
    rr_settings_close_key(key);
    bool ok = status == RR_OK && rr_settings_flush(settings) == RR_OK;
    shim_log("course map: %s", mode_names[mode]);
    return ok;
}

bool rr95_course_map_enabled(void) { return mode != RR95_MAP_OFF; }

RRCourseMapMode rr95_course_map_mode(void) { return mode; }

int rr95_course_map_bottom(int view_height, int overlay_width)
{
    if (mode == RR95_MAP_OFF || !ready || !map.view_height || last_x == INT_MIN) return 0;
    int native_h = map.view_height;
    bool inset = native_h == 240 && g_bInset;
    int left = last_x - (inset ? rr95_wide_scene_inset(g_dwInsetX) : 0);
    if ((left - 1) * view_height >= overlay_width * native_h) return 0;
    /* A rider dot can spill one native pixel past the route box. */
    int bottom = last_y - (inset ? g_dwInsetY : 0) + map.box_h + 1;
    return (bottom * view_height + native_h - 1) / native_h;
}

bool rr95_course_map_select(RRCourseMapMode value)
{
    if (!store || (unsigned)value >= RR95_MAP_MODES) return false;
    RRSettingsKey *key = NULL;
    if (rr_settings_open_key(store, RR_SCHEMA_KEY, true, &key) != RR_OK) return false;
    RRStatus status = rr_feature_value_put(key, setting, value, true);
    if (status == RR_OK) status = rr_settings_flush(store);
    if (status != RR_OK) rr_feature_value_put(key, setting, mode, true);
    rr_settings_close_key(key);
    if (status != RR_OK) return false;
    mode = value;
    shim_log("course map: %s", mode_names[mode]);
    return true;
}

static unsigned hash_of(const void *pointer) { return (unsigned)(((uintptr_t)pointer >> 2) * 2654435761u) & (HASH_SIZE - 1); }

static int find_node(const struct TileNode *node)
{
    if (!node) return -1;
    for (unsigned h = hash_of(node), n = 0; n < HASH_SIZE; h = (h + 1) & (HASH_SIZE - 1), n++) {
        if (!hash_key[h]) return -1;
        if (hash_key[h] == node) return hash_index[h];
    }
    return -1;
}

static int add_node(const struct TileNode *node)
{
    if (!node) return -1;
    int found = find_node(node);
    if (found >= 0 || node_count >= RR_MAP_MAX_NODES) return found;
    unsigned h = hash_of(node);
    while (hash_key[h]) h = (h + 1) & (HASH_SIZE - 1);
    hash_key[h] = node;
    hash_index[h] = (short)node_count;
    node_of[node_count] = node;
    return node_count++;
}

static void read_tree(const struct TileNode *root)
{
    node_count = 0;
    memset(hash_key, 0, sizeof hash_key);
    add_node(root);
    for (int i = 0; i < node_count; i++) {
        const struct TileNode *n = node_of[i];
        RRMapNode *out = &nodes[i];
        memset(out, 0, sizeof *out);
        out->kind = n->nType;
        out->link[0] = out->link[1] = out->trunk = -1;
        if (n->nType == COURSE_NODE_SEGMENT) {
            const struct CourseSegment *segment = n->pSegment;
            out->link[0] = add_node(n->apLink[0]);
            out->tiles = n->nLength;
            out->has_segment = segment != NULL;
            if (segment) {
                out->finish = segment->nFinishOffset;
                if (segment->pPath) {
                    out->path = segment->pPath->abTile;
                    out->path_count = segment->pPath->nCount;
                }
            }
        } else if (n->nType == COURSE_NODE_SPLIT) {
            out->link[0] = add_node(n->apLink[0]);
            out->link[1] = add_node(n->apLink[1]);
            out->first_branch = n->abBranch[0];
        } else if (n->nType == COURSE_NODE_MERGE) {
            out->trunk = add_node(n->pTrunk);
        }
    }
}

static bool in_ring(const void *pointer)
{
    const BYTE *p = pointer;
    return p >= (const BYTE *)g_aRingSegments && p < (const BYTE *)(g_aRingSegments + RING_COUNT);
}

static int leaf_of(const void *node)
{
    int index = find_node(node);
    return index >= 0 ? leaf_for_node[index] : -1;
}

static bool player_spot(int *leaf, float *tile)
{
    const struct Racer *bike = g_pPlayerRacer;
    if (!bike) return false;
    int z = bike->nZ, whole = z >> 8;
    const struct RoadTile *at = (const struct RoadTile *)bike->pTile;
    if (in_ring(at) && in_ring(at->pSegment) && at->pSegment->nPosition >> 8 == whole) {
        int found = leaf_of(at->pNode);
        if (found >= 0) {
            at_leaf = found;
            at_base = whole - (at->nNodePosition >> 8);
        }
    }
    if (at_leaf < 0) return false;
    *leaf = at_leaf;
    *tile = (float)(whole - at_base) + (z & 255) / 256.0f;
    return true;
}

static bool rider_spot(const struct Racer *bike, int *leaf, float *tile)
{
    const void *node = bike->pCourseNode;
    int position = bike->nCourseOffset;
    if (bike->bInWorld && in_ring(bike->pTile)) {
        const struct RoadTile *at = (const struct RoadTile *)bike->pTile;
        node = at->pNode;
        position = at->nNodePosition;
    }
    *leaf = leaf_of(node);
    if (*leaf < 0) return false;
    *tile = position / 256.0f;
    return true;
}

static void build(const struct NodChunk *nod)
{
    LARGE_INTEGER t0, t1, rate;
    QueryPerformanceCounter(&t0);
    built_for = nod;
    ready = false;
    at_leaf = -1;
    memset(glides, 0, sizeof glides);
    last_frame = g_dwFrameCounter;
    read_tree(nod->pRoot);
    if (!rr_course_map_walk(&map, nodes, node_count, 0)) {
        shim_log("course map: no road found in the course tree, no map this race");
        return;
    }
    for (int i = 0; i < node_count; i++) leaf_for_node[i] = -1;
    for (int i = 0; i < map.leaf_count; i++) leaf_for_node[map.leaves[i].node] = i;
    int start_leaf = -1;
    float tile = 0.0f;
    if (player_spot(&start_leaf, &tile)) rr_course_map_shape(&map, start_leaf, (int)tile);
    else rr_course_map_shape(&map, -1, 0);
    rr_course_map_colors(&colors, g_abFullBrightPalette);
    ready = true;
    QueryPerformanceCounter(&t1);
    QueryPerformanceFrequency(&rate);
    shim_log("course map: %d nodes, %d stretches, %d forks, %d points, start stretch %d tile %d, finish stretch %d tile %d, %.1f ms",
             node_count, map.leaf_count, map.fork_count, map.point_count, map.start_leaf, map.start_tile,
             map.finish_leaf, map.finish_tile, (double)(t1.QuadPart - t0.QuadPart) * 1000.0 / (double)rate.QuadPart);
    shim_log("course map: this race runs %d tiles (%.1f miles) of %d", map.route_tiles, map.route_tiles / 330.0,
             map.point_count - map.leaf_count);
}

static void place_riders(void)
{
    DWORD now = g_dwFrameCounter;
    int ticks = (int)(now - last_frame);
    last_frame = now;
    if (ticks < 0) ticks = 0;
    int rivals = rr95_field.nSlots - 2;
    if (rivals > MAX_RIDERS - 1) rivals = MAX_RIDERS - 1;
    dot_count = 0;
    for (int i = 1; i <= rivals + 1; i++) {
        const struct Racer *bike = i <= rivals ? rr95_field.apBikes[i] : g_pCopRacer;
        RRMapGlide *g = &glides[i];
        int leaf;
        float tile;
        if (!bike || bike->bFlags & RIDER_FINISHED) {
            g->seen = 0;
            continue;
        }
        if (!rider_spot(bike, &leaf, &tile)) {
            g->seen = 0;
            stat_held++;
            continue;
        }
        stat_riders++;
        rr_course_map_glide(&map, g, leaf, tile, ticks);
        RRMapPoint b = rr_course_map_glide_box(&map, g);
        dots[dot_count++] = (RRMapDotAt){b.x, b.y, i > rivals ? RR_MAP_DOT_COP : RR_MAP_DOT_RIVAL};
    }
    int leaf;
    float tile;
    if (player_spot(&leaf, &tile)) {
        RRMapPoint b = rr_course_map_mark(&map, leaf, tile);
        dots[dot_count++] = (RRMapDotAt){b.x, b.y, RR_MAP_DOT_PLAYER};
    }
}

typedef struct TwinBox {
    int x, y, width, height;
    uint8_t *rows;
} TwinBox;

static void twin_box_take(TwinBox *box, const uint8_t *bits, int pitch, int width, int height, int ox, int oy)
{
    static uint8_t *saved;
    static size_t capacity;
    enum { MARGIN = 8 };
    int left = ox - MARGIN, top = oy - MARGIN, right = ox + map.box_w + MARGIN, bottom = oy + map.box_h + MARGIN;
    memset(box, 0, sizeof *box);
    if (!rr_twin_target.twin) return;
    if (left < 0) left = 0;
    if (top < 0) top = 0;
    if (right > width) right = width;
    if (bottom > height) bottom = height;
    if (left >= right || top >= bottom) return;
    size_t need = (size_t)(right - left) * (size_t)(bottom - top);
    if (need > capacity) {
        uint8_t *grown = realloc(saved, need);
        if (!grown) return;
        saved = grown;
        capacity = need;
    }
    for (int y = top; y < bottom; ++y)
        memcpy(saved + (size_t)(y - top) * (size_t)(right - left), bits + (ptrdiff_t)y * pitch + left, (size_t)(right - left));
    *box = (TwinBox){left, top, right - left, bottom - top, saved};
}

static void paint_crisp(uint8_t *bits, int pitch, int width, int height, int ox, int oy, bool hires)
{
    TwinBox box;
    twin_box_take(&box, bits, pitch, width, height, ox, oy);
    rr_course_map_paint(&map, &colors, bits, pitch, ox, oy);
    float rival = hires ? RIVAL_DOT * height / 480 : RIVAL_DOT_LOW;
    float player = hires ? PLAYER_DOT * height / 480 : PLAYER_DOT_LOW;
    for (int i = 0; i < dot_count; i++) {
        const RRMapDotAt *d = &dots[i];
        if (d->kind == RR_MAP_DOT_PLAYER)
            rr_course_map_paint_player(&colors, bits, pitch, width, height, ox + d->x, oy + d->y, player);
        else
            rr_course_map_paint_rider(&colors, bits, pitch, width, height, ox + d->x, oy + d->y, rival,
                                      d->kind == RR_MAP_DOT_COP);
    }
    if (box.rows)
        rr_twin_note_rect(box.rows, bits, pitch, (uint32_t)box.x, (uint32_t)box.y, (uint32_t)box.width,
                          (uint32_t)box.height, RR_TWIN_TAG_HUD);
}

void rr95_course_map_draw(void)
{
    const struct NodChunk *nod = g_pCourseNodChunk;
    if (mode == RR95_MAP_OFF || !g_dwRaceLoopActive || !nod || !nod->pRoot || !g_pBackBufferDDSurface ||
        g_bBackBufferDDLocked)
        return;
    LARGE_INTEGER t0, t1;
    QueryPerformanceCounter(&t0);
    if (nod != built_for) build(nod);
    if (!ready) return;
    if (rr_course_map_watch(&colors, g_abFullBrightPalette))
        shim_log("course map: the palette moved under one of its colors, colors picked again");
    bool hires = g_bHiRes != 0, inset = !hires && g_bInset;
    DDSURFACEDESC desc;
    memset(&desc, 0, sizeof desc);
    desc.dwSize = sizeof desc;
    if (IDirectDrawSurface_Lock(g_pBackBufferDDSurface, NULL, &desc, DDLOCK_WAIT, NULL) != DD_OK || !desc.lpSurface) {
        if (!lock_failed_logged) shim_log("course map: the race picture could not be locked, no map this frame");
        lock_failed_logged = true;
        return;
    }
    if (desc.ddpfPixelFormat.dwRGBBitCount == 8 || !desc.ddpfPixelFormat.dwRGBBitCount) {
        uint8_t *bits = desc.lpSurface;
        int width = (int)desc.dwWidth, height = (int)desc.dwHeight, ox, oy;
        int view_h = rr_course_map_view_height(hires ? height : 240);
        bool race_only = mode == RR95_MAP_RACE;
        if (map.view_height != view_h || map.race_only != race_only) {
            rr_course_map_layout(&map, view_h, race_only);
            ++layout_serial;
            shim_log("course map: laid out %dx%d, %s, %d pixels, scale %.8f %.8f", map.box_w, map.box_h,
                     mode_names[mode], map.mark_count, map.kx, map.ky);
        }
        /* Keep the map steady while the player slides in and out. */
        bool clear_cd = g_bMiniDash == 1 && rr95_cd_player_mode() != RR95_CD_OFF && rr95_race_music_enabled();
        int top = clear_cd ? RR_MAP_MINIDASH_TOP : RR_MAP_BOX_TOP;
        frame_ready = false;
        if (rr_course_map_origin(hires, inset, rr95_wide_scene_inset(g_dwInsetX), g_dwInsetY, width, height,
                                 map.box_w, map.box_h, top, &ox, &oy)) {
            if (ox != last_x || oy != last_y) {
                last_x = ox;
                last_y = oy;
                shim_log("course map: at (%d,%d) on a %dx%d race picture", ox, oy, width, height);
            }
            place_riders();
            picture_w = width;
            picture_h = height;
            frame_ready = true;
            if (!rr95_course_map_smooth()) paint_crisp(bits, desc.lPitch, width, height, ox, oy, hires);
        }
    }
    IDirectDrawSurface_Unlock(g_pBackBufferDDSurface, NULL);
    QueryPerformanceCounter(&t1);
    stat_ticks.QuadPart += t1.QuadPart - t0.QuadPart;
    if (++stat_frames >= STAT_FRAMES) {
        if (!per_second.QuadPart) QueryPerformanceFrequency(&per_second);
        shim_log("course map: %.1f microseconds a frame over %d frames, %.1f rider dots a frame, %d held back",
                 (double)stat_ticks.QuadPart * 1e6 / (double)per_second.QuadPart / stat_frames, stat_frames,
                 (double)stat_riders / stat_frames, stat_held);
        stat_frames = stat_riders = stat_held = 0;
        stat_ticks.QuadPart = 0;
    }
}

bool rr95_course_map_smooth(void) { return rr95_sharp_text_enabled(); }

bool rr95_course_map_frame(RRMapFrame *out)
{
    memset(out, 0, sizeof *out);
    if (mode == RR95_MAP_OFF || !ready || !frame_ready || last_x == INT_MIN) return false;
    *out = (RRMapFrame){&map, layout_serial, last_x, last_y, picture_w, picture_h, dots, dot_count};
    return true;
}

void rr95_course_map_race_end(void)
{
    frame_ready = false;
    built_for = NULL;
    ready = false;
    last_x = INT_MIN;
}
