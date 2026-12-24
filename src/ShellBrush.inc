/* Shell templates share brush resources across unrelated panels. Give each
 * modified property its own brush so its opacity cannot affect another area. */
static const IID IID_SolidBrush = {0x9d850850,0x66f3,0x48df,{0x9a,0x8f,0x82,0x4b,0xd5,0xe0,0x70,0xaf}};
static const IID IID_AcrylicBrush = {0x79bbcf4e,0xcd66,0x4f1b,{0xa8,0xb6,0xcd,0x6d,0x29,0x77,0xc1,0x8d}};
static const IID IID_AcrylicBrush2 = {0xc9645383,0xb19e,0x5ac0,{0x86,0xff,0x3d,0x90,0x50,0x6d,0xbc,0xda}};
static const IID IID_AcrylicFactory = {0x81a32568,0xf6cc,0x4013,{0x83,0x63,0x92,0x8a,0xe2,0x3b,0x7a,0x61}};
static const IID IID_CompositionBrush = {0x03e432d9,0xb35c,0x4a79,{0x81,0x1c,0xc5,0x65,0x20,0x04,0xda,0x0e}};

typedef HRESULT (STDMETHODCALLTYPE* BrushPutObject)(void*, IUnknown*);
typedef HRESULT (STDMETHODCALLTYPE* BrushGetU32)(void*, UINT32*);
typedef HRESULT (STDMETHODCALLTYPE* BrushPutU32)(void*, UINT32);
typedef HRESULT (STDMETHODCALLTYPE* BrushGetI64)(void*, INT64*);
typedef HRESULT (STDMETHODCALLTYPE* BrushPutI64)(void*, INT64);
typedef HRESULT (STDMETHODCALLTYPE* BrushGetBool)(void*, BYTE*);
typedef HRESULT (STDMETHODCALLTYPE* BrushPutBool)(void*, BYTE);

static BOOL copyBrushObject(IUnknown* from, IUnknown* to, int slot) {
    IUnknown* value = NULL;
    HRESULT result = XAML_METHOD(from,slot,XamlGetObject)(from,&value);
    if (SUCCEEDED(result) && (value || slot == 6)) result = XAML_METHOD(to,slot+1,BrushPutObject)(to,value);
    if (value) IUnknown_Release(value);
    return SUCCEEDED(result);
}

static IUnknown* cloneBrush(IUnknown* brush) {
    IUnknown *original = NULL, *instance = NULL, *copy = NULL, *result = NULL;
    BOOL solid = SUCCEEDED(IUnknown_QueryInterface(brush,&IID_SolidBrush,(void**)&original));
    if (!solid && FAILED(IUnknown_QueryInterface(brush,&IID_AcrylicBrush,(void**)&original))) return NULL;
    const WCHAR* type = solid ? L"Windows.UI.Xaml.Media.SolidColorBrush" : L"Windows.UI.Xaml.Media.AcrylicBrush";
    HSTRING name = NULL;
    HRESULT status = WindowsCreateString(type,(UINT32)wcslen(type),&name);
    if (SUCCEEDED(status) && solid) status = RoActivateInstance(name,(IInspectable**)&instance);
    else if (SUCCEEDED(status)) {
        typedef HRESULT (STDMETHODCALLTYPE* CreateBrush)(void*, IUnknown*, IUnknown**, IUnknown**);
        IUnknown *factory = NULL, *inner = NULL;
        status = RoGetActivationFactory(name,&IID_AcrylicFactory,(void**)&factory);
        if (SUCCEEDED(status)) status = XAML_METHOD(factory,6,CreateBrush)(factory,NULL,&inner,&instance);
        if (factory) IUnknown_Release(factory);
        if (inner) IUnknown_Release(inner);
    }
    WindowsDeleteString(name);
    if (SUCCEEDED(status)) status = IUnknown_QueryInterface(instance,solid ? &IID_SolidBrush : &IID_AcrylicBrush,(void**)&copy);
    if (SUCCEEDED(status)) {
        UINT32 color = 0;
        status = XAML_METHOD(original,solid ? 6 : 8,BrushGetU32)(original,&color);
        if (SUCCEEDED(status)) status = XAML_METHOD(copy,solid ? 7 : 9,BrushPutU32)(copy,color);
    }
    if (SUCCEEDED(status) && !solid) {
        UINT32 source = 0; double tint = 1; INT64 duration = 0; BYTE fallback = FALSE;
        status = XAML_METHOD(original,6,BrushGetU32)(original,&source);
        if (SUCCEEDED(status)) status = XAML_METHOD(copy,7,BrushPutU32)(copy,source);
        if (SUCCEEDED(status)) status = XAML_METHOD(original,10,XamlGetDouble)(original,&tint);
        if (SUCCEEDED(status)) status = XAML_METHOD(copy,11,XamlPutDouble)(copy,tint);
        if (SUCCEEDED(status)) status = XAML_METHOD(original,12,BrushGetI64)(original,&duration);
        if (SUCCEEDED(status)) status = XAML_METHOD(copy,13,BrushPutI64)(copy,duration);
        if (SUCCEEDED(status)) status = XAML_METHOD(original,14,BrushGetBool)(original,&fallback);
        if (SUCCEEDED(status)) status = XAML_METHOD(copy,15,BrushPutBool)(copy,fallback);
        IUnknown *a = NULL, *b = NULL;
        if (SUCCEEDED(IUnknown_QueryInterface(brush,&IID_CompositionBrush,(void**)&a)) &&
                SUCCEEDED(IUnknown_QueryInterface(instance,&IID_CompositionBrush,(void**)&b))) {
            UINT32 color = 0;
            if (FAILED(XAML_METHOD(a,6,BrushGetU32)(a,&color)) || FAILED(XAML_METHOD(b,7,BrushPutU32)(b,color))) status = E_FAIL;
        }
        if (a) IUnknown_Release(a);
        if (b) IUnknown_Release(b);
        a = b = NULL;
        if (SUCCEEDED(IUnknown_QueryInterface(brush,&IID_AcrylicBrush2,(void**)&a)) &&
                SUCCEEDED(IUnknown_QueryInterface(instance,&IID_AcrylicBrush2,(void**)&b))) {
            if (!copyBrushObject(a,b,6)) status = E_FAIL;
        }
        if (a) IUnknown_Release(a);
        if (b) IUnknown_Release(b);
    }
    if (SUCCEEDED(status)) status = IUnknown_QueryInterface(instance,&IID_XamlBrush,(void**)&result);
    if (result) {
        double alpha = 1;
        if (FAILED(XAML_METHOD(brush,6,XamlGetDouble)(brush,&alpha)) ||
                FAILED(XAML_METHOD(result,7,XamlPutDouble)(result,alpha)) ||
                (solid && (!copyBrushObject(brush,result,8) || !copyBrushObject(brush,result,10)))) {
            IUnknown_Release(result); result = NULL;
        }
    }
    if (original) IUnknown_Release(original);
    if (instance) IUnknown_Release(instance);
    if (copy) IUnknown_Release(copy);
    return result;
}
