#include "vsync.h"
#include "../app/display_strings.h"
#include "../settings/feature_flags.h"
#include "../shim/shim.h"

static const char *const words[6][2] = {
    {"Vsync: %s", "Wait for the monitor before each frame, so the picture never tears."},
    {"VSync: %s", "Vor jedem Bild auf den Monitor warten, damit das Bild nie zerreißt."},
    {"Synchro verticale : %s", "Attend l'écran avant chaque image, pour que l'image ne se déchire jamais."},
    {"VSync: %s", "Attende il monitor prima di ogni fotogramma, così l'immagine non si strappa mai."},
    {"VSync: %s", "Espera al monitor antes de cada fotograma para que la imagen nunca se rasgue."},
    {"Pystytahdistus: %s", "Odottaa näyttöä ennen jokaista kuvaa, jotta kuva ei koskaan repeile."}
};
static RRSettings *store;
static char converted[2][256];

static void apply(void)
{
    if (!g_shim.renderer || !g_shim.renderer_api || !g_shim.renderer_api->set_vsync) return;
    if (g_shim.renderer_api->set_vsync(g_shim.renderer, g_shim.vsync) == RR_OK)
        shim_log("vsync %s", g_shim.vsync ? "on" : "off");
    else shim_log("vsync could not be set: %s", g_shim.renderer_api->last_error(g_shim.renderer));
}

bool rr95_vsync_startup(RRSettings *settings)
{
    store = settings;
    g_shim.vsync = true;
    return rr_feature_flag_load_default(settings, "RR95Vsync", true, &g_shim.vsync);
}

bool rr95_vsync_enabled(void) { return g_shim.vsync; }

bool rr95_vsync_select(bool enabled)
{
    if (!store || !rr_feature_flag_save(store, "RR95Vsync", enabled)) return false;
    g_shim.vsync = enabled;
    apply();
    return true;
}

void rr95_vsync_apply(void) { apply(); }

char *rr95_vsync_text(RRVsyncText text)
{
    unsigned language = rr_display_language();
    if (language >= 6) language = 0;
    if (text != RR_VSYNC_LABEL && text != RR_VSYNC_HELP) return converted[0];
    rr_display_ansi(words[language][text], converted[text], sizeof converted[text]);
    return converted[text];
}
