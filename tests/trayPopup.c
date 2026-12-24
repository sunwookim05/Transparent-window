/* Actual input through the production context menu, without installation or registry writes. */
#include <assert.h>
#include <stdlib.h>
#include "../src/App.c"
static int saves, ticks, mode;
static boolean checked, idleOpacityTest, rightClickNavigation;
static HWND autoExplorerTestWindow;
static POINT requestedMenuPoint;
static void saveSettings(Settings* settings) { (void)settings; saves++; }
static void updateWindows(App* app) {
    if (autoExplorerTestWindow) applyExplorerAutoWindow(autoExplorerTestWindow, (LPARAM)app);
}
static LRESULT CALLBACK testOwnerProc(HWND hwnd, UINT msg, WPARAM w, LPARAM l) {
    if (msg == WM_OPEN_TRAY_MENU) {
        // A second shell notification may arrive while the menu is tracking.
        LPARAM event = appContext->trayIconV4 ? MAKELPARAM(WM_CONTEXTMENU, TRAY_ID) : WM_CONTEXTMENU;
        assert(PostMessage(hwnd, WM_TRAY, 0, event));
    }
    return trayWindowProc(hwnd, msg, w, l);
}
static void requestTrayMenu(HWND owner) {
    GetCursorPos(&requestedMenuPoint);
    LPARAM event = appContext->trayIconV4 ? MAKELPARAM(WM_CONTEXTMENU, TRAY_ID) : WM_RBUTTONUP;
    // Explorer coordinates deliberately use another scale. Cursor coordinates
    // must remain the anchor, and duplicate notifications must not replace it.
    WPARAM shellPoint = appContext->trayIconV4 ? MAKELPARAM(-30000, -30000) : 0;
    SendMessage(owner, WM_TRAY, shellPoint, event);
    assert(trayMenuPending && !activeTrayMenu);
    SendMessage(owner, WM_TRAY, 0, event);
    assert(trayMenuPending && !activeTrayMenu);
}
static void pumpFor(DWORD milliseconds) {
    DWORD until = GetTickCount() + milliseconds;
    do {
        MSG message;
        while (PeekMessage(&message, NULL, 0, 0, PM_REMOVE)) {
            assert(message.message != WM_QUIT);
            TranslateMessage(&message); DispatchMessage(&message);
        }
        Sleep(1);
    } while ((LONG)(until - GetTickCount()) > 0);
}
static void pointerInput(DWORD flags) {
    INPUT input = {0}; input.type = INPUT_MOUSE; input.mi.dwFlags = flags;
    assert(SendInput(1, &input, sizeof(input)) == 1);
}
static POINT menuRowPoint(TrayMenuPopup* popup, int index, int yOffset) {
    RECT row = popup->rows[index];
    POINT point = {row.left + 40, row.top + yOffset};
    ClientToScreen(popup->window, &point);
    return point;
}
static void clickMenuRow(TrayMenuPopup* popup, int index) {
    POINT point = menuRowPoint(popup, index, 16);
    SetCursorPos(point.x, point.y);
    pointerInput(rightClickNavigation ? MOUSEEVENTF_RIGHTDOWN : MOUSEEVENTF_LEFTDOWN);
    pointerInput(rightClickNavigation ? MOUSEEVENTF_RIGHTUP : MOUSEEVENTF_LEFTUP);
    pumpFor(60);
}
static int menuTextIndex(TrayMenuPopup* popup,const WCHAR* text) {
    for (int i=0;i<popup->count;i++) {
        MenuItemData* item=(MenuItemData*)popup->items[i].dwItemData;
        if (item && !wcscmp(item->text,text)) return i;
    }
    assert(!"Menu text was not found"); return -1;
}
static void assertMenuAlive(void) {
    assert(activeTrayMenu && !activeTrayMenu->done);
    assert(GetCapture() == activeTrayMenu->popups[0].window);
    if (GetForegroundWindow() != activeTrayMenu->popups[0].window)
        fprintf(stderr, "Menu foreground mismatch: mode=%d tick=%d levels=%d foreground=%p root=%p done=%d\n",
            mode, ticks, activeTrayMenu->count, (void*)GetForegroundWindow(), (void*)activeTrayMenu->popups[0].window, activeTrayMenu->done);
    assert(GetForegroundWindow() == activeTrayMenu->popups[0].window);
    for (int i = 0; i < activeTrayMenu->count; i++) {
        HWND hwnd = activeTrayMenu->popups[i].window;
        assert(IsWindowVisible(hwnd) && isOwnTrayMenu(hwnd));
        assert(!(GetWindowLong(hwnd, GWL_STYLE) & WS_CAPTION));
        assert(GetWindowLong(hwnd, GWL_EXSTYLE) & WS_EX_TOPMOST);
        BYTE actual = appContext->transparency.getWindowAlpha(&appContext->transparency, hwnd);
        if (actual != getCurrentAlpha(appContext))
            fprintf(stderr, "Menu alpha mismatch: level=%d mode=%d ticks=%d actual=%u expected=%u\n", i, mode, ticks, actual, getCurrentAlpha(appContext));
        assert(actual == getCurrentAlpha(appContext));
        RECT current; GetWindowRect(hwnd, &current);
        assert(current.left >= activeTrayMenu->work.left && current.right <= activeTrayMenu->work.right);
        assert(current.top >= activeTrayMenu->work.top && current.bottom <= activeTrayMenu->work.bottom);
        if (i) {
            TrayMenuPopup* parent = &activeTrayMenu->popups[i - 1];
            RECT parentRect; GetWindowRect(parent->window, &parentRect);
            RECT row = parent->rows[parent->selected];
            int entryY = parentRect.top + (row.top + row.bottom) / 2;
            assert(entryY >= current.top + 4 && entryY <= current.bottom - 4);
            assert(activeTrayMenu->popups[i].openDirection == activeTrayMenu->popups[0].openDirection);
        }
        if (!i) {
            MONITORINFO monitor = {0}; monitor.cbSize = sizeof(monitor);
            HMONITOR target = MonitorFromPoint(requestedMenuPoint, MONITOR_DEFAULTTONEAREST);
            assert(GetMonitorInfo(target, &monitor));
            assert(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST) == target);
            assert(current.left >= monitor.rcWork.left && current.right <= monitor.rcWork.right);
            assert(current.top >= monitor.rcWork.top && current.bottom <= monitor.rcWork.bottom);
            assert(!PtInRect(&current, requestedMenuPoint));
        }
        POINT center = {(current.left + current.right) / 2, (current.top + current.bottom) / 2};
        if (WindowFromPoint(center) != hwnd) {
            char name[128] = {0}; GetClassNameA(WindowFromPoint(center), name, sizeof(name));
            fprintf(stderr, "Menu hit mismatch: mode=%d level=%d at=%ld,%ld class=%s direction=%d\n",
                mode, i, center.x, center.y, name, activeTrayMenu->popups[i].openDirection);
        }
        assert(WindowFromPoint(center) == hwnd);
        for (int j = 0; j < i; j++) {
            RECT ancestor, overlap;
            GetWindowRect(activeTrayMenu->popups[j].window, &ancestor);
            if (IntersectRect(&overlap, &current, &ancestor)) assert(overlap.right - overlap.left <= 2);
        }
    }
}
static void checkSubmenuPointerIntent(void) {
    TrayMenuState* state = activeTrayMenu;
    TrayMenuPopup* parent = &state->popups[1];
    int hotkeys=menuTextIndex(parent,tr(STR_HOTKEYS));
    assert(parent->selected == hotkeys && state->count == 3);
    POINT origin = menuRowPoint(parent,hotkeys,16);
    RECT parentRect, childRect;
    GetWindowRect(parent->window, &parentRect);
    HWND child = state->popups[2].window;
    GetWindowRect(child, &childRect);
    SetCursorPos(origin.x, origin.y); pointerInput(MOUSEEVENTF_MOVE); pumpFor(30);
    POINT diagonal = {state->popups[2].openDirection < 0 ? parentRect.left + 10 : parentRect.right - 10,
        origin.y - 18};
    SetCursorPos(diagonal.x, diagonal.y); pointerInput(MOUSEEVENTF_MOVE); pumpFor(40);
    assert(state->hoverPending && parent->selected == hotkeys && state->popups[2].window == child);
    POINT enter = {state->popups[2].openDirection < 0 ? childRect.right - 12 : childRect.left + 12, diagonal.y};
    SetCursorPos(enter.x, enter.y); pointerInput(MOUSEEVENTF_MOVE); pumpFor(40);
    assert(!state->hoverPending && state->count == 3 && state->popups[2].window == child);
    // Remaining on the neighboring parent row is an intentional switch.
    SetCursorPos(origin.x, origin.y); pointerInput(MOUSEEVENTF_MOVE); pumpFor(30);
    SetCursorPos(diagonal.x, diagonal.y); pointerInput(MOUSEEVENTF_MOVE); pumpFor(40);
    assert(state->hoverPending);
    pumpFor(TRAY_MENU_AIM_DELAY + 80);
    assert(!state->hoverPending && parent->selected == hotkeys-1 && state->count == 2);
    clickMenuRow(parent,hotkeys);
    assert(state->count == 3 && parent->selected == hotkeys);
    assertMenuAlive();
}
static void checkAlphaMenu(App* app) {
    TrayMenuPopup* popup = &activeTrayMenu->popups[3];
    if (popup->items[0].wID != ID_PANEL_ALPHA)
        fprintf(stderr,"Unexpected alpha panel: mode=%d right=%d first=%u levels=%d\n",mode,rightClickNavigation,popup->items[0].wID,activeTrayMenu->count);
    assert(popup->items[0].wID == ID_PANEL_ALPHA);
    assertMenuAlive();
    POINT top = menuRowPoint(popup, 0, 60);
    POINT bottom = menuRowPoint(popup, 0, popup->rows[0].bottom - popup->rows[0].top - 24);
    SetCursorPos(top.x, top.y); pointerInput(MOUSEEVENTF_LEFTDOWN); pumpFor(60);
    if (!alphaDragging || app->settings.customAlpha != 255) {
        POINT now; GetCursorPos(&now); char hit[128]={0}; GetClassNameA(WindowFromPoint(top),hit,128);
        fprintf(stderr,"Alpha start: mode=%d right=%d dragging=%d alpha=%u levels=%d done=%d expected=%ld,%ld cursor=%ld,%ld hit=%s capture=%p popup=%p\n",mode,rightClickNavigation,alphaDragging,app->settings.customAlpha,activeTrayMenu->count,activeTrayMenu->done,top.x,top.y,now.x,now.y,hit,(void*)GetCapture(),(void*)popup->window);
    }
    assert(alphaDragging && app->settings.customAlpha == 255);
    assert(app->transparency.getWindowAlpha(&app->transparency, autoExplorerTestWindow) == 255);
    assertMenuAlive();
    SetCursorPos(bottom.x, bottom.y); pointerInput(MOUSEEVENTF_LEFTUP); pumpFor(60);
    assert(!alphaDragging && app->settings.customAlpha == 60);
    assert(app->transparency.getWindowAlpha(&app->transparency, autoExplorerTestWindow) == 60);
    assert(activeTrayMenu->count == 4); assertMenuAlive();
    MenuItemData* custom = (MenuItemData*)activeTrayMenu->popups[2].items[4].dwItemData;
    MenuItemData* glass = (MenuItemData*)activeTrayMenu->popups[2].items[2].dwItemData;
    assert(custom->checked && !glass->checked);
    HWND root = activeTrayMenu->popups[0].window;
    assert(PostMessage(root, WM_KEYDOWN, VK_UP, 0)); pumpFor(30);
    assert(app->settings.customAlpha == 61);
    assert(PostMessage(root, WM_KEYDOWN, VK_HOME, 0)); pumpFor(30);
    assert(app->settings.customAlpha == 255);
    // Capture spans all menu levels: dragging outside clamps without dismissing.
    SetCursorPos(top.x, top.y); pointerInput(MOUSEEVENTF_LEFTDOWN); pumpFor(30);
    SetCursorPos(bottom.x, bottom.y + 100); pointerInput(MOUSEEVENTF_MOVE); pumpFor(30);
    if (!alphaDragging || app->settings.customAlpha != 60)
        fprintf(stderr, "Drag outside: mode=%d right=%d alpha=%u dragging=%d levels=%d done=%d\n", mode, rightClickNavigation,
            app->settings.customAlpha, alphaDragging, activeTrayMenu->count, activeTrayMenu->done);
    assert(alphaDragging && app->settings.customAlpha == 60);
    pointerInput(MOUSEEVENTF_LEFTUP); pumpFor(30);
    assert(!alphaDragging); assertMenuAlive();
    // Escape returns to the parent; it does not launch a settings window.
    assert(PostMessage(root, WM_KEYDOWN, VK_ESCAPE, 0)); pumpFor(30);
    assert(activeTrayMenu->count == 3 && !inlineEditorWindow);
    assert(PostMessage(root, WM_KEYDOWN, VK_RIGHT, 0)); pumpFor(30);
    assert(activeTrayMenu->count == 4 && inlineEditorWindow);
    assertMenuAlive();
}
static void checkHotkeyMenu(App* app) {
    checkSubmenuPointerIntent();
    TrayMenuPopup* popup = &activeTrayMenu->popups[2];
    assert(popup->items[0].wID == ID_PANEL_APPLY);
    HWND root = activeTrayMenu->popups[0].window;
    clickMenuRow(popup, 0);
    assert(recordingAction == HOTKEY_ACTION_APPLY); assertMenuAlive();
    int before = saves;
    SendMessage(app->trayWindow, WM_TRAY_RECORD, app->settings.restoreModifiers, HOTKEY_ACTION_APPLY);
    assert(saves == before && recordingAction == HOTKEY_ACTION_APPLY);
    SendMessage(app->trayWindow, WM_TRAY_RECORD, HOTKEY_MOD_ALT | HOTKEY_MOD_SHIFT, HOTKEY_ACTION_APPLY);
    assert(saves == before + 1 && !recordingAction); assertMenuAlive();
    clickMenuRow(popup, 1); assert(recordingAction == HOTKEY_ACTION_RESTORE);
    clickMenuRow(popup, 1); assert(!recordingAction);
    clickMenuRow(popup, 2); assert(recordingAction == HOTKEY_ACTION_ADJUST);
    app->ctrlDown = true; app->altDown = app->shiftDown = app->winDown = false;
    MSLLHOOKSTRUCT mouse = {0};
    DWORD expected = getCurrentModifiers(app);
    assert(mouseHook(HC_ACTION, WM_MOUSEWHEEL, (LPARAM)&mouse) == 1);
    assert(app->settings.adjustModifiers == expected && !recordingAction); assertMenuAlive();
    clickMenuRow(popup, 0);
    app->shiftDown = true; expected = getCurrentModifiers(app); before = saves;
    assert(mouseHook(HC_ACTION, WM_MBUTTONDOWN, (LPARAM)&mouse) == 1);
    assert(app->settings.applyModifiers == expected && saves == before + 1 && !recordingAction);
    assert(mouseHook(HC_ACTION, WM_MBUTTONUP, (LPARAM)&mouse) == 1 && !recordingMiddlePressed);
    app->ctrlDown = app->shiftDown = false;
    clickMenuRow(popup, 1);
    assert(PostMessage(root, WM_KEYDOWN, VK_ESCAPE, 0)); pumpFor(30);
    assert(!recordingAction && activeTrayMenu->count == 3); assertMenuAlive();
    clickMenuRow(popup, 1);
    KBDLLHOOKSTRUCT key = {0}; key.vkCode = VK_MENU;
    assert(keyboardHook(HC_ACTION, WM_SYSKEYDOWN, (LPARAM)&key) == 1 && app->altDown);
    key.vkCode = VK_ESCAPE;
    assert(keyboardHook(HC_ACTION, WM_KEYDOWN, (LPARAM)&key) == 1 && !recordingAction);
    key.vkCode = VK_MENU;
    assert(keyboardHook(HC_ACTION, WM_SYSKEYUP, (LPARAM)&key) == 1 && !app->altDown && !recordedModifierKeys);
    assert(PostMessage(root, WM_KEYDOWN, VK_RETURN, 0)); pumpFor(30);
    assert(recordingAction == HOTKEY_ACTION_RESTORE); assertMenuAlive();
    // The actual wheel event must record too, not invoke existing window shortcuts.
    assert(PostMessage(root, WM_KEYDOWN, VK_ESCAPE, 0)); pumpFor(30);
    clickMenuRow(popup, 2);
    app->ctrlDown = true;
    INPUT wheel = {0}; wheel.type = INPUT_MOUSE; wheel.mi.dwFlags = MOUSEEVENTF_WHEEL; wheel.mi.mouseData = WHEEL_DELTA;
    assert(SendInput(1, &wheel, sizeof(wheel)) == 1); pumpFor(60);
    assert(!recordingAction && app->settings.adjustModifiers == getCurrentModifiers(app));
    app->ctrlDown = false; assertMenuAlive();
}
static void CALLBACK checkMenu(HWND owner, UINT msg, UINT_PTR timer, DWORD time) {
    (void)msg; (void)timer; (void)time;
    if (++ticks > 100) { finishTrayMenu(0); return; }
    if (!activeTrayMenu) fprintf(stderr,"Missing popup: mode=%d tick=%d checked=%d pending=%d right=%d idle=%d\n",mode,ticks,checked,trayMenuPending,rightClickNavigation,idleOpacityTest);
    assert(activeTrayMenu);
    assertMenuAlive();
    if (idleOpacityTest) { checked = true; finishTrayMenu(0); return; }
    if (mode == 4) {
        KillTimer(owner, 900);
        HWND root = activeTrayMenu->popups[0].window;
        assert(PostMessage(root,WM_KEYDOWN,VK_HOME,0));
        assert(PostMessage(root,WM_KEYDOWN,VK_RIGHT,0)); pumpFor(30);
        TrayMenuPopup* settings=&activeTrayMenu->popups[1];
        int preset=menuTextIndex(settings,tr(STR_PRESET));
        for (int i=0;i<preset;i++) assert(PostMessage(root,WM_KEYDOWN,VK_DOWN,0));
        UINT keys[]={VK_RIGHT,VK_END,VK_RIGHT};
        for (unsigned i=0;i<sizeof(keys)/sizeof(*keys);i++) assert(PostMessage(root,WM_KEYDOWN,keys[i],0));
        pumpFor(60);
        assert(activeTrayMenu->count == 4);
        checkAlphaMenu(appContext);
        for (int i = 0; i < 4; i++) assert(PostMessage(root, WM_KEYDOWN, VK_ESCAPE, 0));
        pumpFor(30);
        assert(activeTrayMenu->done);
        checked = true;
        return;
    }
    int expectedLevels = mode == 1 ? 4 : 3;
    if (activeTrayMenu->count < expectedLevels) {
        int level = activeTrayMenu->count - 1;
        TrayMenuPopup* popup = &activeTrayMenu->popups[level];
        int index=level == 0 ? menuTextIndex(popup,tr(STR_SETTING)) : level == 1 ? menuTextIndex(popup,tr(mode == 2 ? STR_HOTKEYS : STR_PRESET)) : menuTextIndex(popup,tr(STR_CUSTOM_ALPHA));
        POINT point = menuRowPoint(popup, index, 16);
        SetCursorPos(point.x, point.y);
        pointerInput(rightClickNavigation ? MOUSEEVENTF_RIGHTDOWN : MOUSEEVENTF_LEFTDOWN);
        pointerInput(rightClickNavigation ? MOUSEEVENTF_RIGHTUP : MOUSEEVENTF_LEFTUP);
        return;
    }
    KillTimer(owner, 900); // Interaction helpers pump messages; prevent recursive test callbacks.
    if (mode == 3) {
        clickMenuRow(&activeTrayMenu->popups[2], 3);
        assert(activeTrayMenu->done && activeTrayMenu->command == ID_PRESET_GHOST);
        checked = true;
        return;
    }
    if (mode == 1) checkAlphaMenu(appContext); else checkHotkeyMenu(appContext);
    checked = true;
    if (mode == 1) {
        // A normal outside click dismisses the whole context menu.
        SetCursorPos(0, 0); pointerInput(MOUSEEVENTF_LEFTDOWN); pointerInput(MOUSEEVENTF_LEFTUP); pumpFor(30);
        assert(activeTrayMenu->done);
    } else {
        // Deactivation closes every level and cancels recording.
        SendMessage(activeTrayMenu->popups[0].window, WM_ACTIVATE, WA_INACTIVE, (LPARAM)owner);
        assert(activeTrayMenu->done && !recordingAction);
    }
}
int main(void) {
    _set_error_mode(_OUT_TO_STDERR);
    POINT originalCursor; GetCursorPos(&originalCursor);
    App app = new_App(); app.settings.reset(&app.settings);
    app.settings.save = saveSettings; app.applyExplorerAutoAll = updateWindows; appContext = &app; ensureUiResources();
    WNDCLASSA wc = {0}; wc.lpfnWndProc = DefWindowProcA; wc.hInstance = GetModuleHandle(NULL);
    const char* shellPopups[] = {"TopLevelWindowForOverflowXamlIsland", "NotifyIconOverflowWindow"};
    for (int i = 0; i < 2; i++) {
        wc.lpszClassName = shellPopups[i]; assert(RegisterClassA(&wc));
        HWND shell = CreateWindowExA(0,wc.lpszClassName,"",WS_POPUP,0,0,100,100,NULL,NULL,wc.hInstance,NULL);
        assert(shell && !isPopupMenuWindow(shell));
        app.settings.popupTransparency = true; app.settings.preset = PRESET_GHOST;
        applyPopupTransparency(&app,shell);
        applyExplorerAutoWindow(shell,(LPARAM)&app);
        winEventCallback(NULL,EVENT_OBJECT_SHOW,shell,OBJID_WINDOW,0,0,0);
        assert(!(GetWindowLong(shell,GWL_EXSTYLE) & WS_EX_LAYERED) && !app.tracker.count);
        DestroyWindow(shell);
    }
    wc.lpszClassName = "SystemTransparencyTestPopup"; assert(RegisterClassA(&wc));
    HWND overflow = CreateWindowExA(0, wc.lpszClassName, "", WS_POPUP, 0, 0, 100, 100, NULL, NULL, wc.hInstance, NULL);
    assert(overflow && isPopupMenuWindow(overflow));
    app.settings.preset = PRESET_CUSTOM; app.settings.customAlpha = 60; applyPopupTransparency(&app, overflow);
    assert(app.tracker.windows[0].originalAlpha == 255);
    app.settings.customAlpha = 230; applyExplorerAutoWindow(overflow, (LPARAM)&app);
    assert(app.transparency.getWindowAlpha(&app.transparency, overflow) == 230);
    assert(SetLayeredWindowAttributes(overflow, 0, 255, LWA_ALPHA));
    winEventCallback(NULL, EVENT_OBJECT_SHOW, overflow, OBJID_WINDOW, 0, 0, 0);
    assert(app.transparency.getWindowAlpha(&app.transparency, overflow) == 230);
    assert(SetLayeredWindowAttributes(overflow, 0, 255, LWA_ALPHA));
    winEventCallback(NULL, EVENT_SYSTEM_MENUPOPUPSTART, overflow, OBJID_CLIENT, 0, 0, 0);
    assert(app.transparency.getWindowAlpha(&app.transparency, overflow) == 230);
    assert(app.tracker.count == 1);
    app.tracker.restoreAll(&app.tracker, &app.transparency);
    assert(!(GetWindowLong(overflow, GWL_EXSTYLE) & WS_EX_LAYERED));
    SetWindowLong(overflow, GWL_EXSTYLE, GetWindowLong(overflow, GWL_EXSTYLE) | WS_EX_LAYERED);
    assert(SetLayeredWindowAttributes(overflow, RGB(1,2,3), 180, LWA_ALPHA | LWA_COLORKEY));
    assert(applyTrackedAlpha(&app, overflow, 60)); assert(app.tracker.windows[0].originalAlpha == 180);
    app.tracker.restoreAll(&app.tracker, &app.transparency);
    BYTE alpha; DWORD flags; COLORREF key;
    assert(GetLayeredWindowAttributes(overflow, &key, &alpha, &flags));
    assert(alpha == 180 && flags == (LWA_ALPHA | LWA_COLORKEY) && key == RGB(1,2,3)); DestroyWindow(overflow);
    wc.lpfnWndProc = DefWindowProcA; wc.lpszClassName = "CabinetWClass"; assert(RegisterClassA(&wc));
    autoExplorerTestWindow = CreateWindowA(wc.lpszClassName, "Explorer activation regression target",
        WS_OVERLAPPEDWINDOW, 30, 30, 120, 100, NULL, NULL, wc.hInstance, NULL);
    assert(autoExplorerTestWindow);
    ShowWindow(autoExplorerTestWindow, SW_SHOWNOACTIVATE);
    // Acquire foreground permission through actual input, as a shell icon click
    // does in production. A posted test notification alone cannot grant it.
    POINT focusPoint = {50, 50}; ClientToScreen(autoExplorerTestWindow, &focusPoint);
    SetCursorPos(focusPoint.x, focusPoint.y);
    pointerInput(MOUSEEVENTF_LEFTDOWN); pointerInput(MOUSEEVENTF_LEFTUP); pumpFor(60);
    SetForegroundWindow(autoExplorerTestWindow);
    wc.lpszClassName = "TrayTestOverflow"; assert(RegisterClassA(&wc));
    HWND trayOverflow = CreateWindowExA(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, wc.lpszClassName, "Tray overflow regression target",
        WS_POPUP, 50, 50, 610, 610, NULL, NULL, wc.hInstance, NULL);
    assert(trayOverflow);
    ShowWindow(trayOverflow, SW_SHOWNOACTIVATE);
    wc.lpfnWndProc = testOwnerProc; wc.lpszClassName = "SettingsPanelTestOwner"; assert(RegisterClassA(&wc));
    app.trayWindow = CreateWindowA(wc.lpszClassName, "Menu interaction check", WS_OVERLAPPEDWINDOW, 100, 100, 160, 100, NULL, NULL, wc.hInstance, NULL); assert(app.trayWindow);
    // Match the production hidden tray owner, not a foreground test window.
    ShowWindow(app.trayWindow, SW_HIDE);
    // No mouse/key input, and no UI-thread opacity timer to mask regressions.
    idleOpacityTest = true; checked = false; ticks = 0;
    app.settings.preset = PRESET_GLASS;
    app.settings.popupTransparency = false;
    SetTimer(app.trayWindow, 900, 250, checkMenu);
    requestTrayMenu(app.trayWindow);
    pumpFor(40);
    KillTimer(app.trayWindow, 900);
    assert(checked);
    idleOpacityTest = false;
    // Editing must work without native-menu pointer hooks or the global mouse hook.
    for (int globalHook = 0; globalHook <= 1; globalHook++) {
        if (globalHook) {
            app.mouseHook = SetWindowsHookEx(WH_MOUSE_LL, mouseHook, GetModuleHandle(NULL), 0);
            assert(app.mouseHook);
        }
        rightClickNavigation = globalHook != 0;
        app.trayIconV4 = globalHook != 0;
        for (mode = 1; mode <= 4; mode++) {
            app.settings.reset(&app.settings);
            app.settings.popupTransparency = mode == 1;
            ticks = 0; checked = false;
            if (mode == 4) {
                RECT work; SystemParametersInfo(SPI_GETWORKAREA, 0, &work, 0);
                SetCursorPos(work.right - 4, work.bottom - 4);
            } else SetCursorPos(100, 100);
            SetForegroundWindow(app.trayWindow);
            assert(SetTimer(app.trayWindow, 900, 40, checkMenu));
            requestTrayMenu(app.trayWindow);
            pumpFor(40);
            KillTimer(app.trayWindow, 900);
            if (!checked || ticks > 100) fprintf(stderr,"Menu scenario incomplete: mode=%d hook=%d ticks=%d checked=%d\n",mode,globalHook,ticks,checked);
            assert(checked && ticks <= 100);
            if (mode == 3) assert(app.settings.preset == PRESET_GHOST);
            assert(!activeTrayMenu && !inlineEditorWindow && !recordingAction && !alphaDragging);
            assert(!GetCapture());
            pumpFor(30);
        }
    }
    if (app.mouseHook) UnhookWindowsHookEx(app.mouseHook);
    SetCursorPos(originalCursor.x, originalCursor.y);
    app.tracker.restoreAll(&app.tracker, &app.transparency); DestroyWindow(app.trayWindow);
    DestroyWindow(autoExplorerTestWindow);
    DestroyWindow(trayOverflow);
    puts("Inline context-menu navigation, slider drag, recording, dismissal and restoration checks passed."); return 0;
}
