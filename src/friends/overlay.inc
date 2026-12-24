// ---------- окно "Друзья поверх игры" ----------
// Отдельное окно поверх игры, как таймер: свое место на экране, своя горячая клавиша (по умолчанию Ctrl+Alt+F).
// Закреплено - клики проходят в игру; в режиме свободного перемещения (Ctrl+Alt+L) его можно перетащить мышью.
static bool g_timerDragging = false;  // таймер сейчас перетаскивают - дочерние оверлеи двигаем синхронно в WM_MOVING
static HDC g_stDC;
static HBITMAP g_stDib;
static void* g_stBits;
static int g_stW, g_stH;
static std::wstring g_stSig;
static bool g_pnDragging = false;
static bool g_pnPress = false;  // нажали на панель, ждём сдвига мыши
static POINT g_pnPressPt;
static bool g_pnForce = false;     // перерисовать сразу, без паузы 250 мс
static void panelRedraw() { g_pnForce = true; }
static int g_pnEdges = 0;          // тянем за край - меняем размер
static POINT g_pnStartPt;
static RECT g_pnStartRc;
static int g_pnStartScale = 0;
static float g_pnWideF = 1.0f;      // независимая растяжка ширины списка друзей (левый/правый край)
static float g_pnStartWide = 1.0f;
static int g_pnDockRestore = 0;     // куда были прикреплены до скрытия таймера (объявлено тут, нужно panelK ниже)
static int panelScale() { return g_pnScale ? g_pnScale : cfg.scale; }
static int panelDpi() {
    HDC d = GetDC(nullptr);
    int v = GetDeviceCaps(d, LOGPIXELSY);
    ReleaseDC(nullptr, d);
    return v;
}
static int panelHitEdges(HWND w, POINT sp) {  // sp - экранные координаты
    if (g_pnDock) return 0;  // прикреплено - ширина как у таймера, размер мышью не меняем
    RECT r;
    GetWindowRect(w, &r);
    int z = max(6, (int)(8 * panelScale() / 100.0 * panelDpi() / 96.0));
    int e = 0;
    if (sp.x < r.left + z) e |= EDGE_L;
    if (sp.x >= r.right - z) e |= EDGE_R;
    // высота растёт сама по числу друзей - верх/низ не тянем
    (void)0;
    return e;
}
static void panelSetScale(int s) {
    s = max(60, min(400, s));
    if (s == panelScale()) return;
    g_pnScale = s;
    g_pnForce = true;
    wchar_t b[64];
    swprintf(b, 64, T(L"друзья: размер %d%%"), s);
    flash(b, 1200);
}

static void panelCfgSave() {
    CreateDirectoryW(g_cfgDir, nullptr);
    wchar_t b[32];
    WritePrivateProfileStringW(L"friends", L"panel", g_frCfgStrip ? L"1" : L"0", g_cfgPath);
    if (g_pnX != INT_MIN) {
        swprintf(b, 32, L"%d", g_pnX);
        WritePrivateProfileStringW(L"friends", L"px", b, g_cfgPath);
        swprintf(b, 32, L"%d", g_pnY);
        WritePrivateProfileStringW(L"friends", L"py", b, g_cfgPath);
    }
    swprintf(b, 32, L"%d", g_pnScale);
    WritePrivateProfileStringW(L"friends", L"ps", b, g_cfgPath);
    swprintf(b, 32, L"%d", (int)lround(g_pnWideF * 100));
    WritePrivateProfileStringW(L"friends", L"widef", b, g_cfgPath);
}

// ---------- прикрепление списка друзей к таймеру ----------
// Тащим панель друзей к таймеру - вокруг таймера появляются 4 места (сверху, снизу, слева, справа),
// подсвечивается то, что под курсором; отпустили - панель плавно встает на место и берет ширину таймера.
// "Открепить" (меню по правой кнопке или настройки) - панель плавно отъезжает и возвращает свой размер.
static int g_pnDockHover = 0;     // место под курсором во время перетаскивания
static bool g_pnDragFromDock = false;
static struct { bool on = false; int kind = 0; ULONGLONG t0 = 0; DWORD dur = 0; RECT from = {}, to = {}; } g_pnAnim;  // 1 прикрепить, 2 открепить, 3 вернуть размер, 4 уехать на место без таймера
static ULONGLONG g_pnFlashT0 = 0;  // вспышка рамки после прикрепления
static float g_pnFlash = 0;        // 0..1 - для panelPaint
static BYTE g_pnAlpha = 255;       // прозрачность во время анимации
static HWND g_pnGuide;             // окно с местами для прикрепления
static float g_guideA = 0;         // плавное появление мест (0..1)
static bool g_guideWant = false;
static RECT g_guideRc = {};
static float g_pnRowsU = 1;        // высота списка в строках (дробная: рамка "В твоем рейде" и анимации)
static const int PN_TOP = 52;       // верх панели: строка "я" (ник и мой статус) + заголовок "ДРУЗЬЯ"

static REAL panelFreeK() { return panelScale() / 100.0f * panelDpi() / 96.0f; }
static int panelFreeW() { return (int)(280 * panelFreeK() * g_pnWideF); }  // ширина = масштаб * независимая растяжка
// ширина окна таймера (сохраняется и у скрытого таймера - окно живёт, только не видно)
static int panelTimerWidth() {
    if (!g_hwnd) return 0;
    RECT t; GetWindowRect(g_hwnd, &t);
    int w = t.right - t.left;
    return w > 40 ? w : 0;
}
// друзья «привязаны» к таймеру: прикреплены сейчас (g_pnDock) или были до скрытия таймера (g_pnDockRestore)
static bool panelBoundToTimer() { return (g_pnDock || g_pnDockRestore) && panelTimerWidth() > 0; }
// прикреплена - масштаб целиком от ширины таймера (текст, строки, высота), иначе - свой
static REAL panelK() {
    // пока друзья привязаны к таймеру - масштаб от его ширины, в т.ч. когда таймер скрыт
    // (иначе при скрытии панель схлопывалась до своего размера и выглядела иначе).
    if (panelBoundToTimer()) return panelTimerWidth() / 280.0f;
    return panelFreeK();
}
// фактическая ширина панели: от таймера, пока привязана; иначе своя
static int panelW() { return panelBoundToTimer() ? panelTimerWidth() : panelFreeW(); }
static bool g_pnGrpDrag = false;   // прикреплена: тащим вместе с таймером
static POINT g_pnGrpPt;
static RECT g_pnGrpRc;
static bool g_pnIconHot = false, g_pnIconPress = false;  // значок "открепить" на панели
static RECT panelIconRect() {  // экранные координаты значка цепочки
    RECT wr;
    GetWindowRect(g_frStrip, &wr);
    REAL k = (wr.right - wr.left) / 280.0f;
    int cx = wr.right - (int)(18 * k), cy = wr.top + (int)(15 * k), r = (int)(13 * k);
    return RECT{cx - r, cy - r, cx + r, cy + r};
}
static int panelH() { REAL k = panelK(); return (int)(PN_TOP * k + g_pnRowsU * 22 * k + 6 * k); }
// слева/справа - высота прикрепления: сдвиг верха панели от верха таймера (в единицах масштаба таймера)
static float g_pnDockOff = 0;
// сдвиг, который выбрал человек (по тому, где сейчас панель), с ограничением: панель не уходит от таймера
static float panelSideOff(const RECT& t, int panelTop) {
    REAL kd = max(0.3f, (t.right - t.left) / 280.0f);
    float rowsH = PN_TOP + g_pnRowsU * 22 + 6;
    float off = (panelTop - t.top) / kd;
    float lo = -(rowsH - 16), hi = (t.bottom - t.top) / kd - 16;
    return max(lo, min(hi, off));
}
static void mergeLayout();  // единая панель: раскладка стопки (определена ниже)
static HWND mergeAnchorWnd();  // единая панель: окно-якорь стопки (таймер, иначе первая видимая секция)
static REAL raidPushPx(const RECT& timer);  // насколько сдвинуть панель друзей вниз, если рейд вставлен между таймером и друзьями
static void raidReparentToFriends(int frSide);  // рейд переподключить под друзей, когда друзей вставили на ту же сторону
static int raidChainGap(const RECT& timer, int sideF);  // рейд прицеплен к друзьям со стороны таймера - друзья отходят, чтобы рейд встал между
// место прикрепления от заданного прямоугольника таймера (для синхронного движения при перетаскивании)
static RECT panelDockRectFrom(const RECT& t, int side, float off) {
    REAL kd = max(0.3f, (t.right - t.left) / 280.0f);
    int w = t.right - t.left, h = (int)(PN_TOP * kd + g_pnRowsU * 22 * kd + 6 * kd), gap = (int)(8 * kd);
    RECT r = {t.left, t.bottom + gap, t.left + w, t.bottom + gap + h};
    int sy = t.top + (int)lround(off * kd);
    if (side == 1) { r.top = t.top - gap - h; r.bottom = t.top - gap; }
    else if (side == 3) { r.left = t.left - gap - w; r.right = t.left - gap; r.top = sy; r.bottom = sy + h; }
    else if (side == 4) { r.left = t.right + gap; r.right = t.right + gap + w; r.top = sy; r.bottom = sy + h; }
    int pp = (int)raidPushPx(t);  // рейд вставлен между таймером и друзьями на той же стороне - друзья отходят дальше от таймера
    if (pp) {
        if (side == 1)      { r.top -= pp; r.bottom -= pp; }
        else if (side == 2) { r.top += pp; r.bottom += pp; }
        else if (side == 3) { r.left -= pp; r.right -= pp; }
        else                { r.left += pp; r.right += pp; }
    }
    int cg = raidChainGap(t, side);  // рейд прицеплен к друзьям со стороны таймера - друзья отходят дальше, рейд встаёт между
    if (cg) {
        if (side == 1)      { r.top -= cg; r.bottom -= cg; }
        else if (side == 2) { r.top += cg; r.bottom += cg; }
        else if (side == 3) { r.left -= cg; r.right -= cg; }
        else                { r.left += cg; r.right += cg; }
    }
    return r;
}
// место прикрепления: ширина и масштаб как у таймера
static RECT panelDockRect(int side, float off) {
    RECT t;
    GetWindowRect(g_hwnd, &t);
    return panelDockRectFrom(t, side, off);
}
static RECT panelDockRect(int side) { return panelDockRect(side, g_pnDockOff); }
// во время перетаскивания: сдвиг слева/справа - от текущего места панели
static float guideOff() {
    if (!g_frStrip) return 0;
    RECT t, pr;
    GetWindowRect(g_hwnd, &t);
    GetWindowRect(g_frStrip, &pr);
    return panelSideOff(t, pr.top);
}
static void panelCfgSaveDock() {
    wchar_t b[16];
    swprintf(b, 16, L"%d", g_pnDock);
    WritePrivateProfileStringW(L"friends", L"dock", b, g_cfgPath);
    swprintf(b, 16, L"%d", (int)lround(g_pnDockOff * 10));
    WritePrivateProfileStringW(L"friends", L"dockoff", b, g_cfgPath);
}
static void panelLoadDockOff() {  // может быть отрицательным - читаем строкой
    wchar_t b[16] = L"";
    GetPrivateProfileStringW(L"friends", L"dockoff", L"0", b, 16, g_cfgPath);
    g_pnDockOff = _wtoi(b) / 10.0f;
    int wf = GetPrivateProfileIntW(L"friends", L"widef", 100, g_cfgPath);  // независимая ширина списка
    g_pnWideF = (wf < 40 || wf > 400) ? 1.0f : wf / 100.0f;
}
static double easeOutBack(double t) {  // с легким перелетом - "магнитом" встает на место
    const double c1 = 1.2, c3 = c1 + 1;
    return 1 + c3 * pow(t - 1, 3) + c1 * pow(t - 1, 2);
}
static double easeOutCubic(double t) { return 1 - pow(1 - t, 3); }

static void panelStartAnim(int kind, const RECT& from, const RECT& to, DWORD dur) {
    g_pnAnim.on = true;
    g_pnAnim.kind = kind;
    g_pnAnim.t0 = GetTickCount64();
    g_pnAnim.dur = dur;
    g_pnAnim.from = from;
    g_pnAnim.to = to;
    g_pnForce = true;
}
static void panelUndock() {
    if (!g_pnDock || !g_frStrip) { g_pnDock = 0; panelCfgSaveDock(); return; }
    RECT from;
    GetWindowRect(g_frStrip, &from);
    int side = g_pnDock;
    g_pnDock = 0;
    panelCfgSaveDock();
    int off = (int)(44 * panelK()), w = panelFreeW(), h = from.bottom - from.top;
    RECT to = {from.left, from.top, from.left + w, from.top + h};
    if (side == 1) OffsetRect(&to, 0, -off);
    else if (side == 2) OffsetRect(&to, 0, off);
    else if (side == 3) OffsetRect(&to, -off - (w - (from.right - from.left)), 0);
    else OffsetRect(&to, off, 0);
    panelStartAnim(2, from, to, 460);
    flash(T(L"друзья: откреплены от таймера"), 1500);
}

// Таймер скрыли биндом "Скрыть таймер": прикрепленные друзья открепляются на время, на месте и со своим размером, -
// их можно двигать и менять размер. Показали таймер - всегда прикрепляются обратно (та же сторона и место).
// Размер и место, выставленные без таймера, запоминаются как размер/место отдельной панели (для ручного открепления).
// Временное открепление в config.ini не пишется: закрыли программу без таймера - после запуска друзья прикреплены.
static bool g_pnHideHave = false;  // место панели без таймера (запоминается при показе таймера, только в памяти)
static POINT g_pnHidePos = {};
// место без таймера хранится и в config.ini [friends] hx/hy: после перезапуска или обновления друзья уезжают туда же (12.12)
static void panelHidePosSet(int x, int y) {
    g_pnHidePos = {x, y};
    g_pnHideHave = true;
    wchar_t b[16];
    swprintf(b, 16, L"%d", x); WritePrivateProfileStringW(L"friends", L"hx", b, g_cfgPath);
    swprintf(b, 16, L"%d", y); WritePrivateProfileStringW(L"friends", L"hy", b, g_cfgPath);
}
static void panelHidePosLoad() {
    if (g_pnHideHave) return;
    int x = (int)GetPrivateProfileIntW(L"friends", L"hx", INT_MIN, g_cfgPath), y = (int)GetPrivateProfileIntW(L"friends", L"hy", INT_MIN, g_cfgPath);
    if (x != INT_MIN && y != INT_MIN) { g_pnHidePos = {x, y}; g_pnHideHave = true; }
}
static void panelTimerHidden(bool hidden) {
    if (!g_frStrip) return;
    if (hidden) {
        if (!g_pnDock) { g_pnDockRestore = 0; return; }
        panelHidePosLoad();
        RECT from;
        GetWindowRect(g_frStrip, &from);
        g_pnDockRestore = g_pnDock;
        g_pnDock = 0;  // без panelCfgSaveDock - в настройках остается прикрепление
        int w = panelW(), h = panelH();  // ширина от таймера (g_pnDockRestore уже задан) - панель при скрытии таймера сохраняет его размер, не схлопывается
        RECT to = {from.left, from.top, from.left + w, from.top + h};
        if (g_pnHideHave) {  // уже скрывали - плавно уезжаем туда, где стояли без таймера
            to = {g_pnHidePos.x, g_pnHidePos.y, g_pnHidePos.x + w, g_pnHidePos.y + h};
            HMONITOR mon = MonitorFromRect(&to, MONITOR_DEFAULTTONEAREST);
            MONITORINFO mi = {sizeof(mi)};
            if (GetMonitorInfoW(mon, &mi)) {  // монитор могли отключить - не уезжаем за экран
                RECT& wa = mi.rcWork;
                int dx = to.right > wa.right ? wa.right - to.right : to.left < wa.left ? wa.left - to.left : 0;
                int dy = to.bottom > wa.bottom ? wa.bottom - to.bottom : to.top < wa.top ? wa.top - to.top : 0;
                OffsetRect(&to, dx, dy);
            }
            panelStartAnim(4, from, to, 560);
        } else panelStartAnim(3, from, to, 320);
        flash(T(L"друзья откреплены: таймер скрыт"), 1500);
    } else {
        int side = g_pnDockRestore;
        g_pnDockRestore = 0;
        if (!side || g_pnDock) return;
        g_pnAnim.on = false;
        RECT cur;
        GetWindowRect(g_frStrip, &cur);
        panelHidePosSet(cur.left, cur.top);  // запоминаем, где стояли без таймера
        g_pnDock = side;
        panelCfgSaveDock();
        panelStartAnim(1, cur, panelDockRect(side), 520);
    }
}

// --- места для прикрепления вокруг таймера
static void guidesRender() {
    if (!g_hwnd) return;
    const Pal& P = pal();
    REAL k = panelK();
    RECT t;
    GetWindowRect(g_hwnd, &t);
    RECT s[5];
    RECT all = t;
    float go = guideOff();
    for (int i = 1; i <= 4; ++i) { s[i] = panelDockRect(i, go); UnionRect(&all, &all, &s[i]); }
    int m = (int)(26 * k);
    InflateRect(&all, m, m);
    int W = all.right - all.left, H = all.bottom - all.top;
    if (W <= 0 || H <= 0) return;
    if (!g_pnGuide) {
        static bool reg = false;
        if (!reg) {
            WNDCLASSEXW wc = {};
            wc.cbSize = sizeof(wc);
            wc.lpfnWndProc = DefWindowProcW;
            wc.hInstance = g_inst;
            wc.lpszClassName = L"ArcSyncDockGuide_horr1zzon";
            RegisterClassExW(&wc);
            reg = true;
        }
        g_pnGuide = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
                                    L"ArcSyncDockGuide_horr1zzon", L"", WS_POPUP, 0, 0, 10, 10, nullptr, nullptr, g_inst, nullptr);
        if (!g_pnGuide) return;
    }
    HDC sdc = GetDC(nullptr);
    HDC mdc = CreateCompatibleDC(sdc);
    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
    bi.bmiHeader.biWidth = W;
    bi.bmiHeader.biHeight = -H;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    void* bits = nullptr;
    HBITMAP dib = CreateDIBSection(sdc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    HGDIOBJ old = SelectObject(mdc, dib);
    {
        Bitmap bmp(W, H, W * 4, PixelFormat32bppPARGB, (BYTE*)bits);
        Graphics g(&bmp);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
        g.Clear(Color(0, 0, 0, 0));
        Font f(g_ffSemi, 11 * k, g_semiStyle, UnitPixel);
        double ph = (GetTickCount64() % 1400) / 1400.0;
        float pulse = 0.5f + 0.5f * (float)sin(ph * 6.2831853);
        static const wchar_t* lbl[5] = {L"", L"Прикрепить сверху", L"Прикрепить снизу", L"Прикрепить слева", L"Прикрепить справа"};
        Color ac = P.accent;
        for (int i = 1; i <= 4; ++i) {
            RectF r((REAL)(s[i].left - all.left), (REAL)(s[i].top - all.top), (REAL)(s[i].right - s[i].left), (REAL)(s[i].bottom - s[i].top));
            bool hot = g_pnDockHover == i;
            REAL rad = 14 * k;
            if (hot) {
                for (int q = 4; q >= 1; --q)  // мягкое свечение, "дышит"
                    strokeRound(g, withA(ac, (BYTE)((14 + 10 * pulse) * (5 - q))), 2.2f * k * q,
                                RectF(r.X - q * 1.6f * k, r.Y - q * 1.6f * k, r.Width + q * 3.2f * k, r.Height + q * 3.2f * k), rad + q * 1.6f * k);
                LinearGradientBrush lb(PointF(0, r.Y), PointF(0, r.GetBottom() + 1), withA(ac, 95), withA(ac, 45));
                GraphicsPath gp;
                roundPath(gp, r.X, r.Y, r.Width, r.Height, rad);
                g.FillPath(&lb, &gp);
                strokeRound(g, withA(ac, 255), 1.6f * k, r, rad);
                drawTextIn(g, T(lbl[i]), &f, Color(255, 255, 255, 255), r, 1);
                // "магнит": светящаяся линия по краю таймера, к которому прикрепится
                RectF tr((REAL)(t.left - all.left), (REAL)(t.top - all.top), (REAL)(t.right - t.left), (REAL)(t.bottom - t.top));
                REAL lw = 3 * k;
                RectF edge = i == 1 ? RectF(tr.X + rad, tr.Y - lw / 2, tr.Width - rad * 2, lw)
                           : i == 2 ? RectF(tr.X + rad, tr.GetBottom() - lw / 2, tr.Width - rad * 2, lw)
                           : i == 3 ? RectF(tr.X - lw / 2, tr.Y + rad, lw, tr.Height - rad * 2)
                                    : RectF(tr.GetRight() - lw / 2, tr.Y + rad, lw, tr.Height - rad * 2);
                for (int q = 3; q >= 1; --q)
                    fillRound(g, withA(ac, (BYTE)(40 * (4 - q))), RectF(edge.X - q * 2 * k, edge.Y - q * 2 * k, edge.Width + q * 4 * k, edge.Height + q * 4 * k), lw + q * 2 * k);
                fillRound(g, withA(ac, 255), edge, lw / 2);
            } else {
                fillRound(g, withA(ac, 22), r, rad);
                Pen dp(withA(ac, 150), 1.4f * k);
                dp.SetDashStyle(DashStyleDash);
                GraphicsPath gp;
                roundPath(gp, r.X, r.Y, r.Width, r.Height, rad);
                g.DrawPath(&dp, &gp);
            }
        }
    }
    POINT src = {0, 0}, dst = {all.left, all.top};
    SIZE sz = {W, H};
    BLENDFUNCTION bf = {AC_SRC_OVER, 0, (BYTE)lround(255 * g_guideA), AC_SRC_ALPHA};
    UpdateLayeredWindow(g_pnGuide, sdc, &dst, &sz, mdc, &src, 0, &bf, ULW_ALPHA);
    SelectObject(mdc, old);
    DeleteObject(dib);
    DeleteDC(mdc);
    ReleaseDC(nullptr, sdc);
    g_guideRc = all;
    // места - под панелью (панель тащим поверх них), но над игрой
    SetWindowPos(g_pnGuide, g_frStrip ? g_frStrip : HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    if (!IsWindowVisible(g_pnGuide)) ShowWindow(g_pnGuide, SW_SHOWNOACTIVATE);
}
// какое место под курсором; и надо ли вообще показывать места (панель рядом с таймером)
static void guidesHitTest() {
    POINT c;
    GetCursorPos(&c);
    REAL k = panelK();
    RECT t;
    GetWindowRect(g_hwnd, &t);
    RECT near_ = t;
    InflateRect(&near_, (int)(t.right - t.left + 140 * k), (int)(panelH() + 140 * k));
    // таймер скрыт (бинд "Скрыть таймер" или "Скрыть все") - прикрепляться не к чему, места не показываем
    g_guideWant = IsWindowVisible(g_hwnd) && PtInRect(&near_, c) != 0;
    int hov = 0;
    if (g_guideWant) {
        int best = INT_MAX;
        float go = guideOff();
        for (int i = 1; i <= 4; ++i) {
            RECT s = panelDockRect(i, go);
            InflateRect(&s, (int)(26 * k), (int)(26 * k));
            if (!PtInRect(&s, c)) continue;
            int cx = (s.left + s.right) / 2 - c.x, cy = (s.top + s.bottom) / 2 - c.y, d = cx * cx + cy * cy;
            if (d < best) { best = d; hov = i; }
        }
    }
    g_pnDockHover = hov;
}
// кадр мест: плавное появление/исчезновение и "дыхание" выбранного
static void guidesTick(HWND panel) {
    float target = g_guideWant ? 1.0f : 0.0f;
    g_guideA += (target - g_guideA) * 0.25f;
    if (fabsf(target - g_guideA) < 0.02f) g_guideA = target;
    if (g_guideA <= 0.001f) {
        if (g_pnGuide && IsWindowVisible(g_pnGuide)) ShowWindow(g_pnGuide, SW_HIDE);
        if (!g_pnDragging) KillTimer(panel, 7);
        return;
    }
    // перерисовываем, только когда что-то меняется: прозрачность, выбранное место ("дышит") или таймер сдвинулся
    static float lastA = -1;
    static int lastHov = -1;
    static RECT lastT = {};
    RECT t;
    GetWindowRect(g_hwnd, &t);
    if (!g_pnDockHover && lastHov == 0 && fabsf(g_guideA - lastA) < 0.001f && EqualRect(&t, &lastT)) return;
    lastA = g_guideA;
    lastHov = g_pnDockHover;
    lastT = t;
    guidesRender();
}

static HWND friendsPanelWnd() { return g_frStrip && IsWindowVisible(g_frStrip) ? g_frStrip : nullptr; }

// разбитое сердце: контур сердца с полупрозрачной заливкой и трещиной-зигзагом посередине
static void drawBrokenHeart(Graphics& g, REAL cx, REAL cy, REAL s, const Color& c, const Color& gap) {
    GraphicsPath hp;
    hp.AddBezier(PointF(cx, cy + 0.45f * s), PointF(cx - 0.62f * s, cy + 0.02f * s), PointF(cx - 0.52f * s, cy - 0.52f * s), PointF(cx, cy - 0.2f * s));
    hp.AddBezier(PointF(cx, cy - 0.2f * s), PointF(cx + 0.52f * s, cy - 0.52f * s), PointF(cx + 0.62f * s, cy + 0.02f * s), PointF(cx, cy + 0.45f * s));
    hp.CloseFigure();
    SolidBrush fb(withA(c, 90));
    g.FillPath(&fb, &hp);
    Pen op(c, max(1.0f, s * 0.11f));
    op.SetLineJoin(LineJoinRound);
    g.DrawPath(&op, &hp);
    PointF cr[4] = {PointF(cx + 0.03f * s, cy - 0.24f * s), PointF(cx - 0.11f * s, cy - 0.01f * s), PointF(cx + 0.09f * s, cy + 0.13f * s),
                    PointF(cx - 0.02f * s, cy + 0.36f * s)};
    Pen gp(gap, max(1.2f, s * 0.13f));
    gp.SetLineJoin(LineJoinMiter);
    gp.SetStartCap(LineCapRound);
    gp.SetEndCap(LineCapRound);
    g.DrawLines(&gp, cr, 4);
}

// ---- эффекты строк оверлея друзей ----
// "в одном рейде": один золотой блик 5 с -> фон "Золотое стекло"
// нокнут: золото плавно перетекает в красный + красный блик, сердце "выпрыгивает" и бьется
// подняли (дефиб): красный плавно уходит обратно в золото + золотой блик
struct RowFx { bool same = false, down = false; ULONGLONG sameT0 = 0, downT0 = 0, upT0 = 0; };
static std::map<std::wstring, RowFx> g_rowFx;
static bool g_rowFxBusy = false;  // идет анимация - панель рисуется ~30 к/с
static const ULONGLONG FX_SAME = 5000, FX_KO = 1800, FX_MIX = 700;

static float fx01(float x) { return x < 0 ? 0 : x > 1 ? 1 : x; }
static float fxEase(float t) { return t < 0.5f ? 2 * t * t : 1 - (-2 * t + 2) * (-2 * t + 2) / 2; }
static Color fxMix(const Color& a, const Color& b, float t) {
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    auto L = [&](BYTE x, BYTE y) { return (BYTE)lroundf(x + (y - x) * t); };
    return Color(L(a.GetA(), b.GetA()), L(a.GetR(), b.GetR()), L(a.GetG(), b.GetG()), L(a.GetB(), b.GetB()));
}
static Color fxA(const Color& c, float f) { return withA(c, (BYTE)lroundf(c.GetA() * fx01(f))); }

static bool rowFxUpdate(const std::wstring& key, bool same, bool down, ULONGLONG now) {
    RowFx& f = g_rowFx[key];
    if (same && !f.same) f.sameT0 = now;
    if (!same) f.sameT0 = 0;
    if (down && !f.down) { f.downT0 = now; f.upT0 = 0; }
    if (!down && f.down) { f.downT0 = 0; f.upT0 = now; }
    if (!down && !same) f.upT0 = 0;  // вышел из рейда - без анимации подъема
    f.same = same;
    f.down = down;
    return (f.sameT0 && now - f.sameT0 < FX_SAME) || f.down || (f.upT0 && now - f.upT0 < FX_KO);
}

// доля "красного" состояния 0..1
static float rowFxKo(const RowFx& f, ULONGLONG now) {
    if (f.down) return fxEase(fx01((float)(now - f.downT0) / FX_MIX));
    if (f.upT0) return 1 - fxEase(fx01((float)(now - f.upT0) / FX_MIX));
    return 0;
}

// блик 1:1 как "Двойной блик" из превью: широкая мягкая волна (1.2 ширины строки),
// яркий почти белый центр, за ним теплый цвет; наклон ~10 градусов; p 0..1 - проход слева направо
static void fxGlint(Graphics& g, const RectF& fr, REAL rad, float p, const Color& c, float a) {
    if (a <= 0.01f) return;
    GraphicsPath clip;
    roundPath(clip, fr.X, fr.Y, fr.Width, fr.Height, rad);
    Region old;
    g.GetClip(&old);
    g.SetClip(&clip, CombineModeIntersect);
    REAL W = fr.Width, bw = 1.2f * W;
    REAL peak = fr.X - 0.99f * W + 2.8f * W * p;  // центр блика: из-за левого края за правый
    REAL bx = peak - 0.425f * bw, my = fr.Y + fr.Height / 2;
    Matrix om;
    g.GetTransform(&om);
    Matrix sh(1, 0, -0.176f, 1, 0.176f * my, 0);  // наклон как у linear-gradient(100deg)
    g.MultiplyTransform(&sh);
    LinearGradientBrush lb(PointF(bx - 1, 0), PointF(bx + bw + 1, 0), Color(0, 0, 0, 0), Color(0, 0, 0, 0));
    Color cols[4] = {withA(c, 0), Color((BYTE)(242 * fx01(a)), 255, 250, 220), fxA(withA(c, 153), a), withA(c, 0)};
    REAL pos[4] = {0, 0.425f, 0.55f, 1};
    lb.SetInterpolationColors(cols, pos, 4);
    g.FillRectangle(&lb, RectF(bx, fr.Y - 4, bw, fr.Height + 8));
    g.SetTransform(&om);
    g.SetClip(&old);
}

// ---- полоски здоровья и брони друга (вариант А: под ником) ----
// Значения точные (0..100%). Броня рисуется по блокам щита (4/7/9), неполный блок - частично заполнен.
// Урон: заливка быстро (0,15 с) опускается, потерянный кусок остается "следом" (у ХП светло-красный, у брони белый),
//   0,4 с держится, потом за 0,5 с стекает к заливке.
// Лечение / починка брони: заливка плавно (0,6 с) растет, прибавка подсвечена (ХП - зеленым, броня - белым) и гаснет
//   за 0,9 с; по полосе ХП пробегает блик.
// Мало здоровья (30% и меньше): полоса красная и мягко пульсирует.
struct VAnim {
    int v = -1;
    float from = 0;
    ULONGLONG dmgT = 0, healT = 0;
};
struct VitFx { VAnim hp, ar; int an = 0; };
static std::map<std::wstring, VitFx> g_vit;
static const ULONGLONG VIT_DROP = 150, VIT_HOLD = 400, VIT_DRAIN = 500, VIT_HEAL = 600, VIT_HEALGLOW = 900;
static float vaFill(const VAnim& a, ULONGLONG now) {
    if (a.dmgT && now - a.dmgT < VIT_DROP) return a.from + (a.v - a.from) * fxEase(fx01((float)(now - a.dmgT) / VIT_DROP));
    if (a.healT && now - a.healT < VIT_HEAL) {
        float t = fx01((float)(now - a.healT) / VIT_HEAL);
        return a.from + (a.v - a.from) * (1 - (1 - t) * (1 - t) * (1 - t));
    }
    return (float)a.v;
}
static float vaTrail(const VAnim& a, ULONGLONG now) {
    if (!a.dmgT) return -1;
    ULONGLONG t = now - a.dmgT;
    if (t < VIT_HOLD) return a.from;
    if (t < VIT_HOLD + VIT_DRAIN) return a.from + (a.v - a.from) * fxEase((float)(t - VIT_HOLD) / VIT_DRAIN);
    return -1;
}
static void vaSet(VAnim& a, int nv, ULONGLONG now) {
    if (a.v < 0) { a.v = nv; a.from = (float)nv; return; }
    if (nv == a.v) return;
    float cur = vaFill(a, now), tr = vaTrail(a, now);
    if (nv < a.v) { a.from = tr >= 0 ? max(tr, cur) : cur; a.dmgT = now; a.healT = 0; }
    else { a.from = cur; a.healT = now; a.dmgT = 0; }
    a.v = nv;
}
static bool vaBusy(const VAnim& a, ULONGLONG now) {
    return (a.dmgT && now - a.dmgT < VIT_HOLD + VIT_DRAIN) || (a.healT && now - a.healT < VIT_HEALGLOW);
}
// обновить состояние по свежим данным; true - идет анимация (нужна частая перерисовка)
static bool vitUpdate(const FrRow& r, ULONGLONG now) {
    VitFx& v = g_vit[r.id];
    if (!r.same) { v = VitFx(); return false; }
    if (r.hp < 0) return vaBusy(v.hp, now) || vaBusy(v.ar, now);  // данных на миг нет - показываем последние
    vaSet(v.hp, r.hp, now);
    if (r.an != v.an) { v.an = r.an; v.ar = VAnim(); }  // сменил щит - без анимации
    vaSet(v.ar, r.an ? r.ar : 0, now);
    return vaBusy(v.hp, now) || vaBusy(v.ar, now) || v.hp.v <= 30;
}
// полоски в прямоугольнике bar (по ширине - вся область под ником)
static void vitDraw(Graphics& g, const Pal& P, const RectF& bar, REAL k, const FrRow& r, ULONGLONG now) {
    VitFx& v = g_vit[r.id];
    if (v.hp.v < 0) return;
    Color empty(P.dark ? 38 : 44, 255, 255, 255);
    Color arC = lookColor(E_FR_ARMOR), white(255, 255, 255, 255);
    REAL hpH = 3 * k, arH = 2.5f * k, gap = 1.2f * k;
    REAL hy = bar.GetBottom() - hpH;
    if (v.an > 0) {  // броня: блоки щита, значение 0..100% раскладывается по блокам
        REAL ay = hy - gap - arH, bg = 1.5f * k, sw = (bar.Width - bg * (v.an - 1)) / v.an;
        // закрасить часть [p0, p1] (в процентах) по блокам
        auto paint = [&](float p0, float p1, const Color& c) {
            if (p1 <= p0) return;
            SolidBrush b(c);
            for (int i = 0; i < v.an; ++i) {
                float b0 = 100.0f * i / v.an, b1 = 100.0f * (i + 1) / v.an;
                float a0 = max(p0, b0), a1 = min(p1, b1);
                if (a1 <= a0) continue;
                REAL x = bar.X + i * (sw + bg);
                g.FillRectangle(&b, RectF(x + sw * (a0 - b0) / (b1 - b0), ay, sw * (a1 - a0) / (b1 - b0), arH));
            }
        };
        paint(0, 100, empty);
        float f = vaFill(v.ar, now), tr = vaTrail(v.ar, now);
        if (tr > f) {  // потерянная броня: белая вспышка, тает вместе со следом
            float t = fx01((float)(now - v.ar.dmgT) / (VIT_HOLD + VIT_DRAIN));
            paint(f, tr, fxA(fxMix(white, arC, fx01(t * 2)), 1 - 0.6f * t));
        }
        paint(0, f, arC);
        if (v.ar.healT && now - v.ar.healT < VIT_HEALGLOW) {  // починка: прибавка вспыхивает белым и наливается цветом
            float t = (float)(now - v.ar.healT) / VIT_HEALGLOW;
            paint(v.ar.from, f, fxA(white, 0.8f * (1 - fxEase(t))));
        }
    }
    // здоровье
    SolidBrush eb(empty);
    g.FillRectangle(&eb, RectF(bar.X, hy, bar.Width, hpH));
    bool low = v.hp.v <= 30;
    Color hpc = low && !g_look[E_FR_HP].hasColor ? P.bad : lookColor(E_FR_HP);
    if (low) {  // мягкая пульсация, период 1,2 с
        float ph = (float)(now % 1200) / 1200.0f;
        hpc = fxMix(hpc, white, 0.25f * (0.5f - 0.5f * cosf(ph * 6.2832f)));
    }
    float fill = vaFill(v.hp, now), tr = vaTrail(v.hp, now);
    if (tr > fill) {  // след урона: сначала вспышка, потом светло-красный
        ULONGLONG t = now - v.hp.dmgT;
        Color tc = fxMix(white, Color(255, 255, 120, 110), fx01((float)t / 120.0f));
        SolidBrush tb(fxA(tc, t < VIT_HOLD ? 0.95f : 0.8f));
        g.FillRectangle(&tb, RectF(bar.X + bar.Width * fill / 100, hy, bar.Width * (tr - fill) / 100, hpH));
    }
    if (fill > 0) {
        SolidBrush hb(hpc);
        g.FillRectangle(&hb, RectF(bar.X, hy, max(1.5f * k, bar.Width * fill / 100), hpH));
    }
    if (v.hp.healT && now - v.hp.healT < VIT_HEALGLOW) {  // прибавка подсвечена зеленым, по заливке - блик
        float t = (float)(now - v.hp.healT) / VIT_HEALGLOW;
        REAL x0 = bar.X + bar.Width * v.hp.from / 100, x1 = bar.X + bar.Width * fill / 100;
        if (x1 > x0) {
            SolidBrush gb(fxA(P.go, 0.85f * (1 - fxEase(t))));
            g.FillRectangle(&gb, RectF(x0, hy, x1 - x0, hpH));
        }
        RectF hr(bar.X, hy - 1 * k, max(2.0f, bar.Width * fill / 100), hpH + 2 * k);
        fxGlint(g, hr, 0, fx01(t * 1.3f), white, 1 - t);
    }
}

// фон "Золотое стекло": светлый верх, теплый низ, кант и блик по верхней кромке
static void fxGoldGlass(Graphics& g, const RectF& fr, REAL rad, const Color& c, float a) {
    if (a <= 0.01f) return;
    GraphicsPath p;
    roundPath(p, fr.X, fr.Y, fr.Width, fr.Height, rad);
    LinearGradientBrush lb(PointF(0, fr.Y - 1), PointF(0, fr.GetBottom() + 1), Color(0, 0, 0, 0), Color(0, 0, 0, 0));
    Color cols[3] = {Color((BYTE)(46 * a), 255, 240, 200), fxA(withA(c, 18), a), fxA(withA(c, 31), a)};
    REAL pos[3] = {0, 0.55f, 1};
    lb.SetInterpolationColors(cols, pos, 3);
    g.FillPath(&lb, &p);
    PixelOffsetMode pom = g.GetPixelOffsetMode();
    g.SetPixelOffsetMode(PixelOffsetModeHalf);
    strokeRound(g, fxA(withA(c, 95), a), 1.0f, fr, rad);
    Pen hp(Color((BYTE)(200 * a), 255, 235, 180), 1.0f);
    g.DrawLine(&hp, fr.X + rad, fr.Y + 1, fr.GetRight() - rad, fr.Y + 1);
    g.SetPixelOffsetMode(pom);
}

// весь эффект строки. Возвращает ширину, занятую сердцем справа (0 - сердца нет)
static REAL rowFxDraw(Graphics& g, const RectF& fr, REAL k, const RowFx& f, bool same, const Color& gold, ULONGLONG now) {
    REAL rad = 6 * k;
    float ko = rowFxKo(f, now);
    float intro = same && f.sameT0 ? fx01((float)(now - f.sameT0) / 600.0f) : (same ? 1.0f : 0.0f);
    fxGoldGlass(g, fr, rad, gold, intro * (1 - ko));
    // красное состояние + "Кардиограмма": линия ЭКГ бежит по строке слева направо,
    // 2 комплекса на ширину строки, проход за 2.2 с -> удар раз в 1.1 с; сердце и рамка бьются на пике R
    float beat = 0;
    const float ECG_SWEEP = 2200.0f;
    REAL ex0 = fr.X + 4 * k, ex1 = fr.GetRight() - 30 * k, ew = ex1 - ex0;
    float head = 0;  // позиция "пера" 0..1
    auto ecgWave = [](float u) {  // один комплекс PQRST, u 0..1
        auto gs = [](float x, float m, float s) { return expf(-(x - m) * (x - m) / (2 * s * s)); };
        return 0.12f * gs(u, 0.15f, 0.03f) - 0.14f * gs(u, 0.30f, 0.008f) + 1.0f * gs(u, 0.33f, 0.011f) - 0.35f * gs(u, 0.365f, 0.01f) + 0.22f * gs(u, 0.56f, 0.05f);
    };
    if (f.down) {
        head = fmodf((float)(now - f.downT0), ECG_SWEEP) / ECG_SWEEP;
        float u = fmodf(head * 2, 1.0f);  // фаза внутри текущего комплекса
        float d = u - 0.335f;
        beat = d >= 0 ? expf(-d / 0.06f) : expf(-d * d / 0.0004f);  // резкий удар на пике R и спад
    }
    if (ko > 0.01f) {
        fillRound(g, fxA(lookColor(E_FR_KOBG), ko), fr, rad);
        PixelOffsetMode pom = g.GetPixelOffsetMode();
        g.SetPixelOffsetMode(PixelOffsetModeHalf);
        strokeRound(g, fxA(lookColor(E_FR_KOBORDER), ko * (0.7f + 0.3f * fx01(beat))), 1.0f, fr, rad);
        g.SetPixelOffsetMode(pom);
    }
    float ecgA = f.down ? fx01((float)(now - f.downT0 - 500) / 500.0f) * ko : ko;  // появляется после перехода, при подъеме гаснет
    if (ecgA > 0.01f && ew > 20) {
        if (!f.down) head = 1.0f;  // подъем: линия замирает и тает
        Color lc = lookColor(E_FR_KOHEART);
        REAL my = fr.Y + fr.Height * 0.62f, amp = fr.Height * 0.42f, step = max(1.0f, 1.5f * k * 0.5f);
        REAL hx = ex0 + ew * head, trail = ew * 0.7f;
        Region old;
        g.GetClip(&old);
        GraphicsPath clip;
        roundPath(clip, fr.X, fr.Y, fr.Width, fr.Height, rad);
        g.SetClip(&clip, CombineModeIntersect);
        Pen glow(Color(0, 0, 0, 0), 3.2f * k * 0.5f + 1.5f), ln(Color(0, 0, 0, 0), max(1.0f, 0.65f * k));
        glow.SetStartCap(LineCapRound);
        glow.SetEndCap(LineCapRound);
        ln.SetStartCap(LineCapRound);
        ln.SetEndCap(LineCapRound);
        Color redc = lookColor(E_FR_KOBORDER);
        PointF prev;
        bool havePrev = false;
        for (REAL x = ex0; x <= ex1; x += step) {
            float u = fmodf((x - ex0) / ew * 2, 1.0f);
            PointF p(x, my - amp * ecgWave(u));
            REAL dist = hx - x;
            if (dist < 0) dist += ew;  // хвост с прошлого прохода
            float a = dist <= trail ? powf(1 - dist / trail, 1.6f) : 0;
            if (havePrev && a > 0.02f) {
                glow.SetColor(fxA(withA(redc, 90), a * ecgA));
                ln.SetColor(fxA(withA(lc, 170), a * ecgA));
                g.DrawLine(&glow, prev, p);
                g.DrawLine(&ln, prev, p);
            }
            prev = p;
            havePrev = true;
        }
        if (f.down) {  // светящееся "перо"
            float u = fmodf(head * 2, 1.0f);
            REAL py = my - amp * ecgWave(u);
            fillCircle(g, fxA(withA(redc, 120), ecgA), hx, py, 3.2f * k);
            fillCircle(g, fxA(withA(lc, 255), ecgA), hx, py, 1.3f * k);
        }
        g.SetClip(&old);
    }
    // блики
    if (f.down && now - f.downT0 < FX_KO) {
        float t = (float)(now - f.downT0) / FX_KO;
        fxGlint(g, fr, rad, fxEase(t), Color(255, 255, 90, 80), fx01((1 - t) / 0.1f));
    } else if (!f.down && f.upT0 && now - f.upT0 < FX_KO && same) {
        float t = (float)(now - f.upT0) / FX_KO;
        fxGlint(g, fr, rad, fxEase(t), gold, fx01((1 - t) / 0.1f));
    } else if (!f.down && f.sameT0 && now - f.sameT0 < FX_SAME) {
        float t = (float)(now - f.sameT0) / FX_SAME;
        fxGlint(g, fr, rad, fxEase(t), gold, fx01((1 - t) / 0.1f));
    }
    if (ko <= 0.01f) return 0;
    // сердце: при нокауте "выпрыгивает" (0 -> 1.25 -> 1), потом бьется; при подъеме сжимается и гаснет
    float s = 1;
    if (f.down) {
        float t = (float)(now - f.downT0);
        s = t < 250 ? t / 250 * 1.25f : t < 450 ? 1.25f - 0.25f * (t - 250) / 200 : 1.0f;
        s *= 1 + 0.16f * fx01(beat);
    } else s = ko;
    if (s > 0.02f)
        drawBrokenHeart(g, fr.GetRight() - 14 * k, fr.Y + fr.Height / 2 + 0.5f * k, 12 * k * s, fxA(lookColor(E_FR_KOHEART), ko), fxA(lookColor(E_FR_KOBG), ko));
    return 18 * k;
}


// ---- рамка "В твоем рейде" сверху списка друзей ----
// появление: "Две кометы" - от середины верха контур прорисовывается в обе стороны, по линии бегут
// световые импульсы (белые отрезки), встречаются внизу вспышкой; затем по заголовку 5 с идет блик.
// друг попадает в рамку "Магнитом": разгоняется к своему месту, рамка пружинит при прилете.
// все размеры - в единицах панели (умножаются на k)
struct RowLay { float y = -1, from = 0, to = 0; ULONGLONG t0 = 0; int dur = 0; bool enter = false, grp = false; };
static std::map<std::wstring, RowLay> g_rowLay;
// состояние золотой рамки "В ТВОЁМ РЕЙДЕ" - свой экземпляр на каждое окно (панель друзей и отдельный оверлей "в рейде")
struct GrpAnim { int n = 0; float h = 0, a = 0; ULONGLONG t0 = 0, bounce = 0, last = 0; };
static GrpAnim g_fpGrp;   // панель друзей (после разделения золотой рамки в ней нет)
static GrpAnim g_rsGrp;   // отдельный оверлей "в рейде"
static const int GRP_HEAD = 14, GRP_PAD = 4, GRP_APPEAR = 1000, GRP_ENTER = 900, GRP_MOVE = 600;
static const float GRP_Y0 = PN_TOP - 2;

static float grpEaseOut(float t) { return 1 - (1 - t) * (1 - t) * (1 - t); }
static float rowLayY(const RowLay& L, ULONGLONG now) {
    if (!L.t0 || now >= L.t0 + L.dur) return L.y;
    if (now < L.t0) return L.from;
    float p = fx01((float)(now - L.t0) / L.dur);
    float e = L.enter ? p * p * p : grpEaseOut(p);  // "Магнит" - с разгоном
    return L.from + (L.to - L.from) * e;
}

static bool grpLayoutUpdate(std::vector<FrRow>& rows, ULONGLONG now, GrpAnim& G, float oy, float& rowsU) {
    // порядок: сначала друзья в твоем рейде (кто раньше попал - выше), остальные как были
    std::stable_sort(rows.begin(), rows.end(), [](const FrRow& a, const FrRow& b) {
        if ((a.same != 0) != (b.same != 0)) return a.same != 0;
        if (a.same) return g_rowFx[a.id].sameT0 < g_rowFx[b.id].sameT0;
        return false;
    });
    int n = 0;
    for (auto& r : rows) n += r.same ? 1 : 0;
    bool first = G.n == 0 && n > 0;
    if (first) G.t0 = now;
    G.n = n;
    bool busy = false;
    int gi = 0, ri = 0;
    for (auto& r : rows) {
        float to = r.same ? oy + GRP_HEAD + gi++ * 22 : oy + (n ? GRP_HEAD + n * 22 + GRP_PAD * 2 : 0) + ri++ * 22;
        RowLay& L = g_rowLay[r.id];
        bool joined = r.same && !L.grp;  // только что попал в твой рейд
        L.grp = r.same != 0;
        if (L.y < 0) { L.y = to; continue; }
        if (fabsf(L.to - to) > 0.01f || (L.t0 == 0 && fabsf(L.y - to) > 0.01f)) {
            float cur = rowLayY(L, now);
            bool enter = joined || (L.t0 && L.enter && r.same);  // летит в рамку "магнитом"
            L.from = cur;
            L.to = to;
            L.y = to;
            L.enter = enter;
            L.dur = enter ? GRP_ENTER : GRP_MOVE;
            L.t0 = now + (enter && first ? 350 : 0);  // первый друг ждет, пока прорисуется рамка
        }
        if (L.t0 && now >= L.t0 + L.dur) {
            if (L.enter) G.bounce = now;  // прилетел - рамка пружинит
            L.t0 = 0;
        }
        if (L.t0) busy = true;
    }
    // высота рамки и ее прозрачность - плавно (экспонента по времени)
    float dt = G.last ? (float)min<ULONGLONG>(now - G.last, 100) : 16;
    G.last = now;
    float target = n ? (float)(GRP_HEAD + n * 22 + GRP_PAD) : 0, a = 1 - expf(-dt / 90.0f);
    if (n && G.h < 1) G.h = target;  // первая рамка сразу нужного размера - ее "рисуют" кометы
    G.h += (target - G.h) * a;
    if (fabsf(target - G.h) < 0.05f) G.h = target;
    G.a += ((n ? 1.0f : 0.0f) - G.a) * a;
    if (fabsf((n ? 1.0f : 0.0f) - G.a) < 0.01f) G.a = n ? 1.0f : 0.0f;
    if (!n && G.a == 0) G.h = 0;
    busy |= G.h != target || (G.a != 0 && G.a != 1);
    busy |= G.t0 && now - G.t0 < GRP_APPEAR + 5600;
    busy |= G.bounce && now - G.bounce < 350;
    // высота панели: по нижней строке (с учетом летящих) и рамке
    float bottom = oy + 22;
    for (auto& r : rows) bottom = max(bottom, max(g_rowLay[r.id].y, rowLayY(g_rowLay[r.id], now)) + 22);
    if (G.a > 0) bottom = max(bottom, oy + G.h + GRP_PAD);
    rowsU = max(1.0f, (bottom - oy) / 22.0f);
    return busy;
}

static void fxGlow(Graphics& g, REAL cx, REAL cy, REAL r, float a) {
    if (a <= 0.01f || r < 0.5f) return;
    GraphicsPath p;
    p.AddEllipse(cx - r, cy - r, 2 * r, 2 * r);
    PathGradientBrush pb(&p);
    pb.SetCenterColor(Color((BYTE)(255 * fx01(a)), 255, 250, 220));
    Color e(0, 255, 196, 46);
    INT c = 1;
    pb.SetSurroundColors(&e, &c);
    g.FillPath(&pb, &p);
}

// половина контура скругленного прямоугольника: от середины верха до середины низа, по часовой (cw) или против
static void grpHalfPath(GraphicsPath& p, REAL x, REAL y, REAL w, REAL h, REAL r, bool cw) {
    if (r * 2 > h) r = h / 2;
    REAL cx = x + w / 2, d = r * 2;
    if (cw) {
        p.AddLine(cx, y, x + w - r, y);
        p.AddArc(x + w - d, y, d, d, 270, 90);
        p.AddLine(x + w, y + r, x + w, y + h - r);
        p.AddArc(x + w - d, y + h - d, d, d, 0, 90);
        p.AddLine(x + w - r, y + h, cx, y + h);
    } else {
        p.AddLine(cx, y, x + r, y);
        p.AddArc(x, y, d, d, 270, -90);
        p.AddLine(x, y + r, x, y + h - r);
        p.AddArc(x, y + h - d, d, d, 180, -90);
        p.AddLine(x + r, y + h, cx, y + h);
    }
}
// точка на половине контура (без учета скругления - для головы импульса хватает)
static PointF grpPt(REAL x, REAL y, REAL w, REAL h, REAL s, int dir) {
    REAL hw = w / 2;
    if (s < hw) return PointF(x + hw + dir * s, y);
    if (s < hw + h) return PointF(dir > 0 ? x + w : x, y + (s - hw));
    return PointF(x + hw + dir * (hw - (s - hw - h)), y + h);
}

static void grpFrameDraw(Graphics& g, int w, REAL k, Font& font, ULONGLONG now, const GrpAnim& G, float oy) {
    if (G.a <= 0.01f || G.h < 2) return;
    Color gold = lookColor(E_FR_SAME);
    REAL x = 3.5f * k, y = oy * k - 0.5f, fw = w - 7 * k, fh = G.h * k, rad = 8 * k;
    x = floorf(x) + 0.5f;
    y = floorf(y) + 0.5f;
    float pulse = G.bounce && now - G.bounce < 350 ? 1 - (float)(now - G.bounce) / 350 : 0;
    if (pulse > 0) { REAL d = pulse * 2 * k; x -= d; y -= d * 0.5f; fw += 2 * d; fh += d; }
    float t = G.t0 ? fx01((float)(now - G.t0) / GRP_APPEAR) : 1, e = fxEase(t);
    float A = G.a;
    // фон
    {
        GraphicsPath p;
        roundPath(p, x, y, fw, fh, rad);
        LinearGradientBrush lb(PointF(0, y - 1), PointF(0, y + fh + 1), fxA(withA(gold, 26), e * A), fxA(withA(gold, 8), e * A));
        g.FillPath(&lb, &p);
    }
    PixelOffsetMode pom = g.GetPixelOffsetMode();
    g.SetPixelOffsetMode(PixelOffsetModeHalf);
    if (t >= 1) {
        strokeRound(g, fxA(gold, 0.95f * A), 1.0f, RectF(x, y, fw, fh), rad);
    } else {
        // две кометы: каждая прорисовывает свою половину контура
        REAL half = fw / 2 + fh + fw / 2, s = half * e;
        for (int dir = 1; dir >= -1; dir -= 2) {
            GraphicsPath hp;
            grpHalfPath(hp, x, y, fw, fh, rad, dir > 0);
            Pen pen(fxA(gold, 0.95f * A), 1.0f);
            REAL dash[2] = {max(0.01f, s), half * 2 + 10};
            pen.SetDashPattern(dash, 2);
            g.DrawPath(&pen, &hp);
            // голова - "Световой импульс": белый отрезок бежит по линии и тает к хвосту
            float ha = t < 0.92f ? 1 : 1 - (t - 0.92f) / 0.08f;
            REAL len = 23 * k;
            for (int i = 0; i < 16; i++) {
                REAL s1 = s - len * i / 16, s2 = s - len * (i + 1) / 16;
                if (s2 < 0) break;
                float kk = 1 - i / 16.0f, a = ha * (kk > 0.15f ? 1 : kk / 0.15f) * 0.95f;
                Pen hpn(Color((BYTE)(255 * fx01(a * A)), 255, 255, 255), max(1.2f, 1.2f * k * (1 - i / 20.0f)));
                hpn.SetStartCap(LineCapRound);
                hpn.SetEndCap(LineCapRound);
                g.DrawLine(&hpn, grpPt(x, y, fw, fh, s1, dir), grpPt(x, y, fw, fh, s2, dir));
            }
            PointF hd = grpPt(x, y, fw, fh, s, dir);
            fxGlow(g, hd.X, hd.Y, 2.5f * k, 0.7f * ha * A);
        }
        if (t > 0.88f) fxGlow(g, x + fw / 2, y + fh, (13 * (1 - (t - 0.88f) / 0.12f) + 2) * k, 0.85f * A);  // встреча внизу
    }
    if (t >= 1 && G.t0 && now - G.t0 < GRP_APPEAR + 300) {  // догорает вспышка встречи
        float q = (float)(now - G.t0 - GRP_APPEAR) / 300;
        fxGlow(g, x + fw / 2, y + fh, 15 * (1 - q) * k, 0.7f * (1 - q) * A);
    }
    g.SetPixelOffsetMode(pom);
    // блик по заголовку рамки - тот же, что у строки, 5 с
    if (G.t0 && now - G.t0 > GRP_APPEAR * 6 / 10 && now - G.t0 < GRP_APPEAR * 6 / 10 + 5000) {
        float tt = (float)(now - G.t0 - GRP_APPEAR * 6 / 10) / 5000;
        fxGlint(g, RectF(x, y, fw, min(fh, (GRP_HEAD + 2) * k)), rad, fxEase(tt), gold, fx01((1 - tt) / 0.1f) * 0.8f * A);
    }
    wchar_t lb[64];
    swprintf(lb, 64, T(L"В ТВОЁМ РЕЙДЕ · %d"), max(1, G.n));
    drawTextIn(g, lb, &font, fxA(gold, fx01((t - 0.3f) * 2) * A), RectF(x + 7 * k, y, fw - 14 * k, GRP_HEAD * k));
}

static void panelPaint(Graphics& g, const std::vector<FrRow>& rows, int total, int w, int h, REAL k, bool unlocked, bool raidOnly, GrpAnim& G, float oy, int unpinBtn = 0) {
    OvPal ovp;  // оверлей друзей не зависит от темы программы
    ULONGLONG fxNow = GetTickCount64();
    const Pal& P = pal();
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    g.Clear(Color(0, 0, 0, 0));
    RectF card(0.5f, 0.5f, (REAL)w - 1, (REAL)h - 1);
    // единая панель: скругление только внешних углов + шов (друзья или рейд - по флагам g_ms)
    bool mOn = cfg.mergeDock && (raidOnly ? g_merge.rIn : g_merge.fIn);
    bool mRT = raidOnly ? g_merge.rRoundTop : g_merge.fRoundTop;
    bool mRB = raidOnly ? g_merge.rRoundBot : g_merge.fRoundBot;
    bool mSeam = raidOnly ? g_merge.rSeamTop : g_merge.fSeamTop;
    // "Стекло", как у таймера: градиент сверху вниз, свечение акцента у верхнего края, рамка-подсветка
    {
        GraphicsPath cp;
        if (mOn) {  // на шве заливка до самого края окна - блок литой, без прозрачной полоски
            REAL ft = mRT ? 0.5f : 0.0f, fb = mRB ? (REAL)h - 0.5f : (REAL)h;
            roundPathTB(cp, 0.5f, ft, (REAL)w - 1.0f, fb - ft, 14 * k, mRT, mRB);
        } else roundPath(cp, card.X, card.Y, card.Width, card.Height, 14 * k);
        Color bc = P.bg;
        auto mix = [](const Color& c, int d, BYTE a) {
            return Color(a, (BYTE)max(0, min(255, c.GetR() + d)), (BYTE)max(0, min(255, c.GetG() + d)), (BYTE)max(0, min(255, c.GetB() + d)));
        };
        if (lookOwn(E_FR_BG)) {  // свой цвет фона панели (не при «Тема и на оверлеях»)
            SolidBrush sb(Color(g_look[E_FR_BG].color));
            g.FillPath(&sb, &cp);
        } else {
            LinearGradientBrush lg(PointF(0, 0), PointF(0, (REAL)h + 1), mix(bc, P.dark ? 12 : 4, 235), mix(bc, P.dark ? -2 : -6, 240));
            g.FillPath(&lg, &cp);
        }
        ovThemeAur(g, &cp, (REAL)w, (REAL)h);  // «Тема на оверлеях»: сияния темы
        ovSnow(g, &cp, (REAL)w, (REAL)h, k, 29);  // новогоднее оформление: снег под строками
        Region old;
        g.GetClip(&old);
        g.SetClip(&cp);
        GraphicsPath gp;
        gp.AddEllipse((REAL)w * 0.1f, -26 * k, (REAL)w * 0.8f, 46 * k);
        PathGradientBrush pg(&gp);
        Color cen(P.dark ? 40 : 24, P.accent.GetR(), P.accent.GetG(), P.accent.GetB()), edge(0, P.accent.GetR(), P.accent.GetG(), P.accent.GetB());
        pg.SetCenterColor(cen);
        INT n = 1;
        pg.SetSurroundColors(&edge, &n);
        g.FillPath(&pg, &gp);
        g.SetClip(&old);
    }
    if (unlocked) strokeRound(g, P.accent, 1.5f * k, card, 14 * k, true);  // пунктир: можно двигать
    else if (lookOwn(E_FR_BORDER)) {  // своя рамка панели
        if (Color(g_look[E_FR_BORDER].color).GetA()) strokeRound(g, Color(g_look[E_FR_BORDER].color), 1.0f, card, 14 * k);
    } else if (mOn) {  // единая панель: боковой контур однотонный (без затухания в секции), линия вдоль всего блока сплошная
        Pen bp(P.dark ? Color(72, 255, 255, 255) : Color(48, 0, 0, 0), 1.0f);
        drawMergeBorder(g, bp, (REAL)w, (REAL)h, 14 * k, mRT, mRB);
    } else {
        LinearGradientBrush fb(PointF(0, -1), PointF(0, (REAL)h + 1), P.dark ? Color(80, 255, 255, 255) : Color(60, 0, 0, 0),
                               P.dark ? Color(14, 255, 255, 255) : Color(20, 0, 0, 0));
        Pen bp(&fb, 1.0f);
        GraphicsPath cp2;
        roundPath(cp2, card.X, card.Y, card.Width, card.Height, 14 * k);
        g.DrawPath(&bp, &cp2);
    }
    if (mOn && mSeam) mergeSeam(g, (REAL)w, k);  // тонкая линия-шов по верхнему краю
    ovIce(g, (REAL)w, 14 * k, k, 13);  // новогоднее оформление: льдинки по верхнему краю
    if (!raidOnly && !mOn && g_pnFlash > 0.01f) {  // вспышка после прикрепления: рамка и заливка акцентом; в единой панели не рисуем (скруглённая рамка ломает форму блока)
        fillRound(g, withA(P.accent, (BYTE)(46 * g_pnFlash)), card, 14 * k);
        strokeRound(g, withA(P.accent, (BYTE)(255 * g_pnFlash)), 2.2f * k, RectF(card.X + k, card.Y + k, card.Width - 2 * k, card.Height - 2 * k), 13 * k);
    }
    if (unpinBtn) {  // рейд-оверлей прикреплён: значок цепочки справа вверху - нажатие открепляет
        bool hot = unpinBtn == 2;
        REAL cx = w - 18 * k, cy = 15 * k;
        if (hot) fillCircle(g, withA(P.bad, 70), cx, cy, 11 * k);
        Pen lp(hot ? Color(255, 255, 255, 255) : withA(P.accent, 230), 1.4f * k);
        GraphicsPath a, b;
        roundPath(a, cx - 7 * k, cy - 3 * k, 8 * k, 6 * k, 3 * k);
        roundPath(b, cx - 1 * k, cy - 3 * k, 8 * k, 6 * k, 3 * k);
        g.DrawPath(&lp, &a);
        g.DrawPath(&lp, &b);
    }
    // шрифты и цвета - из "Внешний вид -> Друзья"
    FontFamily *ffh, *ffn, *ffs;
    INT sth, stn, sts;
    elemFamily(E_FR_HEAD, ffh, sth);
    elemFamily(E_FR_NICK, ffn, stn);
    elemFamily(E_FR_STAT, ffs, sts);
    auto fsz = [&](int e) { return ELEM[e].baseSize * g_look[e].size / 100.0f * k; };
    Font fh(ffh, fsz(E_FR_HEAD), sth, UnitPixel), fn(ffn, fsz(E_FR_NICK), stn, UnitPixel), fs(ffs, fsz(E_FR_STAT), sts, UnitPixel);
    Color nickC = lookColor(E_FR_NICK), headC = lookColor(E_FR_HEAD);
    bool statOwn = g_look[E_FR_STAT].hasColor != 0;
    Color sameC = lookColor(E_FR_SAME);
    auto statC = [&](const FrRow& r) { return r.same ? sameC : statOwn ? Color(g_look[E_FR_STAT].color) : frRowColor(P, r); };
    REAL rh = 22 * k;
    if (!raidOnly) {
    int online = (int)rows.size();
    // сверху - я: аватарка, ник и мой статус (в рейде / в Сперанце / в игре / в сети)
    {
        FrRow me = frMe();
        accLock();
        me.nick = g_accNick;
        me.av = g_accAvatar;
        accUnlock();
        REAL y0 = 5 * k;
        RectF av(10 * k, y0 + 3 * k, rh - 6 * k, rh - 6 * k);
        Color rc = statC(me);
        Color ring = frRowColor(P, me);
        REAL hr = 0;
        REAL tr = w - (g_pnDock && unlocked ? 38 : 12) * k - hr;  // справа может быть значок цепочки
        frAvatar(g, P, me.av, me.nick, av, &ring, false);
        std::wstring t = frStText(me);
        REAL tw = min(150 * k, w * 0.5f), nx = av.GetRight() + 7 * k;
        REAL nw = max(20 * k, w - nx - tw - (g_pnDock && unlocked ? 36 : 10) * k - hr);
        drawTextIn(g, me.nick.c_str(), &fn, nickC, RectF(nx, y0, nw, rh));
        Color mc = rc;
        drawTextIn(g, t.c_str(), &fs, mc, RectF(tr - tw, y0, tw, rh), 2);
        fillCircle(g, mc, tr - min(tw, textW(g, t.c_str(), &fs)) - 6 * k, y0 + rh / 2, 2.8f * k);
        Pen sp(P.dark ? Color(28, 255, 255, 255) : Color(22, 0, 0, 0), 1.0f);
        g.DrawLine(&sp, 10 * k, 30 * k, w - 10 * k, 30 * k);
    }
    wchar_t hd[64];
    swprintf(hd, 64, T(L"ДРУЗЬЯ · %d из %d в сети"), online, total);
    drawTextIn(g, hd, &fh, headC, RectF(12 * k, 32 * k, w - 24 * k, 18 * k));
    if (rows.empty()) {
        if (g_ovlList.empty()) {  // список не настроен - подсказка (крупнее, с переносом на две строки)
            drawTextIn(g, T(L"Тут пока никого нет"), &fn, P.text, RectF(10 * k, (PN_TOP + 2) * k, w - 20 * k, 22 * k), 1);
            drawWrap(g, T(L"Настройки → Оверлей → Настроить список"), &fs, P.muted, RectF(10 * k, (PN_TOP + 24) * k, w - 20 * k, 40 * k), 1);
        } else drawTextIn(g, T(L"никого нет в сети"), &fs, P.muted, RectF(12 * k, (PN_TOP - 2) * k, w - 24 * k, rh), 1);
        return;
    }
    }  // !raidOnly
    else if (rows.empty()) {  // рейд-окно пустое: в режиме перемещения показываем заглушку, чтобы заранее выбрать место
        if (unlocked) {
            drawTextIn(g, L"Оверлей рейда", &fn, nickC, RectF(12 * k, (oy + 2) * k, w - 24 * k, 22 * k), 1);
            drawWrap(g, L"здесь появятся те, кто с тобой в рейде", &fs, P.muted, RectF(10 * k, (oy + 26) * k, w - 20 * k, 40 * k), 1);
        }
        return;
    }
    REAL y = 0;
    grpFrameDraw(g, w, k, fh, fxNow, G, oy);
    // летящие в рамку - поверх остальных
    std::vector<const FrRow*> ord;
    for (auto& r : rows) if (!g_rowLay[r.id].enter || !g_rowLay[r.id].t0) ord.push_back(&r);
    for (auto& r : rows) if (g_rowLay[r.id].enter && g_rowLay[r.id].t0) ord.push_back(&r);
    for (auto* rp : ord) {
        const FrRow& r = *rp;
        y = rowLayY(g_rowLay[r.id], fxNow) * k;
        RectF av(10 * k, y + 3 * k, rh - 6 * k, rh - 6 * k);
        Color rc = r.same ? sameC : frRowColor(P, r);
        std::wstring t = frStText(r);
        // фон строки: "Золотое стекло" в одном рейде, красный при нокауте, с анимацией переходов
        // по целым пикселям +0.5: тонкая линия ровная, без "лесенки" и размытия
        RectF fr(floorf(5 * k) + 0.5f, floorf(y + 1.5f * k) + 0.5f, floorf(w - 10 * k), floorf(rh - 3 * k));
        REAL hr = rowFxDraw(g, fr, k, g_rowFx[r.id], r.same != 0, sameC, fxNow);  // место под сердце
        frAvatar(g, P, r.av, r.nick, av, &rc, false);
        // под статус резервируем ровно по ширине текста (+ место под точку), а не фикс. 150*k/половину окна -
        // иначе ник сильно обрезался «до надписи в сети»; теперь ник тянется почти до самого статуса
        REAL tw = min(w * 0.5f, textW(g, t.c_str(), &fs) + 14 * k), nx = av.GetRight() + 7 * k, nw = max(20 * k, w - nx - tw - 10 * k - hr);
        // нокнут: надпись и точка плавно становятся белыми
        float kom = rowFxKo(g_rowFx[r.id], fxNow);
        Color stc = fxMix(statC(r), Color(255, 255, 255, 255), kom), dotc = fxMix(statC(r), Color(255, 255, 255, 255), kom);
        // в одном рейде "играет с тобой" не пишем - и так видно по золотой строке и рамке "В ТВОЕМ РЕЙДЕ"
        bool noText = r.same && t == T(L"играет с тобой") && kom < 0.5f;
        if (noText) tw = 0, nw = max(20 * k, w - nx - 10 * k - hr);
        bool vit = r.same && kom < 0.5f && g_vit[r.id].hp.v >= 0;
        REAL ny = vit ? y - 3.5f * k : y;  // с полосками ник чуть выше, полоски под ним
        drawTextIn(g, r.nick.c_str(), &fn, nickC, RectF(nx, ny, nw, rh));
        if (r.idle) drawZzz(g, nx + min(nw, textW(g, r.nick.c_str(), &fn)) + 3 * k, ny + rh / 2, 10 * k, withA(P.muted, 200));
        if (vit) {
            REAL bx1 = w - 12 * k - hr - (noText ? 0 : tw + 12 * k);
            vitDraw(g, P, RectF(nx, y + 13 * k, max(20 * k, bx1 - nx), 6.7f * k), k, r, fxNow);
        }
        if (!noText) {
            drawTextIn(g, t.c_str(), &fs, stc, RectF(w - 12 * k - tw - hr, y, tw, rh), 2);
            // точка статуса - слева от надписи, на одной линии с ней (цвет статуса - всегда по состоянию)
            fillCircle(g, dotc, w - 12 * k - hr - min(tw, textW(g, t.c_str(), &fs)) - 6 * k, y + rh / 2, 2.8f * k);
        }
        y += rh;
    }
}

// меню панели (правая кнопка, когда оверлей откреплен)
static void panelMenu() {
    wchar_t hk[64] = L"", hide[128];
    if (g_act[A_FRIENDS].vk) hotkeyName(g_act[A_FRIENDS].mods, g_act[A_FRIENDS].vk, hk, 64);
    swprintf(hide, 128, T(L"Скрыть список друзей%ls%ls%ls"), hk[0] ? L" (" : L"", hk, hk[0] ? L")" : L"");
    std::vector<PopItem> items(4);
    items[0].text = T(L"Открыть окно друзей");
    items[0].icon = 0xE716;
    if (g_pnDock) { items[1].text = T(L"Открепить от таймера"); items[1].icon = 0xE77A; }
    else { items[1].text = T(L"Прикрепить: перетащите к таймеру"); items[1].icon = 0xE71B; items[1].disabled = true; }
    items[2].sep = true;
    items[3].text = hide;
    items[3].icon = 0xED1A;
    int c = appMenu(nullptr, items);
    if (c == 0) showFriends();
    else if (c == 1) panelUndock();
    else if (c == 3) friendsPanelToggle();
}

static LRESULT CALLBACK panelProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_NCHITTEST: {
        if (cfg.locked) return HTTRANSPARENT;
        if (g_pnDock) return HTCLIENT;  // прикреплена: перетаскиваем сами - вместе с таймером
        POINT sp = {(short)LOWORD(lp), (short)HIWORD(lp)};
        return HTCLIENT;  // края - размер, остальное - перемещение (начинается в WM_MOUSEMOVE после сдвига мыши)
    }
    case WM_SETCURSOR: {
        if (LOWORD(lp) != HTCLIENT) break;
        POINT sp;
        GetCursorPos(&sp);
        int e = (cfg.mergeDock && g_merge.fIn) ? 0 : (g_pnEdges ? g_pnEdges : panelHitEdges(w, sp));
        LPCWSTR c = IDC_SIZEALL;
        if (e == (EDGE_L | EDGE_T) || e == (EDGE_R | EDGE_B)) c = IDC_SIZENWSE;
        else if (e == (EDGE_R | EDGE_T) || e == (EDGE_L | EDGE_B)) c = IDC_SIZENESW;
        else if (e & (EDGE_L | EDGE_R)) c = IDC_SIZEWE;
        else if (e) c = IDC_SIZENS;
        SetCursor(LoadCursorW(nullptr, c));
        return TRUE;
    }
    case WM_LBUTTONDOWN: {
        if (cfg.locked) return 0;
        POINT sp;
        GetCursorPos(&sp);
        // прикреплённую панель тоже тащим системой - при сдвиге она отцепится (WM_ENTERSIZEMOVE), как у рейда
        g_pnEdges = panelHitEdges(w, sp);
        if (cfg.mergeDock && g_merge.fIn) g_pnEdges = 0;  // в единой панели секция не меняет размер отдельно - только весь блок
        if (!g_pnEdges) { g_pnPress = true; g_pnPressPt = sp; SetCapture(w); return 0; }  // перемещение - после сдвига мыши
        g_pnStartPt = sp;
        GetWindowRect(w, &g_pnStartRc);
        g_pnStartScale = panelScale();
        g_pnStartWide = g_pnWideF;
        g_pnDragging = true;
        SetCapture(w);
        return 0;
    }
    case WM_MOUSEMOVE: {
        if (g_pnPress) {  // нажатие без движения не держит поток (снег и анимации не замирают); сдвинули - перемещение системой
            POINT c; GetCursorPos(&c);
            if (abs(c.x - g_pnPressPt.x) > GetSystemMetrics(SM_CXDRAG) || abs(c.y - g_pnPressPt.y) > GetSystemMetrics(SM_CYDRAG)) {
                g_pnPress = false;
                ReleaseCapture();
                // единая панель: тянем за друзей - двигается весь блок (тащим якорь стопки, остальные едут следом)
                HWND anc = (cfg.mergeDock && g_merge.fIn && !cfg.locked) ? mergeAnchorWnd() : nullptr;
                SendMessageW(anc ? anc : w, WM_NCLBUTTONDOWN, HTCAPTION, MAKELPARAM(c.x, c.y));
            }
            return 0;
        }
        if (!g_pnEdges) return 0;
        POINT c;
        GetCursorPos(&c);
        int dx = c.x - g_pnStartPt.x, dy = c.y - g_pnStartPt.y;
        int sw = g_pnStartRc.right - g_pnStartRc.left, sh = g_pnStartRc.bottom - g_pnStartRc.top;
        // тянем за край - МАСШТАБ всего оверлея (шрифт, ширина, высота) пропорционально, как колесом,
        // чтобы шрифт адаптировался под размер окна (раньше тянулась только ширина, шрифт не менялся)
        double fH = 1.0;
        if (g_pnEdges & EDGE_R)      fH = (double)(sw + dx) / sw;
        else if (g_pnEdges & EDGE_L) fH = (double)(sw - dx) / sw;
        else if (g_pnEdges & EDGE_B) fH = (double)(sh + dy) / sh;
        else if (g_pnEdges & EDGE_T) fH = (double)(sh - dy) / sh;
        if (fH > 0.1) panelSetScale(max(50, min(400, (int)lround(g_pnStartScale * fH))));
        g_pnForce = true;
        REAL k = panelFreeK();  // противоположный край держим на месте
        int nW = (int)(280 * k * g_pnWideF), nH = (int)(PN_TOP * k + g_pnRowsU * 22 * k + 6 * k);
        g_pnX = (g_pnEdges & EDGE_L) ? g_pnStartRc.right - nW : g_pnStartRc.left;
        g_pnY = (g_pnEdges & EDGE_T) ? g_pnStartRc.bottom - nH : g_pnStartRc.top;
        return 0;
    }
    case WM_LBUTTONUP:
        if (g_pnPress) { g_pnPress = false; ReleaseCapture(); return 0; }
        if (g_pnEdges) ReleaseCapture();
        return 0;
    case WM_CAPTURECHANGED:
        g_pnPress = false;
        if (g_pnEdges) {
            g_pnEdges = 0;
            g_pnDragging = false;
            g_pnForce = true;
            panelCfgSave();
        }
        return 0;
    case WM_MOUSEWHEEL: {  // колесико - размер, как у таймера
        if (cfg.locked || g_pnDock) return 0;  // прикреплена - размер берется от таймера
        double steps = (double)GET_WHEEL_DELTA_WPARAM(wp) / WHEEL_DELTA;
        double old = panelScale();
        double nv = old * pow(1.05, steps);
        if ((old < 100.0 && nv >= 100.0) || (old > 100.0 && nv <= 100.0)) nv = 100.0;
        int sNew = (int)lround(nv);
        if (sNew == (int)old) sNew += steps > 0 ? 1 : -1;
        RECT r;
        GetWindowRect(w, &r);
        int s0 = (int)old;
        panelSetScale(sNew);
        // растем от центра
        double f = (double)panelScale() / s0;
        int cw = r.right - r.left, ch = r.bottom - r.top;
        g_pnX = (int)lround(r.left + cw / 2.0 - cw * f / 2.0);
        g_pnY = (int)lround(r.top + ch / 2.0 - ch * f / 2.0);
        panelCfgSave();
        return 0;
    }
    case WM_MBUTTONUP:  // средняя кнопка - снова как у таймера
        if (!cfg.locked && (g_pnScale || g_pnWideF != 1.0f)) {
            g_pnScale = 0;
            g_pnWideF = 1.0f;  // заодно сбрасываем старую горизонтальную растяжку
            g_pnForce = true;
            panelCfgSave();
            flash(T(L"друзья: размер как у таймера"), 1200);
        }
        return 0;
    case WM_RBUTTONUP:
        if (!cfg.locked) panelMenu();
        return 0;
    case WM_ENTERSIZEMOVE:
        g_pnDragging = true;
        g_pnAnim.on = false;
        g_pnDragFromDock = g_pnDock != 0;
        if (g_pnDock) { g_pnDock = 0; panelCfgSaveDock(); }  // потащили прикрепленную - отцепляем
        g_pnDockHover = 0;
        guidesHitTest();
        SetTimer(w, 7, 16, nullptr);  // места для прикрепления: появление, "дыхание"
        return 0;
    case WM_MOVING:
        guidesHitTest();
        return 0;
    case WM_TIMER:
        if (wp == 7) guidesTick(w);
        return 0;
    case WM_EXITSIZEMOVE: {
        g_pnDragging = false;
        RECT r;
        GetWindowRect(w, &r);
        g_pnX = r.left;
        g_pnY = r.top;
        int side = g_pnDockHover;
        g_pnDockHover = 0;
        g_guideWant = false;  // места плавно гаснут (таймер 7 доработает и остановится)
        if (side) {  // прикрепить: плавно встает на место и берет ширину таймера
            if (side >= 3) g_pnDockOff = guideOff();  // слева/справа - на той высоте, где отпустили
            raidReparentToFriends(side);  // встали на ту же сторону, где рейд - рейд уходит под друзей (друзья между)
            g_pnDock = side;
            panelCfgSaveDock();
            panelStartAnim(1, r, panelDockRect(side), 420);
            static const wchar_t* nm[5] = {L"", L"друзья: прикреплены сверху", L"друзья: прикреплены снизу", L"друзья: прикреплены слева", L"друзья: прикреплены справа"};
            flash(T(nm[side]), 1500);
        } else if (g_pnDragFromDock) {  // отцепили перетаскиванием - возвращаем свой размер
            RECT to = {r.left, r.top, r.left + panelFreeW(), r.top + (r.bottom - r.top)};
            panelStartAnim(3, r, to, 320);
        }
        g_pnDragFromDock = false;
        if (!side && g_pnDockRestore) panelHidePosSet(r.left, r.top);  // таймер скрыт - это место без таймера, запомнить сразу
        panelCfgSave();
        return 0;
    }
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_NCRBUTTONUP:
        if (!cfg.locked) panelMenu();  // правый клик в режиме перемещения - меню
        return 0;
    }
    return DefWindowProcW(w, msg, wp, lp);
}

static void friendsPanelToggle() {
    if (!accLoggedIn()) {
        flash(T(L"войдите в аккаунт: Настройки - Аккаунт"));
        showFriends();
        return;
    }
    g_frCfgStrip = !g_frCfgStrip;
    panelCfgSave();
    flash(g_frCfgStrip ? T(L"друзья: показаны") : T(L"друзья: скрыты"));
    g_stSig.clear();
    if (g_set) InvalidateRect(g_set, nullptr, FALSE);
}
static bool friendsOverlayOn() { return g_frCfgStrip != 0; }
static void friendsOverlaySet(bool on) {  // живой тумблер из настроек (без открытия окна друзей)
    g_frCfgStrip = on ? 1 : 0;
    panelCfgSave();
    g_stSig.clear();
    if (g_set) InvalidateRect(g_set, nullptr, FALSE);
}
static void ovlFilterChanged() {  // число/фильтры списка в оверлее изменились - пересобрать оверлей и перерисовать настройки
    g_stSig.clear();
    if (g_set) InvalidateRect(g_set, nullptr, FALSE);
}

// вызывается из таймера кадра оверлея: показать/спрятать/перерисовать
static void stripTick(ULONGLONG now) {
    static ULONGLONG last = 0;
    static bool offLoaded = false;
    if (!offLoaded) { offLoaded = true; panelLoadDockOff();
        if (cfg.mergeDock) {  // «Единая панель» отключена - выключаем и возвращаем обычное прикрепление, снятое при включении
            cfg.mergeDock = 0;
            WritePrivateProfileStringW(L"overlay", L"mergedock", L"0", g_cfgPath);
            applyMergeDock();  // mergeDock теперь 0 -> mergeRestorePremerge вернёт прежний док
        }
    }
    if (mergeToggleActive()) { g_pnForce = true; g_stSig.clear(); g_dirty = true; }  // перелив переключения: держим покадровую перерисовку (рейд - в raidTick)
    // анимация или вспышка - рисуем каждый кадр
    g_pnFlash = g_pnFlashT0 && now - g_pnFlashT0 < 700 ? 1.0f - (float)(now - g_pnFlashT0) / 700.0f : 0.0f;
    if ((g_pnAnim.on || g_pnFlash > 0) && !g_pnDragging) g_pnForce = true;
    {  // анимации строк (блик, нокаут, подъем) - ~30 кадров в секунду
        static ULONGLONG fxLast = 0;
        // анимации строк - 30 к/с; только снег - 20 к/с и только когда панель видна
        bool snowOnly = !g_rowFxBusy && winterOvOn() && g_frStrip && IsWindowVisible(g_frStrip);
        if ((g_rowFxBusy && !g_pnDragging && now - fxLast >= 33) || (snowOnly && !g_pnEdges && now - fxLast >= 50)) { fxLast = now; g_pnForce = true; }  // и снег (новогоднее оформление)
    }
    // единая панель: стопку держит mergeLayout (стягивание + швы), а не обычное прилипание с зазором
    if (cfg.mergeDock && !g_pnAnim.on && !g_pnDragging && !g_timerDragging) mergeLayout();
    // прикреплено: сразу следуем за таймером (его тащат или меняют размер), без ожидания 250 мс
    else if (g_pnDock && !g_pnAnim.on && !g_pnDragging && !g_timerDragging && g_frStrip && IsWindowVisible(g_frStrip)) {
        RECT want = panelDockRect(g_pnDock), cur;
        GetWindowRect(g_frStrip, &cur);
        if (want.right - want.left != g_stW || want.bottom - want.top != g_stH) g_pnForce = true;
        else if (want.left != cur.left || want.top != cur.top)
            SetWindowPos(g_frStrip, nullptr, want.left, want.top, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    }
    if (!g_pnForce && (now - last < 250 || (g_pnDragging && !g_pnEdges))) return;
    if (g_pnEdges && !g_pnForce) return;  // во время изменения размера рисуем только при смене размера
    g_pnForce = false;
    last = now;
    bool logged = accLoggedIn();
    std::vector<FrRow> rows;
    int total = 0;
    if (logged) {
        accLock();
        total = (int)g_fr.size();
        // в одном рейде со мной - ушли в отдельный оверлей "в рейде" (raidTick); здесь только остальные друзья
        for (auto& r : g_fr)
            {   // только выбранные в «Настроить список», с учётом фильтров и лимита числа
                bool away = r.idle || r.ss == 3 || r.ss == 4;  // нет на месте
                if (!r.same && ovlShown(r.id) && (int)rows.size() < 30 &&
                    (!cfg.ovlOnline || r.st > 0) && (cfg.ovlAway || !away))
                    rows.push_back(r);
            }
        accUnlock();
    }
    // видно, когда включено, вошли в аккаунт и оверлей сейчас может показываться (игра на переднем плане и т.д.)
    bool want = g_frCfgStrip && logged && !g_gameHidden && !g_hidden;  // общий бинд "скрыть/показать" прячет и друзей
    if (!g_frStrip) {
        if (!want) return;
        static bool reg = false;
        if (!reg) {
            WNDCLASSEXW wc = {};
            wc.cbSize = sizeof(wc);
            wc.lpfnWndProc = panelProc;
            wc.hInstance = g_inst;
            wc.hCursor = LoadCursorW(nullptr, IDC_SIZEALL);
            wc.lpszClassName = L"ArcSyncFriendPanel_horr1zzon";
            RegisterClassExW(&wc);
            reg = true;
        }
        g_frStrip = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"ArcSyncFriendPanel_horr1zzon", L"",
                                    WS_POPUP, 0, 0, 10, 10, nullptr, nullptr, g_inst, nullptr);
        if (!g_frStrip) return;
        if (g_timerHidden && g_pnDock) {  // запуск со скрытым таймером: друзья сразу на своём месте без таймера, к таймеру - когда его покажут
            g_pnDockRestore = g_pnDock;
            g_pnDock = 0;
            panelHidePosLoad();
            if (g_pnHideHave) { g_pnX = g_pnHidePos.x; g_pnY = g_pnHidePos.y; }
        }
    }
    if (!want) {
        if (IsWindowVisible(g_frStrip)) ShowWindow(g_frStrip, SW_HIDE);
        g_stSig.clear();
        return;
    }
    // закреплено - клики сквозь окно
    LONG_PTR ex = GetWindowLongPtrW(g_frStrip, GWL_EXSTYLE), nex = ex;
    if (cfg.locked) nex |= WS_EX_TRANSPARENT;
    else nex &= ~(LONG_PTR)WS_EX_TRANSPARENT;
    if (nex != ex) SetWindowLongPtrW(g_frStrip, GWL_EXSTYLE, nex);

    REAL k = panelK();
    // эффекты строк: состояние "в одном рейде"/"нокнут", рамка "В твоем рейде" и раскладка строк
    bool fxBusy = false;
    // нок друга держим до подъема: короткий сбой "в одном рейде" (распознавание кода, сеть) анимацию не обрывает
    static std::map<std::wstring, ULONGLONG> sameAt;
    for (auto& r : rows) {
        if (r.same) sameAt[r.id] = now;
        auto it = sameAt.find(r.id);
        bool sameHold = r.same || (it != sameAt.end() && now - it->second < 15000);
        fxBusy |= rowFxUpdate(r.id, r.same != 0, sameHold && r.down && r.st == 2, now);
    }
    for (auto& r : rows) fxBusy |= vitUpdate(r, now);  // анимации здоровья и брони
    fxBusy |= grpLayoutUpdate(rows, now, g_fpGrp, GRP_Y0, g_pnRowsU);  // раскладка строк (рейдовых тут нет)
    if (rows.empty() && g_ovlList.empty()) g_pnRowsU = 2.7f;  // место под подсказку «Настроить список» (две строки)
    g_rowFxBusy = fxBusy;
    int w = panelW();  // ширина: от таймера пока друзья привязаны, иначе своя (масштаб k считается отдельно, ниже)
    int h = (int)(PN_TOP * k + g_pnRowsU * 22 * k + 6 * k);
    bool placed = false;  // место задано прикреплением или анимацией - без проверки краев экрана
    int ax = 0, ay = 0;
    g_pnAlpha = 255;
    if (g_pnAnim.on) {
        double t = (double)(now - g_pnAnim.t0) / g_pnAnim.dur;
        if (t >= 1) t = 1;
        RECT to = g_pnAnim.kind == 1 ? panelDockRect(g_pnDock) : g_pnAnim.to;  // к таймеру - цель живая
        to.bottom = to.top + h;
        double e = g_pnAnim.kind == 1 ? easeOutBack(t) : g_pnAnim.kind == 4 ? (t < .5 ? 4 * t * t * t : 1 - pow(-2 * t + 2, 3) / 2) : easeOutCubic(t);
        auto L = [&](LONG a, LONG b) { return (int)lround(a + (b - a) * e); };
        RECT& f = g_pnAnim.from;
        ax = L(f.left, to.left);
        ay = L(f.top, to.top);
        // kind 3/4 (скрыли таймер): ширина сразу свободная (цель), в полёте меняется только позиция -
        // раньше ширина интерполировалась от док-ширины таймера -> панель ехала «уменьшенной» и в конце прыгала к размеру
        if (g_pnAnim.kind == 3 || g_pnAnim.kind == 4) w = to.right - to.left;
        else w = max((int)(60 * panelDpi() / 96.0f), L(f.right - f.left, to.right - to.left));
        if (g_pnAnim.kind == 2) g_pnAlpha = (BYTE)lround(255 * (1.0 - 0.35 * sin(t * 3.14159)));  // открепление: легкое "мерцание"
        if (g_pnAnim.kind == 4) g_pnAlpha = (BYTE)lround(255 * (1.0 - 0.22 * sin(t * 3.14159)));  // перелет: мягко притухает в пути
        placed = true;
        if (t >= 1) {
            g_pnAnim.on = false;
            if (g_pnAnim.kind == 1) g_pnFlashT0 = now;  // встали на место - вспышка рамки
            else { g_pnX = to.left; g_pnY = to.top; panelCfgSave(); }
        }
    } else if (cfg.mergeDock) {  // единая панель: позицию держит mergeLayout
        if (g_hwnd && IsWindowVisible(g_hwnd) && !g_timerHidden && cfg.mergeTimer)
            { RECT tr; GetWindowRect(g_hwnd, &tr); w = tr.right - tr.left; }  // таймер виден и отмечен - ширина от него
        else
            w = panelFreeW();  // таймер скрыт/снят - друзья якорь, своя ширина (без скачка к ширине скрытого таймера)
        RECT cr; GetWindowRect(g_frStrip, &cr);
        ax = cr.left; ay = cr.top;
        placed = true;
    } else if (g_pnDock) {
        RECT dr = panelDockRect(g_pnDock);  // ширина и место как у таймера
        ax = dr.left;
        ay = dr.top;
        w = dr.right - dr.left;
        placed = true;
    }
    // место: сохраненное, иначе - под таймером
    if (g_pnX == INT_MIN) {
        RECT orc;
        GetWindowRect(g_hwnd, &orc);
        g_pnX = orc.left;
        g_pnY = orc.bottom + (int)(8 * k);
    }
    // не даем уйти за пределы экранов
    RECT want_rc = {g_pnX, g_pnY, g_pnX + w, g_pnY + h};
    MONITORINFO mi = {sizeof(mi)};
    GetMonitorInfoW(MonitorFromRect(&want_rc, MONITOR_DEFAULTTONEAREST), &mi);
    int x = max((int)mi.rcWork.left, min(g_pnX, (int)mi.rcWork.right - w));
    int y = max((int)mi.rcWork.top, min(g_pnY, (int)mi.rcWork.bottom - h));
    if (placed) { x = ax; y = ay; }
    // масштаб k из ширины, но БЕЗ горизонтальной растяжки wideF: растяжка меняет только ширину w,
    // а не размер текста/высоты. Иначе при скрытом таймере панель с растяжкой росла в полёте (баг «увеличивается раз 5»),
    // а ресайз в покое не был виден (ширина устаканивалась к 280*k без wideF).
    { REAL wf = panelBoundToTimer() ? 1.0f : (g_pnWideF > 0.01f ? g_pnWideF : 1.0f);  // привязан к таймеру (вкл. скрытый) - масштаб ровно w/280, без растяжки; иначе своя растяжка
      k = w / (280.0f * wf); }
    h = (int)(PN_TOP * k + g_pnRowsU * 22 * k + 6 * k);

    std::wstring sig;
    if (g_fpGrp.n) sig += L"grp" + std::to_wstring(g_fpGrp.n) + L";";
    if (fxBusy) sig += L"fx" + std::to_wstring(now / 33) + L";";
    else if (winterOvOn()) sig += L"sn" + std::to_wstring(now / 50) + L";";  // снег идёт - каждый кадр новый (иначе снег стоял и прыгал при смене строк)
    for (auto& r : rows) sig += r.nick + L"|" + frStText(r) + (r.same && r.down ? L"!" : L"") + L"/" + std::to_wstring(r.hp) + L"." + std::to_wstring(r.ar) + L"." + std::to_wstring(r.an) + L";";
    {
        FrRow me = frMe();
        accLock();
        sig += L"me:" + g_accNick + L"|" + g_accAvatar + L"|";
        accUnlock();
        sig += frStText(me) + L";";
        sig += L"lk" + std::to_wstring(g_lookGen);
    }
    sig += std::to_wstring(total) + L"/" + std::to_wstring(w) + L"x" + std::to_wstring(h) + L"@" + std::to_wstring(cfg.theme) + (cfg.themeOv ? L"t" : L"") + (cfg.winterOv ? L"w" : L"") + L"/" +
           std::to_wstring(cfg.opacity) + (cfg.locked ? L"L" : L"U") + std::to_wstring(x) + L"," + std::to_wstring(y) + L"d" + std::to_wstring(g_pnDock) +
           L"f" + std::to_wstring((int)(g_pnFlash * 40)) + L"a" + std::to_wstring(g_pnAlpha);
    if (cfg.mergeDock) sig += L"mg" + std::to_wstring((g_merge.fIn ? 1 : 0) | (g_merge.fRoundTop ? 2 : 0) | (g_merge.fRoundBot ? 4 : 0) | (g_merge.fSeamTop ? 8 : 0) | (g_merge.hover && g_merge.on ? 16 : 0));
    if (sig != g_stSig) {
        g_stSig = sig;
        HDC sdc = GetDC(nullptr);
        if (!g_stDC) g_stDC = CreateCompatibleDC(sdc);
        if (!g_stDib || g_stW != w || g_stH != h) {
            if (g_stDib) DeleteObject(g_stDib);
            BITMAPINFO bi = {};
            bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
            bi.bmiHeader.biWidth = w;
            bi.bmiHeader.biHeight = -h;
            bi.bmiHeader.biPlanes = 1;
            bi.bmiHeader.biBitCount = 32;
            bi.bmiHeader.biCompression = BI_RGB;
            g_stDib = CreateDIBSection(sdc, &bi, DIB_RGB_COLORS, &g_stBits, nullptr, 0);
            g_stW = w;
            g_stH = h;
        }
        if (g_stDib) {
            HGDIOBJ old = SelectObject(g_stDC, g_stDib);
            {
                Bitmap bmp(w, h, w * 4, PixelFormat32bppPARGB, (BYTE*)g_stBits);
                Graphics gg(&bmp);
                panelPaint(gg, rows, total, w, h, k, !cfg.locked, false, g_fpGrp, GRP_Y0);
            }
            float mblur = cfg.mergeDock ? g_merge.fBlur : 0;  // единая панель: смаз друзей при перестановке
            if (mblur > 0.01f) mergeVBlur(g_stBits, w, h, (int)lround(2.5f * mblur));
            POINT src = {0, 0}, dst = {x, y};
            if ((g_pnDragging && !g_pnEdges) || g_timerDragging) { RECT cr; GetWindowRect(g_frStrip, &cr); dst = {cr.left, cr.top}; }  // тащат - место держит система/WM_MOVING
            SIZE sz = {w, h};
            BYTE a = (BYTE)lround(cfg.opacity * 2.55 * g_pnAlpha / 255.0 * (1.0f - 0.10f * mblur));
            if (mergeHideSection(1)) a = 2;  // единая панель: друзей рисует окно-поверхность; само окно невидимо, но ловит ввод
            if (mergeToggleActive()) a = (BYTE)lround(a * mergeToggleFade());  // перелив на момент переключения мастера
            BLENDFUNCTION bf = {AC_SRC_OVER, 0, a, AC_SRC_ALPHA};
            UpdateLayeredWindow(g_frStrip, sdc, &dst, &sz, g_stDC, &src, 0, &bf, ULW_ALPHA);
            SelectObject(g_stDC, old);
        }
        ReleaseDC(nullptr, sdc);
        mergeCompose();  // единая панель: пересобрать общий кадр после обновления друзей (наведение, анимации)
    }
    {   // поверх всех - раз в секунду (а не на каждом кадре снега/анимации: лишняя работа Windows и мигание чужих окон «поверх всех»)
        static ULONGLONG topAt = 0;
        if (!g_popMenuOpen && (now - topAt >= 1000 || !IsWindowVisible(g_frStrip))) { topAt = now; SetWindowPos(g_frStrip, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE); }
    }
    if (!IsWindowVisible(g_frStrip)) ShowWindow(g_frStrip, SW_SHOWNOACTIVATE);
}

// ---------- отдельный оверлей "в рейде" ----------
// Своё окно поверх игры, со своим местом; показывается, когда с тобой в рейде есть хотя бы один человек.
// То же "золотое стекло" и анимации, что у рамки "В ТВОЁМ РЕЙДЕ" в панели друзей (reuse panelPaint/grpFrameDraw).
static HWND g_rsStrip;
static HDC g_rsDC;
static HBITMAP g_rsDib;
static void* g_rsBits;
static int g_rsW, g_rsH;
static std::wstring g_rsSig;
static int g_rsX = INT_MIN, g_rsY = INT_MIN;
static float g_rsRowsU = 1;
static bool g_rsHidden = false;        // скрыт отдельным биндом (feature B)
static bool g_rsDragging = false, g_rsPress = false;
static POINT g_rsPressPt;
static bool g_rsPosLoaded = false;
// собственный размер рейд-оверлея (как у панели друзей - масштаб, тянется за края и колесом)
static int g_rsScale = 0;              // 0 - брать масштаб панели друзей, иначе собственный
static int g_rsEdges = 0; static POINT g_rsStartPt; static RECT g_rsStartRc; static int g_rsStartScale = 100;
static int raidScale() { return g_rsScale ? g_rsScale : cfg.scale; }  // свой масштаб, иначе от таймера (не от друзей - они меняются независимо)
static REAL raidFreeK() { return raidScale() / 100.0f * panelDpi() / 96.0f; }
static void raidSetScale(int s) { g_rsScale = max(60, min(400, s)); g_rsSig.clear(); }
static const float RS_TOP = 6;         // верхний отступ рейд-окна (шапки "ДРУЗЬЯ" нет)
// прикрепление рейд-оверлея: к таймеру или к оверлею друзей, 4 стороны (как панель друзей к таймеру)
static int g_rsDock = 0;               // 0 нет, 1 сверху, 2 снизу, 3 слева, 4 справа
static int g_rsDockTo = 0;             // к чему прикреплён: 0 таймер (g_hwnd), 1 друзья (g_frStrip)
static int raidHitEdges(HWND w, POINT sp) {  // края свободного окна рейда (прикреплённое не тянем)
    if (g_rsDock) return 0;
    RECT r; GetWindowRect(w, &r);
    int z = max(6, (int)(8 * raidScale() / 100.0 * panelDpi() / 96.0));
    int e = 0;
    if (sp.x < r.left + z) e |= EDGE_L;
    if (sp.x >= r.right - z) e |= EDGE_R;
    if (sp.y < r.top + z) e |= EDGE_T;
    if (sp.y >= r.bottom - z) e |= EDGE_B;
    return e;
}
static int g_rsHovTo = 0, g_rsHovSide = 0;  // под курсором во время перетаскивания (куда/сторона)
static bool g_rsIconHot = false;       // наведение на значок открепления
static HWND g_rsGuide;                 // окно с местами прикрепления
static float g_rsGuideA = 0;
static bool g_rsGuideWant = false;
static bool g_rsDragFromDock = false;
static float g_rsBetween = 0;          // 0..1 - сглаженная вставка рейда между таймером и друзьями (панель друзей отъезжает вниз)
static float g_frBetween = 0;          // 0..1 - сглаженная вставка друзей между таймером и рейдом (рейд отъезжает вниз)
static void raidCfgSave();
// друзей сейчас перетаскивают и наводят на ту же сторону таймера, где уже прикреплён рейд - рейд уступает место (любая сторона)
static bool friendsInsertingBelow() {
    return g_pnDragging && g_pnDockHover != 0 && g_pnDockHover == g_rsDock && g_rsDockTo == 0 && g_rsStrip && IsWindowVisible(g_rsStrip);
}
static float g_rsDockOff = 0;          // слева/справа - сдвиг верха рейд-окна от верха якоря (в единицах масштаба якоря)
// допустимый вертикальный сдвиг при прикреплении слева/справа (рейд не уходит от якоря)
static float raidSideOff(const RECT& a, int topY) {
    REAL kd = max(0.3f, (a.right - a.left) / 280.0f);
    float rowsH = RS_TOP + g_rsRowsU * 22 + 6;
    float off = (topY - a.top) / kd;
    float lo = -(rowsH - 16), hi = (a.bottom - a.top) / kd - 16;
    return max(lo, min(hi, off));
}

// рейд вставлен между таймером и друзьями на той же стороне - друзья уступают место (плавно, g_rsBetween; любая сторона)
static REAL raidPushPx(const RECT& t) {
    if (g_rsDockTo != 0 || g_pnDock == 0 || g_pnDock != g_rsDock || g_rsBetween <= 0.001f) return 0;
    REAL kd = max(0.3f, (t.right - t.left) / 280.0f), gap = 8 * kd;
    REAL ext = (g_rsDock == 1 || g_rsDock == 2) ? (RS_TOP + g_rsRowsU * 22 + 6) * kd : (t.right - t.left);  // высота или ширина рейда
    return g_rsBetween * (ext + gap);
}
// друзей вставляют между таймером и рейдом - рейд уступает место на высоту/ширину панели друзей (любая сторона)
static REAL friendsPushPx(const RECT& t) {
    if (g_frBetween <= 0.001f) return 0;
    REAL kd = max(0.3f, (t.right - t.left) / 280.0f), gap = 8 * kd;
    REAL ext = (g_rsDock == 1 || g_rsDock == 2) ? (PN_TOP + g_pnRowsU * 22 + 6) * kd : (t.right - t.left);  // высота или ширина панели друзей
    return g_frBetween * (ext + gap);
}
static void raidReparentToFriends(int frSide) {  // рейд уходит под друзей (сторона прикрепления сохраняется, любая)
    if (g_rsDock && frSide == g_rsDock && g_rsDockTo == 0 && g_rsStrip && IsWindowVisible(g_rsStrip)) {
        g_rsDockTo = 1; raidCfgSave(); g_rsSig.clear();
    }
}
// рейд прицеплен к друзьям (g_rsDockTo==1) со стороны, обращённой к таймеру: друзья отходят от таймера
// на высоту/ширину рейда, чтобы рейд встал ровно между друзьями и таймером, а не наехал на таймер
static int raidChainGap(const RECT& t, int sideF) {
    if (g_rsDockTo != 1 || !g_rsStrip || !IsWindowVisible(g_rsStrip)) return 0;
    int facing = sideF == 1 ? 2 : sideF == 2 ? 1 : sideF == 3 ? 4 : 3;  // сторона друзей, смотрящая на таймер
    if (g_rsDock != facing) return 0;  // рейд не на той стороне - конфликта нет
    REAL kd = max(0.3f, (t.right - t.left) / 280.0f);
    int gap = (int)(8 * kd);
    if (sideF == 1 || sideF == 2) return (int)((RS_TOP + g_rsRowsU * 22 + 6) * kd) + gap;  // высота рейда + зазор
    return (t.right - t.left) + gap;  // рейд слева/справа от друзей: его ширина = ширина таймера
}
// это место (куда/сторона) - та самая «вставка снизу таймера», дубль которой у друзей сверху не показываем
static bool raidGuideSkip(int to, int side) { return to == 1 && side == 1 && g_pnDock == 2; }

static void raidCfgSave() {
    CreateDirectoryW(g_cfgDir, nullptr);
    wchar_t b[32];
    if (g_rsX != INT_MIN) {
        swprintf(b, 32, L"%d", g_rsX);
        WritePrivateProfileStringW(L"friends", L"rsx", b, g_cfgPath);
        swprintf(b, 32, L"%d", g_rsY);
        WritePrivateProfileStringW(L"friends", L"rsy", b, g_cfgPath);
    }
    WritePrivateProfileStringW(L"friends", L"rshide", g_rsHidden ? L"1" : L"0", g_cfgPath);
    wchar_t d[16];
    swprintf(d, 16, L"%d", g_rsDock);
    WritePrivateProfileStringW(L"friends", L"rsdock", d, g_cfgPath);
    swprintf(d, 16, L"%d", g_rsDockTo);
    WritePrivateProfileStringW(L"friends", L"rsdockto", d, g_cfgPath);
    swprintf(d, 16, L"%d", (int)lround(g_rsDockOff * 10));
    WritePrivateProfileStringW(L"friends", L"rsdockoff", d, g_cfgPath);
    swprintf(d, 16, L"%d", g_rsScale);
    WritePrivateProfileStringW(L"friends", L"rsscale", d, g_cfgPath);
}
// Совмещённое закрепление (cfg.mergeDock): собираем выбранные оверлеи в одну стопку через уже существующее
// прилипание. Таймер - якорь сверху; друзья и рейд прицепляются снизу (side 2) в порядке cfg.mergeOrder.
// Невыбранный оверлей отцепляется (свободный). Всё под флагом - у тех, кто склейку не включал, без изменений.
// снимок стандартного прикрепления перед включением единой панели (чтобы при выключении вернуть, а не раскидать)
static void mergeSavePremerge() {
    if (GetPrivateProfileIntW(L"friends", L"pmsaved", 0, g_cfgPath)) return;  // уже снято - не перезаписываем склейкой
    wchar_t b[16];
    swprintf(b, 16, L"%d", g_pnDock);               WritePrivateProfileStringW(L"friends", L"pmdock", b, g_cfgPath);
    swprintf(b, 16, L"%d", (int)lround(g_pnDockOff * 10)); WritePrivateProfileStringW(L"friends", L"pmdockoff", b, g_cfgPath);
    swprintf(b, 16, L"%d", g_rsDock);               WritePrivateProfileStringW(L"friends", L"pmrsdock", b, g_cfgPath);
    swprintf(b, 16, L"%d", g_rsDockTo);             WritePrivateProfileStringW(L"friends", L"pmrsdockto", b, g_cfgPath);
    swprintf(b, 16, L"%d", (int)lround(g_rsDockOff * 10)); WritePrivateProfileStringW(L"friends", L"pmrsdockoff", b, g_cfgPath);
    WritePrivateProfileStringW(L"friends", L"pmsaved", L"1", g_cfgPath);
}
static void mergeRestorePremerge() {  // вернуть стандартное прикрепление, снятое перед включением единой панели
    if (!GetPrivateProfileIntW(L"friends", L"pmsaved", 0, g_cfgPath)) { g_pnDock = 0; g_rsDock = 0; g_rsDockTo = 0; }
    else {
        wchar_t b[16] = L"";
        g_pnDock = GetPrivateProfileIntW(L"friends", L"pmdock", 0, g_cfgPath); if (g_pnDock < 0 || g_pnDock > 4) g_pnDock = 0;
        GetPrivateProfileStringW(L"friends", L"pmdockoff", L"0", b, 16, g_cfgPath); g_pnDockOff = _wtoi(b) / 10.0f;
        g_rsDock = GetPrivateProfileIntW(L"friends", L"pmrsdock", 0, g_cfgPath); if (g_rsDock < 0 || g_rsDock > 4) g_rsDock = 0;
        g_rsDockTo = GetPrivateProfileIntW(L"friends", L"pmrsdockto", 0, g_cfgPath) ? 1 : 0;
        GetPrivateProfileStringW(L"friends", L"pmrsdockoff", L"0", b, 16, g_cfgPath); g_rsDockOff = _wtoi(b) / 10.0f;
        WritePrivateProfileStringW(L"friends", L"pmsaved", L"0", g_cfgPath);  // снимок использован
    }
    panelCfgSaveDock(); raidCfgSave();
}
static void applyMergeDock() {
    if (!cfg.mergeDock) {  // склейку выключили - возвращаем стандартное прикрепление, снятое при включении
        mergeRestorePremerge();
        g_stSig.clear(); g_rsSig.clear();
        return;
    }
    mergeSavePremerge();  // перед первым прикреплением стопкой запоминаем, как было
    // При мастере стопки ВСЕ оверлеи прикреплены под таймером (ширина по таймеру, размер/перетаскивание секции отключены).
    // Тумблеры напротив оверлеев решают только шов/зазор - это считает mergeLayout() при отрисовке.
    int posF = -1, posR = -1;  // позиции друзей (код 1) и рейда (код 2) в порядке
    for (int i = 0; i < 3; ++i) { if (cfg.mergeOrder[i] == 1) posF = i; else if (cfg.mergeOrder[i] == 2) posR = i; }
    bool frBeforeRaid = (posF >= 0 && posR >= 0) ? posF < posR : true;
    g_pnDock = 2; g_pnDockOff = 0;                             // друзья под таймером
    g_rsDock = 2; g_rsDockOff = 0;                             // рейд в стопке
    g_rsDockTo = frBeforeRaid ? 1 : 0;                         // под друзьями (друзья выше) либо под таймером
    panelCfgSaveDock(); raidCfgSave();
    g_stSig.clear(); g_rsSig.clear();
}
static void raidPosLoad() {  // место может быть отрицательным (несколько мониторов) - читаем строкой
    wchar_t b[32] = L"";
    GetPrivateProfileStringW(L"friends", L"rsx", L"", b, 32, g_cfgPath);
    if (b[0]) {
        g_rsX = _wtoi(b);
        GetPrivateProfileStringW(L"friends", L"rsy", L"", b, 32, g_cfgPath);
        g_rsY = _wtoi(b);
    }
    g_rsHidden = GetPrivateProfileIntW(L"friends", L"rshide", 0, g_cfgPath) != 0;
    g_rsDock = GetPrivateProfileIntW(L"friends", L"rsdock", 0, g_cfgPath);
    if (g_rsDock < 0 || g_rsDock > 4) g_rsDock = 0;
    g_rsDockTo = GetPrivateProfileIntW(L"friends", L"rsdockto", 0, g_cfgPath) ? 1 : 0;
    GetPrivateProfileStringW(L"friends", L"rsdockoff", L"0", b, 32, g_cfgPath);
    g_rsDockOff = _wtoi(b) / 10.0f;
    g_rsScale = GetPrivateProfileIntW(L"friends", L"rsscale", 0, g_cfgPath);
    if (g_rsScale && (g_rsScale < 60 || g_rsScale > 400)) g_rsScale = 0;
}
static void raidOverlayToggle() {
    if (!accLoggedIn()) { flash(T(L"войдите в аккаунт: Настройки - Аккаунт")); return; }
    g_rsHidden = !g_rsHidden;
    raidCfgSave();
    flash(g_rsHidden ? T(L"оверлей рейда: скрыт") : T(L"оверлей рейда: показан"));
    g_rsSig.clear();
}
static bool timerShown() { return g_hwnd && IsWindowVisible(g_hwnd) && !g_timerHidden; }
// при скрытом таймере рейд, прицеплённый к ТАЙМЕРУ, временно идёт за друзьями (друзья - якорь стопки),
// иначе он прыгал к месту спрятанного таймера / падал в свободное место за оверлеем друзей
static int raidEffTo() {
    if (g_rsDockTo == 0 && !timerShown() && g_frStrip && IsWindowVisible(g_frStrip)) return 1;
    return g_rsDockTo;
}
static HWND raidAnchorWnd() { return raidEffTo() == 1 ? g_frStrip : g_hwnd; }
static bool raidAnchorOk(int to) { return to == 1 ? (g_frStrip && IsWindowVisible(g_frStrip)) : timerShown(); }

// место прикрепления: ширина и масштаб как у якоря (таймер или панель друзей)
static RECT raidDockRectFrom(const RECT& t, int side, float off) {
    int aw = t.right - t.left;
    REAL kd = max(0.3f, aw / 280.0f);
    int w = aw, h = (int)((RS_TOP + g_rsRowsU * 22 + 6) * kd), gap = (int)(8 * kd);
    RECT r = {t.left, t.bottom + gap, t.left + w, t.bottom + gap + h};
    int sy = t.top + (int)lround(off * kd);  // слева/справа - на выбранной высоте
    if (side == 1) { r.top = t.top - gap - h; r.bottom = t.top - gap; }
    else if (side == 3) { r.left = t.left - gap - w; r.right = t.left - gap; r.top = sy; r.bottom = sy + h; }
    else if (side == 4) { r.left = t.right + gap; r.right = t.right + gap + w; r.top = sy; r.bottom = sy + h; }
    return r;
}
static RECT raidDockRectOf(HWND anchor, int side, float off) {
    RECT t; GetWindowRect(anchor, &t);
    return raidDockRectFrom(t, side, off);
}
static void rsPushAway(RECT& r, int side, int pp) {  // сдвинуть прямоугольник от таймера по стороне прикрепления
    if (!pp) return;
    if (side == 1)      { r.top -= pp; r.bottom -= pp; }
    else if (side == 2) { r.top += pp; r.bottom += pp; }
    else if (side == 3) { r.left -= pp; r.right -= pp; }
    else                { r.left += pp; r.right += pp; }
}
static RECT raidDockRect() {
    RECT r = raidDockRectOf(raidAnchorWnd(), g_rsDock, g_rsDockOff);
    if (raidEffTo() == 0 && g_rsDock && g_hwnd) { RECT t; GetWindowRect(g_hwnd, &t); rsPushAway(r, g_rsDock, (int)friendsPushPx(t)); }  // друзей вставляют между - рейд отходит дальше
    return r;
}

// Анимация перестановки/присоединения секций единой панели (стиль «Размытие»).
// Смещения dy считаются ОТНОСИТЕЛЬНО верха якоря (таймера) - так блок мгновенно едет за таймером при перетаскивании,
// а перестройка состава/порядка проигрывается плавно со смазом.
static int  g_mergeDyCommit[3] = {0, 0, 0};   // зафиксированные целевые dy по which (0 таймер,1 друзья,2 рейд)
static bool g_mergeHasCommit = false;
static int  g_mergeVisCommit = 0;              // битовая маска участников стопки
struct MergeAnim { bool active = false; ULONGLONG t0 = 0; int dur = 760; int fromDy[3]; int toDy[3]; bool moving[3]; };
static MergeAnim g_mergeAnim;
static double mergeEaseOutCubic(double p) { return 1.0 - pow(1.0 - p, 3); }

// Единая панель: считает стопку по полному порядку (таймер может быть где угодно) и двигает окна.
// Якорь - таймер (его место держит ОС/перетаскивание); секции встают относительно него. Отмеченные стягиваются
// (шов, зазор 0), снятые падают вниз отдельными панельками с зазором. Перестройка проигрывается анимацией со смазом.
static void mergeLayout() {
    g_merge.on = false; g_merge.tIn = g_merge.fIn = g_merge.rIn = false;
    g_merge.tRoundTop = g_merge.tRoundBot = g_merge.fRoundTop = g_merge.fRoundBot = g_merge.rRoundTop = g_merge.rRoundBot = true;
    g_merge.tSeamTop = g_merge.fSeamTop = g_merge.rSeamTop = false;
    g_merge.tBlur = g_merge.fBlur = g_merge.rBlur = 0;
    if (!cfg.mergeDock) { g_mergeHasCommit = false; g_mergeAnim.active = false; return; }

    struct Seg { int which; HWND wnd; };  // which: 0 таймер, 1 друзья, 2 рейд
    HWND wndOf[3] = {g_hwnd, g_frStrip, g_rsStrip};
    bool visOf[3] = {g_hwnd && IsWindowVisible(g_hwnd) && !g_timerHidden,
                     g_frStrip && IsWindowVisible(g_frStrip),
                     g_rsStrip && IsWindowVisible(g_rsStrip) && !g_rsHidden};
    bool chk[3] = {cfg.mergeTimer != 0, cfg.mergeFriends != 0, cfg.mergeRaid != 0};

    // порядок стопки целиком по mergeOrder: сначала отмеченные, затем снятые (падают вниз), внутри - по mergeOrder
    std::vector<Seg> seg;
    std::vector<bool> segChk;
    for (int pass = 0; pass < 2; ++pass)
        for (int oi = 0; oi < 3; ++oi) {
            int id = cfg.mergeOrder[oi];
            if (id < 0 || id > 2 || !visOf[id]) continue;
            if ((pass == 0) != chk[id]) continue;  // pass0 - отмеченные, pass1 - снятые
            seg.push_back({id, wndOf[id]}); segChk.push_back(chk[id]);
        }
    int n = (int)seg.size();
    if (n == 0) { g_mergeHasCommit = false; g_mergeAnim.active = false; return; }

    // якорь - таймер, если он в стопке; иначе первая секция
    int anchorIdx = 0;
    for (int i = 0; i < n; ++i) if (seg[i].which == 0) { anchorIdx = i; break; }
    RECT ar; if (!GetWindowRect(seg[anchorIdx].wnd, &ar)) return;
    int anchorLeft = ar.left, anchorTop = ar.top;
    REAL kd = max(0.3f, (ar.right - ar.left) / 280.0f);
    int GAP = (int)(8 * kd);

    int Hs[3] = {0, 0, 0};
    for (auto& s : seg) { RECT c; if (GetWindowRect(s.wnd, &c)) Hs[s.which] = c.bottom - c.top; }

    std::vector<bool> seam(n > 1 ? n - 1 : 0, false);  // шов между соседями - оба отмечены
    for (int i = 0; i + 1 < n; ++i) seam[i] = segChk[i] && segChk[i + 1];
    // Таймер скрыт -> бесшовная поверхность не собирается (mergeSegs=0): секции рисуются обычными окнами с зазором, без шва.
    bool timerOn = g_hwnd && IsWindowVisible(g_hwnd) && !g_timerHidden;
    if (!timerOn) for (int i = 0; i + 1 < n; ++i) seam[i] = false;
    for (int i = 0; i + 1 < n; ++i) if (seam[i]) g_merge.on = true;

    auto markIn = [&](int which, bool rt, bool rb, bool st) {
        if (which == 0) { g_merge.tIn = true; g_merge.tRoundTop = rt; g_merge.tRoundBot = rb; g_merge.tSeamTop = st; }
        else if (which == 1) { g_merge.fIn = true; g_merge.fRoundTop = rt; g_merge.fRoundBot = rb; g_merge.fSeamTop = st; }
        else { g_merge.rIn = true; g_merge.rRoundTop = rt; g_merge.rRoundBot = rb; g_merge.rSeamTop = st; }
    };
    for (int i = 0; i < n; ++i) {
        bool sa = (i > 0 && seam[i - 1]), sb = (i + 1 < n && seam[i]);
        if (timerOn) markIn(seg[i].which, !sa, !sb, sa);  // таймер скрыт - флаги "в блоке" не ставим, секции рисуются полноценными окнами (полное скругление, своя рамка)
    }

    // верх каждой секции в стопке (сверху вниз), затем относительно верха якоря.
    // На шве секции ПЕРЕКРЫВАЮТСЯ на 1px (SEAM_OV): два отдельных слоёных окна иначе дают субпиксельную щель
    // на стыке - на фоне незаметно, но на яркой боковой линии читается как зазубрина. Перекрытие их сводит в одну линию.
    const int SEAM_OV = 1;
    std::vector<int> topY(n);
    { int y = 0; for (int i = 0; i < n; ++i) { topY[i] = y; y += Hs[seg[i].which] + (i + 1 < n ? (seam[i] ? -SEAM_OV : GAP) : 0); } }
    int anchorRel = topY[anchorIdx];
    int dyTgt[3] = {0, 0, 0};
    for (int i = 0; i < n; ++i) dyTgt[seg[i].which] = topY[i] - anchorRel;  // у якоря dy=0

    // смена состава/порядка - запустить анимацию (первый раз - без анимации, snap)
    int visBits = 0; for (auto& s : seg) visBits |= (1 << s.which);
    bool changed = !g_mergeHasCommit;
    if (g_mergeHasCommit) {
        if (visBits != g_mergeVisCommit) changed = true;
        else for (auto& s : seg) if (g_mergeDyCommit[s.which] != dyTgt[s.which]) changed = true;
    }
    ULONGLONG now = GetTickCount64();
    if (changed) {
        for (int i = 0; i < n; ++i) {
            int wch = seg[i].which;
            RECT c; int curTop = anchorTop; if (GetWindowRect(seg[i].wnd, &c)) curTop = c.top;
            g_mergeAnim.fromDy[wch] = curTop - anchorTop;
            g_mergeAnim.toDy[wch] = dyTgt[wch];
            g_mergeAnim.moving[wch] = (g_mergeAnim.fromDy[wch] != dyTgt[wch]);
        }
        g_mergeAnim.t0 = now; g_mergeAnim.dur = 760;
        g_mergeAnim.active = g_mergeHasCommit || g_mergeKick;  // первый расчёт - без анимации; но переключение мастера - анимируем
        g_mergeKick = false;
    }
    g_mergeHasCommit = true; g_mergeVisCommit = visBits;
    for (auto& s : seg) g_mergeDyCommit[s.which] = dyTgt[s.which];

    // интерполяция + смаз
    double e = 1.0; bool anim = g_mergeAnim.active; bool animAtEntry = anim;
    if (anim) {
        double p = (double)(now - g_mergeAnim.t0) / g_mergeAnim.dur;
        if (p >= 1.0) { p = 1.0; g_mergeAnim.active = false; anim = false; }
        e = mergeEaseOutCubic(p);
        float env = (float)sin(3.14159265 * p);  // огибающая смаза: 0 на концах, 1 в середине
        auto amp = [](int wch) {  // мелкий сдвиг почти не мылим, длинный перелёт - полный смаз
            float d = (float)fabs((double)(g_mergeAnim.toDy[wch] - g_mergeAnim.fromDy[wch]));
            return d < 2.f ? 0.f : (d > 90.f ? 1.f : d / 90.f);
        };
        if (g_merge.tIn && g_mergeAnim.moving[0]) g_merge.tBlur = env * amp(0);
        if (g_merge.fIn && g_mergeAnim.moving[1]) g_merge.fBlur = env * amp(1);
        if (g_merge.rIn && g_mergeAnim.moving[2]) g_merge.rBlur = env * amp(2);
    }

    // позиции окон (якорь не двигаем - его держит ОС/перетаскивание)
    for (int i = 0; i < n; ++i) {
        if (i == anchorIdx) continue;
        int wch = seg[i].which;
        int dy = anim ? (int)lround(g_mergeAnim.fromDy[wch] + (g_mergeAnim.toDy[wch] - g_mergeAnim.fromDy[wch]) * e) : dyTgt[wch];
        int top = anchorTop + dy;
        RECT c; if (!GetWindowRect(seg[i].wnd, &c)) continue;
        if (c.left != anchorLeft || c.top != top)
            SetWindowPos(seg[i].wnd, nullptr, anchorLeft, top, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    }

    // наведение на любую секцию блока - подсветить весь блок
    bool hov = false;
    if (g_merge.on) {
        POINT cp; GetCursorPos(&cp);
        RECT uni; bool haveU = false;
        for (int i = 0; i < n; ++i) { RECT r; if (GetWindowRect(seg[i].wnd, &r)) { if (!haveU) { uni = r; haveU = true; } else UnionRect(&uni, &uni, &r); } }
        hov = haveU && PtInRect(&uni, cp) != 0;
    }
    g_merge.hover = hov;

    // перерисовать все секции при смене вида склейки/наведения, и каждый кадр пока идёт анимация (меняется смаз)
    unsigned vis = (g_merge.on ? 1u : 0) | (g_merge.tIn ? 2u : 0) | (g_merge.fIn ? 4u : 0) | (g_merge.rIn ? 8u : 0)
                 | (g_merge.tRoundTop ? 16u : 0) | (g_merge.tRoundBot ? 32u : 0) | (g_merge.tSeamTop ? 64u : 0)
                 | (g_merge.fRoundTop ? 128u : 0) | (g_merge.fRoundBot ? 256u : 0) | (g_merge.fSeamTop ? 512u : 0)
                 | (g_merge.rRoundTop ? 1024u : 0) | (g_merge.rRoundBot ? 2048u : 0) | (g_merge.rSeamTop ? 4096u : 0)
                 | (hov ? 8192u : 0);
    static unsigned prevVis = 0xFFFFFFFFu;
    if (vis != prevVis || animAtEntry) {
        prevVis = vis;
        g_pnForce = true; g_stSig.clear(); g_rsSig.clear();
        g_dirty = true;  // таймер рисуется по тику, не по WM_PAINT
    }
}

// единая панель: окно-якорь стопки. Таймер, если он в merge и виден; иначе первая видимая секция по mergeOrder.
// Перетаскивание любой секции блока адресуется якорю (его место держит ОС), остальные едут за ним через mergeLayout.
static HWND mergeAnchorWnd() {
    if (!cfg.mergeDock) return nullptr;
    bool vis[3] = {g_hwnd && IsWindowVisible(g_hwnd) && !g_timerHidden,
                   g_frStrip && IsWindowVisible(g_frStrip),
                   g_rsStrip && IsWindowVisible(g_rsStrip) && !g_rsHidden};
    bool chk[3] = {cfg.mergeTimer != 0, cfg.mergeFriends != 0, cfg.mergeRaid != 0};
    HWND wnd[3] = {g_hwnd, g_frStrip, g_rsStrip};
    if (vis[0] && chk[0]) return g_hwnd;  // таймер - якорь стопки
    for (int pass = 0; pass < 2; ++pass)
        for (int oi = 0; oi < 3; ++oi) {
            int id = cfg.mergeOrder[oi];
            if (id < 0 || id > 2 || !vis[id]) continue;
            if ((pass == 0) != chk[id]) continue;
            return wnd[id];
        }
    return nullptr;
}

// верхняя НЕтаймерная секция блока (друзья/рейд) по порядку - её место = место всего блока без таймера
static HWND mergeBlockTopSection() {
    bool vis[3] = {false,
                   g_frStrip && IsWindowVisible(g_frStrip),
                   g_rsStrip && IsWindowVisible(g_rsStrip) && !g_rsHidden};
    bool chk[3] = {false, cfg.mergeFriends != 0, cfg.mergeRaid != 0};
    HWND wnd[3] = {g_hwnd, g_frStrip, g_rsStrip};
    for (int pass = 0; pass < 2; ++pass)
        for (int oi = 0; oi < 3; ++oi) {
            int id = cfg.mergeOrder[oi];
            if (id < 1 || id > 2 || !vis[id]) continue;
            if ((pass == 0) != chk[id]) continue;
            return wnd[id];
        }
    return g_frStrip;
}

// Единая панель, таймер скрыли/показали биндом: блок уезжает на сохранённое свободное место (как отдельная панель друзей) и обратно.
// Без этого mergeLayout оставлял блок висеть там, где был таймер, своим масштабом - виделось как скачок и уход «не туда».
static void mergeTimerHidden(bool hidden) {
    HWND top = mergeBlockTopSection();
    if (!top) return;
    if (hidden) {
        panelHidePosLoad();
        if (g_pnHideHave) {  // есть сохранённое место без таймера - ставим блок туда (верхнюю секцию, остальные сложит mergeLayout)
            RECT r; GetWindowRect(top, &r);
            int w = r.right - r.left, h = r.bottom - r.top;
            RECT to = {g_pnHidePos.x, g_pnHidePos.y, g_pnHidePos.x + w, g_pnHidePos.y + h};
            HMONITOR mon = MonitorFromRect(&to, MONITOR_DEFAULTTONEAREST);
            MONITORINFO mi = {sizeof(mi)};
            if (GetMonitorInfoW(mon, &mi)) {  // не уезжаем за экран
                RECT& wa = mi.rcWork;
                int dx = to.right > wa.right ? wa.right - to.right : to.left < wa.left ? wa.left - to.left : 0;
                int dy = to.bottom > wa.bottom ? wa.bottom - to.bottom : to.top < wa.top ? wa.top - to.top : 0;
                OffsetRect(&to, dx, dy);
            }
            SetWindowPos(top, nullptr, to.left, to.top, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        }
        flash(T(L"друзья откреплены: таймер скрыт"), 1500);
    } else {
        RECT r; if (GetWindowRect(top, &r)) panelHidePosSet(r.left, r.top);  // запоминаем, где стоял блок без таймера
    }
    g_pnForce = true; g_stSig.clear(); g_rsSig.clear();
    mergeLayout();
}

// таймер тащат - прикреплённые друзья и рейд едут синхронно от его нового места (единое целое, без отцепления)
static void dockFollowTimer(const RECT& t) {
    if (cfg.mergeDock) { mergeLayout(); return; }  // единая панель: раскладку держит mergeLayout
    RECT frRect = {}; bool haveFr = false;
    if (g_pnDock && g_frStrip && IsWindowVisible(g_frStrip) && !g_pnAnim.on && !g_pnDragging) {
        RECT want = panelDockRectFrom(t, g_pnDock, g_pnDockOff);
        SetWindowPos(g_frStrip, nullptr, want.left, want.top, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        frRect = want; haveFr = true;
    }
    if (g_rsDock && g_rsStrip && IsWindowVisible(g_rsStrip) && !g_rsDragging) {
        int eto = raidEffTo();
        RECT anchor;
        if (eto == 0) anchor = t;                               // рейд прикреплён к таймеру
        else if (haveFr) anchor = frRect;                       // к друзьям - к их новому месту
        else GetWindowRect(g_frStrip, &anchor);
        RECT want = raidDockRectFrom(anchor, g_rsDock, g_rsDockOff);
        if (eto == 0) rsPushAway(want, g_rsDock, (int)friendsPushPx(t));  // друзей вставляют между - рейд отходит дальше
        SetWindowPos(g_rsStrip, nullptr, want.left, want.top, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    }
}

static RECT raidUnpinRect() {  // значок цепочки справа вверху рейд-окна (экранные координаты)
    RECT wr; GetWindowRect(g_rsStrip, &wr);
    REAL k = (wr.right - wr.left) / 280.0f;
    int cx = wr.right - (int)(18 * k), cy = wr.top + (int)(15 * k), rr = (int)(13 * k);
    return RECT{cx - rr, cy - rr, cx + rr, cy + rr};
}
static void raidUndock() {
    if (!g_rsDock || !g_rsStrip) { g_rsDock = 0; g_rsDockTo = 0; raidCfgSave(); return; }
    RECT from; GetWindowRect(g_rsStrip, &from);
    g_rsDock = 0; g_rsDockTo = 0;
    g_rsX = from.left; g_rsY = from.top;
    raidCfgSave();
    g_rsSig.clear();
    flash(T(L"оверлей рейда: откреплён"), 1500);
}

// какое место прикрепления под курсором (к таймеру или к друзьям); g_rsHovSide != 0 - есть выбор
static void raidGuidesHitTest() {
    POINT c; GetCursorPos(&c);
    g_rsHovTo = 0; g_rsHovSide = 0;
    g_rsGuideWant = false;
    int best = INT_MAX;
    RECT rr; int rtop = (g_rsStrip && GetWindowRect(g_rsStrip, &rr)) ? rr.top : c.y;  // куда перетаскивают (для слева/справа)
    for (int to = 0; to <= 1; ++to) {
        if (!raidAnchorOk(to)) continue;
        HWND a = to == 1 ? g_frStrip : g_hwnd;
        RECT ar; GetWindowRect(a, &ar);
        float off = raidSideOff(ar, rtop);
        RECT near_ = ar; InflateRect(&near_, (ar.right - ar.left) + 150, (ar.bottom - ar.top) + 150);
        if (PtInRect(&near_, c)) g_rsGuideWant = true;
        for (int i = 1; i <= 4; ++i) {
            if (raidGuideSkip(to, i)) continue;  // дубль «снизу таймера» - не показываем у друзей сверху
            RECT s = raidDockRectOf(a, i, off);
            RECT hit = s; InflateRect(&hit, 26, 26);
            if (!PtInRect(&hit, c)) continue;
            int cx = (s.left + s.right) / 2 - c.x, cy = (s.top + s.bottom) / 2 - c.y, d = cx * cx + cy * cy;
            if (d < best) { best = d; g_rsHovTo = to; g_rsHovSide = i; }
        }
    }
}

// места прикрепления вокруг таймера и панели друзей (одно слоёное окно на оба якоря)
static void raidGuidesRender() {
    const Pal& P = pal();
    bool okTo[2] = {raidAnchorOk(0), raidAnchorOk(1)};
    if (!okTo[0] && !okTo[1]) return;
    RECT pts[2][5]; RECT anchorRc[2]; RECT all = {}; bool have = false;
    REAL k = 1.0f;
    RECT rr; int rtop = (g_rsStrip && GetWindowRect(g_rsStrip, &rr)) ? rr.top : 0;
    for (int to = 0; to <= 1; ++to) {
        if (!okTo[to]) continue;
        HWND a = to == 1 ? g_frStrip : g_hwnd;
        GetWindowRect(a, &anchorRc[to]);
        k = max(0.6f, (anchorRc[to].right - anchorRc[to].left) / 280.0f);
        float off = raidSideOff(anchorRc[to], rtop);
        if (!have) { all = anchorRc[to]; have = true; } else UnionRect(&all, &all, &anchorRc[to]);
        for (int i = 1; i <= 4; ++i) { pts[to][i] = raidDockRectOf(a, i, off); UnionRect(&all, &all, &pts[to][i]); }
    }
    int m = (int)(26 * k); InflateRect(&all, m, m);
    int W = all.right - all.left, H = all.bottom - all.top;
    if (W <= 0 || H <= 0) return;
    if (!g_rsGuide) {
        static bool reg = false;
        if (!reg) {
            WNDCLASSEXW wc = {}; wc.cbSize = sizeof(wc); wc.lpfnWndProc = DefWindowProcW; wc.hInstance = g_inst;
            wc.lpszClassName = L"ArcSyncRaidGuide_horr1zzon"; RegisterClassExW(&wc); reg = true;
        }
        g_rsGuide = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
                                    L"ArcSyncRaidGuide_horr1zzon", L"", WS_POPUP, 0, 0, 10, 10, nullptr, nullptr, g_inst, nullptr);
        if (!g_rsGuide) return;
    }
    HDC sdc = GetDC(nullptr);
    HDC mdc = CreateCompatibleDC(sdc);
    BITMAPINFO bi = {}; bi.bmiHeader.biSize = sizeof(bi.bmiHeader); bi.bmiHeader.biWidth = W; bi.bmiHeader.biHeight = -H;
    bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
    void* bits = nullptr;
    HBITMAP dib = CreateDIBSection(sdc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    HGDIOBJ old = SelectObject(mdc, dib);
    {
        Bitmap bmp(W, H, W * 4, PixelFormat32bppPARGB, (BYTE*)bits);
        Graphics g(&bmp);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
        g.Clear(Color(0, 0, 0, 0));
        Font f(g_ffSemi, 11 * k, g_semiStyle, UnitPixel);
        double ph = (GetTickCount64() % 1400) / 1400.0;
        float pulse = 0.5f + 0.5f * (float)sin(ph * 6.2831853);
        static const wchar_t* lbl[5] = {L"", L"Прикрепить сверху", L"Прикрепить снизу", L"Прикрепить слева", L"Прикрепить справа"};
        Color ac = P.accent;
        for (int to = 0; to <= 1; ++to) {
            if (!okTo[to]) continue;
            for (int i = 1; i <= 4; ++i) {
                if (raidGuideSkip(to, i)) continue;  // дубль «снизу таймера»
                RECT& s = pts[to][i];
                RectF r((REAL)(s.left - all.left), (REAL)(s.top - all.top), (REAL)(s.right - s.left), (REAL)(s.bottom - s.top));
                bool hot = g_rsHovTo == to && g_rsHovSide == i;
                REAL rad = 14 * k;
                if (hot) {
                    for (int q = 4; q >= 1; --q)
                        strokeRound(g, withA(ac, (BYTE)((14 + 10 * pulse) * (5 - q))), 2.2f * k * q,
                                    RectF(r.X - q * 1.6f * k, r.Y - q * 1.6f * k, r.Width + q * 3.2f * k, r.Height + q * 3.2f * k), rad + q * 1.6f * k);
                    LinearGradientBrush lb(PointF(0, r.Y), PointF(0, r.GetBottom() + 1), withA(ac, 95), withA(ac, 45));
                    GraphicsPath gp; roundPath(gp, r.X, r.Y, r.Width, r.Height, rad);
                    g.FillPath(&lb, &gp);
                    strokeRound(g, withA(ac, 255), 1.6f * k, r, rad);
                    drawTextIn(g, T(lbl[i]), &f, Color(255, 255, 255, 255), r, 1);
                    RectF tr((REAL)(anchorRc[to].left - all.left), (REAL)(anchorRc[to].top - all.top),
                             (REAL)(anchorRc[to].right - anchorRc[to].left), (REAL)(anchorRc[to].bottom - anchorRc[to].top));
                    REAL lw = 3 * k;
                    RectF edge = i == 1 ? RectF(tr.X + rad, tr.Y - lw / 2, tr.Width - rad * 2, lw)
                               : i == 2 ? RectF(tr.X + rad, tr.GetBottom() - lw / 2, tr.Width - rad * 2, lw)
                               : i == 3 ? RectF(tr.X - lw / 2, tr.Y + rad, lw, tr.Height - rad * 2)
                                        : RectF(tr.GetRight() - lw / 2, tr.Y + rad, lw, tr.Height - rad * 2);
                    for (int q = 3; q >= 1; --q)
                        fillRound(g, withA(ac, (BYTE)(40 * (4 - q))), RectF(edge.X - q * 2 * k, edge.Y - q * 2 * k, edge.Width + q * 4 * k, edge.Height + q * 4 * k), lw + q * 2 * k);
                    fillRound(g, withA(ac, 255), edge, lw / 2);
                } else {
                    fillRound(g, withA(ac, 22), r, rad);
                    Pen dp(withA(ac, 150), 1.4f * k); dp.SetDashStyle(DashStyleDash);
                    GraphicsPath gp; roundPath(gp, r.X, r.Y, r.Width, r.Height, rad);
                    g.DrawPath(&dp, &gp);
                }
            }
        }
    }
    POINT src = {0, 0}, dst = {all.left, all.top};
    SIZE sz = {W, H};
    BLENDFUNCTION bf = {AC_SRC_OVER, 0, (BYTE)lround(255 * g_rsGuideA), AC_SRC_ALPHA};
    UpdateLayeredWindow(g_rsGuide, sdc, &dst, &sz, mdc, &src, 0, &bf, ULW_ALPHA);
    SelectObject(mdc, old); DeleteObject(dib); DeleteDC(mdc); ReleaseDC(nullptr, sdc);
    SetWindowPos(g_rsGuide, g_rsStrip ? g_rsStrip : HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    if (!IsWindowVisible(g_rsGuide)) ShowWindow(g_rsGuide, SW_SHOWNOACTIVATE);
}
static void raidGuidesTick(HWND panel) {
    float target = g_rsGuideWant ? 1.0f : 0.0f;
    g_rsGuideA += (target - g_rsGuideA) * 0.25f;
    if (fabsf(target - g_rsGuideA) < 0.02f) g_rsGuideA = target;
    if (g_rsGuideA <= 0.001f) {
        if (g_rsGuide && IsWindowVisible(g_rsGuide)) ShowWindow(g_rsGuide, SW_HIDE);
        if (!g_rsDragging) KillTimer(panel, 7);
        return;
    }
    raidGuidesRender();
}

static void raidMenu() {
    std::vector<PopItem> items;
    if (g_rsDock) { PopItem it; it.text = T(L"Открепить"); it.icon = 0xE77A; items.push_back(it); }
    { PopItem it; it.text = T(L"Скрыть оверлей рейда"); it.icon = 0xED1A; items.push_back(it); }
    int c = appMenu(nullptr, items);
    if (c < 0) return;
    if (g_rsDock && c == 0) raidUndock();
    else g_rsHidden = true;
}
static LRESULT CALLBACK raidProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_NCHITTEST:
        return cfg.locked ? HTTRANSPARENT : HTCLIENT;
    case WM_SETCURSOR: {
        if (LOWORD(lp) != HTCLIENT || cfg.locked) break;
        POINT sp; GetCursorPos(&sp);
        int e = (cfg.mergeDock && g_merge.rIn) ? 0 : (g_rsEdges ? g_rsEdges : raidHitEdges(w, sp));
        LPCWSTR c = IDC_SIZEALL;
        if (e == (EDGE_L | EDGE_T) || e == (EDGE_R | EDGE_B)) c = IDC_SIZENWSE;
        else if (e == (EDGE_R | EDGE_T) || e == (EDGE_L | EDGE_B)) c = IDC_SIZENESW;
        else if (e & (EDGE_L | EDGE_R)) c = IDC_SIZEWE;
        else if (e) c = IDC_SIZENS;
        SetCursor(LoadCursorW(nullptr, c));
        return TRUE;
    }
    case WM_LBUTTONDOWN: {
        if (cfg.locked) return 0;
        POINT c; GetCursorPos(&c);
        g_rsEdges = raidHitEdges(w, c);
        if (cfg.mergeDock && g_merge.rIn) g_rsEdges = 0;  // в единой панели секция не меняет размер отдельно - только весь блок
        if (g_rsEdges) {  // потянули за край - меняем размер (масштаб)
            g_rsStartPt = c; GetWindowRect(w, &g_rsStartRc); g_rsStartScale = raidScale();
            SetCapture(w);
            return 0;
        }
        g_rsPressPt = c;
        g_rsPress = true;
        SetCapture(w);
        return 0;
    }
    case WM_MOUSEMOVE: {
        POINT c; GetCursorPos(&c);
        if (g_rsEdges) {  // ресайз за край, пропорции сохраняются (как у панели друзей)
            int sw = g_rsStartRc.right - g_rsStartRc.left, sh = g_rsStartRc.bottom - g_rsStartRc.top;
            int dx = c.x - g_rsStartPt.x, dy = c.y - g_rsStartPt.y;
            double fH = -1, fV = -1;
            if (g_rsEdges & EDGE_R) fH = (double)(sw + dx) / sw;
            if (g_rsEdges & EDGE_L) fH = (double)(sw - dx) / sw;
            if (g_rsEdges & EDGE_B) fV = (double)(sh + dy) / sh;
            if (g_rsEdges & EDGE_T) fV = (double)(sh - dy) / sh;
            double f = fH > fV ? fH : fV;
            if (f <= 0) return 0;
            int s = max(60, min(400, (int)lround(g_rsStartScale * f)));
            if (s != raidScale()) {
                raidSetScale(s);
                REAL k = raidFreeK();
                int nW = (int)(280 * k), nH = (int)lround(sh * (double)s / g_rsStartScale);
                g_rsX = (g_rsEdges & EDGE_L) ? g_rsStartRc.right - nW : g_rsStartRc.left;
                g_rsY = (g_rsEdges & EDGE_T) ? g_rsStartRc.bottom - nH : g_rsStartRc.top;
            }
            return 0;
        }
        if (g_rsPress) {  // нажатие без движения поток не держит; сдвинули - перемещение системой (при сдвиге отцепится)
            if (abs(c.x - g_rsPressPt.x) > GetSystemMetrics(SM_CXDRAG) || abs(c.y - g_rsPressPt.y) > GetSystemMetrics(SM_CYDRAG)) {
                g_rsPress = false;
                ReleaseCapture();
                // единая панель: тянем за рейд - двигается весь блок (тащим якорь стопки, остальные едут следом)
                HWND anc = (cfg.mergeDock && g_merge.rIn && !cfg.locked) ? mergeAnchorWnd() : nullptr;
                SendMessageW(anc ? anc : w, WM_NCLBUTTONDOWN, HTCAPTION, MAKELPARAM(c.x, c.y));
            }
            return 0;
        }
        break;
    }
    case WM_LBUTTONUP:
        if (g_rsEdges) { g_rsEdges = 0; ReleaseCapture(); raidCfgSave(); g_rsSig.clear(); return 0; }
        if (g_rsPress) { g_rsPress = false; ReleaseCapture(); }
        break;
    case WM_CAPTURECHANGED:
        if (g_rsEdges) { g_rsEdges = 0; raidCfgSave(); g_rsSig.clear(); }
        g_rsPress = false;
        break;
    case WM_MOUSEWHEEL: {  // колесо - размер, как у таймера и панели друзей
        if (cfg.locked || g_rsDock) return 0;  // прикреплён - размер от якоря
        double steps = (double)GET_WHEEL_DELTA_WPARAM(wp) / WHEEL_DELTA;
        raidSetScale((int)lround(raidScale() + steps * 5));
        raidCfgSave();
        return 0;
    }
    case WM_ENTERSIZEMOVE:  // началось системное перемещение - показываем места прикрепления
        g_rsDragging = true;
        g_rsDragFromDock = g_rsDock != 0;
        if (g_rsDock) { g_rsDock = 0; g_rsDockTo = 0; }  // потащили прикреплённый - отцепляем
        g_rsHovSide = 0;
        raidGuidesHitTest();
        SetTimer(w, 7, 16, nullptr);
        return 0;
    case WM_MOVING:
        raidGuidesHitTest();
        return 0;
    case WM_TIMER:
        if (wp == 7) raidGuidesTick(w);
        return 0;
    case WM_EXITSIZEMOVE: {
        g_rsDragging = false;
        RECT r; GetWindowRect(w, &r);
        g_rsX = r.left; g_rsY = r.top;
        int side = g_rsHovSide, to = g_rsHovTo;
        g_rsHovSide = 0; g_rsGuideWant = false;
        if (side) {  // прикрепить к выбранному якорю и стороне
            if (side >= 3) {  // слева/справа - на той высоте, где отпустили
                RECT a; GetWindowRect(to == 1 ? g_frStrip : g_hwnd, &a);
                g_rsDockOff = raidSideOff(a, g_rsY);
            }
            g_rsDock = side; g_rsDockTo = to;
            static const wchar_t* nm[5] = {L"", L"оверлей рейда: прикреплён сверху", L"оверлей рейда: прикреплён снизу", L"оверлей рейда: прикреплён слева", L"оверлей рейда: прикреплён справа"};
            flash(T(nm[side]), 1500);
        }
        g_rsDragFromDock = false;
        raidCfgSave();
        g_rsSig.clear();
        return 0;
    }
    case WM_RBUTTONUP:
        if (!cfg.locked) raidMenu();
        return 0;
    case WM_DESTROY:
        if (g_rsDib) { DeleteObject(g_rsDib); g_rsDib = nullptr; }
        if (g_rsDC) { DeleteDC(g_rsDC); g_rsDC = nullptr; }
        g_rsStrip = nullptr;
        break;
    }
    return DefWindowProcW(w, msg, wp, lp);
}

static void raidTick(ULONGLONG now) {
    if (!g_rsPosLoaded) { g_rsPosLoaded = true; raidPosLoad(); }
    if (mergeToggleActive()) g_rsSig.clear();  // перелив переключения мастера: держим покадровую перерисовку рейда
    {   // плавная вставка: рейд между таймером и друзьями (друзья вниз, g_rsBetween) ИЛИ друзья между таймером и рейдом (рейд вниз, g_frBetween)
        bool shown = g_rsStrip && IsWindowVisible(g_rsStrip);
        bool frIns = friendsInsertingBelow();
        bool betweenTarget = !frIns && g_pnDock != 0 && ((shown && g_rsDockTo == 0 && g_rsDock == g_pnDock) ||
                              (g_rsDragging && g_rsGuideWant && g_rsHovTo == 0 && g_rsHovSide == g_pnDock));
        float bt = betweenTarget ? 1.0f : 0.0f;
        g_rsBetween += (bt - g_rsBetween) * 0.25f;
        if (fabsf(bt - g_rsBetween) < 0.01f) g_rsBetween = bt;
        float bf = frIns ? 1.0f : 0.0f;
        g_frBetween += (bf - g_frBetween) * 0.25f;
        if (fabsf(bf - g_frBetween) < 0.01f) g_frBetween = bf;
    }
    bool logged = accLoggedIn();
    std::vector<FrRow> rows;
    if (logged) {
        accLock();
        for (auto& r : g_fr)
            if (r.st > 0 && r.same) rows.push_back(r);
        if (g_grp.in)  // участник группы не из друзей, но в одном рейде
            for (auto& m : g_grp.mem) {
                if (m.me || !m.same || m.st <= 0) continue;
                bool fr = false;
                for (auto& r : g_fr) if (r.id == m.id) { fr = true; break; }
                if (fr) continue;
                FrRow r = m;
                rows.push_back(r);
            }
        accUnlock();
    }
    // показываем, когда есть кто-то в рейде; плюс пустым - в режиме перемещения (!cfg.locked), если включено в настройках
    bool want = logged && !g_gameHidden && !g_hidden && !g_rsHidden && (!rows.empty() || (!cfg.locked && cfg.rsMoveShow));  // не зависит от тумблера списка друзей - у рейд-оверлея свой показ/бинд
    if (!g_rsStrip) {
        if (!want) return;
        static bool reg = false;
        if (!reg) {
            WNDCLASSEXW wc = {};
            wc.cbSize = sizeof(wc);
            wc.lpfnWndProc = raidProc;
            wc.hInstance = g_inst;
            wc.hCursor = LoadCursorW(nullptr, IDC_SIZEALL);
            wc.lpszClassName = L"ArcSyncRaidPanel_horr1zzon";
            RegisterClassExW(&wc);
            reg = true;
        }
        g_rsStrip = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"ArcSyncRaidPanel_horr1zzon", L"",
                                    WS_POPUP, 0, 0, 10, 10, nullptr, nullptr, g_inst, nullptr);
        if (!g_rsStrip) return;
    }
    if (!want) {
        if (IsWindowVisible(g_rsStrip)) ShowWindow(g_rsStrip, SW_HIDE);
        g_rsSig.clear();
        return;
    }
    LONG_PTR ex = GetWindowLongPtrW(g_rsStrip, GWL_EXSTYLE), nex = ex;
    if (cfg.locked) nex |= WS_EX_TRANSPARENT;
    else nex &= ~(LONG_PTR)WS_EX_TRANSPARENT;
    if (nex != ex) SetWindowLongPtrW(g_rsStrip, GWL_EXSTYLE, nex);

    REAL k = panelFreeK();
    bool fxBusy = false;
    static std::map<std::wstring, ULONGLONG> sameAt;
    for (auto& r : rows) {
        if (r.same) sameAt[r.id] = now;
        auto it = sameAt.find(r.id);
        bool sameHold = r.same || (it != sameAt.end() && now - it->second < 15000);
        fxBusy |= rowFxUpdate(r.id, r.same != 0, sameHold && r.down && r.st == 2, now);
    }
    for (auto& r : rows) fxBusy |= vitUpdate(r, now);
    fxBusy |= grpLayoutUpdate(rows, now, g_rsGrp, RS_TOP, g_rsRowsU);
    if (rows.empty()) g_rsRowsU = 2.7f;  // пустая заглушка - две строки подсказки

    bool docked = g_rsDock && raidAnchorOk(raidEffTo()) && !g_rsDragging;  // прикреплён и якорь на экране (при скрытом таймере - друзья)
    int w, h, x, y;
    if (cfg.mergeDock) {  // единая панель: позицию держит mergeLayout, ширина общая
        if (g_hwnd && IsWindowVisible(g_hwnd) && !g_timerHidden && cfg.mergeTimer) {
            RECT tr; GetWindowRect(g_hwnd, &tr);
            w = max(60, (int)(tr.right - tr.left));  // таймер виден и отмечен - ширина от него
        } else if (g_frStrip && IsWindowVisible(g_frStrip) && g_stW > 0) {
            w = max(60, g_stW);  // таймер скрыт/снят - ширина как у списка друзей (один размер)
        } else {
            w = max(60, (int)(280 * raidFreeK()));  // нет и друзей - своя ширина
        }
        k = w / 280.0f;
        h = max(20, (int)((RS_TOP + g_rsRowsU * 22 + 6) * k));
        RECT cr; GetWindowRect(g_rsStrip, &cr); x = cr.left; y = cr.top;
    } else if (docked) {  // место и размер - от якоря (таймер или панель друзей), следуем за ним каждый кадр
        RECT dr = raidDockRect();
        x = dr.left; y = dr.top;
        w = max(60, (int)(dr.right - dr.left));
        h = max(20, (int)(dr.bottom - dr.top));
        k = w / 280.0f;
    } else {
        k = raidFreeK();
        w = (int)(280 * k);
        h = (int)((RS_TOP + g_rsRowsU * 22 + 6) * k);
        if (g_rsX == INT_MIN) {  // место по умолчанию - под панелью друзей (или под таймером)
            RECT fr;
            if (g_frStrip && GetWindowRect(g_frStrip, &fr)) { g_rsX = fr.left; g_rsY = fr.bottom + (int)(8 * k); }
            else { RECT orc; GetWindowRect(g_hwnd, &orc); g_rsX = orc.left; g_rsY = orc.bottom + (int)(8 * k); }
        }
        RECT want_rc = {g_rsX, g_rsY, g_rsX + w, g_rsY + h};
        MONITORINFO mi = {sizeof(mi)};
        GetMonitorInfoW(MonitorFromRect(&want_rc, MONITOR_DEFAULTTONEAREST), &mi);
        x = max((int)mi.rcWork.left, min(g_rsX, (int)mi.rcWork.right - w));
        y = max((int)mi.rcWork.top, min(g_rsY, (int)mi.rcWork.bottom - h));
    }
    int unpinBtn = 0;  // кнопок открепления нет: откреплять перетаскиванием

    std::wstring sig;
    sig += L"u" + std::to_wstring(unpinBtn) + L";";
    if (g_rsGrp.n) sig += L"grp" + std::to_wstring(g_rsGrp.n) + L";";
    if (fxBusy) sig += L"fx" + std::to_wstring(now / 33) + L";";
    else if (winterOvOn()) sig += L"sn" + std::to_wstring(now / 50) + L";";
    for (auto& r : rows) sig += r.nick + L"|" + frStText(r) + (r.same && r.down ? L"!" : L"") + L"/" + std::to_wstring(r.hp) + L"." + std::to_wstring(r.ar) + L"." + std::to_wstring(r.an) + L";";
    sig += L"lk" + std::to_wstring(g_lookGen) + L"/" + std::to_wstring(w) + L"x" + std::to_wstring(h) + L"@" + std::to_wstring(cfg.theme) + (cfg.themeOv ? L"t" : L"") + (cfg.winterOv ? L"w" : L"") +
           L"/" + std::to_wstring(cfg.opacity) + (cfg.locked ? L"L" : L"U") + std::to_wstring(x) + L"," + std::to_wstring(y);
    if (cfg.mergeDock) sig += L"mg" + std::to_wstring((g_merge.rIn ? 1 : 0) | (g_merge.rRoundTop ? 2 : 0) | (g_merge.rRoundBot ? 4 : 0) | (g_merge.rSeamTop ? 8 : 0) | (g_merge.hover && g_merge.on ? 16 : 0));
    if (sig != g_rsSig) {
        g_rsSig = sig;
        HDC sdc = GetDC(nullptr);
        if (!g_rsDC) g_rsDC = CreateCompatibleDC(sdc);
        if (!g_rsDib || g_rsW != w || g_rsH != h) {
            if (g_rsDib) DeleteObject(g_rsDib);
            BITMAPINFO bi = {};
            bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
            bi.bmiHeader.biWidth = w;
            bi.bmiHeader.biHeight = -h;
            bi.bmiHeader.biPlanes = 1;
            bi.bmiHeader.biBitCount = 32;
            bi.bmiHeader.biCompression = BI_RGB;
            g_rsDib = CreateDIBSection(sdc, &bi, DIB_RGB_COLORS, &g_rsBits, nullptr, 0);
            g_rsW = w;
            g_rsH = h;
        }
        if (g_rsDib) {
            HGDIOBJ old = SelectObject(g_rsDC, g_rsDib);
            {
                Bitmap bmp(w, h, w * 4, PixelFormat32bppPARGB, (BYTE*)g_rsBits);
                Graphics gg(&bmp);
                panelPaint(gg, rows, (int)rows.size(), w, h, k, !cfg.locked, true, g_rsGrp, RS_TOP, unpinBtn);
            }
            float mblur = cfg.mergeDock ? g_merge.rBlur : 0;  // единая панель: смаз рейда при перестановке
            if (mblur > 0.01f) mergeVBlur(g_rsBits, w, h, (int)lround(2.5f * mblur));
            POINT src = {0, 0}, dst = {x, y};
            if (g_rsDragging || g_timerDragging) { RECT cr; GetWindowRect(g_rsStrip, &cr); dst = {cr.left, cr.top}; }  // тащат - место держит система/WM_MOVING
            SIZE sz = {w, h};
            BYTE a = (BYTE)lround(cfg.opacity * 2.55 * (1.0f - 0.10f * mblur));
            if (mergeHideSection(2)) a = 2;  // единая панель: рейд рисует окно-поверхность; само окно невидимо, но ловит ввод
            if (mergeToggleActive()) a = (BYTE)lround(a * mergeToggleFade());  // перелив на момент переключения мастера
            BLENDFUNCTION bf = {AC_SRC_OVER, 0, a, AC_SRC_ALPHA};
            UpdateLayeredWindow(g_rsStrip, sdc, &dst, &sz, g_rsDC, &src, 0, &bf, ULW_ALPHA);
            SelectObject(g_rsDC, old);
        }
        ReleaseDC(nullptr, sdc);
        mergeCompose();  // единая панель: пересобрать общий кадр после обновления рейда
    }
    {
        static ULONGLONG topAt = 0;
        if (!g_popMenuOpen && (now - topAt >= 1000 || !IsWindowVisible(g_rsStrip))) { topAt = now; SetWindowPos(g_rsStrip, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE); }
    }
    if (!IsWindowVisible(g_rsStrip)) ShowWindow(g_rsStrip, SW_SHOWNOACTIVATE);
}

