#include <windows.h>

#include "DYNFRAME.H"
#if defined(_WIN64)
#include "../compat/texture_image_native.h"
#include "../compat/rran_native.h"
#include "../compat/maf_family_native.h"
#include "../compat/sprite_assets_native.h"
#else
#include "MIPIMAGE.H"
#endif
#include "TEXTURE.H"
#include "ANIMREC.H"
#include "ARCHIVE.H"

#include "far_texture_colors.h"
#include "../compat/far_texture_colors_bridge.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void shim_log(const char *format, ...);
struct ResourceEntry *__fastcall FindResourceEntry(DWORD dwTag, int nId, struct IndexedArchive **ppArchive,
                                                   struct ResourceDirectory **ppDirectory);

extern unsigned char g_abFullBrightPalette[1024];

enum { LOGGED_FAMILIES = 1024, FAMILY_TAG = 0x46414d20, MAX_CACHE_BYTES = 64 << 20, MAX_FAMILY_BYTES = 64 << 20 };

typedef enum Mode { IDLE, RECORD, APPLY } Mode;

static SRWLOCK lock = SRWLOCK_INIT;
static volatile DWORD owner;
static Mode mode;
static unsigned char *active_data;
static size_t active_size;
static uint64_t active_key;
static const RRFarTextureEntry *hit;
static RRFarTextureRecord record;
static LONGLONG active_ticks;
static double total_ms;
static RRFarTextureCache cache;
static bool cache_loaded;
static char cache_file[MAX_PATH], cache_directory[MAX_PATH];
static unsigned family_pixels, family_images;
static bool logged[LOGGED_FAMILIES];

static LONGLONG now(void)
{
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return t.QuadPart;
}

static double to_ms(LONGLONG ticks)
{
    LARGE_INTEGER f;
    QueryPerformanceFrequency(&f);
    return f.QuadPart ? (double)ticks * 1000.0 / (double)f.QuadPart : 0.0;
}

void rr95_far_texture_colors_forget(void)
{
    AcquireSRWLockExclusive(&lock);
    rr_far_texture_cache_clear(&cache);
    cache_loaded = false;
    ReleaseSRWLockExclusive(&lock);
}

void rr95_far_texture_colors_cache_in(const char *directory)
{
    AcquireSRWLockExclusive(&lock);
    rr_far_texture_cache_clear(&cache);
    cache_loaded = false;
    int length = directory && *directory ? snprintf(cache_file, sizeof cache_file, "%s\\TEXCACHE.DAT", directory) : -1;
    if (length < 0 || (size_t)length >= sizeof cache_file) cache_file[0] = 0;
    else strcpy(cache_directory, directory);
    ReleaseSRWLockExclusive(&lock);
}

const char *rr95_far_texture_colors_cache_path(void) { return cache_file; }

static void load_cache(void)
{
    FILE *file;
    long length;
    unsigned char *bytes = NULL;
    bool ok = false;

    if (cache_loaded) return;
    cache_loaded = true;
    if (!cache_file[0]) return;
    file = fopen(cache_file, "rb");
    if (!file) {
        shim_log("far texture colors: no cache yet, it will be made at %s", cache_file);
        return;
    }
    if (!fseek(file, 0, SEEK_END) && (length = ftell(file)) > 0 && length <= MAX_CACHE_BYTES &&
        !fseek(file, 0, SEEK_SET) && (bytes = malloc((size_t)length)) &&
        fread(bytes, 1, (size_t)length, file) == (size_t)length)
        ok = rr_far_texture_cache_parse(&cache, bytes, (size_t)length);
    fclose(file);
    free(bytes);
    if (ok)
        shim_log("far texture colors: cache %s holds %u families", cache_file, cache.count);
    else
        shim_log("far texture colors: cache %s is damaged or out of date, rebuilding it", cache_file);
}

static void save_cache(void)
{
    unsigned char *bytes;
    size_t length;
    char error[256];

    if (!cache_file[0]) return;
    if (!rr_far_texture_cache_encode(&cache, &bytes, &length)) {
        shim_log("far texture colors: cannot encode the cache");
        return;
    }
    CreateDirectoryA(cache_directory, NULL);
    if (rr_settings_write_file(cache_file, bytes, length, error, sizeof error) != RR_OK)
        shim_log("far texture colors: cannot save the cache: %s", error);
    free(bytes);
}

static bool mine(void) { return mode != IDLE && owner == GetCurrentThreadId(); }

void rr95_far_texture_colors_begin_sized(int family, void *data, size_t size)
{
    LONGLONG start;

    if (!rr95_far_texture_colors_enabled() || !data || !size || size > 0xffffffffu || family < 0) return;
    AcquireSRWLockExclusive(&lock);
    start = now();
    load_cache();
    active_data = data;
    active_size = size;
    active_key = rr_far_texture_key(g_abFullBrightPalette, data, size);
    hit = rr_far_texture_cache_find(&cache, (uint32_t)family, (uint32_t)size, active_key);
    record.base = data;
    record.size = size;
    record.count = 0;
    record.failed = false;
    mode = hit ? APPLY : RECORD;
    owner = GetCurrentThreadId();
    family_pixels = family_images = 0;
    active_ticks = now() - start;
}

void rr95_far_texture_colors_begin(int family, void *data)
{
    struct IndexedArchive *archive = NULL;
    struct ResourceDirectory *directory = NULL;
    struct ResourceEntry *entry;
    const struct ArchiveSlot *slot;
    const DWORD *header;
    DWORD size;

    if (!rr95_far_texture_colors_enabled() || !data) return;
    entry = FindResourceEntry(FAMILY_TAG, family, &archive, &directory);
    if (!entry || !archive || archive->nSlots < 1 || !archive->pSlots || entry->nOffset < 0 || entry->nSize < 16) return;
    slot = &archive->pSlots[0];
    if (slot->dwBacking == ARCHIVE_BACKING_FILE || !slot->image.pImage) return;
    header = (const DWORD *)(slot->image.pImage + entry->nOffset);
    size = header[3] ? header[0] : header[1];
    if (size && size <= MAX_FAMILY_BYTES) rr95_far_texture_colors_begin_sized(family, data, size);
}

unsigned rr95_far_texture_colors_image(void *data)
{
    struct DynamicFrame *frame = data;
#if !defined(_WIN64)
    const struct MipImage *image;
#endif
    unsigned char *levels[RR_FAR_TEXTURE_MAX_LEVELS];
    bool ours;
    LONGLONG start = 0;
    unsigned changed;
    int i;

    if (!rr95_far_texture_colors_enabled() || !frame || frame->dwMagic != DYNAMIC_FRAME_MAGIC) return 0;
    ours = mine();
    if (ours && mode == APPLY) return 0;
    if (frame->nFrameCount < 2 || frame->nFrameCount > RR_FAR_TEXTURE_MAX_LEVELS) return 0;
    if (ours) start = now();
#if defined(_WIN64)
    for (i = 0; i < frame->nFrameCount; ++i) levels[i] = rr95_texture_level(frame, (unsigned)i);
#else
    image = (const struct MipImage *)&frame->dwMipBase;
    for (i = 0; i < frame->nFrameCount; ++i) levels[i] = image->aFrames[i].pPixels;
#endif
    changed = rr_far_texture_rebuild_recorded(levels, frame->nFrameCount, frame->nWidth, frame->nHeight,
                                              (frame->dwFlags & TEXTURE_ZERO_TRANSPARENT) != 0,
                                              g_abFullBrightPalette, RR_FAR_TEXTURE_STRAYS, ours ? &record : NULL);
    if (changed) {
        family_pixels += changed;
        ++family_images;
    }
    if (ours) active_ticks += now() - start;
    return changed;
}

void rr95_far_texture_colors_shape(void *data)
{
    struct AnimShape *shape = data;
    if (!rr95_far_texture_colors_enabled() || !shape) return;
#if defined(_WIN64)
    size_t count = rr95_rran_frame_count(shape);
    for (size_t i = 0; i < count; ++i)
        rr95_far_texture_colors_image(rr95_rran_frame(shape, (int)i)->pSource);
#else
    if (!shape->pFrameInfo) return;
    int count = shape->pFrameInfo[SHAPE_INFO_FRAME_COUNT];
    for (int i = 0; i < count; ++i)
        if (shape->aFrames[i].pSource) rr95_far_texture_colors_image(shape->aFrames[i].pSource);
#endif
}

#if defined(_WIN64)
static void fix_frame(void *frame, void *unused)
{
    (void)unused;
    rr95_far_texture_colors_image(frame);
}

static void fix_shape(void *shape, void *unused)
{
    (void)unused;
    rr95_far_texture_colors_shape(shape);
}

void rr95_far_texture_colors_maf_family(int family, const RR95MafFamily *bound)
{
    if (!rr95_far_texture_colors_enabled() || !bound || !bound->image) return;
    rr95_far_texture_colors_begin_sized(family, (void *)bound->image, bound->image_size);
    rr95_sprite_assets_visit(bound->sprites, RR95_SPRITE_FRAME, fix_frame, NULL);
    rr95_sprite_assets_visit(bound->sprites, RR95_SPRITE_RRAN, fix_shape, NULL);
    rr95_far_texture_colors_family(family);
}
#endif

void rr95_far_texture_colors_family(int family)
{
    bool ours = mine();
    const char *source = "";
    double ms = 0;

    if (ours) {
        LONGLONG start = now();
        if (mode == APPLY) {
            rr_far_texture_cache_apply(hit, active_data, active_size);
            family_pixels = hit->count;
            family_images = hit->images;
            source = ", from the cache";
        } else if (rr_far_texture_cache_store(&cache, (uint32_t)family, (uint32_t)active_size, active_key,
                                              family_images, &record)) {
            save_cache();
            source = ", worked out and cached";
        } else {
            source = ", worked out, not cached";
        }
        active_ticks += now() - start;
        ms = to_ms(active_ticks);
        total_ms += ms;
    }
    if (family_images && family >= 0 && family < LOGGED_FAMILIES && !logged[family]) {
        logged[family] = true;
        shim_log("far texture colors: family %d, %u pixels in %u images%s, %.2f ms (%.1f ms in all)", family,
                 family_pixels, family_images, source, ms, total_ms);
    }
    family_pixels = family_images = 0;
    if (ours) {
        mode = IDLE;
        owner = 0;
        hit = NULL;
        active_data = NULL;
        ReleaseSRWLockExclusive(&lock);
    }
}
