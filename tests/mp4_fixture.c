#define COBJMACROS
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <stdio.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <math.h>

/* A project-owned six-frame grayscale test clip with a stereo tone. No game data. */
#define RELEASE(p) do { if (p) { IUnknown_Release((IUnknown *)(p)); (p) = NULL; } } while (0)
#define DO(call) do { hr = (call); if (FAILED(hr)) { fprintf(stderr, "%s: 0x%08lx\n", #call, (unsigned long)hr); goto done; } } while (0)

static unsigned width = 64, height = 48;
static bool sidebars;

static HRESULT media_type(IMFMediaType **out, bool compressed, bool video)
{
    IMFMediaType *type = NULL;
    HRESULT hr = MFCreateMediaType(&type);
    if (SUCCEEDED(hr)) hr = IMFMediaType_SetGUID(type, &MF_MT_MAJOR_TYPE, video ? &MFMediaType_Video : &MFMediaType_Audio);
    if (SUCCEEDED(hr)) hr = IMFMediaType_SetGUID(type, &MF_MT_SUBTYPE,
        video ? (compressed ? &MFVideoFormat_H264 : &MFVideoFormat_NV12) : (compressed ? &MFAudioFormat_AAC : &MFAudioFormat_PCM));
    if (video) {
        if (SUCCEEDED(hr)) hr = IMFMediaType_SetUINT32(type, &MF_MT_AVG_BITRATE, 200000);
        if (SUCCEEDED(hr)) hr = IMFMediaType_SetUINT32(type, &MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
        if (SUCCEEDED(hr)) hr = IMFMediaType_SetUINT64(type, &MF_MT_FRAME_SIZE, (UINT64)width << 32 | height);
        if (SUCCEEDED(hr)) hr = IMFMediaType_SetUINT64(type, &MF_MT_FRAME_RATE, (UINT64)10 << 32 | 1);
        if (SUCCEEDED(hr)) hr = IMFMediaType_SetUINT64(type, &MF_MT_PIXEL_ASPECT_RATIO, (UINT64)1 << 32 | 1);
    } else {
        if (SUCCEEDED(hr)) hr = IMFMediaType_SetUINT32(type, &MF_MT_AUDIO_SAMPLES_PER_SECOND, 48000);
        if (SUCCEEDED(hr)) hr = IMFMediaType_SetUINT32(type, &MF_MT_AUDIO_NUM_CHANNELS, 2);
        if (SUCCEEDED(hr)) hr = IMFMediaType_SetUINT32(type, &MF_MT_AUDIO_AVG_BYTES_PER_SECOND, compressed ? 12000 : 192000);
        if (!compressed && SUCCEEDED(hr)) hr = IMFMediaType_SetUINT32(type, &MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
        if (!compressed && SUCCEEDED(hr)) hr = IMFMediaType_SetUINT32(type, &MF_MT_AUDIO_BLOCK_ALIGNMENT, 4);
    }
    if (FAILED(hr)) RELEASE(type);
    *out = type;
    return hr;
}

static HRESULT sample(IMFSinkWriter *writer, DWORD stream, unsigned frame, bool video)
{
    IMFSample *sample = NULL;
    IMFMediaBuffer *buffer = NULL;
    DWORD length = video ? width * height * 3 / 2 : 4800 * 4;
    HRESULT hr = MFCreateSample(&sample);
    BYTE *bytes = NULL;
    if (SUCCEEDED(hr)) hr = MFCreateMemoryBuffer(length, &buffer);
    if (SUCCEEDED(hr)) hr = IMFMediaBuffer_Lock(buffer, &bytes, NULL, NULL);
    if (SUCCEEDED(hr)) {
        if (video) {
            for (unsigned y = 0; y < height; ++y)
                for (unsigned x = 0; x < width; ++x)
                    bytes[y * width + x] = sidebars && (x < 231 || x >= width - 231) ? 16 :
                                          (BYTE)(32 + frame * 30 + (x < width / 2 ? 0 : 10));
            memset(bytes + width * height, 128, width * height / 2);
        } else {
            for (unsigned i = 0; i < 4800; ++i) {
                int16_t tone = (int16_t)(sin((i + frame * 4800) * 6.283185307179586 * 440 / 48000) * 8000);
                for (unsigned channel = 0; channel < 2; ++channel) {
                    bytes[i * 4 + channel * 2] = (BYTE)tone;
                    bytes[i * 4 + channel * 2 + 1] = (BYTE)((uint16_t)tone >> 8);
                }
            }
        }
        IMFMediaBuffer_Unlock(buffer);
        hr = IMFMediaBuffer_SetCurrentLength(buffer, length);
    }
    if (SUCCEEDED(hr)) hr = IMFSample_AddBuffer(sample, buffer);
    if (SUCCEEDED(hr)) hr = IMFSample_SetSampleTime(sample, (LONGLONG)frame * 1000000);
    if (SUCCEEDED(hr)) hr = IMFSample_SetSampleDuration(sample, 1000000);
    if (SUCCEEDED(hr)) hr = IMFSinkWriter_WriteSample(writer, stream, sample);
    RELEASE(buffer);
    RELEASE(sample);
    return hr;
}

int main(int argc, char **argv)
{
    if (argc < 2 || argc > 3) return 2;
    if (argc == 3) { sidebars = true; width = 1920; height = 1080; }
    WCHAR path[MAX_PATH];
    if (!MultiByteToWideChar(CP_ACP, 0, argv[1], -1, path, MAX_PATH)) return 2;
    HRESULT hr = CoInitializeEx(NULL, COINIT_MULTITHREADED);
    if (FAILED(hr)) return 1;
    bool started = false;
    IMFSinkWriter *writer = NULL;
    IMFMediaType *type = NULL;
    DWORD video, audio;
    DO(MFStartup(MF_VERSION, MFSTARTUP_FULL)); started = true;
    DO(MFCreateSinkWriterFromURL(path, NULL, NULL, &writer));
    DO(media_type(&type, true, true));
    DO(IMFSinkWriter_AddStream(writer, type, &video)); RELEASE(type);
    DO(media_type(&type, true, false));
    DO(IMFSinkWriter_AddStream(writer, type, &audio)); RELEASE(type);
    DO(media_type(&type, false, true));
    DO(IMFSinkWriter_SetInputMediaType(writer, video, type, NULL)); RELEASE(type);
    DO(media_type(&type, false, false));
    DO(IMFSinkWriter_SetInputMediaType(writer, audio, type, NULL)); RELEASE(type);
    DO(IMFSinkWriter_BeginWriting(writer));
    for (unsigned i = 0; i < 6; ++i) {
        DO(sample(writer, video, i, true));
        DO(sample(writer, audio, i, false));
    }
    DO(IMFSinkWriter_Finalize(writer));
done:
    RELEASE(type);
    RELEASE(writer);
    if (started) MFShutdown();
    CoUninitialize();
    return FAILED(hr) ? 1 : 0;
}
