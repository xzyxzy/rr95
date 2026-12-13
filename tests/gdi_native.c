#include "../src/compat/gdi_fonts.h"
#include "../src/compat/gdi_truetype.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)

enum { W = 120, H = 60 };

static void put16(uint8_t *out, uint16_t v) { out[0] = (uint8_t)v; out[1] = (uint8_t)(v >> 8); }
static void put32(uint8_t *out, uint32_t v) { put16(out, (uint16_t)v); put16(out + 2, (uint16_t)(v >> 16)); }

static int advance_of(int c) { return c == ' ' ? 4 : c == 'i' ? 2 : c < 0x20 ? 0 : 6; }

/* A 10-pixel test font: every printable character is a solid 5x7 box (1x7 for i), with a kern of -1
 * between A and V. */
static size_t make_record(uint8_t *record, size_t capacity, uint8_t quality_class)
{
    GdiFontKey key;
    memset(&key, 0, sizeof key);
    strcpy(key.log.face, "Test");
    key.log.height = 10;
    key.quality_class = quality_class;
    key.scale_num = key.scale_den = 1;
    memset(record, 0, capacity);
    gdi_write_key(record, &key);
    RRGdiTextMetrics tm = {10, 8, 2, 0, 1, 5, 6, 400, 0, 96, 96, 32, 255, 31, 32, 0, 0, 0, 0x27, 0};
    gdi_write_metrics(record + GDI_RECORD_TM, &tm);
    gdi_write_metrics(record + GDI_RECORD_LOGICAL_TM, &tm);
    size_t at = GDI_RECORD_DATA;
    uint8_t cells[35];
    for (int c = 0; c < 256; ++c) {
        put16(record + GDI_RECORD_ADVANCE + c * 2, (uint16_t)advance_of(c));
        put16(record + GDI_RECORD_EXTENT + c * 2, (uint16_t)(c < 0x20 ? 6 : advance_of(c)));
        if (c <= 0x20 || c == 0x7f) continue;
        int width = c == 'i' ? 1 : 5;
        memset(cells, quality_class == GDI_MONO ? 1 : 15, sizeof cells);
        size_t bytes = gdi_encode_cells(cells, (size_t)width * 7, record + at);
        uint8_t *entry = record + GDI_RECORD_GLYPHS + c * 16;
        put16(entry, 0);
        put16(entry + 2, 1);
        put16(entry + 4, (uint16_t)width);
        put16(entry + 6, 7);
        put32(entry + 8, (uint32_t)at);
        put32(entry + 12, (uint32_t)bytes);
        at += bytes;
    }
    put32(record + GDI_RECORD_KERNING, (uint32_t)at);
    put32(record + GDI_RECORD_KERNING + 4, 1);
    record[at] = 'A';
    record[at + 1] = 'V';
    record[at + 2] = (uint8_t)(int8_t)-1;
    return at + 4;
}

static uint8_t file[2 * 16384];
static size_t file_size;

static void build_file(void)
{
    static uint8_t mono[16384], gray[16384];
    size_t a = make_record(mono, sizeof mono, GDI_MONO), b = make_record(gray, sizeof gray, GDI_GRAY);
    memcpy(file, "RR95GDIF", 8);
    put32(file + 8, GDI_BAKED_VERSION);
    put32(file + 12, 2);
    put32(file + 16, 24);
    put32(file + 20, (uint32_t)(24 + a));
    memcpy(file + 24, mono, a);
    memcpy(file + 24 + a, gray, b);
    file_size = 24 + a + b;
}

typedef struct Canvas {
    RRGdiObject *dc, *bitmap, *font;
    uint8_t *bits;
    int bpp;
} Canvas;

static Canvas canvas(int bpp)
{
    Canvas c = {0};
    uint8_t colors[256][4];
    memset(colors, 0, sizeof colors);
    for (int i = 0; i < 256; ++i) colors[i][0] = colors[i][1] = colors[i][2] = (uint8_t)i;
    void *bits = NULL;
    c.dc = rr_gdi_create_dc();
    c.bitmap = rr_gdi_create_dib(W, -H, (uint16_t)bpp, NULL, &colors[0][0], 256, &bits);
    c.bits = bits;
    c.bpp = bpp;
    rr_gdi_select(c.dc, c.bitmap);
    RRGdiLogFont log;
    memset(&log, 0, sizeof log);
    strcpy(log.face, "test");
    log.height = 10;
    log.quality = bpp == 32 ? RR_GDI_ANTIALIASED_QUALITY : 0;
    c.font = rr_gdi_create_font(&log);
    rr_gdi_select(c.dc, c.font);
    rr_gdi_set_bk_mode(c.dc, RR_GDI_TRANSPARENT);
    rr_gdi_set_text_color(c.dc, 0xffffff);
    return c;
}

static void release(Canvas *c)
{
    CHECK(rr_gdi_delete_dc(c->dc));
    CHECK(rr_gdi_delete_object(c->bitmap));
    CHECK(rr_gdi_delete_object(c->font));
}

static uint32_t pixel(const Canvas *c, int x, int y)
{
    if (c->bpp == 8) return c->bits[y * W + x];
    const uint8_t *p = c->bits + (y * W + x) * 4;
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static int first_lit_x(const Canvas *c, int y)
{
    for (int x = 0; x < W; ++x)
        if (pixel(c, x, y)) return x;
    return -1;
}

static int last_lit_x(const Canvas *c, int y)
{
    for (int x = W - 1; x >= 0; --x)
        if (pixel(c, x, y)) return x;
    return -1;
}

static int lit_rows(const Canvas *c)
{
    int rows = 0;
    for (int y = 0; y < H; ++y) rows += first_lit_x(c, y) >= 0;
    return rows;
}

static void clear(Canvas *c) { memset(c->bits, 0, (size_t)W * H * (c->bpp / 8)); }

static void test_cells(void)
{
    uint8_t cells[300], back[300], coded[300];
    for (int i = 0; i < 300; ++i) cells[i] = (uint8_t)((i / 7 + i % 3) & 15);
    size_t n = gdi_encode_cells(cells, sizeof cells, coded);
    CHECK(n == gdi_encode_cells(cells, sizeof cells, NULL));
    CHECK(gdi_decode_cells(coded, n, back, sizeof back) && !memcmp(cells, back, sizeof cells));
    CHECK(!gdi_decode_cells(coded, n, back, sizeof back - 1));
    CHECK(!gdi_decode_cells(coded, n - 1, back, sizeof back));
    GdiFontKey key, parsed;
    memset(&key, 0, sizeof key);
    CHECK(gdi_game_face("badloc"));
    CHECK(gdi_game_face("Futura Condensed Regular"));
    CHECK(gdi_game_face("Futura Condensed Demi Regular"));
    CHECK(gdi_game_face("Futura Condensed Bold"));
    CHECK(!gdi_game_face("Arial Narrow"));
    CHECK(!gdi_game_face("Wingdings"));
    strcpy(key.log.face, "Futura Condensed Bold");
    key.log.height = -36;
    key.log.weight = 700;
    key.quality_class = GDI_GRAY;
    key.scale_num = 9;
    key.scale_den = 4;
    char line[256];
    gdi_format_key(&key, line, sizeof line);
    CHECK(gdi_parse_key(line, &parsed) && gdi_same_key(&key, &parsed));
    CHECK(!gdi_parse_key("no bars here", &parsed));
    CHECK(!gdi_parse_key("Face|1|2", &parsed));
}

static void test_broken_files(void)
{
    CHECK(rr_gdi_use_baked_fonts(file, file_size));
    CHECK(!rr_gdi_use_baked_fonts(file, 0));
    for (size_t cut = 1; cut < file_size; cut += 97) CHECK(!rr_gdi_use_baked_fonts(file, cut));
    uint8_t *copy = malloc(file_size);
    memcpy(copy, file, file_size);
    put32(copy + 12, 0x7fffffff);
    CHECK(!rr_gdi_use_baked_fonts(copy, file_size));
    memcpy(copy, file, file_size);
    put32(copy + 20, (uint32_t)file_size + 10);
    CHECK(!rr_gdi_use_baked_fonts(copy, file_size));
    memcpy(copy, file, file_size);
    put32(copy + 24 + GDI_RECORD_GLYPHS + 'A' * 16 + 12, 0xfffffff0u);
    CHECK(!rr_gdi_use_baked_fonts(copy, file_size));
    memcpy(copy, file, file_size);
    put32(copy + 24 + GDI_RECORD_KERNING + 4, 0x40000000u);
    CHECK(!rr_gdi_use_baked_fonts(copy, file_size));
    memcpy(copy, file, file_size);
    memcpy(copy, "RR95GDIX", 8);
    CHECK(!rr_gdi_use_baked_fonts(copy, file_size));
    uint32_t seed = 1;
    for (int round = 0; round < 300; ++round) {
        memcpy(copy, file, file_size);
        for (int flips = 0; flips < 8; ++flips) {
            seed = seed * 1103515245u + 12345u;
            copy[(seed >> 8) % file_size] ^= (uint8_t)(seed >> 3);
        }
        if (!rr_gdi_use_baked_fonts(copy, file_size)) continue;
        Canvas c = canvas(8);
        RRGdiRect r = {0, 0, W, H};
        rr_gdi_draw_text(c.dc, "Garbled AV text\twith tabs\nand lines", -1, &r, RR_GDI_DT_WORDBREAK | RR_GDI_DT_EXPANDTABS, NULL);
        release(&c);
    }
    free(copy);
    CHECK(rr_gdi_use_baked_fonts(file, file_size));
}

static void test_text_out(void)
{
    Canvas c = canvas(8);
    RRGdiSize size;
    CHECK(rr_gdi_text_extent(c.dc, "AiV", 3, &size) && size.cx == 14 && size.cy == 10);
    CHECK(rr_gdi_text_extent(c.dc, "A\tV", 3, &size) && size.cx == 18);
    clear(&c);
    CHECK(rr_gdi_text_out(c.dc, 10, 5, "AV", 2));
    CHECK(first_lit_x(&c, 6) == 10 && last_lit_x(&c, 6) == 20 && !pixel(&c, 10, 5) && pixel(&c, 10, 6) == 255);
    clear(&c);
    rr_gdi_set_text_align(c.dc, RR_GDI_TA_CENTER);
    rr_gdi_text_out(c.dc, 50, 5, "AA", 2);
    CHECK(first_lit_x(&c, 6) == 44);
    clear(&c);
    rr_gdi_set_text_align(c.dc, RR_GDI_TA_RIGHT | RR_GDI_TA_BASELINE);
    rr_gdi_text_out(c.dc, 50, 20, "AA", 2);
    CHECK(first_lit_x(&c, 13) == 38 && first_lit_x(&c, 12) < 0);
    rr_gdi_set_text_align(c.dc, 0);
    clear(&c);
    rr_gdi_set_bk_mode(c.dc, RR_GDI_OPAQUE);
    rr_gdi_set_bk_color(c.dc, 0x404040);
    rr_gdi_text_out(c.dc, 0, 0, "A A", 3);
    CHECK(pixel(&c, 15, 0) == 0x40 && pixel(&c, 16, 0) == 0 && pixel(&c, 7, 3) == 0x40 && pixel(&c, 0, 3) == 255);
    release(&c);
}

static int draw(Canvas *c, const char *text, RRGdiRect rect, uint32_t format, RRGdiDrawTextParams *params)
{
    clear(c);
    return rr_gdi_draw_text(c->dc, text, -1, &rect, format, params);
}

static void test_draw_text(void)
{
    Canvas c = canvas(8);
    CHECK(draw(&c, "AA", (RRGdiRect){10, 0, 50, 20}, 0, NULL) == 10 && first_lit_x(&c, 1) == 10);
    CHECK(draw(&c, "AA", (RRGdiRect){10, 0, 50, 20}, RR_GDI_DT_CENTER, NULL) == 10 && first_lit_x(&c, 1) == 24);
    CHECK(draw(&c, "AA", (RRGdiRect){10, 0, 50, 20}, RR_GDI_DT_RIGHT, NULL) == 10 && last_lit_x(&c, 1) == 48);
    draw(&c, "AA", (RRGdiRect){0, 0, 50, 30}, RR_GDI_DT_SINGLELINE | RR_GDI_DT_VCENTER, NULL);
    CHECK(first_lit_x(&c, 11) == 0 && first_lit_x(&c, 10) < 0);
    draw(&c, "AA", (RRGdiRect){0, 0, 50, 30}, RR_GDI_DT_SINGLELINE | RR_GDI_DT_BOTTOM, NULL);
    CHECK(first_lit_x(&c, 21) == 0 && first_lit_x(&c, 20) < 0);
    draw(&c, "AAAAAAAAAAAA", (RRGdiRect){-25, 0, 20, 20}, RR_GDI_DT_SINGLELINE | RR_GDI_DT_CENTER, NULL);
    CHECK(first_lit_x(&c, 1) == 0 && last_lit_x(&c, 1) == 19);
    RRGdiRect r = {0, 0, 40, 100};
    CHECK(rr_gdi_draw_text(c.dc, "AAA AAA AAA", -1, &r, RR_GDI_DT_WORDBREAK | RR_GDI_DT_CALCRECT, NULL) == 20);
    CHECK(r.right == 40 && r.bottom == 20);
    r = (RRGdiRect){0, 0, 10, 100};
    CHECK(rr_gdi_draw_text(c.dc, "AA AAAA A", -1, &r, RR_GDI_DT_WORDBREAK | RR_GDI_DT_CALCRECT, NULL) == 30 && r.right == 24);
    r = (RRGdiRect){0, 0, 10, 100};
    CHECK(draw(&c, "AA AAAA A", r, RR_GDI_DT_WORDBREAK, NULL) == 30);
    r = (RRGdiRect){0, 0, 100, 100};
    CHECK(rr_gdi_draw_text(c.dc, "AA\n", -1, &r, RR_GDI_DT_CALCRECT, NULL) == 20 && r.bottom == 20);
    r = (RRGdiRect){0, 0, 100, 100};
    CHECK(rr_gdi_draw_text(c.dc, "AV", -1, &r, RR_GDI_DT_CALCRECT | RR_GDI_DT_SINGLELINE, NULL) == 10 && r.right == 11);
    r = (RRGdiRect){0, 0, 100, 100};
    CHECK(rr_gdi_draw_text(c.dc, "AA", 0, &r, RR_GDI_DT_CALCRECT, NULL) == 0);
    draw(&c, "A&A", (RRGdiRect){0, 0, 100, 20}, 0, NULL);
    CHECK(last_lit_x(&c, 1) == 10 && pixel(&c, 6, 9) == 255 && pixel(&c, 11, 9) == 255 && !pixel(&c, 12, 9));
    draw(&c, "A&&A&", (RRGdiRect){0, 0, 100, 20}, 0, NULL);
    CHECK(last_lit_x(&c, 1) == 16 && !pixel(&c, 6, 9));
    draw(&c, "A&A", (RRGdiRect){0, 0, 100, 20}, RR_GDI_DT_NOPREFIX, NULL);
    CHECK(last_lit_x(&c, 1) == 16);
    draw(&c, "A\tA", (RRGdiRect){0, 0, 100, 20}, RR_GDI_DT_EXPANDTABS, NULL);
    CHECK(first_lit_x(&c, 1) == 0 && pixel(&c, 40, 1) && !pixel(&c, 39, 1));
    RRGdiDrawTextParams params = {2, 3, 0, 0};
    draw(&c, "A\tA", (RRGdiRect){0, 0, 100, 20}, RR_GDI_DT_EXPANDTABS | RR_GDI_DT_TABSTOP, &params);
    CHECK(first_lit_x(&c, 1) == 3 && pixel(&c, 13, 1) && !pixel(&c, 12, 1));
    draw(&c, "AAAAAAAAAAAA", (RRGdiRect){0, 0, 40, 20}, RR_GDI_DT_SINGLELINE | RR_GDI_DT_END_ELLIPSIS, NULL);
    CHECK(last_lit_x(&c, 1) <= 39 && pixel(&c, 30, 1));
    draw(&c, "AA\\AAAAAAAAAA\\AA", (RRGdiRect){0, 0, 40, 20}, RR_GDI_DT_SINGLELINE | RR_GDI_DT_PATH_ELLIPSIS, NULL);
    CHECK(pixel(&c, 0, 1) == 255 && last_lit_x(&c, 1) == 34);
    draw(&c, "AAAAAAAAAA", (RRGdiRect){0, 0, 40, 20}, RR_GDI_DT_SINGLELINE, NULL);
    CHECK(last_lit_x(&c, 1) == 39);
    draw(&c, "AAAAAAAAAA", (RRGdiRect){0, 0, 40, 20}, RR_GDI_DT_SINGLELINE | RR_GDI_DT_NOCLIP, NULL);
    CHECK(last_lit_x(&c, 1) == 58);
    CHECK(draw(&c, "AAA AAA AAA AAA", (RRGdiRect){0, 0, 30, 15}, RR_GDI_DT_WORDBREAK, NULL) == 20 && lit_rows(&c) == 11);
    draw(&c, "AAAA:AA", (RRGdiRect){0, 0, 40, 20}, RR_GDI_DT_SINGLELINE | RR_GDI_DT_PATH_ELLIPSIS, NULL);
    CHECK(last_lit_x(&c, 1) == 34);
    draw(&c, "AAAA AAA", (RRGdiRect){0, 0, 40, 20}, RR_GDI_DT_SINGLELINE | RR_GDI_DT_PATH_ELLIPSIS, NULL);
    CHECK(last_lit_x(&c, 1) == 38 && pixel(&c, 0, 1) == 255);
    draw(&c, "AA\nBB\nCC", (RRGdiRect){0, 0, 60, 15}, RR_GDI_DT_PATH_ELLIPSIS, NULL);
    CHECK(last_lit_x(&c, 11) == 22);
    draw(&c, "AA\nBB\nCC", (RRGdiRect){0, 0, 60, 15}, 0, NULL);
    CHECK(last_lit_x(&c, 11) == 10);
    rr_gdi_set_bk_mode(c.dc, RR_GDI_OPAQUE);
    rr_gdi_set_bk_color(c.dc, 0x404040);
    CHECK(draw(&c, "AAAA BBBB", (RRGdiRect){0, 0, 26, 40}, RR_GDI_DT_WORDBREAK | RR_GDI_DT_RIGHT, NULL) == 30);
    CHECK(pixel(&c, 1, 0) == 0 && pixel(&c, 2, 0) == 0x40 && lit_rows(&c) == 20 && pixel(&c, 2, 20) == 0x40 && !pixel(&c, 10, 15));
    draw(&c, "AAAA BBBB", (RRGdiRect){0, 0, 30, 30}, RR_GDI_DT_WORDBREAK | RR_GDI_DT_RIGHT, NULL);
    CHECK(pixel(&c, 5, 10) == 0 && pixel(&c, 6, 10) == 0x40);
    rr_gdi_set_bk_mode(c.dc, RR_GDI_TRANSPARENT);
    release(&c);
}

static void test_clipping(void)
{
    Canvas c = canvas(8);
    rr_gdi_save(c.dc);
    CHECK(rr_gdi_intersect_clip(c.dc, 5, 0, 20, 60) == RR_GDI_SIMPLEREGION);
    clear(&c);
    rr_gdi_text_out(c.dc, 0, 0, "AAAA", 4);
    CHECK(first_lit_x(&c, 2) == 6 && last_lit_x(&c, 2) == 19);
    CHECK(rr_gdi_restore(c.dc, -1));
    clear(&c);
    rr_gdi_text_out(c.dc, 0, 0, "AAAA", 4);
    CHECK(first_lit_x(&c, 2) == 0);
    RRGdiObject *region = rr_gdi_create_rect_region(0, 0, 8, 60), *second = rr_gdi_create_rect_region(14, 0, 30, 60);
    CHECK(rr_gdi_combine_region(region, region, second, RR_GDI_RGN_OR) == RR_GDI_COMPLEXREGION);
    CHECK(rr_gdi_select_clip_region(c.dc, region) == RR_GDI_COMPLEXREGION);
    clear(&c);
    rr_gdi_text_out(c.dc, 0, 0, "AAAA", 4);
    CHECK(pixel(&c, 7, 2) && !pixel(&c, 8, 2) && !pixel(&c, 13, 2) && pixel(&c, 14, 2) && !pixel(&c, 30, 2));
    rr_gdi_select_clip_region(c.dc, NULL);
    rr_gdi_delete_object(region);
    rr_gdi_delete_object(second);
    release(&c);
}

static void test_regions(void)
{
    RRGdiObject *a = rr_gdi_create_rect_region(0, 0, 10, 10), *b = rr_gdi_create_rect_region(5, 5, 15, 15);
    RRGdiObject *out = rr_gdi_create_rect_region(0, 0, 0, 0);
    CHECK(rr_gdi_combine_region(out, a, b, RR_GDI_RGN_OR) == RR_GDI_COMPLEXREGION);
    uint8_t data[32 + 3 * 16];
    CHECK(rr_gdi_region_data(out, 0, NULL) == sizeof data);
    CHECK(rr_gdi_region_data(out, sizeof data - 1, data) == 0);
    CHECK(rr_gdi_region_data(out, sizeof data, data) == sizeof data);
    const int32_t expected[3][4] = {{0, 0, 10, 5}, {0, 5, 15, 10}, {5, 10, 15, 15}};
    for (int i = 0; i < 3; ++i)
        for (int k = 0; k < 4; ++k) {
            const uint8_t *p = data + 32 + i * 16 + k * 4;
            CHECK((int32_t)((uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24) == expected[i][k]);
        }
    RRGdiRect box;
    CHECK(rr_gdi_region_box(out, &box) == RR_GDI_COMPLEXREGION && box.left == 0 && box.bottom == 15);
    CHECK(rr_gdi_combine_region(out, a, b, RR_GDI_RGN_AND) == RR_GDI_SIMPLEREGION);
    CHECK(rr_gdi_combine_region(out, a, b, RR_GDI_RGN_DIFF) == RR_GDI_COMPLEXREGION);
    CHECK(rr_gdi_set_rect_region(out, 3, 3, 3, 9) && rr_gdi_region_box(out, &box) == RR_GDI_NULLREGION);
    CHECK(rr_gdi_combine_region(out, a, NULL, RR_GDI_RGN_COPY) == RR_GDI_SIMPLEREGION);
    CHECK(rr_gdi_combine_region(out, a, NULL, RR_GDI_RGN_OR) == 0);
    rr_gdi_delete_object(a);
    rr_gdi_delete_object(b);
    rr_gdi_delete_object(out);
}

static void test_fills(void)
{
    Canvas c = canvas(8);
    clear(&c);
    RRGdiObject *brush = rr_gdi_create_solid_brush(0x050403);
    CHECK(rr_gdi_fill_rect(c.dc, &(RRGdiRect){2, 2, 6, 5}, brush));
    CHECK(pixel(&c, 2, 2) == 4 && pixel(&c, 5, 4) == 4 && !pixel(&c, 6, 4) && !pixel(&c, 5, 5));
    clear(&c);
    CHECK(rr_gdi_frame_rect(c.dc, &(RRGdiRect){10, 10, 20, 20}, rr_gdi_stock_object(RR_GDI_WHITE_BRUSH)));
    CHECK(pixel(&c, 10, 15) == 255 && pixel(&c, 19, 15) == 255 && !pixel(&c, 15, 15) && pixel(&c, 15, 19) == 255);
    CHECK(rr_gdi_fill_rect(c.dc, &(RRGdiRect){0, 0, 5, 5}, rr_gdi_stock_object(RR_GDI_NULL_BRUSH)) && !pixel(&c, 1, 1));
    CHECK(rr_gdi_pat_blt(c.dc, 10, 10, 10, 10, RR_GDI_BLACKNESS) && !pixel(&c, 10, 15));
    rr_gdi_delete_object(brush);
    release(&c);
    Canvas d = canvas(32);
    clear(&d);
    rr_gdi_text_out(d.dc, 0, 0, "A", 1);
    CHECK(pixel(&d, 0, 1) == 0x00ffffff);
    memset(d.bits, 100, (size_t)W * H * 4);
    rr_gdi_text_out(d.dc, 0, 0, "A", 1);
    CHECK((pixel(&d, 0, 1) & 0xffffff) == 0xffffff && pixel(&d, 0, 1) >> 24 == 0 && pixel(&d, 0, 0) == 0x64646464);
    release(&d);
}

static int lit_count(const Canvas *c)
{
    int lit = 0;
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) lit += pixel(c, x, y) != 0;
    return lit;
}

static int draw_line(Canvas *c, int width, int x0, int y0, int x1, int y1)
{
    clear(c);
    RRGdiObject *pen = rr_gdi_create_pen(0, width, 0xffffff);
    RRGdiObject *old = rr_gdi_select(c->dc, pen);
    rr_gdi_move_to(c->dc, x0, y0, NULL);
    rr_gdi_line_to(c->dc, x1, y1);
    rr_gdi_select(c->dc, old);
    rr_gdi_delete_object(pen);
    return lit_count(c);
}

static void test_lines(void)
{
    Canvas c = canvas(8);
    CHECK(draw_line(&c, 1, 5, 5, 9, 6) == 4 && pixel(&c, 7, 5) && pixel(&c, 8, 6) && !pixel(&c, 9, 6));
    CHECK(draw_line(&c, 0, 5, 5, 6, 9) == 4 && pixel(&c, 5, 7) && pixel(&c, 6, 8));
    const int dots[] = {1, 5, 9, 21, 21}, slants[] = {46, 70, 94, 126, 146}, steep[] = {42, 67, 91, 123, 143};
    for (int width = 2; width <= 6; ++width) {
        CHECK(draw_line(&c, width, 20, 20, 20, 20) == dots[width - 2]);
        CHECK(draw_line(&c, width, 5, 5, 25, 10) == slants[width - 2]);
        CHECK(draw_line(&c, width, 10, 10, 12, 30) == steep[width - 2]);
    }
    CHECK(draw_line(&c, 3, 20, 20, 20, 20) == 5 && pixel(&c, 20, 19) && pixel(&c, 21, 20) && !pixel(&c, 21, 21));
    release(&c);
}

static void test_gray_blend(void)
{
    static const uint8_t levels[16] = {0, 104, 124, 140, 154, 167, 178, 189, 199, 208, 217, 225, 233, 240, 248, 255};
    uint8_t record[16384];
    size_t size = make_record(record, sizeof record, GDI_GRAY);
    for (int v = 1; v < 16; ++v) {
        uint8_t cells[35];
        memset(cells, v, sizeof cells);
        uint8_t *entry = record + GDI_RECORD_GLYPHS + 'B' * 16;
        uint32_t at = (uint32_t)entry[8] | (uint32_t)entry[9] << 8 | (uint32_t)entry[10] << 16 | (uint32_t)entry[11] << 24;
        gdi_encode_cells(cells, sizeof cells, record + at);
        uint8_t one[24 + 16384];
        memcpy(one, "RR95GDIF", 8);
        put32(one + 8, GDI_BAKED_VERSION);
        put32(one + 12, 1);
        put32(one + 16, 20);
        memcpy(one + 20, record, size);
        CHECK(rr_gdi_use_baked_fonts(one, 20 + size));
        Canvas c = canvas(32);
        clear(&c);
        rr_gdi_text_out(c.dc, 0, 0, "B", 1);
        CHECK((pixel(&c, 1, 2) & 0xff) == levels[v]);
        if (v == 1) {
            memset(c.bits, 100, (size_t)W * H * 4);
            rr_gdi_text_out(c.dc, 0, 0, "B", 1);
            CHECK((pixel(&c, 1, 2) & 0xff) == 163);
            memset(c.bits, 255, (size_t)W * H * 4);
            rr_gdi_set_text_color(c.dc, 0);
            rr_gdi_text_out(c.dc, 0, 0, "B", 1);
            CHECK((pixel(&c, 1, 2) & 0xff) == 240);
        }
        release(&c);
    }
    CHECK(rr_gdi_use_baked_fonts(file, file_size));
}

static void test_mapping(void)
{
    Canvas c = canvas(8);
    CHECK(rr_gdi_set_map_mode(c.dc, RR_GDI_MM_ANISOTROPIC) == RR_GDI_MM_TEXT);
    CHECK(rr_gdi_set_window_ext(c.dc, 8, 8, NULL) && rr_gdi_set_viewport_ext(c.dc, 12, 12, NULL));
    RRGdiPoint points[3] = {{37, 21}, {1, 3}, {-3, 0}};
    CHECK(rr_gdi_lp_to_dp(c.dc, points, 3));
    CHECK(points[0].x == 56 && points[0].y == 32 && points[1].x == 2 && points[1].y == 5 && points[2].x == -5);
    release(&c);
}

static uint32_t glyph_hash(const GdiGlyph *g)
{
    uint32_t h = 2166136261u;
    int16_t head[4] = {g->left, g->top, (int16_t)g->width, (int16_t)g->height};
    const uint8_t *p = (const uint8_t *)head;
    for (size_t i = 0; i < sizeof head; ++i) h = (h ^ p[i]) * 16777619u;
    for (size_t i = 0; i < (size_t)g->width * g->height; ++i) h = (h ^ g->levels[i]) * 16777619u;
    return h;
}

/* Windows' Wingdings symbols at sizes the game draws them: menu arrows, race gap arrows, save screen marks. */
static void test_symbols(void)
{
    static const struct {
        int height, quality_class, num, den, pitch, ch, ascent, descent, advance;
        uint32_t hash;
    } cases[] = {
        {18, GDI_GRAY, 1, 1, 4, 0xe8, 14, 3, 17, 0x6eb3128fu}, {36, GDI_GRAY, 1, 1, 4, 0xe8, 29, 7, 34, 0x4aaba2fbu},
        {41, GDI_GRAY, 1, 1, 4, 0xe8, 33, 8, 40, 0x962fd22au}, {27, GDI_GRAY, 1, 1, 4, 0xe7, 22, 5, 27, 0xf003b5abu},
        {18, GDI_SYSTEM, 1, 1, 4, 0xe9, 14, 3, 14, 0xbf944bfdu}, {18, GDI_MONO, 9, 4, 4, 0xea, 33, 8, 33, 0x73822be1u},
        {12, GDI_MONO, 3, 2, 4, 0xe9, 14, 3, 14, 0x65272fd9u}, {-16, GDI_GRAY, 1, 1, 0, 0xfc, 14, 3, 13, 0xf9e15bd1u},
        {-15, GDI_GRAY, 1, 1, 0, 0xfb, 13, 3, 10, 0x7d88aeb4u}, {-7, GDI_GRAY, 1, 1, 0, 0xfc, 6, 1, 5, 0xca865c6fu},
    };
    CHECK(rr_gdi_font_mode(RR_GDI_FONTS_SHAREABLE, NULL, NULL, NULL) == RR_GDI_FONTS_SHAREABLE);
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        GdiFontKey key;
        memset(&key, 0, sizeof key);
        strcpy(key.log.face, "Wingdings");
        key.log.height = cases[i].height;
        key.log.weight = 400;
        key.log.char_set = RR_GDI_SYMBOL_CHARSET;
        key.log.out_precision = 4;
        key.log.pitch_and_family = (uint8_t)cases[i].pitch;
        key.quality_class = (uint8_t)cases[i].quality_class;
        key.scale_num = cases[i].num;
        key.scale_den = cases[i].den;
        const GdiRealFont *font = gdi_realize(&key);
        const RRGdiTextMetrics *tm = gdi_font_metrics(font);
        CHECK(tm->ascent == cases[i].ascent && tm->descent == cases[i].descent);
        CHECK(gdi_font_advance(font, (uint8_t)cases[i].ch) == cases[i].advance);
        CHECK(glyph_hash(gdi_font_glyph(font, (uint8_t)cases[i].ch)) == cases[i].hash);
    }
    CHECK(rr_gdi_use_baked_fonts(file, file_size));
}

static void test_shareable(const char *folder)
{
    CHECK(rr_gdi_font_mode(RR_GDI_FONTS_WINDOWS, "missing-file.bin", folder, NULL) == RR_GDI_FONTS_SHAREABLE);
    CHECK(rr_gdi_font_mode_in_use() == RR_GDI_FONTS_SHAREABLE);
    Canvas c = canvas(8);
    RRGdiLogFont log;
    memset(&log, 0, sizeof log);
    strcpy(log.face, "Arial");
    log.height = 20;
    RRGdiObject *arial = rr_gdi_create_font(&log);
    rr_gdi_select(c.dc, arial);
    RRGdiTextMetrics tm;
    CHECK(rr_gdi_text_metrics(c.dc, &tm) && tm.height >= 19 && tm.height <= 21 && tm.ascent > tm.descent);
    RRGdiSize size;
    CHECK(rr_gdi_text_extent(c.dc, "Road Rash", 9, &size) && size.cx > 60 && size.cx < 110);
    clear(&c);
    rr_gdi_text_out(c.dc, 2, 2, "Road Rash", 9);
    CHECK(lit_rows(&c) >= 12);
    /* Windows falls back to Arial Bold for the splash when Arial Narrow is absent. */
    RRGdiLogFont splash = log;
    strcpy(splash.face, "Arial Narrow");
    splash.height = 36;
    splash.weight = 700;
    splash.pitch_and_family = 4;
    splash.out_precision = 4;
    RRGdiObject *credit = rr_gdi_create_font(&splash);
    rr_gdi_select(c.dc, credit);
    const char line[] = "A Buzz Puppet Production";
    CHECK(rr_gdi_text_extent(c.dc, line, sizeof line - 1, &size) && abs(size.cx - 384) <= 8);
    rr_gdi_select(c.dc, arial);
    rr_gdi_delete_object(credit);
    strcpy(log.face, "Wingdings");
    log.char_set = RR_GDI_SYMBOL_CHARSET;
    RRGdiObject *symbols = rr_gdi_create_font(&log);
    rr_gdi_select(c.dc, symbols);
    clear(&c);
    rr_gdi_text_out(c.dc, 2, 2, "\xe8\xfc", 2);
    CHECK(lit_rows(&c) >= 8);
    rr_gdi_select(c.dc, c.font);
    rr_gdi_delete_object(arial);
    rr_gdi_delete_object(symbols);
    release(&c);
}

static void test_broken_truetype(const char *folder)
{
    char path[512];
    snprintf(path, sizeof path, "%s/LiberationSans-Regular.ttf", folder);
    FILE *in = fopen(path, "rb");
    CHECK(in != NULL);
    if (!in) return;
    fseek(in, 0, SEEK_END);
    long size = ftell(in);
    fseek(in, 0, SEEK_SET);
    uint8_t *data = malloc((size_t)size), *copy = malloc((size_t)size);
    CHECK(fread(data, 1, (size_t)size, in) == (size_t)size);
    fclose(in);
    TtFont font;
    CHECK(tt_open(&font, data, (size_t)size));
    CHECK(!tt_open(&font, data, 0) && !tt_open(&font, NULL, 100));
    uint32_t seed = 7;
    for (int round = 0; round < 400; ++round) {
        size_t length = (size_t)size;
        memcpy(copy, data, length);
        seed = seed * 1103515245u + 12345u;
        if (round % 3 == 0) length = (seed >> 4) % length;
        else
            for (int flips = 0; flips < 12; ++flips) {
                seed = seed * 1103515245u + 12345u;
                copy[(seed >> 6) % length] ^= (uint8_t)(1 + (seed >> 2) % 255);
            }
        if (!tt_open(&font, copy, length)) continue;
        for (int c = 32; c < 256; c += 7) {
            TtOutline outline = {0};
            uint16_t glyph = tt_glyph(&font, (uint8_t)c);
            tt_advance(&font, glyph);
            tt_device_advance(&font, glyph, 12);
            tt_kerning(&font, glyph, glyph);
            if (tt_outline(&font, glyph, 0.02, 0.02, 0, &outline) && outline.count < 100000) {
                uint8_t cells[32 * 32];
                tt_rasterize(&outline, 8, 24, 32, 32, c & 1 ? 4 : 1, cells);
            }
            tt_outline_free(&outline);
        }
    }
    free(data);
    free(copy);
}

int main(int argc, char **argv)
{
    build_file();
    test_cells();
    test_broken_files();
    test_text_out();
    test_draw_text();
    test_clipping();
    test_regions();
    test_fills();
    test_lines();
    test_gray_blend();
    test_mapping();
    test_symbols();
    if (argc > 1) {
        test_broken_truetype(argv[1]);
        test_shareable(argv[1]);
    }
    rr_gdi_fonts_reset();
    if (failures) fprintf(stderr, "%d portable GDI checks failed\n", failures);
    return failures ? 1 : 0;
}
