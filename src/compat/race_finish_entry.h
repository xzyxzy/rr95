#ifndef RR95_RACE_FINISH_ENTRY_H
#define RR95_RACE_FINISH_ENTRY_H

#include <stddef.h>

/* Runtime order, not a result row or a network record. */
typedef struct RaceFinishEntry {
    struct Rider *pRacer;
    int nFrame;
} RaceFinishEntry;

_Static_assert(offsetof(RaceFinishEntry, nFrame) == sizeof(void *), "finish frame offset");
_Static_assert(sizeof(RaceFinishEntry) == 2 * sizeof(void *), "finish entry size");

#endif
