#include "mids_native.h"
#include "MIDIASSET.H"
#include <limits.h>
#include <stdint.h>
#include <string.h>

struct MidsSpan { const BYTE *data; size_t size; };

static DWORD wire_word(const BYTE *data)
{
    DWORD word;
    memcpy(&word, data, sizeof(word));
    return word;
}

static int chunk(struct MidsSpan *riff, DWORD tag, struct MidsSpan *out)
{
    size_t size, padded;
    if (riff->size < 8 || wire_word(riff->data) != tag) return 0;
    size = wire_word(riff->data + 4);
    padded = size + (size & 1);
    if (padded > riff->size - 8) return 0;
    *out = (struct MidsSpan){riff->data + 8, size};
    riff->data += 8 + padded;
    riff->size -= 8 + padded;
    return 1;
}

static int block(struct MidsSpan *data, struct MidsSpan *out)
{
    size_t size;
    if (data->size < 8) return 0;
    size = wire_word(data->data + 4); /* First word is the block's start tick. */
    if ((size & 3) || size > data->size - 8) return 0;
    *out = (struct MidsSpan){data->data + 8, size};
    data->data += 8 + size;
    data->size -= 8 + size;
    return 1;
}

/* Stream events have three DWORDs followed by an optional padded long event.
 * MIDS files with no stream IDs omit the middle DWORD. */
static int expand_events(struct MidsSpan events, MIDIHDR *header)
{
    BYTE *output = (BYTE *)header->lpData;
    size_t available = header->dwBufferLength;
    while (events.size) {
        DWORD event;
        size_t payload = 0;
        if (events.size < 8 || available < 12) return 0;
        event = wire_word(events.data + 4);
        if (event & MEVT_F_LONG) payload = ((event & 0xffffffu) + 3u) & ~3u;
        if (payload > events.size - 8 || payload > available - 12) return 0;
        memcpy(output, events.data, 4);
        memset(output + 4, 0, 4);
        memcpy(output + 8, events.data + 4, 4 + payload);
        output += 12 + payload;
        available -= 12 + payload;
        events.data += 8 + payload;
        events.size -= 8 + payload;
    }
    header->dwBytesRecorded = header->dwBufferLength - (DWORD)available;
    return 1;
}

int __fastcall ParseMidiFile(MidiState *state, const DWORD *source, DWORD bytes)
{
    const BYTE *wire = (const BYTE *)source;
    struct MidsSpan riff, format, data, events, remaining;
    DWORD length, division, capacity, flags, count, i;
    size_t stride;
    HGLOBAL allocation;
    MIDIHDR *headers, *header;

    if (!state || state->pHeaders || !wire || bytes < 12 || wire_word(wire) != MIDI_RIFF_TAG ||
        wire_word(wire + 8) != MIDI_MIDS_TAG) return MIDI_ASSET_BAD_DATA;
    length = wire_word(wire + 4);
    if (length < 4 || length > bytes - 8) return MIDI_ASSET_BAD_DATA;
    riff = (struct MidsSpan){wire + 12, length - 4};
    if (!chunk(&riff, MIDI_FMT_TAG, &format) || format.size < MIDI_FORMAT_BYTES ||
        !chunk(&riff, MIDI_DATA_TAG, &data) || data.size < 4) return MIDI_ASSET_BAD_DATA;
    division = wire_word(format.data);
    capacity = wire_word(format.data + 4);
    flags = wire_word(format.data + 8);
    count = wire_word(data.data);
    data.data += 4;
    data.size -= 4;
    stride = rr95_midi_header_stride(capacity);
    if (!capacity || !count || count > data.size / 8 || count > INT_MAX / stride)
        return MIDI_ASSET_BAD_DATA;

    remaining = data;
    for (i = 0; i < count; ++i) {
        if (!block(&remaining, &events) || events.size > capacity) return MIDI_ASSET_BAD_DATA;
    }
    allocation = GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, count * stride);
    if (!allocation) return MIDI_ASSET_NO_MEMORY;
    headers = GlobalLock(allocation);
    if (!headers) {
        GlobalFree(allocation);
        return MIDI_ASSET_NO_MEMORY;
    }
    for (i = 0, header = headers; i < count; ++i, header = rr95_midi_next_header(header)) {
        if (!block(&data, &events)) goto bad_data;
        header->lpData = (char *)(header + 1);
        header->dwBufferLength = capacity;
        header->dwUser = (DWORD_PTR)state;
        if (flags & MIDI_FORMAT_NO_STREAM_ID) {
            if (!expand_events(events, header)) goto bad_data;
        } else {
            memcpy(header->lpData, events.data, events.size);
            header->dwBytesRecorded = (DWORD)events.size;
        }
    }
    state->dwTimeDiv = division;
    state->dwBufferBytes = capacity;
    state->dwFormatFlags = flags;
    state->nHeaders = count;
    state->nQueuedHeaders = 0;
    state->pHeaders = headers;
    return 0;

bad_data:
    GlobalUnlock(allocation);
    GlobalFree(allocation);
    return MIDI_ASSET_BAD_DATA;
}

/* AWEMAN32 is a legacy x86 driver. Keep the shim's General MIDI fallback. */
char __fastcall InitializeMusicSystem(int course)
{
    (void)course;
    AweManager(0, AWE_GET_CAPS, 0, 0);
    g_dwAweDeviceOpen = 0;
    return 0;
}

int __fastcall LoadAweSoundBank(WORD bank, const char *path, DWORD length)
{
    (void)bank;
    (void)path;
    (void)length;
    return 1;
}
