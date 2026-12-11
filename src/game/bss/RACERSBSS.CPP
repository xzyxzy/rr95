// DECOMPRESS.C/RACERS.C/ROADEDGE.C's uninitialized globals, in retail's order.
extern "C" {
#include "../RACEWIRE.H"
#include "../RACEINIT.H"
#include "../OBJPOOL.H"
#include "../RENDERVIEW.H"
#include "../RENDERNODE.H"
#include "../DYNFRAME.H"
#include <signal.h>
#include "../CAMERAFRAME.H"
#if defined(_WIN64)
#include "../../compat/codec_workspace.h"
#else
#include <windows.h>
#endif

// Cached SPEC chunk per bike type.
// GLOBAL: ROADRASH 0x0047ea40
BikeSpec *g_apBikeTypeSpecChunks[BIKE_SPEC_COUNT];
// LoadBikeSpec @ 0x00405e30 writes this; FreeBikeSpec @ 0x00405e80
// reads and clears it.
// GLOBAL: ROADRASH 0x0047ea7c
void *g_pBikeSpecArchive;
// GLOBAL: ROADRASH 0x0047ea80
int g_nTunnelInsetSlopeX;
// GLOBAL: ROADRASH 0x0047ea84
int g_nTunnelInsetSlopeY;
// InitializeDecompressor @ 0x0040e4d0 passes this 0x3134-byte buffer to explode
// and resets the following progress counter.
// GLOBAL: ROADRASH 0x0047ea88
#if defined(_WIN64)
BYTE g_abHuffmanWorkspace[RR95_HUFFMAN_WORKSPACE_SIZE];
#else
BYTE g_abHuffmanWorkspace[0x3134];
#endif
// GLOBAL: ROADRASH 0x00481bbc
DWORD g_dwDecompressReadCount;
}
