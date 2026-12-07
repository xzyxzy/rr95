#ifndef RR95_FULL_COLOR_PICTURES_H
#define RR95_FULL_COLOR_PICTURES_H

#include <stdbool.h>
#include <stdint.h>
#include <rr95/settings.h>

bool rr95_full_color_pictures_startup(RRSettings *settings);
bool rr95_full_color_pictures_enabled(void);
bool rr95_full_color_picture_decode(const char *path, uint32_t *frame);
const uint32_t *rr95_full_color_picture(const char *name, uint64_t *generation);

#endif
