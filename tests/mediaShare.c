/* Reuse the isolated four-PC TLS/audio fixtures. Every media title and image is
 * fabricated; audio stays in memory. --native only publishes paused fixtures. */
struct MediaBackend;
struct InputShare;
static const struct MediaBackend* fixtureMedia(struct InputShare* root);
#define SHARE_TEST_MEDIA
#define SHARE_MEDIA_BACKEND(root) fixtureMedia(root)
#define main audioFixtureMain
#include "audioShare.c"
#undef main

typedef struct {
    SRWLOCK lock;
    volatile LONG opens, reads, commands, lastButton, active;
    MediaData source, published[4];
} MediaFixture;
static MediaFixture mediaFixtures[4];
typedef struct {
    int node;
} MediaFixtureContext;
static HRESULT fixtureMediaOpen(MediaShare* media, void** out)
{
    MediaFixtureContext* context = calloc(1, sizeof(*context));
    assert(context);
    context->node = nodeIndex(media->root);
    InterlockedIncrement(&mediaFixtures[context->node].opens);
    *out = context;
    return S_OK;
}
static HRESULT fixtureMediaRead(void* context, MediaData* data)
{
    MediaFixture* fixture = &mediaFixtures[((MediaFixtureContext*)context)->node];
    InterlockedIncrement(&fixture->reads);
    AcquireSRWLockShared(&fixture->lock);
    *data = fixture->source;
    ReleaseSRWLockShared(&fixture->lock);
    return S_OK;
}
static HRESULT fixtureMediaPublish(void* context, int device, const WCHAR* name, const MediaData* data)
{
    (void)name;
    MediaFixture* fixture = &mediaFixtures[((MediaFixtureContext*)context)->node];
    AcquireSRWLockExclusive(&fixture->lock);
    if (data && *data->wire.title && data->wire.status) {
        fixture->published[device] = *data;
        fixture->active |= 1 << device;
    } else {
        memset(&fixture->published[device], 0, sizeof(MediaData));
        fixture->active &= ~(1 << device);
    }
    ReleaseSRWLockExclusive(&fixture->lock);
    return S_OK;
}
static HRESULT fixtureMediaCommand(void* context, DWORD button)
{
    MediaFixture* fixture = &mediaFixtures[((MediaFixtureContext*)context)->node];
    InterlockedExchange(&fixture->lastButton, (LONG)button);
    InterlockedIncrement(&fixture->commands);
    return S_OK;
}
static void fixtureMediaClose(void* context)
{
    MediaFixture* fixture = &mediaFixtures[((MediaFixtureContext*)context)->node];
    AcquireSRWLockExclusive(&fixture->lock);
    fixture->active = 0;
    ReleaseSRWLockExclusive(&fixture->lock);
    free(context);
}
static const MediaBackend fixtureMediaBackend
    = { fixtureMediaOpen, fixtureMediaRead, fixtureMediaPublish, fixtureMediaCommand, fixtureMediaClose };
static const MediaBackend* fixtureMedia(InputShare* root)
{
    (void)root;
    return &fixtureMediaBackend;
}
static void fixtureCover(MediaData* data)
{
    BITMAPFILEHEADER file = { .bfType = 0x4d42,
        .bfSize = sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER) + 16,
        .bfOffBits = sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER) };
    BITMAPINFOHEADER image
        = { .biSize = sizeof(image), .biWidth = 2, .biHeight = 2, .biPlanes = 1, .biBitCount = 32, .biSizeImage = 16 };
    memcpy(data->cover, &file, sizeof(file));
    memcpy(data->cover + sizeof(file), &image, sizeof(image));
    memset(data->cover + file.bfOffBits, 0x70, 16);
    data->length = file.bfSize;
    data->wire.art = mediaImageHash(data->cover, data->length);
}
static void mediaFixtureInit(void)
{
    for (int i = 0; i < 4; i++) {
        MediaData* data = &mediaFixtures[i].source;
        data->wire.version = data->wire.nonce = 1;
        data->wire.status = 4; /* Paused metadata, never musical audio. */
        data->wire.buttons = 0xc3;
        data->wire.duration = 180LL * 10000000;
        data->wire.position = 30LL * 10000000;
        swprintf(data->wire.title, 512, L"Preview track %d · 미디어 테스트", i);
        swprintf(data->wire.source, 256, L"Fixture.Player.%d", i);
        wcscpy(data->wire.artist, L"System Transparency fixture");
        wcscpy(data->wire.album, L"Paused metadata only");
        fixtureCover(data);
    }
}
static void waitPublished(int node, int device, BOOL active, const WCHAR* title, BOOL cover)
{
    MediaFixture* fixture = &mediaFixtures[node];
    ULONGLONG until = GetTickCount64() + 10000;
    do {
        AcquireSRWLockShared(&fixture->lock);
        MediaData* data = &fixture->published[device];
        BOOL matches = ((fixture->active & (1 << device)) != 0) == active;
        if (active)
            matches = matches && (!title || !wcscmp(title, data->wire.title)) && (!cover || data->length != 0);
        ReleaseSRWLockShared(&fixture->lock);
        if (matches)
            return;
        Sleep(5);
    } while (GetTickCount64() < until);
    fprintf(stderr, "Media timeout [%s]: node %d peer %d active=%ld error=%08lx\n", stage, node, device,
        fixture->active, (unsigned long)nodes[node]->media->error);
    assert(0);
}
static void checkMediaRouting(void)
{
    memset(mediaFixtures[2].source.cover + mediaFixtures[2].source.length, 0xa5,
        MEDIA_COVER_MAX - mediaFixtures[2].source.length);
    mediaFixtures[2].source.length = MEDIA_COVER_MAX;
    mediaFixtures[2].source.wire.art = mediaImageHash(mediaFixtures[2].source.cover, MEDIA_COVER_MAX);
    stage = "no metadata while audio is off";
    for (int i = 0; i < 4; i++)
        assert(nodes[i]->media && !nodes[i]->media->thread && !mediaFixtures[i].opens);
    assert(InputShare_setMainComputer(nodes[0], 0));
    waitMain(names[0]);
    for (int i = 1; i < 4; i++)
        InputShare_setAudioSharing(nodes[0], i, TRUE);
    Sleep(50);
    assert(!mediaFixtures[0].opens);
    stage = "three independent media publishers";
    for (int i = 1; i < 4; i++) {
        InputShare_setAudioSharing(nodes[i], 1, TRUE);
        waitPublished(0, i, TRUE, mediaFixtures[i].source.wire.title, TRUE);
    }
    assert(!mediaFixtures[0].reads);
    for (int i = 1; i < 4; i++)
        assert(!mediaFixtures[i].active);
    stage = "mute retains the media card";
    InputShare_setAudioVolume(nodes[0], 1, 0);
    waitMode(nodes[1], AUDIO_IDLE);
    waitPublished(0, 1, TRUE, NULL, TRUE);
    stage = "right card controls the original sub PC";
    DWORD nonce;
    AcquireSRWLockShared(&nodes[0]->media->lock);
    nonce = nodes[0]->media->data[1].wire.nonce;
    ReleaseSRWLockShared(&nodes[0]->media->lock);
    mediaSendCommand(nodes[0]->media, 1, nonce, 0);
    waitCounter(&mediaFixtures[1].commands, 1);
    assert(!mediaFixtures[2].commands && !mediaFixtures[3].commands && mediaFixtures[1].lastButton == 0);
    mediaSendCommand(nodes[0]->media, 1, nonce + 100, 6);
    DWORD stale[] = { nonce + 100, 6 };
    MediaPlan route = mediaPlan(nodes[0]);
    assert(mediaSend(nodes[0]->media, 1, route.epochs[1], MP_COMMAND, stale, sizeof(stale)));
    Sleep(50);
    assert(mediaFixtures[1].commands == 1);
    stage = "per-PC media permission without stopping audio";
    InputShare_setMediaSharing(nodes[0], 2, FALSE);
    waitPublished(0, 2, FALSE, NULL, FALSE);
    waitMode(nodes[2], AUDIO_CAPTURE);
    waitPublished(0, 3, TRUE, NULL, TRUE);
    InputShare_setMediaSharing(nodes[0], 2, TRUE);
    waitPublished(0, 2, TRUE, NULL, TRUE);
    InputShare_setMediaSharing(nodes[1], 1, FALSE);
    waitPublished(0, 1, FALSE, NULL, FALSE);
    InputShare_setMediaSharing(nodes[1], 1, TRUE);
    waitPublished(0, 1, TRUE, NULL, TRUE);
    stage = "track change, artwork removal and closed session";
    AcquireSRWLockExclusive(&mediaFixtures[1].lock);
    wcscpy(mediaFixtures[1].source.wire.title, L"Changed preview · 새 제목");
    mediaFixtures[1].source.length = mediaFixtures[1].source.wire.art = 0;
    ReleaseSRWLockExclusive(&mediaFixtures[1].lock);
    waitPublished(0, 1, TRUE, L"Changed preview · 새 제목", FALSE);
    AcquireSRWLockShared(&mediaFixtures[0].lock);
    assert(!mediaFixtures[0].published[1].length);
    ReleaseSRWLockShared(&mediaFixtures[0].lock);
    AcquireSRWLockExclusive(&mediaFixtures[1].lock);
    mediaFixtures[1].source.wire.title[0] = 0;
    mediaFixtures[1].source.wire.status = 0;
    ReleaseSRWLockExclusive(&mediaFixtures[1].lock);
    waitPublished(0, 1, FALSE, NULL, FALSE);
    stage = "main handover removes old cards";
    assert(InputShare_setMainComputer(nodes[0], 2));
    waitMain(names[2]);
    waitPublished(0, 3, FALSE, NULL, FALSE);
    waitPublished(2, 1, TRUE, mediaFixtures[0].source.wire.title, TRUE);
    assert(InputShare_setMainComputer(nodes[0], -1));
    waitMain(L"");
    waitPublished(2, 1, FALSE, NULL, FALSE);
}
static void checkNativePublisher(BOOL explicitId)
{
    stage = "native paused SMTC fixture";
    if (explicitId)
        assert(SUCCEEDED(SetCurrentProcessExplicitAppUserModelID(L"SystemTransparency.MediaFixture")));
    setupNodes();
    assert(InputShare_setMainComputer(nodes[0], 0));
    waitMain(names[0]);
    for (int i = 1; i < 4; i++) {
        InputShare_setAudioSharing(nodes[0], i, TRUE);
        InputShare_setAudioSharing(nodes[i], 1, TRUE);
        waitPublished(0, i, TRUE, NULL, TRUE);
    }
    InputShare* root = nodes[0];
    assert(root && root->media);
    void* context = NULL;
    HRESULT result = mediaNativeBackend.open(root->media, &context);
    printf("Native WinRT media initialization: %08lx\n", (unsigned long)result);
    assert(SUCCEEDED(result));
    for (int i = 1; i < 4; i++) {
        result = mediaNativeBackend.publish(context, i, names[i], &mediaFixtures[i].source);
        printf("Native paused SMTC publisher %d: %08lx\n", i, (unsigned long)result);
        assert(SUCCEEDED(result));
    }
    MediaNative* native = context;
    void *factory = NULL, *operation = NULL, *manager = NULL, *sessions = NULL;
    result = mediaFactory(&native->api, L"Windows.Media.Control.GlobalSystemMediaTransportControlsSessionManager",
        L"{2050c4ee-11a0-57de-aed7-c97c70338245}", &factory);
    if (SUCCEEDED(result))
        result = MEDIA_CALL(factory, 6, MediaObjectGet)(factory, &operation);
    if (SUCCEEDED(result))
        result = mediaAwait(root->media, operation, &manager);
    printf("Native GSMTC manager: %08lx\n", (unsigned long)result);
    assert(SUCCEEDED(result));
    ULONGLONG until = GetTickCount64() + 5000;
    unsigned matches = 0;
    do {
        mediaRelease(sessions);
        sessions = NULL;
        assert(SUCCEEDED(MEDIA_CALL(manager, 7, MediaObjectGet)(manager, &sessions)));
        typedef HRESULT(STDMETHODCALLTYPE * Size)(void*, unsigned*);
        typedef HRESULT(STDMETHODCALLTYPE * At)(void*, unsigned, void**);
        unsigned count = 0;
        MEDIA_CALL(sessions, 7, Size)(sessions, &count);
        matches = 0;
        for (unsigned i = 0; i < count; i++) {
            void *session = NULL, *op = NULL, *properties = NULL;
            MEDIA_CALL(sessions, 6, At)(sessions, i, &session);
            WCHAR app[256];
            mediaGetText(&native->api, session, 6, app, 256);
            if (!explicitId || !wcscmp(app, L"SystemTransparency.MediaFixture")) {
                HRESULT metadata = MEDIA_CALL(session, 7, MediaObjectGet)(session, &op);
                if (SUCCEEDED(metadata))
                    metadata = mediaAwait(root->media, op, &properties);
                if (FAILED(metadata) || !properties) {
                    mediaRelease(op);
                    mediaRelease(session);
                    continue;
                }
                WCHAR title[512];
                mediaGetText(&native->api, properties, 6, title, 512);
                if (wcsstr(title, L"Preview track")) {
                    matches++;
                    MediaData* cover = calloc(1, sizeof(MediaData));
                    assert(cover);
                    mediaNativeCover(native, properties, cover);
                    assert(cover->length && cover->wire.art);
                    WCHAR artist[512], album[256];
                    mediaGetText(&native->api, properties, 9, artist, 512);
                    mediaGetText(&native->api, properties, 10, album, 256);
                    assert(wcsstr(artist, L"System Transparency fixture") && !wcscmp(album, L"Paused metadata only"));
                    void* timeline = NULL;
                    assert(SUCCEEDED(MEDIA_CALL(session, 8, MediaObjectGet)(session, &timeline)));
                    LONGLONG position = 0, end = 0;
                    assert(SUCCEEDED(MEDIA_CALL(timeline, 10, MediaTimeGet)(timeline, &position)));
                    assert(SUCCEEDED(MEDIA_CALL(timeline, 7, MediaTimeGet)(timeline, &end)));
                    assert(position == 30LL * 10000000 && end == 180LL * 10000000);
                    mediaRelease(timeline);
                    int peer = (int)(title[wcslen(L"Preview track ")] - L'0');
                    assert(peer >= 1 && peer <= 3);
                    const int slots[] = { 10, 11, 16, 17 }, buttons[] = { 0, 1, 6, 7 };
                    for (int control = 0; control < 4; control++) {
                        /* Windows coalesces Play/Pause when already in that
                         * state. Only the fixture's displayed state changes. */
                        *cover = mediaFixtures[peer].source;
                        MediaData* displayed = cover;
                        displayed->wire.status = control == 1 ? 3 : 4;
                        assert(SUCCEEDED(mediaNativeBackend.publish(context, peer, names[peer], displayed)));
                        ULONGLONG syncUntil = GetTickCount64() + 2000;
                        int expected = control == 1 ? 4 : 5, observed = -1;
                        do {
                            void* playback = NULL;
                            assert(SUCCEEDED(MEDIA_CALL(session, 9, MediaObjectGet)(session, &playback)));
                            MEDIA_CALL(playback, 7, MediaIntGet)(playback, &observed);
                            mediaRelease(playback);
                            if (observed != expected)
                                Sleep(10);
                        } while (observed != expected && GetTickCount64() < syncUntil);
                        assert(observed == expected);
                        LONG commands = mediaFixtures[peer].commands;
                        void* play = NULL;
                        assert(SUCCEEDED(MEDIA_CALL(session, slots[control], MediaObjectGet)(session, &play)));
                        BYTE accepted = FALSE;
                        assert(SUCCEEDED(mediaAwait(root->media, play, &accepted)) && accepted);
                        mediaRelease(play);
                        waitCounter(&mediaFixtures[peer].commands, commands + 1);
                        assert(mediaFixtures[peer].lastButton == buttons[control]);
                    }
                    free(cover);
                }
            }
            mediaRelease(properties);
            mediaRelease(op);
            mediaRelease(session);
        }
        if (matches < 3)
            Sleep(50);
    } while (matches < 3 && GetTickCount64() < until);
    printf("Native paused fixture sessions visible through GSMTC: %u\n", matches);
    assert(matches == 3);
    mediaRelease(sessions);
    mediaRelease(manager);
    mediaRelease(operation);
    mediaRelease(factory);
    mediaNativeBackend.close(context);
    for (int i = 0; i < 4; i++) {
        InputShare_destroy(nodes[i]);
        identityClose(&identities[i]);
    }
}
int main(int argc, char** argv)
{
    _set_error_mode(_OUT_TO_STDERR);
    setvbuf(stdout, NULL, _IONBF, 0);
    swprintf(testRoot, 256, L"Software\\SystemTransparency.Tests\\Media-%lu", GetCurrentProcessId());
    mediaFixtureInit();
    const LONGLONG second = 10000000;
    assert(mediaTimelinePosition(0, 180 * second, 30 * second, 10 * second, 11 * second, TRUE, 1) == 31 * second);
    assert(mediaTimelinePosition(0, 180 * second, 30 * second, 10 * second, 11 * second, TRUE, 2) == 32 * second);
    assert(mediaTimelinePosition(0, 180 * second, 30 * second, 10 * second, 11 * second, FALSE, 1) == 30 * second);
    assert(mediaTimelinePosition(0, 180 * second, 30 * second, 12 * second, 11 * second, TRUE, 1) == 30 * second);
    assert(mediaTimelinePosition(0, 180 * second, 179 * second, 10 * second, 12 * second, TRUE, 2) == 180 * second);
    assert(mediaTimelinePosition(0, 180 * second, -1, 10 * second, 11 * second, TRUE, 1) == 0);
    assert(mediaTimelinePosition(0, 180 * second, 30 * second, 10 * second, 11 * second, TRUE, NAN) == 31 * second);
    if (argc == 2 && (!strcmp(argv[1], "--native") || !strcmp(argv[1], "--native-implicit"))) {
        checkNativePublisher(!strcmp(argv[1], "--native"));
        RegDeleteTreeW(HKEY_CURRENT_USER, testRoot);
        puts("Native paused metadata fixture passed; no audio captured, played or fetched.");
        return 0;
    }
    MediaWire invalid = mediaFixtures[1].source.wire;
    assert(mediaWireValid(&invalid));
    invalid.position = -1;
    assert(!mediaWireValid(&invalid));
    invalid.position = 0;
    invalid.buttons = 0x100;
    assert(!mediaWireValid(&invalid));
    setupNodes();
    InputShare* link = groupDeviceLink(nodes[0]->group, 1);
    SharePacket invalidPacket = sharePacket(SP_MEDIA, MP_IMAGE, 1, 0, MEDIA_MESSAGE_MAX + 1);
    invalidPacket.e = 1;
    assert(!mediaReadPacket(link, NULL, &invalidPacket));
    checkMediaRouting();
    for (int i = 0; i < 4; i++) {
        InputShare_destroy(nodes[i]);
        identityClose(&identities[i]);
    }
    RegDeleteTreeW(HKEY_CURRENT_USER, testRoot);
    puts("Media: real TLS, fabricated Unicode metadata/artwork, three cards, mutual audio/media permission, mute, "
         "scoped controls, stale-command refusal, track changes, session removal and main handover passed; no real "
         "audio used.");
    return 0;
}
