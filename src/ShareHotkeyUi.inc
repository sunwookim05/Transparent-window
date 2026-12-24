/* Common labels for the dashboard and inline context-menu recorder. */
static const WCHAR* shareKeyTitle(void) {
    return effectiveLanguage(appContext) == LANGUAGE_KOREAN ? L"경계 넘김 단축키 녹화" : L"Record screen-edge shortcut";
}
static const WCHAR* shareKeyPrompt(void) {
    return effectiveLanguage(appContext) == LANGUAGE_KOREAN ? L"조합을 누른 뒤 모두 떼세요 · Esc 취소" : L"Press a combination, then release · Esc cancels";
}
static void shareKeyText(const InputShareSnapshot* share, WCHAR* text, size_t count) {
    DWORD modifiers=((share->hotkeyModifiers & MOD_CONTROL) ? HOTKEY_MOD_CTRL : 0) |
        ((share->hotkeyModifiers & MOD_ALT) ? HOTKEY_MOD_ALT : 0) |
        ((share->hotkeyModifiers & MOD_SHIFT) ? HOTKEY_MOD_SHIFT : 0) |
        ((share->hotkeyModifiers & MOD_WIN) ? HOTKEY_MOD_WIN : 0);
    WCHAR prefix[96]; modifiersToText(modifiers,prefix,96);
    if (!share->hotkeyKey) { lstrcpynW(text,prefix,(int)count); return; }
    WCHAR name[64]={0}; UINT scan=MapVirtualKeyW(share->hotkeyKey,MAPVK_VK_TO_VSC_EX);
    GetKeyNameTextW((LONG)((scan & 255)<<16) | ((scan & 0xff00) ? 1L<<24 : 0),name,64);
    if (!*name) swprintf(name,64,L"VK %u",share->hotkeyKey);
    swprintf(text,count,L"%ls + %ls",prefix,name);
}
