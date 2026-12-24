/* Production controls on a private desktop; no real input or saved settings. */
#include <assert.h>
#include "../src/App.c"
static int dashboardSaves, dashboardUpdates;
static void saveDashboardTest(Settings* settings) { (void)settings; dashboardSaves++; }
static void updateDashboardTest(App* app) { (void)app; dashboardUpdates++; }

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
    shellThread=shellWake=CreateEventW(NULL,FALSE,FALSE,NULL); assert(shellThread);
    app.settings.language=LANGUAGE_ENGLISH;
    showDashboard(&app,0);
    assert(dashboard.window && dashboard.content && IsWindowVisible(dashboard.window));
    assert(dashboard.controlCount < 96 && GetDlgCtrlID(dashControl(DASH_SHELL_SLIDER+SHELL_MEDIA)) == DASH_SHELL_SLIDER+SHELL_MEDIA);
    HWND original=dashboard.window;
    for (int area=0;area<SHELL_AREA_COUNT;area++) {
        app.settings.reset(&app.settings); app.settings.language=LANGUAGE_ENGLISH; refreshDashboard();
        int before=dashboardSaves;
        SendMessageW(dashControl(DASH_SHELL_SLIDER+area),TBM_SETPOS,TRUE,area*31);
        SendMessageW(dashboard.window,WM_HSCROLL,TB_THUMBPOSITION,(LPARAM)dashControl(DASH_SHELL_SLIDER+area));
        assert(dashboardSaves == before+1 && *shellAreaSetting(&app,(ShellArea)area));
        assert(*shellAreaAlpha(&app,(ShellArea)area) == area*31);
        for (int other=0;other<SHELL_AREA_COUNT;other++) if (other != area) {
            assert(!*shellAreaSetting(&app,(ShellArea)other) && !*shellAreaAlpha(&app,(ShellArea)other));
        }
        SendMessageW(dashControl(DASH_SHELL_ENABLE+area),BM_CLICK,0,0);
        assert(!*shellAreaSetting(&app,(ShellArea)area));
    }
    int before=dashboardSaves;
    SendMessageW(dashControl(DASH_WINDOW_ALPHA),TBM_SETPOS,TRUE,61);
    SendMessageW(dashboard.window,WM_HSCROLL,TB_THUMBPOSITION,(LPARAM)dashControl(DASH_WINDOW_ALPHA));
    assert(app.settings.preset == PRESET_CUSTOM && app.settings.customAlpha == 61 && dashboardSaves == before+1);
    SendMessageW(dashControl(DASH_PRESET),CB_SETCURSEL,PRESET_GHOST,0); command(DASH_PRESET,CBN_SELCHANGE);
    assert(app.settings.preset == PRESET_GHOST && getCurrentAlpha(&app) == 80);
    int updates=dashboardUpdates;
    SendMessageW(dashControl(DASH_EXPLORER),BM_CLICK,0,0);
    assert(!app.settings.explorerAuto && dashboardUpdates == updates+1);
    SendMessageW(dashControl(DASH_POPUPS),BM_CLICK,0,0); assert(!app.settings.popupTransparency);
    SendMessageW(dashControl(DASH_KEY_BASE),BM_CLICK,0,0); assert(recordingAction == HOTKEY_ACTION_APPLY);
    SendMessageW(app.trayWindow,WM_TRAY_RECORD,HOTKEY_MOD_ALT|HOTKEY_MOD_SHIFT,HOTKEY_ACTION_APPLY);
    assert(!recordingAction && app.settings.applyModifiers == (HOTKEY_MOD_ALT|HOTKEY_MOD_SHIFT));
    SendMessageW(dashControl(DASH_LANGUAGE),CB_SETCURSEL,LANGUAGE_KOREAN,0); command(DASH_LANGUAGE,CBN_SELCHANGE);
    assert(app.settings.language == LANGUAGE_KOREAN);
    WCHAR label[128]; GetWindowTextW(GetDlgItem(dashboard.window,DASH_NAV_HOME),label,128);
    assert(!wcscmp(label,L"대시보드"));
    SendMessageW(GetDlgItem(dashboard.window,DASH_NAV_SHARE),BM_CLICK,0,0);
    assert(dashboard.page == 1 && IsWindowVisible(dashControl(DASH_SHARE_NAME)) && !IsWindowVisible(dashControl(DASH_WINDOW_ALPHA)));
    SetWindowTextW(dashControl(DASH_SHARE_NAME),L"DESKTOP-TEST");
    assert(GetWindowTextLengthW(dashControl(DASH_SHARE_NAME)) == 12);
    SendMessageW(dashboard.window,WM_CLOSE,0,0); assert(IsWindow(dashboard.window) && !IsWindowVisible(dashboard.window));
    showDashboard(&app,0); assert(dashboard.window == original && IsWindowVisible(original));
    SetWindowPos(original,NULL,0,0,980,640,SWP_NOZORDER|SWP_NOACTIVATE);
    dashScroll(SB_PAGEDOWN,0); assert(dashboard.scroll > 0);
    destroyDashboard(); assert(!dashboard.window);
    CloseHandle(shellWake); shellWake=shellThread=NULL;
    DestroyWindow(app.trayWindow); app.tracker.dispose(&app.tracker); appContext=NULL;
    return 0;
}

int main(void) {
    _set_error_mode(_OUT_TO_STDERR);
    HDESK desktop=CreateDesktopW(L"SystemTransparency.Dashboard.Test",NULL,NULL,0,GENERIC_ALL,NULL); assert(desktop);
    HANDLE thread=CreateThread(NULL,0,checkDashboard,desktop,0,NULL); assert(thread);
    assert(WaitForSingleObject(thread,30000) == WAIT_OBJECT_0);
    DWORD code=1; GetExitCodeThread(thread,&code); CloseHandle(thread); CloseDesktop(desktop);
    if (code) return 1;
    puts("Dashboard: tray activation, six independent sliders and switches, window presets, toggles, shortcut recording, language switching, PC sharing navigation, single instance and scrolling passed on a private desktop.");
    return 0;
}
