/* Minimal C ABI calls for the documented WinRT media interfaces (Windows SDK
 * 10.0.22621). Loaded at runtime so old Windows keeps ordinary audio sharing. */
#include <roapi.h>
#include <wincodec.h>
#define MEDIA_CALL(o, slot, type) ((type)(*(void***)(o))[slot])
typedef HRESULT(STDMETHODCALLTYPE* MediaObjectGet)(void*, void**);
typedef HRESULT(STDMETHODCALLTYPE* MediaIntGet)(void*, int*);
typedef HRESULT(STDMETHODCALLTYPE* MediaIntPut)(void*, int);
typedef HRESULT(STDMETHODCALLTYPE* MediaBoolGet)(void*, BYTE*);
typedef HRESULT(STDMETHODCALLTYPE* MediaBoolPut)(void*, BYTE);
typedef HRESULT(STDMETHODCALLTYPE* MediaStringGet)(void*, HSTRING*);
typedef HRESULT(STDMETHODCALLTYPE* MediaStringPut)(void*, HSTRING);
typedef HRESULT(STDMETHODCALLTYPE* MediaObjectPut)(void*, void*);
typedef HRESULT(STDMETHODCALLTYPE* MediaTimeGet)(void*, LONGLONG*);
typedef HRESULT(STDMETHODCALLTYPE* MediaTimePut)(void*, LONGLONG);
typedef HRESULT(STDMETHODCALLTYPE* MediaDoubleGet)(void*, double*);
typedef HRESULT(STDMETHODCALLTYPE* MediaNoArgs)(void*);
typedef HRESULT(STDMETHODCALLTYPE* MediaForWindow)(void*, HWND, REFIID, void**);
typedef HRESULT(STDMETHODCALLTYPE* MediaAddEvent)(void*, void*, LONGLONG*);
typedef HRESULT(STDMETHODCALLTYPE* MediaRemoveEvent)(void*, LONGLONG);
typedef struct {
    HMODULE combase, shcore;
    HRESULT(WINAPI* initialize)(RO_INIT_TYPE);
    void(WINAPI* uninitialize)(void);
    HRESULT(WINAPI* string)(PCNZWCH, UINT32, HSTRING*);
    HRESULT(WINAPI* deleteString)(HSTRING);
    PCWSTR(WINAPI* rawString)(HSTRING, UINT32*);
    HRESULT(WINAPI* factory)(HSTRING, REFIID, void**);
    HRESULT(WINAPI* activate)(HSTRING, IInspectable**);
    HRESULT(WINAPI* toStream)(IUnknown*, REFIID, void**);
    HRESULT(WINAPI* fromStream)(IStream*, int, REFIID, void**);
} MediaWinRt;
static GUID mediaGuid(const WCHAR* text)
{
    GUID guid = { 0 };
    CLSIDFromString(text, &guid);
    return guid;
}
static void mediaRelease(void* object)
{
    if (object)
        ((IUnknown*)object)->lpVtbl->Release(object);
}
static HRESULT mediaQuery(void* object, const WCHAR* text, void** result)
{
    GUID guid = mediaGuid(text);
    return ((IUnknown*)object)->lpVtbl->QueryInterface(object, &guid, result);
}
static HRESULT mediaFactory(MediaWinRt* api, const WCHAR* name, const WCHAR* iid, void** out)
{
    HSTRING text = NULL;
    GUID guid = mediaGuid(iid);
    HRESULT result = api->string(name, (UINT32)wcslen(name), &text);
    if (SUCCEEDED(result))
        result = api->factory(text, &guid, out);
    api->deleteString(text);
    return result;
}
static HRESULT mediaActivate(MediaWinRt* api, const WCHAR* name, void** out)
{
    HSTRING text = NULL;
    HRESULT result = api->string(name, (UINT32)wcslen(name), &text);
    if (SUCCEEDED(result))
        result = api->activate(text, (IInspectable**)out);
    api->deleteString(text);
    return result;
}
static void mediaGetText(MediaWinRt* api, void* object, unsigned slot, WCHAR* text, unsigned capacity)
{
    HSTRING value = NULL;
    *text = 0;
    if (SUCCEEDED(MEDIA_CALL(object, slot, MediaStringGet)(object, &value))) {
        UINT32 length = 0;
        const WCHAR* raw = api->rawString(value, &length);
        length = min(length, capacity - 1);
        if (length && raw[length - 1] >= 0xd800 && raw[length - 1] <= 0xdbff)
            length--;
        if (length)
            memcpy(text, raw, length * sizeof(WCHAR));
        text[length] = 0;
    }
    api->deleteString(value);
}
static HRESULT mediaPutText(MediaWinRt* api, void* object, unsigned slot, const WCHAR* text)
{
    HSTRING value = NULL;
    HRESULT result = api->string(text, (UINT32)wcslen(text), &value);
    if (SUCCEEDED(result))
        result = MEDIA_CALL(object, slot, MediaStringPut)(object, value);
    api->deleteString(value);
    return result;
}
static HRESULT mediaAwait(MediaShare* media, void* operation, void* result)
{
    void* info = NULL;
    HRESULT status = mediaQuery(operation, L"{00000036-0000-0000-c000-000000000046}", &info);
    ULONGLONG until = GetTickCount64() + 2000;
    int state = 0;
    while (SUCCEEDED(status)) {
        status = MEDIA_CALL(info, 7, MediaIntGet)(info, &state);
        if (FAILED(status) || state)
            break;
        if (media->closing || GetTickCount64() >= until) {
            MEDIA_CALL(info, 9, MediaNoArgs)(info); /* IAsyncInfo.Cancel */
            status = HRESULT_FROM_WIN32(ERROR_TIMEOUT);
            break;
        }
        WaitForSingleObject(media->root->stop, 10);
    }
    if (SUCCEEDED(status))
        status = state == 1 ? MEDIA_CALL(operation, 8, MediaObjectGet)(operation, result) : E_ABORT;
    mediaRelease(info);
    return status;
}
static DWORD mediaImageHash(const BYTE* bytes, DWORD length)
{
    DWORD value = 2166136261u;
    for (DWORD i = 0; i < length; i++)
        value = (value ^ bytes[i]) * 16777619u;
    return length ? value ? value : 1 : 0;
}
static BOOL mediaCoverValid(IStream* stream)
{
    GUID cls = mediaGuid(L"{cacaf262-9370-4615-a13b-9f5539da4c0a}"),
         iid = mediaGuid(L"{ec5ec8a9-c395-4314-9c77-54d7a935ff70}");
    IWICImagingFactory* factory = NULL;
    IWICBitmapDecoder* decoder = NULL;
    IWICBitmapFrameDecode* frame = NULL;
    UINT width = 0, height = 0;
    HRESULT result = CoCreateInstance(&cls, NULL, CLSCTX_INPROC_SERVER, &iid, (void**)&factory);
    if (SUCCEEDED(result))
        result
            = factory->lpVtbl->CreateDecoderFromStream(factory, stream, NULL, WICDecodeMetadataCacheOnLoad, &decoder);
    if (SUCCEEDED(result))
        result = decoder->lpVtbl->GetFrame(decoder, 0, &frame);
    if (SUCCEEDED(result))
        result = frame->lpVtbl->GetSize(frame, &width, &height);
    mediaRelease(frame);
    mediaRelease(decoder);
    mediaRelease(factory);
    LARGE_INTEGER zero = { 0 };
    stream->lpVtbl->Seek(stream, zero, STREAM_SEEK_SET, NULL);
    return SUCCEEDED(result) && width && height && width <= 2048 && height <= 2048;
}
typedef struct MediaHandler MediaHandler;
typedef struct {
    HRESULT(STDMETHODCALLTYPE* query)(MediaHandler*, REFIID, void**);
    ULONG(STDMETHODCALLTYPE* add)(MediaHandler*);
    ULONG(STDMETHODCALLTYPE* release)(MediaHandler*);
    HRESULT(STDMETHODCALLTYPE* invoke)(MediaHandler*, void*, void*);
} MediaHandlerVtable;
struct MediaHandler {
    const MediaHandlerVtable* vtable;
    volatile LONG references, live, nonce;
    MediaShare* media;
    int device;
};
static ULONG STDMETHODCALLTYPE mediaHandlerAdd(MediaHandler* handler)
{
    return InterlockedIncrement(&handler->references);
}
static ULONG STDMETHODCALLTYPE mediaHandlerRelease(MediaHandler* handler)
{
    LONG refs = InterlockedDecrement(&handler->references);
    if (!refs) {
        InputShare* root = handler->media->root;
        free(handler);
        shareReleaseReference(root);
    }
    return (ULONG)refs;
}
static HRESULT STDMETHODCALLTYPE mediaHandlerQuery(MediaHandler* handler, REFIID iid, void** out)
{
    if (!out)
        return E_POINTER;
    *out = NULL;
    GUID unknown = mediaGuid(L"{00000000-0000-0000-c000-000000000046}"),
         agile = mediaGuid(L"{94ea2b94-e9cc-49e0-c0ff-ee64ca8f5b90}"),
         event = mediaGuid(L"{0557e996-7b23-5bae-aa81-ea0d671143a4}");
    if (memcmp(iid, &unknown, sizeof(GUID)) && memcmp(iid, &agile, sizeof(GUID)) && memcmp(iid, &event, sizeof(GUID)))
        return E_NOINTERFACE;
    *out = handler;
    mediaHandlerAdd(handler);
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE mediaHandlerInvoke(MediaHandler* handler, void* sender, void* args)
{
    (void)sender;
    int button = -1;
    if (handler->live && SUCCEEDED(MEDIA_CALL(args, 6, MediaIntGet)(args, &button)))
        mediaSendCommand(handler->media, handler->device, (DWORD)handler->nonce, (DWORD)button);
    return S_OK;
}
static const MediaHandlerVtable mediaHandlerVtable
    = { mediaHandlerQuery, mediaHandlerAdd, mediaHandlerRelease, mediaHandlerInvoke };
typedef struct {
    HWND window;
    void *controls, *updater;
    MediaHandler* handler;
    LONGLONG event;
    MediaWire previous;
    DWORD art;
} MediaPublisher;
typedef struct {
    MediaShare* owner;
    MediaWinRt api;
    BOOL initialized;
    void *manager, *session;
    WCHAR source[256];
    MediaPublisher publishers[4];
} MediaNative;
static void mediaNativeUnpublish(MediaNative* native, int device)
{
    MediaPublisher* publisher = &native->publishers[device];
    if (publisher->handler)
        InterlockedExchange(&publisher->handler->live, 0);
    if (publisher->controls) {
        MEDIA_CALL(publisher->controls, 11, MediaBoolPut)(publisher->controls, FALSE);
        MEDIA_CALL(publisher->controls, 7, MediaIntPut)(publisher->controls, 0);
        if (publisher->handler)
            MEDIA_CALL(publisher->controls, 33, MediaRemoveEvent)(publisher->controls, publisher->event);
    }
    if (publisher->updater) {
        MEDIA_CALL(publisher->updater, 16, MediaNoArgs)(publisher->updater);
        MEDIA_CALL(publisher->updater, 17, MediaNoArgs)(publisher->updater);
    }
    mediaRelease(publisher->updater);
    mediaRelease(publisher->controls);
    if (publisher->handler)
        mediaHandlerRelease(publisher->handler);
    if (publisher->window)
        DestroyWindow(publisher->window);
    memset(publisher, 0, sizeof(*publisher));
}
static void mediaNativeClose(void* context)
{
    MediaNative* native = context;
    if (!native)
        return;
    for (int device = 1; device < 4; device++)
        mediaNativeUnpublish(native, device);
    mediaRelease(native->session);
    mediaRelease(native->manager);
    if (native->initialized)
        native->api.uninitialize();
    if (native->api.shcore)
        FreeLibrary(native->api.shcore);
    if (native->api.combase)
        FreeLibrary(native->api.combase);
    free(native);
}
static HRESULT mediaNativeOpen(MediaShare* owner, void** out)
{
    MediaNative* native = calloc(1, sizeof(*native));
    if (!native)
        return E_OUTOFMEMORY;
    native->owner = owner;
    MediaWinRt* api = &native->api;
    api->combase = LoadLibraryExW(L"combase.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    api->shcore = LoadLibraryExW(L"shcore.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
#define MEDIA_LOAD(module, field, name)                                                                                \
    do {                                                                                                               \
        FARPROC proc = GetProcAddress(module, name);                                                                   \
        memcpy(&api->field, &proc, sizeof(proc));                                                                      \
    } while (0)
    if (api->combase) {
        MEDIA_LOAD(api->combase, initialize, "RoInitialize");
        MEDIA_LOAD(api->combase, uninitialize, "RoUninitialize");
        MEDIA_LOAD(api->combase, string, "WindowsCreateString");
        MEDIA_LOAD(api->combase, deleteString, "WindowsDeleteString");
        MEDIA_LOAD(api->combase, rawString, "WindowsGetStringRawBuffer");
        MEDIA_LOAD(api->combase, factory, "RoGetActivationFactory");
        MEDIA_LOAD(api->combase, activate, "RoActivateInstance");
    }
    if (api->shcore) {
        MEDIA_LOAD(api->shcore, toStream, "CreateStreamOverRandomAccessStream");
        MEDIA_LOAD(api->shcore, fromStream, "CreateRandomAccessStreamOverStream");
    }
#undef MEDIA_LOAD
    HRESULT result = HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED);
    if (api->initialize && api->uninitialize && api->string && api->deleteString && api->rawString && api->factory
        && api->activate && api->toStream && api->fromStream) {
        result = api->initialize(RO_INIT_MULTITHREADED);
        native->initialized = SUCCEEDED(result);
    }
    if (FAILED(result)) {
        mediaNativeClose(native);
        return result;
    }
    *out = native;
    return S_OK;
}
static void mediaNativeCover(MediaNative* native, void* properties, MediaData* data)
{
    void *reference = NULL, *operation = NULL, *random = NULL;
    IStream* stream = NULL;
    HRESULT result = MEDIA_CALL(properties, 15, MediaObjectGet)(properties, &reference);
    if (SUCCEEDED(result) && reference)
        result = MEDIA_CALL(reference, 6, MediaObjectGet)(reference, &operation);
    if (operation && SUCCEEDED(result))
        result = mediaAwait(native->owner, operation, &random);
    if (random && SUCCEEDED(result)) {
        GUID streamId = mediaGuid(L"{0000000c-0000-0000-c000-000000000046}");
        result = native->api.toStream(random, &streamId, (void**)&stream);
    }
    STATSTG info = { 0 };
    if (stream && SUCCEEDED(result) && SUCCEEDED(stream->lpVtbl->Stat(stream, &info, STATFLAG_NONAME))
        && info.cbSize.QuadPart && info.cbSize.QuadPart <= MEDIA_COVER_MAX && mediaCoverValid(stream)) {
        ULONG read = 0;
        if (SUCCEEDED(stream->lpVtbl->Read(stream, data->cover, (ULONG)info.cbSize.QuadPart, &read))
            && read == info.cbSize.QuadPart) {
            data->length = read;
            data->wire.art = mediaImageHash(data->cover, read);
        }
    }
    mediaRelease(stream);
    mediaRelease(random);
    mediaRelease(operation);
    mediaRelease(reference);
}
/* GSMTC.Position is a snapshot at LastUpdatedTime, not a running clock. */
static LONGLONG mediaTimelinePosition(
    LONGLONG start, LONGLONG end, LONGLONG position, LONGLONG updated, LONGLONG now, BOOL playing, double rate)
{
    if (start < 0 || end < start || end - start > 7LL * 24 * 3600 * 10000000 || position < start)
        return 0;
    LONGLONG duration = end - start, relative = min(position, end) - start;
    if (playing && updated > 0 && now > updated) {
        if (!isfinite(rate) || rate <= 0 || rate > 16)
            rate = 1;
        double advance = (double)(now - updated) * rate;
        LONGLONG remaining = duration - relative;
        relative += advance >= (double)remaining ? remaining : (LONGLONG)advance;
    }
    return relative;
}
static HRESULT mediaNativeRead(void* context, MediaData* data)
{
    MediaNative* native = context;
    memset(data, 0, sizeof(*data));
    if (!native->manager) {
        void *factory = NULL, *operation = NULL;
        HRESULT result
            = mediaFactory(&native->api, L"Windows.Media.Control.GlobalSystemMediaTransportControlsSessionManager",
                L"{2050c4ee-11a0-57de-aed7-c97c70338245}", &factory);
        if (SUCCEEDED(result))
            result = MEDIA_CALL(factory, 6, MediaObjectGet)(factory, &operation);
        if (SUCCEEDED(result))
            result = mediaAwait(native->owner, operation, &native->manager);
        mediaRelease(operation);
        mediaRelease(factory);
        if (FAILED(result))
            return result;
    }
    void *session = NULL, *operation = NULL, *properties = NULL, *playback = NULL, *controls = NULL, *timeline = NULL;
    HRESULT result = MEDIA_CALL(native->manager, 6, MediaObjectGet)(native->manager, &session);
    if (FAILED(result))
        return result;
    mediaRelease(native->session);
    native->session = NULL;
    native->source[0] = 0;
    if (!session)
        return S_OK;
    mediaGetText(&native->api, session, 6, data->wire.source, 256);
    WCHAR executable[32768];
    GetModuleFileNameW(NULL, executable, 32768);
    if (!lstrcmpiW(data->wire.source, executable) || wcsstr(data->wire.source, L"SystemTransparency")) {
        mediaRelease(session);
        return S_OK;
    }
    result = MEDIA_CALL(session, 7, MediaObjectGet)(session, &operation);
    if (SUCCEEDED(result))
        result = mediaAwait(native->owner, operation, &properties);
    if (SUCCEEDED(result) && properties) {
        mediaGetText(&native->api, properties, 6, data->wire.title, 512);
        mediaGetText(&native->api, properties, 7, data->wire.subtitle, 256);
        mediaGetText(&native->api, properties, 9, data->wire.artist, 256);
        mediaGetText(&native->api, properties, 10, data->wire.album, 256);
        mediaNativeCover(native, properties, data);
        if (SUCCEEDED(MEDIA_CALL(session, 9, MediaObjectGet)(session, &playback)) && playback) {
            int status = 0;
            MEDIA_CALL(playback, 7, MediaIntGet)(playback, &status);
            data->wire.status = status <= 1 ? (DWORD)status : (DWORD)(status - 1);
            if (SUCCEEDED(MEDIA_CALL(playback, 6, MediaObjectGet)(playback, &controls)) && controls) {
                const int slots[] = { 6, 7, 12, 13 }, buttons[] = { 0, 1, 6, 7 };
                for (int i = 0; i < 4; i++) {
                    BYTE enabled = FALSE;
                    if (SUCCEEDED(MEDIA_CALL(controls, slots[i], MediaBoolGet)(controls, &enabled)) && enabled)
                        data->wire.buttons |= 1u << buttons[i];
                }
            }
        }
        if (SUCCEEDED(MEDIA_CALL(session, 8, MediaObjectGet)(session, &timeline)) && timeline) {
            LONGLONG start = 0, end = 0, position = 0, updated = 0;
            MEDIA_CALL(timeline, 6, MediaTimeGet)(timeline, &start);
            MEDIA_CALL(timeline, 7, MediaTimeGet)(timeline, &end);
            MEDIA_CALL(timeline, 10, MediaTimeGet)(timeline, &position);
            MEDIA_CALL(timeline, 11, MediaTimeGet)(timeline, &updated);
            if (end >= start && start >= 0 && end - start <= 7LL * 24 * 3600 * 10000000) {
                double rate = 1;
                void* reference = NULL;
                if (playback && SUCCEEDED(MEDIA_CALL(playback, 10, MediaObjectGet)(playback, &reference)) && reference)
                    MEDIA_CALL(reference, 6, MediaDoubleGet)(reference, &rate);
                mediaRelease(reference);
                FILETIME time;
                GetSystemTimeAsFileTime(&time);
                ULARGE_INTEGER now = { .LowPart = time.dwLowDateTime, .HighPart = time.dwHighDateTime };
                data->wire.duration = end - start;
                data->wire.position = mediaTimelinePosition(
                    start, end, position, updated, (LONGLONG)now.QuadPart, data->wire.status == 3, rate);
            }
        }
        native->session = session;
        session = NULL;
        lstrcpynW(native->source, data->wire.source, 256);
    }
    mediaRelease(timeline);
    mediaRelease(controls);
    mediaRelease(playback);
    mediaRelease(properties);
    mediaRelease(operation);
    mediaRelease(session);
    return result;
}
static HRESULT mediaNativeCommand(void* context, DWORD button)
{
    MediaNative* native = context;
    if (!native->manager || !native->session)
        return E_ABORT;
    void *current = NULL, *operation = NULL;
    HRESULT result = MEDIA_CALL(native->manager, 6, MediaObjectGet)(native->manager, &current);
    WCHAR name[256] = { 0 };
    if (current)
        mediaGetText(&native->api, current, 6, name, 256);
    mediaRelease(current);
    if (FAILED(result) || !*name || wcscmp(name, native->source))
        return E_ABORT;
    int slot = button == 0 ? 10 : button == 1 ? 11 : button == 6 ? 16 : button == 7 ? 17 : -1;
    if (slot < 0)
        return E_INVALIDARG;
    result = MEDIA_CALL(native->session, slot, MediaObjectGet)(native->session, &operation);
    BYTE accepted = FALSE;
    if (SUCCEEDED(result))
        result = mediaAwait(native->owner, operation, &accepted);
    mediaRelease(operation);
    return FAILED(result) ? result : accepted ? S_OK : S_FALSE;
}
static HRESULT mediaNativePublish(void* context, int device, const WCHAR* name, const MediaData* data)
{
    MediaNative* native = context;
    MediaPublisher* publisher = &native->publishers[device];
    if (!data || !*data->wire.title || !data->wire.status) {
        mediaNativeUnpublish(native, device);
        return S_OK;
    }
    HRESULT result = S_OK;
    if (!publisher->controls) {
        WNDCLASSW cls = { .lpfnWndProc = DefWindowProcW,
            .hInstance = GetModuleHandleW(NULL),
            .lpszClassName = L"SystemTransparency.RemoteMedia" };
        RegisterClassW(&cls);
        publisher->window = CreateWindowExW(
            WS_EX_TOOLWINDOW, cls.lpszClassName, name, WS_OVERLAPPED, 0, 0, 0, 0, NULL, NULL, cls.hInstance, NULL);
        if (!publisher->window)
            return HRESULT_FROM_WIN32(GetLastError());
        void* factory = NULL;
        result = mediaFactory(&native->api, L"Windows.Media.SystemMediaTransportControls",
            L"{ddb0472d-c911-4a1f-86d9-dc3d71a95f5a}", &factory);
        GUID iid = mediaGuid(L"{99fa3ff4-1742-42a6-902e-087d41f965ec}");
        if (SUCCEEDED(result))
            result = MEDIA_CALL(factory, 6, MediaForWindow)(factory, publisher->window, &iid, &publisher->controls);
        mediaRelease(factory);
        if (SUCCEEDED(result))
            result = MEDIA_CALL(publisher->controls, 8, MediaObjectGet)(publisher->controls, &publisher->updater);
        if (SUCCEEDED(result)) {
            publisher->handler = calloc(1, sizeof(MediaHandler));
            if (!publisher->handler)
                result = E_OUTOFMEMORY;
            else {
                *publisher->handler = (MediaHandler) {
                    .vtable = &mediaHandlerVtable, .references = 1, .media = native->owner, .device = device
                };
                InterlockedIncrement(&native->owner->root->references);
                result = MEDIA_CALL(publisher->controls, 32, MediaAddEvent)(
                    publisher->controls, publisher->handler, &publisher->event);
            }
        }
        if (FAILED(result)) {
            mediaNativeUnpublish(native, device);
            return result;
        }
        MEDIA_CALL(publisher->controls, 11, MediaBoolPut)(publisher->controls, TRUE);
    }
    MediaWire comparable = data->wire;
    comparable.position = 0;
    BOOL changed = memcmp(&publisher->previous, &comparable, sizeof(comparable)) != 0 || publisher->art != data->length;
    if (changed) {
        void *music = NULL, *music2 = NULL;
        result = MEDIA_CALL(publisher->updater, 7, MediaIntPut)(publisher->updater, 1);
        if (SUCCEEDED(result))
            result = MEDIA_CALL(publisher->updater, 12, MediaObjectGet)(publisher->updater, &music);
        if (SUCCEEDED(result)) {
            WCHAR artist[INPUT_SHARE_NAME + 280];
            swprintf(artist, INPUT_SHARE_NAME + 280, L"%ls%ls%ls", data->wire.artist, *data->wire.artist ? L" · " : L"",
                name);
            result = mediaPutText(&native->api, music, 7, data->wire.title);
            if (SUCCEEDED(result))
                result = mediaPutText(&native->api, music, 11, artist);
            if (SUCCEEDED(mediaQuery(music, L"{00368462-97d3-44b9-b00f-008afcefaf18}", &music2)))
                mediaPutText(&native->api, music2, 7, data->wire.album);
        }
        mediaRelease(music2);
        mediaRelease(music);
        MEDIA_CALL(publisher->updater, 11, MediaObjectPut)(publisher->updater, NULL);
        if (data->length && data->length <= MEDIA_COVER_MAX) {
            IStream* stream = NULL;
            void *random = NULL, *factory = NULL, *reference = NULL;
            HRESULT art = CreateStreamOnHGlobal(NULL, TRUE, &stream);
            ULONG written = 0;
            if (SUCCEEDED(art))
                art = stream->lpVtbl->Write(stream, data->cover, data->length, &written);
            LARGE_INTEGER zero = { 0 };
            if (SUCCEEDED(art) && written == data->length)
                art = stream->lpVtbl->Seek(stream, zero, STREAM_SEEK_SET, NULL);
            if (SUCCEEDED(art) && mediaCoverValid(stream)) {
                GUID iid = mediaGuid(L"{905a0fe1-bc53-11df-8c49-001e4fc686da}");
                art = native->api.fromStream(stream, 0, &iid, &random);
                if (SUCCEEDED(art))
                    art = mediaFactory(&native->api, L"Windows.Storage.Streams.RandomAccessStreamReference",
                        L"{857309dc-3fbf-4e7d-986f-ef3b1a07a964}", &factory);
                if (SUCCEEDED(art) && factory) {
                    typedef HRESULT(STDMETHODCALLTYPE * ReferenceFromStream)(void*, void*, void**);
                    art = MEDIA_CALL(factory, 8, ReferenceFromStream)(factory, random, &reference);
                }
                if (SUCCEEDED(art) && reference)
                    MEDIA_CALL(publisher->updater, 11, MediaObjectPut)(publisher->updater, reference);
            }
            mediaRelease(reference);
            mediaRelease(factory);
            mediaRelease(random);
            mediaRelease(stream);
        }
        if (SUCCEEDED(result))
            result = MEDIA_CALL(publisher->updater, 17, MediaNoArgs)(publisher->updater);
        if (SUCCEEDED(result)) {
            publisher->previous = comparable;
            publisher->art = data->length;
        }
    }
    const int buttons[] = { 0, 1, 6, 7 }, slots[] = { 13, 17, 27, 25 };
    for (int i = 0; i < 4; i++)
        MEDIA_CALL(publisher->controls, slots[i], MediaBoolPut)
    (publisher->controls, (data->wire.buttons & (1u << buttons[i])) != 0);
    MEDIA_CALL(publisher->controls, 7, MediaIntPut)(publisher->controls, (int)data->wire.status);
    InterlockedExchange(&publisher->handler->nonce, (LONG)data->wire.nonce);
    InterlockedExchange(&publisher->handler->live, 1);
    void *controls2 = NULL, *timeline = NULL;
    if (SUCCEEDED(mediaQuery(publisher->controls, L"{ea98d2f6-7f3c-4af2-a586-72889808efb1}", &controls2))
        && SUCCEEDED(
            mediaActivate(&native->api, L"Windows.Media.SystemMediaTransportControlsTimelineProperties", &timeline))) {
        MEDIA_CALL(timeline, 7, MediaTimePut)(timeline, 0);
        MEDIA_CALL(timeline, 9, MediaTimePut)(timeline, data->wire.duration);
        MEDIA_CALL(timeline, 11, MediaTimePut)(timeline, 0);
        MEDIA_CALL(timeline, 13, MediaTimePut)(timeline, data->wire.duration);
        MEDIA_CALL(timeline, 15, MediaTimePut)(timeline, data->wire.position);
        MEDIA_CALL(controls2, 12, MediaObjectPut)(controls2, timeline);
    }
    mediaRelease(timeline);
    mediaRelease(controls2);
    return result;
}
static const MediaBackend mediaNativeBackend
    = { mediaNativeOpen, mediaNativeRead, mediaNativePublish, mediaNativeCommand, mediaNativeClose };
#ifndef SHARE_MEDIA_BACKEND
#define SHARE_MEDIA_BACKEND(root) (&mediaNativeBackend)
#endif
