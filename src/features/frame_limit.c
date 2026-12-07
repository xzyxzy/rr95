#include "frame_limit.h"
#include "native_120hz.h"
#include "../settings/settings_schema.h"

void shim_log(const char *format, ...);

static RRSettings *store;
static uint32_t choice;

static bool valid(uint32_t value) { return value == 30 || value == 60 || value == 120; }

static RRStatus read_value(RRSettingsKey *key, uint32_t *value)
{
    RRSettingType type;
    size_t size = sizeof *value;
    RRStatus status = rr_settings_get(key, "RR95FrameLimit", &type, value, &size);
    if (status == RR_OK && (type != RR_SETTING_UINT32 || size != sizeof *value || !valid(*value)))
        return RR_ERROR_ARGUMENT;
    return status;
}

bool rr95_frame_limit_startup(RRSettings *settings)
{
    store = settings;
    choice = rr95_native120_enabled() ? 120 : 60;
    RRSettingsKey *key = NULL;
    if (rr_settings_open_key(settings, RR_SCHEMA_KEY, true, &key) != RR_OK) return false;
    uint32_t saved = choice;
    RRStatus status = read_value(key, &saved);
    if (status == RR_OK) choice = saved;
    else if (status == RR_ERROR_NOT_FOUND || status == RR_ERROR_ARGUMENT || status == RR_ERROR_BUFFER_SIZE) {
        if (status != RR_ERROR_NOT_FOUND) shim_log("frame limiter: unsupported stored limit, using %u FPS", choice);
        status = rr_settings_set(key, "RR95FrameLimit", RR_SETTING_UINT32, &choice, sizeof choice);
    }
    rr_settings_close_key(key);
    return status == RR_OK && rr_settings_flush(settings) == RR_OK;
}

uint32_t rr95_frame_limit_choice(void)
{
    uint32_t value = choice ? choice : rr95_native120_enabled() ? 120 : 60;
    return value == 120 && !rr95_native120_enabled() ? 60 : value;
}

uint32_t rr95_frame_limit_physics(void)
{
    return rr95_native120_enabled() && rr95_frame_limit_choice() == 120 ? 120 : 60;
}

uint32_t rr95_frame_limit_presentation(uint32_t override)
{
    uint32_t physics = rr95_frame_limit_physics();
    uint32_t cap = override ? override : rr95_frame_limit_choice();
    return cap < physics ? cap : physics;
}

bool rr95_frame_limit_select(uint32_t frames_per_second)
{
    if (!store || !valid(frames_per_second)) return false;
    RRSettingsKey *key = NULL;
    if (rr_settings_open_key(store, RR_SCHEMA_KEY, false, &key) != RR_OK) return false;
    uint32_t previous = 0;
    uint8_t previous_native = 0, native = frames_per_second == 120;
    RRSettingType type;
    size_t size = sizeof previous_native;
    RRStatus status = read_value(key, &previous);
    if (status == RR_OK) status = rr_settings_get(key, "RR95Native120Hz", &type, &previous_native, &size);
    if (status != RR_OK || type != RR_SETTING_BINARY || size != sizeof previous_native || previous_native > 1) {
        rr_settings_close_key(key);
        return false;
    }
    status = rr_settings_set(key, "RR95FrameLimit", RR_SETTING_UINT32, &frames_per_second, sizeof frames_per_second);
    if (status == RR_OK) status = rr_settings_set(key, "RR95Native120Hz", RR_SETTING_BINARY, &native, sizeof native);
    if (status == RR_OK) status = rr_settings_flush(store);
    if (status != RR_OK) {
        rr_settings_set(key, "RR95FrameLimit", RR_SETTING_UINT32, &previous, sizeof previous);
        rr_settings_set(key, "RR95Native120Hz", RR_SETTING_BINARY, &previous_native, sizeof previous_native);
    }
    rr_settings_close_key(key);
    if (status != RR_OK) return false;
    choice = frames_per_second;
    rr95_native120_configure(native != 0);
    return true;
}
