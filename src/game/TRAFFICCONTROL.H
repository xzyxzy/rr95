#ifndef RR_TRAFFICCONTROL_H
#define RR_TRAFFICCONTROL_H

#include <windows.h>

enum {
    TRAFFIC_DIRECTION_FORWARD,
    TRAFFIC_DIRECTION_POSITIVE,
    TRAFFIC_DIRECTION_REVERSE,
    TRAFFIC_DIRECTION_NEGATIVE
};

// The const int * positions below point at four ints laid out as an entity's nZ, nRise, nHeight and nLane.
#define POSITION_Z 0
#define POSITION_LANE 3

extern DWORD g_aTrafficLightKindFlags[4];
#ifdef RR_RECORDS_H
void __fastcall ScheduleEntityRetirement(struct Entity *pEntity);
void __fastcall ScheduleEntityPoolReturn(struct Entity *pEntity);
void HandleTrafficLightDespawnNull(void);
void __fastcall RetireTrafficLightSet(struct TrafficLightSet *pSet);
int __fastcall GetNearbyTrafficLightPhase(struct Entity *pEntity);
struct RoadTile *__fastcall FindTileAtWorldZ(int nPosition, struct RoadTile *pTile);
char __fastcall GetEntityLaneIndex(struct Entity *pEntity, DWORD dwDirection);

void __fastcall ApplyTrafficHeadingFromOffset(struct Entity *pEntity, const int *pOffset, int nMaxSpeed, int nAcceleration);
#else
#include "RECORDS.H"
// ScheduleEntityRetirement @ 0x00437be0 -- __fastcall(ECX = entity).
void __fastcall ScheduleEntityRetirement(struct Entity *);
// ScheduleEntityPoolReturn @ 0x00437c10 -- __fastcall(ECX = entity).
void __fastcall ScheduleEntityPoolReturn(struct Entity *);
void HandleTrafficLightDespawnNull(void);
// RetireTrafficLightSet @ 0x0041f1f0 -- __fastcall(ECX = light set).
void __fastcall RetireTrafficLightSet(struct TrafficLightSet *);
// GetNearbyTrafficLightPhase @ 0x004415b0 -- __fastcall(ECX = entity), phase or -1 in EAX.
int __fastcall GetNearbyTrafficLightPhase(struct Entity *);
// FindTileAtWorldZ @ 0x00449990 -- __fastcall(ECX = world Z, EDX = tile), tile in EAX.
struct RoadTile *__fastcall FindTileAtWorldZ(int, struct RoadTile *);
// GetEntityLaneIndex @ 0x0044a020 -- __fastcall(ECX = entity, EDX = direction), lane in AL.
char __fastcall GetEntityLaneIndex(struct Entity *, DWORD);

// ApplyTrafficHeadingFromOffset @ 0x00449880 -- __fastcall(ECX = entity, EDX = offset), speed and acceleration on stack.
void __fastcall ApplyTrafficHeadingFromOffset(struct Entity *, const int *, int nMaxSpeed, int nAcceleration);
#endif
void __fastcall ApplyEntityHeadingAndSpeed(struct Entity *pEntity, int nHeading, int nMaxSpeed, int nAcceleration);
int __fastcall CalculateFollowSpeed(const int *pPosition, int nCurrent, int nMaximum, int nMinimum,
                                   const int *pTarget, int nTargetSpeed, int nStep, int nRange, int nOffset, DWORD dwDirection);
int __fastcall GetDistanceToward(const int *pPosition, const int *pTarget, DWORD dwDirection);
struct Entity *__fastcall FindEntityOfKindAheadOrBehind(struct Entity *pEntity, DWORD dwMask, char bAhead, int nRange);
#ifndef RR_RENDERREC_H
#include "RENDERREC.H"
// FindEntityOfKindBeside @ 0x00449da0 -- __fastcall(ECX = entity, EDX = kind mask), side on stack; entity in EAX.
struct Entity *__fastcall FindEntityOfKindBeside(struct Entity *, DWORD, char);
// FindEntityOfKindToward @ 0x00449e60 -- __fastcall(ECX = entity, EDX = kind mask), direction and range on stack; entity in EAX.
struct Entity *__fastcall FindEntityOfKindToward(struct Entity *, DWORD, DWORD, int);
// FindEntityOfKindInLane @ 0x0044a070 -- __fastcall(ECX = entity, DL = lane), direction, mask and range on stack; entity in EAX.
struct Entity *__fastcall FindEntityOfKindInLane(struct Entity *, char, DWORD, DWORD, int);
#endif

#endif
