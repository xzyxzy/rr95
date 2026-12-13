#ifndef RR95_COMPAT_GDI_SYMBOLS_H
#define RR95_COMPAT_GDI_SYMBOLS_H

#include <stdbool.h>
#include <stdint.h>

#include "gdi_truetype.h"

typedef struct GdiSymbolSize {
    int ascent, descent, ave_char_width, max_char_width;
    int advance[6];
} GdiSymbolSize;

/* The character size Windows uses for a Wingdings request, cell heights positive and em heights negative. */
int gdi_symbol_ppem(int32_t height, int32_t scale_num, int32_t scale_den);
void gdi_symbol_size(int ppem, GdiSymbolSize *out);
int gdi_symbol_advance(const GdiSymbolSize *size, uint8_t ch);
/* Appends the outline of an arrow (0xE7-0xEA), the cross (0xFB) or the check (0xFC), pen-relative with y down from
 * the baseline. one_bit is set for the sizes Windows draws without gray levels even in an antialiased font. */
bool gdi_symbol_outline(int ppem, bool gray, int ascent, uint8_t ch, TtOutline *out, bool *one_bit);

#endif
