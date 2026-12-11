#if defined(_WIN64)
#include "../compat/entity_template_native.h"
#endif
#include "../compat/ps1_controls_bridge.h"
#include "../compat/native_120hz_bridge.h"
#include "../compat/taunt_bridge.h"
#include "RACERFLOW.H"
#include "RACERLIFE.H"
#include "RACERMOUNT.H"
#include "RACERCONTACT.H"
#include "RACERVIS.H"
#include "BIKEIMPACT.H"
#include "AISTEER.H"
#include "ANIMCHAN.H"
#include "GAMEEVENT.H"

#include "RACEINPUT.H"
extern BYTE g_bDemoMode;                         // demo race, CHARMENU.C
extern int g_nGameRaceState;                      // 0x004c5d7c, common/TEXVIEWCOMMON.C
char __fastcall IsAttackAnimPlaying(struct Racer *pBike);                            // 0x00409510
struct Entity *__fastcall FindCombatTarget(struct Racer *pBike);                              // 0x00409400
void __fastcall StartRiderAttack(struct Racer *pBike, struct Entity *pTarget, BYTE bBackhand); // 0x004095d0
void __fastcall ProcessCombatInteraction(struct Racer *pBike);                       // 0x004096f0
char __fastcall SetRacerAnimation(AnimChannel *pChannel, signed char bSequence); // 0x0040ac70
char __fastcall SetRacerNextAnimation(AnimChannel *pChannel, signed char bSequence); // 0x0040aca0
void __fastcall ApplyRacerJoystickThrottle(struct Racer *pBike);                     // 0x0040ad10
void __fastcall ApplyRacerSteering(struct Racer *pBike, int nDirection, int nLean);  // 0x0040ad30
void __fastcall HandlePlayerRacerInput(struct Rider *pRider);                        // 0x00434660

// Bits of g_dwInputMask, one per Configure Input action, built once per frame by PollInput.
enum {
    INPUT_THROTTLE = 0x001, INPUT_BRAKE = 0x002, INPUT_TURN_LEFT = 0x004, INPUT_LEAN_LEFT = 0x008,
    INPUT_NITRO = 0x010, INPUT_SWING = 0x020, INPUT_KICK = 0x040, INPUT_BACKHAND = 0x080,
    INPUT_DISMOUNT = 0x100, INPUT_TURN_RIGHT = 0x200, INPUT_LEAN_RIGHT = 0x400
};

// RACERS.C owns the four adjacent native initialization templates.
#if defined(_WIN64)
extern EntityTemplate g_adwAiBikeTemplate[1];
extern EntityTemplate g_adwAiRiderTemplate[1];
extern EntityTemplate g_adwHumanBikeTemplate[1];
extern EntityTemplate g_adwHumanRiderTemplate[1];
#else
extern DWORD g_adwAiBikeTemplate[26];
extern DWORD g_adwAiRiderTemplate[26];
extern DWORD g_adwHumanBikeTemplate[26];
extern DWORD g_adwHumanRiderTemplate[26];
#endif

// HandlePlayerRacerInput @ 0x00434660 -- __fastcall(ECX = rider); the human rider's update slot.
// Outside a running race, or in a demo race, it is the computer rider's state machine. A finished
// bike below speed 300 ends the race, and so does a finished rider off the bike.
// FUNCTION: ROADRASH 0x00434660
void __fastcall HandlePlayerRacerInput(struct Rider *pRider)
{
    AnimChannel *pChannel = (AnimChannel *)&pRider->dwAnimCans;
    struct Racer *pBike = pRider->pBike;
    struct RiderStats *pStats;
    int nLean;

    if (rr95_native120_legacy_tick() && pBike->nMountState != BIKE_THROWN) {
        pStats = pBike->pRider->pStats;
        if (pStats->nHealthCap > pStats->nHealth) {
            pStats->nHealth += pBike->nElapsed;
            if (pStats->nHealthCap < pStats->nHealth)
                pStats->nHealth = pStats->nHealthCap;
        }
    }
    if (g_bDemoMode || g_nGameRaceState != 1) {
        if (rr95_native120_legacy_tick()) rr95_native120_state_machine(pRider);
        if ((pBike->bFlags & RACER_FLOW_FINISHED) && pBike->nSpeed < 300)
            EndRaceWithOutcome(0x7f, 0xb4);
        return;
    }
    if (pBike->nMountState != BIKE_MOUNTED) {
        if (pRider->bFlags & RACER_FLOW_FINISHED) {
            MarkRacerFinished(pRider);
            EndRaceWithOutcome(0x7f, 0xb4);
        }
        if (rr95_native120_legacy_tick()) rr95_native120_state_machine(pRider);
        return;
    }

    if (!IsAttackAnimPlaying(pBike) && (g_dwInputMask & (INPUT_SWING | INPUT_KICK | INPUT_BACKHAND))) {
        if (g_dwInputMask & INPUT_KICK) pRider->nAttack = 3;
        else pRider->nAttack = pRider->nWeapon;
        StartRiderAttack(pBike, FindCombatTarget(pBike),
                         (BYTE)((g_dwInputMask & INPUT_BACKHAND) != 0));
    }
    if (pChannel->bSeq == 10 || pChannel->bSeq == 11 || pChannel->bSeq == 12 || pChannel->bSeq == 13) {
        if (rr95_ps1_controls_repeat(g_dwInputMask)) {
            SetRiderAnimNext(pChannel, pChannel->bSeq);
            if (rr95_native120_legacy_tick()) switch (pRider->nAttack) {
            case 1:
                QueueAudioEvent(7, (DWORD *)&pRider->nZ, (DWORD *)&pRider->nSpeed);
                break;
            case 2:
                QueueAudioEvent(6, (DWORD *)&pRider->nZ, (DWORD *)&pRider->nSpeed);
                break;
            }
        } else {
            SetRiderAnimNext(pChannel, -1);
        }
    } else if (rr95_ps1_controls_backhand(g_dwInputMask)
               && (pChannel->bSeq == 0x12 || pChannel->bSeq == 0x13
                   || pChannel->bSeq == 0x18 || pChannel->bSeq == 0x19)) {
        StartRiderAttack(pBike, FindCombatTarget(pBike), 1);
    }
    if (IsAttackAnimPlaying(pBike)) ProcessCombatInteraction(pBike);

    rr95_taunt_player(pBike, g_dwInputMask); if ((g_dwInputMask & INPUT_DISMOUNT) && pBike->nMountState == BIKE_MOUNTED
        && pBike->nSpeed < 1000) {
        ThrowRiderFromBike(pBike, 0, 0, IMPACT_FALL);
        SetRacerAnimation(pChannel, RIDER_ANIM_WALK);
        SetRacerNextAnimation(pChannel, RIDER_ANIM_WALK);
        pBike->nMountState = BIKE_FALLEN;
        pBike->nLane -= 0x2328;
    }

    if (pBike->bFlags & RACER_FLOW_FINISHED) {
        if (pBike->nSpeed < 300) EndRaceWithOutcome(0x7f, 0xb4);
        DeactivateNitroBoost(pBike);
        ApplyRacerDriveInput(pBike, DRIVE_BRAKE);
    } else if (!rr95_ps1_controls_drive(pBike)) {
        if ((g_dwInputMask & INPUT_NITRO) && (g_dwInputMask & INPUT_THROTTLE)) ActivateNitroBoost(pBike);
        if (g_dwInputMask & INPUT_THROTTLE) {
            if (g_bJoystickEnabled) ApplyRacerJoystickThrottle(pBike);
            else ApplyRacerDriveInput(pBike, DRIVE_THROTTLE);
        } else {
            DeactivateNitroBoost(pBike);
        }
        if (g_dwInputMask & INPUT_BRAKE) ApplyRacerDriveInput(pBike, DRIVE_BRAKE);
        else if (!(g_dwInputMask & INPUT_THROTTLE)) ApplyRacerDriveInput(pBike, DRIVE_COAST);
    }

    if (g_dwInputMask & INPUT_LEAN_RIGHT) nLean = 1;
    else nLean = (int)(g_dwInputMask << 28) >> 31; // -1 while INPUT_LEAN_LEFT is held
    if (g_dwInputMask & INPUT_TURN_LEFT) ApplyRacerSteering(pBike, STEER_LEFT, nLean);
    else if (g_dwInputMask & INPUT_TURN_RIGHT) ApplyRacerSteering(pBike, STEER_RIGHT, nLean);
    else ApplyRacerSteering(pBike, STEER_NONE, nLean);
    if (rr95_native120_legacy_tick()) UpdateRiderPoseAnimation(pBike);
}
