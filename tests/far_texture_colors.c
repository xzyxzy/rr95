#include <windows.h>

#include "DYNFRAME.H"
#include "MIPIMAGE.H"
#include "ANIMREC.H"
#include "ARCHIVE.H"
#include "TEXTURE.H"

#include "../src/features/far_texture_colors.h"
#include "../src/compat/far_texture_colors_bridge.h"
#include "../src/settings/feature_flags.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)

void shim_log(const char *format, ...) { (void)format; }

unsigned char g_abFullBrightPalette[1024];

static struct ResourceEntry stub_entry;
static struct ArchiveSlot stub_slot;
static struct IndexedArchive stub_archive;
static DWORD stub_header[4];
static int stub_family = -1;

struct ResourceEntry *__fastcall FindResourceEntry(DWORD dwTag, int nId, struct IndexedArchive **ppArchive,
                                                   struct ResourceDirectory **ppDirectory)
{
    (void)ppDirectory;
    stub_archive.nSlots = 1;
    stub_archive.pSlots = &stub_slot;
    stub_slot.image.pImage = (BYTE *)stub_header;
    stub_entry.nSize = 2000;
    *ppArchive = &stub_archive;
    return dwTag == 0x46414d20 && nId == stub_family ? &stub_entry : NULL;
}

enum { RED = 1, BLUE = 2, PURPLE = 3, NEAR_PURPLE = 4, GREEN = 5, GRAY = 6, PINK = 7, DARK = 8, LIGHT = 9 };

static void set_color(int index, int r, int g, int b)
{
    g_abFullBrightPalette[index * 4] = (unsigned char)r;
    g_abFullBrightPalette[index * 4 + 1] = (unsigned char)g;
    g_abFullBrightPalette[index * 4 + 2] = (unsigned char)b;
}

static void palette(void)
{
    memset(g_abFullBrightPalette, 0, sizeof g_abFullBrightPalette);
    for (int i = 10; i < 256; ++i) set_color(i, 255, 255, (i * 37) & 255);
    set_color(RED, 200, 0, 0);
    set_color(BLUE, 0, 0, 200);
    set_color(PURPLE, 100, 0, 100);
    set_color(NEAR_PURPLE, 110, 0, 110);
    set_color(GREEN, 0, 255, 0);
    set_color(GRAY, 120, 120, 120);
    set_color(PINK, 154, 28, 125);
    set_color(DARK, 60, 60, 60);
    set_color(LIGHT, 180, 180, 180);
}

static void averaging(void)
{
    unsigned char full[16], small[4 + 8], tiny[1 + 8], keep[sizeof small];
    unsigned char *levels[3] = {full, small, tiny};
    int x, y;

    for (y = 0; y < 4; ++y)
        for (x = 0; x < 4; ++x) full[y * 4 + x] = (x + y) & 1 ? RED : BLUE;
    full[15] = PURPLE;
    memset(small, 0xee, sizeof small);
    small[0] = NEAR_PURPLE;
    small[1] = GREEN;
    small[2] = RED;
    small[3] = PINK;
    tiny[0] = GREEN;
    memset(tiny + 1, 0xee, 8);
    memcpy(keep, small, sizeof small);

    CHECK(rr_far_texture_rebuild(levels, 3, 4, 4, false, g_abFullBrightPalette, RR_FAR_TEXTURE_STRAYS) == 3);
    CHECK(small[0] == NEAR_PURPLE);
    CHECK(small[1] == PURPLE);
    CHECK(small[2] == RED);
    CHECK(small[3] == PURPLE);
    CHECK(tiny[0] == PURPLE);
    CHECK(!memcmp(small + 4, keep + 4, 8));
    CHECK(tiny[1] == 0xee && tiny[8] == 0xee);
    CHECK(rr_far_texture_rebuild(levels, 3, 4, 4, false, g_abFullBrightPalette, RR_FAR_TEXTURE_STRAYS) == 0);

    memcpy(small, keep, sizeof small);
    CHECK(rr_far_texture_rebuild(levels, 3, 4, 4, false, g_abFullBrightPalette, RR_FAR_TEXTURE_REBUILD) == 4);
    CHECK(small[0] == PURPLE && small[1] == PURPLE && small[2] == PURPLE && small[3] == PURPLE);
    CHECK(rr_far_texture_rebuild(levels, 3, 4, 4, false, g_abFullBrightPalette, RR_FAR_TEXTURE_REBUILD) == 0);
}

static void own_colors_only(void)
{
    unsigned char full[4] = {DARK, LIGHT, DARK, LIGHT}, small[1] = {PINK};
    unsigned char *levels[2] = {full, small};

    CHECK(rr_far_texture_rebuild(levels, 2, 2, 2, false, g_abFullBrightPalette, RR_FAR_TEXTURE_STRAYS) == 1);
    CHECK(small[0] == DARK || small[0] == LIGHT);
    CHECK(small[0] != GRAY);

    full[1] = full[3] = DARK;
    small[0] = GRAY;
    CHECK(rr_far_texture_rebuild(levels, 2, 2, 2, false, g_abFullBrightPalette, RR_FAR_TEXTURE_STRAYS) == 1);
    CHECK(small[0] == DARK);

    full[0] = full[2] = LIGHT;
    full[1] = full[3] = DARK;
    small[0] = GRAY;
    CHECK(rr_far_texture_rebuild(levels, 2, 2, 2, false, g_abFullBrightPalette, RR_FAR_TEXTURE_STRAYS) == 0);
    CHECK(small[0] == GRAY);
}

static void transparency(void)
{
    unsigned char full[16] = {
        0, 0, RED, RED,
        0, 0, RED, BLUE,
        0, GREEN, 0, 0,
        GREEN, GREEN, 0, 0,
    };
    unsigned char small[4] = {PINK, 0, PINK, PINK}, tiny[1] = {0};
    unsigned char *levels[3] = {full, small, tiny};

    CHECK(rr_far_texture_rebuild(levels, 3, 4, 4, true, g_abFullBrightPalette, RR_FAR_TEXTURE_REBUILD) == 1);
    CHECK(small[0] == PINK);
    CHECK(small[1] == 0);
    CHECK(small[2] == GREEN);
    CHECK(small[3] == PINK);
    CHECK(tiny[0] == 0);

    small[1] = PINK;
    tiny[0] = PINK;
    CHECK(rr_far_texture_rebuild(levels, 3, 4, 4, true, g_abFullBrightPalette, RR_FAR_TEXTURE_STRAYS) == 2);
    CHECK(small[1] == RED);
    CHECK(tiny[0] != 0 && tiny[0] != PINK);

    full[0] = full[1] = full[4] = full[5] = BLUE;
    small[0] = 0;
    small[1] = PINK;
    CHECK(rr_far_texture_rebuild(levels, 3, 4, 4, false, g_abFullBrightPalette, RR_FAR_TEXTURE_STRAYS) >= 1);
    CHECK(small[0] == 0);
}

static void odd_height(void)
{
    unsigned char block[4 * 6 + 2 * 3 + 1 * 2 + 16];
    unsigned char *full = block, *small = block + 24, *tiny = block + 30, *levels[3] = {full, small, tiny};
    int i;

    for (i = 0; i < 24; ++i) full[i] = i < 16 ? DARK : LIGHT;
    memset(small, PINK, 6);
    memset(tiny, PINK, 2);
    memset(block + 32, 0xcd, 16);
    CHECK(rr_far_texture_rebuild(levels, 3, 4, 6, false, g_abFullBrightPalette, RR_FAR_TEXTURE_STRAYS) == 8);
    CHECK(small[0] == DARK && small[3] == DARK && small[4] == LIGHT && small[5] == LIGHT);
    CHECK(tiny[0] == DARK && tiny[1] == LIGHT);
    for (i = 32; i < (int)sizeof block; ++i) CHECK(block[i] == 0xcd);
}

static void refused(void)
{
    unsigned char full[16], small[4], copy[4];
    unsigned char *levels[2] = {full, small}, *missing[2] = {full, NULL};

    memset(full, DARK, sizeof full);
    memset(small, PINK, sizeof small);
    memcpy(copy, small, sizeof small);
    CHECK(rr_far_texture_rebuild(levels, 1, 4, 4, false, g_abFullBrightPalette, RR_FAR_TEXTURE_STRAYS) == 0);
    CHECK(rr_far_texture_rebuild(levels, 2, 3, 4, false, g_abFullBrightPalette, RR_FAR_TEXTURE_STRAYS) == 0);
    CHECK(rr_far_texture_rebuild(levels, 2, 4, 0, false, g_abFullBrightPalette, RR_FAR_TEXTURE_STRAYS) == 0);
    CHECK(rr_far_texture_rebuild(levels, 10, 4, 4, false, g_abFullBrightPalette, RR_FAR_TEXTURE_STRAYS) == 0);
    CHECK(rr_far_texture_rebuild(levels, 4, 4, 4, false, g_abFullBrightPalette, RR_FAR_TEXTURE_STRAYS) == 0);
    CHECK(rr_far_texture_rebuild(missing, 2, 4, 4, false, g_abFullBrightPalette, RR_FAR_TEXTURE_STRAYS) == 0);
    CHECK(rr_far_texture_rebuild(levels, 2, 4, 4, false, NULL, RR_FAR_TEXTURE_STRAYS) == 0);
    CHECK(rr_far_texture_rebuild(NULL, 2, 4, 4, false, g_abFullBrightPalette, RR_FAR_TEXTURE_STRAYS) == 0);
    memset(full, 0, sizeof full);
    CHECK(rr_far_texture_rebuild(levels, 2, 4, 4, true, g_abFullBrightPalette, RR_FAR_TEXTURE_STRAYS) == 0);
    CHECK(!memcmp(small, copy, sizeof small));
}

typedef struct TestFrame {
    union {
        struct DynamicFrame frame;
        DWORD words[0x38 / 4 + 3 * 3];
    } head;
    unsigned char full[16], small[4], tiny[1];
} TestFrame;

static void build_frame(TestFrame *t)
{
    struct MipFrame *records;
    int i;

    memset(t, 0, sizeof *t);
    t->head.frame.dwMagic = DYNAMIC_FRAME_MAGIC;
    t->head.frame.nWidth = 4;
    t->head.frame.nHeight = 4;
    t->head.frame.nFrameCount = 3;
    records = (struct MipFrame *)&t->head.frame.pPixels;
    records[0].pPixels = t->full;
    records[1].pPixels = t->small;
    records[2].pPixels = t->tiny;
    for (i = 0; i < 16; ++i) t->full[i] = i < 8 ? DARK : LIGHT;
    memset(t->small, PINK, sizeof t->small);
    t->tiny[0] = PINK;
}

typedef struct TestShape {
    union {
        struct AnimShape shape;
        unsigned char bytes[0x1c + 3 * sizeof(struct ShapeFrame)];
    } head;
    int info[5];
} TestShape;

typedef struct TestFamily {
    DWORD head[5];
    TestFrame frames[3];
    unsigned char tail[37];
} TestFamily;

static TestFamily work;

static void make_source(TestFamily *source)
{
    int i;

    memset(&work, 0, sizeof work);
    for (i = 0; i < 3; ++i) build_frame(&work.frames[i]);
    for (i = 0; i < 16; ++i) work.frames[1].full[i] = (i & 1) ? RED : BLUE;
    work.frames[1].small[2] = GREEN;
    work.frames[2].head.frame.dwFlags = TEXTURE_ZERO_TRANSPARENT;
    work.frames[2].full[0] = work.frames[2].full[1] = work.frames[2].full[4] = work.frames[2].full[5] = 0;
    work.frames[2].small[0] = 0;
    for (i = 0; i < (int)sizeof work.tail; ++i) work.tail[i] = (unsigned char)(i * 7 + 3);
    *source = work;
}

static unsigned load_copy(const TestFamily *from, TestFamily *result, int family)
{
    unsigned changed = 0;
    int i;

    work = *from;
    stub_family = family;
    stub_header[0] = (DWORD)sizeof work;
    stub_header[3] = 1;
    rr95_far_texture_colors_begin(family, &work);
    for (i = 0; i < 3; ++i) changed += rr95_far_texture_colors_image(&work.frames[i]);
    rr95_far_texture_colors_family(family);
    if (result) *result = work;
    return changed;
}

static void reference(const TestFamily *from, TestFamily *result)
{
    int i;

    work = *from;
    for (i = 0; i < 3; ++i) rr95_far_texture_colors_image(&work.frames[i]);
    *result = work;
}

static unsigned char *read_file(const char *path, size_t *length)
{
    FILE *file = fopen(path, "rb");
    unsigned char *bytes = NULL;
    long n;

    *length = 0;
    if (!file) return NULL;
    if (!fseek(file, 0, SEEK_END) && (n = ftell(file)) >= 0 && !fseek(file, 0, SEEK_SET) &&
        (bytes = malloc((size_t)n + 1)) && fread(bytes, 1, (size_t)n, file) == (size_t)n)
        *length = (size_t)n;
    fclose(file);
    return bytes;
}

static void write_file(const char *path, const void *bytes, size_t length)
{
    FILE *file = fopen(path, "wb");
    if (file) {
        if (length) fwrite(bytes, 1, length, file);
        fclose(file);
    }
}

static bool exists(const char *path) { return GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES; }

static bool file_holds(const char *path, uint32_t families)
{
    size_t length;
    unsigned char *bytes = read_file(path, &length);
    RRFarTextureCache cache = {NULL, 0, 0};
    bool ok = bytes && rr_far_texture_cache_parse(&cache, bytes, length) && cache.count == families;
    rr_far_texture_cache_clear(&cache);
    free(bytes);
    return ok;
}

static void cache_hits(const char *cache)
{
    TestFamily source, cold, warm, plain;
    char temporary[MAX_PATH + sizeof ".tmp" - 1];

    snprintf(temporary, sizeof temporary, "%s.tmp", cache);
    remove(cache);
    rr95_far_texture_colors_forget();
    make_source(&source);
    reference(&source, &plain);
    CHECK(memcmp(&plain, &source, sizeof plain) != 0);

    CHECK(load_copy(&source, &cold, 7) > 0);
    CHECK(!memcmp(&cold, &plain, sizeof cold));
    CHECK(file_holds(cache, 1));
    CHECK(!exists(temporary));

    CHECK(load_copy(&source, &warm, 7) == 0);
    CHECK(!memcmp(&warm, &plain, sizeof warm));

    rr95_far_texture_colors_forget();
    CHECK(load_copy(&source, &warm, 7) == 0);
    CHECK(!memcmp(&warm, &cold, sizeof warm));

    CHECK(load_copy(&source, &warm, 8) > 0);
    CHECK(!memcmp(&warm, &plain, sizeof warm));
    CHECK(file_holds(cache, 2));
}

static void stale_keys(const char *cache)
{
    TestFamily source, changed, loaded, plain;
    unsigned char saved;

    remove(cache);
    rr95_far_texture_colors_forget();
    make_source(&source);
    CHECK(load_copy(&source, NULL, 3) > 0);

    changed = source;
    changed.frames[0].full[0] = LIGHT;
    reference(&changed, &plain);
    rr95_far_texture_colors_forget();
    CHECK(load_copy(&changed, &loaded, 3) > 0);
    CHECK(!memcmp(&loaded, &plain, sizeof loaded));
    rr95_far_texture_colors_forget();
    CHECK(load_copy(&changed, &loaded, 3) == 0);
    CHECK(!memcmp(&loaded, &plain, sizeof loaded));

    changed = source;
    changed.tail[5] ^= 1;
    CHECK(load_copy(&changed, NULL, 3) > 0);

    saved = g_abFullBrightPalette[LIGHT * 4];
    g_abFullBrightPalette[LIGHT * 4] = 181;
    reference(&source, &plain);
    CHECK(load_copy(&source, &loaded, 3) > 0);
    CHECK(!memcmp(&loaded, &plain, sizeof loaded));
    g_abFullBrightPalette[LIGHT * 4] = saved;

    CHECK(load_copy(&source, NULL, 3) > 0);
    stub_header[0] = 0x7fff;
    stub_header[1] = (DWORD)sizeof work - 1;
    stub_header[3] = 0;
    rr95_far_texture_colors_begin(3, &work);
    rr95_far_texture_colors_family(3);
    CHECK(load_copy(&source, NULL, 3) > 0);
    CHECK(load_copy(&source, NULL, 3) == 0);
    CHECK(file_holds(cache, 1));
}

static void damaged_files(const char *cache)
{
    TestFamily source, plain, loaded;
    unsigned char *good, *bad;
    size_t length, i;
    int kind;

    remove(cache);
    rr95_far_texture_colors_forget();
    make_source(&source);
    reference(&source, &plain);
    load_copy(&source, NULL, 4);
    good = read_file(cache, &length);
    CHECK(good && length > 40);
    if (!good) return;
    bad = malloc(length + 64);
    for (kind = 0; bad && kind < 8; ++kind) {
        size_t n = length;
        memcpy(bad, good, length);
        switch (kind) {
        case 0: n = length / 2; break;
        case 1: n = 0; break;
        case 2:
            for (i = 0; i < length; ++i) bad[i] = (unsigned char)(rand() >> 3);
            break;
        case 3: bad[12] = 99; break;
        case 4: bad[16] = 31; break;
        case 5: bad[length - 12] ^= 0x40; break;
        case 6:
            memset(bad + length, 0xab, 64);
            n = length + 64;
            break;
        case 7: n = 7; break;
        }
        if (kind == 3 || kind == 4) {
            uint64_t sum = rr_far_texture_key(NULL, bad, length - 8);
            for (i = 0; i < 8; ++i) bad[length - 8 + i] = (unsigned char)(sum >> (8 * i));
        }
        write_file(cache, bad, n);
        CHECK(!file_holds(cache, 1));
        rr95_far_texture_colors_forget();
        CHECK(load_copy(&source, &loaded, 4) > 0);
        CHECK(!memcmp(&loaded, &plain, sizeof loaded));
        CHECK(file_holds(cache, 1));
        rr95_far_texture_colors_forget();
        CHECK(load_copy(&source, &loaded, 4) == 0);
        CHECK(!memcmp(&loaded, &plain, sizeof loaded));
    }
    free(bad);
    free(good);
}

static bool settings_load(const char *path, int value);

static void off_untouched(const char *path, const char *cache)
{
    TestFamily source, loaded;
    unsigned char *before, *after;
    size_t a, b;

    remove(cache);
    rr95_far_texture_colors_forget();
    make_source(&source);
    CHECK(load_copy(&source, &loaded, 5) == 0);
    CHECK(!memcmp(&loaded, &source, sizeof loaded));
    CHECK(!exists(cache));

    CHECK(settings_load(path, 1) && rr95_far_texture_colors_enabled());
    stub_slot.dwBacking = ARCHIVE_BACKING_FILE;
    CHECK(load_copy(&source, &loaded, 5) > 0);
    CHECK(load_copy(&source, &loaded, 5) > 0);
    CHECK(!exists(cache));
    stub_slot.dwBacking = ARCHIVE_BACKING_MAPPED;
    CHECK(settings_load(path, 0) && !rr95_far_texture_colors_enabled());

    write_file(cache, "not a cache", 11);
    before = read_file(cache, &a);
    rr95_far_texture_colors_forget();
    CHECK(load_copy(&source, &loaded, 5) == 0);
    CHECK(!memcmp(&loaded, &source, sizeof loaded));
    after = read_file(cache, &b);
    CHECK(before && after && a == b && !memcmp(before, after, a));
    free(before);
    free(after);
    remove(cache);
}

static void encoding(void)
{
    RRFarTextureCache cache = {NULL, 0, 0}, parsed = {NULL, 0, 0};
    RRFarTextureRecord record;
    unsigned char *bytes = NULL, base[1];
    size_t length = 0;
    uint32_t offsets[4] = {5000000, 3, 300, 3}, i;
    uint8_t values[4] = {9, 1, 2, 7};

    memset(&record, 0, sizeof record);
    record.base = base;
    record.size = 6000000;
    record.offsets = offsets;
    record.values = values;
    record.count = 4;
    CHECK(rr_far_texture_cache_store(&cache, 2, 6000000, 0x1122334455667788ull, 2, &record));
    record.count = 0;
    record.size = 100;
    CHECK(rr_far_texture_cache_store(&cache, 9, 100, 42, 0, &record));
    record.failed = true;
    CHECK(!rr_far_texture_cache_store(&cache, 10, 100, 42, 0, &record));
    CHECK(cache.count == 2 && cache.entries[0].count == 3);
    CHECK(cache.entries[0].offsets[0] == 3 && cache.entries[0].values[0] == 7);
    CHECK(cache.entries[0].offsets[2] == 5000000 && cache.entries[0].values[2] == 9);
    CHECK(rr_far_texture_cache_encode(&cache, &bytes, &length));
    CHECK(rr_far_texture_cache_parse(&parsed, bytes, length));
    CHECK(parsed.count == 2);
    CHECK(rr_far_texture_cache_find(&parsed, 2, 6000000, 0x1122334455667788ull) != NULL);
    CHECK(!rr_far_texture_cache_find(&parsed, 2, 6000001, 0x1122334455667788ull));
    CHECK(!rr_far_texture_cache_find(&parsed, 2, 6000000, 0x1122334455667789ull));
    CHECK(rr_far_texture_cache_find(&parsed, 9, 100, 42) != NULL);
    for (i = 0; parsed.count == 2 && i < 3; ++i) {
        CHECK(parsed.entries[0].offsets[i] == cache.entries[0].offsets[i]);
        CHECK(parsed.entries[0].values[i] == cache.entries[0].values[i]);
    }
    CHECK(!rr_far_texture_cache_parse(&parsed, bytes, length - 1));
    CHECK(parsed.count == 0);
    CHECK(rr_far_texture_key(g_abFullBrightPalette, bytes, length) != rr_far_texture_key(NULL, bytes, length));
    CHECK(rr_far_texture_key(NULL, bytes, length) != rr_far_texture_key(NULL, bytes, length - 1));
    free(bytes);
    rr_far_texture_cache_clear(&parsed);
    rr_far_texture_cache_clear(&cache);
    CHECK(!rr_far_texture_cache_parse(&parsed, NULL, 0));
}

static bool settings_load(const char *path, int value)
{
    RRSettings *settings = NULL;
    bool ok = rr_settings_open(path, &settings) == RR_OK;
    if (ok && value >= 0) ok = rr_feature_flag_save(settings, "RR95FarTextureColors", value != 0);
    ok = ok && rr95_far_texture_colors_startup(settings);
    if (settings) ok = rr_settings_close(settings) == RR_OK && ok;
    return ok;
}

static void game_hooks(bool on)
{
    TestFrame a, b, copy;
    TestShape s;
    struct ShapeFrame *frames;

    build_frame(&a);
    copy = a;
    CHECK(rr95_far_texture_colors_image(&a) == (on ? 5u : 0u));
    if (on) {
        CHECK(a.small[0] == DARK && a.small[1] == DARK && a.small[2] == LIGHT && a.small[3] == LIGHT);
        CHECK(!memcmp(a.full, copy.full, sizeof a.full));
    } else {
        CHECK(!memcmp(&a, &copy, sizeof a));
    }

    build_frame(&a);
    build_frame(&b);
    memset(&s, 0, sizeof s);
    s.info[SHAPE_INFO_FRAME_COUNT] = 3;
    s.head.shape.pFrameInfo = s.info;
    frames = s.head.shape.aFrames;
    frames[0].pSource = (DWORD *)&a;
    frames[2].pSource = (DWORD *)&b;
    copy = b;
    rr95_far_texture_colors_shape(&s);
    CHECK(on ? a.small[0] == DARK && b.tiny[0] != PINK : a.small[0] == PINK && !memcmp(&b, &copy, sizeof b));
    rr95_far_texture_colors_family(12);

    build_frame(&a);
    a.head.frame.dwMagic = 0;
    copy = a;
    CHECK(rr95_far_texture_colors_image(&a) == 0);
    CHECK(!memcmp(&a, &copy, sizeof a));
    CHECK(rr95_far_texture_colors_image(NULL) == 0);
    rr95_far_texture_colors_shape(NULL);
}

int main(int argc, char **argv)
{
    const char *folder = argc > 1 ? argv[1] : "far-texture-colors-test";
    char path[MAX_PATH], cache_dir[MAX_PATH], cache[MAX_PATH];

    snprintf(path, sizeof path, "%s\\rr95.ini", folder);
    snprintf(cache_dir, sizeof cache_dir, "%s\\rr95data", folder);
    snprintf(cache, sizeof cache, "%s\\rr95data\\TEXCACHE.DAT", folder);
    CreateDirectoryA(folder, NULL);

    palette();
    averaging();
    own_colors_only();
    transparency();
    odd_height();
    refused();

    remove(path);
    CHECK(settings_load(path, -1) && rr95_far_texture_colors_enabled());
    game_hooks(true);
    CHECK(settings_load(path, 0) && !rr95_far_texture_colors_enabled());
    game_hooks(false);
    CHECK(settings_load(path, -1) && !rr95_far_texture_colors_enabled());
    CHECK(settings_load(path, 1) && rr95_far_texture_colors_enabled());
    game_hooks(true);

    encoding();
    remove(cache);
    RemoveDirectoryA(cache_dir);
    rr95_far_texture_colors_cache_in(cache_dir);
    CHECK(!strcmp(rr95_far_texture_colors_cache_path(), cache));
    CHECK(!exists(cache_dir));
    stub_slot.dwBacking = ARCHIVE_BACKING_MAPPED;
    cache_hits(cache);
    stale_keys(cache);
    damaged_files(cache);
    CHECK(settings_load(path, 0) && !rr95_far_texture_colors_enabled());
    off_untouched(path, cache);
    remove(cache);
    RemoveDirectoryA(cache_dir);

    remove(path);
    RemoveDirectoryA(folder);
    if (!failures) puts("far_texture_colors: all checks passed");
    return failures != 0;
}
