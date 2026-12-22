#include <windows.h>
#include <string.h>

#include "Settings.h"

static void reset(Settings* self) {
    self->explorerAuto = true;
    self->popupTransparency = true;
    self->startupEnabled = true;
    self->preset = PRESET_GLASS;
    self->customAlpha = 150;
    self->applyModifiers = HOTKEY_MOD_CTRL;
    self->restoreModifiers = HOTKEY_MOD_WIN;
    self->adjustModifiers = HOTKEY_MOD_CTRL | HOTKEY_MOD_WIN;
    self->language = LANGUAGE_SYSTEM;
}

static int countModifiers(DWORD modifiers) {
    int count = 0;

    if (modifiers & HOTKEY_MOD_CTRL) count++;
    if (modifiers & HOTKEY_MOD_ALT) count++;
    if (modifiers & HOTKEY_MOD_SHIFT) count++;
    if (modifiers & HOTKEY_MOD_WIN) count++;

    return count;
}

static boolean validModifiers(DWORD modifiers) {
    return modifiers > 0 &&
        (modifiers & ~(HOTKEY_MOD_CTRL | HOTKEY_MOD_ALT | HOTKEY_MOD_SHIFT | HOTKEY_MOD_WIN)) == 0 &&
        countModifiers(modifiers) <= HOTKEY_MAX_MODIFIERS;
}

static boolean validLanguage(DWORD language) {
    return language <= LANGUAGE_KOREAN;
}

static boolean readDword(HKEY key, const char* name, DWORD* value) {
    DWORD type = 0;
    DWORD size = sizeof(*value);
    DWORD stored = 0;
    if (RegQueryValueExA(key, name, NULL, &type, (BYTE*)&stored, &size) != ERROR_SUCCESS ||
        type != REG_DWORD || size != sizeof(stored))
        return false;
    *value = stored;
    return true;
}

static void load(Settings* self) {
    HKEY key;
    DWORD val;

    if (RegOpenKeyExA(HKEY_CURRENT_USER, "Software\\SystemTransparency", 0, KEY_READ, &key ) != ERROR_SUCCESS)
        return;

    if (readDword(key, "ExplorerAuto", &val) && val <= 1)
        self->explorerAuto = (boolean)val;

    if (readDword(key, "PopupTransparency", &val) && val <= 1)
        self->popupTransparency = (boolean)val;

    if (readDword(key, "StartupEnabled", &val) && val <= 1)
        self->startupEnabled = (boolean)val;

    if (readDword(key, "Preset", &val) && val <= PRESET_CUSTOM)
        self->preset = (TransparencyPreset)val;

    if (readDword(key, "CustomAlpha", &val) && val >= 60 && val <= 255)
        self->customAlpha = (BYTE)val;

    if (readDword(key, "ApplyModifiers", &val) && validModifiers(val))
        self->applyModifiers = val;

    if (readDword(key, "RestoreModifiers", &val) && validModifiers(val))
        self->restoreModifiers = val;

    if (readDword(key, "AdjustModifiers", &val) && validModifiers(val))
        self->adjustModifiers = val;

    if (readDword(key, "Language", &val) && validLanguage(val))
        self->language = (LanguageMode)val;

    RegCloseKey(key);
}

static void save(Settings* self) {
    HKEY key;

    if (RegCreateKeyExA(HKEY_CURRENT_USER,"Software\\SystemTransparency", 0, NULL, 0, KEY_WRITE, NULL, &key, NULL) != ERROR_SUCCESS)
        return;

    DWORD explorer = self->explorerAuto;
    DWORD popupTransparency = self->popupTransparency;
    DWORD startup = self->startupEnabled;
    DWORD preset = self->preset;
    DWORD customAlpha = self->customAlpha;
    DWORD applyModifiers = self->applyModifiers;
    DWORD restoreModifiers = self->restoreModifiers;
    DWORD adjustModifiers = self->adjustModifiers;
    DWORD language = self->language;

    RegSetValueExA(key, "ExplorerAuto", 0, REG_DWORD, (BYTE*)&explorer, sizeof(DWORD));
    RegSetValueExA(key, "PopupTransparency", 0, REG_DWORD, (BYTE*)&popupTransparency, sizeof(DWORD));
    RegSetValueExA(key, "StartupEnabled", 0, REG_DWORD, (BYTE*)&startup, sizeof(DWORD));
    RegSetValueExA(key, "Preset", 0, REG_DWORD, (BYTE*)&preset, sizeof(DWORD));
    RegSetValueExA(key, "CustomAlpha", 0, REG_DWORD, (BYTE*)&customAlpha, sizeof(DWORD));
    RegSetValueExA(key, "ApplyModifiers", 0, REG_DWORD, (BYTE*)&applyModifiers, sizeof(DWORD));
    RegSetValueExA(key, "RestoreModifiers", 0, REG_DWORD, (BYTE*)&restoreModifiers, sizeof(DWORD));
    RegSetValueExA(key, "AdjustModifiers", 0, REG_DWORD, (BYTE*)&adjustModifiers, sizeof(DWORD));
    RegSetValueExA(key, "Language", 0, REG_DWORD, (BYTE*)&language, sizeof(DWORD));
    RegCloseKey(key);
}

Settings new_Settings(void) {
    Settings settings;
    reset(&settings);
    settings.load = load;
    settings.save = save;
    settings.reset = reset;
    return settings;
}
