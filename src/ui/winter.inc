// ---------- новогодняя тема (12.12): снег по фону, сугробы на панелях, сосульки сверху, снег осыпается с сугробов ----------
// Работает в окне настроек и окне «Друзья», только в теме со snow. Окно перед рисованием зовёт wxBegin, после - wxEnd;
// фон (drawAuroraBg) сам дорисовывает падающий снег, панели зовут wxDrift. Анимация - таймер WX_TIMER (40 мс).
static const UINT_PTR WX_TIMER = 31;
struct WxFlake { float x, y, r, v, ph, a; };
struct WxBit { float x, y, vx, vy, g, r, rot, vr, a; int delay; int kind = 0; float split = 0; };  // kind: 0 ком, 1 снежная пыль, 2 облачко
struct WxDrift { RectF r; unsigned seed; };
struct WxStock { RectF r; float v; ULONGLONG at; };  // сколько снега осталось на кнопке (0..1), копится заново ~10 с
struct WxState { HWND layer = nullptr; HDC ldc = nullptr; HBITMAP lbmp = nullptr; void* lbits = nullptr; int lw = 0, lh = 0; std::vector<WxFlake> fl; std::vector<WxBit> bits; std::vector<WxDrift> drifts; std::vector<RectF> btns; std::vector<WxStock> stock; std::map<unsigned, ULONGLONG> next; int w = 0, h = 0; bool timer = false; };
static std::map<HWND, WxState> g_wx;
static HWND g_wxCur = nullptr;
static float g_wxS = 1;
static int g_wxCardN = 0;
static bool winterOn() { return cfg.winter != 0; }  // переключатель «Новогоднее оформление» во «Внешнем виде», на любой теме
static float wxRnd(unsigned& s) { s = s * 1664525u + 1013904223u; return (s >> 8) / 16777216.0f; }
static void wxBegin(HWND w, float s) {
    for (auto it = g_wx.begin(); it != g_wx.end();) {  // закрытые окна: освободить DC и картинку слоя (окно настроек открывают много раз)
        if (it->first != w && !IsWindow(it->first)) {
            if (it->second.lbmp) DeleteObject(it->second.lbmp);
            if (it->second.ldc) DeleteDC(it->second.ldc);
            it = g_wx.erase(it);
        } else ++it;
    }
    WxState& st = g_wx[w];
    if (!winterOn()) {
        if (st.timer) { KillTimer(w, WX_TIMER); st.timer = false; st.bits.clear(); }
        if (st.layer && IsWindow(st.layer)) ShowWindow(st.layer, SW_HIDE);
        g_wxCur = nullptr;
        return;
    }
    if (!st.timer) { SetTimer(w, WX_TIMER, 40, nullptr); st.timer = true; }
    g_wxCur = w; g_wxS = s; g_wxCardN = 0;
    st.drifts.clear();
    st.btns.clear();
}
static void wxBtn(const RectF& r) { if (g_wxCur && r.Width > 4 && r.Height > 4) g_wx[g_wxCur].btns.push_back(r); }  // место, которое можно нажать
// нажали кнопку: с её нижнего края срывается снег - несколько комьев (крупные иногда разбиваются в полёте), снежная пыль и облачко.
// r - место нажатия (окно друзей), иначе ищется среди мест, отмеченных при рисовании (wxBtn)
static void wxBurstAt(HWND w, POINT pt, const RectF* r) {
    if (!winterOn()) return;
    auto it = g_wx.find(w);
    if (it == g_wx.end()) return;
    WxState& st = it->second;
    RectF br;
    if (r) br = *r;
    else {
        const RectF* best = nullptr;
        for (auto& b : st.btns) if (b.Contains((REAL)pt.x, (REAL)pt.y) && (!best || b.Width * b.Height < best->Width * best->Height)) best = &b;
        if (!best) return;
        br = *best;
    }
    const float s = g_wxS > 0 ? g_wxS : 1;
    static unsigned rs = 9001u;
    rs ^= (unsigned)GetTickCount64();
    // запас снега на кнопке: частые нажатия стряхивают всё меньше (как в жизни), за ~10 с снег копится снова
    ULONGLONG now = GetTickCount64();
    WxStock* sk = nullptr;
    for (auto& k : st.stock) if (fabsf(k.r.X - br.X) < 1 && fabsf(k.r.Y - br.Y) < 1 && fabsf(k.r.Width - br.Width) < 1) sk = &k;
    if (!sk) { if (st.stock.size() > 64) st.stock.erase(st.stock.begin()); st.stock.push_back({br, 1.0f, now}); sk = &st.stock.back(); }
    sk->v = min(1.0f, sk->v + (now - sk->at) / 10000.0f); sk->at = now;
    float amt = sk->v;
    sk->v = max(0.0f, sk->v - 0.35f);
    // общий потолок частиц в окне: при частых нажатиях новые бросаем меньше
    const size_t CAP = 160;
    float room = st.bits.size() >= CAP ? 0.0f : 1.0f - (float)st.bits.size() / CAP;
    amt *= room;
    if (amt < 0.06f) return;
    float bottom = br.GetBottom(), cx = (REAL)pt.x;
    auto clampX = [&](float x, float m) { return max(br.X + m, min(br.GetRight() - m, x)); };
    int nC = (int)((1 + wxRnd(rs) * 5) * amt + 0.5f), nD = (int)((6 + wxRnd(rs) * 12) * amt + 0.5f);
    for (int i = 0; i < nC; ++i) {
        bool big = wxRnd(rs) < 0.3f;
        WxBit b{clampX(cx + (wxRnd(rs) - 0.5f) * br.Width * 0.8f, 4 * s), bottom - 1 * s + wxRnd(rs) * 2 * s, (wxRnd(rs) - 0.5f) * 0.6f * s, wxRnd(rs) * 0.4f * s,
                (0.07f + wxRnd(rs) * 0.05f) * s, (big ? 2.6f + wxRnd(rs) * 1.6f : 1.1f + wxRnd(rs) * 1.4f) * s, wxRnd(rs) * 6, (wxRnd(rs) - 0.5f) * 0.15f, 1, (int)(wxRnd(rs) * 4)};
        if (big && wxRnd(rs) < 0.6f) b.split = bottom + (40 + wxRnd(rs) * 90) * s;
        st.bits.push_back(b);
    }
    for (int i = 0; i < nD; ++i) {
        WxBit b{clampX(cx + (wxRnd(rs) - 0.5f) * br.Width, 0), bottom - 2 * s + wxRnd(rs) * 3 * s, (wxRnd(rs) - 0.5f) * 1.1f * s, -wxRnd(rs) * 0.5f * s,
                (0.012f + wxRnd(rs) * 0.02f) * s, (0.45f + wxRnd(rs) * 0.8f) * s, wxRnd(rs) * 6, 0, 0.9f, (int)(wxRnd(rs) * 5)};
        b.kind = 1;
        st.bits.push_back(b);
    }
    if (amt > 0.3f) {  // облачко - только когда снега на кнопке достаточно
        WxBit b{cx + (wxRnd(rs) - 0.5f) * br.Width * 0.3f, bottom + 3 * s, 0, 0.25f * s, 0, 4 * s, 0, (0.9f + wxRnd(rs) * 0.5f) * s, amt, 0};
        b.kind = 2;
        st.bits.push_back(b);
    }
    if (!st.timer) { SetTimer(w, WX_TIMER, 40, nullptr); st.timer = true; }
}
static void wxBg(Graphics& g, int w, int h) {  // падающий снег по фону (под стеклом панелей)
    if (!g_wxCur) return;
    WxState& st = g_wx[g_wxCur];
    if (st.w != w || st.h != h || st.fl.empty()) {
        st.w = w; st.h = h; st.fl.clear();
        unsigned s = 12345u;
        int n = max(20, w * h / 7000);
        for (int i = 0; i < n; ++i)
            st.fl.push_back({wxRnd(s) * w, wxRnd(s) * h, (0.6f + wxRnd(s) * 1.6f) * g_wxS, (0.25f + wxRnd(s) * 0.55f) * g_wxS, wxRnd(s) * 6.28f, 0.25f + wxRnd(s) * 0.45f});
    }
    (void)g;  // сам снег рисует слой поверх окна (wxLayer): окно не перерисовывается 25 раз в секунду
}
static void wxDrift(Graphics& g, const RectF& r, unsigned seed) {  // сугроб по верхнему краю панели: неровный, с тенью
    if (!g_wxCur || r.Width < 20) return;
    g_wx[g_wxCur].drifts.push_back({r, seed});
    const float s = g_wxS;
    unsigned rs = seed * 2654435761u + 7;
    struct M { float x, a, w; } ms[4];
    int nm = 2 + (int)(wxRnd(rs) * 3);
    for (int i = 0; i < nm; ++i) ms[i] = {r.X + r.Width * (0.08f + wxRnd(rs) * 0.84f), (2.5f + wxRnd(rs) * 7.5f) * s, r.Width * (0.04f + wxRnd(rs) * 0.14f)};
    int N = max(8, (int)(r.Width / (3 * s)));
    std::vector<PointF> pts;
    pts.push_back(PointF(r.X, r.Y));
    for (int i = 0; i <= N; ++i) {
        float x = r.X + r.Width * i / N;
        float v = (1.3f + sinf(x * 0.09f / s + seed) * 0.35f) * s;
        for (int k = 0; k < nm; ++k) v += ms[k].a * expf(-(x - ms[k].x) * (x - ms[k].x) / (2 * ms[k].w * ms[k].w));
        float edge = min(x - r.X, r.GetRight() - x);
        v *= min(1.0f, 0.3f + edge / (10 * s));
        pts.push_back(PointF(x, r.Y - v));
    }
    std::vector<PointF> top(pts.begin() + 1, pts.end());
    // низ: по краю панели, местами снег чуть свисает
    float dx = r.X + r.Width * (0.15f + wxRnd(rs) * 0.7f), da = (1.5f + wxRnd(rs) * 2.0f) * s, dw = (6 + wxRnd(rs) * 8) * s;
    for (int i = N; i >= 0; --i) { float x = r.X + r.Width * i / N; pts.push_back(PointF(x, r.Y + 0.5f * s + da * expf(-(x - dx) * (x - dx) / (2 * dw * dw)))); }
    GraphicsPath p;
    p.AddCurve(top.data(), (int)top.size(), 0.4f);
    std::vector<PointF> bot(pts.begin() + top.size() + 1, pts.end());
    p.AddLines(bot.data(), (int)bot.size());
    p.CloseFigure();
    {   // тень на панели под сугробом
        Matrix m; m.Translate(0, 1.6f * s);
        GraphicsPath sh; sh.AddPath(&p, FALSE); sh.Transform(&m);
        SolidBrush sb(Color(85, 0, 0, 0));
        g.FillPath(&sb, &sh);
    }
    LinearGradientBrush fill(PointF(0, r.Y - 12 * s), PointF(0, r.Y + 3 * s), Color(255, 255, 255, 255), Color(255, 188, 208, 230));
    g.FillPath(&fill, &p);
    Pen hl(Color(230, 255, 255, 255), 0.8f * s);
    g.DrawCurve(&hl, top.data(), (int)top.size(), 0.4f);
    for (int i = 0; i < 3; ++i) {  // редкие блёстки
        int k = (int)(wxRnd(rs) * top.size());
        SolidBrush sp(Color(240, 255, 255, 255));
        g.FillEllipse(&sp, top[k].X - 0.6f * s, top[k].Y + 0.6f * s, 1.2f * s, 1.2f * s);
    }
}
static void wxEnd(Graphics& g, int w, int h) {  // сосульки по верху окна и осыпающийся снег поверх всего
    if (!g_wxCur) return;
    WxState& st = g_wx[g_wxCur];
    const float s = g_wxS;
    {
        SolidBrush rim(Color(225, 244, 249, 255));
        g.FillRectangle(&rim, 0.0f, 0.0f, (REAL)w, 1.6f * s);
        unsigned rs = 99u;
        for (float x = 6 * s; x < w - 6 * s; x += (6 + wxRnd(rs) * 9) * s) {
            float hw = (0.8f + wxRnd(rs) * 1.4f) * s, len = (wxRnd(rs) < 0.18f ? 9 + wxRnd(rs) * 8 : 2.5f + wxRnd(rs) * 5) * s;
            PointF tri[3] = {PointF(x - hw, 1.0f), PointF(x + hw, 1.0f), PointF(x, len)};
            LinearGradientBrush ib(PointF(0, 0), PointF(0, len + 1), Color(240, 244, 249, 255), Color(30, 169, 214, 255));
            g.FillPolygon(&ib, tri, 3);
        }
    }
    g_wxCur = nullptr;
}
// ---- слой снега (12.12): прозрачное окно поверх окна настроек/друзей, мышь проходит насквозь.
// Падающий снег и комья с кнопок рисуются только в нём (UpdateLayeredWindow), само окно со стеклом и сияниями
// на каждом кадре снега больше не перерисовывается - от этого лагали меню и наведение.
static LRESULT CALLBACK wxLayerProc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    if (m == WM_NCHITTEST) return HTTRANSPARENT;
    if (m == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    return DefWindowProcW(w, m, wp, lp);
}
static void wxBits(Graphics& g, WxState& st) {
    const float s = g_wxS;
    for (auto& b : st.bits) {
        if (b.delay > 0) continue;
        if (b.kind == 2) {  // облачко: три прозрачных круга вместо градиентной кисти (дёшево)
            for (int q = 0; q < 3; ++q) {
                REAL rr = b.r * (1.0f - q * 0.3f);
                SolidBrush pb(Color((BYTE)(22 * b.a), 235, 242, 255));
                g.FillEllipse(&pb, b.x - rr, b.y - rr, rr * 2, rr * 2);
            }
            continue;
        }
        // ком и пыль: эллипс без поворота (дёшево); у крупных комьев - тень и затенённый низ
        if (b.kind == 0 && b.r > 1.8f * s) {
            SolidBrush sh(Color((BYTE)(b.a * 70), 120, 150, 190));
            g.FillEllipse(&sh, b.x - b.r - 0.4f * s, b.y - b.r * 0.75f + 0.6f * s, b.r * 2 + 0.8f * s, b.r * 1.5f);
        }
        SolidBrush br(Color((BYTE)(b.a * (b.kind == 1 ? 230 : 245)), 246, 249, 255));
        g.FillEllipse(&br, b.x - b.r, b.y - b.r * 0.75f, b.r * 2, b.r * 1.5f);
        if (b.kind == 0 && b.r > 2.2f * s) {
            SolidBrush lo(Color((BYTE)(b.a * 120), 201, 216, 236));
            g.FillEllipse(&lo, b.x - b.r * 0.35f, b.y - b.r * 0.1f, b.r * 1.2f, b.r * 0.8f);
        }
    }
}
static void wxLayerHide(WxState& st) { if (st.layer && IsWindow(st.layer) && IsWindowVisible(st.layer)) ShowWindow(st.layer, SW_HIDE); }
static void wxLayerDraw(HWND w, WxState& st) {
    RECT rc; if (!GetClientRect(w, &rc) || rc.right < 8 || rc.bottom < 8) return;
    int cw = rc.right, ch = rc.bottom;
    if (!st.layer || !IsWindow(st.layer)) {
        static bool reg = false;
        if (!reg) { WNDCLASSW wc = {}; wc.lpfnWndProc = wxLayerProc; wc.hInstance = GetModuleHandleW(nullptr); wc.lpszClassName = L"LockstepSnow"; RegisterClassW(&wc); reg = true; }
        st.layer = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, L"LockstepSnow", L"", WS_POPUP, 0, 0, cw, ch, w, nullptr, GetModuleHandleW(nullptr), nullptr);
        if (st.lbmp) { DeleteObject(st.lbmp); st.lbmp = nullptr; }
        if (!st.layer) return;
    }
    if (!st.ldc) st.ldc = CreateCompatibleDC(nullptr);
    if (!st.lbmp || st.lw != cw || st.lh != ch) {
        if (st.lbmp) DeleteObject(st.lbmp);
        BITMAPINFO bi = {}; bi.bmiHeader.biSize = sizeof(bi.bmiHeader); bi.bmiHeader.biWidth = cw; bi.bmiHeader.biHeight = -ch;
        bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; bi.bmiHeader.biCompression = BI_RGB;
        st.lbmp = CreateDIBSection(nullptr, &bi, DIB_RGB_COLORS, &st.lbits, nullptr, 0);
        if (!st.lbmp) return;
        SelectObject(st.ldc, st.lbmp);
        st.lw = cw; st.lh = ch;
    }
    if (st.w != cw || st.h != ch || st.fl.empty()) {  // падающий снег по всему окну
        st.w = cw; st.h = ch; st.fl.clear();
        unsigned r = 12345u;
        int n = max(20, cw * ch / 7000);
        for (int i = 0; i < n; ++i)
            st.fl.push_back({wxRnd(r) * cw, wxRnd(r) * ch, (0.6f + wxRnd(r) * 1.6f) * g_wxS, (0.25f + wxRnd(r) * 0.55f) * g_wxS, wxRnd(r) * 6.28f, 0.25f + wxRnd(r) * 0.45f});
    }
    memset(st.lbits, 0, (size_t)cw * ch * 4);
    {
        Bitmap bm(cw, ch, cw * 4, PixelFormat32bppPARGB, (BYTE*)st.lbits);
        Graphics g(&bm);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetPixelOffsetMode(PixelOffsetModeHalf);
        for (auto& f : st.fl) {
            SolidBrush b(Color((BYTE)(f.a * 255), 255, 255, 255));
            g.FillEllipse(&b, f.x - f.r, f.y - f.r, f.r * 2, f.r * 2);
        }
        wxBits(g, st);
    }
    POINT pt = {0, 0}; ClientToScreen(w, &pt);
    POINT src = {0, 0};
    SIZE sz = {cw, ch};
    BLENDFUNCTION bf = {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    UpdateLayeredWindow(st.layer, nullptr, &pt, &sz, st.ldc, &src, 0, &bf, ULW_ALPHA);
    if (!IsWindowVisible(st.layer)) SetWindowPos(st.layer, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_SHOWWINDOW);
}
// окно двигают - слой сразу следом (не ждать кадра снега)
static void wxFollow(HWND w) {
    auto it = g_wx.find(w);
    if (it == g_wx.end() || !it->second.layer || !IsWindow(it->second.layer) || !IsWindowVisible(it->second.layer)) return;
    POINT pt = {0, 0}; ClientToScreen(w, &pt);
    SetWindowPos(it->second.layer, nullptr, pt.x, pt.y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}
static void wxTick(HWND w) {  // шаг анимации: снег падает, с сугробов срываются комочки
    auto it = g_wx.find(w);
    if (it == g_wx.end()) return;
    WxState& st = it->second;
    if (!IsWindowVisible(w) || IsIconic(w)) { wxLayerHide(st); return; }
    {   // окно появляется или гаснет (анимация окна) - снег-слой прячем, иначе он висит над прозрачным окном
        BYTE al = 255; DWORD fl = 0;
        if ((GetWindowLongPtrW(w, GWL_EXSTYLE) & WS_EX_LAYERED) && GetLayeredWindowAttributes(w, nullptr, &al, &fl) && (fl & LWA_ALPHA) && al < 250) { wxLayerHide(st); return; }
    }
    if (!winterOn()) { KillTimer(w, WX_TIMER); st.timer = false; st.bits.clear(); wxLayerHide(st); InvalidateRect(w, nullptr, FALSE); return; }
    float s = g_wxS > 0 ? g_wxS : 1;
    static unsigned rs = 4242u;
    ULONGLONG now = GetTickCount64();
    for (auto& f : st.fl) {
        f.y += f.v * 1.3f; f.ph += 0.02f; f.x += sinf(f.ph) * 0.3f * s;
        if (f.y > st.h + 4) { f.y = -4; f.x = wxRnd(rs) * st.w; }
    }
    for (auto& d : st.drifts) {
        ULONGLONG& nx = st.next[d.seed];
        if (!nx) nx = now + 800 + (ULONGLONG)(wxRnd(rs) * 4000);
        if (now < nx) continue;
        nx = now + 2000 + (ULONGLONG)(wxRnd(rs) * 6000);
        float x = d.r.X + 10 * s + wxRnd(rs) * max(1.0f, d.r.Width - 20 * s), y = d.r.Y - 2 * s;
        int n = 3 + (int)(wxRnd(rs) * 5);
        bool big = wxRnd(rs) < 0.35f;
        for (int i = 0; i < n; ++i)
            st.bits.push_back({x + (wxRnd(rs) - 0.5f) * (big ? 12 : 6) * s, y + (wxRnd(rs) - 0.5f) * 2 * s, (wxRnd(rs) - 0.5f) * 0.6f * s, 0, (0.08f + wxRnd(rs) * 0.06f) * s,
                               (big ? 1.5f : 1.0f) * (1 + wxRnd(rs) * 1.8f) * s, wxRnd(rs) * 6, (wxRnd(rs) - 0.5f) * 0.12f, 1, i * (1 + (int)(wxRnd(rs) * 4))});
    }
    std::vector<WxBit> born;
    for (auto& b : st.bits) {
        if (b.delay > 0) { --b.delay; continue; }
        if (b.kind == 2) { b.r += b.vr; b.a *= 0.9f; b.y += b.vy; continue; }
        if (b.kind == 1) {  // пыль: лёгкая, медленно оседает, её покачивает, тает
            b.vy = min(b.vy + b.g, 1.0f * s); b.vx = b.vx * 0.96f + sinf(b.y * 0.08f / s + b.rot) * 0.04f * s;
            b.x += b.vx; b.y += b.vy; b.a *= 0.975f;
            continue;
        }
        b.vy = min(b.vy + b.g, 4.2f * s); b.vx = b.vx * 0.995f + sinf(b.y * 0.05f / s + b.rot) * 0.025f * s;
        b.x += b.vx; b.y += b.vy; b.rot += b.vr;
        if (b.split > 0 && b.y > b.split) {  // крупный ком разбился в полёте
            b.split = 0; b.a = 0;
            int n = 3 + (int)(wxRnd(rs) * 3);
            for (int i = 0; i < n; ++i)
                born.push_back({b.x, b.y, b.vx + (wxRnd(rs) - 0.5f) * 1.2f * s, b.vy * 0.6f, (0.08f + wxRnd(rs) * 0.05f) * s, b.r * (0.35f + wxRnd(rs) * 0.3f), wxRnd(rs) * 6, (wxRnd(rs) - 0.5f) * 0.2f, 1, 0});
        }
        if (b.y > st.h * 0.72f) b.a *= 0.93f;
    }
    st.bits.insert(st.bits.end(), born.begin(), born.end());
    if (st.bits.size() > 220) st.bits.erase(st.bits.begin(), st.bits.begin() + (st.bits.size() - 220));  // жёсткий потолок: старые уходят
    st.bits.erase(std::remove_if(st.bits.begin(), st.bits.end(), [&](const WxBit& b) { return b.a < 0.03f || b.y > st.h + 8; }), st.bits.end());
    wxLayerDraw(w, st);
}

// ---- снег на оверлеях (таймер, отсчёт, друзья), если включено новогоднее оформление (12.12).
// Снежинки без состояния: место считается от времени, поэтому неважно, как часто рисуется оверлей.
// Падают внутри карточки (clip), под текстом. k - масштаб, seed - чтобы у разных оверлеев снег был разный.
static bool winterOvOn() { return cfg.winterOv != 0; }  // «Новогоднее оформление оверлеев»
static void ovSnow(Graphics& g, GraphicsPath* clip, REAL w, REAL h, REAL k, unsigned seed) {
    if (!winterOvOn() || w < 10 || h < 10) return;
    Region old; g.GetClip(&old);
    if (clip) g.SetClip(clip, CombineModeIntersect);
    double t = GetTickCount64() / 1000.0;
    unsigned rs = seed * 2654435761u + 1;
    int n = max(10, min(70, (int)(w * h / (1700 * k * k))));
    for (int i = 0; i < n; ++i) {
        float x0 = wxRnd(rs), y0 = wxRnd(rs), v = (10 + wxRnd(rs) * 18) * k, r = (0.9f + wxRnd(rs) * 1.5f) * k, ph = wxRnd(rs) * 6.28f, a = 0.55f + wxRnd(rs) * 0.4f;
        float span = h + 8 * k;
        float y = (float)fmod(y0 * span + v * t, (double)span) - 4 * k;
        float x = x0 * w + sinf((float)t * (0.5f + 0.3f * x0) + ph) * 3 * k;
        SolidBrush b(Color((BYTE)(a * 255), 255, 255, 255));
        g.FillEllipse(&b, x - r, y - r, r * 2, r * 2);
    }
    g.SetClip(&old);
}
// льдинки по верхнему краю карточки оверлея (между скруглениями): иней тонкой полосой и несколько сосулек разной длины.
// Места - от seed, поэтому не прыгают между кадрами.
static void ovIce(Graphics& g, REAL w, REAL rad, REAL k, unsigned seed) {
    if (!winterOvOn() || w < rad * 2 + 20 * k) return;
    REAL x0 = rad * 0.8f, x1 = w - rad * 0.8f;
    {   // иней у края
        LinearGradientBrush fr(PointF(0, 0.5f), PointF(0, 3.5f * k), Color(150, 235, 245, 255), Color(0, 235, 245, 255));
        g.FillRectangle(&fr, x0, 0.5f, x1 - x0, 3 * k);
    }
    unsigned rs = seed * 2246822519u + 3;
    for (REAL x = x0 + 4 * k; x < x1 - 4 * k; x += (9 + wxRnd(rs) * 16) * k) {
        if (wxRnd(rs) < 0.25f) continue;  // промежутки
        REAL hw = (0.9f + wxRnd(rs) * 1.3f) * k, len = (wxRnd(rs) < 0.2f ? 7 + wxRnd(rs) * 5 : 2.5f + wxRnd(rs) * 4) * k;
        PointF tri[3] = {PointF(x - hw, 0.6f), PointF(x + hw, 0.6f), PointF(x + (wxRnd(rs) - 0.5f) * 0.6f * k, len)};
        LinearGradientBrush ib(PointF(0, 0), PointF(0, len + 1), Color(235, 240, 248, 255), Color(40, 170, 210, 255));
        g.FillPolygon(&ib, tri, 3);
        Pen hl(Color(150, 255, 255, 255), 0.6f * k);  // блик по левой грани
        g.DrawLine(&hl, x - hw * 0.4f, 1.0f, tri[2].X - 0.2f * k, len * 0.7f);
    }
}
