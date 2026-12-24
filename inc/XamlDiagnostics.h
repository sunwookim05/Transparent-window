/* C declarations of the documented XAML interfaces ShellTap needs, which MinGW
 * does not ship (Windows SDK: xamlOM.h, windows.ui.xaml*.h). Order is ABI. */
#ifndef __XAML_DIAGNOSTICS_H
#define __XAML_DIAGNOSTICS_H

#include <windows.h>
#include <oleauto.h>
#include <winstring.h>

typedef unsigned long long InstanceHandle;
typedef enum { VISUAL_ADD, VISUAL_REMOVE } VisualMutationType;

typedef struct {
    BSTR FileName;
    unsigned int LineNumber, ColumnNumber, CharPosition;
    BSTR Hash;
} SourceInfo;

typedef struct {
    InstanceHandle Parent, Child;
    unsigned int ChildIndex;
} ParentChildRelation;

typedef struct {
    InstanceHandle Handle;
    SourceInfo SrcInfo;
    BSTR Type, Name;
    unsigned int NumChildren;
} VisualElement;

typedef struct VisualTreeCallback VisualTreeCallback;
typedef struct {
    HRESULT (STDMETHODCALLTYPE* QueryInterface)(VisualTreeCallback*, REFIID, void**);
    ULONG (STDMETHODCALLTYPE* AddRef)(VisualTreeCallback*);
    ULONG (STDMETHODCALLTYPE* Release)(VisualTreeCallback*);
    HRESULT (STDMETHODCALLTYPE* OnVisualTreeChange)(VisualTreeCallback*, ParentChildRelation, VisualElement, VisualMutationType);
    HRESULT (STDMETHODCALLTYPE* OnElementStateChanged)(VisualTreeCallback*, InstanceHandle, int, LPCWSTR);
} VisualTreeCallbackVtbl;
struct VisualTreeCallback { const VisualTreeCallbackVtbl* lpVtbl; };

typedef struct VisualTreeService VisualTreeService;
typedef struct {
    HRESULT (STDMETHODCALLTYPE* QueryInterface)(VisualTreeService*, REFIID, void**);
    ULONG (STDMETHODCALLTYPE* AddRef)(VisualTreeService*);
    ULONG (STDMETHODCALLTYPE* Release)(VisualTreeService*);
    HRESULT (STDMETHODCALLTYPE* AdviseVisualTreeChange)(VisualTreeService*, VisualTreeCallback*);
    /* Remaining methods are not used. */
} VisualTreeServiceVtbl;
struct VisualTreeService { const VisualTreeServiceVtbl* lpVtbl; };

typedef struct XamlDiagnostics XamlDiagnostics;
typedef struct {
    HRESULT (STDMETHODCALLTYPE* QueryInterface)(XamlDiagnostics*, REFIID, void**);
    ULONG (STDMETHODCALLTYPE* AddRef)(XamlDiagnostics*);
    ULONG (STDMETHODCALLTYPE* Release)(XamlDiagnostics*);
    HRESULT (STDMETHODCALLTYPE* GetDispatcher)(XamlDiagnostics*, IUnknown**);
    HRESULT (STDMETHODCALLTYPE* GetUiLayer)(XamlDiagnostics*, IUnknown**);
    HRESULT (STDMETHODCALLTYPE* GetApplication)(XamlDiagnostics*, IUnknown**);
    HRESULT (STDMETHODCALLTYPE* GetIInspectableFromHandle)(XamlDiagnostics*, InstanceHandle, IUnknown**);
    HRESULT (STDMETHODCALLTYPE* GetHandleFromIInspectable)(XamlDiagnostics*, IUnknown*, InstanceHandle*);
    HRESULT (STDMETHODCALLTYPE* HitTest)(XamlDiagnostics*, RECT, unsigned int*, InstanceHandle**);
    HRESULT (STDMETHODCALLTYPE* RegisterInstance)(XamlDiagnostics*, IUnknown*, InstanceHandle*);
    HRESULT (STDMETHODCALLTYPE* GetInitializationData)(XamlDiagnostics*, BSTR*);
} XamlDiagnosticsVtbl;
struct XamlDiagnostics { const XamlDiagnosticsVtbl* lpVtbl; };

static const IID IID_VisualTreeCallback =
    {0xaa7a8931, 0x80e4, 0x4fec, {0x8f, 0x3b, 0x55, 0x3f, 0x87, 0xb4, 0x96, 0x6e}};
static const IID IID_VisualTreeCallback2 =
    {0xbad9eb88, 0xae77, 0x4397, {0xb9, 0x48, 0x5f, 0xa2, 0xdb, 0x0a, 0x19, 0xea}};
static const IID IID_VisualTreeService =
    {0xa593b11a, 0xd17f, 0x48bb, {0x8f, 0x66, 0x83, 0x91, 0x07, 0x31, 0xc8, 0xa5}};
static const IID IID_XamlDiagnostics =
    {0x18c9e2b6, 0x3f43, 0x4116, {0x9f, 0x2b, 0xff, 0x93, 0x5d, 0x77, 0x70, 0xd2}};

/* Windows.UI.Xaml objects expose dozens of methods of which only a few are
 * needed, so those are called by their vtable slot. */
#define XAML_METHOD(object, slot, type) ((type)(*(void***)(object))[slot])
typedef HRESULT (STDMETHODCALLTYPE* XamlGetObject)(void*, IUnknown**);
typedef HRESULT (STDMETHODCALLTYPE* XamlGetDouble)(void*, double*);
typedef HRESULT (STDMETHODCALLTYPE* XamlPutDouble)(void*, double);
typedef HRESULT (STDMETHODCALLTYPE* XamlGetString)(void*, HSTRING*);

static const IID IID_XamlUiElement = /* IUIElement */
    {0x676d0be9, 0xb65c, 0x41c6, {0xba, 0x40, 0x58, 0xcf, 0x87, 0xf2, 0x01, 0xc1}};
#define XAML_UIELEMENT_GET_OPACITY 9
#define XAML_UIELEMENT_PUT_OPACITY 10

static const IID IID_XamlUiElement10 =
    {0xd531c629,0xad2c,0x5f6b,{0xad,0xcf,0xfb,0x87,0x28,0x7d,0x18,0xd7}};
#define XAML_UIELEMENT10_GET_SHADOW 11
#define XAML_UIELEMENT10_PUT_SHADOW 12

static const IID IID_XamlFrameworkElement = /* IFrameworkElement */
    {0xa391d09b, 0x4a99, 0x4b7c, {0x9d, 0x8d, 0x6f, 0xa5, 0xd0, 0x1f, 0x6f, 0xbf}};
#define XAML_FRAMEWORKELEMENT_GET_NAME 33

static const IID IID_XamlBrush = /* Media.IBrush */
    {0x8806a321, 0x1e06, 0x422c, {0xa1, 0xcc, 0x01, 0x69, 0x65, 0x59, 0xe0, 0x21}};
#define XAML_BRUSH_GET_OPACITY 6
#define XAML_BRUSH_PUT_OPACITY 7

/* Classes with a background declare Background and BorderBrush separately. */
static const IID IID_XamlPanel = /* Controls.IPanel */
    {0xa50a4bbd, 0x8361, 0x469c, {0x90, 0xda, 0xe9, 0xa4, 0x0c, 0x74, 0x74, 0xdf}};
#define XAML_PANEL_GET_BACKGROUND 7
static const IID IID_XamlGrid2 = /* Controls.IGrid2 */
    {0xf76efa41, 0x380e, 0x45db, {0xbe, 0x87, 0x9e, 0x13, 0x26, 0xba, 0x4b, 0x57}};
#define XAML_GRID2_GET_BORDERBRUSH 6
static const IID IID_XamlBorder = /* Controls.IBorder */
    {0x797c4539, 0x45bd, 0x4633, {0xa0, 0x44, 0xbf, 0xb0, 0x2e, 0xf5, 0x17, 0x0f}};
#define XAML_BORDER_GET_BORDERBRUSH 6
#define XAML_BORDER_GET_BACKGROUND 10
static const IID IID_XamlControl = /* Controls.IControl */
    {0xa8912263, 0x2951, 0x4f58, {0xa9, 0xc5, 0x5a, 0x13, 0x4e, 0xaa, 0x7f, 0x07}};
#define XAML_CONTROL_GET_BACKGROUND 36
#define XAML_CONTROL_GET_BORDERBRUSH 40
static const IID IID_XamlContentPresenter4 = /* Controls.IContentPresenter4 */
    {0x997b1b17, 0x3bf8, 0x432b, {0x8f, 0xd9, 0x68, 0xc7, 0xba, 0xb2, 0x1f, 0x9d}};
#define XAML_CONTENTPRESENTER4_GET_BORDERBRUSH 14
#define XAML_CONTENTPRESENTER4_GET_BACKGROUND 22

#endif
