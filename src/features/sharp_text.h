#ifndef RR95_SHARP_TEXT_H
#define RR95_SHARP_TEXT_H

#include <stdbool.h>
#include <stdint.h>
#include <rr95/renderer.h>
#include <rr95/settings.h>

typedef void (*RRMenuGlyphPainter)(void *dc, const RRRect *rect, uint32_t glyph);
void rr95_sharp_text_glyph(void *dc, const RRRect *rect, uint32_t glyph, uint32_t color, RRMenuGlyphPainter painter);
/* Images are tightly packed, straight-alpha ARGB8888; the recorder owns a cached copy. */
void rr95_sharp_text_image(void *dc, const RRRect *rect, const uint32_t *pixels, uint32_t width, uint32_t height);
void rr95_sharp_text_shutdown(void);

bool rr95_sharp_text_startup(RRSettings *settings);
bool rr95_sharp_text_enabled(void);
bool rr95_sharp_text_select(bool value);
/* Captured text can be output-resolution, or native-resolution when only HQ art is enabled. */
bool rr95_sharp_text_wanted(void);
bool rr95_sharp_text_layer(uint32_t width, uint32_t height, RRPresentation *presentation);

#endif
