#ifndef RR95_COMPAT_GDI_INTERNAL_H
#define RR95_COMPAT_GDI_INTERNAL_H

#include "gdi_native.h"

enum { GDI_MAGIC = 0x49444752u, GDI_MAX_SAVES = 64 };

struct RRGdiObject {
    uint32_t magic;
    uint8_t kind;
    bool stock, doomed;
    uint32_t uses;
};

typedef struct GdiRects {
    int count, capacity;
    RRGdiRect *rects;
    RRGdiRect box;
} GdiRects;

typedef struct GdiBitmap {
    RRGdiObject base;
    int32_t width, height, stride;
    uint16_t bpp;
    bool top_down, owns;
    uint8_t *bits;
    uint32_t masks[3];
    uint8_t colors[256][4];
    uint32_t color_count;
} GdiBitmap;

typedef struct GdiFont {
    RRGdiObject base;
    RRGdiLogFont log;
} GdiFont;

typedef struct GdiBrush {
    RRGdiObject base;
    bool hollow;
    uint32_t color;
} GdiBrush;

typedef struct GdiPen {
    RRGdiObject base;
    int style, width;
    uint32_t color;
} GdiPen;

typedef struct GdiRegion {
    RRGdiObject base;
    GdiRects area;
} GdiRegion;

typedef struct GdiState {
    GdiBitmap *bitmap;
    GdiFont *font;
    GdiBrush *brush;
    GdiPen *pen;
    uint32_t text_color, bk_color, text_align;
    int bk_mode, map_mode;
    RRGdiPoint window_org, window_ext, viewport_org, viewport_ext;
    GdiRects clip;
    bool clipped;
    RRGdiPoint position;
} GdiState;

typedef struct GdiDC {
    RRGdiObject base;
    GdiState state;
    GdiState saved[GDI_MAX_SAVES];
    int saved_count;
} GdiDC;

/* Glyph quality classes. GDI draws text aliased on 8-bit targets and antialiased with the 4-bit gray
 * levels on deeper ones. The system class is a default-quality font on a 16- or 32-bit target, which
 * Windows draws with ClearType: its metrics are Windows' own, its glyphs the gray ones. */
enum { GDI_MONO = 0, GDI_GRAY = 1, GDI_SYSTEM = 2 };

typedef struct GdiGlyph {
    int16_t left, top;
    uint16_t width, height;
    const uint8_t *levels;
} GdiGlyph;

typedef struct GdiRealFont GdiRealFont;

typedef struct GdiFontKey {
    RRGdiLogFont log;
    uint8_t quality_class;
    int32_t scale_num, scale_den;
} GdiFontKey;

const GdiRealFont *gdi_realize(const GdiFontKey *key);
const RRGdiTextMetrics *gdi_font_metrics(const GdiRealFont *font);
const RRGdiTextMetrics *gdi_font_logical_metrics(const GdiRealFont *font);
int gdi_font_advance(const GdiRealFont *font, uint8_t ch);
int gdi_font_extent(const GdiRealFont *font, uint8_t ch);
int gdi_font_kerning(const GdiRealFont *font, uint8_t left, uint8_t right);
const GdiGlyph *gdi_font_glyph(const GdiRealFont *font, uint8_t ch);
void gdi_font_overhang(const GdiRealFont *font, uint8_t ch, int *left, int *right);
bool gdi_font_gray(const GdiRealFont *font);
void gdi_log(const char *format, ...);

GdiDC *gdi_dc(const void *handle);
const GdiRealFont *gdi_dc_font(GdiDC *dc);
void gdi_key_for(const GdiDC *dc, GdiFontKey *key);
int32_t gdi_scale_x(const GdiState *state, int32_t value);
int32_t gdi_scale_y(const GdiState *state, int32_t value);
int32_t gdi_unscale_x(const GdiState *state, int32_t value);
RRGdiPoint gdi_to_device(const GdiState *state, int32_t x, int32_t y);
RRGdiRect gdi_rect_to_device(const GdiState *state, const RRGdiRect *rect);
bool gdi_mapped(const GdiState *state);
uint32_t gdi_device_color(const GdiBitmap *bitmap, uint32_t color);
void gdi_fill_device(GdiDC *dc, RRGdiRect area, uint32_t color, const RRGdiRect *limit);
void gdi_put_coverage(GdiDC *dc, const RRGdiRect *area, const uint8_t *levels, int stride, bool gray,
                      uint32_t color, const RRGdiRect *limit);

void gdi_rects_free(GdiRects *rects);
bool gdi_rects_set(GdiRects *rects, const RRGdiRect *rect);
bool gdi_rects_copy(GdiRects *out, const GdiRects *in);
bool gdi_rects_combine(GdiRects *out, const GdiRects *a, const GdiRects *b, int mode);

#endif
