#ifndef RR95_WIDE_LAYOUT_H
#define RR95_WIDE_LAYOUT_H

#include <stdbool.h>
#include <stdint.h>
#include <rr95/renderer.h>

typedef struct RRLayoutRect {
    int32_t x, y;
    int32_t width, height;
} RRLayoutRect;

enum { RR_WIDE_RACE_MAX_WIDTH = 2048 };

/* Width of a Hor+ race picture whose height stays base_height: the window's shape at that height,
 * a multiple of 8 from base_width to max_width. With integer scaling, when the largest whole-number
 * enlargement by height fills at least 7/8 of the window's height, it is the widest picture that
 * enlargement still fits across the window; otherwise it is the window's shape rounded down. */
uint32_t rr_wide_race_width(uint32_t output_width, uint32_t output_height, bool integer_scaling,
                            uint32_t base_width, uint32_t base_height, uint32_t max_width);

/* Where a width x height picture lands: the largest whole-number scale that fits, or with
 * integer scaling off or no whole scale fitting, the largest even scale. Centered. */
RRLayoutRect rr_wide_fit(uint32_t output_width, uint32_t output_height, uint32_t width, uint32_t height,
                         bool integer_scaling);

/* The smallest even scale of width x height that covers the output, centered. */
RRLayoutRect rr_wide_cover(uint32_t output_width, uint32_t output_height, uint32_t width, uint32_t height);

bool rr_wide_covers(const RRLayoutRect *rect, uint32_t output_width, uint32_t output_height);

/* A picture noticeably wider than 4:3 is laid out as a wallpaper; anything else matches the menu. */
bool rr_wide_art_is_wide(uint32_t art_width, uint32_t art_height);

/* The 640x480 menu layer and the picture under it, always at one scale. Without art the menu layer
 * follows the scaling choice. With art both take the largest even scale that fits a 4:3 menu: 4:3 art
 * is the menu layer, and wide art shares its height and top, centered, with the menu layer anchored
 * at the picture's left edge and kept inside the window. */
void rr_wide_menu_layout(uint32_t output_width, uint32_t output_height, bool integer_scaling,
                         uint32_t art_width, uint32_t art_height, RRLayoutRect *menu, RRLayoutRect *art);

enum { RR_WIDE_INSET_WIDTH = 320, RR_WIDE_INSET_HEIGHT = 240, RR_WIDE_INSET_MAX_WIDTH = 640 };

/* The dark window of a frame picture: the near-black run through its center, measured along the
 * middle row and column. False unless that run is at least a tenth as tall as the picture and its
 * shape is from 2% under 4:3 to 2% over 8:3, the widest view the 640x480 inset canvas holds. */
bool rr_wide_frame_window(const uint32_t *xrgb, uint32_t pitch, uint32_t width, uint32_t height,
                          RRLayoutRect *window);

/* A window within 2% of 4:3 keeps the original 320x240 inset view. */
bool rr_wide_frame_classic(const RRLayoutRect *window);

/* Width of the inset view for a frame window at 240 rows: 320 for a classic window, otherwise the
 * window's shape at 240 rows rounded to a multiple of 8, from 320 to 640. */
uint32_t rr_wide_inset_width(const RRLayoutRect *window);

/* Where a width x height frame picture lands so its window is centered on view and exactly as tall.
 * A classic window keeps one scale set by height; a wider one is also stretched across, by at most
 * 2%, so its sides meet the view's sides. */
RRLayoutRect rr_wide_frame_place(const RRLayoutRect *view, uint32_t width, uint32_t height,
                                 const RRLayoutRect *window);

/* Interactive HQ menus widen at the fitted height, capped at a centered 16:9 canvas. */
RRLayoutRect rr_wide_menu_canvas(uint32_t output_width, RRLayoutRect menu);

/* UI geometry changes only horizontal placement; font and vertical scales remain uniform. */
uint32_t rr_wide_menu_width(const RRRect *menu, uint32_t output_width);
RRRect rr_wide_menu_region(const RRMenuRegion *region, uint32_t width);
void rr_wide_menu_inverse(const RRMenuRegion *regions, uint32_t count, uint32_t width,
                           float x, float y, float *logical_x, float *logical_y);

/* Maps an output pixel to the coordinates of a logical_width x logical_height picture drawn at dst. */
void rr_wide_to_logical(const RRLayoutRect *dst, uint32_t logical_width, uint32_t logical_height,
                        float x, float y, float *logical_x, float *logical_y);

#endif
