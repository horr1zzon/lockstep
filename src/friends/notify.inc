// ===== Уведомления справа снизу =====
// Карточки в стиле окна обновления (utShow): приглашение в группу, личное сообщение, заявка в друзья,
// сообщение в чате группы, системные события группы. Фокус у игры не забирают.
// Не больше 3 карточек сразу: новые встают сверху, остальные ждут очереди («ещё N» на верхней).
// В рейде карточки не появляются: ждут выхода. В режиме «Не беспокоить» не появляются совсем
// (приглашение при этом всё равно видно в списке друзей и в чате).

enum { NT_INVITE = 1, NT_DM, NT_FRIEND, NT_GROUP, NT_NOTE, NT_AWARD };
struct NToast {
    int kind = 0;
    std::wstring key, title, text, hint, av, nick, peer;  // peer - id друга (личка); hint - подчёркнутая строка под текстом
    int h = 86;                   // высота карточки (96 dpi)
    GInv inv;
    int n = 1;                    // сколько событий объединено (сообщения от одного человека)
    ULONGLONG t0 = 0, closeT = 0, life = 9000;
    HWND w = nullptr;
    int hot = -1;                 // 0 - карточка, 1 - крестик
    REAL y = -1;                  // текущая высота окна на экране (для плавного сдвига)
    bool placed = false;          // окно стоит на месте, анимация закончилась
    int qShown = -1;              // «ещё N», нарисованное в прошлый раз
};
static std::vector<NToast*> g_nt;   // на экране: [0] - нижняя (самая старая)
static std::vector<NToast*> g_ntQ;  // ждут показа
static const int NT_W = 360, NT_GAP = 10, NT_MAX = 3;
static float g_ntK = 1;
static void ntTick();
static HWND utWnd();  // окно обновления (tray_main.inc): карточки встают выше него

static bool ntInRaid() { return g_gameOn && !g_inMenu && g_raidHash[0]; }
static bool ntInvAlive(const NToast* t) {  // приглашение ещё действует (не отменили и не истекло)
    if (t->kind != NT_INVITE) return true;
    if ((double)GetTickCount64() >= t->inv.exp) return false;
    bool alive = false;
    accLock(); for (auto& v : g_grpInv) if (v.gid == t->inv.gid) alive = true; accUnlock();
    return alive;
}
static void ntClose(NToast* t) { if (t->w && !t->closeT) t->closeT = GetTickCount64(); }
// кнопки приглашения в группу: 0 - «Принять», 1 - «Отклонить» (в пикселях окна карточки)
static RectF ntInvBtn(const NToast* t, int i) {
    REAL k = g_ntK, W = NT_W * k, H = t->h * k, bw = (W - 70 * k - 16 * k - 8 * k) / 2, by = H - 14 * k - 30 * k;
    return RectF(70 * k + i * (bw + 8 * k), by, bw, 30 * k);
}
// «Ответить» у сообщений (личка, чат группы; 14.12): справа внизу, открывает чат с курсором в поле ввода
static bool ntHasReply(const NToast* t) { return t->kind == NT_DM || t->kind == NT_GROUP; }
static RectF ntReplyBtn(const NToast* t) {
    REAL k = g_ntK, W = NT_W * k, H = t->h * k, bw = 112 * k;
    return RectF(W - 14 * k - bw, H - 12 * k - 28 * k, bw, 28 * k);
}
static void ntReply(const NToast& c) {
    if (c.kind == NT_DM) { dmOpen(c.peer, c.nick); if (g_dwEd) SetFocus(g_dwEd); return; }
    bool in; accLock(); in = g_grp.in; accUnlock();
    if (!in) { showFriends(); return; }
    grpShow();
    if (g_gEd) SetFocus(g_gEd);
}
static bool ntHasEmo(const std::wstring& t) {  // есть ли в тексте наши смайлики
    for (size_t i = 0; i < t.size();) { size_t l = 0; if (emoMatch(t.c_str() + i, t.size() - i, &l) >= 0) return true; ++i; }
    return false;
}
// превью с нашими смайликами в одну строку (GDI+), обрезается по ширине с «…»
static void ntInline(Graphics& g, const std::wstring& t, Font& f, const Color& col, REAL x, REAL y, REAL maxW, REAL emoPx) {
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
        else {  // кусок не влезает - рисуем с многоточием и выходим
            StringFormat se; se.SetTrimming(StringTrimmingEllipsisCharacter); se.SetFormatFlags(StringFormatFlagsNoWrap);
            g.DrawString(run.c_str(), -1, &f, RectF(x, y, right - x, lh + 2), &se, &br);
            break;
        }
    }
}
static void ntPaint(NToast* t, Graphics& g) {
    REAL k = g_ntK, W = NT_W * k, H = t->h * k;
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
    bool gold = t->kind == NT_INVITE || t->kind == NT_AWARD;
    Color acc = t->kind == NT_AWARD ? Color(255, 196, 120, 255) : gold ? Color(255, 255, 196, 46) : Color(255, 77, 163, 255);
    SolidBrush bg(Color(255, 15, 19, 27)); g.FillRectangle(&bg, 0.0f, 0.0f, W, H);
    {   // мягкое сияние слева сверху
        GraphicsPath gp; gp.AddEllipse(-W * 0.3f, -H * 0.9f, W * 0.9f, H * 1.6f);
        PathGradientBrush pg(&gp); Color c0(gold ? 38 : 30, acc.GetR(), acc.GetG(), acc.GetB()), c1(0, acc.GetR(), acc.GetG(), acc.GetB()); int n = 1;
        pg.SetCenterColor(c0); pg.SetSurroundColors(&c1, &n); g.FillPath(&pg, &gp);
    }
    if (t->hot == 0) { SolidBrush hb(Color(14, 255, 255, 255)); g.FillRectangle(&hb, 0.0f, 0.0f, W, H); }
    if (t->kind == NT_AWARD) {  // новая награда - переливающаяся рамка (единый фирменный перелив)
        REAL bw = 2.0f * k;
        shimmerBand(g, 0, 0, W, bw, 0); shimmerBand(g, 0, H - bw, W, bw, 0);
        shimmerBand(g, 0, 0, bw, H, 0); shimmerBand(g, W - bw, 0, bw, H, 0);
    } else {
        Pen bp(Color(90, acc.GetR(), acc.GetG(), acc.GetB()), 1.0f); g.DrawRectangle(&bp, 0.5f, 0.5f, W - 1, H - 1);
        SolidBrush sb(acc); g.FillRectangle(&sb, 0.0f, 0.0f, 3.5f * k, H);
    }
    RectF av(18 * k, 18 * k, 40 * k, 40 * k);
    if (t->kind == NT_AWARD) {  // значок (если есть картинка) или логотип
        RectF ar(14 * k, 14 * k, 48 * k, 48 * k);
        if (bdKnown(t->peer)) bdDraw(g, t->peer, ar);
        else if (g_logo) g.DrawImage(g_logo, av, 0, 0, (REAL)LOGO_SRC, (REAL)LOGO_SRC, UnitPixel);
    } else if (t->kind == NT_GROUP) {  // чат группы: значок группы, а не аватарка (сразу видно, что это группа)
        SolidBrush cb(Color(70, acc.GetR(), acc.GetG(), acc.GetB())); g.FillEllipse(&cb, av);
        Pen cp(Color(150, acc.GetR(), acc.GetG(), acc.GetB()), 1.2f * k); g.DrawEllipse(&cp, av);
        if (g_ffIcon) { Font fi(g_ffIcon, 18 * k, FontStyleRegular, UnitPixel); wchar_t gi[2] = {0xE716, 0}; drawTextIn(g, gi, &fi, Color(255, 236, 240, 247), av, 1); }
    } else if (t->kind == NT_NOTE || (t->av.empty() && t->nick.empty())) {
        if (g_logo) g.DrawImage(g_logo, av, 0, 0, (REAL)LOGO_SRC, (REAL)LOGO_SRC, UnitPixel);
    } else drawAvatar(g, t->av, t->nick, av, 20 * k);
    Font ft(g_ffSemi, 14 * k, g_semiStyle, UnitPixel), fs(g_ffUI, 12.5f * k, FontStyleRegular, UnitPixel), fm(g_ffUI, 11 * k, FontStyleRegular, UnitPixel);
    std::wstring title = t->title;
    if (t->n > 1) title += L"  ·  " + std::to_wstring(t->n);
    REAL tx = 70 * k, tw = W - tx - 34 * k;
    if (!g_nt.empty() && g_nt.back() == t && !g_ntQ.empty()) {  // верхняя карточка: сколько ещё ждёт (в строке заголовка, у крестика)
        wchar_t b[32]; swprintf(b, 32, T(L"ещё %d"), (int)g_ntQ.size());
        REAL lw = 64 * k;
        drawTextIn(g, b, &fm, Color(200, 141, 151, 168), RectF(W - 34 * k - lw, 14 * k, lw, 20 * k), 2);
        tw -= lw;
    }
    drawTextIn(g, title.c_str(), &ft, Color(255, 236, 240, 247), RectF(tx, 14 * k, tw, 20 * k), 0);
    {   // текст
        StringFormat sf; sf.SetTrimming(StringTrimmingEllipsisWord);
        Color tc(255, 160, 170, 186);
        RectF tr(tx, 36 * k, W - tx - 16 * k, 34 * k);
        int lines = 1;
        if (ntHasEmo(t->text)) ntInline(g, t->text, fs, tc, tx, 36 * k, tr.Width, 16 * k);  // с нашими смайликами - одна строка
        else {
            SolidBrush tb(tc);
            g.DrawString(t->text.c_str(), -1, &fs, tr, &sf, &tb);
            SizeF sz; INT chars = 0, ln = 1;  // сколько строк занял текст (1 или 2)
            g.MeasureString(t->text.c_str(), -1, &fs, SizeF(tr.Width, 1000 * k), &sf, &sz, &chars, &ln);
            lines = max(1, min(2, (int)ln));
        }
        if (!t->hint.empty()) {  // подсказка под текстом, подчёркнутая
            Font fu(g_ffUI, 12.5f * k, FontStyleUnderline, UnitPixel);
            SolidBrush hb(Color(255, 236, 240, 247));
            g.DrawString(t->hint.c_str(), -1, &fu, PointF(tx, 36 * k + lines * fs.GetHeight(&g) + 3 * k), &hb);
        }
    }
    {   // крестик
        RectF x(W - 30 * k, 8 * k, 22 * k, 22 * k);
        if (t->hot == 1) fillRound(g, Color(40, 255, 255, 255), x, 6 * k);
        Pen xp(Color(t->hot == 1 ? 255 : 150, 200, 208, 222), 1.4f * k);
        REAL c = x.X + x.Width / 2, m = x.Y + x.Height / 2, d = 4.5f * k;
        g.DrawLine(&xp, c - d, m - d, c + d, m + d); g.DrawLine(&xp, c - d, m + d, c + d, m - d);
    }
    if (t->kind == NT_INVITE) {  // [Принять] [Отклонить]
        Font fb(g_ffSemi, 12.5f * k, g_semiStyle, UnitPixel);
        for (int i = 0; i < 2; ++i) {
            RectF b = ntInvBtn(t, i);
            Color tc = goldBtnClassic(g, b, 7 * k, i == 0 ? 1 : 2, t->hot == 2 + i ? 1.0f : 0.0f);
            drawTextIn(g, i == 0 ? T(L"Принять") : T(L"Отклонить"), &fb, tc, b, 1);
        }
    }
    if (ntHasReply(t)) {  // [↩ Ответить]
        RectF b = ntReplyBtn(t);
        bool hh = t->hot == 4;
        fillRound(g, hh ? Color(255, 64, 136, 248) : Color(60, 77, 163, 255), b, 7 * k);
        strokeRound(g, hh ? Color(255, 120, 176, 255) : Color(120, 77, 163, 255), 1.0f, b, 7 * k);
        Font fb(g_ffSemi, 12.5f * k, g_semiStyle, UnitPixel);
        std::wstring lab = t->kind == NT_GROUP ? T(L"Открыть") : T(L"Ответить");
        drawTextIn(g, lab.c_str(), &fb, Color(255, 236, 240, 247), b, 1);
    }
    if (t->kind == NT_INVITE) {  // полоса: сколько осталось до конца приглашения (5 мин)
        double left = t->inv.exp - (double)GetTickCount64();
        REAL f = (REAL)max(0.0, min(1.0, left / 300000.0));
        SolidBrush tr(Color(40, 255, 255, 255)); g.FillRectangle(&tr, 3.5f * k, H - 3 * k, W - 3.5f * k, 3 * k);
        SolidBrush fb(acc); g.FillRectangle(&fb, 3.5f * k, H - 3 * k, (W - 3.5f * k) * f, 3 * k);
    }
}
static void ntOpen(NToast* t) {  // нажатие на карточку
    NToast c = *t;
    ntClose(t);
    switch (c.kind) {
    case NT_INVITE: if (ntInvAlive(&c)) grpShowInvite(c.inv); else showFriends(); break;
    case NT_DM: dmOpen(c.peer, c.nick); break;
    case NT_FRIEND: showFriends(); break;
    case NT_AWARD: awwShow(); break;
    case NT_GROUP: case NT_NOTE: { bool in; accLock(); in = g_grp.in; accUnlock(); if (in) grpShow(); else showFriends(); break; }
    }
}
static bool ntLayout() {  // куда встать каждой карточке: снизу вверх, выше окна обновления; true - ещё идёт анимация
    RECT wa; HMONITOR mon = MonitorFromWindow(g_hwnd ? g_hwnd : GetDesktopWindow(), MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi = {sizeof(mi)}; GetMonitorInfoW(mon, &mi); wa = mi.rcWork;
    REAL k = g_ntK, base = (REAL)wa.bottom - 16 * k;
    if (HWND ut = utWnd()) { RECT r; GetWindowRect(ut, &r); base = (REAL)r.top - NT_GAP * k; }
    ULONGLONG now = GetTickCount64();
    bool anim = false;
    REAL top = base;
    for (size_t i = 0; i < g_nt.size(); ++i) {
        NToast* t = g_nt[i];
        if (!t->w) continue;
        top -= t->h * k;
        REAL to = top;
        top -= NT_GAP * k;
        if (t->y < 0) t->y = to;
        t->y += (to - t->y) * 0.25f;
        if (fabs(to - t->y) < 0.6f) t->y = to;
        double a = t->closeT ? 1.0 - min(1.0, (now - t->closeT) / 220.0) : min(1.0, (now - t->t0) / 320.0);
        double e = 1 - pow(1 - a, 3);
        int x = wa.right - (int)(NT_W * k) - (int)(16 * k) + (int)((1 - e) * 46 * k);
        bool moving = t->y != to || a < 1.0 || t->closeT;
        if (moving || !t->placed) {  // окно двигаем только пока идёт анимация
            SetWindowPos(t->w, HWND_TOPMOST, x, (int)t->y, (int)(NT_W * k), (int)(t->h * k), SWP_NOACTIVATE);
            SetLayeredWindowAttributes(t->w, 0, (BYTE)(250 * e), LWA_ALPHA);
            t->placed = !moving;
        }
        anim = anim || moving;
    }
    return anim;
}
static LRESULT CALLBACK ntProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    NToast* t = (NToast*)GetWindowLongPtrW(w, GWLP_USERDATA);
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC hdc = BeginPaint(w, &ps); RECT rc; GetClientRect(w, &rc);
        HDC mdc = CreateCompatibleDC(hdc); HBITMAP bmp = CreateCompatibleBitmap(hdc, rc.right, rc.bottom); HGDIOBJ old = SelectObject(mdc, bmp);
        if (t) { Graphics g(mdc); ntPaint(t, g); }
        BitBlt(hdc, 0, 0, rc.right, rc.bottom, mdc, 0, 0, SRCCOPY); SelectObject(mdc, old); DeleteObject(bmp); DeleteDC(mdc); EndPaint(w, &ps);
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_MOUSEMOVE: {
        if (!t) return 0;
        REAL x = (short)LOWORD(lp), y = (short)HIWORD(lp), k = g_ntK;
        int h = (x >= NT_W * k - 30 * k && y <= 30 * k) ? 1 : 0;
        if (t->kind == NT_INVITE) for (int i = 0; i < 2; ++i) if (ntInvBtn(t, i).Contains(x, y)) h = 2 + i;
        if (ntHasReply(t) && ntReplyBtn(t).Contains(x, y)) h = 4;
        if (h != t->hot) { t->hot = h; InvalidateRect(w, nullptr, FALSE); }
        TRACKMOUSEEVENT tm = {sizeof(tm), TME_LEAVE, w, 0}; TrackMouseEvent(&tm);
        return 0;
    }
    case WM_SETCURSOR: SetCursor(LoadCursorW(nullptr, IDC_HAND)); return TRUE;
    case WM_MOUSELEAVE: if (t) { t->hot = -1; InvalidateRect(w, nullptr, FALSE); } return 0;
    case WM_LBUTTONUP:
        if (!t) return 0;
        if (t->hot == 1) ntClose(t);
        else if (t->hot == 4 && ntHasReply(t)) { NToast c = *t; ntClose(t); ntReply(c); }
        else if (t->kind == NT_INVITE && (t->hot == 2 || t->hot == 3)) {  // ответ прямо с карточки
            GInv v = t->inv;
            bool ok = t->hot == 2, alive = ntInvAlive(t), in;
            ntClose(t);
            accLock(); in = g_grp.in; accUnlock();
            if (!alive) showFriends();
            else if (ok && in) grpShowInvite(v);  // уже в группе: окно приглашения спросит про выход из текущей
            else { if (ok) g_gOpenOnJoin = true; grpCall("{\"a\":\"answer\",\"gid\":\"" + u8(v.gid) + "\",\"ok\":" + (ok ? "1" : "0") + "}"); }
        } else ntOpen(t);
        return 0;
    case WM_RBUTTONUP: if (t) ntClose(t); return 0;
    }
    return DefWindowProcW(w, msg, wp, lp);
}
static void ntCreate(NToast* t) {
    static bool reg = false;
    if (!reg) {
        WNDCLASSEXW wc = {}; wc.cbSize = sizeof(wc); wc.lpfnWndProc = ntProc; wc.hInstance = g_inst; wc.hCursor = LoadCursorW(nullptr, IDC_HAND);
        wc.style = CS_DROPSHADOW; wc.lpszClassName = L"LockstepNote_horr1zzon"; RegisterClassExW(&wc); reg = true;
    }
    HDC sdc = GetDC(nullptr); g_ntK = GetDeviceCaps(sdc, LOGPIXELSY) / 96.0f; ReleaseDC(nullptr, sdc);
    t->w = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_LAYERED, L"LockstepNote_horr1zzon", L"Lockstep", WS_POPUP,
                           0, 0, (int)(NT_W * g_ntK), (int)(t->h * g_ntK), nullptr, nullptr, g_inst, nullptr);
    if (!t->w) return;
    SetWindowLongPtrW(t->w, GWLP_USERDATA, (LONG_PTR)t);
    int corner = 2; DwmSetWindowAttribute(t->w, 33, &corner, sizeof(corner));
    SetLayeredWindowAttributes(t->w, 0, 0, LWA_ALPHA);
    t->t0 = GetTickCount64(); t->closeT = 0; t->y = -1;
    ShowWindow(t->w, SW_SHOWNOACTIVATE);
}
static void ntClearAll() {  // «Не беспокоить» включили: убрать всё
    for (auto* t : g_ntQ) delete t;
    g_ntQ.clear();
    for (auto* t : g_nt) ntClose(t);
}
// звук уведомления (15.12, решение пользователя): у каждого уведомления свой звук, прежний гаснет (snVoice).
// Тот же чат - не чаще раза в 1,5 с: пришло быстрее - звук доигрывает, следующий звучит, когда пройдут 1,5 с.
static const ULONGLONG NT_SND_GAP = 1500;
struct NtSnd { ULONGLONG last = 0, pend = 0; int k = -1; };
static std::map<std::wstring, NtSnd> g_ntSnd;
static int ntSndKind(int kind) {
    if (kind == NT_INVITE) return SN_INVITE;
    if (kind == NT_DM || kind == NT_GROUP || kind == NT_FRIEND) return SN_MESSAGE;
    if (kind == NT_AWARD) return SN_AWARD;
    return -1;
}
static void ntSound(int kind, const std::wstring& key) {
    int k = ntSndKind(kind);
    if (k < 0) return;
    ULONGLONG now = GetTickCount64();
    NtSnd& s = g_ntSnd[key];
    if (s.last && now - s.last < NT_SND_GAP) { if (!s.pend) s.pend = s.last + NT_SND_GAP; s.k = k; return; }
    s.last = now; s.pend = 0;
    nSound(k);
}
static void ntSoundPend(ULONGLONG now) {
    for (auto it = g_ntSnd.begin(); it != g_ntSnd.end();) {
        NtSnd& s = it->second;
        if (s.pend && now >= s.pend) { s.pend = 0; s.last = now; if (s.k >= 0) nSound(s.k); }
        if (!s.pend && now - s.last > 60000) it = g_ntSnd.erase(it); else ++it;
    }
}
// вызывается из таймера кадров главного окна: очередь, анимация, закрытие по времени
static void ntSoundPend(ULONGLONG now);
static void ntTick() {
    ntSoundPend(GetTickCount64());
    if (g_nt.empty() && g_ntQ.empty()) return;
    ULONGLONG now = GetTickCount64();
    // приглашения, которые отменили или которые истекли, - убрать
    for (size_t i = 0; i < g_ntQ.size();) if (!ntInvAlive(g_ntQ[i])) { delete g_ntQ[i]; g_ntQ.erase(g_ntQ.begin() + i); } else ++i;
    for (auto* t : g_nt) {
        if (!t->w || t->closeT) continue;
        if (!ntInvAlive(t)) { ntClose(t); continue; }
        POINT cp; GetCursorPos(&cp); RECT wr; GetWindowRect(t->w, &wr);
        if (PtInRect(&wr, cp)) t->t0 = max(t->t0, now - t->life + 4000);  // навели - не закрывать, пока смотрят
        else if (now - t->t0 > t->life) ntClose(t);
    }
    // закрытые - убрать
    for (size_t i = 0; i < g_nt.size();) {
        NToast* t = g_nt[i];
        if (!t->w || (t->closeT && now - t->closeT > 230)) { if (t->w) DestroyWindow(t->w); delete t; g_nt.erase(g_nt.begin() + i); }
        else ++i;
    }
    if (!ntInRaid()) {
        // «Не беспокоить»: остальные карточки ждут, награда показывается (без звука - nSound молчит в этом режиме)
        auto next = [&]() -> int { for (size_t q = 0; q < g_ntQ.size(); ++q) if (!g_dnd || g_ntQ[q]->kind == NT_AWARD) return (int)q; return -1; };
        for (int q; g_nt.size() < NT_MAX && (q = next()) >= 0;) {
            NToast* t = g_ntQ[q];
            g_ntQ.erase(g_ntQ.begin() + q);
            g_nt.push_back(t);
            ntCreate(t);
            ntSound(t->kind, t->key);  // звук - вместе с появлением карточки (после рейда тоже)
        }
    }
    bool anim = ntLayout();
    static ULONGLONG barAt = 0;
    bool bar = now - barAt > 500;  // полоса времени у приглашения - дважды в секунду
    if (bar) barAt = now;
    int qn = (int)g_ntQ.size();
    for (auto* t : g_nt) if (t->w && ((bar && t->kind == NT_INVITE) || (t == g_nt.back() && t->qShown != qn))) { t->qShown = qn; InvalidateRect(t->w, nullptr, FALSE); }
    // один общий таймер: 15 мс пока что-то движется, иначе 250 мс; карточек нет - не нужен (очередь проверяет таймер кадров)
    static UINT_PTR tid = 0; static UINT cur = 0;
    bool shimmer = false; for (auto* t : g_nt) if (t->kind == NT_AWARD) shimmer = true;  // плавный перелив рамки награды
    UINT want = g_nt.empty() ? 0 : anim ? 15 : shimmer ? 33 : 250;
    if (want != cur) {
        if (tid) { KillTimer(nullptr, tid); tid = 0; }
        if (want) tid = SetTimer(nullptr, 0, want, [](HWND, UINT, UINT_PTR, DWORD) { ntTick(); });
        cur = want;
    }
}
static void ntPush(NToast n) {
    if (g_dnd) return;
    for (auto* t : g_nt) if (t->key == n.key && !t->closeT) {  // то же событие уже на экране - обновить его
        t->n += n.n; t->text = n.text; t->title = n.title; t->t0 = GetTickCount64();
        if (n.kind == NT_INVITE) t->inv = n.inv;
        if (t->w) InvalidateRect(t->w, nullptr, FALSE);
        if (t->w && !ntInRaid()) ntSound(t->kind, t->key);  // новое сообщение в той же карточке - тоже со звуком
        return;
    }
    for (auto* t : g_ntQ) if (t->key == n.key) { t->n += n.n; t->text = n.text; t->title = n.title; if (n.kind == NT_INVITE) t->inv = n.inv; return; }
    g_ntQ.push_back(new NToast(n));
    ntTick();
}
static void dndSet(bool on) {
    if (g_dnd == on) return;
    g_dnd = on;
    WritePrivateProfileStringW(L"friends", L"dnd", on ? L"1" : nullptr, g_cfgPath);
    if (on) ntClearAll();
    flash(on ? L"не беспокоить вкл" : L"не беспокоить выкл");
    g_grpForceFull = true;  // друзья увидят статус со следующим сигналом
    if (g_frWnd) InvalidateRect(g_frWnd, nullptr, FALSE);
    renderOverlay();
}

// ---- источники уведомлений
static void ntInvite(const GInv& v) {
    NToast n; n.kind = NT_INVITE; n.key = L"inv|" + v.gid; n.inv = v; n.nick = v.from;
    accLock(); for (auto& f : g_fr) if (f.id == v.fromId) n.av = f.av; accUnlock();
    n.title = T(L"Приглашение в группу");
    wchar_t b[200]; swprintf(b, 200, T(L"%ls приглашает тебя в группу «%ls»."), v.from.c_str(), v.name.c_str());
    n.text = b;
    n.h = 128;  // кнопки «Принять» и «Отклонить» внизу карточки
    n.life = (ULONGLONG)max(5000.0, min(60000.0, v.exp - (double)GetTickCount64()));
    ntPush(n);
}
static void ntFriendReq(const wchar_t* who) {
    NToast n; n.kind = NT_FRIEND; n.key = L"fr|" + std::wstring(who); n.nick = who;
    accLock(); for (auto& f : g_frIn) if (f.nick == who) n.av = f.av; accUnlock();
    n.title = T(L"Заявка в друзья");
    wchar_t b[160]; swprintf(b, 160, T(L"%ls хочет добавить тебя в друзья."), who);
    n.text = b;
    n.life = 10000;
    ntPush(n);
}
// награда: новый значок и/или открытые баннеры (peer - код значка для картинки)
static void ntAward(const AwNote& a) {
    NToast n; n.kind = NT_AWARD; n.key = L"aw|" + a.kind + L"|" + a.code + std::to_wstring(GetTickCount64()); n.life = 12000;
    std::wstring bn;
    for (auto& k : a.bn) { const wchar_t* t = bnTitle(k); if (!*t) continue; if (!bn.empty()) bn += L", "; bn += t; }
    if (a.its.size() > 1 || (a.its.size() == 1 && a.kind == L"rev")) {  // пачка (16.12): одна карточка на всё выданное разом
        std::wstring names;
        for (auto& x : a.its) {
            std::wstring nm = x.t == L"bd" && bdKnown(x.k) ? std::wstring(bdTitle(x.k)) : x.t == L"bn" && *bnTitle(x.k) ? std::wstring(bnTitle(x.k)) : std::wstring(T(x.n.c_str()));
            if (x.t == L"fm") nm = std::wstring(T(L"рамка")) + L" «" + nm + L"»";
            else if (x.t == L"pb") nm = std::wstring(T(L"фон")) + L" «" + nm + L"»";
            else if (x.t == L"bn") nm = std::wstring(T(L"баннер")) + L" «" + nm + L"»";
            if (!names.empty()) names += L", ";
            names += nm;
            if (n.peer.empty() && x.t == L"bd" && bdKnown(x.k)) n.peer = x.k;
        }
        wchar_t b[96]; swprintf(b, 96, T(L"Новые награды: %d"), (int)a.its.size());
        n.title = a.its.size() > 1 ? b : T(L"Новая награда");
        n.text = names;
        n.hint = T(L"Нажми, чтобы открыть награды.");
        n.h = 104;
        ntPush(n);
        return;
    }
    if (a.kind == L"badge" && bdKnown(a.code)) {
        n.peer = a.code;
        n.title = T(L"Новый значок");
        n.text = bdTitle(a.code);
        if (!bn.empty()) n.text += std::wstring(L". ") + (a.bn.size() > 1 ? T(L"Открыты баннеры: ") : T(L"Открыт баннер: ")) + bn;
    } else if (!bn.empty()) {
        n.title = a.bn.size() > 1 ? T(L"Новые баннеры") : T(L"Новый баннер");
        n.text = (a.bn.size() > 1 ? std::wstring(T(L"Открыты баннеры: ")) : std::wstring(T(L"Открыт баннер: "))) + bn;
    } else return;
    n.hint = T(L"Нажми, чтобы открыть награды.");
    n.h = 104;
    ntPush(n);
}
static void ntNote(const std::wstring& text) {
    NToast n; n.kind = NT_NOTE; n.key = L"note|" + text; n.title = T(L"Группа"); n.text = text; n.life = 8000;
    ntPush(n);
}
static void ntGroupMsg(int cnt) {  // новые сообщения в чате группы, окно группы не на переднем плане
    GMsg last; bool have = false;
    std::wstring av, gname;
    accLock();
    gname = g_grp.name;
    for (auto it = g_grpMsgs.rbegin(); it != g_grpMsgs.rend(); ++it) if (!it->sys && it->from != g_grp.me) { last = *it; have = true; break; }
    if (have) for (auto& m : g_grp.mem) if (m.id == last.from) av = m.av;
    accUnlock();
    if (!have) return;
    NToast n; n.kind = NT_GROUP; n.key = L"grp"; n.n = cnt; n.nick = last.nick; n.av = av;
    n.title = std::wstring(T(L"Чат группы")) + (gname.empty() ? L"" : L" «" + gname + L"»");
    n.text = last.nick + L": " + last.txt;
    n.life = 8000;
    n.h = 112;  // текст в 2 строки + «Ответить» справа внизу
    ntPush(n);
}
static std::map<std::wstring, long long> g_ntDmSeen;  // последнее сообщение от друга, о котором уже было уведомление
static void ntDmCheck() {
    struct P { std::wstring id, t; long long l; int n; };
    std::vector<P> ps;
    accLock(); for (auto& u : g_dmU) if (u.second.l > 0 && !u.second.t.empty()) ps.push_back({u.first, u.second.t, u.second.l, u.second.n}); accUnlock();
    for (auto& p : ps) {
        long long& seen = g_ntDmSeen[p.id];
        if (p.l <= seen) continue;
        int add = seen ? 1 : p.n;  // первый раз - сколько всего непрочитанных
        seen = p.l;
        if (p.id == g_dmPeer && dmChatActive()) continue;  // свёрнут или под другим окном - уведомляем (15.12)
        NToast n; n.kind = NT_DM; n.key = L"dm|" + p.id; n.peer = p.id; n.n = add;
        accLock(); for (auto& f : g_fr) if (f.id == p.id) { n.nick = f.nick; n.av = f.av; } accUnlock();
        if (n.nick.empty()) continue;
        n.title = n.nick; n.text = p.t; n.life = 9000;
        n.h = 112;  // текст в 2 строки + «Ответить» справа внизу
        ntPush(n);
    }
}
