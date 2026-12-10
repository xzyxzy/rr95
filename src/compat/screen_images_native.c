#include "jpeg_windows_types.h"
#include "screen_images_native.h"
#include "restroom_pictures_bridge.h"
#include "SCRATCH.H"
#include "../renderer/full_color_picture.h"

#include <setjmp.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "jpeg/jpeglib.h"

STATIC_ASSERT(sizeof(struct jpeg_decompress_struct) == 0x248, JpegContextSize);
STATIC_ASSERT(sizeof(struct jpeg_error_mgr) == 0xa8, JpegErrorSize);
STATIC_ASSERT(sizeof(jpeg_component_info) == 0x60, JpegComponentSize);
STATIC_ASSERT(offsetof(struct jpeg_decompress_struct, dct_method) == 0x54, JpegDctOffset);
STATIC_ASSERT(offsetof(struct jpeg_decompress_struct, dither_mode) == 0x5c, JpegDitherOffset);
STATIC_ASSERT(offsetof(struct jpeg_decompress_struct, output_scanline) == 0x90, JpegScanlineOffset);
STATIC_ASSERT(RR_PICTURE_WIDTH * RR_PICTURE_HEIGHT * sizeof(WORD) == SCREEN_FRAME_BYTES, ScreenFrameSize);

extern ScreenScratchState g_ScreenImageCache;
char *__fastcall BuildAssetPath(const char *directory, const char *name, const char *extension);

typedef struct ScreenJpegError {
    struct jpeg_error_mgr manager;
    jmp_buf jump;
} ScreenJpegError;

typedef struct ScreenJpeg {
    struct jpeg_decompress_struct context;
    ScreenJpegError error;
} ScreenJpeg;

static void decode_error(j_common_ptr context)
{
    longjmp(((ScreenJpegError *)context->err)->jump, 1);
}

static void quiet(j_common_ptr context) { (void)context; }

static bool decode_rows(ScreenJpeg *jpeg, FILE *file, WORD *frame)
{
    j_decompress_ptr context = &jpeg->context;
    context->err = jpeg_std_error(&jpeg->error.manager);
    context->err->error_exit = decode_error;
    context->err->output_message = quiet;
    if (setjmp(jpeg->error.jump)) return false;

    jpeg_create_decompress(context);
    jpeg_stdio_src(context, file);
    uint32_t x, y;
    if (jpeg_read_header(context, TRUE) != JPEG_HEADER_OK ||
        !rr_full_color_origin(context->image_width, context->image_height, &x, &y)) return false;
    const bool rgb555 = context->jpeg_color_space == JCS_YCbCr;
    if (!rgb555 && context->jpeg_color_space != JCS_GRAYSCALE && context->jpeg_color_space != JCS_RGB)
        return false;
    context->dct_method = JDCT_IFAST;
    context->dither_mode = JDITHER_FS;
    /* The game's separate YCbCr converter writes RGB555; merged upsampling writes RGB triples. */
    context->do_fancy_upsampling = TRUE;
    if (!jpeg_start_decompress(context)) return false;
    while (context->output_scanline < context->output_height) {
        WORD *destination = frame + (size_t)(y + context->output_scanline) * RR_PICTURE_WIDTH + x;
        JSAMPLE samples[RR_PICTURE_WIDTH * 3];
        JSAMPROW row = rgb555 ? (JSAMPROW)destination : samples;
        if (jpeg_read_scanlines(context, &row, 1) != 1) return false;
        if (!rgb555) {
            const int components = context->output_components;
            for (JDIMENSION i = 0; i < context->output_width; ++i, row += components) {
                unsigned red = row[0] >> 3;
                unsigned green = components == 1 ? red : row[1] >> 3;
                unsigned blue = components == 1 ? red : row[2] >> 3;
                destination[i] = (WORD)((red << 10) | (green << 5) | blue);
            }
        }
    }
    return jpeg_finish_decompress(context) && !context->err->num_warnings;
}

static bool decode_image(const char *path, WORD *frame)
{
    FILE *file = path && frame ? fopen(path, "rb") : NULL;
    if (!file) return false;
    /* The decoder and error state must survive a longjmp, including partial creation. */
    ScreenJpeg *jpeg = calloc(1, sizeof(*jpeg));
    bool loaded = false;
    if (jpeg) {
        loaded = decode_rows(jpeg, file, frame);
        jpeg_destroy_decompress(&jpeg->context);
        free(jpeg);
    }
    fclose(file);
    return loaded;
}

void __fastcall LoadImageFile(const char *path, const char *name, void *pixels)
{
    (void)name;
    decode_image(path, pixels);
}

void InitializeScreenScratchBuffers(void)
{
    ScreenScratchState *cache = &g_ScreenImageCache;
    if (cache->pAllocation) return;
    /* Cache storage is temporary and does not need a mark in the race arena. */
    BYTE *frames = calloc(SCREEN_CACHE_SLOTS, SCREEN_FRAME_BYTES);
    if (!frames) return;
    for (unsigned i = 0; i < SCREEN_CACHE_SLOTS; ++i)
        cache->records[i].pFrame = frames + i * SCREEN_FRAME_BYTES;
    cache->pAllocation = frames;
}

void ShutdownSubsystems(void)
{
    ScreenScratchState *cache = &g_ScreenImageCache;
    free(cache->pAllocation);
    memset(cache, 0, sizeof(*cache));
}

static WORD *use_record(ScreenScratchState *cache, ScreenScratchRecord *hit)
{
    for (unsigned i = 0; i < SCREEN_CACHE_SLOTS; ++i) {
        ScreenScratchRecord *record = &cache->records[i];
        if (record->nRank > hit->nRank) --record->nRank;
    }
    hit->nRank = SCREEN_CACHE_SLOTS - 1;
    return hit->pFrame;
}

WORD *__fastcall LoadScreenImage(const char *name)
{
    ScreenScratchState *cache = &g_ScreenImageCache;
    if (!cache->pAllocation || !name || !*name || strlen(name) >= sizeof(cache->records[0].szName)) return NULL;
    for (unsigned i = 0; i < SCREEN_CACHE_SLOTS; ++i) {
        ScreenScratchRecord *record = &cache->records[i];
        if (!strcmp(record->szName, name)) return use_record(cache, record);
    }

    /* Resolve by name so an evicted base cannot be mistaken for unrelated art. */
    const char *base_name = !strncmp(name, "Postcard/", 9) ? "Postcard" :
                            !strncmp(name, "Street/", 7) ? "Street" : NULL;
    const WORD *base = base_name ? LoadScreenImage(base_name) : NULL;
    if (base_name && !base) return NULL;
    const char *path = rr95_restroom_asset(BuildAssetPath, "Images/", name, ".JPG");
    if (!path) path = rr95_restroom_asset(BuildAssetPath, "Images/", name, ".RRI");
    if (!path) return NULL;

    ScreenScratchRecord *target = NULL;
    for (unsigned i = 0; i < SCREEN_CACHE_SLOTS; ++i) {
        ScreenScratchRecord *record = &cache->records[i];
        if (record->pFrame == base) continue;
        if (!target || !record->szName[0] || (target->szName[0] && record->nRank <= target->nRank))
            target = record;
    }
    target->szName[0] = '\0';
    if (base) memcpy(target->pFrame, base, SCREEN_FRAME_BYTES);
    else memset(target->pFrame, 0, SCREEN_FRAME_BYTES);
    if (!decode_image(path, target->pFrame)) return NULL;
    strcpy(target->szName, name);
    return use_record(cache, target);
}
