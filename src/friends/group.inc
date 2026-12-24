// Группы (docs/GROUPS.md): окно группы (чат слева, участники справа), создание/настройки, приглашение.
// Данные - g_grp/g_grpMsgs/g_grpInv (core.inc, под accLock). Запросы - POST /a/grp через accPush.
struct GHit { RectF r; int act; std::wstring arg; };
// высоты сообщений чата группы не зависят от скролла - кэшируем и пересобираем только при изменении сообщений/ширины/масштаба (иначе замеры текста на каждом кадре прокрутки)
static std::vector<REAL> g_grpLayHs; static unsigned long long g_grpLaySig = 0; static REAL g_grpLayTotal = 0;
static void ntNote(const std::wstring& text);  // уведомления справа снизу (notify.inc)
static void ntInvite(const GInv& v);
static void ntGroupMsg(int cnt);

// ---- список «кто поставил реакцию» по ПКМ на чипе реакции (личный чат и группа), в нашем стиле, непрозрачность 98%
static int emoWhole(const std::wstring& t);                         // emoji.inc (подключён ниже)
static void emoDraw(Graphics& g, int i, const RectF& r, BYTE alpha);  // emoji.inc
static std::wstring rwTime(double ms) {  // как в Telegram: «сегодня в 4:08», «вчера в 4:08», иначе полная дата
    if (ms <= 0) return L"";
    ULONGLONG t = (ULONGLONG)ms * 10000ULL + 116444736000000000ULL;
    FILETIME ft; ft.dwLowDateTime = (DWORD)t; ft.dwHighDateTime = (DWORD)(t >> 32);
    FILETIME lf; SYSTEMTIME st; FileTimeToLocalFileTime(&ft, &lf); FileTimeToSystemTime(&lf, &st);
    SYSTEMTIME now; GetLocalTime(&now);
    auto sameDay = [](const SYSTEMTIME& a, const SYSTEMTIME& b) { return a.wYear == b.wYear && a.wMonth == b.wMonth && a.wDay == b.wDay; };
    wchar_t hm[16]; swprintf(hm, 16, L"%d:%02d", st.wHour, st.wMinute);
    if (sameDay(st, now)) return std::wstring(T(L"сегодня в ")) + hm;
    FILETIME nf; GetSystemTimeAsFileTime(&nf);
    ULONGLONG nn = ((ULONGLONG)nf.dwHighDateTime << 32 | nf.dwLowDateTime) - 864000000000ULL;  // минус сутки
    nf.dwLowDateTime = (DWORD)nn; nf.dwHighDateTime = (DWORD)(nn >> 32);
    FILETIME yl; SYSTEMTIME yst; FileTimeToLocalFileTime(&nf, &yl); FileTimeToSystemTime(&yl, &yst);
    if (sameDay(st, yst)) return std::wstring(T(L"вчера в ")) + hm;
    return cmTime(ms);  // старые - полная дата
}
enum { WM_RWHO_SHOW = WM_APP + 95 };
struct RwRow { std::wstring nick; double at; bool me; std::wstring av; std::wstring id; };
static HWND g_rwWnd = nullptr;
static std::vector<RwRow> g_rwRows;
static std::wstring g_rwEmoji;
static RECT g_rwAnchor;         // чип реакции в экранных координатах
static ULONGLONG g_rwT0 = 0;    // когда открыт (для таймера подгрузки аватарок)
static std::mutex g_rwMx;
static int g_rwHot = -1;         // строка под курсором (подсветка)
// фон подсветки строки (подгоняется редактором tools/mockups/rwhover)
static const REAL RW_HOV_INX = 4;   // отступ от левого/правого края окна, DIP
static const REAL RW_HOV_INY = 0;   // отступ сверху/снизу внутри строки, DIP
static const REAL RW_HOV_RAD = 4;   // скругление, DIP
static const BYTE RW_HOV_R = 180, RW_HOV_G = 225, RW_HOV_B = 255, RW_HOV_A = 17;  // цвет и прозрачность фона
static int rwRowAt(HWND w, int my) {  // индекс строки под курсором или -1
    int row = (int)((my - (FS(9) + FS(28))) / FS(44));
    std::lock_guard<std::mutex> lk(g_rwMx);
    return (row >= 0 && row < (int)g_rwRows.size()) ? row : -1;
}
static LRESULT CALLBACK rwProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    const Pal& P = pal();
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC dc = BeginPaint(w, &ps); RECT rc; GetClientRect(w, &rc);
        HDC mdc = CreateCompatibleDC(dc); HBITMAP bm = CreateCompatibleBitmap(dc, rc.right, rc.bottom); HGDIOBJ ob = SelectObject(mdc, bm);
        {   Graphics g(mdc); g.SetSmoothingMode(SmoothingModeAntiAlias); g.SetTextRenderingHint(TextRenderingHintAntiAlias);
            g.Clear(P.dark ? Color(255, 24, 26, 30) : Color(255, 246, 247, 249));
            RectF all(0, 0, (REAL)rc.right, (REAL)rc.bottom);
            strokeRound(g, withA(P.text, 36), 1.0f, RectF(0.5f, 0.5f, all.Width - 1, all.Height - 1), FS(10));
            Font fn(g_ffSemi, FS(13), g_semiStyle, UnitPixel), fh(g_ffSemi, FS(12), g_semiStyle, UnitPixel), ft(g_ffUI, FS(11), FontStyleRegular, UnitPixel), fe(g_ffUI, FS(15), FontStyleRegular, UnitPixel);
            REAL pad = FS(12), y = FS(9);
            std::lock_guard<std::mutex> lk(g_rwMx);
            int ei = emoWhole(g_rwEmoji);  // смайлик через GDI+ (не DirectWrite)
            auto drawEmo = [&](const RectF& er) { if (ei >= 0) emoDraw(g, ei, er, 255); else { SolidBrush eb(P.text); StringFormat sf; sf.SetAlignment(StringAlignmentCenter); sf.SetLineAlignment(StringAlignmentCenter); g.DrawString(g_rwEmoji.c_str(), -1, &fe, er, &sf, &eb); } };
            drawEmo(RectF(pad, y, FS(18), FS(18)));  // шапка: смайлик + число
            drawTextIn(g, std::to_wstring((int)g_rwRows.size()).c_str(), &fh, P.muted, RectF(pad + FS(24), y + FS(2), FS(60), FS(16)), 0);
            y += FS(28);
            REAL avS = FS(32), txtX = pad + avS + FS(10), rowH = FS(44);  // аватарка слева, ник+время, смайлик справа (как в Telegram)
            REAL txtW = all.Width - txtX - FS(26) - pad;
            int ri = 0;
            for (auto& r : g_rwRows) {
                if (ri == g_rwHot) fillRound(g, Color(RW_HOV_A, RW_HOV_R, RW_HOV_G, RW_HOV_B), RectF(FS(RW_HOV_INX), y + FS(RW_HOV_INY), all.Width - 2 * FS(RW_HOV_INX), rowH - 2 * FS(RW_HOV_INY)), FS(RW_HOV_RAD));
                ++ri;
                drawAvatar(g, r.av, r.nick, RectF(pad, y + (rowH - avS) / 2, avS, avS), avS / 2);
                drawTextIn(g, r.nick.c_str(), &fn, r.me ? P.accent : P.text, RectF(txtX, y + FS(5), txtW, FS(17)), 0);
                std::wstring tm = rwTime(r.at); if (!tm.empty()) drawTextIn(g, tm.c_str(), &ft, P.muted, RectF(txtX, y + FS(22), txtW, FS(15)), 0);
                drawEmo(RectF(all.Width - pad - FS(20), y + (rowH - FS(18)) / 2, FS(18), FS(18)));
                y += rowH;
            }
        }
        BitBlt(dc, 0, 0, rc.right, rc.bottom, mdc, 0, 0, SRCCOPY);
        SelectObject(mdc, ob); DeleteObject(bm); DeleteDC(mdc); EndPaint(w, &ps); return 0;
    }
    case WM_TIMER: if (wp == 1) { InvalidateRect(w, nullptr, FALSE); if (GetTickCount64() - g_rwT0 > 4000) KillTimer(w, 1); } return 0;  // подгруженные аватарки появляются (до ~4 с)
    case WM_MOUSEMOVE: {
        int row = rwRowAt(w, (short)HIWORD(lp));
        if (row != g_rwHot) { g_rwHot = row; InvalidateRect(w, nullptr, FALSE); }
        TRACKMOUSEEVENT tme = { sizeof(tme), TME_LEAVE, w, 0 }; TrackMouseEvent(&tme);
        return 0;
    }
    case WM_MOUSELEAVE: if (g_rwHot != -1) { g_rwHot = -1; InvalidateRect(w, nullptr, FALSE); } return 0;
    case WM_SETCURSOR: if (LOWORD(lp) == HTCLIENT && g_rwHot >= 0) { SetCursor(LoadCursor(nullptr, IDC_HAND)); return TRUE; } break;
    case WM_ACTIVATE: if (LOWORD(wp) == WA_INACTIVE) DestroyWindow(w); return 0;
    case WM_KEYDOWN: if (wp == VK_ESCAPE) DestroyWindow(w); return 0;
    case WM_LBUTTONDOWN: {  // клик по строке - профиль того, кто поставил реакцию
        int my = (short)HIWORD(lp); std::wstring openId;
        {   std::lock_guard<std::mutex> lk(g_rwMx);
            int row = (int)((my - (FS(9) + FS(28))) / FS(44));
            if (row >= 0 && row < (int)g_rwRows.size() && !g_rwRows[row].id.empty()) openId = g_rwRows[row].me ? L"me" : g_rwRows[row].id;
        }
        DestroyWindow(w);
        if (!openId.empty()) frOpenProfile(openId);
        return 0;
    }
    case WM_RBUTTONDOWN: DestroyWindow(w); return 0;
    case WM_DESTROY: if (g_rwWnd == w) g_rwWnd = nullptr; return 0;
    }
    return DefWindowProcW(w, msg, wp, lp);
}
static void reactWhoShow(HWND owner) {  // по готовым g_rwRows/g_rwAnchor открыть список справа от реакции
    static bool reg = false;
    if (!reg) { WNDCLASSW wc = {}; wc.lpfnWndProc = rwProc; wc.hInstance = GetModuleHandleW(nullptr); wc.lpszClassName = L"LockstepReactWho"; wc.hCursor = LoadCursor(nullptr, IDC_ARROW); wc.style = CS_DROPSHADOW; RegisterClassW(&wc); reg = true; }
    if (g_rwWnd) { DestroyWindow(g_rwWnd); g_rwWnd = nullptr; }
    REAL rowW = FS(120); int n;
    HDC sdc = GetDC(nullptr);
    {   Graphics g(sdc); Font fn(g_ffSemi, FS(13), g_semiStyle, UnitPixel), ft(g_ffUI, FS(11), FontStyleRegular, UnitPixel);
        std::lock_guard<std::mutex> lk(g_rwMx); n = (int)g_rwRows.size();
        for (auto& r : g_rwRows) { REAL nw = textW(g, r.nick.c_str(), &fn), tw = textW(g, rwTime(r.at).c_str(), &ft); rowW = max(rowW, max(nw, tw)); }  // ник и время в разных строках
    }
    ReleaseDC(nullptr, sdc);
    if (n < 1) return;
    int w = (int)(rowW + FS(32) + FS(10) + FS(28) + FS(26)); w = max(w, (int)FS(200)); w = min(w, (int)FS(400));  // аватарка + ник/время + смайлик справа
    int h = (int)(FS(9) + FS(28) + n * FS(44) + FS(8));
    int x = g_rwAnchor.right + (int)FS(8), y = g_rwAnchor.top - (int)FS(6);
    HMONITOR mon = MonitorFromPoint(POINT{ g_rwAnchor.right, g_rwAnchor.top }, MONITOR_DEFAULTTONEAREST); MONITORINFO mi = { sizeof(mi) }; GetMonitorInfoW(mon, &mi);
    if (x + w > mi.rcWork.right) x = g_rwAnchor.left - (int)FS(8) - w;  // нет места справа - показать слева
    if (x < mi.rcWork.left) x = mi.rcWork.left;
    if (y + h > mi.rcWork.bottom) y = mi.rcWork.bottom - h;
    if (y < mi.rcWork.top) y = mi.rcWork.top;
    HWND pw = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_LAYERED, L"LockstepReactWho", L"", WS_POPUP, x, y, w, h, owner, nullptr, GetModuleHandleW(nullptr), nullptr);
    DWORD corner = 2; DwmSetWindowAttribute(pw, 33, &corner, sizeof(corner));
    SetLayeredWindowAttributes(pw, 0, 250, LWA_ALPHA);  // 98%
    g_rwHot = -1; g_rwWnd = pw; g_rwT0 = GetTickCount64(); SetTimer(pw, 1, 200, nullptr); ShowWindow(pw, SW_SHOWNA); SetForegroundWindow(pw); SetFocus(pw);
}
// склейка частых ПКМ по реакции: одно задание в очереди загрузок, оно всегда берёт
// последние параметры; показывается только результат последнего клика (g_rwGen).
struct RwReq { bool grp; std::wstring peer; long long id; std::wstring emoji; RECT anchor; HWND owner; long gen; };
static std::mutex g_rwReqMx;
static RwReq g_rwReq;
static bool g_rwReqPending = false;
static volatile long g_rwGen = 0;
static void reactWhoFetch(bool grp, const std::wstring& peer, long long id, const std::wstring& emoji, RECT anchor, HWND owner) {
    long gen = InterlockedIncrement(&g_rwGen);
    bool start = false;
    {   std::lock_guard<std::mutex> lk(g_rwReqMx);
        g_rwReq = { grp, peer, id, emoji, anchor, owner, gen };
        if (!g_rwReqPending) { g_rwReqPending = true; start = true; }
    }
    if (!start) return;  // задание уже в работе - оно подхватит эти параметры
    accPushLoad([]() {
        for (;;) {
            RwReq q; { std::lock_guard<std::mutex> lk(g_rwReqMx); q = g_rwReq; }
            std::string body = q.grp ? ("{\"a\":\"rwho\",\"id\":" + std::to_string(q.id) + ",\"e\":\"" + jEsc(q.emoji) + "\"}")
                                     : ("{\"a\":\"rwho\",\"peer\":\"" + u8(q.peer) + "\",\"id\":" + std::to_string(q.id) + ",\"e\":\"" + jEsc(q.emoji) + "\"}");
            std::string r; JV j; int code = apiCall(L"POST", q.grp ? L"/a/grp" : L"/a/dm", body, &r);
            if (q.gen == g_rwGen) {  // не устарело за время запроса
                std::vector<RwRow> rows;
                if (code == 200 && jParseUtf8(r, j)) for (auto& x : j[L"who"].a) rows.push_back({ x[L"nick"].str(), jnum(x[L"at"]), x[L"me"].num() != 0, x[L"av"].str(), x[L"id"].str() });  // jnum - полное double (num() режет время в мс до int)
                g_rwAnchor = q.anchor; g_rwEmoji = q.emoji;
                { std::lock_guard<std::mutex> lk(g_rwMx); g_rwRows = std::move(rows); }
                PostMessageW(q.owner, WM_RWHO_SHOW, 0, 0);
            }
            std::lock_guard<std::mutex> lk(g_rwReqMx);
            if (g_rwReq.gen == q.gen) { g_rwReqPending = false; return; }  // новых кликов нет - выходим
            // иначе параметры обновились за время запроса - повторяем цикл с последними
        }
    });
}
// ---- текст чата через DirectWrite: цветные смайлики и подбор шрифта для любых символов (GDI+ так не умеет).
// Рисуется прямо в буфер окна (тот же HDC, что у GDI+): перед этим GDI+ сбрасывается (Flush).
static ID2D1Factory* g_d2f;
static IDWriteFactory* g_dwf;
static ID2D1DCRenderTarget* g_dcrt;
#ifdef SITE_SHOTS
static void shotLog(const char*);
#endif
static bool dwInit() {
    if (g_dcrt) return true;
    if (!g_d2f && FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &g_d2f))) return false;
    if (!g_dwf && FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), (IUnknown**)&g_dwf))) return false;
    D2D1_RENDER_TARGET_PROPERTIES rp = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE), 96.0f, 96.0f);
    return SUCCEEDED(g_d2f->CreateDCRenderTarget(&rp, &g_dcrt));
}
#include "emoji.inc"

// строка с нашими смайликами в одну строку мелким фиксированным размером (GDI+), обрезка по ширине «…».
// Для превью цитат и баннера ответа, где dwDraw рисовал бы смайлики крупными (как в сообщении).
static void emoLine(Graphics& g, const std::wstring& t, Font& f, const Color& col, REAL x, REAL y, REAL maxW, REAL emoPx) {
    REAL right = x + maxW, lh = f.GetHeight(&g);
    SolidBrush br(col);
    StringFormat sf; sf.SetFormatFlags(StringFormatFlagsNoWrap | StringFormatFlagsMeasureTrailingSpaces);
    size_t i = 0;
    while (i < t.size()) {
        size_t l = 0; int e = emoMatch(t.c_str() + i, t.size() - i, &l);
        if (e >= 0) {
            if (x + emoPx > right) break;
            emoDraw(g, e, RectF(x, y + (lh - emoPx) / 2, emoPx, emoPx), 255);
            x += emoPx + emoPx * 0.08f; i += l; continue;
        }
        size_t j = i; while (j < t.size()) { size_t ll = 0; if (emoMatch(t.c_str() + j, t.size() - j, &ll) >= 0) break; ++j; }
        std::wstring run = t.substr(i, j - i);
        RectF bb; g.MeasureString(run.c_str(), (INT)run.size(), &f, RectF(0, 0, 100000, 1000), &sf, &bb);
        if (x + bb.Width <= right) { g.DrawString(run.c_str(), -1, &f, PointF(x, y), &sf, &br); x += bb.Width; i = j; }
        else { StringFormat se; se.SetTrimming(StringTrimmingEllipsisCharacter); se.SetFormatFlags(StringFormatFlagsNoWrap); g.DrawString(run.c_str(), -1, &f, RectF(x, y, right - x, lh + 2), &se, &br); break; }
    }
}

// ссылки в тексте (16.12): http(s)://... или www. до пробела; хвостовая пунктуация не входит
struct DwLink { UINT32 at, len; std::wstring url; };
static std::vector<DwLink> dwLinksOf(const std::wstring& t) {
    std::vector<DwLink> v;
    for (size_t i = 0; i < t.size();) {
        bool h = (t.compare(i, 7, L"http://") == 0 || t.compare(i, 8, L"https://") == 0), w = t.compare(i, 4, L"www.") == 0;
        if ((h || w) && (i == 0 || iswspace(t[i - 1]) || t[i - 1] == L'(' || t[i - 1] == L'«')) {
            size_t e = i; while (e < t.size() && !iswspace(t[e]) && t[e] != L'»') ++e;
            while (e > i && wcschr(L".,;:!?)\"'", t[e - 1])) --e;
            if (e - i > (h ? 8u : 5u)) { std::wstring u = t.substr(i, e - i); if (w) u = L"https://" + u; v.push_back({(UINT32)i, (UINT32)(e - i), u}); }
            i = e; continue;
        }
        ++i;
    }
    return v;
}
static Color g_dwLinkC(255, 120, 170, 255);
// кэш форматов текста по параметрам (раньше CreateTextFormat + многоточие создавались на каждый вызов dwDraw)
struct DwFmtKey { int px10; bool bold, wrap; int align; bool operator<(const DwFmtKey& o) const {
    if (px10 != o.px10) return px10 < o.px10; if (bold != o.bold) return bold < o.bold; if (wrap != o.wrap) return wrap < o.wrap; return align < o.align; } };
static std::map<DwFmtKey, IDWriteTextFormat*> g_dwFmt;
static IDWriteTextFormat* dwFormat(REAL px, bool bold, bool wrap, int align) {
    DwFmtKey k{ (int)lround(px * 10), bold, wrap, align };
    auto it = g_dwFmt.find(k); if (it != g_dwFmt.end()) return it->second;
    IDWriteTextFormat* f = nullptr;
    if (FAILED(g_dwf->CreateTextFormat(L"Segoe UI", nullptr, bold ? DWRITE_FONT_WEIGHT_SEMI_BOLD : DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
                                      DWRITE_FONT_STRETCH_NORMAL, px, L"ru-ru", &f))) return nullptr;
    f->SetWordWrapping(wrap ? DWRITE_WORD_WRAPPING_WRAP : DWRITE_WORD_WRAPPING_NO_WRAP);
    f->SetTextAlignment(align == 1 ? DWRITE_TEXT_ALIGNMENT_CENTER : align == 2 ? DWRITE_TEXT_ALIGNMENT_TRAILING : DWRITE_TEXT_ALIGNMENT_LEADING);
    if (!wrap) {  // одна строка: многоточие в конце
        IDWriteInlineObject* el = nullptr;
        if (SUCCEEDED(g_dwf->CreateEllipsisTrimmingSign(f, &el))) { DWRITE_TRIMMING tr = {DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0}; f->SetTrimming(&tr, el); el->Release(); }
    }
    g_dwFmt[k] = f; return f;  // формат живёт в кэше (CreateTextLayout держит свою ссылку)
}
// кэш готовых раскладок: раньше CreateTextLayout + emoInlineAll выполнялись для каждого сообщения на каждый кадр - отсюда лаги при прокрутке
static std::map<std::wstring, IDWriteTextLayout*> g_dwLay;
static std::deque<std::wstring> g_dwLayQ;
static IDWriteTextLayout* dwLayout(const std::wstring& t, REAL px, bool bold, REAL w, bool wrap, int align = 0) {
    if (!dwInit() || t.empty()) return nullptr;
    wchar_t hk[128];
    swprintf(hk, 128, L"%d|%d|%d|%d|%d|%d|%d\x01", (int)lround(px * 10), bold ? 1 : 0, wrap ? 1 : 0, align, (int)lround(w), g_dwLinkOn ? 1 : 0, (int)lround(g_emoK * 100));
    std::wstring key = hk; key += t;
    auto it = g_dwLay.find(key);
    if (it != g_dwLay.end()) { it->second->AddRef(); return it->second; }  // вызывающий владеет своей ссылкой (Release как раньше)
    IDWriteTextFormat* f = dwFormat(px, bold, wrap, align);
    if (!f) return nullptr;
    IDWriteTextLayout* l = nullptr;
    g_dwf->CreateTextLayout(t.c_str(), (UINT32)t.size(), f, max(1.0f, w), 10000.0f, &l);
    if (!l) return nullptr;
    emoInlineAll(l, t, px);  // наши смайлики - картинками Noto
    if (g_dwLinkOn) for (auto& k : dwLinksOf(t)) l->SetUnderline(TRUE, {k.at, k.len});
    l->AddRef(); g_dwLay[key] = l; g_dwLayQ.push_back(key);  // кэш держит свою ссылку
    if (g_dwLayQ.size() > 400) { auto ok = g_dwLayQ.front(); g_dwLayQ.pop_front(); auto f2 = g_dwLay.find(ok); if (f2 != g_dwLay.end()) { f2->second->Release(); g_dwLay.erase(f2); } }
    return l;
}
static REAL dwHeight(const std::wstring& t, REAL px, REAL w, bool bold = false) {
    IDWriteTextLayout* l = dwLayout(t, px, bold, w, true);
    if (!l) return px * 1.35f;
    DWRITE_TEXT_METRICS m; l->GetMetrics(&m); l->Release();
    return m.height;
}
static REAL dwWidth(const std::wstring& t, REAL px, bool bold = false) {
    IDWriteTextLayout* l = dwLayout(t, px, bold, 4000, false);
    if (!l) return 0;
    DWRITE_TEXT_METRICS m; l->GetMetrics(&m); l->Release();
    return m.widthIncludingTrailingWhitespace;
}
// --- батч текста: вместо BindDC/BeginDraw/EndDraw на КАЖДЫЙ кусок текста (десятки за кадр - главный тормоз прокрутки) собираем все тексты кадра и рисуем одним BeginDraw/EndDraw ---
struct DwJob { IDWriteTextLayout* l; REAL x, y; Color c; bool hasClip; RectF clip; };
static bool g_dwBatch = false;
static std::vector<DwJob> g_dwJobs;
static void dwBatchBegin() { g_dwBatch = true; }
static void dwBatchEnd(Graphics& g) {
    g_dwBatch = false;
    if (g_dwJobs.empty()) return;
    if (!g_dwDC || !g_dcrt) { for (auto& j : g_dwJobs) if (j.l) j.l->Release(); g_dwJobs.clear(); return; }
    g.Flush(FlushIntentionSync);  // один раз за кадр, а не перед каждым текстом
    if (SUCCEEDED(g_dcrt->BindDC(g_dwDC, &g_dwRc))) {
        g_dcrt->BeginDraw();
        ID2D1SolidColorBrush* br = nullptr;
        g_dcrt->CreateSolidColorBrush(D2D1::ColorF(0, 0, 0, 1), &br);
        for (auto& j : g_dwJobs) {
            if (!j.l) continue;
            if (j.hasClip) g_dcrt->PushAxisAlignedClip(D2D1::RectF(j.clip.X, j.clip.Y, j.clip.GetRight(), j.clip.GetBottom()), D2D1_ANTIALIAS_MODE_ALIASED);
            if (br) { br->SetColor(D2D1::ColorF(j.c.GetR() / 255.0f, j.c.GetG() / 255.0f, j.c.GetB() / 255.0f, j.c.GetA() / 255.0f)); g_dcrt->DrawTextLayout(D2D1::Point2F(j.x, j.y), j.l, br, (D2D1_DRAW_TEXT_OPTIONS)4 /* ENABLE_COLOR_FONT */); }
            if (j.hasClip) g_dcrt->PopAxisAlignedClip();
            j.l->Release();
        }
        if (br) br->Release();
        if (g_dcrt->EndDraw() == D2DERR_RECREATE_TARGET) { emoD2Reset(); g_dcrt->Release(); g_dcrt = nullptr; }
    } else {
        for (auto& j : g_dwJobs) if (j.l) j.l->Release();
    }
    g_dwJobs.clear();
}
// y - верх текста; valign: 0 сверху, 1 по центру r
static void dwDraw(Graphics& g, const std::wstring& t, const RectF& r, REAL px, const Color& c, bool wrap, int align = 0, bool bold = false,
                   const RectF* clip = nullptr, int valign = 0) {
    if (!g_dwDC || t.empty()) return;
    {   // строка - один смайлик (панель, реакции): сразу картинкой
        int ei = emoWhole(t);
        if (ei >= 0) {
            REAL s = px * g_emoK;
            REAL x = align == 1 ? r.X + (r.Width - s) / 2 : align == 2 ? r.GetRight() - s : r.X;
            REAL y = valign == 1 ? r.Y + (r.Height - s) / 2 : r.Y + px * 0.08f;
            emoDraw(g, ei, RectF(x, y, s, s));
            return;
        }
    }
#ifdef SITE_SHOTS
    {   // Wine без цветных смайликов: смайлик - готовой картинкой
        UINT cp = t[0];
        if (t.size() >= 2 && IS_HIGH_SURROGATE(t[0])) cp = 0x10000 + ((t[0] - 0xD800) << 10) + (t[1] - 0xDC00);
        size_t n = cp >= 0x10000 ? 2 : 1;
        if (t.size() > n && t[n] == 0xFE0F) ++n;
        if ((cp >= 0x1F000 || (cp >= 0x2600 && cp < 0x27C0)) && n == t.size()) {
            wchar_t p[MAX_PATH]; GetModuleFileNameW(nullptr, p, MAX_PATH); *wcsrchr(p, L'\\') = 0;
            wchar_t f[MAX_PATH]; swprintf(f, MAX_PATH, L"%ls\\emoji\\%x.png", p, cp);
            Bitmap im(f);
            if (im.GetLastStatus() == Ok) {
                REAL s = px * 1.15f, hh = s * im.GetHeight() / (REAL)im.GetWidth();
                REAL x = align == 1 ? r.X + (r.Width - s) / 2 : align == 2 ? r.GetRight() - s : r.X;
                REAL y = valign == 1 ? r.Y + (r.Height - hh) / 2 : r.Y + px * 0.12f;
                g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
                g.DrawImage(&im, RectF(x, y, s, hh));
                return;
            }
        }
    }
#endif
    IDWriteTextLayout* l = dwLayout(t, px, bold, r.Width, wrap, align);
    if (!l) return;
#ifndef SITE_SHOTS
    if (g_dwBatch && (!g_dwLinkOn || dwLinksOf(t).empty())) {  // в режиме батча - отложить (кроме текста со ссылками - он рисуется сразу); отрисуется пачкой в dwBatchEnd
        REAL y = r.Y;
        if (valign == 1) { DWRITE_TEXT_METRICS m; l->GetMetrics(&m); y = r.Y + (r.Height - m.height) / 2; }
        g_dwJobs.push_back({l, r.X, y, c, clip != nullptr, clip ? *clip : RectF()});
        return;
    }
#endif
    g.Flush(FlushIntentionSync);
#ifdef SITE_SHOTS
    // Wine: DC-цель не берет то, что уже нарисовано в буфере, - рисуем в маленький прямоугольник текста и подкладываем его копию
    RECT sub;
    {
        DWRITE_TEXT_METRICS mt; l->GetMetrics(&mt);
        REAL yy = valign == 1 ? r.Y + (r.Height - mt.height) / 2 : r.Y;
        REAL x0 = r.X - 4, y0 = yy - 4, x1 = r.X + max(r.Width, mt.widthIncludingTrailingWhitespace) + 8, y1 = yy + mt.height + 8;
        if (clip) { x0 = max(x0, clip->X); y0 = max(y0, clip->Y); x1 = min(x1, clip->GetRight()); y1 = min(y1, clip->GetBottom()); }
        sub = {max((LONG)g_dwRc.left, (LONG)floor(x0)), max((LONG)g_dwRc.top, (LONG)floor(y0)), min((LONG)g_dwRc.right, (LONG)ceil(x1)), min((LONG)g_dwRc.bottom, (LONG)ceil(y1))};
    }
    if (sub.right <= sub.left || sub.bottom <= sub.top) { l->Release(); return; }
    if (SUCCEEDED(g_dcrt->BindDC(g_dwDC, &sub))) {
        g_dcrt->BeginDraw();
        {
            int bw = sub.right - sub.left, bh = sub.bottom - sub.top;
            BITMAPINFO bi = {}; bi.bmiHeader.biSize = sizeof(bi.bmiHeader); bi.bmiHeader.biWidth = bw; bi.bmiHeader.biHeight = -bh;
            bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; bi.bmiHeader.biCompression = BI_RGB;
            void* bits = nullptr; HDC md = CreateCompatibleDC(g_dwDC); HBITMAP hb = CreateDIBSection(g_dwDC, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
            HGDIOBJ o = SelectObject(md, hb); BitBlt(md, 0, 0, bw, bh, g_dwDC, sub.left, sub.top, SRCCOPY); GdiFlush();
            ID2D1Bitmap* bmp = nullptr;
            g_dcrt->CreateBitmap(D2D1::SizeU(bw, bh), bits, bw * 4, D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE)), &bmp);
            if (bmp) { g_dcrt->DrawBitmap(bmp, D2D1::RectF(0, 0, (float)bw, (float)bh), 1.0f, D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR); bmp->Release(); }
            SelectObject(md, o); DeleteObject(hb); DeleteDC(md);
            g_dcrt->SetTransform(D2D1::Matrix3x2F::Translation(-(float)(sub.left - g_dwRc.left), -(float)(sub.top - g_dwRc.top)));
        }
#else
    if (SUCCEEDED(g_dcrt->BindDC(g_dwDC, &g_dwRc))) {
        g_dcrt->BeginDraw();
#endif
        if (clip) g_dcrt->PushAxisAlignedClip(D2D1::RectF(clip->X, clip->Y, clip->GetRight(), clip->GetBottom()), D2D1_ANTIALIAS_MODE_ALIASED);
        ID2D1SolidColorBrush* br = nullptr;
        g_dcrt->CreateSolidColorBrush(D2D1::ColorF(c.GetR() / 255.0f, c.GetG() / 255.0f, c.GetB() / 255.0f, c.GetA() / 255.0f), &br);
        REAL y = r.Y;
        if (valign == 1) { DWRITE_TEXT_METRICS m; l->GetMetrics(&m); y = r.Y + (r.Height - m.height) / 2; }
        ID2D1SolidColorBrush* lbr = nullptr;  // ссылки - своим цветом
        auto lk = g_dwLinkOn ? dwLinksOf(t) : std::vector<DwLink>();
        if (!lk.empty() && SUCCEEDED(g_dcrt->CreateSolidColorBrush(D2D1::ColorF(g_dwLinkC.GetR() / 255.0f, g_dwLinkC.GetG() / 255.0f, g_dwLinkC.GetB() / 255.0f, c.GetA() / 255.0f), &lbr)))
            for (auto& k : lk) l->SetDrawingEffect(lbr, {k.at, k.len});
        if (br) g_dcrt->DrawTextLayout(D2D1::Point2F(r.X, y), l, br, (D2D1_DRAW_TEXT_OPTIONS)4 /* ENABLE_COLOR_FONT */);
        if (br) br->Release();
        if (lbr) lbr->Release();
        if (clip) g_dcrt->PopAxisAlignedClip();
#ifdef SITE_SHOTS
        g_dcrt->SetTransform(D2D1::Matrix3x2F::Identity());
#endif
        if (g_dcrt->EndDraw() == D2DERR_RECREATE_TARGET) { emoD2Reset(); g_dcrt->Release(); g_dcrt = nullptr; }
    }
    l->Release();
}
// места ссылок в тексте (для нажатия): прямоугольники строк каждой ссылки
static std::vector<std::pair<RectF, std::wstring>> dwLinkRects(const std::wstring& t, const RectF& r, REAL px, bool wrap) {
    std::vector<std::pair<RectF, std::wstring>> out;
    auto lk = dwLinksOf(t);
    if (lk.empty()) return out;
    IDWriteTextLayout* l = dwLayout(t, px, false, r.Width, wrap);
    if (!l) return out;
    for (auto& k : lk) {
        UINT32 n = 0; l->HitTestTextRange(k.at, k.len, r.X, r.Y, nullptr, 0, &n);
        if (!n) continue;
        std::vector<DWRITE_HIT_TEST_METRICS> m(n);
        if (SUCCEEDED(l->HitTestTextRange(k.at, k.len, r.X, r.Y, m.data(), n, &n)))
            for (UINT32 q = 0; q < n; ++q) out.push_back({RectF(m[q].left, m[q].top, m[q].width, m[q].height), k.url});
    }
    l->Release();
    return out;
}
// открыть ссылку: только http/https, в браузере по умолчанию (YouTube - своим окном, если есть)
static bool ytOpen(const std::wstring& url);
static void linkOpen(const std::wstring& url) {
    if (url.compare(0, 7, L"http://") != 0 && url.compare(0, 8, L"https://") != 0) return;
    if (ytOpen(url)) return;
    ShellExecuteW(nullptr, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}
// YouTube (16.12): ролик открывается отдельным окном без панелей браузера (Edge в режиме приложения) по центру экрана.
// id из youtube.com/watch?v=, youtu.be/, /shorts/, /live/; метка времени t сохраняется. Нет Edge - обычный браузер.
static std::wstring ytId(const std::wstring& url, std::wstring* tm) {
    std::wstring u = url, low = url;
    for (auto& ch : low) ch = towlower(ch);
    size_t h = low.find(L"://"); if (h == std::wstring::npos) return L"";
    size_t ps = low.find(L'/', h + 3);
    std::wstring host = low.substr(h + 3, ps == std::wstring::npos ? std::wstring::npos : ps - h - 3), path = ps == std::wstring::npos ? L"" : u.substr(ps);
    if (host.compare(0, 4, L"www.") == 0) host = host.substr(4);
    if (host.compare(0, 2, L"m.") == 0) host = host.substr(2);
    auto qarg = [&](const wchar_t* k) -> std::wstring {
        size_t q = path.find(L'?'); if (q == std::wstring::npos) return L"";
        std::wstring qs = L"&" + path.substr(q + 1), key = std::wstring(L"&") + k + L"=";
        size_t p = qs.find(key); if (p == std::wstring::npos) return L"";
        size_t e = qs.find_first_of(L"&#", p + key.size());
        return qs.substr(p + key.size(), e == std::wstring::npos ? std::wstring::npos : e - p - key.size());
    };
    std::wstring id;
    if (host == L"youtu.be") { id = path.substr(1); }
    else if (host == L"youtube.com" || host == L"music.youtube.com") {
        if (path.compare(0, 6, L"/watch") == 0) id = qarg(L"v");
        else for (const wchar_t* pre : {L"/shorts/", L"/live/", L"/embed/"}) if (path.compare(0, wcslen(pre), pre) == 0) { id = path.substr(wcslen(pre)); break; }
    }
    size_t e = id.find_first_of(L"?&#/"); if (e != std::wstring::npos) id = id.substr(0, e);
    if (id.size() < 6 || id.size() > 20) return L"";
    for (wchar_t ch : id) if (!iswalnum(ch) && ch != L'-' && ch != L'_') return L"";
    if (tm) { *tm = qarg(L"t"); for (wchar_t ch : *tm) if (!iswalnum(ch)) { tm->clear(); break; } }
    return id;
}
static bool ytWinOpen(const std::wstring& id, const std::wstring& tm);  // ytwin.inc: плеер в своём окне (WebView2)
// Edge в режиме приложения: запасной путь, если WebView2 нет
static bool ytEdgeApp(const std::wstring& target) {
    wchar_t edge[MAX_PATH] = {}; DWORD sz = sizeof(edge);
    if (RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\App Paths\\msedge.exe", nullptr, RRF_RT_REG_SZ, nullptr, edge, &sz) != ERROR_SUCCESS) {
        sz = sizeof(edge);
        if (RegGetValueW(HKEY_CURRENT_USER, L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\App Paths\\msedge.exe", nullptr, RRF_RT_REG_SZ, nullptr, edge, &sz) != ERROR_SUCCESS) return false;
    }
    if (GetFileAttributesW(edge) == INVALID_FILE_ATTRIBUTES) return false;
    POINT cp; GetCursorPos(&cp);
    MONITORINFO mi = {sizeof(mi)}; GetMonitorInfoW(MonitorFromPoint(cp, MONITOR_DEFAULTTONEAREST), &mi);
    int mw = mi.rcWork.right - mi.rcWork.left, mh = mi.rcWork.bottom - mi.rcWork.top;
    int w = min(1280, mw * 3 / 4), h = w * 9 / 16 + 40;
    int x = mi.rcWork.left + (mw - w) / 2, y = mi.rcWork.top + (mh - h) / 2;
    wchar_t args[1024];
    swprintf(args, 1024, L"--app=\"%ls\" --window-size=%d,%d --window-position=%d,%d", target.c_str(), w, h, x, y);
    return (INT_PTR)ShellExecuteW(nullptr, L"open", edge, args, nullptr, SW_SHOWNORMAL) > 32;
}
static bool ytOpen(const std::wstring& url) {
    std::wstring tm, id = ytId(url, &tm);
    if (id.empty()) return false;
    if (ytWinOpen(id, tm)) return true;
    return ytEdgeApp(L"https://lockstep.cadentastudio.com/yt?v=" + id + (tm.empty() ? L"" : L"&t=" + tm));
}
// смайлики для панели и быстрых реакций
static const wchar_t* G_EMOJI[] = {L"\U0001F44D", L"\u2764\uFE0F", L"\U0001F602", L"\U0001F525", L"\U0001F44C", L"\U0001F62E", L"\U0001F622", L"\U0001F621",
    L"\U0001F60E", L"\U0001F914", L"\U0001F64F", L"\U0001F44F", L"\U0001F4AA", L"\U0001F480", L"\U0001F389", L"\u2705",
    L"\u274C", L"\u26A0\uFE0F", L"\U0001F3AF", L"\U0001F52B", L"\U0001F6E1\uFE0F", L"\U0001F48E", L"\U0001F4B0", L"\u23F1\uFE0F",
    L"\U0001F60A", L"\U0001F605", L"\U0001F923", L"\U0001F610", L"\U0001F634", L"\U0001F92F", L"\U0001F440", L"\U0001F44B"};
static const int G_QUICK = 4;  // первые 4 - быстрые реакции при наведении
enum { GA_NONE, GA_CLOSE, GA_MIN, GA_SETTINGS, GA_CODE, GA_SEND, GA_REPLY, GA_REACT, GA_UNREPLY, GA_INVITE, GA_READY, GA_RCHECK, GA_LEAVE, GA_DISBAND,
       GA_MEMBER, GA_EMOJI, GA_PIN, GA_CDM, GA_CDP, GA_CDGO, GA_INVCLOSE, GA_INVADD, GA_INVUN, GA_INVROW, GA_CDEDIT,
       GS_OK, GS_CANCEL, GS_INV0, GS_INV1, GS_CHAT0, GS_CHAT1, GS_RD0, GS_RD1,
       GI_ACCEPT, GI_DECLINE };
static HWND g_gw, g_gEd;                 // окно группы, поле чата
static HWND g_gsw, g_gsName, g_gsMax;    // окно создания/настроек и его поля
static HWND g_giw;                       // окно приглашения
static HFONT g_gFont;
static HBRUSH g_gBrush;
static std::vector<GHit> g_gHits, g_gsHits, g_giHits;
static int g_gHot = -1, g_gsHot = -1, g_giHot = -1;
static GHit g_gHotH{RectF(), -1, L""}, g_gsHotH{RectF(), -1, L""}, g_giHotH{RectF(), -1, L""};  // что под курсором: действие и аргумент (индексы меняются при отрисовке)
static REAL g_gScroll = 0, g_gTotal = 0, g_gViewH = 0;  // прокрутка чата: 0 - внизу
static SmoothScroll g_gSS;  // плавный (инерционный) скролл чата группы
static bool g_gWasIn = false;          // окно видело группу (чтобы закрыться после распада)
static HWND g_gEmo = nullptr;           // панель смайликов
static long long g_gReply = 0;          // отвечаем на сообщение
static long long g_gHoverMsg = 0;        // сообщение под курсором (кнопки ответа и реакции)
static std::wstring g_gToast;            // короткое сообщение вверху окна
static ULONGLONG g_gToastAt = 0;
static bool g_gsCreate = true;           // окно настроек: создание (true) или настройки (false)
static int g_gsInv = 0, g_gsChat = 1, g_gsRd = 0;
static std::wstring g_gsErr;
static GInv g_giCur;                     // показанное приглашение
static std::vector<std::wstring> g_giSeen;  // приглашения, которые уже показывали (gid)
static const int GW_W = 840, GW_H = 580, GS_W = 440, GS_H = 530, GI_W = 420, GI_H = 380;

static bool g_cdSendWait = false;
static HWND g_gCdEd = nullptr;
static void grpCall(const std::string& body, const std::wstring& okMsg);
static void cdSetLocal(int v) {  // сразу у себя; на сервер - через 350 мс после последнего нажатия
    v = max(1, min(600, v));
    accLock(); g_grp.cd = v; accUnlock();
    g_cdPendAt = GetTickCount64(); g_cdSendWait = true;
    if (g_gw) { SetTimer(g_gw, 2, 350, nullptr); InvalidateRect(g_gw, nullptr, FALSE); }
}
static void cdFlush() {
    if (!g_cdSendWait) return;
    g_cdSendWait = false; if (g_gw) KillTimer(g_gw, 2);
    int v; accLock(); v = g_grp.cd; accUnlock();
    g_cdPendAt = GetTickCount64();
    grpCall("{\"a\":\"cd\",\"sec\":" + std::to_string(v) + "}", L"");
}
// значок закрепа (Tabler pin, 24x24): игла и шляпка, линии с закруглёнными концами
static void dmPinIcon(Graphics& g, const RectF& r, const Color& c, REAL rot = 0, REAL sc = 1) {
    GraphicsState gs = g.Save();
    REAL cxr = r.X + r.Width / 2, cyr = r.Y + r.Height / 2;
    g.TranslateTransform(cxr, cyr); g.RotateTransform(rot); g.ScaleTransform(sc, sc); g.TranslateTransform(-cxr, -cyr);
    struct Rst { Graphics& g; GraphicsState s; ~Rst() { g.Restore(s); } } rst{g, gs};
    REAL s = FS(16), k = s / 24, x0 = r.X + (r.Width - s) / 2, y0 = r.Y + (r.Height - s) / 2;
    auto P = [&](REAL x, REAL y) { return PointF(x0 + x * k, y0 + y * k); };
    Pen pn(c, FS(1.5f)); pn.SetStartCap(LineCapRound); pn.SetEndCap(LineCapRound); pn.SetLineJoin(LineJoinRound);
    PointF body[] = {P(15, 4.5f), P(11, 8.5f), P(7, 10), P(5.5f, 11.5f), P(12.5f, 18.5f), P(14, 17), P(15.5f, 13), P(19.5f, 9)};
    g.DrawLines(&pn, body, 8);
    g.DrawLine(&pn, P(9, 15), P(4.5f, 19.5f));
    g.DrawLine(&pn, P(14.5f, 4), P(20, 9.5f));
}
// закреп окна группы (13.12, как в личном чате): поверх всех окон и 85%, анимация та же
static bool g_gPin = false;
// окно группы перед глазами: на переднем плане или закреплено поверх и не свёрнуто (15.12)
static bool grpChatActive() { HWND w = g_gw; return w && IsWindowVisible(w) && !IsIconic(w) && (GetForegroundWindow() == w || g_gPin); }
static ULONGLONG g_gPinT0 = 0;
static BYTE g_gPinFrom = 255;
static const BYTE G_PIN_ALPHA = 217;
static const int G_PIN_MS = 260, G_PIN_FX_MS = 480;
static void gPinTick() {
    if (!g_gw) return;
    double t = min(1.0, (double)(GetTickCount64() - g_gPinT0) / G_PIN_MS), e = 1 - pow(1 - t, 3);
    BYTE to = g_gPin ? G_PIN_ALPHA : 255;
    waSetAlpha(g_gw, (BYTE)lround(g_gPinFrom + (to - g_gPinFrom) * e));
    InvalidateRect(g_gw, nullptr, FALSE);
    if (GetTickCount64() - g_gPinT0 >= (ULONGLONG)max(G_PIN_MS, G_PIN_FX_MS)) { KillTimer(g_gw, 7); waSetAlpha(g_gw, to); }
}
static void gPinSet(bool on) {
    g_gPin = on;
    if (!g_gw) return;
    SetWindowPos(g_gw, on ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    BYTE cur = 255;
    { BYTE a = 255; DWORD fl = 0; if ((GetWindowLongPtrW(g_gw, GWL_EXSTYLE) & WS_EX_LAYERED) && GetLayeredWindowAttributes(g_gw, nullptr, &a, &fl) && (fl & LWA_ALPHA)) cur = a; }
    g_gPinFrom = cur; g_gPinT0 = GetTickCount64();
    SetTimer(g_gw, 7, 15, nullptr);
    gPinTick();
}
// кнопка закрепа: включён - синяя плитка, булавка наклоняется с пружинкой, кольцо от кнопки
static void pinBtnDraw(Graphics& g, const RectF& pr, bool on, ULONGLONG t0, bool hot) {
    REAL pt = t0 ? min(1.0f, (REAL)(GetTickCount64() - t0) / 480) : 1.0f;
    if (on && pt < 1) {
        REAL rr = FS(16) + FS(14) * pt;
        Pen rp(Color((BYTE)(170 * (1 - pt)), 104, 162, 255), FS(2) * (1 - pt) + FS(0.5f));
        g.DrawEllipse(&rp, pr.X + pr.Width / 2 - rr, pr.Y + pr.Height / 2 - rr, rr * 2, rr * 2);
    }
    Color tc = goldBtn(g, pr, FS(9), on ? 1 : 6, hot ? 1.0f : 0.0f);
    REAL q = min(1.0f, pt / 0.75f), ease = 1 - (1 - q) * (1 - q) * (1 - q);
    REAL rot = on ? -45 * ease + 10 * sinf(q * 3.14159f) * (1 - q) : -45 * (1 - ease);
    REAL sc = on && pt < 1 ? 1 - 0.18f * sinf(min(1.0f, pt / 0.5f) * 3.14159f) : 1;
    dmPinIcon(g, pr, on ? Color(255, 255, 255, 255) : tc, rot, sc);
}
static void gToast(const std::wstring& t) { g_gToast = t; g_gToastAt = GetTickCount64(); if (g_gw) InvalidateRect(g_gw, nullptr, FALSE); }
static double gNowMs() {
    FILETIME ft; GetSystemTimeAsFileTime(&ft);
    return (double)((((ULONGLONG)ft.dwHighDateTime << 32) | ft.dwLowDateTime) / 10000ULL - 11644473600000ULL);
}
static FontFamily* gSymFam(bool emoji) {
    static FontFamily *fs = nullptr, *fe = nullptr;
    FontFamily*& f = emoji ? fe : fs;
    if (!f) { f = new FontFamily(emoji ? L"Segoe UI Emoji" : L"Segoe UI Symbol"); if (!f->IsAvailable()) { delete f; f = new FontFamily(L"Segoe UI Symbol"); } }
    return f;
}
static bool gIsSym(const std::wstring& t) { for (wchar_t c : t) if (c < 0x2000 && c != L' ') return false; return !t.empty(); }
static void gGlyph(Graphics& g, const std::wstring& t, const RectF& r, const Color& c, REAL px, int align = 1) {
    Font f(gSymFam(t.size() > 1 && IS_HIGH_SURROGATE(t[0])), px, FontStyleRegular, UnitPixel);
    drawTextIn(g, t.c_str(), &f, c, r, align);
}
static REAL gGlyphW(Graphics& g, const std::wstring& t, REAL px) {
    Font f(gSymFam(t.size() > 1 && IS_HIGH_SURROGATE(t[0])), px, FontStyleRegular, UnitPixel);
    RectF b; g.MeasureString(t.c_str(), -1, &f, PointF(0, 0), &b); return b.Width;
}
// ник + корона лидера (золотом, символом) + приписка
// цвет ника в чате группы (14.12): у каждого участника свой, случайный, но постоянный внутри группы (хеш id + группы)
static Color gNickColor(const std::wstring& id, const std::wstring& gid) {
    static const Color pal[] = {Color(255, 255, 120, 120), Color(255, 255, 169, 77), Color(255, 255, 212, 59), Color(255, 105, 219, 124), Color(255, 56, 217, 169),
                                Color(255, 102, 178, 255), Color(255, 164, 132, 255), Color(255, 240, 112, 160), Color(255, 99, 230, 190), Color(255, 222, 160, 255)};
    unsigned h = 2166136261u;
    for (wchar_t c : gid + L"|" + id) { h ^= (unsigned)c; h *= 16777619u; }
    return pal[h % 10];
}
static void gNick(Graphics& g, const std::wstring& nick, bool crown, const std::wstring& tail, Font* f, const Color& c, const RectF& r) {
    REAL nw = min(r.Width - (crown ? FS(22) : 0), textW(g, nick.c_str(), f));
    drawTextIn(g, nick.c_str(), f, c, RectF(r.X, r.Y, nw + FS(2), r.Height), 0);
    REAL x = r.X + nw + FS(5);
    if (crown) { gGlyph(g, L"\u265B", RectF(x, r.Y - FS(1), FS(18), r.Height), Color(255, 255, 196, 46), r.Height * 0.85f); x += FS(19); }
    if (!tail.empty()) drawTextIn(g, tail.c_str(), f, withA(c, 150), RectF(x, r.Y, max(FS(10), r.GetRight() - x), r.Height), 0);
}

// значок смайликов в поле ввода: тонкий контур, серый, при наведении светлеет
static void gSmileIcon(Graphics& g, const RectF& r, bool hot) {
    Color c = hot ? Color(255, 228, 235, 246) : Color(255, 141, 151, 168);
    REAL d = min(r.Width, r.Height) * 0.62f, cx = r.X + r.Width / 2, cy = r.Y + r.Height / 2, k = d / 18.0f;
    Pen p(c, 1.35f * k);
    p.SetStartCap(LineCapRound); p.SetEndCap(LineCapRound);
    g.DrawEllipse(&p, cx - d / 2, cy - d / 2, d, d);
    fillCircle(g, c, cx - 3.0f * k, cy - 1.8f * k, 1.05f * k);
    fillCircle(g, c, cx + 3.0f * k, cy - 1.8f * k, 1.05f * k);
    g.DrawArc(&p, cx - 4.2f * k, cy - 2.6f * k, 8.4f * k, 7.6f * k, 25.0f, 130.0f);
}
static void gHit(std::vector<GHit>& v, const RectF& r, int act, const std::wstring& arg = L"") { v.push_back({r, act, arg}); }
static int gHitAt(const std::vector<GHit>& v, REAL x, REAL y) {
    for (int i = (int)v.size() - 1; i >= 0; --i) if (v[i].r.Contains(x, y)) return i;
    return -1;
}
enum { DA_CLOSE_ = 1001, DA_MIN_ = 1002 };  // свернуть/закрыть окна чата (их номера - в dm.inc)
static void gBtn(Graphics& g, const Pal& P, std::vector<GHit>& hits, const GHit& hh, const RectF& r, const wchar_t* label, int act, int kind, Font* f,
                 const std::wstring& arg = L"", bool off = false) {
    bool isHot = hh.act == act && hh.arg == arg;
    if (!off) gHit(hits, r, act, arg);
    // золотой стиль: 0 - второстепенная, 1/3 - основная, 2 - опасная, 4 - нажата; «✕» и «—» в шапке - серые значки
    bool icon = (act == GA_CLOSE || act == GA_MIN || act == GS_CANCEL || act == GA_INVCLOSE || act == DA_CLOSE_ || act == DA_MIN_) && gIsSym(label);
    int gk = icon ? 6 : kind == 3 ? 1 : kind;
    Color tc = goldBtn(g, r, FS(9), gk, isHot && !off ? 1.0f : 0.0f, off);
    if (gIsSym(label)) gGlyph(g, label, r, tc, FS(14));
    else drawTextIn(g, label, f, tc, r, 1);
}
static void gSeg(Graphics& g, const Pal& P, std::vector<GHit>& hits, const GHit& hh, REAL x, REAL y, REAL w, const wchar_t* a, const wchar_t* b, int sel, int actA, int actB, Font* f) {
    RectF r(x, y, w, FS(34));
    fillRound(g, P.chip, r, FS(9));
    for (int i = 0; i < 2; ++i) {
        RectF s(x + FS(3) + i * (w - FS(6)) / 2, y + FS(3), (w - FS(6)) / 2, FS(28));
        int act = i ? actB : actA;
        bool isHot = hh.act == act;
        gHit(hits, s, act);
        if (sel == i) { Color tc = goldBtn(g, s, FS(7), 4, isHot ? 1.0f : 0.0f); drawTextIn(g, i ? b : a, f, tc, s, 1); }
        else drawTextIn(g, i ? b : a, f, isHot ? Color(255, 233, 199, 112) : P.muted, s, 1);
    }
}
static std::wstring gTime(double ms) {
    FILETIME ft; ULONGLONG v = (ULONGLONG)((ms + 11644473600000.0) * 10000.0);
    ft.dwLowDateTime = (DWORD)v; ft.dwHighDateTime = (DWORD)(v >> 32);
    FILETIME lf; SYSTEMTIME st;
    FileTimeToLocalFileTime(&ft, &lf); FileTimeToSystemTime(&lf, &st);
    wchar_t b[16]; swprintf(b, 16, L"%02d:%02d", st.wHour, st.wMinute);
    return b;
}
static void gRepaintAll() {
    if (g_gw) InvalidateRect(g_gw, nullptr, FALSE);
    if (g_giw) InvalidateRect(g_giw, nullptr, FALSE);
    if (g_frWnd) InvalidateRect(g_frWnd, nullptr, FALSE);
}

// ---- запросы. Ответ с ошибкой или с просьбой подтвердить выход - в главный поток (WM_GRP_RESULT)
struct GRes { int kind = 0; std::wstring msg, gid, cur, to, code; std::string body; bool dm = false; };  // dm - запрос из чата с другом (/a/dm)
static void dmJoinCall(const std::string& body);
static void dmOpen(const std::wstring& id, const std::wstring& nick);
static bool dmToastIf(const std::wstring& t);
static void dmRestoreText(const std::wstring& peer, const std::wstring& t);  // kind: 1 ошибка, 2 нужно подтвердить выход, 3 успех с текстом
static ULONGLONG g_gShownAt = 0;  // когда открыто окно группы (защита от клика «Принять», дошедшего до «Готов»)
static bool g_gOpenOnJoin = false;   // после «Создать»/«Принять» - открыть окно группы, когда сервер подтвердит
static bool g_grpAutoShown = false;  // окно группы уже автооткрывалось в этой сессии (перезапуск в группе - открыть один раз)
static void gNotifSync() {  // число на кнопке друзей у таймера: заявки + непрочитанное в группе
    LONG n; accLock(); n = (LONG)g_frIn.size(); accUnlock();
    InterlockedExchange(&g_notifN, n + g_grpUnread + g_dmTotal);
    if (g_hwnd) InvalidateRect(g_hwnd, nullptr, FALSE);
}
static void grpCall(const std::string& body, const std::wstring& okMsg = L"");
static void grpCall(const std::string& body, const std::wstring& okMsg) {
    g_grpFastUntil = GetTickCount64() + 5000;  // свое действие - ответ и изменения видны сразу (12.12: было 15 с)
    g_grpForceFull = true;
    accPush([body, okMsg]() {
        std::string r;
        int code = apiCall(L"POST", L"/a/grp", body, &r);
        JV j;
        bool parsed = jParseUtf8(r, j);
        GRes* res = nullptr;
        if (body.find("\"a\":\"cd\"") != std::string::npos && body.find("\"sec\"") == std::string::npos) {
            // старт/стоп отсчёта (13.12): момент старта берём из ответа сразу, не ждём сигнала - при сбоях связи сигнал
            // приходил через минуту, и отсчёт к этому времени уже был на 0
            double at = parsed ? jnum(j[L"at"]) : 0;
            logLine(L"группа: отсчёт %ls - ответ %d%ls", body.find("cancel") != std::string::npos ? L"стоп" : L"старт", code, code == 0 ? L" (нет связи)" : L"");
            if (code == 200 && at > 0) { accLock(); g_grp.cdAt = at; accUnlock(); }
        }
        if (code == 0) { res = new GRes; res->kind = 1; res->msg = T(L"Нет связи с сервером"); }
        else if (parsed && !j[L"err"].str().empty()) { res = new GRes; res->kind = 1; res->msg = srvT(j[L"err"].str()); }
        else if (parsed && j[L"need"].str() == L"leave") {
            res = new GRes; res->kind = 2; res->cur = j[L"cur"].str(); res->to = j[L"to"].str(); res->body = body;
        } else if (code == 200 && parsed && j[L"raid"].num() == 1) { res = new GRes; res->kind = 3; res->msg = T(L"Друг в рейде: приглашение придёт ему в чат"); }
        else if (code == 200 && !okMsg.empty()) { res = new GRes; res->kind = 3; res->msg = okMsg; }
        if (res && g_hwnd) PostMessageW(g_hwnd, WM_GRP_RESULT, 0, (LPARAM)res);
        else delete res;
        hbKick();  // сразу забрать новое состояние группы (поток сигнала)
        accNotify();
    });
}
// закрытие программы, когда человек в группе: предупредить, что он покинет группу (лидер - группа расформируется)
static DWORD WINAPI grpLeaveThread(LPVOID) {
    std::string r;
    apiCall(L"POST", L"/a/grp", "{\"a\":\"leave\"}", &r);
    return 0;
}
static bool grpQuitAsk() {
    if (!g_grpIn) return true;
    std::wstring name; bool lead;
    accLock(); name = g_grp.name; lead = g_grp.lead == g_grp.me && !g_grp.me.empty(); accUnlock();
    wchar_t t[400];
    if (lead) swprintf(t, 400, T(L"Вы лидер группы «%ls».\nЕсли закрыть программу, вы покинете группу, а лидером станет другой участник."), name.c_str());
    else swprintf(t, 400, T(L"Вы в группе «%ls».\nЕсли закрыть программу, вы покинете группу."), name.c_str());
    if (!appConfirm(g_gw && IsWindowVisible(g_gw) ? g_gw : nullptr, T(L"Закрыть Lockstep?"), t,
                    T(L"Покинуть и закрыть"), true, T(L"Отмена"), 20)) return false;
    HANDLE th = CreateThread(nullptr, 0, grpLeaveThread, nullptr, 0, nullptr);  // выйти из группы до закрытия, не дольше 3 с
    if (th) { WaitForSingleObject(th, 3000); CloseHandle(th); }
    InterlockedExchange(&g_grpIn, 0);
    return true;
}
static void grpOnResult(LPARAM lp) {
    GRes* r = (GRes*)lp;
    if (!r) return;
    if (r->kind == 1 || r->kind == 2) g_gOpenOnJoin = false;
    if (r->kind == 2) {  // уже в другой группе - подтвердить выход
        wchar_t t[400];
        swprintf(t, 400, T(L"Вас приглашают в группу «%ls».\nВы действительно хотите покинуть группу «%ls»?"), r->to.c_str(), r->cur.c_str());
        if (appConfirm(g_giw ? g_giw : g_gw, T(L"Переход в другую группу"), t, T(L"Да, покинуть группу"), true, T(L"Отмена"), 20)) {
            std::string b = r->body;
            if (!b.empty() && b.back() == '}') b.insert(b.size() - 1, ",\"leave\":1");
            g_gOpenOnJoin = true;
            if (r->dm) dmJoinCall(b); else grpCall(b);
        }
    } else if (r->kind == 1 || r->kind == 3) {
        if (r->dm && r->kind == 1 && !r->code.empty()) dmRestoreText(r->gid, r->code);
        if (!r->dm && r->kind == 1 && !r->code.empty() && g_gEd && GetWindowTextLengthW(g_gEd) == 0) {  // сообщение группы не ушло - текст обратно в поле
            SetWindowTextW(g_gEd, r->code.c_str());
            SendMessageW(g_gEd, EM_SETSEL, (WPARAM)r->code.size(), (LPARAM)r->code.size());
        }
        if (r->dm && dmToastIf(r->msg)) {}
        else if (g_gw) gToast(r->msg);
        else accSetMsg(r->msg.c_str(), r->kind == 1);
        if (g_frWnd) InvalidateRect(g_frWnd, nullptr, FALSE);
    }
    delete r;
}
static std::string gJs(const std::wstring& s) { return jEsc(s); }

// ---- окно создания / настроек
static void gsSubmit() {
    wchar_t nb[64] = {}, mb[16] = {};
    GetWindowTextW(g_gsName, nb, 64);
    GetWindowTextW(g_gsMax, mb, 16);
    std::wstring name = nb;
    while (!name.empty() && name.back() == L' ') name.pop_back();
    while (!name.empty() && name[0] == L' ') name.erase(0, 1);
    int max = _wtoi(mb);
    if (name.empty()) { g_gsErr = T(L"Введите название группы"); InvalidateRect(g_gsw, nullptr, FALSE); return; }
    if (name.size() > 16) { g_gsErr = T(L"Название - не больше 16 символов"); InvalidateRect(g_gsw, nullptr, FALSE); return; }
    if (max == 1) { g_gsErr = T(L"Лимит - минимум 2 человека"); InvalidateRect(g_gsw, nullptr, FALSE); return; }
    std::string body = std::string("{\"a\":\"") + (g_gsCreate ? "create" : "set") + "\",\"name\":\"" + gJs(name) + "\",\"inv\":" + std::to_string(g_gsInv) +
                       ",\"chat\":" + std::to_string(g_gsChat) + ",\"ready\":" + std::to_string(g_gsRd) + ",\"max\":" + std::to_string(max < 0 ? 0 : max) +
                       (g_gsCreate ? ",\"cd\":" + std::to_string(cfg.cdSec < 1 ? 1 : cfg.cdSec > 600 ? 600 : cfg.cdSec) : "") + "}";
    bool create = g_gsCreate;
    if (create) g_gOpenOnJoin = true;
    grpCall(body, create ? L"" : T(L"Настройки сохранены"));
    DestroyWindow(g_gsw);
}
static void gsPaint(HWND w, Graphics& g) {
    const Pal& P = pal();
    g_gsHits.clear();
    RECT rc; GetClientRect(w, &rc);
    drawAppBg(g, rc.right, rc.bottom, P);
    g_profDpi = g_frDpi;
    dlgChrome(g, P, GS_W, GS_H, false, false);
    Font fh(g_ffSemi, FS(19), g_semiStyle, UnitPixel), fl(g_ffSemi, FS(12.5f), g_semiStyle, UnitPixel), fs(g_ffUI, FS(12), FontStyleRegular, UnitPixel),
        fb(g_ffSemi, FS(13), g_semiStyle, UnitPixel);
    REAL x = FS(26), W = FS(GS_W) - FS(52), y = FS(22);
    drawTextIn(g, g_gsCreate ? T(L"Новая группа") : T(L"Настройки группы"), &fh, P.text, RectF(x, y, W, FS(28)), 0);
    gBtn(g, P, g_gsHits, g_gsHotH, RectF(FS(GS_W) - FS(52), FS(18), FS(32), FS(32)), L"✕", GS_CANCEL, 0, &fb);
    y += FS(46);
    drawTextIn(g, T(L"Название (до 16 символов)"), &fl, P.muted, RectF(x, y, W, FS(18)), 0);
    y += FS(22);
    fillRound(g, P.chip, RectF(x, y, W, FS(38)), FS(9));
    MoveWindow(g_gsName, (int)(x + FS(12)), (int)(y + FS(10)), (int)(W - FS(24)), (int)FS(20), TRUE);
    y += FS(52);
    drawTextIn(g, T(L"Кто приглашает"), &fl, P.muted, RectF(x, y, W, FS(18)), 0); y += FS(22);
    gSeg(g, P, g_gsHits, g_gsHotH, x, y, W, T(L"Только лидер"), T(L"Все участники"), g_gsInv, GS_INV0, GS_INV1, &fs); y += FS(48);
    drawTextIn(g, T(L"Чат"), &fl, P.muted, RectF(x, y, W, FS(18)), 0); y += FS(22);
    gSeg(g, P, g_gsHits, g_gsHotH, x, y, W, T(L"Пишет только лидер"), T(L"Пишут все"), g_gsChat, GS_CHAT0, GS_CHAT1, &fs); y += FS(48);
    drawTextIn(g, T(L"Готовность"), &fl, P.muted, RectF(x, y, W, FS(18)), 0); y += FS(22);
    gSeg(g, P, g_gsHits, g_gsHotH, x, y, W, T(L"Свободная"), T(L"По таймеру"), g_gsRd, GS_RD0, GS_RD1, &fs); y += FS(48);
    drawTextIn(g, T(L"Лимит участников (пусто - без ограничений)"), &fl, P.muted, RectF(x, y, W, FS(18)), 0); y += FS(22);
    fillRound(g, P.chip, RectF(x, y, FS(110), FS(38)), FS(9));
    MoveWindow(g_gsMax, (int)(x + FS(12)), (int)(y + FS(10)), (int)FS(86), (int)FS(20), TRUE);
    if (!g_gsErr.empty()) {
        Font fe(g_ffUI, FS(12.5f), FontStyleRegular, UnitPixel);
        drawTextIn(g, g_gsErr.c_str(), &fe, P.bad, RectF(x + FS(124), y + FS(2), W - FS(124), FS(34)), 0);
    }
    REAL by = FS(GS_H) - FS(26) - FS(40);
    gBtn(g, P, g_gsHits, g_gsHotH, RectF(FS(GS_W) - FS(26) - FS(150), by, FS(150), FS(40)), g_gsCreate ? T(L"Создать") : T(L"Сохранить"), GS_OK, 1, &fb);
    gBtn(g, P, g_gsHits, g_gsHotH, RectF(FS(GS_W) - FS(26) - FS(150) - FS(12) - FS(120), by, FS(120), FS(40)), T(L"Отмена"), GS_CANCEL, 0, &fb);
}
static LRESULT CALLBACK gsEditProc(HWND e, UINT m, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR) {
    if (m == WM_KEYDOWN && wp == VK_RETURN) { gsSubmit(); return 0; }
    if (m == WM_KEYDOWN && wp == VK_ESCAPE) { waClose(g_gsw); return 0; }
    if (m == WM_CHAR && (wp == L'\r' || wp == 27)) return 0;
    return DefSubclassProc(e, m, wp, lp);
}
static LRESULT CALLBACK gsProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    const Pal& P = pal();
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC hdc = BeginPaint(w, &ps); RECT rc; GetClientRect(w, &rc);
        HDC mdc = CreateCompatibleDC(hdc); HBITMAP bmp = CreateCompatibleBitmap(hdc, rc.right, rc.bottom); HGDIOBJ old = SelectObject(mdc, bmp);
        { Graphics g(mdc); g.SetSmoothingMode(SmoothingModeAntiAlias); g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit); gsPaint(w, g); }
        BitBlt(hdc, 0, 0, rc.right, rc.bottom, mdc, 0, 0, SRCCOPY); SelectObject(mdc, old); DeleteObject(bmp); DeleteDC(mdc); EndPaint(w, &ps);
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_CTLCOLOREDIT: {
        HDC dc = (HDC)wp;
        SetTextColor(dc, RGB(P.text.GetR(), P.text.GetG(), P.text.GetB()));
        SetBkColor(dc, RGB(P.chip.GetR(), P.chip.GetG(), P.chip.GetB()));
        return (LRESULT)g_gBrush;
    }
    case WM_COMMAND: if (HIWORD(wp) == EN_CHANGE && !g_gsErr.empty()) { g_gsErr.clear(); InvalidateRect(w, nullptr, FALSE); } return 0;
    case WM_MOUSEMOVE: {
        int h = gHitAt(g_gsHits, (short)LOWORD(lp), (short)HIWORD(lp));
        { GHit nh = h >= 0 ? g_gsHits[h] : GHit{RectF(), -1, L""}; if (nh.act != g_gsHotH.act || nh.arg != g_gsHotH.arg) { g_gsHot = h; g_gsHotH = nh; InvalidateRect(w, nullptr, FALSE); } }
        TRACKMOUSEEVENT t = {sizeof(t), TME_LEAVE, w, 0}; TrackMouseEvent(&t);
        return 0;
    }
    case WM_MOUSELEAVE: g_gsHot = -1; g_gsHotH.act = -1; InvalidateRect(w, nullptr, FALSE); return 0;
    case WM_LBUTTONDOWN: {
        int h = gHitAt(g_gsHits, (short)LOWORD(lp), (short)HIWORD(lp));
        if (h < 0) { ReleaseCapture(); SendMessageW(w, WM_NCLBUTTONDOWN, HTCAPTION, 0); return 0; }
        int a = g_gsHits[h].act;
        if (a == GS_OK) { gsSubmit(); return 0; }
        if (a == GS_CANCEL) { waClose(w); return 0; }
        if (a == GS_INV0 || a == GS_INV1) g_gsInv = a == GS_INV1;
        if (a == GS_CHAT0 || a == GS_CHAT1) g_gsChat = a == GS_CHAT1;
        if (a == GS_RD0 || a == GS_RD1) g_gsRd = a == GS_RD1;
        InvalidateRect(w, nullptr, FALSE);
        return 0;
    }
    case WM_DESTROY: g_gsw = g_gsName = g_gsMax = nullptr; return 0;
    }
    return DefWindowProcW(w, msg, wp, lp);
}
static void gEnsureGdi() {
    const Pal& P = pal();
    HDC sdc = GetDC(nullptr); g_frDpi = GetDeviceCaps(sdc, LOGPIXELSY); ReleaseDC(nullptr, sdc);
    g_profDpi = g_frDpi;
    if (g_gBrush) DeleteObject(g_gBrush);
    g_gBrush = CreateSolidBrush(RGB(P.chip.GetR(), P.chip.GetG(), P.chip.GetB()));
    if (!g_gFont) g_gFont = CreateFontW(-(int)FS(15), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, g_gdiFace);
}
static HWND gMakeWnd(const wchar_t* cls, WNDPROC proc, const wchar_t* title, int w96, int h96, HWND near_) {
    static std::vector<std::wstring> reg;
    if (std::find(reg.begin(), reg.end(), cls) == reg.end()) {
        WNDCLASSEXW wc = {}; wc.cbSize = sizeof(wc); wc.lpfnWndProc = proc; wc.hInstance = g_inst; wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hIcon = g_iconBig; wc.hIconSm = g_iconSmall; wc.style = CS_DROPSHADOW | CS_DBLCLKS; wc.lpszClassName = cls;
        RegisterClassExW(&wc); reg.push_back(cls);
    }
    RECT wa; SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    int ww = (int)FS(w96), wh = (int)FS(h96);
    int x = wa.left + (wa.right - wa.left - ww) / 2, y = wa.top + (wa.bottom - wa.top - wh) / 2;
    if (near_) { RECT r; GetWindowRect(near_, &r); x = (r.left + r.right - ww) / 2; y = (r.top + r.bottom - wh) / 2; }
    HWND h = CreateWindowExW(WS_EX_APPWINDOW, cls, title, WS_POPUP | WS_MINIMIZEBOX | WS_CLIPCHILDREN, x, y, ww, wh, nullptr, nullptr, g_inst, nullptr);
    if (h) dlgFrame(h, pal());
    return h;
}
static HWND gMakeEdit(HWND parent, int limit, SUBCLASSPROC sub, bool number = false) {
    HWND e = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL | WS_TABSTOP | (number ? ES_NUMBER : 0), 0, 0, 10, 10, parent, nullptr, g_inst, nullptr);
    edMenu(e);
    SendMessageW(e, WM_SETFONT, (WPARAM)g_gFont, TRUE);
    SendMessageW(e, EM_LIMITTEXT, limit, 0);
    SetWindowSubclass(e, sub, 2, 0);
    return e;
}
static void grpShowSettings(bool create) {
    if (g_gsw) { SetForegroundWindow(g_gsw); return; }
    gEnsureGdi();
    g_gsCreate = create;
    g_gsErr.clear();
    std::wstring name; int max = 0;
    accLock();
    if (!create && g_grp.in) { name = g_grp.name; g_gsInv = g_grp.inv; g_gsChat = g_grp.chat; g_gsRd = g_grp.ready; max = g_grp.max; }
    else { g_gsInv = 0; g_gsChat = 1; g_gsRd = 0; }
    accUnlock();
    g_gsw = gMakeWnd(L"LockstepGroupSet_horr1zzon", gsProc, create ? T(L"Lockstep - новая группа") : T(L"Lockstep - настройки группы"), GS_W, GS_H, create ? g_frWnd : g_gw);
    if (!g_gsw) return;
    g_gsName = gMakeEdit(g_gsw, 16, gsEditProc);
    g_gsMax = gMakeEdit(g_gsw, 4, gsEditProc, true);
    SetWindowTextW(g_gsName, name.c_str());
    if (max) SetWindowTextW(g_gsMax, std::to_wstring(max).c_str());
    waIn(g_gsw);
    ShowWindow(g_gsw, SW_SHOWNORMAL);
    SetForegroundWindow(g_gsw);
    SetFocus(g_gsName);
    SendMessageW(g_gsName, EM_SETSEL, 0, -1);
}

// ---- окно приглашения: [Принять] [Отклонить], превью чата, сколько осталось
static void giPaint(HWND w, Graphics& g) {
    const Pal& P = pal();
    g_giHits.clear();
    RECT rc; GetClientRect(w, &rc);
    drawAppBg(g, rc.right, rc.bottom, P);
    g_profDpi = g_frDpi;
    dlgChrome(g, P, GI_W, GI_H, false, false);
    Font fh(g_ffSemi, FS(13), g_semiStyle, UnitPixel), fn(g_ffSemi, FS(21), g_semiStyle, UnitPixel), fs(g_ffUI, FS(12.5f), FontStyleRegular, UnitPixel),
        fb(g_ffSemi, FS(13), g_semiStyle, UnitPixel), fm(g_ffUI, FS(12), FontStyleRegular, UnitPixel);
    REAL x = FS(24), W = FS(GI_W) - FS(48), y = FS(20);
    drawTextIn(g, T(L"ПРИГЛАШЕНИЕ В ГРУППУ"), &fh, P.accent, RectF(x, y, W, FS(18)), 0); y += FS(24);
    drawTextIn(g, g_giCur.name.c_str(), &fn, P.text, RectF(x, y, W, FS(30)), 0); y += FS(34);
    wchar_t sub[200];
    swprintf(sub, 200, T(L"Приглашает %ls · участников: %d"), g_giCur.from.c_str(), g_giCur.n);
    drawTextIn(g, sub, &fs, P.muted, RectF(x, y, W, FS(20)), 0); y += FS(30);
    RectF box(x, y, W, FS(150));
    fillRound(g, P.chip, box, FS(10));
    REAL my = box.Y + FS(10);
    if (g_giCur.pv.empty()) drawTextIn(g, T(L"В чате группы пока тихо"), &fm, P.muted, RectF(box.X + FS(12), my, box.Width - FS(24), FS(20)), 0);
    for (auto& m : g_giCur.pv) {
        std::wstring line = m.sys ? m.txt : m.nick + L": " + m.txt;
        RectF lr(box.X + FS(12), my, box.Width - FS(24), FS(26));
        dwDraw(g, line, lr, FS(12.5f), m.sys ? P.muted : P.text, false, 0, false, &box, 1);
        my += FS(26);
        if (my > box.GetBottom() - FS(20)) break;
    }
    y += FS(162);
    double left = g_giCur.exp - (double)GetTickCount64();
    REAL fr = (REAL)max(0.0, min(1.0, left / 300000.0));  // приглашение живёт 5 минут
    fillRound(g, P.track, RectF(x, y, W, FS(4)), FS(2));
    if (fr > 0) fillRound(g, fr > 0.25f ? P.accent : P.warn, RectF(x, y, W * fr, FS(4)), FS(2));
    wchar_t ls[64]; swprintf(ls, 64, T(L"осталось %d с"), (int)max(0.0, left / 1000.0 + 0.99));
    drawTextIn(g, ls, &fm, P.muted, RectF(x, y + FS(8), W, FS(18)), 2);
    REAL by = FS(GI_H) - FS(22) - FS(42), bw = (W - FS(12)) / 2;
    gBtn(g, P, g_giHits, g_giHotH, RectF(x, by, bw, FS(42)), T(L"Отклонить"), GI_DECLINE, 0, &fb);
    gBtn(g, P, g_giHits, g_giHotH, RectF(x + bw + FS(12), by, bw, FS(42)), T(L"Принять"), GI_ACCEPT, 3, &fb);
}
static void giAnswer(bool ok) {
    std::string body = "{\"a\":\"answer\",\"gid\":\"" + u8(g_giCur.gid) + "\",\"ok\":" + (ok ? "1" : "0") + "}";
    if (ok) g_gOpenOnJoin = true;
    grpCall(body);
    HWND w = g_giw;
    g_giw = nullptr;
    if (w) DestroyWindow(w);
}
static LRESULT CALLBACK giProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC hdc = BeginPaint(w, &ps); RECT rc; GetClientRect(w, &rc);
        HDC mdc = CreateCompatibleDC(hdc); HBITMAP bmp = CreateCompatibleBitmap(hdc, rc.right, rc.bottom); HGDIOBJ old = SelectObject(mdc, bmp);
        g_dwDC = mdc; g_dwRc = rc;
        { Graphics g(mdc); g.SetSmoothingMode(SmoothingModeAntiAlias); g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit); giPaint(w, g); }
        g_dwDC = nullptr;
        BitBlt(hdc, 0, 0, rc.right, rc.bottom, mdc, 0, 0, SRCCOPY); SelectObject(mdc, old); DeleteObject(bmp); DeleteDC(mdc); EndPaint(w, &ps);
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_TIMER:
        if (g_giCur.exp - (double)GetTickCount64() <= 0) { DestroyWindow(w); return 0; }  // истекло
        InvalidateRect(w, nullptr, FALSE);
        return 0;
    case WM_MOUSEMOVE: {
        int h = gHitAt(g_giHits, (short)LOWORD(lp), (short)HIWORD(lp));
        { GHit nh = h >= 0 ? g_giHits[h] : GHit{RectF(), -1, L""}; if (nh.act != g_giHotH.act || nh.arg != g_giHotH.arg) { g_giHot = h; g_giHotH = nh; InvalidateRect(w, nullptr, FALSE); } }
        TRACKMOUSEEVENT t = {sizeof(t), TME_LEAVE, w, 0}; TrackMouseEvent(&t);
        return 0;
    }
    case WM_MOUSELEAVE: g_giHot = -1; g_giHotH.act = -1; InvalidateRect(w, nullptr, FALSE); return 0;
    case WM_LBUTTONDOWN: {
        int h = gHitAt(g_giHits, (short)LOWORD(lp), (short)HIWORD(lp));
        if (h < 0) { ReleaseCapture(); SendMessageW(w, WM_NCLBUTTONDOWN, HTCAPTION, 0); return 0; }
        if (g_giHits[h].act == GI_ACCEPT) giAnswer(true);
        else if (g_giHits[h].act == GI_DECLINE) giAnswer(false);
        return 0;
    }
    case WM_KEYDOWN: if (wp == VK_ESCAPE) giAnswer(false); return 0;
    case WM_DESTROY: if (g_giw == w) g_giw = nullptr; return 0;
    }
    return DefWindowProcW(w, msg, wp, lp);
}
static void grpShowInvite(const GInv& v) {
    if (g_giw) return;
    gEnsureGdi();
    g_giCur = v;
    g_giw = gMakeWnd(L"LockstepGroupInv_horr1zzon", giProc, T(L"Lockstep - приглашение в группу"), GI_W, GI_H, nullptr);
    if (!g_giw) return;
    SetTimer(g_giw, 1, 250, nullptr);
    waIn(g_giw);
    ShowWindow(g_giw, SW_SHOWNORMAL);
    SetForegroundWindow(g_giw);  // открывается только по нажатию на карточку
}

// ---- окно группы
static bool gIsLead() { return g_grp.in && g_grp.lead == g_grp.me; }
static void gSendChat() {
    if (!g_gEd) return;
    wchar_t b[320] = {};
    GetWindowTextW(g_gEd, b, 320);
    std::wstring t = b;
    while (!t.empty() && (t.back() == L' ' || t.back() == L'\n')) t.pop_back();
    if (t.empty()) return;
    std::string body = "{\"a\":\"msg\",\"txt\":\"" + gJs(t) + "\"" + (g_gReply ? ",\"reply\":" + std::to_string(g_gReply) : std::string()) + "}";
    // сообщение видно сразу (14.12), как в личном чате: до ответа сервера оно со своим отрицательным номером,
    // настоящее приходит сигналом и заменяет его (grpParse); не ушло - убирается, текст возвращается в поле
    long long tmp;
    accLock();
    GMsg m; m.id = tmp = --g_grpTmp; m.at = gNowMs(); m.from = g_grp.me; m.nick = g_accNick; m.txt = t; m.reply = g_gReply;
    g_grpMsgs.push_back(m);
    accUnlock();
    g_grpFastUntil = GetTickCount64() + 5000;
    g_grpForceFull = true;
    accPush([body, t, tmp]() {
        std::string r;
        int code = apiCall(L"POST", L"/a/grp", body, &r);
        JV j;
        bool parsed = jParseUtf8(r, j);
        std::wstring err = code == 0 ? T(L"Нет связи с сервером") : parsed && !j[L"err"].str().empty() ? srvT(j[L"err"].str()) : code != 200 ? T(L"Не удалось отправить сообщение") : L"";
        if (!err.empty()) {
            accLock();
            for (size_t i = 0; i < g_grpMsgs.size(); ++i) if (g_grpMsgs[i].id == tmp) { g_grpMsgs.erase(g_grpMsgs.begin() + i); break; }
            accUnlock();
            GRes* res = new GRes; res->kind = 1; res->msg = err; res->code = t;
            if (g_hwnd) PostMessageW(g_hwnd, WM_GRP_RESULT, 0, (LPARAM)res); else delete res;
        }
        hbKick();
        accNotify();
        if (g_hwnd) PostMessageW(g_hwnd, WM_GRP_UPDATE, 0, 0);
    });
    SetWindowTextW(g_gEd, L"");
    g_gReply = 0;
    g_gScroll = 0; g_gSS.sync(0);
    InvalidateRect(g_gw, nullptr, FALSE);
}
static void gInviteMenu() {
    std::vector<FrRow> fr;
    std::vector<std::wstring> inGroup;
    accLock();
    fr = g_fr;
    for (auto& m : g_grp.mem) inGroup.push_back(m.id);
    accUnlock();
    std::vector<PopItem> items;
    std::vector<std::wstring> ids;
    for (auto& f : fr) {
        PopItem it;
        bool already = std::find(inGroup.begin(), inGroup.end(), f.id) != inGroup.end();
        it.text = f.nick + (already ? std::wstring(L"  ·  ") + T(L"уже в группе") : !f.st ? std::wstring(L"  ·  ") + T(L"не в сети") : L"");
        it.icon = 0xE8FA;
        it.disabled = already || !f.st;
        items.push_back(it); ids.push_back(f.id);
    }
    if (items.empty()) { PopItem it; it.text = T(L"Нет друзей для приглашения"); it.disabled = true; items.push_back(it); ids.push_back(L""); }
    int c = appMenu(g_gw, items);
    if (c >= 0 && c < (int)ids.size() && !ids[c].empty()) grpCall("{\"a\":\"invite\",\"to\":\"" + u8(ids[c]) + "\"}", T(L"Приглашение отправлено"));
}
static void gMemberMenu(const std::wstring& id) {
    GMem m; bool found = false, lead;
    accLock();
    for (auto& x : g_grp.mem) if (x.id == id) { m = x; found = true; }
    lead = gIsLead();
    accUnlock();
    if (!found) return;
    std::vector<PopItem> items(1);
    items[0].text = T(L"Открыть профиль"); items[0].icon = 0xE77B;
    if (lead && !m.me) {
        PopItem a; a.text = T(L"Передать лидерство группы"); a.icon = 0xE734; items.push_back(a);
        PopItem s; s.sep = true; items.push_back(s);
        PopItem k; k.text = T(L"Исключить из группы"); k.icon = 0xE8F8; k.danger = true; items.push_back(k);
    }
    int c = appMenu(g_gw, items);
    if (c == 0) { showFriends(); frOpenProfile(id); }
    else if (c == 1) {
        wchar_t t[200]; swprintf(t, 200, T(L"Передать лидерство группы игроку %ls?"), m.nick.c_str());
        if (appConfirm(g_gw, T(L"Передача лидерства"), t, T(L"Передать"), false)) grpCall("{\"a\":\"lead\",\"to\":\"" + u8(id) + "\"}");
    } else if (c == 3) {
        wchar_t t[200]; swprintf(t, 200, T(L"Исключить %ls из группы?"), m.nick.c_str());
        if (appConfirm(g_gw, T(L"Исключение из группы"), t, T(L"Исключить"), true)) grpCall("{\"a\":\"kick\",\"to\":\"" + u8(id) + "\"}");
    }
}
static bool gConfirmLeave() {
    bool lead = gIsLead();
    return appConfirm(g_gw, T(L"Покинуть группу"), lead ? T(L"Вы лидер: лидером станет другой участник группы.\nВы действительно хотите покинуть группу?")
                                                        : T(L"Вы действительно хотите покинуть группу?"),
                      T(L"Покинуть группу"), true, T(L"Отмена"), 0);
}

// ---- панель «Пригласить друзей»: колонка участников переворачивается и становится списком друзей
static bool g_gInvOpen = false;
static ULONGLONG g_gInvT = 0;          // когда начался переворот
static REAL g_gInvScroll = 0, g_gInvTotal = 0, g_gInvViewH = 0;
static RectF g_gInvRect;
static HWND g_gInvEd = nullptr;          // поиск по нику
static std::map<std::wstring, ULONGLONG> g_gInvSent, g_gInvUnsent;  // свои действия до ответа сервера
static const ULONGLONG G_FLIP_MS = 560;
static std::map<std::wstring, ULONGLONG> g_gInvPop;  // когда нажали «+» (анимация: кнопка пружинит, круг расходится, галочка прорисовывается)
static ULONGLONG g_gPopUntil = 0;
static const ULONGLONG G_POP_MS = 520;
static double gInvPhase() {  // 0 - участники, 1 - список друзей; плавный переворот
    double t = g_gInvT ? (double)(GetTickCount64() - g_gInvT) / G_FLIP_MS : 1.0;
    if (t < 1.0 && g_gw) SetTimer(g_gw, 3, 15, nullptr);  // пока крутится - перерисовывается только окно группы, своим таймером (раньше - все окна программы, отсюда рывки)
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    double e = t < 0.5 ? 4 * t * t * t : 1 - pow(-2 * t + 2, 3) / 2;
    return g_gInvOpen ? e : 1 - e;
}
static void gInvToggle(bool open) {
    if (open == g_gInvOpen) return;
    double ph = gInvPhase();
    g_gInvOpen = open;
    // повернуть с того места, где остановились
    double back = open ? ph : 1 - ph;
    g_gInvT = GetTickCount64() - (ULONGLONG)(back * G_FLIP_MS * 0.5);
    if (open) { g_gInvScroll = 0; if (g_gInvEd) SetWindowTextW(g_gInvEd, L""); g_grpForceFull = true; hbKick(); }
    if (g_gInvEd) ShowWindow(g_gInvEd, SW_HIDE);
    if (!open && g_gEd) SetFocus(g_gEd);
    if (g_gw) InvalidateRect(g_gw, nullptr, FALSE);
}
static int gInvState(const GState& G, const FrRow& f, bool* sent) {  // 0 - можно, 1 - уже в группе, 2 - не в сети
    ULONGLONG now = GetTickCount64();
    bool in = false;
    for (auto& m : G.mem) if (m.id == f.id) in = true;
    auto loc = [&](std::map<std::wstring, ULONGLONG>& mp) { auto it = mp.find(f.id); return it != mp.end() && now - it->second < 6000; };
    *sent = !in && (loc(g_gInvSent) || (std::find(G.pinv.begin(), G.pinv.end(), f.id) != G.pinv.end() && !loc(g_gInvUnsent)));
    return in ? 1 : !f.st ? 2 : 0;
}
static void gInvPanelPaint(Graphics& g, const Pal& P, const RectF& side, const GState& G, bool interactive) {
    fillRound(g, withA(P.card, 230), side, FS(12));
    Font fh(g_ffSemi, FS(13.5f), g_semiStyle, UnitPixel), fn(g_ffSemi, FS(12.5f), g_semiStyle, UnitPixel), ft(g_ffUI, FS(10.5f), FontStyleRegular, UnitPixel),
        fs(g_ffUI, FS(11), FontStyleRegular, UnitPixel), fb(g_ffSemi, FS(12.5f), g_semiStyle, UnitPixel), fp(g_ffSemi, FS(16), g_semiStyle, UnitPixel);
    drawTextIn(g, T(L"Пригласить друзей"), &fh, P.text, RectF(side.X + FS(14), side.Y + FS(10), side.Width - FS(60), FS(26)), 0);
    gBtn(g, P, g_gHits, g_gHotH, RectF(side.GetRight() - FS(38), side.Y + FS(9), FS(28), FS(28)), L"✕", GA_INVCLOSE, 0, &fb);
    RectF sr(side.X + FS(12), side.Y + FS(44), side.Width - FS(24), FS(32));
    fillRound(g, P.chip, sr, FS(9));
    strokeRound(g, Color(255, 31, 38, 51), 1.0f, sr, FS(9));
    if (g_ffIcon) { Font fi(g_ffIcon, FS(12), FontStyleRegular, UnitPixel); drawIcon(g, 0xE721, L"", &fi, &fs, Color(255, 93, 104, 128), RectF(sr.X + FS(8), sr.Y, FS(16), sr.Height)); }
    if (g_gInvEd) {
        bool show = interactive;
        if (show) MoveWindow(g_gInvEd, (int)(sr.X + FS(30)), (int)(sr.Y + FS(6)), (int)(sr.Width - FS(40)), (int)FS(20), TRUE);
        if (show != (IsWindowVisible(g_gInvEd) != 0)) ShowWindow(g_gInvEd, show ? SW_SHOW : SW_HIDE);
    }
    wchar_t qb[64] = {0};
    if (g_gInvEd) GetWindowTextW(g_gInvEd, qb, 64);
    std::wstring q = qb; for (auto& c : q) c = towlower(c);
    std::vector<FrRow> fr;
    accLock(); fr = g_fr; accUnlock();
    RectF lr(side.X + FS(6), sr.GetBottom() + FS(6), side.Width - FS(12), side.GetBottom() - sr.GetBottom() - FS(14));
    g_gInvRect = side; g_gInvViewH = lr.Height;
    g.SetClip(lr);
    REAL y = lr.Y - g_gInvScroll;
    struct Sec { int k; const wchar_t* t; const wchar_t* h; Color c; };
    Sec secs[3] = {{0, L"В сети", L"придёт сразу", Color(255, 61, 220, 132)}, {1, L"В рейде", L"придёт в чат", Color(255, 233, 185, 73)}, {2, L"Не в сети", L"", Color(255, 109, 120, 144)}};
    int shown = 0;
    for (auto& sc : secs) {
        std::vector<const FrRow*> rows;
        for (auto& f : fr) {
            std::wstring n = f.nick; for (auto& c : n) c = towlower(c);
            if (!q.empty() && n.find(q) == std::wstring::npos) continue;
            int k = !f.st ? 2 : (f.st == 2 && (f.loc == 2 || f.same)) ? 1 : 0;
            if (k == sc.k) rows.push_back(&f);
        }
        if (rows.empty()) continue;
        drawTextIn(g, T(sc.t), &ft, P.muted, RectF(lr.X + FS(6), y + FS(6), lr.Width - FS(12), FS(16)), 0);
        if (sc.h[0]) drawTextIn(g, T(sc.h), &ft, sc.c, RectF(lr.X + FS(6), y + FS(6), lr.Width - FS(12), FS(16)), 2);
        y += FS(24);
        for (auto* f : rows) {
            ++shown;
            RectF row(lr.X, y, lr.Width, FS(44));
            bool sent; int st = gInvState(G, *f, &sent);
            bool rowHot = interactive && g_gHotH.arg == f->id && (g_gHotH.act == GA_INVROW || g_gHotH.act == GA_INVADD || g_gHotH.act == GA_INVUN);
            if (rowHot) fillRound(g, Color(255, 21, 27, 38), row, FS(9));
            if (interactive) gHit(g_gHits, row, GA_INVROW, f->id);
            Color ring = frStColor(P, f->st, f->same);
            frAvatar(g, P, f->av, f->nick, RectF(row.X + FS(6), row.Y + FS(8), FS(28), FS(28)), f->st ? &ring : nullptr, !f->st);
            Color nc = st == 2 ? withA(P.text, 130) : P.text;
            drawTextFit(g, f->nick.c_str(), &fn, nc, RectF(row.X + FS(42), row.Y + FS(5), row.Width - FS(86), FS(18)), 0);
            std::wstring stt = st == 1 ? std::wstring(T(L"уже в группе")) : frStText(*f);
            drawTextIn(g, stt.c_str(), &ft, st == 1 ? P.muted : withA(ring, st == 2 ? 150 : 255), RectF(row.X + FS(42), row.Y + FS(23), row.Width - FS(86), FS(15)), 0);
            RectF pb(row.GetRight() - FS(36), row.Y + FS(8), FS(28), FS(28));
            bool pHot = interactive && (g_gHotH.act == GA_INVADD || g_gHotH.act == GA_INVUN) && g_gHotH.arg == f->id;
            const wchar_t* tip = nullptr;
            if (st != 0) {  // нельзя: серый плюс
                goldBtn(g, pb, FS(8), 1, 0, true);
                drawTextIn(g, L"+", &fp, Color(255, 74, 84, 104), pb, 1);
                tip = st == 1 ? T(L"уже в группе") : T(L"не в сети");
            } else if (sent) {  // отправлено: зелёная галочка; навели - красный крестик (отменить)
                if (interactive) gHit(g_gHits, pb, GA_INVUN, f->id);
                if (pHot) {
                    Color tc = goldBtn(g, pb, FS(8), 2, 1.0f);
                    gGlyph(g, L"✕", pb, tc, FS(12));
                    tip = T(L"отменить приглашение");
                } else {
                    REAL pt = 1;  // 0..1 - анимация после нажатия «+»
                    auto pi = g_gInvPop.find(f->id);
                    if (pi != g_gInvPop.end()) { ULONGLONG el = GetTickCount64() - pi->second; pt = el >= G_POP_MS ? 1 : (REAL)el / G_POP_MS; }
                    RectF bb = pb;
                    if (pt < 1) {
                        // круг расходится и гаснет
                        REAL rr = pb.Width * (0.5f + 0.9f * pt);
                        Pen ring(Color((BYTE)(170 * (1 - pt)), 61, 220, 132), FS(2) * (1 - pt) + 0.5f);
                        g.DrawEllipse(&ring, pb.X + pb.Width / 2 - rr, pb.Y + pb.Height / 2 - rr, rr * 2, rr * 2);
                        // кнопка пружинит: сжалась при нажатии, чуть больше, затем на место
                        REAL k;
                        if (pt < 0.25f) k = 1 - 0.18f * (pt / 0.25f); else { REAL q = (pt - 0.25f) / 0.75f; k = 0.82f + 0.18f * q + 0.14f * sinf(q * 3.14159f); }
                        bb = RectF(pb.X + pb.Width * (1 - k) / 2, pb.Y + pb.Height * (1 - k) / 2, pb.Width * k, pb.Height * k);
                    }
                    fillRound(g, Color((BYTE)(26 + 60 * (1 - pt)), 61, 220, 132), bb, FS(8));
                    strokeRound(g, Color(100, 61, 220, 132), 1.0f, bb, FS(8));
                    Pen ck(Color(255, 61, 220, 132), FS(2)); ck.SetStartCap(LineCapRound); ck.SetEndCap(LineCapRound); ck.SetLineJoin(LineJoinRound);
                    REAL sx = bb.Width / pb.Width;
                    PointF p0(bb.X + FS(8) * sx, bb.Y + FS(14.5f) * sx), p1(bb.X + FS(12) * sx, bb.Y + FS(18.5f) * sx), p2(bb.X + FS(20) * sx, bb.Y + FS(10) * sx);
                    REAL cpt = pt < 0.3f ? 0 : min(1.0f, (pt - 0.3f) / 0.5f);  // галочка прорисовывается после нажатия
                    if (cpt >= 1) { PointF pts[3] = {p0, p1, p2}; g.DrawLines(&ck, pts, 3); }
                    else if (cpt > 0) {
                        REAL l1 = 0.35f;  // доля первого отрезка
                        if (cpt <= l1) { REAL q = cpt / l1; g.DrawLine(&ck, p0, PointF(p0.X + (p1.X - p0.X) * q, p0.Y + (p1.Y - p0.Y) * q)); }
                        else { REAL q = (cpt - l1) / (1 - l1); g.DrawLine(&ck, p0, p1); g.DrawLine(&ck, p1, PointF(p1.X + (p2.X - p1.X) * q, p1.Y + (p2.Y - p1.Y) * q)); }
                    }
                    if (rowHot) tip = sc.k == 1 ? T(L"ждёт в чате") : T(L"отправлено");
                }
            } else {
                if (interactive) gHit(g_gHits, pb, GA_INVADD, f->id);
                Color tc = goldBtn(g, pb, FS(8), 1, pHot ? 1.0f : 0.0f);
                drawTextIn(g, L"+", &fp, tc, pb, 1);
            }
            if (tip && rowHot) {  // подсказка - на месте строки статуса
                RectF tr(row.X + FS(42), row.Y + FS(23), row.Width - FS(86), FS(15));
                fillRound(g, Color(255, 21, 27, 38), RectF(tr.X - FS(2), tr.Y - FS(1), tr.Width, tr.Height + FS(2)), FS(4));
                bool cancel = sent && pHot;
                drawTextIn(g, tip, &ft, cancel ? Color(255, 255, 138, 138) : Color(255, 233, 199, 112), tr, 0);
            }
            y += FS(46);
        }
    }
    g_gInvTotal = y + g_gInvScroll - lr.Y;
    g.ResetClip();
    if (!shown) drawTextIn(g, fr.empty() ? T(L"Пока нет друзей") : T(L"Никого не нашли"), &fs, P.muted, RectF(lr.X, lr.Y + FS(20), lr.Width, FS(24)), 1);
    if (g_gInvTotal > lr.Height) {  // полоса прокрутки
        REAL th = max(FS(24), lr.Height * lr.Height / g_gInvTotal), ty = lr.Y + (lr.Height - th) * g_gInvScroll / (g_gInvTotal - lr.Height);
        fillRound(g, withA(P.muted, 90), RectF(side.GetRight() - FS(6), ty, FS(3), th), FS(1.5f));
    }
}
static void gwPaint(HWND w, Graphics& g) {
    const Pal& P = pal();
    g_gHits.clear();
    RECT rc; GetClientRect(w, &rc);
    drawAppBg(g, rc.right, rc.bottom, P);
    g_profDpi = g_frDpi;
    dlgChrome(g, P, GW_W, GW_H, false, false);
    Font fh(g_ffSemi, FS(19), g_semiStyle, UnitPixel), fs(g_ffUI, FS(12), FontStyleRegular, UnitPixel), fb(g_ffSemi, FS(12.5f), g_semiStyle, UnitPixel),
        fn(g_ffSemi, FS(13), g_semiStyle, UnitPixel), fm(g_ffUI, FS(13.5f), FontStyleRegular, UnitPixel), ft(g_ffUI, FS(11), FontStyleRegular, UnitPixel);
    GState G; std::vector<GMsg> msgs;
    accLock(); G = g_grp; msgs = g_grpMsgs; accUnlock();
    bool lead = G.in && G.lead == G.me;
    double now = gNowMs() + G.skew;
    REAL W0 = FS(GW_W), H0 = FS(GW_H), pad = FS(18);
    // шапка
    if (!G.in) {
        drawTextIn(g, T(L"Группа"), &fh, P.text, RectF(pad, FS(16), W0 - FS(120), FS(28)), 0);
        drawTextIn(g, T(L"Подключаемся…"), &fs, P.muted, RectF(pad, FS(48), W0, FS(20)), 0);
    } else {
        drawTextIn(g, G.name.c_str(), &fh, P.text, RectF(pad, FS(14), W0 - FS(320), FS(28)), 0);
        wchar_t sub[160];
        int n = (int)G.mem.size();
        if (G.max) swprintf(sub, 160, T(L"Участников: %d из %d"), n, G.max); else swprintf(sub, 160, T(L"Участников: %d"), n);
        drawTextIn(g, sub, &fs, P.muted, RectF(pad, FS(44), FS(200), FS(18)), 0);
        if (!G.code.empty()) {
            std::wstring c = std::wstring(T(L"Код: ")) + G.code + L"     ";
            RectF cr(pad + FS(170), FS(40), FS(150), FS(24));
            bool hot = g_gHotH.act == GA_CODE;
            fillRound(g, hot ? P.hover : P.chip, cr, FS(7));
            gHit(g_gHits, cr, GA_CODE);
            drawTextIn(g, c.c_str(), &fs, P.text, cr, 1);
            {  // значок «копировать»: два прямоугольника
                REAL ix = cr.X + cr.Width / 2 + textW(g, c.c_str(), &fs) / 2 - FS(14), iy = cr.Y + FS(6);
                Pen cp(withA(P.text, 200), FS(1.2f));
                g.DrawRectangle(&cp, ix + FS(3), iy, FS(8), FS(9));
                g.DrawRectangle(&cp, ix, iy + FS(3), FS(8), FS(9));
            }
        }
    }
    REAL bx = W0 - pad - FS(32);
    gBtn(g, P, g_gHits, g_gHotH, RectF(bx, FS(16), FS(32), FS(32)), L"✕", GA_CLOSE, 0, &fb); bx -= FS(38);
    { RectF pr(bx, FS(16), FS(32), FS(32)); gHit(g_gHits, pr, GA_PIN); pinBtnDraw(g, pr, g_gPin, g_gPinT0, g_gHotH.act == GA_PIN); bx -= FS(38); }
    gBtn(g, P, g_gHits, g_gHotH, RectF(bx, FS(16), FS(32), FS(32)), L"—", GA_MIN, 0, &fb); bx -= FS(38);
    if (lead) gBtn(g, P, g_gHits, g_gHotH, RectF(bx - FS(80), FS(16), FS(112), FS(32)), T(L"Настройки"), GA_SETTINGS, 0, &fb);
    REAL top = FS(80), bot = H0 - pad, rw = FS(270), lx = pad, lw = W0 - pad * 3 - rw, rx = lx + lw + pad;
    // ---- чат
    RectF chat(lx, top, lw, bot - top);
    fillRound(g, withA(P.card, 230), chat, FS(12));
    bool canWrite = G.in && (G.chat || lead);
    REAL inH = FS(42), replyH = g_gReply ? FS(28) : 0;
    RectF view(chat.X + FS(12), chat.Y + FS(10), chat.Width - FS(24), chat.Height - FS(20) - inH - FS(10) - replyH);
    g_gViewH = view.Height;
    // высоты сообщений (кэш: от скролла не зависят, пересобираем только при изменении)
    unsigned long long sig = 1469598103934665603ULL;
    auto mixv = [&](unsigned long long v) { sig ^= v; sig *= 1099511628211ULL; };
    mixv((unsigned long long)(long long)(view.Width * 4)); mixv((unsigned long long)FS(1000)); mixv((unsigned long long)msgs.size());
    for (auto& m : msgs) {
        mixv((unsigned long long)m.id); mixv(m.sys ? 3 : 4); mixv((unsigned long long)m.reply);
        for (wchar_t c : m.txt) mixv((unsigned long long)(unsigned short)c);
        mixv((unsigned long long)m.react.size());
        for (auto& rr : m.react) for (wchar_t c : rr.first) mixv((unsigned long long)(unsigned short)c);
    }
    std::vector<REAL>& hs = g_grpLayHs;
    if (sig != g_grpLaySig || hs.size() != msgs.size()) {
        g_grpLaySig = sig;
        hs.assign(msgs.size(), 0);
        REAL tot = 0;
        for (size_t i = 0; i < msgs.size(); ++i) {
            auto& m = msgs[i];
            if (m.sys) hs[i] = dwHeight(m.txt, FS(12), view.Width - FS(40)) + FS(12);
            else hs[i] = FS(22) + [&] { EmoK ek(emoMsgK(m.txt, FS(14))); return dwHeight(m.txt, FS(14), view.Width - FS(8)); }() + FS(10) + (m.reply ? FS(18) : 0) + (m.react.empty() ? 0 : FS(26));
            tot += hs[i];
        }
        g_grpLayTotal = tot;
    }
    REAL total = g_grpLayTotal;
    g_gTotal = total;
    REAL maxScroll = max(0.0f, total - view.Height);
    if (g_gScroll > maxScroll) g_gScroll = maxScroll;
    if (g_gSS.target > maxScroll) g_gSS.target = maxScroll; if (g_gSS.cur > maxScroll) g_gSS.cur = maxScroll;
    g.SetClip(view);
    REAL y = view.GetBottom() - total + g_gScroll;
    if (total < view.Height) y = view.Y;
    std::wstring myNick = g_accNick;
    dwBatchBegin();  // весь текст сообщений - одним BeginDraw/EndDraw (как в личном чате): плавная прокрутка
    for (size_t i = 0; i < msgs.size(); ++i) {
        auto& m = msgs[i];
        REAL h = hs[i];
        if (y + h < view.Y || y > view.GetBottom()) { y += h; continue; }
        if (m.sys) {
            RectF r(view.X + FS(20), y + FS(6), view.Width - FS(40), h - FS(8));
            dwDraw(g, m.txt, r, FS(12), P.muted, true, 1, false, &view);
            y += h; continue;
        }
        RectF row(view.X, y, view.Width, h);
        bool mine = m.from == G.me;  // своё сообщение - справа (14.12)
        if (mine) fillRound(g, withA(P.accent, 16), row, FS(8));
        bool mention = !myNick.empty() && m.from != G.me && m.txt.find(L"@" + myNick) != std::wstring::npos;
        if (mention) fillRound(g, withA(P.accent, 34), row, FS(8));
        if (m.id == g_gHoverMsg) fillRound(g, withA(P.text, 10), row, FS(8));
        gHit(g_gHits, row, GA_NONE, std::to_wstring(m.id));  // наведение - кнопки ответа и реакции
        bool isLeadMsg = m.from == G.lead;
        Color nc = gNickColor(m.from, G.id);
        RectF nr(view.X + FS(4), y + FS(4), view.Width - FS(120), FS(18));
        RectF nb(0, 0, min(nr.Width - FS(22), textW(g, m.nick.c_str(), &fn)) + (isLeadMsg ? FS(24) : 0), 0);
        if (mine) {  // справа: время, затем ник
            REAL nx = view.GetRight() - FS(4) - nb.Width - FS(2);
            gNick(g, m.nick, isLeadMsg, L"", &fn, nc, RectF(nx, nr.Y, nb.Width + FS(4), nr.Height));
            drawTextIn(g, gTime(m.at).c_str(), &ft, P.muted, RectF(nx - FS(66), y + FS(6), FS(60), FS(16)), 2);
        } else {
            gNick(g, m.nick, isLeadMsg, L"", &fn, nc, nr);
            drawTextIn(g, gTime(m.at).c_str(), &ft, P.muted, RectF(nr.X + nb.Width + FS(6), y + FS(6), FS(60), FS(16)), 0);
        }
        if (m.id == g_gHoverMsg && G.in && m.id > 0) {  // у неотправленного (id < 0) кнопок нет  // кнопки: быстрые реакции и «ответить»
            REAL bx2 = view.GetRight() - FS(30);
            if (mine) bx2 = view.X + FS(4) + G_QUICK * FS(30);  // у своих кнопки слева (справа ник)
            RectF r1(bx2, y + FS(2), FS(26), FS(22));
            bool h1 = g_gHotH.act == GA_REPLY && g_gHotH.arg == std::to_wstring(m.id);
            fillRound(g, h1 ? P.hover : P.chip, r1, FS(6));
            gHit(g_gHits, r1, GA_REPLY, std::to_wstring(m.id));
            gGlyph(g, L"\u21A9", r1, P.text, FS(13));
            for (int q = G_QUICK - 1; q >= 0; --q) {
                bx2 -= FS(30);
                RectF rq(bx2, y + FS(2), FS(26), FS(22));
                std::wstring arg = std::to_wstring(m.id) + L"|" + G_EMOJI[q];
                bool hq = g_gHotH.act == GA_REACT && g_gHotH.arg == arg;
                fillRound(g, hq ? P.hover : P.chip, rq, FS(6));
                gHit(g_gHits, rq, GA_REACT, arg);
                dwDraw(g, G_EMOJI[q], rq, FS(13), P.text, false, 1, false, &view, 1);
            }
        }
        REAL ty = y + FS(22);
        if (m.reply) {
            std::wstring q;
            for (auto& o : msgs) if (o.id == m.reply) { q = o.nick + L": " + o.txt; break; }
            if (q.empty()) q = T(L"сообщение удалено");
            StringFormat sf; sf.SetTrimming(StringTrimmingEllipsisCharacter); sf.SetFormatFlags(StringFormatFlagsNoWrap);
            SolidBrush qb(P.muted);
            Pen ql(withA(P.accent, 160), FS(2));
            REAL qx = mine ? view.GetRight() - FS(6) : view.X + FS(6);
            g.DrawLine(&ql, qx, ty + FS(2), qx, ty + FS(14));
            dwDraw(g, q, RectF(view.X + FS(12), ty, view.Width - FS(24), FS(16)), FS(11.5f), P.muted, false, mine ? 2 : 0, false, &view);
            ty += FS(18);
        }
        { EmoK ek(emoMsgK(m.txt, FS(14))); dwDraw(g, m.txt, RectF(view.X + FS(4), ty, view.Width - FS(8), 10000), FS(14), P.text, true, mine ? 2 : 0, false, &view); }
        if (!m.react.empty()) {
            REAL rx2 = view.X + FS(4), ry = y + h - FS(28);
            if (mine) {  // у своих реакции прижаты вправо
                REAL tw2 = 0;
                for (auto& r : m.react) tw2 += dwWidth(r.first, FS(13)) + textW(g, std::to_wstring(r.second.size()).c_str(), &fs) + FS(16) + FS(6);
                rx2 = view.GetRight() - FS(4) - tw2 + FS(6);
            }
            for (auto& r : m.react) {
                bool mine = std::find(r.second.begin(), r.second.end(), G.me) != r.second.end();
                std::wstring cnt = std::to_wstring(r.second.size());
                REAL ew = dwWidth(r.first, FS(13)), cw = textW(g, cnt.c_str(), &fs);
                RectF chip(rx2, ry, ew + cw + FS(16), FS(22));
                fillRound(g, mine ? withA(P.accent, 70) : P.chip, chip, FS(11));
                gHit(g_gHits, chip, GA_REACT, std::to_wstring(m.id) + L"|" + r.first);
                dwDraw(g, r.first, RectF(chip.X + FS(6), chip.Y, ew + FS(2), chip.Height), FS(13), P.text, false, 0, false, &view, 1);
                drawTextIn(g, cnt.c_str(), &fs, P.text, RectF(chip.X + FS(8) + ew, chip.Y, cw + FS(4), chip.Height), 0);
                rx2 += chip.Width + FS(6);
            }
        }
        y += h;
    }
    dwBatchEnd(g);  // отрисовать весь собранный текст сообщений одним заходом
    g.ResetClip();
    if (msgs.empty()) drawTextIn(g, T(L"Сообщений пока нет"), &fs, P.muted, view, 1);
    // ответ и поле ввода
    REAL iy = chat.GetBottom() - FS(10) - inH;
    if (g_gReply) {
        std::wstring q;
        for (auto& o : msgs) if (o.id == g_gReply) { q = std::wstring(T(L"Ответ ")) + o.nick + L": " + o.txt; break; }
        RectF rr(chat.X + FS(12), iy - replyH, chat.Width - FS(24), replyH - FS(4));
        fillRound(g, withA(P.accent, 40), rr, FS(7));
        emoLine(g, q, fs, P.text, rr.X + FS(10), rr.Y + (rr.Height - FS(16)) / 2, rr.Width - FS(40), FS(13));  // смайлики в цитате, не квадратики
        RectF xr(rr.GetRight() - FS(26), rr.Y + FS(2), FS(22), rr.Height - FS(4));
        gHit(g_gHits, xr, GA_UNREPLY);
        gGlyph(g, L"\u2715", xr, P.muted, FS(12));
    }
    RectF in(chat.X + FS(12), iy, chat.Width - FS(24) - FS(118), inH);
    fillRound(g, P.chip, in, FS(10));
    if (g_gEd) {
        ShowWindow(g_gEd, canWrite ? SW_SHOW : SW_HIDE);
        MoveWindow(g_gEd, (int)(in.X + FS(12)), (int)(in.Y + FS(11)), (int)(in.Width - FS(108)), (int)FS(27), TRUE);
        if (canWrite) {
            RectF eb(in.GetRight() - FS(96), in.Y + FS(7), FS(30), FS(28));
            bool he = g_gHotH.act == GA_EMOJI || g_gEmo;
            if (he) fillRound(g, Color(255, 37, 45, 59), eb, FS(7));
            gHit(g_gHits, eb, GA_EMOJI);
            gSmileIcon(g, eb, he);
            int len = GetWindowTextLengthW(g_gEd);
            wchar_t cnt[16]; swprintf(cnt, 16, L"%d/300", len);
            drawTextIn(g, cnt, &ft, len > 280 ? P.warn : P.muted, RectF(in.GetRight() - FS(60), in.Y, FS(52), in.Height), 2);
        }
    }
    if (!canWrite) drawTextIn(g, G.in ? T(L"В этой группе пишет только лидер") : L"", &fs, P.muted, in, 1);
    gBtn(g, P, g_gHits, g_gHotH, RectF(in.GetRight() + FS(10), iy, FS(108), inH), T(L"Отправить"), GA_SEND, canWrite ? 1 : 0, &fb, L"", !canWrite);
    // ---- участники
    RectF side(rx, top, rw, bot - top);
    double ip = G.in ? gInvPhase() : 0.0;
    if (!G.in && g_gInvOpen) { g_gInvOpen = false; g_gInvT = 0; ip = 0; }
    bool flipping = ip > 0.0 && ip < 1.0, panelFace = ip >= 0.5;
    size_t hitMark = g_gHits.size();
    GraphicsState gsave = g.Save();
    if (flipping) {  // поворот вокруг вертикальной оси: ширина сжимается к середине и раскрывается обратно
        REAL sx = (REAL)fabs(cos(ip * 3.14159265)), cx = side.X + side.Width / 2;
        g.TranslateTransform(cx, side.Y + side.Height / 2);
        g.ScaleTransform(max(0.002f, sx), 1.0f - 0.04f * (1.0f - sx));
        g.TranslateTransform(-cx, -(side.Y + side.Height / 2));
    }
    if (panelFace) gInvPanelPaint(g, P, side, G, !flipping);
    else if (g_gInvEd && IsWindowVisible(g_gInvEd)) ShowWindow(g_gInvEd, SW_HIDE);
    if (!panelFace) {
    fillRound(g, withA(P.card, 230), side, FS(12));
    drawTextIn(g, T(L"УЧАСТНИКИ"), &ft, P.muted, RectF(side.X + FS(14), side.Y + FS(12), side.Width, FS(16)), 0);
    REAL my = side.Y + FS(34);
    bool rcOn = G.ready && G.rc > now;
    for (auto& m : G.mem) {
        RectF row(side.X + FS(8), my, side.Width - FS(16), FS(48));
        bool hot = g_gHotH.act == GA_MEMBER && g_gHotH.arg == m.id;
        if (hot) fillRound(g, P.hover, row, FS(9));
        gHit(g_gHits, row, GA_MEMBER, m.id);
        Color ring = frStColor(P, m.st, m.same);
        frAvatar(g, P, m.av, m.nick, RectF(row.X + FS(6), row.Y + FS(7), FS(34), FS(34)), &ring, m.st == 0);
        REAL gdnd = frIsDnd(m) ? FS(20) : 0;  // значок «не беспокоить» слева от ника
        if (gdnd) drawZzz(g, row.X + FS(49), row.Y + FS(15), FS(14), Color(255, 241, 243, 247));
        gNick(g, m.nick, m.ld != 0, m.me ? std::wstring(L"(") + T(L"вы") + L")" : L"", &fn, m.ld ? FR_GOLD : P.text, RectF(row.X + FS(48) + gdnd, row.Y + FS(6), row.Width - FS(90) - gdnd, FS(18)));
        drawTextIn(g, frStText(m).c_str(), &ft, ring, RectF(row.X + FS(48), row.Y + FS(26), row.Width - FS(90), FS(16)), 0);
        // готовность: зеленая галочка; во время проверки - часы у тех, кто не ответил
        RectF rr(row.GetRight() - FS(30), row.Y + FS(12), FS(24), FS(24));
        if (m.rd) {
            fillRound(g, withA(P.go, 60), rr, FS(12));
            Pen ck(P.go, FS(2.2f)); ck.SetStartCap(LineCapRound); ck.SetEndCap(LineCapRound); ck.SetLineJoin(LineJoinRound);
            PointF pts[3] = {PointF(rr.X + FS(6), rr.Y + FS(12.5f)), PointF(rr.X + FS(10.5f), rr.Y + FS(17)), PointF(rr.X + FS(18), rr.Y + FS(8))};
            g.DrawLines(&ck, pts, 3);
        } else if (rcOn) drawTextIn(g, L"…", &fn, P.muted, rr, 1);
        my += FS(52);
        if (my > side.GetBottom() - FS(212)) break;
    }
    // кнопки под списком
    REAL bw = side.Width - FS(24), by = side.GetBottom() - FS(12) - FS(38);
    if (G.in) {
        gBtn(g, P, g_gHits, g_gHotH, RectF(side.X + FS(12), by, bw, FS(38)), lead ? T(L"Расформировать группу") : T(L"Покинуть группу"), lead ? GA_DISBAND : GA_LEAVE, 2, &fb);
        by -= FS(46);
        bool myRd = false;
        for (auto& m : G.mem) if (m.me) myRd = m.rd != 0;
        if (!G.ready) gBtn(g, P, g_gHits, g_gHotH, RectF(side.X + FS(12), by, bw, FS(38)), myRd ? T(L"Вы готовы") : T(L"Готов"), GA_READY, myRd ? 4 : 3, &fb);
        else if (rcOn) {
            wchar_t t[64]; swprintf(t, 64, T(L"Готов  ·  %d с"), (int)((G.rc - now) / 1000 + 0.99));
            gBtn(g, P, g_gHits, g_gHotH, RectF(side.X + FS(12), by, bw, FS(38)), myRd ? T(L"Вы отметились") : t, GA_READY, myRd ? 0 : 3, &fb, L"", myRd);
        } else if (lead) gBtn(g, P, g_gHits, g_gHotH, RectF(side.X + FS(12), by, bw, FS(38)), T(L"Проверка готовности"), GA_RCHECK, 3, &fb);
        else drawTextIn(g, T(L"Готовность проверяет лидер"), &fs, P.muted, RectF(side.X + FS(12), by, bw, FS(38)), 1);
        by -= FS(46);
        bool canInv = lead || G.inv;
        gBtn(g, P, g_gHits, g_gHotH, RectF(side.X + FS(12), by, bw, FS(38)), T(L"Пригласить друга"), GA_INVITE, 0, &fb, L"", !canInv);
        // обратный отсчёт: лидер задает секунды и запускает, остальные видят значение
        by -= FS(52);
        RectF cr(side.X + FS(12), by, bw, FS(42));
        fillRound(g, P.chip, cr, FS(9));
        double sn = clockNow() * 1000.0;
        bool run = G.cdAt > 0 && sn < G.cdAt + G.cd * 1000.0;
        wchar_t cs[48]; swprintf(cs, 48, T(L"%d с"), G.cd ? G.cd : 10);
        drawTextIn(g, T(L"Отсчёт"), &ft, P.muted, RectF(cr.X + FS(10), cr.Y, FS(60), cr.Height), 0);
        if (lead) {
            REAL bx3 = cr.X + FS(62);
            gBtn(g, P, g_gHits, g_gHotH, RectF(bx3, cr.Y + FS(7), FS(28), FS(28)), L"\u2212", GA_CDM, 0, &fb, L"", run);
            RectF nr(bx3 + FS(31), cr.Y + FS(7), FS(44), FS(28));
            if (!run) {  // клик по числу - ввести вручную
                if (g_gHotH.act == GA_CDEDIT && !g_gCdEd) fillRound(g, P.hover, nr, FS(7));
                g_gHits.push_back({nr, GA_CDEDIT, L""});
            }
            if (g_gCdEd) MoveWindow(g_gCdEd, (int)(nr.X + FS(4)), (int)(nr.Y + (nr.Height - FS(18)) / 2), (int)(nr.Width - FS(8)), (int)FS(18), FALSE);
            else drawTextIn(g, cs, &fn, P.text, RectF(bx3 + FS(30), cr.Y, FS(46), cr.Height), 1);
            gBtn(g, P, g_gHits, g_gHotH, RectF(bx3 + FS(78), cr.Y + FS(7), FS(28), FS(28)), L"+", GA_CDP, 0, &fb, L"", run);
            gBtn(g, P, g_gHits, g_gHotH, RectF(cr.GetRight() - FS(70), cr.Y + FS(7), FS(62), FS(28)), run ? T(L"Стоп") : T(L"Старт"), GA_CDGO, run ? 2 : 3, &fb);
        } else drawTextIn(g, run ? T(L"идёт") : cs, &fn, run ? P.go : P.text, RectF(cr.X + FS(70), cr.Y, cr.Width - FS(80), cr.Height), 2);
    }
    }  // !panelFace
    g.Restore(gsave);
    if (flipping) g_gHits.resize(hitMark);  // пока крутится - ничего не нажимается
    if (!g_gToast.empty() && GetTickCount64() - g_gToastAt < 4000) {  // всплывающее сообщение - поверх всего окна
        ULONGLONG age = GetTickCount64() - g_gToastAt;
        REAL k = age < 180 ? age / 180.0f : age > 3600 ? (4000 - age) / 400.0f : 1.0f;
        REAL tw = min(W0 - FS(40), textW(g, g_gToast.c_str(), &fs) + FS(48));
        RectF tr(W0 / 2 - tw / 2, FS(60) - (1 - k) * FS(8), tw, FS(34));
        fillRound(g, Color((BYTE)(250 * k), 30, 36, 47), tr, FS(10));
        strokeRound(g, Color((BYTE)(70 * k), 255, 255, 255), 1.0f, tr, FS(10));
        fillCircle(g, withA(P.accent, (BYTE)(255 * k)), tr.X + FS(18), tr.Y + tr.Height / 2, FS(3));
        drawTextIn(g, g_gToast.c_str(), &fs, withA(P.text, (BYTE)(255 * k)), RectF(tr.X + FS(28), tr.Y, tr.Width - FS(40), tr.Height), 1);
    }
}
static LRESULT CALLBACK gEdProc(HWND e, UINT m, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR) {
    if (m == WM_KEYDOWN && wp == VK_RETURN) { gSendChat(); return 0; }
    if (m == WM_KEYDOWN && wp == VK_ESCAPE && g_gReply) { g_gReply = 0; InvalidateRect(g_gw, nullptr, FALSE); return 0; }
    if (m == WM_CHAR && (wp == L'\r' || wp == 27)) return 0;
    LRESULT r = DefSubclassProc(e, m, wp, lp);
    if (m == WM_CHAR) InvalidateRect(g_gw, nullptr, FALSE);  // счетчик символов
    return r;
}
static LRESULT CALLBACK gInvEdProc(HWND e, UINT m, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR) {
    if (m == WM_KEYDOWN && wp == VK_ESCAPE) { gInvToggle(false); return 0; }
    if (m == WM_CHAR && (wp == L'\r' || wp == 27)) return 0;
    LRESULT r = DefSubclassProc(e, m, wp, lp);
    if (m == WM_CHAR || m == WM_KEYDOWN) { g_gInvScroll = 0; InvalidateRect(g_gw, nullptr, FALSE); }
    return r;
}
static void gCdEditEnd(bool apply) {
    if (!g_gCdEd) return;
    HWND e = g_gCdEd; g_gCdEd = nullptr;
    if (apply) {
        wchar_t b[8] = {}; GetWindowTextW(e, b, 8);
        int v = _wtoi(b);
        if (v > 0) { cdSetLocal(v); cdFlush(); }
    }
    DestroyWindow(e);
    if (g_gw) InvalidateRect(g_gw, nullptr, FALSE);
}
static LRESULT CALLBACK gCdEdProc(HWND e, UINT m, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR) {
    if (m == WM_KEYDOWN && wp == VK_RETURN) { PostMessageW(g_gw, WM_APP + 71, 1, 0); return 0; }
    if (m == WM_KEYDOWN && wp == VK_ESCAPE) { PostMessageW(g_gw, WM_APP + 71, 0, 0); return 0; }
    if (m == WM_CHAR && (wp == L'\r' || wp == 27)) return 0;
    if (m == WM_KILLFOCUS) PostMessageW(g_gw, WM_APP + 71, 1, 0);
    return DefSubclassProc(e, m, wp, lp);
}
static void gCdEdit() {  // ввод секунд отсчёта с клавиатуры: 1-600, Enter - применить, Esc - отмена
    if (g_gCdEd || !g_gw) return;
    g_gCdEd = gMakeEdit(g_gw, 3, gCdEdProc, true);
    SetWindowLongPtrW(g_gCdEd, GWL_STYLE, GetWindowLongPtrW(g_gCdEd, GWL_STYLE) | ES_CENTER);
    int v; accLock(); v = g_grp.cd ? g_grp.cd : 10; accUnlock();
    SetWindowTextW(g_gCdEd, std::to_wstring(v).c_str());
    InvalidateRect(g_gw, nullptr, FALSE); UpdateWindow(g_gw);
    SetFocus(g_gCdEd); SendMessageW(g_gCdEd, EM_SETSEL, 0, -1);
}
static int g_emoHot = -1;
static HWND g_emoEd = nullptr, g_emoOwner = nullptr;  // куда вставлять смайлик: поле чата группы или чата с другом
static long long g_emoReactMid = 0;                   // режим реакции: id сообщения, на которое ставим реакцию (0 - обычная вставка в поле)
static bool g_emoHover = false;                       // панель открыта по наведению (без кражи фокуса, закрывается по уходу мыши)
static RECT g_emoAnchorScr = {};                      // экранный прямоугольник кнопки смайликов (зона удержания панели)
static ULONGLONG g_emoClosedAt = 0;                   // когда панель закрылась (чтобы наведение сразу не открыло её снова)
static int g_emoMiss = 0;                             // сколько тиков подряд курсор вне кнопки и панели
static void (*g_emoReactFn)(long long, const std::wstring&) = nullptr;  // назначается из dm.inc
// панель смайликов: вкладки (контурные значки) - Часто, Лица, Жесты, Игра, Сердца, Символы; сетка 8 в ряд с прокруткой
static const int EMO_COLS = 8, EMO_ROWS = 6;
static int g_emoTab = 0, g_emoTabHot = -1;
static REAL g_emoScroll = 0;
static std::vector<int> emoTabList(int tab) {
    if (tab == 0) return emoRecent();
    std::vector<int> r;
    for (int i = 0; i < EMO_N; ++i) if (EMO[i].cat == tab - 1) r.push_back(i);
    return r;
}
static const wchar_t* emoTabName(int tab) {
    static const wchar_t* n[] = {L"Часто", L"Лица", L"Жесты", L"Игра", L"Сердца и праздник", L"Символы"};
    return T(n[tab]);
}
static REAL emoPad() { return FS(8); }
static REAL emoCell() { return FS(38); }
static REAL emoTabsH() { return FS(42); }
static RectF emoGrid() { REAL p = emoPad(); return RectF(p, emoTabsH() + FS(26), EMO_COLS * emoCell(), EMO_ROWS * emoCell()); }
static RectF emoTabRect(int k) { REAL p = emoPad(), w = EMO_COLS * emoCell() / 6; return RectF(p + k * w, FS(6), w, emoTabsH() - FS(10)); }
static LRESULT CALLBACK emoProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    const Pal& P = pal();
    static std::vector<int> list;
    if (msg == WM_CREATE || list.empty()) list = emoTabList(g_emoTab);
    RectF gr = emoGrid();
    REAL ce = emoCell();
    int rowsAll = ((int)list.size() + EMO_COLS - 1) / EMO_COLS;
    REAL maxScroll = max(0.0f, rowsAll * ce - gr.Height);
    auto cell = [&](int i) { return RectF(gr.X + (i % EMO_COLS) * ce, gr.Y + (i / EMO_COLS) * ce - g_emoScroll, ce, ce); };
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC hdc = BeginPaint(w, &ps); RECT rc; GetClientRect(w, &rc);
        HDC mdc = CreateCompatibleDC(hdc); HBITMAP bmp = CreateCompatibleBitmap(hdc, rc.right, rc.bottom); HGDIOBJ old = SelectObject(mdc, bmp);
        {
            Graphics g(mdc); g.SetSmoothingMode(SmoothingModeAntiAlias); g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
            SolidBrush bg(P.card); g.FillRectangle(&bg, 0, 0, rc.right, rc.bottom);
            Pen bp(withA(P.border, 255), 1.0f); g.DrawRectangle(&bp, 0.5f, 0.5f, rc.right - 1.0f, rc.bottom - 1.0f);
            for (int k = 0; k < 6; ++k) {  // вкладки
                RectF t = emoTabRect(k);
                bool on = k == g_emoTab;
                if (on) fillRound(g, P.chip, t, FS(8));
                else if (k == g_emoTabHot) fillRound(g, withA(P.hover, 160), t, FS(8));
                REAL is = FS(20);
                emoTabIcon(g, k, RectF(t.X + (t.Width - is) / 2, t.Y + (t.Height - is) / 2, is, is), on ? FR_GOLD : k == g_emoTabHot ? P.text : P.muted);
                if (on) fillRound(g, FR_GOLD, RectF(t.X + t.Width / 2 - FS(9), t.GetBottom() + FS(1), FS(18), FS(2.5f)), FS(1.2f));
            }
            Pen ln(withA(P.text, 22), 1.0f); g.DrawLine(&ln, emoPad(), emoTabsH(), rc.right - emoPad(), emoTabsH());
            Font ft(g_ffSemi, FS(11), g_semiStyle, UnitPixel);
            drawTextIn(g, emoTabName(g_emoTab), &ft, P.muted, RectF(emoPad() + FS(4), emoTabsH() + FS(3), FS(240), FS(22)), 0);
            g.SetClip(gr);
            for (int i = 0; i < (int)list.size(); ++i) {
                RectF c = cell(i);
                if (c.GetBottom() < gr.Y || c.Y > gr.GetBottom()) continue;
                if (i == g_emoHot) fillRound(g, P.hover, RectF(c.X + FS(2), c.Y + FS(2), c.Width - FS(4), c.Height - FS(4)), FS(8));
                REAL es = FS(27);
                emoDraw(g, list[i], RectF(c.X + (c.Width - es) / 2, c.Y + (c.Height - es) / 2, es, es));
            }
            g.ResetClip();
            if (maxScroll > 0) {  // полоса прокрутки
                REAL th = max(FS(24), gr.Height * gr.Height / (rowsAll * ce)), ty = gr.Y + (gr.Height - th) * (g_emoScroll / maxScroll);
                fillRound(g, withA(P.text, 60), RectF(rc.right - FS(5), ty, FS(3), th), FS(1.5f));
            }
        }
        BitBlt(hdc, 0, 0, rc.right, rc.bottom, mdc, 0, 0, SRCCOPY); SelectObject(mdc, old); DeleteObject(bmp); DeleteDC(mdc); EndPaint(w, &ps);
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_MOUSEMOVE: {
        REAL x = (short)LOWORD(lp), y = (short)HIWORD(lp);
        int h = -1, th = -1;
        if (gr.Contains(x, y)) for (int i = 0; i < (int)list.size(); ++i) if (cell(i).Contains(x, y)) h = i;
        for (int k = 0; k < 6; ++k) if (emoTabRect(k).Contains(x, y)) th = k;
        if (h != g_emoHot || th != g_emoTabHot) { g_emoHot = h; g_emoTabHot = th; InvalidateRect(w, nullptr, FALSE); }
        TRACKMOUSEEVENT t = {sizeof(t), TME_LEAVE, w, 0}; TrackMouseEvent(&t);
        return 0;
    }
    case WM_MOUSELEAVE: g_emoHot = g_emoTabHot = -1; InvalidateRect(w, nullptr, FALSE); return 0;
    case WM_MOUSEWHEEL:
        g_emoScroll -= (REAL)GET_WHEEL_DELTA_WPARAM(wp) / WHEEL_DELTA * ce * 2;
        g_emoScroll = max(0.0f, min(g_emoScroll, maxScroll));
        g_emoHot = -1; InvalidateRect(w, nullptr, FALSE);
        return 0;
    case WM_LBUTTONDBLCLK:
    case WM_LBUTTONDOWN:
        if (g_emoTabHot >= 0) {
            if (g_emoTabHot != g_emoTab) { g_emoTab = g_emoTabHot; g_emoScroll = 0; list = emoTabList(g_emoTab); InvalidateRect(w, nullptr, FALSE); }
            return 0;
        }
        if (g_emoHot >= 0 && g_emoHot < (int)list.size()) {
            int e = list[g_emoHot];
            if (g_emoReactFn && g_emoReactMid) {  // режим реакции: ставим реакцию и закрываем панель
                auto fn = g_emoReactFn; long long mid = g_emoReactMid; std::wstring s = EMO[e].s;
                emoUsed(e); DestroyWindow(w); fn(mid, s); return 0;
            }
            if (g_emoEd && IsWindow(g_emoEd)) {
                SendMessageW(g_emoEd, EM_REPLACESEL, TRUE, (LPARAM)EMO[e].s);
                emoUsed(e);
                if (g_emoOwner) InvalidateRect(g_emoOwner, nullptr, FALSE);
            }
        }
        return 0;  // панель остаётся открытой: можно выбрать несколько подряд; закрывается кликом мимо, Esc или кнопкой смайлика
    case WM_TIMER:
        if (wp == 7 && g_emoHover) {  // режим наведения: закрыть, когда курсор ушёл с кнопки и с панели (с запасом на зазор между ними)
            POINT c; GetCursorPos(&c); RECT wr; GetWindowRect(w, &wr); RECT a = g_emoAnchorScr;
            int pad = (int)FS(8), m = (int)FS(16);
            bool in = (c.x >= wr.left - pad && c.x <= wr.right + pad && c.y >= wr.top - pad && c.y <= wr.bottom + pad) ||
                      (c.x >= a.left - m && c.x <= a.right + m && c.y >= a.top - m && c.y <= a.bottom + m);
            if (in) g_emoMiss = 0; else if (++g_emoMiss >= 2) DestroyWindow(w);
        }
        return 0;
    case WM_ACTIVATE: if (LOWORD(wp) == WA_INACTIVE && !g_emoHover) DestroyWindow(w); return 0;  // в режиме наведения активацией не управляем - закрывает таймер
    case WM_KEYDOWN: if (wp == VK_ESCAPE) DestroyWindow(w); return 0;
    case WM_DESTROY:
        g_gEmo = nullptr; g_emoHot = g_emoTabHot = -1; list.clear(); g_emoReactMid = 0;
        g_emoHover = false; g_emoMiss = 0; g_emoClosedAt = GetTickCount64();
        if (g_emoEd && IsWindow(g_emoEd)) SetFocus(g_emoEd);  // вернуть фокус полю (если выбирали смайлик кликом)
        if (g_emoOwner && IsWindow(g_emoOwner)) InvalidateRect(g_emoOwner, nullptr, FALSE);
        return 0;
    }
    return DefWindowProcW(w, msg, wp, lp);
}
static void gEmojiPanel(const RectF& anchor, HWND owner, HWND ed, long long reactMid, bool hover) {
    if (g_gEmo) { DestroyWindow(g_gEmo); return; }
    if (!owner) { owner = g_gw; ed = g_gEd; }
    g_emoOwner = owner; g_emoEd = ed; g_emoReactMid = reactMid; g_emoHover = hover; g_emoMiss = 0;
    { POINT a0 = {(LONG)anchor.X, (LONG)anchor.Y}, a1 = {(LONG)anchor.GetRight(), (LONG)anchor.GetBottom()}; ClientToScreen(owner, &a0); ClientToScreen(owner, &a1); g_emoAnchorScr = {a0.x, a0.y, a1.x, a1.y}; }
    static bool reg = false;
    if (!reg) {
        WNDCLASSEXW wc = {}; wc.cbSize = sizeof(wc); wc.lpfnWndProc = emoProc; wc.hInstance = g_inst; wc.hCursor = LoadCursorW(nullptr, IDC_HAND);
        wc.style = CS_DROPSHADOW | CS_DBLCLKS; wc.lpszClassName = L"LockstepEmoji_horr1zzon"; RegisterClassExW(&wc); reg = true;
    }
    g_emoScroll = 0;
    RectF gr = emoGrid();
    int cw = (int)(gr.GetRight() + emoPad()), ch = (int)(gr.GetBottom() + emoPad());
    POINT p = {(LONG)anchor.GetRight(), (LONG)anchor.Y};
    ClientToScreen(owner, &p);
    int px = p.x - cw, py = p.y - ch - (int)FS(6);
    RECT er;
    if (ed && GetWindowRect(ed, &er)) {  // не перекрывать поле ввода; с клампом по экрану
        MONITORINFO mi = {sizeof(mi)}; GetMonitorInfo(MonitorFromWindow(owner, MONITOR_DEFAULTTONEAREST), &mi);
        if (p.y >= er.bottom) {  // кнопка ниже поля (как в «О себе») - панель открывается вниз, под кнопкой
            py = p.y + (int)anchor.Height + (int)FS(6);
            if (py + ch > mi.rcWork.bottom) py = er.top - ch - (int)FS(6);  // снизу не влезло - над полем
        } else {  // кнопка у поля (чат, комментарии) - панель над полем, чтобы его не перекрыть
            py = er.top - ch - (int)FS(6);
            if (py < mi.rcWork.top) py = er.bottom + (int)FS(6);
        }
        if (py < mi.rcWork.top) py = mi.rcWork.top;
        if (py + ch > mi.rcWork.bottom) py = mi.rcWork.bottom - ch;
        if (px < mi.rcWork.left) px = mi.rcWork.left;
        if (px + cw > mi.rcWork.right) px = mi.rcWork.right - cw;
    }
    g_gEmo = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"LockstepEmoji_horr1zzon", L"", WS_POPUP, px, py, cw, ch, owner, nullptr, g_inst, nullptr);
    if (!g_gEmo) return;
    int corner = 2; DwmSetWindowAttribute(g_gEmo, 33, &corner, sizeof(corner));
    if (hover) { ShowWindow(g_gEmo, SW_SHOWNA); SetTimer(g_gEmo, 7, 50, nullptr); }  // по наведению: не красть фокус, закрывать по уходу мыши (таймер)
    else { ShowWindow(g_gEmo, SW_SHOW); SetForegroundWindow(g_gEmo); }
}
// открыть панель по наведению на кнопку смайликов (anchor - в клиентских координатах owner)
static void emoHoverEnter(HWND owner, HWND ed, const RectF& anchor) {
    if (g_gEmo) return;                                      // уже открыта
    if (GetTickCount64() - g_emoClosedAt < 140) return;      // только что закрылась - не дёргаем сразу
    gEmojiPanel(anchor, owner, ed, 0, true);
}
static bool g_tdEmoInit = (g_tdEmoPanel = [](const RectF& r, HWND o, HWND e) { gEmojiPanel(r, o, e); }, g_tdEmoIcon = gSmileIcon,
                           g_tdEmoAttach = emoEditAttach, true);  // смайлики в окне комментария
static void gAct(const GHit& h) {
    switch (h.act) {
    case GA_CLOSE:  // крестик окна (14.12): [Покинуть группу] [Свернуть], свой крестик - ничего
        if (!g_grp.in) { waClose(g_gw); return; }
        {
            bool lead = gIsLead();
            int c = appChoice(g_gw, T(L"Покинуть группу"), lead ? T(L"Вы лидер: лидером станет другой участник группы.\nПокинуть группу или свернуть окно? Открыть группу снова можно из списка друзей или меню в трее.")
                                                               : T(L"Покинуть группу или свернуть окно? Открыть группу снова можно из списка друзей или меню в трее."),
                              T(L"Покинуть группу"), true, T(L"Свернуть"));
            if (c == 1) { grpCall("{\"a\":\"leave\"}"); DestroyWindow(g_gw); }
            else if (c == 0) waClose(g_gw);  // окно закрывается, в группе остаёмся
        }
        return;
    case GA_LEAVE:
        if (!g_grp.in) { waClose(g_gw); return; }
        if (gConfirmLeave()) { grpCall("{\"a\":\"leave\"}"); DestroyWindow(g_gw); }
        return;
    case GA_DISBAND:
        if (appConfirm(g_gw, T(L"Расформировать группу"), T(L"Все участники будут удалены из группы, чат будет удалён. Продолжить?"), T(L"Расформировать"), true)) {
            grpCall("{\"a\":\"disband\"}"); DestroyWindow(g_gw);
        }
        return;
    case GA_MIN: waMin(g_gw); return;
    case GA_PIN: gPinSet(!g_gPin); return;
    case GA_SETTINGS: grpShowSettings(false); return;
    case GA_CODE: frCopyText(g_grp.code); gToast(T(L"Код группы скопирован")); return;
    case GA_SEND: gSendChat(); return;
    case GA_REPLY: g_gReply = _wtoi64(h.arg.c_str()); if (g_gEd) SetFocus(g_gEd); break;
    case GA_UNREPLY: g_gReply = 0; break;
    case GA_REACT: {
        size_t p = h.arg.find(L'|');
        if (p != std::wstring::npos) { emoUsedStr(h.arg.substr(p + 1)); grpCall("{\"a\":\"react\",\"id\":" + u8(h.arg.substr(0, p)) + ",\"e\":\"" + gJs(h.arg.substr(p + 1)) + "\"}"); }
        break;
    }
    case GA_INVITE: gInvToggle(true); return;
    case GA_INVCLOSE: gInvToggle(false); return;
    case GA_INVADD:
        g_gInvSent[h.arg] = GetTickCount64(); g_gInvUnsent.erase(h.arg);
        g_gInvPop[h.arg] = GetTickCount64(); g_gPopUntil = GetTickCount64() + G_POP_MS + 40;
        if (g_gw) SetTimer(g_gw, 3, 15, nullptr);
        grpCall("{\"a\":\"invite\",\"to\":\"" + u8(h.arg) + "\"}", T(L"Приглашение отправлено"));
        break;
    case GA_INVUN:
        g_gInvUnsent[h.arg] = GetTickCount64(); g_gInvSent.erase(h.arg);
        grpCall("{\"a\":\"uninvite\",\"to\":\"" + u8(h.arg) + "\"}", T(L"Приглашение отменено"));
        break;
    case GA_INVROW: return;
    case GA_READY: {
        if (GetTickCount64() - g_gShownAt < 1000) return;  // окно только что открылось под курсором - это не нажатие «Готов» (12.12)
        bool myRd = false;
        accLock(); for (auto& m : g_grp.mem) if (m.me) myRd = m.rd != 0; accUnlock();
        int want = myRd && !g_grp.ready ? 0 : 1;
        // нажатие видно сразу (14.12): своя галочка меняется до ответа сервера; сигналы, ушедшие раньше нажатия,
        // её не сбрасывают (g_grpRdPend в grpParse); сервер отказал - через 6 с покажется то, что на сервере
        accLock(); for (auto& m : g_grp.mem) if (m.me) m.rd = want; g_grpRdPend = want; g_grpRdPendAt = GetTickCount64(); accUnlock();
        InvalidateRect(g_gw, nullptr, FALSE);
        grpCall(std::string("{\"a\":\"ready\",\"v\":") + (want ? "1" : "0") + "}");
        if (g_gw) SetTimer(g_gw, 10, 2000, nullptr);  // дожимаем «Готов» до подтверждения сервера (на рваной сети запрос мог не дойти)
        break;
    }
    case GA_RCHECK: grpCall("{\"a\":\"rcheck\"}"); break;
    case GA_MEMBER: break;
    case GA_EMOJI: emoHoverEnter(g_gw, g_gEd, h.r); return;  // клик тоже открывает (панель и так открыта по наведению)
    case GA_CDM: case GA_CDP: {  // шаг: до 10 с - по 1, до 60 - по 5, дальше по 15
        int v; accLock(); v = g_grp.cd ? g_grp.cd : 10; accUnlock();
        int st = h.act == GA_CDP ? (v < 10 ? 1 : v < 60 ? 5 : 15) : (v <= 10 ? 1 : v <= 60 ? 5 : 15);
        cdSetLocal(v + (h.act == GA_CDP ? st : -st));
        return;
    }
    case GA_CDEDIT: gCdEdit(); return;
    case GA_CDGO: cdFlush(); cdStartStop(); break;
    }
    InvalidateRect(g_gw, nullptr, FALSE);
}
static void grpReactById(long long mid, const std::wstring& e) {  // поставить/снять реакцию (панель смайликов в режиме реакции зовёт эту функцию)
    emoUsedStr(e);
    grpCall("{\"a\":\"react\",\"id\":" + std::to_string(mid) + ",\"e\":\"" + gJs(e) + "\"}");
}
// меню по правой кнопке на сообщении группы: полоска реакций + пункты (как в личке)
static void gMsgMenu(long long mid) {
    if (mid <= 0) return;
    GMsg msg; bool found = false; bool canWrite; std::wstring me;
    accLock();
    for (auto& o : g_grpMsgs) if (o.id == mid) { msg = o; found = true; break; }
    canWrite = g_grp.in && (g_grp.chat || (g_grp.lead == g_grp.me && !g_grp.me.empty())); me = g_grp.me;
    accUnlock();
    if (!found || msg.sys || !g_grp.in) return;  // системные и неотправленные - без меню
    std::vector<std::wstring> quick;
    for (int i = 0; i < 8 && i < (int)(sizeof(G_EMOJI) / sizeof(G_EMOJI[0])); ++i) quick.push_back(G_EMOJI[i]);
    std::vector<PopItem> it;
    PopItem reply; reply.text = T(L"Ответить"); reply.icon = 0xE8CA; if (canWrite) it.push_back(reply);
    PopItem cp; cp.text = T(L"Копировать текст"); cp.icon = 0xE8C8; it.push_back(cp);
    int r = appReactMenu(g_gw, quick, it);
    if (r < 0) return;
    if (r < (int)quick.size()) { grpReactById(mid, quick[r]); return; }  // быстрый смайлик
    if (r == (int)quick.size()) {  // «ещё» - полная панель смайликов в режиме реакции
        POINT pt; GetCursorPos(&pt); ScreenToClient(g_gw, &pt);
        g_emoReactFn = grpReactById;  // панель зовёт реакцию группы, не лички
        gEmojiPanel(RectF((REAL)pt.x, (REAL)pt.y, FS(1), FS(1)), g_gw, nullptr, mid, false);
        return;
    }
    int idx = r - ((int)quick.size() + 1);
    if (idx < 0 || idx >= (int)it.size()) return;
    const std::wstring lab = it[idx].text;
    if (lab == reply.text) { g_gReply = mid; if (g_gEd) { SetFocus(g_gEd); } InvalidateRect(g_gw, nullptr, FALSE); }
    else if (lab == cp.text) frCopyText(msg.txt);
}
static LRESULT CALLBACK gwProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    const Pal& P = pal();
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC hdc = BeginPaint(w, &ps); RECT rc; GetClientRect(w, &rc);
        HDC mdc = CreateCompatibleDC(hdc); HBITMAP bmp = CreateCompatibleBitmap(hdc, rc.right, rc.bottom); HGDIOBJ old = SelectObject(mdc, bmp);
        g_dwDC = mdc; g_dwRc = rc;
        { Graphics g(mdc); g.SetSmoothingMode(SmoothingModeAntiAlias); g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit); gwPaint(w, g); }
        g_dwDC = nullptr;
        BitBlt(hdc, 0, 0, rc.right, rc.bottom, mdc, 0, 0, SRCCOPY); SelectObject(mdc, old); DeleteObject(bmp); DeleteDC(mdc); EndPaint(w, &ps);
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_CTLCOLOREDIT: {
        HDC dc = (HDC)wp;
        SetTextColor(dc, RGB(P.text.GetR(), P.text.GetG(), P.text.GetB()));
        SetBkColor(dc, RGB(P.chip.GetR(), P.chip.GetG(), P.chip.GetB()));
        return (LRESULT)g_gBrush;
    }
    case WM_APP + 71: gCdEditEnd(wp != 0); return 0;
    case WM_TIMER: if (wp == 2) { cdFlush(); return 0; }
    if (wp == 9) { if (!ssTick(g_gSS, 0.0f, max(0.0f, g_gTotal - g_gViewH))) KillTimer(w, 9); g_gScroll = g_gSS.cur; InvalidateRect(w, nullptr, FALSE); return 0; }  // плавный доезд чата
    if (wp == 7) { gPinTick(); return 0; }
    if (wp == 10) {  // «Готов» не подтверждён сервером - дожимаем; подтвердил или вышел предел (g_grpRdPend=-1 в grpParse) - стоп
        if (g_grpRdPend < 0) { KillTimer(w, 10); return 0; }
        grpCall(std::string("{\"a\":\"ready\",\"v\":") + (g_grpRdPend ? "1" : "0") + "}");
        return 0;
    }
    if (wp == 3) {  // переворот «Участники» <-> «Пригласить друга»
        if ((!g_gInvT || GetTickCount64() - g_gInvT >= G_FLIP_MS + 20) && GetTickCount64() > g_gPopUntil) KillTimer(w, 3);
        InvalidateRect(w, nullptr, FALSE);
        return 0;
    }
    {  // группа распалась или меня исключили: показать уведомление и закрыть окно через 3 с
        static ULONGLONG gone = 0;
        bool in; accLock(); in = g_grp.in; accUnlock();
        if (in) { g_gWasIn = true; gone = 0; }
        else if (g_gWasIn) {
            if (!gone) gone = GetTickCount64();
            else if (GetTickCount64() - gone > 3000) { gone = 0; DestroyWindow(w); return 0; }
        }
        if (GetForegroundWindow() == w) {  // окно группы открыто и в фокусе - чат живой, участники каждые 5 с
            g_grpFastUntil = max((ULONGLONG)g_grpFastUntil, GetTickCount64() + 3000);
            if (GetTickCount64() - g_grpFullAt > 5000) g_grpForceFull = true;
        }  // окно группы открыто и в фокусе - чат живой
        InvalidateRect(w, nullptr, FALSE);
        return 0;
    }
    case WM_ACTIVATE: if (LOWORD(wp) != WA_INACTIVE && g_grpUnread) { g_grpUnread = 0; gNotifSync(); gRepaintAll(); } break;
    case WM_MOUSEMOVE: {
        REAL x = (short)LOWORD(lp), y = (short)HIWORD(lp);
        int h = gHitAt(g_gHits, x, y);
        long long hm = 0;
        for (auto& t : g_gHits) if (t.act == GA_NONE && !t.arg.empty() && t.r.Contains(x, y)) hm = _wtoi64(t.arg.c_str());
        GHit nh = h >= 0 ? g_gHits[h] : GHit{RectF(), -1, L""};
        if (nh.act != g_gHotH.act || nh.arg != g_gHotH.arg || hm != g_gHoverMsg) { g_gHot = h; g_gHotH = nh; g_gHoverMsg = hm; InvalidateRect(w, nullptr, FALSE); }
        if (nh.act == GA_EMOJI) emoHoverEnter(g_gw, g_gEd, nh.r);  // панель смайликов по наведению
        SetCursor(LoadCursorW(nullptr, h >= 0 && nh.act > GA_NONE ? IDC_HAND : IDC_ARROW));  // 14.12: над кнопками (смайлики и др.) - рука
        TRACKMOUSEEVENT t = {sizeof(t), TME_LEAVE, w, 0}; TrackMouseEvent(&t);
        return 0;
    }
    case WM_SETCURSOR: if ((HWND)wp == w && LOWORD(lp) == HTCLIENT) return TRUE; break;  // курсор ставит WM_MOUSEMOVE; над полем ввода - его курсор
    case WM_MOUSELEAVE: g_gHot = -1; g_gHotH.act = -1; g_gHoverMsg = 0; InvalidateRect(w, nullptr, FALSE); return 0;
    case WM_MOUSEWHEEL: {
        if (g_gInvOpen) {  // колесо над списком друзей - прокрутка списка
            POINT pt = {(short)LOWORD(lp), (short)HIWORD(lp)}; ScreenToClient(w, &pt);
            if (g_gInvRect.Contains((REAL)pt.x, (REAL)pt.y)) {
                g_gInvScroll -= (REAL)GET_WHEEL_DELTA_WPARAM(wp) / WHEEL_DELTA * FS(60);
                g_gInvScroll = max(0.0f, min(g_gInvScroll, max(0.0f, g_gInvTotal - g_gInvViewH)));
                InvalidateRect(w, nullptr, FALSE);
                return 0;
            }
        }
        ssKick(w, g_gSS, 9, 0.0f, max(0.0f, g_gTotal - g_gViewH), (REAL)GET_WHEEL_DELTA_WPARAM(wp) / WHEEL_DELTA * FS(60));  // плавный доезд
        InvalidateRect(w, nullptr, FALSE);
        return 0;
    }
    case WM_LBUTTONDBLCLK:  // быстрые нажатия (+/-) Windows присылает двойным кликом - считать обычным
    case WM_LBUTTONDOWN: {
        if (g_gCdEd) { gCdEditEnd(true); }
        int h = gHitAt(g_gHits, (short)LOWORD(lp), (short)HIWORD(lp));
        if (h < 0 || g_gHits[h].act == GA_NONE || g_gHits[h].act == GA_MEMBER) {
            if (msg == WM_LBUTTONDBLCLK) return 0;
            if ((short)HIWORD(lp) < (int)FS(76)) { ReleaseCapture(); SendMessageW(w, WM_NCLBUTTONDOWN, HTCAPTION, 0); }
            return 0;
        }
        GHit hit = g_gHits[h];
        gAct(hit);
        return 0;
    }
    case WM_RBUTTONUP: {
        int h = gHitAt(g_gHits, (short)LOWORD(lp), (short)HIWORD(lp));
        if (h >= 0 && g_gHits[h].act == GA_MEMBER) { std::wstring id = g_gHits[h].arg; gMemberMenu(id); }
        else if (h >= 0 && g_gHits[h].act == GA_NONE && !g_gHits[h].arg.empty() && iswdigit(g_gHits[h].arg[0])) { gMsgMenu(_wtoi64(g_gHits[h].arg.c_str())); }  // ПКМ по сообщению - меню с реакциями
        else if (h >= 0 && g_gHits[h].act == GA_REACT) {  // ПКМ по чипу реакции - кто поставил и когда
            std::wstring a = g_gHits[h].arg; size_t bar = a.find(L'|'); if (bar != std::wstring::npos) {
                long long mid = _wtoi64(a.substr(0, bar).c_str()); std::wstring em = a.substr(bar + 1);
                RECT an{ (LONG)g_gHits[h].r.X, (LONG)g_gHits[h].r.Y, (LONG)g_gHits[h].r.GetRight(), (LONG)g_gHits[h].r.GetBottom() };
                POINT tl{ an.left, an.top }, br{ an.right, an.bottom }; ClientToScreen(w, &tl); ClientToScreen(w, &br); an = { tl.x, tl.y, br.x, br.y };
                reactWhoFetch(true, L"", mid, em, an, w);
            }
        }
        return 0;
    }
    case WM_RWHO_SHOW: reactWhoShow(w); return 0;  // список «кто поставил реакцию» готов - показать
    case WM_KEYDOWN: if (wp == VK_ESCAPE) { if (g_gInvOpen) gInvToggle(false); else ShowWindow(w, SW_MINIMIZE); } return 0;
    case WM_DESTROY: g_gPin = false; g_gPinT0 = 0; g_gw = g_gEd = g_gInvEd = nullptr; g_gReply = 0; g_gWasIn = false; g_gInvOpen = false; g_gInvT = 0; g_grpLayHs.clear(); g_grpLaySig = 0; return 0;
    }
    return DefWindowProcW(w, msg, wp, lp);
}
void grpShow() {
    g_gShownAt = GetTickCount64();
    if (g_gw) {
        ShowWindow(g_gw, SW_SHOWNORMAL);
        SetForegroundWindow(g_gw);
        return;
    }
    gEnsureGdi();
    g_gw = gMakeWnd(L"LockstepGroup_horr1zzon", gwProc, T(L"Lockstep - группа"), GW_W, GW_H, nullptr);
    if (!g_gw) return;
    g_gEd = gMakeEdit(g_gw, 300, gEdProc);
    emoEditAttach(g_gEd);
    g_gInvEd = gMakeEdit(g_gw, 24, gInvEdProc);
    SendMessageW(g_gInvEd, EM_SETCUEBANNER, TRUE, (LPARAM)T(L"Поиск по нику"));
    ShowWindow(g_gInvEd, SW_HIDE);
    {  // поле чата - шрифтом Segoe UI: Windows подставит смайлики (в шрифте программы их нет)
        static HFONT ef = CreateFontW(-(int)FS(15), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
        SendMessageW(g_gEd, WM_SETFONT, (WPARAM)ef, TRUE);
    }
    g_gScroll = 0; g_gSS.sync(0);
    g_grpUnread = 0; gNotifSync();
    SetTimer(g_gw, 1, 500, nullptr);
    waIn(g_gw);
    ShowWindow(g_gw, SW_SHOWNORMAL);
    SetForegroundWindow(g_gw);
    hbKick();
}
// вход в группу по коду (код видно в окне группы; лидер может дать его кому угодно, не только друзьям)
static void grpJoinByCode() {
    std::wstring code;
    g_tdOkText = L"Войти";
    bool ok = textDialog(g_frWnd, 1, T(L"Войти в группу по коду"), T(L"Код из 6 знаков есть в окне группы у её участников. По коду можно войти, даже если вы не в друзьях."),
                         nullptr, L"", 8, &code);
    g_tdOkText = nullptr;
    std::wstring c;
    for (wchar_t ch : code) if (iswalnum(ch)) c += towupper(ch);
    if (!ok || c.empty()) return;
    g_gOpenOnJoin = true;
    grpCall("{\"a\":\"join\",\"code\":\"" + u8(c) + "\"}");
}

// ПКМ по другу: пригласить в группу / запрет приглашать меня
static void grpFriendMenuItems(const FrRow& r, std::vector<PopItem>& items, std::vector<int>& codes) {
    bool in, inv, lead, member = false;
    accLock();
    in = g_grp.in; inv = g_grp.inv != 0; lead = g_grp.in && g_grp.lead == g_grp.me;
    for (auto& m : g_grp.mem) if (m.id == r.id) member = true;
    bool blocked = std::find(g_gno.ids.begin(), g_gno.ids.end(), r.id) != g_gno.ids.end();
    bool allowed = std::find(g_gno.allow.begin(), g_gno.allow.end(), r.id) != g_gno.allow.end();
    int all = g_gno.all;
    accUnlock();
    {   PopItem c; c.icon = 0xE8BD; c.text = T(L"Написать сообщение"); items.push_back(c); codes.push_back(10); }
    PopItem it;
    it.icon = 0xE8FA;
    // не в группе - пункт создаст группу и сразу пригласит друга
    std::wstring why = !r.st ? T(L"не в сети") : !in ? L"" : !lead && !inv ? T(L"приглашает только лидер") : member ? T(L"уже в группе") : L"";
    it.text = std::wstring(T(L"Пригласить в группу")) + (why.empty() ? L"" : L"  ·  " + why);
    it.disabled = !why.empty();
    items.push_back(it); codes.push_back(in ? 1 : 2);
    PopItem b;
    b.icon = 0xE8F8;
    if (all) b.text = allowed ? T(L"Запретить ему приглашать меня") : T(L"Разрешить ему приглашать меня");
    else b.text = blocked ? T(L"Разрешить ему приглашать меня") : T(L"Запретить ему приглашать меня");
    items.push_back(b); codes.push_back(all ? (allowed ? 3 : 4) : (blocked ? 5 : 6));
}
static void grpFriendMenuDo(const FrRow& r, int code) {
    if (code == 10) { dmOpen(r.id, r.nick); return; }
    if (code == 1) grpCall("{\"a\":\"invite\",\"to\":\"" + u8(r.id) + "\"}", T(L"Приглашение отправлено"));
    else if (code == 2) {  // группы нет: создать («Группа <мой ник>», до 16 символов) и пригласить
        std::wstring nm = std::wstring(T(L"Группа ")) + g_accNick;
        if (nm.size() > 16) nm = nm.substr(0, 16);
        while (!nm.empty() && nm.back() == L' ') nm.pop_back();
        std::string cb = "{\"a\":\"create\",\"name\":\"" + gJs(nm) + "\",\"inv\":0,\"chat\":1,\"ready\":0,\"max\":0}";
        std::string ib = "{\"a\":\"invite\",\"to\":\"" + u8(r.id) + "\"}";
        g_grpFastUntil = GetTickCount64() + 15000;
        g_grpForceFull = true;
        g_gOpenOnJoin = true;
        accPush([cb, ib]() {
            std::string out;
            int c1 = apiCall(L"POST", L"/a/grp", cb, &out);
            GRes* res = nullptr;
            if (c1 != 200) {  // ник с запрещенными знаками - простое название
                c1 = apiCall(L"POST", L"/a/grp", "{\"a\":\"create\",\"name\":\"Lockstep\",\"inv\":0,\"chat\":1,\"ready\":0,\"max\":0}", &out);
            }
            if (c1 == 200) {
                int c2 = apiCall(L"POST", L"/a/grp", ib, &out);
                JV j; bool p = jParseUtf8(out, j);
                res = new GRes;
                if (c2 == 200) { res->kind = 3; res->msg = T(L"Группа создана, приглашение отправлено"); }
                else { res->kind = 1; res->msg = p && !j[L"err"].str().empty() ? srvT(j[L"err"].str()) : T(L"Не удалось отправить приглашение"); }
            } else {
                JV j; bool p = jParseUtf8(out, j);
                res = new GRes; res->kind = 1; res->msg = c1 == 0 ? T(L"Нет связи с сервером") : p && !j[L"err"].str().empty() ? srvT(j[L"err"].str()) : T(L"Не удалось создать группу");
            }
            if (g_hwnd) PostMessageW(g_hwnd, WM_GRP_RESULT, 0, (LPARAM)res); else delete res;
            hbKick();
            accNotify();
        });
    }
    else if (code == 5 || code == 6) grpCall("{\"a\":\"noinv\",\"to\":\"" + u8(r.id) + "\",\"v\":" + (code == 6 ? "1" : "0") + "}", code == 6 ? T(L"Этот игрок больше не сможет приглашать вас в группы") : T(L"Этот игрок снова может приглашать вас в группы"));
    else if (code == 3 || code == 4) {  // запрет всем: правим список исключений
        std::vector<std::wstring> allow;
        accLock(); allow = g_gno.allow; accUnlock();
        if (code == 4) allow.push_back(r.id); else allow.erase(std::remove(allow.begin(), allow.end(), r.id), allow.end());
        std::string a = "[";
        for (size_t i = 0; i < allow.size(); ++i) a += (i ? ",\"" : "\"") + u8(allow[i]) + "\"";
        grpCall("{\"a\":\"noinv\",\"all\":1,\"allow\":" + a + "]}", T(L"Сохранено"));
    }
}
// сигнал пришел (главный поток): новые приглашения - окно; уведомления - у часов; непрочитанные - на кнопке друзей
static void grpViewKeep(bool in);
static void grpOnUpdate(int newMsgs) {
    std::vector<std::wstring> notes;
    std::vector<GInv> inv;
    bool in;
    accLock();
    notes.swap(g_grpNotes);
    inv = g_grpInv;
    in = g_grp.in;
    accUnlock();
    grpViewKeep(in);
    for (auto& n : notes) {  // окно группы открыто - сообщение в нём, иначе карточка справа снизу
        if (g_gw && IsWindowVisible(g_gw) && !IsIconic(g_gw)) gToast(n);
        else ntNote(n);
    }
    if (newMsgs > 0 && !grpChatActive()) {
        g_grpUnread += newMsgs; g_notifT0 = GetTickCount64(); gNotifSync();
        ntGroupMsg(newMsgs);  // окно группы закрыто, свёрнуто или под другим окном (15.12: раньше только закрыто/свёрнуто)
    }
    {   // упал участник группы (не я) - звук нока, один раз на падение
        static std::vector<std::wstring> downWas;
        std::vector<std::wstring> downNow;
        accLock();  // друзей сервер присылает в каждом сигнале, участников группы - реже: берём свежее из списка друзей
        if (g_grp.in) for (auto& m : g_grp.mem) {
            if (m.me) continue;
            bool dn = m.down != 0, sm = m.same != 0;
            for (auto& f : g_fr) if (f.id == m.id) { dn = f.down != 0; sm = f.same != 0; }  // свежее из списка друзей
            if (dn && sm) downNow.push_back(m.id);  // звук нока - только если участник в одном рейде со мной
        }
        accUnlock();
        for (auto& id : downNow) if (std::find(downWas.begin(), downWas.end(), id) == downWas.end()) { nSound(SN_KNOCK); break; }
        downWas.swap(downNow);
    }
    {   // лидер: держим серверный экран в соответствии со своим; при входе нового участника пересылаем, чтобы новичок сразу получил мой экран
        static size_t memWas = 0;
        bool lead; int srvView; size_t memN;
        accLock(); lead = g_grp.in && g_grp.lead == g_grp.me; srvView = g_grp.view; memN = g_grp.mem.size(); accUnlock();
        if (lead) {
            int myView = (g_cdFadeT0 ? g_cdFadeTo : g_cdShow) ? 1 : 0;
            bool grew = memN > memWas;  // кто-то вступил
            if (grew || (srvView != myView && g_cdLeadSync != myView)) {
                grpCall(std::string("{\"a\":\"view\",\"v\":") + (myView ? "1" : "0") + "}");
                g_cdLeadSync = myView;
                logLine(L"группа: лидер синхронизирует экран (%ls)%ls", myView ? L"отсчёт" : L"таймер", grew ? L" - новый участник" : L"");
            }
        } else g_cdLeadSync = -2;
        memWas = memN;
    }
    if (in && g_gOpenOnJoin) { g_gOpenOnJoin = false; grpShow(); }
    if (in && !g_grpAutoShown) { g_grpAutoShown = true; if (!g_gw) grpShow(); }  // перезапуск программы в группе - открыть окно группы один раз
    if (!in) g_grpAutoShown = false;                                             // вышел из группы - сбросить, чтобы при новом входе снова сработало
    if (g_giw && GetTickCount64() - g_grpFullAt > 5000) g_grpForceFull = true;  // окно приглашения открыто: отмену увидеть быстро
    if (g_giw) {  // приглашение отменили или оно истекло - окно закрыть
        bool still = false;
        for (auto& v : inv) if (v.gid == g_giCur.gid) still = true;
        if (!still) DestroyWindow(g_giw);
    }
    for (auto& v : inv) {
        std::wstring key = v.gid + L"|" + v.fromId + L"|" + std::to_wstring((long long)v.sexp);
        if (std::find(g_giSeen.begin(), g_giSeen.end(), key) == g_giSeen.end()) {  // новое приглашение - карточка справа снизу
            g_giSeen.push_back(key);
            ntInvite(v);
        }
    }
    gRepaintAll();
}

// ======================= обратный отсчёт на оверлее =======================
// Время - по сверенным часам (clockNow, мс от 1970): у всех участников цифры меняются одновременно.
// В группе: длительность (cd) и момент старта (cdAt) задает лидер, сервер назначает старт = нажатие + 0,8 с.
// Без группы: свой отсчёт, длительность - из config.ini ([overlay] cd, по умолчанию 10 с).
static double g_cdSoloAt = 0;      // свой старт (мс), 0 - не запущен
static int g_cdLastSec = -1;       // для сигналов на последних секундах
static double g_cdViewSeen = 0;    // уже примененное переключение экрана от лидера (viewAt)
static int cdSoloSec() { int v = cfg.cdSec; return v < 1 ? 1 : v > 600 ? 600 : v; }
static void cdApplySec() {  // настройки изменили число отсчёта: если лидер группы - подставить и синхронизировать всем
    bool in, lead; accLock(); in = g_grp.in; lead = in && g_grp.lead == g_grp.me; accUnlock();
    if (in && lead) { cdSetLocal(cfg.cdSec); cdFlush(); }
    renderOverlay();
}
// render = false: только запустить переход, отрисует вызывающий (нельзя рисовать изнутри отрисовки оверлея)
static bool cdSetView(bool v, bool render = true) {
    bool cur = g_cdFadeT0 ? g_cdFadeTo : g_cdShow;
    if (cur == v) return false;
    g_cdFadeTo = v;
    g_cdFadeT0 = GetTickCount64();
    if (render) renderOverlay();
    return true;
}
static void cdToggleView() {
    bool target = !(g_cdFadeT0 ? g_cdFadeTo : g_cdShow);
    bool in, lead;
    accLock(); in = g_grp.in; lead = in && g_grp.lead == g_grp.me; accUnlock();
    cdSetView(target);
    logLine(L"группа: экран у себя - %ls (%ls)", target ? L"отсчёт" : L"таймер", !in ? L"без группы" : lead ? L"лидер, отправляю всем" : L"не лидер, только у себя");
    if (in && lead) { grpCall(std::string("{\"a\":\"view\",\"v\":") + (target ? "1" : "0") + "}"); g_cdLeadSync = target ? 1 : 0; }  // у участников - через 1 с после анимации
}
static void cdStartStop() {
    bool in, lead; double at, sec;
    accLock(); in = g_grp.in; lead = in && g_grp.lead == g_grp.me; at = g_grp.cdAt; sec = g_grp.cd; accUnlock();
    double now = clockNow() * 1000.0;
    // старт с экрана таймера: сначала смена экрана, отсчёт - после конца анимации (13.12: раньше шёл во время «Наночастиц»,
    // и к концу анимации было уже не то число или 0). В группе участники меняют экран через 1 с после лидера - ждём и их
    bool toggle = !(g_cdFadeT0 ? g_cdFadeTo : g_cdShow);
    if (in && !lead) { if (toggle) cdToggleView(); flash(T(L"отсчёт запускает лидер группы"), 2000); return; }
    double animLeft = g_cdFadeT0 ? max(0.0, (double)CD_ANIM_MS - (double)(GetTickCount64() - g_cdFadeT0)) : 0;  // уже идёт смена экрана
    if (toggle) cdToggleView();
    if (in) {
        bool running = at > 0 && now < at + sec * 1000.0 + 500;
        int dl = toggle ? (int)(CD_ANIM_MS + 1000 + CD_ANIM_MS) : animLeft > 0 ? (int)(animLeft + 1000 + CD_ANIM_MS) : 0;
        grpCall(running ? std::string("{\"a\":\"cd\",\"cancel\":1}") : "{\"a\":\"cd\",\"start\":1,\"dl\":" + std::to_string(dl) + "}");
        return;
    }
    bool running = g_cdSoloAt > 0 && now < g_cdSoloAt + cdSoloSec() * 1000.0 + 500;
    g_cdSoloAt = running ? 0 : now + 300 + (toggle ? CD_ANIM_MS : animLeft);
    g_cdLastSec = -1;
    renderOverlay();
}
// Экран до вступления в группу (таймер или отсчёт) - в config.ini [overlay] pregrp; вышел, исключили или группу
// расформировали - вернуть его (12.12). Запоминаем только при входе, если записи ещё нет (перезапуск в группе её не портит)
static void grpViewKeep(bool in) {
    static int was = -1;
    if (was == (int)in) return;
    was = in;
    int saved = GetPrivateProfileIntW(L"overlay", L"pregrp", -1, g_cfgPath);
    if (in) {
        if (saved < 0) {
            bool cur = g_cdFadeT0 ? g_cdFadeTo : g_cdShow;
            WritePrivateProfileStringW(L"overlay", L"pregrp", cur ? L"1" : L"0", g_cfgPath);
            logLine(L"группа: до вступления был экран %ls", cur ? L"отсчёт" : L"таймер");
        }
    } else if (saved >= 0) {
        WritePrivateProfileStringW(L"overlay", L"pregrp", nullptr, g_cfgPath);
        if (cdSetView(saved != 0)) logLine(L"группа: вне группы - экран снова %ls", saved ? L"отсчёт" : L"таймер");
    }
}
// лидер переключил экран - у меня тоже, когда наступит назначенный момент (таймер кадров, 10 мс).
// true - переход начат, нужно перерисовать оверлей. Лидер свой экран уже сменил сам: его эхо с сервера не применяем,
// иначе при двух быстрых нажатиях промежуточное состояние с сервера возвращало экран назад (12.12)
static bool cdFollowLeader() {
    bool in, lead; double va; int v;
    accLock(); in = g_grp.in; lead = in && g_grp.lead == g_grp.me; va = g_grp.viewAt; v = g_grp.view; accUnlock();
    if (in) grpViewKeep(true);  // сначала запомнить свой экран до группы, потом уже следовать за лидером
    if (!in) { g_cdViewSeen = 0; return false; }  // вне группы - сброс, чтобы следующий вход применил экран лидера сразу
    if (va <= 0 || va == g_cdViewSeen) return false;
    if (lead) { g_cdViewSeen = va; return false; }
    bool firstTime = g_cdViewSeen == 0;  // только что вступил - применяем экран лидера сразу (ожидание момента нужно лишь для синхронной анимации у остальных)
    if (!firstTime && clockNow() * 1000.0 < va) return false;
    g_cdViewSeen = va;
    bool ch = cdSetView(v != 0, false);
    logLine(L"группа: лидер переключил экран - %ls (%ls, опоздание %.0f мс)", v ? L"отсчёт" : L"таймер", ch ? L"меняю" : L"уже так", clockNow() * 1000.0 - va);
    return ch;
}
static void cdPaintBody(Graphics& g, REAL hy, ULONGLONG nowT, bool compact) {
    const Pal& P = pal();
    // оформление: раздел «Обратный отсчёт» во «Внешнем виде»; не настроенное - как у таймера
    auto fontOf = [](int e) { int t = elTwin(e); return lookIsDefault(e) && t >= 0 && t < E_TEXT_COUNT ? oFont[t] : oFont[e]; };
    Font* fDig = fontOf(E_CD_DIGITS);
    Font* fTen = fontOf(E_CD_TENTHS);
    static Font* cellFor = nullptr;
    static REAL cell = 0;
    if (cellFor != fDig) {  // ширина ячейки цифры - по самой широкой, чтобы цифры не прыгали
        cellFor = fDig; cell = 0;
        for (wchar_t ch = L'0'; ch <= L'9'; ++ch) { wchar_t c2[2] = {ch, 0}; cell = max(cell, textW(g, c2, fDig)); }
    }
    GState G; bool in;
    accLock(); in = g_grp.in; if (in) G = g_grp; accUnlock();
    int sec = in ? max(1, G.cd ? G.cd : 10) : cdSoloSec();
    double at = in ? G.cdAt : g_cdSoloAt;
    double now = clockNow() * 1000.0;
    double left = at > 0 ? at + sec * 1000.0 - now : sec * 1000.0;  // мс до конца
    bool waiting = at > 0 && now < at;                                // назначен, еще не начался
    bool running = at > 0 && now >= at && left > 0;
    bool done = at > 0 && left <= 0 && left > -4000;                  // 4 с после конца - зеленый «0»
    if (at > 0 && left <= -4000) { if (!in) g_cdSoloAt = 0; left = sec * 1000.0; }
    // цифры: секунды и десятые (как у таймера), больше 99 с - минуты:секунды
    double show = running ? left / 1000.0 : done ? 0 : sec;
    int whole = (int)ceil(show - 1e-6);
    if (running) whole = (int)(show);
    int tenth = running ? min(9, (int)((show - (int)show) * 10.0)) : 0;
    Color cGo = lookColor(E_CD_GO), cWarn = lookColor(E_CD_WARN), cDig = lookColor(E_CD_DIGITS);
    Color dc = done ? cGo : running && show <= 5.0 ? cWarn : running ? cDig : withA(cDig, 150);
    // сигналы: 3 коротких на последних секундах и длинный на нуле
    int curSec = running ? (int)ceil(show) : done ? 0 : -1;
    if (curSec != g_cdLastSec) {
        if (cfg.sound && g_cdLastSec > 0 && curSec >= 1 && curSec <= 3) playTick(false);
        if (cfg.sound && g_cdLastSec > 0 && curSec == 0) playTick(true);
        if (curSec == 0 && g_cdLastSec > 0 && cfg.flashGo) g_goFlashStart = nowT;
        g_cdLastSec = curSec;
    }
    wchar_t ds[16], ts[4];
    if (whole >= 100) swprintf(ds, 16, L"%d:%02d", whole / 60, whole % 60); else swprintf(ds, 16, L"%02d", whole);
    swprintf(ts, 4, L".%d", tenth);
    REAL dw = 0;
    for (wchar_t* p = ds; *p; ++p) dw += *p == L':' ? textW(g, L":", fDig) : cell;
    REAL tenW = textW(g, ts, fTen), gap = X(3);
    REAL fr = running ? (REAL)(left / (sec * 1000.0)) : done ? 0 : 1;
    if (compact) {  // компактный вид (12.12, раньше в нём отсчёта не было - у участников «с таймера на таймер»): цифры слева, справа кольцо
        REAL xc = max(X(12), (W - X(54) - (dw + gap + tenW)) / 2), bl = X(42);
        for (wchar_t* p = ds; *p; ++p) {
            wchar_t ch[2] = {*p, 0};
            REAL cl2 = *p == L':' ? textW(g, L":", fDig) : cell;
            drawTextBaseline(g, ch, fDig, dc, xc + (cl2 - textW(g, ch, fDig)) / 2, bl);
            xc += cl2;
        }
        Color cTen = lookColor(E_CD_TENTHS);
        drawTextBaseline(g, ts, fTen, withA(cTen, (BYTE)(cTen.GetA() * (running ? 1.0f : 0.47f))), xc + X(2), bl);
        REAL rr = X(15), cx = W - X(27), cy = H / 2.0f, pw = X(3);
        Pen tp(lookColor(E_CD_TRACK), pw);
        g.DrawEllipse(&tp, cx - rr, cy - rr, rr * 2, rr * 2);
        Pen fp(done ? cGo : running && show <= 5 ? cWarn : lookColor(E_CD_BAR), pw);
        fp.SetStartCap(LineCapRound);
        fp.SetEndCap(LineCapRound);
        if (fr > 0.003f) g.DrawArc(&fp, cx - rr, cy - rr, rr * 2, rr * 2, -90.0f, (REAL)(360.0 * fr));
        Font df(g_ffSemi, X(10), g_semiStyle, UnitPixel);
        const wchar_t* mid = waiting ? L"..." : done ? L"GO" : L"";
        if (mid[0] && !goFlashActive(nowT)) drawTextIn(g, mid, &df, done ? cGo : lookColor(E_CD_TENTHS), RectF(cx - rr, cy - rr, rr * 2, rr * 2), 1);
        if (waiting || running || done || g_cdFadeT0) g_animActive = true;
        return;
    }
    REAL x0 = (W - (dw + gap + tenW)) / 2, baseline = X(80) + hy, x = x0;
    if (!goFlashActive(nowT)) {  // во время вспышки «GO» число отсчёта прячем - показывается только «GO» по центру
        for (wchar_t* p = ds; *p; ++p) {
            wchar_t ch[2] = {*p, 0};
            REAL cl2 = *p == L':' ? textW(g, L":", fDig) : cell;
            REAL cw = textW(g, ch, fDig);
            drawTextBaseline(g, ch, fDig, dc, x + (cl2 - cw) / 2, baseline);
            x += cl2;
        }
        Color cTen = lookColor(E_CD_TENTHS);
        drawTextBaseline(g, ts, fTen, withA(cTen, (BYTE)(cTen.GetA() * (running ? 1.0f : 0.47f))), x + gap, baseline);
    }
    // полоса: сколько осталось
    RectF track(X(20), X(88) + hy, W - X(40), X(4));
    fillRound(g, lookColor(E_CD_TRACK), track, track.Height / 2);
    if (fr > 0.003f) fillRound(g, done ? cGo : running && show <= 5 ? cWarn : lookColor(E_CD_BAR), RectF(track.X, track.Y, track.Width * fr, track.Height), track.Height / 2);
    // нижняя строка: кто ведет и что нажать
    wchar_t st[160];
    Color sc = P.muted;
    wchar_t hk[64] = L"";
    if (g_act[A_CDSTART].vk) hotkeyName(g_act[A_CDSTART].mods, g_act[A_CDSTART].vk, hk, 64);
    if (in) {
        std::wstring ln;
        for (auto& m : G.mem) if (m.ld) ln = m.nick;
        bool lead = G.lead == G.me;
        if (waiting) { swprintf(st, 160, T(L"Запуск...")); sc = P.accent; }
        else if (running) swprintf(st, 160, T(L"Отсчёт группы · %ls"), ln.c_str());
        else if (done) { swprintf(st, 160, T(L"Старт!")); sc = cGo; }
        else if (lead) swprintf(st, 160, hk[0] ? T(L"Вы лидер · %ls - старт") : T(L"Вы лидер · старт в окне группы"), hk);
        else swprintf(st, 160, T(L"Ждём старта от лидера · %ls"), ln.c_str());
    } else {
        if (waiting) { swprintf(st, 160, T(L"Запуск...")); sc = P.accent; }
        else if (running) swprintf(st, 160, T(L"Обратный отсчёт · %d с"), sec);
        else if (done) { swprintf(st, 160, T(L"Старт!")); sc = cGo; }
        else swprintf(st, 160, hk[0] ? T(L"Обратный отсчёт · %ls - старт") : T(L"Обратный отсчёт"), hk);
    }
    REAL pillY = track.GetBottom() + X(8);
    if (g_look[E_CD_STATUS].hasColor) sc = lookColor(E_CD_STATUS);  // свой цвет строки - вместо цвета по смыслу
    drawTextFit(g, st, oFont[E_CD_STATUS], sc, RectF(X(14), pillY, W - X(28), X(16)), 1);
    if (waiting || running || done || g_cdFadeT0) g_animActive = true;  // перерисовка каждый кадр, пока идет
}
