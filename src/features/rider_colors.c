#include <windows.h>
#include <stdio.h>
#include <string.h>

#include "rider_colors.h"
#include "bike_colors.h"
#include "save_slots.h"
#include "../app/display_strings.h"
#include "../app/game_folder.h"
#include "../compat/rider_colors_bridge.h"
#include "../settings/feature_flags.h"
#include "../settings/settings_schema.h"

extern uint8_t g_abRiderSkinRemap[15][256];
extern BYTE g_abLocalPlayer[32];
extern DWORD g_dwGameMode;
extern char g_szSaveFilePath[MAX_PATH];
void shim_log(const char *format, ...);

enum { BIG_GAME = 2, PLAYER_BIKE_BYTE = 4 };

static const char *const words[6][RR_RIDER_TEXT_COUNT] = {
    {"Custom Rider", "Paint your own rider and bike. Rivals keep their colors.", "Custom Rider",
     "Saved with this Big Game career", "Used in Thrash Mode and new careers", "Preset", "Copy A Rival", "Helmet",
     "Stripe", "Suit", "Bike", "On", "Off", "Outfits", "Done", "Original", "Saturn Colors",
     "Fixed (Like 3DO)", "Random", "Own", "Brightness", "None saved yet", "Outfit %d", "Save Outfit", "Save", "Delete",
     "Name This Outfit", "Type a name, then press Enter to save it.", "Move", "Select", "Turn", "Rider %d",
     "Could not save these colors.", "Delete %s?", "Show Stripe", "Auto Spin",
     "Use Custom Colors", "Your Colors", "All 8 outfits are in use. Delete one first.", "Hue", "Move Color", "Spin",
     "Leave without saving?", "Your color changes will be lost.", "Keep Editing", "Leave", "Change"},
    {"Eigener Fahrer", "Färbe deinen Fahrer und dein Motorrad. Die Gegner behalten ihre Farben.", "Eigener Fahrer",
     "Wird mit dieser Big-Game-Karriere gespeichert", "Gilt im Thrash-Modus und für neue Karrieren", "Vorlage",
     "Gegner kopieren", "Helm", "Streifen", "Anzug", "Motorrad", "Ein", "Aus", "Outfits",
     "Fertig", "Original", "Saturn-Farben", "Korrigiert (wie 3DO)", "Zufällig", "Eigen", "Helligkeit", "Noch keine",
     "Outfit %d", "Outfit speichern", "Speichern", "Löschen", "Outfit benennen",
     "Gib einen Namen ein und drücke Enter zum Speichern.",
     "Bewegen", "Wählen", "Drehen", "Fahrer %d", "Diese Farben konnten nicht gespeichert werden.", "%s löschen?",
     "Streifen zeigen", "Auto-Drehung", "Eigene Farben nutzen", "Deine Farben",
     "Alle 8 Outfits sind belegt. Lösche zuerst eins.", "Farbton", "Färben", "Rotation",
     "Ohne Speichern verlassen?", "Deine Farbänderungen gehen verloren.", "Bearbeiten", "Verlassen", "Ändern"},
    {"Pilote perso", "Peignez votre pilote et votre moto. Les rivaux gardent leurs couleurs.",
     "Pilote perso", "Enregistré avec cette carrière Big Game", "Pour le mode Thrash et les nouvelles carrières",
     "Modèle", "Copier un rival", "Casque", "Bande", "Combinaison", "Moto", "Oui", "Non", "Tenues",
     "Terminé", "D'origine", "Couleurs Saturn", "Corrigées (comme 3DO)", "Au hasard", "Propre", "Luminosité",
     "Aucune pour l'instant",
     "Tenue %d", "Enregistrer la tenue", "Enregistrer", "Supprimer", "Nommer la tenue",
     "Tapez un nom, puis appuyez sur Entrée pour l'enregistrer.",
     "Déplacer", "Valider", "Tourner", "Pilote %d", "Impossible d'enregistrer ces couleurs.", "Supprimer %s ?",
     "Afficher la bande", "Rotation auto", "Couleurs perso", "Vos couleurs",
     "Les 8 tenues sont prises. Supprimez-en une d'abord.", "Teinte", "Régler", "Rotation",
     "Quitter sans enregistrer ?", "Vos changements de couleur seront perdus.", "Continuer", "Quitter", "Changer"},
    {"Pilota personalizzato", "Colora il tuo pilota e la tua moto. Gli avversari mantengono i loro colori.",
     "Pilota personalizzato", "Salvati con questa carriera Big Game", "Usati in modalità Thrash e nelle nuove carriere",
     "Modello", "Copia un avversario", "Casco", "Striscia", "Tuta", "Moto", "Sì", "No",
     "Completi", "Fatto", "Originali", "Colori Saturn", "Corretti (come 3DO)", "Casuale", "Propri", "Luminosità",
     "Nessuno salvato", "Completo %d", "Salva completo", "Salva", "Elimina", "Dai un nome al completo",
     "Scrivi un nome, poi premi Invio per salvarlo.", "Sposta", "Seleziona", "Ruota", "Pilota %d", "Impossibile salvare questi colori.",
     "Eliminare %s?", "Mostra striscia", "Rotazione auto",
     "Usa colori personali", "I tuoi colori",
     "Gli 8 completi sono tutti usati. Eliminane uno prima.", "Tonalità", "Colora", "Giro",
     "Uscire senza salvare?", "Le modifiche ai colori andranno perse.", "Continua", "Esci", "Cambia"},
    {"Piloto personalizado", "Pinta tu piloto y tu moto. Los rivales conservan sus colores.",
     "Piloto personalizado",
     "Se guardan con esta carrera de Big Game", "Se usan en el modo Thrash y en carreras nuevas", "Plantilla",
     "Copiar a un rival", "Casco", "Franja", "Mono", "Moto", "Sí", "No", "Equipaciones",
     "Hecho", "Originales", "Colores de Saturn", "Corregidos (como 3DO)", "Aleatorio", "Propios", "Brillo",
     "Ninguna guardada",
     "Equipación %d", "Guardar equipación", "Guardar", "Borrar", "Nombra la equipación",
     "Escribe un nombre y pulsa Intro para guardarla.",
     "Mover", "Elegir", "Girar", "Piloto %d", "No se pudieron guardar estos colores.", "¿Borrar %s?",
     "Mostrar franja", "Giro automático", "Usar colores propios", "Tus colores",
     "Las 8 equipaciones están ocupadas. Borra una primero.", "Tono", "Mover color", "Giro",
     "¿Salir sin guardar?", "Se perderán los cambios de color.", "Seguir", "Salir", "Cambiar"},
    {"Oma kuski", "Maalaa oma kuljettajasi ja pyöräsi. Kilpailijat pitävät värinsä.", "Oma kuski",
     "Tallennetaan tämän Big Game -uran mukana", "Käytössä Thrash-tilassa ja uusissa urissa", "Esivalinta",
     "Kopioi kilpailija", "Kypärä", "Raita", "Ajoasu", "Pyörä", "Päällä", "Pois", "Asut",
     "Valmis", "Alkuperäiset", "Saturnin värit", "Korjatut (kuin 3DO)", "Satunnainen", "Omat", "Kirkkaus", "Ei vielä yhtään",
     "Asu %d", "Tallenna asu", "Tallenna", "Poista", "Nimeä asu",
     "Kirjoita nimi ja tallenna painamalla Enter.", "Siirry", "Valitse",
     "Käännä", "Kuljettaja %d", "Värejä ei voitu tallentaa.", "Poistetaanko %s?", "Näytä raita",
     "Autopyöritys", "Omat värit käytössä", "Omat värit",
     "Kaikki 8 asua ovat käytössä. Poista ensin yksi.", "Sävy", "Väritä", "Pyöritys",
     "Poistutaanko tallentamatta?", "Värimuutokset menetetään.", "Jatka", "Poistu", "Vaihda"}
};

static struct {
    RRSettings *settings;
    bool enabled, ready, auto_spin, saving_from_career;
    char data_root[MAX_PATH];
    RRLiveryContext context;
    RRSkinRows pc, fixed, saturn;
    RRLivery active;
    struct {
        bool valid;
        char path[MAX_PATH];
        RRLivery livery;
    } career;
    int applied_row;
    bool true_row;
    uint8_t saved_row[256];
    uint32_t true_colors[256];
    char converted[RR_RIDER_TEXT_COUNT][256];
} rider = {.applied_row = -1};

static void slot_name(int slot, char *out, size_t capacity)
{
    snprintf(out, capacity, "RR95Livery%d", slot + 1);
}

static bool read_text(const char *name, char *out, size_t capacity)
{
    RRSettingsKey *key = NULL;
    if (!rider.settings || rr_settings_open_key(rider.settings, RR_SCHEMA_KEY, false, &key) != RR_OK) return false;
    RRSettingType type;
    size_t size = capacity;
    RRStatus status = rr_settings_get(key, name, &type, out, &size);
    rr_settings_close_key(key);
    if (status != RR_OK || type != RR_SETTING_STRING || !size || out[size - 1]) return false;
    return true;
}

static bool write_text(const char *name, const char *text)
{
    RRSettingsKey *key = NULL;
    if (!rider.settings || rr_settings_open_key(rider.settings, RR_SCHEMA_KEY, true, &key) != RR_OK) return false;
    RRStatus status = text ? rr_settings_set(key, name, RR_SETTING_STRING, text, strlen(text) + 1)
                           : rr_settings_delete_value(key, name);
    if (status == RR_ERROR_NOT_FOUND && !text) status = RR_OK;
    rr_settings_close_key(key);
    return status == RR_OK && rr_settings_flush(rider.settings) == RR_OK;
}

static bool load_palette(const char *data_directory, uint8_t palette[1024])
{
    char path[MAX_PATH * 2];
    if (!data_directory || !*data_directory) return false;
    snprintf(path, sizeof path, "%s\\DATA\\PALETTE.RAW", data_directory);
    FILE *file = fopen(path, "rb");
    if (!file) return false;
    size_t read = fread(palette, 1, 1024, file);
    fclose(file);
    return read == 1024;
}

bool rr95_rider_colors_startup(RRSettings *settings, const char *data_directory)
{
    rider.settings = settings;
    rider.ready = false;
    rider.career.valid = false;
    rider.applied_row = -1;
    rr95_livery_original(&rider.active);
    if (!settings) return false;
    if (!rr_feature_flag_load_default(settings, "RR95RiderColors", true, &rider.enabled)) return false;
    if (!rider.enabled) return true;
    if (!rr_feature_flag_load_default(settings, "RR95RiderColorsAutoSpin", true, &rider.auto_spin)) return false;
    uint8_t palette[1024];
    if (!rr95_bike_colors_rows(RR_BIKE_COLORS_ORIGINAL, rider.pc) ||
        !rr95_bike_colors_rows(RR_BIKE_COLORS_FIXED, rider.fixed) ||
        !rr95_bike_colors_rows(RR_BIKE_COLORS_SATURN, rider.saturn)) {
        shim_log("rider colors: the paint tables are not the retail ones, so the picker is hidden");
        return true;
    }
    if (!rr95_absolute_path(data_directory, rider.data_root, sizeof rider.data_root) || !load_palette(rider.data_root, palette)) {
        shim_log("rider colors: DATA\\PALETTE.RAW could not be read, so the picker is hidden");
        return true;
    }
    rider.ready = rr95_livery_context_init(&rider.context, &rider.pc, &rider.fixed, &rider.saturn, palette);
    char text[RR_LIVERY_TEXT];
    rider.active.off = true;
    if (read_text("RR95RiderLivery", text, sizeof text) && !rr95_livery_parse(text, &rider.active)) {
        shim_log("rider colors: unreadable rider_livery, using the original colors");
        rr95_livery_original(&rider.active);
        rider.active.off = true;
    }
    rider.active.name[0] = 0;
    return true;
}

bool rr95_rider_colors_available(void) { return rider.enabled && rider.ready; }
bool rr95_rider_colors_auto_spin(void) { return rider.auto_spin; }

bool rr95_rider_colors_set_auto_spin(bool on)
{
    if (!rr_feature_flag_save(rider.settings, "RR95RiderColorsAutoSpin", on)) return false;
    rider.auto_spin = on;
    return true;
}
int rr95_rider_colors_spin_frame(int angle, bool *mirror)
{
    static const int frames[RR95_SPIN_STEPS + 1] = {3, 7, 13, 18};
    if (angle < -RR95_SPIN_STEPS) angle = -RR95_SPIN_STEPS;
    if (angle > RR95_SPIN_STEPS) angle = RR95_SPIN_STEPS;
    if (mirror) *mirror = angle < 0;
    return frames[angle < 0 ? -angle : angle];
}

int rr95_rider_colors_spin_delay(int angle)
{
    int reach = angle < 0 ? -angle : angle;
    if (reach >= RR95_SPIN_STEPS) return RR95_SPIN_HOLD_MS;
    return reach == RR95_SPIN_STEPS - 1 ? RR95_SPIN_EASE_MS : RR95_SPIN_STEP_MS;
}

const RRLiveryContext *rr95_rider_colors_context(void) { return &rider.context; }

const char *rr95_rider_colors_text(RRRiderColorsText text)
{
    if (text < 0 || text >= RR_RIDER_TEXT_COUNT) return "";
    unsigned language = rr_display_language();
    if (language >= 6) language = 0;
    rr_display_ansi(words[language][text], rider.converted[text], sizeof rider.converted[text]);
    return rider.converted[text];
}

static bool same_path(const char *a, const char *b)
{
    return a && b && *a && *b && !_stricmp(a, b);
}

bool rr95_rider_colors_for_career(void)
{
    return g_dwGameMode == BIG_GAME && rider.career.valid && same_path(rider.career.path, g_szSaveFilePath);
}

void rr95_rider_colors_current(RRLivery *out)
{
    *out = rr95_rider_colors_for_career() ? rider.career.livery : rider.active;
}

static bool write_sidecar(const char *save, const RRLivery *livery)
{
    char path[MAX_PATH];
    if (!rr95_save_livery_path(save, path, sizeof path)) return false;
    if (rr95_livery_is_original(livery) && rr95_livery_same(livery, &rider.active) &&
        livery->off == rider.active.off && GetFileAttributesA(path) == INVALID_FILE_ATTRIBUTES) return true;
    if (rr95_path_inside(path, rider.data_root)) return false;
    return rr95_livery_write_file(path, livery);
}

bool rr95_rider_colors_choose(const RRLivery *livery)
{
    RRLivery chosen = *livery;
    chosen.name[0] = 0;
    if (rr95_rider_colors_for_career()) {
        if (GetFileAttributesA(rider.career.path) != INVALID_FILE_ATTRIBUTES && !write_sidecar(rider.career.path,
                                                                                               &chosen)) {
            shim_log("rider colors: could not write the colors beside %s", rider.career.path);
            return false;
        }
        rider.career.livery = chosen;
        return true;
    }
    char text[RR_LIVERY_TEXT];
    rr95_livery_format(&chosen, false, text, sizeof text);
    if (!write_text("RR95RiderLivery", text)) {
        shim_log("rider colors: could not save rider_livery");
        return false;
    }
    rider.active = chosen;
    shim_log("rider colors: %s", text);
    return true;
}

int rr95_rider_colors_preview_row(void)
{
    int bike = g_abLocalPlayer[PLAYER_BIKE_BYTE];
    return bike < RR_LIVERY_ROWS ? bike : 0;
}

void rr95_rider_colors_preview(const RRLivery *livery, uint8_t out[256])
{
    RRLivery stock;
    rr95_livery_original(&stock);
    rr95_livery_build(&rider.context, livery->off ? &stock : livery, (const RRSkinRows *)g_abRiderSkinRemap,
                      rr95_rider_colors_preview_row(), out);
}

const char *rr95_rider_colors_row_text(void)
{
    static char text[600];
    RRLivery livery;
    rr95_rider_colors_current(&livery);
    char name[256];
    snprintf(name, sizeof name, "%s", rr95_rider_colors_text(RR_RIDER_ROW));
    snprintf(text, sizeof text, "%s: %s", name, rr95_rider_colors_text(livery.off ? RR_RIDER_OFF : RR_RIDER_ON));
    return text;
}

bool rr95_rider_colors_slot(int slot, RRLivery *out)
{
    char name[32], text[RR_LIVERY_TEXT];
    if (slot < 0 || slot >= RR95_LIVERY_SLOTS) return false;
    slot_name(slot, name, sizeof name);
    if (!read_text(name, text, sizeof text) || !text[strspn(text, " \t\r\n")]) return false;
    RRLivery livery;
    if (!rr95_livery_parse(text, &livery)) return false;
    if (!livery.name[0]) snprintf(livery.name, sizeof livery.name, rr95_rider_colors_text(RR_RIDER_OUTFIT_N), slot + 1);
    *out = livery;
    return true;
}

bool rr95_rider_colors_store_slot(int slot, const RRLivery *livery)
{
    char name[32], text[RR_LIVERY_TEXT];
    if (slot < 0 || slot >= RR95_LIVERY_SLOTS) return false;
    slot_name(slot, name, sizeof name);
    RRLivery named = *livery;
    rr95_livery_clean_name(named.name);
    if (!named.name[0]) snprintf(named.name, sizeof named.name, rr95_rider_colors_text(RR_RIDER_OUTFIT_N), slot + 1);
    rr95_livery_format(&named, true, text, sizeof text);
    return write_text(name, text);
}

bool rr95_rider_colors_clear_slot(int slot)
{
    char name[32];
    if (slot < 0 || slot >= RR95_LIVERY_SLOTS) return false;
    slot_name(slot, name, sizeof name);
    return write_text(name, NULL);
}

bool rr95_rider_colors_apply_row(int row)
{
    rr95_rider_colors_restore_row();
    if (!rr95_rider_colors_available() || row < 0 || row >= RR_LIVERY_ROWS) return false;
    RRLivery livery;
    rr95_rider_colors_current(&livery);
    if (!rr95_livery_in_use(&livery)) return false;
    uint8_t built[256];
    rr95_livery_build(&rider.context, &livery, (const RRSkinRows *)g_abRiderSkinRemap, row, built);
    memcpy(rider.saved_row, g_abRiderSkinRemap[row], 256);
    memcpy(g_abRiderSkinRemap[row], built, 256);
    rider.applied_row = row;
    rider.true_row = rr95_livery_true_colors(&rider.context, &livery, rider.true_colors);
    return true;
}

int rr95_rider_colors_true_row(const uint32_t **colors)
{
    if (rider.applied_row < 0 || !rider.true_row) return -1;
    if (colors) *colors = rider.true_colors;
    return rider.applied_row;
}

void rr95_rider_colors_restore_row(void)
{
    if (rider.applied_row < 0) return;
    memcpy(g_abRiderSkinRemap[rider.applied_row], rider.saved_row, 256);
    rider.applied_row = -1;
    rider.true_row = false;
}

/* The file dialog replaces the current save path before SaveGameData writes it. */
void rr95_rider_colors_save_as(bool from_career, void (*save_game)(void))
{
    rider.saving_from_career = from_career;
    save_game();
    rider.saving_from_career = false;
}

void rr95_rider_colors_saved(const char *path)
{
    if (!rr95_rider_colors_available() || !path || !*path) return;
    RRLivery livery;
    if (rider.saving_from_career) livery = rider.career.livery;
    else rr95_rider_colors_current(&livery);
    rider.career.valid = true;
    rider.career.livery = livery;
    snprintf(rider.career.path, sizeof rider.career.path, "%s", path);
    if (!write_sidecar(path, &livery)) shim_log("rider colors: could not write the colors beside %s", path);
}

void rr95_rider_colors_loaded(const char *path)
{
    if (!rr95_rider_colors_available() || !path || !*path) return;
    char sidecar[MAX_PATH];
    rider.career.valid = true;
    snprintf(rider.career.path, sizeof rider.career.path, "%s", path);
    if (rr95_save_livery_path(path, sidecar, sizeof sidecar) && rr95_livery_read_file(sidecar, &rider.career.livery)) {
        rider.career.livery.name[0] = 0;
        shim_log("rider colors: this career's colors came from %s", sidecar);
    } else {
        rider.career.livery = rider.active;
    }
}
