#include "shim_mmio.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* WinMM owns RIFF parsing and buffering; PCM is decoded only when read. */
typedef struct StreamingWave {
    RRMP3Stream *stream;
    uint32_t bytes, position;
    bool *closed_during_open;
} StreamingWave;

/* The SDK reserves three DWORDs here even on x64. Use their byte storage
 * rather than casting a pointer to a single DWORD. */
_Static_assert(sizeof(((MMIOINFO *)0)->adwInfo) >= sizeof(StreamingWave *), "MMIO private storage");

static LRESULT CALLBACK stream_io(LPSTR raw, UINT message, LPARAM first, LPARAM second)
{
    MMIOINFO *info = (MMIOINFO *)raw;
    StreamingWave *wave;
    memcpy(&wave, info->adwInfo, sizeof(wave));
    if (!wave) return -1;
    switch (message) {
    case MMIOM_OPEN: return 0;
    case MMIOM_READ: {
        if (second < 0 || (!first && second)) return -1;
        size_t read = rr_mp3_stream_wave_read(wave->stream, (void *)first, (size_t)second);
        wave->position += (uint32_t)read;
        info->lDiskOffset = (LONG)wave->position;
        return rr_mp3_stream_failed(wave->stream) ? -1 : (LRESULT)read;
    }
    case MMIOM_SEEK: {
        int64_t base = second == SEEK_SET ? 0 : second == SEEK_CUR ? (int64_t)wave->position :
                       second == SEEK_END ? (int64_t)wave->bytes : -1;
        int64_t target = base + (LONG)first;
        if (base < 0 || target < 0 || target > wave->bytes ||
            !rr_mp3_stream_wave_seek(wave->stream, (uint32_t)target)) return -1;
        wave->position = (uint32_t)target;
        info->lDiskOffset = (LONG)target;
        return (LONG)target;
    }
    case MMIOM_CLOSE:
        if (wave->closed_during_open) *wave->closed_during_open = true;
        rr_mp3_stream_close(wave->stream);
        free(wave);
        memset(info->adwInfo, 0, sizeof(wave));
        return 0;
    default: return -1;
    }
}

bool rr95_mmio_is_stream(HMMIO handle)
{
    MMIOINFO info = {0};
    return handle && !mmioGetInfo(handle, &info, 0) && info.pIOProc == stream_io;
}

HMMIO rr95_mmio_open_stream(RRMP3Stream *stream)
{
    StreamingWave *wave = stream ? calloc(1, sizeof *wave) : NULL;
    if (!wave) { rr_mp3_stream_close(stream); return NULL; }
    bool closed = false;
    wave->stream = stream;
    wave->bytes = rr_mp3_stream_wave_bytes(stream);
    wave->closed_during_open = &closed;
    MMIOINFO info = {0};
    info.pIOProc = stream_io;
    memcpy(info.adwInfo, &wave, sizeof(wave));
    HMMIO handle = mmioOpenA(NULL, &info, MMIO_READ | MMIO_ALLOCBUF);
    if (!closed) {
        wave->closed_during_open = NULL;
        if (!handle) { rr_mp3_stream_close(wave->stream); free(wave); }
    }
    return handle;
}
