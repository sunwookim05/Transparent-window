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
    self->taskbarTransparency = false;
    self->startTransparency = false;
    self->notificationTransparency = false;
    self->shellAlpha = 0;
    self->trayTransparency = false;
    self->quickSettingsTransparency = false;
    self->mediaTransparency = false;
    self->taskbarAlpha = self->startAlpha = self->notificationAlpha = 0;
    self->trayAlpha = self->quickSettingsAlpha = self->mediaAlpha = 0;
    self->protectGames = true;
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

    if (readDword(key, "TaskbarTransparency", &val) && val <= 1)
        self->taskbarTransparency = (boolean)val;

    if (readDword(key, "StartTransparency", &val) && val <= 1)
        self->startTransparency = (boolean)val;

    if (readDword(key, "NotificationTransparency", &val) && val <= 1)
        self->notificationTransparency = (boolean)val;

    if (readDword(key, "ShellAlpha", &val) && val <= 255)
        self->shellAlpha = (BYTE)val;

    /* Seed new settings from the previous shared value, then honor overrides. */
    self->taskbarAlpha = self->startAlpha = self->notificationAlpha = self->shellAlpha;
    self->trayAlpha = self->quickSettingsAlpha = self->mediaAlpha = self->shellAlpha;
    self->trayTransparency = self->taskbarTransparency;
    self->quickSettingsTransparency = self->mediaTransparency = self->notificationTransparency;
#define LOAD_BOOL(name, field) if (readDword(key, name, &val) && val <= 1) self->field = (boolean)val
#define LOAD_ALPHA(name, field) if (readDword(key, name, &val) && val <= 255) self->field = (BYTE)val
    LOAD_BOOL("TrayTransparency", trayTransparency);
    LOAD_BOOL("QuickSettingsTransparency", quickSettingsTransparency);
    LOAD_BOOL("MediaTransparency", mediaTransparency);
    LOAD_ALPHA("TaskbarAlpha", taskbarAlpha);
    LOAD_ALPHA("StartAlpha", startAlpha);
    LOAD_ALPHA("NotificationAlpha", notificationAlpha);
    LOAD_ALPHA("TrayAlpha", trayAlpha);
    LOAD_ALPHA("QuickSettingsAlpha", quickSettingsAlpha);
    LOAD_ALPHA("MediaAlpha", mediaAlpha);
#undef LOAD_BOOL
#undef LOAD_ALPHA
    if (readDword(key, "ProtectGames", &val) && val <= 1) self->protectGames = (boolean)val;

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
    DWORD taskbarTransparency = self->taskbarTransparency;
    DWORD startTransparency = self->startTransparency;
    DWORD notificationTransparency = self->notificationTransparency;
    DWORD shellAlpha = self->shellAlpha;

    RegSetValueExA(key, "ExplorerAuto", 0, REG_DWORD, (BYTE*)&explorer, sizeof(DWORD));
    RegSetValueExA(key, "PopupTransparency", 0, REG_DWORD, (BYTE*)&popupTransparency, sizeof(DWORD));
    RegSetValueExA(key, "StartupEnabled", 0, REG_DWORD, (BYTE*)&startup, sizeof(DWORD));
    RegSetValueExA(key, "Preset", 0, REG_DWORD, (BYTE*)&preset, sizeof(DWORD));
    RegSetValueExA(key, "CustomAlpha", 0, REG_DWORD, (BYTE*)&customAlpha, sizeof(DWORD));
    RegSetValueExA(key, "ApplyModifiers", 0, REG_DWORD, (BYTE*)&applyModifiers, sizeof(DWORD));
    RegSetValueExA(key, "RestoreModifiers", 0, REG_DWORD, (BYTE*)&restoreModifiers, sizeof(DWORD));
    RegSetValueExA(key, "AdjustModifiers", 0, REG_DWORD, (BYTE*)&adjustModifiers, sizeof(DWORD));
    RegSetValueExA(key, "Language", 0, REG_DWORD, (BYTE*)&language, sizeof(DWORD));
    RegSetValueExA(key, "TaskbarTransparency", 0, REG_DWORD, (BYTE*)&taskbarTransparency, sizeof(DWORD));
    RegSetValueExA(key, "StartTransparency", 0, REG_DWORD, (BYTE*)&startTransparency, sizeof(DWORD));
    RegSetValueExA(key, "NotificationTransparency", 0, REG_DWORD, (BYTE*)&notificationTransparency, sizeof(DWORD));
    RegSetValueExA(key, "ShellAlpha", 0, REG_DWORD, (BYTE*)&shellAlpha, sizeof(DWORD));
#define SAVE_FIELD(name, field) do { DWORD value = self->field; RegSetValueExA(key, name, 0, REG_DWORD, (BYTE*)&value, sizeof(value)); } while (0)
    SAVE_FIELD("TrayTransparency", trayTransparency);
    SAVE_FIELD("QuickSettingsTransparency", quickSettingsTransparency);
    SAVE_FIELD("MediaTransparency", mediaTransparency);
    SAVE_FIELD("TaskbarAlpha", taskbarAlpha);
    SAVE_FIELD("StartAlpha", startAlpha);
    SAVE_FIELD("NotificationAlpha", notificationAlpha);
    SAVE_FIELD("TrayAlpha", trayAlpha);
    SAVE_FIELD("QuickSettingsAlpha", quickSettingsAlpha);
    SAVE_FIELD("MediaAlpha", mediaAlpha);
    SAVE_FIELD("ProtectGames", protectGames);
#undef SAVE_FIELD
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
