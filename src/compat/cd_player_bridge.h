#ifndef RR95_CD_PLAYER_BRIDGE_H
#define RR95_CD_PLAYER_BRIDGE_H

#include <stdint.h>

struct MenuControl;
void rr95_cd_player_poll(void);
void rr95_cd_player_end_race(void);
/* Starts the race music, resuming the saved song when Remember Song is on. May change the PC MIDI song. */
int rr95_cd_player_race_music(int *course);
unsigned rr95_cd_player_keys(uint8_t keys[256]);
int rr95_cd_player_key_up(uintptr_t vk);
int rr95_cd_player_message(struct MenuControl *control, unsigned message, uintptr_t key, intptr_t param);

#endif
