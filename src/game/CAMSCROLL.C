#include "RACEWIRE.H"

extern RaceStatePacket g_aNetSendFork[RACER_SLOT_COUNT];
extern RaceStatePacket g_aNetSendRaceCommand[RACER_SLOT_COUNT];
extern RaceStatePacket g_aNetRecvFork[RACER_SLOT_COUNT];
extern RaceStatePacket g_aNetRecvRaceCommand[RACER_SLOT_COUNT];
extern int DAT_004c4300[RACER_SLOT_COUNT];

// ClearRosterBuffers @ 0x00432ab0 -- __cdecl, no arguments.
// ResetNetworkGlobals @ 0x00440440 is the sole caller. These four 0x180-byte
// tables carry fork choices and race commands; cop ownership state is separate.
// FUNCTION: ROADRASH 0x00432ab0
void ClearRosterBuffers(void)
{
    memset(g_aNetSendFork, 0, sizeof(g_aNetSendFork));
    memset(g_aNetRecvFork, 0, sizeof(g_aNetRecvFork));
    memset(g_aNetSendRaceCommand, 0, sizeof(g_aNetSendRaceCommand));
    memset(g_aNetRecvRaceCommand, 0, sizeof(g_aNetRecvRaceCommand));
}

// Per-racer fork command table: four pending branch choices, their road positions, and valid flags.
#define RACE_COMMAND_BRANCHES 4

#pragma pack(push, 1)
typedef struct RaceCommandSlot {
    int anBranch[RACE_COMMAND_BRANCHES];   // 0x00, -1 when cleared
    int anPosition[RACE_COMMAND_BRANCHES]; // 0x10
    BYTE abValid[RACE_COMMAND_BRANCHES];   // 0x20
} RaceCommandSlot;
#pragma pack(pop)
STATIC_ASSERT(sizeof(RaceCommandSlot) == 0x24, RaceCommandSlotSize);

// The fork message, a RaceStatePacket with bTag FORK_PACKET_TAG that travels as network message FORK_MESSAGE,
// each sent for the sender's own rider: kind RACER_FORK_KIND carries its fork choice at a split, kind
// FORK_MESSAGE_KIND its fork command at a merge for one RaceCommandSlot entry.
#define FORK_PACKET_TAG 9
#define FORK_MESSAGE 11
#define RACER_FORK_KIND 2
#define FORK_MESSAGE_KIND 3
#pragma pack(push, 1)
struct ForkMessage {
    BYTE bRacer : 4;              // 0x00, low nibble
    BYTE bTag : 4;                // 0x00, high nibble
    DWORD dwFrame;                // 0x01
    BYTE bKind;                   // 0x05
    BYTE bPending;                // 0x06, set when sent; ProcessRaceCommand clears a kind 3 once the player's own abValid[bIndex] is set, even when it fills nothing, and a kind 2 keeps it as its has-a-branch flag
    signed char bIndex;           // 0x07, g_nForkCommandIndex: which of a RaceCommandSlot's four entries
    signed char bBranch;          // 0x08
    int nPosition;                // 0x09
    BYTE bForward;                // 0x0d
    BYTE abUnused0E[0x18 - 0x0e]; // 0x0e..0x17
};
#pragma pack(pop)

extern int g_aCameraScrollBases[RACER_SLOT_COUNT];

int __fastcall UpdateRacerFinishDistance(struct Rider *pRacer); // 0x00407540

// GetCameraScrollBase @ 0x00432af0 -- __fastcall(ECX = bike), scroll base in EAX.
// Computer-controlled bikes (nRacerKind == 1, or the cop) map their slot to its owning
// client (g_abNetworkRacerOwner) first; an unowned bike, -1, has no base and yields zero.
// FUNCTION: ROADRASH 0x00432af0
int __fastcall GetCameraScrollBase(struct Racer *pBike)
{
    int nSlot;

    if (pBike->nRacerKind == 1 || (g_pCopRacer && pBike == g_pCopRacer)) {
        nSlot = g_abNetworkRacerOwner[pBike->bSlot];
    } else {
        nSlot = pBike->bSlot;
    }
    if (nSlot != -1) {
        return g_aCameraScrollBases[nSlot] << 8;
    }
    return 0;
}

extern RaceCommandSlot g_aRaceCommandSlots[RACER_SLOT_COUNT];

// ClearRiderCommands @ 0x00432b40 -- __fastcall(ECX = bike).
// In a network race, clears the bike's scroll base and its four pending fork commands.
// FUNCTION: ROADRASH 0x00432b40
void __fastcall ClearRiderCommands(struct Racer *pBike)
{
    if (g_bHasJoinedNetwork | g_bIsNetworkHost) {
        int nSlot = pBike->bSlot;
        int i;

        g_aCameraScrollBases[nSlot] = 0;
        DAT_004c4300[nSlot] = 0;
        for (i = 0; i < RACE_COMMAND_BRANCHES; i++) {
            g_aRaceCommandSlots[nSlot].anBranch[i] = -1;
            g_aRaceCommandSlots[nSlot].anPosition[i] = 0;
            g_aRaceCommandSlots[nSlot].abValid[i] = 0;
        }
    }
}

extern int g_nForkCommandIndex;

// ResetForkCommandIndex @ 0x00432b90 -- no arguments; clears g_nForkCommandIndex.
// FUNCTION: ROADRASH 0x00432b90
void ResetForkCommandIndex(void)
{
    g_nForkCommandIndex = 0;
}

// ProcessRaceCommand @ 0x00432ba0 -- __fastcall(ECX = 0x18-byte command record, EDX = racer), result in AL.
// FUNCTION: ROADRASH 0x00432ba0
char __fastcall ProcessRaceCommand(struct ForkMessage *pCommand, struct Racer *pRacer)
{
    int nPlayer = g_pPlayerRacer->bSlot;
    int nRacer = pRacer->bSlot;

    if (!pCommand->bPending) return 0;
    if (g_aRaceCommandSlots[nPlayer].abValid[pCommand->bIndex]) {
        pCommand->bPending = 0;
        if (!g_aRaceCommandSlots[nRacer].abValid[pCommand->bIndex]) {
            g_aRaceCommandSlots[nRacer].anBranch[pCommand->bIndex] = pCommand->bBranch;
            g_aRaceCommandSlots[nRacer].anPosition[pCommand->bIndex] = pCommand->nPosition;
            g_aRaceCommandSlots[nRacer].abValid[pCommand->bIndex] = 1;
            g_aCameraScrollBases[nRacer] = g_aRaceCommandSlots[nPlayer].anPosition[pCommand->bIndex] -
                                           g_aRaceCommandSlots[nRacer].anPosition[pCommand->bIndex];
            UpdateRacerFinishDistance(pRacer->pRider);
            UpdateRacerFinishDistance(g_pPlayerRacer->pRider);
            return 1;
        }
        UpdateRacerFinishDistance(pRacer->pRider);
        UpdateRacerFinishDistance(g_pPlayerRacer->pRider);
    }
    return 1;
}

#include "RACEMOVE.H"
#include "NETSESSION.H"

int GetForkCommandIndex(void);

// SendForkChoice @ 0x00432cb0 -- __fastcall(ECX = racer, EDX = branch), stack = position; sends the racer's kind-2 fork choice as message 11.
// FUNCTION: ROADRASH 0x00432cb0
void __fastcall SendForkChoice(struct Racer *pRacer, int nBranch, int nPosition)
{
    if (g_bHasJoinedNetwork | g_bIsNetworkHost) {
        BuildForkChoiceMessage(pRacer, nBranch, nPosition);
        RouteNetworkMessage(0, FORK_MESSAGE, &g_aNetSendFork[pRacer->bSlot], 0x18);
    }
}

// BuildForkChoiceMessage @ 0x00432d00 -- __fastcall(ECX = racer, EDX = branch), stack = position. Fills the racer's
// g_aNetSendFork record: kind 2, pending, the fork command index unadvanced, the branch's low byte and the position.
// FUNCTION: ROADRASH 0x00432d00
void __fastcall BuildForkChoiceMessage(struct Racer *pRacer, int nBranch, int nPosition)
{
    struct ForkMessage *pRecord;

    if (g_bHasJoinedNetwork | g_bIsNetworkHost) {
        pRecord = (struct ForkMessage *)&g_aNetSendFork[pRacer->bSlot];
        pRecord->bRacer = pRacer->bSlot;
        pRecord->bTag = FORK_PACKET_TAG;
        pRecord->dwFrame = g_dwFrameCounter;
        pRecord->bKind = RACER_FORK_KIND;
        pRecord->bPending = 1;
        pRecord->bIndex = (BYTE)GetForkCommandIndex();
        pRecord->bBranch = (BYTE)nBranch;
        pRecord->nPosition = nPosition;
    }
}

// GLOBAL: ROADRASH 0x0046cf28
int g_nForkCommandIndex = 0;

// GetForkCommandIndex @ 0x00432d70 -- __cdecl, current fork command index in EAX.
// FUNCTION: ROADRASH 0x00432d70
int GetForkCommandIndex(void)
{
    return g_nForkCommandIndex;
}

// ResetForkCommandIndex @ 0x00432b90 is above;
// AdvanceForkCommandIndex @ 0x00432df0 follows below.

void AdvanceForkCommandIndex(void);
void __fastcall UpdateRaceCommands(int nBranch, int nPosition);
void __fastcall BuildForkCommandMessage(struct Racer *pRacer, int nBranch, int nPosition, BYTE bForward);

// SendForkCommand @ 0x00432d80 -- __fastcall(ECX = branch, EDX = tile position), stack = forward flag.
// Only the reverse strip's call advances the shared command index, after its record is built.
// FUNCTION: ROADRASH 0x00432d80
void __fastcall SendForkCommand(int nBranch, int nPosition, BYTE bForward)
{
    if (g_bHasJoinedNetwork | g_bIsNetworkHost) {
        UpdateRaceCommands(nBranch, nPosition);
        BuildForkCommandMessage(g_pPlayerRacer, nBranch, nPosition, bForward);
        if (!bForward) AdvanceForkCommandIndex();
        RouteNetworkMessage(0, FORK_MESSAGE, &g_aNetSendRaceCommand[g_pPlayerRacer->bSlot], 0x18);
    }
}

// AdvanceForkCommandIndex @ 0x00432df0 -- __cdecl; the caller decides when a paired fork command is complete.
// FUNCTION: ROADRASH 0x00432df0
void AdvanceForkCommandIndex(void)
{
    ++g_nForkCommandIndex;
}

// UpdateRaceCommands @ 0x00432e00 -- __fastcall(ECX = branch, EDX = tile position).
// Slot zero is the player; only remote racers and AI/cops owned by another assigned rider are updated.
// FUNCTION: ROADRASH 0x00432e00
void __fastcall UpdateRaceCommands(int nBranch, int nPosition)
{
    int nRacer = g_pPlayerRacer->bSlot;
    struct Racer **ppRacer;
    struct Racer *pRacer;
    int nKind;

    g_aRaceCommandSlots[nRacer].anBranch[g_nForkCommandIndex] = nBranch;
    g_aRaceCommandSlots[nRacer].anPosition[g_nForkCommandIndex] = nPosition;
    g_aRaceCommandSlots[nRacer].abValid[g_nForkCommandIndex] = 1;
    for (ppRacer = g_apRacers.apBikes + 1; ppRacer < g_apRacers.apBikes + RACER_SLOT_COUNT; ++ppRacer) {
        pRacer = *ppRacer;
        if (!pRacer) continue;
        nKind = pRacer->nRacerKind;
        if (nKind != -1) {
            if (nKind != 1 && (!g_pCopRacer || g_pCopRacer != pRacer)) continue;
            if ((nKind == 1 || (g_pCopRacer && g_pCopRacer == pRacer)) &&
                (BYTE)g_abNetworkRacerOwner[pRacer->bSlot] == (BYTE)g_pPlayerRacer->bSlot) continue;
            if (g_abNetworkRacerOwner[pRacer->bSlot] == -1) continue;
        }
        nRacer = pRacer->bSlot;
        if (!g_aRaceCommandSlots[nRacer].abValid[g_nForkCommandIndex]) {
            ProcessRaceCommand((struct ForkMessage *)&g_aNetRecvRaceCommand[nRacer], pRacer);
        }
        if (g_aRaceCommandSlots[nRacer].anBranch[g_nForkCommandIndex] == -1) {
            g_aRaceCommandSlots[nRacer].anBranch[g_nForkCommandIndex] = nBranch;
            g_aRaceCommandSlots[nRacer].anPosition[g_nForkCommandIndex] = nPosition;
        }
    }
}

// BuildForkCommandMessage @ 0x00432f20 -- __fastcall(ECX = racer, EDX = branch), stack = position, forward.
// FUNCTION: ROADRASH 0x00432f20
void __fastcall BuildForkCommandMessage(struct Racer *pRacer, int nBranch, int nPosition, BYTE bForward)
{
    struct ForkMessage *pRecord;

    if (g_bHasJoinedNetwork | g_bIsNetworkHost) {
        pRecord = (struct ForkMessage *)&g_aNetSendRaceCommand[pRacer->bSlot];
        pRecord->bRacer = (BYTE)pRacer->bSlot;
        pRecord->bTag = FORK_PACKET_TAG;
        pRecord->dwFrame = g_dwFrameCounter;
        pRecord->bKind = FORK_MESSAGE_KIND;
        pRecord->bPending = 1;
        pRecord->bIndex = (BYTE)GetForkCommandIndex();
        pRecord->bBranch = (BYTE)nBranch;
        pRecord->nPosition = nPosition;
        pRecord->bForward = bForward;
    }
}
