// --- анимация интерфейса настроек ---
// Наведение, нажатие и переключатели плавно догоняют свое состояние; смена вкладки - короткий fade + сдвиг.
static int g_tut = -1;  // шаг обучения (-1 - не идет)
static const int ANIM_IDS = 1024;
static float g_hovA[ANIM_IDS];          // 0..1 подсветка наведения
static float g_onA[ANIM_IDS];           // 0..1 положение переключателя
static signed char g_onT[ANIM_IDS];     // цель переключателя (-1 - еще не видели)
static int g_pressId = 0;
static bool g_pressDown = false;
static float g_pressA = 0;
static float g_tabA = 0;                // плавающая позиция выделения вкладки
static ULONGLONG g_pageT = 0;           // момент смены вкладки
static ULONGLONG g_animLast = 0;
static const int PAGE_ANIM_MS = 220;

static void animReset() {
    memset(g_hovA, 0, sizeof(g_hovA));
    memset(g_onT, -1, sizeof(g_onT));
    g_pressA = 0;
    g_pressDown = false;
    g_animLast = 0;
}
static REAL hovAmt(int id) { return id > 0 && id < ANIM_IDS ? g_hovA[id] : 0; }
static REAL pressAmt(int id) { return id == g_pressId ? g_pressA : 0; }
static REAL easeOut(REAL t) { t = t < 0 ? 0 : (t > 1 ? 1 : t); return 1 - (1 - t) * (1 - t) * (1 - t); }
static REAL pageAnim() { return easeOut((REAL)(GetTickCount64() - g_pageT) / PAGE_ANIM_MS); }

// один шаг; true - что-то еще движется
static ULONGLONG g_kAnimAt = 0;  // группы «Управления» раскрываются/сворачиваются (кадры 0,4 с)
static bool animStep(int page) {
    ULONGLONG now = GetTickCount64();
    float dt = g_animLast ? (float)(now - g_animLast) / 1000.0f : 0.016f;
    if (dt > 0.1f) dt = 0.1f;
    g_animLast = now;
    float kH = 1 - expf(-dt / 0.055f), kT = 1 - expf(-dt / 0.045f), kP = 1 - expf(-dt / (g_pressDown ? 0.03f : 0.07f));
    bool act = now - g_kAnimAt < 450;
    for (int i = 1; i < ANIM_IDS; ++i) {
        float t = g_hover == i ? 1.0f : 0.0f;
        float d = t - g_hovA[i];
        if (fabsf(d) > 0.004f) { g_hovA[i] += d * kH; act = true; }
        else g_hovA[i] = t;
        if (g_onT[i] >= 0) {
            float d2 = g_onT[i] - g_onA[i];
            if (fabsf(d2) > 0.004f) { g_onA[i] += d2 * kT; act = true; }
            else g_onA[i] = g_onT[i];
        }
    }
    float pt = g_pressDown ? 1.0f : 0.0f;
    if (fabsf(pt - g_pressA) > 0.004f) { g_pressA += (pt - g_pressA) * kP; act = true; }
    else g_pressA = pt;
    float tb = (float)tabPos(page) - g_tabA;
    if (fabsf(tb) > 0.003f) { g_tabA += tb * (1 - expf(-dt / 0.06f)); act = true; }
    else g_tabA = (float)tabPos(page);
    if (now - g_pageT < (ULONGLONG)PAGE_ANIM_MS + 20) act = true;
    return act;
}

static void animKick() {
    if (g_set) SetTimer(g_set, 3, 15, nullptr);
}

static void hoverFill(Graphics& g, int id, const RectF& r, REAL rad, const Color& hov) {
    REAL h = hovAmt(id);
    if (h > 0.01f) fillRound(g, withA(hov, (BYTE)(hov.GetA() * h)), r, rad);
}
// нажатие: кнопка чуть "проседает"
static RectF pressed(int id, const RectF& r) {
    REAL k = pressAmt(id) * SF(1.6f);
    return RectF(r.X + k, r.Y + k * 0.8f, r.Width - 2 * k, r.Height - 1.6f * k);
}
static Color mixC(const Color& a, const Color& b, REAL t) {
    auto m = [&](BYTE x, BYTE y) { return (BYTE)(x + (y - x) * t); };
    return Color(m(a.GetA(), b.GetA()), m(a.GetR(), b.GetR()), m(a.GetG(), b.GetG()), m(a.GetB(), b.GetB()));
}

// листаемая вкладка (12.12, «Внешний вид»): содержимое сдвинуто на g_uiDy, ниже g_uiClipB (нижняя панель кнопок) не нажимается
static REAL g_uiDy = 0, g_uiClipB = 0, g_uiClipT = 0;
static const int SRCH = 50;  // глобальный поиск - полоса на y=64 во всю ширину контента; содержимое всех вкладок сдвинуто на SRCH ниже неё
// временная подсветка настройки после перехода из поиска - чтобы сразу видеть, куда перекинуло
static ULONGLONG g_srchFlashAt = 0; static int g_srchFlashPg = -1, g_srchFlashBlk = -2, g_srchFlashId = 0;
static bool g_srchFlashHit = false; static RectF g_srchFlashRC;  // точный ряд настройки (координаты окна), пойман в uiRegion
static bool g_srchScrollWant = false; static REAL g_srchScrollVC = -1;  // прокрутить к найденной настройке: хотим прокрутку + центр видимой области листаемой вкладки
static const ULONGLONG SRCH_FLASH_MS = 1600;
static bool srchFlashLive() { if (!g_srchFlashAt) return false; if (GetTickCount64() - g_srchFlashAt >= SRCH_FLASH_MS) { g_srchFlashAt = 0; return false; } return true; }
static void srchFlashRect(Graphics& g, const RectF& r, REAL rad) {
    if (!g_srchFlashAt) return;
    ULONGLONG el = GetTickCount64() - g_srchFlashAt;
    if (el >= SRCH_FLASH_MS) return;
    float t = el / (float)SRCH_FLASH_MS, p = 1.0f - t;
    float pulse = 0.5f + 0.5f * fabsf(sinf(t * 3.14159265f * 3));
    const Pal& P = spal();
    fillRound(g, withA(P.accent, (BYTE)(70 * p * pulse)), r, rad);
    strokeRound(g, withA(P.accent, (BYTE)(200 * p)), SF(2), r, rad);
}
static REAL g_lookScroll = 0;  // насколько пролистана вкладка «Внешний вид» (пиксели)
static SmoothScroll g_lookSS, g_timerSS;  // плавный скролл страниц настроек
static const int LOOK_TOP = 94, LOOK_SHIFT = 34, LOOK_CARD_H = 676, LOOK_NY_Y = 64 + 676 + 12, LOOK_BOTTOM = 64 + 676 + 12 + 80 + 34 + 14;  // карточки ниже переключателя темы; низ содержимого (DIP)
static REAL lookMaxScroll() { return max(0.0f, SF(LOOK_BOTTOM) + SF(SRCH) - SF(SET_H - 62)); }
static REAL lookDy() { return SF(LOOK_SHIFT) - g_lookScroll; }
// вкладка «Таймер и оверлей» тоже листается колесом, если содержимое не влезает
static REAL g_timerScroll = 0;
static const int TIMER_TOP = 58, TIMER_BOTTOM = 700 + 248 + 16;  // верх контента (под заголовком) и низ последней карточки + отступ (DIP)
static REAL g_timerContentH = 0;  // фактическая высота контента вкладки «Оверлей» (блоки раскрываются - высота меняется)
static REAL timerMaxScroll() { return max(0.0f, (g_timerContentH > 0 ? g_timerContentH : SF(TIMER_BOTTOM)) + SF(SRCH) - SF(SET_H - 62)); }
// полоса прокрутки «Внешнего вида»: место запоминается при рисовании, тянется левой кнопкой (13.12)
static REAL g_lsbX = 0, g_lsbTop = 0, g_lsbH = 0, g_lsbVis = 0, g_lsbGrab = -1;  // g_lsbGrab - где схватили бегунок (-1 - не тянем)
static bool g_lsbHot = false;
static bool uiRegion(UI& u, int id, const RectF& r) {
    if (u.mode == UI_HIT && r.Contains((REAL)u.pt.x, (REAL)u.pt.y - g_uiDy) && (g_uiClipB <= 0 || (u.pt.y < g_uiClipB && u.pt.y >= g_uiClipT))) u.hit = id;
    if (u.mode == UI_PAINT) wxBtn(RectF(r.X, r.Y + g_uiDy, r.Width, r.Height));  // новогоднее оформление: с этого места при нажатии осыпается снег
    if (u.mode == UI_PAINT && g_srchFlashId && id == g_srchFlashId && srchFlashLive()) {  // переход из поиска: поймали ряд этой настройки (по центру контрола, фикс. высота)
        REAL cy = r.Y + r.Height / 2 + g_uiDy, rh = SF(36);
        g_srchFlashRC = RectF(SF(CX) + SF(4), cy - rh / 2, SF(CWID) - SF(8), rh);
        g_srchFlashHit = true;
        g_srchScrollVC = (g_uiClipB > 0) ? (g_uiClipT + g_uiClipB) / 2 : -1;  // центр видимой области (листаемая вкладка); нелистаемая - без прокрутки
    }
    return g_hover == id;
}

static void drawTextWrap(Graphics& g, const wchar_t* s, Font* f, const Color& c, const RectF& r) {
    s = T(s);
    StringFormat sf;
    sf.SetLineAlignment(StringAlignmentNear);
    SolidBrush b(c);
    g.DrawString(s, -1, f, r, &sf, &b);
}

static const wchar_t* g_helpTip = nullptr;  // подсказка "?" под курсором - рисуется поверх всего в конце кадра
static RectF g_helpTipR;
static RECT g_helpTipBox = {};  // где нарисована подсказка (пусто - нет)
// подсказка рисуется на самом окне, а поля ввода - отдельные окна поверх него: вырезаем из них место подсказки
static BOOL CALLBACK tipClipChild(HWND c, LPARAM lp) {
    if (GetParent(c) != (HWND)lp || !IsWindowVisible(c)) return TRUE;
    RECT cr; GetWindowRect(c, &cr); MapWindowPoints(nullptr, (HWND)lp, (POINT*)&cr, 2);
    RECT o;
    bool had = GetPropW(c, L"tipClip") != nullptr;
    if (!IsRectEmpty(&g_helpTipBox) && IntersectRect(&o, &cr, &g_helpTipBox)) {
        HRGN full = CreateRectRgn(0, 0, cr.right - cr.left, cr.bottom - cr.top);
        HRGN cut = CreateRectRgn(o.left - cr.left, o.top - cr.top, o.right - cr.left, o.bottom - cr.top);
        CombineRgn(full, full, cut, RGN_DIFF);
        DeleteObject(cut);
        SetWindowRgn(c, full, TRUE);
        SetPropW(c, L"tipClip", (HANDLE)1);
    } else if (had) {
        SetWindowRgn(c, nullptr, TRUE);
        RemovePropW(c, L"tipClip");
    }
    return TRUE;
}
static void tipClipChildren(HWND parent) { if (parent) EnumChildWindows(parent, tipClipChild, (LPARAM)parent); }
static void drawHelpTip(Graphics& g, const Pal& P, REAL cw, REAL ch) {
    SetRectEmpty(&g_helpTipBox);
    if (!g_helpTip) return;
    Font* f = sSmall;
    REAL w = SF(300);
    RectF lay(0, 0, w - SF(24), SF(400));
    RectF box;
    StringFormat sf;
    g.MeasureString(g_helpTip, -1, f, lay, &sf, &box);
    REAL h = box.Height + SF(20);
    REAL x = g_helpTipR.X + g_helpTipR.Width / 2 - w / 2, y = g_helpTipR.GetBottom() + SF(8);
    x = max(SF(8), min(cw - w - SF(8), x));
    if (y + h > ch - SF(8)) y = g_helpTipR.Y - h - SF(8);
    RectF r(x, y, w, h);
    SetRect(&g_helpTipBox, (int)r.X - 1, (int)r.Y - 1, (int)(r.GetRight() + 1), (int)(r.GetBottom() + SF(4)));
    fillRound(g, Color(90, 0, 0, 0), RectF(r.X, r.Y + SF(3), r.Width, r.Height), SF(10));
    fillRound(g, P.card, r, SF(10));
    glassCard(g, P, r, SF(10), 250);
    SolidBrush tb(P.text);
    g.DrawString(g_helpTip, -1, f, RectF(r.X + SF(12), r.Y + SF(10), w - SF(24), h - SF(20)), &sf, &tb);
}
static void uiHelp(UI& u, int id, REAL x, REAL cy, const wchar_t* text) {
    const Pal& P = spal();
    REAL d = SF(15);
    RectF r(x, cy - d / 2, d, d);
    bool hot = uiRegion(u, id, r);
    if (u.mode == UI_TIPS && g_tipCount < 40 && g_tut < 0) g_tips[g_tipCount++] = {id, r, T(text)};
    if (u.mode != UI_PAINT) return;
    // "?" в стиле программы: стеклянный кружок; при наведении - акцентный, рядом своя подсказка
    REAL a = hovAmt(id);
    Color fillc = mixC(P.dark ? Color(28, 255, 255, 255) : Color(20, 0, 0, 0), withA(P.accent, 60), a);
    SolidBrush hb(fillc);
    u.g->FillEllipse(&hb, r);
    Pen pen(mixC(P.dark ? Color(70, 255, 255, 255) : Color(60, 0, 0, 0), P.accent, a), 1.0f);
    u.g->DrawEllipse(&pen, r.X + 0.5f, r.Y + 0.5f, d - 1.0f, d - 1.0f);
    drawTextIn(*u.g, L"?", sCap, mixC(P.muted, P.text, a), RectF(r.X, r.Y + SF(0.5f), d, d), 1);
    if (hot) { g_helpTip = T(text); g_helpTipR = RectF(r.X, r.Y + g_uiDy, r.Width, r.Height); }
}

static void uiCard(UI& u, const RectF& r, const wchar_t* title, int helpId, const wchar_t* help) {
    const Pal& P = spal();
    if (u.mode == UI_PAINT) {
        if (P.dark) glassPane(*u.g, r, SF(14)); else glassCard(*u.g, P, r, SF(14));
        if (g_wxCardN++ == 0) wxDrift(*u.g, RectF(r.X + SF(6), r.Y, r.Width - SF(12), SF(10)), 17);  // новогодняя тема: снег на первой карточке
        if (title) drawTextIn(*u.g, title, sCap, P.muted, RectF(r.X + SF(16), r.Y + SF(14), r.Width - SF(32), SF(16)));
    }
    if (helpId && title) uiHelp(u, helpId, r.X + SF(16) + textW(*u.g, title, sCap) + SF(7), r.Y + SF(22), help);
}

static void uiLabel(UI& u, const wchar_t* s, const RectF& r, bool muted = false, Font* f = nullptr) {
    if (u.mode != UI_PAINT) return;
    const Pal& P = spal();
    drawTextIn(*u.g, s, f ? f : sBody, muted ? P.muted : P.text, r);
}

static void uiToggle(UI& u, int id, const RectF& r, bool on) {
    const Pal& P = spal();
    uiRegion(u, id, r);
    if (u.mode != UI_PAINT) return;
    if (g_onT[id] < 0) g_onA[id] = on ? 1.0f : 0.0f;  // первый показ - без анимации
    g_onT[id] = on ? 1 : 0;
    REAL a = g_onA[id];
    // стиль «Плитки»: выключен - графит, включён - синий (без красного)
    Color onC(255, 59, 130, 246), offC(255, 42, 44, 51);
    Color off = mixC(offC, Color(255, 56, 59, 67), hovAmt(id));
    fillRound(*u.g, mixC(off, onC, a), r, r.Height / 2);
    REAL kd = r.Height - SF(6);
    REAL kx = r.X + SF(3) + (r.Width - SF(6) - kd) * a;
    fillCircle(*u.g, mixC(Color(255, 128, 133, 143), Color(255, 255, 255, 255), a), kx + kd / 2, r.Y + r.Height / 2, kd / 2);
}

static void uiSegmented(UI& u, int idBase, const RectF& r, const wchar_t* const* labels, int n, int sel,
                        Font* f = nullptr) {
    const Pal& P = spal();
    REAL iw = (r.Width - SF(6)) / n;
    if (u.mode == UI_PAINT) {
        fillRound(*u.g, P.bg, r, SF(8));
        strokeRound(*u.g, P.border, 1.0f, r, SF(8));
    }
    for (int i = 0; i < n; ++i) {
        RectF ir(r.X + SF(3) + i * iw, r.Y + SF(3), iw, r.Height - SF(6));
        bool hot = uiRegion(u, idBase + i, ir);
        if (u.mode != UI_PAINT) continue;
        if (i == sel) premiumBtn(*u.g, P, pressed(idBase + i, ir), SF(6), 1, hovAmt(idBase + i));
        else hoverFill(*u.g, idBase + i, pressed(idBase + i, ir), SF(6), P.hover);
        drawTextIn(*u.g, labels[i], f ? f : sSemi, i == sel ? CARBON_TEXT : (hot ? P.text : P.muted), ir, 1);
    }
}

// Поле выбора языка: флаг + название + шеврон; клик открывает выпадающий список (langMenu)
static void uiLangField(UI& u, int id, const RectF& r, int sel) {
    const Pal& P = spal();
    bool hot = uiRegion(u, id, r);
    if (u.mode != UI_PAINT) return;
    hoverFill(*u.g, id, pressed(id, r), SF(8), P.hover);
    strokeRound(*u.g, P.border, 1.0f, r, SF(8));
    RectF fr(r.X + SF(12), r.Y + (r.Height - SF(16)) / 2, SF(24), SF(16));
    langFlag(*u.g, sel, fr);
    const wchar_t* nm = (sel >= 0 && sel < LANG_COUNT) ? LANGS[sel].name : L"";
    drawTextIn(*u.g, nm, sSemi, P.text, RectF(fr.GetRight() + SF(10), r.Y, r.Width - SF(74), r.Height), 0);
    drawTextIn(*u.g, L"\u25BE", sBody, hot ? P.text : P.muted, RectF(r.GetRight() - SF(26), r.Y, SF(20), r.Height), 1);
}

// Кнопка своего цвета (нижняя панель настроек); при наведении чуть светлее
static void uiColorButton(UI& u, int id, const RectF& r, const wchar_t* label, Color bg, Color fg) {
    bool hot = uiRegion(u, id, r);
    if (u.mode != UI_PAINT) return;

    auto lift = [&](BYTE c) { return (BYTE)(c + (255 - c) * 12 / 100); };
    (void)hot;
    (void)lift;
    RectF pr = pressed(id, r);
    premiumBtn(*u.g, spal(), pr, SF(8), 1, hovAmt(id), bg);
    (void)fg;
    drawTextIn(*u.g, label, sSemi, CARBON_TEXT, pr, 1);
}

// kind: 0 обычная, 1 главная, 2 "призрачная", 3 переключатель (on - подсвечена)
static void uiButton(UI& u, int id, const RectF& rIn, const wchar_t* label, int kind, wchar_t icon = 0,
                     bool on = false, Font* f = nullptr) {
    const Pal& P = spal();
    bool hot = uiRegion(u, id, rIn);
    if (u.mode != UI_PAINT) return;
    RectF r = pressed(id, rIn);
    REAL h = hovAmt(id);
    Font* tf = f ? f : sSemi;
    Color tc = P.text;
    if (kind == 1) {
        premiumBtn(*u.g, P, r, SF(10), 1, h);  // главная - акцентная
        tc = CARBON_TEXT;
    } else if (kind == 0 || kind == 3) {
        if (kind == 3 && on) {
            premiumBtn(*u.g, P, r, SF(10), 4, h);  // включенная - акцентный тон
            tc = CARBON_TEXT;
        } else {
            premiumBtn(*u.g, P, r, SF(10), 0, h);  // обычная
            tc = CARBON_TEXT;
        }
    } else {
        hoverFill(*u.g, id, r, SF(8), P.hover);
        tc = hot ? P.text : P.muted;
    }
    if (icon && label && label[0]) {
        REAL tw = textW(*u.g, label, tf);
        REAL iw = SF(16), gap = SF(6);
        REAL x0 = r.X + (r.Width - (iw + gap + tw)) / 2;
        drawIcon(*u.g, icon, L"↺", sIcon, tf, tc, RectF(x0, r.Y, iw, r.Height));
        drawTextIn(*u.g, label, tf, tc, RectF(x0 + iw + gap, r.Y, tw + SF(4), r.Height));
    } else if (icon) {
        drawIcon(*u.g, icon, label ? label : L"", sIcon, tf, tc, r);
    } else {
        drawTextIn(*u.g, label, tf, tc, r, 1);
    }
}

static void uiSlider(UI& u, int id, const RectF& r, int val, int lo, int hi, RectF* store) {
    const Pal& P = spal();
    if (store) *store = r;
    bool hot = uiRegion(u, id, r) || g_drag == id;
    if (u.mode != UI_PAINT) return;
    REAL cy = r.Y + r.Height / 2;
    RectF tr(r.X + SF(8), cy - SF(2), r.Width - SF(16), SF(4));
    fillRound(*u.g, P.track, tr, SF(2));
    REAL t = (REAL)(val - lo) / (hi - lo);
    if (t < 0) t = 0;
    if (t > 1) t = 1;
    REAL kx = tr.X + tr.Width * t;
    fillRound(*u.g, Color(255, 59, 130, 246), RectF(tr.X, tr.Y, kx - tr.X, tr.Height), SF(2));  // «Плитки»: синяя полоса
    REAL kr = hot ? SF(8.5f) : SF(7.5f);
    fillCircle(*u.g, Color(255, 255, 255, 255), kx, cy, kr);
    Pen pen(Color(255, 59, 130, 246), SF(2));
    u.g->DrawEllipse(&pen, kx - kr, cy - kr, kr * 2, kr * 2);
}

static int sliderValue(const RectF& r, int x, int lo, int hi) {
    REAL tx = r.X + SF(8), tw = r.Width - SF(16);
    REAL t = ((REAL)x - tx) / tw;
    if (t < 0) t = 0;
    if (t > 1) t = 1;
    return lo + (int)lround(t * (hi - lo));
}

static void drawChecker(Graphics& g, const RectF& r, REAL cell) {
    SolidBrush a(Color(255, 200, 200, 200)), b(Color(255, 255, 255, 255));
    g.FillRectangle(&b, r);
    for (REAL y = r.Y; y < r.GetBottom(); y += cell)
        for (REAL x = r.X; x < r.GetRight(); x += cell)
            if (((int)((x - r.X) / cell) + (int)((y - r.Y) / cell)) % 2)
                g.FillRectangle(&a, x, y, min(cell, r.GetRight() - x), min(cell, r.GetBottom() - y));
}

static void drawSwatch(Graphics& g, const RectF& r, const Color& c, REAL rad, bool outline) {
    const Pal& P = spal();
    GraphicsPath p;
    roundPath(p, r.X, r.Y, r.Width, r.Height, rad);
    GraphicsState st = g.Save();
    Region rg(&p);
    g.SetClip(&rg, CombineModeIntersect);
    if (c.GetA() < 255) drawChecker(g, r, SF(5));
    SolidBrush b(c);
    g.FillRectangle(&b, r);
    g.Restore(st);
    if (outline) {
        Pen pen(P.chipEdge, 1.0f);
        g.DrawPath(&pen, &p);
    }
}

// клавиши-"чипы" одного действия; во время захвата - пунктирная рамка
static void uiChip(UI& u, int i, const RectF& area) {
    const Pal& P = spal();
    int id = W_CHIP0 + i;
    Graphics& g = *u.g;
    RectF hitR = area;  // наведение и нажатие - только по самой капсуле бинда
    if (g_cap != i) {
        UINT vk0 = g_pend.vk[i];
        if (vk0) {
            wchar_t pp[5][32]; int nn = hotkeyParts(g_pend.mods[i], vk0, pp);
            std::wstring t0; for (int k = 0; k < nn; ++k) { if (k) t0 += L"  +  "; t0 += pp[k]; }
            REAL kh0 = SF(26), tw0 = textW(g, t0.c_str(), sKey) + SF(26);
            hitR = RectF(area.GetRight() - SF(2) - tw0, area.Y + (area.Height - kh0) / 2, tw0, kh0);
        } else {
            REAL tw0 = textW(g, L"не назначено", sBody) + SF(16);
            hitR = RectF(area.GetRight() - SF(8) - tw0, area.Y, tw0 + SF(8), area.Height);
        }
    }
    bool hot = uiRegion(u, id, hitR);
    if (u.mode != UI_PAINT) return;
    if (g_cap == i) {
        fillRound(g, withA(P.accent, P.dark ? 28 : 22), area, SF(7));
        strokeRound(g, P.accent, SF(1.3f), area, SF(7), true);
        wchar_t live[64] = L"";
        if (GetKeyState(VK_CONTROL) < 0) wcscat(live, L"Ctrl + ");
        if (GetKeyState(VK_MENU) < 0) wcscat(live, L"Alt + ");
        if (GetKeyState(VK_SHIFT) < 0) wcscat(live, L"Shift + ");
        if (live[0]) wcscat(live, L"...");
        else wcscpy(live, L"Нажмите сочетание...");
        drawTextIn(g, live, sSemi, P.accent, area, 1);
        return;
    }
    (void)hot;
    REAL hv = hovAmt(id);  // наведение подсвечивает только саму капсулу, без подложки на всю ширину
    UINT vk = g_pend.vk[i], mods = g_pend.mods[i];
    if (!vk) {
        drawTextIn(g, L"не назначено", sBody, P.muted, RectF(area.X, area.Y, area.Width - SF(8), area.Height), 2);
        return;
    }
    bool conflict = g_hkFailed[i] && vk == g_act[i].vk && mods == g_act[i].mods;
    wchar_t parts[5][32];
    int n = hotkeyParts(mods, vk, parts);
    std::wstring txt;
    for (int k = 0; k < n; ++k) { if (k) txt += L"  +  "; txt += parts[k]; }
    REAL kh = SF(26), total = textW(g, txt.c_str(), sKey) + SF(26);  // одна капсула: «Ctrl + Alt + L»
    RectF kr(area.GetRight() - SF(2) - total, area.Y + (area.Height - kh) / 2, total, kh);
    fillRound(g, conflict ? withA(P.bad, 40) : (P.dark ? Color((BYTE)(22 + 18 * hv), 255, 255, 255) : P.chip), kr, kh / 2);
    strokeRound(g, conflict ? withA(P.bad, 170) : (P.dark ? Color((BYTE)(46 + 50 * hv), 255, 255, 255) : P.chipEdge), 1.0f, kr, kh / 2);
    drawTextIn(g, txt.c_str(), sKey, conflict ? P.bad : P.text, RectF(kr.X, kr.Y, kr.Width, kr.Height - SF(1)), 1);
    if (conflict) {
        REAL cw = textW(g, L"занято", sSmall);
        drawTextIn(g, L"занято", sSmall, P.bad, RectF(area.GetRight() - SF(10) - total - cw - SF(6), area.Y, cw + SF(2), area.Height));
    }
}

// рамка-"поле" под нативный EDIT/COMBOBOX
static void uiFieldBox(UI& u, const RectF& r, HWND ctl) {
    if (u.mode != UI_PAINT) return;
    const Pal& P = spal();
    fillRound(*u.g, P.chip, r, SF(7));
    strokeRound(*u.g, ctl && GetFocus() == ctl ? P.accent : P.chipEdge, 1.0f, r, SF(7));
    if (ctl && !IsWindowVisible(ctl) && g_uiClipB > 0) {  // поле спрятано (вкладку пролистали к краю) - текст рисуем сами, чтобы рамка не была пустой
        wchar_t t[128] = L"";
        GetWindowTextW(ctl, t, 128);
        if (t[0]) drawTextFit(*u.g, t, sBody, P.text, RectF(r.X + SF(10), r.Y, r.Width - SF(20), r.Height), 0);
    }
}

// прямоугольники нативных контролов на вкладке "Внешний вид"
static REAL edX0() { return SF(CX + 232); }
static RectF rcTextBox() { return RectF(edX0() + SF(84), SF(140), SF(308), SF(30)); }
static RectF rcFontBox() { return RectF(edX0() + SF(84), SF(178), SF(232), SF(30)); }
static RectF rcHexBox() { return RectF(edX0() + SF(56), SF(284), SF(194), SF(30)); }

// вкладки

// число у ползунка: нажатие открывает поле ввода (settings.inc: numStart); подчёркнуто при наведении
static RectF g_numRect[11];  // 0 звук таймера, 1 размер, 2 видимость, 3 размер элемента, 4-8 звуки уведомлений, 9 число друзей, 10 секунды отсчёта
static void uiNumBox(UI& u, int slot, const RectF& r, const wchar_t* text, const Color& c) {
    const Pal& P = spal();
    g_numRect[slot] = RectF(r.X, r.Y + g_uiDy, r.Width, r.Height);  // поле ввода - в координатах окна
    bool hot = uiRegion(u, W_NUM0 + slot, r);
    if (u.mode != UI_PAINT || g_numSlot == slot) return;  // правится - поверх лежит поле ввода
    Graphics& g = *u.g;
    drawTextIn(g, text, sSemi, hot ? P.accent : c, r, 2);
    if (hot) {
        REAL tw = textW(g, text, sSemi);
        Pen pn(withA(P.accent, 160), 1.0f);
        g.DrawLine(&pn, r.GetRight() - tw, r.Y + r.Height / 2 + SF(9), r.GetRight(), r.Y + r.Height / 2 + SF(9));
    }
}
// Вкладка «Управление»: поиск сверху, группы раскрываются по одной (как аккордеон).
// Пока в поиске есть текст - все подходящие действия одной карточкой.
static bool g_kOpenB[5] = {true, false, false, false, false};  // раскрытые группы «Управления»: можно держать открытыми несколько (без автозакрытия)
// раскрытие (вариант 08): высота за 0,38 с с торможением, строки выезжают справа по очереди с проявлением
static ULONGLONG g_kT[5] = {};  // начало анимации группы
static const float K_DUR = 380.0f;
static ULONGLONG g_kNowFix = 0;  // только для снимков: остановленное время
static float kRaw(int b) { return g_kT[b] ? min(1.0f, (float)((g_kNowFix ? g_kNowFix : GetTickCount64()) - g_kT[b]) / K_DUR) : 1.0f; }
static float kEase(float t) { return 1 - powf(1 - t, 3); }
static float kOpenP(int b) { float r = kRaw(b); return g_kOpenB[b] ? kEase(r) : 1 - kEase(r); }  // 0 - свёрнута, 1 - раскрыта
static void kToggle(int b) {  // раскрывает/сворачивает группу, не трогая остальные (можно открыть все сразу)
    ULONGLONG now = GetTickCount64();
    g_kT[b] = now;
    g_kOpenB[b] = !g_kOpenB[b];
    g_kAnimAt = now;
    animKick();
}
static const wchar_t* KBLK[] = {L"Оверлей", L"Размер и прозрачность", L"Таймер и обратный отсчёт", L"Друзья и группа", L"Программа"};
static const wchar_t KBLK_IC[] = {0xE7C2, 0xE8A3, 0xE916, 0xE716, 0xE713};
static const int KGRP[5][5] = {{A_LOCK, A_HIDE, A_HIDETIMER, A_MERGE, -1}, {A_BIGGER, A_SMALLER, A_FAINTER, A_STRONGER, -1},
                               {A_CDVIEW, A_CDSTART, A_SOUND, A_RESYNC, -1}, {A_FRIENDS, A_RAID, A_FRWIN, A_DND, -1}, {A_SETTINGS, A_QUIT, -1}};
static int kGrpCount(int b) { int n = 0; while (b >= 0 && b < 5 && KGRP[b][n] >= 0) ++n; return n; }
static wchar_t actIcon(int a) {
    switch (a) {
    case A_LOCK: return 0xE7C2; case A_HIDE: return 0xED1A; case A_HIDETIMER: return 0xE916;
    case A_BIGGER: return 0xE8A3; case A_SMALLER: return 0xE71F; case A_FAINTER: case A_STRONGER: return 0xE706;
    case A_CDVIEW: return 0xE8AB; case A_CDSTART: return 0xE768; case A_SOUND: return 0xE767; case A_RESYNC: return 0xE895;
    case A_FRIENDS: return 0xE716; case A_FRWIN: return 0xE77B; case A_RAID: return 0xE7C1; case A_DND: return 0xE708; case A_SETTINGS: return 0xE713; case A_QUIT: return 0xE7E8;
    case A_MERGE: return 0xE8B9;
    }
    return 0xE765;
}
static std::wstring lowerW(const std::wstring& s) { std::wstring r = s; CharLowerBuffW(&r[0], (DWORD)r.size()); return r; }
static void keyRow(UI& u, int i, REAL x, REAL y, REAL w) {
    const Pal& P = spal();
    Graphics& g = *u.g;
    RectF row(x, y, w, SF(34));
    if (u.mode == UI_PAINT) drawIcon(g, actIcon(i), L"•", sIcon, sSemi, withA(P.muted, 230), RectF(x + SF(12), y, SF(20), row.Height));
    RectF lab(x + SF(42), y + SF(1), SF(330), SF(32));
    uiLabel(u, g_act[i].label, lab);
    uiHelp(u, W_HELP0 + i, lab.X + textW(g, g_act[i].label, sBody) + SF(8), y + SF(17), HELP_ACT[i]);
    uiChip(u, i, RectF(x + w - SF(10) - SF(230), y + SF(3), SF(230), SF(28)));
}
static void pageKeys(UI& u) {
    const Pal& P = spal();
    Graphics& g = *u.g;
    REAL y = SF(64);  // свой поиск по биндам убран - теперь глобальный поиск сверху; группы сразу под полосой поиска
    const REAL X = SF(CX), W = SF(CWID);
    {   // группы: заголовок, по нажатию раскрывается (одна за раз)
        for (int b = 0; b < 5; ++b) {
            int n = 0; while (KGRP[b][n] >= 0) ++n;
            float op = kOpenP(b), raw = kRaw(b);
            bool open = g_kOpenB[b], shown = op > 0.001f;
            REAL full = n * SF(36) + SF(8);
            REAL h = SF(46) + full * op;
            RectF c(X, y, W, h), hr(X, y, W, SF(46));
            bool hot = uiRegion(u, W_KGRP0 + b, hr);
            if (u.mode == UI_PAINT) {
                if (P.dark) glassPane(g, c, SF(12), (BYTE)(shown ? GLASS_FILL + 3 : max(0, GLASS_FILL - 2)), hot && !open);
                else glassCard(g, P, c, SF(12));
                drawIcon(g, KBLK_IC[b], L"•", sIconL, sSemi, P.accent, RectF(X + SF(16), y, SF(22), SF(46)));
                drawTextIn(g, KBLK[b], sSemi, P.text, RectF(X + SF(48), y, W - SF(160), SF(46)));
                wchar_t cnt[16]; swprintf(cnt, 16, L"%d", n);
                drawTextIn(g, cnt, sSmall, P.muted, RectF(X + W - SF(84), y, SF(40), SF(46)), 2);
                {   // стрелка поворачивается вместе с раскрытием
                    GraphicsState st = g.Save();
                    g.TranslateTransform(X + W - SF(28), y + SF(23));
                    g.RotateTransform(180.0f * op);
                    Pen cp(hot ? P.text : P.muted, SF(1.6f)); cp.SetStartCap(LineCapRound); cp.SetEndCap(LineCapRound);
                    g.DrawLine(&cp, -SF(4.5f), -SF(2), 0.0f, SF(2.5f)); g.DrawLine(&cp, 0.0f, SF(2.5f), SF(4.5f), -SF(2));
                    g.Restore(st);
                }
            }
            if (shown) {
                GraphicsState st = u.mode == UI_PAINT ? g.Save() : 0;
                if (u.mode == UI_PAINT) g.SetClip(RectF(X, y + SF(44), W, h - SF(44)));
                bool anim = raw < 1.0f;
                for (int k = 0; k < n; ++k) {
                    // строка k: своя задержка 10%, выезд справа на 26 px и проявление (при сворачивании - обратно)
                    float q = min(1.0f, max(0.0f, (op - k * 0.1f) / 0.55f));
                    float e = kEase(q);
                    REAL dx = SF(26) * (1 - e);
                    if (u.mode == UI_PAINT && anim) {
                        Bitmap lay((INT)W, (INT)SF(36), PixelFormat32bppPARGB);  // строка в отдельный слой - чтобы проявлять целиком
                        Graphics lg(&lay);
                        lg.SetSmoothingMode(SmoothingModeAntiAlias); lg.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
                        lg.TranslateTransform(-(X + SF(8)), -(y + SF(44) + k * SF(36)));
                        UI lu = u; lu.g = &lg;
                        keyRow(lu, KGRP[b][k], X + SF(8), y + SF(44) + k * SF(36), W - SF(16));
                        ColorMatrix cm = {{{1,0,0,0,0},{0,1,0,0,0},{0,0,1,0,0},{0,0,0,q,0},{0,0,0,0,1}}};
                        ImageAttributes ia; ia.SetColorMatrix(&cm);
                        g.DrawImage(&lay, RectF(X + SF(8) + dx, y + SF(44) + k * SF(36), W, SF(36)), 0, 0, W, SF(36), UnitPixel, &ia);
                    } else if (open && !anim) keyRow(u, KGRP[b][k], X + SF(8), y + SF(44) + k * SF(36), W - SF(16));
                }
                if (u.mode == UI_PAINT) g.Restore(st);
            }
            y += h + SF(8);
        }
    }
    if (u.mode == UI_PAINT) {
        RectF hr(X + SF(4), SF(64 + 590 - 22), W - SF(8), SF(20));
        if (g_capErr[0]) drawTextIn(g, g_capErr, sSmall, P.bad, hr);
        else drawTextIn(g, L"Клик по сочетанию - изменить | Esc - отмена | Backspace - очистить", sSmall, P.muted, hr);
    }
}

// поле с числом (клик по числу - ввод с клавиатуры, slot - ячейка numRange) и стрелками вверх/вниз (+1/-1)
static void uiStepper(UI& u, int slot, int idDn, int idUp, const RectF& nb, int val) {
    const Pal& P = spal(); Graphics& g = *u.g;
    RectF up(nb.GetRight() - SF(22), nb.Y, SF(22), nb.Height / 2), dn(nb.GetRight() - SF(22), nb.Y + nb.Height / 2, SF(22), nb.Height / 2);
    RectF numArea(nb.X, nb.Y, nb.Width - SF(22), nb.Height);  // левая часть - число, клик по ней = ввод
    g_numRect[slot] = RectF(numArea.X, numArea.Y + g_uiDy, numArea.Width, numArea.Height);  // поле ввода - в координатах окна
    bool hUp = uiRegion(u, idUp, up), hDn = uiRegion(u, idDn, dn), hNum = uiRegion(u, W_NUM0 + slot, numArea);
    if (u.mode != UI_PAINT) return;
    fillRound(g, P.bg, nb, SF(8)); strokeRound(g, P.border, 1.0f, nb, SF(8));
    Pen div(P.border, 1.0f);
    g.DrawLine(&div, nb.GetRight() - SF(22), nb.Y + SF(3), nb.GetRight() - SF(22), nb.GetBottom() - SF(3));
    if (g_numSlot != slot) {  // правится - поверх лежит поле ввода
        wchar_t v[8]; swprintf(v, 8, L"%d", val);
        drawTextIn(g, v, sBody, hNum ? P.accent : P.text, RectF(nb.X + SF(2), nb.Y, nb.Width - SF(24), nb.Height), 1);
    }
    for (int d = 0; d < 2; ++d) {
        const RectF& ar = d == 0 ? up : dn; bool hot = d == 0 ? hUp : hDn;
        if (hot) fillRound(g, withA(P.text, 24), RectF(ar.X + SF(1), ar.Y + SF(1), ar.Width - SF(2), ar.Height - SF(1)), SF(4));
        Pen ap(hot ? P.text : P.muted, SF(1.3f)); ap.SetStartCap(LineCapRound); ap.SetEndCap(LineCapRound); ap.SetLineJoin(LineJoinRound);
        REAL cx = ar.X + ar.Width / 2, cy = ar.Y + ar.Height / 2, a = SF(3.2f), dy = d == 0 ? SF(1.6f) : -SF(1.6f);
        g.DrawLine(&ap, cx - a, cy + dy, cx, cy - dy);
        g.DrawLine(&ap, cx, cy - dy, cx + a, cy + dy);
    }
}

// ---- Вкладка «Оверлей»: блоки раскрываются (можно держать открытыми несколько сразу) ----
static bool g_tOpen[4] = {true, true, true, true};  // по умолчанию все открыты; автозакрытия нет
static ULONGLONG g_tT[4] = {};
static float tRaw(int b) { return g_tT[b] ? min(1.0f, (float)((g_kNowFix ? g_kNowFix : GetTickCount64()) - g_tT[b]) / K_DUR) : 1.0f; }
static float tOpenP(int b) { float r = tRaw(b); return g_tOpen[b] ? kEase(r) : 1 - kEase(r); }
static void tToggle(int b) { g_tT[b] = GetTickCount64(); g_tOpen[b] = !g_tOpen[b]; g_kAnimAt = GetTickCount64(); animKick(); }
static const REAL T_HEAD = 44;  // высота заголовка блока (DIP, до SF)
static REAL tBodyFull(int b) { const REAL fh[4] = {326, 286, 252, 248}; return SF(fh[b] - T_HEAD); }
// Перетаскивание строк блока «Совмещённое закрепление» (порядок секций)
static int g_mergeDrag = -1;        // индекс перетаскиваемой строки (слот 0..2), -1 нет
static RectF g_mergeRowRC[3];       // зоны захвата строк в координатах окна
static REAL g_mergeRowH = 0, g_mergeRowsTop = 0;  // высота строки и верх первой строки (окно)
static int g_mergeDragDY = 0;       // смещение курсора внутри строки при захвате

// Все раскрывающиеся списки свёрнуты при открытии настроек (решение 21.12): состояние глобальное
// и живёт между открытиями, поэтому его явно сбрасываем в openSettings. Сброс таймеров (g_kT/g_tT=0)
// даёт мгновенно свёрнутый вид без анимации (kRaw=1 -> 1-kEase(1)=0).
static void settingsCollapseAll() {
    for (int i = 0; i < 5; ++i) { g_kOpenB[i] = false; g_kT[i] = 0; }
    for (int i = 0; i < 4; ++i) { g_tOpen[i] = false; g_tT[i] = 0; }
    g_mergeDrag = -1; g_mergeRowH = 0;
}

// Содержимое одного блока. card - прямоугольник блока во всю раскрытую высоту; контент считается от card.Y.
static void drawTimerBody(UI& u, int b, const RectF& card) {
    const Pal& P = spal();
    Graphics& g = *u.g;
    if (b == 0) {  // ТАЙМЕР/ОБРАТНЫЙ ОТСЧЁТ И ЗВУК
        RectF lab(card.X + SF(20), card.Y + SF(42), SF(260), SF(24));
        uiLabel(u, L"Секунда старта", lab);
        uiHelp(u, W_HELPTARGET, lab.X + textW(g, L"Секунда старта", sBody) + SF(8), lab.Y + SF(12), HELP_TARGET);
        static const wchar_t* segs[4] = {L":00", L":15", L":30", L":45"};
        int sel = g_pend.target % 15 == 0 ? g_pend.target / 15 : -1;
        uiSegmented(u, W_SEG0, RectF(card.X + SF(20), card.Y + SF(72), SF(240), SF(34)), segs, 4, sel);
        RectF sm(card.X + SF(276), card.Y + SF(72), SF(34), SF(34));
        RectF sv(sm.GetRight(), sm.Y, SF(50), SF(34));
        RectF sp(sv.GetRight(), sm.Y, SF(34), SF(34));
        bool hm = uiRegion(u, W_STEPM, sm), hp = uiRegion(u, W_STEPP, sp);
        if (u.mode == UI_PAINT) {
            RectF box(sm.X, sm.Y, sp.GetRight() - sm.X, sm.Height);
            fillRound(g, P.bg, box, SF(8));
            strokeRound(g, P.border, 1.0f, box, SF(8));
            hoverFill(g, W_STEPM, pressed(W_STEPM, RectF(sm.X + SF(3), sm.Y + SF(3), sm.Width - SF(4), sm.Height - SF(6))), SF(6), P.hover);
            hoverFill(g, W_STEPP, pressed(W_STEPP, RectF(sp.X + SF(1), sp.Y + SF(3), sp.Width - SF(4), sp.Height - SF(6))), SF(6), P.hover);
            drawIcon(g, 0xE738, L"-", sIcon, sSemi, hm ? P.text : P.muted, sm);
            drawIcon(g, 0xE710, L"+", sIcon, sSemi, hp ? P.text : P.muted, sp);
            wchar_t v[8];
            swprintf(v, 8, L":%02d", g_pend.target);
            drawTextIn(g, v, sSemi, sel < 0 ? P.accent : P.text, sv, 1);
        }
        {   // тумблер «старт на таймере»
            REAL cy = card.Y + SF(72) + SF(17);
            REAL tgX = card.GetRight() - SF(20) - SF(44);
            const wchar_t* tsLab = L"Старт на таймере";
            REAL lx = sp.GetRight() + SF(16);
            uiLabel(u, tsLab, RectF(lx, cy - SF(13), tgX - SF(24) - lx, SF(26)));
            uiHelp(u, W_HELPTIMERSTART, lx + textW(g, tsLab, sBody) + SF(8), cy - SF(1),
                   L"Метка секунды старта, предстартовая подсветка цифр и вспышка «GO» на оверлее таймера. "
                   L"Выключи, если не играешь и оверлей просто висит в фоне, чтобы анимация не отвлекала. На обратный отсчёт не влияет.");
            uiToggle(u, W_TIMERSTART, RectF(tgX, cy - SF(11), SF(44), SF(22)), g_pend.timerStart != 0);
        }
        RectF sl(card.X + SF(20), card.Y + SF(122), SF(300), SF(30));
        uiLabel(u, L"Звуковой отсчет 3-2-1", sl);
        uiHelp(u, W_HELPSOUND, sl.X + textW(g, L"Звуковой отсчет 3-2-1", sBody) + SF(8), sl.Y + SF(15), HELP_SOUND);
        uiToggle(u, W_SOUND, RectF(card.GetRight() - SF(20) - SF(44), sl.Y + SF(4), SF(44), SF(22)), g_pend.sound != 0);
        {
            RectF ls(card.X + SF(20), card.Y + SF(162), SF(140), SF(34));
            uiLabel(u, L"Звук", ls);
            uiHelp(u, W_HELPSNDSTYLE, ls.X + textW(g, L"Звук", sBody) + SF(8), ls.Y + SF(17),
                   L"Тембр сигналов отсчета. Короткий сигнал звучит на трех последних секундах, длинный - на секунде старта. "
                   L"Нажмите на плитку, чтобы услышать звук старта, или \"Проверить\" - весь отсчет 3-2-1.");
            REAL gx = card.X + SF(180), gw = card.Width - SF(180) - SF(20), gap = SF(6);
            REAL tw = (gw - 2 * gap) / 3, th = SF(30);
            for (int i = 0; i < snd::STYLE_COUNT; ++i) {
                RectF tr(gx + (i % 3) * (tw + gap), ls.Y + (i / 3) * (th + gap), tw, th);
                uiButton(u, W_SNDSTYLE0 + i, tr, snd::STYLE_NAMES[i], 3, 0, g_pend.soundStyle == i, sSmallSemi);
            }
            RectF lv(card.X + SF(20), card.Y + SF(274), SF(140), SF(34));
            uiLabel(u, L"Громкость", lv);
            uiSlider(u, W_VOLUME, RectF(card.X + SF(180), lv.Y, card.Width - SF(180) - SF(200), SF(34)), g_pend.volume, 0, 100, &g_rcVolume);
            {
                wchar_t v[16];
                swprintf(v, 16, L"%d%%", g_pend.volume);
                uiNumBox(u, 0, RectF(card.GetRight() - SF(20) - SF(170), lv.Y, SF(50), SF(34)), v, P.text);
            }
            uiButton(u, W_TESTSND, RectF(card.GetRight() - SF(20) - SF(110), lv.Y, SF(110), SF(34)), L"Проверить", 0);
        }
    } else if (b == 1) {  // РАЗМЕР И ОТОБРАЖЕНИЕ
        const wchar_t* names[2] = {L"Размер", L"Видимость"};
        for (int k = 0; k < 2; ++k) {
            REAL y = card.Y + SF(44) + k * SF(40);
            uiLabel(u, names[k], RectF(card.X + SF(20), y, SF(150), SF(32)));
            RectF sr(card.X + SF(180), y, card.Width - SF(180) - SF(90), SF(32));
            int val = k == 0 ? g_pend.scale : g_pend.opacity;
            if (k == 0) uiSlider(u, W_SCALE, sr, val, 60, 400, &g_rcScale);
            else uiSlider(u, W_OPAC, sr, val, 30, 100, &g_rcOpac);
            {
                wchar_t v[16];
                swprintf(v, 16, L"%d%%", val);
                uiNumBox(u, 1 + k, RectF(card.GetRight() - SF(20) - SF(60), y, SF(60), SF(32)), v, P.text);
            }
        }
        RectF cl(card.X + SF(20), card.Y + SF(124), SF(300), SF(30));
        uiLabel(u, L"Компактный режим", cl);
        uiHelp(u, W_HELPCOMPACT, cl.X + textW(g, L"Компактный режим", sBody) + SF(8), cl.Y + SF(15),
               L"Маленький оверлей: только секунды, полоса минуты и точка статуса синхронизации. Меньше закрывает игру. "
               L"Настройки в этом режиме открываются через Ctrl+Alt+O или меню значка в трее.");
        uiToggle(u, W_COMPACT, RectF(card.GetRight() - SF(20) - SF(44), cl.Y + SF(4), SF(44), SF(22)), g_pend.compact != 0);
        {
            REAL y = card.Y + SF(164);
            uiLabel(u, L"Секунды обратного отсчёта", RectF(card.X + SF(20), y, SF(320), SF(28)));
            uiHelp(u, W_HELPCDSEC, card.X + SF(20) + textW(g, L"Секунды обратного отсчёта", sBody) + SF(8), y + SF(14),
                   L"С какой секунды идёт обратный отсчёт. Если вы лидер группы, это же значение подставляется всем участникам.");
            uiStepper(u, 10, W_CDSEC_DN, W_CDSEC_UP, RectF(card.GetRight() - SF(20) - SF(74), y, SF(74), SF(28)), cfg.cdSec);
        }
        {
            REAL y = card.Y + SF(204);
            uiLabel(u, L"Отображать значки вне режима перемещения", RectF(card.X + SF(20), y, SF(360), SF(28)));
            uiToggle(u, W_OVBTNS, RectF(card.GetRight() - SF(20) - SF(44), y + SF(3), SF(44), SF(22)), cfg.ovBtns != 0);
        }
        {
            REAL y = card.Y + SF(244);
            uiLabel(u, L"Цвет анимации GO", RectF(card.X + SF(20), y, SF(320), SF(28)));
            RectF sw(card.GetRight() - SF(20) - SF(54), y, SF(54), SF(26));
            bool hot = uiRegion(u, W_GOCOLOR, sw);
            RectF rst(sw.X - SF(8) - SF(26), y, SF(26), SF(26));
            bool rhot = uiRegion(u, W_GOCOLOR_RST, rst);
            bool isDef = (cfg.goColor & 0xFFFFFF) == 0x3a9dcf;
            if (u.mode == UI_PAINT) {
                Color gc((BYTE)((cfg.goColor >> 16) & 255), (BYTE)((cfg.goColor >> 8) & 255), (BYTE)(cfg.goColor & 255));
                fillRound(g, gc, sw, SF(7));
                strokeRound(g, hot ? P.text : withA(P.text, 90), hot ? 1.5f : 1.0f, sw, SF(7));
                if (rhot && !isDef) fillRound(g, withA(P.text, 28), rst, SF(7));
                if (g_ffIcon) { Font fi(g_ffIcon, SF(15), FontStyleRegular, UnitPixel); wchar_t gi[2] = {0xE72C, 0}; drawTextIn(g, gi, &fi, withA(P.text, isDef ? 70 : (rhot ? 255 : 150)), rst, 1); }
            }
        }
    } else if (b == 2) {  // СОВМЕЩЁННОЕ ЗАКРЕПЛЕНИЕ
        REAL y0 = card.Y + SF(44);
        uiLabel(u, L"Объединить оверлеи в одну панель", RectF(card.X + SF(20), y0, SF(380), SF(28)));
        uiToggle(u, W_MERGE, RectF(card.GetRight() - SF(20) - SF(44), y0 + SF(3), SF(44), SF(22)), cfg.mergeDock != 0);
        if (u.mode == UI_PAINT)
            drawTextWrap(g, L"Отмеченные оверлеи сливаются в один блок без зазоров, швы помечены тонкой линией. Потяни строку за точки слева, чтобы поменять порядок.",
                         sSmall, P.muted, RectF(card.X + SF(20), y0 + SF(30), card.Width - SF(40), SF(34)));
        static const wchar_t* onm[3] = {L"Таймер", L"Друзья", L"Кто в рейде"};
        int* onflag[3] = {&cfg.mergeTimer, &cfg.mergeFriends, &cfg.mergeRaid};
        REAL ry = y0 + SF(74), togX = card.GetRight() - SF(20) - SF(44);
        for (int r = 0; r < 3; ++r) {
            int ov = cfg.mergeOrder[r];
            REAL y = ry + r * SF(40);
            RectF row(card.X + SF(14), y - SF(3), togX - SF(12) - (card.X + SF(14)), SF(34));  // зона захвата (без тумблера)
            g_mergeRowRC[r] = row;  // в координаты окна - после цикла блоков (+= g_uiDy)
            bool drag = g_mergeDrag == r;
            if (u.mode == UI_PAINT) {
                if (drag) { fillRound(g, withA(P.accent, 44), row, SF(9)); strokeRound(g, withA(P.accent, 170), 1.3f, row, SF(9)); }
                else if (g_hover == W_MERGEON0 + 100 + r) fillRound(g, withA(P.text, 14), row, SF(9));
                SolidBrush gb(withA(P.text, drag ? 225 : 120));  // ручка: шесть точек
                REAL gx = row.X + SF(8), gy = y + SF(13);
                for (int c = 0; c < 2; ++c) for (int d = 0; d < 3; ++d)
                    g.FillEllipse(&gb, gx + c * SF(5), gy + d * SF(5), SF(3), SF(3));
            }
            uiRegion(u, W_MERGEON0 + 100 + r, row);  // только для подсветки наведения; захват - в setProc по g_mergeRowRC
            uiLabel(u, onm[ov], RectF(row.X + SF(30), y + SF(4), SF(200), SF(26)));
            uiToggle(u, W_MERGEON0 + ov, RectF(togX, y + SF(5), SF(44), SF(22)), *onflag[ov] != 0);
        }
        g_mergeRowH = SF(40); g_mergeRowsTop = ry - SF(3);  // в координаты окна - после цикла блоков
    } else {  // ОТОБРАЖЕНИЕ ОВЕРЛЕЕВ
        REAL togX = card.GetRight() - SF(20) - SF(44);
        REAL rowY = card.Y + SF(46), rowH = SF(40);
        uiLabel(u, L"Отображать список друзей", RectF(card.X + SF(20), rowY, SF(220), SF(28)));
        uiButton(u, W_OVLPICK, RectF(togX - SF(14) - SF(150), rowY, SF(150), SF(28)), L"Настроить список", 0);
        uiToggle(u, W_FROVL, RectF(togX, rowY + SF(3), SF(44), SF(22)), friendsOverlayOn());
        rowY += rowH;
        uiLabel(u, L"Отображать только друзей онлайн", RectF(card.X + SF(20), rowY, SF(320), SF(28)));
        uiToggle(u, W_OVLONLINE, RectF(togX, rowY + SF(3), SF(44), SF(22)), cfg.ovlOnline != 0);
        rowY += rowH;
        uiLabel(u, L"Отображать которых нет на месте", RectF(card.X + SF(20), rowY, SF(320), SF(28)));
        uiToggle(u, W_OVLAWAY, RectF(togX, rowY + SF(3), SF(44), SF(22)), cfg.ovlAway != 0);
        rowY += rowH;
        const wchar_t* rsLab = L"Отображать оверлей «Играет с тобой» (если активно перемещение)";
        uiLabel(u, rsLab, RectF(card.X + SF(20), rowY, togX - card.X - SF(52), SF(28)));
        uiHelp(u, W_HELPRSMOVE, card.X + SF(20) + textW(g, rsLab, sBody) + SF(8), rowY + SF(14),
               L"Пустой оверлей с теми, кто с тобой в рейде, будет виден при включённом свободном перемещении (Ctrl+Alt+L), "
               L"чтобы заранее поставить ему место. В обычном режиме он появляется, только когда в рейде есть хотя бы один человек.");
        uiToggle(u, W_RSMOVE, RectF(togX, rowY + SF(3), SF(44), SF(22)), g_pend.rsMoveShow != 0);
        uiButton(u, W_RSRESET, RectF(card.GetRight() - SF(20) - SF(264), card.GetBottom() - SF(16) - SF(30), SF(264), SF(30)), L"Сбросить расположение оверлеев", 0);
    }
}

// Глобальный поиск по настройкам: реестр {вкладка, блок аккордеона (-1 нет), название, ключевые слова}.
// blk для «Оверлея» (PG_TIMER): 0 таймер/звук, 1 размер, 2 совмещённое, 3 отображение. Для прочих вкладок -1.
struct GSearch { int pg; int blk; const wchar_t* label; const wchar_t* kw; int rid; };  // rid - id контрола для точной подсветки (0 - подсветить область)
static const GSearch GSEARCH[] = {
    {PG_TIMER, 0, L"Секунда старта", L"старт таймер секунда", W_STEPP},
    {PG_TIMER, 0, L"Звуковой отсчёт", L"звук бип сигнал отсчёт", W_SOUND},
    {PG_TIMER, 0, L"Громкость", L"звук громкость", W_VOLUME},
    {PG_TIMER, 1, L"Размер оверлея", L"размер масштаб", W_SCALE},
    {PG_TIMER, 1, L"Прозрачность", L"прозрачность видимость", W_OPAC},
    {PG_TIMER, 1, L"Компактный режим", L"компактный", W_COMPACT},
    {PG_TIMER, 1, L"Секунды обратного отсчёта", L"обратный отсчёт секунды", W_NUM0 + 10},
    {PG_TIMER, 2, L"Единая панель оверлеев", L"склейка совместить объединить блок панель шов", W_MERGE},
    {PG_TIMER, 3, L"Отображать список друзей", L"друзья оверлей список", W_FROVL},
    {PG_TIMER, 3, L"Только друзей онлайн", L"онлайн друзья", W_OVLONLINE},
    {PG_LOOK, -1, L"Тема", L"тема цвет оформление", W_THEME0},
    {PG_LOOK, -1, L"Новогоднее оформление", L"снег новый год зима", W_THEME1},
    {PG_LOOK, -1, L"Цвет и стиль текста", L"цвет шрифт стиль текст", 0},
    {PG_KEYS, -1, L"Горячие клавиши", L"бинд клавиша сочетание управление", 0},
    {PG_GENERAL, -1, L"Язык", L"язык language", W_LANG0},
    {PG_GENERAL, -1, L"Автозапуск", L"автозапуск запуск windows", W_AUTO},
    {PG_ACCOUNT, -1, L"Мой аккаунт", L"ник аккаунт профиль имя", W_ACC0 + 3},
    {PG_ACCOUNT, -1, L"Привязка аккаунтов", L"steam discord привязка", W_ACC0 + 20},
    {PG_SOUND, -1, L"Звуки уведомлений", L"звук громкость уведомление", W_NVOL0},
};
static const int GSEARCH_N = (int)(sizeof(GSEARCH) / sizeof(GSEARCH[0]));
static std::vector<int> g_srHits;  // индексы найденных (для обработчика клика по строке)

static void pageSearch(UI& u, const std::wstring& q) {
    const Pal& P = spal();
    Graphics& g = *u.g;
    static const wchar_t* TABN[6] = {L"Управление", L"Оверлей", L"Внешний вид", L"Общие", L"Мой аккаунт", L"Звуки"};
    g_srHits.clear();
    for (int i = 0; i < GSEARCH_N; ++i) {
        std::wstring l = lowerW(T(GSEARCH[i].label)), k = lowerW(GSEARCH[i].kw);
        if (l.find(q) != std::wstring::npos || k.find(q) != std::wstring::npos) g_srHits.push_back(i);
    }
    const REAL X = SF(CX), W = SF(CWID);
    REAL y = SF(64), step = SF(44);
    REAL h = SF(14) + max(1, (int)g_srHits.size()) * step + SF(10);
    RectF c(X, y, W, h);
    if (u.mode == UI_PAINT) { if (P.dark) glassPane(g, c, SF(14)); else glassCard(g, P, c, SF(14)); }
    if (g_srHits.empty()) {
        if (u.mode == UI_PAINT) drawTextIn(g, T(L"Ничего не найдено"), sBody, P.muted, RectF(X + SF(20), y + SF(12), W - SF(40), SF(34)));
        return;
    }
    for (size_t n = 0; n < g_srHits.size(); ++n) {
        const GSearch& e = GSEARCH[g_srHits[n]];
        RectF r(X + SF(8), y + SF(10) + n * step, W - SF(16), SF(38));
        bool hot = uiRegion(u, W_SRES0 + (int)n, r);
        if (u.mode != UI_PAINT) continue;
        if (hot) hoverFill(g, W_SRES0 + (int)n, r, SF(9), P.hover);
        drawIcon(g, 0xE713, L"•", sIcon, sSemi, withA(P.muted, 230), RectF(r.X + SF(10), r.Y, SF(20), r.Height));
        drawTextIn(g, T(e.label), sBody, P.text, RectF(r.X + SF(40), r.Y, r.Width - SF(190), r.Height));
        drawTextIn(g, TABN[e.pg], sSmall, P.muted, RectF(r.GetRight() - SF(156), r.Y, SF(146), r.Height), 2);
    }
}

static void pageTimer(UI& u) {
    const Pal& P = spal();
    Graphics& g = *u.g;
    REAL clipB = SF(SET_H - 62), clipT = SF(TIMER_TOP) + SF(SRCH);  // листается: содержимое сдвигается, ниже футера не нажимается; верх - под полосой поиска
    g_timerScroll = max(0.0f, min(g_timerScroll, timerMaxScroll()));
    GraphicsState gs0 = g.Save();
    if (u.mode == UI_PAINT) {
        g.SetClip(RectF(SF(CX - 20), clipT, SF(SET_W), clipB - clipT), CombineModeIntersect);
        g.TranslateTransform(0, SF(SRCH) - g_timerScroll);
    }
    g_uiClipB = clipB; g_uiClipT = clipT; g_uiDy = SF(SRCH) - g_timerScroll;
    g_rcScale = g_rcOpac = g_rcVolume = RectF();  // блок мог быть свёрнут - тогда ползунок не рисуется и не ловит клики
    g_mergeRowH = 0;  // зоны перетаскивания действуют только когда блок «Совмещённое закрепление» раскрыт
    static const wchar_t* BT[4] = {L"ТАЙМЕР/ОБРАТНЫЙ ОТСЧЁТ И ЗВУК", L"РАЗМЕР И ОТОБРАЖЕНИЕ", L"ЕДИНАЯ ПАНЕЛЬ ОВЕРЛЕЕВ", L"ОТОБРАЖЕНИЕ ОВЕРЛЕЕВ"};
    static const wchar_t BIC[4] = {0xE916, 0xE8A3, 0xE71B, 0xE890};
    const REAL X = SF(CX), W = SF(CWID), HEAD = SF(T_HEAD);
    REAL y = SF(64);
    for (int b = 0; b < 4; ++b) {
        float op = tOpenP(b), raw = tRaw(b);
        bool open = g_tOpen[b], anim = raw < 1.0f, shown = op > 0.001f;
        REAL body = tBodyFull(b);
        REAL h = HEAD + body * op;
        RectF cAnim(X, y, W, h), hr(X, y, W, HEAD), cFull(X, y, W, HEAD + body);
        bool hot = uiRegion(u, W_TBLK0 + b, hr);
        if (u.mode == UI_PAINT) {
            if (P.dark) glassPane(g, cAnim, SF(12), (BYTE)(shown ? GLASS_FILL + 3 : max(0, GLASS_FILL - 2)), hot && !open);
            else glassCard(g, P, cAnim, SF(12));
            drawIcon(g, BIC[b], L"•", sIconL, sSemi, P.accent, RectF(X + SF(16), y, SF(22), HEAD));
            drawTextIn(g, BT[b], sSemi, P.text, RectF(X + SF(48), y, W - SF(96), HEAD));
            GraphicsState st2 = g.Save();
            g.TranslateTransform(X + W - SF(28), y + HEAD / 2);
            g.RotateTransform(180.0f * op);
            Pen cp(hot ? P.text : P.muted, SF(1.6f)); cp.SetStartCap(LineCapRound); cp.SetEndCap(LineCapRound);
            g.DrawLine(&cp, -SF(4.5f), -SF(2), 0.0f, SF(2.5f)); g.DrawLine(&cp, 0.0f, SF(2.5f), SF(4.5f), -SF(2));
            g.Restore(st2);
        }
        if (shown) {
            GraphicsState st = u.mode == UI_PAINT ? g.Save() : (GraphicsState)0;
            if (u.mode == UI_PAINT) g.SetClip(RectF(X, y + HEAD, W, h - HEAD), CombineModeIntersect);
            if (open && !anim) drawTimerBody(u, b, cFull);                   // раскрыт - рисуем и ловим нажатия
            else if (anim && u.mode == UI_PAINT) drawTimerBody(u, b, cFull);  // анимация - только рисуем, обрезая по высоте
            if (u.mode == UI_PAINT) g.Restore(st);
        }
        if (u.mode == UI_PAINT && !g_srchFlashId && g_srchFlashPg == PG_TIMER && g_srchFlashBlk == b) srchFlashRect(g, cAnim, SF(12));  // запас: по блоку, если точного контрола нет
        y += h + SF(8);
    }
    g_timerContentH = y + SF(10);
    g_rcScale.Y += g_uiDy; g_rcOpac.Y += g_uiDy; g_rcVolume.Y += g_uiDy;  // прямоугольники ползунков - в координаты окна
    if (g_mergeRowH > 0) { for (int r = 0; r < 3; ++r) g_mergeRowRC[r].Y += g_uiDy; g_mergeRowsTop += g_uiDy; }  // зоны перетаскивания - в координаты окна
    g.Restore(gs0);
    g_uiDy = 0; g_uiClipB = 0; g_uiClipT = 0;
    if (u.mode == UI_PAINT && timerMaxScroll() > 0) {  // тонкий индикатор прокрутки справа
        REAL top = clipT, vis = clipB - clipT, full = g_timerContentH + SF(SRCH) - SF(TIMER_TOP);
        REAL hh = max(SF(28), vis * vis / full), yy = top + (vis - hh) * g_timerScroll / timerMaxScroll();
        fillRound(g, withA(P.text, 40), RectF(SF(CX + CWID + 6), yy, SF(4), hh), SF(2));
    }
}

// звуки уведомлений: громкость каждого типа 0-200% и «Послушать»
static void pageSound(UI& u) {
    const Pal& P = spal();
    Graphics& g = *u.g;
    static const wchar_t* names[5] = {L"Нок друга из группы", L"Новое сообщение", L"Приглашение в группу", L"Вышло обновление", L"Новая награда"};
    RectF c(SF(CX), SF(64), SF(CWID), SF(44 + 5 * 46 + 14));
    uiCard(u, c, L"ГРОМКОСТЬ", 0, nullptr);
    for (int k = 0; k < 5; ++k) {
        REAL y = c.Y + SF(44) + k * SF(46);
        uiLabel(u, names[k], RectF(c.X + SF(20), y, SF(200), SF(34)));
        RectF sr(c.X + SF(230), y, c.Width - SF(230) - SF(20) - SF(150) - SF(64), SF(34));
        uiSlider(u, W_NVOL0 + k, sr, g_pend.nvol[k], 0, 200, &g_rcNvol[k]);
        {
            wchar_t v[16];
            if (g_pend.nvol[k] <= 0) wcscpy(v, T(L"выкл"));
            else swprintf(v, 16, L"%d%%", g_pend.nvol[k]);
            uiNumBox(u, 4 + k, RectF(sr.GetRight() + SF(6), y, SF(58), SF(34)), v, g_pend.nvol[k] > 0 ? P.text : P.muted);
        }
        uiButton(u, W_NPLAY0 + k, RectF(c.GetRight() - SF(20) - SF(140), y, SF(140), SF(34)), L"Послушать", 0, 0xE768);
    }
    if (u.mode == UI_PAINT) {
        RectF nr(SF(CX) + SF(4), c.GetBottom() + SF(14), SF(CWID) - SF(8), SF(60));
        drawTextWrap(g, T(L"0% выключает звук. Выше 100% звук громче обычного. В режиме «Не беспокоить» звуков нет, кнопка «Послушать» работает всегда."),
                     sSmall, P.muted, nr);
    }
}

static void pageLook(UI& u) {
    const Pal& P = spal();
    Graphics& g = *u.g;
    // тема - справа от заголовка
    // тема окон - кнопка со списком из 16 тем (12.12, вместо тёмная/светлая)
    // вкладка листается колесиком: сверху тема и «Применить к оверлеям», ниже карточки, внизу «Новогоднее оформление»
    REAL clipB = SF(SET_H - 62), clipT = SF(LOOK_TOP) + SF(SRCH);  // верх прокрутки - под полосой поиска
    g_lookScroll = max(0.0f, min(g_lookScroll, lookMaxScroll()));
    // тема - в строке заголовка (над полосой поиска); «Применить к оверлеям» - закреплён под полосой поиска
    uiButton(u, W_THEME0, RectF(SF(CX + CWID - 300), SF(18), SF(210), SF(34)), THEMES[g_pend.theme >= 0 && g_pend.theme < THEME_N ? g_pend.theme : 0].name, 0, 0xE790);
    uiLabel(u, L"Тема", RectF(SF(CX + CWID - 380), SF(18), SF(50), SF(34)));
    uiHelp(u, W_HELPTHEME, SF(CX + CWID - 322), SF(35), HELP_THEME);
    uiToggle(u, W_THEME3, RectF(SF(CX + CWID - 300), SF(110), SF(44), SF(22)), g_pend.themeOv != 0);
    uiLabel(u, L"Применить к оверлеям", RectF(SF(CX + CWID - 246), SF(104), SF(250), SF(34)));
    GraphicsState gs0 = g.Save();
    if (u.mode == UI_PAINT) {
        g.SetClip(RectF(SF(CX - 20), clipT, SF(SET_W), clipB - clipT), CombineModeIntersect);
        g.TranslateTransform(0, lookDy() + SF(SRCH));
    }
    g_uiClipB = clipB; g_uiClipT = clipT;
    g_uiDy = lookDy() + SF(SRCH);
    {   // блок «Новогоднее оформление» (на любой теме)
        RectF nc(SF(CX), SF(LOOK_NY_Y), SF(CWID), SF(80));
        uiCard(u, nc, L"НОВОГОДНЕЕ ОФОРМЛЕНИЕ", 0, nullptr);
        uiToggle(u, W_THEME1, RectF(nc.X + SF(18), nc.Y + SF(44), SF(44), SF(22)), g_pend.winter != 0);
        uiLabel(u, L"Применить к программе", RectF(nc.X + SF(72), nc.Y + SF(38), SF(240), SF(34)));
        uiToggle(u, W_THEME2, RectF(nc.X + SF(320), nc.Y + SF(44), SF(44), SF(22)), g_pend.winterOv != 0);
        uiLabel(u, L"Применить к оверлеям", RectF(nc.X + SF(374), nc.Y + SF(38), SF(260), SF(34)));
    }

    // список элементов: раскрывающиеся разделы - оверлей таймера, оверлей друзей, список друзей
    // левая карточка - по высоте списка (раньше тянулась до высоты редактора, внизу было пусто), но не ниже 508
    REAL listH = SF(8 + 8);
    for (int sec = 0; sec < LOOK_SECS; ++sec) {
        listH += SF(32);
        if (g_lookSec != sec) continue;
        for (int pass = 0; pass < 2; ++pass) {
            listH += SF(18 + 6);
            for (int e = 0; e < E_COUNT; ++e)
                if (!isLockedEl(e) && elSec(e) == sec && isTextEl(e) != (pass == 1) && !(e >= E_ST1 && e <= E_ST4)) listH += SF(24);
        }
        listH += SF(6);
    }
    RectF lc(SF(CX), SF(64), SF(220), max(SF(508), min(SF(LOOK_CARD_H), listH)));
    uiCard(u, lc, nullptr, 0, nullptr);
    static const wchar_t* secs[LOOK_SECS] = {L"Оверлей таймера", L"Оверлей друзей", L"Список друзей", L"Обратный отсчёт"};
    static const int secOrder[LOOK_SECS] = {0, 3, 1, 2};  // отсчёт - сразу под таймером (тот же оверлей)
    REAL ly = lc.Y + SF(8);
    for (int si = 0; si < LOOK_SECS; ++si) {
        int sec = secOrder[si];
        bool open = g_lookSec == sec;
        RectF hr(lc.X + SF(8), ly, lc.Width - SF(16), SF(30));
        bool hh = uiRegion(u, W_LOOKSEC0 + sec, hr);
        if (u.mode == UI_PAINT) {
            if (open) fillRound(g, withA(P.accent, P.dark ? 28 : 20), hr, SF(7));
            else hoverFill(g, W_LOOKSEC0 + sec, hr, SF(7), P.hover);
            Pen cp(open ? P.accent : (hh ? P.text : P.muted), SF(1.6f));
            cp.SetStartCap(LineCapRound);
            cp.SetEndCap(LineCapRound);
            REAL sx = hr.X + SF(14), sy = hr.Y + hr.Height / 2;
            if (open) { g.DrawLine(&cp, sx - SF(4), sy - SF(2), sx, sy + SF(2)); g.DrawLine(&cp, sx, sy + SF(2), sx + SF(4), sy - SF(2)); }
            else { g.DrawLine(&cp, sx - SF(2), sy - SF(4), sx + SF(2), sy); g.DrawLine(&cp, sx + SF(2), sy, sx - SF(2), sy + SF(4)); }
            drawTextFit(g, secs[sec], sSemi, open || hh ? P.text : P.muted, RectF(hr.X + SF(28), hr.Y, hr.Width - SF(34), hr.Height), 0);
            // точка: в разделе есть измененные элементы
            bool changed = false;
            for (int e = 0; e < E_COUNT; ++e)
                if (elSec(e) == sec && !isLockedEl(e) && !lookIsDefault(e)) changed = true;
            if (changed) fillCircle(g, P.accent, hr.GetRight() - SF(9), sy, SF(3));
        }
        ly += SF(32);
        if (!open) continue;
        for (int pass = 0; pass < 2; ++pass) {
            if (u.mode == UI_PAINT) drawTextIn(g, pass ? L"ЦВЕТА" : L"ТЕКСТ", sCap, P.muted, RectF(lc.X + SF(18), ly, SF(150), SF(16)));
            ly += SF(18);
            for (int e = 0; e < E_COUNT; ++e) {
                if (isLockedEl(e) || elSec(e) != sec || isTextEl(e) == (pass == 1)) continue;
                if (e >= E_ST1 && e <= E_ST4) continue;  // декоративные полосы старого оформления - на оверлее больше не рисуются
                REAL y = ly;
                ly += SF(24);
                RectF row(lc.X + SF(12), y, lc.Width - SF(20), SF(23));
                bool hot = uiRegion(u, W_EL0 + e, row);
                if (u.mode != UI_PAINT) continue;
                if (e == g_selEl) fillRound(g, withA(P.accent, P.dark ? 55 : 40), row, SF(6));
                else hoverFill(g, W_EL0 + e, row, SF(6), P.hover);
                drawSwatch(g, RectF(row.X + SF(8), y + SF(5), SF(13), SF(13)), lookColor(e), SF(6.5f), true);
                drawTextFit(g, ELEM[e].name, e == g_selEl ? sSemi : sBody, e == g_selEl ? P.text : (hot ? P.text : P.muted),
                            RectF(row.X + SF(30), y, row.Width - SF(46), SF(23)), 0);
                if (!lookIsDefault(e)) fillCircle(g, P.accent, row.GetRight() - SF(9), y + SF(11.5f), SF(3));
            }
            ly += SF(6);
        }
        ly += SF(6);
    }

    // редактор выбранного элемента
    REAL x0 = edX0();
    RectF ec(x0, SF(64), SF(408), SF(LOOK_CARD_H));
    uiCard(u, ec, nullptr, 0, nullptr);
    int e = g_selEl;
    if (u.mode == UI_PAINT) drawTextIn(g, ELEM[e].name, sH2, P.text, RectF(x0 + SF(16), SF(74), SF(260), SF(26)));
    uiHelp(u, W_HELPELEM, x0 + SF(16) + textW(g, ELEM[e].name, sH2) + SF(8), SF(87), ELEM[e].help);
    uiButton(u, W_ELRESET, RectF(x0 + SF(408 - 16 - 104), SF(72), SF(104), SF(30)), L"Сбросить", 2, 0xE72C);

    // разделы карточки: подпись капсом и тонкая линия над ней
    auto secCap = [&](const wchar_t* t, REAL y) {
        if (u.mode != UI_PAINT) return;
        Pen ln(withA(P.text, P.dark ? 16 : 26), 1.0f);
        g.DrawLine(&ln, x0 + SF(16), y - SF(9), x0 + SF(392), y - SF(9));
        drawTextIn(g, t, sCap, P.muted, RectF(x0 + SF(16), y, SF(300), SF(16)));
    };
    // ТЕКСТ: надпись, шрифт с жирным/курсивом, размер
    secCap(isTextEl(e) ? L"ТЕКСТ" : L"ОПИСАНИЕ", SF(118));
    if (isTextEl(e)) {
        if (ELEM[e].defText && e != E_HINT) {  // подсказка оверлея не редактируется - только её оформление
            uiLabel(u, L"Надпись", RectF(x0 + SF(16), SF(140), SF(68), SF(30)), true);
            uiFieldBox(u, rcTextBox(), g_edText);
        } else if (u.mode == UI_PAINT) {
            drawTextIn(g, e == E_HINT ? L"Текст подсказки системный - меняется только оформление"
                                      : L"Текст у этого элемента живой - меняется только вид", sSmall, P.muted,
                       RectF(x0 + SF(16), SF(140), SF(376), SF(30)));
        }
        uiLabel(u, L"Шрифт", RectF(x0 + SF(16), SF(178), SF(68), SF(30)), true);
        if (u.mode == UI_PAINT) {
            RectF fb = rcFontBox();
            fillRound(g, P.chip, fb, SF(7));
            if (g_cbFont && !IsWindowVisible(g_cbFont)) {  // список шрифтов спрятан прокруткой - название пишем сами
                const wchar_t* t = g_fontDrop.label && g_fontDrop.sel >= 0 ? g_fontDrop.label(g_fontDrop.sel) : L"";
                if (t && t[0]) drawTextFit(g, t, sBody, P.text, RectF(fb.X + SF(10), fb.Y, fb.Width - SF(20), fb.Height), 0);
            }
        }
        uiButton(u, W_BOLD, RectF(x0 + SF(324), SF(178), SF(32), SF(30)), L"Ж", 3, 0, g_look[e].bold != 0);
        uiButton(u, W_ITALIC, RectF(x0 + SF(360), SF(178), SF(32), SF(30)), L"К", 3, 0, g_look[e].italic != 0);
        uiLabel(u, L"Размер", RectF(x0 + SF(16), SF(216), SF(68), SF(30)), true);
        uiSlider(u, W_ELSIZE, RectF(x0 + SF(84), SF(216), SF(244), SF(30)), g_look[e].size, 40, 250, &g_rcElSize);
        g_rcElSize.Y += g_uiDy;
        {
            wchar_t v[16];
            swprintf(v, 16, L"%d%%", g_look[e].size);
            uiNumBox(u, 3, RectF(x0 + SF(336), SF(216), SF(56), SF(30)), v, P.text);
        }
    } else if (u.mode == UI_PAINT) {
        drawTextWrap(g, ELEM[e].help, sBody, P.muted, RectF(x0 + SF(16), SF(140), SF(376), SF(100)));
    }

    // ЦВЕТ: образец, код, копировать/вставить, пипетка; ниже круг, яркость, прозрачность, недавние и палитра
    secCap(L"ЦВЕТ", SF(262));
    uiHelp(u, W_HELPCOLOR, x0 + SF(16) + textW(g, T(L"ЦВЕТ"), sCap) + SF(8), SF(270),
           L"Круг - оттенок и насыщенность, левый ползунок - яркость, правый - прозрачность.\n"
           L"Код цвета можно скопировать и вставить в другой элемент.\n"
           L"Пипетка: зажмите ее и проведите по любому месту экрана - даже по игре - отпустите на нужном цвете.");
    Color cur = lookColor(e);
    if (u.mode == UI_PAINT) drawSwatch(g, RectF(x0 + SF(16), SF(284), SF(32), SF(30)), cur, SF(7), true);
    uiFieldBox(u, rcHexBox(), g_edHex);
    uiButton(u, W_CCOPY, RectF(x0 + SF(256), SF(284), SF(42), SF(30)), L"", 0, 0xE8C8);
    uiButton(u, W_CPASTE, RectF(x0 + SF(303), SF(284), SF(42), SF(30)), L"", 0, 0xE77F);
    {
        RectF er(x0 + SF(350), SF(284), SF(42), SF(30));
        bool hot = uiRegion(u, W_EYE, er) || g_drag == W_EYE;
        if (u.mode == UI_PAINT) {
            if (g_drag == W_EYE) fillRound(g, withA(P.accent, 60), er, SF(8));
            else hoverFill(g, W_EYE, er, SF(8), P.hover);
            strokeRound(g, g_drag == W_EYE ? P.accent : P.chipEdge, 1.0f, er, SF(8));
            // значок пипетки
            Pen pen(hot || g_drag == W_EYE ? P.accent : P.text, SF(2.2f));
            pen.SetStartCap(LineCapRound);
            pen.SetEndCap(LineCapRound);
            REAL cx = er.X + er.Width / 2, cy = er.Y + er.Height / 2;
            g.DrawLine(&pen, cx - SF(7), cy + SF(7), cx + SF(2), cy - SF(2));
            fillCircle(g, hot || g_drag == W_EYE ? P.accent : P.text, cx + SF(4.5f), cy - SF(4.5f), SF(3.6f));
        }
    }

    // круговая палитра
    REAL ws = SF(168);
    RectF wr(x0 + SF(16), SF(328), ws, ws);
    g_rcWheel = wr; g_rcWheel.Y += g_uiDy;  // для мыши - в координатах окна
    uiRegion(u, W_WHEEL, wr);
    if (u.mode == UI_PAINT) {
        buildWheel((int)ws);
        if (g_wheelBmp) g.DrawImage(g_wheelBmp, wr);
        if (g_vv < 1) fillCircle(g, Color((BYTE)lround((1 - g_vv) * 255), 0, 0, 0), wr.X + ws / 2, wr.Y + ws / 2, ws / 2 - 0.5f);
        REAL R = ws / 2, ang = (REAL)(g_hh * 3.14159265 / 180.0);
        REAL mx = wr.X + R + cosf(ang) * (REAL)g_ss * R, my = wr.Y + R + sinf(ang) * (REAL)g_ss * R;
        Pen p1(Color(255, 255, 255, 255), SF(2.5f)), p2(Color(160, 0, 0, 0), SF(1));
        g.DrawEllipse(&p2, mx - SF(8), my - SF(8), SF(16), SF(16));
        g.DrawEllipse(&p1, mx - SF(7), my - SF(7), SF(14), SF(14));
    }
    // яркость
    RectF vr(x0 + SF(196), SF(328), SF(16), ws);
    g_rcVal = vr; g_rcVal.Y += g_uiDy;
    uiRegion(u, W_VAL, vr);
    RectF ar(x0 + SF(222), SF(328), SF(16), ws);
    g_rcAlpha = ar; g_rcAlpha.Y += g_uiDy;
    uiRegion(u, W_ALPHA, ar);
    if (u.mode == UI_PAINT) {
        BYTE r, gg, b;
        hsvToRgb(g_hh, g_ss, 1, r, gg, b);
        {
            GraphicsPath p;
            roundPath(p, vr.X, vr.Y, vr.Width, vr.Height, SF(8));
            LinearGradientBrush lb(PointF(vr.X, vr.Y - 1), PointF(vr.X, vr.GetBottom() + 1), Color(255, r, gg, b), Color(255, 0, 0, 0));
            g.FillPath(&lb, &p);
            Pen pe(P.chipEdge, 1.0f);
            g.DrawPath(&pe, &p);
        }
        {
            GraphicsPath p;
            roundPath(p, ar.X, ar.Y, ar.Width, ar.Height, SF(8));
            GraphicsState st = g.Save();
            Region rg(&p);
            g.SetClip(&rg, CombineModeIntersect);
            drawChecker(g, ar, SF(4));
            BYTE r2, g2, b2;
            hsvToRgb(g_hh, g_ss, g_vv, r2, g2, b2);
            LinearGradientBrush lb(PointF(ar.X, ar.Y - 1), PointF(ar.X, ar.GetBottom() + 1), Color(255, r2, g2, b2), Color(0, r2, g2, b2));
            g.FillRectangle(&lb, ar);
            g.Restore(st);
            Pen pe(P.chipEdge, 1.0f);
            g.DrawPath(&pe, &p);
        }
        REAL vy = vr.Y + (REAL)(1 - g_vv) * vr.Height, ay = ar.Y + (1 - g_aa / 255.0f) * ar.Height;
        Pen pk(Color(255, 255, 255, 255), SF(2)), pd(Color(160, 0, 0, 0), 1.0f);
        g.DrawRectangle(&pd, vr.X - SF(3), vy - SF(3.5f), vr.Width + SF(6), SF(7));
        g.DrawRectangle(&pk, vr.X - SF(2), vy - SF(2.5f), vr.Width + SF(4), SF(5));
        g.DrawRectangle(&pd, ar.X - SF(3), ay - SF(3.5f), ar.Width + SF(6), SF(7));
        g.DrawRectangle(&pk, ar.X - SF(2), ay - SF(2.5f), ar.Width + SF(4), SF(5));
    }
    // недавние и палитра
    if (u.mode == UI_PAINT) {
        drawTextIn(g, L"НЕДАВНИЕ", sCap, P.muted, RectF(x0 + SF(252), SF(326), SF(140), SF(16)));
        drawTextIn(g, L"ПАЛИТРА", sCap, P.muted, RectF(x0 + SF(252), SF(412), SF(140), SF(16)));
    }
    for (int i = 0; i < 16; ++i) {
        bool pal = i >= 8;
        int k = i % 8;
        REAL sx = x0 + SF(252) + (k % 4) * SF(35), sy = (pal ? SF(430) : SF(344)) + (k / 4) * SF(32);
        RectF r(sx, sy, SF(27), SF(27));
        ARGB c = pal ? PALETTE[k] : g_recent[k];
        if (!pal && !c) {
            if (u.mode == UI_PAINT) strokeRound(g, P.border, 1.0f, r, SF(6), true);
            continue;
        }
        bool hot = uiRegion(u, W_SW0 + i, r);
        if (u.mode == UI_PAINT) {
            drawSwatch(g, r, Color(c), SF(6), true);
            if (hot) strokeRound(g, P.accent, SF(2), r, SF(6));
        }
    }

    // три блока под палитрой: ко всему тексту, готовые стили, код стиля - у каждого подпись, кнопки одной ширины в ряд
    {
        REAL L = x0 + SF(16), W = SF(376);
        auto cap = [&](const wchar_t* t, REAL y) {
            if (u.mode != UI_PAINT) return;
            Pen ln(withA(P.text, P.dark ? 16 : 26), 1.0f);
            g.DrawLine(&ln, L, y - SF(9), L + W, y - SF(9));
            drawTextIn(g, t, sCap, P.muted, RectF(L, y, W, SF(16)));
        };
        auto row = [&](const int* ids, const wchar_t* const* names, int n, REAL y, REAL gap, int mainIdx) {
            REAL bw = (W - gap * (n - 1)) / n;
            for (int k = 0; k < n; ++k)
                uiButton(u, ids[k], RectF(L + k * (bw + gap), y, bw, SF(32)), names[k], k == mainIdx ? 1 : 0, 0, false, sSmallSemi);
        };
        cap(L"ПРИМЕНИТЬ КО ВСЕМУ ТЕКСТУ", SF(518));
        uiHelp(u, W_HELPALL, L + textW(g, T(L"ПРИМЕНИТЬ КО ВСЕМУ ТЕКСТУ"), sCap) + SF(8), SF(526),
               L"Применяет настройку выбранного элемента ко всем надписям оверлея (кроме названия и подписи): шрифт, цвет или размер и начертание "
               L"(жирный/курсив).");
        static const int idsAll[3] = {W_ALLFONT, W_ALLCOLOR, W_ALLSTYLE};
        static const wchar_t* nmAll[3] = {L"Шрифт", L"Цвет", L"Размер и стиль"};
        row(idsAll, nmAll, 3, SF(540), SF(8), -1);

        cap(L"ГОТОВЫЕ СТИЛИ", SF(594));
        static const int idsPre[5] = {W_PRE0, W_PRE0 + 1, W_PRE0 + 2, W_PRE0 + 3, W_PRE0 + 4};
        static const wchar_t* pre[5] = {L"Стандарт", L"Неон", L"Минимал", L"Ретро", L"Контраст"};
        row(idsPre, pre, 5, SF(616), SF(6), -1);

        cap(L"КОД СТИЛЯ", SF(670));
        uiHelp(u, W_HELPSHARE, L + textW(g, T(L"КОД СТИЛЯ"), sCap) + SF(8), SF(678),
               L"Код стиля - все ваше оформление (таймер и панель друзей) одной строкой. Скопируйте его и отправьте друзьям: они нажмут "
               L"\"Вставить код\" и вставят его - и оверлей у всей пати будет выглядеть одинаково.\n"
               L"\"Мои стили\" - до 10 своих оформлений со своими названиями, переключаются в один клик.");
        static const int idsCode[3] = {W_COPYSTYLE, W_PASTESTYLE, W_MYSTYLES};
        static const wchar_t* nmCode[3] = {L"Копировать код", L"Вставить код", L"Мои стили"};
        row(idsCode, nmCode, 3, SF(692), SF(8), 2);
    }
    g.Restore(gs0);
    g_uiDy = 0; g_uiClipB = 0; g_uiClipT = 0;
    if (u.mode == UI_PAINT && lookMaxScroll() > 0) {  // полоса прокрутки справа
        REAL top = clipT, h = clipB - top - SF(6), vis = h * clipB / (clipB + lookMaxScroll());
        REAL y = top + (h - vis) * (g_lookScroll / lookMaxScroll());
        g_lsbX = SF(CX + CWID + 8); g_lsbTop = top; g_lsbH = h; g_lsbVis = vis;
        bool on = g_lsbHot || g_lsbGrab >= 0;  // наведение или перетаскивание - шире и ярче
        fillRound(g, withA(P.text, on ? 90 : 40), RectF(g_lsbX - SF(on ? 3 : 2), y, SF(on ? 6 : 4), vis), SF(on ? 3 : 2));
    }
}


