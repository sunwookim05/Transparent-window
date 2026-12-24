/* Interactive context menus use our message loop, not the native menu loop
 * which treats an editable row as a completed command. No dialogs are opened. */
#define TRAY_MENU_LEVELS 8
#define TRAY_MENU_ROWS 32
#define TRAY_MENU_HOVER_TIMER 103
#define TRAY_MENU_AIM_DELAY 220
#include "TrayMenuLayout.inc"
typedef struct TrayMenuState TrayMenuState;
typedef struct {
    TrayMenuState* state;
    HWND window;
    HMENU menu;
    int level, count, selected, width, height;
    int openDirection;
    POINT submenuOrigin;
    RECT rows[TRAY_MENU_ROWS];
    MENUITEMINFOW items[TRAY_MENU_ROWS];
} TrayMenuPopup;
struct TrayMenuState {
    HWND owner;
    TrayMenuPopup popups[TRAY_MENU_LEVELS];
    int count, keyboardLevel;
    UINT command;
    boolean done;
    RECT work;
    POINT lastPointer;
    boolean haveLastPointer, hoverPending;
    int hoverLevel;
    DWORD hoverDeadline;
};
static TrayMenuState* activeTrayMenu = NULL;

static void cancelTrayMenuHover(TrayMenuState* state) {
    if (!state->hoverPending) return;
    state->hoverPending = false;
    if (state->count) KillTimer(state->popups[0].window, TRAY_MENU_HOVER_TIMER);
}

static int menuRecordingAction(UINT id) {
    return id >= ID_PANEL_APPLY && id <= ID_PANEL_ADJUST ? (int)(id - ID_PANEL_APPLY + 1) : HOTKEY_ACTION_NONE;
}
static boolean isShortcutPanel(UINT id) { return id == ID_PANEL_SHARE_KEY || menuRecordingAction(id); }

static void repaintTrayMenu(void) {
    if (!activeTrayMenu) return;
    for (int i = 0; i < activeTrayMenu->count; i++) {
        TrayMenuPopup* popup = &activeTrayMenu->popups[i];
        for (int j = 0; j < popup->count; j++) {
            MENUITEMINFOW* info = &popup->items[j];
            MenuItemData* item = (MenuItemData*)info->dwItemData;
            if (!item) continue;
            if (info->wID == ID_SHARE_EDGES) {
                InputShareSnapshot share; InputShare_snapshot(appContext->inputShare,&share); item->checked=share.edgeSwitching;
            }
            if (!info->hSubMenu && info->wID >= ID_PRESET_SOLID && info->wID <= ID_PRESET_GHOST)
                item->checked = appContext->settings.preset == (TransparencyPreset)(info->wID - ID_PRESET_SOLID);
            if (!info->hSubMenu && ((info->wID >= ID_SHELL_TASKBAR && info->wID < ID_SHELL_TASKBAR + SHELL_AREA_COUNT) || shellPresetAlpha(info->wID) >= 0))
                item->checked = shellItemChecked(appContext, info->wID);
            if (info->hSubMenu) {
                UINT child = GetMenuItemID(info->hSubMenu, 0);
                if ((child >= ID_PANEL_SHELL_ALPHA && child < ID_PANEL_SHELL_ALPHA + SHELL_AREA_COUNT) ||
                    (child >= ID_SHELL_TASKBAR && child < ID_SHELL_TASKBAR + SHELL_AREA_COUNT))
                    item->checked = shellItemChecked(appContext, child);
            }
            if (info->hSubMenu && GetMenuItemID(info->hSubMenu, 0) == ID_PANEL_ALPHA)
                item->checked = appContext->settings.preset == PRESET_CUSTOM;
        }
        HWND window = popup->window;
        appContext->transparency.apply(&appContext->transparency, window, getCurrentAlpha(appContext));
        RedrawWindow(window, NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW);
    }
}

static void saveMenuAlpha(int value) {
    BYTE alpha = (BYTE)max(60, min(255, value));
    if (appContext->settings.preset == PRESET_CUSTOM && appContext->settings.customAlpha == alpha) return;
    appContext->settings.preset = PRESET_CUSTOM;
    appContext->settings.customAlpha = alpha;
    appContext->settings.save(&appContext->settings);
    appContext->applyExplorerAutoAll(appContext);
    repaintTrayMenu();
    refreshDashboard();
}

/* Window opacity and the six independent background sliders. */
static boolean isShellAlphaPanel(UINT id) {
    return id >= ID_PANEL_SHELL_ALPHA && id < ID_PANEL_SHELL_ALPHA + SHELL_AREA_COUNT;
}
static boolean isAlphaPanel(UINT id) { return id == ID_PANEL_ALPHA || isShellAlphaPanel(id); }
static int minimumPanelAlpha(UINT id) { return isShellAlphaPanel(id) ? 0 : 60; }
static int currentPanelAlpha(UINT id) {
    return isShellAlphaPanel(id) ? *shellAreaAlpha(appContext, (ShellArea)(id - ID_PANEL_SHELL_ALPHA)) : getCurrentAlpha(appContext);
}

static void savePanelAlpha(UINT id, int value) {
    if (!isShellAlphaPanel(id)) { saveMenuAlpha(value); return; }
    setShellAlpha(appContext, (ShellArea)(id - ID_PANEL_SHELL_ALPHA), value);
    repaintTrayMenu();
}

static void changeMenuAlpha(TrayMenuPopup* popup, int index, POINT point) {
    ScreenToClient(popup->window, &point);
    RECT rect = popup->rows[index];
    int top = rect.top + 60, bottom = rect.bottom - 24;
    UINT id = popup->items[index].wID;
    int range = 255 - minimumPanelAlpha(id);
    if (bottom > top)
        savePanelAlpha(id, 255 - ((point.y - top) * range + (bottom - top) / 2) / (bottom - top));
}

static void startMenuRecording(HWND window, UINT id) {
    if (id == ID_PANEL_SHARE_KEY) {
        if (!activeTrayMenu) return;
        inlineEditorWindow=window; recordingAction=HOTKEY_ACTION_NONE;
        InputShare_recordHotkey(appContext->inputShare,!InputShare_isRecordingHotkey(appContext->inputShare));
        repaintTrayMenu(); return;
    }
    int action = menuRecordingAction(id);
    if (!action || !activeTrayMenu) return;
    if (InputShare_isRecordingHotkey(appContext->inputShare)) InputShare_recordHotkey(appContext->inputShare,FALSE);
    inlineEditorWindow = window;
    recordingAction = recordingAction == action ? HOTKEY_ACTION_NONE : action;
    repaintTrayMenu();
}

static void drawEditableMenuRow(DRAWITEMSTRUCT* draw, UINT id) {
    RECT rect = draw->rcItem;
    HGDIOBJ font = SelectObject(draw->hDC, uiFont);
    SetBkMode(draw->hDC, TRANSPARENT);
    FillRect(draw->hDC, &rect, alphaDarkBrush);
    if (isAlphaPanel(id)) {
        int alpha = currentPanelAlpha(id), minimum = minimumPanelAlpha(id);
        WCHAR value[80];
        if (isShellAlphaPanel(id))
            swprintf(value,80,L"%ls  %d%%",effectiveLanguage(appContext) == LANGUAGE_KOREAN ? L"투명도" : L"Transparency",transparencyPercent((BYTE)alpha));
        else
            swprintf(value,80,L"%ls  %d",effectiveLanguage(appContext) == LANGUAGE_KOREAN ? L"알파" : L"Alpha",alpha);
        RECT title = rect; title.top += 12; title.bottom = title.top + 24;
        SetTextColor(draw->hDC, UI_TEXT);
        DrawTextW(draw->hDC, value, -1, &title, DT_CENTER | DT_SINGLELINE | DT_VCENTER);
        RECT track = {(rect.left + rect.right) / 2 - 3, rect.top + 60,
            (rect.left + rect.right) / 2 + 3, rect.bottom - 24};
        paintTrayCard(draw->hDC, track, UI_BORDER, UI_BORDER);
        int y = track.top + ((255 - alpha) * (track.bottom - track.top)) / (255 - minimum);
        RECT active = track; active.top = y;
        paintTrayCard(draw->hDC, active, UI_ACCENT, UI_ACCENT);
        RECT knob = {track.left - 5, y - 8, track.right + 5, y + 8};
        paintTrayCard(draw->hDC, knob, UI_TEXT, UI_TEXT);
        RECT limit = rect; limit.top += 38; limit.bottom = limit.top + 18;
        SetTextColor(draw->hDC, UI_MUTED);
        DrawTextW(draw->hDC, minimum ? L"255" : L"0%", -1, &limit, DT_CENTER | DT_SINGLELINE);
        limit.top = rect.bottom - 18; limit.bottom = rect.bottom;
        DrawTextW(draw->hDC, minimum ? L"60" : L"100%", -1, &limit, DT_CENTER | DT_SINGLELINE);
    } else if (id == ID_PANEL_SHARE_KEY) {
        InputShareSnapshot share; InputShare_snapshot(appContext->inputShare,&share);
        WCHAR shortcut[128]; shareKeyText(&share,shortcut,128);
        if (draw->itemState & ODS_SELECTED) paintTrayCard(draw->hDC,rect,UI_MENU_HOVER,UI_MENU_HOVER);
        RECT title=rect; title.left+=14; title.top+=8; title.bottom=title.top+20;
        RECT value=title; value.top+=24; value.bottom+=24;
        SetTextColor(draw->hDC,UI_TEXT); DrawTextW(draw->hDC,shareKeyTitle(),-1,&title,DT_SINGLELINE|DT_VCENTER);
        SetTextColor(draw->hDC,share.recordingHotkey ? UI_ACCENT : UI_MUTED);
        DrawTextW(draw->hDC,share.recordingHotkey ? shareKeyPrompt() : shortcut,-1,&value,DT_SINGLELINE|DT_VCENTER);
    } else {
        int action = menuRecordingAction(id);
        WCHAR shortcut[128];
        DWORD modifiers = action == HOTKEY_ACTION_APPLY ? appContext->settings.applyModifiers :
            action == HOTKEY_ACTION_RESTORE ? appContext->settings.restoreModifiers : appContext->settings.adjustModifiers;
        if (draw->itemState & ODS_SELECTED)
            paintTrayCard(draw->hDC, rect, UI_MENU_HOVER, UI_MENU_HOVER);
        RECT title = rect; title.left += 14; title.top += 8; title.bottom = title.top + 20;
        RECT value = title; value.top += 24; value.bottom += 24;
        SetTextColor(draw->hDC, UI_TEXT);
        DrawTextW(draw->hDC, tr(action == HOTKEY_ACTION_APPLY ? STR_HOTKEY_APPLY :
            action == HOTKEY_ACTION_RESTORE ? STR_HOTKEY_RESTORE : STR_HOTKEY_ADJUST), -1, &title, DT_SINGLELINE | DT_VCENTER);
        shortcutToText(modifiers, tr(action == HOTKEY_ACTION_ADJUST ? STR_MOUSE_WHEEL : STR_MIDDLE_CLICK), shortcut, 128);
        SetTextColor(draw->hDC, recordingAction == action ? UI_ACCENT : UI_MUTED);
        DrawTextW(draw->hDC, recordingAction == action ? tr(action == HOTKEY_ACTION_ADJUST ? STR_HOLD_WHEEL : STR_HOLD_MIDDLE) : shortcut,
            -1, &value, DT_SINGLELINE | DT_VCENTER);
    }
    SelectObject(draw->hDC, font);
}

static void finishTrayMenu(UINT command) {
    if (!activeTrayMenu || activeTrayMenu->done) return;
    activeTrayMenu->command = command;
    activeTrayMenu->done = true;
    cancelTrayMenuHover(activeTrayMenu);
    recordingAction = HOTKEY_ACTION_NONE;
    if (InputShare_isRecordingHotkey(appContext->inputShare)) InputShare_recordHotkey(appContext->inputShare,FALSE);
    alphaDragging = false;
}

static void closeTrayMenuChildren(TrayMenuState* state, int level) {
    cancelTrayMenuHover(state);
    while (state->count > level + 1) {
        HWND window = state->popups[--state->count].window;
        if (inlineEditorWindow == window) {
            if (InputShare_isRecordingHotkey(appContext->inputShare)) InputShare_recordHotkey(appContext->inputShare,FALSE);
            inlineEditorWindow = NULL;
            recordingAction = HOTKEY_ACTION_NONE;
            alphaDragging = false;
        }
        DestroyWindow(window);
    }
    if (state->keyboardLevel > level) state->keyboardLevel = max(0, level);
}

static LRESULT CALLBACK trayMenuProc(HWND hwnd, UINT msg, WPARAM w, LPARAM l);

static void measureTrayMenuRow(MENUITEMINFOW* info, HDC dc, int* width, int* height) {
    MenuItemData* item = (MenuItemData*)info->dwItemData;
    SIZE size = {0};
    if (item) GetTextExtentPoint32W(dc, item->text, (int)wcslen(item->text), &size);
    *height = item && item->separator ? 11 : 32;
    *width = size.cx + 80;
    if (isAlphaPanel(info->wID)) { *width = 188; *height = 240; }
    if (isShortcutPanel(info->wID)) { *width = info->wID == ID_PANEL_SHARE_KEY ? 390 : 328; *height = 64; }
}

static int trayMenuBranchWidth(HMENU menu, HDC dc, int depth) {
    if (depth >= TRAY_MENU_LEVELS) return 0;
    int width = 180, childWidth = 0;
    int count = min(TRAY_MENU_ROWS, GetMenuItemCount(menu));
    for (int i = 0; i < count; i++) {
        MENUITEMINFOW info = {0}; info.cbSize = sizeof(info);
        info.fMask = MIIM_DATA | MIIM_SUBMENU | MIIM_ID;
        if (!GetMenuItemInfoW(menu, i, TRUE, &info)) continue;
        int rowWidth, rowHeight;
        measureTrayMenuRow(&info, dc, &rowWidth, &rowHeight);
        width = max(width, rowWidth);
        if (info.hSubMenu) childWidth = max(childWidth, trayMenuBranchWidth(info.hSubMenu, dc, depth + 1));
    }
    return width + max(0, childWidth - TRAY_MENU_JOIN);
}

static boolean openTrayMenuPopup(TrayMenuState* state, HMENU menu, int level, POINT anchor) {
    if (level >= TRAY_MENU_LEVELS) return false;
    closeTrayMenuChildren(state, level - 1);
    TrayMenuPopup* popup = &state->popups[level];
    ZeroMemory(popup, sizeof(*popup));
    popup->state = state; popup->menu = menu; popup->level = level; popup->selected = -1;
    popup->count = min(TRAY_MENU_ROWS, GetMenuItemCount(menu));
    if (popup->count <= 0) return false;
    HDC dc = GetDC(state->owner);
    HGDIOBJ font = SelectObject(dc, uiFont);
    popup->width = 180; popup->height = 4;
    for (int i = 0; i < popup->count; i++) {
        MENUITEMINFOW* info = &popup->items[i];
        info->cbSize = sizeof(*info);
        info->fMask = MIIM_DATA | MIIM_STATE | MIIM_SUBMENU | MIIM_ID | MIIM_FTYPE;
        GetMenuItemInfoW(menu, i, TRUE, info);
        int width, height;
        measureTrayMenuRow(info, dc, &width, &height);
        popup->width = max(popup->width, width);
        popup->rows[i] = (RECT){4, popup->height, 0, popup->height + height};
        popup->height += height;
    }
    int branchWidth = 0;
    if (!level) {
        for (int i = 0; i < popup->count; i++) {
            if (popup->items[i].hSubMenu)
                branchWidth = max(branchWidth, trayMenuBranchWidth(popup->items[i].hSubMenu, dc, 1) - TRAY_MENU_JOIN);
        }
    }
    SelectObject(dc, font); ReleaseDC(state->owner, dc);
    popup->height += 4;
    for (int i = 0; i < popup->count; i++) popup->rows[i].right = popup->width - 4;
    RECT work = state->work;
    RECT placement;
    if (!level) {
        // Keep the initiating icon/cursor outside the menu. Prefer the space
        // above/left when there is not enough room below/right of the click.
        anchor.x += anchor.x + popup->width + 8 <= work.right ? 4 : -popup->width - 8;
        anchor.y += anchor.y + popup->height + 8 <= work.bottom ? 4 : -popup->height - 8;
        placement = clampTrayMenuRect(anchor.x, anchor.y, popup->width, popup->height, work);
        // Reserve room for the widest branch, rather than choosing a new
        // direction at each level and zigzagging across its ancestors.
        popup->openDirection = chooseTrayMenuDirection(placement, work, branchWidth);
    } else {
        TrayMenuPopup* parent = &state->popups[level - 1];
        RECT parentRect; GetWindowRect(parent->window, &parentRect);
        RECT row = parent->rows[parent->selected]; OffsetRect(&row, parentRect.left, parentRect.top);
        placement = placeTrayMenuChild(parentRect, row, popup->width, popup->height,
            work, parent->openDirection, &popup->openDirection);
    }
    popup->window = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | (level ? WS_EX_NOACTIVATE : 0), L"TransparencyContextSurface", L"",
        WS_POPUP, placement.left, placement.top, popup->width, popup->height,
        level ? state->popups[0].window : state->owner, NULL, GetModuleHandle(NULL), popup);
    if (!popup->window) return false;
    state->count = level + 1;
    if (isAlphaPanel(popup->items[0].wID) || isShortcutPanel(popup->items[0].wID))
        inlineEditorWindow = popup->window;
    appContext->transparency.apply(&appContext->transparency, popup->window, getCurrentAlpha(appContext));
    ShowWindow(popup->window, level ? SW_SHOWNOACTIVATE : SW_SHOWNORMAL);
    SetWindowPos(popup->window, HWND_TOPMOST, 0, 0, 0, 0,
        SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    UpdateWindow(popup->window);
    return true;
}

static boolean trayMenuRowEnabled(TrayMenuPopup* popup, int index) {
    if (index < 0 || index >= popup->count) return false;
    MENUITEMINFOW* info = &popup->items[index];
    MenuItemData* item = (MenuItemData*)info->dwItemData;
    return item && !item->separator && !(info->fState & (MFS_DISABLED | MFS_GRAYED));
}

static void selectTrayMenuRow(TrayMenuPopup* popup, int index, boolean openSubmenu) {
    if (!trayMenuRowEnabled(popup, index)) return;
    TrayMenuState* state = popup->state;
    state->keyboardLevel = popup->level;
    if (popup->selected != index) {
        closeTrayMenuChildren(state, popup->level);
        popup->selected = index;
        InvalidateRect(popup->window, NULL, FALSE);
    }
    HMENU submenu = popup->items[index].hSubMenu;
    if (openSubmenu && submenu && state->count == popup->level + 1) {
        GetCursorPos(&popup->submenuOrigin);
        RECT window; GetWindowRect(popup->window, &window);
        POINT anchor = {window.right - 2, window.top + popup->rows[index].top};
        openTrayMenuPopup(state, submenu, popup->level + 1, anchor);
        InvalidateRect(popup->window, NULL, FALSE);
    }
}

static TrayMenuPopup* trayMenuAtPoint(TrayMenuState* state, POINT point, int* index) {
    for (int i = state->count - 1; i >= 0; i--) {
        TrayMenuPopup* popup = &state->popups[i];
        RECT rect; GetWindowRect(popup->window, &rect);
        if (!PtInRect(&rect, point)) continue;
        ScreenToClient(popup->window, &point);
        *index = -1;
        for (int j = 0; j < popup->count; j++)
            if (PtInRect(&popup->rows[j], point)) { *index = j; break; }
        return popup;
    }
    return NULL;
}

static void trayMenuPointer(TrayMenuState* state, UINT message, POINT point) {
    POINT previous = state->lastPointer;
    boolean hadPrevious = state->haveLastPointer;
    state->lastPointer = point;
    state->haveLastPointer = message == WM_MOUSEMOVE;
    if (message != WM_MOUSEMOVE) cancelTrayMenuHover(state);
    if (alphaDragging && inlineEditorWindow) {
        for (int i = 0; i < state->count; i++) {
            TrayMenuPopup* popup = &state->popups[i];
            if (popup->window == inlineEditorWindow) {
                if (message == WM_MOUSEMOVE || message == WM_LBUTTONUP)
                    changeMenuAlpha(popup, 0, point);
                break;
            }
        }
        if (message == WM_LBUTTONUP) alphaDragging = false;
        return;
    }
    int index = -1;
    TrayMenuPopup* popup = trayMenuAtPoint(state, point, &index);
    if (!popup) {
        if (message == WM_LBUTTONDOWN || message == WM_RBUTTONDOWN) finishTrayMenu(0);
        return;
    }
    if (!trayMenuRowEnabled(popup, index)) return;
    if (message == WM_MOUSEMOVE && hadPrevious && popup->selected != index &&
        state->count > popup->level + 1) {
        TrayMenuPopup* child = &state->popups[popup->level + 1];
        RECT childRect; GetWindowRect(child->window, &childRect);
        if (trayMenuAimContains(popup->submenuOrigin, previous, point, childRect, child->openDirection)) {
            if (!state->hoverPending || state->hoverLevel != popup->level) {
                state->hoverPending = true;
                state->hoverLevel = popup->level;
                state->hoverDeadline = GetTickCount() + TRAY_MENU_AIM_DELAY;
                SetTimer(state->popups[0].window, TRAY_MENU_HOVER_TIMER, 25, NULL);
            }
            return;
        }
    }
    cancelTrayMenuHover(state);
    if (message == WM_MOUSEMOVE && popup->selected == index && state->count > popup->level + 1)
        popup->submenuOrigin = point;
    selectTrayMenuRow(popup, index, true);
    UINT id = popup->items[index].wID;
    if (isAlphaPanel(id) && message == WM_LBUTTONDOWN) {
        inlineEditorWindow = popup->window;
        alphaDragging = true;
        changeMenuAlpha(popup, index, point);
    } else if (message == WM_LBUTTONUP || message == WM_RBUTTONUP) {
        if (isShortcutPanel(id)) startMenuRecording(popup->window, id);
        else if (!isAlphaPanel(id) && !popup->items[index].hSubMenu) finishTrayMenu(id);
    }
}

static void trayMenuKey(TrayMenuState* state, UINT key) {
    cancelTrayMenuHover(state);
    state->haveLastPointer = false;
    TrayMenuPopup* popup = &state->popups[state->keyboardLevel];
    if (key == VK_ESCAPE) {
        if (InputShare_isRecordingHotkey(appContext->inputShare)) { InputShare_recordHotkey(appContext->inputShare,FALSE); repaintTrayMenu(); }
        else if (recordingAction) { recordingAction = HOTKEY_ACTION_NONE; repaintTrayMenu(); }
        else if (state->count > 1) closeTrayMenuChildren(state, state->count - 2);
        else finishTrayMenu(0);
        return;
    }
    if (recordingAction || InputShare_isRecordingHotkey(appContext->inputShare)) return;
    if (isAlphaPanel(popup->items[0].wID) && (key == VK_UP || key == VK_DOWN || key == VK_HOME || key == VK_END)) {
        UINT id = popup->items[0].wID;
        int alpha = currentPanelAlpha(id);
        savePanelAlpha(id, key == VK_HOME ? 255 : key == VK_END ? minimumPanelAlpha(id) : alpha + (key == VK_UP ? 1 : -1));
    } else if (key == VK_UP || key == VK_DOWN || key == VK_HOME || key == VK_END) {
        int index = key == VK_HOME ? -1 : key == VK_END ? 0 : popup->selected;
        int direction = (key == VK_UP || key == VK_END) ? -1 : 1;
        for (int i = 0; i < popup->count; i++) {
            index = (index + direction + popup->count) % popup->count;
            if (trayMenuRowEnabled(popup, index)) { selectTrayMenuRow(popup, index, false); break; }
        }
    } else if (key == VK_LEFT) {
        if (state->keyboardLevel > 0) closeTrayMenuChildren(state, state->keyboardLevel - 1);
    } else if (key == VK_RETURN || key == VK_SPACE || key == VK_RIGHT) {
        if (!trayMenuRowEnabled(popup, popup->selected)) return;
        MENUITEMINFOW* item = &popup->items[popup->selected];
        if (item->hSubMenu) {
            selectTrayMenuRow(popup, popup->selected, true);
            state->keyboardLevel = min(popup->level + 1, state->count - 1);
            TrayMenuPopup* child = &state->popups[state->keyboardLevel];
            for (int i = 0; i < child->count; i++)
                if (trayMenuRowEnabled(child, i)) { selectTrayMenuRow(child, i, false); break; }
        } else if (key != VK_RIGHT) {
            if (isShortcutPanel(item->wID)) startMenuRecording(popup->window, item->wID);
            else if (!isAlphaPanel(item->wID)) finishTrayMenu(item->wID);
        }
    }
}

static LRESULT CALLBACK trayMenuProc(HWND hwnd, UINT msg, WPARAM w, LPARAM l) {
    TrayMenuPopup* popup = (TrayMenuPopup*)GetWindowLongPtr(hwnd, GWLP_USERDATA);
    if (msg == WM_NCCREATE) {
        popup = (TrayMenuPopup*)((CREATESTRUCT*)l)->lpCreateParams;
        SetWindowLongPtr(hwnd, GWLP_USERDATA, (LONG_PTR)popup);
    }
    if (!popup) return DefWindowProc(hwnd, msg, w, l);
    TrayMenuState* state = popup->state;
    switch (msg) {
        case WM_MOUSEACTIVATE: return popup->level ? MA_NOACTIVATE : MA_ACTIVATE;
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: {
            PAINTSTRUCT paint; HDC dc = BeginPaint(hwnd, &paint);
            RECT bounds; GetClientRect(hwnd, &bounds);
            fillUiRect(dc, &bounds, UI_MENU_BG);
            COLORREF oldColor = SetDCBrushColor(dc, UI_BORDER);
            FrameRect(dc, &bounds, (HBRUSH)GetStockObject(DC_BRUSH));
            SetDCBrushColor(dc, oldColor);
            for (int i = 0; i < popup->count; i++) {
                DRAWITEMSTRUCT draw = {0}; draw.hDC = dc; draw.rcItem = popup->rows[i];
                draw.itemState = i == popup->selected ? ODS_SELECTED : 0;
                if (popup->items[i].fState & (MFS_DISABLED | MFS_GRAYED)) draw.itemState |= ODS_DISABLED;
                UINT id = popup->items[i].wID;
                if (isAlphaPanel(id) || isShortcutPanel(id)) drawEditableMenuRow(&draw, id);
                else if (popup->items[i].dwItemData) {
                    int direction = popup->openDirection;
                    if (i == popup->selected && state->count > popup->level + 1)
                        direction = state->popups[popup->level + 1].openDirection;
                    drawTrayMenuItem(&draw, (MenuItemData*)popup->items[i].dwItemData, direction);
                }
            }
            EndPaint(hwnd, &paint); return 0;
        }
        case WM_MOUSEMOVE:
        case WM_LBUTTONDOWN:
        case WM_LBUTTONUP:
        case WM_RBUTTONDOWN:
        case WM_RBUTTONUP: {
            POINT point = {(short)LOWORD(l), (short)HIWORD(l)}; ClientToScreen(hwnd, &point);
            if (!state->done) trayMenuPointer(state, msg, point);
            return 0;
        }
        case WM_MBUTTONDOWN:
        case WM_MOUSEWHEEL:
            if (recordingAction && ((msg == WM_MOUSEWHEEL) == (recordingAction == HOTKEY_ACTION_ADJUST))) {
                SendMessage(state->owner, WM_TRAY_RECORD, getCurrentModifiers(appContext), recordingAction);
            }
            return 0;
        case WM_KEYDOWN: trayMenuKey(state, (UINT)w); return 0;
        case WM_TIMER:
            if (w == TRAY_MENU_HOVER_TIMER && state->hoverPending &&
                (LONG)(GetTickCount() - state->hoverDeadline) >= 0) {
                POINT point; GetCursorPos(&point);
                int index = -1, level = state->hoverLevel;
                TrayMenuPopup* hovered = trayMenuAtPoint(state, point, &index);
                cancelTrayMenuHover(state);
                if (hovered && hovered->level == level && trayMenuRowEnabled(hovered, index))
                    selectTrayMenuRow(hovered, index, true);
            }
            return 0;
        case WM_SYSKEYDOWN:
            if (w == VK_F4 || (!recordingAction && w == VK_MENU)) finishTrayMenu(0);
            return 0;
        case WM_ACTIVATE:
            if (!popup->level && LOWORD(w) == WA_INACTIVE && !isOwnTrayMenu((HWND)l)) finishTrayMenu(0);
            return 0;
        case WM_CAPTURECHANGED:
            if (!popup->level && !state->done && (HWND)l != hwnd) finishTrayMenu(0);
            return 0;
        case WM_CANCELMODE:
        case WM_CLOSE: finishTrayMenu(0); return 0;
        case WM_NCDESTROY:
            appContext->tracker.remove(&appContext->tracker, hwnd);
            SetWindowLongPtr(hwnd, GWLP_USERDATA, 0);
            break;
    }
    return DefWindowProc(hwnd, msg, w, l);
}

static UINT trackTrayContextMenu(HMENU menu, POINT point, HWND owner) {
    if (activeTrayMenu) { finishTrayMenu(0); return 0; }
    WNDCLASSW wc = {0}; wc.lpfnWndProc = trayMenuProc;
    wc.hInstance = GetModuleHandle(NULL); wc.lpszClassName = L"TransparencyContextSurface";
    wc.hCursor = LoadCursor(NULL, IDC_ARROW); RegisterClassW(&wc);
    TrayMenuState state = {0}; state.owner = owner;
    MONITORINFO monitor = {0}; monitor.cbSize = sizeof(monitor);
    if (GetMonitorInfo(MonitorFromPoint(point, MONITOR_DEFAULTTONEAREST), &monitor)) state.work = monitor.rcWork;
    else SystemParametersInfo(SPI_GETWORKAREA, 0, &state.work, 0);
    activeTrayMenu = &state;
    if (openTrayMenuPopup(&state, menu, 0, point)) {
        HWND root = state.popups[0].window;
        SetForegroundWindow(root); SetFocus(root); SetCapture(root);
        if (GetCapture() != root) finishTrayMenu(0);
        MSG message;
        while (!state.done) {
            int result = GetMessage(&message, NULL, 0, 0);
            if (result <= 0) {
                finishTrayMenu(0);
                if (!result) PostQuitMessage((int)message.wParam);
                break;
            }
            TranslateMessage(&message); DispatchMessage(&message);
        }
    }
    state.done = true;
    if (state.count && GetCapture() == state.popups[0].window) ReleaseCapture();
    closeTrayMenuChildren(&state, -1);
    inlineEditorWindow = NULL; recordingAction = HOTKEY_ACTION_NONE; alphaDragging = false;
    activeTrayMenu = NULL;
    return state.command;
}
