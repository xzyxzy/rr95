#ifndef RR95_JPEG_WINDOWS_TYPES_H
#define RR95_JPEG_WINDOWS_TYPES_H

#include <windows.h>

/* IJG's existing XMD_H hook accepts the SDK's compatible signed scalar types. */
_Static_assert(sizeof(INT16) == 2 && sizeof(INT32) == 4 && (INT32)-1 < 0,
               "JPEG requires signed 16-bit and 32-bit SDK types");
#define XMD_H

#endif
