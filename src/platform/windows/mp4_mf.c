#define COBJMACROS
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mferror.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>

#include "../../video/mp4.h"

#define RELEASE(p) do { if (p) { IUnknown_Release((IUnknown *)(p)); (p) = NULL; } } while (0)
enum { MAX_DIMENSION = 4096, MAX_PCM = 128 * 1024 * 1024, MAX_HEADER = 16 * 1024 * 1024 };

typedef struct MFRuntime {
    HMODULE platform, reader;
    HRESULT (WINAPI *startup)(ULONG, DWORD);
    HRESULT (WINAPI *shutdown)(void);
    HRESULT (WINAPI *attributes)(IMFAttributes **, UINT32);
    HRESULT (WINAPI *media_type)(IMFMediaType **);
    HRESULT (WINAPI *from_url)(LPCWSTR, IMFAttributes *, IMFSourceReader **);
    HRESULT result;
    CO_MTA_USAGE_COOKIE apartment;
    volatile LONG users;
} MFRuntime;

static MFRuntime mf;
static INIT_ONCE mf_once = INIT_ONCE_STATIC_INIT;
static HANDLE warm_thread;

struct RRMP4 {
    IMFSourceReader *reader;
    WCHAR path[MAX_PATH];
    RRMP4Info info;
    uint32_t *picture, *next;
    int32_t stride;
    uint32_t frame_width, frame_height, offset_x, offset_y;
    uint64_t picture_us, next_us, requested_us;
    bool have_picture, have_next, eof, com, runtime;
    HANDLE audio_thread, audio_known, audio_go;
    volatile LONG audio_cancel, audio_ready, audio_done;
    HRESULT audio_result;
    RRSoundFormat audio_format;
    size_t audio_capacity;
    uint8_t *audio_target;
};

static bool fail(char *error, size_t size, const char *operation, HRESULT result)
{
    if (error && size) snprintf(error, size, "%s (0x%08lx)", operation, (unsigned long)result);
    return false;
}

static void unload(void)
{
    if (mf.apartment) CoDecrementMTAUsage(mf.apartment);
    if (mf.reader) FreeLibrary(mf.reader);
    if (mf.platform) FreeLibrary(mf.platform);
    memset(&mf, 0, sizeof mf);
}

/* The runtime stays loaded once started: decoders and their DLLs are reused by every later clip. */
static BOOL CALLBACK load(PINIT_ONCE once, PVOID parameter, PVOID *context)
{
    (void)once; (void)parameter; (void)context;
    {
        mf.platform = LoadLibraryExW(L"mfplat.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
        mf.reader = LoadLibraryExW(L"mfreadwrite.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (mf.platform && mf.reader) {
            mf.startup = (void *)GetProcAddress(mf.platform, "MFStartup");
            mf.shutdown = (void *)GetProcAddress(mf.platform, "MFShutdown");
            mf.attributes = (void *)GetProcAddress(mf.platform, "MFCreateAttributes");
            mf.media_type = (void *)GetProcAddress(mf.platform, "MFCreateMediaType");
            mf.from_url = (void *)GetProcAddress(mf.reader, "MFCreateSourceReaderFromURL");
        }
        if (!mf.startup || !mf.shutdown || !mf.attributes || !mf.media_type || !mf.from_url) {
            unload();
            mf.result = E_NOINTERFACE;
            return TRUE;
        }
        HRESULT hr = CoIncrementMTAUsage(&mf.apartment);
        if (SUCCEEDED(hr)) hr = mf.startup(MF_VERSION, MFSTARTUP_FULL);
        if (FAILED(hr)) {
            unload();
            mf.result = hr;
        }
    }
    return TRUE;
}

static bool acquire(char *error, size_t size)
{
    InitOnceExecuteOnce(&mf_once, load, NULL, NULL);
    if (FAILED(mf.result))
        return fail(error, size, mf.result == E_NOINTERFACE ? "Media Foundation unavailable" : "MFStartup", mf.result);
    InterlockedIncrement(&mf.users);
    return true;
}

static void release_runtime(void) { InterlockedDecrement(&mf.users); }

static HRESULT reader_open(const WCHAR *path, bool video, IMFSourceReader **out)
{
    IMFAttributes *attributes = NULL;
    HRESULT hr = mf.attributes(&attributes, 2);
    if (SUCCEEDED(hr) && video)
        hr = IMFAttributes_SetUINT32(attributes, &MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, TRUE);
    if (SUCCEEDED(hr)) hr = mf.from_url(path, attributes, out);
    RELEASE(attributes);
    if (SUCCEEDED(hr)) hr = IMFSourceReader_SetStreamSelection(*out, MF_SOURCE_READER_ALL_STREAMS, FALSE);
    if (SUCCEEDED(hr)) hr = IMFSourceReader_SetStreamSelection(*out,
        video ? MF_SOURCE_READER_FIRST_VIDEO_STREAM : MF_SOURCE_READER_FIRST_AUDIO_STREAM, TRUE);
    return hr;
}

static uint32_t be32(const uint8_t *p)
{
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

static uint64_t be64(const uint8_t *p) { return (uint64_t)be32(p) << 32 | be32(p + 4); }

static const uint8_t *box(const uint8_t *data, size_t size, const char *name, size_t *length)
{
    while (size >= 8) {
        uint64_t bytes = be32(data);
        size_t header = 8;
        if (bytes == 1) {
            if (size < 16) return NULL;
            bytes = be64(data + 8);
            header = 16;
        } else if (!bytes) bytes = size;
        if (bytes < header || bytes > size) return NULL;
        if (!memcmp(data + 4, name, 4)) {
            *length = (size_t)bytes - header;
            return data + header;
        }
        data += bytes;
        size -= (size_t)bytes;
    }
    return NULL;
}

/* The source reader exposes presentation duration, not video sample count.
 * Read only the bounded moov header for exact MCI frame limits and track duration.
 * All compressed sample data and decoding remain with Media Foundation. */
static void track_timing(const char *path, RRMP4Info *info)
{
    FILE *file = fopen(path, "rb");
    if (!file) return;
    uint8_t header[16], *data = NULL;
    size_t bytes = 0;
    while (fread(header, 1, 8, file) == 8) {
        uint64_t count = be32(header);
        size_t skip = 8;
        if (count == 1) {
            if (fread(header + 8, 1, 8, file) != 8) break;
            count = be64(header + 8);
            skip = 16;
        }
        if (count < skip) break;
        if (!memcmp(header + 4, "moov", 4)) {
            if (count - skip > MAX_HEADER) break;
            bytes = (size_t)count - skip;
            data = malloc(bytes);
            if (data && fread(data, 1, bytes, file) != bytes) { free(data); data = NULL; }
            break;
        }
        if (count - skip > INT64_MAX || _fseeki64(file, (int64_t)(count - skip), SEEK_CUR)) break;
    }
    fclose(file);
    if (!data) return;
    const uint8_t *cursor = data;
    size_t remaining = bytes, n;
    const uint8_t *track;
    while ((track = box(cursor, remaining, "trak", &n))) {
        const uint8_t *end = track + n;
        size_t m, h, s;
        const uint8_t *media = box(track, n, "mdia", &m);
        const uint8_t *handler = media ? box(media, m, "hdlr", &h) : NULL;
        if (handler && h >= 12 && !memcmp(handler + 8, "vide", 4)) {
            const uint8_t *timing = box(media, m, "mdhd", &h);
            const uint8_t *minf = box(media, m, "minf", &s);
            const uint8_t *stbl = minf ? box(minf, s, "stbl", &s) : NULL;
            const uint8_t *samples = stbl ? box(stbl, s, "stsz", &s) : NULL;
            if (samples && s >= 12 && be32(samples + 8)) info->frames = be32(samples + 8);
            if (timing && h >= (timing[0] == 1 ? 32u : 20u)) {
                uint32_t scale = be32(timing + (timing[0] == 1 ? 20 : 12));
                uint64_t ticks = timing[0] == 1 ? be64(timing + 24) : be32(timing + 16);
                if (scale && ticks <= UINT64_MAX / 1000000u) info->duration_us = ticks * 1000000u / scale;
            }
            break;
        }
        remaining = (size_t)(data + bytes - end);
        cursor = end;
    }
    free(data);
}

static HRESULT video_layout(RRMP4 *clip)
{
    IMFMediaType *type = NULL;
    HRESULT hr = IMFSourceReader_GetCurrentMediaType(clip->reader, MF_SOURCE_READER_FIRST_VIDEO_STREAM, &type);
    UINT64 size = 0, rate = 0;
    UINT32 stride = 0;
    GUID subtype;
    if (SUCCEEDED(hr)) hr = IMFMediaType_GetGUID(type, &MF_MT_SUBTYPE, &subtype);
    if (SUCCEEDED(hr) && !IsEqualGUID(&subtype, &MFVideoFormat_RGB32)) hr = MF_E_INVALIDMEDIATYPE;
    if (SUCCEEDED(hr)) hr = IMFMediaType_GetUINT64(type, &MF_MT_FRAME_SIZE, &size);
    if (SUCCEEDED(hr)) hr = IMFMediaType_GetUINT64(type, &MF_MT_FRAME_RATE, &rate);
    if (SUCCEEDED(hr)) {
        uint32_t width = (uint32_t)(size >> 32), height = (uint32_t)size;
        uint32_t visible_width = width, visible_height = height, x = 0, y = 0;
        MFVideoArea area;
        UINT32 length = 0;
        if (SUCCEEDED(IMFMediaType_GetBlob(type, &MF_MT_MINIMUM_DISPLAY_APERTURE, (UINT8 *)&area,
                                           sizeof area, &length)) && length == sizeof area) {
            if (area.OffsetX.value < 0 || area.OffsetY.value < 0 || area.OffsetX.fract || area.OffsetY.fract ||
                area.Area.cx <= 0 || area.Area.cy <= 0) hr = MF_E_INVALIDMEDIATYPE;
            else {
                x = (uint32_t)area.OffsetX.value;
                y = (uint32_t)area.OffsetY.value;
                visible_width = (uint32_t)area.Area.cx;
                visible_height = (uint32_t)area.Area.cy;
            }
        } else if (clip->info.width) {
            /* Some transforms expose the H.264 macroblock padding only after
             * their first sample, without repeating the display aperture. */
            visible_width = clip->info.width;
            visible_height = clip->info.height;
            if (width > visible_width + 15 || height > visible_height + 15) hr = MF_E_INVALIDMEDIATYPE;
        }
        if (!width || !height || width > MAX_DIMENSION || height > MAX_DIMENSION ||
            !(rate >> 32) || !(uint32_t)rate || x + visible_width > width || y + visible_height > height ||
            (clip->info.width && (visible_width != clip->info.width || visible_height != clip->info.height))) hr = MF_E_INVALIDMEDIATYPE;
        if (SUCCEEDED(hr)) {
            clip->info.width = visible_width;
            clip->info.height = visible_height;
            clip->frame_width = width;
            clip->frame_height = height;
            clip->offset_x = x;
            clip->offset_y = y;
            clip->info.rate = (uint32_t)(rate >> 32);
            clip->info.scale = (uint32_t)rate;
            if (FAILED(IMFMediaType_GetUINT32(type, &MF_MT_DEFAULT_STRIDE, &stride))) stride = width * 4;
            clip->stride = (int32_t)stride;
            if (clip->stride == INT32_MIN || (uint32_t)abs(clip->stride) < width * 4) hr = MF_E_INVALIDMEDIATYPE;
        }
    }
    RELEASE(type);
    return hr;
}

static bool read_next(RRMP4 *clip, char *error, size_t size)
{
    if (clip->eof) return true;
    /* Stream ticks and empty samples are legal, but must not cause an endless pump. */
    for (unsigned i = 0; i < 256; ++i) {
        DWORD flags = 0;
        LONGLONG timestamp = 0;
        IMFSample *sample = NULL;
        HRESULT hr = IMFSourceReader_ReadSample(clip->reader, MF_SOURCE_READER_FIRST_VIDEO_STREAM,
                                                0, NULL, &flags, &timestamp, &sample);
        if (SUCCEEDED(hr) && (flags & MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED)) hr = video_layout(clip);
        if (FAILED(hr) || (flags & MF_SOURCE_READERF_ERROR)) {
            RELEASE(sample);
            return fail(error, size, "MP4 video sample", FAILED(hr) ? hr : E_FAIL);
        }
        if (flags & MF_SOURCE_READERF_ENDOFSTREAM) clip->eof = true;
        if (!sample) {
            if (clip->eof) return true;
            continue;
        }
        IMFMediaBuffer *buffer = NULL;
        BYTE *pixels = NULL;
        DWORD length = 0;
        hr = IMFSample_ConvertToContiguousBuffer(sample, &buffer);
        if (SUCCEEDED(hr)) hr = IMFMediaBuffer_Lock(buffer, &pixels, NULL, &length);
        if (SUCCEEDED(hr)) {
            uint32_t stride = (uint32_t)abs(clip->stride);
            uint64_t needed = (uint64_t)(clip->frame_height - 1) * stride + clip->frame_width * 4;
            if (needed > length) hr = MF_E_BUFFERTOOSMALL;
            else {
                const uint8_t *row = pixels;
                if (clip->stride < 0) row += (size_t)(clip->frame_height - 1) * stride;
                row += (ptrdiff_t)clip->offset_y * clip->stride + clip->offset_x * 4;
                for (uint32_t y = 0; y < clip->info.height; ++y) {
                    memcpy(clip->next + (size_t)y * clip->info.width, row, clip->info.width * 4);
                    if (y + 1 < clip->info.height) row += clip->stride;
                }
            }
            IMFMediaBuffer_Unlock(buffer);
        }
        RELEASE(buffer);
        RELEASE(sample);
        if (FAILED(hr)) return fail(error, size, "MP4 RGB frame", hr);
        clip->next_us = timestamp > 0 ? (uint64_t)timestamp / 10 : 0;
        clip->have_next = true;
        return true;
    }
    return fail(error, size, "MP4 video made no progress", E_FAIL);
}

bool rr_mp4_decode_at(RRMP4 *clip, uint64_t at_us, char *error, size_t size)
{
    if (!clip) return fail(error, size, "No MP4", E_INVALIDARG);
    if (clip->have_picture && at_us < clip->requested_us) {
        PROPVARIANT position;
        memset(&position, 0, sizeof position);
        position.vt = VT_I8;
        /* Seek to the beginning so frames before the target are decoded in order. */
        HRESULT hr = IMFSourceReader_SetCurrentPosition(clip->reader, &GUID_NULL, &position);
        if (FAILED(hr)) return fail(error, size, "MP4 seek", hr);
        clip->have_picture = clip->have_next = clip->eof = false;
    }
    clip->requested_us = at_us;
    if (clip->have_picture && clip->picture_us >= at_us) return true;
    if (!clip->have_next && !read_next(clip, error, size)) return false;
    while (clip->have_next && (!clip->have_picture || clip->next_us <= at_us)) {
        uint32_t *swap = clip->picture;
        clip->picture = clip->next;
        clip->next = swap;
        clip->picture_us = clip->next_us;
        clip->have_picture = true;
        clip->have_next = false;
        if (clip->picture_us >= at_us) break;
        if (!read_next(clip, error, size)) return false;
    }
    return clip->have_picture || fail(error, size, "MP4 contains no video samples", E_FAIL);
}

static HRESULT audio_open(const WCHAR *path, IMFSourceReader **reader, RRSoundFormat *format, size_t *capacity)
{
    IMFMediaType *type = NULL;
    HRESULT hr = reader_open(path, false, reader);
    if (hr == MF_E_INVALIDSTREAMNUMBER) return S_FALSE;
    if (SUCCEEDED(hr)) hr = mf.media_type(&type);
    if (SUCCEEDED(hr)) hr = IMFMediaType_SetGUID(type, &MF_MT_MAJOR_TYPE, &MFMediaType_Audio);
    if (SUCCEEDED(hr)) hr = IMFMediaType_SetGUID(type, &MF_MT_SUBTYPE, &MFAudioFormat_PCM);
    if (SUCCEEDED(hr)) hr = IMFMediaType_SetUINT32(type, &MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
    if (SUCCEEDED(hr)) hr = IMFSourceReader_SetCurrentMediaType(*reader, MF_SOURCE_READER_FIRST_AUDIO_STREAM, NULL, type);
    RELEASE(type);
    if (SUCCEEDED(hr)) hr = IMFSourceReader_GetCurrentMediaType(*reader, MF_SOURCE_READER_FIRST_AUDIO_STREAM, &type);
    UINT32 rate = 0, channels = 0, bits = 0;
    if (SUCCEEDED(hr)) hr = IMFMediaType_GetUINT32(type, &MF_MT_AUDIO_SAMPLES_PER_SECOND, &rate);
    if (SUCCEEDED(hr)) hr = IMFMediaType_GetUINT32(type, &MF_MT_AUDIO_NUM_CHANNELS, &channels);
    if (SUCCEEDED(hr)) hr = IMFMediaType_GetUINT32(type, &MF_MT_AUDIO_BITS_PER_SAMPLE, &bits);
    RELEASE(type);
    if (SUCCEEDED(hr) && (bits != 16 || channels < 1 || channels > 2 || rate < 8000 || rate > 96000)) hr = MF_E_INVALIDMEDIATYPE;
    PROPVARIANT duration;
    memset(&duration, 0, sizeof duration);
    uint64_t ticks = 0;
    if (SUCCEEDED(hr) && SUCCEEDED(IMFSourceReader_GetPresentationAttribute(*reader, MF_SOURCE_READER_MEDIASOURCE,
                                                                           &MF_PD_DURATION, &duration))) {
        if (duration.vt == VT_UI8) ticks = duration.uhVal.QuadPart;
        PropVariantClear(&duration);
    }
    if (SUCCEEDED(hr) && (!ticks || ticks > 36000000000ull)) hr = MF_E_INVALID_FILE_FORMAT;
    if (FAILED(hr)) return hr;
    /* A quarter second past the container's duration holds AAC priming and padding. */
    uint64_t frames = (ticks + 2500000u) * rate / 10000000u + 1;
    uint64_t bytes = frames * channels * 2;
    *format = (RRSoundFormat){rate, (uint16_t)channels, (uint16_t)bits};
    *capacity = (size_t)(bytes > MAX_PCM ? MAX_PCM / (channels * 2) * (channels * 2) : bytes);
    return S_OK;
}

static HRESULT audio_decode(RRMP4 *clip, IMFSourceReader *reader)
{
    const uint32_t block = (uint32_t)clip->audio_format.channels * 2, rate = clip->audio_format.rate;
    size_t used = 0;
    unsigned empty = 0;
    HRESULT hr = S_OK;
    while (SUCCEEDED(hr) && !InterlockedCompareExchange(&clip->audio_cancel, 0, 0)) {
        DWORD flags = 0;
        LONGLONG timestamp = 0;
        IMFSample *sample = NULL;
        hr = IMFSourceReader_ReadSample(reader, MF_SOURCE_READER_FIRST_AUDIO_STREAM, 0, NULL, &flags, &timestamp, &sample);
        if (flags & (MF_SOURCE_READERF_ERROR | MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED)) hr = E_FAIL;
        if (FAILED(hr)) { RELEASE(sample); break; }
        if (sample) {
            IMFMediaBuffer *buffer = NULL;
            BYTE *pcm = NULL;
            DWORD length = 0;
            hr = IMFSample_ConvertToContiguousBuffer(sample, &buffer);
            if (SUCCEEDED(hr)) hr = IMFMediaBuffer_Lock(buffer, &pcm, NULL, &length);
            if (SUCCEEDED(hr)) {
                /* Timestamp offsets are represented as silence, not discarded. */
                uint64_t offset = timestamp > 0 ? (uint64_t)timestamp * rate / 10000000u * block : 0;
                size_t start = offset > used ? (size_t)(offset > clip->audio_capacity ? clip->audio_capacity : offset) : used;
                size_t copy = length % block ? 0 : length;
                if (length % block) hr = E_FAIL;
                if (copy > clip->audio_capacity - start) copy = clip->audio_capacity - start;
                if (copy) memcpy(clip->audio_target + start, pcm, copy);
                used = start + copy;
                InterlockedExchange(&clip->audio_ready, (LONG)used);
                IMFMediaBuffer_Unlock(buffer);
            }
            RELEASE(buffer);
            empty = 0;
        } else if (++empty > 256) hr = E_FAIL;
        RELEASE(sample);
        if ((flags & MF_SOURCE_READERF_ENDOFSTREAM) || used == clip->audio_capacity) break;
    }
    return hr;
}

static DWORD WINAPI audio_main(LPVOID parameter)
{
    RRMP4 *clip = parameter;
    HRESULT com = CoInitializeEx(NULL, COINIT_MULTITHREADED);
    IMFSourceReader *reader = NULL;
    HRESULT hr = audio_open(clip->path, &reader, &clip->audio_format, &clip->audio_capacity);
    clip->audio_result = hr;
    SetEvent(clip->audio_known);
    if (hr == S_OK) {
        WaitForSingleObject(clip->audio_go, INFINITE);
        if (clip->audio_target && !InterlockedCompareExchange(&clip->audio_cancel, 0, 0))
            clip->audio_result = audio_decode(clip, reader);
    }
    RELEASE(reader);
    InterlockedExchange(&clip->audio_done, 1);
    if (SUCCEEDED(com)) CoUninitialize();
    return 0;
}

static bool audio_start(RRMP4 *clip)
{
    clip->audio_known = CreateEventW(NULL, TRUE, FALSE, NULL);
    clip->audio_go = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (clip->audio_known && clip->audio_go)
        clip->audio_thread = CreateThread(NULL, 0, audio_main, clip, 0, NULL);
    return clip->audio_thread != NULL;
}

static void audio_stop(RRMP4 *clip)
{
    if (clip->audio_thread) {
        InterlockedExchange(&clip->audio_cancel, 1);
        SetEvent(clip->audio_go);
        WaitForSingleObject(clip->audio_thread, INFINITE);
        CloseHandle(clip->audio_thread);
        clip->audio_thread = NULL;
    }
    if (clip->audio_known) CloseHandle(clip->audio_known);
    if (clip->audio_go) CloseHandle(clip->audio_go);
    clip->audio_known = clip->audio_go = NULL;
}

bool rr_mp4_audio_format(RRMP4 *clip, RRSoundFormat *format, size_t *bytes, char *error, size_t size)
{
    *bytes = 0;
    if (!clip || !clip->audio_known) return fail(error, size, "MP4 audio", E_INVALIDARG);
    if (WaitForSingleObject(clip->audio_known, 10000) != WAIT_OBJECT_0)
        return fail(error, size, "MP4 AAC audio did not start", E_FAIL);
    if (FAILED(clip->audio_result)) return fail(error, size, "MP4 AAC audio", clip->audio_result);
    if (clip->audio_result != S_OK) return true;
    *format = clip->audio_format;
    *bytes = clip->audio_capacity;
    return true;
}

void rr_mp4_audio_stream(RRMP4 *clip, uint8_t *pcm)
{
    if (!clip || !clip->audio_go || clip->audio_target) return;
    clip->audio_target = pcm;
    SetEvent(clip->audio_go);
}

size_t rr_mp4_audio_ready(const RRMP4 *clip, bool *done, bool *failed)
{
    RRMP4 *state = (RRMP4 *)clip;
    bool finished = state && InterlockedCompareExchange(&state->audio_done, 0, 0);
    if (done) *done = finished;
    if (failed) *failed = finished && FAILED(state->audio_result);
    return state ? (size_t)InterlockedCompareExchange(&state->audio_ready, 0, 0) : 0;
}

bool rr_mp4_audio(RRMP4 *clip, RRSoundFormat *format, uint8_t **pcm, size_t *bytes, char *error, size_t size)
{
    *pcm = NULL;
    *bytes = 0;
    size_t capacity = 0;
    if (!rr_mp4_audio_format(clip, format, &capacity, error, size)) return false;
    if (!capacity) return true;
    if (clip->audio_target) return fail(error, size, "MP4 audio already streaming", E_FAIL);
    uint8_t *data = calloc(capacity, 1);
    if (!data) return fail(error, size, "MP4 AAC audio", E_OUTOFMEMORY);
    rr_mp4_audio_stream(clip, data);
    WaitForSingleObject(clip->audio_thread, INFINITE);
    bool failed = false;
    size_t used = rr_mp4_audio_ready(clip, NULL, &failed);
    if (failed) { free(data); return fail(error, size, "MP4 AAC audio", clip->audio_result); }
    *pcm = data;
    *bytes = used;
    return true;
}

RRMP4 *rr_mp4_open(const char *path, char *error, size_t size)
{
    RRMP4 *clip = calloc(1, sizeof *clip);
    if (!clip) { fail(error, size, "MP4 allocation", E_OUTOFMEMORY); return NULL; }
    HRESULT hr = CoInitializeEx(NULL, COINIT_MULTITHREADED);
    clip->com = SUCCEEDED(hr);
    if (FAILED(hr) && hr != RPC_E_CHANGED_MODE) { fail(error, size, "MP4 COM", hr); goto failed; }
    if (!acquire(error, size)) goto failed;
    clip->runtime = true;
    if (!path || !MultiByteToWideChar(CP_ACP, 0, path, -1, clip->path, MAX_PATH)) {
        fail(error, size, "MP4 path", E_INVALIDARG); goto failed;
    }
    if (!audio_start(clip)) { fail(error, size, "MP4 audio thread", HRESULT_FROM_WIN32(GetLastError())); goto failed; }
    hr = reader_open(clip->path, true, &clip->reader);
    IMFMediaType *type = NULL;
    if (SUCCEEDED(hr)) hr = mf.media_type(&type);
    if (SUCCEEDED(hr)) hr = IMFMediaType_SetGUID(type, &MF_MT_MAJOR_TYPE, &MFMediaType_Video);
    if (SUCCEEDED(hr)) hr = IMFMediaType_SetGUID(type, &MF_MT_SUBTYPE, &MFVideoFormat_RGB32);
    if (SUCCEEDED(hr)) hr = IMFSourceReader_SetCurrentMediaType(clip->reader, MF_SOURCE_READER_FIRST_VIDEO_STREAM, NULL, type);
    RELEASE(type);
    if (SUCCEEDED(hr)) hr = video_layout(clip);
    if (FAILED(hr)) { fail(error, size, "MP4 H.264 decoder", hr); goto failed; }
    PROPVARIANT duration;
    memset(&duration, 0, sizeof duration);
    if (SUCCEEDED(IMFSourceReader_GetPresentationAttribute(clip->reader, MF_SOURCE_READER_MEDIASOURCE,
                                                          &MF_PD_DURATION, &duration))) {
        if (duration.vt == VT_UI8) clip->info.duration_us = duration.uhVal.QuadPart / 10;
        PropVariantClear(&duration);
    }
    track_timing(path, &clip->info);
    if (!clip->info.duration_us || clip->info.duration_us > 3600000000ull) {
        fail(error, size, "MP4 duration out of range", MF_E_INVALID_FILE_FORMAT); goto failed;
    }
    if (!clip->info.frames) {
        uint64_t frames = clip->info.duration_us * clip->info.rate / ((uint64_t)clip->info.scale * 1000000u);
        if (!frames || frames >= UINT32_MAX) { fail(error, size, "MP4 frame count", E_FAIL); goto failed; }
        clip->info.frames = (uint32_t)frames;
    }
    clip->picture = calloc((size_t)clip->info.width * clip->info.height, 4);
    clip->next = malloc((size_t)clip->info.width * clip->info.height * 4);
    if (!clip->picture || !clip->next) { fail(error, size, "MP4 pictures", E_OUTOFMEMORY); goto failed; }
    if (!rr_mp4_decode_at(clip, 0, error, size)) goto failed;
    return clip;
failed:
    rr_mp4_close(clip);
    return NULL;
}

const RRMP4Info *rr_mp4_info(const RRMP4 *clip) { return clip ? &clip->info : NULL; }
const uint32_t *rr_mp4_picture(const RRMP4 *clip) { return clip ? clip->picture : NULL; }
uint64_t rr_mp4_picture_us(const RRMP4 *clip) { return clip ? clip->picture_us : 0; }

void rr_mp4_close(RRMP4 *clip)
{
    if (!clip) return;
    audio_stop(clip);
    RELEASE(clip->reader);
    free(clip->picture);
    free(clip->next);
    if (clip->runtime) release_runtime();
    if (clip->com) CoUninitialize();
    free(clip);
}

static DWORD WINAPI warm_main(LPVOID parameter)
{
    WCHAR *path = parameter;
    HRESULT com = CoInitializeEx(NULL, COINIT_MULTITHREADED);
    IMFSourceReader *reader = NULL;
    IMFMediaType *type = NULL;
    if (acquire(NULL, 0)) {
        HRESULT hr = reader_open(path, true, &reader);
        if (SUCCEEDED(hr)) hr = mf.media_type(&type);
        if (SUCCEEDED(hr)) hr = IMFMediaType_SetGUID(type, &MF_MT_MAJOR_TYPE, &MFMediaType_Video);
        if (SUCCEEDED(hr)) hr = IMFMediaType_SetGUID(type, &MF_MT_SUBTYPE, &MFVideoFormat_RGB32);
        if (SUCCEEDED(hr)) hr = IMFSourceReader_SetCurrentMediaType(reader, MF_SOURCE_READER_FIRST_VIDEO_STREAM, NULL, type);
        DWORD flags = 0;
        LONGLONG timestamp = 0;
        IMFSample *sample = NULL;
        if (SUCCEEDED(hr)) IMFSourceReader_ReadSample(reader, MF_SOURCE_READER_FIRST_VIDEO_STREAM, 0, NULL, &flags,
                                                      &timestamp, &sample);
        RELEASE(sample);
        RELEASE(type);
        RELEASE(reader);
        IMFSourceReader *audio = NULL;
        RRSoundFormat format;
        size_t capacity;
        audio_open(path, &audio, &format, &capacity);
        RELEASE(audio);
        release_runtime();
    }
    if (SUCCEEDED(com)) CoUninitialize();
    free(path);
    return 0;
}

void rr_mp4_warm(const char *path)
{
    if (warm_thread || !path) return;
    WCHAR *wide = calloc(MAX_PATH, sizeof *wide);
    if (!wide || !MultiByteToWideChar(CP_ACP, 0, path, -1, wide, MAX_PATH)) { free(wide); return; }
    warm_thread = CreateThread(NULL, 0, warm_main, wide, 0, NULL);
    if (!warm_thread) free(wide);
}

void rr_mp4_shutdown(void)
{
    if (warm_thread) {
        WaitForSingleObject(warm_thread, INFINITE);
        CloseHandle(warm_thread);
        warm_thread = NULL;
    }
    if (mf.shutdown && !InterlockedCompareExchange(&mf.users, 0, 0)) {
        mf.shutdown();
        unload();
        InitOnceInitialize(&mf_once);
    }
}
