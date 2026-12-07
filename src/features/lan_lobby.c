#include <windows.h>

#include "lan_lobby.h"

#include <stdio.h>
#include <string.h>

static const int status_text[] = {409, 410, 411};
static const int cars_text[] = {387, 386};
static const int bikers_text[] = {501, 502, 503};

void rr95_lan_transport_choices(unsigned char *modem, unsigned char *ipx, int *transport)
{
    if (modem) *modem = 0;
    if (ipx) *ipx = 0;
    if (transport) *transport = RR95_LAN_TCPIP;
}

void rr95_lan_list_reset(RR95LanList *list)
{
    memset(list, 0, sizeof *list);
}

static int find(const RR95LanRace *races, int count, const uint8_t *address)
{
    for (int i = 0; i < count; ++i)
        if (!memcmp(races[i].address, address, RR95_LAN_ADDRESS_BYTES)) return i;
    return -1;
}

bool rr95_lan_list_update(RR95LanList *list, const RR95LanRace *races, int count)
{
    if (count < 0) count = 0;
    if (count > RR95_LAN_MAX_RACES) count = RR95_LAN_MAX_RACES;
    int selected = list->selected;
    if (list->count && selected < list->count) {
        int moved = find(races, count, list->races[selected].address);
        if (moved >= 0) selected = moved;
    }
    if (selected >= count) selected = count ? count - 1 : 0;
    if (selected < 0) selected = 0;
    bool changed = count != list->count || selected != list->selected ||
                   (count && memcmp(list->races, races, (size_t)count * sizeof *races));
    if (count) memmove(list->races, races, (size_t)count * sizeof *races);
    list->count = count;
    list->selected = selected;
    return changed;
}

bool rr95_lan_list_select(RR95LanList *list, int index)
{
    if (index < 0 || index >= list->count || index == list->selected) return false;
    list->selected = index;
    return true;
}

bool rr95_lan_list_move(RR95LanList *list, int delta)
{
    if (!list->count) return false;
    int index = list->selected + delta;
    if (index < 0) index = 0;
    if (index >= list->count) index = list->count - 1;
    return rr95_lan_list_select(list, index);
}

int rr95_lan_list_scroll(RR95LanList *list, int visible)
{
    if (visible < 1) visible = 1;
    if (list->selected < list->scroll) list->scroll = list->selected;
    if (list->selected >= list->scroll + visible) list->scroll = list->selected - visible + 1;
    int last = list->count > visible ? list->count - visible : 0;
    if (list->scroll > last) list->scroll = last;
    if (list->scroll < 0) list->scroll = 0;
    return list->scroll;
}

bool rr95_lan_race_joinable(const RR95LanRace *race)
{
    return race && !race->status;
}

const RR95LanRace *rr95_lan_list_choice(const RR95LanList *list)
{
    if (list->selected < 0 || list->selected >= list->count) return NULL;
    const RR95LanRace *race = &list->races[list->selected];
    return rr95_lan_race_joinable(race) ? race : NULL;
}

static const char *text(char *const *locale, int id)
{
    return locale && locale[id] ? locale[id] : "";
}

const char *rr95_lan_cell(const RR95LanRace *race, int column, char *const *locale, char *buffer, size_t bytes)
{
    if (!buffer || !bytes) return "";
    buffer[0] = 0;
    if (!race) return buffer;
    switch (column) {
    case 0: snprintf(buffer, bytes, "%s", race->name); break;
    case 1: snprintf(buffer, bytes, "%d", race->level + 1); break;
    case 2: snprintf(buffer, bytes, "%d", race->free_slots); break;
    case 3: if (race->mode < 3) snprintf(buffer, bytes, "%s", text(locale, bikers_text[race->mode])); break;
    case 4: if (race->cars < 2) snprintf(buffer, bytes, "%s", text(locale, cars_text[race->cars])); break;
    case 5: if (race->status < 3) snprintf(buffer, bytes, "%s", text(locale, status_text[race->status])); break;
    default: break;
    }
    return buffer;
}

void rr95_lan_message_open(RR95LanMessage *message, bool cancelable, uint64_t now)
{
    message->cancelable = cancelable;
    message->opened_ms = now;
    InterlockedExchange(&message->result, 0);
    InterlockedExchange(&message->ended, 0);
    InterlockedExchange(&message->open, 1);
}

bool rr95_lan_message_finish(RR95LanMessage *message, int result)
{
    if (!InterlockedCompareExchange(&message->open, 1, 1)) return false;
    if (InterlockedCompareExchange(&message->ended, 0, 0)) return true;
    InterlockedExchange(&message->result, result);
    InterlockedExchange(&message->ended, 1);
    return true;
}

bool rr95_lan_message_cancel(RR95LanMessage *message)
{
    return message->cancelable && rr95_lan_message_finish(message, RR95_LAN_MESSAGE_CANCELED);
}

bool rr95_lan_message_done(RR95LanMessage *message, uint64_t now, int *result)
{
    if (!InterlockedCompareExchange(&message->open, 1, 1)) return false;
    if (!message->cancelable && now - message->opened_ms >= RR95_LAN_MESSAGE_TIMEOUT_MS)
        rr95_lan_message_finish(message, RR95_LAN_MESSAGE_TIMED_OUT);
    if (!InterlockedCompareExchange(&message->ended, 1, 1)) return false;
    if (result) *result = (int)InterlockedCompareExchange(&message->result, 0, 0);
    return true;
}

void rr95_lan_message_close(RR95LanMessage *message)
{
    InterlockedExchange(&message->open, 0);
}
