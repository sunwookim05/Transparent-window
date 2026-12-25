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
#define SHARE_NO_CLIPBOARD
#define SHARE_NO_AUDIO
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
static void CALLBACK clickClipboardMenu(HWND owner,UINT message,UINT_PTR timer,DWORD time) {
    (void)message;(void)time;KillTimer(owner,timer);assert(activeTrayMenu);
    for (int stage=0;stage<4;stage++) {
        TrayMenuPopup* popup=&activeTrayMenu->popups[stage];int selected=-1;
        for(int i=0;i<popup->count;i++) {
            MenuItemData* item=(MenuItemData*)popup->items[i].dwItemData;
            const WCHAR* text=stage==0?tr(STR_SETTING):stage==1?L"Clipboard sharing":L"PC-B";
            if(item&&(stage==3 ? popup->items[i].wID==ID_CLIPBOARD_BASE+16 : !wcscmp(item->text,text))) selected=i;
        }
        assert(selected>=0);POINT point={popup->rows[selected].left+20,popup->rows[selected].top+16};
        ClientToScreen(popup->window,&point);ScreenToClient(activeTrayMenu->popups[0].window,&point);
        SendMessageW(activeTrayMenu->popups[0].window,WM_LBUTTONDOWN,0,MAKELPARAM(point.x,point.y));
        SendMessageW(activeTrayMenu->popups[0].window,WM_LBUTTONUP,0,MAKELPARAM(point.x,point.y));
    }
}
static int audioMenuAction;
static void CALLBACK clickAudioMenu(HWND owner,UINT message,UINT_PTR timer,DWORD time) {
    (void)message;(void)time;KillTimer(owner,timer);assert(activeTrayMenu && menuItemCount < 192);
    for(int stage=0;stage<4;stage++) {
        TrayMenuPopup* popup=&activeTrayMenu->popups[stage];int selected=-1;
        for(int i=0;i<popup->count;i++) {
            MenuItemData* item=(MenuItemData*)popup->items[i].dwItemData;
            const WCHAR* text=stage==0?tr(STR_SETTING):stage==1?dashAudioSharing():audioMenuAction==0?L"Main PC":L"PC-B";
            UINT command=audioMenuAction==0?ID_AUDIO_MAIN_BASE+1:ID_AUDIO_BASE+32+(audioMenuAction==1?0:audioMenuAction==3?6:4);
            if(item&&(stage==3?popup->items[i].wID==command:!wcscmp(item->text,text)))selected=i;
        }
        assert(selected>=0);POINT point={popup->rows[selected].left+20,popup->rows[selected].top+16};ClientToScreen(popup->window,&point);ScreenToClient(activeTrayMenu->popups[0].window,&point);
        SendMessageW(activeTrayMenu->popups[0].window,WM_LBUTTONDOWN,0,MAKELPARAM(point.x,point.y));SendMessageW(activeTrayMenu->popups[0].window,WM_LBUTTONUP,0,MAKELPARAM(point.x,point.y));
    }
}
static void testAudioControls(App* app) {
    InputShareSnapshot snapshot;InputShare_snapshot(app->inputShare,&snapshot);assert(!snapshot.isMainComputer&&!snapshot.computers[2].audioSharing);
    SendMessageW(dashControl(DASH_SHARE_MAIN),CB_SETCURSEL,1,0);SendMessageW(dashboard.window,WM_COMMAND,MAKEWPARAM(DASH_SHARE_MAIN,CBN_SELCHANGE),(LPARAM)dashControl(DASH_SHARE_MAIN));
    InputShare_snapshot(app->inputShare,&snapshot);assert(snapshot.isMainComputer);
    SendMessageW(dashControl(DASH_SHARE_AUDIO),BM_CLICK,0,0);assert(IsWindowEnabled(dashControl(DASH_SHARE_AUDIO_VOLUME)));
    SendMessageW(dashControl(DASH_SHARE_AUDIO_VOLUME),TBM_SETPOS,TRUE,37);SendMessageW(dashboard.window,WM_HSCROLL,TB_THUMBPOSITION,(LPARAM)dashControl(DASH_SHARE_AUDIO_VOLUME));
    InputShare_snapshot(app->inputShare,&snapshot);assert(snapshot.computers[2].audioSharing&&snapshot.computers[2].audioVolume==37&&!snapshot.computers[1].audioSharing);
    SendMessageW(dashControl(DASH_SHARE_MAIN),CB_SETCURSEL,3,0);SendMessageW(dashboard.window,WM_COMMAND,MAKEWPARAM(DASH_SHARE_MAIN,CBN_SELCHANGE),(LPARAM)dashControl(DASH_SHARE_MAIN));assert(!IsWindowEnabled(dashControl(DASH_SHARE_AUDIO_VOLUME)));
    for(audioMenuAction=0;audioMenuAction<4;audioMenuAction++){assert(SetTimer(app->trayWindow,902,20,clickAudioMenu));trayMenuPoint=(POINT){400,300};trayMenuPending=TRUE;SendMessageW(app->trayWindow,WM_OPEN_TRAY_MENU,0,0);if(audioMenuAction==1)InputShare_setAudioSharing(app->inputShare,2,TRUE);}
    InputShare_snapshot(app->inputShare,&snapshot);assert(snapshot.isMainComputer&&snapshot.computers[2].audioSharing&&snapshot.computers[2].audioVolume==75);
    assert(!snapshot.computers[2].mediaSharing && snapshot.computers[1].mediaSharing);
    refreshDashboard();assert(SendMessageW(dashControl(DASH_SHARE_MEDIA),BM_GETCHECK,0,0)==BST_UNCHECKED);
    SendMessageW(dashControl(DASH_SHARE_MEDIA),BM_CLICK,0,0);InputShare_snapshot(app->inputShare,&snapshot);assert(snapshot.computers[2].mediaSharing);
    InputShare_setAudioSharing(app->inputShare,2,FALSE);InputShare_setMainComputer(app->inputShare,-1);pump();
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
    assert(InputShare_setComputer(app.inputShare,1,L"PC-A") && InputShare_setComputer(app.inputShare,2,L"PC-B") && InputShare_setComputer(app.inputShare,3,L"PC-C")); pump();
    SendMessageW(dashControl(DASH_SHARE_DEVICE_BASE+2),BM_CLICK,0,0);
    InputShareSnapshot groupState; InputShare_snapshot(app.inputShare,&groupState); assert(groupState.selectedComputer == 2);
    assert(groupState.computers[2].textSharing && groupState.computers[2].fileSharing);
    testAudioControls(&app);
    SendMessageW(dashControl(DASH_SHARE_TEXT),BM_CLICK,0,0);
    SendMessageW(dashControl(DASH_SHARE_FILES),BM_CLICK,0,0);
    InputShare_snapshot(app.inputShare,&groupState);
    assert(!groupState.computers[2].textSharing && !groupState.computers[2].fileSharing);
    assert(groupState.computers[1].textSharing && groupState.computers[1].fileSharing);
    SendMessageW(dashControl(DASH_SHARE_TEXT),BM_CLICK,0,0);
    SendMessageW(dashControl(DASH_SHARE_FILES),BM_CLICK,0,0);
    assert(SetTimer(app.trayWindow,901,20,clickClipboardMenu));trayMenuPoint=(POINT){400,300};trayMenuPending=TRUE;
    SendMessageW(app.trayWindow,WM_OPEN_TRAY_MENU,0,0);
    InputShare_snapshot(app.inputShare,&groupState);
    assert(!groupState.computers[2].textSharing && groupState.computers[2].fileSharing);
    assert(groupState.computers[1].textSharing && groupState.computers[1].fileSharing);
    InputShare_setClipboardSharing(app.inputShare,2,TRUE,TRUE);pump();
    WCHAR computerName[INPUT_SHARE_NAME]; GetWindowTextW(dashControl(DASH_SHARE_NAME),computerName,INPUT_SHARE_NAME); assert(!wcscmp(computerName,L"PC-B"));
    SendMessageW(dashControl(DASH_SHARE_SIDE),CB_SETCURSEL,SHARE_LAYOUT_GRID,0);
    SendMessageW(dashboard.window,WM_COMMAND,MAKEWPARAM(DASH_SHARE_SIDE,CBN_SELCHANGE),(LPARAM)dashControl(DASH_SHARE_SIDE));
    InputShare_snapshot(app.inputShare,&groupState); assert(groupState.layout == SHARE_LAYOUT_GRID);
    RECT firstCell,lastCell; GetWindowRect(dashControl(DASH_SHARE_DEVICE_BASE),&firstCell); GetWindowRect(dashControl(DASH_SHARE_DEVICE_BASE+2),&lastCell);
    assert(lastCell.top > firstCell.top);
    // Both layouts keep the final action visible at the default window size.
    RECT viewport,finalAction; GetClientRect(dashboard.content,&viewport);
    GetWindowRect(dashControl(DASH_SHARE_FORGET),&finalAction); MapWindowPoints(NULL,dashboard.content,(POINT*)&finalAction,2);
    assert(!dashboard.scroll && finalAction.top >= 0 && finalAction.bottom <= viewport.bottom);
    HWND drag= dashControl(DASH_SHARE_DEVICE_BASE+1); RECT target; GetWindowRect(dashControl(DASH_SHARE_DEVICE_BASE+3),&target);
    POINT drop={(target.left+target.right)/2,(target.top+target.bottom)/2}; ScreenToClient(drag,&drop);
    SendMessageW(drag,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(8,8));
    SendMessageW(drag,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(drop.x,drop.y));
    SendMessageW(drag,WM_LBUTTONUP,0,MAKELPARAM(drop.x,drop.y));
    InputShare_snapshot(app.inputShare,&groupState); assert(groupState.order[1] == 3 && groupState.order[3] == 1 && !GetCapture());
    SendMessageW(dashControl(DASH_SHARE_SENSITIVITY),TBM_SETPOS,TRUE,175);
    SendMessageW(dashboard.window,WM_HSCROLL,TB_THUMBPOSITION,(LPARAM)dashControl(DASH_SHARE_SENSITIVITY));
    InputShare_snapshot(app.inputShare,&groupState); assert(groupState.sensitivity == 175);
    SendMessageW(dashControl(DASH_SHARE_RECONNECT),BM_CLICK,0,0); InputShare_snapshot(app.inputShare,&groupState); assert(!groupState.autoReconnect);
    SendMessageW(dashControl(DASH_SHARE_REMOVE),BM_CLICK,0,0); InputShare_snapshot(app.inputShare,&groupState);
    assert(!*groupState.computers[2].name && !wcscmp(groupState.computers[1].name,L"PC-A") && !wcscmp(groupState.computers[3].name,L"PC-C"));
    // Requests are approved by the displayed ID, not worker-array order.
    InputShare* requestA=app.inputShare->group->links[2]; InputShare* requestB=app.inputShare->group->links[0];
    requestA->working=requestB->working=TRUE; requestA->deviceIndex=1; requestB->deviceIndex=2;
    requestA->snapshot.pendingApproval=requestB->snapshot.pendingApproval=TRUE;
    requestA->snapshot.pendingRequestId=107; requestB->snapshot.pendingRequestId=205;
    lstrcpyW(requestA->snapshot.pendingName,L"PC-A"); lstrcpyW(requestB->snapshot.pendingName,L"PC-NEW");
    ShowWindow(dashboard.window,SW_HIDE);
    SendMessageW(app.trayWindow,WM_SHARE_CHANGED,0,0);
    assert(IsWindowVisible(dashboard.window) && dashboard.page == 1 && IsWindowVisible(dashControl(DASH_SHARE_ALLOW)));
    assert(dashboard.pendingRequestId == 107);
    dashboard.clickedRequestId=107; requestA->snapshot.pendingRequestId=108;
    SendMessageW(dashControl(DASH_SHARE_ALLOW),BM_CLICK,0,0); assert(!requestA->approval && !requestB->approval);
    SendMessageW(dashControl(DASH_SHARE_ALLOW),BM_CLICK,0,0); assert(requestA->approval == 1 && !requestB->approval);
    requestA->snapshot.pendingApproval=FALSE; refreshDashboard();
    SendMessageW(dashControl(DASH_SHARE_DENY),BM_CLICK,0,0); assert(requestB->approval == -1);
    assert(!InputShare_approveRequest(app.inputShare,99999,TRUE));
    requestA->snapshot.pendingApproval=requestB->snapshot.pendingApproval=FALSE; requestA->working=requestB->working=FALSE;
    refreshDashboard();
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
    assert(RegisterClassW(&popup) || GetLastError() == ERROR_CLASS_ALREADY_EXISTS);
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
    puts("Sharing UI: four device tiles, row/grid selection, drag reordering, per-PC editing/removal, sensitivity, automatic reconnection, approval request binding, dashboard/right-click shortcut recording, main-PC selection and per-PC audio/media/volume passed on a private desktop.");
    return 0;
}
