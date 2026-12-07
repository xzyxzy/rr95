#ifndef RR_RACERSPEC_H
#define RR_RACERSPEC_H

// A racer spec record, struct RacerSpec (RECORDS.H), is RACER_SPEC_BYTES long. g_abBikeSpecDataTable holds
// RACER_SPEC_COUNT of them, one for each of racers 0 to 8 and the cop's.
enum {
    RACER_SPEC_COUNT = 10,
    RACER_SPEC_BYTES = 0x204,
    RACER_SPEC_DWORDS = RACER_SPEC_BYTES / 4,
    JITTERED_SPEC_COUNT = 6
};

#endif
