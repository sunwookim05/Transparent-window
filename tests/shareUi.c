/* Production recording controls and keyboard hooks on a private desktop. */
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <windows.h>
#include <assert.h>
#include <stdio.h>
static WCHAR shareUiRoot[256];
static UINT WINAPI recordUiInput(UINT count, LPINPUT input, int size) {
    (void)input; assert(count == 1 && size == sizeof(INPUT)); return count;
}
#define SHARE_SETTINGS_KEY shareUiRoot
#define SHARE_NO_FIREWALL
#define SHARE_SEND_INPUT recordUiInput
#include "../src/InputShare.c"
#include "../src/App.c"

static void noSave(Settings* settings) { (void)settings; }
static void pump(void) {
    MSG message;
    while (PeekMessageW(&message,NULL,0,0,PM_REMOVE)) { TranslateMessage(&message); DispatchMessageW(&message); }
}
static void press(UINT vk, BOOL down) {
    KBDLLHOOKSTRUCT key={.vkCode=vk};
    assert(keyboardHook(HC_ACTION,down ? WM_KEYDOWN : WM_KEYUP,(LPARAM)&key) == 1);
}
static DWORD WINAPI testUi(void* parameter) {
    assert(SetThreadDesktop((HDESK)parameter));
    App app=new_App(); appContext=&app; app.settings.save=noSave; app.settings.language=LANGUAGE_ENGLISH;
    WNDCLASSW owner={.lpfnWndProc=trayWindowProc,.hInstance=GetModuleHandleW(NULL),.lpszClassName=L"ShareUiTest.Owner"};
    assert(RegisterClassW(&owner));
    app.trayWindow=CreateWindowW(owner.lpszClassName,L"",0,0,0,0,0,HWND_MESSAGE,NULL,owner.hInstance,NULL);
    assert(app.trayWindow);
    app.inputShare=InputShare_create(app.trayWindow,WM_SHARE_CHANGED); assert(app.inputShare && !app.inputShare->enabled);
    showDashboard(&app,1);
    assert(dashboard.window && IsWindowVisible(dashControl(DASH_SHARE_KEY)));
    SendMessageW(dashControl(DASH_SHARE_KEY),BM_CLICK,0,0); assert(InputShare_isRecordingHotkey(app.inputShare));
    press(VK_LCONTROL,TRUE); press(VK_LSHIFT,TRUE); press('K',TRUE); press('K',FALSE);
    press(VK_LSHIFT,FALSE); press(VK_LCONTROL,FALSE); pump();
    InputShareSnapshot snapshot; InputShare_snapshot(app.inputShare,&snapshot);
    assert(!snapshot.recordingHotkey && snapshot.hotkeyModifiers == (MOD_CONTROL|MOD_SHIFT) && snapshot.hotkeyKey == 'K');
    WCHAR text[256]; GetWindowTextW(dashControl(DASH_SHARE_KEY),text,256); assert(wcsstr(text,L"Ctrl + Shift + K"));
    SendMessageW(dashControl(DASH_SHARE_KEY),BM_CLICK,0,0); press(VK_ESCAPE,TRUE); press(VK_ESCAPE,FALSE);
    assert(!InputShare_isRecordingHotkey(app.inputShare));
    SendMessageW(dashControl(DASH_SHARE_KEY),BM_CLICK,0,0);
    SendMessageW(GetDlgItem(dashboard.window,DASH_NAV_HOME),BM_CLICK,0,0); assert(!InputShare_isRecordingHotkey(app.inputShare));
    showDashboard(&app,1);

    HMENU menu=CreatePopupMenu(); resetMenuItems();
    appendDarkMenu(menu,MF_STRING,ID_PANEL_SHARE_KEY,shareKeyTitle(),false,false);
    appendDarkMenu(menu,MF_STRING,ID_SHARE_EDGES,L"Screen-edge switching",false,false);
    WNDCLASSW popup={.lpfnWndProc=trayMenuProc,.hInstance=GetModuleHandleW(NULL),.lpszClassName=L"TransparencyContextSurface"};
    assert(RegisterClassW(&popup));
    TrayMenuState state={.owner=app.trayWindow,.work={0,0,1920,1080}}; activeTrayMenu=&state;
    assert(openTrayMenuPopup(&state,menu,0,(POINT){500,500}));
    trayMenuKey(&state,VK_DOWN); trayMenuKey(&state,VK_RETURN);
    assert(InputShare_isRecordingHotkey(app.inputShare) && !state.done);
    press(VK_LCONTROL,TRUE); press(VK_LMENU,TRUE); press(VK_LWIN,TRUE);
    press(VK_LWIN,FALSE); press(VK_LMENU,FALSE); press(VK_LCONTROL,FALSE); pump();
    InputShare_snapshot(app.inputShare,&snapshot);
    assert(!snapshot.recordingHotkey && snapshot.hotkeyModifiers == (MOD_CONTROL|MOD_ALT|MOD_WIN) && !snapshot.hotkeyKey && !state.done);
    GetWindowTextW(dashControl(DASH_SHARE_KEY),text,256); assert(wcsstr(text,L"Ctrl + Alt + Win"));
    trayMenuKey(&state,VK_RETURN); assert(InputShare_isRecordingHotkey(app.inputShare));
    press(VK_ESCAPE,TRUE); press(VK_ESCAPE,FALSE); assert(!state.done && !InputShare_isRecordingHotkey(app.inputShare));
    trayMenuKey(&state,VK_RETURN); assert(InputShare_isRecordingHotkey(app.inputShare));
    finishTrayMenu(0); assert(!InputShare_isRecordingHotkey(app.inputShare));
    closeTrayMenuChildren(&state,-1); activeTrayMenu=NULL; DestroyMenu(menu); pump();
    assert(!app.inputShare->enabled && !app.inputShare->thread && !app.inputShare->rawRegistered);
    destroyDashboard(); InputShare_destroy(app.inputShare); app.inputShare=NULL;
    DestroyWindow(app.trayWindow); app.tracker.dispose(&app.tracker); appContext=NULL;
    return 0;
}
int main(void) {
    _set_error_mode(_OUT_TO_STDERR);
    swprintf(shareUiRoot,256,L"Software\\SystemTransparency.Tests\\ShareUi-%lu",GetCurrentProcessId());
    HDESK desktop=CreateDesktopW(L"SystemTransparency.ShareUi.Test",NULL,NULL,0,GENERIC_ALL,NULL); assert(desktop);
    HANDLE thread=CreateThread(NULL,0,testUi,desktop,0,NULL); assert(thread);
    assert(WaitForSingleObject(thread,30000) == WAIT_OBJECT_0);
    DWORD code=1; GetExitCodeThread(thread,&code); CloseHandle(thread); CloseDesktop(desktop);
    RegDeleteTreeW(HKEY_CURRENT_USER,shareUiRoot);
    if (code) return 1;
    puts("Sharing UI: dashboard and inline right-click recorder, modifier-only/custom keyboard combinations, hook routing while menu is open, shared labels, Escape and navigation/dismissal cancellation passed on a private desktop.");
    return 0;
}
