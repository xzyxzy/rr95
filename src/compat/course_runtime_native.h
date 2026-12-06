#ifndef RR95_COMPAT_COURSE_RUNTIME_NATIVE_H
#define RR95_COMPAT_COURSE_RUNTIME_NATIVE_H

#include <stddef.h>

struct TileNode;
struct ShoulderChunk;
struct CourseSegment;

/* The archive owns the input images. The bridge owns all published graph and
 * stream storage; simulation must release its snapshots before course teardown. */
struct TileNode *rr95_finalize_course_runtime(void);
void rr95_release_course_runtime(void);
/* A borrowed span valid until the matching live course is released. */
struct TileNode *rr95_course_runtime_nodes(const struct TileNode *root, size_t *count);
struct ShoulderChunk *rr95_course_alloc_shoulders(void);
struct CourseSegment *rr95_clone_course_segment(struct CourseSegment *source);

/* Used by the checked COURSE.C view for failed loads and reloads. */
void FreeCourseData(void);

#endif
