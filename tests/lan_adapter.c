#include <winsock2.h>
#include <windows.h>

#include "../src/features/lan_adapter.h"
#include "../src/compat/lan_adapter_bridge.h"
#include "../src/settings/settings_schema.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static int failures;
static char last_log[256];

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)
#define IP(a, b, c, d) ((uint32_t)(a) << 24 | (uint32_t)(b) << 16 | (uint32_t)(c) << 8 | (uint32_t)(d))
#define MASK(bits) ((bits) ? 0xffffffffu << (32 - (bits)) : 0u)

void shim_log(const char *format, ...)
{
    va_list args;
    va_start(args, format);
    vsnprintf(last_log, sizeof last_log, format, args);
    va_end(args);
}

static RR95LanAdapter adapter(uint32_t address, int bits, uint32_t index, uint32_t metric, bool gateway, bool physical)
{
    RR95LanAdapter value = {address, MASK(bits), index, metric, gateway, physical};
    return value;
}

static const RR95LanAdapter this_pc[] = {
    {IP(172, 20, 0, 1), MASK(20), 43, 5000, false, true},
    {IP(10, 14, 0, 2), MASK(16), 12, 1, false, false},
    {IP(192, 168, 50, 23), MASK(24), 18, 30, true, true},
};

static void test_parse(void)
{
    uint32_t value = 0;
    CHECK(rr95_lan_parse_address("192.168.50.23", &value) && value == IP(192, 168, 50, 23));
    CHECK(rr95_lan_parse_address("0.0.0.0", &value) && value == 0);
    CHECK(rr95_lan_parse_address("255.255.255.255", &value) && value == 0xffffffffu);
    CHECK(!rr95_lan_parse_address("auto", &value));
    CHECK(!rr95_lan_parse_address("", &value));
    CHECK(!rr95_lan_parse_address("192.168.50", &value));
    CHECK(!rr95_lan_parse_address("192.168.50.256", &value));
    CHECK(!rr95_lan_parse_address("192.168.50.23 ", &value));
    CHECK(!rr95_lan_parse_address("192.168..23", &value));
    CHECK(!rr95_lan_parse_address("1.2.3.0004", &value));
    CHECK(!rr95_lan_parse_address(NULL, &value));
}

static void test_usable(void)
{
    CHECK(rr95_lan_usable_address(IP(192, 168, 50, 23)));
    CHECK(rr95_lan_usable_address(IP(169, 254, 7, 9)));
    CHECK(!rr95_lan_usable_address(0));
    CHECK(!rr95_lan_usable_address(IP(127, 0, 0, 1)));
    CHECK(!rr95_lan_usable_address(IP(0, 1, 2, 3)));
    CHECK(!rr95_lan_usable_address(IP(224, 0, 0, 1)));
    CHECK(!rr95_lan_usable_address(IP(255, 255, 255, 255)));
}

static void test_preferred(void)
{
    const RR95LanAdapter *best = rr95_lan_preferred(this_pc, 3, 0);
    CHECK(best && best->address == IP(192, 168, 50, 23));
    best = rr95_lan_preferred(this_pc, 3, IP(172, 20, 0, 1));
    CHECK(best && best->address == IP(172, 20, 0, 1));
    best = rr95_lan_preferred(this_pc, 3, IP(192, 168, 9, 9));
    CHECK(best && best->address == IP(192, 168, 50, 23));
    CHECK(!rr95_lan_preferred(this_pc, 0, 0));

    RR95LanAdapter cable[] = {
        adapter(IP(169, 254, 3, 4), 16, 5, 10, false, true),
        adapter(IP(172, 20, 0, 1), 20, 43, 5000, false, true),
    };
    best = rr95_lan_preferred(cable, 2, 0);
    CHECK(best && best->address == IP(172, 20, 0, 1));
    RR95LanAdapter only_cable[] = {adapter(IP(169, 254, 3, 4), 16, 5, 10, false, true)};
    best = rr95_lan_preferred(only_cable, 1, 0);
    CHECK(best && best->address == IP(169, 254, 3, 4));

    RR95LanAdapter vpn[] = {
        adapter(IP(10, 8, 0, 6), 24, 12, 1, true, false),
        adapter(IP(192, 168, 1, 50), 24, 18, 50, true, true),
    };
    best = rr95_lan_preferred(vpn, 2, 0);
    CHECK(best && best->address == IP(192, 168, 1, 50));
}

static bool has_target(const RR95LanTarget *targets, size_t count, uint32_t source, uint32_t broadcast)
{
    for (size_t i = 0; i < count; ++i) {
        if (targets[i].source == source && targets[i].broadcast == broadcast) return true;
    }
    return false;
}

static void test_targets(void)
{
    RR95LanTarget targets[RR95_LAN_MAX_ADAPTERS];
    size_t count = rr95_lan_targets(this_pc, 3, 0, targets, RR95_LAN_MAX_ADAPTERS);
    CHECK(count == 3);
    CHECK(count && targets[0].source == IP(192, 168, 50, 23) && targets[0].broadcast == IP(192, 168, 50, 255));
    CHECK(has_target(targets, count, IP(172, 20, 0, 1), IP(172, 20, 15, 255)));
    CHECK(has_target(targets, count, IP(10, 14, 0, 2), IP(10, 14, 255, 255)));

    count = rr95_lan_targets(this_pc, 3, IP(172, 20, 0, 1), targets, RR95_LAN_MAX_ADAPTERS);
    CHECK(count == 1 && targets[0].source == IP(172, 20, 0, 1));
    count = rr95_lan_targets(this_pc, 3, IP(192, 168, 9, 9), targets, RR95_LAN_MAX_ADAPTERS);
    CHECK(count == 3);
    count = rr95_lan_targets(this_pc, 3, 0, targets, 1);
    CHECK(count == 1 && targets[0].source == IP(192, 168, 50, 23));

    RR95LanAdapter docked[] = {
        adapter(IP(192, 168, 1, 21), 24, 18, 50, true, true),
        adapter(IP(192, 168, 1, 20), 24, 13, 25, true, true),
    };
    count = rr95_lan_targets(docked, 2, 0, targets, RR95_LAN_MAX_ADAPTERS);
    CHECK(count == 1 && targets[0].source == IP(192, 168, 1, 20) && targets[0].broadcast == IP(192, 168, 1, 255));

    RR95LanAdapter odd[] = {
        adapter(IP(10, 0, 0, 1), 32, 1, 1, false, false),
        adapter(IP(10, 0, 0, 4), 31, 2, 1, false, false),
        adapter(IP(10, 0, 0, 5), 31, 3, 1, false, false),
        adapter(IP(10, 1, 0, 0), 16, 4, 1, false, false),
        adapter(IP(10, 2, 0, 7), 0, 5, 1, false, false),
        adapter(IP(127, 0, 0, 1), 8, 6, 1, false, false),
        adapter(IP(169, 254, 3, 4), 16, 7, 10, false, true),
    };
    count = rr95_lan_targets(odd, 7, 0, targets, RR95_LAN_MAX_ADAPTERS);
    CHECK(count == 1 && targets[0].source == IP(169, 254, 3, 4) && targets[0].broadcast == IP(169, 254, 255, 255));
    CHECK(rr95_lan_targets(odd, 0, 0, targets, RR95_LAN_MAX_ADAPTERS) == 0);
}

static void test_source_for(void)
{
    CHECK(rr95_lan_source_for(this_pc, 3, 0, IP(192, 168, 50, 40), 18) == IP(192, 168, 50, 23));
    CHECK(rr95_lan_source_for(this_pc, 3, 0, IP(192, 168, 50, 40), 0) == IP(192, 168, 50, 23));
    CHECK(rr95_lan_source_for(this_pc, 3, 0, IP(172, 20, 8, 9), 43) == IP(172, 20, 0, 1));
    CHECK(rr95_lan_source_for(this_pc, 3, 0, IP(172, 20, 8, 9), 0) == IP(172, 20, 0, 1));
    CHECK(rr95_lan_source_for(this_pc, 3, 0, IP(8, 8, 8, 8), 12) == IP(10, 14, 0, 2));
    CHECK(rr95_lan_source_for(this_pc, 3, 0, IP(8, 8, 8, 8), 0) == IP(192, 168, 50, 23));
    CHECK(rr95_lan_source_for(this_pc, 3, 0, IP(8, 8, 8, 8), 99) == IP(192, 168, 50, 23));
    CHECK(rr95_lan_source_for(this_pc, 3, IP(172, 20, 0, 1), IP(192, 168, 50, 40), 18) == IP(172, 20, 0, 1));
    CHECK(rr95_lan_source_for(this_pc, 0, 0, IP(192, 168, 50, 40), 18) == 0);

    RR95LanAdapter two_on_one[] = {
        adapter(IP(10, 0, 0, 9), 24, 18, 30, true, true),
        adapter(IP(192, 168, 50, 23), 24, 18, 30, true, true),
    };
    CHECK(rr95_lan_source_for(two_on_one, 2, 0, IP(192, 168, 50, 40), 18) == IP(192, 168, 50, 23));
}

static void test_stamp_and_receive(void)
{
    unsigned char packet[0x39];
    struct sockaddr_in from;
    memset(packet, 0xab, sizeof packet);
    rr95_lan_stamp(packet, sizeof packet, IP(192, 168, 50, 23));
    CHECK(packet[3] == 0xab && packet[4] == 192 && packet[5] == 168 && packet[6] == 50 && packet[7] == 23 && packet[8] == 0xab);
    memset(packet, 0xab, sizeof packet);
    rr95_lan_stamp(packet, 7, IP(1, 2, 3, 4));
    CHECK(packet[4] == 0xab);

    memset(&from, 0, sizeof from);
    from.sin_family = AF_INET;
    from.sin_addr.s_addr = htonl(IP(192, 168, 50, 77));
    memset(packet, 0, sizeof packet);
    packet[4] = 172; packet[5] = 20; packet[6] = 192; packet[7] = 1;
    CHECK(rr95_lan_received(1, 0x39, packet, &from) == 0x39);
    CHECK(packet[4] == 192 && packet[5] == 168 && packet[6] == 50 && packet[7] == 77);

    packet[4] = 172;
    CHECK(rr95_lan_received(0, 0x39, packet, &from) == 0x39 && packet[4] == 172);
    CHECK(rr95_lan_received(1, -1, packet, &from) == -1 && packet[4] == 172);
    CHECK(rr95_lan_received(1, 4, packet, &from) == 4 && packet[4] == 172);
    CHECK(rr95_lan_received(1, 0x13, packet, NULL) == 0x13 && packet[4] == 172);
    from.sin_addr.s_addr = 0;
    CHECK(rr95_lan_received(1, 0x13, packet, &from) == 0x13 && packet[4] == 172);
    from.sin_family = AF_UNSPEC;
    from.sin_addr.s_addr = htonl(IP(192, 168, 50, 77));
    CHECK(rr95_lan_received(1, 0x13, packet, &from) == 0x13 && packet[4] == 172);
}

static bool load_setting(const char *path, const char *text, uint32_t *forced, char *saved, size_t saved_bytes)
{
    RRSettings *settings = NULL;
    RRSettingsKey *key = NULL;
    bool ok = rr_settings_open(path, &settings) == RR_OK;
    if (ok && text) {
        ok = rr_settings_open_key(settings, RR_SCHEMA_KEY, true, &key) == RR_OK
            && rr_settings_set(key, "RR95LanAddress", RR_SETTING_STRING, text, strlen(text) + 1) == RR_OK;
        rr_settings_close_key(key);
        key = NULL;
    }
    ok = ok && rr95_lan_startup(settings);
    *forced = rr95_lan_forced_address();
    if (ok && saved) {
        RRSettingType type;
        size_t bytes = saved_bytes;
        ok = rr_settings_open_key(settings, RR_SCHEMA_KEY, false, &key) == RR_OK
            && rr_settings_get(key, "RR95LanAddress", &type, saved, &bytes) == RR_OK && type == RR_SETTING_STRING;
        rr_settings_close_key(key);
    }
    if (settings) ok = rr_settings_close(settings) == RR_OK && ok;
    return ok;
}

static void test_setting(const char *path)
{
    uint32_t forced = 1;
    char saved[32] = "";
    remove(path);
    CHECK(load_setting(path, NULL, &forced, saved, sizeof saved) && forced == 0 && !strcmp(saved, "auto"));
    CHECK(load_setting(path, NULL, &forced, saved, sizeof saved) && forced == 0 && !strcmp(saved, "auto"));
    CHECK(load_setting(path, "192.168.50.23", &forced, NULL, 0) && forced == IP(192, 168, 50, 23));
    CHECK(load_setting(path, NULL, &forced, saved, sizeof saved) && forced == IP(192, 168, 50, 23)
          && !strcmp(saved, "192.168.50.23"));
    last_log[0] = 0;
    CHECK(load_setting(path, "my wifi", &forced, NULL, 0) && forced == 0 && strstr(last_log, "my wifi"));
    last_log[0] = 0;
    CHECK(load_setting(path, "AUTO", &forced, NULL, 0) && forced == 0 && !last_log[0]);
    CHECK(load_setting(path, "", &forced, NULL, 0) && forced == 0 && !last_log[0]);
    CHECK(load_setting(path, "127.0.0.1", &forced, NULL, 0) && forced == 0);
    CHECK(!rr95_lan_startup(NULL));

    FILE *file = fopen(path, "r");
    char line[256];
    bool listed = false;
    while (file && fgets(line, sizeof line, file)) {
        if (!strncmp(line, "lan_address", 11)) listed = true;
    }
    if (file) fclose(file);
    CHECK(listed);
    remove(path);
}

static void test_this_machine(void)
{
    RR95LanAdapter live[RR95_LAN_MAX_ADAPTERS];
    RR95LanTarget targets[RR95_LAN_MAX_ADAPTERS];
    size_t count = rr95_lan_read_adapters(live, RR95_LAN_MAX_ADAPTERS);
    size_t sent = rr95_lan_targets(live, count, 0, targets, RR95_LAN_MAX_ADAPTERS);
    for (size_t i = 0; i < count; ++i) {
        printf("adapter %u: %u.%u.%u.%u/%08x metric %u%s%s\n", (unsigned)live[i].index,
               (unsigned)(live[i].address >> 24), (unsigned)(live[i].address >> 16 & 0xff),
               (unsigned)(live[i].address >> 8 & 0xff), (unsigned)(live[i].address & 0xff), (unsigned)live[i].mask,
               (unsigned)live[i].metric, live[i].gateway ? " gateway" : "", live[i].physical ? " physical" : "");
    }
    for (size_t i = 0; i < sent; ++i) {
        const RR95LanAdapter *own = rr95_lan_find(live, count, targets[i].source);
        if (own) {
            unsigned char join[0x13], host[0x39];
            struct sockaddr_in peer;
            uint32_t network = own->address & own->mask, neighbor = network + 1 == own->address ? network + 2 : network + 1;
            memset(&peer, 0, sizeof peer);
            peer.sin_family = AF_INET;
            peer.sin_addr.s_addr = htonl(neighbor);
            memcpy(host, &peer, sizeof peer);
            memset(join, 0, sizeof join);
            rr95_lan_join_address(1, join, host);
            printf("joining %u.%u.%u.%u sends this PC's address as %u.%u.%u.%u\n", (unsigned)(neighbor >> 24),
                   (unsigned)(neighbor >> 16 & 0xff), (unsigned)(neighbor >> 8 & 0xff), (unsigned)(neighbor & 0xff),
                   (unsigned)join[4], (unsigned)join[5], (unsigned)join[6], (unsigned)join[7]);
        }
        printf("announce from %u.%u.%u.%u to %u.%u.%u.%u\n", (unsigned)(targets[i].source >> 24),
               (unsigned)(targets[i].source >> 16 & 0xff), (unsigned)(targets[i].source >> 8 & 0xff),
               (unsigned)(targets[i].source & 0xff), (unsigned)(targets[i].broadcast >> 24),
               (unsigned)(targets[i].broadcast >> 16 & 0xff), (unsigned)(targets[i].broadcast >> 8 & 0xff),
               (unsigned)(targets[i].broadcast & 0xff));
    }
    printf("%u adapters, %u announcement targets\n", (unsigned)count, (unsigned)sent);
}

static void test_loopback(void)
{
    CHECK(rr95_lan_loopback_address(1, false) == IP(127, 0, 0, 1));
    CHECK(rr95_lan_loopback_address(1, true) == IP(127, 0, 0, 2));
    CHECK(rr95_lan_loopback_address(2, false) == IP(127, 0, 0, 2));
    CHECK(rr95_lan_loopback_address(2, true) == IP(127, 0, 0, 1));
    CHECK(!rr95_lan_loopback_address(0, false) && !rr95_lan_loopback_address(3, true));
    rr95_lan_set_loopback(3);
    CHECK(!rr95_lan_loopback());
    CHECK(rr95_lan_bind_address() == htonl(INADDR_ANY));

    rr95_lan_set_loopback(2);
    CHECK(rr95_lan_loopback() == 2);
    CHECK(rr95_lan_bind_address() == htonl(IP(127, 0, 0, 2)));
    CHECK(rr95_lan_local_address(NULL) == htonl(IP(127, 0, 0, 2)));
    unsigned char join[19];
    struct sockaddr_in host;
    memset(join, 0, sizeof join);
    memset(&host, 0, sizeof host);
    host.sin_family = AF_INET;
    host.sin_addr.s_addr = htonl(IP(127, 0, 0, 1));
    rr95_lan_join_address(1, join, &host);
    CHECK(!memcmp(join + 4, "\x7f\x00\x00\x02", 4));

    rr95_lan_set_loopback(1);
    WSADATA data;
    CHECK(!WSAStartup(MAKEWORD(2, 2), &data));
    SOCKET listener = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    struct sockaddr_in peer;
    memset(&peer, 0, sizeof peer);
    peer.sin_family = AF_INET;
    peer.sin_addr.s_addr = htonl(IP(127, 0, 0, 2));
    int length = sizeof peer;
    CHECK(listener != INVALID_SOCKET && !bind(listener, (struct sockaddr *)&peer, sizeof peer));
    CHECK(!getsockname(listener, (struct sockaddr *)&peer, &length));
    unsigned char packet[57], received[64];
    memset(packet, 0x5a, sizeof packet);
    CHECK(rr95_lan_broadcast(1, packet, sizeof packet, peer.sin_port) == 1);
    DWORD timeout = 2000;
    setsockopt(listener, SOL_SOCKET, SO_RCVTIMEO, (const char *)&timeout, sizeof timeout);
    struct sockaddr_in from;
    length = sizeof from;
    int got = recvfrom(listener, (char *)received, sizeof received, 0, (struct sockaddr *)&from, &length);
    CHECK(got == (int)sizeof packet);
    CHECK(got == (int)sizeof packet && !memcmp(received + 4, "\x7f\x00\x00\x01", 4) && received[8] == 0x5a);
    CHECK(from.sin_addr.s_addr == htonl(IP(127, 0, 0, 1)));
    closesocket(listener);
    WSACleanup();
    rr95_lan_set_loopback(0);
    CHECK(rr95_lan_bind_address() == htonl(INADDR_ANY));
}

static void test_private_objects(void)
{
    char name[64];
    snprintf(name, sizeof name, "rr95-lan-test-%lu", (unsigned long)GetCurrentProcessId());
    for (int copy = 0; copy < 2; ++copy) {
        rr95_lan_set_loopback(copy);
        CHECK(rr95_lan_object_name(name) == (copy ? NULL : name));
        HANDLE first = rr95_lan_semaphore(NULL, 0, 4, name);
        HANDLE second = rr95_lan_semaphore(NULL, 0, 4, name);
        CHECK(first && second && ReleaseSemaphore(first, 1, NULL));
        CHECK(WaitForSingleObject(second, 0) == (copy ? WAIT_TIMEOUT : WAIT_OBJECT_0));
        CloseHandle(first);
        CloseHandle(second);
        HANDLE wake = rr95_lan_event(NULL, FALSE, FALSE, name);
        HANDLE other = rr95_lan_event(NULL, FALSE, FALSE, name);
        CHECK(wake && other && SetEvent(wake));
        CHECK(WaitForSingleObject(other, 0) == (copy ? WAIT_TIMEOUT : WAIT_OBJECT_0));
        CloseHandle(wake);
        CloseHandle(other);
    }
    rr95_lan_set_loopback(0);
}

int main(int argc, char **argv)
{
    test_parse();
    test_usable();
    test_preferred();
    test_targets();
    test_source_for();
    test_stamp_and_receive();
    test_setting(argc > 1 ? argv[1] : "lan-adapter-test.ini");
    test_loopback();
    test_private_objects();
    test_this_machine();
    if (failures) {
        fprintf(stderr, "%d LAN adapter checks failed\n", failures);
        return 1;
    }
    puts("LAN adapter choice, announcements, received addresses, lan_address, the test loopback and its private events pass");
    return 0;
}
