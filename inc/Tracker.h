#include "main.h"
#include "Transparency.h"

#ifndef __TRACKER_H
#define __TRACKER_H

/* Kept for source compatibility; tracking is no longer limited to this value. */
#define MAX_TRACKED_WINDOWS 256
#define TRACKER_INITIAL_CAPACITY 64
#define TRACKER_PROPERTY_NAME_SIZE 96

typedef struct {
    HWND hwnd;
    BYTE originalAlpha;
    LONG originalExStyle;
    COLORREF originalColorKey;
    DWORD originalFlags;
    DWORD processId;
    DWORD threadId;
    HANDLE identityToken;
} WindowAlpha;

/* UI-thread-owned. Do not shallow-copy a Tracker after it owns records. */
typedef struct TRACKER {
    WindowAlpha* windows;
    int count;
    size_t capacity;
    UINT_PTR nextIdentity;
    char propertyName[TRACKER_PROPERTY_NAME_SIZE];

    boolean (*isTracked)(struct TRACKER*, HWND);
    void (*track)(struct TRACKER*, Transparency*, HWND);
    void (*remove)(struct TRACKER*, HWND);
    /* Ignore delayed destroy events referring to an HWND's new generation. */
    void (*removeDestroyed)(struct TRACKER*, HWND);
    /* Restore and forget one window; retain its record if restoration fails. */
    boolean (*restoreWindow)(struct TRACKER*, Transparency*, HWND);
    void (*restoreAll)(struct TRACKER*, Transparency*);
    /* Release metadata/properties only. Use restoreAll to undo transparency. */
    void (*dispose)(struct TRACKER*);
} Tracker;

Tracker new_Tracker(void);

#endif
