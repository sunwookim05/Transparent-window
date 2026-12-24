/* Private App implementation; included only by App.c in dependency order. */
static void updateShareTrayTooltip(App* self,BOOL force) {
    static HWND owner;
    static WCHAR previous[128];
    if (!self || !self->trayIconAdded) return;
    InputShareSnapshot share; InputShare_snapshot(self->inputShare,&share);
    WCHAR tip[128]; BOOL ko=effectiveLanguage(self) == LANGUAGE_KOREAN;
    if (!share.enabled) lstrcpyW(tip,L"System Transparency");
    else {
        const WCHAR* current=share.receiving ? (ko ? L"입력 받는 중" : L"Receiving input") :
            !share.edgeSwitching ? (ko ? L"경계 넘김 꺼짐" : L"Screen edges off") :
            share.controlling && share.activeComputer > 0 && share.activeComputer < 4 ? share.computers[share.activeComputer].name :
            (ko ? L"이 PC" : L"This PC");
        swprintf(tip,128,ko ? L"System Transparency\nPC 공유 %d/4 · %.60ls" : L"System Transparency\nPC sharing %d/4 · %.60ls",share.connectedComputers,current);
    }
    if (!force && owner == self->trayWindow && !wcscmp(previous,tip)) return;
    NOTIFYICONDATAW data={0}; data.cbSize=sizeof(data); data.hWnd=self->trayWindow; data.uID=TRAY_ID; data.uFlags=NIF_TIP;
    lstrcpynW(data.szTip,tip,128);
    if (Shell_NotifyIconW(NIM_MODIFY,&data)) { owner=self->trayWindow; lstrcpynW(previous,tip,128); }
}

static void makeTrayIconData(App* self, NOTIFYICONDATAA* data) {
    ZeroMemory(data, sizeof(*data));

    data->cbSize = sizeof(*data);
    data->hWnd = self->trayWindow;
    data->uID = TRAY_ID;
    data->uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    data->uCallbackMessage = WM_TRAY;

    data->hIcon = (HICON)LoadImage(GetModuleHandle(null), MAKEINTRESOURCE(102), IMAGE_ICON,
        GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR | LR_SHARED);

    if (!data->hIcon)
        data->hIcon = LoadIcon(null, IDI_APPLICATION);

    strcpy(data->szTip, "System Transparency");
}

static boolean addTrayIcon(App* self) {
    NOTIFYICONDATAA data;
    makeTrayIconData(self, &data);

    if (Shell_NotifyIconA(NIM_ADD, &data)) {
        data.uVersion = NOTIFYICON_VERSION_4;
        self->trayIconV4 = Shell_NotifyIconA(NIM_SETVERSION, &data) != FALSE;
        self->trayIconAdded = true;
        updateShareTrayTooltip(self,TRUE);
        KillTimer(self->trayWindow, TRAY_RETRY_TIMER_ID);
        return true;
    }

    self->trayIconAdded = false;
    self->trayIconV4 = false;
    SetTimer(self->trayWindow, TRAY_RETRY_TIMER_ID, 2000, null);
    return false;
}

static void removeTrayIcon(App* self) {
    NOTIFYICONDATAA data;
    makeTrayIconData(self, &data);

    Shell_NotifyIconA(NIM_DELETE, &data);
    self->trayIconAdded = false;
}

static boolean isTrayContextMenu(App* self, LPARAM l) {
    UINT event = LOWORD(l);
    if (self->trayIconV4)
        return event == WM_CONTEXTMENU && HIWORD(l) == TRAY_ID;
    return l == WM_RBUTTONUP || l == WM_CONTEXTMENU ||
        event == WM_RBUTTONUP || event == WM_CONTEXTMENU;
}

static boolean isTrayDashboard(App* self, LPARAM l) {
    UINT event=LOWORD(l);
    if (self->trayIconV4 && HIWORD(l) != TRAY_ID) return false;
    return event == NIN_SELECT || event == NIN_KEYSELECT || (!self->trayIconV4 && event == WM_LBUTTONUP);
}
