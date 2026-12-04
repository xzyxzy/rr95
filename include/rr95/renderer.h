#ifndef RR95_RENDERER_H
#define RR95_RENDERER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "rr95/platform.h"
#include "rr95/status.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct RRRenderer RRRenderer;
typedef struct RRSurface RRSurface;
typedef struct RRPalette RRPalette;

typedef enum RRPixelFormat {
    RR_PIXEL_INDEX8 = 0,
    RR_PIXEL_RGB555,
    RR_PIXEL_RGB565,
    RR_PIXEL_XRGB8888,
    RR_PIXEL_ARGB8888
} RRPixelFormat;

typedef struct RRPixelFormatInfo {
    RRPixelFormat format;
    uint32_t bits_per_pixel;
    uint32_t red_mask, green_mask, blue_mask, alpha_mask;
} RRPixelFormatInfo;

typedef struct RRColor {
    uint8_t red, green, blue, alpha;
} RRColor;

typedef struct RRRect {
    int32_t x, y;
    uint32_t width, height;
} RRRect;

typedef struct RRRenderMode {
    uint32_t width, height;
    RRPixelFormat format;
} RRRenderMode;

typedef struct RRSurfaceDesc {
    uint32_t width, height;
    RRPixelFormat format;
} RRSurfaceDesc;

typedef enum RRMapAccess {
    RR_MAP_READ = 1,
    RR_MAP_WRITE = 2,
    RR_MAP_READ_WRITE = 3
} RRMapAccess;

typedef struct RRSurfaceMap {
    void *pixels;              /* Logical row zero, even for negative pitch. */
    int32_t pitch_bytes;
    uint32_t width, height;
    RRPixelFormatInfo format;
    void *storage_begin;       /* Lowest allocation address. */
    size_t storage_bytes;
} RRSurfaceMap;

typedef enum RRBlitFlag {
    RR_BLIT_NONE = 0,
    RR_BLIT_SOURCE_COLOR_KEY = 1
} RRBlitFlag;

typedef enum RRMenuBackdrop {
    RR_MENU_BACKDROP_UNKNOWN,
    RR_MENU_BACKDROP_ORIGINAL,
    RR_MENU_BACKDROP_DIMMED,
    RR_MENU_BACKDROP_FILLED /* Keep the game's color, including explicit black clears. */
} RRMenuBackdrop;

typedef enum RRMenuAnchor {
    RR_MENU_LEFT,
    RR_MENU_CENTER,
    RR_MENU_RIGHT,
    RR_MENU_SPAN,
    RR_MENU_GRID
} RRMenuAnchor;

typedef struct RRMenuRegion {
    RRRect source;
    RRMenuAnchor anchor;
    bool hit_test;
} RRMenuRegion;

enum { RR_MENU_REGION_LIMIT = 64 };

typedef struct RRRaceSkyArt {
    uint32_t width, height;
    const uint32_t *argb;
} RRRaceSkyArt;

typedef struct RRRaceSkyCloud {
    float x, y, width, height;
    uint32_t art;
    bool flip;
} RRRaceSkyCloud;

enum { RR_SKY_GRADIENT_STOPS = 9 };

/*
 * Pixels of index are drawn from stops[0] at row 0 to the last stop at row rows, evenly spaced and
 * blended between, and the last stop below that. Every stop is scaled by the live index color over
 * reference, so palette fades apply. rows 0 leaves the sky flat.
 */
typedef struct RRRaceSkyGradient {
    uint32_t rows;
    uint8_t index;
    RRColor stops[RR_SKY_GRADIENT_STOPS];
    RRColor reference;
} RRRaceSkyGradient;

/*
 * A race sky drawn in full color under the frame. Band pixels of the frame that still hold the index
 * the sky pass wrote (written) show the layer: the horizon, where frame column x + c shows horizon
 * column (c - pan) mod horizon_width, and its rows from open[column] down cover the clouds (no open:
 * no clouds). Cloud rectangles are in frame pixels, art is straight-alpha ARGB scaled by art_tint.
 * A frame shown from its full-color twin picks the sky pixels by the twin's tag instead; by_tag says
 * written was not kept, so the sky is shown only from a twin. crisp samples the horizon and cloud art
 * at the nearest pixel instead of blending neighbors.
 */
typedef struct RRRaceSky {
    int32_t x, y;
    uint32_t width, rows;
    const uint8_t *written;
    uint32_t written_pitch;
    const uint8_t *horizon;
    const uint16_t *open;
    uint32_t horizon_width, horizon_height;
    uint64_t horizon_generation;
    int32_t pan;
    const RRRaceSkyArt *art;
    uint32_t art_count;
    uint64_t art_generation;
    RRColor art_tint;
    const RRRaceSkyCloud *clouds;
    uint32_t cloud_count;
    RRRaceSkyGradient gradient;
    bool by_tag;
    bool crisp;
} RRRaceSky;

enum { RR_RACE_HAZE_STEPS = 22, RR_RACE_HAZE_ONE = 1024, RR_RACE_HAZE_OFFSET_ONE = 16 };

/*
 * Distance haze blended in full color after the palette. Frame pixel (x, y) with y in [top, bottom),
 * whose step[y * width + x] is nonzero and whose index still equals written[y * width + x], becomes
 * live * scale[step - 1] / RR_RACE_HAZE_ONE + offset[step - 1] / RR_RACE_HAZE_OFFSET_ONE per channel,
 * with the offset scaled by how far the live entry has faded from reference, so palette fades apply.
 */
typedef struct RRRaceHaze {
    uint32_t width, rows, top, bottom;
    const uint8_t *step;
    const uint8_t *written;
    /*
     * For a frame shown from its full-color twin, optional: the pixel's color fades from level low
     * (0: its own color) at fraction 0 to level step at fraction 255, so the haze grows smoothly
     * with distance instead of in steps. NULL keeps every pixel at its step.
     */
    const uint8_t *low;
    const uint8_t *fraction;
    const RRColor *reference;
    uint16_t scale[RR_RACE_HAZE_STEPS];
    int16_t offset[RR_RACE_HAZE_STEPS];
} RRRaceHaze;

/*
 * Widescreen presentation, set before each present. With widescreen off and no art, frames are
 * letterboxed. A menu frame is surrounded by a blurred copy of itself, or drawn over the
 * art: pixels equal to art_original show the art, pixels equal to art_dimmed show it dimmed, and
 * everything else is the game's own drawing. Optional art_backdrop (640x480 bytes, RRMenuBackdrop)
 * disambiguates identical background colors using the actual restore blits. The surfaces and mask
 * are borrowed until the next present. A text layer (premultiplied ARGB, text_width x text_height)
 * is copied when its generation changes. Output-resolution text is drawn 1:1; text_native instead
 * scales a transparent native-resolution layer with the frame's nearest-pixel transform. Race
 * layers share this path so full-color prompts do not pass through the game's indexed palette. Optional
 * menu_regions and menu_owners describe the stock-coordinate panels and their horizontal anchors;
 * menu_width widens the presentation canvas without changing the game surfaces or font scale.
 * Interactive HQ menus use a centered canvas no wider than 16:9; backdrop dimming covers the output.
 * Without art_path, art_pixels (640x480 XRGB8888, copied when art_generation changes) is the original
 * picture in full color, shown the same way under a frame laid out exactly as it is without art.
 * A race frame_path names a picture with a dark window; only frame_view (mode coordinates) of the
 * race frame is drawn, over that picture scaled so its window lines up with the view.
 */
/* A premultiplied ARGB picture drawn 1:1 over the race, x and y output pixels from the top left of the game
 * picture, copied when generation changes; dirty is as for the HUD picture below. */
typedef struct RRHudLayer {
    const uint32_t *pixels;
    uint32_t width, height;
    int32_t x, y;
    uint64_t generation;
    RRRect dirty;
} RRHudLayer;

typedef struct RRPresentation {
    bool widescreen;
    bool menu;
    bool menu_centered; /* Keep the intro/credits text block centered over wide art. */
    const char *art_path;
    RRSurface *art_original;
    RRSurface *art_dimmed;
    const uint8_t *art_backdrop;
    const uint32_t *art_pixels;
    uint64_t art_generation;
    /* Per-pixel region ids (0 means the base backdrop), borrowing the same 640x480 lifetime. */
    const uint8_t *menu_owners;
    const RRMenuRegion *menu_regions;
    uint32_t menu_region_count;
    bool menu_base_dimmed;
    uint32_t menu_width; /* Presentation-space width at 480 rows; 0 keeps the stock layout. */
    const uint32_t *text_pixels;
    uint32_t text_width, text_height;
    uint64_t text_generation;
    bool text_native;
    const RRRaceSky *race_sky;
    const RRRaceHaze *race_haze;
    bool smooth;
    const char *frame_path;
    RRRect frame_view;
    /* A small race picture (premultiplied ARGB, hud_width x hud_height) drawn 1:1 over everything else, hud_x and
     * hud_y output pixels from the top left of the game picture, copied when hud_generation changes. */
    const uint32_t *hud_pixels;
    uint32_t hud_width, hud_height;
    int32_t hud_x, hud_y;
    uint64_t hud_generation;
    /* Changed pixels since hud_generation - 1, in texture coordinates. Empty means the whole picture. */
    RRRect hud_dirty;
    /* Drawn beneath the HUD picture. */
    RRHudLayer under_hud;
} RRPresentation;

/* Per-channel curves from a twin's reference colors to the live palette's colors. */
typedef struct RRTwinTone {
    uint8_t red[256], green[256], blue[256];
    bool identity;
} RRTwinTone;

/*
 * A 32-bit twin of an indexed frame: 0xTTRRGGBB per pixel, reference colors with a layer tag in
 * the top byte, shown through tone. pitch counts pixels. With check, the indexed frame is also
 * converted with its palette and every pixel is compared into the RRTwinCheck passed to present;
 * see-through shadow pixels are compared with the 3DO blend of reference[] of the index recorded
 * under them in side (same pitch), when side is given; true-color rider pixels with true_colors[] of
 * the frame index recorded in side.
 */
typedef struct RRTwinFrame {
    const uint32_t *pixels;
    int32_t pitch;
    uint32_t width, height;
    const RRTwinTone *tone;
    bool check;
    const uint32_t *side;
    const uint32_t *reference;
    const uint32_t *true_colors;
} RRTwinFrame;

enum { RR_TWIN_TAG_LIMIT = 16 };

typedef struct RRTwinCheck {
    uint64_t pixels, mismatched, shaded, painted;
    uint32_t first_x, first_y, first_shown, first_expected;
    uint8_t first_tag;
    uint64_t by_tag[RR_TWIN_TAG_LIMIT];
    /*
     * The full-color sky, where the frame check composes it: frames, band pixels the tag calls sky,
     * band pixels it changed outside them (should be 0), and pixels the old palette-index rule would
     * have shown as sky (gained: the tag says sky, the index rule kept 8-bit; lost: the reverse).
     * Cloud pixels the sky drew crisp, and those of them blended at partial cover (should be 0).
     */
    uint64_t sky_frames, sky_pixels, sky_outside, sky_gained, sky_lost;
    uint64_t cloud_pixels, cloud_blended;
    /*
     * The smooth haze, where the frame check composes it: hazed pixels, how many of them differ
     * from the 8-bit picture's haze, and how many differ from the 8-bit haze colors of their two
     * levels blended at their fraction (should be 0; also counted in mismatched).
     */
    uint64_t haze_pixels, haze_smoothed, haze_mismatched;
} RRTwinCheck;

/*
 * Palette entries and packed pixel formats have explicit channel definitions.
 * RGB555/RGB565 and ARGB/XRGB8888 use their named integer bit layouts.
 * A map borrows pixels until unmap; no presentation or blit of a mapped surface.
 * Rectangles use exclusive right/bottom edges. Blits clip and handle overlap;
 * NULL rectangles mean the full surface. Unsupported operations return errors.
 * Attached-buffer/Flip semantics are implemented by the compatibility layer.
 * Palette attachment is shared; updates affect every attached surface.
 * Presentation borrows only for the call and never retains mapped pixel pointers.
 * The overlay is an XRGB8888 picture drawn over every presented frame, scaled
 * to fill dst in mode coordinates, until it is replaced or cleared with NULL.
 * Its pixels are copied; the next present shows the change.
 */
typedef struct RRRendererApi {
    RRStatus (*initialize)(RRWindow *, const RRRenderMode *, RRRenderer **out);
    void (*shutdown)(RRRenderer *);
    const char *(*last_error)(const RRRenderer *);
    RRStatus (*set_mode)(RRRenderer *, const RRRenderMode *);
    RRStatus (*format_info)(RRRenderer *, RRPixelFormat, RRPixelFormatInfo *out);
    RRStatus (*surface_create)(RRRenderer *, const RRSurfaceDesc *, RRSurface **out);
    RRStatus (*surface_destroy)(RRSurface *);
    RRStatus (*surface_query)(const RRSurface *, RRSurfaceDesc *out);
    RRStatus (*surface_map)(RRSurface *, RRMapAccess, RRSurfaceMap *out);
    RRStatus (*surface_unmap)(RRSurface *);
    RRStatus (*surface_fill)(RRSurface *, const RRRect *, uint32_t packed_pixel);
    RRStatus (*surface_blit)(RRSurface *dst, const RRRect *dst_rect,
                            RRSurface *src, const RRRect *src_rect, uint32_t flags);
    RRStatus (*surface_set_color_key)(RRSurface *, bool enabled, uint32_t pixel);
    RRStatus (*palette_create)(RRRenderer *, const RRColor entries[256],
                               RRPalette **out);
    RRStatus (*palette_destroy)(RRPalette *);
    RRStatus (*palette_set_entries)(RRPalette *, uint32_t first, uint32_t count,
                                    const RRColor *entries);
    RRStatus (*palette_get_entries)(const RRPalette *, uint32_t first,
                                    uint32_t count, RRColor *out);
    RRStatus (*surface_attach_palette)(RRSurface *, RRPalette *);
    RRStatus (*present)(RRRenderer *, RRSurface *frame);
    RRStatus (*window_to_logical)(RRRenderer *, float x, float y,
                                  float *logical_x, float *logical_y);
    RRStatus (*overlay_set)(RRRenderer *, const uint32_t *xrgb, uint32_t width,
                            uint32_t height, const RRRect *dst);
    /* Whole-number enlargement, with aspect-fit fallback when even 1x cannot fit. */
    RRStatus (*set_integer_scaling)(RRRenderer *, bool enabled);
    /* Filtering applies only to the video overlay, never the game picture. */
    RRStatus (*overlay_set_smooth)(RRRenderer *, bool enabled);
    /* With fill on, the overlay ignores its destination and is fitted to the whole output, so a
     * video uses the window's shape rather than the game picture's. */
    RRStatus (*overlay_set_fill)(RRRenderer *, bool enabled);
    RRStatus (*set_presentation)(RRRenderer *, const RRPresentation *);
    /* Output size in pixels; 0x0 when unknown. */
    RRStatus (*output_size)(RRRenderer *, uint32_t *width, uint32_t *height);
    /* Where the current mode's picture would be drawn with this presentation, in output pixels. */
    RRStatus (*menu_rect)(RRRenderer *, const RRPresentation *, RRRect *out);
    /* Optional: retain a captured menu control's transform even outside its hit rectangle. */
    RRStatus (*window_to_control)(RRRenderer *, const RRRect *control, float x, float y,
                                 float *logical_x, float *logical_y);
    /* Anchor an overlay to the centered 4:3 menu artwork footprint, not the wide UI canvas. */
    RRStatus (*overlay_set_menu)(RRRenderer *, bool enabled);
    /* Keep the copied overlay until the next nonblack game frame replaces it. */
    RRStatus (*overlay_hold)(RRRenderer *);
    RRStatus (*window_to_output)(RRRenderer *, float x, float y, float *output_x, float *output_y);
    /* A premultiplied ARGB card drawn over everything at dst in output pixels, faded to opacity. NULL hides it.
     * The pixels are copied when generation changes. It is not drawn while a filling video plays. */
    RRStatus (*toast_set)(RRRenderer *, const uint32_t *argb, uint32_t width, uint32_t height, uint64_t generation,
                          const RRRect *dst, uint8_t opacity);
    /* The game picture's rectangle in output pixels at the last present; zero size before the first. */
    RRStatus (*picture_rect)(RRRenderer *, RRRect *out);
    /* Optional: present an indexed frame from its twin; check may be NULL unless twin->check. */
    RRStatus (*present_twin)(RRRenderer *, RRSurface *frame, const RRTwinFrame *twin, RRTwinCheck *check);
    /* Optional: wait for the display refresh before showing each frame. */
    RRStatus (*set_vsync)(RRRenderer *, bool enabled);
} RRRendererApi;

#ifdef __cplusplus
}
#endif

#endif
