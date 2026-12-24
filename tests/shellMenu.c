/* Drives the production tray menu to the shell background settings with window
 * messages on a private desktop: nothing appears on screen, no input is sent
 * and neither the registry nor the shell is touched. */
#include <assert.h>
#include <stdlib.h>
#include "../src/App.c"

static int saves;
static UINT result;
static int step;
static void saveSettings(Settings* settings) { (void)settings; saves++; }

static void pumpFor(DWORD milliseconds) {
    DWORD until = GetTickCount() + milliseconds;
    do {
        MSG message;
        while (PeekMessage(&message, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&message); DispatchMessage(&message); }
        Sleep(1);
    } while ((LONG)(until - GetTickCount()) > 0);
}

static void press(UINT key) { SendMessage(activeTrayMenu->popups[0].window, WM_KEYDOWN, key, 0); }

static int rowOf(TrayMenuPopup* popup, const WCHAR* text) {
    for (int i = 0; i < popup->count; i++)
        if (!wcscmp(((MenuItemData*)popup->items[i].dwItemData)->text, text)) return i;
    assert(!"Menu row not found");
    return -1;
}

static boolean checkedRow(TrayMenuPopup* popup, const WCHAR* text) {
    return ((MenuItemData*)popup->items[rowOf(popup, text)].dwItemData)->checked;
}

/* The same messages a captured mouse produces, relative to the root popup. */
static void mouse(UINT message, TrayMenuPopup* popup, int row, int y) {
    POINT point = {popup->rows[row].left + 40, popup->rows[row].top + y};
    ClientToScreen(popup->window, &point);
    ScreenToClient(activeTrayMenu->popups[0].window, &point);
    SendMessage(activeTrayMenu->popups[0].window, message, 0, MAKELPARAM(point.x, point.y));
}

static void click(TrayMenuPopup* popup, const WCHAR* text) {
    int row = rowOf(popup, text);
    mouse(WM_LBUTTONDOWN, popup, row, 16);
    if (!activeTrayMenu->done) mouse(WM_LBUTTONUP, popup, row, 16);
}

static TrayMenuPopup* openShellMenu(void) {
    TrayMenuState* state = activeTrayMenu;
    click(&state->popups[0], tr(STR_SETTING));
    assert(state->count == 2);
    click(&state->popups[1], tr(STR_SHELL));
    assert(state->count == 3 && !state->done);
    return &state->popups[2];
}

static void checkSlider(App* app, TrayMenuPopup* shell) {
    TrayMenuState* state = activeTrayMenu;
    click(shell, tr(STR_CUSTOM_ALPHA));
    assert(state->count == 4 && state->popups[3].items[0].wID == ID_PANEL_SHELL_ALPHA);
    TrayMenuPopup* slider = &state->popups[3];
    int height = slider->rows[0].bottom - slider->rows[0].top, top = 60, bottom = height - 24;
    BYTE windowAlpha = getCurrentAlpha(app);

    // Every value is reachable, and touching the slider enables all areas.
    assert(!shellEnabled(app));
    mouse(WM_LBUTTONDOWN, slider, 0, top);
    assert(alphaDragging && app->settings.shellAlpha == 255);
    assert(app->settings.taskbarTransparency && app->settings.startTransparency && app->settings.notificationTransparency);
    mouse(WM_MOUSEMOVE, slider, 0, (top + bottom) / 2);
    assert(abs(app->settings.shellAlpha - 128) <= 1);
    assert(checkedRow(shell, tr(STR_CUSTOM_ALPHA)) && !checkedRow(shell, tr(STR_SHELL_CLEAR)));
    mouse(WM_MOUSEMOVE, slider, 0, bottom + 500); // Clamped outside the track.
    assert(app->settings.shellAlpha == 0);
    mouse(WM_LBUTTONUP, slider, 0, bottom);
    assert(!alphaDragging && app->settings.shellAlpha == 0 && !state->done);
    assert(checkedRow(shell, tr(STR_SHELL_CLEAR)) && !checkedRow(shell, tr(STR_CUSTOM_ALPHA)));
    assert(checkedRow(shell, tr(STR_SHELL_TASKBAR)) && checkedRow(shell, tr(STR_SHELL_START)) && checkedRow(shell, tr(STR_SHELL_NOTIFICATIONS)));

    press(VK_UP); assert(app->settings.shellAlpha == 1);
    press(VK_DOWN); press(VK_DOWN); assert(app->settings.shellAlpha == 0);
    press(VK_HOME); assert(app->settings.shellAlpha == 255);
    press(VK_END); assert(app->settings.shellAlpha == 0);

    // The window opacity is a separate setting with its own lower limit.
    assert(getCurrentAlpha(app) == windowAlpha && app->settings.preset != PRESET_CUSTOM);
    press(VK_ESCAPE);
    assert(state->count == 3);
}

static void checkWindowSlider(App* app) {
    TrayMenuState* state = activeTrayMenu;
    BYTE shellAlpha = app->settings.shellAlpha;
    click(&state->popups[0], tr(STR_SETTING));
    click(&state->popups[1], tr(STR_PRESET));
    click(&state->popups[2], tr(STR_CUSTOM_ALPHA));
    assert(state->count == 4 && state->popups[3].items[0].wID == ID_PANEL_ALPHA);
    mouse(WM_LBUTTONDOWN, &state->popups[3], 0, 100);
    assert(alphaDragging && app->settings.customAlpha > 60);
    mouse(WM_MOUSEMOVE, &state->popups[3], 0, 10000);
    mouse(WM_LBUTTONUP, &state->popups[3], 0, 10000);
    assert(app->settings.customAlpha == 60 && getCurrentAlpha(app) == 60);
    assert(app->settings.shellAlpha == shellAlpha);
    finishTrayMenu(0);
}

static void CALLBACK driveMenu(HWND hwnd, UINT msg, UINT_PTR timer, DWORD time) {
    (void)msg; (void)time;
    KillTimer(hwnd, timer);
    assert(activeTrayMenu);
    App* app = appContext;
    if (step == 0) { checkSlider(app, openShellMenu()); finishTrayMenu(0); }
    else if (step == 1) click(openShellMenu(), tr(STR_SHELL_START));
    else if (step == 2) click(openShellMenu(), tr(STR_PRESET_GLASS));
    else checkWindowSlider(app);
    assert(activeTrayMenu->done);
    result = activeTrayMenu->command;
}

static DWORD WINAPI runChecks(LPVOID desktop) {
    assert(SetThreadDesktop((HDESK)desktop));
    App app = new_App();
    app.settings.reset(&app.settings);
    assert(!app.settings.taskbarTransparency && !app.settings.startTransparency && !app.settings.notificationTransparency);
    app.settings.save = saveSettings;
    appContext = &app;
    ensureUiResources();
    // A thread handle makes refreshShell only publish levels, so the real shell
    // is not looked for. shellWake stays a plain event.
    shellThread = shellWake = CreateEventW(NULL, FALSE, FALSE, NULL);

    WNDCLASSA wc = {0};
    wc.lpfnWndProc = trayWindowProc; wc.hInstance = GetModuleHandle(NULL); wc.lpszClassName = "ShellMenuTestOwner";
    assert(RegisterClassA(&wc));
    app.trayWindow = CreateWindowA(wc.lpszClassName, "", WS_OVERLAPPED, 0, 0, 0, 0, NULL, NULL, wc.hInstance, NULL);
    assert(app.trayWindow);

    LanguageMode languages[] = {LANGUAGE_ENGLISH, LANGUAGE_KOREAN};
    for (int i = 0; i < 2; i++) {
        app.settings.reset(&app.settings);
        app.settings.language = languages[i];
        refreshShell(&app);
        for (step = 0; step < 4; step++) {
            int before = saves;
            trayMenuPoint = (POINT){400, 300};
            trayMenuPending = true;
            SetTimer(app.trayWindow, 900, 30, driveMenu);
            SendMessage(app.trayWindow, WM_OPEN_TRAY_MENU, 0, 0);
            assert(!activeTrayMenu && saves > before);
            if (step == 0) assert(!result && shellLevels[SHELL_TASKBAR] == 0 && shellLevels[SHELL_START] == 0 && shellLevels[SHELL_NOTIFICATIONS] == 0);
            if (step == 1) { // One area off, the others keep the common level.
                assert(result == ID_SHELL_START && !app.settings.startTransparency);
                assert(shellLevels[SHELL_START] == SHELL_LEVEL_OFF && shellLevels[SHELL_TASKBAR] == 0 && shellLevels[SHELL_NOTIFICATIONS] == 0);
            }
            if (step == 2) { // Changing the level does not switch it on again.
                assert(result == ID_SHELL_GLASS && app.settings.shellAlpha == 150 && !app.settings.startTransparency);
                assert(shellLevels[SHELL_START] == SHELL_LEVEL_OFF && shellLevels[SHELL_TASKBAR] == 150 && shellLevels[SHELL_NOTIFICATIONS] == 150);
            }
            pumpFor(20);
        }
    }
    shellThread = NULL;
    app.tracker.restoreAll(&app.tracker, &app.transparency);
    DestroyWindow(app.trayWindow);
    appContext = NULL;
    return 0;
}

int main(void) {
    _set_error_mode(_OUT_TO_STDERR);
    HDESK desktop = CreateDesktopA("SystemTransparencyMenuTest", NULL, NULL, 0, GENERIC_ALL, NULL);
    assert(desktop);
    HANDLE thread = CreateThread(NULL, 0, runChecks, desktop, 0, NULL);
    assert(thread);
    DWORD code = 1;
    if (WaitForSingleObject(thread, 30000) != WAIT_OBJECT_0) { fputs("Shell menu checks timed out.\n", stderr); ExitProcess(1); }
    GetExitCodeThread(thread, &code);
    CloseHandle(thread);
    CloseDesktop(desktop);
    if (code) return 1;
    puts("Shell background menu, slider range, area switches and separation from window opacity passed.");
    return 0;
}
