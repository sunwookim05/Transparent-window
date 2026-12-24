/* Open the production dashboard for screenshots without running the installer,
 * updater or input hooks. Transparency edits are kept in memory. */
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <windows.h>
static WCHAR previewShareRoot[256];
#define SHARE_SETTINGS_KEY previewShareRoot
#define SHARE_NO_FIREWALL
#include "../src/InputShare.c"
#include "../src/App.c"
#define PREVIEW_CLASS L"SystemTransparency.Dashboard.Preview.Owner"
#define WM_PREVIEW_PAGE (WM_APP+110)
#define WM_PREVIEW_LANGUAGE (WM_APP+111)
#define WM_PREVIEW_SHORTCUTS (WM_APP+112)
#define WM_PREVIEW_RECORD (WM_APP+113)
static App previewApp;
static void previewSave(Settings* settings) { (void)settings; }
static void previewWindows(App* app) { (void)app; }
static LRESULT CALLBACK previewProc(HWND window,UINT message,WPARAM w,LPARAM l) {
    if (message == WM_PREVIEW_PAGE) { if (activeTrayMenu) finishTrayMenu(0); showDashboard(&previewApp,(int)w); ShowWindow(dashboard.window,SW_SHOW); return 0; }
    if (message == WM_PREVIEW_SHORTCUTS) {
        TransparencyPreset previous=previewApp.settings.preset; previewApp.settings.preset=PRESET_SOLID;
        HMENU keys=CreatePopupMenu(); resetMenuItems();
        appendDarkMenu(keys,MF_STRING,ID_PANEL_APPLY,tr(STR_HOTKEY_APPLY),false,false);
        appendDarkMenu(keys,MF_STRING,ID_PANEL_RESTORE,tr(STR_HOTKEY_RESTORE),false,false);
        appendDarkMenu(keys,MF_STRING,ID_PANEL_ADJUST,tr(STR_HOTKEY_ADJUST),false,false);
        appendDarkMenu(keys,MF_STRING,ID_PANEL_SHARE_KEY,shareKeyTitle(),false,false);
        trackTrayContextMenu(keys,(POINT){800,500},window); DestroyMenu(keys);
        previewApp.settings.preset=previous; return 0;
    }
    if (message == WM_PREVIEW_RECORD && activeTrayMenu) { startMenuRecording(activeTrayMenu->popups[0].window,ID_PANEL_SHARE_KEY); return 0; }
    if (message == WM_PREVIEW_LANGUAGE) { previewApp.settings.language=w ? LANGUAGE_KOREAN : LANGUAGE_ENGLISH; dashRebuildLabels(); return 0; }
    if (message == WM_CLOSE || (message == WM_TIMER && w == 999)) { PostQuitMessage(0); return 0; }
    return trayWindowProc(window,message,w,l);
}
int main(int argc,char** argv) {
    if (argc > 1) {
        HWND owner=FindWindowW(PREVIEW_CLASS,NULL); if (!owner) return 2;
        if (!strcmp(argv[1],"--page") && argc > 2) SendMessageW(owner,WM_PREVIEW_PAGE,atoi(argv[2]),0);
        if (!strcmp(argv[1],"--language") && argc > 2) SendMessageW(owner,WM_PREVIEW_LANGUAGE,!strcmp(argv[2],"ko"),0);
        if (!strcmp(argv[1],"--close")) PostMessageW(owner,WM_CLOSE,0,0);
        if (!strcmp(argv[1],"--shortcuts")) PostMessageW(owner,WM_PREVIEW_SHORTCUTS,0,0);
        if (!strcmp(argv[1],"--record-shortcut")) SendMessageW(owner,WM_PREVIEW_RECORD,0,0);
        return 0;
    }
    swprintf(previewShareRoot,256,L"Software\\SystemTransparency.Preview\\InputShare-%lu",GetCurrentProcessId());
    previewApp=new_App(); previewApp.settings.language=LANGUAGE_KOREAN;
    previewApp.settings.save=previewSave; previewApp.applyExplorerAutoAll=previewWindows;
    appContext=&previewApp;
    shellThread=shellWake=CreateEventW(NULL,FALSE,FALSE,NULL);
    WNDCLASSW wc={.lpfnWndProc=previewProc,.hInstance=GetModuleHandle(NULL),.lpszClassName=PREVIEW_CLASS};
    RegisterClassW(&wc);
    previewApp.trayWindow=CreateWindowW(wc.lpszClassName,L"",WS_OVERLAPPED,0,0,0,0,NULL,NULL,wc.hInstance,NULL);
    previewApp.inputShare=InputShare_create(previewApp.trayWindow,WM_SHARE_CHANGED);
    SetTimer(previewApp.trayWindow,999,120000,NULL);
    showDashboard(&previewApp,0); ShowWindow(dashboard.window,SW_SHOW);
    MSG message;
    while (GetMessageW(&message,NULL,0,0) > 0) {
        if (dashboard.window && IsDialogMessageW(dashboard.window,&message)) continue;
        TranslateMessage(&message); DispatchMessageW(&message);
    }
    destroyDashboard(); InputShare_destroy(previewApp.inputShare);
    RegDeleteTreeW(HKEY_CURRENT_USER,previewShareRoot);
    CloseHandle(shellWake); shellThread=shellWake=NULL;
    DestroyWindow(previewApp.trayWindow); previewApp.tracker.dispose(&previewApp.tracker); appContext=NULL;
    return 0;
}
