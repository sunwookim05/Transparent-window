/* Private App implementation; included only by App.c in dependency order. */
static DWORD getCurrentModifiers(App* self) {
    DWORD modifiers = 0;

    if ((self && self->ctrlDown) || (GetAsyncKeyState(VK_CONTROL) & 0x8000)) modifiers |= HOTKEY_MOD_CTRL;
    if ((self && self->altDown) || (GetAsyncKeyState(VK_MENU) & 0x8000)) modifiers |= HOTKEY_MOD_ALT;
    if ((self && self->shiftDown) || (GetAsyncKeyState(VK_SHIFT) & 0x8000)) modifiers |= HOTKEY_MOD_SHIFT;
    if ((self && self->winDown) || (GetAsyncKeyState(VK_LWIN) & 0x8000) || (GetAsyncKeyState(VK_RWIN) & 0x8000)) modifiers |= HOTKEY_MOD_WIN;

    return modifiers;
}

static int countHotkeyModifiers(DWORD modifiers) {
    int count = 0;

    if (modifiers & HOTKEY_MOD_CTRL) count++;
    if (modifiers & HOTKEY_MOD_ALT) count++;
    if (modifiers & HOTKEY_MOD_SHIFT) count++;
    if (modifiers & HOTKEY_MOD_WIN) count++;

    return count;
}

static boolean modifiersMatch(DWORD current, DWORD expected) {
    DWORD mask = HOTKEY_MOD_CTRL | HOTKEY_MOD_ALT | HOTKEY_MOD_SHIFT | HOTKEY_MOD_WIN;
    return expected != 0 && (current & mask) == expected;
}

static LRESULT CALLBACK keyboardHook(int code, WPARAM w, LPARAM l) {
    App* self = appContext;

    if (!self || code != HC_ACTION || self->shuttingDown)
        return CallNextHookEx(null, code, w, l);

    KBDLLHOOKSTRUCT* k = (KBDLLHOOKSTRUCT*)l;
    if (!recordingAction && (!activeTrayMenu || InputShare_capturesKey(self->inputShare,(UINT)k->vkCode)) && InputShare_keyboard(self->inputShare,w,k)) return 1;

    const boolean down = (w == WM_KEYDOWN || w == WM_SYSKEYDOWN);
    const boolean up   = (w == WM_KEYUP   || w == WM_SYSKEYUP);

    if (down && recordingAction && k->vkCode == VK_ESCAPE) {
        recordingAction = HOTKEY_ACTION_NONE;
        repaintTrayMenu();
        return 1;
    }
    DWORD modifierKey = (k->vkCode == VK_CONTROL || k->vkCode == VK_LCONTROL || k->vkCode == VK_RCONTROL) ? HOTKEY_MOD_CTRL :
        (k->vkCode == VK_MENU || k->vkCode == VK_LMENU || k->vkCode == VK_RMENU) ? HOTKEY_MOD_ALT :
        (k->vkCode == VK_SHIFT || k->vkCode == VK_LSHIFT || k->vkCode == VK_RSHIFT) ? HOTKEY_MOD_SHIFT :
        (k->vkCode == VK_LWIN || k->vkCode == VK_RWIN) ? HOTKEY_MOD_WIN : 0;
    if (modifierKey && ((down && recordingAction) || (recordedModifierKeys & modifierKey))) {
        if (down) recordedModifierKeys |= modifierKey;
        if (up) recordedModifierKeys &= ~modifierKey;
        if (modifierKey == HOTKEY_MOD_CTRL) self->ctrlDown = down;
        if (modifierKey == HOTKEY_MOD_ALT) self->altDown = down;
        if (modifierKey == HOTKEY_MOD_SHIFT) self->shiftDown = down;
        if (modifierKey == HOTKEY_MOD_WIN) {
            self->winDown = down;
            if (up) self->winUsed = false;
        }
        return 1;
    }

    if (k->vkCode == VK_CONTROL || k->vkCode == VK_LCONTROL || k->vkCode == VK_RCONTROL) {
        if (down) self->ctrlDown = true;
        else if (up) self->ctrlDown = false;

        return CallNextHookEx(null, code, w, l);
    }

    if (k->vkCode == VK_MENU || k->vkCode == VK_LMENU || k->vkCode == VK_RMENU) {
        if (down) self->altDown = true;
        else if (up) self->altDown = false;

        return CallNextHookEx(null, code, w, l);
    }

    if (k->vkCode == VK_SHIFT || k->vkCode == VK_LSHIFT || k->vkCode == VK_RSHIFT) {
        if (down) self->shiftDown = true;
        else if (up) self->shiftDown = false;

        return CallNextHookEx(null, code, w, l);
    }

    if (k->vkCode == VK_LWIN || k->vkCode == VK_RWIN) {
        if (down) {
            self->winDown = true;
            return CallNextHookEx(null, code, w, l);
        }

        if (up) {
            self->winDown = false;
            if (self->winUsed) {
                self->winUsed = false;
                INPUT in[3] = {0};

                in[0].type = INPUT_KEYBOARD;
                in[0].ki.wVk = VK_CONTROL;

                in[1].type = INPUT_KEYBOARD;
                in[1].ki.wVk = k->vkCode;
                in[1].ki.dwFlags = KEYEVENTF_KEYUP;

                in[2].type = INPUT_KEYBOARD;
                in[2].ki.wVk = VK_CONTROL;
                in[2].ki.dwFlags = KEYEVENTF_KEYUP;

                SendInput(3, in, sizeof(INPUT));

                return 1;
            }

            return CallNextHookEx(null, code, w, l);
        }

        return CallNextHookEx(null, code, w, l);
    }

    return CallNextHookEx(null, code, w, l);
}

static LRESULT CALLBACK mouseHook(int code, WPARAM w, LPARAM l) {
    App* self = appContext;

    if (!self || code != HC_ACTION || self->shuttingDown)
        return CallNextHookEx(null, code, w, l);

    if (!recordingAction && !activeTrayMenu && InputShare_mouse(self->inputShare,w,(MSLLHOOKSTRUCT*)l)) return 1;

    if (w == WM_MBUTTONUP && recordingMiddlePressed) {
        recordingMiddlePressed = false;
        return 1;
    }
    // Most low-level hook traffic is movement. Only these two events can
    // perform an action; avoid keyboard sampling and window lookup otherwise.
    if (w != WM_MBUTTONDOWN && w != WM_MOUSEWHEEL)
        return CallNextHookEx(null, code, w, l);

    if (InputShare_isRecordingHotkey(self->inputShare)) return CallNextHookEx(null,code,w,l);

    DWORD modifiers = getCurrentModifiers(self);

    if (recordingAction) {
        if ((w == WM_MBUTTONDOWN && recordingAction != HOTKEY_ACTION_ADJUST) ||
            (w == WM_MOUSEWHEEL && recordingAction == HOTKEY_ACTION_ADJUST)) {
            if (w == WM_MBUTTONDOWN) recordingMiddlePressed = true;
            if (modifiers & HOTKEY_MOD_WIN) self->winUsed = true;
            SendMessage(self->trayWindow, WM_TRAY_RECORD, modifiers, recordingAction);
            return 1;
        }
        return CallNextHookEx(null, code, w, l);
    }
    if (activeTrayMenu || alphaDragging) return CallNextHookEx(null, code, w, l);

    if (modifiers == 0)
        return CallNextHookEx(null, code, w, l);

    if (w == WM_MOUSEWHEEL && !modifiersMatch(modifiers, self->settings.adjustModifiers))
        return CallNextHookEx(null, code, w, l);
    if (w == WM_MBUTTONDOWN && !modifiersMatch(modifiers, self->settings.applyModifiers) &&
        !modifiersMatch(modifiers, self->settings.restoreModifiers))
        return CallNextHookEx(null, code, w, l);

    MSLLHOOKSTRUCT* m = (MSLLHOOKSTRUCT*)l;
    HWND target = GetAncestor(WindowFromPoint(m->pt), GA_ROOT);
    if (!target)
        return CallNextHookEx(null, code, w, l);
    if (gameProtectionBlocks(self,target)) {
        self->tracker.restoreWindow(&self->tracker,&self->transparency,target);
        return CallNextHookEx(null,code,w,l);
    }


    if (w == WM_MBUTTONDOWN) {
        if (modifiersMatch(modifiers, self->settings.applyModifiers) && applyTrackedAlpha(self, target,
                getCurrentAlpha(self))) {
            if (!isPopupMenuWindow(target)) self->transparency.refresh(&self->transparency, target);
            if (self->settings.applyModifiers & HOTKEY_MOD_WIN)
                self->winUsed = true;
            return 1;
        }

        if (modifiersMatch(modifiers, self->settings.restoreModifiers) && applyTrackedAlpha(self, target, ALPHA_OPAQUE)) {
            if (!isPopupMenuWindow(target)) self->transparency.refresh(&self->transparency, target);
            if (self->settings.restoreModifiers & HOTKEY_MOD_WIN) {
                self->winUsed = true;
                self->winDown = false;
            }

            return 1;
        }
    }

    if (w == WM_MOUSEWHEEL && modifiersMatch(modifiers, self->settings.adjustModifiers)) {
        int delta = GET_WHEEL_DELTA_WPARAM(m->mouseData);
        BYTE alpha = self->transparency.getWindowAlpha(&self->transparency, target);

        alpha = (delta > 0) ? min(255, alpha + 15) : max(60, alpha - 15);

        if (applyTrackedAlpha(self, target, alpha) && !isPopupMenuWindow(target))
            self->transparency.refresh(&self->transparency, target);

        if (self->settings.adjustModifiers & HOTKEY_MOD_WIN)
            self->winUsed = true;

        return 1;
    }

    return CallNextHookEx(null, code, w, l);
}
