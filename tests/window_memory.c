#include "../src/app/window_memory.h"
#include "../src/shim/shim.h"

#include <stdio.h>
#include <string.h>

static int failures;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)

ShimState g_shim;
static RRWindowPlacement placement;
static uint64_t now_ms;
static const RRSettings *closed;

void shim_log(const char *format, ...) { (void)format; }

RRStatus __real_rr_settings_close(RRSettings *settings);
RRStatus __real_rr_settings_open_key(RRSettings *settings, const char *path, bool create, RRSettingsKey **out);

RRStatus __wrap_rr_settings_close(RRSettings *settings)
{
    closed = settings;
    return __real_rr_settings_close(settings);
}

RRStatus __wrap_rr_settings_open_key(RRSettings *settings, const char *path, bool create, RRSettingsKey **out)
{
    CHECK(settings && settings != closed);
    if (!settings || settings == closed) return RR_ERROR_STATE;
    return __real_rr_settings_open_key(settings, path, create, out);
}

static RRStatus get_placement(RRWindow *window, RRWindowPlacement *out)
{
    (void)window;
    *out = placement;
    return RR_OK;
}

static uint64_t ticks(RRPlatform *platform) { (void)platform; return now_ms; }

static const RRPlatformApi api = {.ticks_ms = ticks, .window_get_placement = get_placement};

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

static void start(const char *path)
{
    closed = NULL;
    now_ms = 1000;
    placement = (RRWindowPlacement){100, 100, 1280, 960, false, false};
    g_shim.settings = NULL;
    CHECK(rr_settings_open(path, &g_shim.settings) == RR_OK);
    CHECK(rr95_window_memory_startup(g_shim.settings));
    CHECK(g_shim.window_hook == rr95_window_memory_tick);
    g_shim.window_hook(false);
    placement.x = 300;
    placement.y = 200;
    g_shim.window_hook(false);
    now_ms += 100;
    g_shim.window_hook(false);
}

static void close_settings(void)
{
    CHECK(rr_settings_close(g_shim.settings) == RR_OK);
    g_shim.settings = NULL;
}

int main(int argc, char **argv)
{
    const char *path = argc > 1 ? argv[1] : "window-memory.ini";
    g_shim.platform_api = &api;
    g_shim.window = (RRWindow *)1;
    g_shim.display.window.width = 1280;
    g_shim.display.window.height = 960;

    remove(path);
    start(path);
    close_settings();
    g_shim.window_hook(true);
    CHECK(!file_has(path, "window_x = 300"));

    remove(path);
    start(path);
    g_shim.window_hook(true);
    close_settings();
    g_shim.window_hook(true);
    CHECK(file_has(path, "window_x = 300") && file_has(path, "window_y = 200"));

    closed = NULL;
    CHECK(rr_settings_open(path, &g_shim.settings) == RR_OK);
    CHECK(rr95_window_memory_startup(g_shim.settings));
    CHECK(g_shim.has_saved_placement && g_shim.saved_placement.x == 300 && g_shim.saved_placement.y == 200);
    close_settings();

    remove(path);
    if (!failures) puts("Window memory saves a moved window at shutdown and leaves a closed settings store alone.");
    return failures ? 1 : 0;
}
