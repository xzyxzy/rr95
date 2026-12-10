#include "draw_distance.h"
#include "../compat/draw_distance_bridge.h"
#include "../compat/far_texture_colors_bridge.h"
#if defined(__x86_64__)
#include "../compat/maf_family_native.h"
#include "../compat/maf_runtime_native.h"
#endif
#include "../settings/feature_flags.h"
#include "../settings/settings_schema.h"
#include "RENDERVIEW.H"
#define RR_DISPLAY_RECORDS
#include "DISPLIST.H"
#define RR_RESIDENCY_RECORDS_ONLY
#include "TRACKREC.H"
#include "MAFREQ.H"
#include "MAFSTREAM.H"
#include "TRAFFICVIEW.H"
#include "HAZARDANIM.H"

#include <stdlib.h>
#include <string.h>

static RRSettings *store;
static RRDrawDistance choice = RR_DRAW_NORMAL;
static const char setting[] = "RR95DrawDistance";

bool rr95_draw_distance_startup(RRSettings *settings)
{
    RRSettingsKey *key = NULL;
    uint32_t value = RR_DRAW_NORMAL;
    store = settings;
    choice = RR_DRAW_NORMAL;
    if (!store || rr_settings_open_key(store, RR_SCHEMA_KEY, true, &key) != RR_OK) return false;
    RRStatus status = rr_feature_choice_get(key, setting, RR_DRAW_DISTANCE_COUNT, &value);
    if (status == RR_ERROR_NOT_FOUND || status == RR_ERROR_CORRUPT_DATA || status == RR_ERROR_BUFFER_SIZE) {
        status = rr_feature_value_put(key, setting, RR_DRAW_NORMAL, false);
        if (status == RR_OK) status = rr_settings_flush(store);
    }
    rr_settings_close_key(key);
    if (status != RR_OK) return false;
    choice = (RRDrawDistance)value;
    return true;
}

RRDrawDistance rr95_draw_distance_choice(void) { return choice; }

bool rr95_draw_distance_select(RRDrawDistance value)
{
    RRSettingsKey *key = NULL;
    if (!store || (unsigned)value >= RR_DRAW_DISTANCE_COUNT ||
        rr_settings_open_key(store, RR_SCHEMA_KEY, true, &key) != RR_OK) return false;
    RRStatus status = rr_feature_value_put(key, setting, value, false);
    if (status == RR_OK) {
        status = rr_settings_flush(store);
        if (status != RR_OK) rr_feature_value_put(key, setting, choice, false);
    }
    rr_settings_close_key(key);
    if (status != RR_OK) return false;
    choice = value;
    return true;
}

/* A crossing can inspect slot -1. After the drawn tiles come the horizon
   and one lookahead slot for its visibility test. The track already keeps
   80 tiles ahead resident, so the simulation's ring need not change. */
enum { VIEW_SLOTS = RR95_DRAW_MAX_TILES + 2 };
static struct RenderSlot slots[1 + VIEW_SLOTS];
static struct RenderBucket buckets[2 * VIEW_SLOTS];
struct RenderSlot *const rr95_draw_slots = slots + 1;
struct RenderBucket *const rr95_draw_buckets = buckets;
int rr95_draw_ramp[RR95_DRAW_MAX_TILES + 1];
int rr95_draw_tiles = RR95_DRAW_NORMAL_TILES;

struct RenderBucket *rr95_draw_bucket(int tile, int count, int branch)
{
    int index = tile % count;
    if (index < 0) index += count;
    return &buckets[branch * (count + 1) + index];
}

/* The four streaming banks can be reused while their old scenery is still
   visible in a longer view. Keep the course's art families at stable
   addresses and resolve each tile against its own residency records. Load
   before PrepareRace posts any requests to the shared archive reader. */
#if defined(__x86_64__)
static RR95MafFamily *families;
#else
static struct MafBank **families;
#endif
static unsigned family_count;
extern DWORD g_dwMafFamilyChunkCount;
#if !defined(__x86_64__)
DWORD *__fastcall GetFamilyChunkHeader(int family);
DWORD *__fastcall LoadMafFamilyChunk(int family, DWORD **buffer);
DWORD *__fastcall RelocateResourceChunkTree(DWORD *data);
#endif
void shim_log(const char *format, ...);

void rr95_draw_distance_end(void)
{
#if defined(__x86_64__)
    for (unsigned i = 0; i < family_count; ++i) {
        void *image = (void *)families[i].image;
        rr95_maf_family_destroy(&families[i]);
        free(image);
    }
#else
    for (unsigned i = 0; i < family_count; ++i) free(families[i]);
#endif
    free(families);
    families = NULL;
    family_count = 0;
    rr95_draw_tiles = RR95_DRAW_NORMAL_TILES;
}

static bool load_course_art(void)
{
    if (!g_pCourseSgsChunk || g_dwMafFamilyChunkCount > UINT16_MAX) return false;
    families = calloc(g_dwMafFamilyChunkCount + 1, sizeof *families);
    if (!families) return false;
    family_count = g_dwMafFamilyChunkCount + 1;
    for (int s = 0; s < g_pCourseSgsChunk->nCount; ++s) {
        const struct ResidencyChunk *chunk = g_pCourseSgsChunk->pRecords[s].pResidency;
        for (int i = 0; chunk && i < chunk->nCount; ++i) {
            unsigned id = LOWORD(chunk->aRecords[i].dwFamily);
            if (id >= family_count) return false;
            if (
#if defined(__x86_64__)
                families[id].image
#else
                families[id]
#endif
            ) continue;
#if defined(__x86_64__)
            DWORD size, packed;
            size_t written;
            if (rr95_maf_image_sizes((int)id, &size, &packed)) return false;
            void *data = malloc(size);
            if (!data) return false;
            if (rr95_maf_read_image((int)id, data, size, &written) ||
                rr95_maf_family_bind(&families[id], data, written) != RR95_MAF_DECODE_OK) {
                free(data);
                return false;
            }
            rr95_far_texture_colors_maf_family((int)id, &families[id]);
#else
            const DWORD *header = GetFamilyChunkHeader(id);
            if (!header) return false;
            DWORD size = header[3] ? header[0] : header[1];
            DWORD *data = size ? malloc(size) : NULL;
            if (!data || !LoadMafFamilyChunk(id, &data)) {
                free(data);
                return false;
            }
            rr95_far_texture_colors_begin(id, data);
            RelocateResourceChunkTree(data);
            rr95_far_texture_colors_family(id);
            families[id] = (struct MafBank *)data;
#endif
        }
    }
    return true;
}

#if defined(__x86_64__)
static RR95MafFamily *tile_bank(const struct RoadTile *tile, unsigned bank)
#else
static struct MafBank *tile_bank(const struct RoadTile *tile, unsigned bank)
#endif
{
    const struct TileNode *node = tile->pNode;
    const struct ResidencyChunk *chunk = node ? node->pSegment->pResidency : NULL;
    int position = tile->nNodePosition >> 8;
    const struct ResidencyRecord *found = NULL;
    enum { FORWARD = 1, REVERSE, FORWARD_PREPARED, REVERSE_PREPARED };
    for (int i = 0; chunk && i < chunk->nCount; ++i) {
        const struct ResidencyRecord *r = &chunk->aRecords[i];
        if (r->bBank != bank) continue;
        if (r->nTile <= position && (r->bState == FORWARD || r->bState == FORWARD_PREPARED)) found = r;
        if (r->nTile >= position && !found && (r->bState == REVERSE || r->bState == REVERSE_PREPARED)) found = r;
        if (r->nTile > position && found) break;
    }
    if (!found) return NULL;
#if defined(__x86_64__)
    return &families[LOWORD(found->dwFamily)];
#else
    return families[LOWORD(found->dwFamily)];
#endif
}

#if !defined(__x86_64__)
static DWORD *child(DWORD *entries, unsigned index)
{
    return entries && index < entries[-1] ? (DWORD *)entries[index] : NULL;
}
#endif

void *rr95_draw_art(const struct RoadTile *tile, unsigned sprite, unsigned table, int group, int leaf)
{
    if (!families) {
        if (group >= 0) return GetMafGroupLeaf(sprite, table, group, leaf);
        if (leaf >= 0) return GetMafLeaf(sprite, table, leaf);
        return GetMafEntry(sprite, table);
    }
#if defined(__x86_64__)
    RR95MafFamily *family = tile_bank(tile, (sprite & MAF_ENTRY_BANK_MASK) >> MAF_ENTRY_BANK_SHIFT);
    if (!family) return NULL;
    if (group >= 0) {
        if (leaf < 0) return NULL;
        return rr95_maf_family_get_group_leaf(family, table,
            sprite & MAF_ENTRY_INDEX_MASK, (unsigned)group, (unsigned)leaf);
    }
    return leaf >= 0 ? rr95_maf_family_get_leaf(family, table,
        sprite & MAF_ENTRY_INDEX_MASK, (unsigned)leaf) :
        rr95_maf_family_get_entry(family, table, sprite & MAF_ENTRY_INDEX_MASK);
#else
    const struct MafBank *bank = tile_bank(tile, (sprite & MAF_ENTRY_BANK_MASK) >> MAF_ENTRY_BANK_SHIFT);
    if (!bank || table >= bank->dwTableCount) return NULL;
    DWORD *entry = child(bank->apTables[table], sprite & MAF_ENTRY_INDEX_MASK);
    if (group >= 0) entry = child(entry, group);
    return leaf >= 0 ? child(entry, leaf) : entry;
#endif
}

/* Pedestrian animation starts inside the original view. Draw the extra tiles
   from pinned art without waking the actor early or borrowing a streaming bank. */
int rr95_draw_far_actor(const struct HazardActor *actor, struct TileView *view)
{
    if (!families || view->nDepth <= RR95_DRAW_NORMAL_TILES * 256) return 0;
    const struct RoadTile *tile = actor->pAnchorTile ? (const struct RoadTile *)actor->pAnchorTile : view->pTile;
    AnimChunkPair art = {
        .pAnim = rr95_draw_art(tile, actor->dwArt, MAF_TABLE_HAZARD, -1, HAZARD_LEAF_ANIM),
        .pCans = rr95_draw_art(tile, actor->dwArt, MAF_TABLE_HAZARD, -1, HAZARD_LEAF_CANS)
    };
    /* First frame of each sequence in g_aHazardActorAnimIds, then the end. */
    static const int first[] = {0, 6, 7, 9, 15, 17, 23, 29};
    enum { STAND = 1, FLAG = 6, FLAG_ACTOR = 10, WAVING = 7 };
    int seq = actor->bDrawSeq, offset = actor->bDrawFrame;
    if (!actor->pDrawFrame || seq > FLAG || offset < 0 || offset >= first[seq + 1] - first[seq]) {
        seq = actor->nKind == FLAG_ACTOR && actor->nState == WAVING ? FLAG : STAND;
        offset = 0;
    }
    AnimFrame frame;
    if (art.pAnim && art.pCans && ResolveAnimVariantSet(&art, &g_aHazardActorAnimIds[2 * (first[seq] + offset)], &frame)) {
        struct Entity visual;
        memcpy(&visual, actor, sizeof visual);
        visual.pDrawAnim = art.pAnim;
        visual.pDrawCans = art.pCans;
#if defined(__x86_64__)
        visual.pDrawFrame = &frame;
#else
        visual.pDrawFrame = (DWORD)&frame;
#endif
        SelectRacerAnimFrame(&visual, view);
        if (visual.pSpriteShape)
            EmitTrackSpriteQuad(view, (struct SpriteState *)&visual.pSpriteShape, SPRITE_SCALE_DEFAULT,
                                visual.nDrawLane / 256, (visual.nDrawRise >> 8) + visual.nDrawHeight, visual.nDrawZ, 1);
    }
    return 1;
}

void rr95_draw_distance_begin(void)
{
    static const int tiles[RR_DRAW_DISTANCE_COUNT] = {
        RR95_DRAW_NORMAL_TILES, RR95_DRAW_NORMAL_TILES * 3 / 2, RR95_DRAW_MAX_TILES
    };
    rr95_draw_distance_end();
    if (choice == RR_DRAW_NORMAL || load_course_art()) rr95_draw_tiles = tiles[choice];
    else {
        rr95_draw_distance_end();
        shim_log("draw distance: could not load course art, using Normal for this race");
    }
    shim_log("draw distance: %d road tiles", rr95_draw_tiles);
    /* A shorter race view must not reuse a projected tile as its lookahead. */
    memset(slots, 0, sizeof slots);
}

/* A longer view can contain both ends of a fork. The split loop steps the
   curves before projecting; the merge loop expects that step already done. */
void rr95_draw_step_to_merge(struct RenderContext *contexts, const struct RingSegment *single)
{
    for (int side = 0; side < 2; ++side) {
        contexts[side].nStepX += single->apTiles[0]->nCurve;
        contexts[side].nStepY = single->apTiles[0]->nGrade;
    }
}
