/* Simulated HWND generations: no Explorer changes or desktop input. */
#include <windows.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../inc/Tracker.h"

#define MOCK_WINDOWS 1024
typedef struct { char name[TRACKER_PROPERTY_NAME_SIZE]; HANDLE value; } Property;
typedef struct {
    BOOL alive, noAttributes;
    DWORD process, thread, flags;
    LONG style;
    BYTE alpha;
    COLORREF color;
    Property properties[4];
} MockWindow;
static MockWindow targets[MOCK_WINDOWS];
static BOOL failAllocation, failProperty, failRestore, destroyDuringSnapshot;
static unsigned liveAllocations, allocationCalls, refreshes, mutations;

static MockWindow* target(HWND hwnd) {
    UINT_PTR id = (UINT_PTR)hwnd;
    return id && id <= MOCK_WINDOWS ? &targets[id - 1] : NULL;
}
static HWND createTarget(unsigned index, LONG style, BYTE alpha, DWORD flags, COLORREF color) {
    assert(index < MOCK_WINDOWS);
    targets[index] = (MockWindow){.alive = TRUE, .process = 42, .thread = 7,
        .style = style, .alpha = alpha, .flags = flags, .color = color};
    return (HWND)(UINT_PTR)(index + 1);
}
static void destroyTarget(HWND hwnd) {
    MockWindow* window = target(hwnd); assert(window);
    window->alive = FALSE; ZeroMemory(window->properties, sizeof(window->properties));
}
static Property* property(MockWindow* window, LPCSTR name) {
    if (!window || !window->alive) return NULL;
    for (int i = 0; i < 4; i++) if (window->properties[i].value && !strcmp(window->properties[i].name, name)) return &window->properties[i];
    return NULL;
}
static BOOL WINAPI mockIsWindow(HWND hwnd) { MockWindow* window = target(hwnd); return window && window->alive; }
static DWORD WINAPI mockOwner(HWND hwnd, LPDWORD process) {
    MockWindow* window = target(hwnd);
    if (process) *process = window && window->alive ? window->process : 0;
    return window && window->alive ? window->thread : 0;
}
static BOOL WINAPI mockSetProp(HWND hwnd, LPCSTR name, HANDLE value) {
    MockWindow* window = target(hwnd);
    if (!window || !window->alive || failProperty) return FALSE;
    Property* slot = property(window, name);
    if (!slot) for (int i = 0; i < 4; i++) if (!window->properties[i].value) { slot = &window->properties[i]; break; }
    assert(slot); snprintf(slot->name, sizeof(slot->name), "%s", name); slot->value = value;
    return TRUE;
}
static HANDLE WINAPI mockGetProp(HWND hwnd, LPCSTR name) {
    Property* slot = property(target(hwnd), name); return slot ? slot->value : NULL;
}
static HANDLE WINAPI mockRemoveProp(HWND hwnd, LPCSTR name) {
    Property* slot = property(target(hwnd), name); HANDLE value = slot ? slot->value : NULL;
    if (slot) ZeroMemory(slot, sizeof(*slot));
    return value;
}
static LONG WINAPI mockGetStyle(HWND hwnd, int index) { (void)index; MockWindow* window = target(hwnd); return window && window->alive ? window->style : 0; }
static LONG WINAPI mockSetStyle(HWND hwnd, int index, LONG style) {
    (void)index; MockWindow* window = target(hwnd);
    if (!window || !window->alive || failRestore) { SetLastError(ERROR_ACCESS_DENIED); return 0; }
    LONG old = window->style; window->style = style; mutations++; return old;
}
static BOOL WINAPI mockGetAttributes(HWND hwnd, COLORREF* color, BYTE* alpha, DWORD* flags) {
    MockWindow* window = target(hwnd);
    if (!window || !window->alive || window->noAttributes) return FALSE;
    if (color) *color = window->color;
    if (alpha) *alpha = window->alpha;
    if (flags) *flags = window->flags;
    return TRUE;
}
static BOOL WINAPI mockSetAttributes(HWND hwnd, COLORREF color, BYTE alpha, DWORD flags) {
    MockWindow* window = target(hwnd);
    if (!window || !window->alive || failRestore) return FALSE;
    window->color = color; window->alpha = alpha; window->flags = flags; mutations++; return TRUE;
}
static BOOL WINAPI mockRedraw(HWND hwnd, const RECT* rect, HRGN region, UINT flags) { (void)hwnd; (void)rect; (void)region; (void)flags; return TRUE; }
static void* countedRealloc(void* pointer, size_t size) {
    allocationCalls++;
    if (failAllocation) return NULL;
    void* result = realloc(pointer, size);
    if (result && !pointer) liveAllocations++;
    return result;
}
static void countedFree(void* pointer) { if (pointer) liveAllocations--; free(pointer); }

#define IsWindow mockIsWindow
#define GetWindowThreadProcessId mockOwner
#define SetPropA mockSetProp
#define GetPropA mockGetProp
#define RemovePropA mockRemoveProp
#undef GetWindowLong
#define GetWindowLong mockGetStyle
#undef SetWindowLong
#define SetWindowLong mockSetStyle
#define GetLayeredWindowAttributes mockGetAttributes
#define SetLayeredWindowAttributes mockSetAttributes
#define RedrawWindow mockRedraw
#define realloc countedRealloc
#define free countedFree
#include "../src/Tracker.c"
#undef IsWindow
#undef GetWindowThreadProcessId
#undef SetPropA
#undef GetPropA
#undef RemovePropA
#undef GetWindowLong
#undef SetWindowLong
#undef GetLayeredWindowAttributes
#undef SetLayeredWindowAttributes
#undef RedrawWindow
#undef realloc
#undef free

static BYTE readAlpha(Transparency* self, HWND hwnd) {
    (void)self; MockWindow* window = target(hwnd); assert(window && window->alive);
    BYTE alpha = window->style & WS_EX_LAYERED && window->flags & LWA_ALPHA ? window->alpha : 255;
    if (destroyDuringSnapshot) { destroyDuringSnapshot = FALSE; destroyTarget(hwnd); }
    return alpha;
}
static boolean applyAlpha(Transparency* self, HWND hwnd, BYTE alpha) {
    (void)self; MockWindow* window = target(hwnd); assert(window && window->alive);
    window->style |= WS_EX_LAYERED; window->alpha = alpha; window->flags = LWA_ALPHA; window->color = 0; return TRUE;
}
static void refresh(Transparency* self, HWND hwnd) { (void)self; assert(mockIsWindow(hwnd)); refreshes++; }
static Transparency transparency = {.getWindowAlpha = readAlpha, .apply = applyAlpha, .refresh = refresh};

static void checkSnapshots(void) {
    Tracker tracker = new_Tracker();
    HWND opaque = createTarget(0, WS_EX_TOOLWINDOW, 255, 0, 0);
    tracker.track(&tracker, &transparency, opaque); assert(tracker.count == 1);
    assert(tracker.windows[0].originalAlpha == 255 && tracker.windows[0].originalExStyle == WS_EX_TOOLWINDOW);
    HANDLE token = tracker.windows[0].identityToken;
    applyAlpha(&transparency, opaque, 60);
    tracker.track(&tracker, &transparency, opaque);
    assert(tracker.count == 1 && tracker.windows[0].identityToken == token && tracker.windows[0].originalAlpha == 255);
    failRestore = TRUE;
    assert(!tracker.restoreWindow(&tracker, &transparency, opaque) && tracker.count == 1);
    failRestore = FALSE;
    assert(tracker.restoreWindow(&tracker, &transparency, opaque));
    assert(!tracker.count && targets[0].style == WS_EX_TOOLWINDOW && !mockGetProp(opaque, tracker.propertyName));

    HWND layered = createTarget(1, WS_EX_LAYERED | WS_EX_TOOLWINDOW, 180, LWA_ALPHA | LWA_COLORKEY, RGB(1,2,3));
    tracker.track(&tracker, &transparency, layered); applyAlpha(&transparency, layered, 60);
    tracker.track(&tracker, &transparency, layered);
    tracker.restoreAll(&tracker, &transparency);
    assert(targets[1].style == (WS_EX_LAYERED | WS_EX_TOOLWINDOW));
    assert(targets[1].alpha == 180 && targets[1].flags == (LWA_ALPHA | LWA_COLORKEY) && targets[1].color == RGB(1,2,3));
    assert(!tracker.windows && !tracker.count && !tracker.capacity && !liveAllocations);

    HWND colorOnly = createTarget(2, WS_EX_LAYERED, 11, LWA_COLORKEY, RGB(4,5,6));
    tracker.track(&tracker, &transparency, colorOnly);
    assert(tracker.windows[0].originalAlpha == 255);
    applyAlpha(&transparency, colorOnly, 80);
    assert(tracker.restoreWindow(&tracker, &transparency, colorOnly));
    assert(targets[2].flags == LWA_COLORKEY && targets[2].color == RGB(4,5,6));
    tracker.dispose(&tracker); tracker.dispose(&tracker); assert(!liveAllocations);
}

static void checkGrowthAndFailures(void) {
    Tracker tracker = new_Tracker();
    for (unsigned i = 0; i < 400; i++) {
        HWND hwnd = createTarget(i, 0, 255, 0, 0);
        tracker.track(&tracker, &transparency, hwnd); assert(tracker.isTracked(&tracker, hwnd));
        applyAlpha(&transparency, hwnd, 60);
    }
    assert(tracker.count == 400 && tracker.capacity >= 400);
    tracker.restoreAll(&tracker, &transparency);
    for (unsigned i = 0; i < 400; i++) assert(!(targets[i].style & WS_EX_LAYERED));
    assert(!liveAllocations);

    failAllocation = TRUE;
    HWND hwnd = createTarget(0, 0, 255, 0, 0);
    tracker.track(&tracker, &transparency, hwnd);
    assert(!tracker.windows && !tracker.count && !mockGetProp(hwnd, tracker.propertyName));
    failAllocation = FALSE;
    for (unsigned i = 0; i < TRACKER_INITIAL_CAPACITY; i++) tracker.track(&tracker, &transparency, createTarget(i, 0, 255, 0, 0));
    WindowAlpha* original = tracker.windows; size_t capacity = tracker.capacity;
    failAllocation = TRUE;
    hwnd = createTarget(TRACKER_INITIAL_CAPACITY, 0, 255, 0, 0);
    tracker.track(&tracker, &transparency, hwnd);
    assert(tracker.windows == original && tracker.capacity == capacity && tracker.count == TRACKER_INITIAL_CAPACITY);
    assert(!mockGetProp(hwnd, tracker.propertyName));
    // Stale windows are compacted before a grow, so OOM does not prevent reuse.
    destroyTarget((HWND)(UINT_PTR)1);
    tracker.track(&tracker, &transparency, hwnd);
    assert(tracker.count == TRACKER_INITIAL_CAPACITY && tracker.isTracked(&tracker, hwnd));
    failAllocation = FALSE;
    tracker.dispose(&tracker); assert(!liveAllocations);

    failProperty = TRUE;
    tracker.track(&tracker, &transparency, createTarget(0, 0, 255, 0, 0));
    assert(!tracker.count && targets[0].style == 0);
    failProperty = FALSE;
    targets[0].style = WS_EX_LAYERED; targets[0].noAttributes = TRUE;
    tracker.track(&tracker, &transparency, (HWND)(UINT_PTR)1);
    assert(!tracker.count && !mockGetProp((HWND)(UINT_PTR)1, tracker.propertyName));
    targets[0].noAttributes = FALSE; targets[0].style = 0;
    targets[0].style = WS_EX_LAYERED; targets[0].flags = 0;
    tracker.track(&tracker, &transparency, (HWND)(UINT_PTR)1);
    assert(!tracker.count && !mockGetProp((HWND)(UINT_PTR)1, tracker.propertyName));
    targets[0].style = 0;
    destroyDuringSnapshot = TRUE;
    tracker.track(&tracker, &transparency, (HWND)(UINT_PTR)1);
    assert(!tracker.count);
    tracker.dispose(&tracker); assert(!liveAllocations);
}

static void checkGenerationReuse(void) {
    Tracker tracker = new_Tracker(); HWND hwnd = createTarget(0, 0, 255, 0, 0);
    tracker.track(&tracker, &transparency, hwnd); HANDLE oldToken = tracker.windows[0].identityToken;
    DWORD pid = targets[0].process, tid = targets[0].thread;
    destroyTarget(hwnd);
    createTarget(0, WS_EX_LAYERED, 222, LWA_ALPHA, 0);
    assert(targets[0].process == pid && targets[0].thread == tid);
    unsigned before = mutations;
    tracker.restoreAll(&tracker, &transparency);
    assert(mutations == before && targets[0].alpha == 222 && targets[0].style == WS_EX_LAYERED);
    assert(!liveAllocations);
    tracker.track(&tracker, &transparency, hwnd);
    assert(tracker.windows[0].identityToken != oldToken);
    tracker.removeDestroyed(&tracker, hwnd); // Old destruction notification arrives late.
    assert(tracker.count == 1 && tracker.isTracked(&tracker, hwnd));
    applyAlpha(&transparency, hwnd, 80);
    tracker.restoreAll(&tracker, &transparency); assert(targets[0].alpha == 222);

    tracker.track(&tracker, &transparency, hwnd);
    destroyTarget(hwnd); createTarget(0, 0, 255, 0, 0);
    assert(!tracker.isTracked(&tracker, hwnd) && !tracker.count);
    tracker.track(&tracker, &transparency, hwnd);
    targets[0].thread++; // Token alone is insufficient when owner identity changes.
    assert(!tracker.isTracked(&tracker, hwnd));
    tracker.dispose(&tracker);

    createTarget(0, 0, 255, 0, 0);
    Tracker other = new_Tracker(); assert(strcmp(tracker.propertyName, other.propertyName));
    tracker.track(&tracker, &transparency, hwnd); other.track(&other, &transparency, hwnd);
    tracker.remove(&tracker, hwnd);
    assert(!mockGetProp(hwnd, tracker.propertyName) && other.isTracked(&other, hwnd));
    tracker.dispose(&tracker); other.dispose(&other);
    assert(!liveAllocations);
}

int main(void) {
    _set_error_mode(_OUT_TO_STDERR);
    checkSnapshots(); checkGrowthAndFailures(); checkGenerationReuse();
    Tracker empty = new_Tracker(); empty.track(&empty, &transparency, NULL);
    assert(!empty.count && !empty.windows); empty.dispose(&empty);
    assert(!liveAllocations);
    printf("Tracker lifecycle passed: 400 windows, snapshot/color-key restoration, same-owner HWND reuse, delayed events, OOM and cleanup (%u allocations).\n", allocationCalls);
    return 0;
}
