/* Private App implementation; included only by App.c in dependency order. */
static boolean isAutoTarget(App* self, HWND hwnd) {
    return self->transparency.isTarget(&self->transparency, hwnd) && !gameProtectionBlocks(self,hwnd);
}

static boolean isOwnTrayMenu(HWND hwnd) {
    char cls[64] = {0};
    GetClassNameA(hwnd, cls, sizeof(cls));
    return (!strcmp(cls, "#32768") || !strcmp(cls, "TransparencyContextSurface")) &&
        GetWindowThreadProcessId(hwnd, NULL) == GetCurrentThreadId();
}

static boolean isPopupMenuWindow(HWND hwnd) {
    char cls[128];
    LONG exStyle;
    LONG style;

    if (!IsWindow(hwnd))
        return false;

    GetClassNameA(hwnd, cls, sizeof(cls));
    if (!strcmp(cls, "TransparencyContextSurface"))
        return isOwnTrayMenu(hwnd);
    if (!strcmp(cls, "#32768"))
        return true;
    if (!strcmp(cls, "NotifyIconOverflowWindow") || !strcmp(cls, "TopLevelWindowForOverflowXamlIsland"))
        /* ShellTap owns the background. Layering this HWND would fade icons
         * and override the independently saved hidden-icons setting. */
        return false;

    exStyle = GetWindowLong(hwnd, GWL_EXSTYLE);
    style = GetWindowLong(hwnd, GWL_STYLE);

    if (!(style & WS_POPUP) || (exStyle & WS_EX_APPWINDOW))
        return false;

    return strstr(cls, "Popup") ||
        strstr(cls, "Flyout") ||
        strstr(cls, "Menu");
}

static BYTE getCurrentAlpha(App* self) {
    if (self->settings.preset == PRESET_CUSTOM)
        return self->settings.customAlpha;

    return self->transparency.presetToAlpha(&self->transparency, self->settings.preset);
}

static boolean applyTrackedAlpha(App* self, HWND hwnd, BYTE alpha) {
    if (!IsWindow(hwnd)) return false;
    if (gameProtectionBlocks(self,hwnd)) {
        self->tracker.restoreWindow(&self->tracker,&self->transparency,hwnd);
        return false;
    }
    self->tracker.track(&self->tracker, &self->transparency, hwnd);
    if (!self->tracker.isTracked(&self->tracker, hwnd)) return false;
    return self->transparency.apply(&self->transparency, hwnd, alpha);
}

static void applyPopupTransparency(App* self, HWND hwnd) {
    BYTE alpha;

    if (!self || (!self->settings.popupTransparency && !isOwnTrayMenu(hwnd)) || !isPopupMenuWindow(hwnd))
        return;

    alpha = getCurrentAlpha(self);
    applyTrackedAlpha(self, hwnd, alpha);
}

static BOOL CALLBACK enumExplorerWindows(HWND hwnd, LPARAM lParam) {
    App* self = (App*)lParam;

    if (!IsWindow(hwnd) || !IsWindowVisible(hwnd))
        return true;

    if (!self->settings.explorerAuto)
        return true;

    if (!isAutoTarget(self, hwnd))
        return true;

    BYTE alpha = getCurrentAlpha(self);
    applyTrackedAlpha(self, hwnd, alpha);
    return true;
}

static BOOL CALLBACK applyExplorerAutoWindow(HWND hwnd, LPARAM lParam) {
    App* self = (App*)lParam;

    if (isAutoTarget(self, hwnd)) {
        BYTE alpha = self->settings.explorerAuto ?
            getCurrentAlpha(self) :
            ALPHA_OPAQUE;

        applyTrackedAlpha(self, hwnd, alpha);
        self->transparency.refresh(&self->transparency, hwnd);

    }

    if (isPopupMenuWindow(hwnd)) {
        if (self->settings.popupTransparency || isOwnTrayMenu(hwnd))
            applyPopupTransparency(self, hwnd);
        else
            self->tracker.restoreWindow(&self->tracker, &self->transparency, hwnd);
    }

    return true;
}

static void applyExplorerAutoAll(App* self) {
    syncGameProtection(self);
    restoreProtectedGameWindows(self);
    EnumWindows(applyExplorerAutoWindow, (LPARAM)self);
}

static void CALLBACK winEventCallback(HWINEVENTHOOK hook, DWORD event, HWND hwnd, LONG obj, LONG child, DWORD tid, DWORD time) {
    char cls[128];
    App* self = appContext;

    (void)hook;
    (void)child;
    (void)tid;
    (void)time;

    if (!self)
        return;

    if (event == EVENT_OBJECT_DESTROY && obj == OBJID_WINDOW) {
        self->tracker.removeDestroyed(&self->tracker, hwnd);
        return;
    }
    if (!IsWindow(hwnd)) return;

    GetClassNameA(hwnd, cls, sizeof(cls));

    if (((event == EVENT_OBJECT_SHOW && obj == OBJID_WINDOW) ||
         event == EVENT_SYSTEM_MENUPOPUPSTART) && isPopupMenuWindow(hwnd)) {
        // Menu windows can be reused and Windows can reset their layered alpha.
        // Reapply on every opening, preserving the first snapshot in the tracker.
        if (!isOwnTrayMenu(hwnd)) applyPopupTransparency(self, hwnd);
        return;
    }

    if (obj == OBJID_WINDOW && IsWindowVisible(hwnd) && isAutoTarget(self, hwnd)) {
        if (!strcmp(cls, "TaskSwitcherWnd") || !strcmp(cls, "MultitaskingViewFrame"))
            return;

        if (!self->settings.explorerAuto)
            return;

        applyTrackedAlpha(self, hwnd, getCurrentAlpha(self));
    }

}
