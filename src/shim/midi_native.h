#ifndef RR95_SHIM_MIDI_NATIVE_H
#define RR95_SHIM_MIDI_NATIVE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
 * Short messages go to the Windows MIDI mapper. The entry points are resolved
 * at run time, so the game's own midiOut import slots, which the shim owns,
 * are never used for this. RR95_MIDI_NULL=1 opens a device that discards everything,
 * for unattended tests that must stay silent.
 */
bool shim_midi_native_discarding(void);
void *shim_midi_native_open(char *error, size_t error_size);
void shim_midi_native_send(void *device, uint32_t message);
void shim_midi_native_close(void *device);

#endif
