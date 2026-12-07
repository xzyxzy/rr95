#ifndef RR95_SHIM_MMIO_H
#define RR95_SHIM_MMIO_H

#include "../audio/mp3.h"
#include <windows.h>
#include <mmsystem.h>
#include <stdint.h>
#include <stdbool.h>

/* Takes ownership of the decoder and file, including when opening fails. */
HMMIO rr95_mmio_open_stream(RRMP3Stream *stream);
bool rr95_mmio_is_stream(HMMIO handle);

#endif
