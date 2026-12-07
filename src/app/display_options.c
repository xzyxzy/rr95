#include "display_options.h"
#include "../shim/shim.h"

static bool configure_display(const RRDisplaySettings *settings, unsigned persist, bool resize_window)
{
    if (!rr_display_valid(settings) || !g_shim.window || (persist && !g_shim.settings)) return false;
    RRDisplaySettings old = g_shim.display, next = *settings, saved, stored;
    if (persist && rr_display_load(g_shim.settings, &saved) != RR_OK) return false;
    bool saving = false;
    if (g_shim.platform_api->window_query(g_shim.window, &old.window) != RR_OK) return false;
    bool maximized = false;
    if (g_shim.platform_api->window_is_maximized &&
        g_shim.platform_api->window_is_maximized(g_shim.window, &maximized) != RR_OK) return false;
    bool changed = next.window.width != old.window.width || next.window.height != old.window.height ||
                   next.window.fullscreen != old.window.fullscreen || next.window.monitor != old.window.monitor;
    RRStatus status = RR_OK;
    if (resize_window || changed) status = g_shim.platform_api->window_configure(g_shim.window, &next.window);
    if (status == RR_OK) status = g_shim.platform_api->window_query(g_shim.window, &next.window);
    if (status == RR_OK && g_shim.renderer)
        status = g_shim.renderer_api->set_integer_scaling(g_shim.renderer, next.integer_scaling);
    if (status == RR_OK && persist) {
        saving = true;
        stored = saved;
        rr_display_override(&stored, &next, persist);
        status = rr_display_save(g_shim.settings, &stored);
    }
    if (status != RR_OK) {
        shim_log("display change failed (status %d): %s; restoring previous display", (int)status,
                 g_shim.platform_api->last_error(g_shim.platform));
        if (resize_window || changed) {
            g_shim.platform_api->window_configure(g_shim.window, &old.window);
            if (maximized && g_shim.platform_api->window_set_maximized)
                g_shim.platform_api->window_set_maximized(g_shim.window, true);
        }
        if (g_shim.renderer) g_shim.renderer_api->set_integer_scaling(g_shim.renderer, old.integer_scaling);
        if (saving) rr_display_save(g_shim.settings, &saved);
        return false;
    }
    g_shim.display = next;
    shim_mark_display_dirty();
    shim_log("display: %s, window %ux%u, monitor %u, scaling %s", next.window.fullscreen ? "borderless" : "windowed",
             (unsigned)next.window.width, (unsigned)next.window.height, (unsigned)next.window.monitor,
             next.integer_scaling ? "integer" : "fit");
    return true;
}

bool rr95_apply_display(const RRDisplaySettings *settings)
{
    return configure_display(settings, RR_DISPLAY_SIZE | RR_DISPLAY_MODE, true);
}

static bool current_display(RRDisplaySettings *out)
{
    *out = g_shim.display;
    return g_shim.window && g_shim.platform_api->window_query(g_shim.window, &out->window) == RR_OK;
}

bool rr95_select_monitor(uint32_t monitor)
{
    RRDisplaySettings next;
    if (!current_display(&next)) return false;
    next.window.monitor = monitor;
    return configure_display(&next, RR_DISPLAY_MONITOR, false);
}

bool rr95_select_scaling(bool integer_scaling)
{
    RRDisplaySettings next;
    if (!current_display(&next)) return false;
    next.integer_scaling = integer_scaling;
    return configure_display(&next, RR_DISPLAY_SCALING, false);
}

bool rr95_display_hotkey(const RREvent *event, bool alt_down)
{
    static bool consumed[2];
    if (!event || (event->type != RR_EVENT_KEY_DOWN && event->type != RR_EVENT_KEY_UP)) return false;
    if (event->window && event->window != g_shim.window) return false;
    int key;
    if (event->data.key.key == RR_KEY_RETURN) key = 0;
    else if (event->data.key.key == RR_KEY_KP_ENTER) key = 1;
    else return false;
    if (event->type == RR_EVENT_KEY_UP) {
        bool handled = consumed[key];
        consumed[key] = false;
        return handled;
    }
    if (event->data.key.repeat) return consumed[key];
    bool alt = alt_down || (event->data.key.modifiers & (RR_MOD_LEFT_ALT | RR_MOD_RIGHT_ALT));
    consumed[key] = alt;
    if (!alt) return false;
    RRDisplaySettings next;
    if (current_display(&next)) {
        next.window.fullscreen = !next.window.fullscreen;
        if (!configure_display(&next, RR_DISPLAY_MODE, true)) shim_log("Alt+Enter: display toggle failed");
    }
    return true;
}
