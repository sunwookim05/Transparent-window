/* C implementations of the standard OLE virtual-file clipboard interfaces. */
#include <shldisp.h>
#include <stddef.h>
static const GUID clipUnknownId = { 0, 0, 0, { 0xc0, 0, 0, 0, 0, 0, 0, 0x46 } };
static const GUID clipDataId = { 0x10e, 0, 0, { 0xc0, 0, 0, 0, 0, 0, 0, 0x46 } };
static const GUID clipEnumId = { 0x103, 0, 0, { 0xc0, 0, 0, 0, 0, 0, 0, 0x46 } };
static const GUID clipStreamId = { 0xc, 0, 0, { 0xc0, 0, 0, 0, 0, 0, 0, 0x46 } };
static const GUID clipSequentialId = { 0x0c733a30, 0x2a1c, 0x11ce, { 0xad, 0xe5, 0, 0xaa, 0, 0x44, 0x77, 0x3d } };
static const GUID clipAsyncId = { 0x3d8b0590, 0xf691, 0x11d2, { 0x8e, 0xa9, 0, 0x60, 0x97, 0xdf, 0x5b, 0xd4 } };
static BOOL clipGuid(REFIID first, const GUID* second) { return !memcmp(first, second, sizeof(GUID)); }
struct ClipObject {
    IDataObject data;
    IDataObjectAsyncCapability async;
    volatile LONG references;
    ClipShare* clip;
    int device;
    DWORD epoch, offer, count;
    BOOL asyncMode, inOperation;
    FILEDESCRIPTORW files[];
};
typedef struct {
    IStream stream;
    volatile LONG references;
    ClipObject* object;
    DWORD index, id, cancel;
    ULONGLONG position;
} ClipStream;
typedef struct {
    IEnumFORMATETC enumerator;
    volatile LONG references;
    ULONG position, count;
    FORMATETC formats[4];
} ClipEnum;
static ULONG STDMETHODCALLTYPE clipObjectAddRef(IDataObject* data)
{
    return (ULONG)InterlockedIncrement(&((ClipObject*)data)->references);
}
static ULONG STDMETHODCALLTYPE clipObjectRelease(IDataObject* data)
{
    ClipObject* object = (ClipObject*)data;
    LONG count = InterlockedDecrement(&object->references);
    if (!count) {
        InputShare* root = object->clip->root;
        free(object);
        shareReleaseReference(root);
    }
    return (ULONG)count;
}
static HRESULT STDMETHODCALLTYPE clipObjectQuery(IDataObject* data, REFIID iid, void** out)
{
    if (!out)
        return E_POINTER;
    *out = NULL;
    ClipObject* object = (ClipObject*)data;
    if (clipGuid(iid, &clipUnknownId) || clipGuid(iid, &clipDataId))
        *out = data;
    else if (clipGuid(iid, &clipAsyncId))
        *out = &object->async;
    else
        return E_NOINTERFACE;
    clipObjectAddRef(data);
    return S_OK;
}
static HRESULT clipReadRemote(ClipStream* stream, void* bytes, DWORD count, DWORD* read)
{
    ClipObject* object = stream->object;
    ClipShare* clip = object->clip;
    DWORD epoch = 0;
    *read = 0;
    if (!count)
        return S_OK;
    if (clip->closing || !clipPeer(clip, object->device, 2, &epoch) || epoch != object->epoch)
        return HRESULT_FROM_WIN32(ERROR_CONNECTION_ABORTED);
    AcquireSRWLockExclusive(&clip->readLock);
    DWORD requestId = clipId(clip),
          request[]
        = { object->offer, stream->index, stream->id, count, (DWORD)stream->position, (DWORD)(stream->position >> 32) };
    ResetEvent(clip->response);
    AcquireSRWLockExclusive(&clip->lock);
    if (clip->cancelSerial[object->device] != stream->cancel) {
        ReleaseSRWLockExclusive(&clip->lock);
        ReleaseSRWLockExclusive(&clip->readLock);
        return HRESULT_FROM_WIN32(ERROR_CANCELLED);
    }
    clip->pending.waiting = TRUE;
    clip->pending.device = object->device;
    clip->pending.epoch = epoch;
    clip->pending.id = requestId;
    clip->pending.stream = stream->id;
    clip->pending.bytes = bytes;
    clip->pending.capacity = count;
    clip->pending.length = 0;
    clip->pending.error = ERROR_IO_PENDING;
    ReleaseSRWLockExclusive(&clip->lock);
    if (!clipSend(clip, object->device, epoch, CL_READ, requestId, request, sizeof(request)))
        clipResponseError(clip, object->device, epoch, stream->id, ERROR_CONNECTION_ABORTED);
    ULONGLONG deadline = GetTickCount64() + 15000;
    while (WaitForSingleObject(clip->response, 100) == WAIT_TIMEOUT) {
        AcquireSRWLockShared(&clip->lock);
        BOOL cancelled = clip->cancelSerial[object->device] != stream->cancel;
        ReleaseSRWLockShared(&clip->lock);
        DWORD currentEpoch = 0;
        if (cancelled || clip->closing || !clipPeer(clip, object->device, 2, &currentEpoch) || currentEpoch != epoch
            || GetTickCount64() >= deadline) {
            clipResponseError(
                clip, object->device, epoch, stream->id, cancelled || clip->closing ? ERROR_CANCELLED : ERROR_TIMEOUT);
            break;
        }
    }
    AcquireSRWLockExclusive(&clip->lock);
    DWORD error = clip->pending.error;
    *read = clip->pending.length;
    clip->pending.waiting = FALSE;
    clip->pending.bytes = NULL;
    ReleaseSRWLockExclusive(&clip->lock);
    ReleaseSRWLockExclusive(&clip->readLock);
    return error ? HRESULT_FROM_WIN32(error) : S_OK;
}
static ULONG STDMETHODCALLTYPE clipStreamAddRef(IStream* data)
{
    return (ULONG)InterlockedIncrement(&((ClipStream*)data)->references);
}
static ULONG STDMETHODCALLTYPE clipStreamRelease(IStream* data)
{
    ClipStream* stream = (ClipStream*)data;
    LONG count = InterlockedDecrement(&stream->references);
    if (!count) {
        clipObjectRelease(&stream->object->data);
        free(stream);
    }
    return (ULONG)count;
}
static HRESULT STDMETHODCALLTYPE clipStreamQuery(IStream* data, REFIID iid, void** out)
{
    if (!out)
        return E_POINTER;
    *out = NULL;
    if (!clipGuid(iid, &clipUnknownId) && !clipGuid(iid, &clipStreamId) && !clipGuid(iid, &clipSequentialId))
        return E_NOINTERFACE;
    *out = data;
    clipStreamAddRef(data);
    return S_OK;
}
static ULONGLONG clipStreamSize(ClipStream* stream)
{
    FILEDESCRIPTORW* file = &stream->object->files[stream->index];
    return (ULONGLONG)file->nFileSizeLow | ((ULONGLONG)file->nFileSizeHigh << 32);
}
static HRESULT STDMETHODCALLTYPE clipStreamRead(IStream* data, void* buffer, ULONG count, ULONG* fetched)
{
    ClipStream* stream = (ClipStream*)data;
    ULONG done = 0;
    HRESULT result = S_OK;
    if (fetched)
        *fetched = 0;
    if (count && !buffer)
        return STG_E_INVALIDPOINTER;
    ULONGLONG size = clipStreamSize(stream);
    while (done < count && stream->position < size) {
        DWORD read = 0, wanted = (DWORD)min((ULONGLONG)min(CL_READ_SIZE, count - done), size - stream->position);
        result = clipReadRemote(stream, (BYTE*)buffer + done, wanted, &read);
        if (FAILED(result))
            break;
        if (read != wanted) {
            result = STG_E_READFAULT;
            break;
        }
        stream->position += read;
        done += read;
        clipProgressSet(stream->object->clip, stream->object->device, stream->id,
            stream->object->files[stream->index].cFileName, stream->position, size, 0, stream->position < size, read);
    }
    if (fetched)
        *fetched = done;
    if (FAILED(result))
        clipProgressSet(stream->object->clip, stream->object->device, stream->id,
            stream->object->files[stream->index].cFileName, stream->position, size, (DWORD)HRESULT_CODE(result), FALSE,
            0);
    return FAILED(result) ? result : done == count ? S_OK : S_FALSE;
}
static HRESULT STDMETHODCALLTYPE clipStreamWrite(IStream* data, const void* bytes, ULONG count, ULONG* written)
{
    (void)data;
    (void)bytes;
    (void)count;
    if (written)
        *written = 0;
    return STG_E_ACCESSDENIED;
}
static HRESULT STDMETHODCALLTYPE clipStreamSeek(
    IStream* data, LARGE_INTEGER move, DWORD origin, ULARGE_INTEGER* position)
{
    ClipStream* stream = (ClipStream*)data;
    ULONGLONG base = origin == STREAM_SEEK_SET ? 0
        : origin == STREAM_SEEK_CUR            ? stream->position
                                               : clipStreamSize(stream);
    if (origin > STREAM_SEEK_END || (move.QuadPart < 0 && (ULONGLONG)(-(move.QuadPart + 1)) + 1 > base)
        || (move.QuadPart > 0 && (ULONGLONG)move.QuadPart > 0x7fffffffffffffffULL - base))
        return STG_E_INVALIDFUNCTION;
    stream->position
        = move.QuadPart < 0 ? base - ((ULONGLONG)(-(move.QuadPart + 1)) + 1) : base + (ULONGLONG)move.QuadPart;
    if (position)
        position->QuadPart = stream->position;
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE clipStreamSetSize(IStream* data, ULARGE_INTEGER size)
{
    (void)data;
    (void)size;
    return STG_E_ACCESSDENIED;
}
static HRESULT STDMETHODCALLTYPE clipStreamCopy(
    IStream* data, IStream* target, ULARGE_INTEGER count, ULARGE_INTEGER* readTotal, ULARGE_INTEGER* writtenTotal)
{
    ULONGLONG read = 0, written = 0;
    HRESULT result = S_OK;
    BYTE bytes[CL_READ_SIZE];
    if (readTotal)
        readTotal->QuadPart = 0;
    if (writtenTotal)
        writtenTotal->QuadPart = 0;
    if (!target)
        return STG_E_INVALIDPOINTER;
    while (read < count.QuadPart) {
        ULONG fetched = 0, sent = 0;
        result = clipStreamRead(data, bytes, (ULONG)min((ULONGLONG)sizeof(bytes), count.QuadPart - read), &fetched);
        read += fetched;
        if (fetched) {
            HRESULT out = target->lpVtbl->Write(target, bytes, fetched, &sent);
            written += sent;
            if (FAILED(out) || sent != fetched) {
                result = FAILED(out) ? out : STG_E_WRITEFAULT;
                break;
            }
        }
        if (result != S_OK)
            break;
    }
    if (readTotal)
        readTotal->QuadPart = read;
    if (writtenTotal)
        writtenTotal->QuadPart = written;
    return result;
}
static HRESULT STDMETHODCALLTYPE clipStreamCommit(IStream* data, DWORD flags)
{
    (void)data;
    (void)flags;
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE clipStreamRevert(IStream* data)
{
    (void)data;
    return STG_E_INVALIDFUNCTION;
}
static HRESULT STDMETHODCALLTYPE clipStreamRegion(IStream* data, ULARGE_INTEGER offset, ULARGE_INTEGER size, DWORD type)
{
    (void)data;
    (void)offset;
    (void)size;
    (void)type;
    return STG_E_INVALIDFUNCTION;
}
static HRESULT STDMETHODCALLTYPE clipStreamStat(IStream* data, STATSTG* stat, DWORD flags)
{
    if (!stat)
        return STG_E_INVALIDPOINTER;
    memset(stat, 0, sizeof(*stat));
    ClipStream* stream = (ClipStream*)data;
    stat->type = STGTY_STREAM;
    stat->cbSize.QuadPart = clipStreamSize(stream);
    stat->grfMode = STGM_READ;
    stat->mtime = stream->object->files[stream->index].ftLastWriteTime;
    if (!(flags & STATFLAG_NONAME)) {
        const WCHAR* name = stream->object->files[stream->index].cFileName;
        size_t bytes = (wcslen(name) + 1) * sizeof(WCHAR);
        stat->pwcsName = CoTaskMemAlloc(bytes);
        if (!stat->pwcsName)
            return E_OUTOFMEMORY;
        memcpy(stat->pwcsName, name, bytes);
    }
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE clipStreamClone(IStream* data, IStream** copy);
static IStreamVtbl clipStreamVtable = { clipStreamQuery, clipStreamAddRef, clipStreamRelease, clipStreamRead,
    clipStreamWrite, clipStreamSeek, clipStreamSetSize, clipStreamCopy, clipStreamCommit, clipStreamRevert,
    clipStreamRegion, clipStreamRegion, clipStreamStat, clipStreamClone };
static ClipStream* clipStreamCreate(ClipObject* object, DWORD index)
{
    ClipStream* stream = calloc(1, sizeof(*stream));
    if (!stream)
        return NULL;
    stream->stream.lpVtbl = &clipStreamVtable;
    stream->references = 1;
    stream->object = object;
    stream->index = index;
    stream->id = clipId(object->clip);
    AcquireSRWLockShared(&object->clip->lock);
    stream->cancel = object->clip->cancelSerial[object->device];
    ReleaseSRWLockShared(&object->clip->lock);
    clipObjectAddRef(&object->data);
    return stream;
}
static HRESULT STDMETHODCALLTYPE clipStreamClone(IStream* data, IStream** copy)
{
    if (!copy)
        return E_POINTER;
    *copy = NULL;
    ClipStream* original = (ClipStream*)data;
    ClipStream* clone = clipStreamCreate(original->object, original->index);
    if (!clone)
        return E_OUTOFMEMORY;
    clone->position = original->position;
    clone->cancel = original->cancel;
    *copy = &clone->stream;
    return S_OK;
}
static ULONG STDMETHODCALLTYPE clipEnumAddRef(IEnumFORMATETC* data)
{
    return (ULONG)InterlockedIncrement(&((ClipEnum*)data)->references);
}
static ULONG STDMETHODCALLTYPE clipEnumRelease(IEnumFORMATETC* data)
{
    ClipEnum* list = (ClipEnum*)data;
    LONG count = InterlockedDecrement(&list->references);
    if (!count)
        free(list);
    return (ULONG)count;
}
static HRESULT STDMETHODCALLTYPE clipEnumQuery(IEnumFORMATETC* data, REFIID iid, void** out)
{
    if (!out)
        return E_POINTER;
    *out = NULL;
    if (!clipGuid(iid, &clipUnknownId) && !clipGuid(iid, &clipEnumId))
        return E_NOINTERFACE;
    *out = data;
    clipEnumAddRef(data);
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE clipEnumNext(IEnumFORMATETC* data, ULONG count, FORMATETC* values, ULONG* fetched)
{
    ClipEnum* list = (ClipEnum*)data;
    if (!values || (!fetched && count != 1))
        return E_POINTER;
    ULONG done = 0;
    while (done < count && list->position < list->count)
        values[done++] = list->formats[list->position++];
    if (fetched)
        *fetched = done;
    return done == count ? S_OK : S_FALSE;
}
static HRESULT STDMETHODCALLTYPE clipEnumSkip(IEnumFORMATETC* data, ULONG count)
{
    ClipEnum* list = (ClipEnum*)data;
    ULONG skipped = min(count, list->count - list->position);
    list->position += skipped;
    return skipped == count ? S_OK : S_FALSE;
}
static HRESULT STDMETHODCALLTYPE clipEnumReset(IEnumFORMATETC* data)
{
    ((ClipEnum*)data)->position = 0;
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE clipEnumClone(IEnumFORMATETC* data, IEnumFORMATETC** copy)
{
    if (!copy)
        return E_POINTER;
    *copy = NULL;
    ClipEnum* clone = malloc(sizeof(*clone));
    if (!clone)
        return E_OUTOFMEMORY;
    *clone = *(ClipEnum*)data;
    clone->references = 1;
    *copy = &clone->enumerator;
    return S_OK;
}
static IEnumFORMATETCVtbl clipEnumVtable
    = { clipEnumQuery, clipEnumAddRef, clipEnumRelease, clipEnumNext, clipEnumSkip, clipEnumReset, clipEnumClone };
static HRESULT STDMETHODCALLTYPE clipObjectHas(IDataObject* data, FORMATETC* format)
{
    if (!format)
        return E_POINTER;
    ClipObject* object = (ClipObject*)data;
    ClipShare* clip = object->clip;
    if (format->dwAspect != DVASPECT_CONTENT)
        return DV_E_DVASPECT;
    if (format->ptd)
        return DV_E_DVTARGETDEVICE;
    if (format->cfFormat == clip->contents) {
        if (format->lindex < 0 || (DWORD)format->lindex >= object->count
            || (object->files[format->lindex].dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
            return DV_E_LINDEX;
        return format->tymed & TYMED_ISTREAM ? S_OK : DV_E_TYMED;
    }
    if (format->cfFormat != clip->descriptor && format->cfFormat != clip->effect && format->cfFormat != clip->marker)
        return DV_E_FORMATETC;
    if (format->lindex != -1)
        return DV_E_LINDEX;
    return format->tymed & TYMED_HGLOBAL ? S_OK : DV_E_TYMED;
}
static HRESULT STDMETHODCALLTYPE clipObjectGet(IDataObject* data, FORMATETC* format, STGMEDIUM* medium)
{
    if (!medium)
        return E_POINTER;
    memset(medium, 0, sizeof(*medium));
    HRESULT result = clipObjectHas(data, format);
    if (FAILED(result))
        return result;
    ClipObject* object = (ClipObject*)data;
    ClipShare* clip = object->clip;
    if (clip->closing)
        return STG_E_REVERTED;
    if (format->cfFormat == clip->contents) {
        ClipStream* stream = clipStreamCreate(object, (DWORD)format->lindex);
        if (!stream)
            return E_OUTOFMEMORY;
        medium->tymed = TYMED_ISTREAM;
        medium->pstm = &stream->stream;
        return S_OK;
    }
    SIZE_T size = format->cfFormat == clip->descriptor ? sizeof(UINT) + (SIZE_T)object->count * sizeof(FILEDESCRIPTORW)
                                                       : sizeof(DWORD);
    HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, size);
    if (!memory)
        return E_OUTOFMEMORY;
    BYTE* bytes = GlobalLock(memory);
    if (!bytes) {
        GlobalFree(memory);
        return E_OUTOFMEMORY;
    }
    if (format->cfFormat == clip->descriptor) {
        memcpy(bytes, &object->count, sizeof(UINT));
        memcpy(bytes + sizeof(UINT), object->files, object->count * sizeof(FILEDESCRIPTORW));
    } else {
        DWORD value = format->cfFormat == clip->effect ? DROPEFFECT_COPY : 1;
        memcpy(bytes, &value, sizeof(value));
    }
    GlobalUnlock(memory);
    medium->tymed = TYMED_HGLOBAL;
    medium->hGlobal = memory;
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE clipObjectHere(IDataObject* data, FORMATETC* format, STGMEDIUM* medium)
{
    (void)data;
    (void)format;
    (void)medium;
    return DATA_E_FORMATETC;
}
static HRESULT STDMETHODCALLTYPE clipObjectCanonical(IDataObject* data, FORMATETC* in, FORMATETC* out)
{
    (void)data;
    if (!in || !out)
        return E_POINTER;
    *out = *in;
    out->ptd = NULL;
    return DATA_S_SAMEFORMATETC;
}
static HRESULT STDMETHODCALLTYPE clipObjectSet(IDataObject* data, FORMATETC* format, STGMEDIUM* medium, BOOL release)
{
    ClipObject* object = (ClipObject*)data;
    if (!format || !medium)
        return E_POINTER;
    if ((format->cfFormat != object->clip->performed && format->cfFormat != object->clip->pasteSucceeded)
        || medium->tymed != TYMED_HGLOBAL)
        return DV_E_FORMATETC;
    if (release)
        ReleaseStgMedium(medium);
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE clipObjectEnum(IDataObject* data, DWORD direction, IEnumFORMATETC** out)
{
    if (!out)
        return E_POINTER;
    *out = NULL;
    if (direction != DATADIR_GET)
        return E_NOTIMPL;
    ClipObject* object = (ClipObject*)data;
    ClipShare* clip = object->clip;
    ClipEnum* list = calloc(1, sizeof(*list));
    if (!list)
        return E_OUTOFMEMORY;
    list->enumerator.lpVtbl = &clipEnumVtable;
    list->references = 1;
    list->count = 4;
    list->formats[0] = (FORMATETC) { (CLIPFORMAT)clip->descriptor, NULL, DVASPECT_CONTENT, -1, TYMED_HGLOBAL };
    list->formats[1] = (FORMATETC) { (CLIPFORMAT)clip->contents, NULL, DVASPECT_CONTENT, -1, TYMED_ISTREAM };
    list->formats[2] = (FORMATETC) { (CLIPFORMAT)clip->effect, NULL, DVASPECT_CONTENT, -1, TYMED_HGLOBAL };
    list->formats[3] = (FORMATETC) { (CLIPFORMAT)clip->marker, NULL, DVASPECT_CONTENT, -1, TYMED_HGLOBAL };
    *out = &list->enumerator;
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE clipObjectAdvise(
    IDataObject* data, FORMATETC* format, DWORD flags, IAdviseSink* sink, DWORD* connection)
{
    (void)data;
    (void)format;
    (void)flags;
    (void)sink;
    if (connection)
        *connection = 0;
    return OLE_E_ADVISENOTSUPPORTED;
}
static HRESULT STDMETHODCALLTYPE clipObjectUnadvise(IDataObject* data, DWORD connection)
{
    (void)data;
    (void)connection;
    return OLE_E_ADVISENOTSUPPORTED;
}
static HRESULT STDMETHODCALLTYPE clipObjectEnumAdvise(IDataObject* data, IEnumSTATDATA** out)
{
    (void)data;
    if (out)
        *out = NULL;
    return OLE_E_ADVISENOTSUPPORTED;
}
static IDataObjectVtbl clipObjectVtable = { clipObjectQuery, clipObjectAddRef, clipObjectRelease, clipObjectGet,
    clipObjectHere, clipObjectHas, clipObjectCanonical, clipObjectSet, clipObjectEnum, clipObjectAdvise,
    clipObjectUnadvise, clipObjectEnumAdvise };
static ClipObject* clipAsyncObject(IDataObjectAsyncCapability* async)
{
    return (ClipObject*)((BYTE*)async - offsetof(ClipObject, async));
}
static HRESULT STDMETHODCALLTYPE clipAsyncQuery(IDataObjectAsyncCapability* data, REFIID iid, void** out)
{
    return clipObjectQuery(&clipAsyncObject(data)->data, iid, out);
}
static ULONG STDMETHODCALLTYPE clipAsyncAddRef(IDataObjectAsyncCapability* data)
{
    return clipObjectAddRef(&clipAsyncObject(data)->data);
}
static ULONG STDMETHODCALLTYPE clipAsyncRelease(IDataObjectAsyncCapability* data)
{
    return clipObjectRelease(&clipAsyncObject(data)->data);
}
static HRESULT STDMETHODCALLTYPE clipAsyncSet(IDataObjectAsyncCapability* data, BOOL enabled)
{
    clipAsyncObject(data)->asyncMode = enabled;
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE clipAsyncGet(IDataObjectAsyncCapability* data, BOOL* enabled)
{
    if (!enabled)
        return E_POINTER;
    *enabled = clipAsyncObject(data)->asyncMode;
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE clipAsyncStart(IDataObjectAsyncCapability* data, IBindCtx* context)
{
    (void)context;
    clipAsyncObject(data)->inOperation = TRUE;
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE clipAsyncIn(IDataObjectAsyncCapability* data, BOOL* active)
{
    if (!active)
        return E_POINTER;
    *active = clipAsyncObject(data)->inOperation;
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE clipAsyncEnd(
    IDataObjectAsyncCapability* data, HRESULT result, IBindCtx* context, DWORD effects)
{
    (void)context;
    (void)effects;
    ClipObject* object = clipAsyncObject(data);
    object->inOperation = FALSE;
    if (FAILED(result)) {
        AcquireSRWLockExclusive(&object->clip->lock);
        object->clip->progress[object->device].active = FALSE;
        object->clip->progress[object->device].error = HRESULT_CODE(result);
        ReleaseSRWLockExclusive(&object->clip->lock);
        shareNotify(object->clip->root);
    }
    return S_OK;
}
static IDataObjectAsyncCapabilityVtbl clipAsyncVtable = { clipAsyncQuery, clipAsyncAddRef, clipAsyncRelease,
    clipAsyncSet, clipAsyncGet, clipAsyncStart, clipAsyncIn, clipAsyncEnd };
static ClipObject* clipObjectCreate(ClipShare* clip, ClipMessage* message)
{
    if (message->length < sizeof(DWORD))
        return NULL;
    DWORD count;
    memcpy(&count, message->data, sizeof(count));
    if (!count || count > CL_MAX_ITEMS || message->length != sizeof(DWORD) + count * sizeof(FILEDESCRIPTORW))
        return NULL;
    ClipObject* object = calloc(1, sizeof(*object) + (size_t)count * sizeof(FILEDESCRIPTORW));
    if (!object)
        return NULL;
    object->data.lpVtbl = &clipObjectVtable;
    object->async.lpVtbl = &clipAsyncVtable;
    object->references = 1;
    object->clip = clip;
    object->device = message->device;
    object->epoch = message->epoch;
    object->offer = message->id;
    object->count = count;
    object->asyncMode = TRUE;
    memcpy(object->files, message->data + sizeof(DWORD), (size_t)count * sizeof(FILEDESCRIPTORW));
    for (DWORD i = 0; i < count; i++) {
        FILEDESCRIPTORW* file = &object->files[i];
        if (!clipRelativeName(file->cFileName) || file->nFileSizeHigh > 0x7fffffffu
            || (file->dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) {
            free(object);
            return NULL;
        }
        file->dwFlags = FD_ATTRIBUTES | FD_FILESIZE | FD_WRITESTIME | FD_PROGRESSUI | FD_UNICODE;
        file->dwFileAttributes &= FILE_ATTRIBUTE_READONLY | FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM
            | FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_ARCHIVE | FILE_ATTRIBUTE_NORMAL;
        if (file->dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
            file->nFileSizeHigh = file->nFileSizeLow = 0;
        for (DWORD j = 0; j < i; j++)
            if (!lstrcmpiW(file->cFileName, object->files[j].cFileName)) {
                free(object);
                return NULL;
            }
        for (WCHAR* slash = wcschr(file->cFileName, L'\\'); slash; slash = wcschr(slash + 1, L'\\')) {
            size_t length = (size_t)(slash - file->cFileName);
            BOOL parent = FALSE;
            for (DWORD j = 0; j < i; j++)
                if ((object->files[j].dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
                    && wcslen(object->files[j].cFileName) == length
                    && !_wcsnicmp(object->files[j].cFileName, file->cFileName, length))
                    parent = TRUE;
            if (!parent) {
                free(object);
                return NULL;
            }
        }
    }
    InterlockedIncrement(&clip->root->references);
    return object;
}
static void clipForgetObject(ClipShare* clip, int device, DWORD epoch)
{
    ClipObject* object = clip->object;
    if (!object || (device && object->device != device) || (epoch && object->epoch != epoch))
        return;
    if (OleIsCurrentClipboard(&object->data) == S_OK)
        OleSetClipboard(NULL);
    clip->object = NULL;
    clipObjectRelease(&object->data);
}
static BOOL clipApply(ClipShare* clip, ClipMessage* message)
{
    DWORD epoch = 0, flag = message->kind == CL_TEXT ? 1 : 2;
    if (!clipPeer(clip, message->device, flag, &epoch) || epoch != message->epoch)
        return TRUE;
    if (message->kind == CL_TEXT) {
        if (message->length < 2 || message->length > CL_TEXT_LIMIT || message->length % 2)
            return TRUE;
        const WCHAR* text = (const WCHAR*)message->data;
        if (wcsnlen(text, message->length / 2) != message->length / 2 - 1)
            return TRUE;
        HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, message->length),
                marker = GlobalAlloc(GMEM_MOVEABLE, sizeof(DWORD));
        if (!memory || !marker) {
            if (memory)
                GlobalFree(memory);
            if (marker)
                GlobalFree(marker);
            return TRUE;
        }
        void* target = GlobalLock(memory);
        if (!target) {
            GlobalFree(memory);
            GlobalFree(marker);
            return TRUE;
        }
        memcpy(target, text, message->length);
        GlobalUnlock(memory);
        DWORD* tag = GlobalLock(marker);
        if (!tag) {
            GlobalFree(memory);
            GlobalFree(marker);
            return TRUE;
        }
        *tag = 1;
        GlobalUnlock(marker);
        if (!OpenClipboard(clip->window)) {
            GlobalFree(memory);
            GlobalFree(marker);
            return FALSE;
        }
        BOOL emptied = EmptyClipboard();
        if (!emptied || !SetClipboardData(CF_UNICODETEXT, memory))
            GlobalFree(memory);
        if (!emptied || !SetClipboardData(clip->marker, marker))
            GlobalFree(marker);
        CloseClipboard();
        clip->observed = GetClipboardSequenceNumber();
        InterlockedIncrement(&clip->receivedText);
        if (clip->object) {
            ClipObject* old = clip->object;
            clip->object = NULL;
            clipObjectRelease(&old->data);
        }
        return TRUE;
    }
    ClipObject* object = clipObjectCreate(clip, message);
    if (!object) {
        clipProgressSet(clip, message->device, 0, L"Files", 0, 0, ERROR_INVALID_DATA, FALSE, 0);
        return TRUE;
    }
    HRESULT result = OleSetClipboard(&object->data);
    if (FAILED(result)) {
        clipObjectRelease(&object->data);
        return FALSE;
    }
    if (clip->object)
        clipObjectRelease(&clip->object->data);
    clip->object = object;
    clip->observed = GetClipboardSequenceNumber();
    InterlockedIncrement(&clip->receivedOffers);
    return TRUE;
}
