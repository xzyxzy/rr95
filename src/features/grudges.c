#include <windows.h>

#include "grudges.h"
#include "../settings/feature_flags.h"
#include "RACERSPEC.H"
#include "RECORDS.H"

#if defined(_WIN64)
#include "../compat/racer_data_native.h"
#else
extern BYTE g_abBikeSpecDataTable[RACER_SPEC_COUNT * RACER_SPEC_BYTES];
#endif
extern BYTE g_abLocalPlayer[32];
extern struct Racer *g_pPlayerRacer;
char __fastcall CharacterToRacerIndex(char character);

static bool enabled = true;

bool rr95_grudges_startup(RRSettings *settings)
{
    enabled = true;
    return rr_feature_flag_load_default(settings, "RR95GrudgeSheet", true, &enabled);
}

bool rr95_grudges_enabled(void) { return enabled; }

int rr95_grudge_bound(int step, int level, int place)
{
    int adjustment = place < 4 ? 4 - place : 0;
    return (16 - adjustment) * step - level * (step + step / 2);
}

int rr95_grudge_marks(int score, int level, int place)
{
    int pal = rr95_grudge_bound(1000, level, place), hostile = rr95_grudge_bound(2000, level, place);
    if (score < pal) return score < pal / 2 ? 0 : 1;
    if (score < hostile) return score < pal + (hostile - pal) / 2 ? 2 : 3;
    return score < hostile * 2 ? 4 : 5;
}

char rr95_grudge_mood(int marks)
{
    return marks < 2 ? 'F' : marks < 4 ? 'N' : 'H';
}

int rr95_grudge_place(void)
{
    return g_pPlayerRacer ? g_pPlayerRacer->pRider->nPlace : 15;
}

int rr95_grudge_score(int character)
{
#if defined(_WIN64)
    const struct RacerSpec *specs = rr95_racer_specs;
#else
    const struct RacerSpec *specs = (const struct RacerSpec *)g_abBikeSpecDataTable;
#endif
    int biker = specs[(int)CharacterToRacerIndex((char)g_abLocalPlayer[PLAYER_CHARACTER])].bBikerId;
    if (biker < 0 || biker >= ATTITUDE_BIKERS) return 0;
    const int *row = specs[(int)CharacterToRacerIndex((char)character)].aanAttitude[biker];
    return row[1] - row[0] + row[2];
}

static bool before(const RRGrudge *a, const RRGrudge *b)
{
    if (a->marks != b->marks) return a->marks > b->marks;
    if (a->score != b->score) return a->score > b->score;
    return a->character < b->character;
}

int rr95_grudges_read(RRGrudge *out, int capacity)
{
    RRGrudge rows[RR95_GRUDGE_RIDERS];
    int level = g_abLocalPlayer[PLAYER_LEVEL], place = rr95_grudge_place(), count = 0;
    for (int character = 1; character <= RR95_GRUDGE_RIDERS; ++character) {
        if (character == g_abLocalPlayer[PLAYER_CHARACTER]) continue;
        RRGrudge entry = {character, rr95_grudge_score(character), 0};
        entry.marks = rr95_grudge_marks(entry.score, level, place);
        int slot = count++;
        while (slot > 0 && before(&entry, &rows[slot - 1])) {
            rows[slot] = rows[slot - 1];
            --slot;
        }
        rows[slot] = entry;
    }
    if (count > capacity) count = capacity < 0 ? 0 : capacity;
    for (int i = 0; i < count; ++i) out[i] = rows[i];
    return count;
}
