#include "NETSESSION.H"
#include <string.h>
#include "HELLOFRAME.H"

enum { NETWORK_FRAME_HELLO = 1 };

// InitializeNetworkInfo @ 0x0043c380 -- __fastcall(ECX = four-byte id, EDX = server flag).
// Fills the existing 0x4c-byte frame as a HelloFrame. Copying through a pointer keeps retail's
// unknown-length string copy; the literal pools at 0x0046ddac with four-byte alignment.
// FUNCTION: ROADRASH 0x0043c380
void __fastcall InitializeNetworkInfo(const DWORD *pId, int nServer)
{
    struct HelloFrame *pFrame = (struct HelloFrame *)g_abHelloFrame;
    const char *pszCopyright = "Copyright (c) 1996 by Papyrus D.G, Inc";

    memset(g_abHelloFrame, 0, sizeof(g_abHelloFrame));
    g_dwLastPeerHelloId = 0;
    pFrame->bType = NETWORK_FRAME_HELLO;
    pFrame->dwId = *pId;
    pFrame->cRole = nServer ? 'S' : 'R';
    strcpy(pFrame->szCopyright, pszCopyright);
}

// ClearNetworkFlag @ 0x0043c3e0 -- __fastcall(ECX = client).
// FUNCTION: ROADRASH 0x0043c3e0
void __fastcall ClearNetworkFlag(int nClient)
{
    g_adwLinkState[nClient] = 0;
}

#include "NETXMIT.H"

extern BYTE g_abHelloFrame[XMIT_FRAME_SIZE];

// SendNetworkStatus @ 0x0043c3f0 -- __fastcall(ECX = client); status byte is offset eight of the shared frame.
// FUNCTION: ROADRASH 0x0043c3f0
void __fastcall SendNetworkStatus(int nClient)
{
    switch (g_adwLinkState[nClient]) {
    case 0: g_abHelloFrame[8] = XMIT_STATUS_NEW; break;
    case 1: g_abHelloFrame[8] = XMIT_STATUS_READY; break;
    default: g_abHelloFrame[8] = XMIT_STATUS_OTHER; break;
    }
    SendNetworkPacket(nClient, g_abHelloFrame, sizeof(g_abHelloFrame));
}

#include "NETFRAME.H"

extern DWORD g_dwLastPeerHelloId;

// HandlePacketHandshake @ 0x0043c430 -- __fastcall(ECX = client, EDX = frame); the final state-one store is unconditional.
// FUNCTION: ROADRASH 0x0043c430
DWORD __fastcall HandlePacketHandshake(int nClient, const BYTE *pFrame)
{
    g_dwLastPeerHelloId = ((const struct HelloFrame *)pFrame)->dwId;
    if (((const struct HelloFrame *)pFrame)->dwId == ((struct HelloFrame *)g_abHelloFrame)->dwId) {
        if (!g_adwLinkState[nClient]) g_adwLinkState[nClient] = 1;
    } else if (g_adwLinkState[nClient] == 1) {
        g_adwLinkState[nClient] = 2;
    }
    g_adwLinkState[nClient] = 1;
    return 1;
}

// The link-state accessors. EA's anniversary image keeps these four procedures beside the two above.
// Its incremental link prunes nothing; retail's reference pass drops every procedure nothing calls,
// and all the data they use is still in retail. Addresses below belong to the anniversary image; see
// tools/filecheck/linkstate/README.md for verification and limits.

// GetLastPeerHelloId @ 0x00478c40 (anniversary) -- no arguments; the only reader of the id the handshake stores.
DWORD GetLastPeerHelloId(void)
{
    return g_dwLastPeerHelloId;
}

void __fastcall ClearNetworkFlag(int nClient);

// SetHelloFrameId @ 0x00478cb0 (anniversary) -- __fastcall(ECX = four-byte id); client 0 starts over at state zero.
// The direct zero store matches the secondary body. An inlined ClearNetworkFlag(0)
// would look the same there; the direct spelling is an approved reconstruction choice.
void __fastcall SetHelloFrameId(const DWORD *pId)
{
    ((struct HelloFrame *)g_abHelloFrame)->dwId = *pId;
    g_adwLinkState[0] = 0;
}

// SetNetworkFlag @ 0x00478cd0 (anniversary) -- __fastcall(ECX = client); the state-one twin of ClearNetworkFlag.
void __fastcall SetNetworkFlag(int nClient)
{
    g_adwLinkState[nClient] = 1;
}

// IsLinkStateTwo @ 0x00478ce0 (anniversary) -- no arguments; client 0 only. Retail stores state two and never tests it.
int IsLinkStateTwo(void)
{
    return g_adwLinkState[0] == 2;
}
