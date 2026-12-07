#include "hq_effects.h"
#include "../common/byte_order.h"
#include "../compat/hq_effects_bridge.h"
#include "../audio/mixer.h"
#include "../settings/feature_flags.h"
#include <windows.h>
#include "SOUND.H"
#include <stdio.h>
#include <string.h>

/* Only names used by LoadAudioSamples count toward pack availability. */
static const char *const names[] = {
    "ENGRAT", "ENGSPORT", "ENGSUPER", "ENGNITRO", "ENGTUNNE", "ENGOTHER", "ENGCAR11",
    "M_YEAH", "F_YEAH", "CHAINIMP", "CLUBIMPA", "BOUNCE", "CRASHHAR", "CRASHMED", "CRASHLIT",
    "GRUNTM1_", "GRUNTM2_", "GRUNTM3_", "GRUNTF1_", "GRUNTF2_", "GRUNTF3_", "KICK_MW4",
    "PUNCHHEA", "SWISHCHA", "SWISHGEN", "SKIDONNR", "SKIDOFFR", "FOOTSTEP", "RIDERSLI",
    "BMWLONG", "SIREN", "SIRENFST", "SK1_EATT", "BKM1_HEY", "BSW3_HEY", "FG2_EEK", "FG1_WATC",
    "BKM4_PTY", "SK1_DUDE", "TOUR_BAC", "DM_USOB", "BSM1_TAK", "BKW3_STP", "CM3_ARRG", "BKW1_DON",
    "HF_HELP", "DM_HOLYS", "OL_AAA", "AF1_EEK", "BKM1_HUH", "AM1_DOOO", "BSW1_NO", "CW_BACK",
    "BSW1_HUH", "BKM4_WAI", "JF_NO", "FCYC_WAT", "TOUR_AAA", "BKM2_HLD", "BKM4_RUM", "FM_SLOWD",
    "BSM1_WAT", "BSM3_WHA", "BSM2_WOA", "BSW2_AAA", "JM_AIIE", "BKW2_BIT", "CM1_HEYM", "OL_MAKE"
};
enum { MAX_WAVE_BYTES = 16 * 1024 * 1024 };
static RRSettings *store;
static char directory[MAX_PATH];
static bool enabled, available;

DWORD __fastcall InitializeSoundBuffer(SoundEffect *track);
void shim_log(const char *format, ...);


/* Probe chunk headers without allocating a payload or trusting declared lengths. */
static bool wave_info(FILE *file, WAVEFORMATEX *format, DWORD *offset, DWORD *bytes)
{
    BYTE header[16];
    if (fseek(file, 0, SEEK_END)) return false;
    long length = ftell(file);
    if (length < 44 || length > MAX_WAVE_BYTES || fseek(file, 0, SEEK_SET) ||
        fread(header, 1, 12, file) != 12 || memcmp(header, "RIFF", 4) || memcmp(header + 8, "WAVE", 4))
        return false;
    DWORD size = rr_le32(header + 4);
    if (size < 36 || size > (DWORD)length - 8) return false;
    DWORD end = size + 8;
    bool have_format = false, have_data = false;
    memset(format, 0, sizeof *format);
    for (DWORD at = 12; at < end;) {
        if (end - at < 8 || fseek(file, (long)at, SEEK_SET) || fread(header, 1, 8, file) != 8) return false;
        DWORD chunk = rr_le32(header + 4), body = at + 8;
        if (chunk > end - body || (chunk & 1) > end - body - chunk) return false;
        if (!memcmp(header, "fmt ", 4)) {
            if (have_format || chunk < 16 || fread(header, 1, 16, file) != 16) return false;
            format->wFormatTag = (WORD)rr_le16(header);
            format->nChannels = (WORD)rr_le16(header + 2);
            format->nSamplesPerSec = rr_le32(header + 4);
            format->nAvgBytesPerSec = rr_le32(header + 8);
            format->nBlockAlign = (WORD)rr_le16(header + 12);
            format->wBitsPerSample = (WORD)rr_le16(header + 14);
            RRSoundFormat pcm = {format->nSamplesPerSec, format->nChannels, format->wBitsPerSample};
            if (format->wFormatTag != WAVE_FORMAT_PCM || !rr_audio_format_valid(&pcm) ||
                format->nBlockAlign != pcm.channels * pcm.bits / 8 ||
                format->nAvgBytesPerSec != pcm.rate * format->nBlockAlign) return false;
            have_format = true;
        } else if (!memcmp(header, "data", 4)) {
            if (have_data || !chunk) return false;
            *offset = body; *bytes = chunk;
            have_data = true;
        }
        at = body + chunk + (chunk & 1);
    }
    return have_format && have_data && *bytes % format->nBlockAlign == 0;
}

static bool path_for(unsigned index, char *path, size_t capacity)
{
    if (!*directory || index >= sizeof names / sizeof *names) return false;
    int n = snprintf(path, capacity, "%s/%s.WAV", directory, names[index]);
    return n >= 0 && n < (int)capacity;
}

static FILE *open_wave(const char *path, WAVEFORMATEX *format, DWORD *offset, DWORD *bytes)
{
    FILE *file = fopen(path, "rb");
    if (file && !wave_info(file, format, offset, bytes)) { fclose(file); file = NULL; }
    return file;
}

void rr95_hq_effects_scan(void)
{
    available = false;
    for (unsigned i = 0; i < sizeof names / sizeof *names; ++i) {
        char path[MAX_PATH];
        WAVEFORMATEX format;
        DWORD offset, bytes;
        if (!path_for(i, path, sizeof path)) break;
        FILE *file = open_wave(path, &format, &offset, &bytes);
        if (file) { fclose(file); available = true; break; }
    }
}

bool rr95_hq_effects_startup(RRSettings *settings, const char *exe_folder)
{
    rr95_hq_effects_shutdown();
    int n = exe_folder ? snprintf(directory, sizeof directory, "%s/rr95data/AUDIO/EFFECTS", exe_folder) : -1;
    if (!settings || n < 0 || n >= (int)sizeof directory) { *directory = 0; return false; }
    rr95_hq_effects_scan();
    if (!rr_feature_flag_load_default(settings, "RR95HQEffects", available, &enabled)) return false;
    store = settings;
    shim_log("HQ effects: %s, pack %s in %s", enabled ? "on" : "off", available ? "available" : "missing", directory);
    return true;
}

void rr95_hq_effects_shutdown(void)
{
    store = NULL; enabled = available = false; *directory = 0;
}
bool rr95_hq_effects_available(void) { return available; }
bool rr95_hq_effects_enabled(void) { return enabled; }
bool rr95_hq_effects_select(bool choice)
{
    if (choice) { rr95_hq_effects_scan(); if (!available) return false; }
    if (!rr_feature_flag_save(store, "RR95HQEffects", choice)) return false;
    enabled = choice;
    shim_log("sound effects: %s, applies on the next race", choice ? "High Quality" : "Original");
    return true;
}

SoundEffect *__fastcall rr95_hq_effects_load(const char *original)
{
    if (!enabled || !original) return NULL;
    const char *name = original;
    for (const char *p = original; *p; ++p) if (*p == '/' || *p == '\\') name = p + 1;
    char path[MAX_PATH];
    unsigned index;
    for (index = 0; index < sizeof names / sizeof *names; ++index) {
        size_t length = strlen(names[index]);
        if (!_strnicmp(name, names[index], length) && !_stricmp(name + length, ".wav")) break;
    }
    if (!path_for(index, path, sizeof path)) return NULL;
    WAVEFORMATEX format, source;
    DWORD offset = 0, bytes = 0, source_offset = 0, source_bytes = 0;
    FILE *file = open_wave(path, &format, &offset, &bytes);
    if (!file) {
        if (GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES)
            shim_log("HQ effects: invalid %s, using the original", name);
        return NULL;
    }
    FILE *retail = open_wave(original, &source, &source_offset, &source_bytes);
    if (!retail) { fclose(file); return NULL; }
    fclose(retail);
    SoundEffect *track = GlobalAlloc(GMEM_FIXED | GMEM_ZEROINIT, sizeof *track);
    if (track) {
        track->pWaveFormat = GlobalAlloc(GMEM_FIXED, sizeof format);
        track->pSampleData = GlobalAlloc(GMEM_FIXED, bytes);
        track->dwSampleBytes = bytes;
        if (track->pWaveFormat && track->pSampleData) {
            *track->pWaveFormat = format;
            if (!fseek(file, (long)offset, SEEK_SET) && fread(track->pSampleData, 1, bytes, file) == bytes &&
                !InitializeSoundBuffer(track) && track->pSoundBuffer) {
                /* Retail leaves this slot unused. Keep pitch metadata with the owned track. */
                track->dwUnused18 = source.nSamplesPerSec;
                GlobalFree(track->pSampleData); track->pSampleData = NULL;
                fclose(file);
                shim_log("HQ effects: %s, %lu Hz %u-bit %u channel", name, format.nSamplesPerSec,
                         format.wBitsPerSample, format.nChannels);
                return track;
            }
        }
        ReleaseSoundBuffer(track);
        if (track->pWaveFormat) GlobalFree(track->pWaveFormat);
        if (track->pSampleData) GlobalFree(track->pSampleData);
        GlobalFree(track);
    }
    fclose(file);
    shim_log("HQ effects: could not load %s, using the original", name);
    return NULL;
}

int rr95_hq_effects_frequency(const SoundEffect *track, int frequency)
{
    if (!track || !track->dwUnused18 || !track->pWaveFormat) return frequency;
    int64_t adjusted = (int64_t)frequency * track->pWaveFormat->nSamplesPerSec / track->dwUnused18;
    return adjusted < RR_FREQUENCY_MIN ? (int)RR_FREQUENCY_MIN :
           adjusted > RR_FREQUENCY_MAX ? (int)RR_FREQUENCY_MAX : (int)adjusted;
}
