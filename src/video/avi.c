#include "avi.h"
#include "../common/byte_order.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { MAX_STREAMS = 8, MAX_DEPTH = 8 };

typedef struct Parser {
    const uint8_t *data;
    size_t size;
    RRAvi *avi;
    RRAviStream *streams[MAX_STREAMS];
    int stream_count;
    uint32_t chunk_capacity[2];
    char *error;
    size_t error_size;
    int depth;
    bool failed;
} Parser;

static bool fail(Parser *parser, const char *format, ...)
{
    if (!parser->failed && parser->error && parser->error_size) {
        va_list args;
        va_start(args, format);
        vsnprintf(parser->error, parser->error_size, format, args);
        va_end(args);
    }
    parser->failed = true;
    return false;
}

static bool add_chunk(Parser *parser, RRAviStream *stream, uint32_t offset, uint32_t size)
{
    uint32_t *capacity = &parser->chunk_capacity[stream == &parser->avi->audio];
    if (stream->count == *capacity) {
        uint32_t grown = *capacity ? *capacity * 2 : 256;
        RRAviChunk *chunks = realloc(stream->chunks, (size_t)grown * sizeof *chunks);
        if (!chunks) {
            return fail(parser, "out of memory for the chunk index");
        }
        stream->chunks = chunks;
        *capacity = grown;
    }
    stream->chunks[stream->count].offset = offset;
    stream->chunks[stream->count].size = size;
    ++stream->count;
    stream->bytes += size;
    return true;
}

static int stream_number(uint32_t id)
{
    int high = (int)(id & 0xff) - '0';
    int low = (int)((id >> 8) & 0xff) - '0';
    if (high < 0 || high > 9 || low < 0 || low > 9) {
        return -1;
    }
    return high * 10 + low;
}

static void read_stream_header(Parser *parser, const uint8_t *p, uint32_t size)
{
    if (parser->stream_count >= MAX_STREAMS) {
        return;
    }
    RRAviStream *stream = NULL;
    if (size >= 36) {
        uint32_t type = rr_le32(p);
        if (type == RR_FOURCC('v', 'i', 'd', 's') && !parser->avi->video.present) {
            stream = &parser->avi->video;
        } else if (type == RR_FOURCC('a', 'u', 'd', 's') && !parser->avi->audio.present) {
            stream = &parser->avi->audio;
        }
    }
    parser->streams[parser->stream_count++] = stream;
    if (stream) {
        stream->present = true;
        stream->handler = rr_le32(p + 4);
        stream->scale = rr_le32(p + 20);
        stream->rate = rr_le32(p + 24);
        stream->length = rr_le32(p + 32);
    }
}

static void read_stream_format(Parser *parser, const uint8_t *p, uint32_t size)
{
    if (parser->stream_count < 1) {
        return;
    }
    RRAviStream *stream = parser->streams[parser->stream_count - 1];
    if (stream && !stream->format) {
        stream->format = p;
        stream->format_size = size;
    }
}

static bool walk(Parser *parser, size_t start, size_t end, uint32_t list_type);

static bool walk_chunk(Parser *parser, uint32_t id, size_t body, uint32_t size, uint32_t list_type)
{
    const uint8_t *p = parser->data + body;
    if (id == RR_FOURCC('L', 'I', 'S', 'T') || id == RR_FOURCC('R', 'I', 'F', 'F')) {
        if (size < 4) {
            return true;
        }
        if (parser->depth >= MAX_DEPTH) {
            return fail(parser, "lists nested more than %d deep", MAX_DEPTH);
        }
        ++parser->depth;
        bool ok = walk(parser, body + 4, body + size, rr_le32(p));
        --parser->depth;
        return ok;
    }
    if (list_type == RR_FOURCC('h', 'd', 'r', 'l') && id == RR_FOURCC('a', 'v', 'i', 'h') && size >= 40) {
        parser->avi->microseconds_per_frame = rr_le32(p);
        parser->avi->width = rr_le32(p + 32);
        parser->avi->height = rr_le32(p + 36);
    } else if (list_type == RR_FOURCC('s', 't', 'r', 'l') && id == RR_FOURCC('s', 't', 'r', 'h')) {
        read_stream_header(parser, p, size);
    } else if (list_type == RR_FOURCC('s', 't', 'r', 'l') && id == RR_FOURCC('s', 't', 'r', 'f')) {
        read_stream_format(parser, p, size);
    } else if (list_type == RR_FOURCC('m', 'o', 'v', 'i') || list_type == RR_FOURCC('r', 'e', 'c', ' ')) {
        int number = stream_number(id);
        uint32_t kind = id >> 16;
        if (number >= 0 && number < parser->stream_count && parser->streams[number] &&
            kind != ((uint32_t)'p' | ((uint32_t)'c' << 8))) {
            return add_chunk(parser, parser->streams[number], (uint32_t)body, size);
        }
    }
    return true;
}

static bool walk(Parser *parser, size_t start, size_t end, uint32_t list_type)
{
    if (end > parser->size) {
        end = parser->size;
        parser->avi->truncated = true;
    }
    size_t at = start;
    while (at + 8 <= end) {
        uint32_t id = rr_le32(parser->data + at);
        uint32_t size = rr_le32(parser->data + at + 4);
        size_t body = at + 8;
        if (size > end - body) {
            parser->avi->truncated = true;
            if (id == RR_FOURCC('L', 'I', 'S', 'T') || id == RR_FOURCC('R', 'I', 'F', 'F')) {
                size = (uint32_t)(end - body);
            } else {
                return true;
            }
        }
        if (!walk_chunk(parser, id, body, size, list_type)) {
            return false;
        }
        at = body + size + (size & 1);
    }
    if (at < end && list_type == RR_FOURCC('m', 'o', 'v', 'i')) {
        parser->avi->truncated = true;
    }
    return true;
}

bool rr_avi_parse(const uint8_t *data, size_t size, RRAvi *out, char *error, size_t error_size)
{
    memset(out, 0, sizeof *out);
    Parser parser = {0};
    parser.data = data;
    parser.size = size;
    parser.avi = out;
    parser.error = error;
    parser.error_size = error_size;
    if (!data || size < 12 || rr_le32(data) != RR_FOURCC('R', 'I', 'F', 'F') ||
        rr_le32(data + 8) != RR_FOURCC('A', 'V', 'I', ' ')) {
        fail(&parser, "not a RIFF AVI file");
        return false;
    }
    if (size > 0xffffffffu) {
        fail(&parser, "file larger than 4 GB");
        return false;
    }
    uint32_t riff_size = rr_le32(data + 4);
    size_t end = riff_size >= 4 ? 8 + (size_t)riff_size : size;
    if (!walk(&parser, 12, end, RR_FOURCC('A', 'V', 'I', ' '))) {
        rr_avi_free(out);
        return false;
    }
    if (!out->video.present) {
        fail(&parser, "no video stream");
    } else if (!out->video.format || out->video.format_size < 40) {
        fail(&parser, "the video stream has no bitmap format");
    } else if (!out->video.scale || !out->video.rate) {
        fail(&parser, "the video stream has no frame rate");
    } else if (!out->video.count) {
        fail(&parser, "no video frames");
    } else if (out->audio.present && (!out->audio.format || out->audio.format_size < 16)) {
        out->audio.present = false;
    }
    if (parser.failed) {
        rr_avi_free(out);
        return false;
    }
    if (!out->width || !out->height) {
        const uint8_t *bitmap = out->video.format;
        out->width = rr_le32(bitmap + 4);
        int32_t height = (int32_t)rr_le32(bitmap + 8);
        out->height = (uint32_t)(height < 0 ? -height : height);
    }
    return true;
}

void rr_avi_free(RRAvi *avi)
{
    if (!avi) {
        return;
    }
    free(avi->video.chunks);
    free(avi->audio.chunks);
    memset(avi, 0, sizeof *avi);
}

uint64_t rr_avi_frame_start_us(uint32_t frame, uint32_t scale, uint32_t rate)
{
    if (!rate) {
        return 0;
    }
    return (uint64_t)frame * scale * 1000000u / rate;
}

uint32_t rr_avi_frame_at_us(uint64_t time_us, uint32_t scale, uint32_t rate)
{
    if (!scale) {
        return 0;
    }
    uint64_t frame = time_us * rate / ((uint64_t)scale * 1000000u);
    return frame > 0xffffffffu ? 0xffffffffu : (uint32_t)frame;
}
