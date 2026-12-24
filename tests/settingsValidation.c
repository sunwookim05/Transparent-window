/* Registry parsing tests use only mocks; they never read or write user settings. */
#include <assert.h>
#include "../inc/Settings.h"

enum { FIELD_COUNT = 23 };
static const char* fieldNames[FIELD_COUNT] = {
    "ExplorerAuto", "PopupTransparency", "StartupEnabled", "Preset", "CustomAlpha",
    "ApplyModifiers", "RestoreModifiers", "AdjustModifiers", "Language",
    "TaskbarTransparency", "StartTransparency", "NotificationTransparency", "ShellAlpha",
    "TrayTransparency", "QuickSettingsTransparency", "MediaTransparency",
    "TaskbarAlpha", "StartAlpha", "NotificationAlpha", "TrayAlpha", "QuickSettingsAlpha", "MediaAlpha", "ProtectGames"
};
typedef struct {
    DWORD type, size;
    BYTE data[8];
    LSTATUS result;
} StoredValue;
static StoredValue stored[FIELD_COUNT];
static LSTATUS openResult;
static int openCalls, queryCalls, closeCalls, writeCalls;
static boolean allowWrites;
static HKEY mockKey(void) { return (HKEY)(ULONG_PTR)0x1234; }

static LSTATUS WINAPI mockRegOpenKeyExA(HKEY root, LPCSTR path, DWORD options, REGSAM access, PHKEY key) {
    assert(root == HKEY_CURRENT_USER);
    assert(strcmp(path, "Software\\SystemTransparency") == 0);
    assert(options == 0 && access == KEY_READ);
    openCalls++;
    if (openResult == ERROR_SUCCESS) *key = mockKey();
    return openResult;
}

static LSTATUS WINAPI mockRegQueryValueExA(HKEY key, LPCSTR name, LPDWORD reserved,
        LPDWORD type, LPBYTE data, LPDWORD size) {
    assert(key == mockKey() && !reserved && type && data && size);
    assert(*size == sizeof(DWORD));
    queryCalls++;
    for (int i = 0; i < FIELD_COUNT; i++) {
        if (strcmp(name, fieldNames[i])) continue;
        StoredValue* value = &stored[i];
        if (value->result != ERROR_SUCCESS) return value->result;
        DWORD available = *size;
        *type = value->type;
        *size = value->size;
        if (value->size > available) return ERROR_MORE_DATA;
        memcpy(data, value->data, value->size);
        return ERROR_SUCCESS;
    }
    assert(!"Unexpected setting name");
    return ERROR_FILE_NOT_FOUND;
}

static LSTATUS WINAPI mockRegCloseKey(HKEY key) {
    assert(key == mockKey());
    closeCalls++;
    return ERROR_SUCCESS;
}

static LSTATUS WINAPI mockRegCreateKeyExA(HKEY key, LPCSTR subkey, DWORD reserved, LPSTR className,
        DWORD options, REGSAM access, const LPSECURITY_ATTRIBUTES security, PHKEY result, LPDWORD disposition) {
    (void)key; (void)subkey; (void)reserved; (void)className; (void)options;
    (void)access; (void)security; (void)result; (void)disposition;
    if (allowWrites) { *result = mockKey(); return ERROR_SUCCESS; }
    writeCalls++;
    assert(!"Settings load must not create registry keys");
    return ERROR_ACCESS_DENIED;
}

static LSTATUS WINAPI mockRegSetValueExA(HKEY key, LPCSTR name, DWORD reserved,
        DWORD type, const BYTE* data, DWORD size) {
    (void)key; (void)name; (void)reserved; (void)type; (void)data; (void)size;
    if (allowWrites) {
        for (int i = 0; i < FIELD_COUNT; i++) {
            if (strcmp(name, fieldNames[i])) continue;
            assert(size <= sizeof(stored[i].data));
            stored[i].type = type; stored[i].size = size; stored[i].result = ERROR_SUCCESS;
            memcpy(stored[i].data, data, size);
            writeCalls++;
            return ERROR_SUCCESS;
        }
        assert(!"Unexpected saved setting name");
    }
    writeCalls++;
    assert(!"Settings load must not write registry values");
    return ERROR_ACCESS_DENIED;
}

#define RegOpenKeyExA mockRegOpenKeyExA
#define RegQueryValueExA mockRegQueryValueExA
#define RegCloseKey mockRegCloseKey
#define RegCreateKeyExA mockRegCreateKeyExA
#define RegSetValueExA mockRegSetValueExA
#include "../src/Settings.c"
#undef RegOpenKeyExA
#undef RegQueryValueExA
#undef RegCloseKey
#undef RegCreateKeyExA
#undef RegSetValueExA

static void resetRegistry(void) {
    memset(stored, 0, sizeof(stored));
    for (int i = 0; i < FIELD_COUNT; i++) stored[i].result = ERROR_FILE_NOT_FOUND;
    openResult = ERROR_SUCCESS;
    openCalls = queryCalls = closeCalls = writeCalls = 0;
}

static void storeValue(int index, DWORD type, DWORD size, DWORD value) {
    assert(index >= 0 && index < FIELD_COUNT && size <= sizeof(stored[index].data));
    stored[index].type = type;
    stored[index].size = size;
    stored[index].result = ERROR_SUCCESS;
    memset(stored[index].data, 0, sizeof(stored[index].data));
    memcpy(stored[index].data, &value, min(size, sizeof(value)));
}

static DWORD fieldValue(const Settings* settings, int index) {
    switch (index) {
        case 0: return settings->explorerAuto;
        case 1: return settings->popupTransparency;
        case 2: return settings->startupEnabled;
        case 3: return settings->preset;
        case 4: return settings->customAlpha;
        case 5: return settings->applyModifiers;
        case 6: return settings->restoreModifiers;
        case 7: return settings->adjustModifiers;
        case 8: return settings->language;
        case 9: return settings->taskbarTransparency;
        case 10: return settings->startTransparency;
        case 11: return settings->notificationTransparency;
        case 12: return settings->shellAlpha;
        case 13: return settings->trayTransparency;
        case 14: return settings->quickSettingsTransparency;
        case 15: return settings->mediaTransparency;
        case 16: return settings->taskbarAlpha;
        case 17: return settings->startAlpha;
        case 18: return settings->notificationAlpha;
        case 19: return settings->trayAlpha;
        case 20: return settings->quickSettingsAlpha;
        case 21: return settings->mediaAlpha;
        case 22: return settings->protectGames;
    }
    assert(!"Invalid setting index");
    return 0;
}

static void assertUnchanged(const Settings* actual, const Settings* expected) {
    for (int i = 0; i < FIELD_COUNT; i++) assert(fieldValue(actual, i) == fieldValue(expected, i));
}

static void loadChecked(Settings* settings) {
    settings->load(settings);
    assert(openCalls == 1 && queryCalls == FIELD_COUNT && closeCalls == 1 && !writeCalls);
}

static void checkValidValue(int field, DWORD value) {
    resetRegistry();
    storeValue(field, REG_DWORD, sizeof(DWORD), value);
    Settings settings = new_Settings(), defaults = settings;
    loadChecked(&settings);
    for (int i = 0; i < FIELD_COUNT; i++) {
        boolean migrated = (field == 12 && i >= 16 && i <= 21) || (field == 9 && i == 13) || (field == 11 && (i == 14 || i == 15));
        assert(fieldValue(&settings, i) == (i == field || migrated ? value : fieldValue(&defaults, i)));
    }
}

static void checkInvalidValue(int field, DWORD value) {
    resetRegistry();
    storeValue(field, REG_DWORD, sizeof(DWORD), value);
    Settings settings = new_Settings(), defaults = settings;
    loadChecked(&settings);
    assertUnchanged(&settings, &defaults);
}

int main(void) {
    _set_error_mode(_OUT_TO_STDERR);
    resetRegistry();
    Settings settings = new_Settings(), defaults = settings;
    openResult = ERROR_FILE_NOT_FOUND;
    settings.load(&settings);
    assert(openCalls == 1 && !queryCalls && !closeCalls && !writeCalls);
    assertUnchanged(&settings, &defaults);

    resetRegistry();
    loadChecked(&settings);
    assertUnchanged(&settings, &defaults);

    DWORD valid[FIELD_COUNT] = {0, 1, 0, PRESET_CUSTOM, 60, 15, HOTKEY_MOD_WIN, 5, LANGUAGE_KOREAN, 1, 1, 1, 90, 0, 1, 0, 0, 80, 150, 200, 255, 123, 1};
    resetRegistry();
    for (int i = 0; i < FIELD_COUNT; i++) storeValue(i, REG_DWORD, sizeof(DWORD), valid[i]);
    settings = new_Settings();
    loadChecked(&settings);
    for (int i = 0; i < FIELD_COUNT; i++) assert(fieldValue(&settings, i) == valid[i]);

    int booleans[] = {0, 1, 2, 9, 10, 11, 13, 14, 15, 22};
    for (size_t n = 0; n < sizeof(booleans) / sizeof(booleans[0]); n++) {
        int i = booleans[n];
        checkValidValue(i, 0); checkValidValue(i, 1);
        checkInvalidValue(i, 2); checkInvalidValue(i, 256); checkInvalidValue(i, MAXDWORD);
    }
    for (DWORD preset = PRESET_SOLID; preset <= PRESET_CUSTOM; preset++) checkValidValue(3, preset);
    checkInvalidValue(3, PRESET_CUSTOM + 1); checkInvalidValue(3, MAXDWORD);
    DWORD alphas[] = {60, 61, 150, 254, 255};
    for (size_t i = 0; i < sizeof(alphas) / sizeof(alphas[0]); i++) checkValidValue(4, alphas[i]);
    checkInvalidValue(4, 0); checkInvalidValue(4, 59); checkInvalidValue(4, 256); checkInvalidValue(4, MAXDWORD);
    for (int i = 5; i <= 7; i++) {
        for (DWORD modifiers = 1; modifiers <= 15; modifiers++) checkValidValue(i, modifiers);
        checkInvalidValue(i, 0); checkInvalidValue(i, 16); checkInvalidValue(i, MAXDWORD);
    }
    for (DWORD language = LANGUAGE_SYSTEM; language <= LANGUAGE_KOREAN; language++) checkValidValue(8, language);
    checkInvalidValue(8, LANGUAGE_KOREAN + 1); checkInvalidValue(8, MAXDWORD);
    // Unlike windows, shell backgrounds may be fully clear.
    DWORD shellAlphas[] = {0, 1, 59, 128, 255};
    for (size_t i = 0; i < sizeof(shellAlphas) / sizeof(shellAlphas[0]); i++) checkValidValue(12, shellAlphas[i]);
    checkInvalidValue(12, 256); checkInvalidValue(12, MAXDWORD);
    for (int field = 16; field <= 21; field++) {
        for (size_t i = 0; i < sizeof(shellAlphas) / sizeof(shellAlphas[0]); i++) checkValidValue(field, shellAlphas[i]);
        checkInvalidValue(field, 256); checkInvalidValue(field, MAXDWORD);
    }
    // Older installs inherit their look, including quick settings and media.
    resetRegistry();
    storeValue(9, REG_DWORD, 4, 1); storeValue(11, REG_DWORD, 4, 1); storeValue(12, REG_DWORD, 4, 123);
    settings = new_Settings(); loadChecked(&settings);
    assert(settings.trayTransparency && settings.quickSettingsTransparency && settings.mediaTransparency);
    for (int i = 16; i <= 21; i++) assert(fieldValue(&settings, i) == 123);
    // A saved zero/off overrides migration; changing one surface preserves others.
    storeValue(15, REG_DWORD, 4, 0); storeValue(21, REG_DWORD, 4, 0);
    openCalls = queryCalls = closeCalls = 0;
    settings = new_Settings(); loadChecked(&settings);
    assert(!settings.mediaTransparency && settings.mediaAlpha == 0 && settings.quickSettingsAlpha == 123);


    DWORD malformedSizes[] = {0, 1, 2, 3, 5, 8};
    DWORD wrongTypes[] = {REG_NONE, REG_SZ, REG_BINARY, REG_QWORD};
    for (int field = 0; field < FIELD_COUNT; field++) {
        for (size_t i = 0; i < sizeof(malformedSizes) / sizeof(malformedSizes[0]); i++) {
            resetRegistry();
            storeValue(field, REG_DWORD, malformedSizes[i], valid[field]);
            settings = new_Settings(); defaults = settings;
            loadChecked(&settings); assertUnchanged(&settings, &defaults);
        }
        for (size_t i = 0; i < sizeof(wrongTypes) / sizeof(wrongTypes[0]); i++) {
            resetRegistry();
            storeValue(field, wrongTypes[i], sizeof(DWORD), valid[field]);
            settings = new_Settings(); defaults = settings;
            loadChecked(&settings); assertUnchanged(&settings, &defaults);
        }
        resetRegistry();
        stored[field].result = ERROR_ACCESS_DENIED;
        settings = new_Settings(); defaults = settings;
        loadChecked(&settings); assertUnchanged(&settings, &defaults);
    }

    // Everything that is saved loads back unchanged.
    resetRegistry();
    settings = new_Settings();
    for (int i = 0; i < FIELD_COUNT; i++) storeValue(i, REG_DWORD, sizeof(DWORD), valid[i]);
    loadChecked(&settings);
    resetRegistry();
    allowWrites = true;
    settings.save(&settings);
    allowWrites = false;
    assert(writeCalls == FIELD_COUNT);
    writeCalls = closeCalls = 0;
    defaults = new_Settings();
    loadChecked(&defaults);
    assertUnchanged(&defaults, &settings);

    // A malformed load retains the caller's current settings, not just defaults.
    resetRegistry();
    settings = new_Settings(); settings.preset = PRESET_GHOST; settings.customAlpha = 200; settings.explorerAuto = false;
    defaults = settings;
    storeValue(0, REG_SZ, 1, 1); storeValue(3, REG_DWORD, 4, 99); storeValue(4, REG_DWORD, 4, 500);
    loadChecked(&settings); assertUnchanged(&settings, &defaults);
    puts("Settings type, size, range and error-path validation passed using registry mocks only.");
    return 0;
}
