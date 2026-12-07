#ifndef RR95_PS1_MUSIC_H
#define RR95_PS1_MUSIC_H

#include <stdbool.h>
#include <stdint.h>
#include <rr95/settings.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct RRPS1Song RRPS1Song;
bool rr95_ps1_decode_block(const uint8_t block[16], int16_t pcm[28], int32_t history[2]);
RRPS1Song *rr95_ps1_load_memory(const void *header, uint32_t header_bytes,
                              const void *body, uint32_t body_bytes,
                              const void *sequence, uint32_t sequence_bytes);
RRPS1Song *rr95_ps1_load(const char *header, const char *body, const char *sequence);
void rr95_ps1_free(RRPS1Song *song);
void rr95_ps1_rewind(RRPS1Song *song);
uint32_t rr95_ps1_loop_ticks(const RRPS1Song *song);
int rr95_ps1_loop_frames(const RRPS1Song *song);
void rr95_ps1_render(RRPS1Song *song, int16_t *stereo, int frames);

bool rr95_ps1_music_startup(RRSettings *settings, const char *exe_folder);
void rr95_ps1_music_shutdown(void);
bool rr95_ps1_music_enabled(void);
bool rr95_ps1_music_available(void);
const char *rr95_ps1_music_name(int course);
RRPS1Song *rr95_ps1_music_load(int course);

#ifdef __cplusplus
}
#endif
#endif
