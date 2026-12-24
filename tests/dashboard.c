/* Production controls on a private desktop; no real input or saved settings. */
#include <assert.h>
#include "../src/App.c"
static int dashboardSaves, dashboardUpdates;
static void saveDashboardTest(Settings* settings) { (void)settings; dashboardSaves++; }
static void updateDashboardTest(App* app) { dashboardUpdates++; EnumWindows(applyExplorerAutoWindow,(LPARAM)app); }

static void command(int id, int notification) {
    SendMessageW(dashboard.window,WM_COMMAND,MAKEWPARAM(id,notification),(LPARAM)dashControl(id));
}

static DWORD WINAPI checkDashboard(void* parameter) {
    assert(SetThreadDesktop((HDESK)parameter));
    App app=new_App(); app.settings.save=saveDashboardTest; app.applyExplorerAutoAll=updateDashboardTest;
    appContext=&app;
    app.trayIconV4=TRUE;
    assert(isTrayDashboard(&app,MAKELPARAM(NIN_SELECT,TRAY_ID)));
    assert(isTrayDashboard(&app,MAKELPARAM(NIN_KEYSELECT,TRAY_ID)));
    assert(!isTrayDashboard(&app,MAKELPARAM(NIN_SELECT,TRAY_ID+1)));
    assert(!isTrayDashboard(&app,MAKELPARAM(WM_CONTEXTMENU,TRAY_ID)));
    app.trayIconV4=FALSE;
    assert(isTrayDashboard(&app,WM_LBUTTONUP) && !isTrayDashboard(&app,WM_RBUTTONUP));
    WNDCLASSW wc={.lpfnWndProc=trayWindowProc,.hInstance=GetModuleHandle(NULL),.lpszClassName=L"DashboardTestOwner"};
    assert(RegisterClassW(&wc));
    app.trayWindow=CreateWindowW(wc.lpszClassName,L"",0,0,0,0,0,HWND_MESSAGE,NULL,wc.hInstance,NULL);
    assert(app.trayWindow);
    WNDCLASSW explorerClass={.lpfnWndProc=DefWindowProcW,.hInstance=GetModuleHandle(NULL),.lpszClassName=L"CabinetWClass"};
    assert(RegisterClassW(&explorerClass));
    HWND explorer=CreateWindowW(explorerClass.lpszClassName,L"",WS_OVERLAPPED,0,0,200,100,NULL,NULL,explorerClass.hInstance,NULL);
    assert(explorer);
    shellThread=shellWake=CreateEventW(NULL,FALSE,FALSE,NULL); assert(shellThread);
    app.settings.language=LANGUAGE_ENGLISH;
    showDashboard(&app,0);
    assert(dashboard.window && dashboard.content && IsWindowVisible(dashboard.window));
    assert(dashboard.controlCount < 96 && GetDlgCtrlID(dashControl(DASH_SHELL_SLIDER+SHELL_MEDIA)) == DASH_SHELL_SLIDER+SHELL_MEDIA);
    HWND original=dashboard.window;
    assert(!(GetWindowLongPtrW(original,GWL_STYLE)&WS_CAPTION) && GetDlgItem(original,DASH_CLOSE));
    RECT frame; GetWindowRect(original,&frame);
    assert(frame.right-frame.left <= 640 && frame.bottom-frame.top <= 660);
    assert(SendMessageW(original,WM_NCHITTEST,0,MAKELPARAM(frame.left+120,frame.top+20)) == HTCAPTION);
    assert(GetWindowLongPtrW(dashControl(DASH_PRESET),GWL_STYLE)&CBS_OWNERDRAWFIXED);
    BYTE dashboardAlpha=0; DWORD dashboardFlags=0;
    assert(GetLayeredWindowAttributes(original,NULL,&dashboardAlpha,&dashboardFlags) && dashboardAlpha == 150 && (dashboardFlags&LWA_ALPHA));
    saveMenuAlpha(200);
    assert(GetLayeredWindowAttributes(original,NULL,&dashboardAlpha,&dashboardFlags) && dashboardAlpha == 200);
    BYTE explorerAlpha=0; assert(GetLayeredWindowAttributes(explorer,NULL,&explorerAlpha,&dashboardFlags) && explorerAlpha == 200);
    saveMenuAlpha(150);
    assert(GetLayeredWindowAttributes(original,NULL,&dashboardAlpha,&dashboardFlags) && dashboardAlpha == 150);
    assert(GetLayeredWindowAttributes(explorer,NULL,&explorerAlpha,&dashboardFlags) && explorerAlpha == 150);
    const BYTE expectedAlpha[]={229,196,163,130,97,64};
    for (int area=0;area<SHELL_AREA_COUNT;area++) {
        app.settings.reset(&app.settings); app.settings.language=LANGUAGE_ENGLISH; refreshDashboard();
        assert(!IsWindowEnabled(dashControl(DASH_SHELL_SLIDER+area)));
        SendMessageW(dashControl(DASH_SHELL_ENABLE+area),BM_CLICK,0,0);
        int before=dashboardSaves;
        SendMessageW(dashControl(DASH_SHELL_SLIDER+area),TBM_SETPOS,TRUE,10+area*13);
        SendMessageW(dashboard.window,WM_HSCROLL,TB_THUMBPOSITION,(LPARAM)dashControl(DASH_SHELL_SLIDER+area));
        assert(dashboardSaves == before+1 && *shellAreaSetting(&app,(ShellArea)area));
        assert(*shellAreaAlpha(&app,(ShellArea)area) == expectedAlpha[area]);
        for (int other=0;other<SHELL_AREA_COUNT;other++) if (other != area) {
            assert(!*shellAreaSetting(&app,(ShellArea)other) && !*shellAreaAlpha(&app,(ShellArea)other));
        }
        SendMessageW(dashControl(DASH_SHELL_ENABLE+area),BM_CLICK,0,0);
        assert(!*shellAreaSetting(&app,(ShellArea)area));
        assert(!IsWindowEnabled(dashControl(DASH_SHELL_SLIDER+area)));
        WCHAR value[64]; GetWindowTextW(dashControl(DASH_VALUE_BASE+area),value,64); assert(!wcscmp(value,L"Default"));
        before=dashboardSaves;
        SendMessageW(dashControl(DASH_SHELL_SLIDER+area),TBM_SETPOS,TRUE,100);
        command(DASH_SHELL_SLIDER+area,0);
        SendMessageW(dashboard.window,WM_HSCROLL,TB_THUMBPOSITION,(LPARAM)dashControl(DASH_SHELL_SLIDER+area));
        assert(dashboardSaves == before && !*shellAreaSetting(&app,(ShellArea)area) && *shellAreaAlpha(&app,(ShellArea)area) == expectedAlpha[area]);
    }
    int before=dashboardSaves;
    assert(SendMessageW(dashControl(DASH_WINDOW_ALPHA),TBM_GETRANGEMIN,0,0) == 60);
    assert(SendMessageW(dashControl(DASH_WINDOW_ALPHA),TBM_GETRANGEMAX,0,0) == 255);
    SendMessageW(dashControl(DASH_WINDOW_ALPHA),TBM_SETPOS,TRUE,127);
    SendMessageW(dashboard.window,WM_HSCROLL,TB_THUMBPOSITION,(LPARAM)dashControl(DASH_WINDOW_ALPHA));
    assert(app.settings.preset == PRESET_CUSTOM && app.settings.customAlpha == 127 && dashboardSaves == before+1);
    assert(GetLayeredWindowAttributes(original,NULL,&dashboardAlpha,&dashboardFlags) && dashboardAlpha == 127);
    // Every alpha is selectable without percentage rounding, on both windows.
    for (int alpha=60;alpha<=255;alpha++) {
        SendMessageW(dashControl(DASH_WINDOW_ALPHA),TBM_SETPOS,TRUE,alpha);
        SendMessageW(dashboard.window,WM_HSCROLL,TB_THUMBPOSITION,(LPARAM)dashControl(DASH_WINDOW_ALPHA));
        assert(app.settings.customAlpha == alpha);
        assert(GetLayeredWindowAttributes(original,NULL,&dashboardAlpha,&dashboardFlags) && dashboardAlpha == alpha);
        assert(GetLayeredWindowAttributes(explorer,NULL,&explorerAlpha,&dashboardFlags) && explorerAlpha == alpha);
        WCHAR displayed[32],expected[32]; swprintf(expected,32,L"%d",alpha);
        GetWindowTextW(dashControl(DASH_VALUE_BASE+SHELL_AREA_COUNT),displayed,32); assert(!wcscmp(displayed,expected));
    }
    SendMessageW(dashControl(DASH_PRESET),CB_SETCURSEL,PRESET_GHOST,0); command(DASH_PRESET,CBN_SELCHANGE);
    assert(app.settings.preset == PRESET_GHOST && getCurrentAlpha(&app) == 80);
    assert(GetLayeredWindowAttributes(original,NULL,&dashboardAlpha,&dashboardFlags) && dashboardAlpha == 80);
    before=dashboardSaves;
    SendMessageW(dashboard.window,WM_HSCROLL,TB_ENDTRACK,(LPARAM)dashControl(DASH_WINDOW_ALPHA));
    assert(dashboardSaves == before && app.settings.preset == PRESET_GHOST && getCurrentAlpha(&app) == 80);
    WCHAR alphaText[64]; GetWindowTextW(dashControl(DASH_VALUE_BASE+SHELL_AREA_COUNT),alphaText,64); assert(!wcscmp(alphaText,L"80"));
    SendMessageW(dashControl(DASH_PRESET),CB_SETCURSEL,(WPARAM)-1,0); command(DASH_PRESET,CBN_SELCHANGE);
    assert(app.settings.preset == PRESET_GHOST);
    SendMessageW(GetDlgItem(dashboard.window,DASH_NAV_GENERAL),BM_CLICK,0,0);
    assert(dashboard.page == 2 && IsWindowVisible(dashControl(DASH_LANGUAGE)) && !IsWindowVisible(dashControl(DASH_WINDOW_ALPHA)));
    int updates=dashboardUpdates;
    assert(app.settings.protectGames && SendMessageW(dashControl(DASH_GAME_PROTECTION),BM_GETCHECK,0,0) == BST_CHECKED);
    SendMessageW(dashControl(DASH_GAME_PROTECTION),BM_CLICK,0,0); assert(!app.settings.protectGames);
    SendMessageW(dashControl(DASH_GAME_PROTECTION),BM_CLICK,0,0); assert(app.settings.protectGames);
    SendMessageW(dashControl(DASH_EXPLORER),BM_CLICK,0,0);
    assert(!app.settings.explorerAuto && dashboardUpdates == updates+1);
    SendMessageW(dashControl(DASH_POPUPS),BM_CLICK,0,0); assert(!app.settings.popupTransparency);
    SendMessageW(dashControl(DASH_KEY_BASE),BM_CLICK,0,0); assert(recordingAction == HOTKEY_ACTION_APPLY);
    SendMessageW(app.trayWindow,WM_TRAY_RECORD,HOTKEY_MOD_ALT|HOTKEY_MOD_SHIFT,HOTKEY_ACTION_APPLY);
    assert(!recordingAction && app.settings.applyModifiers == (HOTKEY_MOD_ALT|HOTKEY_MOD_SHIFT));
    SendMessageW(dashControl(DASH_LANGUAGE),CB_SETCURSEL,LANGUAGE_KOREAN,0); command(DASH_LANGUAGE,CBN_SELCHANGE);
    assert(app.settings.language == LANGUAGE_KOREAN);
    WCHAR label[128]; GetWindowTextW(GetDlgItem(dashboard.window,DASH_NAV_HOME),label,128);
    assert(!wcscmp(label,L"투명도"));
    showDashboard(&app,2);
    assert(GetLayeredWindowAttributes(original,NULL,&dashboardAlpha,&dashboardFlags) && dashboardAlpha == getCurrentAlpha(&app));
    SendMessageW(GetDlgItem(dashboard.window,DASH_NAV_SHARE),BM_CLICK,0,0);
    assert(dashboard.page == 1 && IsWindowVisible(dashControl(DASH_SHARE_NAME)) && !IsWindowVisible(dashControl(DASH_WINDOW_ALPHA)));
    SetWindowTextW(dashControl(DASH_SHARE_NAME),L"DESKTOP-TEST");
    assert(GetWindowTextLengthW(dashControl(DASH_SHARE_NAME)) == 12);
    SendMessageW(dashboard.window,WM_CLOSE,0,0); assert(IsWindow(dashboard.window) && !IsWindowVisible(dashboard.window));
    showDashboard(&app,0); assert(dashboard.window == original && IsWindowVisible(original));
    SetWindowPos(original,NULL,0,0,620,440,SWP_NOZORDER|SWP_NOACTIVATE);
    dashScroll(SB_PAGEDOWN,0); assert(dashboard.scroll > 0);
    destroyDashboard(); assert(!dashboard.window);
    CloseHandle(shellWake); shellWake=shellThread=NULL;
    DestroyWindow(explorer); DestroyWindow(app.trayWindow); app.tracker.dispose(&app.tracker); appContext=NULL;
    return 0;
}

int main(void) {
    _set_error_mode(_OUT_TO_STDERR);
    HDESK desktop=CreateDesktopW(L"SystemTransparency.Dashboard.Test",NULL,NULL,0,GENERIC_ALL,NULL); assert(desktop);
    HANDLE thread=CreateThread(NULL,0,checkDashboard,desktop,0,NULL); assert(thread);
    assert(WaitForSingleObject(thread,30000) == WAIT_OBJECT_0);
    DWORD code=1; GetExitCodeThread(thread,&code); CloseHandle(thread); CloseDesktop(desktop);
    if (code) return 1;
    puts("Dashboard: custom frame and drag, three tabs, exact Explorer alpha 60..255 on both windows, six shell percentage sliders, disabled/default rows, preset preservation, selectors, recording, language, window reuse and scrolling passed on a private desktop.");
    return 0;
}
