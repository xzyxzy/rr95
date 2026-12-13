#include "shim.h"
#include "../video/avi.h"
#include "../video/clip_clock.h"
#include "../video/video_decoder.h"
#include "../video/mp4.h"
#include "../features/anniversary_videos.h"
#include "../features/showroom_videos.h"
#include "../features/jessie_video_audio.h"
#include "../features/sound_mix.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <mmsystem.h>
#include <digitalv.h>
#include <mciavi.h>

enum { MAX_DEVICES = 8, MAX_FILE_BYTES = 256 * 1024 * 1024 };

typedef enum Mode { MODE_STOPPED, MODE_PLAYING, MODE_PAUSED } Mode;

typedef struct Device {
    bool used;
    MCIDEVICEID id;
    char alias[MAX_PATH];
    char name[64];
    bool element;
    bool showroom;
    uint8_t *file;
    RRAvi avi;
    RRVideoDecoder *decoder;
    RRMP4 *mp4;
    uint32_t display_width, display_height;
    uint32_t *cropped;
    int64_t decoded;
    uint64_t decoded_us;
    uint32_t bad_frames;
    RRSound *sound;
    RRJessieAudio *jessie_audio;
    RRSoundFormat sound_format;
    uint32_t sound_frame_bytes;
    uint64_t sound_us;
    bool audio_on;
    bool video_on;
    HWND window;
    HWND parent;
    RECT source;
    RECT destination;
    Mode mode;
    uint32_t position;
    uint32_t to;
    uint32_t time_format;
    RRClipClock clock;
    HWND notify;
    bool notify_pending;
    bool shown_dirty;
    uint64_t played_at_ms;
    uint32_t frames_presented;
    uint64_t shown_generation;
} Device;

static Device devices[MAX_DEVICES];
static Device *overlay_owner;
static uint64_t picture_generation;

static void restore_mp4_audio(Device *device, uint64_t at_us);

static uint64_t now_ms(void)
{
    return g_shim.platform_api->ticks_ms(g_shim.platform);
}

static Device *find_device(MCIDEVICEID id)
{
    for (int i = 0; i < MAX_DEVICES; ++i) {
        if (devices[i].used && devices[i].id == id) {
            return &devices[i];
        }
    }
    return NULL;
}

static Device *find_alias(const char *alias)
{
    for (int i = 0; i < MAX_DEVICES; ++i) {
        if (devices[i].used && !_stricmp(devices[i].alias, alias)) {
            return &devices[i];
        }
    }
    return NULL;
}

static Device *new_device(void)
{
    for (MCIDEVICEID id = 1; id <= MAX_DEVICES; ++id) {
        if (find_device(id)) {
            continue;
        }
        for (int i = 0; i < MAX_DEVICES; ++i) {
            if (!devices[i].used) {
                memset(&devices[i], 0, sizeof devices[i]);
                devices[i].used = true;
                devices[i].id = id;
                devices[i].decoded = -1;
                devices[i].audio_on = true;
                devices[i].video_on = true;
                devices[i].time_format = MCI_FORMAT_FRAMES;
                return &devices[i];
            }
        }
    }
    return NULL;
}

static void post_notify(Device *device, HWND target, WPARAM code)
{
    if (!target) {
        return;
    }
    shim_trace("MCI device %u notifies 0x%x to %p", device->id, (unsigned)code, target);
    if (!shim_window_post(target, MM_MCINOTIFY, code, device->id)) {
        shim_log("MCI device %u: the notify window %p is gone, notification 0x%x dropped", device->id, target,
                 (unsigned)code);
    }
}

static HWND notify_window(DWORD_PTR callback)
{
    return shim_window_from_word((WORD)(callback & 0xffff));
}

static void end_pending(Device *device, WPARAM code)
{
    if (device->notify_pending) {
        device->notify_pending = false;
        post_notify(device, device->notify, code);
    }
}

static void notify_now(Device *device, DWORD flags, DWORD_PTR param)
{
    if ((flags & MCI_NOTIFY) && param) {
        post_notify(device, notify_window(*(const DWORD_PTR *)param), MCI_NOTIFY_SUCCESSFUL);
    }
}

static uint32_t video_width(const Device *device)
{
    return device->mp4 ? rr_mp4_info(device->mp4)->width : rr_video_decoder_width(device->decoder);
}

static uint32_t video_height(const Device *device)
{
    return device->mp4 ? rr_mp4_info(device->mp4)->height : rr_video_decoder_height(device->decoder);
}

bool shim_mci_display_aspect(unsigned int id, uint32_t *width, uint32_t *height)
{
    Device *device = find_device(id);
    if (!device || !device->element || !width || !height) return false;
    *width = device->display_width;
    *height = device->display_height;
    return *width && *height;
}

bool shim_mci_clip_playing(void)
{
    return overlay_owner && !overlay_owner->showroom;
}

bool shim_mci_showroom(unsigned int id)
{
    Device *device = find_device(id);
    return device && device->element && device->showroom;
}

static uint32_t frame_count(const Device *device)
{
    return device->mp4 ? rr_mp4_info(device->mp4)->frames : device->avi.video.count;
}

static uint64_t frame_us(const Device *device, uint32_t frame)
{
    if (device->mp4) {
        const RRMP4Info *info = rr_mp4_info(device->mp4);
        return frame >= info->frames ? info->duration_us : rr_avi_frame_start_us(frame, info->scale, info->rate);
    }
    return rr_avi_frame_start_us(frame, device->avi.video.scale, device->avi.video.rate);
}

static uint32_t frame_at_us(const Device *device, uint64_t time)
{
    if (device->mp4) {
        const RRMP4Info *info = rr_mp4_info(device->mp4);
        return time >= info->duration_us ? info->frames : rr_avi_frame_at_us(time, info->scale, info->rate);
    }
    return rr_avi_frame_at_us(time, device->avi.video.scale, device->avi.video.rate);
}

static void clear_overlay(Device *device)
{
    if (overlay_owner != device) {
        return;
    }
    overlay_owner = NULL;
    if (g_shim.renderer) {
        if (device->showroom) g_shim.renderer_api->overlay_hold(g_shim.renderer);
        else g_shim.renderer_api->overlay_set(g_shim.renderer, NULL, 0, 0, NULL);
        shim_mark_display_dirty();
        shim_present_if_dirty();
    }
}

static bool display_origin(Device *device, POINT *origin)
{
    HWND window = device->window ? device->window : device->parent;
    if (!window) {
        origin->x = origin->y = 0;
        return true;
    }
    return shim_window_screen_origin(window, origin);
}

static void show_picture(Device *device)
{
    POINT origin;
    if (!device->element || device->decoded < 0 || !device->video_on || !display_origin(device, &origin)) {
        clear_overlay(device);
        return;
    }
    if (!g_shim.renderer) {
        return;
    }
    if (overlay_owner == device && device->shown_generation == picture_generation && !device->shown_dirty) {
        return;
    }
    uint32_t width = video_width(device);
    uint32_t height = video_height(device);
    const uint32_t *picture = device->mp4 ? rr_mp4_picture(device->mp4) : rr_video_decoder_picture(device->decoder);
    RECT source = device->source;
    if (source.left < 0) source.left = 0;
    if (source.top < 0) source.top = 0;
    if (source.right <= 0 || (uint32_t)(source.left + source.right) > width) source.right = (LONG)width - source.left;
    if (source.bottom <= 0 || (uint32_t)(source.top + source.bottom) > height) source.bottom = (LONG)height - source.top;
    if (source.right <= 0 || source.bottom <= 0 || device->destination.right <= 0 || device->destination.bottom <= 0) {
        clear_overlay(device);
        return;
    }
    const uint32_t *pixels = picture;
    if ((uint32_t)source.right != width || (uint32_t)source.bottom != height) {
        for (LONG y = 0; y < source.bottom; ++y) {
            memcpy(device->cropped + (size_t)y * source.right,
                   picture + (size_t)(source.top + y) * width + source.left, (size_t)source.right * 4);
        }
        pixels = device->cropped;
    }
    RRRect dst = {origin.x + device->destination.left, origin.y + device->destination.top,
                  (uint32_t)device->destination.right, (uint32_t)device->destination.bottom};
    RRStatus status = g_shim.renderer_api->overlay_set_smooth(g_shim.renderer, device->mp4 != NULL);
    if (status == RR_OK) status = g_shim.renderer_api->overlay_set_fill(g_shim.renderer,
                                                                      rr95_videos_enabled() && !device->showroom);
    if (status == RR_OK) status = g_shim.renderer_api->overlay_set_menu(g_shim.renderer, device->showroom);
    if (status == RR_OK) status = g_shim.renderer_api->overlay_set(g_shim.renderer, pixels, (uint32_t)source.right,
                                                                  (uint32_t)source.bottom, &dst);
    if (status != RR_OK) {
        static int reported;
        if (reported++ < 3) {
            shim_log("MCI device %u: overlay failed: %s", device->id, g_shim.renderer_api->last_error(g_shim.renderer));
        }
        return;
    }
    overlay_owner = device;
    device->shown_generation = picture_generation;
    device->shown_dirty = false;
    ++device->frames_presented;
    shim_mark_display_dirty();
    shim_present_if_dirty();
}

static bool decode_mp4_at(Device *device, uint32_t frame, uint64_t time)
{
    char error[160];
    uint64_t before = rr_mp4_picture_us(device->mp4);
    if (!rr_mp4_decode_at(device->mp4, time, error, sizeof error)) {
        if (!device->bad_frames++) shim_log("MCI device %u: %s: %s", device->id, device->name, error);
        return false;
    }
    if (device->decoded < 0 || rr_mp4_picture_us(device->mp4) != before) ++picture_generation;
    device->decoded = frame;
    device->decoded_us = time;
    return true;
}

static void decode_to(Device *device, uint32_t frame)
{
    uint32_t count = frame_count(device);
    if (frame >= count) {
        frame = count - 1;
    }
    if (device->mp4) {
        decode_mp4_at(device, frame, frame_us(device, frame));
        return;
    }
    if ((int64_t)frame == device->decoded) {
        return;
    }
    if ((int64_t)frame < device->decoded) {
        device->decoded = -1;
    }
    while (device->decoded < (int64_t)frame) {
        uint32_t next = (uint32_t)(device->decoded + 1);
        const RRAviChunk *chunk = &device->avi.video.chunks[next];
        if (!rr_video_decoder_decode(device->decoder, device->file + chunk->offset, chunk->size)) {
            if (!device->bad_frames++) {
                shim_log("MCI device %u: %s frame %u (%u bytes) did not decode; the picture keeps the last good frame",
                         device->id, device->name, next, chunk->size);
            }
        }
        device->decoded = next;
    }
    ++picture_generation;
    shim_trace("MCI device %u: %s frame %u", device->id, device->name, frame);
}

static void stop_sound(Device *device)
{
    if (device->sound) {
        rr_sound_stop(device->sound);
    }
}

static void start_sound(Device *device, uint64_t at_us)
{
    if (device->jessie_audio && !rr95_jessie_audio_wait(device->jessie_audio, at_us))
        restore_mp4_audio(device, at_us);
    if (!device->sound) {
        return;
    }
    uint64_t frame = at_us * device->sound_format.rate / 1000000u;
    uint64_t offset = frame * device->sound_frame_bytes;
    if (offset >= rr_sound_bytes(device->sound)) {
        return;
    }
    rr_sound_set_volume(device->sound, device->audio_on ? rr95_movie_volume() : RR_VOLUME_MIN);
    rr_sound_set_position(device->sound, (uint32_t)offset);
    rr_sound_play(device->sound, false);
}

static void feed_audio(Device *device, uint64_t now)
{
    bool looping = false;
    if (!device->sound || !rr_sound_playing(device->sound, &looping)) {
        rr_clip_clock_forget_audio(&device->clock);
        return;
    }
    uint32_t play = 0, write = 0;
    rr_sound_position(device->sound, &play, &write);
    uint64_t us = (uint64_t)(play / device->sound_frame_bytes) * 1000000u / device->sound_format.rate;
    uint32_t before = device->clock.resyncs;
    uint64_t video_us = rr_clip_clock_us(&device->clock, now);
    rr_clip_clock_audio(&device->clock, now, us);
    if (device->clock.resyncs != before) {
        shim_trace("MCI device %u: picture moved %+lld ms to the sound at %llu ms", device->id,
                   (long long)((int64_t)us - (int64_t)video_us) / 1000, (unsigned long long)(us / 1000));
    }
}

static uint64_t sound_position_us(Device *device)
{
    bool looping = false;
    if (!device->sound || !rr_sound_playing(device->sound, &looping)) {
        return device->sound ? device->sound_us : 0;
    }
    uint32_t play = 0, write = 0;
    rr_sound_position(device->sound, &play, &write);
    return (uint64_t)(play / device->sound_frame_bytes) * 1000000u / device->sound_format.rate;
}

static void finish(Device *device, WPARAM code)
{
    uint64_t now = now_ms();
    uint64_t audio_at = sound_position_us(device);
    device->mode = MODE_STOPPED;
    stop_sound(device);
    shim_log("MCI device %u: %s %s at frame %u of %u, game time %llu ms, after %llu ms (video %llu ms, audio %llu ms, "
             "sound at %llu ms, %u frames presented, %u audio resyncs)",
             device->id, device->name, code == MCI_NOTIFY_SUCCESSFUL ? "finished" : "ended early", device->position,
             frame_count(device), (unsigned long long)(now - g_shim.start_ms),
             (unsigned long long)(now - device->played_at_ms),
             (unsigned long long)(frame_us(device, frame_count(device)) / 1000),
             (unsigned long long)(device->sound_us / 1000), (unsigned long long)(audio_at / 1000),
             device->frames_presented, device->clock.resyncs);
    bool audio_done = false, audio_failed = false;
    size_t audio_ready = device->jessie_audio ? rr95_jessie_audio_ready(device->jessie_audio, &audio_done, &audio_failed)
                       : device->mp4 ? rr_mp4_audio_ready(device->mp4, &audio_done, &audio_failed) : 0;
    if (audio_failed && device->sound_frame_bytes)
        shim_log("MCI device %u: the sound of %s stopped decoding at %llu ms", device->id, device->name,
                 (unsigned long long)((uint64_t)(audio_ready / device->sound_frame_bytes) * 1000u / device->sound_format.rate));
    end_pending(device, code);
}

static void advance(Device *device)
{
    uint64_t now = now_ms();
    if (shim_window_close_pending()) {
        shim_log("MCI device %u: the window is closing, so %s stops here", device->id, device->name);
        device->position = (uint32_t)(device->decoded < 0 ? 0 : device->decoded);
        finish(device, MCI_NOTIFY_ABORTED);
        return;
    }
    if (device->jessie_audio) {
        bool failed = false;
        rr95_jessie_audio_ready(device->jessie_audio, NULL, &failed);
        if (failed) restore_mp4_audio(device, rr_clip_clock_us(&device->clock, now));
    }
    feed_audio(device, now);
    uint64_t clip_us = rr_clip_clock_us(&device->clock, now);
    uint32_t frame = frame_at_us(device, clip_us);
    if (frame >= device->to) {
        if (device->mp4) {
            uint64_t last_us = frame_us(device, device->to - 1);
            if (last_us < device->decoded_us) last_us = device->decoded_us;
            if (!decode_mp4_at(device, device->to - 1, last_us)) {
                finish(device, MCI_NOTIFY_FAILURE);
                return;
            }
        } else decode_to(device, device->to - 1);
        device->position = device->to;
        show_picture(device);
        finish(device, MCI_NOTIFY_SUCCESSFUL);
        return;
    }
    if ((int64_t)frame < device->decoded) {
        frame = (uint32_t)device->decoded;
    }
    device->position = frame;
    if (device->mp4) {
        /* Audio corrections can move the clock back within the current frame.
         * Only an explicit seek/replay may rewind the streaming decoder. */
        if (clip_us < device->decoded_us) clip_us = device->decoded_us;
        if (!decode_mp4_at(device, frame, clip_us)) finish(device, MCI_NOTIFY_FAILURE);
    } else decode_to(device, frame);
}

void shim_mci_pump(void)
{
    for (int i = 0; i < MAX_DEVICES; ++i) {
        Device *device = &devices[i];
        if (!device->used || !device->element) {
            continue;
        }
        if (device->mode == MODE_PLAYING) {
            advance(device);
        }
        if (device->used) {
            show_picture(device);
        }
    }
}

static void release_media(Device *device)
{
    if (device->sound) rr_sound_stop(device->sound);
    rr95_jessie_audio_close(device->jessie_audio);
    device->jessie_audio = NULL;
    rr_mp4_close(device->mp4);
    device->mp4 = NULL;
    if (device->sound) {
        rr_sound_release(device->sound);
        device->sound = NULL;
    }
    rr_video_decoder_close(device->decoder);
    device->decoder = NULL;
    rr_avi_free(&device->avi);
    free(device->file);
    device->file = NULL;
    free(device->cropped);
    device->cropped = NULL;
    device->decoded = -1;
}

static void release_device(Device *device)
{
    clear_overlay(device);
    release_media(device);
    memset(device, 0, sizeof *device);
}

static const char *base_name(const char *path)
{
    const char *name = path;
    for (const char *p = path; *p; ++p) {
        if (*p == '/' || *p == '\\') {
            name = p + 1;
        }
    }
    return name;
}

static MCIERROR read_file(const char *path, uint8_t **out, size_t *out_size)
{
    FILE *file = fopen(path, "rb");
    if (!file) {
        return MCIERR_FILE_NOT_FOUND;
    }
    MCIERROR result = MCIERR_INVALID_FILE;
    long size = -1;
    if (!fseek(file, 0, SEEK_END)) {
        size = ftell(file);
    }
    if (size > 0 && size <= MAX_FILE_BYTES && !fseek(file, 0, SEEK_SET)) {
        uint8_t *data = malloc((size_t)size);
        if (!data) {
            result = MCIERR_OUT_OF_MEMORY;
        } else if (fread(data, 1, (size_t)size, file) == (size_t)size) {
            *out = data;
            *out_size = (size_t)size;
            result = 0;
        } else {
            free(data);
        }
    }
    fclose(file);
    return result;
}

static bool create_sound(Device *device, const RRSoundFormat *format, size_t bytes)
{
    RRMixer *mixer = shim_audio_mixer();
    uint32_t frame_bytes = (uint32_t)format->channels * format->bits / 8;
    if (!mixer || !bytes || !frame_bytes || bytes > UINT32_MAX) return false;
    device->sound = rr_sound_create(mixer, format, (uint32_t)bytes);
    if (device->sound) {
        device->sound_format = *format;
        device->sound_frame_bytes = frame_bytes;
        device->sound_us = (uint64_t)(bytes / frame_bytes) * 1000000u / format->rate;
    }
    return device->sound != NULL;
}

static void install_audio(Device *device, const RRSoundFormat *format, const uint8_t *pcm, size_t bytes)
{
    if (pcm && create_sound(device, format, bytes)) memcpy(rr_sound_data(device->sound), pcm, bytes);
}

static void load_audio(Device *device)
{
    const RRAviStream *audio = &device->avi.audio;
    if (!audio->present || !audio->count) {
        return;
    }
    uint8_t *packed = malloc(audio->bytes ? (size_t)audio->bytes : 1);
    if (!packed) {
        shim_log("MCI device %u: out of memory for the audio of %s; it plays silent", device->id, device->name);
        return;
    }
    size_t used = 0;
    for (uint32_t i = 0; i < audio->count; ++i) {
        memcpy(packed + used, device->file + audio->chunks[i].offset, audio->chunks[i].size);
        used += audio->chunks[i].size;
    }
    char error[160];
    uint8_t *pcm = NULL;
    size_t pcm_bytes = 0;
    RRSoundFormat format;
    bool decoded = rr_audio_decode_track(audio->format, audio->format_size, packed, used, &format, &pcm, &pcm_bytes,
                                         error, sizeof error);
    free(packed);
    if (!decoded) {
        shim_log("MCI device %u: the audio of %s cannot be decoded (%s); it plays silent", device->id, device->name,
                 error);
        return;
    }
    install_audio(device, &format, pcm, pcm_bytes);
    free(pcm);
    uint16_t tag = audio->format_size >= 2 ? (uint16_t)(audio->format[0] | (audio->format[1] << 8)) : 0;
    shim_log("MCI device %u: audio format 0x%04x decoded to %u Hz, %u channels, %u bits, %llu ms", device->id, tag,
             (unsigned)format.rate, format.channels, format.bits, (unsigned long long)(device->sound_us / 1000));
}

static MCIERROR open_avi(Device *device, const char *path)
{
    snprintf(device->name, sizeof device->name, "%.63s", base_name(path));
    size_t size = 0;
    MCIERROR result = read_file(path, &device->file, &size);
    if (result) {
        shim_log("MCI: cannot read %s (MCI error %lu)", path, (unsigned long)result);
        return result;
    }
    char error[160];
    if (!rr_avi_parse(device->file, size, &device->avi, error, sizeof error)) {
        shim_log("MCI: %s is not a playable AVI: %s", path, error);
        return MCIERR_INVALID_FILE;
    }
    device->decoder = rr_video_decoder_open(device->avi.video.format, device->avi.video.format_size, error,
                                            sizeof error);
    if (!device->decoder) {
        shim_log("MCI: %s: %s", path, error);
        return MCIERR_INVALID_FILE;
    }
    uint32_t width = rr_video_decoder_width(device->decoder);
    uint32_t height = rr_video_decoder_height(device->decoder);
    device->cropped = calloc((size_t)width * height, 4);
    if (!device->cropped) {
        return MCIERR_OUT_OF_MEMORY;
    }
    SetRect(&device->source, 0, 0, (int)width, (int)height);
    device->destination = device->source;
    device->to = frame_count(device);
    shim_log("MCI device %u: opened %s: %ux%u, %s, %u frames at %u/%u fps (%llu ms)%s", device->id, path, width,
             height, rr_video_decoder_describe(device->decoder), frame_count(device), device->avi.video.rate,
             device->avi.video.scale, (unsigned long long)(frame_us(device, frame_count(device)) / 1000),
             device->avi.truncated ? ", file cut short" : "");
    load_audio(device);
    decode_to(device, 0);
    return 0;
}

static bool load_mp4_audio(Device *device, char *error, size_t size)
{
    size_t bytes = 0;
    RRSoundFormat format = {0};
    if (!rr_mp4_audio_format(device->mp4, &format, &bytes, error, size)) return false;
    if (bytes && create_sound(device, &format, bytes))
        rr_mp4_audio_stream(device->mp4, rr_sound_data(device->sound));
    return true;
}

static void discard_jessie_audio(Device *device)
{
    stop_sound(device);
    rr95_jessie_audio_close(device->jessie_audio);
    device->jessie_audio = NULL;
    if (device->sound) rr_sound_release(device->sound);
    device->sound = NULL;
    device->sound_us = device->sound_frame_bytes = 0;
}

static void restore_mp4_audio(Device *device, uint64_t at_us)
{
    discard_jessie_audio(device);
    char error[160];
    shim_log("MCI device %u: HQ Jessie audio unavailable; restoring the embedded soundtrack", device->id);
    if (!load_mp4_audio(device, error, sizeof error)) shim_log("MCI: %s: %s", device->name, error);
    if (device->sound) {
        /* A late fallback needs PCM at the current time, not just an AAC format. */
        uint64_t wanted_us = at_us + 50000, end_us = frame_us(device, frame_count(device));
        if (wanted_us > end_us) wanted_us = end_us;
        uint64_t wanted = wanted_us * device->sound_format.rate / 1000000u * device->sound_frame_bytes;
        uint64_t until = GetTickCount64() + 10000;
        bool done = false, failed = false;
        size_t ready = rr_mp4_audio_ready(device->mp4, &done, &failed);
        while (ready < wanted && !done && GetTickCount64() < until) {
            SleepEx(1, FALSE);
            ready = rr_mp4_audio_ready(device->mp4, &done, &failed);
        }
        if (ready < wanted || failed) shim_log("MCI device %u: embedded Jessie audio could not catch up", device->id);
    }
    if (device->mode == MODE_PLAYING) start_sound(device, at_us);
}

static MCIERROR open_mp4(Device *device, const char *path)
{
    FILE *file = fopen(path, "rb");
    if (!file) return MCIERR_FILE_NOT_FOUND;
    fclose(file);
    char error[160];
    snprintf(device->name, sizeof device->name, "%.63s", base_name(path));
    device->mp4 = rr_mp4_open(path, error, sizeof error);
    if (!device->mp4) {
        shim_log("MCI: %s: %s", path, error);
        return MCIERR_INVALID_FILE;
    }
    const RRMP4Info *info = rr_mp4_info(device->mp4);
    size_t bytes = 0;
    RRSoundFormat format = {0};
    device->jessie_audio = rr95_jessie_audio_open(path, info->duration_us, &format, &bytes);
    if (device->jessie_audio && (!create_sound(device, &format, bytes) ||
        !rr95_jessie_audio_stream(device->jessie_audio, rr_sound_data(device->sound)))) {
        discard_jessie_audio(device);
        shim_log("MCI device %u: HQ Jessie audio could not start; using the embedded soundtrack", device->id);
    }
    /* Leave the AAC worker dormant during replacement, available for fallback. */
    if (!device->jessie_audio && !load_mp4_audio(device, error, sizeof error)) {
        shim_log("MCI: %s: %s", path, error);
        return MCIERR_INVALID_FILE;
    }
    if (device->jessie_audio)
        shim_log("MCI device %u: Jessie uses P_JESSIE.rrm stereo, 810 ms delay, 1000/1001 speed", device->id);
    device->cropped = malloc((size_t)info->width * info->height * 4);
    if (!device->cropped) return MCIERR_OUT_OF_MEMORY;
    SetRect(&device->source, 0, 0, (int)info->width, (int)info->height);
    device->destination = device->source;
    device->to = info->frames;
    shim_log("MCI device %u: opened %s: %ux%u, H.264 MP4, %u frames at %u/%u fps (%llu ms), %s %u Hz %u channels",
             device->id, path, info->width, info->height, info->frames, info->rate, info->scale,
             (unsigned long long)(info->duration_us / 1000), device->jessie_audio ? "HQ MP3" : "AAC",
             (unsigned)device->sound_format.rate, (unsigned)device->sound_format.channels);
    decode_to(device, 0);
    return 0;
}

static MCIERROR open_element(Device *device, const char *requested)
{
    char path[MAX_PATH];
    MCIERROR result = MCIERR_FILE_NOT_FOUND;
    const char *bike = rr95_showroom_enabled() ? rr95_showroom_bike(requested, g_shim.data_directory) : NULL;
    device->showroom = bike != NULL;
    for (unsigned index = 0; bike ? rr95_showroom_candidate(requested, bike, index, path, sizeof path)
                                  : rr95_videos_candidate(requested, index, path, sizeof path); ++index) {
        const char *ext = strrchr(path, '.');
        result = ext && !_stricmp(ext, ".mp4") ? open_mp4(device, path) : open_avi(device, path);
        if (!result) {
            RRRect source;
            rr95_videos_source(path, video_width(device), video_height(device), &source);
            SetRect(&device->source, source.x, source.y, (int)source.width, (int)source.height);
            device->display_width = source.width;
            device->display_height = source.height;
            if (device->showroom) {
                RRRect destination;
                if (rr95_showroom_fit(source.width, source.height, &destination))
                    SetRect(&device->destination, destination.x, destination.y,
                            (int)destination.width, (int)destination.height);
            }
            if (index) shim_log("videos: %s uses fallback %s", requested, path);
            return 0;
        }
        release_media(device);
        if (strcmp(requested, path)) shim_log("videos: %s unavailable (MCI error %lu), trying the next version",
                                            path, (unsigned long)result);
    }
    return result;
}

static MCIERROR command_open(DWORD flags, MCI_DGV_OPEN_PARMSA *open)
{
    if (!open) {
        return MCIERR_NULL_PARAMETER_BLOCK;
    }
    if (flags & (MCI_OPEN_TYPE_ID | MCI_OPEN_ELEMENT_ID)) {
        shim_not_implemented("mciSendCommandA", "MCI_OPEN by device type or element id");
        return MCIERR_UNSUPPORTED_FUNCTION;
    }
    if ((flags & MCI_OPEN_TYPE) && (!open->lpstrDeviceType || _stricmp(open->lpstrDeviceType, "avivideo"))) {
        shim_log("MCI_OPEN: device type \"%s\" is not supported; only avivideo is",
                 open->lpstrDeviceType ? open->lpstrDeviceType : "");
        return MCIERR_DEVICE_NOT_INSTALLED;
    }
    const char *element = (flags & MCI_OPEN_ELEMENT) ? open->lpstrElementName : NULL;
    if (!element && !(flags & MCI_OPEN_TYPE)) {
        return MCIERR_MISSING_PARAMETER;
    }
    if (element && !(flags & MCI_OPEN_TYPE)) {
        const char *dot = strrchr(element, '.');
        if (!dot || (_stricmp(dot, ".avi") && _stricmp(dot, ".mp4"))) {
            shim_log("MCI_OPEN: %s is not an .avi or .mp4 file", element);
            return MCIERR_EXTENSION_NOT_FOUND;
        }
    }
    const char *alias = (flags & MCI_OPEN_ALIAS) && open->lpstrAlias ? open->lpstrAlias
                      : element ? element : "avivideo";
    Device *existing = find_alias(alias);
    if (existing) {
        if (!element && !existing->element) {
            shim_log("MCI_OPEN: avivideo is still open as device %u from an earlier clip; reusing it", existing->id);
            open->wDeviceID = existing->id;
            return 0;
        }
        return MCIERR_DUPLICATE_ALIAS;
    }
    Device *device = new_device();
    if (!device) {
        return MCIERR_OUT_OF_MEMORY;
    }
    snprintf(device->alias, sizeof device->alias, "%s", alias);
    if (element) {
        device->element = true;
        device->parent = (flags & MCI_DGV_OPEN_PARENT) ? open->hWndParent : NULL;
        MCIERROR result = open_element(device, element);
        if (result) {
            release_device(device);
            return result;
        }
    } else {
        snprintf(device->name, sizeof device->name, "avivideo");
        shim_trace("MCI device %u: avivideo driver open", device->id);
    }
    open->wDeviceID = device->id;
    return 0;
}

static MCIERROR command_play(Device *device, DWORD flags, MCI_PLAY_PARMS *play)
{
    if (flags & (MCI_WAIT | MCI_DGV_PLAY_REPEAT | MCI_DGV_PLAY_REVERSE | MCI_MCIAVI_PLAY_WINDOW | MCI_MCIAVI_PLAY_FULLSCREEN)) {
        char detail[80];
        snprintf(detail, sizeof detail, "MCI_PLAY flags 0x%lx (only MCI_NOTIFY, MCI_FROM and MCI_TO)", (unsigned long)flags);
        shim_not_implemented("mciSendCommandA", detail);
        return MCIERR_UNSUPPORTED_FUNCTION;
    }
    uint32_t count = frame_count(device);
    uint32_t from = device->position >= count ? 0 : device->position;
    uint32_t to = count;
    if ((flags & (MCI_FROM | MCI_TO)) && !play) {
        return MCIERR_NULL_PARAMETER_BLOCK;
    }
    if (flags & MCI_FROM) {
        from = device->time_format == MCI_FORMAT_MILLISECONDS
             ? frame_at_us(device, (uint64_t)play->dwFrom * 1000u)
             : (uint32_t)play->dwFrom;
    }
    if (flags & MCI_TO) {
        to = device->time_format == MCI_FORMAT_MILLISECONDS
           ? frame_at_us(device, (uint64_t)play->dwTo * 1000u)
           : (uint32_t)play->dwTo;
    }
    if (from > count || to > count || from > to) {
        return MCIERR_OUTOFRANGE;
    }
    if (device->notify_pending) {
        end_pending(device, MCI_NOTIFY_SUPERSEDED);
    }
    if (flags & MCI_NOTIFY) {
        device->notify = notify_window(play ? play->dwCallback : 0);
        device->notify_pending = device->notify != NULL;
        if (!device->notify) {
            shim_log("MCI device %u: MCI_PLAY notify window 0x%lx is not a window", device->id,
                     (unsigned long)(play ? play->dwCallback : 0));
        }
    }
    device->position = from;
    device->to = to;
    device->played_at_ms = now_ms();
    device->frames_presented = 0;
    if (from >= to) {
        finish(device, MCI_NOTIFY_SUCCESSFUL);
        return 0;
    }
    decode_to(device, from);
    rr_clip_clock_start(&device->clock, device->played_at_ms, frame_us(device, from));
    start_sound(device, frame_us(device, from));
    device->mode = MODE_PLAYING;
    shim_log("MCI device %u: playing %s from frame %u to %u at game time %llu ms%s", device->id, device->name, from, to,
             (unsigned long long)(device->played_at_ms - g_shim.start_ms),
             device->sound ? (device->audio_on ? " with sound" : " with its sound off") : " (no sound)");
    show_picture(device);
    return 0;
}

static MCIERROR command_status(Device *device, DWORD flags, MCI_DGV_STATUS_PARMSA *status)
{
    if (!status) {
        return MCIERR_NULL_PARAMETER_BLOCK;
    }
    if (!(flags & MCI_STATUS_ITEM)) {
        return MCIERR_MISSING_PARAMETER;
    }
    uint32_t count = frame_count(device);
    bool ms = device->time_format == MCI_FORMAT_MILLISECONDS;
    switch (status->dwItem) {
    case MCI_DGV_STATUS_HWND:
        status->dwReturn = (DWORD_PTR)(device->window ? device->window : device->parent);
        return 0;
    case MCI_STATUS_MODE:
        status->dwReturn = device->mode == MODE_PLAYING ? MCI_MODE_PLAY
                         : device->mode == MODE_PAUSED ? MCI_MODE_PAUSE : MCI_MODE_STOP;
        return 0;
    case MCI_STATUS_POSITION:
        status->dwReturn = ms ? (DWORD_PTR)(frame_us(device, device->position) / 1000) : device->position;
        return 0;
    case MCI_STATUS_LENGTH:
        status->dwReturn = ms ? (DWORD_PTR)(frame_us(device, count) / 1000) : count;
        return 0;
    case MCI_STATUS_NUMBER_OF_TRACKS:
    case MCI_STATUS_CURRENT_TRACK:
        status->dwReturn = 1;
        return 0;
    case MCI_STATUS_READY:
    case MCI_STATUS_MEDIA_PRESENT:
        status->dwReturn = TRUE;
        return 0;
    case MCI_STATUS_TIME_FORMAT:
        status->dwReturn = device->time_format;
        return 0;
    default: {
        char detail[64];
        snprintf(detail, sizeof detail, "MCI_STATUS item 0x%lx", (unsigned long)status->dwItem);
        shim_not_implemented("mciSendCommandA", detail);
        return MCIERR_UNSUPPORTED_FUNCTION;
    }
    }
}

static MCIERROR command_rect(Device *device, UINT message, DWORD flags, MCI_DGV_RECT_PARMS *rect)
{
    if (!rect) {
        return MCIERR_NULL_PARAMETER_BLOCK;
    }
    RECT natural;
    SetRect(&natural, 0, 0, (int)video_width(device), (int)video_height(device));
    if (message == MCI_WHERE) {
        if (flags & MCI_DGV_WHERE_SOURCE) {
            rect->rc = device->source;
        } else if (flags & MCI_DGV_WHERE_DESTINATION) {
            rect->rc = device->destination;
        } else {
            shim_not_implemented("mciSendCommandA", "MCI_WHERE other than source and destination");
            return MCIERR_UNSUPPORTED_FUNCTION;
        }
        return 0;
    }
    if (flags & (MCI_DGV_PUT_FRAME | MCI_DGV_PUT_VIDEO | MCI_DGV_PUT_WINDOW | MCI_DGV_PUT_CLIENT)) {
        shim_not_implemented("mciSendCommandA", "MCI_PUT other than source and destination");
        return MCIERR_UNSUPPORTED_FUNCTION;
    }
    RECT value = (flags & MCI_DGV_RECT) ? rect->rc : natural;
    if (value.right < 0 || value.bottom < 0) {
        return MCIERR_OUTOFRANGE;
    }
    if (flags & MCI_DGV_PUT_SOURCE) {
        device->source = value;
    } else if (flags & MCI_DGV_PUT_DESTINATION) {
        device->destination = value;
    } else {
        return MCIERR_MISSING_PARAMETER;
    }
    device->shown_dirty = true;
    shim_trace("MCI device %u: %s %ld,%ld %ldx%ld", device->id,
               (flags & MCI_DGV_PUT_SOURCE) ? "source" : "destination", value.left, value.top, value.right,
               value.bottom);
    show_picture(device);
    return 0;
}

static MCIERROR command_window(Device *device, DWORD flags, MCI_DGV_WINDOW_PARMSA *window)
{
    if (!window) {
        return MCIERR_NULL_PARAMETER_BLOCK;
    }
    if (flags & MCI_DGV_WINDOW_HWND) {
        device->window = window->hWnd == (HWND)MCI_DGV_WINDOW_DEFAULT ? NULL : window->hWnd;
        device->shown_dirty = true;
    }
    if (flags & MCI_DGV_WINDOW_STATE) {
        HWND target = device->window ? device->window : device->parent;
        if (target) {
            shim_window_show(target, window->nCmdShow);
        }
    }
    show_picture(device);
    return 0;
}

static MCIERROR command_set(Device *device, DWORD flags, MCI_DGV_SET_PARMS *set)
{
    if (!set) {
        return MCIERR_NULL_PARAMETER_BLOCK;
    }
    bool on = (flags & MCI_SET_ON) != 0, off = (flags & MCI_SET_OFF) != 0;
    if ((flags & (MCI_SET_AUDIO | MCI_SET_VIDEO)) && on == off) {
        return MCIERR_MISSING_PARAMETER;
    }
    if (flags & MCI_SET_TIME_FORMAT) {
        if (set->dwTimeFormat != MCI_FORMAT_FRAMES && set->dwTimeFormat != MCI_FORMAT_MILLISECONDS) {
            return MCIERR_BAD_TIME_FORMAT;
        }
        device->time_format = set->dwTimeFormat;
    }
    if (flags & MCI_SET_AUDIO) {
        device->audio_on = on;
        if (device->sound) {
            rr_sound_set_volume(device->sound, on ? rr95_movie_volume() : RR_VOLUME_MIN);
        }
        shim_log("MCI device %u: sound %s", device->id, on ? "on" : "off");
    }
    if (flags & MCI_SET_VIDEO) {
        device->video_on = on;
        device->shown_dirty = true;
        show_picture(device);
    }
    if (flags & ~(DWORD)(MCI_SET_TIME_FORMAT | MCI_SET_AUDIO | MCI_SET_VIDEO | MCI_SET_ON | MCI_SET_OFF |
                         MCI_NOTIFY | MCI_WAIT)) {
        shim_not_implemented("mciSendCommandA", "MCI_SET items other than time format, audio and video");
    }
    return 0;
}

static MCIERROR command_seek(Device *device, DWORD flags, MCI_SEEK_PARMS *seek)
{
    uint32_t count = frame_count(device);
    uint32_t target;
    if (flags & MCI_SEEK_TO_START) {
        target = 0;
    } else if (flags & MCI_SEEK_TO_END) {
        target = count;
    } else if ((flags & MCI_TO) && seek) {
        target = device->time_format == MCI_FORMAT_MILLISECONDS
               ? frame_at_us(device, (uint64_t)seek->dwTo * 1000u)
               : (uint32_t)seek->dwTo;
        if (target > count) {
            return MCIERR_OUTOFRANGE;
        }
    } else {
        return MCIERR_MISSING_PARAMETER;
    }
    if (device->mode != MODE_STOPPED) {
        device->mode = MODE_STOPPED;
        stop_sound(device);
        end_pending(device, MCI_NOTIFY_ABORTED);
    }
    device->position = target;
    decode_to(device, target);
    show_picture(device);
    return 0;
}

static MCIERROR element_command(Device *device, UINT message, DWORD flags, DWORD_PTR param)
{
    uint64_t now = now_ms();
    switch (message) {
    case MCI_PLAY:
        return command_play(device, flags, (MCI_PLAY_PARMS *)param);
    case MCI_STOP:
        if (device->mode != MODE_STOPPED) {
            device->mode = MODE_STOPPED;
            stop_sound(device);
            shim_log("MCI device %u: %s stopped at frame %u", device->id, device->name, device->position);
        }
        end_pending(device, MCI_NOTIFY_ABORTED);
        return 0;
    case MCI_PAUSE:
        if (device->mode == MODE_PLAYING) {
            device->mode = MODE_PAUSED;
            rr_clip_clock_pause(&device->clock, now);
            stop_sound(device);
        }
        end_pending(device, MCI_NOTIFY_ABORTED);
        return 0;
    case MCI_RESUME:
        if (device->mode == MODE_PAUSED) {
            rr_clip_clock_resume(&device->clock, now);
            start_sound(device, rr_clip_clock_us(&device->clock, now));
            device->mode = MODE_PLAYING;
        }
        if (flags & MCI_NOTIFY) {
            end_pending(device, MCI_NOTIFY_SUPERSEDED);
            device->notify = notify_window(param ? *(const DWORD_PTR *)param : 0);
            device->notify_pending = device->notify != NULL;
            if (device->mode != MODE_PLAYING) {
                end_pending(device, MCI_NOTIFY_SUCCESSFUL);
            }
        }
        return 0;
    case MCI_CUE:
        if (flags & MCI_DGV_CUE_INPUT) {
            return MCIERR_UNSUPPORTED_FUNCTION;
        }
        return 0;
    case MCI_SEEK:
        return command_seek(device, flags, (MCI_SEEK_PARMS *)param);
    case MCI_STATUS:
        return command_status(device, flags, (MCI_DGV_STATUS_PARMSA *)param);
    case MCI_WHERE:
    case MCI_PUT:
        return command_rect(device, message, flags, (MCI_DGV_RECT_PARMS *)param);
    case MCI_WINDOW:
        return command_window(device, flags, (MCI_DGV_WINDOW_PARMSA *)param);
    case MCI_SET:
        return command_set(device, flags, (MCI_DGV_SET_PARMS *)param);
    default: {
        char detail[64];
        snprintf(detail, sizeof detail, "MCI command 0x%x on a video", message);
        shim_not_implemented("mciSendCommandA", detail);
        return MCIERR_UNRECOGNIZED_COMMAND;
    }
    }
}

static MCIERROR close_device(Device *device)
{
    if (device->element) {
        if (device->mode != MODE_STOPPED) {
            device->mode = MODE_STOPPED;
            stop_sound(device);
        }
        end_pending(device, MCI_NOTIFY_ABORTED);
    }
    shim_trace("MCI device %u: closed %s", device->id, device->name);
    release_device(device);
    return 0;
}

static MCIERROR WINAPI shim_mciSendCommandA(MCIDEVICEID id, UINT message, DWORD_PTR flags, DWORD_PTR param)
{
    shim_trace("mciSendCommandA(%u, 0x%x, 0x%lx)", id, message, (unsigned long)flags);
    if (message == MCI_OPEN) {
        MCIERROR result = command_open((DWORD)flags, (MCI_DGV_OPEN_PARMSA *)param);
        if (!result) {
            Device *device = find_device(((MCI_DGV_OPEN_PARMSA *)param)->wDeviceID);
            if (device) {
                notify_now(device, (DWORD)flags, param);
            }
        }
        return result;
    }
    if (message == MCI_CLOSE && id == MCI_ALL_DEVICE_ID) {
        for (int i = 0; i < MAX_DEVICES; ++i) {
            if (devices[i].used) {
                close_device(&devices[i]);
            }
        }
        return 0;
    }
    Device *device = find_device(id);
    if (!device) {
        return MCIERR_INVALID_DEVICE_ID;
    }
    if (message == MCI_CLOSE) {
        HWND target = (flags & MCI_NOTIFY) && param ? notify_window(*(const DWORD_PTR *)param) : NULL;
        close_device(device);
        if (target) {
            shim_window_post(target, MM_MCINOTIFY, MCI_NOTIFY_SUCCESSFUL, id);
        }
        return 0;
    }
    if (!device->element) {
        char detail[64];
        snprintf(detail, sizeof detail, "MCI command 0x%x on the avivideo driver", message);
        shim_not_implemented("mciSendCommandA", detail);
        return MCIERR_UNSUPPORTED_FUNCTION;
    }
    MCIERROR result = element_command(device, message, (DWORD)flags, param);
    if (!result && message != MCI_PLAY && message != MCI_RESUME) {
        notify_now(device, (DWORD)flags, param);
    }
    return result;
}
SHIM_IMPORT(mciSendCommandA, 16);

static MCIDEVICEID WINAPI shim_mciGetDeviceIDA(LPCSTR name)
{
    Device *device = name ? find_alias(name) : NULL;
    return device ? device->id : 0;
}
SHIM_IMPORT(mciGetDeviceIDA, 4);

void shim_mci_shutdown(void)
{
    for (int i = 0; i < MAX_DEVICES; ++i) {
        if (devices[i].used) {
            release_device(&devices[i]);
        }
    }
    rr_mp4_shutdown();
}
