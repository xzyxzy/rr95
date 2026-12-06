#include "racer_data_native.h"
#include "RECORDS.H"
#include "RACERSPEC.H"
#include <stddef.h>
#include <string.h>

enum { ROSTER_ROWS = 16, STATS_WIRE_BYTES = 0x40, GRADES_WIRE_OFFSET = 0x174,
       NUMBERS_WIRE_OFFSET = 0x184 };
static struct RacerSpec base_specs[RACER_SPEC_COUNT], jittered[JITTERED_SPEC_COUNT];
static struct RiderStats stats[ROSTER_ROWS];

struct RacerSpec *const rr95_racer_specs = base_specs;
struct RacerSpec *const rr95_jittered_specs = jittered;
struct RiderStats *const rr95_rider_stats = stats;

_Static_assert(offsetof(struct RacerSpec, pTarget) == 0x168 &&
               offsetof(struct RacerSpec, nTargetGrade) == 0x180 &&
               offsetof(struct RacerSpec, nUnused184) == 0x198 &&
               offsetof(struct RacerSpec, nSnapSegmentId) == 0x214,
               "native racer spec scalar spans");
_Static_assert(offsetof(struct RiderStats, bUnused04) == 8 &&
               offsetof(struct RiderStats, nHealth) == 0x40 && sizeof(struct RiderStats) == 0x48,
               "native stats scalar span");

static void decode_spec(struct RacerSpec *spec, const BYTE *wire)
{
    /* The template is a 32-bit data image. Copy only scalar ranges; its
     * four pointer fields and native padding start out zero. */
    memset(spec, 0, sizeof(*spec));
    memcpy(spec, wire, offsetof(struct RacerSpec, pTarget));
    memcpy(&spec->nTargetGrade, wire + GRADES_WIRE_OFFSET, 3 * sizeof(int));
    memcpy(&spec->nUnused184, wire + NUMBERS_WIRE_OFFSET, RACER_SPEC_BYTES - NUMBERS_WIRE_OFFSET);
}

void rr95_initialize_racer_data(const BYTE *spec_wire, const BYTE *stats_wire, int (*random)(void))
{
    for (int i = 0; i < RACER_SPEC_COUNT; ++i)
        decode_spec(&base_specs[i], spec_wire + i * RACER_SPEC_BYTES);
    for (int i = 0; i < JITTERED_SPEC_COUNT; ++i) {
        jittered[i] = base_specs[0];
        for (int level = 0; level < LEVEL_COUNT; ++level)
            jittered[i].anMaxSpeedByLevel[level] += random() % 13 - 6;
    }
    for (int i = 0; i < ROSTER_ROWS; ++i) {
        stats[i] = (struct RiderStats){0};
        memcpy(&stats[i].bUnused04, stats_wire + i * STATS_WIRE_BYTES + 4, STATS_WIRE_BYTES - 4);
    }
}

void rr95_save_racer_attitudes(DWORD *destination, unsigned biker)
{
    if (biker >= ATTITUDE_BIKERS) return;
    for (int i = 0; i < RACER_SPEC_COUNT; ++i)
        memcpy(destination + i * ATTITUDE_WORDS, base_specs[i].aanAttitude[biker], ATTITUDE_WORDS * sizeof(DWORD));
}

void rr95_load_racer_attitudes(const DWORD *source, unsigned biker)
{
    if (biker >= ATTITUDE_BIKERS) return;
    for (int i = 0; i < RACER_SPEC_COUNT; ++i)
        memcpy(base_specs[i].aanAttitude[biker], source + i * ATTITUDE_WORDS, ATTITUDE_WORDS * sizeof(DWORD));
}
