#ifndef RR_NEARBYNET_H
#define RR_NEARBYNET_H

#include "RACEWIRE.H"
#include "OBJPOOL.H"

enum {
    NEARBY_TRAFFIC = 0x10, NEARBY_HAZARD = 0x20, NEARBY_LIGHTS = 0x3c0,
    NEARBY_REAR_RANGE = 0x2d00, NEARBY_FRONT_RANGE = 0x4600
};

extern RaceStatePacket g_abNetHazardRecords[NETWORK_CLIENT_COUNT];
extern RaceStatePacket g_abNetTrafficRecords[NETWORK_CLIENT_COUNT];
extern RaceStatePacket g_abNetLightRecords[NETWORK_CLIENT_COUNT];
extern DWORD g_dwNetTrafficPending;
extern ObjList *g_pEntityList;
extern int g_nNetworkRiderAhead, g_nNetworkRiderBehind;
extern short g_wPendingLightId;
extern BYTE g_bPendingLightPhase;

int __fastcall SendTrafficSnapshot(struct TrafficVehicle *pEntity, struct Racer *pRacer);
void __fastcall SendTrafficLightSnapshot(struct TrafficLight *pEntity, short nFirstId, char bFirstPhase, struct Racer *pRacer);
void __fastcall SendHazardSnapshot(struct HazardActor *pEntity, struct Racer *pRacer);
void ReplicateNearbyRiders(void);
void __fastcall FindNearestNetworkRiders(struct Racer *pRacer, struct Racer **ppAhead, struct Racer **ppBehind);
void StoreRacerPositions(void);
void __fastcall QueueRearTrafficPackets(int nPosition, struct Racer *pRacer);
void __fastcall QueueNearbyEntityPackets(int nPosition, struct Racer *pRacer);
void __fastcall UpdateEntity(struct Entity *pEntity, int nFrame, char bCull);

#endif
