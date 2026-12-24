/* Private App implementation; included only by App.c in dependency order. */
static DWORD runCommand(string command) {
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    char cmdLine[2048];
    DWORD exitCode = 1;

    ZeroMemory(&si, sizeof(si));
    ZeroMemory(&pi, sizeof(pi));
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;

    lstrcpynA(cmdLine, command, sizeof(cmdLine));

    if (!CreateProcessA(null, cmdLine, null, null, false, CREATE_NO_WINDOW, null, null, &si, &pi))
        return 1;

    WaitForSingleObject(pi.hProcess, INFINITE);
    GetExitCodeProcess(pi.hProcess, &exitCode);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);

    return exitCode;
}

static boolean getInstalledExePath(string out, DWORD outSize) {
    Installer installer = new_Installer();
    return installer.getInstalledExePath(&installer, out, outSize);
}

static void registerStartupTask(void) {
    char installed[MAX_PATH];
    char command[2048];

    if (!getInstalledExePath(installed, sizeof(installed)))
        return;

    snprintf(command, sizeof(command), "schtasks /delete /tn \"%s\" /f", APP_TASK_NAME);
    runCommand(command);

    snprintf(command, sizeof(command),
        "schtasks /create /tn \"%s\" /tr \"\\\"%s\\\"\" /sc onlogon /delay 0000:10 /rl HIGHEST /f",
        APP_TASK_NAME, installed);
    runCommand(command);
}

static void unregisterStartupTask(void) {
    char command[256];
    snprintf(command, sizeof(command), "schtasks /delete /tn \"%s\" /f", APP_TASK_NAME);
    runCommand(command);
}

static void openInstallFolder(void) {
    char installed[MAX_PATH];
    char folder[MAX_PATH];

    if (!getInstalledExePath(installed, sizeof(installed)))
        return;

    lstrcpynA(folder, installed, sizeof(folder));
    char* slash = strrchr(folder, '\\');
    if (slash)
        *slash = '\0';

    ShellExecuteA(null, "open", folder, null, null, SW_SHOWNORMAL);
}

static boolean getLogPath(string out, DWORD outSize) {
    char tempPath[MAX_PATH];

    if (!GetTempPathA(sizeof(tempPath), tempPath))
        return false;

    return (size_t)snprintf(out, outSize, "%s%sUpdate.log", tempPath, APP_NAME) < outSize;
}

static void openLog(void) {
    char path[MAX_PATH];

    if (!getLogPath(path, sizeof(path)))
        return;

    ShellExecuteA(null, "open", path, null, null, SW_SHOWNORMAL);
}

static boolean getCurrentExePath(string out, DWORD outSize) {
    DWORD len = GetModuleFileNameA(null, out, outSize);
    return len > 0 && len < outSize;
}

static void deleteCertificate(void) {
    runCommand("certutil -delstore TrustedPublisher \"sunwookim05\"");
    runCommand("certutil -delstore Root \"sunwookim05\"");
}

static void deleteSettings(void) {
    RegDeleteTreeA(HKEY_CURRENT_USER, APP_REG_KEY);
}

static boolean createUninstallBatch(string currentExe, string installedExe) {
    char tempPath[MAX_PATH];
    char batchPath[MAX_PATH];
    FILE* file;
    DWORD pid = GetCurrentProcessId();
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    char cmdLine[MAX_PATH + 16];

    if (!GetTempPathA(sizeof(tempPath), tempPath))
        return false;

    if ((size_t)snprintf(batchPath, sizeof(batchPath), "%s%sUninstall.bat", tempPath, APP_NAME) >= sizeof(batchPath))
        return false;

    file = fopen(batchPath, "w");
    if (!file)
        return false;

    fprintf(file, "@echo off\n");
    fprintf(file, "set \"PID=%lu\"\n", (unsigned long)pid);
    fprintf(file, "set \"CURRENT=%s\"\n", currentExe);
    fprintf(file, "set \"INSTALLED=%s\"\n", installedExe);
    fprintf(file, ":wait\n");
    fprintf(file, "tasklist /FI \"PID eq %%PID%%\" | findstr \"%%PID%%\" >nul\n");
    fprintf(file, "if not errorlevel 1 (\n");
    fprintf(file, "  timeout /t 1 /nobreak >nul\n");
    fprintf(file, "  goto wait\n");
    fprintf(file, ")\n");
    fprintf(file, "for /l %%%%I in (1,1,10) do (\n");
    fprintf(file, "  del /f /q \"%%CURRENT%%\" >nul 2>nul\n");
    fprintf(file, "  del /f /q \"%%INSTALLED%%\" >nul 2>nul\n");
    fprintf(file, "  if not exist \"%%CURRENT%%\" if not exist \"%%INSTALLED%%\" goto done\n");
    fprintf(file, "  timeout /t 1 /nobreak >nul\n");
    fprintf(file, ")\n");
    fprintf(file, ":done\n");
    fprintf(file, "del \"%%~f0\"\n");
    fclose(file);

    ZeroMemory(&si, sizeof(si));
    ZeroMemory(&pi, sizeof(pi));
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;

    snprintf(cmdLine, sizeof(cmdLine), "cmd.exe /c \"%s\"", batchPath);

    if (!CreateProcessA(null, cmdLine, null, null, false, CREATE_NO_WINDOW, null, null, &si, &pi))
        return false;

    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}

static void uninstallApp(App* self, HWND owner) {
    char currentExe[MAX_PATH];
    char installedExe[MAX_PATH];
    BYTE confirmAlpha;

    confirmAlpha = self->settings.preset == PRESET_CUSTOM ?
        self->settings.customAlpha :
        self->transparency.presetToAlpha(&self->transparency, self->settings.preset);

    if (!askConfirm(owner, confirmAlpha))
        return;

    if (!getCurrentExePath(currentExe, sizeof(currentExe)))
        return;

    if (!getInstalledExePath(installedExe, sizeof(installedExe)))
        lstrcpynA(installedExe, currentExe, sizeof(installedExe));

    InputShare_destroy(self->inputShare); self->inputShare = null;
    InputShare_removeInstallation();
    unregisterStartupTask();
    deleteCertificate();
    deleteSettings();
    stopShell();
    removeShellTapFiles(null, true);

    if (!createUninstallBatch(currentExe, installedExe)) {
        MessageBoxW(owner, tr(STR_UNINSTALL_FAILED), tr(STR_APP_NAME), MB_OK | MB_ICONERROR);
        return;
    }

    self->shuttingDown = true;
    removeTrayIcon(self);
    PostQuitMessage(0);
}
