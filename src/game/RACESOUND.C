#include "../compat/ps1_engines_bridge.h"
#include "../compat/siren_3do_bridge.h"
#include "../compat/sound_mix_bridge.h"
#include "../compat/rev_at_start_bridge.h"
#include "../compat/upstream_declarations.h"
// Race audio service, playback and event queue; initialized state is at the end of the file.
#include "STREAMCTL.H"
#include "CAMERAFRAME.H"
#include "GAMEEVENT.H"
#include "RENDERREC.H"
#include "MIDIASSET.H"
#include "SOUNDLOAD.H"
#include "MIXERUI.H"
#include "SAVEGAME.H"

#define SFX_ENGINE 0
#define SFX_ENGINE_NITRO 1
#define SFX_ENGINE_TUNNEL 2
#define SFX_YEAH_MALE 7
#define SFX_YEAH_FEMALE 8
#define SFX_CHAIN_IMPACT 9
#define SFX_CLUB_IMPACT 10
#define SFX_BOUNCE 11
#define SFX_CRASH_HARD 12
#define SFX_CRASH_MEDIUM 13
#define SFX_CRASH_LIGHT 14
#define SFX_GRUNT 15
#define SFX_KICK 21
#define SFX_PUNCH 22
#define SFX_SWISH_CHAIN 23
#define SFX_SWISH 24
#define SFX_SKID_ON_ROAD 25
#define SFX_SKID_OFF_ROAD 26
#define SFX_FOOTSTEP 27
#define SFX_RIDER_SLIDE 28
#define SFX_HORN 29
#define SFX_SIREN 30
#define SFX_SIREN_FAST 31
#define SFX_VOICE_ID_BIAS 68

// g_adwRaceMixLevels: a volume and a mute flag for each of the race's mixer rows.
#define RACE_MIX_ENGINE_VOLUME 0
#define RACE_MIX_ENGINE_MUTED 1
#define RACE_MIX_EFFECTS_VOLUME 2
#define RACE_MIX_EFFECTS_MUTED 3
#define RACE_MIX_OPPONENT_VOLUME 6
#define RACE_MIX_OPPONENT_MUTED 7
#define RACE_MIX_SIREN_VOLUME 8
#define RACE_MIX_SIREN_MUTED 9
// g_aMixerRows' rows, and a row's level and mute byte (MIXERUI.H's MixerRow) as dword indexes.
#define MIXER_ROW_MASTER 0
#define MIXER_ROW_ENGINE 2
#define MIXER_ROW_EFFECTS 3
#define MIXER_ROW_OPPONENT 5
#define MIXER_ROW_SIREN 6
#define MIXER_LEVEL 4
#define MIXER_MUTED 5

typedef HRESULT (WINAPI *StreamStopFn)(IUnknown *);
typedef HRESULT (WINAPI *StreamPlayFn)(IUnknown *, DWORD, DWORD, DWORD);

// Declared in this order: otherwise CalculateAudioVolumes moves.
extern int g_bRaceSfxReady;
extern DWORD g_adwRaceMixLevels[10];
extern DWORD g_aMixerRows[7][6];
extern struct Racer *g_pPlayerRacer, *g_pCopRacer;
extern DWORD g_dwFinishYellSounded;
extern signed char g_abSurfaceZoneDrag[4];
extern DWORD g_dwPlayerVoiceOffset;
// TILEBUILD.H's ring size; RENDERREC.H comes in further down.
#define TILE_RING_COUNT 128
extern struct RingSegment *g_pSegmentTable[TILE_RING_COUNT];

void __fastcall UpdateEngineRpm(struct Racer *pRacer);
void UpdatePlayerAudioEvents(void);
void ProcessAudioStreams(void);
void ProcessAudioEvents(void);

// Initialized definitions are at the end of this file; keep this declaration order.
extern BYTE g_bNitroEngineLoop;
extern BYTE g_bPlayerInTunnel;
extern int g_bRiderSlideLooping;
extern int g_nLastPlayerMountState;

// ServiceRaceAudio @ 0x00434980 -- __cdecl; the per-frame race audio service.
// With effects live it drives the engine and opponent streams, the player's audio
// events unless effects are muted, and the event queue; otherwise it only keeps
// the player's engine RPM moving.
// FUNCTION: ROADRASH 0x00434980
void ServiceRaceAudio(void)
{
    rr95_ps1_engines_gate(!(BYTE)g_aMixerRows[MIXER_ROW_MASTER][MIXER_MUTED] && g_bRaceSfxReady); rr95_siren_3do_gate(!(BYTE)g_aMixerRows[MIXER_ROW_MASTER][MIXER_MUTED] && g_bRaceSfxReady); if (!(BYTE)g_aMixerRows[MIXER_ROW_MASTER][MIXER_MUTED] && g_bRaceSfxReady) {
        ProcessAudioStreams();
        if (!g_adwRaceMixLevels[RACE_MIX_EFFECTS_MUTED]) UpdatePlayerAudioEvents();
        ProcessAudioEvents();
    } else {
        UpdateEngineRpm(g_pPlayerRacer);
    }
}

// UpdateEngineRpm @ 0x004349c0 -- __fastcall(ECX = racer); engine RPM in nRpm.
// An unchanged nonzero nSpeed leaves it alone. With nRise above 100 and some speed the
// engine revs by 0x1000 up to 0xffff; otherwise the gear record in aanGear sets a target
// the RPM chases by at most 0x2000 per call, and a dismounted racer above idle falls by
// 0x1000. The engine level nEngineLevel is reset to 0x9ffe.
// FUNCTION: ROADRASH 0x004349c0
void __fastcall UpdateEngineRpm(struct Racer *pRacer)
{
    int nSpeed = pRacer->nSpeed;
    int nTarget;
    int *pRpm;
    int nRpm;

    if (rr95_rev_at_start_engine(pRacer)) return; if (pRacer->nRpmSpeed == nSpeed && nSpeed) return;
    if (pRacer->nRise > 100 && nSpeed) {
        pRpm = (int *)&pRacer->nRpm;
        nTarget = *pRpm + 0x1000;
        if (nTarget > 0xffff) nTarget = 0xffff;
    } else {
        pRacer->nRpmSpeed = nSpeed;
        nTarget = pRacer->aanGear[pRacer->nGear][0] * nSpeed / 256 + 0x2000;
        pRpm = (int *)&pRacer->nRpm;
        nRpm = *pRpm;
        if (pRacer->nMountState && nRpm > 0x2000) nTarget = nRpm - 0x1000;
        else if (nTarget > nRpm + 0x2000) nTarget = nRpm + 0x2000;
        else if (nTarget < nRpm - 0x2000) nTarget = nRpm - 0x2000;
    }
    pRacer->nEngineLevel = 0x9ffe;
    *pRpm = rr95_rev_at_start_carry(pRacer, nTarget);
}

void __fastcall LogSkidEvent(struct Racer *pRacer);

// UpdatePlayerAudioEvents @ 0x00434a80 -- __cdecl; the player's per-frame effect choices.
// Raises the skid event, selects the tunnel engine while the player's pStepToTile is a
// tunnel (type 3), and by dismount state (nMountState) raises the rider slide or footstep
// event from pRider, stopping the slide loop whenever it is not wanted. The state is
// kept in g_nLastPlayerMountState.
// FUNCTION: ROADRASH 0x00434a80
void UpdatePlayerAudioEvents(void)
{
    struct Rider *pRider;
    IUnknown *pBuffer;

    LogSkidEvent(g_pPlayerRacer);
#if defined(_WIN64)
    g_bPlayerInTunnel = g_pPlayerRacer->pStepToTile && ((const struct RoadTile *)g_pPlayerRacer->pStepToTile)->bShape == 3;
#else
    g_bPlayerInTunnel = *(BYTE *)(g_pPlayerRacer->pStepToTile + 0x3c) == 3;
#endif
    switch (g_pPlayerRacer->nMountState) {
    case 0:
    case 3:
        if (g_bRiderSlideLooping) {
            pBuffer = g_SoundEffectTable.apTracks[SFX_RIDER_SLIDE]->pSoundBuffer;
            ((StreamStopFn *)pBuffer->lpVtbl)[18](pBuffer);
            g_bRiderSlideLooping = 0;
            g_SoundEffectTable.apTracks[SFX_RIDER_SLIDE]->dwLooping = 0;
        }
        break;
    case 1:
        pRider = g_pPlayerRacer->pRider;
        if (pRider->nSpeed > 800 && pRider->nRise < 400) {
            QueueAudioEvent(0x10, (DWORD *)&pRider->nZ, (DWORD *)&pRider->nSpeed);
        } else if (g_bRiderSlideLooping) {
            pBuffer = g_SoundEffectTable.apTracks[SFX_RIDER_SLIDE]->pSoundBuffer;
            ((StreamStopFn *)pBuffer->lpVtbl)[18](pBuffer);
            g_bRiderSlideLooping = 0;
            g_SoundEffectTable.apTracks[SFX_RIDER_SLIDE]->dwLooping = 0;
        }
        break;
    case 2:
        if (g_bRiderSlideLooping) {
            pBuffer = g_SoundEffectTable.apTracks[SFX_RIDER_SLIDE]->pSoundBuffer;
            ((StreamStopFn *)pBuffer->lpVtbl)[18](pBuffer);
            g_bRiderSlideLooping = 0;
            g_SoundEffectTable.apTracks[SFX_RIDER_SLIDE]->dwLooping = 0;
        }
        pRider = g_pPlayerRacer->pRider;
        if (pRider->nSpeed > 5) QueueAudioEvent(0xc, (DWORD *)&pRider->nZ, (DWORD *)&pRider->nSpeed);
        break;
    }
    g_nLastPlayerMountState = g_pPlayerRacer->nMountState;
}

// LogSkidEvent @ 0x00434bd0 -- __fastcall(ECX = racer); queues the skid event.
// Only a racer in road contact (nGroundContact), moving forward,
// mounted and sliding past 0x32 (bSkid) makes it: event 0xd while nSurfaceDrag is at
// most the class 1 drag, 0x11 above it.
// FUNCTION: ROADRASH 0x00434bd0
void __fastcall LogSkidEvent(struct Racer *pRacer)
{
    DWORD *pPos;

    if (pRacer->nGroundContact && pRacer->nVelForward > 0 && pRacer->bSkid > 0x32 &&
        !pRacer->nMountState) {
        pPos = (DWORD *)&pRacer->nZ;
        if (pRacer->nSurfaceDrag <= g_abSurfaceZoneDrag[1])
            QueueAudioEvent(0xd, pPos, (DWORD *)&pRacer->nSpeed);
        else QueueAudioEvent(0x11, pPos, (DWORD *)&pRacer->nSpeed);
    }
}

void __fastcall FindClosestAudioRacer(struct Entity **ppNearest, struct Entity **ppSecond);

// ProcessAudioStreams @ 0x00434c40 -- __cdecl; the engine streams for one frame.
// The player's engine plays unless its mixer row is muted. Unless the opponent row is
// muted, the two nearest bikes or cars get channel pairs 3/4 and 5/6, and a pair with
// nobody near is silenced.
// FUNCTION: ROADRASH 0x00434c40
void ProcessAudioStreams(void)
{
    struct Entity *pNearest;
    struct Entity *pSecond;

    if (rr95_ps1_engines_service()) return; if (!g_adwRaceMixLevels[RACE_MIX_ENGINE_MUTED]) ApplyEngineAudio(g_pPlayerRacer);
    else UpdateEngineRpm(g_pPlayerRacer);
    if (!g_adwRaceMixLevels[RACE_MIX_OPPONENT_MUTED]) {
        FindClosestAudioRacer(&pNearest, &pSecond);
        if (pNearest) {
            RouteAudioStream(pNearest, 3);
        } else {
            StopAudioStream(g_SoundEffectTable.apTracks[3]);
            StopAudioStream(g_SoundEffectTable.apTracks[4]);
        }
        if (pSecond) {
            RouteAudioStream(pSecond, 5);
        } else {
            StopAudioStream(g_SoundEffectTable.apTracks[5]);
            StopAudioStream(g_SoundEffectTable.apTracks[6]);
        }
    }
}

void __fastcall CalculateRacerAudio(struct Entity *pRacer);

// ApplyEngineAudio @ 0x00434ce0 -- __fastcall(ECX = racer); the player's engine loop.
// Pitch is the Doppler ratio nDopplerScale times nRpm / 512; level is nEngineLevel times
// the distance volume nAudioVolume / 0xef10 times the engine mixer row. Exactly one of
// the engine, nitro and tunnel loops plays, centered; the other two stop.
// FUNCTION: ROADRASH 0x00434ce0
void __fastcall ApplyEngineAudio(struct Racer *pRacer)
{
    int nVolume;
    int nFrequency;

    CalculateRacerAudio((struct Entity *)pRacer);
    UpdateEngineRpm(pRacer);
    nVolume = pRacer->nAudioVolume * pRacer->nEngineLevel / 0xef10 * g_adwRaceMixLevels[RACE_MIX_ENGINE_VOLUME];
    nFrequency = pRacer->nDopplerScale * pRacer->nRpm / 512;
    if (g_bNitroEngineLoop) {
        ControlAudioStream(g_SoundEffectTable.apTracks[SFX_ENGINE_NITRO], nFrequency, nVolume, 0);
        StopAudioStream(g_SoundEffectTable.apTracks[SFX_ENGINE]);
        StopAudioStream(g_SoundEffectTable.apTracks[SFX_ENGINE_TUNNEL]);
    } else if (g_bPlayerInTunnel) {
        ControlAudioStream(g_SoundEffectTable.apTracks[SFX_ENGINE_TUNNEL], nFrequency, nVolume, 0);
        StopAudioStream(g_SoundEffectTable.apTracks[SFX_ENGINE_NITRO]);
        StopAudioStream(g_SoundEffectTable.apTracks[SFX_ENGINE]);
    } else {
        ControlAudioStream(g_SoundEffectTable.apTracks[SFX_ENGINE], nFrequency, nVolume, 0);
        StopAudioStream(g_SoundEffectTable.apTracks[SFX_ENGINE_NITRO]);
        StopAudioStream(g_SoundEffectTable.apTracks[SFX_ENGINE_TUNNEL]);
    }
}

int __fastcall ComputeVectorAngle(int nX, int nY); // 0x0044f5a0
int __fastcall GetMeanBranchGap(struct Entity *pEntity);
void __fastcall ControlEngineStream(struct Racer *pRacer, int nChannel);

// CalculateRacerAudio @ 0x00434db0 -- __fastcall(ECX = racer); positional audio.
// Within 0x1e00 of the camera it writes the 8.8 Doppler ratio to nDopplerScale, the
// squared distance volume to nAudioVolume, the pan to nAudioPan and the behind-camera
// flag to bAudioBehind; out of range, or with no track segment, it writes 0x100 and silence.
// FUNCTION: ROADRASH 0x00434db0
void __fastcall CalculateRacerAudio(struct Entity *pRacer)
{
    int nDist;
    int nDz;
    int nDx;
    int nAbsDx;
    int nVolume;
    int nRelative;
    int nDoppler;
    int nAngle;

    if (!pRacer || pRacer->pTile) {
        nDz = pRacer->nZ - g_nCameraZ;
        nDist = nDz;
        if (nDist < 0) nDist = -nDist;
        if (nDist < 0x1e00) {
            nDx = pRacer->nLane / 256 - g_nCameraX;
#if defined(_WIN64)
            if (!(((const struct RoadTile *)pRacer->pTile)->bLaneFlags &
                  ((const struct RoadTile *)g_pPlayerRacer->pTile)->bLaneFlags & 3))
#else
            if (!(*(BYTE *)(pRacer->pTile + 0x36) &
                  *(BYTE *)(g_pPlayerRacer->pTile + 0x36) & 3))
#endif
                nDx += GetMeanBranchGap(pRacer);
            nAbsDx = nDx;
            if (nDx < 0) nAbsDx = -nAbsDx;
            nDist = nDist - (nDist < nAbsDx ? nDist : nAbsDx) / 2 + nAbsDx;
            if (nDist < 0x1e00) {
                nVolume = (0x1e00 - nDist) * 8 / 256;
                if (nDz < 0) {
                    nRelative = pRacer->nVelForward - g_nCameraSpeed;
                    pRacer->bAudioBehind = 1;
                } else {
                    nRelative = g_nCameraSpeed - pRacer->nVelForward;
                    pRacer->bAudioBehind = 0;
                }
                nDoppler = 0x13b0000 / (0x13b00 - nRelative);
                if (nDz < 0x300) nAngle = ComputeVectorAngle(pRacer->nZ - g_nCameraZ, nDx);
                else nAngle = (DWORD)pRacer->nViewAngle >> 24;
                if (nAngle > 0xc0) nAngle -= 0x100;
                else if (nAngle > 0x40) nAngle = 0x80 - nAngle;
                pRacer->nDopplerScale = nDoppler;
                pRacer->nAudioVolume = nVolume * nVolume / 256;
                pRacer->nAudioPan = nAngle * 98;
                return;
            }
        }
    }
    pRacer->nDopplerScale = 0x100;
    pRacer->nAudioVolume = 0;
}

// GetMeanBranchGap @ 0x00434f40 -- __fastcall(ECX = entity); EAX = lateral bias.
// Interpolates nBranchGap of the entity's segment and of the camera's segment by
// their positions within each, and returns the mean; 0x7fffffff with no entity or no tile.
// FUNCTION: ROADRASH 0x00434f40
int __fastcall GetMeanBranchGap(struct Entity *pEntity)
{
    struct RingSegment *pSegment;
    struct RingSegment *pCamera;
    int nEntity;
    int nCamera;

    if (pEntity && pEntity->pTile) {
        pCamera = g_pSegmentTable[TILE_RING_INDEX(g_nCameraZ)];
#if defined(_WIN64)
        pSegment = ((const struct RoadTile *)pEntity->pTile)->pSegment;
#else
        pSegment = *(struct RingSegment **)(pEntity->pTile + 0x28);
#endif
        nEntity = pSegment->nBranchGap;
        nEntity += (pSegment->pNext->nBranchGap - nEntity) * (pEntity->nZ & 0xff) / 256;
        nCamera = pCamera->nBranchGap;
        nCamera += (pCamera->pNext->nBranchGap - nCamera) * (g_nCameraZ & 0xff) / 256;
        return (nEntity + nCamera) / 2;
    }
    return 0x7fffffff;
}

// RouteAudioStream @ 0x00434fd0 -- __fastcall(ECX = racer, EDX = channel); one opponent.
// An audible bike (dwKind == 4) drives its engine on the channel and silences channel + 1;
// a car (0x10) silences the channel and drives channel + 1.
// FUNCTION: ROADRASH 0x00434fd0
void __fastcall RouteAudioStream(struct Entity *pRacer, int nChannel)
{
    CalculateRacerAudio(pRacer);
    if (pRacer->nAudioVolume) {
        if (pRacer->dwKind == 4) {
            UpdateEngineRpm((struct Racer *)pRacer);
            ControlEngineStream((struct Racer *)pRacer, nChannel);
            StopAudioStream(g_SoundEffectTable.apTracks[nChannel + 1]);
        } else if (pRacer->dwKind == 0x10) {
            StopAudioStream(g_SoundEffectTable.apTracks[nChannel]);
            ControlCarEngineStream(pRacer, nChannel);
        }
    }
}

// ControlEngineStream @ 0x00435030 -- __fastcall(ECX = racer, EDX = channel); an opponent
// bike's engine, with the player's pitch formula, the opponent mixer row and its own pan.
// FUNCTION: ROADRASH 0x00435030
void __fastcall ControlEngineStream(struct Racer *pRacer, int nChannel)
{
    int nVolume;
    int nFrequency;

    nVolume = pRacer->nAudioVolume * pRacer->nEngineLevel / 0xef10 * g_adwRaceMixLevels[RACE_MIX_OPPONENT_VOLUME];
    nFrequency = pRacer->nDopplerScale * pRacer->nRpm / 512;
    ControlAudioStream(g_SoundEffectTable.apTracks[nChannel], nFrequency, nVolume, pRacer->nAudioPan);
}

// ControlCarEngineStream @ 0x00435090 -- __fastcall(ECX = racer, EDX = channel); drives
// a car's engine loop (Engcar11) on channel + 1: 0x3b times the base frequency,
// a fixed 0x4fff level scaled by distance.
// FUNCTION: ROADRASH 0x00435090
void __fastcall ControlCarEngineStream(struct Entity *pRacer, int nChannel)
{
    int nVolume;
    int nFrequency;

    nVolume = pRacer->nAudioVolume * 0x4fff / 0x6400 * g_adwRaceMixLevels[RACE_MIX_OPPONENT_VOLUME];
    nFrequency = pRacer->nDopplerScale * 0x3b;
    ControlAudioStream(g_SoundEffectTable.apTracks[nChannel + 1], nFrequency, nVolume, pRacer->nAudioPan);
}

// FindClosestAudioRacer @ 0x004350e0 -- __fastcall(ECX = nearest out, EDX = second out).
// Walks the entity list out from the player both ways at once and keeps the two bikes
// or cars nearest the camera within 0x1e00. Each direction stops one link short of its
// end; a backward entity farther than both also ends the forward walk.
// FUNCTION: ROADRASH 0x004350e0
void __fastcall FindClosestAudioRacer(struct Entity **ppNearest, struct Entity **ppSecond)
{
    struct Entity *pForward;
    struct Entity *pBackward;
    int nBest = rr95_ps1_engines_range();
    int nSecond = rr95_ps1_engines_range();
    int bForwardDone = 0;
    int bBackwardDone = 0;
    int nDist;

    *ppNearest = 0;
    *ppSecond = 0;
    pForward = (struct Entity *)g_pPlayerRacer->pNext;
    pBackward = (struct Entity *)g_pPlayerRacer->pPrev;
    while (!bForwardDone || !bBackwardDone) {
        if (pForward->pNext && !bForwardDone) {
            nDist = pForward->nZ - g_nCameraZ;
            if (nDist < 0) nDist = -nDist;
            if (pForward->dwKind == 4 || pForward->dwKind == 0x10) {
                if (nBest > nDist) {
                    nSecond = nBest;
                    *ppSecond = *ppNearest;
                    nBest = nDist;
                    *ppNearest = pForward;
                } else if (nSecond > nDist) {
                    nSecond = nDist;
                    *ppSecond = pForward;
                } else {
                    bForwardDone = 1;
                }
            }
            pForward = (struct Entity *)pForward->pNext;
        } else {
            bForwardDone = 1;
        }
        if (pBackward->pPrev && !bBackwardDone) {
            nDist = pBackward->nZ - g_nCameraZ;
            if (nDist < 0) nDist = -nDist;
            if (pBackward->dwKind == 4 || pBackward->dwKind == 0x10) {
                if (nBest > nDist) {
                    nSecond = nBest;
                    *ppSecond = *ppNearest;
                    nBest = nDist;
                    *ppNearest = pBackward;
                } else if (nSecond > nDist) {
                    nSecond = nDist;
                    *ppSecond = pBackward;
                } else {
                    bForwardDone = 1;
                }
            }
            pBackward = (struct Entity *)pBackward->pPrev;
        } else {
            bBackwardDone = 1;
        }
    }
}

extern int g_bSirenActive;
extern int g_bSirenFast;
extern int g_nSirenPhaseFrames;
extern int g_bSirenPhaseEnding;
extern int g_nRiderSlideVolume;

int GetRandomInt(void); // 0x00441750
void __fastcall ProcessRiderSlideLoop(struct AudioEvent *pEvent);
void __fastcall ProcessCopSiren(struct AudioEvent *pEvent);
void __fastcall PlayOffRoadSkidSound(struct AudioEvent *pEvent);

// ProcessAudioEvents @ 0x004351f0 -- __cdecl; plays the player's victory shout once
// (bFlags bit 0x10), then drains the event queue. The cop siren event is handled even
// with effects muted; all other events are dropped while muted. One-shots take a
// random pitch and level.
// FUNCTION: ROADRASH 0x004351f0
void ProcessAudioEvents(void)
{
    struct AudioEvent *pEvent;
    int nFrequency;
    int nVolume;
    int nPan;

    if ((g_pPlayerRacer->bFlags & 0x10) && !g_dwFinishYellSounded) {
        if (!g_adwRaceMixLevels[RACE_MIX_EFFECTS_MUTED])
            PlayAudioStream(g_SoundEffectTable.apTracks[g_dwPlayerVoiceOffset ? SFX_YEAH_FEMALE : SFX_YEAH_MALE],
                            g_adwRaceMixLevels[RACE_MIX_EFFECTS_VOLUME] * 204, 0, 0x2b11, 0);
        g_dwFinishYellSounded = 1;
    }
    while ((pEvent = DequeueAudioEvent()) != 0) {
        if (pEvent->nType == AUDIO_EVENT_COP_SIREN) {
            ProcessCopSiren(pEvent);
        } else if (!g_adwRaceMixLevels[RACE_MIX_EFFECTS_MUTED] || pEvent->nType == 22) {
            switch (pEvent->nType) {
            case 0:
                PlayAudioStream(g_SoundEffectTable.apTracks[SFX_CRASH_LIGHT],
                                (int)((DWORD)GetRandomInt() % 0x1001 + 0x3fff) / 100 * g_adwRaceMixLevels[RACE_MIX_EFFECTS_VOLUME], 0,
                                (DWORD)GetRandomInt() % 0xbb9 + 0x214d, 0);
                break;
            case 1:
                PlayAudioStream(g_SoundEffectTable.apTracks[SFX_CRASH_MEDIUM],
                                (int)((DWORD)GetRandomInt() % 0x1001 + 0x3fff) / 100 * g_adwRaceMixLevels[RACE_MIX_EFFECTS_VOLUME], 0,
                                (DWORD)GetRandomInt() % 0xbb9 + 0x214d, 0);
                break;
            case 2:
                PlayAudioStream(g_SoundEffectTable.apTracks[SFX_CRASH_HARD],
                                (int)((DWORD)GetRandomInt() % 0x1001 + 0x3fff) / 100 * g_adwRaceMixLevels[RACE_MIX_EFFECTS_VOLUME], 0,
                                (DWORD)GetRandomInt() % 0xbb9 + 0x214d, 0);
                break;
            case 3:
                PlayAudioStream(g_SoundEffectTable.apTracks[SFX_GRUNT + g_dwPlayerVoiceOffset],
                                (int)((DWORD)GetRandomInt() % 0x1001 + 0x3fff) / 100 * g_adwRaceMixLevels[RACE_MIX_EFFECTS_VOLUME], 0,
                                (DWORD)GetRandomInt() % 0xbb9 + 0x214d, 0);
                break;
            case 4:
                PlayAudioStream(g_SoundEffectTable.apTracks[SFX_GRUNT + 1 + g_dwPlayerVoiceOffset],
                                (int)((DWORD)GetRandomInt() % 0x1001 + 0x3fff) / 100 * g_adwRaceMixLevels[RACE_MIX_EFFECTS_VOLUME], 0,
                                (DWORD)GetRandomInt() % 0xbb9 + 0x214d, 0);
                break;
            case 5:
                PlayAudioStream(g_SoundEffectTable.apTracks[SFX_GRUNT + 2 + g_dwPlayerVoiceOffset],
                                (int)((DWORD)GetRandomInt() % 0x1001 + 0x3fff) / 100 * g_adwRaceMixLevels[RACE_MIX_EFFECTS_VOLUME], 0,
                                (DWORD)GetRandomInt() % 0xbb9 + 0x214d, 0);
                break;
            case 6:
                if (!g_dwFinishYellSounded)
                    PlayAudioStream(g_SoundEffectTable.apTracks[SFX_SWISH_CHAIN],
                                    (int)((DWORD)GetRandomInt() % 0x1001 + 0x3fff) / 100 * g_adwRaceMixLevels[RACE_MIX_EFFECTS_VOLUME], 0,
                                    (DWORD)GetRandomInt() % 0xbb9 + 0x214d, 0);
                break;
            case 7:
                if (!g_dwFinishYellSounded)
                    PlayAudioStream(g_SoundEffectTable.apTracks[SFX_SWISH],
                                    (int)((DWORD)GetRandomInt() % 0x1001 + 0x3fff) / 100 * g_adwRaceMixLevels[RACE_MIX_EFFECTS_VOLUME], 0,
                                    (DWORD)GetRandomInt() % 0xbb9 + 0x214d, 0);
                break;
            case 8:
                PlayAudioStream(g_SoundEffectTable.apTracks[SFX_CHAIN_IMPACT],
                                (int)((DWORD)GetRandomInt() % 0x1001 + 0x3fff) / 100 * g_adwRaceMixLevels[RACE_MIX_EFFECTS_VOLUME], 0,
                                (DWORD)GetRandomInt() % 0xbb9 + 0x214d, 0);
                break;
            case 9:
                PlayAudioStream(g_SoundEffectTable.apTracks[SFX_CLUB_IMPACT],
                                (int)((DWORD)GetRandomInt() % 0x1001 + 0x3fff) / 100 * g_adwRaceMixLevels[RACE_MIX_EFFECTS_VOLUME], 0,
                                (DWORD)GetRandomInt() % 0xbb9 + 0x214d, 0);
                break;
            case 10:
                PlayAudioStream(g_SoundEffectTable.apTracks[SFX_KICK],
                                (int)((DWORD)GetRandomInt() % 0x1001 + 0x3fff) / 100 * g_adwRaceMixLevels[RACE_MIX_EFFECTS_VOLUME], 0,
                                (DWORD)GetRandomInt() % 0xbb9 + 0x214d, 0);
                break;
            case 11:
                PlayAudioStream(g_SoundEffectTable.apTracks[SFX_PUNCH],
                                (int)((DWORD)GetRandomInt() % 0x1001 + 0x3fff) / 100 * g_adwRaceMixLevels[RACE_MIX_EFFECTS_VOLUME], 0,
                                (DWORD)GetRandomInt() % 0xbb9 + 0x214d, 0);
                break;
            case 12:
                PlayAudioStream(g_SoundEffectTable.apTracks[SFX_FOOTSTEP],
                                (int)((DWORD)GetRandomInt() % 0x4b1 + 0x4bc8) / 100 * g_adwRaceMixLevels[RACE_MIX_EFFECTS_VOLUME], 0, 0x2b11, 0);
                break;
            case 13:
                PlayAudioStream(g_SoundEffectTable.apTracks[SFX_SKID_ON_ROAD], g_adwRaceMixLevels[RACE_MIX_EFFECTS_VOLUME] * 150, 0,
                                (DWORD)GetRandomInt() % 0xbb9 + 0x214d, 0);
                break;
            case 14:
                g_bNitroEngineLoop = 1;
                break;
            case 16:
                ProcessRiderSlideLoop(pEvent);
                break;
            case 17:
                PlayOffRoadSkidSound(pEvent);
                break;
            case 18:
                // Retail divides by 0xffffe557 here.
                PlayAudioStream(g_SoundEffectTable.apTracks[SFX_HORN],
                                (int)((DWORD)GetRandomInt() % 0xffffe557 + 0x3554) / 100 * g_adwRaceMixLevels[RACE_MIX_EFFECTS_VOLUME], 0,
                                (DWORD)GetRandomInt() % 0xbb9 + 0x214d, 0);
                break;
            case 20:
                PlayAudioStream(g_SoundEffectTable.apTracks[SFX_BOUNCE], g_adwRaceMixLevels[RACE_MIX_EFFECTS_VOLUME] * 150, 0,
                                (DWORD)GetRandomInt() % 0xbb9 + 0x214d, 0);
                break;
            case 21:
                g_bNitroEngineLoop = 0;
                break;
            case 22:
                CalculateAudioProperties(0, pEvent, &nFrequency, &nVolume, &nPan);
                if (rr95_pedestrian_stream_volume()) PlayAudioStream(g_SoundEffectTable.apTracks[pEvent->nZ - SFX_VOICE_ID_BIAS], rr95_pedestrian_stream_volume(), 0,
                                0x2b11, 0);
                break;
            }
        }
    }
}

// CalculateAudioProperties @ 0x00435840 -- __fastcall(ECX = racer or null, EDX = event),
// stack = frequency, volume, pan outputs, RET 0xc. The event's position (+0x04 lateral,
// +0x0c track) and speed (+0x18) get CalculateRacerAudio's treatment. Out of range, or
// with a racer that has no segment, it writes 0x8000 and silence and leaves the pan.
// FUNCTION: ROADRASH 0x00435840
void __fastcall CalculateAudioProperties(struct Racer *pRacer, struct AudioEvent *pEvent, int *pFrequency, int *pVolume, int *pPan)
{
    int nDist;
    int nDz;
    int nDx;
    int nAbsDx;
    int nVolume;
    int nRelative;
    int nDoppler;
    int nAngle;

    nDz = pEvent->nZ - g_nCameraZ;
    nDist = nDz;
    if (nDist < 0) nDist = -nDist;
    if (nDist < 0x1e00) {
        nDx = pEvent->nLane / 256 - g_nCameraX;
        if (pRacer) {
            if (!pRacer->pTile) goto silent;
#if defined(_WIN64)
            if (!(((const struct RoadTile *)g_pPlayerRacer->pTile)->bLaneFlags &
                  ((const struct RoadTile *)pRacer->pTile)->bLaneFlags & 3))
#else
            if (!(*(BYTE *)(g_pPlayerRacer->pTile + 0x36) &
                  *(BYTE *)(pRacer->pTile + 0x36) & 3))
#endif
                nDx += GetMeanBranchGap((struct Entity *)pRacer);
        }
        nAbsDx = nDx;
        if (nDx < 0) nAbsDx = -nAbsDx;
        nDist = nDist - (nDist < nAbsDx ? nDist : nAbsDx) / 2 + nAbsDx;
        if (nDist < 0x1e00) {
            nVolume = (0x1e00 - nDist) * 8 / 256;
            if (nDz < 0) nRelative = pEvent->nSpeed - g_nCameraSpeed;
            else nRelative = g_nCameraSpeed - pEvent->nSpeed;
            nDoppler = 0x13b0000 / (0x13b00 - nRelative);
            nAngle = ComputeVectorAngle(pEvent->nZ - g_nCameraZ, nDx);
            if (nAngle > 0xc0) nAngle -= 0x100;
            else if (nAngle > 0x40) nAngle = 0x80 - nAngle;
            *pFrequency = nDoppler * 0x8000 / 256;
            *pVolume = nVolume * nVolume * 0x4fff / 0x10000;
            *pPan = nAngle * 98;
            return;
        }
    }
silent:
    *pFrequency = 0x8000;
    *pVolume = 0;
}

// ProcessRiderSlideLoop @ 0x004359b0 -- __fastcall(ECX = event); the dismounted rider
// sliding along the road. Starts the loop above speed 5 at a 13000 ramp, then raises
// the ramp by 30 per frame up to 0x4fff; stops the loop when the rider slows.
// FUNCTION: ROADRASH 0x004359b0
void __fastcall ProcessRiderSlideLoop(struct AudioEvent *pEvent)
{
    int nFrequency;
    int nVolume;
    int nPan;
    int nPitch;
    BYTE bMoving;
    IUnknown *pBuffer;

    CalculateAudioProperties(0, pEvent, &nFrequency, &nVolume, &nPan);
    bMoving = pEvent->nSpeed > 5;
    nPitch = pEvent->nSpeed + 4000;
    if (bMoving && !g_bRiderSlideLooping) {
        g_nRiderSlideVolume = 13000;
        PlayAudioStream(g_SoundEffectTable.apTracks[SFX_RIDER_SLIDE], g_adwRaceMixLevels[RACE_MIX_EFFECTS_VOLUME] * 130, nPan, nPitch, 1);
        g_bRiderSlideLooping = 1;
    } else if (!bMoving && g_bRiderSlideLooping) {
        pBuffer = g_SoundEffectTable.apTracks[SFX_RIDER_SLIDE]->pSoundBuffer;
        ((StreamStopFn *)pBuffer->lpVtbl)[18](pBuffer);
        g_bRiderSlideLooping = 0;
        g_SoundEffectTable.apTracks[SFX_RIDER_SLIDE]->dwLooping = 0;
    } else if (bMoving) {
        g_nRiderSlideVolume += 30;
        if (nPitch < 4000) {
            pBuffer = g_SoundEffectTable.apTracks[SFX_RIDER_SLIDE]->pSoundBuffer;
            ((StreamStopFn *)pBuffer->lpVtbl)[18](pBuffer);
            g_bRiderSlideLooping = 0;
            g_SoundEffectTable.apTracks[SFX_RIDER_SLIDE]->dwLooping = 0;
        } else {
            if (g_nRiderSlideVolume > 0x4fff) g_nRiderSlideVolume = 0x4fff;
            ControlAudioStream(g_SoundEffectTable.apTracks[SFX_RIDER_SLIDE], nPitch, g_nRiderSlideVolume / 100 * g_adwRaceMixLevels[RACE_MIX_EFFECTS_VOLUME],
                               nPan);
        }
    }
}

// ProcessCopSiren @ 0x00435ae0 -- __fastcall(ECX = event); the police siren, placed on
// the cop bike. Alternates the slow siren for about 600 frames and the fast one for
// about 120: at each change it first replays the running loop once so it ends at its
// boundary, then starts the other loop once the first has stopped. Silence stops both.
// FUNCTION: ROADRASH 0x00435ae0
void __fastcall ProcessCopSiren(struct AudioEvent *pEvent)
{
    int nVolume;
    int nPan;
    int nFrequency;
    IUnknown *pBuffer;

    if (rr95_siren_3do_service(pEvent)) return; if (!g_adwRaceMixLevels[RACE_MIX_SIREN_MUTED]) {
        CalculateAudioProperties(g_pCopRacer, pEvent, &nFrequency, &nVolume, &nPan);
        nVolume = g_adwRaceMixLevels[RACE_MIX_SIREN_VOLUME] * nVolume / 100;
        if (nVolume > 0x4000) nVolume = 0x4000;
        if (!nVolume) {
            StopAudioStream(g_SoundEffectTable.apTracks[SFX_SIREN]);
            g_bSirenActive = 0;
            StopAudioStream(g_SoundEffectTable.apTracks[SFX_SIREN_FAST]);
            g_bSirenFast = 0;
        } else if (!g_bSirenActive) {
            StopAudioStream(g_SoundEffectTable.apTracks[SFX_SIREN_FAST]);
            PlayAudioStream(g_SoundEffectTable.apTracks[SFX_SIREN], nVolume, nPan, 0x2b11, 1);
            g_bSirenFast = 0;
            g_nSirenPhaseFrames = 0;
            g_bSirenActive = 1;
            g_bSirenPhaseEnding = 0;
        } else if (!g_bSirenFast) {
            if (g_nSirenPhaseFrames++ > 600) {
                if (!g_bSirenPhaseEnding) {
                    g_bSirenPhaseEnding = 1;
                    pBuffer = g_SoundEffectTable.apTracks[SFX_SIREN]->pSoundBuffer;
                    ((StreamPlayFn *)pBuffer->lpVtbl)[12](pBuffer, 0, 0, 0);
                } else if (!CheckAudioStreamStatus(g_SoundEffectTable.apTracks[SFX_SIREN])) {
                    StopAudioStream(g_SoundEffectTable.apTracks[SFX_SIREN]);
                    PlayAudioStream(g_SoundEffectTable.apTracks[SFX_SIREN_FAST], nVolume, nPan, 0x2b11, 1);
                    g_nSirenPhaseFrames = 0;
                    g_bSirenPhaseEnding = 0;
                    g_bSirenFast = 1;
                }
            } else {
                ControlAudioStream(g_SoundEffectTable.apTracks[SFX_SIREN], 0x2b11, nVolume, nPan);
            }
        } else if (g_nSirenPhaseFrames++ > 120) {
            if (!g_bSirenPhaseEnding) {
                g_bSirenPhaseEnding = 1;
                pBuffer = g_SoundEffectTable.apTracks[SFX_SIREN_FAST]->pSoundBuffer;
                ((StreamPlayFn *)pBuffer->lpVtbl)[12](pBuffer, 0, 0, 0);
            } else if (!CheckAudioStreamStatus(g_SoundEffectTable.apTracks[SFX_SIREN_FAST])) {
                StopAudioStream(g_SoundEffectTable.apTracks[SFX_SIREN_FAST]);
                PlayAudioStream(g_SoundEffectTable.apTracks[SFX_SIREN], nVolume, nPan, 0x2b11, 1);
                g_bSirenFast = 0;
                g_nSirenPhaseFrames = 0;
                g_bSirenPhaseEnding = 0;
            }
        } else {
            CheckAudioStreamStatus(g_SoundEffectTable.apTracks[SFX_SIREN_FAST]);
            ControlAudioStream(g_SoundEffectTable.apTracks[SFX_SIREN_FAST], 0x2b11, nVolume, nPan);
        }
    }
}

// PlayOffRoadSkidSound @ 0x00435d30 -- __fastcall(ECX = event); plays the off-road
// skid: a one-shot at a random pitch with its level capped at 0x4fff.
// FUNCTION: ROADRASH 0x00435d30
void __fastcall PlayOffRoadSkidSound(struct AudioEvent *pEvent)
{
    int nFrequency;
    int nVolume;
    int nPan;

    CalculateAudioProperties(0, pEvent, &nFrequency, &nVolume, &nPan);
    if (nVolume > 0x4fff) nVolume = 0x4fff;
    PlayAudioStream(g_SoundEffectTable.apTracks[SFX_SKID_OFF_ROAD], nVolume / 100 * g_adwRaceMixLevels[RACE_MIX_EFFECTS_VOLUME], nPan,
                    (DWORD)GetRandomInt() % 0x191 + 0x2a49, 0);
}

// RACESELECT.H's alias, declared here rather than included: with the header,
// CalculateAudioVolumes changes its code.
extern BYTE g_abLocalPlayer[SAVE_STATE_BYTES];
extern char g_abRaceSelection[2];
#define g_bCurrentCourseIndex g_abRaceSelection[1]
extern HWND g_dwMainWindow;
void CalculateAudioVolumes(void);
int LoadAudioSamples(void);
void __fastcall ShutdownAudioOutput(int nReleaseStreams);
char *__fastcall BuildAssetPath(const char *pszDirectory, const char *pszName, const char *pszExtension);

// InitializeRaceAudio @ 0x00435da0 -- __cdecl; race effects and MIDI startup.
// No device returns before draining queued events. Muting skips both initializers
// but still drains events. Only primary-buffer setup failure calls shutdown; an
// effect-file failure disables effects without that shutdown. The MIDI helper's
// successful-muted return is subsequently overwritten to a loaded flag of one.
// FUNCTION: ROADRASH 0x00435da0
void InitializeRaceAudio(void)
{
    int nResult;

    if (!g_pDirectSound) {
        g_bRaceSfxReady = 0;
        return;
    }
    g_dwFinishYellSounded = 0;
    CalculateAudioVolumes();
    if (g_abLocalPlayer[PLAYER_CHARACTER] == 3 || g_abLocalPlayer[PLAYER_CHARACTER] == 5 || g_abLocalPlayer[PLAYER_CHARACTER] == 6) g_dwPlayerVoiceOffset = 3;
    else g_dwPlayerVoiceOffset = 0;
    if (!(BYTE)g_aMixerRows[MIXER_ROW_MASTER][MIXER_MUTED]) {
        if (!InitializeAudioPlayback(g_dwMainWindow)) {
            if (!LoadAudioSamples()) {
                g_bRaceSfxReady = 1;
                g_nCameraSpeed = 0;
            } else g_bRaceSfxReady = 0;
        } else {
            ShutdownAudioOutput(0);
            g_bRaceSfxReady = 0;
        }
        nResult = HandleMusicPlayback(g_dwMainWindow, (signed char)g_bCurrentCourseIndex);
        g_SoundEffectTable.bMidiLoaded = 1;
        if (nResult) g_SoundEffectTable.bMidiLoaded = 0;
    }
    while (DequeueAudioEvent()) {}
}

// LoadAudioSamples @ 0x00435e60 -- __cdecl; load all 69 race effects, retaining every failure.
// A missing path leaves that old table slot intact; a failed load publishes null.
// Slot zero selects one of fifteen bike engines, while the remaining 68 names are fixed.
// FUNCTION: ROADRASH 0x00435e60
int LoadAudioSamples(void)
{
    int nFailed = 0, nSlot;
    char *pszPath;
    char *apszEngine[15] = {
        "EngRat", "EngRat", "EngRat", "EngRat", "EngRat",
        "EngSport", "EngSport", "EngSport", "EngSport", "EngSport",
        "EngSuper", "EngSuper", "EngSuper", "EngSuper", "EngSuper"
    };
    char *apszEffect[SOUND_EFFECT_SLOTS - 1] = {
        "EngNitro", "EngTunne", "EngOther", "Engcar11", "EngOther", "Engcar11",
        "M_YEAH", "F_YEAH", "CHAINIMP", "CLUBIMPA", "BOUNCE", "CRASHHAR", "CRASHMED", "CRASHLIT",
        "GRUNTM1_", "GRUNTM2_", "GRUNTM3_", "GRUNTF1_", "GRUNTF2_", "GRUNTF3_",
        "KICK_MW4", "PUNCHHEA", "SWISHCHA", "SWISHGEN", "SKIDONNR", "SKIDOFFR", "FOOTSTEP", "RIDERSLI",
        "BMWLONG", "SIREN", "SIRENFST", "SK1_EATT", "BKM1_HEY", "BSW3_HEY", "FG2_EEK", "FG1_WATC",
        "BKM4_PTY", "SK1_DUDE", "TOUR_BAC", "DM_USOB", "BSM1_TAK", "BKW3_STP", "CM3_ARRG", "BKW1_DON",
        "HF_HELP", "DM_HOLYS", "OL_AAA", "AF1_EEK", "BKM1_HUH", "AM1_DOOO", "BSW1_NO", "CW_BACK",
        "BSW1_HUH", "BKM4_WAI", "JF_NO", "FCYC_WAT", "TOUR_AAA", "BKM2_HLD", "BKM4_RUM", "FM_SLOWD",
        "BSM1_WAT", "BSM3_WHA", "BSM2_WOA", "BSW2_AAA", "JM_AIIE", "BKW2_BIT", "CM1_HEYM", "OL_MAKE"
    };

    if ((pszPath = BuildAssetPath("Audio/Effects/", apszEngine[g_abLocalPlayer[PLAYER_BIKE]], ".Wav")) != 0) {
        g_SoundEffectTable.apTracks[0] = LoadSoundEffect(pszPath);
        if (!g_SoundEffectTable.apTracks[0]) nFailed = 1;
    } else nFailed = 1;
    for (nSlot = 1; nSlot < SOUND_EFFECT_SLOTS; ++nSlot) {
        pszPath = BuildAssetPath("Audio/Effects/", apszEffect[nSlot - 1], ".Wav");
        if (!pszPath) nFailed = 1;
        else {
            g_SoundEffectTable.apTracks[nSlot] = LoadSoundEffect(pszPath);
            if (!g_SoundEffectTable.apTracks[nSlot]) nFailed = 1;
        }
    }
    if (!nFailed) rr95_ps1_engines_begin(); if (!nFailed) rr95_siren_3do_begin(); return nFailed;
}

// ShutdownAudioOutput @ 0x004361f0 -- __fastcall(ECX = release stream records).
// The mute byte is part of the mixer table, not a separate global.
// FUNCTION: ROADRASH 0x004361f0
void __fastcall ShutdownAudioOutput(int nReleaseStreams)
{
    rr95_ps1_engines_stop(); rr95_siren_3do_stop(); if (g_pDirectSound && !(BYTE)g_aMixerRows[MIXER_ROW_MASTER][MIXER_MUTED]) {
        if (nReleaseStreams) { ReleaseSoundEffectStreams(); g_bRaceSfxReady = 0; }
        if (g_pRacePrimaryBuffer) {
            g_pRacePrimaryBuffer->lpVtbl->Release(g_pRacePrimaryBuffer);
            g_pRacePrimaryBuffer = 0;
        }
        if (g_pRacePrimaryFormat) {
            GlobalUnlock(GlobalHandle(g_pRacePrimaryFormat));
            GlobalFree(GlobalHandle(g_pRacePrimaryFormat));
            g_pRacePrimaryFormat = 0;
        }
        ShutdownMidiMusic();
    }
}

// PauseAudioStreams @ 0x00436260 -- __cdecl; visits all 69 owned sound tracks.
// Only tracks with dwLooping set are stopped, and dwPaused marks them for ResumeAudioStreams.
// The flag is set even when Stop fails, matching the original COM call sequence.
// FUNCTION: ROADRASH 0x00436260
void PauseAudioStreams(void)
{
    SoundEffect **ppTrack;
    IUnknown *pBuffer;

    rr95_ps1_engines_pause(true); rr95_siren_3do_pause(true); if (g_bRaceSfxReady) {
        ppTrack = g_SoundEffectTable.apTracks;
        do {
#if defined(_WIN64)
            if (*ppTrack && (*ppTrack)->dwLooping) {
#else
            if ((*ppTrack)->dwLooping) {
#endif
                pBuffer = (*ppTrack)->pSoundBuffer;
                ((StreamStopFn *)pBuffer->lpVtbl)[18](pBuffer);
                (*ppTrack)->dwPaused = 1;
            }
            ++ppTrack;
        } while (ppTrack < g_SoundEffectTable.apTracks + SOUND_EFFECT_SLOTS);
    }
}

// ResumeAudioStreams @ 0x004362a0 -- __cdecl; replays each paused track with its dwPlayFlags.
// The resume flag is cleared regardless of the Play result.
// FUNCTION: ROADRASH 0x004362a0
void ResumeAudioStreams(void)
{
    SoundEffect **ppTrack;
    SoundEffect *pTrack;

    rr95_ps1_engines_pause(false); rr95_siren_3do_pause(false); if (g_bRaceSfxReady) {
        ppTrack = g_SoundEffectTable.apTracks;
        do {
            pTrack = *ppTrack;
#if defined(_WIN64)
            if (pTrack && pTrack->dwPaused) {
#else
            if (pTrack->dwPaused) {
#endif
                ((StreamPlayFn *)pTrack->pSoundBuffer->lpVtbl)[12](pTrack->pSoundBuffer, 0, 0,
                                                                 pTrack->dwPlayFlags);
                (*ppTrack)->dwPaused = 0;
            }
            ++ppTrack;
        } while (ppTrack < g_SoundEffectTable.apTracks + SOUND_EFFECT_SLOTS);
    }
}

// CalculateAudioVolumes @ 0x004362e0 -- __cdecl; reproduce the fixed nonlinear level curve.
// Each mute byte is widened without boolean normalization; nonzero master/category
// mutes are ORed, while a zero level forces exactly one.
// FUNCTION: ROADRASH 0x004362e0
void CalculateAudioVolumes(void)
{
    DWORD dwLevel;
    DWORD adwCurve[101] = {
        0,0,0,0,0,0,0,0,0,0,0,4,7,11,14,17,20,23,25,27,
        30,32,34,36,38,39,41,43,44,46,47,49,50,51,53,54,55,56,57,59,
        60,61,62,63,64,65,66,67,68,69,69,70,71,72,73,74,74,75,76,77,
        77,78,79,79,80,81,81,82,83,83,84,85,85,86,86,87,88,88,89,89,
        90,90,91,91,92,92,93,93,94,94,95,95,96,96,97,97,98,98,99,99,100
    };

    dwLevel = g_aMixerRows[MIXER_ROW_EFFECTS][MIXER_LEVEL];
    g_adwRaceMixLevels[RACE_MIX_EFFECTS_VOLUME] = adwCurve[dwLevel * g_aMixerRows[MIXER_ROW_MASTER][MIXER_LEVEL] / 100];
    if (!g_aMixerRows[MIXER_ROW_MASTER][MIXER_LEVEL] || !g_aMixerRows[MIXER_ROW_EFFECTS][MIXER_LEVEL]) g_adwRaceMixLevels[RACE_MIX_EFFECTS_MUTED] = 1;
    else g_adwRaceMixLevels[RACE_MIX_EFFECTS_MUTED] = (BYTE)(*(BYTE *)&g_aMixerRows[MIXER_ROW_MASTER][MIXER_MUTED] | *(BYTE *)&g_aMixerRows[MIXER_ROW_EFFECTS][MIXER_MUTED]);
    dwLevel = g_aMixerRows[MIXER_ROW_ENGINE][MIXER_LEVEL];
    g_adwRaceMixLevels[RACE_MIX_ENGINE_VOLUME] = adwCurve[dwLevel * g_aMixerRows[MIXER_ROW_MASTER][MIXER_LEVEL] / 100];
    if (!g_aMixerRows[MIXER_ROW_MASTER][MIXER_LEVEL] || !g_aMixerRows[MIXER_ROW_ENGINE][MIXER_LEVEL]) g_adwRaceMixLevels[RACE_MIX_ENGINE_MUTED] = 1;
    else g_adwRaceMixLevels[RACE_MIX_ENGINE_MUTED] = (BYTE)(*(BYTE *)&g_aMixerRows[MIXER_ROW_MASTER][MIXER_MUTED] | *(BYTE *)&g_aMixerRows[MIXER_ROW_ENGINE][MIXER_MUTED]);
    dwLevel = g_aMixerRows[MIXER_ROW_MASTER][MIXER_LEVEL];
    g_adwRaceMixLevels[RACE_MIX_OPPONENT_VOLUME] = adwCurve[dwLevel * g_aMixerRows[MIXER_ROW_OPPONENT][MIXER_LEVEL] / 100];
    if (!g_aMixerRows[MIXER_ROW_MASTER][MIXER_LEVEL] || !g_aMixerRows[MIXER_ROW_OPPONENT][MIXER_LEVEL]) g_adwRaceMixLevels[RACE_MIX_OPPONENT_MUTED] = 1;
    else g_adwRaceMixLevels[RACE_MIX_OPPONENT_MUTED] = (BYTE)(*(BYTE *)&g_aMixerRows[MIXER_ROW_MASTER][MIXER_MUTED] | *(BYTE *)&g_aMixerRows[MIXER_ROW_OPPONENT][MIXER_MUTED]);
    dwLevel = g_aMixerRows[MIXER_ROW_MASTER][MIXER_LEVEL];
    g_adwRaceMixLevels[RACE_MIX_SIREN_VOLUME] = adwCurve[dwLevel * g_aMixerRows[MIXER_ROW_SIREN][MIXER_LEVEL] / 100];
    if (!g_aMixerRows[MIXER_ROW_MASTER][MIXER_LEVEL] || !g_aMixerRows[MIXER_ROW_SIREN][MIXER_LEVEL]) g_adwRaceMixLevels[RACE_MIX_SIREN_MUTED] = 1;
    else g_adwRaceMixLevels[RACE_MIX_SIREN_MUTED] = (BYTE)(*(BYTE *)&g_aMixerRows[MIXER_ROW_MASTER][MIXER_MUTED] | *(BYTE *)&g_aMixerRows[MIXER_ROW_SIREN][MIXER_MUTED]);
}

// Voice storage is communal.
extern DWORD g_dwPlayerVoiceOffset;

// DequeueAudioEvent @ 0x004367f0 -- __cdecl; returns a borrowed slot, not a copy or a cleared record.
// FUNCTION: ROADRASH 0x004367f0
struct AudioEvent *DequeueAudioEvent(void)
{
    struct AudioEvent *pEvent = 0;

    if (g_dwAudioQueueCount > 0) {
        pEvent = &g_adwAudioQueue[g_dwAudioQueueReadCursor];
        --g_dwAudioQueueCount;
        ++g_dwAudioQueueReadCursor;
        if (g_dwAudioQueueReadCursor >= AUDIO_EVENT_CAPACITY) g_dwAudioQueueReadCursor = 0;
    }
    return pEvent;
}

extern struct AudioEvent g_adwAudioQueue[AUDIO_EVENT_CAPACITY];

// QueueAudioEvent @ 0x00436830 -- __fastcall(ECX = type, EDX = position), velocity pointer on stack.
// The position takes pPosition[3], [1], [0] (a racer's nLane, nRise, nZ; a hazard voice cue's id sits in [0]),
// and the speed *pVelocity; a null pointer zeroes its fields.
// FUNCTION: ROADRASH 0x00436830
void __fastcall QueueAudioEvent(DWORD dwType, const DWORD *pPosition, const DWORD *pVelocity)
{
    int nIndex;

    if (g_dwAudioQueueCount < AUDIO_EVENT_CAPACITY) {
        nIndex = g_dwAudioQueueWriteCursor;
        g_adwAudioQueue[nIndex].nType = dwType;
        if (pPosition) {
            g_adwAudioQueue[nIndex].nLane = pPosition[3];
            g_adwAudioQueue[nIndex].nRise = pPosition[1];
            g_adwAudioQueue[nIndex].nZ = pPosition[0];
        } else {
            g_adwAudioQueue[nIndex].nLane = 0;
            g_adwAudioQueue[nIndex].nRise = 0;
            g_adwAudioQueue[nIndex].nZ = 0;
        }
        g_adwAudioQueue[nIndex].anUnused10[0] = 0;
        g_adwAudioQueue[nIndex].anUnused10[1] = 0;
        if (pVelocity) g_adwAudioQueue[nIndex].nSpeed = *pVelocity;
        else g_adwAudioQueue[nIndex].nSpeed = 0;
        ++g_dwAudioQueueCount;
        ++g_dwAudioQueueWriteCursor;
        if (g_dwAudioQueueWriteCursor >= AUDIO_EVENT_CAPACITY) g_dwAudioQueueWriteCursor = 0;
    }
}

// Initialized race-audio state precedes this file's sample literals in the native image.
// Retail's independent audio flags and queue counters, 0x0046d978..0x0046d9a8.
// UpdatePlayerAudioEvents @ 0x00434a80 writes the tunnel byte and mount-state dword;
// ProcessCopSiren @ 0x00435ae0 maintains four dwords, not byte flags.
// GLOBAL: ROADRASH 0x0046d978
BYTE g_bNitroEngineLoop = 0;
// GLOBAL: ROADRASH 0x0046d97c
BYTE g_bPlayerInTunnel = 0;
// GLOBAL: ROADRASH 0x0046d980
DWORD g_dwFinishYellSounded = 0;
// GLOBAL: ROADRASH 0x0046d984
int g_dwAudioQueueCount = 0;
// GLOBAL: ROADRASH 0x0046d988
int g_dwAudioQueueWriteCursor = 0;
// GLOBAL: ROADRASH 0x0046d98c
int g_dwAudioQueueReadCursor = 0;

// Unreferenced zero word between the queue cursors and the slide-loop flag.
// GLOBAL: ROADRASH 0x0046d990
int DAT_0046d990 = 0;

// GLOBAL: ROADRASH 0x0046d994
int g_bRiderSlideLooping = 0;
// GLOBAL: ROADRASH 0x0046d998
int g_bSirenActive = 0;
// GLOBAL: ROADRASH 0x0046d99c
int g_bSirenFast = 0;
// GLOBAL: ROADRASH 0x0046d9a0
int g_nSirenPhaseFrames = 0;
// GLOBAL: ROADRASH 0x0046d9a4
int g_bSirenPhaseEnding = 0;
// GLOBAL: ROADRASH 0x0046d9a8
int g_nLastPlayerMountState = 0;
