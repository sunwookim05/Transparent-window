/* Renders real XAML in this process, attaches the real ShellTap.dll to it and
 * checks pixels. The shell is not touched and no input is sent. */
#define COBJMACROS
#include <windows.h>

#include <roapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>

#include "../inc/ShellTapProtocol.h"
#include "../inc/XamlDiagnostics.h"

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "%ls: check failed at line %d: %s\n", testArea, __LINE__, #condition); ExitProcess(1); } } while (0)
#define SIZE_X 240
#define SIZE_Y 80
#define PANELS 3

static const IID IID_WindowsXamlManagerStatics = {0x28258a12, 0x7d82, 0x505b, {0xb2, 0x10, 0x71, 0x2b, 0x04, 0xa5, 0x88, 0x82}};
static const IID IID_XamlSourceFactory = {0x5cd61dc0, 0x2561, 0x56e1, {0x8e, 0x75, 0x6e, 0x44, 0x17, 0x38, 0x05, 0xe3}};
static const IID IID_XamlSource = {0xd585bfe1, 0x00ff, 0x51be, {0xba, 0x1d, 0xa1, 0x32, 0x99, 0x56, 0xea, 0x0a}};
static const IID IID_XamlSourceNative = {0x3cbcf1bf, 0x2f76, 0x4e9c, {0x96, 0xab, 0xe8, 0x4b, 0x37, 0x97, 0x25, 0x54}};
static const IID IID_XamlReaderStatics = {0x9891c6bd, 0x534f, 0x4955, {0xb8, 0x5a, 0x8a, 0x8d, 0xc0, 0xdc, 0xa6, 0x02}};
typedef HRESULT (STDMETHODCALLTYPE* CreateSource)(void*, IUnknown*, IUnknown**, IUnknown**);
typedef HRESULT (STDMETHODCALLTYPE* PutObject)(void*, IUnknown*);
typedef HRESULT (STDMETHODCALLTYPE* PutWindow)(void*, HWND);
typedef HRESULT (STDMETHODCALLTYPE* GetWindowMethod)(void*, HWND*);
typedef HRESULT (STDMETHODCALLTYPE* FromString)(void*, HSTRING, IUnknown**);
typedef HRESULT (STDMETHODCALLTYPE* InsertAt)(void*, UINT32, IUnknown*);
typedef HRESULT (STDMETHODCALLTYPE* RemoveAt)(void*, UINT32);
typedef HRESULT (WINAPI* AttachProc)(LPCWSTR, DWORD, LPCWSTR, LPCWSTR, CLSID, LPCWSTR);

static const WCHAR* testArea = L"";
static HWND window, owner;
static ShellArea testSurface;
static BOOL mixed;
static int expectedLevels[PANELS];
static IUnknown *reader, *source;
static WCHAR dll[MAX_PATH];

static IUnknown* query(IUnknown* object, const IID* iid) {
    IUnknown* result = NULL;
    CHECK(object && SUCCEEDED(IUnknown_QueryInterface(object, iid, (void**)&result)));
    return result;
}

static IUnknown* factoryOf(const WCHAR* name, const IID* iid) {
    HSTRING string; IUnknown* result = NULL;
    CHECK(SUCCEEDED(WindowsCreateString(name, (UINT32)wcslen(name), &string)));
    CHECK(SUCCEEDED(RoGetActivationFactory(string, iid, (void**)&result)));
    WindowsDeleteString(string);
    return result;
}

static IUnknown* callWithString(IUnknown* object, int slot, const WCHAR* text) {
    HSTRING string; IUnknown* result = NULL;
    CHECK(SUCCEEDED(WindowsCreateString(text, (UINT32)wcslen(text), &string)));
    CHECK(SUCCEEDED(XAML_METHOD(object, slot, FromString)(object, string, &result)) && result);
    WindowsDeleteString(string);
    return result;
}

static void pump(DWORD milliseconds) {
    ULONGLONG until = GetTickCount64() + milliseconds;
    do {
        MSG message;
        while (PeekMessageW(&message, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&message); DispatchMessageW(&message); }
        Sleep(5);
    } while (GetTickCount64() < until);
}

/* What each third of the window shows: its background, its border and the icon. */
typedef struct { int background, border; COLORREF icon; } Panel;

static void capture(Panel* panels) {
    HDC screen = GetDC(NULL), dc = CreateCompatibleDC(screen);
    HBITMAP bitmap = CreateCompatibleBitmap(screen, SIZE_X, SIZE_Y);
    HGDIOBJ old = SelectObject(dc, bitmap);
    CHECK(PrintWindow(window, dc, 2 /* PW_RENDERFULLCONTENT */));
    for (int i = 0; i < PANELS; i++) {
        panels[i].background = GetGValue(GetPixel(dc, i * 80 + 18, 18));
        panels[i].border = GetGValue(GetPixel(dc, i * 80 + 2, 40));
        panels[i].icon = GetPixel(dc, i * 80 + 40, 40);
    }
    SelectObject(dc, old); DeleteObject(bitmap); DeleteDC(dc); ReleaseDC(NULL, screen);
}

static BOOL nearly(int actual, int expected) { return abs(actual - expected) <= 6; }

/* The system look, measured before attaching: acrylic is not exactly black. */
static Panel original[PANELS];

/* The page behind the panels is white. */
static int faded(int brightness, int level) {
    return level == SHELL_LEVEL_OFF ? brightness : 255 - (255 - brightness) * level / 255;
}

static BOOL shows(int level) {
    Panel panels[PANELS];
    capture(panels);
    for (int i = 0; i < PANELS; i++)
        if (!nearly(panels[i].background, faded(original[i].background, mixed ? expectedLevels[i] : level)) ||
            !nearly(panels[i].border, faded(original[i].border, mixed ? expectedLevels[i] : level)) || panels[i].icon != RGB(255, 0, 0)) return FALSE;
    return TRUE;
}

static void expect(int level, DWORD timeout, const char* step) {
    ULONGLONG until = GetTickCount64() + timeout;
    while (!shows(level)) {
        if (GetTickCount64() > until) {
            Panel p[PANELS]; capture(p);
            fprintf(stderr, "%ls: %s: not shown at level %d\n", testArea, step, level);
            for (int i = 0; i < PANELS; i++)
                fprintf(stderr, "  panel %d: background %d of %d, border %d of %d, icon %06lx\n", i, p[i].background,
                    faded(original[i].background, mixed ? expectedLevels[i] : level), p[i].border, faded(original[i].border, mixed ? expectedLevels[i] : level), p[i].icon);
            ExitProcess(1);
        }
        pump(30);
    }
}

static HWND control(void) {
    DWORD process; HWND found = NULL;
    while ((found = FindWindowExW(HWND_MESSAGE, found, SHELL_TAP_CONTROL_CLASS, NULL)) != NULL) {
        GetWindowThreadProcessId(found, &process);
        if (process == GetCurrentProcessId()) break;
    }
    return found;
}

static void setSurfaceLevel(ShellArea surface, int level) {
    CHECK(PostMessageW(control(), WM_SHELL_TAP_LEVEL + surface, (WPARAM)(LONG_PTR)level, (LPARAM)owner));
}
static void setLevel(int level) {
    if (mixed) for (int i = 0; i < PANELS; i++) { expectedLevels[i] = level; setSurfaceLevel((ShellArea[]){SHELL_NOTIFICATIONS, SHELL_QUICK_SETTINGS, SHELL_MEDIA}[i], level); }
    else setSurfaceLevel(testSurface, level);
}

static DWORD WINAPI attach(void* result) {
    CoInitializeEx(NULL, COINIT_MULTITHREADED);
    AttachProc proc = (AttachProc)(void*)GetProcAddress(GetModuleHandleW(L"Windows.UI.Xaml.dll"), "InitializeXamlDiagnosticsEx");
    *(HRESULT*)result = proc ? proc(L"VisualDiagConnection1", GetCurrentProcessId(), L"", dll, CLSID_ShellTap, shellAreaGroup(testSurface)) : E_FAIL;
    CoUninitialize();
    return 0;
}

#define ICON L"<Rectangle Width='24' Height='24' Fill='#FF0000'/>"
#define PAGE(content) L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' " \
    L"xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' Background='White' Width='240' Height='80'>" \
    L"<Grid.ColumnDefinitions><ColumnDefinition/><ColumnDefinition/><ColumnDefinition/></Grid.ColumnDefinitions>" content L"</Grid>"
#define ACRYLIC L"<AcrylicBrush BackgroundSource='Backdrop' TintColor='Black' TintOpacity='1' FallbackColor='Black'/>"

/* Panels that contain their icon: solid, acrylic, and the unnamed footer. */
static const WCHAR notifications[] = PAGE(
    L"<Grid x:Name='FocusGrid' Background='Black' BorderBrush='Black' BorderThickness='6'>" ICON L"</Grid>"
    L"<Grid x:Name='NotificationCenterGrid' Grid.Column='1' BorderBrush='Black' BorderThickness='6'><Grid.Background>" ACRYLIC L"</Grid.Background>" ICON L"</Grid>"
    L"<Grid x:Name='CalendarCenterGrid' Grid.Column='2' Background='Black' BorderBrush='Black' BorderThickness='6'>" ICON L"</Grid>");
/* Backgrounds that are separate elements behind the icon. */
static const WCHAR start[] = PAGE(
    L"<Border x:Name='AcrylicBorder' Background='Black' BorderBrush='Black' BorderThickness='6'/>" ICON
    L"<Border x:Name='AppBorder' Grid.Column='1' BorderBrush='Black' BorderThickness='6'><Border.Background>" ACRYLIC L"</Border.Background></Border>"
    L"<Rectangle Grid.Column='1' Width='24' Height='24' Fill='#FF0000'/>"
    L"<Border x:Name='StartDropShadow' Grid.Column='2' Background='Black'/><Rectangle Grid.Column='2' Width='24' Height='24' Fill='#FF0000'/>");
static const WCHAR taskbar[] = PAGE(
    L"<Border x:Name='BackgroundControl' Grid.ColumnSpan='3' Background='Black'/>" ICON
    L"<Rectangle Grid.Column='1' Width='24' Height='24' Fill='#FF0000'/><Rectangle Grid.Column='2' Width='24' Height='24' Fill='#FF0000'/>");

static const WCHAR tray[] = PAGE(
    L"<Border x:Name='OverflowFlyoutBackgroundBorder' Grid.ColumnSpan='3' Background='Black' BorderBrush='Black' BorderThickness='6'><Border.Shadow><ThemeShadow/></Border.Shadow><Grid>"
    L"<Grid.ColumnDefinitions><ColumnDefinition/><ColumnDefinition/><ColumnDefinition/></Grid.ColumnDefinitions>" ICON
    L"<Rectangle Grid.Column='1' Width='24' Height='24' Fill='#FF0000'/><Rectangle Grid.Column='2' Width='24' Height='24' Fill='#FF0000'/>"
    L"</Grid></Border>");
static const WCHAR quick[] = PAGE(
    L"<Grid x:Name='ControlCenterRegion' Background='Black' BorderBrush='Black' BorderThickness='6'>" ICON L"</Grid>"
    L"<Grid x:Name='PageContent' Grid.Column='1' Background='Black' BorderBrush='Black' BorderThickness='6'>" ICON L"</Grid>"
    L"<Grid x:Name='L1Grid' Grid.Column='2'><Border Background='Black' BorderBrush='Black' BorderThickness='6'/>" ICON L"</Grid>");
static const WCHAR media[] = PAGE(
    L"<Grid x:Name='MediaTransportControlsRegion' Background='Black' BorderBrush='Black' BorderThickness='6'>" ICON L"</Grid>"
    L"<Grid x:Name='MediaTransportControlsRoot' Grid.Column='1' Background='Black' BorderBrush='Black' BorderThickness='6'>" ICON L"</Grid>"
    L"<Grid x:Name='MediaTransportControlsRegion' Grid.Column='2' Background='Black' BorderBrush='Black' BorderThickness='6'>" ICON L"</Grid>");
static const WCHAR mixedPage[] = PAGE(
    L"<Grid.Resources><SolidColorBrush x:Key='Shared' Color='Black'/></Grid.Resources>"
    L"<Grid x:Name='FocusGrid' Background='{StaticResource Shared}' BorderBrush='{StaticResource Shared}' BorderThickness='6'>" ICON L"</Grid>"
    L"<Grid x:Name='ControlCenterRegion' Grid.Column='1' Background='{StaticResource Shared}' BorderBrush='{StaticResource Shared}' BorderThickness='6'>" ICON L"</Grid>"
    L"<Grid x:Name='MediaTransportControlsRegion' Grid.Column='2' Background='{StaticResource Shared}' BorderBrush='{StaticResource Shared}' BorderThickness='6'>" ICON L"</Grid>");

static const WCHAR mixedAcrylic[] = PAGE(
    L"<Grid.Resources><AcrylicBrush x:Key='Shared' BackgroundSource='Backdrop' TintColor='Black' TintOpacity='1' FallbackColor='Black'/></Grid.Resources>"
    L"<Grid x:Name='FocusGrid' Background='{StaticResource Shared}' BorderBrush='Black' BorderThickness='6'>" ICON L"</Grid>"
    L"<Grid x:Name='ControlCenterRegion' Grid.Column='1' Background='{StaticResource Shared}' BorderBrush='Black' BorderThickness='6'>" ICON L"</Grid>"
    L"<Grid x:Name='MediaTransportControlsRegion' Grid.Column='2' Background='{StaticResource Shared}' BorderBrush='Black' BorderThickness='6'>" ICON L"</Grid>");

static IUnknown* showPage(const WCHAR* xaml) {
    IUnknown* page = callWithString(reader, 6, xaml);
    IUnknown* element = query(page, &IID_XamlUiElement);
    CHECK(SUCCEEDED(XAML_METHOD(source, 7, PutObject)(source, element)));
    IUnknown_Release(element);
    return page;
}

static void checkTrayShadow(IUnknown* page, int level) {
    if (testSurface != SHELL_TRAY) return;
    IUnknown *panel = query(page,&IID_XamlPanel), *children = NULL, *child = NULL, *element = NULL, *shadow = NULL;
    CHECK(SUCCEEDED(XAML_METHOD(panel,6,XamlGetObject)(panel,&children)));
    CHECK(SUCCEEDED(((HRESULT (STDMETHODCALLTYPE*)(void*, UINT32, IUnknown**))(*(void***)children)[6])(children,0,&child)));
    element = query(child,&IID_XamlUiElement10);
    CHECK(SUCCEEDED(XAML_METHOD(element,XAML_UIELEMENT10_GET_SHADOW,XamlGetObject)(element,&shadow)));
    CHECK((shadow != NULL) == (level != 0));
    if (shadow) IUnknown_Release(shadow);
    IUnknown_Release(element); IUnknown_Release(child); IUnknown_Release(children); IUnknown_Release(panel);
}

static int runArea(const WCHAR* name) {
    const WCHAR* names[] = {L"taskbar", L"start", L"notifications", L"tray", L"quick", L"media", L"mixed", L"shared-acrylic"};
    const WCHAR* pages[] = {taskbar, start, notifications, tray, quick, media, mixedPage, mixedAcrylic};
    int index = 0;
    while (index < 8 && wcscmp(names[index], name)) index++;
    CHECK(index < 8);
    mixed = index >= 6;
    testSurface = mixed ? SHELL_NOTIFICATIONS : (ShellArea)index;
    for (int i = 0; i < PANELS; i++) expectedLevels[i] = SHELL_LEVEL_OFF;
    const WCHAR* xaml = pages[index];
    testArea = name;
    CHECK(SUCCEEDED(RoInitialize(RO_INIT_SINGLETHREADED)));
    WNDCLASSW wc = {.lpfnWndProc = DefWindowProcW, .hInstance = GetModuleHandleW(NULL), .lpszClassName = L"ShellTapTest"};
    CHECK(RegisterClassW(&wc));
    window = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, wc.lpszClassName, L"", WS_POPUP, 0, 0, SIZE_X, SIZE_Y, NULL, NULL, wc.hInstance, NULL);
    owner = CreateWindowExW(0, wc.lpszClassName, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, NULL, wc.hInstance, NULL);
    CHECK(window && owner);

    IUnknown *manager = NULL, *inner = NULL, *instance = NULL;
    IUnknown* managerFactory = factoryOf(L"Windows.UI.Xaml.Hosting.WindowsXamlManager", &IID_WindowsXamlManagerStatics);
    CHECK(SUCCEEDED(XAML_METHOD(managerFactory, 6, XamlGetObject)(managerFactory, &manager)));
    IUnknown* sourceFactory = factoryOf(L"Windows.UI.Xaml.Hosting.DesktopWindowXamlSource", &IID_XamlSourceFactory);
    CHECK(SUCCEEDED(XAML_METHOD(sourceFactory, 6, CreateSource)(sourceFactory, NULL, &inner, &instance)));
    source = query(instance, &IID_XamlSource);
    IUnknown* native = query(instance, &IID_XamlSourceNative);
    HWND island = NULL;
    CHECK(SUCCEEDED(XAML_METHOD(native, 3, PutWindow)(native, window)));
    CHECK(SUCCEEDED(XAML_METHOD(native, 4, GetWindowMethod)(native, &island)) && island);
    reader = factoryOf(L"Windows.UI.Xaml.Markup.XamlReader", &IID_XamlReaderStatics);
    IUnknown* page = showPage(xaml);
    SetWindowPos(island, NULL, 0, 0, SIZE_X, SIZE_Y, SWP_SHOWWINDOW | SWP_NOACTIVATE);
    // Behind every other window and never activated.
    SetWindowPos(window, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    // Wait for the first frame, then remember the system look.
    for (int i = 0; i < 200; i++) { capture(original); if (original[0].icon == RGB(255, 0, 0)) break; pump(20); }
    pump(300);
    capture(original);
    for (int i = 0; i < PANELS; i++) CHECK(original[i].icon == RGB(255, 0, 0) && original[i].background < 60 && original[i].border < 60);

    HRESULT result = E_PENDING;
    HANDLE thread = CreateThread(NULL, 0, attach, &result, 0, NULL);
    CHECK(thread);
    while (WaitForSingleObject(thread, 0) == WAIT_TIMEOUT) pump(10);
    CloseHandle(thread);
    CHECK(SUCCEEDED(result));
    for (int i = 0; i < 200 && !control(); i++) pump(10);
    CHECK(control());
    pump(200);
    expect(SHELL_LEVEL_OFF, 1000, "attached without a level");

    int levels[] = {0, 255, 192, 128, 64, 0};
    for (size_t i = 0; i < sizeof(levels) / sizeof(levels[0]); i++) {
        setLevel(levels[i]);
        expect(levels[i], 1500, "level");
        checkTrayShadow(page, levels[i]);
    }

    // New content gets the level when it is created, not at the next tick.
    IUnknown_Release(page);
    page = showPage(xaml);
    expect(0, 1500, "content created while clear");
    setLevel(128);
    expect(128, 1500, "level after new content");

    // Removing and inserting the same elements must not fade them twice.
    IUnknown *panel = query(page, &IID_XamlPanel), *children = NULL, *child = NULL;
    CHECK(SUCCEEDED(XAML_METHOD(panel, 6, XamlGetObject)(panel, &children)));
    CHECK(SUCCEEDED(((HRESULT (STDMETHODCALLTYPE*)(void*, UINT32, IUnknown**))(*(void***)children)[6])(children, 0, &child)));
    for (int i = 0; i < 3; i++) {
        CHECK(SUCCEEDED(XAML_METHOD(children, 12, RemoveAt)(children, 0)));
        pump(60);
        CHECK(SUCCEEDED(XAML_METHOD(children, 11, InsertAt)(children, 0, child)));
        pump(60);
    }
    expect(128, 1500, "same element inserted again");

    // A theme change gives an element another brush.
    if (!wcscmp(name, SHELL_AREA_NOTIFICATIONS)) {
        IUnknown* grid = query(child, &IID_XamlPanel);
        IUnknown* loaded = callWithString(reader, 6, L"<SolidColorBrush xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' Color='Black'/>");
        IUnknown* brush = query(loaded, &IID_XamlBrush);
        CHECK(SUCCEEDED(XAML_METHOD(grid, 8, PutObject)(grid, brush)));
        expect(128, 3500, "replaced brush");
        IUnknown_Release(brush); IUnknown_Release(loaded); IUnknown_Release(grid);
    }

    if (mixed) {
        ShellArea surfaces[] = {SHELL_NOTIFICATIONS, SHELL_QUICK_SETTINGS, SHELL_MEDIA};
        int distinct[] = {0, 80, 200};
        for (int i = 0; i < PANELS; i++) { expectedLevels[i] = distinct[i]; setSurfaceLevel(surfaces[i], distinct[i]); }
        expect(0, 1500, "three independent levels in the same process");
        expectedLevels[2] = SHELL_LEVEL_OFF; setSurfaceLevel(SHELL_MEDIA, SHELL_LEVEL_OFF);
        expect(0, 1500, "media off preserves quick settings and notifications");
        expectedLevels[2] = 255; setSurfaceLevel(SHELL_MEDIA, 255);
        expect(0, 1500, "media solid preserves other levels");
    }
    setLevel(SHELL_LEVEL_OFF);
    expect(SHELL_LEVEL_OFF, 1500, "switched off");
    checkTrayShadow(page, SHELL_LEVEL_OFF);
    setLevel(0);
    expect(0, 1500, "switched on again");
    DestroyWindow(owner); // As if the app had crashed.
    for (int i = 0; i < PANELS; i++) expectedLevels[i] = SHELL_LEVEL_OFF;
    expect(SHELL_LEVEL_OFF, 4000, "restored after the app disappeared");
    printf("%ls: levels, new and re-inserted content, restoration and crash recovery passed.\n", name);
    fflush(stdout);
    ExitProcess(0);
}

int wmain(int argc, WCHAR** argv) {
    if (argc < 2 || !GetFullPathNameW(argv[1], MAX_PATH, dll, NULL)) { fputs("Usage: shellTap.test.exe ShellTap.dll [area]\n", stderr); return 2; }
    if (argc > 2) return runArea(argv[2]);
    // A process shows one area, like the shell processes. Run them together.
    const WCHAR* areas[] = {L"taskbar", L"start", L"notifications", L"tray", L"quick", L"media", L"mixed", L"shared-acrylic"};
    PROCESS_INFORMATION processes[8];
    int failures = 0;
    for (int i = 0; i < 8; i++) {
        WCHAR self[MAX_PATH], command[MAX_PATH * 2 + 32];
        STARTUPINFOW startup = {.cb = sizeof(startup)};
        GetModuleFileNameW(NULL, self, MAX_PATH);
        swprintf(command, sizeof(command) / sizeof(command[0]), L"\"%ls\" \"%ls\" %ls", self, dll, areas[i]);
        if (!CreateProcessW(NULL, command, NULL, NULL, TRUE, 0, NULL, NULL, &startup, &processes[i])) return 1;
    }
    for (int i = 0; i < 8; i++) {
        DWORD code = 1;
        if (WaitForSingleObject(processes[i].hProcess, 60000) == WAIT_TIMEOUT) TerminateProcess(processes[i].hProcess, 1);
        GetExitCodeProcess(processes[i].hProcess, &code);
        if (code) { fprintf(stderr, "%ls failed with 0x%lx\n", areas[i], code); failures++; }
    }
    return failures != 0;
}
