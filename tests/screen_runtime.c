#include <windows.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "SCRATCH.H"
#include "../src/compat/restroom_pictures_bridge.h"
#include "../src/compat/screen_images_native.h"
#include "jpeg_fixture.h"

#define REQUIRE(x) do { if (!(x)) { fprintf(stderr, "line %d: %s\n", __LINE__, #x); exit(1); } } while (0)

enum { WIDTH = 640, HEIGHT = 480, BASE_PIXEL = 12 * 0x421, DETAIL_PIXEL = 20 * 0x421 };
extern ScreenScratchState g_ScreenImageCache;

static BYTE *mapping, *frames;
static unsigned allocations, releases, requests;
static int refuse_allocation;
static char base_file[MAX_PATH], detail_file[MAX_PATH];
#if defined(_WIN64)
static char wide_file[MAX_PATH], bad_file[MAX_PATH];
#endif

static void *allocate_frames(void)
{
    SYSTEM_INFO info;
    const size_t bytes = SCREEN_CACHE_SLOTS * SCREEN_FRAME_BYTES;
    REQUIRE(!mapping);
    if (refuse_allocation) return NULL;
    GetSystemInfo(&info);
    REQUIRE(bytes % info.dwPageSize == 0);
    mapping = VirtualAlloc(NULL, bytes + 2 * info.dwPageSize,
                           MEM_RESERVE | MEM_TOP_DOWN, PAGE_NOACCESS);
    REQUIRE(mapping);
    frames = VirtualAlloc(mapping + info.dwPageSize, bytes, MEM_COMMIT, PAGE_READWRITE);
    REQUIRE(frames == mapping + info.dwPageSize);
#if defined(_WIN64)
    REQUIRE((uintptr_t)frames > UINT32_MAX);
#endif
    ++allocations;
    return frames;
}

static void release_frames(void)
{
    REQUIRE(mapping && VirtualFree(mapping, 0, MEM_RELEASE));
    mapping = frames = NULL;
    ++releases;
}

#if defined(_WIN64)
void *__real_calloc(size_t, size_t);
void __real_free(void *);

void *__wrap_calloc(size_t count, size_t size)
{
    if (count == SCREEN_CACHE_SLOTS && size == SCREEN_FRAME_BYTES) return allocate_frames();
    return __real_calloc(count, size);
}

void __wrap_free(void *address)
{
    if (address && address == frames) release_frames();
    else __real_free(address);
}
#else
DWORD *__fastcall ReservePoolScratch(unsigned bytes)
{
    REQUIRE(bytes == SCREEN_CACHE_SLOTS * SCREEN_FRAME_BYTES);
    return allocate_frames();
}

void RestorePoolScratchMark(void) { release_frames(); }
#endif

static char *__fastcall fixture_path(const char *directory, const char *name, const char *extension)
{
    REQUIRE(!strcmp(directory, "Images/"));
    if (!strcmp(name, "Postcard/City")) return !strcmp(extension, ".RRI") ? detail_file : NULL;
    if (strcmp(extension, ".JPG")) return NULL;
#if defined(_WIN64)
    if (!strcmp(name, "TooWide")) return wide_file;
    if (!strcmp(name, "Bad")) return bad_file;
#endif
    if (!strcmp(name, "Main") || !strcmp(name, "Postcard") || !strncmp(name, "Other", 5)) return base_file;
    return NULL;
}

char *rr95_restroom_asset(RR95RestroomAssetPath build, const char *directory, const char *name, const char *extension)
{
    REQUIRE(build);
    ++requests;
    return fixture_path(directory, name, extension);
}

/* This is not reached: lookup is controlled through the feature's asset hook. */
char *__fastcall BuildAssetPath(const char *directory, const char *name, const char *extension)
{
    return fixture_path(directory, name, extension);
}

static void base_color(uint32_t x, uint32_t y, uint8_t *samples)
{
    (void)x; (void)y;
    samples[0] = 96;
}

static void detail_color(uint32_t x, uint32_t y, uint8_t *samples)
{
    (void)x; (void)y;
    samples[0] = 160;
}

static FILE *new_fixture(char path[MAX_PATH])
{
    char temp[MAX_PATH];
    DWORD size = GetTempPathA(sizeof(temp), temp);
    REQUIRE(size && size < sizeof(temp) && GetTempFileNameA(temp, "rrp", 0, path));
    FILE *file = fopen(path, "wb");
    REQUIRE(file);
    return file;
}

static void make_jpeg(char path[MAX_PATH], unsigned width, unsigned height, TestJpegColor color)
{
    static uint8_t jpeg[65536];
    size_t bytes = test_jpeg(jpeg, width, height, 3, color);
    FILE *file = new_fixture(path);
    REQUIRE(fwrite(jpeg, 1, bytes, file) == bytes && fclose(file) == 0);
}

static void check_pixels(const WORD *pixels, int detail)
{
    REQUIRE(pixels);
    for (unsigned y = 0; y < HEIGHT; ++y) {
        for (unsigned x = 0; x < WIDTH; ++x) {
            WORD expected = detail && x >= 243 && y >= 230 ? DETAIL_PIXEL : BASE_PIXEL;
            REQUIRE(pixels[y * WIDTH + x] == expected);
        }
    }
}

static void check_slots(void)
{
    REQUIRE(g_ScreenImageCache.pAllocation == frames && frames);
    for (unsigned i = 0; i < SCREEN_CACHE_SLOTS; ++i)
        REQUIRE(g_ScreenImageCache.records[i].pFrame == frames + i * SCREEN_FRAME_BYTES);
}

int main(void)
{
    make_jpeg(base_file, WIDTH, HEIGHT, base_color);
    make_jpeg(detail_file, 397, 250, detail_color);
    refuse_allocation = 1;
    InitializeScreenScratchBuffers();
    REQUIRE(!allocations && !LoadScreenImage("Main"));
    ShutdownSubsystems();
    refuse_allocation = 0;
    InitializeScreenScratchBuffers();
    InitializeScreenScratchBuffers();
    REQUIRE(allocations == 1);
    check_slots();

    const WORD *main_screen = LoadScreenImage("Main");
    const WORD *postcard = LoadScreenImage("Postcard");
    const WORD *detail = LoadScreenImage("Postcard/City");
    REQUIRE(requests == 4 && main_screen != postcard && detail != postcard);
    REQUIRE(LoadScreenImage("Postcard/City") == detail && requests == 4);
    check_pixels(main_screen, 0);
    check_pixels(postcard, 0);
    check_pixels(detail, 1);
    REQUIRE(!LoadScreenImage("Missing") && requests == 6);
    for (unsigned i = 0; i < SCREEN_CACHE_SLOTS; ++i) {
        char name[16];
        snprintf(name, sizeof(name), "Other%u", i);
        REQUIRE(LoadScreenImage(name));
    }
    for (unsigned i = 0; i < SCREEN_CACHE_SLOTS; ++i)
        REQUIRE(!strncmp(g_ScreenImageCache.records[i].szName, "Other", 5));
#if defined(_WIN64)
    const unsigned before = requests;
    check_pixels(LoadScreenImage("Postcard/City"), 1); /* Base was evicted. */
    REQUIRE(requests == before + 3);
    make_jpeg(wide_file, WIDTH + 1, HEIGHT, base_color);
    FILE *bad = new_fixture(bad_file);
    REQUIRE(fputs("not a JPEG", bad) >= 0 && fclose(bad) == 0);
    REQUIRE(!LoadScreenImage("TooWide") && !LoadScreenImage("Bad"));
    REQUIRE(!LoadScreenImage(NULL) && !LoadScreenImage(""));
    REQUIRE(DeleteFileA(wide_file) && DeleteFileA(bad_file));
#endif
    check_slots();
    ShutdownSubsystems();
    ShutdownSubsystems();
    REQUIRE(releases == 1 && !frames && !g_ScreenImageCache.pAllocation && !LoadScreenImage("Main"));
    for (unsigned i = 0; i < SCREEN_CACHE_SLOTS; ++i)
        REQUIRE(!g_ScreenImageCache.records[i].pFrame && !g_ScreenImageCache.records[i].szName[0]);
    InitializeScreenScratchBuffers();
    check_pixels(LoadScreenImage("Main"), 0);
    ShutdownSubsystems();
    REQUIRE(allocations == 2 && releases == 2);
    REQUIRE(DeleteFileA(base_file) && DeleteFileA(detail_file));
    puts("Guarded screen scratch, RGB555 JPEG placement, cache eviction and teardown passed.");
    return 0;
}
