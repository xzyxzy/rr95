#include "background_audio.h"

#include <stdatomic.h>
#include <string.h>

static bool enabled, focused = true;
static atomic_bool muted;
void shim_midi_refresh_volumes(void);

static void update(void)
{
    bool value = !focused && !enabled;
    if (atomic_exchange(&muted, value) != value) shim_midi_refresh_volumes();
}

void rr95_background_audio_startup(void)
{
    enabled = false;
    focused = true;
    update();
}

bool rr95_background_audio_muted(void) { return atomic_load(&muted); }

void rr95_background_audio_allow(bool value)
{
    enabled = value;
    update();
}

void rr95_background_audio_focus(bool value)
{
    focused = value;
    update();
}

void rr95_background_audio_mix(float *stereo, uint32_t frames)
{
    if (rr95_background_audio_muted()) memset(stereo, 0, (size_t)frames * 2 * sizeof *stereo);
}
