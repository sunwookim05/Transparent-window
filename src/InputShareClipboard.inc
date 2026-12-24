/* Clipboard traffic is multiplexed over the already approved Schannel session.
 * Only descriptors travel on Copy; file bytes are requested by an OLE IStream.
 * Clipboard/COM and disk work run on their own STA, never in an input hook. */
enum { CL_POLICY = 1, CL_TEXT, CL_FILES, CL_READ, CL_DATA, CL_ERROR, CL_CANCEL, CL_REVOKE, CL_DONE };
#define CL_MESSAGE (WM_APP + 330)
#define CL_LOCAL_POLICY 100u
#define CL_LOCAL_CLOSED 101u
#define CL_LOCAL_ENABLE 102u
#define CL_MAX_ITEMS 4096u
#define CL_READ_SIZE 65536u
#define CL_TEXT_LIMIT (1024u * 1024u)

struct ClipMessage {
    ClipMessage* next;
    DWORD kind, id, length, epoch;
    int device;
    BYTE data[];
};
typedef struct {
    FILEDESCRIPTORW descriptor;
    WCHAR* path;
    BY_HANDLE_FILE_INFORMATION identity;
} ClipFile;
typedef struct {
    volatile LONG references;
    DWORD id, count, capacity, pathBytes;
    DWORD grantedEpoch[4];
    ULONGLONG lastRead;
    ClipFile* files;
} ClipOffer;
typedef struct ClipObject ClipObject;
typedef struct {
    BOOL active;
    DWORD error, stream;
    ULONGLONG bytes, total, started, speed, notified, moved;
    WCHAR name[MAX_PATH];
} ClipProgress;
struct ClipShare {
    InputShare* root;
    HANDLE thread, fileThread, fileWake, ready, response;
    HDESK desktop;
    HWND window;
    volatile LONG enabled, closing, nextId;
    volatile LONG receivedText, receivedOffers;
    SRWLOCK lock, readLock;
    DWORD baseline, observed;
    UINT marker, descriptor, contents, effect, performed, pasteSucceeded;
    ClipOffer* offers[4];
    ClipObject* object;
    ClipMessage* retry;
    ClipMessage *readsHead, *readsTail;
    DWORD readsCount;
    DWORD postedBytes, postedCount;
    unsigned retryCount;
    ClipProgress progress[4];
    DWORD cancelSerial[4], blockedStream[4];
    struct {
        BOOL waiting;
        int device;
        DWORD epoch, id, stream, capacity, length, error;
        BYTE* bytes;
    } pending;
};
static void clipReadLocal(ClipShare* clip);
static void clipForgetObject(ClipShare* clip, int device, DWORD epoch);
static BOOL clipApply(ClipShare* clip, ClipMessage* message);
static DWORD WINAPI clipWorker(void* parameter);
static DWORD WINAPI clipFileWorker(void* parameter);
static void clipQueueRead(ClipShare* clip, ClipMessage* message);
static BOOL clipPeer(ClipShare* clip, int device, DWORD flag, DWORD* epoch);
static void clipRevokeOffers(ClipShare* clip, int device)
{
    AcquireSRWLockExclusive(&clip->lock);
    for (unsigned i = 0; i < 4; i++)
        if (clip->offers[i])
            clip->offers[i]->grantedEpoch[device] = 0;
    ReleaseSRWLockExclusive(&clip->lock);
}

static ClipMessage* clipMessage(DWORD kind, DWORD id, const void* bytes, DWORD length)
{
    if (length > SHARE_CLIP_MAX)
        return NULL;
    ClipMessage* message = calloc(1, sizeof(*message) + length);
    if (message) {
        message->kind = kind;
        message->id = id;
        message->length = length;
        if (length && bytes)
            memcpy(message->data, bytes, length);
    }
    return message;
}
static DWORD clipId(ClipShare* clip)
{
    DWORD id = (DWORD)InterlockedIncrement(&clip->nextId);
    return id ? id : (DWORD)InterlockedIncrement(&clip->nextId);
}
static DWORD clipMask(InputShare* root, int device)
{
    if (!root || !root->group || device < 1 || device > 3)
        return 0;
    AcquireSRWLockShared(&root->group->lock);
    DWORD mask = root->group->clipboardMasks[device];
    ReleaseSRWLockShared(&root->group->lock);
    return mask;
}
static BOOL clipPost(ClipShare* clip, ClipMessage* message)
{
    if (!message)
        return FALSE;
    BOOL posted = FALSE;
    if (clip) {
        AcquireSRWLockExclusive(&clip->lock);
        if (!clip->closing && clip->window && clip->postedCount < 64
            && clip->postedBytes <= 2 * SHARE_CLIP_MAX - message->length)
            posted = PostMessageW(clip->window, CL_MESSAGE, 0, (LPARAM)message);
        if (posted) {
            clip->postedCount++;
            clip->postedBytes += message->length;
        }
        ReleaseSRWLockExclusive(&clip->lock);
    }
    if (!posted)
        free(message);
    return posted;
}
static void clipEvent(ClipShare* clip, DWORD kind, int device, DWORD epoch)
{
    ClipMessage* message = clipMessage(kind, 0, NULL, 0);
    if (message) {
        message->device = device;
        message->epoch = epoch;
        clipPost(clip, message);
    }
}
static BOOL clipQueue(InputShare* link, ClipMessage* message, int device, DWORD epoch)
{
    if (!message)
        return FALSE;
    BOOL queued = FALSE;
    AcquireSRWLockExclusive(&link->clipboardLock);
    if (link->connected && link->clipboardPeer && link->enabled && !link->closing && !link->disconnect
        && link->deviceIndex == device && (DWORD)link->clipboardEpoch == epoch
        && link->clipboardQueued <= 2 * SHARE_CLIP_MAX - message->length && link->clipboardMessages < 64) {
        if (link->clipboardTail)
            link->clipboardTail->next = message;
        else
            link->clipboardHead = message;
        link->clipboardTail = message;
        link->clipboardQueued += message->length;
        link->clipboardMessages++;
        queued = TRUE;
    }
    ReleaseSRWLockExclusive(&link->clipboardLock);
    if (queued)
        SetEvent(link->wake);
    else
        free(message);
    return queued;
}
static BOOL clipSend(ClipShare* clip, int device, DWORD epoch, DWORD kind, DWORD id, const void* bytes, DWORD length)
{
    if (!clip || clip->closing || !clip->enabled || !clip->root->enabled)
        return FALSE;
    DWORD currentEpoch = 0,
          flag = kind == CL_TEXT                                   ? 1u
        : (kind == CL_FILES || kind == CL_READ || kind == CL_DATA) ? 2u
                                                                   : 0u;
    if (flag && (!clipPeer(clip, device, flag, &currentEpoch) || currentEpoch != epoch))
        return FALSE;
    InputShare* link = NULL;
    AcquireSRWLockShared(&clip->root->group->lock);
    link = groupDeviceLink(clip->root->group, device);
    BOOL result = link && clipQueue(link, clipMessage(kind, id, bytes, length), device, epoch);
    ReleaseSRWLockShared(&clip->root->group->lock);
    return result;
}
static BOOL clipPeer(ClipShare* clip, int device, DWORD flag, DWORD* epoch)
{
    BOOL allowed = FALSE;
    AcquireSRWLockShared(&clip->root->group->lock);
    InputShare* link = groupDeviceLink(clip->root->group, device);
    if (clip->enabled && clip->root->enabled && link && link->connected && link->clipboardPeer
        && (clip->root->group->clipboardMasks[device] & flag) && (link->clipboardRemoteMask & flag)) {
        if (epoch)
            *epoch = (DWORD)link->clipboardEpoch;
        allowed = TRUE;
    }
    ReleaseSRWLockShared(&clip->root->group->lock);
    return allowed;
}
static void clipClearQueue(InputShare* link)
{
    AcquireSRWLockExclusive(&link->clipboardLock);
    ClipMessage* message = link->clipboardHead;
    link->clipboardHead = link->clipboardTail = NULL;
    link->clipboardQueued = link->clipboardOffset = link->clipboardMessages = 0;
    ReleaseSRWLockExclusive(&link->clipboardLock);
    while (message) {
        ClipMessage* next = message->next;
        free(message);
        message = next;
    }
    free(link->clipboardIncoming);
    link->clipboardIncoming = NULL;
    link->clipboardUsed = 0;
}
static void clipLinkOpened(InputShare* link)
{
    clipClearQueue(link);
    InterlockedIncrement(&link->clipboardEpoch);
    link->clipboardRemoteMask = 0;
    if (!link->clipboardPeer || !link->groupRoot || !link->groupRoot->clipboard)
        return;
    DWORD mask = clipMask(link->groupRoot, link->deviceIndex);
    clipQueue(link, clipMessage(CL_POLICY, 0, &mask, sizeof(mask)), link->deviceIndex, (DWORD)link->clipboardEpoch);
}
static void clipResponseError(ClipShare* clip, int device, DWORD epoch, DWORD stream, DWORD error)
{
    if (!clip)
        return;
    AcquireSRWLockExclusive(&clip->lock);
    if (clip->pending.waiting && clip->pending.device == device && (!epoch || clip->pending.epoch == epoch)
        && (!stream || clip->pending.stream == stream)) {
        clip->pending.error = error;
        clip->pending.waiting = FALSE;
        SetEvent(clip->response);
    }
    ReleaseSRWLockExclusive(&clip->lock);
}
static void clipLinkClosed(InputShare* link)
{
    clipClearQueue(link);
    if (link->groupRoot && link->groupRoot->clipboard) {
        ClipShare* clip = link->groupRoot->clipboard;
        clipResponseError(clip, link->deviceIndex, (DWORD)link->clipboardEpoch, 0, ERROR_CONNECTION_ABORTED);
        clipEvent(clip, CL_LOCAL_CLOSED, link->deviceIndex, (DWORD)link->clipboardEpoch);
    }
    link->clipboardRemoteMask = 0;
    link->clipboardPeer = FALSE;
}
static BOOL clipPending(InputShare* link)
{
    AcquireSRWLockShared(&link->clipboardLock);
    BOOL pending = link->clipboardHead != NULL;
    ReleaseSRWLockShared(&link->clipboardLock);
    return pending;
}
static BOOL clipWriteOne(InputShare* link, ShareTls* tls)
{
    BYTE bytes[SHARE_CLIP_FRAGMENT];
    SharePacket packet = { 0 };
    BOOL present = FALSE;
    AcquireSRWLockExclusive(&link->clipboardLock);
    ClipMessage* message = link->clipboardHead;
    if (message) {
        DWORD count = min(SHARE_CLIP_FRAGMENT, message->length - link->clipboardOffset);
        packet = sharePacket(SP_CLIPBOARD, message->kind, message->id, link->clipboardOffset, message->length);
        packet.e = count;
        if (count)
            memcpy(bytes, message->data + link->clipboardOffset, count);
        link->clipboardOffset += count;
        present = TRUE;
        if (link->clipboardOffset == message->length) {
            link->clipboardHead = message->next;
            if (!link->clipboardHead)
                link->clipboardTail = NULL;
            link->clipboardQueued -= message->length;
            link->clipboardMessages--;
            link->clipboardOffset = 0;
            free(message);
        }
    }
    ReleaseSRWLockExclusive(&link->clipboardLock);
    return !present || (packetWrite(tls, packet) && (!packet.e || tlsWrite(tls, bytes, packet.e)));
}
static void clipProgressSet(ClipShare* clip, int device, DWORD stream, const WCHAR* name, ULONGLONG bytes,
    ULONGLONG total, DWORD error, BOOL active, DWORD moved)
{
    if (!clip || device < 1 || device > 3)
        return;
    ULONGLONG now = GetTickCount64();
    BOOL notify = FALSE;
    AcquireSRWLockExclusive(&clip->lock);
    ClipProgress* progress = &clip->progress[device];
    if (progress->stream != stream || !progress->active) {
        progress->started = now;
        progress->moved = 0;
    }
    progress->moved += moved;
    progress->stream = stream;
    progress->bytes = bytes;
    progress->total = total;
    progress->error = error;
    progress->active = active;
    if (name)
        lstrcpynW(progress->name, name, MAX_PATH);
    progress->speed = (ULONGLONG)((long double)progress->moved * 1000 / max(1, now - progress->started));
    if (!active || now - progress->notified >= 100) {
        notify = TRUE;
        progress->notified = now;
    }
    ReleaseSRWLockExclusive(&clip->lock);
    if (notify)
        shareNotify(clip->root);
}
static void clipSnapshot(InputShare* root, int device, InputShareComputer* computer)
{
    ClipShare* clip = root->clipboard;
    if (!clip)
        return;
    AcquireSRWLockShared(&clip->lock);
    const ClipProgress* progress = &clip->progress[device];
    computer->transferring = progress->active;
    computer->transferError = progress->error;
    computer->transferredBytes = progress->bytes;
    computer->transferBytes = progress->total;
    computer->bytesPerSecond = progress->speed;
    lstrcpynW(computer->transferName, progress->name, MAX_PATH);
    ReleaseSRWLockShared(&clip->lock);
}
void InputShare_cancelTransfer(InputShare* root, int device)
{
    if (!root || !root->clipboard || device < 1 || device > 3)
        return;
    ClipShare* clip = root->clipboard;
    DWORD stream;
    AcquireSRWLockExclusive(&clip->lock);
    BOOL active = clip->progress[device].active || (clip->pending.waiting && clip->pending.device == device);
    clip->cancelSerial[device]++;
    stream = clip->progress[device].stream;
    clip->blockedStream[device] = stream;
    if (active) {
        clip->progress[device].active = FALSE;
        clip->progress[device].error = ERROR_CANCELLED;
    }
    ReleaseSRWLockExclusive(&clip->lock);
    DWORD epoch = 0;
    if (active && clipPeer(clip, device, 2, &epoch))
        clipSend(clip, device, epoch, CL_CANCEL, stream, NULL, 0);
    clipResponseError(clip, device, epoch, stream, ERROR_CANCELLED);
    shareNotify(root);
}
static void clipDispatch(InputShare* link, ClipMessage* message)
{
    ClipShare* clip = link->groupRoot ? link->groupRoot->clipboard : NULL;
    if (!clip || !clip->enabled) {
        free(message);
        return;
    }
    int device = message->device;
    DWORD mask = clipMask(clip->root, device);
    if (message->kind == CL_POLICY) {
        DWORD policy = 0;
        if (message->length == sizeof(policy))
            memcpy(&policy, message->data, sizeof(policy));
        if (message->length == sizeof(policy) && policy <= 3) {
            InterlockedExchange(&link->clipboardRemoteMask, (LONG)policy);
            if (!(policy & 2)) {
                clipRevokeOffers(clip, device);
                clipResponseError(clip, device, message->epoch, 0, ERROR_ACCESS_DISABLED_BY_POLICY);
            }
            clipEvent(clip, CL_LOCAL_POLICY, device, message->epoch);
            shareNotify(clip->root);
        }
        free(message);
        return;
    }
    if (message->kind == CL_DATA || message->kind == CL_ERROR) {
        AcquireSRWLockExclusive(&clip->lock);
        if (clip->pending.waiting && clip->pending.device == device && clip->pending.epoch == message->epoch
            && clip->pending.id == message->id) {
            DWORD error = ERROR_INVALID_DATA;
            if (message->kind == CL_ERROR && message->length == 4)
                memcpy(&error, message->data, 4);
            if (message->kind == CL_DATA && (mask & 2) && message->length <= clip->pending.capacity) {
                if (message->length)
                    memcpy(clip->pending.bytes, message->data, message->length);
                clip->pending.length = message->length;
                error = ERROR_SUCCESS;
            }
            clip->pending.error = error;
            clip->pending.waiting = FALSE;
            SetEvent(clip->response);
        }
        ReleaseSRWLockExclusive(&clip->lock);
        free(message);
        return;
    }
    if (message->kind == CL_CANCEL) {
        AcquireSRWLockExclusive(&clip->lock);
        clip->blockedStream[device] = message->id;
        ReleaseSRWLockExclusive(&clip->lock);
        clipResponseError(clip, device, message->epoch, message->id, ERROR_CANCELLED);
        free(message);
        return;
    }
    if ((message->kind == CL_TEXT && !(mask & 1))
        || ((message->kind == CL_FILES || message->kind == CL_READ) && !(mask & 2))) {
        free(message);
        return;
    }
    if (message->kind == CL_READ) {
        clipQueueRead(clip, message);
        return;
    }
    clipPost(clip, message);
}
static BOOL clipReadPacket(InputShare* link, ShareTls* tls, const SharePacket* packet)
{
    if (!link->groupRoot || !link->groupRoot->clipboard || packet->a < CL_POLICY || packet->a > CL_DONE
        || (!packet->e && packet->d) || packet->d > SHARE_CLIP_MAX || packet->e > SHARE_CLIP_FRAGMENT
        || packet->c > packet->d || packet->e > packet->d - packet->c)
        return FALSE;
    if (!link->clipboardIncoming) {
        if (packet->c)
            return FALSE;
        ClipMessage* message = clipMessage(packet->a, packet->b, NULL, packet->d);
        if (!message)
            return FALSE;
        message->device = link->deviceIndex;
        message->epoch = (DWORD)link->clipboardEpoch;
        link->clipboardIncoming = (BYTE*)message;
        link->clipboardKind = packet->a;
        link->clipboardId = packet->b;
        link->clipboardTotal = packet->d;
        link->clipboardUsed = 0;
    }
    if (packet->a != link->clipboardKind || packet->b != link->clipboardId || packet->d != link->clipboardTotal
        || packet->c != link->clipboardUsed)
        return FALSE;
    ClipMessage* message = (ClipMessage*)link->clipboardIncoming;
    if (packet->e && !tlsRead(tls, message->data + packet->c, packet->e, GetTickCount64() + 2000))
        return FALSE;
    link->clipboardUsed += packet->e;
    if (link->clipboardUsed == link->clipboardTotal) {
        link->clipboardIncoming = NULL;
        clipDispatch(link, message);
    }
    return TRUE;
}

static BOOL clipRelativeName(const WCHAR* name)
{
    if (!name || !*name || wcsnlen(name, MAX_PATH) == MAX_PATH || *name == L'\\' || *name == L'/')
        return FALSE;
    const WCHAR* component = name;
    for (const WCHAR* p = name;; p++) {
        if (*p && *p != L'\\') {
            if (*p < 32 || wcschr(L"/:*?\"<>|", *p))
                return FALSE;
            continue;
        }
        size_t length = (size_t)(p - component);
        if (!length || component[length - 1] == L'.' || component[length - 1] == L' ')
            return FALSE;
        size_t stem = 0;
        while (stem < length && component[stem] != L'.')
            stem++;
        if ((stem == 3
                && (!_wcsnicmp(component, L"CON", 3) || !_wcsnicmp(component, L"PRN", 3)
                    || !_wcsnicmp(component, L"AUX", 3) || !_wcsnicmp(component, L"NUL", 3)))
            || (stem == 4 && (!_wcsnicmp(component, L"COM", 3) || !_wcsnicmp(component, L"LPT", 3))
                && ((component[3] >= L'0' && component[3] <= L'9') || component[3] == 0xb9 || component[3] == 0xb2
                    || component[3] == 0xb3)))
            return FALSE;
        if ((stem == 6 && (!_wcsnicmp(component, L"CONIN$", 6) || !_wcsnicmp(component, L"CLOCK$", 6)))
            || (stem == 7 && !_wcsnicmp(component, L"CONOUT$", 7)))
            return FALSE;
        if (!*p)
            break;
        component = p + 1;
    }
    return TRUE;
}
static void clipOfferFree(ClipOffer* offer)
{
    if (!offer || InterlockedDecrement(&offer->references))
        return;
    for (DWORD i = 0; i < offer->count; i++)
        free(offer->files[i].path);
    free(offer->files);
    free(offer);
}
static WCHAR* clipJoin(const WCHAR* root, const WCHAR* name)
{
    size_t count = wcslen(root) + wcslen(name) + 2;
    if (count > 32760)
        return NULL;
    WCHAR* result = malloc(count * sizeof(WCHAR));
    if (result)
        swprintf(result, count, L"%ls\\%ls", root, name);
    return result;
}
static BOOL clipSourcePath(const WCHAR* path)
{
    if (!path || !*path)
        return FALSE;
    const WCHAR* p = path;
    if (!wcsncmp(p, L"\\\\?\\UNC\\", 8)) {
        const WCHAR* share = wcschr(p + 8, L'\\');
        return share && share != p + 8 && share[1] && wcschr(share + 1, L'\\');
    } else if (!wcsncmp(p, L"\\\\?\\", 4))
        p += 4;
    if (iswalpha(p[0]) && p[1] == L':' && (p[2] == L'\\' || p[2] == L'/'))
        return TRUE;
    if (p[0] != L'\\' || p[1] != L'\\' || !p[2] || p[2] == L'.' || p[2] == L'?')
        return FALSE;
    const WCHAR* server = wcschr(p + 2, L'\\');
    return server && server[1] && wcschr(server + 1, L'\\');
}
static DWORD clipCollect(ClipShare* clip, ClipOffer* offer, const WCHAR* path, const WCHAR* relative, unsigned depth)
{
    if (clip->closing || !clip->enabled)
        return ERROR_CANCELLED;
    if (depth > 64 || offer->count == CL_MAX_ITEMS || !clipRelativeName(relative) || !clipSourcePath(path))
        return ERROR_FILENAME_EXCED_RANGE;
    for (DWORD i = 0; i < offer->count; i++)
        if (!lstrcmpiW(offer->files[i].descriptor.cFileName, relative))
            return ERROR_DUP_NAME;
    HANDLE file = CreateFileW(path, FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
        OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, NULL);
    if (file == INVALID_HANDLE_VALUE)
        return GetLastError();
    BY_HANDLE_FILE_INFORMATION info;
    BOOL valid = GetFileInformationByHandle(file, &info);
    DWORD error = valid ? 0 : GetLastError();
    CloseHandle(file);
    if (error)
        return error;
    if (info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)
        return ERROR_NOT_SUPPORTED;
    if (offer->count == offer->capacity) {
        DWORD capacity = offer->capacity ? offer->capacity * 2 : 32;
        ClipFile* grown = realloc(offer->files, capacity * sizeof(*grown));
        if (!grown)
            return ERROR_NOT_ENOUGH_MEMORY;
        offer->files = grown;
        offer->capacity = capacity;
    }
    size_t pathBytes = (wcslen(path) + 1) * sizeof(WCHAR);
    if (pathBytes > 8 * 1024 * 1024 - offer->pathBytes)
        return ERROR_NOT_ENOUGH_MEMORY;
    WCHAR* copy = malloc(pathBytes);
    if (!copy)
        return ERROR_NOT_ENOUGH_MEMORY;
    memcpy(copy, path, pathBytes);
    ClipFile* entry = &offer->files[offer->count++];
    memset(entry, 0, sizeof(*entry));
    entry->path = copy;
    entry->identity = info;
    offer->pathBytes += (DWORD)pathBytes;
    entry->descriptor.dwFlags = FD_ATTRIBUTES | FD_FILESIZE | FD_WRITESTIME | FD_PROGRESSUI | FD_UNICODE;
    entry->descriptor.dwFileAttributes = info.dwFileAttributes
        & (FILE_ATTRIBUTE_READONLY | FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM | FILE_ATTRIBUTE_DIRECTORY
            | FILE_ATTRIBUTE_ARCHIVE | FILE_ATTRIBUTE_NORMAL);
    entry->descriptor.ftLastWriteTime = info.ftLastWriteTime;
    lstrcpynW(entry->descriptor.cFileName, relative, MAX_PATH);
    if (!(info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
        entry->descriptor.nFileSizeLow = info.nFileSizeLow;
        entry->descriptor.nFileSizeHigh = info.nFileSizeHigh;
        return ERROR_SUCCESS;
    }
    WCHAR* pattern = clipJoin(path, L"*");
    if (!pattern)
        return ERROR_FILENAME_EXCED_RANGE;
    WIN32_FIND_DATAW item;
    HANDLE find = FindFirstFileW(pattern, &item);
    free(pattern);
    if (find == INVALID_HANDLE_VALUE) {
        error = GetLastError();
        return error == ERROR_FILE_NOT_FOUND ? ERROR_SUCCESS : error;
    }
    do {
        if (!wcscmp(item.cFileName, L".") || !wcscmp(item.cFileName, L".."))
            continue;
        WCHAR *child = clipJoin(path, item.cFileName), *name = clipJoin(relative, item.cFileName);
        error = child && name ? clipCollect(clip, offer, child, name, depth + 1) : ERROR_FILENAME_EXCED_RANGE;
        free(child);
        free(name);
        if (error)
            break;
    } while (FindNextFileW(find, &item));
    if (!error && GetLastError() != ERROR_NO_MORE_FILES)
        error = GetLastError();
    FindClose(find);
    return error;
}
static BOOL clipSendOffer(ClipShare* clip, ClipOffer* offer, int device, DWORD epoch)
{
    DWORD length = sizeof(DWORD) + offer->count * sizeof(FILEDESCRIPTORW);
    ClipMessage* message = clipMessage(CL_FILES, offer->id, NULL, length);
    if (!message)
        return FALSE;
    memcpy(message->data, &offer->count, sizeof(DWORD));
    for (DWORD i = 0; i < offer->count; i++)
        memcpy(message->data + sizeof(DWORD) + i * sizeof(FILEDESCRIPTORW), &offer->files[i].descriptor,
            sizeof(FILEDESCRIPTORW));
    AcquireSRWLockExclusive(&clip->lock);
    offer->grantedEpoch[device] = epoch;
    ReleaseSRWLockExclusive(&clip->lock);
    BOOL sent = clipSend(clip, device, epoch, CL_FILES, offer->id, message->data, length);
    if (!sent) {
        AcquireSRWLockExclusive(&clip->lock);
        if (offer->grantedEpoch[device] == epoch)
            offer->grantedEpoch[device] = 0;
        ReleaseSRWLockExclusive(&clip->lock);
    }
    free(message);
    return sent;
}
static void clipServeRead(ClipShare* clip, ClipMessage* message)
{
    DWORD error = ERROR_INVALID_DATA, request[6];
    BYTE bytes[CL_READ_SIZE];
    DWORD read = 0, epoch = 0;
    ClipOffer* offer = NULL;
    ClipFile* entry = NULL;
    ULONGLONG offset = 0, size = 0;
    if (message->length != sizeof(request))
        goto finish;
    memcpy(request, message->data, sizeof(request));
    if (!clipPeer(clip, message->device, 2, &epoch) || epoch != message->epoch) {
        error = ERROR_ACCESS_DISABLED_BY_POLICY;
        goto finish;
    }
    AcquireSRWLockShared(&clip->lock);
    BOOL cancelled = clip->blockedStream[message->device] == request[2];
    ReleaseSRWLockShared(&clip->lock);
    if (cancelled) {
        error = ERROR_CANCELLED;
        goto finish;
    }
    AcquireSRWLockExclusive(&clip->lock);
    for (unsigned i = 0; i < 4; i++)
        if (clip->offers[i] && clip->offers[i]->id == request[0]
            && clip->offers[i]->grantedEpoch[message->device] == message->epoch) {
            offer = clip->offers[i];
            InterlockedIncrement(&offer->references);
            offer->lastRead = GetTickCount64();
        }
    ReleaseSRWLockExclusive(&clip->lock);
    if (!offer || request[1] >= offer->count) {
        error = ERROR_NOT_FOUND;
        goto finish;
    }
    entry = &offer->files[request[1]];
    offset = (ULONGLONG)request[4] | ((ULONGLONG)request[5] << 32);
    size = (ULONGLONG)entry->descriptor.nFileSizeLow | ((ULONGLONG)entry->descriptor.nFileSizeHigh << 32);
    if ((entry->descriptor.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || !request[2] || !request[3]
        || request[3] > CL_READ_SIZE || offset > size)
        goto finish;
    HANDLE file = CreateFileW(entry->path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING,
        FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_SEQUENTIAL_SCAN, NULL);
    if (file == INVALID_HANDLE_VALUE) {
        error = GetLastError();
        goto finish;
    }
    BY_HANDLE_FILE_INFORMATION current;
    if (!GetFileInformationByHandle(file, &current))
        error = GetLastError();
    else if (current.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT
        || current.dwVolumeSerialNumber != entry->identity.dwVolumeSerialNumber
        || current.nFileIndexHigh != entry->identity.nFileIndexHigh
        || current.nFileIndexLow != entry->identity.nFileIndexLow
        || current.nFileSizeHigh != entry->identity.nFileSizeHigh
        || current.nFileSizeLow != entry->identity.nFileSizeLow
        || CompareFileTime(&current.ftLastWriteTime, &entry->identity.ftLastWriteTime))
        error = ERROR_FILE_INVALID;
    else {
        LARGE_INTEGER position;
        position.QuadPart = (LONGLONG)offset;
        DWORD wanted = (DWORD)min((ULONGLONG)request[3], size - offset);
        if (!SetFilePointerEx(file, position, NULL, FILE_BEGIN) || !ReadFile(file, bytes, wanted, &read, NULL))
            error = GetLastError();
        else
            error = read == wanted ? ERROR_SUCCESS : ERROR_HANDLE_EOF;
    }
    CloseHandle(file);
finish:
    if (error)
        clipSend(clip, message->device, message->epoch, CL_ERROR, message->id, &error, sizeof(error));
    else if (!clipSend(clip, message->device, message->epoch, CL_DATA, message->id, bytes, read))
        error = ERROR_CONNECTION_ABORTED;
    if (entry)
        clipProgressSet(clip, message->device, request[2], entry->descriptor.cFileName, offset + read, size, error,
            !error && offset + read < size, read);
    clipOfferFree(offer);
}
static void clipQueueRead(ClipShare* clip, ClipMessage* message)
{
    BOOL queued = FALSE;
    AcquireSRWLockExclusive(&clip->lock);
    if (!clip->closing && clip->readsCount < 64) {
        if (clip->readsTail)
            clip->readsTail->next = message;
        else
            clip->readsHead = message;
        clip->readsTail = message;
        clip->readsCount++;
        queued = TRUE;
    }
    ReleaseSRWLockExclusive(&clip->lock);
    if (queued)
        SetEvent(clip->fileWake);
    else {
        DWORD error = ERROR_BUSY;
        clipSend(clip, message->device, message->epoch, CL_ERROR, message->id, &error, 4);
        free(message);
    }
}
static DWORD WINAPI clipFileWorker(void* parameter)
{
    ClipShare* clip = parameter;
    while (!clip->closing) {
        ClipMessage* message = NULL;
        AcquireSRWLockExclusive(&clip->lock);
        if (clip->readsHead) {
            message = clip->readsHead;
            clip->readsHead = message->next;
            if (!clip->readsHead)
                clip->readsTail = NULL;
            clip->readsCount--;
        }
        ReleaseSRWLockExclusive(&clip->lock);
        if (message) {
            clipServeRead(clip, message);
            free(message);
            continue;
        }
        HANDLE events[] = { clip->root->stop, clip->fileWake };
        if (WaitForMultipleObjects(2, events, FALSE, INFINITE) == WAIT_OBJECT_0)
            break;
    }
    shareReleaseReference(clip->root);
    return 0;
}

#include "InputShareClipboardObject.inc"

static void clipReadLocal(ClipShare* clip)
{
    if (!clip->enabled || clip->closing)
        return;
    DWORD sequence = GetClipboardSequenceNumber();
    if (!sequence || sequence == clip->baseline || sequence == clip->observed)
        return;
    if (!OpenClipboard(clip->window)) {
        SetTimer(clip->window, 1, 100, NULL);
        return;
    }
    KillTimer(clip->window, 1);
    if (IsClipboardFormatAvailable(clip->marker)
        || IsClipboardFormatAvailable(RegisterClipboardFormatW(L"ExcludeClipboardContentFromMonitorProcessing"))) {
        clip->observed = sequence;
        CloseClipboard();
        return;
    }
    BOOL hasFiles = IsClipboardFormatAvailable(CF_HDROP), hasText = IsClipboardFormatAvailable(CF_UNICODETEXT);
    BOOL eligible = FALSE;
    for (int device = 1; device < 4; device++)
        if (clipPeer(clip, device, hasFiles ? 2 : 1, NULL))
            eligible = TRUE;
    if (!eligible) {
        CloseClipboard();
        return;
    }
    WCHAR** paths = NULL;
    DWORD count = 0, error = 0;
    ClipMessage* text = NULL;
    if (hasFiles) {
        HDROP drop = (HDROP)GetClipboardData(CF_HDROP);
        count = drop ? DragQueryFileW(drop, 0xffffffff, NULL, 0) : 0;
        if (!count || count > CL_MAX_ITEMS)
            error = ERROR_TOO_MANY_NAMES;
        else
            paths = calloc(count, sizeof(*paths));
        if (!error && !paths)
            error = ERROR_NOT_ENOUGH_MEMORY;
        for (DWORD i = 0; !error && i < count; i++) {
            UINT length = DragQueryFileW(drop, i, NULL, 0);
            if (!length || length >= 32760) {
                error = ERROR_FILENAME_EXCED_RANGE;
                break;
            }
            paths[i] = calloc((size_t)length + 1, sizeof(WCHAR));
            if (!paths[i])
                error = ERROR_NOT_ENOUGH_MEMORY;
            else if (DragQueryFileW(drop, i, paths[i], length + 1) != length)
                error = ERROR_INVALID_DATA;
        }
    } else if (hasText) {
        HGLOBAL memory = GetClipboardData(CF_UNICODETEXT);
        SIZE_T size = memory ? GlobalSize(memory) : 0;
        const WCHAR* value = size >= 2 ? GlobalLock(memory) : NULL;
        if (value) {
            size_t length = wcsnlen(value, min(size / 2, CL_TEXT_LIMIT / 2));
            if (length < size / 2 && length < CL_TEXT_LIMIT / 2)
                text = clipMessage(CL_TEXT, clipId(clip), value, (DWORD)((length + 1) * sizeof(WCHAR)));
            GlobalUnlock(memory);
        }
    }
    CloseClipboard();
    clip->observed = sequence;
    if (hasFiles && !error) {
        ClipOffer* offer = calloc(1, sizeof(*offer));
        if (!offer)
            error = ERROR_NOT_ENOUGH_MEMORY;
        if (offer) {
            offer->references = 1;
            offer->id = clipId(clip);
            offer->lastRead = GetTickCount64();
            for (DWORD i = 0; !error && i < count; i++) {
                size_t length = wcslen(paths[i]);
                while (length && (paths[i][length - 1] == L'\\' || paths[i][length - 1] == L'/'))
                    paths[i][--length] = 0;
                const WCHAR* name = wcsrchr(paths[i], L'\\');
                name = name ? name + 1 : paths[i];
                error = clipCollect(clip, offer, paths[i], name, 0);
            }
            if (!error && GetClipboardSequenceNumber() == sequence) {
                AcquireSRWLockExclusive(&clip->lock);
                unsigned oldest = 0;
                for (unsigned i = 0; i < 4; i++)
                    if (!clip->offers[i]) {
                        oldest = i;
                        break;
                    } else if (clip->offers[i]->lastRead < (clip->offers[oldest] ? clip->offers[oldest]->lastRead : 0))
                        oldest = i;
                ClipOffer* previous = clip->offers[oldest];
                clip->offers[oldest] = offer;
                ReleaseSRWLockExclusive(&clip->lock);
                clipOfferFree(previous);
                for (int device = 1; device < 4; device++) {
                    DWORD epoch;
                    if (clipPeer(clip, device, 2, &epoch))
                        clipSendOffer(clip, offer, device, epoch);
                }
                offer = NULL;
            }
            clipOfferFree(offer);
        }
    }
    if (paths) {
        for (DWORD i = 0; i < count; i++)
            free(paths[i]);
        free(paths);
    }
    if (text && GetClipboardSequenceNumber() == sequence)
        for (int device = 1; device < 4; device++) {
            DWORD epoch;
            if (clipPeer(clip, device, 1, &epoch))
                clipSend(clip, device, epoch, CL_TEXT, text->id, text->data, text->length);
        }
    free(text);
    if (error)
        for (int device = 1; device < 4; device++)
            if (clipMask(clip->root, device) & 2)
                clipProgressSet(clip, device, 0, L"Copy", 0, 0, error, FALSE, 0);
}
static void clipPolicyChanged(InputShare* root, int device)
{
    if (!root->clipboard)
        return;
    ClipShare* clip = root->clipboard;
    DWORD mask = clipMask(root, device);
    AcquireSRWLockShared(&root->group->lock);
    InputShare* link = groupDeviceLink(root->group, device);
    DWORD epoch = link ? (DWORD)link->clipboardEpoch : 0;
    if (link && link->clipboardPeer)
        clipQueue(link, clipMessage(CL_POLICY, 0, &mask, 4), device, epoch);
    ReleaseSRWLockShared(&root->group->lock);
    if (!(mask & 2)) {
        clipRevokeOffers(clip, device);
        clipResponseError(clip, device, epoch, 0, ERROR_ACCESS_DISABLED_BY_POLICY);
        InputShare_cancelTransfer(root, device);
    }
    clipEvent(clip, CL_LOCAL_POLICY, device, epoch);
}
static LRESULT CALLBACK clipWindowProc(HWND window, UINT message, WPARAM w, LPARAM l)
{
    ClipShare* clip = (ClipShare*)GetWindowLongPtrW(window, GWLP_USERDATA);
    if (message == WM_NCCREATE) {
        clip = ((CREATESTRUCTW*)l)->lpCreateParams;
        SetWindowLongPtrW(window, GWLP_USERDATA, (LONG_PTR)clip);
    }
    if (!clip)
        return DefWindowProcW(window, message, w, l);
    if (message == WM_CLIPBOARDUPDATE) {
        clipReadLocal(clip);
        return 0;
    }
    if (message == WM_TIMER && w == 1) {
        clipReadLocal(clip);
        return 0;
    }
    if (message == WM_TIMER && w == 2) {
        KillTimer(window, 2);
        if (clip->retry && (clipApply(clip, clip->retry) || ++clip->retryCount >= 20)) {
            free(clip->retry);
            clip->retry = NULL;
        } else if (clip->retry)
            SetTimer(window, 2, 100, NULL);
        return 0;
    }
    if (message == CL_MESSAGE) {
        ClipMessage* incoming = (ClipMessage*)l;
        AcquireSRWLockExclusive(&clip->lock);
        clip->postedCount--;
        clip->postedBytes -= incoming->length;
        ReleaseSRWLockExclusive(&clip->lock);
        if (incoming->kind == CL_LOCAL_ENABLE) {
            if (clip->enabled) {
                clip->baseline = GetClipboardSequenceNumber();
                clip->observed = clip->baseline;
                AddClipboardFormatListener(window);
            } else {
                RemoveClipboardFormatListener(window);
                KillTimer(window, 1);
                clipForgetObject(clip, 0, 0);
            }
        } else if (incoming->kind == CL_LOCAL_POLICY) {
            if (!clipPeer(clip, incoming->device, 2, NULL))
                clipForgetObject(clip, incoming->device, 0);
            clipReadLocal(clip);
        } else if (incoming->kind == CL_LOCAL_CLOSED || incoming->kind == CL_REVOKE) {
            clipForgetObject(clip, incoming->device, incoming->epoch);
            AcquireSRWLockExclusive(&clip->lock);
            ClipProgress* progress = &clip->progress[incoming->device];
            if (progress->active) {
                progress->active = FALSE;
                progress->error = ERROR_CONNECTION_ABORTED;
            }
            ReleaseSRWLockExclusive(&clip->lock);
            shareNotify(clip->root);
        } else if (incoming->kind == CL_READ)
            clipServeRead(clip, incoming);
        else if (incoming->kind == CL_TEXT || incoming->kind == CL_FILES) {
            free(clip->retry);
            clip->retry = NULL;
            clip->retryCount = 0;
            if (!clipApply(clip, incoming)) {
                clip->retry = incoming;
                incoming = NULL;
                SetTimer(window, 2, 100, NULL);
            }
        }
        free(incoming);
        return 0;
    }
    return DefWindowProcW(window, message, w, l);
}
static DWORD WINAPI clipWorker(void* parameter)
{
    ClipShare* clip = parameter;
    if (clip->desktop)
        SetThreadDesktop(clip->desktop);
    HRESULT initialized = OleInitialize(NULL);
    if (SUCCEEDED(initialized)) {
        WNDCLASSW type = { .lpfnWndProc = clipWindowProc,
            .hInstance = GetModuleHandleW(NULL),
            .lpszClassName = L"SystemTransparency.Clipboard" };
        RegisterClassW(&type);
        HWND window = CreateWindowW(type.lpszClassName, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, NULL, type.hInstance, clip);
        AcquireSRWLockExclusive(&clip->lock);
        clip->window = window;
        ReleaseSRWLockExclusive(&clip->lock);
        if (window && clip->enabled) {
            clip->baseline = GetClipboardSequenceNumber();
            clip->observed = clip->baseline;
            AddClipboardFormatListener(window);
        }
        SetEvent(clip->ready);
        while (window && !clip->closing) {
            DWORD result = MsgWaitForMultipleObjects(1, &clip->root->stop, FALSE, INFINITE, QS_ALLINPUT);
            if (result == WAIT_OBJECT_0)
                break;
            MSG message;
            while (PeekMessageW(&message, NULL, 0, 0, PM_REMOVE)) {
                if (message.message == WM_QUIT) {
                    clip->closing = TRUE;
                    break;
                }
                TranslateMessage(&message);
                DispatchMessageW(&message);
            }
        }
        AcquireSRWLockExclusive(&clip->lock);
        clip->window = NULL;
        ReleaseSRWLockExclusive(&clip->lock);
        if (window) {
            RemoveClipboardFormatListener(window);
            clipForgetObject(clip, 0, 0);
            MSG message;
            while (PeekMessageW(&message, window, CL_MESSAGE, CL_MESSAGE, PM_REMOVE))
                free((void*)message.lParam);
            DestroyWindow(window);
        }
        OleUninitialize();
    } else
        SetEvent(clip->ready);
    shareReleaseReference(clip->root);
    return 0;
}
static ClipShare* clipCreate(InputShare* root)
{
#ifdef SHARE_NO_CLIPBOARD
    (void)root;
    return NULL;
#else
    ClipShare* clip = calloc(1, sizeof(*clip));
    if (!clip)
        return NULL;
    clip->root = root;
    clip->nextId = (LONG)(GetTickCount() ^ GetCurrentProcessId());
    clip->ready = CreateEventW(NULL, TRUE, FALSE, NULL);
    clip->response = CreateEventW(NULL, TRUE, FALSE, NULL);
    clip->fileWake = CreateEventW(NULL, FALSE, FALSE, NULL);
    clip->marker = RegisterClipboardFormatW(L"SystemTransparency.RemoteClipboard");
    clip->descriptor = RegisterClipboardFormatW(L"FileGroupDescriptorW");
    clip->contents = RegisterClipboardFormatW(L"FileContents");
    clip->effect = RegisterClipboardFormatW(L"Preferred DropEffect");
    clip->performed = RegisterClipboardFormatW(L"Performed DropEffect");
    clip->pasteSucceeded = RegisterClipboardFormatW(L"Paste Succeeded");
    if (!clip->ready || !clip->response || !clip->fileWake) {
        if (clip->ready)
            CloseHandle(clip->ready);
        if (clip->response)
            CloseHandle(clip->response);
        if (clip->fileWake)
            CloseHandle(clip->fileWake);
        free(clip);
        return NULL;
    }
    return clip;
#endif
}
static BOOL clipAvailable(InputShare* root)
{
    ClipShare* clip = root ? root->clipboard : NULL;
    if (!clip || !clip->thread || !clip->fileThread || clip->closing
        || WaitForSingleObject(clip->ready, 2000) != WAIT_OBJECT_0)
        return FALSE;
    AcquireSRWLockShared(&clip->lock);
    BOOL available = clip->window != NULL;
    ReleaseSRWLockShared(&clip->lock);
    return available;
}
static void clipEnable(InputShare* root, BOOL enabled)
{
    ClipShare* clip = root->clipboard;
    if (!clip)
        return;
    clip->enabled = enabled;
    if (enabled && !clip->thread) {
        clip->desktop = GetThreadDesktop(GetCurrentThreadId());
        InterlockedIncrement(&root->references);
        clip->thread = CreateThread(NULL, 0, clipWorker, clip, 0, NULL);
        if (!clip->thread)
            shareReleaseReference(root);
        InterlockedIncrement(&root->references);
        clip->fileThread = CreateThread(NULL, 0, clipFileWorker, clip, 0, NULL);
        if (!clip->fileThread)
            shareReleaseReference(root);
    } else
        clipEvent(clip, CL_LOCAL_ENABLE, 0, 0);
    if (!enabled)
        for (int device = 1; device < 4; device++) {
            clipResponseError(clip, device, 0, 0, ERROR_CANCELLED);
        }
}
static void clipStop(InputShare* root)
{
    ClipShare* clip = root->clipboard;
    if (!clip)
        return;
    InterlockedExchange(&clip->closing, TRUE);
    SetEvent(clip->fileWake);
    AcquireSRWLockExclusive(&clip->lock);
    if (clip->pending.waiting) {
        clip->pending.error = ERROR_CANCELLED;
        clip->pending.waiting = FALSE;
        SetEvent(clip->response);
    }
    ReleaseSRWLockExclusive(&clip->lock);
    ULONGLONG until = GetTickCount64() + 3000;
    if (clip->thread)
        WaitForSingleObject(clip->thread, 3000);
    if (clip->fileThread) {
        ULONGLONG now = GetTickCount64();
        WaitForSingleObject(clip->fileThread, (DWORD)(now < until ? until - now : 0));
    }
}
static void clipFree(InputShare* root)
{
    ClipShare* clip = root->clipboard;
    if (!clip)
        return;
    for (unsigned i = 0; i < 4; i++)
        clipOfferFree(clip->offers[i]);
    while (clip->readsHead) {
        ClipMessage* next = clip->readsHead->next;
        free(clip->readsHead);
        clip->readsHead = next;
    }
    free(clip->retry);
    if (clip->thread)
        CloseHandle(clip->thread);
    if (clip->fileThread)
        CloseHandle(clip->fileThread);
    CloseHandle(clip->fileWake);
    CloseHandle(clip->ready);
    CloseHandle(clip->response);
    free(clip);
}
