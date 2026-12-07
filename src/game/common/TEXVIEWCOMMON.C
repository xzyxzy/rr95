// Uninitialized globals, in retail's order.
#include <windows.h>
#include "../TEXTURE.H"
#include "../RACERSPEC.H"
#include "../RENDERVIEW.H"
#include "../RENDERNODE.H"

// The texture, clip, race and tunnel state that closes the run of globals SetupOpponentAI @ 0x00407990
// reaches through its biased spec-table address.
// GLOBAL: ROADRASH 0x004c5d50
BYTE *g_pTexelSpanDest;
// Unused on purpose: no instruction touches the 12 bytes from 0x004c5d54, and this filler, aligned to
// 0x004c5d58, keeps the clip bounds at retail's offsets.
// GLOBAL: ROADRASH 0x004c5d58
DWORD g_adwSpanUnused[2];
// GLOBAL: ROADRASH 0x004c5d60
int g_nClipLowX;
// GLOBAL: ROADRASH 0x004c5d64
int g_nClipLowY;
// GLOBAL: ROADRASH 0x004c5d68
int g_nClipHighX;
// GLOBAL: ROADRASH 0x004c5d6c
int g_nClipHighY;
// GLOBAL: ROADRASH 0x004c5d70
BYTE g_bRaceChallengeInProgress;
// Unused on purpose: no instruction touches the 7 bytes from 0x004c5d71, and this filler, aligned to
// 0x004c5d74, keeps g_bPlayerFinishOrder at retail's offset.
// GLOBAL: ROADRASH 0x004c5d74
BYTE g_abRaceUnused[4];
// GLOBAL: ROADRASH 0x004c5d78
BYTE g_bPlayerFinishOrder;
// GLOBAL: ROADRASH 0x004c5d7c
int g_nGameRaceState;
// GLOBAL: ROADRASH 0x004c5d80
int g_nArchivePageTouch;
// GLOBAL: ROADRASH 0x004c5d84
DWORD g_nResourceOpenError;
// GLOBAL: ROADRASH 0x004c5d88
struct QuadQueueNode *g_pQuadQueueNextNode;
// GLOBAL: ROADRASH 0x004c5d90
BYTE g_abControlByVk[256];
// GLOBAL: ROADRASH 0x004c5e90
BYTE g_bCamInTunnel;
// The first CEL pointer follows the arch and supplies the portal loop's end.
// GLOBAL: ROADRASH 0x004c5ea0
POINT g_aPortalArchOutline[PORTAL_POINT_COUNT];
// GLOBAL: ROADRASH 0x004c5ed0
struct RenderNode *g_pRoadsideFillCel;
// GLOBAL: ROADRASH 0x004c5ed4
struct RenderNode *g_pTerrainStripCel;
// GLOBAL: ROADRASH 0x004c5ee0
POINT g_aPortalWallPoint[PORTAL_POINT_COUNT];
// GLOBAL: ROADRASH 0x004c5f10
int g_nNitroCharge;
// GLOBAL: ROADRASH 0x004c5f20
DWORD g_adwJitteredRacerSpecs[JITTERED_SPEC_COUNT * RACER_SPEC_DWORDS + 2];
