#include "../src/features/odometer.h"
#include "../src/settings/feature_flags.h"
#include "../src/settings/settings_schema.h"

#include <limits.h>
#include <stdio.h>

static int failures;

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)

void shim_log(const char *format, ...) { (void)format; }

enum { START_Z = 50 << 8, MILE = RR_DISTANCE_TENTH_MILE, KM = RR_DISTANCE_TENTH_KM };

static int odometer(int z, bool metric)
{
    return metric ? ((z >> 5) - 400) / 165 : ((z >> 8) - 50) / 33;
}

static bool settings_load(const char *path, int value)
{
    RRSettings *settings = NULL;
    bool ok = rr_settings_open(path, &settings) == RR_OK;
    if (ok && value >= 0) {
        RRSettingsKey *key = NULL;
        ok = rr_settings_open_key(settings, RR_SCHEMA_KEY, true, &key) == RR_OK &&
             rr_feature_value_put(key, "RR95Odometer", (uint32_t)value, false) == RR_OK;
        if (key) rr_settings_close_key(key);
    }
    ok = ok && rr95_odometer_startup(settings);
    if (settings) ok = rr_settings_close(settings) == RR_OK && ok;
    return ok;
}

static void adds_up(int tenths, bool metric)
{
    int unit = metric ? KM : MILE, finish = START_Z + tenths * unit, z;

    for (z = START_Z; z <= finish; z += 97)
        CHECK(odometer(z, metric) + rr95_distance_remaining_tenths(finish - z, metric) == tenths);
    CHECK(rr95_distance_remaining_tenths(finish - START_Z, metric) == tenths);
    CHECK(rr95_distance_remaining_tenths(0, metric) == 0);
}

int main(int argc, char **argv)
{
    const char *path = argc > 1 ? argv[1] : "odometer.ini";
    static const int lengths[] = {
        53, 84, 115, 135, 163, 53, 79, 98, 129, 171,
        53, 80, 110, 150, 168, 50, 76, 106, 128, 185,
        55, 81, 110, 126, 161
    };
    size_t i;

    CHECK(rr95_distance_remaining_tenths(1, false) == 1);
    CHECK(rr95_distance_remaining_tenths(MILE, false) == 1);
    CHECK(rr95_distance_remaining_tenths(MILE + 1, false) == 2);
    CHECK(rr95_distance_remaining_tenths(KM, true) == 1);
    CHECK(rr95_distance_remaining_tenths(KM + 1, true) == 2);
    CHECK(rr95_distance_remaining_tenths(165 * MILE, false) == 165);
    CHECK(rr95_distance_remaining_tenths(165 * MILE, true) == 264);
    CHECK(rr95_distance_remaining_tenths(-1, false) == 0);
    CHECK(rr95_distance_remaining_tenths(INT_MIN, true) == 0);
    CHECK(rr95_distance_remaining_tenths(INT_MAX, false) == INT_MAX / MILE + 1);
    for (i = 0; i < sizeof lengths / sizeof *lengths; ++i) {
        adds_up(lengths[i], false);
        adds_up(lengths[i] * 1609 / 1000, true);
    }

    remove(path);
    CHECK(settings_load(path, -1) && !rr95_odometer_remaining());
    CHECK(rr95_distance_shown(42, 10 * MILE, 0) == 42);
    CHECK(settings_load(path, 1) && rr95_odometer_remaining());
    CHECK(rr95_distance_shown(42, 10 * MILE, 0) == 10);
    CHECK(rr95_distance_shown(42, 10 * KM, 1) == 10);
    CHECK(rr95_distance_shown(42, -5000, 0) == 0);
    CHECK(settings_load(path, -1) && rr95_odometer_remaining());
    CHECK(settings_load(path, 0) && !rr95_odometer_remaining());
    CHECK(rr95_distance_shown(7, 10 * KM, 1) == 7);
    for (int tenths = 0; tenths <= 400; ++tenths) {
        int km_z = (tenths * 165 + 400) << 5, mile_z = (tenths * 33 + 50) << 8;
        CHECK(rr95_distance_ridden_tenths(km_z, true) == tenths);
        CHECK(rr95_distance_ridden_tenths(mile_z, false) == tenths);
        CHECK(rr95_distance_ridden_tenths(km_z, true) == odometer(km_z, true));
    }
    CHECK((unsigned char)odometer((256 * 165 + 400) << 5, true) == 0);
    rr95_distance_record((256 * 165 + 400) << 5, 1);
    CHECK(rr95_distance_ridden() == 256);
    rr95_distance_record((298 * 165 + 400) << 5, 1);
    CHECK(rr95_distance_ridden() == 298);
    rr95_distance_record(0, 0);
    CHECK(rr95_distance_ridden() == 0);
    CHECK(settings_load(path, 5) && !rr95_odometer_remaining());
    {
        RRSettings *settings = NULL;
        CHECK(rr_settings_open(path, &settings) == RR_OK && rr95_odometer_startup(settings));
        CHECK(rr95_odometer_select_remaining(true) && rr95_odometer_remaining());
        if (settings) CHECK(rr_settings_close(settings) == RR_OK);
    }
    CHECK(settings_load(path, -1) && rr95_odometer_remaining());

    remove(path);
    if (!failures) puts("odometer: all checks passed");
    return failures != 0;
}
