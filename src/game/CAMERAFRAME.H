#ifndef RR_CAMERAFRAME_H
#define RR_CAMERAFRAME_H

#include <windows.h>

// UpdateRenderList snapshots ten contiguous dwords at 0x004b7ee0 into
// 0x004bc7d0. The final word carries a byte-wide cadence flag. Keeping either
// block as independent globals would make the retail REP MOVSD copy invalid.
extern int g_anCameraFrame[10];
extern int g_anRenderCameraSnapshot[10];
// How far the camera sits behind the rider, and the lowest it goes.
#define CAMERA_TRAIL_Z 256
#define CAMERA_MIN_HEIGHT 150
#define g_nCameraSpeed (g_anCameraFrame[1])
#define g_nCameraX (g_anCameraFrame[2])
#define g_nCameraY (g_anCameraFrame[3])
#define g_nCameraUnused4 (g_anCameraFrame[4])
#define g_nCameraZ (g_anCameraFrame[5])
#define g_nRoadScroll (g_anCameraFrame[6])
#define g_nCameraUnused7 (g_anCameraFrame[7])
#define g_nCameraUnused8 (g_anCameraFrame[8])
#define g_bTickCadenceFlags (*(BYTE *)&g_anCameraFrame[9])
#define g_nRenderCameraX (g_anRenderCameraSnapshot[2])
#define g_nRenderCameraY (g_anRenderCameraSnapshot[3])
#define g_nRenderCameraZ (g_anRenderCameraSnapshot[5])
#define g_nRenderSkyPan (g_anRenderCameraSnapshot[6])

#endif
