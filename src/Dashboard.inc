/* Compact custom-frame settings, using the same palette as the context menu. */
#define WM_SHARE_CHANGED (WM_APP + 71)
#define WM_DASHBOARD_OPEN (WM_APP + 72)
#define DASH_CLOSE 2999
#define DASH_NAV_GENERAL 3002
#define DASH_VALUE_BASE 3080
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
#define DASH_GAME_PROTECTION 3018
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
#define DASH_SHARE_SENSITIVITY 3111
#define DASH_SHARE_SENSITIVITY_VALUE 3112
#define DASH_SHARE_RECONNECT 3113
#define DASH_SHARE_REMOVE 3114
#define DASH_SHARE_TEXT 3115
#define DASH_SHARE_FILES 3116
#define DASH_SHARE_CANCEL 3117
#define DASH_SHARE_DEVICE_BASE 3120
#define DASH_SHARE_MAIN 3130
#define DASH_SHARE_AUDIO 3131
#define DASH_SHARE_AUDIO_VOLUME 3132
#define DASH_SHARE_AUDIO_VALUE 3133
#define DASH_SHARE_MEDIA 3134
#define DASH_BG UI_MENU_BG
#define DASH_CARD UI_PANEL
#define DASH_EDGE UI_BORDER
#define DASH_INK UI_TEXT
#define DASH_DIM UI_MUTED
#define DASH_BLUE UI_ACCENT
typedef struct {
    HWND window, content;
    HWND controls[96]; int controlCount;
    int page, scroll; BOOL syncing, nameDirty, approvalVisible, gridLayout, draggingDevice;
    int dragFrom, dragOver;
    POINT dragOrigin;
    DWORD pendingRequestId, clickedRequestId;
    HFONT titleFont, sectionFont, bodyFont, smallFont;
    HBRUSH background, card;
} Dashboard;
static Dashboard dashboard;

static const WCHAR* dashText(const WCHAR* ko, const WCHAR* en) {
    return effectiveLanguage(appContext) == LANGUAGE_KOREAN ? ko : en;
}
static HWND dashControl(int id) { return GetDlgItem(dashboard.content,id); }
static const WCHAR* dashTextSharing(void) { return dashText(L"텍스트 공유",L"Share text"); }
static const WCHAR* dashFileSharing(void) { return dashText(L"파일·폴더 공유",L"Share files and folders"); }
static const WCHAR* dashAudioSharing(void) { return dashText(L"소리 공유",L"Share audio"); }
static const WCHAR* dashMediaSharing(void) { return dashText(L"곡 정보",L"Media info"); }
static BOOL dashSameComputer(const WCHAR* first,const WCHAR* second) {
    if(!*first || !*second)return FALSE;
    if(!lstrcmpiW(first,second))return TRUE;
    const WCHAR* dot=wcschr(first,L'.');if(dot && (size_t)(dot-first)==wcslen(second) && !_wcsnicmp(first,second,(size_t)(dot-first)))return TRUE;
    dot=wcschr(second,L'.');return dot && (size_t)(dot-second)==wcslen(first) && !_wcsnicmp(first,second,(size_t)(dot-second));
}
static const WCHAR* dashAudioStatus(InputShareAudioStatus status) {
    switch(status) {
        case SHARE_AUDIO_SELECT_MAIN:return dashText(L"소리: 메인 PC를 선택하세요",L"Audio: choose a main PC");
        case SHARE_AUDIO_CONNECT_MAIN:return dashText(L"소리: PC 연결 대기",L"Audio: waiting for a connection");
        case SHARE_AUDIO_UPGRADE:return dashText(L"소리 공유는 양쪽에 1.6.0 이상 필요",L"Audio needs 1.6.0 or later on both PCs");
        case SHARE_AUDIO_WAIT_PERMISSION:return dashText(L"상대 PC의 소리 옵션·음소거 확인",L"Check the other PC's audio and mute options");
        case SHARE_AUDIO_OTHER_MAIN:return dashText(L"소리: 지정한 메인에 직접 연결하세요",L"Audio: connect directly to the selected main");
        case SHARE_AUDIO_SENDING:return dashText(L"소리를 메인으로 전송 중",L"Sending audio to the main PC");
        case SHARE_AUDIO_RECEIVING:return dashText(L"서브 PC 소리 재생 중",L"Playing the sub PC's audio");
        case SHARE_AUDIO_DEVICE_ERROR:return dashText(L"소리: 오디오 장치를 확인하세요",L"Audio: check the audio devices");
        case SHARE_AUDIO_MUTED:return dashText(L"소리: 음소거",L"Audio: muted");
        case SHARE_AUDIO_WAITING:return dashText(L"소리 공유 준비됨 · 소리 대기",L"Audio ready · waiting for sound");
        default:return L"";
    }
}
static void dashSyncMain(const InputShareSnapshot* share) {
    HWND combo=dashControl(DASH_SHARE_MAIN);WCHAR labels[6][INPUT_SHARE_NAME+32];int devices[6],count=0,selected=0;
    lstrcpynW(labels[count],dashText(L"선택 안 함",L"None"),INPUT_SHARE_NAME+32);devices[count++]=-1;
    if(*share->localName)swprintf(labels[count],INPUT_SHARE_NAME+32,L"%ls (%ls)",share->localName,dashText(L"이 PC",L"this PC"));
    else lstrcpynW(labels[count],dashText(L"이 PC",L"This PC"),INPUT_SHARE_NAME+32);
    if(share->isMainComputer)selected=count;
    devices[count++]=0;BOOL found=share->isMainComputer || !*share->mainComputer;
    for(int device=1;device<4;device++)if(*share->computers[device].name) {
        lstrcpynW(labels[count],share->computers[device].name,INPUT_SHARE_NAME+32);devices[count]=device;
        if(dashSameComputer(share->mainComputer,share->computers[device].name)){selected=count;found=TRUE;}count++;
    }
    if(!found){swprintf(labels[count],INPUT_SHARE_NAME+32,L"%ls · %ls",share->mainComputer,dashText(L"연결 필요",L"connect"));devices[count]=4;selected=count++;}
    BOOL rebuild=SendMessageW(combo,CB_GETCOUNT,0,0)!=count;
    for(int i=0;i<count && !rebuild;i++){WCHAR text[INPUT_SHARE_NAME+32];SendMessageW(combo,CB_GETLBTEXT,i,(LPARAM)text);if(wcscmp(text,labels[i]))rebuild=TRUE;}
    if(rebuild){SendMessageW(combo,CB_RESETCONTENT,0,0);for(int i=0;i<count;i++){SendMessageW(combo,CB_ADDSTRING,0,(LPARAM)labels[i]);SendMessageW(combo,CB_SETITEMDATA,i,devices[i]);}}
    SendMessageW(combo,CB_SETCURSEL,selected,0);
}


#include "DashboardWidgets.inc"

static HWND dashAdd(const WCHAR* type,const WCHAR* text,DWORD style,int id) {
    HWND window=CreateWindowExW(0,type,text,WS_CHILD|(!wcscmp(type,L"STATIC") ? 0 : WS_TABSTOP)|style,0,0,0,0,
        dashboard.content,(HMENU)(INT_PTR)id,GetModuleHandle(NULL),NULL);
    if (!window) return NULL;
    SendMessageW(window,WM_SETFONT,(WPARAM)dashboard.bodyFont,FALSE);
    if (dashboard.controlCount < 96) dashboard.controls[dashboard.controlCount++]=window;
    dashStyleWidget(window,type,id); return window;
}
static int dashPageHeight(void) { return dashboard.page == 1 ? 486+(dashboard.gridLayout ? 48 : 0)+(dashboard.approvalVisible ? 72 : 0) : dashboard.page == 2 ? 526 : 510; }
static void dashPlace(int id,int x,int y,int width,int height,BOOL visible) {
    HWND control=dashControl(id); if (!control) return;
    RECT current; GetWindowRect(control,&current); MapWindowPoints(NULL,dashboard.content,(POINT*)&current,2);
    BOOL combo=id == DASH_PRESET || id == DASH_LANGUAGE || id == DASH_SHARE_SIDE || id == DASH_SHARE_MAIN;
    if (current.left != x || current.top != y-dashboard.scroll || current.right-current.left != width || (!combo && current.bottom-current.top != height))
        MoveWindow(control,x,y-dashboard.scroll,max(1,width),height,TRUE);
    if (((GetWindowLongPtrW(control,GWL_STYLE)&WS_VISIBLE) != 0) != (visible != FALSE)) ShowWindow(control,visible ? SW_SHOWNA : SW_HIDE);
}
static void dashLayout(void) {
    if (!dashboard.content) return;
    RECT bounds; GetClientRect(dashboard.content,&bounds);
    ShowScrollBar(dashboard.content,SB_VERT,bounds.bottom < dashPageHeight());
    GetClientRect(dashboard.content,&bounds);
    dashboard.scroll=max(0,min(max(0,dashPageHeight()-bounds.bottom),dashboard.scroll));
    int width=max(420,bounds.right-8);
    BOOL home=dashboard.page == 0,general=dashboard.page == 2,sharing=dashboard.page == 1;
    dashPlace(DASH_PRESET,width-214,22,142,220,home);
    dashPlace(DASH_VALUE_BASE+SHELL_AREA_COUNT,width-64,24,64,28,home);
    dashPlace(DASH_WINDOW_ALPHA,0,62,width,28,home);
    for (int i=0;i<SHELL_AREA_COUNT;i++) {
        int y=156+i*60;
        dashPlace(DASH_SHELL_ENABLE+i,0,y,210,32,home);
        dashPlace(DASH_SHELL_SLIDER+i,224,y+2,width-300,28,home);
        dashPlace(DASH_VALUE_BASE+i,width-66,y+2,66,28,home);
    }
    dashPlace(DASH_EXPLORER,0,26,width,32,general);
    dashPlace(DASH_POPUPS,0,64,width,32,general);
    dashPlace(DASH_STARTUP,0,102,width,32,general);
    dashPlace(DASH_GAME_PROTECTION,0,140,width,32,general);
    dashPlace(DASH_LANGUAGE,width-204,200,204,220,general);
    for (int i=0;i<3;i++) dashPlace(DASH_KEY_BASE+i,0,294+i*56,width,48,general);
    dashPlace(DASH_RESET,0,482,140,34,general);
    dashPlace(DASH_UPDATE,width-156,482,156,34,general);
    InputShareSnapshot share; InputShare_snapshot(appContext->inputShare,&share);
    int columns=share.layout == SHARE_LAYOUT_GRID ? 2 : 4,cell=(width-(columns-1)*8)/columns;
    int layoutExtra=share.layout == SHARE_LAYOUT_GRID ? 48 : 0,extra=layoutExtra+(share.pendingApproval ? 72 : 0);
    dashPlace(DASH_SHARE_ENABLE,0,0,width,32,sharing);
    dashPlace(DASH_SHARE_SIDE,width-184,64,184,220,sharing);
    dashPlace(DASH_SHARE_MAIN,96,64,width-292,220,sharing);
    for (int i=0;i<4;i++) dashPlace(DASH_SHARE_DEVICE_BASE+i,(i%columns)*(cell+8),104+(i/columns)*48,cell,44,sharing);
    dashPlace(DASH_SHARE_NAME,10,180+layoutExtra,width-224,32,sharing);
    dashPlace(DASH_SHARE_CONNECT,width-194,176+layoutExtra,96,40,sharing);
    dashPlace(DASH_SHARE_REMOVE,width-88,176+layoutExtra,88,40,sharing);
    dashPlace(DASH_SHARE_ALLOW,0,260+layoutExtra,132,32,sharing && share.pendingApproval);
    dashPlace(DASH_SHARE_DENY,142,260+layoutExtra,100,32,sharing && share.pendingApproval);
    dashPlace(DASH_SHARE_SENSITIVITY,164,228+extra,width-240,28,sharing);
    dashPlace(DASH_SHARE_SENSITIVITY_VALUE,width-66,228+extra,66,28,sharing);
    dashPlace(DASH_SHARE_TEXT,0,264+extra,(width-16)/2,32,sharing);
    dashPlace(DASH_SHARE_FILES,(width+16)/2,264+extra,(width-16)/2,32,sharing);
    dashPlace(DASH_SHARE_RECONNECT,0,302+extra,(width-16)/2,32,sharing);
    dashPlace(DASH_SHARE_EDGES,(width+16)/2,302+extra,(width-16)/2,32,sharing);
    BOOL transferring=share.computers[max(1,min(3,share.selectedComputer))].transferring;
    dashPlace(DASH_SHARE_CANCEL,(width+12)/2,416+extra,(width-12)/2,34,sharing && transferring);
    dashPlace(DASH_SHARE_KEY,0,334+extra,width,40,sharing);
    dashPlace(DASH_SHARE_AUDIO,0,378+extra,152,32,sharing);
    dashPlace(DASH_SHARE_MEDIA,160,378+extra,152,32,sharing);
    dashPlace(DASH_SHARE_AUDIO_VOLUME,320,380+extra,width-392,28,sharing);
    dashPlace(DASH_SHARE_AUDIO_VALUE,width-64,380+extra,64,28,sharing);
    dashPlace(DASH_SHARE_RETURN,0,416+extra,(width-12)/2,34,sharing);
    dashPlace(DASH_SHARE_DISCONNECT,(width+12)/2,416+extra,(width-12)/2,34,sharing && !transferring);
    dashPlace(DASH_SHARE_FORGET,0,458+extra,width,28,sharing);
    SCROLLINFO scroll={.cbSize=sizeof(scroll),.fMask=SIF_RANGE|SIF_PAGE|SIF_POS,.nMin=0,
        .nMax=dashPageHeight()-1,.nPage=(UINT)bounds.bottom,.nPos=dashboard.scroll};
    SetScrollInfo(dashboard.content,SB_VERT,&scroll,TRUE);
    InvalidateRect(dashboard.content,NULL,FALSE);
}
static RECT dashRect(int x,int y,int width,int height) { return (RECT){x,y-dashboard.scroll,x+width,y+height-dashboard.scroll}; }
static void dashLine(HDC dc,int y,int width) { RECT line=dashRect(0,y,width,1); fillUiRect(dc,&line,DASH_EDGE); }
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
            case SHARE_PROTOCOL_ERROR: return dashText(L"공유할 PC를 모두 최신 버전으로 업데이트하세요.",L"Update all sharing PCs to the latest version.");
            case SHARE_CAPACITY: return dashText(L"이 PC를 포함해 최대 4대까지 등록할 수 있습니다.",L"Up to four PCs, including this one, can be registered.");
            case SHARE_BUSY: return dashText(L"상대 PC의 진행 중인 조작을 끝내고 다시 시도하세요.",L"Finish the other PC's current control session, then try again.");
            case SHARE_EDGES_DISABLED: return dashText(L"상대 PC의 화면 경계 넘김을 켜세요.",L"Turn on screen-edge switching on the other PC.");
            case SHARE_RECORDING_ACTIVE: return dashText(L"상대 PC에서 단축키 녹화를 끝내세요.",L"Finish shortcut recording on the other PC.");
            case SHARE_PEER_NOT_READY: return dashText(L"상대 PC가 조작 요청을 거절했습니다. 상대 설정·복귀 상태를 확인하세요.",L"The other PC declined control. Check its settings and return control locally.");
            default: return dashText(L"연결할 수 없습니다. PC 이름, 공유 사용, 개인 네트워크 설정을 확인하세요.",L"Cannot connect. Check the name, sharing switch and private network on both PCs.");
        }
    }
    switch (snapshot->status) {
        case SHARE_READY: return dashText(L"연결 대기 중",L"Ready for a connection");
        case SHARE_CONNECTING: return dashText(L"PC에 연결하는 중 · 상대 PC에서 처음 한 번 허용하세요.",L"Connecting · approve once on the other PC.");
        case SHARE_APPROVAL: return dashText(L"새 PC의 연결 요청이 있습니다.",L"A new PC is requesting a connection.");
        case SHARE_RECONNECTING: return dashText(L"자동 재연결 대기 중",L"Waiting to reconnect");
        case SHARE_CONNECTED: return dashText(L"연결됨 · 화면 가장자리로 마우스를 이동하세요.",L"Connected · move the mouse across the screen edge.");
        default: return dashText(L"공유 꺼짐",L"Sharing is off");
    }
}

static void dashComputerStatus(const InputShareSnapshot* share,int device,WCHAR* text,int count) {
    if (!device) { lstrcpynW(text,share->receiving ? dashText(L"입력 받는 중",L"Receiving input") : dashText(L"이 PC",L"This PC"),count); return; }
    const InputShareComputer* pc=&share->computers[device];
    if (!*pc->name) lstrcpynW(text,dashText(L"이름 입력",L"Add computer"),count);
    else if (share->controlling && share->activeComputer == device) lstrcpynW(text,dashText(L"조작 중",L"In control"),count);
    else if (pc->pendingApproval) lstrcpynW(text,dashText(L"허용 대기",L"Awaiting approval"),count);
    else if (pc->connected) lstrcpynW(text,dashText(L"연결됨",L"Connected"),count);
    else if (pc->status == SHARE_RECONNECTING) swprintf(text,(size_t)count,effectiveLanguage(appContext) == LANGUAGE_KOREAN ? L"재연결 %u초" : L"Retry in %us",pc->reconnectSeconds);
    else if (pc->status == SHARE_CONNECTING) lstrcpynW(text,dashText(L"연결 중",L"Connecting"),count);
    else lstrcpynW(text,dashText(L"오프라인",L"Offline"),count);
}


static void dashPaintContent(HDC dc) {
    RECT bounds; GetClientRect(dashboard.content,&bounds); fillUiRect(dc,&bounds,DASH_BG);
    int width=max(420,bounds.right-8);
    if (dashboard.page == 0) {
        dashWrite(dc,dashText(L"Explorer · 창 투명도",L"Explorer / window transparency"),dashRect(0,24,width-224,28),dashboard.bodyFont,DASH_INK,DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS);
        dashWrite(dc,dashText(L"60 · 가장 투명",L"60 · most transparent"),dashRect(0,94,width/2,18),dashboard.smallFont,DASH_DIM,DT_SINGLELINE);
        dashWrite(dc,dashText(L"255 · 불투명",L"255 · opaque"),dashRect(width/2,94,width/2,18),dashboard.smallFont,DASH_DIM,DT_RIGHT|DT_SINGLELINE);
        dashLine(dc,124,width);
        dashWrite(dc,dashText(L"시스템 배경",L"System backgrounds"),dashRect(0,134,width,20),dashboard.smallFont,DASH_DIM,DT_SINGLELINE);
        dashWrite(dc,dashText(L"꺼짐 = Windows 기본",L"Off = Windows default"),dashRect(width/2,134,width/2,20),dashboard.smallFont,DASH_DIM,DT_RIGHT|DT_SINGLELINE);
        for (int i=0;i<SHELL_AREA_COUNT-1;i++) dashLine(dc,202+i*60,width);
    } else if (dashboard.page == 2) {
        dashWrite(dc,dashText(L"자동 적용",L"Automatic settings"),dashRect(0,0,width,20),dashboard.smallFont,DASH_DIM,DT_SINGLELINE);
        dashLine(dc,184,width);
        dashWrite(dc,dashText(L"언어",L"Language"),dashRect(0,200,width-220,32),dashboard.bodyFont,DASH_INK,DT_VCENTER|DT_SINGLELINE);
        dashLine(dc,250,width);
        dashWrite(dc,dashText(L"단축키 · 눌러서 녹화",L"Shortcuts · click to record"),dashRect(0,264,width,20),dashboard.smallFont,DASH_DIM,DT_SINGLELINE);
    } else {
        InputShareSnapshot share; InputShare_snapshot(appContext->inputShare,&share);
        InputShareComputer* selected=&share.computers[max(1,min(3,share.selectedComputer))];
        WCHAR status[800],transfer[420];const WCHAR* detail=NULL;
        if(selected->transferring){unsigned percent=selected->transferBytes?(unsigned)((long double)selected->transferredBytes*100/selected->transferBytes):100;swprintf(transfer,420,L"%u%% · %.1f MB/s · %ls",min(100u,percent),(double)selected->bytesPerSecond/(1024*1024),selected->transferName);detail=transfer;}
        else if(selected->transferError==ERROR_CANCELLED)detail=dashText(L"전송 취소됨 · 다시 붙여넣어 재시도",L"Transfer cancelled · paste again to retry");
        else if(selected->transferError)detail=dashText(L"전송 실패 · 원본 확인 후 다시 복사",L"Transfer failed · check the source and copy again");
        else if(selected->audioSharing) {
            if(selected->mediaSharing && selected->audioSupported && !selected->mediaSupported)
                detail=dashText(L"곡 정보는 양쪽 1.7.0 이상 필요",L"Media info needs 1.7.0 on both PCs");
            else if(selected->mediaSharing && FAILED(selected->mediaError))
                detail=dashText(L"곡 정보: Windows 미디어 세션을 확인하세요",L"Media info: check Windows media sessions");
            else detail=dashAudioStatus(selected->audioStatus);
        }
        else if(selected->connected && !selected->clipboardSupported)detail=dashText(L"클립보드는 양쪽 1.5.0 이상 필요",L"Clipboard needs 1.5.0 on both PCs");
        if(detail && share.status!=SHARE_FAILED)swprintf(status,800,L"%d/4 · %ls · %ls",max(1,share.connectedComputers),dashShareStatus(&share),detail);
        else swprintf(status,800,L"%d/4 · %ls",max(1,share.connectedComputers),dashShareStatus(&share));
        dashWrite(dc,status,dashRect(0,38,width,22),dashboard.smallFont,share.status==SHARE_FAILED?RGB(240,160,140):DASH_DIM,DT_SINGLELINE|DT_END_ELLIPSIS);
        dashWrite(dc,dashText(L"메인 PC",L"Main PC"),dashRect(0,64,88,30),dashboard.bodyFont,DASH_INK,DT_SINGLELINE|DT_VCENTER);
        int layoutExtra=share.layout == SHARE_LAYOUT_GRID ? 48 : 0,extra=layoutExtra+(share.pendingApproval ? 72 : 0);
        dashWrite(dc,dashText(L"PC 선택 · 드래그 또는 Ctrl+방향키로 배치",L"Select a PC · drag or Ctrl+arrows to arrange"),dashRect(0,154+layoutExtra,width,18),dashboard.smallFont,DASH_DIM,DT_SINGLELINE);
        drawUiShape(dc,dashRect(0,176+layoutExtra,width-204,40),DASH_CARD,DASH_EDGE,6,FALSE);
        if (share.pendingApproval) {
            WCHAR request[420]; swprintf(request,420,L"%ls  (%ls)",share.pendingName,share.pendingAddress);
            dashWrite(dc,request,dashRect(0,228+layoutExtra,width,24),dashboard.bodyFont,DASH_BLUE,DT_SINGLELINE|DT_END_ELLIPSIS);
        }
        dashWrite(dc,dashText(L"마우스 감도",L"Mouse sensitivity"),dashRect(0,228+extra,154,28),dashboard.bodyFont,DASH_INK,DT_SINGLELINE|DT_VCENTER);
    }
}
static void dashSetSlider(HWND control,int value) {
    if (SendMessageW(control,TBM_GETPOS,0,0) != value) SendMessageW(control,TBM_SETPOS,TRUE,value);
}
static void refreshDashboard(void) {
    if (!dashboard.window || !appContext || dashboard.syncing) return;
    dashboard.syncing=TRUE; App* app=appContext;
    SendMessageW(dashControl(DASH_PRESET),CB_SETCURSEL,app->settings.preset,0);
    dashSetSlider(dashControl(DASH_WINDOW_ALPHA),getCurrentAlpha(app));
    WCHAR value[64]; swprintf(value,64,L"%u",getCurrentAlpha(app));
    dashSetText(dashControl(DASH_VALUE_BASE+SHELL_AREA_COUNT),value);
    for (int i=0;i<SHELL_AREA_COUNT;i++) {
        BOOL supported=shellAreaSupported((ShellArea)i),enabled=*shellAreaSetting(app,(ShellArea)i);
        SendMessageW(dashControl(DASH_SHELL_ENABLE+i),BM_SETCHECK,enabled ? BST_CHECKED : BST_UNCHECKED,0);
        EnableWindow(dashControl(DASH_SHELL_ENABLE+i),supported);
        EnableWindow(dashControl(DASH_SHELL_SLIDER+i),supported && enabled);
        dashSetSlider(dashControl(DASH_SHELL_SLIDER+i),dashTransparency(*shellAreaAlpha(app,(ShellArea)i)));
        if (!supported) lstrcpynW(value,dashText(L"지원 안 됨",L"Unavailable"),64);
        else if (!enabled) lstrcpynW(value,dashText(L"기본",L"Default"),64);
        else swprintf(value,64,L"%d%%",dashTransparency(*shellAreaAlpha(app,(ShellArea)i)));
        dashSetText(dashControl(DASH_VALUE_BASE+i),value);
    }
    SendMessageW(dashControl(DASH_EXPLORER),BM_SETCHECK,app->settings.explorerAuto ? BST_CHECKED : BST_UNCHECKED,0);
    SendMessageW(dashControl(DASH_POPUPS),BM_SETCHECK,app->settings.popupTransparency ? BST_CHECKED : BST_UNCHECKED,0);
    SendMessageW(dashControl(DASH_STARTUP),BM_SETCHECK,app->settings.startupEnabled ? BST_CHECKED : BST_UNCHECKED,0);
    SendMessageW(dashControl(DASH_GAME_PROTECTION),BM_SETCHECK,app->settings.protectGames ? BST_CHECKED : BST_UNCHECKED,0);
    SendMessageW(dashControl(DASH_LANGUAGE),CB_SETCURSEL,app->settings.language,0);
    for (int i=0;i<3;i++) {
        DWORD modifiers=i == 0 ? app->settings.applyModifiers : i == 1 ? app->settings.restoreModifiers : app->settings.adjustModifiers;
        WCHAR shortcut[128],label[256]; shortcutToText(modifiers,tr(i == 2 ? STR_MOUSE_WHEEL : STR_MIDDLE_CLICK),shortcut,128);
        swprintf(label,256,L"%ls\n%ls",tr(i == 0 ? STR_HOTKEY_APPLY : i == 1 ? STR_HOTKEY_RESTORE : STR_HOTKEY_ADJUST),recordingAction == i+1 ? tr(i == 2 ? STR_HOLD_WHEEL : STR_HOLD_MIDDLE) : shortcut);
        dashSetText(dashControl(DASH_KEY_BASE+i),label);
    }
    InputShareSnapshot share; InputShare_snapshot(app->inputShare,&share);
    dashSyncMain(&share);
    dashboard.approvalVisible=share.pendingApproval;
    dashboard.gridLayout=share.layout == SHARE_LAYOUT_GRID; dashboard.pendingRequestId=share.pendingRequestId;
    SendMessageW(dashControl(DASH_SHARE_ENABLE),BM_SETCHECK,share.enabled ? BST_CHECKED : BST_UNCHECKED,0);
    SendMessageW(dashControl(DASH_SHARE_EDGES),BM_SETCHECK,share.edgeSwitching ? BST_CHECKED : BST_UNCHECKED,0);
    WCHAR shortcut[128],label[256]; shareKeyText(&share,shortcut,128);
    swprintf(label,256,L"%ls\n%ls",share.recordingHotkey ? shareKeyPrompt() : shareKeyTitle(),shortcut);
    dashSetText(dashControl(DASH_SHARE_KEY),label);
    SendMessageW(dashControl(DASH_SHARE_SIDE),CB_SETCURSEL,share.layout,0);
    SendMessageW(dashControl(DASH_SHARE_RECONNECT),BM_SETCHECK,share.autoReconnect ? BST_CHECKED : BST_UNCHECKED,0);
    dashSetSlider(dashControl(DASH_SHARE_SENSITIVITY),share.sensitivity ? share.sensitivity : 100);
    WCHAR sensitivity[32]; swprintf(sensitivity,32,L"%d%%",share.sensitivity ? share.sensitivity : 100); dashSetText(dashControl(DASH_SHARE_SENSITIVITY_VALUE),sensitivity);
    for (int i=0;i<4;i++) {
        int device=share.order[i]; WCHAR name[INPUT_SHARE_NAME],state[64],tile[384];
        if (*share.computers[device].name) lstrcpynW(name,share.computers[device].name,INPUT_SHARE_NAME);
        else if (!device) lstrcpynW(name,dashText(L"이 PC",L"This PC"),INPUT_SHARE_NAME);
        else swprintf(name,INPUT_SHARE_NAME,L"PC %d",device);
        dashComputerStatus(&share,device,state,64); swprintf(tile,384,L"%ls\n%ls%ls",name,state,dashSameComputer(share.mainComputer,name)?dashText(L" · 메인",L" · Main"):L""); dashSetText(dashControl(DASH_SHARE_DEVICE_BASE+i),tile);
    }
    if (!dashboard.nameDirty && GetFocus() != dashControl(DASH_SHARE_NAME)) dashSetText(dashControl(DASH_SHARE_NAME),share.peerName);
    int selected=max(1,min(3,share.selectedComputer)); InputShareComputer* pc=&share.computers[selected];
    SendMessageW(dashControl(DASH_SHARE_TEXT),BM_SETCHECK,pc->textSharing ? BST_CHECKED : BST_UNCHECKED,0);
    SendMessageW(dashControl(DASH_SHARE_FILES),BM_SETCHECK,pc->fileSharing ? BST_CHECKED : BST_UNCHECKED,0);
    EnableWindow(dashControl(DASH_SHARE_TEXT),*pc->name != 0);
    EnableWindow(dashControl(DASH_SHARE_FILES),*pc->name != 0);
    SendMessageW(dashControl(DASH_SHARE_AUDIO),BM_SETCHECK,pc->audioSharing ? BST_CHECKED : BST_UNCHECKED,0);
    EnableWindow(dashControl(DASH_SHARE_AUDIO),*pc->name != 0);
    SendMessageW(dashControl(DASH_SHARE_MEDIA),BM_SETCHECK,pc->mediaSharing ? BST_CHECKED : BST_UNCHECKED,0);
    EnableWindow(dashControl(DASH_SHARE_MEDIA),*pc->name != 0);
    EnableWindow(dashControl(DASH_SHARE_AUDIO_VOLUME),share.isMainComputer && pc->audioSharing);
    dashSetSlider(dashControl(DASH_SHARE_AUDIO_VOLUME),pc->audioVolume);
    WCHAR volume[32];swprintf(volume,32,L"%d%%",pc->audioVolume);dashSetText(dashControl(DASH_SHARE_AUDIO_VALUE),volume);
    EnableWindow(dashControl(DASH_SHARE_AUDIO_VALUE),share.isMainComputer && pc->audioSharing);
    EnableWindow(dashControl(DASH_SHARE_CONNECT),!pc->pendingApproval && pc->status != SHARE_CONNECTING);
    EnableWindow(dashControl(DASH_SHARE_DISCONNECT),pc->connected || pc->status == SHARE_CONNECTING || pc->pendingApproval || pc->status == SHARE_RECONNECTING);
    EnableWindow(dashControl(DASH_SHARE_REMOVE),*pc->name != 0 && !pc->pendingApproval);
    EnableWindow(dashControl(DASH_SHARE_RETURN),share.controlling || share.receiving);
    app->transparency.apply(&app->transparency,dashboard.window,getCurrentAlpha(app));
    dashboard.syncing=FALSE; dashLayout(); InvalidateRect(dashboard.window,NULL,FALSE);
}
static void dashScroll(int code,int position) {
    RECT bounds; GetClientRect(dashboard.content,&bounds); int previous=dashboard.scroll;
    if (code == SB_LINEUP) dashboard.scroll-=32;
    if (code == SB_LINEDOWN) dashboard.scroll+=32;
    if (code == SB_PAGEUP) dashboard.scroll-=bounds.bottom;
    if (code == SB_PAGEDOWN) dashboard.scroll+=bounds.bottom;
    if (code == SB_THUMBTRACK || code == SB_THUMBPOSITION) dashboard.scroll=position;
    dashboard.scroll=max(0,min(max(0,dashPageHeight()-bounds.bottom),dashboard.scroll));
    if (previous != dashboard.scroll) dashLayout();
}
static LRESULT CALLBACK dashboardContentProc(HWND window,UINT message,WPARAM w,LPARAM l) {
    if (message == WM_COMMAND || message == WM_HSCROLL || message == WM_NOTIFY || message == WM_CTLCOLORSTATIC ||
            message == WM_CTLCOLOREDIT || message == WM_CTLCOLORBTN || message == WM_CTLCOLORLISTBOX || message == WM_DRAWITEM || message == WM_MEASUREITEM)
        return SendMessageW(dashboard.window,message,w,l);
    if (message == WM_PAINT) { PAINTSTRUCT paint; HDC dc=BeginPaint(window,&paint); dashPaintContent(dc); EndPaint(window,&paint); return 0; }
    if (message == WM_ERASEBKGND) return 1;
    if (message == WM_VSCROLL) { dashScroll(LOWORD(w),HIWORD(w)); return 0; }
    if (message == WM_MOUSEWHEEL) { dashScroll(GET_WHEEL_DELTA_WPARAM(w) > 0 ? SB_LINEUP : SB_LINEDOWN,0); return 0; }
    return DefWindowProcW(window,message,w,l);
}
static void dashBuildControls(void) {
    dashAdd(L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_VSCROLL|CBS_OWNERDRAWFIXED|CBS_HASSTRINGS,DASH_PRESET);
    StringId presets[]={STR_PRESET_SOLID,STR_PRESET_SOFT,STR_PRESET_GLASS,STR_PRESET_GHOST,STR_CUSTOM_ALPHA};
    for (int i=0;i<5;i++) SendMessageW(dashControl(DASH_PRESET),CB_ADDSTRING,0,(LPARAM)tr(presets[i]));
    dashAdd(TRACKBAR_CLASSW,L"",TBS_HORZ|TBS_NOTICKS,DASH_WINDOW_ALPHA);
    SendMessageW(dashControl(DASH_WINDOW_ALPHA),TBM_SETRANGE,TRUE,MAKELPARAM(60,255));
    dashAdd(L"STATIC",L"",SS_RIGHT|SS_CENTERIMAGE,DASH_VALUE_BASE+SHELL_AREA_COUNT);
    for (int i=0;i<SHELL_AREA_COUNT;i++) {
        dashAdd(L"STATIC",L"",SS_RIGHT|SS_CENTERIMAGE,DASH_VALUE_BASE+i);
        dashAdd(L"BUTTON",tr(shellAreaLabel((ShellArea)i)),BS_AUTOCHECKBOX,DASH_SHELL_ENABLE+i);
        dashAdd(TRACKBAR_CLASSW,L"",TBS_HORZ|TBS_NOTICKS,DASH_SHELL_SLIDER+i);
        SendMessageW(dashControl(DASH_SHELL_SLIDER+i),TBM_SETRANGE,TRUE,MAKELPARAM(0,100));
    }
    dashAdd(L"BUTTON",tr(STR_EXPLORER_AUTO),BS_AUTOCHECKBOX,DASH_EXPLORER);
    dashAdd(L"BUTTON",tr(STR_POPUP_TRANSPARENCY),BS_AUTOCHECKBOX,DASH_POPUPS);
    dashAdd(L"BUTTON",tr(STR_RUN_AT_STARTUP),BS_AUTOCHECKBOX,DASH_STARTUP);
    dashAdd(L"BUTTON",tr(STR_GAME_PROTECTION),BS_AUTOCHECKBOX,DASH_GAME_PROTECTION);
    dashAdd(L"COMBOBOX",L"",CBS_DROPDOWNLIST|CBS_OWNERDRAWFIXED|CBS_HASSTRINGS,DASH_LANGUAGE);
    StringId languages[]={STR_LANGUAGE_SYSTEM,STR_LANGUAGE_ENGLISH,STR_LANGUAGE_KOREAN};
    for (int i=0;i<3;i++) SendMessageW(dashControl(DASH_LANGUAGE),CB_ADDSTRING,0,(LPARAM)tr(languages[i]));
    for (int i=0;i<3;i++) dashAdd(L"BUTTON",L"",BS_OWNERDRAW|BS_MULTILINE,DASH_KEY_BASE+i);
    dashAdd(L"BUTTON",tr(STR_RESET_SETTINGS),BS_OWNERDRAW,DASH_RESET);
    dashAdd(L"BUTTON",tr(STR_CHECK_FOR_UPDATES),BS_OWNERDRAW,DASH_UPDATE);
    dashAdd(L"BUTTON",dashText(L"PC 간 키보드·마우스·클립보드 공유",L"Enable keyboard, mouse and clipboard sharing"),BS_AUTOCHECKBOX,DASH_SHARE_ENABLE);
    dashAdd(L"BUTTON",dashText(L"화면 경계 넘김",L"Screen-edge switching"),BS_AUTOCHECKBOX,DASH_SHARE_EDGES);
    dashAdd(L"BUTTON",shareKeyTitle(),BS_OWNERDRAW,DASH_SHARE_KEY);
    dashAdd(L"BUTTON",dashText(L"자동 재연결",L"Reconnect automatically"),BS_AUTOCHECKBOX,DASH_SHARE_RECONNECT);
    dashAdd(L"BUTTON",dashTextSharing(),BS_AUTOCHECKBOX,DASH_SHARE_TEXT);
    dashAdd(L"BUTTON",dashFileSharing(),BS_AUTOCHECKBOX,DASH_SHARE_FILES);
    dashAdd(L"BUTTON",dashText(L"취소",L"Cancel"),BS_OWNERDRAW,DASH_SHARE_CANCEL);
    dashAdd(L"BUTTON",dashAudioSharing(),BS_AUTOCHECKBOX,DASH_SHARE_AUDIO);
    dashAdd(L"BUTTON",dashMediaSharing(),BS_AUTOCHECKBOX,DASH_SHARE_MEDIA);
    dashAdd(TRACKBAR_CLASSW,L"",TBS_HORZ|TBS_NOTICKS,DASH_SHARE_AUDIO_VOLUME);
    SendMessageW(dashControl(DASH_SHARE_AUDIO_VOLUME),TBM_SETRANGE,TRUE,MAKELPARAM(0,100));
    dashAdd(L"STATIC",L"",SS_RIGHT|SS_CENTERIMAGE,DASH_SHARE_AUDIO_VALUE);
    dashAdd(L"COMBOBOX",L"",CBS_DROPDOWNLIST|CBS_OWNERDRAWFIXED|CBS_HASSTRINGS,DASH_SHARE_MAIN);
    dashAdd(TRACKBAR_CLASSW,L"",TBS_HORZ|TBS_NOTICKS,DASH_SHARE_SENSITIVITY);
    SendMessageW(dashControl(DASH_SHARE_SENSITIVITY),TBM_SETRANGE,TRUE,MAKELPARAM(25,300));
    dashAdd(L"STATIC",L"",SS_RIGHT|SS_CENTERIMAGE,DASH_SHARE_SENSITIVITY_VALUE);
    for (int i=0;i<4;i++) dashAdd(L"BUTTON",L"",BS_OWNERDRAW|BS_MULTILINE,DASH_SHARE_DEVICE_BASE+i);
    dashAdd(L"EDIT",L"",ES_AUTOHSCROLL,DASH_SHARE_NAME);
    SendMessageW(dashControl(DASH_SHARE_NAME),EM_SETLIMITTEXT,INPUT_SHARE_NAME-1,0);
    SendMessageW(dashControl(DASH_SHARE_NAME),EM_SETCUEBANNER,TRUE,(LPARAM)L"DESKTOP-NAME");
    dashAdd(L"BUTTON",dashText(L"연결",L"Connect"),BS_OWNERDRAW,DASH_SHARE_CONNECT);
    dashAdd(L"BUTTON",dashText(L"지우기",L"Remove"),BS_OWNERDRAW,DASH_SHARE_REMOVE);
    dashAdd(L"COMBOBOX",L"",CBS_DROPDOWNLIST|CBS_OWNERDRAWFIXED|CBS_HASSTRINGS,DASH_SHARE_SIDE);
    SendMessageW(dashControl(DASH_SHARE_SIDE),CB_ADDSTRING,0,(LPARAM)dashText(L"가로 4대",L"Four in a row"));
    SendMessageW(dashControl(DASH_SHARE_SIDE),CB_ADDSTRING,0,(LPARAM)L"2 × 2");
    dashAdd(L"BUTTON",dashText(L"연결 해제",L"Disconnect"),BS_OWNERDRAW,DASH_SHARE_DISCONNECT);
    dashAdd(L"BUTTON",dashText(L"허용 기록 지우기",L"Forget approvals"),BS_OWNERDRAW,DASH_SHARE_FORGET);
    dashAdd(L"BUTTON",dashText(L"공유 허용",L"Allow sharing"),BS_OWNERDRAW,DASH_SHARE_ALLOW);
    dashAdd(L"BUTTON",dashText(L"거절",L"Decline"),BS_OWNERDRAW,DASH_SHARE_DENY);
    dashAdd(L"BUTTON",dashText(L"이 PC 복귀 (Ctrl+Alt+F12)",L"Return (Ctrl+Alt+F12)"),BS_OWNERDRAW,DASH_SHARE_RETURN);
}

static void dashRebuildLabels(void) {
    for (int i=0;i<dashboard.controlCount;i++) DestroyWindow(dashboard.controls[i]);
    dashboard.controlCount=0; dashBuildControls(); refreshDashboard();
    SetWindowTextW(GetDlgItem(dashboard.window,DASH_NAV_HOME),dashText(L"투명도",L"Transparency"));
    SetWindowTextW(GetDlgItem(dashboard.window,DASH_NAV_SHARE),dashText(L"PC 공유",L"PC sharing"));
    SetWindowTextW(GetDlgItem(dashboard.window,DASH_NAV_GENERAL),dashText(L"설정",L"Settings"));
}


static LRESULT CALLBACK dashboardProc(HWND window,UINT message,WPARAM w,LPARAM l) {
    App* app=appContext;
    if (message == WM_NCCALCSIZE) return 0;
    if (message == WM_NCHITTEST) {
        POINT point={(short)LOWORD(l),(short)HIWORD(l)}; ScreenToClient(window,&point);
        RECT bounds; GetClientRect(window,&bounds);
        if (!IsZoomed(window)) {
            BOOL left=point.x < 6,right=point.x >= bounds.right-6,top=point.y < 6,bottom=point.y >= bounds.bottom-6;
            if (top) return left ? HTTOPLEFT : right ? HTTOPRIGHT : HTTOP;
            if (bottom) return left ? HTBOTTOMLEFT : right ? HTBOTTOMRIGHT : HTBOTTOM;
            if (left || right) return left ? HTLEFT : HTRIGHT;
        }
        return point.y < 44 && point.x < bounds.right-48 ? HTCAPTION : HTCLIENT;
    }
    if (message == WM_CLOSE) {
        if (app && InputShare_isRecordingHotkey(app->inputShare)) InputShare_recordHotkey(app->inputShare,FALSE);
        if (inlineEditorWindow == window) { recordingAction=HOTKEY_ACTION_NONE; inlineEditorWindow=NULL; }
        ShowWindow(window,SW_HIDE); return 0;
    }
    if (message == WM_GETMINMAXINFO) {
        MINMAXINFO* info=(MINMAXINFO*)l; info->ptMinTrackSize=(POINT){520,440};
        MONITORINFO monitor={.cbSize=sizeof(monitor)};
        if (GetMonitorInfoW(MonitorFromWindow(window,MONITOR_DEFAULTTONEAREST),&monitor)) {
            info->ptMaxPosition=(POINT){monitor.rcWork.left-monitor.rcMonitor.left,monitor.rcWork.top-monitor.rcMonitor.top};
            info->ptMaxSize=(POINT){monitor.rcWork.right-monitor.rcWork.left,monitor.rcWork.bottom-monitor.rcWork.top};
        }
        return 0;
    }
    if (message == WM_SIZE && dashboard.content) {
        RECT bounds; GetClientRect(window,&bounds);
        MoveWindow(dashboard.content,16,94,max(1,bounds.right-32),max(1,bounds.bottom-124),TRUE);
        for (int i=0;i<3;i++) MoveWindow(GetDlgItem(window,DASH_NAV_HOME+i),16+i*((bounds.right-32)/3),46,(bounds.right-32)/3,34,TRUE);
        MoveWindow(GetDlgItem(window,DASH_CLOSE),bounds.right-44,8,30,28,TRUE);
        dashLayout(); return 0;
    }
    if (message == WM_ERASEBKGND) return 1;
    if (message == WM_PAINT) {
        PAINTSTRUCT paint; HDC dc=BeginPaint(window,&paint); RECT bounds; GetClientRect(window,&bounds);
        fillUiRect(dc,&bounds,DASH_BG);
        dashWrite(dc,L"System Transparency",(RECT){18,9,bounds.right-50,36},dashboard.sectionFont,DASH_INK,DT_SINGLELINE|DT_VCENTER);
        RECT line={16,80,bounds.right-16,81}; fillUiRect(dc,&line,DASH_EDGE);
        dashWrite(dc,dashText(L"변경사항 자동 저장",L"Changes save automatically"),(RECT){18,bounds.bottom-24,bounds.right-18,bounds.bottom-6},dashboard.smallFont,DASH_DIM,DT_SINGLELINE);
        EndPaint(window,&paint); return 0;
    }
    if (message == WM_CTLCOLORSTATIC || message == WM_CTLCOLOREDIT || message == WM_CTLCOLORBTN || message == WM_CTLCOLORLISTBOX) {
        BOOL edit=message == WM_CTLCOLOREDIT || message == WM_CTLCOLORLISTBOX;
        int id=GetDlgCtrlID((HWND)l); COLORREF color=DASH_INK;
        if (id >= DASH_VALUE_BASE && id < DASH_VALUE_BASE+SHELL_AREA_COUNT) {
            int area=id-DASH_VALUE_BASE;
            color=app && *shellAreaSetting(app,(ShellArea)area) && shellAreaSupported((ShellArea)area) ? DASH_BLUE : DASH_DIM;
        } else if (id == DASH_VALUE_BASE+SHELL_AREA_COUNT || id == DASH_SHARE_SENSITIVITY_VALUE) color=DASH_BLUE;
        else if(id==DASH_SHARE_AUDIO_VALUE)color=IsWindowEnabled((HWND)l)?DASH_BLUE:DASH_DIM;
        SetTextColor((HDC)w,color); SetBkColor((HDC)w,edit ? DASH_CARD : DASH_BG);
        return (LRESULT)(edit ? dashboard.card : dashboard.background);
    }
    if (message == WM_MEASUREITEM && ((MEASUREITEMSTRUCT*)l)->CtlType == ODT_COMBOBOX) {
        ((MEASUREITEMSTRUCT*)l)->itemHeight=30; return TRUE;
    }
    if (message == WM_NOTIFY && ((NMHDR*)l)->code == (UINT)NM_CUSTOMDRAW) {
        NMCUSTOMDRAW* draw=(NMCUSTOMDRAW*)l; int id=GetDlgCtrlID(draw->hdr.hwndFrom);
        if (id == DASH_WINDOW_ALPHA || id == DASH_SHARE_SENSITIVITY || id == DASH_SHARE_AUDIO_VOLUME || (id >= DASH_SHELL_SLIDER && id < DASH_SHELL_SLIDER+SHELL_AREA_COUNT)) {
            if (draw->dwDrawStage == CDDS_PREPAINT) return CDRF_NOTIFYITEMDRAW;
            BOOL enabled=IsWindowEnabled(draw->hdr.hwndFrom);
            if (draw->dwDrawStage == CDDS_ITEMPREPAINT && draw->dwItemSpec == TBCD_CHANNEL) {
                RECT track=draw->rc; int center=(track.top+track.bottom)/2; track.top=center-2; track.bottom=center+2;
                drawUiShape(draw->hdc,track,DASH_EDGE,DASH_EDGE,4,FALSE);
                int minimum=(int)SendMessageW(draw->hdr.hwndFrom,TBM_GETRANGEMIN,0,0),maximum=(int)SendMessageW(draw->hdr.hwndFrom,TBM_GETRANGEMAX,0,0),value=(int)SendMessageW(draw->hdr.hwndFrom,TBM_GETPOS,0,0);
                track.right=track.left+(track.right-track.left)*(value-minimum)/max(1,maximum-minimum);
                if (track.right > track.left) drawUiShape(draw->hdc,track,enabled ? DASH_BLUE : DASH_EDGE,enabled ? DASH_BLUE : DASH_EDGE,4,FALSE);
                return CDRF_SKIPDEFAULT;
            }
            if (draw->dwDrawStage == CDDS_ITEMPREPAINT && draw->dwItemSpec == TBCD_THUMB) {
                RECT thumb=draw->rc; int x=(thumb.left+thumb.right)/2,y=(thumb.top+thumb.bottom)/2;
                drawUiShape(draw->hdc,(RECT){x-5,y-6,x+5,y+6},enabled ? DASH_INK : DASH_DIM,enabled ? DASH_INK : DASH_DIM,8,FALSE); return CDRF_SKIPDEFAULT;
            }
        }
    }
    if (message == WM_DRAWITEM) {
        DRAWITEMSTRUCT* draw=(DRAWITEMSTRUCT*)l;
        BOOL disabled=(draw->itemState&ODS_DISABLED) != 0,hover=GetPropW(draw->hwndItem,L"Dashboard.Hover") != NULL;
        if (draw->CtlType == ODT_COMBOBOX) {
            WCHAR text[INPUT_SHARE_NAME+32]={0}; if (draw->itemID != (UINT)-1) SendMessageW(draw->hwndItem,CB_GETLBTEXT,draw->itemID,(LPARAM)text);
            fillUiRect(draw->hDC,&draw->rcItem,(draw->itemState&ODS_SELECTED) ? UI_PANEL_HOVER : DASH_CARD);
            RECT rect=draw->rcItem; rect.left+=10;
            dashWrite(draw->hDC,text,rect,dashboard.bodyFont,DASH_INK,DT_SINGLELINE|DT_VCENTER); return TRUE;
        }
        WCHAR text[512]; GetWindowTextW(draw->hwndItem,text,512);
        if (draw->CtlID >= DASH_SHARE_DEVICE_BASE && draw->CtlID < DASH_SHARE_DEVICE_BASE+4) {
            int position=(int)draw->CtlID-DASH_SHARE_DEVICE_BASE;
            InputShareSnapshot share; InputShare_snapshot(app->inputShare,&share); int device=share.order[position];
            BOOL chosen=device > 0 && device == share.selectedComputer;
            BOOL active=share.controlling && share.activeComputer == device;
            COLORREF border=dashboard.draggingDevice && dashboard.dragOver == position ? DASH_BLUE : active ? DASH_BLUE : chosen ? DASH_EDGE : DASH_CARD;
            drawUiShape(draw->hDC,draw->rcItem,hover ? UI_PANEL_HOVER : DASH_CARD,border,4,FALSE);
            RECT title=draw->rcItem; InflateRect(&title,-8,0); title.top+=6; title.bottom=title.top+22;
            WCHAR* split=wcschr(text,L'\n'); if (split) *split=0;
            dashWrite(draw->hDC,text,title,dashboard.bodyFont,DASH_INK,DT_SINGLELINE|DT_END_ELLIPSIS|DT_CENTER);
            if (split) { title.top+=22; title.bottom+=18; dashWrite(draw->hDC,split+1,title,dashboard.smallFont,share.computers[device].connected ? RGB(110,205,160) : DASH_DIM,DT_SINGLELINE|DT_END_ELLIPSIS|DT_CENTER); }
            if (draw->itemState&ODS_FOCUS) { RECT focus=draw->rcItem; InflateRect(&focus,-2,-2); DrawFocusRect(draw->hDC,&focus); }
            return TRUE;
        }
        if (draw->CtlID == DASH_CLOSE) lstrcpyW(text,L"×");
        BOOL nav=draw->CtlID >= DASH_NAV_HOME && draw->CtlID <= DASH_NAV_GENERAL;
        BOOL selected=nav && dashboard.page == (int)draw->CtlID-DASH_NAV_HOME;
        COLORREF fill=hover || (draw->itemState&ODS_SELECTED) ? UI_PANEL_HOVER : nav || draw->CtlID == DASH_CLOSE ? DASH_BG : DASH_CARD;
        fillUiRect(draw->hDC,&draw->rcItem,fill);
        RECT rect=draw->rcItem; InflateRect(&rect,-10,-2);
        WCHAR* split=wcschr(text,L'\n');
        if (split) {
            *split=0; RECT title=rect; title.top+=2; title.bottom=title.top+18;
            dashWrite(draw->hDC,text,title,dashboard.smallFont,DASH_DIM,DT_SINGLELINE|DT_END_ELLIPSIS);
            rect.top+=21; dashWrite(draw->hDC,split+1,rect,dashboard.bodyFont,disabled ? DASH_DIM : DASH_INK,DT_SINGLELINE|DT_END_ELLIPSIS);
        } else dashWrite(draw->hDC,text,rect,dashboard.bodyFont,disabled ? DASH_DIM : selected ? DASH_BLUE : DASH_INK,DT_SINGLELINE|DT_VCENTER|DT_CENTER|DT_END_ELLIPSIS);
        if (selected) { RECT line=draw->rcItem; line.top=line.bottom-2; fillUiRect(draw->hDC,&line,DASH_BLUE); }
        if (draw->itemState&ODS_FOCUS) DrawFocusRect(draw->hDC,&rect);
        return TRUE;
    }
    if (message == WM_COMMAND && LOWORD(w) == DASH_CLOSE) { SendMessageW(window,WM_CLOSE,0,0); return 0; }
    if (!app) return DefWindowProcW(window,message,w,l);
    if (message == WM_HSCROLL && !dashboard.syncing) {
        int id=GetDlgCtrlID((HWND)l),value=(int)SendMessageW((HWND)l,TBM_GETPOS,0,0);
        if (id == DASH_WINDOW_ALPHA && value != getCurrentAlpha(app)) saveMenuAlpha(value);
        if (id >= DASH_SHELL_SLIDER && id < DASH_SHELL_SLIDER+SHELL_AREA_COUNT) {
            ShellArea area=(ShellArea)(id-DASH_SHELL_SLIDER);
            if (*shellAreaSetting(app,area) && value != dashTransparency(*shellAreaAlpha(app,area))) setShellAlpha(app,area,dashAlpha(value));
        }
        if (id == DASH_SHARE_SENSITIVITY) InputShare_setSensitivity(app->inputShare,value);
        if(id==DASH_SHARE_AUDIO_VOLUME){InputShareSnapshot share;InputShare_snapshot(app->inputShare,&share);if(share.isMainComputer && share.computers[share.selectedComputer].audioSharing)InputShare_setAudioVolume(app->inputShare,share.selectedComputer,value);}
        refreshDashboard(); return 0;
    }
    if (message == WM_COMMAND && !dashboard.syncing) {
        int id=LOWORD(w), notification=HIWORD(w);
        if (id == IDOK && dashboard.page == 1 && GetFocus() == dashControl(DASH_SHARE_NAME)) id=DASH_SHARE_CONNECT;
        if (id == DASH_SHARE_NAME && notification == EN_CHANGE) { dashboard.nameDirty=TRUE; return 0; }
        if (id == IDCANCEL) {
            if (InputShare_isRecordingHotkey(app->inputShare)) { InputShare_recordHotkey(app->inputShare,FALSE); refreshDashboard(); return 0; }
            if (recordingAction) { recordingAction=HOTKEY_ACTION_NONE; refreshDashboard(); }
            else ShowWindow(window,SW_HIDE);
            return 0;
        }
        if (id == DASH_NAV_HOME || id == DASH_NAV_SHARE || id == DASH_NAV_GENERAL) {
            if (InputShare_isRecordingHotkey(app->inputShare)) InputShare_recordHotkey(app->inputShare,FALSE);
            recordingAction=HOTKEY_ACTION_NONE; dashboard.page=id-DASH_NAV_HOME; dashboard.scroll=0;
            dashLayout(); refreshDashboard(); return 0;
        }
        if (notification == BN_CLICKED) {
            if (id >= DASH_SHARE_DEVICE_BASE && id < DASH_SHARE_DEVICE_BASE+4) {
                InputShareSnapshot share; InputShare_snapshot(app->inputShare,&share); int device=share.order[id-DASH_SHARE_DEVICE_BASE];
                if (device > 0) { InputShare_selectComputer(app->inputShare,device); dashboard.nameDirty=FALSE; }
            }
            if (id >= DASH_SHELL_ENABLE && id < DASH_SHELL_ENABLE+SHELL_AREA_COUNT) toggleShellArea(app,(ShellArea)(id-DASH_SHELL_ENABLE));
            if (id == DASH_EXPLORER) { app->settings.explorerAuto=!app->settings.explorerAuto; app->applyExplorerAutoAll(app); }
            if (id == DASH_POPUPS) { app->settings.popupTransparency=!app->settings.popupTransparency; app->applyExplorerAutoAll(app); }
            if (id == DASH_STARTUP) { app->settings.startupEnabled=!app->settings.startupEnabled; if (app->settings.startupEnabled) registerStartupTask(); else unregisterStartupTask(); }
            if (id == DASH_GAME_PROTECTION) setGameProtection(app,!app->settings.protectGames);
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
            if (id == DASH_SHARE_ALLOW || id == DASH_SHARE_DENY) {
                InputShare_approveRequest(app->inputShare,dashboard.clickedRequestId ? dashboard.clickedRequestId : dashboard.pendingRequestId,id == DASH_SHARE_ALLOW);
                dashboard.clickedRequestId=0;
            }
            if (id == DASH_SHARE_RETURN) InputShare_return(app->inputShare);
            if (id == DASH_SHARE_EDGES) { InputShareSnapshot share; InputShare_snapshot(app->inputShare,&share); InputShare_setEdgeSwitching(app->inputShare,!share.edgeSwitching); }
            if (id == DASH_SHARE_KEY) { recordingAction=HOTKEY_ACTION_NONE; InputShare_recordHotkey(app->inputShare,!InputShare_isRecordingHotkey(app->inputShare)); }
            if (id == DASH_SHARE_RECONNECT) { InputShareSnapshot share; InputShare_snapshot(app->inputShare,&share); InputShare_setAutoReconnect(app->inputShare,!share.autoReconnect); }
            if (id == DASH_SHARE_TEXT || id == DASH_SHARE_FILES) {
                InputShareSnapshot share; InputShare_snapshot(app->inputShare,&share);
                InputShareComputer* pc=&share.computers[share.selectedComputer];
                InputShare_setClipboardSharing(app->inputShare,share.selectedComputer,id == DASH_SHARE_TEXT ? !pc->textSharing : pc->textSharing,id == DASH_SHARE_FILES ? !pc->fileSharing : pc->fileSharing);
            }
            if (id == DASH_SHARE_CANCEL) { InputShareSnapshot share; InputShare_snapshot(app->inputShare,&share); InputShare_cancelTransfer(app->inputShare,share.selectedComputer); }
            if (id == DASH_SHARE_AUDIO) { InputShareSnapshot share;InputShare_snapshot(app->inputShare,&share);InputShare_setAudioSharing(app->inputShare,share.selectedComputer,!share.computers[share.selectedComputer].audioSharing); }
            if (id == DASH_SHARE_MEDIA) { InputShareSnapshot share;InputShare_snapshot(app->inputShare,&share);InputShare_setMediaSharing(app->inputShare,share.selectedComputer,!share.computers[share.selectedComputer].mediaSharing); }
            if (id == DASH_SHARE_REMOVE) { InputShareSnapshot share; InputShare_snapshot(app->inputShare,&share); InputShare_setComputer(app->inputShare,share.selectedComputer,L""); dashboard.nameDirty=FALSE; }
            if ((id >= DASH_EXPLORER && id <= DASH_STARTUP) || id == DASH_RESET) app->settings.save(&app->settings);
            if (id == DASH_RESET) dashRebuildLabels(); else refreshDashboard();
            return 0;
        }
        if (notification == CBN_SELCHANGE) {
            LRESULT selected=SendMessageW(dashControl(id),CB_GETCURSEL,0,0);
            if (selected == CB_ERR) { refreshDashboard(); return 0; }
            if (id == DASH_PRESET && selected <= PRESET_CUSTOM) {
                app->settings.preset=(TransparencyPreset)selected; app->settings.save(&app->settings); app->applyExplorerAutoAll(app);
            }
            if (id == DASH_LANGUAGE && selected <= LANGUAGE_KOREAN) {
                app->settings.language=(LanguageMode)selected; app->settings.save(&app->settings); dashRebuildLabels(); return 0;
            }
            if (id == DASH_SHARE_SIDE && selected < 2) InputShare_setLayout(app->inputShare,(InputShareLayout)selected);
            if (id == DASH_SHARE_MAIN) { LRESULT device=SendMessageW(dashControl(id),CB_GETITEMDATA,selected,0);if(device>=-1 && device<=3)InputShare_setMainComputer(app->inputShare,(int)device); }
            refreshDashboard(); return 0;
        }
    }
    return DefWindowProcW(window,message,w,l);
}


static void showDashboard(App* app,int page) {
    if (!app) return;
    if (!dashboard.window) {
        dashboard.dragFrom=dashboard.dragOver=-1;
        ensureUiResources(); INITCOMMONCONTROLSEX common={sizeof(common),ICC_BAR_CLASSES|ICC_STANDARD_CLASSES}; InitCommonControlsEx(&common);
        dashboard.background=CreateSolidBrush(DASH_BG); dashboard.card=CreateSolidBrush(DASH_CARD);
        dashboard.titleFont=CreateFontW(-18,0,0,0,FW_SEMIBOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
        dashboard.sectionFont=CreateFontW(-15,0,0,0,FW_SEMIBOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
        dashboard.bodyFont=CreateFontW(-14,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
        dashboard.smallFont=CreateFontW(-12,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
        WNDCLASSW wc={.lpfnWndProc=dashboardProc,.hInstance=GetModuleHandle(NULL),.hCursor=LoadCursor(NULL,IDC_ARROW),.lpszClassName=L"SystemTransparency.Dashboard"}; RegisterClassW(&wc);
        wc.lpfnWndProc=dashboardContentProc; wc.lpszClassName=L"SystemTransparency.Dashboard.Content"; RegisterClassW(&wc);
        RECT work; SystemParametersInfoW(SPI_GETWORKAREA,0,&work,0);
        int width=min(640,work.right-work.left),height=min(660,work.bottom-work.top);
        dashboard.window=CreateWindowExW(WS_EX_APPWINDOW,L"SystemTransparency.Dashboard",L"System Transparency",
            WS_POPUP|WS_THICKFRAME|WS_SYSMENU|WS_MINIMIZEBOX|WS_MAXIMIZEBOX|WS_CLIPCHILDREN,
            work.left+(work.right-work.left-width)/2,work.top+(work.bottom-work.top-height)/2,width,height,app->trayWindow,NULL,GetModuleHandle(NULL),NULL);
        if (!dashboard.window) return;
        polishDialog(dashboard.window);
        SetWindowPos(dashboard.window,NULL,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOZORDER|SWP_FRAMECHANGED);
        for (int i=0;i<3;i++) {
            const WCHAR* label=i == 0 ? dashText(L"투명도",L"Transparency") : i == 1 ? dashText(L"PC 공유",L"PC sharing") : dashText(L"설정",L"Settings");
            HWND button=CreateWindowW(L"BUTTON",label,WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_OWNERDRAW,
                16+i*((width-32)/3),46,(width-32)/3,34,dashboard.window,(HMENU)(INT_PTR)(DASH_NAV_HOME+i),GetModuleHandle(NULL),NULL);
            SendMessageW(button,WM_SETFONT,(WPARAM)dashboard.bodyFont,FALSE); dashStyleWidget(button,L"BUTTON",DASH_NAV_HOME+i);
        }
        HWND close=CreateWindowW(L"BUTTON",dashText(L"닫기",L"Close"),WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_OWNERDRAW,width-44,8,30,28,dashboard.window,(HMENU)(INT_PTR)DASH_CLOSE,GetModuleHandle(NULL),NULL);
        SendMessageW(close,WM_SETFONT,(WPARAM)dashboard.bodyFont,FALSE); dashStyleWidget(close,L"BUTTON",DASH_CLOSE);
        dashboard.content=CreateWindowExW(WS_EX_CONTROLPARENT,L"SystemTransparency.Dashboard.Content",L"",WS_CHILD|WS_VISIBLE|WS_CLIPCHILDREN|WS_VSCROLL,
            16,94,width-32,height-124,dashboard.window,NULL,GetModuleHandle(NULL),NULL);
        dashBuildControls();
    }
    dashboard.page=page >= 0 && page <= 2 ? page : 0; dashboard.scroll=0; refreshDashboard();
    ShowWindow(dashboard.window,IsIconic(dashboard.window) ? SW_RESTORE : SW_SHOW); SetForegroundWindow(dashboard.window);
}
static void destroyDashboard(void) {
    if (!dashboard.window) return;
    if (inlineEditorWindow == dashboard.window) { recordingAction=HOTKEY_ACTION_NONE; inlineEditorWindow=NULL; }
    DestroyWindow(dashboard.window);
    DeleteObject(dashboard.titleFont); DeleteObject(dashboard.sectionFont); DeleteObject(dashboard.bodyFont); DeleteObject(dashboard.smallFont);
    DeleteObject(dashboard.background); DeleteObject(dashboard.card); ZeroMemory(&dashboard,sizeof(dashboard));
}
