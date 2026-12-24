#include <windows.h>

#include "main.h"
#include "Installer.h"
#include "Updater.h"
#include "App.h"

int main(int argc, string* argv) {
    Installer installer = new_Installer();

    if (installer.ensure(&installer, argc, argv))
        return installer.exitCode;

    // Installation/elevation handoffs must not hold the runtime singleton:
    // the installed child is allowed to start before this launcher returns.
    HANDLE mutex = CreateMutexA(null, true, APP_RUNTIME_MUTEX);
    if (!mutex) {
        // The running instance is elevated and this start is not.
        if (GetLastError() == ERROR_ACCESS_DENIED) return 0;
        MessageBoxA(NULL, "Unable to create the application instance lock.", APP_NAME, MB_OK | MB_ICONERROR);
        return 1;
    }
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        CloseHandle(mutex);
        return 0;
    }

    App app = new_App();
    app.load(&app);

    Updater updater = new_Updater(installer);
    updater.checkAsync(&updater);

    app.run(&app);
    ReleaseMutex(mutex);
    CloseHandle(mutex);

    return 0;
}
