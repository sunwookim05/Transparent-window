/* Private App implementation; included only by App.c in dependency order. */
static LRESULT CALLBACK confirmWindowProc(HWND hwnd, UINT msg, WPARAM w, LPARAM l) {
    switch (msg) {
        case WM_CREATE:
            ensureUiResources();

            CreateWindowW(L"STATIC", tr(STR_CONFIRM_QUESTION), WS_VISIBLE | WS_CHILD | SS_CENTER,
                24, 30, 252, 24, hwnd, null, null, null);
            CreateWindowW(L"BUTTON", tr(STR_YES), WS_VISIBLE | WS_CHILD | BS_DEFPUSHBUTTON | BS_OWNERDRAW,
                56, 82, 82, 30, hwnd, (HMENU)ID_CONFIRM_YES, null, null);
            CreateWindowW(L"BUTTON", tr(STR_NO), WS_VISIBLE | WS_CHILD | BS_OWNERDRAW,
                162, 82, 82, 30, hwnd, (HMENU)ID_CONFIRM_NO, null, null);

            {
                Transparency transparency = new_Transparency();
                transparency.apply(&transparency, hwnd, confirmDialogAlpha);
                transparency.refresh(&transparency, hwnd);
            }
            polishDialog(hwnd);
            return 0;

        case WM_ERASEBKGND: {
            RECT rect;
            GetClientRect(hwnd, &rect);
            FillRect((HDC)w, &rect, alphaDarkBrush);
            return 1;
        }

        case WM_CTLCOLORDLG:
            return (LRESULT)alphaDarkBrush;

        case WM_CTLCOLORSTATIC:
            SetTextColor((HDC)w, UI_TEXT);
            SetBkColor((HDC)w, UI_BG);
            return (LRESULT)alphaDarkBrush;

        case WM_DRAWITEM:
            if (w == ID_CONFIRM_YES || w == ID_CONFIRM_NO) {
                drawDarkButton((DRAWITEMSTRUCT*)l, w == ID_CONFIRM_YES ? tr(STR_YES) : tr(STR_NO), w == ID_CONFIRM_YES);
                return true;
            }
            break;

        case WM_COMMAND:
            if (LOWORD(w) == ID_CONFIRM_YES) {
                confirmDialogOk = true;
                DestroyWindow(hwnd);
                return 0;
            }

            if (LOWORD(w) == ID_CONFIRM_NO) {
                DestroyWindow(hwnd);
                return 0;
            }
            break;

        case WM_CLOSE:
            DestroyWindow(hwnd);
            return 0;
    }

    return DefWindowProc(hwnd, msg, w, l);
}

static boolean askConfirm(HWND owner, BYTE alpha) {
    MSG pendingQuit;
    if (PeekMessage(&pendingQuit,NULL,WM_QUIT,WM_QUIT,PM_NOREMOVE)) return false;
    WNDCLASSA wc = {0};
    HWND window;
    MSG msg;
    boolean quit = false;
    WPARAM quitCode = 0;

    confirmDialogOk = false;
    confirmDialogAlpha = alpha;

    wc.lpfnWndProc = confirmWindowProc;
    wc.hInstance = GetModuleHandle(null);
    wc.lpszClassName = "ConfirmWindow";
    RegisterClassA(&wc);

    window = CreateWindowExA(WS_EX_DLGMODALFRAME, wc.lpszClassName, "",
        WS_CAPTION | WS_SYSMENU | WS_POPUP, CW_USEDEFAULT, CW_USEDEFAULT, 310, 165,
        owner, null, wc.hInstance, null);

    if (!window)
        return false;

    centerWindow(window);
    SetWindowTextW(window, tr(STR_CONFIRM_TITLE));
    EnableWindow(owner, false);
    ShowWindow(window, SW_SHOWNORMAL);

    while (IsWindow(window)) {
        int result = GetMessage(&msg, null, 0, 0);
        if (result <= 0) {
            confirmDialogOk = false;
            if (!result) { quit = true; quitCode = msg.wParam; }
            break;
        }
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }

    if (IsWindow(window)) DestroyWindow(window);
    EnableWindow(owner, true);
    if (quit) PostQuitMessage((int)quitCode);
    else SetForegroundWindow(owner);

    return confirmDialogOk;
}
