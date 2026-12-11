// ---------- окно "Добавить друга": поиск игроков по нику ----------
// Ищет среди всех игроков Lockstep, кроме тех, кто уже в друзьях. Самые подходящие - сверху (сортирует сервер).
// Аватарка, ник или кнопка с человечком - открыть профиль игрока в окне друзей, не добавляя его.
static HWND g_adWnd, g_adEd;
static const int AD_W = 420, AD_H = 540;
struct AdUser { std::wstring id, nick, av; int raids = 0; double created = 0; int rel = 0; };
static std::vector<AdUser> g_adRes;
static std::wstring g_adQ;          // запрос, по которому получен g_adRes
static bool g_adBusy = false;
static int g_adSeq = 0;
static std::vector<FrHit> g_adHits;
static int g_adHotAct = 0, g_adPressAct = 0;
static std::wstring g_adHotArg, g_adPressArg;
static int g_adScroll = 0, g_adContentH = 0;
static REAL g_adViewH = 300;

static std::wstring adText() {
    HWND ed = g_frAddMode && g_frEdAdd ? g_frEdAdd : g_adEd;  // поиск в окне друзей (панель) или в отдельном окне
    if (!ed) return L"";
    int n = GetWindowTextLengthW(ed);
    std::wstring t(n + 1, 0);
    GetWindowTextW(ed, &t[0], n + 1);
    t.resize(n);
    std::wstring o;
    for (wchar_t c : t) if (c != L' ') o += c;
    return o;
}
static void adSearchNow() {
    std::wstring q = adText();
    int seq = ++g_adSeq;
    if (q.size() < 2) {
        accLock();
        g_adRes.clear();
        g_adQ = q;
        g_adBusy = false;
        accUnlock();
        if (g_adWnd) InvalidateRect(g_adWnd, nullptr, FALSE);
        if (g_frWnd) InvalidateRect(g_frWnd, nullptr, FALSE);
        return;
    }
    g_adBusy = true;
    accPush([q, seq]() {
        std::string out;
        int code = apiCall(L"POST", L"/a/search", "{\"q\":\"" + jEsc(q) + "\"}", &out);
        std::vector<AdUser> res;
        JV j;
        if (code == 200 && jParseUtf8(out, j))
            for (auto& x : j[L"users"].a) {
                AdUser u;
                u.id = x[L"id"].str();
                u.nick = x[L"nick"].str();
                u.av = x[L"av"].str();
                u.raids = x[L"raids"].num();
                u.created = x[L"created"].n;
                u.rel = x[L"rel"].num();
                res.push_back(u);
            }
        else if (code == 0) accSetMsg(L"Нет связи с сервером Lockstep", true);
        accLock();
        if (seq == g_adSeq) {
            g_adRes = res;
            g_adQ = q;
            g_adBusy = false;
        }
        accUnlock();
        if (g_adWnd) PostMessageW(g_adWnd, WM_ACC_UPDATE, 0, 0);
        if (g_frWnd) InvalidateRect(g_frWnd, nullptr, FALSE);
    });
    if (g_adWnd) InvalidateRect(g_adWnd, nullptr, FALSE);
    if (g_frWnd) InvalidateRect(g_frWnd, nullptr, FALSE);
}
static void adSetRel(const std::wstring& id, int rel) {
    accLock();
    for (auto& u : g_adRes) if (u.id == id) u.rel = rel;
    if (g_pf.id == id) g_pf.rel = rel;
    accUnlock();
}
// запрос в друзья / принять - и из окна поиска, и из профиля
static void frSendAdd(const std::wstring& id) {
    adSetRel(id, 1);
    accPush([id]() { accSimple(L"/a/friends", "{\"act\":\"add\",\"id\":\"" + u8(id) + "\"}", false); });
}
static void frSendAccept(const std::wstring& id) {
    adSetRel(id, 3);
    accLock();
    for (size_t i = 0; i < g_adRes.size(); ++i)
        if (g_adRes[i].id == id) { g_adRes.erase(g_adRes.begin() + i); break; }  // теперь друг - из поиска убираем
    accUnlock();
    accPush([id]() { accSimple(L"/a/friends", "{\"act\":\"accept\",\"id\":\"" + u8(id) + "\"}", false); });
}

// "дек. 2026"
static std::wstring frMonthYear(double ms) {
    static const wchar_t* ru[12] = {L"янв.", L"февр.", L"марта", L"апр.", L"мая", L"июня", L"июля", L"авг.", L"сент.", L"окт.", L"нояб.", L"дек."};
    static const wchar_t* en[12] = {L"Jan", L"Feb", L"Mar", L"Apr", L"May", L"Jun", L"Jul", L"Aug", L"Sep", L"Oct", L"Nov", L"Dec"};
    ULONGLONG t = (ULONGLONG)(ms / 1000.0 + 11644473600.0) * 10000000ULL;
    FILETIME ft = {(DWORD)t, (DWORD)(t >> 32)}, lt;
    SYSTEMTIME s;
    FileTimeToLocalFileTime(&ft, &lt);
    FileTimeToSystemTime(&lt, &s);
    wchar_t b[32];
    static const wchar_t* de[12] = {L"Jan.", L"Feb.", L"März", L"Apr.", L"Mai", L"Juni", L"Juli", L"Aug.", L"Sep.", L"Okt.", L"Nov.", L"Dez."};
    swprintf(b, 32, L"%ls %d", (g_lang == 2 ? de : g_lang == 1 ? en : ru)[(s.wMonth + 11) % 12], s.wYear);
    return b;
}
// "1 рейд", "3 рейда", "12 рейдов"
static std::wstring frRaidsN(int n) {
    wchar_t b[32];
    if (g_lang == 1) { swprintf(b, 32, n == 1 ? L"%d raid" : L"%d raids", n); return b; }
    if (g_lang == 2) { swprintf(b, 32, n == 1 ? L"%d Raid" : L"%d Raids", n); return b; }
    int a = n % 100, c = n % 10;
    const wchar_t* w = (a >= 11 && a <= 14) ? L"рейдов" : c == 1 ? L"рейд" : (c >= 2 && c <= 4) ? L"рейда" : L"рейдов";
    swprintf(b, 32, L"%d %ls", n, w);
    return b;
}
// ник с подсвеченным совпадением
static void adDrawNick(Graphics& g, const std::wstring& nick, const std::wstring& q, Font* f, const Pal& P, const RectF& r) {
    std::wstring lo = nick, ql = q;
    for (auto& c : lo) c = towlower(c);
    for (auto& c : ql) c = towlower(c);
    size_t i = ql.empty() ? std::wstring::npos : lo.find(ql);
    if (i == std::wstring::npos) { drawTextIn(g, nick.c_str(), f, P.text, r); return; }
    std::wstring a = nick.substr(0, i), m = nick.substr(i, ql.size()), b = nick.substr(i + ql.size());
    REAL x = r.X;
    if (!a.empty()) { drawTextIn(g, a.c_str(), f, P.text, RectF(x, r.Y, r.Width, r.Height)); x += textW(g, a.c_str(), f); }
    drawTextIn(g, m.c_str(), f, P.accent, RectF(x, r.Y, max((REAL)0, r.GetRight() - x), r.Height));
    x += textW(g, m.c_str(), f);
    if (!b.empty() && x < r.GetRight()) drawTextIn(g, b.c_str(), f, P.text, RectF(x, r.Y, r.GetRight() - x, r.Height));
}

// кнопка "Запрос отправлен" -> при наведении красная "Отменить запрос"
static void frCancelBtn(Graphics& g, const Pal& P, const RectF& r, bool hot, Font* f) {
    if (hot) {
        premiumBtn(g, P, r, FS(9), 2, 0.35f);  // красноватое стекло - "отменить"
        drawTextIn(g, T(L"Отменить запрос"), f, CARBON_TEXT, r, 1);
    } else {
        premiumBtn(g, P, r, FS(9), 5);
        drawTextIn(g, T(L"Запрос отправлен"), f, carbonText(5), r, 1);
    }
}
static void frSendCancel(const std::wstring& id) {
    adSetRel(id, 0);
    accPush([id]() { accSimple(L"/a/friends", "{\"act\":\"cancel\",\"id\":\"" + u8(id) + "\"}", false); });
}
// результаты поиска игроков: в отдельном окне и в панели окна друзей. Кнопки пишут в g_frHits (у окна - подмененные)
static void adPaintList(Graphics* g, const Pal& P, REAL left, REAL W, REAL listTop, REAL listBot, REAL sbX, const std::wstring& q) {
    Font fs(g_ffUI, FS(12), FontStyleRegular, UnitPixel), fn(g_ffSemi, FS(14), g_semiStyle, UnitPixel), fbtn(g_ffSemi, FS(12.5f), g_semiStyle, UnitPixel);
    GraphicsState gsClip = g ? g->Save() : 0;
    accLock();
    std::vector<AdUser> res = g_adRes;
    std::wstring rq = g_adQ;
    bool busy = g_adBusy;
    accUnlock();

    g_adViewH = listBot - listTop;
    auto centerMsg = [&](const wchar_t* t1, const wchar_t* t2) {
        if (!g) return;
        REAL cy = listTop + FS(60);
        // значок: человечек и лупа, приглушенно
        Pen pn(withA(P.muted, 120), FS(2));
        pn.SetStartCap(LineCapRound);
        pn.SetEndCap(LineCapRound);
        REAL cx = left + W / 2;
        g->DrawEllipse(&pn, cx - FS(9), cy - FS(22), FS(18), FS(18));
        g->DrawArc(&pn, cx - FS(17), cy - FS(2), FS(34), FS(34), 200, 140);
        drawTextIn(*g, t1, &fn, P.text, RectF(left, cy + FS(24), W, FS(22)), 1);
        if (t2) {
            StringFormat sf;
            sf.SetAlignment(StringAlignmentCenter);
            SolidBrush tb(P.muted);
            g->DrawString(t2, -1, &fs, RectF(left + FS(20), cy + FS(50), W - FS(40), FS(44)), &sf, &tb);
        }
    };
    if (q.size() < 2) {
        centerMsg(T(L"Введите ник игрока"), T(L"Хватит пары букв - покажем всех, кто подходит. Друзья здесь не показываются."));
        g_adContentH = 0;
    } else if (res.empty()) {
        if (busy || rq != q) centerMsg(T(L"Ищем..."), nullptr);
        else centerMsg(T(L"Никого не нашли"), T(L"Проверьте ник. Те, кто уже у вас в друзьях, в поиске не показываются."));
        g_adContentH = 0;
    } else {
        if (g) {
            Region clip(RectF(left - FS(22), listTop, W + FS(44), listBot - listTop));
            g->IntersectClip(&clip);
        }
        REAL ly = listTop - g_adScroll;
        auto clipHit = [&](RectF r) {
            if (r.Y < listTop) { r.Height -= listTop - r.Y; r.Y = listTop; }
            if (r.GetBottom() > listBot) r.Height = listBot - r.Y;
            return r;
        };
        for (auto& u : res) {
            RectF rr(left, ly, W, FS(58));
            if (rr.GetBottom() > listTop && rr.Y < listBot) {
                RectF avr(rr.X + FS(10), rr.Y + FS(10), FS(38), FS(38));
                REAL abw = u.rel == 1 ? FS(140) : u.rel == 0 ? FS(150) : FS(100);
                RectF ab(rr.GetRight() - FS(10) - abw, rr.Y + FS(13), abw, FS(32));
                RectF nameR(rr.X + FS(60), rr.Y + FS(9), ab.X - FS(10) - (rr.X + FS(60)), FS(21));
                frHit(clipHit(rr), AD_ROW, u.id);
                frHit(clipHit(avr), AD_PROF, u.id);
                bool hot = frIsHot(AD_ROW, u.id) || frIsHot(AD_PROF, u.id) || frIsHot(AD_ADD, u.id) || frIsHot(AD_ACCEPT, u.id) || frIsHot(AD_CANCEL, u.id);
                if (g) {
                    if (hot) glassCard(*g, P, rr, FS(12), P.dark ? 150 : 220);
                    if (frIsHot(AD_PROF, u.id)) fillRound(*g, withA(P.text, 30), RectF(avr.X - FS(3), avr.Y - FS(3), avr.Width + FS(6), avr.Height + FS(6)), FS(10));
                    frAvatar(*g, P, u.av, u.nick, avr, nullptr, false);
                    adDrawNick(*g, u.nick, rq, &fn, P, nameR);
                    std::wstring sub;
                    Color sc = P.muted;
                    if (u.rel == 2) { sub = T(L"хочет добавить вас в друзья"); sc = P.go; }
                    else {  // "12 рейдов · в Lockstep с дек. 2026"
                        if (u.raids > 0) sub = frRaidsN(u.raids) + L" · ";
                        if (u.created > 0) sub += std::wstring(T(L"в Lockstep с ")) + frMonthYear(u.created);
                        if (u.raids > 0 && textW(*g, sub.c_str(), &fs) > nameR.Width) sub = frRaidsN(u.raids);  // узко - без даты
                    }
                    drawTextIn(*g, sub.c_str(), &fs, sc, RectF(nameR.X, rr.Y + FS(31), nameR.Width, FS(17)));
                }
                if (u.rel == 0) frBtn(g, P, ab, L"Отправить запрос", AD_ADD, u.id, 3, &fbtn, true, listTop, listBot);
                else if (u.rel == 2) frBtn(g, P, ab, L"Принять", AD_ACCEPT, u.id, 1, &fbtn, true, listTop, listBot);
                else {  // запрос отправлен; наведение - красная "Отменить запрос"
                    frHit(clipHit(ab), AD_CANCEL, u.id);
                    if (g) frCancelBtn(*g, P, ab, frIsHot(AD_CANCEL, u.id), &fbtn);
                }
            }
            ly += FS(62);
        }
        g_adContentH = (int)(ly + g_adScroll - listTop);
        if (g && g_adContentH > g_adViewH) {
            REAL th = max(FS(30), g_adViewH * g_adViewH / g_adContentH);
            REAL ty = listTop + (g_adViewH - th) * g_adScroll / (g_adContentH - g_adViewH);
            fillRound(*g, withA(P.muted, 110), RectF(sbX, ty, FS(4), th), FS(2));
        }
    }
    if (g) g->Restore(gsClip);
}
static void adPanelWheel(int d) {  // панель в окне друзей: d = 0 - в начало списка
    if (!d) { g_adScroll = 0; return; }
    int maxS = max(0, (int)(g_adContentH - g_adViewH));
    g_adScroll = max(0, min(maxS, g_adScroll - d * (int)FS(40) / 120));
}
static void adLayout(Graphics* g) {
    const Pal& P = pal();
    // кнопки frBtn пишут в g_frHits и смотрят наведение в g_frHot* - на время рисования подменяем на свои
    struct Swap {
        Swap() { std::swap(g_frHits, g_adHits); std::swap(g_frHotAct, g_adHotAct); std::swap(g_frHotArg, g_adHotArg); }
        ~Swap() { std::swap(g_frHits, g_adHits); std::swap(g_frHotAct, g_adHotAct); std::swap(g_frHotArg, g_adHotArg); }
    } sw;
    g_frHits.clear();
    Font fh(g_ffSemi, FS(19), g_semiStyle, UnitPixel), fb(g_ffUI, FS(13.5f), FontStyleRegular, UnitPixel),
        fs(g_ffUI, FS(12), FontStyleRegular, UnitPixel), fn(g_ffSemi, FS(14), g_semiStyle, UnitPixel),
        fbtn(g_ffSemi, FS(12.5f), g_semiStyle, UnitPixel);
    REAL W0 = FS(AD_W), H0 = FS(AD_H), pad = FS(22), W = W0 - 2 * pad;
    if (g) {
        drawAppBg(*g, (int)W0, (int)H0, P);
        dlgChrome(*g, P, AD_W, AD_H, false, false);
        drawTextIn(*g, T(L"Добавить друга"), &fh, P.text, RectF(pad, FS(16), W - FS(40), FS(26)));
        drawTextIn(*g, T(L"Найдите игрока по нику"), &fs, P.muted, RectF(pad, FS(42), W - FS(40), FS(18)));
    }
    {   // закрыть
        RectF r(W0 - FS(44), FS(14), FS(30), FS(30));
        frHit(r, AD_CLOSE);
        if (g) {
            bool hot = frIsHot(AD_CLOSE);
            if (hot) fillRound(*g, withA(P.bad, 200), r, FS(7));
            Pen x(hot ? Color(255, 255, 255, 255) : P.muted, FS(1.6f));
            x.SetStartCap(LineCapRound);
            x.SetEndCap(LineCapRound);
            REAL c = FS(5), cx = r.X + r.Width / 2, cy = r.Y + r.Height / 2;
            g->DrawLine(&x, cx - c, cy - c, cx + c, cy + c);
            g->DrawLine(&x, cx - c, cy + c, cx + c, cy - c);
        }
    }
    // поле ввода - такое же простое, как поиск в списке друзей
    RectF box(pad, FS(74), W, FS(42));
    bool focus = GetFocus() == g_adEd;
    std::wstring q = adText();
    if (g) {
        fillRound(*g, P.chip, box, FS(12));
        if (focus) strokeRound(*g, withA(P.accent, 200), FS(1.2f), box, FS(12));
        Pen lp(focus ? P.text : withA(P.muted, 210), FS(1.5f));
        lp.SetEndCap(LineCapRound);
        REAL lx = box.X + FS(19), ly0 = box.Y + box.Height / 2 - FS(1);
        g->DrawEllipse(&lp, lx - FS(5.5f), ly0 - FS(5.5f), FS(11), FS(11));
        g->DrawLine(&lp, lx + FS(4), ly0 + FS(4), lx + FS(7.5f), ly0 + FS(7.5f));
        if (q.empty() && GetWindowTextLengthW(g_adEd) == 0)
            drawTextIn(*g, T(L"Ник игрока"), &fb, withA(P.muted, focus ? 140 : 175), RectF(box.X + FS(38), box.Y, box.Width - FS(50), box.Height));
    }
    if (g_adEd)
        SetWindowPos(g_adEd, nullptr, (int)(box.X + FS(38)), (int)(box.Y + (box.Height - FS(20)) / 2), (int)(box.Width - FS(50)), (int)FS(20),
                     SWP_NOZORDER | SWP_NOACTIVATE | SWP_SHOWWINDOW);

    adPaintList(g, P, pad, W, box.GetBottom() + FS(14), H0 - FS(14), W0 - FS(9), q);
    // сообщение (запрос отправлен / ошибка) - внизу, как в окне друзей
    if (g) {
        accLock();
        std::wstring m = g_accMsg;
        bool bad = g_accMsgBad, fresh = g_accMsg[0] && GetTickCount64() - g_accMsgAt < 6000;
        accUnlock();
        if (fresh) {
            Color mc = bad ? P.bad : P.go;
            RectF bx(pad, H0 - FS(56), W, FS(40));
            fillRound(*g, Color(110, 0, 0, 0), RectF(bx.X, bx.Y + FS(3), bx.Width, bx.Height), FS(10));
            fillRound(*g, P.card, bx, FS(10));
            fillRound(*g, withA(mc, P.dark ? 46 : 34), bx, FS(10));
            strokeRound(*g, withA(mc, 170), 1.0f, bx, FS(10));
            drawTextIn(*g, m.c_str(), &fs, mc, RectF(bx.X + FS(14), bx.Y, bx.Width - FS(28), bx.Height));
        }
    }
}

static int adHitAt(REAL x, REAL y) {
    adLayout(nullptr);
    for (int i = (int)g_adHits.size() - 1; i >= 0; --i)
        if (g_adHits[i].r.Contains(x, y)) return i;
    return -1;
}
static void adClick(int act, const std::wstring& arg) {
    switch (act) {
    case AD_CLOSE: DestroyWindow(g_adWnd); return;
    case AD_PROF:
        g_miniId.clear();
        frOpenProfile(arg);
        break;
    case AD_ADD: frSendAdd(arg); break;
    case AD_ACCEPT: frSendAccept(arg); break;
    case AD_CANCEL: frSendCancel(arg); break;
    }
    if (g_adWnd) InvalidateRect(g_adWnd, nullptr, FALSE);
}

static LRESULT CALLBACK adEditProc(HWND e, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR) {
    if (msg == WM_KEYDOWN && wp == VK_RETURN) { KillTimer(g_adWnd, 5); adSearchNow(); return 0; }
    if (msg == WM_KEYDOWN && wp == VK_ESCAPE) { DestroyWindow(g_adWnd); return 0; }
    if (msg == WM_CHAR && (wp == L'\r' || wp == 27 || wp == L' ')) return 0;
    return DefSubclassProc(e, msg, wp, lp);
}

static LRESULT CALLBACK adProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    const Pal& P = pal();
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(w, &ps);
        RECT rc;
        GetClientRect(w, &rc);
        HDC mdc = CreateCompatibleDC(hdc);
        HBITMAP bmp = CreateCompatibleBitmap(hdc, rc.right, rc.bottom);
        HGDIOBJ old = SelectObject(mdc, bmp);
        {
            Graphics g(mdc);
            g.SetSmoothingMode(SmoothingModeAntiAlias);
            g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
            adLayout(&g);
        }
        BitBlt(hdc, 0, 0, rc.right, rc.bottom, mdc, 0, 0, SRCCOPY);
        SelectObject(mdc, old);
        DeleteObject(bmp);
        DeleteDC(mdc);
        EndPaint(w, &ps);
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_CTLCOLOREDIT: {
        HDC dc = (HDC)wp;
        SetTextColor(dc, RGB(P.text.GetR(), P.text.GetG(), P.text.GetB()));
        SetBkColor(dc, RGB(P.chip.GetR(), P.chip.GetG(), P.chip.GetB()));
        return (LRESULT)g_frBrush;
    }
    case WM_COMMAND:
        if (HIWORD(wp) == EN_CHANGE) {  // ищем, когда перестали печатать
            g_adScroll = 0;
            SetTimer(w, 5, 280, nullptr);
        }
        InvalidateRect(w, nullptr, FALSE);
        return 0;
    case WM_TIMER:
        if (wp == 5) { KillTimer(w, 5); adSearchNow(); return 0; }
        InvalidateRect(w, nullptr, FALSE);
        return 0;
    case WM_ACC_UPDATE:
        InvalidateRect(w, nullptr, FALSE);
        return 0;
    case WM_MOUSEMOVE: {
        int h = adHitAt((short)LOWORD(lp), (short)HIWORD(lp));
        int ha = h >= 0 ? g_adHits[h].act : 0;
        std::wstring hs = h >= 0 ? g_adHits[h].arg : L"";
        if (ha != g_adHotAct || hs != g_adHotArg) { g_adHotAct = ha; g_adHotArg = hs; InvalidateRect(w, nullptr, FALSE); }
        TRACKMOUSEEVENT t = {sizeof(t), TME_LEAVE, w, 0};
        TrackMouseEvent(&t);
        SetCursor(LoadCursorW(nullptr, (h >= 0 && ha != FA_ROW) ? IDC_HAND : IDC_ARROW));
        return 0;
    }
    case WM_MOUSELEAVE:
        if (g_adHotAct) { g_adHotAct = 0; g_adHotArg.clear(); InvalidateRect(w, nullptr, FALSE); }
        return 0;
    case WM_SETCURSOR:
        if ((HWND)wp == w && LOWORD(lp) == HTCLIENT) return TRUE;
        break;
    case WM_MOUSEWHEEL: {
        int maxS = max(0, (int)(g_adContentH - g_adViewH));
        g_adScroll = max(0, min(maxS, g_adScroll - GET_WHEEL_DELTA_WPARAM(wp) * (int)FS(40) / 120));
        InvalidateRect(w, nullptr, FALSE);
        return 0;
    }
    case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK: {
        int h = adHitAt((short)LOWORD(lp), (short)HIWORD(lp));
        if (h >= 0 && g_adHits[h].act != FA_ROW) {  // срабатывает при отпускании
            g_adPressAct = g_adHits[h].act;
            g_adPressArg = g_adHits[h].arg;
            SetCapture(w);
        } else {
            SetFocus(w);
            ReleaseCapture();
            SendMessageW(w, WM_NCLBUTTONDOWN, HTCAPTION, 0);
        }
        return 0;
    }
    case WM_LBUTTONUP: {
        int pa = g_adPressAct;
        std::wstring pg = g_adPressArg;
        g_adPressAct = 0;
        if (GetCapture() == w) ReleaseCapture();
        if (!pa) return 0;
        int h = adHitAt((short)LOWORD(lp), (short)HIWORD(lp));
        if (h >= 0 && g_adHits[h].act == pa && g_adHits[h].arg == pg) adClick(pa, pg);
        return 0;
    }
    case WM_RBUTTONUP: {  // правая кнопка по игроку - меню
        int h = adHitAt((short)LOWORD(lp), (short)HIWORD(lp));
        if (h < 0 || g_adHits[h].arg.empty() || g_adHits[h].act == AD_CLOSE) return 0;
        std::wstring id = g_adHits[h].arg;
        int rel = -1;
        accLock();
        for (auto& u : g_adRes) if (u.id == id) rel = u.rel;
        accUnlock();
        if (rel < 0) return 0;
        std::vector<PopItem> items(2);
        items[0].text = T(L"Открыть профиль");
        items[0].icon = 0xE77B;
        if (rel == 0) { items[1].text = T(L"Добавить в друзья"); items[1].icon = 0xE8FA; }
        else if (rel == 2) { items[1].text = T(L"Принять запрос"); items[1].icon = 0xE8FB; }
        else { items[1].text = T(L"Отменить запрос"); items[1].icon = 0xE711; items[1].danger = true; }
        g_adHotAct = 0;
        int c = appMenu(w, items);
        if (c == 0) adClick(AD_PROF, id);
        else if (c == 1) adClick(rel == 0 ? AD_ADD : rel == 2 ? AD_ACCEPT : AD_CANCEL, id);
        InvalidateRect(w, nullptr, FALSE);
        return 0;
    }
    case WM_CLOSE: DestroyWindow(w); return 0;
    case WM_DESTROY:
        g_adWnd = nullptr;
        g_adEd = nullptr;
        return 0;
    }
    return DefWindowProcW(w, msg, wp, lp);
}

static void frShowAdd() {
    if (g_adWnd) {
        ShowWindow(g_adWnd, SW_SHOWNORMAL);
        SetForegroundWindow(g_adWnd);
        SetFocus(g_adEd);
        return;
    }
    static bool reg = false;
    if (!reg) {
        WNDCLASSEXW wc = {};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = adProc;
        wc.hInstance = g_inst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hIcon = g_iconBig;
        wc.hIconSm = g_iconSmall;
        wc.style = CS_DROPSHADOW | CS_DBLCLKS;
        wc.lpszClassName = L"ArcSyncAddFriend_horr1zzon";
        RegisterClassExW(&wc);
        reg = true;
    }
    int ww = (int)FS(AD_W), wh = (int)FS(AD_H);
    // рядом с окном друзей: справа, если влезает, иначе слева
    RECT fr = {0, 0, 0, 0};
    if (g_frWnd) GetWindowRect(g_frWnd, &fr);
    MONITORINFO mi = {sizeof(mi)};
    GetMonitorInfoW(MonitorFromRect(&fr, MONITOR_DEFAULTTONEAREST), &mi);
    int gap = (int)FS(10);
    int x = fr.right + gap;
    if (x + ww > mi.rcWork.right) x = fr.left - gap - ww;
    if (x < mi.rcWork.left) x = max((int)mi.rcWork.left, (int)(fr.left + (fr.right - fr.left - ww) / 2));
    int y = max((int)mi.rcWork.top, min((int)fr.top, (int)mi.rcWork.bottom - wh));
    g_adWnd = CreateWindowExW(0, L"ArcSyncAddFriend_horr1zzon", T(L"Lockstep - добавить друга"), WS_POPUP, x, y, ww, wh,
                              g_frWnd, nullptr, g_inst, nullptr);
    if (!g_adWnd) return;
    dlgFrame(g_adWnd, pal());
    g_adEd = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | ES_AUTOHSCROLL | WS_TABSTOP, 0, 0, 10, 10, g_adWnd, nullptr, g_inst, nullptr);
    edMenu(g_adEd);
    SendMessageW(g_adEd, WM_SETFONT, (WPARAM)g_frFont, TRUE);
    SendMessageW(g_adEd, EM_LIMITTEXT, 20, 0);
    SetWindowSubclass(g_adEd, adEditProc, 1, 0);
    accLock();
    g_adRes.clear();
    g_adQ.clear();
    g_adBusy = false;
    accUnlock();
    g_adScroll = 0;
    g_adHotAct = 0;
    g_adHotArg.clear();
    SetTimer(g_adWnd, 1, 1000, nullptr);  // сообщения внизу гаснут сами
    adLayout(nullptr);
    ShowWindow(g_adWnd, SW_SHOWNORMAL);
    SetForegroundWindow(g_adWnd);
    SetFocus(g_adEd);
}

// ---------- окно профиля ----------
// Отдельное большое окно: баннер, аватарка, ник и страна, "сейчас играет", часы в ARC Raiders (из Steam),
// статистика Lockstep, активность за неделю, привязки. Свой профиль, друга или игрока из поиска.
static const int PF_W = 780;
static int PF_H = 720;
static HWND g_pfAboutEd;  // поле "О себе" (только пока редактируем)
static RectF g_pfAboutR;
static std::vector<FrHit> g_pfHits;
static int g_pfHotAct = 0, g_pfPressAct = 0;
static std::wstring g_pfHotArg, g_pfPressArg;
static int g_pfScroll = 0, g_pfContentH = 0;
enum { PFA_CLOSE = 200, PFA_MORE, PFA_ABOUT, PFA_ABOUT_SAVE, PFA_ABOUT_CANCEL };

static std::wstring countryName(const std::wstring& cc) {
    if (cc.size() != 2) return L"";
    typedef int(WINAPI * GeoFn)(LPCWSTR, int, LPWSTR, int);
    static GeoFn fn = (GeoFn)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "GetGeoInfoEx");
    if (fn) {
        wchar_t b[128] = {};
        if (fn(cc.c_str(), 8 /* GEO_FRIENDLYNAME */, b, 128) > 0 && b[0]) return b;
    }
    return cc;
}
static std::wstring frAgo(double unixSec) {  // "сегодня", "вчера", "5 дн. назад", дата
    if (unixSec <= 0) return L"";
    FILETIME ft;
    GetSystemTimeAsFileTime(&ft);
    ULONGLONG now = (((ULONGLONG)ft.dwHighDateTime << 32) | ft.dwLowDateTime) / 10000000ULL - 11644473600ULL;
    double days = (now - unixSec) / 86400.0;
    if (days < 1) return T(L"сегодня");
    if (days < 2) return T(L"вчера");
    wchar_t b[64];
    if (days < 31) { swprintf(b, 64, T(L"%d дн. назад"), (int)days); return b; }
    return frDate(unixSec * 1000.0);
}

static void pfLayout(Graphics* g) {
    const Pal& P = pal();
    struct Swap {
        Swap() { std::swap(g_frHits, g_pfHits); std::swap(g_frHotAct, g_pfHotAct); std::swap(g_frHotArg, g_pfHotArg); }
        ~Swap() { std::swap(g_frHits, g_pfHits); std::swap(g_frHotAct, g_pfHotAct); std::swap(g_frHotArg, g_pfHotArg); }
    } sw;
    g_frHits.clear();
    Font fNick(g_ffSemi, FS(24), g_semiStyle, UnitPixel), fb(g_ffUI, FS(13.5f), FontStyleRegular, UnitPixel),
        fs(g_ffUI, FS(12.5f), FontStyleRegular, UnitPixel), fl(g_ffSemi, FS(11.5f), g_semiStyle, UnitPixel),
        fbtn(g_ffSemi, FS(12.5f), g_semiStyle, UnitPixel), fv(g_ffSemi, FS(21), g_semiStyle, UnitPixel),
        fBig(g_ffSemi, FS(36), g_semiStyle, UnitPixel), fn(g_ffSemi, FS(14.5f), g_semiStyle, UnitPixel),
        fx(g_ffUI, FS(10.5f), FontStyleRegular, UnitPixel), fGame(g_ffSemi, FS(17), g_semiStyle, UnitPixel),
        fchip(g_ffSemi, FS(11.5f), g_semiStyle, UnitPixel);
    REAL W0 = FS(PF_W), H0 = FS(PF_H), pad = FS(28);
    REAL so = -(REAL)g_pfScroll;
    if (g) drawAppBg(*g, (int)W0, (int)H0, P);
    accLock();
    ProfData d = g_pf;
    std::vector<FrRow> fr = g_fr;
    std::wstring myAv = g_accAvatar, myNick = g_accNick;
    accUnlock();
    bool me = g_frProfId == L"me";
    FrRow st;
    std::wstring nick = d.loaded && !d.nick.empty() ? d.nick : (me ? myNick : L"");
    std::wstring av = d.loaded ? d.av : (me ? myAv : L"");
    bool isFriend = false;
    if (me) st = frMe();
    else
        for (auto& r : fr)
            if (r.id == g_frProfId) { st = r; isFriend = true; if (nick.empty()) nick = r.nick; if (av.empty()) av = r.av; }
    bool stranger = !me && d.loaded && d.rel != 3;
    Color sc = st.st ? frRowColor(P, st) : withA(P.muted, 190);
    Color tint = st.st && !stranger ? sc : P.accent;
    auto cardShadow = [&](const RectF& c, REAL r) { fillRound(*g, Color(P.dark ? 60 : 18, 0, 0, 0), RectF(c.X, c.Y + FS(3), c.Width, c.Height), r); };
    auto label = [&](REAL x, REAL y, REAL w, const wchar_t* t) {
        if (g) drawTextIn(*g, T(t), &fl, P.muted, RectF(x + FS(2), y, w, FS(18)));
    };

    // ---------- баннер
    REAL bH = FS(150);
    if (g && so + bH > 0) {
        LinearGradientBrush lg(PointF(0, so), PointF(W0, so + bH), Color(255, (BYTE)(tint.GetR() * 0.5f), (BYTE)(tint.GetG() * 0.5f), (BYTE)(tint.GetB() * 0.5f)),
                               Color(255, P.bg.GetR(), P.bg.GetG(), P.bg.GetB()));
        g->FillRectangle(&lg, RectF(0, so, W0, bH));
        auto blob = [&](REAL cx, REAL cy, REAL r, BYTE a) {
            GraphicsPath gp;
            gp.AddEllipse(cx - r, cy - r, r * 2, r * 2);
            PathGradientBrush pb(&gp);
            pb.SetCenterColor(Color(a, tint.GetR(), tint.GetG(), tint.GetB()));
            Color e(0, tint.GetR(), tint.GetG(), tint.GetB());
            int n = 1;
            pb.SetSurroundColors(&e, &n);
            g->FillPath(&pb, &gp);
        };
        blob(W0 * 0.82f, so + bH * 0.1f, W0 * 0.34f, 120);
        blob(W0 * 0.35f, so + bH * 0.95f, W0 * 0.22f, 50);
        Pen lp(Color(P.dark ? 9 : 14, 255, 255, 255), 1.0f);
        for (REAL x = -bH; x < W0; x += FS(14)) g->DrawLine(&lp, x, so + bH, x + bH, so);
        LinearGradientBrush fade(PointF(0, so + bH * 0.4f), PointF(0, so + bH + 1), Color(0, P.bg.GetR(), P.bg.GetG(), P.bg.GetB()),
                                 Color(255, P.bg.GetR(), P.bg.GetG(), P.bg.GetB()));
        g->FillRectangle(&fade, RectF(0, so + bH * 0.4f, W0, bH * 0.6f + 1));
    }

    // ---------- левая колонка: аватарка, ник, страна, статус, кнопки, о себе, привязки
    REAL LX = pad, LW = FS(252);
    REAL avS = FS(132);
    RectF avr(LX, so + bH - avS * 0.62f, avS, avS);
    REAL ly = avr.GetBottom() + FS(16);
    if (g) {
        fillRound(*g, P.bg, RectF(avr.X - FS(5), avr.Y - FS(5), avr.Width + FS(10), avr.Height + FS(10)), avS * 0.24f);
        frAvatar(*g, P, av, nick, avr, (st.st && !stranger) ? &sc : nullptr, false);
        REAL bdW = d.badges.size() * FS(28);
        drawTextFit(*g, nick.c_str(), &fNick, P.text, RectF(LX, ly, LW - bdW, FS(32)), 0);
        REAL bx = LX + min(LW - bdW, textW(*g, nick.c_str(), &fNick)) + FS(7);
        for (auto& b : d.badges) { bdDraw(*g, b.k, RectF(bx, ly + FS(4), FS(24), FS(24))); bx += FS(28); }
    }
    ly += FS(36);
    if (!d.cc.empty()) {  // страна
        if (g) {
            std::wstring cn = d.loc.empty() ? countryName(d.cc) : d.loc;
            REAL cw = min(LW, FS(36) + textW(*g, cn.c_str(), &fs) + FS(12));
            RectF cp(LX, ly, cw, FS(24));
            fillRound(*g, P.dark ? Color(30, 255, 255, 255) : Color(16, 0, 0, 0), cp, FS(12));
            RectF code(cp.X + FS(4), cp.Y + FS(4), FS(26), FS(16));
            fillRound(*g, withA(P.accent, 70), code, FS(8));
            drawTextIn(*g, d.cc.c_str(), &fx, P.text, code, 1);
            drawTextIn(*g, cn.c_str(), &fs, P.text, RectF(code.GetRight() + FS(7), cp.Y, cp.GetRight() - code.GetRight() - FS(9), cp.Height));
        }
        ly += FS(32);
    }
    if (g) {
        if (stranger) {
            const wchar_t* t = d.rel == 1 ? T(L"запрос отправлен") : d.rel == 2 ? T(L"хочет добавить вас в друзья") : T(L"не в друзьях");
            drawTextIn(*g, t, &fb, d.rel == 2 ? P.go : d.rel == 1 ? P.accent : P.muted, RectF(LX, ly, LW, FS(20)));
        } else {
            fillCircle(*g, sc, LX + FS(4.5f), ly + FS(10), FS(4));
            drawTextFit(*g, frStText(st).c_str(), &fb, sc, RectF(LX + FS(15), ly, LW - FS(15), FS(20)), 0);
            if (st.idle) drawZzz(*g, LX + FS(15) + min(LW - FS(40), textW(*g, frStText(st).c_str(), &fb)) + FS(6), ly + FS(10), FS(14), withA(P.muted, 200));
        }
        std::wstring sub;
        if ((me || stranger) && d.created > 0) sub = std::wstring(T(L"в Lockstep с ")) + frDate(d.created);
        else if (!me && d.since > 0) sub = std::wstring(T(L"в друзьях с ")) + frDate(d.since);
        drawTextIn(*g, sub.c_str(), &fs, P.muted, RectF(LX, ly + FS(22), LW, FS(18)));
    }
    ly += FS(52);
    // кнопки
    {
        RectF rb(LX, ly, LW, FS(36));
        if (me) frBtn(g, P, rb, L"Изменить ник", FA_NICK, L"", 0, &fbtn);
        else if (stranger) {
            if (d.rel == 0) frBtn(g, P, rb, L"Отправить запрос", FA_PADD, g_frProfId, 3, &fbtn);
            else if (d.rel == 2) frBtn(g, P, rb, L"Принять запрос", FA_PACCEPT, g_frProfId, 1, &fbtn);
            else { frHit(rb, FA_PCANCEL, g_frProfId); if (g) frCancelBtn(*g, P, rb, frIsHot(FA_PCANCEL, g_frProfId), &fbtn); }
        } else {
            RectF mb(LX + LW - FS(40), ly, FS(40), FS(36));
            frBtn(g, P, RectF(LX, ly, LW - FS(48), FS(36)), L"Скопировать ник", FA_COPYNICK, nick, 0, &fbtn);
            frHit(mb, PFA_MORE);
            if (g) {
                bool hot = frIsHot(PFA_MORE);
                glassCard(*g, P, mb, FS(9), (BYTE)((P.dark ? 120 : 200) + (hot ? 60 : 0)));
                for (int k = 0; k < 3; ++k) fillCircle(*g, P.text, mb.X + mb.Width / 2 - FS(6) + k * FS(6), mb.Y + mb.Height / 2, FS(1.8f));
            }
        }
        ly += FS(52);
    }
    // о себе
    bool editing = g_pfAboutEd != nullptr;
    if (d.loaded && (me || !d.about.empty())) {
        label(LX, ly, LW, L"О СЕБЕ");
        if (me && !editing) {  // "Изменить" справа от заголовка
            RectF er(LX + LW - FS(80), ly - FS(3), FS(80), FS(22));
            frHit(er, PFA_ABOUT);
            if (g) drawTextIn(*g, T(L"Изменить"), &fchip, frIsHot(PFA_ABOUT) ? P.text : P.accent, er, 2);
        }
        ly += FS(24);
        REAL ah = FS(96);
        if (!editing) {  // высота по тексту - одинаково и при рисовании, и при проверке наведения (g == nullptr),
                         // иначе зоны нажатия ниже съезжают относительно нарисованного
            bool ph = d.about.empty();
            const wchar_t* mt = ph ? T(L"Расскажите о себе: роль в отряде, когда обычно играете, ваш Discord...") : d.about.c_str();
            RectF lay(0, 0, LW - FS(28), FS(400)), bb;
            StringFormat sf;
            HDC mdc = g ? nullptr : GetDC(nullptr);
            {
                Graphics* mg = g ? g : new Graphics(mdc);
                mg->MeasureString(mt, -1, ph ? &fs : &fb, lay, &sf, &bb);
                if (!g) delete mg;
            }
            if (mdc) ReleaseDC(nullptr, mdc);
            ah = max(FS(56), bb.Height + FS(28));
        }
        RectF ac(LX, ly, LW, ah);
        g_pfAboutR = ac;
        if (me && !editing && d.about.empty()) frHit(ac, PFA_ABOUT);
        if (g) {
            glassCard(*g, P, ac, FS(14), P.dark ? 150 : 220);
            if (editing) {
                strokeRound(*g, withA(P.accent, 200), FS(1.2f), ac, FS(14));
                wchar_t cnt[16];
                swprintf(cnt, 16, L"%d/200", GetWindowTextLengthW(g_pfAboutEd));
                drawTextIn(*g, cnt, &fx, P.muted, RectF(ac.X, ac.GetBottom() - FS(22), ac.Width - FS(12), FS(18)), 2);
            } else if (d.about.empty()) {
                drawTextWrap(*g, T(L"Расскажите о себе: роль в отряде, когда обычно играете, ваш Discord..."), &fs,
                             frIsHot(PFA_ABOUT) ? P.text : withA(P.muted, 200), RectF(ac.X + FS(14), ac.Y + FS(12), ac.Width - FS(28), ac.Height - FS(16)));
            } else {
                drawTextWrap(*g, d.about.c_str(), &fb, P.text, RectF(ac.X + FS(14), ac.Y + FS(13), ac.Width - FS(28), ac.Height - FS(16)));
            }
        }
        if (g_pfAboutEd) {
            bool vis = ac.Y > 0 && ac.GetBottom() < H0;
            SetWindowPos(g_pfAboutEd, nullptr, (int)(ac.X + FS(13)), (int)(ac.Y + FS(11)), (int)(ac.Width - FS(26)), (int)(ac.Height - FS(36)),
                         SWP_NOZORDER | SWP_NOACTIVATE | (vis ? SWP_SHOWWINDOW : SWP_HIDEWINDOW));
        }
        ly += ah + FS(10);
        if (editing) {
            REAL bw = (LW - FS(8)) / 2;
            frBtn(g, P, RectF(LX, ly, bw, FS(32)), L"Отмена", PFA_ABOUT_CANCEL, L"", 0, &fbtn);
            frBtn(g, P, RectF(LX + bw + FS(8), ly, bw, FS(32)), L"Сохранить", PFA_ABOUT_SAVE, L"", 1, &fbtn);
            ly += FS(44);
        }
        ly += FS(8);
    }
    // привязки - компактно
    bool animating = false;
    if (d.loaded) {
        static const wchar_t* order[4] = {L"steam", L"discord", L"twitch", L"youtube"};
        static const wchar_t* names[4] = {L"Steam", L"Discord", L"Twitch", L"YouTube"};
        label(LX, ly, LW, L"ПРИВЯЗАННЫЕ АККАУНТЫ");
        ly += FS(24);
        int shown = 0;
        for (int i = 0; i < 4; ++i) {
            const ProfLink* l = nullptr;
            for (auto& x : d.links) if (x.p == order[i]) l = &x;
            if (!l && !me) continue;
            RectF rr(LX, ly, LW, FS(42));
            bool canOpen = l && !l->url.empty();
            int act = l ? FA_PLINK : FA_PLINKADD;
            std::wstring arg = l ? l->url : std::wstring(order[i]);
            frHit(rr, act, arg);
            bool hot = frIsHot(act, arg) && (canOpen || !l);
            float& hv = g_pfHover[i];
            float target = hot ? 1.0f : 0.0f;
            hv += (target - hv) * 0.3f;
            if (fabsf(target - hv) < 0.02f) hv = target;
            else animating = true;
            if (g) {
                glassCard(*g, P, rr, FS(11), (BYTE)((P.dark ? 140 : 210) + 50 * hv));
                if (hv > 0.01f) strokeRound(*g, withA(l ? brandColor(order[i]) : P.accent, (BYTE)(120 * hv)), 1.0f, rr, FS(11));
                drawBrand(*g, order[i], RectF(rr.X + FS(11), rr.Y + FS(10), FS(22), FS(22)), hv, l != nullptr);
                if (l) {
                    std::wstring nm = l->name.empty() ? std::wstring(names[i]) : l->name;
                    drawTextIn(*g, nm.c_str(), &fn, P.text, RectF(rr.X + FS(42), rr.Y, rr.Width - FS(70), rr.Height));
                    if (canOpen) {
                        REAL ax = rr.GetRight() - FS(20) + FS(3) * hv, ay = rr.Y + rr.Height / 2;
                        Pen ap(withA(P.text, (BYTE)(120 + 135 * hv)), FS(1.5f));
                        ap.SetStartCap(LineCapRound);
                        ap.SetEndCap(LineCapRound);
                        g->DrawLine(&ap, ax - FS(5), ay + FS(5), ax + FS(3), ay - FS(3));
                        g->DrawLine(&ap, ax - FS(2), ay - FS(3), ax + FS(3), ay - FS(3));
                        g->DrawLine(&ap, ax + FS(3), ay - FS(3), ax + FS(3), ay + FS(2));
                    }
                } else {
                    drawTextIn(*g, names[i], &fn, P.muted, RectF(rr.X + FS(42), rr.Y, FS(100), rr.Height));
                    drawTextIn(*g, T(L"Привязать"), &fchip, P.accent, RectF(rr.GetRight() - FS(100), rr.Y, FS(88), rr.Height), 2);
                }
            }
            ly += FS(48);
            ++shown;
        }
        if (shown == 0) {
            if (g) drawTextIn(*g, stranger ? T(L"Видны только друзьям") : T(L"Нет привязанных аккаунтов"), &fs, P.muted, RectF(LX + FS(2), ly, LW, FS(20)));
            ly += FS(26);
        }
    }

    // ---------- правая колонка
    REAL RX = LX + LW + FS(28), RW = W0 - pad - RX;
    REAL ry = so + bH + FS(6);
    if (d.loaded && !d.err.empty()) {
        if (g) drawTextWrap(*g, d.err.c_str(), &fb, P.bad, RectF(RX, ry, RW, FS(40)));
        ry += FS(50);
    } else if (!d.loaded) {
        if (g) drawTextIn(*g, T(L"Загрузка профиля..."), &fb, P.muted, RectF(RX, ry, RW, FS(24)));
        ry += FS(40);
    } else {
        // --- значки: крупно, с названием, описанием и датой выдачи
        if (!d.badges.empty()) {
            label(RX, ry, RW, L"ЗНАЧКИ");
            ry += FS(24);
            RectF c(RX, ry, RW, FS(16) + d.badges.size() * FS(68));
            if (g) {
                cardShadow(c, FS(16));
                glassCard(*g, P, c, FS(16), P.dark ? 170 : 230);
                Font ft(g_ffSemi, FS(15), g_semiStyle, UnitPixel), fd(g_ffUI, FS(12.5f), FontStyleRegular, UnitPixel), fw(g_ffUI, FS(11.5f), FontStyleRegular, UnitPixel);
                REAL by = c.Y + FS(8);
                for (auto& b : d.badges) {
                    bdDraw(*g, b.k, RectF(c.X + FS(16), by + FS(6), FS(56), FS(56)));
                    REAL tx = c.X + FS(88), tw = c.GetRight() - tx - FS(16);
                    drawTextIn(*g, bdTitle(b.k), &ft, P.text, RectF(tx, by + FS(8), tw, FS(20)));
                    drawTextIn(*g, bdDesc(b.k), &fd, P.muted, RectF(tx, by + FS(29), tw, FS(18)));
                    if (b.at > 0) drawTextIn(*g, (std::wstring(T(L"Выдан ")) + frDate(b.at)).c_str(), &fw, withA(P.muted, 170), RectF(tx, by + FS(47), tw, FS(16)));
                    by += FS(68);
                }
            }
            ry = c.GetBottom() + FS(14);
        }
        // --- сейчас играет
        std::wstring game = d.game;
        bool arc = d.gid == L"1808500";
        if (!stranger && st.st == 2 && game.empty()) { game = L"ARC Raiders"; arc = true; }
        if (!stranger && !game.empty()) {
            label(RX, ry, RW, L"АКТИВНОСТЬ");
            ry += FS(24);
            RectF c(RX, ry, RW, FS(84));
            if (g) {
                // состояние: 0 - в игре, 1 - в Сперанце, 2 - в рейде, 3 - играет с тобой
                bool poly = arc && st.loc == 3 && !(!me && st.same);  // Учебный полигон
                bool downed = false;  // нокаут показываем только на оверлее друзей (рамка и разбитое сердце)
                int kind = !arc ? 0 : (!me && st.same) ? 3 : st.loc >= 2 ? 2 : st.loc == 1 ? 1 : 0;
                Color gc = downed ? P.bad : poly ? P.warn : kind == 3 ? FR_GOLD : kind == 2 ? P.go : kind == 1 ? P.accent : (arc ? FR_GOLD : P.accent);
                const wchar_t* head = downed ? T(L"Нокнут!") : poly ? T(L"На учебном полигоне") : kind == 3 ? T(L"Играет с тобой") : kind == 2 ? T(L"В рейде") : kind == 1 ? T(L"В Сперанце")
                                      : arc ? T(L"В игре") : T(L"Играет");
                cardShadow(c, FS(16));
                glassCard(*g, P, c, FS(16), P.dark ? 170 : 230);
                GraphicsPath gp;
                roundPath(gp, c.X, c.Y, c.Width, c.Height, FS(16));
                {  // мягкое свечение цвета состояния слева направо, по всей ширине (без резкого края)
                    LinearGradientBrush gl(PointF(c.X - 1, 0), PointF(c.GetRight() + 1, 0), withA(gc, P.dark ? 58 : 40), withA(gc, 0));
                    Color cs[3] = {withA(gc, P.dark ? 58 : 40), withA(gc, P.dark ? 16 : 10), withA(gc, 0)};
                    REAL ps[3] = {0, 0.55f, 1};
                    gl.SetInterpolationColors(cs, ps, 3);
                    g->FillPath(&gl, &gp);
                }
                strokeRound(*g, withA(gc, 70), 1.0f, c, FS(16));
                {  // уголки "прицела", как у кнопок программы
                    Pen bp(withA(gc, 220), FS(2));
                    bp.SetStartCap(LineCapRound);
                    bp.SetEndCap(LineCapRound);
                    REAL o = FS(7), L = FS(13);
                    PointF tl[3] = {PointF(c.X + o, c.Y + o + L), PointF(c.X + o, c.Y + o), PointF(c.X + o + L, c.Y + o)};
                    PointF br[3] = {PointF(c.GetRight() - o, c.GetBottom() - o - L), PointF(c.GetRight() - o, c.GetBottom() - o),
                                    PointF(c.GetRight() - o - L, c.GetBottom() - o)};
                    g->DrawLines(&bp, tl, 3);
                    g->DrawLines(&bp, br, 3);
                }
                // значок состояния в круге с тонким кольцом
                REAL ic = FS(48), ix = c.X + FS(20), iy = c.Y + (c.Height - ic) / 2, cx = ix + ic / 2, cy = iy + ic / 2;
                fillCircle(*g, withA(gc, 40), cx, cy, ic / 2);
                {
                    Pen rp(withA(gc, 150), FS(1.5f));
                    g->DrawEllipse(&rp, ix + FS(1), iy + FS(1), ic - FS(2), ic - FS(2));
                    Pen ip(gc, FS(2));
                    ip.SetStartCap(LineCapRound);
                    ip.SetEndCap(LineCapRound);
                    if (kind == 2 || kind == 3) {  // прицел
                        REAL r = FS(9);
                        g->DrawEllipse(&ip, cx - r, cy - r, 2 * r, 2 * r);
                        g->DrawLine(&ip, cx, cy - r - FS(5), cx, cy - r + FS(3));
                        g->DrawLine(&ip, cx, cy + r - FS(3), cx, cy + r + FS(5));
                        g->DrawLine(&ip, cx - r - FS(5), cy, cx - r + FS(3), cy);
                        g->DrawLine(&ip, cx + r - FS(3), cy, cx + r + FS(5), cy);
                        fillCircle(*g, gc, cx, cy, FS(2));
                    } else if (kind == 1) {  // дом (Сперанца)
                        PointF roof[3] = {PointF(cx - FS(11), cy - FS(1)), PointF(cx, cy - FS(10)), PointF(cx + FS(11), cy - FS(1))};
                        g->DrawLines(&ip, roof, 3);
                        g->DrawRectangle(&ip, cx - FS(7.5f), cy - FS(1), FS(15), FS(11));
                        g->DrawLine(&ip, cx, cy + FS(10), cx, cy + FS(5));
                    } else {  // "в игре" - геймпад: корпус с ручками, крестовина слева, две кнопки справа
                        GraphicsPath pad;
                        REAL w2 = FS(13), h2 = FS(7.5f);
                        pad.AddArc(cx - w2, cy - h2, FS(10), FS(10), 180, 90);
                        pad.AddLine(cx - w2 + FS(5), cy - h2, cx + w2 - FS(5), cy - h2);
                        pad.AddArc(cx + w2 - FS(10), cy - h2, FS(10), FS(10), 270, 90);
                        pad.AddBezier(PointF(cx + w2, cy - h2 + FS(5)), PointF(cx + w2 + FS(1.5f), cy + FS(6)),
                                      PointF(cx + w2 + FS(1), cy + h2 + FS(3)), PointF(cx + w2 - FS(4), cy + h2 + FS(2)));
                        pad.AddBezier(PointF(cx + w2 - FS(4), cy + h2 + FS(2)), PointF(cx + FS(6), cy + h2 - FS(1)),
                                      PointF(cx + FS(4), cy + FS(3)), PointF(cx, cy + FS(3)));
                        pad.AddBezier(PointF(cx, cy + FS(3)), PointF(cx - FS(4), cy + FS(3)), PointF(cx - FS(6), cy + h2 - FS(1)),
                                      PointF(cx - w2 + FS(4), cy + h2 + FS(2)));
                        pad.AddBezier(PointF(cx - w2 + FS(4), cy + h2 + FS(2)), PointF(cx - w2 - FS(1), cy + h2 + FS(3)),
                                      PointF(cx - w2 - FS(1.5f), cy + FS(6)), PointF(cx - w2, cy - h2 + FS(5)));
                        pad.CloseFigure();
                        Pen pp(gc, FS(1.8f));
                        pp.SetLineJoin(LineJoinRound);
                        g->DrawPath(&pp, &pad);
                        Pen dp(gc, FS(1.8f));
                        dp.SetStartCap(LineCapRound);
                        dp.SetEndCap(LineCapRound);
                        REAL lx = cx - FS(6.5f), ly2 = cy - FS(1.5f);
                        g->DrawLine(&dp, lx - FS(3), ly2, lx + FS(3), ly2);
                        g->DrawLine(&dp, lx, ly2 - FS(3), lx, ly2 + FS(3));
                        fillCircle(*g, gc, cx + FS(5), cy - FS(0.5f), FS(1.6f));
                        fillCircle(*g, gc, cx + FS(8.5f), cy - FS(3.5f), FS(1.6f));
                    }
                }
                // справа: минуты в рейде крупно
                REAL rightW = 0;
                if (kind >= 2 && !poly && st.rt >= 0) {
                    wchar_t mb[16];
                    swprintf(mb, 16, L"%d", st.rt);
                    REAL nw = textW(*g, mb, &fv), uw = textW(*g, T(L"мин"), &fs);
                    REAL rx = c.GetRight() - FS(26) - nw - uw - FS(4);
                    drawTextIn(*g, mb, &fv, P.text, RectF(rx, c.Y + FS(16), nw + FS(4), FS(30)));
                    drawTextIn(*g, T(L"мин"), &fs, P.muted, RectF(rx + nw + FS(4), c.Y + FS(24), uw + FS(4), FS(20)));
                    REAL lw = textW(*g, T(L"в рейде"), &fx);
                    drawTextIn(*g, T(L"в рейде"), &fx, withA(P.muted, 220), RectF(c.GetRight() - FS(26) - lw, c.Y + FS(48), lw + FS(4), FS(16)));
                    rightW = max(nw + uw + FS(4), lw) + FS(36);
                    Pen sp(P.dark ? Color(30, 255, 255, 255) : Color(22, 0, 0, 0), 1.0f);
                    g->DrawLine(&sp, c.GetRight() - rightW, c.Y + FS(18), c.GetRight() - rightW, c.GetBottom() - FS(18));
                }
                REAL tx = ix + ic + FS(16), tw = c.GetRight() - tx - FS(16) - rightW;
                drawTextFit(*g, head, &fGame, P.text, RectF(tx, c.Y + FS(17), tw, FS(26)), 0);
                // вторая строка: точка "сейчас", игра и бездействие
                fillCircle(*g, gc, tx + FS(4), c.Y + FS(56), FS(3.5f));
                std::wstring sub = game;
                if (st.idle) sub += std::wstring(L" · ") + T(L"бездействует");
                drawTextFit(*g, sub.c_str(), &fs, P.muted, RectF(tx + FS(13), c.Y + FS(46), tw - FS(13), FS(20)), 0);
            }
            ry += FS(98);
        }
        // --- ARC Raiders из Steam: часы + уровень, возраст аккаунта, баны
        if (d.stLinked && d.arcOk != -3) {
            label(RX, ry, RW, L"ARC RAIDERS · STEAM");
            ry += FS(24);
            bool chips = d.level >= 0 || d.stCreated > 0 || d.bansOk;
            RectF c(RX, ry, RW, chips ? FS(150) : FS(104));
            if (g) {
                cardShadow(c, FS(16));
                glassCard(*g, P, c, FS(16), P.dark ? 160 : 225);
                REAL topH = FS(104);
                if (d.arcOk == 1) {
                    wchar_t b[32];
                    swprintf(b, 32, L"%d", d.arcMin / 60);
                    REAL hx = c.X + FS(22);
                    drawTextIn(*g, b, &fBig, P.text, RectF(hx, c.Y + FS(12), FS(200), FS(48)));
                    REAL bw = textW(*g, b, &fBig);
                    drawTextIn(*g, T(L"ч"), &fGame, P.muted, RectF(hx + bw + FS(5), c.Y + FS(27), FS(40), FS(24)));
                    drawTextIn(*g, T(L"в игре всего"), &fs, P.muted, RectF(hx, c.Y + FS(62), FS(200), FS(18)));
                    REAL cw = (c.Width - FS(40)) / 3;
                    Pen sep(P.dark ? Color(28, 255, 255, 255) : Color(22, 0, 0, 0), 1.0f);
                    for (int k = 1; k < 3; ++k) {
                        REAL cx = c.X + FS(20) + cw * k;
                        g->DrawLine(&sep, cx - FS(10), c.Y + FS(18), cx - FS(10), c.Y + topH - FS(16));
                        const wchar_t* lb = k == 1 ? T(L"за 2 недели") : T(L"последний запуск");
                        std::wstring v = k == 1 ? (d.arc2w > 0 ? frHours(d.arc2w) : std::wstring(T(L"не играл"))) : (d.arcLast > 0 ? frAgo(d.arcLast) : std::wstring(L"—"));
                        drawTextIn(*g, lb, &fs, P.muted, RectF(cx, c.Y + FS(26), cw - FS(14), FS(18)));
                        drawTextIn(*g, v.c_str(), &fn, P.text, RectF(cx, c.Y + FS(46), cw - FS(14), FS(22)));
                    }
                } else {
                    const wchar_t* t1 = d.arcOk == -1 ? T(L"Игровая информация скрыта в Steam")
                                        : d.arcOk == 2 ? T(L"ARC Raiders нет на этом аккаунте Steam")
                                        : d.arcOk == -2 ? T(L"Steam сейчас не ответил - попробуем еще раз через 5 минут")
                                                        : T(L"Получаем данные из Steam...");
                    const wchar_t* t2 = d.arcOk == -1 && me ? T(L"Откройте ее в настройках приватности Steam, чтобы друзья видели ваши часы") : nullptr;
                    drawBrand(*g, L"steam", RectF(c.X + FS(22), c.Y + (topH - FS(34)) / 2, FS(34), FS(34)), 0, d.arcOk != -1);
                    REAL tx = c.X + FS(72);
                    drawTextWrap(*g, t1, &fn, P.text, RectF(tx, c.Y + (t2 ? FS(22) : FS(34)), c.GetRight() - tx - FS(16), FS(40)));
                    if (t2) drawTextWrap(*g, t2, &fs, P.muted, RectF(tx, c.Y + FS(50), c.GetRight() - tx - FS(16), FS(40)));
                }
                if (chips) {  // нижняя полоса: уровень Steam, возраст аккаунта, баны
                    Pen sep(P.dark ? Color(26, 255, 255, 255) : Color(20, 0, 0, 0), 1.0f);
                    g->DrawLine(&sep, c.X + FS(16), c.Y + topH, c.GetRight() - FS(16), c.Y + topH);
                    REAL cx = c.X + FS(18), cy = c.Y + topH + FS(12);
                    auto chip = [&](const std::wstring& t, Color fg, Color bgc) {
                        REAL w = textW(*g, t.c_str(), &fchip) + FS(22);
                        if (cx + w > c.GetRight() - FS(12)) return;
                        RectF r(cx, cy, w, FS(24));
                        fillRound(*g, bgc, r, FS(12));
                        drawTextIn(*g, t.c_str(), &fchip, fg, r, 1);
                        cx += w + FS(8);
                    };
                    Color neutralBg = P.dark ? Color(30, 255, 255, 255) : Color(16, 0, 0, 0);
                    if (d.level >= 0) {
                        wchar_t b[48];
                        swprintf(b, 48, T(L"Steam ур. %d"), d.level);
                        chip(b, P.text, neutralBg);
                    }
                    if (d.stCreated > 0) {
                        FILETIME ft;
                        GetSystemTimeAsFileTime(&ft);
                        double nowS = (double)((((ULONGLONG)ft.dwHighDateTime << 32) | ft.dwLowDateTime) / 10000000ULL - 11644473600ULL);
                        int yrs = (int)((nowS - d.stCreated) / (365.25 * 86400));
                        wchar_t b[64];
                        if (yrs >= 1) swprintf(b, 64, T(L"аккаунту %d лет"), yrs);
                        else swprintf(b, 64, T(L"аккаунт моложе года"));
                        chip(b, yrs >= 1 ? P.text : FR_GOLD, yrs >= 1 ? neutralBg : withA(FR_GOLD, 40));
                    }
                    if (d.bansOk) {
                        if (!d.vac && !d.gban && !d.comm) chip(T(L"банов нет"), P.go, withA(P.go, 40));
                        else {
                            wchar_t b[96];
                            if (d.vac) swprintf(b, 96, T(L"VAC-бан: %d · %d дн. назад"), d.vac, d.banDays);
                            else if (d.gban) swprintf(b, 96, T(L"игровой бан: %d · %d дн. назад"), d.gban, d.banDays);
                            else swprintf(b, 96, T(L"бан сообщества Steam"));
                            chip(b, P.bad, withA(P.bad, 40));
                        }
                    }
                }
            }
            ry += c.Height + FS(14);
        }
        // --- статистика Lockstep: 4 карточки
        label(RX, ry, RW, L"СТАТИСТИКА LOCKSTEP");
        ry += FS(24);
        {
            struct Cell { std::wstring v, l; bool gold; };
            std::vector<Cell> cells;
            auto avgRaid = [&]() { return d.raids > 0 ? frHours(d.raidMin / d.raids) : std::wstring(L"—"); };
            if (me || stranger) {
                cells = {{std::to_wstring(d.raids), T(L"рейдов"), false}, {frHours(d.raidMin), T(L"в рейдах"), false},
                         {frHours(d.sperMin), T(L"в Сперанце"), false}, {avgRaid(), T(L"средний рейд"), false}};
            } else {
                cells = {{std::to_wstring(max(0, d.together)), T(L"рейдов вместе"), true}, {frHours(d.togetherMin), T(L"вместе в рейдах"), true},
                         {d.lastTogether > 0 ? frAgo(d.lastTogether / 1000.0) : std::wstring(L"—"), T(L"последний вместе"), true},
                         {std::to_wstring(d.raids), T(L"рейдов всего"), false}};
            }
            REAL cw = (RW - FS(30)) / 4;
            for (int i = 0; i < 4; ++i) {
                RectF cr(RX + i * (cw + FS(10)), ry, cw, FS(78));
                if (g) {
                    glassCard(*g, P, cr, FS(14), P.dark ? 150 : 220);
                    drawTextFit(*g, cells[i].v.c_str(), &fv, cells[i].gold ? frStColor(P, 2, 1) : P.text, RectF(cr.X + FS(6), cr.Y + FS(12), cr.Width - FS(12), FS(30)), 1);
                    drawTextFit(*g, cells[i].l.c_str(), &fs, P.muted, RectF(cr.X + FS(6), cr.Y + FS(46), cr.Width - FS(12), FS(18)), 1);
                }
            }
            ry += FS(92);
        }
        // --- активность за 7 дней: часы в игре по дням, итог за неделю
        {
            int tot = 0;
            for (int v : d.week) tot += v;
            label(RX, ry, RW, L"АКТИВНОСТЬ ЗА 7 ДНЕЙ");
            if (g) {
                std::wstring t = frHours(tot) + T(L" за неделю");
                drawTextIn(*g, t.c_str(), &fchip, P.text, RectF(RX, ry - FS(1), RW, FS(18)), 2);
            }
            ry += FS(24);
            RectF cr(RX, ry, RW, FS(128));
            if (g) {
                glassCard(*g, P, cr, FS(14), P.dark ? 150 : 220);
                int mx = 1;
                for (int v : d.week) mx = max(mx, v);
                static const wchar_t* dn[7] = {L"пн", L"вт", L"ср", L"чт", L"пт", L"сб", L"вс"};
                static const wchar_t* dnEn[7] = {L"Mo", L"Tu", L"We", L"Th", L"Fr", L"Sa", L"Su"};
                static const wchar_t* dnDe[7] = {L"Mo", L"Di", L"Mi", L"Do", L"Fr", L"Sa", L"So"};
                SYSTEMTIME now;
                GetLocalTime(&now);
                int today = (now.wDayOfWeek + 6) % 7;
                REAL bw = (cr.Width - FS(32)) / 7, top = cr.Y + FS(30), hMax = FS(60);
                for (int i = 0; i < 7; ++i) {
                    REAL bx = cr.X + FS(16) + i * bw;
                    REAL hgt = hMax * d.week[i] / mx;
                    if (d.week[i] > 0) hgt = max(hgt, FS(4));
                    RectF bar(bx + bw * 0.28f, top + hMax - hgt, bw * 0.44f, max(hgt, FS(3)));
                    if (d.week[i] > 0) {
                        LinearGradientBrush lb(PointF(0, bar.Y), PointF(0, bar.GetBottom() + 1), withA(P.accent, i == 6 ? 255 : 200), withA(P.accent, i == 6 ? 150 : 90));
                        GraphicsPath bp;
                        roundPath(bp, bar.X, bar.Y, bar.Width, bar.Height, FS(4));
                        g->FillPath(&lb, &bp);
                        drawTextIn(*g, frHours(d.week[i]).c_str(), &fx, P.muted, RectF(bx, bar.Y - FS(17), bw, FS(15)), 1);
                    } else fillRound(*g, withA(P.muted, 40), bar, FS(2));
                    int wd = (today - 6 + i + 14) % 7;
                    drawTextIn(*g, g_lang == 2 ? dnDe[wd] : g_lang == 1 ? dnEn[wd] : dn[wd], &fx, i == 6 ? P.text : P.muted, RectF(bx, top + hMax + FS(8), bw, FS(16)), 1);
                }
            }
            ry += FS(140);
        }
    }
    if (g && g_pfWnd) {
        if (animating) SetTimer(g_pfWnd, 3, 16, nullptr);
        else KillTimer(g_pfWnd, 3);
    }
    g_pfContentH = (int)(max(ly, ry) + FS(12) - so);
    if (g && g_pfContentH > H0) {
        REAL th = max(FS(30), H0 * H0 / g_pfContentH);
        REAL ty = (H0 - th) * g_pfScroll / (g_pfContentH - H0);
        fillRound(*g, withA(P.muted, 110), RectF(W0 - FS(8), ty, FS(4), th), FS(2));
    }
    // закрыть - поверх всего
    {
        RectF r(W0 - FS(44), FS(14), FS(30), FS(30));  // как во всех окнах программы
        frHit(r, PFA_CLOSE);
        if (g) {
            bool hot = frIsHot(PFA_CLOSE);
            if (hot) fillRound(*g, withA(P.bad, 200), r, FS(7));
            Pen x(hot ? Color(255, 255, 255, 255) : P.muted, FS(1.6f));
            x.SetStartCap(LineCapRound);
            x.SetEndCap(LineCapRound);
            REAL c = FS(5), cx = r.X + r.Width / 2, cy = r.Y + r.Height / 2;
            g->DrawLine(&x, cx - c, cy - c, cx + c, cy + c);
            g->DrawLine(&x, cx - c, cy + c, cx + c, cy - c);
        }
    }
    if (g) dlgChrome(*g, P, PF_W, PF_H, false, false);
    if (g) {
        accLock();
        std::wstring m = g_accMsg;
        bool bad = g_accMsgBad, fresh = g_accMsg[0] && GetTickCount64() - g_accMsgAt < 6000;
        accUnlock();
        if (fresh) {
            Color mc = bad ? P.bad : P.go;
            RectF bx(W0 / 2 - FS(220), H0 - FS(58), FS(440), FS(42));
            fillRound(*g, Color(110, 0, 0, 0), RectF(bx.X, bx.Y + FS(3), bx.Width, bx.Height), FS(10));
            fillRound(*g, P.card, bx, FS(10));
            fillRound(*g, withA(mc, P.dark ? 46 : 34), bx, FS(10));
            strokeRound(*g, withA(mc, 170), 1.0f, bx, FS(10));
            drawTextIn(*g, m.c_str(), &fs, mc, RectF(bx.X + FS(14), bx.Y, bx.Width - FS(28), bx.Height));
        }
    }
}

static int pfHitAt(REAL x, REAL y) {
    pfLayout(nullptr);
    for (int i = (int)g_pfHits.size() - 1; i >= 0; --i)
        if (g_pfHits[i].r.Contains(x, y)) return i;
    return -1;
}
static void pfAboutEnd() {
    if (g_pfAboutEd) DestroyWindow(g_pfAboutEd);
    g_pfAboutEd = nullptr;
    if (g_pfWnd) { SetFocus(g_pfWnd); InvalidateRect(g_pfWnd, nullptr, FALSE); }
}
static void pfAboutSave() {
    if (!g_pfAboutEd) return;
    int n = GetWindowTextLengthW(g_pfAboutEd);
    std::wstring t(n + 1, 0);
    GetWindowTextW(g_pfAboutEd, &t[0], n + 1);
    t.resize(n);
    // JSON: строки по отдельности, перенос строки - \n
    std::string body = "{\"text\":\"";
    std::wstring clean;
    for (wchar_t c : t) if (c != L'\r') clean += c;
    size_t st = 0;
    for (size_t k = 0; k <= clean.size(); ++k)
        if (k == clean.size() || clean[k] == L'\n') {
            if (st) body += "\\n";
            body += jEsc(clean.substr(st ? st : 0, k - (st ? st : 0)));
            st = k + 1;
        }
    body += "\"}";
    accLock();
    g_pf.about = clean;
    accUnlock();
    pfAboutEnd();
    accPush([body]() {
        std::string out;
        int code = apiCall(L"POST", L"/a/about", body, &out);
        JV j;
        if (code == 200 && jParseUtf8(out, j) && j[L"ok"].t) {
            accLock();
            if (g_frProfId == L"me") g_pf.about = j[L"about"].str();
            accUnlock();
            accSetMsg(L"Сохранено", false);
        } else accSetMsg(code == 0 ? L"Нет связи с сервером Lockstep" : L"Не удалось сохранить", true);
        if (g_pfWnd) PostMessageW(g_pfWnd, WM_ACC_UPDATE, 0, 0);
    });
}
static LRESULT CALLBACK pfAboutProc(HWND e, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR) {
    if (msg == WM_KEYDOWN && wp == VK_ESCAPE) { pfAboutEnd(); return 0; }
    if (msg == WM_KEYDOWN && wp == VK_RETURN && (GetKeyState(VK_CONTROL) & 0x8000)) { pfAboutSave(); return 0; }
    if (msg == WM_CHAR && (wp == 27 || ((GetKeyState(VK_CONTROL) & 0x8000) && wp == 10))) return 0;
    if (msg == WM_CHAR && wp == L'\r') {  // не больше 4 строк
        int lines = (int)SendMessageW(e, EM_GETLINECOUNT, 0, 0);
        if (lines >= 4) return 0;
    }
    return DefSubclassProc(e, msg, wp, lp);
}
static void pfAboutStart() {
    if (g_pfAboutEd || !g_pfWnd) return;
    g_pfAboutEd = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN, 0, 0, 10, 10, g_pfWnd, nullptr, g_inst, nullptr);
    edMenu(g_pfAboutEd);
    SendMessageW(g_pfAboutEd, WM_SETFONT, (WPARAM)g_frFont, TRUE);
    SendMessageW(g_pfAboutEd, EM_LIMITTEXT, 200, 0);
    SetWindowSubclass(g_pfAboutEd, pfAboutProc, 1, 0);
    accLock();
    std::wstring a = g_pf.about;
    accUnlock();
    std::wstring w;
    for (wchar_t c : a) { if (c == L'\n') w += L"\r\n"; else w += c; }
    SetWindowTextW(g_pfAboutEd, w.c_str());
    pfLayout(nullptr);  // поставить поле на место
    SetFocus(g_pfAboutEd);
    SendMessageW(g_pfAboutEd, EM_SETSEL, w.size(), w.size());
    InvalidateRect(g_pfWnd, nullptr, FALSE);
}
static void pfClick(int act, const std::wstring& arg) {
    switch (act) {
    case PFA_CLOSE: DestroyWindow(g_pfWnd); return;
    case PFA_MORE: {
        std::vector<PopItem> items(1);
        items[0].text = T(L"Удалить из друзей");
        items[0].icon = 0xE74D;
        items[0].danger = true;
        g_pfHotAct = 0;
        if (appMenu(g_pfWnd, items) == 0) {
            std::wstring nick;
            accLock();
            nick = g_pf.nick;
            accUnlock();
            frRemoveFriend(g_frProfId, nick);
        }
        break;
    }
    case FA_NICK: showProfileDialog(g_pfWnd); break;
    case PFA_ABOUT: pfAboutStart(); return;
    case PFA_ABOUT_SAVE: pfAboutSave(); return;
    case PFA_ABOUT_CANCEL: pfAboutEnd(); return;
    case FA_COPYNICK: frCopyText(arg); break;
    case FA_PLINK: if (!arg.empty()) ShellExecuteW(nullptr, L"open", arg.c_str(), nullptr, nullptr, SW_SHOWNORMAL); break;
    case FA_PLINKADD: { auto p = arg; accPush([p]() { accBrowserFlow(p, true); }); break; }
    case FA_PADD: frSendAdd(arg); break;
    case FA_PACCEPT: frSendAccept(arg); break;
    case FA_PCANCEL: frSendCancel(arg); break;
    }
    if (g_pfWnd) InvalidateRect(g_pfWnd, nullptr, FALSE);
    frRepaint();
}

static LRESULT CALLBACK pfProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(w, &ps);
        RECT rc;
        GetClientRect(w, &rc);
        HDC mdc = CreateCompatibleDC(hdc);
        HBITMAP bmp = CreateCompatibleBitmap(hdc, rc.right, rc.bottom);
        HGDIOBJ old = SelectObject(mdc, bmp);
        {
            Graphics g(mdc);
            g.SetSmoothingMode(SmoothingModeAntiAlias);
            g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
            pfLayout(&g);
        }
        BitBlt(hdc, 0, 0, rc.right, rc.bottom, mdc, 0, 0, SRCCOPY);
        SelectObject(mdc, old);
        DeleteObject(bmp);
        DeleteDC(mdc);
        EndPaint(w, &ps);
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_TIMER:
        if (wp == 4) {  // раз в 30 секунд - свежие данные (во что играет, часы)
            if (!g_frProfId.empty()) {
                std::wstring sid = g_frProfId == L"me" ? L"" : g_frProfId;
                accPush([sid]() {
                    std::string out;
                    int code = apiCall(L"POST", L"/a/profile", "{\"id\":\"" + u8(sid) + "\"}", &out);
                    ProfData d = frParseProfile(code, out);
                    accLock();
                    if (d.err.empty() && ((g_frProfId == L"me" && sid.empty()) || g_frProfId == sid)) g_pf = d;
                    accUnlock();
                    if (g_pfWnd) PostMessageW(g_pfWnd, WM_ACC_UPDATE, 0, 0);
                });
            }
            return 0;
        }
        InvalidateRect(w, nullptr, FALSE);
        return 0;
    case WM_ACC_UPDATE:
        InvalidateRect(w, nullptr, FALSE);
        return 0;
    case WM_MOUSEMOVE: {
        int h = pfHitAt((short)LOWORD(lp), (short)HIWORD(lp));
        int ha = h >= 0 ? g_pfHits[h].act : 0;
        std::wstring hs = h >= 0 ? g_pfHits[h].arg : L"";
        if (ha != g_pfHotAct || hs != g_pfHotArg) { g_pfHotAct = ha; g_pfHotArg = hs; InvalidateRect(w, nullptr, FALSE); }
        TRACKMOUSEEVENT t = {sizeof(t), TME_LEAVE, w, 0};
        TrackMouseEvent(&t);
        SetCursor(LoadCursorW(nullptr, h >= 0 ? IDC_HAND : IDC_ARROW));
        return 0;
    }
    case WM_MOUSELEAVE:
        if (g_pfHotAct) { g_pfHotAct = 0; g_pfHotArg.clear(); InvalidateRect(w, nullptr, FALSE); }
        return 0;
    case WM_SETCURSOR:
        if ((HWND)wp == w && LOWORD(lp) == HTCLIENT) return TRUE;
        break;
    case WM_CTLCOLOREDIT: {
        const Pal& P = pal();
        HDC dc = (HDC)wp;
        SetTextColor(dc, RGB(P.text.GetR(), P.text.GetG(), P.text.GetB()));
        SetBkColor(dc, RGB(P.chip.GetR(), P.chip.GetG(), P.chip.GetB()));
        return (LRESULT)g_frBrush;
    }
    case WM_COMMAND:
        if (HIWORD(wp) == EN_CHANGE) InvalidateRect(w, nullptr, FALSE);
        return 0;
    case WM_MOUSEWHEEL: {
        int maxS = max(0, (int)(g_pfContentH - FS(PF_H)));
        g_pfScroll = max(0, min(maxS, g_pfScroll - GET_WHEEL_DELTA_WPARAM(wp) * (int)FS(48) / 120));
        InvalidateRect(w, nullptr, FALSE);
        return 0;
    }
    case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK: {
        int h = pfHitAt((short)LOWORD(lp), (short)HIWORD(lp));
        if (h >= 0) {
            g_pfPressAct = g_pfHits[h].act;
            g_pfPressArg = g_pfHits[h].arg;
            SetCapture(w);
        } else {  // пустое место - тащим окно
            ReleaseCapture();
            SendMessageW(w, WM_NCLBUTTONDOWN, HTCAPTION, 0);
        }
        return 0;
    }
    case WM_LBUTTONUP: {
        int pa = g_pfPressAct;
        std::wstring pg = g_pfPressArg;
        g_pfPressAct = 0;
        if (GetCapture() == w) ReleaseCapture();
        if (!pa) return 0;
        int h = pfHitAt((short)LOWORD(lp), (short)HIWORD(lp));
        if (h >= 0 && g_pfHits[h].act == pa && g_pfHits[h].arg == pg) pfClick(pa, pg);
        return 0;
    }
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE) DestroyWindow(w);
        return 0;
    case WM_CLOSE: DestroyWindow(w); return 0;
    case WM_DESTROY:
        g_pfWnd = nullptr;
        g_pfAboutEd = nullptr;
        g_frProfId.clear();
        frRepaint();
        return 0;
    }
    return DefWindowProcW(w, msg, wp, lp);
}

// открыть (или переключить) окно профиля
static void pfShow() {
    g_pfScroll = 0;
    if (g_pfAboutEd) { DestroyWindow(g_pfAboutEd); g_pfAboutEd = nullptr; }
    if (g_pfWnd) {
        ShowWindow(g_pfWnd, SW_SHOWNORMAL);
        SetForegroundWindow(g_pfWnd);
        InvalidateRect(g_pfWnd, nullptr, FALSE);
        return;
    }
    static bool reg = false;
    if (!reg) {
        WNDCLASSEXW wc = {};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = pfProc;
        wc.hInstance = g_inst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hIcon = g_iconBig;
        wc.hIconSm = g_iconSmall;
        wc.style = CS_DROPSHADOW | CS_DBLCLKS;
        wc.lpszClassName = L"ArcSyncUserProfile_horr1zzon";
        RegisterClassExW(&wc);
        reg = true;
    }
    RECT fr = {0, 0, 0, 0};
    if (g_frWnd) GetWindowRect(g_frWnd, &fr);
    MONITORINFO mi = {sizeof(mi)};
    GetMonitorInfoW(MonitorFromRect(&fr, MONITOR_DEFAULTTONEAREST), &mi);
    PF_H = min(740, (int)((mi.rcWork.bottom - mi.rcWork.top) * 96.0 / g_frDpi) - 40);
    int ww = (int)FS(PF_W), wh = (int)FS(PF_H), gap = (int)FS(10);
    // рядом с окном друзей; если открыто окно поиска - рядом с ним
    RECT anchor = fr;
    if (g_adWnd) GetWindowRect(g_adWnd, &anchor);
    int x = anchor.right + gap;
    if (x + ww > mi.rcWork.right) x = min((LONG)fr.left, anchor.left) - gap - ww;
    if (x < mi.rcWork.left) x = mi.rcWork.left + (mi.rcWork.right - mi.rcWork.left - ww) / 2;
    int y = max((int)mi.rcWork.top, min((int)fr.top, (int)mi.rcWork.bottom - wh));
    g_pfWnd = CreateWindowExW(WS_EX_APPWINDOW, L"ArcSyncUserProfile_horr1zzon", T(L"Lockstep - профиль"), WS_POPUP | WS_MINIMIZEBOX, x, y, ww, wh, nullptr, nullptr, g_inst,  // своё окно: не закрывается и не сворачивается вместе со списком друзей
                              nullptr);
    if (!g_pfWnd) return;
    dlgFrame(g_pfWnd, pal());
    g_pfHotAct = 0;
    g_pfHotArg.clear();
    SetTimer(g_pfWnd, 1, 1000, nullptr);   // сообщения гаснут, статус обновляется
    SetTimer(g_pfWnd, 4, 30000, nullptr);  // свежие данные с сервера
    ShowWindow(g_pfWnd, SW_SHOWNORMAL);
    SetForegroundWindow(g_pfWnd);
}

