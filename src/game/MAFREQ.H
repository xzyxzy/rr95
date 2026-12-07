#ifndef RR_MAFREQ_H
#define RR_MAFREQ_H

#include <windows.h>

// The bank request ring's length.
#define MAF_REQUEST_COUNT 8

// A stream bank's root: its table count, then that many tables. Each table is a pointer to its entries,
// with the entry count one dword before them; relocation (RelocateResourceChunkTree) lays them out.
struct MafBank {
    DWORD dwTableCount;
    DWORD *apTables[1];
};

// One MAF stream request: seek a family for a bank and, for MAF_REQUEST_LOAD, load it.
struct MafRequest {
    int nFamily; // 0x00
    int nBank;   // 0x04
    int nKind;   // 0x08
};

#endif
