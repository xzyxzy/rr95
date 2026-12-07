#ifndef RR95_LAN_LOBBY_BRIDGE_H
#define RR95_LAN_LOBBY_BRIDGE_H

void rr95_lan_transport_choices(unsigned char *modem, unsigned char *ipx, int *transport);
unsigned long rr95_lan_game_list(int transport, void *roster_head, void *chosen);
int rr95_lan_message_box(const unsigned char *buffer);
int rr95_lan_message_end(int result);

#endif
