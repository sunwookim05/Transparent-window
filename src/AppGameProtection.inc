/* UI-owned process cache; installation metadata is read on a separate worker.
 * Recognition uses local game registrations, not a hard-coded list of titles. */
#define WM_GAME_CATALOG_CHANGED (WM_APP+76)
#define GAME_PATH_CHARS 4096
#define GAME_RULE_LIMIT 4096
typedef struct { WCHAR* path; BOOL directory; } GameRule;
typedef struct GameCatalog { GameRule* rules; unsigned count,capacity; } GameCatalog;
typedef struct { DWORD pid; HANDLE process; WCHAR path[GAME_PATH_CHARS]; } GameProcessCache;
struct GameProtection {
    volatile LONG references,enabled;
    HANDLE stop,wake,thread;
    HWND owner;
    SRWLOCK lock;
    GameCatalog catalog;
    GameProcessCache processes[24];
    unsigned nextProcess;
};
typedef struct GameProtection GameProtection;

static BOOL gameStopped(GameProtection* guard) { return WaitForSingleObject(guard->stop,0) == WAIT_OBJECT_0; }
static BOOL gameSame(const WCHAR* a,const WCHAR* b) { return CompareStringOrdinal(a,-1,b,-1,TRUE) == CSTR_EQUAL; }
static BOOL gameAbsolute(const WCHAR* path) {
    return path && ((iswalpha(path[0]) && path[1] == L':' && (path[2] == L'\\' || path[2] == L'/')) ||
        (path[0] == L'\\' && path[1] == L'\\' && path[2] && path[2] != L'?' && path[2] != L'.'));
}
static BOOL gameNormalize(const WCHAR* source,WCHAR* target) {
    if (!gameAbsolute(source) || wcslen(source) >= GAME_PATH_CHARS) return FALSE;
    for (const WCHAR* p=source;*p;p++) if (*p < 32) return FALSE;
    DWORD length=GetFullPathNameW(source,GAME_PATH_CHARS,target,NULL);
    if (!length || length >= GAME_PATH_CHARS) return FALSE;
    for (DWORD i=0;i<length;i++) if (target[i] == L'/') target[i]=L'\\';
    while (length > 3 && target[length-1] == L'\\') target[--length]=0;
    // A malformed install entry must never exclude an entire drive/share.
    if (length <= 3) return FALSE;
    if (target[0] == L'\\') {
        const WCHAR* server=wcschr(target+2,L'\\');
        if (!server || !server[1] || !wcschr(server+1,L'\\')) return FALSE;
    }
    return TRUE;
}
static void gameCatalogFree(GameCatalog* catalog) {
    for (unsigned i=0;i<catalog->count;i++) free(catalog->rules[i].path);
    free(catalog->rules); memset(catalog,0,sizeof(*catalog));
}
static BOOL gameCatalogAdd(GameCatalog* catalog,const WCHAR* path,BOOL directory) {
    WCHAR normalized[GAME_PATH_CHARS]; if (!gameNormalize(path,normalized)) return FALSE;
    for (unsigned i=0;i<catalog->count;i++) if (catalog->rules[i].directory == directory && gameSame(catalog->rules[i].path,normalized)) return TRUE;
    if (catalog->count == GAME_RULE_LIMIT) return FALSE;
    if (catalog->count == catalog->capacity) {
        unsigned capacity=catalog->capacity ? min(GAME_RULE_LIMIT,catalog->capacity*2) : 64;
        GameRule* rules=realloc(catalog->rules,capacity*sizeof(*rules)); if (!rules) return FALSE;
        catalog->rules=rules; catalog->capacity=capacity;
    }
    WCHAR* copy=malloc((wcslen(normalized)+1)*sizeof(WCHAR)); if (!copy) return FALSE;
    wcscpy(copy,normalized); catalog->rules[catalog->count++]=(GameRule){copy,directory}; return TRUE;
}
static BOOL gameCatalogMatches(const GameCatalog* catalog,const WCHAR* path) {
    size_t pathLength=wcslen(path);
    for (unsigned i=0;i<catalog->count;i++) {
        const GameRule* rule=&catalog->rules[i]; size_t length=wcslen(rule->path);
        if (rule->directory) {
            if (pathLength > length && path[length] == L'\\' && CompareStringOrdinal(path,(int)length,rule->path,(int)length,TRUE) == CSTR_EQUAL) return TRUE;
        } else if (gameSame(path,rule->path)) return TRUE;
    }
    return FALSE;
}
static BOOL gameReadRegistryString(HKEY key,const WCHAR* value,WCHAR* text) {
    DWORD type=0,size=GAME_PATH_CHARS*sizeof(WCHAR); text[0]=0;
    if (RegQueryValueExW(key,value,NULL,&type,(BYTE*)text,&size) != ERROR_SUCCESS ||
        type != REG_SZ || size < sizeof(WCHAR) || size > GAME_PATH_CHARS*sizeof(WCHAR) || size%2 || text[size/2-1]) { text[0]=0; return FALSE; }
    return TRUE;
}
static void gameRegistryTree(GameProtection* guard,GameCatalog* catalog,HKEY key,const WCHAR* value,BOOL directory,int depth) {
    WCHAR path[GAME_PATH_CHARS];
    if (gameReadRegistryString(key,value,path)) gameCatalogAdd(catalog,path,directory);
    if (!depth) return;
    for (DWORD i=0;i<GAME_RULE_LIMIT && !gameStopped(guard);i++) {
        WCHAR name[256]; DWORD size=256;
        LSTATUS result=RegEnumKeyExW(key,i,name,&size,NULL,NULL,NULL,NULL);
        if (result == ERROR_NO_MORE_ITEMS) break;
        if (result != ERROR_SUCCESS) continue;
        if (gameSame(name,L"Battle.net") || gameSame(name,L"Launcher")) continue;
        HKEY child;
        if (RegOpenKeyExW(key,name,0,KEY_READ,&child) == ERROR_SUCCESS) {
            gameRegistryTree(guard,catalog,child,value,directory,depth-1); RegCloseKey(child);
        }
    }
}
static void gameRegistrySource(GameProtection* guard,GameCatalog* catalog,HKEY hive,const WCHAR* keyName,const WCHAR* value,BOOL directory,int depth,REGSAM view) {
    HKEY key;
    if (RegOpenKeyExW(hive,keyName,0,KEY_READ|view,&key) == ERROR_SUCCESS) {
        gameRegistryTree(guard,catalog,key,value,directory,depth); RegCloseKey(key);
    }
}
static WCHAR* gameReadText(const WCHAR* path) {
    HANDLE file=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
    if (file == INVALID_HANDLE_VALUE) return NULL;
    LARGE_INTEGER size; WCHAR* text=NULL;
    if (GetFileSizeEx(file,&size) && size.QuadPart > 0 && size.QuadPart <= 1024*1024) {
        DWORD length=(DWORD)size.QuadPart,read=0; char* bytes=malloc(length);
        if (bytes && ReadFile(file,bytes,length,&read,NULL) && read == length) {
            int count=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,bytes,(int)length,NULL,0);
            if (count > 0) {
                text=calloc((size_t)count+1,sizeof(WCHAR));
                if (text) MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,bytes,(int)length,text,count);
            }
        }
        free(bytes);
    }
    CloseHandle(file); return text;
}
// Bounded quoted-string reader for local VDF/JSON metadata; never executes data.
static BOOL gameQuoted(const WCHAR** cursor,WCHAR* value,unsigned capacity,BOOL json) {
    const WCHAR* p=*cursor; if (*p != L'"') return FALSE; p++; unsigned used=0;
    while (*p && *p != L'"') {
        WCHAR c=*p++;
        BOOL escaped=FALSE;
        if (c == L'\\') {
            escaped=TRUE;
            if (!*p) return FALSE;
            if (*p == L'\\' || *p == L'"' || (json && *p == L'/')) c=*p++;
            else if (json && *p == L'u') {
                p++; c=0;
                for (int i=0;i<4;i++) {
                    if (!*p) return FALSE;
                    WCHAR digit=*p++; unsigned n=digit >= L'0' && digit <= L'9' ? digit-L'0' : digit >= L'a' && digit <= L'f' ? digit-L'a'+10 : digit >= L'A' && digit <= L'F' ? digit-L'A'+10 : 16;
                    if (n > 15) return FALSE;
                    c=(WCHAR)(c*16+n);
                }
                if (!c) return FALSE;
            } else if (json) {
                WCHAR escape=*p++;
                c=escape == L'n' ? L'\n' : escape == L'r' ? L'\r' : escape == L't' ? L'\t' : escape == L'b' ? L'\b' : escape == L'f' ? L'\f' : 0;
                if (!c) return FALSE;
            }
        }
        if ((!escaped && c < 32) || used+1 >= capacity) return FALSE;
        value[used++]=c;
    }
    if (*p != L'"') return FALSE;
    value[used]=0; *cursor=p+1; return TRUE;
}
static BOOL gameFindValue(const WCHAR* text,const WCHAR* key,WCHAR* value,BOOL json) {
    const WCHAR* p=text; WCHAR token[GAME_PATH_CHARS],scalar[GAME_PATH_CHARS];
    while (*p) {
        if (p[0] == L'/' && p[1] == L'/') { while (*p && *p != L'\n') p++; continue; }
        if (*p++ != L'"') continue;
        p--;
        if (!gameQuoted(&p,token,GAME_PATH_CHARS,json)) return FALSE;
        while (iswspace(*p)) p++;
        if (json) { if (*p != L':') continue; p++; while (iswspace(*p)) p++; }
        if (*p == L'"') {
            if (!gameQuoted(&p,scalar,GAME_PATH_CHARS,json)) return FALSE;
            if (gameSame(token,key)) { wcscpy(value,scalar); return TRUE; }
        }
    }
    return FALSE;
}
static void gameSteamLibrary(GameProtection* guard,GameCatalog* catalog,const WCHAR* library) {
    WCHAR pattern[GAME_PATH_CHARS];
    if (swprintf(pattern,GAME_PATH_CHARS,L"%ls\\steamapps\\appmanifest_*.acf",library) < 0) return;
    WIN32_FIND_DATAW item; HANDLE find=FindFirstFileW(pattern,&item); if (find == INVALID_HANDLE_VALUE) return;
    unsigned scanned=0;
    do {
        WCHAR path[GAME_PATH_CHARS],folder[GAME_PATH_CHARS];
        if (item.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY) continue;
        if (swprintf(path,GAME_PATH_CHARS,L"%ls\\steamapps\\%ls",library,item.cFileName) < 0) continue;
        WCHAR* text=gameReadText(path);
        if (text && gameFindValue(text,L"installdir",folder,FALSE) && *folder && wcscmp(folder,L".") && wcscmp(folder,L"..") && !wcspbrk(folder,L"\\/:*?\"<>|")) {
            if (swprintf(path,GAME_PATH_CHARS,L"%ls\\steamapps\\common\\%ls",library,folder) >= 0) gameCatalogAdd(catalog,path,TRUE);
        }
        free(text);
    } while (++scanned < GAME_RULE_LIMIT && !gameStopped(guard) && FindNextFileW(find,&item));
    FindClose(find);
}
static void gameSteam(GameProtection* guard,GameCatalog* catalog) {
    HKEY key; WCHAR steam[GAME_PATH_CHARS]={0};
    if (RegOpenKeyExW(HKEY_CURRENT_USER,L"Software\\Valve\\Steam",0,KEY_READ,&key) == ERROR_SUCCESS) {
        gameReadRegistryString(key,L"SteamPath",steam); RegCloseKey(key);
    }
    if (!*steam && RegOpenKeyExW(HKEY_LOCAL_MACHINE,L"SOFTWARE\\Valve\\Steam",0,KEY_READ|KEY_WOW64_32KEY,&key) == ERROR_SUCCESS) {
        gameReadRegistryString(key,L"InstallPath",steam); RegCloseKey(key);
    }
    if (!gameAbsolute(steam)) return;
    gameSteamLibrary(guard,catalog,steam);
    WCHAR path[GAME_PATH_CHARS]; if (swprintf(path,GAME_PATH_CHARS,L"%ls\\steamapps\\libraryfolders.vdf",steam) < 0) return;
    WCHAR* text=gameReadText(path); if (!text) return;
    const WCHAR* p=text; WCHAR token[GAME_PATH_CHARS],library[GAME_PATH_CHARS]; unsigned count=0;
    while (*p && count < 64 && !gameStopped(guard)) {
        if (*p++ != L'"') continue;
        p--;
        if (!gameQuoted(&p,token,GAME_PATH_CHARS,FALSE)) break;
        while (iswspace(*p)) p++;
        if ((gameSame(token,L"path") || (*token && wcsspn(token,L"0123456789") == wcslen(token))) && *p == L'"' && gameQuoted(&p,library,GAME_PATH_CHARS,FALSE) && gameAbsolute(library)) {
            gameSteamLibrary(guard,catalog,library); count++;
        }
    }
    free(text);
}
static void gameEpic(GameProtection* guard,GameCatalog* catalog) {
    WCHAR data[GAME_PATH_CHARS],pattern[GAME_PATH_CHARS];
    DWORD count=GetEnvironmentVariableW(L"ProgramData",data,GAME_PATH_CHARS);
    if (!count || count >= GAME_PATH_CHARS || swprintf(pattern,GAME_PATH_CHARS,L"%ls\\Epic\\EpicGamesLauncher\\Data\\Manifests\\*.item",data) < 0) return;
    WIN32_FIND_DATAW item; HANDLE find=FindFirstFileW(pattern,&item); if (find == INVALID_HANDLE_VALUE) return;
    unsigned scanned=0;
    do {
        WCHAR path[GAME_PATH_CHARS],install[GAME_PATH_CHARS];
        if (item.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY) continue;
        if (swprintf(path,GAME_PATH_CHARS,L"%ls\\Epic\\EpicGamesLauncher\\Data\\Manifests\\%ls",data,item.cFileName) < 0) continue;
        WCHAR* text=gameReadText(path);
        if (text && gameFindValue(text,L"InstallLocation",install,TRUE)) gameCatalogAdd(catalog,install,TRUE);
        free(text);
    } while (++scanned < GAME_RULE_LIMIT && !gameStopped(guard) && FindNextFileW(find,&item));
    FindClose(find);
}
static void gameVendorInstalls(GameProtection* guard,GameCatalog* catalog,HKEY hive,REGSAM view) {
    HKEY key;
    if (RegOpenKeyExW(hive,L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall",0,KEY_READ|view,&key) != ERROR_SUCCESS) return;
    static const WCHAR* publishers[]={L"Battlestate",L"Riot Games",L"Electronic Arts",L"Nexon",L"NCSOFT",L"Pearl Abyss",L"Wargaming",L"Gaijin"};
    for (DWORD i=0;i<GAME_RULE_LIMIT && !gameStopped(guard);i++) {
        WCHAR name[256]; DWORD length=256; LSTATUS result=RegEnumKeyExW(key,i,name,&length,NULL,NULL,NULL,NULL);
        if (result == ERROR_NO_MORE_ITEMS) break;
        if (result != ERROR_SUCCESS) continue;
        HKEY app; if (RegOpenKeyExW(key,name,0,KEY_READ,&app) != ERROR_SUCCESS) continue;
        WCHAR publisher[GAME_PATH_CHARS],label[GAME_PATH_CHARS],install[GAME_PATH_CHARS];
        if (gameReadRegistryString(app,L"Publisher",publisher) && gameReadRegistryString(app,L"DisplayName",label) &&
            !StrStrIW(label,L"launcher") && !StrStrIW(label,L"client") && !StrStrIW(label,L"anti-cheat") && !StrStrIW(label,L"anticheat") && !gameSame(label,L"EA app") && !gameSame(label,L"Origin") &&
            gameReadRegistryString(app,L"InstallLocation",install)) {
            for (unsigned n=0;n<sizeof(publishers)/sizeof(*publishers);n++) if (StrStrIW(publisher,publishers[n])) { gameCatalogAdd(catalog,install,TRUE); break; }
        }
        RegCloseKey(app);
    }
    RegCloseKey(key);
}
static void gameRiot(GameProtection* guard,GameCatalog* catalog) {
    WCHAR data[GAME_PATH_CHARS],pattern[GAME_PATH_CHARS];
    DWORD size=GetEnvironmentVariableW(L"ProgramData",data,GAME_PATH_CHARS);
    if (!size || size >= GAME_PATH_CHARS || swprintf(pattern,GAME_PATH_CHARS,L"%ls\\Riot Games\\Metadata\\*",data) < 0) return;
    WIN32_FIND_DATAW item; HANDLE find=FindFirstFileW(pattern,&item); if (find == INVALID_HANDLE_VALUE) return;
    unsigned count=0;
    do {
        if (!(item.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY) || item.cFileName[0] == L'.' || StrStrIW(item.cFileName,L"client")) continue;
        WCHAR path[GAME_PATH_CHARS];
        if (swprintf(path,GAME_PATH_CHARS,L"%ls\\Riot Games\\Metadata\\%ls\\%ls.product_settings.yaml",data,item.cFileName,item.cFileName) < 0) continue;
        WCHAR* text=gameReadText(path); if (!text) continue;
        for (WCHAR* line=text;line && *line;) {
            WCHAR* next=wcschr(line,L'\n'); if (next) *next++=0;
            while (iswspace(*line)) line++;
            const WCHAR prefix[]=L"product_install_full_path:";
            if (!wcsncmp(line,prefix,(sizeof(prefix)/sizeof(*prefix))-1)) {
                WCHAR* value=line+wcslen(prefix); while (iswspace(*value)) value++;
                size_t length=wcslen(value); while (length && iswspace(value[length-1])) value[--length]=0;
                if (length >= 2 && ((value[0] == L'"' && value[length-1] == L'"') || (value[0] == L'\'' && value[length-1] == L'\''))) { value[length-1]=0; value++; }
                gameCatalogAdd(catalog,value,TRUE); break;
            }
            line=next;
        }
        free(text);
    } while (++count < GAME_RULE_LIMIT && !gameStopped(guard) && FindNextFileW(find,&item));
    FindClose(find);
}
static void gameCatalogScan(GameProtection* guard,GameCatalog* catalog) {
    gameRegistrySource(guard,catalog,HKEY_CURRENT_USER,L"System\\GameConfigStore\\Children",L"MatchedExeFullPath",FALSE,2,0);
    gameSteam(guard,catalog); gameEpic(guard,catalog); gameRiot(guard,catalog);
    for (int i=0;i<2 && !gameStopped(guard);i++) {
        REGSAM view=i ? KEY_WOW64_64KEY : KEY_WOW64_32KEY;
        gameRegistrySource(guard,catalog,HKEY_LOCAL_MACHINE,L"SOFTWARE\\GOG.com\\Games",L"path",TRUE,1,view);
        gameRegistrySource(guard,catalog,HKEY_LOCAL_MACHINE,L"SOFTWARE\\Ubisoft\\Launcher\\Installs",L"InstallDir",TRUE,1,view);
        gameRegistrySource(guard,catalog,HKEY_LOCAL_MACHINE,L"SOFTWARE\\Blizzard Entertainment",L"InstallPath",TRUE,2,view);
        gameVendorInstalls(guard,catalog,HKEY_LOCAL_MACHINE,view);
        gameVendorInstalls(guard,catalog,HKEY_CURRENT_USER,view);
    }
}
static void gameProtectionRelease(GameProtection* guard) {
    if (InterlockedDecrement(&guard->references)) return;
    gameCatalogFree(&guard->catalog);
    for (unsigned i=0;i<24;i++) if (guard->processes[i].process) CloseHandle(guard->processes[i].process);
    if (guard->thread) CloseHandle(guard->thread);
    CloseHandle(guard->stop); CloseHandle(guard->wake); free(guard);
}
#ifndef GAME_PROTECTION_BUILD_CATALOG
#define GAME_PROTECTION_BUILD_CATALOG gameCatalogScan
#endif
static DWORD WINAPI gameProtectionWorker(void* parameter) {
    GameProtection* guard=parameter;
    HKEY watched=NULL; HANDLE changed=CreateEventW(NULL,FALSE,FALSE,NULL); BOOL armed=FALSE;
    while (!gameStopped(guard)) {
        if (guard->enabled) {
            if (!watched && changed) RegOpenKeyExW(HKEY_CURRENT_USER,L"System\\GameConfigStore",0,KEY_NOTIFY,&watched);
            if (watched && !armed) {
                if (RegNotifyChangeKeyValue(watched,TRUE,REG_NOTIFY_CHANGE_NAME|REG_NOTIFY_CHANGE_LAST_SET,changed,TRUE) == ERROR_SUCCESS) armed=TRUE;
                else { RegCloseKey(watched); watched=NULL; }
            }
            GameCatalog next={0}; GAME_PROTECTION_BUILD_CATALOG(guard,&next);
            AcquireSRWLockExclusive(&guard->lock); GameCatalog previous=guard->catalog; guard->catalog=next; HWND owner=guard->owner; ReleaseSRWLockExclusive(&guard->lock);
            gameCatalogFree(&previous);
            if (owner && !gameStopped(guard)) PostMessageW(owner,WM_GAME_CATALOG_CHANGED,0,0);
        } else if (watched) { RegCloseKey(watched); watched=NULL; armed=FALSE; }
        HANDLE events[]={guard->stop,guard->wake,changed};
        DWORD wait=WaitForMultipleObjects(guard->enabled && watched ? 3 : 2,events,FALSE,guard->enabled ? 30000 : INFINITE);
        if (wait == WAIT_OBJECT_0+2) armed=FALSE;
    }
    if (watched) RegCloseKey(watched);
    if (changed) CloseHandle(changed);
    gameProtectionRelease(guard); return 0;
}
static GameProtection* gameProtectionCreate(BOOL enabled) {
    GameProtection* guard=calloc(1,sizeof(*guard)); if (!guard) return NULL;
    guard->references=1; guard->enabled=enabled;
    guard->stop=CreateEventW(NULL,TRUE,FALSE,NULL); guard->wake=CreateEventW(NULL,FALSE,FALSE,NULL);
    if (!guard->stop || !guard->wake) { if (guard->stop) CloseHandle(guard->stop); if (guard->wake) CloseHandle(guard->wake); free(guard); return NULL; }
    InterlockedIncrement(&guard->references); guard->thread=CreateThread(NULL,0,gameProtectionWorker,guard,0,NULL);
    if (!guard->thread) { InterlockedDecrement(&guard->references); gameProtectionRelease(guard); return NULL; }
    return guard;
}
static void gameProtectionSetOwner(GameProtection* guard,HWND owner) {
    if (!guard) return;
    AcquireSRWLockExclusive(&guard->lock); guard->owner=owner; ReleaseSRWLockExclusive(&guard->lock);
    if (owner) PostMessageW(owner,WM_GAME_CATALOG_CHANGED,0,0);
}
static void gameProtectionDestroy(GameProtection* guard) {
    if (!guard) return;
    gameProtectionSetOwner(guard,NULL); SetEvent(guard->stop); SetEvent(guard->wake);
    if (guard->thread) WaitForSingleObject(guard->thread,3000);
    gameProtectionRelease(guard);
}
static BOOL gameProcessPath(GameProtection* guard,HWND window,WCHAR* path) {
    DWORD pid=0; GetWindowThreadProcessId(window,&pid); if (!pid) return FALSE;
    for (unsigned i=0;i<24;i++) if (guard->processes[i].pid == pid && guard->processes[i].process && WaitForSingleObject(guard->processes[i].process,0) == WAIT_TIMEOUT) {
        wcscpy(path,guard->processes[i].path); return TRUE;
    }
    HANDLE process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION|SYNCHRONIZE,FALSE,pid); BOOL cache=process != NULL;
    if (!process) process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
    if (!process) return FALSE;
    DWORD size=GAME_PATH_CHARS; BOOL found=QueryFullProcessImageNameW(process,0,path,&size) && size < GAME_PATH_CHARS;
    if (found && cache) {
        GameProcessCache* entry=&guard->processes[guard->nextProcess++%24]; if (entry->process) CloseHandle(entry->process);
        entry->pid=pid; entry->process=process; wcscpy(entry->path,path); process=NULL;
    }
    if (process) CloseHandle(process);
    return found;
}
#ifndef GAME_PROTECTION_PROCESS_PATH
#define GAME_PROTECTION_PROCESS_PATH gameProcessPath
#endif
static BOOL gameRenderingWindow(HWND window) {
    WCHAR type[128]; if (!GetClassNameW(window,type,128)) return FALSE;
    return gameSame(type,L"GLFW30") || gameSame(type,L"LWJGL") || gameSame(type,L"UnityWndClass") || gameSame(type,L"UnrealWindow") || gameSame(type,L"SDL_app");
}
static BOOL gameRuntimeWindow(const WCHAR* path,HWND window) {
    const WCHAR* name=wcsrchr(path,L'\\'); name=name ? name+1 : path;
    if (!gameSame(name,L"java.exe") && !gameSame(name,L"javaw.exe") && !gameSame(name,L"python.exe") && !gameSame(name,L"pythonw.exe") && !gameSame(name,L"dotnet.exe") && !gameSame(name,L"node.exe") && !gameSame(name,L"ApplicationFrameHost.exe")) return TRUE;
    // A shared runtime registration must not exclude every Swing/console app.
    if (gameRenderingWindow(window)) return TRUE;
    HWND owner=GetAncestor(window,GA_ROOTOWNER); DWORD pid=0,ownerPid=0;
    GetWindowThreadProcessId(window,&pid); GetWindowThreadProcessId(owner,&ownerPid);
    return owner != window && pid && pid == ownerPid && gameRenderingWindow(owner);
}
static BOOL gameProtectionMatchesWindow(App* self,HWND window) {
    if (!self || !self->settings.protectGames || !self->gameProtection || !IsWindow(window)) return FALSE;
    WCHAR path[GAME_PATH_CHARS],normalized[GAME_PATH_CHARS];
    if (!GAME_PROTECTION_PROCESS_PATH(self->gameProtection,window,path) || !gameNormalize(path,normalized) || !gameRuntimeWindow(normalized,window)) return FALSE;
    AcquireSRWLockShared(&self->gameProtection->lock); BOOL found=gameCatalogMatches(&self->gameProtection->catalog,normalized); ReleaseSRWLockShared(&self->gameProtection->lock);
    return found;
}
typedef struct { App* app; DWORD framePid; BOOL blocked; } GameFrameCheck;
static BOOL CALLBACK gameProtectionFrameChild(HWND child,LPARAM parameter) {
    GameFrameCheck* check=(GameFrameCheck*)parameter; DWORD pid=0; GetWindowThreadProcessId(child,&pid);
    if (pid && pid != check->framePid && gameProtectionMatchesWindow(check->app,child)) { check->blocked=TRUE; return FALSE; }
    return TRUE;
}
static BOOL gameProtectionBlocks(App* self,HWND window) {
    if (gameProtectionMatchesWindow(self,window)) return TRUE;
    if (!self || !self->settings.protectGames || !self->gameProtection || !IsWindow(window)) return FALSE;
    WCHAR type[128]; if (!GetClassNameW(window,type,128)) return FALSE;
    if (!gameSame(type,L"ApplicationFrameWindow")) return FALSE;
    GameFrameCheck check={.app=self}; GetWindowThreadProcessId(window,&check.framePid);
    EnumChildWindows(window,gameProtectionFrameChild,(LPARAM)&check); return check.blocked;
}
static void restoreProtectedGameWindows(App* self) {
    for (int i=0;i<self->tracker.count;) {
        HWND window=self->tracker.windows[i].hwnd;
        if (gameProtectionBlocks(self,window) && self->tracker.restoreWindow(&self->tracker,&self->transparency,window)) continue;
        i++;
    }
}
static void syncGameProtection(App* self) {
    if (self->gameProtection && InterlockedExchange(&self->gameProtection->enabled,self->settings.protectGames != FALSE) != (self->settings.protectGames != FALSE)) SetEvent(self->gameProtection->wake);
}
static void setGameProtection(App* self,BOOL enabled) {
    self->settings.protectGames=enabled != FALSE; syncGameProtection(self);
    if (enabled) restoreProtectedGameWindows(self);
    self->settings.save(&self->settings); refreshDashboard();
}
