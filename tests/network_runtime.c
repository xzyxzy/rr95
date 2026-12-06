#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "RACEWIRE.H"
#include "NETOWN.H"
#include "RACERLIFE.H"
#include "RACERFLOW.H"

#define REQUIRE(condition) do { \
    if (!(condition)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); exit(1); } \
} while (0)

enum { LOCAL_CLIENT = 2, OTHER_CLIENT = 4, BIKE_SLOT = 6, IDLE_SLOT = 9, RETAIL_SLOT_OFFSET = 0x328, FILL = 5 };

struct Racer *g_pPlayerRacer, *g_pCopRacer;
BYTE g_bIsNetworkHost, g_bHasJoinedNetwork;
WORD g_awClientInWorldMasks[NETWORK_CLIENT_COUNT];
signed char g_abNetworkRacerOwner[RACER_SLOT_COUNT];

static struct Racer player, bike;
static int owner_answer, expected_bit, assign_source, assign_racer, request_client, request_racer, dirty_client;
static BYTE dirty_tag, dirty_kind, dirty_racer;
static unsigned racing_calls, assign_calls, request_calls, rider_dirty_calls, client_dirty_calls;
static unsigned status_calls, find_calls, cop_calls;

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

int main(void)
{
    ownership();
    printf("Network ownership passed (%u-bit pointers).\n", (unsigned)(8 * sizeof(void *)));
    return 0;
}
