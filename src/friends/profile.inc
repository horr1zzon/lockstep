// g_dwDC / g_dwRc объявлены в core.inc (нужны раньше - в меню окна друзей)
// DirectWrite-текст со смайликами (определены в group.inc)
static REAL dwHeight(const std::wstring& t, REAL px, REAL w, bool bold);
static void dwDraw(Graphics& g, const std::wstring& t, const RectF& r, REAL px, const Color& c, bool wrap, int align, bool bold, const RectF* clip, int valign);
static std::vector<std::pair<RectF, std::wstring>> dwLinkRects(const std::wstring& t, const RectF& r, REAL px, bool wrap);  // group.inc
static void linkOpen(const std::wstring& url);
static bool g_dwLinkOn = false;  // ссылки в тексте DirectWrite подчёркиваются (пока только в комментариях профиля)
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
    accPushLoad([q, seq]() {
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
    case AD_CLOSE: waClose(g_adWnd); return;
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
    if (msg == WM_KEYDOWN && wp == VK_ESCAPE) { waClose(g_adWnd); return 0; }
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
    case WM_CLOSE: waClose(w); return 0;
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
    g_adWnd = CreateWindowExW(0, L"ArcSyncAddFriend_horr1zzon", T(L"Lockstep - добавить друга"), WS_POPUP | WS_CLIPCHILDREN, x, y, ww, wh,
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
    waIn(g_adWnd);
    ShowWindow(g_adWnd, SW_SHOWNORMAL);
    SetForegroundWindow(g_adWnd);
    SetFocus(g_adEd);
}

// ---------- окно профиля ----------
// Отдельное большое окно: баннер, аватарка, ник и страна, "сейчас играет", часы в ARC Raiders (из Steam),
// статистика Lockstep, активность за неделю, привязки. Свой профиль, друга или игрока из поиска.
static const bool PF_FIXED = true;  // 13.12: профиль постоянного размера 1200x800 DIP (3:2, как фоны), не разворачивается и не тянется
static int PF_W = 1060;  // размер по умолчанию (DIP); окно растягивается, не уже PF_MINW
static const int PF_MINW = 940, PF_MINH = 540;
static RECT g_pfRestore = {};  // размер до «развернуть»
static int PF_H = 720;
static HWND g_pfAboutEd;  // поле "О себе" (только пока редактируем)
static HWND g_pfCmEd;     // поле комментария прямо в блоке «Комментарии»
static bool g_pfCmSending = false;
static long long g_pfCmRe = 0;        // 16.12: ответ на комментарий (id), уходит с текстом, если он начинается с @ника
static std::wstring g_pfCmReNick;
static void gEmojiPanel(const RectF& anchor, HWND owner = nullptr, HWND ed = nullptr, long long reactMid = 0, bool hover = false);  // group.inc
static void emoHoverEnter(HWND owner, HWND ed, const RectF& anchor);  // group.inc: открыть панель смайликов по наведению
static void gSmileIcon(Graphics& g, const RectF& r, bool hot);
static void emoEditAttach(HWND e);
static float emoMsgK(const std::wstring& t, float px);  // emoji.inc
static float emoSwapK(float k);
static float emoCmK(const std::wstring& t, float px);
static void dwBatchBegin();          // group.inc: батч текста (один BeginDraw/EndDraw на кадр)
static void dwBatchEnd(Graphics& g);
static void pfCommentSend();
static LRESULT CALLBACK pfCmEdProc(HWND e, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR) {
    if (msg == WM_KEYDOWN && wp == VK_RETURN) { pfCommentSend(); return 0; }
    if (msg == WM_KEYDOWN && wp == VK_ESCAPE) { SetWindowTextW(e, L""); SetFocus(GetParent(e)); return 0; }
    if (msg == WM_KEYDOWN && wp == 'A' && GetKeyState(VK_CONTROL) < 0) { SendMessageW(e, EM_SETSEL, 0, -1); return 0; }
    if (msg == WM_CHAR && (wp == L'\r' || wp == 27 || wp == 1)) return 0;
    if (msg == WM_SETFOCUS || msg == WM_KILLFOCUS) InvalidateRect(GetParent(e), nullptr, FALSE);
    return DefSubclassProc(e, msg, wp, lp);
}
static ULONGLONG g_pfAboutNag = 0;  // 13.12: «Применить» при несохранённом «О себе» - блок трясётся, «Сохранить» пульсирует
static bool g_pfNagAnim = false;
static RectF g_pfAboutR;
static std::vector<FrHit> g_pfHits;
static int g_pfHotAct = 0, g_pfPressAct = 0;
static std::wstring g_pfHotArg, g_pfPressArg;
// g_pfScroll, g_pfContentH - в window.inc (нужны истории переходов)
enum { PFA_CLOSE = 200, PFA_MORE, PFA_ABOUT, PFA_ABOUT_SAVE, PFA_ABOUT_CANCEL, PFA_MAX, PFA_DM, PFA_INVITE, PFA_BANNER, PFA_EDIT, PFA_BDPICK, PFA_EDCANCEL, PFA_MIN,
       PFA_PBG, PFA_CMADD, PFA_CMEMO, PFA_CMSEND, PFA_CMDEL, PFA_PV, PFA_OPENPF, PFA_BACK, PFA_FWD, PFA_FRAME, PFA_FRMORE, PFA_BDMORE, PFA_PVOPEN, PFA_BELL, PFA_UMENU, PFA_CMREPLY, PFA_LINK, PFA_MATEPF, PFA_CMAUTHOR, PFA_ABOUT_EMOJI };
// верхняя панель профиля (16.12, по доске «Профиль» на макете): высота, плотность (0,55 x 0,95)
static const int PF_BAR_H = 44, PF_BAR_A = 133;
static RectF g_pfBellRc, g_pfChipRc;
static REAL g_pfChipNickW = 0;
// колокольчик: есть непрочитанное - жёлтый со свечением; пришло новое - несколько секунд покачивается
static bool pfBellRinging() { return g_nnRingAt && GetTickCount64() - g_nnRingAt < 3200; }
static void pfBellDraw(Graphics& g, const RectF& b, bool hot) {
    bool on = g_nn > 0, open = nfIsOpen();
    fillRound(g, open ? Color(56, 59, 130, 246) : Color(hot ? 23 : 10, 255, 255, 255), b, FS(8));
    strokeRound(g, open ? Color(255, 59, 130, 246) : Color(26, 255, 255, 255), 1.0f, b, FS(8));
    REAL cx = b.X + b.Width / 2, cy = b.Y + b.Height / 2;
    if (on) {  // мягкое жёлтое свечение под значком
        float t = (GetTickCount64() % 2600) / 2600.0f, k = pfBellRinging() ? 0.6f + 0.4f * sinf(t * 6.2832f) : 0.75f;
        GraphicsPath gp; REAL rr = FS(12);
        gp.AddEllipse(cx - rr, cy - rr, rr * 2, rr * 2);
        PathGradientBrush pg(&gp); Color c0((BYTE)(110 * k), 245, 197, 66), c1(0, 245, 197, 66); int nn = 1;
        pg.SetCenterColor(c0); pg.SetSurroundColors(&c1, &nn); g.FillPath(&pg, &gp);
    }
    GraphicsState st = g.Save();
    if (on && pfBellRinging()) {  // покачивание, затухает
        float t = (GetTickCount64() - g_nnRingAt) / 1000.0f, ang = 14.0f * expf(-t * 1.1f) * sinf(t * 11.0f);
        g.TranslateTransform(cx, b.Y + FS(6)); g.RotateTransform(ang); g.TranslateTransform(-cx, -(b.Y + FS(6)));
    }
    {   // колокольчик линией (как Tabler bell): купол, ободок, язычок
        REAL k = FS(16) / 24.0f, ox = cx - 12 * k, oy = cy - 12 * k;
        auto P = [&](REAL x, REAL y) { return PointF(ox + x * k, oy + y * k); };
        GraphicsPath gp;
        gp.AddArc(ox + 10 * k, oy + 3 * k, 4 * k, 4 * k, 180, 180);
        gp.AddBezier(P(14, 5), P(16.5f, 6), P(18, 8.3f), P(18, 11));
        gp.AddLine(P(18, 11), P(18, 14));
        gp.AddBezier(P(18, 14), P(18, 15.5f), P(19, 16.5f), P(20, 17));
        gp.AddLine(P(20, 17), P(4, 17));
        gp.AddBezier(P(4, 17), P(5, 16.5f), P(6, 15.5f), P(6, 14));
        gp.AddLine(P(6, 14), P(6, 11));
        gp.AddBezier(P(6, 11), P(6, 8.3f), P(7.5f, 6), P(10, 5));
        gp.StartFigure();
        gp.AddLine(P(9, 17), P(9, 18));
        gp.AddArc(ox + 9 * k, oy + 15 * k, 6 * k, 6 * k, 180, -180);
        gp.AddLine(P(15, 18), P(15, 17));
        Pen pn(on ? Color(255, 245, 197, 66) : Color(255, 230, 232, 236), 1.8f * k);
        pn.SetLineJoin(LineJoinRound); pn.SetStartCap(LineCapRound); pn.SetEndCap(LineCapRound);
        g.DrawPath(&pn, &gp);
    }
    g.Restore(st);
    if (on) {  // 16.12: число непрочитанных - белая цифра на красном, без обводки, в правом верхнем углу
        int n = (int)g_nn;
        wchar_t t[8]; if (n > 99) wcscpy(t, L"99+"); else swprintf(t, 8, L"%d", n);
        Font f(g_ffUI, FS(11), FontStyleBold, UnitPixel);
        RectF mb; g.MeasureString(t, -1, &f, PointF(0, 0), &mb);
        REAL h = FS(17), w = max(h, mb.Width + FS(6));  // как у Steam: крупная красная капля, видна сразу
        RectF r(b.GetRight() - w + FS(8), b.Y - FS(6), w, h);
        fillRound(g, Color(255, 232, 33, 39), r, h / 2);
        StringFormat sf; sf.SetAlignment(StringAlignmentCenter); sf.SetLineAlignment(StringAlignmentCenter);
        SolidBrush wb(Color(255, 255, 255, 255));
        g.DrawString(t, -1, &f, RectF(r.X, r.Y + FS(0.5f), r.Width, r.Height), &sf, &wb);
    }
}
static bool g_pfEdit = false;
static RectF g_pfPvBtn;  // кнопка «Настройки приватности» (откуда растёт панель)
static bool pfvIsOpen();  // свой профиль в режиме правки: кисточка у баннера, значки у ника нажимаются
// выбранное в режиме правки - только показывается, на сервер уходит по «Применить» (12.12)
static bool g_pfPBn = false, g_pfPBd[3] = {};
static std::wstring g_pfPBnK, g_pfPBnUrl, g_pfPBdK[3];
static bool g_pfPFm = false;               // рамка аватара выбрана, ещё не применена
static std::wstring g_pfPFmK, g_pfPFmUrl;
static bool g_pfPBg = false;               // фон профиля выбран, ещё не применён
static std::wstring g_pfPBgK, g_pfPBgUrl;
static int g_pfPPv[5] = {-1, -1, -1, -1, -1};  // приватность в правке: fr, ac, mt, cm, cw (-1 - без изменений)
static void pfPendReset() {
    g_pfPBn = false; g_pfPBnK.clear(); g_pfPBnUrl.clear();
    for (int i = 0; i < 3; ++i) { g_pfPBd[i] = false; g_pfPBdK[i].clear(); }
    g_pfPBg = false; g_pfPBgK.clear(); g_pfPBgUrl.clear();
    g_pfPFm = false; g_pfPFmK.clear(); g_pfPFmUrl.clear();
    for (int i = 0; i < 5; ++i) g_pfPPv[i] = -1;
}
// фон профиля: картинка «по размеру окна» (обрезается по краям), сверху светлее, снизу темнее; готовый кадр кэшируется по размеру окна
static Bitmap* g_pfBgCache = nullptr;
static std::wstring g_pfBgKey;
static void pfDrawBg(Graphics& g, Bitmap* src, const std::wstring& url, int W, int H) {
    // 13.12: фоны - широкие картинки (3:1). Растягивать их на всё окно - пиксели. Поэтому:
    // сверху картинка во всю ширину окна (почти без увеличения, чёткая), к низу она растворяется
    // в той же картинке, сильно размытой на всё окно (размытой увеличение не видно), сверху - затемнение.
    std::wstring key = url + L"|" + std::to_wstring(W) + L"x" + std::to_wstring(H);
    if (!g_pfBgCache || g_pfBgKey != key) {
        delete g_pfBgCache;
        g_pfBgCache = new Bitmap(max(1, W), max(1, H), PixelFormat32bppPARGB);
        Graphics cg(g_pfBgCache);
        REAL iw = (REAL)src->GetWidth(), ih = (REAL)src->GetHeight();
        bool full = ih / iw > 0.45f;  // 13.12: новые фоны - целые сцены 3:2, рисуются чётко на всё окно (обрезка по краям)
        if (full) {
            REAL k = max(W / iw, H / ih), dw = iw * k, dh = ih * k;
            cg.SetInterpolationMode(InterpolationModeHighQualityBicubic);
            cg.SetPixelOffsetMode(PixelOffsetModeHighQuality);
            ImageAttributes ia; ia.SetWrapMode(WrapModeTileFlipXY);
            cg.DrawImage(src, RectF((W - dw) / 2, -(dh - H) * 0.3f, dw, dh), 0, 0, iw, ih, UnitPixel, &ia);  // главное в сцене сверху: снизу режем больше
            LinearGradientBrush ov(PointF(0, -1), PointF(0, (REAL)H + 1), Color(45, 10, 11, 14), Color(190, 10, 11, 14));
            cg.FillRectangle(&ov, 0, 0, W, H);
            g_pfBgKey = key;
        } else {
        {   // 1) размытое на всё окно: уменьшить до крошечного и растянуть сглаженно
            int sw = max(8, (int)(iw / 24)), sh = max(4, (int)(ih / 24));
            Bitmap tiny(sw, sh, PixelFormat32bppPARGB);
            { Graphics tg(&tiny); tg.SetInterpolationMode(InterpolationModeHighQualityBicubic); tg.DrawImage(src, RectF(0, 0, (REAL)sw, (REAL)sh)); }
            REAL k = max(W / (REAL)sw, H / (REAL)sh);
            cg.SetInterpolationMode(InterpolationModeHighQualityBilinear);
            cg.SetPixelOffsetMode(PixelOffsetModeHighQuality);
            ImageAttributes ia; ia.SetWrapMode(WrapModeTileFlipXY);  // края без тёмной каймы
            REAL dw = sw * k, dh = sh * k;
            cg.DrawImage(&tiny, RectF((W - dw) / 2, (H - dh) / 2, dw, dh), 0, 0, (REAL)sw, (REAL)sh, UnitPixel, &ia);
        }
        {   // 2) чёткая полоса сверху во всю ширину, низ полосы плавно уходит в размытое
            int bw = W, bh = max(1, (int)(W * ih / iw));
            Bitmap band(bw, bh, PixelFormat32bppPARGB);
            {
                Graphics bg(&band);
                bg.SetInterpolationMode(InterpolationModeHighQualityBicubic);
                bg.SetPixelOffsetMode(PixelOffsetModeHighQuality);
                bg.DrawImage(src, RectF(0, 0, (REAL)bw, (REAL)bh));
            }
            BitmapData bd;
            Rect lr(0, 0, bw, bh);
            if (band.LockBits(&lr, ImageLockModeRead | ImageLockModeWrite, PixelFormat32bppPARGB, &bd) == Ok) {
                int f0 = (int)(bh * 0.45f);  // с середины полосы - растворение (premultiplied: умножаем все 4 канала)
                for (int y = f0; y < bh; ++y) {
                    double t = (double)(y - f0) / max(1, bh - f0), m = 1 - t * t * (3 - 2 * t);
                    unsigned k8 = (unsigned)lround(m * 256);
                    BYTE* row = (BYTE*)bd.Scan0 + (size_t)y * bd.Stride;
                    for (int x = 0; x < bw * 4; ++x) row[x] = (BYTE)((row[x] * k8) >> 8);
                }
                band.UnlockBits(&bd);
            }
            cg.DrawImage(&band, 0, 0, bw, bh);
        }
        LinearGradientBrush ov(PointF(0, -1), PointF(0, (REAL)H + 1), Color(70, 10, 11, 14), Color(215, 10, 11, 14));
        cg.FillRectangle(&ov, 0, 0, W, H);
        g_pfBgKey = key;
        }
    }
    g.DrawImage(g_pfBgCache, 0, 0);
}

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
static std::wstring cmTime(double ms) {  // время комментария: "14.12.2026 22:41" по часовому поясу Windows того, кто смотрит (14.12)
    if (ms <= 0) return L"";
    ULONGLONG t = (ULONGLONG)ms * 10000ULL + 116444736000000000ULL;
    FILETIME ft = {(DWORD)t, (DWORD)(t >> 32)};
    SYSTEMTIME u, st;
    FileTimeToSystemTime(&ft, &u);
    if (!SystemTimeToTzSpecificLocalTime(nullptr, &u, &st)) st = u;
    wchar_t b[32];
    swprintf(b, 32, L"%02d.%02d.%04d %02d:%02d", st.wDay, st.wMonth, st.wYear, st.wHour, st.wMinute);
    return b;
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

// раскладка «Бенто» (11.12, вариант 05 с холста): шапка, плитки 4 колонки одной ширины, окно меняет размер
static bool pfMaxed() { return g_pfRestore.right > g_pfRestore.left; }
// развёрнутое окно тянут мышью: как в Windows - после сдвига на несколько точек окно возвращается к прежнему размеру
// под курсором (в той же доле ширины) и дальше перемещается обычно
static bool g_pfDragMax = false;
static bool g_pfMoving = false;  // перетаскивание окна за пустое место (для разворота у верхнего края)
static RECT g_pfMoveStart = {};
static POINT g_pfDragPt = {};
static void pfDragRestore(HWND w) {
    POINT c; GetCursorPos(&c);
    RECT mx; GetWindowRect(w, &mx);
    RECT r = g_pfRestore;
    int rw = r.right - r.left, rh = r.bottom - r.top;
    double fx = (double)(c.x - mx.left) / max(1L, mx.right - mx.left);
    int x = c.x - (int)(fx * rw), y = c.y - min((int)(c.y - mx.top), max(1, rh / 4));
    SetRectEmpty(&g_pfRestore);
    g_pfScroll = 0;
    SetWindowPos(w, nullptr, x, y, rw, rh, SWP_NOZORDER | SWP_NOACTIVATE);
    g_pfDragMax = false;
    ReleaseCapture();
    SendMessageW(w, WM_NCLBUTTONDOWN, HTCAPTION, MAKELPARAM(c.x, c.y));
}
static void pfToggleMax() {
    if (!g_pfWnd) return;
    if (pfMaxed()) {
        RECT r = g_pfRestore;
        SetRectEmpty(&g_pfRestore);
        SetWindowPos(g_pfWnd, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOZORDER | SWP_NOACTIVATE);
    } else {
        GetWindowRect(g_pfWnd, &g_pfRestore);
        MONITORINFO mi = {sizeof(mi)};
        GetMonitorInfoW(MonitorFromWindow(g_pfWnd, MONITOR_DEFAULTTONEAREST), &mi);
        RECT w = mi.rcWork;
        SetWindowPos(g_pfWnd, nullptr, w.left, w.top, w.right - w.left, w.bottom - w.top, SWP_NOZORDER | SWP_NOACTIVATE);
    }
    g_pfScroll = 0;
    InvalidateRect(g_pfWnd, nullptr, FALSE);
}
struct FrRow;
static void grpFriendMenuDo(const FrRow& r, int code);
static std::vector<std::wstring> g_bdL[3];  // свои значки по видам: [1] выданные вручную, [2] автоматические
static bool g_bdLoaded = false;
// кисточка (кнопка «Баннер» в режиме правки): контур как у значков вкладок смайликов (Tabler brush, 24x24), под ним мягкая тёмная тень
static void pfBrushPath(GraphicsPath& p, REAL x0, REAL y0, REAL k) {
    auto P = [&](REAL x, REAL y) { return PointF(x0 + x * k, y0 + y * k); };
    p.StartFigure();  // кончик: капля из дуги
    p.AddLine(P(7, 21), P(3, 21));
    p.AddLine(P(3, 21), P(3, 17));
    p.AddArc(x0 + 3 * k, y0 + 13 * k, 8 * k, 8 * k, 180, 270);
    p.StartFigure(); p.AddBezier(P(21, 3), P(15.186f, 3.795f), P(10.273f, 7.71f), P(8.2f, 13.2f));
    p.StartFigure(); p.AddBezier(P(21, 3), P(20.205f, 8.814f), P(16.29f, 13.727f), P(10.8f, 15.8f));
    p.StartFigure(); p.AddBezier(P(10.6f, 9), P(12.543f, 9.897f), P(14.103f, 11.457f), P(15, 13.4f));
}
static void pfBrushIcon(Graphics& g, REAL cx, REAL cy, REAL s, const Color& c) {
    REAL k = s / 24, x0 = cx - s / 2, y0 = cy - s / 2;
    GraphicsPath p; pfBrushPath(p, x0, y0, k);
    for (int i = 3; i >= 1; --i) {  // ореол: несколько широких полупрозрачных обводок
        Pen sh(Color((BYTE)(i == 3 ? 45 : i == 2 ? 80 : 120), 0, 0, 0), k * (1.7f + i * 1.0f));
        sh.SetLineJoin(LineJoinRound); sh.SetStartCap(LineCapRound); sh.SetEndCap(LineCapRound);
        g.DrawPath(&sh, &p);
    }
    Pen ln(c, k * 1.7f);
    ln.SetLineJoin(LineJoinRound); ln.SetStartCap(LineCapRound); ln.SetEndCap(LineCapRound);
    g.DrawPath(&ln, &p);
}
// значки-линии правки (15.12): 1 - карандаш, 2 - замок (Tabler, 24x24), рисуются как кисточка - с тёмным ореолом
static void pfLinePath(GraphicsPath& p, int kind, REAL x0, REAL y0, REAL k) {
    auto P = [&](REAL x, REAL y) { return PointF(x0 + x * k, y0 + y * k); };
    if (kind == 1) {
        p.StartFigure();
        p.AddLine(P(4, 20), P(8, 20)); p.AddLine(P(8, 20), P(18.5f, 9.5f));
        p.AddArc(x0 + 14.5f * k - 0.414f * k, y0 + 5.5f * k - 2.414f * k, 4 * k, 4 * k, 45, -270);
        p.AddLine(P(14.5f, 5.5f), P(4, 16)); p.AddLine(P(4, 16), P(4, 20));
        p.StartFigure(); p.AddLine(P(13.5f, 6.5f), P(17.5f, 10.5f));
    } else if (kind == 3) {  // фото
        p.StartFigure(); roundPath(p, x0 + 3 * k, y0 + 3 * k, 18 * k, 18 * k, 3 * k);
        p.StartFigure(); p.AddEllipse(x0 + 14 * k, y0 + 7 * k, 2 * k, 2 * k);
        p.StartFigure(); p.AddLine(P(3, 16), P(8, 11)); p.AddBezier(P(8, 11), P(8.928f, 10.107f), P(10.072f, 10.107f), P(11, 11)); p.AddLine(P(11, 11), P(16, 16));
        p.StartFigure(); p.AddLine(P(14, 14), P(15, 13)); p.AddBezier(P(15, 13), P(15.928f, 12.107f), P(17.072f, 12.107f), P(18, 13)); p.AddLine(P(18, 13), P(21, 16));
    } else {
        p.StartFigure(); roundPath(p, x0 + 5 * k, y0 + 11 * k, 14 * k, 10 * k, 2 * k);
        p.StartFigure(); p.AddEllipse(x0 + 11 * k, y0 + 15 * k, 2 * k, 2 * k);
        p.StartFigure(); p.AddLine(P(8, 11), P(8, 7)); p.AddArc(x0 + 8 * k, y0 + 3 * k, 8 * k, 8 * k, 180, 180); p.AddLine(P(16, 7), P(16, 11));
    }
}
static void pfLineIcon(Graphics& g, int kind, REAL cx, REAL cy, REAL s, const Color& c, bool halo = true) {
    REAL k = s / 24, x0 = cx - s / 2, y0 = cy - s / 2;
    GraphicsPath p;
    if (kind == 0) pfBrushPath(p, x0, y0, k); else pfLinePath(p, kind, x0, y0, k);
    if (halo) {
        Pen sh(Color(150, 0, 0, 0), k * 4.6f);
        sh.SetLineJoin(LineJoinRound); sh.SetStartCap(LineCapRound); sh.SetEndCap(LineCapRound);
        g.DrawPath(&sh, &p);
    }
    Pen ln(c, k * 2.0f);
    ln.SetLineJoin(LineJoinRound); ln.SetStartCap(LineCapRound); ln.SetEndCap(LineCapRound);
    g.DrawPath(&ln, &p);
}
// круглая кнопка со значком-линией (кисточка у аватарки, карандаш «О себе», кисточка в плашке значка)
static void pfIcoBtn(Graphics* g, const RectF& r, int kind, int act, const std::wstring& arg = L"", REAL icon = 0) {
    frHit(r, act, arg);
    if (!g) return;
    bool hot = frIsHot(act, arg);
    if (hot) fillCircle(*g, Color(36, 255, 255, 255), r.X + r.Width / 2, r.Y + r.Height / 2, r.Width / 2);
    pfLineIcon(*g, kind, r.X + r.Width / 2, r.Y + r.Height / 2, icon > 0 ? icon : r.Width * 0.6f, Color(255, 255, 255, 255));
}
static void pfBadgeLoad(int openSlot);
static bool g_pfFrMore = false;  // в блоке «Друзья» есть «и ещё N» - справа может выехать список друзей
static bool g_pfShimmer = false;  // в кадре виден редкий значок с переливающимся кольцом - держим кадровый таймер
static void pfLayout(Graphics* g) {
    const Pal& P = pal();
    g_pfShimmer = false;
    g_pfFrMore = false;
    g_frSearchBot = 0;  // в профиле нет поля поиска над значком - подсказка не уводится вниз
    struct Swap {
        Swap() { std::swap(g_frHits, g_pfHits); std::swap(g_frHotAct, g_pfHotAct); std::swap(g_frHotArg, g_pfHotArg); }
        ~Swap() { std::swap(g_frHits, g_pfHits); std::swap(g_frHotAct, g_pfHotAct); std::swap(g_frHotArg, g_pfHotArg); }
    } sw;
    g_frHits.clear();
    Font fNick(g_ffSemi, FS(26), g_semiStyle, UnitPixel), fb(g_ffUI, FS(13.5f), FontStyleRegular, UnitPixel),
        fs(g_ffUI, FS(12.5f), FontStyleRegular, UnitPixel), fl(g_ffSemi, FS(11.5f), g_semiStyle, UnitPixel),
        fbtn(g_ffSemi, FS(12.5f), g_semiStyle, UnitPixel), fv(g_ffSemi, FS(22), g_semiStyle, UnitPixel),
        fBig(g_ffSemi, FS(38), g_semiStyle, UnitPixel), fn(g_ffSemi, FS(14), g_semiStyle, UnitPixel),
        fx(g_ffUI, FS(10.5f), FontStyleRegular, UnitPixel), fchip(g_ffSemi, FS(11.5f), g_semiStyle, UnitPixel);
    RECT crc = {0, 0, (LONG)FS(PF_W), (LONG)FS(PF_H)};
    if (g_pfWnd) GetClientRect(g_pfWnd, &crc);
    REAL W0 = (REAL)crc.right, H0 = (REAL)crc.bottom, pad = FS(28), gap = FS(16);
    if (g && g_pfUpAt) {  // назад/вперёд: страница появилась на своей прокрутке и быстро уезжает наверх
        float t = (GetTickCount64() - g_pfUpAt) / 340.0f - 0.12f;  // ~40 мс страница стоит, затем 340 мс подъём
        if (t >= 1.0f) { g_pfScroll = 0; g_pfUpAt = 0; }
        else {
            float e = t <= 0 ? 0.0f : 1.0f - powf(1.0f - t, 4.0f);  // быстрый старт, мягкая остановка
            g_pfScroll = (int)(g_pfUpFrom * (1.0f - e) + 0.5f);
            if (g_pfWnd) SetTimer(g_pfWnd, 3, 15, nullptr);
        }
    }
    REAL so = -(REAL)g_pfScroll;
    if (g) drawAppBg(*g, (int)W0, (int)H0, P);
    accLock();
    ProfData d = g_pf;
    std::vector<FrRow> fr = g_fr;
    std::wstring myAv = g_accAvatar, myNick = g_accNick, myBd = g_accBd;
    accUnlock();
    bool me = g_frProfId == L"me";
    if (!me) g_pfEdit = false;
    bool edit = me && g_pfEdit;
    FrRow st;
    std::wstring nick = d.loaded && !d.nick.empty() ? d.nick : (me ? myNick : L"");
    std::wstring av = d.loaded ? d.av : (me ? myAv : L"");
    if (me) st = frMe();
    else
        for (auto& r : fr)
            if (r.id == g_frProfId) { st = r; if (nick.empty()) nick = r.nick; if (av.empty()) av = r.av; }
    bool stranger = !me && d.loaded && d.rel != 3;
    Color sc = st.st ? frRowColor(P, st) : withA(P.muted, 190);
    // фон профиля (выдаёт админ): картинка на всё окно, снизу темнее; блоки поверх полупрозрачные
    std::wstring bgUrl = edit && g_pfPBg ? g_pfPBgUrl : d.pbgUrl;
    bool bgOn = false;
    if (!bgUrl.empty()) {
        if (Bitmap* bb = avGet(bgUrl)) {
            bgOn = true;
            if (g) pfDrawBg(*g, bb, bgUrl, (int)W0, (int)H0);
        }
    }
    REAL GX = pad, GW = W0 - pad * 2, cw = (GW - gap * 3) / 4;  // 4 колонки одной ширины
    auto tile = [&](const RectF& r) {  // стиль «Плитки»: графит сверху светлее, тонкая рамка
        if (!g) return;
        GraphicsPath tp; roundPath(tp, r.X, r.Y, r.Width, r.Height, FS(14));
        BYTE ta = bgOn ? (BYTE)(0.35f * 255) : 235;  // на фоне профиля блоки полупрозрачные (35%, схема 13.12)
        LinearGradientBrush tb(PointF(0, r.Y - 1), PointF(0, r.GetBottom() + 1), Color(ta, 28, 30, 36), Color(ta, 23, 24, 29));
        g->FillPath(&tb, &tp);
        Pen tpn(bgOn ? Color(40, 255, 255, 255) : Color(255, 40, 43, 50), 1.0f); g->DrawPath(&tpn, &tp);
        Pen thl(Color(14, 255, 255, 255), 1.0f); g->DrawLine(&thl, r.X + FS(14), r.Y + 1, r.GetRight() - FS(14), r.Y + 1);
    };
    auto label = [&](REAL x, REAL y, REAL w, const wchar_t* t) { if (g) drawTextIn(*g, T(t), &fl, P.muted, RectF(x, y, w, FS(18))); };
    auto measure = [&](const wchar_t* s, Font* f, REAL w) {
        RectF lay(0, 0, w, FS(2000)), bb;
        StringFormat sf;
        HDC mdc = g ? nullptr : GetDC(nullptr);
        Graphics* mg = g ? g : new Graphics(mdc);
        mg->MeasureString(s, -1, f, lay, &sf, &bb);
        if (!g) delete mg;
        if (mdc) ReleaseDC(nullptr, mdc);
        return bb.Height;
    };
    REAL y = so + FS(56);  // сверху место под кнопки окна
    // сетка профиля (13.12, схема из конструктора): 48 колонок по ширине окна, ряды по 10 DIP, промежуток 4
    const int GC = 48;
    REAL gg = FS(4), gcw = (GW - gg * (GC - 1)) / GC, grh = FS(10), gtop = y;
    auto cell = [&](int c, int r, int w, int h) { return RectF(GX + (c - 1) * (gcw + gg), gtop + (r - 1) * (grh + gg), w * gcw + (w - 1) * gg, h * grh + (h - 1) * gg); };
    auto hiddenTxt = [&](const RectF& r) { if (g) drawTextFit(*g, T(L"Информация недоступна"), &fs, P.muted, RectF(r.X + FS(12), r.Y + FS(40), r.Width - FS(24), r.Height - FS(56)), 1); };
    auto clipOn = [&](const RectF& r) { if (g) { GraphicsPath cp; roundPath(cp, r.X, r.Y, r.Width, r.Height, FS(14)); g->SetClip(&cp); } };
    auto clipOff = [&]() { if (g) g->ResetClip(); };
    std::vector<std::pair<RectF, int>> pvBoxes;  // блоки с приватностью - в правке поверх них выбор «кто видит»
    // ---------- ряд 1: шапка (2 колонки) + две плитки
    {
        RectF hc = cell(1, 1, 48, 24);
        tile(hc);
        std::wstring hdrBn = edit && g_pfPBn ? g_pfPBnUrl : d.bnUrl;
        if (g && hdrBn.empty() && bgOn) { SolidBrush hb(Color(110, 12, 13, 16)); GraphicsPath hp; roundPath(hp, hc.X, hc.Y, hc.Width, hc.Height, FS(14)); g->FillPath(&hb, &hp); }  // в правке - выбранный, ещё не применённый
        if (g && !hdrBn.empty()) {  // баннер: картинка по ширине шапки, слева затемнение под аватар и ник
            if (Bitmap* bb = avGet(hdrBn)) {
                GraphicsPath cp; roundPath(cp, hc.X, hc.Y, hc.Width, hc.Height, FS(18));
                g->SetClip(&cp);
                REAL iw = (REAL)bb->GetWidth(), ih = (REAL)bb->GetHeight(), k = max(hc.Width / iw, hc.Height / ih);
                g->SetInterpolationMode(InterpolationModeHighQualityBicubic);
                g->DrawImage(bb, RectF(hc.GetRight() - iw * k, hc.Y + (hc.Height - ih * k) / 2, iw * k, ih * k));
                LinearGradientBrush lg(PointF(hc.X - 1, 0), PointF(hc.GetRight() + 1, 0), Color(205, 12, 13, 16), Color(40, 12, 13, 16));
                g->FillRectangle(&lg, hc);
                LinearGradientBrush bg(PointF(0, hc.Y + hc.Height * 0.45f), PointF(0, hc.GetBottom() + 1), Color(0, 12, 13, 16), Color(150, 12, 13, 16));
                g->FillRectangle(&bg, RectF(hc.X, hc.Y + hc.Height * 0.45f, hc.Width, hc.Height * 0.55f + 1));
                g->ResetClip();
            }
        }
        std::wstring fmU = edit && g_pfPFm ? g_pfPFmUrl : d.fmUrl;  // рамка аватара (в правке - выбранная, ещё не применённая)
        bool fmOn = !fmU.empty() && avGet(fmU);
        REAL avS = FS(104);  // 13.12: в рамке аватарка того же размера, рамка вокруг
        RectF avr(hc.X + FS(28) + (frFrameSize(avS) - avS) / 2, hc.Y + max(FS(24), (hc.Height - FS(62) - avS) / 2), avS, avS);  // по центру над кнопками
        if (fmOn) { if (g) frFramed(*g, P, av, nick, avr, nullptr, false, fmU); }
        else if (g) frAvatar(*g, P, av, nick, avr, (st.st && !stranger) ? &sc : nullptr, false);
        if (edit) {  // 15.12: рамка - кисточкой справа сверху от аватарки (нажатие на саму аватарку рамку не меняет)
            REAL fo = fmOn ? (frFrameSize(avS) - avS) / 2 : 0;
            pfIcoBtn(g, RectF(avr.GetRight() + fo + FS(4), avr.Y - fo - FS(10), FS(30), FS(30)), 0, PFA_FRAME, L"", FS(19));
        }
        REAL tx = avr.X + avr.Width / 2 + frFrameSize(avS) / 2 + FS(12) + (edit ? FS(30) : 0), tw = hc.GetRight() - tx - FS(20);
        {   // ник и справа два значка: выданный вручную и автоматический (в режиме правки - места, на которые жмут)
            struct Sl { int slot; std::wstring k; };
            std::vector<Sl> sl;
            std::vector<std::wstring> shown = bdList(me ? myBd : d.bds);
            if (edit) {
                for (int s2 = 1; s2 <= 2; ++s2) {
                    if (g_bdL[s2].empty()) continue;
                    std::wstring k;
                    for (auto& x : shown) if (bdSlot(x) == s2) k = x;
                    if (g_pfPBd[s2]) k = g_pfPBdK[s2] == L"-" ? L"" : g_pfPBdK[s2];  // выбрано, ещё не применено
                    sl.push_back({s2, k});
                }
            } else for (auto& x : shown) sl.push_back({bdSlot(x), x});
            REAL bdS = FS(36), bdG = FS(10), bw = sl.empty() ? 0 : sl.size() * (bdS + bdG) + FS(4);
            // правка (15.12): каждый значок в плашке - сплошная обводка, серая полупрозрачная подложка, справа кисточка
            auto plW = [&](const Sl& x) { return x.k.empty() ? FS(46) : FS(72); };
            if (edit) { bw = FS(4); for (auto& x : sl) bw += plW(x) + FS(8); }
            REAL pdnd = (!stranger && frIsDnd(st)) ? FS(24) : 0;  // значок «не беспокоить» слева от ника
            REAL nw = 0;
            {   // ширина ника - только при смене ника или масштаба (раскладка считается на каждое движение мыши)
                static std::wstring mNick; static REAL mSize = 0, mW = 0;
                if (mNick != nick || mSize != FS(26)) {
                    RectF lay(0, 0, FS(2000), FS(60)), bb;
                    HDC mdc = g ? nullptr : GetDC(nullptr);
                    Graphics* mg = g ? g : new Graphics(mdc);
                    mg->MeasureString(nick.c_str(), -1, &fNick, lay, nullptr, &bb);
                    if (!g) delete mg;
                    if (mdc) ReleaseDC(nullptr, mdc);
                    mNick = nick; mSize = FS(26); mW = bb.Width;
                }
                nw = min(mW, max(FS(40), tw - bw - pdnd));
            }
            if (g && pdnd) drawZzz(*g, tx + FS(1), avr.Y + FS(21), FS(18), Color(255, 241, 243, 247));  // «не беспокоить» - белый Zzz слева от ника
            if (g) drawTextFit(*g, nick.c_str(), &fNick, P.text, RectF(tx + pdnd, avr.Y + FS(4), nw + FS(2), FS(34)), 0);
            REAL bx = tx + pdnd + nw + FS(8), by = avr.Y + FS(4) + FS(17) - bdS / 2;
            if (edit) bx = tx + nw + FS(14);
            for (auto& x : sl) {
                RectF r(bx, by, bdS, bdS);
                if (edit) {
                    std::wstring sa = std::to_wstring(x.slot);
                    RectF pr(bx, avr.Y + FS(4) + FS(17) - FS(22), plW(x), FS(44));
                    if (g) {
                        GraphicsPath sp; roundPath(sp, pr.X, pr.Y + FS(2), pr.Width, pr.Height, FS(12));
                        SolidBrush shb(Color(60, 0, 0, 0)); g->FillPath(&shb, &sp);
                        fillRound(*g, Color(41, 128, 133, 145), pr, FS(12));
                        fillRound(*g, Color(110, 12, 13, 16), pr, FS(12));
                        strokeRound(*g, Color(56, 255, 255, 255), 1.0f, pr, FS(12));
                    }
                    if (x.k.empty()) {  // пустое место: «+» - вся плашка
                        frHit(pr, PFA_BDPICK, sa);
                        if (g) {
                            bool hot = frIsHot(PFA_BDPICK, sa);
                            if (hot) fillRound(*g, Color(28, 255, 255, 255), pr, FS(12));
                            Pen pl(Color(255, 255, 255, 255), FS(1.8f)); pl.SetStartCap(LineCapRound); pl.SetEndCap(LineCapRound);
                            REAL cx = pr.X + pr.Width / 2, cy = pr.Y + pr.Height / 2, c = FS(6);
                            g->DrawLine(&pl, cx - c, cy, cx + c, cy); g->DrawLine(&pl, cx, cy - c, cx, cy + c);
                        }
                    } else {
                        r = RectF(pr.X + FS(4), pr.Y + FS(5), FS(34), FS(34));
                        frHit(r, FA_BADGE, x.k);  // сам значок - только подсказка
                        pfIcoBtn(g, RectF(pr.X + FS(40), pr.Y + FS(8), FS(28), FS(28)), 0, PFA_BDPICK, sa, FS(16));
                    }
                    if (g && !x.k.empty()) { bdShadow(*g, r, false); bdDraw(*g, x.k, r); }
                    bx += pr.Width + FS(8);
                    continue;
                } else frHit(r, FA_BADGE, x.k);
                if (g && !x.k.empty()) { if (!edit) bdShadow(*g, r, !hdrBn.empty()); bdDraw(*g, x.k, r); }  // мягкая тень - значок виден на любом баннере
                bx += bdS + bdG;
            }
        }
        if (edit) {  // кисточка справа вверху баннера: выбрать баннер
            RectF bb(hc.GetRight() - FS(54), hc.Y + FS(14), FS(40), FS(40));
            frHit(bb, PFA_BANNER);
            if (g) {  // прозрачная кнопка: белая кисточка с мягкой тенью, при наведении - полупрозрачный стеклянный круг
                bool hot = frIsHot(PFA_BANNER);
                if (hot) {
                    fillCircle(*g, Color(24, 255, 255, 255), bb.X + bb.Width / 2, bb.Y + bb.Height / 2, bb.Width / 2);
                    Pen rim(Color(48, 255, 255, 255), FS(1));
                    g->DrawEllipse(&rim, bb.X + FS(0.5f), bb.Y + FS(0.5f), bb.Width - FS(1), bb.Height - FS(1));
                }
                pfBrushIcon(*g, bb.X + bb.Width / 2, bb.Y + bb.Height / 2, FS(24), Color(255, 255, 255, 255));
            }
        }
        if (g) {
            if (stranger) {
                const wchar_t* t = d.rel == 1 ? T(L"запрос отправлен") : d.rel == 2 ? T(L"хочет добавить вас в друзья") : T(L"не в друзьях");
                drawTextIn(*g, t, &fb, d.rel == 2 ? P.go : d.rel == 1 ? P.accent : P.muted, RectF(tx, avr.Y + FS(44), tw, FS(20)));
            } else {
                fillCircle(*g, sc, tx + FS(4.5f), avr.Y + FS(54), FS(4));
                drawTextFit(*g, frStText(st).c_str(), &fb, sc, RectF(tx + FS(15), avr.Y + FS(44), tw - FS(15), FS(20)), 0);
            }
            REAL sy = avr.Y + FS(72);
            if (d.created > 0) { drawTextFit(*g, (std::wstring(T(L"в Lockstep с ")) + frDate(d.created)).c_str(), &fs, P.muted, RectF(tx, sy, tw, FS(18)), 0); sy += FS(18); }
            if (!me && !stranger && d.since > 0) drawTextFit(*g, (std::wstring(T(L"в друзьях с ")) + frDate(d.since)).c_str(), &fs, P.muted, RectF(tx, sy, tw, FS(18)), 0);
        }
        // кнопки внизу шапки
        RectF br(hc.X + FS(24), hc.GetBottom() - FS(24) - FS(38), hc.Width - FS(48), FS(38));
        if (me && !edit) {}  // 16.12: «Редактировать профиль» - в меню своего ника (плашка в верхней панели)
        else if (me) {  // правка: «Готово» и «О себе»; баннер - кисточкой, значки - нажатием у ника
            RectF ab(br.X, br.Y, FS(140), br.Height);  // «Применить» - зелёная, как «Сохранить» в настройках
            frHit(ab, PFA_EDIT);
            if (g) {
                premiumBtn(*g, P, ab, FS(9), 1, frIsHot(PFA_EDIT) ? 1.0f : 0.0f);
                drawTextIn(*g, T(L"Применить"), &fbtn, CARBON_TEXT, ab, 1);
            }
            frBtn(g, P, RectF(br.X + FS(148), br.Y, FS(110), br.Height), L"Отмена", PFA_EDCANCEL, L"", 0, &fbtn);
            {   // 15.12: «Фон профиля» и «Настройки приватности» - квадратные кнопки с иконками, подпись при наведении
                // 15.12: справа внизу баннера, по правому краю ряда кнопок
                RectF ib[2] = {RectF(br.GetRight() - br.Height * 2 - FS(8), br.Y, br.Height, br.Height), RectF(br.GetRight() - br.Height, br.Y, br.Height, br.Height)};
                int act[2] = {PFA_PBG, PFA_PVOPEN}, ico[2] = {3, 2};
                const wchar_t* tip[2] = {L"Фон профиля", L"Настройки приватности"};
                g_pfPvBtn = ib[1];
                for (int i = 0; i < 2; ++i) {
                    frHit(ib[i], act[i]);
                    if (!g) continue;
                    bool on = i == 1 && pfvIsOpen();
                    premiumBtn(*g, P, ib[i], FS(9), on ? 1 : 0, frIsHot(act[i]) ? 1.0f : 0.0f);
                    pfLineIcon(*g, ico[i], ib[i].X + ib[i].Width / 2, ib[i].Y + ib[i].Height / 2, FS(19), CARBON_TEXT, false);
                }
                for (int i = 0; i < 2 && g; ++i) if (frIsHot(act[i])) {  // подсказка над кнопкой (в шапке, блоки ниже её не закроют)
                    std::wstring t = T(tip[i]);
                    REAL tw = frMeasure(t, &fs) + FS(20), th = FS(28);
                    RectF tb(min(ib[i].X + ib[i].Width / 2 - tw / 2, br.GetRight() - tw), ib[i].Y - th - FS(6), tw, th);
                    fillRound(*g, Color(240, 22, 24, 30), tb, FS(8));
                    strokeRound(*g, withA(P.text, 40), 1.0f, tb, FS(8));
                    drawTextIn(*g, t.c_str(), &fs, P.text, tb, 1);
                }
            }
        }
        else if (stranger && !d.blk) {
            RectF b1(br.X, br.Y, FS(200), br.Height);
            if (d.rel == 0) frBtn(g, P, b1, L"Отправить запрос", FA_PADD, g_frProfId, 3, &fbtn);
            else if (d.rel == 2) frBtn(g, P, b1, L"Принять запрос", FA_PACCEPT, g_frProfId, 1, &fbtn);
            else { frHit(b1, FA_PCANCEL, g_frProfId); if (g) frCancelBtn(*g, P, b1, frIsHot(FA_PCANCEL, g_frProfId), &fbtn); }
        }
        if (!me) {  // чужой профиль: справа внизу баннера «Написать» (только другу) и «...» (ник, удалить, пожаловаться, заблокировать)
            REAL mw = FS(40);
            RectF mb(br.GetRight() - mw, br.Y, mw, br.Height);
            if (!stranger && !d.blk) frBtn(g, P, RectF(mb.X - FS(8) - FS(160), br.Y, FS(160), br.Height), L"Написать", PFA_DM, nick, 1, &fbtn);
            frHit(mb, PFA_MORE);
            if (g) {
                glassCard(*g, P, mb, FS(9), (BYTE)((P.dark ? 140 : 200) + (frIsHot(PFA_MORE) ? 60 : 0)));
                for (int k = 0; k < 3; ++k) fillCircle(*g, P.text, mb.X + mb.Width / 2 - FS(6) + k * FS(6), mb.Y + mb.Height / 2, FS(1.8f));
            }
            if (g && d.blk) drawTextFit(*g, T(L"Вы заблокировали этого игрока"), &fs, P.bad, RectF(br.X, br.Y, br.Width - mw - FS(16), br.Height), 0);
        }
    }
    // ---------- о себе
    bool editing = g_pfAboutEd != nullptr;
    {
        RectF ac = cell(1, 26, 25, 12);
        REAL nagT = g_pfAboutNag ? (REAL)(GetTickCount64() - g_pfAboutNag) / 1000.0f : 99.0f;
        g_pfNagAnim = editing && nagT < 1.6f;
        if (g_pfNagAnim && nagT < 0.5f) ac.X += sinf(nagT * 6.2832f * 7) * FS(7) * (1 - nagT / 0.5f);  // тряска, как при ошибке
        tile(ac);
        if (g && g_pfNagAnim && nagT < 0.5f) strokeRound(*g, withA(P.bad, (BYTE)(220 * (1 - nagT / 0.5f))), FS(1.5f), ac, FS(14));
        label(ac.X + FS(20), ac.Y + FS(16), ac.Width - FS(40), L"О СЕБЕ");
        if (edit && me && !editing) pfIcoBtn(g, RectF(ac.GetRight() - FS(12) - FS(30), ac.Y + FS(10), FS(30), FS(30)), 1, PFA_ABOUT, L"", FS(18));  // 15.12: карандаш вместо кнопки «О себе»
        REAL aw = ac.Width - FS(40);
        const wchar_t* ph = T(L"Расскажите о себе: роль в отряде, когда обычно играете, ваш Discord...");
        bool empty = d.about.empty();
        REAL th = editing ? max(FS(40), ac.Height - FS(42) - FS(56)) : ac.Height - FS(42) - FS(14);
        RectF at(ac.X + FS(20), ac.Y + FS(40), aw, th);
        g_pfAboutR = at;
        if (me && !editing && empty) frHit(ac, PFA_ABOUT);
        if (g) {
            if (editing) {
                RectF eb(at.X - FS(8), at.Y - FS(6), at.Width + FS(16), at.Height + FS(12));
                fillRound(*g, P.chip, eb, FS(10));
                strokeRound(*g, withA(P.accent, 200), FS(1.2f), eb, FS(10));
                wchar_t cnt[16];
                swprintf(cnt, 16, L"%d/200", GetWindowTextLengthW(g_pfAboutEd));
                drawTextIn(*g, cnt, &fx, P.muted, RectF(ac.X + FS(20), ac.GetBottom() - FS(20) - FS(30), FS(80), FS(30)));
            } else {
                clipOn(ac);
                if (empty) drawTextWrap(*g, me ? ph : T(L"Пока ничего не написал"), &fs, frIsHot(PFA_ABOUT) ? P.text : withA(P.muted, 200), at);
                else { float ekOld = emoSwapK(emoMsgK(d.about, FS(13.5f))); dwDraw(*g, d.about, at, FS(13.5f), P.text, true, 0, false, &ac, 0); emoSwapK(ekOld); }  // цветные смайлики, как в комментариях
                clipOff();
            }
        }
        if (g_pfAboutEd) {
            bool vis = at.Y > 0 && at.GetBottom() < H0;
            SetWindowPos(g_pfAboutEd, nullptr, (int)at.X, (int)at.Y, (int)at.Width, (int)at.Height, SWP_NOZORDER | SWP_NOACTIVATE | (vis ? SWP_SHOWWINDOW : SWP_HIDEWINDOW));
            REAL bw = FS(120), by = ac.GetBottom() - FS(14) - FS(32);
            RectF emb(ac.GetRight() - FS(20) - bw * 2 - FS(8) - FS(8) - FS(32), by, FS(32), FS(32));  // кнопка панели смайликов
            frHit(emb, PFA_ABOUT_EMOJI);
            if (g) { bool he = frIsHot(PFA_ABOUT_EMOJI); if (he) fillRound(*g, Color(255, 37, 45, 59), emb, FS(8)); gSmileIcon(*g, emb, he); }
            frBtn(g, P, RectF(ac.GetRight() - FS(20) - bw * 2 - FS(8), by, bw, FS(32)), L"Отмена", PFA_ABOUT_CANCEL, L"", 2, &fbtn);
            RectF sb(ac.GetRight() - FS(20) - bw, by, bw, FS(32));
            if (g && g_pfNagAnim) {  // пульс «Сохранить»: два расходящихся контура
                for (int k = 0; k < 2; ++k) {
                    REAL t = nagT - k * 0.55f;
                    if (t < 0 || t > 0.9f) continue;
                    REAL q = t / 0.9f, ex = FS(2) + FS(10) * q;
                    strokeRound(*g, withA(P.accent, (BYTE)(230 * (1 - q))), FS(2.2f) * (1 - q) + FS(0.6f), RectF(sb.X - ex, sb.Y - ex, sb.Width + ex * 2, sb.Height + ex * 2), FS(9) + ex);
                }
            }
            frBtn(g, P, sb, L"Сохранить", PFA_ABOUT_SAVE, L"", 1, &fbtn);
        }
    }
    // ---------- витрина значков
    {
        RectF bc = cell(27, 26, 22, 12);
        tile(bc);
        label(bc.X + FS(20), bc.Y + FS(16), bc.Width - FS(40), L"ВИТРИНА ЗНАЧКОВ");
        if (!d.badges.empty()) {  // 15.12 (при любом числе значков - решение пользователя): все значки - окно справа под списком друзей (pfbShow)
            wchar_t mb[48]; swprintf(mb, 48, T(L"все %d"), (int)d.badges.size());
            REAL lw = FS(84);
            RectF mr(bc.GetRight() - FS(14) - lw, bc.Y + FS(10), lw, FS(24));
            frHit(mr, PFA_BDMORE);
            if (g) {
                bool hm = frIsHot(PFA_BDMORE);
                if (hm) fillRound(*g, withA(P.text, 16), mr, FS(7));
                drawTextIn(*g, mb, &fx, hm ? P.text : P.muted, RectF(mr.X, mr.Y, mr.Width - FS(22), mr.Height), 2);
                drawTextIn(*g, L"\u203A", &fs, hm ? P.text : P.muted, RectF(mr.GetRight() - FS(20), mr.Y, FS(14), mr.Height), 1);
            }
        }
        {   // 13.12: без подписей - название и описание в подсказке при наведении
            if (g && d.badges.empty()) drawTextIn(*g, T(L"Значков пока нет"), &fs, P.muted, RectF(bc.X + FS(20), bc.Y + FS(46), bc.Width - FS(40), FS(20)));
            REAL n = 4, iw = (bc.Width - FS(40)) / n, is = min(FS(72), bc.Height - FS(40) - FS(16));
            for (size_t i = 0; i < d.badges.size() && i < 4; ++i) {
                REAL cx = bc.X + FS(20) + i * iw;
                RectF ib(cx + (iw - is) / 2, bc.Y + FS(40) + (bc.Height - FS(40) - FS(12) - is) / 2, is, is);  // без подложки: у значков своя форма, снизу мягкая тень
                frHit(ib, FA_BADGE, d.badges[i].k + L"|sc" + std::to_wstring(i));
                if (!g) continue;
                bdShadow(*g, ib);
                bdDraw(*g, d.badges[i].k, ib);
                if (bdRare(d.badges[i].k)) {  // редкий значок - переливающееся кольцо (фирменный перелив)
                    RectF rr(ib.X - FS(4), ib.Y - FS(4), ib.Width + FS(8), ib.Height + FS(8));
                    shimmerStroke(*g, rr, FS(12), FS(2));
                    g_pfShimmer = true;
                }
            }
        }
    }
    // ---------- статистика Lockstep (с неделей, если хватает высоты)
    {
        RectF sc2 = cell(1, 39, 25, 12);
        tile(sc2);
        label(sc2.X + FS(20), sc2.Y + FS(16), sc2.Width - FS(40), L"СТАТИСТИКА LOCKSTEP");
        if (g) {
            struct C { std::wstring v; const wchar_t* l; } cs[3] = {{std::to_wstring(d.raids), T(L"рейдов")}, {frHours(d.raidMin), T(L"в рейдах")}, {frHours(d.sperMin), T(L"в Сперанце")}};
            REAL w3 = (sc2.Width - FS(40)) / 3;
            for (int i = 0; i < 3; ++i) {
                drawTextFit(*g, cs[i].v.c_str(), &fv, P.text, RectF(sc2.X + FS(20) + i * w3, sc2.Y + FS(40), w3 - FS(8), FS(30)), 0);
                drawTextIn(*g, cs[i].l, &fs, P.muted, RectF(sc2.X + FS(20) + i * w3, sc2.Y + FS(70), w3 - FS(8), FS(18)));
            }
            REAL top = sc2.Y + FS(98), hMax = sc2.GetBottom() - FS(30) - top;
            if (hMax >= FS(20)) {
                int mx = 1;
                for (int v : d.week) mx = max(mx, v);
                static const wchar_t* dn[7] = {L"пн", L"вт", L"ср", L"чт", L"пт", L"сб", L"вс"};
                static const wchar_t* dnEn[7] = {L"Mo", L"Tu", L"We", L"Th", L"Fr", L"Sa", L"Su"};
                static const wchar_t* dnDe[7] = {L"Mo", L"Di", L"Mi", L"Do", L"Fr", L"Sa", L"So"};
                SYSTEMTIME now;
                GetLocalTime(&now);
                int today = (now.wDayOfWeek + 6) % 7;
                REAL bw = (sc2.Width - FS(40)) / 7;
                for (int i = 0; i < 7; ++i) {
                    REAL bx = sc2.X + FS(20) + i * bw;
                    REAL hgt = hMax * d.week[i] / mx;
                    if (d.week[i] > 0) hgt = max(hgt, FS(4));
                    RectF bar(bx + bw * 0.14f, top + hMax - hgt, bw * 0.72f, max(hgt, FS(3)));
                    if (d.week[i] > 0) {
                        LinearGradientBrush lb(PointF(0, bar.Y), PointF(0, bar.GetBottom() + 1), withA(P.accent, i == 6 ? 255 : 210), withA(P.accent, i == 6 ? 160 : 100));
                        GraphicsPath bp;
                        roundPath(bp, bar.X, bar.Y, bar.Width, bar.Height, FS(4));
                        g->FillPath(&lb, &bp);
                    } else fillRound(*g, withA(P.muted, 40), bar, FS(2));
                    int wd = (today - 6 + i + 14) % 7;
                    drawTextIn(*g, g_lang == 2 ? dnDe[wd] : g_lang == 1 ? dnEn[wd] : dn[wd], &fx, i == 6 ? P.text : P.muted, RectF(bx, top + hMax + FS(6), bw, FS(16)), 1);
                }
            }
        }
    }
    // ---------- вы играли вместе (друг) / за неделю (свой профиль, не друг)
    {
        RectF t4 = cell(27, 39, 11, 12);
        tile(t4);
        bool tog = !me && !stranger && d.together >= 0;
        int wk = 0;
        for (int v : d.week) wk += v;
        label(t4.X + FS(16), t4.Y + FS(16), t4.Width - FS(32), tog ? L"ВЫ ИГРАЛИ ВМЕСТЕ" : L"ЗА НЕДЕЛЮ");
        if (g) {
            Color vc = tog ? frStColor(P, 2, 1) : P.text;
            std::wstring big = tog ? std::to_wstring(d.together) : frHours(wk);
            drawTextFit(*g, big.c_str(), &fBig, vc, RectF(t4.X + FS(16), t4.Y + FS(40), t4.Width - FS(32), FS(48)), 0);
            drawTextFit(*g, tog ? T(L"рейдов вместе") : T(L"в игре за 7 дней"), &fs, P.muted, RectF(t4.X + FS(16), t4.Y + FS(90), t4.Width - FS(32), FS(18)), 0);
            std::wstring ln = tog ? frHours(d.togetherMin) + L"  ·  " + (d.lastTogether > 0 ? frAgo(d.lastTogether / 1000.0) : std::wstring(L"-"))
                                  : std::to_wstring(d.raids) + std::wstring(T(L" рейдов всего"));
            drawTextFit(*g, ln.c_str(), &fs, vc, RectF(t4.X + FS(16), t4.GetBottom() - FS(32), t4.Width - FS(32), FS(18)), 0);
        }
    }
    // ---------- частые напарники (засчитанные рейды вместе)
    {
        RectF mc = cell(38, 39, 11, 12);
        tile(mc);
        label(mc.X + FS(16), mc.Y + FS(16), mc.Width - FS(32), L"ЧАСТЫЕ НАПАРНИКИ");
        pvBoxes.push_back({mc, 2});
        if (d.hid[2]) hiddenTxt(mc);
        else if (d.loaded && d.mates.empty()) { if (g) drawTextWrap(*g, T(L"Пока не играл с другими игроками Lockstep"), &fs, P.muted, RectF(mc.X + FS(16), mc.Y + FS(42), mc.Width - FS(32), FS(60))); }
        else {
            REAL ry = mc.Y + FS(40), rhh = FS(32);
            for (size_t i = 0; i < d.mates.size() && ry + rhh <= mc.GetBottom() - FS(8); ++i, ry += rhh) {
                auto& m = d.mates[i];
                RectF rr(mc.X + FS(10), ry, mc.Width - FS(20), rhh - FS(4));
                frHit(rr, PFA_MATEPF, m.id);
                if (g) {
                    if (frIsHot(PFA_MATEPF, m.id)) fillRound(*g, withA(P.text, 16), rr, FS(8));
                    frAvatar(*g, P, m.av, m.nick, RectF(rr.X + FS(4), rr.Y + FS(2), FS(24), FS(24)), nullptr, false);
                    wchar_t nb[16]; swprintf(nb, 16, L"%d", m.n);
                    drawTextIn(*g, nb, &fchip, P.muted, RectF(rr.X, rr.Y, rr.Width - FS(6), rr.Height), 2);
                    drawTextFit(*g, m.nick.c_str(), &fn, P.text, RectF(rr.X + FS(34), rr.Y, rr.Width - FS(34) - FS(34), rr.Height), 0);
                }
            }
        }
    }
    // ---------- ARC Raiders (часы из Steam, саму площадку не называем - решение 11.12)
    {
        RectF t3 = cell(1, 52, 25, 12);
        tile(t3);
        label(t3.X + FS(20), t3.Y + FS(16), t3.Width - FS(40), L"ARC RAIDERS");
        if (g) {
            if (d.stLinked && d.arcOk == 1) {
                wchar_t b[32]; swprintf(b, 32, L"%d", d.arcMin / 60);
                drawTextIn(*g, b, &fBig, P.text, RectF(t3.X + FS(20), t3.Y + FS(40), t3.Width - FS(40), FS(48)));
                REAL bw = textW(*g, b, &fBig);
                drawTextIn(*g, T(L"ч"), &fn, P.muted, RectF(t3.X + FS(24) + bw, t3.Y + FS(60), FS(30), FS(22)));
                drawTextIn(*g, T(L"в игре всего"), &fs, P.muted, RectF(t3.X + FS(20), t3.Y + FS(90), t3.Width - FS(40), FS(18)));
                std::wstring w2 = std::wstring(T(L"за 2 недели: ")) + (d.arc2w > 0 ? frHours(d.arc2w) : std::wstring(T(L"не играл")));
                drawTextFit(*g, w2.c_str(), &fs, P.text, RectF(t3.X + FS(20), t3.GetBottom() - FS(32), t3.Width - FS(40), FS(18)), 0);
            } else {
                const wchar_t* t = d.stLinked && d.arcOk == 0 ? T(L"Загружаем...") : d.arcOk == -1 ? T(L"Игрок скрыл часы") : T(L"Нет данных");
                drawTextWrap(*g, t, &fn, P.muted, RectF(t3.X + FS(20), t3.Y + FS(48), t3.Width - FS(40), FS(60)));
            }
        }
    }
    // ---------- привязанные аккаунты: списком сверху вниз, строки полупрозрачные (30%) при фоне профиля
    bool animating = false;
    {
        RectF lc = cell(27, 52, 22, 12);
        tile(lc);
        label(lc.X + FS(20), lc.Y + FS(16), lc.Width - FS(40), L"ПРИВЯЗАННЫЕ АККАУНТЫ");
        pvBoxes.push_back({lc, 1});
        static const wchar_t* order[4] = {L"steam", L"discord", L"twitch", L"youtube"};
        static const wchar_t* names[4] = {L"Steam", L"Discord", L"Twitch", L"YouTube"};
        int shown = 0;
        if (d.hid[1]) hiddenTxt(lc);
        else {
            REAL ry = lc.Y + FS(40), rhh = FS(26), rg = FS(4);
            for (int i = 0; i < 4; ++i) {
                const ProfLink* l = nullptr;
                for (auto& x : d.links) if (x.p == order[i]) l = &x;
                if (!l && !me) continue;
                if (ry + rhh > lc.GetBottom() - FS(6)) break;
                RectF rr(lc.X + FS(16), ry, lc.Width - FS(32), rhh);
                ry += rhh + rg;
                bool canOpen = l && !l->url.empty();
                bool ytSoon = !l && std::wstring(order[i]) == L"youtube";  // привязку YouTube на сервере пока не сделали - не кликается, подпись «скоро»
                int act = l ? FA_PLINK : FA_PLINKADD;
                std::wstring arg = l ? l->url : std::wstring(order[i]);
                if (!ytSoon) frHit(rr, act, arg);
                bool hot = frIsHot(act, arg) && (canOpen || (!l && !ytSoon));
                float& hv = g_pfHover[i];
                float target = hot ? 1.0f : 0.0f;
                hv += (target - hv) * 0.3f;
                if (fabsf(target - hv) < 0.02f) hv = target; else animating = true;
                if (g) {
                    BYTE fa = (BYTE)((bgOn ? 0.30f : 1.0f) * (14 + 18 * hv));  // прозрачность строк - как в конструкторе (30%)
                    fillRound(*g, P.dark ? Color(fa, 255, 255, 255) : Color((BYTE)(10 + 10 * hv), 0, 0, 0), rr, FS(8));
                    if (bgOn) strokeRound(*g, Color((BYTE)(30 + 40 * hv), 255, 255, 255), 1.0f, rr, FS(8));
                    if (hv > 0.01f) strokeRound(*g, withA(l ? brandColor(order[i]) : P.accent, (BYTE)(120 * hv)), 1.0f, rr, FS(8));
                    drawBrand(*g, order[i], RectF(rr.X + FS(8), rr.Y + FS(4.5f), FS(17), FS(17)), hv, l != nullptr);
                    if (l) drawTextFit(*g, (l->name.empty() ? std::wstring(names[i]) : l->name).c_str(), &fs, P.text, RectF(rr.X + FS(34), rr.Y, rr.Width - FS(42), rr.Height), 0);
                    else {
                        drawTextIn(*g, names[i], &fs, P.muted, RectF(rr.X + FS(34), rr.Y, rr.Width - FS(42), rr.Height));
                        drawTextIn(*g, T(ytSoon ? L"скоро" : L"Привязать"), &fx, ytSoon ? P.muted : P.accent, RectF(rr.X, rr.Y, rr.Width - FS(10), rr.Height), 2);
                    }
                }
                ++shown;
            }
            if (shown == 0 && g) drawTextIn(*g, T(L"Нет привязанных аккаунтов"), &fs, P.muted, RectF(lc.X + FS(20), lc.Y + FS(44), lc.Width - FS(40), FS(20)));
        }
    }
    // ---------- комментарии
    {
        RectF cc = cell(1, 65, 36, 69);
        bool cmEdShown = false;
        tile(cc);
        std::wstring cl = std::wstring(T(L"КОММЕНТАРИИ"));
        if (!d.hid[3] && d.cmN > 0) cl += L"  " + std::to_wstring(d.cmN);
        if (g) drawTextIn(*g, cl.c_str(), &fl, P.muted, RectF(cc.X + FS(20), cc.Y + FS(16), cc.Width - FS(40), FS(18)));
        pvBoxes.push_back({cc, 3});
        if (d.hid[3]) hiddenTxt(cc);
        else {
            REAL ly = cc.Y + FS(46);
            if (d.cmCan) {  // поле ввода прямо в блоке, под ним справа - кнопка «Отправить»
                RectF ib(cc.X + FS(16), ly, cc.Width - FS(32), FS(40));
                if (g && !g_pfCmEd && g_pfWnd) {
                    g_pfCmEd = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_CLIPSIBLINGS | ES_AUTOHSCROLL | WS_TABSTOP, 0, 0, 10, 10, g_pfWnd, nullptr, g_inst, nullptr);
                    edMenu(g_pfCmEd);
                    SendMessageW(g_pfCmEd, WM_SETFONT, (WPARAM)g_frFont, TRUE);
                    SendMessageW(g_pfCmEd, EM_LIMITTEXT, 300, 0);
                    SendMessageW(g_pfCmEd, EM_SETCUEBANNER, TRUE, (LPARAM)T(L"Написать комментарий..."));
                    SetWindowSubclass(g_pfCmEd, pfCmEdProc, 4, 0);
                    emoEditAttach(g_pfCmEd);
                }
                RectF eb(ib.GetRight() - FS(38), ib.Y + FS(4), FS(32), FS(32));
                frHit(ib, PFA_CMADD);
                frHit(eb, PFA_CMEMO);
                int len = g_pfCmEd ? GetWindowTextLengthW(g_pfCmEd) : 0;
                RectF sb(ib.GetRight() - FS(150), ib.GetBottom() + FS(8), FS(150), FS(36));  // плитка «Отправить» + самолётик
                bool canSend = len > 0 && !g_pfCmSending;
                if (canSend) frHit(sb, PFA_CMSEND);
                if (g) {
                    bool foc = g_pfCmEd && GetFocus() == g_pfCmEd;
                    fillRound(*g, P.chip, ib, FS(10));
                    strokeRound(*g, foc ? withA(P.accent, 220) : frIsHot(PFA_CMADD) ? withA(P.accent, 140) : Color(255, 44, 47, 55), 1.0f, ib, FS(10));
                    bool he = frIsHot(PFA_CMEMO);
                    if (he) fillRound(*g, Color(255, 37, 45, 59), eb, FS(8));
                    gSmileIcon(*g, eb, he);
                    if (g_pfCmEd) {
                        cmEdShown = true;
                        bool vis = ib.Y > 0 && ib.GetBottom() < H0;
                        SetWindowPos(g_pfCmEd, nullptr, (int)(ib.X + FS(14)), (int)(ib.Y + FS(10)), (int)(ib.Width - FS(14) - FS(44)), (int)FS(27),
                                     SWP_NOZORDER | SWP_NOACTIVATE | (vis ? SWP_SHOWWINDOW : SWP_HIDEWINDOW));
                    }
                    if (len > 250) {
                        wchar_t c[16]; swprintf(c, 16, L"%d", 300 - len);
                        drawTextIn(*g, c, &fs, len >= 300 ? P.bad : P.muted, RectF(sb.X - FS(60), sb.Y, FS(52), sb.Height), 2);
                    }
                    bool hs = canSend && frIsHot(PFA_CMSEND);
                    premiumBtn(*g, P, sb, FS(9), canSend ? 1 : 0, hs ? 1.0f : 0.0f);
                    Color tc = canSend ? Color(255, 255, 255, 255) : withA(P.muted, 200);
                    const wchar_t* lb = T(L"Отправить");
                    REAL lw = textW(*g, lb, &fbtn), iw = FS(15), gap = FS(8);
                    REAL x0 = sb.X + (sb.Width - lw - gap - iw) / 2, cy = sb.Y + sb.Height / 2;
                    drawTextIn(*g, lb, &fbtn, tc, RectF(x0, sb.Y, lw + FS(2), sb.Height), 0);
                    {   // значок «отправить» (Tabler send): бумажный самолётик
                        REAL ix = x0 + lw + gap, iy = cy - iw / 2, k = iw / 24.0f;
                        Pen ap(tc, FS(1.7f)); ap.SetStartCap(LineCapRound); ap.SetEndCap(LineCapRound); ap.SetLineJoin(LineJoinRound);
                        PointF pl[5] = {PointF(ix + 10 * k, iy + 14 * k), PointF(ix + 21 * k, iy + 3 * k), PointF(ix + 14.5f * k, iy + 21 * k),
                                        PointF(ix + 10 * k, iy + 14 * k), PointF(ix + 3 * k, iy + 9.5f * k)};
                        g->DrawLines(&ap, pl, 5);
                        g->DrawLine(&ap, ix + 3 * k, iy + 9.5f * k, ix + 21 * k, iy + 3 * k);
                    }
                }
                ly += FS(40) + FS(8) + FS(36) + FS(14);
            }
            if (d.cm.empty()) { if (g) drawTextIn(*g, d.loaded ? T(L"Комментариев пока нет") : T(L"Загружаем..."), &fs, P.muted, RectF(cc.X + FS(20), ly, cc.Width - FS(40), FS(20))); }
            clipOn(cc);
            REAL tw = cc.Width - FS(32) - FS(44) - FS(30);
            if (g) dwBatchBegin();  // текст комментариев - одним BeginDraw/EndDraw (кроме строк со ссылками)
            for (auto& c : d.cm) {
                if (ly > cc.GetBottom() - FS(30)) break;
                float ekOld = emoSwapK(emoCmK(c.t, FS(12.5f)));  // смайлики: 20 в тексте, одни смайлики 24 (14.12)
                REAL th = dwHeight(c.t, FS(12.5f), tw, false);  // смайлики в комментариях цветные
                RectF row(cc.X + FS(10), ly - FS(6), cc.Width - FS(20), FS(22) + th + FS(12));
                if (!c.frm.empty()) {  // 16.12: аватарка и ник автора - переход в его профиль
                    REAL nx = cc.X + FS(18) + FS(44);
                    std::wstring ca = c.frm + L"#" + std::to_wstring(c.id);  // у каждого комментария своё: подсвечивается только он
                    frHit(RectF(cc.X + FS(18), ly, FS(34), FS(34)), PFA_CMAUTHOR, ca);
                    frHit(RectF(nx, ly - FS(1), min(frMeasure(c.nick, &fn) + FS(4), tw), FS(20)), PFA_CMAUTHOR, ca);
                }
                if (g) {
                    bool ho = !c.frm.empty() && frIsHot(PFA_CMAUTHOR, c.frm + L"#" + std::to_wstring(c.id));
                    frAvatar(*g, P, c.av, c.nick, RectF(cc.X + FS(18), ly, FS(34), FS(34)), nullptr, false);
                    REAL nx = cc.X + FS(18) + FS(44);
                    REAL nw2 = textW(*g, c.nick.c_str(), &fn);
                    drawTextFit(*g, c.nick.c_str(), &fn, ho ? Color(255, 143, 180, 255) : P.text, RectF(nx, ly - FS(1), min(nw2 + FS(2), tw), FS(20)), 0);
                    if (ho) { Pen up(Color(200, 143, 180, 255), 1.0f); g->DrawLine(&up, nx, ly + FS(18), nx + min(nw2, tw), ly + FS(18)); }
                    drawTextFit(*g, cmTime(c.at).c_str(), &fx, P.muted, RectF(nx + min(nw2, tw) + FS(10), ly + FS(1), FS(160), FS(18)), 0);
                    g_dwLinkOn = true;
                    dwDraw(*g, c.t, RectF(nx, ly + FS(21), tw, th + FS(4)), FS(12.5f), P.text, true, 0, false, &cc, 0);
                    g_dwLinkOn = false;
                }
                {   // 16.12: ссылки в комментарии нажимаются (YouTube - своим окном)
                    REAL nx = cc.X + FS(18) + FS(44);
                    for (auto& lr : dwLinkRects(c.t, RectF(nx, ly + FS(21), tw, th + FS(4)), FS(12.5f), true)) {
                        RectF hr = lr.first; if (hr.Y < cc.Y || hr.GetBottom() > cc.GetBottom()) continue;
                        frHit(hr, PFA_LINK, lr.second);
                    }
                }
                if (d.cmCan && c.frm != g_accId) {  // 16.12: ответить - стрелка слева от крестика, в поле подставляется @ник
                    RectF rb(cc.GetRight() - FS(16) - FS(26) - (c.del ? FS(30) : 0), ly, FS(26), FS(26));
                    std::wstring ida = std::to_wstring(c.id);
                    frHit(rb, PFA_CMREPLY, ida);
                    if (g) {
                        bool hr = frIsHot(PFA_CMREPLY, ida);
                        if (hr) fillRound(*g, withA(P.text, 26), rb, FS(7));
                        Pen rp(hr ? P.text : P.muted, FS(1.4f)); rp.SetStartCap(LineCapRound); rp.SetEndCap(LineCapRound); rp.SetLineJoin(LineJoinRound);
                        REAL cx = rb.X + rb.Width / 2, cy = rb.Y + rb.Height / 2;
                        PointF ar[3] = {PointF(cx - FS(1), cy - FS(5)), PointF(cx - FS(5.5f), cy - FS(1)), PointF(cx - FS(1), cy + FS(3))};
                        g->DrawLines(&rp, ar, 3);
                        GraphicsPath tp; tp.AddLine(cx - FS(5.5f), cy - FS(1), cx + FS(1), cy - FS(1));
                        tp.AddBezier(PointF(cx + FS(1), cy - FS(1)), PointF(cx + FS(4.5f), cy - FS(1)), PointF(cx + FS(5.5f), cy + FS(1.5f)), PointF(cx + FS(5.5f), cy + FS(5)));
                        g->DrawPath(&rp, &tp);
                    }
                }
                if (c.del) {  // удалить: свой комментарий или в своём профиле
                    RectF xb(cc.GetRight() - FS(16) - FS(26), ly, FS(26), FS(26));
                    std::wstring ida = std::to_wstring(c.id);
                    frHit(xb, PFA_CMDEL, ida);
                    if (g) {
                        bool hx = frIsHot(PFA_CMDEL, ida);
                        if (hx) fillRound(*g, withA(P.bad, 60), xb, FS(7));
                        Pen xp(hx ? P.bad : P.muted, FS(1.4f)); xp.SetStartCap(LineCapRound); xp.SetEndCap(LineCapRound);
                        REAL q = FS(4.5f), cx = xb.X + xb.Width / 2, cy = xb.Y + xb.Height / 2;
                        g->DrawLine(&xp, cx - q, cy - q, cx + q, cy + q); g->DrawLine(&xp, cx - q, cy + q, cx + q, cy - q);
                    }
                }
                emoSwapK(ekOld);
                ly += max(FS(34), FS(21) + th) + FS(16);
                if (g) { Pen sp(Color(bgOn ? 26 : 18, 255, 255, 255), 1.0f); g->DrawLine(&sp, cc.X + FS(18), ly - FS(8), cc.GetRight() - FS(18), ly - FS(8)); }
            }
            if (g) dwBatchEnd(*g);  // отрисовать собранный текст комментариев
            clipOff();
        }
        if (g && !cmEdShown && g_pfCmEd) ShowWindow(g_pfCmEd, SW_HIDE);
    }
    // ---------- друзья
    {
        RectF fc = cell(38, 65, 11, 25);
        tile(fc);
        std::wstring fl0 = std::wstring(T(L"ДРУЗЬЯ"));
        if (!d.hid[0] && d.frN > 0) fl0 += L"  " + std::to_wstring(d.frN);
        if (g) drawTextIn(*g, fl0.c_str(), &fl, P.muted, RectF(fc.X + FS(16), fc.Y + FS(16), fc.Width - FS(32), FS(18)));
        pvBoxes.push_back({fc, 0});
        if (d.hid[0]) hiddenTxt(fc);
        else if (d.loaded && d.fr.empty()) { if (g) drawTextIn(*g, T(L"Пока нет друзей"), &fs, P.muted, RectF(fc.X + FS(16), fc.Y + FS(44), fc.Width - FS(32), FS(20))); }
        else {
            REAL ry = fc.Y + FS(40), rhh = FS(38);
            size_t i = 0;
            for (; i < d.fr.size() && ry + rhh <= fc.GetBottom() - FS(30); ++i, ry += rhh) {
                auto& m = d.fr[i];
                RectF rr(fc.X + FS(8), ry, fc.Width - FS(16), rhh - FS(4));
                frHit(rr, PFA_OPENPF, m.id);
                if (g) {
                    if (frIsHot(PFA_OPENPF, m.id)) fillRound(*g, withA(P.text, 16), rr, FS(8));
                    RectF ar(rr.X + FS(4), rr.Y + FS(3), FS(28), FS(28));
                    frAvatar(*g, P, m.av, m.nick, ar, nullptr, false);
                    Color dc = m.st == 2 ? P.go : m.st == 3 ? P.bad : m.st == 1 ? Color(255, 59, 130, 246) : Color(255, 75, 79, 88);
                    fillCircle(*g, Color(255, 22, 23, 28), ar.GetRight() - FS(2), ar.GetBottom() - FS(2), FS(5.5f));
                    fillCircle(*g, dc, ar.GetRight() - FS(2), ar.GetBottom() - FS(2), FS(3.8f));
                    {   // 15.12: значки у ника
                        auto bl = bdList(m.bd);
                        REAL bs = FS(16), bw = bl.size() * (bs + FS(3)), mx = rr.Width - FS(44) - (bw ? bw + FS(4) : 0);
                        drawTextFit(*g, m.nick.c_str(), &fs, P.text, RectF(rr.X + FS(40), rr.Y + FS(1), mx, FS(17)), 0);
                        REAL bx = rr.X + FS(40) + min(mx, frMeasure(m.nick, &fs)) + FS(5);
                        for (auto& k : bl) { bdDraw(*g, k, RectF(bx, rr.Y + FS(1.5f), bs, bs)); bx += bs + FS(3); }
                    }
                    std::wstring sl = m.st == 2 ? T(L"в рейде") : m.st == 3 ? T(L"в сети") : m.st == 1 ? T(L"в сети") : (m.seen > 0 ? std::wstring(T(L"был ")) + frAgo(m.seen / 1000.0) : std::wstring(T(L"не в сети")));
                    drawTextFit(*g, sl.c_str(), &fx, m.st == 2 ? P.go : P.muted, RectF(rr.X + FS(40), rr.Y + FS(17), rr.Width - FS(44), FS(15)), 0);
                }
            }
            g_pfFrMore = d.frN > (int)i;
            if (d.frN > (int)i) {  // «и ещё N» - нажатие выдвигает справа список всех друзей (14.12)
                RectF mr(fc.X + FS(8), fc.GetBottom() - FS(32), fc.Width - FS(16), FS(24));
                frHit(mr, PFA_FRMORE);
                if (g) {
                    bool hm = frIsHot(PFA_FRMORE);
                    if (hm) fillRound(*g, withA(P.text, 16), mr, FS(7));
                    wchar_t mb[48]; swprintf(mb, 48, T(L"и ещё %d"), d.frN - (int)i);
                    drawTextIn(*g, mb, &fx, hm ? P.text : P.muted, RectF(mr.X + FS(8), mr.Y, mr.Width - FS(30), mr.Height));
                    drawTextIn(*g, L"\u203A", &fs, hm ? P.text : P.muted, RectF(mr.GetRight() - FS(22), mr.Y, FS(16), mr.Height), 1);
                }
            }
        }
    }
    // приватность (15.12) - отдельная панель «Настройки приватности» сверху (pfvShow), не на блоках
    y = cell(1, 65, 36, 69).GetBottom() + gap;
    if (d.loaded && !d.err.empty() && g) drawTextWrap(*g, d.err.c_str(), &fb, P.bad, RectF(GX, y, GW, FS(40)));
    if (g && g_pfWnd) {
        if (animating || g_pfNagAnim || g_pfUpAt || g_pfShimmer || (g_nn > 0 && pfBellRinging())) SetTimer(g_pfWnd, 3, 16, nullptr);
        else KillTimer(g_pfWnd, 3);
    }
    g_pfContentH = (int)(y + FS(12) - so);
    if (g && d.loaded && g_pfNavScroll >= 0) {  // назад/вперёд/обновить: вернуть прокрутку, когда страница загрузилась
        g_pfScroll = max(0, min(g_pfNavScroll, g_pfContentH - (int)H0));
        g_pfNavScroll = -1;
        if (g_pfWnd) InvalidateRect(g_pfWnd, nullptr, FALSE);
    }
    // полоса прокрутки
    if (g && g_pfContentH > H0) {
        REAL th = max(FS(40), H0 * H0 / g_pfContentH), ty = (H0 - th) * g_pfScroll / max(1.0f, (REAL)g_pfContentH - H0);
        fillRound(*g, withA(P.muted, 110), RectF(W0 - FS(8), ty, FS(4), th), FS(2));
    }
    if (!d.loaded) {  // 13.12: пока профиль грузится - окно загрузки поверх (блоки без данных не мелькают)
        g_frHits.clear();
        if (g) {
            drawAppBg(*g, (int)W0, (int)H0, P);
            REAL cx = W0 / 2, cy = H0 / 2 - FS(10), r = FS(22);
            REAL a = (REAL)(GetTickCount64() % 1100) / 1100.0f * 360.0f;
            Pen bgp(withA(P.text, 30), FS(3.2f));
            g->DrawEllipse(&bgp, cx - r, cy - r, r * 2, r * 2);
            Pen sp(P.accent, FS(3.2f)); sp.SetStartCap(LineCapRound); sp.SetEndCap(LineCapRound);
            g->DrawArc(&sp, cx - r, cy - r, r * 2, r * 2, a, 100.0f);
            drawTextIn(*g, T(L"Загрузка профиля"), &fb, P.text, RectF(0, cy + r + FS(14), W0, FS(24)), 1);
            if (g_pfWnd) SetTimer(g_pfWnd, 3, 16, nullptr);
        }
    }
    // верхняя панель окна (16.12, по макету): полупрозрачная полоса во всю ширину поверх профиля (он листается под ней);
    // слева назад/вперёд и подпись, справа колокольчик уведомлений и «свернуть» / «закрыть» как в Windows.
    // Профиль постоянного размера (PF_FIXED), поэтому «развернуть» нет.
    {
        REAL BH = FS(PF_BAR_H), BW = FS(46);
        RectF r(W0 - BW, 0, BW, BH), n(W0 - BW * 2, 0, BW, BH);
        // плашка своего ника (16.12): аватарка 18, ник, стрелка; нажатие - меню (usermenu.inc). Слева от неё колокольчик 24
        std::wstring myNick, myAv; accLock(); myNick = g_accNick; myAv = g_accAvatar; accUnlock();
        Font fchip(g_ffUI, FS(13.5f), FontStyleBold, UnitPixel);
        REAL nickW = 0;
        if (g && !myNick.empty()) { RectF mb; g->MeasureString(myNick.c_str(), -1, &fchip, PointF(0, 0), &mb); nickW = mb.Width; g_pfChipNickW = nickW; } else nickW = g_pfChipNickW;
        REAL chipW = myNick.empty() ? 0 : min(FS(190), max(FS(104), FS(3 + 22 + 8) + nickW + FS(8 + 10 + 10)));
        RectF chip(W0 - BW * 2 - FS(8) - chipW, (BH - FS(28)) / 2, chipW, FS(28));
        RectF bell((chipW > 0 ? chip.X - FS(8) : W0 - BW * 2 - FS(8)) - FS(28), (BH - FS(28)) / 2, FS(28), FS(28));
        g_pfBellRc = bell; g_pfChipRc = chip;
        frHit(r, PFA_CLOSE);
        frHit(n, PFA_MIN);
        frHit(bell, PFA_BELL);
        if (chipW > 0) frHit(chip, PFA_UMENU);
        if (g) {
            SolidBrush bb(Color(PF_BAR_A, 13, 14, 18)); g->FillRectangle(&bb, RectF(0, 0, W0, BH));
            SolidBrush ln(Color(19, 255, 255, 255)); g->FillRectangle(&ln, RectF(0, BH - 1, W0, 1));
        }
        REAL lx = FS(10);
        if (!g_pfBack.empty() || !g_pfFwd.empty()) {  // назад / вперёд, как в браузере
            for (int k = 0; k < 2; ++k) {
                bool on = k == 0 ? !g_pfBack.empty() : !g_pfFwd.empty();
                RectF b(lx, (BH - FS(30)) / 2, FS(30), FS(30));
                lx += FS(32);
                if (on) frHit(b, k == 0 ? PFA_BACK : PFA_FWD);
                if (!g) continue;
                bool bh = on && frIsHot(k == 0 ? PFA_BACK : PFA_FWD);
                if (bh) fillRound(*g, withA(P.text, 30), b, FS(7));
                Pen q(bh ? P.text : withA(P.muted, on ? 255 : 90), FS(1.6f));
                q.SetStartCap(LineCapRound); q.SetEndCap(LineCapRound); q.SetLineJoin(LineJoinRound);
                REAL cx = b.X + b.Width / 2, cy = b.Y + b.Height / 2, a = FS(5), dx = k == 0 ? -1.0f : 1.0f;
                g->DrawLine(&q, cx - a * dx, cy, cx + a * dx, cy);
                g->DrawLine(&q, cx + a * dx, cy, cx + (a - FS(4)) * dx, cy - FS(4));
                g->DrawLine(&q, cx + a * dx, cy, cx + (a - FS(4)) * dx, cy + FS(4));
            }
            lx += FS(6);
        } else lx = FS(14);
        if (g) {  // подпись: человечек и «Профиль · ник»
            if (g_ffIcon) { Font fi(g_ffIcon, FS(14), FontStyleRegular, UnitPixel); wchar_t ic[2] = {0xE77B, 0}; drawTextIn(*g, ic, &fi, Color(255, 143, 180, 255), RectF(lx, 0, FS(18), BH), 1); }
            Font ft(g_ffUI, FS(13), FontStyleRegular, UnitPixel);
            std::wstring cap = T(L"Профиль");
            if (!d.nick.empty()) cap += L" · " + d.nick;
            drawTextIn(*g, cap.c_str(), &ft, Color(255, 201, 205, 212), RectF(lx + FS(24), 0, bell.X - lx - FS(40), BH), 0);
        }
        if (g) {  // свернуть
            if (frIsHot(PFA_MIN)) { SolidBrush hb(Color(26, 255, 255, 255)); g->FillRectangle(&hb, n); }
            Pen q(Color(255, 230, 232, 236), FS(1.1f));
            REAL mx = n.X + n.Width / 2, my = n.Y + n.Height / 2;
            g->DrawLine(&q, mx - FS(5), my, mx + FS(5), my);
        }
        if (g) {  // закрыть
            bool hot = frIsHot(PFA_CLOSE);
            if (hot) { SolidBrush hb(Color(255, 196, 43, 28)); g->FillRectangle(&hb, r); }
            Pen x(Color(255, 230, 232, 236), FS(1.1f));
            REAL c = FS(4.5f), cx = r.X + r.Width / 2, cy = r.Y + r.Height / 2;
            g->DrawLine(&x, cx - c, cy - c, cx + c, cy + c);
            g->DrawLine(&x, cx - c, cy + c, cx + c, cy - c);
        }
        if (g) pfBellDraw(*g, bell, frIsHot(PFA_BELL));
        if (g && chipW > 0) {
            bool open = umIsOpen() && g_umOwner == g_pfWnd, hot = frIsHot(PFA_UMENU);
            fillRound(*g, open ? Color(46, 59, 130, 246) : Color(hot ? 23 : 10, 255, 255, 255), chip, FS(8));
            strokeRound(*g, open ? Color(255, 59, 130, 246) : Color(26, 255, 255, 255), 1.0f, chip, FS(8));
            RectF ar(chip.X + FS(3), chip.Y + FS(3), FS(22), FS(22));
            drawAvatar(*g, myAv, myNick, ar, FS(6));
            Color sc = g_dnd ? Color(255, 245, 158, 11) : Color(255, 59, 130, 246);
            fillCircle(*g, Color(255, 18, 19, 23), ar.GetRight() - FS(1), ar.GetBottom() - FS(1), FS(4.5f));
            fillCircle(*g, sc, ar.GetRight() - FS(1), ar.GetBottom() - FS(1), FS(3));
            REAL tx = ar.GetRight() + FS(8), cw = chip.GetRight() - FS(10) - FS(10) - FS(8) - tx;
            drawTextIn(*g, myNick.c_str(), &fchip, Color(255, 230, 232, 236), RectF(tx, chip.Y, cw, chip.Height), 0);
            REAL cx = chip.GetRight() - FS(10) - FS(5), cy = chip.Y + chip.Height / 2, a = FS(3.5f);  // стрелка, при открытом меню вверх
            Pen q(Color(255, 174, 179, 188), FS(1.5f)); q.SetStartCap(LineCapRound); q.SetEndCap(LineCapRound); q.SetLineJoin(LineJoinRound);
            REAL dy = open ? -a / 2 : a / 2;
            PointF pts[3] = {PointF(cx - a, cy - dy), PointF(cx, cy + dy), PointF(cx + a, cy - dy)};
            g->DrawLines(&q, pts, 3);
        }
    }
    if (g) dlgChrome(*g, P, (int)(W0 * 96.0f / g_frDpi), (int)(H0 * 96.0f / g_frDpi), false, false);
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
    if (g) frBadgeTip(*g, P, W0);  // подсказка над значком у ника (название и описание)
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
static bool pfAboutDirty() {  // «О себе» открыто на правке и текст отличается от сохранённого
    if (!g_pfAboutEd) return false;
    int n = GetWindowTextLengthW(g_pfAboutEd);
    std::wstring t(n + 1, L'\0'); GetWindowTextW(g_pfAboutEd, &t[0], n + 1); t.resize(n);
    accLock(); std::wstring cur = g_pf.about; accUnlock();
    return t != cur;
}
static void pfAboutNagShake() {  // тряска блока «О себе» с красной рамкой + звук ошибки (как при «Применить» с несохранённым)
    g_pfAboutNag = GetTickCount64();
    snPlay(SN_ERROR, 100);
    if (g_pfAboutEd) SetFocus(g_pfAboutEd);
    if (g_pfWnd) { InvalidateRect(g_pfWnd, nullptr, FALSE); SetTimer(g_pfWnd, 3, 16, nullptr); }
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
// ---- баннер шапки: список с сервера, меню, выбор
struct BnItem { std::wstring k, how, url, t; bool own = false; };
static std::vector<BnItem> g_bnList;
static std::wstring g_bnSel;
static void pfBannerAsk() {  // сначала свежий список (что открыто - решает сервер)
    accPushLoad([]() {
        std::string out;
        int code = apiCall(L"POST", L"/a/banner", "{\"a\":\"list\"}", &out);
        JV j;
        if (code != 200 || !jParseUtf8(out, j)) { accSetMsg(code == 0 ? L"Нет связи с сервером Lockstep" : L"Не удалось загрузить баннеры", true); return; }
        accLock();
        g_bnList.clear();
        for (auto& x : j[L"list"].a) {
            BnItem b; b.k = x[L"k"].str(); b.how = x[L"how"].str(); b.t = x[L"t"].str(); b.url = x[L"url"].str(); b.own = x[L"own"].num() != 0;
            g_bnList.push_back(b); if (!b.url.empty()) g_avExtra.push_back(bnThumb(b.url, 2));
        }
        g_bnSel = j[L"sel"].str();
        accUnlock();
        avFetchMissing();  // уменьшенные картинки для выбора
        if (g_pfWnd) PostMessageW(g_pfWnd, WM_PF_BNMENU, 0, 0);
    });
}
static void pfBannerSet(const std::wstring& k) {
    accPush([k]() {
        std::string out;
        int code = apiCall(L"POST", L"/a/banner", "{\"a\":\"set\",\"k\":\"" + u8(k) + "\"}", &out);
        JV j;
        if (code == 200 && jParseUtf8(out, j) && j[L"ok"].t) {
            std::wstring url = j[L"url"].str();
            accLock();
            if (g_frProfId == L"me") { g_pf.bn = k; g_pf.bnUrl = url; }
            if (!url.empty()) g_avExtra.push_back(url);
            accUnlock();
            if (!url.empty()) avFetchMissing();
        } else accSetMsg(code == 0 ? L"Нет связи с сервером Lockstep" : (jParseUtf8(out, j) && j[L"err"].t == 3) ? srvT(j[L"err"].str()).c_str() : L"Не удалось сохранить", true);
        accNotify();
        if (g_pfWnd) PostMessageW(g_pfWnd, WM_ACC_UPDATE, 0, 0);
    });
}
// ---- фон профиля (13.12): список с сервера (выданные админом), выбор в окне с картинками, применяется по «Применить»
static std::vector<BnItem> g_pbgList;
static std::wstring g_pbgSel;
static void pfPbgAsk() {
    accPushLoad([]() {
        std::string out;
        int code = apiCall(L"POST", L"/a/pbg", "{\"a\":\"list\"}", &out);
        JV j;
        if (code != 200 || !jParseUtf8(out, j)) { accSetMsg(code == 0 ? L"Нет связи с сервером Lockstep" : L"Не удалось загрузить фоны", true); return; }
        accLock();
        g_pbgList.clear();
        for (auto& x : j[L"list"].a) {
            BnItem b; b.k = x[L"k"].str(); b.how = x[L"t"].str(); b.url = x[L"url"].str(); b.own = x[L"own"].num() != 0;
            g_pbgList.push_back(b);
            if (!b.url.empty()) g_avExtra.push_back(bnThumb(b.url, 2));
        }
        g_pbgSel = j[L"sel"].str();
        accUnlock();
        avFetchMissing();
        if (g_pfWnd) PostMessageW(g_pfWnd, WM_PF_BNMENU, 3, 0);
    });
}
static void pfPbgSet(const std::wstring& k) {
    accPush([k]() {
        std::string out;
        int code = apiCall(L"POST", L"/a/pbg", "{\"a\":\"set\",\"k\":\"" + u8(k) + "\"}", &out);
        JV j;
        if (code == 200 && jParseUtf8(out, j) && j[L"ok"].t) {
            accLock();
            if (g_frProfId == L"me") { g_pf.pbg = k; g_pf.pbgUrl = j[L"url"].str(); }
            g_pbgSel = k;
            accUnlock();
        } else accSetMsg(code == 0 ? L"Нет связи с сервером Lockstep" : (jParseUtf8(out, j) && j[L"err"].t == 3) ? srvT(j[L"err"].str()).c_str() : L"Не удалось сохранить", true);
        accNotify();
        if (g_pfWnd) PostMessageW(g_pfWnd, WM_ACC_UPDATE, 0, 0);
    });
}
// ---- рамка аватара (13.12): выдаёт админ, выбор в окне с картинками, применяется по «Применить»
static std::vector<BnItem> g_fmList;
static std::wstring g_fmSel;
static void pfFmAsk() {
    accPushLoad([]() {
        std::string out;
        int code = apiCall(L"POST", L"/a/frame", "{\"a\":\"list\"}", &out);
        JV j;
        if (code != 200 || !jParseUtf8(out, j)) { accSetMsg(code == 0 ? L"Нет связи с сервером Lockstep" : L"Не удалось загрузить рамки", true); return; }
        accLock();
        g_fmList.clear();
        for (auto& x : j[L"list"].a) {
            BnItem b; b.k = x[L"k"].str(); b.how = x[L"t"].str(); b.url = x[L"url"].str(); b.own = x[L"own"].num() != 0;
            g_fmList.push_back(b);
            if (!b.url.empty()) g_avExtra.push_back(b.url);
        }
        g_fmSel = j[L"sel"].str();
        accUnlock();
        avFetchMissing();
        if (g_pfWnd) PostMessageW(g_pfWnd, WM_PF_BNMENU, 4, 0);
    });
}
static void pfFmSet(const std::wstring& k) {
    accPush([k]() {
        std::string out;
        int code = apiCall(L"POST", L"/a/frame", "{\"a\":\"set\",\"k\":\"" + u8(k) + "\"}", &out);
        JV j;
        if (code == 200 && jParseUtf8(out, j) && j[L"ok"].t) {
            accLock();
            if (g_frProfId == L"me") { g_pf.fm = k; g_pf.fmUrl = j[L"url"].str(); }
            g_fmSel = k;
            g_accFm = k;  // своя рамка в окне друзей
            g_miniCache.erase(g_accId);  // свой мини-профиль - с новой рамкой
            accUnlock();
        } else accSetMsg(code == 0 ? L"Нет связи с сервером Lockstep" : (jParseUtf8(out, j) && j[L"err"].t == 3) ? srvT(j[L"err"].str()).c_str() : L"Не удалось сохранить", true);
        accNotify();
        if (g_pfWnd) PostMessageW(g_pfWnd, WM_ACC_UPDATE, 0, 0);
    });
}
static void pfPvSave(const int* pv) {  // приватность: только изменённое
    std::string b = "{";
    static const char* pk[5] = {"fr", "ac", "mt", "cm", "cw"};
    for (int i = 0; i < 5; ++i) if (pv[i] >= 0) { if (b.size() > 1) b += ","; b += "\"" + std::string(pk[i]) + "\":" + std::to_string(pv[i]); }
    b += "}";
    if (b == "{}") return;
    accPush([b]() {
        std::string out;
        int code = apiCall(L"POST", L"/a/pv", b, &out);
        JV j;
        if (code == 200 && jParseUtf8(out, j) && j[L"ok"].t) {
            static const wchar_t* pk2[5] = {L"fr", L"ac", L"mt", L"cm", L"cw"};
            accLock();
            if (g_frProfId == L"me") for (int i = 0; i < 5; ++i) if (j[L"pv"][pk2[i]].t) g_pf.pv[i] = j[L"pv"][pk2[i]].num();
            accUnlock();
        } else accSetMsg(code == 0 ? L"Нет связи с сервером Lockstep" : L"Не удалось сохранить приватность", true);
        accNotify();
        if (g_pfWnd) PostMessageW(g_pfWnd, WM_ACC_UPDATE, 0, 0);
    });
}
static void pfCommentSend() {  // текст из поля в блоке «Комментарии»; при ошибке текст возвращается в поле
    if (!g_pfCmEd || g_pfCmSending) return;
    int n = GetWindowTextLengthW(g_pfCmEd);
    std::wstring t(n + 1, L'\0'); GetWindowTextW(g_pfCmEd, &t[0], n + 1); t.resize(n);
    while (!t.empty() && iswspace(t.back())) t.pop_back();
    size_t p0 = 0; while (p0 < t.size() && iswspace(t[p0])) ++p0;
    t = t.substr(p0);
    if (t.empty()) return;
    std::wstring to;
    accLock();
    to = g_frProfId == L"me" ? g_accId : g_frProfId;
    accUnlock();
    long long re = (g_pfCmRe && !g_pfCmReNick.empty() && t.compare(0, g_pfCmReNick.size() + 1, L"@" + g_pfCmReNick) == 0) ? g_pfCmRe : 0;
    g_pfCmRe = 0; g_pfCmReNick.clear();
    g_pfCmSending = true;
    SetWindowTextW(g_pfCmEd, L"");
    InvalidateRect(g_pfWnd, nullptr, FALSE);
    accPush([to, t, re]() {
        std::string out;
        int code = apiCall(L"POST", L"/a/pfc", "{\"to\":\"" + u8(to) + "\",\"t\":\"" + jEsc(t) + "\"" + (re ? ",\"re\":" + std::to_string(re) : std::string()) + "}", &out);
        JV j;
        bool ok = code == 200 && jParseUtf8(out, j) && j[L"ok"].t;
        g_pfCmSending = false;
        if (ok) { pfReload(); return; }
        std::wstring* back = new std::wstring(t);
        if (g_pfWnd) PostMessageW(g_pfWnd, WM_PF_CMBACK, 0, (LPARAM)back); else delete back;
        accSetMsg(code == 0 ? L"Нет связи с сервером Lockstep" : (jParseUtf8(out, j) && j[L"err"].t == 3) ? srvT(j[L"err"].str()).c_str() : L"Не удалось отправить", true);
        accNotify();
    });
}
static void pfCommentDel(const std::wstring& id) {
    if (!appConfirm(g_pfWnd, T(L"Удалить комментарий?"), T(L"Его больше никто не увидит."), T(L"Удалить"), true)) return;
    accPush([id]() {
        std::string out;
        int code = apiCall(L"POST", L"/a/pfc", "{\"a\":\"del\",\"id\":" + u8(id) + "}", &out);
        if (code == 200) { pfReload(); return; }
        accSetMsg(code == 0 ? L"Нет связи с сервером Lockstep" : L"Не удалось удалить", true);
        accNotify();
    });
}
// ---- значки у ника (12.12): два места - выданные вручную и автоматические, в каждом свой список (сервер /a/badge)
static std::wstring g_bdSelS[3];
static void pfBadgeLoad(int openSlot) {  // openSlot: 1/2 - после загрузки открыть выбор этого места, 0 - только список
    accPushLoad([openSlot]() {
        std::string out;
        int code = apiCall(L"POST", L"/a/badge", "{\"a\":\"list\"}", &out);
        JV j;
        if (code != 200 || !jParseUtf8(out, j)) { if (openSlot) accSetMsg(code == 0 ? L"Нет связи с сервером Lockstep" : L"Не удалось загрузить значки", true); return; }
        accLock();
        for (int s2 = 1; s2 <= 2; ++s2) {
            g_bdL[s2].clear();
            for (auto& x : j[s2 == 1 ? L"l1" : L"l2"].a) if (bdKnown(x.str())) g_bdL[s2].push_back(x.str());
            g_bdSelS[s2] = j[s2 == 1 ? L"sel1" : L"sel2"].str();
        }
        if (j[L"l1"].t == 0)  // старый сервер: только общий список
            for (auto& x : j[L"list"].a) if (bdKnown(x.str())) g_bdL[bdSlot(x.str())].push_back(x.str());
        g_bdLoaded = true;
        accUnlock();
        if (g_pfWnd) PostMessageW(g_pfWnd, WM_PF_BNMENU, openSlot ? openSlot : 9, 0);
    });
}
static void pfBadgeSet(const std::wstring& k, int slot) {
    accPush([k, slot]() {
        std::string out;
        int code = apiCall(L"POST", L"/a/badge", "{\"a\":\"set\",\"k\":\"" + u8(k) + "\",\"s\":" + std::to_string(slot) + "}", &out);
        JV j;
        if (code == 200 && jParseUtf8(out, j) && j[L"ok"].t) {
            accLock();
            if (j[L"bd"].t == 3) g_accBd = j[L"bd"].str();  // у своего ника - сразу; друзья увидят со своим следующим сигналом
            g_bdSelS[slot] = k;
            accUnlock();
        } else accSetMsg(code == 0 ? L"Нет связи с сервером Lockstep" : L"Не удалось сохранить", true);
        accNotify();
        if (g_frWnd) InvalidateRect(g_frWnd, nullptr, FALSE);
        if (g_pfWnd) PostMessageW(g_pfWnd, WM_PF_BNMENU, 9, 0);
    });
}
// ---- окно выбора с картинками: баннеры (mode 0) или значки места 1/2
struct PkIt { std::wstring k, title, sub, url; bool own = true, sel = false; };
static HWND g_pkWnd = nullptr;
static int g_pkMode = 0, g_pkHot = -1;
static std::vector<PkIt> g_pkAll;              // все элементы (до поиска и страниц)
static std::vector<PkIt> g_pkItems;            // элементы текущей страницы
static std::vector<RectF> g_pkRects;           // их места
static std::wstring g_pkQuery;                 // строка поиска
static int g_pkPage = 0, g_pkPages = 1;
static RectF g_pkSearchRc, g_pkClearRc, g_pkPrevRc, g_pkNextRc;
static const int PK_PER = 12;                  // элементов на странице
static void pkLayout(int& cols, REAL& cw, REAL& ch, REAL& pad, REAL& top) {
    pad = FS(18); top = FS(92);
    if (g_pkMode == 0 || g_pkMode == 3) { cols = 3; cw = FS(236); ch = FS(79) + FS(30); }
    else if (g_pkMode == 4) { cols = 3; cw = FS(158); ch = FS(150); }
    else { cols = 4; cw = FS(118); ch = FS(118); }
}
static void pkRebuild() {  // фильтр по g_pkQuery + срез текущей страницы в g_pkItems/g_pkRects
    int cols; REAL cw, ch, pad, top; pkLayout(cols, cw, ch, pad, top);
    REAL gap = FS(10);
    auto low = [](std::wstring s) { if (!s.empty()) CharLowerBuffW(&s[0], (DWORD)s.size()); return s; };
    std::wstring q = low(g_pkQuery);
    std::vector<const PkIt*> f;
    for (auto& it : g_pkAll) if (q.empty() || low(it.title).find(q) != std::wstring::npos) f.push_back(&it);
    g_pkPages = max(1, (int)((f.size() + PK_PER - 1) / PK_PER));
    if (g_pkPage >= g_pkPages) g_pkPage = g_pkPages - 1;
    if (g_pkPage < 0) g_pkPage = 0;
    g_pkItems.clear(); g_pkRects.clear(); g_pkHot = -1;
    int start = g_pkPage * PK_PER;
    for (int n = 0; n < PK_PER && start + n < (int)f.size(); ++n) {
        g_pkItems.push_back(*f[start + n]);
        g_pkRects.push_back(RectF(pad + (n % cols) * (cw + gap), top + (n / cols) * (ch + gap), cw, ch));
    }
}
static void pkPick(int i) {
    if (i < 0 || i >= (int)g_pkItems.size()) return;
    PkIt it = g_pkItems[i];
    if (!it.own) return;
    int mode = g_pkMode;
    if (g_pkWnd) waClose(g_pkWnd);
    if (mode == 4) {
        g_pfPFm = true; g_pfPFmK = it.k; g_pfPFmUrl = it.url;
    } else if (mode == 3) {
        g_pfPBg = true; g_pfPBgK = it.k; g_pfPBgUrl = it.url;
        if (!it.url.empty()) { std::wstring u = it.url; accPushLoad([u]() { accLock(); g_avExtra.push_back(u); accUnlock(); avFetchMissing(); accNotify(); }); }
    } else if (mode == 0) {
        g_pfPBn = true; g_pfPBnK = it.k; g_pfPBnUrl = it.url;
        if (!it.url.empty()) { std::wstring u = it.url; accPushLoad([u]() { accLock(); g_avExtra.push_back(u); accUnlock(); avFetchMissing(); accNotify(); }); }
    } else { g_pfPBd[mode] = true; g_pfPBdK[mode] = it.k; }
    if (g_pfWnd) InvalidateRect(g_pfWnd, nullptr, FALSE);
}
static LRESULT CALLBACK pkProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(w, &ps);
        RECT rc; GetClientRect(w, &rc);
        HDC mdc = CreateCompatibleDC(hdc);
        HBITMAP bmp = CreateCompatibleBitmap(hdc, rc.right, rc.bottom);
        HGDIOBJ old = SelectObject(mdc, bmp);
        {
            Graphics g(mdc);
            g.SetSmoothingMode(SmoothingModeAntiAlias);
            g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
            const Pal& P = pal();
            drawAppBg(g, rc.right, rc.bottom, P);
            strokeRound(g, withA(P.text, 40), 1.0f, RectF(0.5f, 0.5f, rc.right - 1.0f, rc.bottom - 1.0f), FS(12));
            Font ft(g_ffSemi, FS(15), g_semiStyle, UnitPixel), fn(g_ffUI, FS(12), FontStyleRegular, UnitPixel), fs(g_ffUI, FS(11), FontStyleRegular, UnitPixel);
            int cols; REAL cw, ch, pad, top;
            pkLayout(cols, cw, ch, pad, top);
            drawTextIn(g, g_pkMode == 4 ? T(L"Рамка аватара") : g_pkMode == 3 ? T(L"Фон профиля") : g_pkMode == 0 ? T(L"Баннер профиля") : g_pkMode == 1 ? T(L"Значок у ника: выданные") : T(L"Значок у ника: за достижения"), &ft, P.text, RectF(pad, FS(14), rc.right - pad * 2, FS(24)));
            {  // строка поиска
                g_pkSearchRc = RectF(pad, FS(48), rc.right - pad * 2, FS(32));
                fillRound(g, withA(P.text, P.dark ? 16 : 24), g_pkSearchRc, FS(9));
                strokeRound(g, withA(P.text, 45), 1.0f, g_pkSearchRc, FS(9));
                Font fq(g_ffUI, FS(13), FontStyleRegular, UnitPixel);
                REAL qx = g_pkSearchRc.X + FS(12);
                g_pkClearRc = RectF();
                if (g_pkQuery.empty())
                    drawTextIn(g, T(L"Поиск"), &fq, P.muted, RectF(qx, g_pkSearchRc.Y, g_pkSearchRc.Width - FS(24), g_pkSearchRc.Height));
                else {
                    drawTextIn(g, g_pkQuery.c_str(), &fq, P.text, RectF(qx, g_pkSearchRc.Y, g_pkSearchRc.Width - FS(40), g_pkSearchRc.Height));
                    g_pkClearRc = RectF(g_pkSearchRc.GetRight() - FS(26), g_pkSearchRc.Y + FS(6), FS(20), FS(20));
                    Pen xp(P.muted, FS(1.6f));
                    REAL cxx = g_pkClearRc.X + g_pkClearRc.Width / 2, cyy = g_pkClearRc.Y + g_pkClearRc.Height / 2, rr = FS(5);
                    g.DrawLine(&xp, cxx - rr, cyy - rr, cxx + rr, cyy + rr);
                    g.DrawLine(&xp, cxx - rr, cyy + rr, cxx + rr, cyy - rr);
                }
            }
            for (size_t i = 0; i < g_pkItems.size() && i < g_pkRects.size(); ++i) {
                const PkIt& it = g_pkItems[i];
                RectF r = g_pkRects[i];
                bool hot = (int)i == g_pkHot && it.own;
                glassCard(g, P, r, FS(12), (BYTE)((P.dark ? 120 : 200) + (hot ? 60 : 0)));
                if (g_pkMode == 0 || g_pkMode == 3) {
                    RectF ir(r.X + FS(6), r.Y + FS(6), r.Width - FS(12), r.Width * 0.333f - FS(4));
                    GraphicsPath cp; roundPath(cp, ir.X, ir.Y, ir.Width, ir.Height, FS(8));
                    if (Bitmap* b = it.url.empty() ? nullptr : avGet(bnThumb(it.url, 2))) {
                        g.SetClip(&cp);
                        REAL iw = (REAL)b->GetWidth(), ih = (REAL)b->GetHeight(), k = max(ir.Width / iw, ir.Height / ih);
                        g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
                        g.DrawImage(b, RectF(ir.X + (ir.Width - iw * k) / 2, ir.Y + (ir.Height - ih * k) / 2, iw * k, ih * k));
                        if (!it.own) { SolidBrush dk(Color(150, 8, 9, 12)); g.FillRectangle(&dk, ir); }
                        g.ResetClip();
                    } else {
                        SolidBrush e(withA(P.text, 10)); g.FillPath(&e, &cp);
                        if (!it.url.empty()) drawTextIn(g, T(L"загрузка"), &fs, P.muted, ir, 1);
                        else drawTextIn(g, T(L"без картинки"), &fs, P.muted, ir, 1);
                    }
                    drawTextFit(g, it.title.c_str(), &fn, it.own ? P.text : P.muted, RectF(r.X + FS(8), ir.GetBottom() + FS(4), r.Width - FS(16), FS(18)), 0);
                    if (!it.sub.empty()) drawTextFit(g, it.sub.c_str(), &fs, P.muted, RectF(ir.X + FS(6), ir.GetBottom() - FS(22), ir.Width - FS(12), FS(18)), 0);
                } else {
                    REAL s2 = g_pkMode == 4 ? FS(100) : FS(76);  // 15.12: значки без подписи, крупнее; название и описание - при наведении
                    RectF ir(r.X + (r.Width - s2) / 2, g_pkMode == 4 ? r.Y + FS(6) : r.Y + (r.Height - s2) / 2, s2, s2);
                    if (g_pkMode == 4) {  // своя аватарка в рамке
                        std::wstring myAv, myNick;
                        accLock(); myAv = g_accAvatar; myNick = g_accNick; accUnlock();
                        RectF ar(ir.X + ir.Width * 0.21f, ir.Y + ir.Height * 0.21f, ir.Width * 0.58f, ir.Height * 0.58f);
                        if (it.url.empty()) frAvatar(g, P, myAv, myNick, ar, nullptr, !it.own);
                        else if (!frFramed(g, P, myAv, myNick, ar, nullptr, !it.own, it.url)) drawTextIn(g, T(L"загрузка"), &fs, P.muted, RectF(ir.X, ir.GetBottom() - FS(14), ir.Width, FS(14)), 1);
                    } else if (it.k == L"-") {
                        Pen pl(withA(P.text, 120), FS(1.4f)); pl.SetDashStyle(DashStyleDash);
                        g.DrawEllipse(&pl, ir.X + FS(8), ir.Y + FS(8), ir.Width - FS(16), ir.Height - FS(16));
                    } else { bdShadow(g, ir); bdDraw(g, it.k, ir); }
                    if (g_pkMode == 4) drawTextFit(g, it.title.c_str(), &fn, it.own ? P.text : P.muted, RectF(r.X + FS(6), ir.GetBottom() + FS(10), r.Width - FS(12), FS(18)), 1);
                }
                if (it.sel) strokeRound(g, P.accent, FS(2), RectF(r.X + FS(1), r.Y + FS(1), r.Width - FS(2), r.Height - FS(2)), FS(11));
                else if (hot) strokeRound(g, withA(P.accent, 160), FS(1.2f), r, FS(12));
            }
            if (g_pkPages > 1) {  // страницы: ‹ N / M ›
                Font fp(g_ffSemi, FS(13), g_semiStyle, UnitPixel);
                wchar_t buf[32]; swprintf(buf, 32, L"%d / %d", g_pkPage + 1, g_pkPages);
                REAL midw = frMeasure(buf, &fp), cxm = rc.right / 2.0f, py = rc.bottom - FS(32), bs = FS(24);
                g_pkPrevRc = RectF(cxm - midw / 2 - FS(14) - bs, py, bs, bs);
                g_pkNextRc = RectF(cxm + midw / 2 + FS(14), py, bs, bs);
                drawTextIn(g, buf, &fp, P.text, RectF(cxm - midw / 2 - FS(2), py + FS(3), midw + FS(4), FS(18)), 1);
                for (int s = 0; s < 2; ++s) {
                    RectF b = s ? g_pkNextRc : g_pkPrevRc;
                    bool en = s ? (g_pkPage < g_pkPages - 1) : (g_pkPage > 0);
                    glassCard(g, P, b, FS(8), (BYTE)(P.dark ? 120 : 200));
                    Pen ar(en ? P.text : withA(P.text, 60), FS(1.8f));
                    REAL mx = b.X + b.Width / 2, my = b.Y + b.Height / 2, aw = FS(4), ah = FS(6);
                    if (s) { g.DrawLine(&ar, mx - aw / 2, my - ah, mx + aw / 2, my); g.DrawLine(&ar, mx + aw / 2, my, mx - aw / 2, my + ah); }
                    else { g.DrawLine(&ar, mx + aw / 2, my - ah, mx - aw / 2, my); g.DrawLine(&ar, mx - aw / 2, my, mx + aw / 2, my + ah); }
                }
            } else { g_pkPrevRc = RectF(); g_pkNextRc = RectF(); }
            if ((g_pkMode == 1 || g_pkMode == 2) && g_pkHot >= 0 && g_pkHot < (int)g_pkItems.size() && g_pkHot < (int)g_pkRects.size()) {
                // подсказка значка: название и описание под ячейкой (у нижнего края - над ней)
                const PkIt& it = g_pkItems[g_pkHot];
                RectF c = g_pkRects[g_pkHot];
                Font f1(g_ffSemi, FS(13), g_semiStyle, UnitPixel), f2(g_ffUI, FS(11.5f), FontStyleRegular, UnitPixel);
                const wchar_t* ds = it.k == L"-" ? L"" : bdDesc(it.k);
                REAL tw = min((REAL)rc.right - FS(24), FS(260)), tp = FS(10);
                StringFormat sf; sf.SetAlignment(StringAlignmentCenter);
                RectF m1, m2;
                g.MeasureString(it.title.c_str(), -1, &f1, RectF(0, 0, tw - tp * 2, 400), &sf, &m1);
                if (*ds) g.MeasureString(ds, -1, &f2, RectF(0, 0, tw - tp * 2, 400), &sf, &m2);
                REAL th = tp * 2 + m1.Height + (m2.Height > 0 ? FS(2) + m2.Height : 0);
                REAL ty = c.GetBottom() + FS(6);
                if (ty + th > rc.bottom - FS(6)) ty = c.Y - th - FS(6);
                RectF tb(max(FS(10), min(c.X + c.Width / 2 - tw / 2, rc.right - FS(10) - tw)), max(FS(6), ty), tw, th);
                fillRound(g, Color(245, 22, 24, 30), tb, FS(10));
                strokeRound(g, withA(P.text, 40), 1.0f, tb, FS(10));
                SolidBrush b1(P.text), b2(P.muted);
                g.DrawString(it.title.c_str(), -1, &f1, RectF(tb.X + tp, tb.Y + tp, tw - tp * 2, m1.Height + 2), &sf, &b1);
                if (m2.Height > 0) g.DrawString(ds, -1, &f2, RectF(tb.X + tp, tb.Y + tp + m1.Height + FS(2), tw - tp * 2, m2.Height + 2), &sf, &b2);
            }
        }
        BitBlt(hdc, 0, 0, rc.right, rc.bottom, mdc, 0, 0, SRCCOPY);
        SelectObject(mdc, old); DeleteObject(bmp); DeleteDC(mdc);
        EndPaint(w, &ps);
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_TIMER: InvalidateRect(w, nullptr, FALSE); return 0;  // картинки баннеров догружаются
    case WM_MOUSEMOVE: {
        POINT p = {(short)LOWORD(lp), (short)HIWORD(lp)};
        int h = -1;
        for (size_t i = 0; i < g_pkRects.size(); ++i) if (g_pkRects[i].Contains((REAL)p.x, (REAL)p.y)) h = (int)i;
        if (h != g_pkHot) { g_pkHot = h; InvalidateRect(w, nullptr, FALSE); }
        bool hand = (h >= 0 && g_pkItems[h].own)
            || (!g_pkQuery.empty() && g_pkClearRc.Contains((REAL)p.x, (REAL)p.y))
            || (g_pkPages > 1 && ((g_pkPrevRc.Contains((REAL)p.x, (REAL)p.y) && g_pkPage > 0) || (g_pkNextRc.Contains((REAL)p.x, (REAL)p.y) && g_pkPage < g_pkPages - 1)));
        SetCursor(LoadCursorW(nullptr, hand ? IDC_HAND : IDC_ARROW));
        TRACKMOUSEEVENT t = {sizeof(t), TME_LEAVE, w, 0}; TrackMouseEvent(&t);
        return 0;
    }
    case WM_MOUSELEAVE: if (g_pkHot != -1) { g_pkHot = -1; InvalidateRect(w, nullptr, FALSE); } return 0;
    case WM_SETCURSOR: if (LOWORD(lp) == HTCLIENT) return TRUE; break;
    case WM_LBUTTONUP: {
        POINT p = {(short)LOWORD(lp), (short)HIWORD(lp)};
        if (!g_pkQuery.empty() && g_pkClearRc.Contains((REAL)p.x, (REAL)p.y)) { g_pkQuery.clear(); g_pkPage = 0; pkRebuild(); InvalidateRect(w, nullptr, FALSE); return 0; }
        if (g_pkPages > 1) {
            if (g_pkPrevRc.Contains((REAL)p.x, (REAL)p.y) && g_pkPage > 0) { g_pkPage--; pkRebuild(); InvalidateRect(w, nullptr, FALSE); return 0; }
            if (g_pkNextRc.Contains((REAL)p.x, (REAL)p.y) && g_pkPage < g_pkPages - 1) { g_pkPage++; pkRebuild(); InvalidateRect(w, nullptr, FALSE); return 0; }
        }
        for (size_t i = 0; i < g_pkRects.size(); ++i) if (g_pkRects[i].Contains((REAL)p.x, (REAL)p.y)) { pkPick((int)i); return 0; }
        return 0;
    }
    case WM_CHAR:
        if (wp == 8) { if (!g_pkQuery.empty()) { g_pkQuery.pop_back(); g_pkPage = 0; pkRebuild(); InvalidateRect(w, nullptr, FALSE); } }
        else if (wp >= 0x20 && wp != 0x7f) { g_pkQuery.push_back((wchar_t)wp); g_pkPage = 0; pkRebuild(); InvalidateRect(w, nullptr, FALSE); }
        return 0;
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE) { if (!g_pkQuery.empty()) { g_pkQuery.clear(); g_pkPage = 0; pkRebuild(); InvalidateRect(w, nullptr, FALSE); } else waClose(w); return 0; }
        if (wp == VK_LEFT && g_pkPage > 0) { g_pkPage--; pkRebuild(); InvalidateRect(w, nullptr, FALSE); return 0; }
        if (wp == VK_RIGHT && g_pkPage < g_pkPages - 1) { g_pkPage++; pkRebuild(); InvalidateRect(w, nullptr, FALSE); return 0; }
        return 0;
    case WM_MOUSEWHEEL: {
        int d = GET_WHEEL_DELTA_WPARAM(wp);
        if (d < 0 && g_pkPage < g_pkPages - 1) { g_pkPage++; pkRebuild(); InvalidateRect(w, nullptr, FALSE); }
        else if (d > 0 && g_pkPage > 0) { g_pkPage--; pkRebuild(); InvalidateRect(w, nullptr, FALSE); }
        return 0;
    }
    case WM_ACTIVATE: if (LOWORD(wp) == WA_INACTIVE) PostMessageW(w, WM_CLOSE, 0, 0); return 0;
    case WM_DESTROY: if (g_pkWnd == w) g_pkWnd = nullptr; return 0;
    }
    return DefWindowProcW(w, msg, wp, lp);
}
static void pkShow(int mode) {
    if (!g_pfWnd) return;
    if (g_pkWnd) DestroyWindow(g_pkWnd);
    g_pkMode = mode; g_pkHot = -1;
    g_pkAll.clear(); g_pkQuery.clear(); g_pkPage = 0;
    accLock();
    if (mode == 4) {
        std::wstring fsel = g_pfPFm ? g_pfPFmK : g_fmSel;
        PkIt none; none.k = L""; none.title = T(L"Без рамки"); none.sel = fsel.empty();
        g_pkAll.push_back(none);
        for (auto& b : g_fmList) {
            PkIt it; it.k = b.k; it.title = T(b.how.c_str()); it.url = b.url; it.own = b.own; it.sel = b.k == fsel;
            g_pkAll.push_back(it);
        }
    } else if (mode == 3) {
        std::wstring bsel = g_pfPBg ? g_pfPBgK : g_pbgSel;
        PkIt none; none.k = L""; none.title = T(L"Без фона"); none.sel = bsel.empty();
        g_pkAll.push_back(none);
        for (auto& b : g_pbgList) {
            PkIt it; it.k = b.k; it.title = T(b.how.c_str()); it.url = b.url; it.own = b.own; it.sel = b.k == bsel;
            if (!b.own) it.sub = T(L"пока не открыт");
            g_pkAll.push_back(it);
        }
    } else if (mode == 0) {
        std::wstring bsel = g_pfPBn ? g_pfPBnK : g_bnSel;
        PkIt none; none.k = L""; none.title = T(L"Без баннера"); none.sel = bsel.empty(); none.url = L"";
        g_pkAll.push_back(none);
        for (auto& b : g_bnList) {
            PkIt it; it.k = b.k; it.title = *bnTitle(b.k) ? bnTitle(b.k) : b.t.c_str(); it.url = b.url; it.own = b.own; it.sel = b.k == bsel;
            if (!b.own) it.sub = b.how == L"beta" ? T(L"для бета-тестеров") : T(L"за достижение");
            g_pkAll.push_back(it);
        }
    } else {
        std::wstring dsel = g_pfPBd[mode] ? g_pfPBdK[mode] : g_bdSelS[mode];
        PkIt none; none.k = L"-"; none.title = T(L"Без значка"); none.sel = dsel == L"-";
        g_pkAll.push_back(none);
        for (auto& k : g_bdL[mode]) { PkIt it; it.k = k; it.title = bdTitle(k); it.sel = k == dsel; g_pkAll.push_back(it); }
    }
    accUnlock();
    // 14.12 (решение пользователя): недоступные баннеры, рамки и фоны не показываем вовсе
    g_pkAll.erase(std::remove_if(g_pkAll.begin(), g_pkAll.end(), [](const PkIt& a) { return !a.own; }), g_pkAll.end());
    int cols; REAL cw, ch, pad, top;
    pkLayout(cols, cw, ch, pad, top);
    REAL gap = FS(10);
    int shown = min((int)g_pkAll.size(), PK_PER);     // окно по размеру полной страницы (не прыгает при листании)
    int rows = max(1, (shown + cols - 1) / cols);
    bool pager = (int)g_pkAll.size() > PK_PER;
    REAL gridB = top + rows * (ch + gap) - gap;
    int W = (int)(pad * 2 + cols * cw + (cols - 1) * gap);
    int H = (int)(gridB + (pager ? FS(44) : FS(16)));
    if (mode == 1 || mode == 2) H += (int)FS(60);     // место под подсказку значка
    pkRebuild();
    static bool reg = false;
    if (!reg) {
        WNDCLASSW wc = {}; wc.lpfnWndProc = pkProc; wc.hInstance = g_inst; wc.hCursor = LoadCursorW(nullptr, IDC_ARROW); wc.lpszClassName = L"LockstepPicker";
        wc.style = CS_DROPSHADOW;
        RegisterClassW(&wc); reg = true;
    }
    RECT pr; GetWindowRect(g_pfWnd, &pr);
    MONITORINFO mi = {sizeof(mi)};
    GetMonitorInfoW(MonitorFromWindow(g_pfWnd, MONITOR_DEFAULTTONEAREST), &mi);
    int x = (pr.left + pr.right - W) / 2, y = pr.top + FS(70);
    x = max((int)mi.rcWork.left, min(x, (int)mi.rcWork.right - W));
    y = max((int)mi.rcWork.top, min(y, (int)mi.rcWork.bottom - H));
    g_pkWnd = CreateWindowExW(WS_EX_TOOLWINDOW, L"LockstepPicker", L"", WS_POPUP, x, y, W, H, g_pfWnd, nullptr, g_inst, nullptr);
    if (!g_pkWnd) return;
    if (mode == 0 || mode == 3 || mode == 4) SetTimer(g_pkWnd, 1, 300, nullptr);
    waIn(g_pkWnd);
    ShowWindow(g_pkWnd, SW_SHOW);
    SetForegroundWindow(g_pkWnd);
}
static LRESULT CALLBACK pfAboutProc(HWND e, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR) {
    if (msg == WM_KEYDOWN && wp == VK_ESCAPE) { if (pfAboutDirty()) pfAboutNagShake(); else pfAboutEnd(); return 0; }  // изменено - тряска, иначе закрыть редактор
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
    g_pfAboutEd = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_CLIPSIBLINGS | ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN, 0, 0, 10, 10, g_pfWnd, nullptr, g_inst, nullptr);
    edMenu(g_pfAboutEd);
    SendMessageW(g_pfAboutEd, WM_SETFONT, (WPARAM)g_frFont, TRUE);
    SendMessageW(g_pfAboutEd, EM_LIMITTEXT, 200, 0);
    SetWindowSubclass(g_pfAboutEd, pfAboutProc, 1, 0);
    emoEditAttach(g_pfAboutEd);  // цветные смайлики в поле «О себе»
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
// назад (dir -1) / вперёд (dir 1): страница из истории показывается сразу, свежие данные догружаются
static void pfNav(int dir) {
    auto& from = dir < 0 ? g_pfBack : g_pfFwd;
    auto& to = dir < 0 ? g_pfFwd : g_pfBack;
    if (from.empty() || !g_pfWnd) return;
    if (g_pfAboutEd) pfAboutEnd();
    g_pfEdit = false; pfPendReset();
    PfNav cur; cur.id = g_frProfId; cur.scroll = g_pfScroll;
    accLock(); cur.d = g_pf; accUnlock();
    to.push_back(cur);
    PfNav n = from.back();
    from.pop_back();
    g_frProfId = n.id;
    accLock(); g_pf = n.d; accUnlock();
    g_pfScroll = n.scroll;  // страница появляется там, где её оставили, и сразу уезжает наверх
    g_pfUpFrom = n.scroll; g_pfUpAt = n.scroll > 0 ? GetTickCount64() : 0;
    g_pfNavScroll = -1;
    g_pfHotAct = 0; g_pfHotArg.clear();
    InvalidateRect(g_pfWnd, nullptr, FALSE);
    pfReload();
}
// обновить страницу (F5, меню): данные заново с сервера, прокрутка остаётся
static void pfRefresh() {
    if (!g_pfWnd || g_frProfId.empty()) return;
    if (g_pfEdit || g_pfAboutEd) { pfReload(); return; }  // в правке не сбрасываем выбранное
    g_pfNavScroll = g_pfScroll;
    accLock(); g_pf = ProfData(); accUnlock();
    InvalidateRect(g_pfWnd, nullptr, FALSE);
    pfReload();
}
static void pfContextMenu() {
    std::wstring nick; bool me = g_frProfId == L"me", friendOf = false, loaded;
    accLock(); nick = g_pf.nick; friendOf = g_pf.rel == 3; loaded = g_pf.loaded && g_pf.err.empty(); accUnlock();
    std::vector<PopItem> items; std::vector<int> codes;
    auto add = [&](const wchar_t* t, wchar_t ic, bool dis, int code) { PopItem it; it.text = T(t); it.icon = ic; it.disabled = dis; items.push_back(it); codes.push_back(code); };
    auto sep = [&]() { PopItem sp; sp.sep = true; items.push_back(sp); codes.push_back(0); };
    add(L"Назад", 0xE72B, g_pfBack.empty(), 1);
    add(L"Вперёд", 0xE72A, g_pfFwd.empty(), 2);
    add(L"Обновить", 0xE72C, false, 3);
    sep();
    add(L"Наверх", 0xE74A, g_pfScroll <= 0, 4);
    if (!me) add(L"Мой профиль", 0xE80F, false, 5);
    sep();
    add(L"Скопировать ник", 0xE8C8, !loaded || nick.empty(), 6);
    if (!me && friendOf) add(L"Написать", 0xE8BD, false, 7);
    if (me && !g_pfEdit) add(L"Редактировать профиль", 0xE70F, !loaded, 8);
    sep();
    if (!PF_FIXED) add(pfMaxed() ? L"Вернуть размер" : L"Развернуть", pfMaxed() ? 0xE73F : 0xE740, false, 9);
    add(L"Закрыть", 0xE711, false, 10);
    g_pfHotAct = 0;
    int c = appMenu(g_pfWnd, items);
    switch (c >= 0 && c < (int)codes.size() ? codes[c] : 0) {
    case 1: pfNav(-1); break;
    case 2: pfNav(1); break;
    case 3: pfRefresh(); break;
    case 4: g_pfScroll = 0; InvalidateRect(g_pfWnd, nullptr, FALSE); break;
    case 5: g_pfEdit = false; pfPendReset(); frOpenProfile(L"me"); break;
    case 6: frCopyText(nick); break;
    case 7: dmOpen(g_frProfId, nick); break;
    case 8: pfPendReset(); g_pfEdit = true; pfBadgeLoad(0); InvalidateRect(g_pfWnd, nullptr, FALSE); break;
    case 9: pfToggleMax(); break;
    case 10: g_pfEdit = false; pfPendReset(); waClose(g_pfWnd); break;
    }
}
static void pflShow();
static void pflHide();
static HWND g_pflWnd = nullptr;   // список друзей профиля (ниже, pflShow)
static void pfbShow();
static void pfbHide();
static HWND g_pfbWnd = nullptr;   // все значки профиля (ниже, pfbShow) - панель внизу профиля
static bool g_pfbClosing = false;
static bool pfPanelOpen();
static void pfPanelsClose();
static int g_pfSwap = 0;  // после закрытия одной панели открыть другую: 1 - друзей, 2 - значки, 3 - приватность
static HWND g_pfvWnd = nullptr;
static bool g_pfvClosing = false;
static void pfvShow();
static void pfvHide();
static void pfSwapGo();
static void pfPanPtSet(int kind, const RectF& r);
static bool pfPanPtFrom(int kind, int act);
static std::wstring g_pflId;
static bool pfTryCancelEdit() {  // отмена правки: несохранённое «О себе» - тряска (return false, не выходим), иначе закрыть редактор и выйти из правки
    if (pfAboutDirty()) { pfAboutNagShake(); return false; }
    if (g_pfAboutEd) pfAboutEnd();
    pfPendReset(); g_pfEdit = false; pfvHide();
    return true;
}
static void pfClick(int act, const std::wstring& arg) {
    switch (act) {
    case PFA_CLOSE: g_pfEdit = false; pfPendReset(); waClose(g_pfWnd); return;
    case PFA_MAX: pfToggleMax(); return;
    case PFA_MIN: waMin(g_pfWnd); return;
    case PFA_BELL: nfToggle(); return;
    case PFA_UMENU: {  // меню своего ника под плашкой
        if (nfIsOpen()) nfHide();
        POINT a = {(LONG)g_pfChipRc.X, (LONG)g_pfChipRc.Y}, b = {(LONG)g_pfChipRc.GetRight(), (LONG)g_pfChipRc.GetBottom()};
        ClientToScreen(g_pfWnd, &a); ClientToScreen(g_pfWnd, &b);
        umToggle(g_pfWnd, RECT{a.x, a.y, b.x, b.y}, 0);
        return;
    }
    case PFA_BACK: pfNav(-1); return;
    case PFA_FWD: pfNav(1); return;
    case PFA_DM: if (!g_frProfId.empty() && g_frProfId != L"me") dmOpen(g_frProfId, arg); return;
    case PFA_INVITE: {
        FrRow fr;
        bool found = false;
        accLock();
        for (auto& x : g_fr) if (x.id == g_frProfId) { fr = x; found = true; }
        accUnlock();
        if (found) grpFriendMenuDo(fr, InterlockedCompareExchange(&g_grpIn, 0, 0) ? 1 : 2);
        return;
    }
    case PFA_MORE: {  // «...»: скопировать ник, удалить из друзей, пожаловаться, заблокировать
        std::wstring nick;
        bool friendOf, blk;
        accLock();
        nick = g_pf.nick; friendOf = g_pf.rel == 3; blk = g_pf.blk;
        accUnlock();
        std::vector<PopItem> items;
        std::vector<int> codes;
        auto add = [&](const wchar_t* t, wchar_t ic, bool danger, int code) { PopItem it; it.text = T(t); it.icon = ic; it.danger = danger; items.push_back(it); codes.push_back(code); };
        add(L"Скопировать ник", 0xE8C8, false, 1);
        if (friendOf) add(L"Удалить из друзей", 0xE74D, false, 2);
        { PopItem sp; sp.sep = true; items.push_back(sp); codes.push_back(0); }
        add(L"Пожаловаться", 0xE7BA, false, 3);
        if (blk) add(L"Разблокировать", 0xE785, false, 5); else add(L"Заблокировать", 0xF140, true, 4);
        g_pfHotAct = 0;
        int c = appMenu(g_pfWnd, items);
        int code = c >= 0 && c < (int)codes.size() ? codes[c] : 0;
        std::wstring pid = g_frProfId;
        if (code == 1) frCopyText(nick);
        else if (code == 2) frRemoveFriend(pid, nick);
        else if (code == 3) showReportDialog(g_pfWnd, pid, nick);
        else if (code == 4 || code == 5) frBlockUser(g_pfWnd, pid, nick, code == 4);
        break;
    }
    case FA_NICK: showProfileDialog(g_pfWnd); break;
    case PFA_ABOUT: pfAboutStart(); return;
    case PFA_BANNER: pfBannerAsk(); return;
    case PFA_PBG: pfPbgAsk(); return;
    case PFA_FRAME: pfFmAsk(); return;
    case PFA_CMADD: if (g_pfCmEd) SetFocus(g_pfCmEd); return;
    case PFA_CMSEND: pfCommentSend(); return;
    case PFA_FRMORE: pfPanPtFrom(0, PFA_FRMORE); pflShow(); return;
    case PFA_BDMORE: pfPanPtFrom(1, PFA_BDMORE); pfbShow(); return;
    case PFA_PVOPEN: pfPanPtSet(2, g_pfPvBtn); pfvShow(); return;
    case PFA_ABOUT_EMOJI:
        for (auto& h : g_pfHits) if (h.act == PFA_ABOUT_EMOJI) { emoHoverEnter(g_pfWnd, g_pfAboutEd, h.r); break; }  // клик тоже открывает (панель и так по наведению)
        return;
    case PFA_CMEMO:
        for (auto& h : g_pfHits) if (h.act == PFA_CMEMO) { emoHoverEnter(g_pfWnd, g_pfCmEd, h.r); break; }
        return;
    case PFA_CMDEL: pfCommentDel(arg); return;
    case PFA_LINK: linkOpen(arg); return;
    case PFA_CMREPLY: {  // ответить: @ник в начало поля, курсор в конец
        long long id = _wtoi64(arg.c_str());
        std::wstring nick;
        accLock(); for (auto& c : g_pf.cm) if (c.id == id) nick = c.nick; accUnlock();
        if (nick.empty() || !g_pfCmEd) return;
        g_pfCmRe = id; g_pfCmReNick = nick;
        std::wstring t = L"@" + nick + L" ";
        SetWindowTextW(g_pfCmEd, t.c_str());
        SetFocus(g_pfCmEd);
        SendMessageW(g_pfCmEd, EM_SETSEL, t.size(), t.size());
        return;
    }
    case PFA_MATEPF: case PFA_CMAUTHOR: case PFA_OPENPF: if (!arg.empty()) { std::wstring id0 = arg.substr(0, arg.find(L'#')); std::wstring id = id0 == g_accId ? std::wstring(L"me") : id0; g_pfEdit = false; pfPendReset(); frOpenProfile(id); } return;
    case PFA_PV: { int v = _wtoi(arg.c_str()); if (v / 10 >= 0 && v / 10 < 5) g_pfPPv[v / 10] = v % 10; break; }
    case PFA_EDIT:  // войти в правку; в правке - «Применить»: выбранное уходит на сервер
        if (!g_pfEdit) {
            pfPendReset(); g_pfEdit = true; pfBadgeLoad(0);
            if (g_pfScroll > 0) { g_pfUpFrom = g_pfScroll; g_pfUpAt = GetTickCount64(); SetTimer(g_pfWnd, 3, 16, nullptr); }  // 16.12: в правку - страница уезжает наверх
            break;
        }
        if (g_pfAboutEd) {  // «О себе» открыто: изменено - не применяем, пока не сохранят или не отменят; не изменено - просто закрыть
            if (pfAboutDirty()) { pfAboutNagShake(); return; }
            pfAboutEnd();
        }
        if (g_pfPBn && g_pfPBnK != g_bnSel) pfBannerSet(g_pfPBnK);
        for (int s2 = 1; s2 <= 2; ++s2) if (g_pfPBd[s2] && g_pfPBdK[s2] != g_bdSelS[s2]) pfBadgeSet(g_pfPBdK[s2], s2);
        if (g_pfPBg) { accLock(); std::wstring cur = g_pf.pbg; accUnlock(); if (g_pfPBgK != cur) pfPbgSet(g_pfPBgK); }
        if (g_pfPFm) { accLock(); std::wstring cur = g_pf.fm; accUnlock(); if (g_pfPFmK != cur) pfFmSet(g_pfPFmK); }
        {
            int ch[5]; bool any = false;
            accLock();
            for (int i = 0; i < 5; ++i) { ch[i] = g_pfPPv[i] >= 0 && g_pfPPv[i] != g_pf.pv[i] ? g_pfPPv[i] : -1; any |= ch[i] >= 0; }
            accUnlock();
            if (any) pfPvSave(ch);
        }
        pfPendReset();
        g_pfEdit = false;
        pfvHide();
        break;
    case PFA_EDCANCEL:  // выйти без изменений; несохранённое «О себе» - тряска (как при «Применить»), редактор не остаётся открытым
        pfTryCancelEdit();
        break;
    case PFA_BDPICK: {
        int slot = arg == L"2" ? 2 : 1;
        if (g_bdLoaded) pkShow(slot); else pfBadgeLoad(slot);
        return;
    }
    case PFA_ABOUT_SAVE: pfAboutSave(); return;
    case PFA_ABOUT_CANCEL: pfAboutEnd(); return;
    case FA_COPYNICK: frCopyText(arg); break;
    case FA_PLINK: if (!arg.empty()) ShellExecuteW(nullptr, L"open", arg.c_str(), nullptr, nullptr, SW_SHOWNORMAL); break;
    case FA_PLINKADD: { auto p = arg; accPushLong([p]() { accBrowserFlow(p, true); }); break; }
    case FA_PADD: frSendAdd(arg); break;
    case FA_PACCEPT: frSendAccept(arg); break;
    case FA_PCANCEL: frSendCancel(arg); break;
    }
    if (g_pfWnd) InvalidateRect(g_pfWnd, nullptr, FALSE);
    frRepaint();
}

// кнопка «закрыть» справа вверху выезжающих окон (15.12): стрелка в сторону профиля, окно уезжает обратно
static RectF pfSideXRect(HWND w) { RECT rc; GetClientRect(w, &rc); return RectF(rc.right - FS(38), FS(9), FS(28), FS(28)); }
static void pfSideXDraw(Graphics& g, const Pal& P, const RectF& r, bool hot, int dir) {  // dir: 0 влево, 1 вправо, 2 вверх, 3 вниз
    if (hot) fillRound(g, withA(P.text, 22), r, FS(8));
    Pen pn(withA(P.text, hot ? 240 : 150), FS(1.8f));
    pn.SetStartCap(LineCapRound); pn.SetEndCap(LineCapRound); pn.SetLineJoin(LineJoinRound);
    REAL cx = r.X + r.Width / 2, cy = r.Y + r.Height / 2, a = FS(4.5f), d = dir == 1 || dir == 3 ? -1.0f : 1.0f;
    PointF pts[3];
    if (dir < 2) { pts[0] = PointF(cx + a * 0.6f * d, cy - a); pts[1] = PointF(cx - a * 0.6f * d, cy); pts[2] = PointF(cx + a * 0.6f * d, cy + a); }
    else { pts[0] = PointF(cx - a, cy + a * 0.6f * d); pts[1] = PointF(cx, cy - a * 0.6f * d); pts[2] = PointF(cx + a, cy + a * 0.6f * d); }
    g.DrawLines(&pn, pts, 3);
}
static bool g_pflXHot = false, g_pfbXHot = false;
// ---------- список всех друзей профиля (14.12): выдвигается справа от окна профиля, как окошко фона чата ----------
// g_pflWnd, g_pflId объявлены выше pfClick
static ULONGLONG g_pflAnimAt = 0;
static bool g_pflClosing = false, g_pflLeft = false, g_pflDrag = false;
static int g_pflScroll = 0, g_pflHot = -1;
static REAL g_pflGrab = 0;
// 15.12 (выбор пользователя по макету): открытие «Из кнопки» - панель вырастает из своей кнопки, скругление тает,
// строки проявляются лесенкой (560 мс); закрытие - «Шторка» с мягким краем (420 мс): приватность и значки
// исчезают к левому краю, друзья - к правому.
static const int PFL_IN_MS = 560, PFL_OUT_MS = 420;
static float pfClamp01(float t) { return t < 0 ? 0.0f : t > 1 ? 1.0f : t; }
static float pfEaseOutQuint(float t) { t = pfClamp01(t); float u = 1 - t; return 1 - u * u * u * u * u; }
static float pfEaseOutCubic(float t) { t = pfClamp01(t); float u = 1 - t; return 1 - u * u * u; }
static float pfEaseInOutCubic(float t) { t = pfClamp01(t); return t < 0.5f ? 4 * t * t * t : 1 - powf(-2 * t + 2, 3) / 2; }
struct PfAnimV { float pos, alpha, raw; bool anim, opening; };
static PfAnimV pfAnimAt(float t, bool closing) {  // t 0..1 -> насколько открыта (pos) и прозрачность
    t = pfClamp01(t);
    PfAnimV v; v.raw = t; v.anim = true; v.opening = !closing;
    if (!closing) { v.pos = pfEaseOutQuint(t); v.alpha = pfEaseOutCubic(v.pos * 1.6f); }
    else { v.pos = 1 - pfEaseInOutCubic(t); v.alpha = 1; }
    return v;
}
static float g_pfAnimFreeze = -1;  // снимки окон: застывший кадр анимации
static PfAnimV pfAnimNow(ULONGLONG at, bool closing) {
    if (g_pfAnimFreeze >= 0 && at) return pfAnimAt(g_pfAnimFreeze, closing);
    if (!at) { PfAnimV v; v.pos = v.alpha = closing ? 0.0f : 1.0f; v.raw = 1; v.anim = false; v.opening = !closing; return v; }
    return pfAnimAt((GetTickCount64() - at) / (float)(closing ? PFL_OUT_MS : PFL_IN_MS), closing);
}
static ULONGLONG pfAnimTurn(float pos, bool closing) {  // разворот на середине: время новой анимации с того же положения
    float lo = 0, hi = 1;
    for (int i = 0; i < 24; ++i) {
        float m = (lo + hi) / 2, p = pfAnimAt(m, closing).pos;
        if (closing ? p > pos : p < pos) lo = m; else hi = m;
    }
    return GetTickCount64() - (ULONGLONG)(lo * (closing ? PFL_OUT_MS : PFL_IN_MS));
}
static float g_pfStagRaw = -1;  // открытие: сырое время для лесенки строк (-1 - без лесенки)
static float pfStagK(int idx) {  // 0..1: насколько строка/значок idx уже на месте
    if (g_pfStagRaw < 0 || idx < 0) return 1.0f;
    float d = min(0.36f, idx * 0.045f);
    return pfEaseOutCubic(pfClamp01((g_pfStagRaw - 0.06f - d) / 0.5f));
}
static REAL pflRowH() { return FS(44); }
static REAL pflTop() { return FS(46); }
static float pflAnimE() { return pfAnimNow(g_pflAnimAt, g_pflClosing).pos; }
static void pflApplyRgn(HWND w) { SetWindowRgn(w, nullptr, TRUE); }  // форму рисует сама панель (углы - кадр профиля)
// панели внутри профиля (15.12, решение пользователя): значки - снизу во всю ширину (отступы слева, справа и снизу
// одинаковые, высота - половина окна), друзья - справа во всю высоту до низа (или до панели значков).
// Это дочерние окна профиля; фон - кадр профиля под ними + полупрозрачная заливка. Настройки - config.ini [profile]:
// pm - отступ (DIP, 14), ph - высота значков (% окна, 50), pa - плотность фона (0-255, 225).
static REAL pfbCellH() { return FS(92); }
static REAL pfbTop() { return FS(46); }
static int g_pfPanM = 14, g_pfPanH = 50, g_pfPanA = 242;  // плотность фона 95% (15.12)
static HDC g_pfFrDC = nullptr; static HBITMAP g_pfFrBmp = nullptr; static int g_pfFrW = 0, g_pfFrH = 0;  // последний кадр профиля
static void pfPanLoad() {
    g_pfPanM = max(0, min(80, (int)GetPrivateProfileIntW(L"profile", L"pm", 14, g_cfgPath)));
    g_pfPanH = max(20, min(90, (int)GetPrivateProfileIntW(L"profile", L"ph", 50, g_cfgPath)));
    g_pfPanA = max(0, min(255, (int)GetPrivateProfileIntW(L"profile", L"pa", 242, g_cfgPath)));
}
static int pfbCols(HWND w) { RECT rc; GetClientRect(w, &rc); return max(2, (int)((rc.right - FS(30)) / FS(96))); }
static int pfbRows() { HWND w = g_pfbWnd; int c = w ? pfbCols(w) : 2; return ((int)g_pf.badges.size() + c - 1) / c; }
static RECT pfBdRect() {
    RECT rc; GetClientRect(g_pfWnd, &rc);
    int m = (int)FS((REAL)g_pfPanM), h = rc.bottom * g_pfPanH / 100;
    return {m, rc.bottom - m - h, rc.right - m, rc.bottom - m};
}
static RECT pfFrRect() {
    RECT rc; GetClientRect(g_pfWnd, &rc);
    int m = (int)FS((REAL)g_pfPanM), w = (int)FS(250);
    int bot = rc.bottom - m;  // до низа, на уровне панели значков (открыта всегда одна из двух)
    return {rc.right - m - w, (int)FS(52), rc.right - m, max((int)FS(52) + (int)FS(120), bot)};
}
static float g_pfPanSc = 0, g_pfPanX0 = 0, g_pfPanY0 = 0;  // кадр анимации панели (pfPanPaint)
static void pfPanelBg(Graphics& g, HWND w, const Pal& P) {  // под панелью - кадр профиля, сверху заливка
    RECT rc; GetClientRect(w, &rc);
    if (g_pfFrDC) {
        RECT wr; GetWindowRect(w, &wr); MapWindowPoints(nullptr, g_pfWnd, (POINT*)&wr, 2);
        HDC h = g.GetHDC();
        if (g_pfPanSc > 0) {  // кадр анимации: фон под обратным сдвигом/масштабом, чтобы после наложения совпал с профилем
            SetStretchBltMode(h, HALFTONE); SetBrushOrgEx(h, 0, 0, nullptr);
            StretchBlt(h, 0, 0, rc.right, rc.bottom, g_pfFrDC, wr.left + (int)lroundf(g_pfPanX0), wr.top + (int)lroundf(g_pfPanY0),
                       max(1, (int)lroundf(rc.right * g_pfPanSc)), max(1, (int)lroundf(rc.bottom * g_pfPanSc)), SRCCOPY);
        } else BitBlt(h, 0, 0, rc.right, rc.bottom, g_pfFrDC, wr.left, wr.top, SRCCOPY);
        g.ReleaseHDC(h);
    } else drawAppBg(g, rc.right, rc.bottom, P);
    RectF r(0.5f, 0.5f, rc.right - 1.0f, rc.bottom - 1.0f);
    fillRound(g, Color((BYTE)g_pfPanA, 15, 16, 20), r, FS(12));
    strokeRound(g, withA(P.text, 34), 1.0f, r, FS(12));
}
static void pfFrameKeep(HDC mdc, const RECT& rc) {  // из WM_PAINT профиля: копия кадра для фона панелей
    if (!g_pflWnd && !g_pfbWnd && !g_pfvWnd) return;
    if (!g_pfFrDC || g_pfFrW != rc.right || g_pfFrH != rc.bottom) {
        if (g_pfFrDC) { DeleteDC(g_pfFrDC); DeleteObject(g_pfFrBmp); }
        g_pfFrDC = CreateCompatibleDC(mdc); g_pfFrBmp = CreateCompatibleBitmap(mdc, rc.right, rc.bottom); SelectObject(g_pfFrDC, g_pfFrBmp);
        g_pfFrW = rc.right; g_pfFrH = rc.bottom;
    }
    BitBlt(g_pfFrDC, 0, 0, rc.right, rc.bottom, mdc, 0, 0, SRCCOPY);
    if (g_pflWnd) InvalidateRect(g_pflWnd, nullptr, FALSE);
    if (g_pfbWnd) InvalidateRect(g_pfbWnd, nullptr, FALSE);
    if (g_pfvWnd) InvalidateRect(g_pfvWnd, nullptr, FALSE);
}
static void pflFollow() {
    if (!g_pflWnd || !g_pfWnd) return;
    RECT r = pfFrRect();
    SetWindowPos(g_pflWnd, HWND_TOP, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOACTIVATE);
    pflApplyRgn(g_pflWnd);
}
static void pflHide() {
    if (!g_pflWnd || g_pflClosing) return;
    float e = pflAnimE();
    g_pflClosing = true;
    g_pflAnimAt = pfAnimTurn(e, true);
    SetTimer(g_pflWnd, 77, 10, nullptr);
}
static int pflMaxScroll(HWND w) {
    RECT rc; GetClientRect(w, &rc);
    REAL view = rc.bottom - pflTop() - FS(10);
    return max(0, (int)(g_pf.fr.size() * pflRowH() - view));
}
static RectF pflBar(HWND w, RectF* track) {  // бегунок полосы прокрутки
    RECT rc; GetClientRect(w, &rc);
    REAL top = pflTop(), view = rc.bottom - top - FS(10), total = g_pf.fr.size() * pflRowH();
    RectF tr((REAL)rc.right - FS(10), top, FS(6), view);
    if (track) *track = tr;
    if (total <= view) return RectF();
    REAL h = max(FS(30), view * view / total), y = top + (view - h) * g_pflScroll / max(1, pflMaxScroll(w));
    return RectF(tr.X, y, tr.Width, h);
}
static void pflSetScroll(HWND w, int v) { g_pflScroll = max(0, min(pflMaxScroll(w), v)); InvalidateRect(w, nullptr, FALSE); }
// кадр панели: без анимации - как есть; в анимации - нарисованная панель накладывается на кадр профиля
// с прозрачностью, сдвигом от своего края и масштабом (сглаженные углы через TextureBrush)
static void pfPanFrameBlt(HDC dc, HWND w, int W, int H) {
    if (g_pfFrDC) {
        RECT wr; GetWindowRect(w, &wr); MapWindowPoints(nullptr, g_pfWnd, (POINT*)&wr, 2);
        BitBlt(dc, 0, 0, W, H, g_pfFrDC, wr.left, wr.top, SRCCOPY);
    } else { Graphics g(dc); drawAppBg(g, W, H, pal()); }
}
static PointF g_pfPanPt[3] = {};  // откуда растёт панель (центр кнопки, в точках профиля): 0 друзья, 1 значки, 2 приватность
static void pfPanPtSet(int kind, const RectF& r) { g_pfPanPt[kind] = PointF(r.X + r.Width / 2, r.Y + r.Height / 2); }
static bool pfPanPtFrom(int kind, int act) { for (auto& h : g_pfHits) if (h.act == act) { pfPanPtSet(kind, h.r); return true; } return false; }
static void pfPanPaint(HWND w, HDC hdc, void (*draw)(HDC, HWND), PfAnimV v, int kind) {
    RECT rc; GetClientRect(w, &rc);
    int W = rc.right, H = rc.bottom;
    HDC mdc = CreateCompatibleDC(hdc); HBITMAP bmp = CreateCompatibleBitmap(hdc, W, H); HGDIOBJ old = SelectObject(mdc, bmp);
    g_pfStagRaw = v.anim && v.opening ? v.raw : -1;
    if (!v.anim || (v.pos >= 0.9995f && v.alpha >= 0.9995f && g_pfStagRaw < 0)) draw(mdc, w);
    else {
        BITMAPINFO bi = {}; bi.bmiHeader.biSize = sizeof(bi.bmiHeader); bi.bmiHeader.biWidth = W; bi.bmiHeader.biHeight = -H;
        bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; bi.bmiHeader.biCompression = BI_RGB;
        void* bits = nullptr;
        HDC ldc = CreateCompatibleDC(hdc); HBITMAP lbm = CreateDIBSection(hdc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0); HGDIOBJ lold = SelectObject(ldc, lbm);
        pfPanFrameBlt(mdc, w, W, H);
        if (v.opening) {  // «Из кнопки»: масштаб 0,04 -> 1 вокруг кнопки, скругление тает, проявление
            float p = v.pos, sc = 0.04f + 0.96f * p;
            RECT wr; GetWindowRect(w, &wr); MapWindowPoints(nullptr, g_pfWnd, (POINT*)&wr, 2);
            REAL ax = g_pfPanPt[kind].X - wr.left, ay = g_pfPanPt[kind].Y - wr.top;
            if (g_pfPanPt[kind].X == 0 && g_pfPanPt[kind].Y == 0) { ax = W / 2.0f; ay = 0; }
            g_pfPanSc = sc; g_pfPanX0 = ax - ax * sc; g_pfPanY0 = ay - ay * sc;
            draw(ldc, w);
            g_pfPanSc = 0;
            SelectObject(ldc, lold);
            if (v.alpha > 0.004f) {
                Bitmap lb(lbm, nullptr);
                Graphics g(mdc);
                g.SetSmoothingMode(SmoothingModeAntiAlias);
                g.SetInterpolationMode(InterpolationModeBilinear);
                g.SetPixelOffsetMode(PixelOffsetModeHalf);
                g.TranslateTransform(ax, ay); g.ScaleTransform(sc, sc); g.TranslateTransform(-ax, -ay);
                ColorMatrix cm = {{{1,0,0,0,0},{0,1,0,0,0},{0,0,1,0,0},{0,0,0,v.alpha,0},{0,0,0,0,1}}};
                ImageAttributes ia; ia.SetColorMatrix(&cm);
                TextureBrush tb(&lb, RectF(0, 0, (REAL)W, (REAL)H), &ia);
                REAL rad = min(min(W, H) / 2.0f - 1, FS(12) + (1 - p) * FS(160));
                GraphicsPath gp; roundPath(gp, 0.5f, 0.5f, W - 1.0f, H - 1.0f, rad);
                g.FillPath(&tb, &gp);
            }
        } else {  // «Шторка»: видимая часть с мягким краем 90 точек уходит к краю (друзья - к правому, остальные - к левому)
            draw(ldc, w);
            SelectObject(ldc, lold);
            GdiFlush();
            float F = FS(90), h = v.pos * (W + F);
            bool right = kind == 0;
            std::vector<BYTE> ca(W);
            for (int x = 0; x < W; ++x) {
                float xx = right ? (float)(W - 1 - x) : (float)x, a = xx <= h - F ? 1.0f : xx >= h ? 0.0f : (h - xx) / F;
                ca[x] = (BYTE)lroundf(a * 255);
            }
            BYTE* px = (BYTE*)bits;
            for (int y = 0; y < H; ++y) {
                BYTE* row = px + (size_t)y * W * 4;
                for (int x = 0; x < W; ++x) {
                    unsigned a = ca[x]; BYTE* q = row + x * 4;
                    if (a == 255) { q[3] = 255; continue; }
                    q[0] = (BYTE)(q[0] * a / 255); q[1] = (BYTE)(q[1] * a / 255); q[2] = (BYTE)(q[2] * a / 255); q[3] = (BYTE)a;
                }
            }
            HGDIOBJ o2 = SelectObject(ldc, lbm);
            BLENDFUNCTION bf = {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
            AlphaBlend(mdc, 0, 0, W, H, ldc, 0, 0, W, H, bf);
            SelectObject(ldc, o2);
        }
        DeleteDC(ldc); DeleteObject(lbm);
    }
    g_pfStagRaw = -1;
    BitBlt(hdc, 0, 0, W, H, mdc, 0, 0, SRCCOPY);
    SelectObject(mdc, old); DeleteObject(bmp); DeleteDC(mdc);
}
// лесенка при открытии: строка/значок проявляется - поверх ещё не проявленной части заливка цветом панели
static void pfStagFade(Graphics& g, const RectF& r, float sk) {
    if (sk >= 0.999f) return;
    SolidBrush b(Color((BYTE)lroundf((1 - sk) * 255), 15, 16, 20));
    g.FillRectangle(&b, r);
}
static void pflDraw(HDC mdc, HWND w) {
    RECT rc; GetClientRect(w, &rc);
        {
            Graphics g(mdc); g.SetSmoothingMode(SmoothingModeAntiAlias); g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
            const Pal& P = pal();
            pfPanelBg(g, w, P);
            Font fl(g_ffSemi, FS(11.5f), g_semiStyle, UnitPixel), fs(g_ffUI, FS(13), FontStyleRegular, UnitPixel), fx(g_ffUI, FS(11.5f), FontStyleRegular, UnitPixel);
            std::wstring hd = std::wstring(T(L"ДРУЗЬЯ")) + L"  " + std::to_wstring(g_pf.frN);
            drawTextIn(g, hd.c_str(), &fl, P.muted, RectF(FS(16), FS(14), rc.right - FS(56), FS(20)));
            pfSideXDraw(g, P, pfSideXRect(w), g_pflXHot, 1);
            REAL top = pflTop(), view = rc.bottom - top - FS(10);
            RectF clip(0, top, (REAL)rc.right, view);
            g.SetClip(clip);
            REAL y = top - g_pflScroll;
            for (size_t i = 0; i < g_pf.fr.size(); ++i, y += pflRowH()) {
                if (y + pflRowH() < top || y > top + view) continue;
                auto& m = g_pf.fr[i];
                float sk = pfStagK((int)i - g_pflScroll / (int)pflRowH());
                RectF rr(FS(8), y, rc.right - FS(24), pflRowH() - FS(4));
                if ((int)i == g_pflHot) fillRound(g, withA(P.text, 16), rr, FS(8));
                RectF ar(rr.X + FS(4), rr.Y + FS(5), FS(30), FS(30));
                frAvatar(g, P, m.av, m.nick, ar, nullptr, false);
                Color dc = m.st == 2 ? P.go : m.st == 3 ? P.bad : m.st == 1 ? Color(255, 59, 130, 246) : Color(255, 75, 79, 88);
                fillCircle(g, Color(255, 22, 23, 28), ar.GetRight() - FS(2), ar.GetBottom() - FS(2), FS(5.5f));
                fillCircle(g, dc, ar.GetRight() - FS(2), ar.GetBottom() - FS(2), FS(3.8f));
                {   // 15.12: значки у ника
                    auto bl = bdList(m.bd);
                    REAL bs = FS(17), bw = bl.size() * (bs + FS(3)), mx = rr.Width - FS(46) - (bw ? bw + FS(4) : 0);
                    drawTextFit(g, m.nick.c_str(), &fs, P.text, RectF(rr.X + FS(42), rr.Y + FS(3), mx, FS(18)), 0);
                    REAL bx = rr.X + FS(42) + min(mx, frMeasure(m.nick, &fs)) + FS(5);
                    for (auto& k : bl) { bdDraw(g, k, RectF(bx, rr.Y + FS(3.5f), bs, bs)); bx += bs + FS(3); }
                }
                std::wstring sl = m.st == 2 ? T(L"в рейде") : m.st == 3 ? T(L"в сети") : m.st == 1 ? T(L"в сети") : (m.seen > 0 ? std::wstring(T(L"был ")) + frAgo(m.seen / 1000.0) : std::wstring(T(L"не в сети")));
                drawTextFit(g, sl.c_str(), &fx, m.st == 2 ? P.go : P.muted, RectF(rr.X + FS(42), rr.Y + FS(21), rr.Width - FS(46), FS(16)), 0);
                pfStagFade(g, RectF(rr.X - FS(2), rr.Y - FS(1), rr.Width + FS(4), rr.Height + FS(2)), sk);
            }
            g.ResetClip();
            RectF tr, b = pflBar(w, &tr);
            if (b.Width > 0) { fillRound(g, withA(P.text, 14), tr, FS(3)); fillRound(g, withA(P.text, g_pflDrag ? 150 : 90), b, FS(3)); }
        }
}
static LRESULT CALLBACK pflProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC hdc = BeginPaint(w, &ps);
        pfPanPaint(w, hdc, pflDraw, pfAnimNow(g_pflAnimAt, g_pflClosing), 0);
        EndPaint(w, &ps);
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_MOUSEWHEEL: pflSetScroll(w, g_pflScroll - GET_WHEEL_DELTA_WPARAM(wp) * (int)pflRowH() / 120); return 0;
    case WM_MOUSEMOVE: {
        REAL x = (short)LOWORD(lp), y = (short)HIWORD(lp);
        if (g_pflDrag) {  // тянем бегунок
            RectF tr, b = pflBar(w, &tr);
            REAL span = tr.Height - b.Height;
            if (span > 0) pflSetScroll(w, (int)((y - g_pflGrab - tr.Y) / span * pflMaxScroll(w)));
            return 0;
        }
        RECT rc; GetClientRect(w, &rc);
        bool xh = pfSideXRect(w).Contains(x, y);
        if (xh != g_pflXHot) { g_pflXHot = xh; InvalidateRect(w, nullptr, FALSE); }
        int h = -1;
        if (y >= pflTop() && x < rc.right - FS(14)) { int i = (int)((y - pflTop() + g_pflScroll) / pflRowH()); if (i >= 0 && i < (int)g_pf.fr.size()) h = i; }
        if (h != g_pflHot) { g_pflHot = h; InvalidateRect(w, nullptr, FALSE); }
        SetCursor(LoadCursorW(nullptr, h >= 0 || xh ? IDC_HAND : IDC_ARROW));
        TRACKMOUSEEVENT t = {sizeof(t), TME_LEAVE, w, 0}; TrackMouseEvent(&t);
        return 0;
    }
    case WM_MOUSELEAVE: if (g_pflHot != -1 || g_pflXHot) { g_pflHot = -1; g_pflXHot = false; InvalidateRect(w, nullptr, FALSE); } return 0;
    case WM_SETCURSOR: if (LOWORD(lp) == HTCLIENT) return TRUE; break;
    case WM_LBUTTONDOWN: {
        REAL x = (short)LOWORD(lp), y = (short)HIWORD(lp);
        if (pfSideXRect(w).Contains(x, y)) { pflHide(); return 0; }
        RectF tr, b = pflBar(w, &tr);
        if (b.Width > 0 && x >= tr.X - FS(6)) {  // полоса прокрутки: за бегунок - тянуть, мимо - бегунок серединой под курсор
            if (!b.Contains(x, y) || y < b.Y || y > b.GetBottom()) { REAL span = tr.Height - b.Height; if (span > 0) pflSetScroll(w, (int)((y - b.Height / 2 - tr.Y) / span * pflMaxScroll(w))); b = pflBar(w, &tr); }
            g_pflDrag = true; g_pflGrab = y - b.Y; SetCapture(w); InvalidateRect(w, nullptr, FALSE);
            return 0;
        }
        if (g_pflHot >= 0 && g_pflHot < (int)g_pf.fr.size()) {
            std::wstring id = g_pf.fr[g_pflHot].id;
            pflHide();
            if (!id.empty()) { std::wstring oid = id == g_accId ? std::wstring(L"me") : id; g_pfEdit = false; pfPendReset(); frOpenProfile(oid); }
        }
        return 0;
    }
    case WM_LBUTTONUP: if (g_pflDrag) { g_pflDrag = false; ReleaseCapture(); InvalidateRect(w, nullptr, FALSE); } return 0;
    case WM_CAPTURECHANGED: g_pflDrag = false; return 0;
    case WM_KEYDOWN: if (wp == VK_ESCAPE) pflHide(); return 0;
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_TIMER:
        if (wp == 77) {
            bool done = g_pflAnimAt && GetTickCount64() - g_pflAnimAt >= (ULONGLONG)(g_pflClosing ? PFL_OUT_MS : PFL_IN_MS);
            if (done && g_pflClosing) { DestroyWindow(w); return 0; }
            if (done) { g_pflAnimAt = 0; KillTimer(w, 77); }
            pflApplyRgn(w); InvalidateRect(w, nullptr, FALSE);
        }
        return 0;
    case WM_DESTROY:
        if (g_pflWnd == w) { g_pflWnd = nullptr; g_pflClosing = false; g_pflAnimAt = 0; g_pflDrag = false; pfSwapGo(); }  // уехали друзья - выезжает другая панель
        return 0;
    }
    return DefWindowProcW(w, msg, wp, lp);
}
static void pflShow() {
    g_pfSwap = 0;
    if (g_pflWnd) { if (g_pflClosing) { float e = pflAnimE(); g_pflClosing = false; g_pflAnimAt = pfAnimTurn(e, false); SetTimer(g_pflWnd, 77, 10, nullptr); } else pflHide(); return; }
    if (!g_pfWnd || g_pf.fr.empty()) return;
    if (g_pfbWnd) { g_pfSwap = 1; pfbHide(); return; }  // открыта панель значков - сначала она уезжает (15.12, решение пользователя)
    if (g_pfvWnd) { g_pfSwap = 1; pfvHide(); return; }
    static bool reg = false;
    if (!reg) {
        WNDCLASSW wc = {}; wc.lpfnWndProc = pflProc; wc.hInstance = g_inst; wc.hCursor = LoadCursorW(nullptr, IDC_ARROW); wc.lpszClassName = L"LockstepPfFriends";
        RegisterClassW(&wc); reg = true;
    }
    pfPanLoad();
    RECT r = pfFrRect();
    g_pflId = g_pf.id; g_pflScroll = 0; g_pflHot = -1; g_pflDrag = false; g_pflClosing = false;
    g_pflWnd = CreateWindowExW(0, L"LockstepPfFriends", L"", WS_CHILD | WS_CLIPSIBLINGS, r.left, r.top, r.right - r.left, r.bottom - r.top, g_pfWnd, nullptr, g_inst, nullptr);
    if (!g_pflWnd) return;
    RedrawWindow(g_pfWnd, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW);  // свежий кадр профиля под панель до первого кадра
    g_pflAnimAt = GetTickCount64();
    pflFollow();
    ShowWindow(g_pflWnd, SW_SHOWNA);
    SetTimer(g_pflWnd, 77, 10, nullptr);
}
// ---------- все значки профиля (15.12): окно справа под списком друзей, 2 столбца, колесо и полоса прокрутки ----------
static ULONGLONG g_pfbAnimAt = 0;
static bool g_pfbLeft = false, g_pfbDrag = false;
static int g_pfbScroll = 0, g_pfbHot = -1;
static REAL g_pfbGrab = 0;
static std::wstring g_pfbId;
static float pfbAnimE() { return pfAnimNow(g_pfbAnimAt, g_pfbClosing).pos; }
static void pfbApplyRgn(HWND w) { SetWindowRgn(w, nullptr, TRUE); }
static void pfbFollow() {
    if (!g_pfbWnd || !g_pfWnd) return;
    RECT r = pfBdRect();
    SetWindowPos(g_pfbWnd, HWND_TOP, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOACTIVATE);
    pfbApplyRgn(g_pfbWnd);
}
static void pfbHide() {
    if (!g_pfbWnd || g_pfbClosing) return;
    float e = pfbAnimE();
    g_pfbClosing = true;
    g_pfbAnimAt = pfAnimTurn(e, true);
    SetTimer(g_pfbWnd, 77, 10, nullptr);
}
static int pfbMaxScroll(HWND w) {
    RECT rc; GetClientRect(w, &rc);
    REAL view = rc.bottom - pfbTop() - FS(10);
    return max(0, (int)(pfbRows() * pfbCellH() - view));
}
static RectF pfbBar(HWND w, RectF* track) {
    RECT rc; GetClientRect(w, &rc);
    REAL top = pfbTop(), view = rc.bottom - top - FS(10), total = pfbRows() * pfbCellH();
    RectF tr((REAL)rc.right - FS(10), top, FS(6), view);
    if (track) *track = tr;
    if (total <= view) return RectF();
    REAL h = max(FS(30), view * view / total), y = top + (view - h) * g_pfbScroll / max(1, pfbMaxScroll(w));
    return RectF(tr.X, y, tr.Width, h);
}
static void pfbSetScroll(HWND w, int v) { g_pfbScroll = max(0, min(pfbMaxScroll(w), v)); InvalidateRect(w, nullptr, FALSE); }
static RectF pfbCell(HWND w, int i) {  // место значка i (без прокрутки)
    RECT rc; GetClientRect(w, &rc);
    int n = pfbCols(w); REAL cw = (rc.right - FS(30)) / n;
    return RectF(FS(8) + (i % n) * cw, pfbTop() + (i / n) * pfbCellH(), cw - FS(4), pfbCellH() - FS(6));
}
static void pfbDraw(HDC mdc, HWND w) {
    RECT rc; GetClientRect(w, &rc);
        {
            Graphics g(mdc); g.SetSmoothingMode(SmoothingModeAntiAlias); g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
            g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
            const Pal& P = pal();
            pfPanelBg(g, w, P);
            Font fl(g_ffSemi, FS(11.5f), g_semiStyle, UnitPixel), fs(g_ffSemi, FS(13), g_semiStyle, UnitPixel), fx(g_ffUI, FS(11.5f), FontStyleRegular, UnitPixel);
            std::wstring hd = std::wstring(T(L"ЗНАЧКИ")) + L"  " + std::to_wstring(g_pf.badges.size());
            drawTextIn(g, hd.c_str(), &fl, P.muted, RectF(FS(16), FS(14), rc.right - FS(56), FS(20)));
            pfSideXDraw(g, P, pfSideXRect(w), g_pfbXHot, 0);
            REAL top = pfbTop(), view = rc.bottom - top - FS(10);
            g.SetClip(RectF(0, top, (REAL)rc.right, view));
            for (int i = 0; i < (int)g_pf.badges.size(); ++i) {
                RectF c = pfbCell(w, i); c.Y -= g_pfbScroll;
                if (c.GetBottom() < top || c.Y > top + view) continue;
                const std::wstring& k = g_pf.badges[i].k;
                bool hot = i == g_pfbHot;
                if (hot) fillRound(g, withA(P.text, 16), c, FS(10));
                float sk = pfStagK(i - (g_pfbScroll / (int)pfbCellH()) * pfbCols(w));  // лесенка при открытии
                REAL is = FS(66);  // 15.12: без подписей - название и описание в подсказке при наведении
                RectF ib(c.X + (c.Width - is) / 2, c.Y + (c.Height - is) / 2, is, is);
                bdShadow(g, ib);
                bdDraw(g, k, ib);
                pfStagFade(g, c, sk);
            }
            g.ResetClip();
            if (g_pfbHot >= 0 && g_pfbHot < (int)g_pf.badges.size()) {  // подсказка: название и описание, под значком (у нижнего края - над ним)
                const std::wstring& k = g_pf.badges[g_pfbHot].k;
                RectF c = pfbCell(w, g_pfbHot); c.Y -= g_pfbScroll;
                REAL tw = min((REAL)rc.right - FS(24), FS(300)), pad = FS(10);
                StringFormat sf; sf.SetAlignment(StringAlignmentCenter);
                RectF m1, m2;
                g.MeasureString(bdTitle(k), -1, &fs, RectF(0, 0, tw - pad * 2, 400), &sf, &m1);
                if (*bdDesc(k)) g.MeasureString(bdDesc(k), -1, &fx, RectF(0, 0, tw - pad * 2, 400), &sf, &m2);
                REAL th = pad * 2 + m1.Height + (m2.Height > 0 ? FS(2) + m2.Height : 0);
                REAL ty = c.GetBottom() - FS(2);
                if (ty + th > rc.bottom - FS(6)) ty = c.Y - th + FS(2);
                ty = max(ty, top);
                RectF tb(max(FS(12), min(c.X + c.Width / 2 - tw / 2, rc.right - FS(18) - tw)), ty, tw, th);
                fillRound(g, Color(240, 22, 24, 30), tb, FS(10));
                strokeRound(g, withA(P.text, 40), 1.0f, tb, FS(10));
                SolidBrush b1(P.text), b2(P.muted);
                g.DrawString(bdTitle(k), -1, &fs, RectF(tb.X + pad, tb.Y + pad, tw - pad * 2, m1.Height + 2), &sf, &b1);
                if (m2.Height > 0) g.DrawString(bdDesc(k), -1, &fx, RectF(tb.X + pad, tb.Y + pad + m1.Height + FS(2), tw - pad * 2, m2.Height + 2), &sf, &b2);
            }
            RectF tr, b = pfbBar(w, &tr);
            if (b.Width > 0) { fillRound(g, withA(P.text, 14), tr, FS(3)); fillRound(g, withA(P.text, g_pfbDrag ? 150 : 90), b, FS(3)); }
        }
}
static LRESULT CALLBACK pfbProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC hdc = BeginPaint(w, &ps);
        pfPanPaint(w, hdc, pfbDraw, pfAnimNow(g_pfbAnimAt, g_pfbClosing), 1);
        EndPaint(w, &ps);
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_MOUSEWHEEL: pfbSetScroll(w, g_pfbScroll - GET_WHEEL_DELTA_WPARAM(wp) * (int)(pfbCellH() * 0.6f) / 120); return 0;
    case WM_MOUSEMOVE: {
        REAL x = (short)LOWORD(lp), y = (short)HIWORD(lp);
        if (g_pfbDrag) {
            RectF tr, b = pfbBar(w, &tr);
            REAL span = tr.Height - b.Height;
            if (span > 0) pfbSetScroll(w, (int)((y - g_pfbGrab - tr.Y) / span * pfbMaxScroll(w)));
            return 0;
        }
        bool xh = pfSideXRect(w).Contains(x, y);
        if (xh != g_pfbXHot) { g_pfbXHot = xh; InvalidateRect(w, nullptr, FALSE); }
        SetCursor(LoadCursorW(nullptr, xh ? IDC_HAND : IDC_ARROW));
        int h = -1;
        if (y >= pfbTop())
            for (int i = 0; i < (int)g_pf.badges.size(); ++i) { RectF c = pfbCell(w, i); c.Y -= g_pfbScroll; if (c.Contains(x, y)) { h = i; break; } }
        if (h != g_pfbHot) { g_pfbHot = h; InvalidateRect(w, nullptr, FALSE); }
        TRACKMOUSEEVENT t = {sizeof(t), TME_LEAVE, w, 0}; TrackMouseEvent(&t);
        return 0;
    }
    case WM_MOUSELEAVE: if (g_pfbHot != -1 || g_pfbXHot) { g_pfbHot = -1; g_pfbXHot = false; InvalidateRect(w, nullptr, FALSE); } return 0;
    case WM_SETCURSOR: if (LOWORD(lp) == HTCLIENT) return TRUE; break;
    case WM_LBUTTONDOWN: {
        REAL x = (short)LOWORD(lp), y = (short)HIWORD(lp);
        if (pfSideXRect(w).Contains(x, y)) { pfbHide(); return 0; }
        RectF tr, b = pfbBar(w, &tr);
        if (b.Width > 0 && x >= tr.X - FS(6)) {
            if (!b.Contains(x, y) || y < b.Y || y > b.GetBottom()) { REAL span = tr.Height - b.Height; if (span > 0) pfbSetScroll(w, (int)((y - b.Height / 2 - tr.Y) / span * pfbMaxScroll(w))); b = pfbBar(w, &tr); }
            g_pfbDrag = true; g_pfbGrab = y - b.Y; SetCapture(w); InvalidateRect(w, nullptr, FALSE);
        }
        return 0;
    }
    case WM_LBUTTONUP: if (g_pfbDrag) { g_pfbDrag = false; ReleaseCapture(); InvalidateRect(w, nullptr, FALSE); } return 0;
    case WM_CAPTURECHANGED: g_pfbDrag = false; return 0;
    case WM_KEYDOWN: if (wp == VK_ESCAPE) pfbHide(); return 0;
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_TIMER:
        if (wp == 77) {
            bool done = g_pfbAnimAt && GetTickCount64() - g_pfbAnimAt >= (ULONGLONG)(g_pfbClosing ? PFL_OUT_MS : PFL_IN_MS);
            if (done && g_pfbClosing) { DestroyWindow(w); return 0; }
            if (done) { g_pfbAnimAt = 0; KillTimer(w, 77); }
            pfbApplyRgn(w); InvalidateRect(w, nullptr, FALSE);
        }
        return 0;
    case WM_DESTROY:
        if (g_pfbWnd == w) { g_pfbWnd = nullptr; g_pfbClosing = false; g_pfbAnimAt = 0; g_pfbDrag = false; pfSwapGo(); }  // уехали значки - выезжает другая панель
        return 0;
    }
    return DefWindowProcW(w, msg, wp, lp);
}
static void pfbShow() {
    g_pfSwap = 0;
    if (g_pfbWnd) { if (g_pfbClosing) { float e = pfbAnimE(); g_pfbClosing = false; g_pfbAnimAt = pfAnimTurn(e, false); SetTimer(g_pfbWnd, 77, 10, nullptr); } else pfbHide(); return; }
    if (!g_pfWnd || g_pf.badges.empty()) return;
    if (g_pflWnd) { g_pfSwap = 2; pflHide(); return; }  // открыт список друзей - сначала он уезжает
    if (g_pfvWnd) { g_pfSwap = 2; pfvHide(); return; }
    static bool reg = false;
    if (!reg) {
        WNDCLASSW wc = {}; wc.lpfnWndProc = pfbProc; wc.hInstance = g_inst; wc.hCursor = LoadCursorW(nullptr, IDC_ARROW); wc.lpszClassName = L"LockstepPfBadges";
        RegisterClassW(&wc); reg = true;
    }
    pfPanLoad();
    RECT r = pfBdRect();
    g_pfbId = g_pf.id; g_pfbScroll = 0; g_pfbHot = -1; g_pfbDrag = false; g_pfbClosing = false;
    g_pfbWnd = CreateWindowExW(0, L"LockstepPfBadges", L"", WS_CHILD | WS_CLIPSIBLINGS, r.left, r.top, r.right - r.left, r.bottom - r.top, g_pfWnd, nullptr, g_inst, nullptr);
    if (!g_pfbWnd) return;
    RedrawWindow(g_pfWnd, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW);
    g_pfbAnimAt = GetTickCount64();
    pfbFollow();
    ShowWindow(g_pfbWnd, SW_SHOWNA);
    SetTimer(g_pfbWnd, 77, 10, nullptr);
}
// ---------- настройки приватности (15.12): панель сверху во всю ширину, как у значков; 5 строк, выбор Друзья / Все / Никто.
// Выбранное хранится в g_pfPPv и уходит на сервер по «Применить». Значения: 0 все, 1 друзья, 2 никто.
static ULONGLONG g_pfvAnimAt = 0;
static int g_pfvHot = -1;      // строка*10 + вариант, 99 - стрелка
static int g_pfvPrev[5] = {-1, -1, -1, -1, -1};
static ULONGLONG g_pfvDotAt[5] = {};
static const int PFV_ORD[3] = {1, 0, 2};  // порядок на экране: Друзья, Все, Никто
static const wchar_t* PFV_Q[5] = {L"Кто может видеть мой список друзей", L"Кто видит привязанные аккаунты",
    L"Кому доступна информация о частых напарниках", L"Кто может видеть комментарии", L"Кто может оставлять комментарии"};
static const wchar_t* PFV_V[3] = {L"Все", L"Друзья", L"Никто"};
#define PFV_RH FS(42)
#define PFV_TOP FS(38)
static RECT pfPvRect() {
    RECT rc; GetClientRect(g_pfWnd, &rc);
    // компактно (16.12): ширина по содержимому, у правого края (там кнопка), высота - ровно 5 строк
    int m = (int)FS((REAL)g_pfPanM), t = (int)FS(52), w = min((int)(rc.right - 2 * m), (int)FS(650));
    int h = (int)(PFV_TOP + 5 * PFV_RH + FS(34));
    return {rc.right - m - w, t, rc.right - m, min((int)rc.bottom - m, t + h)};
}
static int pfvCur(int r) { int c = g_pfPPv[r] >= 0 ? g_pfPPv[r] : g_pf.pv[r]; return c < 0 || c > 2 ? 1 : c; }
static RectF pfvOpt(HWND w, int r, int i, RectF* grp = nullptr) {  // вариант i (по порядку на экране) в строке r
    RECT rc; GetClientRect(w, &rc);
    Font fo(g_ffUI, FS(12.5f), FontStyleRegular, UnitPixel);
    REAL ow[3], tot = FS(6) + FS(4);
    for (int k = 0; k < 3; ++k) { ow[k] = FS(7) + FS(15) + FS(6) + frMeasure(T(PFV_V[PFV_ORD[k]]), &fo) + FS(9); tot += ow[k]; }
    REAL ry = PFV_TOP + r * PFV_RH, gx = rc.right - FS(16) - tot, gy = ry + (PFV_RH - FS(30)) / 2;
    if (grp) *grp = RectF(gx, gy, tot, FS(30));
    REAL x = gx + FS(3);
    for (int k = 0; k < i; ++k) x += ow[k] + FS(2);
    return RectF(x, gy + FS(3), ow[i], FS(24));
}
static float pfvDotK(int r, int v) {  // насколько залита точка варианта v (0..1), с пружинкой
    int cur = pfvCur(r);
    float t = g_pfvDotAt[r] ? (GetTickCount64() - g_pfvDotAt[r]) / 1.0f : 1e9f;
    if (v == cur) {
        if (g_pfvPrev[r] < 0 || t >= 300) return 1;
        float u = t / 300 - 1, s2 = 1.70158f * 1.2f;
        return u * u * ((s2 + 1) * u + s2) + 1;
    }
    if (v == g_pfvPrev[r] && t < 180) { float u = t / 180; return 1 - u * u; }
    return 0;
}
static void pfvDraw(HDC mdc, HWND w) {
    RECT rc; GetClientRect(w, &rc);
    Graphics g(mdc); g.SetSmoothingMode(SmoothingModeAntiAlias); g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
    const Pal& P = pal();
    pfPanelBg(g, w, P);
    Font fl(g_ffSemi, FS(11.5f), g_semiStyle, UnitPixel), fq(g_ffUI, FS(13.5f), FontStyleRegular, UnitPixel),
         fo(g_ffUI, FS(12.5f), FontStyleRegular, UnitPixel), fx(g_ffUI, FS(11.5f), FontStyleRegular, UnitPixel);
    drawTextIn(g, T(L"НАСТРОЙКИ ПРИВАТНОСТИ"), &fl, P.muted, RectF(FS(16), FS(12), rc.right - FS(56), FS(18)));
    pfSideXDraw(g, P, pfSideXRect(w), g_pfvHot == 99, 0);
    for (int r = 0; r < 5; ++r) {
        REAL ry = PFV_TOP + r * PFV_RH;
        RectF row(FS(18), ry, rc.right - FS(34), PFV_RH);
        if (r) { SolidBrush ln(Color(13, 255, 255, 255)); g.FillRectangle(&ln, RectF(row.X - FS(8), ry, row.Width + FS(16), 1)); }
        RectF grp; pfvOpt(w, r, 0, &grp);
        drawTextFit(g, T(PFV_Q[r]), &fq, Color(255, 223, 226, 232), RectF(row.X, ry, grp.X - row.X - FS(12), PFV_RH), 0);
        fillRound(g, Color(8, 255, 255, 255), grp, FS(9));
        strokeRound(g, Color(26, 255, 255, 255), 1.0f, grp, FS(9));
        int cur = pfvCur(r);
        for (int i = 0; i < 3; ++i) {
            int v = PFV_ORD[i];
            RectF o = pfvOpt(w, r, i);
            bool hot = g_pfvHot == r * 10 + i, on = cur == v;
            if (hot) fillRound(g, Color(15, 255, 255, 255), o, FS(7));
            REAL dx = o.X + FS(7) + FS(7.5f), dy = o.Y + o.Height / 2, dr = FS(7.5f);
            fillCircle(g, Color(10, 255, 255, 255), dx, dy, dr);
            Pen ring(Color(hot ? 140 : 77, 255, 255, 255), FS(1.5f));
            g.DrawEllipse(&ring, dx - dr + FS(0.75f), dy - dr + FS(0.75f), dr * 2 - FS(1.5f), dr * 2 - FS(1.5f));
            float k = pfvDotK(r, v);
            if (k > 0.01f) {
                REAL kr = dr * k;
                fillCircle(g, Color((BYTE)min(255.0f, 46 * k), 59, 130, 246), dx, dy, kr + FS(3));
                LinearGradientBrush bl(PointF(dx, dy - kr - 1), PointF(dx, dy + kr + 1), Color(255, 74, 142, 248), Color(255, 42, 95, 196));
                g.FillEllipse(&bl, dx - kr, dy - kr, kr * 2, kr * 2);
                fillCircle(g, Color(255, 255, 255, 255), dx, dy, FS(2.5f) * min(1.0f, k));
            }
            drawTextIn(g, T(PFV_V[v]), &fo, on || hot ? Color(255, 255, 255, 255) : Color(255, 174, 179, 188),
                       RectF(o.X + FS(7) + FS(15) + FS(6), o.Y, o.Width - FS(28), o.Height), 0);
        }
        pfStagFade(g, RectF(row.X - FS(8), ry + 1, row.Width + FS(16), PFV_RH - 1), pfStagK(r));
    }
    drawTextIn(g, T(L"Изменения сохранятся по кнопке «Применить»."), &fx, P.muted, RectF(FS(18), rc.bottom - FS(12) - FS(18), rc.right - FS(36), FS(18)));
}
static void pfvFollow() {
    if (!g_pfvWnd || !g_pfWnd) return;
    RECT r = pfPvRect();
    SetWindowPos(g_pfvWnd, HWND_TOP, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOACTIVATE);
}
static void pfvHide() {
    if (!g_pfvWnd || g_pfvClosing) return;
    float e = pfAnimNow(g_pfvAnimAt, false).pos;
    g_pfvClosing = true;
    g_pfvAnimAt = pfAnimTurn(e, true);
    SetTimer(g_pfvWnd, 77, 10, nullptr);
    if (g_pfWnd) InvalidateRect(g_pfWnd, nullptr, FALSE);
}
static bool pfvIsOpen() { return g_pfvWnd && !g_pfvClosing; }
static LRESULT CALLBACK pfvProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC hdc = BeginPaint(w, &ps);
        pfPanPaint(w, hdc, pfvDraw, pfAnimNow(g_pfvAnimAt, g_pfvClosing), 2);
        EndPaint(w, &ps);
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_MOUSEMOVE: {
        REAL x = (short)LOWORD(lp), y = (short)HIWORD(lp);
        int h = pfSideXRect(w).Contains(x, y) ? 99 : -1;
        for (int r = 0; r < 5 && h < 0; ++r) for (int i = 0; i < 3; ++i) if (pfvOpt(w, r, i).Contains(x, y)) { h = r * 10 + i; break; }
        if (h != g_pfvHot) { g_pfvHot = h; InvalidateRect(w, nullptr, FALSE); }
        SetCursor(LoadCursorW(nullptr, h >= 0 ? IDC_HAND : IDC_ARROW));
        TRACKMOUSEEVENT t = {sizeof(t), TME_LEAVE, w, 0}; TrackMouseEvent(&t);
        return 0;
    }
    case WM_MOUSELEAVE: if (g_pfvHot != -1) { g_pfvHot = -1; InvalidateRect(w, nullptr, FALSE); } return 0;
    case WM_SETCURSOR: if (LOWORD(lp) == HTCLIENT) return TRUE; break;
    case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK: {
        REAL x = (short)LOWORD(lp), y = (short)HIWORD(lp);
        if (pfSideXRect(w).Contains(x, y)) { pfvHide(); return 0; }
        for (int r = 0; r < 5; ++r) for (int i = 0; i < 3; ++i) if (pfvOpt(w, r, i).Contains(x, y)) {
            int v = PFV_ORD[i], cur = pfvCur(r);
            if (v != cur) {
                g_pfvPrev[r] = cur; g_pfvDotAt[r] = GetTickCount64();
                g_pfPPv[r] = v;
                SetTimer(w, 78, 15, nullptr);
                InvalidateRect(w, nullptr, FALSE);
            }
            return 0;
        }
        return 0;
    }
    case WM_KEYDOWN: if (wp == VK_ESCAPE) pfvHide(); return 0;
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_TIMER:
        if (wp == 77) {
            bool done = g_pfvAnimAt && GetTickCount64() - g_pfvAnimAt >= (ULONGLONG)(g_pfvClosing ? PFL_OUT_MS : PFL_IN_MS);
            if (done && g_pfvClosing) { DestroyWindow(w); return 0; }
            if (done) { g_pfvAnimAt = 0; KillTimer(w, 77); }
            InvalidateRect(w, nullptr, FALSE);
        } else if (wp == 78) {
            bool any = false;
            for (int r = 0; r < 5; ++r) if (g_pfvDotAt[r] && GetTickCount64() - g_pfvDotAt[r] < 320) any = true;
            if (!any) KillTimer(w, 78);
            InvalidateRect(w, nullptr, FALSE);
        }
        return 0;
    case WM_DESTROY:
        if (g_pfvWnd == w) {
            g_pfvWnd = nullptr; g_pfvClosing = false; g_pfvAnimAt = 0;
            if (g_pfWnd) InvalidateRect(g_pfWnd, nullptr, FALSE);
            pfSwapGo();
        }
        return 0;
    }
    return DefWindowProcW(w, msg, wp, lp);
}
static void pfvShow() {
    g_pfSwap = 0;
    if (g_pfvWnd) { if (g_pfvClosing) { float e = pfAnimNow(g_pfvAnimAt, true).pos; g_pfvClosing = false; g_pfvAnimAt = pfAnimTurn(e, false); SetTimer(g_pfvWnd, 77, 10, nullptr); InvalidateRect(g_pfWnd, nullptr, FALSE); } else pfvHide(); return; }
    if (!g_pfWnd || !g_pfEdit) return;
    if (g_pflWnd) { g_pfSwap = 3; pflHide(); return; }
    if (g_pfbWnd) { g_pfSwap = 3; pfbHide(); return; }
    static bool reg = false;
    if (!reg) {
        WNDCLASSW wc = {}; wc.lpfnWndProc = pfvProc; wc.hInstance = g_inst; wc.hCursor = LoadCursorW(nullptr, IDC_ARROW); wc.lpszClassName = L"LockstepPfPriv";
        RegisterClassW(&wc); reg = true;
    }
    pfPanLoad();
    RECT r = pfPvRect();
    g_pfvHot = -1; g_pfvClosing = false;
    for (int i = 0; i < 5; ++i) { g_pfvPrev[i] = -1; g_pfvDotAt[i] = 0; }
    g_pfvWnd = CreateWindowExW(0, L"LockstepPfPriv", L"", WS_CHILD | WS_CLIPSIBLINGS, r.left, r.top, r.right - r.left, r.bottom - r.top, g_pfWnd, nullptr, g_inst, nullptr);
    if (!g_pfvWnd) return;
    RedrawWindow(g_pfWnd, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW);
    g_pfvAnimAt = GetTickCount64();
    pfvFollow();
    ShowWindow(g_pfvWnd, SW_SHOWNA);
    SetTimer(g_pfvWnd, 77, 10, nullptr);
}
static void pfSwapGo() {  // закрылась одна панель - открыть ту, что ждала
    int s2 = g_pfSwap; g_pfSwap = 0;
    if (s2 == 1) pflShow(); else if (s2 == 2) pfbShow(); else if (s2 == 3) pfvShow();
}
// открыта (или вот-вот откроется после смены) панель друзей или значков
static bool pfPanelOpen() {
    return g_pfSwap || (g_pflWnd && !g_pflClosing) || (g_pfbWnd && !g_pfbClosing) || (g_pfvWnd && !g_pfvClosing);
}
static void pfPanelsClose() {  // закрыть с анимацией, отменить отложенное открытие
    g_pfSwap = 0;
    pflHide(); pfbHide(); pfvHide();
}
static HDC g_pfBufDC = nullptr; static HBITMAP g_pfBuf = nullptr; static int g_pfBufW = 0, g_pfBufH = 0; static HGDIOBJ g_pfBufOld = nullptr;  // кэш бэкбуфера профиля
static void pfFreeBuf() {
    if (g_pfBufDC) { if (g_pfBufOld) SelectObject(g_pfBufDC, g_pfBufOld); DeleteDC(g_pfBufDC); g_pfBufDC = nullptr; }
    if (g_pfBuf) { DeleteObject(g_pfBuf); g_pfBuf = nullptr; }
    g_pfBufW = g_pfBufH = 0; g_pfBufOld = nullptr;
}
static LRESULT CALLBACK pfProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_PF_BNMENU: if (wp == 0) pkShow(0); else if (wp >= 1 && wp <= 4) pkShow((int)wp); else InvalidateRect(w, nullptr, FALSE); return 0;
    // как в Windows: окно дотащили курсором до верхнего края экрана и отпустили - развернуть
    case WM_ENTERSIZEMOVE: g_pfMoving = false; GetWindowRect(w, &g_pfMoveStart); break;
    case WM_MOVING: g_pfMoving = true; break;

    case WM_EXITSIZEMOVE: {
        if (PF_FIXED || !g_pfMoving || pfMaxed()) break;
        g_pfMoving = false;
        POINT c; GetCursorPos(&c);
        MONITORINFO mi = {sizeof(mi)};
        GetMonitorInfoW(MonitorFromPoint(c, MONITOR_DEFAULTTONEAREST), &mi);
        if (c.y <= mi.rcWork.top + 2) {  // вернётся (кнопкой, двойным щелчком или перетаскиванием) туда, где стояло до перетаскивания
            g_pfRestore = g_pfMoveStart;
            RECT wa = mi.rcWork;
            SetWindowPos(w, nullptr, wa.left, wa.top, wa.right - wa.left, wa.bottom - wa.top, SWP_NOZORDER | SWP_NOACTIVATE);
            g_pfScroll = 0;
            InvalidateRect(w, nullptr, FALSE);
        }
        break;
    }
    case WM_PAINT: {
        if (g_pflWnd && g_pf.loaded && g_pf.id != g_pflId) pflHide();  // открыли другой профиль - список чужих друзей уезжает
        if (g_pfbWnd && g_pf.loaded && g_pf.id != g_pfbId) pfbHide();
        if (g_pfvWnd && !g_pfEdit) pfvHide();
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(w, &ps);
        RECT rc;
        GetClientRect(w, &rc);
        if (!g_pfBufDC || g_pfBufW != rc.right || g_pfBufH != rc.bottom) {  // кэш бэкбуфера: битмап не на каждый кадр, только при смене размера
            pfFreeBuf();
            g_pfBufDC = CreateCompatibleDC(hdc);
            g_pfBuf = CreateCompatibleBitmap(hdc, rc.right, rc.bottom);
            g_pfBufOld = SelectObject(g_pfBufDC, g_pfBuf);
            g_pfBufW = rc.right; g_pfBufH = rc.bottom;
        }
        HDC mdc = g_pfBufDC;
        {
            Graphics g(mdc);
            g.SetSmoothingMode(SmoothingModeAntiAlias);
            g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
            g_dwDC = mdc; g_dwRc = rc;  // комментарии - DirectWrite (цветные смайлики)
            pfLayout(&g);
            g_dwDC = nullptr;
        }
        pfFrameKeep(mdc, rc);
        BitBlt(hdc, 0, 0, rc.right, rc.bottom, mdc, 0, 0, SRCCOPY);
        EndPaint(w, &ps);
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_NCHITTEST: {  // своя рамка: тянуть за края и углы (не в развёрнутом виде)
        LRESULT hit = DefWindowProcW(w, msg, wp, lp);
        if (PF_FIXED || hit != HTCLIENT || pfMaxed()) return hit;
        POINT p = {(short)LOWORD(lp), (short)HIWORD(lp)};
        RECT r; GetWindowRect(w, &r);
        int b = (int)FS(6);
        bool L = p.x < r.left + b, R = p.x >= r.right - b, T_ = p.y < r.top + b, B = p.y >= r.bottom - b;
        if (T_ && L) return HTTOPLEFT;
        if (T_ && R) return HTTOPRIGHT;
        if (B && L) return HTBOTTOMLEFT;
        if (B && R) return HTBOTTOMRIGHT;
        if (L) return HTLEFT;
        if (R) return HTRIGHT;
        if (T_) return HTTOP;
        if (B) return HTBOTTOM;
        return hit;
    }
    case WM_GETMINMAXINFO: {
        MINMAXINFO* mm = (MINMAXINFO*)lp;
        mm->ptMinTrackSize.x = (LONG)FS(PF_MINW);
        mm->ptMinTrackSize.y = (LONG)FS(PF_MINH);
        return 0;
    }
    case WM_SIZE: {
        RECT cr; GetClientRect(w, &cr);
        g_pfScroll = max(0, min(g_pfScroll, (int)(g_pfContentH - cr.bottom)));
        InvalidateRect(w, nullptr, FALSE);
        return 0;
    }
    case WM_TIMER:
        if (wp == 4) {  // раз в 30 секунд - свежие данные (во что играет, часы)
            if (!g_frProfId.empty()) {
                std::wstring sid = g_frProfId == L"me" ? L"" : g_frProfId;
                accPushLoad([sid]() {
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
        if (g_pfDragMax) {
            POINT c; GetCursorPos(&c);
            if (abs(c.x - g_pfDragPt.x) > GetSystemMetrics(SM_CXDRAG) || abs(c.y - g_pfDragPt.y) > GetSystemMetrics(SM_CYDRAG)) pfDragRestore(w);
            return 0;
        }
        int h = pfHitAt((short)LOWORD(lp), (short)HIWORD(lp));
        int ha = h >= 0 ? g_pfHits[h].act : 0;
        std::wstring hs = h >= 0 ? g_pfHits[h].arg : L"";
        if (ha != g_pfHotAct || hs != g_pfHotArg) { g_pfHotAct = ha; g_pfHotArg = hs; InvalidateRect(w, nullptr, FALSE); }
        if (h >= 0 && ha == PFA_CMEMO) emoHoverEnter(g_pfWnd, g_pfCmEd, g_pfHits[h].r);              // панель смайликов по наведению (комментарии)
        else if (h >= 0 && ha == PFA_ABOUT_EMOJI) emoHoverEnter(g_pfWnd, g_pfAboutEd, g_pfHits[h].r);  // и «О себе»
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
    case WM_PF_CMBACK: {  // комментарий не ушёл: текст обратно в поле, если там пусто
        std::wstring* t = (std::wstring*)lp;
        if (g_pfCmEd && GetWindowTextLengthW(g_pfCmEd) == 0) { SetWindowTextW(g_pfCmEd, t->c_str()); SendMessageW(g_pfCmEd, EM_SETSEL, t->size(), t->size()); }
        delete t;
        InvalidateRect(w, nullptr, FALSE);
        return 0;
    }
    case WM_CTLCOLOREDIT: {
        const Pal& P = pal();
        HDC dc = (HDC)wp;
        static HBRUSH br = nullptr; static COLORREF brc = 0;
        COLORREF want = RGB(P.chip.GetR(), P.chip.GetG(), P.chip.GetB());
        if (!br || brc != want) { if (br) DeleteObject(br); br = CreateSolidBrush(want); brc = want; }
        if (!g_frBrush) { SetTextColor(dc, RGB(P.text.GetR(), P.text.GetG(), P.text.GetB())); SetBkColor(dc, want); return (LRESULT)br; }
        SetTextColor(dc, RGB(P.text.GetR(), P.text.GetG(), P.text.GetB()));
        SetBkColor(dc, RGB(P.chip.GetR(), P.chip.GetG(), P.chip.GetB()));
        return (LRESULT)g_frBrush;
    }
    case WM_COMMAND:
        if (HIWORD(wp) == EN_CHANGE) InvalidateRect(w, nullptr, FALSE);
        return 0;
    case WM_MOUSEWHEEL: {
        {   // колесо над панелью друзей или значков - ей (15.12)
            POINT cp; GetCursorPos(&cp);
            for (HWND pw : {g_pfbWnd, g_pflWnd}) { RECT r; if (pw && IsWindowVisible(pw) && GetWindowRect(pw, &r) && PtInRect(&r, cp)) return SendMessageW(pw, msg, wp, lp); }
            { RECT r; if (g_pfvWnd && GetWindowRect(g_pfvWnd, &r) && PtInRect(&r, cp)) return 0; }  // над приватностью профиль под ней не листается
        }
        RECT cr; GetClientRect(w, &cr);
        int maxS = max(0, (int)(g_pfContentH - cr.bottom));
        g_pfUpAt = 0;  // колесо останавливает подъём
        g_pfScroll = max(0, min(maxS, g_pfScroll - GET_WHEEL_DELTA_WPARAM(wp) * (int)FS(48) / 120));
        InvalidateRect(w, nullptr, FALSE);
        return 0;
    }
    case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK: {
        int h = pfHitAt((short)LOWORD(lp), (short)HIWORD(lp));
        {   // открыта панель друзей или значков: клик по профилю (кроме кнопок панелей и окна) её закрывает
            int a = h >= 0 ? g_pfHits[h].act : 0;
            if (nfIsOpen() && a != PFA_BELL && a != PFA_UMENU) { nfHide(); if (a != PFA_CLOSE && a != PFA_MIN) return 0; }  // список уведомлений: клик мимо закрывает
            bool keep = a == PFA_FRMORE || a == PFA_BDMORE || a == PFA_PVOPEN || a == PFA_CLOSE || a == PFA_MIN || a == PFA_BELL || a == PFA_UMENU;
            if (!keep && pfPanelOpen()) { pfPanelsClose(); return 0; }
        }
        if (h >= 0) {
            g_pfPressAct = g_pfHits[h].act;
            g_pfPressArg = g_pfHits[h].arg;
            SetCapture(w);
        } else if (msg == WM_LBUTTONDBLCLK && !PF_FIXED) {  // двойной щелчок по пустому месту - развернуть / вернуть, как у заголовка Windows
            if (g_pfDragMax) { g_pfDragMax = false; ReleaseCapture(); }
            pfToggleMax();
        } else if (pfMaxed()) {  // развёрнуто: ждём, потянет ли мышью (тогда вернуть размер)
            g_pfDragMax = true;
            GetCursorPos(&g_pfDragPt);
            SetCapture(w);
        } else {  // пустое место - тащим окно
            ReleaseCapture();
            SendMessageW(w, WM_NCLBUTTONDOWN, HTCAPTION, 0);
        }
        return 0;
    }
    case WM_LBUTTONUP: {
        if (g_pfDragMax) { g_pfDragMax = false; ReleaseCapture(); return 0; }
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
        if (wp == VK_ESCAPE) { if (pfPanelOpen()) pfPanelsClose(); else if (g_pfEdit) { pfTryCancelEdit(); InvalidateRect(w, nullptr, FALSE); } else waClose(w); }  // в правке ESC отменяет правку (несохранённое «О себе» - тряска), а не закрывает окно
        else if (wp == VK_BACK || wp == VK_BROWSER_BACK) pfNav(-1);
        else if (wp == VK_BROWSER_FORWARD) pfNav(1);
        else if (wp == VK_F5 || wp == VK_BROWSER_REFRESH || (wp == 'R' && GetKeyState(VK_CONTROL) < 0)) pfRefresh();
        else if (wp == VK_HOME) { g_pfScroll = 0; InvalidateRect(w, nullptr, FALSE); }
        return 0;
    case WM_SYSKEYDOWN:  // Alt+стрелки - назад/вперёд
        if (wp == VK_LEFT) { pfNav(-1); return 0; }
        if (wp == VK_RIGHT) { pfNav(1); return 0; }
        break;
    case WM_XBUTTONUP:  // боковые кнопки мыши
        pfNav(GET_XBUTTON_WPARAM(wp) == XBUTTON1 ? -1 : 1);
        return TRUE;
    case WM_RBUTTONUP:
        pfContextMenu();
        return 0;
    case WM_APPCOMMAND: {
        int ac = GET_APPCOMMAND_LPARAM(lp);
        if (ac == APPCOMMAND_BROWSER_BACKWARD) { pfNav(-1); return TRUE; }
        if (ac == APPCOMMAND_BROWSER_FORWARD) { pfNav(1); return TRUE; }
        if (ac == APPCOMMAND_BROWSER_REFRESH) { pfRefresh(); return TRUE; }
        break;
    }
    case WM_CLOSE: waClose(w); return 0;
    case WM_DESTROY:
        pfFreeBuf();  // освободить кэш бэкбуфера
        g_pfSwap = 0;  // профиль закрывается - отложенная панель не открывается
        if (g_pflWnd) DestroyWindow(g_pflWnd);
        if (g_pfbWnd) DestroyWindow(g_pfbWnd);
        if (g_pfvWnd) DestroyWindow(g_pfvWnd);
        g_pfWnd = nullptr;
        g_pfEdit = false; pfPendReset();
        g_pfAboutEd = nullptr; g_pfCmEd = nullptr;
        SetRectEmpty(&g_pfRestore);
        g_frProfId.clear();
        g_pfBack.clear(); g_pfFwd.clear(); g_pfNavScroll = -1;
        frRepaint();
        return 0;
    }
    return DefWindowProcW(w, msg, wp, lp);
}

// открыть (или переключить) окно профиля
static void pfShow() {
    g_pfScroll = 0;
    if (g_pfAboutEd) { DestroyWindow(g_pfAboutEd); g_pfAboutEd = nullptr; }
    if (g_pfCmEd) SetWindowTextW(g_pfCmEd, L"");  // другой профиль - поле комментария пустое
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
    PF_H = min(800, (int)((mi.rcWork.bottom - mi.rcWork.top) * 96.0 / g_frDpi) - 40);
    PF_W = min(1200, (int)((mi.rcWork.right - mi.rcWork.left) * 96.0 / g_frDpi) - 40);
    int ww = (int)FS(PF_W), wh = (int)FS(PF_H), gap = (int)FS(10);
    // рядом с окном друзей; если открыто окно поиска - рядом с ним
    RECT anchor = fr;
    if (g_adWnd) GetWindowRect(g_adWnd, &anchor);
    int x = anchor.right + gap;
    if (x + ww > mi.rcWork.right) x = min((LONG)fr.left, anchor.left) - gap - ww;
    if (x < mi.rcWork.left) x = mi.rcWork.left + (mi.rcWork.right - mi.rcWork.left - ww) / 2;
    int y = max((int)mi.rcWork.top, min((int)fr.top, (int)mi.rcWork.bottom - wh));
    g_pfWnd = CreateWindowExW(WS_EX_APPWINDOW, L"ArcSyncUserProfile_horr1zzon", T(L"Lockstep - профиль"), WS_POPUP | WS_MINIMIZEBOX | WS_CLIPCHILDREN, x, y, ww, wh, nullptr, nullptr, g_inst,  // своё окно: не закрывается и не сворачивается вместе со списком друзей
                              nullptr);
    if (!g_pfWnd) return;
    dlgFrame(g_pfWnd, pal());
    g_pfHotAct = 0;
    g_pfHotArg.clear();
    SetTimer(g_pfWnd, 1, 1000, nullptr);   // сообщения гаснут, статус обновляется
    SetTimer(g_pfWnd, 4, 30000, nullptr);  // свежие данные с сервера
    waIn(g_pfWnd);
    ShowWindow(g_pfWnd, SW_SHOWNORMAL);
    SetForegroundWindow(g_pfWnd);
}

