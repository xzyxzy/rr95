#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <windows.h>

#include "lan_adapter.h"
#include "../compat/lan_adapter_bridge.h"
#include "../settings/settings_schema.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void shim_log(const char *format, ...);

enum { REFRESH_MS = 3000, PACKET_LIMIT = 512, SUMMARY_BYTES = 512 };

static uint32_t forced;
static int loopback;
static RR95LanAdapter cache[RR95_LAN_MAX_ADAPTERS];
static size_t cache_count;
static DWORD cache_tick;
static bool cache_valid;
static char summary[SUMMARY_BYTES];

static bool link_local(uint32_t address) { return (address & 0xffff0000u) == 0xa9fe0000u; }

bool rr95_lan_parse_address(const char *text, uint32_t *address)
{
    uint32_t value = 0;
    const char *cursor = text;
    if (!text || !address) return false;
    for (int part = 0; part < 4; ++part) {
        if (part && *cursor++ != '.') return false;
        if (*cursor < '0' || *cursor > '9') return false;
        unsigned int number = 0;
        int digits = 0;
        while (*cursor >= '0' && *cursor <= '9') {
            if (++digits > 3) return false;
            number = number * 10 + (unsigned int)(*cursor++ - '0');
        }
        if (number > 255) return false;
        value = value << 8 | number;
    }
    if (*cursor) return false;
    *address = value;
    return true;
}

bool rr95_lan_usable_address(uint32_t address)
{
    uint32_t top = address >> 24;
    return address && top != 0 && top != 127 && top < 224;
}

int rr95_lan_compare(const RR95LanAdapter *a, const RR95LanAdapter *b)
{
    if (a->gateway != b->gateway) return a->gateway ? -1 : 1;
    if (link_local(a->address) != link_local(b->address)) return link_local(a->address) ? 1 : -1;
    if (a->physical != b->physical) return a->physical ? -1 : 1;
    if (a->metric != b->metric) return a->metric < b->metric ? -1 : 1;
    if (a->index != b->index) return a->index < b->index ? -1 : 1;
    return a->address < b->address ? -1 : a->address > b->address;
}

const RR95LanAdapter *rr95_lan_find(const RR95LanAdapter *adapters, size_t count, uint32_t address)
{
    for (size_t i = 0; i < count; ++i) {
        if (adapters[i].address == address) return &adapters[i];
    }
    return NULL;
}

const RR95LanAdapter *rr95_lan_preferred(const RR95LanAdapter *adapters, size_t count, uint32_t forced_address)
{
    const RR95LanAdapter *best = forced_address ? rr95_lan_find(adapters, count, forced_address) : NULL;
    if (best) return best;
    for (size_t i = 0; i < count; ++i) {
        if (rr95_lan_usable_address(adapters[i].address) && (!best || rr95_lan_compare(&adapters[i], best) < 0))
            best = &adapters[i];
    }
    return best;
}

static bool same_subnet_better(const RR95LanAdapter *a, const RR95LanAdapter *b)
{
    if (a->metric != b->metric) return a->metric < b->metric;
    return rr95_lan_compare(a, b) < 0;
}

size_t rr95_lan_targets(const RR95LanAdapter *adapters, size_t count, uint32_t forced_address,
                        RR95LanTarget *targets, size_t capacity)
{
    const RR95LanAdapter *chosen[RR95_LAN_MAX_ADAPTERS];
    size_t used = 0;
    const RR95LanAdapter *only = forced_address ? rr95_lan_find(adapters, count, forced_address) : NULL;
    for (size_t i = 0; i < count; ++i) {
        const RR95LanAdapter *adapter = &adapters[i];
        uint32_t broadcast = adapter->address | ~adapter->mask;
        if ((only && adapter != only) || !rr95_lan_usable_address(adapter->address)) continue;
        if (!adapter->mask || broadcast == adapter->address || (adapter->address & adapter->mask) == adapter->address)
            continue;
        size_t slot = 0;
        while (slot < used && (chosen[slot]->address | ~chosen[slot]->mask) != broadcast) ++slot;
        if (slot < used) {
            if (same_subnet_better(adapter, chosen[slot])) chosen[slot] = adapter;
        } else if (used < RR95_LAN_MAX_ADAPTERS) {
            chosen[used++] = adapter;
        }
    }
    for (size_t i = 1; i < used; ++i) {
        for (size_t j = i; j > 0 && rr95_lan_compare(chosen[j], chosen[j - 1]) < 0; --j) {
            const RR95LanAdapter *swap = chosen[j];
            chosen[j] = chosen[j - 1];
            chosen[j - 1] = swap;
        }
    }
    if (used > capacity) used = capacity;
    for (size_t i = 0; i < used; ++i) {
        targets[i].source = chosen[i]->address;
        targets[i].broadcast = chosen[i]->address | ~chosen[i]->mask;
    }
    return used;
}

uint32_t rr95_lan_source_for(const RR95LanAdapter *adapters, size_t count, uint32_t forced_address,
                             uint32_t peer, uint32_t best_index)
{
    const RR95LanAdapter *pick = forced_address ? rr95_lan_find(adapters, count, forced_address) : NULL;
    if (pick) return pick->address;
    for (int pass = 0; pass < 3 && !pick; ++pass) {
        for (size_t i = 0; i < count && !pick; ++i) {
            const RR95LanAdapter *adapter = &adapters[i];
            bool on_link = adapter->mask && (adapter->address & adapter->mask) == (peer & adapter->mask);
            bool on_index = best_index && adapter->index == best_index;
            if (!rr95_lan_usable_address(adapter->address)) continue;
            if ((pass == 0 && on_index && on_link) || (pass == 1 && on_index) || (pass == 2 && on_link))
                pick = adapter;
        }
    }
    if (!pick) pick = rr95_lan_preferred(adapters, count, 0);
    return pick ? pick->address : 0;
}

void rr95_lan_stamp(void *packet, int length, uint32_t address)
{
    if (!packet || length < 8) return;
    uint32_t value = htonl(address);
    memcpy((unsigned char *)packet + 4, &value, sizeof value);
}

size_t rr95_lan_read_adapters(RR95LanAdapter *adapters, size_t capacity)
{
    ULONG flags = GAA_FLAG_INCLUDE_GATEWAYS | GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER;
    ULONG bytes = 16384;
    IP_ADAPTER_ADDRESSES *list = NULL;
    ULONG result = ERROR_BUFFER_OVERFLOW;
    for (int attempt = 0; attempt < 3 && result == ERROR_BUFFER_OVERFLOW; ++attempt) {
        free(list);
        list = malloc(bytes);
        if (!list) return 0;
        result = GetAdaptersAddresses(AF_INET, flags, NULL, list, &bytes);
    }
    size_t count = 0;
    if (result == NO_ERROR) {
        for (IP_ADAPTER_ADDRESSES *item = list; item && count < capacity; item = item->Next) {
            if (item->OperStatus != IfOperStatusUp || item->IfType == IF_TYPE_SOFTWARE_LOOPBACK) continue;
            bool gateway = false;
            for (IP_ADAPTER_GATEWAY_ADDRESS_LH *route = item->FirstGatewayAddress; route; route = route->Next) {
                const struct sockaddr_in *inet = (const struct sockaddr_in *)route->Address.lpSockaddr;
                if (inet && inet->sin_family == AF_INET && inet->sin_addr.s_addr) gateway = true;
            }
            for (IP_ADAPTER_UNICAST_ADDRESS *unicast = item->FirstUnicastAddress; unicast && count < capacity;
                 unicast = unicast->Next) {
                const struct sockaddr_in *inet = (const struct sockaddr_in *)unicast->Address.lpSockaddr;
                if (!inet || inet->sin_family != AF_INET || unicast->DadState == IpDadStateDuplicate
                    || unicast->DadState == IpDadStateInvalid || unicast->DadState == IpDadStateTentative) continue;
                unsigned int prefix = unicast->OnLinkPrefixLength > 32 ? 32 : unicast->OnLinkPrefixLength;
                RR95LanAdapter *adapter = &adapters[count];
                adapter->address = ntohl(inet->sin_addr.s_addr);
                adapter->mask = prefix ? 0xffffffffu << (32 - prefix) : 0;
                adapter->index = item->IfIndex;
                adapter->metric = item->Ipv4Metric;
                adapter->gateway = gateway;
                adapter->physical = item->IfType == IF_TYPE_ETHERNET_CSMACD || item->IfType == IF_TYPE_IEEE80211;
                if (rr95_lan_usable_address(adapter->address)) ++count;
            }
        }
    }
    free(list);
    return count;
}

static void format_address(char *text, size_t bytes, uint32_t address)
{
    snprintf(text, bytes, "%u.%u.%u.%u", (unsigned)(address >> 24), (unsigned)(address >> 16 & 0xff),
             (unsigned)(address >> 8 & 0xff), (unsigned)(address & 0xff));
}

static void refresh(void)
{
    DWORD now = GetTickCount();
    if (cache_valid && now - cache_tick < REFRESH_MS) return;
    cache_count = rr95_lan_read_adapters(cache, RR95_LAN_MAX_ADAPTERS);
    cache_tick = now;
    cache_valid = true;

    RR95LanTarget targets[RR95_LAN_MAX_ADAPTERS];
    size_t count = rr95_lan_targets(cache, cache_count, forced, targets, RR95_LAN_MAX_ADAPTERS);
    char line[SUMMARY_BYTES] = "";
    size_t length = 0;
    for (size_t i = 0; i < count && length < sizeof line; ++i) {
        char source[16], broadcast[16];
        format_address(source, sizeof source, targets[i].source);
        format_address(broadcast, sizeof broadcast, targets[i].broadcast);
        length += (size_t)snprintf(line + length, sizeof line - length, "%s%s to %s", i ? ", " : "", source, broadcast);
    }
    if (strcmp(line, summary)) {
        snprintf(summary, sizeof summary, "%s", line);
        if (forced && !rr95_lan_find(cache, cache_count, forced))
            shim_log("lan: lan_address is not on this PC, choosing adapters automatically");
        shim_log("lan: announcing races %s", count ? summary : "on no adapter, using the original broadcast");
    }
}

uint32_t rr95_lan_forced_address(void) { return forced; }

void rr95_lan_set_loopback(int copy) { loopback = copy == 1 || copy == 2 ? copy : 0; }

int rr95_lan_loopback(void) { return loopback; }

uint32_t rr95_lan_loopback_address(int copy, bool peer)
{
    if (copy != 1 && copy != 2) return 0;
    return 0x7f000000u | (uint32_t)(peer ? 3 - copy : copy);
}

bool rr95_lan_startup(RRSettings *settings)
{
    static const char automatic[] = "auto";
    RRSettingsKey *key = NULL;
    forced = 0;
    cache_valid = false;
    snprintf(summary, sizeof summary, "?");
    if (!settings || rr_settings_open_key(settings, RR_SCHEMA_KEY, true, &key) != RR_OK) return false;
    char text[32];
    size_t bytes = sizeof text;
    RRSettingType type;
    RRStatus status = rr_settings_get(key, "RR95LanAddress", &type, text, &bytes);
    if (status == RR_ERROR_NOT_FOUND) {
        status = rr_settings_set(key, "RR95LanAddress", RR_SETTING_STRING, automatic, sizeof automatic);
    } else if (status == RR_OK && type == RR_SETTING_STRING && bytes && !text[bytes - 1]) {
        uint32_t address;
        if (rr95_lan_parse_address(text, &address) && rr95_lan_usable_address(address)) forced = address;
        else if (text[0] && _stricmp(text, automatic))
            shim_log("lan: lan_address \"%s\" is not a usable IPv4 address, choosing adapters automatically", text);
    } else {
        shim_log("lan: unreadable lan_address, choosing adapters automatically");
        status = RR_OK;
    }
    rr_settings_close_key(key);
    if (loopback) {
        char self[16], peer[16];
        format_address(self, sizeof self, rr95_lan_loopback_address(loopback, false));
        format_address(peer, sizeof peer, rr95_lan_loopback_address(loopback, true));
        shim_log("lan: test loopback, this copy uses %s only and announces races to %s", self, peer);
    }
    return status == RR_OK && rr_settings_flush(settings) == RR_OK;
}

unsigned long rr95_lan_local_address(const void *host)
{
    const struct hostent *entry = host;
    if (loopback) return htonl(rr95_lan_loopback_address(loopback, false));
    refresh();
    const RR95LanAdapter *adapter = rr95_lan_preferred(cache, cache_count, forced);
    if (adapter) return htonl(adapter->address);
    if (entry && entry->h_addr_list && entry->h_addr_list[0]) return *(const u_long *)entry->h_addr_list[0];
    return htonl(INADDR_ANY);
}

unsigned long rr95_lan_bind_address(void)
{
    return htonl(loopback ? rr95_lan_loopback_address(loopback, false) : INADDR_ANY);
}

const char *rr95_lan_object_name(const char *name) { return loopback ? NULL : name; }

void *rr95_lan_event(void *security, int manual, int initial, const char *name)
{
    return CreateEventA(security, manual, initial, rr95_lan_object_name(name));
}

void *rr95_lan_semaphore(void *security, long initial, long maximum, const char *name)
{
    return CreateSemaphoreA(security, initial, maximum, rr95_lan_object_name(name));
}

static int loopback_announce(unsigned char *copy, int length, unsigned short port)
{
    static bool warned;
    SOCKET handle = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    struct sockaddr_in local, remote;
    bool sent = false;
    memset(&local, 0, sizeof local);
    local.sin_family = AF_INET;
    local.sin_addr.s_addr = htonl(rr95_lan_loopback_address(loopback, false));
    remote = local;
    remote.sin_port = port;
    remote.sin_addr.s_addr = htonl(rr95_lan_loopback_address(loopback, true));
    rr95_lan_stamp(copy, length, rr95_lan_loopback_address(loopback, false));
    if (handle != INVALID_SOCKET) {
        sent = !bind(handle, (const struct sockaddr *)&local, sizeof local) &&
               sendto(handle, (const char *)copy, length, 0, (const struct sockaddr *)&remote, sizeof remote) == length;
        closesocket(handle);
    }
    if (!sent && !warned) shim_log("lan: test loopback announcement failed (%d)", WSAGetLastError());
    warned = warned || !sent;
    return 1;
}

int rr95_lan_broadcast(int udp, const void *packet, int length, unsigned short port)
{
    unsigned char copy[PACKET_LIMIT];
    RR95LanTarget targets[RR95_LAN_MAX_ADAPTERS];
    int sent = 0;
    if (!udp || !packet || length <= 0 || length > (int)sizeof copy) return 0;
    memcpy(copy, packet, (size_t)length);
    if (loopback) return loopback_announce(copy, length, port);
    refresh();
    size_t count = rr95_lan_targets(cache, cache_count, forced, targets, RR95_LAN_MAX_ADAPTERS);
    for (size_t i = 0; i < count; ++i) {
        SOCKET handle = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        BOOL enabled = TRUE;
        struct sockaddr_in local, remote;
        if (handle == INVALID_SOCKET) continue;
        memset(&local, 0, sizeof local);
        local.sin_family = AF_INET;
        local.sin_addr.s_addr = htonl(targets[i].source);
        remote = local;
        remote.sin_port = port;
        remote.sin_addr.s_addr = htonl(targets[i].broadcast);
        rr95_lan_stamp(copy, length, targets[i].source);
        if (!setsockopt(handle, SOL_SOCKET, SO_BROADCAST, (const char *)&enabled, sizeof enabled)
            && !bind(handle, (const struct sockaddr *)&local, sizeof local)
            && sendto(handle, (const char *)copy, length, 0, (const struct sockaddr *)&remote, sizeof remote) == length)
            sent = 1;
        closesocket(handle);
    }
    return sent;
}

int rr95_lan_received(int udp, int result, void *packet, const void *from)
{
    const struct sockaddr_in *sender = from;
    if (udp && result >= 8 && sender && sender->sin_family == AF_INET && sender->sin_addr.s_addr)
        rr95_lan_stamp(packet, result, ntohl(sender->sin_addr.s_addr));
    return result;
}

void rr95_lan_join_address(int udp, void *join, const void *host)
{
    const struct sockaddr_in *peer = host;
    DWORD best = 0;
    if (!udp || !join || !peer || !peer->sin_addr.s_addr) return;
    if (loopback) {
        rr95_lan_stamp(join, 8, rr95_lan_loopback_address(loopback, false));
        return;
    }
    refresh();
    if (GetBestInterface(peer->sin_addr.s_addr, &best) != NO_ERROR) best = 0;
    uint32_t source = rr95_lan_source_for(cache, cache_count, forced, ntohl(peer->sin_addr.s_addr), best);
    if (source) rr95_lan_stamp(join, 8, source);
}
