// ---------- уведомления и «Мои награды» (16.12, по макету «Lockstep: уведомления и награды») ----------
// Список уведомлений - дочернее окно профиля под колокольчиком: награды пачкой, заявки в друзья (Принять / Отклонить),
// приглашения в группу, новая версия. Открыл - всё прочитано (колокольчик гаснет).
// «Мои награды» - отдельное окно: вкладки с жёлтой точкой, «Новые» с бегущей рамкой и меткой «НОВОЕ», дата получения.

static std::wstring awImgUrl(const std::wstring& t, const std::wstring& k) {
    if (t == L"bn") return bnThumb(L"https://api.cadentastudio.com/lockstep/bn/" + k + L".jpg?v=1", 2);
    if (t == L"pb") return bnThumb(L"https://api.cadentastudio.com/lockstep/bn/" + k + L".jpg?v=2", 2);
    if (t == L"fm") return fmUrlOf(k);
    return L"";
}
static Bitmap* awImg(const std::wstring& url) {  // картинка из кэша; нет - попросить поток скачать
    if (url.empty()) return nullptr;
    if (Bitmap* b = avGet(url)) return b;
    if (avUrlOk(avBase(url))) {
        bool wake = false;
        accLock();
        if (!g_av.count(url) && std::find(g_avExtra.begin(), g_avExtra.end(), url) == g_avExtra.end() && g_avExtra.size() < 64) { g_avExtra.push_back(url); wake = true; }
        accUnlock();
        if (wake && g_accEvt) SetEvent(g_accEvt);
    }
    return nullptr;
}
static std::wstring awName(const std::wstring& t, const std::wstring& k, const std::wstring& n) {
    if (t == L"bd" && bdKnown(k)) return bdTitle(k);
    if (t == L"bn" && *bnTitle(k)) return bnTitle(k);
    return T(n.c_str());
}
static const wchar_t* awKindName(const std::wstring& t) {
    return t == L"bd" ? T(L"Значок") : t == L"bn" ? T(L"Баннер") : t == L"pb" ? T(L"Фон профиля") : T(L"Рамка");
}
// картинка награды в прямоугольнике: значок и рамка - целиком, баннер и фон - заполняют (обрезка по краям)
static void awDrawImg(Graphics& g, const std::wstring& t, const std::wstring& k, const RectF& r, REAL rad) {
    if (t == L"bd") {
        REAL s = min(r.Width, r.Height) * 0.86f;
        bdDraw(g, k, RectF(r.X + (r.Width - s) / 2, r.Y + (r.Height - s) / 2, s, s));
        return;
    }
    Bitmap* b = awImg(awImgUrl(t, k));
    if (!b) { fillRound(g, Color(14, 255, 255, 255), r, rad); return; }
    REAL iw = (REAL)b->GetWidth(), ih = (REAL)b->GetHeight();
    InterpolationMode im = g.GetInterpolationMode();
    g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
    if (t == L"fm") {
        REAL s = min(r.Width, r.Height) * 0.95f;
        g.DrawImage(b, RectF(r.X + (r.Width - s) / 2, r.Y + (r.Height - s) / 2, s, s));
    } else {
        GraphicsPath gp; REAL d = rad * 2;
        gp.AddArc(r.X, r.Y, d, d, 180, 90); gp.AddArc(r.GetRight() - d, r.Y, d, d, 270, 90);
        gp.AddArc(r.GetRight() - d, r.GetBottom() - d, d, d, 0, 90); gp.AddArc(r.X, r.GetBottom() - d, d, d, 90, 90); gp.CloseFigure();
        Region old; g.GetClip(&old); g.SetClip(&gp, CombineModeIntersect);
        REAL sc = max(r.Width / iw, r.Height / ih), w = iw * sc, h = ih * sc;
        g.DrawImage(b, RectF(r.X + (r.Width - w) / 2, r.Y + (r.Height - h) / 2, w, h));
        g.SetClip(&old);
    }
    g.SetInterpolationMode(im);
}
static std::wstring nfAgo(double ms) {  // «сейчас», «5 мин», «2 ч», «вчера», дата
    if (ms <= 0) return L"";
    double now = (double)time(nullptr) * 1000.0, m = (now - ms) / 60000.0;
    wchar_t b[32];
    if (m < 1) return T(L"сейчас");
    if (m < 60) { swprintf(b, 32, T(L"%d мин"), (int)m); return b; }
    if (m < 24 * 60) { swprintf(b, 32, T(L"%d ч"), (int)(m / 60)); return b; }
    if (m < 48 * 60) return T(L"вчера");
    std::wstring s = cmTime(ms);
    return s.substr(0, 10);
}

// ===== список уведомлений =====
struct NfItem { int id = 0; double at = 0; std::wstring kind, n, f, gn, t, p, pn, k, s; int rd = 1, pend = 0, act = 0, c = 0; std::vector<AwIt> its; };
static bool nfKnown(const std::wstring& k) { return k == L"aw" || k == L"fr" || k == L"gi" || k == L"fa" || k == L"cm" || k == L"cr" || k == L"dm" || k == L"fb" || k == L"rp"; }
// «1 сообщение», «3 сообщения», «5 сообщений»
static std::wstring nfMsgs(int n) {
    int a = n % 100, b = n % 10;
    const wchar_t* w = (a >= 11 && a <= 14) ? L"%d сообщений" : b == 1 ? L"%d сообщение" : (b >= 2 && b <= 4) ? L"%d сообщения" : L"%d сообщений";
    wchar_t o[48]; swprintf(o, 48, T(w), n); return o;
}
static std::vector<NfItem> g_nfItems;
static bool g_nfLoaded = false;
static HWND g_nfWnd = nullptr;
static int g_nfHot = -1;           // строка*10 + часть (0 строка, 1 Принять, 2 Отклонить); 900 - «Прочитать все», 901 - «Все награды»
static int g_nfScroll = 0;
static SmoothScroll g_nfSS;  // плавный скролл ленты уведомлений
static bool nfIsOpen() { return g_nfWnd != nullptr; }
static void nfHide() { if (g_nfWnd) DestroyWindow(g_nfWnd); }
static REAL nfRowH(const NfItem& it) { return FS(it.kind == L"fr" && it.pend ? 92 : it.kind == L"aw" ? 66 : 62); }
static bool nfUpdRow() { return g_updState == UPD_AVAILABLE && g_updVer[0]; }
static REAL nfListH() {
    REAL h = 0;
    for (auto& it : g_nfItems) h += nfRowH(it);
    if (nfUpdRow()) h += FS(62);
    return h;
}
static RECT nfRect() {  // под колокольчиком, правый край у края окна
    RECT rc; GetClientRect(g_pfWnd, &rc);
    int w = (int)FS(360), right = rc.right - (int)FS(10), top = (int)(g_pfBellRc.GetBottom() + FS(10));
    accLock(); REAL lh = g_nfLoaded ? nfListH() : FS(80); bool empty = g_nfLoaded && g_nfItems.empty() && !nfUpdRow(); accUnlock();
    if (empty) lh = FS(80);
    int h = (int)min((REAL)(rc.bottom - top - FS(14)), FS(46) + lh + FS(40));
    return {right - w, top, right, top + h};
}
struct NfHit { RectF r; int id; };
static std::vector<NfHit> g_nfHits;
static void nfPaint(HDC hdc, HWND w) {
    RECT rc; GetClientRect(w, &rc);
    REAL W = (REAL)rc.right, H = (REAL)rc.bottom;
    Bitmap buf((INT)W, (INT)H, PixelFormat32bppPARGB);
    Graphics g(&buf);
    g.SetSmoothingMode(SmoothingModeAntiAlias); g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
    g_nfHits.clear();
    SolidBrush bg(Color(255, 22, 24, 29)); g.FillRectangle(&bg, RectF(0, 0, W, H));
    Font fh(g_ffSemi, FS(14), g_semiStyle, UnitPixel), fb(g_ffUI, FS(13), FontStyleRegular, UnitPixel), fbb(g_ffSemi, FS(13), g_semiStyle, UnitPixel),
         fs(g_ffUI, FS(11.5f), FontStyleRegular, UnitPixel), fl(g_ffUI, FS(12.5f), FontStyleRegular, UnitPixel), fbt(g_ffSemi, FS(12), g_semiStyle, UnitPixel);
    Color tx(255, 230, 232, 236), mu(255, 139, 145, 156), lk(255, 143, 180, 255), line(255, 38, 42, 51);
    drawTextIn(g, T(L"Уведомления"), &fh, tx, RectF(FS(14), 0, W - FS(140), FS(46)), 0);
    {   // «Прочитать все» (всё и так прочитано при открытии - кнопка гасит подсветку)
        std::wstring s = T(L"Прочитать все");
        REAL sw = frMeasure(s, &fl) + FS(12);
        RectF b(W - FS(12) - sw, FS(9), sw, FS(28));
        g_nfHits.push_back({b, 900});
        if (g_nfHot == 900) fillRound(g, Color(18, 255, 255, 255), b, FS(6));
        drawTextIn(g, s.c_str(), &fl, lk, b, 1);
    }
    { SolidBrush lb(line); g.FillRectangle(&lb, RectF(0, FS(46) - 1, W, 1)); }
    REAL foot = FS(40), top = FS(46), y = top - g_nfScroll;
    Region old; g.GetClip(&old); g.SetClip(RectF(0, top, W, H - top - foot));
    std::vector<NfItem> items; bool loaded;
    accLock(); items = g_nfItems; loaded = g_nfLoaded; accUnlock();
    auto tile = [&](const RectF& r, Color c, wchar_t glyph, Color gc) {
        fillRound(g, c, r, FS(9));
        if (g_ffIcon && glyph) { Font fi(g_ffIcon, FS(17), FontStyleRegular, UnitPixel); wchar_t ic[2] = {glyph, 0}; drawTextIn(g, ic, &fi, gc, r, 1); }
    };
    int row = 0;
    auto rowBg = [&](const RectF& r, bool unread, int idx) {
        if (unread) { SolidBrush ub(Color(18, 59, 130, 246)); g.FillRectangle(&ub, r); }
        if (g_nfHot == idx * 10) { SolidBrush hb(Color(10, 255, 255, 255)); g.FillRectangle(&hb, r); }
        SolidBrush lb(Color(255, 34, 37, 44)); g.FillRectangle(&lb, RectF(0, r.GetBottom() - 1, W, 1));
        if (unread) fillCircle(g, Color(255, 59, 130, 246), W - FS(16), r.Y + FS(20), FS(4));
    };
    if (loaded && nfUpdRow()) {  // новая версия (из программы, не с сервера)
        RectF r(0, y, W, FS(62));
        g_nfHits.push_back({r, 800});
        rowBg(r, false, 80);
        tile(RectF(FS(14), y + FS(12), FS(38), FS(38)), Color(255, 42, 36, 18), 0xE896, Color(255, 245, 197, 66));
        wchar_t b[80]; swprintf(b, 80, T(L"Вышла версия %ls"), g_updVer);
        drawTextIn(g, b, &fb, Color(255, 201, 205, 212), RectF(FS(62), y + FS(10), W - FS(110), FS(20)), 0);
        drawTextIn(g, T(L"Обновить"), &fl, lk, RectF(FS(62), y + FS(32), W - FS(80), FS(18)), 0);
        y += FS(62);
    }
    for (size_t i = 0; i < items.size(); ++i, ++row) {
        const NfItem& it = items[i];
        REAL rh = nfRowH(it);
        RectF r(0, y, W, rh);
        g_nfHits.push_back({r, (int)i * 10});
        rowBg(r, !it.rd, (int)i);
        RectF ic(FS(14), y + FS(12), FS(38), FS(38));
        bool top1 = it.kind == L"aw";  // 16.12: у остальных время во второй строке - заголовок помещается целиком
        REAL tx0 = FS(62), tw = top1 ? W - tx0 - FS(96) : W - tx0 - FS(30);
        std::wstring when = nfAgo(it.at);
        drawTextIn(g, when.c_str(), &fs, mu, RectF(W - FS(90), y + (top1 ? FS(10) : FS(32)), FS(64), FS(18)), 2);
        if (it.kind == L"aw") {
            tile(ic, Color(255, 29, 42, 69), 0xE734, Color(255, 245, 197, 66));
            wchar_t b[64]; swprintf(b, 64, T(L"Новые награды: %d"), (int)it.its.size());
            drawTextIn(g, it.its.size() == 1 ? T(L"Новая награда") : b, &fbb, tx, RectF(tx0, y + FS(10), tw, FS(20)), 0);
            REAL x = tx0;
            for (size_t q = 0; q < it.its.size() && q < 3; ++q) {
                bool wide = it.its[q].t == L"bn" || it.its[q].t == L"pb";
                RectF ir(x, y + FS(34), wide ? FS(54) : FS(24), FS(24));
                if (wide) ir = RectF(x, y + FS(37), FS(54), FS(18));
                awDrawImg(g, it.its[q].t, it.its[q].k, ir, FS(3));
                x += ir.Width + FS(6);
            }
            drawTextIn(g, T(L"Открыть"), &fl, lk, RectF(x + FS(4), y + FS(34), FS(100), FS(24)), 0);
        } else if (it.kind == L"fr") {
            tile(ic, Color(255, 30, 52, 42), 0xE8FA, Color(255, 120, 220, 160));
            wchar_t b[160]; swprintf(b, 160, T(L"%ls хочет добавить вас в друзья"), it.n.c_str());
            drawTextFit(g, b, &fb, tx, RectF(tx0, y + FS(10), tw, FS(20)), 0);
            if (it.pend) {
                RectF a(tx0, y + FS(44), FS(92), FS(32)), d(tx0 + FS(100), y + FS(44), FS(96), FS(32));
                g_nfHits.push_back({a, (int)i * 10 + 1}); g_nfHits.push_back({d, (int)i * 10 + 2});
                fillRound(g, g_nfHot == (int)i * 10 + 1 ? Color(255, 82, 148, 250) : Color(255, 59, 130, 246), a, FS(8));
                drawTextIn(g, T(L"Принять"), &fbt, Color(255, 255, 255, 255), a, 1);
                fillRound(g, g_nfHot == (int)i * 10 + 2 ? Color(255, 38, 42, 52) : Color(255, 28, 31, 38), d, FS(8));
                strokeRound(g, Color(255, 51, 56, 74), 1.0f, d, FS(8));
                drawTextIn(g, T(L"Отклонить"), &fl, tx, d, 1);
            } else drawTextIn(g, T(L"Заявка уже обработана"), &fs, mu, RectF(tx0, y + FS(32), tw - FS(70), FS(18)), 0);
        } else if (it.kind == L"gi") {
            tile(ic, Color(255, 58, 47, 74), 0xE716, Color(255, 196, 160, 255));
            std::wstring t = it.n + L" " + T(L"позвал(а) вас в группу") + (it.gn.empty() ? L"" : L" «" + it.gn + L"»");
            drawTextFit(g, t.c_str(), &fb, tx, RectF(tx0, y + FS(10), tw, FS(20)), 0);
            drawTextIn(g, it.act ? T(L"Приглашение ещё действует") : T(L"Приглашение истекло"), &fs, it.act ? lk : mu, RectF(tx0, y + FS(32), tw - FS(70), FS(18)), 0);
        } else {  // 16.12: заявку приняли, комментарий, ответ, пропущенные сообщения, обратная связь, жалоба
            std::wstring l1, l2; Color c2 = mu; wchar_t gl = 0xE8BD; Color tb(255, 29, 42, 69), tg(255, 143, 180, 255);
            wchar_t b[200];
            if (it.kind == L"fa") { swprintf(b, 200, T(L"%ls принял(а) вашу заявку в друзья"), it.n.c_str()); l1 = b; l2 = T(L"Открыть профиль"); c2 = lk; gl = 0xE8FA; tb = Color(255, 30, 52, 42); tg = Color(255, 120, 220, 160); }
            else if (it.kind == L"cm") { swprintf(b, 200, T(L"%ls оставил(а) комментарий в профиле"), it.n.c_str()); l1 = b; l2 = L"«" + it.t + L"»"; gl = 0xE90A; }
            else if (it.kind == L"cr") { swprintf(b, 200, T(L"%ls ответил(а) на ваш комментарий"), it.n.c_str()); l1 = b; l2 = L"«" + it.t + L"»"; gl = 0xE97A; }
            else if (it.kind == L"dm") { l1 = it.n + L": " + nfMsgs(max(1, it.c)); l2 = it.t; gl = 0xE715; tb = Color(255, 22, 46, 70); }
            else if (it.kind == L"fb") { l1 = it.k == L"done" ? T(L"Ваше обращение отмечено как решённое") : T(L"Ваше обращение взято в работу"); l2 = it.s.empty() ? std::wstring(T(L"Обратная связь")) : L"«" + it.s + L"»";
                                         gl = it.k == L"done" ? 0xE930 : 0xE916; tb = Color(255, 30, 52, 42); tg = Color(255, 120, 220, 160); }
            else if (it.kind == L"rp") { swprintf(b, 200, T(L"Ваша жалоба на %ls рассмотрена"), it.n.c_str()); l1 = it.n.empty() ? std::wstring(T(L"Ваша жалоба рассмотрена")) : std::wstring(b); l2 = T(L"Спасибо, что помогаете"); gl = 0xE7C1; tb = Color(255, 52, 40, 22); tg = Color(255, 245, 180, 90); }
            tile(ic, tb, gl, tg);
            drawTextFit(g, l1.c_str(), &fb, tx, RectF(tx0, y + FS(10), tw, FS(20)), 0);  // не влезает - чуть меньше, а не обрезка
            if (!l2.empty()) drawTextIn(g, l2.c_str(), &fs, c2, RectF(tx0, y + FS(32), tw - FS(70), FS(18)), 0);
        }
        y += rh;
    }
    if (!loaded) drawTextIn(g, T(L"Загрузка"), &fb, mu, RectF(0, top, W, FS(80)), 1);
    else if (items.empty() && !nfUpdRow()) drawTextIn(g, T(L"Уведомлений пока нет"), &fb, mu, RectF(0, top, W, FS(80)), 1);
    g.SetClip(&old);
    {   // низ: «Все награды»
        SolidBrush lb(line); g.FillRectangle(&lb, RectF(0, H - foot, W, 1));
        RectF b(0, H - foot, W, foot);
        g_nfHits.push_back({b, 901});
        if (g_nfHot == 901) { SolidBrush hb(Color(10, 255, 255, 255)); g.FillRectangle(&hb, b); }
        drawTextIn(g, T(L"Все награды"), &fl, lk, b, 1);
    }
    strokeRound(g, Color(255, 51, 56, 74), 1.0f, RectF(0.5f, 0.5f, W - 1, H - 1), FS(12));
    Graphics out(hdc); out.DrawImage(&buf, 0, 0);
}
static void nfLoad() {
    accPushLoad([]() {
        std::string out;
        int code = apiCall(L"POST", L"/a/notif", "{\"a\":\"list\"}", &out);
        JV j;
        std::vector<NfItem> v;
        if (code == 200 && jParseUtf8(out, j)) for (auto& x : j[L"items"].a) {
            NfItem it; it.id = (int)x[L"id"].num(); it.at = x[L"at"].num(); it.kind = x[L"kind"].str(); it.n = x[L"n"].str(); it.f = x[L"f"].str();
            it.gn = x[L"gn"].str(); it.rd = (int)x[L"rd"].num(); it.pend = (int)x[L"pend"].num(); it.act = (int)x[L"act"].num();
            it.t = x[L"t"].str(); it.p = x[L"p"].str(); it.pn = x[L"pn"].str(); it.k = x[L"k"].str(); it.s = x[L"s"].str(); it.c = (int)x[L"c"].num();
            for (auto& b : x[L"its"].a) it.its.push_back({b[L"t"].str(), b[L"k"].str(), b[L"n"].str()});
            if (nfKnown(it.kind)) v.push_back(it);
        }
        accLock(); if (code == 200) g_nfItems = v; g_nfLoaded = true; accUnlock();  // нет связи - прежний список
        avFetchMissing();
        if (g_nfWnd) { RECT r = nfRect(); SetWindowPos(g_nfWnd, HWND_TOP, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOACTIVATE); InvalidateRect(g_nfWnd, nullptr, FALSE); }
        if (g_nn > 0) {  // открыл список - всё прочитано (подсветка строк остаётся до закрытия)
            std::string o2;
            if (apiCall(L"POST", L"/a/notif", "{\"a\":\"read\"}", &o2) == 200) { InterlockedExchange(&g_nn, 0); if (g_pfWnd) InvalidateRect(g_pfWnd, nullptr, FALSE); }
        }
    });
}
static void nfClick(int id) {
    if (id == 900) { accLock(); for (auto& it : g_nfItems) it.rd = 1; accUnlock(); InterlockedExchange(&g_nn, 0); if (g_nfWnd) InvalidateRect(g_nfWnd, nullptr, FALSE); return; }
    if (id == 901) { nfHide(); awwShow(); return; }
    if (id == 800) { nfHide(); updStart(); return; }
    int i = id / 10, part = id % 10;
    NfItem it;
    accLock(); bool ok = i >= 0 && i < (int)g_nfItems.size(); if (ok) it = g_nfItems[i]; accUnlock();
    if (!ok) return;
    if (it.kind == L"aw") { nfHide(); awwShow(); return; }
    if (it.kind == L"fr" && it.pend && (part == 1 || part == 2)) {
        std::wstring fid = it.f; bool acc = part == 1;
        accLock(); if (i < (int)g_nfItems.size()) g_nfItems[i].pend = 0; accUnlock();
        accPush([fid, acc]() { accSimple(L"/a/friends", std::string("{\"act\":\"") + (acc ? "accept" : "decline") + "\",\"id\":\"" + u8(fid) + "\"}", false); });
        if (g_nfWnd) InvalidateRect(g_nfWnd, nullptr, FALSE);
        return;
    }
    if (it.kind == L"fr" || it.kind == L"gi" || it.kind == L"fa") { if (!it.f.empty()) { nfHide(); frOpenProfile(it.f); } return; }
    if (it.kind == L"cm" || (it.kind == L"cr" && !it.p.empty())) {  // этот профиль уже открыт - только обновить, без сброса страницы
        std::wstring id = it.kind == L"cm" || it.p == g_accId ? std::wstring(L"me") : it.p;
        nfHide();
        if (g_pfWnd && (g_frProfId == id || (id == L"me" && g_frProfId == g_accId))) pfReload(); else frOpenProfile(id);
        return;
    }
    if (it.kind == L"dm" && !it.f.empty()) { nfHide(); dmOpen(it.f, it.n); return; }
}
static LRESULT CALLBACK nfProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_PAINT: { PAINTSTRUCT ps; HDC hdc = BeginPaint(w, &ps); nfPaint(hdc, w); EndPaint(w, &ps); return 0; }
    case WM_ERASEBKGND: return 1;
    case WM_MOUSEMOVE: {
        REAL x = (short)LOWORD(lp), y = (short)HIWORD(lp);
        int h = -1;
        for (auto it = g_nfHits.rbegin(); it != g_nfHits.rend(); ++it) if (it->r.Contains(x, y)) { h = it->id; break; }
        if (h != g_nfHot) { g_nfHot = h; InvalidateRect(w, nullptr, FALSE); }
        SetCursor(LoadCursorW(nullptr, h >= 0 ? IDC_HAND : IDC_ARROW));
        TRACKMOUSEEVENT t = {sizeof(t), TME_LEAVE, w, 0}; TrackMouseEvent(&t);
        return 0;
    }
    case WM_MOUSELEAVE: if (g_nfHot != -1) { g_nfHot = -1; InvalidateRect(w, nullptr, FALSE); } return 0;
    case WM_SETCURSOR: if (LOWORD(lp) == HTCLIENT) return TRUE; break;
    case WM_MOUSEWHEEL: {
        RECT rc; GetClientRect(w, &rc);
        accLock(); int lh = (int)nfListH(); accUnlock();
        float maxS = (float)max(0, lh - (int)(rc.bottom - FS(86)));
        ssKick(w, g_nfSS, 9, 0.0f, maxS, -(float)GET_WHEEL_DELTA_WPARAM(wp) / WHEEL_DELTA * FS(48));  // плавный доезд
        InvalidateRect(w, nullptr, FALSE);
        return 0;
    }
    case WM_TIMER:
        if (wp == 9) { RECT rc; GetClientRect(w, &rc); accLock(); int lh = (int)nfListH(); accUnlock(); float hi = (float)max(0, lh - (int)(rc.bottom - FS(86))); if (!ssTick(g_nfSS, 0.0f, hi)) KillTimer(w, 9); g_nfScroll = (int)lroundf(g_nfSS.cur); InvalidateRect(w, nullptr, FALSE); return 0; }  // плавный доезд уведомлений
        return 0;
    case WM_LBUTTONDOWN: {
        REAL x = (short)LOWORD(lp), y = (short)HIWORD(lp);
        for (auto it = g_nfHits.rbegin(); it != g_nfHits.rend(); ++it) if (it->r.Contains(x, y)) { nfClick(it->id); return 0; }
        return 0;
    }
    case WM_KEYDOWN: if (wp == VK_ESCAPE) nfHide(); return 0;
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_DESTROY:
        if (g_nfWnd == w) { g_nfWnd = nullptr; g_nfHot = -1; if (g_pfWnd) InvalidateRect(g_pfWnd, nullptr, FALSE); }
        return 0;
    }
    return DefWindowProcW(w, msg, wp, lp);
}
static void nfToggle() {
    if (g_nfWnd) { nfHide(); return; }
    if (!g_pfWnd) return;
    if (pfPanelOpen()) pfPanelsClose();
    static bool reg = false;
    if (!reg) {
        WNDCLASSW wc = {}; wc.lpfnWndProc = nfProc; wc.hInstance = g_inst; wc.hCursor = LoadCursorW(nullptr, IDC_ARROW); wc.lpszClassName = L"LockstepNotif";
        RegisterClassW(&wc); reg = true;
    }
    accLock(); g_nfLoaded = !g_nfItems.empty(); accUnlock();  // прежний список виден сразу, свежий догрузится
    g_nfScroll = 0; g_nfSS.sync(0); g_nfHot = -1;
    RECT r = nfRect();
    g_nfWnd = CreateWindowExW(0, L"LockstepNotif", L"", WS_CHILD | WS_CLIPSIBLINGS, r.left, r.top, r.right - r.left, r.bottom - r.top, g_pfWnd, nullptr, g_inst, nullptr);
    if (!g_nfWnd) return;
    SetWindowPos(g_nfWnd, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    ShowWindow(g_nfWnd, SW_SHOWNA);
    InvalidateRect(g_pfWnd, nullptr, FALSE);
    nfLoad();
}

// ===== окно «Мои награды» =====
struct AwwIt { std::wstring t, k, n, d; double at = 0; int nw = 0; };
static std::vector<AwwIt> g_awwItems;
static bool g_awwLoaded = false;
static HWND g_awwWnd = nullptr;
static int g_awwTab = 0, g_awwScroll = 0, g_awwHot = -1;
static SmoothScroll g_awwSS;  // плавный скролл окна наград
static bool g_awwOpened[5] = {};
struct AwwHit { RectF r; int id; };   // 1..5 вкладки, 10 «Отметить все», 11 закрыть, 100+i карточка
static std::vector<AwwHit> g_awwHits;
static const wchar_t* AWW_TAB[5] = {L"Все", L"Значки", L"Баннеры", L"Фоны", L"Рамки"};
static const wchar_t* AWW_T[5] = {L"", L"bd", L"bn", L"pb", L"fm"};
static int g_awwContentH = 0;
static bool awwInTab(const AwwIt& x, int tab) { return tab == 0 || x.t == AWW_T[tab]; }
static void awwPaint(HDC hdc, HWND w) {
    RECT rc; GetClientRect(w, &rc);
    REAL W = (REAL)rc.right, H = (REAL)rc.bottom;
    Bitmap buf((INT)W, (INT)H, PixelFormat32bppPARGB);
    Graphics g(&buf);
    g.SetSmoothingMode(SmoothingModeAntiAlias); g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
    const Pal& P = pal();
    g_awwHits.clear();
    SolidBrush bg(Color(255, 18, 19, 23)); g.FillRectangle(&bg, RectF(0, 0, W, H));
    std::vector<AwwIt> items; bool loaded;
    accLock(); items = g_awwItems; loaded = g_awwLoaded; accUnlock();
    int nNew = 0; for (auto& x : items) if (x.nw) ++nNew;
    Color tx(255, 230, 232, 236), mu(255, 139, 145, 156), gold(255, 245, 197, 66);
    Font ft(g_ffSemi, FS(20), g_semiStyle, UnitPixel), fsub(g_ffUI, FS(13), FontStyleRegular, UnitPixel), ftab(g_ffSemi, FS(13), g_semiStyle, UnitPixel),
         fcnt(g_ffUI, FS(13), FontStyleRegular, UnitPixel), fsec(g_ffSemi, FS(11), g_semiStyle, UnitPixel), fname(g_ffSemi, FS(13.5f), g_semiStyle, UnitPixel),
         fk(g_ffUI, FS(11), FontStyleRegular, UnitPixel), fdate(g_ffUI, FS(11.5f), FontStyleRegular, UnitPixel), ftag(g_ffSemi, FS(10), g_semiStyle, UnitPixel);
    // шапка
    if (g_ffIcon) { Font fi(g_ffIcon, FS(22), FontStyleRegular, UnitPixel); wchar_t ic[2] = {0xE734, 0}; drawTextIn(g, ic, &fi, gold, RectF(FS(24), FS(18), FS(28), FS(40)), 1); }
    drawTextIn(g, T(L"Мои награды"), &ft, tx, RectF(FS(62), FS(16), W - FS(400), FS(26)), 0);
    wchar_t sub[96]; swprintf(sub, 96, T(L"Получено %d · новых %d"), (int)items.size(), nNew);
    drawTextIn(g, loaded ? sub : T(L"Загрузка"), &fsub, mu, RectF(FS(62), FS(42), W - FS(400), FS(18)), 0);
    {   // закрыть
        RectF x(W - FS(24) - FS(36), FS(20), FS(36), FS(36));
        g_awwHits.push_back({x, 11});
        bool hot = g_awwHot == 11;
        fillRound(g, hot ? Color(255, 196, 43, 28) : Color(255, 26, 28, 34), x, FS(9));
        if (!hot) strokeRound(g, Color(255, 43, 46, 53), 1.0f, x, FS(9));
        Pen p(Color(255, 201, 205, 212), FS(1.6f)); p.SetStartCap(LineCapRound); p.SetEndCap(LineCapRound);
        REAL c = FS(5), cx = x.X + x.Width / 2, cy = x.Y + x.Height / 2;
        g.DrawLine(&p, cx - c, cy - c, cx + c, cy + c); g.DrawLine(&p, cx - c, cy + c, cx + c, cy - c);
        if (nNew) {  // отметить все просмотренными
            std::wstring s = T(L"Отметить все просмотренными");
            REAL sw = frMeasure(s, &fsub) + FS(28);
            RectF b(x.X - FS(12) - sw, FS(20), sw, FS(36));
            g_awwHits.push_back({b, 10});
            fillRound(g, g_awwHot == 10 ? Color(255, 36, 40, 50) : Color(255, 28, 31, 38), b, FS(9));
            strokeRound(g, Color(255, 51, 56, 74), 1.0f, b, FS(9));
            drawTextIn(g, s.c_str(), &fsub, tx, b, 1);
        }
    }
    { SolidBrush lb(Color(255, 34, 37, 44)); g.FillRectangle(&lb, RectF(0, FS(74), W, 1)); }
    // вкладки: число и жёлтая точка (место под точку есть всегда - ширина вкладки не меняется)
    {
        REAL x = FS(24), y = FS(88);
        for (int t = 0; t < 5; ++t) {
            int cnt = 0; bool nw = false;
            for (auto& it : items) if (awwInTab(it, t)) { ++cnt; if (it.nw) nw = true; }
            std::wstring nm = T(AWW_TAB[t]), cs = std::to_wstring(cnt);
            REAL tw = FS(14) + frMeasure(nm, &ftab) + FS(7) + frMeasure(cs, &fcnt) + FS(9) + FS(7) + FS(14);
            RectF r(x, y, tw, FS(36));
            g_awwHits.push_back({r, 1 + t});
            bool sel = g_awwTab == t, hot = g_awwHot == 1 + t;
            fillRound(g, sel ? Color(46, 59, 130, 246) : Color(255, hot ? 34 : 26, hot ? 37 : 28, hot ? 45 : 34), r, FS(9));
            strokeRound(g, sel ? Color(255, 59, 130, 246) : Color(255, 43, 46, 53), 1.0f, r, FS(9));
            REAL px = r.X + FS(14), nw0 = frMeasure(nm, &ftab);
            drawTextIn(g, nm.c_str(), &ftab, tx, RectF(px, r.Y, nw0 + FS(4), r.Height), 0);
            px += nw0 + FS(7);
            REAL cw = frMeasure(cs, &fcnt);
            drawTextIn(g, cs.c_str(), &fcnt, mu, RectF(px, r.Y, cw + FS(4), r.Height), 0);
            px += cw + FS(9);
            if (nw && !g_awwOpened[t]) {
                REAL cy = r.Y + r.Height / 2;
                float k = 0.5f + 0.5f * sinf((GetTickCount64() % 1800) / 1800.0f * 6.2832f);
                fillCircle(g, Color((BYTE)(60 + 60 * k), 245, 197, 66), px + FS(3.5f), cy, FS(3.5f) + FS(3) * k);
                fillCircle(g, gold, px + FS(3.5f), cy, FS(3.5f));
            }
            x += tw + FS(6);
        }
    }
    // карточки
    REAL top = FS(134), cx0 = FS(24), cw = W - FS(48), gap = FS(12);
    int cols = 6;
    REAL cardW = (cw - gap * (cols - 1)) / cols, cardH = FS(182);
    Region old; g.GetClip(&old); g.SetClip(RectF(0, top, W, H - top));
    REAL y = top + FS(6) - g_awwScroll;
    ULONGLONG now = GetTickCount64();
    auto card = [&](const AwwIt& it, int idx, REAL x, REAL yy) {
        RectF r(x, yy, cardW, cardH);
        g_awwHits.push_back({r, 100 + idx});
        if (it.nw) {  // бегущая рамка: градиент синий - фиолетовый - золотой поворачивается по кругу
            float ang = (float)((now % 2600) / 2600.0 * 360.0);
            for (int k = 3; k >= 1; --k) strokeRound(g, Color((BYTE)(14 * k), 120, 140, 255), FS(2) + FS(3) * k, r, FS(14));
            LinearGradientBrush lg(RectF(r.X - 2, r.Y - 2, r.Width + 4, r.Height + 4), Color(255, 59, 130, 246), Color(255, 245, 197, 66), ang, FALSE);
            Color cs[4] = {Color(255, 59, 130, 246), Color(255, 167, 139, 250), Color(255, 245, 197, 66), Color(255, 59, 130, 246)};
            REAL ps[4] = {0, 0.35f, 0.7f, 1};
            lg.SetInterpolationColors(cs, ps, 4);
            GraphicsPath gp; REAL d = FS(28);
            gp.AddArc(r.X, r.Y, d, d, 180, 90); gp.AddArc(r.GetRight() - d, r.Y, d, d, 270, 90);
            gp.AddArc(r.GetRight() - d, r.GetBottom() - d, d, d, 0, 90); gp.AddArc(r.X, r.GetBottom() - d, d, d, 90, 90); gp.CloseFigure();
            g.FillPath(&lg, &gp);
            fillRound(g, Color(255, 23, 25, 31), RectF(r.X + FS(2), r.Y + FS(2), r.Width - FS(4), r.Height - FS(4)), FS(12));
        } else {
            fillRound(g, Color(255, 23, 25, 31), r, FS(14));
            strokeRound(g, g_awwHot == 100 + idx ? Color(255, 69, 74, 85) : Color(255, 43, 46, 53), 1.0f, r, FS(14));
        }
        RectF ib(r.X + FS(10), r.Y + FS(10), r.Width - FS(20), FS(84));
        fillRound(g, Color(255, 15, 16, 20), ib, FS(8));
        awDrawImg(g, it.t, it.k, it.t == L"bd" ? RectF(ib.X, ib.Y + FS(4), ib.Width, ib.Height - FS(8)) : it.t == L"fm" ? RectF(ib.X, ib.Y + FS(2), ib.Width, ib.Height - FS(4)) : ib, FS(8));
        REAL ty = ib.GetBottom() + FS(6);
        drawTextIn(g, awKindName(it.t), &fk, mu, RectF(r.X + FS(10), ty, r.Width - FS(20), FS(16)), 0);
        if (it.nw) {  // «НОВОЕ»
            std::wstring s = T(L"НОВОЕ");
            REAL sw = frMeasure(s, &ftag) + FS(12);
            float k = 0.55f + 0.45f * (0.5f + 0.5f * sinf((now % 1600) / 1600.0f * 6.2832f));
            RectF tg(r.GetRight() - FS(10) - sw, ty, sw, FS(17));
            fillRound(g, Color((BYTE)(255 * k), 245, 197, 66), tg, FS(5));
            drawTextIn(g, s.c_str(), &ftag, Color(255, 12, 13, 16), tg, 1);
        }
        drawTextFit(g, awName(it.t, it.k, it.n).c_str(), &fname, tx, RectF(r.X + FS(10), ty + FS(20), r.Width - FS(20), FS(20)), 0);
        drawTextIn(g, cmTime(it.at).c_str(), &fdate, mu, RectF(r.X + FS(10), ty + FS(44), r.Width - FS(20), FS(16)), 0);
    };
    bool anyNew = false;
    for (int pass = 0; pass < 2; ++pass) {
        std::vector<int> idx;
        for (size_t i = 0; i < items.size(); ++i) if (awwInTab(items[i], g_awwTab) && (items[i].nw != 0) == (pass == 0)) idx.push_back((int)i);
        if (idx.empty()) continue;
        if (pass == 0) anyNew = true;
        drawTextIn(g, pass == 0 ? T(L"НОВЫЕ") : T(L"ПОЛУЧЕНО РАНЬШЕ"), &fsec, pass == 0 ? gold : mu, RectF(cx0, y, cw, FS(20)), 0);
        y += FS(28);
        for (size_t q = 0; q < idx.size(); ++q) {
            int c = (int)(q % cols);
            if (c == 0 && q) y += cardH + gap;
            card(items[idx[q]], idx[q], cx0 + c * (cardW + gap), y);
        }
        y += cardH + FS(20);
    }
    if (loaded && y == top + FS(6) - g_awwScroll) drawTextIn(g, T(L"Наград пока нет"), &fsub, mu, RectF(0, top + FS(40), W, FS(30)), 1);
    g_awwContentH = (int)(y + g_awwScroll - top + FS(10));
    g.SetClip(&old);
    if (g_awwContentH > H - top) {  // полоса прокрутки
        REAL vh = H - top, th = max(FS(40), vh * vh / g_awwContentH), ty = top + (vh - th) * g_awwScroll / max(1.0f, (REAL)g_awwContentH - vh);
        fillRound(g, withA(P.muted, 110), RectF(W - FS(8), ty, FS(4), th), FS(2));
    }
    dlgChrome(g, P, (int)(W * 96.0f / g_frDpi), (int)(H * 96.0f / g_frDpi), false, false);
    Graphics out(hdc); out.DrawImage(&buf, 0, 0);
    if (anyNew) SetTimer(w, 3, 33, nullptr); else KillTimer(w, 3);
}
static void awwLoad() {
    accPushLoad([]() {
        std::string out;
        int code = apiCall(L"POST", L"/a/aw", "{\"a\":\"list\"}", &out);
        JV j;
        std::vector<AwwIt> v;
        bool ok = code == 200 && jParseUtf8(out, j);
        if (ok) for (auto& x : j[L"items"].a) {
            AwwIt it; it.t = x[L"t"].str(); it.k = x[L"k"].str(); it.n = x[L"n"].str(); it.d = x[L"d"].str(); it.at = x[L"at"].num(); it.nw = (int)x[L"nw"].num();
            if (it.t == L"bd" || it.t == L"bn" || it.t == L"pb" || it.t == L"fm") v.push_back(it);
        }
        accLock(); if (ok) g_awwItems = v; g_awwLoaded = true; accUnlock();
        avFetchMissing();
        if (g_awwWnd) InvalidateRect(g_awwWnd, nullptr, FALSE);
    });
}
static void awwReload() { if (g_awwWnd) awwLoad(); }
static void awwSeen(const std::vector<std::pair<std::wstring, std::wstring>>& its, bool all) {
    std::string body = all ? "{\"a\":\"seenAll\"}" : "{\"a\":\"seen\",\"its\":[";
    if (!all) { for (size_t i = 0; i < its.size(); ++i) body += (i ? "," : "") + std::string("[\"") + u8(its[i].first) + "\",\"" + u8(its[i].second) + "\"]"; body += "]}"; }
    accPush([body]() { std::string out; apiCall(L"POST", L"/a/aw", body, &out); });
}
static void awwClick(int id) {
    if (id == 11) { waClose(g_awwWnd); return; }
    if (id >= 1 && id <= 5) { g_awwTab = id - 1; g_awwOpened[id - 1] = true; g_awwScroll = 0; g_awwSS.sync(0); InvalidateRect(g_awwWnd, nullptr, FALSE); return; }
    if (id == 10) {
        accLock(); for (auto& x : g_awwItems) x.nw = 0; accUnlock();
        awwSeen({}, true);
        InvalidateRect(g_awwWnd, nullptr, FALSE);
        return;
    }
    if (id >= 100) {
        std::pair<std::wstring, std::wstring> p; bool was = false;
        accLock();
        int i = id - 100;
        if (i < (int)g_awwItems.size() && g_awwItems[i].nw) { g_awwItems[i].nw = 0; p = {g_awwItems[i].t, g_awwItems[i].k}; was = true; }
        accUnlock();
        if (was) { awwSeen({p}, false); InvalidateRect(g_awwWnd, nullptr, FALSE); }
    }
}
static LRESULT CALLBACK awwProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_PAINT: { PAINTSTRUCT ps; HDC hdc = BeginPaint(w, &ps); awwPaint(hdc, w); EndPaint(w, &ps); return 0; }
    case WM_ERASEBKGND: return 1;
    case WM_TIMER:
        if (wp == 9) { RECT rc; GetClientRect(w, &rc); float hi = (float)max(0, g_awwContentH - (int)(rc.bottom - FS(134))); if (!ssTick(g_awwSS, 0.0f, hi)) KillTimer(w, 9); g_awwScroll = (int)lroundf(g_awwSS.cur); InvalidateRect(w, nullptr, FALSE); return 0; }  // плавный доезд наград
        if (wp == 3) InvalidateRect(w, nullptr, FALSE); return 0;
    case WM_MOUSEMOVE: {
        REAL x = (short)LOWORD(lp), y = (short)HIWORD(lp);
        int h = -1;
        for (auto it = g_awwHits.rbegin(); it != g_awwHits.rend(); ++it) if (it->r.Contains(x, y) && (it->id < 100 || y > FS(134))) { h = it->id; break; }
        if (h != g_awwHot) { g_awwHot = h; InvalidateRect(w, nullptr, FALSE); }
        SetCursor(LoadCursorW(nullptr, h >= 0 && h < 100 ? IDC_HAND : IDC_ARROW));
        TRACKMOUSEEVENT t = {sizeof(t), TME_LEAVE, w, 0}; TrackMouseEvent(&t);
        return 0;
    }
    case WM_MOUSELEAVE: if (g_awwHot != -1) { g_awwHot = -1; InvalidateRect(w, nullptr, FALSE); } return 0;
    case WM_SETCURSOR: if (LOWORD(lp) == HTCLIENT) return TRUE; break;
    case WM_MOUSEWHEEL: {
        RECT rc; GetClientRect(w, &rc);
        float maxS = (float)max(0, g_awwContentH - (int)(rc.bottom - FS(134)));
        ssKick(w, g_awwSS, 9, 0.0f, maxS, -(float)GET_WHEEL_DELTA_WPARAM(wp) / WHEEL_DELTA * FS(60));  // плавный доезд
        InvalidateRect(w, nullptr, FALSE);
        return 0;
    }
    case WM_LBUTTONDOWN: {
        REAL x = (short)LOWORD(lp), y = (short)HIWORD(lp);
        for (auto it = g_awwHits.rbegin(); it != g_awwHits.rend(); ++it) if (it->r.Contains(x, y) && (it->id < 100 || y > FS(134))) { awwClick(it->id); return 0; }
        if (y < FS(74)) { ReleaseCapture(); SendMessageW(w, WM_NCLBUTTONDOWN, HTCAPTION, 0); }  // шапка - тащить окно
        return 0;
    }
    case WM_KEYDOWN: if (wp == VK_ESCAPE) waClose(w); return 0;
    case WM_DESTROY:
        {   // окно наград закрыли - всё, что было новым, помечаем просмотренным на сервере, чтобы при следующем открытии «НОВОЕ» и точки не возвращались
            bool any = false; accLock(); for (auto& x : g_awwItems) if (x.nw) { x.nw = 0; any = true; } accUnlock();
            if (any) awwSeen({}, true);
        }
        if (g_awwWnd == w) { g_awwWnd = nullptr; g_awwHot = -1; }
        return 0;
    }
    return DefWindowProcW(w, msg, wp, lp);
}
static void awwShow() {
    if (g_awwWnd) { if (IsIconic(g_awwWnd)) ShowWindow(g_awwWnd, SW_RESTORE); bringFront(g_awwWnd); awwLoad(); return; }
    static bool reg = false;
    if (!reg) {
        WNDCLASSEXW wc = {}; wc.cbSize = sizeof(wc); wc.lpfnWndProc = awwProc; wc.hInstance = g_inst; wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hIcon = g_iconBig; wc.hIconSm = g_iconSmall; wc.style = CS_DROPSHADOW; wc.lpszClassName = L"LockstepAwards";
        RegisterClassExW(&wc); reg = true;
    }
    POINT cp; GetCursorPos(&cp);
    HWND nearW = g_pfWnd;
    MONITORINFO mi = {sizeof(mi)};
    GetMonitorInfoW(nearW ? MonitorFromWindow(nearW, MONITOR_DEFAULTTONEAREST) : MonitorFromPoint(cp, MONITOR_DEFAULTTONEAREST), &mi);
    int ww = (int)min(FS(1100), (REAL)(mi.rcWork.right - mi.rcWork.left - 40)), wh = (int)min(FS(780), (REAL)(mi.rcWork.bottom - mi.rcWork.top - 40));
    int x = mi.rcWork.left + (mi.rcWork.right - mi.rcWork.left - ww) / 2, y = mi.rcWork.top + (mi.rcWork.bottom - mi.rcWork.top - wh) / 2;
    for (int i = 0; i < 5; ++i) g_awwOpened[i] = false;
    g_awwTab = 0; g_awwScroll = 0; g_awwHot = -1; g_awwSS.sync(0);
    accLock(); g_awwLoaded = !g_awwItems.empty(); accUnlock();
    g_awwWnd = CreateWindowExW(WS_EX_APPWINDOW, L"LockstepAwards", T(L"Lockstep - мои награды"), WS_POPUP | WS_MINIMIZEBOX, x, y, ww, wh, nullptr, nullptr, g_inst, nullptr);
    if (!g_awwWnd) return;
    dlgFrame(g_awwWnd, pal());
    waIn(g_awwWnd);
    ShowWindow(g_awwWnd, SW_SHOW);
    bringFront(g_awwWnd);
    awwLoad();
}
