#include "fork_cop_fix.h"
#include "../settings/feature_flags.h"

static bool enabled = true;

bool rr95_fork_cop_fix_startup(RRSettings *settings)
{
    enabled = true;
    return rr_feature_flag_load_default(settings, "RR95ForkCopFix", true, &enabled);
}

bool rr95_fork_cop_fix_enabled(void) { return enabled; }

int rr95_fork_cop_fix_x(int center, int road_x)
{
    return enabled ? center * 256 + road_x : center + road_x;
}
