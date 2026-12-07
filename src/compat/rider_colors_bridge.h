#ifndef RR95_RIDER_COLORS_BRIDGE_H
#define RR95_RIDER_COLORS_BRIDGE_H

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif
void rr95_rider_colors_race_begin(void);
void rr95_rider_colors_race_end(void);
bool rr95_rider_colors_for_career(void);
void rr95_rider_colors_save_as(bool from_career, void (*save_game)(void));
void rr95_rider_colors_saved(const char *path);
void rr95_rider_colors_loaded(const char *path);
#ifdef __cplusplus
}
#endif
#endif
