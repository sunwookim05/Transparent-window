/* Checks when the app looks for shell processes, attaches to them and sends
 * levels. Processes, windows and time are mocked: the shell is not touched. */
#include <assert.h>
#include <stdio.h>
#include <windows.h>
#include <tlhelp32.h>
#include <shlobj.h>

typedef struct { DWORD id; const WCHAR* executable; BOOL running, suspended, refuses, attached; int level, messages, attaches; int areaLevels[6], areaMessages[6]; } MockProcess;
enum { EXPLORER, START, SEARCH, NOTIFICATIONS, QUICK, OTHER, PROCESS_COUNT };
static MockProcess processes[PROCESS_COUNT];
static ULONGLONG now;
static int scans, scanPosition;

static HANDLE handleOf(int index) { return (HANDLE)(ULONG_PTR)(0x1000 + index); }
static HWND controlOf(int index) { return (HWND)(ULONG_PTR)(0x2000 + index); }
static int byId(DWORD id) {
    for (int i = 0; i < PROCESS_COUNT; i++) if (processes[i].running && processes[i].id == id) return i;
    return -1;
}

static ULONGLONG mockTime(void) { return now; }
static void mockSleep(DWORD milliseconds) { now += milliseconds; }
static HWND mockFindWindow(LPCWSTR name, LPCWSTR title) {
    (void)title;
    return !wcscmp(name, L"Shell_TrayWnd") && processes[EXPLORER].running ? (HWND)1 : NULL;
}
static HWND mockFindWindowEx(HWND parent, HWND after, LPCWSTR name, LPCWSTR title) {
    (void)parent; (void)name; (void)title;
    for (int i = after ? (int)((ULONG_PTR)after - 0x2000) + 1 : 0; i < PROCESS_COUNT; i++)
        if (processes[i].running && processes[i].attached) return controlOf(i);
    return NULL;
}
static DWORD mockWindowProcess(HWND window, DWORD* id) {
    int index = window == (HWND)1 ? EXPLORER : (int)((ULONG_PTR)window - 0x2000);
    if (processes[index].running && (index == EXPLORER || processes[index].attached)) *id = processes[index].id;
    return 1;
}
static BOOL mockPost(HWND window, UINT message, WPARAM w, LPARAM l) {
    (void)l;
    MockProcess* process = &processes[(ULONG_PTR)window - 0x2000];
    int area = message - (WM_APP + 1);
    assert(area >= 0 && area < 6);
    process->areaLevels[area] = (int)w; process->areaMessages[area]++;
    int mainArea = process == &processes[EXPLORER] ? 0 : process == &processes[START] || process == &processes[SEARCH] ? 1 : 2;
    if (area == mainArea) { process->level = (int)w; process->messages++; }
    return TRUE;
}
static HANDLE mockSnapshot(DWORD flags, DWORD id) { (void)flags; (void)id; scans++; scanPosition = -1; return handleOf(0); }
static BOOL mockNext(HANDLE snapshot, PROCESSENTRY32W* entry) {
    (void)snapshot;
    while (++scanPosition < PROCESS_COUNT) {
        if (!processes[scanPosition].running) continue;
        entry->th32ProcessID = processes[scanPosition].id;
        wcscpy(entry->szExeFile, processes[scanPosition].executable);
        return TRUE;
    }
    return FALSE;
}
static BOOL mockSession(DWORD id, DWORD* session) { *session = id == processes[OTHER].id ? 2 : 1; return TRUE; }
static HANDLE mockOpen(DWORD access, BOOL inherit, DWORD id) {
    (void)access; (void)inherit;
    return byId(id) < 0 ? NULL : handleOf(byId(id));
}
static LONG WINAPI mockQuery(HANDLE process, int class, void* information, ULONG size, ULONG* written) {
    (void)class; (void)size; (void)written;
    ((ULONG*)((BYTE*)information + 7 * sizeof(void*)))[0] = processes[(ULONG_PTR)process - 0x1000].suspended ? 0x10 : 0;
    return 0;
}
static FARPROC mockProc(HMODULE library, LPCSTR name) { (void)library; assert(!strcmp(name, "NtQueryInformationProcess")); return (FARPROC)(void*)mockQuery; }
static BOOL mockClose(HANDLE handle) { (void)handle; return TRUE; }

#define GetTickCount64 mockTime
#define Sleep mockSleep
#define FindWindowW mockFindWindow
#define FindWindowExW mockFindWindowEx
#define GetWindowThreadProcessId mockWindowProcess
#undef PostMessageW
#define PostMessageW mockPost
#define CreateToolhelp32Snapshot mockSnapshot
#undef Process32FirstW
#define Process32FirstW mockNext
#undef Process32NextW
#define Process32NextW mockNext
#define ProcessIdToSessionId mockSession
#define GetCurrentProcessId() 1
#define OpenProcess mockOpen
#define GetProcAddress mockProc
#define CloseHandle mockClose

/* The bundled DLL is always found in place, so nothing is written. */
static const char content[] = "module";
static HRSRC mockFindResource(HMODULE module, LPCSTR name, LPCSTR type) { (void)module; (void)name; (void)type; return (HRSRC)1; }
static HGLOBAL mockLoadResource(HMODULE module, HRSRC resource) { (void)module; (void)resource; return (HGLOBAL)1; }
static LPVOID mockLockResource(HGLOBAL resource) { (void)resource; return (LPVOID)content; }
static DWORD mockSizeofResource(HMODULE module, HRSRC resource) { (void)module; (void)resource; return sizeof(content); }
static HRESULT mockFolder(HWND hwnd, int id, HANDLE token, DWORD flags, LPWSTR out) { (void)hwnd; (void)id; (void)token; (void)flags; wcscpy(out, L"C:\\Mock"); return S_OK; }
static HANDLE mockCreateFile(LPCWSTR path, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES security, DWORD disposition, DWORD flags, HANDLE template) {
    (void)path; (void)share; (void)security; (void)flags; (void)template;
    assert(access == GENERIC_READ && disposition == OPEN_EXISTING);
    return handleOf(0);
}
static BOOL mockFileSize(HANDLE file, LARGE_INTEGER* size) { (void)file; size->QuadPart = sizeof(content); return TRUE; }
static BOOL mockRead(HANDLE file, void* data, DWORD size, DWORD* read, LPOVERLAPPED overlapped) {
    (void)file; (void)overlapped;
    memcpy(data, content, size); *read = size;
    return TRUE;
}
#undef FindResourceA
#define FindResourceA mockFindResource
#define LoadResource mockLoadResource
#define LockResource mockLockResource
#define SizeofResource mockSizeofResource
#define SHGetFolderPathW mockFolder
#define CreateFileW mockCreateFile
#define GetFileSizeEx mockFileSize
#define ReadFile mockRead
#include "../src/App.c"

static ShellHosts hosts;
static int busyEndpoints;

static HRESULT WINAPI mockAttach(LPCWSTR endpoint, DWORD id, LPCWSTR xaml, LPCWSTR dll, CLSID clsid, LPCWSTR area) {
    (void)xaml; (void)clsid;
    int number = _wtoi(endpoint + wcslen(L"VisualDiagConnection")), index = byId(id);
    assert(index >= 0 && index != OTHER && !processes[index].suspended && !processes[index].attached);
    assert(!wcsncmp(dll, L"C:\\Mock\\SystemTransparency\\ShellTap-", 36));
    assert(!wcscmp(area, index == EXPLORER ? L"taskbar" : index == START || index == SEARCH ? L"start" : L"notifications"));
    if (processes[index].refuses) { processes[index].attaches++; return E_FAIL; }
    if (number <= busyEndpoints) return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
    processes[index].attaches++;
    processes[index].attached = TRUE;
    return S_OK;
}

static void setLevels(int taskbar, int start, int notifications) {
    shellLevels[SHELL_TASKBAR] = taskbar; shellLevels[SHELL_START] = start; shellLevels[SHELL_NOTIFICATIONS] = notifications;
    shellLevels[SHELL_TRAY] = taskbar; shellLevels[SHELL_QUICK_SETTINGS] = shellLevels[SHELL_MEDIA] = notifications;
}

static boolean pass(boolean woken) {
    boolean unattached = updateShellHosts(&hosts, (HWND)9, mockAttach, woken);
    now += SHELL_SCAN_MS;
    return unattached;
}

static boolean passHour(void) {
    boolean unattached = false;
    for (int i = 0; i < 3600 * 1000 / SHELL_SCAN_MS; i++) unattached = pass(false);
    return unattached;
}

static void begin(void) {
    static const WCHAR* names[] = {L"explorer.exe", L"StartMenuExperienceHost.exe", L"SearchHost.exe",
        L"ShellExperienceHost.exe", L"ShellHost.exe", L"StartMenuExperienceHost.exe"}; // The last in another session.
    memset(processes, 0, sizeof(processes));
    for (int i = 0; i < PROCESS_COUNT; i++) processes[i] = (MockProcess){.id = 100 + i, .executable = names[i], .running = TRUE, .level = SHELL_LEVEL_UNKNOWN};
    hosts = (ShellHosts){.count = sizeof(shellHostList) / sizeof(shellHostList[0])};
    memcpy(hosts.items, shellHostList, sizeof(shellHostList));
    now = 1000000; scans = busyEndpoints = 0;
    setLevels(SHELL_LEVEL_OFF, SHELL_LEVEL_OFF, SHELL_LEVEL_OFF);
}

int main(void) {
    _set_error_mode(_OUT_TO_STDERR);

    // Nothing happens while everything is switched off.
    begin();
    assert(!passHour() && !scans);

    // One scan finds all processes; the suspended one is left alone.
    processes[NOTIFICATIONS].suspended = TRUE;
    busyEndpoints = 2; // As with other tools attached.
    setLevels(64, 64, 64);
    assert(pass(true) && scans == 1);
    for (int i = 0; i < OTHER; i++) {
        assert(processes[i].attached == (i != NOTIFICATIONS));
        if (i != NOTIFICATIONS) assert(processes[i].level == 64 && processes[i].messages == 1 && processes[i].attaches == 1);
    }
    // Waiting for it costs no scans and sends no messages.
    assert(passHour() && scans == 1 && processes[EXPLORER].messages == 1);

    // It is attached to in the first pass after it resumes, and stays so.
    processes[NOTIFICATIONS].suspended = FALSE;
    assert(!pass(true) && scans == 2 && processes[NOTIFICATIONS].level == 64);
    processes[NOTIFICATIONS].suspended = TRUE;
    setLevels(64, 64, 0);
    assert(!pass(true) && processes[NOTIFICATIONS].level == 0 && processes[NOTIFICATIONS].messages == 2);
    assert(!passHour() && scans == 2 && processes[NOTIFICATIONS].messages == 2);

    // An area is switched off without affecting the others.
    setLevels(64, SHELL_LEVEL_OFF, 0);
    pass(true);
    assert(processes[START].level == SHELL_LEVEL_OFF && processes[SEARCH].level == SHELL_LEVEL_OFF);
    assert(processes[EXPLORER].messages == 1 && processes[QUICK].level == 0 && scans == 2);

    // A restarted process is found again in the next pass.
    processes[EXPLORER] = (MockProcess){.id = 200, .executable = L"explorer.exe", .running = TRUE};
    assert(!pass(false) && processes[EXPLORER].level == 64 && processes[EXPLORER].attaches == 1 && scans == 3);

    // One that does not exist, as before Windows 11 24H2, is looked for rarely,
    // yet noticed within two passes after the foreground window has changed.
    begin();
    processes[QUICK].running = FALSE;
    setLevels(0, 0, 0);
    pass(true);
    assert(passHour() && scans > 100 && scans < 125);
    processes[QUICK].running = TRUE;
    pass(true);
    assert(!pass(false) && processes[QUICK].level == 0);

    // A process that keeps refusing is tried less and less often.
    begin();
    processes[SEARCH].refuses = TRUE;
    setLevels(0, 0, 0);
    pass(true);
    assert(passHour() && processes[SEARCH].attaches > 20 && processes[SEARCH].attaches < 40);

    // The ID of a suspended process that ended now belongs to another program.
    begin();
    processes[NOTIFICATIONS].suspended = TRUE;
    processes[QUICK].running = FALSE;
    setLevels(0, 0, 0);
    pass(true);
    passHour();
    for (int before = scans; scans == before;) pass(false);
    pass(false); // The next regular scan is half a minute away.
    processes[NOTIFICATIONS].running = FALSE;
    processes[OTHER].id = processes[NOTIFICATIONS].id; processes[OTHER].executable = L"Other.exe";
    assert(passHour() && !processes[OTHER].attached);

    // Media alone wakes both notification hosts without enabling their panels.
    begin(); shellLevels[SHELL_MEDIA] = 80;
    assert(!pass(true));
    assert(!processes[EXPLORER].attached && !processes[START].attached && !processes[SEARCH].attached);
    assert(processes[NOTIFICATIONS].areaLevels[SHELL_MEDIA] == 80 && processes[QUICK].areaLevels[SHELL_MEDIA] == 80);
    assert(processes[QUICK].areaLevels[SHELL_QUICK_SETTINGS] == SHELL_LEVEL_OFF);
    int mediaMessages = processes[QUICK].areaMessages[SHELL_MEDIA];
    shellLevels[SHELL_QUICK_SETTINGS] = 200; pass(true);
    assert(processes[QUICK].areaLevels[SHELL_MEDIA] == 80 && processes[QUICK].areaMessages[SHELL_MEDIA] == mediaMessages);
    assert(processes[QUICK].areaLevels[SHELL_QUICK_SETTINGS] == 200);
    shellLevels[SHELL_MEDIA] = SHELL_LEVEL_OFF; pass(true);
    assert(processes[QUICK].areaLevels[SHELL_MEDIA] == SHELL_LEVEL_OFF && processes[QUICK].areaLevels[SHELL_QUICK_SETTINGS] == 200);

    puts("Shell processes: discovery, suspension, restarts, reused IDs, retry intervals and level messages passed (mocked).");
    return 0;
}
