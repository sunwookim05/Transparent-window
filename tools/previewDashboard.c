/* Open the production dashboard for screenshots without running the installer,
 * updater or input hooks. Transparency edits are kept in memory. */
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <windows.h>
static WCHAR previewShareRoot[256];
#define SHARE_SETTINGS_KEY previewShareRoot
#define SHARE_NO_FIREWALL
#define SHARE_NO_CLIPBOARD
#define SHARE_NO_AUDIO
#include "../src/InputShare.c"
#include "../src/App.c"
#define PREVIEW_CLASS L"SystemTransparency.Dashboard.Preview.Owner"
#define WM_PREVIEW_PAGE (WM_APP+110)
#define WM_PREVIEW_LANGUAGE (WM_APP+111)
#define WM_PREVIEW_SHORTCUTS (WM_APP+112)
#define WM_PREVIEW_RECORD (WM_APP+113)
#define WM_PREVIEW_EXAMPLE (WM_APP+114)
#define WM_PREVIEW_LAYOUT (WM_APP+115)
#define WM_PREVIEW_ALPHA (WM_APP+116)
#define WM_PREVIEW_GAMES (WM_APP+117)
#define WM_PREVIEW_CLIPBOARD (WM_APP+118)
#define WM_PREVIEW_CLIPBOARD_PROFILE (WM_APP+119)
#define WM_PREVIEW_AUDIO_PROFILE (WM_APP+120)
#define WM_PREVIEW_AUDIO_MENU (WM_APP+121)
#define WM_PREVIEW_MEDIA (WM_APP+122)
static App previewApp;
static HWND previewBackdrop;
static MediaShare previewMedia;
static void* previewMediaContext;
static LRESULT CALLBACK backdropProc(HWND window,UINT message,WPARAM w,LPARAM l) {
    if (message == WM_PAINT) {
        PAINTSTRUCT paint; HDC dc=BeginPaint(window,&paint); RECT bounds; GetClientRect(window,&bounds);
        fillUiRect(dc,&bounds,RGB(45,45,49));
        for (int x=0;x<bounds.right;x+=32) { RECT line={x,0,x+1,bounds.bottom}; fillUiRect(dc,&line,RGB(61,61,65)); }
        for (int y=0;y<bounds.bottom;y+=32) { RECT line={0,y,bounds.right,y+1}; fillUiRect(dc,&line,RGB(61,61,65)); }
        EndPaint(window,&paint); return 0;
    }
    if (message == WM_ERASEBKGND) return 1;
    return DefWindowProcW(window,message,w,l);
}
static void previewSave(Settings* settings) { (void)settings; }
static void previewWindows(App* app) { (void)app; }
static LRESULT CALLBACK previewProc(HWND window,UINT message,WPARAM w,LPARAM l) {
    if(message==WM_APP+123){InputShare_setMediaSharing(previewApp.inputShare,1,w!=0);refreshDashboard();return 0;}
    if(message==WM_PREVIEW_MEDIA) {
        if(previewMediaContext){mediaNativeBackend.close(previewMediaContext);previewMediaContext=NULL;}
        if(!w){RECT frame;GetWindowRect(dashboard.window,&frame);SetWindowPos(previewBackdrop,HWND_TOPMOST,frame.left-24,frame.top-24,frame.right-frame.left+48,frame.bottom-frame.top+48,SWP_NOACTIVATE|SWP_SHOWWINDOW);return 0;}
        previewMedia.root=previewApp.inputShare;
        HRESULT result=mediaNativeBackend.open(&previewMedia,&previewMediaContext);
        MediaData* data=calloc(1,sizeof(*data));if(!data)return E_OUTOFMEMORY;
        data->wire.version=data->wire.nonce=1;data->wire.status=4;data->wire.buttons=0xc3;
        data->wire.position=42LL*10000000;data->wire.duration=210LL*10000000;
        lstrcpynW(data->wire.title,dashText(L"서브 PC 미디어 예시",L"Remote media preview"),512);
        wcscpy(data->wire.artist,L"System Transparency");wcscpy(data->wire.album,L"Preview only");
        BITMAPFILEHEADER file={.bfType=0x4d42,.bfOffBits=sizeof(BITMAPFILEHEADER)+sizeof(BITMAPINFOHEADER)};
        BITMAPINFOHEADER image={.biSize=sizeof(image),.biWidth=64,.biHeight=64,.biPlanes=1,.biBitCount=32,.biSizeImage=64*64*4};
        file.bfSize=file.bfOffBits+image.biSizeImage;memcpy(data->cover,&file,sizeof(file));memcpy(data->cover+sizeof(file),&image,sizeof(image));
        for(int y=0;y<64;y++)for(int x=0;x<64;x++){
            DWORD color=((x/16+y/16)%2)?0xff397db6u:0xff234b70u;memcpy(data->cover+file.bfOffBits+(y*64+x)*4,&color,4);
        }
        data->length=file.bfSize;data->wire.art=mediaImageHash(data->cover,data->length);
        if(SUCCEEDED(result))result=mediaNativeBackend.publish(previewMediaContext,1,L"DESKTOP-STUDIO",data);
        free(data);
        ShowWindow(dashboard.window,SW_HIDE);
        RECT work;SystemParametersInfoW(SPI_GETWORKAREA,0,&work,0);
        SetWindowPos(previewBackdrop,HWND_NOTOPMOST,work.right-500,work.bottom-900,500,900,SWP_NOACTIVATE|SWP_SHOWWINDOW);
        return result;
    }
    if (message == WM_PREVIEW_AUDIO_PROFILE) {
        if (activeTrayMenu) finishTrayMenu(0);
        InputShare_setMainComputer(previewApp.inputShare,w == 2 ? 1 : 0);
        InputShare_setAudioSharing(previewApp.inputShare,1,TRUE);
        InputShare_setAudioSharing(previewApp.inputShare,2,TRUE);
        InputShare_setAudioSharing(previewApp.inputShare,3,FALSE);
        InputShare_setAudioVolume(previewApp.inputShare,1,w == 3 ? 0 : 75);
        InputShare_selectComputer(previewApp.inputShare,1);
        showDashboard(&previewApp,1); refreshDashboard(); return 0;
    }
    if (message == WM_PREVIEW_AUDIO_MENU) {
        RECT frame; GetWindowRect(dashboard.window,&frame); ShowWindow(dashboard.window,SW_HIDE);
        InputShareSnapshot snapshot; InputShare_snapshot(previewApp.inputShare,&snapshot);
        HMENU options=CreatePopupMenu(); resetMenuItems();
        if (!w) {
            appendDarkMenu(options,MF_STRING,ID_AUDIO_MAIN_BASE,dashText(L"선택 안 함",L"None"),!*snapshot.mainComputer,false);
            WCHAR local[INPUT_SHARE_NAME+32]; swprintf(local,INPUT_SHARE_NAME+32,L"%ls (%ls)",snapshot.localName,dashText(L"이 PC",L"this PC"));
            appendDarkMenu(options,MF_STRING,ID_AUDIO_MAIN_BASE+1,local,snapshot.isMainComputer,false);
            for (int i=1;i<4;i++) appendDarkMenu(options,MF_STRING,ID_AUDIO_MAIN_BASE+i+1,snapshot.computers[i].name,
                dashSameComputer(snapshot.mainComputer,snapshot.computers[i].name),false);
        } else {
            int device=1; InputShareComputer* pc=&snapshot.computers[device];
            appendDarkMenu(options,MF_STRING|MF_DISABLED,0,pc->name,false,false);
            appendDarkMenu(options,MF_STRING,ID_AUDIO_BASE+device*16,dashAudioSharing(),pc->audioSharing,false);
            appendDarkMenu(options,MF_STRING,ID_AUDIO_BASE+device*16+6,dashMediaSharing(),pc->mediaSharing,false);
            const WCHAR* names[]={dashText(L"음소거",L"Mute"),L"25%",L"50%",L"75%",L"100%"}; const int values[]={0,25,50,75,100};
            for (int i=0;i<5;i++) appendDarkMenu(options,MF_STRING,ID_AUDIO_BASE+device*16+i+1,names[i],pc->audioVolume==values[i],false);
        }
        trackTrayContextMenu(options,(POINT){frame.left+130,frame.top+190},window); DestroyMenu(options);
        ShowWindow(dashboard.window,SW_SHOW); return 0;
    }
    if (message == WM_PREVIEW_CLIPBOARD_PROFILE) {
        if (activeTrayMenu) finishTrayMenu(0);
        InputShare_setClipboardSharing(previewApp.inputShare,2,TRUE,w != 2);
        InputShare_selectComputer(previewApp.inputShare,w == 2 ? 2 : 1);
        showDashboard(&previewApp,1); refreshDashboard(); return 0;
    }
    if (message == WM_PREVIEW_CLIPBOARD) {
        RECT frame; GetWindowRect(dashboard.window,&frame); ShowWindow(dashboard.window,SW_HIDE);
        InputShareSnapshot snapshot;InputShare_snapshot(previewApp.inputShare,&snapshot);int device=snapshot.selectedComputer;
        InputShareComputer* pc=&snapshot.computers[device];HMENU options=CreatePopupMenu();resetMenuItems();
        appendDarkMenu(options,MF_STRING|MF_DISABLED,0,pc->name,false,false);
        appendDarkMenu(options,MF_STRING,ID_CLIPBOARD_BASE+device*8,dashTextSharing(),pc->textSharing,false);
        appendDarkMenu(options,MF_STRING,ID_CLIPBOARD_BASE+device*8+1,dashFileSharing(),pc->fileSharing,false);
        appendDarkMenu(options,MF_STRING|MF_DISABLED,ID_CLIPBOARD_BASE+device*8+2,dashText(L"전송 취소",L"Cancel transfer"),false,false);
        trackTrayContextMenu(options,(POINT){frame.left+130,frame.top+190},window);DestroyMenu(options);ShowWindow(dashboard.window,SW_SHOW);return 0;
    }
    if (message == WM_PREVIEW_LAYOUT) {
        InputShare_setComputer(previewApp.inputShare,1,L"DESKTOP-STUDIO");
        InputShare_setComputer(previewApp.inputShare,2,L"LAPTOP-WORK");
        InputShare_setComputer(previewApp.inputShare,3,L"DESKTOP-HOME");
        InputShare_setLayout(previewApp.inputShare,w ? SHARE_LAYOUT_GRID : SHARE_LAYOUT_ROW);
        InputShare_setSensitivity(previewApp.inputShare,125);
        refreshDashboard(); return 0;
    }
    if (message == WM_PREVIEW_EXAMPLE) {
        if (w) {
            const BYTE alphas[]={0,80,150,200,255,128};
            for (int i=0;i<SHELL_AREA_COUNT;i++) { *shellAreaSetting(&previewApp,(ShellArea)i)=TRUE; *shellAreaAlpha(&previewApp,(ShellArea)i)=alphas[i]; }
        } else {
            LanguageMode language=previewApp.settings.language; previewApp.settings.reset(&previewApp.settings); previewApp.settings.language=language;
        }
        refreshDashboard(); return 0;
    }
    if (message == WM_PREVIEW_PAGE) { if (activeTrayMenu) finishTrayMenu(0); showDashboard(&previewApp,(int)w); ShowWindow(dashboard.window,SW_SHOW); return 0; }
    if (message == WM_PREVIEW_GAMES) {
        RECT frame; GetWindowRect(dashboard.window,&frame); ShowWindow(dashboard.window,SW_HIDE);
        HMENU options=CreatePopupMenu(); resetMenuItems();
        appendDarkMenu(options,MF_STRING,ID_SETTING_EXPLORER,tr(STR_EXPLORER_AUTO),previewApp.settings.explorerAuto,false);
        appendDarkMenu(options,MF_STRING,ID_SETTING_POPUPS,tr(STR_POPUP_TRANSPARENCY),previewApp.settings.popupTransparency,false);
        appendDarkMenu(options,MF_STRING,ID_SETTING_GAME_PROTECTION,tr(STR_GAME_PROTECTION),previewApp.settings.protectGames,false);
        trackTrayContextMenu(options,(POINT){frame.left+130,frame.top+190},window); DestroyMenu(options);
        ShowWindow(dashboard.window,SW_SHOW); return 0;
    }
    if (message == WM_PREVIEW_ALPHA) {
        RECT frame; GetWindowRect(dashboard.window,&frame); ShowWindow(dashboard.window,SW_HIDE);
        HMENU alpha=CreatePopupMenu(); resetMenuItems();
        appendDarkMenu(alpha,MF_STRING,ID_PANEL_ALPHA,tr(STR_CUSTOM_ALPHA),false,false);
        trackTrayContextMenu(alpha,(POINT){frame.left+200,frame.top+140},window); DestroyMenu(alpha);
        ShowWindow(dashboard.window,SW_SHOW); return 0;
    }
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
        if (!strcmp(argv[1],"--example") && argc > 2) SendMessageW(owner,WM_PREVIEW_EXAMPLE,atoi(argv[2]),0);
        if (!strcmp(argv[1],"--layout") && argc > 2) SendMessageW(owner,WM_PREVIEW_LAYOUT,!strcmp(argv[2],"grid"),0);
        if (!strcmp(argv[1],"--window-alpha")) PostMessageW(owner,WM_PREVIEW_ALPHA,0,0);
        if (!strcmp(argv[1],"--games-menu")) PostMessageW(owner,WM_PREVIEW_GAMES,0,0);
        if (!strcmp(argv[1],"--clipboard-menu")) PostMessageW(owner,WM_PREVIEW_CLIPBOARD,0,0);
        if (!strcmp(argv[1],"--clipboard-profile") && argc > 2) SendMessageW(owner,WM_PREVIEW_CLIPBOARD_PROFILE,atoi(argv[2]),0);
        if (!strcmp(argv[1],"--audio-profile") && argc > 2) SendMessageW(owner,WM_PREVIEW_AUDIO_PROFILE,atoi(argv[2]),0);
        if (!strcmp(argv[1],"--audio-menu") && argc > 2) PostMessageW(owner,WM_PREVIEW_AUDIO_MENU,atoi(argv[2]),0);
        if (!strcmp(argv[1],"--media") && argc>2)return FAILED((HRESULT)SendMessageW(owner,WM_PREVIEW_MEDIA,atoi(argv[2]),0))?3:0;
        if (!strcmp(argv[1],"--media-enabled") && argc>2)SendMessageW(owner,WM_APP+123,atoi(argv[2]),0);
        return 0;
    }
    swprintf(previewShareRoot,256,L"Software\\SystemTransparency.Preview\\InputShare-%lu",GetCurrentProcessId());
    SetCurrentProcessExplicitAppUserModelID(L"SystemTransparency.Preview");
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
    WNDCLASSW backdrop={.lpfnWndProc=backdropProc,.hInstance=GetModuleHandle(NULL),.lpszClassName=L"SystemTransparency.Preview.Backdrop"}; RegisterClassW(&backdrop);
    RECT frame; GetWindowRect(dashboard.window,&frame);
    previewBackdrop=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE|WS_EX_TOPMOST,backdrop.lpszClassName,L"",WS_POPUP,
        frame.left-24,frame.top-24,frame.right-frame.left+48,frame.bottom-frame.top+48,NULL,NULL,backdrop.hInstance,NULL);
    ShowWindow(previewBackdrop,SW_SHOWNOACTIVATE);
    SetWindowPos(dashboard.window,HWND_TOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_SHOWWINDOW|SWP_NOACTIVATE);
    MSG message;
    while (GetMessageW(&message,NULL,0,0) > 0) {
        if (dashboard.window && IsDialogMessageW(dashboard.window,&message)) continue;
        TranslateMessage(&message); DispatchMessageW(&message);
    }
    if(previewMediaContext)mediaNativeBackend.close(previewMediaContext);
    destroyDashboard(); InputShare_destroy(previewApp.inputShare);
    DestroyWindow(previewBackdrop);
    RegDeleteTreeW(HKEY_CURRENT_USER,previewShareRoot);
    CloseHandle(shellWake); shellThread=shellWake=NULL;
    DestroyWindow(previewApp.trayWindow); previewApp.tracker.dispose(&previewApp.tracker); appContext=NULL;
    return 0;
}
