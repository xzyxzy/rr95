#include "cd_player.h"
#include "cd_player_logic.h"
#include "course_map.h"
#include "fast_midi_changes.h"
#include "race_music.h"
#include "ps1_music.h"
#include "ps1_controls.h"
#include "gamepad_glyphs.h"
#include "sharp_text.h"
#include "feature_files.h"
#include "../settings/feature_flags.h"
#include "../settings/settings_schema.h"
#include "../shim/shim.h"
#include "../shim/input_source.h"
#include "../shim/pad_map.h"
#include "../app/display_strings.h"
#include "../compat/display_menu_bridge.h"
#include "../compat/race_state.h"
#include "../compat/race_music_bridge.h"
#include "../compat/widescreen_bridge.h"
#include "MIDIASSET.H"
#include "ASSETFILE.H"
#include "INPUT.H"
#include "MENUINPUT.H"
#include "RACEINPUT.H"
#include "UIRENDER.H"

#include <SDL3/SDL.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { IDLE, CAPTURE, DRAIN, RELEASE_MS = 100, TIMEOUT_MS = 10000, GLYPH_HEIGHT = 24 };
enum { GAS_SLOT, BRAKE_SLOT, LEFT_SLOT, LEAN_LEFT_SLOT, DISMOUNT_SLOT = 8, RIGHT_SLOT, LEAN_RIGHT_SLOT };
enum { ART_W = 640, ART_H = 600, ART_CX = 320, ART_CY = 292, ART_DISC_R = 250, ART_HINGE = 14, DISC_ART = 512,
       LCD_X = 54, LCD_Y = 277, LCD_W = 4 * RR_CD_LCD_COLS, LCD_H = 4 * RR_CD_LCD_ROWS,
       SPIN_PHASES = 1440, SHUTTER_MS = 4, LID_STEPS = 64, DISC_BORDER = 2 };
/* At 640x480 the face is 160x150 and each LCD dot is one output pixel. */
#define PLAYER_HEIGHT (150.0f / 480.0f)
#define LIFT 1.25f

extern DWORD g_dwRaceLoopActive, g_aMixerRows[7][6];
extern BYTE g_bGamePaused, g_bDemoMode, g_bRaceOver, g_bHiRes, g_bInset;
extern int g_dwInsetX, g_dwInsetY, g_dwScreenWidth, g_dwScreenHeight;
extern signed char g_bMiniDash;
DWORD GetMidiOutputVolume(void);
extern HFONT g_pFontItemBold, g_pFontSmallArial;
extern int g_nDialogExtent;
void __fastcall InvalidateWindowArea(HWND window, LPDIRECTDRAWSURFACE source, const RECT *rect);
void __fastcall SetScreenDirty(BYTE flags);

static const int order[RR95_CD_DISCS] = {RR_RACE_MUSIC_PC_MIDI, RR_RACE_MUSIC_3DO, RR_RACE_MUSIC_PS1, RR_RACE_MUSIC_BAND, RR_RACE_MUSIC_CUSTOM};
static const char *const disc_files[RR95_CD_DISCS] = {"DISCS/PC", "DISCS/3DO", "DISCS/BAND", "DISCS/PS1", "DISCS/CUSTOM"};
static const char *const disc_names[RR95_CD_DISCS] = {"PC CD-ROM", "3DO", "A&M Soundtrack", "PlayStation", "Custom Music"};
static const char *const course_words[] = {"The City", "Sierra Nevada", "The Peninsula", "Napa Valley",
                                           "Pacific Highway", "Klown"};
static const char *const band_titles[RR95_BAND_SONG_COUNT] = {
    "Trip", "Simple Passing", "Dinosaur Vacume", "Pansy", "Jessie", "The Bridge", "Rusty Cage", "Outshined",
    "Kickstand", "Superunknown", "Last Train To Satansville", "Duel", "Teethgrinder", "Auto Surgery"
};
static const char *const band_artists[] = {"Hammerbox", "Monster Magnet", "Paw", "Soundgarden", "Swervedriver", "Therapy?"};
static const uint8_t band_group[RR95_BAND_SONG_COUNT] = {0, 0, 1, 2, 2, 2, 3, 3, 3, 3, 4, 4, 5, 5};

typedef struct Picture {
    uint32_t *pixels;
    int width, height;
} Picture;

static RRSettings *store;
static bool started, focused = true, pad_focused = true, pad_hold_shown, in_race, art_loaded, neutral_seen;
static RRCdMode mode = RR95_CD_POPUP;
static RRCdChord key_chord, pad_chord;
static RRCdMemory memory = {.settings = true, .disc = -1};
static unsigned pad_commands;
static uint32_t pad_id, shuffle_seed, midi_laps, elapsed_ms, old_elapsed_ms;
static uint64_t track_since;
static RRMusicOrder shuffle;
static bool repeat;
static int source = -1, song = -1, old_song = -1, phase = IDLE;
static int pending_disc = -1, pending_song;
static bool pending_select, spin_noise, noise_tried;
static int16_t *noise_pcm;
static uint32_t noise_frames;
/* Keep the selected track separate from the last audible track during the lead-in. */
static int search_disc = -1, search_song;
static bool search_select;
typedef struct { int disc, index; } CdTrack;
static CdTrack history[32];
static int history_size;
static bool going_back;
static uint32_t seen_serial;
static RRCdAnim anim;
static uint64_t capture_started, neutral_since;
static RRPadState current_pad, ignored_pad;
static BYTE ignored_keys[256], chord_keyups[256];
static char text_buffer[256];
static Picture base_art, lid_art, disc_art[RR95_CD_DISCS];
static Picture base_small, lid_small, disc_small[RR95_CD_DISCS];
static int scaled_height;
static uint32_t *canvas;
static int canvas_w, canvas_h, canvas_cap;
static uint64_t canvas_generation;
static RRRect canvas_dirty;
typedef struct Bounds { int x0, y0, x1, y1; } Bounds;
static Bounds disc_window;
static Picture lcd_glass, plain_disc;
static int lcd_x, lcd_y;
static RRRect race_rect;
static uint32_t rect_output_w, rect_output_h;
static int rect_screen_w, rect_screen_h;
static bool rect_ready, drawn_valid;
static bool panel_valid;

typedef struct LcdState {
    int disc, index;
    unsigned seconds, scroll_tick;
    int shuffle, repeat, blank;
} LcdState;
typedef struct Drawn {
    int player_h, width, height, disc, phase, exposure, lid, dx, dy, alpha, shift;
    LcdState lcd;
} Drawn;
static Drawn drawn;

static uint64_t now_ms(void)
{
    return g_shim.platform && g_shim.platform_api ? g_shim.platform_api->ticks_ms(g_shim.platform) : GetTickCount64();
}
static int pad_slot(void) { return rr95_ps1_controls_enabled() ? RR95_CD_CLASSIC : RR95_CD_STANDARD; }
static bool music_muted(void) { return (BYTE)g_aMixerRows[0][5] || (BYTE)g_aMixerRows[4][5]; }

bool rr95_cd_player_startup(RRSettings *settings)
{
    store = settings;
    focused = pad_focused = true;
    phase = IDLE;
    key_chord = pad_chord = (RRCdChord){0};
    pad_commands = 0;
    shuffle = RR_MUSIC_NORMAL;
    repeat = false;
    shuffle_seed = (uint32_t)now_ms() ^ GetCurrentProcessId();
    mode = RR95_CD_POPUP;
    memory = (RRCdMemory){.settings = true, .disc = -1};
    started = false;
    RRSettingsKey *key = NULL;
    if (!settings || rr_settings_open_key(settings, RR_SCHEMA_KEY, true, &key) != RR_OK) return false;
    RRStatus loaded = rr95_cd_load_bindings(key);
    if (loaded == RR_ERROR_CORRUPT_DATA) shim_log("cd player: using default modifier bindings");
    else if (loaded != RR_OK) {
        rr_settings_close_key(key);
        return false;
    }
    uint32_t stored = 0;
    RRStatus status = RR_OK, found = rr_feature_choice_get(key, "RR95CDPlayer", RR95_CD_MODES, &stored);
    if (found == RR_ERROR_NOT_FOUND) status = rr_feature_value_put(key, "RR95CDPlayer", mode, false);
    else if (found == RR_OK) mode = (RRCdMode)stored;
    else shim_log("cd player: unreadable overlay setting, using pop-up");
    if (status == RR_OK) status = rr95_cd_load_memory(key, &memory);
    rr_settings_close_key(key);
    if (memory.settings) {
        shuffle = (RRMusicOrder)memory.order;
        repeat = memory.repeat;
    }
    shim_log("cd player: remember settings %s (order %d, repeat %s), remember song %s", memory.settings ? "on" : "off",
             shuffle, repeat ? "on" : "off", memory.song ? "on" : "off");
    spin_noise = false;
    started = status == RR_OK && rr_feature_flag_load(settings, "RR95CDSpinNoise", &spin_noise);
    return started;
}

static void free_picture(Picture *picture)
{
    free(picture->pixels);
    memset(picture, 0, sizeof *picture);
}

void rr95_cd_player_shutdown(void)
{
    rr95_cd_player_end_race();
    SDL_free(noise_pcm);
    noise_pcm = NULL;
    noise_frames = 0;
    noise_tried = false;
    free_picture(&base_art);
    free_picture(&lid_art);
    free_picture(&base_small);
    free_picture(&lid_small);
    free_picture(&lcd_glass);
    for (int i = 0; i < RR95_CD_DISCS; ++i) {
        free_picture(&disc_art[i]);
        free_picture(&disc_small[i]);
    }
    free_picture(&plain_disc);
    rect_ready = drawn_valid = panel_valid = false;
    free(canvas);
    canvas = NULL;
    canvas_cap = canvas_w = canvas_h = scaled_height = 0;
    art_loaded = started = in_race = false;
    store = NULL;
    phase = IDLE;
}

RRCdMode rr95_cd_player_mode(void) { return mode; }

bool rr95_cd_player_select(RRCdMode value)
{
    if (!store || value < RR95_CD_OFF || value >= RR95_CD_MODES) return false;
    RRSettingsKey *key = NULL;
    if (rr_settings_open_key(store, RR_SCHEMA_KEY, true, &key) != RR_OK) return false;
    RRStatus status = rr_feature_value_put(key, "RR95CDPlayer", value, false);
    if (status == RR_OK) status = rr_settings_flush(store);
    if (status != RR_OK) rr_feature_value_put(key, "RR95CDPlayer", mode, false);
    rr_settings_close_key(key);
    if (status != RR_OK) return false;
    mode = value;
    shim_log("cd player: overlay %s", value == RR95_CD_OFF ? "off" : value == RR95_CD_ALWAYS ? "always" : "pop-up");
    return true;
}

bool rr95_cd_player_toggle_remember(bool song)
{
    bool value = !(song ? memory.song : memory.settings);
    if (!rr_feature_flag_save(store, song ? "RR95CDRememberSong" : "RR95CDRememberSettings", value)) return false;
    if (song) memory.song = value;
    else memory.settings = value;
    if (!song && value && rr95_cd_save_order(store, shuffle, repeat) != RR_OK)
        shim_log("cd player: could not save the play order");
    shim_log("cd player: remember %s %s", song ? "song" : "settings", value ? "on" : "off");
    return true;
}

bool rr95_cd_player_toggle_noise(void)
{
    if (!rr_feature_flag_save(store, "RR95CDSpinNoise", !spin_noise)) return false;
    spin_noise = !spin_noise;
    if (spin_noise && !noise_pcm) noise_tried = false;
    return true;
}

static bool pad_held(const RRPadState *pad, uint8_t code)
{
    if (!pad || !pad->connected || !code) return false;
    if (code <= RR_JOY_BUTTON_COUNT) return (rr_joy_buttons(pad) & RR_JOY_BIT(code)) != 0;
    if (code >= 0x21 && code <= 0x24) {
        static const RRPadButton directions[] = {RR_PAD_DPAD_UP, RR_PAD_DPAD_RIGHT, RR_PAD_DPAD_DOWN, RR_PAD_DPAD_LEFT};
        return (pad->buttons & (1u << directions[code - 0x21])) != 0;
    }
    RRJoyReading reading;
    rr_joy_from_pad(pad, true, &reading);
    switch (code) {
    case 0x25: return reading.y < 0x3fff; case 0x26: return reading.x > 0xbffd;
    case 0x27: return reading.y > 0xbffd; case 0x28: return reading.x < 0x3fff;
    case 0x29: return reading.r > 0xbffd; case 0x2a: return reading.r < 0x3fff;
    default: return false;
    }
}

static int disc_for(int music) { return music >= 0 && music < RR95_CD_DISCS ? music : RR_RACE_MUSIC_PC_MIDI; }

static bool available(int music) { return rr95_race_disc_available(music); }

static bool search_ready(void)
{
    int ms = rr95_race_music_lead_ms();
    return ms < 0 || ms >= RR_CD_SOUND_AT_MS + RR_CD_MUSIC_MS;
}

static bool load_noise(void)
{
    if (noise_tried) return noise_pcm != NULL;
    noise_tried = true;
    char path[1024];
    SDL_AudioSpec src, dst = {SDL_AUDIO_S16, 2, RR_RACE_AUDIO_RATE};
    Uint8 *wav = NULL, *converted = NULL;
    Uint32 bytes = 0;
    int size = 0;
    bool ok = rr95_exe_path(path, sizeof path, "rr95data/AUDIO/CDSEARCH.WAV") &&
              SDL_LoadWAV(path, &src, &wav, &bytes) && bytes <= INT_MAX &&
              SDL_ConvertAudioSamples(&src, wav, (int)bytes, &dst, &converted, &size) &&
              size / 4 >= RR_RACE_AUDIO_RATE * RR_CD_MUSIC_MS / 1000;
    SDL_free(wav);
    if (!ok) {
        SDL_free(converted);
        shim_log("cd player: cannot use CDSEARCH.WAV, switching discs without the lead-in");
        return false;
    }
    noise_pcm = (int16_t *)converted;
    noise_frames = (uint32_t)size / 4;
    return true;
}

static int midi_play(int index)
{
    uint64_t began = SDL_GetTicksNS();
    rr95_race_music_stop();
    ShutdownMidiMusic();
    uint64_t stopped = SDL_GetTicksNS();
    g_SoundEffectTable.bMidiLoaded = 0;
    if (index < 0 || index > CLOWN_SONG) index = 0;
    if (music_muted()) {
        shim_log("cd player: game music is muted, so PC MIDI %s stays off", g_apszCourseMidiNames[index]);
        rr95_race_music_note_midi(index);
        return 1;
    }
    const char *name = InitializeMusicSystem(index) ? g_apszCourseAweMidiNames[index] : g_apszCourseMidiNames[index];
    char *path = BuildAssetPath("Audio/Music/", name, ".MID");
    shim_midi_start_gate(search_disc >= 0 ? search_ready : NULL);
    bool loaded = path && !LoadAndPlayMidiSong(path);
    shim_midi_start_gate(NULL);
    if (!loaded) {
        shim_log("cd player: PC MIDI %s could not start", name);
        return 0;
    }
    midiOutSetVolume((HMIDIOUT)-1, GetMidiOutputVolume());
    g_SoundEffectTable.bMidiLoaded = 1;
    rr95_race_music_note_midi(index);
    uint64_t ready = SDL_GetTicksNS();
    shim_log("cd player: PC MIDI %s started (stop %.1f ms, load/start %.1f ms)", name,
             (stopped - began) / 1e6, (ready - stopped) / 1e6);
    return 1;
}

static int selected_disc(void) { return pending_disc >= 0 ? pending_disc : search_disc >= 0 ? search_disc : source; }
static int selected_song(void) { return pending_disc >= 0 ? pending_song : search_disc >= 0 ? search_song : song; }

/* Between cues, draw the exchange and spindle at the display rate rather than the mixer's buffer rate. */
static void sync_search(uint64_t now)
{
    if (anim.motor.mode != RR_CD_MOTOR_SEARCH) return;
    int ms = rr95_race_music_lead_ms();
    if (ms < 0) return;
    uint64_t audio = (unsigned)ms, visual = now - anim.motor.since;
    static const unsigned cues[] = {RR_CD_CLOSE_MS, RR_CD_SPIN_ORIGIN_MS + RR_CD_SEARCH_MS,
                                    RR_CD_SPIN_ORIGIN_MS + RR_CD_LOCK_MS, RR_CD_SPIN_ORIGIN_MS + RR_CD_CRUISE_MS};
    bool resync = visual > audio + 50 || audio > visual + 50;
    for (size_t i = 0; i < sizeof cues / sizeof cues[0]; ++i)
        if ((visual < cues[i]) != (audio < cues[i])) resync = true;
    if (resync) anim.motor.since = anim.swap_at = now >= audio ? now - audio : 0;
}

static void stop_outgoing_midi(void)
{
    if (!g_SoundEffectTable.bMidiLoaded || !g_pMidiSong) return;
    rr95_fast_midi_begin(g_pMidiSong->pState->hStream);
    ShutdownMidiMusic();
    g_SoundEffectTable.bMidiLoaded = 0;
    rr95_fast_midi_end();
}

static void remember_disc(void)
{
    if (!rr95_race_music_remember_playing()) shim_log("cd player: could not save the new disc");
}

static int play(int music, int index, bool select_disc)
{
    select_disc |= music == pending_disc && pending_select;
    if (rr95_music_is_band(pending_disc)) rr95_band_cancel_entry();
    bool unchanged = search_disc < 0 && pending_disc >= 0 && music != pending_disc && music == source && index == song;
    pending_disc = -1;
    RRMusicPlay result = RR_MUSIC_ACCEPTED;
    if (!unchanged && music == RR_RACE_MUSIC_PC_MIDI) {
        void *stream = g_SoundEffectTable.bMidiLoaded && g_pMidiSong ? g_pMidiSong->pState->hStream : NULL;
        if (!stream && !music_muted()) {
            RRMidiReadiness ready = rr95_fast_midi_prepare();
            if (ready == RR_MIDI_UNAVAILABLE) return 0;
            if (ready == RR_MIDI_OPENING) result = RR_MUSIC_LOADING;
        }
        if (index < 0 || index > CLOWN_SONG) index = 0;
        if (result != RR_MUSIC_LOADING) {
            rr95_fast_midi_begin(stream);
            result = midi_play(index) ? RR_MUSIC_ACCEPTED : RR_MUSIC_FAILED;
            rr95_fast_midi_end();
        }
    } else if (!unchanged) result = rr95_race_music_play(music, &index, stop_outgoing_midi);
    if (search_disc == music) {
        search_song = index;
        search_select |= select_disc;
        select_disc = false; /* Persist only once this disc is actually heard. */
    }
    if (result == RR_MUSIC_LOADING) {
        pending_disc = music;
        pending_song = index;
        pending_select = select_disc;
    } else if (result == RR_MUSIC_ACCEPTED && select_disc) remember_disc();
    return result != RR_MUSIC_FAILED;
}

static void search_failed(void)
{
    /* The old disc has already stopped. Fall back to PC rather than leaving a silent transport. */
    search_disc = -1;
    search_select = false;
    rr95_race_music_cancel_lead();
    rr95_cd_anim_reset(&anim, RR_RACE_MUSIC_PC_MIDI);
    rr95_cd_anim_pin(&anim, mode == RR95_CD_ALWAYS, now_ms());
    rr95_cd_anim_show(&anim, now_ms());
    play(RR_RACE_MUSIC_PC_MIDI, rr95_race_music_course(), false);
}

static void request_track(int disc, int index, bool select_disc)
{
    int previous = selected_disc(), previous_song = selected_song();
    if (disc != previous && spin_noise && load_noise()) {
        uint64_t now = now_ms();
        sync_search(now);
        if (rr95_race_music_lead_in(noise_pcm, noise_frames, RR_CD_SOUND_AT_MS, RR_CD_MUSIC_MS)) {
            rr95_cd_anim_search(&anim, disc, now);
            if (anim.old_disc == previous) {
                old_song = previous_song;
                old_elapsed_ms = search_disc >= 0 ? 0 : elapsed_ms;
            }
            stop_outgoing_midi();
            pending_disc = -1;
            search_disc = disc;
            search_select = false;
            shim_log("cd player: disc search for %s", disc_names[disc]);
        }
    } else if (disc == search_disc) {
        /* A track key during the search replaces the prepared song, not the recording. */
        stop_outgoing_midi();
        rr95_race_music_stop();
    }
    if (!play(disc, index, select_disc)) {
        if (search_disc >= 0) search_failed();
        else if (disc != RR_RACE_MUSIC_PC_MIDI && !rr95_music_is_band(disc))
            play(RR_RACE_MUSIC_PC_MIDI, rr95_race_music_course(), false);
    }
}

static void step_song(int direction)
{
    going_back = false;
    int disc = selected_disc(), index = selected_song();
    if (direction < 0 && pending_disc < 0 && search_disc < 0 && elapsed_ms >= RR_CD_RESTART_MS) {
        shim_log("cd player: restart %s song %d at %u ms", disc_names[disc], index, elapsed_ms);
    } else if (direction < 0 && history_size && shuffle != RR_MUSIC_NORMAL &&
               (shuffle == RR_MUSIC_SHUFFLE_ALL || history[history_size - 1].disc == disc)) {
        CdTrack last = history[history_size - 1];
        disc = last.disc;
        index = last.index;
        going_back = true;
    } else if (direction > 0 && shuffle != RR_MUSIC_NORMAL) {
        /* Pick from tracks, not discs: each available song gets the same chance. */
        bool tracks[RR95_CD_DISCS * RR95_BAND_SONG_COUNT] = {false};
        for (int d = 0; d < RR95_CD_DISCS; ++d) {
            if (shuffle != RR_MUSIC_SHUFFLE_ALL && d != disc) continue;
            bool *entries = tracks + d * RR95_BAND_SONG_COUNT;
            if (rr95_music_is_band(d)) rr95_band_songs_present(d, entries, RR95_BAND_SONG_COUNT);
            else if (available(d)) for (int i = 0; i < RR95_COURSE_SONG_COUNT; ++i) entries[i] = true;
        }
        int pick = rr95_band_song_pick(disc * RR95_BAND_SONG_COUNT + index, tracks,
                                       RR95_CD_DISCS * RR95_BAND_SONG_COUNT, &shuffle_seed);
        if (pick < 0) return;
        disc = pick / RR95_BAND_SONG_COUNT;
        index = pick % RR95_BAND_SONG_COUNT;
    } else {
        bool band = rr95_music_is_band(disc);
        bool present[RR95_BAND_SONG_COUNT];
        if (band) rr95_band_songs_present(disc, present, RR95_BAND_SONG_COUNT);
        index = rr95_cd_song_step(index, direction, band ? present : NULL, band ? RR95_BAND_SONG_COUNT : RR95_COURSE_SONG_COUNT);
        if (index < 0) return;
    }
    request_track(disc, index, false);
}

static void change_disc(int direction)
{
    bool open[RR95_CD_DISCS];
    for (int i = 0; i < RR95_CD_DISCS; ++i) open[i] = available(i);
    int next = rr95_cd_cycle(selected_disc(), direction, open, order);
    if (next < 0) return;
    int course = rr95_race_music_course();
    int index = rr95_music_is_band(next) ? -1 : next == RR_RACE_MUSIC_PC_MIDI ? course :
                course >= 0 && course < RR95_COURSE_SONG_COUNT ? course : 0;
    request_track(next, index, true);
}

static void command(unsigned edges)
{
    if (edges & RR_CD_UP) shuffle = (RRMusicOrder)((shuffle + 1) % 3);
    if (edges & RR_CD_DOWN) repeat = !repeat;
    if (edges & (RR_CD_UP | RR_CD_DOWN)) {
        rr95_race_music_order(shuffle, repeat);
        shim_log("cd player: order %d, repeat %s", shuffle, repeat ? "on" : "off");
        if (memory.settings && rr95_cd_save_order(store, shuffle, repeat) != RR_OK)
            shim_log("cd player: could not save the play order");
    }
    if (edges & RR_CD_LEAN_LEFT) change_disc(-1);
    else if (edges & RR_CD_LEAN_RIGHT) change_disc(1);
    else if (edges & RR_CD_LEFT) step_song(-1);
    else if (edges & RR_CD_RIGHT) step_song(1);
}

static bool race_input(void)
{
    return started && in_race && source >= 0 && g_dwRaceLoopActive && g_nGameRaceState == RR95_RACE_ACTIVE &&
           !g_bGamePaused && !g_bDemoMode && !g_bRaceOver && !g_szChatDraftText[0];
}

static bool live_input(void)
{
    return focused && race_input();
}

static bool live_pad(void)
{
    return pad_focused && race_input();
}

static unsigned key_direction(uint8_t code)
{
    if (!code) return 0;
    const BYTE *keys = g_aControlBindings + 1;
    if (code == keys[LEAN_LEFT_SLOT * 2]) return RR_CD_LEAN_LEFT;
    if (code == keys[LEAN_RIGHT_SLOT * 2]) return RR_CD_LEAN_RIGHT;
    if (code == keys[LEFT_SLOT * 2] || code == 0x93) return RR_CD_LEFT;
    if (code == keys[RIGHT_SLOT * 2] || code == 0x95) return RR_CD_RIGHT;
    if (code == keys[GAS_SLOT * 2] || code == 0x94) return RR_CD_UP;
    if (code == keys[BRAKE_SLOT * 2] || code == 0x96) return RR_CD_DOWN;
    return 0;
}

unsigned rr95_cd_player_keys(uint8_t keys[256])
{
    if (!started || !in_race) return 0;
    uint8_t modifier = rr95_cd_binding(RR95_CD_KEYBOARD);
    unsigned directions = 0;
    bool held = false, live = live_input();
    for (int vk = 0; vk < 256; ++vk) if (keys[vk] & 0x80) {
        uint8_t code = g_abControlByVk[vk];
        if (modifier && code == modifier) held = true;
        else directions |= key_direction(code);
    }
    RRCdPress press = rr95_cd_chord(&key_chord, live, held, directions, now_ms());
    if (!live) return 0;
    if (held || key_chord.consumed) {
        for (int vk = 0; vk < 256; ++vk) if (keys[vk] & 0x80) {
            uint8_t code = g_abControlByVk[vk];
            if ((modifier && code == modifier) || (key_direction(code) & key_chord.consumed)) {
                keys[vk] = 0;
                chord_keyups[vk] = 1;
            }
        }
    }
    if (press.commands) command(press.commands);
    return press.fallback && modifier == g_aControlBindings[DISMOUNT_SLOT * 2 + 1] ? 0x100u : 0;
}

/* Home and Page Up, the stock lean keys, also have race HUD key-up shortcuts. */
int rr95_cd_player_key_up(uintptr_t vk)
{
    if (vk >= sizeof chord_keyups || !chord_keyups[vk]) return 0;
    chord_keyups[vk] = 0;
    return live_input() && vk != VK_SHIFT && vk != VK_CONTROL && vk != VK_MENU;
}

static void clear_pad_code(RRPadState *pad, uint8_t code)
{
    static const RRPadButton buttons[] = {RR_PAD_SOUTH, RR_PAD_EAST, RR_PAD_WEST, RR_PAD_NORTH,
        RR_PAD_LEFT_SHOULDER, RR_PAD_RIGHT_SHOULDER, RR_PAD_BACK, RR_PAD_START, RR_PAD_LEFT_STICK, RR_PAD_RIGHT_STICK};
    static const RRPadButton dpad[] = {RR_PAD_DPAD_UP, RR_PAD_DPAD_RIGHT, RR_PAD_DPAD_DOWN, RR_PAD_DPAD_LEFT};
    if (code == RR_JOY_LEFT_TRIGGER || code == RR_JOY_RIGHT_TRIGGER)
        pad->axes[code == RR_JOY_LEFT_TRIGGER ? RR_PAD_LEFT_TRIGGER : RR_PAD_RIGHT_TRIGGER] = 0;
    else if (code && code <= RR_JOY_BUTTON_COUNT) pad->buttons &= ~(1u << buttons[code <= 6 ? code - 1 : code - 3]);
    else if (code >= 0x21 && code <= 0x24) pad->buttons &= ~(1u << dpad[code - 0x21]);
    else if (code >= 0x25 && code <= 0x2a) {
        static const RRPadAxis axes[] = {RR_PAD_LEFT_Y, RR_PAD_LEFT_X, RR_PAD_LEFT_Y, RR_PAD_LEFT_X,
                                        RR_PAD_RIGHT_Y, RR_PAD_RIGHT_Y};
        pad->axes[axes[code - 0x25]] = 0;
    }
}

enum { PAD_DIRECTIONS = RR_CD_PAD_DIRECTIONS };

static void pad_directions(uint8_t codes[PAD_DIRECTIONS])
{
    bool classic = rr95_ps1_controls_enabled();
    rr95_cd_pad_codes(classic ? rr95_ps1_controls_binding(LEAN_LEFT_SLOT) : g_aControlBindings[2 * LEAN_LEFT_SLOT],
                      classic ? rr95_ps1_controls_binding(LEAN_RIGHT_SLOT) : g_aControlBindings[2 * LEAN_RIGHT_SLOT],
                      codes);
}

void rr95_cd_player_filter_pad(RRPadState *pad)
{
    if (!started) return;
    if (!pad->connected || pad->id != pad_id) {
        pad_chord = (RRCdChord){.blocked = true};
        pad_commands = 0;
        pad_id = pad->id;
    }
    bool live = live_pad();
    uint8_t mod = rr95_cd_binding(pad_slot());
    bool held = pad_held(pad, mod);
    if (!live) { rr95_cd_chord(&pad_chord, false, held, 0, 0); pad_commands = 0; return; }
    uint8_t codes[PAD_DIRECTIONS];
    pad_directions(codes);
    unsigned dirs = 0, physical = 0;
    for (unsigned i = 0; i < PAD_DIRECTIONS; ++i) if (codes[i] != mod && pad_held(pad, codes[i])) {
        dirs |= rr95_cd_pad_actions[i];
        physical |= 1u << i;
    }
    RRCdPress press = rr95_cd_chord(&pad_chord, true, held, dirs, now_ms());
    pad_commands |= press.commands;
    if (held) clear_pad_code(pad, mod);
    for (unsigned i = 0; i < PAD_DIRECTIONS; ++i)
        if ((physical & (1u << i)) && (pad_chord.consumed & rr95_cd_pad_actions[i])) clear_pad_code(pad, codes[i]);
    /* Let the active pause policy see one normal Start edge, on release. */
    if (press.fallback && mod == RR_JOY_START) pad->buttons |= 1u << RR_PAD_START;
}

static bool poll_track(uint64_t now, bool transport, RRMusicClock *clock)
{
    /* Preparation may already have published a track, but it is not playing yet. */
    if (search_disc >= 0 && (!search_ready() || pending_disc >= 0 || !transport)) return true;
    int disc, index;
    uint32_t serial;
    if (!rr95_race_music_now(&disc, &index, &serial, transport ? clock : NULL)) return false;
    if (disc < 0) { source = song = -1; return false; }
    if (serial != seen_serial || source < 0) {
        if (disc == search_disc) {
            if (search_select) remember_disc();
            search_disc = -1;
            search_select = false;
        } else if (source < 0) {
            if (disc != RR_RACE_MUSIC_PC_MIDI && !g_bDemoMode && !music_muted()) rr95_fast_midi_prepare();
            history_size = 0;
            rr95_cd_anim_reset(&anim, disc);
            rr95_cd_anim_pin(&anim, mode == RR95_CD_ALWAYS, now);
            rr95_cd_anim_show(&anim, now);
        } else if (source != disc) {
            rr95_cd_anim_swap(&anim, disc, now);
            if (anim.old_disc == source) {
                old_song = song;
                old_elapsed_ms = elapsed_ms;
            }
        } else rr95_cd_anim_skip(&anim, now);
        track_since = now;
        if (source >= 0 && (source != disc || song != index)) {
            if (going_back && history_size && history[history_size - 1].disc == disc &&
                history[history_size - 1].index == index) --history_size;
            else {
                if (history_size == (int)(sizeof history / sizeof *history)) {
                    memmove(history, history + 1, sizeof history - sizeof *history);
                    --history_size;
                }
                history[history_size++] = (CdTrack){source, song};
            }
        }
        going_back = false;
        seen_serial = serial;
        midi_laps = elapsed_ms = 0;
        source = disc;
        song = index;
        shim_log("cd player: now playing %s song %d", disc_names[disc], index);
    }
    if (transport && disc != RR_RACE_MUSIC_PC_MIDI) elapsed_ms = clock->elapsed_ms;
    if (transport && disc == RR_RACE_MUSIC_PC_MIDI && g_SoundEffectTable.bMidiLoaded && g_pMidiSong) {
        uint32_t laps;
        if (shim_midi_clock(g_pMidiSong->pState->hStream, &elapsed_ms, &laps)) {
            clock->ended = laps != midi_laps;
            midi_laps = laps;
        }
    }
    return true;
}

void rr95_cd_player_poll(void)
{
    if (!started || !rr95_race_music_enabled()) return;
    uint64_t now = now_ms();
    if (!in_race) {
        in_race = true;
        rect_ready = drawn_valid = panel_valid = false;
        source = song = -1;
        rr95_cd_anim_reset(&anim, RR_RACE_MUSIC_PC_MIDI);
    }
    sync_search(now);
    bool transport = g_dwRaceLoopActive && !g_bGamePaused && !g_bRaceOver && g_nGameRaceState == RR95_RACE_ACTIVE;
    if (pending_disc == RR_RACE_MUSIC_PC_MIDI && transport) {
        if (!play(pending_disc, pending_song, pending_select) && search_disc >= 0) search_failed();
    }
    if (rr95_music_is_band(pending_disc) && transport) {
        RRMusicPlay result = rr95_band_finish_entry(stop_outgoing_midi);
        if (result != RR_MUSIC_LOADING) {
            pending_disc = -1;
            if (result == RR_MUSIC_ACCEPTED && pending_select) remember_disc();
            if (result == RR_MUSIC_FAILED && search_disc >= 0) search_failed();
        }
    }
    RRMusicClock clock = {0};
    if (!poll_track(now, transport, &clock)) return;
    unsigned commands = pad_commands;
    pad_commands = 0;
    bool keys_live = live_input(), pad_live = live_pad();
    if (!pad_live) commands = 0;
    bool key_hold = keys_live && key_chord.held && now - key_chord.pressed_at >= RR_CD_SHOW_HOLD_MS;
    bool pad_hold = pad_live && pad_chord.held && now - pad_chord.pressed_at >= RR_CD_SHOW_HOLD_MS;
    if (pad_hold && !pad_hold_shown) {
        pad_hold_shown = true;
        shim_log("cd player: shown while the CD button is held, %s song %d", disc_names[source], song);
    } else if (!pad_chord.held) {
        pad_hold_shown = false;
    }
    if (key_hold || pad_hold || commands) rr95_cd_anim_show(&anim, now);
    if (commands) command(commands);
    if (!keys_live) {
        key_chord.blocked |= key_chord.held;
        key_chord.held = false;
    }
    /* Chat and focus guard input, not end-of-song delivery. */
    if (search_disc < 0 && pending_disc < 0 && clock.ended && !repeat &&
        !(commands & (RR_CD_LEFT | RR_CD_RIGHT | RR_CD_LEAN_LEFT | RR_CD_LEAN_RIGHT)))
        step_song(1);
}

static void race_left(void)
{
    if (!in_race) return;
    in_race = false;
    key_chord = pad_chord = (RRCdChord){.blocked = true};
    memset(chord_keyups, 0, sizeof chord_keyups);
    pad_commands = 0;
    rect_ready = drawn_valid = panel_valid = false;
    source = song = -1;
    rr95_cd_anim_hide(&anim);
}

static void remember_song(void)
{
    if (!started || !in_race || !memory.song || g_bDemoMode) return;
    int disc = selected_disc(), track = selected_song();
    uint32_t position = search_disc >= 0 || pending_disc >= 0 ? 0 : elapsed_ms;
    if (disc < 0 || track < 0) return;
    if (rr95_cd_save_song(store, disc, track, position) != RR_OK) {
        shim_log("cd player: could not save the song");
        return;
    }
    memory.disc = disc;
    memory.track = track;
    memory.position_ms = position;
    shim_log("cd player: remembered %s song %d at %u ms", disc_names[disc], track, position);
}

int rr95_cd_player_race_music(int *course)
{
    int track;
    uint32_t position;
    if (started && memory.song && !g_bDemoMode && memory.disc >= 0) {
        if (rr95_cd_resume(&memory, rr95_race_music_choice(), &track, &position))
            rr95_race_music_pick_up(memory.disc, track, position);
        else shim_log("cd player: the saved song is on %s, not the selected disc", disc_names[memory.disc]);
    }
    if (started) {
        rr95_race_music_order(shuffle, repeat);
        shim_log("cd player: race starts with order %d, repeat %s", shuffle, repeat ? "on" : "off");
    }
    int handled = rr95_race_music_start(*course);
    if (!handled && rr95_race_music_midi_pick_up(&track, &position)) {
        *course = track;
        shim_midi_start_at(position);
    }
    return handled;
}

void rr95_cd_player_end_race(void)
{
    remember_song();
    race_left();
    rr95_race_music_cancel_lead();
    search_disc = -1;
    search_select = false;
    pending_disc = -1;
    pending_select = false;
    rr95_band_cancel_entry();
    rr95_fast_midi_release();
}

static bool load_picture(const char *name, Picture *out)
{
    char relative[128], path[1024];
    snprintf(relative, sizeof relative, "rr95data/IMAGES/CDPLAYER/%s.png", name);
    if (!rr95_exe_path(path, sizeof path, relative)) return false;
    SDL_Surface *loaded = SDL_LoadPNG(path);
    if (!loaded) {
        shim_log("cd player: optional art missing: %s", path);
        return false;
    }
    SDL_Surface *argb = SDL_ConvertSurface(loaded, SDL_PIXELFORMAT_ARGB8888);
    SDL_DestroySurface(loaded);
    if (!argb) return false;
    bool ok = argb->w > 0 && argb->h > 0 && argb->w <= 4096 && argb->h <= 4096;
    if (ok) out->pixels = malloc((size_t)argb->w * argb->h * 4);
    if (ok && out->pixels) {
        out->width = argb->w;
        out->height = argb->h;
        for (int y = 0; y < argb->h; ++y) {
            const uint32_t *row = (const uint32_t *)((const uint8_t *)argb->pixels + (size_t)y * argb->pitch);
            for (int x = 0; x < argb->w; ++x) {
                uint32_t p = row[x], a = p >> 24;
                uint32_t r = ((p >> 16) & 0xff) * a / 255, g = ((p >> 8) & 0xff) * a / 255, b = (p & 0xff) * a / 255;
                out->pixels[(size_t)y * argb->w + x] = a << 24 | r << 16 | g << 8 | b;
            }
        }
    }
    SDL_DestroySurface(argb);
    return out->pixels != NULL;
}

static float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

static void make_plain_disc(void)
{
    if (plain_disc.pixels) return;
    plain_disc.pixels = malloc((size_t)DISC_ART * DISC_ART * 4);
    if (!plain_disc.pixels) return;
    plain_disc.width = plain_disc.height = DISC_ART;
    float c = DISC_ART / 2.0f;
    for (int y = 0; y < DISC_ART; ++y)
        for (int x = 0; x < DISC_ART; ++x) {
            float dx = x + 0.5f - c, dy = y + 0.5f - c, r = sqrtf(dx * dx + dy * dy) / c;
            float cover = clamp01((1 - r) * c + 0.5f) * clamp01((r - 0.13f) * c + 0.5f);
            uint32_t *d = &plain_disc.pixels[(size_t)y * DISC_ART + x];
            if (cover <= 0) {
                *d = 0;
                continue;
            }
            float shade, alpha = 1;
            if (r < 0.31f) {
                shade = r > 0.29f ? 150 : 200;
                alpha = r > 0.29f ? 1 : 0.8f;
            } else if (r > 0.975f) {
                shade = 125;
            } else {
                float shine = cosf(2 * (atan2f(dy, dx) - 0.7f));
                shade = 160 + 45 * (r - 0.31f) / 0.665f + (shine > 0 ? 70 * powf(shine, 6) : 0);
            }
            float a = cover * alpha;
            float rgb[3] = {shade * 0.97f, shade * 0.99f, shade * 1.04f};
            uint32_t out = (uint32_t)lroundf(a * 255) << 24;
            for (int k = 0; k < 3; ++k) {
                float v = rgb[k] > 255 ? 255 : rgb[k];
                out |= (uint32_t)lroundf(v * a) << (16 - 8 * k);
            }
            *d = out;
        }
}

static void load_art(void)
{
    if (art_loaded) return;
    art_loaded = true;
    load_picture("CDPLAYER-BASE", &base_art);
    load_picture("CDPLAYER-LID", &lid_art);
    for (int i = 0; i < RR95_CD_DISCS; ++i)
        if (!load_picture(disc_files[i], &disc_art[i]) && !plain_disc.pixels &&
            !load_picture("CDPLAYER-DISC", &plain_disc)) make_plain_disc();
}

static void scale_picture(const Picture *src, int width, int height, int border, Picture *out)
{
    free_picture(out);
    if (!src->pixels || width <= 0 || height <= 0) return;
    int stride = width + 2 * border, rows = height + 2 * border;
    out->pixels = calloc((size_t)stride * rows, sizeof *out->pixels);
    if (!out->pixels) return;
    out->width = stride;
    out->height = rows;
    for (int y = 0; y < height; ++y) {
        int y0 = y * src->height / height, y1 = (y + 1) * src->height / height;
        if (y1 <= y0) y1 = y0 + 1;
        for (int x = 0; x < width; ++x) {
            int x0 = x * src->width / width, x1 = (x + 1) * src->width / width;
            if (x1 <= x0) x1 = x0 + 1;
            uint32_t sum[4] = {0}, n = 0;
            for (int sy = y0; sy < y1 && sy < src->height; ++sy)
                for (int sx = x0; sx < x1 && sx < src->width; ++sx, ++n) {
                    uint32_t p = src->pixels[(size_t)sy * src->width + sx];
                    sum[0] += p >> 24; sum[1] += (p >> 16) & 0xff; sum[2] += (p >> 8) & 0xff; sum[3] += p & 0xff;
                }
            if (!n) n = 1;
            out->pixels[(size_t)(y + border) * stride + x + border] =
                (sum[0] / n) << 24 | (sum[1] / n) << 16 | (sum[2] / n) << 8 | sum[3] / n;
        }
    }
}

static inline uint32_t blend(uint32_t dst, uint32_t src, uint32_t alpha)
{
    if (alpha == 255 && src >> 24 == 255) return src;
    if (alpha == 255 && !dst) return src;
    uint32_t a = ((src >> 24) * alpha + 127) / 255;
    if (!a) return dst;
    uint32_t inv = 255 - a, out = 0;
    for (int shift = 0; shift < 32; shift += 8) {
        uint32_t s = ((src >> shift) & 0xff) * alpha / 255, d = (dst >> shift) & 0xff;
        uint32_t v = s + (d * inv + 127) / 255;
        out |= (v > 255 ? 255 : v) << shift;
    }
    return out;
}

static Bounds intersect(Bounds a, Bounds b)
{
    return (Bounds){a.x0 > b.x0 ? a.x0 : b.x0, a.y0 > b.y0 ? a.y0 : b.y0,
                    a.x1 < b.x1 ? a.x1 : b.x1, a.y1 < b.y1 ? a.y1 : b.y1};
}

static Bounds cover(Bounds a, Bounds b)
{
    if (a.x0 >= a.x1 || a.y0 >= a.y1) return b;
    return (Bounds){a.x0 < b.x0 ? a.x0 : b.x0, a.y0 < b.y0 ? a.y0 : b.y0,
                    a.x1 > b.x1 ? a.x1 : b.x1, a.y1 > b.y1 ? a.y1 : b.y1};
}

static Bounds move_bounds(Bounds b, int x, int y)
{
    return (Bounds){b.x0 + x, b.y0 + y, b.x1 + x, b.y1 + y};
}

static void draw_picture(const Picture *picture, int left, int top, Bounds clip, bool copy)
{
    Bounds area = intersect(clip, (Bounds){left, top, left + picture->width, top + picture->height});
    if (!picture->pixels || area.x0 >= area.x1) return;
    for (int y = area.y0; y < area.y1; ++y) {
        uint32_t *dst = canvas + (size_t)y * canvas_w + area.x0;
        const uint32_t *src = picture->pixels + (size_t)(y - top) * picture->width + (area.x0 - left);
        if (copy) memcpy(dst, src, (size_t)(area.x1 - area.x0) * sizeof *dst);
        else for (int x = area.x0; x < area.x1; ++x, ++dst, ++src) *dst = blend(*dst, *src, 255);
    }
}

/* All four channels are premultiplied, including at the clear spindle hole and outer lip. */
#define RB_MASK 0x00ff00ffu
static inline uint32_t pixel_lerp(uint32_t a, uint32_t b, unsigned f)
{
    unsigned inv = 256 - f;
    uint32_t rb = (a & RB_MASK) * inv + (b & RB_MASK) * f + 0x00800080u;
    uint32_t ga = ((a >> 8) & RB_MASK) * inv + ((b >> 8) & RB_MASK) * f + 0x00800080u;
    return ((rb >> 8) & RB_MASK) | (ga & (RB_MASK << 8));
}

/* The raster circle extends one pixel beyond the disc radius; its bilinear taps fit in the two clear border texels. */
static inline uint32_t disc_sample(const Picture *p, int u, int v)
{
    const uint32_t *row = p->pixels + (size_t)(v >> 16) * p->width + (u >> 16);
    unsigned fx = (u >> 8) & 255, fy = (v >> 8) & 255;
    return pixel_lerp(pixel_lerp(row[0], row[1], fx), pixel_lerp(row[p->width], row[p->width + 1], fx), fy);
}

static Bounds disc_box(int size, float scale)
{
    int x = (int)lroundf(ART_CX * scale - size * 0.5f), y = (int)lroundf(ART_CY * scale - size * 0.5f);
    return (Bounds){x, y, x + size, y + size};
}

/* Measure the window on the scaled art, before LCD ink can cover any translucent glass. */
static Bounds closed_window(int size, float scale)
{
    Bounds box = disc_box(size, scale);
    if (!lid_small.pixels || box.x0 < 0 || box.y0 < 0 || box.x1 > lid_small.width || box.y1 > lid_small.height)
        return box;
    Bounds window = {box.x1, box.y1, box.x0, box.y0};
    for (int y = box.y0; y < box.y1; ++y) {
        int dy = 2 * (y - box.y0) + 1 - size;
        for (int x = box.x0; x < box.x1; ++x) {
            int dx = 2 * (x - box.x0) + 1 - size;
            if (dx * dx + dy * dy > size * size || lid_small.pixels[(size_t)y * lid_small.width + x] >> 24 == 255) continue;
            if (x < window.x0) window.x0 = x;
            if (x >= window.x1) window.x1 = x + 1;
            if (y < window.y0) window.y0 = y;
            window.y1 = y + 1;
        }
    }
    return window;
}

static void draw_disc(const Drawn *want, int left, int top, float scale, Bounds clip)
{
    const Picture *p = &disc_small[want->disc];
    if (!p->pixels || !want->alpha) return;
    int size = p->width - 2 * DISC_BORDER + 2, origin = (p->width - 1) * 32768;
    Bounds box = move_bounds(disc_box(size, scale), left + want->dx, top + want->dy);
    Bounds area = intersect(box, clip);
    if (!want->lid && !want->dx && !want->dy) area = intersect(area, move_bounds(disc_window, left, top));
    int taps = want->exposure ? 5 : 1, c[5], s[5];
    for (int i = 0; i < taps; ++i) {
        float phase = want->phase + want->exposure * ((i + 0.5f) / taps - 0.5f);
        float turn = phase * (6.283185307f / SPIN_PHASES);
        c[i] = (int)lroundf(cosf(turn) * 32768);
        s[i] = (int)lroundf(sinf(turn) * 32768);
    }
    for (int y = area.y0; y < area.y1; ++y) {
        int dy = 2 * (y - box.y0) + 1 - size;
        const uint32_t *lid = !want->lid && lid_small.pixels && (unsigned)(y - top) < (unsigned)lid_small.height ?
                              lid_small.pixels + (size_t)(y - top) * lid_small.width : NULL;
        for (int x = area.x0; x < area.x1; ++x) {
            if (lid && (unsigned)(x - left) < (unsigned)lid_small.width && lid[x - left] >> 24 == 255) continue;
            int dx = 2 * (x - box.x0) + 1 - size;
            if (dx * dx + dy * dy > size * size) continue;
            uint32_t ink = 0, rb = 0, ga = 0;
            for (int i = 0; i < taps; ++i) {
                ink = disc_sample(p, origin + c[i] * dx + s[i] * dy, origin - s[i] * dx + c[i] * dy);
                if (taps == 1) break;
                unsigned weight = i == 0 || i == 4 ? 1 : 2;
                rb += (ink & RB_MASK) * weight;
                ga += ((ink >> 8) & RB_MASK) * weight;
            }
            if (taps > 1) ink = (((rb + 0x00040004u) >> 3) & RB_MASK) | ((((ga + 0x00040004u) >> 3) & RB_MASK) << 8);
            uint32_t *dst = &canvas[(size_t)y * canvas_w + x];
            *dst = blend(*dst, ink, want->alpha);
        }
    }
}

static void draw_lid(const Picture *lid, int left, int top, int hinge, float open, Bounds clip)
{
    if (!lid->pixels || open >= 0.98f) return;
    if (open <= 0) {
        draw_picture(lid, left, top, clip, false);
        return;
    }
    float squash = 1 - open;
    uint32_t shade = (uint32_t)(255 - 90 * open);
    int rows = (int)ceilf((lid->height - hinge) * squash);
    for (int y = 0; y < hinge + rows && y < lid->height; ++y) {
        int cy = top + y;
        if (cy < 0 || cy >= canvas_h) continue;
        int sy = y < hinge ? y : hinge + (int)((y - hinge) / squash);
        if (sy >= lid->height) break;
        for (int x = 0; x < lid->width; ++x) {
            int cx = left + x;
            if (cx < 0 || cx >= canvas_w) continue;
            uint32_t p = lid->pixels[(size_t)sy * lid->width + x];
            uint32_t a = p >> 24;
            uint32_t r = ((p >> 16) & 0xff) * shade / 255, g = ((p >> 8) & 0xff) * shade / 255, b = (p & 0xff) * shade / 255;
            uint32_t *d = &canvas[(size_t)cy * canvas_w + cx];
            *d = blend(*d, a << 24 | r << 16 | g << 8 | b, 255);
        }
    }
}

static void song_text(int disc, int index, char *title, size_t title_size, char *detail, size_t detail_size)
{
    if (disc == RR_RACE_MUSIC_CUSTOM && index >= 0 && index < RR95_BAND_SONG_COUNT) {
        if (!rr95_custom_song_title(index, title, title_size))
            snprintf(title, title_size, "Track %d", index + 1);
        snprintf(detail, detail_size, "Custom Music");
        return;
    }
    if (rr95_music_is_band(disc) && index >= 0 && index < RR95_BAND_SONG_COUNT) {
        const char *name = g_pLocaleStrings && g_pLocaleStrings[241 + index] ? g_pLocaleStrings[241 + index] :
                           band_titles[index];
        int group = band_group[index];
        const char *artist = g_pLocaleStrings && g_pLocaleStrings[225 + group] ? g_pLocaleStrings[225 + group] :
                             band_artists[group];
        snprintf(title, title_size, "%s", name);
        snprintf(detail, detail_size, "%s", artist);
        return;
    }
    int word = index >= 0 && index <= 5 ? index : 0;
    snprintf(title, title_size, "%s", course_words[word]);
    snprintf(detail, detail_size, "%s", disc == RR_RACE_MUSIC_PS1 ? "PS1" : disc_names[disc]);
}

static void cache_glass(float scale)
{
    free_picture(&lcd_glass);
    if (!lid_small.pixels) return;
    lcd_x = (int)lroundf(LCD_X * scale);
    lcd_y = (int)lroundf(LCD_Y * scale);
    int w = (int)lroundf((LCD_X + LCD_W) * scale) - lcd_x;
    int h = (int)lroundf((LCD_Y + LCD_H) * scale) - lcd_y;
    if (w <= 0 || h <= 0 || lcd_x + w > lid_small.width || lcd_y + h > lid_small.height) return;
    lcd_glass.pixels = malloc((size_t)w * h * sizeof *lcd_glass.pixels);
    if (!lcd_glass.pixels) return;
    lcd_glass.width = w;
    lcd_glass.height = h;
    for (int y = 0; y < h; ++y)
        memcpy(lcd_glass.pixels + (size_t)y * w, lid_small.pixels + (size_t)(lcd_y + y) * lid_small.width + lcd_x,
               (size_t)w * sizeof *lcd_glass.pixels);
}

static bool paint_lcd(const LcdState *state)
{
    static RRCdMatrix previous;
    if (!lcd_glass.pixels) return false;
    int w = lcd_glass.width, h = lcd_glass.height;
    int cols = w < RR_CD_LCD_COLS ? w : RR_CD_LCD_COLS, rows = h < RR_CD_LCD_ROWS ? h : RR_CD_LCD_ROWS;
    RRCdMatrix dots;
    if (state->blank) rr95_cd_lcd(dots, cols, rows, NULL);
    else {
        char title[160], detail[160];
        song_text(state->disc, state->index, title, sizeof title, detail, sizeof detail);
        RRCdReadout contents = {title, detail,
                                (unsigned)(state->index + 1), state->seconds, state->scroll_tick,
                                state->shuffle, state->repeat};
        rr95_cd_lcd(dots, cols, rows, &contents);
    }
    if (drawn_valid && !memcmp(dots, previous, sizeof dots)) return false;
    memcpy(previous, dots, sizeof dots);
    /* Ink is part of the lid texture, so it foreshortens and disappears with the glass. */
    for (int y = 0; y < h; ++y) {
        uint32_t *dst = lid_small.pixels + (size_t)(lcd_y + y) * lid_small.width + lcd_x;
        for (int x = 0; x < w; ++x) {
            unsigned ink = dots[y * rows / h][x * cols / w];
            if (w >= 2 * cols && h >= 2 * rows) {
                if (x * cols % w < cols || y * rows % h < rows) {
                    if (ink <= RR_CD_LCD_UNLIT) ink /= w >= 3 * cols ? 4 : 2;
                    else ink = ink * 4 / 5;
                }
                unsigned cast = x && y ? dots[(y - 1) * rows / h][(x - 1) * cols / w] / 7 : 0;
                if (cast > ink) ink = cast;
            }
            uint32_t glass = lcd_glass.pixels[(size_t)y * w + x];
            dst[x] = ink ? blend(glass, 0xff19251bu, ink) : glass;
        }
    }
    return true;
}

static bool ensure_canvas(int width, int height)
{
    if (width <= 0 || height <= 0 || width > 4096 || height > 4096) return false;
    if (width * height > canvas_cap) {
        uint32_t *grown = realloc(canvas, (size_t)width * height * 4);
        if (!grown) return false;
        canvas = grown;
        canvas_cap = width * height;
    }
    canvas_w = width;
    canvas_h = height;
    memset(canvas, 0, (size_t)width * height * 4);
    return true;
}

static void scale_art(int player_height)
{
    if (player_height == scaled_height) return;
    scaled_height = player_height;
    float s = player_height / (float)ART_H;
    int w = (int)lroundf(ART_W * s);
    drawn_valid = false;
    scale_picture(&base_art, w, player_height, 0, &base_small);
    scale_picture(&lid_art, w, player_height, 0, &lid_small);
    cache_glass(s);
    int diameter = (int)lroundf(ART_DISC_R * 2 * s);
    disc_window = closed_window(diameter + 2, s);
    for (int i = 0; i < RR95_CD_DISCS; ++i) {
        scale_picture(disc_art[i].pixels ? &disc_art[i] : &plain_disc, diameter, diameter, DISC_BORDER, &disc_small[i]);
    }
}

static bool picture_rect(const RRPresentation *presentation, RRRect *out)
{
    uint32_t width = 0, height = 0;
    if (!g_shim.renderer_api->output_size ||
        g_shim.renderer_api->output_size(g_shim.renderer, &width, &height) != RR_OK)
        return false;
    /* A reshaped window can rebuild the race picture a moment after the window size settles. */
    if (!rect_ready || width != rect_output_w || height != rect_output_h || g_dwScreenWidth != rect_screen_w ||
        g_dwScreenHeight != rect_screen_h) {
        RRPresentation copy = *presentation;
        copy.hud_pixels = NULL;
        if (g_shim.renderer_api->menu_rect(g_shim.renderer, &copy, &race_rect) != RR_OK) return false;
        rect_output_w = width;
        rect_output_h = height;
        rect_screen_w = g_dwScreenWidth;
        rect_screen_h = g_dwScreenHeight;
        rect_ready = true;
        drawn_valid = false;
    }
    *out = race_rect;
    return true;
}

static void race_view(const RRRect *rect, int *x, int *y, int *w, int *h)
{
    *x = *y = 0;
    *w = (int)rect->width;
    *h = (int)rect->height;
    if (g_bHiRes || !g_bInset || (rect->height < 480 && g_bMiniDash != 1)) return;
    float k = rect->height / 480.0f;
    int vx = (int)lroundf(rr95_wide_scene_inset(g_dwInsetX) * k), vy = (int)lroundf(g_dwInsetY * k);
    int vw = (int)lroundf(g_dwScreenWidth * k), vh = (int)lroundf(g_dwScreenHeight * k);
    if (vx < 0 || vy < 0 || vw <= 0 || vh <= 0 || vx + vw > (int)rect->width || vy + vh > (int)rect->height) return;
    *x = vx;
    *y = vy;
    *w = vw;
    *h = vh;
}

static bool compose(const Drawn *want, int margin, float scale)
{
    int left = margin + want->shift, top = want->height - want->player_h;
    Bounds clip = {0, 0, want->width, want->height};
    bool partial = drawn_valid && !want->lid && !drawn.lid && !want->dx && !want->dy && !drawn.dx && !drawn.dy &&
                   want->shift == drawn.shift && want->width == canvas_w && want->height == canvas_h;
    if (!partial && !ensure_canvas(want->width, want->height)) return false;
    bool lcd_changed = (!drawn_valid || memcmp(&want->lcd, &drawn.lcd, sizeof want->lcd)) && paint_lcd(&want->lcd);
    if (partial) {
        /* The closed player stayed put. Restore only the disc window and any changed LCD glass. */
        Bounds changed = disc_window;
        if (lcd_changed) changed = cover(changed, (Bounds){lcd_x, lcd_y, lcd_x + lcd_glass.width, lcd_y + lcd_glass.height});
        clip = intersect(clip, move_bounds(changed, left, top));
        if (clip.x0 >= clip.x1 || clip.y0 >= clip.y1) return true;
        canvas_dirty = (RRRect){clip.x0, clip.y0, clip.x1 - clip.x0, clip.y1 - clip.y0};
        if (!base_small.pixels)
            for (int y = clip.y0; y < clip.y1; ++y)
                memset(canvas + (size_t)y * canvas_w + clip.x0, 0, canvas_dirty.width * sizeof *canvas);
    } else canvas_dirty = (RRRect){0};
    draw_picture(&base_small, left, top, clip, true);
    draw_disc(want, left, top, scale, clip);
    draw_lid(&lid_small, left, top, (int)lroundf(ART_HINGE * scale), want->lid / (float)LID_STEPS, clip);
    ++canvas_generation;
    return true;
}
typedef struct PanelState {
    int k, width, height, shift, index, fill, shuffle;
    unsigned seconds, tick;
    bool repeat;
} PanelState;
static PanelState panel_drawn;

static uint32_t premul(unsigned a, unsigned r, unsigned g, unsigned b)
{
    return a << 24 | (r * a / 255) << 16 | (g * a / 255) << 8 | (b * a / 255);
}

static void fill_rect(int x0, int y0, int x1, int y1, uint32_t color)
{
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > canvas_w) x1 = canvas_w;
    if (y1 > canvas_h) y1 = canvas_h;
    for (int y = y0; y < y1; ++y)
        for (int x = x0; x < x1; ++x) {
            uint32_t* d = &canvas[(size_t)y * canvas_w + x];
            *d = blend(*d, color, 255);
        }
}

static void draw_text(int x, int y, int k, const char* text, uint32_t color, Bounds clip)
{
    for (; *text; ++text, x += 6 * k) {
        const uint8_t* glyph = rr95_cd_font_glyph((uint8_t)*text);
        for (int col = 0; col < 5; ++col)
            for (int row = 0; row < 7; ++row) {
                if (!(glyph[col] & (1 << row))) continue;
                Bounds dot = intersect(clip, (Bounds) { x + col * k, y + row * k, x + (col + 1) * k, y + (row + 1) * k });
                fill_rect(dot.x0, dot.y0, dot.x1, dot.y1, color);
            }
    }
}

static void draw_marquee(int x, int y, int width, int k, const char* text, unsigned tick, uint32_t color, Bounds clip)
{
    int length = (int)strlen(text), cells = width / (6 * k);
    Bounds box = intersect(clip, (Bounds) { x, y, x + width, y + 7 * k });
    if (length <= cells) {
        draw_text(x, y, k, text, color, box);
        return;
    }
    int extra = length - cells, hold = 4;
    int step = (int)(tick % (unsigned)(extra + 2 * hold)) - hold;
    if (step < 0) step = 0;
    if (step > extra) step = extra;
    draw_text(x - step * 6 * k, y, k, text, color, box);
}

static void paint_panel(const PanelState* s, int margin)
{
    int k = s->k, pad = 4 * k, block = 16 * k, w = 150 * k, h = s->height;
    int left = margin + s->shift, cx = left + block + pad, cw = w - block - 2 * pad;
    Bounds all = { 0, 0, canvas_w, canvas_h };
    uint32_t bg = premul(225, 14, 22, 17), edge = premul(255, 60, 84, 64), side = premul(255, 24, 40, 28);
    uint32_t lit = premul(255, 170, 255, 180), dim = premul(255, 100, 160, 110), track = premul(255, 40, 62, 44);

    fill_rect(left, 0, left + w, h, bg);
    fill_rect(left, 0, left + w, 1, edge);
    fill_rect(left, h - 1, left + w, h, edge);
    fill_rect(left, 0, left + 1, h, edge);
    fill_rect(left + w - 1, 0, left + w, h, edge);
    fill_rect(left + 1, 1, left + block, h - 1, side);

    char title[160], artist[160], text[32], flags[4] = { 0 };
    song_text(RR_RACE_MUSIC_CUSTOM, s->index, title, sizeof title, artist, sizeof artist);

    snprintf(text, sizeof text, "%02d", (s->index + 1) % 100);
    draw_text(left + 2 * k, pad, k, text, lit, all);
    int n = 0;
    if (s->shuffle) flags[n++] = s->shuffle == 2 ? 'A' : 'S';
    if (s->repeat) flags[n++] = 'R';
    draw_text(left + 2 * k, pad + 10 * k, k, flags, dim, all);

    draw_marquee(cx, pad, cw, k, title, s->tick, lit, all);
    snprintf(text, sizeof text, "%02u:%02u", (s->seconds / 60) % 100, s->seconds % 60);
    int time_w = 5 * 6 * k;
    draw_text(cx + cw - time_w + k, pad + 10 * k, k, text, lit, all);
    draw_marquee(cx, pad + 10 * k, cw - time_w - 3 * k, k, artist, s->tick, dim, all);

    int bar = pad + 20 * k;
    fill_rect(cx, bar, cx + cw, bar + 2 * k, track);
    fill_rect(cx, bar, cx + s->fill, bar + 2 * k, lit);
}

static void custom_panel(RRPresentation* presentation, const RRCdFrame* frame, uint64_t now,
    int view_x, int view_y, int view_h)
{
    int k = (int)lroundf(2.0f * view_h / 480.0f);
    if (k < 1) k = 1;
    int margin = view_h / 50, height = 30 * k, width = margin + 150 * k + 2;
    int name_rows = g_bMiniDash == 0 ? (g_bHiRes ? 34 : 36) : 0;
    int bottom = g_bMiniDash == 1 ? view_h * 407 / 480 : view_h - margin - (view_h * name_rows + 479) / 480;
    bool searching = search_disc >= 0 || pending_disc >= 0;
    int index = searching ? selected_song() : song;
    if (index < 0) return;
    uint32_t length = searching ? 0 : rr95_band_song_length_ms();
    uint32_t played = searching ? 0 : elapsed_ms;
    uint64_t from = track_since > anim.shown_at ? track_since : anim.shown_at;

    PanelState want;
    memset(&want, 0, sizeof want);
    want.k = k;
    want.width = width;
    want.height = height;
    want.shift = (int)lroundf((1 - frame->slide) * -(width + 4));
    want.index = index;
    want.seconds = played / 1000;
    want.fill = length ? (int)((uint64_t)(played < length ? played : length) * (uint64_t)(126 * k) / length) : 0;
    want.tick = (unsigned)((now - from) / RR95_CD_SCROLL_MS);
    want.shuffle = shuffle;
    want.repeat = repeat;

    if (!panel_valid || memcmp(&want, &panel_drawn, sizeof want)) {
        if (!ensure_canvas(width, height)) return;
        paint_panel(&want, margin);
        memcpy(&panel_drawn, &want, sizeof want);
        panel_valid = true;
        drawn_valid = false;
        canvas_dirty = (RRRect){ 0 };
        ++canvas_generation;
    }
    presentation->hud_dirty = canvas_dirty;
    presentation->hud_pixels = canvas;
    presentation->hud_width = (uint32_t)canvas_w;
    presentation->hud_height = (uint32_t)canvas_h;
    presentation->hud_x = view_x;
    presentation->hud_y = view_y + bottom - canvas_h;
    presentation->hud_generation = canvas_generation;
}

void rr95_cd_player_layer(RRPresentation *presentation)
{
    if (!presentation || presentation->menu) {
        race_left();
        return;
    }
    if (mode == RR95_CD_OFF || !in_race || g_bGamePaused || g_bDemoMode || !g_shim.renderer || !g_shim.renderer_api ||
        !g_shim.renderer_api->menu_rect)
        return;
    RRCdFrame frame;
    uint64_t now = now_ms();
    sync_search(now);
    if (!rr95_cd_anim_frame(&anim, now, &frame)) return;
    RRRect rect;
    if (!picture_rect(presentation, &rect)) return;
    int view_x, view_y, view_w, view_h;
    race_view(&rect, &view_x, &view_y, &view_w, &view_h);
    if (view_h < 120) return;
    if (anim.disc == RR_RACE_MUSIC_CUSTOM) {
        custom_panel(presentation, &frame, now, view_x, view_y, view_h);
        return;
    }
    load_art();
    int player_h = (int)lroundf(view_h * PLAYER_HEIGHT);
    scale_art(player_h);
    float s = player_h / (float)ART_H;
    int player_w = (int)lroundf(ART_W * s);
    float disc_r = ART_DISC_R * s;
    int margin = view_h / 50;
    bool mini = g_bMiniDash == 1;
    int name_rows = g_bMiniDash == 0 ? (g_bHiRes ? 34 : 36) : 0;
    /* The case ends three rows before its canvas at 640x480. The mini dash name starts at 404. */
    int bottom = mini ? view_h * 407 / 480 : view_h - margin - (view_h * name_rows + 479) / 480;
    float vertical_scale = disc_r;
    if (mini && anim.swapping) {
        int map_bottom = rr95_course_map_bottom(view_h, margin + player_w + 2);
        if (map_bottom) {
            /* Keep the same eject timing; shorten the rise to the space below the map. */
            int seated_top = disc_box((int)lroundf(2 * disc_r) + 2, s).y0;
            vertical_scale = fminf(disc_r, fmaxf(0, bottom - player_h + seated_top - map_bottom) / LIFT);
        }
    }
    int lift = anim.swapping ? (int)ceilf(disc_r + vertical_scale * LIFT - ART_CY * s) : 0;
    if (lift < 0) lift = 0;
    Drawn want;
    memset(&want, 0, sizeof want);
    want.player_h = player_h;
    want.width = margin + player_w + 2;
    want.height = lift + player_h;
    want.disc = disc_for(frame.disc);
    want.phase = (int)lroundf(frame.angle * (SPIN_PHASES / 360.0f)) % SPIN_PHASES;
    want.exposure = (int)lroundf(frame.rpm * (SPIN_PHASES * SHUTTER_MS / 60000.0f));
    want.lid = (int)lroundf(frame.lid_open * LID_STEPS);
    want.dx = (int)lroundf(frame.disc_dx * disc_r);
    want.dy = (int)lroundf(frame.disc_dy * vertical_scale);
    want.alpha = (int)lroundf(frame.disc_alpha * 255);
    want.lcd.disc = want.disc;
    want.lcd.index = frame.title_new ? song : old_song;
    want.lcd.seconds = (frame.title_new ? elapsed_ms : old_elapsed_ms) / 1000;
    uint64_t scroll_from = track_since > anim.shown_at ? track_since : anim.shown_at;
    want.lcd.scroll_tick = (unsigned)((now - scroll_from) / RR95_CD_SCROLL_MS);
    want.lcd.shuffle = shuffle;
    want.lcd.repeat = repeat;
    want.lcd.blank = frame.flicker || (frame.title_new && search_disc >= 0);
    want.shift = (int)lroundf((1 - frame.slide) * -(want.width + 4));
    if (!drawn_valid || memcmp(&want, &drawn, sizeof want)) {
        if (!compose(&want, margin, s)) return;
        drawn = want;
        drawn_valid = true;
        panel_valid = false;
    }
    presentation->hud_dirty = canvas_dirty;
    presentation->hud_pixels = canvas;
    presentation->hud_width = (uint32_t)canvas_w;
    presentation->hud_height = (uint32_t)canvas_h;
    presentation->hud_x = view_x;
    presentation->hud_y = view_y + bottom - canvas_h;
    presentation->hud_generation = canvas_generation;
}

static bool binding_open(void)
{
    return g_dwCurrentScreen == MENU_SCREEN_GRAPHICS && g_bPopupBoxVisible && g_pFocusedDialogItem &&
           g_pFocusedDialogItem->dwCtrlId == RR95_CD_LABEL_BIND;
}

static void redraw(void)
{
    if (binding_open()) RenderDialogItem(g_pFocusedDialogItem, g_pFocusedDialogItem);
}

static void drain(const char *reason)
{
    if (reason) shim_log("cd player: %s", reason);
    phase = DRAIN;
    neutral_seen = false;
    redraw();
}

int __fastcall rr95_cd_player_begin_capture(MenuControl *control)
{
    if (phase != IDLE || !control || control->dwCtrlId != RR95_CD_LABEL_BIND) return 0;
    phase = CAPTURE;
    capture_started = now_ms();
    ignored_pad = current_pad;
    if (!GetKeyboardState(ignored_keys)) memset(ignored_keys, 0, sizeof ignored_keys);
    shim_log("cd player: listening for a modifier key or controller button");
    redraw();
    return 0;
}

static void finish(int slot, uint8_t code)
{
    bool saved = rr95_cd_save_binding(store, slot, code) == RR_OK;
    if (saved) shim_log("cd player: modifier slot %d bound to 0x%02x", slot, code);
    drain(saved ? NULL : "saving failed, previous binding kept");
    if (saved) rr95_display_menu_refresh_cd_help();
}

bool rr95_cd_player_capturing(void) { return phase != IDLE; }

int rr95_cd_player_message(MenuControl *control, unsigned message, uintptr_t key, intptr_t param)
{
    (void)control;
    if (phase == IDLE) return 0;
    if (!binding_open()) { phase = IDLE; return 0; }
    bool down = message == WM_KEYDOWN || message == WM_SYSKEYDOWN, up = message == WM_KEYUP || message == WM_SYSKEYUP;
    if (up && key < 256) ignored_keys[key] = 0;
    if (phase == CAPTURE && down && key == VK_ESCAPE) drain("capture canceled");
    else if (phase == CAPTURE && down && key < 256 && !(param & (1 << 30)) && !(ignored_keys[key] & 0x80)) {
        uint8_t code = g_abControlByVk[key];
        if (code && code != CONTROL_ESCAPE) finish(RR95_CD_KEYBOARD, code);
    }
    return down || up || message == WM_LBUTTONDOWN || message == WM_LBUTTONUP || message == WM_MOUSEMOVE;
}

static uint8_t new_pad_code(const RRPadState *pad)
{
    ignored_pad.buttons &= pad->buttons;
    uint32_t buttons = rr_joy_buttons(pad) & ~rr_joy_buttons(&ignored_pad);
    for (int i = 0; i < RR_JOY_BUTTON_COUNT; ++i) if (buttons & (1u << i)) return (uint8_t)(i + 1);
    for (uint8_t code = 0x21; code <= 0x2a; ++code)
        if (pad_held(pad, code) && !pad_held(&ignored_pad, code)) return code;
    bool any = false;
    for (uint8_t code = 0x25; code <= 0x2a; ++code) any = any || pad_held(pad, code);
    if (!any) memset(ignored_pad.axes, 0, sizeof ignored_pad.axes);
    return 0;
}

static bool neutral(const RRPadState *pad)
{
    BYTE keys[256];
    if (!GetKeyboardState(keys)) return false;
    for (int i = 0; i < 256; ++i) if (keys[i] & 0x80) return false;
    if (rr_joy_buttons(pad) || rr_joy_pov(pad) != RR_JOY_POV_CENTERED) return false;
    for (int i = 0; pad->connected && i < 4; ++i)
        if (pad->axes[i] < -RR_PAD_RIGHT_DEADZONE || pad->axes[i] > RR_PAD_RIGHT_DEADZONE) return false;
    return true;
}

static bool help_uses_pad(void)
{
    return current_pad.connected && rr_input_source_controller();
}

void rr95_cd_player_pad(const RRPadState *pad)
{
    static bool was_pad;
    RRPadType previous_type = current_pad.type;
    current_pad = *pad;
    bool use_pad = help_uses_pad();
    if (focused && (use_pad != was_pad || (use_pad && previous_type != current_pad.type)))
        rr95_display_menu_refresh_cd_help();
    was_pad = use_pad;
    if (phase == IDLE) return;
    uint64_t now = now_ms();
    if (!binding_open()) { phase = IDLE; return; }
    if (phase == CAPTURE) {
        if (now - capture_started >= TIMEOUT_MS) { drain("capture timed out"); return; }
        uint8_t code = focused && pad->connected ? new_pad_code(pad) : 0;
        if (code) finish(pad_slot(), code);
    } else if (!neutral(pad)) neutral_seen = false;
    else if (!neutral_seen) { neutral_seen = true; neutral_since = now; }
    else if (now - neutral_since >= RELEASE_MS) { phase = IDLE; redraw(); }
}

void rr95_cd_player_pad_focus(bool value)
{
    pad_focused = value;
}

void rr95_cd_player_focus(bool value)
{
    focused = pad_focused = value;
    if (!value) {
        key_chord = pad_chord = (RRCdChord){.blocked = true};
        memset(chord_keyups, 0, sizeof chord_keyups);
        pad_commands = 0;
        if (phase == CAPTURE) drain("capture canceled on focus loss");
    }
}

char *rr95_cd_player_text(uint32_t id)
{
    static const char *const text[6][11] = {
        {"CD Player", "Show the player and set its button. Hold it with a direction or lean to control the music.",
         "CD Button", "Select, then press a key or pad button. Escape cancels.",
         "Off", "Pop-up", "Always", "Normal", "Shuffle disc", "Shuffle all", "Repeat track"},
        {"CD-Player", "Anzeige und Taste wählen. Taste mit Richtung oder Neigung halten, um die Musik zu steuern.",
         "CD-Taste", "Auswählen, dann eine Taste drücken. Esc bricht ab.",
         "Aus", "Bei Wechsel", "Immer", "Normal", "CD mischen", "Alle mischen", "Titel wiederholen"},
        {"Lecteur CD", "Réglez le lecteur. Maintenez sa touche avec une direction ou une inclinaison pour contrôler la musique.",
         "Touche CD", "Choisissez, puis appuyez sur une touche ou un bouton. Échap annule.",
         "Désactivé", "Au changement", "Toujours", "Normal", "Mélanger le CD", "Tout mélanger", "Répéter le titre"},
        {"Lettore CD", "Imposta il lettore. Tieni il tasto con una direzione o inclinazione per cambiare la musica.",
         "Tasto CD", "Seleziona, poi premi un tasto o un pulsante. Esc annulla.",
         "Disattivato", "Al cambio", "Sempre", "Normale", "Mescola disco", "Mescola tutto", "Ripeti brano"},
        {"Reproductor de CD", "Ajusta el lector. Mantén su botón con una dirección o inclinación para controlar la música.",
         "Botón de CD", "Selecciona y pulsa una tecla o un botón. Esc cancela.",
         "Desactivado", "Al cambiar", "Siempre", "Normal", "Mezclar disco", "Mezclar todo", "Repetir pista"},
        {"CD-soitin", "Valitse soittimen näkymä ja painike. Ohjaa musiikkia pitämällä painiketta ja suuntaa tai kallistusta.",
         "CD-painike", "Valitse ja paina näppäintä tai ohjaimen painiketta. Esc peruu.",
         "Pois", "Vaihtuessa", "Aina", "Normaali", "Sekoita levy", "Sekoita kaikki", "Toista kappale"}
    };
    static const char *const noise_text[6][2] = {
        {"CD Spin Noise", "Play the drive noise when changing discs. Music starts as the noise fades."},
        {"CD-Laufgeräusch", "Beim CD-Wechsel das Laufwerk hören. Die Musik setzt beim Ausklingen ein."},
        {"Bruit du lecteur CD", "Écoutez le lecteur au changement de CD. La musique commence avant la fin du bruit."},
        {"Rumore del lettore CD", "Al cambio del CD si sente il lettore. La musica inizia prima che il rumore finisca."},
        {"Sonido del lector de CD", "Escucha el lector al cambiar de CD. La música empieza antes de que termine el sonido."},
        {"CD-aseman ääni", "Kuulet aseman äänen levyä vaihdettaessa. Musiikki alkaa ennen äänen loppua."}
    };
    static const char *const memory_text[6][4] = {
        {"Remember Settings", "Keep shuffle and repeat between races and after closing the game.",
         "Remember Song", "The next race picks up the same disc and song where the last one left off."},
        {"Einstellungen merken", "Mischen und Wiederholen bleiben zwischen Rennen und nach dem Beenden erhalten.",
         "Titel merken", "Das nächste Rennen spielt dieselbe CD und denselben Titel an derselben Stelle weiter."},
        {"Mémoriser les réglages", "Garde l'aléatoire et la répétition entre les courses et après la fermeture du jeu.",
         "Mémoriser le titre", "La course suivante reprend le même CD et le même titre là où il s'était arrêté."},
        {"Ricorda impostazioni", "Mantiene casuale e ripeti tra le gare e dopo la chiusura del gioco.",
         "Ricorda brano", "La gara successiva riprende lo stesso CD e lo stesso brano dal punto in cui era rimasto."},
        {"Recordar ajustes", "Mantiene aleatorio y repetir entre carreras y al cerrar el juego.",
         "Recordar canción", "La siguiente carrera retoma el mismo disco y la misma canción donde se quedó."},
        {"Muista asetukset", "Sekoitus ja toisto säilyvät kisojen välillä ja pelin sulkemisen jälkeen.",
         "Muista kappale", "Seuraava kisa jatkaa samaa levyä ja kappaletta siitä, mihin edellinen jäi."}
    };
    if (id < RR95_CD_LABEL_PLAYER || id > RR95_CD_LABEL_MODE) return NULL;
    unsigned language = rr_display_language();
    if (language >= 6) language = 0;
    if (id == RR95_CD_LABEL_MODE) {
        char name[96], value[96];
        rr_display_ansi(text[language][0], name, sizeof name);
        rr_display_ansi(text[language][RR95_CD_LABEL_OFF - RR95_CD_LABEL_PLAYER + mode], value, sizeof value);
        snprintf(text_buffer, sizeof text_buffer, "%s: %s", name, value);
        return text_buffer;
    }
    const char *word = id >= RR95_CD_LABEL_REMEMBER_SETTINGS ? memory_text[language][id - RR95_CD_LABEL_REMEMBER_SETTINGS] :
                       id >= RR95_CD_LABEL_SPIN_NOISE ? noise_text[language][id - RR95_CD_LABEL_SPIN_NOISE] :
                       text[language][id - RR95_CD_LABEL_PLAYER];
    rr_display_ansi(word, text_buffer, sizeof text_buffer);
    bool on = id == RR95_CD_LABEL_SPIN_NOISE ? spin_noise : id == RR95_CD_LABEL_REMEMBER_SETTINGS ? memory.settings :
              memory.song;
    if (id == RR95_CD_LABEL_SPIN_NOISE || id == RR95_CD_LABEL_REMEMBER_SETTINGS || id == RR95_CD_LABEL_REMEMBER_SONG) {
        size_t n = strlen(text_buffer);
        snprintf(text_buffer + n, sizeof text_buffer - n, ": %s", rr_display_text(on ? RR_TEXT_ON : RR_TEXT_OFF));
    }
    return text_buffer;
}

static void paint_waiting(void *context, const RRRect *rect, uint32_t edge)
{
    HDC dc = context;
    RECT box = {rect->x, rect->y, rect->x + (LONG)rect->width, rect->y + (LONG)rect->height};
    HBRUSH brush = CreateSolidBrush(GetTextColor(dc));
    if (brush) { if (edge) FrameRect(dc, &box, brush); else FillRect(dc, &box, brush); DeleteObject(brush); }
}

static void draw_binding(HDC dc, RRRect cell, uint8_t code, bool keyboard)
{
    if (rr95_gamepad_glyphs_width(code, keyboard, current_pad.type, cell.height) > 0) {
        rr95_gamepad_glyphs_badge(dc, code, keyboard, current_pad.type, cell, false);
    } else {
        char name[48];
        rr95_gamepad_glyphs_format(code, keyboard, current_pad.type, name, sizeof name);
        RECT box = {cell.x, cell.y, cell.x + (int)cell.width, cell.y + (int)cell.height};
        DrawTextA(dc, name, -1, &box, DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_CENTER);
    }
}

static void help_directions(bool keyboard, uint8_t modifier, uint8_t result[6])
{
    static const unsigned actions[] = {RR_CD_LEFT, RR_CD_RIGHT, RR_CD_UP, RR_CD_DOWN, RR_CD_LEAN_LEFT, RR_CD_LEAN_RIGHT};
    memset(result, 0, sizeof(uint8_t[6]));
    if (keyboard) {
        static const uint8_t arrows[] = {0x93, 0x95, 0x94, 0x96};
        static const int slots[] = {LEFT_SLOT, RIGHT_SLOT, GAS_SLOT, BRAKE_SLOT, LEAN_LEFT_SLOT, LEAN_RIGHT_SLOT};
        for (unsigned i = 0; i < 6; ++i) {
            uint8_t code = i < sizeof arrows ? arrows[i] : 0;
            if (code == modifier || key_direction(code) != actions[i]) code = g_aControlBindings[2 * slots[i] + 1];
            if (code != modifier && key_direction(code) == actions[i]) result[i] = code;
        }
        return;
    }
    uint8_t codes[PAD_DIRECTIONS];
    pad_directions(codes);
    for (unsigned i = 0; i < PAD_DIRECTIONS; ++i) {
        uint8_t code = codes[i];
        if (!code || code == modifier) continue;
        unsigned action = 0;
        for (unsigned j = 0; j < PAD_DIRECTIONS; ++j) if (codes[j] == code) action |= rr95_cd_pad_actions[j];
        for (unsigned j = 0; j < 6; ++j)
            if (action == actions[j] && !result[j]) result[j] = code;
    }
}

static void help_line(HDC dc, const char *text, RECT box, UINT align)
{
    SIZE size = {0};
    GetTextExtentPoint32A(dc, text, (int)strlen(text), &size);
    HGDIOBJ font = size.cx > box.right - box.left && g_pFontSmallArial ? SelectObject(dc, g_pFontSmallArial) : NULL;
    UINT format = DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | align;
    RECT shadow = box;
    OffsetRect(&shadow, 1, 1);
    SetTextColor(dc, 0);
    DrawTextA(dc, text, -1, &shadow, format);
    SetTextColor(dc, 0xf0ffde);
    DrawTextA(dc, text, -1, &box, format);
    if (font) SelectObject(dc, font);
}

static void help_badge(HDC dc, RECT box, uint8_t code, bool keyboard)
{
    uint32_t width = (uint32_t)(box.right - box.left), height = (uint32_t)(box.bottom - box.top - 4);
    bool axis = !keyboard && code >= 0x25 && code <= 0x2a;
    if (!axis && rr95_gamepad_glyphs_width(code, keyboard, current_pad.type, height) > 0) {
        rr95_gamepad_glyphs_badge(dc, code, keyboard, current_pad.type,
                                 (RRRect){box.left, box.top + 2, width, height}, false);
        return;
    }
    char name[48] = "-";
    if (code) {
        rr95_gamepad_glyphs_format(code, keyboard, current_pad.type, name, sizeof name);
        if (keyboard) {
            char *base = strrchr(name, '/'), *suffix = strstr(name, "_Key_Dark.png");
            if (base && suffix && suffix > base) {
                *suffix = 0;
                memmove(name, base + 1, strlen(base + 1) + 1);
                for (char *ch = name; *ch; ++ch) if (*ch == '_') *ch = ' ';
            }
        }
    }
    help_line(dc, name, box, DT_CENTER);
}

bool rr95_cd_player_draw_help(void *window)
{
    static const char *const words[6][6] = {
        {"Hold", "then press:", "Prev / next track", "Shuffle / repeat", "Prev / next disc", "Set CD Button first"},
        {"Halte", "dann drücke:", "Titel zurück / weiter", "Mischen / wiederholen", "CD zurück / weiter", "CD-Taste festlegen"},
        {"Maintenez", "puis appuyez :", "Titre préc. / suiv.", "Aléatoire / répéter", "CD préc. / suiv.", "Assignez la touche CD"},
        {"Tieni premuto", "poi premi:", "Brano prec. / succ.", "Casuale / ripeti", "CD prec. / succ.", "Imposta il tasto CD"},
        {"Mantén", "y pulsa:", "Pista ant. / sig.", "Aleatorio / repetir", "CD ant. / sig.", "Asigna el botón de CD"},
        {"Pidä", "ja paina:", "Edell. / seur. kappale", "Sekoita / toista", "Edell. / seur. CD", "Valitse CD-painike"}
    };
    if (!window || !g_pPrimarySurface || !g_pOverlaySurface || !g_pFontItemBold) return false;
    RECT panel = {316, 122, 632, 250};
    g_nDialogExtent = panel.right - panel.left;
    MoveWindow(window, panel.left, panel.top, g_nDialogExtent, panel.bottom - panel.top, FALSE);
    rr95_wide_menu_text(window, &panel, DT_RIGHT, 0);
    InvalidateWindowArea(NULL, g_pOverlaySurface, &panel);
    HDC dc;
    if (IDirectDrawSurface_GetDC(g_pPrimarySurface, &dc)) {
        rr95_wide_menu_clear();
        return false;
    }
    int saved = SaveDC(dc);
    SelectObject(dc, g_pFontItemBold);
    SetBkMode(dc, TRANSPARENT);
    unsigned language = rr_display_language();
    if (language >= 6) language = 0;
    char labels[6][64];
    for (unsigned i = 0; i < 6; ++i) rr_display_ansi(words[language][i], labels[i], sizeof labels[i]);

    bool keyboard = !help_uses_pad();
    uint8_t modifier = rr95_cd_binding(keyboard ? RR95_CD_KEYBOARD : pad_slot());
    uint8_t directions[6];
    help_directions(keyboard, modifier, directions);
    int x = panel.left + 8, y = panel.top + 8, right = panel.right - 8;
    if (modifier) {
        SIZE prefix = {0};
        GetTextExtentPoint32A(dc, labels[0], (int)strlen(labels[0]), &prefix);
        int left = x + prefix.cx + 6;
        int badge = rr95_gamepad_glyphs_width(modifier, keyboard, current_pad.type, 20);
        if (!badge || (!keyboard && modifier >= 0x25 && modifier <= 0x2a)) badge = 56;
        if (badge > 62) badge = 62;
        help_line(dc, labels[0], (RECT){x, y, left, y + 24}, DT_LEFT);
        help_badge(dc, (RECT){left, y, left + badge, y + 24}, modifier, keyboard);
        help_line(dc, labels[1], (RECT){left + badge + 6, y, right, y + 24}, DT_LEFT);
    } else help_line(dc, labels[5], (RECT){x, y, right, y + 24}, DT_LEFT);
    y += 30;
    for (int row = 0; row < 3; ++row, y += 27) {
        help_badge(dc, (RECT){x, y, x + 53, y + 24}, directions[row * 2], keyboard);
        help_line(dc, "/", (RECT){x + 53, y, x + 65, y + 24}, DT_CENTER);
        help_badge(dc, (RECT){x + 65, y, x + 118, y + 24}, directions[row * 2 + 1], keyboard);
        help_line(dc, labels[row + 2], (RECT){x + 126, y, right, y + 24}, DT_LEFT);
    }
    if (saved) RestoreDC(dc, saved);
    IDirectDrawSurface_ReleaseDC(g_pPrimarySurface, dc);
    rr95_wide_menu_clear();
    return true;
}

void rr95_cd_player_draw(void *window, void *context, uint32_t color)
{
    RECT rect;
    if (!context || !GetWindowRect(window, &rect)) return;
    /* Keep both glyphs and their highlight inside the rectangle the popup restores. */
    RRRect key = {rect.right - 108, rect.top + 3, 54, GLYPH_HEIGHT};
    RRRect pad = {rect.right - 54, key.y, 50, key.height};
    HDC dc = context;
    int saved = SaveDC(dc);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, color);
    if (phase == CAPTURE) {
        RRRect bar = {key.x, rect.top + 1, 104, 28};
        rr95_sharp_text_glyph(dc, &bar, 0, RGB(64, 64, 22), paint_waiting);
        rr95_sharp_text_glyph(dc, &bar, 1, RGB(225, 225, 128), paint_waiting);
    }
    draw_binding(dc, key, rr95_cd_binding(RR95_CD_KEYBOARD), true);
    draw_binding(dc, pad, rr95_cd_binding(pad_slot()), false);
    if (saved) RestoreDC(dc, saved);
}
