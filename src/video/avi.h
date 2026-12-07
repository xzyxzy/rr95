#ifndef RR95_VIDEO_AVI_H
#define RR95_VIDEO_AVI_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct RRAviChunk {
    uint32_t offset;
    uint32_t size;
} RRAviChunk;

typedef struct RRAviStream {
    bool present;
    uint32_t handler;
    uint32_t scale, rate;
    uint32_t length;
    const uint8_t *format;
    uint32_t format_size;
    RRAviChunk *chunks;
    uint32_t count;
    uint64_t bytes;
} RRAviStream;

typedef struct RRAvi {
    uint32_t microseconds_per_frame;
    uint32_t width, height;
    RRAviStream video;
    RRAviStream audio;
    bool truncated;
} RRAvi;

/* Reads a RIFF AVI held in memory. Stream formats and chunk offsets point into
 * data, which must outlive the result. A file cut short keeps every complete
 * chunk and sets truncated. Fails without a video stream or video frames. */
bool rr_avi_parse(const uint8_t *data, size_t size, RRAvi *out, char *error, size_t error_size);
void rr_avi_free(RRAvi *avi);

/* Frames of a stream with the given scale and rate, as time. */
uint64_t rr_avi_frame_start_us(uint32_t frame, uint32_t scale, uint32_t rate);
uint32_t rr_avi_frame_at_us(uint64_t time_us, uint32_t scale, uint32_t rate);

#ifdef __cplusplus
}
#endif

#endif
