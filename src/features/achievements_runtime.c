#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "achievements.h"
#include "achievements_runtime.h"
#include "feature_files.h"
#include "paint.h"
#include "panel_kit.h"
#include "../app/display_strings.h"
#include "../shim/shim.h"

enum { TIMED_EVENTS = 32, CARD_WIDTH = 268, CARD_HEIGHT = 58 };

static const char *const words[6][RR_ACH_TEXT_ENTRIES] = {
    {"Achievements", "Your achievements, and whether they pop up.", "Achievements", "ACHIEVEMENT UNLOCKED", "+%d more",
     "%d of %d unlocked", "Unlocked %s", "Unlocked", "Locked", "This sitting: %d of %d", "Achievements", "On", "Quiet",
     "Off", "Pop-ups show when you unlock one.", "Tracked, with no pop-ups.", "Nothing is tracked.", "Scroll", "Change",
     "Could not save this choice."},
    {"Erfolge", "Deine Erfolge und ob sie eingeblendet werden.", "Erfolge", "ERFOLG FREIGESCHALTET", "+%d weitere",
     "%d von %d freigeschaltet", "Freigeschaltet %s", "Freigeschaltet", "Gesperrt", "Diese Runde: %d von %d", "Erfolge",
     "An", "Leise", "Aus", "Meldungen erscheinen beim Freischalten.", "Gezählt, ohne Meldungen.", "Nichts wird gezählt.",
     "Blättern", "Ändern", "Auswahl nicht gespeichert."},
    {"Succès", "Vos succès, et s'ils s'affichent.", "Succès", "SUCCÈS DÉBLOQUÉ", "+%d de plus", "%d sur %d débloqués",
     "Débloqué le %s", "Débloqué", "Verrouillé", "Cette série : %d sur %d", "Succès", "Oui", "Discret", "Non",
     "Une annonce s'affiche à chaque succès.", "Compté, sans annonce.", "Rien n'est compté.", "Défiler", "Changer",
     "Choix non enregistré."},
    {"Obiettivi", "I tuoi obiettivi e se compaiono.", "Obiettivi", "OBIETTIVO SBLOCCATO", "+%d altri",
     "%d di %d sbloccati", "Sbloccato il %s", "Sbloccato", "Bloccato", "Questa serie: %d di %d", "Obiettivi", "Sì",
     "Silenzioso", "No", "Un avviso compare a ogni obiettivo.", "Contati, senza avvisi.", "Non si conta nulla.",
     "Scorri", "Cambia", "Impossibile salvare la scelta."},
    {"Logros", "Tus logros y si aparecen avisos.", "Logros", "LOGRO DESBLOQUEADO", "+%d más", "%d de %d desbloqueados",
     "Desbloqueado el %s", "Desbloqueado", "Bloqueado", "Esta tanda: %d de %d", "Logros", "Sí", "Silencioso", "No",
     "Aparece un aviso con cada logro.", "Se cuentan, sin avisos.", "No se cuenta nada.", "Desplazar", "Cambiar",
     "No se pudo guardar la opción."},
    {"Saavutukset", "Saavutuksesi ja näytetäänkö ilmoitukset.", "Saavutukset", "SAAVUTUS AVATTU", "+%d lisää",
     "%d / %d avattu", "Avattu %s", "Avattu", "Lukittu", "Tällä kertaa: %d / %d", "Saavutukset", "Päällä", "Hiljainen",
     "Pois", "Ilmoitus näkyy, kun avaat saavutuksen.", "Lasketaan, ilman ilmoituksia.", "Mitään ei lasketa.", "Selaa",
     "Vaihda", "Valintaa ei voitu tallentaa."},
};
static const char *const months[12] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                       "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};

typedef struct Timed {
    uint32_t at_ms;
    char event[48];
    bool done;
} Timed;

static Timed timed[TIMED_EVENTS];
static int timed_count;
static void (*previous_pump)(void);
static uint64_t started;
static PanelCanvas card;
static int drawn_id = -1, drawn_more = -1, drawn_width, drawn_height;
static uint64_t generation;
static bool shown;
static RRRect last_dst;
static uint8_t last_opacity;
static char converted[RR_ACH_TEXT_ENTRIES][192];

const char *rr95_achievements_text(RRAchievementText text)
{
    if (text < 0 || text >= RR_ACH_TEXT_ENTRIES) return "";
    unsigned language = rr_display_language();
    if (language >= 6) language = 0;
    rr_display_ansi(words[language][text], converted[text], sizeof converted[text]);
    return converted[text];
}

void rr95_achievements_date(const char *stored, char *out, size_t size)
{
    if (!stored || strlen(stored) < 10) {
        snprintf(out, size, "%s", "");
        return;
    }
    int month = atoi(stored + 5), day = atoi(stored + 8);
    if (month < 1 || month > 12) {
        snprintf(out, size, "%s", "");
        return;
    }
    snprintf(out, size, "%d %s %.4s", day, months[month - 1], stored);
}

bool rr95_achievements_add_event(const char *spec)
{
    if (!spec || timed_count == TIMED_EVENTS) return false;
    const char *colon = strchr(spec, ':');
    uint32_t at = 0;
    const char *event = spec;
    if (colon && colon > spec && spec[0] >= '0' && spec[0] <= '9') {
        for (const char *c = spec; c < colon; ++c)
            if (*c < '0' || *c > '9') return false;
        at = (uint32_t)strtoul(spec, NULL, 10);
        event = colon + 1;
    }
    bool champion = !strncmp(event, "champion", 8) && atoi(event + 8 + (event[8] == ':')) >= 1 &&
                    atoi(event + 8 + (event[8] == ':')) <= RR_ACH_CHARACTERS;
    if (!champion && rr_ach_find(event) < 0) return false;
    if (snprintf(timed[timed_count].event, sizeof timed[timed_count].event, "%s", event) >=
        (int)sizeof timed[timed_count].event)
        return false;
    timed[timed_count].at_ms = at;
    timed[timed_count++].done = false;
    return true;
}

void rr95_achievements_trophy(int x, int y, int size, bool gold)
{
    uint32_t body = gold ? 0xffe8b923u : 0xff55555fu, shade = gold ? 0xffb07d12u : 0xff3c3c44u;
    double u = size / 24.0;
    int cx = x + size / 2;
    int cup_w = (int)(14 * u + 0.5), cup_h = (int)(11 * u + 0.5), top = y + (int)(2 * u + 0.5);
    int ring = rr95_at_least_one((int)(1.8 * u + 0.5)), handle = (int)(5 * u + 0.5);
    panel_stroke_rounded(cx - cup_w / 2 - handle + ring / 2, top + (int)(1.5 * u), handle + ring, (int)(7 * u + 0.5),
                         (int)(3 * u + 0.5), ring, shade, 0);
    panel_stroke_rounded(cx + cup_w / 2 - ring / 2 - ring, top + (int)(1.5 * u), handle + ring, (int)(7 * u + 0.5),
                         (int)(3 * u + 0.5), ring, shade, 0);
    panel_fill_rounded(cx - cup_w / 2, top, cup_w, cup_h, (int)(5 * u + 0.5), body);
    panel_fill_rect(cx - cup_w / 2, top, cx + cup_w / 2, top + (int)(4 * u + 0.5), body);
    int stem = rr95_at_least_one((int)(2.4 * u + 0.5));
    panel_fill_rect(cx - stem / 2, top + cup_h - 1, cx - stem / 2 + stem, top + cup_h + (int)(4 * u + 0.5), shade);
    int base_w = (int)(11 * u + 0.5), base_top = top + cup_h + (int)(4 * u + 0.5);
    panel_fill_rounded(cx - base_w / 2, base_top, base_w, rr95_at_least_one((int)(3.5 * u + 0.5)),
                       rr95_at_least_one((int)(1.5 * u)), body);
    if (gold)
        panel_fill_rounded(cx - cup_w / 2 + (int)(3 * u), top + (int)(2 * u), rr95_at_least_one((int)(2 * u)),
                           (int)(5 * u + 0.5), rr95_at_least_one((int)(1 * u)), 0x80fff3c0u);
}

void rr95_achievements_padlock(int x, int y, int size)
{
    double u = size / 24.0;
    int cx = x + size / 2, ring = rr95_at_least_one((int)(2 * u + 0.5));
    int body_w = (int)(15 * u + 0.5), body_h = (int)(11 * u + 0.5), body_y = y + (int)(10 * u + 0.5);
    int shackle_w = (int)(10 * u + 0.5);
    panel_stroke_rounded(cx - shackle_w / 2, y + (int)(3 * u + 0.5), shackle_w, (int)(12 * u + 0.5),
                         (int)(5 * u + 0.5), ring, 0xff6a6a76u, 0);
    panel_fill_rounded(cx - body_w / 2, body_y, body_w, body_h, (int)(2.5 * u + 0.5), 0xff6a6a76u);
    int hole = rr95_at_least_one((int)(2.6 * u + 0.5));
    panel_fill_rounded(cx - hole / 2, body_y + (int)(3.5 * u), hole, (int)(4.5 * u + 0.5), hole / 2, 0xff26262cu);
}

static void draw_card(int id, int more, int width, int height)
{
    panel_swap(&card);
    if (!panel_ensure_canvas(width, height)) {
        panel_swap(&card);
        return;
    }
    panel_unit = height / (double)CARD_HEIGHT;
    memset(panel_canvas, 0, (size_t)width * height * 4);
    int r = panel_u(9);
    panel_fill_rounded(0, 0, width, height, r, 0xfa0d0d11u);
    panel_stroke_rounded(0, 0, width, height, r, rr95_at_least_one(panel_u(1)), 0xff34343cu, 0);
    rr95_achievements_trophy(panel_u(11), panel_u(11), panel_u(36), true);
    int text_x = panel_u(56), right = width - panel_u(10);
    char tag[48] = "";
    if (more > 0) snprintf(tag, sizeof tag, rr95_achievements_text(RR_ACH_TEXT_MORE), more);
    int header_right = right;
    if (tag[0]) {
        int tw = panel_text_width(tag, PANEL_BOLD, panel_u(11)) + panel_u(10);
        panel_fill_rounded(right - tw, panel_u(6), tw, panel_u(15), panel_u(7), 0xff2a2a32u);
        panel_text(tag, right - tw, panel_u(6), right, panel_u(21), PANEL_BOLD, panel_u(11), 0xffd8d8e0u,
                   DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        header_right = right - tw - panel_u(6);
    }
    panel_text(rr95_achievements_text(RR_ACH_TEXT_UNLOCKED_HEADER), text_x, panel_u(6), header_right, panel_u(21),
               PANEL_BOLD, panel_u(12), PANEL_YELLOW, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    const RRAchievementDef *def = &rr_achievement_defs[id];
    panel_text(def->name, text_x, panel_u(19), right, panel_u(40), PANEL_BOLD, panel_u(19), PANEL_WHITE,
               DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    panel_text(def->line, text_x, panel_u(38), right, panel_u(54), PANEL_REGULAR, panel_u(13), PANEL_DIM,
               DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    panel_swap(&card);
}

void rr95_achievements_runtime_tick(void)
{
    if (!g_shim.renderer || !g_shim.renderer_api->toast_set || !g_shim.renderer_api->picture_rect) return;
    uint64_t now = rr95_now_ms();
    for (int i = 0; i < timed_count; ++i) {
        if (timed[i].done || now - started < timed[i].at_ms) continue;
        timed[i].done = true;
        shim_log("achievements: test event %s", timed[i].event);
        rr_ach_force(timed[i].event);
    }
    RRAchievementToast toast;
    bool visible = rr_ach_toast(now, shim_mci_clip_playing(), &toast);
    RRRect picture = {0, 0, 0, 0};
    if (visible) g_shim.renderer_api->picture_rect(g_shim.renderer, &picture);
    if (!visible || picture.width < 64 || picture.height < 48) {
        if (shown) {
            g_shim.renderer_api->toast_set(g_shim.renderer, NULL, 0, 0, 0, NULL, 0);
            shown = false;
            shim_mark_display_dirty();
        }
        return;
    }
    RRToastRect rect = rr_ach_toast_rect(picture.x, picture.y, picture.width, picture.height);
    if (rect.width < 8 || rect.height < 4) return;
    if (toast.id != drawn_id || toast.more != drawn_more || rect.width != drawn_width || rect.height != drawn_height) {
        draw_card(toast.id, toast.more, rect.width, rect.height);
        if (!card.pixels || card.width != rect.width || card.height != rect.height) return;
        drawn_id = toast.id;
        drawn_more = toast.more;
        drawn_width = rect.width;
        drawn_height = rect.height;
        ++generation;
        shim_log("achievements: showing %s at %d,%d %dx%d in a %ux%u picture", rr_achievement_defs[toast.id].id, rect.x,
                 rect.y, rect.width, rect.height, picture.width, picture.height);
    }
    RRRect dst = {rect.x + (int32_t)(toast.slide * rect.height * 0.6f), rect.y, (uint32_t)rect.width,
                  (uint32_t)rect.height};
    bool changed = !shown || memcmp(&dst, &last_dst, sizeof dst) || toast.opacity != last_opacity;
    if (!changed) return;
    if (g_shim.renderer_api->toast_set(g_shim.renderer, card.pixels, (uint32_t)rect.width, (uint32_t)rect.height,
                                       generation, &dst, toast.opacity) != RR_OK)
        return;
    shown = true;
    last_dst = dst;
    last_opacity = toast.opacity;
    shim_mark_display_dirty();
}

static void pump(void)
{
    if (previous_pump) previous_pump();
    rr95_achievements_runtime_tick();
}

void rr95_achievements_runtime_startup(void)
{
    started = rr95_now_ms();
    if (g_shim.pump_hook != pump) {
        previous_pump = g_shim.pump_hook;
        g_shim.pump_hook = pump;
    }
}
