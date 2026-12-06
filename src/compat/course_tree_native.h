#ifndef RR95_COMPAT_COURSE_TREE_NATIVE_H
#define RR95_COMPAT_COURSE_TREE_NATIVE_H

#include <stddef.h>
#include <stdint.h>

enum {
    RR95_COURSE_NODE_SEGMENT = 0,
    RR95_COURSE_NODE_SPLIT = 1,
    RR95_COURSE_NODE_MERGE = 2,
    RR95_COURSE_NODE_START = 3,
    RR95_COURSE_NODE_END = 4,
    RR95_COURSE_MAX_NODES = 65536,
    RR95_COURSE_MAX_SEGMENTS = 65536,
    RR95_COURSE_CHUNK_POINTER_COUNT = 8
};

typedef enum RR95CourseDecodeStatus {
    RR95_COURSE_DECODE_OK = 0,
    RR95_COURSE_DECODE_INVALID_ARGUMENT,
    RR95_COURSE_DECODE_INVALID_HEADER,
    RR95_COURSE_DECODE_OUT_OF_RANGE,
    RR95_COURSE_DECODE_MALFORMED_RECORD,
    RR95_COURSE_DECODE_INVALID_NODE,
    RR95_COURSE_DECODE_INVALID_SEGMENT,
    RR95_COURSE_DECODE_LIMIT,
    RR95_COURSE_DECODE_ALLOCATION_FAILED
} RR95CourseDecodeStatus;

/* Native runtime views; source NOD/SGS images remain caller-owned and unchanged. */
typedef struct RR95CourseSegment {
    int32_t length;
    uint32_t id;
    int32_t finish_distance;
    int32_t finish_offset;
    const void *chunks[RR95_COURSE_CHUNK_POINTER_COUNT];
    uint32_t chunk_offsets[RR95_COURSE_CHUNK_POINTER_COUNT];
    void *fork_runtime;
} RR95CourseSegment;

typedef struct RR95CourseNode {
    int32_t type;
    uint32_t flags;
    int32_t length;
    int8_t branches[2];
    uint32_t source_offset;
    struct RR95CourseNode *links[2];
    struct RR95CourseNode *trunk;
    RR95CourseSegment *segment;
    void *snapshot;
} RR95CourseNode;

typedef struct RR95CourseTree {
    RR95CourseNode *root;
    RR95CourseNode *nodes;
    size_t node_count;
    RR95CourseSegment *segments;
    size_t segment_count;
    const void *nod_image;
    size_t nod_image_size;
    const void *sgs_image;
    size_t sgs_image_size;
} RR95CourseTree;

/* The decoder follows bidirectional course links, so shared nodes and cycles
 * are represented as links to the same native node rather than rejected. */
/* Initialize tree to {0}; the decoded sidecars borrow both source images. */
RR95CourseDecodeStatus rr95_course_tree_decode(const void *nod_image, size_t nod_image_size,
                                                const void *sgs_image, size_t sgs_image_size,
                                                RR95CourseTree *tree);
void rr95_course_tree_destroy(RR95CourseTree *tree);
RR95CourseNode *rr95_course_tree_root(const RR95CourseTree *tree);
RR95CourseNode *rr95_course_tree_node(const RR95CourseTree *tree, size_t index);
RR95CourseSegment *rr95_course_tree_segment(const RR95CourseTree *tree, size_t index);

#endif
