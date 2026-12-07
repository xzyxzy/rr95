#ifndef RR_RACERVIS_H
#define RR_RACERVIS_H

#include "TRAFFICVIEW.H"

DWORD __fastcall LookupRiderRemapSlot(struct Rider *pRider);
DWORD __fastcall FindBikeRemapSlot(struct Racer *pBike);
void __fastcall DrawBikeSpritePasses(struct Racer *pBike, struct TileView *pView);
void __fastcall ApplyRacerShadowRemap(struct Entity *pEntity);
DWORD __fastcall ResolveRacerRemapIndex(struct Entity *pEntity);
void __fastcall BindSpriteRemapSurface(struct Entity *pEntity, DWORD dwRemap);
void __fastcall RefreshRacerSkinRemap(struct Entity *pEntity);
void __fastcall DrawRiderSpriteAndHazardEffect(struct Rider *pRider, struct TileView *pView);

#endif
