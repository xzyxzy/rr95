#include <windows.h>

#include "RENDERREC.H"
#include "RENDERNODE.H"

#include "building_end_faces.h"
#include "../compat/building_end_faces_bridge.h"
#include "../settings/feature_flags.h"

#include <stdint.h>

static bool enabled = true;

bool rr95_building_end_faces_startup(RRSettings *settings)
{
    enabled = true;
    return rr_feature_flag_load_default(settings, "RR95TiledBuildingEnds", true, &enabled);
}

bool rr95_building_end_faces_enabled(void) { return enabled; }

int rr95_building_end_face_copies(int world_height)
{
    int copies = (world_height + RR95_END_FACE_TILE_LENGTH / 2) / RR95_END_FACE_TILE_LENGTH;

    if (copies < 1) return 1;
    if (copies > 16) return 16;
    return copies;
}

struct RenderNode *rr95_building_end_face(struct RenderNode *node, int *span, int world_height)
{
    int copies = enabled ? rr95_building_end_face_copies(world_height) : 1;
    int left = span[1], width = span[3], slice[4], i;
    struct RenderNode *pushed = NULL;

    if (copies <= 1) return PushAxisAlignedNode(node, span);
    slice[0] = span[0];
    slice[2] = span[2];
    for (i = 0; i < copies; ++i) {
        int from = left + (int)((int64_t)width * i / copies);
        int to = left + (int)((int64_t)width * (i + 1) / copies);
        slice[1] = from;
        slice[3] = to - from;
        pushed = PushAxisAlignedNode(node, slice);
    }
    return pushed;
}
