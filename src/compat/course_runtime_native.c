/* Game-facing records, distinct from both the wire format and decoder sidecars. */
#include "course_runtime_native.h"
#include "course_tree_native.h"
#if defined(_WIN64)
#include "maf_runtime_native.h"
#endif
#include <limits.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#define RR_DISPLAY_RECORDS
#define RR_TRACK_RECORDS
#include "DISPLIST.H"
#include "TRACKREC.H"
#include "ARCHIVE.H"

_Static_assert(sizeof(struct CourseSegment) == (sizeof(void *) == 8 ? 0x60 : 0x34), "native segment extent");
_Static_assert(sizeof(struct TileNode) == (sizeof(void *) == 8 ? 0x40 : 0x20), "native node extent");
_Static_assert(offsetof(struct CourseSegment, nFinishDistance) == (sizeof(void *) == 8 ? 0x50 : 0x28), "segment scalar tail");
#if defined(_WIN64)
_Static_assert(offsetof(struct TileNode, apRejoinEdge) == 0x28, "separate native edge slots");
_Static_assert(offsetof(struct TileNode, pSnapshot) == 0x38, "separate native snapshot");
#endif

extern struct IndexedArchive *g_pCourseArchive;
extern struct TileNode *g_pCourseTree;
extern struct ResidencyChunk *g_pMafStreamConfig;
extern DWORD g_nResourceOpenError;
#if !defined(_WIN64)
DWORD *__fastcall GetFamilyChunkHeader(int family);
#endif
DWORD *__fastcall PoolAlloc(unsigned int bytes);

enum { PATH, SCENERY, RESIDENCY, TILE_TYPE, SHOULDERS, LANES, HAZARDS, EVENTS, STREAM_COUNT };
struct StreamSpan { size_t offset, size; unsigned kind; DWORD tag; };
struct WalkFrame { struct TileNode *node; unsigned next; };
struct ShoulderStorage { struct ShoulderChunk chunk; struct ShoulderRecord extra; };
struct CourseRuntime {
    struct NodChunk nod;
    struct SegmentChunk sgs;
    struct TileNode *nodes;
    struct CourseSegment *segments;
    BYTE *streams;
    struct ShoulderStorage *shoulders;
    size_t shoulder_count, shoulder_used;
    struct EventChunk *empty_events;
};
static struct CourseRuntime live;
/* Only the synchronous bind walk may request normalization storage. */
static struct CourseRuntime *normalizing;

static DWORD u32(const BYTE *p)
{
    return (DWORD)p[0] | (DWORD)p[1] << 8 | (DWORD)p[2] << 16 | (DWORD)p[3] << 24;
}

static int is_tag(DWORD actual, DWORD expected)
{
    DWORD swapped = (expected >> 24) | ((expected >> 8) & 0xff00u) |
                    ((expected << 8) & 0xff0000u) | (expected << 24);
    return actual == expected || actual == swapped;
}

static int records_fit(size_t size, size_t header, int count, size_t stride, int minimum)
{
    return size >= header && count >= minimum && (size_t)count <= (size - header) / stride;
}

/* Keep the decoder's opaque-chunk contract unchanged. These stronger checks
 * describe the imported normalization/lane helpers and game-facing stream records. */
static int stream_span(const RR95CourseTree *tree, size_t segment, unsigned kind,
                       struct StreamSpan *span)
{
    static const DWORD tags[STREAM_COUNT] = {
        0x52505448, 0x52524f42, 0x5252534d, 0, 0x52534c44, 0x524c414e, 0x52485a44, 0x52534543
    };
    const BYTE *image = tree->sgs_image, *p;
    size_t limit = u32(image + 4), offset = tree->segments[segment].chunk_offsets[kind], size;
    int count, length = tree->segments[segment].length;
    DWORD tag = tags[kind];
    if (!offset) return kind != PATH && kind != TILE_TYPE && kind != SHOULDERS && kind != LANES;
    if (offset % 4 || offset < 16 + tree->segment_count * 52 ||
        offset > limit || limit - offset < 12) return 0;
    p = image + offset;
    size = u32(p + 4);
    count = (int)u32(p + 8);
    if (size < 12 || size > limit - offset || size > INT_MAX || count < 0) return 0;
    if (kind == TILE_TYPE) {
        static const DWORD types[] = {0x52424c44, 0x5248494c, 0x524d544e, 0x52445744};
        unsigned i;
        for (i = 0; i < sizeof(types) / sizeof(types[0]); ++i)
            if (is_tag(u32(p), types[i])) { tag = types[i]; break; }
        if (!tag) return 0;
    } else if (!is_tag(u32(p), tag)) return 0;
    switch (kind) {
    case PATH:
        if (!records_fit(size, 16, count, 2, 1) || count > INT_MAX / 256) return 0;
        break;
    case SCENERY:
        if (!records_fit(size, 20, count, 4, 0)) return 0;
        break;
    case RESIDENCY:
        if (!records_fit(size, 24, count, sizeof(struct ResidencyRecord), 0) || p[12] > 4) return 0;
        break;
    case TILE_TYPE:
        if (tag == 0x5248494c) {
            if (!records_fit(size, 20, count, sizeof(struct HillRecord), 1)) return 0;
        } else if (tag == 0x52424c44) {
            if (!records_fit(size, 16, length, 2, 1)) return 0;
        } else {
            int left, right;
            size_t runs;
            if (size < 24) return 0;
            left = (int)u32(p + 12); right = (int)u32(p + 16);
            if (left < 1 || right < 1) return 0;
            runs = (size_t)left + (size_t)right;
            if (runs > (size - 24) / sizeof(struct MountainRecord) ||
                !records_fit(size, 24 + runs * sizeof(struct MountainRecord), length, 2, 1)) return 0;
        }
        break;
    case SHOULDERS:
        if (!records_fit(size, 16, count, sizeof(struct ShoulderRecord), 1)) return 0;
        break;
    case LANES:
        if (!records_fit(size, 16, count, sizeof(struct LaneRecord), 1)) return 0;
        break;
    case HAZARDS:
        if (!records_fit(size, 16, count, 8, 0)) return 0;
        break;
    case EVENTS:
        if (!records_fit(size, 20, count, sizeof(struct EventRecord), 0)) return 0;
        break;
    }
    span->offset = offset; span->size = size; span->kind = kind; span->tag = tag;
    return 1;
}

static int span_order(const void *a, const void *b)
{
    const struct StreamSpan *left = a, *right = b;
    return left->offset < right->offset ? -1 : left->offset != right->offset;
}

static void destroy_runtime(struct CourseRuntime *state)
{
    free(state->nodes);
    free(state->segments);
    free(state->streams);
    free(state->shoulders);
    free(state->empty_events);
    memset(state, 0, sizeof(*state));
}

struct ShoulderChunk *rr95_course_alloc_shoulders(void)
{
    if (!normalizing || normalizing->shoulder_used == normalizing->shoulder_count) return NULL;
    return &normalizing->shoulders[normalizing->shoulder_used++].chunk;
}

/* Retail compacts from the advanced cursor, not from the event table base.
 * Simulate that exact sequence before calling it: nominal nCount alone does
 * not prove its read/write spans. Padding is usable only inside this chunk. */
static int events_safe(const struct EventChunk *events, BYTE *scratch)
{
    struct EventRecord *records;
    size_t capacity;
    int count, i;
    /* An empty table has nothing to compact. Its private copy omits disk padding. */
    if (!events || !events->nCount) return 1;
    memcpy(scratch, events, (size_t)events->nSize);
    records = (struct EventRecord *)(scratch + offsetof(struct EventChunk, aRecords));
    capacity = ((size_t)events->nSize - offsetof(struct EventChunk, aRecords)) / sizeof(*records);
    count = events->nCount;
    for (i = 0; i < count; ++i) {
        int duration = (int)((DWORD)records[i].nEnd - (DWORD)records[i].nStart - 2u);
        int type = (signed char)records[i].bType + 1;
        if (duration < 1 && type >= 0 && type <= 3) {
            if (i < count - 1) {
                if ((size_t)i + (size_t)count - 1 >= capacity) return 0;
                memmove(&records[2 * (size_t)i], &records[2 * (size_t)i + 1],
                        (size_t)(count - 1 - i) * sizeof(*records));
            }
            --count;
        }
    }
    return 1;
}

static int validate_nodes(const RR95CourseTree *tree)
{
    size_t i;
    if (tree->root->type != COURSE_NODE_SEGMENT) return 0;
    for (i = 0; i < tree->node_count; ++i) {
        const RR95CourseNode *node = &tree->nodes[i];
        if (node->type == COURSE_NODE_SEGMENT) {
            if (!node->links[0] || !node->links[1] || node->length != node->segment->length ||
                node->length < 1 || node->length > INT_MAX / 256) return 0;
        } else if (node->type == COURSE_NODE_SPLIT || node->type == COURSE_NODE_MERGE) {
            if (node->length < 0 || (unsigned char)node->branches[0] > 1 ||
                (unsigned char)node->branches[1] > 1 || !node->trunk || !node->links[0] || !node->links[1] ||
                node->trunk->type != COURSE_NODE_SEGMENT ||
                node->links[0]->type != COURSE_NODE_SEGMENT || node->links[1]->type != COURSE_NODE_SEGMENT) return 0;
        }
    }
    return 1;
}

static struct TileNode *native_node(const RR95CourseTree *tree, struct CourseRuntime *state,
                                    const RR95CourseNode *node)
{
    return node ? &state->nodes[node - tree->nodes] : NULL;
}

static void copy_records(const RR95CourseTree *tree, struct CourseRuntime *state)
{
    size_t i;
    for (i = 0; i < tree->segment_count; ++i) {
        const RR95CourseSegment *source = &tree->segments[i];
        struct CourseSegment *target = &state->segments[i];
        void *chunks[STREAM_COUNT];
        unsigned k;
        for (k = 0; k < STREAM_COUNT; ++k)
            chunks[k] = source->chunk_offsets[k] ? state->streams + source->chunk_offsets[k] : NULL;
        target->pPath = chunks[PATH]; target->pScenery = chunks[SCENERY]; target->pResidency = chunks[RESIDENCY];
        target->pTileType = chunks[TILE_TYPE]; target->pShoulders = chunks[SHOULDERS];
        target->pLanes = chunks[LANES]; target->pHazards = chunks[HAZARDS]; target->pEvents = chunks[EVENTS];
        if (target->pEvents && !target->pEvents->nCount) {
            /* Win32 binds an empty table's header from its end and the next twelve bytes from its start. */
            struct EventChunk *copy = &state->empty_events[i];
            size_t at = source->chunk_offsets[EVENTS] + offsetof(struct EventChunk, aRecords);
            size_t end = u32((const BYTE *)tree->sgs_image + 4);
            memcpy(copy, target->pEvents, offsetof(struct EventChunk, aRecords));
            if (at < end)
                memcpy(copy->aRecords, (const BYTE *)tree->sgs_image + at,
                       end - at < sizeof(copy->aRecords) ? end - at : sizeof(copy->aRecords));
            target->pEvents = copy;
        }
        target->nLength = source->length; target->nId = (int)source->id;
        target->nFinishDistance = source->finish_distance; target->nFinishOffset = source->finish_offset;
        target->pFork = NULL;
    }
    for (i = 0; i < tree->node_count; ++i) {
        const RR95CourseNode *source = &tree->nodes[i];
        struct TileNode *target = &state->nodes[i];
        target->nType = source->type; target->nLength = source->length;
        target->apLink[0] = native_node(tree, state, source->links[0]);
        target->apLink[1] = native_node(tree, state, source->links[1]);
        if (source->type == COURSE_NODE_SEGMENT) {
            target->pSegment = &state->segments[source->segment - tree->segments];
            TILE_NODE_REJOIN_EDGE(target, 0) = NULL;
            TILE_NODE_REJOIN_EDGE(target, 1) = NULL;
        } else if (source->type == COURSE_NODE_SPLIT || source->type == COURSE_NODE_MERGE) {
            target->pTrunk = native_node(tree, state, source->trunk);
            target->abBranch[0] = source->branches[0]; target->abBranch[1] = source->branches[1];
        }
        /* No serialized visit, snapshot or finish-distance state is live. */
        target->dwFlags = 0;
        target->pSnapshot = NULL;
    }
    state->nod.dwTag = 0x4e4f4420;
    state->nod.nSize = (int)u32((const BYTE *)tree->nod_image + 4);
    state->nod.nCount = (int)tree->node_count;
    state->nod.pRoot = native_node(tree, state, tree->root);
    state->sgs.dwTag = 0x53475320;
    state->sgs.nSize = (int)u32((const BYTE *)tree->sgs_image + 4);
    state->sgs.nCount = (int)tree->segment_count;
    state->sgs.pRecords = state->segments;
}

static int bank_sizes(const struct CourseRuntime *state, DWORD sizes[4], DWORD *scratch)
{
    const struct ResidencyChunk *config = state->nod.pRoot->pSegment->pResidency;
    unsigned banks = config ? config->bStreamCount : 0;
    int s, i;
    for (s = 0; s < state->sgs.nCount; ++s) {
        const struct ResidencyChunk *chunk = state->segments[s].pResidency;
        if (!chunk) continue;
        for (i = 0; i < chunk->nCount; ++i) {
            const struct ResidencyRecord *record = &chunk->aRecords[i];
            unsigned bank = record->bBank;
            int family = LOWORD(record->dwFamily);
            DWORD decoded, packed;
            if (bank >= 4 || (record->bState && bank >= banks)) return 0;
            if (record->bState < 1 || record->bState > 4) continue;
#if defined(_WIN64)
            if (rr95_maf_image_sizes(family, &decoded, &packed)) return 0;
#else
            DWORD *header = GetFamilyChunkHeader(family);
            if (!header) return 0;
            decoded = header[0]; packed = header[1];
#endif
            if (sizes[bank] < decoded) sizes[bank] = decoded;
            if (*scratch < packed) *scratch = packed;
        }
    }
    return 1;
}

static int bind_nodes(struct CourseRuntime *state, struct WalkFrame *stack, BYTE *scratch)
{
    size_t depth = 1;
    stack[0].node = state->nod.pRoot;
    while (depth) {
        struct WalkFrame *frame = &stack[depth - 1];
        struct TileNode *node = frame->node, *child;
        int fork = node->nType == COURSE_NODE_SPLIT || node->nType == COURSE_NODE_MERGE;
        unsigned children = fork ? 3 : node->nType == COURSE_NODE_SEGMENT ? 2 : 0;
        if (!(node->dwFlags & COURSE_NODE_VISITED)) {
            node->dwFlags |= COURSE_NODE_RELOCATED | COURSE_NODE_VISITED;
            if (node->nType == COURSE_NODE_SEGMENT) {
                if (!events_safe(node->pSegment->pEvents, scratch)) return 0;
                NormalizeSegmentStreams(node);
            }
        }
        if (frame->next < children) {
            unsigned next = frame->next++;
            child = fork && !next ? node->pTrunk : node->apLink[next - (unsigned)fork];
            if (child->dwFlags & COURSE_NODE_VISITED) continue;
            /* Each pushed node is new; depth is bounded by the decoded node count. */
            stack[depth++] = (struct WalkFrame){child, 0};
        } else {
            if (fork) ReconcileForkLaneCounts(node);
            --depth;
        }
    }
    return 1;
}

static DWORD build_runtime(const RR95CourseTree *tree, struct CourseRuntime *state)
{
    struct StreamSpan *spans = NULL;
    struct WalkFrame *stack = NULL;
    BYTE *scratch = NULL;
    size_t i, count = 0, max_events = 0, stream_size = u32((const BYTE *)tree->sgs_image + 4);
    DWORD sizes[4] = {0}, scratch_size = 0, error = ERROR_NOT_ENOUGH_MEMORY;
    if (!validate_nodes(tree)) return ERROR_INVALID_DATA;
    state->nodes = calloc(tree->node_count, sizeof(*state->nodes));
    state->segments = calloc(tree->segment_count, sizeof(*state->segments));
    state->streams = calloc(1, stream_size);
    state->shoulders = calloc(tree->segment_count, sizeof(*state->shoulders));
    state->shoulder_count = tree->segment_count;
    state->empty_events = calloc(tree->segment_count, sizeof(*state->empty_events));
    spans = calloc(tree->segment_count * STREAM_COUNT, sizeof(*spans));
    stack = calloc(tree->node_count, sizeof(*stack));
    if (!state->nodes || !state->segments || !state->streams || !state->shoulders || !state->empty_events ||
        !spans || !stack) goto done;
    error = ERROR_INVALID_DATA;
    for (i = 0; i < tree->segment_count; ++i) {
        unsigned kind;
        for (kind = 0; kind < STREAM_COUNT; ++kind) {
            struct StreamSpan span = {0};
            if (!stream_span(tree, i, kind, &span)) goto done;
            if (!span.offset) continue;
            spans[count++] = span;
            if (kind == EVENTS && max_events < span.size) max_events = span.size;
        }
    }
    qsort(spans, count, sizeof(*spans), span_order);
    for (i = 1; i < count; ++i) {
        const struct StreamSpan *a = &spans[i - 1], *b = &spans[i];
        if (a->offset == b->offset && a->size == b->size && a->kind == b->kind) continue;
        if (b->offset < a->offset + a->size) goto done;
    }
    memcpy(state->streams, tree->sgs_image, stream_size);
    for (i = 0; i < count; ++i) *(DWORD *)(state->streams + spans[i].offset) = spans[i].tag;
    copy_records(tree, state);
    if (!bank_sizes(state, sizes, &scratch_size)) goto done;
    if (max_events) {
        scratch = calloc(1, max_events);
        if (!scratch) { error = ERROR_NOT_ENOUGH_MEMORY; goto done; }
    }
    g_nSegmentNodeVisits = 0;
    normalizing = state;
    if (!bind_nodes(state, stack, scratch)) goto done;
    StoreMafStreamSizes(sizes, scratch_size);
    error = ERROR_SUCCESS;
 done:
    normalizing = NULL;
    free(scratch); free(stack); free(spans);
    return error;
}

/* A chunk's own size field is not an allocation bound. Match both its identity
 * and tag/ID in the active archive, not a same-tag payload in another archive. */
static size_t archive_extent(const struct IndexedArchive *archive, const void *payload, int tag)
{
    const struct ResourceDirectory *directory;
    if (!archive || !payload) return 0;
    for (directory = archive->pDirectory; directory; directory = directory->pNext) {
        int i;
        for (i = 0; i < directory->nCount; ++i) {
            const struct ResourceEntry *entry = &directory->aEntries[i];
            if (entry->nTag == tag && entry->nId == 1)
                return entry->pPayload == payload && entry->nSize > 0 ? (size_t)entry->nSize : 0;
        }
    }
    return 0;
}

void rr95_release_course_runtime(void)
{
    DWORD sizes[4] = {0};
    /* Snapshots are pool/simulation-owned and must already have been released. */
    destroy_runtime(&live);
    g_pCourseNodChunk = NULL; g_pCourseSgsChunk = NULL; g_pCourseTree = NULL;
    g_pMafStreamConfig = NULL;
    g_nSegmentNodeVisits = g_nLastCourseSegmentIndex = 0;
    StoreMafStreamSizes(sizes, 0);
}

struct TileNode *rr95_finalize_course_runtime(void)
{
    RR95CourseTree tree = {0};
    struct CourseRuntime pending = {0};
    RR95CourseDecodeStatus status;
    size_t nod_size, sgs_size;
    DWORD error;
    if (live.nodes) {
        if (g_pCourseNodChunk == &live.nod && g_pCourseSgsChunk == &live.sgs) return live.nod.pRoot;
        g_nResourceOpenError = ERROR_INVALID_DATA;
        return NULL;
    }
    nod_size = archive_extent(g_pCourseArchive, g_pCourseNodChunk, 0x4e4f4420);
    sgs_size = archive_extent(g_pCourseArchive, g_pCourseSgsChunk, 0x53475320);
    status = rr95_course_tree_decode(g_pCourseNodChunk, nod_size, g_pCourseSgsChunk, sgs_size, &tree);
    error = status == RR95_COURSE_DECODE_ALLOCATION_FAILED ? ERROR_NOT_ENOUGH_MEMORY : ERROR_INVALID_DATA;
    if (status == RR95_COURSE_DECODE_OK) error = build_runtime(&tree, &pending);
    rr95_course_tree_destroy(&tree);
    if (error) {
        destroy_runtime(&pending);
        rr95_release_course_runtime();
        g_nResourceOpenError = error;
        return NULL;
    }
    live = pending;
    g_pCourseNodChunk = &live.nod; g_pCourseSgsChunk = &live.sgs;
    g_pCourseTree = live.nod.pRoot;
    g_nResourceOpenError = ERROR_SUCCESS;
    return live.nod.pRoot;
}

struct TileNode *rr95_course_runtime_nodes(const struct TileNode *root, size_t *count)
{
    if (!root || root != live.nod.pRoot) {
        *count = 0;
        return NULL;
    }
    *count = (size_t)live.nod.nCount;
    return live.nodes;
}

/* The old twelve-DWORD walk crosses scalar fields on x64. Copy only the four
 * owned stream types through named slots; retain the builder's pool ownership. */
struct CourseSegment *rr95_clone_course_segment(struct CourseSegment *source)
{
    struct CourseSegment *copy = (struct CourseSegment *)PoolAlloc(sizeof(*copy));
    void *chunks[4];
    void *copies[4];
    unsigned i;
    if (!copy) return NULL;
    *copy = *source;
    chunks[0] = source->pPath; chunks[1] = source->pShoulders;
    chunks[2] = source->pLanes; chunks[3] = source->pHazards;
    for (i = 0; i < 4; ++i) {
        size_t bytes;
        copies[i] = NULL;
        if (!chunks[i]) continue;
        bytes = ((DWORD *)chunks[i])[1];
        if (bytes < 8 || bytes > INT_MAX) return NULL;
        /* A normalized single shoulder gains a record without changing its
         * legacy nSize word. Its actual owned extent includes that record. */
        if (i == 1) {
            struct ShoulderChunk *shoulders = chunks[i];
            size_t used;
            if (shoulders->nCount < 1 || (size_t)shoulders->nCount >
                (INT_MAX - offsetof(struct ShoulderChunk, aRecords)) / sizeof(struct ShoulderRecord)) return NULL;
            used = offsetof(struct ShoulderChunk, aRecords) + (size_t)shoulders->nCount * sizeof(struct ShoulderRecord);
            bytes = used;
        }
        copies[i] = PoolAlloc((unsigned)bytes);
        if (!copies[i]) return NULL;
        memcpy(copies[i], chunks[i], bytes);
        if (i == 1) ((struct ShoulderChunk *)copies[i])->nSize = (int)bytes;
    }
    copy->pPath = copies[0]; copy->pShoulders = copies[1];
    copy->pLanes = copies[2]; copy->pHazards = copies[3];
    return copy;
}
