#ifndef RR95_LAN_ADAPTER_H
#define RR95_LAN_ADAPTER_H

#include "rr95/settings.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { RR95_LAN_MAX_ADAPTERS = 16 };

typedef struct RR95LanAdapter {
    uint32_t address;
    uint32_t mask;
    uint32_t index;
    uint32_t metric;
    bool gateway;
    bool physical;
} RR95LanAdapter;

typedef struct RR95LanTarget {
    uint32_t source;
    uint32_t broadcast;
} RR95LanTarget;

bool rr95_lan_startup(RRSettings *settings);
uint32_t rr95_lan_forced_address(void);
void rr95_lan_set_loopback(int copy);
int rr95_lan_loopback(void);
const char *rr95_lan_object_name(const char *name);
uint32_t rr95_lan_loopback_address(int copy, bool peer);

bool rr95_lan_parse_address(const char *text, uint32_t *address);
bool rr95_lan_usable_address(uint32_t address);
int rr95_lan_compare(const RR95LanAdapter *a, const RR95LanAdapter *b);
const RR95LanAdapter *rr95_lan_find(const RR95LanAdapter *adapters, size_t count, uint32_t address);
const RR95LanAdapter *rr95_lan_preferred(const RR95LanAdapter *adapters, size_t count, uint32_t forced);
size_t rr95_lan_targets(const RR95LanAdapter *adapters, size_t count, uint32_t forced,
                        RR95LanTarget *targets, size_t capacity);
uint32_t rr95_lan_source_for(const RR95LanAdapter *adapters, size_t count, uint32_t forced,
                             uint32_t peer, uint32_t best_index);
void rr95_lan_stamp(void *packet, int length, uint32_t address);
size_t rr95_lan_read_adapters(RR95LanAdapter *adapters, size_t capacity);

#endif
