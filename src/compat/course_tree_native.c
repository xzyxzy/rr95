#include "course_tree_native.h"

#include <stdlib.h>
#include <string.h>

#define NOD_TAG UINT32_C(0x4e4f4420)
#define RNOD_TAG UINT32_C(0x524e4f44)
#define SGS_TAG UINT32_C(0x53475320)
#define RSGS_TAG UINT32_C(0x52534753)
#define RPTH_TAG UINT32_C(0x52505448)

enum {
    NOD_HEADER_BYTES = 0x14,
    NOD_RECORD_BYTES = 0x20,
    NOD_TERMINAL_BYTES = 8,
    SGS_HEADER_BYTES = 0x10,
    SGS_RECORD_BYTES = 0x34,
    RPTH_HEADER_BYTES = 0x10,
    NODE_FLAG_RELOCATED = 0x02,
    NODE_FLAG_VISITED = 0x04,
    NODE_FLAG_SNAPSHOT_RELEASED = 0x10
};

static uint32_t read_u32le(const unsigned char *bytes)
{
    return (uint32_t)bytes[0] | (uint32_t)bytes[1] << 8 |
           (uint32_t)bytes[2] << 16 | (uint32_t)bytes[3] << 24;
}

static uint32_t read_u32be(const unsigned char *bytes)
{
    return (uint32_t)bytes[0] << 24 | (uint32_t)bytes[1] << 16 |
           (uint32_t)bytes[2] << 8 | (uint32_t)bytes[3];
}

static int tag_matches(const unsigned char *bytes, uint32_t tag)
{
    return read_u32le(bytes) == tag || read_u32be(bytes) == tag;
}

static int chunk_extent(const unsigned char *image, size_t image_size, size_t offset,
                        size_t header_size, uint32_t tag, size_t *chunk_size)
{
    int32_t declared_size;
    if (!image || offset > image_size || image_size - offset < header_size ||
        !tag_matches(image + offset, tag)) return 0;
    declared_size = (int32_t)read_u32le(image + offset + sizeof(uint32_t));
    if (declared_size < 0 || (size_t)declared_size < header_size ||
        (size_t)declared_size > image_size - offset) return 0;
    *chunk_size = (size_t)declared_size;
    return 1;
}

static RR95CourseNode *node_at(const RR95CourseTree *tree, uint32_t offset)
{
    size_t first = 0, end = tree->node_count;
    while (first < end) {
        size_t middle = first + (end - first) / 2;
        RR95CourseNode *node = &tree->nodes[middle];
        if (node->source_offset == offset) return node;
        if (node->source_offset < offset) first = middle + 1;
        else end = middle;
    }
    return NULL;
}

static RR95CourseDecodeStatus decode_segments(const void *image_pointer, size_t image_size,
                                               RR95CourseTree *tree)
{
    const unsigned char *image = (const unsigned char *)image_pointer;
    size_t chunk_size, records_size, i;
    uint32_t count;

    if (!chunk_extent(image, image_size, 0, SGS_HEADER_BYTES, RSGS_TAG, &chunk_size) &&
        !chunk_extent(image, image_size, 0, SGS_HEADER_BYTES, SGS_TAG, &chunk_size))
        return RR95_COURSE_DECODE_INVALID_HEADER;
    count = read_u32le(image + 8);
    if (count > RR95_COURSE_MAX_SEGMENTS)
        return RR95_COURSE_DECODE_LIMIT;
    records_size = (size_t)count * SGS_RECORD_BYTES;
    if (records_size > chunk_size - SGS_HEADER_BYTES)
        return RR95_COURSE_DECODE_MALFORMED_RECORD;

    tree->segments = count ? (RR95CourseSegment *)calloc(count, sizeof(tree->segments[0])) : NULL;
    if (count && !tree->segments) return RR95_COURSE_DECODE_ALLOCATION_FAILED;
    tree->segment_count = count;
    tree->sgs_image = image_pointer;
    tree->sgs_image_size = image_size;

    for (i = 0; i < count; ++i) {
        const unsigned char *record = image + SGS_HEADER_BYTES + i * SGS_RECORD_BYTES;
        RR95CourseSegment *segment = &tree->segments[i];
        uint32_t path_offset;
        const unsigned char *path;
        size_t field;
        int32_t stored_length = (int32_t)read_u32le(record);

        segment->id = (uint32_t)i + 1;
        segment->length = stored_length;
        segment->finish_distance = (int32_t)read_u32le(record + 40);
        segment->finish_offset = (int32_t)read_u32le(record + 44);
        segment->fork_runtime = NULL;
        /* The 0x34-byte SGS record has nine pointer-sized wire words, but word
         * seven is the runtime pFork slot and is initialized by graph binding.
         * The final three words are scalar finish-distance/offset/ID values. */
        for (field = 0; field < RR95_COURSE_CHUNK_POINTER_COUNT; ++field) {
            size_t wire_field = field < 7 ? field : 8;
            uint32_t offset = read_u32le(record + sizeof(uint32_t) * (wire_field + 1));
            segment->chunk_offsets[field] = offset;
            if (!offset) continue;
            if ((size_t)offset > chunk_size || chunk_size - (size_t)offset < sizeof(uint32_t))
                return RR95_COURSE_DECODE_OUT_OF_RANGE;
            segment->chunks[field] = image + offset;
        }

        path_offset = segment->chunk_offsets[0];
        if (!path_offset) return RR95_COURSE_DECODE_MALFORMED_RECORD;
        path = image + path_offset;
        {
            size_t path_size, path_data_size;
            uint32_t tile_count;
            if (!chunk_extent(image, chunk_size, path_offset, RPTH_HEADER_BYTES,
                              RPTH_TAG, &path_size)) return RR95_COURSE_DECODE_MALFORMED_RECORD;
            tile_count = read_u32le(path + 8);
#if SIZE_MAX < UINT64_MAX
            if ((uint64_t)tile_count * 2 > SIZE_MAX) return RR95_COURSE_DECODE_LIMIT;
#endif
            path_data_size = (size_t)tile_count * 2;
            if (path_data_size > path_size - RPTH_HEADER_BYTES || tile_count > INT32_MAX)
                return RR95_COURSE_DECODE_MALFORMED_RECORD;
            segment->length = (int32_t)tile_count;
        }
    }
    return RR95_COURSE_DECODE_OK;
}

static RR95CourseDecodeStatus decode_nodes(const void *image_pointer, size_t image_size,
                                            RR95CourseTree *tree)
{
    const unsigned char *image = (const unsigned char *)image_pointer;
    size_t chunk_size, i, offset = NOD_HEADER_BYTES;
    uint32_t count, root_offset;
    int compact = chunk_extent(image, image_size, 0, NOD_HEADER_BYTES, RNOD_TAG, &chunk_size);
    if (!compact && !chunk_extent(image, image_size, 0, NOD_HEADER_BYTES, NOD_TAG, &chunk_size))
        return RR95_COURSE_DECODE_INVALID_HEADER;
    count = read_u32le(image + 8);
    if (!count || count > RR95_COURSE_MAX_NODES)
        return RR95_COURSE_DECODE_LIMIT;
    if (count > (chunk_size - NOD_HEADER_BYTES) / (compact ? NOD_TERMINAL_BYTES : NOD_RECORD_BYTES))
        return RR95_COURSE_DECODE_MALFORMED_RECORD;
    root_offset = read_u32le(image + 0x10);

    tree->nodes = (RR95CourseNode *)calloc(count, sizeof(tree->nodes[0]));
    if (!tree->nodes) return RR95_COURSE_DECODE_ALLOCATION_FAILED;
    tree->node_count = count;
    tree->nod_image = image_pointer;
    tree->nod_image_size = image_size;

    /* RNOD's start/end markers are just type and flags. Index every exact
     * record start before resolving links; edges may run in both directions. */
    for (i = 0; i < count; ++i) {
        size_t stride;
        const unsigned char *record = image + offset;
        RR95CourseNode *node = &tree->nodes[i];
        if (chunk_size - offset < NOD_TERMINAL_BYTES) return RR95_COURSE_DECODE_MALFORMED_RECORD;
        int32_t type = (int32_t)read_u32le(record);
        if (type < RR95_COURSE_NODE_SEGMENT || type > RR95_COURSE_NODE_END)
            return RR95_COURSE_DECODE_INVALID_NODE;
        stride = compact && type >= RR95_COURSE_NODE_START ? NOD_TERMINAL_BYTES : NOD_RECORD_BYTES;
        if (stride > chunk_size - offset) return RR95_COURSE_DECODE_MALFORMED_RECORD;
        node->type = type;
        node->flags = read_u32le(record + 4) & ~(NODE_FLAG_RELOCATED | NODE_FLAG_VISITED |
                                                NODE_FLAG_SNAPSHOT_RELEASED);
        node->source_offset = (uint32_t)offset;
        offset += stride;
        if (type >= RR95_COURSE_NODE_START) continue;
        node->length = (int32_t)read_u32le(record + 0x14);
        node->branches[0] = (int8_t)record[0x18];
        node->branches[1] = (int8_t)record[0x19];
        if (type == RR95_COURSE_NODE_SEGMENT) {
            uint32_t segment = read_u32le(record + 0x10);
            if (segment >= tree->segment_count) return RR95_COURSE_DECODE_INVALID_SEGMENT;
            node->segment = &tree->segments[segment];
        }
    }

    tree->root = node_at(tree, root_offset);
    if (!tree->root) return RR95_COURSE_DECODE_OUT_OF_RANGE;
    for (i = 0; i < count; ++i) {
        RR95CourseNode *node = &tree->nodes[i];
        const unsigned char *record = image + node->source_offset;
        if (node->type >= RR95_COURSE_NODE_START) continue;
        for (unsigned side = 0; side < 2; ++side) {
            uint32_t link = read_u32le(record + 8 + 4 * side);
            if (link && !(node->links[side] = node_at(tree, link))) return RR95_COURSE_DECODE_OUT_OF_RANGE;
        }
        if (node->type == RR95_COURSE_NODE_SPLIT || node->type == RR95_COURSE_NODE_MERGE) {
            uint32_t trunk = read_u32le(record + 0x10);
            if (trunk && !(node->trunk = node_at(tree, trunk))) return RR95_COURSE_DECODE_OUT_OF_RANGE;
        }
    }
    return RR95_COURSE_DECODE_OK;
}

void rr95_course_tree_destroy(RR95CourseTree *tree)
{
    if (!tree) return;
    free(tree->nodes);
    free(tree->segments);
    memset(tree, 0, sizeof(*tree));
}

RR95CourseDecodeStatus rr95_course_tree_decode(const void *nod_image, size_t nod_image_size,
                                                const void *sgs_image, size_t sgs_image_size,
                                                RR95CourseTree *tree)
{
    RR95CourseTree decoded = {0};
    RR95CourseDecodeStatus status;

    if (!tree) return RR95_COURSE_DECODE_INVALID_ARGUMENT;
    memset(tree, 0, sizeof(*tree));
    if (!nod_image || !nod_image_size || !sgs_image || !sgs_image_size)
        return RR95_COURSE_DECODE_INVALID_ARGUMENT;

    status = decode_segments(sgs_image, sgs_image_size, &decoded);
    if (status == RR95_COURSE_DECODE_OK)
        status = decode_nodes(nod_image, nod_image_size, &decoded);
    if (status != RR95_COURSE_DECODE_OK) {
        rr95_course_tree_destroy(&decoded);
        return status;
    }
    *tree = decoded;
    return RR95_COURSE_DECODE_OK;
}

RR95CourseNode *rr95_course_tree_root(const RR95CourseTree *tree)
{
    return tree ? tree->root : NULL;
}

RR95CourseNode *rr95_course_tree_node(const RR95CourseTree *tree, size_t index)
{
    return tree && index < tree->node_count ? &tree->nodes[index] : NULL;
}

RR95CourseSegment *rr95_course_tree_segment(const RR95CourseTree *tree, size_t index)
{
    return tree && index < tree->segment_count ? &tree->segments[index] : NULL;
}
