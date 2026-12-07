#ifndef RR95_WINDOW_PLACE_H
#define RR95_WINDOW_PLACE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct RRPlaceRect {
    int32_t x, y;
    int32_t width, height;
} RRPlaceRect;

enum { RR_PLACE_GRAB_WIDTH = 120, RR_PLACE_GRAB_HEIGHT = 8 };

/* A client rectangle's title bar can be grabbed when at least RR_PLACE_GRAB_WIDTH pixels of it (or its
 * whole width, if narrower) and RR_PLACE_GRAB_HEIGHT rows lie inside one monitor's work area. */
bool rr_place_title_reachable(const RRPlaceRect *client, int32_t title_height, const RRPlaceRect *areas,
                              size_t count);

/* The client rectangle to open at: the saved one when its title bar can be grabbed, otherwise the same
 * size (shrunk to fit if needed) centered on the primary work area with the frame fully visible. */
RRPlaceRect rr_place_window(const RRPlaceRect *saved, int32_t title_height, int32_t border,
                            const RRPlaceRect *areas, size_t count, size_t primary);

/* Center a fresh window using the largest shared 640x480 multiple that fits its preferred size and
 * the work area. When even 1x cannot fit, retain the usual shrink-to-fit fallback. */
RRPlaceRect rr_place_default_window(const RRPlaceRect *preferred, int32_t title_height, int32_t border,
                                    const RRPlaceRect *area);

#endif
