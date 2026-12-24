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

static TrayMenuPopup* openAreaMenu(ShellArea area) {
    TrayMenuPopup* shell = openShellMenu();
    click(shell, tr(shellAreaLabel(area)));
    assert(activeTrayMenu->count == 4);
    return &activeTrayMenu->popups[3];
}

static void checkSlider(App* app, ShellArea area) {
    TrayMenuPopup* menu = openAreaMenu(area);
    TrayMenuState* state = activeTrayMenu;
    click(menu, tr(STR_CUSTOM_ALPHA));
    assert(state->count == 5 && state->popups[4].items[0].wID == ID_PANEL_SHELL_ALPHA + (UINT)area);
    TrayMenuPopup* slider = &state->popups[4];
    int height = slider->rows[0].bottom - slider->rows[0].top, top = 60, bottom = height - 24;
    BYTE before[SHELL_AREA_COUNT]; boolean enabled[SHELL_AREA_COUNT];
    for (int i = 0; i < SHELL_AREA_COUNT; i++) { before[i] = *shellAreaAlpha(app, (ShellArea)i); enabled[i] = *shellAreaSetting(app, (ShellArea)i); }
    BYTE windowAlpha = getCurrentAlpha(app);
    mouse(WM_LBUTTONDOWN, slider, 0, top);
    assert(alphaDragging && *shellAreaAlpha(app, area) == 255 && *shellAreaSetting(app, area));
    mouse(WM_MOUSEMOVE, slider, 0, (top + bottom) / 2);
    assert(abs(*shellAreaAlpha(app, area) - 128) <= 1);
    assert(checkedRow(menu, tr(STR_CUSTOM_ALPHA)) && !checkedRow(menu, tr(STR_SHELL_CLEAR)));
    mouse(WM_MOUSEMOVE, slider, 0, bottom + 500);
    mouse(WM_LBUTTONUP, slider, 0, bottom);
    assert(!alphaDragging && *shellAreaAlpha(app, area) == 0 && !state->done);
    assert(checkedRow(menu, tr(STR_SHELL_CLEAR)) && !checkedRow(menu, tr(STR_CUSTOM_ALPHA)));
    press(VK_UP); assert(*shellAreaAlpha(app, area) == 1);
    press(VK_DOWN); press(VK_DOWN); assert(*shellAreaAlpha(app, area) == 0);
    press(VK_HOME); assert(*shellAreaAlpha(app, area) == 255);
    press(VK_END); assert(*shellAreaAlpha(app, area) == 0);
    for (int i = 0; i < SHELL_AREA_COUNT; i++) if (i != (int)area) {
        assert(*shellAreaAlpha(app, (ShellArea)i) == before[i]);
        assert(*shellAreaSetting(app, (ShellArea)i) == enabled[i]);
    }
    assert(getCurrentAlpha(app) == windowAlpha);
    press(VK_ESCAPE); assert(state->count == 4);
}

static void checkWindowSlider(App* app) {
    BYTE before[SHELL_AREA_COUNT];
    for (int i = 0; i < SHELL_AREA_COUNT; i++) before[i] = *shellAreaAlpha(app, (ShellArea)i);
    TrayMenuState* state = activeTrayMenu;
    click(&state->popups[0], tr(STR_SETTING));
    click(&state->popups[1], tr(STR_PRESET));
    click(&state->popups[2], tr(STR_CUSTOM_ALPHA));
    assert(state->count == 4 && state->popups[3].items[0].wID == ID_PANEL_ALPHA);
    mouse(WM_LBUTTONDOWN, &state->popups[3], 0, 100);
    mouse(WM_MOUSEMOVE, &state->popups[3], 0, 10000);
    mouse(WM_LBUTTONUP, &state->popups[3], 0, 10000);
    assert(app->settings.customAlpha == 60 && getCurrentAlpha(app) == 60);
    for (int i = 0; i < SHELL_AREA_COUNT; i++) assert(*shellAreaAlpha(app, (ShellArea)i) == before[i]);
    finishTrayMenu(0);
}

static void CALLBACK driveMenu(HWND hwnd, UINT msg, UINT_PTR timer, DWORD time) {
    (void)msg; (void)time;
    KillTimer(hwnd, timer);
    assert(activeTrayMenu);
    App* app = appContext;
    if (step < SHELL_AREA_COUNT) {
        checkSlider(app, (ShellArea)step); finishTrayMenu(0);
    } else if (step == SHELL_AREA_COUNT) {
        click(openAreaMenu(SHELL_MEDIA), tr(STR_SHELL_ENABLED));
    } else if (step == SHELL_AREA_COUNT + 1) {
        click(openAreaMenu(SHELL_QUICK_SETTINGS), tr(STR_PRESET_GLASS));
    } else checkWindowSlider(app);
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
        for (step = 0; step < SHELL_AREA_COUNT + 3; step++) {
            int before = saves;
            trayMenuPoint = (POINT){400, 300};
            trayMenuPending = true;
            SetTimer(app.trayWindow, 900, 30, driveMenu);
            SendMessage(app.trayWindow, WM_OPEN_TRAY_MENU, 0, 0);
            assert(!activeTrayMenu && saves > before);
            if (step < SHELL_AREA_COUNT) {
                assert(!result && shellLevels[step] == 0);
                for (int j = 0; j < SHELL_AREA_COUNT; j++) assert(shellLevels[j] == (j <= step ? 0 : SHELL_LEVEL_OFF));
            } else if (step == SHELL_AREA_COUNT) {
                assert(result == ID_SHELL_TASKBAR + SHELL_MEDIA && !app.settings.mediaTransparency);
                assert(shellLevels[SHELL_MEDIA] == SHELL_LEVEL_OFF && shellLevels[SHELL_QUICK_SETTINGS] == 0);
            } else if (step == SHELL_AREA_COUNT + 1) {
                assert(result == ID_SHELL_PRESET_BASE + SHELL_QUICK_SETTINGS * ID_SHELL_PRESET_STRIDE + 2);
                assert(app.settings.quickSettingsAlpha == 150 && !app.settings.mediaTransparency);
                assert(shellLevels[SHELL_MEDIA] == SHELL_LEVEL_OFF && shellLevels[SHELL_QUICK_SETTINGS] == 150 && shellLevels[SHELL_TASKBAR] == 0);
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
    puts("Six independent background menus, sliders, keyboard input, switches and window opacity separation passed in English and Korean.");
    return 0;
}
