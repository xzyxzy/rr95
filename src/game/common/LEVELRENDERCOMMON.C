// Shared world/scene-renderer globals, in retail's common-storage order.
#include <windows.h>
#include "../RENDERVIEW.H"
#include "../CAMERAFRAME.H"
#include "../CRT.H"
#include "../HAZARDANIM.H"
#include "../DYNFRAME.H"
#include "../ANIMREC.H"
#include "../SPRITESTATE.H"

enum { RENDER_BUCKET_BANKS = 2, RENDER_BUCKET_COUNT = RENDER_SLOT_COUNT * RENDER_BUCKET_BANKS,
       RENDER_BUCKET_PAIRS = RENDER_BUCKET_COUNT / 2, DEPTH_RAMP_COUNT = 32 };

// SetupTileView's full detail cutoff segment.
// GLOBAL: ROADRASH 0x004ba180
int g_nFullDetailCutoffSegment;
// Two back-to-back banks of RENDER_SLOT_COUNT buckets, the first for each slot's first view, the second for its other branch.
// GLOBAL: ROADRASH 0x004ba190
struct RenderBucket g_aRenderBuckets[RENDER_BUCKET_COUNT];
// Render-side copy of the simulation camera block.
// GLOBAL: ROADRASH 0x004bc7d0
int g_anRenderCameraSnapshot[10];
