#include "../src/features/far_texture_colors.h"
#include "../src/compat/far_texture_colors_bridge.h"
#include "../src/settings/feature_flags.h"
#include "maf_family_native.h"
#include "anim_fixture.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)

unsigned char g_abFullBrightPalette[1024];
DWORD g_adwReciprocalTable[1024];
BYTE g_abFloorLog2[257];
void shim_log(const char *format, ...) { (void)format; }

struct ResourceEntry;
struct IndexedArchive;
struct ResourceDirectory;
struct ResourceEntry *__fastcall FindResourceEntry(DWORD tag, int id, struct IndexedArchive **archive,
                                                   struct ResourceDirectory **directory)
{
    (void)tag; (void)id;
    *archive = NULL;
    *directory = NULL;
    return NULL;
}

enum { TABLE = 8, PGLC = 32, SHAPE = PGLC + PGLC_TEST_BYTES, BYTES = SHAPE + ANIM_TEST_RRAN_BYTES,
       FRAMES = 12, PGLC_MARKER = 0x10, CHANGED = 16 + 32 + 32 + 64 + 4 * 64 };
static BYTE source[BYTES], expected[BYTES], image[BYTES];

static void make_images(void)
{
    size_t next = 28 + FRAMES * 28 + 48 + 0x50 + FRAMES * 8 + 16 + 20;
    anim_put(source, 0, 1); anim_put(source, 4, TABLE);
    anim_put(source, TABLE, 2); anim_put(source, TABLE + 4, PGLC - TABLE); anim_put(source, TABLE + 8, SHAPE - TABLE);
    pglc_test_make(source + PGLC, PGLC_TEST_GRID, PGLC_MARKER);
    anim_test_shape(source + SHAPE, FRAMES, 1);
    memcpy(expected, source, BYTES);
    for (unsigned i = 0; i < 4; ++i) {
        unsigned width = 8u << (i & 1), height = 8u << (i >> 1);
        size_t texels = PGLC + PGLC_TEST_CELL0 + i * PGLC_TEST_STRIDE + PGLC_TEST_TEXELS;
        memset(expected + texels + width * height, PGLC_MARKER + i, width * height / 4);
    }
    for (unsigned i = 0; i < FRAMES; i += 3) {
        memset(expected + SHAPE + next + 8 + PGLC_TEST_TEXELS + 256, 0x20 + i, 64);
        next += 0x190 + 8 + 2 * (4 + 8);
    }
}

static void load(int family)
{
    RR95MafFamily bound = {0};
    memcpy(image, source, BYTES);
    CHECK(rr95_maf_family_bind(&bound, image, BYTES) == RR95_MAF_DECODE_OK);
    rr95_far_texture_colors_maf_family(family, &bound);
    rr95_maf_family_destroy(&bound);
}

static unsigned cached_changes(const char *path)
{
    FILE *file = fopen(path, "rb");
    unsigned char bytes[8192];
    size_t length = file ? fread(bytes, 1, sizeof bytes, file) : 0;
    RRFarTextureCache cache = {NULL, 0, 0};
    unsigned count = 0;
    if (file) fclose(file);
    if (rr_far_texture_cache_parse(&cache, bytes, length) && cache.count == 1) count = cache.entries[0].count;
    rr_far_texture_cache_clear(&cache);
    return count;
}

static bool exists(const char *path) { return GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES; }

static bool switch_to(const char *path, bool on)
{
    RRSettings *settings = NULL;
    bool ok = rr_settings_open(path, &settings) == RR_OK && rr95_far_texture_colors_startup(settings) &&
              rr_feature_flag_save(settings, "RR95FarTextureColors", on) && rr95_far_texture_colors_startup(settings);
    if (settings) ok = rr_settings_close(settings) == RR_OK && ok;
    return ok && rr95_far_texture_colors_enabled() == on;
}

int main(int argc, char **argv)
{
    const char *folder = argc > 1 ? argv[1] : "far-texture-maf-test";
    char ini[MAX_PATH], data[MAX_PATH], cache[MAX_PATH];
    snprintf(ini, sizeof ini, "%s\\rr95.ini", folder);
    snprintf(data, sizeof data, "%s\\rr95data", folder);
    snprintf(cache, sizeof cache, "%s\\rr95data\\TEXCACHE.DAT", folder);
    CreateDirectoryA(folder, NULL);
    remove(cache);
    remove(ini);
    for (unsigned i = 0; i < 256; ++i) memset(g_abFullBrightPalette + i * 4, (int)i, 3);
    make_images();
    CHECK(memcmp(source, expected, BYTES) != 0);

    rr95_far_texture_colors_cache_in(data);
    load(5);
    CHECK(!memcmp(image, expected, BYTES));
    CHECK(cached_changes(cache) == CHANGED);
    CHECK(!remove(cache));
    load(5);
    CHECK(!memcmp(image, expected, BYTES) && !exists(cache));
    rr95_far_texture_colors_forget();
    load(5);
    CHECK(!memcmp(image, expected, BYTES) && cached_changes(cache) == CHANGED);
    rr95_far_texture_colors_forget();
    load(5);
    CHECK(!memcmp(image, expected, BYTES));

    CHECK(switch_to(ini, false));
    load(5);
    CHECK(!memcmp(image, source, BYTES));
    CHECK(switch_to(ini, true));

    remove(cache);
    RemoveDirectoryA(data);
    remove(ini);
    RemoveDirectoryA(folder);
    printf("far texture colors on bound x64 families: %d failures\n", failures);
    return failures ? 1 : 0;
}
