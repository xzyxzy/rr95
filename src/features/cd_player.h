#ifndef RR95_CD_PLAYER_H
#define RR95_CD_PLAYER_H

#include <stdbool.h>
#include <stdint.h>
#include <rr95/pad.h>
#include <rr95/renderer.h>
#include <rr95/settings.h>
#include "../compat/cd_player_bridge.h"

typedef enum { RR95_CD_OFF, RR95_CD_POPUP, RR95_CD_ALWAYS, RR95_CD_MODES } RRCdMode;
enum {
    RR95_CD_LABEL_PLAYER = 0x6a000000, RR95_CD_HELP_PLAYER,
    RR95_CD_LABEL_BIND, RR95_CD_HELP_BIND, RR95_CD_LABEL_OFF, RR95_CD_LABEL_POPUP, RR95_CD_LABEL_ALWAYS,
    RR95_CD_LABEL_NORMAL, RR95_CD_LABEL_DISC_SHUFFLE, RR95_CD_LABEL_ALL_SHUFFLE, RR95_CD_LABEL_REPEAT,
    RR95_CD_LABEL_SPIN_NOISE, RR95_CD_HELP_SPIN_NOISE, RR95_CD_LABEL_REMEMBER_SETTINGS,
    RR95_CD_HELP_REMEMBER_SETTINGS, RR95_CD_LABEL_REMEMBER_SONG, RR95_CD_HELP_REMEMBER_SONG, RR95_CD_LABEL_MODE
};

const uint8_t* rr95_cd_font_glyph(unsigned c);
bool rr95_cd_player_startup(RRSettings *settings);
void rr95_cd_player_shutdown(void);
RRCdMode rr95_cd_player_mode(void);
bool rr95_cd_player_select(RRCdMode mode);
bool rr95_cd_player_toggle_noise(void);
bool rr95_cd_player_toggle_remember(bool song);
void rr95_cd_player_filter_pad(RRPadState *pad);
bool rr95_cd_player_capturing(void);
void rr95_cd_player_focus(bool focused);
void rr95_cd_player_pad_focus(bool focused);
void rr95_cd_player_pad(const RRPadState *pad);
void rr95_cd_player_layer(RRPresentation *presentation);
char *rr95_cd_player_text(uint32_t id);
bool rr95_cd_player_draw_help(void *window);
void rr95_cd_player_draw(void *window, void *dc, uint32_t color);
int __fastcall rr95_cd_player_begin_capture(struct MenuControl *control);

#endif
