#ifndef RR95_SOUND_MIX_H
#define RR95_SOUND_MIX_H

#include "rr95/settings.h"
#include <stdbool.h>
#include <stdint.h>

enum { RR95_MENU_MUSIC_DEFAULT = 80, RR95_PEDESTRIAN_DEFAULT = 80, RR95_VIDEO_DEFAULT = 80,
       RR95_PEDESTRIAN_CEILING = 164 };

bool rr95_sound_mix_startup(RRSettings *settings);
int rr95_menu_music_volume(void);
int rr95_pedestrian_volume(void);
int rr95_video_volume(void);
void rr95_sound_mix_set(int menu_music, int pedestrian, int video);
bool rr95_menu_music_muted(void);
bool rr95_pedestrian_muted(void);
bool rr95_video_muted(void);
void rr95_sound_mix_mute(bool menu_music, bool pedestrian, bool video);
bool rr95_sound_mix_save(void);
int rr95_menu_music_level(void);
int rr95_pedestrian_stream_volume(void);
int rr95_movie_volume(void);

#endif
