#include "display_settings.h"
#include "settings_schema.h"

#include <string.h>

static const char *const names[] = {
    "RR95WindowWidth", "RR95WindowHeight", "RR95WindowMode", "RR95Monitor", "RR95IntegerScaling"
};

void rr_display_defaults(RRDisplaySettings *out)
{
    *out = (RRDisplaySettings){{1280, 960, 0, true}, false};
}

bool rr_display_valid(const RRDisplaySettings *settings)
{
    return settings && settings->window.width >= 320 && settings->window.width <= 16384 &&
           settings->window.height >= 240 && settings->window.height <= 16384 &&
           settings->window.monitor <= 255;
}

static uint32_t value_at(const RRDisplaySettings *settings, unsigned i)
{
    switch (i) {
    case 0: return settings->window.width;
    case 1: return settings->window.height;
    case 2: return settings->window.fullscreen;
    case 3: return settings->window.monitor;
    default: return settings->integer_scaling;
    }
}

static RRStatus put(RRSettingsKey *key, unsigned i, uint32_t value)
{
    uint8_t bytes[4] = {(uint8_t)value, (uint8_t)(value >> 8), (uint8_t)(value >> 16), (uint8_t)(value >> 24)};
    return rr_settings_set(key, names[i], i == 4 ? RR_SETTING_BINARY : RR_SETTING_UINT32,
                           bytes, i == 4 ? 1 : 4);
}

RRStatus rr_display_load_initial(RRSettings *store, RRDisplaySettings *out, bool *default_size)
{
    if (default_size) *default_size = false;
    if (!store || !out) return RR_ERROR_ARGUMENT;
    unsigned missing_dimensions = 0;
    rr_display_defaults(out);
    RRSettingsKey *key = NULL;
    RRStatus status = rr_settings_open_key(store, RR_SCHEMA_KEY, true, &key);
    if (status != RR_OK) return status;
    for (unsigned i = 0; i < 5 && status == RR_OK; ++i) {
        uint8_t bytes[4] = {0};
        size_t size = sizeof bytes;
        RRSettingType type;
        RRStatus found = rr_settings_get(key, names[i], &type, bytes, &size);
        if (found == RR_ERROR_NOT_FOUND) {
            if (i < 2) ++missing_dimensions;
            status = put(key, i, value_at(out, i));
        } else if (found == RR_OK && size == (i == 4 ? 1u : 4u) &&
                   type == (i == 4 ? RR_SETTING_BINARY : RR_SETTING_UINT32)) {
            uint32_t value = bytes[0] | (uint32_t)bytes[1] << 8 | (uint32_t)bytes[2] << 16 |
                             (uint32_t)bytes[3] << 24;
            switch (i) {
            case 0: if (value >= 320 && value <= 16384) out->window.width = value; break;
            case 1: if (value >= 240 && value <= 16384) out->window.height = value; break;
            case 2: if (value <= 1) out->window.fullscreen = value != 0; break;
            case 3: if (value <= 255) out->window.monitor = value; break;
            case 4: if (value <= 1) out->integer_scaling = value != 0; break;
            }
        } else if (found != RR_OK && found != RR_ERROR_BUFFER_SIZE) {
            status = found;
        }
    }
    rr_settings_close_key(key);
    if (default_size && status == RR_OK) *default_size = missing_dimensions == 2;
    return status;
}

RRStatus rr_display_load(RRSettings *store, RRDisplaySettings *out)
{
    return rr_display_load_initial(store, out, NULL);
}

RRStatus rr_display_save(RRSettings *store, const RRDisplaySettings *settings)
{
    if (!store || !rr_display_valid(settings)) return RR_ERROR_ARGUMENT;
    RRSettingsKey *key = NULL;
    RRStatus status = rr_settings_open_key(store, RR_SCHEMA_KEY, true, &key);
    if (status != RR_OK) return status;
    for (unsigned i = 0; i < 5 && status == RR_OK; ++i) status = put(key, i, value_at(settings, i));
    rr_settings_close_key(key);
    return status == RR_OK ? rr_settings_flush(store) : status;
}

void rr_display_override(RRDisplaySettings *settings, const RRDisplaySettings *overrides, unsigned mask)
{
    if (mask & RR_DISPLAY_SIZE) {
        settings->window.width = overrides->window.width;
        settings->window.height = overrides->window.height;
    }
    if (mask & RR_DISPLAY_MODE) settings->window.fullscreen = overrides->window.fullscreen;
    if (mask & RR_DISPLAY_MONITOR) settings->window.monitor = overrides->window.monitor;
    if (mask & RR_DISPLAY_SCALING) settings->integer_scaling = overrides->integer_scaling;
}

static bool number(const char **text, uint32_t maximum, uint32_t *out)
{
    const char *p = *text;
    uint32_t value = 0;
    if (*p < '0' || *p > '9') return false;
    do {
        unsigned digit = (unsigned)(*p++ - '0');
        if (value > (maximum - digit) / 10) return false;
        value = value * 10 + digit;
    } while (*p >= '0' && *p <= '9');
    *text = p;
    *out = value;
    return true;
}

bool rr_display_parse_dimension(const char *text, uint32_t minimum, uint32_t *out)
{
    uint32_t value;
    if (!text || !out || !number(&text, 16384, &value) || *text || value < minimum) return false;
    *out = value;
    return true;
}

int rr_display_parse_option(int argc, char **argv, int *index, RRDisplaySettings *out, unsigned *mask)
{
    const char *arg = argv[*index];
    if (!strcmp(arg, "--fullscreen") || !strcmp(arg, "--windowed")) {
        out->window.fullscreen = !strcmp(arg, "--fullscreen");
        *mask |= RR_DISPLAY_MODE;
    } else if (!strcmp(arg, "--integer-scaling") || !strcmp(arg, "--no-integer-scaling")) {
        out->integer_scaling = !strcmp(arg, "--integer-scaling");
        *mask |= RR_DISPLAY_SCALING;
    } else if (!strcmp(arg, "--window-size") || !strcmp(arg, "--monitor")) {
        if (*index + 1 >= argc) return -1;
        const char *text = argv[*index + 1];
        uint32_t width, height;
        if (!strcmp(arg, "--monitor")) {
            if (!number(&text, 255, &width) || *text) return -1;
            out->window.monitor = width;
            *mask |= RR_DISPLAY_MONITOR;
        } else {
            if (!number(&text, 16384, &width) || (*text != 'x' && *text != 'X')) return -1;
            ++text;
            if (!number(&text, 16384, &height) || *text || width < 320 || height < 240) return -1;
            out->window.width = width;
            out->window.height = height;
            *mask |= RR_DISPLAY_SIZE;
        }
        ++*index;
    } else return 0;
    return 1;
}
