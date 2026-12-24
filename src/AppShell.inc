/* Private App implementation; included only by App.c in dependency order.
 *
 * Opacity of the taskbar, Start and notification center backgrounds. Windows 11
 * draws them with XAML in several processes. The bundled ShellTap.dll is
 * attached to each of them and is told a level; it does the actual work.
 *
 * Finding and attaching to processes can block, and the UI thread serves the
 * low-level input hooks, so all of that happens on a worker thread. The UI
 * thread only publishes the wanted levels. */
#define IDR_SHELL_TAP 202
#define SHELL_SCAN_MS 2000
#define SHELL_LEVEL_UNKNOWN (-2)
#define SHELL_HOST_LIMIT 8
/* Before these builds the taskbar, or everything, was not drawn with XAML. */
#define SHELL_XAML_TASKBAR_BUILD 22621
#define SHELL_XAML_BUILD 22000


typedef HRESULT (WINAPI* InitializeXamlDiagnosticsExProc)(LPCWSTR, DWORD, LPCWSTR, LPCWSTR, CLSID, LPCWSTR);

/* A process to attach to. */
typedef struct {
    const WCHAR* executable; // NULL: whichever process owns the taskbar.
    ShellArea area;
    DWORD processId;
    HWND control;
    int sentLevels[SHELL_AREA_COUNT];
    ULONGLONG nextAttach;
    int attempts;
} ShellHost;

/* Belongs to the worker thread. */
typedef struct {
    ShellHost items[SHELL_HOST_LIMIT];
    int count;
    ULONGLONG lastScan;
    int quietScans; // Scans in a row that found nothing new. Each doubles the wait.
} ShellHosts;

static const ShellHost shellHostList[] = {
    {.executable = L"StartMenuExperienceHost.exe", .area = SHELL_START},
    {.executable = L"SearchHost.exe", .area = SHELL_START},
    {.executable = L"ShellExperienceHost.exe", .area = SHELL_NOTIFICATIONS},
    {.executable = L"ShellHost.exe", .area = SHELL_NOTIFICATIONS}, // Quick settings since 24H2.
    {.executable = null, .area = SHELL_TASKBAR}, // Last: left out on Windows 10.
};

static volatile LONG shellLevels[SHELL_AREA_COUNT] = {
    SHELL_LEVEL_OFF, SHELL_LEVEL_OFF, SHELL_LEVEL_OFF,
    SHELL_LEVEL_OFF, SHELL_LEVEL_OFF, SHELL_LEVEL_OFF
};

static boolean hostUsesArea(const ShellHost* host, ShellArea area) {
    return !wcscmp(shellAreaGroup(host->area), shellAreaGroup(area));
}

static boolean hostEnabled(const ShellHost* host) {
    for (int i = 0; i < SHELL_AREA_COUNT; i++)
        if (hostUsesArea(host, (ShellArea)i) && shellLevels[i] != SHELL_LEVEL_OFF) return true;
    return false;
}

static volatile LONG shellStopping = false;
static volatile LONG shellUnattached = false;
static HANDLE shellWake = null;
static HANDLE shellThread = null;

static DWORD windowsBuild(void) {
    typedef LONG (WINAPI* RtlGetVersionProc)(OSVERSIONINFOW*);
    static DWORD build = 0;
    if (!build) {
        // GetVersionEx reports Windows 8 without a compatibility manifest.
        OSVERSIONINFOW version = {.dwOSVersionInfoSize = sizeof(version)};
        RtlGetVersionProc query = (RtlGetVersionProc)(void*)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion");
        if (query && query(&version) >= 0) build = version.dwBuildNumber;
    }
    return build;
}

static boolean shellAreaSupported(ShellArea area) {
    return area == SHELL_TASKBAR || windowsBuild() >=
        (area == SHELL_TRAY ? SHELL_XAML_TASKBAR_BUILD : SHELL_XAML_BUILD);
}

static boolean getShellTapFolder(WCHAR* out, size_t count) {
    WCHAR localAppData[MAX_PATH];
    if (SHGetFolderPathW(null, CSIDL_LOCAL_APPDATA, null, SHGFP_TYPE_CURRENT, localAppData) != S_OK) return false;
    int length = swprintf(out, count, L"%ls\\SystemTransparency", localAppData);
    return length > 0 && (size_t)length < count;
}

/* Deletes extracted DLLs except keep. The shell may still have one loaded; when
 * uninstalling, such a file is deleted by the next restart of Windows. */
static void removeShellTapFiles(const WCHAR* keep, boolean atRestart) {
    WCHAR folder[MAX_PATH], path[MAX_PATH * 2];
    WIN32_FIND_DATAW found;
    if (!getShellTapFolder(folder, MAX_PATH)) return;
    swprintf(path, MAX_PATH * 2, L"%ls\\ShellTap-*.dll", folder);
    HANDLE search = FindFirstFileW(path, &found);
    if (search == INVALID_HANDLE_VALUE) return;
    do {
        swprintf(path, MAX_PATH * 2, L"%ls\\%ls", folder, found.cFileName);
        if (keep && !lstrcmpiW(path, keep)) continue;
        if (!DeleteFileW(path) && atRestart) MoveFileExW(path, null, MOVEFILE_DELAY_UNTIL_REBOOT);
    } while (FindNextFileW(search, &found));
    FindClose(search);
}

static boolean fileHasContent(const WCHAR* path, const void* data, DWORD size) {
    HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, null, OPEN_EXISTING, 0, null);
    if (file == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER length;
    boolean same = false;
    if (GetFileSizeEx(file, &length) && length.QuadPart == size) {
        void* buffer = malloc(size);
        DWORD read = 0;
        same = buffer && ReadFile(file, buffer, size, &read, null) && read == size && !memcmp(buffer, data, size);
        free(buffer);
    }
    CloseHandle(file);
    return same;
}

/* Writes the bundled DLL next to the installed executable. Its name contains a
 * hash of the content because the shell may still have another version loaded. */
static boolean extractShellTap(WCHAR* out, size_t count) {
    // Full access for SYSTEM and administrators. Users and app containers, in
    // which parts of the shell run, may only read and execute.
    static const WCHAR access[] = L"D:P(A;;FA;;;SY)(A;;FA;;;BA)(A;;0x1200a9;;;BU)(A;;0x1200a9;;;AC)(A;;0x1200a9;;;S-1-15-2-2)";
    HRSRC resource = FindResourceA(null, MAKEINTRESOURCEA(IDR_SHELL_TAP), (LPCSTR)RT_RCDATA);
    HGLOBAL loaded = resource ? LoadResource(null, resource) : null;
    const BYTE* data = loaded ? LockResource(loaded) : null;
    DWORD size = resource ? SizeofResource(null, resource) : 0;
    WCHAR folder[MAX_PATH];
    if (!data || !size || !getShellTapFolder(folder, MAX_PATH)) return false;

    DWORD hash = 2166136261u; // FNV-1a
    for (DWORD i = 0; i < size; i++) hash = (hash ^ data[i]) * 16777619u;
    int length = swprintf(out, count, L"%ls\\ShellTap-%08lx.dll", folder, hash);
    if (length <= 0 || (size_t)length >= count) return false;
    if (fileHasContent(out, data, size)) {
        // An update cannot delete the previous version while it is in use.
        removeShellTapFiles(out, false);
        return true;
    }

    SECURITY_ATTRIBUTES security = {.nLength = sizeof(security)};
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(access, SDDL_REVISION_1, &security.lpSecurityDescriptor, null))
        return false;
    CreateDirectoryW(folder, null);
    DeleteFileW(out); // Overwriting would keep the permissions of a foreign file.
    HANDLE file = CreateFileW(out, GENERIC_WRITE, 0, &security, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, null);
    LocalFree(security.lpSecurityDescriptor);
    if (file == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    boolean ok = WriteFile(file, data, size, &written, null) && written == size;
    CloseHandle(file);
    if (ok) removeShellTapFiles(out, false);
    else DeleteFileW(out);
    return ok;
}

static HWND findShellControl(DWORD processId) {
    HWND window = null;
    while ((window = FindWindowExW(HWND_MESSAGE, window, SHELL_TAP_CONTROL_CLASS, null)) != null) {
        DWORD owner = 0;
        GetWindowThreadProcessId(window, &owner);
        if (owner == processId) return window;
    }
    return null;
}

/* Windows suspends parts of the shell while they are not displayed. Attaching
 * to a suspended process fails after a delay, so it waits for its next use. */
static boolean isProcessSuspended(DWORD processId) {
    typedef LONG (WINAPI* QueryProc)(HANDLE, int, void*, ULONG, ULONG*);
    // PROCESS_EXTENDED_BASIC_INFORMATION; bit 4 of its flags is IsFrozen.
    struct { SIZE_T size; void* basic[6]; ULONG flags; } information = {.size = sizeof(information)};
    QueryProc query = (QueryProc)(void*)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQueryInformationProcess");
    HANDLE process = query ? OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, false, processId) : null;
    if (!process) return false;
    boolean suspended = query(process, 0, &information, sizeof(information), null) >= 0 && (information.flags & 0x10);
    CloseHandle(process);
    return suspended;
}

/* Returns whether a process was started or has ended since the last scan. */
static boolean findShellProcesses(ShellHosts* hosts) {
    DWORD session = 0, found[SHELL_HOST_LIMIT] = {0};
    HWND taskbar = FindWindowW(L"Shell_TrayWnd", null);
    PROCESSENTRY32W entry = {.dwSize = sizeof(entry)};
    ProcessIdToSessionId(GetCurrentProcessId(), &session);
    for (int i = 0; i < hosts->count; i++)
        if (!hosts->items[i].executable && taskbar) GetWindowThreadProcessId(taskbar, &found[i]);
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) return false;
    for (BOOL more = Process32FirstW(snapshot, &entry); more; more = Process32NextW(snapshot, &entry)) {
        for (int i = 0; i < hosts->count; i++) {
            DWORD owner;
            if (hosts->items[i].executable && !lstrcmpiW(entry.szExeFile, hosts->items[i].executable) &&
                ProcessIdToSessionId(entry.th32ProcessID, &owner) && owner == session)
                found[i] = entry.th32ProcessID;
        }
    }
    CloseHandle(snapshot);
    boolean changed = false;
    for (int i = 0; i < hosts->count; i++) {
        ShellHost* host = &hosts->items[i];
        if (host->processId == found[i]) continue;
        host->processId = found[i];
        host->nextAttach = host->attempts = 0;
        changed = true;
    }
    return changed;
}

static void attachShellHost(ShellHost* host, InitializeXamlDiagnosticsExProc attach) {
    WCHAR dll[MAX_PATH];
    if (!extractShellTap(dll, MAX_PATH)) return;
    // An endpoint serves one client. Others belong to similar tools, or to an
    // earlier version of this one.
    for (int i = 1; i <= 32; i++) {
        WCHAR endpoint[40];
        ULONGLONG begin = GetTickCount64();
        swprintf(endpoint, 40, L"VisualDiagConnection%d", i);
        HRESULT result = attach(endpoint, host->processId, L"", dll, CLSID_ShellTap, shellAreaGroup(host->area));
        if (SUCCEEDED(result)) {
            // The DLL starts asynchronously.
            for (int wait = 0; wait < 50 && !(host->control = findShellControl(host->processId)); wait++) Sleep(20);
            return;
        }
        if (result != HRESULT_FROM_WIN32(ERROR_NOT_FOUND) || GetTickCount64() - begin > 500) return;
    }
}

/* Windows 10 taskbar: the accent policy tints it with a color and an alpha. */
static void applyTaskbarAccent(int level) {
    typedef struct { int state, flags; DWORD color; int animation; } AccentPolicy;
    typedef struct { int attribute; void* data; SIZE_T size; } CompositionAttribute;
    typedef BOOL (WINAPI* SetCompositionProc)(HWND, CompositionAttribute*);
    SetCompositionProc set = (SetCompositionProc)(void*)GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetWindowCompositionAttribute");
    if (!set) return;
    AccentPolicy policy = {0}; // ACCENT_DISABLED
    if (level != SHELL_LEVEL_OFF) {
        policy.state = 2; // ACCENT_ENABLE_TRANSPARENTGRADIENT
        policy.flags = 2;
        policy.color = (DWORD)level << 24;
    }
    CompositionAttribute attribute = {19 /* WCA_ACCENT_POLICY */, &policy, sizeof(policy)};
    const WCHAR* classes[] = {L"Shell_TrayWnd", L"Shell_SecondaryTrayWnd"};
    for (int i = 0; i < 2; i++) {
        HWND window = null;
        while ((window = FindWindowExW(null, window, classes[i], null)) != null) {
            set(window, &attribute);
            // Makes the taskbar paint its own background again.
            if (level == SHELL_LEVEL_OFF) SendNotifyMessageW(window, WM_DWMCOLORIZATIONCOLORCHANGED, 0, 0);
        }
    }
}

/* Returns whether an enabled area still has a process to attach to. Such a
 * process may not exist at all, or stay suspended for hours, so looking for it
 * must not cost anything noticeable. Whatever woke the worker early, a changed
 * setting or another foreground window, is a reason to look again soon. */
static boolean updateShellHosts(ShellHosts* hosts, HWND owner, InitializeXamlDiagnosticsExProc attach, boolean woken) {
    boolean search = false, unattached = false;
    if (woken) hosts->quietScans = 0;
    for (int i = 0; i < hosts->count; i++) {
        ShellHost* host = &hosts->items[i];
        DWORD process = 0;
        if (host->control) GetWindowThreadProcessId(host->control, &process);
        if (host->control && process != host->processId) { // The process has exited.
            host->control = null;
            host->processId = 0;
            hosts->quietScans = 0;
        }
        if (host->control || !hostEnabled(host)) continue;
        if (host->processId && isProcessSuspended(host->processId)) continue;
        search = true;
        // Identify a process again before attaching: its ID may have been reused.
        if (host->processId && GetTickCount64() >= host->nextAttach) hosts->quietScans = 0;
    }
    if (search && GetTickCount64() >= hosts->lastScan + ((ULONGLONG)SHELL_SCAN_MS << min(hosts->quietScans, 4))) {
        hosts->quietScans = findShellProcesses(hosts) ? 0 : hosts->quietScans + 1;
        hosts->lastScan = GetTickCount64();
    }
    for (int i = 0; i < hosts->count; i++) {
        ShellHost* host = &hosts->items[i];
        if (!host->control) {
            if (!hostEnabled(host)) continue;
            for (int j = 0; j < SHELL_AREA_COUNT; j++) host->sentLevels[j] = SHELL_LEVEL_UNKNOWN;
            if (host->processId && !(host->control = findShellControl(host->processId)) &&
                GetTickCount64() >= host->nextAttach && !isProcessSuspended(host->processId)) {
                attachShellHost(host, attach);
                // A process may still be starting; one that keeps refusing is left alone.
                host->nextAttach = GetTickCount64() + ((ULONGLONG)SHELL_SCAN_MS << min(host->attempts++, 6));
            }
            if (!host->control) { unattached = true; continue; }
        }
        // Only changes are sent: messages to a suspended process would pile up.
        for (int j = 0; j < SHELL_AREA_COUNT; j++) {
            if (!hostUsesArea(host, (ShellArea)j)) continue;
            int level = shellLevels[j];
            if (level != host->sentLevels[j] && PostMessageW(host->control,
                    WM_SHELL_TAP_LEVEL + j, (WPARAM)(LONG_PTR)level, (LPARAM)owner))
                host->sentLevels[j] = level;
        }
    }
    return unattached;
}

static DWORD WINAPI shellWorker(LPVOID owner) {
    ShellHosts hosts = {.count = sizeof(shellHostList) / sizeof(shellHostList[0])};
    memcpy(hosts.items, shellHostList, sizeof(shellHostList));
    boolean accentTaskbar = windowsBuild() < SHELL_XAML_TASKBAR_BUILD, accentApplied = false;
    if (accentTaskbar) hosts.count--;
    HRESULT com = CoInitializeEx(null, COINIT_MULTITHREADED);
    HMODULE xaml = windowsBuild() >= SHELL_XAML_BUILD ? LoadLibraryExW(L"Windows.UI.Xaml.dll", null, LOAD_LIBRARY_SEARCH_SYSTEM32) : null;
    InitializeXamlDiagnosticsExProc attach = xaml ?
        (InitializeXamlDiagnosticsExProc)(void*)GetProcAddress(xaml, "InitializeXamlDiagnosticsEx") : null;

    boolean woken = true;
    for (;;) {
        // Read first, so that the last pass sees the levels switched off.
        boolean stopping = shellStopping != false, enabled = false;
        if (attach) shellUnattached = updateShellHosts(&hosts, (HWND)owner, attach, woken);
        if (accentTaskbar) {
            // Explorer resets the policy now and then, so it is applied again.
            int level = shellLevels[SHELL_TASKBAR];
            if (level != SHELL_LEVEL_OFF || accentApplied) applyTaskbarAccent(level);
            accentApplied = level != SHELL_LEVEL_OFF;
        }
        if (stopping) break;
        for (int i = 0; i < SHELL_AREA_COUNT; i++) enabled |= shellLevels[i] != SHELL_LEVEL_OFF;
        woken = WaitForSingleObject(shellWake, enabled ? SHELL_SCAN_MS : INFINITE) == WAIT_OBJECT_0;
    }
    if (SUCCEEDED(com)) CoUninitialize();
    return 0;
}

static boolean* shellAreaSetting(App* self, ShellArea area) {
    switch (area) {
        case SHELL_TASKBAR: return &self->settings.taskbarTransparency;
        case SHELL_START: return &self->settings.startTransparency;
        case SHELL_NOTIFICATIONS: return &self->settings.notificationTransparency;
        case SHELL_TRAY: return &self->settings.trayTransparency;
        case SHELL_QUICK_SETTINGS: return &self->settings.quickSettingsTransparency;
        case SHELL_MEDIA: return &self->settings.mediaTransparency;
        default: return NULL;
    }
}

static BYTE* shellAreaAlpha(App* self, ShellArea area) {
    switch (area) {
        case SHELL_TASKBAR: return &self->settings.taskbarAlpha;
        case SHELL_START: return &self->settings.startAlpha;
        case SHELL_NOTIFICATIONS: return &self->settings.notificationAlpha;
        case SHELL_TRAY: return &self->settings.trayAlpha;
        case SHELL_QUICK_SETTINGS: return &self->settings.quickSettingsAlpha;
        case SHELL_MEDIA: return &self->settings.mediaAlpha;
        default: return NULL;
    }
}

static StringId shellAreaLabel(ShellArea area) {
    static const StringId labels[] = {STR_SHELL_TASKBAR, STR_SHELL_START,
        STR_SHELL_NOTIFICATIONS, STR_SHELL_TRAY, STR_SHELL_QUICK_SETTINGS, STR_SHELL_MEDIA};
    return labels[area];
}

static boolean shellEnabled(App* self) {
    for (int i = 0; i < SHELL_AREA_COUNT; i++)
        if (*shellAreaSetting(self, (ShellArea)i) && shellAreaSupported((ShellArea)i)) return true;
    return false;
}

/* Publishes the current settings to the worker, starting it on first use. */
static void refreshShell(App* self) {
    for (int i = 0; i < SHELL_AREA_COUNT; i++)
        InterlockedExchange(&shellLevels[i], *shellAreaSetting(self, (ShellArea)i) && shellAreaSupported((ShellArea)i) ? *shellAreaAlpha(self, (ShellArea)i) : SHELL_LEVEL_OFF);
    if (!shellThread && shellEnabled(self)) {
        if (!shellWake) shellWake = CreateEventW(null, false, false, null);
        if (shellWake) shellThread = CreateThread(null, 0, shellWorker, self->trayWindow, 0, null);
    }
    if (shellThread) SetEvent(shellWake);
}

/* Restores the system look and ends the worker. Should it be stuck, ShellTap
 * restores everything itself once the tray window is gone. */
static void stopShell(void) {
    if (!shellThread) return;
    for (int i = 0; i < SHELL_AREA_COUNT; i++) InterlockedExchange(&shellLevels[i], SHELL_LEVEL_OFF);
    InterlockedExchange(&shellStopping, true);
    SetEvent(shellWake);
    // A stuck worker keeps its handle, so that no second one is started.
    if (WaitForSingleObject(shellThread, 3000) != WAIT_OBJECT_0) return;
    CloseHandle(shellThread);
    shellThread = null;
    InterlockedExchange(&shellStopping, false);
}

/* The notification center resumes when it is opened: attach at that moment
 * instead of at the next scan. */
static void CALLBACK foregroundCallback(HWINEVENTHOOK hook, DWORD event, HWND hwnd, LONG obj, LONG child, DWORD tid, DWORD time) {
    (void)hook; (void)event; (void)hwnd; (void)obj; (void)child; (void)tid; (void)time;
    if (shellThread && shellUnattached) SetEvent(shellWake);
}

static void toggleShellArea(App* self, ShellArea area) {
    if (!shellAreaSupported(area)) return;
    boolean* setting = shellAreaSetting(self, area);
    *setting = !*setting;
    self->settings.save(&self->settings);
    refreshShell(self);
    refreshDashboard();
}

static void setShellAlpha(App* self, ShellArea area, int value) {
    if (!shellAreaSupported(area)) return;
    BYTE alpha = (BYTE)max(0, min(255, value));
    if (*shellAreaSetting(self, area) && *shellAreaAlpha(self, area) == alpha) return;
    *shellAreaSetting(self, area) = true;
    *shellAreaAlpha(self, area) = alpha;
    self->settings.save(&self->settings);
    refreshShell(self);
    refreshDashboard();
}

/* Each area owns a disjoint command range and its own slider ID. */
static int shellPresetAlpha(UINT id) {
    static const int values[] = {0, 80, 150, 200, 255};
    if (id < ID_SHELL_PRESET_BASE || id >= ID_SHELL_PRESET_BASE + SHELL_AREA_COUNT * ID_SHELL_PRESET_STRIDE) return -1;
    UINT preset = (id - ID_SHELL_PRESET_BASE) % ID_SHELL_PRESET_STRIDE;
    return preset < sizeof(values) / sizeof(values[0]) ? values[preset] : -1;
}

static boolean shellItemChecked(App* self, UINT id) {
    if (id >= ID_SHELL_TASKBAR && id < ID_SHELL_TASKBAR + SHELL_AREA_COUNT)
        return *shellAreaSetting(self, (ShellArea)(id - ID_SHELL_TASKBAR));
    boolean panel = id >= ID_PANEL_SHELL_ALPHA && id < ID_PANEL_SHELL_ALPHA + SHELL_AREA_COUNT;
    if (!panel && shellPresetAlpha(id) < 0) return false;
    ShellArea area = (ShellArea)(panel ? id - ID_PANEL_SHELL_ALPHA : (id - ID_SHELL_PRESET_BASE) / ID_SHELL_PRESET_STRIDE);
    if (!*shellAreaSetting(self, area)) return false;
    BYTE alpha = *shellAreaAlpha(self, area);
    if (!panel) return shellPresetAlpha(id) == alpha;
    return alpha != 0 && alpha != 80 && alpha != 150 && alpha != 200 && alpha != 255;
}

static void appendShellAreaMenu(App* self, HMENU shell, ShellArea area, MENUINFO* info) {
    HMENU menu = CreatePopupMenu(), slider = CreatePopupMenu();
    SetMenuInfo(menu, info); SetMenuInfo(slider, info);
    appendDarkMenu(menu, MF_STRING, ID_SHELL_TASKBAR + area, tr(STR_SHELL_ENABLED), *shellAreaSetting(self, area), false);
    appendDarkSeparator(menu);
    static const StringId labels[] = {STR_SHELL_CLEAR, STR_PRESET_GHOST, STR_PRESET_GLASS, STR_PRESET_SOFT, STR_PRESET_SOLID};
    for (UINT i = 0; i < sizeof(labels) / sizeof(labels[0]); i++) {
        UINT id = ID_SHELL_PRESET_BASE + area * ID_SHELL_PRESET_STRIDE + i;
        appendDarkMenu(menu, MF_STRING, id, tr(labels[i]), shellItemChecked(self, id), false);
    }
    UINT panel = ID_PANEL_SHELL_ALPHA + area;
    appendDarkMenu(slider, MF_STRING, panel, L"", false, false);
    appendDarkMenu(menu, MF_POPUP, (UINT_PTR)slider, tr(STR_CUSTOM_ALPHA), shellItemChecked(self, panel), true);
    appendDarkMenu(shell, MF_POPUP | (shellAreaSupported(area) ? 0 : MF_DISABLED),
        (UINT_PTR)menu, tr(shellAreaLabel(area)), *shellAreaSetting(self, area), true);
}
