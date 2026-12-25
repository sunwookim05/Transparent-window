#include <windows.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <wctype.h>
#include <commctrl.h>
#include <sddl.h>
#include <shlobj.h>
#include <shlwapi.h>

#include "App.h"
#include "Installer.h"
#include "ShellTapProtocol.h"
#include "Updater.h"


#define WM_TRAY (WM_USER + 1)
#define WM_TRAY_RECORD (WM_USER + 3)
#define WM_OPEN_TRAY_MENU (WM_APP + 20)
#define ID_TRAY_HINT 1302
#define ID_TRAY_ALPHA_TITLE 1303
#define ID_TRAY_HOTKEY_TITLE 1304
#define ID_TRAY_ROW_TITLE 1310
#define ID_TRAY_BACK 1322
#define TRAY_ID 1
#define TRAY_RETRY_TIMER_ID 100
#define TRAY_STATUS_TIMER_ID 101
#define ID_PANEL_ALPHA 1400
#define ID_PANEL_APPLY 1401
#define ID_PANEL_RESTORE 1402
#define ID_PANEL_ADJUST 1403
#define ID_PANEL_SHELL_ALPHA 1404
#define ID_PANEL_SHARE_KEY 1420
#define ID_SHARE_EDGES 1421
#define ID_SHARE_DASHBOARD 1422
#define ID_CLIPBOARD_BASE 1800
#define ID_AUDIO_MAIN_BASE 1850
#define ID_AUDIO_BASE 1900

#define ID_SETTING_EXPLORER  10
#define ID_SETTING_STARTUP   11
#define ID_SETTING_HOTKEYS   12
#define ID_SETTING_FOLDER    13
#define ID_SETTING_RESET     14
#define ID_SETTING_UNINSTALL 15
#define ID_SETTING_LANGUAGE  16
#define ID_SETTING_POPUPS    17
#define ID_DASHBOARD         18
#define ID_SETTING_GAME_PROTECTION 19

#define ID_PRESET_SOLID     20
#define ID_PRESET_SOFT      21
#define ID_PRESET_GLASS     22
#define ID_PRESET_GHOST     23
#define ID_PRESET_CUSTOM    24

#define ID_UPDATE_CHECK     30
#define ID_LOG_OPEN         31

#define ID_LANG_SYSTEM      40
#define ID_LANG_ENGLISH     41
#define ID_LANG_KOREAN      42

#define ID_SHELL_TASKBAR 50
#define ID_SHELL_PRESET_BASE 1600
#define ID_SHELL_PRESET_STRIDE 16

#define ID_ALPHA_EDIT       1001
#define ID_ALPHA_SLIDER     1002
#define ID_ALPHA_OK         1003
#define ID_ALPHA_CANCEL     1004
#define ID_CONFIRM_YES      1101
#define ID_CONFIRM_NO       1102
#define ID_HOTKEY_APPLY_LABEL    1201
#define ID_HOTKEY_RESTORE_LABEL  1202
#define ID_HOTKEY_ADJUST_LABEL   1203
#define ID_HOTKEY_APPLY_RECORD   1211
#define ID_HOTKEY_RESTORE_RECORD 1212
#define ID_HOTKEY_ADJUST_RECORD  1213
#define ID_HOTKEY_OK             1221
#define ID_HOTKEY_CANCEL         1222

#define HOTKEY_ACTION_NONE    0
#define HOTKEY_ACTION_APPLY   1
#define HOTKEY_ACTION_RESTORE 2
#define HOTKEY_ACTION_ADJUST  3

#ifndef DWMWA_USE_IMMERSIVE_DARK_MODE
#define DWMWA_USE_IMMERSIVE_DARK_MODE 20
#endif
#define DWMWA_USE_IMMERSIVE_DARK_MODE_OLD 19

#define UI_BG RGB(18, 18, 20)
#define UI_PANEL RGB(30, 30, 34)
#define UI_PANEL_HOVER RGB(42, 42, 48)
#define UI_BORDER RGB(64, 64, 72)
#define UI_TEXT RGB(242, 242, 246)
#define UI_MUTED RGB(170, 170, 178)
#define UI_ACCENT RGB(94, 174, 255)
#define UI_MENU_BG RGB(22, 22, 25)
#define UI_MENU_HOVER RGB(44, 44, 50)
#define UI_MENU_TEXT RGB(238, 238, 242)

static App* appContext = null;
static HBRUSH alphaDarkBrush = null;
static HBRUSH alphaEditBrush = null;
static HFONT uiFont = null;
static boolean confirmDialogOk = false;
static BYTE confirmDialogAlpha = ALPHA_OPAQUE;
static boolean statusMenuOpen = false;


static HWND inlineEditorWindow = null;
static int recordingAction = HOTKEY_ACTION_NONE;
static boolean alphaDragging = false;
static DWORD recordedModifierKeys = 0;
static boolean recordingMiddlePressed = false;
static boolean trayMenuPending = false;
static POINT trayMenuPoint;
static void refreshDashboard(void);


typedef struct {
    WCHAR text[160];
    boolean checked;
    boolean submenu;
    boolean separator;
    UINT id;
} MenuItemData;

static MenuItemData menuItems[192];
static int menuItemCount = 0;

static void resetMenuItems(void) {
    menuItemCount = 0;
}

static MenuItemData* newMenuItem(const WCHAR* text, boolean checked, boolean submenu, boolean separator) {
    MenuItemData* item;

    if (menuItemCount >= (int)(sizeof(menuItems)/sizeof(menuItems[0])))
        return null;

    item = &menuItems[menuItemCount++];
    lstrcpynW(item->text, text, sizeof(item->text) / sizeof(item->text[0]));
    item->checked = checked;
    item->submenu = submenu;
    item->separator = separator;
    item->id = 0;
    return item;
}

static void appendDarkMenu(HMENU menu, UINT flags, UINT_PTR id, const WCHAR* text, boolean checked, boolean submenu) {
    MenuItemData* item = newMenuItem(text, checked, submenu, false);
    if (item) item->id = submenu ? 0 : (UINT)id;
    AppendMenuW(menu, flags | MF_OWNERDRAW, id, (LPCWSTR)item);
}

static void appendDarkSeparator(HMENU menu) {
    AppendMenuW(menu, MF_OWNERDRAW | MF_DISABLED, 0, (LPCWSTR)newMenuItem(L"", false, false, true));
}

/* Private modules share this translation unit and remain accessible to the
 * existing include-based regression tests without exporting internal APIs. */
#include "AppUi.inc"
#include "AppTrayIcon.inc"
#include "AppShell.inc"
#include "AppDialogs.inc"
#include "AppActions.inc"
#include "AppGameProtection.inc"
#include "AppWindows.inc"
#include "ShareHotkeyUi.inc"

static DWORD getCurrentModifiers(App* self);
#include "TrayMenu.inc"
#include "AppInput.inc"
#include "Dashboard.inc"

static LRESULT CALLBACK trayWindowProc(HWND hwnd, UINT msg, WPARAM w, LPARAM l) {
    App* self = appContext;
    MEASUREITEMSTRUCT* measure;
    DRAWITEMSTRUCT* draw;
    MenuItemData* item;
    SIZE size;

    if (!self)
        return DefWindowProc(hwnd, msg, w, l);

    if (msg == WM_INPUT) {
        InputShare_rawInput(self->inputShare,(HRAWINPUT)l);
        return DefWindowProc(hwnd,msg,w,l);
    }
    if (msg == WM_DASHBOARD_OPEN) { showDashboard(self,(int)w); return 0; }
    if (msg == WM_GAME_CATALOG_CHANGED) { restoreProtectedGameWindows(self); return 0; }
    if (msg == WM_SHARE_CHANGED) {
        InputShare_flushSettings(self->inputShare);
        InputShareSnapshot share; InputShare_snapshot(self->inputShare,&share);
        if (share.pendingApproval) showDashboard(self,1);
        else refreshDashboard();
        repaintTrayMenu();
        updateShareTrayTooltip(self,FALSE);
        return 0;
    }
    if (msg == WM_TRAY && isTrayDashboard(self,l)) {
        PostMessageW(hwnd,WM_DASHBOARD_OPEN,0,0); return 0;
    }


    if (msg == WM_TRAY_RECORD && recordingAction) {
        DWORD modifiers = (DWORD)w;
        int action = recordingAction;
        if (!modifiers || action != (int)l || countHotkeyModifiers(modifiers) > HOTKEY_MAX_MODIFIERS) return 0;
        if ((action == HOTKEY_ACTION_APPLY && modifiers == self->settings.restoreModifiers) ||
            (action == HOTKEY_ACTION_RESTORE && modifiers == self->settings.applyModifiers)) {
            MessageBeep(MB_ICONWARNING);
            return 0;
        }
        if (action == HOTKEY_ACTION_APPLY) self->settings.applyModifiers = modifiers;
        if (action == HOTKEY_ACTION_RESTORE) self->settings.restoreModifiers = modifiers;
        if (action == HOTKEY_ACTION_ADJUST) self->settings.adjustModifiers = modifiers;
        self->settings.save(&self->settings);
        recordingAction = HOTKEY_ACTION_NONE;
        repaintTrayMenu();
        refreshDashboard();
        return 0;
    }

    if (msg == WM_MEASUREITEM) {
        measure = (MEASUREITEMSTRUCT*)l;
        item = (MenuItemData*)measure->itemData;

        if (measure->CtlType == ODT_MENU && item) {
            HDC dc = GetDC(hwnd);
            HGDIOBJ oldFont = null;

            ensureUiResources();
            if (uiFont)
                oldFont = SelectObject(dc, uiFont);
            GetTextExtentPoint32W(dc, item->text, (int)wcslen(item->text), &size);
            if (oldFont)
                SelectObject(dc, oldFont);
            ReleaseDC(hwnd, dc);

            measure->itemWidth = item->separator ? 180 : size.cx + 72;
            measure->itemHeight = item->separator ? 11 : 32;
            return true;
        }
    }

    if (msg == WM_DRAWITEM) {
        draw = (DRAWITEMSTRUCT*)l;
        item = (MenuItemData*)draw->itemData;

        if (draw->CtlType == ODT_MENU && item) {
            drawTrayMenuItem(draw, item, 1);
            return true;
        }
    }

    if (msg == self->taskbarCreatedMessage) {
        self->trayIconAdded = false;
        addTrayIcon(self);
        return 0;
    }

    if (msg == WM_TIMER && w == TRAY_RETRY_TIMER_ID) {
        addTrayIcon(self);
        return 0;
    }

    if (msg == WM_TIMER && w == TRAY_STATUS_TIMER_ID) {
        if (statusMenuOpen)
            EndMenu();
        return 0;
    }

    if (msg == WM_TRAY && isTrayContextMenu(self, l)) {
        // Explorer still owns the initiating click here. Let its notification
        // return before transferring foreground/capture to our menu.
        if (activeTrayMenu || trayMenuPending) return 0;
        // Read the cursor in the same DPI coordinate space used to position
        // our windows. Explorer's packed v4 coordinates can use another scale.
        GetCursorPos(&trayMenuPoint);
        trayMenuPending = PostMessage(hwnd, WM_OPEN_TRAY_MENU, 0, 0) != FALSE;
        return 0;
    }
    if (msg == WM_OPEN_TRAY_MENU) {
        if (!trayMenuPending || activeTrayMenu) return 0;
        trayMenuPending = false;
        HMENU root = CreatePopupMenu();
        HMENU setting = CreatePopupMenu();
        HMENU preset  = CreatePopupMenu();
        HMENU language = CreatePopupMenu();
        HMENU alphaEditor = CreatePopupMenu();
        HMENU keysEditor = CreatePopupMenu();
        HMENU shell = CreatePopupMenu();
        HBRUSH menuBrush = CreateSolidBrush(UI_MENU_BG);
        MENUINFO menuInfo = {0};
        LanguageMode displayLanguage = effectiveLanguage(self);
        ensureUiResources();
        resetMenuItems();

        menuInfo.cbSize = sizeof(menuInfo);
        menuInfo.fMask = MIM_BACKGROUND;
        menuInfo.hbrBack = menuBrush;
        SetMenuInfo(root, &menuInfo);
        SetMenuInfo(setting, &menuInfo);
        SetMenuInfo(preset, &menuInfo);
        SetMenuInfo(language, &menuInfo);
        SetMenuInfo(alphaEditor, &menuInfo);
        SetMenuInfo(keysEditor, &menuInfo);
        SetMenuInfo(shell, &menuInfo);
        appendDarkMenu(alphaEditor, MF_STRING, ID_PANEL_ALPHA, L"", false, false);
        appendDarkMenu(keysEditor, MF_STRING, ID_PANEL_APPLY, tr(STR_HOTKEY_APPLY), false, false);
        appendDarkMenu(keysEditor, MF_STRING, ID_PANEL_RESTORE, tr(STR_HOTKEY_RESTORE), false, false);
        appendDarkMenu(keysEditor, MF_STRING, ID_PANEL_ADJUST, tr(STR_HOTKEY_ADJUST), false, false);
        appendDarkMenu(keysEditor, MF_STRING, ID_PANEL_SHARE_KEY, shareKeyTitle(), false, false);
        appendDarkMenu(root, MF_STRING | MF_DISABLED, 0, tr(STR_APP_NAME), false, false);
        appendDarkMenu(root, MF_STRING | MF_DISABLED, 0, tr(STR_LICENSE), false, false);
        appendDarkSeparator(root);

        appendDarkMenu(setting, MF_STRING, ID_SETTING_EXPLORER, tr(STR_EXPLORER_AUTO), self->settings.explorerAuto, false);
        appendDarkMenu(setting, MF_STRING, ID_SETTING_POPUPS, tr(STR_POPUP_TRANSPARENCY), self->settings.popupTransparency, false);
        appendDarkMenu(setting, MF_STRING, ID_SETTING_GAME_PROTECTION, tr(STR_GAME_PROTECTION), self->settings.protectGames, false);
        appendDarkMenu(setting, MF_STRING, ID_SETTING_STARTUP, tr(STR_RUN_AT_STARTUP), self->settings.startupEnabled, false);
        appendDarkMenu(setting, MF_POPUP, (UINT_PTR)keysEditor, tr(STR_HOTKEYS), false, true);
        (void)displayLanguage;
        appendDarkMenu(language, MF_STRING, ID_LANG_SYSTEM, tr(STR_LANGUAGE_SYSTEM), self->settings.language == LANGUAGE_SYSTEM, false);
        appendDarkMenu(language, MF_STRING, ID_LANG_ENGLISH, tr(STR_LANGUAGE_ENGLISH), self->settings.language == LANGUAGE_ENGLISH, false);
        appendDarkMenu(language, MF_STRING, ID_LANG_KOREAN, tr(STR_LANGUAGE_KOREAN), self->settings.language == LANGUAGE_KOREAN, false);
        appendDarkMenu(setting, MF_POPUP, (UINT_PTR)language, tr(STR_LANGUAGE), false, true);
        appendDarkMenu(setting, MF_STRING, ID_SETTING_FOLDER, tr(STR_OPEN_INSTALL_FOLDER), false, false);
        appendDarkMenu(setting, MF_STRING, ID_SETTING_RESET, tr(STR_RESET_SETTINGS), false, false);
        appendDarkMenu(preset, MF_STRING, ID_PRESET_SOLID, tr(STR_PRESET_SOLID), self->settings.preset == PRESET_SOLID, false);
        appendDarkMenu(preset, MF_STRING, ID_PRESET_SOFT, tr(STR_PRESET_SOFT), self->settings.preset == PRESET_SOFT, false);
        appendDarkMenu(preset, MF_STRING, ID_PRESET_GLASS, tr(STR_PRESET_GLASS), self->settings.preset == PRESET_GLASS, false);
        appendDarkMenu(preset, MF_STRING, ID_PRESET_GHOST, tr(STR_PRESET_GHOST), self->settings.preset == PRESET_GHOST, false);
        appendDarkMenu(preset, MF_POPUP, (UINT_PTR)alphaEditor, tr(STR_CUSTOM_ALPHA), self->settings.preset == PRESET_CUSTOM, true);

        appendDarkMenu(setting, MF_POPUP, (UINT_PTR)preset, tr(STR_PRESET), false, true);

        for (int i = 0; i < SHELL_AREA_COUNT; i++)
            appendShellAreaMenu(self, shell, (ShellArea)i, &menuInfo);
        appendDarkMenu(setting, MF_POPUP, (UINT_PTR)shell, tr(STR_SHELL), false, true);
        appendDarkMenu(setting, MF_STRING, ID_DASHBOARD, dashText(L"대시보드 열기",L"Open Dashboard"), false, false);
        InputShareSnapshot sharing; InputShare_snapshot(self->inputShare,&sharing);
        appendDarkMenu(setting, MF_STRING, ID_SHARE_EDGES, dashText(L"화면 경계 넘김",L"Screen-edge switching"), sharing.edgeSwitching, false);
        appendDarkMenu(setting, MF_STRING, ID_SHARE_DASHBOARD, dashText(L"PC 공유 설정",L"PC sharing settings"), false, false);
        HMENU clipboard=CreatePopupMenu(); SetMenuInfo(clipboard,&menuInfo); BOOL hasClipboardPeer=FALSE;
        for (int device=1;device<4;device++) {
            InputShareComputer* pc=&sharing.computers[device]; if (!*pc->name) continue;
            HMENU peer=CreatePopupMenu(); SetMenuInfo(peer,&menuInfo); int base=ID_CLIPBOARD_BASE+device*8;
            appendDarkMenu(peer,MF_STRING,base,dashTextSharing(),pc->textSharing,false);
            appendDarkMenu(peer,MF_STRING,base+1,dashFileSharing(),pc->fileSharing,false);
            appendDarkMenu(peer,MF_STRING|(pc->transferring ? 0 : MF_DISABLED),base+2,dashText(L"전송 취소",L"Cancel transfer"),false,false);
            appendDarkMenu(clipboard,MF_POPUP,(UINT_PTR)peer,pc->name,false,true); hasClipboardPeer=TRUE;
        }
        if (!hasClipboardPeer) appendDarkMenu(clipboard,MF_STRING|MF_DISABLED,0,dashText(L"먼저 PC를 등록하세요",L"Add a PC first"),false,false);
        appendDarkMenu(setting,MF_POPUP,(UINT_PTR)clipboard,dashText(L"클립보드 공유",L"Clipboard sharing"),false,true);
        HMENU sound=CreatePopupMenu(),mainPc=CreatePopupMenu();SetMenuInfo(sound,&menuInfo);SetMenuInfo(mainPc,&menuInfo);
        appendDarkMenu(mainPc,MF_STRING,ID_AUDIO_MAIN_BASE,dashText(L"선택 안 함",L"None"),!*sharing.mainComputer,false);
        WCHAR localMain[INPUT_SHARE_NAME+32];swprintf(localMain,INPUT_SHARE_NAME+32,L"%ls (%ls)",sharing.localName,dashText(L"이 PC",L"this PC"));
        appendDarkMenu(mainPc,MF_STRING,ID_AUDIO_MAIN_BASE+1,localMain,sharing.isMainComputer,false);
        for(int device=1;device<4;device++)if(*sharing.computers[device].name)appendDarkMenu(mainPc,MF_STRING,ID_AUDIO_MAIN_BASE+1+device,sharing.computers[device].name,dashSameComputer(sharing.mainComputer,sharing.computers[device].name),false);
        appendDarkMenu(sound,MF_POPUP,(UINT_PTR)mainPc,dashText(L"메인 PC",L"Main PC"),false,true);
        for(int device=1;device<4;device++) {
            InputShareComputer* pc=&sharing.computers[device];if(!*pc->name)continue;
            HMENU peer=CreatePopupMenu();SetMenuInfo(peer,&menuInfo);int base=ID_AUDIO_BASE+device*16;
            appendDarkMenu(peer,MF_STRING,base,dashAudioSharing(),pc->audioSharing,false);
            appendDarkMenu(peer,MF_STRING,base+6,dashMediaSharing(),pc->mediaSharing,false);
            for(int step=0;step<=4;step++){WCHAR label[32];if(!step)lstrcpynW(label,dashText(L"음소거",L"Mute"),32);else swprintf(label,32,L"%d%%",step*25);appendDarkMenu(peer,MF_STRING|(sharing.isMainComputer && pc->audioSharing ? 0 : MF_DISABLED),base+1+step,label,pc->audioVolume==step*25,false);}
            appendDarkMenu(sound,MF_POPUP,(UINT_PTR)peer,pc->name,false,true);
        }
        appendDarkMenu(setting,MF_POPUP,(UINT_PTR)sound,dashAudioSharing(),false,true);
        appendDarkSeparator(setting);
        appendDarkMenu(setting, MF_STRING, ID_SETTING_UNINSTALL, tr(STR_UNINSTALL), false, false);
        appendDarkMenu(root, MF_POPUP, (UINT_PTR)setting, tr(STR_SETTING), false, true);

        appendDarkSeparator(root);
        appendDarkMenu(root, MF_STRING, ID_UPDATE_CHECK, tr(STR_CHECK_FOR_UPDATES), false, false);
        appendDarkMenu(root, MF_STRING, ID_LOG_OPEN, tr(STR_OPEN_LOG), false, false);
        appendDarkSeparator(root);
        appendDarkMenu(root, MF_STRING | MF_DISABLED, 1, tr(STR_DEVELOPED_BY), false, false);
        appendDarkMenu(root, MF_STRING, 2, L"GitHub", false, false);
        appendDarkSeparator(root);
        appendDarkMenu(root, MF_STRING, 3, tr(STR_EXIT), false, false);

        POINT p;
        POINT statusPoint;
        p = trayMenuPoint;
        SetForegroundWindow(hwnd);

        UINT cmd = trackTrayContextMenu(root, p, hwnd);
        NOTIFYICONDATAA focusData;
        makeTrayIconData(self, &focusData);
        Shell_NotifyIconA(NIM_SETFOCUS, &focusData);
        PostMessage(hwnd, WM_NULL, 0, 0);
        GetCursorPos(&statusPoint);

        DestroyMenu(root);
        DeleteObject(menuBrush);

        if (cmd >= ID_SHELL_TASKBAR && cmd < ID_SHELL_TASKBAR + SHELL_AREA_COUNT) {
            toggleShellArea(self, (ShellArea)(cmd - ID_SHELL_TASKBAR));
        } else if (shellPresetAlpha(cmd) >= 0) {
            setShellAlpha(self, (ShellArea)((cmd - ID_SHELL_PRESET_BASE) / ID_SHELL_PRESET_STRIDE), shellPresetAlpha(cmd));
        }
        if (cmd >= ID_CLIPBOARD_BASE+8 && cmd < ID_CLIPBOARD_BASE+32) {
            int device=(cmd-ID_CLIPBOARD_BASE)/8,action=(cmd-ID_CLIPBOARD_BASE)%8;
            InputShareSnapshot share; InputShare_snapshot(self->inputShare,&share); InputShareComputer* pc=&share.computers[device];
            if (action < 2) InputShare_setClipboardSharing(self->inputShare,device,action == 0 ? !pc->textSharing : pc->textSharing,action == 1 ? !pc->fileSharing : pc->fileSharing);
            else if (action == 2) InputShare_cancelTransfer(self->inputShare,device);
        }
        if(cmd>=ID_AUDIO_MAIN_BASE && cmd<=ID_AUDIO_MAIN_BASE+4)InputShare_setMainComputer(self->inputShare,(int)(cmd-ID_AUDIO_MAIN_BASE)-1);
        if(cmd>=ID_AUDIO_BASE+16 && cmd<ID_AUDIO_BASE+64){int device=(cmd-ID_AUDIO_BASE)/16,action=(cmd-ID_AUDIO_BASE)%16;InputShareSnapshot share;InputShare_snapshot(self->inputShare,&share);if(!action)InputShare_setAudioSharing(self->inputShare,device,!share.computers[device].audioSharing);else if(action==6)InputShare_setMediaSharing(self->inputShare,device,!share.computers[device].mediaSharing);else if(action<=5 && share.isMainComputer && share.computers[device].audioSharing)InputShare_setAudioVolume(self->inputShare,device,(action-1)*25);}
        switch (cmd) {
            case ID_SHARE_EDGES: {
                InputShareSnapshot share; InputShare_snapshot(self->inputShare,&share);
                InputShare_setEdgeSwitching(self->inputShare,!share.edgeSwitching); break;
            }
            case ID_SHARE_DASHBOARD: showDashboard(self,1); break;
            case ID_DASHBOARD:
                showDashboard(self,0);
                break;
            case 1:
                ShellExecuteA(null, "open", "https://github.com/sunwookim05", null, null, SW_SHOWNORMAL);
                break;

            case 2:
                ShellExecuteA(null, "open", "https://github.com/sunwookim05/Transparent-window", null, null, SW_SHOWNORMAL);
                break;

            case 3:
                self->shuttingDown = true;
                PostQuitMessage(0);
                break;

            case ID_SETTING_EXPLORER:
                self->settings.explorerAuto = !self->settings.explorerAuto;
                self->settings.save(&self->settings);
                self->applyExplorerAutoAll(self);
                break;

            case ID_SETTING_GAME_PROTECTION:
                setGameProtection(self,!self->settings.protectGames);
                break;

            case ID_SETTING_POPUPS:
                self->settings.popupTransparency = !self->settings.popupTransparency;
                self->settings.save(&self->settings);
                self->applyExplorerAutoAll(self);
                break;

            case ID_SETTING_STARTUP:
                self->settings.startupEnabled = !self->settings.startupEnabled;
                if (self->settings.startupEnabled)
                    registerStartupTask();
                else
                    unregisterStartupTask();
                self->settings.save(&self->settings);
                break;


            case ID_LANG_SYSTEM:
            case ID_LANG_ENGLISH:
            case ID_LANG_KOREAN:
                self->settings.language = (LanguageMode)(cmd - ID_LANG_SYSTEM);
                self->settings.save(&self->settings);
                break;

            case ID_SETTING_FOLDER:
                openInstallFolder();
                break;

            case ID_SETTING_RESET:
                self->settings.reset(&self->settings);
                InputShare_reset(self->inputShare);
                self->settings.save(&self->settings);
                registerStartupTask();
                self->applyExplorerAutoAll(self);
                refreshShell(self);
                break;

            case ID_SETTING_UNINSTALL:
                uninstallApp(self, hwnd);
                break;

            case ID_PRESET_SOLID:
            case ID_PRESET_SOFT:
            case ID_PRESET_GLASS:
            case ID_PRESET_GHOST:
                self->settings.preset = (TransparencyPreset)(cmd - ID_PRESET_SOLID);
                self->settings.save(&self->settings);
                self->applyExplorerAutoAll(self);
                break;


            case ID_UPDATE_CHECK: {
                Installer installer = new_Installer();
                Updater updater = new_Updater(installer);
                UpdateResult result = updater.checkNow(&updater);

                if (result == UPDATE_CURRENT)
                    showStatusMenu(hwnd, statusPoint, tr(STR_ALREADY_CURRENT));
                else if (result == UPDATE_FAILED)
                    showStatusMenu(hwnd, statusPoint, tr(STR_UPDATE_FAILED));
                else if (result == UPDATE_SKIPPED)
                    showStatusMenu(hwnd, statusPoint, tr(STR_UPDATE_SKIPPED));
                break;
            }

            case ID_LOG_OPEN:
                openLog();
                break;

        }
        refreshDashboard();
        return 0;
    }

    return DefWindowProc(hwnd, msg, w, l);
}

static void load(App* self) {
    self->settings.load(&self->settings);
    self->gameProtection=gameProtectionCreate(self->settings.protectGames);
    EnumWindows(enumExplorerWindows, (LPARAM)self);
}

static void run(App* self) {
    WNDCLASSA wc = {0};
    appContext = self;
    self->taskbarCreatedMessage = RegisterWindowMessageA("TaskbarCreated");

    wc.lpfnWndProc = trayWindowProc;
    wc.hInstance = GetModuleHandle(null);
    wc.lpszClassName = "TransparencyTray";
    RegisterClassA(&wc);

    self->trayWindow = CreateWindowA(wc.lpszClassName, "", WS_OVERLAPPED | WS_SYSMENU, 0, 0, 0, 0, null, null, wc.hInstance, null);
    gameProtectionSetOwner(self->gameProtection,self->trayWindow);
    self->inputShare = InputShare_create(self->trayWindow,WM_SHARE_CHANGED);

    addTrayIcon(self);
    refreshShell(self);

    self->winEventHook = SetWinEventHook(EVENT_OBJECT_CREATE, EVENT_OBJECT_SHOW, null, winEventCallback, 0, 0, WINEVENT_OUTOFCONTEXT);
    self->popupEventHook = SetWinEventHook(EVENT_SYSTEM_MENUPOPUPSTART, EVENT_SYSTEM_MENUPOPUPSTART,
        null, winEventCallback, 0, 0, WINEVENT_OUTOFCONTEXT);
    self->foregroundEventHook = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND,
        null, foregroundCallback, 0, 0, WINEVENT_OUTOFCONTEXT);
    self->keyHook = SetWindowsHookEx(WH_KEYBOARD_LL, keyboardHook, GetModuleHandle(NULL), 0);
    self->mouseHook = SetWindowsHookEx(WH_MOUSE_LL, mouseHook, GetModuleHandle(NULL), 0);

    MSG msg;
    while (GetMessage(&msg, null, 0, 0) > 0) {
        if (dashboard.window && IsWindowVisible(dashboard.window) && IsDialogMessageW(dashboard.window,&msg)) continue;
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }


    KillTimer(self->trayWindow, TRAY_RETRY_TIMER_ID);
    removeTrayIcon(self);

    if (self->winEventHook) UnhookWinEvent(self->winEventHook);
    if (self->popupEventHook) UnhookWinEvent(self->popupEventHook);
    if (self->keyHook) UnhookWindowsHookEx(self->keyHook);
    if (self->mouseHook) UnhookWindowsHookEx(self->mouseHook);
    if (self->foregroundEventHook) UnhookWinEvent(self->foregroundEventHook);
    gameProtectionDestroy(self->gameProtection); self->gameProtection=NULL;
    // Waits for a thread, so not before the input hooks are gone.
    destroyDashboard();
    InputShare_destroy(self->inputShare); self->inputShare = null;
    stopShell();

    self->tracker.restoreAll(&self->tracker, &self->transparency);
    self->tracker.dispose(&self->tracker);

    appContext = null;
}

App new_App(void) {
    return (App) {
        .settings = new_Settings(),
        .transparency = new_Transparency(),
        .tracker = new_Tracker(),
        .ctrlDown = false,
        .altDown = false,
        .shiftDown = false,
        .winDown = false,
        .winUsed = false,
        .shuttingDown = false,
        .keyHook = null,
        .mouseHook = null,
        .winEventHook = null,
        .trayWindow = null,
        .trayIconAdded = false,
        .trayIconV4 = false,
        .taskbarCreatedMessage = 0,
        .load = load,
        .run = run,
        .applyExplorerAutoAll = applyExplorerAutoAll
    };
}
