#ifndef RR95_COMPAT_GDI_FONTS_H
#define RR95_COMPAT_GDI_FONTS_H

#include "gdi_internal.h"

/* The baked font file: "RR95GDIF", version, count, then one record per realized font. Glyph cells are
 * run-length coded bytes, value in the high nibble and run length minus one in the low nibble. The overhang
 * table holds, per character, how far an opaque background reaches left of the pen and right of the
 * advance, as two signed bytes. */
enum {
    GDI_BAKED_VERSION = 2,
    GDI_BAKED_HEADER = 16,
    GDI_RECORD_KEY = 72,
    GDI_RECORD_FACE = 72,
    GDI_RECORD_TM = 104,
    GDI_RECORD_LOGICAL_TM = 160,
    GDI_RECORD_ADVANCE = 216,
    GDI_RECORD_EXTENT = 728,
    GDI_RECORD_GLYPHS = 1240,
    GDI_RECORD_KERNING = 5336,
    GDI_RECORD_OVERHANG = 5344,
    GDI_RECORD_DATA = 5856,
    GDI_TM_BYTES = 56
};

/* RR95XZ01 wraps the original file with its little-endian length and one XZ stream.
 * On success a compressed input buffer is freed and replaced by the decoded bytes. */
bool gdi_unpack_fonts(uint8_t **data, size_t *size);
void gdi_write_key(uint8_t *out, const GdiFontKey *key);
bool gdi_read_key(const uint8_t *in, GdiFontKey *key);
void gdi_write_metrics(uint8_t *out, const RRGdiTextMetrics *tm);
void gdi_read_metrics(const uint8_t *in, RRGdiTextMetrics *tm);
size_t gdi_encode_cells(const uint8_t *cells, size_t count, uint8_t *out);
bool gdi_decode_cells(const uint8_t *in, size_t size, uint8_t *cells, size_t count);
bool gdi_game_face(const char *face);
bool gdi_same_key(const GdiFontKey *a, const GdiFontKey *b);
/* One line of text, also read back by the bake tool. */
void gdi_format_key(const GdiFontKey *key, char *out, size_t size);
bool gdi_parse_key(const char *line, GdiFontKey *key);

#endif
