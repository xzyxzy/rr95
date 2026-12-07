#ifndef RR95_RACE_STATE_H
#define RR95_RACE_STATE_H

enum { RR95_RACE_ACTIVE = 1, RR95_RACE_ABANDONED = 5 };

extern int g_nGameRaceState;

static inline void rr95_race_abandon(void)
{
    if (g_nGameRaceState == RR95_RACE_ACTIVE) g_nGameRaceState = RR95_RACE_ABANDONED;
}

#endif
