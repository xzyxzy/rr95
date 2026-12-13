#include <windows.h>

#include "menu_fonts.h"
#include "feature_files.h"
#include "../compat/gdi_native.h"
#include "../settings/feature_flags.h"
#include "../settings/settings_schema.h"
#include "../shim/shim.h"

enum { MENU_FONTS_SHAREABLE, MENU_FONTS_WINDOWS, MENU_FONTS_CHOICES };

static void log_line(const char *message) { shim_log("%s", message); }

bool rr95_menu_fonts_startup(RRSettings *settings)
{
    uint32_t choice = MENU_FONTS_WINDOWS;
    RRSettingsKey *key = NULL;
    bool ok = settings && rr_settings_open_key(settings, RR_SCHEMA_KEY, true, &key) == RR_OK;
    if (ok) {
        RRStatus found = rr_feature_choice_get(key, "RR95MenuFonts", MENU_FONTS_CHOICES, &choice);
        if (found == RR_ERROR_NOT_FOUND) ok = rr_feature_value_put(key, "RR95MenuFonts", choice, false) == RR_OK;
        rr_settings_close_key(key);
        if (ok) ok = rr_settings_flush(settings) == RR_OK;
    }
    char baked[MAX_PATH], folder[MAX_PATH], missing[MAX_PATH];
    rr95_exe_path(baked, sizeof baked, "rr95data\\FONTS\\windows-fonts.bin");
    rr95_exe_path(folder, sizeof folder, "rr95data\\FONTS");
    rr95_exe_path(missing, sizeof missing, "rr95data\\FONTS\\windows-fonts-missing.txt");
    rr_gdi_set_log(log_line);
    RRGdiFontMode mode = rr_gdi_font_mode(choice == MENU_FONTS_WINDOWS ? RR_GDI_FONTS_WINDOWS : RR_GDI_FONTS_SHAREABLE,
                                          baked, folder, choice == MENU_FONTS_WINDOWS ? missing : NULL);
    shim_log("menu fonts: %s", mode == RR_GDI_FONTS_WINDOWS ? "windows (baked)" : "shareable");
    return ok;
}
