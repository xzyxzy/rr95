#ifndef RR95_LAN_LOBBY_H
#define RR95_LAN_LOBBY_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum {
    RR95_LAN_MAX_RACES = 32,
    RR95_LAN_NAME_BYTES = 20,
    RR95_LAN_ADDRESS_BYTES = 16,
    RR95_LAN_COLUMNS = 6,
    RR95_LAN_MODEM = 388,
    RR95_LAN_TCPIP = 389,
    RR95_LAN_IPX = 390,
    RR95_LAN_MESSAGE_TIMEOUT_MS = 5000,
    RR95_LAN_MESSAGE_CANCELED = 2,
    RR95_LAN_MESSAGE_TIMED_OUT = 4
};

typedef struct RR95LanRace {
    uint8_t address[RR95_LAN_ADDRESS_BYTES];
    uint8_t level, free_slots, status, mode, cars;
    char name[RR95_LAN_NAME_BYTES + 1];
} RR95LanRace;

typedef struct RR95LanList {
    RR95LanRace races[RR95_LAN_MAX_RACES];
    int count, selected, scroll;
} RR95LanList;

typedef struct RR95LanMessage {
    volatile long open, ended, result;
    bool cancelable;
    uint64_t opened_ms;
} RR95LanMessage;

void rr95_lan_transport_choices(unsigned char *modem, unsigned char *ipx, int *transport);

void rr95_lan_list_reset(RR95LanList *list);
bool rr95_lan_list_update(RR95LanList *list, const RR95LanRace *races, int count);
bool rr95_lan_list_move(RR95LanList *list, int delta);
bool rr95_lan_list_select(RR95LanList *list, int index);
int rr95_lan_list_scroll(RR95LanList *list, int visible);
bool rr95_lan_race_joinable(const RR95LanRace *race);
const RR95LanRace *rr95_lan_list_choice(const RR95LanList *list);
const char *rr95_lan_cell(const RR95LanRace *race, int column, char *const *locale, char *buffer, size_t bytes);

void rr95_lan_message_open(RR95LanMessage *message, bool cancelable, uint64_t now);
bool rr95_lan_message_finish(RR95LanMessage *message, int result);
bool rr95_lan_message_cancel(RR95LanMessage *message);
bool rr95_lan_message_done(RR95LanMessage *message, uint64_t now, int *result);
void rr95_lan_message_close(RR95LanMessage *message);

#endif
