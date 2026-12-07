// LEVELRENDER.C's slots, bucket template and depth ramp, in retail's common-storage order.
#include <windows.h>
#include "../RENDERVIEW.H"
#include "../CAMERAFRAME.H"
#include "../CRT.H"

typedef struct RenderSlot RenderSlot;
enum { RENDER_BUCKET_BANKS = 2, RENDER_BUCKET_COUNT = RENDER_SLOT_COUNT * RENDER_BUCKET_BANKS,
       RENDER_BUCKET_PAIRS = RENDER_BUCKET_COUNT / 2, DEPTH_RAMP_COUNT = 32 };

// GLOBAL: ROADRASH 0x004bc800
RenderSlot g_aRenderSlots[RENDER_SLOT_COUNT];
// GLOBAL: ROADRASH 0x004c10c8
int g_nMinRenderSlotClipY;
// Bucket template; reset leaves nKey and pSceneryRecord alone.
// The ramp's incremented index addresses its first store from the template's last
// dword, apHazardCache[5].
// GLOBAL: ROADRASH 0x004c10d0
struct RenderBucket g_RenderBucketTemplate;
// 33 entries; the last repeats the ramp's final value.
// GLOBAL: ROADRASH 0x004c1160
int g_anDepthRamp[DEPTH_RAMP_COUNT + 1];
