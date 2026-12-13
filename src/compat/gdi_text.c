#include "gdi_internal.h"

#include <stdlib.h>
#include <string.h>

enum { TEXT_LINE_MAX = 1024 };

void gdi_key_for(const GdiDC *dc, GdiFontKey *key)
{
    const GdiState *state = &dc->state;
    memset(key, 0, sizeof *key);
    key->log = state->font->log;
    key->log.quality = 0;
    key->log.clip_precision = 0;
    bool deep = state->bitmap->bpp > 8;
    uint8_t quality = state->font->log.quality;
    key->quality_class = !deep || quality == RR_GDI_NONANTIALIASED_QUALITY ? GDI_MONO
                         : quality == RR_GDI_ANTIALIASED_QUALITY        ? GDI_GRAY
                                                                        : GDI_SYSTEM;
    key->scale_num = key->scale_den = 1;
    if (gdi_mapped(state)) {
        int32_t num = state->viewport_ext.y < 0 ? -state->viewport_ext.y : state->viewport_ext.y;
        int32_t den = state->window_ext.y < 0 ? -state->window_ext.y : state->window_ext.y;
        int32_t a = num, b = den;
        while (b) {
            int32_t t = a % b;
            a = b;
            b = t;
        }
        key->scale_num = num / (a ? a : 1);
        key->scale_den = den / (a ? a : 1);
    }
}

const GdiRealFont *gdi_dc_font(GdiDC *dc)
{
    GdiFontKey key;
    gdi_key_for(dc, &key);
    return gdi_realize(&key);
}

/* Characters that end a kerning run in DrawText: a space after one belongs to its run, so the space is not
 * kerned with the next letter. The second set also takes the space before it. */
static bool ends_run(uint8_t c)
{
    return (c >= 0x81 && c <= 0x99 && c != 0x83 && c != 0x8a && c != 0x8c && c != 0x8e) || c == 0x9b || c == 0x9d ||
           c == 0xb2 || c == 0xb3 || c == 0xb9;
}

static bool takes_space_before(uint8_t c)
{
    return c == 0x81 || c == 0x86 || c == 0x87 || c == 0x88 || c == 0x8d || c == 0x8f || c == 0x90 || c == 0x98 ||
           c == 0x9d;
}

static int kerning_at(const GdiRealFont *font, const char *text, int i, int length)
{
    uint8_t a = (uint8_t)text[i], b = (uint8_t)text[i + 1];
    if (a == ' ' && i > 0 && ends_run((uint8_t)text[i - 1])) return 0;
    if (b == ' ' && i + 2 < length && takes_space_before((uint8_t)text[i + 2])) return 0;
    return gdi_font_kerning(font, a, b);
}

/* DrawText measures and places glyphs with the font's pair kerning; TextOut and GetTextExtentPoint32
 * do not. */
static int pen_step(const GdiRealFont *font, const char *text, int i, int length, bool kerned)
{
    int step = gdi_font_advance(font, (uint8_t)text[i]);
    if (kerned && i + 1 < length) step += kerning_at(font, text, i, length);
    return step;
}

static int run_width(const GdiRealFont *font, const char *text, int length, bool kerned)
{
    int width = 0;
    for (int i = 0; i < length; ++i) width += pen_step(font, text, i, length, kerned);
    return width;
}

static int32_t to_logical_x(const GdiState *state, int32_t device)
{
    return gdi_mapped(state) ? gdi_unscale_x(state, device) : device;
}

bool rr_gdi_text_metrics(RRGdiObject *handle, RRGdiTextMetrics *metrics)
{
    GdiDC *dc = gdi_dc(handle);
    const GdiRealFont *font = dc ? gdi_dc_font(dc) : NULL;
    if (!font || !metrics) return false;
    *metrics = gdi_mapped(&dc->state) ? *gdi_font_logical_metrics(font) : *gdi_font_metrics(font);
    return true;
}

bool rr_gdi_text_extent(RRGdiObject *handle, const char *text, int length, RRGdiSize *size)
{
    GdiDC *dc = gdi_dc(handle);
    const GdiRealFont *font = dc ? gdi_dc_font(dc) : NULL;
    if (!font || !size || length < 0 || (!text && length)) return false;
    bool mapped = gdi_mapped(&dc->state);
    int device = 0;
    for (int i = 0; i < length; ++i) device += gdi_font_extent(font, (uint8_t)text[i]);
    size->cx = to_logical_x(&dc->state, device);
    size->cy = mapped ? gdi_font_logical_metrics(font)->height : gdi_font_metrics(font)->height;
    return true;
}

static void draw_glyphs(GdiDC *dc, const GdiRealFont *font, RRGdiPoint origin, const char *text, int length,
                        const RRGdiRect *limit, bool kerned)
{
    int32_t left = INT32_MAX, top = INT32_MAX, right = INT32_MIN, bottom = INT32_MIN;
    int pen = 0;
    for (int i = 0; i < length; ++i) {
        const GdiGlyph *glyph = gdi_font_glyph(font, (uint8_t)text[i]);
        if (glyph->width && glyph->height) {
            int32_t x0 = origin.x + pen + glyph->left, y0 = origin.y + glyph->top;
            if (x0 < left) left = x0;
            if (y0 < top) top = y0;
            if (x0 + glyph->width > right) right = x0 + glyph->width;
            if (y0 + glyph->height > bottom) bottom = y0 + glyph->height;
        }
        pen += pen_step(font, text, i, length, kerned);
    }
    if (left >= right || top >= bottom) return;
    RRGdiRect area = {left, top, right, bottom};
    if (right <= 0 || bottom <= 0 || left >= dc->state.bitmap->width || top >= dc->state.bitmap->height) return;
    int width = right - left, height = bottom - top;
    if ((int64_t)width * height > 64 * 1024 * 1024) return;
    uint8_t *levels = calloc((size_t)width, (size_t)height);
    if (!levels) return;
    pen = 0;
    for (int i = 0; i < length; ++i) {
        const GdiGlyph *glyph = gdi_font_glyph(font, (uint8_t)text[i]);
        int32_t x0 = origin.x + pen + glyph->left - left, y0 = origin.y + glyph->top - top;
        for (int y = 0; y < glyph->height; ++y) {
            uint8_t *row = levels + (size_t)(y0 + y) * width + x0;
            const uint8_t *from = glyph->levels + (size_t)y * glyph->width;
            for (int x = 0; x < glyph->width; ++x) row[x] |= from[x];
        }
        pen += pen_step(font, text, i, length, kerned);
    }
    gdi_put_coverage(dc, &area, levels, width, gdi_font_gray(font), dc->state.text_color, limit);
    free(levels);
}

static bool plain_box(const char *text, int length)
{
    static const uint8_t other_path[] = {0x7f, 0x81, 0x86, 0x87, 0x8d, 0x8f, 0x90, 0x9d};
    for (int i = 0; i < length; ++i)
        if ((uint8_t)text[i] < 0x20 || memchr(other_path, (uint8_t)text[i], sizeof other_path)) return true;
    return false;
}

static bool text_out(GdiDC *dc, int32_t x, int32_t y, const char *text, int length, const RRGdiRect *clip_logical,
                     bool kerned, bool cell_box)
{
    const GdiRealFont *font = gdi_dc_font(dc);
    if (!font) return false;
    GdiState *state = &dc->state;
    const RRGdiTextMetrics *tm = gdi_font_metrics(font);
    RRGdiPoint origin = gdi_to_device(state, x, y);
    int width = run_width(font, text, length, kerned);
    uint32_t align = state->text_align;
    if ((align & RR_GDI_TA_CENTER) == RR_GDI_TA_CENTER) origin.x -= (width + 1) / 2;
    else if (align & RR_GDI_TA_RIGHT) origin.x -= width;
    if ((align & RR_GDI_TA_BASELINE) == RR_GDI_TA_BASELINE) origin.y -= tm->ascent;
    else if (align & RR_GDI_TA_BOTTOM) origin.y -= tm->height;
    RRGdiRect limit_storage, *limit = NULL;
    if (clip_logical) {
        limit_storage = gdi_rect_to_device(state, clip_logical);
        limit = &limit_storage;
    }
    if (state->bk_mode == RR_GDI_OPAQUE) {
        RRGdiRect box = {origin.x, origin.y, origin.x + width, origin.y + tm->height};
        if (!cell_box && length && !plain_box(text, length)) {
            int left, right, unused;
            gdi_font_overhang(font, (uint8_t)text[0], &left, &unused);
            gdi_font_overhang(font, (uint8_t)text[length - 1], &unused, &right);
            box.left += left;
            box.right += right;
        }
        gdi_fill_device(dc, box, gdi_device_color(state->bitmap, state->bk_color), limit);
    }
    draw_glyphs(dc, font, origin, text, length, limit, kerned);
    return true;
}

bool rr_gdi_text_out(RRGdiObject *handle, int32_t x, int32_t y, const char *text, int length)
{
    GdiDC *dc = gdi_dc(handle);
    if (!dc || length < 0 || (!text && length)) return false;
    return text_out(dc, x, y, text, length, NULL, false, false);
}

typedef struct Measure {
    GdiDC *dc;
    const GdiRealFont *font;
    int line_height;
} Measure;

static int extent(const Measure *m, const char *text, int length)
{
    return to_logical_x(&m->dc->state, run_width(m->font, text, length, true));
}

static int fit_count(const Measure *m, const char *text, int length, int max_width, int *width)
{
    int device = 0, fit = 0;
    bool fitting = true;
    for (int i = 0; i < length; ++i) {
        device += gdi_font_advance(m->font, (uint8_t)text[i]);
        if (i) device += kerning_at(m->font, text, i - 1, length);
        if (fitting && to_logical_x(&m->dc->state, device) <= max_width) fit = i + 1;
        else fitting = false;
    }
    *width = to_logical_x(&m->dc->state, device);
    return fit;
}

typedef struct Ellipsis {
    int before, len, under, after;
} Ellipsis;

static void ellipsify(const Measure *m, char *str, unsigned max_str, unsigned *len_str, int width, RRGdiSize *size,
                      int *len_before, int *len_ellip)
{
    unsigned len_ellipsis = 3;
    if (len_ellipsis > max_str) len_ellipsis = max_str;
    if (*len_str > max_str - len_ellipsis) *len_str = max_str - len_ellipsis;
    int dots = extent(m, "...", (int)len_ellipsis);
    unsigned lo = *len_str ? 1 : 0, hi = *len_str;
    while (lo < hi) {
        unsigned mid = (lo + hi + 1) / 2;
        if (extent(m, str, (int)mid) + dots <= width) lo = mid;
        else hi = mid - 1;
    }
    *len_str = lo;
    *len_before = (int)lo;
    *len_ellip = (int)len_ellipsis;
    memcpy(str + lo, "...", len_ellipsis);
    *len_str += len_ellipsis;
    size->cx = extent(m, str, (int)*len_str);
}

static char *last_separator(char *str, unsigned length)
{
    char *last = NULL;
    for (unsigned i = 0; i < length; ++i)
        if (str[i] == '\\' || str[i] == ':') last = str + i;
    return last;
}

static int tabbed_extent(const Measure *m, const char *str, int length, int tabwidth)
{
    int plen = 0, start = 0;
    for (int i = 0; i <= length; ++i) {
        if (i < length && str[i] != '\t') continue;
        plen += extent(m, str + start, i - start);
        if (i < length && tabwidth) plen = (plen / tabwidth + 1) * tabwidth;
        start = i + 1;
    }
    return plen;
}

static bool path_ellipsify(const Measure *m, char *str, unsigned max_len, unsigned *len_str, int width, int tabwidth,
                           RRGdiSize *size, Ellipsis *pellip)
{
    pellip->before = (int)*len_str;
    pellip->len = pellip->under = pellip->after = 0;
    char *last = last_separator(str, *len_str);
    unsigned prefix = last ? (unsigned)(last - str) : 0;
    if (prefix < 4 || *len_str + 3 >= max_len) return false;
    unsigned trailing = *len_str - prefix;
    if (trailing < 2) return false;
    char candidate[TEXT_LINE_MAX + 8];
    unsigned keep = prefix - 3;
    for (;; --keep) {
        memcpy(candidate, str, keep);
        memcpy(candidate + keep, "...", 3);
        memcpy(candidate + keep + 3, last, trailing);
        int candidate_width = tabbed_extent(m, candidate, (int)(keep + 3 + trailing), tabwidth);
        if (keep == prefix - 3 && candidate_width <= width) return false;
        if (candidate_width <= width || !keep) break;
    }
    memcpy(str, candidate, keep + 3 + trailing);
    pellip->before = (int)keep;
    pellip->len = 3;
    pellip->under = (int)(prefix - keep);
    pellip->after = (int)trailing;
    *len_str = keep + 3 + trailing;
    size->cx = tabbed_extent(m, str, (int)*len_str, tabwidth);
    return true;
}

static void word_break(const Measure *m, char *str, unsigned *len_str, uint32_t format, unsigned chars_fit,
                       unsigned *chars_used, RRGdiSize *size)
{
    char *p = str + chars_fit;
    bool word_fits = true, space_left_over = false;
    if (!chars_fit) {
        word_fits = false;
    } else if (*p == ' ') {
        --p;
        space_left_over = true;
    } else {
        while (p > str && *(--p) != ' ') {}
        word_fits = p != str || *p == ' ';
    }
    if (word_fits) {
        if (!(format & (RR_GDI_DT_RIGHT | RR_GDI_DT_CENTER)) || *p != ' ') ++p;
        bool next_is_space = (unsigned)(p - str) < *len_str && *p == ' ';
        *len_str = (unsigned)(p - str);
        *chars_used = *len_str;
        if (next_is_space && !(space_left_over && (format & RR_GDI_DT_RIGHT))) ++*chars_used;
    } else if (format & RR_GDI_DT_EDITCONTROL) {
        if (!chars_fit) ++chars_fit;
        *len_str = chars_fit;
        *chars_used = chars_fit;
    } else {
        unsigned end = chars_fit;
        while (end < *len_str && str[end] != ' ') ++end;
        *chars_used = end < *len_str && !(format & RR_GDI_DT_RIGHT) ? end + 1 : end;
        *len_str = end;
    }
    size->cx = extent(m, str, (int)*len_str);
}

static bool first_word_fits(const char *str, unsigned length, unsigned chars_fit)
{
    if (chars_fit >= length) return true;
    if (!chars_fit) return false;
    if (str[chars_fit] == ' ') return true;
    for (unsigned k = chars_fit; k-- > 0;)
        if (str[k] == ' ') return true;
    return false;
}

static void skip_chars(int *new_count, const char **new_str, int start_count, const char *start_str, int max, int n,
                       bool prefix)
{
    if (prefix) {
        const char *entry = start_str;
        max -= n;
        while (n--) {
            if (*start_str == '&' && max-- > 0) ++start_str;
            ++start_str;
        }
        start_count -= (int)(start_str - entry);
    } else {
        start_str += n;
        start_count -= n;
    }
    *new_str = start_str;
    *new_count = start_count;
}

static bool remainder_is_none_or_newline(int num_chars, const char *str)
{
    if (!num_chars) return true;
    if (*str != '\n' && *str != '\r') return false;
    if (!--num_chars) return true;
    if (*str == str[1]) return false;
    ++str;
    if (*str != '\r' && *str != '\n') return false;
    return --num_chars == 0;
}

static void copy_char(const char *str, int *i, char *dest, int *j, int maxl, int *count)
{
    --*count;
    if (*j < maxl) dest[(*j)++] = str[(*i)++];
    else ++*i;
}

static const char *next_line(const Measure *m, const char *str, int *count, char *dest, int *len, int width,
                             uint32_t format, RRGdiSize *retsize, bool last_line, int tabwidth, int *prefix_offset,
                             Ellipsis *pellip)
{
    int i = 0, j = 0, plen = 0, maxl = *len;
    bool newline = false;
    bool ellipsis = format & (RR_GDI_DT_END_ELLIPSIS | RR_GDI_DT_PATH_ELLIPSIS | RR_GDI_DT_WORD_ELLIPSIS);
    bool one_line = (format & RR_GDI_DT_SINGLELINE) || (last_line && ellipsis);
    *prefix_offset = -1;
    retsize->cy = 0;
    uint32_t whole_line = RR_GDI_DT_EXPANDTABS | RR_GDI_DT_PATH_ELLIPSIS | RR_GDI_DT_NOPREFIX;
    if (one_line && (format & whole_line) == whole_line && *count <= maxl && memchr(str, '\t', (size_t)*count) &&
        last_separator((char *)str, (unsigned)*count)) {
        unsigned n = (unsigned)*count;
        memcpy(dest, str, n);
        retsize->cx = tabbed_extent(m, dest, (int)n, tabwidth);
        retsize->cy = m->line_height;
        pellip->before = (int)n;
        pellip->len = pellip->under = pellip->after = 0;
        if (retsize->cx > width) path_ellipsify(m, dest, (unsigned)maxl, &n, width, tabwidth, retsize, pellip);
        *len = (int)n;
        *count = 0;
        return NULL;
    }
    while (*count) {
        int tab_j = -1, tab_plen = plen, tab_i = i, tab_count = *count;
        if (str[i] == '\t' && (format & RR_GDI_DT_EXPANDTABS)) {
            tab_j = j;
            plen = tabwidth ? ((plen / tabwidth) + 1) * tabwidth : plen;
            copy_char(str, &i, dest, &j, maxl, count);
            while (*count && str[i] == '\t') {
                plen += tabwidth;
                copy_char(str, &i, dest, &j, maxl, count);
            }
        }
        int seg_i = i, seg_count = *count, seg_j = j;
        while (*count && (str[i] != '\t' || !(format & RR_GDI_DT_EXPANDTABS)) &&
               ((str[i] != '\r' && str[i] != '\n') || one_line)) {
            if (format & RR_GDI_DT_NOPREFIX) {
                copy_char(str, &i, dest, &j, maxl, count);
            } else if (str[i] == '&') {
                --*count;
                ++i;
                if (!*count) break;
                if (str[i] == '&') copy_char(str, &i, dest, &j, maxl, count);
                else if (*prefix_offset == -1 || *prefix_offset >= seg_j) *prefix_offset = j;
            } else {
                copy_char(str, &i, dest, &j, maxl, count);
            }
        }
        unsigned j_in_seg = (unsigned)(j - seg_j);
        int max_seg_width = width - plen;
        RRGdiSize size = {0, m->line_height};
        int fit = fit_count(m, dest + seg_j, (int)j_in_seg, max_seg_width, &size.cx);
        bool word_broken = false;
        bool line_fits = (unsigned)fit >= j_in_seg;
        bool wrap = !line_fits && (format & RR_GDI_DT_WORDBREAK) && !(last_line && ellipsis);
        if (wrap && tab_j > 0 && !first_word_fits(dest + seg_j, j_in_seg, (unsigned)fit)) {
            bool keep_tabs = format & RR_GDI_DT_RIGHT;
            j = tab_j;
            plen = tab_plen;
            i = keep_tabs ? tab_i : seg_i;
            *count = keep_tabs ? tab_count : seg_count;
            break;
        }
        if (wrap) {
            const char *s;
            unsigned chars_used;
            word_break(m, dest + seg_j, &j_in_seg, format, (unsigned)fit, &chars_used, &size);
            line_fits = size.cx <= max_seg_width;
            skip_chars(count, &s, seg_count, str + seg_i, i - seg_i, (int)chars_used, !(format & RR_GDI_DT_NOPREFIX));
            i = (int)(s - str);
            word_broken = true;
        }
        pellip->before = (int)j_in_seg;
        pellip->under = pellip->after = pellip->len = 0;
        bool ellipsified = false;
        if (!line_fits && (format & RR_GDI_DT_PATH_ELLIPSIS) && last_separator(dest + seg_j, j_in_seg)) {
            if (path_ellipsify(m, dest + seg_j, (unsigned)(maxl - seg_j), &j_in_seg, max_seg_width, 0, &size, pellip)) {
                line_fits = size.cx <= max_seg_width;
                ellipsified = true;
            }
        }
        if ((!line_fits && (format & RR_GDI_DT_WORD_ELLIPSIS)) ||
            ((format & RR_GDI_DT_END_ELLIPSIS) &&
             ((last_line && *count) || (remainder_is_none_or_newline(*count, &str[i]) && !line_fits)))) {
            int before, len_ellipsis;
            ellipsify(m, dest + seg_j, (unsigned)(maxl - seg_j), &j_in_seg, max_seg_width, &size, &before, &len_ellipsis);
            if (before > pellip->before) {
                pellip->after = before - pellip->before - pellip->len;
            } else {
                pellip->before = before;
                pellip->len = len_ellipsis;
            }
            line_fits = size.cx <= max_seg_width;
            ellipsified = true;
        }
        if ((format & RR_GDI_DT_EXPANDTABS) && ellipsified) {
            if (one_line) *count = 0;
            else
                while (*count && str[i] != '\r' && str[i] != '\n') {
                    --*count;
                    ++i;
                }
        }
        j = seg_j + (int)j_in_seg;
        if (*prefix_offset >= seg_j + pellip->before) *prefix_offset = -1;
        plen += size.cx;
        if (size.cy > retsize->cy) retsize->cy = size.cy;
        if (word_broken || !*count) break;
        if (str[i] == '\r' || str[i] == '\n') {
            --*count;
            ++i;
            if (*count && (str[i] == '\r' || str[i] == '\n') && str[i] != str[i - 1]) {
                --*count;
                ++i;
            }
            newline = true;
            break;
        }
    }
    retsize->cx = plen;
    *len = j;
    return *count || newline ? &str[i] : NULL;
}

static void draw_underscore(GdiDC *dc, const Measure *m, int x, int y, const char *str, int length, int offset,
                            const RRGdiRect *rect)
{
    int pen = 0;
    for (int i = 0; i < offset; ++i) pen += pen_step(m->font, str, i, length, true);
    int prefix_x = x + to_logical_x(&m->dc->state, pen);
    int prefix_end = x + to_logical_x(&m->dc->state, pen + pen_step(m->font, str, offset, length, true));
    if (rect) {
        if (prefix_x > rect->right || prefix_end <= rect->left || y < rect->top || y > rect->bottom) return;
        if (prefix_x < rect->left) prefix_x = rect->left;
        if (prefix_end > rect->right) prefix_end = rect->right;
    }
    RRGdiPoint a = gdi_to_device(&dc->state, prefix_x, y), b = gdi_to_device(&dc->state, prefix_end, y);
    if (b.x <= a.x) return;
    gdi_fill_device(dc, (RRGdiRect){a.x, a.y, b.x, a.y + 1},
                    gdi_device_color(dc->state.bitmap, dc->state.text_color), NULL);
}

static int floor_half(int value) { return value >= 0 ? value / 2 : -((-value + 1) / 2); }

static int widest_word(const Measure *m, const char *text, int count, uint32_t format)
{
    char word[TEXT_LINE_MAX];
    int widest = 0, n = 0;
    for (int i = 0; i <= count; ++i) {
        char c = i < count ? text[i] : ' ';
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            if (n) {
                int w = extent(m, word, n);
                if (w > widest) widest = w;
            }
            n = 0;
            continue;
        }
        if (!(format & RR_GDI_DT_NOPREFIX) && c == '&') {
            if (i + 1 < count && text[i + 1] == '&') ++i;
            else continue;
        }
        if (n < TEXT_LINE_MAX) word[n++] = text[i];
    }
    return widest;
}

int rr_gdi_draw_text(RRGdiObject *handle, const char *text, int length, RRGdiRect *rect, uint32_t format,
                     RRGdiDrawTextParams *params)
{
    GdiDC *dc = gdi_dc(handle);
    if (!dc || !text || !rect) return 0;
    Measure m = {dc, gdi_dc_font(dc), 0};
    if (!m.font) return 0;
    const RRGdiTextMetrics *tm = gdi_mapped(&dc->state) ? gdi_font_logical_metrics(m.font) : gdi_font_metrics(m.font);
    m.line_height = tm->height;
    int count = length;
    int lmargin = 0, rmargin = 0;
    int x = rect->left, y = rect->top, width = rect->right - rect->left, max_width = 0;
    int tabwidth = 0, prefix_offset = -1;
    bool last_line;
    Ellipsis ellip;
    bool wordbreak = format & RR_GDI_DT_WORDBREAK;
    if (format & RR_GDI_DT_SINGLELINE) format &= ~(uint32_t)RR_GDI_DT_WORDBREAK;
    int lh = tm->height + ((format & RR_GDI_DT_EXTERNALLEADING) ? tm->external_leading : 0);
    if (count == 0) return 0;
    if (count == -1) {
        count = (int)strlen(text);
        if (count == 0) {
            if (format & RR_GDI_DT_CALCRECT) {
                rect->right = rect->left;
                rect->bottom = (format & RR_GDI_DT_SINGLELINE) ? rect->top + lh : rect->top;
            }
            return lh;
        }
    }
    if (count < 0) return 0;
    if (params) {
        lmargin = params->left_margin;
        rmargin = params->right_margin;
        if (!(format & (RR_GDI_DT_CENTER | RR_GDI_DT_RIGHT))) x += lmargin;
        params->length_drawn = 0;
        width -= lmargin + rmargin;
        if (width <= 0 && wordbreak) return 1;
    }
    if (format & RR_GDI_DT_EXPANDTABS) {
        int tabstop = ((format & RR_GDI_DT_TABSTOP) && params && params->tab_length) ? params->tab_length : 8;
        tabwidth = tm->ave_char_width * tabstop;
    }
    if ((format & RR_GDI_DT_CALCRECT) && (format & RR_GDI_DT_WORDBREAK)) {
        int widest = widest_word(&m, text, count, format);
        if (widest > width) width = widest;
    }
    if (format & RR_GDI_DT_CALCRECT) format |= RR_GDI_DT_NOCLIP;
    const char *str = text;
    char line[TEXT_LINE_MAX + 8];
    do {
        int len = TEXT_LINE_MAX;
        last_line = !(format & RR_GDI_DT_NOCLIP) &&
                    y + ((format & RR_GDI_DT_EDITCONTROL) ? 2 * lh - 1 : lh) > rect->bottom;
        RRGdiSize size;
        int before = count;
        str = next_line(&m, str, &count, line, &len, width, format, &size, last_line, tabwidth, &prefix_offset, &ellip);
        if (format & RR_GDI_DT_CENTER) x = floor_half(rect->left + lmargin + rect->right - rmargin - size.cx);
        else if (format & RR_GDI_DT_RIGHT) x = rect->right - size.cx - rmargin;
        if (format & RR_GDI_DT_SINGLELINE) {
            if (format & RR_GDI_DT_VCENTER) y = rect->top + (rect->bottom - rect->top - size.cy) / 2;
            else if (format & RR_GDI_DT_BOTTOM) y = rect->bottom - size.cy;
        }
        if (!(format & RR_GDI_DT_CALCRECT)) {
            const char *seg = line;
            int left = len, xseg = x;
            while (left) {
                int len_seg = left;
                int seg_width = 0;
                if (format & RR_GDI_DT_EXPANDTABS) {
                    const char *p = seg;
                    while (p < seg + left && *p != '\t') ++p;
                    len_seg = (int)(p - seg);
                    if (len_seg != left) seg_width = extent(&m, seg, len_seg);
                }
                text_out(dc, xseg, y, seg, len_seg, (format & RR_GDI_DT_NOCLIP) ? NULL : rect, true,
                         !(format & RR_GDI_DT_NOPREFIX));
                if (prefix_offset != -1 && prefix_offset < len_seg)
                    draw_underscore(dc, &m, xseg, y + tm->ascent + 1, seg, len_seg, prefix_offset,
                                    (format & RR_GDI_DT_NOCLIP) ? NULL : rect);
                left -= len_seg;
                seg += len_seg;
                if (left) {
                    --left;
                    ++seg;
                    int next_x = xseg + (tabwidth ? ((seg_width / tabwidth) + 1) * tabwidth : 0);
                    if (dc->state.bk_mode == RR_GDI_OPAQUE && next_x > xseg + seg_width) {
                        RRGdiRect gap = {xseg + seg_width, y, next_x, y + tm->height};
                        RRGdiRect device = gdi_rect_to_device(&dc->state, &gap);
                        RRGdiRect limit = gdi_rect_to_device(&dc->state, rect);
                        gdi_fill_device(dc, device, gdi_device_color(dc->state.bitmap, dc->state.bk_color),
                                        (format & RR_GDI_DT_NOCLIP) ? NULL : &limit);
                    }
                    xseg = next_x;
                    if (prefix_offset != -1) prefix_offset = prefix_offset < len_seg ? -1 : prefix_offset - len_seg;
                }
            }
        } else if (size.cx > max_width) {
            max_width = size.cx;
        }
        y += lh;
        if (params) params->length_drawn += (uint32_t)(before - count);
    } while (str && !last_line);
    if (format & RR_GDI_DT_CALCRECT) {
        rect->right = rect->left + max_width;
        rect->bottom = y;
        if (params) rect->right += lmargin + rmargin;
    }
    return y == rect->top ? 1 : y - rect->top;
}
