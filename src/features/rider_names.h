#ifndef RR95_RIDER_NAMES_H
#define RR95_RIDER_NAMES_H

#include <stdbool.h>
#include <stddef.h>

#define RR95_RIDER_NAMES_FILE "rr95data/NAMES.TXT"

enum { RR_RIDER_NAME_CHARS = 19, RR_RIDER_NAMES_MAX = 250, RR_RIDER_NAMES_FILE_BYTES = 65536 };

typedef struct RRRiderNames {
    int count;
    int repeats;
    char names[RR_RIDER_NAMES_MAX][RR_RIDER_NAME_CHARS + 1];
} RRRiderNames;

bool rr_rider_names_same(const char *a, const char *b);
int rr_rider_names_parse(const char *text, size_t length, const char *const *taken, int taken_count, RRRiderNames *out);
int rr_rider_names_load(const char *path, const char *const *taken, int taken_count, RRRiderNames *out);

#endif
