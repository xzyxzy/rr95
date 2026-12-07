#ifndef RR_TRAFFICVIEW_H
#define RR_TRAFFICVIEW_H

#include "SPRITEQUAD.H"

#ifdef RR_RECORDS_H
int __fastcall ComputeVectorAngle(int nX, int nY);
// Without ComputeRacerViewAngles, UpdateRacerMovement and seventeen other functions
// move.
void __fastcall ComputeRacerViewAngles(struct Entity *pEntity, int *pAngles, struct TileView *pView);
void __fastcall SelectRacerAnimFrame(struct Entity *pEntity, struct TileView *pView);
void __fastcall DrawTrafficVehicleSprite(struct Entity *pEntity, struct TileView *pView);
void __fastcall HandleTrafficVehicleCollision(struct TrafficVehicle *pEntity);
#else
#include "RECORDS.H"
int __fastcall ComputeVectorAngle(int, int);
// ComputeRacerViewAngles @ 0x00413ae0 -- __fastcall(ECX = entity, EDX = angles), view on stack.
void __fastcall ComputeRacerViewAngles(struct Entity *, int *, struct TileView *);
// SelectRacerAnimFrame @ 0x0043af60 -- __fastcall(ECX = entity, EDX = view).
void __fastcall SelectRacerAnimFrame(struct Entity *, struct TileView *);
// DrawTrafficVehicleSprite @ 0x00446830 -- __fastcall(ECX = entity, EDX = view).
void __fastcall DrawTrafficVehicleSprite(struct Entity *, struct TileView *);
// Without HandleTrafficVehicleCollision, SelectRacerAnimFrame and CanHazardActorEnterLane move.
// HandleTrafficVehicleCollision @ 0x0044efa0 -- __fastcall(ECX = traffic vehicle).
void __fastcall HandleTrafficVehicleCollision(struct TrafficVehicle *);
#endif

#endif
