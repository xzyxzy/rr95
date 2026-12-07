#include "../compat/jpeg_windows_types.h"
#include "full_color_pictures.h"
#include "../renderer/full_color_picture.h"
#include "../settings/feature_flags.h"

#include <io.h>
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "jpeg/jpeglib.h"

void shim_log(const char *format, ...);

extern char g_szGamePath[256];

enum { SLOTS = 4, NAME_SIZE = 260 };

typedef struct Slot {
    char name[NAME_SIZE];
    uint32_t *pixels;
    uint64_t generation, used;
} Slot;

typedef struct Failure {
    struct jpeg_error_mgr manager;
    jmp_buf jump;
} Failure;

static bool enabled = true;
static Slot slots[SLOTS];
static uint64_t generations, uses;

bool rr95_full_color_pictures_startup(RRSettings *settings)
{
    enabled = true;
    bool ok = rr_feature_flag_load_default(settings, "RR95FullColorPictures", true, &enabled);
    shim_log("full-color pictures: %s", enabled ? "on" : "off, original pictures stay 16-bit");
    return ok;
}

bool rr95_full_color_pictures_enabled(void)
{
    return enabled;
}

static void fail(j_common_ptr context)
{
    longjmp(((Failure *)context->err)->jump, 1);
}

static void quiet(j_common_ptr context)
{
    (void)context;
}

static void restore_range(j_decompress_ptr context)
{
    JSAMPLE *table = context->sample_range_limit;
    for (int i = 0; i <= MAXJSAMPLE; ++i) table[i] = (JSAMPLE)i;
    for (int i = MAXJSAMPLE + 1; i < 2 * (MAXJSAMPLE + 1) + CENTERJSAMPLE; ++i) table[i] = MAXJSAMPLE;
    for (int i = 0; i < CENTERJSAMPLE; ++i) table[4 * (MAXJSAMPLE + 1) + i] = (JSAMPLE)i;
}

static void convert(const JSAMPLE *line, uint32_t width, int components, uint32_t *out)
{
    if (components == 3) {
        rr_full_color_ycc_row(line, width, out);
        return;
    }
    for (uint32_t i = 0; i < width; ++i) out[i] = (uint32_t)line[i] * 0x010101u;
}

bool rr95_full_color_picture_decode(const char *path, uint32_t *frame)
{
    FILE *file = path && frame ? fopen(path, "rb") : NULL;
    if (!file) return false;
    struct jpeg_decompress_struct context;
    Failure failure;
    JSAMPLE line[RR_PICTURE_WIDTH * 3];
    JSAMPROW rows[1] = {line};
    context.err = jpeg_std_error(&failure.manager);
    failure.manager.error_exit = fail;
    failure.manager.output_message = quiet;
    if (setjmp(failure.jump)) {
        jpeg_destroy_decompress(&context);
        fclose(file);
        return false;
    }
    jpeg_create_decompress(&context);
    jpeg_stdio_src(&context, file);
    jpeg_read_header(&context, TRUE);
    if (context.jpeg_color_space != JCS_YCbCr && context.jpeg_color_space != JCS_GRAYSCALE) fail((j_common_ptr)&context);
    context.out_color_space = context.jpeg_color_space;
    context.dct_method = JDCT_ISLOW;
    jpeg_start_decompress(&context);
    restore_range(&context);
    uint32_t x = 0, y = 0, width = context.output_width, height = context.output_height;
    int components = context.output_components;
    if ((components != 3 && components != 1) || !rr_full_color_origin(width, height, &x, &y))
        fail((j_common_ptr)&context);
    while (context.output_scanline < height) {
        uint32_t row = context.output_scanline;
        if (jpeg_read_scanlines(&context, rows, 1) != 1) fail((j_common_ptr)&context);
        convert(line, width, components, frame + (size_t)(y + row) * RR_PICTURE_WIDTH + x);
    }
    jpeg_finish_decompress(&context);
    bool clean = failure.manager.num_warnings == 0;
    jpeg_destroy_decompress(&context);
    fclose(file);
    return clean;
}

static bool find(const char *name, const char *extension, char *path, size_t size)
{
    int n = snprintf(path, size, "%s/Images/%s%s", g_szGamePath, name, extension);
    if (n > 0 && (size_t)n < size && !access(path, 0)) return true;
    n = snprintf(path, size, "Images/%s%s", name, extension);
    return n > 0 && (size_t)n < size && !access(path, 0);
}

static bool decode_named(const char *name, uint32_t *frame)
{
    char path[NAME_SIZE * 2];
    return (find(name, ".JPG", path, sizeof path) || find(name, ".RRI", path, sizeof path)) &&
           rr95_full_color_picture_decode(path, frame);
}

static Slot *lookup(const char *name);

static uint32_t *build(const char *name)
{
    uint32_t *frame = calloc((size_t)RR_PICTURE_WIDTH * RR_PICTURE_HEIGHT, sizeof *frame);
    if (!frame) return NULL;
    bool postcard = !strncmp(name, "Postcard/", 9);
    const char *shared_name = postcard ? "Postcard" : !strncmp(name, "Street/", 7) ? "Street" : NULL;
    if (shared_name) {
        Slot *shared = lookup(shared_name);
        if (!shared || !shared->pixels) {
            free(frame);
            return NULL;
        }
        if (postcard) {
            for (uint32_t y = 0; y < RR_PICTURE_HEIGHT; ++y)
                memcpy(frame + (size_t)y * RR_PICTURE_WIDTH,
                       shared->pixels + (size_t)y * RR_PICTURE_WIDTH, 243 * sizeof *frame);
        } else {
            memcpy(frame, shared->pixels, (size_t)RR_PICTURE_WIDTH * RR_PICTURE_HEIGHT * sizeof *frame);
        }
    }
    if (!decode_named(name, frame)) {
        free(frame);
        return NULL;
    }
    return frame;
}

static Slot *lookup(const char *name)
{
    if (!name || !*name || strlen(name) >= NAME_SIZE) return NULL;
    for (int i = 0; i < SLOTS; ++i) {
        if (slots[i].used && !strcmp(slots[i].name, name)) {
            slots[i].used = ++uses;
            return &slots[i];
        }
    }
    uint32_t *pixels = build(name);
    Slot *oldest = &slots[0];
    for (int i = 1; i < SLOTS; ++i)
        if (slots[i].used < oldest->used) oldest = &slots[i];
    free(oldest->pixels);
    snprintf(oldest->name, sizeof oldest->name, "%s", name);
    oldest->pixels = pixels;
    oldest->generation = ++generations;
    oldest->used = ++uses;
    shim_log(pixels ? "full-color pictures: %s decoded in full color" : "full-color pictures: %s has no readable picture",
             name);
    return oldest;
}

const uint32_t *rr95_full_color_picture(const char *name, uint64_t *generation)
{
    Slot *slot = enabled ? lookup(name) : NULL;
    if (!slot || !slot->pixels) return NULL;
    if (generation) *generation = slot->generation;
    return slot->pixels;
}
