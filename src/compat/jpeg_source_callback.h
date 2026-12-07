#ifndef RR95_JPEG_SOURCE_CALLBACK_H
#define RR95_JPEG_SOURCE_CALLBACK_H

#include <stddef.h>
#include <stdio.h>
#include "jpeg/jpeglib.h"

/* The stdio source-manager slot is cdecl; the native restart routine is fastcall. */
static boolean rr95_jpeg_resync_to_restart(j_decompress_ptr decoder, int marker)
{
    return jpeg_resync_to_restart(decoder, marker);
}

#endif
