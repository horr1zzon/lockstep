// ---------- меню своего ника (16.12, по макету «Lockstep: уведомления и награды», доски «Профиль» и «Друзья») ----------
// Плашка с ником в верхней панели профиля и шапка окна «Друзья» открывают одно и то же меню:
// карточка (свой баннер, аватарка, ник, значок, статус) и пункты. Окно-слой с попиксельной прозрачностью:
// открытие - раскрытие сверху вниз с проявлением и лёгким ростом (0,34 с), баннер оседает, пункты лесенкой.
// Закрывается кликом мимо (окно теряет активность), Esc, выбором пункта.

static void doAction(int a);  // tray_main.inc
enum { UM_MYPF = 1, UM_EDIT, UM_AWARDS, UM_COPY, UM_DND, UM_FRIENDS, UM_SETTINGS, UM_DIV = 100 };
static int g_umMode = 0;                 // 0 - из профиля (есть «Друзья»), 1 - из окна друзей (есть «Мой профиль»)
static int g_umHot = 0;
static ULONGLONG g_umAt = 0, g_umClosedAt = 0, g_umCopiedAt = 0;
static HWND g_umClosedOwner = nullptr;
static volatile LONG g_umNewAw = 0;      // новых наград (метка у «Мои награды»)
static std::vector<int> g_umItems;
static float g_umForceT = -1;                       // снимки: время анимации
static void (*g_umSnapFn)(Bitmap&, const wchar_t*) = nullptr;
static const wchar_t* g_umSnapName = nullptr;
struct UmHit { RectF r; int id; };
static std::vector<UmHit> g_umHits;
static const REAL UM_W = 296, UM_HEAD = 96, UM_ROW = 40, UM_M = 22;  // DIP; UM_M - поле под тень

static bool umIsOpen() { return g_umWnd != nullptr; }
static void umHide() { if (g_umWnd) DestroyWindow(g_umWnd); }
static REAL umH() {
    REAL h = FS(UM_HEAD) + FS(6) + FS(8);
    for (size_t i = 0; i < g_umItems.size(); ++i) h += g_umItems[i] == UM_DIV ? FS(11) : FS(UM_ROW) + (i + 1 < g_umItems.size() ? FS(2) : 0);
    return h;
}
static float umEase(float x) { x = x < 0 ? 0 : x > 1 ? 1 : x; float a = 1 - x; return 1 - a * a * a * a; }

// свой баннер: из открытого своего профиля или из кэша мини-профиля
static std::wstring umBanner() {
    std::wstring u;
    accLock();
    if (g_frProfId == L"me" && g_pf.loaded) u = g_pf.bnUrl;
    if (u.empty()) { auto it = g_miniCache.find(g_accId); if (it != g_miniCache.end() && it->second.second.loaded) u = it->second.second.bnUrl; }
    accUnlock();
    return u.empty() ? u : bnThumb(u, 3);
}

static void umGlyph(Graphics& g, wchar_t ch, const Color& c, const RectF& r) {
    if (!g_ffIcon) return;
    Font fi(g_ffIcon, FS(15), FontStyleRegular, UnitPixel);
    wchar_t s[2] = {ch, 0};
    StringFormat sf; sf.SetAlignment(StringAlignmentCenter); sf.SetLineAlignment(StringAlignmentCenter);
    SolidBrush b(c); g.DrawString(s, -1, &fi, r, &sf, &b);
}

static void umRender() {
    if (!g_umWnd) return;
    REAL W = FS(UM_W), H = umH(), M = FS(UM_M);
    int bw = (int)(W + M * 2 + 1), bh = (int)(H + M * 2 + 1);
    BITMAPINFO bi = {}; bi.bmiHeader.biSize = sizeof(bi.bmiHeader); bi.bmiHeader.biWidth = bw; bi.bmiHeader.biHeight = -bh;
    bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
    void* bits = nullptr;
    HDC sdc = GetDC(nullptr), mdc = CreateCompatibleDC(sdc);
    HBITMAP hb = CreateDIBSection(sdc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!hb) { DeleteDC(mdc); ReleaseDC(nullptr, sdc); return; }
    HGDIOBJ old = SelectObject(mdc, hb);
    float t = g_umForceT >= 0 ? g_umForceT : (float)(GetTickCount64() - g_umAt);
    bool alignRight = g_umMode == 0;
    {
        Bitmap bmp(bw, bh, bw * 4, PixelFormat32bppPARGB, (BYTE*)bits);
        Graphics g(&bmp);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
        g.SetPixelOffsetMode(PixelOffsetModeHalf);
        g.Clear(Color(0, 0, 0, 0));
        // панель: сдвиг вниз на 8 и рост 0,94 -> 1 от своего угла, раскрытие сверху вниз
        float e = umEase(t / 340.0f), al = min(1.0f, t / 204.0f);
        REAL ox = alignRight ? M + W : M, oy = M;
        g.TranslateTransform(ox, oy - FS(8) * (1 - e));
        REAL s = 0.94f + 0.06f * e; g.ScaleTransform(s, s);
        g.TranslateTransform(-ox, -oy);
        RectF pr(M, M, W, H);
        GraphicsPath pp; roundPath(pp, pr.X, pr.Y, pr.Width, pr.Height, FS(16));
        Region clipR(RectF(0, 0, (REAL)bw, M + H * e + FS(1)));
        g.SetClip(&clipR);
        BYTE A = (BYTE)(255 * al);
        for (int k = 6; k >= 1; --k) {  // мягкая тень снизу
            REAL d = FS(3.0f * k);
            fillRound(g, Color((BYTE)(A * 0.05f), 0, 0, 0), RectF(pr.X - d * 0.6f, pr.Y + d * 0.9f, pr.Width + d * 1.2f, pr.Height + d * 0.4f), FS(16) + d);
        }
        {
            LinearGradientBrush lg(PointF(0, pr.Y), PointF(0, pr.GetBottom() + 1), Color(A, 27, 29, 35), Color(A, 21, 23, 28));
            g.FillPath(&lg, &pp);
        }
        Region pathClip(&pp); g.SetClip(&pathClip, CombineModeIntersect);
        // шапка: свой баннер оседает 1,12 -> 1 и проявляется до 0,6 за 0,6 с
        RectF hr(pr.X, pr.Y, W, FS(UM_HEAD));
        float eb = umEase(t / 600.0f);
        if (Bitmap* b = avGet(umBanner())) {
            REAL iw = (REAL)b->GetWidth(), ih = (REAL)b->GetHeight(), sc = max(hr.Width / iw, hr.Height / ih) * (1.12f - 0.12f * eb);
            ColorMatrix cm = {{{1, 0, 0, 0, 0}, {0, 1, 0, 0, 0}, {0, 0, 1, 0, 0}, {0, 0, 0, 0.6f * eb * al, 0}, {0, 0, 0, 0, 1}}};
            ImageAttributes ia; ia.SetColorMatrix(&cm);
            REAL w = iw * sc, h = ih * sc;
            g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
            g.DrawImage(b, RectF(hr.X + (hr.Width - w) / 2, hr.Y + (hr.Height - h) / 2, w, h), 0, 0, iw, ih, UnitPixel, &ia);
        } else {
            LinearGradientBrush lg(PointF(hr.X, hr.Y), PointF(hr.GetRight(), hr.GetBottom()), Color((BYTE)(A * 0.5f), 37, 52, 92), Color(0, 37, 52, 92));
            g.FillRectangle(&lg, hr);
        }
        {
            LinearGradientBrush lg(PointF(0, hr.Y), PointF(0, hr.GetBottom()), Color((BYTE)(A * 0.2f), 27, 29, 35), Color(A, 27, 29, 35));
            g.FillRectangle(&lg, RectF(hr.X, hr.Y, hr.Width, hr.Height + FS(1)));
        }
        // аватарка, ник, значок, статус - всплывают снизу с задержкой 0,08 с
        float eh = umEase((t - 80) / 400.0f), ah = min(1.0f, max(0.0f, (t - 80) / 240.0f)) * al;
        {
            GraphicsState st = g.Save();
            g.TranslateTransform(0, FS(6) * (1 - eh));
            std::wstring nick, av, bd; accLock(); nick = g_accNick; av = g_accAvatar; bd = g_accBd; accUnlock();
            RectF ar(hr.X + FS(14), hr.GetBottom() - FS(12) - FS(48), FS(48), FS(48));
            drawAvatar(g, av, nick, ar, FS(12));
            strokeRound(g, Color((BYTE)(56 * ah), 255, 255, 255), FS(1.5f), RectF(ar.X + FS(0.75f), ar.Y + FS(0.75f), ar.Width - FS(1.5f), ar.Height - FS(1.5f)), FS(11));
            REAL tx = ar.GetRight() + FS(12), tw = hr.GetRight() - FS(14) - tx;
            Font fn(g_ffUI, FS(16), FontStyleBold, UnitPixel), fs(g_ffUI, FS(12), FontStyleRegular, UnitPixel);
            RectF nb; g.MeasureString(nick.c_str(), -1, &fn, PointF(0, 0), &nb);
            REAL nw = min(nb.Width, tw - FS(30));
            drawTextIn(g, nick.c_str(), &fn, Color((BYTE)(255 * ah), 236, 238, 242), RectF(tx, ar.Y + FS(2), nw + FS(4), FS(22)), 0);
            auto bl = bdList(bd);
            if (!bl.empty()) bdDraw(g, bl[0], RectF(tx + nw + FS(6), ar.Y + FS(3), FS(20), FS(20)), (BYTE)(255 * ah));
            FrRow me = frMe();
            Color sc = g_dnd ? Color(255, 245, 158, 11) : frRowColor(pal(), me);
            std::wstring stt = g_dnd ? std::wstring(T(L"Не беспокоить")) : frStText(me);
            fillCircle(g, withA(sc, (BYTE)(255 * ah)), tx + FS(3.5f), ar.Y + FS(34), FS(3.5f));
            drawTextIn(g, stt.c_str(), &fs, withA(sc, (BYTE)(255 * ah)), RectF(tx + FS(13), ar.Y + FS(25), tw - FS(13), FS(18)), 0);
            g.Restore(st);
        }
        // пункты лесенкой: каждый на 0,035 с позже, съезжают сверху на 5
        g_umHits.clear();
        Font fi(g_ffUI, FS(13.5f), FontStyleRegular, UnitPixel), fp(g_ffUI, FS(10.5f), FontStyleBold, UnitPixel);
        REAL y = hr.GetBottom() + FS(6);
        int n = 0;
        for (size_t i = 0; i < g_umItems.size(); ++i) {
            int id = g_umItems[i];
            float d = 100.0f + 35.0f * n, ei = umEase((t - d) / 300.0f), ai = min(1.0f, max(0.0f, (t - d) / 180.0f)) * al;
            ++n;
            if (id == UM_DIV) {
                SolidBrush lb(Color((BYTE)(255 * ai), 38, 42, 51)); g.FillRectangle(&lb, RectF(pr.X + FS(14), y + FS(5), W - FS(28), FS(1)));
                y += FS(11);
                continue;
            }
            RectF rr(pr.X + FS(8), y, W - FS(16), FS(UM_ROW));
            g_umHits.push_back({rr, id});
            GraphicsState st = g.Save();
            g.TranslateTransform(0, -FS(5) * (1 - ei));
            BYTE a = (BYTE)(255 * ai);
            if (g_umHot == id) fillRound(g, Color((BYTE)(15 * ai), 255, 255, 255), rr, FS(10));
            wchar_t ic = id == UM_MYPF ? 0xE77B : id == UM_EDIT ? 0xE70F : id == UM_AWARDS ? 0xE734 : id == UM_COPY ? 0xE8C8 : id == UM_DND ? 0xE708 : id == UM_FRIENDS ? 0xE716 : 0xE713;
            umGlyph(g, ic, id == UM_AWARDS ? Color(a, 245, 197, 66) : Color(a, 174, 179, 188), RectF(rr.X + FS(12), rr.Y, FS(18), rr.Height));
            const wchar_t* txt = id == UM_MYPF ? L"Мой профиль" : id == UM_EDIT ? L"Редактировать профиль" : id == UM_AWARDS ? L"Мои награды"
                               : id == UM_COPY ? (g_umCopiedAt && GetTickCount64() - g_umCopiedAt < 1500 ? L"Скопировано" : L"Скопировать ник")
                               : id == UM_DND ? L"Не беспокоить" : id == UM_FRIENDS ? L"Друзья" : L"Настройки";
            REAL tw = rr.Width - FS(42) - FS(8) - (id == UM_DND ? FS(50) : id == UM_AWARDS && g_umNewAw > 0 ? FS(78) : 0);
            drawTextIn(g, txt, &fi, Color(a, 230, 232, 236), RectF(rr.X + FS(42), rr.Y, tw, rr.Height), 0);
            if (id == UM_AWARDS && g_umNewAw > 0) {  // жёлтая метка «N новых»
                wchar_t pl[32]; swprintf(pl, 32, T(L"%d новых"), (int)g_umNewAw);
                RectF mb; g.MeasureString(pl, -1, &fp, PointF(0, 0), &mb);
                RectF pb(rr.GetRight() - FS(12) - mb.Width - FS(10), rr.Y + (rr.Height - FS(18)) / 2, mb.Width + FS(10), FS(18));
                fillRound(g, Color(a, 245, 197, 66), pb, FS(5));
                drawTextIn(g, pl, &fp, Color(a, 12, 13, 16), pb, 1);
            }
            if (id == UM_DND) {  // переключатель
                RectF tr(rr.GetRight() - FS(12) - FS(34), rr.Y + (rr.Height - FS(20)) / 2, FS(34), FS(20));
                fillRound(g, g_dnd ? Color(a, 59, 130, 246) : Color(a, 38, 42, 51), tr, FS(10));
                strokeRound(g, g_dnd ? Color(a, 59, 130, 246) : Color(a, 51, 56, 74), FS(1), tr, FS(10));
                fillCircle(g, Color(a, 255, 255, 255), tr.X + (g_dnd ? FS(24) : FS(10)), tr.Y + FS(10), FS(7));
            }
            g.Restore(st);
            y += FS(UM_ROW) + FS(2);
        }
        g.ResetClip();
        g.SetClip(&clipR);
        strokeRound(g, Color(A, 51, 56, 74), FS(1), RectF(pr.X + 0.5f, pr.Y + 0.5f, pr.Width - 1, pr.Height - 1), FS(16));
        if (g_umSnapFn && g_umSnapName) { g.Flush(); g_umSnapFn(bmp, g_umSnapName); g_umSnapName = nullptr; }
    }
    RECT wr; GetWindowRect(g_umWnd, &wr);
    POINT dst = {wr.left, wr.top}, src = {0, 0};
    SIZE sz = {bw, bh};
    BLENDFUNCTION bf = {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    UpdateLayeredWindow(g_umWnd, sdc, &dst, &sz, mdc, &src, 0, &bf, ULW_ALPHA);
    SelectObject(mdc, old); DeleteObject(hb); DeleteDC(mdc); ReleaseDC(nullptr, sdc);
}

static void umLoadAwards() {
    accPushLoad([]() {
        std::string out;
        int code = apiCall(L"POST", L"/a/aw", "{\"a\":\"list\"}", &out);
        JV j;
        if (code != 200 || !jParseUtf8(out, j)) return;
        LONG n = 0;
        for (auto& x : j[L"items"].a) if ((int)x[L"nw"].num()) ++n;
        InterlockedExchange(&g_umNewAw, n);
        if (HWND w = g_umWnd) PostMessageW(w, WM_APP + 1, 0, 0);
    });
}

static void umDo(int id) {
    HWND owner = g_umOwner;
    if (id == UM_COPY) {
        std::wstring nick; accLock(); nick = g_accNick; accUnlock();
        if (OpenClipboard(g_umWnd)) {
            EmptyClipboard();
            size_t n = (nick.size() + 1) * sizeof(wchar_t);
            if (HGLOBAL hg = GlobalAlloc(GMEM_MOVEABLE, n)) { memcpy(GlobalLock(hg), nick.c_str(), n); GlobalUnlock(hg); if (!SetClipboardData(CF_UNICODETEXT, hg)) GlobalFree(hg); }
            CloseClipboard();
        }
        g_umCopiedAt = GetTickCount64();
        SetTimer(g_umWnd, 2, 1600, nullptr);
        umRender();
        return;
    }
    if (id == UM_DND) {
        dndSet(!g_dnd);
        umRender();
        if (owner) InvalidateRect(owner, nullptr, FALSE);
        return;
    }
    umHide();
    switch (id) {
    case UM_MYPF: g_pfEdit = false; pfPendReset(); frOpenProfile(L"me"); break;
    case UM_EDIT:
        if (!(g_pfWnd && g_frProfId == L"me")) { g_pfEdit = false; pfPendReset(); frOpenProfile(L"me"); }
        if (g_pfWnd && !g_pfEdit) pfClick(PFA_EDIT, L"");
        if (g_pfWnd) { InvalidateRect(g_pfWnd, nullptr, FALSE); bringFront(g_pfWnd); }
        break;
    case UM_AWARDS: awwShow(); break;
    case UM_FRIENDS: showFriends(); break;
    case UM_SETTINGS: doAction(A_SETTINGS); break;
    }
}

static LRESULT CALLBACK umProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_TIMER:
        if (wp == 1) { umRender(); if (GetTickCount64() - g_umAt > 700) KillTimer(w, 1); }
        if (wp == 2) { KillTimer(w, 2); umRender(); }
        if (wp == 3) { std::wstring b = umBanner(); if (!b.empty() && avGet(b)) { KillTimer(w, 3); umRender(); } else if (GetTickCount64() - g_umAt > 15000) KillTimer(w, 3); }
        return 0;
    case WM_APP + 1: umRender(); return 0;
    case WM_MOUSEMOVE: {
        REAL x = (short)LOWORD(lp), y = (short)HIWORD(lp);
        int h = 0;
        for (auto& it : g_umHits) if (it.r.Contains(x, y)) { h = it.id; break; }
        if (h != g_umHot) { g_umHot = h; umRender(); }
        SetCursor(LoadCursorW(nullptr, h ? IDC_HAND : IDC_ARROW));
        TRACKMOUSEEVENT t = {sizeof(t), TME_LEAVE, w, 0}; TrackMouseEvent(&t);
        return 0;
    }
    case WM_MOUSELEAVE: if (g_umHot) { g_umHot = 0; umRender(); } return 0;
    case WM_SETCURSOR: if (LOWORD(lp) == HTCLIENT) return TRUE; break;
    case WM_LBUTTONUP: {
        REAL x = (short)LOWORD(lp), y = (short)HIWORD(lp);
        for (auto& it : g_umHits) if (it.r.Contains(x, y)) { umDo(it.id); return 0; }
        // мимо панели (поле под тень) - закрыть
        REAL M = FS(UM_M);
        if (!RectF(M, M, FS(UM_W), umH()).Contains(x, y)) umHide();
        return 0;
    }
    case WM_KEYDOWN: if (wp == VK_ESCAPE) umHide(); return 0;
    case WM_ACTIVATE: if (LOWORD(wp) == WA_INACTIVE) { PostMessageW(w, WM_CLOSE, 0, 0); } return 0;
    case WM_CLOSE: DestroyWindow(w); return 0;
    case WM_DESTROY:
        if (g_umWnd == w) {
            g_umWnd = nullptr; g_umHot = 0; g_umClosedAt = GetTickCount64(); g_umClosedOwner = g_umOwner;
            if (g_umOwner && IsWindow(g_umOwner)) InvalidateRect(g_umOwner, nullptr, FALSE);
        }
        return 0;
    }
    return DefWindowProcW(w, msg, wp, lp);
}

// anchor - прямоугольник плашки/шапки в координатах экрана: меню под ним, по правому (профиль) или левому (друзья) краю
static void umToggle(HWND owner, RECT anchor, int mode) {
    if (g_umWnd) { umHide(); return; }
    if (g_umClosedOwner == owner && GetTickCount64() - g_umClosedAt < 300) return;  // клик по плашке закрыл меню - не открывать снова
    static bool reg = false;
    if (!reg) {
        WNDCLASSW wc = {}; wc.lpfnWndProc = umProc; wc.hInstance = g_inst; wc.hCursor = LoadCursorW(nullptr, IDC_ARROW); wc.lpszClassName = L"LockstepUserMenu";
        RegisterClassW(&wc); reg = true;
    }
    g_umMode = mode; g_umOwner = owner; g_umHot = 0; g_umCopiedAt = 0;
    g_umItems.clear();
    g_umItems.push_back(UM_MYPF);  // 16.12: «Мой профиль» сверху и в профиле (из чужого профиля - к своему)
    g_umItems.insert(g_umItems.end(), {UM_EDIT, UM_AWARDS, UM_COPY, UM_DND, UM_DIV});
    if (mode == 0) g_umItems.push_back(UM_FRIENDS);
    g_umItems.push_back(UM_SETTINGS);
    REAL M = FS(UM_M);
    int bw = (int)(FS(UM_W) + M * 2 + 1), bh = (int)(umH() + M * 2 + 1);
    int x = mode == 0 ? anchor.right - (int)FS(UM_W) - (int)M : anchor.left - (int)M;
    int y = anchor.bottom + (int)FS(8) - (int)M;
    MONITORINFO mi = {sizeof(mi)}; GetMonitorInfoW(MonitorFromRect(&anchor, MONITOR_DEFAULTTONEAREST), &mi);
    x = max((int)mi.rcWork.left - (int)M, min(x, (int)mi.rcWork.right - bw + (int)M));
    g_umWnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW, L"LockstepUserMenu", L"", WS_POPUP, x, y, bw, bh, owner, nullptr, g_inst, nullptr);
    if (!g_umWnd) return;
    g_umAt = GetTickCount64();
    {   // свой баннер: подгрузить, если ещё нет
        std::wstring b = umBanner();
        if (b.empty() && !g_accId.empty()) frMiniFetch(g_accId, true);
        else if (!b.empty() && !avGet(b)) { accLock(); g_avExtra.push_back(b); accUnlock(); avFetchMissing(); }
    }
    umRender();
    ShowWindow(g_umWnd, SW_SHOW);
    SetForegroundWindow(g_umWnd);
    SetTimer(g_umWnd, 1, 15, nullptr);
    SetTimer(g_umWnd, 3, 250, nullptr);  // свой баннер догрузится - перерисовать
    umLoadAwards();
    InvalidateRect(owner, nullptr, FALSE);
}
