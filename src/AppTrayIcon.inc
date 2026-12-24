/* Private App implementation; included only by App.c in dependency order. */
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
