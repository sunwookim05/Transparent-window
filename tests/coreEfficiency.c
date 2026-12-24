/* Count expensive API calls and compare rendering without registry/network IO. */
#include <windows.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
static unsigned keySamples, hitTests, alphaQueries, timerKills, brushes, pens;
static SHORT WINAPI sampledKeyState(int key) { (void)key; keySamples++; return 0; }
static HWND WINAPI sampledWindowFromPoint(POINT point) { (void)point; hitTests++; return NULL; }
static LRESULT WINAPI noNextHook(HHOOK hook, int code, WPARAM w, LPARAM l) { (void)hook; (void)code; (void)w; (void)l; return 0; }
static BOOL WINAPI sampledAlpha(HWND hwnd, COLORREF* color, BYTE* alpha, DWORD* flags) {
    alphaQueries++; return GetLayeredWindowAttributes(hwnd, color, alpha, flags);
}
static BOOL WINAPI sampledKillTimer(HWND hwnd, UINT_PTR id) { (void)hwnd; (void)id; timerKills++; return TRUE; }
static HBRUSH WINAPI sampledBrush(COLORREF color) { brushes++; return CreateSolidBrush(color); }
static HPEN WINAPI sampledPen(int style, int width, COLORREF color) { pens++; return CreatePen(style, width, color); }

static void referenceShape(HDC dc, RECT rect, COLORREF fill, COLORREF border, int corner, BOOL ellipse) {
    HBRUSH brush = CreateSolidBrush(fill); HPEN pen = CreatePen(PS_SOLID, 1, border);
    HGDIOBJ oldBrush = SelectObject(dc, brush), oldPen = SelectObject(dc, pen);
    if (ellipse) Ellipse(dc, rect.left, rect.top, rect.right, rect.bottom);
    else RoundRect(dc, rect.left, rect.top, rect.right, rect.bottom, corner, corner);
    SelectObject(dc, oldPen); SelectObject(dc, oldBrush); DeleteObject(pen); DeleteObject(brush);
}

#define GetAsyncKeyState sampledKeyState
#define WindowFromPoint sampledWindowFromPoint
#define CallNextHookEx noNextHook
#define GetLayeredWindowAttributes sampledAlpha
#define KillTimer sampledKillTimer
#define CreateSolidBrush sampledBrush
#define CreatePen sampledPen
#include "../src/Transparency.c"
#include "../src/App.c"
#undef GetAsyncKeyState
#undef WindowFromPoint
#undef CallNextHookEx
#undef GetLayeredWindowAttributes
#undef KillTimer
#undef CreateSolidBrush
#undef CreatePen

static unsigned saves, updates;
static void CALLBACK quitDuringDialog(HWND window,UINT message,UINT_PTR timer,DWORD time) {
    (void)window; (void)message; (void)time; KillTimer(NULL,timer); PostQuitMessage(42);
}
static void countSave(Settings* settings) { (void)settings; saves++; }
static void countUpdate(App* app) { (void)app; updates++; }

static void checkRendering(void) {
    BITMAPINFO info = {0}; info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = 96; info.bmiHeader.biHeight = -96;
    info.bmiHeader.biPlanes = 1; info.bmiHeader.biBitCount = 32;
    void* actual; void* expected;
    HDC a = CreateCompatibleDC(NULL), b = CreateCompatibleDC(NULL);
    HBITMAP aBitmap = CreateDIBSection(a, &info, DIB_RGB_COLORS, &actual, NULL, 0);
    HBITMAP bBitmap = CreateDIBSection(b, &info, DIB_RGB_COLORS, &expected, NULL, 0);
    assert(a && b && aBitmap && bBitmap);
    HGDIOBJ oldA = SelectObject(a, aBitmap), oldB = SelectObject(b, bBitmap);
    COLORREF fillBefore = RGB(1, 2, 3), penBefore = RGB(4, 5, 6);
    SetDCBrushColor(a, fillBefore); SetDCPenColor(a, penBefore);
    HPEN probe = sampledPen(PS_SOLID, 1, penBefore); assert(probe); DeleteObject(probe);
    brushes = pens = 0;
    for (int shape = 0; shape < 3; shape++) {
        memset(actual, 0, 96 * 96 * 4); memset(expected, 0, 96 * 96 * 4);
        RECT rect = {8, 8, 88, 88};
        int corner = shape == 0 ? 8 : 14;
        referenceShape(b, rect, UI_PANEL, UI_BORDER, corner, shape == 2);
        drawUiShape(a, rect, UI_PANEL, UI_BORDER, corner, shape == 2);
        GdiFlush();
        assert(!memcmp(actual, expected, 96 * 96 * 4));
        assert(GetDCBrushColor(a) == fillBefore && GetDCPenColor(a) == penBefore);
    }
    assert(!brushes && !pens);
    SelectObject(a, oldA); SelectObject(b, oldB);
    DeleteObject(aBitmap); DeleteObject(bBitmap); DeleteDC(a); DeleteDC(b);
}

static DWORD WINAPI checkCore(void* desktop) {
    assert(SetThreadDesktop((HDESK)desktop));
    App app = new_App(); appContext = &app;
    app.settings.save = countSave; app.applyExplorerAutoAll = countUpdate;
    saveMenuAlpha(150); // GLASS 150 -> CUSTOM 150 must still be saved.
    assert(saves == 1 && updates == 1 && app.settings.preset == PRESET_CUSTOM);
    for (int i = 0; i < 10000; i++) saveMenuAlpha(150);
    assert(saves == 1 && updates == 1);
    saveMenuAlpha(-1); saveMenuAlpha(60); saveMenuAlpha(999); saveMenuAlpha(255);
    assert(saves == 3 && updates == 3 && app.settings.customAlpha == 255);

    MSLLHOOKSTRUCT pointer = {0}; app.ctrlDown = true;
    for (int i = 0; i < 10000; i++) {
        UINT events[] = {WM_MOUSEMOVE, WM_LBUTTONDOWN, WM_LBUTTONUP, WM_RBUTTONDOWN, WM_RBUTTONUP, WM_MBUTTONUP};
        for (unsigned j = 0; j < sizeof(events) / sizeof(events[0]); j++) mouseHook(HC_ACTION, events[j], (LPARAM)&pointer);
    }
    assert(!keySamples && !hitTests);
    recordingMiddlePressed = true;
    assert(mouseHook(HC_ACTION, WM_MBUTTONUP, (LPARAM)&pointer) == 1 && !recordingMiddlePressed);
    assert(!keySamples && !hitTests);
    app.settings.applyModifiers = HOTKEY_MOD_ALT;
    mouseHook(HC_ACTION, WM_MBUTTONDOWN, (LPARAM)&pointer);
    mouseHook(HC_ACTION, WM_MOUSEWHEEL, (LPARAM)&pointer);
    assert(keySamples && !hitTests);
    app.winDown = true;
    mouseHook(HC_ACTION, WM_MOUSEWHEEL, (LPARAM)&pointer);
    assert(hitTests == 1); // Matching shortcuts still resolve the target.

    WNDCLASSA wc = {0}; wc.lpfnWndProc = DefWindowProcA;
    wc.hInstance = GetModuleHandle(NULL); wc.lpszClassName = "CoreEfficiencyTest";
    assert(RegisterClassA(&wc));
    HWND window = CreateWindowExA(WS_EX_LAYERED, wc.lpszClassName, "", WS_POPUP, 0, 0, 96, 96, NULL, NULL, wc.hInstance, NULL);
    assert(window && SetLayeredWindowAttributes(window, RGB(1,2,3), 180, LWA_ALPHA | LWA_COLORKEY));
    alphaQueries = 0;
    assert(app.transparency.apply(&app.transparency, window, 180));
    assert(alphaQueries == 1);
    DWORD flags; BYTE alpha; COLORREF color;
    assert(GetLayeredWindowAttributes(window, &color, &alpha, &flags));
    assert(alpha == 180 && color == RGB(1,2,3) && flags == (LWA_ALPHA | LWA_COLORKEY));
    assert(app.transparency.apply(&app.transparency, window, 160));
    assert(GetLayeredWindowAttributes(window, NULL, &alpha, &flags) && alpha == 160);

    TrayMenuState state = {0}; state.count = 1; state.popups[0].window = window;
    for (int i = 0; i < 10000; i++) cancelTrayMenuHover(&state);
    assert(!timerKills);
    state.hoverPending = true; cancelTrayMenuHover(&state); cancelTrayMenuHover(&state);
    assert(timerKills == 1 && !state.hoverPending);
    checkRendering();

    PostQuitMessage(42);
    assert(!askConfirm(window, 255));
    MSG message;
    assert(PeekMessage(&message, NULL, WM_QUIT, WM_QUIT, PM_REMOVE) && message.wParam == 42);
    assert(IsWindowEnabled(window) && !FindWindowA("ConfirmWindow", NULL));
    assert(SetTimer(NULL,0,20,quitDuringDialog));
    assert(!askConfirm(window,255));
    assert(PeekMessage(&message,NULL,WM_QUIT,WM_QUIT,PM_REMOVE) && message.wParam == 42);
    assert(IsWindowEnabled(window) && !FindWindowA("ConfirmWindow",NULL));
    DestroyWindow(window); appContext = NULL;
    puts("Core checks passed: 60,000 inactive mouse events made 0 key/target queries; 10,000 duplicate alpha inputs made 0 extra saves.");
    puts("Rendering is pixel-identical with 0 per-shape brush/pen allocations; alpha lookup, timers and WM_QUIT preservation passed.");
    return 0;
}
int main(void) {
    _set_error_mode(_OUT_TO_STDERR);
    WCHAR name[96]; swprintf(name,96,L"SystemTransparency.Core.Tests.%lu",GetCurrentProcessId());
    HDESK desktop=CreateDesktopW(name,NULL,NULL,0,GENERIC_ALL,NULL); assert(desktop);
    HANDLE thread=CreateThread(NULL,0,checkCore,desktop,0,NULL); assert(thread);
    assert(WaitForSingleObject(thread,20000) == WAIT_OBJECT_0);
    DWORD result=1; GetExitCodeThread(thread,&result); assert(!result);
    CloseHandle(thread); CloseDesktop(desktop); return 0;
}
