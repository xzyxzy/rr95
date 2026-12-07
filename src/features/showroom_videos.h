#ifndef RR95_SHOWROOM_VIDEOS_H
#define RR95_SHOWROOM_VIDEOS_H

#include "rr95/settings.h"
#include "rr95/renderer.h"
#include <stdbool.h>
#include <stddef.h>

enum { RR95_SHOWROOM_ORIGINAL, RR95_SHOWROOM_RESTORED, RR95_SHOWROOM_UPSCALED, RR95_SHOWROOM_TYPES };

bool rr95_showroom_startup(RRSettings *settings, const char *exe_folder, const char *data_directory);
void rr95_showroom_scan(void);
bool rr95_showroom_enabled(void);
int rr95_showroom_choice(void);
bool rr95_showroom_available(int choice);
bool rr95_showroom_select(int choice);
const char *rr95_showroom_bike(const char *requested, const char *data_directory);
bool rr95_showroom_candidate(const char *requested, const char *bike, unsigned index, char *path, size_t size);
bool rr95_showroom_fit(uint32_t width, uint32_t height, RRRect *destination);

#endif
