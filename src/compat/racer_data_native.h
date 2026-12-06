#ifndef RR95_RACER_DATA_NATIVE_H
#define RR95_RACER_DATA_NATIVE_H

#include <windows.h>

struct RacerSpec;
struct RiderStats;

extern struct RacerSpec *const rr95_racer_specs;
extern struct RacerSpec *const rr95_jittered_specs;
extern struct RiderStats *const rr95_rider_stats;

void rr95_initialize_racer_data(const BYTE *spec_wire, const BYTE *stats_wire, int (*random)(void));
void rr95_save_racer_attitudes(DWORD *destination, unsigned biker);
void rr95_load_racer_attitudes(const DWORD *source, unsigned biker);

#endif
