/* Loaded by the tray app into the Windows 11 shell processes through the XAML
 * diagnostics API. It changes the opacity of backgrounds only, so icons, text
 * and hit testing stay untouched. It has no settings: the app sends a level. */
#define COBJMACROS
#include <windows.h>
#include <ocidl.h>
#include <stdlib.h>
#include <wchar.h>

#include "ShellTapProtocol.h"
#include "XamlDiagnostics.h"

#define UI_WINDOW_CLASS L"SystemTransparency.ShellTap.Ui"
#define WM_UI_REFRESH (WM_APP + 2)
#define MAX_UI_THREADS 32
#define TICK_TIMER 1
#define TICK_MS 2000

typedef enum {
    FADE_ELEMENT, /* The element is nothing but a background or a shadow. */
    FADE_BRUSHES  /* It contains icons and text: fade only what it paints. */
} FadeMode;

/* Element names are not a public contract. One that a Windows build does not
 * have is simply never matched, and that background keeps the system look. */
static const struct { const WCHAR *area, *name; FadeMode mode; } rules[] = {
    {SHELL_AREA_TASKBAR, L"BackgroundControl", FADE_ELEMENT},

    // Start and its phone companion. A shadow without its panel would remain
    // visible as a dark rectangle, so shadows fade along.
    {SHELL_AREA_START, L"AcrylicBorder", FADE_ELEMENT},
    {SHELL_AREA_START, L"AcrylicOverlay", FADE_ELEMENT},
    {SHELL_AREA_START, L"StartDropShadow", FADE_ELEMENT},
    {SHELL_AREA_START, L"RightCompanionDropShadow", FADE_ELEMENT},
    // Search, which replaces Start while typing.
    {SHELL_AREA_START, L"AppBorder", FADE_ELEMENT},
    {SHELL_AREA_START, L"AccentAppBorder", FADE_ELEMENT},
    {SHELL_AREA_START, L"LayerBorder", FADE_ELEMENT},
    {SHELL_AREA_START, L"AccentLayerBorder", FADE_ELEMENT},
    {SHELL_AREA_START, L"dropshadow", FADE_ELEMENT},

    // Notification center, calendar and notification banners.
    {SHELL_AREA_NOTIFICATIONS, L"NotificationCenterGrid", FADE_BRUSHES},
    {SHELL_AREA_NOTIFICATIONS, L"CalendarCenterGrid", FADE_BRUSHES},
    {SHELL_AREA_NOTIFICATIONS, L"CalendarHeaderMinimizedOverlay", FADE_BRUSHES},
    {SHELL_AREA_NOTIFICATIONS, L"CalendarControlScrollViewer", FADE_BRUSHES},
    {SHELL_AREA_NOTIFICATIONS, L"FocusGrid", FADE_BRUSHES},
    {SHELL_AREA_NOTIFICATIONS, L"ToastBackgroundBorder", FADE_BRUSHES},
    {SHELL_AREA_NOTIFICATIONS, L"ToastBackgroundBorder2", FADE_BRUSHES},
    // Quick settings, its media card and its detail pages.
    {SHELL_AREA_NOTIFICATIONS, L"ControlCenterRegion", FADE_BRUSHES},
    {SHELL_AREA_NOTIFICATIONS, L"MediaTransportControlsRegion", FADE_BRUSHES},
    {SHELL_AREA_NOTIFICATIONS, L"MediaTransportControlsRoot", FADE_BRUSHES},
    {SHELL_AREA_NOTIFICATIONS, L"FullScreenPageRoot", FADE_BRUSHES},
    {SHELL_AREA_NOTIFICATIONS, L"PageHeader", FADE_BRUSHES},
    {SHELL_AREA_NOTIFICATIONS, L"PageContent", FADE_BRUSHES},
    {SHELL_AREA_NOTIFICATIONS, L"ListContent", FADE_BRUSHES},
};
/* The strip behind the quick settings footer: an unnamed Border in this Grid. */
#define FOOTER_PARENT L"L1Grid"

static const struct { const IID* iid; int get, put; } opacity[] = {
    [FADE_ELEMENT] = {&IID_XamlUiElement, XAML_UIELEMENT_GET_OPACITY, XAML_UIELEMENT_PUT_OPACITY},
    [FADE_BRUSHES] = {&IID_XamlBrush, XAML_BRUSH_GET_OPACITY, XAML_BRUSH_PUT_OPACITY},
};

#define BRUSH_COUNT 2
static const struct { const IID* iid; int slot; } brushProperties[BRUSH_COUNT][4] = {
    {{&IID_XamlPanel, XAML_PANEL_GET_BACKGROUND}, {&IID_XamlBorder, XAML_BORDER_GET_BACKGROUND},
     {&IID_XamlControl, XAML_CONTROL_GET_BACKGROUND}, {&IID_XamlContentPresenter4, XAML_CONTENTPRESENTER4_GET_BACKGROUND}},
    {{&IID_XamlGrid2, XAML_GRID2_GET_BORDERBRUSH}, {&IID_XamlBorder, XAML_BORDER_GET_BORDERBRUSH},
     {&IID_XamlControl, XAML_CONTROL_GET_BORDERBRUSH}, {&IID_XamlContentPresenter4, XAML_CONTENTPRESENTER4_GET_BORDERBRUSH}},
};

/* An object whose Opacity is currently changed, and the value to put back. */
typedef struct { IUnknown* object; double original; } Fade;

typedef struct Target {
    struct Target* next;
    InstanceHandle handle;
    FadeMode mode;
    BOOL removed;
    IUnknown* element;
    Fade fades[BRUSH_COUNT]; // FADE_ELEMENT uses only the first.
} Target;

/* XAML objects belong to one UI thread. Each such thread has its own targets
 * and a message window, so none of this needs a lock. */
typedef struct { Target* targets; BOOL busy; } UiThread;

static CRITICAL_SECTION uiWindowsLock;
static HWND uiWindows[MAX_UI_THREADS];
static int uiWindowCount;

static HINSTANCE module;
static DWORD uiThreadSlot = TLS_OUT_OF_INDEXES;
static volatile LONG started;
static volatile LONG level = SHELL_LEVEL_OFF;
static XamlDiagnostics* diagnostics;
static const WCHAR* area;

static void setOpacity(const Fade* fade, FadeMode mode, double value) {
    double current;
    // Skipping equal values keeps the periodic refresh free of any rendering.
    if (SUCCEEDED(XAML_METHOD(fade->object, opacity[mode].get, XamlGetDouble)(fade->object, &current)) && current == value) return;
    XAML_METHOD(fade->object, opacity[mode].put, XamlPutDouble)(fade->object, value);
}

/* Another fade of the same object: several elements may paint with one brush. */
static const Fade* findShared(const UiThread* ui, const Fade* fade, const IUnknown* object) {
    for (const Target* target = ui->targets; target; target = target->next)
        for (int i = 0; i < BRUSH_COUNT; i++)
            if (&target->fades[i] != fade && target->fades[i].object == object) return &target->fades[i];
    return NULL;
}

static void endFade(const UiThread* ui, Fade* fade, FadeMode mode) {
    if (!fade->object) return;
    if (!findShared(ui, fade, fade->object)) setOpacity(fade, mode, fade->original);
    IUnknown_Release(fade->object);
    fade->object = NULL;
}

/* Takes over the reference to object, which may be NULL. */
static void updateFade(const UiThread* ui, Fade* fade, FadeMode mode, IUnknown* object, LONG wanted) {
    if (object == fade->object) {
        if (object) IUnknown_Release(object);
    } else {
        // The element was given another brush, for example by a theme change.
        endFade(ui, fade, mode);
        if (object) {
            const Fade* shared = findShared(ui, fade, object);
            double original = 1.0;
            if (shared) original = shared->original;
            else if (FAILED(XAML_METHOD(object, opacity[mode].get, XamlGetDouble)(object, &original))) original = 1.0;
            fade->original = original;
            fade->object = object;
        }
    }
    if (fade->object) setOpacity(fade, mode, fade->original * wanted / 255.0);
}

static IUnknown* currentBrush(IUnknown* element, int property) {
    for (int i = 0; i < 4; i++) {
        IUnknown *owner = NULL, *value = NULL, *brush = NULL;
        if (FAILED(IUnknown_QueryInterface(element, brushProperties[property][i].iid, (void**)&owner))) continue;
        HRESULT result = XAML_METHOD(owner, brushProperties[property][i].slot, XamlGetObject)(owner, &value);
        IUnknown_Release(owner);
        if (SUCCEEDED(result) && value) {
            IUnknown_QueryInterface(value, &IID_XamlBrush, (void**)&brush);
            IUnknown_Release(value);
        }
        return brush;
    }
    return NULL;
}

static void refreshTarget(const UiThread* ui, Target* target) {
    LONG wanted = level;
    for (int i = 0; i < BRUSH_COUNT; i++) {
        IUnknown* object = NULL;
        if (wanted == SHELL_LEVEL_OFF) { endFade(ui, &target->fades[i], target->mode); continue; }
        if (target->mode == FADE_BRUSHES) object = currentBrush(target->element, i);
        else if (!i) IUnknown_QueryInterface(target->element, opacity[FADE_ELEMENT].iid, (void**)&object);
        updateFade(ui, &target->fades[i], target->mode, object, wanted);
    }
}

/* Frees removed targets. Their opacity is put back first: XAML may insert the
 * same element or use the same brush again, which must not fade it twice. */
static void sweepTargets(UiThread* ui) {
    for (Target** link = &ui->targets; *link;) {
        Target* target = *link;
        if (!target->removed) { link = &target->next; continue; }
        for (int i = 0; i < BRUSH_COUNT; i++) endFade(ui, &target->fades[i], target->mode);
        *link = target->next;
        IUnknown_Release(target->element);
        free(target);
    }
}

static void refreshThread(UiThread* ui) {
    // XAML could report a tree change from within a call. New targets are
    // linked in front and removed ones only marked, so iterating stays valid.
    if (ui->busy) return;
    ui->busy = TRUE;
    for (Target* target = ui->targets; target; target = target->next)
        if (!target->removed) refreshTarget(ui, target);
    sweepTargets(ui);
    ui->busy = FALSE;
}

static LRESULT CALLBACK uiProc(HWND hwnd, UINT msg, WPARAM w, LPARAM l) {
    if (msg != WM_UI_REFRESH) return DefWindowProcW(hwnd, msg, w, l);
    UiThread* ui = TlsGetValue(uiThreadSlot);
    if (ui) refreshThread(ui);
    return 0;
}

static UiThread* ensureUiThread(void) {
    UiThread* ui = TlsGetValue(uiThreadSlot);
    if (ui) return ui;
    HWND window = CreateWindowExW(0, UI_WINDOW_CLASS, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, NULL, module, NULL);
    if (!window) return NULL;
    EnterCriticalSection(&uiWindowsLock);
    BOOL stored = uiWindowCount < MAX_UI_THREADS;
    if (stored) uiWindows[uiWindowCount++] = window;
    LeaveCriticalSection(&uiWindowsLock);
    if (stored) ui = calloc(1, sizeof(*ui));
    if (!ui || !TlsSetValue(uiThreadSlot, ui)) {
        DestroyWindow(window); // postRefresh drops the stored handle.
        free(ui);
        return NULL;
    }
    return ui;
}

static void postRefresh(void) {
    EnterCriticalSection(&uiWindowsLock);
    for (int i = 0; i < uiWindowCount;) {
        if (PostMessageW(uiWindows[i], WM_UI_REFRESH, 0, 0) || GetLastError() != ERROR_INVALID_WINDOW_HANDLE) i++;
        else uiWindows[i] = uiWindows[--uiWindowCount];
    }
    LeaveCriticalSection(&uiWindowsLock);
}

static BOOL isFooter(const ParentChildRelation* relation, const VisualElement* element) {
    if (wcscmp(area, SHELL_AREA_NOTIFICATIONS) || !element->Type || wcscmp(element->Type, L"Windows.UI.Xaml.Controls.Border") ||
        (element->Name && *element->Name)) return FALSE;
    IUnknown *parent = NULL, *framework = NULL;
    HSTRING name = NULL;
    if (FAILED(diagnostics->lpVtbl->GetIInspectableFromHandle(diagnostics, relation->Parent, &parent)) || !parent) return FALSE;
    if (SUCCEEDED(IUnknown_QueryInterface(parent, &IID_XamlFrameworkElement, (void**)&framework))) {
        XAML_METHOD(framework, XAML_FRAMEWORKELEMENT_GET_NAME, XamlGetString)(framework, &name);
        IUnknown_Release(framework);
    }
    IUnknown_Release(parent);
    BOOL match = !wcscmp(WindowsGetStringRawBuffer(name, NULL), FOOTER_PARENT);
    WindowsDeleteString(name);
    return match;
}

static BOOL findRule(const ParentChildRelation* relation, const VisualElement* element, FadeMode* mode) {
    for (size_t i = 0; element->Name && i < sizeof(rules) / sizeof(rules[0]); i++) {
        if (wcscmp(rules[i].name, element->Name) || wcscmp(rules[i].area, area)) continue;
        *mode = rules[i].mode;
        return TRUE;
    }
    *mode = FADE_BRUSHES;
    return isFooter(relation, element);
}

static void addTarget(InstanceHandle handle, FadeMode mode) {
    UiThread* ui = ensureUiThread();
    if (!ui) return;
    for (Target* target = ui->targets; target; target = target->next)
        if (target->handle == handle && !target->removed) return;
    Target* target = calloc(1, sizeof(*target));
    if (!target) return;
    target->handle = handle;
    target->mode = mode;
    if (FAILED(diagnostics->lpVtbl->GetIInspectableFromHandle(diagnostics, handle, &target->element)) || !target->element) {
        free(target);
        return;
    }
    target->next = ui->targets;
    ui->targets = target;
    if (level != SHELL_LEVEL_OFF) refreshTarget(ui, target);
}

static void removeTarget(InstanceHandle handle) {
    UiThread* ui = TlsGetValue(uiThreadSlot);
    if (!ui) return;
    BOOL found = FALSE;
    for (Target* target = ui->targets; target; target = target->next)
        if (target->handle == handle) found = target->removed = TRUE;
    if (!found || ui->busy) return;
    ui->busy = TRUE;
    sweepTargets(ui);
    ui->busy = FALSE;
}

/* These COM objects are static and live as long as the pinned module. */
static HRESULT STDMETHODCALLTYPE callbackQuery(VisualTreeCallback* self, REFIID iid, void** out) {
    if (!out) return E_POINTER;
    *out = IsEqualIID(iid, &IID_IUnknown) || IsEqualIID(iid, &IID_VisualTreeCallback) ||
        IsEqualIID(iid, &IID_VisualTreeCallback2) ? self : NULL;
    return *out ? S_OK : E_NOINTERFACE;
}
static ULONG STDMETHODCALLTYPE callbackRef(VisualTreeCallback* self) { (void)self; return 1; }
/* Called on the UI thread of the element. */
static HRESULT STDMETHODCALLTYPE callbackChange(VisualTreeCallback* self, ParentChildRelation relation,
        VisualElement element, VisualMutationType mutation) {
    (void)self;
    FadeMode mode;
    if (mutation == VISUAL_REMOVE) removeTarget(element.Handle);
    else if (findRule(&relation, &element, &mode)) addTarget(element.Handle, mode);
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE callbackState(VisualTreeCallback* self, InstanceHandle element, int state, LPCWSTR context) {
    (void)self; (void)element; (void)state; (void)context;
    return S_OK;
}
static const VisualTreeCallbackVtbl callbackVtbl = {callbackQuery, callbackRef, callbackRef, callbackChange, callbackState};
static VisualTreeCallback callback = {&callbackVtbl};

static LRESULT CALLBACK controlProc(HWND hwnd, UINT msg, WPARAM w, LPARAM l) {
    static HWND owner;
    if (msg == WM_SHELL_TAP_LEVEL) {
        owner = (HWND)l;
        InterlockedExchange(&level, max(SHELL_LEVEL_OFF, min(255, (LONG)w)));
    } else if (msg == WM_TIMER && w == TICK_TIMER) {
        if (!IsWindow(owner)) InterlockedExchange(&level, SHELL_LEVEL_OFF);
    } else return DefWindowProcW(hwnd, msg, w, l);
    // The tick also covers brushes that a theme change has replaced.
    if (level == SHELL_LEVEL_OFF) KillTimer(hwnd, TICK_TIMER);
    else SetTimer(hwnd, TICK_TIMER, TICK_MS, NULL);
    postRefresh();
    return 0;
}

/* Advising on the thread that called SetSite can deadlock the UI thread, so a
 * separate thread advises and then serves the control window. */
static DWORD WINAPI controlThread(void* parameter) {
    (void)parameter;
    CoInitializeEx(NULL, COINIT_MULTITHREADED);
    WNDCLASSW ui = {.lpfnWndProc = uiProc, .hInstance = module, .lpszClassName = UI_WINDOW_CLASS};
    WNDCLASSW control = {.lpfnWndProc = controlProc, .hInstance = module, .lpszClassName = SHELL_TAP_CONTROL_CLASS};
    RegisterClassW(&ui);
    RegisterClassW(&control);
    // Created first: the window tells the app that this process is attached.
    HWND window = CreateWindowExW(0, SHELL_TAP_CONTROL_CLASS, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, NULL, module, NULL);
    VisualTreeService* service = NULL;
    HRESULT result = window ? diagnostics->lpVtbl->QueryInterface(diagnostics, &IID_VisualTreeService, (void**)&service) : E_FAIL;
    if (SUCCEEDED(result)) result = service->lpVtbl->AdviseVisualTreeChange(service, &callback);
    if (SUCCEEDED(result)) {
        MSG message;
        while (GetMessageW(&message, NULL, 0, 0) > 0) DispatchMessageW(&message);
    }
    if (window) DestroyWindow(window);
    if (service) service->lpVtbl->Release(service);
    CoUninitialize();
    InterlockedExchange(&started, 0);
    return 0;
}

static const WCHAR* findArea(const WCHAR* name) {
    for (size_t i = 0; name && i < sizeof(rules) / sizeof(rules[0]); i++)
        if (!wcscmp(rules[i].area, name)) return rules[i].area;
    return NULL;
}

static HRESULT STDMETHODCALLTYPE siteQuery(IObjectWithSite* self, REFIID iid, void** out) {
    if (!out) return E_POINTER;
    *out = IsEqualIID(iid, &IID_IUnknown) || IsEqualIID(iid, &IID_IObjectWithSite) ? self : NULL;
    return *out ? S_OK : E_NOINTERFACE;
}
static ULONG STDMETHODCALLTYPE siteRef(IObjectWithSite* self) { (void)self; return 1; }
static HRESULT STDMETHODCALLTYPE siteSet(IObjectWithSite* self, IUnknown* site) {
    (void)self;
    if (!site || InterlockedCompareExchange(&started, 1, 0)) return S_OK;
    BSTR data = NULL;
    HRESULT result = IUnknown_QueryInterface(site, &IID_XamlDiagnostics, (void**)&diagnostics);
    if (SUCCEEDED(result)) result = diagnostics->lpVtbl->GetInitializationData(diagnostics, &data);
    if (SUCCEEDED(result)) {
        area = findArea(data);
        SysFreeString(data);
        HANDLE thread = area ? CreateThread(NULL, 0, controlThread, NULL, 0, NULL) : NULL;
        // diagnostics stays referenced for the lifetime of the process.
        if (thread) { CloseHandle(thread); return S_OK; }
        result = E_FAIL;
    }
    InterlockedExchange(&started, 0);
    return result;
}
static HRESULT STDMETHODCALLTYPE siteGet(IObjectWithSite* self, REFIID iid, void** out) {
    (void)self;
    if (!out) return E_POINTER;
    *out = NULL;
    return diagnostics ? diagnostics->lpVtbl->QueryInterface(diagnostics, iid, out) : E_FAIL;
}
static IObjectWithSiteVtbl siteVtbl = {siteQuery, siteRef, siteRef, siteSet, siteGet};
static IObjectWithSite siteObject = {&siteVtbl};

static HRESULT STDMETHODCALLTYPE factoryQuery(IClassFactory* self, REFIID iid, void** out) {
    if (!out) return E_POINTER;
    *out = IsEqualIID(iid, &IID_IUnknown) || IsEqualIID(iid, &IID_IClassFactory) ? self : NULL;
    return *out ? S_OK : E_NOINTERFACE;
}
static ULONG STDMETHODCALLTYPE factoryRef(IClassFactory* self) { (void)self; return 1; }
static HRESULT STDMETHODCALLTYPE factoryCreate(IClassFactory* self, IUnknown* outer, REFIID iid, void** out) {
    (void)self;
    return outer ? CLASS_E_NOAGGREGATION : siteQuery(&siteObject, iid, out);
}
static HRESULT STDMETHODCALLTYPE factoryLock(IClassFactory* self, BOOL locked) { (void)self; (void)locked; return S_OK; }
static IClassFactoryVtbl factoryVtbl = {factoryQuery, factoryRef, factoryRef, factoryCreate, factoryLock};
static IClassFactory factory = {&factoryVtbl};

__declspec(dllexport) HRESULT WINAPI DllGetClassObject(REFCLSID clsid, REFIID iid, void** out) {
    if (!out) return E_POINTER;
    *out = NULL;
    return IsEqualCLSID(clsid, &CLSID_ShellTap) ? factoryQuery(&factory, iid, out) : CLASS_E_CLASSNOTAVAILABLE;
}

/* XAML keeps calling into this module, so it is never safe to unload. */
__declspec(dllexport) HRESULT WINAPI DllCanUnloadNow(void) { return S_FALSE; }

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, void* reserved) {
    (void)reserved;
    if (reason != DLL_PROCESS_ATTACH) return TRUE;
    HMODULE pinned;
    module = instance;
    InitializeCriticalSection(&uiWindowsLock);
    uiThreadSlot = TlsAlloc();
    DisableThreadLibraryCalls(instance);
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_PIN | GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, (LPCWSTR)&siteObject, &pinned);
    return uiThreadSlot != TLS_OUT_OF_INDEXES;
}
