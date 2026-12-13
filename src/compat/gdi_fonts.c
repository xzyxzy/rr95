#include "gdi_fonts.h"
#include "gdi_symbols.h"
#include "gdi_truetype.h"

#include <ctype.h>
#include <math.h>
#include <lzma.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct FontFile {
    char path[260];
    uint8_t *data;
    size_t size;
    TtFont tt;
    int refs;
    bool shareable;
    struct FontFile *next;
} FontFile;

typedef struct BakedIndex {
    GdiFontKey key;
    const uint8_t *record;
    size_t size;
} BakedIndex;

enum { SYMBOL_NONE, SYMBOL_ARROWS };

struct GdiRealFont {
    GdiFontKey key;
    RRGdiTextMetrics tm, logical_tm;
    int16_t advance[256], extent[256];
    int8_t *kerning;
    int8_t overhang[256][2];
    bool gray;
    const BakedIndex *baked;
    const FontFile *file;
    int symbols;
    double ppem, scale_x, scale_y;
    int embolden;
    GdiGlyph glyphs[256];
    uint8_t *cells[256];
    bool ready[256];
    struct GdiRealFont *next;
};

static RRGdiReadFile file_reader;
static RRGdiLog log_sink;
static RRGdiFontMode mode = RR_GDI_FONTS_SHAREABLE;
static FontFile *files;
static uint8_t *baked_owned;
static const uint8_t *baked_data;
static size_t baked_size;
static BakedIndex *baked_index;
static size_t baked_count;
static GdiRealFont *realized;
static char missing_file[260];
static char **missing_seen;
static size_t missing_count;

static const char *const shareable_names[] = {"LiberationSans-Regular.ttf", "LiberationSans-Bold.ttf",
                                              "LiberationMono-Regular.ttf", "LiberationMono-Bold.ttf"};

void gdi_log(const char *format, ...)
{
    if (!log_sink) return;
    char message[512];
    va_list args;
    va_start(args, format);
    vsnprintf(message, sizeof message, format, args);
    va_end(args);
    log_sink(message);
}

void rr_gdi_set_file_reader(RRGdiReadFile reader) { file_reader = reader; }
void rr_gdi_set_log(RRGdiLog log) { log_sink = log; }

static bool read_whole(const char *path, uint8_t **data, size_t *size)
{
    if (file_reader) return file_reader(path, data, size);
    *data = NULL;
    *size = 0;
    FILE *file = fopen(path, "rb");
    if (!file) return false;
    bool ok = !fseek(file, 0, SEEK_END);
    long length = ok ? ftell(file) : -1;
    ok = ok && length > 0 && length < (64L << 20) && !fseek(file, 0, SEEK_SET);
    uint8_t *buffer = ok ? malloc((size_t)length) : NULL;
    ok = buffer && fread(buffer, 1, (size_t)length, file) == (size_t)length;
    fclose(file);
    if (!ok) {
        free(buffer);
        return false;
    }
    *data = buffer;
    *size = (size_t)length;
    return true;
}

static void put32(uint8_t *out, uint32_t v)
{
    out[0] = (uint8_t)v;
    out[1] = (uint8_t)(v >> 8);
    out[2] = (uint8_t)(v >> 16);
    out[3] = (uint8_t)(v >> 24);
}

static uint32_t get32(const uint8_t *in) { return (uint32_t)in[0] | (uint32_t)in[1] << 8 | (uint32_t)in[2] << 16 | (uint32_t)in[3] << 24; }
static uint16_t get16(const uint8_t *in) { return (uint16_t)(in[0] | in[1] << 8); }

void gdi_write_key(uint8_t *out, const GdiFontKey *key)
{
    const RRGdiLogFont *log = &key->log;
    memset(out, 0, GDI_RECORD_KEY);
    put32(out, (uint32_t)log->height);
    put32(out + 4, (uint32_t)log->width);
    put32(out + 8, (uint32_t)log->escapement);
    put32(out + 12, (uint32_t)log->orientation);
    put32(out + 16, (uint32_t)log->weight);
    out[20] = log->italic;
    out[21] = log->underline;
    out[22] = log->strike_out;
    out[23] = log->char_set;
    out[24] = log->out_precision;
    out[25] = log->clip_precision;
    out[26] = log->quality;
    out[27] = log->pitch_and_family;
    memcpy(out + 28, log->face, RR_GDI_FACE_BYTES);
    out[59] = 0;
    out[60] = key->quality_class;
    put32(out + 64, (uint32_t)key->scale_num);
    put32(out + 68, (uint32_t)key->scale_den);
}

bool gdi_read_key(const uint8_t *in, GdiFontKey *key)
{
    memset(key, 0, sizeof *key);
    RRGdiLogFont *log = &key->log;
    log->height = (int32_t)get32(in);
    log->width = (int32_t)get32(in + 4);
    log->escapement = (int32_t)get32(in + 8);
    log->orientation = (int32_t)get32(in + 12);
    log->weight = (int32_t)get32(in + 16);
    log->italic = in[20];
    log->underline = in[21];
    log->strike_out = in[22];
    log->char_set = in[23];
    log->out_precision = in[24];
    log->clip_precision = in[25];
    log->quality = in[26];
    log->pitch_and_family = in[27];
    memcpy(log->face, in + 28, RR_GDI_FACE_BYTES);
    log->face[RR_GDI_FACE_BYTES - 1] = 0;
    key->quality_class = in[60];
    key->scale_num = (int32_t)get32(in + 64);
    key->scale_den = (int32_t)get32(in + 68);
    return key->quality_class <= GDI_SYSTEM && key->scale_num > 0 && key->scale_den > 0;
}

void gdi_write_metrics(uint8_t *out, const RRGdiTextMetrics *tm)
{
    const int32_t values[11] = {tm->height, tm->ascent, tm->descent, tm->internal_leading, tm->external_leading,
                                tm->ave_char_width, tm->max_char_width, tm->weight, tm->overhang,
                                tm->digitized_aspect_x, tm->digitized_aspect_y};
    memset(out, 0, GDI_TM_BYTES);
    for (int i = 0; i < 11; ++i) put32(out + i * 4, (uint32_t)values[i]);
    const uint8_t bytes[9] = {tm->first_char, tm->last_char, tm->default_char, tm->break_char, tm->italic,
                              tm->underlined, tm->struck_out, tm->pitch_and_family, tm->char_set};
    memcpy(out + 44, bytes, 9);
}

void gdi_read_metrics(const uint8_t *in, RRGdiTextMetrics *tm)
{
    int32_t *values[11] = {&tm->height, &tm->ascent, &tm->descent, &tm->internal_leading, &tm->external_leading,
                           &tm->ave_char_width, &tm->max_char_width, &tm->weight, &tm->overhang,
                           &tm->digitized_aspect_x, &tm->digitized_aspect_y};
    for (int i = 0; i < 11; ++i) *values[i] = (int32_t)get32(in + i * 4);
    uint8_t *bytes[9] = {&tm->first_char, &tm->last_char, &tm->default_char, &tm->break_char, &tm->italic,
                         &tm->underlined, &tm->struck_out, &tm->pitch_and_family, &tm->char_set};
    for (int i = 0; i < 9; ++i) *bytes[i] = in[44 + i];
}

size_t gdi_encode_cells(const uint8_t *cells, size_t count, uint8_t *out)
{
    size_t n = 0;
    for (size_t i = 0; i < count;) {
        uint8_t value = cells[i] & 15;
        size_t run = 1;
        while (i + run < count && run < 16 && (cells[i + run] & 15) == value) ++run;
        if (out) out[n] = (uint8_t)(value << 4 | (run - 1));
        ++n;
        i += run;
    }
    return n;
}

bool gdi_decode_cells(const uint8_t *in, size_t size, uint8_t *cells, size_t count)
{
    size_t at = 0;
    for (size_t i = 0; i < size; ++i) {
        size_t run = (size_t)(in[i] & 15) + 1;
        if (run > count - at) return false;
        memset(cells + at, in[i] >> 4, run);
        at += run;
    }
    return at == count;
}

static bool same_face(const char *a, const char *b)
{
    for (; *a || *b; ++a, ++b)
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return false;
    return true;
}

/* Road Rash registers these faces from the four font DLLs in TEXT. */
bool gdi_game_face(const char *face)
{
    return same_face(face, "Badloc") || same_face(face, "Futura Condensed Regular") ||
           same_face(face, "Futura Condensed Bold") || same_face(face, "Futura Condensed Demi Regular");
}

bool gdi_same_key(const GdiFontKey *a, const GdiFontKey *b)
{
    const RRGdiLogFont *x = &a->log, *y = &b->log;
    return x->height == y->height && x->width == y->width && x->escapement == y->escapement &&
           x->orientation == y->orientation && x->weight == y->weight && x->italic == y->italic &&
           x->underline == y->underline && x->strike_out == y->strike_out && x->char_set == y->char_set &&
           x->out_precision == y->out_precision && x->pitch_and_family == y->pitch_and_family &&
           a->quality_class == b->quality_class && a->scale_num == b->scale_num && a->scale_den == b->scale_den &&
           same_face(x->face, y->face);
}

void gdi_format_key(const GdiFontKey *key, char *out, size_t size)
{
    const RRGdiLogFont *f = &key->log;
    snprintf(out, size, "%s|%ld|%ld|%ld|%ld|%ld|%u|%u|%u|%u|%u|%u|%u|%u|%u|%ld/%ld", f->face, (long)f->height,
             (long)f->width, (long)f->escapement, (long)f->orientation, (long)f->weight, f->italic, f->underline,
             f->strike_out, f->char_set, f->out_precision, f->clip_precision, f->quality, f->pitch_and_family,
             key->quality_class, (long)key->scale_num, (long)key->scale_den);
}

bool gdi_parse_key(const char *line, GdiFontKey *key)
{
    memset(key, 0, sizeof *key);
    const char *bar = strchr(line, '|');
    if (!bar || bar == line || bar - line >= RR_GDI_FACE_BYTES) return false;
    memcpy(key->log.face, line, (size_t)(bar - line));
    long v[15], num, den;
    unsigned u[9];
    if (sscanf(bar + 1, "%ld|%ld|%ld|%ld|%ld|%u|%u|%u|%u|%u|%u|%u|%u|%u|%ld/%ld", &v[0], &v[1], &v[2], &v[3], &v[4],
               &u[0], &u[1], &u[2], &u[3], &u[4], &u[5], &u[6], &u[7], &u[8], &num, &den) != 16)
        return false;
    RRGdiLogFont *f = &key->log;
    f->height = (int32_t)v[0];
    f->width = (int32_t)v[1];
    f->escapement = (int32_t)v[2];
    f->orientation = (int32_t)v[3];
    f->weight = (int32_t)v[4];
    f->italic = (uint8_t)u[0];
    f->underline = (uint8_t)u[1];
    f->strike_out = (uint8_t)u[2];
    f->char_set = (uint8_t)u[3];
    f->out_precision = (uint8_t)u[4];
    f->clip_precision = (uint8_t)u[5];
    f->quality = (uint8_t)u[6];
    f->pitch_and_family = (uint8_t)u[7];
    key->quality_class = (uint8_t)u[8];
    key->scale_num = (int32_t)num;
    key->scale_den = (int32_t)den;
    return key->quality_class <= GDI_SYSTEM && num > 0 && den > 0;
}

static void free_realized(void)
{
    while (realized) {
        GdiRealFont *next = realized->next;
        for (int i = 0; i < 256; ++i) free(realized->cells[i]);
        free(realized->kerning);
        free(realized);
        realized = next;
    }
}

static void drop_baked(void)
{
    free(baked_index);
    baked_index = NULL;
    baked_count = 0;
    free(baked_owned);
    baked_owned = NULL;
    baked_data = NULL;
    baked_size = 0;
}

bool gdi_unpack_fonts(uint8_t **data, size_t *size)
{
    if (*size < 8 || memcmp(*data, "RR95XZ01", 8)) return true;
    if (*size <= 12) return false;
    size_t length = get32(*data + 8);
    if (length < GDI_BAKED_HEADER || length >= (64u << 20)) return false;
    uint8_t *raw = malloc(length);
    if (!raw) return false;
    uint64_t limit = 32u << 20;
    size_t input = 12, output = 0;
    if (lzma_stream_buffer_decode(&limit, 0, NULL, *data, &input, *size, raw, &output, length) != LZMA_OK ||
        input != *size || output != length) {
        free(raw);
        return false;
    }
    free(*data);
    *data = raw;
    *size = length;
    return true;
}

static bool index_baked(const uint8_t *data, size_t size)
{
    if (size < GDI_BAKED_HEADER || memcmp(data, "RR95GDIF", 8) || get32(data + 8) != GDI_BAKED_VERSION) return false;
    uint32_t count = get32(data + 12);
    if (count > 100000 || (uint64_t)GDI_BAKED_HEADER + (uint64_t)count * 4 > size) return false;
    BakedIndex *index = calloc(count ? count : 1, sizeof *index);
    if (!index) return false;
    for (uint32_t i = 0; i < count; ++i) {
        uint32_t at = get32(data + GDI_BAKED_HEADER + i * 4);
        uint32_t end = i + 1 < count ? get32(data + GDI_BAKED_HEADER + (i + 1) * 4) : (uint32_t)size;
        if (at > size || end > size || end < at || end - at < GDI_RECORD_DATA || !gdi_read_key(data + at, &index[i].key)) {
            free(index);
            return false;
        }
        index[i].record = data + at;
        index[i].size = end - at;
        uint32_t kern_at = get32(index[i].record + GDI_RECORD_KERNING), kern_count = get32(index[i].record + GDI_RECORD_KERNING + 4);
        if (kern_count && (kern_at > index[i].size || kern_count > (index[i].size - kern_at) / 4)) {
            free(index);
            return false;
        }
        for (int g = 0; g < 256; ++g) {
            const uint8_t *entry = index[i].record + GDI_RECORD_GLYPHS + g * 16;
            uint32_t offset = get32(entry + 8), bytes = get32(entry + 12);
            if (offset > index[i].size || bytes > index[i].size - offset) {
                free(index);
                return false;
            }
        }
    }
    baked_index = index;
    baked_count = count;
    baked_data = data;
    baked_size = size;
    return true;
}

bool rr_gdi_use_baked_fonts(const uint8_t *data, size_t size)
{
    free_realized();
    drop_baked();
    if (!data || !index_baked(data, size)) {
        mode = RR_GDI_FONTS_SHAREABLE;
        return false;
    }
    mode = RR_GDI_FONTS_WINDOWS;
    return true;
}

static FontFile *find_file(const char *path)
{
    for (FontFile *file = files; file; file = file->next)
        if (same_face(file->path, path)) return file;
    return NULL;
}

static FontFile *load_file(const char *path, bool shareable)
{
    FontFile *file = find_file(path);
    if (file) {
        ++file->refs;
        return file;
    }
    file = calloc(1, sizeof *file);
    if (!file) return NULL;
    snprintf(file->path, sizeof file->path, "%s", path);
    if (!read_whole(path, &file->data, &file->size) || !tt_open(&file->tt, file->data, file->size)) {
        free(file->data);
        free(file);
        return NULL;
    }
    file->refs = 1;
    file->shareable = shareable;
    file->next = files;
    files = file;
    return file;
}

int rr_gdi_add_font_file(const char *path)
{
    if (!path) return 0;
    if (load_file(path, false)) return 1;
    if (mode != RR_GDI_FONTS_WINDOWS) gdi_log("fonts: cannot read %s", path);
    return mode == RR_GDI_FONTS_WINDOWS ? 1 : 0;
}

bool rr_gdi_remove_font_file(const char *path)
{
    FontFile **link = &files;
    for (; *link; link = &(*link)->next) {
        if (!same_face((*link)->path, path)) continue;
        FontFile *file = *link;
        if (--file->refs > 0) return true;
        *link = file->next;
        for (GdiRealFont *font = realized; font; font = font->next)
            if (font->file == file) font->file = NULL;
        free(file->data);
        free(file);
        return true;
    }
    return mode == RR_GDI_FONTS_WINDOWS;
}

void rr_gdi_fonts_reset(void)
{
    free_realized();
    drop_baked();
    while (files) {
        FontFile *next = files->next;
        free(files->data);
        free(files);
        files = next;
    }
    for (size_t i = 0; i < missing_count; ++i) free(missing_seen[i]);
    free(missing_seen);
    missing_seen = NULL;
    missing_count = 0;
    missing_file[0] = 0;
    mode = RR_GDI_FONTS_SHAREABLE;
}

RRGdiFontMode rr_gdi_font_mode(RRGdiFontMode wanted, const char *baked_path, const char *shareable_folder,
                               const char *missing_path)
{
    free_realized();
    drop_baked();
    mode = RR_GDI_FONTS_SHAREABLE;
    snprintf(missing_file, sizeof missing_file, "%s", missing_path ? missing_path : "");
    if (shareable_folder) {
        for (size_t i = 0; i < sizeof shareable_names / sizeof shareable_names[0]; ++i) {
            char path[300];
            size_t length = strlen(shareable_folder);
            const char *slash = length && shareable_folder[length - 1] != '/' && shareable_folder[length - 1] != '\\' ? "/" : "";
            snprintf(path, sizeof path, "%s%s%s", shareable_folder, slash, shareable_names[i]);
            if (!find_file(path) && !load_file(path, true)) gdi_log("fonts: shareable font missing: %s", path);
        }
    }
    if (wanted == RR_GDI_FONTS_WINDOWS) {
        uint8_t *data = NULL;
        size_t size = 0;
        if (baked_path && read_whole(baked_path, &data, &size) &&
            gdi_unpack_fonts(&data, &size) && index_baked(data, size)) {
            baked_owned = data;
            mode = RR_GDI_FONTS_WINDOWS;
            gdi_log("fonts: windows mode, %zu baked fonts from %s", baked_count, baked_path);
        } else {
            free(data);
            gdi_log("fonts: no usable baked font file at %s, using shareable fonts", baked_path ? baked_path : "(none)");
        }
    }
    if (mode == RR_GDI_FONTS_SHAREABLE) gdi_log("fonts: shareable mode");
    return mode;
}

RRGdiFontMode rr_gdi_font_mode_in_use(void) { return mode; }

static void note_missing(const GdiFontKey *key)
{
    char line[256];
    gdi_format_key(key, line, sizeof line);
    for (size_t i = 0; i < missing_count; ++i)
        if (!strcmp(missing_seen[i], line)) return;
    char **grown = realloc(missing_seen, (missing_count + 1) * sizeof *grown);
    if (!grown) return;
    missing_seen = grown;
    missing_seen[missing_count] = malloc(strlen(line) + 1);
    if (!missing_seen[missing_count]) return;
    strcpy(missing_seen[missing_count++], line);
    gdi_log("fonts: not in the baked file, drawn with shareable fonts: %s", line);
    if (missing_file[0]) {
        FILE *out = fopen(missing_file, "a");
        if (out) {
            fprintf(out, "%s\n", line);
            fclose(out);
        }
    }
}

static const FontFile *shareable_file(const char *name)
{
    for (const FontFile *file = files; file; file = file->next) {
        const char *base = strrchr(file->path, '/');
        const char *back = strrchr(file->path, '\\');
        if (back > base) base = back;
        base = base ? base + 1 : file->path;
        if (file->shareable && same_face(base, name)) return file;
    }
    return NULL;
}

static bool face_is(const char *face, const char *const *names)
{
    for (; *names; ++names)
        if (same_face(face, *names)) return true;
    return false;
}

static const FontFile *pick_source(const RRGdiLogFont *log, int *symbols)
{
    *symbols = SYMBOL_NONE;
    static const char *const wingdings[] = {"Wingdings", NULL};
    if (face_is(log->face, wingdings) || log->char_set == RR_GDI_SYMBOL_CHARSET) {
        *symbols = SYMBOL_ARROWS;
        return NULL;
    }
    for (const FontFile *file = files; file; file = file->next) {
        if (file->shareable) continue;
        char full[100];
        snprintf(full, sizeof full, "%s %s", file->tt.family, file->tt.subfamily);
        if (same_face(file->tt.family, log->face) || same_face(full, log->face)) return file;
    }
    static const char *const mono[] = {"Courier New", "New Courier", "New Courier Bold", "Courier", "Fixedsys",
                                       "Terminal", "Lucida Console", "Consolas", NULL};
    bool bold = log->weight >= 600;
    const FontFile *file = NULL;
    if (face_is(log->face, mono) || ((log->pitch_and_family & 3) == 1 && !face_is(log->face, (const char *const[]){"Arial", NULL})))
        file = shareable_file(bold ? "LiberationMono-Bold.ttf" : "LiberationMono-Regular.ttf");
    if (!file) file = shareable_file(bold ? "LiberationSans-Bold.ttf" : "LiberationSans-Regular.ttf");
    if (!file) file = shareable_file("LiberationSans-Regular.ttf");
    return file;
}

static int round_half_up(double value) { return (int)floor(value + 0.5); }

static void logical_metrics(GdiRealFont *font)
{
    font->logical_tm = font->tm;
    if (font->key.scale_num != font->key.scale_den) {
        const RRGdiTextMetrics *tm = &font->tm;
        RRGdiTextMetrics *l = &font->logical_tm;
        double back = (double)font->key.scale_den / font->key.scale_num;
        l->height = round_half_up(tm->height * back);
        l->ascent = round_half_up(tm->ascent * back);
        l->descent = l->height - l->ascent;
        l->internal_leading = round_half_up(tm->internal_leading * back);
        l->external_leading = round_half_up(tm->external_leading * back);
        l->ave_char_width = round_half_up(tm->ave_char_width * back);
        l->max_char_width = round_half_up(tm->max_char_width * back);
    }
}

static void symbol_metrics(GdiRealFont *font)
{
    const RRGdiLogFont *log = &font->key.log;
    int ppem = gdi_symbol_ppem(log->height, font->key.scale_num, font->key.scale_den);
    GdiSymbolSize size;
    gdi_symbol_size(ppem, &size);
    RRGdiTextMetrics *tm = &font->tm;
    memset(tm, 0, sizeof *tm);
    font->ppem = ppem;
    font->scale_x = font->scale_y = ppem / 1000.0;
    tm->ascent = size.ascent;
    tm->descent = size.descent;
    tm->height = size.ascent + size.descent;
    tm->internal_leading = tm->height > ppem ? tm->height - ppem : 0;
    tm->ave_char_width = size.ave_char_width;
    tm->max_char_width = size.max_char_width;
    tm->weight = log->weight ? log->weight : 400;
    tm->digitized_aspect_x = tm->digitized_aspect_y = 96;
    tm->first_char = 30;
    tm->last_char = 255;
    tm->default_char = 31;
    tm->break_char = 32;
    tm->italic = log->italic;
    tm->underlined = log->underline;
    tm->struck_out = log->strike_out;
    tm->pitch_and_family = 7;
    tm->char_set = RR_GDI_SYMBOL_CHARSET;
    for (int c = 0; c < 256; ++c) {
        font->advance[c] = (int16_t)(c < 0x20 && c != 1 ? 0 : gdi_symbol_advance(&size, (uint8_t)c));
        font->extent[c] = (int16_t)gdi_symbol_advance(&size, (uint8_t)c);
    }
    logical_metrics(font);
}

static void shareable_metrics(GdiRealFont *font)
{
    if (font->symbols) {
        symbol_metrics(font);
        return;
    }
    const RRGdiLogFont *log = &font->key.log;
    double scale = (double)font->key.scale_num / font->key.scale_den;
    double height = log->height * scale;
    RRGdiTextMetrics *tm = &font->tm;
    memset(tm, 0, sizeof *tm);
    double upem = 1000, win_ascent = 880, win_descent = 120, avg = 820, max_width = 1000, gap = 0;
    if (font->file) {
        const TtFont *tt = &font->file->tt;
        upem = tt->units_per_em;
        win_ascent = tt->win_ascent;
        win_descent = tt->win_descent;
        avg = tt->x_avg_char_width;
        max_width = tt->advance_max;
        double hhea_total = tt->hhea_ascender - tt->hhea_descender;
        gap = tt->hhea_line_gap - ((win_ascent + win_descent) - hhea_total);
        if (gap < 0) gap = 0;
    }
    if (height > 0) height = round_half_up(height);
    double cell = win_ascent + win_descent;
    double ppem = height > 0 ? round_half_up(height * upem / cell) : height < 0 ? -height : 12 * scale;
    /* Match the Arial Bold substitution on the splash by fitting the em and line gap. */
    bool splash = height > 0 && font->file && font->file->shareable && same_face(log->face, "Arial Narrow");
    if (splash) ppem = floor(height * upem / (cell + gap));
    if (ppem < 1) ppem = 1;
    font->ppem = ppem;
    font->scale_y = ppem / upem;
    font->scale_x = font->scale_y;
    double metric_scale = height > 0 ? height / cell : font->scale_y;
    tm->ascent = round_half_up(win_ascent * metric_scale);
    tm->descent = round_half_up(win_descent * metric_scale);
    tm->height = tm->ascent + tm->descent;
    tm->internal_leading = tm->height - round_half_up(ppem);
    if (tm->internal_leading < 0) tm->internal_leading = 0;
    tm->external_leading = round_half_up(gap * font->scale_y);
    tm->ave_char_width = round_half_up(avg * font->scale_x);
    tm->max_char_width = round_half_up(max_width * font->scale_x);
    bool bold_face = font->file && font->file->tt.weight_class >= 600;
    font->embolden = log->weight >= 600 && !bold_face ? 1 : 0;
    tm->weight = log->weight ? log->weight : 400;
    tm->overhang = 0;
    tm->digitized_aspect_x = tm->digitized_aspect_y = 96;
    tm->first_char = 30;
    tm->last_char = 255;
    tm->default_char = 31;
    tm->break_char = 32;
    tm->italic = log->italic;
    tm->underlined = log->underline;
    tm->struck_out = log->strike_out;
    tm->pitch_and_family = (uint8_t)((log->pitch_and_family & 0xf0) | 0x06 | ((log->pitch_and_family & 3) == 1 ? 0 : 1));
    tm->char_set = log->char_set;
    if (height > 0 && !splash && font->file && !tt_has_device_advances(&font->file->tt, (int)ppem))
        font->scale_x = font->scale_y = height / cell;
    /* Keep the fallback face's natural proportions unless GDI requests a width. */
    bool explicit_width = log->width > 0 && avg > 0;
    if (explicit_width) {
        font->scale_x = log->width * scale / avg;
        tm->ave_char_width = round_half_up(avg * font->scale_x);
        tm->max_char_width = round_half_up(max_width * font->scale_x);
    }
    for (int c = 0; c < 256; ++c) {
        int advance;
        if (font->file) {
            uint16_t glyph = tt_glyph(&font->file->tt, (uint8_t)c);
            int device = ppem == floor(ppem) && !explicit_width ? tt_device_advance(&font->file->tt, glyph, (int)ppem) : -1;
            advance = device >= 0 ? device : round_half_up(tt_advance(&font->file->tt, glyph) * font->scale_x);
        } else {
            advance = tm->ave_char_width;
        }
        font->advance[c] = (int16_t)(advance + font->embolden);
        font->extent[c] = font->advance[c];
        if (c < 0x20 && c != 1) font->advance[c] = 0;
    }
    if (font->embolden) tm->ave_char_width += 1;
    if (font->file && font->file->tt.positioning && font->file->tt.kern_count) {
        font->kerning = calloc(65536, 1);
        uint16_t glyphs[256];
        for (int c = 0; c < 256; ++c) glyphs[c] = tt_glyph(&font->file->tt, (uint8_t)c);
        for (int a = 0x20; font->kerning && a < 256; ++a)
            for (int b = 0x20; b < 256; ++b) {
                int value = tt_kerning(&font->file->tt, glyphs[a], glyphs[b]);
                if (value) font->kerning[a << 8 | b] = (int8_t)round_half_up(value * font->scale_x);
            }
    }
    logical_metrics(font);
}

static void baked_metrics(GdiRealFont *font)
{
    const uint8_t *record = font->baked->record;
    gdi_read_metrics(record + GDI_RECORD_TM, &font->tm);
    gdi_read_metrics(record + GDI_RECORD_LOGICAL_TM, &font->logical_tm);
    for (int c = 0; c < 256; ++c) {
        font->advance[c] = (int16_t)get16(record + GDI_RECORD_ADVANCE + c * 2);
        font->extent[c] = (int16_t)get16(record + GDI_RECORD_EXTENT + c * 2);
        font->overhang[c][0] = (int8_t)record[GDI_RECORD_OVERHANG + c * 2];
        font->overhang[c][1] = (int8_t)record[GDI_RECORD_OVERHANG + c * 2 + 1];
    }
    uint32_t offset = get32(record + GDI_RECORD_KERNING), count = get32(record + GDI_RECORD_KERNING + 4);
    if (count && offset <= font->baked->size && count <= (font->baked->size - offset) / 4) {
        font->kerning = calloc(65536, 1);
        for (uint32_t i = 0; font->kerning && i < count; ++i) {
            const uint8_t *pair = record + offset + i * 4;
            font->kerning[pair[0] << 8 | pair[1]] = (int8_t)pair[2];
        }
    }
}

const GdiRealFont *gdi_realize(const GdiFontKey *key)
{
    for (GdiRealFont *font = realized; font; font = font->next)
        if (gdi_same_key(&font->key, key)) return font;
    GdiRealFont *font = calloc(1, sizeof *font);
    if (!font) return NULL;
    font->key = *key;
    font->gray = key->quality_class != GDI_MONO;
    if (mode == RR_GDI_FONTS_WINDOWS && !gdi_game_face(key->log.face)) {
        for (size_t i = 0; i < baked_count; ++i)
            if (gdi_same_key(&baked_index[i].key, key)) {
                font->baked = &baked_index[i];
                break;
            }
        if (!font->baked) note_missing(key);
    }
    if (font->baked) {
        baked_metrics(font);
    } else {
        font->file = pick_source(&key->log, &font->symbols);
        shareable_metrics(font);
    }
    font->next = realized;
    realized = font;
    return font;
}

const RRGdiTextMetrics *gdi_font_metrics(const GdiRealFont *font) { return &font->tm; }
const RRGdiTextMetrics *gdi_font_logical_metrics(const GdiRealFont *font) { return &font->logical_tm; }
int gdi_font_advance(const GdiRealFont *font, uint8_t ch) { return font->advance[ch]; }
int gdi_font_extent(const GdiRealFont *font, uint8_t ch) { return font->extent[ch]; }
int gdi_font_kerning(const GdiRealFont *font, uint8_t left, uint8_t right)
{
    return font->kerning ? font->kerning[left << 8 | right] : 0;
}
bool gdi_font_gray(const GdiRealFont *font) { return font->gray; }

void gdi_font_overhang(const GdiRealFont *font, uint8_t ch, int *left, int *right)
{
    if (font->baked) {
        *left = font->overhang[ch][0];
        *right = font->overhang[ch][1];
        return;
    }
    const GdiGlyph *glyph = gdi_font_glyph(font, ch);
    *left = glyph->width && glyph->left < 0 ? glyph->left : 0;
    int beyond = glyph->left + glyph->width - font->advance[ch];
    *right = glyph->width && beyond > 0 ? beyond : 0;
}

static bool baked_glyph(GdiRealFont *font, uint8_t ch)
{
    const uint8_t *entry = font->baked->record + GDI_RECORD_GLYPHS + ch * 16;
    GdiGlyph *glyph = &font->glyphs[ch];
    glyph->left = (int16_t)get16(entry);
    glyph->top = (int16_t)get16(entry + 2);
    glyph->width = get16(entry + 4);
    glyph->height = get16(entry + 6);
    size_t count = (size_t)glyph->width * glyph->height;
    if (!count) return true;
    uint8_t *cells = malloc(count);
    if (!cells) return false;
    uint32_t offset = get32(entry + 8), bytes = get32(entry + 12);
    if (!gdi_decode_cells(font->baked->record + offset, bytes, cells, count)) {
        free(cells);
        glyph->width = glyph->height = 0;
        return false;
    }
    font->cells[ch] = cells;
    glyph->levels = cells;
    return true;
}

static void shareable_glyph(GdiRealFont *font, uint8_t ch)
{
    GdiGlyph *glyph = &font->glyphs[ch];
    TtOutline outline = {0};
    bool ok, one_bit = false;
    if (font->symbols) ok = gdi_symbol_outline((int)font->ppem, font->gray, font->tm.ascent, ch, &outline, &one_bit);
    else if (font->file) ok = tt_outline(&font->file->tt, tt_glyph(&font->file->tt, ch), font->scale_x, font->scale_y,
                                       font->key.log.italic && !font->file->tt.italic ? 0.2 : 0, &outline);
    else ok = false;
    if (!ok || !outline.count) {
        tt_outline_free(&outline);
        return;
    }
    double minx = outline.edges[0].x0, maxx = minx, miny = outline.edges[0].y0, maxy = miny;
    for (int i = 0; i < outline.count; ++i) {
        const TtEdge *e = &outline.edges[i];
        double xs[2] = {e->x0, e->x1}, ys[2] = {e->y0, e->y1};
        for (int k = 0; k < 2; ++k) {
            if (xs[k] < minx) minx = xs[k];
            if (xs[k] > maxx) maxx = xs[k];
            if (ys[k] < miny) miny = ys[k];
            if (ys[k] > maxy) maxy = ys[k];
        }
    }
    int ascent = font->tm.ascent;
    int left = (int)floor(minx), right = (int)ceil(maxx) + font->embolden;
    int top = (int)floor(miny + ascent), bottom = (int)ceil(maxy + ascent);
    int width = right - left, height = bottom - top;
    if (width <= 0 || height <= 0 || width > 4096 || height > 4096) {
        tt_outline_free(&outline);
        return;
    }
    int samples = font->gray && !one_bit ? 4 : 1;
    uint8_t *cells = malloc((size_t)width * height);
    if (cells) {
        tt_rasterize(&outline, -left, ascent - top, width, height, samples, cells);
        if (font->gray && one_bit)
            for (size_t i = 0; i < (size_t)width * height; ++i) cells[i] = cells[i] ? 15 : 0;
        else if (font->gray)
            for (size_t i = 0; i < (size_t)width * height; ++i) cells[i] = cells[i] >= 2 ? (uint8_t)(cells[i] - 1) : 0;
        if (font->embolden)
            for (int y = 0; y < height; ++y)
                for (int x = width - 1; x > 0; --x) {
                    uint8_t *cell = &cells[(size_t)y * width + x];
                    if (cell[-1] > *cell) *cell = cell[-1];
                }
        for (size_t i = 0; i < (size_t)width * height; ++i)
            if (cells[i] > 15) cells[i] = 15;
        glyph->left = (int16_t)left;
        glyph->top = (int16_t)top;
        glyph->width = (uint16_t)width;
        glyph->height = (uint16_t)height;
        glyph->levels = cells;
        font->cells[ch] = cells;
    }
    tt_outline_free(&outline);
}

const GdiGlyph *gdi_font_glyph(const GdiRealFont *constant, uint8_t ch)
{
    GdiRealFont *font = (GdiRealFont *)constant;
    if (!font->ready[ch]) {
        font->ready[ch] = true;
        if (font->baked) baked_glyph(font, ch);
        else shareable_glyph(font, ch);
    }
    return &font->glyphs[ch];
}
