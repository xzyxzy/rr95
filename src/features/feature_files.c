#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "feature_files.h"
#include "../shim/shim.h"

bool rr95_exe_path(char *out, size_t size, const char *relative)
{
    const char *base = g_shim.platform && g_shim.platform_api && g_shim.platform_api->executable_directory ?
                       g_shim.platform_api->executable_directory(g_shim.platform) : NULL;
    if (!base) base = "";
    size_t length = strlen(base);
    const char *separator = length && base[length - 1] != '\\' && base[length - 1] != '/' ? "\\" : "";
    int written = snprintf(out, size, "%s%s%s", base, separator, relative);
    return written >= 0 && (size_t)written < size;
}

uint64_t rr95_now_ms(void)
{
    return g_shim.platform ? g_shim.platform_api->ticks_ms(g_shim.platform) : GetTickCount64();
}

bool rr95_file_exists(const char *path)
{
    DWORD attributes = GetFileAttributesA(path);
    return attributes != INVALID_FILE_ATTRIBUTES && !(attributes & FILE_ATTRIBUTE_DIRECTORY);
}

bool rr95_load_premultiplied_png(const char *path, uint32_t **pixels, uint32_t *width, uint32_t *height)
{
    *pixels = NULL;
    *width = *height = 0;
    if (!g_shim.platform_api || !g_shim.platform_api->image_load_rgba || !rr95_file_exists(path)) return false;
    uint32_t w = 0, h = 0;
    uint8_t *rgba = NULL;
    if (g_shim.platform_api->image_load_rgba(g_shim.platform, path, &w, &h, &rgba) != RR_OK) return false;
    uint32_t *out = w && h ? malloc((size_t)w * h * 4) : NULL;
    if (out) {
        for (size_t p = 0; p < (size_t)w * h; ++p) {
            uint32_t a = rgba[p * 4 + 3];
            out[p] = a << 24 | (rgba[p * 4] * a / 255) << 16 | (rgba[p * 4 + 1] * a / 255) << 8 | rgba[p * 4 + 2] * a / 255;
        }
        *pixels = out;
        *width = w;
        *height = h;
    }
    g_shim.platform_api->image_free(rgba);
    return out != NULL;
}
