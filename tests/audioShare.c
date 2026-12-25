/* Real Schannel routing, with deterministic memory-only audio devices.
 * No system audio is captured or played. --probe initializes native clients
 * without starting them, obtaining buffers, or reading any audio samples. */
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <assert.h>
#include <stdio.h>
#include "../inc/InputShare.h"
struct AudioBackend;
static WCHAR testRoot[256];
static BOOL fixtureIdentity(void* destination, const WCHAR* name);
static void fixtureClose(void* object) { (void)object; }
static UINT WINAPI noInput(UINT count, LPINPUT input, int size)
{
    (void)input;
    (void)size;
    return count;
}
static INT WSAAPI resolvePeer(PCWSTR name, PCWSTR port, const ADDRINFOW* hints, PADDRINFOW* result);
static const struct AudioBackend* memoryBackend(InputShare* root);
#define SHARE_SETTINGS_KEY testRoot
#define SHARE_NO_FIREWALL
#ifndef SHARE_TEST_MEDIA
#define SHARE_NO_MEDIA
#endif
#define SHARE_NO_CLIPBOARD
#define SHARE_SEND_INPUT noInput
#define SHARE_GROUP_LOCAL_ADDRESS(address) ((ntohl((address).s_addr) >> 24) == 127)
#define SHARE_CONNECT_LOCAL_ADDRESS(address) ((ntohl((address).s_addr) >> 24) == 127)
#define SHARE_CONNECT_RESOLVE resolvePeer
#define SHARE_GROUP_IDENTITY_OPEN fixtureIdentity
#define SHARE_GROUP_IDENTITY_CLOSE fixtureClose
#define SHARE_AUDIO_BACKEND(root) memoryBackend(root)
#include "../src/InputShare.c"
static InputShare* nodes[4];
static ShareIdentity identities[4];
static const WCHAR* names[] = { L"AUDIO-A", L"AUDIO-B", L"AUDIO-C", L"AUDIO-D" };
static const char* stage = "startup";
static HANDLE testDone;
typedef struct {
    volatile LONG captureStarts, renderStarts, opens, closes, fail, silent, generation;
    SRWLOCK lock;
    float lastLeft, lastRight;
    ULONGLONG rendered;
} DeviceFixture;
static DeviceFixture devices[4];
typedef struct {
    int node;
    BOOL capture;
    LONG generation;
    ULONGLONG next, tick;
    UINT32 padding, pending;
    BYTE* bytes;
} MemoryDevice;
static int nodeIndex(InputShare* root)
{
    for (int i = 0; i < 4; i++)
        if (!lstrcmpiW(root->snapshot.localName, names[i]))
            return i;
    return 0;
}
static HRESULT memoryOpen(InputShare* root, BOOL capture, AudioEndpoint* endpoint)
{
    memset(endpoint, 0, sizeof(*endpoint));
    int node = nodeIndex(root);
    InterlockedIncrement(&devices[node].opens);
    if (devices[node].fail)
        return AUDCLNT_E_DEVICE_INVALIDATED;
    MemoryDevice* state = calloc(1, sizeof(*state));
    if (!state)
        return E_OUTOFMEMORY;
    state->node = node;
    state->capture = capture;
    state->generation = devices[node].generation;
    state->tick = state->next = GetTickCount64();
    endpoint->format = (AudioFormat) { .rate = 48000, .channels = 2, .bits = 32, .block = 8, .floating = TRUE };
    if (capture && node == 1)
        endpoint->format = (AudioFormat) { .rate = 44100, .channels = 2, .bits = 16, .block = 4 };
    if (capture && node == 3)
        endpoint->format = (AudioFormat) { .rate = 96000, .channels = 6, .bits = 24, .block = 18, .mask = 0x3f };
    if (!capture && node == 1)
        endpoint->format = (AudioFormat) { .rate = 44100, .channels = 2, .bits = 24, .block = 6 };
    endpoint->bufferFrames = endpoint->format.rate / 20;
    state->bytes = calloc(endpoint->bufferFrames, endpoint->format.block);
    if (!state->bytes) {
        free(state);
        return E_OUTOFMEMORY;
    }
    endpoint->state = state;
    return S_OK;
}
static HRESULT memoryStart(AudioEndpoint* endpoint)
{
    MemoryDevice* state = endpoint->state;
    InterlockedIncrement(state->capture ? &devices[state->node].captureStarts : &devices[state->node].renderStarts);
    return S_OK;
}
static HRESULT memoryCapture(AudioEndpoint* endpoint, BYTE** bytes, UINT32* frames, DWORD* flags)
{
    MemoryDevice* state = endpoint->state;
    *bytes = NULL;
    *frames = 0;
    *flags = 0;
    if (devices[state->node].fail)
        return AUDCLNT_E_DEVICE_INVALIDATED;
    ULONGLONG now = GetTickCount64();
    if (now < state->next)
        return S_OK;
    state->next = now + 10;
    *frames = endpoint->format.rate / 100;
    if (devices[state->node].silent) {
        *flags = AUDCLNT_BUFFERFLAGS_SILENT;
        return S_OK;
    }
    for (UINT32 i = 0; i < *frames; i++)
        for (DWORD channel = 0; channel < endpoint->format.channels; channel++) {
            float value = state->node == 0 ? (channel ? -.0625f : .0625f)
                : state->node == 1         ? (channel ? -.125f : .125f)
                : state->node == 2         ? (channel ? .125f : .25f)
                                           : (channel == 2 ? .25f : 0);
            audioSampleWrite(state->bytes + (size_t)i * endpoint->format.block + channel * (endpoint->format.bits / 8),
                &endpoint->format, value);
        }
    *bytes = state->bytes;
    return S_OK;
}
static HRESULT memoryCaptured(AudioEndpoint* endpoint, UINT32 frames)
{
    (void)endpoint;
    (void)frames;
    return S_OK;
}
static HRESULT memoryPadding(AudioEndpoint* endpoint, UINT32* padding)
{
    MemoryDevice* state = endpoint->state;
    if (devices[state->node].fail)
        return AUDCLNT_E_DEVICE_INVALIDATED;
    ULONGLONG now = GetTickCount64();
    UINT32 played = (UINT32)((now - state->tick) * endpoint->format.rate / 1000);
    state->tick = now;
    state->padding = played >= state->padding ? 0 : state->padding - played;
    *padding = state->padding;
    return S_OK;
}
static HRESULT memoryRender(AudioEndpoint* endpoint, UINT32 frames, BYTE** bytes)
{
    MemoryDevice* state = endpoint->state;
    assert(frames <= endpoint->bufferFrames - state->padding);
    state->pending = frames;
    *bytes = state->bytes;
    return S_OK;
}
static HRESULT memoryRendered(AudioEndpoint* endpoint, UINT32 frames)
{
    MemoryDevice* state = endpoint->state;
    assert(frames == state->pending || !frames);
    state->padding += frames;
    state->pending = 0;
    DeviceFixture* device = &devices[state->node];
    AcquireSRWLockExclusive(&device->lock);
    if (frames) {
        const BYTE* last = state->bytes + (size_t)(frames - 1) * endpoint->format.block;
        device->lastLeft = audioSampleRead(last, &endpoint->format);
        device->lastRight = audioSampleRead(last + endpoint->format.bits / 8, &endpoint->format);
        device->rendered += frames;
    }
    ReleaseSRWLockExclusive(&device->lock);
    return S_OK;
}
static HRESULT memoryCurrent(AudioEndpoint* endpoint)
{
    MemoryDevice* state = endpoint->state;
    return state->generation == devices[state->node].generation ? S_OK : S_FALSE;
}
static void memoryClose(AudioEndpoint* endpoint)
{
    MemoryDevice* state = endpoint->state;
    if (state) {
        InterlockedIncrement(&devices[state->node].closes);
        free(state->bytes);
        free(state);
    }
    memset(endpoint, 0, sizeof(*endpoint));
}
static const AudioBackend backend = { memoryOpen, memoryStart, memoryCapture, memoryCaptured, memoryPadding,
    memoryRender, memoryRendered, memoryCurrent, memoryClose };
static const AudioBackend* memoryBackend(InputShare* root)
{
    (void)root;
    return &backend;
}
static BOOL fixtureIdentity(void* destination, const WCHAR* name)
{
    for (int i = 0; i < 4; i++)
        if (!lstrcmpiW(name, names[i])) {
            *(ShareIdentity*)destination = identities[i];
            return TRUE;
        }
    return FALSE;
}
static INT WSAAPI resolvePeer(PCWSTR name, PCWSTR port, const ADDRINFOW* hints, PADDRINFOW* result)
{
    (void)port;
    for (int i = 0; i < 4; i++)
        if (!lstrcmpiW(name, names[i])) {
            WCHAR service[16];
            swprintf(service, 16, L"%u", nodes[i]->group->listenPort);
            return GetAddrInfoW(L"127.0.0.1", service, hints, result);
        }
    return WSAHOST_NOT_FOUND;
}
static DWORD WINAPI watchdog(void* unused)
{
    (void)unused;
    if (WaitForSingleObject(testDone, 60000) == WAIT_TIMEOUT) {
        fprintf(stderr, "Audio timeout [%s]\n", stage);
        TerminateProcess(GetCurrentProcess(), 2);
    }
    return 0;
}
static void waitConnections(InputShare* root, int count)
{
    InputShareSnapshot snapshot;
    ULONGLONG until = GetTickCount64() + 10000;
    do {
        InputShare_snapshot(root, &snapshot);
        if (snapshot.connectedComputers == count)
            return;
        Sleep(5);
    } while (GetTickCount64() < until);
    fprintf(
        stderr, "Connection timeout [%s] %d/%d error%d\n", stage, snapshot.connectedComputers, count, snapshot.error);
    assert(0);
}
static void waitMain(const WCHAR* name)
{
    ULONGLONG until = GetTickCount64() + 8000;
    BOOL ready;
    do {
        ready = TRUE;
        for (int i = 0; i < 4; i++) {
            InputShareSnapshot snapshot;
            InputShare_snapshot(nodes[i], &snapshot);
            if (lstrcmpiW(snapshot.mainComputer, name))
                ready = FALSE;
        }
        if (ready)
            return;
        Sleep(5);
    } while (GetTickCount64() < until);
    fprintf(stderr, "Main sync timeout [%s]\n", stage);
    assert(0);
}
static void waitCounter(volatile LONG* counter, LONG desired)
{
    ULONGLONG until = GetTickCount64() + 8000;
    while (*counter < desired && GetTickCount64() < until)
        Sleep(5);
    if (*counter < desired)
        fprintf(stderr, "Counter timeout [%s] got%ld wanted%ld\n", stage, *counter, desired);
    assert(*counter >= desired);
}
static void waitMode(InputShare* root, int desired)
{
    ULONGLONG until = GetTickCount64() + 8000;
    int mode;
    do {
        AcquireSRWLockShared(&root->audio->lock);
        mode = root->audio->mode;
        ReleaseSRWLockShared(&root->audio->lock);
        if (mode == desired)
            return;
        Sleep(5);
    } while (GetTickCount64() < until);
    fprintf(stderr, "Mode timeout [%s] got%d wanted%d\n", stage, mode, desired);
    assert(0);
}
static void waitSample(int node, float left, float right)
{
    ULONGLONG until = GetTickCount64() + 8000;
    float l = 0, r = 0;
    do {
        AcquireSRWLockShared(&devices[node].lock);
        l = devices[node].lastLeft;
        r = devices[node].lastRight;
        ReleaseSRWLockShared(&devices[node].lock);
        if (fabsf(l - left) < .003f && fabsf(r - right) < .003f)
            return;
        Sleep(5);
    } while (GetTickCount64() < until);
    fprintf(stderr, "Sample timeout [%s] got%f,%f expected%f,%f\n", stage, l, r, left, right);
    assert(0);
}
static void checkFormats(void)
{
    AudioFormat format;
    WAVEFORMATEX wave = {
        .wFormatTag = WAVE_FORMAT_PCM, .nChannels = 2, .nSamplesPerSec = 48000, .nBlockAlign = 4, .wBitsPerSample = 16
    };
    assert(audioFormatRead(&wave, &format));
    assert(audioTo16(.999999f) == 32767 && audioTo16(-1) == -32768 && audioTo16(NAN) == 0);
    const unsigned bits[] = { 8, 16, 24, 32, 32, 64 };
    for (unsigned i = 0; i < 6; i++) {
        AudioFormat type
            = { .rate = 48000, .channels = 2, .bits = bits[i], .block = 2 * bits[i] / 8, .floating = i >= 4 };
        BYTE bytes[16];
        audioFrameWrite(bytes, &type, .25f, -.5f);
        float l, r;
        audioFrameRead(bytes, &type, &l, &r);
        assert(fabsf(l - .25f) < .01f && fabsf(r + .5f) < .01f);
    }
    wave.nChannels = 0;
    assert(!audioFormatRead(&wave, &format));
    wave.nChannels = 2;
    wave.nSamplesPerSec = 0;
    assert(!audioFormatRead(&wave, &format));
    AudioPolicy bad = { .version = 1, .enabled = 2 };
    assert(!audioPolicyValid(&bad));
    bad.enabled = 0;
    bad.revisionLow = 1;
    assert(!audioPolicyValid(&bad));
    wcscpy(bad.author, L"AUTHOR");
    assert(audioPolicyValid(&bad));
    bad.mainComputer[0] = L'/';
    assert(!audioPolicyValid(&bad));
}
static void checkSettingsAndBuffers(void)
{
    InputShare* root = InputShare_create(NULL, 0);
    assert(root && root->audio && !root->audio->thread);
    InputShareSnapshot snapshot;
    assert(InputShare_setComputer(root, 1, L"REMOTE"));
    InputShare_setAudioSharing(root, 1, TRUE);
    InputShare_setAudioVolume(root, 1, 37);
    assert(InputShare_setMainComputer(root, 0));
    InputShare_snapshot(root, &snapshot);
    assert(snapshot.isMainComputer && snapshot.computers[1].audioSharing && snapshot.computers[1].audioVolume == 37
        && !root->audio->thread);
    InputShare_destroy(root);
    root = InputShare_create(NULL, 0);
    assert(root);
    InputShare_snapshot(root, &snapshot);
    assert(snapshot.isMainComputer && snapshot.computers[1].audioSharing && snapshot.computers[1].audioVolume == 37);
    AudioShare* audio = root->audio;
    short samples[AUDIO_PACKET_SAMPLES];
    for (unsigned i = 0; i < AUDIO_PACKET_SAMPLES; i++)
        samples[i] = 8192;
    audioPutFrame(audio, 1, 1, 1, 0, samples);
    audioPutFrame(audio, 1, 1, 1, 1, samples);
    audioPutFrame(audio, 1, 1, 1, 2, samples);
    AudioPlan plan = { .mode = AUDIO_PLAYBACK, .mask = 2, .volumes = { 0, 50, 0, 0 } };
    AudioRenderState render = { 0 };
    AudioFormat output = { .rate = 48000, .channels = 2, .bits = 32, .block = 8, .floating = TRUE };
    float received[20];
    audioRenderFill(audio, &plan, &render, &output, (BYTE*)received, 10);
    assert(fabsf(received[8] - .125f) < .001f);
    AcquireSRWLockExclusive(&audio->lock);
    memset(&audio->rings[1], 0, sizeof(AudioRing));
    ReleaseSRWLockExclusive(&audio->lock);
    audioPutFrame(audio, 1, 1, 2, 0, samples);
    audio->rings[1].firstQueued = GetTickCount64() - 45;
    memset(&render, 0, sizeof(render));
    audioRenderFill(audio, &plan, &render, &output, (BYTE*)received, 10);
    assert(fabsf(received[8] - .125f) < .001f); // A notification shorter than the prefill is retained.
    for (unsigned i = 1; i < 100; i++)
        audioPutFrame(audio, 1, 1, 2, i, samples);
    assert(audio->rings[1].count <= AUDIO_RING_FRAMES);
    AudioCaptureState capture = { .stream = 7 };
    AudioFormat input = { .rate = 44100, .channels = 2, .bits = 16, .block = 4 };
    short* source = malloc(44100 * 4);
    assert(source);
    for (unsigned i = 0; i < 88200; i++)
        source[i] = 4096;
    AudioPlan inactive = { 0 };
    audioCaptureConvert(audio, &inactive, &capture, &input, (BYTE*)source, 44100, 0);
    ULONGLONG total = (ULONGLONG)capture.sequence * AUDIO_PACKET_FRAMES + capture.used;
    assert(total >= 47998 && total <= 48001);
    free(source);
    assert(audio->captureFrames == 44100);
    memset(&capture, 0, sizeof(capture));
    capture.stream = 8;
    short brief[] = { 4096, -4096 };
    audioCaptureConvert(audio, &inactive, &capture, &input, (BYTE*)brief, 1, 0);
    assert(capture.used == 1);
    audioFlushPartial(audio, &inactive, &capture, capture.lastInput + 25);
    assert(!capture.used && capture.sequence == 1 && capture.samples[0] == 4096 && capture.samples[1] == -4096);
    InputShare_destroy(root);
    assert(RegDeleteTreeW(HKEY_CURRENT_USER, testRoot) == ERROR_SUCCESS);
}
static void setupNodes(void)
{
    for (int i = 0; i < 4; i++) {
        assert(identityOpen(&identities[i], names[i], TRUE));
        BYTE fingerprint[32];
        DWORD size = 32;
        assert(
            CertGetCertificateContextProperty(identities[i].certificate, CERT_SHA256_HASH_PROP_ID, fingerprint, &size));
        assert(shareTrust(names[i], fingerprint, TRUE) == 1);
        nodes[i] = InputShare_create(NULL, 0);
        assert(nodes[i] && nodes[i]->audio);
        lstrcpynW(nodes[i]->snapshot.localName, names[i], INPUT_SHARE_NAME);
        for (int j = 0; j < 3; j++)
            lstrcpynW(nodes[i]->group->links[j]->snapshot.localName, names[i], INPUT_SHARE_NAME);
        swprintf(nodes[i]->group->settingsKey, 512, L"%ls\\Node%d", testRoot, i);
        nodes[i]->group->listenPort = 0;
        InputShare_setAutoReconnect(nodes[i], FALSE);
    }
    for (int i = 0; i < 4; i++)
        InputShare_enable(nodes[i], TRUE);
    ULONGLONG until = GetTickCount64() + 8000;
    BOOL ready;
    do {
        ready = TRUE;
        for (int i = 0; i < 4; i++)
            if (!nodes[i]->group->listening)
                ready = FALSE;
        if (!ready)
            Sleep(5);
    } while (!ready && GetTickCount64() < until);
    assert(ready);
    for (int i = 1; i < 4; i++) {
        assert(InputShare_setComputer(nodes[0], i, names[i]));
        InputShare_selectComputer(nodes[0], i);
        assert(InputShare_connect(nodes[0], names[i]));
        waitConnections(nodes[0], i + 1);
    }
}
static void checkRouting(void)
{
    stage = "off by default";
    for (int i = 0; i < 4; i++) {
        assert(!nodes[i]->audio->thread);
        assert(!devices[i].opens);
    }
    stage = "main selection and permission";
    assert(InputShare_setMainComputer(nodes[0], 0));
    waitMain(names[0]);
    for (int i = 1; i < 4; i++)
        InputShare_setAudioSharing(nodes[0], i, TRUE);
    Sleep(50);
    for (int i = 0; i < 4; i++)
        assert(!devices[i].opens);
    InputShare_setAudioSharing(nodes[1], 1, TRUE);
    waitCounter(&devices[1].captureStarts, 1);
    waitCounter(&devices[0].renderStarts, 1);
    waitSample(0, .125f, -.125f);
    stage = "per-PC volume";
    InputShare_setAudioVolume(nodes[0], 1, 25);
    waitSample(0, .03125f, -.03125f);
    stage = "mute and unmute";
    InputShare_setAudioVolume(nodes[0], 1, 0);
    waitMode(nodes[0], AUDIO_IDLE);
    waitMode(nodes[1], AUDIO_IDLE);
    InputShare_setAudioVolume(nodes[0], 1, 100);
    waitSample(0, .125f, -.125f);
    stage = "silent capture buffers";
    devices[1].silent = 1;
    waitSample(0, 0, 0);
    devices[1].silent = 0;
    waitSample(0, .125f, -.125f);
    stage = "three sources mixed on the main";
    InputShare_setAudioSharing(nodes[2], 1, TRUE);
    InputShare_setAudioSharing(nodes[3], 1, TRUE);
    waitCounter(&devices[2].captureStarts, 1);
    waitCounter(&devices[3].captureStarts, 1);
    float center = .25f * .70710678f / (1 + .70710678f + .25f + .5f);
    waitSample(0, .375f + center, center);
    stage = "one peer can be disabled independently";
    InputShare_setAudioSharing(nodes[0], 2, FALSE);
    waitMode(nodes[2], AUDIO_IDLE);
    waitSample(0, .125f + center, -.125f + center);
    InputShare_setAudioSharing(nodes[0], 2, TRUE);
    waitMode(nodes[2], AUDIO_CAPTURE);
    waitSample(0, .375f + center, center);
    stage = "device invalidation and recovery";
    LONG starts = devices[1].captureStarts;
    devices[1].fail = 1;
    ULONGLONG until = GetTickCount64() + 8000;
    InputShareSnapshot snapshot;
    do {
        InputShare_snapshot(nodes[0], &snapshot);
        if (snapshot.computers[1].audioStatus == SHARE_AUDIO_DEVICE_ERROR)
            break;
        Sleep(5);
    } while (GetTickCount64() < until);
    assert(snapshot.computers[1].audioStatus == SHARE_AUDIO_DEVICE_ERROR);
    devices[1].fail = 0;
    waitCounter(&devices[1].captureStarts, starts + 1);
    waitSample(0, .375f + center, center);
    stage = "default output device changes";
    starts = devices[2].captureStarts;
    InterlockedIncrement(&devices[2].generation);
    waitCounter(&devices[2].captureStarts, starts + 1);
    stage = "change the main from another PC";
    assert(InputShare_setMainComputer(nodes[0], 1));
    waitMain(names[1]);
    waitMode(nodes[0], AUDIO_CAPTURE);
    waitMode(nodes[1], AUDIO_PLAYBACK);
    waitMode(nodes[2], AUDIO_IDLE);
    waitMode(nodes[3], AUDIO_IDLE);
    waitSample(1, .0625f, -.0625f);
    stage = "connect all sub PCs directly to the new main";
    for (int i = 2; i < 4; i++) {
        assert(InputShare_setComputer(nodes[1], i, names[i]));
        InputShare_selectComputer(nodes[1], i);
        assert(InputShare_connect(nodes[1], names[i]));
        waitConnections(nodes[1], i + 1);
        InputShare_setAudioSharing(nodes[1], i, TRUE);
        InputShare_setAudioSharing(nodes[i], 2, TRUE);
    }
    waitCounter(&devices[2].captureStarts, 2);
    waitMode(nodes[2], AUDIO_CAPTURE);
    waitMode(nodes[3], AUDIO_CAPTURE);
    waitSample(1, .0625f + .25f + center, -.0625f + .125f + center);
    stage = "clear the main without disconnecting input";
    assert(InputShare_setMainComputer(nodes[0], -1));
    waitMain(L"");
    for (int i = 0; i < 4; i++)
        waitMode(nodes[i], AUDIO_IDLE);
    waitConnections(nodes[0], 4);
    waitConnections(nodes[1], 4);
}
static void nativeProbe(void)
{
    HRESULT initialized = CoInitializeEx(NULL, COINIT_MULTITHREADED);
    assert(SUCCEEDED(initialized));
    for (int capture = 0; capture < 2; capture++) {
        AudioEndpoint endpoint = { 0 };
        HRESULT result = audioNativeBackend.open(NULL, capture, &endpoint);
        printf("WASAPI %s initialize (not started): %08lx", capture ? "loopback" : "render", (unsigned long)result);
        if (SUCCEEDED(result))
            printf("; %lu Hz, %lu channels, %lu bits\n", endpoint.format.rate, endpoint.format.channels,
                endpoint.format.bits);
        else
            puts("");
        audioNativeBackend.close(&endpoint);
    }
    CoUninitialize();
}
int main(int argc, char** argv)
{
    _set_error_mode(_OUT_TO_STDERR);
    if (argc > 1 && !strcmp(argv[1], "--probe")) {
        nativeProbe();
        return 0;
    }
    testDone = CreateEventW(NULL, TRUE, FALSE, NULL);
    assert(testDone);
    HANDLE timeout = CreateThread(NULL, 0, watchdog, NULL, 0, NULL);
    assert(timeout);
    swprintf(testRoot, 256, L"Software\\SystemTransparency.Tests\\Audio-%lu", GetCurrentProcessId());
    checkFormats();
    checkSettingsAndBuffers();
    setupNodes();
    checkRouting();
    for (int i = 0; i < 4; i++) {
        InputShare_destroy(nodes[i]);
        nodes[i] = NULL;
        identityClose(&identities[i]);
    }
    RegDeleteTreeW(HKEY_CURRENT_USER, testRoot);
    SetEvent(testDone);
    assert(WaitForSingleObject(timeout, 1000) == WAIT_OBJECT_0);
    CloseHandle(timeout);
    CloseHandle(testDone);
    puts("Audio: real TLS with memory-only endpoints, main-role synchronization, off-by-default and mutual permission, "
         "volume/mute, three sources, PCM conversion, short notifications, bounded jitter, device recovery, main "
         "handover and shutdown passed; no audio captured or played.");
    return 0;
}
