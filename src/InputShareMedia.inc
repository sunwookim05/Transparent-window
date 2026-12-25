/* Metadata only: no audio decoder, playback engine, URL fetch or file access.
 * Authorized audio peers exchange bounded media state and explicit commands. */
#define MEDIA_COVER_MAX (512u * 1024u)
#define MEDIA_MESSAGE_MAX (MEDIA_COVER_MAX + 8u)
#define MEDIA_QUEUE_MAX 8u
enum { MP_POLICY = 1, MP_STATE, MP_IMAGE, MP_COMMAND };
typedef struct {
    DWORD version, nonce, status, buttons, art, reserved;
    LONGLONG position, duration;
    WCHAR source[256], title[512], artist[256], album[256], subtitle[256];
} MediaWire;
typedef struct {
    MediaWire wire;
    DWORD length;
    BYTE cover[MEDIA_COVER_MAX];
} MediaData;
typedef struct MediaMessage {
    struct MediaMessage* next;
    DWORD kind, id, length, offset;
    BYTE bytes[];
} MediaMessage;
struct MediaLink {
    SRWLOCK lock;
    volatile LONG epoch, remoteEnabled, policyPending;
    DWORD sequence, queuedBytes, queuedCount;
    MediaMessage *first, *last, *incoming;
};
typedef struct {
    int device;
    DWORD epoch, nonce, button;
    ULONGLONG queued;
} MediaCommand;
struct MediaShare {
    InputShare* root;
    HANDLE wake, thread;
    volatile LONG closing;
    SRWLOCK lock;
    MediaLink links[3];
    MediaData data[4];
    ULONGLONG received[4];
    BOOL dirty[4];
    HRESULT error;
    MediaCommand commands[8];
    unsigned commandCount;
    DWORD serial;
};
typedef struct {
    DWORD mask, epochs[4];
    int source;
    WCHAR names[4][INPUT_SHARE_NAME];
} MediaPlan;
typedef struct MediaBackend {
    HRESULT (*open)(MediaShare*, void**);
    HRESULT (*read)(void*, MediaData*);
    HRESULT (*publish)(void*, int, const WCHAR*, const MediaData*);
    HRESULT (*command)(void*, DWORD);
    void (*close)(void*);
} MediaBackend;
static void mediaSendCommand(MediaShare* media, int device, DWORD nonce, DWORD button);
#include "InputShareMediaNative.inc"

static MediaPlan mediaPlan(InputShare* root)
{
    MediaPlan plan = { 0 };
    if (!root || !root->media || root->closing || !root->enabled)
        return plan;
    ShareGroup* group = root->group;
    AcquireSRWLockShared(&group->lock);
    BOOL main = audioName(group->mainComputer, root->snapshot.localName);
    for (int device = 1; device < 4; device++) {
        InputShare* link = groupDeviceLink(group, device);
        if (!group->audioEnabled[device] || !group->mediaEnabled[device] || !link || !link->connected
            || !link->audioPeer || !link->mediaPeer || !link->mediaLink || !link->mediaLink->remoteEnabled
            || !audioName(link->audioLink->peer.mainComputer, group->mainComputer))
            continue;
        plan.epochs[device] = (DWORD)link->mediaLink->epoch;
        lstrcpynW(plan.names[device], group->names[device], INPUT_SHARE_NAME);
        if (main)
            plan.mask |= 1u << device;
        else if (audioName(group->mainComputer, link->snapshot.peerName))
            plan.source = device;
    }
    ReleaseSRWLockShared(&group->lock);
    return plan;
}
static void mediaClearQueue(MediaLink* state)
{
    AcquireSRWLockExclusive(&state->lock);
    MediaMessage* message = state->first;
    state->first = state->last = NULL;
    state->queuedBytes = state->queuedCount = 0;
    ReleaseSRWLockExclusive(&state->lock);
    while (message) {
        MediaMessage* next = message->next;
        free(message);
        message = next;
    }
}
static BOOL mediaQueue(InputShare* link, DWORD epoch, DWORD kind, const void* bytes, DWORD length)
{
    if (!link || !link->mediaLink || !link->mediaPeer || !link->connected || link->closing
        || length > MEDIA_MESSAGE_MAX)
        return FALSE;
    MediaMessage* message = calloc(1, sizeof(*message) + length);
    if (!message)
        return FALSE;
    message->kind = kind;
    message->length = length;
    if (length)
        memcpy(message->bytes, bytes, length);
    MediaLink* state = link->mediaLink;
    AcquireSRWLockExclusive(&state->lock);
    BOOL queued = link->connected && epoch == (DWORD)state->epoch && state->queuedCount < MEDIA_QUEUE_MAX
        && state->queuedBytes <= 2 * MEDIA_MESSAGE_MAX - length;
    if (queued) {
        message->id = ++state->sequence;
        if (!message->id)
            message->id = ++state->sequence;
        if (state->last)
            state->last->next = message;
        else
            state->first = message;
        state->last = message;
        state->queuedBytes += length;
        state->queuedCount++;
    }
    ReleaseSRWLockExclusive(&state->lock);
    if (queued)
        SetEvent(link->wake);
    else
        free(message);
    return queued;
}
static BOOL mediaSend(MediaShare* media, int device, DWORD epoch, DWORD kind, const void* bytes, DWORD length)
{
    if (media->closing || media->root->closing)
        return FALSE;
    AcquireSRWLockShared(&media->root->group->lock);
    InputShare* link = groupDeviceLink(media->root->group, device);
    BOOL sent = mediaQueue(link, epoch, kind, bytes, length);
    ReleaseSRWLockShared(&media->root->group->lock);
    return sent;
}
static DWORD WINAPI mediaWorker(void* parameter);
static void mediaRefresh(InputShare* root, int device, BOOL policy)
{
    MediaShare* media = root ? root->media : NULL;
    if (!media || media->closing || root->closing)
        return;
    if (policy) {
        AcquireSRWLockShared(&root->group->lock);
        for (int i = 0; i < 3; i++) {
            InputShare* link = root->group->links[i];
            if ((!device || device == link->deviceIndex) && link->mediaPeer && link->connected) {
                InterlockedExchange(&link->mediaLink->policyPending, 1);
                SetEvent(link->wake);
            }
        }
        ReleaseSRWLockShared(&root->group->lock);
    }
    MediaPlan plan = mediaPlan(root);
    AcquireSRWLockExclusive(&media->lock);
    if ((plan.source || plan.mask) && !media->thread) {
        InterlockedIncrement(&root->references);
        media->thread = CreateThread(NULL, 0, mediaWorker, media, 0, NULL);
        if (!media->thread) {
            InterlockedDecrement(&root->references);
            media->error = HRESULT_FROM_WIN32(GetLastError());
        }
    }
    ReleaseSRWLockExclusive(&media->lock);
    SetEvent(media->wake);
}
void InputShare_setMediaSharing(InputShare* root, int device, BOOL enabled)
{
    if (!root || !root->facade || device < 1 || device > 3)
        return;
    AcquireSRWLockExclusive(&root->group->lock);
    BOOL changed = root->group->mediaEnabled[device] != (enabled != FALSE);
    root->group->mediaEnabled[device] = enabled != FALSE;
    ReleaseSRWLockExclusive(&root->group->lock);
    if (changed) {
        mediaRefresh(root, device, TRUE);
        groupChanged(root);
    }
}
static void mediaSnapshot(InputShare* root, int device, InputShareComputer* computer)
{
    computer->mediaSharing = root->group->mediaEnabled[device];
    InputShare* link = groupDeviceLink(root->group, device);
    computer->mediaSupported = link && link->connected && link->mediaPeer;
    if (root->media) {
        AcquireSRWLockShared(&root->media->lock);
        computer->mediaError = root->media->error;
        ReleaseSRWLockShared(&root->media->lock);
    }
}
static void mediaLinkOpened(InputShare* link)
{
    if (!link->mediaLink)
        return;
    mediaClearQueue(link->mediaLink);
    InterlockedIncrement(&link->mediaLink->epoch);
    InterlockedExchange(&link->mediaLink->remoteEnabled, 0);
    InterlockedExchange(&link->mediaLink->policyPending, 1);
    SetEvent(link->wake);
}
static void mediaLinkClosed(InputShare* link)
{
    if (!link->mediaLink)
        return;
    link->mediaPeer = FALSE;
    InterlockedExchange(&link->mediaLink->remoteEnabled, 0);
    InterlockedExchange(&link->mediaLink->policyPending, 0);
    mediaClearQueue(link->mediaLink);
    free(link->mediaLink->incoming);
    link->mediaLink->incoming = NULL;
    MediaShare* media = link->groupRoot->media;
    if (link->deviceIndex > 0 && link->deviceIndex < 4) {
        AcquireSRWLockExclusive(&media->lock);
        memset(&media->data[link->deviceIndex], 0, sizeof(MediaData));
        media->received[link->deviceIndex] = 0;
        media->dirty[link->deviceIndex] = TRUE;
        ReleaseSRWLockExclusive(&media->lock);
    }
    SetEvent(media->wake);
}
static BOOL mediaPending(InputShare* link)
{
    if (!link->mediaPeer || !link->mediaLink)
        return FALSE;
    AcquireSRWLockShared(&link->mediaLink->lock);
    BOOL pending = link->mediaLink->first != NULL || link->mediaLink->policyPending;
    ReleaseSRWLockShared(&link->mediaLink->lock);
    return pending;
}
static BOOL mediaWriteOne(InputShare* link, ShareTls* tls)
{
    if (!link->mediaPeer || !link->mediaLink)
        return TRUE;
    MediaLink* state = link->mediaLink;
    /* A message already in flight must finish before another kind starts. */
    AcquireSRWLockShared(&state->lock);
    BOOL midMessage = state->first && state->first->offset;
    ReleaseSRWLockShared(&state->lock);
    if (!midMessage && InterlockedExchange(&state->policyPending, 0)) {
        InputShare* root = link->groupRoot;
        AcquireSRWLockShared(&root->group->lock);
        int device = link->deviceIndex;
        DWORD enabled
            = root->enabled && device > 0 && root->group->audioEnabled[device] && root->group->mediaEnabled[device];
        ReleaseSRWLockShared(&root->group->lock);
        SharePacket policy = sharePacket(SP_MEDIA, MP_POLICY, 0, 0, sizeof(enabled));
        policy.e = sizeof(enabled);
        return packetWrite(tls, policy) && tlsWrite(tls, &enabled, sizeof(enabled));
    }
    BYTE bytes[SHARE_CLIP_FRAGMENT];
    SharePacket packet = { 0 };
    BOOL present = FALSE;
    AcquireSRWLockExclusive(&state->lock);
    MediaMessage* message = state->first;
    if (message) {
        DWORD count = min(SHARE_CLIP_FRAGMENT, message->length - message->offset);
        packet = sharePacket(SP_MEDIA, message->kind, message->id, message->offset, message->length);
        packet.e = count;
        memcpy(bytes, message->bytes + message->offset, count);
        message->offset += count;
        present = TRUE;
        if (message->offset == message->length) {
            state->first = message->next;
            if (!state->first)
                state->last = NULL;
            state->queuedBytes -= message->length;
            state->queuedCount--;
            free(message);
        }
    }
    ReleaseSRWLockExclusive(&state->lock);
    return !present || (packetWrite(tls, packet) && (!packet.e || tlsWrite(tls, bytes, packet.e)));
}
static BOOL mediaWireValid(const MediaWire* wire)
{
    return wire->version == 1 && wire->nonce && !wire->reserved && wire->status <= 4 && !(wire->buttons & ~0xc3u)
        && wire->position >= 0 && wire->duration >= wire->position && wire->duration <= 7LL * 24 * 3600 * 10000000
        && wcsnlen(wire->source, 256) < 256 && wcsnlen(wire->title, 512) < 512 && wcsnlen(wire->artist, 256) < 256
        && wcsnlen(wire->album, 256) < 256 && wcsnlen(wire->subtitle, 256) < 256;
}
static BOOL mediaDispatch(InputShare* link, MediaMessage* message)
{
    MediaShare* media = link->groupRoot->media;
    if (message->kind == MP_POLICY) {
        DWORD enabled;
        memcpy(&enabled, message->bytes, sizeof(enabled));
        if (enabled > 1)
            return FALSE;
        InterlockedExchange(&link->mediaLink->remoteEnabled, (LONG)enabled);
        mediaRefresh(media->root, link->deviceIndex, FALSE);
        shareNotify(media->root);
        return TRUE;
    }
    MediaPlan plan = mediaPlan(media->root);
    int device = link->deviceIndex;
    if (message->kind == MP_STATE) {
        MediaWire wire;
        memcpy(&wire, message->bytes, sizeof(wire));
        if (!mediaWireValid(&wire))
            return FALSE;
        if (device > 0 && device < 4 && (plan.mask & (1u << device))) {
            AcquireSRWLockExclusive(&media->lock);
            MediaData* data = &media->data[device];
            if (data->wire.nonce != wire.nonce || data->wire.art != wire.art)
                data->length = 0;
            data->wire = wire;
            media->received[device] = GetTickCount64();
            media->dirty[device] = TRUE;
            ReleaseSRWLockExclusive(&media->lock);
            SetEvent(media->wake);
        }
    } else if (message->kind == MP_IMAGE) {
        DWORD header[2];
        memcpy(header, message->bytes, sizeof(header));
        DWORD length = message->length - sizeof(header);
        if (!header[0] || !header[1] || mediaImageHash(message->bytes + sizeof(header), length) != header[1])
            return FALSE;
        if (device > 0 && device < 4 && (plan.mask & (1u << device))) {
            AcquireSRWLockExclusive(&media->lock);
            MediaData* data = &media->data[device];
            if (data->wire.nonce == header[0] && data->wire.art == header[1]) {
                memcpy(data->cover, message->bytes + sizeof(header), length);
                data->length = length;
                media->dirty[device] = TRUE;
            }
            ReleaseSRWLockExclusive(&media->lock);
            SetEvent(media->wake);
        }
    } else if (message->kind == MP_COMMAND) {
        DWORD command[2];
        memcpy(command, message->bytes, sizeof(command));
        if (!command[0] || (command[1] != 0 && command[1] != 1 && command[1] != 6 && command[1] != 7))
            return FALSE;
        if (plan.source == device) {
            AcquireSRWLockExclusive(&media->lock);
            if (media->commandCount < 8)
                media->commands[media->commandCount++] = (MediaCommand) { device, (DWORD)link->mediaLink->epoch,
                    command[0], command[1], GetTickCount64() };
            ReleaseSRWLockExclusive(&media->lock);
            SetEvent(media->wake);
        }
    }
    return TRUE;
}
static BOOL mediaReadPacket(InputShare* link, ShareTls* tls, const SharePacket* packet)
{
    DWORD length = packet->d;
    if (!link->mediaLink || !link->groupRoot || !link->groupRoot->media || packet->a < MP_POLICY
        || packet->a > MP_COMMAND || length > MEDIA_MESSAGE_MAX || !packet->e || packet->e > SHARE_CLIP_FRAGMENT
        || packet->c > length || packet->e > length - packet->c || (packet->a == MP_POLICY && length != 4)
        || (packet->a == MP_STATE && length != sizeof(MediaWire)) || (packet->a == MP_IMAGE && length <= 8)
        || (packet->a == MP_COMMAND && length != 8))
        return FALSE;
    MediaLink* state = link->mediaLink;
    if (!state->incoming) {
        if (packet->c)
            return FALSE;
        state->incoming = calloc(1, sizeof(MediaMessage) + length);
        if (!state->incoming)
            return FALSE;
        state->incoming->kind = packet->a;
        state->incoming->id = packet->b;
        state->incoming->length = length;
    }
    MediaMessage* message = state->incoming;
    if (message->kind != packet->a || message->id != packet->b || message->length != length
        || message->offset != packet->c)
        return FALSE;
    if (!tlsRead(tls, message->bytes + message->offset, packet->e, GetTickCount64() + 2000))
        return FALSE;
    message->offset += packet->e;
    if (message->offset != message->length)
        return TRUE;
    state->incoming = NULL;
    BOOL accepted = mediaDispatch(link, message);
    free(message);
    return accepted;
}
static void mediaSendCommand(MediaShare* media, int device, DWORD nonce, DWORD button)
{
    if (media->closing || media->root->closing || device < 1 || device > 3 || !nonce
        || (button != 0 && button != 1 && button != 6 && button != 7))
        return;
    MediaPlan plan = mediaPlan(media->root);
    if (!(plan.mask & (1u << device)))
        return;
    AcquireSRWLockShared(&media->lock);
    BOOL allowed = media->data[device].wire.nonce == nonce && (media->data[device].wire.buttons & (1u << button));
    ReleaseSRWLockShared(&media->lock);
    if (allowed) {
        DWORD command[] = { nonce, button };
        mediaSend(media, device, plan.epochs[device], MP_COMMAND, command, sizeof(command));
    }
}
static void mediaState(MediaShare* media, HRESULT error)
{
    AcquireSRWLockExclusive(&media->lock);
    BOOL changed = media->error != error;
    media->error = error;
    ReleaseSRWLockExclusive(&media->lock);
    if (changed)
        shareNotify(media->root);
}
static DWORD WINAPI mediaWorker(void* parameter)
{
    MediaShare* media = parameter;
    InputShare* root = media->root;
    const MediaBackend* backend = SHARE_MEDIA_BACKEND(root);
    MediaData *local = calloc(1, sizeof(MediaData)), *copy = calloc(1, sizeof(MediaData));
    if (!local || !copy) {
        free(local);
        free(copy);
        mediaState(media, E_OUTOFMEMORY);
        shareReleaseReference(root);
        return 0;
    }
    void* context = NULL;
    DWORD published = 0, lastEpoch = 0, lastArt = 0;
    int lastSource = 0;
    MediaWire previous = { 0 };
    ULONGLONG next = 0, retry = 0;
    while (!media->closing && !shareStopped(root->stop)) {
        MediaPlan plan = mediaPlan(root);
        ULONGLONG now = GetTickCount64();
        if (!plan.source && !plan.mask) {
            if (context)
                backend->close(context);
            context = NULL;
            published = 0;
            lastSource = 0;
            lastEpoch = lastArt = 0;
            memset(&previous, 0, sizeof(previous));
            AcquireSRWLockExclusive(&media->lock);
            memset(media->data, 0, sizeof(media->data));
            memset(media->received, 0, sizeof(media->received));
            media->commandCount = 0;
            ReleaseSRWLockExclusive(&media->lock);
            HANDLE events[] = { root->stop, media->wake };
            WaitForMultipleObjects(2, events, FALSE, INFINITE);
            continue;
        }
        HRESULT result = S_OK;
        if (!context && now >= retry) {
            result = backend->open(media, &context);
            retry = now + 5000;
            mediaState(media, result);
        }
        if (context) {
            for (int device = 1; device < 4; device++) {
                AcquireSRWLockExclusive(&media->lock);
                BOOL available = (plan.mask & (1u << device)) && media->received[device]
                    && GetTickCount64() - media->received[device] < 15000;
                BOOL dirty = media->dirty[device];
                media->dirty[device] = FALSE;
                if (available && (dirty || !(published & (1u << device))))
                    *copy = media->data[device];
                ReleaseSRWLockExclusive(&media->lock);
                if (available && (dirty || !(published & (1u << device)))) {
                    result = backend->publish(context, device, plan.names[device], copy);
                    if (SUCCEEDED(result))
                        published |= 1u << device;
                    else
                        break;
                } else if (!available && (published & (1u << device))) {
                    backend->publish(context, device, plan.names[device], NULL);
                    published &= ~(1u << device);
                }
            }
            if (plan.source && (now >= next || lastSource != plan.source || lastEpoch != plan.epochs[plan.source])) {
                result = backend->read(context, local);
                next = GetTickCount64() + 1000;
                MediaPlan current = mediaPlan(root);
                if (current.source != plan.source || current.epochs[plan.source] != plan.epochs[plan.source]) {
                    lastSource = 0;
                    continue;
                }
                if (SUCCEEDED(result)) {
                    BOOL changed = lastSource != plan.source || lastEpoch != plan.epochs[plan.source]
                        || wcscmp(previous.source, local->wire.source) || wcscmp(previous.title, local->wire.title)
                        || wcscmp(previous.artist, local->wire.artist) || wcscmp(previous.album, local->wire.album);
                    if (changed || !previous.nonce) {
                        previous.nonce = ++media->serial;
                        if (!previous.nonce)
                            previous.nonce = ++media->serial;
                        lastArt = 0;
                    }
                    local->wire.version = 1;
                    local->wire.nonce = previous.nonce;
                    if (!mediaWireValid(&local->wire) || local->length > MEDIA_COVER_MAX)
                        result = E_INVALIDARG;
                    else {
                        if (mediaSend(media, plan.source, plan.epochs[plan.source], MP_STATE, &local->wire,
                                sizeof(MediaWire))) {
                            if (local->length && lastArt != local->wire.art) {
                                DWORD size = local->length + 8;
                                BYTE* image = malloc(size);
                                if (image) {
                                    DWORD header[] = { local->wire.nonce, local->wire.art };
                                    memcpy(image, header, 8);
                                    memcpy(image + 8, local->cover, local->length);
                                    if (mediaSend(media, plan.source, plan.epochs[plan.source], MP_IMAGE, image, size))
                                        lastArt = local->wire.art;
                                    free(image);
                                }
                            } else if (!local->length)
                                lastArt = 0;
                        }
                        previous = local->wire;
                        lastSource = plan.source;
                        lastEpoch = plan.epochs[plan.source];
                    }
                }
            }
            MediaCommand commands[8];
            AcquireSRWLockExclusive(&media->lock);
            unsigned count = media->commandCount;
            memcpy(commands, media->commands, count * sizeof(MediaCommand));
            media->commandCount = 0;
            ReleaseSRWLockExclusive(&media->lock);
            for (unsigned i = 0; i < count; i++) {
                MediaCommand* command = &commands[i];
                MediaPlan current = mediaPlan(root);
                if (command->device == current.source && command->epoch == current.epochs[command->device]
                    && command->nonce == previous.nonce && GetTickCount64() - command->queued <= 3000
                    && (previous.buttons & (1u << command->button)))
                    backend->command(context, command->button);
            }
            if (FAILED(result)) {
                backend->close(context);
                context = NULL;
                published = 0;
                lastSource = 0;
                lastArt = lastEpoch = 0;
                retry = GetTickCount64() + 5000;
            }
            mediaState(media, result);
        }
        MSG message;
        while (PeekMessageW(&message, NULL, 0, 0, PM_REMOVE)) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        HANDLE events[] = { root->stop, media->wake };
        WaitForMultipleObjects(2, events, FALSE, 100);
    }
    if (context)
        backend->close(context);
    free(local);
    free(copy);
    shareReleaseReference(root);
    return 0;
}
static MediaShare* mediaCreate(InputShare* root)
{
#ifdef SHARE_NO_MEDIA
    (void)root;
    return NULL;
#else
    if (!root->audio)
        return NULL;
    MediaShare* media = calloc(1, sizeof(*media));
    if (!media)
        return NULL;
    media->root = root;
    media->wake = CreateEventW(NULL, FALSE, FALSE, NULL);
    if (!media->wake) {
        free(media);
        return NULL;
    }
    for (int i = 0; i < 3; i++)
        root->group->links[i]->mediaLink = &media->links[i];
    return media;
#endif
}
static void mediaStop(InputShare* root)
{
    if (!root->media)
        return;
    InterlockedExchange(&root->media->closing, 1);
    SetEvent(root->media->wake);
    if (root->media->thread)
        WaitForSingleObject(root->media->thread, 3000);
}
static void mediaFree(InputShare* root)
{
    MediaShare* media = root->media;
    if (!media)
        return;
    for (int i = 0; i < 3; i++) {
        mediaClearQueue(&media->links[i]);
        free(media->links[i].incoming);
    }
    if (media->thread)
        CloseHandle(media->thread);
    CloseHandle(media->wake);
    free(media);
}
