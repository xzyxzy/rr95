#include "fast_midi_changes.h"
#include "../settings/feature_flags.h"
#include "../shim/midi_native.h"
#include "../shim/shim.h"

static bool enabled;
/* Only a CD transport operation on the owning thread may lend or claim this output. */
static _Thread_local bool claiming;
static _Thread_local void *outgoing, *parked;

typedef struct { void *device; char error[128]; } OpenResult;
static _Thread_local OpenResult warm;
static _Thread_local HANDLE opening;

bool rr95_fast_midi_startup(RRSettings *settings)
{
    return rr_feature_flag_load_default(settings, "RR95FastMidiChanges", true, &enabled);
}

static DWORD WINAPI open_mapper(void *arg)
{
    OpenResult *result = arg;
    result->device = shim_midi_native_open(result->error, sizeof result->error);
    return 0;
}

RRMidiReadiness rr95_fast_midi_prepare(void)
{
    if (!enabled || parked) return RR_MIDI_READY;
    if (!opening) {
        opening = CreateThread(NULL, 0, open_mapper, &warm, 0, NULL);
        if (!opening) {
            shim_log("cd player: cannot start MIDI output worker (%lu)", GetLastError());
            return RR_MIDI_UNAVAILABLE;
        }
    }
    if (WaitForSingleObject(opening, 0) != WAIT_OBJECT_0) return RR_MIDI_OPENING;
    CloseHandle(opening);
    opening = NULL;
    parked = warm.device;
    warm.device = NULL;
    if (!parked) shim_log("cd player: %s", warm.error);
    return parked ? RR_MIDI_READY : RR_MIDI_UNAVAILABLE;
}

void rr95_fast_midi_begin(void *stream)
{
    claiming = enabled;
    outgoing = enabled ? stream : NULL;
}

bool rr95_fast_midi_park(void *stream, void *device)
{
    if (!outgoing || stream != outgoing || parked) return false;
    outgoing = NULL;
    parked = device;
    return true;
}

void *rr95_fast_midi_take(void *stream)
{
    if (!claiming || !parked) return NULL;
    void *device = parked;
    parked = NULL;
    outgoing = stream;
    /* A new song must not inherit the previous bank, patch, pan, effects or bend.
     * The new sequencer applies its own channel volumes before the first note. */
    static const uint32_t defaults[] = {
        0x0079b0, /* Reset all controllers. */
        0x0000b0, 0x0020b0, 0x0000c0, /* Bank MSB/LSB and program zero. */
        0x4000e0, 0x400ab0,           /* Center pitch bend and pan. */
        0x285bb0, 0x005db0            /* GM reverb and chorus levels. */
    };
    for (unsigned ch = 0; ch < 16; ++ch)
        for (unsigned i = 0; i < sizeof defaults / sizeof *defaults; ++i)
            shim_midi_native_send(device, defaults[i] | ch);
    return device;
}

void rr95_fast_midi_end(void)
{
    outgoing = NULL;
    claiming = false;
}

void rr95_fast_midi_release(void)
{
    rr95_fast_midi_end();
    /* Only race teardown and shutdown may wait for an unfinished native open. */
    if (opening) {
        WaitForSingleObject(opening, INFINITE);
        CloseHandle(opening);
        opening = NULL;
        if (warm.device) shim_midi_native_close(warm.device);
        warm.device = NULL;
    }
    if (parked) shim_midi_native_close(parked);
    parked = NULL;
}
