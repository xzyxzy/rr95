#include <SDL3/SDL.h>
#include <stdio.h>
#include <string.h>

#include "../src/platform/sdl3/platform_sdl3.h"
#include "../src/platform/window_place.h"
#include "../src/renderer/wide_layout.h"
#include "../src/renderer/detail_art.h"

static int failures;

#define CHECK(condition)                                                        \
    do {                                                                        \
        if (!(condition)) {                                                     \
            fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #condition); \
            ++failures;                                                         \
        }                                                                       \
    } while (0)

static bool next_event(const RRPlatformApi *platform_api, RRPlatform *platform, RREvent *event)
{
    bool has_event = false;
    return platform_api->poll_event(platform, event, &has_event) == RR_OK && has_event;
}

typedef struct AudioProbe {
    SDL_AtomicInt frames;
    SDL_AtomicInt calls;
} AudioProbe;

static void probe_mix(void *user, float *stereo, uint32_t frames)
{
    AudioProbe *probe = user;
    for (uint32_t i = 0; i < frames * 2; ++i) {
        stereo[i] = 0.25f;
    }
    SDL_AddAtomicInt(&probe->frames, (int)frames);
    SDL_AddAtomicInt(&probe->calls, 1);
}

static void test_default_window(const RRPlatformApi *api, RRPlatform *platform)
{
    RRWindowDesc desc = {"fresh window", 1280, 960, RR_WINDOW_RESIZABLE | RR_WINDOW_HIDDEN | RR_WINDOW_DEFAULT_SIZE};
    RRWindow *window = NULL;
    CHECK(api->window_create(platform, &desc, &window) == RR_OK);
    if (!window) {
        fprintf(stderr, "fresh window: %s\n", api->last_error(platform));
        return;
    }
    SDL_Rect bounds;
    CHECK(SDL_GetDisplayUsableBounds(SDL_GetPrimaryDisplay(), &bounds));
    RRPlaceRect preferred = {0, 0, 1280, 960}, area = {bounds.x, bounds.y, bounds.w, bounds.h};
    RRPlaceRect expected = rr_place_default_window(&preferred, 31, 8, &area);
    RRWindowSettings normal;
    CHECK(api->window_query(window, &normal) == RR_OK && !normal.fullscreen);
    CHECK(normal.width == (uint32_t)expected.width && normal.height == (uint32_t)expected.height);
    RRWindowPlacement placement;
    CHECK(api->window_get_placement(window, &placement) == RR_OK);
    CHECK(placement.width == normal.width && placement.height == normal.height);
    api->window_destroy(window);

    desc.flags = RR_WINDOW_RESIZABLE | RR_WINDOW_HIDDEN;
    desc.width = 960;
    desc.height = 720;
    CHECK(api->window_create(platform, &desc, &window) == RR_OK);
    if (!window) return;
    CHECK(api->window_query(window, &normal) == RR_OK && normal.width == 960 && normal.height == 720);
    api->window_destroy(window);
}

static void test_audio(void)
{
    SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "dummy");
    const RRAudioApi *audio_api = rr_audio_sdl3();
    AudioProbe probe;
    SDL_SetAtomicInt(&probe.frames, 0);
    SDL_SetAtomicInt(&probe.calls, 0);
    RRAudio *audio = NULL;
    RRAudioDesc bad = {0, probe_mix, &probe};
    CHECK(audio_api->open(&bad, &audio) == RR_ERROR_ARGUMENT && !audio);
    RRAudioDesc desc = {44100, probe_mix, &probe};
    CHECK(audio_api->open(&desc, &audio) == RR_OK && audio);
    if (!audio) {
        fprintf(stderr, "audio: %s\n", audio_api->last_error());
        return;
    }
    CHECK(!strcmp(audio_api->driver_name(audio), "dummy"));
    for (int i = 0; i < 200 && SDL_GetAtomicInt(&probe.frames) < 4410; ++i) {
        SDL_Delay(5);
    }
    CHECK(SDL_GetAtomicInt(&probe.frames) >= 4410);
    CHECK(audio_api->set_paused(audio, true) == RR_OK);
    SDL_Delay(30);
    int paused_frames = SDL_GetAtomicInt(&probe.frames);
    SDL_Delay(60);
    CHECK(SDL_GetAtomicInt(&probe.frames) == paused_frames);
    CHECK(audio_api->set_paused(audio, false) == RR_OK);
    for (int i = 0; i < 200 && SDL_GetAtomicInt(&probe.frames) == paused_frames; ++i) {
        SDL_Delay(5);
    }
    CHECK(SDL_GetAtomicInt(&probe.frames) > paused_frames);
    audio_api->close(audio);
}

static Uint32 pixel_at(SDL_Surface *surface, int x, int y)
{
    SDL_Surface *converted = SDL_ConvertSurface(surface, SDL_PIXELFORMAT_XRGB8888);
    Uint32 value = 0;
    if (converted) {
        memcpy(&value, (Uint8 *)converted->pixels + y * converted->pitch + x * 4, 4);
        SDL_DestroySurface(converted);
    }
    return value & 0x00ffffffu;
}

static void test_twin_upload(const RRRendererApi *api, RRRenderer *renderer, RRSurface *frame, const char *directory)
{
    enum { W = 64, H = 32 };
    uint32_t pixels[W * H];
    RRTwinTone tone = {.identity = true};
    RRTwinFrame twin = {.pixels = pixels, .width = W, .height = H, .pitch = W, .tone = &tone};
    for (unsigned i = 0; i < W * H; ++i)
        pixels[i] = (i % W < W / 2 ? 0x01123456u : 0x0f89abcdu);
    uint32_t first = rr_renderer_sdl3_captured_frames(renderer);
    char folder[1024], path[1100];
    snprintf(folder, sizeof folder, "%s/twin-upload", directory);
    SDL_CreateDirectory(folder);
    CHECK(rr_renderer_sdl3_set_capture(renderer, folder, first + 4) == RR_OK);
    CHECK(api->present_twin(renderer, frame, &twin, NULL) == RR_OK);
    snprintf(path, sizeof path, "%s/frame_%04u.png", folder, (unsigned)first);
    SDL_Surface *image = SDL_LoadPNG(path);
    CHECK(image != NULL && rr_renderer_sdl3_captured_frames(renderer) == first + 1);
    if (image) {
        CHECK(pixel_at(image, 0, 0) == 0x123456 && pixel_at(image, image->w - 1, image->h - 1) == 0x89abcd);
        SDL_DestroySurface(image);
    }
    /* Changing just the writer tag is neither a visible change nor a new capture. */
    for (unsigned i = 0; i < W * H; ++i) pixels[i] ^= 0x03000000u;
    CHECK(api->present_twin(renderer, frame, &twin, NULL) == RR_OK);
    CHECK(rr_renderer_sdl3_captured_frames(renderer) == first + 1);
    tone.identity = false;
    tone.green[0x34] = 0x71;
    CHECK(api->present_twin(renderer, frame, &twin, NULL) == RR_OK);
    snprintf(path, sizeof path, "%s/frame_%04u.png", folder, (unsigned)first + 1);
    image = SDL_LoadPNG(path);
    CHECK(image != NULL && rr_renderer_sdl3_captured_frames(renderer) == first + 2);
    if (image) {
        CHECK(pixel_at(image, 0, 0) == 0x007100 && pixel_at(image, image->w - 1, image->h - 1) == 0);
        SDL_DestroySurface(image);
    }
}

static void test_scaling(const RRPlatformApi *platform_api, RRPlatform *platform,
                         const RRRendererApi *renderer_api, const char *directory)
{
    RRWindowDesc desc = {"scaling", 1000, 700, RR_WINDOW_RESIZABLE};
    RRWindow *window = NULL;
    CHECK(platform_api->window_create(platform, &desc, &window) == RR_OK);
    if (!window) return;
    const uint32_t sources[] = {640, 320, 640}; /* Menus/high-res, low-res, inset canvas. */
    for (unsigned i = 0; i < 3; ++i) {
        uint32_t width = sources[i], height = width * 3 / 4;
        RRRenderMode mode = {width, height, RR_PIXEL_XRGB8888};
        RRRenderer *renderer = NULL;
        CHECK(renderer_api->initialize(window, &mode, &renderer) == RR_OK);
        if (!renderer) continue;
        CHECK(renderer_api->set_integer_scaling(renderer, true) == RR_OK);
        RRSurfaceDesc frame_desc = {width, height, RR_PIXEL_XRGB8888};
        RRSurface *frame = NULL;
        CHECK(renderer_api->surface_create(renderer, &frame_desc, &frame) == RR_OK);
        CHECK(renderer_api->surface_fill(frame, NULL, 0x00112233) == RR_OK);
        if (i == 2) {
            RRRect inset = {160, 120, 320, 240};
            CHECK(renderer_api->surface_fill(frame, &inset, 0x00445566) == RR_OK);
        }
        RRRect corner = {0, 0, 1, 1};
        CHECK(renderer_api->surface_fill(frame, &corner, 0x00ff0000) == RR_OK);
        char folder[1024], path[1100];
        snprintf(folder, sizeof folder, "%s/scale_%u", directory, i);
        SDL_CreateDirectory(folder);
        CHECK(rr_renderer_sdl3_set_capture(renderer, folder, 10) == RR_OK);
        CHECK(renderer_api->present(renderer, frame) == RR_OK);
        snprintf(path, sizeof path, "%s/frame_0000.png", folder);
        SDL_Surface *image = SDL_LoadPNG(path);
        CHECK(image != NULL);
        if (image) {
            CHECK(image->w == 1000 && image->h == 700);
            int scale = 1000 / (int)width;
            if (700 / (int)height < scale) scale = 700 / (int)height;
            int x = (1000 - (int)width * scale) / 2, y = (700 - (int)height * scale) / 2;
            CHECK(pixel_at(image, 0, 0) == 0);
            CHECK(pixel_at(image, x, y) == 0xff0000);
            CHECK(pixel_at(image, x + scale - 1, y + scale - 1) == 0xff0000);
            CHECK(pixel_at(image, x + scale, y) == 0x112233);
            if (i == 2) CHECK(pixel_at(image, x + 160 * scale, y + 120 * scale) == 0x445566);
            float logical_x, logical_y;
            CHECK(renderer_api->window_to_logical(renderer, x + scale * 0.5f, y + scale * 0.5f,
                                                  &logical_x, &logical_y) == RR_OK);
            CHECK(logical_x > 0.49f && logical_x < 0.51f && logical_y > 0.49f && logical_y < 0.51f);
            SDL_DestroySurface(image);
        }
        uint32_t blue = 0x000000ff;
        RRRect overlay = {(int32_t)(width / 2), (int32_t)(height / 2), 1, 1};
        CHECK(renderer_api->overlay_set(renderer, &blue, 1, 1, &overlay) == RR_OK);
        CHECK(renderer_api->present(renderer, frame) == RR_OK);
        snprintf(path, sizeof path, "%s/frame_0001.png", folder);
        image = SDL_LoadPNG(path);
        CHECK(image != NULL);
        if (image) {
            CHECK(pixel_at(image, 500, 350) == 0x0000ff);
            SDL_DestroySurface(image);
        }
        CHECK(platform_api->window_set_size(window, 1001, 701) == RR_OK);
        CHECK(renderer_api->present(renderer, frame) == RR_OK);
        CHECK(renderer_api->set_integer_scaling(renderer, false) == RR_OK);
        CHECK(renderer_api->present(renderer, frame) == RR_OK);
        CHECK(renderer_api->set_integer_scaling(renderer, true) == RR_OK);
        CHECK(platform_api->window_set_size(window, 320, 240) == RR_OK);
        CHECK(renderer_api->present(renderer, frame) == RR_OK); /* Fits instead of clipping 640x480. */
        CHECK(rr_renderer_sdl3_captured_frames(renderer) >= 4);
        snprintf(path, sizeof path, "%s/frame_%04u.png", folder,
                 (unsigned)rr_renderer_sdl3_captured_frames(renderer) - 1);
        image = SDL_LoadPNG(path);
        CHECK(image != NULL);
        if (image) {
            CHECK(image->w == 320 && image->h == 240);
            CHECK(pixel_at(image, 319, 239) == 0x112233);
            SDL_DestroySurface(image);
        }
        RRRenderMode switched = {width == 640 ? 320 : 640, width == 640 ? 240 : 480, RR_PIXEL_XRGB8888};
        CHECK(renderer_api->set_mode(renderer, &switched) == RR_OK);
        RRWindowSettings query;
        CHECK(platform_api->window_query(window, &query) == RR_OK && query.width == 320 && query.height == 240);
        renderer_api->shutdown(renderer);
        CHECK(platform_api->window_set_size(window, 1000, 700) == RR_OK);
    }
    uint32_t count = 0;
    CHECK(platform_api->display_count(platform, &count) == RR_OK && count > 0);
    RRDisplayInfo info;
    CHECK(platform_api->display_info(platform, 0, &info) == RR_OK && info.primary);
    CHECK(platform_api->display_info(platform, count + 1, &info) == RR_ERROR_NOT_FOUND);
    RRWindowSettings settings = {1000, 700, 255, false};
    CHECK(platform_api->window_configure(window, &settings) == RR_OK);
    CHECK(platform_api->window_query(window, &settings) == RR_OK && settings.monitor == 255);
    settings.width = 1100; /* A missing monitor stays chosen through later window changes. */
    CHECK(platform_api->window_configure(window, &settings) == RR_OK);
    CHECK(platform_api->window_query(window, &settings) == RR_OK && settings.width == 1100 && settings.monitor == 255);
    platform_api->window_destroy(window);
}

static void test_hd_overlay(const RRPlatformApi *platform_api, RRPlatform *platform,
                            const RRRendererApi *renderer_api, const char *directory)
{
    RRWindow *window = NULL;
    RRWindowDesc desc = {"HD overlay", 1280, 960, RR_WINDOW_RESIZABLE};
    CHECK(platform_api->window_create(platform, &desc, &window) == RR_OK);
    RRRenderer *renderer = NULL;
    RRRenderMode mode = {640, 480, RR_PIXEL_XRGB8888};
    CHECK(renderer_api->initialize(window, &mode, &renderer) == RR_OK);
    if (!renderer) return;
    RRSurface *frame = NULL;
    RRSurfaceDesc surface = {640, 480, RR_PIXEL_XRGB8888};
    CHECK(renderer_api->surface_create(renderer, &surface, &frame) == RR_OK);
    CHECK(renderer_api->surface_fill(frame, NULL, 0) == RR_OK);
    uint32_t *pixels = SDL_malloc(1280 * 960 * 4);
    CHECK(pixels != NULL);
    if (pixels) {
        for (unsigned y = 0; y < 960; ++y)
            for (unsigned x = 0; x < 1280; ++x) pixels[y * 1280 + x] = x % 2 ? 0x000000ff : 0x00ff0000;
        RRRect fit = {0, 0, 640, 480};
        CHECK(renderer_api->overlay_set_smooth(renderer, true) == RR_OK);
        CHECK(renderer_api->overlay_set(renderer, pixels, 1280, 960, &fit) == RR_OK);
        char folder[1024], path[1100];
        snprintf(folder, sizeof folder, "%s/hd-overlay", directory);
        SDL_CreateDirectory(folder);
        CHECK(rr_renderer_sdl3_set_capture(renderer, folder, 8) == RR_OK);
        CHECK(renderer_api->present(renderer, frame) == RR_OK);
        snprintf(path, sizeof path, "%s/frame_0000.png", folder);
        SDL_Surface *image = SDL_LoadPNG(path);
        CHECK(image != NULL);
        if (image) {
            CHECK(image->w == 1280 && image->h == 960);
            /* A 640x480 intermediate would lose these source-resolution stripes. */
            for (unsigned x = 0; x < 8; ++x) CHECK(pixel_at(image, x, 400) == (x % 2 ? 0x0000ff : 0xff0000));
            SDL_DestroySurface(image);
        }
        CHECK(platform_api->window_set_size(window, 1280, 720) == RR_OK);
        CHECK(renderer_api->set_integer_scaling(renderer, false) == RR_OK);
        CHECK(renderer_api->present(renderer, frame) == RR_OK);
        snprintf(path, sizeof path, "%s/frame_0001.png", folder);
        image = SDL_LoadPNG(path);
        CHECK(image != NULL);
        if (image) {
            CHECK(image->w == 1280 && image->h == 720);
            CHECK(pixel_at(image, 0, 300) == 0 && pixel_at(image, 1279, 300) == 0);
            CHECK(pixel_at(image, 161, 300) != 0 && pixel_at(image, 1118, 300) != 0);
            SDL_DestroySurface(image);
        }
        CHECK(renderer_api->overlay_set_smooth(renderer, false) == RR_OK);
        CHECK(renderer_api->overlay_set(renderer, NULL, 0, 0, NULL) == RR_OK);
        CHECK(renderer_api->present(renderer, frame) == RR_OK);
        SDL_free(pixels);
    }
    renderer_api->shutdown(renderer);
    platform_api->window_destroy(window);
}

typedef struct FillCase {
    int window_width, window_height;
    uint32_t video_width, video_height;
    bool smooth, fill, integer;
    int inside_x, inside_y, outside_x, outside_y;
} FillCase;

static void test_fill_overlay(const RRPlatformApi *platform_api, RRPlatform *platform,
                              const RRRendererApi *renderer_api, const char *directory)
{
    RRWindow *window = NULL;
    RRWindowDesc desc = {"Video fill", 1600, 900, RR_WINDOW_RESIZABLE};
    CHECK(platform_api->window_create(platform, &desc, &window) == RR_OK);
    RRRenderer *renderer = NULL;
    RRRenderMode mode = {640, 480, RR_PIXEL_XRGB8888};
    CHECK(renderer_api->initialize(window, &mode, &renderer) == RR_OK);
    if (!renderer) return;
    RRSurface *frame = NULL;
    RRSurfaceDesc surface = {640, 480, RR_PIXEL_XRGB8888};
    CHECK(renderer_api->surface_create(renderer, &surface, &frame) == RR_OK);
    CHECK(renderer_api->surface_fill(frame, NULL, 0) == RR_OK);
    uint32_t *pixels = SDL_malloc(1458 * 1080 * 4);
    CHECK(pixels != NULL);
    char folder[1024], path[1100];
    snprintf(folder, sizeof folder, "%s/video-fill", directory);
    SDL_CreateDirectory(folder);
    CHECK(rr_renderer_sdl3_set_capture(renderer, folder, 16) == RR_OK);
    /* 1458x1080 lands at 192,0 1215x900 in 1600x900; the 640x480 canvas alone would end at y 900 - 60. */
    const FillCase cases[] = {
        {1600, 900, 1458, 1080, true, true, true, 200, 0, 100, 450},
        {1600, 900, 1458, 1080, true, true, true, 1400, 899, 1500, 450},
        {1600, 900, 1458, 1080, true, false, true, 800, 450, 200, 10},
        {1280, 960, 1458, 1080, true, true, true, 0, 7, 640, 4},
        {800, 1000, 1458, 1080, true, true, false, 400, 205, 400, 200},
        {1920, 1080, 320, 192, false, true, true, 161, 61, 159, 500},
        {1920, 1080, 320, 192, false, true, true, 1759, 1019, 1760, 500},
        {1920, 1080, 320, 192, false, true, false, 61, 0, 59, 500},
        {1920, 1080, 320, 192, false, false, false, 800, 540, 400, 30},
    };
    for (unsigned i = 0; pixels && i < sizeof cases / sizeof cases[0]; ++i) {
        const FillCase *c = &cases[i];
        uint32_t color = 0x0040c080u + i;
        for (size_t p = 0; p < (size_t)c->video_width * c->video_height; ++p) pixels[p] = color;
        CHECK(platform_api->window_set_size(window, c->window_width, c->window_height) == RR_OK);
        CHECK(renderer_api->set_integer_scaling(renderer, c->integer) == RR_OK);
        RRLayoutRect fit = rr_wide_fit(640, 480, c->video_width, c->video_height, false);
        RRRect canvas = {fit.x, fit.y, (uint32_t)fit.width, (uint32_t)fit.height};
        CHECK(renderer_api->overlay_set_smooth(renderer, c->smooth) == RR_OK);
        CHECK(renderer_api->overlay_set_fill(renderer, c->fill) == RR_OK);
        CHECK(renderer_api->overlay_set(renderer, pixels, c->video_width, c->video_height, &canvas) == RR_OK);
        uint32_t before = rr_renderer_sdl3_captured_frames(renderer);
        CHECK(renderer_api->present(renderer, frame) == RR_OK);
        CHECK(rr_renderer_sdl3_captured_frames(renderer) == before + 1);
        snprintf(path, sizeof path, "%s/frame_%04u.png", folder, (unsigned)before);
        SDL_Surface *image = SDL_LoadPNG(path);
        CHECK(image != NULL);
        if (image) {
            CHECK(image->w == c->window_width && image->h == c->window_height);
            Uint32 inside = pixel_at(image, c->inside_x, c->inside_y), outside = pixel_at(image, c->outside_x, c->outside_y);
            if (inside != color || outside) fprintf(stderr, "fill case %u: inside %06x outside %06x\n", i, inside, outside);
            CHECK(inside == color && outside == 0);
            SDL_DestroySurface(image);
        }
    }
    CHECK(renderer_api->overlay_set_fill(renderer, false) == RR_OK);
    CHECK(renderer_api->overlay_set(renderer, NULL, 0, 0, NULL) == RR_OK);
    float logical_x, logical_y;
    CHECK(renderer_api->window_to_logical(renderer, 960.0f, 540.0f, &logical_x, &logical_y) == RR_OK);
    CHECK(logical_x > 319.0f && logical_x < 321.0f && logical_y > 239.0f && logical_y < 241.0f);
    SDL_free(pixels);
    renderer_api->shutdown(renderer);
    platform_api->window_destroy(window);
}

static bool near_color(Uint32 value, Uint32 expected, int tolerance)
{
    for (int shift = 0; shift < 24; shift += 8) {
        int a = (int)(value >> shift & 0xff), b = (int)(expected >> shift & 0xff);
        if (a - b > tolerance || b - a > tolerance) return false;
    }
    return true;
}

static SDL_Surface *present_and_read(const RRRendererApi *renderer_api, RRRenderer *renderer, RRSurface *frame,
                                     const char *folder, unsigned index)
{
    char path[1100];
    CHECK(renderer_api->present(renderer, frame) == RR_OK);
    snprintf(path, sizeof path, "%s/frame_%04u.png", folder, index);
    SDL_Surface *image = SDL_LoadPNG(path);
    CHECK(image != NULL);
    return image;
}

static void test_widescreen(const RRPlatformApi *platform_api, RRPlatform *platform,
                            const RRRendererApi *renderer_api, const char *directory)
{
    RRWindowDesc desc = {"widescreen", 1000, 500, RR_WINDOW_RESIZABLE};
    RRWindow *window = NULL;
    CHECK(platform_api->window_create(platform, &desc, &window) == RR_OK);
    if (!window) return;
    RRRenderMode mode = {640, 480, RR_PIXEL_RGB565};
    RRRenderer *renderer = NULL;
    CHECK(renderer_api->initialize(window, &mode, &renderer) == RR_OK);
    if (!renderer) return;
    CHECK(renderer_api->set_integer_scaling(renderer, true) == RR_OK);
    uint32_t output_width = 0, output_height = 0;
    CHECK(renderer_api->output_size(renderer, &output_width, &output_height) == RR_OK);
    CHECK(output_width == 1000 && output_height == 500);
    RRSurfaceDesc menu = {640, 480, RR_PIXEL_RGB565};
    RRSurface *frame = NULL, *original = NULL, *dimmed = NULL;
    CHECK(renderer_api->surface_create(renderer, &menu, &frame) == RR_OK);
    CHECK(renderer_api->surface_create(renderer, &menu, &original) == RR_OK);
    CHECK(renderer_api->surface_create(renderer, &menu, &dimmed) == RR_OK);
    RRRect game = {100, 100, 20, 20}, dark = {300, 200, 40, 40};
    CHECK(renderer_api->surface_fill(original, NULL, 0x8410) == RR_OK);
    CHECK(renderer_api->surface_fill(dimmed, NULL, 0x4208) == RR_OK);
    CHECK(renderer_api->surface_fill(frame, NULL, 0x8410) == RR_OK);
    CHECK(renderer_api->surface_fill(frame, &game, 0xf800) == RR_OK);
    CHECK(renderer_api->surface_fill(frame, &dark, 0x4208) == RR_OK);
    char folder[1024], art[1100];
    snprintf(folder, sizeof folder, "%s/widescreen", directory);
    SDL_CreateDirectory(folder);
    CHECK(rr_renderer_sdl3_set_capture(renderer, folder, 10) == RR_OK);

    RRPresentation off = {.menu = true};
    CHECK(renderer_api->set_presentation(renderer, &off) == RR_OK);
    SDL_Surface *image = present_and_read(renderer_api, renderer, frame, folder, 0);
    if (image) {
        CHECK(pixel_at(image, 5, 250) == 0 && pixel_at(image, 500, 250) == 0x848284);
        SDL_DestroySurface(image);
    }

    RRPresentation blurred = {.widescreen = true, .menu = true};
    CHECK(renderer_api->set_presentation(renderer, &blurred) == RR_OK);
    image = present_and_read(renderer_api, renderer, frame, folder, 1);
    if (image) {
        CHECK(pixel_at(image, 5, 250) != 0 && pixel_at(image, 995, 250) != 0);
        CHECK(pixel_at(image, 180, 10) == 0x848284 && pixel_at(image, 180 + 100, 10 + 100) == 0xff0000);
        SDL_DestroySurface(image);
    }
    float x = 0, y = 0;
    CHECK(renderer_api->window_to_logical(renderer, 180.5f, 10.5f, &x, &y) == RR_OK);
    CHECK(x > 0.49f && x < 0.51f && y > 0.49f && y < 0.51f);

    snprintf(art, sizeof art, "%s/Main-wide.png", folder);
    SDL_Surface *picture = SDL_CreateSurface(1600, 900, SDL_PIXELFORMAT_XRGB8888);
    CHECK(picture && SDL_FillSurfaceRect(picture, NULL, 0x0000c000) && SDL_SavePNG(picture, art));
    SDL_DestroySurface(picture);
    RRPresentation with_art = {.widescreen = true, .menu = true, .art_path = art, .art_original = original,
                               .art_dimmed = dimmed};
    CHECK(renderer_api->set_presentation(renderer, &with_art) == RR_OK);
    image = present_and_read(renderer_api, renderer, frame, folder, 2);
    if (image) {
        /* 889x500 art centered in 1000x500; the 667x500 menu shares its scale at its left edge. */
        int left = 55;
        float scale = 500.0f / 480.0f;
        CHECK(near_color(pixel_at(image, left + (int)(50 * scale), (int)(50 * scale)), 0x00c000, 2));
        CHECK(pixel_at(image, left + (int)(110 * scale), (int)(110 * scale)) == 0xff0000);
        CHECK(near_color(pixel_at(image, left + (int)(320 * scale), (int)(220 * scale)), 0x006000, 3));
        CHECK(near_color(pixel_at(image, 500, 495), 0x00c000, 2));
        CHECK(pixel_at(image, 2, 250) != 0 && near_color(pixel_at(image, 2, 250), 0x007000, 0x30));
        SDL_DestroySurface(image);
    }
    CHECK(renderer_api->window_to_logical(renderer, 55.0f + 100.5f * 667 / 640, 100.5f * 500 / 480, &x, &y) == RR_OK);
    CHECK(x > 100.45f && x < 100.55f && y > 100.45f && y < 100.55f);

    RRRect menu_rect;
    CHECK(renderer_api->menu_rect(renderer, &with_art, &menu_rect) == RR_OK);
    CHECK(menu_rect.x == 55 && menu_rect.y == 0 && menu_rect.width == 667 && menu_rect.height == 500);
    static uint32_t text[667 * 500];
    text[10 * 667 + 10] = 0xffff0000u;
    with_art.text_pixels = text;
    with_art.text_width = 667;
    with_art.text_height = 500;
    with_art.text_generation = 1;
    CHECK(renderer_api->set_presentation(renderer, &with_art) == RR_OK);
    image = present_and_read(renderer_api, renderer, frame, folder, 3);
    if (image) {
        CHECK(pixel_at(image, 55 + 10, 10) == 0xff0000);
        CHECK(near_color(pixel_at(image, 55 + 12, 10), 0x00c000, 2));
        SDL_DestroySurface(image);
    }

    RRPresentation race = {.widescreen = true};
    RRRenderMode wide = {960, 480, RR_PIXEL_RGB565};
    CHECK(renderer_api->set_mode(renderer, &wide) == RR_OK);
    RRSurfaceDesc race_desc = {960, 480, RR_PIXEL_RGB565};
    RRSurface *race_frame = NULL;
    CHECK(renderer_api->surface_create(renderer, &race_desc, &race_frame) == RR_OK);
    CHECK(renderer_api->surface_fill(race_frame, NULL, 0x001f) == RR_OK);
    CHECK(renderer_api->set_presentation(renderer, &race) == RR_OK);
    image = present_and_read(renderer_api, renderer, race_frame, folder, 4);
    if (image) {
        CHECK(pixel_at(image, 21, 10) == 0x0000ff && pixel_at(image, 978, 489) == 0x0000ff);
        CHECK(pixel_at(image, 19, 250) == 0 && pixel_at(image, 500, 9) == 0);
        SDL_DestroySurface(image);
    }
    renderer_api->shutdown(renderer);
    platform_api->window_destroy(window);
}

static void test_menu_backdrop(const RRPlatformApi *platform_api, RRPlatform *platform,
                               const RRRendererApi *api, const char *directory)
{
    RRWindowDesc desc = {"menu backdrop", 1280, 960, RR_WINDOW_RESIZABLE};
    RRWindow *window = NULL;
    RRRenderer *renderer = NULL;
    RRRenderMode mode = {640, 480, RR_PIXEL_RGB565};
    CHECK(platform_api->window_create(platform, &desc, &window) == RR_OK);
    CHECK(api->initialize(window, &mode, &renderer) == RR_OK);
    if (!renderer) return;
    RRSurfaceDesc surface_desc = {640, 480, RR_PIXEL_RGB565};
    RRSurface *frame = NULL, *original = NULL, *dimmed = NULL;
    CHECK(api->surface_create(renderer, &surface_desc, &frame) == RR_OK);
    CHECK(api->surface_create(renderer, &surface_desc, &original) == RR_OK);
    CHECK(api->surface_create(renderer, &surface_desc, &dimmed) == RR_OK);
    CHECK(api->surface_fill(frame, NULL, 0) == RR_OK);
    CHECK(api->surface_fill(original, NULL, 0) == RR_OK);
    CHECK(api->surface_fill(dimmed, NULL, 0) == RR_OK);
    static uint8_t backdrop[640 * 480];
    static uint32_t text[640 * 480];
    for (int y = 0; y < 480; ++y) for (int x = 0; x < 640; ++x)
        backdrop[y * 640 + x] = (x < 229 && y < 431) || (x >= 316 && x < 607 && y >= 122 && y < 191) ?
                               RR_MENU_BACKDROP_DIMMED : RR_MENU_BACKDROP_ORIGINAL;
    /* Isolated ambiguous pixels and native transparent text must not inherit a block majority. */
    backdrop[430 * 640 + 228] = RR_MENU_BACKDROP_ORIGINAL;
    backdrop[440 * 640 + 230] = RR_MENU_BACKDROP_DIMMED;
    text[10 * 640 + 10] = 0x80800000u;
    text[10 * 640 + 12] = 0x80000000u;
    char folder[1024], art[1100];
    snprintf(folder, sizeof folder, "%s/menu-backdrop", directory);
    SDL_CreateDirectory(folder);
    snprintf(art, sizeof art, "%s/Test.png", folder);
    SDL_Surface *picture = SDL_CreateSurface(640, 480, SDL_PIXELFORMAT_XRGB8888);
    CHECK(picture && SDL_FillSurfaceRect(picture, NULL, 0x00c000) && SDL_SavePNG(picture, art));
    SDL_DestroySurface(picture);
    CHECK(rr_renderer_sdl3_set_capture(renderer, folder, 8) == RR_OK);
    const uint32_t sizes[][2] = {{1280, 960}, {960, 720}, {1000, 500}, {900, 680}};
    for (unsigned i = 0; i < sizeof sizes / sizeof sizes[0]; ++i) {
        CHECK(platform_api->window_set_size(window, sizes[i][0], sizes[i][1]) == RR_OK);
        RRPresentation presentation = {.menu = true, .widescreen = i >= 2, .art_path = art,
            .art_original = original, .art_dimmed = dimmed, .art_backdrop = backdrop,
            .text_pixels = text, .text_width = 640, .text_height = 480, .text_generation = 1, .text_native = true};
        RRRect rect;
        CHECK(api->menu_rect(renderer, &presentation, &rect) == RR_OK);
        CHECK(api->set_presentation(renderer, &presentation) == RR_OK);
        SDL_Surface *image = present_and_read(api, renderer, frame, folder, i);
        SDL_Surface *rgb = image ? SDL_ConvertSurface(image, SDL_PIXELFORMAT_XRGB8888) : NULL;
        CHECK(rgb != NULL);
        if (rgb) {
            unsigned wrong = 0;
            for (uint32_t y = 0; y < rect.height; ++y) {
                const uint32_t *row = (const uint32_t *)((const uint8_t *)rgb->pixels + (rect.y + y) * rgb->pitch);
                /* The software sampler chooses the lower texel at an exact nearest-neighbor tie. */
                uint32_t sy = ((2 * y + 1) * 480 - 1) / (2 * rect.height);
                for (uint32_t x = 0; x < rect.width; ++x) {
                    uint32_t sx = ((2 * x + 1) * 640 - 1) / (2 * rect.width);
                    uint32_t expected = backdrop[sy * 640 + sx] == RR_MENU_BACKDROP_DIMMED ? 0x006000 : 0x00c000;
                    if (sy == 10 && sx == 10) expected = 0x803000;
                    if (sy == 10 && sx == 12) expected = 0x003000;
                    wrong += !near_color(row[rect.x + x], expected, 2);
                }
            }
            CHECK(wrong == 0);
            if (wrong) fprintf(stderr, "menu backdrop size %ux%u: %u wrong pixels\n", sizes[i][0], sizes[i][1], wrong);
            SDL_DestroySurface(rgb);
        }
        if (image) SDL_DestroySurface(image);
    }
    /* A backdrop-only change must also change capture identity when all game pixels are black. */
    backdrop[0] = RR_MENU_BACKDROP_ORIGINAL;
    RRPresentation changed = {.menu = true, .widescreen = true, .art_path = art, .art_original = original,
        .art_dimmed = dimmed, .art_backdrop = backdrop, .text_pixels = text,
        .text_width = 640, .text_height = 480, .text_generation = 1, .text_native = true};
    CHECK(api->set_presentation(renderer, &changed) == RR_OK);
    CHECK(api->present(renderer, frame) == RR_OK);
    CHECK(rr_renderer_sdl3_captured_frames(renderer) == 5);
    api->shutdown(renderer);
    platform_api->window_destroy(window);
}

static void test_menu_fills(const RRPlatformApi *platform_api, RRPlatform *platform,
                            const RRRendererApi *api, const char *directory)
{
    const uint32_t sizes[][2] = {{1280, 960}, {1280, 720}, {1000, 700}};
    for (int format = RR_PIXEL_RGB555; format <= RR_PIXEL_RGB565; ++format) {
        RRWindowDesc desc = {"menu fills", 1280, 960, RR_WINDOW_RESIZABLE};
        RRWindow *window = NULL;
        RRRenderer *renderer = NULL;
        RRRenderMode mode = {640, 480, (RRPixelFormat)format};
        CHECK(platform_api->window_create(platform, &desc, &window) == RR_OK);
        CHECK(api->initialize(window, &mode, &renderer) == RR_OK);
        if (!renderer) continue;
        RRSurfaceDesc surface_desc = {640, 480, (RRPixelFormat)format};
        RRSurface *frame = NULL, *original = NULL, *dimmed = NULL;
        CHECK(api->surface_create(renderer, &surface_desc, &frame) == RR_OK);
        CHECK(api->surface_create(renderer, &surface_desc, &original) == RR_OK);
        CHECK(api->surface_create(renderer, &surface_desc, &dimmed) == RR_OK);
        RRSurfaceMap a, b;
        CHECK(api->surface_map(original, RR_MAP_WRITE, &a) == RR_OK);
        CHECK(api->surface_map(dimmed, RR_MAP_WRITE, &b) == RR_OK);
        const uint16_t colors[] = {0, 1, 0x0421, 0x7bef};
        for (int y = 0; y < 480; ++y) for (int x = 0; x < 640; ++x) {
            uint16_t color = colors[(x / 7 + y / 5) % 4];
            ((uint16_t *)((uint8_t *)a.pixels + y * a.pitch_bytes))[x] = color;
            ((uint16_t *)((uint8_t *)b.pixels + y * b.pitch_bytes))[x] =
                (color & (format == RR_PIXEL_RGB555 ? 0x7bde : 0xf7de)) >> 1;
        }
        CHECK(api->surface_unmap(original) == RR_OK);
        CHECK(api->surface_unmap(dimmed) == RR_OK);
        static uint8_t backdrop[640 * 480];
        char folder[1024], art[1100];
        snprintf(folder, sizeof folder, "%s/menu-fills-%d", directory, format);
        CHECK(SDL_CreateDirectory(folder));
        snprintf(art, sizeof art, "%s/Test-wide.png", folder);
        SDL_Surface *picture = SDL_CreateSurface(853, 480, SDL_PIXELFORMAT_XRGB8888);
        CHECK(picture && SDL_FillSurfaceRect(picture, NULL, 0x00c000) && SDL_SavePNG(picture, art));
        if (picture) SDL_DestroySurface(picture);
        CHECK(rr_renderer_sdl3_set_capture(renderer, folder, 32) == RR_OK);
        unsigned capture = 0;
        for (unsigned i = 0; i < sizeof sizes / sizeof *sizes; ++i) {
            CHECK(platform_api->window_set_size(window, sizes[i][0], sizes[i][1]) == RR_OK);
            memset(backdrop, RR_MENU_BACKDROP_ORIGINAL, sizeof backdrop);
            CHECK(api->surface_blit(frame, NULL, original, NULL, 0) == RR_OK);
            RRRect filled = {23, 31, 67, 82};
            CHECK(api->surface_fill(frame, &filled, 0) == RR_OK);
            for (int y = 31; y < 113; ++y) for (int x = 23; x < 90; ++x)
                backdrop[y * 640 + x] = RR_MENU_BACKDROP_FILLED;
            RRPresentation presentation = {.menu = true, .widescreen = i != 0, .art_path = art,
                .art_original = original, .art_dimmed = dimmed, .art_backdrop = backdrop};
            RRRect rect;
            CHECK(api->menu_rect(renderer, &presentation, &rect) == RR_OK);
            SDL_Surface *image = present_and_read(api, renderer, frame, folder, capture++);
            SDL_Surface *rgb = image ? SDL_ConvertSurface(image, SDL_PIXELFORMAT_XRGB8888) : NULL;
            CHECK(rgb != NULL);
            if (rgb) {
                unsigned wrong = 0;
                for (uint32_t y = 0; y < rect.height; ++y) {
                    const uint32_t *row = (const uint32_t *)((const uint8_t *)rgb->pixels + (rect.y + y) * rgb->pitch);
                    uint32_t sy = ((2 * y + 1) * 480 - 1) / (2 * rect.height);
                    for (uint32_t x = 0; x < rect.width; ++x) {
                        uint32_t sx = ((2 * x + 1) * 640 - 1) / (2 * rect.width);
                        uint32_t expected = backdrop[sy * 640 + sx] == RR_MENU_BACKDROP_FILLED ? 0 : 0x00c000;
                        wrong += !near_color(row[rect.x + x], expected, 2);
                    }
                }
                CHECK(wrong == 0);
                SDL_DestroySurface(rgb);
            }
            if (image) SDL_DestroySurface(image);
            CHECK(api->surface_fill(frame, NULL, 0) == RR_OK);
            memset(backdrop, RR_MENU_BACKDROP_FILLED, sizeof backdrop);
            CHECK(api->set_presentation(renderer, &presentation) == RR_OK);
            image = present_and_read(api, renderer, frame, folder, capture++);
            rgb = image ? SDL_ConvertSurface(image, SDL_PIXELFORMAT_XRGB8888) : NULL;
            CHECK(rgb != NULL);
            if (rgb) {
                unsigned wrong = 0;
                for (int y = 0; y < rgb->h; ++y) {
                    const uint32_t *row = (const uint32_t *)((const uint8_t *)rgb->pixels + y * rgb->pitch);
                    for (int x = 0; x < rgb->w; ++x) wrong += !near_color(row[x], 0, 0);
                }
                CHECK(wrong == 0);
                SDL_DestroySurface(rgb);
            }
            if (image) SDL_DestroySurface(image);
            CHECK(api->surface_blit(frame, NULL, original, NULL, 0) == RR_OK);
            memset(backdrop, RR_MENU_BACKDROP_ORIGINAL, sizeof backdrop);
            CHECK(api->set_presentation(renderer, &presentation) == RR_OK);
            image = present_and_read(api, renderer, frame, folder, capture++);
            rgb = image ? SDL_ConvertSurface(image, SDL_PIXELFORMAT_XRGB8888) : NULL;
            CHECK(rgb != NULL);
            if (rgb) {
                const uint32_t *row = (const uint32_t *)((const uint8_t *)rgb->pixels + (rgb->h / 2) * rgb->pitch);
                CHECK(near_color(row[rgb->w / 2], 0x00c000, 2));
                SDL_DestroySurface(rgb);
            }
            if (image) SDL_DestroySurface(image);
        }
        api->shutdown(renderer);
        platform_api->window_destroy(window);
    }
}

static void test_smooth_race_software(const RRPlatformApi *platform_api, RRPlatform *platform,
                                      const RRRendererApi *api, const char *directory)
{
    RRWindowDesc desc = {"smooth race", 1000, 750, RR_WINDOW_RESIZABLE};
    RRWindow *window = NULL;
    RRRenderer *renderer = NULL;
    RRRenderMode mode = {160, 120, RR_PIXEL_INDEX8};
    CHECK(platform_api->window_create(platform, &desc, &window) == RR_OK);
    CHECK(api->initialize(window, &mode, &renderer) == RR_OK);
    if (!renderer) return;
    RRSurfaceDesc surface = {200, 120, RR_PIXEL_INDEX8};
    RRSurface *frame = NULL;
    RRPalette *palette = NULL;
    RRColor colors[256] = {0};
    colors[1] = (RRColor){255, 0, 0, 255};
    colors[2] = (RRColor){0, 0, 255, 255};
    CHECK(api->surface_create(renderer, &surface, &frame) == RR_OK);
    CHECK(api->palette_create(renderer, colors, &palette) == RR_OK);
    CHECK(api->surface_attach_palette(frame, palette) == RR_OK);
    RRRect left = {0, 0, 80, 120}, right = {80, 0, 120, 120};
    CHECK(api->surface_fill(frame, &left, 1) == RR_OK && api->surface_fill(frame, &right, 2) == RR_OK);
    char folder[1024];
    snprintf(folder, sizeof folder, "%s/smooth-race", directory);
    SDL_CreateDirectory(folder);
    CHECK(rr_renderer_sdl3_set_capture(renderer, folder, 2) == RR_OK);
    CHECK(api->set_integer_scaling(renderer, false) == RR_OK);
    RRPresentation crisp = {0}, smooth = {.smooth = true};
    CHECK(api->set_presentation(renderer, &crisp) == RR_OK);
    SDL_Surface *before = present_and_read(api, renderer, frame, folder, 0);
    CHECK(api->set_presentation(renderer, &smooth) == RR_OK);
    SDL_Surface *after = present_and_read(api, renderer, frame, folder, 1);
    SDL_Surface *a = before ? SDL_ConvertSurface(before, SDL_PIXELFORMAT_XRGB8888) : NULL;
    SDL_Surface *b = after ? SDL_ConvertSurface(after, SDL_PIXELFORMAT_XRGB8888) : NULL;
    CHECK(a && b && a->w == 1000 && a->h == 750 && b->w == 1000 && b->h == 750);
    if (a && b && a->w == b->w && a->h == b->h) {
        int differ = 0, mixed = 0;
        for (int y = 0; y < a->h; ++y)
            for (int x = 0; x < a->w; ++x) {
                Uint32 p = ((Uint32 *)((Uint8 *)a->pixels + y * a->pitch))[x] & 0xffffff;
                Uint32 q = ((Uint32 *)((Uint8 *)b->pixels + y * b->pitch))[x] & 0xffffff;
                differ += p != q;
                mixed += q != 0 && q != 0xff0000 && q != 0x0000ff;
            }
        CHECK(differ == 0 && mixed == 0);
        CHECK(pixel_at(after, 498, 375) == 0xff0000 && pixel_at(after, 502, 375) == 0x0000ff);
    }
    if (a) SDL_DestroySurface(a);
    if (b) SDL_DestroySurface(b);
    if (before) SDL_DestroySurface(before);
    if (after) SDL_DestroySurface(after);
    for (uint32_t i = 0; i < 48; ++i) {
        RRRenderMode next = {160 + i, 120, RR_PIXEL_INDEX8};
        CHECK(api->set_mode(renderer, &next) == RR_OK);
        CHECK(api->set_presentation(renderer, i & 1 ? &smooth : &crisp) == RR_OK);
        CHECK(api->present(renderer, frame) == RR_OK);
    }
    api->shutdown(renderer);
    platform_api->window_destroy(window);
}

static void check_hud_frame(const RRRendererApi *api, RRRenderer *renderer, RRSurface *frame,
                            const char *folder, unsigned index, const RRPresentation *hud)
{
    CHECK(api->set_presentation(renderer, hud) == RR_OK);
    SDL_Surface *image = present_and_read(api, renderer, frame, folder, index);
    if (!image) return;
    for (uint32_t y = 0; y < hud->hud_height; ++y)
        for (uint32_t x = 0; x < hud->hud_width; ++x)
            CHECK(pixel_at(image, hud->hud_x + (int)x, hud->hud_y + (int)y) ==
                  (hud->hud_pixels[y * hud->hud_width + x] & 0xffffff));
    SDL_DestroySurface(image);
}

static void test_race_layers(const RRPlatformApi *platform_api, RRPlatform *platform,
                             const RRRendererApi *api, const char *directory)
{
    RRWindowDesc desc = {"race prompts", 128, 64, RR_WINDOW_RESIZABLE};
    RRWindow *window = NULL;
    RRRenderer *renderer = NULL;
    RRRenderMode mode = {64, 32, RR_PIXEL_INDEX8};
    CHECK(platform_api->window_create(platform, &desc, &window) == RR_OK);
    CHECK(api->initialize(window, &mode, &renderer) == RR_OK);
    if (!renderer) return;
    RRSurfaceDesc surface = {64, 32, RR_PIXEL_INDEX8};
    RRSurface *frame = NULL;
    RRPalette *palette = NULL;
    RRColor colors[256] = {0};
    colors[1] = (RRColor){64, 32, 16, 255};
    CHECK(api->surface_create(renderer, &surface, &frame) == RR_OK);
    CHECK(api->palette_create(renderer, colors, &palette) == RR_OK);
    CHECK(api->surface_attach_palette(frame, palette) == RR_OK);
    CHECK(api->surface_fill(frame, NULL, 1) == RR_OK);
    uint32_t pixels[64 * 32] = {0};
    for (int y = 10; y < 20; ++y) for (int x = 10; x < 20; ++x) pixels[y * 64 + x] = 0xffffc864;
    RRPresentation layer = {.text_pixels = pixels, .text_width = 64, .text_height = 32,
        .text_generation = 1ull << 63, .text_native = true};
    char folder[1024];
    snprintf(folder, sizeof folder, "%s/race-prompts", directory);
    SDL_CreateDirectory(folder);
    CHECK(rr_renderer_sdl3_set_capture(renderer, folder, 8) == RR_OK);
    CHECK(api->set_integer_scaling(renderer, true) == RR_OK);
    CHECK(api->set_presentation(renderer, &layer) == RR_OK);
    SDL_Surface *image = present_and_read(api, renderer, frame, folder, 0);
    if (image) {
        CHECK(pixel_at(image, 25, 25) == 0xffc864 && pixel_at(image, 5, 5) == 0x402010);
        SDL_DestroySurface(image);
    }
    colors[1] = (RRColor){16, 8, 4, 255};
    CHECK(api->palette_set_entries(palette, 1, 1, colors + 1) == RR_OK);
    image = present_and_read(api, renderer, frame, folder, 1);
    if (image) {
        CHECK(pixel_at(image, 25, 25) == 0xffc864 && pixel_at(image, 5, 5) == 0x100804);
        SDL_DestroySurface(image);
    }
    RRPresentation hidden = {0};
    CHECK(api->set_presentation(renderer, &hidden) == RR_OK);
    image = present_and_read(api, renderer, frame, folder, 2);
    if (image) { CHECK(pixel_at(image, 25, 25) == 0x100804); SDL_DestroySurface(image); }

    uint32_t card[6 * 4];
    for (unsigned i = 0; i < 6 * 4; ++i) card[i] = 0xff552200 + i;
    RRPresentation hud = {.hud_pixels = card, .hud_width = 6, .hud_height = 4, .hud_x = 12, .hud_y = 8,
                          .hud_generation = 20, .hud_dirty = {2, 1, 2, 2}};
    check_hud_frame(api, renderer, frame, folder, 3, &hud); /* New texture needs all pixels. */
    ++hud.hud_generation;
    card[1 * 6 + 2] = 0xff303090;
    card[2 * 6 + 3] = 0xff6060c0;
    check_hud_frame(api, renderer, frame, folder, 4, &hud); /* Subrect uses the whole image's pitch. */
    hud.hud_generation += 2;
    card[0] = 0xff445566; /* This change belonged to the skipped generation. */
    card[2 * 6 + 3] = 0xffaaccee;
    check_hud_frame(api, renderer, frame, folder, 5, &hud);
    ++hud.hud_generation;
    hud.hud_width = 5;
    check_hud_frame(api, renderer, frame, folder, 6, &hud);
    ++hud.hud_generation;
    hud.hud_dirty.x = -1;
    card[0] = 0xff336699;
    check_hud_frame(api, renderer, frame, folder, 7, &hud); /* Invalid hint falls back to the full image. */
    api->shutdown(renderer);
    platform_api->window_destroy(window);
}

static SDL_Surface *solid_png(const char *path, SDL_PixelFormat format, int width, int height, const Uint8 *pixel)
{
    SDL_Surface *image = SDL_CreateSurface(width, height, format);
    if (!image) return NULL;
    Uint8 alpha = format == SDL_PIXELFORMAT_ABGR8888 ? pixel[3] : 255;
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x) SDL_WriteSurfacePixel(image, x, y, pixel[0], pixel[1], pixel[2], alpha);
    CHECK(SDL_SavePNG(image, path));
    return image;
}

static void test_detail_art(const RRPlatformApi *platform_api, RRPlatform *platform, const char *directory)
{
    char root[768], folder[896], base[1024], shared[1024], detail[1024];
    snprintf(root, sizeof root, "%s/detail", directory);
    snprintf(folder, sizeof folder, "%s/Postcard", root);
    CHECK(SDL_CreateDirectory(folder));
    snprintf(base, sizeof base, "%s/BASE-wide.png", folder);
    snprintf(shared, sizeof shared, "%s/Postcard-wide.png", root);
    snprintf(detail, sizeof detail, "%s/City-wide.png", folder);
    SDL_RemovePath(shared);
    const Uint8 cork[] = {10, 200, 0, 255}, card[] = {250, 20, 255, 255}, frame[] = {9, 9, 9, 255};
    SDL_DestroySurface(solid_png(base, SDL_PIXELFORMAT_RGB24, 64, 48, frame));
    SDL_DestroySurface(solid_png(detail, SDL_PIXELFORMAT_RGB24, 40, 48, card));
    uint32_t width = 0, height = 0;
    uint8_t *rgba = NULL;
    CHECK(platform_api->image_load_rgba(platform, detail, &width, &height, &rgba) != RR_OK);
    CHECK(strstr(platform_api->last_error(platform), "missing postcard left") != NULL);
    SDL_DestroySurface(solid_png(shared, SDL_PIXELFORMAT_RGB24, 64, 48, cork));
    CHECK(platform_api->image_load_rgba(platform, detail, &width, &height, &rgba) != RR_OK);
    CHECK(strstr(platform_api->last_error(platform), "missing postcard left") != NULL);
    SDL_DestroySurface(solid_png(detail, SDL_PIXELFORMAT_RGB24, 64, 48, card));
    CHECK(platform_api->image_load_rgba(platform, detail, &width, &height, &rgba) == RR_OK);
    CHECK(width == 64 && height == 48 && rgba && !memcmp(rgba, card, 4));
    platform_api->image_free(rgba);
    rgba = NULL;
    SDL_DestroySurface(solid_png(shared, SDL_PIXELFORMAT_RGB24, 24, 48, cork));
    SDL_DestroySurface(solid_png(detail, SDL_PIXELFORMAT_RGB24, 40, 48, card));
    CHECK(platform_api->image_load_rgba(platform, detail, &width, &height, &rgba) == RR_OK);
    CHECK(width == 64 && height == 48);
    if (rgba) {
        CHECK(!memcmp(rgba + 23 * 4, cork, 4));
        CHECK(!memcmp(rgba + 24 * 4, card, 4));
        CHECK(!memcmp(rgba + (47 * 64 + 63) * 4, card, 4));
        platform_api->image_free(rgba);
        rgba = NULL;
    }
    uint32_t measured_width, measured_height;
    CHECK(rr_detail_art_size(detail, &measured_width, &measured_height));
    CHECK(measured_width == 64 && measured_height == 48);
    CHECK(platform_api->image_load_rgba(platform, shared, &width, &height, &rgba) == RR_OK);
    if (rgba) {
        const uint8_t black[] = {0, 0, 0, 255};
        CHECK(width == 64 && height == 48 && !memcmp(rgba + 23 * 4, cork, 4));
        CHECK(!memcmp(rgba + 24 * 4, black, 4));
        platform_api->image_free(rgba);
        rgba = NULL;
    }
    SDL_DestroySurface(solid_png(detail, SDL_PIXELFORMAT_RGB24, 40, 49, card));
    CHECK(!rr_detail_art_size(detail, &measured_width, &measured_height));
    CHECK(platform_api->image_load_rgba(platform, detail, &width, &height, &rgba) != RR_OK);
    CHECK(strstr(platform_api->last_error(platform), "40x49") != NULL);
    CHECK(SDL_RemovePath(base) && SDL_RemovePath(shared));
    CHECK(platform_api->image_load_rgba(platform, detail, &width, &height, &rgba) != RR_OK);
    CHECK(strstr(platform_api->last_error(platform), "missing postcard left") != NULL);

    SDL_DestroySurface(solid_png(shared, SDL_PIXELFORMAT_RGB24, 680, 941, cork));
    SDL_DestroySurface(solid_png(base, SDL_PIXELFORMAT_RGB24, 1672, 941, frame));
    const char *const restrooms[] = {"RestB", "Rest2", "Rest3", "Rest4", "RestA", "Rest6"};
    const Uint8 edge[] = {1, 2, 3, 255};
    for (size_t i = 0; i < sizeof restrooms / sizeof restrooms[0]; ++i) {
        snprintf(detail, sizeof detail, "%s/%s-wide.png", folder, restrooms[i]);
        Uint8 photo[] = {(Uint8)(i * 40), 20, 30, 255};
        SDL_Surface *image = solid_png(detail, SDL_PIXELFORMAT_RGB24, 992, 941, photo);
        CHECK(image != NULL);
        if (!image) continue;
        SDL_WriteSurfacePixel(image, 0, 0, edge[0], edge[1], edge[2], edge[3]);
        SDL_WriteSurfacePixel(image, 991, 940, edge[0], edge[1], edge[2], edge[3]);
        CHECK(SDL_SavePNG(image, detail));
        SDL_DestroySurface(image);
        CHECK(rr_detail_art_size(detail, &measured_width, &measured_height));
        CHECK(measured_width == 1672 && measured_height == 941);
        CHECK(platform_api->image_load_rgba(platform, detail, &width, &height, &rgba) == RR_OK);
        CHECK(width == 1672 && height == 941);
        if (rgba && width == 1672 && height == 941) {
            CHECK(!memcmp(rgba + 679 * 4, cork, 4));
            CHECK(!memcmp(rgba + 680 * 4, edge, 4));
            CHECK(!memcmp(rgba + 681 * 4, photo, 4));
            CHECK(!memcmp(rgba + ((size_t)940 * width + 1670) * 4, photo, 4));
            CHECK(!memcmp(rgba + ((size_t)940 * width + 1671) * 4, edge, 4));
        }
        platform_api->image_free(rgba);
        rgba = NULL;
    }
}

static void write_region(const char *path, const char *text)
{
    FILE *file = fopen(path, "wb");
    CHECK(file != NULL);
    if (file) { fputs(text, file); fclose(file); }
}

static void test_street_region(const RRPlatformApi *api, RRPlatform *platform, const char *directory)
{
    char root[768], folder[896], base[1024], detail[1024], rect[1024], legacy[1024];
    snprintf(root, sizeof root, "%s/street-region", directory);
    snprintf(folder, sizeof folder, "%s/STREET", root);
    CHECK(SDL_CreateDirectory(folder));
    snprintf(base, sizeof base, "%s/STREET-wide.png", root);
    snprintf(detail, sizeof detail, "%s/Klub-lit.png", folder);
    snprintf(rect, sizeof rect, "%s/Klub-lit.rect", folder);
    snprintf(legacy, sizeof legacy, "%s/BASE-wide.png", folder);
    const Uint8 cork[] = {10, 200, 0, 255}, card[] = {250, 20, 255, 255}, wrong[] = {1, 2, 3, 255};
    SDL_DestroySurface(solid_png(base, SDL_PIXELFORMAT_RGB24, 1672, 941, cork));
    SDL_DestroySurface(solid_png(legacy, SDL_PIXELFORMAT_RGB24, 1672, 941, wrong));
    SDL_Surface *patch = solid_png(detail, SDL_PIXELFORMAT_ABGR8888, 114, 138, card);
    if (patch) {
        SDL_WriteSurfacePixel(patch, 1, 1, 0, 0, 0, 0);
        CHECK(SDL_SavePNG(patch, detail));
        SDL_DestroySurface(patch);
    }
    write_region(rect, "RR95_REGION 1 555 518 1672 941\n");
    Uint32 x, y, width, height;
    CHECK(rr_detail_art_has_region(detail));
    CHECK(rr_detail_art_place(detail, 1672, 941, 114, 138, &x, &y) && x == 555 && y == 518);
    CHECK(rr_detail_art_size(detail, &width, &height) && width == 1672 && height == 941);
    uint8_t *rgba = NULL;
    CHECK(api->image_load_rgba(platform, detail, &width, &height, &rgba) == RR_OK);
    if (rgba) {
        CHECK(!memcmp(rgba + ((size_t)518 * width + 554) * 4, cork, 4));
        CHECK(!memcmp(rgba + ((size_t)518 * width + 555) * 4, card, 4));
        CHECK(!memcmp(rgba + ((size_t)519 * width + 556) * 4, cork, 4));
        CHECK(!memcmp(rgba + ((size_t)655 * width + 668) * 4, card, 4));
        CHECK(!memcmp(rgba + ((size_t)656 * width + 668) * 4, cork, 4));
        api->image_free(rgba);
        rgba = NULL;
    }
    SDL_DestroySurface(solid_png(base, SDL_PIXELFORMAT_RGB24, 64, 48, cork));
    SDL_DestroySurface(solid_png(detail, SDL_PIXELFORMAT_RGB24, 25, 5, card));
    write_region(rect, "RR95_REGION 1 20 15 64 48\n");
    CHECK(api->image_load_rgba(platform, detail, &width, &height, &rgba) == RR_OK);
    CHECK(width == 64 && height == 48);
    if (rgba) {
        CHECK(!memcmp(rgba + (15 * 64 + 19) * 4, cork, 4));
        CHECK(!memcmp(rgba + (15 * 64 + 20) * 4, card, 4));
        CHECK(!memcmp(rgba + (19 * 64 + 44) * 4, card, 4));
        CHECK(!memcmp(rgba + (19 * 64 + 45) * 4, cork, 4));
        api->image_free(rgba);
        rgba = NULL;
    }
    const char *invalid[] = {"RR95_REGION 2 20 15 64 48\n", "RR95_REGION 1 20 15 64 49\n",
        "RR95_REGION 1 50 15 64 48\n", "RR95_REGION 1 -1 15 64 48\n", "RR95_REGION 1 20 15 64 48 extra\n"};
    for (size_t i = 0; i < sizeof invalid / sizeof invalid[0]; ++i) {
        write_region(rect, invalid[i]);
        CHECK(!rr_detail_art_size(detail, &width, &height));
        CHECK(api->image_load_rgba(platform, detail, &width, &height, &rgba) != RR_OK);
    }
    CHECK(SDL_RemovePath(base) && SDL_RemovePath(legacy));
    CHECK(api->image_load_rgba(platform, detail, &width, &height, &rgba) != RR_OK);
    CHECK(strstr(api->last_error(platform), "Street region base") != NULL);
}

static void test_text_input(const RRPlatformApi *api, RRPlatform *platform)
{
    RRWindow *window = NULL;
    CHECK(api->window_create(platform, &(RRWindowDesc){"text input", 64, 32, RR_WINDOW_HIDDEN}, &window) == RR_OK);
    if (!window) return;
    SDL_Window *handle = rr_platform_sdl3_window_handle(window);
#ifdef _WIN32
    CHECK(SDL_TextInputActive(handle));
#else
    CHECK(!SDL_TextInputActive(handle));
    CHECK(rr_platform_sdl3_text_input(window, true) == RR_OK && SDL_TextInputActive(handle));
    CHECK(rr_platform_sdl3_text_input(window, true) == RR_OK && SDL_TextInputActive(handle));
    CHECK(rr_platform_sdl3_text_input(window, false) == RR_OK && !SDL_TextInputActive(handle));
    CHECK(rr_platform_sdl3_text_input(NULL, true) == RR_ERROR_ARGUMENT);
#endif
    api->window_destroy(window);
}

int main(int argc, char **argv)
{
    const char *directory = argc > 1 ? argv[1] : ".";
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "offscreen");
    SDL_SetHint(SDL_HINT_RENDER_DRIVER, "software");
    SDL_CreateDirectory(directory);

    const RRPlatformApi *platform_api = rr_platform_sdl3();
    const RRRendererApi *renderer_api = rr_renderer_sdl3();
    RRPlatformDesc desc = {"data"};
    RRPlatform *platform = NULL;
    if (platform_api->initialize(&desc, &platform) != RR_OK) {
        fprintf(stderr, "offscreen SDL3 platform failed to start\n");
        return 1;
    }
    CHECK(!strcmp(platform_api->data_directory(platform), "data"));
    test_detail_art(platform_api, platform, directory);
    test_street_region(platform_api, platform, directory);
    test_text_input(platform_api, platform);
    RRWindowDesc window_desc = {"rr95 backend test", 64, 32, 0};
    RRWindow *window = NULL;
    CHECK(platform_api->window_create(platform, &window_desc, &window) == RR_OK);
    RRRenderMode mode = {64, 32, RR_PIXEL_RGB565};
    RRRenderer *renderer = NULL;
    CHECK(window && renderer_api->initialize(window, &mode, &renderer) == RR_OK);
    if (!renderer) {
        platform_api->shutdown(platform);
        return 1;
    }

    RRSurfaceDesc surface_desc = {64, 32, RR_PIXEL_RGB565};
    RRSurface *frame = NULL, *sprite = NULL;
    CHECK(renderer_api->surface_create(renderer, &surface_desc, &frame) == RR_OK);
    RRSurfaceDesc sprite_desc = {4, 4, RR_PIXEL_RGB565};
    CHECK(renderer_api->surface_create(renderer, &sprite_desc, &sprite) == RR_OK);
    RRRect left = {0, 0, 32, 32};
    CHECK(renderer_api->surface_fill(frame, NULL, 0x001f) == RR_OK);
    CHECK(renderer_api->surface_fill(frame, &left, 0xf800) == RR_OK);
    CHECK(renderer_api->surface_fill(sprite, NULL, 0x07e0) == RR_OK);
    RRRect key_pixel = {1, 1, 2, 2};
    CHECK(renderer_api->surface_fill(sprite, &key_pixel, 0x0000) == RR_OK);
    CHECK(renderer_api->surface_set_color_key(sprite, true, 0x0000) == RR_OK);
    RRRect at = {30, 10, 4, 4};
    CHECK(renderer_api->surface_blit(frame, &at, sprite, NULL, RR_BLIT_SOURCE_COLOR_KEY) == RR_OK);
    RRRect clipped = {62, 30, 4, 4};
    CHECK(renderer_api->surface_blit(frame, &clipped, sprite, NULL, 0) == RR_OK);
    RRRect stretch = {0, 0, 8, 8};
    CHECK(renderer_api->surface_blit(frame, &stretch, sprite, NULL, 0) == RR_ERROR_UNSUPPORTED);
    RRSurfaceMap map;
    CHECK(renderer_api->surface_map(frame, RR_MAP_READ, &map) == RR_OK);
    CHECK(map.pitch_bytes >= 128 && map.format.red_mask == 0xf800);
    CHECK(renderer_api->present(renderer, frame) == RR_ERROR_STATE);
    CHECK(renderer_api->surface_unmap(frame) == RR_OK);

    CHECK(rr_renderer_sdl3_set_capture(renderer, directory, 1) == RR_OK);
    CHECK(renderer_api->present(renderer, frame) == RR_OK);
    CHECK(rr_renderer_sdl3_captured_frames(renderer) == 1);
    char path[1024];
    snprintf(path, sizeof path, "%s/frame_0000.png", directory);
    SDL_Surface *image = SDL_LoadPNG(path);
    CHECK(image != NULL);
    if (image) {
        float scale_x = image->w / 64.0f, scale_y = image->h / 32.0f;
        CHECK(pixel_at(image, (int)(4 * scale_x), (int)(4 * scale_y)) == 0xff0000u);
        CHECK(pixel_at(image, (int)(50 * scale_x), (int)(4 * scale_y)) == 0x0000ffu);
        CHECK(pixel_at(image, (int)(30.5f * scale_x), (int)(10.5f * scale_y)) == 0x00ff00u);
        CHECK(pixel_at(image, (int)(31.5f * scale_x), (int)(11.5f * scale_y)) == 0xff0000u);
        CHECK(pixel_at(image, (int)(32.5f * scale_x), (int)(12.5f * scale_y)) == 0x0000ffu);
        CHECK(pixel_at(image, (int)(62.5f * scale_x), (int)(30.5f * scale_y)) == 0x00ff00u);
        CHECK(pixel_at(image, (int)(63.5f * scale_x), (int)(31.5f * scale_y)) == 0x000000u);
        SDL_DestroySurface(image);
    }

    RRSurfaceDesc indexed_desc = {64, 32, RR_PIXEL_INDEX8};
    RRSurface *indexed = NULL;
    CHECK(renderer_api->surface_create(renderer, &indexed_desc, &indexed) == RR_OK);
    CHECK(renderer_api->present(renderer, indexed) == RR_ERROR_STATE);
    RRColor colors[256];
    memset(colors, 0, sizeof colors);
    RRPalette *palette = NULL;
    CHECK(renderer_api->palette_create(renderer, colors, &palette) == RR_OK);
    CHECK(renderer_api->surface_attach_palette(indexed, palette) == RR_OK);
    RRColor teal = {0, 128, 128, 255};
    CHECK(renderer_api->palette_set_entries(palette, 9, 1, &teal) == RR_OK);
    CHECK(renderer_api->surface_fill(indexed, NULL, 9) == RR_OK);
    RRRenderMode indexed_mode = {64, 32, RR_PIXEL_INDEX8};
    CHECK(renderer_api->set_mode(renderer, &indexed_mode) == RR_OK);
    CHECK(rr_renderer_sdl3_set_capture(renderer, directory, 1) == RR_OK);
    CHECK(renderer_api->present(renderer, indexed) == RR_OK);
    test_twin_upload(renderer_api, renderer, indexed, directory);

    SDL_Event injected;
    memset(&injected, 0, sizeof injected);
    injected.type = SDL_EVENT_KEY_DOWN;
    injected.key.scancode = SDL_SCANCODE_RETURN;
    injected.key.down = true;
    CHECK(SDL_PushEvent(&injected));
    memset(&injected, 0, sizeof injected);
    injected.type = SDL_EVENT_QUIT;
    CHECK(SDL_PushEvent(&injected));
    RREvent event;
    bool saw_key = false, saw_quit = false;
    for (int i = 0; i < 64 && next_event(platform_api, platform, &event); ++i) {
        if (event.type == RR_EVENT_KEY_DOWN && event.data.key.key == RR_KEY_RETURN) saw_key = !event.data.key.from_pad;
        if (event.type == RR_EVENT_QUIT) saw_quit = true;
    }
    CHECK(saw_key);
    CHECK(saw_quit);
    CHECK(rr_platform_sdl3_inject_key(platform, window, RR_KEY_ESCAPE, true, true) == RR_OK);
    CHECK(rr_platform_sdl3_inject_key(platform, window, RR_KEY_TAB, true, false) == RR_OK);
    int pad_escapes = 0, typed_tabs = 0;
    for (int i = 0; i < 64 && next_event(platform_api, platform, &event); ++i) {
        if (event.type != RR_EVENT_KEY_DOWN) continue;
        if (event.data.key.key == RR_KEY_ESCAPE) pad_escapes += event.data.key.from_pad ? 1 : 100;
        if (event.data.key.key == RR_KEY_TAB) typed_tabs += event.data.key.from_pad ? 100 : 1;
    }
    CHECK(pad_escapes == 1 && typed_tabs == 1);

    test_default_window(platform_api, platform);
    test_audio();
    test_scaling(platform_api, platform, renderer_api, directory);
    test_hd_overlay(platform_api, platform, renderer_api, directory);
    test_fill_overlay(platform_api, platform, renderer_api, directory);
    test_widescreen(platform_api, platform, renderer_api, directory);
    test_race_layers(platform_api, platform, renderer_api, directory);
    test_smooth_race_software(platform_api, platform, renderer_api, directory);
    test_menu_backdrop(platform_api, platform, renderer_api, directory);
    test_menu_fills(platform_api, platform, renderer_api, directory);

    CHECK(renderer_api->surface_destroy(sprite) == RR_OK);
    renderer_api->shutdown(renderer);
    platform_api->window_destroy(window);
    platform_api->shutdown(platform);
    if (failures) {
        fprintf(stderr, "%d SDL3 backend checks failed\n", failures);
        return 1;
    }
    puts("SDL3 offscreen window, surfaces, palette, presentation read back, events and audio output passed.");
    return 0;
}
