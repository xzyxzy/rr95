#ifndef RR95_RACE_MUSIC_BRIDGE_H
#define RR95_RACE_MUSIC_BRIDGE_H

#ifdef __cplusplus
extern "C" {
#endif
/* Nonzero means a port-owned soundtrack handled this race. Zero leaves PC MIDI alone. */
int rr95_race_music_start(int course);
int rr95_race_music_pause(void);
int rr95_race_music_resume(void);
void rr95_race_music_stop(void);
void rr95_race_music_fade(void);
#ifdef __cplusplus
}
#endif
#endif
