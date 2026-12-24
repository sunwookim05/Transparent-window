/* Private App implementation; included only by App.c in dependency order. */
typedef enum {
    STR_APP_NAME,
    STR_LICENSE,
    STR_SETTING,
    STR_EXPLORER_AUTO,
    STR_POPUP_TRANSPARENCY,
    STR_RUN_AT_STARTUP,
    STR_HOTKEYS,
    STR_LANGUAGE,
    STR_LANGUAGE_SYSTEM,
    STR_LANGUAGE_ENGLISH,
    STR_LANGUAGE_KOREAN,
    STR_OPEN_INSTALL_FOLDER,
    STR_RESET_SETTINGS,
    STR_UNINSTALL,
    STR_PRESET,
    STR_PRESET_SOLID,
    STR_PRESET_SOFT,
    STR_PRESET_GLASS,
    STR_PRESET_GHOST,
    STR_CUSTOM_ALPHA,
    STR_CHECK_FOR_UPDATES,
    STR_OPEN_LOG,
    STR_DEVELOPED_BY,
    STR_EXIT,
    STR_ALREADY_CURRENT,
    STR_UPDATE_FAILED,
    STR_UPDATE_SKIPPED,
    STR_ALPHA_VALUE,
    STR_OK,
    STR_CANCEL,
    STR_ALPHA_RANGE,
    STR_CONFIRM_TITLE,
    STR_CONFIRM_QUESTION,
    STR_YES,
    STR_NO,
    STR_UNINSTALL_FAILED,
    STR_HOTKEY_APPLY,
    STR_HOTKEY_RESTORE,
    STR_HOTKEY_ADJUST,
    STR_RECORD,
    STR_HOLD_MIDDLE,
    STR_HOLD_WHEEL,
    STR_HOTKEY_CONFLICT,
    STR_HOTKEY_LIMIT,
    STR_MIDDLE_CLICK,
    STR_MOUSE_WHEEL,
    STR_NONE,
    STR_SHELL,
    STR_SHELL_TASKBAR,
    STR_SHELL_START,
    STR_SHELL_NOTIFICATIONS,
    STR_SHELL_CLEAR,
    STR_SHELL_TRAY, STR_SHELL_QUICK_SETTINGS, STR_SHELL_MEDIA, STR_SHELL_ENABLED, STR_GAME_PROTECTION
} StringId;

static LanguageMode effectiveLanguage(App* self) {
    LANGID lang;

    if (self && self->settings.language != LANGUAGE_SYSTEM)
        return self->settings.language;

    lang = GetUserDefaultUILanguage();
    return PRIMARYLANGID(lang) == LANG_KOREAN ? LANGUAGE_KOREAN : LANGUAGE_ENGLISH;
}

static const WCHAR* textFor(LanguageMode language, StringId id) {
    boolean ko = language == LANGUAGE_KOREAN;

    switch (id) {
        case STR_APP_NAME: return L"System Transparency";
        case STR_LICENSE: return ko ? L"MIT 라이선스" : L"Licensed under MIT";
        case STR_SETTING: return ko ? L"설정" : L"Setting";
        case STR_EXPLORER_AUTO: return ko ? L"Explorer 자동 투명화" : L"Explorer Auto Transparency";
        case STR_POPUP_TRANSPARENCY: return ko ? L"팝업 메뉴 투명화" : L"Popup Menu Transparency";
        case STR_RUN_AT_STARTUP: return ko ? L"시작 시 실행" : L"Run at Startup";
        case STR_HOTKEYS: return ko ? L"단축키" : L"Hotkeys";
        case STR_LANGUAGE: return ko ? L"언어" : L"Language";
        case STR_LANGUAGE_SYSTEM: return ko ? L"시스템 기본값" : L"System default";
        case STR_LANGUAGE_ENGLISH: return L"English";
        case STR_LANGUAGE_KOREAN: return L"한국어";
        case STR_OPEN_INSTALL_FOLDER: return ko ? L"설치 폴더 열기" : L"Open Install Folder";
        case STR_RESET_SETTINGS: return ko ? L"설정 초기화" : L"Reset Settings";
        case STR_UNINSTALL: return ko ? L"제거" : L"Uninstall";
        case STR_PRESET: return ko ? L"프리셋" : L"Preset";
        case STR_PRESET_SOLID: return ko ? L"불투명" : L"Solid";
        case STR_PRESET_SOFT: return ko ? L"부드럽게" : L"Soft";
        case STR_PRESET_GLASS: return ko ? L"유리" : L"Glass";
        case STR_PRESET_GHOST: return ko ? L"희미하게" : L"Ghost";
        case STR_CUSTOM_ALPHA: return ko ? L"사용자 지정 투명도" : L"Custom Alpha";
        case STR_CHECK_FOR_UPDATES: return ko ? L"업데이트 확인" : L"Check for Updates";
        case STR_OPEN_LOG: return ko ? L"로그 열기" : L"Open Log";
        case STR_DEVELOPED_BY: return ko ? L"sunwookim05 제작" : L"Developed by sunwookim05";
        case STR_EXIT: return ko ? L"종료" : L"Exit";
        case STR_ALREADY_CURRENT: return ko ? L"최신 버전입니다." : L"Already up to date.";
        case STR_UPDATE_FAILED: return ko ? L"업데이트 실패. 로그를 확인하세요." : L"Update failed. See log.";
        case STR_UPDATE_SKIPPED: return ko ? L"업데이트를 건너뛰었습니다." : L"Update skipped.";
        case STR_ALPHA_VALUE: return ko ? L"값" : L"Value";
        case STR_OK: return ko ? L"확인" : L"OK";
        case STR_CANCEL: return ko ? L"취소" : L"Cancel";
        case STR_ALPHA_RANGE: return ko ? L"60에서 255 사이 값을 입력하세요." : L"Enter a value between 60 and 255.";
        case STR_CONFIRM_TITLE: return ko ? L"System Transparency 제거" : L"Uninstall System Transparency";
        case STR_CONFIRM_QUESTION: return ko ? L"정말 제거할까요?" : L"Are you sure?";
        case STR_YES: return ko ? L"예" : L"Yes";
        case STR_NO: return ko ? L"아니요" : L"No";
        case STR_UNINSTALL_FAILED: return ko ? L"제거 작업을 만들지 못했습니다." : L"Failed to create uninstall task.";
        case STR_HOTKEY_APPLY: return ko ? L"프리셋 적용" : L"Apply preset";
        case STR_HOTKEY_RESTORE: return ko ? L"불투명하게 복원" : L"Restore opacity";
        case STR_HOTKEY_ADJUST: return ko ? L"투명도 조절" : L"Adjust opacity";
        case STR_RECORD: return ko ? L"녹화" : L"Record";
        case STR_HOLD_MIDDLE: return ko ? L"키를 누른 채 중간 클릭..." : L"Hold keys, then middle click...";
        case STR_HOLD_WHEEL: return ko ? L"키를 누른 채 휠 사용..." : L"Hold keys, then use mouse wheel...";
        case STR_HOTKEY_CONFLICT: return ko ? L"프리셋 적용과 불투명 복원은 같은 중간 클릭 단축키를 사용할 수 없습니다." : L"Apply preset and Restore opacity cannot use the same middle-click shortcut.";
        case STR_HOTKEY_LIMIT: return ko ? L"보조 키는 최대 4개까지 사용할 수 있습니다." : L"Use up to 4 modifier keys.";
        case STR_MIDDLE_CLICK: return ko ? L"중간 클릭" : L"Middle Click";
        case STR_MOUSE_WHEEL: return ko ? L"마우스 휠" : L"Mouse Wheel";
        case STR_NONE: return ko ? L"없음" : L"None";
        case STR_SHELL: return ko ? L"시스템 배경 투명도" : L"System Backgrounds";
        case STR_SHELL_TASKBAR: return ko ? L"작업표시줄" : L"Taskbar";
        case STR_SHELL_START: return ko ? L"시작 메뉴 / 검색" : L"Start / Search";
        case STR_SHELL_NOTIFICATIONS: return ko ? L"알림 센터 / 달력" : L"Notifications / Calendar";
        case STR_SHELL_TRAY: return ko ? L"숨겨진 트레이 아이콘" : L"Hidden Tray Icons";
        case STR_SHELL_QUICK_SETTINGS: return ko ? L"빠른 설정" : L"Quick Settings";
        case STR_SHELL_MEDIA: return ko ? L"미디어 카드" : L"Media Card";
        case STR_SHELL_ENABLED: return ko ? L"투명화 사용" : L"Enable Transparency";
        case STR_SHELL_CLEAR: return ko ? L"완전 투명" : L"Clear";
        case STR_GAME_PROTECTION: return ko ? L"게임 자동 보호" : L"Automatically protect games";
    }

    return L"";
}

static const WCHAR* tr(StringId id) {
    return textFor(effectiveLanguage(appContext), id);
}

static void ensureUiResources(void) {
    if (!alphaDarkBrush)
        alphaDarkBrush = CreateSolidBrush(UI_BG);
    if (!alphaEditBrush)
        alphaEditBrush = CreateSolidBrush(UI_PANEL);
    if (!uiFont)
        uiFont = CreateFontW(-13, 0, 0, 0, FW_NORMAL, false, false, false, DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
}

static BOOL CALLBACK applyDialogFontProc(HWND child, LPARAM lParam) {
    SendMessageW(child, WM_SETFONT, (WPARAM)lParam, true);
    return true;
}

static void polishDialog(HWND hwnd) {
    BOOL dark = true;

    ensureUiResources();
    DwmSetWindowAttribute(hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof(dark));
    DwmSetWindowAttribute(hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE_OLD, &dark, sizeof(dark));

    if (uiFont) {
        SendMessageW(hwnd, WM_SETFONT, (WPARAM)uiFont, true);
        EnumChildWindows(hwnd, applyDialogFontProc, (LPARAM)uiFont);
    }
}

static void centerWindow(HWND window) {
    RECT rect;
    RECT work;
    POINT point;
    HMONITOR monitor;
    MONITORINFO info;
    int width;
    int height;
    int x;
    int y;

    GetWindowRect(window, &rect);
    width = rect.right - rect.left;
    height = rect.bottom - rect.top;

    GetCursorPos(&point);
    monitor = MonitorFromPoint(point, MONITOR_DEFAULTTONEAREST);
    info.cbSize = sizeof(info);

    if (GetMonitorInfoA(monitor, &info))
        work = info.rcWork;
    else
        SystemParametersInfoA(SPI_GETWORKAREA, 0, &work, 0);

    x = work.left + ((work.right - work.left) - width) / 2;
    y = work.top + ((work.bottom - work.top) - height) / 2;

    SetWindowPos(window, null, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

static void fillUiRect(HDC dc, const RECT* rect, COLORREF color) {
    COLORREF oldColor = SetDCBrushColor(dc, color);
    FillRect(dc, rect, (HBRUSH)GetStockObject(DC_BRUSH));
    SetDCBrushColor(dc, oldColor);
}

static void drawUiShape(HDC dc, RECT rect, COLORREF fill, COLORREF border, int corner, boolean ellipse) {
    HGDIOBJ oldBrush = SelectObject(dc, GetStockObject(DC_BRUSH));
    HGDIOBJ oldPen = SelectObject(dc, GetStockObject(DC_PEN));
    COLORREF oldFill = SetDCBrushColor(dc, fill);
    COLORREF oldBorder = SetDCPenColor(dc, border);
    if (ellipse) Ellipse(dc, rect.left, rect.top, rect.right, rect.bottom);
    else RoundRect(dc, rect.left, rect.top, rect.right, rect.bottom, corner, corner);
    SetDCBrushColor(dc, oldFill);
    SetDCPenColor(dc, oldBorder);
    SelectObject(dc, oldPen);
    SelectObject(dc, oldBrush);
}

static void drawDarkButton(DRAWITEMSTRUCT* draw, const WCHAR* label, boolean accent) {
    RECT textRect = draw->rcItem;
    COLORREF background = (draw->itemState & ODS_SELECTED) ? UI_PANEL_HOVER : UI_PANEL;
    COLORREF border = accent ? UI_ACCENT : UI_BORDER;

    FillRect(draw->hDC, &draw->rcItem,
        alphaDarkBrush);

    drawUiShape(draw->hDC, draw->rcItem, background, border, 8, false);

    SetBkMode(draw->hDC, TRANSPARENT);
    SetTextColor(draw->hDC, UI_TEXT);
    InflateRect(&textRect, -8, 0);
    DrawTextW(draw->hDC, label, -1, &textRect, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
}

static void modifiersToText(DWORD modifiers, WCHAR* out, size_t outSize) {
    out[0] = '\0';

    if (modifiers & HOTKEY_MOD_CTRL) lstrcatW(out, L"Ctrl + ");
    if (modifiers & HOTKEY_MOD_ALT) lstrcatW(out, L"Alt + ");
    if (modifiers & HOTKEY_MOD_SHIFT) lstrcatW(out, L"Shift + ");
    if (modifiers & HOTKEY_MOD_WIN) lstrcatW(out, L"Win + ");

    if (out[0] == '\0')
        lstrcpynW(out, tr(STR_NONE), (int)outSize);
    else
        out[wcslen(out) - 3] = '\0';
}

static int transparencyPercent(BYTE alpha) { return ((255-(int)alpha)*100+127)/255; }

static void shortcutToText(DWORD modifiers, const WCHAR* action, WCHAR* out, size_t outSize) {
    WCHAR modText[96];
    modifiersToText(modifiers, modText, sizeof(modText) / sizeof(modText[0]));
    swprintf(out, outSize, L"%s + %s", modText, action);
}

static void showStatusMenu(HWND owner, POINT point, const WCHAR* message) {
    HMENU menu = CreatePopupMenu();
    HBRUSH menuBrush = CreateSolidBrush(UI_MENU_BG);
    MENUINFO menuInfo = {0};

    ensureUiResources();
    resetMenuItems();

    menuInfo.cbSize = sizeof(menuInfo);
    menuInfo.fMask = MIM_BACKGROUND;
    menuInfo.hbrBack = menuBrush;
    SetMenuInfo(menu, &menuInfo);

    appendDarkMenu(menu, MF_STRING | MF_DISABLED, 0, message, false, false);

    statusMenuOpen = true;
    SetTimer(owner, TRAY_STATUS_TIMER_ID, 3000, null);
    TrackPopupMenu(menu, TPM_NONOTIFY, point.x, point.y, 0, owner, null);
    KillTimer(owner, TRAY_STATUS_TIMER_ID);
    statusMenuOpen = false;

    DestroyMenu(menu);
    DeleteObject(menuBrush);
}

static void drawTrayMenuItem(DRAWITEMSTRUCT* draw, MenuItemData* item, int submenuDirection) {
    RECT rect = draw->rcItem;
    RECT fillRect = rect;
    RECT textRect = rect;
    HGDIOBJ oldFont = null;
    boolean selected = (draw->itemState & ODS_SELECTED) ? true : false;
    boolean disabled = (draw->itemState & ODS_DISABLED) ? true : false;

    if (uiFont)
        oldFont = SelectObject(draw->hDC, uiFont);

    fillUiRect(draw->hDC, &rect, UI_MENU_BG);

    if (item->separator) {
        RECT line = rect;
        line.left += 14;
        line.right -= 14;
        line.top += (line.bottom - line.top) / 2;
        line.bottom = line.top + 1;
        fillUiRect(draw->hDC, &line, UI_BORDER);
        if (oldFont)
            SelectObject(draw->hDC, oldFont);
        return;
    }

    if (selected && !disabled) {
        InflateRect(&fillRect, -5, -3);
        drawUiShape(draw->hDC, fillRect, UI_MENU_HOVER, UI_MENU_HOVER, 8, false);
    }

    if (item->checked) {
        RECT mark = rect;
        mark.left += 11;
        mark.right = mark.left + 12;
        mark.top += 10;
        mark.bottom = mark.top + 12;

        drawUiShape(draw->hDC, mark, UI_ACCENT, UI_ACCENT, 0, true);
    }

    SetBkMode(draw->hDC, TRANSPARENT);
    SetTextColor(draw->hDC, disabled ? UI_MUTED : UI_MENU_TEXT);

    textRect.left += 34;
    textRect.right -= item->submenu ? 28 : 14;
    DrawTextW(draw->hDC, item->text, -1, &textRect, DT_SINGLELINE | DT_VCENTER | DT_LEFT | DT_END_ELLIPSIS);

    if (item->submenu) {
        RECT arrowRect = rect;
        arrowRect.left = arrowRect.right - 22;
        arrowRect.right -= 8;
        SetTextColor(draw->hDC, UI_MUTED);
        DrawTextW(draw->hDC, submenuDirection < 0 ? L"<" : L">", -1, &arrowRect, DT_SINGLELINE | DT_VCENTER | DT_CENTER);
    }

    if (oldFont)
        SelectObject(draw->hDC, oldFont);
}

static void paintTrayCard(HDC dc, RECT rect, COLORREF fill, COLORREF border) {
    drawUiShape(dc, rect, fill, border, 14, false);
}
