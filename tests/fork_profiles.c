/* Compare the native routine with the retained i686 instructions, then use the
 * same deterministic corpus and scalar checksum on x64 with pointers above 4 GiB.
 * Interpolation is a controlled dependency: both routines see the same callback.
 */
#include <inttypes.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/compat/fork_profiles.h"
#define RR_TRACK_RECORDS
#define RR_RENDERREC_TILES_ONLY
#include "RENDERREC.H"
#include "TRACKREC.H"
#include "TILEGEOM.H"

#define REQUIRE(condition) do { \
    if (!(condition)) { fprintf(stderr, "%s:%d: %s (sample %u)\n", __FILE__, __LINE__, #condition, sample); exit(1); } \
} while (0)

enum { SAMPLE_COUNT = 100000 };
static unsigned sample;
static int interpolation_failure;
static uint32_t random_state = UINT32_C(0x31415926);

struct ForkCase {
    uint32_t before[8];
    struct RingSegment segment;
    struct RoadTile external[2];
    uint32_t after[8];
};

struct Fixture {
    struct ForkCase actual;
    struct TileNode road, next, previous;
    struct ForkSnapshot next_snapshot, previous_snapshot;
};

static uint32_t random_word(void)
{
    random_state ^= random_state << 13;
    random_state ^= random_state >> 17;
    random_state ^= random_state << 5;
    return random_state;
}

static int32_t add32(int32_t a, int32_t b) { return (int32_t)((uint32_t)a + (uint32_t)b); }
static int32_t sub32(int32_t a, int32_t b) { return (int32_t)((uint32_t)a - (uint32_t)b); }

BYTE __fastcall InterpolateTrackPoint(int *start, int *end, int *other_start, int *other_end, int *out)
{
    int32_t numerator, denominator, slope;
    (void)other_end;
    if (interpolation_failure) return 0;
    out[0] = add32(other_start[0], start[0]) / 2;
    numerator = (int32_t)((uint32_t)sub32(end[1], start[1]) << 16);
    denominator = sub32(end[0], start[0]);
    REQUIRE(denominator > 0);
    slope = (int32_t)((int64_t)numerator / denominator);
    out[1] = add32((int32_t)((uint32_t)sub32(out[0], start[0]) * (uint32_t)slope) >> 16, start[1]);
    return 1;
}

static void setup_case(struct Fixture *fixture)
{
    static const int32_t clear_tiles[] = {1, 2, 8, 16, 127, 128, 65535, INT32_MAX, -1, -7, INT32_MIN};
    static const int32_t widths[] = {0, 1, -1, 32, 64, 65535, INT32_MAX, INT32_MIN};
    struct ForkCase *value = &fixture->actual;
    struct RingSegment *segment = &value->segment;
    struct RoadTile *left, *right;
    int32_t base, step;
    unsigned i;
    memset(value, 0xa5, sizeof(*value));
    segment->apTiles[0] = sample & 1 ? &value->external[0] : &segment->aTiles[0];
    segment->apTiles[1] = sample & 1 ? &value->external[1] : &segment->aTiles[1];
    if (sample % 29 == 0) segment->apTiles[1] = segment->apTiles[0];
    left = segment->apTiles[0];
    right = segment->apTiles[1];
    segment->bForkDepth = (signed char)(sample % 256);
    segment->nForkEvent = (int)(sample % 9) - 1;
    segment->nBranchGap = sample % 7 == 0 ? (int32_t)random_word() : (int)(random_word() % 12000) - 6000;
    left->pNode = &fixture->road;
    left->bShape = (BYTE)(sample % 5);
    left->anShoulderWidth[1] = widths[random_word() % 8];
    right->anShoulderWidth[0] = widths[random_word() % 8];
    left->anShoulderHeight[1] = (int32_t)random_word();
    right->anShoulderHeight[0] = (int32_t)random_word();
    left->anRoadEdge[1] = (int32_t)random_word();
    right->anRoadEdge[0] = (int32_t)random_word();
    base = sample % 11 == 0 ? INT32_MAX - 10000 : (int)(random_word() % 12000) - 6000;
    step = (int32_t)(random_word() % 2000) + 1;
    left->anOuterEdge[1] = base;
    right->anOuterEdge[0] = (int32_t)random_word();
    for (i = 0; i < 3; ++i) {
        left->aptProfile[i * 2 + 1].x = base + (int)(i + 1) * step;
        left->aptProfile[i * 2 + 1].y = (int32_t)random_word();
        right->aptProfile[i * 2].x = (int32_t)random_word();
        right->aptProfile[i * 2].y = (int32_t)random_word();
    }
    fixture->next_snapshot.nClearTile = clear_tiles[random_word() % 11];
    fixture->previous_snapshot.nClearTile = clear_tiles[random_word() % 11];
    interpolation_failure = sample % 3 == 0;
}

static void allow_field(unsigned char *allowed, const struct ForkCase *value, const void *field, size_t bytes)
{
    size_t offset = (const unsigned char *)field - (const unsigned char *)value;
    REQUIRE(offset <= sizeof(*value) && bytes <= sizeof(*value) - offset);
    memset(allowed + offset, 1, bytes);
}

static void check_unchanged(const struct ForkCase *before, const struct ForkCase *after)
{
    unsigned char allowed[sizeof(*after)] = {0};
    const struct RoadTile *left = after->segment.apTiles[0], *right = after->segment.apTiles[1];
    size_t i;
#define ALLOW(field) allow_field(allowed, after, &(field), sizeof(field))
    ALLOW(after->segment.bHillBandsA);
    ALLOW(after->segment.bHillBandsB);
    ALLOW(left->anShoulderWidth[1]); ALLOW(right->anShoulderWidth[0]);
    ALLOW(left->anShoulderHeight[1]); ALLOW(right->anShoulderHeight[0]);
    ALLOW(left->anOuterEdge[1]); ALLOW(right->anOuterEdge[0]);
    for (i = 0; i < 3; ++i) {
        ALLOW(left->aptProfile[i * 2 + 1]);
        ALLOW(right->aptProfile[i * 2]);
    }
#undef ALLOW
    for (i = 0; i < sizeof(*after); ++i) {
        REQUIRE(allowed[i] || ((const unsigned char *)before)[i] == ((const unsigned char *)after)[i]);
    }
}

static uint64_t hash_word(uint64_t hash, int32_t value)
{
    unsigned shift;
    for (shift = 0; shift < 32; shift += 8) {
        hash ^= ((uint32_t)value >> shift) & 255;
        hash *= UINT64_C(1099511628211);
    }
    return hash;
}

static uint64_t hash_result(uint64_t hash, const struct ForkCase *value)
{
    const struct RoadTile *left = value->segment.apTiles[0], *right = value->segment.apTiles[1];
    unsigned i;
    hash = hash_word(hash, value->segment.bHillBandsA);
    hash = hash_word(hash, value->segment.bHillBandsB);
    hash = hash_word(hash, left->anShoulderWidth[1]);
    hash = hash_word(hash, right->anShoulderWidth[0]);
    hash = hash_word(hash, left->anShoulderHeight[1]);
    hash = hash_word(hash, right->anShoulderHeight[0]);
    hash = hash_word(hash, left->anOuterEdge[1]);
    hash = hash_word(hash, right->anOuterEdge[0]);
    for (i = 0; i < 3; ++i) {
        hash = hash_word(hash, left->aptProfile[i * 2 + 1].x);
        hash = hash_word(hash, left->aptProfile[i * 2 + 1].y);
        hash = hash_word(hash, right->aptProfile[i * 2].x);
        hash = hash_word(hash, right->aptProfile[i * 2].y);
    }
    return hash;
}

static void compare_reference(struct Fixture *fixture, const struct ForkCase *before, DWORD forward)
{
    struct ForkCase expected = *before;
    unsigned side;
    for (side = 0; side < 2; ++side) {
        size_t offset = (unsigned char *)before->segment.apTiles[side] - (unsigned char *)&fixture->actual;
        expected.segment.apTiles[side] = (struct RoadTile *)((unsigned char *)&expected + offset);
    }
    ReconcileForkProfiles(&expected.segment, forward);
    for (side = 0; side < 2; ++side) expected.segment.apTiles[side] = before->segment.apTiles[side];
    if (memcmp(&fixture->actual, &expected, sizeof(expected))) {
        const unsigned char *actual_bytes = (const unsigned char *)&fixture->actual;
        const unsigned char *expected_bytes = (const unsigned char *)&expected;
        size_t i;
        for (i = 0; i < sizeof(expected); ++i) {
            if (actual_bytes[i] != expected_bytes[i])
                fprintf(stderr, "offset %zu: native=%02x reference=%02x\n", i, actual_bytes[i], expected_bytes[i]);
        }
        REQUIRE(0 && "fork profile differs from retained implementation");
    }
}

int main(void)
{
    struct Fixture *fixture;
    uint64_t hash = UINT64_C(14695981039346656037);
#if defined(__x86_64__)
    unsigned attempt;
    fixture = NULL;
    for (attempt = 0; attempt < 16 && !fixture; ++attempt) {
        uintptr_t address = (uintptr_t)UINT64_C(0x1234000000) + ((uintptr_t)attempt << 24);
        fixture = VirtualAlloc((void *)address, sizeof(*fixture), MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    }
    REQUIRE(fixture && (uintptr_t)fixture > UINT32_MAX);
#else
    fixture = calloc(1, sizeof(*fixture));
    REQUIRE(fixture);
#endif
    fixture->road.apLink[0] = &fixture->next;
    fixture->road.apLink[1] = &fixture->previous;
    fixture->next.pSnapshot = &fixture->next_snapshot;
    fixture->previous.pSnapshot = &fixture->previous_snapshot;
    for (sample = 0; sample < SAMPLE_COUNT; ++sample) {
        struct ForkCase before;
        DWORD forward;
        setup_case(fixture);
        before = fixture->actual;
        forward = random_word();
        rr95_reconcile_fork_profiles(&fixture->actual.segment, forward);
        check_unchanged(&before, &fixture->actual);
        compare_reference(fixture, &before, forward);
        hash = hash_result(hash, &fixture->actual);
    }
    /* Recorded from the retained i686 routine after byte-for-byte comparison
     * with the native routine for every case, including external and aliased tiles. */
    REQUIRE(hash == UINT64_C(0x5a95a70245613a50));
    printf("%u fork cases: checksum %016" PRIx64 ", %zu-bit pointers.\n", SAMPLE_COUNT, hash, sizeof(void *) * 8);
#if defined(__x86_64__)
    REQUIRE(VirtualFree(fixture, 0, MEM_RELEASE));
#else
    free(fixture);
#endif
    return 0;
}
