#ifndef RR_RACERCONTACT_H
#define RR_RACERCONTACT_H

#include "BIKEIMPACT.H"

void __fastcall HandleRiderCollisionResponse(struct Rider *pRider);
void __fastcall HandleBikeCollisionResponse(struct Racer *pBike);
void __fastcall ClampRiderToWorldEdge(struct Rider *pRider, char bReason);

#endif
