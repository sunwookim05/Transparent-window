/* Audio is opt-in, sub -> main only. Fixed PCM frames have their own bounded
 * queue ahead of file traffic; input remains the first traffic class. */
#include "InputShareAudioFormat.inc"
#include "InputShareAudioDevice.inc"
enum { AU_POLICY = 1, AU_PCM = 2 };
enum { AUDIO_IDLE, AUDIO_CAPTURE, AUDIO_PLAYBACK };
typedef struct {
    DWORD version, enabled, revisionLow, revisionHigh, error;
    WCHAR mainComputer[INPUT_SHARE_NAME], author[INPUT_SHARE_NAME];
} AudioPolicy;
typedef struct {
    DWORD epoch, stream, sequence;
    ULONGLONG queued;
    short samples[AUDIO_PACKET_SAMPLES];
} AudioFrame;
struct AudioLink {
    SRWLOCK lock;
    volatile LONG policyPending, epoch;
    AudioPolicy peer; /* Protected by the group routing lock. */
    AudioFrame queue[AUDIO_SEND_PACKETS];
    unsigned head, count;
};
typedef struct {
    short samples[AUDIO_RING_FRAMES * AUDIO_CHANNELS];
    unsigned head, count;
    DWORD epoch, stream, sequence;
    BOOL sequenceKnown, playing;
    double phase, step;
    ULONGLONG received, dropped, firstQueued;
} AudioRing;
struct AudioShare {
    InputShare* root;
    HANDLE wake, thread;
    SRWLOCK lock;
    AudioLink links[3];
    AudioRing rings[4];
    volatile LONG closing;
    int mode;
    HRESULT error;
    DWORD streamSerial;
    ULONGLONG captureFrames, renderFrames, dropped;
};
typedef struct {
    int mode, target;
    DWORD epochs[4], mask;
    int volumes[4];
} AudioPlan;
typedef struct {
    BOOL known;
    float left, right;
    double phase;
    unsigned used;
    DWORD stream, sequence;
    short samples[AUDIO_PACKET_SAMPLES];
    ULONGLONG lastInput;
} AudioCaptureState;
typedef struct {
    BOOL known;
    double phase;
    float left[2], right[2];
} AudioRenderState;
static DWORD WINAPI audioWorker(void* parameter);

static BOOL audioName(const WCHAR* name, const WCHAR* other) { return *name && *other && groupNamesEqual(name, other); }
static AudioPlan audioPlan(InputShare* root)
{
    AudioPlan plan = { 0 };
    if (!root || !root->group || !root->audio || !root->enabled || root->closing)
        return plan;
    ShareGroup* group = root->group;
    AcquireSRWLockShared(&group->lock);
    BOOL main = audioName(group->mainComputer, root->snapshot.localName);
    for (int device = 1; device < 4; device++) {
        InputShare* link = groupDeviceLink(group, device);
        if (!link || !link->connected || !link->audioPeer || !link->audioLink || !group->audioEnabled[device])
            continue;
        AudioPolicy* peer = &link->audioLink->peer;
        if (!peer->enabled || !audioName(peer->mainComputer, group->mainComputer))
            continue;
        plan.epochs[device] = (DWORD)link->audioLink->epoch;
        if (main && group->audioVolume[device] > 0) {
            plan.mode = AUDIO_PLAYBACK;
            plan.mask |= 1u << device;
            plan.volumes[device] = group->audioVolume[device];
        } else if (!main && audioName(group->mainComputer, link->snapshot.peerName) && !peer->error) {
            plan.mode = AUDIO_CAPTURE;
            plan.target = device;
        }
    }
    ReleaseSRWLockShared(&group->lock);
    return plan;
}
static void audioMarkPolicies(InputShare* root, int device)
{
    if (!root || !root->audio || root->closing || root->audio->closing)
        return;
    AcquireSRWLockShared(&root->group->lock);
    for (int i = 0; i < 3; i++) {
        InputShare* link = root->group->links[i];
        if (link && link->audioLink && link->connected && link->audioPeer && (!device || link->deviceIndex == device)) {
            InterlockedExchange(&link->audioLink->policyPending, 1);
            SetEvent(link->wake);
        }
    }
    ReleaseSRWLockShared(&root->group->lock);
}
static void audioClearOutput(AudioLink* link)
{
    AcquireSRWLockExclusive(&link->lock);
    link->head = link->count = 0;
    ReleaseSRWLockExclusive(&link->lock);
}
static void audioRefresh(InputShare* root, int device, BOOL policy)
{
    AudioShare* audio = root ? root->audio : NULL;
    if (!audio || audio->closing)
        return;
    if (policy) {
        audioMarkPolicies(root, device);
        for (int i = 0; i < 3; i++)
            if (!device || root->group->links[i]->deviceIndex == device)
                audioClearOutput(&audio->links[i]);
        AcquireSRWLockExclusive(&audio->lock);
        for (int i = 1; i < 4; i++)
            if (!device || i == device)
                memset(&audio->rings[i], 0, sizeof(audio->rings[i]));
        ReleaseSRWLockExclusive(&audio->lock);
    }
    AudioPlan plan = audioPlan(root);
    AcquireSRWLockExclusive(&audio->lock);
    if (plan.mode != AUDIO_IDLE && !audio->thread) {
        InterlockedIncrement(&root->references);
        audio->thread = CreateThread(NULL, 0, audioWorker, audio, 0, NULL);
        if (!audio->thread) {
            InterlockedDecrement(&root->references);
            audio->error = HRESULT_FROM_WIN32(GetLastError());
        }
    }
    ReleaseSRWLockExclusive(&audio->lock);
    SetEvent(audio->wake);
    mediaRefresh(root, device, policy);
}
BOOL InputShare_setMainComputer(InputShare* root, int computer)
{
    if (!root || !root->facade || computer < -1 || computer > 3)
        return FALSE;
    ShareGroup* group = root->group;
    WCHAR name[INPUT_SHARE_NAME] = { 0 };
    AcquireSRWLockExclusive(&group->lock);
    if (computer == 0)
        lstrcpynW(name, root->snapshot.localName, INPUT_SHARE_NAME);
    else if (computer > 0)
        lstrcpynW(name, group->names[computer], INPUT_SHARE_NAME);
    if ((computer >= 0 && !*name) || group->mainRevision == 0x7fffffffffffffffULL) {
        ReleaseSRWLockExclusive(&group->lock);
        return FALSE;
    }
    if ((!*name && !*group->mainComputer) || audioName(name, group->mainComputer)) {
        ReleaseSRWLockExclusive(&group->lock);
        return TRUE;
    }
    lstrcpynW(group->mainComputer, name, INPUT_SHARE_NAME);
    lstrcpynW(group->mainAuthor, root->snapshot.localName, INPUT_SHARE_NAME);
    group->mainRevision++;
    ReleaseSRWLockExclusive(&group->lock);
    audioRefresh(root, 0, TRUE);
    groupChanged(root);
    return TRUE;
}
void InputShare_setAudioSharing(InputShare* root, int computer, BOOL enabled)
{
    if (!root || !root->facade || computer < 1 || computer > 3)
        return;
    AcquireSRWLockExclusive(&root->group->lock);
    BOOL changed = root->group->audioEnabled[computer] != (enabled != FALSE);
    root->group->audioEnabled[computer] = enabled != FALSE;
    ReleaseSRWLockExclusive(&root->group->lock);
    if (changed) {
        audioRefresh(root, computer, TRUE);
        groupChanged(root);
    }
}
void InputShare_setAudioVolume(InputShare* root, int computer, int percent)
{
    if (!root || !root->facade || computer < 1 || computer > 3)
        return;
    percent = max(0, min(100, percent));
    AcquireSRWLockExclusive(&root->group->lock);
    int previous = root->group->audioVolume[computer];
    root->group->audioVolume[computer] = percent;
    ReleaseSRWLockExclusive(&root->group->lock);
    if (previous != percent) {
        audioRefresh(root, computer, (!previous) != (!percent));
        groupChanged(root);
    }
}
static void audioFillPolicy(InputShare* link, AudioPolicy* policy)
{
    memset(policy, 0, sizeof(*policy));
    InputShare* root = link->groupRoot;
    ShareGroup* group = root->group;
    AcquireSRWLockShared(&group->lock);
    int device = link->deviceIndex;
    policy->version = 1;
    policy->enabled = root->enabled && device > 0 && group->audioEnabled[device]
        && (!audioName(group->mainComputer, root->snapshot.localName) || group->audioVolume[device] > 0);
    policy->revisionLow = (DWORD)group->mainRevision;
    policy->revisionHigh = (DWORD)(group->mainRevision >> 32);
    lstrcpynW(policy->mainComputer, group->mainComputer, INPUT_SHARE_NAME);
    lstrcpynW(policy->author, group->mainAuthor, INPUT_SHARE_NAME);
    ReleaseSRWLockShared(&group->lock);
    AcquireSRWLockShared(&root->audio->lock);
    policy->error = (DWORD)root->audio->error;
    ReleaseSRWLockShared(&root->audio->lock);
}
static BOOL audioPolicyValid(const AudioPolicy* policy)
{
    if (policy->version != 1 || policy->enabled > 1
        || wcsnlen(policy->mainComputer, INPUT_SHARE_NAME) == INPUT_SHARE_NAME
        || wcsnlen(policy->author, INPUT_SHARE_NAME) == INPUT_SHARE_NAME
        || (*policy->mainComputer && !InputShare_validName(policy->mainComputer))
        || (*policy->author && !InputShare_validName(policy->author)))
        return FALSE;
    ULONGLONG revision = (ULONGLONG)policy->revisionLow | ((ULONGLONG)policy->revisionHigh << 32);
    return revision <= 0x7fffffffffffffffULL
        && (revision ? *policy->author != 0 : !*policy->author && !*policy->mainComputer);
}
static int audioCompareChoice(const AudioPolicy* policy, const ShareGroup* group)
{
    ULONGLONG revision = (ULONGLONG)policy->revisionLow | ((ULONGLONG)policy->revisionHigh << 32);
    if (revision != group->mainRevision)
        return revision > group->mainRevision ? 1 : -1;
    int author = CompareStringOrdinal(policy->author, -1, group->mainAuthor, -1, TRUE);
    if (author != CSTR_EQUAL)
        return author == CSTR_GREATER_THAN ? 1 : -1;
    int name = CompareStringOrdinal(policy->mainComputer, -1, group->mainComputer, -1, TRUE);
    return name == CSTR_EQUAL ? 0 : name == CSTR_GREATER_THAN ? 1 : -1;
}
static void audioAcceptPolicy(InputShare* link, const AudioPolicy* policy)
{
    InputShare* root = link->groupRoot;
    ShareGroup* group = root->group;
    BOOL changed = FALSE;
    AcquireSRWLockExclusive(&group->lock);
    link->audioLink->peer = *policy;
    if (audioCompareChoice(policy, group) > 0) {
        group->mainRevision = (ULONGLONG)policy->revisionLow | ((ULONGLONG)policy->revisionHigh << 32);
        lstrcpynW(group->mainComputer, policy->mainComputer, INPUT_SHARE_NAME);
        lstrcpynW(group->mainAuthor, policy->author, INPUT_SHARE_NAME);
        changed = TRUE;
    }
    ReleaseSRWLockExclusive(&group->lock);
    audioRefresh(root, changed ? 0 : link->deviceIndex, changed);
    if (changed)
        groupChanged(root);
    else
        shareNotify(root);
}
static void audioLinkOpened(InputShare* link)
{
    if (!link->audioLink)
        return;
    AudioLink* state = link->audioLink;
    audioClearOutput(state);
    InterlockedIncrement(&state->epoch);
    AcquireSRWLockExclusive(&link->group->lock);
    memset(&state->peer, 0, sizeof(state->peer));
    ReleaseSRWLockExclusive(&link->group->lock);
    audioRefresh(link->groupRoot, link->deviceIndex, TRUE);
}
static void audioLinkClosed(InputShare* link)
{
    if (!link->audioLink)
        return;
    audioClearOutput(link->audioLink);
    InterlockedExchange(&link->audioLink->policyPending, 0);
    link->audioPeer = FALSE;
    AudioShare* audio = link->groupRoot->audio;
    if (link->deviceIndex > 0 && link->deviceIndex < 4) {
        AcquireSRWLockExclusive(&audio->lock);
        memset(&audio->rings[link->deviceIndex], 0, sizeof(AudioRing));
        ReleaseSRWLockExclusive(&audio->lock);
    }
    SetEvent(audio->wake);
}
static BOOL audioPending(InputShare* link)
{
    if (!link->audioPeer || !link->audioLink)
        return FALSE;
    AudioLink* state = link->audioLink;
    AcquireSRWLockShared(&state->lock);
    BOOL pending = state->count != 0 || state->policyPending;
    ReleaseSRWLockShared(&state->lock);
    return pending;
}
static BOOL audioWriteOne(InputShare* link, ShareTls* tls)
{
    if (!link->audioPeer || !link->audioLink)
        return TRUE;
    AudioLink* state = link->audioLink;
    if (InterlockedExchange(&state->policyPending, 0)) {
        AudioPolicy policy;
        audioFillPolicy(link, &policy);
        if (!packetWrite(tls, sharePacket(SP_AUDIO, AU_POLICY, sizeof(policy), 0, 0))
            || !tlsWrite(tls, &policy, sizeof(policy)))
            return FALSE;
    }
    AudioFrame frame;
    BOOL present = FALSE;
    ULONGLONG now = GetTickCount64();
    AcquireSRWLockExclusive(&state->lock);
    while (state->count) {
        frame = state->queue[state->head];
        state->head = (state->head + 1) % AUDIO_SEND_PACKETS;
        state->count--;
        if (now - frame.queued <= 120 && frame.epoch == (DWORD)state->epoch) {
            present = TRUE;
            break;
        }
    }
    ReleaseSRWLockExclusive(&state->lock);
    if (!present)
        return TRUE;
    AudioPlan plan = audioPlan(link->groupRoot);
    if (plan.mode != AUDIO_CAPTURE || plan.target != link->deviceIndex || plan.epochs[plan.target] != frame.epoch)
        return TRUE;
    return packetWrite(tls, sharePacket(SP_AUDIO, AU_PCM, AUDIO_PACKET_BYTES, frame.stream, frame.sequence))
        && tlsWrite(tls, frame.samples, AUDIO_PACKET_BYTES);
}
static void audioQueueFrame(
    AudioShare* audio, int device, DWORD epoch, DWORD stream, DWORD sequence, const short* samples)
{
    AudioPlan plan = audioPlan(audio->root);
    if (plan.mode != AUDIO_CAPTURE || plan.target != device || plan.epochs[device] != epoch)
        return;
    ShareGroup* group = audio->root->group;
    AcquireSRWLockShared(&group->lock);
    InputShare* link = groupDeviceLink(group, device);
    if (link && link->connected && link->audioLink && epoch == (DWORD)link->audioLink->epoch) {
        AudioLink* state = link->audioLink;
        AcquireSRWLockExclusive(&state->lock);
        if (state->count == AUDIO_SEND_PACKETS) {
            state->head = (state->head + 1) % AUDIO_SEND_PACKETS;
            state->count--;
        }
        AudioFrame* frame = &state->queue[(state->head + state->count) % AUDIO_SEND_PACKETS];
        frame->epoch = epoch;
        frame->stream = stream;
        frame->sequence = sequence;
        frame->queued = GetTickCount64();
        memcpy(frame->samples, samples, AUDIO_PACKET_BYTES);
        state->count++;
        ReleaseSRWLockExclusive(&state->lock);
        SetEvent(link->wake);
    }
    ReleaseSRWLockShared(&group->lock);
}
static void audioPutFrame(
    AudioShare* audio, int device, DWORD epoch, DWORD stream, DWORD sequence, const short* samples)
{
    ULONGLONG now = GetTickCount64();
    AcquireSRWLockExclusive(&audio->lock);
    AudioRing* ring = &audio->rings[device];
    if (ring->epoch != epoch || ring->stream != stream) {
        memset(ring, 0, sizeof(*ring));
        ring->epoch = epoch;
        ring->stream = stream;
    }
    if (ring->sequenceKnown && (LONG)(sequence - ring->sequence) <= 0) {
        ReleaseSRWLockExclusive(&audio->lock);
        return;
    }
    if (ring->sequenceKnown && sequence != ring->sequence + 1) {
        ring->head = ring->count = 0;
        ring->playing = FALSE;
        ring->phase = 0;
    }
    if (!ring->count)
        ring->firstQueued = now;
    ring->sequence = sequence;
    ring->sequenceKnown = TRUE;
    ring->received = now;
    if (ring->count + AUDIO_PACKET_FRAMES > AUDIO_RING_FRAMES) {
        unsigned drop = ring->count - AUDIO_PREFILL_FRAMES;
        ring->head = (ring->head + drop) % AUDIO_RING_FRAMES;
        ring->count -= drop;
        ring->dropped += drop;
        ring->phase = 0;
    }
    for (unsigned frame = 0; frame < AUDIO_PACKET_FRAMES; frame++) {
        unsigned at = (ring->head + ring->count) % AUDIO_RING_FRAMES;
        ring->samples[at * 2] = samples[frame * 2];
        ring->samples[at * 2 + 1] = samples[frame * 2 + 1];
        ring->count++;
    }
    ReleaseSRWLockExclusive(&audio->lock);
    SetEvent(audio->wake);
}
static BOOL audioReadPacket(InputShare* link, ShareTls* tls, const SharePacket* packet)
{
    if (!link->audioLink || !link->groupRoot || !link->groupRoot->audio || packet->e
        || (packet->a == AU_POLICY ? packet->b != sizeof(AudioPolicy) || packet->c || packet->d
                                   : packet->a != AU_PCM || packet->b != AUDIO_PACKET_BYTES || !packet->c))
        return FALSE;
    BYTE bytes[4096];
    if (!tlsRead(tls, bytes, packet->b, GetTickCount64() + 2000))
        return FALSE;
    if (packet->a == AU_POLICY) {
        AudioPolicy policy;
        memcpy(&policy, bytes, sizeof(policy));
        if (!audioPolicyValid(&policy))
            return FALSE;
        audioAcceptPolicy(link, &policy);
        return TRUE;
    }
    AudioPlan plan = audioPlan(link->groupRoot);
    int device = link->deviceIndex;
    if (plan.mode == AUDIO_PLAYBACK && device > 0 && device < 4 && (plan.mask & (1u << device)))
        audioPutFrame(
            link->groupRoot->audio, device, (DWORD)link->audioLink->epoch, packet->c, packet->d, (const short*)bytes);
    return TRUE;
}
static void audioSnapshot(InputShare* root, int device, InputShareComputer* computer)
{
    ShareGroup* group = root->group;
    computer->audioSharing = group->audioEnabled[device];
    computer->audioVolume = group->audioVolume[device];
    computer->audioStatus = SHARE_AUDIO_OFF;
    InputShare* link = groupDeviceLink(group, device);
    computer->audioSupported = link && link->connected && link->audioPeer;
    if (!computer->audioSharing)
        return;
    if (!*group->mainComputer) {
        computer->audioStatus = SHARE_AUDIO_SELECT_MAIN;
        return;
    }
    BOOL main = audioName(group->mainComputer, root->snapshot.localName);
    if (!main && !audioName(group->mainComputer, group->names[device])) {
        computer->audioStatus = SHARE_AUDIO_OTHER_MAIN;
        return;
    }
    if (!computer->connected) {
        computer->audioStatus = SHARE_AUDIO_CONNECT_MAIN;
        return;
    }
    if (!computer->audioSupported || !root->audio) {
        computer->audioStatus = SHARE_AUDIO_UPGRADE;
        return;
    }
    if (main && !computer->audioVolume) {
        computer->audioStatus = SHARE_AUDIO_MUTED;
        return;
    }
    const AudioPolicy* policy = &link->audioLink->peer;
    if (!policy->enabled || !audioName(policy->mainComputer, group->mainComputer)) {
        computer->audioStatus = SHARE_AUDIO_WAIT_PERMISSION;
        return;
    }
    AudioShare* audio = root->audio;
    AcquireSRWLockShared(&audio->lock);
    computer->audioError = FAILED(audio->error) ? audio->error : (HRESULT)policy->error;
    if (FAILED(computer->audioError))
        computer->audioStatus = SHARE_AUDIO_DEVICE_ERROR;
    else if (!main)
        computer->audioStatus = audio->mode == AUDIO_CAPTURE ? SHARE_AUDIO_SENDING : SHARE_AUDIO_WAITING;
    else
        computer->audioStatus = audio->mode == AUDIO_PLAYBACK && audio->rings[device].received
                && GetTickCount64() - audio->rings[device].received < 1000
            ? SHARE_AUDIO_RECEIVING
            : SHARE_AUDIO_WAITING;
    ReleaseSRWLockShared(&audio->lock);
}
static void audioSetState(AudioShare* audio, int mode, HRESULT error)
{
    AcquireSRWLockExclusive(&audio->lock);
    BOOL changed = audio->error != error;
    BOOL modeChanged = audio->mode != mode;
    audio->mode = mode;
    audio->error = error;
    ReleaseSRWLockExclusive(&audio->lock);
    if (changed)
        audioMarkPolicies(audio->root, 0);
    if (changed || modeChanged)
        shareNotify(audio->root);
}
static void audioCaptureEmit(
    AudioShare* audio, const AudioPlan* plan, AudioCaptureState* state, float left, float right)
{
    state->samples[state->used * 2] = audioTo16(left);
    state->samples[state->used * 2 + 1] = audioTo16(right);
    state->used++;
    if (state->used == AUDIO_PACKET_FRAMES) {
        audioQueueFrame(
            audio, plan->target, plan->epochs[plan->target], state->stream, state->sequence++, state->samples);
        state->used = 0;
    }
}
static void audioCaptureConvert(AudioShare* audio, const AudioPlan* plan, AudioCaptureState* state,
    const AudioFormat* format, const BYTE* bytes, UINT32 frames, DWORD flags)
{
    double step = (double)format->rate / AUDIO_RATE;
    for (UINT32 i = 0; i < frames; i++) {
        float left = 0, right = 0;
        audioFrameRead(
            (flags & AUDCLNT_BUFFERFLAGS_SILENT) ? NULL : bytes + (size_t)i * format->block, format, &left, &right);
        if (!state->known) {
            state->known = TRUE;
            state->left = left;
            state->right = right;
            state->phase = step;
            audioCaptureEmit(audio, plan, state, left, right);
            continue;
        }
        while (state->phase <= 1.0) {
            float phase = (float)state->phase;
            audioCaptureEmit(audio, plan, state, state->left + (left - state->left) * phase,
                state->right + (right - state->right) * phase);
            state->phase += step;
        }
        state->phase -= 1.0;
        state->left = left;
        state->right = right;
    }
    AcquireSRWLockExclusive(&audio->lock);
    audio->captureFrames += frames;
    ReleaseSRWLockExclusive(&audio->lock);
    if (frames)
        state->lastInput = GetTickCount64();
}
static void audioFlushPartial(AudioShare* audio, const AudioPlan* plan, AudioCaptureState* state, ULONGLONG now)
{
    if (!state->used || !state->lastInput || now - state->lastInput < 20)
        return;
    while (state->used)
        audioCaptureEmit(audio, plan, state, 0, 0);
    state->known = FALSE;
}
static void audioMixedFrame(AudioShare* audio, const AudioPlan* plan, float* left, float* right)
{
    float l = 0, r = 0;
    for (int device = 1; device < 4; device++) {
        if (!(plan->mask & (1u << device)))
            continue;
        AudioRing* ring = &audio->rings[device];
        if (!ring->playing || !ring->count) {
            if (ring->playing) {
                ring->head = ring->count = 0;
                ring->playing = FALSE;
                ring->phase = 0;
            }
            continue;
        }
        unsigned next = (ring->head + (ring->count > 1 ? 1 : 0)) % AUDIO_RING_FRAMES;
        float phase = (float)ring->phase, gain = (float)plan->volumes[device] / (100.0f * 32768.0f);
        l += (ring->samples[ring->head * 2] + (ring->samples[next * 2] - ring->samples[ring->head * 2]) * phase) * gain;
        r += (ring->samples[ring->head * 2 + 1]
                 + (ring->samples[next * 2 + 1] - ring->samples[ring->head * 2 + 1]) * phase)
            * gain;
        ring->phase += ring->step;
        unsigned used = (unsigned)ring->phase;
        used = min(used, ring->count);
        ring->head = (ring->head + used) % AUDIO_RING_FRAMES;
        ring->count -= used;
        ring->phase -= used;
        if (!ring->count) {
            ring->playing = FALSE;
            ring->phase = 0;
            ring->firstQueued = 0;
        }
    }
    *left = audioClamp(l);
    *right = audioClamp(r);
}
static void audioRenderFill(AudioShare* audio, const AudioPlan* plan, AudioRenderState* state,
    const AudioFormat* format, BYTE* bytes, UINT32 frames)
{
    AcquireSRWLockExclusive(&audio->lock);
    ULONGLONG now = GetTickCount64();
    for (int device = 1; device < 4; device++) {
        AudioRing* ring = &audio->rings[device];
        if (ring->received && now - ring->received > 200) {
            ring->head = ring->count = 0;
            ring->playing = FALSE;
            ring->phase = 0;
            ring->firstQueued = 0;
        }
        if (!ring->playing && ring->count && (ring->count >= AUDIO_PREFILL_FRAMES || now - ring->firstQueued >= 40)) {
            ring->playing = TRUE;
            ring->phase = 0;
        }
        double correction = ((double)ring->count - AUDIO_PREFILL_FRAMES) / AUDIO_PREFILL_FRAMES * 0.0005;
        ring->step = 1.0 + max(-0.002, min(0.002, correction));
    }
    double step = (double)AUDIO_RATE / format->rate;
    if (!state->known) {
        audioMixedFrame(audio, plan, &state->left[0], &state->right[0]);
        audioMixedFrame(audio, plan, &state->left[1], &state->right[1]);
        state->known = TRUE;
    }
    for (UINT32 i = 0; i < frames; i++) {
        float phase = (float)state->phase, left = state->left[0] + (state->left[1] - state->left[0]) * phase,
              right = state->right[0] + (state->right[1] - state->right[0]) * phase;
        audioFrameWrite(bytes + (size_t)i * format->block, format, left, right);
        state->phase += step;
        while (state->phase >= 1.0) {
            state->left[0] = state->left[1];
            state->right[0] = state->right[1];
            audioMixedFrame(audio, plan, &state->left[1], &state->right[1]);
            state->phase -= 1.0;
        }
    }
    audio->renderFrames += frames;
    ReleaseSRWLockExclusive(&audio->lock);
}
static HRESULT audioRenderStep(AudioShare* audio, const AudioPlan* plan, AudioRenderState* state,
    const AudioBackend* backend, AudioEndpoint* endpoint)
{
    UINT32 padding = 0;
    HRESULT result = backend->padding(endpoint, &padding);
    if (FAILED(result))
        return result;
    UINT32 target = min(endpoint->bufferFrames, max(1u, endpoint->format.rate / 50));
    if (padding >= target)
        return S_OK;
    UINT32 frames = target - padding;
    BYTE* bytes = NULL;
    result = backend->render(endpoint, frames, &bytes);
    if (FAILED(result))
        return result;
    if (!bytes) {
        backend->rendered(endpoint, 0);
        return E_POINTER;
    }
    audioRenderFill(audio, plan, state, &endpoint->format, bytes, frames);
    return backend->rendered(endpoint, frames);
}
static DWORD WINAPI audioWorker(void* parameter)
{
    AudioShare* audio = parameter;
    InputShare* root = audio->root;
    const AudioBackend* backend = SHARE_AUDIO_BACKEND(root);
    HRESULT initialized = CoInitializeEx(NULL, COINIT_MULTITHREADED);
    if (FAILED(initialized)) {
        audioSetState(audio, AUDIO_IDLE, initialized);
        shareReleaseReference(root);
        return 0;
    }
    AudioEndpoint endpoint = { 0 };
    int mode = AUDIO_IDLE, target = 0;
    DWORD epoch = 0;
    ULONGLONG retry = 0, check = 0, notify = 0;
    AudioCaptureState capture = { 0 };
    AudioRenderState render = { 0 };
    while (!audio->closing && !shareStopped(root->stop)) {
        AudioPlan plan = audioPlan(root);
        ULONGLONG now = GetTickCount64();
        if (endpoint.state
            && (mode != plan.mode
                || (mode == AUDIO_CAPTURE && (target != plan.target || epoch != plan.epochs[plan.target])))) {
            backend->close(&endpoint);
            mode = AUDIO_IDLE;
            memset(&capture, 0, sizeof(capture));
            memset(&render, 0, sizeof(render));
            retry = 0;
        }
        if (plan.mode == AUDIO_IDLE) {
            audioSetState(audio, AUDIO_IDLE, S_OK);
            HANDLE events[] = { root->stop, audio->wake };
            WaitForMultipleObjects(2, events, FALSE, INFINITE);
            continue;
        }
        HRESULT result = S_OK;
        if (!endpoint.state && now >= retry) {
            result = backend->open(root, plan.mode == AUDIO_CAPTURE, &endpoint);
            if (SUCCEEDED(result)) {
                AudioPlan latest = audioPlan(root);
                if (audio->closing || latest.mode != plan.mode
                    || (plan.mode == AUDIO_CAPTURE
                        && (latest.target != plan.target
                            || latest.epochs[latest.target] != plan.epochs[plan.target]))) {
                    backend->close(&endpoint);
                    memset(&capture, 0, sizeof(capture));
                    memset(&render, 0, sizeof(render));
                    retry = 0;
                    continue;
                }
                plan = latest;
                if (plan.mode == AUDIO_PLAYBACK)
                    result = audioRenderStep(audio, &plan, &render, backend, &endpoint);
                if (SUCCEEDED(result))
                    result = backend->start(&endpoint);
            }
            if (FAILED(result)) {
                backend->close(&endpoint);
                memset(&capture, 0, sizeof(capture));
                memset(&render, 0, sizeof(render));
                audioSetState(audio, AUDIO_IDLE, result);
                retry = now + 1000;
            } else {
                mode = plan.mode;
                target = plan.target;
                epoch = plan.epochs[target];
                check = now + 1000;
                capture.stream = ++audio->streamSerial;
                if (!capture.stream)
                    capture.stream = ++audio->streamSerial;
                audioSetState(audio, mode, S_OK);
            }
        }
        if (endpoint.state && now >= check) {
            result = backend->current(&endpoint);
            check = now + 1000;
            if (result != S_OK) {
                backend->close(&endpoint);
                mode = AUDIO_IDLE;
                memset(&capture, 0, sizeof(capture));
                memset(&render, 0, sizeof(render));
                audioSetState(audio, AUDIO_IDLE, FAILED(result) ? result : S_OK);
                retry = now + 100;
            }
        }
        if (endpoint.state && mode == AUDIO_CAPTURE) {
            for (int packets = 0; packets < 8; packets++) {
                BYTE* bytes = NULL;
                UINT32 frames = 0;
                DWORD flags = 0;
                result = backend->capture(&endpoint, &bytes, &frames, &flags);
                if (FAILED(result) || !frames)
                    break;
                if (frames > endpoint.bufferFrames || (!bytes && !(flags & AUDCLNT_BUFFERFLAGS_SILENT))) {
                    backend->captured(&endpoint, frames);
                    result = E_INVALIDARG;
                    break;
                }
                if (flags & AUDCLNT_BUFFERFLAGS_DATA_DISCONTINUITY) {
                    memset(&capture, 0, sizeof(capture));
                    capture.stream = ++audio->streamSerial;
                    if (!capture.stream)
                        capture.stream = ++audio->streamSerial;
                }
                audioCaptureConvert(audio, &plan, &capture, &endpoint.format, bytes, frames, flags);
                result = backend->captured(&endpoint, frames);
                if (FAILED(result))
                    break;
            }
            if (SUCCEEDED(result))
                audioFlushPartial(audio, &plan, &capture, GetTickCount64());
        } else if (endpoint.state && mode == AUDIO_PLAYBACK)
            result = audioRenderStep(audio, &plan, &render, backend, &endpoint);
        if (FAILED(result) && endpoint.state) {
            backend->close(&endpoint);
            mode = AUDIO_IDLE;
            memset(&capture, 0, sizeof(capture));
            memset(&render, 0, sizeof(render));
            audioSetState(audio, AUDIO_IDLE, result);
            retry = now + 1000;
        }
        if (now - notify >= 500) {
            shareNotify(root);
            notify = now;
        }
        HANDLE events[] = { root->stop, audio->wake, endpoint.event };
        WaitForMultipleObjects(endpoint.event ? 3 : 2, events, FALSE, endpoint.state ? 10 : 100);
    }
    backend->close(&endpoint);
    audioSetState(audio, AUDIO_IDLE, S_OK);
    CoUninitialize();
    shareReleaseReference(root);
    return 0;
}
static AudioShare* audioCreate(InputShare* root)
{
#ifdef SHARE_NO_AUDIO
    (void)root;
    return NULL;
#else
    AudioShare* audio = calloc(1, sizeof(*audio));
    if (!audio)
        return NULL;
    audio->root = root;
    audio->wake = CreateEventW(NULL, FALSE, FALSE, NULL);
    if (!audio->wake) {
        free(audio);
        return NULL;
    }
    for (int i = 0; i < 3; i++)
        root->group->links[i]->audioLink = &audio->links[i];
    return audio;
#endif
}
static void audioStop(InputShare* root)
{
    AudioShare* audio = root->audio;
    if (!audio)
        return;
    InterlockedExchange(&audio->closing, 1);
    SetEvent(audio->wake);
    if (audio->thread)
        WaitForSingleObject(audio->thread, 3000);
}
static void audioFree(InputShare* root)
{
    AudioShare* audio = root->audio;
    if (!audio)
        return;
    if (audio->thread)
        CloseHandle(audio->thread);
    CloseHandle(audio->wake);
    free(audio);
}
