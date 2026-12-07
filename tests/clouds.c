#include "../src/features/clouds.h"
#include "../src/settings/settings_schema.h"
#include <windows.h>
#include <direct.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)

static char last_log[2048];
void shim_log(const char *format, ...)
{
    size_t used = strlen(last_log);
    if (used + 2 >= sizeof last_log) return;
    va_list args;
    va_start(args, format);
    vsnprintf(last_log + used, sizeof last_log - used - 1, format, args);
    va_end(args);
    strcat(last_log, "\n");
}

enum { SKY = 3, CLOUD = 74, EDGE = 229, ROCK = 50, W = RR_CLOUDS_SKY_WIDTH, H = RR_CLOUDS_SKY_HEIGHT };

static char game[MAX_PATH], art[MAX_PATH], ini[MAX_PATH];
static int images_offered, images_freed;
static bool offer_images;

static void write_file(const char *folder, const char *name, const void *data, size_t size)
{
    char path[MAX_PATH * 2];
    snprintf(path, sizeof path, "%s\\%s", folder, name);
    FILE *file = fopen(path, "wb");
    CHECK(file != NULL);
    if (file) { fwrite(data, 1, size, file); fclose(file); }
}

static bool file_has(const char *path, const char *text)
{
    char buffer[8192] = {0};
    FILE *file = fopen(path, "rb");
    if (!file) return false;
    size_t bytes = fread(buffer, 1, sizeof buffer - 1, file);
    fclose(file);
    buffer[bytes] = 0;
    return strstr(buffer, text) != NULL;
}

static void make_game_folder(bool with_clouds)
{
    static uint8_t big[256][512], lil[128][256], palette[1024];
    char folder[MAX_PATH * 2];
    snprintf(folder, sizeof folder, "%s\\IMAGES", game);
    _mkdir(game);
    _mkdir(folder);
    snprintf(folder, sizeof folder, "%s\\DATA", game);
    _mkdir(folder);
    for (int c = 0; c < 16; ++c) {
        int bx = (c % 4) * 128, by = (c / 4) * 64;
        for (int y = 16; y < 48; ++y)
            for (int x = 20; x < 100; ++x) big[by + y][bx + x] = x == 20 ? SKY : y == 16 ? EDGE : CLOUD;
        for (int y = 8; y < 24; ++y)
            for (int x = 10; x < 50; ++x) lil[c / 4 * 32 + y][c % 4 * 64 + x] = CLOUD;
    }
    for (int i = 0; i < 256; ++i) {
        palette[i * 4] = (uint8_t)i;
        palette[i * 4 + 1] = (uint8_t)(255 - i);
        palette[i * 4 + 2] = (uint8_t)(i / 2);
    }
    palette[200 * 4] = 250, palette[200 * 4 + 1] = 250, palette[200 * 4 + 2] = 250;
    snprintf(folder, sizeof folder, "%s\\IMAGES\\BIGCLOUD.BOB", game);
    remove(folder);
    snprintf(folder, sizeof folder, "%s\\IMAGES\\LILCLOUD.BOB", game);
    remove(folder);
    if (with_clouds) {
        snprintf(folder, sizeof folder, "%s\\IMAGES", game);
        write_file(folder, "BIGCLOUD.BOB", big, sizeof big);
        write_file(folder, "LILCLOUD.BOB", lil, sizeof lil);
    }
    snprintf(folder, sizeof folder, "%s\\DATA", game);
    write_file(folder, "PALETTE.RAW", palette, sizeof palette);
}

static bool load_image(void *context, const char *path, uint32_t *width, uint32_t *height, uint8_t **rgba)
{
    (void)context;
    if (!offer_images || !strstr(path, art) || !strstr(path, "cloud") || !strstr(path, ".png")) return false;
    uint8_t *pixels = calloc(64 * 32, 4);
    if (!pixels) return false;
    for (int y = 4; y < 28; ++y)
        for (int x = 8; x < 56; ++x) {
            uint8_t *p = pixels + (y * 64 + x) * 4;
            p[0] = p[1] = p[2] = 250;
            p[3] = 255;
        }
    *width = 64;
    *height = 32;
    *rgba = pixels;
    images_offered++;
    return true;
}

static void free_image(void *context, uint8_t *rgba)
{
    (void)context;
    images_freed++;
    free(rgba);
}

static RRClouds start(const char *text)
{
    last_log[0] = 0;
    FILE *file = fopen(ini, "wb");
    if (file) { fputs(text, file); fclose(file); }
    RRSettings *store = NULL;
    CHECK(rr_settings_open(ini, &store) == RR_OK);
    RRCloudsFiles files = {game, art, load_image, free_image, NULL};
    CHECK(rr95_clouds_startup(store, &files));
    CHECK(rr_settings_close(store) == RR_OK);
    return rr95_clouds_mode();
}

static void test_settings(void)
{
    make_game_folder(true);
    offer_images = false;
    CHECK(!rr95_clouds_startup(NULL, NULL));
    remove(ini);
    CHECK(start("") == RR_CLOUDS_MOVING);
    CHECK(rr95_clouds_setting() == RR_CLOUDS_MOVING && rr95_clouds_designs() == 14);
    CHECK(file_has(ini, "[Display]") && file_has(ini, "clouds = moving"));

    CHECK(start("[Display]\nclouds = original ; painted\n") == RR_CLOUDS_ORIGINAL);
    CHECK(rr95_clouds_setting() == RR_CLOUDS_ORIGINAL && file_has(ini, "; painted"));
    CHECK(start("[Display]\nclouds = MOVING\n") == RR_CLOUDS_MOVING);
    CHECK(start("[Display]\nclouds = 1\n") == RR_CLOUDS_MOVING);
    CHECK(start("[Display]\nclouds = purple\n") == RR_CLOUDS_MOVING);
    CHECK(rr95_clouds_setting() == RR_CLOUDS_MOVING);

    CHECK(start("[Display]\nclouds = 3do\n") == RR_CLOUDS_MOVING);
    CHECK(rr95_clouds_setting() == RR_CLOUDS_3DO && rr95_clouds_designs() == 14);
    CHECK(strstr(last_log, "3do chosen but") && strstr(last_log, "cloud00.png"));
    CHECK(file_has(ini, "clouds = 3do"));

    offer_images = true;
    images_offered = images_freed = 0;
    CHECK(start("[Display]\nclouds = 3do\n") == RR_CLOUDS_3DO);
    CHECK(rr95_clouds_designs() == 15 && images_offered == 15 && images_freed == 15);
    CHECK(strstr(last_log, "3do, 15 cloud pictures"));

    make_game_folder(false);
    CHECK(start("[Display]\nclouds = 3do\n") == RR_CLOUDS_ORIGINAL);
    CHECK(strstr(last_log, "BIGCLOUD.BOB"));
    CHECK(start("[Display]\nclouds = moving\n") == RR_CLOUDS_ORIGINAL);
    make_game_folder(true);
    offer_images = false;
    CHECK(start("") == RR_CLOUDS_MOVING);
}

static void test_select(void)
{
    make_game_folder(true);
    offer_images = false;
    FILE *file = fopen(ini, "wb");
    if (file) { fputs("[Display]\nclouds = moving\n", file); fclose(file); }
    RRSettings *store = NULL;
    CHECK(rr_settings_open(ini, &store) == RR_OK);
    RRCloudsFiles files = {game, art, load_image, free_image, NULL};
    CHECK(rr95_clouds_startup(store, &files) && rr95_clouds_mode() == RR_CLOUDS_MOVING);
    CHECK(rr95_clouds_available(RR_CLOUDS_ORIGINAL) && rr95_clouds_available(RR_CLOUDS_MOVING));
    CHECK(!rr95_clouds_available(RR_CLOUDS_3DO) && !rr95_clouds_available(RR_CLOUDS_COUNT));
    CHECK(!rr95_clouds_select(RR_CLOUDS_3DO) && rr95_clouds_setting() == RR_CLOUDS_MOVING);
    CHECK(rr95_clouds_select(RR_CLOUDS_ORIGINAL) && rr95_clouds_mode() == RR_CLOUDS_ORIGINAL);
    CHECK(rr95_clouds_setting() == RR_CLOUDS_ORIGINAL && rr95_clouds_designs() == 0);
    CHECK(rr_settings_flush(store) == RR_OK && file_has(ini, "clouds = original"));
    offer_images = true;
    images_offered = images_freed = 0;
    CHECK(rr95_clouds_available(RR_CLOUDS_3DO) && images_offered == 15 && images_freed == 15);
    CHECK(rr95_clouds_select(RR_CLOUDS_3DO) && rr95_clouds_mode() == RR_CLOUDS_3DO && rr95_clouds_designs() == 15);
    CHECK(file_has(ini, "clouds = 3do"));
    CHECK(rr95_clouds_select(RR_CLOUDS_MOVING) && rr95_clouds_mode() == RR_CLOUDS_MOVING && rr95_clouds_designs() == 14);
    CHECK(file_has(ini, "clouds = moving"));
    make_game_folder(false);
    CHECK(!rr95_clouds_available(RR_CLOUDS_MOVING) && !rr95_clouds_available(RR_CLOUDS_3DO));
    CHECK(!rr95_clouds_select(RR_CLOUDS_MOVING) && rr95_clouds_setting() == RR_CLOUDS_MOVING);
    CHECK(rr95_clouds_select(RR_CLOUDS_ORIGINAL) && file_has(ini, "clouds = original"));
    make_game_folder(true);
    offer_images = false;
    CHECK(rr_settings_close(store) == RR_OK);
    CHECK(!rr95_clouds_startup(NULL, &files) && !rr95_clouds_select(RR_CLOUDS_ORIGINAL));
    CHECK(!rr95_clouds_available(RR_CLOUDS_MOVING));
}

static uint8_t sky[H][W];

static int rock_top(int x)
{
    return 200 + (x % 90 < 45 ? x % 90 : 90 - x % 90) / 3;
}

static void paint_sky(void)
{
    memset(sky, SKY, sizeof sky);
    for (int x = 0; x < W; ++x)
        for (int y = rock_top(x); y < H; ++y) sky[y][x] = ROCK;
    for (int y = 40; y < 60; ++y)
        for (int x = 100; x < 160; ++x) sky[y][x] = CLOUD;
    for (int x = 300; x < 340; ++x)
        for (int y = 190; y < rock_top(x); ++y) sky[y][x] = CLOUD;
    for (int x = 400; x < 430; ++x) sky[rock_top(x) - 1][x] = CLOUD;
}

static void test_cleaning(void)
{
    bool colors[256] = {false};
    colors[SKY] = colors[CLOUD] = colors[EDGE] = true;
    short line[W];
    RRCloudsCleaned out;
    paint_sky();
    CHECK(rr95_clouds_clean(&sky[0][0], colors, line, &out));
    int ridge = 0;
    for (int x = 300; x < 340; ++x) ridge += rock_top(x) - 190;
    CHECK(out.sky == SKY && out.floating == 20 * 60 && out.ridge == ridge);
    for (int y = 40; y < 60; ++y) CHECK(sky[y][130] == SKY);
    for (int y = 190; y < rock_top(320); ++y) CHECK(sky[y][320] == SKY);
    for (int x = 400; x < 430; ++x) CHECK(sky[rock_top(x) - 1][x] == CLOUD && line[x] == rock_top(x) - 1);
    CHECK(sky[H - 1][320] == ROCK && sky[H - 1][0] == ROCK);
    CHECK(line[0] == 200 && line[320] == rock_top(320));
    CHECK(out.top == 200 && out.bottom == 215);

    paint_sky();
    colors[SKY] = false;
    CHECK(!rr95_clouds_clean(&sky[0][0], colors, line, &out));
    CHECK(sky[50][130] == CLOUD);
    colors[SKY] = true;
    memset(sky, ROCK, sizeof sky);
    CHECK(!rr95_clouds_clean(&sky[0][0], colors, line, &out));
}

static uint8_t screen[480][1200];

typedef struct Box {
    float left, top, right, bottom;
} Box;

static int outside_placed(int value, Box big, Box lil)
{
    int placed = 0, outside = 0;
    const RRRaceSkyCloud *list = rr95_clouds_placed(&placed);
    for (int y = 0; y < 480; ++y)
        for (int x = 0; x < 1200; ++x) {
            if (screen[y][x] != value) continue;
            bool inside = false;
            for (int i = 0; i < placed && !inside; ++i) {
                Box b = list[i].art & 1 ? lil : big;
                float left = list[i].flip ? 1 - b.right : b.left, right = list[i].flip ? 1 - b.left : b.right;
                float x0 = list[i].x + left * list[i].width, x1 = list[i].x + right * list[i].width;
                float y0 = list[i].y + b.top * list[i].height, y1 = list[i].y + b.bottom * list[i].height;
                inside = x + 0.5f >= x0 - 1.5f && x + 0.5f <= x1 + 1.5f && y + 0.5f >= y0 - 1.5f && y + 0.5f <= y1 + 1.5f;
            }
            outside += !inside;
        }
    return outside;
}

static RRColor fixture_color(int i)
{
    return i == 200 ? (RRColor){250, 250, 250, 255} : (RRColor){(uint8_t)i, (uint8_t)(255 - i), (uint8_t)(i / 2), 255};
}

static int count_cloud_pixels(int x0, int x1, int y0, int y1, int value)
{
    int n = 0;
    for (int y = y0; y < y1; ++y)
        for (int x = x0; x < x1; ++x) n += screen[y][x] == value;
    return n;
}

static uint8_t half[H / 2][W / 2];

static void paint_half(void)
{
    paint_sky();
    for (int y = 0; y < H / 2; ++y)
        for (int x = 0; x < W / 2; ++x) half[y][x] = sky[2 * y][2 * x];
}

static void test_half_horizon(void)
{
    paint_half();
    CHECK(half[25][65] == CLOUD && half[100][160] == CLOUD);
    CHECK(rr95_clouds_new_sky("Images/Horizons/LCity.BOB", &half[0][0], W / 2, H / 2));
    CHECK(rr95_clouds_ready() && strstr(last_log, "LCity horizon cleaned"));
    CHECK(half[25][65] == SKY && half[100][160] == SKY && half[H / 2 - 1][0] == ROCK && half[H / 2 - 1][200] == ROCK);
    int rock = 0, wrong = 0;
    for (int y = 0; y < H / 2; ++y)
        for (int x = 0; x < W / 2; ++x) {
            rock += half[y][x] == ROCK;
            wrong += half[y][x] == ROCK && sky[2 * y][2 * x] != ROCK;
        }
    CHECK(rock > 0 && wrong == 0);
    short small[W / 2];
    const short *line = rr95_clouds_skyline_half(rr95_clouds_skyline(), small);
    int off = 0;
    for (int x = 0; x < W / 2; ++x) {
        int first = 0;
        while (first < H / 2 && half[first][x] != ROCK) ++first;
        off += line[x] > first || line[x] < first - 1;
    }
    CHECK(line == small && off == 0);
    CHECK(!rr95_clouds_skyline_half(NULL, small) && !rr95_clouds_skyline_half(rr95_clouds_skyline(), NULL));
}

static void test_low_res_layer(void)
{
    paint_half();
    rr95_clouds_seed(99);
    CHECK(rr95_clouds_new_sky("Images/Horizons/LSierra.BOB", &half[0][0], W / 2, H / 2));
    short small[W / 2];
    rr95_clouds_skyline_half(rr95_clouds_skyline(), small);
    RRCloudsView inset = {&screen[0][0], sizeof screen[0], 640, 480, 160, 120, 320, 0, W / 2, 1, 0};
    int frames_with_clouds = 0, misplaced = 0, below = 0, outside = 0;
    for (int frame = 0; frame < 120; ++frame) {
        memset(screen, SKY, sizeof screen);
        inset.ticks = 1 + frame;
        inset.pan = frame / 2;
        inset.speed = 100 << 12;
        frames_with_clouds += rr95_clouds_draw(&inset, NULL) > 0;
        misplaced += outside_placed(CLOUD, (Box){19 / 128.0f, 15 / 64.0f, 101 / 128.0f, 49 / 64.0f},
                                    (Box){9 / 64.0f, 7 / 32.0f, 51 / 64.0f, 25 / 32.0f});
        outside += count_cloud_pixels(0, 160, 0, 480, CLOUD) + count_cloud_pixels(480, 1200, 0, 480, CLOUD) +
                   count_cloud_pixels(160, 480, 0, 120, CLOUD) +
                   count_cloud_pixels(160, 480, 120 + RR_CLOUDS_HORIZON_Y / 2, 480, CLOUD);
        for (int x = 160; x < 480; ++x) {
            int u = ((x - 160 - inset.pan) % (W / 2) + W / 2) % (W / 2);
            for (int y = 120 + small[u]; y < 480; ++y) below += screen[y][x] == CLOUD;
        }
    }
    CHECK(rr95_clouds_count() == rr95_clouds_wanted(640) && frames_with_clouds == 120);
    CHECK(misplaced == 0 && outside == 0 && below == 0);
}

static void test_layer(void)
{
    CHECK(rr95_clouds_wanted(320) == 9 && rr95_clouds_wanted(200) == 8 && rr95_clouds_wanted(640) == 18 && rr95_clouds_wanted(856) == 24);
    CHECK(rr95_clouds_wanted(1704) == 48 && rr95_clouds_wanted(2048) == 58 && rr95_clouds_wanted(9000) == 100);

    CHECK(start("[Display]\nclouds = original\n") == RR_CLOUDS_ORIGINAL);
    paint_sky();
    CHECK(!rr95_clouds_new_sky("Images/Horizons/City.BOB", &sky[0][0], W, H));
    CHECK(sky[50][130] == CLOUD && !rr95_clouds_ready());

    CHECK(start("[Display]\nclouds = moving\n") == RR_CLOUDS_MOVING);
    CHECK(!rr95_clouds_new_sky("Images/Horizons/LCity.BOB", &sky[0][0], 360, 161));
    CHECK(!rr95_clouds_ready() && strstr(last_log, "360x161"));
    test_half_horizon();
    paint_sky();
    rr95_clouds_seed(1234);
    CHECK(rr95_clouds_new_sky("Images/Horizons/City.BOB", &sky[0][0], W, H));
    CHECK(rr95_clouds_ready() && sky[50][130] == SKY && strstr(last_log, "City horizon cleaned"));

    int art_count = 0;
    uint64_t generation = 0;
    const RRRaceSkyArt *art = rr95_clouds_sky_art(&art_count, &generation);
    CHECK(art_count == 28 && art[0].width == 128 && art[0].height == 64 && art[1].width == 64 && art[1].height == 32);
    CHECK(art[0].argb[0] == 0 && art[0].argb[30 * 128 + 50] == (0xff000000u | 74u << 16 | 181u << 8 | 37u));
    CHECK(art[1].argb[10 * 64 + 20] == art[0].argb[30 * 128 + 50] && art[1].argb[0] == 0);
    RRColor live[256];
    for (int i = 0; i < 256; ++i) live[i] = fixture_color(i);
    RRColor tint = rr95_clouds_tint(live);
    CHECK(tint.red == 255 && tint.green == 255 && tint.blue == 255);
    for (int i = 0; i < 256; ++i) live[i].red /= 2, live[i].green /= 4;
    tint = rr95_clouds_tint(live);
    CHECK(tint.red >= 125 && tint.red <= 129 && tint.green >= 62 && tint.green <= 66 && tint.blue == 255);

    RRCloudsView view = {&screen[0][0], sizeof screen[0], 1200, 480, 100, 0, 856, 0, W, 1, 0};
    int frames_with_clouds = 0, misplaced = 0, placed_frames = 0;
    for (int frame = 0; frame < 120; ++frame) {
        memset(screen, SKY, sizeof screen);
        view.ticks = 1 + frame;
        view.pan = frame;
        view.speed = 100 << 12;
        RRRect dirty[RR_CLOUDS_MAX];
        int touched = rr95_clouds_draw(&view, dirty);
        frames_with_clouds += touched > 0;
        if (frame % 30 == 0) {
            static uint8_t marked[sizeof screen / sizeof screen[0]][sizeof screen[0]];
            memset(marked, 0, sizeof marked);
            for (int i = 0; i < touched; ++i) {
                RRRect r = dirty[i];
                CHECK(r.x >= view.x && r.y >= view.y && r.width && r.height &&
                      r.x + (int)r.width <= view.x + view.width && r.y + (int)r.height <= RR_CLOUDS_HORIZON_Y);
                if (r.x < 0 || r.x >= 1200 || r.y < 0 || r.y >= 480 ||
                    r.width > (unsigned)(1200 - r.x) || r.height > (unsigned)(480 - r.y)) continue;
                for (unsigned y = 0; y < r.height; ++y) memset(marked[r.y + y] + r.x, 1, r.width);
            }
            int missed = 0;
            for (int y = 0; y < 480; ++y)
                for (int x = 0; x < 1200; ++x) missed += screen[y][x] != SKY && !marked[y][x];
            CHECK(missed == 0);
        }
        int placed = 0;
        rr95_clouds_placed(&placed);
        placed_frames += placed > 0;
        misplaced += outside_placed(CLOUD, (Box){19 / 128.0f, 15 / 64.0f, 101 / 128.0f, 49 / 64.0f},
                                    (Box){9 / 64.0f, 7 / 32.0f, 51 / 64.0f, 25 / 32.0f});
        CHECK(count_cloud_pixels(0, 100, 0, 480, CLOUD) == 0);
        CHECK(count_cloud_pixels(956, 1200, 0, 480, CLOUD) == 0);
        CHECK(count_cloud_pixels(100, 956, RR_CLOUDS_HORIZON_Y, 480, CLOUD) == 0);
        for (int x = 100; x < 956; ++x) {
            int u = ((x - 100 - view.pan) % W + W) % W;
            int top = rock_top(u) - (u >= 400 && u < 430);
            if (top > RR_CLOUDS_HORIZON_Y) top = RR_CLOUDS_HORIZON_Y;
            for (int y = top; y < 480; ++y) CHECK(screen[y][x] == SKY);
        }
        for (int y = 0; y < 480; ++y)
            for (int x = 0; x < 1200; ++x)
                if (screen[y][x] != SKY && screen[y][x] != CLOUD && screen[y][x] != EDGE) {
                    CHECK(!"unexpected color");
                    y = 480;
                    break;
                }
    }
    CHECK(rr95_clouds_count() == 24 && frames_with_clouds == 120 && placed_frames == 120 && misplaced == 0);
    view.width = 1704;
    view.x = 0;
    view.surface_width = 1200;
    CHECK(rr95_clouds_draw(&view, NULL) == 0);

    offer_images = true;
    CHECK(start("[Display]\nclouds = 3do\n") == RR_CLOUDS_3DO);
    paint_sky();
    CHECK(rr95_clouds_new_sky("Images/Horizons/Sierra.BOB", &sky[0][0], W, H));
    RRCloudsView wide = {&screen[0][0], sizeof screen[0], 1200, 480, 0, 0, 1136, 0, W, 1, 0};
    int drawn = 0, mapped = 0;
    for (int frame = 0; frame < 60; ++frame) {
        memset(screen, SKY, sizeof screen);
        wide.ticks = 1 + frame;
        drawn += rr95_clouds_draw(&wide, NULL);
        mapped += count_cloud_pixels(0, 1136, 0, RR_CLOUDS_HORIZON_Y, 200);
        misplaced += outside_placed(200, (Box){7 / 64.0f, 3 / 32.0f, 57 / 64.0f, 29 / 32.0f},
                                    (Box){0, 0, 0, 0});
        CHECK(count_cloud_pixels(0, 1200, 0, 480, CLOUD) == 0);
    }
    CHECK(drawn > 0 && mapped > 0 && rr95_clouds_count() == 32 && misplaced == 0);
    art = rr95_clouds_sky_art(&art_count, &generation);
    CHECK(art_count == 30 && art[0].width == 64 && art[0].height == 32 && art[1].width == 0);
    CHECK(art[0].argb[10 * 64 + 20] == 0xfffafafau && art[0].argb[0] == 0);
    offer_images = false;
    CHECK(start("[Display]\nclouds = moving\n") == RR_CLOUDS_MOVING);
    test_low_res_layer();
}

int main(int argc, char **argv)
{
    const char *base = argc > 1 ? argv[1] : "clouds-test";
    _mkdir(base);
    snprintf(game, sizeof game, "%s\\game", base);
    snprintf(art, sizeof art, "%s\\art\\", base);
    snprintf(ini, sizeof ini, "%s\\clouds.ini", base);
    test_settings();
    test_select();
    test_cleaning();
    test_layer();
    remove(ini);
    puts("Clouds: setting, choosing from the menu, 3DO fallback, horizon cleaning and the drifting layer checked.");
    return failures ? 1 : 0;
}
