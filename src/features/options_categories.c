#include "options_categories.h"
#include "../app/display_strings.h"

enum { TEXT_COUNT = RR95_OPTIONS_VIDEO_CHOICES_HELP - RR95_OPTIONS_DISPLAY + 1 };
static char converted[TEXT_COUNT][160];
static const char *const translations[6][TEXT_COUNT] = {
    {"Display", "Audio", "Gameplay", "Videos",
     "Change resolution, window and picture settings.", "Change music and sound settings.",
     "Change the race field, bike colors and bike shadows.", "Choose video quality and whether to skip the intro and credits.",
     "Widescreen", "Menu Art", "High-Res Font", "Done", "HQ Music", "HQ Effects",
     "Choose video quality. Missing versions are disabled."},
    {"Anzeige", "Audio", "Spiel", "Videos",
     "Auflösung, Fenster und Bild einstellen.", "Musik und Sound einstellen.",
     "Fahrerfeld, Motorradfarben und Motorradschatten einstellen.", "Videoqualität wählen und Intro und Abspann überspringen.",
     "Breitbild", "Menügrafik", "Hochauflösende Schrift", "Fertig", "HQ-Musik", "HQ-Soundeffekte",
     "Videoqualität wählen. Fehlende Versionen sind deaktiviert."},
    {"Affichage", "Audio", "Jeu", "Vidéos",
     "Modifier la résolution, la fenêtre et l'image.", "Modifier la musique et le son.",
     "Modifier le peloton, les couleurs et les ombres des motos.", "Choisir la qualité vidéo et passer l'intro et le générique.",
     "Écran large", "Images des menus", "Police haute résolution", "Terminer", "Musique HQ", "Effets HQ",
     "Choisir la qualité vidéo. Les versions absentes sont désactivées."},
    {"Schermo", "Audio", "Gioco", "Video",
     "Modifica risoluzione, finestra e immagine.", "Modifica musica e suoni.",
     "Modifica il gruppo in gara, i colori e le ombre delle moto.", "Scegli la qualità video e se saltare intro e titoli.",
     "Schermo largo", "Immagini dei menu", "Caratteri ad alta risoluzione", "Fine", "Musica HQ", "Effetti HQ",
     "Scegli la qualità video. Le versioni assenti sono disattivate."},
    {"Pantalla", "Audio", "Juego", "Vídeos",
     "Cambia la resolución, la ventana y la imagen.", "Cambia la música y el sonido.",
     "Cambia el pelotón, los colores y las sombras de las motos.", "Elige la calidad de vídeo y si omitir la intro y los créditos.",
     "Pantalla ancha", "Imágenes de menús", "Fuente de alta resolución", "Listo", "Música HQ", "Efectos HQ",
     "Elige la calidad de vídeo. Las versiones ausentes están desactivadas."},
    {"Näyttö", "Ääni", "Peli", "Videot",
     "Muuta tarkkuutta, ikkunaa ja kuvaa.", "Muuta musiikkia ja ääniä.",
     "Muuta kilpailijoita sekä pyörien värejä ja varjoja.", "Valitse videolaatu ja ohita halutessasi alku ja lopputekstit.",
     "Laajakuva", "Valikkokuvat", "Tarkka fontti", "Valmis", "HQ-musiikki", "HQ-äänitehosteet",
     "Valitse videolaatu. Puuttuvat versiot eivät ole käytössä."}
};

char *rr95_options_categories_text(uint32_t id)
{
    if (id < RR95_OPTIONS_DISPLAY || id > RR95_OPTIONS_VIDEO_CHOICES_HELP) return NULL;
    unsigned index = id - RR95_OPTIONS_DISPLAY;
    rr_display_ansi(translations[rr_display_language()][index], converted[index], sizeof converted[index]);
    return converted[index];
}
