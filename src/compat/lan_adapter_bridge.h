#ifndef RR95_LAN_ADAPTER_BRIDGE_H
#define RR95_LAN_ADAPTER_BRIDGE_H

unsigned long rr95_lan_local_address(const void *host);
unsigned long rr95_lan_bind_address(void);
void *rr95_lan_event(void *security, int manual, int initial, const char *name);
void *rr95_lan_semaphore(void *security, long initial, long maximum, const char *name);
int rr95_lan_broadcast(int udp, const void *packet, int length, unsigned short port);
int rr95_lan_received(int udp, int result, void *packet, const void *from);
void rr95_lan_join_address(int udp, void *join, const void *host);

#endif
