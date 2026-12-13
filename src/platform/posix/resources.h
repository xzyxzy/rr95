#ifndef RR95_POSIX_RESOURCES_H
#define RR95_POSIX_RESOURCES_H

#include <stddef.h>
#include <stdint.h>

typedef struct RR95ExeString {
    unsigned id;
    unsigned length;
    const uint16_t *text;
} RR95ExeString;

extern const RR95ExeString rr95_exe_strings[];
extern const size_t rr95_exe_string_count;

#endif
