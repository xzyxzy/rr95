#if defined(_WIN64)
#include "../compat/entity_template_native.h"
#endif
#ifndef RR_LIGHTBUILD_H
#define RR_LIGHTBUILD_H

#include "TRAFFICCONTROL.H"
#include "OBJPOOL.H"

#if defined(_WIN64)
extern EntityTemplate g_adwTrafficLightTemplate[1], g_adwTrafficLightSetTemplate[1];
#else
extern DWORD g_adwTrafficLightTemplate[7], g_adwTrafficLightSetTemplate[7];
#endif
// A light set's zone is an RSEC event. Unnamed parameters on purpose: they balance EVENTREC.H's two
// declarations.
#include "EVENTREC.H"
void __fastcall CreateTrafficLightSet(struct EventRecord *pRecord, struct RoadTile *pTile);
struct TrafficLight *__fastcall AllocateTrafficLight(DWORD dwKind, int nSide, int nOffset, struct RoadTile *pTile, char bSpan,
                                                    struct TrafficLightSet *pSet);
void __fastcall UpdateTrafficLightPhase(struct TrafficLightSet *pSet);
void __fastcall SpawnTrafficVehicle(DWORD dwDirection, char bLane, int nLaneOffset, struct TrafficLight *pLight, struct RoadTile *pTile);

#endif
