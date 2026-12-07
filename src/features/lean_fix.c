#include "lean_fix.h"
#include "../settings/feature_flags.h"

static bool enabled = true;

bool rr95_lean_fix_startup(RRSettings *settings)
{
    enabled = true;
    return rr_feature_flag_load_default(settings, "RR95LeanFix", true, &enabled);
}

bool rr95_lean_fix_enabled(void) { return enabled; }
