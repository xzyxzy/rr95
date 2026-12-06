#ifndef RR95_HQ_MUSIC_H
#define RR95_HQ_MUSIC_H

#include "../audio/mp3.h"
#include <rr95/settings.h>
#include <stdbool.h>
#include <stdint.h>

bool rr95_hq_music_startup(RRSettings *settings, const char *exe_folder);
void rr95_hq_music_shutdown(void);
bool rr95_hq_music_enabled(void);
bool rr95_hq_music_available(void);
void rr95_hq_music_scan(void);
bool rr95_hq_music_select(bool enabled);
bool rr95_hq_music_present(const char *song);
RRMP3Stream *rr95_hq_music_open(const char *song);
RRMP3Stream* rr95_mp3_open_path(const char* path, uint32_t known_frames);
#endif
