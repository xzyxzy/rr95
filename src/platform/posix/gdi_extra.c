#include "internal.h"

#include <stdio.h>
#include <string.h>

#include "../../compat/gdi_native.h"
#include "../../shim/shim_gdi.h"

/* Entry points beside the portable drawing layer. Text goes through the layer; the shim's sharp
 * text hooks replace these when linked, as its import slots do on Windows. */

RR95_WEAK BOOL WINAPI TextOutA(HDC dc, int x, int y, LPCSTR text, int length)
{
    return rr95_gdi_TextOutA(dc, x, y, text, length);
}

RR95_WEAK int WINAPI DrawTextA(HDC dc, LPCSTR text, int length, LPRECT rect, UINT format)
{
    return rr95_gdi_DrawTextA(dc, text, length, rect, format);
}

RR95_WEAK int WINAPI DrawTextExA(HDC dc, LPSTR text, int length, LPRECT rect, UINT format, LPDRAWTEXTPARAMS params)
{
    return rr95_gdi_DrawTextExA(dc, text, length, rect, format, params);
}

RR95_WEAK int WINAPI AddFontResourceA(LPCSTR path)
{
    return AddFontResourceExA(path, FR_PRIVATE, NULL);
}

RR95_WEAK BOOL WINAPI RemoveFontResourceA(LPCSTR path)
{
    return RemoveFontResourceExA(path, FR_PRIVATE, NULL);
}

int WINAPI GetTextFaceA(HDC dc, int size, LPSTR name)
{
    LOGFONTA font;
    HGDIOBJ current = GetCurrentObject(dc, OBJ_FONT);
    if (!current || GetObjectA(current, sizeof font, &font) != (int)sizeof font) return 0;
    int length = (int)strnlen(font.lfFaceName, sizeof font.lfFaceName);
    if (!name) return length + 1;
    if (size <= 0) return 0;
    int copied = length < size - 1 ? length : size - 1;
    memcpy(name, font.lfFaceName, (size_t)copied);
    name[copied] = 0;
    return copied + 1;
}

/* A device bitmap has no fixed format, so a 32-bit section stands in for every depth. */
HBITMAP WINAPI CreateBitmap(int width, int height, UINT planes, UINT bits_per_pixel, const void *bits)
{
    (void)planes;
    BITMAPINFO info;
    memset(&info, 0, sizeof info);
    info.bmiHeader.biSize = sizeof info.bmiHeader;
    info.bmiHeader.biWidth = width;
    info.bmiHeader.biHeight = -height;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    void *pixels = NULL;
    HBITMAP bitmap = CreateDIBSection(NULL, &info, DIB_RGB_COLORS, &pixels, NULL, 0);
    if (bitmap && bits && bits_per_pixel == 32 && width > 0 && height > 0) {
        memcpy(pixels, bits, (size_t)width * (size_t)height * 4);
    }
    return bitmap;
}

/* Every program linked with this layer references this, so the constructor below always runs. */
void rr95_posix_fonts_linked(void);
void rr95_posix_fonts_linked(void)
{
}

/* Windows always has its fonts installed. Here the shareable fonts beside the program stand in
 * from the start, until the game chooses its font mode. */
__attribute__((constructor)) static void default_fonts(void)
{
    char folder[MAX_PATH + 32];
    DWORD length = GetModuleFileNameA(NULL, folder, MAX_PATH);
    char *slash = length && length < MAX_PATH ? strrchr(folder, '\\') : NULL;
    if (!slash) return;
    snprintf(slash, sizeof folder - (size_t)(slash - folder), "%s", "\\rr95data\\FONTS");
    rr_gdi_font_mode(RR_GDI_FONTS_SHAREABLE, NULL, folder, NULL);
}
