#include "midi_native.h"

#include <stdbool.h>
#include <stdio.h>
#include <windows.h>
#include <mmsystem.h>

typedef MMRESULT (WINAPI *OpenFn)(LPHMIDIOUT, UINT, DWORD_PTR, DWORD_PTR, DWORD);
typedef MMRESULT (WINAPI *ShortFn)(HMIDIOUT, DWORD);
typedef MMRESULT (WINAPI *CloseFn)(HMIDIOUT);

static OpenFn open_out;
static char null_device;
static ShortFn short_out;
static CloseFn close_out;

static INIT_ONCE entries_once = INIT_ONCE_STATIC_INIT;

static BOOL CALLBACK resolve(PINIT_ONCE once, PVOID parameter, PVOID *context)
{
    (void)once; (void)parameter; (void)context;
    HMODULE winmm = GetModuleHandleA("winmm.dll");
    if (!winmm) {
        winmm = LoadLibraryExA("winmm.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    }
    if (!winmm) {
        return false;
    }
    open_out = (OpenFn)(void *)GetProcAddress(winmm, "midiOutOpen");
    short_out = (ShortFn)(void *)GetProcAddress(winmm, "midiOutShortMsg");
    close_out = (CloseFn)(void *)GetProcAddress(winmm, "midiOutClose");
    return open_out && short_out && close_out;
}

bool shim_midi_native_discarding(void)
{
    char value[8];
    DWORD length = GetEnvironmentVariableA("RR95_MIDI_NULL", value, sizeof value);
    return length && length < sizeof value && value[0] != '0';
}

void *shim_midi_native_open(char *error, size_t error_size)
{
    if (shim_midi_native_discarding()) return &null_device;
    if (!InitOnceExecuteOnce(&entries_once, resolve, NULL, NULL)) {
        snprintf(error, error_size, "winmm.dll has no MIDI output entry points");
        return NULL;
    }
    HMIDIOUT out = NULL;
    MMRESULT result = open_out(&out, MIDI_MAPPER, 0, 0, CALLBACK_NULL);
    if (result != MMSYSERR_NOERROR) {
        snprintf(error, error_size, "midiOutOpen(MIDI_MAPPER) failed with %u", result);
        return NULL;
    }
    return out;
}

void shim_midi_native_send(void *device, uint32_t message)
{
    if (device == &null_device) return;
    short_out((HMIDIOUT)device, message);
}

void shim_midi_native_close(void *device)
{
    if (device == &null_device) return;
    close_out((HMIDIOUT)device);
}
