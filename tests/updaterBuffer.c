/* No network: all WinHTTP transport operations are mocked in this process. */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include <winhttp.h>

static void* allocations[16];
static unsigned reallocCalls, bufferFrees, liveBuffers, failReallocCall;
static unsigned queryCalls, readCalls, closeCalls;
static unsigned failQueryCall, failReadCall;
static DWORD inputLength, inputOffset;
static unsigned char responseBytes[65536];

static int allocationIndex(void* pointer) {
    for (int i = 0; i < 16; i++) if (allocations[i] == pointer) return i;
    return -1;
}

static void* countedRealloc(void* pointer, size_t size) {
    int index = pointer ? allocationIndex(pointer) : -1;
    reallocCalls++;
    if (reallocCalls == failReallocCall) return NULL;
    void* result = realloc(pointer, size);
    if (result) {
        if (index < 0) {
            index = allocationIndex(NULL);
            assert(index >= 0);
            liveBuffers++;
        }
        allocations[index] = result;
    }
    return result;
}

static void countedFree(void* pointer) {
    if (pointer) {
        int index = allocationIndex(pointer);
        if (index >= 0) {
            allocations[index] = NULL;
            liveBuffers--;
            bufferFrees++;
        }
    }
    free(pointer);
}

static HINTERNET WINAPI mockOpen(LPCWSTR agent, DWORD access, LPCWSTR proxy, LPCWSTR bypass, DWORD flags) {
    (void)agent; (void)access; (void)proxy; (void)bypass; (void)flags;
    return (HINTERNET)(UINT_PTR)1;
}
static HINTERNET WINAPI mockConnect(HINTERNET session, LPCWSTR host, INTERNET_PORT port, DWORD reserved) {
    (void)session; (void)host; (void)port; (void)reserved;
    return (HINTERNET)(UINT_PTR)2;
}
static HINTERNET WINAPI mockOpenRequest(HINTERNET connection, LPCWSTR verb, LPCWSTR path, LPCWSTR version,
        LPCWSTR referer, LPCWSTR* accept, DWORD flags) {
    (void)connection; (void)verb; (void)path; (void)version; (void)referer; (void)accept; (void)flags;
    return (HINTERNET)(UINT_PTR)3;
}
static BOOL WINAPI mockSend(HINTERNET request, LPCWSTR headers, DWORD headerLength, LPVOID data,
        DWORD dataLength, DWORD totalLength, DWORD_PTR context) {
    (void)request; (void)headers; (void)headerLength; (void)data;
    (void)dataLength; (void)totalLength; (void)context;
    return TRUE;
}
static BOOL WINAPI mockReceive(HINTERNET request, LPVOID reserved) {
    (void)request; (void)reserved;
    return TRUE;
}
static BOOL WINAPI mockHeaders(HINTERNET request, DWORD level, LPCWSTR name, LPVOID buffer,
        LPDWORD length, LPDWORD index) {
    (void)request; (void)name; (void)index;
    assert((level & 0xffff) == WINHTTP_QUERY_STATUS_CODE);
    assert(*length >= sizeof(DWORD));
    *(DWORD*)buffer = 200;
    *length = sizeof(DWORD);
    return TRUE;
}
static BOOL WINAPI mockAvailable(HINTERNET request, LPDWORD available) {
    (void)request;
    if (++queryCalls == failQueryCall) return FALSE;
    *available = min(inputLength - inputOffset, 4096);
    return TRUE;
}
static BOOL WINAPI mockRead(HINTERNET request, LPVOID buffer, DWORD requested, LPDWORD read) {
    (void)request;
    if (++readCalls == failReadCall) return FALSE;
    *read = min(requested, inputLength - inputOffset);
    memcpy(buffer, responseBytes + inputOffset, *read);
    inputOffset += *read;
    return TRUE;
}
static BOOL WINAPI mockClose(HINTERNET handle) {
    assert(handle != NULL);
    closeCalls++;
    return TRUE;
}

#define realloc countedRealloc
#define free countedFree
#define WinHttpOpen mockOpen
#define WinHttpConnect mockConnect
#define WinHttpOpenRequest mockOpenRequest
#define WinHttpSendRequest mockSend
#define WinHttpReceiveResponse mockReceive
#define WinHttpQueryHeaders mockHeaders
#define WinHttpQueryDataAvailable mockAvailable
#define WinHttpReadData mockRead
#define WinHttpCloseHandle mockClose
#include "../src/Updater.c"
#undef realloc
#undef free

static void resetMocks(void) {
    assert(!liveBuffers);
    memset(allocations, 0, sizeof(allocations));
    reallocCalls = bufferFrees = failReallocCall = 0;
    queryCalls = readCalls = closeCalls = failQueryCall = failReadCall = 0;
    inputLength = 25000;
    inputOffset = 0;
    for (size_t i = 0; i < sizeof(responseBytes); i++) responseBytes[i] = (unsigned char)(i % 251);
}

static void assertEmpty(HttpBuffer* buffer) {
    assert(!buffer->data && !buffer->size && !buffer->capacity && !liveBuffers);
}

static void checkAppend(void) {
    resetMocks();
    HttpBuffer buffer = {0};
    assert(appendHttpData(&buffer, "", 0));
    assert(buffer.data && buffer.data[0] == '\0' && !buffer.size);
    clearHttpBuffer(&buffer);
    assertEmpty(&buffer);
    resetMocks();
    for (DWORD offset = 0; offset < sizeof(responseBytes); offset += 128)
        assert(appendHttpData(&buffer, responseBytes + offset, 128));
    assert(buffer.size == sizeof(responseBytes));
    assert(buffer.capacity >= (size_t)buffer.size + 1);
    assert(buffer.data[buffer.size] == '\0');
    assert(!memcmp(buffer.data, responseBytes, sizeof(responseBytes)));
    // 512 appends need at most five growth allocations, not 512 reallocations.
    assert(reallocCalls <= 5 && liveBuffers == 1);
    printf("Buffer growth: 512 appends, %u reallocations.\n", reallocCalls);
    clearHttpBuffer(&buffer);
    clearHttpBuffer(&buffer);
    assert(bufferFrees == 1);
    assertEmpty(&buffer);
}

static void checkAllocationFailure(void) {
    resetMocks();
    HttpBuffer buffer = {0};
    assert(appendHttpData(&buffer, "first", 5));
    string pointer = buffer.data;
    size_t capacity = buffer.capacity;
    failReallocCall = reallocCalls + 1;
    assert(!appendHttpData(&buffer, responseBytes, 8192));
    assert(buffer.data == pointer && buffer.size == 5 && buffer.capacity == capacity);
    assert(!strcmp(buffer.data, "first") && liveBuffers == 1);
    clearHttpBuffer(&buffer);
    assertEmpty(&buffer);
}

static void checkOverflow(void) {
    resetMocks();
    HttpBuffer buffer = {0};
    assert(appendHttpData(&buffer, "original", 8));
    string pointer = buffer.data;
    size_t capacity = buffer.capacity;
    unsigned before = reallocCalls;
    buffer.size = MAXDWORD - 3;
    assert(!appendHttpData(&buffer, "four", 4));
    assert(buffer.data == pointer && buffer.size == MAXDWORD - 3 && buffer.capacity == capacity);
    assert(reallocCalls == before && !memcmp(buffer.data, "original", 8));
    if (SIZE_MAX == (size_t)MAXDWORD) {
        // A 32-bit address space cannot represent DWORD_MAX bytes plus a NUL.
        buffer.size = MAXDWORD;
        assert(!appendHttpData(&buffer, "", 0));
        assert(reallocCalls == before);
    }
    clearHttpBuffer(&buffer);
    assertEmpty(&buffer);
}

static void checkReadResponse(void) {
    resetMocks();
    HttpBuffer buffer = {0};
    assert(readResponse((HINTERNET)(UINT_PTR)3, &buffer));
    assert(buffer.size == inputLength && !memcmp(buffer.data, responseBytes, inputLength));
    assert(buffer.data[buffer.size] == '\0' && reallocCalls <= 3);
    clearHttpBuffer(&buffer);
    assertEmpty(&buffer);

    for (int failure = 0; failure < 4; failure++) {
        resetMocks();
        if (failure == 0) failQueryCall = 2;
        if (failure == 1) failReadCall = 2;
        if (failure == 2) failReallocCall = 1;
        if (failure == 3) failReallocCall = 2;
        assert(!readResponse((HINTERNET)(UINT_PTR)3, &buffer));
        assertEmpty(&buffer);
        assert(bufferFrees == (failure == 2 ? 0u : 1u));
    }
    resetMocks(); inputLength = 0;
    assert(!readResponse((HINTERNET)(UINT_PTR)3, &buffer));
    assertEmpty(&buffer);
}

static void checkDownload(void) {
    char path[MAX_PATH];
    snprintf(path, sizeof(path), "build/updater-buffer-%lu.test.tmp", (unsigned long)GetCurrentProcessId());
    assert(GetFileAttributesA(path) == INVALID_FILE_ATTRIBUTES);
    resetMocks(); failReadCall = 2;
    assert(!httpDownloadUrl("https://example.invalid/SystemTransparency.exe", path));
    assert(!liveBuffers && bufferFrees == 1 && closeCalls == 3);
    assert(GetFileAttributesA(path) == INVALID_FILE_ATTRIBUTES);

    resetMocks();
    assert(httpDownloadUrl("https://example.invalid/SystemTransparency.exe", path));
    assert(!liveBuffers && bufferFrees == 1 && closeCalls == 3);
    FILE* file = fopen(path, "rb"); assert(file);
    unsigned char bytes[sizeof(responseBytes)];
    assert(fread(bytes, 1, sizeof(bytes), file) == inputLength);
    assert(!memcmp(bytes, responseBytes, inputLength));
    assert(!fclose(file));
    assert(DeleteFileA(path));

    resetMocks(); failQueryCall = 2;
    HttpBuffer json = {0};
    assert(!httpGet(UPDATE_API_HOST, UPDATE_API_PATH, &json));
    assertEmpty(&json);
    assert(closeCalls == 3);
}

int main(void) {
    _set_error_mode(_OUT_TO_STDERR);
    checkAppend();
    checkAllocationFailure();
    checkOverflow();
    checkReadResponse();
    checkDownload();
    puts("Updater buffer growth, partial-read failure, overflow and download ownership checks passed (mocked network).");
    return 0;
}
