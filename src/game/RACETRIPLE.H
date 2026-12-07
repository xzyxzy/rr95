#ifndef RR_RACETRIPLE_H
#define RR_RACETRIPLE_H

// Three dwords copied as one, the way the entity position, speed and pitch triples are moved.
// BIKEMOVE.C checks its size.
#pragma pack(push, 1)
typedef struct RacerStateTriple {
    DWORD dwFirst;     // 0x00
    DWORD dwSecond;    // 0x04
    DWORD dwThird;     // 0x08
} RacerStateTriple;
#pragma pack(pop)

#endif
