#ifndef RR95_MIDS_NATIVE_H
#define RR95_MIDS_NATIVE_H

#include <stddef.h>
#include "MIDI.H"

/* Each winmm header owns its payload. Pad before the next header, not in
 * dwBufferLength, which remains the buffer size declared by the MIDS file. */
static inline size_t rr95_midi_header_stride(DWORD bytes)
{
    const size_t alignment = sizeof(DWORD_PTR);
    return (sizeof(MIDIHDR) + (size_t)bytes + alignment - 1) & ~(alignment - 1);
}

static inline MIDIHDR *rr95_midi_next_header(MIDIHDR *header)
{
    return (MIDIHDR *)((BYTE *)header + rr95_midi_header_stride(header->dwBufferLength));
}

#endif
