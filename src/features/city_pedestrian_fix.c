#include "city_pedestrian_fix.h"
#include "../settings/feature_flags.h"
#include "NEARBYNET.H"
#include "ANIMREC.H"
#include "DYNFRAME.H"
#include "SPRITEQUAD.H"

#include <string.h>

static bool enabled = true;

bool rr95_city_pedestrian_fix_startup(RRSettings *settings)
{
    return rr_feature_flag_load_default(settings, "RR95CityPedestrianFix", true, &enabled);
}

bool rr95_city_pedestrian_anchor(struct Entity *entity, const struct ShapeFrame *cel)
{
    if (!enabled || entity->dwKind != NEARBY_HAZARD || !cel->pNode || !cel->pSource) return false;
    const struct DynamicFrame *image = (const struct DynamicFrame *)cel->pSource;
    if (image->dwMagic != DYNAMIC_FRAME_MAGIC || (image->dwFlags & SPRITE_FRAME_FIXED_SIZE) ||
        memcmp(image->adwFrameData, "BMN1DS", 6)) return false;

    /* The City BMN1DS poses have no anchors. EmitTrackSpriteQuad draws the crop,
       not the 83 by 92 canvas. Put the bottom center of that crop on the actor. */
    int width = image->nRight - image->nLeft, height = image->nBottom - image->nTop;
    if (width <= 0 || height <= 0 || width >= 1024 || height >= 1024 ||
        image->nLeft < 0 || image->nTop < 0 || image->nRight >= image->nWidth || image->nBottom >= image->nHeight)
        return false;
    entity->nAnchorX = width / 2;
    entity->nAnchorY = height;
    return true;
}
