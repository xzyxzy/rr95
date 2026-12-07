#ifndef RR95_RENDERER_TWIN_H
#define RR95_RENDERER_TWIN_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rr95/renderer.h"
#include "twin_target.h"

/* Reference colors as 0x00RRGGBB from a 1024-byte PALETTEENTRY array. */
void rr_twin_lut_from_entries(const uint8_t entries[1024], uint32_t lut[256]);

/*
 * Per-channel curves that turn reference colors into live ones. Every race palette is a function
 * of the full-bright palette per channel (dims, fades and black), so one table per channel gives
 * each twin color exactly the live color of its index. Channel values no palette color uses (the
 * see-through shadows make them) are interpolated between their neighbors, from 0 to 0 below the
 * lowest and in proportion above the highest. Returns false when the live palette is not such a
 * function of the reference; the 8-bit picture must then be shown as before.
 */
bool rr_twin_tone_build(const uint32_t reference[256], const RRColor live[256], RRTwinTone *out);

void rr_twin_convert_row(const uint32_t *twin, uint32_t width, const RRTwinTone *tone, uint32_t *out);

/* Rewrites twin pixels whose color is not lut[index] of their 8-bit pixel, with tag. */
uint64_t rr_twin_sync_rect(const uint8_t *pixels, int32_t pitch, uint32_t *twin, int32_t twin_pitch,
                           const uint32_t lut[256], uint32_t x, uint32_t y, uint32_t width, uint32_t height,
                           uint8_t tag);

/*
 * Where the twin holds a see-through shadow, replaces the expected color converted from 8-bit with
 * tone(shade^depth(reference[under])), the color the 3DO rule gives for the index recorded under it,
 * as long as the 8-bit pixel is still the one the shadow table left. Counts them into check->shaded.
 * A true-color rider pixel, and a shadow over one, starts from true_colors[frame index] instead, as long
 * as the 8-bit pixel is still the one its paint row gave; those count into check->painted.
 */
void rr_twin_expect_shades(const uint8_t *indexed, const uint32_t *twin, const uint32_t *side,
                           const uint32_t reference[256], const uint32_t *true_colors, const RRTwinTone *tone,
                           uint32_t width, uint32_t *expected, RRTwinCheck *check);

/* Compares a twin row shown through tone with the same row converted from 8-bit, into check. */
void rr_twin_compare_row(const uint32_t *shown, const uint32_t *expected, const uint32_t *twin,
                         uint32_t width, uint32_t y, RRTwinCheck *check);

/*
 * For code that writes the locked race picture directly: before holds the rectangle's 8-bit pixels as
 * they were (width per row); every pixel that changed since gets the color of its new index, with tag.
 */
void rr_twin_note_rect(const uint8_t *before, const uint8_t *pixels, int32_t pitch, uint32_t x, uint32_t y,
                       uint32_t width, uint32_t height, uint8_t tag);

const char *rr_twin_tag_name(uint8_t tag);

#endif
