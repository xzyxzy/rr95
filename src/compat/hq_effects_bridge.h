#ifndef RR95_HQ_EFFECTS_BRIDGE_H
#define RR95_HQ_EFFECTS_BRIDGE_H

#include <windows.h>

struct SoundEffect;
struct SoundEffect *__fastcall rr95_hq_effects_load(const char *original);
int rr95_hq_effects_frequency(const struct SoundEffect *track, int frequency);

#endif
