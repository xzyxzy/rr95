#include "../src/features/anniversary_videos.h"
#include "../src/compat/video_bridge.h"
#include "../src/features/showroom_videos.h"
#include "../src/shim/shim.h"
#include "../src/settings/settings_schema.h"
#include <stdio.h>
#include <string.h>
#include <direct.h>

int g_dwVideoMode = 2;
static int failures;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)
void shim_log(const char *format, ...) { (void)format; }
bool shim_mci_showroom(unsigned int device) { (void)device; return false; }
bool shim_mci_display_aspect(unsigned int device, uint32_t *width, uint32_t *height)
{
    if (device != 2) return false;
    *width = 4; *height = 3;
    return true;
}

static uint32_t value(RRSettings *store, const char *name)
{
    RRSettingsKey *key = NULL;
    uint8_t bytes[4] = {0};
    size_t size = sizeof bytes;
    CHECK(rr_settings_open_key(store, RR_SCHEMA_KEY, false, &key) == RR_OK);
    CHECK(rr_settings_get(key, name, NULL, bytes, &size) == RR_OK);
    rr_settings_close_key(key);
    return bytes[0] | (uint32_t)bytes[1] << 8 | (uint32_t)bytes[2] << 16 | (uint32_t)bytes[3] << 24;
}

static void write_text(const char *path, const char *text)
{
    FILE *file = fopen(path, "wb");
    CHECK(file != NULL);
    if (file) { fputs(text, file); fclose(file); }
}

static char *__fastcall missing_asset(const char *folder, const char *name, const char *extension)
{
    (void)folder; (void)name; (void)extension;
    return NULL;
}

static const char *root;

static void marker(const char *relative, bool present)
{
    char path[MAX_PATH];
    snprintf(path, sizeof path, "%s/%s", root, relative);
    if (present) write_text(path, "synthetic presence marker, not a video");
    else remove(path);
}

static void expect_candidates(const char *requested, const char *const *expected)
{
    char candidate[MAX_PATH], path[MAX_PATH];
    unsigned i = 0;
    for (; expected[i]; ++i) {
        CHECK(rr95_videos_candidate(requested, i, candidate, sizeof candidate));
        if (strchr(expected[i], '/')) snprintf(path, sizeof path, "%s/%s", root, expected[i]);
        else snprintf(path, sizeof path, "%s", requested);
        if (strcmp(path, candidate)) fprintf(stderr, "candidate %u: %s, expected %s\n", i, candidate, path);
        CHECK(!strcmp(path, candidate));
    }
    CHECK(!rr95_videos_candidate(requested, i, candidate, sizeof candidate));
}

static void test_fallback_order(void)
{
    for (unsigned mask = 0; mask < 8; ++mask) {
        bool present[RR95_VIDEO_TYPES] = {(mask & 1) != 0, (mask & 2) != 0, (mask & 4) != 0};
        int best = present[RR95_VIDEO_UPSCALED] ? RR95_VIDEO_UPSCALED : present[RR95_VIDEO_HI_RES] ? RR95_VIDEO_HI_RES
                 : present[RR95_VIDEO_STANDARD] ? RR95_VIDEO_STANDARD : -1;
        for (uint32_t wanted = 0; wanted < RR95_VIDEO_TYPES; ++wanted)
            CHECK(rr95_videos_fallback(wanted, present) == (present[wanted] ? (int)wanted : best));
        CHECK(rr95_videos_fallback(RR95_VIDEO_TYPES, present) == best);
    }
    uint32_t order[RR95_VIDEO_TYPES];
    CHECK(rr95_videos_order(RR95_VIDEO_STANDARD, order) == 3 && order[0] == 0 && order[1] == 2 && order[2] == 1);
    CHECK(rr95_videos_order(RR95_VIDEO_HI_RES, order) == 3 && order[0] == 1 && order[1] == 2 && order[2] == 0);
    CHECK(rr95_videos_order(RR95_VIDEO_UPSCALED, order) == 3 && order[0] == 2 && order[1] == 1 && order[2] == 0);
}

static void test_showroom(void)
{
    static const char *const bikes[] = {
        "RAT/BANZAI", "RAT/CORSAIR", "RAT/KAMIKAZE", "RAT/KILLER", "RAT/PERRO",
        "SPORT/DIABLO", "SPORT/KAMIKAZE", "SPORT/STILETTO", "SPORT/DMG", "SPORT/PERRO",
        "SUPER/BANZAI", "SUPER/DIABLO", "SUPER/STILETTO", "SUPER/CORSAIR", "SUPER/KAMIKAZE"
    };
    char path[MAX_PATH], requested[MAX_PATH], settings[MAX_PATH];
    snprintf(settings, sizeof settings, "%s/showroom.ini", root);
    const char *folders[] = {"VIDEO/RAT", "rr95data", "rr95data/VIDEOS", "rr95data/VIDEOS/SHOWROOM",
                           "rr95data/VIDEOS/SHOWROOM_UP", "rr95data/VIDEOS/SHOWROOM/RAT", "rr95data/VIDEOS/SHOWROOM_UP/RAT"};
    for (unsigned i = 0; i < sizeof folders / sizeof *folders; ++i) {
        snprintf(path, sizeof path, "%s/%s", root, folders[i]); _mkdir(path);
    }
    for (unsigned i = 0; i < sizeof bikes / sizeof *bikes; ++i) {
        snprintf(requested, sizeof requested, "%s/VIDEO/%s.AVI", root, bikes[i]);
        const char *bike = rr95_showroom_bike(requested, root);
        CHECK(bike && !strcmp(bike, bikes[i]));
        for (char *p = requested; *p; ++p) if (*p == '/') *p = '\\';
        CHECK(rr95_showroom_bike(requested, root) != NULL);
    }
    CHECK(!rr95_showroom_bike("VIDEO/RAT/OTHER.AVI", root));
    CHECK(!rr95_showroom_bike("VIDEO/RAT/BANZAI.mp4", root));
    CHECK(!rr95_showroom_bike("VIDEO/INTRO.AVI", root));
    CHECK(!rr95_showroom_bike("VIDEO/RAT/BANZAI.AVI/extra", root));
    CHECK(!rr95_showroom_bike("VID", root));
    RRRect fit;
    CHECK(rr95_showroom_fit(320, 172, &fit) && fit.x == 0 && fit.y == 20 && fit.width == 640 && fit.height == 344);
    CHECK(rr95_showroom_fit(640, 344, &fit) && fit.y == 20 && fit.width == 640 && fit.height == 344);
    CHECK(rr95_showroom_fit(1338, 720, &fit) && fit.x == 0 && fit.y == 20 && fit.width == 640 && fit.height == 344);
    CHECK(rr95_showroom_fit(1920, 1080, &fit) && fit.x == 0 && fit.y == 20 && fit.width == 640 && fit.height == 344);
    CHECK(!rr95_showroom_fit(0, 172, &fit) && !rr95_showroom_fit(320, 0, &fit));
    const char *clips[] = {"VIDEO/RAT/BANZAI.AVI", "rr95data/VIDEOS/SHOWROOM/RAT/BANZAI.mp4",
                           "rr95data/VIDEOS/SHOWROOM_UP/RAT/BANZAI.mp4"};
    for (unsigned mask = 0; mask < 8; ++mask) {
        for (unsigned i = 0; i < 3; ++i) marker(clips[i], (mask & (1u << i)) != 0);
        remove(settings);
        RRSettings *store = NULL;
        CHECK(rr_settings_open(settings, &store) == RR_OK);
        CHECK(rr95_showroom_startup(store, root, root));
        CHECK(value(store, "RR95ShowroomQuality") == 2 && value(store, "RR95ShowroomVideos") == 1);
        int best = mask & 4 ? 2 : mask & 2 ? 1 : 0;
        CHECK(rr95_showroom_choice() == best);
        snprintf(requested, sizeof requested, "%s/VIDEO/RAT/BANZAI.AVI", root);
        for (int i = 0; i < 3; ++i) {
            CHECK(rr95_showroom_available(i) == ((mask & (1u << i)) != 0));
            CHECK(rr95_showroom_candidate(requested, "RAT/BANZAI", (unsigned)i, path, sizeof path));
            CHECK(strstr(path, clips[2 - i]) != NULL);
        }
        CHECK(!rr95_showroom_candidate(requested, "RAT/BANZAI", 3, path, sizeof path));
        CHECK(rr95_videos_startup(store, root));
        const char *nominal = rr95_videos_asset(missing_asset, "Video/", "Rat/Banzai", ".AVI");
        CHECK((nominal != NULL) == (mask != 0));
        if (mask & 2) {
            CHECK(rr95_showroom_select(1) && value(store, "RR95ShowroomQuality") == 1);
            CHECK(rr95_showroom_candidate(requested, "RAT/BANZAI", 0, path, sizeof path) && strstr(path, "SHOWROOM/RAT"));
            CHECK(rr95_showroom_candidate(requested, "RAT/BANZAI", 1, path, sizeof path) && strstr(path, "SHOWROOM_UP/RAT"));
        }
        CHECK(rr_settings_close(store) == RR_OK);
    }
    write_text(settings, "[Features]\nshowroom_videos = false\n[Display]\nshowroom_quality = original\n");
    RRSettings *store = NULL;
    CHECK(rr_settings_open(settings, &store) == RR_OK);
    CHECK(rr95_showroom_startup(store, root, root) && !rr95_showroom_enabled());
    CHECK(!rr95_showroom_select(0));
    CHECK(!rr95_showroom_play("Rat/Banzai"));
    CHECK(rr_settings_close(store) == RR_OK);
    for (unsigned i = 0; i < 3; ++i) marker(clips[i], false);
    remove(settings);
}

int main(int argc, char **argv)
{
    const char *folder = argc > 1 ? argv[1] : "anniversary-test";
    root = folder;
    _mkdir(folder);
    test_fallback_order();
    char path[MAX_PATH], requested[MAX_PATH], video[MAX_PATH], settings_path[MAX_PATH];
    snprintf(settings_path, sizeof settings_path, "%s/settings.ini", folder);
    snprintf(video, sizeof video, "%s/VIDEO", folder); _mkdir(video);
    snprintf(video, sizeof video, "%s/VIDEO_UP", folder); _mkdir(video);
    marker("VIDEO/INTRO.mp4", false); marker("VIDEO_UP/INTRO.mp4", false); marker("VIDEO/INTRO.AVI", true);
    remove(settings_path);
    RRSettings *store = NULL;
    CHECK(rr_settings_open(settings_path, &store) == RR_OK);
    RRSettingsKey *key = NULL;
    uint8_t mode[4] = {0};
    CHECK(rr_settings_open_key(store, RR_SCHEMA_KEY, true, &key) == RR_OK);
    CHECK(rr_settings_set(key, "VideoMode", RR_SETTING_UINT32, mode, 4) == RR_OK);
    rr_settings_close_key(key);
    g_dwVideoMode = 0;
    CHECK(rr95_videos_startup(store, folder));
    CHECK(rr95_videos_enabled() && rr95_videos_choice() == 0 && value(store, "VideoMode") == 0);
    CHECK(value(store, "RR95VideoQuality") == 2 && value(store, "RR95AnniversaryVideos") == 1);
    CHECK(rr95_videos_available(0) && rr95_videos_available(1) && !rr95_videos_available(2) && !rr95_videos_available(3));
    CHECK(rr95_videos_select(1) && rr95_videos_choice() == 1 && g_dwVideoMode == 2);
    CHECK(!rr95_videos_select(2) && !rr95_videos_select(3) && rr95_videos_choice() == 1);
    snprintf(requested, sizeof requested, "%s/VIDEO/RAT/BANZAI.AVI", folder);
    expect_candidates(requested, (const char *[]){"requested", NULL});
    marker("VIDEO/INTRO.mp4", true); marker("VIDEO_UP/INTRO.mp4", true);
    rr95_videos_scan();
    CHECK(rr95_videos_available(2) && rr95_videos_available(3));
    expect_candidates(requested, (const char *[]){"requested", "VIDEO_UP/RAT/BANZAI.mp4",
                                                  "VIDEO/RAT/BANZAI.mp4", "VIDEOS/RAT/BANZAI.mp4", NULL});
    CHECK(rr95_videos_select(2));
    expect_candidates(requested, (const char *[]){"VIDEO/RAT/BANZAI.mp4", "VIDEOS/RAT/BANZAI.mp4",
                                                  "VIDEO_UP/RAT/BANZAI.mp4", "requested", NULL});
    CHECK(rr95_videos_select(3));
    expect_candidates(requested, (const char *[]){"VIDEO_UP/RAT/BANZAI.mp4", "VIDEO/RAT/BANZAI.mp4",
                                                  "VIDEOS/RAT/BANZAI.mp4", "requested", NULL});
    CHECK(rr95_videos_select(0) && value(store, "RR95VideoQuality") == 2 && value(store, "VideoMode") == 0);
    CHECK(rr95_videos_select(3));
    HANDLE locked = CreateFileA(settings_path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    CHECK(locked != INVALID_HANDLE_VALUE);
    if (locked != INVALID_HANDLE_VALUE) {
        CHECK(!rr95_videos_select(1));
        CHECK(rr95_videos_choice() == 3 && value(store, "RR95VideoQuality") == 2 && value(store, "VideoMode") == 2);
        CloseHandle(locked);
    }
    CHECK(!rr95_videos_select(-1) && !rr95_videos_select(4));
    RECT rect;
    CHECK(rr95_videos_destination(2, &rect) && rect.left == 0 && rect.top == 0 && rect.right == 640 && rect.bottom == 480);
    CHECK(!rr95_videos_destination(1, &rect));
    RRRect source;
    rr95_videos_source("VIDEO/LOSE5.mp4", 1920, 1080, &source);
    CHECK(source.x == 231 && source.y == 0 && source.width == 1458 && source.height == 1080);
    RRRect fit;
    CHECK(rr95_videos_fit(source.width, source.height, &fit) && fit.x == 0 && fit.y == 3 && fit.width == 640 && fit.height == 474);
    rr95_videos_source("VIDEO_UP/LOSE5.mp4", 1458, 1080, &source);
    CHECK(source.x == 0 && source.width == 1458 && source.height == 1080);
    rr95_videos_source("VIDEO/OTHER.mp4", 1920, 1080, &source);
    CHECK(source.width == 1920 && source.height == 1080);
    CHECK(rr95_videos_fit(source.width, source.height, &fit) && fit.width == 640 && fit.height == 360 && fit.y == 60);
    CHECK(!rr95_videos_fit(0, source.height, &fit));
    CHECK(rr_settings_close(store) == RR_OK);

    CHECK(rr_settings_open(settings_path, &store) == RR_OK);
    CHECK(rr95_videos_startup(store, folder) && rr95_videos_choice() == 3);
    CHECK(rr95_videos_warm_path(path, sizeof path) && strstr(path, "VIDEO_UP/Intro.mp4"));
    marker("VIDEO_UP/INTRO.mp4", false);
    CHECK(rr95_videos_startup(store, folder) && rr95_videos_choice() == 2 && value(store, "RR95VideoQuality") == 2);
    CHECK(!rr95_videos_available(3) && !rr95_videos_select(3));
    expect_candidates(requested, (const char *[]){"VIDEO/RAT/BANZAI.mp4", "VIDEOS/RAT/BANZAI.mp4", "requested", NULL});
    marker("VIDEO/INTRO.mp4", false);
    CHECK(rr95_videos_startup(store, folder) && rr95_videos_choice() == 1 && value(store, "RR95VideoQuality") == 2);
    expect_candidates(requested, (const char *[]){"requested", NULL});
    CHECK(!rr95_videos_warm_path(path, sizeof path));
    marker("VIDEO/INTRO.AVI", false); marker("VIDEO_UP/INTRO.mp4", true);
    CHECK(rr95_videos_startup(store, folder) && rr95_videos_choice() == 3);
    snprintf(path, sizeof path, "%s/Video/Intro.AVI", folder);
    const char *nominal = rr95_videos_asset(missing_asset, "Video/", "Intro", ".AVI");
    CHECK(nominal && !strcmp(nominal, path));
    CHECK(!rr95_videos_asset(missing_asset, "Video/", "Lose1", ".AVI"));
    marker("VIDEO_UP/INTRO.mp4", false);
    CHECK(rr95_videos_startup(store, folder) && rr95_videos_choice() == 0 && value(store, "VideoMode") == 2);
    CHECK(!rr95_videos_available(1) && !rr95_videos_available(2) && !rr95_videos_available(3) && rr95_videos_available(0));
    CHECK(!rr95_videos_asset(missing_asset, "Video/", "Intro", ".AVI"));
    expect_candidates(requested, (const char *[]){"requested", NULL});
    CHECK(rr95_videos_select(0) && value(store, "VideoMode") == 0);
    CHECK(rr_settings_close(store) == RR_OK);

    write_text(settings_path, "[Features]\nanniversary_videos = false\n[Display]\nvideos = small\nvideo_quality = hi_res_upscaled\n");
    marker("VIDEO/INTRO.mp4", true);
    CHECK(rr_settings_open(settings_path, &store) == RR_OK);
    CHECK(rr95_videos_startup(store, folder) && !rr95_videos_enabled());
    CHECK(!rr95_videos_large(1) && rr95_videos_large(2));
    CHECK(!rr95_videos_select(2));
    char candidate[MAX_PATH];
    CHECK(rr95_videos_candidate(requested, 0, candidate, sizeof candidate) && !strcmp(candidate, requested));
    CHECK(!rr95_videos_candidate(requested, 1, candidate, sizeof candidate));
    CHECK(!rr95_videos_asset(missing_asset, "Video/", "Intro", ".AVI"));
    CHECK(!rr95_videos_destination(2, &rect));
    rr95_videos_source("VIDEO/LOSE5.mp4", 1920, 1080, &source);
    CHECK(source.x == 0 && source.width == 1920 && source.height == 1080);
    CHECK(rr_settings_close(store) == RR_OK);

    const struct { const char *files[3]; uint32_t quality; } defaults[] = {
        {{"VIDEO/INTRO.mp4", "VIDEO_UP/INTRO.mp4", NULL}, 2},
        {{"VIDEO/INTRO.mp4", NULL}, 2}, {{"VIDEO_UP/INTRO.mp4", NULL}, 2},
        {{"VIDEO/INTRO.AVI", "VIDEO_UP/INTRO.mp4", NULL}, 2}, {{"VIDEO/INTRO.AVI", NULL}, 2}, {{NULL}, 2},
    };
    for (unsigned i = 0; i < sizeof defaults / sizeof defaults[0]; ++i) {
        marker("VIDEO/INTRO.mp4", false); marker("VIDEO_UP/INTRO.mp4", false); marker("VIDEO/INTRO.AVI", false);
        for (unsigned f = 0; defaults[i].files[f]; ++f) marker(defaults[i].files[f], true);
        remove(settings_path);
        CHECK(rr_settings_open(settings_path, &store) == RR_OK);
        CHECK(rr95_videos_startup(store, folder) && value(store, "RR95VideoQuality") == defaults[i].quality);
        CHECK(rr95_videos_large(1));
        CHECK(rr_settings_close(store) == RR_OK);
    }
    marker("VIDEO/INTRO.mp4", false); marker("VIDEO_UP/INTRO.mp4", false); marker("VIDEO/INTRO.AVI", false);
    remove(settings_path);
    test_showroom();
    puts("Video defaults, quality sliders, showroom paths, fallback and SD-aligned geometry checked.");
    return failures ? 1 : 0;
}
