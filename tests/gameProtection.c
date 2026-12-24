/* Local metadata fixtures and production window/input paths on a private desktop. */
#include <windows.h>
#include <assert.h>
#include <stdio.h>
struct GameProtection;
struct GameCatalog;
static HWND gameWindow,popupWindow,normalWindow,javaGame,javaTool,javaPopup;
static unsigned saves,queries,nextHooks;
static volatile LONG fixtureScans;
static BOOL fakeProcessPath(struct GameProtection* guard,HWND window,WCHAR* path);
static void fixtureBuild(struct GameProtection* guard,struct GameCatalog* catalog);
static HWND WINAPI fakePoint(POINT point) { (void)point; return gameWindow; }
static SHORT WINAPI noKeys(int key) { (void)key; return 0; }
static LRESULT WINAPI nextHook(HHOOK hook,int code,WPARAM w,LPARAM l) { (void)hook; (void)code; (void)w; (void)l; nextHooks++; return 77; }
#define GAME_PROTECTION_PROCESS_PATH fakeProcessPath
#define GAME_PROTECTION_BUILD_CATALOG fixtureBuild
#define WindowFromPoint fakePoint
#define GetAsyncKeyState noKeys
#define CallNextHookEx nextHook
#include "../src/App.c"
static void fixtureBuild(GameProtection* guard,GameCatalog* catalog) {
    (void)guard; assert(gameCatalogAdd(catalog,L"C:\\Independent launcher\\Fixture game",TRUE)); InterlockedIncrement(&fixtureScans);
}
static BOOL fakeProcessPath(GameProtection* guard,HWND window,WCHAR* path) {
    if (window == gameWindow || window == popupWindow) { wcscpy(path,L"C:\\Games\\Unfamiliar studio\\New title\\Client.exe"); return TRUE; }
    if (window == normalWindow) { wcscpy(path,L"C:\\Applications\\Browser.exe"); return TRUE; }
    if (window == javaGame || window == javaTool || window == javaPopup) { wcscpy(path,L"C:\\SharedJava\\bin\\javaw.exe"); return TRUE; }
    return gameProcessPath(guard,window,path);
}
static void noSave(Settings* settings) { (void)settings; saves++; }
static void CALLBACK clickProtectionMenu(HWND owner,UINT message,UINT_PTR timer,DWORD time) {
    (void)message; (void)time; KillTimer(owner,timer); assert(activeTrayMenu);
    for (int stage=0;stage<2;stage++) {
        TrayMenuPopup* popup=&activeTrayMenu->popups[stage]; int selected=-1;
        for (int i=0;i<popup->count;i++) {
            MenuItemData* item=(MenuItemData*)popup->items[i].dwItemData;
            if (item && (stage ? popup->items[i].wID == ID_SETTING_GAME_PROTECTION : !wcscmp(item->text,tr(STR_SETTING)))) selected=i;
        }
        assert(selected >= 0); POINT point={popup->rows[selected].left+20,popup->rows[selected].top+16};
        ClientToScreen(popup->window,&point); ScreenToClient(activeTrayMenu->popups[0].window,&point);
        SendMessageW(activeTrayMenu->popups[0].window,WM_LBUTTONDOWN,0,MAKELPARAM(point.x,point.y));
        SendMessageW(activeTrayMenu->popups[0].window,WM_LBUTTONUP,0,MAKELPARAM(point.x,point.y));
    }
}
static BYTE countAlpha(Transparency* transparency,HWND window) { queries++; Transparency actual=new_Transparency(); return actual.getWindowAlpha(transparency,window); }
static void checkPaths(void) {
    GameCatalog catalog={0}; WCHAR path[GAME_PATH_CHARS],value[GAME_PATH_CHARS];
    assert(gameCatalogAdd(&catalog,L"C:/Games/Unfamiliar studio/New title/",TRUE));
    assert(gameCatalogAdd(&catalog,L"c:\\games\\unfamiliar studio\\new title",TRUE) && catalog.count == 1);
    assert(gameNormalize(L"C:\\Games\\Unfamiliar studio\\New title\\Bin\\..\\Game.exe",path));
    assert(gameCatalogMatches(&catalog,path));
    assert(!gameCatalogMatches(&catalog,L"C:\\Games\\Unfamiliar studio\\New title extras\\Game.exe"));
    assert(gameCatalogAdd(&catalog,L"D:\\Custom launcher\\ゲーム.exe",FALSE));
    assert(gameCatalogMatches(&catalog,L"d:\\Custom launcher\\ゲーム.exe"));
    assert(!gameCatalogMatches(&catalog,L"D:\\Custom launcher\\ゲーム.exe.config"));
    assert(!gameCatalogAdd(&catalog,L"C:\\",TRUE) && !gameCatalogAdd(&catalog,L"..\\Games",TRUE) && !gameCatalogAdd(&catalog,L"\\\\server\\share",TRUE));
    assert(gameFindValue(L"\"AppState\" { \"label\" \"installdir\" \"installdir\" \"Unknown game\" }",L"installdir",value,FALSE) && !wcscmp(value,L"Unknown game"));
    assert(gameFindValue(L"// \"installdir\" \"bad\"\n\"installdir\" \"Good\"",L"installdir",value,FALSE) && !wcscmp(value,L"Good"));
    assert(gameFindValue(L"{\"Notes\":\"line\\nline\",\"InstallLocation\":\"D:\\\\Games\\\\\\uD55C\\uAE00\"}",L"InstallLocation",value,TRUE) && !wcscmp(value,L"D:\\Games\\한글"));
    assert(!gameFindValue(L"{\"InstallLocation\":\"D:\\\\bad\\u1\"}",L"InstallLocation",value,TRUE));
    gameCatalogFree(&catalog);
}
static void checkMetadataSources(void) {
    WCHAR temporary[GAME_PATH_CHARS],library[GAME_PATH_CHARS],apps[GAME_PATH_CHARS],file[GAME_PATH_CHARS],candidate[GAME_PATH_CHARS];
    assert(GetTempPathW(GAME_PATH_CHARS,temporary));
    assert(swprintf(library,GAME_PATH_CHARS,L"%lsSystemTransparency.Games.%lu.%llu",temporary,GetCurrentProcessId(),(unsigned long long)GetTickCount64()) > 0);
    assert(CreateDirectoryW(library,NULL));
    swprintf(apps,GAME_PATH_CHARS,L"%ls\\steamapps",library); assert(CreateDirectoryW(apps,NULL));
    swprintf(file,GAME_PATH_CHARS,L"%ls\\appmanifest_100.acf",apps);
    HANDLE output=CreateFileW(file,GENERIC_WRITE,0,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL); assert(output != INVALID_HANDLE_VALUE);
    const char manifest[]="\"AppState\" {\"name\" \"Unfamiliar title\" \"installdir\" \"Independent game\"}"; DWORD written=0;
    assert(WriteFile(output,manifest,sizeof(manifest)-1,&written,NULL) && written == sizeof(manifest)-1); CloseHandle(output);
    GameProtection* guard=calloc(1,sizeof(*guard)); assert(guard); guard->stop=CreateEventW(NULL,TRUE,FALSE,NULL); assert(guard->stop);
    GameCatalog catalog={0}; gameSteamLibrary(guard,&catalog,library);
    swprintf(candidate,GAME_PATH_CHARS,L"%ls\\common\\Independent game\\ActualGame.exe",apps);
    assert(catalog.count == 1 && gameCatalogMatches(&catalog,candidate));
    WCHAR registry[256]; swprintf(registry,256,L"Software\\SystemTransparency.Tests\\Games-%lu",GetCurrentProcessId());
    HKEY key,child; assert(RegCreateKeyExW(HKEY_CURRENT_USER,registry,0,NULL,0,KEY_ALL_ACCESS,NULL,&key,NULL) == ERROR_SUCCESS);
    assert(RegCreateKeyExW(key,L"SomeWindowsGameRecord",0,NULL,0,KEY_ALL_ACCESS,NULL,&child,NULL) == ERROR_SUCCESS);
    const WCHAR executable[]=L"D:\\An independent launcher\\Registered title\\GameClient.exe";
    assert(RegSetValueExW(child,L"MatchedExeFullPath",0,REG_SZ,(BYTE*)executable,sizeof(executable)) == ERROR_SUCCESS); RegCloseKey(child);
    gameRegistryTree(guard,&catalog,key,L"MatchedExeFullPath",FALSE,2);
    assert(catalog.count == 2 && gameCatalogMatches(&catalog,executable));
    assert(!gameCatalogMatches(&catalog,L"D:\\An independent launcher\\Registered title\\GameClient.exe.backup"));
    RegCloseKey(key); assert(RegDeleteTreeW(HKEY_CURRENT_USER,registry) == ERROR_SUCCESS);
    gameCatalogFree(&catalog); CloseHandle(guard->stop); free(guard);
    assert(DeleteFileW(file) && RemoveDirectoryW(apps) && RemoveDirectoryW(library));
}
static HWND makeWindow(const WCHAR* type,DWORD style) {
    WNDCLASSW wc={.lpfnWndProc=DefWindowProcW,.hInstance=GetModuleHandleW(NULL),.lpszClassName=type};
    RegisterClassW(&wc);
    HWND window=CreateWindowW(type,L"Application",style,0,0,600,400,NULL,NULL,wc.hInstance,NULL); assert(window); return window;
}
static DWORD WINAPI windowChecks(void* parameter) {
    assert(SetThreadDesktop((HDESK)parameter));
    App app=new_App(); app.settings.save=noSave; appContext=&app;
    GameProtection guard={0}; guard.stop=CreateEventW(NULL,TRUE,FALSE,NULL); guard.wake=CreateEventW(NULL,FALSE,FALSE,NULL); app.gameProtection=&guard;
    gameWindow=makeWindow(L"CabinetWClass",WS_OVERLAPPED); popupWindow=makeWindow(L"ProtectedGamePopup",WS_POPUP);
    normalWindow=makeWindow(L"OrdinaryApplication",WS_POPUP); javaGame=makeWindow(L"GLFW30",WS_OVERLAPPED); javaTool=makeWindow(L"SunAwtFrame",WS_OVERLAPPED);
    assert(gameCatalogAdd(&guard.catalog,L"C:\\Games\\Unfamiliar studio\\New title",TRUE));
    assert(gameCatalogAdd(&guard.catalog,L"C:\\SharedJava\\bin\\javaw.exe",FALSE));
    assert(gameProtectionBlocks(&app,gameWindow) && gameProtectionBlocks(&app,popupWindow));
    assert(gameProtectionBlocks(&app,javaGame) && !gameProtectionBlocks(&app,javaTool));
    javaPopup=makeWindow(L"JavaRuntimePopup",WS_POPUP);
    assert(!gameProtectionBlocks(&app,javaPopup));
    SetWindowLongPtrW(javaPopup,GWLP_HWNDPARENT,(LONG_PTR)javaGame);
    assert(gameProtectionBlocks(&app,javaPopup));
    SetWindowLongPtrW(javaPopup,GWLP_HWNDPARENT,(LONG_PTR)javaTool);
    assert(!gameProtectionBlocks(&app,javaPopup));
    DestroyWindow(javaPopup); javaPopup=NULL;
    assert(!applyTrackedAlpha(&app,gameWindow,80) && !app.tracker.count && !(GetWindowLongW(gameWindow,GWL_EXSTYLE)&WS_EX_LAYERED));
    enumExplorerWindows(gameWindow,(LPARAM)&app); applyExplorerAutoWindow(gameWindow,(LPARAM)&app); applyPopupTransparency(&app,popupWindow);
    assert(!app.tracker.count && !(GetWindowLongW(popupWindow,GWL_EXSTYLE)&WS_EX_LAYERED));
    app.transparency.getWindowAlpha=countAlpha;
    MSLLHOOKSTRUCT mouse={.mouseData=MAKELONG(0,WHEEL_DELTA)};
    app.ctrlDown=app.winDown=TRUE;
    assert(mouseHook(HC_ACTION,WM_MOUSEWHEEL,(LPARAM)&mouse) == 77 && !queries && nextHooks == 1);
    app.winDown=FALSE; assert(mouseHook(HC_ACTION,WM_MBUTTONDOWN,(LPARAM)&mouse) == 77 && !app.tracker.count);
    // Fullscreen alone never makes an ordinary application a game.
    RECT monitor; SystemParametersInfoW(SPI_GETWORKAREA,0,&monitor,0);
    SetWindowPos(normalWindow,NULL,monitor.left,monitor.top,monitor.right-monitor.left,monitor.bottom-monitor.top,SWP_NOACTIVATE|SWP_NOZORDER);
    assert(!gameProtectionBlocks(&app,normalWindow) && applyTrackedAlpha(&app,normalWindow,150));
    assert(app.tracker.isTracked(&app.tracker,normalWindow));
    setGameProtection(&app,FALSE); assert(!app.settings.protectGames && saves == 1);
    assert(applyTrackedAlpha(&app,gameWindow,80));
    setGameProtection(&app,TRUE); assert(saves == 2 && !(GetWindowLongW(gameWindow,GWL_EXSTYLE)&WS_EX_LAYERED));
    // Preserve a game's pre-existing alpha/color key, rather than forcing 255.
    SetWindowLongW(gameWindow,GWL_EXSTYLE,GetWindowLongW(gameWindow,GWL_EXSTYLE)|WS_EX_LAYERED);
    assert(SetLayeredWindowAttributes(gameWindow,RGB(3,4,5),201,LWA_ALPHA|LWA_COLORKEY));
    app.settings.protectGames=FALSE; assert(applyTrackedAlpha(&app,gameWindow,100)); app.settings.protectGames=TRUE;
    restoreProtectedGameWindows(&app);
    BYTE alpha; DWORD flags; COLORREF key;
    assert(GetLayeredWindowAttributes(gameWindow,&key,&alpha,&flags) && alpha == 201 && flags == (LWA_ALPHA|LWA_COLORKEY) && key == RGB(3,4,5));
    // The production right-click command shares and persists the same switch.
    WNDCLASSW ownerClass={.lpfnWndProc=trayWindowProc,.hInstance=GetModuleHandleW(NULL),.lpszClassName=L"GameProtection.Owner"}; assert(RegisterClassW(&ownerClass));
    app.trayWindow=CreateWindowW(ownerClass.lpszClassName,L"",0,0,0,0,0,HWND_MESSAGE,NULL,ownerClass.hInstance,NULL); assert(app.trayWindow);
    assert(SetTimer(app.trayWindow,900,20,clickProtectionMenu)); trayMenuPoint=(POINT){400,300}; trayMenuPending=TRUE;
    SendMessageW(app.trayWindow,WM_OPEN_TRAY_MENU,0,0); assert(!app.settings.protectGames && !activeTrayMenu);
    DestroyWindow(app.trayWindow);
    app.tracker.restoreAll(&app.tracker,&app.transparency);
    DestroyWindow(gameWindow); DestroyWindow(popupWindow); DestroyWindow(normalWindow); DestroyWindow(javaGame); DestroyWindow(javaTool);
    gameCatalogFree(&guard.catalog); CloseHandle(guard.stop); CloseHandle(guard.wake); appContext=NULL; return 0;
}
int main(int argc,char** argv) {
    _set_error_mode(_OUT_TO_STDERR);
    if (argc > 1 && !strcmp(argv[1],"--scan-installed")) {
        GameProtection guard={0}; guard.stop=CreateEventW(NULL,TRUE,FALSE,NULL); GameCatalog catalog={0}; gameCatalogScan(&guard,&catalog);
        printf("Read-only local catalog: %u game path rules; no windows, hooks, input or settings changed.\n",catalog.count);
        gameCatalogFree(&catalog); CloseHandle(guard.stop); return 0;
    }
    checkPaths(); checkMetadataSources();
    WCHAR name[80]; swprintf(name,80,L"SystemTransparency.GameProtection.Tests.%lu",GetCurrentProcessId());
    HDESK desktop=CreateDesktopW(name,NULL,NULL,0,GENERIC_ALL,NULL); assert(desktop);
    HANDLE thread=CreateThread(NULL,0,windowChecks,desktop,0,NULL); assert(thread);
    assert(WaitForSingleObject(thread,20000) == WAIT_OBJECT_0); DWORD code=1; GetExitCodeThread(thread,&code); assert(!code);
    CloseHandle(thread); CloseDesktop(desktop);
    GameProtection* guard=gameProtectionCreate(FALSE); assert(guard);
    Sleep(10); assert(!fixtureScans);
    InterlockedExchange(&guard->enabled,TRUE); SetEvent(guard->wake);
    ULONGLONG until=GetTickCount64()+5000; BOOL ready=FALSE;
    do {
        AcquireSRWLockShared(&guard->lock); ready=gameCatalogMatches(&guard->catalog,L"C:\\Independent launcher\\Fixture game\\Play.exe"); ReleaseSRWLockShared(&guard->lock);
        if (!ready) Sleep(5);
    } while (!ready && GetTickCount64() < until);
    assert(ready && fixtureScans);
    InterlockedExchange(&guard->enabled,FALSE); SetEvent(guard->wake); LONG scans=fixtureScans;
    Sleep(20); assert(fixtureScans == scans);
    gameProtectionDestroy(guard);
    puts("Game protection: metadata/path parsing, arbitrary game installs, shared Java discrimination, fullscreen ordinary app, auto/popup/manual blocking, hotkey pass-through, original style/color-key restoration and worker shutdown passed.");
    return 0;
}
