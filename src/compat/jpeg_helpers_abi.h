#ifndef RR95_JPEG_HELPERS_ABI_H
#define RR95_JPEG_HELPERS_ABI_H

#if !defined(__ASSEMBLER__) && defined(RR95_JPEG_ABI)
#include "jpeg_windows_types.h"
#include "jpeg/jinclude.h"

/* Annotate only the IJG declarations, then restore the names for expressions
 * and definitions. The exported fastcall symbols stay unchanged.
 */
#define CeilDivide __fastcall CeilDivide
#define AlignUp __fastcall AlignUp
#define CopyMemoryBlocks __fastcall CopyMemoryBlocks
#define ClearMemoryBlock __fastcall ClearMemoryBlock
#ifndef JPEG_INTERNALS
#define RR95_TEMP_JPEG_INTERNALS
#define JPEG_INTERNALS
#endif
#include "jpeg/jpeglib.h"
#undef CeilDivide
#undef AlignUp
#undef CopyMemoryBlocks
#undef ClearMemoryBlock
#ifdef RR95_TEMP_JPEG_INTERNALS
#undef JPEG_INTERNALS
#undef RR95_TEMP_JPEG_INTERNALS
#endif
#endif

#endif
