#ifndef RR95_ANNIVERSARY_VIDEOS_H
#define RR95_ANNIVERSARY_VIDEOS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "rr95/settings.h"
#include "rr95/renderer.h"

enum { RR95_VIDEO_STANDARD, RR95_VIDEO_HI_RES, RR95_VIDEO_UPSCALED, RR95_VIDEO_TYPES };

bool rr95_videos_startup(RRSettings *settings, const char *directory);
void rr95_videos_scan(void);
bool rr95_videos_enabled(void);
/* Choices are 0 for no videos, then each video type + 1. A missing type is unavailable. */
int rr95_videos_choice(void);
bool rr95_videos_available(int choice);
bool rr95_videos_select(int choice);
/* The type that plays when wanted is missing: upscaled, then hi-res, then standard; -1 if none. */
int rr95_videos_fallback(uint32_t wanted, const bool present[RR95_VIDEO_TYPES]);
/* first, then the others in fallback order. Returns the count. */
unsigned rr95_videos_order(uint32_t first, uint32_t order[RR95_VIDEO_TYPES]);
bool rr95_videos_candidate(const char *requested, unsigned index, char *path, size_t size);
bool rr95_videos_warm_path(char *path, size_t size);
void rr95_videos_source(const char *path, uint32_t width, uint32_t height, RRRect *source);
bool rr95_videos_fit(uint32_t width, uint32_t height, RRRect *destination);

#endif
