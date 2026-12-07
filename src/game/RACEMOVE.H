#ifndef RR_RACEMOVE_H
#define RR_RACEMOVE_H

#include "RACEWIRE.H"

enum { MOVEMENT_BIKE = 0x04, MOVEMENT_RIDER = 0x08, MOVEMENT_TILE_SIZE = 0x100 };

void __fastcall SendForkChoice(struct Racer *pRacer, int nBranch, int nPosition);
#ifndef RR_RENDERREC_H
#include "RENDERREC.H"
// BuildForkChoiceMessage @ 0x00432d00 -- __fastcall(ECX = racer, EDX = branch), position on stack.
void __fastcall BuildForkChoiceMessage(struct Racer *, int, int);
// LatchForkBranch @ 0x004540e0 -- __fastcall(ECX = branch).
void __fastcall LatchForkBranch(int);
// ShiftRacerPosition @ 0x00439250 -- __fastcall(ECX = entity, EDX = distance), integration flag on stack.
void __fastcall ShiftRacerPosition(struct Entity *, int, BYTE);
// UpdateRacerNode @ 0x00439390 -- __fastcall(ECX = entity, EDX = distance).
void __fastcall UpdateRacerNode(struct Entity *, int);
#endif
// MoveRacerForward @ 0x00439270 -- __fastcall(ECX = entity, EDX = distance), integration flag on stack.
void __fastcall MoveRacerForward(struct Entity *, int, BYTE);
void __fastcall IntegrateStepCurveAndGrade(struct Entity *pRacer);
void __fastcall IntegratePassiveMotion(struct Entity *pRacer);
void __fastcall ClampRacerToTrackBounds(struct Entity *pRacer);
void __fastcall UpdatePassiveEntityMotion(struct Entity *pRacer);
void __fastcall MoveHazardActor(struct HazardActor *pEntity);

#endif
