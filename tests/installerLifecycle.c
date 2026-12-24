/* Installer and entry-point lifetime checks; all installation APIs are mocked. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shlwapi.h>
#include "../inc/Installer.h"
#include "../inc/App.h"
#include "../inc/Updater.h"

enum { KIND_INSTALL = 1, KIND_RUNTIME, KIND_PROCESS, KIND_THREAD, KIND_CHILD, KIND_FILE };
static const char installedPath[] = "C:\\Mock\\Local\\SystemTransparency\\SystemTransparency.exe";
static const char installDirPath[] = "C:\\Mock\\Local\\SystemTransparency";
static const char sourcePath[] = "C:\\Downloads\\SystemTransparency.exe";
static const char* currentPath;
static boolean admin, installedExists, runtimeBusy, directoryExists;
static boolean failDirectory, failCopy, failRegistry, failCertificateWrite, failShortcut, failLaunch;
static int failMutexKind, failWaitKind, failCommand;
static unsigned shellCalls, copyCalls, commandCalls, messages, loads, runs, updateChecks, runtimeCreates, installCreates;
static DWORD mutexFailure;
static unsigned openCount, nextHandle, installOwners, runtimeOwners, openKeys;
static unsigned char handleKind[256], handleOwned[256];
static DWORD processExit[256];
static char lastMessage[1024], lastVerb[32], lastParameters[128], commands[8][2048];

static HANDLE newMockHandle(unsigned char kind) {
    assert(nextHandle + 1 < 256);
    unsigned id = ++nextHandle; handleKind[id] = kind; openCount++;
    return (HANDLE)(UINT_PTR)id;
}
static unsigned handleId(HANDLE handle) { unsigned id = (unsigned)(UINT_PTR)handle; assert(id && id <= nextHandle && handleKind[id]); return id; }
static DWORD WINAPI fakeModuleName(HMODULE module, LPSTR path, DWORD size) {
    (void)module;
    size_t length = strlen(currentPath);
    if (length >= size) { if (size) lstrcpynA(path, currentPath, size); SetLastError(ERROR_INSUFFICIENT_BUFFER); return size; }
    strcpy(path, currentPath); return (DWORD)length;
}
static HRESULT WINAPI fakeFolder(HWND owner, int folder, HANDLE token, DWORD flags, LPSTR path) {
    (void)owner; (void)token; (void)flags;
    strcpy(path, folder == CSIDL_STARTUP ? "C:\\Mock\\Startup" : "C:\\Mock\\Local"); return S_OK;
}
static DWORD WINAPI fakeFullPath(LPCSTR path, DWORD capacity, LPSTR out, LPSTR* file) {
    (void)file; DWORD length = (DWORD)strlen(path);
    if (length >= capacity) return length + 1;
    strcpy(out, path); return length;
}
static DWORD WINAPI fakeAttributes(LPCSTR path) {
    if (!strcmp(path, installDirPath) && directoryExists) return FILE_ATTRIBUTE_DIRECTORY;
    if (!strcmp(path, installedPath) && installedExists) return FILE_ATTRIBUTE_ARCHIVE;
    SetLastError(ERROR_FILE_NOT_FOUND); return INVALID_FILE_ATTRIBUTES;
}
static BOOL WINAPI fakeAllocateSid(PSID_IDENTIFIER_AUTHORITY authority, BYTE count, DWORD a, DWORD b, DWORD c, DWORD d,
        DWORD e, DWORD f, DWORD g, DWORD h, PSID* sid) {
    (void)authority; (void)count; (void)a; (void)b; (void)c; (void)d; (void)e; (void)f; (void)g; (void)h;
    *sid = (PSID)(UINT_PTR)1; return TRUE;
}
static BOOL WINAPI fakeMembership(HANDLE token, PSID sid, PBOOL member) { (void)token; (void)sid; *member = admin; return TRUE; }
static PVOID WINAPI fakeFreeSid(PSID sid) { (void)sid; return NULL; }
static HANDLE WINAPI fakeMutex(LPSECURITY_ATTRIBUTES security, BOOL owner, LPCSTR name) {
    (void)security;
    int kind = !strcmp(name, APP_INSTALL_MUTEX) ? KIND_INSTALL : KIND_RUNTIME;
    assert(kind == KIND_INSTALL || !strcmp(name, APP_RUNTIME_MUTEX));
    if (kind == KIND_INSTALL) installCreates++; else runtimeCreates++;
    if (failMutexKind == kind) { SetLastError(mutexFailure); return NULL; }
    HANDLE handle = newMockHandle((unsigned char)kind);
    unsigned id = handleId(handle);
    if (kind == KIND_RUNTIME && runtimeBusy) SetLastError(ERROR_ALREADY_EXISTS);
    else {
        SetLastError(ERROR_SUCCESS);
        if (owner) { handleOwned[id] = 1; if (kind == KIND_INSTALL) installOwners++; else runtimeOwners++; }
    }
    return handle;
}
static DWORD WINAPI fakeWait(HANDLE handle, DWORD timeout) {
    (void)timeout;
    unsigned id = handleId(handle); int kind = handleKind[id];
    if (kind == KIND_INSTALL || kind == KIND_RUNTIME) {
        if (failWaitKind == kind) return WAIT_TIMEOUT;
        if (kind == KIND_RUNTIME && runtimeBusy) return WAIT_TIMEOUT;
        assert(!handleOwned[id]); handleOwned[id] = 1;
        if (kind == KIND_INSTALL) installOwners++; else runtimeOwners++;
    }
    return WAIT_OBJECT_0;
}
static BOOL WINAPI fakeRelease(HANDLE handle) {
    unsigned id = handleId(handle); assert(handleOwned[id]); handleOwned[id] = 0;
    if (handleKind[id] == KIND_INSTALL) { assert(installOwners); installOwners--; }
    else { assert(handleKind[id] == KIND_RUNTIME && runtimeOwners); runtimeOwners--; }
    return TRUE;
}
static BOOL WINAPI fakeClose(HANDLE handle) {
    unsigned id = handleId(handle); assert(!handleOwned[id]); handleKind[id] = 0; assert(openCount); openCount--; return TRUE;
}
static BOOL WINAPI fakeDirectory(LPCSTR path, LPSECURITY_ATTRIBUTES security) {
    (void)security; assert(!strcmp(path, installDirPath));
    if (failDirectory) { SetLastError(ERROR_ACCESS_DENIED); return FALSE; }
    if (directoryExists) { SetLastError(ERROR_ALREADY_EXISTS); return FALSE; }
    directoryExists = true; return TRUE;
}
static BOOL WINAPI fakeCopy(LPCSTR source, LPCSTR destination, BOOL failIfExists) {
    (void)failIfExists; assert(!strcmp(source, sourcePath)); assert(!strcmp(destination, installedPath));
    assert(installOwners == 1 && runtimeOwners == 1); copyCalls++;
    if (failCopy) { SetLastError(ERROR_SHARING_VIOLATION); return FALSE; }
    installedExists = true; return TRUE;
}
static LSTATUS WINAPI fakeRegCreate(HKEY parent, LPCSTR subkey, DWORD reserved, LPSTR cls, DWORD options, REGSAM access,
        const LPSECURITY_ATTRIBUTES security, PHKEY out, LPDWORD disposition) {
    (void)parent; (void)subkey; (void)reserved; (void)cls; (void)options; (void)access; (void)security; (void)disposition;
    if (failRegistry) return ERROR_ACCESS_DENIED;
    *out = (HKEY)(UINT_PTR)1; openKeys++; return ERROR_SUCCESS;
}
static LSTATUS WINAPI fakeRegSet(HKEY key, LPCSTR name, DWORD reserved, DWORD type, const BYTE* data, DWORD size) {
    (void)key; (void)name; (void)reserved; assert(type == REG_SZ);
    assert(size == strlen(installedPath) + 1 && !strcmp((const char*)data, installedPath)); return ERROR_SUCCESS;
}
static LSTATUS WINAPI fakeRegClose(HKEY key) { (void)key; assert(openKeys); openKeys--; return ERROR_SUCCESS; }
static HRSRC WINAPI fakeFindResource(HMODULE module, LPCSTR name, LPCSTR type) { (void)module; (void)name; (void)type; return (HRSRC)(UINT_PTR)1; }
static HGLOBAL WINAPI fakeLoadResource(HMODULE module, HRSRC resource) { (void)module; (void)resource; return (HGLOBAL)(UINT_PTR)2; }
static DWORD WINAPI fakeResourceSize(HMODULE module, HRSRC resource) { (void)module; (void)resource; return 4; }
static LPVOID WINAPI fakeLockResource(HGLOBAL resource) { (void)resource; return (void*)"cert"; }
static DWORD WINAPI fakeTempPath(DWORD capacity, LPSTR path) { assert(capacity >= 14); strcpy(path, "C:\\Mock\\Temp\\"); return (DWORD)strlen(path); }
static HANDLE WINAPI fakeCreateFile(LPCSTR path, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES security,
        DWORD creation, DWORD attributes, HANDLE templateFile) {
    (void)access; (void)share; (void)security; (void)creation; (void)attributes; (void)templateFile;
    assert(strstr(path, ".cer")); return newMockHandle(KIND_FILE);
}
static BOOL WINAPI fakeWrite(HANDLE file, LPCVOID data, DWORD size, LPDWORD written, LPOVERLAPPED overlap) {
    (void)data; (void)overlap; assert(handleKind[handleId(file)] == KIND_FILE);
    if (failCertificateWrite) { *written = 0; SetLastError(ERROR_WRITE_FAULT); return FALSE; }
    *written = size; return TRUE;
}
static BOOL WINAPI fakeDelete(LPCSTR path) {
    if (strstr(path, ".cer")) return TRUE;
    assert(strstr(path, ".lnk")); SetLastError(failShortcut ? ERROR_ACCESS_DENIED : ERROR_FILE_NOT_FOUND); return FALSE;
}
static LPSTR WINAPI fakeCombine(LPSTR output, LPCSTR directory, LPCSTR file) { snprintf(output, MAX_PATH, "%s\\%s", directory, file); return output; }
static BOOL WINAPI fakeProcess(LPCSTR app, LPSTR command, LPSECURITY_ATTRIBUTES processSecurity,
        LPSECURITY_ATTRIBUTES threadSecurity, BOOL inherit, DWORD flags, LPVOID environment, LPCSTR directory,
        LPSTARTUPINFOA startup, LPPROCESS_INFORMATION process) {
    (void)app; (void)processSecurity; (void)threadSecurity; (void)environment; (void)directory;
    assert(!inherit && (flags & CREATE_NO_WINDOW) && startup->wShowWindow == SW_HIDE);
    assert(commandCalls < 8); strcpy(commands[commandCalls++], command);
    process->hProcess = newMockHandle(KIND_PROCESS); process->hThread = newMockHandle(KIND_THREAD);
    processExit[handleId(process->hProcess)] = failCommand == (int)commandCalls ? ERROR_ACCESS_DENIED : ERROR_SUCCESS;
    return TRUE;
}
static BOOL WINAPI fakeProcessExit(HANDLE process, LPDWORD code) { *code = processExit[handleId(process)]; return TRUE; }
static BOOL WINAPI fakeShell(SHELLEXECUTEINFOA* info) {
    assert(!runtimeOwners && !installOwners); // Critical handoff ordering invariant.
    assert((info->fMask & SEE_MASK_NOCLOSEPROCESS) != 0); shellCalls++;
    strcpy(lastVerb, info->lpVerb); strcpy(lastParameters, info->lpParameters ? info->lpParameters : "");
    if (failLaunch) { SetLastError(ERROR_CANCELLED); return FALSE; }
    info->hProcess = newMockHandle(KIND_CHILD); return TRUE;
}
static int WINAPI fakeMessage(HWND owner, LPCSTR message, LPCSTR title, UINT flags) {
    (void)owner; (void)title; assert(flags & MB_ICONERROR); messages++; lstrcpynA(lastMessage, message, sizeof(lastMessage)); return IDOK;
}
static void appCheckUpdates(Updater* updater) { (void)updater; assert(loads == 1 && !runs); updateChecks++; }
static Updater fakeUpdater(Installer installer) { return (Updater){.installer = installer, .checkAsync = appCheckUpdates}; }
static void appLoad(App* app) { (void)app; assert(runtimeOwners == 1 && !installOwners); loads++; }
static void appRun(App* app) { (void)app; assert(runtimeOwners == 1 && !installOwners); runs++; }
static App fakeApp(void) { App app = {0}; app.load = appLoad; app.run = appRun; return app; }

#define GetModuleFileNameA fakeModuleName
#define SHGetFolderPathA fakeFolder
#define GetFullPathNameA fakeFullPath
#define GetFileAttributesA fakeAttributes
#define AllocateAndInitializeSid fakeAllocateSid
#define CheckTokenMembership fakeMembership
#define FreeSid fakeFreeSid
#define CreateMutexA fakeMutex
#define WaitForSingleObject fakeWait
#define ReleaseMutex fakeRelease
#define CloseHandle fakeClose
#define CreateDirectoryA fakeDirectory
#define CopyFileA fakeCopy
#define RegCreateKeyExA fakeRegCreate
#define RegSetValueExA fakeRegSet
#define RegCloseKey fakeRegClose
#define FindResourceA fakeFindResource
#define LoadResource fakeLoadResource
#define SizeofResource fakeResourceSize
#define LockResource fakeLockResource
#define GetTempPathA fakeTempPath
#define CreateFileA fakeCreateFile
#define WriteFile fakeWrite
#define DeleteFileA fakeDelete
#define PathCombineA fakeCombine
#define CreateProcessA fakeProcess
#define GetExitCodeProcess fakeProcessExit
#define ShellExecuteExA fakeShell
#define MessageBoxA fakeMessage
#include "../src/Installer.c"
#define new_Updater fakeUpdater
#define new_App fakeApp
#define main installerApplicationMain
#include "../src/main.c"
#undef main

static void reset(void) {
    assert(!openCount && !openKeys && !runtimeOwners && !installOwners);
    currentPath = sourcePath; admin = true; installedExists = runtimeBusy = directoryExists = false;
    failDirectory = failCopy = failRegistry = failCertificateWrite = failShortcut = failLaunch = false;
    failMutexKind = failWaitKind = failCommand = 0;
    shellCalls = copyCalls = commandCalls = messages = loads = runs = updateChecks = runtimeCreates = installCreates = 0;
    mutexFailure = ERROR_ACCESS_DENIED;
    nextHandle = 0; memset(handleKind, 0, sizeof(handleKind)); memset(handleOwned, 0, sizeof(handleOwned));
    memset(lastMessage, 0, sizeof(lastMessage)); memset(commands, 0, sizeof(commands)); SetLastError(ERROR_SUCCESS);
}
static void assertClosed(void) { assert(!openCount && !openKeys && !runtimeOwners && !installOwners); }
static void checkFailure(boolean* flag, DWORD expected) {
    reset(); *flag = true;
    Installer installer = new_Installer(); string args[] = {"setup"};
    assert(installer.ensure(&installer, 1, args));
    assert(installer.exitCode == 1 && installer.errorCode == expected && !installer.handedOff);
    assert(messages == 1 && !shellCalls); assertClosed();
}
int main(void) {
    _set_error_mode(_OUT_TO_STDERR);
    string normalArgs[] = {"app"}, installArgs[] = {"app", "--install"};
    reset(); installedExists = true;
    assert(installerApplicationMain(1, normalArgs) == 0);
    assert(shellCalls == 1 && !strcmp(lastVerb, "open") && !runtimeCreates && !installCreates && !runs); assertClosed();
    reset(); admin = false;
    assert(installerApplicationMain(1, normalArgs) == 0);
    assert(shellCalls == 1 && !strcmp(lastVerb, "runas") && !strcmp(lastParameters, "--install"));
    assert(!runtimeCreates && !installCreates && !copyCalls && !runs); assertClosed();
    reset();
    assert(installerApplicationMain(1, normalArgs) == 0);
    assert(copyCalls == 1 && shellCalls == 1 && !runs && commandCalls == 3);
    assert(strstr(commands[0], "TrustedPublisher") && strstr(commands[1], " Root "));
    assert(strstr(commands[2], "/rl HIGHEST") && strstr(commands[2], "/f") && !strstr(commands[2], "/delete")); assertClosed();
    reset(); currentPath = installedPath; installedExists = directoryExists = true;
    assert(installerApplicationMain(2, installArgs) == 0);
    assert(!copyCalls && !shellCalls && loads == 1 && runs == 1 && commandCalls == 3); assertClosed();
    // Without this check an installed copy would never update again.
    reset(); currentPath = installedPath; installedExists = true;
    assert(installerApplicationMain(1, normalArgs) == 0);
    assert(loads == 1 && updateChecks == 1 && runs == 1 && !shellCalls && !commandCalls); assertClosed();
    reset(); currentPath = installedPath; installedExists = runtimeBusy = true;
    assert(installerApplicationMain(1, normalArgs) == 0);
    assert(!runs && !loads && !updateChecks && !messages && runtimeCreates == 1); assertClosed();
    checkFailure(&failDirectory, ERROR_ACCESS_DENIED);
    checkFailure(&failCopy, ERROR_SHARING_VIOLATION);
    assert(strstr(lastMessage, "tray menu"));
    checkFailure(&failRegistry, ERROR_ACCESS_DENIED);
    checkFailure(&failCertificateWrite, ERROR_WRITE_FAULT);
    checkFailure(&failShortcut, ERROR_ACCESS_DENIED);
    reset(); runtimeBusy = true;
    Installer installer = new_Installer();
    assert(installer.ensure(&installer, 1, normalArgs));
    assert(installer.errorCode == ERROR_SHARING_VIOLATION && !copyCalls && !shellCalls); assertClosed();
    for (int command = 1; command <= 3; command++) {
        reset(); failCommand = command; installer = new_Installer();
        assert(installer.ensure(&installer, 1, normalArgs));
        assert(installer.exitCode == 1 && installer.errorCode == ERROR_ACCESS_DENIED && commandCalls == (unsigned)command && messages == 1);
        assert(!shellCalls); assertClosed();
    }
    reset(); failLaunch = true;
    assert(installerApplicationMain(1, normalArgs) == 1 && messages == 1 && shellCalls == 1 && !runs); assertClosed();
    reset(); admin = false; failLaunch = true;
    assert(installerApplicationMain(1, normalArgs) == 1 && messages == 1 && !runtimeCreates); assertClosed();
    reset(); installedExists = failLaunch = true;
    assert(installerApplicationMain(1, normalArgs) == 1 && messages == 1 && !runtimeCreates); assertClosed();
    reset(); failWaitKind = KIND_INSTALL; installer = new_Installer();
    assert(installer.ensure(&installer, 1, normalArgs) && installer.errorCode == ERROR_TIMEOUT && !copyCalls); assertClosed();
    reset(); failMutexKind = KIND_INSTALL; installer = new_Installer();
    assert(installer.ensure(&installer, 1, normalArgs) && installer.errorCode == ERROR_ACCESS_DENIED); assertClosed();
    reset(); currentPath = installedPath; installedExists = true; failMutexKind = KIND_RUNTIME; mutexFailure = ERROR_NOT_ENOUGH_MEMORY;
    assert(installerApplicationMain(1, normalArgs) == 1 && messages == 1 && !runs); assertClosed();
    // An elevated instance is already running: not an error, like any other second start.
    reset(); currentPath = installedPath; installedExists = true; failMutexKind = KIND_RUNTIME;
    assert(installerApplicationMain(1, normalArgs) == 0 && !messages && !loads && !runs); assertClosed();
    puts("Installer handoff ordering, setup serialization, failure reporting, existing-path repair and handle cleanup passed (mocked system APIs).");
    return 0;
}
