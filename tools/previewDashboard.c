/* Open the production dashboard for screenshots without running the installer,
 * updater or input hooks. Transparency edits are kept in memory. */
#include "../src/App.c"
#define PREVIEW_CLASS L"SystemTransparency.Dashboard.Preview.Owner"
#define WM_PREVIEW_PAGE (WM_APP+110)
#define WM_PREVIEW_LANGUAGE (WM_APP+111)
static App previewApp;
static void previewSave(Settings* settings) { (void)settings; }
static void previewWindows(App* app) { (void)app; }
static LRESULT CALLBACK previewProc(HWND window,UINT message,WPARAM w,LPARAM l) {
    if (message == WM_PREVIEW_PAGE) { showDashboard(&previewApp,(int)w); ShowWindow(dashboard.window,SW_SHOW); return 0; }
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
        return 0;
    }
    DWORD enabled=0,size=sizeof(enabled);
    if (RegGetValueW(HKEY_CURRENT_USER,L"Software\\SystemTransparency\\InputShare",L"Enabled",RRF_RT_REG_DWORD,NULL,&enabled,&size) == ERROR_SUCCESS && enabled)
        return 3; /* Avoid changing an already enabled sharing session. */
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
    CloseHandle(shellWake); shellThread=shellWake=NULL;
    DestroyWindow(previewApp.trayWindow); previewApp.tracker.dispose(&previewApp.tracker); appContext=NULL;
    return 0;
}
