#include "anniversary_videos.h"
#include "showroom_videos.h"
#include "../compat/video_bridge.h"
#include "../settings/feature_flags.h"
#include "../settings/settings_schema.h"
#include "../shim/shim.h"

#include <io.h>
#include <stdio.h>
#include <string.h>

extern int g_dwVideoMode;
static RRSettings *store;
static char directory[MAX_PATH];
static uint32_t quality;
static bool enabled;
static bool available[RR95_VIDEO_TYPES];
static const uint32_t preference[RR95_VIDEO_TYPES] = {RR95_VIDEO_UPSCALED, RR95_VIDEO_HI_RES, RR95_VIDEO_STANDARD};
static const char *const type_names[RR95_VIDEO_TYPES] = {"standard", "hi-res", "hi-res upscaled"};

static bool folder_holds(const char *folder, const char *pattern)
{
    char path[MAX_PATH];
    int n = snprintf(path, sizeof path, "%s/%s/%s", directory, folder, pattern);
    if (n < 0 || n >= (int)sizeof path) return false;
    struct _finddata_t found;
    intptr_t search = _findfirst(path, &found);
    if (search == -1) return false;
    bool file = false;
    do file = !(found.attrib & _A_SUBDIR); while (!file && !_findnext(search, &found));
    _findclose(search);
    return file;
}

int rr95_videos_fallback(uint32_t wanted, const bool present[RR95_VIDEO_TYPES])
{
    if (wanted < RR95_VIDEO_TYPES && present[wanted]) return (int)wanted;
    for (unsigned i = 0; i < RR95_VIDEO_TYPES; ++i)
        if (present[preference[i]]) return (int)preference[i];
    return -1;
}

unsigned rr95_videos_order(uint32_t first, uint32_t order[RR95_VIDEO_TYPES])
{
    unsigned count = 0;
    if (first < RR95_VIDEO_TYPES) order[count++] = first;
    for (unsigned i = 0; i < RR95_VIDEO_TYPES; ++i)
        if (preference[i] != first) order[count++] = preference[i];
    return count;
}

static uint32_t effective(void)
{
    int best = rr95_videos_fallback(quality, available);
    return best < 0 ? quality : (uint32_t)best;
}

static bool any_available(void)
{
    return available[RR95_VIDEO_STANDARD] || available[RR95_VIDEO_HI_RES] || available[RR95_VIDEO_UPSCALED];
}

void rr95_videos_scan(void)
{
    available[RR95_VIDEO_STANDARD] = folder_holds("VIDEO", "*.avi");
    available[RR95_VIDEO_HI_RES] = folder_holds("VIDEO", "*.mp4") || folder_holds("VIDEOS", "*.mp4");
    available[RR95_VIDEO_UPSCALED] = folder_holds("VIDEO_UP", "*.mp4");
}

bool rr95_videos_startup(RRSettings *settings, const char *data_directory)
{
    enabled = false;
    quality = 0;
    store = settings;
    if (!settings || !data_directory || strlen(data_directory) >= sizeof directory) return false;
    strcpy(directory, data_directory);
    rr95_videos_scan();
    quality = RR95_VIDEO_UPSCALED;
    RRSettingsKey *key = NULL;
    RRStatus status = rr_settings_open_key(store, RR_SCHEMA_KEY, true, &key);
    uint32_t flag = 1;
    if (status == RR_OK) {
        RRStatus found = rr_feature_value_get(key, "RR95AnniversaryVideos", &flag, true);
        if (found == RR_ERROR_NOT_FOUND) status = rr_feature_value_put(key, "RR95AnniversaryVideos", flag, true);
        else if (found != RR_OK) status = found;
        if (status == RR_OK) {
            found = rr_feature_value_get(key, "RR95VideoQuality", &quality, false);
            if (found == RR_ERROR_NOT_FOUND) status = rr_feature_value_put(key, "RR95VideoQuality", quality, false);
            else if (found != RR_OK) status = found;
        }
        rr_settings_close_key(key);
    }
    if (quality >= RR95_VIDEO_TYPES || flag > 1) return false;
    if (status != RR_OK || rr_settings_flush(store) != RR_OK) return false;
    enabled = flag != 0;
    if (enabled) {
        shim_log("videos: standard %s, hi-res %s, hi-res upscaled %s", available[0] ? "found" : "missing",
                 available[1] ? "found" : "missing", available[2] ? "found" : "missing");
        if (!any_available()) shim_log("videos: no video files found, so clips are skipped");
        else if (effective() != quality)
            shim_log("videos: %s videos are missing, so %s plays instead", type_names[quality], type_names[effective()]);
    }
    return true;
}

bool rr95_videos_enabled(void) { return enabled; }
int rr95_videos_choice(void) { return g_dwVideoMode && any_available() ? (int)effective() + 1 : 0; }
int rr95_videos_large(int mode) { return enabled || mode == 2; }
bool rr95_videos_available(int choice) { return !choice || (choice > 0 && choice <= RR95_VIDEO_TYPES && available[choice - 1]); }

bool rr95_videos_select(int choice)
{
    if (!enabled || !store || choice < 0 || choice > RR95_VIDEO_TYPES || !rr95_videos_available(choice)) return false;
    RRSettingsKey *key = NULL;
    if (rr_settings_open_key(store, RR_SCHEMA_KEY, true, &key) != RR_OK) return false;
    uint32_t previous_mode = 2, previous_quality = quality;
    RRStatus status = rr_feature_value_get(key, "VideoMode", &previous_mode, false);
    if (status == RR_OK) status = rr_feature_value_get(key, "RR95VideoQuality", &previous_quality, false);
    if (status != RR_OK) { rr_settings_close_key(key); return false; }
    uint32_t next_quality = choice ? (uint32_t)choice - 1 : quality;
    if (status == RR_OK) status = rr_feature_value_put(key, "VideoMode", choice ? 2 : 0, false);
    if (status == RR_OK) status = rr_feature_value_put(key, "RR95VideoQuality", next_quality, false);
    if (status == RR_OK) status = rr_settings_flush(store);
    if (status != RR_OK) {
        rr_feature_value_put(key, "VideoMode", previous_mode, false);
        rr_feature_value_put(key, "RR95VideoQuality", previous_quality, false);
        shim_log("videos: could not save quality; the previous choice was kept");
    } else {
        g_dwVideoMode = choice ? 2 : 0;
        quality = next_quality;
    }
    rr_settings_close_key(key);
    return status == RR_OK;
}

static bool copy(char *path, size_t size, const char *text)
{
    int written = snprintf(path, size, "%s", text);
    return written >= 0 && (size_t)written < size;
}

bool rr95_videos_candidate(const char *requested, unsigned index, char *path, size_t size)
{
    if (!requested || !size) return false;
    const char *relative = requested;
    size_t prefix = strlen(directory);
    if (prefix && !_strnicmp(relative, directory, prefix) && (relative[prefix] == '/' || relative[prefix] == '\\'))
        relative += prefix + 1;
    bool video = !_strnicmp(relative, "video/", 6) || !_strnicmp(relative, "video\\", 6);
    const char *ext = strrchr(relative, '.');
    if (!enabled || !video || !ext || _stricmp(ext, ".avi")) return !index && copy(path, size, requested);
    uint32_t order[RR95_VIDEO_TYPES];
    unsigned types = rr95_videos_order(effective(), order), n = 0;
    size_t stem = (size_t)(ext - (relative + 6));
    for (unsigned t = 0; t < types; ++t) {
        if (order[t] == RR95_VIDEO_STANDARD) {
            if (n++ == index) return copy(path, size, requested);
            continue;
        }
        if (!available[order[t]]) continue;
        const char *folders[2] = {order[t] == RR95_VIDEO_HI_RES ? "VIDEO" : "VIDEO_UP",
                                  order[t] == RR95_VIDEO_HI_RES ? "VIDEOS" : NULL};
        for (unsigned f = 0; f < 2; ++f) {
            if (!folders[f] || n++ != index) continue;
            int written = snprintf(path, size, "%s/%s/%.*s.mp4", directory, folders[f], (int)stem, relative + 6);
            return written >= 0 && (size_t)written < size;
        }
    }
    return false;
}

static bool exists(const char *path)
{
    FILE *file = fopen(path, "rb");
    if (file) fclose(file);
    return file != NULL;
}

char *rr95_videos_asset(RR95AssetPath build, const char *folder, const char *name, const char *extension)
{
    static char nominal[MAX_PATH];
    char *found = build(folder, name, extension);
    if (found || !folder || !name || !*name || !extension) return found;
    if (!enabled && !rr95_showroom_enabled()) return NULL;
    int n = snprintf(nominal, sizeof nominal, "%s/%s%s%s", directory, folder, name, extension);
    if (n < 0 || n >= (int)sizeof nominal) return NULL;
    const char *bike = rr95_showroom_enabled() ? rr95_showroom_bike(nominal, directory) : NULL;
    char path[MAX_PATH];
    for (unsigned i = 0; bike ? rr95_showroom_candidate(nominal, bike, i, path, sizeof path)
                              : rr95_videos_candidate(nominal, i, path, sizeof path); ++i) {
        if (exists(path)) {
            shim_log("videos: %s%s has no %s file; a replacement plays", name, extension, extension);
            return nominal;
        }
    }
    return NULL;
}

bool rr95_videos_warm_path(char *path, size_t size)
{
    char nominal[MAX_PATH];
    uint32_t mode = 2;
    RRSettingsKey *key = NULL;
    if (store && rr_settings_open_key(store, RR_SCHEMA_KEY, false, &key) == RR_OK) {
        rr_feature_value_get(key, "VideoMode", &mode, false);
        rr_settings_close_key(key);
    }
    if (!enabled || !mode || effective() == RR95_VIDEO_STANDARD) return false;
    int n = snprintf(nominal, sizeof nominal, "%s/Video/Intro.AVI", directory);
    if (n < 0 || n >= (int)sizeof nominal) return false;
    for (unsigned i = 0; rr95_videos_candidate(nominal, i, path, size); ++i) {
        const char *ext = strrchr(path, '.');
        if (ext && !_stricmp(ext, ".mp4") && exists(path)) return true;
    }
    return false;
}

void rr95_videos_source(const char *path, uint32_t width, uint32_t height, RRRect *source)
{
    *source = (RRRect){0, 0, width, height};
    const char *name = path;
    for (const char *p = path; *p; ++p) if (*p == '/' || *p == '\\') name = p + 1;
    /* Hi-res LOSE5 has baked-in side bars. Remove them before aspect-fit so
     * 4:3 displays fill, and wider displays get only the renderer's own bars. */
    if (enabled && width == 1920 && height == 1080 && !_stricmp(name, "LOSE5.mp4")) {
        source->width = 1458;
        source->x = (int32_t)(width - source->width) / 2;
    }
}

bool rr95_videos_fit(uint32_t width, uint32_t height, RRRect *destination)
{
    if (!width || !height || !destination) return false;
    uint32_t w = 640, h = 480;
    if ((uint64_t)width * h > (uint64_t)height * w) h = (uint32_t)((uint64_t)height * w / width);
    else w = (uint32_t)((uint64_t)width * h / height);
    if (!w || !h) return false;
    *destination = (RRRect){(int32_t)(640 - w) / 2, (int32_t)(480 - h) / 2, w, h};
    return true;
}

int rr95_videos_destination(unsigned int device, void *rectangle)
{
    if (!rectangle) return 0;
    bool showroom = shim_mci_showroom(device);
    if (!enabled && !showroom) return 0;
    uint32_t width, height;
    RRRect fit;
    if (!shim_mci_display_aspect(device, &width, &height)) return 0;
    if (!(showroom ? rr95_showroom_fit(width, height, &fit) : rr95_videos_fit(width, height, &fit))) return 0;
    RECT *rect = rectangle;
    SetRect(rect, fit.x, fit.y, (int)fit.width, (int)fit.height);
    return 1;
}
