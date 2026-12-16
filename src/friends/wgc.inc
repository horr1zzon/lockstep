// ---- Windows Graphics Capture (16.12): кадр только окна игры, без уведомлений Steam/Telegram, панели задач и других окон.
// Тем же способом снимают окно OBS и Discord. Только Windows 11 (сборка 22000+): там можно снимать без жёлтой рамки
// (IsBorderRequired = false) и без курсора. На Windows 10 и при любой ошибке - прежний способ (PrintWindow / копия экрана).
// Все объекты живут в потоке распознавания (raidThread): пул кадров свободнопоточный, без очереди сообщений.
// Функции combase и d3d11 берутся через GetProcAddress, чтобы программа запускалась и там, где их нет.
// Выключить: config.ini [capture] wgc=0.
#include <d3d11.h>
#include <dxgi.h>
#include <inspectable.h>

namespace wgc {
typedef HSTRING__* HS;
struct SizeI { int32_t w, h; };
struct Token { int64_t v; };

// интерфейсы WinRT (ABI): порядок методов - как в метаданных Windows, после IInspectable
struct IItem : IInspectable {  // IGraphicsCaptureItem
    virtual HRESULT STDMETHODCALLTYPE get_DisplayName(HS*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Size(SizeI*) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_Closed(IUnknown*, Token*) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_Closed(Token) = 0;
};
struct IItemInterop : IUnknown {  // IGraphicsCaptureItemInterop
    virtual HRESULT STDMETHODCALLTYPE CreateForWindow(HWND, REFIID, void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateForMonitor(HMONITOR, REFIID, void**) = 0;
};
struct ISurface : IInspectable {};  // IDirect3DSurface (методы не нужны)
struct IFrame : IInspectable {      // IDirect3D11CaptureFrame
    virtual HRESULT STDMETHODCALLTYPE get_Surface(ISurface**) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_SystemRelativeTime(int64_t*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_ContentSize(SizeI*) = 0;
};
struct ISession : IInspectable {  // IGraphicsCaptureSession
    virtual HRESULT STDMETHODCALLTYPE StartCapture() = 0;
};
struct ISession2 : IInspectable {  // IGraphicsCaptureSession2
    virtual HRESULT STDMETHODCALLTYPE get_IsCursorCaptureEnabled(boolean*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_IsCursorCaptureEnabled(boolean) = 0;
};
struct ISession3 : IInspectable {  // IGraphicsCaptureSession3
    virtual HRESULT STDMETHODCALLTYPE get_IsBorderRequired(boolean*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_IsBorderRequired(boolean) = 0;
};
struct IPool : IInspectable {  // IDirect3D11CaptureFramePool
    virtual HRESULT STDMETHODCALLTYPE Recreate(IInspectable* dev, int32_t fmt, int32_t n, SizeI sz) = 0;
    virtual HRESULT STDMETHODCALLTYPE TryGetNextFrame(IFrame**) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_FrameArrived(IUnknown*, Token*) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_FrameArrived(Token) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateCaptureSession(IItem*, ISession**) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_DispatcherQueue(IInspectable**) = 0;
};
struct IPoolStatics2 : IInspectable {  // IDirect3D11CaptureFramePoolStatics2
    virtual HRESULT STDMETHODCALLTYPE CreateFreeThreaded(IInspectable* dev, int32_t fmt, int32_t n, SizeI sz, IPool**) = 0;
};
struct IClosable : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE Close() = 0;
};
struct IDxgiAccess : IUnknown {  // IDirect3DDxgiInterfaceAccess
    virtual HRESULT STDMETHODCALLTYPE GetInterface(REFIID, void**) = 0;
};
static const GUID IID_Item = {0x79c3f95b, 0x31f7, 0x4ec2, {0xa4, 0x64, 0x63, 0x2e, 0xf5, 0xd3, 0x07, 0x60}};
static const GUID IID_ItemInterop = {0x3628e81b, 0x3cac, 0x4c60, {0xb7, 0xf4, 0x23, 0xce, 0x0e, 0x0c, 0x33, 0x56}};
static const GUID IID_PoolStatics2 = {0x589b103f, 0x6bbc, 0x5df5, {0xa9, 0x91, 0x02, 0xe2, 0x8b, 0x3b, 0x66, 0xd5}};
static const GUID IID_Session2 = {0x2c39ae40, 0x7d2e, 0x5044, {0x80, 0x4e, 0x8b, 0x67, 0x99, 0xd4, 0xcf, 0x9e}};
static const GUID IID_Session3 = {0xf2cdd966, 0x22ae, 0x5ea1, {0x95, 0x96, 0x3a, 0x28, 0x93, 0x44, 0xc3, 0xbe}};
static const GUID IID_Closable = {0x30d5a829, 0x7fa4, 0x4026, {0x83, 0xbb, 0xd7, 0x5b, 0xae, 0x4e, 0xa9, 0x9e}};
static const GUID IID_DxgiAccess = {0xa9b3d012, 0x3df2, 0x4ee3, {0xb8, 0xd1, 0x86, 0x95, 0xf4, 0x57, 0xd3, 0xc1}};
static const GUID IID_D3DDevice = {0xa37624ab, 0x8d5f, 0x4650, {0x9d, 0x3e, 0x9e, 0xae, 0x3d, 0x9b, 0xc6, 0x70}};
static const GUID IID_Tex2D = {0x6f15aaf2, 0xd208, 0x4e89, {0x9a, 0xb4, 0x48, 0x95, 0x35, 0xd3, 0x4f, 0x9c}};
static const GUID IID_DxgiDev = {0x54ec77fa, 0x1377, 0x44e6, {0x8c, 0x32, 0x88, 0xfd, 0x5f, 0x44, 0xc8, 0x4c}};
static const int32_t FMT_BGRA = 87;  // DirectXPixelFormat::B8G8R8A8UIntNormalized

typedef HRESULT(WINAPI* PRoInit)(int);
typedef HRESULT(WINAPI* PRoFactory)(HS, REFIID, void**);
typedef HRESULT(WINAPI* PStrCreate)(const wchar_t*, UINT32, HS*);
typedef HRESULT(WINAPI* PStrDel)(HS);
typedef HRESULT(WINAPI* PD3DCreate)(IDXGIAdapter*, D3D_DRIVER_TYPE, HMODULE, UINT, const D3D_FEATURE_LEVEL*, UINT, UINT, ID3D11Device**,
                                    D3D_FEATURE_LEVEL*, ID3D11DeviceContext**);
typedef HRESULT(WINAPI* PWrapDev)(IDXGIDevice*, IInspectable**);

template <class T> static void rel(T*& p) { if (p) { p->Release(); p = nullptr; } }

struct State {
    bool tried = false, ok = false;     // окружение проверено / годится
    ULONGLONG offUntil = 0;             // после сбоя - не пробовать до
    PRoFactory roFactory = nullptr; PStrCreate strCreate = nullptr; PStrDel strDel = nullptr;
    ID3D11Device* dev = nullptr; ID3D11DeviceContext* ctx = nullptr; IInspectable* wdev = nullptr;
    HWND wnd = nullptr; IItem* item = nullptr; IPool* pool = nullptr; ISession* sess = nullptr;
    SizeI poolSz = {0, 0};
    ID3D11Texture2D* stage = nullptr; int stW = 0, stH = 0;
    std::vector<BYTE> img; int imgW = 0, imgH = 0; ULONGLONG imgAt = 0;  // последний кадр окна целиком (BGRA)
    bool logged = false;
    DWORD tid = 0;                      // поток, где созданы объекты (другие потоки берут прежний способ)
};
static State S;

static DWORD winBuild() {
    typedef LONG(WINAPI * PRtl)(OSVERSIONINFOW*);
    OSVERSIONINFOW v = {sizeof(v)};
    if (PRtl f = (PRtl)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion")) f(&v);
    return v.dwBuildNumber;
}
static bool factory(const wchar_t* cls, REFIID iid, void** out) {
    HS s = nullptr;
    if (FAILED(S.strCreate(cls, (UINT32)wcslen(cls), &s))) return false;
    HRESULT hr = S.roFactory(s, iid, out);
    S.strDel(s);
    return SUCCEEDED(hr) && *out;
}
static void stopSession() {
    if (S.sess) { IClosable* c = nullptr; if (SUCCEEDED(S.sess->QueryInterface(IID_Closable, (void**)&c)) && c) { c->Close(); c->Release(); } }
    if (S.pool) { IClosable* c = nullptr; if (SUCCEEDED(S.pool->QueryInterface(IID_Closable, (void**)&c)) && c) { c->Close(); c->Release(); } }
    rel(S.sess); rel(S.pool); rel(S.item); rel(S.stage);
    S.wnd = nullptr; S.poolSz = {0, 0}; S.stW = S.stH = 0; S.img.clear(); S.imgAt = 0;
}
static void fail(const wchar_t* why, HRESULT hr) {
    logLine(L"снимок игры: Windows Graphics Capture не работает (%ls, 0x%08lX) - прежний способ на 10 мин", why, (unsigned long)hr);
    stopSession();
    S.offUntil = GetTickCount64() + 600000;
}
// один раз: Windows 11, функции combase/d3d11, устройство D3D11
static bool init() {
    if (S.tried) return S.ok && S.tid == GetCurrentThreadId();
    S.tried = true;
    S.tid = GetCurrentThreadId();
    if (GetPrivateProfileIntW(L"capture", L"wgc", 1, g_cfgPath) == 0) { logLine(L"снимок игры: Windows Graphics Capture выключен в config.ini"); return false; }
    DWORD b = winBuild();
    if (b < 22000) { logLine(L"снимок игры: Windows сборка %lu (не Windows 11) - прежний способ", (unsigned long)b); return false; }
    HMODULE cb = LoadLibraryW(L"combase.dll"), d3 = LoadLibraryW(L"d3d11.dll");
    if (!cb || !d3) return false;
    PRoInit roInit = (PRoInit)GetProcAddress(cb, "RoInitialize");
    S.roFactory = (PRoFactory)GetProcAddress(cb, "RoGetActivationFactory");
    S.strCreate = (PStrCreate)GetProcAddress(cb, "WindowsCreateString");
    S.strDel = (PStrDel)GetProcAddress(cb, "WindowsDeleteString");
    PD3DCreate d3dCreate = (PD3DCreate)GetProcAddress(d3, "D3D11CreateDevice");
    PWrapDev wrap = (PWrapDev)GetProcAddress(d3, "CreateDirect3D11DeviceFromDXGIDevice");
    if (!roInit || !S.roFactory || !S.strCreate || !S.strDel || !d3dCreate || !wrap) return false;
    roInit(1);  // RO_INIT_MULTITHREADED; уже инициализирован - не страшно
    HRESULT hr = d3dCreate(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, D3D11_SDK_VERSION, &S.dev, nullptr, &S.ctx);
    if (FAILED(hr)) { logLine(L"снимок игры: D3D11 не создан (0x%08lX) - прежний способ", (unsigned long)hr); return false; }
    IDXGIDevice* dx = nullptr;
    if (FAILED(S.dev->QueryInterface(IID_DxgiDev, (void**)&dx)) || !dx) return false;
    IInspectable* insp = nullptr;
    hr = wrap(dx, &insp);
    dx->Release();
    if (FAILED(hr) || !insp) return false;
    hr = insp->QueryInterface(IID_D3DDevice, (void**)&S.wdev);
    insp->Release();
    if (FAILED(hr) || !S.wdev) return false;
    S.ok = true;
    return true;
}
// сессия для окна: без курсора и без жёлтой рамки (если рамку убрать нельзя - не снимаем этим способом)
static bool start(HWND gw) {
    stopSession();
    IItemInterop* io = nullptr;
    if (!factory(L"Windows.Graphics.Capture.GraphicsCaptureItem", IID_ItemInterop, (void**)&io)) { fail(L"нет GraphicsCaptureItem", 0); return false; }
    HRESULT hr = io->CreateForWindow(gw, IID_Item, (void**)&S.item);
    io->Release();
    if (FAILED(hr) || !S.item) { fail(L"окно не снимается", hr); return false; }
    S.item->get_Size(&S.poolSz);
    IPoolStatics2* ps = nullptr;
    if (!factory(L"Windows.Graphics.Capture.Direct3D11CaptureFramePool", IID_PoolStatics2, (void**)&ps)) { fail(L"нет FramePool", 0); return false; }
    hr = ps->CreateFreeThreaded(S.wdev, FMT_BGRA, 2, S.poolSz, &S.pool);
    ps->Release();
    if (FAILED(hr) || !S.pool) { fail(L"FramePool", hr); return false; }
    hr = S.pool->CreateCaptureSession(S.item, &S.sess);
    if (FAILED(hr) || !S.sess) { fail(L"сессия", hr); return false; }
    ISession3* s3 = nullptr;
    hr = S.sess->QueryInterface(IID_Session3, (void**)&s3);
    if (FAILED(hr) || !s3) { fail(L"нельзя убрать рамку", hr); return false; }
    hr = s3->put_IsBorderRequired(false);
    s3->Release();
    if (FAILED(hr)) { fail(L"нельзя убрать рамку", hr); return false; }
    ISession2* s2 = nullptr;
    if (SUCCEEDED(S.sess->QueryInterface(IID_Session2, (void**)&s2)) && s2) { s2->put_IsCursorCaptureEnabled(false); s2->Release(); }
    hr = S.sess->StartCapture();
    if (FAILED(hr)) { fail(L"StartCapture", hr); return false; }
    S.wnd = gw;
    return true;
}
// забрать самый свежий кадр из пула в S.img (окно целиком); false - нового кадра нет
static bool pull() {
    IFrame* last = nullptr;
    for (int i = 0; i < 8; ++i) {  // в пуле может лежать несколько - берём последний
        IFrame* f = nullptr;
        if (FAILED(S.pool->TryGetNextFrame(&f)) || !f) break;
        rel(last);
        last = f;
    }
    if (!last) return false;
    SizeI cs = {0, 0};
    last->get_ContentSize(&cs);
    ISurface* sf = nullptr;
    ID3D11Texture2D* tex = nullptr;
    bool ok = false;
    if (SUCCEEDED(last->get_Surface(&sf)) && sf) {
        IDxgiAccess* acc = nullptr;
        if (SUCCEEDED(sf->QueryInterface(IID_DxgiAccess, (void**)&acc)) && acc) { acc->GetInterface(IID_Tex2D, (void**)&tex); acc->Release(); }
    }
    if (tex) {
        D3D11_TEXTURE2D_DESC d;
        tex->GetDesc(&d);
        int w = min((int)d.Width, cs.w > 0 ? cs.w : (int)d.Width), h = min((int)d.Height, cs.h > 0 ? cs.h : (int)d.Height);
        if (!S.stage || S.stW != (int)d.Width || S.stH != (int)d.Height) {
            rel(S.stage);
            D3D11_TEXTURE2D_DESC sd = d;
            sd.Usage = D3D11_USAGE_STAGING; sd.BindFlags = 0; sd.CPUAccessFlags = D3D11_CPU_ACCESS_READ; sd.MiscFlags = 0;
            sd.MipLevels = 1; sd.ArraySize = 1; sd.SampleDesc.Count = 1; sd.SampleDesc.Quality = 0;
            if (SUCCEEDED(S.dev->CreateTexture2D(&sd, nullptr, &S.stage))) { S.stW = d.Width; S.stH = d.Height; }
        }
        if (S.stage) {
            S.ctx->CopyResource(S.stage, tex);
            D3D11_MAPPED_SUBRESOURCE m;
            if (SUCCEEDED(S.ctx->Map(S.stage, 0, D3D11_MAP_READ, 0, &m))) {
                S.img.resize((size_t)w * h * 4);
                for (int y = 0; y < h; ++y) memcpy(&S.img[(size_t)y * w * 4], (const BYTE*)m.pData + (size_t)y * m.RowPitch, (size_t)w * 4);
                S.ctx->Unmap(S.stage, 0);
                S.imgW = w; S.imgH = h; S.imgAt = GetTickCount64();
                ok = true;
            }
        }
        tex->Release();
    }
    rel(sf);
    rel(last);
    // окно поменяло размер - пересоздать пул под новый размер
    if (cs.w > 0 && cs.h > 0 && (cs.w != S.poolSz.w || cs.h != S.poolSz.h)) {
        S.poolSz = cs;
        S.pool->Recreate(S.wdev, FMT_BGRA, 2, cs);
    }
    return ok;
}
}  // namespace wgc

// кадр клиентской области окна игры (cw x ch, BGRA) через Windows Graphics Capture; false - этим способом не вышло
static bool wgcGrab(HWND gw, int cw, int ch, std::vector<BYTE>& out) {
    using namespace wgc;
    ULONGLONG now = GetTickCount64();
    if (now < S.offUntil || !init()) return false;
    if (S.wnd != gw || !S.sess) {
        if (!start(gw)) return false;
        for (int i = 0; i < 20 && !pull(); ++i) Sleep(15);  // первый кадр приходит не сразу
    } else if (!pull() && now - S.imgAt > 1500) {
        for (int i = 0; i < 6 && !pull(); ++i) Sleep(15);
    }
    if (S.img.empty() || now - S.imgAt > 3000) return false;  // кадров нет (окно свёрнуто, игра не рисует)
    // кадр - окно целиком (у окна с рамкой - с заголовком): клиентская область внутри него по экранным координатам
    RECT wr = {}, er = {};
    GetWindowRect(gw, &wr);
    if (FAILED(DwmGetWindowAttribute(gw, DWMWA_EXTENDED_FRAME_BOUNDS, &er, sizeof(er)))) er = wr;
    POINT o = {0, 0};
    ClientToScreen(gw, &o);
    int ox = o.x - er.left, oy = o.y - er.top;
    if (S.imgW == cw && S.imgH == ch) ox = oy = 0;  // кадр и есть клиентская область (без рамки, на весь экран)
    if (ox < 0 || oy < 0 || ox + cw > S.imgW || oy + ch > S.imgH) {
        static ULONGLONG logAt = 0;
        if (now - logAt > 600000) { logAt = now; logLine(L"снимок игры: кадр WGC %dx%d не совпал с окном %dx%d (+%d,+%d)", S.imgW, S.imgH, cw, ch, ox, oy); }
        return false;
    }
    out.resize((size_t)cw * ch * 4);
    for (int y = 0; y < ch; ++y) memcpy(&out[(size_t)y * cw * 4], &S.img[((size_t)(oy + y) * S.imgW + ox) * 4], (size_t)cw * 4);
    if (!S.logged) { S.logged = true; logLine(L"снимок игры: Windows Graphics Capture работает (%dx%d, без рамки и курсора)", cw, ch); }
    return true;
}
