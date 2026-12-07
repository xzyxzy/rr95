#include "restroom_pictures.h"
#include "widescreen.h"
#include "../renderer/detail_art.h"
#include "../settings/feature_flags.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define EVERY_RESTROOM_PICTURE_DEFAULT true

enum { PICTURES = 6, PATH_SIZE = 520 };

static char names[PICTURES][16] = {"Postcard/RestB", "Postcard/Rest2", "Postcard/Rest3",
                                   "Postcard/Rest4", "Postcard/RestA", "Postcard/Rest6"};
static const bool shipped[PICTURES] = {true, false, false, false, true, false};
static bool enabled = EVERY_RESTROOM_PICTURE_DEFAULT;
static char folder[PATH_SIZE], path[PATH_SIZE];
static char *offered[PICTURES];
static bool originals[PICTURES], pngs[PICTURES][2];

static bool installed(const char *name, const char *extension)
{
    if (!folder[0]) return false;
    int n = snprintf(path, sizeof path, "%s%s%s", folder, name, extension);
    if (n < 0 || (size_t)n >= sizeof path) return false;
    for (char *p = path + strlen(folder); *p; ++p)
        if (*p == '/') *p = '\\';
    FILE *file = fopen(path, "rb");
    if (!file) return false;
    fclose(file);
    return true;
}

static bool png_installed(const char *name, bool wide)
{
    const char *const extensions[] = {"-wide.png", ".png"};
    int first = wide ? 0 : 1;
    for (int i = 0; i < 2; ++i) if (installed(name, extensions[first ^ i])) {
        uint32_t width, height;
        return rr_detail_art_size(path, &width, &height);
    }
    return false;
}

static int collect(void)
{
    int count = 0;
    bool art = rr95_menu_art_enabled(), wide = rr95_widescreen_enabled();
    for (int i = 0; i < PICTURES; ++i)
        if (shipped[i] || originals[i] || (art && pngs[i][wide]))
            offered[count++] = names[i];
    return count;
}

bool rr95_restroom_pictures_startup(RRSettings *settings, const char *art_folder)
{
    enabled = EVERY_RESTROOM_PICTURE_DEFAULT;
    snprintf(folder, sizeof folder, "%s", art_folder ? art_folder : "");
    for (int i = 0; i < PICTURES; ++i) {
        originals[i] = !shipped[i] && installed(names[i], ".RRI");
        pngs[i][0] = !shipped[i] && png_installed(names[i], false);
        pngs[i][1] = !shipped[i] && png_installed(names[i], true);
    }
    return rr_feature_flag_load_default(settings, "RR95EveryRestroomPicture", EVERY_RESTROOM_PICTURE_DEFAULT,
                                        &enabled);
}

bool rr95_restroom_pictures_enabled(void)
{
    return enabled;
}

int rr95_restroom_pictures_offered(void)
{
    return enabled ? collect() : 2;
}

int rr95_restroom_every(void)
{
    return enabled && collect() > 2;
}

char *rr95_restroom_postcard(void)
{
    int count = enabled ? collect() : 2;
    if (count <= 2) return rand() % 2 ? names[4] : names[0];
    return offered[rand() % count];
}

char *rr95_restroom_asset(RR95RestroomAssetPath build, const char *directory, const char *name, const char *extension)
{
    char *found = build(directory, name, extension);
    if (found || !name || !extension || _stricmp(extension, ".RRI")) return found;
    for (int i = 0; i < PICTURES; ++i) if (!shipped[i] && !_stricmp(name, names[i])) {
        if (installed(names[i], ".RRI")) return path;
        if (rr95_menu_art_enabled() && png_installed(names[i], rr95_widescreen_enabled())) {
            /* The stock right section supplies comparison pixels, not the displayed PNG. */
            found = build(directory, names[0], ".JPG");
            return found ? found : build(directory, names[0], ".RRI");
        }
        break;
    }
    return NULL;
}
