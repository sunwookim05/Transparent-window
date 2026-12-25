/* Keep Win32 keyboard/checkbox semantics while painting the tray-menu theme. */
static BOOL dashToggleId(int id) {
    return (id >= DASH_SHELL_ENABLE && id < DASH_SHELL_ENABLE+SHELL_AREA_COUNT) ||
        id == DASH_EXPLORER || id == DASH_POPUPS || id == DASH_STARTUP || id == DASH_GAME_PROTECTION ||
        id == DASH_SHARE_ENABLE || id == DASH_SHARE_EDGES || id == DASH_SHARE_RECONNECT || id == DASH_SHARE_TEXT || id == DASH_SHARE_FILES || id == DASH_SHARE_AUDIO || id == DASH_SHARE_MEDIA;
}
static void dashWrite(HDC dc,const WCHAR* text,RECT rect,HFONT font,COLORREF color,UINT flags) {
    HGDIOBJ old=SelectObject(dc,font); SetTextColor(dc,color); SetBkMode(dc,TRANSPARENT);
    DrawTextW(dc,text,-1,&rect,flags|DT_NOPREFIX); SelectObject(dc,old);
}
static void dashSetText(HWND window,const WCHAR* text) {
    WCHAR current[512]; GetWindowTextW(window,current,512);
    if (wcscmp(current,text)) SetWindowTextW(window,text);
}
static int dashTransparency(BYTE alpha) { return transparencyPercent(alpha); }
static BYTE dashAlpha(int percent) {
    return (BYTE)max(0,min(255,255-(max(0,min(100,percent))*255+50)/100));
}
static void dashPaintToggle(HWND window,HDC dc) {
    RECT bounds; GetClientRect(window,&bounds); fillUiRect(dc,&bounds,DASH_BG);
    BOOL enabled=IsWindowEnabled(window),checked=SendMessageW(window,BM_GETCHECK,0,0) == BST_CHECKED;
    WCHAR label[256]; GetWindowTextW(window,label,256);
    RECT text=bounds; text.right-=46;
    dashWrite(dc,label,text,dashboard.bodyFont,enabled ? DASH_INK : DASH_DIM,DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS);
    int y=(bounds.bottom-18)/2,x=bounds.right-36;
    RECT track={x,y,x+34,y+18};
    COLORREF fill=checked && enabled ? DASH_BLUE : DASH_EDGE;
    drawUiShape(dc,track,fill,fill,18,FALSE);
    int knob=x+(checked ? 19 : 3);
    drawUiShape(dc,(RECT){knob,y+3,knob+12,y+15},enabled ? DASH_INK : DASH_DIM,enabled ? DASH_INK : DASH_DIM,12,TRUE);
    if (GetFocus() == window) { RECT focus=bounds; InflateRect(&focus,-1,-1); DrawFocusRect(dc,&focus); }
}
static void dashPaintCombo(HWND window,HDC dc) {
    RECT bounds; GetClientRect(window,&bounds);
    BOOL enabled=IsWindowEnabled(window),focused=GetFocus() == window;
    drawUiShape(dc,bounds,DASH_CARD,focused ? DASH_BLUE : DASH_EDGE,6,FALSE);
    WCHAR text[256]={0}; LRESULT selected=SendMessageW(window,CB_GETCURSEL,0,0);
    if (selected != CB_ERR) SendMessageW(window,CB_GETLBTEXT,selected,(LPARAM)text);
    RECT label=bounds; label.left+=10; label.right-=28;
    dashWrite(dc,text,label,dashboard.bodyFont,enabled ? DASH_INK : DASH_DIM,DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS);
    RECT arrow={bounds.right-24,0,bounds.right-8,bounds.bottom};
    dashWrite(dc,L"⌄",arrow,dashboard.bodyFont,DASH_DIM,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
}
static LRESULT CALLBACK dashWidgetProc(HWND window,UINT message,WPARAM w,LPARAM l,UINT_PTR id,DWORD_PTR kind) {
    (void)id;
    int control=GetDlgCtrlID(window);
    if ((control == DASH_SHARE_ALLOW || control == DASH_SHARE_DENY) &&
            (message == WM_LBUTTONDOWN || (message == WM_KEYDOWN && (w == VK_SPACE || w == VK_RETURN)))) dashboard.clickedRequestId=dashboard.pendingRequestId;
    if (control >= DASH_SHARE_DEVICE_BASE && control < DASH_SHARE_DEVICE_BASE+4) {
        if (message == WM_LBUTTONDOWN) {
            dashboard.dragFrom=control-DASH_SHARE_DEVICE_BASE; dashboard.dragOver=dashboard.dragFrom;
            dashboard.draggingDevice=FALSE; dashboard.dragOrigin=(POINT){(short)LOWORD(l),(short)HIWORD(l)}; ClientToScreen(window,&dashboard.dragOrigin); SetFocus(window);
            SetCapture(window); SendMessageW(window,BM_SETSTATE,TRUE,0); return 0;
        }
        if (message == WM_MOUSEMOVE && dashboard.dragFrom >= 0 && GetCapture() == window) {
            POINT point={(short)LOWORD(l),(short)HIWORD(l)}; ClientToScreen(window,&point);
            if (abs(point.x-dashboard.dragOrigin.x) > GetSystemMetrics(SM_CXDRAG) || abs(point.y-dashboard.dragOrigin.y) > GetSystemMetrics(SM_CYDRAG)) dashboard.draggingDevice=TRUE;
            dashboard.dragOver=-1;
            for (int i=0;i<4;i++) { RECT rect; GetWindowRect(dashControl(DASH_SHARE_DEVICE_BASE+i),&rect); if (PtInRect(&rect,point)) dashboard.dragOver=i; InvalidateRect(dashControl(DASH_SHARE_DEVICE_BASE+i),NULL,FALSE); }
            if (dashboard.draggingDevice) SetCursor(LoadCursor(NULL,IDC_SIZEALL));
            return 0;
        }
        if (message == WM_LBUTTONUP && dashboard.dragFrom >= 0 && GetCapture() == window) {
            int from=dashboard.dragFrom,to=-1; BOOL dragged=dashboard.draggingDevice;
            POINT point={(short)LOWORD(l),(short)HIWORD(l)}; ClientToScreen(window,&point);
            for (int i=0;i<4;i++) { RECT rect; GetWindowRect(dashControl(DASH_SHARE_DEVICE_BASE+i),&rect); if (PtInRect(&rect,point)) to=i; }
            dashboard.dragFrom=dashboard.dragOver=-1; dashboard.draggingDevice=FALSE; SendMessageW(window,BM_SETSTATE,FALSE,0); ReleaseCapture();
            if (dragged && to >= 0 && to != from) InputShare_swapPositions(appContext->inputShare,from,to);
            else if (!dragged) {
                InputShareSnapshot share; InputShare_snapshot(appContext->inputShare,&share);
                if (share.order[from] > 0) { InputShare_selectComputer(appContext->inputShare,share.order[from]); dashboard.nameDirty=FALSE; }
            }
            refreshDashboard(); return 0;
        }
        if (message == WM_CAPTURECHANGED && dashboard.dragFrom == control-DASH_SHARE_DEVICE_BASE) {
            dashboard.dragFrom=dashboard.dragOver=-1; dashboard.draggingDevice=FALSE; SendMessageW(window,BM_SETSTATE,FALSE,0);
            InvalidateRect(dashboard.content,NULL,FALSE);
        }
        if (message == WM_KEYDOWN && (GetKeyState(VK_CONTROL)&0x8000)) {
            InputShareSnapshot share; InputShare_snapshot(appContext->inputShare,&share);
            int from=control-DASH_SHARE_DEVICE_BASE,columns=share.layout == SHARE_LAYOUT_GRID ? 2 : 4;
            int x=from%columns,y=from/columns;
            if (w == VK_LEFT) x--; else if (w == VK_RIGHT) x++; else if (w == VK_UP) y--; else if (w == VK_DOWN) y++; else return DefSubclassProc(window,message,w,l);
            if (x >= 0 && x < columns && y >= 0 && y < 4/columns) { int to=y*columns+x; InputShare_swapPositions(appContext->inputShare,from,to); refreshDashboard(); SetFocus(dashControl(DASH_SHARE_DEVICE_BASE+to)); }
            return 0;
        }
    }
    if ((kind == 1 || kind == 2) && (message == WM_PAINT || message == WM_PRINTCLIENT)) {
        PAINTSTRUCT paint; HDC dc=message == WM_PRINTCLIENT ? (HDC)w : BeginPaint(window,&paint);
        if (kind == 1) dashPaintToggle(window,dc); else dashPaintCombo(window,dc);
        if (message == WM_PAINT) EndPaint(window,&paint);
        return 0;
    }
    if (kind && message == WM_ERASEBKGND) return 1;
    if (message == WM_MOUSEMOVE && !GetPropW(window,L"Dashboard.Hover")) {
        SetPropW(window,L"Dashboard.Hover",(HANDLE)1);
        TRACKMOUSEEVENT track={sizeof(track),TME_LEAVE,window,0}; TrackMouseEvent(&track);
        InvalidateRect(window,NULL,FALSE);
    }
    if (message == WM_MOUSELEAVE) { RemovePropW(window,L"Dashboard.Hover"); InvalidateRect(window,NULL,FALSE); }
    if (message == WM_NCDESTROY) { RemovePropW(window,L"Dashboard.Hover"); RemoveWindowSubclass(window,dashWidgetProc,1); }
    LRESULT result=DefSubclassProc(window,message,w,l);
    if (message == WM_SETFOCUS || message == WM_KILLFOCUS || message == WM_ENABLE ||
            message == BM_SETCHECK || message == CB_SETCURSEL) InvalidateRect(window,NULL,FALSE);
    return result;
}
static void dashStyleWidget(HWND window,const WCHAR* type,int id) {
    DWORD_PTR kind=!wcscmp(type,L"COMBOBOX") ? 2 : dashToggleId(id) ? 1 : 0;
    if (!wcscmp(type,L"BUTTON") || kind) SetWindowSubclass(window,dashWidgetProc,1,kind);
    if (kind == 2) {
        COMBOBOXINFO combo={.cbSize=sizeof(combo)};
        if (GetComboBoxInfo(window,&combo)) {
            HMODULE theme=GetModuleHandleW(L"uxtheme.dll");
            typedef HRESULT (WINAPI* ThemeProc)(HWND,LPCWSTR,LPCWSTR);
            ThemeProc set=theme ? (ThemeProc)(void*)GetProcAddress(theme,"SetWindowTheme") : NULL;
            if (set) { set(window,L"",L""); set(combo.hwndList,L"",L""); }
        }
        SendMessageW(window,CB_SETITEMHEIGHT,(WPARAM)-1,30);
        SendMessageW(window,CB_SETITEMHEIGHT,0,30);
    }
}
