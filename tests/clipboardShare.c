/* Real TLS and OLE on a private window station (including its own clipboard).
 * Uses only fixture files, ephemeral identities and loopback; no physical input. */
#define WIN32_LEAN_AND_MEAN
#include "../inc/InputShare.h"
#include <assert.h>
#include <stdio.h>
#include <windows.h>
#include <winioctl.h>
#include <winsock2.h>
#include <ws2tcpip.h>
static WCHAR testRoot[256];
static BOOL fixtureIdentity(void* destination, const WCHAR* name);
static void fixtureClose(void* identity) { (void)identity; }
static UINT WINAPI noInput(UINT count, LPINPUT inputs, int size)
{
    (void)inputs;
    (void)size;
    return count;
}
static INT WSAAPI resolvePeer(PCWSTR name, PCWSTR service, const ADDRINFOW* hints, PADDRINFOW* result);
#define SHARE_SETTINGS_KEY testRoot
#define SHARE_NO_FIREWALL
#define SHARE_NO_AUDIO
#define SHARE_SEND_INPUT noInput
#define SHARE_GROUP_LOCAL_ADDRESS(address) ((ntohl((address).s_addr) >> 24) == 127)
#define SHARE_CONNECT_LOCAL_ADDRESS(address) ((ntohl((address).s_addr) >> 24) == 127)
#define SHARE_CONNECT_RESOLVE resolvePeer
#define SHARE_GROUP_IDENTITY_OPEN fixtureIdentity
#define SHARE_GROUP_IDENTITY_CLOSE fixtureClose
#include "../src/InputShare.c"
static InputShare* nodes[4];
static ShareIdentity identities[4];
static const WCHAR* names[] = { L"CLIP-A", L"CLIP-B", L"CLIP-C", L"CLIP-D" };
static const char* stage = "startup";
static unsigned fixtureChunks = 33, largeGiB;
static DWORD testTimeout = 45000;
static WCHAR fixture[MAX_PATH], folder[MAX_PATH], largeFile[MAX_PATH], emptyFile[MAX_PATH], emptyFolder[MAX_PATH],
    destination[MAX_PATH], sparseFile[MAX_PATH];
static HANDLE testDone;
static DWORD WINAPI watchdog(void* unused)
{
    (void)unused;
    if (WaitForSingleObject(testDone, testTimeout) == WAIT_TIMEOUT) {
        fprintf(stderr, "Clipboard test timed out [%s]\n", stage);
        TerminateProcess(GetCurrentProcess(), 2);
    }
    return 0;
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
static INT WSAAPI resolvePeer(PCWSTR name, PCWSTR service, const ADDRINFOW* hints, PADDRINFOW* result)
{
    (void)service;
    for (int i = 0; i < 4; i++)
        if (!lstrcmpiW(name, names[i])) {
            WCHAR port[16];
            swprintf(port, 16, L"%u", nodes[i]->group->listenPort);
            return GetAddrInfoW(L"127.0.0.1", port, hints, result);
        }
    return WSAHOST_NOT_FOUND;
}
static void pump(void)
{
    MSG m;
    while (PeekMessageW(&m, NULL, 0, 0, PM_REMOVE)) {
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
}
static void waitCounter(volatile LONG* counter, LONG desired)
{
    ULONGLONG until = GetTickCount64() + 12000;
    while (InterlockedCompareExchange(counter, 0, 0) < desired && GetTickCount64() < until) {
        pump();
        Sleep(5);
    }
    if (*counter < desired)
        fprintf(stderr, "Timeout [%s]: counter %ld, wanted %ld\n", stage, *counter, desired);
    assert(*counter >= desired);
}
static void waitConnections(InputShare* root, int count)
{
    ULONGLONG until = GetTickCount64() + 15000;
    InputShareSnapshot snapshot;
    do {
        InputShare_snapshot(root, &snapshot);
        if (snapshot.connectedComputers == count)
            return;
        pump();
        Sleep(5);
    } while (GetTickCount64() < until);
    fprintf(stderr, "Connection timeout [%s]: have %d, error %d\n", stage, snapshot.connectedComputers, snapshot.error);
    assert(0);
}
static void waitPolicy(ClipShare* clip, int device, DWORD flag, BOOL enabled)
{
    ULONGLONG until = GetTickCount64() + 8000;
    while (clipPeer(clip, device, flag, NULL) != enabled && GetTickCount64() < until) {
        pump();
        Sleep(5);
    }
    assert(clipPeer(clip, device, flag, NULL) == enabled);
}
static void copyText(const WCHAR* text, BOOL exclude)
{
    size_t size = (wcslen(text) + 1) * sizeof(WCHAR);
    HGLOBAL data = GlobalAlloc(GMEM_MOVEABLE, size);
    assert(data);
    void* bytes = GlobalLock(data);
    assert(bytes);
    memcpy(bytes, text, size);
    GlobalUnlock(data);
    assert(OpenClipboard(nodes[0]->clipboard->window));
    assert(EmptyClipboard());
    assert(SetClipboardData(CF_UNICODETEXT, data));
    if (exclude) {
        HGLOBAL flag = GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, 4);
        assert(flag);
        assert(SetClipboardData(RegisterClipboardFormatW(L"ExcludeClipboardContentFromMonitorProcessing"), flag));
    }
    assert(CloseClipboard());
}
static void copyPath(const WCHAR* path)
{
    SIZE_T size = sizeof(DROPFILES) + (wcslen(path) + 2) * sizeof(WCHAR);
    HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, size);
    assert(memory);
    DROPFILES* drop = GlobalLock(memory);
    assert(drop);
    drop->pFiles = sizeof(*drop);
    drop->fWide = TRUE;
    wcscpy((WCHAR*)(drop + 1), path);
    GlobalUnlock(memory);
    assert(OpenClipboard(nodes[0]->clipboard->window));
    assert(EmptyClipboard());
    assert(SetClipboardData(CF_HDROP, memory));
    assert(CloseClipboard());
}
static BOOL patternedChunk(unsigned chunk)
{
    return !largeGiB || chunk < 2 || chunk == 65535 || chunk == 65536 || chunk == 262143 || chunk == 262144
        || chunk == fixtureChunks - 1;
}
static void makeFixtures(void)
{
    WCHAR temporary[MAX_PATH];
    assert(GetTempPathW(MAX_PATH, temporary));
    if (!GetEnvironmentVariableW(L"SYSTEMTRANSPARENCY_TEST_FIXTURE", fixture, MAX_PATH))
        swprintf(fixture, MAX_PATH, L"%lsTransparency.Clipboard.%lu.%llu", temporary, GetCurrentProcessId(),
            (unsigned long long)GetTickCount64());
    assert(CreateDirectoryW(fixture, NULL));
    swprintf(folder, MAX_PATH, L"%ls\\테스트 folder", fixture);
    assert(CreateDirectoryW(folder, NULL));
    swprintf(largeFile, MAX_PATH, L"%ls\\data.bin", folder);
    swprintf(emptyFile, MAX_PATH, L"%ls\\empty.txt", folder);
    swprintf(emptyFolder, MAX_PATH, L"%ls\\empty directory", folder);
    assert(CreateDirectoryW(emptyFolder, NULL));
    HANDLE file = CreateFileW(largeFile, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
    assert(file != INVALID_HANDLE_VALUE);
    BYTE bytes[65536];
    for (unsigned i = 0; i < sizeof(bytes); i++)
        bytes[i] = (BYTE)(i * 17 + 3);
    if (largeGiB) {
        DWORD returned;
        assert(DeviceIoControl(file, FSCTL_SET_SPARSE, NULL, 0, NULL, 0, &returned, NULL));
        LARGE_INTEGER size = { .QuadPart = (LONGLONG)fixtureChunks * sizeof(bytes) };
        assert(SetFilePointerEx(file, size, NULL, FILE_BEGIN) && SetEndOfFile(file));
    }
    for (unsigned i = 0; i < fixtureChunks; i++) {
        if (!patternedChunk(i))
            continue;
        LARGE_INTEGER position = { .QuadPart = (LONGLONG)i * sizeof(bytes) };
        assert(SetFilePointerEx(file, position, NULL, FILE_BEGIN));
        DWORD written;
        assert(WriteFile(file, bytes, sizeof(bytes), &written, NULL) && written == sizeof(bytes));
    }
    CloseHandle(file);
    file = CreateFileW(emptyFile, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
    assert(file != INVALID_HANDLE_VALUE);
    CloseHandle(file);
    swprintf(destination, MAX_PATH, L"%ls\\received", fixture);
    assert(CreateDirectoryW(destination, NULL));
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
        assert(nodes[i] && nodes[i]->clipboard);
        lstrcpynW(nodes[i]->snapshot.localName, names[i], INPUT_SHARE_NAME);
        for (int link = 0; link < 3; link++)
            lstrcpynW(nodes[i]->group->links[link]->snapshot.localName, names[i], INPUT_SHARE_NAME);
        swprintf(nodes[i]->group->settingsKey, 512, L"%ls\\Node%d", testRoot, i);
        nodes[i]->group->listenPort = 0;
        InputShare_setAutoReconnect(nodes[i], FALSE);
    }
    for (int i = 0; i < 4; i++) {
        InputShare_enable(nodes[i], TRUE);
        assert(WaitForSingleObject(nodes[i]->clipboard->ready, 8000) == WAIT_OBJECT_0);
        assert(nodes[i]->clipboard->window);
        // These managers emulate different PCs but share this station's test
        // clipboard. Only the source observes local Copy notifications.
        if (i)
            assert(RemoveClipboardFormatListener(nodes[i]->clipboard->window));
    }
    ULONGLONG until = GetTickCount64() + 8000;
    while ((!nodes[0]->group->listening || !nodes[1]->group->listening || !nodes[2]->group->listening
               || !nodes[3]->group->listening)
        && GetTickCount64() < until)
        Sleep(5);
    assert(InputShare_setComputer(nodes[0], 1, names[1]));
    assert(InputShare_setComputer(nodes[0], 2, names[2]));
    assert(InputShare_setComputer(nodes[0], 3, names[3]));
    InputShare_setClipboardSharing(nodes[0], 3, TRUE, FALSE);
    InputShare_selectComputer(nodes[0], 1);
    assert(InputShare_connect(nodes[0], names[1]));
    waitConnections(nodes[0], 2);
    InputShare_selectComputer(nodes[0], 2);
    assert(InputShare_connect(nodes[0], names[2]));
    waitConnections(nodes[0], 3);
    InputShare_selectComputer(nodes[0], 3);
    assert(InputShare_connect(nodes[0], names[3]));
    waitConnections(nodes[0], 4);
    waitPolicy(nodes[0]->clipboard, 1, 1, TRUE);
    waitPolicy(nodes[0]->clipboard, 2, 1, TRUE);
    waitPolicy(nodes[0]->clipboard, 3, 1, TRUE);
    waitPolicy(nodes[1]->clipboard, 1, 1, TRUE);
}
static void checkText(void)
{
    stage = "Unicode text and loop prevention";
    copyText(L"한글 · テスト · clipboard 🌈", FALSE);
    waitCounter(&nodes[1]->clipboard->receivedText, 1);
    waitCounter(&nodes[2]->clipboard->receivedText, 1);
    waitCounter(&nodes[3]->clipboard->receivedText, 1);
    SendMessageW(nodes[1]->clipboard->window, WM_CLIPBOARDUPDATE, 0, 0);
    SendMessageW(nodes[2]->clipboard->window, WM_CLIPBOARDUPDATE, 0, 0);
    SendMessageW(nodes[3]->clipboard->window, WM_CLIPBOARDUPDATE, 0, 0);
    pump();
    Sleep(100);
    assert(!nodes[0]->clipboard->receivedText);
    assert(nodes[1]->clipboard->receivedText == 1 && nodes[2]->clipboard->receivedText == 1);
    stage = "per-PC text permission";
    InputShare_setClipboardSharing(nodes[0], 2, FALSE, FALSE);
    waitPolicy(nodes[0]->clipboard, 2, 1, FALSE);
    copyText(L"Only peer B", FALSE);
    waitCounter(&nodes[1]->clipboard->receivedText, 2);
    waitCounter(&nodes[3]->clipboard->receivedText, 2);
    pump();
    Sleep(100);
    assert(nodes[2]->clipboard->receivedText == 1);
    stage = "excluded clipboard content";
    copyText(L"excluded fixture", TRUE);
    pump();
    Sleep(150);
    assert(nodes[1]->clipboard->receivedText == 2);
}
static IStream* getStream(IDataObject* object, UINT contents, DWORD index)
{
    FORMATETC format = { (CLIPFORMAT)contents, NULL, DVASPECT_CONTENT, (LONG)index, TYMED_ISTREAM };
    STGMEDIUM medium;
    HRESULT result = object->lpVtbl->GetData(object, &format, &medium);
    if (FAILED(result))
        fprintf(stderr, "GetData [%s]: %08lx\n", stage, (unsigned long)result);
    assert(SUCCEEDED(result) && medium.tymed == TYMED_ISTREAM && medium.pstm);
    return medium.pstm;
}
typedef struct {
    ClipStream* stream;
    HANDLE begin;
    HRESULT result;
} DuplexRead;
static DWORD WINAPI duplexRead(void* value)
{
    DuplexRead* job = value;
    assert(WaitForSingleObject(job->begin, 5000) == WAIT_OBJECT_0);
    BYTE bytes[65536];
    ULONG read = 0;
    job->result = clipStreamRead(&job->stream->stream, bytes, sizeof(bytes), &read);
    assert(job->result == S_OK && read == sizeof(bytes));
    for (unsigned i = 0; i < sizeof(bytes); i++)
        assert(bytes[i] == (BYTE)(i * 17 + 3));
    return 0;
}
static void checkDuplex(DWORD largeIndex)
{
    stage = "simultaneous file reads in both directions";
    ClipShare* source = nodes[1]->clipboard;
    ClipOffer* offer = calloc(1, sizeof(*offer));
    assert(offer);
    offer->references = 1;
    offer->id = clipId(source);
    assert(clipCollect(source, offer, largeFile, L"reverse.bin", 0) == ERROR_SUCCESS);
    AcquireSRWLockExclusive(&source->lock);
    source->offers[0] = offer;
    ReleaseSRWLockExclusive(&source->lock);
    DWORD epoch = 0;
    assert(clipPeer(source, 1, 2, &epoch));
    assert(clipSendOffer(source, offer, 1, epoch));
    waitCounter(&nodes[0]->clipboard->receivedOffers, 1);
    ClipObject* forward = nodes[1]->clipboard->object;
    ClipObject* backward = nodes[0]->clipboard->object;
    assert(forward && backward);
    HANDLE begin = CreateEventW(NULL, TRUE, FALSE, NULL);
    assert(begin);
    DuplexRead jobs[2] = { { clipStreamCreate(forward, largeIndex), begin, E_FAIL },
        { clipStreamCreate(backward, 0), begin, E_FAIL } };
    assert(jobs[0].stream && jobs[1].stream);
    HANDLE threads[2] = { CreateThread(NULL, 0, duplexRead, &jobs[0], 0, NULL),
        CreateThread(NULL, 0, duplexRead, &jobs[1], 0, NULL) };
    assert(threads[0] && threads[1]);
    SetEvent(begin);
    assert(WaitForMultipleObjects(2, threads, TRUE, 10000) == WAIT_OBJECT_0);
    for (int i = 0; i < 2; i++) {
        assert(jobs[i].result == S_OK);
        clipStreamRelease(&jobs[i].stream->stream);
        CloseHandle(threads[i]);
    }
    CloseHandle(begin);
}
static void checkFiles(void)
{
    stage = "file offer without reading contents";
    HANDLE writer = CreateFileW(largeFile, GENERIC_WRITE, FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL, NULL);
    assert(writer != INVALID_HANDLE_VALUE);
    copyPath(folder);
    waitCounter(&nodes[1]->clipboard->receivedOffers, 1);
    assert(!nodes[0]->clipboard->progress[1].bytes);
    assert(!nodes[2]->clipboard->receivedOffers);
    assert(!nodes[3]->clipboard->receivedOffers);
    CloseHandle(writer);
    IDataObject* object = NULL;
    assert(SUCCEEDED(OleGetClipboard(&object)) && object);
    FORMATETC format = { (CLIPFORMAT)nodes[1]->clipboard->descriptor, NULL, DVASPECT_CONTENT, -1, TYMED_HGLOBAL };
    STGMEDIUM medium;
    assert(SUCCEEDED(object->lpVtbl->GetData(object, &format, &medium)));
    FILEGROUPDESCRIPTORW* group = GlobalLock(medium.hGlobal);
    assert(group && group->cItems == 4);
    DWORD largeIndex = 0xffffffff, emptyIndex = 0xffffffff, dirs = 0;
    for (DWORD i = 0; i < group->cItems; i++) {
        assert(clipRelativeName(group->fgd[i].cFileName));
        if (wcsstr(group->fgd[i].cFileName, L"data.bin"))
            largeIndex = i;
        if (wcsstr(group->fgd[i].cFileName, L"empty.txt"))
            emptyIndex = i;
        if (group->fgd[i].dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
            dirs++;
    }
    assert(largeIndex != 0xffffffff && emptyIndex != 0xffffffff && dirs == 2);
    GlobalUnlock(medium.hGlobal);
    ReleaseStgMedium(&medium);
    stage = "OLE stream bytes and seek";
    IStream* stream = getStream(object, nodes[1]->clipboard->contents, largeIndex);
    BYTE bytes[65536];
    ULONG read;
    assert(stream->lpVtbl->Read(stream, bytes, sizeof(bytes), &read) == S_OK && read == sizeof(bytes));
    for (unsigned i = 0; i < sizeof(bytes); i++)
        assert(bytes[i] == (BYTE)(i * 17 + 3));
    LARGE_INTEGER seek;
    seek.QuadPart = 123;
    assert(SUCCEEDED(stream->lpVtbl->Seek(stream, seek, STREAM_SEEK_SET, NULL)));
    assert(stream->lpVtbl->Read(stream, bytes, 31, &read) == S_OK && read == 31);
    for (unsigned i = 0; i < 31; i++)
        assert(bytes[i] == (BYTE)((i + 123) * 17 + 3));
    IStream* clone = NULL;
    assert(SUCCEEDED(stream->lpVtbl->Clone(stream, &clone)));
    STATSTG stat;
    assert(SUCCEEDED(clone->lpVtbl->Stat(clone, &stat, STATFLAG_NONAME))
        && stat.cbSize.QuadPart == (ULONGLONG)fixtureChunks * 65536);
    clone->lpVtbl->Release(clone);
    stage = "cancel and retry with a new paste";
    InputShare_cancelTransfer(nodes[1], 1);
    assert(FAILED(stream->lpVtbl->Read(stream, bytes, 31, &read)));
    stream->lpVtbl->Release(stream);
    stream = getStream(object, nodes[1]->clipboard->contents, largeIndex);
    assert(stream->lpVtbl->Read(stream, bytes, 31, &read) == S_OK && read == 31);
    stream->lpVtbl->Release(stream);
    stage = "empty file";
    stream = getStream(object, nodes[1]->clipboard->contents, emptyIndex);
    assert(stream->lpVtbl->Read(stream, bytes, 1, &read) == S_FALSE && !read);
    stream->lpVtbl->Release(stream);
    stage = "Windows Shell folder copy";
    IShellItem* target = NULL;
    IDropTarget* dropTarget = NULL;
    HRESULT result;
    assert(SUCCEEDED(SHCreateItemFromParsingName(destination, NULL, &IID_IShellItem, (void**)&target)));
    result = target->lpVtbl->BindToHandler(target, NULL, &BHID_SFUIObject, &IID_IDropTarget, (void**)&dropTarget);
    assert(SUCCEEDED(result));
    DWORD effect = DROPEFFECT_COPY;
    POINTL point = { 0, 0 };
    result = dropTarget->lpVtbl->DragEnter(dropTarget, object, MK_CONTROL | MK_LBUTTON, point, &effect);
    assert(SUCCEEDED(result) && (effect & DROPEFFECT_COPY));
    effect = DROPEFFECT_COPY;
    result = dropTarget->lpVtbl->Drop(dropTarget, object, MK_CONTROL | MK_LBUTTON, point, &effect);
    if (FAILED(result))
        fprintf(stderr, "Shell Drop: %08lx\n", (unsigned long)result);
    assert(SUCCEEDED(result));
    dropTarget->lpVtbl->Release(dropTarget);
    target->lpVtbl->Release(target);
    WCHAR received[MAX_PATH];
    swprintf(received, MAX_PATH, L"%ls\\테스트 folder\\data.bin", destination);
    IDataObjectAsyncCapability* async = NULL;
    assert(SUCCEEDED(object->lpVtbl->QueryInterface(object, &clipAsyncId, (void**)&async)));
    ULONGLONG started = GetTickCount64(), until = started + (largeGiB ? testTimeout - 15000 : 15000), reported = 0;
    HANDLE file = INVALID_HANDLE_VALUE;
    while (GetTickCount64() < until) {
        pump();
        BOOL active = TRUE;
        assert(SUCCEEDED(async->lpVtbl->InOperation(async, &active)));
        if (!active)
            file = CreateFileW(
                received, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
        if (file != INVALID_HANDLE_VALUE)
            break;
        if (largeGiB && GetTickCount64() - reported >= 5000) {
            InputShareSnapshot snapshot;
            InputShare_snapshot(nodes[1], &snapshot);
            printf("Shell copy: %.2f / %u GiB\n", (double)snapshot.computers[1].transferredBytes / (1024 * 1024 * 1024),
                largeGiB);
            fflush(stdout);
            reported = GetTickCount64();
        }
        Sleep(10);
    }
    async->lpVtbl->Release(async);
    if (file == INVALID_HANDLE_VALUE)
        fprintf(stderr, "Shell copy did not finish: error=%lu receiver=%lu sender=%lu\n", GetLastError(),
            nodes[1]->clipboard->progress[1].error, nodes[0]->clipboard->progress[1].error);
    assert(file != INVALID_HANDLE_VALUE);
    LARGE_INTEGER copiedSize;
    assert(GetFileSizeEx(file, &copiedSize) && (ULONGLONG)copiedSize.QuadPart == (ULONGLONG)fixtureChunks * 65536);
    BYTE expected[65536], zero[65536] = { 0 };
    for (unsigned i = 0; i < sizeof(expected); i++)
        expected[i] = (BYTE)(i * 17 + 3);
    for (unsigned chunk = 0; chunk < fixtureChunks; chunk++) {
        DWORD count;
        assert(ReadFile(file, bytes, sizeof(bytes), &count, NULL) && count == sizeof(bytes));
        assert(!memcmp(bytes, patternedChunk(chunk) ? expected : zero, sizeof(bytes)));
    }
    CloseHandle(file);
    if (largeGiB) {
        printf("Verified every byte of the %u GiB Windows Shell folder copy in %.1f seconds.\n", largeGiB,
            (double)(GetTickCount64() - started) / 1000);
        fflush(stdout);
    }
    swprintf(received, MAX_PATH, L"%ls\\테스트 folder\\empty directory", destination);
    assert(GetFileAttributesW(received) & FILE_ATTRIBUTE_DIRECTORY);
    checkDuplex(largeIndex);
    stage = "changed source is refused";
    file = CreateFileW(largeFile, FILE_APPEND_DATA, 0, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    assert(file != INVALID_HANDLE_VALUE);
    DWORD written;
    assert(WriteFile(file, "x", 1, &written, NULL));
    CloseHandle(file);
    stream = getStream(object, nodes[1]->clipboard->contents, largeIndex);
    assert(FAILED(stream->lpVtbl->Read(stream, bytes, 1, &read)));
    stream->lpVtbl->Release(stream);
    object->lpVtbl->Release(object);
}
static void checkSparseAndDisconnect(void)
{
    stage = "64-bit sparse-file size and tail read";
    swprintf(sparseFile, MAX_PATH, L"%ls\\sparse.bin", fixture);
    HANDLE file = CreateFileW(sparseFile, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
    assert(file != INVALID_HANDLE_VALUE);
    DWORD returned = 0;
    assert(DeviceIoControl(file, FSCTL_SET_SPARSE, NULL, 0, NULL, 0, &returned, NULL));
    LARGE_INTEGER position;
    position.QuadPart = 0x100000008LL;
    assert(SetFilePointerEx(file, position, NULL, FILE_BEGIN));
    DWORD written;
    assert(WriteFile(file, "tailDATA", 8, &written, NULL) && written == 8);
    CloseHandle(file);
    LONG next = nodes[1]->clipboard->receivedOffers + 1;
    copyPath(sparseFile);
    waitCounter(&nodes[1]->clipboard->receivedOffers, next);
    IDataObject* object = NULL;
    assert(SUCCEEDED(OleGetClipboard(&object)) && object);
    IStream* stream = getStream(object, nodes[1]->clipboard->contents, 0);
    STATSTG stat;
    assert(SUCCEEDED(stream->lpVtbl->Stat(stream, &stat, STATFLAG_NONAME)) && stat.cbSize.QuadPart == 0x100000010ULL);
    assert(SUCCEEDED(stream->lpVtbl->Seek(stream, position, STREAM_SEEK_SET, NULL)));
    BYTE bytes[8];
    ULONG read;
    assert(stream->lpVtbl->Read(stream, bytes, 8, &read) == S_OK && read == 8 && !memcmp(bytes, "tailDATA", 8));
    stage = "permission revocation stops an already offered file";
    InputShare_setClipboardSharing(nodes[0], 1, TRUE, FALSE);
    waitPolicy(nodes[1]->clipboard, 1, 2, FALSE);
    position.QuadPart = 0;
    assert(SUCCEEDED(stream->lpVtbl->Seek(stream, position, STREAM_SEEK_SET, NULL)));
    assert(FAILED(stream->lpVtbl->Read(stream, bytes, 1, &read)));
    InputShare_setClipboardSharing(nodes[0], 1, TRUE, TRUE);
    waitPolicy(nodes[1]->clipboard, 1, 2, TRUE);
    assert(FAILED(stream->lpVtbl->Read(stream, bytes, 1, &read))); // No new offer was granted after revocation.
    stream->lpVtbl->Release(stream);
    object->lpVtbl->Release(object);
    stage = "disconnect leaves other peers connected";
    InputShare_selectComputer(nodes[0], 1);
    InputShare_disconnect(nodes[0]);
    waitConnections(nodes[0], 3);
    waitConnections(nodes[1], 1);
    assert(DeleteFileW(sparseFile));
    sparseFile[0] = 0;
}
static void checkValidation(void)
{
    assert(!clipSourcePath(L"relative\\file") && !clipSourcePath(L"\\\\.\\PhysicalDrive0")
        && !clipSourcePath(L"\\\\?\\GLOBALROOT\\Device\\Harddisk0"));
    assert(clipSourcePath(L"C:\\folder\\file") && clipSourcePath(L"\\\\?\\UNC\\server\\share\\file"));
    ClipMessage* bad = clipMessage(CL_FILES, 123, NULL, sizeof(DWORD) + sizeof(FILEDESCRIPTORW));
    assert(bad);
    bad->device = 1;
    bad->epoch = 1;
    DWORD count = 1;
    memcpy(bad->data, &count, 4);
    FILEDESCRIPTORW* descriptor = (FILEDESCRIPTORW*)(bad->data + 4);
    wcscpy(descriptor->cFileName, L"..\\outside.txt");
    assert(!clipObjectCreate(nodes[1]->clipboard, bad));
    wcscpy(descriptor->cFileName, L"CON.txt");
    assert(!clipObjectCreate(nodes[1]->clipboard, bad));
    wcscpy(descriptor->cFileName, L"orphan\\child.txt");
    assert(!clipObjectCreate(nodes[1]->clipboard, bad));
    free(bad);
}
static void cleanupFiles(void)
{
    WCHAR path[MAX_PATH];
    swprintf(path, MAX_PATH, L"%ls\\테스트 folder\\data.bin", destination);
    assert(DeleteFileW(path));
    swprintf(path, MAX_PATH, L"%ls\\테스트 folder\\empty.txt", destination);
    assert(DeleteFileW(path));
    swprintf(path, MAX_PATH, L"%ls\\테스트 folder\\empty directory", destination);
    assert(RemoveDirectoryW(path));
    swprintf(path, MAX_PATH, L"%ls\\테스트 folder", destination);
    assert(RemoveDirectoryW(path));
    assert(RemoveDirectoryW(destination));
    assert(DeleteFileW(largeFile) && DeleteFileW(emptyFile) && RemoveDirectoryW(emptyFolder) && RemoveDirectoryW(folder)
        && RemoveDirectoryW(fixture));
}
int main(int argc, char** argv)
{
    _set_error_mode(_OUT_TO_STDERR);
    if (argc == 2) {
        largeGiB = (unsigned)strtoul(argv[1], NULL, 10);
        assert(largeGiB >= 1 && largeGiB <= 20);
        fixtureChunks = largeGiB * 16384;
        testTimeout = largeGiB * 90000 + 60000;
    } else
        assert(argc == 1);
    testDone = CreateEventW(NULL, TRUE, FALSE, NULL);
    assert(testDone);
    HANDLE timeout = CreateThread(NULL, 0, watchdog, NULL, 0, NULL);
    assert(timeout);
    swprintf(testRoot, 256, L"Software\\SystemTransparency.Tests\\Clipboard-%lu", GetCurrentProcessId());
    HWINSTA originalStation = GetProcessWindowStation();
    HDESK originalDesktop = GetThreadDesktop(GetCurrentThreadId());
    WCHAR stationName[100];
    swprintf(stationName, 100, L"Transparency.Clipboard.Tests.%lu", GetCurrentProcessId());
    HWINSTA station = CreateWindowStationW(stationName, 0, WINSTA_ALL_ACCESS, NULL);
    assert(station && SetProcessWindowStation(station));
    HDESK desktop = CreateDesktopW(L"Default", NULL, NULL, 0, GENERIC_ALL, NULL);
    assert(desktop && SetThreadDesktop(desktop));
    assert(SUCCEEDED(OleInitialize(NULL)));
    assert(!clipRelativeName(L"..\\bad") && !clipRelativeName(L"C:\\bad") && !clipRelativeName(L"good\\CON.txt")
        && !clipRelativeName(L"bad. "));
    assert(clipRelativeName(L"폴더\\name.txt"));
    makeFixtures();
    setupNodes();
    checkText();
    checkFiles();
    checkValidation();
    checkSparseAndDisconnect();
    for (int i = 0; i < 4; i++) {
        InputShare_destroy(nodes[i]);
        nodes[i] = NULL;
        identityClose(&identities[i]);
    }
    RegDeleteTreeW(HKEY_CURRENT_USER, testRoot);
    cleanupFiles();
    OleUninitialize();
    assert(SetProcessWindowStation(originalStation) && SetThreadDesktop(originalDesktop));
    CloseDesktop(desktop);
    CloseWindowStation(station);
    SetEvent(testDone);
    assert(WaitForSingleObject(timeout, 1000) == WAIT_OBJECT_0);
    CloseHandle(timeout);
    CloseHandle(testDone);
    puts("Clipboard: private window-station isolation, real TLS, Unicode text, no loops, per-PC policy, delayed file "
         "bytes, OLE streams, folders/empty files, Shell copy, duplex reads, 64-bit sparse files, cancel/retry, source "
         "changes and revocation passed.");
    return 0;
}
