#ifndef RR_ASSETTAB_H
#define RR_ASSETTAB_H

#include <windows.h>

#ifndef STATIC_ASSERT
#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
#define STATIC_ASSERT(cond, name) _Static_assert(cond, #name)
#else
#define STATIC_ASSERT(cond, name) typedef char name[(cond) ? 1 : -1]
#endif
#endif

typedef struct AssetTableEntry {
    void **ppDest;       // 0x00, where the parsed chunk is published
    DWORD dwTag;         // 0x04, chunk tag, big-endian text
    int nIndex;          // 0x08, zero-based chunk index
    void *pResource;     // 0x0c, opened chunk
    void *pParsed;       // 0x10, parsed chunk
} AssetTableEntry;

#if defined(_WIN64)
STATIC_ASSERT(sizeof(AssetTableEntry) == 0x20, AssetTableEntrySize);
#else
STATIC_ASSERT(sizeof(AssetTableEntry) == 0x14, AssetTableEntrySize);
#endif

enum {
    ASSET_TAG_ANIM = 0x414e494d, // "ANIM"
    ASSET_TAG_CEL = 0x43454c20,  // "CEL "
    ASSET_TAG_NOD = 0x4e4f4420,  // "NOD "
    ASSET_TAG_PAL = 0x50414c20,  // "PAL "
    ASSET_TAG_SGS = 0x53475320,  // "SGS "
    ASSET_TAG_SPEC = 0x53504543, // "SPEC"
    ASSET_CHUNK_FLAGS = 0x8
};

#endif
