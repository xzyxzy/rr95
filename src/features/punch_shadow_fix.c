#include "punch_shadow_fix.h"
#include "../settings/feature_flags.h"

#include <string.h>

void shim_log(const char *format, ...);

enum { SHADOW_INDEX = 0x56 };

static bool enabled = true;

bool rr95_punch_shadow_fix_startup(RRSettings *settings)
{
    enabled = true;
    return rr_feature_flag_load_default(settings, "RR95PunchShadowFix", true, &enabled);
}

bool rr95_punch_shadow_fix_enabled(void) { return enabled; }

bool rr95_punch_shadow_fix(unsigned char *pixels, unsigned char *width, unsigned char *height)
{
    int w, h, cw, ch, x, y, inside = 0, outside = 0;

    if (!enabled || !pixels || !width || !height) return false;
    w = *width;
    h = *height;
    if (w == 118 && h == 168) cw = 64, ch = 12;
    else if (w == 59 && h == 84) cw = 32, ch = 6;
    else {
        shim_log("punch shadow fix: frame is %dx%d, left unchanged", w, h);
        return false;
    }
    for (y = 0; y < h; ++y) {
        for (x = 0; x < w; ++x) {
            unsigned char c = pixels[y * w + x];
            if (!c) continue;
            if (c != SHADOW_INDEX) {
                shim_log("punch shadow fix: frame holds index %u, left unchanged", c);
                return false;
            }
            if (x < cw && y >= h - ch) ++inside;
            else ++outside;
        }
    }
    if (inside * 2 < cw * ch || outside * 32 > inside) {
        shim_log("punch shadow fix: %d shadow pixels in the strip and %d outside, left unchanged", inside, outside);
        return false;
    }
    for (y = 0; y < ch; ++y) memmove(pixels + y * cw, pixels + (h - ch + y) * w, (size_t)cw);
    *width = (unsigned char)cw;
    *height = (unsigned char)ch;
    shim_log("punch shadow fix: frame cropped from %dx%d to %dx%d", w, h, cw, ch);
    return true;
}
