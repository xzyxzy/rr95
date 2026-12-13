#ifndef RR95_MENU_FONTS_H
#define RR95_MENU_FONTS_H

#include <stdbool.h>
#include <rr95/settings.h>

/* Chooses where the portable drawing layer gets its fonts from the menu_fonts setting: the baked
 * Windows font file by default when available, otherwise the free fonts shipped in rr95data\FONTS. */
bool rr95_menu_fonts_startup(RRSettings *settings);

#endif
