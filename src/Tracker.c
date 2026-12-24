#include <windows.h>
#include <limits.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "Tracker.h"

static volatile LONG trackerSequence;

static boolean identityMatches(Tracker* self, const WindowAlpha* original) {
    DWORD processId = 0;
    if (!IsWindow(original->hwnd)) return false;
    DWORD threadId = GetWindowThreadProcessId(original->hwnd, &processId);
    return threadId == original->threadId && processId == original->processId &&
        GetPropA(original->hwnd, self->propertyName) == original->identityToken;
}

static void releaseIdentity(Tracker* self, const WindowAlpha* original) {
    // Never remove a property from a new window that reused the numeric HWND.
    if (identityMatches(self, original)) RemovePropA(original->hwnd, self->propertyName);
}

static void eraseRecord(Tracker* self, int index) {
    if (index + 1 < self->count)
        memmove(self->windows + index, self->windows + index + 1,
            (size_t)(self->count - index - 1) * sizeof(*self->windows));
    self->count--;
}

static boolean isTracked(Tracker* self, HWND hwnd) {
    for (int i = 0; i < self->count; i++) {
        if (self->windows[i].hwnd != hwnd) continue;
        if (identityMatches(self, &self->windows[i])) return true;
        eraseRecord(self, i);
        return false;
    }
    return false;
}

static void pruneDestroyed(Tracker* self) {
    int kept = 0;
    for (int i = 0; i < self->count; i++) {
        if (!identityMatches(self, &self->windows[i])) continue;
        if (kept != i) self->windows[kept] = self->windows[i];
        kept++;
    }
    self->count = kept;
}

static boolean reserveRecord(Tracker* self) {
    if ((size_t)self->count < self->capacity) return true;
    // Destroy notifications can be delayed or missed. Reclaim stale snapshots
    // before growing rather than retaining dead windows indefinitely.
    pruneDestroyed(self);
    if ((size_t)self->count < self->capacity) return true;
    size_t maxCapacity = min((size_t)INT_MAX, SIZE_MAX / sizeof(*self->windows));
    if ((size_t)self->count >= maxCapacity) return false;
    size_t capacity = self->capacity ? self->capacity : TRACKER_INITIAL_CAPACITY;
    if (capacity > maxCapacity) capacity = maxCapacity;
    if (capacity <= (size_t)self->count)
        capacity = capacity > maxCapacity / 2 ? maxCapacity : capacity * 2;
    WindowAlpha* windows = realloc(self->windows, capacity * sizeof(*windows));
    if (!windows) return false;
    self->windows = windows;
    self->capacity = capacity;
    return true;
}

static void track(Tracker* self, Transparency* transparency, HWND hwnd) {
    if (!IsWindow(hwnd) || self->isTracked(self, hwnd) || !reserveRecord(self)) return;

    WindowAlpha original = {0};
    original.hwnd = hwnd;
    original.threadId = GetWindowThreadProcessId(hwnd, &original.processId);
    if (!original.threadId || !original.processId) return;
    self->nextIdentity++;
    if (!self->nextIdentity) self->nextIdentity++;
    original.identityToken = (HANDLE)self->nextIdentity;
    // Properties are destroyed with their window, unlike a numeric HWND, PID
    // or TID. Refuse to modify a target whose generation cannot be marked.
    if (!SetPropA(hwnd, self->propertyName, original.identityToken)) return;

    original.originalAlpha = transparency->getWindowAlpha(transparency, hwnd);
    original.originalExStyle = GetWindowLong(hwnd, GWL_EXSTYLE);
    if ((original.originalExStyle & WS_EX_LAYERED) &&
        (!GetLayeredWindowAttributes(hwnd, &original.originalColorKey, &original.originalAlpha, &original.originalFlags) ||
         !(original.originalFlags & (LWA_ALPHA | LWA_COLORKEY)))) {
        // Per-pixel layered windows may not expose restorable LWA attributes.
        // Leave them untouched instead of guessing their original alpha.
        releaseIdentity(self, &original);
        return;
    }
    if (!(original.originalFlags & LWA_ALPHA)) original.originalAlpha = ALPHA_OPAQUE;
    if (!identityMatches(self, &original)) {
        releaseIdentity(self, &original);
        return;
    }
    self->windows[self->count++] = original;
}

static void dispose(Tracker* self) {
    for (int i = 0; i < self->count; i++) releaseIdentity(self, &self->windows[i]);
    free(self->windows);
    self->windows = NULL;
    self->count = 0;
    self->capacity = 0;
}

static boolean restoreState(Tracker* self, Transparency* transparency, const WindowAlpha* original) {
    if (!identityMatches(self, original)) return false;
    if (!(original->originalExStyle & WS_EX_LAYERED)) {
        LONG current = GetWindowLong(original->hwnd, GWL_EXSTYLE);
        SetLastError(ERROR_SUCCESS);
        if (!SetWindowLong(original->hwnd, GWL_EXSTYLE, current & ~WS_EX_LAYERED) &&
            GetLastError() != ERROR_SUCCESS) return false;
    } else if (!SetLayeredWindowAttributes(original->hwnd, original->originalColorKey,
            original->originalAlpha, original->originalFlags)) {
        return false;
    }
    transparency->refresh(transparency, original->hwnd);
    RedrawWindow(original->hwnd, NULL, NULL, RDW_INVALIDATE | RDW_FRAME | RDW_ALLCHILDREN);
    return true;
}

static boolean restoreWindow(Tracker* self, Transparency* transparency, HWND hwnd) {
    for (int i = 0; i < self->count; i++) {
        if (self->windows[i].hwnd != hwnd) continue;
        if (!identityMatches(self, &self->windows[i])) {
            eraseRecord(self, i);
            return false;
        }
        if (!restoreState(self, transparency, &self->windows[i])) return false;
        releaseIdentity(self, &self->windows[i]);
        eraseRecord(self, i);
        return true;
    }
    return false;
}

static void restoreAll(Tracker* self, Transparency* transparency) {
    for (int i = 0; i < self->count; i++) restoreState(self, transparency, &self->windows[i]);
    dispose(self);
}

static void removeWindow(Tracker* self, HWND hwnd) {
    for (int i = 0; i < self->count; i++) {
        if (self->windows[i].hwnd != hwnd) continue;
        releaseIdentity(self, &self->windows[i]);
        eraseRecord(self, i);
        return;
    }
}

static void removeDestroyed(Tracker* self, HWND hwnd) {
    for (int i = 0; i < self->count; i++) {
        if (self->windows[i].hwnd != hwnd) continue;
        if (!identityMatches(self, &self->windows[i])) eraseRecord(self, i);
        return;
    }
}

Tracker new_Tracker(void) {
    Tracker tracker = {
        .windows = NULL,
        .count = 0,
        .capacity = 0,
        .nextIdentity = 0,
        .isTracked = isTracked,
        .track = track,
        .remove = removeWindow,
        .removeDestroyed = removeDestroyed,
        .restoreWindow = restoreWindow,
        .restoreAll = restoreAll,
        .dispose = dispose
    };
    DWORD sequence = (DWORD)InterlockedIncrement(&trackerSequence);
    snprintf(tracker.propertyName, sizeof(tracker.propertyName),
        "SystemTransparency.Tracker.%lu.%lu", GetCurrentProcessId(), sequence);
    return tracker;
}
