#include "klub_grudge.h"
#include "../settings/feature_flags.h"

static bool enabled = true;
char __fastcall CharacterToRacerIndex(char character);

bool rr95_klub_grudge_startup(RRSettings *settings)
{
    enabled = true;
    return rr_feature_flag_load_default(settings, "RR95KlubGrudgeFix", true, &enabled);
}

bool rr95_klub_grudge_enabled(void) { return enabled; }

unsigned int rr95_klub_grudge_row(unsigned int opponent)
{
    return enabled ? (unsigned int)CharacterToRacerIndex((char)(opponent + 1)) : opponent;
}
