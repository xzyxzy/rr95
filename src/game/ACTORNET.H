#ifndef RR_ACTORNET_H
#define RR_ACTORNET_H

#include "OBJPOOL.H"

enum { ACTOR_LIGHT_MASK = 0x3c0, ACTOR_ROADSIDE = 0x20 };

extern ObjList *g_pEntityList;
// Unnamed parameters on purpose: named, they move SyncTrafficVehicleFromPacket and eleven other functions.
#include "ACTORPACK.H"
// FindTrafficLightById @ 0x0041f350 -- __fastcall(CX = light id, EDX = output pointer).
int __fastcall FindTrafficLightById(short, struct TrafficLight **);
// ApplyTrafficLightPacket @ 0x0041f3a0 -- __fastcall(ECX = tag-7 light pair).
void __fastcall ApplyTrafficLightPacket(const struct LightReplicationPacket *);
// ApplyHazardPacket @ 0x004416a0 -- __fastcall(ECX = tag-8 hazard record).
void __fastcall ApplyHazardPacket(const struct HazardReplicationPacket *);
int __fastcall FindEntityByShortId(short nId, BYTE **ppEntity);
char __fastcall CheckTrafficVehicleInZone(struct TrafficVehicle *pEntity);
void __fastcall SyncTrafficVehicleFromPacket(struct TrafficVehicle *pEntity, const struct TrafficReplicationPacket *pRecord);
void ReleaseCopRacer(void);
void DespawnCopRacer(void);

#endif
