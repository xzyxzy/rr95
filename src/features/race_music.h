#ifndef RR95_RACE_MUSIC_H
#define RR95_RACE_MUSIC_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <rr95/settings.h>

#ifdef __cplusplus
extern "C" {
#endif

enum { RR95_BAND_SONG_COUNT = 14, RR95_COURSE_SONG_COUNT = 5 };
enum {
    RR_RACE_MUSIC_PC_MIDI, RR_RACE_MUSIC_3DO, RR_RACE_MUSIC_BAND, RR_RACE_MUSIC_PS1,RR_RACE_MUSIC_CUSTOM,
    RR_RACE_MUSIC_COUNT
};

typedef struct RR3DOSong RR3DOSong;
RR3DOSong *rr95_3do_load_memory(const void *bank, uint32_t bank_bytes, const void *sequence, uint32_t sequence_bytes);
RR3DOSong *rr95_3do_load(const char *bank, const char *sequence);
void rr95_3do_free(RR3DOSong *song);
void rr95_3do_rewind(RR3DOSong *song);
int rr95_3do_loop_frames(const RR3DOSong *song);
void rr95_3do_render(RR3DOSong *song, int16_t *stereo, int frames);

bool rr95_race_music_startup(RRSettings *settings, const char *exe_folder);
void rr95_race_music_shutdown(void);
bool rr95_race_music_enabled(void);
bool rr95_race_music_available(void);
int rr95_race_music_choice(void);
bool rr95_race_music_select(int choice);
void rr95_race_music_game_folder(const char *folder);
bool rr95_band_songs_available(void);
int rr95_band_song_pick(int avoid, const bool *present, int count, uint32_t *seed);
typedef enum { RR_MUSIC_FAILED, RR_MUSIC_ACCEPTED, RR_MUSIC_LOADING } RRMusicPlay;
bool rr95_race_disc_available(int source);
bool rr95_race_music_remember_playing(void);
/* The next race start only: play this disc's song from position_ms when that disc is selected.
 * On PC MIDI the game plays the song, so the start leaves it for rr95_race_music_midi_pick_up. */
void rr95_race_music_pick_up(int source, int song, uint32_t position_ms);
bool rr95_race_music_midi_pick_up(int *song, uint32_t *position_ms);
/* Borrow stereo S16 PCM at the race mixer rate until cancel or the last frame.
 * The recording starts after delay_ms; music_ms is relative to its first sample. */
enum { RR_RACE_AUDIO_RATE = 44100 };
bool rr95_race_music_lead_in(const int16_t *pcm, uint32_t frames, unsigned delay_ms, unsigned music_ms);
int rr95_race_music_lead_ms(void); /* Includes the initial delay; -1 when inactive. */
void rr95_race_music_cancel_lead(void);
/* An entry can pick the first song for the caller. Poll only while loading;
 * native MIDI is stopped on the race thread once playable PCM is available. */
RRMusicPlay rr95_race_music_play(int source, int *song, void (*stop_midi)(void));
RRMusicPlay rr95_band_finish_entry(void (*stop_midi)(void));
void rr95_band_cancel_entry(void);
void rr95_race_music_note_midi(int song);
int rr95_race_music_course(void);
typedef enum { RR_MUSIC_NORMAL, RR_MUSIC_SHUFFLE_DISC, RR_MUSIC_SHUFFLE_ALL } RRMusicOrder;
typedef struct RRMusicClock { uint32_t elapsed_ms; bool ended; } RRMusicClock;
void rr95_race_music_order(RRMusicOrder order, bool repeat);
bool rr95_race_music_now(int *source, int *song, uint32_t *serial, RRMusicClock *clock);
const char *rr95_band_song_file(int index);
static inline bool rr95_music_is_band(int s) { return s == RR_RACE_MUSIC_BAND || s == RR_RACE_MUSIC_CUSTOM; }
int rr95_band_songs_present(int source, bool* present, int count);
bool rr95_custom_songs_available(void);
bool rr95_custom_song_title(int index, char* title, size_t size);
uint32_t rr95_band_song_length_ms(void);

#ifdef __cplusplus
}
#endif
#endif
