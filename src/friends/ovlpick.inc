// ---------- окно «Настроить список» оверлея друзей (кого показывать поверх игры) ----------
// Две панели: слева все друзья, справа показываемые. Перемещение: двойной клик, ПКМ, кнопки ‹ › « », Ctrl+выделение и Enter, перетаскивание.
static HWND g_ovlWnd;
static const int OVL_W = 660, OVL_H = 500;
static REAL g_ovlScrollL = 0, g_ovlScrollR = 0;
static std::set<std::wstring> g_ovlSelL, g_ovlSelR;
static int g_ovlHotAct = 0; static std::wstring g_ovlHotArg;
static bool g_ovlPress = false, g_ovlDrag = false; static std::wstring g_ovlDragId, g_ovlDragNick; static int g_ovlDragFrom = 0; static POINT g_ovlDownPt; static int g_ovlMX, g_ovlMY;
enum { OA_ROWL = 1, OA_ROWR, OA_TORIGHT, OA_TOLEFT, OA_ALLRIGHT, OA_ALLLEFT, OA_DONE, OA_CLOSE };
struct OvlHit { RectF r; int act; std::wstring arg; };
static std::vector<OvlHit> g_ovlHits;
static RectF g_ovlPaneL, g_ovlPaneR;

static void ovlHitAdd(RectF r, int act, const std::wstring& arg = L"") { g_ovlHits.push_back({r, act, arg}); }
static int ovlHitAt(int x, int y) { for (int i = (int)g_ovlHits.size() - 1; i >= 0; --i) if (g_ovlHits[i].r.Contains((REAL)x, (REAL)y)) return i; return -1; }

static void ovlApply() { frCfgSave(); panelRedraw(); if (g_ovlWnd) InvalidateRect(g_ovlWnd, nullptr, FALSE); }
static void ovlToRight(const std::vector<std::wstring>& ids) { for (auto& id : ids) if (!ovlShown(id)) g_ovlList.push_back(id); g_ovlSelL.clear(); ovlApply(); }
static void ovlToLeft(const std::vector<std::wstring>& ids) { for (auto& id : ids) for (size_t i = 0; i < g_ovlList.size(); ++i) if (g_ovlList[i] == id) { g_ovlList.erase(g_ovlList.begin() + i); break; } g_ovlSelR.clear(); ovlApply(); }

// друзья для панели: слева - не выбранные, справа - выбранные (в порядке списка)
static std::vector<FrRow> ovlPaneFriends(bool shownPane) {
    std::vector<FrRow> all; accLock(); all = g_fr; accUnlock();
    std::sort(all.begin(), all.end(), [](const FrRow& a, const FrRow& b) { if ((a.st > 0) != (b.st > 0)) return a.st > 0; return _wcsicmp(a.nick.c_str(), b.nick.c_str()) < 0; });
    std::vector<FrRow> out;
    if (shownPane) { for (auto& id : g_ovlList) for (auto& r : all) if (r.id == id) { out.push_back(r); break; } }
    else for (auto& r : all) if (!ovlShown(r.id)) out.push_back(r);
    return out;
}

static void ovlLayout(Graphics& g) {
    const Pal& P = spal();  // палитра окна (тема «Сталь» и т.д.) - стекло на сиянии, как в остальных окнах
    g_ovlHits.clear();
    REAL W = FS(OVL_W), H = FS(OVL_H), pad = FS(16);
    drawAppBg(g, (int)W, (int)H, P);          // стеклянный фон темы
    dlgChrome(g, P, OVL_W, OVL_H, false, false);  // только рамка окна
    {   // крестик впритык к верхнему-правому углу, как в остальных окнах
        REAL BW = FS(46), BH = FS(44);
        RectF clo(W - BW, 0, BW, BH);
        winBtnClose(g, clo, g_ovlHotAct == OA_CLOSE);
        ovlHitAdd(clo, OA_CLOSE);
    }
    Font ft(g_ffSemi, FS(16), g_semiStyle, UnitPixel), fh(g_ffSemi, FS(11.5f), g_semiStyle, UnitPixel),
        fn(g_ffSemi, FS(13.5f), g_semiStyle, UnitPixel), fs(g_ffUI, FS(10.5f), FontStyleRegular, UnitPixel), fbig(g_ffSemi, FS(18), g_semiStyle, UnitPixel);
    drawTextIn(g, T(L"Оверлей списка друзей"), &ft, P.text, RectF(pad, FS(12), W - FS(90), FS(26)), 0);
    drawTextIn(g, T(L"Выберите, кого показывать в оверлее друзей поверх игры"), &fs, P.muted, RectF(pad, FS(40), W - FS(90), FS(16)), 0);
    REAL top = FS(74), bot = H - FS(60), cW = FS(58);
    REAL paneW = (W - pad * 2 - cW) / 2;
    g_ovlPaneL = RectF(pad, top, paneW, bot - top);
    g_ovlPaneR = RectF(pad + paneW + cW, top, paneW, bot - top);
    auto drawPane = [&](RectF pane, bool shownPane, REAL& scroll, std::set<std::wstring>& sel, int rowAct, const wchar_t* title, int cnt) {
        fillRound(g, withA(P.text, 8), pane, FS(12));
        strokeRound(g, withA(P.text, 24), 1.0f, pane, FS(12));
        wchar_t th[96]; swprintf(th, 96, L"%ls · %d", T(title), cnt);
        drawTextIn(g, th, &fh, P.muted, RectF(pane.X + FS(12), pane.Y + FS(8), pane.Width - FS(24), FS(16)), 0);
        REAL listTop = pane.Y + FS(30), listBot = pane.GetBottom() - FS(8), rowH = FS(44);
        auto fr = ovlPaneFriends(shownPane);
        REAL total = fr.size() * rowH, maxS = max(0.0f, total - (listBot - listTop));
        scroll = max(0.0f, min(scroll, maxS));
        GraphicsState gs = g.Save();
        g.SetClip(RectF(pane.X + 1, listTop, pane.Width - 2, listBot - listTop));
        if (fr.empty()) drawTextIn(g, shownPane ? T(L"Пусто - перетащите друзей сюда") : T(L"Все друзья уже в оверлее"), &fs, P.muted, RectF(pane.X, listTop + FS(26), pane.Width, FS(20)), 1);
        REAL y = listTop - scroll;
        for (auto& r : fr) {
            if (y + rowH > listTop - FS(2) && y < listBot) {
                RectF row(pane.X + FS(5), y + FS(2), pane.Width - FS(10), rowH - FS(4));
                bool seld = sel.count(r.id) > 0, hot = g_ovlHotAct == rowAct && g_ovlHotArg == r.id;
                if (seld) fillRound(g, withA(P.accent, 60), row, FS(8)); else if (hot) fillRound(g, withA(P.text, 14), row, FS(8));
                RectF av(row.X + FS(8), row.Y + (row.Height - FS(28)) / 2, FS(28), FS(28));
                Color sc = r.st ? frRowColor(P, r) : withA(P.muted, 170);
                frAvatar(g, P, r.av, r.nick, av, r.st ? &sc : nullptr, !r.st);
                drawTextIn(g, r.nick.c_str(), &fn, P.text, RectF(av.GetRight() + FS(9), row.Y + FS(6), row.Width - FS(52), FS(18)), 0);
                drawTextIn(g, frStText(r).c_str(), &fs, sc, RectF(av.GetRight() + FS(9), row.Y + FS(24), row.Width - FS(52), FS(14)), 0);
                ovlHitAdd(row, rowAct, r.id);
            }
            y += rowH;
        }
        g.Restore(gs);
    };
    int nShown = 0; { accLock(); for (auto& id : g_ovlList) for (auto& r : g_fr) if (r.id == id) { nShown++; break; } accUnlock(); }
    auto frL = ovlPaneFriends(false); auto frR = ovlPaneFriends(true);
    drawPane(g_ovlPaneL, false, g_ovlScrollL, g_ovlSelL, OA_ROWL, L"Все друзья", (int)frL.size());
    drawPane(g_ovlPaneR, true, g_ovlScrollR, g_ovlSelR, OA_ROWR, L"Показывать в оверлее", (int)frR.size());
    REAL cx = pad + paneW + cW / 2, cyc = (top + bot) / 2;
    auto cbtn = [&](REAL cyy, const wchar_t* s, int act, bool big) {
        RectF b(cx - FS(18), cyy - FS(15), FS(36), FS(30));
        bool hot = g_ovlHotAct == act;
        fillRound(g, hot ? withA(P.accent, 90) : withA(P.text, 16), b, FS(8));
        drawTextIn(g, s, big ? &fbig : &fbig, hot ? Color(255, 255, 255, 255) : P.text, b, 1);
        ovlHitAdd(b, act);
    };
    cbtn(cyc - FS(54), L"›", OA_TORIGHT, true);
    cbtn(cyc - FS(18), L"‹", OA_TOLEFT, true);
    cbtn(cyc + FS(30), L"»", OA_ALLRIGHT, false);
    cbtn(cyc + FS(66), L"«", OA_ALLLEFT, false);
    drawTextIn(g, T(L"двойной клик, ПКМ или перетащите"), &fs, P.muted, RectF(pad, bot + FS(8), W - pad * 2, FS(16)), 1);
    RectF done(W - pad - FS(130), H - FS(46), FS(130), FS(32));
    fillRound(g, g_ovlHotAct == OA_DONE ? withA(P.accent, 255) : withA(P.accent, 210), done, FS(9));
    drawTextIn(g, T(L"Готово"), &fn, Color(255, 255, 255, 255), done, 1);
    ovlHitAdd(done, OA_DONE);
    if (g_ovlDrag && !g_ovlDragNick.empty()) {  // «призрак» при перетаскивании
        RectF gh((REAL)g_ovlMX + FS(10), (REAL)g_ovlMY - FS(10), FS(170), FS(26));
        fillRound(g, withA(P.accent, 220), gh, FS(7));
        drawTextIn(g, g_ovlDragNick.c_str(), &fn, Color(255, 255, 255, 255), RectF(gh.X + FS(10), gh.Y, gh.Width - FS(16), gh.Height), 0);
    }
}

static std::vector<std::wstring> ovlSelVec(const std::set<std::wstring>& s) { return std::vector<std::wstring>(s.begin(), s.end()); }

static void ovlRowClick(int act, const std::wstring& id, bool ctrl) {
    std::set<std::wstring>& sel = act == OA_ROWL ? g_ovlSelL : g_ovlSelR;
    std::set<std::wstring>& other = act == OA_ROWL ? g_ovlSelR : g_ovlSelL;
    other.clear();
    if (ctrl) { if (sel.count(id)) sel.erase(id); else sel.insert(id); }
    else { sel.clear(); sel.insert(id); }
}

static LRESULT CALLBACK ovlProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    const Pal& P = pal();
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC hdc = BeginPaint(w, &ps);
        RECT rc; GetClientRect(w, &rc);
        HDC mdc = CreateCompatibleDC(hdc); HBITMAP bmp = CreateCompatibleBitmap(hdc, rc.right, rc.bottom); HGDIOBJ old = SelectObject(mdc, bmp);
        { Graphics g(mdc); g.SetSmoothingMode(SmoothingModeAntiAlias); g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit); ovlLayout(g); }
        BitBlt(hdc, 0, 0, rc.right, rc.bottom, mdc, 0, 0, SRCCOPY);
        SelectObject(mdc, old); DeleteObject(bmp); DeleteDC(mdc); EndPaint(w, &ps);
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_MOUSEMOVE: {
        g_ovlMX = (short)LOWORD(lp); g_ovlMY = (short)HIWORD(lp);
        if (g_ovlPress && !g_ovlDrag) {
            if (abs(g_ovlMX - g_ovlDownPt.x) > 5 || abs(g_ovlMY - g_ovlDownPt.y) > 5) { g_ovlDrag = true; SetCursor(LoadCursorW(nullptr, IDC_HAND)); }
        }
        int h = ovlHitAt(g_ovlMX, g_ovlMY);
        int ha = h >= 0 ? g_ovlHits[h].act : 0; std::wstring hs = h >= 0 ? g_ovlHits[h].arg : L"";
        if (ha != g_ovlHotAct || hs != g_ovlHotArg || g_ovlDrag) { g_ovlHotAct = ha; g_ovlHotArg = hs; InvalidateRect(w, nullptr, FALSE); }
        TRACKMOUSEEVENT t = {sizeof(t), TME_LEAVE, w, 0}; TrackMouseEvent(&t);
        SetCursor(LoadCursorW(nullptr, g_ovlDrag ? IDC_HAND : (h >= 0 && ha != OA_ROWL && ha != OA_ROWR) ? IDC_HAND : IDC_ARROW));
        return 0;
    }
    case WM_MOUSELEAVE: if (g_ovlHotAct) { g_ovlHotAct = 0; g_ovlHotArg.clear(); InvalidateRect(w, nullptr, FALSE); } return 0;
    case WM_LBUTTONDOWN: {
        int x = (short)LOWORD(lp), y = (short)HIWORD(lp); g_ovlDownPt = {x, y}; g_ovlMX = x; g_ovlMY = y;
        int h = ovlHitAt(x, y);
        if (h < 0) {  // клик по шапке (не по кнопке/списку) - перетаскивание окна
            if (y < (int)FS(52)) { POINT sp; GetCursorPos(&sp); ReleaseCapture(); SendMessageW(w, WM_NCLBUTTONDOWN, HTCAPTION, MAKELPARAM(sp.x, sp.y)); }
            return 0;
        }
        int a = g_ovlHits[h].act;
        if (a == OA_ROWL || a == OA_ROWR) {
            bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
            ovlRowClick(a, g_ovlHits[h].arg, ctrl);
            g_ovlPress = true; g_ovlDragId = g_ovlHits[h].arg; g_ovlDragFrom = a;
            accLock(); for (auto& r : g_fr) if (r.id == g_ovlDragId) { g_ovlDragNick = r.nick; break; } accUnlock();
            SetCapture(w); InvalidateRect(w, nullptr, FALSE);
        }
        return 0;
    }
    case WM_LBUTTONUP: {
        int x = (short)LOWORD(lp), y = (short)HIWORD(lp);
        if (g_ovlDrag) {  // бросили - если над другой панелью, переместить
            bool overR = g_ovlPaneR.Contains((REAL)x, (REAL)y), overL = g_ovlPaneL.Contains((REAL)x, (REAL)y);
            if (g_ovlDragFrom == OA_ROWL && overR) ovlToRight({g_ovlDragId});
            else if (g_ovlDragFrom == OA_ROWR && overL) ovlToLeft({g_ovlDragId});
            g_ovlDrag = false; g_ovlPress = false; g_ovlDragNick.clear(); ReleaseCapture(); InvalidateRect(w, nullptr, FALSE); return 0;
        }
        g_ovlPress = false; ReleaseCapture();
        int h = ovlHitAt(x, y); if (h < 0) return 0;
        switch (g_ovlHits[h].act) {
        case OA_TORIGHT: ovlToRight(ovlSelVec(g_ovlSelL)); break;
        case OA_TOLEFT: ovlToLeft(ovlSelVec(g_ovlSelR)); break;
        case OA_ALLRIGHT: { std::vector<std::wstring> ids; for (auto& r : ovlPaneFriends(false)) ids.push_back(r.id); ovlToRight(ids); break; }
        case OA_ALLLEFT: g_ovlList.clear(); g_ovlSelR.clear(); ovlApply(); break;
        case OA_DONE: case OA_CLOSE: waClose(w); break;
        }
        return 0;
    }
    case WM_LBUTTONDBLCLK: {
        int h = ovlHitAt((short)LOWORD(lp), (short)HIWORD(lp)); if (h < 0) return 0;
        if (g_ovlHits[h].act == OA_ROWL) ovlToRight({g_ovlHits[h].arg});
        else if (g_ovlHits[h].act == OA_ROWR) ovlToLeft({g_ovlHits[h].arg});
        g_ovlPress = false; g_ovlDrag = false; ReleaseCapture();
        return 0;
    }
    case WM_RBUTTONDOWN: {
        int h = ovlHitAt((short)LOWORD(lp), (short)HIWORD(lp)); if (h < 0) return 0;
        if (g_ovlHits[h].act == OA_ROWL) ovlToRight({g_ovlHits[h].arg});
        else if (g_ovlHits[h].act == OA_ROWR) ovlToLeft({g_ovlHits[h].arg});
        return 0;
    }
    case WM_MOUSEWHEEL: {
        int d = GET_WHEEL_DELTA_WPARAM(wp); POINT c = {(short)LOWORD(lp), (short)HIWORD(lp)}; ScreenToClient(w, &c);
        REAL& s = g_ovlPaneR.Contains((REAL)c.x, (REAL)c.y) ? g_ovlScrollR : g_ovlScrollL;
        s -= d / 120.0f * FS(50); if (s < 0) s = 0;
        InvalidateRect(w, nullptr, FALSE); return 0;
    }
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE) { waClose(w); return 0; }
        if (wp == VK_RETURN) { if (!g_ovlSelL.empty()) ovlToRight(ovlSelVec(g_ovlSelL)); else if (!g_ovlSelR.empty()) ovlToLeft(ovlSelVec(g_ovlSelR)); return 0; }
        return 0;
    case WM_ACC_UPDATE: InvalidateRect(w, nullptr, FALSE); return 0;
    case WM_DESTROY: g_ovlWnd = nullptr; return 0;
    }
    return DefWindowProcW(w, msg, wp, lp);
}

static void ovlPickerShow() {
    if (g_ovlWnd) { bringFront(g_ovlWnd); return; }
    static bool reg = false;
    if (!reg) {
        WNDCLASSEXW wc = {}; wc.cbSize = sizeof(wc); wc.lpfnWndProc = ovlProc; wc.hInstance = g_inst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW); wc.lpszClassName = L"LockstepOvlPick_horr1zzon"; wc.style = CS_DBLCLKS;
        RegisterClassExW(&wc); reg = true;
    }
    g_ovlSelL.clear(); g_ovlSelR.clear(); g_ovlScrollL = g_ovlScrollR = 0;
    int W = (int)FS(OVL_W), H = (int)FS(OVL_H);
    HMONITOR mon = MonitorFromWindow(g_set ? g_set : g_hwnd, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi = {sizeof(mi)}; GetMonitorInfoW(mon, &mi);
    int x = (mi.rcWork.left + mi.rcWork.right - W) / 2, y = (mi.rcWork.top + mi.rcWork.bottom - H) / 2;
    g_ovlWnd = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_LAYERED, L"LockstepOvlPick_horr1zzon", L"", WS_POPUP, x, y, W, H, g_set ? g_set : nullptr, nullptr, g_inst, nullptr);
    if (!g_ovlWnd) return;
    waSetAlpha(g_ovlWnd, 230);  // непрозрачность ~90% (стекло на сиянии)
    waIn(g_ovlWnd);
    bringFront(g_ovlWnd);
}
