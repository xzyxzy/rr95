#ifndef RR95_COMPAT_GDI_TRUETYPE_H
#define RR95_COMPAT_GDI_TRUETYPE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct TtFont {
    const uint8_t *data;
    size_t size;
    uint32_t glyf, glyf_size, loca, loca_size, hmtx, hmtx_size, cmap_table, hdmx, hdmx_size, kern_pairs;
    uint16_t kern_count;
    bool positioning;
    uint16_t units_per_em, num_glyphs, num_hmetrics, weight_class, advance_max;
    int16_t loca_format, hhea_ascender, hhea_descender, hhea_line_gap, x_avg_char_width;
    uint16_t win_ascent, win_descent;
    bool symbol, italic;
    char family[64], subfamily[32];
} TtFont;

typedef struct TtEdge {
    float x0, y0, x1, y1;
} TtEdge;

typedef struct TtOutline {
    TtEdge *edges;
    int count, capacity;
} TtOutline;

bool tt_open(TtFont *font, const uint8_t *data, size_t size);
uint16_t tt_glyph(const TtFont *font, uint8_t ansi);
int tt_advance(const TtFont *font, uint16_t glyph);
/* Pair adjustment in font units from the kerning table, 0 when there is none. */
int tt_kerning(const TtFont *font, uint16_t left, uint16_t right);
/* Advance in pixels from the device metrics table, or -1 when the font has none for this size. */
bool tt_has_device_advances(const TtFont *font, int ppem);
int tt_device_advance(const TtFont *font, uint16_t glyph, int ppem);
/* Appends the glyph's edges in pixels, y down, origin on the baseline. */
bool tt_outline(const TtFont *font, uint16_t glyph, double scale_x, double scale_y, double skew, TtOutline *out);
void tt_outline_free(TtOutline *outline);
/* Rasterizes edges offset by (dx, dy) into width x height cells: 0/1 when samples is 1, else the count of
 * covered samples out of samples x samples. */
void tt_rasterize(const TtOutline *outline, double dx, double dy, int width, int height, int samples,
                  uint8_t *cells);

#endif
