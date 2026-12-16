// ---------- окно YouTube (16.12): плеер в своём окне программы ----------
// Встроенный движок Edge (WebView2, есть в Windows 10/11). Загрузчик - OpenWebView2Loader (ISC, src/third_party/webview2),
// заголовок WebView2.h - Microsoft (BSD). Плеер - страница lockstep.cadentastudio.com/yt?v=<id> (встраивание с адресом сайта,
// иначе YouTube отвечает ошибкой 153). Своя верхняя панель: значок, название ролика, «в браузере», свернуть, развернуть, закрыть.
// Полный экран ролика - окно на весь монитор без панели. Нет WebView2 - false, ролик откроется окном Edge или в браузере.
#include "../third_party/webview2/WebView2.h"
__CRT_UUID_DECL(ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler, 0x4e8a3389, 0xc9d8, 0x4bd2, 0xb6, 0xb5, 0x12, 0x4f, 0xee, 0x6c, 0xc1, 0x4d)
__CRT_UUID_DECL(ICoreWebView2CreateCoreWebView2ControllerCompletedHandler, 0x6c4819f3, 0xc9b7, 0x4260, 0x81, 0x27, 0xc9, 0xf5, 0xbd, 0xe7, 0xf6, 0x8c)
__CRT_UUID_DECL(ICoreWebView2ContainsFullScreenElementChangedEventHandler, 0xe45d98b1, 0xafef, 0x45be, 0x8b, 0xaf, 0x6c, 0x77, 0x28, 0x86, 0x7f, 0x73)
__CRT_UUID_DECL(ICoreWebView2NewWindowRequestedEventHandler, 0xd4c185fe, 0xc81c, 0x4989, 0x97, 0xaf, 0x2d, 0x3f, 0xa7, 0xab, 0x56, 0x51)
__CRT_UUID_DECL(ICoreWebView2DocumentTitleChangedEventHandler, 0xf5f2b923, 0x953e, 0x4042, 0x9f, 0x95, 0xf3, 0xa1, 0x18, 0xe1, 0xaf, 0xd4)
STDAPI CreateCoreWebView2EnvironmentWithOptions(PCWSTR browserExecutableFolder, PCWSTR userDataFolder,
    ICoreWebView2EnvironmentOptions* environmentOptions, ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler* environmentCreatedHandler);
STDAPI GetAvailableCoreWebView2BrowserVersionString(PCWSTR browserExecutableFolder, LPWSTR* versionInfo);

static HWND g_ytWnd = nullptr;
static ICoreWebView2Controller* g_ytCtl = nullptr;
static ICoreWebView2* g_ytWv = nullptr;
static ICoreWebView2Environment* g_ytEnv = nullptr;
static std::wstring g_ytUrl, g_ytTitle, g_ytWatch;  // что открыто: страница плеера, название, адрес ролика на YouTube
static bool g_ytFull = false;
static RECT g_ytRestore;
static int g_ytHot = 0;                               // 1 в браузере, 2 свернуть, 3 развернуть, 4 закрыть
static const REAL YT_BAR = 40;
enum { YTB_BROWSER = 1, YTB_MIN, YTB_MAX, YTB_CLOSE };

static RectF ytBtn(int k, REAL W) { REAL bw = FS(46); return RectF(W - bw * (5 - k), 0, bw, FS(YT_BAR)); }
static void ytLayout() {
    if (!g_ytWnd || !g_ytCtl) return;
    RECT r; GetClientRect(g_ytWnd, &r);
    if (!g_ytFull) r.top += (LONG)FS(YT_BAR);
    g_ytCtl->put_Bounds(r);
}

// обработчики WebView2: один класс на всё, счётчик ссылок общий
template <class I> struct YtH : public I {
    LONG rc = 1;
    std::function<HRESULT(void*, void*)> fn;
    explicit YtH(std::function<HRESULT(void*, void*)> f) : fn(f) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** p) override {
        if (riid == __uuidof(IUnknown) || riid == __uuidof(I)) { *p = static_cast<I*>(this); AddRef(); return S_OK; }
        *p = nullptr; return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return InterlockedIncrement(&rc); }
    ULONG STDMETHODCALLTYPE Release() override { LONG n = InterlockedDecrement(&rc); if (!n) delete this; return n; }
};
struct YtEnvH : YtH<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler> {
    using YtH::YtH;
    HRESULT STDMETHODCALLTYPE Invoke(HRESULT r, ICoreWebView2Environment* e) override { return fn((void*)(INT_PTR)r, e); }
};
struct YtCtlH : YtH<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler> {
    using YtH::YtH;
    HRESULT STDMETHODCALLTYPE Invoke(HRESULT r, ICoreWebView2Controller* c) override { return fn((void*)(INT_PTR)r, c); }
};
struct YtTitleH : YtH<ICoreWebView2DocumentTitleChangedEventHandler> {
    using YtH::YtH;
    HRESULT STDMETHODCALLTYPE Invoke(ICoreWebView2* s, IUnknown* a) override { return fn(s, a); }
};
struct YtFullH : YtH<ICoreWebView2ContainsFullScreenElementChangedEventHandler> {
    using YtH::YtH;
    HRESULT STDMETHODCALLTYPE Invoke(ICoreWebView2* s, IUnknown* a) override { return fn(s, a); }
};
struct YtNewH : YtH<ICoreWebView2NewWindowRequestedEventHandler> {
    using YtH::YtH;
    HRESULT STDMETHODCALLTYPE Invoke(ICoreWebView2* s, ICoreWebView2NewWindowRequestedEventArgs* a) override { return fn(s, a); }
};

static void ytFullSet(bool on) {
    if (!g_ytWnd || on == g_ytFull) return;
    g_ytFull = on;
    if (on) {
        GetWindowRect(g_ytWnd, &g_ytRestore);
        MONITORINFO mi = {sizeof(mi)}; GetMonitorInfoW(MonitorFromWindow(g_ytWnd, MONITOR_DEFAULTTONEAREST), &mi);
        SetWindowPos(g_ytWnd, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right - mi.rcMonitor.left, mi.rcMonitor.bottom - mi.rcMonitor.top, SWP_FRAMECHANGED);
    } else {
        SetWindowPos(g_ytWnd, nullptr, g_ytRestore.left, g_ytRestore.top, g_ytRestore.right - g_ytRestore.left, g_ytRestore.bottom - g_ytRestore.top, SWP_NOZORDER | SWP_FRAMECHANGED);
    }
    ytLayout();
    InvalidateRect(g_ytWnd, nullptr, FALSE);
}

static void ytPaint(HDC hdc) {
    RECT rc; GetClientRect(g_ytWnd, &rc);
    REAL W = (REAL)rc.right, BH = FS(YT_BAR);
    if (g_ytFull) return;
    Bitmap buf((INT)W, (INT)BH, PixelFormat32bppPARGB);
    Graphics g(&buf);
    g.SetSmoothingMode(SmoothingModeAntiAlias); g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
    SolidBrush bb(Color(255, 13, 14, 18)); g.FillRectangle(&bb, RectF(0, 0, W, BH));
    SolidBrush ln(Color(255, 30, 32, 38)); g.FillRectangle(&ln, RectF(0, BH - 1, W, 1));
    {   // значок YouTube: красная плашка с белым треугольником
        RectF ic(FS(14), (BH - FS(16)) / 2, FS(23), FS(16));
        fillRound(g, Color(255, 255, 0, 51), ic, FS(4.5f));
        REAL cx = ic.X + ic.Width / 2 + FS(1), cy = ic.Y + ic.Height / 2;
        PointF tri[3] = {PointF(cx - FS(3.5f), cy - FS(4.5f)), PointF(cx - FS(3.5f), cy + FS(4.5f)), PointF(cx + FS(4.5f), cy)};
        SolidBrush wb(Color(255, 255, 255, 255)); g.FillPolygon(&wb, tri, 3);
    }
    Font ft(g_ffUI, FS(13), FontStyleRegular, UnitPixel);
    std::wstring cap = g_ytTitle.empty() || g_ytTitle == L"YouTube" ? std::wstring(L"YouTube") : g_ytTitle;
    drawTextIn(g, cap.c_str(), &ft, Color(255, 214, 217, 223), RectF(FS(46), 0, ytBtn(YTB_BROWSER, W).X - FS(56), BH), 0);
    for (int k = YTB_BROWSER; k <= YTB_CLOSE; ++k) {
        RectF b = ytBtn(k, W);
        bool hot = g_ytHot == k;
        if (hot) { SolidBrush hb(k == YTB_CLOSE ? Color(255, 196, 43, 28) : Color(26, 255, 255, 255)); g.FillRectangle(&hb, b); }
        Pen q(Color(255, 230, 232, 236), FS(1.1f)); q.SetStartCap(LineCapRound); q.SetEndCap(LineCapRound); q.SetLineJoin(LineJoinRound);
        REAL cx = b.X + b.Width / 2, cy = b.Y + b.Height / 2, a = FS(5);
        if (k == YTB_BROWSER) {  // квадрат со стрелкой наружу
            g.DrawLine(&q, cx - a, cy - a + FS(2), cx - a, cy + a); g.DrawLine(&q, cx - a, cy + a, cx + a - FS(2), cy + a);
            g.DrawLine(&q, cx + a - FS(2), cy + a, cx + a - FS(2), cy + FS(1)); g.DrawLine(&q, cx - a, cy - a + FS(2), cx - FS(1), cy - a + FS(2));
            g.DrawLine(&q, cx - FS(1), cy + FS(1), cx + a + FS(1), cy - a - FS(1));
            g.DrawLine(&q, cx + FS(1.5f), cy - a - FS(1), cx + a + FS(1), cy - a - FS(1)); g.DrawLine(&q, cx + a + FS(1), cy - a - FS(1), cx + a + FS(1), cy - FS(1.5f));
        } else if (k == YTB_MIN) g.DrawLine(&q, cx - a, cy, cx + a, cy);
        else if (k == YTB_MAX) {
            if (IsZoomed(g_ytWnd)) { g.DrawRectangle(&q, cx - a + FS(2), cy - a + FS(2) - FS(2), a * 2 - FS(2), a * 2 - FS(2)); g.DrawRectangle(&q, cx - a, cy - a + FS(2), a * 2 - FS(2), a * 2 - FS(2)); }
            else g.DrawRectangle(&q, cx - a, cy - a, a * 2, a * 2);
        } else { REAL c = FS(4.5f); g.DrawLine(&q, cx - c, cy - c, cx + c, cy + c); g.DrawLine(&q, cx - c, cy + c, cx + c, cy - c); }
    }
    Graphics out(hdc); out.DrawImage(&buf, 0, 0);
}

static void ytRelease() {
    if (g_ytCtl) { g_ytCtl->Close(); g_ytCtl->Release(); g_ytCtl = nullptr; }
    if (g_ytWv) { g_ytWv->Release(); g_ytWv = nullptr; }
}
static void ytExternal(const std::wstring& u);
static LRESULT CALLBACK ytProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_PAINT: { PAINTSTRUCT ps; HDC hdc = BeginPaint(w, &ps); ytPaint(hdc); EndPaint(w, &ps); return 0; }
    case WM_ERASEBKGND: { RECT r; GetClientRect(w, &r); FillRect((HDC)wp, &r, (HBRUSH)GetStockObject(BLACK_BRUSH)); return 1; }
    case WM_SIZE: ytLayout(); InvalidateRect(w, nullptr, FALSE); return 0;
    case WM_NCCALCSIZE: if (wp) return 0; break;  // без системной рамки: панель своя, края тянутся через WM_NCHITTEST
    case WM_NCHITTEST: {
        POINT p = {(short)LOWORD(lp), (short)HIWORD(lp)}; ScreenToClient(w, &p);
        RECT r; GetClientRect(w, &r);
        if (g_ytFull) return HTCLIENT;
        int e = (int)FS(6);
        if (!IsZoomed(w)) {
            bool L = p.x < e, R = p.x >= r.right - e, T = p.y < e, B = p.y >= r.bottom - e;
            if (T && L) return HTTOPLEFT; if (T && R) return HTTOPRIGHT; if (B && L) return HTBOTTOMLEFT; if (B && R) return HTBOTTOMRIGHT;
            if (L) return HTLEFT; if (R) return HTRIGHT; if (T) return HTTOP; if (B) return HTBOTTOM;
        }
        if (p.y < FS(YT_BAR)) { for (int k = YTB_BROWSER; k <= YTB_CLOSE; ++k) if (ytBtn(k, (REAL)r.right).Contains((REAL)p.x, (REAL)p.y)) return HTCLIENT; return HTCAPTION; }
        return HTCLIENT;
    }
    case WM_GETMINMAXINFO: { MINMAXINFO* m = (MINMAXINFO*)lp; m->ptMinTrackSize.x = (LONG)FS(480); m->ptMinTrackSize.y = (LONG)(FS(270) + FS(YT_BAR)); return 0; }
    case WM_MOUSEMOVE: {
        RECT r; GetClientRect(w, &r);
        int h = 0;
        for (int k = YTB_BROWSER; k <= YTB_CLOSE; ++k) if (ytBtn(k, (REAL)r.right).Contains((REAL)(short)LOWORD(lp), (REAL)(short)HIWORD(lp))) h = k;
        if (h != g_ytHot) { g_ytHot = h; RECT br = {0, 0, r.right, (LONG)FS(YT_BAR)}; InvalidateRect(w, &br, FALSE); }
        TRACKMOUSEEVENT t = {sizeof(t), TME_LEAVE, w, 0}; TrackMouseEvent(&t);
        return 0;
    }
    case WM_MOUSELEAVE: if (g_ytHot) { g_ytHot = 0; InvalidateRect(w, nullptr, FALSE); } return 0;
    case WM_SETCURSOR: if (LOWORD(lp) == HTCLIENT) { SetCursor(LoadCursorW(nullptr, g_ytHot ? IDC_HAND : IDC_ARROW)); return TRUE; } break;
    case WM_LBUTTONUP: {
        switch (g_ytHot) {
        case YTB_BROWSER: ytExternal(g_ytWatch); return 0;
        case YTB_MIN: ShowWindow(w, SW_MINIMIZE); return 0;
        case YTB_MAX: ShowWindow(w, IsZoomed(w) ? SW_RESTORE : SW_MAXIMIZE); return 0;
        case YTB_CLOSE: DestroyWindow(w); return 0;
        }
        return 0;
    }
    case WM_NCLBUTTONDBLCLK: if (wp == HTCAPTION) { ShowWindow(w, IsZoomed(w) ? SW_RESTORE : SW_MAXIMIZE); return 0; } break;
    case WM_KEYDOWN: if (wp == VK_ESCAPE) { if (g_ytFull) ytFullSet(false); else DestroyWindow(w); return 0; } break;
    case WM_MOVE: case WM_MOVING: if (g_ytCtl) g_ytCtl->NotifyParentWindowPositionChanged(); break;
    case WM_ACTIVATE: if (LOWORD(wp) != WA_INACTIVE && g_ytCtl) g_ytCtl->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC); break;
    case WM_DESTROY:
        if (g_ytWnd == w) {
            ytRelease();
            RECT r; if (!g_ytFull && !IsZoomed(w) && GetWindowRect(w, &r)) {  // размер окна - на следующий раз
                wchar_t b[64]; swprintf(b, 64, L"%d,%d", r.right - r.left, r.bottom - r.top);
                WritePrivateProfileStringW(L"windows", L"yt", b, g_cfgPath);
            }
            g_ytWnd = nullptr; g_ytFull = false; g_ytTitle.clear();
        }
        return 0;
    }
    return DefWindowProcW(w, msg, wp, lp);
}
static void ytExternal(const std::wstring& u) {
    if (u.compare(0, 8, L"https://") == 0 || u.compare(0, 7, L"http://") == 0) ShellExecuteW(nullptr, L"open", u.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

static void ytAttach(ICoreWebView2Controller* c) {
    if (!g_ytWnd || !c) return;
    g_ytCtl = c; c->AddRef();
    c->get_CoreWebView2(&g_ytWv);
    if (!g_ytWv) return;
    ICoreWebView2Settings* st = nullptr;
    if (SUCCEEDED(g_ytWv->get_Settings(&st)) && st) {
        st->put_AreDevToolsEnabled(FALSE); st->put_IsStatusBarEnabled(FALSE); st->put_AreDefaultContextMenusEnabled(FALSE);
        st->Release();
    }
    EventRegistrationToken tk;
    YtTitleH* th = new YtTitleH([](void*, void*) -> HRESULT {
        LPWSTR t = nullptr;
        if (g_ytWv && SUCCEEDED(g_ytWv->get_DocumentTitle(&t)) && t) { g_ytTitle = t; CoTaskMemFree(t); }
        if (g_ytWnd) { SetWindowTextW(g_ytWnd, g_ytTitle.c_str()); InvalidateRect(g_ytWnd, nullptr, FALSE); }
        return S_OK;
    });
    g_ytWv->add_DocumentTitleChanged(th, &tk); th->Release();
    YtFullH* fh = new YtFullH([](void*, void*) -> HRESULT {
        BOOL f = FALSE; if (g_ytWv) g_ytWv->get_ContainsFullScreenElement(&f);
        ytFullSet(f != FALSE);
        return S_OK;
    });
    g_ytWv->add_ContainsFullScreenElementChanged(fh, &tk); fh->Release();
    YtNewH* nh = new YtNewH([](void*, void* a) -> HRESULT {  // «Смотреть на YouTube» и прочие новые окна - в браузер
        auto* e = (ICoreWebView2NewWindowRequestedEventArgs*)a;
        LPWSTR u = nullptr;
        if (e && SUCCEEDED(e->get_Uri(&u)) && u) { ytExternal(u); CoTaskMemFree(u); }
        if (e) e->put_Handled(TRUE);
        return S_OK;
    });
    g_ytWv->add_NewWindowRequested(nh, &tk); nh->Release();
    ytLayout();
    c->put_IsVisible(TRUE);
    g_ytWv->Navigate(g_ytUrl.c_str());
}
static bool ytEdgeApp(const std::wstring& url);
// не удалось создать плеер в окне (нет WebView2 и т. п.): окно закрывается, ролик - окном Edge или в браузере
static void ytFail() {
    std::wstring u = g_ytUrl, wch = g_ytWatch;
    if (g_ytWnd) DestroyWindow(g_ytWnd);
    if (!ytEdgeApp(u)) ytExternal(wch);
}

static bool ytWinOpen(const std::wstring& id, const std::wstring& tm) {
    g_ytUrl = L"https://lockstep.cadentastudio.com/yt?v=" + id + (tm.empty() ? L"" : L"&t=" + tm);
    g_ytWatch = L"https://www.youtube.com/watch?v=" + id + (tm.empty() ? L"" : L"&t=" + tm);
    if (g_ytWnd) {  // уже открыто - новый ролик в том же окне
        if (g_ytWv) g_ytWv->Navigate(g_ytUrl.c_str());
        if (IsIconic(g_ytWnd)) ShowWindow(g_ytWnd, SW_RESTORE);
        bringFront(g_ytWnd);
        return true;
    }
#ifndef SITE_SHOTS
    {   // есть ли WebView2 вообще: без него сразу запасной путь
        LPWSTR v = nullptr;
        if (FAILED(GetAvailableCoreWebView2BrowserVersionString(nullptr, &v)) || !v) return false;
        CoTaskMemFree(v);
    }
#endif
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    static bool reg = false;
    if (!reg) {
        WNDCLASSEXW wc = {}; wc.cbSize = sizeof(wc); wc.lpfnWndProc = ytProc; wc.hInstance = g_inst; wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hIcon = g_iconBig; wc.hIconSm = g_iconSmall; wc.lpszClassName = L"LockstepYT";
        RegisterClassExW(&wc); reg = true;
    }
    POINT cp; GetCursorPos(&cp);
    MONITORINFO mi = {sizeof(mi)}; GetMonitorInfoW(MonitorFromPoint(cp, MONITOR_DEFAULTTONEAREST), &mi);
    int mw = mi.rcWork.right - mi.rcWork.left, mh = mi.rcWork.bottom - mi.rcWork.top;
    int w = min((int)FS(1100), mw * 3 / 4), h = (int)(w * 9 / 16 + FS(YT_BAR));
    {   // прошлый размер
        wchar_t b[64] = {}; GetPrivateProfileStringW(L"windows", L"yt", L"", b, 64, g_cfgPath);
        int sw = 0, sh = 0; if (swscanf(b, L"%d,%d", &sw, &sh) == 2 && sw >= FS(480) && sh >= FS(300) && sw <= mw && sh <= mh) { w = sw; h = sh; }
    }
    int x = mi.rcWork.left + (mw - w) / 2, y = mi.rcWork.top + (mh - h) / 2;
    g_ytTitle.clear();
    g_ytWnd = CreateWindowExW(WS_EX_APPWINDOW, L"LockstepYT", L"YouTube", WS_POPUP | WS_THICKFRAME | WS_MINIMIZEBOX | WS_MAXIMIZEBOX | WS_SYSMENU | WS_CLIPCHILDREN,
                              x, y, w, h, nullptr, nullptr, g_inst, nullptr);
    if (!g_ytWnd) return false;
    dlgFrame(g_ytWnd, pal());
    ShowWindow(g_ytWnd, SW_SHOW);
    bringFront(g_ytWnd);
#ifdef SITE_SHOTS
    return true;  // снимки: только окно с панелью (WebView2 под wine нет)
#endif
    wchar_t dir[MAX_PATH] = {}; GetEnvironmentVariableW(L"LOCALAPPDATA", dir, MAX_PATH);
    std::wstring ud = std::wstring(dir) + L"\\Lockstep\\WebView2";
    YtEnvH* eh = new YtEnvH([](void* r, void* e) -> HRESULT {
        auto* env = (ICoreWebView2Environment*)e;
        if (FAILED((HRESULT)(INT_PTR)r) || !env || !g_ytWnd) { ytFail(); return S_OK; }
        if (!g_ytEnv) { g_ytEnv = env; env->AddRef(); }  // одно на программу: следующее окно открывается быстрее
        YtCtlH* ch = new YtCtlH([](void* r2, void* c) -> HRESULT {
            if (FAILED((HRESULT)(INT_PTR)r2) || !c) { ytFail(); return S_OK; }
            if (!g_ytWnd) { ((ICoreWebView2Controller*)c)->Close(); return S_OK; }
            ytAttach((ICoreWebView2Controller*)c);
            return S_OK;
        });
        HRESULT hr = env->CreateCoreWebView2Controller(g_ytWnd, ch);
        ch->Release();
        if (FAILED(hr)) ytFail();
        return S_OK;
    });
    HRESULT hr;
    if (g_ytEnv) { hr = eh->Invoke(S_OK, g_ytEnv); }
    else hr = CreateCoreWebView2EnvironmentWithOptions(nullptr, ud.c_str(), nullptr, eh);
    eh->Release();
    if (FAILED(hr)) { DestroyWindow(g_ytWnd); return false; }
    return true;
}
