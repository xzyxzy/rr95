#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <winsock2.h>
#include "RACEWIRE.H"
#include "NETOWN.H"
#include "RACERLIFE.H"
#include "RACERFLOW.H"
#include "NETSESSION.H"

#define REQUIRE(condition) do { \
    if (!(condition)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); exit(1); } \
} while (0)

enum { LOCAL_CLIENT = 2, OTHER_CLIENT = 4, BIKE_SLOT = 6, IDLE_SLOT = 9, RETAIL_SLOT_OFFSET = 0x328, FILL = 5 };
enum { PACKET_COUNT = 20, PACKET_BYTES = 0x80, POOL_BYTES = PACKET_COUNT * PACKET_BYTES };

struct Racer *g_pPlayerRacer, *g_pCopRacer;
BYTE g_bIsNetworkHost, g_bHasJoinedNetwork;
WORD g_awClientInWorldMasks[NETWORK_CLIENT_COUNT];
signed char g_abNetworkRacerOwner[RACER_SLOT_COUNT];
void *g_pNetworkPacketPool;
extern DWORD *g_pNetworkPacketAvailableList;
DWORD g_adwSendQueueHead[NETWORK_CLIENT_COUNT], g_adwSendQueueTail[NETWORK_CLIENT_COUNT];
DWORD g_adwSendMsgCount[NETWORK_CLIENT_COUNT];

DWORD *AcquireNetworkPacket(void);
void InitializeNetworkBuffer(void);
void FreeNetworkPacketPool(void);
int __fastcall QueueNetworkEvent(int client, const void *data, DWORD tag, DWORD size, DWORD flags);
void *__real_malloc(size_t bytes);
void __real_free(void *allocation);

static struct Racer player, bike;
static int owner_answer, expected_bit, assign_source, assign_racer, request_client, request_racer, dirty_client;
static BYTE dirty_tag, dirty_kind, dirty_racer;
static unsigned racing_calls, assign_calls, request_calls, rider_dirty_calls, client_dirty_calls;
static unsigned status_calls, find_calls, cop_calls;
static BYTE *pool_block;
static unsigned pool_allocations, pool_frees;
static int pool_armed;

char __fastcall IsNetworkClientRacing(int client)
{
    REQUIRE(client == LOCAL_CLIENT);
    ++racing_calls;
    return 1;
}

void __fastcall BuildOwnerAssignPacket(int source, int racer)
{
    assign_source = source; assign_racer = racer;
    ++assign_calls;
}

void __fastcall BuildOwnerRequestPacket(int source, int racer)
{
    request_client = source; request_racer = racer;
    ++request_calls;
}

void __fastcall MarkNetworkDirtyPerRider(BYTE tag, BYTE kind, BYTE racer)
{
    dirty_tag = tag; dirty_kind = kind; dirty_racer = racer;
    ++rider_dirty_calls;
}

void __fastcall MarkNetworkDirtyExtended(int client, BYTE tag, BYTE kind, BYTE racer)
{
    dirty_client = client; dirty_tag = tag; dirty_kind = kind; dirty_racer = racer;
    ++client_dirty_calls;
}

int __fastcall FindClientWithRacerBit(int bit)
{
    REQUIRE(bit == expected_bit);
    ++find_calls;
    return owner_answer;
}

char CheckAllRacersRaceReady(void) { ++cop_calls; return 0; }
void __fastcall SetCopReleasePending(BYTE mode) { (void)mode; ++cop_calls; }
void PublishCopState(void) { ++cop_calls; }
void __fastcall SendRacerStatus(struct Racer *racer) { REQUIRE(racer == &bike); ++status_calls; }

void *__wrap_malloc(size_t bytes)
{
    if (!pool_armed || bytes != POOL_BYTES) return __real_malloc(bytes);
    REQUIRE(!pool_block);
#if defined(_WIN64)
    uintptr_t high;
    for (high = 7; high < 64 && !pool_block; ++high) {
        pool_block = VirtualAlloc((void *)(high << 32 | 0x12340000), POOL_BYTES, MEM_RESERVE | MEM_COMMIT,
                                  PAGE_READWRITE);
    }
    REQUIRE(pool_block && (uintptr_t)pool_block >> 32 && (DWORD)(uintptr_t)pool_block);
#else
    pool_block = __real_malloc(bytes);
    REQUIRE(pool_block);
#endif
    ++pool_allocations;
    return pool_block;
}

void __wrap_free(void *allocation)
{
    if (!allocation || allocation != pool_block) {
        __real_free(allocation);
        return;
    }
#if defined(_WIN64)
    REQUIRE(VirtualFree(pool_block, 0, MEM_RELEASE));
#else
    __real_free(pool_block);
#endif
    pool_block = NULL;
    ++pool_frees;
}

static void reset(BYTE host, BYTE joined)
{
    memset(g_awClientInWorldMasks, 0, sizeof g_awClientInWorldMasks);
    memset(g_abNetworkRacerOwner, 0, sizeof g_abNetworkRacerOwner);
    g_bIsNetworkHost = host; g_bHasJoinedNetwork = joined;
    racing_calls = assign_calls = request_calls = rider_dirty_calls = client_dirty_calls = 0;
    status_calls = find_calls = 0;
    assign_source = assign_racer = request_client = request_racer = dirty_client = -1;
    dirty_tag = dirty_kind = dirty_racer = 0xff;
}

static void require_masks(int client, WORD mask)
{
    int i;
    for (i = 0; i < NETWORK_CLIENT_COUNT; ++i) REQUIRE(g_awClientInWorldMasks[i] == (i == client ? mask : 0));
}

static void ownership(void)
{
    memset(&player, FILL, sizeof player);
    player.bSlot = LOCAL_CLIENT;
#if defined(_WIN64)
    REQUIRE(offsetof(struct Racer, bSlot) != RETAIL_SLOT_OFFSET && ((BYTE *)&player)[RETAIL_SLOT_OFFSET] == FILL);
#else
    REQUIRE(offsetof(struct Racer, bSlot) == RETAIL_SLOT_OFFSET);
#endif
    bike.bSlot = BIKE_SLOT;
    bike.nRacerKind = RACER_KIND_OPPONENT;
    g_pPlayerRacer = &player;

    reset(0, 1);
    UpdateRacerReadyState(&bike, 1);
    REQUIRE(bike.bInWorld == 1 && status_calls == 1 && !racing_calls && !assign_calls);
    require_masks(LOCAL_CLIENT, 1 << BIKE_SLOT);

    reset(1, 0);
    g_abNetworkRacerOwner[BIKE_SLOT] = -1;
    UpdateRacerReadyState(&bike, 1);
    REQUIRE(racing_calls == 1 && g_abNetworkRacerOwner[BIKE_SLOT] == LOCAL_CLIENT);
    REQUIRE(assign_calls == 1 && assign_source == LOCAL_CLIENT && assign_racer == BIKE_SLOT);
    REQUIRE(rider_dirty_calls == 1 && dirty_tag == NETWORK_OWNER_TAG);
    REQUIRE(dirty_kind == NETWORK_OWNER_ASSIGN && dirty_racer == BIKE_SLOT);
    require_masks(LOCAL_CLIENT, 1 << BIKE_SLOT);

    reset(1, 0);
    g_awClientInWorldMasks[LOCAL_CLIENT] = 1 << BIKE_SLOT | 1 << 3;
    g_abNetworkRacerOwner[BIKE_SLOT] = LOCAL_CLIENT;
    expected_bit = BIKE_SLOT; owner_answer = LOCAL_CLIENT;
    UpdateRacerReadyState(&bike, 0);
    REQUIRE(bike.bInWorld == 0 && status_calls == 1 && find_calls == 1);
    REQUIRE(g_abNetworkRacerOwner[BIKE_SLOT] == LOCAL_CLIENT && !request_calls);
    REQUIRE(assign_calls == 1 && assign_source == LOCAL_CLIENT && assign_racer == BIKE_SLOT);
    require_masks(LOCAL_CLIENT, 1 << 3);

    reset(1, 0);
    expected_bit = IDLE_SLOT; owner_answer = OTHER_CLIENT;
    ReassignRacerOwner(IDLE_SLOT);
    REQUIRE(g_abNetworkRacerOwner[IDLE_SLOT] == -1 && !assign_calls);
    REQUIRE(request_calls == 1 && request_client == OTHER_CLIENT && request_racer == IDLE_SLOT);
    REQUIRE(client_dirty_calls == 1 && dirty_client == OTHER_CLIENT && dirty_kind == NETWORK_OWNER_REQUEST);

    reset(1, 0);
    owner_answer = -1;
    ReassignRacerOwner(IDLE_SLOT);
    REQUIRE(g_abNetworkRacerOwner[IDLE_SLOT] == -1 && !assign_calls && !request_calls);

    reset(0, 1);
    owner_answer = LOCAL_CLIENT;
    ReassignRacerOwner(IDLE_SLOT);
    REQUIRE(g_abNetworkRacerOwner[IDLE_SLOT] == LOCAL_CLIENT && !request_calls);
    REQUIRE(assign_calls == 1 && assign_source == LOCAL_CLIENT && assign_racer == IDLE_SLOT);
    REQUIRE(rider_dirty_calls == 1 && dirty_racer == IDLE_SLOT);
    REQUIRE(!cop_calls);
}

static DWORD *packet(int index)
{
    return (DWORD *)(pool_block + index * PACKET_BYTES);
}

static int in_pool(const void *address)
{
    uintptr_t offset = (uintptr_t)address - (uintptr_t)pool_block;
    return pool_block && offset < POOL_BYTES && offset % PACKET_BYTES == 0;
}

static void take(const int *order, int count)
{
    int i;
    for (i = 0; i < count; ++i) {
        DWORD *taken;
        REQUIRE(in_pool(g_pNetworkPacketAvailableList));
        taken = AcquireNetworkPacket();
        REQUIRE(taken == packet(order[i]));
        memset(taken, 0xa0 + i, PACKET_BYTES);
        REQUIRE(!g_pNetworkPacketAvailableList || in_pool(g_pNetworkPacketAvailableList));
    }
    REQUIRE(!g_pNetworkPacketAvailableList && !AcquireNetworkPacket());
}

static void packet_pool(void)
{
    static const int returned[] = {3, 17, 0, 19, 8};
    enum { RETURNED = sizeof(returned) / sizeof(returned[0]) };
    int order[PACKET_COUNT], i, round;
    DWORD stray[2] = {0};
    pool_armed = 1;
    for (round = 1; round <= 2; ++round) {
        InitializeNetworkBuffer();
        REQUIRE(pool_allocations == (unsigned)round && g_pNetworkPacketPool == pool_block);
        InitializeNetworkBuffer();
        REQUIRE(pool_allocations == (unsigned)round);
        for (i = 0; i < PACKET_COUNT; ++i) order[i] = PACKET_COUNT - 1 - i;
        take(order, PACKET_COUNT);
        for (i = 0; i < RETURNED; ++i) ReturnNetworkPacketToPool(packet(returned[i]));
        for (i = 0; i < RETURNED; ++i) order[i] = returned[RETURNED - 1 - i];
        take(order, RETURNED);
        ReturnNetworkPacketToPool(NULL);
        REQUIRE(!g_pNetworkPacketAvailableList);
        FreeNetworkPacketPool();
        REQUIRE(pool_frees == (unsigned)round && !g_pNetworkPacketPool && !pool_block);
        ReturnNetworkPacketToPool(stray);
        REQUIRE(!g_pNetworkPacketAvailableList && !stray[0] && !stray[1]);
    }
    pool_armed = 0;
}

static void require_apart(const void *address, size_t bytes)
{
    const BYTE *first = address, *ring = (const BYTE *)g_adwSendQueueRings;
    size_t ring_bytes = NETWORK_CLIENT_COUNT * XMIT_RING_SIZE * sizeof(struct XmitQueueEntry);
    REQUIRE(first + bytes <= ring || first >= ring + ring_bytes);
}

static void send_queue_rings(void)
{
    enum { QUEUED = XMIT_RING_SIZE - 1, CALLBACK_ONLY = 4, COUNTERS = 3 };
    static BYTE payload[NETWORK_CLIENT_COUNT][QUEUED];
    struct { void *address; size_t bytes; BYTE fill; } neighbors[] = {
        {g_adwSendQueueHead, sizeof g_adwSendQueueHead, 0},
        {g_adwSendQueueTail, sizeof g_adwSendQueueTail, 0},
        {g_adwSendMsgCount, sizeof g_adwSendMsgCount, 0},
        {g_adwSendNextFragment, sizeof g_adwSendNextFragment, 0x11},
        {g_abAckQueueSeq, sizeof g_abAckQueueSeq, 0x22},
        {&g_pNetworkPacketAvailableList, sizeof g_pNetworkPacketAvailableList, 0x33},
        {g_adwRecvLastFragment, sizeof g_adwRecvLastFragment, 0x44},
        {g_adwSendWindowBase, sizeof g_adwSendWindowBase, 0x55}
    };
    enum { NEIGHBORS = sizeof(neighbors) / sizeof(neighbors[0]) };
    int client, slot, i;
    size_t byte;
    REQUIRE((uintptr_t)g_adwSendQueueRings % _Alignof(struct XmitQueueEntry) == 0);
    for (i = 0; i < NEIGHBORS; ++i) {
        require_apart(neighbors[i].address, neighbors[i].bytes);
        memset(neighbors[i].address, neighbors[i].fill, neighbors[i].bytes);
    }
    for (client = 0; client < NETWORK_CLIENT_COUNT; ++client) {
        for (slot = 0; slot < QUEUED; ++slot) {
            REQUIRE(QueueNetworkEvent(client, &payload[client][slot], 0x100 * client + slot, slot + 1, CALLBACK_ONLY)
                    == slot + 1);
        }
        REQUIRE(!QueueNetworkEvent(client, payload[client], 1, 1, CALLBACK_ONLY));
    }
    for (client = 0; client < NETWORK_CLIENT_COUNT; ++client) {
        REQUIRE(g_adwSendQueueHead[client] == QUEUED && !g_adwSendQueueTail[client]);
        REQUIRE(g_adwSendMsgCount[client] == QUEUED);
        for (slot = 0; slot < QUEUED; ++slot) {
            const struct XmitQueueEntry *entry = &g_adwSendQueueRings[client * XMIT_RING_SIZE + slot];
            REQUIRE(entry->pPacket == &payload[client][slot] && entry->dwTag == (DWORD)(0x100 * client + slot));
            REQUIRE(entry->dwSize == (DWORD)slot + 1 && entry->dwFlags == CALLBACK_ONLY);
        }
    }
    for (i = COUNTERS; i < NEIGHBORS; ++i) {
        for (byte = 0; byte < neighbors[i].bytes; ++byte) {
            REQUIRE(((const BYTE *)neighbors[i].address)[byte] == neighbors[i].fill);
        }
    }
    g_pNetworkPacketAvailableList = NULL;
}

static void datagram_connections(void)
{
    WSADATA data;
    struct sockaddr_in peer = {.sin_family = AF_INET}, selected = {0};
    int length = sizeof(peer);
    DWORD before, after, timeout = 2000;
    char byte = 0;
    REQUIRE(!WSAStartup(MAKEWORD(2, 2), &data));
    SOCKET receiver = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    SOCKET client = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    REQUIRE(receiver != INVALID_SOCKET && client != INVALID_SOCKET);
    peer.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    REQUIRE(!bind(receiver, (const struct sockaddr *)&peer, sizeof(peer)));
    REQUIRE(!getsockname(receiver, (struct sockaddr *)&peer, &length));
    REQUIRE(!WaitForNetworkThread(client, (const struct sockaddr *)&peer, sizeof(peer)));
    REQUIRE(GetProcessHandleCount(GetCurrentProcess(), &before));
    for (int mode = 0; mode < 2; ++mode) {
        u_long nonblocking = mode;
        REQUIRE(!ioctlsocket(client, FIONBIO, &nonblocking));
        for (int i = 0; i < 16; ++i) {
            REQUIRE(!WaitForNetworkThread(client, (const struct sockaddr *)&peer, sizeof(peer)));
            REQUIRE(WaitForNetworkThread(INVALID_SOCKET, (const struct sockaddr *)&peer, sizeof(peer)) == (DWORD)SOCKET_ERROR);
        }
    }
    REQUIRE(GetProcessHandleCount(GetCurrentProcess(), &after) && after == before);
    length = sizeof(selected);
    REQUIRE(!getpeername(client, (struct sockaddr *)&selected, &length));
    REQUIRE(selected.sin_port == peer.sin_port && selected.sin_addr.s_addr == peer.sin_addr.s_addr);
    REQUIRE(!setsockopt(receiver, SOL_SOCKET, SO_RCVTIMEO, (const char *)&timeout, sizeof(timeout)));
    REQUIRE(send(client, "R", 1, 0) == 1 && recv(receiver, &byte, 1, 0) == 1 && byte == 'R');
    REQUIRE(!closesocket(client) && !closesocket(receiver) && !WSACleanup());
}

int main(void)
{
    ownership();
    packet_pool();
    send_queue_rings();
    datagram_connections();
    printf("Network ownership, packet pool, send rings and datagram connections passed (%u-bit pointers).\n",
           (unsigned)(8 * sizeof(void *)));
    return 0;
}
