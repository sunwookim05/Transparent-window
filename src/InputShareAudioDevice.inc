/* Standard WASAPI loopback/render endpoints; all COM calls stay on the audio worker. */
#include <audioclient.h>
#include <mmdeviceapi.h>
static const GUID audioEnumeratorClass
    = { 0xbcde0395, 0xe52f, 0x467c, { 0x8e, 0x3d, 0xc4, 0x57, 0x92, 0x91, 0x69, 0x2e } };
static const GUID audioEnumeratorId
    = { 0xa95664d2, 0x9614, 0x4f35, { 0xa7, 0x46, 0xde, 0x8d, 0xb6, 0x36, 0x17, 0xe6 } };
static const GUID audioClientId = { 0x1cb9ad4c, 0xdbfa, 0x4c32, { 0xb1, 0x78, 0xc2, 0xf5, 0x68, 0xa7, 0x03, 0xb2 } };
static const GUID audioCaptureId = { 0xc8adbd64, 0xe71e, 0x48a0, { 0xa4, 0xde, 0x18, 0x5c, 0x39, 0x5c, 0xd3, 0x17 } };
static const GUID audioRenderId = { 0xf294acfc, 0x3146, 0x4483, { 0xa7, 0xbf, 0xad, 0xdc, 0xa7, 0xc2, 0x60, 0xe2 } };
typedef struct {
    AudioFormat format;
    UINT32 bufferFrames;
    HANDLE event;
    void* state;
} AudioEndpoint;
typedef struct AudioBackend {
    HRESULT (*open)(InputShare*, BOOL, AudioEndpoint*);
    HRESULT (*start)(AudioEndpoint*);
    HRESULT (*capture)(AudioEndpoint*, BYTE**, UINT32*, DWORD*);
    HRESULT (*captured)(AudioEndpoint*, UINT32);
    HRESULT (*padding)(AudioEndpoint*, UINT32*);
    HRESULT (*render)(AudioEndpoint*, UINT32, BYTE**);
    HRESULT (*rendered)(AudioEndpoint*, UINT32);
    HRESULT (*current)(AudioEndpoint*);
    void (*close)(AudioEndpoint*);
} AudioBackend;
typedef struct {
    IMMDeviceEnumerator* enumerator;
    IMMDevice* device;
    IAudioClient* client;
    IAudioCaptureClient* capture;
    IAudioRenderClient* render;
    WCHAR* id;
    BOOL started;
} AudioNative;
static void audioNativeClose(AudioEndpoint* endpoint)
{
    AudioNative* state = endpoint->state;
    if (state) {
        if (state->started)
            state->client->lpVtbl->Stop(state->client);
        if (state->capture)
            state->capture->lpVtbl->Release(state->capture);
        if (state->render)
            state->render->lpVtbl->Release(state->render);
        if (state->client)
            state->client->lpVtbl->Release(state->client);
        if (state->device)
            state->device->lpVtbl->Release(state->device);
        if (state->enumerator)
            state->enumerator->lpVtbl->Release(state->enumerator);
        CoTaskMemFree(state->id);
        free(state);
    }
    if (endpoint->event)
        CloseHandle(endpoint->event);
    memset(endpoint, 0, sizeof(*endpoint));
}
static HRESULT audioNativeOpen(InputShare* root, BOOL capture, AudioEndpoint* endpoint)
{
    (void)root;
    memset(endpoint, 0, sizeof(*endpoint));
    AudioNative* state = calloc(1, sizeof(*state));
    if (!state)
        return E_OUTOFMEMORY;
    endpoint->state = state;
    HRESULT result = CoCreateInstance(
        &audioEnumeratorClass, NULL, CLSCTX_INPROC_SERVER, &audioEnumeratorId, (void**)&state->enumerator);
    if (FAILED(result))
        goto fail;
    result
        = state->enumerator->lpVtbl->GetDefaultAudioEndpoint(state->enumerator, eRender, eMultimedia, &state->device);
    if (FAILED(result))
        goto fail;
    result = state->device->lpVtbl->GetId(state->device, &state->id);
    if (FAILED(result))
        goto fail;
    result = state->device->lpVtbl->Activate(
        state->device, &audioClientId, CLSCTX_INPROC_SERVER, NULL, (void**)&state->client);
    if (FAILED(result))
        goto fail;
    WAVEFORMATEX* mix = NULL;
    result = state->client->lpVtbl->GetMixFormat(state->client, &mix);
    if (FAILED(result))
        goto fail;
    WAVEFORMATEX requested = { .wFormatTag = WAVE_FORMAT_IEEE_FLOAT,
        .nChannels = 2,
        .nSamplesPerSec = AUDIO_RATE,
        .nAvgBytesPerSec = AUDIO_RATE * 8,
        .nBlockAlign = 8,
        .wBitsPerSample = 32 };
    DWORD flags = AUDCLNT_STREAMFLAGS_EVENTCALLBACK | (capture ? AUDCLNT_STREAMFLAGS_LOOPBACK : 0);
    result = state->client->lpVtbl->Initialize(state->client, AUDCLNT_SHAREMODE_SHARED,
        flags | AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY, 500000, 0, &requested,
        NULL);
    if (SUCCEEDED(result))
        audioFormatRead(&requested, &endpoint->format);
    else {
        state->client->lpVtbl->Release(state->client);
        state->client = NULL;
        if (!audioFormatRead(mix, &endpoint->format)) {
            CoTaskMemFree(mix);
            result = AUDCLNT_E_UNSUPPORTED_FORMAT;
            goto fail;
        }
        result = state->device->lpVtbl->Activate(
            state->device, &audioClientId, CLSCTX_INPROC_SERVER, NULL, (void**)&state->client);
        if (SUCCEEDED(result))
            result = state->client->lpVtbl->Initialize(
                state->client, AUDCLNT_SHAREMODE_SHARED, flags, 500000, 0, mix, NULL);
    }
    CoTaskMemFree(mix);
    if (FAILED(result))
        goto fail;
    result = state->client->lpVtbl->GetBufferSize(state->client, &endpoint->bufferFrames);
    if (FAILED(result) || !endpoint->bufferFrames) {
        if (SUCCEEDED(result))
            result = E_FAIL;
        goto fail;
    }
    endpoint->event = CreateEventW(NULL, FALSE, FALSE, NULL);
    if (!endpoint->event) {
        result = HRESULT_FROM_WIN32(GetLastError());
        goto fail;
    }
    result = state->client->lpVtbl->SetEventHandle(state->client, endpoint->event);
    if (FAILED(result))
        goto fail;
    result = state->client->lpVtbl->GetService(state->client, capture ? &audioCaptureId : &audioRenderId,
        capture ? (void**)&state->capture : (void**)&state->render);
    if (FAILED(result))
        goto fail;
    return S_OK;
fail:
    audioNativeClose(endpoint);
    return result;
}
static HRESULT audioNativeStart(AudioEndpoint* endpoint)
{
    AudioNative* state = endpoint->state;
    HRESULT result = state->client->lpVtbl->Start(state->client);
    state->started = SUCCEEDED(result);
    return result;
}
static HRESULT audioNativeCapture(AudioEndpoint* endpoint, BYTE** data, UINT32* frames, DWORD* flags)
{
    AudioNative* state = endpoint->state;
    *data = NULL;
    *frames = 0;
    *flags = 0;
    UINT32 next = 0;
    HRESULT result = state->capture->lpVtbl->GetNextPacketSize(state->capture, &next);
    if (FAILED(result) || !next)
        return result;
    return state->capture->lpVtbl->GetBuffer(state->capture, data, frames, flags, NULL, NULL);
}
static HRESULT audioNativeCaptured(AudioEndpoint* endpoint, UINT32 frames)
{
    AudioNative* state = endpoint->state;
    return state->capture->lpVtbl->ReleaseBuffer(state->capture, frames);
}
static HRESULT audioNativePadding(AudioEndpoint* endpoint, UINT32* padding)
{
    AudioNative* state = endpoint->state;
    return state->client->lpVtbl->GetCurrentPadding(state->client, padding);
}
static HRESULT audioNativeRender(AudioEndpoint* endpoint, UINT32 frames, BYTE** data)
{
    AudioNative* state = endpoint->state;
    return state->render->lpVtbl->GetBuffer(state->render, frames, data);
}
static HRESULT audioNativeRendered(AudioEndpoint* endpoint, UINT32 frames)
{
    AudioNative* state = endpoint->state;
    return state->render->lpVtbl->ReleaseBuffer(state->render, frames, 0);
}
static HRESULT audioNativeCurrent(AudioEndpoint* endpoint)
{
    AudioNative* state = endpoint->state;
    IMMDevice* device = NULL;
    WCHAR* id = NULL;
    HRESULT result
        = state->enumerator->lpVtbl->GetDefaultAudioEndpoint(state->enumerator, eRender, eMultimedia, &device);
    if (SUCCEEDED(result))
        result = device->lpVtbl->GetId(device, &id);
    if (SUCCEEDED(result))
        result = !wcscmp(id, state->id) ? S_OK : S_FALSE;
    CoTaskMemFree(id);
    if (device)
        device->lpVtbl->Release(device);
    return result;
}
static const AudioBackend audioNativeBackend
    = { audioNativeOpen, audioNativeStart, audioNativeCapture, audioNativeCaptured, audioNativePadding,
          audioNativeRender, audioNativeRendered, audioNativeCurrent, audioNativeClose };
#ifndef SHARE_AUDIO_BACKEND
#define SHARE_AUDIO_BACKEND(root) (&audioNativeBackend)
#endif
