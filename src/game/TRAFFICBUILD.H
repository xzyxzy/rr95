#ifndef RR_TRAFFICBUILD_H
#define RR_TRAFFICBUILD_H

#include "ACTORNET.H"
#include "ANIMCHAN.H"

extern DWORD g_adwTrafficEntityTemplate[0x68 / 4];
extern DWORD g_aTrafficTypeTemplateRows[4][6];
// The template dword a row is copied over: nHalfWidth, in EntityTemplate's layout.
#define TRAFFIC_TEMPLATE_ROW 17
void __fastcall InitializeTrafficVehicleAnim(AnimChannel *pChannel, signed char bType);
void __fastcall RebuildTrafficVehicleFromPacket(const struct TrafficReplicationPacket *pRecord);
void __fastcall ReceiveTrafficPacket(const struct TrafficReplicationPacket *pRecord);

#endif
