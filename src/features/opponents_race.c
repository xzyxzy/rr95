#if defined(_WIN64)
#include "../compat/entity_template_native.h"
#include "../compat/racer_data_native.h"
#endif
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "feature_files.h"
#include "opponents.h"
#include "opponents_grid.h"
#include "rider_colors.h"
#include "rider_names.h"
#include "rider_paint.h"
#include "../compat/opponents_bridge.h"
#include "../compat/race_finish_entry.h"
#include "RECORDS.H"
#include "RACEINIT.H"
#include "RACERSPEC.H"
#include "RENDERREC.H"
#include "RACEWIRE.H"
#include "TILENODE.H"
#include "OBJPOOL.H"
#include "SKINBLIT.H"

enum { LOCALE_BUSTED_TIME = 143, RESULT_ROWS_SHOWN = 15, TILE_RING_BITS = 0x7f00 };
enum { WAVE_OUT_OF_SIGHT = 100, WAVE_STAGE_FIRST = 101, WAVE_BEHIND_IN_SIGHT = 10, WAVE_BEHIND_STAGE_FIRST = 3, WAVE_START_DELAY = 200,
       WAVE_PACE_MIX = 4, WAVE_TYPE_WINDOW = 6 };
enum { TRACK_ROAD, TRACK_SPLIT, TRACK_MERGE };

void shim_log(const char *format, ...);

extern RacerStart g_aAiStartGrid[RACER_SLOT_COUNT];
extern RacerStart g_aAiStartGridLevel5[RACER_SLOT_COUNT];
#if defined(_WIN64)
extern EntityTemplate g_adwAiBikeTemplate[1];
extern EntityTemplate g_adwAiRiderTemplate[1];
#else
extern DWORD g_adwAiBikeTemplate[26];
extern DWORD g_adwAiRiderTemplate[26];
#endif
extern struct RingSegment *g_pSegmentTable[RACER_SEGMENT_COUNT];
extern BYTE g_abBikeSpecDataTable[RACER_SPEC_COUNT * RACER_SPEC_BYTES];
extern DWORD g_adwJitteredRacerSpecs[JITTERED_SPEC_COUNT * RACER_SPEC_DWORDS + 2];
extern BYTE g_abRiderStatsTable[1024];
extern BYTE g_abLocalPlayer[32];
extern char g_abRaceSelection[2];
extern DWORD g_dwGameMode;
extern char **g_pLocaleStrings;
extern char g_szEmptyTimeText[];
extern ObjList *g_pEntityList;
extern int g_anRacerNameLocaleIds[RACER_SLOT_COUNT];
extern int g_anCopNameLocaleIds[8];
extern int g_anCoursePackNameBase[6];
extern char *g_apszHonestPhilGangNames[6];
extern char *g_apszVeldaarGangNames[6];
extern char g_aszResultRowLines[RESULT_ROWS_SHOWN][64];
char *GetPlayerDisplayName(void);
char *__fastcall FormatFraction(const char *format, int value, int divisor);
void __fastcall HandleRacerBikeLeaveWorld(struct Racer *pBike, char bReason);
int __fastcall UpdateRacerFinishDistance(struct Rider *pRacer);
void __fastcall SortEntities(ObjNode **ppHead);
int GetRandomInt(void);

RR95Field rr95_field = {g_apRacers.apBikes, g_apRacers.apRiders, RACER_SLOT_COUNT};

static bool single, big, exact, shared_rows, waves;
static signed char row_style[RR_GRID_LAST_TILE + 1];
static int extras, riders, start_now, player_tile, stock_tile;
static int head_tiles[RR_FIELD_MAX_SLOTS], wait_tiles[RR_FIELD_MAX_SLOTS], wave_ahead, wave_far, wave_hidden;
static BYTE extra_id[RR_OPPONENTS_MAX];
static bool slot_used[RACER_SLOT_COUNT];
static RacerStart slot_start[RACER_SLOT_COUNT], player_start;
static RRGridSpot spots[RR_FIELD_MAX_SLOTS], extra_spots[RR_FIELD_MAX_SLOTS];
static struct Racer *bikes[RR_FIELD_MAX_SLOTS];
static struct Rider *rider_slots[RR_FIELD_MAX_SLOTS];
static BYTE identity[RR_FIELD_MAX_SLOTS];
static RaceFinishEntry finish[RR_FIELD_MAX_SLOTS];
static struct Rider *by_place[RR_FIELD_MAX_SLOTS];
static struct RacerSpec specs[RR_OPPONENTS_MAX];
static struct RiderStats stats[RR_OPPONENTS_MAX];
static bool have_result;
static int result_kind;
static DWORD result_time;
static char own_row[96], time_text[32];
static RRRiderNames list_names;
static int named;
static bool log_names, roster_logged;
static struct Rider *dash_rider;

enum { PAINT_FIRST = RACER_SLOT_COUNT - 1, PAINT_SKIP = BIKER_SPRITE_SHADOW - BIKER_SPRITE_COP + 1,
       PAINT_ROWS = 256 - PAINT_FIRST - PAINT_SKIP };
static uint8_t paint_rows[PAINT_ROWS][256];
static int painted;
static bool log_paint;
static uint32_t paint_races;

static RacerStart *level_grid(void)
{
    return g_abLocalPlayer[PLAYER_LEVEL] > 3 ? g_aAiStartGridLevel5 : g_aAiStartGrid;
}

static int tile_of(DWORD position) { return TILE_RING_INDEX(position); }

void rr95_opponents_prepare(void)
{
    rr95_field.apBikes = g_apRacers.apBikes;
    rr95_field.apRiders = g_apRacers.apRiders;
    rr95_field.nSlots = RACER_SLOT_COUNT;
    big = exact = shared_rows = waves = false;
    extras = 0;
    have_result = false;
    named = 0;
    painted = 0;
    roster_logged = false;
    dash_rider = NULL;
    for (int i = 0; i < RACER_SLOT_COUNT; ++i) slot_used[i] = true;
    bool network = (g_bHasJoinedNetwork | g_bIsNetworkHost) != 0;
    const char *reason = rr95_opponents_original_reason(network, (int)g_dwGameMode);
    single = !reason;
    if (!single) {
        shim_log("opponents: the original field (%s)", reason);
        return;
    }
    bool big_game = g_dwGameMode == RR95_MODE_BIG_GAME;
    int available = 0;
    for (int i = 1; i < RACER_SLOT_COUNT - 1; ++i) available += !(big_game && g_abRaceSelection[0] == i);
    int keep = rr_opponents_stock_riders(rr95_opponents_choice(), available);
    for (int i = 1; i < RACER_SLOT_COUNT - 1; ++i) {
        bool chosen = big_game && g_abRaceSelection[0] == i;
        slot_used[i] = !chosen && keep > 0;
        keep -= slot_used[i];
    }
    extras = rr_opponents_extras(rr95_opponents_choice(), available);
    riders = rr_opponents_stock_riders(rr95_opponents_choice(), available) + extras;
    start_now = rr_opponents_start(rr95_opponents_start_choice(), riders);
    if (extras) {
        big = true;
        memset(bikes, 0, sizeof bikes);
        memset(rider_slots, 0, sizeof rider_slots);
        memset(identity, 0, sizeof identity);
        rr95_field.apBikes = bikes;
        rr95_field.apRiders = rider_slots;
        rr95_field.nSlots = rr_opponents_slots(rr95_opponents_choice(), available);
    }
}

int rr95_opponents_count(int stock) { return big ? rr95_field.nSlots : stock; }
int rr95_opponents_big(void) { return big; }
int rr95_opponents_skip(int slot) { return single && slot > 0 && slot < RACER_SLOT_COUNT && !slot_used[slot]; }
int rr95_opponents_place(int place) { return big ? place : (signed char)place; }
int rr95_opponents_race_riders(void) { return single ? riders : -1; }

/* Room for every bike and rider of the largest field, plus the 15 roadside actors, 16 cars and 40 traffic lights. */
struct Entity *rr95_visible_entities[2 * RR_FIELD_MAX_SLOTS + 71];
int rr95_visible_cap(void) { return big ? (int)(sizeof rr95_visible_entities / sizeof *rr95_visible_entities) : 50; }

static void exact_grid(void)
{
    RacerStart *grid = level_grid();
    int order[RR_FIELD_MAX_SLOTS], count = 0;
    for (int i = 1; i < RACER_SLOT_COUNT - 1; ++i) {
        if (!slot_used[i]) continue;
        int at = count++;
        while (at > 0 && tile_of(grid[order[at - 1]].dwRoadPos) < tile_of(grid[i].dwRoadPos)) {
            order[at] = order[at - 1];
            --at;
        }
        order[at] = i;
    }
    for (int k = 0; k < extras; ++k) order[count++] = -1 - k;
    if (rr_grid_exact(stock_tile, count, start_now, spots, &player_tile) < 0) {
        shim_log("opponents: no room for an exact grid, using the original one");
        start_now = RR_START_ORIGINAL;
        return;
    }
    exact = true;
    for (int j = 0; j < count; ++j) {
        if (order[j] > 0) {
            slot_start[order[j]].nRoadX = spots[j].x;
            slot_start[order[j]].dwRoadPos = (grid[order[j]].dwRoadPos & ~(DWORD)TILE_RING_BITS) | (DWORD)spots[j].tile << 8;
        } else {
            extra_spots[-1 - order[j]] = spots[j];
        }
    }
}

static struct RacerSpec *shared_spec(int id)
{
#if defined(_WIN64)
    return id < 9 ? &rr95_racer_specs[id] : &rr95_jittered_specs[id - 9];
#else
    return id < 9 ? (struct RacerSpec *)g_abBikeSpecDataTable + id : (struct RacerSpec *)g_adwJitteredRacerSpecs + (id - 9);
#endif
}

static int next_id(int id)
{
    bool big_game = g_dwGameMode == RR95_MODE_BIG_GAME;
    do id = id % RR_OPPONENTS_STOCK + 1;
    while (big_game && id == g_abRaceSelection[0]);
    return id;
}

static int wave_pace(int id, int level)
{
    return shared_spec(id)->anMaxSpeedByLevel[level] * 8 + GetRandomInt() % (WAVE_PACE_MIX * 16 + 1) - WAVE_PACE_MIX * 8;
}

static void wave_place(RacerStart *grid, int slot, int tile, int x, int head)
{
    if (slot < RACER_SLOT_COUNT - 1) {
        slot_start[slot].nRoadX = x;
        slot_start[slot].dwRoadPos = (grid[slot].dwRoadPos & ~(DWORD)TILE_RING_BITS) | (DWORD)tile << 8;
    } else {
        extra_spots[slot - (RACER_SLOT_COUNT - 1)].tile = tile;
        extra_spots[slot - (RACER_SLOT_COUNT - 1)].x = x;
    }
    head_tiles[slot] = head;
}

static void wave_grid(void)
{
    RacerStart *grid = level_grid();
    int slot_of[RR_FIELD_MAX_SLOTS], pace[RR_FIELD_MAX_SLOTS], type[RR_FIELD_MAX_SLOTS], order[RR_FIELD_MAX_SLOTS], count = 0, id = 0;
    int level = g_abLocalPlayer[PLAYER_LEVEL];
    for (int i = 1; i < RACER_SLOT_COUNT - 1; ++i) {
        if (!slot_used[i]) continue;
        slot_of[count] = i;
        type[count] = i;
        pace[count++] = wave_pace(i, level);
    }
    for (int k = 0; k < extras; ++k) {
        extra_id[k] = (BYTE)(id = next_id(id));
        slot_of[count] = RACER_SLOT_COUNT - 1 + k;
        type[count] = id;
        pace[count++] = wave_pace(id, level);
    }
    rr_grid_pace_order(pace, count, 1, order);
    rr_grid_split_types(type, count, WAVE_TYPE_WINDOW, order);
    int ahead = start_now == RR_START_ORIGINAL ? count : start_now - 1, behind = count - ahead;
    player_tile = stock_tile;
    RRWaveShape front = rr_grid_wave_shape(WAVE_OUT_OF_SIGHT - 1 - player_tile);
    RRWaveShape back = rr_grid_wave_shape(player_tile - WAVE_BEHIND_IN_SIGHT);
    for (int i = 0; i < RR_FIELD_MAX_SLOTS; ++i) head_tiles[i] = -1, wait_tiles[i] = 0;
    wave_ahead = ahead;
    wave_far = wave_hidden = 0;
    for (int k = 0; k < ahead; ++k) {
        int tile = player_tile + rr_grid_wave_ahead(&front, k), head = -1;
        if (tile > wave_far) wave_far = tile;
        if (tile >= WAVE_OUT_OF_SIGHT) {
            head = 0;
            if (tile > RR_GRID_LAST_TILE) {
                int stage = WAVE_STAGE_FIRST + rr_grid_wave_row(&front, k) % (RR_GRID_LAST_TILE - WAVE_STAGE_FIRST + 1);
                head = tile - stage;
                tile = stage;
            }
            ++wave_hidden;
        }
        wave_place(grid, slot_of[order[ahead - 1 - k]], tile, rr_grid_wave_x(&front, k), head);
    }
    for (int k = 0; k < behind; ++k) {
        int slot = slot_of[order[ahead + k]], tile = player_tile - rr_grid_wave_ahead(&back, k), head = -1;
        if (tile < WAVE_BEHIND_IN_SIGHT) {
            int stage = WAVE_BEHIND_STAGE_FIRST + rr_grid_wave_row(&back, k) % (WAVE_BEHIND_IN_SIGHT - WAVE_BEHIND_STAGE_FIRST);
            wait_tiles[slot] = stage - tile;
            tile = stage;
            head = 0;
            ++wave_hidden;
        }
        wave_place(grid, slot, tile, rr_grid_wave_x(&back, k), head);
    }
    exact = waves = true;
}

struct RacerStart *rr95_opponents_player_start(struct RacerStart *start)
{
    if (!single) return start;
    stock_tile = player_tile = tile_of(start->dwRoadPos);
    if (extras > 0) {
        wave_grid();
    } else if (start_now == RR_START_ORIGINAL) {
        RacerStart *grid = level_grid();
        int taken[RACER_SLOT_COUNT];
        for (int i = 0; i < RACER_SLOT_COUNT; ++i) taken[i] = tile_of(grid[i].dwRoadPos);
        int placed = rr_grid_original_extras(taken, RACER_SLOT_COUNT, extras, extra_spots);
        if (placed < extras) extras = placed;
    } else {
        exact_grid();
    }
    /* Riders who share a row share its lane style, so the style cannot shift one onto another. */
    shared_rows = exact || extras > 0;
    memset(row_style, -1, sizeof row_style);
    if (player_tile == stock_tile) return start;
    player_start = *start;
    player_start.dwRoadPos = (start->dwRoadPos & ~(DWORD)TILE_RING_BITS) | (DWORD)player_tile << 8;
    return &player_start;
}

int rr95_opponents_lane_style(void *tile, int style)
{
    if (!shared_rows || !tile) return style;
    return rr_grid_row_style(row_style, TILE_RING_INDEX(((struct RoadTile *)tile)->pSegment->nPosition), style);
}

struct RacerStart *rr95_opponents_start(struct RacerStart *grid, int slot)
{
    return exact && slot > 0 && slot < RACER_SLOT_COUNT ? &slot_start[slot] : &grid[slot];
}

static int count_behind(void)
{
    int behind = 0;
    for (int i = 1; i < rr95_field.nSlots - 1; ++i)
        behind += rr95_field.apBikes[i] && rr95_field.apBikes[i]->nZ < g_pPlayerRacer->nZ;
    return behind;
}

static void head_start(struct Racer *bike, int distance)
{
    struct Rider *rider = bike->pRider;
    HandleRacerBikeLeaveWorld(bike, 0);
    if (bike->bInWorld) return;
    struct TileNode *node = (struct TileNode *)bike->pCourseNode;
    bike->nCourseOffset += distance;
    bike->nZ += distance;
    rider->nZ = bike->nZ;
    while (node->nLength * 256 <= bike->nCourseOffset) {
        struct TileNode *next = node->apLink[0];
        if (next->nType != TRACK_ROAD && next->nType != TRACK_SPLIT && next->nType != TRACK_MERGE) {
            bike->nZ -= bike->nCourseOffset - (node->nLength - 1) * 256;
            bike->nCourseOffset = (node->nLength - 1) * 256;
            rider->nZ = bike->nZ;
            break;
        }
        bike->nCourseOffset -= node->nLength * 256;
        node = next->nType == TRACK_SPLIT ? next->apLink[next->abBranch[0]] : next->nType == TRACK_MERGE ? next->pTrunk : next;
    }
    bike->pCourseNode = node;
    UpdateRacerFinishDistance(rider);
}

static const char *locale_text(int id)
{
    return g_pLocaleStrings && id > 0 ? g_pLocaleStrings[id] : NULL;
}

static int game_names(const char **taken)
{
    int n = 0;
    for (int i = 0; i < RACER_SLOT_COUNT; ++i) taken[n++] = locale_text(g_anRacerNameLocaleIds[i]);
    for (int i = 0; i < 8; ++i) taken[n++] = locale_text(g_anCopNameLocaleIds[i]);
    for (int course = 0; course < 6; ++course)
        for (int i = 0; i < 6 && g_anCoursePackNameBase[course] > 0; ++i)
            taken[n++] = locale_text(g_anCoursePackNameBase[course] + i);
    for (int i = 0; i < 6; ++i) {
        taken[n++] = g_apszHonestPhilGangNames[i];
        taken[n++] = g_apszVeldaarGangNames[i];
    }
    taken[n++] = GetPlayerDisplayName();
    return n;
}

static void name_added(int made)
{
    const char *taken[RACER_SLOT_COUNT + 8 + 36 + 12 + 1];
    char path[MAX_PATH];
    int count = game_names(taken);
    int loaded = rr95_exe_path(path, sizeof path, RR95_RIDER_NAMES_FILE) ?
                 rr_rider_names_load(path, taken, count, &list_names) : -1;
    log_names = getenv("RR95_LOG_RIDER_NAMES") != NULL;
    if (loaded < 0) {
        shim_log("rider names: no %s beside rr95.exe, so the %d added riders keep the names they copy",
                 RR95_RIDER_NAMES_FILE, made);
        return;
    }
    named = loaded < made ? loaded : made;
    shim_log("rider names: %d of %d added riders named from %s (%d names, %d left out as repeats)", named, made,
             RR95_RIDER_NAMES_FILE, loaded, list_names.repeats);
    if (named < made) shim_log("rider names: the list ran out, so %d added riders keep the names they copy", made - named);
}

static int added_index(const struct Rider *rider)
{
    if (!big || named <= 0 || !rider) return -1;
    uintptr_t at = (uintptr_t)rider->pSpec, first = (uintptr_t)specs;
    if (at < first || at >= first + (uintptr_t)named * sizeof *specs || (at - first) % sizeof *specs) return -1;
    return (int)((at - first) / sizeof *specs);
}

static char *stock_name(const struct Rider *rider)
{
    return g_pLocaleStrings[g_anRacerNameLocaleIds[rider->pSpec->bBikerId]];
}

static int slot_of_rider(const struct Rider *rider)
{
    for (int i = 0; i < rr95_field.nSlots; ++i)
        if (rr95_field.apRiders[i] == rider) return i;
    return -1;
}

static void log_roster(void)
{
    roster_logged = true;
    for (int i = 1; i < rr95_field.nSlots - 1; ++i) {
        struct Rider *rider = rr95_field.apRiders[i];
        if (!rider || !rider->pSpec) continue;
        int k = added_index(rider);
        shim_log("rider names: rider %d is '%s' (%s)", i, k < 0 ? stock_name(rider) : list_names.names[k],
                 k < 0 ? "its own name" : "from the list");
    }
}

static char *rider_name(struct Rider *rider, char *stock)
{
    int k = added_index(rider);
    return k < 0 ? stock : list_names.names[k];
}

char *rr95_opponents_dash_name(struct Rider *rider, char *stock)
{
    char *name = rider_name(rider, stock);
    if (log_names && big) {
        if (!roster_logged) log_roster();
        if (rider != dash_rider) {
            dash_rider = rider;
            shim_log("rider names: dashboard shows '%s' for rider %d (%s)", name, slot_of_rider(rider),
                     name == stock ? "its own name" : "from the list");
        }
    }
    return name;
}

char *rr95_opponents_result_name(struct Rider *rider, char *stock)
{
    char *name = rider_name(rider, stock);
    if (log_names && big)
        shim_log("rider names: results get '%s' for rider %d (%s)", name, slot_of_rider(rider),
                 name == stock ? "its own name" : "from the list");
    return name;
}

static int copied_row(int slot)
{
    DWORD type = g_pPlayerRacer->pRider->pStats->bBikeType;
    DWORD id = slot < RACER_SLOT_COUNT - 1 ? (DWORD)slot : identity[slot];
    return type == id ? 0 : (int)id;
}

static int paint_index(int k)
{
    int index = PAINT_FIRST + k;
    return index < BIKER_SPRITE_COP ? index : index + PAINT_SKIP;
}

static int paint_of(int index)
{
    int k = index < BIKER_SPRITE_COP ? index - PAINT_FIRST : index > BIKER_SPRITE_SHADOW ? index - PAINT_FIRST - PAINT_SKIP : -1;
    return k >= 0 && k < painted ? k : -1;
}

unsigned char *rr95_opponents_paint_row(int index)
{
    int k = paint_of(index);
    return k < 0 ? NULL : paint_rows[k];
}

static uint32_t look_hash(const uint8_t *row)
{
    uint32_t hash = 2166136261u;
    for (int i = 0; i < 256; ++i) hash = (hash ^ row[i]) * 16777619u;
    return hash;
}

static bool seen_look(int k)
{
    for (int row = 0; row < RR_LIVERY_ROWS; ++row)
        if (!memcmp(paint_rows[k], g_abRiderSkinRemap[row], 256)) return true;
    for (int other = 0; other < k; ++other)
        if (!memcmp(paint_rows[k], paint_rows[other], 256)) return true;
    return false;
}

static void paint_added(int made)
{
    static const char *const style_names[RR_PAINT_STYLES] = {"one color", "accents", "random"};
    painted = 0;
    log_paint = getenv("RR95_LOG_RIDER_PAINT") != NULL;
    if (!rr95_rider_colors_available()) {
        shim_log("rider paint: the paint tables are not ready, so the %d added riders keep the looks they copy", made);
        return;
    }
    const RRLiveryContext *context = rr95_rider_colors_context();
    LARGE_INTEGER start, end, frequency;
    FILETIME created, exited, kernel0, user0, kernel1, user1;
    GetThreadTimes(GetCurrentThread(), &created, &exited, &kernel0, &user0);
    QueryPerformanceCounter(&start);
    uint32_t seed = (uint32_t)start.QuadPart ^ (uint32_t)(start.QuadPart >> 32) ^ ++paint_races * 2654435769u;
    int limit = made < PAINT_ROWS ? made : PAINT_ROWS, styles[RR_PAINT_STYLES] = {0}, redrawn = 0;
    for (int k = 0; k < limit; ++k) {
        RRLivery livery;
        RRPaintStyle style = RR_PAINT_WILD;
        for (int attempt = 0; attempt < 8; ++attempt) {
            style = rr95_paint_pick(&seed, &livery);
            rr95_livery_build(context, &livery, (const RRSkinRows *)g_abRiderSkinRemap, copied_row(PAINT_FIRST + k),
                              paint_rows[k]);
            if (!seen_look(k)) break;
            ++redrawn;
        }
        ++styles[style];
        if (log_paint) {
            char text[RR_LIVERY_TEXT];
            rr95_livery_format(&livery, false, text, sizeof text);
            shim_log("rider paint: added rider %d wears %s (%s)", PAINT_FIRST + k, text, style_names[style]);
        }
    }
    painted = limit;
    QueryPerformanceCounter(&end);
    QueryPerformanceFrequency(&frequency);
    GetThreadTimes(GetCurrentThread(), &created, &exited, &kernel1, &user1);
    ULARGE_INTEGER before = {.LowPart = user0.dwLowDateTime, .HighPart = user0.dwHighDateTime};
    ULARGE_INTEGER after = {.LowPart = user1.dwLowDateTime, .HighPart = user1.dwHighDateTime};
    shim_log("rider paint: %d added riders painted, %d in one color, %d with accents, %d random, %d redrawn to avoid "
             "a repeat, %u bytes of color tables, %.1f ms (%.1f ms of work)", painted, styles[RR_PAINT_TONAL],
             styles[RR_PAINT_ACCENTS], styles[RR_PAINT_WILD], redrawn, (unsigned)sizeof paint_rows,
             (double)(end.QuadPart - start.QuadPart) * 1000.0 / (double)frequency.QuadPart,
             (double)(after.QuadPart - before.QuadPart) / 10000.0);
    if (painted < made) shim_log("rider paint: %d added riders keep the looks they copy", made - painted);
}

static void log_looks(void)
{
    for (int i = 1; i < rr95_field.nSlots - 1; ++i) {
        struct Racer *bike = rr95_field.apBikes[i];
        if (!bike) continue;
        int k = i - PAINT_FIRST;
        const uint8_t *was = g_abRiderSkinRemap[copied_row(i)];
        const uint8_t *now = k >= 0 && k < painted ? paint_rows[k] : was;
        shim_log("rider paint: rider %d z %d lane %d was %08lx now %08lx", i, bike->nZ, bike->nLane,
                 (unsigned long)look_hash(was), (unsigned long)look_hash(now));
    }
}

void rr95_opponents_spawn(void)
{
    if (!single) return;
    int made = 0, id = 0;
    for (int k = 0; k < extras; ++k) {
        id = waves ? extra_id[k] : next_id(id);
        struct RingSegment *segment = g_pSegmentTable[extra_spots[k].tile & TILE_RING_BITS >> 8];
        BYTE *road = segment ? (BYTE *)segment->apTiles[2] : NULL;
        if (!road) break;
        struct RacerSpec *spec = shared_spec(id), saved_spec;
#if defined(_WIN64)
        struct RiderStats *stat = &rr95_rider_stats[id], saved_stats;
#else
        struct RiderStats *stat = (struct RiderStats *)g_abRiderStatsTable + id, saved_stats;
#endif
        memcpy(&saved_spec, spec, sizeof saved_spec);
        memcpy(&saved_stats, stat, sizeof saved_stats);
        struct Racer *bike = CreateBikeRiderPair((BYTE *)g_adwAiBikeTemplate, (BYTE *)g_adwAiRiderTemplate, road,
                                                 extra_spots[k].x, 1, (char)id, (BYTE)id);
        bool ours = bike && bike->pRider->pSpec == spec && bike->pRider->pStats == stat;
        if (ours) {
            specs[k] = *spec;
            stats[k] = *stat;
            bike->pRider->pSpec = &specs[k];
            bike->pRider->pStats = &stats[k];
        }
        memcpy(spec, &saved_spec, sizeof saved_spec);
        memcpy(stat, &saved_stats, sizeof saved_stats);
        if (!ours) {
            shim_log("opponents: rider %d could not be created", RACER_SLOT_COUNT - 1 + k);
            break;
        }
        int slot = RACER_SLOT_COUNT - 1 + k;
        bikes[slot] = bike;
        rider_slots[slot] = bike->pRider;
        identity[slot] = (BYTE)id;
        ++made;
    }
    shared_rows = false;
    if (waves) {
        for (int i = 1; i < rr95_field.nSlots - 1; ++i)
            if (head_tiles[i] >= 0 && rr95_field.apBikes[i]) {
                struct Racer *bike = rr95_field.apBikes[i];
                head_start(bike, head_tiles[i] * 256);
                bike->nRejoinDelay = WAVE_START_DELAY;
                if (wait_tiles[i] && bike->nHiddenSpeed > 0) bike->nRejoinDelay += wait_tiles[i] * 65536 / bike->nHiddenSpeed;
            }
        SortEntities(&g_pEntityList->pHead);
        shim_log("opponents: wave start, %d riders ahead lined up by pace over %d tiles and %d behind, %d of them out of sight",
                 wave_ahead, wave_ahead ? wave_far - player_tile : 0, count_behind(), wave_hidden);
    }
    if (made) name_added(made);
    if (made) paint_added(made);
    if (log_paint && painted) log_looks();
    int count = 0;
    for (int i = 1; i < rr95_field.nSlots - 1; ++i) count += rr95_field.apBikes[i] != NULL;
    if (start_now == RR_START_ORIGINAL)
        shim_log("opponents: %d computer riders on the grid (%d added), original start, slots %d", count, made,
                 rr95_field.nSlots);
    else
        shim_log("opponents: %d computer riders on the grid (%d added), start place %d of %d on tile %d, slots %d",
                 count, made, start_now, count + 1, player_tile, rr95_field.nSlots);
}

void rr95_opponents_end(void)
{
    if (log_names && big)
        for (int row = 0; row < RESULT_ROWS_SHOWN; ++row) shim_log("rider names: results row '%s'", g_aszResultRowLines[row]);
    named = 0;
    painted = 0;
    dash_rider = NULL;
    rr95_field.apBikes = g_apRacers.apBikes;
    rr95_field.apRiders = g_apRacers.apRiders;
    rr95_field.nSlots = RACER_SLOT_COUNT;
    single = big = exact = shared_rows = waves = false;
    extras = 0;
}

void *rr95_opponents_finish_order(void *stock) { return big ? (void *)finish : stock; }
int rr95_opponents_finish_slots(int stock) { return big ? rr95_field.nSlots : stock; }
struct Rider **rr95_opponents_by_place(void) { return by_place; }

static DWORD remap(int slot)
{
    if (!slot) return g_pPlayerRacer->pRider->pStats->bBikeType;
    int k = slot - PAINT_FIRST;
    if (k >= 0 && k < painted) return (DWORD)paint_index(k);
    return (DWORD)copied_row(slot);
}

unsigned long rr95_opponents_rider_remap(struct Rider *rider)
{
    for (int i = 0; i < rr95_field.nSlots - 1; ++i)
        if (rr95_field.apRiders[i] == rider) return remap(i);
    return (DWORD)-1;
}

unsigned long rr95_opponents_bike_remap(struct Racer *bike)
{
    for (int i = 0; i < rr95_field.nSlots - 1; ++i)
        if (rr95_field.apBikes[i] == bike) return remap(i);
    return (DWORD)-1;
}

void rr95_opponents_result(const char *name, int result, unsigned long time)
{
    if (name) return;
    have_result = true;
    result_kind = result;
    result_time = time;
}

char *rr95_opponents_own_row(void)
{
    const char *time = NULL;
    if (have_result && result_kind) {
        time = g_pLocaleStrings[LOCALE_BUSTED_TIME];
    } else if (have_result) {
        DWORD tenths = result_time / 10;
        snprintf(time_text, sizeof time_text, "%lu:%s", (unsigned long)(tenths / 600),
                 FormatFraction("%02d%c%d", (int)(tenths % 600), 10));
        time = time_text;
    }
    if (!time) time = g_szEmptyTimeText;
    int place = g_abLocalPlayer[PLAYER_FINISH_PLACE] + 1;
    int width = (int)strlen(g_szEmptyTimeText);
    if (g_dwGameMode == RR95_MODE_BIG_GAME)
        snprintf(own_row, sizeof own_row, "%2d)  $%4d  %*s  %s", place, 0, width, time, GetPlayerDisplayName());
    else
        snprintf(own_row, sizeof own_row, "%2d)  %*s  %s", place, width, time, GetPlayerDisplayName());
    if (place > RESULT_ROWS_SHOWN) shim_log("opponents: results show the player in place %d, no prize money", place);
    return own_row;
}

int rr95_opponents_hidden_pace(int pace)
{
    /* A big field starts as a crowd, which drags a race-long average far below racing speed.
       A rider out of sight never goes slower than the pace every rider starts the race with. */
    int start = (g_abLocalPlayer[PLAYER_LEVEL] * 5 + 45) * 200 >> 8 << 8;
    return big && pace < start ? start : pace;
}
