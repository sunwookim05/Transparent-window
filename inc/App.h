#include "main.h"
#include "Settings.h"
#include "Transparency.h"
#include "Tracker.h"
#include "InputShare.h"

#ifndef __APP_H
#define __APP_H

typedef struct APP {
    Settings settings;
    Transparency transparency;
    Tracker tracker;
    InputShare* inputShare;
    struct GameProtection* gameProtection;

    volatile boolean ctrlDown;
    volatile boolean altDown;
    volatile boolean shiftDown;
    volatile boolean winDown;
    volatile boolean winUsed;
    volatile boolean shuttingDown;

    HHOOK keyHook;
    HHOOK mouseHook;
    HWINEVENTHOOK winEventHook;
    HWINEVENTHOOK popupEventHook;
    HWINEVENTHOOK foregroundEventHook;
    HWND trayWindow;
    boolean trayIconAdded;
    boolean trayIconV4;
    UINT taskbarCreatedMessage;

    void (*load)(struct APP*);
    void (*run)(struct APP*);
    void (*applyExplorerAutoAll)(struct APP*);
} App;

App new_App(void);

#endif
