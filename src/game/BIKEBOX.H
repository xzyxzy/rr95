#ifndef RR_BIKEBOX_H
#define RR_BIKEBOX_H

struct Racer;

// Two 0x18-byte records at 0x004643e0 and 0x004643f8. BIKEDAMAGE's reset
// and throw paths read the three half-extents; the last word points to
// HandleBikeCollisionResponse @ 0x004049c0. The middle words' roles are unknown.
#if defined(_WIN64)
#pragma pack(push, 8)
#else
#pragma pack(push, 1)
#endif
typedef struct BikeCollisionShape {
    int nHalfWidth;                                      // 0x00
    int nHalfLength;                                     // 0x04
    int nHalfHeight;                                     // 0x08
    int anUnknown0c[2];                                  // 0x0c: 0xc0, 0x100
    void (__fastcall *pfnCollision)(struct Racer *);      // 0x14
} BikeCollisionShape;
#pragma pack(pop)
#if defined(_WIN64)
typedef char BikeCollisionShapeSize[sizeof(BikeCollisionShape) == 0x20 && offsetof(BikeCollisionShape, pfnCollision) == 0x18 ? 1 : -1];
#else
typedef char BikeCollisionShapeSize[sizeof(BikeCollisionShape) == 0x18 ? 1 : -1];
#endif

extern BikeCollisionShape g_BikeCollisionShape;
extern BikeCollisionShape g_ThrownBikeCollisionShape;

#endif
