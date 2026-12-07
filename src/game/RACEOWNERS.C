#include <windows.h>
#include "RACEWIRE.H"

// Per-racer packet tables and the client in-world masks reset by InitializeRosterGlobals; zero in the retail image.
#include "NETOWN.H"
#include "RACESYNC.H"

extern RaceStatePacket g_aNetSendFork[RACER_SLOT_COUNT]; // RACEREPLICATION.C
extern RaceStatePacket g_aNetSendRaceCommand[RACER_SLOT_COUNT]; // RACEREPLICATION.C
extern RaceStatePacket g_aNetRecvFork[RACER_SLOT_COUNT]; // RACEREPLICATION.C
extern RaceStatePacket g_aNetRecvRaceCommand[RACER_SLOT_COUNT]; // RACEREPLICATION.C

void LockNetworkState(void); // 0x00432980

// InitializeRosterGlobals @ 0x00431890 -- no arguments, declared __cdecl.
// Clears the six racer packet tables, sets every client's in-world mask to all ones and every
// racer's owner to client 0 except the cop slot's (-1), then clears the cop release and cop announcement latches.
// FUNCTION: ROADRASH 0x00431890
void InitializeRosterGlobals(void)
{
    memset(g_aNetRacerStateOut, 0, sizeof(g_aNetRacerStateOut));
    memset(g_aNetworkReceivedRacerStatus, 0, sizeof(g_aNetworkReceivedRacerStatus));
    memset(g_awClientInWorldMasks, 0xff, sizeof(g_awClientInWorldMasks));
    memset(g_aSendOwnerRequest, 0, sizeof(g_aSendOwnerRequest));
    memset(g_aNetIncomingOwnerRequest, 0, sizeof(g_aNetIncomingOwnerRequest));
    memset(g_aNetSentOwnerAssign, 0, sizeof(g_aNetSentOwnerAssign));
    memset(g_aNetIncomingOwnerAssign, 0, sizeof(g_aNetIncomingOwnerAssign));
    memset(g_abNetworkRacerOwner, 0, sizeof(g_abNetworkRacerOwner));
    g_abNetworkRacerOwner[RACER_SLOT_COUNT - 1] = -1;
    SetCopReleasePending(0);
    LockNetworkState();
}

// Later native code blocks follow in this file.
// All original data definitions retain this storage owner.

// RACEROSTER.C's original header/declaration order is retained for byte-exact code.
#include "RACEINIT.H"
#include "SAVEGAME.H"
#include "MENUINPUT.H"

char __fastcall CharacterToRacerIndex(char nCharacter); // 0x00415fc0

// ClearCopInWorldBits @ 0x00431920 -- no arguments; drops bit 15, the cop's, from every network client's in-world mask.
// FUNCTION: ROADRASH 0x00431920
void ClearCopInWorldBits(void)
{
    struct Racer **ppRacer;
    int nCount;

    if (g_bHasJoinedNetwork | g_bIsNetworkHost) {
        nCount = GetNetworkClientCount();
        if (nCount > 0) {
            ppRacer = g_apRacers.apBikes;
            do {
                if (*ppRacer) g_awClientInWorldMasks[(*ppRacer)->bSlot] &= 0x7fff;
                ppRacer++;
            } while (--nCount);
        }
    }
}

#include "RACERLIFE.H"

#include "RACERFLOW.H"

// UpdateRacerReadyState @ 0x00431960 -- __fastcall(ECX = bike, DL = ready byte).
// Local presence and simulation ownership are distinct. On the host, a cop leaving this world is released,
// not reassigned, once no racing client has him in its world; remote player bikes send no status record.
// FUNCTION: ROADRASH 0x00431960
void __fastcall UpdateRacerReadyState(struct Racer *pBike, char bReady)
{
    WORD wMask;
    BYTE *pLocalId;
    char bStarted;

    pBike->bInWorld = bReady;
    if (!(g_bHasJoinedNetwork | g_bIsNetworkHost)) return;
    if (bReady) {
        wMask = 1;
        pLocalId = ((BYTE *)g_pPlayerRacer) + 0x328;
        wMask <<= (BYTE)pBike->bSlot;
        g_awClientInWorldMasks[(signed char)*pLocalId] |= wMask;
        if (g_bIsNetworkHost && g_abNetworkRacerOwner[pBike->bSlot] == -1 &&
            IsNetworkClientRacing((signed char)*pLocalId)) {
            pLocalId = ((BYTE *)g_pPlayerRacer) + 0x328;
            g_abNetworkRacerOwner[pBike->bSlot] = *pLocalId;
            BuildOwnerAssignPacket((signed char)*pLocalId, pBike->bSlot);
            MarkNetworkDirtyPerRider(NETWORK_OWNER_TAG, NETWORK_OWNER_ASSIGN, (BYTE)pBike->bSlot);
        }
    } else {
        wMask = 1;
        bStarted = 0;
        pLocalId = ((BYTE *)g_pPlayerRacer) + 0x328;
        wMask <<= (BYTE)pBike->bSlot;
        g_awClientInWorldMasks[(signed char)*pLocalId] &= ~wMask;
        if ((pBike->nRacerKind == RACER_KIND_OPPONENT || (g_pCopRacer && pBike == g_pCopRacer)) &&
            g_abNetworkRacerOwner[pBike->bSlot] == (signed char)*pLocalId) {
            g_abNetworkRacerOwner[pBike->bSlot] = -1;
            if (g_bIsNetworkHost) {
                if (g_pCopRacer && pBike == g_pCopRacer) {
                    bStarted = CheckAllRacersRaceReady();
                    if (bStarted) {
                        SetCopReleasePending(1);
                        PublishCopState();
                    }
                }
                if (!bStarted) ReassignRacerOwner(pBike->bSlot);
            }
        }
    }
    if (pBike->nRacerKind != RACER_KIND_REMOTE) SendRacerStatus(pBike);
}

// HandleOwnerRequest @ 0x00431ae0 -- __fastcall(ECX = tag-11 request).
// Assigns an active racer to the local racing client, otherwise removes its ownership and broadcasts removal.
// FUNCTION: ROADRASH 0x00431ae0
void __fastcall HandleOwnerRequest(const struct OwnerPacket *pPacket)
{
    struct Racer *pRacer;

    pRacer = FindRacerById(pPacket->bOwnedRacer);
    if (pRacer) {
        if (pRacer->bInWorld && IsNetworkClientRacing(g_pPlayerRacer->bSlot)) {
            g_abNetworkRacerOwner[pRacer->bSlot] = (BYTE)g_pPlayerRacer->bSlot;
            BuildOwnerAssignPacket(g_pPlayerRacer->bSlot, pRacer->bSlot);
            MarkNetworkDirtyPerRider(NETWORK_OWNER_TAG, NETWORK_OWNER_ASSIGN, (BYTE)pRacer->bSlot);
            return;
        }
        g_abNetworkRacerOwner[pRacer->bSlot] = -1;
        SendRacerRelease(pRacer->bSlot);
        return;
    }
    g_abNetworkRacerOwner[pPacket->bOwnedRacer] = -1;
    SendRacerRelease(pPacket->bOwnedRacer);
}

// HandleOwnerAssign @ 0x00431ba0 -- __fastcall(ECX = tag-11 assignment).
// Host conflict replies use the recorded owner as the packet's racer slot, not bOwnedRacer, as in the original.
// FUNCTION: ROADRASH 0x00431ba0
void __fastcall HandleOwnerAssign(const struct OwnerPacket *pPacket)
{
    if (g_bIsNetworkHost && g_abNetworkRacerOwner[pPacket->bOwnedRacer] != -1) {
        BuildOwnerAssignPacket(g_pPlayerRacer->bSlot, g_abNetworkRacerOwner[pPacket->bOwnedRacer]);
        MarkNetworkDirtyPerRider(NETWORK_OWNER_TAG, NETWORK_OWNER_ASSIGN, g_abNetworkRacerOwner[pPacket->bOwnedRacer]);
        return;
    }
    if ((1U << pPacket->bOwnedRacer) & (int)(short)g_awClientInWorldMasks[pPacket->bRacer]) {
        g_abNetworkRacerOwner[pPacket->bOwnedRacer] = pPacket->bRacer;
    }
}

// HandleRacerStatusRecord @ 0x00431c20 -- __fastcall(ECX = tag-10 record).
// On the host, a cop out-of-world record that leaves no racing client holding the cop bit sets the cop
// release pending and publishes cop state instead of reassigning ownership.
// FUNCTION: ROADRASH 0x00431c20
void __fastcall HandleRacerStatusRecord(const struct RacerStatusPacket *pPacket)
{
    char bReady;
    const BYTE *pRacerId;
    WORD wMask;

    if (pPacket->bInWorld) {
        wMask = 1;
        wMask <<= pPacket->bSubject;
        g_awClientInWorldMasks[pPacket->bRacer] |= wMask;
    } else {
        wMask = 1;
        wMask <<= pPacket->bSubject;
        g_awClientInWorldMasks[pPacket->bRacer] &= ~wMask;
        if (pPacket->bRacer == g_abNetworkRacerOwner[pPacket->bSubject]) {
            g_abNetworkRacerOwner[pPacket->bSubject] = -1;
        }
    }
    pRacerId = &pPacket->bSubject;
    if (!g_bIsNetworkHost) return;

    bReady = 0;
    if (!pPacket->bInWorld && *pRacerId == NETWORK_COP_RACER) {
        bReady = CheckAllRacersRaceReady();
        if (bReady) {
            SetCopReleasePending(1);
            PublishCopState();
        }
    }
    if (!bReady && (pPacket->bSenderOwned || g_abNetworkRacerOwner[*pRacerId] == -1)) {
        ReassignRacerOwner(*pRacerId);
    }
}

// SendRacerStatus @ 0x00431ce0 -- __fastcall(ECX = bike).
// Publishes the tag-10 presence/ownership record.
// FUNCTION: ROADRASH 0x00431ce0
void __fastcall SendRacerStatus(struct Racer *pBike)
{
    if (g_bHasJoinedNetwork | g_bIsNetworkHost) {
        BuildRacerStatusPacket(pBike);
        BroadcastNetworkDirty(NETWORK_RACER_STATUS_TAG, (BYTE)pBike->bSlot);
    }
}

// BuildRacerStatusPacket @ 0x00431d10 -- __fastcall(ECX = bike).
// Uses the player's source nibble and the bike's signed slot. Bytes 8..23 are untouched.
// FUNCTION: ROADRASH 0x00431d10
void __fastcall BuildRacerStatusPacket(struct Racer *pBike)
{
    struct RacerStatusPacket *pPacket;

    if (g_bHasJoinedNetwork | g_bIsNetworkHost) {
        pPacket = (struct RacerStatusPacket *)(g_aNetRacerStateOut + pBike->bSlot);
        pPacket->bRacer = (BYTE)g_pPlayerRacer->bSlot;
        pPacket->bTag = NETWORK_RACER_STATUS_TAG;
        pPacket->dwFrame = g_dwFrameCounter;
        pPacket->bSubject = (BYTE)pBike->bSlot;
        pPacket->bInWorld = pBike->bInWorld;
        if ((pBike->nRacerKind == 1 || (g_pCopRacer && pBike == g_pCopRacer)) &&
            g_abNetworkRacerOwner[pBike->bSlot] == g_pPlayerRacer->bSlot) {
            pPacket->bSenderOwned = 1;
            return;
        }
        pPacket->bSenderOwned = 0;
    }
}

// BuildOwnerAssignPacket @ 0x00431db0 -- __fastcall(ECX = ignored source, EDX = racer slot).
// Retail always takes the source nibble from the player, not the first argument.
// FUNCTION: ROADRASH 0x00431db0
void __fastcall BuildOwnerAssignPacket(int nSource, int nRacer)
{
    struct OwnerPacket *pPacket;

    if (g_bHasJoinedNetwork | g_bIsNetworkHost) {
        pPacket = (struct OwnerPacket *)(g_aNetSentOwnerAssign + nRacer);
        pPacket->bRacer = (BYTE)g_pPlayerRacer->bSlot;
        pPacket->bTag = NETWORK_OWNER_TAG;
        pPacket->dwFrame = g_dwFrameCounter;
        pPacket->bKind = NETWORK_OWNER_ASSIGN;
        pPacket->bOwnedRacer = (BYTE)nRacer;
    }
}

// Later native code blocks follow in this file.
// All original data definitions retain this storage owner.

// ReassignRacerOwner @ 0x00431e00 -- __fastcall(ECX = racer slot).
// Clears ownership first, then requests a remote owner or publishes local ownership; no eligible client leaves -1.
// FUNCTION: ROADRASH 0x00431e00
void __fastcall ReassignRacerOwner(int nRacer)
{
    BYTE *pLocalId;
    int nOwner;

    if (g_bHasJoinedNetwork | g_bIsNetworkHost) {
        nOwner = FindClientWithRacerBit(nRacer);
        g_abNetworkRacerOwner[nRacer] = -1;
        if (nOwner != -1 && g_pPlayerRacer->bSlot != nOwner) {
            BuildOwnerRequestPacket(nOwner, nRacer);
            MarkNetworkDirtyExtended(nOwner, NETWORK_OWNER_TAG, NETWORK_OWNER_REQUEST, (BYTE)nRacer);
            return;
        }
        pLocalId = ((BYTE *)g_pPlayerRacer) + 0x328;
        if ((signed char)*pLocalId == nOwner) {
            g_abNetworkRacerOwner[nRacer] = *pLocalId;
            BuildOwnerAssignPacket((signed char)*pLocalId, nRacer);
            MarkNetworkDirtyPerRider(NETWORK_OWNER_TAG, NETWORK_OWNER_ASSIGN, (BYTE)nRacer);
        }
    }
}

// Later native code blocks follow in this file.
// All original data definitions retain this storage owner.

// BuildOwnerRequestPacket @ 0x00431ea0 -- __fastcall(ECX = ignored source, EDX = racer slot).
// FUNCTION: ROADRASH 0x00431ea0
void __fastcall BuildOwnerRequestPacket(int nSource, int nRacer)
{
    struct OwnerPacket *pPacket;

    if (g_bHasJoinedNetwork | g_bIsNetworkHost) {
        pPacket = (struct OwnerPacket *)(g_aSendOwnerRequest + nRacer);
        pPacket->bRacer = (BYTE)g_pPlayerRacer->bSlot;
        pPacket->bTag = NETWORK_OWNER_TAG;
        pPacket->dwFrame = g_dwFrameCounter;
        pPacket->bKind = NETWORK_OWNER_REQUEST;
        pPacket->bOwnedRacer = (BYTE)nRacer;
    }
}

// FindClientWithRacerBit @ 0x00431ef0 -- __fastcall(ECX = racer bit); returns the first racing client whose
// in-world mask holds that bit, or -1.
// The mask is sign-extended before the bit test, including when the input shift exceeds fifteen.
// FUNCTION: ROADRASH 0x00431ef0
int __fastcall FindClientWithRacerBit(int nBit)
{
    int nIndex;
    struct Racer **ppRacer;
    int nCount;

    nIndex = 0;
    nCount = GetNetworkClientCount();
    if (nCount > 0) {
        ppRacer = g_apRacers.apBikes;
        do {
            if (IsNetworkClientRacing((*ppRacer)->bSlot) &&
                ((1U << nBit) & (int)(short)g_awClientInWorldMasks[(*ppRacer)->bSlot])) break;
            ++ppRacer;
            ++nIndex;
        } while (nIndex < nCount);
    }
    if (nIndex >= nCount) return -1;
    return g_apRacers.apBikes[nIndex]->bSlot;
}

// Later native code blocks follow in this file.
// All original data definitions retain this storage owner.

#include "NETSESSION.H"

extern RaceSyncPacket g_aRaceSyncStateOutBuf[NETWORK_CLIENT_COUNT];

extern RaceSyncPacket g_aRaceSyncOutList[NETWORK_CLIENT_COUNT];
void __fastcall BuildCopAnnouncementPacket(DWORD dwValue);

// SendCopAnnouncement @ 0x00431f70 -- __fastcall(ECX = announcement value).
// SpawnCopRacer sends it on a joined client; the host answers in BroadcastStateChange with the transition.
// The router is RouteNetworkMessage, not the six-argument SendNetworkMessage.
// FUNCTION: ROADRASH 0x00431f70
void __fastcall SendCopAnnouncement(DWORD dwValue)
{
    if (g_bHasJoinedNetwork | g_bIsNetworkHost) {
        BuildCopAnnouncementPacket(dwValue);
        RouteNetworkMessage(0, NETWORK_TAG_RACE_SYNC,
                     &g_aRaceSyncStateOutBuf[g_pPlayerRacer->bSlot], sizeof(RaceSyncPacket));
    }
}

// BuildCopAnnouncementPacket @ 0x00431fb0 -- __fastcall(ECX = announcement value).
// Source/name and trailing bytes remain untouched in this kind-4 packet.
// FUNCTION: ROADRASH 0x00431fb0
void __fastcall BuildCopAnnouncementPacket(DWORD dwValue)
{
    RaceSyncPacket *pPacket;

    if (g_bHasJoinedNetwork | g_bIsNetworkHost) {
        pPacket = &g_aRaceSyncStateOutBuf[g_pPlayerRacer->bSlot];
        pPacket->bRacer = (BYTE)g_pPlayerRacer->bSlot;
        pPacket->bTag = NETWORK_TAG_RACE_SYNC;
        pPacket->dwFrame = g_dwFrameCounter;
        pPacket->bKind = RACE_SYNC_STATE_CHANGE;
        pPacket->dwValue = dwValue;
    }
}

// SendRaceStateChange @ 0x00432010 -- __fastcall(ECX = announcement value, DL = cop-name index).
// BuildStateChangePacket advances the name cursor before the packet is routed.
// FUNCTION: ROADRASH 0x00432010
void __fastcall SendRaceStateChange(DWORD dwValue, BYTE bCopName)
{
    if (g_bHasJoinedNetwork | g_bIsNetworkHost) {
        BuildStateChangePacket(dwValue, (BYTE)g_pPlayerRacer->bSlot, bCopName);
        RouteNetworkMessage(0, NETWORK_TAG_RACE_SYNC,
                     &g_aRaceSyncOutList[g_pPlayerRacer->bSlot], sizeof(RaceSyncPacket));
    }
}

extern int g_nGameRaceState;

#include "PENDINGCOP.H"
// One outgoing tag-12 record per network racer.

// BuildStateChangePacket @ 0x00432060 -- __fastcall(ECX = value, DL = source racer), cop name byte on stack.
// FUNCTION: ROADRASH 0x00432060
void __fastcall BuildStateChangePacket(DWORD dwValue, BYTE bSource, BYTE bCopName)
{
    RaceSyncPacket *pPacket;

    if (g_bHasJoinedNetwork | g_bIsNetworkHost) {
        pPacket = g_aRaceSyncOutList + g_pPlayerRacer->bSlot;
        pPacket->bRacer = (BYTE)g_pPlayerRacer->bSlot;
        pPacket->bTag = NETWORK_TAG_RACE_SYNC;
        pPacket->dwFrame = g_dwFrameCounter;
        pPacket->bKind = RACE_SYNC_TRANSITION;
        pPacket->bSource = bSource;
        pPacket->dwValue = dwValue;
        pPacket->bCopName = bCopName;
        AdvanceCopNameIndex();
    }
}

// Later native code blocks follow in this file.
// The fork/race-command reset is in CAMSCROLL.C.

// RACEWIRE.C's original header/declaration order is retained for byte-exact code.

// PublishCopState @ 0x004320d0 -- __cdecl; packet rebuild precedes dirty publication.
// FUNCTION: ROADRASH 0x004320d0
void PublishCopState(void)
{
    if (g_bHasJoinedNetwork | g_bIsNetworkHost) {
        BuildCopStatePacket();
        BroadcastNetworkDirty(NETWORK_COP_STATE_TAG, (BYTE)g_pPlayerRacer->bSlot);
    }
}

// BuildCopStatePacket @ 0x00432100 -- __cdecl; packed tag/id byte and unaligned frame dword.
// FUNCTION: ROADRASH 0x00432100
void BuildCopStatePacket(void)
{
    RaceStatePacket *pPacket;

    if (g_bHasJoinedNetwork | g_bIsNetworkHost) {
        pPacket = g_abNetSendCopStateBuf + g_pPlayerRacer->bSlot;
        pPacket->bRacer = (BYTE)g_pPlayerRacer->bSlot;
        pPacket->bTag = NETWORK_COP_STATE_TAG;
        pPacket->dwFrame = g_dwFrameCounter;
    }
}

// The cop-state blocks' original header/declaration order is retained for byte-exact code.

// One outgoing tag-12 record per network racer.

// TransmitRosterUpdate @ 0x00432150 -- __fastcall(ECX = tag-12 record); replays it as a pending transition.
// FUNCTION: ROADRASH 0x00432150
void __fastcall TransmitRosterUpdate(RaceSyncPacket *pPacket)
{
    SetNetworkTransition(pPacket->dwValue, pPacket->bCopName, pPacket->bSource);
}

// BroadcastStateChange @ 0x00432160 -- __fastcall(ECX = tag-12 record); answers a state change with a transition.
// FUNCTION: ROADRASH 0x00432160
void __fastcall BroadcastStateChange(RaceSyncPacket *pPacket)
{
    RaceSyncPacket *pOut;

    EnterCriticalSection(&g_RaceSyncLock);
    if (!g_pCopRacer && !IsCopAnnouncementPending()) {
        pOut = g_aRaceSyncOutList + g_pPlayerRacer->bSlot;
        BuildStateChangePacket(pPacket->dwValue, pPacket->bRacer, GetCopNameIndex());
        RouteNetworkMessage(0, NETWORK_TAG_RACE_SYNC, g_aRaceSyncOutList + g_pPlayerRacer->bSlot, sizeof(RaceSyncPacket));
        if (g_nGameRaceState != 4) TransmitRosterUpdate(pOut);
    }
    LeaveCriticalSection(&g_RaceSyncLock);
}

#define RR_DAMAGE_PACKET
#include "NETSTATEIN.H"

// HandleCopReleaseRecord @ 0x004321f0 -- __fastcall(ECX = tag-13 record, unused).
// The caller loads ECX at 0x0043ef07. Sets the cop release pending if a cop exists, then tail-calls
// LockNetworkState (0x00432980).
// FUNCTION: ROADRASH 0x004321f0
void __fastcall HandleCopReleaseRecord(const RaceStatePacket *pRecord)
{
    if (g_pCopRacer) SetCopReleasePending(1);
    LockNetworkState();
}

// The cop-state blocks' original header/declaration order is retained for byte-exact code.

// CheckAllRacersRaceReady @ 0x00432210 -- __cdecl; true in AL when no racing client retains the cop bit.
// The active bound is captured once; every occupied-prefix slot must have a racer pointer.
// FUNCTION: ROADRASH 0x00432210
char CheckAllRacersRaceReady(void)
{
    int nIndex;
    int nCount;
    struct Racer **ppRacer;

    nIndex = 0;
    nCount = GetNetworkClientCount();
    if (nCount > 0) {
        ppRacer = g_apRacers.apBikes;
        do {
            if (IsNetworkClientRacing((*ppRacer)->bSlot) &&
                (g_awClientInWorldMasks[(*ppRacer)->bSlot] & NETWORK_COP_BIT)) break;
            ++ppRacer;
            ++nIndex;
        } while (nIndex < nCount);
    }
    return nIndex >= nCount;
}

// RACERELEASE.C's original header/declaration order is retained for byte-exact code.

#include "TILECORE.H"
#include "INPUT.H"
void BroadcastPositionUpdates(void);
void ProcessActiveRacers(void);
void __fastcall ClearRacerRaceState(struct Racer *pBike);

enum { NETWORK_TAG_RACE_LEAVE = 10, NETWORK_SESSION_LEAVING = 3 };

void AnnounceRaceExit(void);

// ProcessActiveRacers @ 0x00432270 -- __cdecl; release local ownership at race exit.
// Only roster slots 1..15 are scanned. The final publication is required even
// when no opponent met the ownership gate.
// FUNCTION: ROADRASH 0x00432270
void ProcessActiveRacers(void)
{
    struct Racer **ppBike;
    struct Racer *pBike;

    if (g_pPlayerRacer) {
        ppBike = g_apRacers.apBikes + 1;
        do {
            pBike = *ppBike;
            if (pBike && (pBike->nRacerKind == 1 || (g_pCopRacer && pBike == g_pCopRacer)) &&
                g_abNetworkRacerOwner[pBike->bSlot] == g_pPlayerRacer->bSlot)
                ClearRacerRaceState(pBike);
            ++ppBike;
        } while (ppBike < g_apRacers.apBikes + RACER_SLOT_COUNT);
        BroadcastPositionUpdates();
    }
}

// ClearRacerRaceState @ 0x004322e0 -- __fastcall(ECX = owned opponent bike).
// On the host, the cop is released once no racing client has him in its world, else ReassignRacerOwner
// picks a new owner; SendRacerStatus then sends the tag-10 record. Byte 0xff is an owner value here.
// FUNCTION: ROADRASH 0x004322e0
void __fastcall ClearRacerRaceState(struct Racer *pBike)
{
    char bPromoted;

    pBike->bInWorld = 0;
    g_awClientInWorldMasks[g_pPlayerRacer->bSlot] &= ~(1 << (BYTE)pBike->bSlot);
    g_abNetworkRacerOwner[pBike->bSlot] = -1;
    if (g_bIsNetworkHost) {
        bPromoted = 0;
        if (g_pCopRacer && pBike == g_pCopRacer && (bPromoted = CheckAllRacersRaceReady())) {
            SetCopReleasePending(1);
            PublishCopState();
        }
        if (!bPromoted) ReassignRacerOwner(pBike->bSlot);
    }
    SendRacerStatus(pBike);
}

// ReleaseClientRacerAssignments @ 0x00432370 -- __fastcall(ECX = client); scans slots 1..14, not slot 15.
// FUNCTION: ROADRASH 0x00432370
void __fastcall ReleaseClientRacerAssignments(int nClient)
{
    struct Racer **ppRacer = g_apRacers.apBikes + 1;
    struct Racer *pRacer;

    do {
        pRacer = *ppRacer;
        if (pRacer && (pRacer->nRacerKind == RACER_KIND_OPPONENT || (g_pCopRacer && pRacer == g_pCopRacer)) &&
            g_abNetworkRacerOwner[pRacer->bSlot] == nClient) {
            ReleaseRacerOwnership(pRacer, nClient);
        }
        ++ppRacer;
    } while (ppRacer < g_apRacers.apBikes + RACER_SLOT_COUNT - 1);
    if ((IsCopAnnouncementPending() || g_pCopRacer) && g_abNetworkRacerOwner[RACER_SLOT_COUNT - 1] == nClient) {
        ReleaseCopOwnership(nClient);
    }
}

// ReleaseRacerOwnership @ 0x004323f0 -- __fastcall(ECX = racer, EDX = client); SHL uses a 16-bit mask.
// FUNCTION: ROADRASH 0x004323f0
void __fastcall ReleaseRacerOwnership(struct Racer *pRacer, int nClient)
{
    WORD wMask = 1;

    wMask <<= (BYTE)pRacer->bSlot;
    g_awClientInWorldMasks[nClient] &= ~wMask;
    g_abNetworkRacerOwner[pRacer->bSlot] = -1;
}

// ReleaseCopOwnership @ 0x00432420 -- __fastcall(ECX = client); the cop's slot 15 is cleared before state publication.
// FUNCTION: ROADRASH 0x00432420
void __fastcall ReleaseCopOwnership(int nClient)
{
    g_abNetworkRacerOwner[RACER_SLOT_COUNT - 1] = -1;
    g_awClientInWorldMasks[nClient] &= (WORD)~(1 << (RACER_SLOT_COUNT - 1));
    SetCopReleasePending(1);
    PublishCopState();
}

// DeactivateNetworkRacer @ 0x00432440 -- __fastcall(ECX = client); unlike ReleaseClientRacerAssignments, scans slots 1..15.
// FUNCTION: ROADRASH 0x00432440
void __fastcall DeactivateNetworkRacer(int nClient)
{
    struct Racer *pRacer = FindRacerById(nClient);
    struct Racer **ppRacer;
    WORD wMask;

    if (pRacer) {
        pRacer->bFlags &= 0xfc;
        pRacer->pfnMove = 0;
        pRacer->pfnDraw = 0;
        pRacer->pRider->bFlags &= 0xfc;
        pRacer->pRider->pfnMove = 0;
        pRacer->pRider->pfnDraw = 0;
        ppRacer = g_apRacers.apBikes + 1;
        do {
            pRacer = *ppRacer;
            if (pRacer && (pRacer->nRacerKind == RACER_KIND_OPPONENT || (g_pCopRacer && pRacer == g_pCopRacer)) &&
                g_abNetworkRacerOwner[pRacer->bSlot] == nClient) {
                wMask = 1;
                wMask <<= (BYTE)pRacer->bSlot;
                g_awClientInWorldMasks[nClient] &= ~wMask;
                g_abNetworkRacerOwner[pRacer->bSlot] = -1;
            }
            ++ppRacer;
        } while (ppRacer < g_apRacers.apBikes + RACER_SLOT_COUNT);
    }
}

// HasRaceInvitation @ 0x00432500 -- __fastcall(ECX = racer); nonzero pfnMove as a boolean in AL.
// FUNCTION: ROADRASH 0x00432500
char __fastcall HasRaceInvitation(struct Racer *pRacer)
{
    return pRacer->pfnMove != 0;
}

#include "RACERCONTROL.H"

// ResetCopAfterBust @ 0x00432510 -- __cdecl; zeroes the third word of the cop's relation row for the player
// before transferring its ownership.
// FUNCTION: ROADRASH 0x00432510
void ResetCopAfterBust(void)
{
    int nBiker;

    if (g_nGameRaceState != 4 && g_pPlayerRacer && g_pCopRacer) {
        nBiker = g_pPlayerRacer->pRider->pSpec->bBikerId;
        g_pCopRacer->pRider->pSpec->aanAttitudeGoal[nBiker][2] = 0;
        g_pCopRacer->pRider->pSpec->aanAttitude[nBiker][2] = g_pCopRacer->pRider->pSpec->aanAttitudeGoal[nBiker][2];
        ReassignRacerOwner(g_pCopRacer->bSlot);
    }
}

#include "NETSTAGE.H"
void BuildRacerOwnerSnapshot(void);
void BuildInWorldMaskSnapshot(void);

// SendRacerOwnerSnapshot @ 0x004325a0 -- __cdecl; host queue preparation.
// Builds the tag-15/kind-7 ownership snapshot before marking other riders dirty.
// FUNCTION: ROADRASH 0x004325a0
void SendRacerOwnerSnapshot(void)
{
    if (g_bHasJoinedNetwork | g_bIsNetworkHost) {
        BuildRacerOwnerSnapshot();
        MarkNetworkDirtyPerRider(NETWORK_SESSION_TAG, NETWORK_SESSION_OWNERS, (BYTE)g_pPlayerRacer->bSlot);
    }
}

// BuildRacerOwnerSnapshot @ 0x004325d0 -- __cdecl; exactly sixteen ownership bytes.
// The last two bytes of the 24-byte record remain unchanged.
// FUNCTION: ROADRASH 0x004325d0
void BuildRacerOwnerSnapshot(void)
{
    RaceStatePacket *pPacket;

    if (g_bHasJoinedNetwork | g_bIsNetworkHost) {
        pPacket = &g_abNetSessionOwnerBuffer;
        pPacket->bRacer = (BYTE)g_pPlayerRacer->bSlot;
        pPacket->bTag = NETWORK_SESSION_TAG;
        pPacket->dwFrame = g_dwFrameCounter;
        pPacket->abPayload[0] = NETWORK_SESSION_OWNERS;
        memcpy(pPacket->abPayload + 1, g_abNetworkRacerOwner, sizeof(g_abNetworkRacerOwner));
    }
}

// ApplyRacerOwnerSnapshot @ 0x00432640 -- __fastcall(ECX = tag-15, kind-7 ownership snapshot).
// Local ownership is preserved and a proposed local assignment is never taken; an invalid one sends a release.
// FUNCTION: ROADRASH 0x00432640
void __fastcall ApplyRacerOwnerSnapshot(const RaceStatePacket *pPacket)
{
    int nRacer;
    struct Racer *pRacer;

    if (IsRacerTableReady() && g_pPlayerRacer) {
        for (nRacer = 0; nRacer < RACER_SLOT_COUNT; ++nRacer) {
            if ((BYTE)g_abNetworkRacerOwner[nRacer] != (BYTE)g_pPlayerRacer->bSlot) {
                if (pPacket->abPayload[1 + nRacer] != (BYTE)g_pPlayerRacer->bSlot) {
                    g_abNetworkRacerOwner[nRacer] = pPacket->abPayload[1 + nRacer];
                } else if (g_pPlayerRacer->bSlot != nRacer) {
                    pRacer = FindRacerById(nRacer);
                    if (pRacer && (!pRacer->bInWorld || !IsNetworkClientRacing(g_pPlayerRacer->bSlot))) {
                        g_abNetworkRacerOwner[pRacer->bSlot] = -1;
                        SendRacerRelease(pRacer->bSlot);
                    }
                }
            }
        }
    }
}

// SendInWorldMaskSnapshot @ 0x004326e0 -- __cdecl; host queue preparation.
// The kind-6 snapshot carries the eight 16-bit g_awClientInWorldMasks words: which racers are in each
// client's world.
// FUNCTION: ROADRASH 0x004326e0
void SendInWorldMaskSnapshot(void)
{
    if (g_bHasJoinedNetwork | g_bIsNetworkHost) {
        BuildInWorldMaskSnapshot();
        MarkNetworkDirtyPerRider(NETWORK_SESSION_TAG, NETWORK_SESSION_IN_WORLD, (BYTE)g_pPlayerRacer->bSlot);
    }
}

// BuildInWorldMaskSnapshot @ 0x00432710 -- __cdecl; copies the complete client-mask table.
// FUNCTION: ROADRASH 0x00432710
void BuildInWorldMaskSnapshot(void)
{
    RaceStatePacket *pPacket;

    if (g_bHasJoinedNetwork | g_bIsNetworkHost) {
        pPacket = &g_abNetSessionInWorldBuf;
        pPacket->bRacer = (BYTE)g_pPlayerRacer->bSlot;
        pPacket->bTag = NETWORK_SESSION_TAG;
        pPacket->dwFrame = g_dwFrameCounter;
        pPacket->abPayload[0] = NETWORK_SESSION_IN_WORLD;
        memcpy(pPacket->abPayload + 1, g_awClientInWorldMasks, sizeof(g_awClientInWorldMasks));
    }
}

// ApplyInWorldMaskSnapshot @ 0x00432780 -- __fastcall(ECX = tag-15, kind-6 in-world mask snapshot).
// Copies the host's eight masks except the local client's own; source and destination advance independently.
// FUNCTION: ROADRASH 0x00432780
void __fastcall ApplyInWorldMaskSnapshot(const RaceStatePacket *pPacket)
{
    BYTE *pLocalId;
    WORD *pMask;
    int nClient;
    const WORD *pSource;

    if (IsRacerTableReady()) {
        nClient = 0;
        pSource = (const WORD *)(pPacket->abPayload + 1);
        pMask = g_awClientInWorldMasks;
        pLocalId = (BYTE *)&g_pPlayerRacer->bSlot;
        do {
            if ((signed char)*pLocalId != nClient) *pMask = *pSource;
            ++pSource;
            ++pMask;
            ++nClient;
        } while (pMask < g_awClientInWorldMasks + NETWORK_CLIENT_COUNT);
    }
}

#include "BIKECONTROL.H"

// SendRaceChallenge @ 0x004327d0 -- __cdecl; publishes the weapon snapshot to the per-rider dirty banks.
// FUNCTION: ROADRASH 0x004327d0
void SendRaceChallenge(void)
{
    if (g_bHasJoinedNetwork | g_bIsNetworkHost) {
        BuildChallengePacket();
        MarkNetworkDirtyPerRider(NETWORK_SESSION_TAG, NETWORK_SESSION_CHALLENGE, (BYTE)g_pPlayerRacer->bSlot);
    }
}

// BuildChallengePacket @ 0x00432800 -- __cdecl; absent racer slots retain their previous packet bytes.
// FUNCTION: ROADRASH 0x00432800
void BuildChallengePacket(void)
{
    struct Racer **ppRacer;
    struct Racer *pRacer;
    RaceStatePacket *pPacket;

    if (g_bHasJoinedNetwork | g_bIsNetworkHost) {
        pPacket = &g_abChallengeRecord;
        pPacket->bRacer = (BYTE)g_pPlayerRacer->bSlot;
        pPacket->bTag = NETWORK_SESSION_TAG;
        pPacket->dwFrame = g_dwFrameCounter;
        pPacket->abPayload[0] = NETWORK_SESSION_CHALLENGE;
        ppRacer = g_apRacers.apBikes;
        do {
            pRacer = *ppRacer;
            if (pRacer)
                g_abChallengeRecord.abPayload[1 + pRacer->bSlot] = (BYTE)pRacer->pRider->nWeapon;
            ++ppRacer;
        } while (ppRacer < g_apRacers.apBikes + RACER_SLOT_COUNT);
    }
}

// SetChallengeState @ 0x00432880 -- __fastcall(ECX = tag-15, kind-8 snapshot).
// The per-racer value is a signed byte stored in its paired rider's nWeapon dword, not a challenge flag.
// FUNCTION: ROADRASH 0x00432880
void __fastcall SetChallengeState(const RaceStatePacket *pPacket)
{
    int *pValue;
    struct Racer **ppRacer;
    int nValue;
    struct Racer *pRacer;

    if (IsRacerTableReady()) {
        ppRacer = g_apRacers.apBikes;
        do {
            pRacer = *ppRacer;
            if (pRacer) {
                nValue = (signed char)pPacket->abPayload[1 + pRacer->bSlot];
                pValue = &pRacer->pRider->nWeapon;
                if (*pValue != nValue) *pValue = nValue;
            }
            ++ppRacer;
        } while (ppRacer < g_apRacers.apBikes + RACER_SLOT_COUNT);
    }
}

// SetChallengePair @ 0x004328d0 -- __fastcall(ECX = recipient id, DL = signed weapon), stack = previous owner id.
// FUNCTION: ROADRASH 0x004328d0
void __fastcall SetChallengePair(int nRacer, signed char bWeapon, int nPrevious)
{
    struct Racer *pRacer;
    int *pWeapon;

    pRacer = FindRacerById(nRacer);
    if (pRacer) {
        pWeapon = &pRacer->pRider->nWeapon;
        if (*pWeapon != bWeapon) *pWeapon = bWeapon;
    }
    pRacer = FindRacerById(nPrevious);
    if (pRacer) {
        pWeapon = &pRacer->pRider->nWeapon;
        if (*pWeapon) *pWeapon = 0;
    }
}

// Cop release/announcement state follows the ownership and snapshot procedures.
// The two bytes retain their native four-byte spacing before CAMSCROLL's word.
// GLOBAL: ROADRASH 0x0046cf20
BYTE g_bCopReleasePending = 0;
// GLOBAL: ROADRASH 0x0046cf24
BYTE g_bCopAnnouncementPending = 0;

// SetCopReleasePending @ 0x00432930 -- __fastcall(CL = mode byte).
// FUNCTION: ROADRASH 0x00432930
void __fastcall SetCopReleasePending(BYTE bMode)
{
    g_bCopReleasePending = bMode;
}

#include "RACEINPUTPKT.H"

char HaveAllClientsFinished(void);

int CountActiveRacers(void);

// IsCopReleasePending @ 0x00432940 -- __cdecl, byte result in AL.
// Distinct from IsCopAnnouncementPending @ 0x004329a0: this reads g_bCopReleasePending,
// not the cop announcement latch. ProcessGameFrame calls both entries.
// FUNCTION: ROADRASH 0x00432940
BYTE IsCopReleasePending(void)
{
    return g_bCopReleasePending;
}

// SetNetworkTransition @ 0x00432950 -- __fastcall(ECX = value, DL = cop name), source racer on stack; first one wins.
// FUNCTION: ROADRASH 0x00432950
void __fastcall SetNetworkTransition(DWORD dwValue, BYTE bCopName, BYTE bSource)
{
    if (!g_bCopAnnouncementPending) {
        g_PendingCopAnnouncement.dwDistance = dwValue;
        g_PendingCopAnnouncement.bSource = bSource;
        g_PendingCopAnnouncement.bCopName = bCopName;
        g_bCopAnnouncementPending = 1;
    }
}

// LockNetworkState @ 0x00432980 -- no arguments; clears the cop announcement latch under g_RaceSyncLock.
// FUNCTION: ROADRASH 0x00432980
void LockNetworkState(void)
{
    EnterCriticalSection(&g_RaceSyncLock);
    g_bCopAnnouncementPending = 0;
    LeaveCriticalSection(&g_RaceSyncLock);
}

// IsCopAnnouncementPending @ 0x004329a0 -- __cdecl, result in AL.
// FUNCTION: ROADRASH 0x004329a0
BYTE IsCopAnnouncementPending(void)
{
    return g_bCopAnnouncementPending;
}

// DestroyRacers @ 0x00405510 clears the two adjacent sixteen-pointer tables.
// Native common-name order keeps the finish byte at the tables' end;
// ReleaseNetworkRiderBuffers @ 0x004054b0 uses that address as its loop bound.
extern BYTE g_bPlayerFinishPlace;

void __fastcall HandleCopRacerAnnouncement(BYTE *pTrack, char bName, BYTE bSource);

struct RoadTile *__fastcall StepTileByDistance(struct RoadTile *pTile, int nDistance);

// ProcessNetworkTransition @ 0x004329b0 -- __cdecl; consumes a pending cop announcement.
// The in-world mask is sign-extended from a word before its bit test. A missing racer,
// or one not in this client's world, leaves the latch pending for a later frame.
// Separate from the early NETCOP handler so native object order does not place this
// later frame consumer ahead of ReleaseCopRacer @ 0x00407310.
// FUNCTION: ROADRASH 0x004329b0
void ProcessNetworkTransition(void)
{
    struct Racer *pBike = g_pPlayerRacer->bSlot == g_PendingCopAnnouncement.bSource ? g_pPlayerRacer : FindRacerById(g_PendingCopAnnouncement.bSource);

    if (pBike && ((1U << (BYTE)pBike->bSlot) & (int)(short)g_awClientInWorldMasks[g_pPlayerRacer->bSlot])) {
        HandleCopRacerAnnouncement((BYTE *)StepTileByDistance((struct RoadTile *)pBike->pTile, g_PendingCopAnnouncement.dwDistance),
                                   (char)g_PendingCopAnnouncement.bCopName, g_PendingCopAnnouncement.bSource);
        LockNetworkState();
    }
}

// SendRacerRelease @ 0x00432a30 -- __fastcall(ECX = racer slot).
// FUNCTION: ROADRASH 0x00432a30
void __fastcall SendRacerRelease(int nRacer)
{
    if (g_bHasJoinedNetwork | g_bIsNetworkHost) {
        BuildRacerReleasePacket(nRacer);
        BroadcastNetworkDirty(NETWORK_RACER_STATUS_TAG, (BYTE)nRacer);
    }
}

// BuildRacerReleasePacket @ 0x00432a60 -- __fastcall(ECX = racer slot).
// FUNCTION: ROADRASH 0x00432a60
void __fastcall BuildRacerReleasePacket(int nRacer)
{
    struct RacerStatusPacket *pPacket;

    if (g_bHasJoinedNetwork | g_bIsNetworkHost) {
        pPacket = (struct RacerStatusPacket *)(g_aNetRacerStateOut + nRacer);
        pPacket->bRacer = (BYTE)g_pPlayerRacer->bSlot;
        pPacket->bTag = NETWORK_RACER_STATUS_TAG;
        pPacket->dwFrame = g_dwFrameCounter;
        pPacket->bSubject = (BYTE)nRacer;
        pPacket->bInWorld = 0;
        pPacket->bSenderOwned = 0;
    }
}
