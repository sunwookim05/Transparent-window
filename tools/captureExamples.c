/* Documentation helper: uses the production menu and ShellTap against the real
 * Windows shell. Settings stay in memory; no installer, updates or audio run. */
#define COBJMACROS
#include <roapi.h>
#include "../inc/XamlDiagnostics.h"
#include "../src/App.c"

#define CAPTURE_CLASS L"SystemTransparency.Capture"
#define WM_CAPTURE_SET (WM_APP + 100)
#define WM_CAPTURE_MENU (WM_APP + 101)
#define WM_CAPTURE_CLOSE (WM_APP + 102)
static App preview;
static int menuArea;
static IUnknown* mediaControls;

static void discardSave(Settings* settings) { (void)settings; }

/* Publish paused metadata so Windows can show a media card without opening,
 * downloading or playing any media. */
static void enablePausedMedia(HWND window) {
    static const IID interopId = {0xddb0472d,0xc911,0x4a1f,{0x86,0xd9,0xdc,0x3d,0x71,0xa9,0x5f,0x5a}};
    static const IID controlsId = {0x99fa3ff4,0x1742,0x42a6,{0x90,0x2e,0x08,0x7d,0x41,0xf9,0x65,0xec}};
    typedef HRESULT (STDMETHODCALLTYPE* ForWindow)(void*, HWND, REFIID, void**);
    typedef HRESULT (STDMETHODCALLTYPE* PutInt)(void*, int);
    typedef HRESULT (STDMETHODCALLTYPE* PutBool)(void*, BYTE);
    typedef HRESULT (STDMETHODCALLTYPE* NoArgs)(void*);
    typedef HRESULT (STDMETHODCALLTYPE* PutString)(void*, HSTRING);
    IUnknown *factory = NULL, *updater = NULL, *music = NULL;
    HSTRING name = NULL, title = NULL, artist = NULL;
    WindowsCreateString(L"Windows.Media.SystemMediaTransportControls", 41, &name);
    HRESULT result = RoGetActivationFactory(name, &interopId, (void**)&factory);
    WindowsDeleteString(name);
    if (FAILED(result)) return;
    result = XAML_METHOD(factory, 6, ForWindow)(factory, window, &controlsId, (void**)&mediaControls);
    IUnknown_Release(factory);
    if (FAILED(result)) return;
    XAML_METHOD(mediaControls, 11, PutBool)(mediaControls, TRUE);
    XAML_METHOD(mediaControls, 13, PutBool)(mediaControls, TRUE);
    XAML_METHOD(mediaControls, 17, PutBool)(mediaControls, TRUE);
    XAML_METHOD(mediaControls, 25, PutBool)(mediaControls, TRUE);
    XAML_METHOD(mediaControls, 27, PutBool)(mediaControls, TRUE);
    XAML_METHOD(mediaControls, 7, PutInt)(mediaControls, 4); /* Paused */
    if (SUCCEEDED(XAML_METHOD(mediaControls, 8, XamlGetObject)(mediaControls, &updater))) {
        XAML_METHOD(updater, 7, PutInt)(updater, 1);
        if (SUCCEEDED(XAML_METHOD(updater, 12, XamlGetObject)(updater, &music))) {
            const WCHAR* text = L"Transparency preview (paused)";
            WindowsCreateString(text, (UINT32)wcslen(text), &title);
            WindowsCreateString(L"System Transparency", 19, &artist);
            XAML_METHOD(music, 7, PutString)(music, title);
            XAML_METHOD(music, 11, PutString)(music, artist);
            WindowsDeleteString(title); WindowsDeleteString(artist);
            IUnknown_Release(music);
        }
        XAML_METHOD(updater, 17, NoArgs)(updater);
        IUnknown_Release(updater);
    }
}

static void openRow(TrayMenuPopup* popup, const WCHAR* text) {
    for (int i = 0; i < popup->count; i++) {
        MenuItemData* item = (MenuItemData*)popup->items[i].dwItemData;
        if (item && !wcscmp(item->text, text)) { selectTrayMenuRow(popup, i, true); return; }
    }
}

static void CALLBACK expandMenu(HWND window, UINT message, UINT_PTR timer, DWORD time) {
    (void)message; (void)time;
    KillTimer(window, timer);
    if (!activeTrayMenu) return;
    openRow(&activeTrayMenu->popups[0], tr(STR_SETTING));
    if (menuArea == -2) {
        openRow(&activeTrayMenu->popups[1],tr(STR_PRESET));
        openRow(&activeTrayMenu->popups[2],tr(STR_CUSTOM_ALPHA));
        return;
    }
    if (menuArea == -3) { openRow(&activeTrayMenu->popups[1],tr(STR_HOTKEYS)); return; }
    if (menuArea == -4) { openRow(&activeTrayMenu->popups[1],tr(STR_LANGUAGE)); return; }
    openRow(&activeTrayMenu->popups[1], tr(STR_SHELL));
    if (menuArea >= 0 && menuArea < SHELL_AREA_COUNT) {
        openRow(&activeTrayMenu->popups[2], tr(shellAreaLabel((ShellArea)menuArea)));
        openRow(&activeTrayMenu->popups[3], tr(STR_CUSTOM_ALPHA));
    }
}

static LRESULT CALLBACK captureProc(HWND window, UINT message, WPARAM w, LPARAM l) {
    if (message == WM_CAPTURE_SET && w < SHELL_AREA_COUNT) {
        *shellAreaSetting(&preview, (ShellArea)w) = (int)l >= 0;
        if ((int)l >= 0) *shellAreaAlpha(&preview, (ShellArea)w) = (BYTE)l;
        refreshShell(&preview);
        return 0;
    }
    if (message == WM_CAPTURE_MENU) {
        menuArea = (int)w;
        trayMenuPending = true;
        trayMenuPoint = (POINT){2050, 900};
        SetTimer(window, 700, 80, expandMenu);
        PostMessage(window, WM_OPEN_TRAY_MENU, 0, 0);
        return 0;
    }
    if (message == WM_PAINT) {
        PAINTSTRUCT paint; HDC dc = BeginPaint(window, &paint);
        RECT bounds; GetClientRect(window, &bounds);
        for (int y = 0; y < bounds.bottom; y += 32) {
            RECT stripe = {0,y,bounds.right,y+32};
            HBRUSH brush = CreateSolidBrush(RGB(24+y*38/bounds.bottom,48+y*45/bounds.bottom,78+y*60/bounds.bottom));
            FillRect(dc,&stripe,brush); DeleteObject(brush);
        }
        HPEN pen = CreatePen(PS_SOLID,1,RGB(76,111,145)); HGDIOBJ old = SelectObject(dc,pen);
        for (int x = 0; x < bounds.right; x += 160) { MoveToEx(dc,x,0,NULL); LineTo(dc,x,bounds.bottom); }
        for (int y = 0; y < bounds.bottom; y += 160) { MoveToEx(dc,0,y,NULL); LineTo(dc,bounds.right,y); }
        SelectObject(dc,old); DeleteObject(pen);
        SetBkMode(dc,TRANSPARENT); SetTextColor(dc,RGB(230,240,250));
        HFONT font = CreateFontW(32,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
        old = SelectObject(dc,font);
        TextOutW(dc,48,40,L"System Transparency 1.1.19",26);
        SelectObject(dc,old); DeleteObject(font); EndPaint(window,&paint); return 0;
    }
    if (message == WM_CAPTURE_CLOSE || message == WM_CLOSE || (message == WM_TIMER && w == 999)) {
        PostQuitMessage(0); return 0;
    }
    return trayWindowProc(window,message,w,l);
}

int main(int argc, char** argv) {
    if (argc > 1) {
        HWND window = FindWindowW(CAPTURE_CLASS, NULL);
        if (!window) return 2;
        if (!strcmp(argv[1], "--set") && argc > 3) SendMessage(window,WM_CAPTURE_SET,atoi(argv[2]),atoi(argv[3]));
        else if (!strcmp(argv[1], "--menu")) PostMessage(window,WM_CAPTURE_MENU,argc > 2 ? atoi(argv[2]) : -1,0);
        else if (!strcmp(argv[1], "--close")) PostMessage(window,WM_CAPTURE_CLOSE,0,0);
        return 0;
    }
    RoInitialize(RO_INIT_SINGLETHREADED);
    preview = new_App(); preview.settings.save = discardSave;
    preview.settings.language = LANGUAGE_ENGLISH; preview.settings.preset = PRESET_SOLID;
    preview.settings.explorerAuto = preview.settings.popupTransparency = false;
    appContext = &preview; ensureUiResources();
    WNDCLASSW wc = {.lpfnWndProc=captureProc,.hInstance=GetModuleHandle(NULL),.lpszClassName=CAPTURE_CLASS};
    RegisterClassW(&wc);
    RECT work; SystemParametersInfoW(SPI_GETWORKAREA,0,&work,0);
    preview.trayWindow = CreateWindowExW(0,wc.lpszClassName,L"System Transparency Preview",WS_POPUP,
        work.left,work.top,work.right-work.left,work.bottom-work.top,NULL,NULL,wc.hInstance,NULL);
    ShowWindow(preview.trayWindow,SW_SHOW);
    /* The launcher hides its console via STARTUPINFO. Show the preview after
     * that first ShowWindow consumes the launcher's initial visibility hint. */
    ShowWindow(preview.trayWindow,SW_SHOW); SetForegroundWindow(preview.trayWindow);
    enablePausedMedia(preview.trayWindow);
    SetTimer(preview.trayWindow,999,300000,NULL);
    MSG message;
    while (GetMessage(&message,NULL,0,0) > 0) { TranslateMessage(&message); DispatchMessage(&message); }
    stopShell();
    if (mediaControls) IUnknown_Release(mediaControls);
    preview.tracker.restoreAll(&preview.tracker,&preview.transparency);
    DestroyWindow(preview.trayWindow); RoUninitialize(); return 0;
}
