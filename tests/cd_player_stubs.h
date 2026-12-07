#ifndef RR95_TEST_CD_PLAYER_STUBS_H
#define RR95_TEST_CD_PLAYER_STUBS_H

#include "../src/features/cd_player.h"
static RRCdMode cd_mode = RR95_CD_POPUP;
RRCdMode rr95_cd_player_mode(void) { return cd_mode; }
bool rr95_cd_player_select(RRCdMode value) { cd_mode = value; return true; }
static bool cd_noise, cd_remember[2] = {true, false};
bool rr95_cd_player_toggle_noise(void) { cd_noise = !cd_noise; return true; }
bool rr95_cd_player_toggle_remember(bool song) { cd_remember[song] = !cd_remember[song]; return true; }
bool rr95_cd_player_capturing(void) { return false; }
char *rr95_cd_player_text(uint32_t id)
{
    static char text[] = "CD Player";
    static const char *const modes[] = {"CD Player: Off", "CD Player: Pop-up", "CD Player: Always"};
    if (id == RR95_CD_LABEL_SPIN_NOISE) return cd_noise ? "CD Spin Noise: On" : "CD Spin Noise: Off";
    if (id == RR95_CD_LABEL_MODE) return (char *)modes[cd_mode];
    if (id == RR95_CD_LABEL_REMEMBER_SETTINGS) return cd_remember[0] ? "Remember Settings: On" : "Remember Settings: Off";
    if (id == RR95_CD_LABEL_REMEMBER_SONG) return cd_remember[1] ? "Remember Song: On" : "Remember Song: Off";
    return id >= RR95_CD_LABEL_PLAYER && id <= RR95_CD_LABEL_ALWAYS ? text : NULL;
}
static unsigned cd_help_draws;
bool rr95_cd_player_draw_help(void *window) { (void)window; ++cd_help_draws; return true; }
void rr95_cd_player_draw(void *window, void *dc, uint32_t color) { (void)window; (void)dc; (void)color; }
int __fastcall rr95_cd_player_begin_capture(struct MenuControl *control) { (void)control; return 0; }
int rr95_cd_player_message(struct MenuControl *control, unsigned message, uintptr_t key, intptr_t param)
{ (void)control; (void)message; (void)key; (void)param; return 0; }
int rr95_cd_player_key_up(uintptr_t vk) { (void)vk; return 0; }
unsigned rr95_cd_player_keys(uint8_t keys[256]) { (void)keys; return 0; }
void rr95_cd_player_poll(void) {}
void rr95_cd_player_end_race(void) {}
int rr95_cd_player_race_music(int *course) { (void)course; return 0; }

#endif
