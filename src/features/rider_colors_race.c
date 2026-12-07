#include <windows.h>

#include "rider_colors.h"
#include "../compat/rider_colors_bridge.h"
#include "RECORDS.H"
#include "RACEWIRE.H"
#include "MENUINPUT.H"

void shim_log(const char *format, ...);

void rr95_rider_colors_race_begin(void)
{
    if (!g_pPlayerRacer || !g_pPlayerRacer->pRider || !g_pPlayerRacer->pRider->pStats) return;
    bool linked = g_bHasJoinedNetwork | g_bIsNetworkHost;
    int row = linked ? (signed char)g_pPlayerRacer->bSlot : g_pPlayerRacer->pRider->pStats->bBikeType;
    if (rr95_rider_colors_apply_row(row)) shim_log("rider colors: the player's paint row %d is in this race's colors", row);
}

void rr95_rider_colors_race_end(void)
{
    rr95_rider_colors_restore_row();
}
