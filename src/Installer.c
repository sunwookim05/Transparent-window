#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <stdio.h>
#include <string.h>

#include "Installer.h"

#define IDR_CERT 201

static boolean getCurrentExePath(string out, DWORD outSize) {
    DWORD len = GetModuleFileNameA(NULL, out, outSize);
    return len > 0 && len < outSize;
}

static boolean getInstallDir(string out, DWORD outSize) {
    char localAppData[MAX_PATH];

    if (SHGetFolderPathA(NULL, CSIDL_LOCAL_APPDATA, NULL, SHGFP_TYPE_CURRENT, localAppData) != S_OK)
        return false;

    int length = snprintf(out, outSize, "%s\\%s", localAppData, APP_NAME);
    if (length < 0 || (size_t)length >= outSize)
        return false;

    return true;
}

static boolean getInstalledExePath(Installer* self, string out, DWORD outSize) {
    char installDir[MAX_PATH];
    (void)self;

    if (!getInstallDir(installDir, sizeof(installDir)))
        return false;

    int length = snprintf(out, outSize, "%s\\%s", installDir, APP_EXE_NAME);
    if (length < 0 || (size_t)length >= outSize)
        return false;

    return true;
}

static boolean pathsEqual(string a, string b) {
    char fullA[MAX_PATH];
    char fullB[MAX_PATH];

    DWORD length = GetFullPathNameA(a, sizeof(fullA), fullA, NULL);
    if (!length || length >= sizeof(fullA))
        return false;

    length = GetFullPathNameA(b, sizeof(fullB), fullB, NULL);
    if (!length || length >= sizeof(fullB))
        return false;

    return lstrcmpiA(fullA, fullB) == 0;
}

static boolean fileExists(string path) {
    DWORD attr = GetFileAttributesA(path);
    return attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY);
}

static boolean isInstalledPath(Installer* self) {
    char current[MAX_PATH];
    char installed[MAX_PATH];

    if (!getCurrentExePath(current, sizeof(current)))
        return false;

    if (!self->getInstalledExePath(self, installed, sizeof(installed)))
        return false;

    return pathsEqual(current, installed);
}

static boolean isRunningAsAdmin(void) {
    BOOL isAdmin = FALSE;
    SID_IDENTIFIER_AUTHORITY ntAuthority = SECURITY_NT_AUTHORITY;
    PSID adminGroup = NULL;

    if (!AllocateAndInitializeSid(&ntAuthority, 2, SECURITY_BUILTIN_DOMAIN_RID,
            DOMAIN_ALIAS_RID_ADMINS, 0, 0, 0, 0, 0, 0, &adminGroup))
        return false;

    CheckTokenMembership(NULL, adminGroup, &isAdmin);
    FreeSid(adminGroup);

    return isAdmin ? true : false;
}

static void installationFailed(Installer* self, const char* operation, DWORD error) {
    char detail[512] = {0};
    char message[1024];
    if (!error) error = ERROR_GEN_FAILURE;
    self->exitCode = 1;
    self->errorCode = error;
    self->handedOff = false;
    FormatMessageA(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, NULL,
        error, 0, detail, sizeof(detail), NULL);
    snprintf(message, sizeof(message), "%s\n\nWindows error %lu: %s", operation, error, detail);
    MessageBoxA(NULL, message, APP_NAME " - Setup", MB_OK | MB_ICONERROR);
}

static DWORD runCommandWait(string command, boolean hidden) {
    STARTUPINFOA si = {0};
    PROCESS_INFORMATION pi = {0};
    char cmdLine[2048];
    DWORD exitCode = ERROR_GEN_FAILURE;
    if (strlen(command) >= sizeof(cmdLine)) return ERROR_BUFFER_OVERFLOW;
    strcpy(cmdLine, command);
    si.cb = sizeof(si);
    if (hidden) { si.dwFlags = STARTF_USESHOWWINDOW; si.wShowWindow = SW_HIDE; }
    if (!CreateProcessA(NULL, cmdLine, NULL, NULL, FALSE,
            hidden ? CREATE_NO_WINDOW : 0, NULL, NULL, &si, &pi))
        return GetLastError() ? GetLastError() : ERROR_GEN_FAILURE;
    if (WaitForSingleObject(pi.hProcess, INFINITE) == WAIT_OBJECT_0) {
        if (!GetExitCodeProcess(pi.hProcess, &exitCode))
            exitCode = GetLastError() ? GetLastError() : ERROR_GEN_FAILURE;
    } else exitCode = GetLastError() ? GetLastError() : ERROR_GEN_FAILURE;
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return exitCode;
}

static boolean saveInstallPath(string installedExe) {
    HKEY key;
    LONG result = RegCreateKeyExA(HKEY_CURRENT_USER, APP_REG_KEY, 0, NULL, 0,
        KEY_WRITE, NULL, &key, NULL);
    if (result != ERROR_SUCCESS) { SetLastError((DWORD)result); return false; }
    result = RegSetValueExA(key, "InstallPath", 0, REG_SZ,
        (const BYTE*)installedExe, (DWORD)strlen(installedExe) + 1);
    RegCloseKey(key);
    if (result != ERROR_SUCCESS) { SetLastError((DWORD)result); return false; }
    return true;
}

static boolean extractCertificate(string outPath, DWORD outSize) {
    HRSRC res = FindResourceA(NULL, MAKEINTRESOURCEA(IDR_CERT), RT_RCDATA);
    if (!res) return false;
    HGLOBAL loaded = LoadResource(NULL, res);
    if (!loaded) return false;
    DWORD size = SizeofResource(NULL, res);
    void* data = LockResource(loaded);
    if (!data || !size) { SetLastError(ERROR_RESOURCE_DATA_NOT_FOUND); return false; }
    char tempPath[MAX_PATH];
    DWORD pathLength = GetTempPathA(sizeof(tempPath), tempPath);
    if (!pathLength || pathLength >= sizeof(tempPath)) { SetLastError(ERROR_BUFFER_OVERFLOW); return false; }
    int length = snprintf(outPath, outSize, "%s%s.cer", tempPath, APP_NAME);
    if (length < 0 || (size_t)length >= outSize) { SetLastError(ERROR_BUFFER_OVERFLOW); return false; }
    HANDLE file = CreateFileA(outPath, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_TEMPORARY, NULL);
    if (file == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    boolean ok = WriteFile(file, data, size, &written, NULL) && written == size;
    DWORD error = ok ? ERROR_SUCCESS : GetLastError();
    CloseHandle(file);
    if (!ok) { DeleteFileA(outPath); SetLastError(error ? error : ERROR_WRITE_FAULT); }
    return ok;
}

static boolean registerCertificate(void) {
    char certPath[MAX_PATH], command[2048];
    if (!extractCertificate(certPath, sizeof(certPath))) return false;
    snprintf(command, sizeof(command), "certutil -addstore TrustedPublisher \"%s\"", certPath);
    DWORD result = runCommandWait(command, true);
    if (!result) {
        snprintf(command, sizeof(command), "certutil -addstore Root \"%s\"", certPath);
        result = runCommandWait(command, true);
    }
    DeleteFileA(certPath);
    if (result) { SetLastError(result); return false; }
    return true;
}

static boolean deleteStartupShortcut(void) {
    char startup[MAX_PATH], shortcut[MAX_PATH];
    if (SHGetFolderPathA(NULL, CSIDL_STARTUP, NULL, SHGFP_TYPE_CURRENT, startup) != S_OK) {
        SetLastError(ERROR_PATH_NOT_FOUND); return false;
    }
    if (!PathCombineA(shortcut, startup, APP_NAME ".lnk")) { SetLastError(ERROR_BUFFER_OVERFLOW); return false; }
    if (!DeleteFileA(shortcut)) {
        DWORD error = GetLastError();
        if (error != ERROR_FILE_NOT_FOUND && error != ERROR_PATH_NOT_FOUND) return false;
    }
    return true;
}

static boolean registerStartupTask(string installedExe) {
    char command[2048];
    // /f already replaces the task. Avoid deleting the working task first:
    // a failed replacement should not remove the existing startup entry.
    int length = snprintf(command, sizeof(command),
        "schtasks /create /tn \"%s\" /tr \"\\\"%s\\\"\" /sc onlogon /delay 0000:10 /rl HIGHEST /f",
        APP_TASK_NAME, installedExe);
    if (length < 0 || (size_t)length >= sizeof(command)) { SetLastError(ERROR_BUFFER_OVERFLOW); return false; }
    DWORD result = runCommandWait(command, true);
    if (result) { SetLastError(result); return false; }
    return true;
}

static boolean launchInstallerProcess(const char* verb, const char* path, const char* parameters) {
    SHELLEXECUTEINFOA info = {0};
    info.cbSize = sizeof(info);
    info.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_FLAG_NO_UI | SEE_MASK_NOASYNC;
    info.lpVerb = verb; info.lpFile = path; info.lpParameters = parameters; info.nShow = SW_SHOWNORMAL;
    if (!ShellExecuteExA(&info)) return false;
    if (info.hProcess) CloseHandle(info.hProcess);
    return true;
}

static void install(Installer* self) {
    char current[MAX_PATH], installed[MAX_PATH], installDir[MAX_PATH];
    HANDLE installMutex = NULL, runtimeGuard = NULL;
    boolean ownInstall = false, ownRuntime = false;
    const char* failure = NULL;
    DWORD error = ERROR_SUCCESS;
    self->exitCode = 0; self->errorCode = ERROR_SUCCESS; self->handedOff = false;

    if (!getCurrentExePath(current, sizeof(current))) {
        installationFailed(self, "Unable to resolve the setup executable path.", GetLastError()); return;
    }
    if (!isRunningAsAdmin()) {
        if (!launchInstallerProcess("runas", current, "--install"))
            installationFailed(self, "Unable to start administrator setup. Please approve the UAC prompt and try again.", GetLastError());
        else self->handedOff = true;
        return;
    }
    if (!getInstallDir(installDir, sizeof(installDir)) ||
        !self->getInstalledExePath(self, installed, sizeof(installed))) {
        installationFailed(self, "Unable to resolve the installation directory.", GetLastError()); return;
    }
    installMutex = CreateMutexA(NULL, FALSE, APP_INSTALL_MUTEX);
    if (!installMutex) { failure = "Unable to create the setup lock."; error = GetLastError(); goto cleanup; }
    DWORD wait = WaitForSingleObject(installMutex, 30000);
    if (wait != WAIT_OBJECT_0 && wait != WAIT_ABANDONED) {
        failure = "Another setup is still running. Wait for it to finish and try again.";
        error = wait == WAIT_TIMEOUT ? ERROR_TIMEOUT : GetLastError(); goto cleanup;
    }
    ownInstall = true;
    // Block a runtime start only while modifying installation files. This
    // guard is always released before the installed child is launched.
    runtimeGuard = CreateMutexA(NULL, FALSE, APP_RUNTIME_MUTEX);
    if (!runtimeGuard) { failure = "Unable to check the running application."; error = GetLastError(); goto cleanup; }
    wait = WaitForSingleObject(runtimeGuard, 0);
    if (wait != WAIT_OBJECT_0 && wait != WAIT_ABANDONED) {
        failure = "System Transparency is running. Exit it from the tray menu before reinstalling.";
        error = wait == WAIT_TIMEOUT ? ERROR_SHARING_VIOLATION : GetLastError(); goto cleanup;
    }
    ownRuntime = true;
    if (!CreateDirectoryA(installDir, NULL)) {
        error = GetLastError();
        DWORD attributes = GetFileAttributesA(installDir);
        if (error != ERROR_ALREADY_EXISTS || attributes == INVALID_FILE_ATTRIBUTES || !(attributes & FILE_ATTRIBUTE_DIRECTORY)) {
            failure = "Unable to create the installation directory."; goto cleanup;
        }
    }
    if (!pathsEqual(current, installed) && !CopyFileA(current, installed, FALSE)) {
        failure = "Unable to copy the executable. Exit the installed app from the tray menu and try again.";
        error = GetLastError(); goto cleanup;
    }
    if (!saveInstallPath(installed)) { failure = "Unable to save the installation path."; error = GetLastError(); goto cleanup; }
    if (!registerCertificate()) { failure = "Unable to register the bundled certificates."; error = GetLastError(); goto cleanup; }
    if (!deleteStartupShortcut()) { failure = "Unable to remove the old startup shortcut."; error = GetLastError(); goto cleanup; }
    if (!registerStartupTask(installed)) { failure = "Unable to register the startup task."; error = GetLastError(); goto cleanup; }
cleanup:
    if (ownRuntime) ReleaseMutex(runtimeGuard);
    if (runtimeGuard) CloseHandle(runtimeGuard);
    if (ownInstall) ReleaseMutex(installMutex);
    if (installMutex) CloseHandle(installMutex);
    if (failure) { installationFailed(self, failure, error); return; }
    if (!pathsEqual(current, installed)) {
        if (!launchInstallerProcess("open", installed, NULL))
            installationFailed(self, "Setup completed, but the installed app could not be started. Run it again from the installation directory.", GetLastError());
        else self->handedOff = true;
    }
}

static boolean ensure(Installer* self, int argc, string* argv) {
    char installed[MAX_PATH];
    self->exitCode = 0; self->errorCode = ERROR_SUCCESS; self->handedOff = false;
    if (argc > 1 && strcmp(argv[1], "--install") == 0) {
        self->install(self);
        return self->exitCode != 0 || self->handedOff;
    }
    if (self->isInstalledPath(self)) return false;
    if (self->getInstalledExePath(self, installed, sizeof(installed)) && fileExists(installed)) {
        if (!launchInstallerProcess("open", installed, NULL))
            installationFailed(self, "Unable to start the installed app. Re-run setup with --install to repair it.", GetLastError());
        else self->handedOff = true;
        return true;
    }
    self->install(self);
    return self->exitCode != 0 || self->handedOff;
}

Installer new_Installer(void) {
    return (Installer) {
        .exitCode = 0,
        .errorCode = ERROR_SUCCESS,
        .handedOff = false,
        .ensure = ensure,
        .isInstalledPath = isInstalledPath,
        .getInstalledExePath = getInstalledExePath,
        .install = install
    };
}
