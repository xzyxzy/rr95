#include <windows.h>

#include <math.h>
#include <lzma.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fontbake_core.h"

static const uint8_t gray_values[16] = {0, 104, 124, 140, 154, 167, 178, 189, 199, 208, 217, 225, 233, 240, 248, 255};

typedef struct Canvas {
    HDC dc;
    HBITMAP bitmap;
    HGDIOBJ old;
    uint8_t *bits;
    int width, height, stride, bpp;
} Canvas;

static bool canvas_open(Canvas *canvas, int width, int height, int bpp)
{
    memset(canvas, 0, sizeof *canvas);
    struct {
        BITMAPINFOHEADER header;
        RGBQUAD colors[256];
    } info;
    memset(&info, 0, sizeof info);
    info.header.biSize = sizeof info.header;
    info.header.biWidth = width;
    info.header.biHeight = -height;
    info.header.biPlanes = 1;
    info.header.biBitCount = (WORD)bpp;
    if (bpp == 8) {
        info.header.biClrUsed = 256;
        info.colors[1].rgbRed = info.colors[1].rgbGreen = info.colors[1].rgbBlue = 255;
    }
    canvas->dc = CreateCompatibleDC(NULL);
    void *bits = NULL;
    canvas->bitmap = canvas->dc ? CreateDIBSection(canvas->dc, (BITMAPINFO *)&info, DIB_RGB_COLORS, &bits, NULL, 0) : NULL;
    if (!canvas->bitmap) {
        if (canvas->dc) DeleteDC(canvas->dc);
        return false;
    }
    canvas->old = SelectObject(canvas->dc, canvas->bitmap);
    canvas->bits = bits;
    canvas->width = width;
    canvas->height = height;
    canvas->bpp = bpp;
    canvas->stride = ((width * bpp + 31) / 32) * 4;
    SetBkMode(canvas->dc, TRANSPARENT);
    SetTextColor(canvas->dc, RGB(255, 255, 255));
    return true;
}

static void canvas_close(Canvas *canvas)
{
    if (!canvas->dc) return;
    SelectObject(canvas->dc, canvas->old);
    DeleteObject(canvas->bitmap);
    DeleteDC(canvas->dc);
    memset(canvas, 0, sizeof *canvas);
}

static void canvas_clear(Canvas *canvas)
{
    GdiFlush();
    memset(canvas->bits, 0, (size_t)canvas->stride * canvas->height);
}

static bool lit(const Canvas *canvas, int x, int y)
{
    const uint8_t *row = canvas->bits + (size_t)y * canvas->stride;
    if (canvas->bpp == 8) return row[x] != 0;
    return row[x * 4] || row[x * 4 + 1] || row[x * 4 + 2];
}

static int cell(const Canvas *canvas, int x, int y, bool gray, bool *bad)
{
    const uint8_t *row = canvas->bits + (size_t)y * canvas->stride;
    if (!gray) return row[canvas->bpp == 8 ? x : x * 4 + 1] ? 1 : 0;
    uint8_t value = row[x * 4 + 1];
    for (int v = 0; v < 16; ++v)
        if (gray_values[v] == value) return v;
    *bad = true;
    return 0;
}

static void map_dc(HDC dc, const GdiFontKey *key)
{
    if (key->scale_num == key->scale_den) return;
    SetMapMode(dc, MM_ANISOTROPIC);
    SetWindowExtEx(dc, key->scale_den, key->scale_den, NULL);
    SetViewportExtEx(dc, key->scale_num, key->scale_num, NULL);
}

static HFONT make_font(const GdiFontKey *key, int quality)
{
    LOGFONTA lf;
    memset(&lf, 0, sizeof lf);
    lf.lfHeight = key->log.height;
    lf.lfWidth = key->log.width;
    lf.lfEscapement = key->log.escapement;
    lf.lfOrientation = key->log.orientation;
    lf.lfWeight = key->log.weight;
    lf.lfItalic = key->log.italic;
    lf.lfUnderline = key->log.underline;
    lf.lfStrikeOut = key->log.strike_out;
    lf.lfCharSet = key->log.char_set;
    lf.lfOutPrecision = key->log.out_precision;
    lf.lfClipPrecision = key->log.clip_precision;
    lf.lfQuality = (BYTE)quality;
    lf.lfPitchAndFamily = key->log.pitch_and_family;
    memcpy(lf.lfFaceName, key->log.face, sizeof lf.lfFaceName - 1);
    return CreateFontIndirectA(&lf);
}

static void to_metrics(const TEXTMETRICA *in, RRGdiTextMetrics *out)
{
    out->height = in->tmHeight;
    out->ascent = in->tmAscent;
    out->descent = in->tmDescent;
    out->internal_leading = in->tmInternalLeading;
    out->external_leading = in->tmExternalLeading;
    out->ave_char_width = in->tmAveCharWidth;
    out->max_char_width = in->tmMaxCharWidth;
    out->weight = in->tmWeight;
    out->overhang = in->tmOverhang;
    out->digitized_aspect_x = in->tmDigitizedAspectX;
    out->digitized_aspect_y = in->tmDigitizedAspectY;
    out->first_char = (uint8_t)in->tmFirstChar;
    out->last_char = (uint8_t)in->tmLastChar;
    out->default_char = (uint8_t)in->tmDefaultChar;
    out->break_char = (uint8_t)in->tmBreakChar;
    out->italic = in->tmItalic;
    out->underlined = in->tmUnderlined;
    out->struck_out = in->tmStruckOut;
    out->pitch_and_family = in->tmPitchAndFamily;
    out->char_set = in->tmCharSet;
}

static void put16(uint8_t *out, uint16_t v)
{
    out[0] = (uint8_t)v;
    out[1] = (uint8_t)(v >> 8);
}

static void put32(uint8_t *out, uint32_t v)
{
    out[0] = (uint8_t)v;
    out[1] = (uint8_t)(v >> 8);
    out[2] = (uint8_t)(v >> 16);
    out[3] = (uint8_t)(v >> 24);
}

static uint32_t get32(const uint8_t *in)
{
    return (uint32_t)in[0] | (uint32_t)in[1] << 8 | (uint32_t)in[2] << 16 | (uint32_t)in[3] << 24;
}

static int device_round(double value) { return (int)floor(value + 0.5); }

bool fontbake_record(const GdiFontKey *key, BakeRecord *out, char *error, size_t error_size)
{
    memset(out, 0, sizeof *out);
    out->key = *key;
    bool gray = key->quality_class != GDI_MONO;
    double scale = (double)key->scale_num / key->scale_den;
    int device_height = (int)ceil(fabs((double)key->log.height) * scale) + 4;
    if (device_height < 24) device_height = 24;
    if (device_height > 2000) {
        snprintf(error, error_size, "font too large");
        return false;
    }
    int pad = device_height * 2 + 16;
    int k = (pad + key->scale_num - 1) / key->scale_num;
    int logical_origin = k * key->scale_den, device_origin = k * key->scale_num;
    int size = device_origin * 2 + device_height * 3;
    Canvas canvas;
    if (!canvas_open(&canvas, size, size, gray ? 32 : 8)) {
        snprintf(error, error_size, "cannot create a %dx%d canvas", size, size);
        return false;
    }
    map_dc(canvas.dc, key);
    HFONT font = make_font(key, key->quality_class == GDI_GRAY ? ANTIALIASED_QUALITY : DEFAULT_QUALITY);
    HFONT glyph_font = key->quality_class == GDI_SYSTEM ? make_font(key, ANTIALIASED_QUALITY) : font;
    HGDIOBJ old = SelectObject(canvas.dc, font);
    TEXTMETRICA logical;
    GetTextMetricsA(canvas.dc, &logical);
    char face[LF_FACESIZE] = {0};
    GetTextFaceA(canvas.dc, sizeof face, face);
    if (gdi_game_face(face)) {
        snprintf(error, error_size, "Windows selected game font %s", face);
        SelectObject(canvas.dc, old);
        DeleteObject(font);
        if (glyph_font != font) DeleteObject(glyph_font);
        canvas_close(&canvas);
        return false;
    }
    RRGdiTextMetrics tm, logical_tm;
    to_metrics(&logical, &logical_tm);
    tm = logical_tm;
    if (key->scale_num != key->scale_den) {
        tm.height = device_round(logical.tmHeight * scale);
        tm.ascent = device_round(logical.tmAscent * scale);
        tm.descent = tm.height - tm.ascent;
        tm.internal_leading = device_round(logical.tmInternalLeading * scale);
        tm.external_leading = device_round(logical.tmExternalLeading * scale);
        tm.ave_char_width = device_round(logical.tmAveCharWidth * scale);
        tm.max_char_width = device_round(logical.tmMaxCharWidth * scale);
    }
    if (key->scale_num != key->scale_den) {
        int box_top = -1, box_bottom = -1, baseline_top = -1;
        for (int pass = 0; pass < 2; ++pass) {
            canvas_clear(&canvas);
            SetBkMode(canvas.dc, OPAQUE);
            SetBkColor(canvas.dc, RGB(255, 255, 255));
            SetTextAlign(canvas.dc, pass ? TA_BASELINE : TA_TOP);
            TextOutA(canvas.dc, logical_origin, logical_origin, " ", 1);
            SetTextAlign(canvas.dc, TA_TOP);
            SetBkMode(canvas.dc, TRANSPARENT);
            GdiFlush();
            bool unused = false;
            for (int y = 0; y < size; ++y)
                for (int x = device_origin; x < device_origin + 1; ++x)
                    if (cell(&canvas, x, y, gray, &unused)) {
                        if (pass && baseline_top < 0) baseline_top = y;
                        if (!pass && box_top < 0) box_top = y;
                        if (!pass) box_bottom = y;
                    }
        }
        if (box_top == device_origin && box_bottom > box_top && baseline_top >= 0 && baseline_top < device_origin) {
            tm.height = box_bottom - box_top + 1;
            tm.ascent = device_origin - baseline_top;
            tm.descent = tm.height - tm.ascent;
        }
    }
    uint8_t *cells[256] = {0};
    int left[256], top[256], width[256], height[256], advance[256], extent[256], over_left[256], over_right[256];
    size_t data_bytes = 0;
    bool ok = true, bad_level = false;
    for (int c = 0; c < 256 && ok; ++c) {
        char text[1] = {(char)c};
        SIZE single;
        GetTextExtentPoint32A(canvas.dc, text, 1, &single);
        extent[c] = single.cx;
        char context[3] = {'X', (char)c, 'X'};
        INT dx[3] = {0, 0, 0};
        SIZE whole;
        GetTextExtentExPointA(canvas.dc, context, 3, 0, NULL, dx, &whole);
        bool invisible = dx[1] == dx[0] && single.cx > 0;
        if (key->scale_num == key->scale_den) {
            advance[c] = invisible ? 0 : single.cx;
        } else {
            ABCFLOAT abc = {0, 0, 0};
            GetCharABCWidthsFloatA(canvas.dc, (UINT)c, (UINT)c, &abc);
            extent[c] = device_round((abc.abcfA + abc.abcfB + abc.abcfC) * scale);
            advance[c] = invisible ? 0 : extent[c];
        }
        canvas_clear(&canvas);
        SetBkMode(canvas.dc, OPAQUE);
        SetBkColor(canvas.dc, RGB(255, 255, 255));
        TextOutA(canvas.dc, logical_origin, logical_origin, text, 1);
        SetBkMode(canvas.dc, TRANSPARENT);
        GdiFlush();
        int box0 = size, box1 = -1;
        for (int x = 0; x < size; ++x)
            for (int y = device_origin; y < device_origin + 2; ++y)
                if (lit(&canvas, x, y)) {
                    if (x < box0) box0 = x;
                    if (x > box1) box1 = x;
                }
        int device_extent = extent[c];
        over_left[c] = box1 >= 0 && box0 < device_origin ? box0 - device_origin : 0;
        over_right[c] = box1 >= 0 && box1 + 1 > device_origin + device_extent ? box1 + 1 - device_origin - device_extent : 0;
        if (over_left[c] < -128 || over_right[c] > 127) {
            snprintf(error, error_size, "glyph %d overhangs too far", c);
            ok = false;
            break;
        }
        canvas_clear(&canvas);
        SelectObject(canvas.dc, glyph_font);
        TextOutA(canvas.dc, logical_origin, logical_origin, text, 1);
        SelectObject(canvas.dc, font);
        GdiFlush();
        int x0 = size, y0 = size, x1 = -1, y1 = -1;
        for (int y = 0; y < size; ++y)
            for (int x = 0; x < size; ++x)
                if (cell(&canvas, x, y, gray, &bad_level)) {
                    if (x < x0) x0 = x;
                    if (y < y0) y0 = y;
                    if (x > x1) x1 = x;
                    if (y > y1) y1 = y;
                }
        if (x1 < 0) {
            left[c] = top[c] = width[c] = height[c] = 0;
            continue;
        }
        if (x0 == 0 || y0 == 0 || x1 == size - 1 || y1 == size - 1) {
            snprintf(error, error_size, "glyph %d touches the canvas edge", c);
            ok = false;
            break;
        }
        left[c] = x0 - device_origin;
        top[c] = y0 - device_origin;
        width[c] = x1 - x0 + 1;
        height[c] = y1 - y0 + 1;
        uint8_t *levels = malloc((size_t)width[c] * height[c]);
        if (!levels) {
            ok = false;
            break;
        }
        for (int y = 0; y < height[c]; ++y)
            for (int x = 0; x < width[c]; ++x)
                levels[(size_t)y * width[c] + x] = (uint8_t)cell(&canvas, x0 + x, y0 + y, gray, &bad_level);
        cells[c] = levels;
        data_bytes += gdi_encode_cells(levels, (size_t)width[c] * height[c], NULL);
    }
    uint8_t *kerning = NULL;
    size_t kerning_count = 0;
    if (ok && key->scale_num == key->scale_den) {
        kerning = malloc(224u * 224u * 4u);
        for (int a = 0x20; kerning && a < 256; ++a)
            for (int b = 0x20; b < 256; ++b) {
                if (a == 0x7f || b == 0x7f) continue;
                char pair[2] = {(char)a, (char)b};
                RECT r = {0, 0, 30000, 1000};
                DrawTextA(canvas.dc, pair, 2, &r, DT_CALCRECT | DT_SINGLELINE | DT_NOPREFIX);
                int k = (int)r.right - advance[a] - advance[b];
                if (k && k >= -128 && k <= 127) {
                    uint8_t *entry = kerning + kerning_count++ * 4;
                    entry[0] = (uint8_t)a;
                    entry[1] = (uint8_t)b;
                    entry[2] = (uint8_t)(int8_t)k;
                    entry[3] = 0;
                }
            }
    }
    if (bad_level && ok) {
        snprintf(error, error_size, "GDI wrote a gray value outside the 16 known levels");
        ok = false;
    }
    SelectObject(canvas.dc, old);
    DeleteObject(font);
    if (glyph_font != font) DeleteObject(glyph_font);
    canvas_close(&canvas);
    uint8_t *record = ok ? calloc(1, GDI_RECORD_DATA + data_bytes + kerning_count * 4) : NULL;
    if (ok && !record) ok = false;
    if (ok) {
        gdi_write_key(record, key);
        memcpy(record + GDI_RECORD_FACE, face, strlen(face) < 31 ? strlen(face) : 31);
        gdi_write_metrics(record + GDI_RECORD_TM, &tm);
        gdi_write_metrics(record + GDI_RECORD_LOGICAL_TM, &logical_tm);
        size_t at = GDI_RECORD_DATA;
        for (int c = 0; c < 256; ++c) {
            put16(record + GDI_RECORD_ADVANCE + c * 2, (uint16_t)advance[c]);
            put16(record + GDI_RECORD_EXTENT + c * 2, (uint16_t)extent[c]);
            record[GDI_RECORD_OVERHANG + c * 2] = (uint8_t)(int8_t)over_left[c];
            record[GDI_RECORD_OVERHANG + c * 2 + 1] = (uint8_t)(int8_t)over_right[c];
            uint8_t *entry = record + GDI_RECORD_GLYPHS + c * 16;
            put16(entry, (uint16_t)left[c]);
            put16(entry + 2, (uint16_t)top[c]);
            put16(entry + 4, (uint16_t)width[c]);
            put16(entry + 6, (uint16_t)height[c]);
            size_t bytes = cells[c] ? gdi_encode_cells(cells[c], (size_t)width[c] * height[c], record + at) : 0;
            put32(entry + 8, (uint32_t)at);
            put32(entry + 12, (uint32_t)bytes);
            at += bytes;
        }
        put32(record + GDI_RECORD_KERNING, (uint32_t)at);
        put32(record + GDI_RECORD_KERNING + 4, (uint32_t)kerning_count);
        if (kerning_count) memcpy(record + at, kerning, kerning_count * 4);
        at += kerning_count * 4;
        out->data = record;
        out->size = at;
    }
    for (int c = 0; c < 256; ++c) free(cells[c]);
    free(kerning);
    return ok;
}

static uint32_t next_random(uint32_t *state)
{
    *state = *state * 1103515245u + 12345u;
    return *state >> 8;
}

bool fontbake_other_path(uint8_t c)
{
    static const uint8_t chars[] = {0x7f, 0x81, 0x86, 0x87, 0x88, 0x8d, 0x8f, 0x90, 0x98, 0x9d};
    return memchr(chars, c, sizeof chars) != NULL;
}

bool fontbake_verify(const BakeRecord *record, int strings, char *error, size_t error_size)
{
    uint8_t *file = NULL;
    size_t file_size = 0;
    if (!fontbake_write(record, 1, &file, &file_size) || !rr_gdi_use_baked_fonts(file, file_size)) {
        free(file);
        snprintf(error, error_size, "cannot load the record");
        return false;
    }
    const GdiFontKey *key = &record->key;
    bool gray = key->quality_class != GDI_MONO;
    double scale = (double)key->scale_num / key->scale_den;
    int device_height = (int)ceil(fabs((double)key->log.height) * scale) + 4;
    if (device_height < 24) device_height = 24;
    int width = device_height * 24 + 64, height = device_height * 4 + 32;
    Canvas canvas;
    if (!canvas_open(&canvas, width, height, gray ? 32 : 8)) {
        free(file);
        snprintf(error, error_size, "cannot create the check canvas");
        return false;
    }
    map_dc(canvas.dc, key);
    HFONT font = make_font(key, key->quality_class == GDI_GRAY ? ANTIALIASED_QUALITY : DEFAULT_QUALITY);
    HGDIOBJ old = SelectObject(canvas.dc, font);
    RRGdiObject *dc = rr_gdi_create_dc();
    uint8_t colors[256][4] = {{0}};
    colors[1][0] = colors[1][1] = colors[1][2] = 255;
    void *bits = NULL;
    RRGdiObject *bitmap = rr_gdi_create_dib(width, -height, (uint16_t)(gray ? 32 : 8), NULL, &colors[0][0], 256, &bits);
    rr_gdi_select(dc, bitmap);
    RRGdiLogFont log = key->log;
    log.quality = key->quality_class == GDI_GRAY ? RR_GDI_ANTIALIASED_QUALITY : 0;
    RRGdiObject *portable_font = rr_gdi_create_font(&log);
    rr_gdi_select(dc, portable_font);
    rr_gdi_set_bk_mode(dc, RR_GDI_TRANSPARENT);
    rr_gdi_set_text_color(dc, 0xffffff);
    if (key->scale_num != key->scale_den) {
        rr_gdi_set_map_mode(dc, RR_GDI_MM_ANISOTROPIC);
        rr_gdi_set_window_ext(dc, key->scale_den, key->scale_den, NULL);
        rr_gdi_set_viewport_ext(dc, key->scale_num, key->scale_num, NULL);
    }
    uint32_t seed = (uint32_t)(key->log.height * 7919 + key->quality_class * 31 + key->scale_num);
    char usable[256];
    int usable_count = 0;
    WORD present[256];
    char all[256];
    for (int c = 0; c < 256; ++c) all[c] = (char)c;
    bool indices = GetGlyphIndicesA(canvas.dc, all, 256, present, GGI_MARK_NONEXISTING_GLYPHS) != GDI_ERROR;
    for (int c = 0x20; c < 256; ++c)
        if (!fontbake_other_path((uint8_t)c) && (key->scale_num == key->scale_den || c < 0x80 || c >= 0xa0) &&
            (indices ? present[c] != 0xffff : (c < 0x7f || c >= 0xa0)))
            usable[usable_count++] = (char)c;
    bool ok = usable_count > 0;
    for (int i = 0; i < strings && ok; ++i) {
        char text[24];
        int length = 1 + (int)(next_random(&seed) % 20);
        for (int j = 0; j < length; ++j) text[j] = usable[next_random(&seed) % (unsigned)usable_count];
        int x = (int)((device_height + next_random(&seed) % (unsigned)device_height) / scale);
        int y = (int)((device_height + next_random(&seed) % (unsigned)device_height) / scale);
        int mode = i % 4 == 3 ? OPAQUE : TRANSPARENT;
        SetBkMode(canvas.dc, mode);
        SetBkColor(canvas.dc, RGB(255, 255, 255));
        rr_gdi_set_bk_mode(dc, mode);
        rr_gdi_set_bk_color(dc, 0xffffff);
        canvas_clear(&canvas);
        memset(bits, 0, (size_t)canvas.stride * height);
        TextOutA(canvas.dc, x, y, text, length);
        GdiFlush();
        rr_gdi_text_out(dc, x, y, text, length);
        SIZE real_size;
        RRGdiSize portable_size;
        GetTextExtentPoint32A(canvas.dc, text, length, &real_size);
        rr_gdi_text_extent(dc, text, length, &portable_size);
        long differ = 0;
        for (size_t p = 0; key->quality_class != GDI_SYSTEM && p < (size_t)canvas.stride * height; ++p)
            if (canvas.bits[p] != ((uint8_t *)bits)[p]) ++differ;
        if (differ || real_size.cx != portable_size.cx || real_size.cy != portable_size.cy) {
            int at = snprintf(error, error_size, "%s string %d (%d chars at %d,%d): %ld bytes differ, extent %ldx%ld against %ldx%ld:",
                              mode == OPAQUE ? "opaque" : "transparent", i, length, x, y, differ, (long)portable_size.cx,
                              (long)portable_size.cy, real_size.cx, real_size.cy);
            for (int j = 0; j < length && at > 0 && (size_t)at + 4 < error_size; ++j)
                at += snprintf(error + at, error_size - (size_t)at, " %02x", (unsigned char)text[j]);
            ok = false;
        }
    }
    rr_gdi_delete_dc(dc);
    rr_gdi_delete_object(bitmap);
    rr_gdi_delete_object(portable_font);
    SelectObject(canvas.dc, old);
    DeleteObject(font);
    canvas_close(&canvas);
    rr_gdi_use_baked_fonts(NULL, 0);
    free(file);
    return ok;
}

bool fontbake_pack(uint8_t **file, size_t *size)
{
    if (*size >= (64u << 20)) return false;
    size_t capacity = 12 + lzma_stream_buffer_bound(*size), pos = 12;
    uint8_t *packed = malloc(capacity);
    if (!packed) return false;
    memcpy(packed, "RR95XZ01", 8);
    put32(packed + 8, (uint32_t)*size);
    if (lzma_easy_buffer_encode(6, LZMA_CHECK_CRC64, NULL, *file, *size, packed, &pos, capacity) != LZMA_OK) {
        free(packed);
        return false;
    }
    if (pos < *size) {
        free(*file);
        *file = packed;
        *size = pos;
    } else free(packed);
    return true;
}

bool fontbake_write(const BakeRecord *records, size_t count, uint8_t **file, size_t *size)
{
    size_t total = GDI_BAKED_HEADER + count * 4;
    for (size_t i = 0; i < count; ++i) total += records[i].size;
    uint8_t *out = malloc(total);
    if (!out) return false;
    memcpy(out, "RR95GDIF", 8);
    put32(out + 8, GDI_BAKED_VERSION);
    put32(out + 12, (uint32_t)count);
    size_t at = GDI_BAKED_HEADER + count * 4;
    for (size_t i = 0; i < count; ++i) {
        put32(out + GDI_BAKED_HEADER + i * 4, (uint32_t)at);
        uint8_t *dest = out + at;
        memcpy(dest, records[i].data, records[i].size);
        at += records[i].size;
    }
    *file = out;
    *size = total;
    return true;
}

bool fontbake_read(const uint8_t *file, size_t size, BakeRecord **records, size_t *count)
{
    *records = NULL;
    *count = 0;
    if (size < GDI_BAKED_HEADER || memcmp(file, "RR95GDIF", 8) || get32(file + 8) != GDI_BAKED_VERSION) return false;
    uint32_t n = get32(file + 12);
    if ((uint64_t)GDI_BAKED_HEADER + (uint64_t)n * 4 > size) return false;
    BakeRecord *list = calloc(n ? n : 1, sizeof *list);
    if (!list) return false;
    for (uint32_t i = 0; i < n; ++i) {
        uint32_t at = get32(file + GDI_BAKED_HEADER + i * 4);
        uint32_t end = i + 1 < n ? get32(file + GDI_BAKED_HEADER + (i + 1) * 4) : (uint32_t)size;
        if (at > size || end > size || end < at || end - at < GDI_RECORD_DATA || !gdi_read_key(file + at, &list[i].key)) {
            fontbake_free(list, i);
            return false;
        }
        list[i].data = malloc(end - at);
        if (!list[i].data) {
            fontbake_free(list, i);
            return false;
        }
        memcpy(list[i].data, file + at, end - at);
        list[i].size = end - at;
    }
    *records = list;
    *count = n;
    return true;
}

void fontbake_free(BakeRecord *records, size_t count)
{
    for (size_t i = 0; i < count; ++i) free(records[i].data);
    free(records);
}
