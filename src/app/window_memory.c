#include "window_memory.h"
#include "../settings/feature_flags.h"
#include "../settings/settings_schema.h"
#include "../shim/shim.h"

#include <string.h>

enum { SETTLE_MS = 500 };

static RRWindowPlacement opened, saved, pending;
static bool have_opened, have_pending;
static uint64_t pending_since;

static bool get(RRSettingsKey *key, const char *name, uint8_t bytes[4], size_t want)
{
    size_t size = 4;
    RRSettingType type;
    memset(bytes, 0, 4);
    return rr_settings_get(key, name, &type, bytes, &size) == RR_OK && size == want &&
           type == (want == 1 ? RR_SETTING_BINARY : RR_SETTING_UINT32);
}

bool rr95_window_memory_startup(RRSettings *settings)
{
    have_opened = have_pending = false;
    g_shim.has_saved_placement = false;
    g_shim.window_hook = rr95_window_memory_tick;
    if (!settings) return false;
    RRSettingsKey *key = NULL;
    if (rr_settings_open_key(settings, RR_SCHEMA_KEY, true, &key) != RR_OK) return false;
    uint8_t x[4], y[4], maximized[4];
    bool have = get(key, "RR95WindowX", x, 4) && get(key, "RR95WindowY", y, 4);
    if (!get(key, "RR95WindowMaximized", maximized, 1)) maximized[0] = 0;
    rr_settings_close_key(key);
    if (!have) return true;
    g_shim.saved_placement = (RRWindowPlacement){
        (int32_t)(x[0] | (uint32_t)x[1] << 8 | (uint32_t)x[2] << 16 | (uint32_t)x[3] << 24),
        (int32_t)(y[0] | (uint32_t)y[1] << 8 | (uint32_t)y[2] << 16 | (uint32_t)y[3] << 24),
        g_shim.display.window.width, g_shim.display.window.height, maximized[0] == 1, false};
    g_shim.has_saved_placement = true;
    shim_log("window: reopening at %d,%d %ux%u%s", (int)g_shim.saved_placement.x, (int)g_shim.saved_placement.y,
             (unsigned)g_shim.saved_placement.width, (unsigned)g_shim.saved_placement.height,
             g_shim.saved_placement.maximized ? ", maximized" : "");
    return true;
}

static bool same(const RRWindowPlacement *a, const RRWindowPlacement *b)
{
    return a->x == b->x && a->y == b->y && a->width == b->width && a->height == b->height &&
           a->maximized == b->maximized;
}

static void save(const RRWindowPlacement *now)
{
    RRSettings *store = g_shim.settings;
    if (!store) return;
    RRSettingsKey *key = NULL;
    if (rr_settings_open_key(store, RR_SCHEMA_KEY, true, &key) != RR_OK) return;
    RRStatus status = RR_OK;
    if (now->x != saved.x || now->y != saved.y) {
        status = rr_feature_value_put(key, "RR95WindowX", (uint32_t)now->x, false);
        if (status == RR_OK) status = rr_feature_value_put(key, "RR95WindowY", (uint32_t)now->y, false);
    }
    if (status == RR_OK && (now->width != saved.width || now->height != saved.height) && now->width >= 320 &&
        now->height >= 240) {
        status = rr_feature_value_put(key, "RR95WindowWidth", now->width, false);
        if (status == RR_OK) status = rr_feature_value_put(key, "RR95WindowHeight", now->height, false);
    }
    if (status == RR_OK && now->maximized != saved.maximized) {
        status = rr_feature_value_put(key, "RR95WindowMaximized", now->maximized, true);
    }
    rr_settings_close_key(key);
    if (status == RR_OK) status = rr_settings_flush(store);
    if (status != RR_OK) {
        shim_log("window: saving its spot failed: %s", rr_settings_last_error(store));
        return;
    }
    saved = *now;
    shim_log("window: saved %d,%d %ux%u%s", (int)now->x, (int)now->y, (unsigned)now->width, (unsigned)now->height,
             now->maximized ? ", maximized" : "");
}

void rr95_window_memory_tick(bool closing)
{
    RRWindowPlacement now;
    if (!g_shim.window || !g_shim.platform_api->window_get_placement ||
        g_shim.platform_api->window_get_placement(g_shim.window, &now) != RR_OK)
        return;
    if (!have_opened) {
        opened = saved = now;
        have_opened = true;
        return;
    }
    if (now.fullscreen) {
        have_pending = false;
        return;
    }
    uint64_t at = g_shim.platform_api->ticks_ms(g_shim.platform);
    if (same(&now, &saved)) {
        have_pending = false;
        return;
    }
    if (!have_pending || !same(&now, &pending)) {
        pending = now;
        pending_since = at;
        have_pending = true;
        if (!closing) return;
    }
    if (closing || at - pending_since >= SETTLE_MS) {
        have_pending = false;
        save(&now);
    }
}
