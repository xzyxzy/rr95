#include "../compat/upstream_declarations.h"
#include "../compat/cop_aggression_bridge.h"
#include "../compat/rider_aggression_bridge.h"
#include <windows.h>
#include <stdlib.h>

// Percentage added to a rival's nMaxSpeed by how far (in tiles) it is ahead of
// the player, indexed from -9 (well behind, +15%) to +10 (well ahead, -1%).
// GLOBAL: ROADRASH 0x004659b0
int g_anOpponentSpeedTable[20] = {
    15, 15, 15, 15, 15, 14, 13, 12, 11, 10, 9, 8, 7, 6, 4, 2, 0, 0, -1, -1
};

// Declared here, not through RACEWIRE.H: that header's declarations swap the operands of a g_pPlayerRacer compare.
extern BYTE *g_pPlayerRacer, *g_pCopRacer;
extern BYTE g_abLocalPlayer[32];
extern int g_nGameRaceState;

// Unnamed on purpose: naming them moves UpdateOpponentBehavior off retail's registers.
#include "RECORDS.H"
struct Entity;

#define AI_STATE(pRacer) ((pRacer)->pRider->pSpec)
#define IS_COP(pRacer) (g_pCopRacer && ((struct Racer *)g_pCopRacer)->pRider == (pRacer)->pRider)
#define PLAYER_PLACE (g_pPlayerRacer ? ((struct Racer *)g_pPlayerRacer)->pRider->nPlace : 15)
#define PODIUM_BONUS (PLAYER_PLACE < 4 ? 4 - PLAYER_PLACE : 0)
#define ATTITUDE_GAP(pRacer, c) \
    ((c) < ATTITUDE_BIKERS ? AI_STATE(pRacer)->aanAttitude[c][1] - AI_STATE(pRacer)->aanAttitude[c][0] + \
                AI_STATE(pRacer)->aanAttitude[c][2] : 0)
#define PLAYER_BEHIND(pRacer) (g_pPlayerRacer && ((struct Racer *)g_pPlayerRacer)->nZ < (pRacer)->nZ)

// UpdateOpponentBehavior @ 0x004082f0 -- __fastcall(ECX = racer); rival AI, run once at the start line
// and then whenever nBehaviorTicks reaches 60.
// Eases the ten attitude triples toward their goals once per 60 ticks, finds the
// nearest racers ahead and behind, grades each, picks a combat target, then sets the
// maximum speed (nMaxSpeed) from the level tables with the rubber band against the player.
// FUNCTION: ROADRASH 0x004082f0
void __fastcall UpdateOpponentBehavior(struct Racer *pRacer)
{
    struct RacerSpec *pAI;
    int nRange;
    char i;
    int nClassBehind;
    int *pAttitude;
    struct Racer *pAhead;
    struct Racer *pTarget;
    char cBehind;
    char c;
    struct Racer *pBehind;
    int nClassAhead;
    int nClass;
    int nGap;

    pAI = AI_STATE(pRacer);
    if (IS_COP(pRacer)) {
        nRange = 0x5000;
    } else {
        nRange = 0xa00;
    }
    while (pAI->nBehaviorTicks >= 60) {
        if (IS_COP(pRacer) && rr95_cop_aggression_sag(pAI)) {
            pAI->nMaxSpeed = pAI->anMaxSpeedByLevel[g_abLocalPlayer[PLAYER_LEVEL]];
        }
        for (i = 0; i < ATTITUDE_BIKERS; i++) {
            pAttitude = pAI->aanAttitude[i];
            if (pAttitude[ATTITUDE_TO_GOAL] != pAttitude[0]) {
                if (pAttitude[ATTITUDE_TO_GOAL] < pAttitude[0]) {
                    pAttitude[0] -= pAI->anAttitudeStep[0];
                    if (pAttitude[ATTITUDE_TO_GOAL] > pAttitude[0]) pAttitude[0] = pAttitude[ATTITUDE_TO_GOAL];
                } else {
                    // Retail loads anAttitudeStep[0] before the value here, unlike the two values below.
                    pAttitude[0] = pAI->anAttitudeStep[0] + pAttitude[0];
                    if (pAttitude[ATTITUDE_TO_GOAL] < pAttitude[0]) pAttitude[0] = pAttitude[ATTITUDE_TO_GOAL];
                }
            }
            if (pAttitude[1] != pAttitude[ATTITUDE_TO_GOAL + 1]) {
                if (pAttitude[1] > pAttitude[ATTITUDE_TO_GOAL + 1]) {
                    pAttitude[1] -= pAI->anAttitudeStep[1];
                    if (pAttitude[1] < pAttitude[ATTITUDE_TO_GOAL + 1]) pAttitude[1] = pAttitude[ATTITUDE_TO_GOAL + 1];
                } else {
                    pAttitude[1] += pAI->anAttitudeStep[1];
                    if (pAttitude[1] > pAttitude[ATTITUDE_TO_GOAL + 1]) pAttitude[1] = pAttitude[ATTITUDE_TO_GOAL + 1];
                }
            }
            if (pAttitude[2] != pAttitude[ATTITUDE_TO_GOAL + 2]) {
                if (pAttitude[2] > pAttitude[ATTITUDE_TO_GOAL + 2]) {
                    pAttitude[2] -= pAI->anAttitudeStep[2];
                    if (pAttitude[2] < pAttitude[ATTITUDE_TO_GOAL + 2]) pAttitude[2] = pAttitude[ATTITUDE_TO_GOAL + 2];
                } else {
                    pAttitude[2] += pAI->anAttitudeStep[2];
                    if (pAttitude[2] > pAttitude[ATTITUDE_TO_GOAL + 2]) pAttitude[2] = pAttitude[ATTITUDE_TO_GOAL + 2];
                }
            }
        }
        pAI->nBehaviorTicks -= 60;
    }

    pAhead = pAI->pAhead = FindRacerInProximity(pRacer, 1, nRange);
    pBehind = pAI->pBehind = FindRacerInProximity(pRacer, 0, nRange);

    if (pAhead) {
        c = AI_STATE(pAhead)->bBikerId;
        if (ATTITUDE_GAP(pRacer, c) >= rr95_rider_aggression_threshold(pRacer, (16 - PODIUM_BONUS) * 1000 - g_abLocalPlayer[PLAYER_LEVEL] * 1500)) {
            pAI->nAheadGrade = (ATTITUDE_GAP(pRacer, c) >= rr95_rider_aggression_threshold(pRacer, (16 - PODIUM_BONUS) * 2000 - g_abLocalPlayer[PLAYER_LEVEL] * 3000)) + 2;
        } else {
            pAI->nAheadGrade = 1;
        }
    } else {
        pAI->nAheadGrade = 0;
    }
    nClassAhead = pAI->nAheadGrade;
    if (pBehind) {
        cBehind = AI_STATE(pBehind)->bBikerId;
        if (ATTITUDE_GAP(pRacer, cBehind) >= rr95_rider_aggression_threshold(pRacer, (16 - PODIUM_BONUS) * 1000 - g_abLocalPlayer[PLAYER_LEVEL] * 1500)) {
            pAI->nBehindGrade = (ATTITUDE_GAP(pRacer, cBehind) >= rr95_rider_aggression_threshold(pRacer, (16 - PODIUM_BONUS) * 2000 - g_abLocalPlayer[PLAYER_LEVEL] * 3000)) + 2;
        } else {
            pAI->nBehindGrade = 1;
        }
    } else {
        pAI->nBehindGrade = 0;
    }
    nClassBehind = pAI->nBehindGrade;

    if ((char)nClassBehind < (char)nClassAhead) {
        pTarget = pAhead;
        nClass = nClassAhead;
    } else if ((char)nClassBehind > (char)nClassAhead) {
        pTarget = pBehind;
        nClass = nClassBehind;
    } else if (pBehind && pAhead) {
        if (abs(pRacer->nZ - pBehind->nZ) >= abs(pRacer->nZ - pAhead->nZ)) {
            pTarget = pAhead;
            nClass = nClassAhead;
        } else {
            pTarget = pBehind;
            nClass = nClassBehind;
        }
    } else if (pAhead) {
        pTarget = pAhead;
        nClass = nClassAhead;
    } else if (pBehind) {
        pTarget = pBehind;
        nClass = nClassBehind;
    } else {
        pTarget = 0;
        nClass = 0;
    }

    if (IS_COP(pRacer) && pTarget &&
        (!HasRaceInvitation(pTarget) || (!pTarget->nRacerKind && g_nGameRaceState == 4))) {
        pTarget = 0;
        nClass = 0;
    }
    pAI->pTarget = pTarget;
    pAI->nTargetGrade = nClass;

    if (!IS_COP(pRacer)) {
        pAI->nMaxSpeed = pAI->anMaxSpeedByLevel[g_abLocalPlayer[PLAYER_LEVEL]];
        pAI->nMinSpeed = pAI->anMinSpeedByLevel[g_abLocalPlayer[PLAYER_LEVEL]];
        if (((struct Racer *)g_pPlayerRacer == pAI->pAhead || pAI->pBehind == (struct Racer *)g_pPlayerRacer) && g_pPlayerRacer) {
            nGap = (pRacer->nZ - ((struct Racer *)g_pPlayerRacer)->nZ) >> 8;
            if (nGap >= -9) {
                if (nGap >= 10) nGap = 10;
            } else {
                nGap = -9;
            }
            pAI->nMaxSpeed = (g_anOpponentSpeedTable[nGap + 9] + 100) * pAI->nMaxSpeed / 100;
        } else if (pAI->pTarget && pAI->nTargetGrade == 3) {
            pAI->nMaxSpeed += pAI->nMaxSpeed / 8;
        } else {
            switch ((pAI->pAhead != 0) * 2 | (pAI->pBehind != 0)) {
            case 0:
                if (PLAYER_BEHIND(pRacer)) {
                    pAI->nMaxSpeed = (g_abLocalPlayer[PLAYER_LEVEL] + 44) * pAI->nMaxSpeed * 2 / 100;
                } else {
                    pAI->nMaxSpeed += pAI->nMaxSpeed / 4;
                }
                break;
            case 1:
                pAI->nMaxSpeed += pAI->nMaxSpeed / 16;
                break;
            case 2:
                pAI->nMaxSpeed = (g_abLocalPlayer[PLAYER_LEVEL] + 94) * pAI->nMaxSpeed / 100;
                break;
            case 3:
                if (PLAYER_BEHIND(pRacer)) {
                    pAI->nMaxSpeed = ((g_abLocalPlayer[PLAYER_LEVEL] - 6) / 2 + 100) * pAI->nMaxSpeed / 100;
                } else {
                    pAI->nMaxSpeed += pAI->nMaxSpeed / 32;
                }
                break;
            }
        }
        if (g_pPlayerRacer && ((struct Racer *)g_pPlayerRacer)->nMountState &&
            AbsDifference(((struct Racer *)g_pPlayerRacer)->nZ, pRacer->nZ) > 0xa00) {
            switch (g_abLocalPlayer[PLAYER_LEVEL]) {
            case 3:
                pAI->nMaxSpeed = pAI->nMaxSpeed * 3 / 4;
                break;
            case 4:
                break;
            default:
                pAI->nMaxSpeed /= 2;
                break;
            }
        }
    }
}

// Proximity, curve-speed and lane-target helpers live in AISTATE.C,
// between the corresponding state handlers.

#include "SAVEGAME.H"

// Attack lookups follow RIVALAI's twenty speed percentages at 0x004659b0.
// ApplyBikeKnockback @ 0x00409ad0 reads four damage scales at 0x00465a00;
// CheckPunchHit @ 0x004092e0 reads five level thresholds at 0x00465a10.
// Their indexed operands are 0x00409b0a and 0x00409367. Keep BIKEMOVE's
// dispatch table before RIVALAI, without moving any of the three code owners.
// GLOBAL: ROADRASH 0x00465a00
int g_anAttackDamageScale[4] = {0x100, 0x140, 0x180, 0x40};

// GLOBAL: ROADRASH 0x00465a10
int g_anAttackChanceByLevel[LEVEL_COUNT] = {4, 8, 25, 64, 256};
