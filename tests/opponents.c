#include "../src/features/opponents.h"
#include "../src/features/opponents_grid.h"
#include "../src/settings/settings_schema.h"

#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static int failures;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)

static const int stock_tiles[16] = {50, 123, 54, 56, 52, 98, 108, 118, 88, 51, 53, 55, 57, 83, 93, 88};

static void test_sizing(void)
{
    CHECK(rr_opponents_clamp(-5) == 0);
    CHECK(rr_opponents_clamp(251) == 250);
    CHECK(rr_opponents_slots(14, 14) == 16);
    CHECK(rr_opponents_slots(0, 14) == 16);
    CHECK(rr_opponents_slots(14, 13) == 16);
    CHECK(rr_opponents_stock_riders(14, 13) == 13);
    CHECK(rr_opponents_stock_riders(7, 13) == 7);
    CHECK(rr_opponents_stock_riders(0, 14) == 0);
    CHECK(rr_opponents_extras(14, 14) == 0);
    CHECK(rr_opponents_extras(15, 14) == 1);
    CHECK(rr_opponents_extras(15, 13) == 2);
    CHECK(rr_opponents_slots(250, 14) == 252);
    CHECK(rr_opponents_slots(250, 13) == 253);
    CHECK(rr_opponents_slots(250, 13) == RR_FIELD_MAX_SLOTS);
    CHECK(rr_opponents_slots(999, 14) == 252);
    for (int n = 15; n <= 250; ++n)
        for (int available = 13; available <= 14; ++available) {
            int slots = rr_opponents_slots(n, available);
            CHECK(rr_opponents_stock_riders(n, available) + rr_opponents_extras(n, available) == n);
            CHECK(slots - 2 >= n);
            CHECK(slots <= RR_FIELD_MAX_SLOTS);
        }
}

static void test_start_clamp(void)
{
    CHECK(rr_opponents_start(0, 14) == RR_START_ORIGINAL);
    CHECK(rr_opponents_start(-3, 14) == RR_START_ORIGINAL);
    CHECK(rr_opponents_start(1, 0) == 1);
    CHECK(rr_opponents_start(2, 0) == 1);
    CHECK(rr_opponents_start(15, 14) == 15);
    CHECK(rr_opponents_start(16, 14) == 15);
    CHECK(rr_opponents_start(251, 250) == 251);
    CHECK(rr_opponents_start(252, 250) == 251);
    CHECK(rr_opponents_start(200, 50) == 51);
    CHECK(rr_opponents_start(100, 1000) == 100);
}

static bool unique(const RRGridSpot *spots, int count, int player_tile, int player_x)
{
    for (int i = 0; i < count; ++i) {
        if (spots[i].tile == player_tile && spots[i].x == player_x) return false;
        for (int j = i + 1; j < count; ++j)
            if (spots[i].tile == spots[j].tile && spots[i].x == spots[j].x) return false;
    }
    return true;
}

static void test_original_extras(void)
{
    RRGridSpot spots[RR_FIELD_MAX_SLOTS];
    int placed = rr_grid_original_extras(stock_tiles, 16, 237, spots);
    CHECK(placed == 237);
    CHECK(unique(spots, placed, 50, 0x4000));
    int per_tile[128] = {0};
    for (int i = 0; i < placed; ++i) {
        CHECK(spots[i].tile >= RR_GRID_AHEAD_FIRST && spots[i].tile <= RR_GRID_LAST_TILE);
        for (int t = 0; t < 16; ++t) CHECK(spots[i].tile != stock_tiles[t]);
        ++per_tile[spots[i].tile];
        if (i) CHECK(spots[i].tile >= spots[i - 1].tile);
    }
    for (int t = 0; t < 128; ++t) CHECK(per_tile[t] <= RR_GRID_LANES);
    CHECK(rr_grid_original_extras(stock_tiles, 16, 0, spots) == 0);
    int busy[70];
    for (int i = 0; i < 70; ++i) busy[i] = 58 + i;
    CHECK(rr_grid_original_extras(busy, 70, 10, spots) == 0);
}

static int place_of(const RRGridSpot *spots, int count, int player_tile)
{
    int place = 1;
    for (int i = 0; i < count; ++i) place += spots[i].tile > player_tile;
    return place;
}

static void test_exact(void)
{
    RRGridSpot spots[RR_FIELD_MAX_SLOTS];
    int counts[] = {0, 1, 5, 13, 14, 50, 100, 237, 250};
    for (unsigned c = 0; c < sizeof counts / sizeof counts[0]; ++c) {
        int count = counts[c];
        for (int place = 1; place <= count + 1; ++place) {
            int tile = -1;
            CHECK(rr_grid_exact(50, count, place, spots, &tile) == count);
            CHECK(tile >= RR_GRID_FIRST_TILE && tile <= RR_GRID_LAST_TILE);
            CHECK(place_of(spots, count, tile) == place);
            CHECK(unique(spots, count, tile, 0x4000));
            int per_tile[128] = {0};
            for (int i = 0; i < count; ++i) {
                CHECK(spots[i].tile != tile);
                CHECK(spots[i].tile >= RR_GRID_FIRST_TILE && spots[i].tile <= RR_GRID_LAST_TILE);
                ++per_tile[spots[i].tile];
                if (i) CHECK(spots[i].tile <= spots[i - 1].tile);
                int lane = 0;
                while (lane < RR_GRID_LANES && rr_grid_lane_x[lane] != spots[i].x) ++lane;
                CHECK(lane < RR_GRID_LANES);
            }
            for (int t = 0; t < 128; ++t) CHECK(per_tile[t] <= RR_GRID_LANES);
            if (place == count + 1 || count < 240) CHECK(tile == 50);
        }
    }
    int tile = 0;
    CHECK(rr_grid_exact(50, 250, 1, spots, &tile) == 250 && tile == 52);
    CHECK(spots[0].tile == 51 && spots[249].tile == 2);
    CHECK(rr_grid_exact(50, 250, 251, spots, &tile) == 250 && tile == 50);
    CHECK(spots[0].tile == 100 && spots[249].tile == 51);
    CHECK(rr_grid_exact(50, 14, 99, spots, &tile) == 14);
    CHECK(place_of(spots, 14, tile) == 15);
    CHECK(rr_grid_exact(50, 14, 0, spots, &tile) == 14);
    CHECK(place_of(spots, 14, tile) == 1);
    CHECK(rr_grid_exact(50, 700, 1, spots, &tile) == -1);
}

static void test_row_style(void)
{
    signed char styles[RR_GRID_LAST_TILE + 1];
    memset(styles, -1, sizeof styles);
    CHECK(rr_grid_row_style(styles, 60, 2) == 2);
    CHECK(rr_grid_row_style(styles, 60, 0) == 2);
    CHECK(rr_grid_row_style(styles, 60, 1) == 2);
    CHECK(rr_grid_row_style(styles, 61, 0) == 0);
    CHECK(rr_grid_row_style(styles, 61, 2) == 0);
    CHECK(rr_grid_row_style(styles, -1, 2) == 2);
    CHECK(rr_grid_row_style(styles, RR_GRID_LAST_TILE + 1, 1) == 1);
}

void shim_log(const char *format, ...) { (void)format; }

static int saved(RRSettings *store, const char *name)
{
    RRSettingsKey *key = NULL;
    uint8_t bytes[4] = {0};
    size_t size = sizeof bytes;
    RRSettingType type;
    CHECK(rr_settings_open_key(store, RR_SCHEMA_KEY, false, &key) == RR_OK);
    CHECK(rr_settings_get(key, name, &type, bytes, &size) == RR_OK);
    rr_settings_close_key(key);
    return bytes[0] | bytes[1] << 8;
}

static void set_value(RRSettings *store, const char *name, RRSettingType type, const void *data, size_t bytes)
{
    RRSettingsKey *key = NULL;
    CHECK(rr_settings_open_key(store, RR_SCHEMA_KEY, true, &key) == RR_OK);
    CHECK(rr_settings_set(key, name, type, data, bytes) == RR_OK);
    rr_settings_close_key(key);
}

static void write_text(const char *path, const char *text)
{
    FILE *file = fopen(path, "wb");
    CHECK(file != NULL);
    if (file) { fputs(text, file); fclose(file); }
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

static void test_settings(const char *path)
{
    CHECK(!rr95_opponents_startup(NULL));
    CHECK(rr95_opponents_choice() == 14 && rr95_opponents_start_choice() == 0);
    CHECK(!rr95_opponents_select(20));

    remove(path);
    RRSettings *store = NULL;
    CHECK(rr_settings_open(path, &store) == RR_OK);
    CHECK(rr95_opponents_startup(store));
    CHECK(rr95_opponents_choice() == 14 && rr95_opponents_start_choice() == 0);
    CHECK(saved(store, "RR95Opponents") == 14 && saved(store, "RR95StartPosition") == 0);
    CHECK(rr_settings_close(store) == RR_OK);
    CHECK(file_has(path, "opponents = 14"));
    CHECK(file_has(path, "start_position = 0"));

    CHECK(rr_settings_open(path, &store) == RR_OK);
    CHECK(rr95_opponents_startup(store));
    CHECK(rr95_opponents_select(250) && rr95_opponents_choice() == 250);
    CHECK(rr95_opponents_select_start(251) && rr95_opponents_start_choice() == 251);
    CHECK(!rr95_opponents_select_start(252) && rr95_opponents_start_choice() == 251);
    CHECK(!rr95_opponents_select(251) && !rr95_opponents_select(-1) && rr95_opponents_choice() == 250);
    CHECK(rr95_opponents_select(50) && rr95_opponents_start_choice() == 51);
    CHECK(saved(store, "RR95Opponents") == 50 && saved(store, "RR95StartPosition") == 51);
    CHECK(rr95_opponents_select_start(7) && rr95_opponents_select(100) && rr95_opponents_start_choice() == 7);
    CHECK(rr95_opponents_select(0) && rr95_opponents_start_choice() == 1);
    CHECK(rr95_opponents_select_start(0) && rr95_opponents_select(3) && rr95_opponents_start_choice() == 0);
    CHECK(rr_settings_close(store) == RR_OK);
    CHECK(file_has(path, "opponents = 3"));

    CHECK(rr_settings_open(path, &store) == RR_OK);
    CHECK(rr95_opponents_startup(store) && rr95_opponents_choice() == 3);
    HANDLE locked = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    CHECK(locked != INVALID_HANDLE_VALUE);
    if (locked != INVALID_HANDLE_VALUE) {
        CHECK(!rr95_opponents_select(200) && rr95_opponents_choice() == 3);
        CHECK(!rr95_opponents_select_start(2) && rr95_opponents_start_choice() == 0);
        CHECK(saved(store, "RR95Opponents") == 3 && saved(store, "RR95StartPosition") == 0);
        CloseHandle(locked);
    }
    const uint8_t big[] = {251, 0, 0, 0}, wide[] = {14, 0, 1, 0};
    set_value(store, "RR95Opponents", RR_SETTING_UINT32, big, 4);
    CHECK(rr95_opponents_startup(store) && rr95_opponents_choice() == 14);
    set_value(store, "RR95Opponents", RR_SETTING_UINT32, wide, 4);
    CHECK(rr95_opponents_startup(store) && rr95_opponents_choice() == 14);
    set_value(store, "RR95Opponents", RR_SETTING_STRING, "many", 5);
    CHECK(rr95_opponents_startup(store) && rr95_opponents_choice() == 14);
    rr_settings_discard(store);

    write_text(path, "[Race]\nopponents = 30 ; keep this note\nstart_position = 99\n");
    CHECK(rr_settings_open(path, &store) == RR_OK);
    CHECK(rr95_opponents_startup(store));
    CHECK(rr95_opponents_choice() == 30 && rr95_opponents_start_choice() == 31);
    CHECK(rr_settings_close(store) == RR_OK);
    CHECK(file_has(path, "; keep this note"));

    write_text(path, "[Race]\nopponents = 900\nstart_position = 4\n");
    CHECK(rr_settings_open(path, &store) == RR_OK);
    CHECK(rr95_opponents_startup(store));
    CHECK(rr95_opponents_choice() == 250 && rr95_opponents_start_choice() == 4);
    CHECK(rr_settings_close(store) == RR_OK);
    remove(path);
}

static bool reason_is(const char *reason, const char *expected)
{
    return reason && !strcmp(reason, expected);
}

static void test_original_field(void)
{
    CHECK(rr95_opponents_enabled());
    CHECK(!rr95_opponents_original_reason(false, RR95_MODE_THRASH));
    CHECK(!rr95_opponents_original_reason(false, RR95_MODE_BIG_GAME));
    CHECK(reason_is(rr95_opponents_original_reason(true, RR95_MODE_THRASH), "network race"));
    CHECK(reason_is(rr95_opponents_original_reason(true, RR95_MODE_BIG_GAME), "network race"));
    CHECK(reason_is(rr95_opponents_original_reason(true, 3), "network race"));
    CHECK(reason_is(rr95_opponents_original_reason(false, 3), "game mode"));
    CHECK(reason_is(rr95_opponents_original_reason(false, 0), "game mode"));
}

static void test_options_off(const char *path)
{
    write_text(path, "[Race]\nopponents = 100\nstart_position = 1\n\n[Features]\nopponent_options = false\n");
    RRSettings *store = NULL;
    CHECK(rr_settings_open(path, &store) == RR_OK);
    CHECK(rr95_opponents_startup(store) && !rr95_opponents_enabled() && rr95_opponents_choice() == 100);
    CHECK(reason_is(rr95_opponents_original_reason(false, RR95_MODE_THRASH), "opponent options off"));
    CHECK(reason_is(rr95_opponents_original_reason(true, RR95_MODE_BIG_GAME), "opponent options off"));
    rr_settings_discard(store);
    remove(path);
}

static void test_wave_layout(void)
{
    const int view_tiles[] = {0, 1, 40, 49};
    for (unsigned v = 0; v < sizeof view_tiles / sizeof *view_tiles; ++v) {
        RRWaveShape shape = rr_grid_wave_shape(view_tiles[v]);
        CHECK(shape.in_view == view_tiles[v] / shape.row_gap * shape.per_row);
        if (shape.in_view) CHECK(rr_grid_wave_ahead(&shape, shape.in_view - 1) <= view_tiles[v]);
        for (int k = 0; k < RR_OPPONENTS_MAX; ++k) {
            int ahead = rr_grid_wave_ahead(&shape, k), x = rr_grid_wave_x(&shape, k);
            CHECK(ahead >= 1);
            CHECK(x >= -0x8000 && x <= 0x8000);
            if (k) CHECK(ahead >= rr_grid_wave_ahead(&shape, k - 1) && ahead <= rr_grid_wave_ahead(&shape, k - 1) + 1);
            if (k) CHECK(rr_grid_wave_row(&shape, k) >= rr_grid_wave_row(&shape, k - 1));
            for (int j = 0; j < k; ++j) {
                if (rr_grid_wave_ahead(&shape, j) != ahead) continue;
                CHECK(rr_grid_wave_x(&shape, j) != x);
                CHECK(rr_grid_wave_row(&shape, j) == rr_grid_wave_row(&shape, k));
            }
        }
    }
    RRWaveShape shape = rr_grid_wave_shape(49);
    for (int k = 0; k < 49; ++k) {
        CHECK(rr_grid_wave_ahead(&shape, k) == 1 + k);
        CHECK(rr_grid_wave_x(&shape, k) == rr_grid_lane_x[k % RR_GRID_LANES]);
    }
    CHECK(shape.road_per_row >= 2 && shape.road_per_row <= RR_GRID_LANES);
    for (int k = 49; k < RR_OPPONENTS_MAX; ++k)
        CHECK(rr_grid_wave_ahead(&shape, k) == 50 + (k - 49) / shape.road_per_row);
    int pace[8] = {70, 80, 75, 80, 60, 75, 90, 70}, order[8];
    rr_grid_pace_order(pace, 8, 1, order);
    int expect[8] = {6, 1, 3, 2, 5, 0, 7, 4};
    for (int i = 0; i < 8; ++i) CHECK(order[i] == expect[i]);
    rr_grid_pace_order(pace, 8, 10, order);
    int buckets[8] = {6, 1, 3, 0, 2, 5, 7, 4};
    for (int i = 0; i < 8; ++i) CHECK(order[i] == buckets[i]);
    int type[12] = {1, 1, 1, 2, 2, 2, 3, 3, 3, 4, 4, 4}, line[12];
    for (int i = 0; i < 12; ++i) line[i] = i;
    rr_grid_split_types(type, 12, 6, line);
    int seen[12] = {0};
    for (int i = 0; i < 12; ++i) {
        CHECK(line[i] >= 0 && line[i] < 12 && !seen[line[i]]);
        seen[line[i]] = 1;
        if (i) CHECK(type[line[i]] != type[line[i - 1]] || i == 11);
        CHECK(line[i] - i <= 6);
    }
    int alone[4] = {5, 5, 5, 5}, same[4] = {0, 1, 2, 3};
    rr_grid_split_types(alone, 4, 6, same);
    for (int i = 0; i < 4; ++i) CHECK(same[i] == i);
}

int main(int argc, char **argv)
{
    test_sizing();
    test_start_clamp();
    test_original_extras();
    test_exact();
    test_row_style();
    test_wave_layout();
    test_settings(argc > 1 ? argv[1] : "opponents-test.ini");
    test_original_field();
    test_options_off(argc > 1 ? argv[1] : "opponents-test.ini");
    if (failures) fprintf(stderr, "%d opponent checks failed\n", failures);
    else printf("opponent grid, start and settings checks passed\n");
    return failures != 0;
}
