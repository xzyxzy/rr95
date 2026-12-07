#include "race_detail.h"
#include "../settings/feature_flags.h"
#include "NEARBYNET.H"
#include "ANIMCHAN.H"
#include "SPRITEQUAD.H"

extern DWORD *g_pBikerSheetSentinel;

static RRSettings *store;
static bool enabled = true;

bool rr95_race_detail_startup(RRSettings *settings)
{
    store = settings;
    return rr_feature_flag_load_default(settings, "RR95FullRaceDetail", true, &enabled);
}

bool rr95_race_detail_enabled(void) { return enabled; }

bool rr95_race_detail_select(bool value)
{
    if (!rr_feature_flag_save(store, "RR95FullRaceDetail", value)) return false;
    enabled = value;
    return true;
}

bool rr95_race_detail_full_rate(unsigned kind)
{
    return enabled && (kind == ENTITY_KIND_BIKE || kind == ENTITY_KIND_RIDER ||
                       kind == NEARBY_TRAFFIC || kind == NEARBY_HAZARD);
}

bool rr95_race_detail_select_car(AnimChannel *channel)
{
    if (!enabled) return false;
    /* Car archives order Cars, Car1, Car2 from most to least detailed.
       A missing sequence has group -1, even when its slot is non-null. */
    for (int i = 0; i < 3; ++i) {
        const AnimFrame *frame = channel->ppSequences[i];
        if (frame && frame->nGroup >= 0 && SetRiderAnimSequence(channel, (char)i)) {
            TickAnimSequenceState(channel);
            return true;
        }
    }
    channel->pFrame = NULL;
    return true;
}

void rr95_race_detail_mark_sprite(struct RenderNode *node, int base_scale)
{
    /* Only traffic uses this scale. Riders and bike shadows use the remap sheet. */
    if (enabled && (base_scale == SPRITE_SCALE_TRAFFIC || node->pSource == g_pBikerSheetSentinel))
        node->dwFlags |= RR95_VEHICLE_ART_NODE;
}

int rr95_race_detail_vehicle_mip(const struct QuadQueueNode *quad, int width, int levels, int original)
{
    const struct RenderNode *node = CONTAINING_RECORD(quad, struct RenderNode, queue);
    if (!(node->dwFlags & RR95_VEHICLE_ART_NODE)) return original;
    /* The software rasterizer supports texture pitches up to 256 pixels. */
    int level = 0;
    while (width > 256 && level + 1 < levels) { width >>= 1; ++level; }
    return width <= 256 ? level : -1;
}
