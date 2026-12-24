/* Native settings dashboard. The content viewport scrolls on smaller displays. */
#define WM_SHARE_CHANGED (WM_APP + 71)
#define WM_DASHBOARD_OPEN (WM_APP + 72)
#define DASH_NAV_HOME 3000
#define DASH_NAV_SHARE 3001
#define DASH_PRESET 3010
#define DASH_WINDOW_ALPHA 3011
#define DASH_EXPLORER 3012
#define DASH_POPUPS 3013
#define DASH_STARTUP 3014
#define DASH_LANGUAGE 3015
#define DASH_RESET 3016
#define DASH_UPDATE 3017
#define DASH_KEY_BASE 3020
#define DASH_SHELL_ENABLE 3040
#define DASH_SHELL_SLIDER 3060
#define DASH_SHARE_ENABLE 3100
#define DASH_SHARE_NAME 3101
#define DASH_SHARE_CONNECT 3102
#define DASH_SHARE_SIDE 3103
#define DASH_SHARE_DISCONNECT 3104
#define DASH_SHARE_FORGET 3105
#define DASH_SHARE_ALLOW 3106
#define DASH_SHARE_DENY 3107
#define DASH_SHARE_RETURN 3108
#define DASH_SHARE_EDGES 3109
#define DASH_SHARE_KEY 3110
#define DASH_BG RGB(15,21,32)
#define DASH_CARD RGB(24,33,47)
#define DASH_EDGE RGB(43,56,75)
#define DASH_INK RGB(235,241,249)
#define DASH_DIM RGB(151,170,194)
#define DASH_BLUE RGB(98,183,255)
typedef struct {
    HWND window, content;
    HWND controls[96]; int controlCount;
    int page, scroll; BOOL syncing, nameDirty;
    HFONT titleFont, sectionFont, bodyFont, smallFont;
    HBRUSH background, card;
} Dashboard;
static Dashboard dashboard;

static const WCHAR* dashText(const WCHAR* ko, const WCHAR* en) {
    return effectiveLanguage(appContext) == LANGUAGE_KOREAN ? ko : en;
}
static HWND dashControl(int id) { return GetDlgItem(dashboard.content,id); }

static HWND dashAdd(const WCHAR* type, const WCHAR* text, DWORD style, int id) {
    HWND window=CreateWindowExW(!wcscmp(type,L"EDIT") ? WS_EX_CLIENTEDGE : 0,type,text,
        WS_CHILD | WS_TABSTOP | style,0,0,0,0,dashboard.content,(HMENU)(INT_PTR)id,GetModuleHandle(NULL),NULL);
    if (!window) return NULL;
    SendMessageW(window,WM_SETFONT,(WPARAM)dashboard.bodyFont,FALSE);
    if (dashboard.controlCount < 96) dashboard.controls[dashboard.controlCount++]=window;
    HMODULE theme=GetModuleHandleW(L"uxtheme.dll");
    typedef HRESULT (WINAPI* ThemeProc)(HWND,LPCWSTR,LPCWSTR);
    ThemeProc set=theme ? (ThemeProc)(void*)GetProcAddress(theme,"SetWindowTheme") : NULL;
    if (set) set(window,L"DarkMode_Explorer",NULL);
    return window;
}

static void dashPlace(int id, int x, int y, int width, int height, BOOL visible) {
    HWND control=dashControl(id); if (!control) return;
    MoveWindow(control,x,y-dashboard.scroll,width,height,TRUE);
    ShowWindow(control,visible ? SW_SHOWNA : SW_HIDE);
}

static void dashLayout(void) {
    if (!dashboard.content) return;
    RECT bounds; GetClientRect(dashboard.content,&bounds);
    ShowScrollBar(dashboard.content,SB_VERT,bounds.bottom < 736);
    GetClientRect(dashboard.content,&bounds);
    int width=max(650,bounds.right-18), gap=14, card=(width-gap*2)/3;
    BOOL home=dashboard.page == 0;
    for (int i=0;i<dashboard.controlCount;i++) ShowWindow(dashboard.controls[i],SW_HIDE);
    dashPlace(DASH_PRESET,180,25,160,250,home);
    dashPlace(DASH_WINDOW_ALPHA,20,78,width-42,28,home);
    for (int i=0;i<SHELL_AREA_COUNT;i++) {
        int column=i%3,row=i/3,x=column*(card+gap),y=164+row*158;
        dashPlace(DASH_SHELL_ENABLE+i,x+16,y+14,card-30,28,home);
        dashPlace(DASH_SHELL_SLIDER+i,x+12,y+84,card-24,26,home);
    }
    dashPlace(DASH_EXPLORER,18,506,220,26,home);
    dashPlace(DASH_POPUPS,250,506,230,26,home);
    dashPlace(DASH_STARTUP,490,506,width-508,26,home);
    dashPlace(DASH_LANGUAGE,20,554,168,230,home);
    for (int i=0;i<3;i++) dashPlace(DASH_KEY_BASE+i,204+i*((width-222)/3),546,(width-240)/3,66,home);
    dashPlace(DASH_RESET,20,646,150,36,home);
    dashPlace(DASH_UPDATE,184,646,150,36,home);
    dashPlace(DASH_SHARE_ENABLE,20,24,width/2-30,28,!home);
    dashPlace(DASH_SHARE_EDGES,width/2+10,24,width/2-30,28,!home);
    dashPlace(DASH_SHARE_NAME,20,199,width-170,34,!home);
    dashPlace(DASH_SHARE_CONNECT,width-136,199,116,34,!home);
    dashPlace(DASH_SHARE_SIDE,20,261,210,220,!home);
    dashPlace(DASH_SHARE_RETURN,width-204,261,184,34,!home);
    InputShareSnapshot share; InputShare_snapshot(appContext->inputShare,&share);
    dashPlace(DASH_SHARE_ALLOW,20,440,132,34,!home && share.pendingApproval);
    dashPlace(DASH_SHARE_DENY,166,440,132,34,!home && share.pendingApproval);
    dashPlace(DASH_SHARE_DISCONNECT,20,664,150,36,!home);
    dashPlace(DASH_SHARE_FORGET,184,664,220,36,!home);
    dashPlace(DASH_SHARE_KEY,420,654,width-440,52,!home);
    SCROLLINFO scroll={.cbSize=sizeof(scroll),.fMask=SIF_RANGE|SIF_PAGE|SIF_POS,
        .nMin=0,.nMax=735,.nPage=(UINT)bounds.bottom,.nPos=dashboard.scroll};
    SetScrollInfo(dashboard.content,SB_VERT,&scroll,TRUE);
    InvalidateRect(dashboard.content,NULL,FALSE);
}

static void dashWrite(HDC dc, const WCHAR* text, RECT rect, HFONT font, COLORREF color, UINT flags) {
    HGDIOBJ old=SelectObject(dc,font); SetTextColor(dc,color); SetBkMode(dc,TRANSPARENT);
    DrawTextW(dc,text,-1,&rect,flags | DT_NOPREFIX); SelectObject(dc,old);
}
static RECT dashRect(int x,int y,int width,int height) { return (RECT){x,y-dashboard.scroll,x+width,y+height-dashboard.scroll}; }
static void dashCard(HDC dc,int x,int y,int width,int height) {
    drawUiShape(dc,dashRect(x,y,width,height),DASH_CARD,DASH_EDGE,18,FALSE);
}

static const WCHAR* dashShareStatus(const InputShareSnapshot* snapshot) {
    if (snapshot->controlling) return dashText(L"다른 PC를 조작하는 중",L"Controlling the other PC");
    if (snapshot->receiving) return dashText(L"다른 PC에서 이 PC를 조작하는 중",L"This PC is being controlled");
    if (snapshot->status == SHARE_CONNECTED && !snapshot->edgeSwitching)
        return dashText(L"연결됨 · 화면 경계 넘김 꺼짐",L"Connected · screen-edge switching is off");
    if (snapshot->status == SHARE_FAILED) {
        switch (snapshot->error) {
            case SHARE_INPUT_ERROR: return dashText(L"마우스 입력 등록 실패. 공유를 껐다가 다시 켜세요.",L"Mouse capture registration failed. Turn sharing off and on again.");
            case SHARE_NAME_INVALID: return dashText(L"올바른 컴퓨터 이름을 입력하세요.",L"Enter a valid computer name.");
            case SHARE_SELF: return dashText(L"다른 PC의 이름을 입력하세요.",L"Enter the other PC's name.");
            case SHARE_NOT_LOCAL: return dashText(L"같은 로컬 네트워크의 PC에 연결할 수 있습니다.",L"The other PC must be on the same local network.");
            case SHARE_IDENTITY_CHANGED: return dashText(L"PC 인증 정보가 바뀌었습니다. 저장된 PC를 지운 후 다시 연결하세요.",L"The PC identity changed. Forget saved PCs, then connect again.");
            case SHARE_DENIED: return dashText(L"연결이 거절되었거나 허용 시간이 지났습니다.",L"The connection was declined or approval timed out.");
            case SHARE_IDENTITY_ERROR: return dashText(L"PC 인증에 실패했습니다. 두 PC에서 앱을 확인하세요.",L"PC authentication failed. Check the app on both PCs.");
            default: return dashText(L"연결할 수 없습니다. PC 이름, 공유 사용, 개인 네트워크 설정을 확인하세요.",L"Cannot connect. Check the name, sharing switch and private network on both PCs.");
        }
    }
    switch (snapshot->status) {
        case SHARE_READY: return dashText(L"연결 대기 중",L"Ready for a connection");
        case SHARE_CONNECTING: return dashText(L"PC에 연결하는 중 · 상대 PC에서 처음 한 번 허용하세요.",L"Connecting · approve once on the other PC.");
        case SHARE_APPROVAL: return dashText(L"새 PC의 연결 요청이 있습니다.",L"A new PC is requesting a connection.");
        case SHARE_CONNECTED: return dashText(L"연결됨 · 화면 가장자리로 마우스를 이동하세요.",L"Connected · move the mouse across the screen edge.");
        default: return dashText(L"공유를 켜면 같은 네트워크의 PC를 연결할 수 있습니다.",L"Enable sharing to connect a PC on the same network.");
    }
}

static void dashPaintContent(HDC dc) {
    RECT bounds; GetClientRect(dashboard.content,&bounds);
    FillRect(dc,&bounds,dashboard.background);
    int width=max(650,bounds.right-18);
    if (dashboard.page == 0) {
        dashCard(dc,0,8,width,118);
        dashWrite(dc,dashText(L"창 투명도",L"Window opacity"),dashRect(20,30,155,24),dashboard.sectionFont,DASH_INK,DT_SINGLELINE);
        WCHAR value[64]; swprintf(value,64,L"%u / 255",(unsigned)getCurrentAlpha(appContext));
        dashWrite(dc,value,dashRect(width-125,30,104,24),dashboard.bodyFont,DASH_BLUE,DT_RIGHT|DT_SINGLELINE);
        dashWrite(dc,dashText(L"시스템 배경 · 영역별로 따로 조절",L"System backgrounds · independent controls"),dashRect(0,138,width,24),dashboard.sectionFont,DASH_DIM,DT_SINGLELINE);
        int gap=14,card=(width-gap*2)/3;
        for (int i=0;i<SHELL_AREA_COUNT;i++) {
            int x=(i%3)*(card+gap),y=164+(i/3)*158;
            dashCard(dc,x,y,card,142);
            BYTE alpha=*shellAreaAlpha(appContext,(ShellArea)i);
            swprintf(value,64,L"%u",(unsigned)alpha);
            dashWrite(dc,value,dashRect(x+18,y+44,72,36),dashboard.titleFont,DASH_INK,DT_SINGLELINE);
            dashWrite(dc,dashText(L"0 투명     255 불투명",L"0 clear     255 solid"),dashRect(x+18,y+116,card-36,18),dashboard.smallFont,DASH_DIM,DT_SINGLELINE);
        }
        dashCard(dc,0,492,width,128);
        dashWrite(dc,dashText(L"언어",L"Language"),dashRect(20,536,160,18),dashboard.smallFont,DASH_DIM,DT_SINGLELINE);
        dashWrite(dc,dashText(L"바로 저장됩니다. 종료하면 원래 투명도로 복원합니다.",L"Changes save immediately. Exiting restores the original appearance."),dashRect(20,706,width-40,30),dashboard.smallFont,DASH_DIM,DT_WORDBREAK);
    } else {
        InputShareSnapshot share; InputShare_snapshot(appContext->inputShare,&share);
        dashCard(dc,0,8,width,118);
        WCHAR local[320]; swprintf(local,320,L"%ls   %ls",dashText(L"이 PC",L"This PC"),share.localName);
        dashWrite(dc,local,dashRect(22,72,width-44,28),dashboard.sectionFont,DASH_BLUE,DT_SINGLELINE);
        dashCard(dc,0,144,width,196);
        dashWrite(dc,dashText(L"연결할 데스크톱 이름",L"Name of the PC to connect"),dashRect(20,166,width-40,24),dashboard.sectionFont,DASH_INK,DT_SINGLELINE);
        dashWrite(dc,dashText(L"상대 PC 위치",L"Other PC position"),dashRect(20,240,220,18),dashboard.smallFont,DASH_DIM,DT_SINGLELINE);
        dashWrite(dc,dashShareStatus(&share),dashRect(20,306,width-40,32),dashboard.smallFont,share.status == SHARE_FAILED ? RGB(255,171,144) : DASH_DIM,DT_WORDBREAK);
        dashCard(dc,0,360,width,136);
        if (share.pendingApproval) {
            WCHAR request[420]; swprintf(request,420,L"%ls  (%ls)",share.pendingName,share.pendingAddress);
            dashWrite(dc,dashText(L"키보드·마우스 공유 요청",L"Keyboard and mouse sharing request"),dashRect(20,378,width-40,24),dashboard.sectionFont,DASH_INK,DT_SINGLELINE);
            dashWrite(dc,request,dashRect(20,408,width-40,26),dashboard.bodyFont,DASH_BLUE,DT_SINGLELINE|DT_END_ELLIPSIS);
        } else {
            dashWrite(dc,dashText(L"비밀키 입력 없이 연결",L"Connect without typing a secret key"),dashRect(20,380,width-40,26),dashboard.sectionFont,DASH_INK,DT_SINGLELINE);
            dashWrite(dc,dashText(L"두 PC에서 공유를 켠 다음 상대 이름을 입력하세요. 상대 PC에서 처음 한 번 허용하면 다음 연결부터 기억합니다.",L"Enable sharing on both PCs and enter the other PC's name. Approve the first request on the other PC; future connections remember it."),dashRect(20,416,width-40,60),dashboard.bodyFont,DASH_DIM,DT_WORDBREAK);
        }
        dashCard(dc,0,516,width,126);
        int box=(width-100)/2;
        RECT a=dashRect(20,540,box,68),b=dashRect(width-box-20,540,box,68);
        drawUiShape(dc,a,RGB(31,46,65),DASH_BLUE,12,FALSE);
        drawUiShape(dc,b,RGB(31,46,65),DASH_EDGE,12,FALSE);
        const WCHAR* peer=*share.peerName ? share.peerName : dashText(L"다른 PC",L"Other PC");
        dashWrite(dc,share.peerOnLeft ? peer : share.localName,a,dashboard.sectionFont,DASH_INK,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS);
        dashWrite(dc,share.peerOnLeft ? share.localName : peer,b,dashboard.sectionFont,DASH_INK,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS);
        dashWrite(dc,L"↔",dashRect(box+25,558,width-box*2-50,30),dashboard.titleFont,DASH_BLUE,DT_CENTER|DT_SINGLELINE);
        WCHAR shortcut[128],hint[256]; shareKeyText(&share,shortcut,128);
        swprintf(hint,256,effectiveLanguage(appContext) == LANGUAGE_KOREAN ? L"경계 넘김: %ls   ·   비상 복귀: Ctrl + Alt + F12" : L"Screen edges: %ls   ·   Emergency return: Ctrl + Alt + F12",shortcut);
        dashWrite(dc,share.recordingHotkey ? shareKeyPrompt() : hint,dashRect(20,712,width-40,30),dashboard.smallFont,DASH_DIM,DT_SINGLELINE);
    }
}

static void refreshDashboard(void) {
    if (!dashboard.window || !appContext || dashboard.syncing) return;
    dashboard.syncing=TRUE;
    App* app=appContext;
    SendMessageW(dashControl(DASH_PRESET),CB_SETCURSEL,app->settings.preset,0);
    SendMessageW(dashControl(DASH_WINDOW_ALPHA),TBM_SETPOS,TRUE,getCurrentAlpha(app));
    for (int i=0;i<SHELL_AREA_COUNT;i++) {
        SendMessageW(dashControl(DASH_SHELL_ENABLE+i),BM_SETCHECK,*shellAreaSetting(app,(ShellArea)i) ? BST_CHECKED : BST_UNCHECKED,0);
        SendMessageW(dashControl(DASH_SHELL_SLIDER+i),TBM_SETPOS,TRUE,*shellAreaAlpha(app,(ShellArea)i));
        EnableWindow(dashControl(DASH_SHELL_ENABLE+i),shellAreaSupported((ShellArea)i));
        EnableWindow(dashControl(DASH_SHELL_SLIDER+i),shellAreaSupported((ShellArea)i));
        SetWindowTextW(dashControl(DASH_SHELL_ENABLE+i),tr(shellAreaLabel((ShellArea)i)));
    }
    SendMessageW(dashControl(DASH_EXPLORER),BM_SETCHECK,app->settings.explorerAuto ? BST_CHECKED : BST_UNCHECKED,0);
    SendMessageW(dashControl(DASH_POPUPS),BM_SETCHECK,app->settings.popupTransparency ? BST_CHECKED : BST_UNCHECKED,0);
    SendMessageW(dashControl(DASH_STARTUP),BM_SETCHECK,app->settings.startupEnabled ? BST_CHECKED : BST_UNCHECKED,0);
    SendMessageW(dashControl(DASH_LANGUAGE),CB_SETCURSEL,app->settings.language,0);
    for (int i=0;i<3;i++) {
        DWORD modifiers=i == 0 ? app->settings.applyModifiers : i == 1 ? app->settings.restoreModifiers : app->settings.adjustModifiers;
        WCHAR shortcut[128],label[240];
        shortcutToText(modifiers,tr(i == 2 ? STR_MOUSE_WHEEL : STR_MIDDLE_CLICK),shortcut,128);
        swprintf(label,240,L"%ls\n%ls",tr(i == 0 ? STR_HOTKEY_APPLY : i == 1 ? STR_HOTKEY_RESTORE : STR_HOTKEY_ADJUST),
            recordingAction == i+1 ? tr(i == 2 ? STR_HOLD_WHEEL : STR_HOLD_MIDDLE) : shortcut);
        SetWindowTextW(dashControl(DASH_KEY_BASE+i),label);
    }
    InputShareSnapshot share; InputShare_snapshot(app->inputShare,&share);
    SendMessageW(dashControl(DASH_SHARE_ENABLE),BM_SETCHECK,share.enabled ? BST_CHECKED : BST_UNCHECKED,0);
    SendMessageW(dashControl(DASH_SHARE_EDGES),BM_SETCHECK,share.edgeSwitching ? BST_CHECKED : BST_UNCHECKED,0);
    WCHAR shareShortcut[128],shareLabel[256]; shareKeyText(&share,shareShortcut,128);
    swprintf(shareLabel,256,L"%ls\n%ls",share.recordingHotkey ? shareKeyPrompt() : shareKeyTitle(),shareShortcut);
    SetWindowTextW(dashControl(DASH_SHARE_KEY),shareLabel);
    SendMessageW(dashControl(DASH_SHARE_SIDE),CB_SETCURSEL,share.peerOnLeft ? 0 : 1,0);
    if (!dashboard.nameDirty && GetFocus() != dashControl(DASH_SHARE_NAME)) SetWindowTextW(dashControl(DASH_SHARE_NAME),share.peerName);
    EnableWindow(dashControl(DASH_SHARE_CONNECT),!share.pendingApproval && share.status != SHARE_CONNECTING);
    EnableWindow(dashControl(DASH_SHARE_DISCONNECT),share.status == SHARE_CONNECTED || share.status == SHARE_CONNECTING || share.pendingApproval);
    dashboard.syncing=FALSE; dashLayout();
    InvalidateRect(dashboard.window,NULL,FALSE);
}

static void dashScroll(int code, int position) {
    RECT bounds; GetClientRect(dashboard.content,&bounds);
    int previous=dashboard.scroll;
    if (code == SB_LINEUP) dashboard.scroll-=32;
    if (code == SB_LINEDOWN) dashboard.scroll+=32;
    if (code == SB_PAGEUP) dashboard.scroll-=bounds.bottom;
    if (code == SB_PAGEDOWN) dashboard.scroll+=bounds.bottom;
    if (code == SB_THUMBTRACK || code == SB_THUMBPOSITION) dashboard.scroll=position;
    dashboard.scroll=max(0,min(max(0,736-bounds.bottom),dashboard.scroll));
    if (previous != dashboard.scroll) dashLayout();
}

static LRESULT CALLBACK dashboardContentProc(HWND window,UINT message,WPARAM w,LPARAM l) {
    if (message == WM_COMMAND || message == WM_HSCROLL || message == WM_NOTIFY || message == WM_CTLCOLORSTATIC ||
            message == WM_CTLCOLOREDIT || message == WM_CTLCOLORBTN || message == WM_DRAWITEM)
        return SendMessageW(dashboard.window,message,w,l);
    if (message == WM_PAINT) { PAINTSTRUCT paint; HDC dc=BeginPaint(window,&paint); dashPaintContent(dc); EndPaint(window,&paint); return 0; }
    if (message == WM_ERASEBKGND) return 1;
    if (message == WM_VSCROLL) { dashScroll(LOWORD(w),HIWORD(w)); return 0; }
    if (message == WM_MOUSEWHEEL) { dashScroll(GET_WHEEL_DELTA_WPARAM(w) > 0 ? SB_LINEUP : SB_LINEDOWN,0); return 0; }
    return DefWindowProcW(window,message,w,l);
}

static void dashBuildControls(void) {
    dashAdd(L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_VSCROLL,DASH_PRESET);
    StringId presets[]={STR_PRESET_SOLID,STR_PRESET_SOFT,STR_PRESET_GLASS,STR_PRESET_GHOST,STR_CUSTOM_ALPHA};
    for (int i=0;i<5;i++) SendMessageW(dashControl(DASH_PRESET),CB_ADDSTRING,0,(LPARAM)tr(presets[i]));
    dashAdd(TRACKBAR_CLASSW,L"",TBS_HORZ|TBS_NOTICKS,DASH_WINDOW_ALPHA);
    SendMessageW(dashControl(DASH_WINDOW_ALPHA),TBM_SETRANGE,TRUE,MAKELPARAM(60,255));
    for (int i=0;i<SHELL_AREA_COUNT;i++) {
        dashAdd(L"BUTTON",tr(shellAreaLabel((ShellArea)i)),BS_AUTOCHECKBOX,DASH_SHELL_ENABLE+i);
        dashAdd(TRACKBAR_CLASSW,L"",TBS_HORZ|TBS_NOTICKS,DASH_SHELL_SLIDER+i);
        SendMessageW(dashControl(DASH_SHELL_SLIDER+i),TBM_SETRANGE,TRUE,MAKELPARAM(0,255));
    }
    dashAdd(L"BUTTON",tr(STR_EXPLORER_AUTO),BS_AUTOCHECKBOX,DASH_EXPLORER);
    dashAdd(L"BUTTON",tr(STR_POPUP_TRANSPARENCY),BS_AUTOCHECKBOX,DASH_POPUPS);
    dashAdd(L"BUTTON",tr(STR_RUN_AT_STARTUP),BS_AUTOCHECKBOX,DASH_STARTUP);
    dashAdd(L"COMBOBOX",L"",CBS_DROPDOWNLIST,DASH_LANGUAGE);
    StringId languages[]={STR_LANGUAGE_SYSTEM,STR_LANGUAGE_ENGLISH,STR_LANGUAGE_KOREAN};
    for (int i=0;i<3;i++) SendMessageW(dashControl(DASH_LANGUAGE),CB_ADDSTRING,0,(LPARAM)tr(languages[i]));
    for (int i=0;i<3;i++) dashAdd(L"BUTTON",L"",BS_OWNERDRAW|BS_MULTILINE,DASH_KEY_BASE+i);
    dashAdd(L"BUTTON",tr(STR_RESET_SETTINGS),BS_OWNERDRAW,DASH_RESET);
    dashAdd(L"BUTTON",tr(STR_CHECK_FOR_UPDATES),BS_OWNERDRAW,DASH_UPDATE);
    dashAdd(L"BUTTON",dashText(L"PC 간 키보드·마우스 공유 사용",L"Enable keyboard and mouse sharing"),BS_AUTOCHECKBOX,DASH_SHARE_ENABLE);
    dashAdd(L"BUTTON",dashText(L"화면 경계 넘김",L"Screen-edge switching"),BS_AUTOCHECKBOX,DASH_SHARE_EDGES);
    dashAdd(L"BUTTON",shareKeyTitle(),BS_OWNERDRAW,DASH_SHARE_KEY);
    dashAdd(L"EDIT",L"",ES_AUTOHSCROLL,DASH_SHARE_NAME);
    SendMessageW(dashControl(DASH_SHARE_NAME),EM_SETLIMITTEXT,INPUT_SHARE_NAME-1,0);
    SendMessageW(dashControl(DASH_SHARE_NAME),EM_SETCUEBANNER,TRUE,(LPARAM)L"DESKTOP-NAME");
    dashAdd(L"BUTTON",dashText(L"연결",L"Connect"),BS_OWNERDRAW,DASH_SHARE_CONNECT);
    dashAdd(L"COMBOBOX",L"",CBS_DROPDOWNLIST,DASH_SHARE_SIDE);
    SendMessageW(dashControl(DASH_SHARE_SIDE),CB_ADDSTRING,0,(LPARAM)dashText(L"왼쪽",L"Left"));
    SendMessageW(dashControl(DASH_SHARE_SIDE),CB_ADDSTRING,0,(LPARAM)dashText(L"오른쪽",L"Right"));
    dashAdd(L"BUTTON",dashText(L"연결 해제",L"Disconnect"),BS_OWNERDRAW,DASH_SHARE_DISCONNECT);
    dashAdd(L"BUTTON",dashText(L"저장된 PC 지우기",L"Forget saved PCs"),BS_OWNERDRAW,DASH_SHARE_FORGET);
    dashAdd(L"BUTTON",dashText(L"공유 허용",L"Allow sharing"),BS_OWNERDRAW,DASH_SHARE_ALLOW);
    dashAdd(L"BUTTON",dashText(L"거절",L"Decline"),BS_OWNERDRAW,DASH_SHARE_DENY);
    dashAdd(L"BUTTON",dashText(L"이 PC로 돌아오기",L"Return to this PC"),BS_OWNERDRAW,DASH_SHARE_RETURN);
}

static void dashRebuildLabels(void) {
    for (int i=0;i<dashboard.controlCount;i++) DestroyWindow(dashboard.controls[i]);
    dashboard.controlCount=0; dashBuildControls(); refreshDashboard();
    SetWindowTextW(GetDlgItem(dashboard.window,DASH_NAV_HOME),dashText(L"대시보드",L"Dashboard"));
    SetWindowTextW(GetDlgItem(dashboard.window,DASH_NAV_SHARE),dashText(L"PC 공유",L"PC sharing"));
}

static LRESULT CALLBACK dashboardProc(HWND window,UINT message,WPARAM w,LPARAM l) {
    App* app=appContext;
    if (message == WM_CLOSE) {
        if (app && InputShare_isRecordingHotkey(app->inputShare)) InputShare_recordHotkey(app->inputShare,FALSE);
        if (inlineEditorWindow == window) { recordingAction=HOTKEY_ACTION_NONE; inlineEditorWindow=NULL; }
        ShowWindow(window,SW_HIDE); return 0;
    }
    if (message == WM_GETMINMAXINFO) { MINMAXINFO* info=(MINMAXINFO*)l; info->ptMinTrackSize=(POINT){960,620}; return 0; }
    if (message == WM_SIZE && dashboard.content) {
        RECT bounds; GetClientRect(window,&bounds);
        MoveWindow(dashboard.content,216,116,max(1,bounds.right-240),max(1,bounds.bottom-132),TRUE);
        dashLayout(); return 0;
    }
    if (message == WM_ERASEBKGND) return 1;
    if (message == WM_PAINT) {
        PAINTSTRUCT paint; HDC dc=BeginPaint(window,&paint); RECT bounds; GetClientRect(window,&bounds);
        FillRect(dc,&bounds,dashboard.background);
        RECT sidebar={0,0,190,bounds.bottom}; fillUiRect(dc,&sidebar,RGB(11,16,25));
        dashWrite(dc,L"SYSTEM",(RECT){24,32,180,58},dashboard.sectionFont,DASH_BLUE,DT_SINGLELINE);
        dashWrite(dc,L"Transparency",(RECT){24,58,186,84},dashboard.sectionFont,DASH_INK,DT_SINGLELINE);
        dashWrite(dc,L"WINDOWS UTILITIES",(RECT){24,96,188,120},dashboard.smallFont,DASH_DIM,DT_SINGLELINE);
        dashWrite(dc,dashboard.page ? dashText(L"PC 공유",L"PC sharing") : dashText(L"대시보드",L"Dashboard"),(RECT){216,27,bounds.right-28,68},dashboard.titleFont,DASH_INK,DT_SINGLELINE);
        dashWrite(dc,dashboard.page ? dashText(L"같은 네트워크의 PC를 이름으로 연결하세요.",L"Connect another PC on your network by name.") : dashText(L"원하는 투명도를 한 화면에서 조절하세요.",L"Set every opacity from one place."),(RECT){218,76,bounds.right-28,102},dashboard.bodyFont,DASH_DIM,DT_SINGLELINE);
        dashWrite(dc,L"v" APP_VERSION,(RECT){24,bounds.bottom-50,180,bounds.bottom-26},dashboard.smallFont,DASH_DIM,DT_SINGLELINE);
        EndPaint(window,&paint); return 0;
    }
    if (message == WM_CTLCOLORSTATIC || message == WM_CTLCOLOREDIT || message == WM_CTLCOLORBTN) {
        SetTextColor((HDC)w,DASH_INK); SetBkColor((HDC)w,DASH_CARD); return (LRESULT)dashboard.card;
    }
    if (message == WM_NOTIFY && ((NMHDR*)l)->code == (UINT)NM_CUSTOMDRAW) {
        NMCUSTOMDRAW* draw=(NMCUSTOMDRAW*)l;
        int id=GetDlgCtrlID(draw->hdr.hwndFrom);
        if (id == DASH_WINDOW_ALPHA || (id >= DASH_SHELL_SLIDER && id < DASH_SHELL_SLIDER+SHELL_AREA_COUNT)) {
            if (draw->dwDrawStage == CDDS_PREPAINT) return CDRF_NOTIFYITEMDRAW;
            if (draw->dwDrawStage == CDDS_ITEMPREPAINT && draw->dwItemSpec == TBCD_CHANNEL) {
                RECT track=draw->rc;
                int center=(track.top+track.bottom)/2; track.top=center-2; track.bottom=center+3;
                drawUiShape(draw->hdc,track,DASH_EDGE,DASH_EDGE,5,FALSE);
                int minimum=(int)SendMessageW(draw->hdr.hwndFrom,TBM_GETRANGEMIN,0,0);
                int maximum=(int)SendMessageW(draw->hdr.hwndFrom,TBM_GETRANGEMAX,0,0);
                int value=(int)SendMessageW(draw->hdr.hwndFrom,TBM_GETPOS,0,0);
                track.right=track.left+(track.right-track.left)*(value-minimum)/max(1,maximum-minimum);
                if (track.right > track.left) drawUiShape(draw->hdc,track,DASH_BLUE,DASH_BLUE,5,FALSE);
                return CDRF_SKIPDEFAULT;
            }
            if (draw->dwDrawStage == CDDS_ITEMPREPAINT && draw->dwItemSpec == TBCD_THUMB) {
                RECT thumb=draw->rc; int center=(thumb.top+thumb.bottom)/2; thumb.top=center-9; thumb.bottom=center+9;
                drawUiShape(draw->hdc,thumb,DASH_INK,DASH_BLUE,8,FALSE); return CDRF_SKIPDEFAULT;
            }
        }
    }
    if (message == WM_DRAWITEM) {
        DRAWITEMSTRUCT* draw=(DRAWITEMSTRUCT*)l;
        WCHAR text[256]; GetWindowTextW(draw->hwndItem,text,256);
        COLORREF color=(draw->itemState & ODS_DISABLED) ? DASH_DIM : DASH_INK;
        BOOL selected=(draw->CtlID == DASH_NAV_HOME && dashboard.page == 0) || (draw->CtlID == DASH_NAV_SHARE && dashboard.page == 1);
        drawUiShape(draw->hDC,draw->rcItem,selected ? RGB(34,60,84) : (draw->itemState & ODS_SELECTED) ? RGB(43,62,83) : RGB(31,43,60),selected ? DASH_BLUE : DASH_EDGE,12,FALSE);
        RECT rect=draw->rcItem; InflateRect(&rect,-8,-4);
        dashWrite(draw->hDC,text,rect,dashboard.bodyFont,color,DT_CENTER|DT_VCENTER|DT_WORDBREAK);
        if (draw->itemState & ODS_FOCUS) { InflateRect(&rect,2,2); DrawFocusRect(draw->hDC,&rect); }
        return TRUE;
    }
    if (!app) return DefWindowProcW(window,message,w,l);
    if (message == WM_HSCROLL && !dashboard.syncing) {
        int id=GetDlgCtrlID((HWND)l),value=(int)SendMessageW((HWND)l,TBM_GETPOS,0,0);
        if (id == DASH_WINDOW_ALPHA) saveMenuAlpha(value);
        if (id >= DASH_SHELL_SLIDER && id < DASH_SHELL_SLIDER+SHELL_AREA_COUNT) setShellAlpha(app,(ShellArea)(id-DASH_SHELL_SLIDER),value);
        refreshDashboard(); return 0;
    }
    if (message == WM_COMMAND && !dashboard.syncing) {
        int id=LOWORD(w), notification=HIWORD(w);
        if (id == DASH_SHARE_NAME && notification == EN_CHANGE) { dashboard.nameDirty=TRUE; return 0; }
        if (id == IDCANCEL) {
            if (InputShare_isRecordingHotkey(app->inputShare)) { InputShare_recordHotkey(app->inputShare,FALSE); refreshDashboard(); return 0; }
            if (recordingAction) { recordingAction=HOTKEY_ACTION_NONE; refreshDashboard(); }
            else ShowWindow(window,SW_HIDE);
            return 0;
        }
        if (id == DASH_NAV_HOME || id == DASH_NAV_SHARE) {
            if (InputShare_isRecordingHotkey(app->inputShare)) InputShare_recordHotkey(app->inputShare,FALSE);
            recordingAction=HOTKEY_ACTION_NONE; dashboard.page=id-DASH_NAV_HOME; dashboard.scroll=0;
            refreshDashboard(); return 0;
        }
        if (notification == BN_CLICKED) {
            if (id >= DASH_SHELL_ENABLE && id < DASH_SHELL_ENABLE+SHELL_AREA_COUNT) toggleShellArea(app,(ShellArea)(id-DASH_SHELL_ENABLE));
            if (id == DASH_EXPLORER) { app->settings.explorerAuto=!app->settings.explorerAuto; app->applyExplorerAutoAll(app); }
            if (id == DASH_POPUPS) { app->settings.popupTransparency=!app->settings.popupTransparency; app->applyExplorerAutoAll(app); }
            if (id == DASH_STARTUP) { app->settings.startupEnabled=!app->settings.startupEnabled; if (app->settings.startupEnabled) registerStartupTask(); else unregisterStartupTask(); }
            if (id >= DASH_KEY_BASE && id < DASH_KEY_BASE+3) {
                if (InputShare_isRecordingHotkey(app->inputShare)) InputShare_recordHotkey(app->inputShare,FALSE);
                inlineEditorWindow=window;
                int action=id-DASH_KEY_BASE+1;
                recordingAction=recordingAction == action ? HOTKEY_ACTION_NONE : action;
            }
            if (id == DASH_RESET) { app->settings.reset(&app->settings); InputShare_reset(app->inputShare); app->applyExplorerAutoAll(app); refreshShell(app); registerStartupTask(); }
            if (id == DASH_UPDATE) {
                Installer installer=new_Installer(); Updater updater=new_Updater(installer); updater.checkAsync(&updater);
            }
            if (id == DASH_SHARE_ENABLE) { InputShareSnapshot share; InputShare_snapshot(app->inputShare,&share); InputShare_enable(app->inputShare,!share.enabled); }
            if (id == DASH_SHARE_CONNECT) { WCHAR name[INPUT_SHARE_NAME]; GetWindowTextW(dashControl(DASH_SHARE_NAME),name,INPUT_SHARE_NAME); InputShare_connect(app->inputShare,name); dashboard.nameDirty=FALSE; }
            if (id == DASH_SHARE_DISCONNECT) InputShare_disconnect(app->inputShare);
            if (id == DASH_SHARE_FORGET) InputShare_forget(app->inputShare);
            if (id == DASH_SHARE_ALLOW) InputShare_approve(app->inputShare,TRUE);
            if (id == DASH_SHARE_DENY) InputShare_approve(app->inputShare,FALSE);
            if (id == DASH_SHARE_RETURN) InputShare_return(app->inputShare);
            if (id == DASH_SHARE_EDGES) { InputShareSnapshot share; InputShare_snapshot(app->inputShare,&share); InputShare_setEdgeSwitching(app->inputShare,!share.edgeSwitching); }
            if (id == DASH_SHARE_KEY) { recordingAction=HOTKEY_ACTION_NONE; InputShare_recordHotkey(app->inputShare,!InputShare_isRecordingHotkey(app->inputShare)); }
            if ((id >= DASH_EXPLORER && id <= DASH_STARTUP) || id == DASH_RESET) app->settings.save(&app->settings);
            if (id == DASH_RESET) dashRebuildLabels(); else refreshDashboard();
            return 0;
        }
        if (notification == CBN_SELCHANGE) {
            if (id == DASH_PRESET) { app->settings.preset=(TransparencyPreset)SendMessageW(dashControl(id),CB_GETCURSEL,0,0); app->settings.save(&app->settings); app->applyExplorerAutoAll(app); }
            if (id == DASH_LANGUAGE) { app->settings.language=(LanguageMode)SendMessageW(dashControl(id),CB_GETCURSEL,0,0); app->settings.save(&app->settings); dashRebuildLabels(); return 0; }
            if (id == DASH_SHARE_SIDE) InputShare_position(app->inputShare,SendMessageW(dashControl(id),CB_GETCURSEL,0,0) == 0);
            refreshDashboard(); return 0;
        }
    }
    return DefWindowProcW(window,message,w,l);
}

static void showDashboard(App* app, int page) {
    if (!app) return;
    if (!dashboard.window) {
        ensureUiResources();
        INITCOMMONCONTROLSEX common={sizeof(common),ICC_BAR_CLASSES|ICC_STANDARD_CLASSES}; InitCommonControlsEx(&common);
        dashboard.background=CreateSolidBrush(DASH_BG); dashboard.card=CreateSolidBrush(DASH_CARD);
        dashboard.titleFont=CreateFontW(-29,0,0,0,FW_SEMIBOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
        dashboard.sectionFont=CreateFontW(-17,0,0,0,FW_MEDIUM,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
        dashboard.bodyFont=CreateFontW(-14,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
        dashboard.smallFont=CreateFontW(-12,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
        WNDCLASSW wc={.lpfnWndProc=dashboardProc,.hInstance=GetModuleHandle(NULL),.hCursor=LoadCursor(NULL,IDC_ARROW),.lpszClassName=L"SystemTransparency.Dashboard"}; RegisterClassW(&wc);
        wc.lpfnWndProc=dashboardContentProc; wc.lpszClassName=L"SystemTransparency.Dashboard.Content"; RegisterClassW(&wc);
        RECT work; SystemParametersInfoW(SPI_GETWORKAREA,0,&work,0);
        int width=min(1120,work.right-work.left),height=min(940,work.bottom-work.top);
        dashboard.window=CreateWindowExW(WS_EX_APPWINDOW,L"SystemTransparency.Dashboard",L"System Transparency",WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,
            work.left+(work.right-work.left-width)/2,work.top+(work.bottom-work.top-height)/2,width,height,app->trayWindow,NULL,GetModuleHandle(NULL),NULL);
        if (!dashboard.window) return;
        polishDialog(dashboard.window);
        for (int i=0;i<2;i++) {
            HWND button=CreateWindowW(L"BUTTON",i ? dashText(L"PC 공유",L"PC sharing") : dashText(L"대시보드",L"Dashboard"),WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_OWNERDRAW,
                16,154+i*54,158,42,dashboard.window,(HMENU)(INT_PTR)(DASH_NAV_HOME+i),GetModuleHandle(NULL),NULL);
            SendMessageW(button,WM_SETFONT,(WPARAM)dashboard.bodyFont,FALSE);
        }
        dashboard.content=CreateWindowExW(WS_EX_CONTROLPARENT,L"SystemTransparency.Dashboard.Content",L"",WS_CHILD|WS_VISIBLE|WS_CLIPCHILDREN|WS_VSCROLL,
            216,116,width-256,height-164,dashboard.window,NULL,GetModuleHandle(NULL),NULL);
        dashBuildControls();
    }
    dashboard.page=page == 1 ? 1 : 0; dashboard.scroll=0; refreshDashboard();
    ShowWindow(dashboard.window,IsIconic(dashboard.window) ? SW_RESTORE : SW_SHOW);
    SetForegroundWindow(dashboard.window);
}

static void destroyDashboard(void) {
    if (!dashboard.window) return;
    if (inlineEditorWindow == dashboard.window) { recordingAction=HOTKEY_ACTION_NONE; inlineEditorWindow=NULL; }
    DestroyWindow(dashboard.window);
    DeleteObject(dashboard.titleFont); DeleteObject(dashboard.sectionFont); DeleteObject(dashboard.bodyFont); DeleteObject(dashboard.smallFont);
    DeleteObject(dashboard.background); DeleteObject(dashboard.card); ZeroMemory(&dashboard,sizeof(dashboard));
}
