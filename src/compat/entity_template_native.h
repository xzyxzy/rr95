#ifndef RR95_COMPAT_ENTITY_TEMPLATE_NATIVE_H
#define RR95_COMPAT_ENTITY_TEMPLATE_NATIVE_H

#include <windows.h>
#include <stddef.h>
struct Entity;
typedef void (__fastcall *RR95EntityDraw)(BYTE *, void *);
typedef void (__fastcall *RR95EntityUpdate)(struct Entity *);
typedef void (__fastcall *RR95EntityLeave)(struct Entity *, int);

/* Runtime initialization data, never serialized. Only callbacks widen.
 * Single-element arrays preserve the existing BYTE* template interfaces. */
typedef struct EntityTemplate {
    DWORD bFlags, dwKind;
    int nInterval;
    RR95EntityDraw pfnDraw;
    RR95EntityUpdate pfnUpdate, pfnMove;
    RR95EntityLeave pfnLeave;
    int nGrip, nSlideGrip, nAirDrag, nRollDrag, nGroundContact;
    int nBounceSpeed, nContactSlack, nGravity, nRiseLimit, nBounceScale;
    int nHalfWidth, nHalfLength, nHalfHeight, nImpulseScale, nMass;
    RR95EntityUpdate pfnCollide;
    DWORD adwUnusedTuning[2];
    BYTE abPad64[4];
} EntityTemplate;

typedef struct RR95TrafficTuning {
    int nHalfWidth, nHalfLength, nHalfHeight, nImpulseScale, nMass;
    RR95EntityUpdate pfnCollide;
} RR95TrafficTuning;

#ifdef __cplusplus
#define RR95_TEMPLATE_ASSERT(condition, message) static_assert(condition, message)
#else
#define RR95_TEMPLATE_ASSERT(condition, message) _Static_assert(condition, message)
#endif
RR95_TEMPLATE_ASSERT(sizeof(int) == 4 && sizeof(DWORD) == 4, "32-bit template scalars");
RR95_TEMPLATE_ASSERT(sizeof(EntityTemplate) == (sizeof(void *) == 8 ? 0x88 : 0x68), "entity template size");
RR95_TEMPLATE_ASSERT(offsetof(EntityTemplate, pfnDraw) == (sizeof(void *) == 8 ? 0x10 : 0x0c), "template callback offset");
RR95_TEMPLATE_ASSERT(offsetof(EntityTemplate, nHalfWidth) == (sizeof(void *) == 8 ? 0x58 : 0x44), "template traffic tuning offset");
RR95_TEMPLATE_ASSERT(offsetof(EntityTemplate, pfnCollide) == (sizeof(void *) == 8 ? 0x70 : 0x58), "template collision callback offset");
RR95_TEMPLATE_ASSERT(sizeof(RR95TrafficTuning) == (sizeof(void *) == 8 ? 0x20 : 0x18), "traffic tuning size");
#undef RR95_TEMPLATE_ASSERT

static inline void rr95_apply_traffic_tuning(EntityTemplate *target, const RR95TrafficTuning *row)
{
    target->nHalfWidth = row->nHalfWidth;
    target->nHalfLength = row->nHalfLength;
    target->nHalfHeight = row->nHalfHeight;
    target->nImpulseScale = row->nImpulseScale;
    target->nMass = row->nMass;
    target->pfnCollide = row->pfnCollide;
}
#endif
