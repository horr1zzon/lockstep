// Значок "друзья": два силуэта (голова + плечи), задний меньше и прозрачнее. r - половина размера значка.
// уведомления на кнопке друзей: заявки в друзья (позже - непрочитанные сообщения).
// Число пишет friends/core.inc после сигнала; g_notifT0 - когда пришло новое (пульсация 4 с)
static volatile LONG g_notifN = 0;
static volatile LONG g_dmTotal = 0, g_dmInv = 0;
static volatile ULONGLONG g_cdPendAt = 0;  // лидер только что менял секунды отсчёта: значение сервера пока не брать
static volatile LONG g_updAvail = 0, g_updOverlay = 0;  // есть новая версия; показать на оверлее (вне рейда)
static wchar_t g_updAvailVer[32];  // чат с друзьями: всего непрочитанных и пропущенных приглашений в группу
static ULONGLONG g_notifT0 = 0;
enum { WM_FR_NOTIFY = WM_APP + 41, WM_UPD_HB = WM_APP + 44 };
static void mergeCompose();         // единая панель: собрать таймер+друзей+рейд в одно слоёное окно-поверхность (mergewin.inc)
static bool mergeHideSection(int which);  // true, когда секция (0 таймер/1 друзья/2 рейд) входит в единый блок и выводится невидимо (её рисует окно-поверхность)
static void drawNotifBadge(Graphics& g, const Pal& P, REAL cx, REAL cy, REAL gr) {
    LONG n = g_notifN;
    if (n <= 0) return;
    ULONGLONG now = GetTickCount64();
    REAL dt = g_notifT0 ? (REAL)(now - g_notifT0) / 1000.0f : 99.0f;
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    if (dt < 4.0f) {  // новое: три расходящихся кольца вокруг кнопки
        for (int i = 0; i < 2; ++i) {
            REAL t = fmodf(dt + i * 0.5f, 1.0f);
            if (dt + i * 0.5f > 4.0f) continue;
            REAL rr = gr * (1.05f + 0.75f * t);
            Pen rp(Color((BYTE)(170 * (1 - t)), 255, 93, 93), 2.0f * (1 - t) + 0.6f);
            g.DrawEllipse(&rp, cx - rr, cy - rr, rr * 2, rr * 2);
        }
    }
    // красная точка на краю кнопки, снаружи значка: видно сразу и значок не закрыт; пропущенное приглашение - золотая кромка
    REAL pop = dt < 0.35f ? 1.0f + 0.35f * sinf(dt / 0.35f * 3.14159f) : 1.0f;
    REAL br = gr * 0.3f * pop, bx = cx + gr * 0.76f, by = cy - gr * 0.76f;
    fillCircle(g, Color(60, P.bad.GetR(), P.bad.GetG(), P.bad.GetB()), bx, by, br * 1.8f);  // свечение
    fillCircle(g, Color(255, 10, 13, 18), bx, by, br + 1.5f);
    fillCircle(g, g_dmInv > 0 ? Color(255, 255, 196, 46) : P.bad, bx, by, br);
    fillCircle(g, Color(120, 255, 255, 255), bx - br * 0.3f, by - br * 0.3f, br * 0.35f);  // блик
}
// 13.12: значки закреплённого оверлея (кнопок там нет): цветной круг с рисунком. kind 0 - загрузка (новая версия,
// золотой, стрелка покачивается), 1 - конверт (новые сообщения и заявки, красный)
static void ovBadgeIcon(Graphics& g, REAL cx, REAL cy, REAL r, int kind, REAL px) {
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    Color top = kind ? Color(255, 255, 118, 118) : Color(255, 255, 214, 102), bot = kind ? Color(255, 214, 54, 62) : Color(255, 214, 148, 28);
    fillCircle(g, Color(45, top.GetR(), top.GetG(), top.GetB()), cx, cy, r * 1.4f);  // мягкое свечение
    fillCircle(g, Color(255, 10, 13, 18), cx, cy, r + px * 1.2f);                     // тёмная кромка
    GraphicsPath cp; cp.AddEllipse(cx - r, cy - r, r * 2, r * 2);
    LinearGradientBrush gb(PointF(cx, cy - r), PointF(cx, cy + r), top, bot);
    g.FillPath(&gb, &cp);
    Pen hl(Color(110, 255, 255, 255), max(1.0f, px * 0.8f));
    g.DrawArc(&hl, cx - r + px, cy - r + px, r * 2 - px * 2, r * 2 - px * 2, 200, 140);  // блик сверху
    Color ic = kind ? Color(255, 255, 255, 255) : Color(255, 34, 24, 6);
    Pen ap(ic, px * 1.6f);
    ap.SetStartCap(LineCapRound); ap.SetEndCap(LineCapRound); ap.SetLineJoin(LineJoinRound);
    if (kind == 0) {
        REAL bob = px * 0.8f * sinf((REAL)(GetTickCount64() % 1600) / 1600.0f * 6.2832f);
        REAL ay = cy - r * 0.48f + bob, by = cy + r * 0.16f + bob, aw = r * 0.34f;
        g.DrawLine(&ap, cx, ay, cx, by);
        g.DrawLine(&ap, cx - aw, by - aw, cx, by);
        g.DrawLine(&ap, cx + aw, by - aw, cx, by);
        g.DrawLine(&ap, cx - r * 0.42f, cy + r * 0.48f, cx + r * 0.42f, cy + r * 0.48f);  // полка
    } else {
        REAL w = r * 1.0f, h = r * 0.72f, x0 = cx - w / 2, y0 = cy - h / 2;
        GraphicsPath ep; ep.AddRectangle(RectF(x0, y0, w, h));
        Pen ep2(ic, px * 1.4f); ep2.SetLineJoin(LineJoinRound);
        g.DrawRectangle(&ep2, x0, y0, w, h);
        PointF v[3] = {PointF(x0 + px * 0.4f, y0 + px * 0.4f), PointF(cx, cy + h * 0.08f), PointF(x0 + w - px * 0.4f, y0 + px * 0.4f)};
        g.DrawLines(&ep2, v, 3);
    }
}
static void drawFriendsIcon(Graphics& g, REAL cx, REAL cy, REAL r, Color c) {
    auto person = [&](REAL x, REAL y, REAL s, Color col) {
        SolidBrush b(col);
        REAL hr = s * 0.34f;                        // голова
        g.FillEllipse(&b, x - hr, y - s * 0.62f - hr, hr * 2, hr * 2);
        GraphicsPath p;                             // плечи - полукруг с плоским низом
        REAL sw = s * 0.78f, top = y - s * 0.12f;
        p.AddArc(x - sw, top, sw * 2, s * 1.5f, 180.0f, 180.0f);
        p.CloseFigure();
        Region clip(RectF(x - sw - 1, top - 1, sw * 2 + 2, y + s * 0.62f - top + 1));
        Region old;
        g.GetClip(&old);
        g.SetClip(&clip, CombineModeIntersect);
        g.FillPath(&b, &p);
        g.SetClip(&old);
    };
    person(cx + r * 0.42f, cy - r * 0.05f, r * 0.78f, withA(c, (BYTE)(c.GetA() * 0.55f)));  // сзади справа
    person(cx - r * 0.22f, cy + r * 0.12f, r * 0.98f, c);
}

#ifdef SITE_SHOTS
static bool g_shotBase = false;  // снимок фона для сайта: без цифр и заполнения полосы
#endif

// Единая панель: вертикальный смаз слоёного окна (стиль «Размытие») - бегущее среднее по колонкам в PARGB.
// Применяется к готовому кадру перед UpdateLayeredWindow, только для движущейся секции во время анимации.
static void mergeVBlur(void* bitsV, int w, int h, int r) {
    if (r < 1 || w <= 0 || h <= 0) return;
    uint32_t* px = (uint32_t*)bitsV;
    std::vector<uint32_t> src(px, px + (size_t)w * h);
    int win = 2 * r + 1;
    for (int x = 0; x < w; ++x) {
        int sa = 0, sr = 0, sg = 0, sb = 0;
        for (int yy = -r; yy <= r; ++yy) {            // окно для y=0 (клип по краям)
            int cy = yy < 0 ? 0 : (yy >= h ? h - 1 : yy);
            uint32_t p = src[(size_t)cy * w + x];
            sa += (p >> 24) & 255; sr += (p >> 16) & 255; sg += (p >> 8) & 255; sb += p & 255;
        }
        for (int y = 0; y < h; ++y) {
            px[(size_t)y * w + x] = ((uint32_t)(sa / win) << 24) | ((uint32_t)(sr / win) << 16) |
                                    ((uint32_t)(sg / win) << 8) | (uint32_t)(sb / win);
            int yo = y - r, yi = y + r + 1;            // сдвиг окна вниз
            int co = yo < 0 ? 0 : (yo >= h ? h - 1 : yo);
            int ci = yi < 0 ? 0 : (yi >= h ? h - 1 : yi);
            uint32_t po = src[(size_t)co * w + x], pi = src[(size_t)ci * w + x];
            sa += (int)((pi >> 24) & 255) - (int)((po >> 24) & 255);
            sr += (int)((pi >> 16) & 255) - (int)((po >> 16) & 255);
            sg += (int)((pi >> 8) & 255) - (int)((po >> 8) & 255);
            sb += (int)(pi & 255) - (int)(po & 255);
        }
    }
}

// Единая панель: рамка всего блока одним контуром. По бокам сплошные вертикали во всю высоту секции,
// скругление только у внешних углов (roundTop/roundBot); на шве рамки нет (её заменяет тонкая mergeSeam).
static void drawMergeBorder(Graphics& g, const Pen& pen, REAL w, REAL h, REAL rad, bool roundTop, bool roundBot) {
    REAL l = 0.5f, r = w - 0.5f, t = 0.5f, b = h - 0.5f, d = rad * 2;
    // на шве (не скруглён) вертикаль заходит за край окна - секции соседних окон перекрываются по вертикали
    REAL ytop = roundTop ? t + rad : -2.0f;
    REAL ybot = roundBot ? b - rad : h + 2.0f;
    // Боковой контур - РАСТУШЁВАННАЯ полоска (плотная у самого края, затухает внутрь), а не жёсткая линия 1px.
    // Три отдельных слоёных окна не совпадают попиксельно по ширине/позиции; у жёсткой линии это читается как зазубрина
    // на стыке, у мягкого края соседние окна сливаются и переход ровный.
    Color pc; pen.GetColor(&pc);
    REAL bw = max(2.2f, pen.GetWidth() * 2.0f);  // ширина растушёвки
    Color edge = pc, fade = withA(pc, 0);
    {
        LinearGradientBrush lg(PointF(-0.5f, 0), PointF(bw, 0), edge, fade);  // левый край: плотно у x=0, прозрачно внутрь
        Color cols[3] = {edge, edge, fade}; REAL pos[3] = {0.0f, 0.45f, 1.0f};
        lg.SetInterpolationColors(cols, pos, 3);
        g.FillRectangle(&lg, RectF(0.0f, ytop, bw, ybot - ytop));
    }
    {
        LinearGradientBrush rg(PointF(w - bw, 0), PointF(w + 0.5f, 0), fade, edge);  // правый край
        Color cols[3] = {fade, edge, edge}; REAL pos[3] = {0.0f, 0.55f, 1.0f};
        rg.SetInterpolationColors(cols, pos, 3);
        g.FillRectangle(&rg, RectF(w - bw, ytop, bw, ybot - ytop));
    }
    if (roundTop) {
        GraphicsPath tp;
        tp.AddArc(l, t, d, d, 180, 90);
        tp.AddLine(l + rad, t, r - rad, t);
        tp.AddArc(r - d, t, d, d, 270, 90);
        g.DrawPath(&pen, &tp);
    }
    if (roundBot) {
        GraphicsPath bp;
        bp.AddArc(r - d, b - d, d, d, 0, 90);
        bp.AddLine(r - rad, b, l + rad, b);
        bp.AddArc(l, b - d, d, d, 90, 90);
        g.DrawPath(&pen, &bp);
    }
}

// Единая панель: тонкая стилизованная линия-шов по верхнему краю секции (не разделитель, а визуальная полоска).
// Цвет под тему при «Тема и на оверлеях», иначе нейтральный светлый. Края затухают.
static void mergeSeam(Graphics& g, REAL w, REAL k) {
    const Pal& P = pal();
    Color c = cfg.themeOv ? withA(P.accent, 150) : (P.dark ? Color(150, 255, 255, 255) : Color(90, 0, 0, 0));
    Color ed = withA(c, 0);
    REAL y = 0.5f * k, x0 = 14 * k, x1 = w - 14 * k;
    if (x1 <= x0) return;
    RectF line(x0, y, x1 - x0, max(1.0f, 1.0f * k));
    LinearGradientBrush lg(PointF(x0 - 1, 0), PointF(x1 + 1, 0), c, c);
    Color cols[4] = {ed, c, c, ed};
    REAL pos[4] = {0.0f, 0.18f, 0.82f, 1.0f};
    lg.SetInterpolationColors(cols, pos, 4);
    g.FillRectangle(&lg, line);
}
static void paintOverlay(Graphics& g) {
    OvPal ovp;
    const Pal& P = pal();
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetPixelOffsetMode(PixelOffsetModeHalf);
    g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    g.Clear(Color(0, 0, 0, 0));

    // карточка "Стекло": градиент сверху вниз (чуть светлее сверху), мягкое свечение акцента у верхнего края
    REAL rad = X(cfg.compact ? 16 : 18);
    GraphicsPath card;
    if (cfg.mergeDock && g_merge.tIn) {  // на шве заливка до самого края окна - блок литой, без прозрачной полоски
        REAL ft = g_merge.tRoundTop ? 0.5f : 0.0f, fb = g_merge.tRoundBot ? H - 0.5f : (REAL)H;
        roundPathTB(card, 0.5f, ft, W - 1.0f, fb - ft, rad, g_merge.tRoundTop, g_merge.tRoundBot);
    } else roundPath(card, 0.5f, 0.5f, W - 1.0f, H - 1.0f, rad);
    {
        Color bc = lookColor(E_BG);
        auto mix = [](const Color& c, int d, BYTE a) {
            return Color(a, (BYTE)max(0, min(255, c.GetR() + d)), (BYTE)max(0, min(255, c.GetG() + d)), (BYTE)max(0, min(255, c.GetB() + d)));
        };
        LinearGradientBrush lg(PointF(0, 0), PointF(0, (REAL)H + 1), mix(bc, P.dark ? 9 : 4, bc.GetA()), mix(bc, P.dark ? -4 : -6, bc.GetA()));
        g.FillPath(&lg, &card);
        Region old;
        g.GetClip(&old);
        g.SetClip(&card);
        GraphicsPath gp;
        gp.AddEllipse((REAL)W * 0.08f, -(REAL)H * 0.55f, (REAL)W * 0.84f, (REAL)H * 0.9f);
        PathGradientBrush pg(&gp);
        Color ac = lookColor(E_BAR);
        Color cen(P.dark ? 46 : 28, ac.GetR(), ac.GetG(), ac.GetB()), edge(0, ac.GetR(), ac.GetG(), ac.GetB());
        pg.SetCenterColor(cen);
        INT n = 1;
        pg.SetSurroundColors(&edge, &n);
        g.FillPath(&pg, &gp);
        g.SetClip(&old);
    }
    ovThemeAur(g, &card, (REAL)W, (REAL)H);       // «Тема на оверлеях»: сияния темы
    ovSnow(g, &card, (REAL)W, (REAL)H, X(1), 11);  // новогоднее оформление: снег под цифрами

    ULONGLONG nowT = GetTickCount64();
    g_animActive = false;

    // рамка: закрепленный - тонкая подсветка, ярче сверху и гаснет книзу; открепленный - акцентная, чтобы видно режим
    if (cfg.locked) {
        Color b = lookColor(E_BORDER);
        bool custom = lookOwn(E_BORDER);
        Color top = custom ? b : (P.dark ? Color(90, 255, 255, 255) : Color(60, 0, 0, 0));
        Color bot = custom ? withA(b, (BYTE)(b.GetA() / 3)) : (P.dark ? Color(16, 255, 255, 255) : Color(20, 0, 0, 0));
        if (cfg.mergeDock && g_merge.tIn) {  // единая панель: боковой контур однотонный (без затухания в секции), чтобы линия вдоль всего блока была сплошной
            Pen pen(custom ? b : (P.dark ? Color(72, 255, 255, 255) : Color(48, 0, 0, 0)), 1.0f);
            drawMergeBorder(g, pen, (REAL)W, (REAL)H, rad, g_merge.tRoundTop, g_merge.tRoundBot);
        } else {
            LinearGradientBrush lb(PointF(0, 0), PointF(0, (REAL)H + 1), top, bot);
            Pen pen(&lb, 1.0f);
            g.DrawPath(&pen, &card);
        }
    } else {  // открепленный - рамка толще, чтобы видно режим; свой цвет рамки действует и здесь
        Pen pen(lookOwn(E_BORDER) ? lookColor(E_BORDER) : P.accent, max(1.5f, X(1.5f)));
        if (cfg.mergeDock && g_merge.tIn) drawMergeBorder(g, pen, (REAL)W, (REAL)H, rad, g_merge.tRoundTop, g_merge.tRoundBot);
        else g.DrawPath(&pen, &card);
    }
    if (cfg.mergeDock && g_merge.tIn && g_merge.tSeamTop) mergeSeam(g, (REAL)W, X(1));  // шов (если таймер не сверху стопки)
    ovIce(g, (REAL)W, rad, X(1), 7);  // новогоднее оформление: льдинки по верхнему краю

    if (cfg.compact && g_cdShow) {  // компактный вид, экран обратного отсчёта
        cdPaintBody(g, 0, nowT, true);
        wchar_t st[64];
        Color sc;
        syncStatus(st, 64, sc, true);
        if (g_look[E_STATUS].hasColor) sc = lookColor(E_STATUS);
        fillCircle(g, sc, W - X(11), X(11), X(3.5f));
        g_gearRect = {0, 0, 0, 0};
        g_frBtnRect = {0, 0, 0, 0};
        drawGoFlash(g, card, nowT);
        return;
    }
    if (cfg.compact) {
        // компактный режим: только секунды, полоса и точка статуса
        double m = fmod(clockNow(), 60.0);
        if (m < 0) m += 60.0;
        int sec = (int)m;
        int tenth = min(9, (int)((m - sec) * 10.0));
        int d = ((cfg.target - sec) % 60 + 60) % 60;
        Color secColor = animColor(g_animDig, d == 0 ? lookColor(E_GO) : (d <= 5 ? lookColor(E_WARN) : lookColor(E_DIGITS)), nowT);
        wchar_t sTen[4];
        swprintf(sTen, 4, L".%d", tenth);
        REAL tenW = textW(g, sTen, oFont[E_TENTHS]), gap = X(2);
        REAL x0 = max(X(12), (W - X(54) - (g_digCell * 2 + gap + tenW)) / 2), baseline = X(42);  // слева, справа - кольцо
        for (int i = 0; i < 2; ++i) {
            wchar_t ch[2] = {(wchar_t)(L'0' + (i == 0 ? sec / 10 : sec % 10)), 0};
            REAL cw = textW(g, ch, oFont[E_DIGITS]);
            drawTextBaseline(g, ch, oFont[E_DIGITS], secColor, x0 + i * g_digCell + (g_digCell - cw) / 2, baseline);
        }
        drawTextBaseline(g, sTen, oFont[E_TENTHS], lookColor(E_TENTHS), x0 + g_digCell * 2 + gap, baseline);
        // кольцо-прогресс минуты справа, внутри - сколько секунд до старта
        {
            Color barC = animColor(g_animBar, d <= 5 ? secColor : lookColor(E_BAR), nowT);
            REAL rr = X(15), cx = W - X(27), cy = H / 2.0f, pw = X(3);
            Pen tp(lookColor(E_TRACK), pw);
            g.DrawEllipse(&tp, cx - rr, cy - rr, rr * 2, rr * 2);
            Pen fp(barC, pw);
            fp.SetStartCap(LineCapRound);
            fp.SetEndCap(LineCapRound);
            REAL sweep = (REAL)(360.0 * m / 60.0);
            if (sweep > 1) g.DrawArc(&fp, cx - rr, cy - rr, rr * 2, rr * 2, -90.0f, sweep);
            wchar_t dn[8];
            swprintf(dn, 8, L"%d", d);
            Font df(g_ffSemi, X(10), g_semiStyle, UnitPixel);
            drawTextIn(g, dn, &df, d == 0 ? lookColor(E_GO) : lookColor(E_TENTHS), RectF(cx - rr, cy - rr, rr * 2, rr * 2), 1);
        }
        wchar_t st[64];
        Color sc;
        syncStatus(st, 64, sc, true);
        if (g_look[E_STATUS].hasColor) sc = lookColor(E_STATUS);
        fillCircle(g, sc, W - X(11), X(11), X(3.5f));
        g_gearRect = {0, 0, 0, 0};
        g_frBtnRect = {0, 0, 0, 0};
        drawGoFlash(g, card, nowT);
        return;
    }

    // Раскладка 2.1: шапка в одну строку, подсказка только когда нужна, метка старта на полосе,
    // статус синхронизации "тихий", пока все в порядке.
    wchar_t t[192];
    bool showHint = hintShown();
    REAL hy = showHint ? X(OV_HINT_H) : 0;  // сдвиг всего, что ниже подсказки

    // шапка: логотип и название
    drawLogo(g, X(11), X(8), X(20));
    expandText(lookText(E_TITLE), t, 192);
    REAL titleMax = W - X(cfg.locked ? 80 : 129);  // справа шестеренка и кнопка друзей
    drawTextFit(g, t, oFont[E_TITLE], lookColor(E_TITLE), RectF(X(37), X(10), titleMax, X(15)), 0);
    {   // версия программы - мелко справа от названия
        REAL tw = min(textW(g, t, oFont[E_TITLE]), titleMax);
        Font vf(g_ffUI, X(7.5f), FontStyleRegular, UnitPixel);
        const wchar_t* ver = appVer();
        REAL vx = X(37) + tw + X(5), vw = textW(g, ver, &vf);
        if (vx + vw < X(37) + titleMax + X(20))
            drawTextIn(g, ver, &vf, withA(lookColor(E_TITLE), 120), RectF(vx, X(11.5f), vw + X(4), X(13)), 0);
    }

    // закреплённый оверлей: кнопок нет, но о новом (заявки, сообщения, приглашения) говорит точка там, где кнопка друзей
    if (cfg.locked && !cfg.ovBtns && g_notifN > 0) {  // 13.12: красный конверт на месте кнопки друзей; новое - расходятся кольца (только когда полных кнопок нет)
        REAL gr = X(10), gcy = X(18), fcx = W - X(19) - gr * 2 - X(5);
        REAL dt = g_notifT0 ? (REAL)(GetTickCount64() - g_notifT0) / 1000.0f : 99.0f;
        if (dt < 4.0f) for (int i = 0; i < 2; ++i) {
            REAL t = fmodf(dt + i * 0.5f, 1.0f);
            if (dt + i * 0.5f > 4.0f) continue;
            REAL rr = gr * (1.0f + 0.7f * t);
            Pen rp(Color((BYTE)(170 * (1 - t)), 255, 93, 93), 2.0f * (1 - t) + 0.6f);
            g.DrawEllipse(&rp, fcx - rr, gcy - rr, rr * 2, rr * 2);
        }
        ovBadgeIcon(g, fcx, gcy, gr * 0.8f, 1, X(1));
    }
    if (cfg.locked && !cfg.ovBtns && g_updOverlay) ovBadgeIcon(g, W - X(19), X(18), X(10) * 0.8f, 0, X(1));  // 13.12: новая версия - значок загрузки на месте шестерёнки (в рейде не виден; только когда полных кнопок нет)
    // значки: в режиме перемещения - всегда; в обычном (закреплённом) оверлее - если включён тумблер «Отображать значки»
    if (!cfg.locked || cfg.ovBtns) {
        REAL gcx = W - X(19), gcy = X(18), gr = X(10);
        g_gearRect = {(LONG)(gcx - gr - X(2)), (LONG)(gcy - gr - X(2)), (LONG)(gcx + gr + X(2)), (LONG)(gcy + gr + X(2))};
        fillCircle(g, P.card, gcx, gcy, gr);
        Pen pen(P.border, 1.0f);
        g.DrawEllipse(&pen, gcx - gr, gcy - gr, gr * 2, gr * 2);
        Color gearC = g_look[E_GEAR].hasColor ? lookColor(E_GEAR) : P.text;
        drawIcon(g, 0xE713, L"⚙", oIcon, oFont[E_STATUS], gearC, RectF(gcx - gr, gcy - gr, gr * 2, gr * 2));
        if (g_updOverlay) {  // новая версия: золотая точка на шестерёнке
            REAL br = gr * 0.3f, bx = gcx + gr * 0.76f, by = gcy - gr * 0.76f;
            fillCircle(g, Color(60, 233, 185, 73), bx, by, br * 1.8f);
            fillCircle(g, Color(255, 10, 13, 18), bx, by, br + 1.5f);
            fillCircle(g, Color(255, 255, 196, 46), bx, by, br);
            fillCircle(g, Color(120, 255, 255, 255), bx - br * 0.3f, by - br * 0.3f, br * 0.35f);
        }
        // кнопка списка друзей - слева от шестеренки, такой же круг
        REAL fcx = gcx - gr * 2 - X(5);
        g_frBtnRect = {(LONG)(fcx - gr - X(2)), (LONG)(gcy - gr - X(2)), (LONG)(fcx + gr + X(2)), (LONG)(gcy + gr + X(2))};
        fillCircle(g, P.card, fcx, gcy, gr);
        g.DrawEllipse(&pen, fcx - gr, gcy - gr, gr * 2, gr * 2);
        drawFriendsIcon(g, fcx, gcy, gr * 0.62f, g_look[E_FRBTN].hasColor ? lookColor(E_FRBTN) : P.text);
        drawNotifBadge(g, P, fcx, gcy, gr);
        // кнопка «таймер / обратный отсчёт» - слева от друзей: секундомер
        REAL ccx = fcx - gr * 2 - X(5);
        g_cdBtnRect = {(LONG)(ccx - gr - X(2)), (LONG)(gcy - gr - X(2)), (LONG)(ccx + gr + X(2)), (LONG)(gcy + gr + X(2))};
        fillCircle(g, g_cdShow ? withA(P.accent, 90) : P.card, ccx, gcy, gr);
        g.DrawEllipse(&pen, ccx - gr, gcy - gr, gr * 2, gr * 2);
        {
            Color ic = g_look[E_CD_BTN].hasColor ? lookColor(E_CD_BTN) : g_look[E_FRBTN].hasColor ? lookColor(E_FRBTN) : P.text;
            Pen ip(ic, X(1.3f));
            ip.SetStartCap(LineCapRound); ip.SetEndCap(LineCapRound);
            REAL r = gr * 0.5f, cy2 = gcy + X(1);
            g.DrawEllipse(&ip, ccx - r, cy2 - r, r * 2, r * 2);
            g.DrawLine(&ip, ccx, cy2 - r - X(2.2f), ccx, cy2 - r);           // заводная головка
            g.DrawLine(&ip, ccx - X(1.8f), cy2 - r - X(2.2f), ccx + X(1.8f), cy2 - r - X(2.2f));
            g.DrawLine(&ip, ccx, cy2, ccx + r * 0.55f, cy2 - r * 0.55f);      // стрелка
        }
    } else {
        g_gearRect = {0, 0, 0, 0};
        g_frBtnRect = {0, 0, 0, 0};
        g_cdBtnRect = {0, 0, 0, 0};
    }

    // подсказка: в режиме перемещения, первые запуски и если сочетание занято
    if (showHint) {
        Color hintColor = g_look[E_HINT].hasColor ? lookColor(E_HINT) : (cfg.locked ? P.muted : P.accent);
        if (g_act[A_LOCK].vk && g_hkFailed[A_LOCK]) {
            wchar_t hk[96];
            hotkeyName(g_act[A_LOCK].mods, g_act[A_LOCK].vk, hk, 96);
            swprintf(t, 192, T(L"%ls занято! меню в трее"), hk);
            hintColor = P.bad;
        } else {
            expandText(lookText(E_HINT), t, 192);
        }
        drawTextFit(g, t, oFont[E_HINT], hintColor, RectF(X(12), X(32), W - X(24), X(12)), 0);
    }

    if (g_cdShow) {  // экран обратного отсчёта (группа или свой)
        cdPaintBody(g, hy, nowT);
        drawGoFlash(g, card, nowT);  // вспышка «GO» и в отсчёте (раньше тут не вызывалась)
        return;
    }
    // секунды
    double now = clockNow();
    double m = fmod(now, 60.0);
    if (m < 0) m += 60.0;
    int sec = (int)m;
    int tenth = (int)((m - sec) * 10.0);
    if (tenth > 9) tenth = 9;
    int d = ((cfg.target - sec) % 60 + 60) % 60;
    // секунда старта на таймере выключена - цифры обычным цветом, без предстартовой подсветки
    Color secColor = cfg.timerStart ? animColor(g_animDig, d == 0 ? lookColor(E_GO) : (d <= 5 ? lookColor(E_WARN) : lookColor(E_DIGITS)), nowT)
                                    : lookColor(E_DIGITS);

    wchar_t sTen[4];
    swprintf(sTen, 4, L".%d", tenth);
    REAL tenW = textW(g, sTen, oFont[E_TENTHS]);
    REAL gap = X(3);
    REAL total = g_digCell * 2 + gap + tenW;
    REAL x0 = (W - total) / 2;
    REAL baseline = X(80) + hy;
#ifdef SITE_SHOTS
    if (!g_shotBase) {
#endif
    if (!goFlashActive(nowT)) {  // во время вспышки «GO» обычные цифры прячем - показывается только «GO» по центру
        for (int i = 0; i < 2; ++i) {
            wchar_t ch[2] = {(wchar_t)(L'0' + (i == 0 ? sec / 10 : sec % 10)), 0};
            REAL cw = textW(g, ch, oFont[E_DIGITS]);
            drawTextBaseline(g, ch, oFont[E_DIGITS], secColor, x0 + i * g_digCell + (g_digCell - cw) / 2, baseline);
        }
        drawTextBaseline(g, sTen, oFont[E_TENTHS], lookColor(E_TENTHS), x0 + g_digCell * 2 + gap, baseline);
    }
#ifdef SITE_SHOTS
    }
#endif

    // полоса минуты с меткой секунды старта
    RectF track(X(20), X(88) + hy, W - X(40), X(4));
    fillRound(g, lookColor(E_TRACK), track, track.Height / 2);
    REAL fw = (REAL)(track.Width * (m / 60.0));
#ifdef SITE_SHOTS
    if (g_shotBase) fw = 0;
#endif
    if (fw > 0.5f) {
        RectF fill(track.X, track.Y, max(fw, track.Height), track.Height);
        Color fc = animColor(g_animBar, (cfg.timerStart && d <= 5) ? secColor : lookColor(E_BAR), nowT);
        for (int k = 3; k >= 1; --k)  // мягкое свечение под заполнением
            fillRound(g, withA(fc, (BYTE)(14 * (4 - k))), RectF(fill.X - X(k), fill.Y - X(k), fill.Width + X(2 * k), fill.Height + X(2 * k)), fill.Height / 2 + X(k));
        LinearGradientBrush fb(PointF(fill.X - 1, 0), PointF(fill.GetRight() + 1, 0), withA(fc, 150), fc);
        GraphicsPath fpth;
        roundPath(fpth, fill.X, fill.Y, fill.Width, fill.Height, fill.Height / 2);
        g.FillPath(&fb, &fpth);
    }
    if (cfg.timerStart) {  // метка секунды старта на полосе (выключается тумблером)
        REAL mx = track.X + track.Width * (cfg.target / 60.0f);
        Color mc = lookColor(E_GO);
        RectF mk(mx - X(1.5f), track.Y - X(4), X(3), track.Height + X(8));
        fillRound(g, Color(140, 0, 0, 0), RectF(mk.X - X(1), mk.Y - X(1), mk.Width + X(2), mk.Height + X(2)), X(2));
        fillRound(g, mc, mk, X(1.5f));
    }

    // нижняя строка: статус и секунда старта
    wchar_t st[128];
    Color sc;
    bool flashing = g_flash[0] && GetTickCount64() < g_flashUntil;
    bool healthy = g_synced && g_errMs <= 50;
    bool updShow = g_updOverlay && !flashing;
    if (flashing) {
        wcscpy(st, g_flash);
        sc = P.accent;
    } else if (updShow) {  // вышла новая версия - золотом, пока не обновились (в рейде не показываем)
        swprintf(st, 128, T(L"Доступна %ls"), updVerShow(g_updAvailVer, g_updBuild));
        sc = Color(255, 233, 185, 73);
        healthy = false;
    } else if (healthy) {
        swprintf(st, 128, T(L"±%ld мс"), (long)g_errMs);
        sc = g_look[E_STATUS].hasColor ? lookColor(E_STATUS) : P.go;
    } else {
        syncStatus(st, 128, sc, true);
        if (g_look[E_STATUS].hasColor) sc = lookColor(E_STATUS);
    }
    Font* sf = oFont[E_STATUS];
    REAL pillX = X(48), pillY = X(100) + hy, pillH = X(17);
    REAL tw = textW(g, st, sf);
    RectF pill(pillX, pillY, X(8) + X(6) + X(5) + tw + X(9), pillH);
    if (pill.GetRight() > W - X(10)) pill.Width = W - X(10) - pill.X;
    if (healthy && !flashing) {
        // все хорошо - только точка и цифра, без плашки
        fillCircle(g, sc, pill.X + X(5), pill.Y + pillH / 2, X(3));
        drawTextIn(g, st, sf, withA(P.muted, 230), RectF(pill.X + X(13), pill.Y, pill.Width, pillH));
        pill.Width = X(13) + tw;
    } else {
        fillRound(g, withA(sc, P.dark ? 40 : 32), pill, pillH / 2);
        fillCircle(g, sc, pill.X + X(8) + X(3), pill.Y + pillH / 2, X(3));
        drawTextIn(g, st, sf, sc, RectF(pill.X + X(19), pill.Y, pill.Width - X(19) - X(6), pillH));
    }

    if (cfg.timerStart) {  // подпись «старт» с зелёной чёрточкой - выключается тумблером
        wchar_t rs[96];
        expandText(lookText(E_START), rs, 96);
        Font* rf = oFont[E_START];
        REAL rw = textW(g, rs, rf);
        REAL right = W - X(12);
        REAL left = right - rw - (cfg.sound ? X(16) : 0);
        Color rc = g_look[E_START].hasColor ? lookColor(E_START) : P.text;
        if (left > pill.GetRight() + X(6)) {  // не рисуем поверх длинного статуса
            // зеленая черточка - та же, что метка на полосе
            fillRound(g, lookColor(E_GO), RectF(left - X(7), pillY + pillH / 2 - X(4), X(3), X(8)), X(1.5f));
            drawTextIn(g, rs, rf, rc, RectF(right - rw - X(1), pillY, rw + X(2), pillH));
            if (cfg.sound)
                drawIcon(g, 0xE767, L"♪", oIconSm, rf, withA(rc, 190), RectF(right - rw - X(16), pillY, X(14), pillH));
        }
    }
    drawGoFlash(g, card, nowT);
}

static HDC g_ovDC;
static HBITMAP g_ovDib;
static void* g_ovBits;
static int g_ovDibW, g_ovDibH;

// ---- переход таймер <-> обратный отсчёт: «Наночастицы» 0,5× (3,4 с), 1 в 1 по docs/mockups/countdown_anim.html, вариант 1.
// Оба экрана рисуются живыми в два буфера; окно рассыпается на частицы 8 px, облаком перелетает и собирается в новое, в конце блик.
// Частицы вылетают за край оверлея, поэтому рисуются в отдельном прозрачном окне с запасом по краям; сам оверлей на это время скрыт.
static const DWORD CD_ANIM_MS = 3400;
static HWND g_cdAnimWnd;
static HDC g_cdAnimDC;
static HBITMAP g_cdAnimDib;
static uint32_t* g_cdAnimBits;
static int g_cdAnimW, g_cdAnimH;
static std::vector<uint32_t> g_cdF0, g_cdF1;
static double cdRnd(double i) { double s = sin(i * 127.1 + 311.7) * 43758.5453; return s - floor(s); }
static double cdCl(double v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
// кусок src (sx,sy,cs x cs) с центром (cx,cy) в dst, поворот rot, масштаб sc, прозрачность a; буферы - PARGB
static void cdPiece(const uint32_t* src, int sw, int sh, int sx, int sy, int cs, double cx, double cy, double rot, double sc, double a) {
    if (a <= 0.004 || sc <= 0.01) return;
    double co = cos(rot), si = sin(rot), half = cs * 0.5, rad = half * sc * 1.4143 + 1;
    int x0 = max(0, (int)(cx - rad)), x1 = min(g_cdAnimW - 1, (int)(cx + rad)), y0 = max(0, (int)(cy - rad)), y1 = min(g_cdAnimH - 1, (int)(cy + rad));
    unsigned A = (unsigned)(a * 256);
    for (int y = y0; y <= y1; ++y) {
        double dy = y + 0.5 - cy;
        uint32_t* row = g_cdAnimBits + (size_t)y * g_cdAnimW;
        for (int x = x0; x <= x1; ++x) {
            double dx = x + 0.5 - cx;
            double u = (dx * co + dy * si) / sc, v = (-dx * si + dy * co) / sc;
            if (u < -half || u >= half || v < -half || v >= half) continue;
            int px = sx + (int)(u + half), py = sy + (int)(v + half);
            if (px < 0 || py < 0 || px >= sw || py >= sh) continue;
            uint32_t c = src[(size_t)py * sw + px];
            if (!c) continue;
            unsigned ca = ((c >> 24) * A) >> 8, cr = (((c >> 16) & 255) * A) >> 8, cg = (((c >> 8) & 255) * A) >> 8, cb = ((c & 255) * A) >> 8;
            uint32_t d = row[x];
            unsigned inv = 255 - ca;
            unsigned da = ca + (((d >> 24) * inv) / 255), dr = cr + ((((d >> 16) & 255) * inv) / 255), dg = cg + ((((d >> 8) & 255) * inv) / 255), db = cb + (((d & 255) * inv) / 255);
            row[x] = (min(255u, da) << 24) | (min(255u, dr) << 16) | (min(255u, dg) << 8) | min(255u, db);
        }
    }
}
static void cdRenderFace(std::vector<uint32_t>& buf, bool cd) {
    buf.assign((size_t)W * H, 0);
    bool keep = g_cdShow;
    g_cdShow = cd;
    g_cdInFrame = true;
    {
        Bitmap bmp(W, H, W * 4, PixelFormat32bppPARGB, (BYTE*)buf.data());
        Graphics g(&bmp);
        paintOverlay(g);
    }
    g_cdInFrame = false;
    g_cdShow = keep;
}
static void cdAnimEnd() {
    if (g_cdAnimWnd) { DestroyWindow(g_cdAnimWnd); g_cdAnimWnd = nullptr; }
    g_cdFadeT0 = 0;
    g_cdShow = g_cdFadeTo;
    g_cdFadeK = 1;
}
// кадр перехода; false - переход закончен (или прерван) и пора рисовать обычный оверлей
static bool cdAnimFrame() {
    if (!g_cdFadeT0) return false;
    double t = (double)(GetTickCount64() - g_cdFadeT0) / CD_ANIM_MS;
    if (t >= 1 || !g_hwnd || !IsWindowVisible(g_hwnd) || W <= 0 || H <= 0) { cdAnimEnd(); return false; }
    double k = W / 360.0;                         // масштаб превью (карточка 360 px)
    int M = (int)(170 * k) + 8;                   // запас по краям под разлет частиц
    int DW = W + 2 * M, DH = H + 2 * M;
    if (!g_cdAnimWnd) {
        static bool reg = false;
        if (!reg) {
            WNDCLASSEXW wc = {}; wc.cbSize = sizeof(wc); wc.lpfnWndProc = DefWindowProcW; wc.hInstance = g_inst; wc.lpszClassName = L"LockstepCdAnim_horr1zzon";
            RegisterClassExW(&wc); reg = true;
        }
        g_cdAnimWnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"LockstepCdAnim_horr1zzon", L"",
                                      WS_POPUP, cfg.x - M, cfg.y - M, DW, DH, nullptr, nullptr, g_inst, nullptr);
        if (!g_cdAnimWnd) { cdAnimEnd(); return false; }
        ShowWindow(g_cdAnimWnd, SW_SHOWNOACTIVATE);
    }
    HDC sdc = GetDC(nullptr);
    if (!g_cdAnimDC) g_cdAnimDC = CreateCompatibleDC(sdc);
    if (!g_cdAnimDib || g_cdAnimW != DW || g_cdAnimH != DH) {
        if (g_cdAnimDib) DeleteObject(g_cdAnimDib);
        BITMAPINFO bi = {};
        bi.bmiHeader.biSize = sizeof(bi.bmiHeader); bi.bmiHeader.biWidth = DW; bi.bmiHeader.biHeight = -DH;
        bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; bi.bmiHeader.biCompression = BI_RGB;
        g_cdAnimDib = CreateDIBSection(sdc, &bi, DIB_RGB_COLORS, (void**)&g_cdAnimBits, nullptr, 0);
        g_cdAnimW = DW; g_cdAnimH = DH;
    }
    if (!g_cdAnimDib) { ReleaseDC(nullptr, sdc); cdAnimEnd(); return false; }
    bool to = g_cdFadeTo;
    cdRenderFace(g_cdF0, !to);
    cdRenderFace(g_cdF1, to);
    memset(g_cdAnimBits, 0, (size_t)DW * DH * 4);
    int cs = max(4, (int)lround(8 * k)), nx = (W + cs - 1) / cs, ny = (H + cs - 1) / cs, kk = 0;
    for (int j = 0; j < ny; ++j)
        for (int i = 0; i < nx; ++i, ++kk) {
            double hx = M + cs * (i + 0.5), hy = M + cs * (j + 0.5);
            double a = cdCl((t - cdRnd(kk) * .2) / .4), ea = a * a * a;
            if (a < 1)
                cdPiece(g_cdF0.data(), W, H, cs * i, cs * j, cs, hx + ((cdRnd(kk + 1) - .5) * 240 * ea + 60 * ea) * k, hy + ((cdRnd(kk + 2) - .5) * 160 * ea - 40 * ea) * k,
                        ea * 3, 1 - .6 * ea, 1 - a * a);
            double b = cdCl((t - .45 - cdRnd(kk + 5) * .25) / .3), eb = 1 - (1 - b) * (1 - b) * (1 - b);
            if (b > 0)
                cdPiece(g_cdF1.data(), W, H, cs * i, cs * j, cs, hx + ((cdRnd(kk + 6) - .5) * 300 * (1 - eb) - 80 * (1 - eb)) * k,
                        hy + ((cdRnd(kk + 7) - .5) * 200 * (1 - eb) + 60 * (1 - eb)) * k, (1 - eb) * 3, .4 + .6 * eb, cdCl(b * 2));
        }
    {   // блик по металлу в конце
        double st = cdCl((t - .85) / .15);
        if (st > 0 && st < 1) {
            Bitmap bmp(DW, DH, DW * 4, PixelFormat32bppPARGB, (BYTE*)g_cdAnimBits);
            Graphics g(&bmp);
            g.SetSmoothingMode(SmoothingModeAntiAlias);
            GraphicsPath card;
            roundPath(card, M + 0.5f, M + 0.5f, W - 1.0f, H - 1.0f, X(cfg.compact ? 16 : 18));
            g.SetClip(&card);
            REAL px = (REAL)(M + (-80 + (360 + 160) * st) * k), bw = (REAL)(40 * k);
            LinearGradientBrush lg(PointF(px - bw, 0), PointF(px + bw, 0), Color(0, 220, 236, 255), Color(0, 220, 236, 255));
            Color cols[3] = {Color(0, 255, 255, 255), Color(56, 220, 236, 255), Color(0, 255, 255, 255)};
            REAL pos[3] = {0, 0.5f, 1};
            lg.SetInterpolationColors(cols, pos, 3);
            g.FillRectangle(&lg, px - bw, (REAL)M, bw * 2, (REAL)H);
        }
    }
    HGDIOBJ old = SelectObject(g_cdAnimDC, g_cdAnimDib);
    POINT dst = {cfg.x - M, cfg.y - M}, src = {0, 0};
    SIZE sz = {DW, DH};
    BLENDFUNCTION bf = {AC_SRC_OVER, 0, (BYTE)lround(cfg.opacity * 2.55 * g_fade), AC_SRC_ALPHA};
    UpdateLayeredWindow(g_cdAnimWnd, sdc, &dst, &sz, g_cdAnimDC, &src, 0, &bf, ULW_ALPHA);
    SetWindowPos(g_cdAnimWnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    SelectObject(g_cdAnimDC, old);
    ReleaseDC(nullptr, sdc);
    g_animActive = true;  // кадры подряд, пока идет
    return true;
}

static void renderOverlay() {
    if (!g_hwnd || W <= 0 || H <= 0) return;
    g_cdFadeK = 1;
    if (cdAnimFrame()) g_cdFadeK = 0;  // идет переход: частицы в своем окне, оверлей прозрачен
    HDC sdc = GetDC(nullptr);
    if (!g_ovDC) g_ovDC = CreateCompatibleDC(sdc);
    if (!g_ovDib || g_ovDibW != W || g_ovDibH != H) {
        if (g_ovDib) DeleteObject(g_ovDib);
        BITMAPINFO bi = {};
        bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
        bi.bmiHeader.biWidth = W;
        bi.bmiHeader.biHeight = -H;
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        bi.bmiHeader.biCompression = BI_RGB;
        g_ovDib = CreateDIBSection(sdc, &bi, DIB_RGB_COLORS, &g_ovBits, nullptr, 0);
        g_ovDibW = W;
        g_ovDibH = H;
    }
    if (!g_ovDib) { ReleaseDC(nullptr, sdc); return; }
    HGDIOBJ old = SelectObject(g_ovDC, g_ovDib);
    {
        Bitmap bmp(W, H, W * 4, PixelFormat32bppPARGB, (BYTE*)g_ovBits);
        Graphics g(&bmp);
        paintOverlay(g);
    }
    float mblur = cfg.mergeDock ? g_merge.tBlur : 0;  // единая панель: смаз таймера при его перестановке
    if (mblur > 0.01f) mergeVBlur(g_ovBits, W, H, (int)lround(2.5f * mblur));
    if (g_cdFadeK == 0) g_animActive = true;  // переход еще идет - следующий кадр
    POINT src = {0, 0};
    SIZE sz = {W, H};
    BYTE a = (BYTE)lround(cfg.opacity * 2.55 * g_fade * g_cdFadeK * (1.0f - 0.10f * mblur));
    if (mergeHideSection(0)) a = 2;  // единая панель: таймер рисует окно-поверхность; само окно невидимо, но ловит ввод
    if (mergeToggleActive()) a = (BYTE)lround(a * mergeToggleFade());  // перелив на момент переключения мастера
    BLENDFUNCTION bf = {AC_SRC_OVER, 0, a, AC_SRC_ALPHA};
    UpdateLayeredWindow(g_hwnd, sdc, nullptr, &sz, g_ovDC, &src, 0, &bf, ULW_ALPHA);
    SelectObject(g_ovDC, old);
    ReleaseDC(nullptr, sdc);
    g_dirty = false;
    mergeCompose();  // единая панель: пересобрать общий кадр (сам прячет поверхность, когда склейки нет)
}

// Звуки отсчета синтезируются в памяти (WAV 16 бит, 44,1 кГц) и играются асинхронно.
// 9 встроенных стилей, см. sounds_synth.h
static BYTE* g_wavTick;
static BYTE* g_wavGo;

static void buildSounds(int style, int vol) {
    PlaySoundW(nullptr, nullptr, 0);  // остановить, пока буферы не освобождены
    free(g_wavTick);
    free(g_wavGo);
    if (style < 0 || style >= snd::STYLE_COUNT) style = 0;
    g_wavTick = snd::makeWav(style, false, vol);
    g_wavGo = snd::makeWav(style, true, vol);
}

static void playTick(bool go) {
    BYTE* b = go ? g_wavGo : g_wavTick;
    if (b) PlaySoundW((LPCWSTR)b, nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
}

// Arc Raiders: процесс PioneerGame*.exe (PioneerGame-d.exe с Denuvo) или окно с заголовком "ARC Raiders"
static bool isGameOrOurWindow(HWND h) {
    if (!h) return false;
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    if (pid == GetCurrentProcessId()) return true;  // наши окна: оверлей, настройки, меню
    wchar_t title[256];
    if (GetWindowTextW(h, title, 256)) {
        CharUpperW(title);
        wchar_t cls[64] = L""; GetClassNameW(h, cls, 64);
        if (wcsstr(title, L"ARC RAIDERS") && !wcscmp(cls, L"UnrealWindow")) return true;  // браузер/папка/чат с таким заголовком - не игра
    }
    bool ok = false;
    HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (p) {
        wchar_t path[MAX_PATH];
        DWORD n = MAX_PATH;
        if (QueryFullProcessImageNameW(p, 0, path, &n)) {
            const wchar_t* f = wcsrchr(path, L'\\');
            f = f ? f + 1 : path;
            ok = _wcsnicmp(f, L"PioneerGame", 11) == 0 || _wcsicmp(f, L"ArcRaiders.exe") == 0;
        }
        CloseHandle(p);
    }
    return ok;
}

static void startFade(double to, ULONGLONG now) {
    if (g_fadeTo == to) return;
    g_fadeFrom = g_fade;
    g_fadeTo = to;
    g_fadeStart = now;
}

static void updateVisibility(ULONGLONG now) {
    bool want = !g_hidden && !g_timerHidden && !g_gameHidden && accLoggedIn();  // без входа через Steam оверлей не показывается
    if (want) {
        if (!IsWindowVisible(g_hwnd)) {
            g_fade = 0;
            g_dirty = true;
            ShowWindow(g_hwnd, SW_SHOWNOACTIVATE);
        }
        startFade(1, now);
    } else {
        startFade(0, now);
    }
    if (g_fadeStart) {
        double k = min(1.0, (double)(now - g_fadeStart) / FADE_MS);
        g_fade = g_fadeFrom + (g_fadeTo - g_fadeFrom) * k;
        if (k >= 1) {
            g_fadeStart = 0;
            g_fade = g_fadeTo;
            if (g_fade <= 0 && IsWindowVisible(g_hwnd)) ShowWindow(g_hwnd, SW_HIDE);
        }
        g_dirty = true;
    }
}

static HWND friendsPanelWnd();
static void raiseTopmost(UINT extra = 0) {
    if (g_popMenuOpen) return;  // открыто меню ПКМ - не лезть поверх него
    // таймер встает сразу ПОД список друзей поверх игры - иначе раз в секунду таймер мелькал поверх него
    HWND p = friendsPanelWnd();
    if (p) {
        SetWindowPos(p, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        SetWindowPos(g_hwnd, p, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | extra);
    } else SetWindowPos(g_hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | extra);
}

// всплывающие подсказки на оверлее (только в открепленном виде)
enum { TIP_GEAR = 1, TIP_HINT, TIP_DIGITS, TIP_BAR, TIP_STATUS, TIP_TARGET, TIP_FRIENDS, TIP_COUNT };

// подсказки в стиле приложения: темная (или светлая) карточка, свой шрифт, отступы, скругление
static HFONT g_tipFont;
static void tipTheme(HWND t, bool dark) {
    if (!t) return;
    const Pal& P = dark ? PAL_DARK : PAL_LIGHT;
    SetWindowTheme(t, L" ", L" ");  // без системного стиля - тогда работают свои цвета
    (void)P;
    // почти черная карточка в любой теме - заметно темнее окон, чтобы подсказка выделялась; кромка с оттенком акцента
    SendMessageW(t, TTM_SETTIPBKCOLOR, RGB(7, 9, 13), 0);
    SendMessageW(t, TTM_SETTIPTEXTCOLOR, RGB(236, 239, 245), 0);
    int corner = 3;  // DWMWCP_ROUNDSMALL
    DwmSetWindowAttribute(t, 33, &corner, sizeof(corner));
    COLORREF brd = RGB(52, 74, 108);
    DwmSetWindowAttribute(t, 34, &brd, sizeof(brd));
}
static HWND makeTooltip(HWND owner, bool dark) {
    HWND t = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr, WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX | TTS_NOANIMATE,
                             CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, owner, nullptr, g_inst, nullptr);
    if (!t) return nullptr;
    HDC sdc = GetDC(nullptr);
    int dpi = GetDeviceCaps(sdc, LOGPIXELSX);
    ReleaseDC(nullptr, sdc);
    if (!g_tipFont)
        g_tipFont = CreateFontW(-MulDiv(14, dpi, 96), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
                                CLEARTYPE_QUALITY, DEFAULT_PITCH, g_gdiFace);
    SendMessageW(t, WM_SETFONT, (WPARAM)g_tipFont, FALSE);
    int m = MulDiv(9, dpi, 96);
    RECT mr = {m + MulDiv(2, dpi, 96), m - MulDiv(2, dpi, 96), m + MulDiv(2, dpi, 96), m - MulDiv(2, dpi, 96)};
    SendMessageW(t, TTM_SETMARGIN, 0, (LPARAM)&mr);
    tipTheme(t, dark);
    SendMessageW(t, TTM_SETMAXTIPWIDTH, 0, MulDiv(340, dpi, 96));
    SendMessageW(t, TTM_SETDELAYTIME, TTDT_INITIAL, 250);
    SendMessageW(t, TTM_SETDELAYTIME, TTDT_AUTOPOP, 30000);
    return t;
}

static void ovTipsInit() {
    g_ovTip = makeTooltip(g_hwnd, true);  // оверлей всегда темный
    if (!g_ovTip) return;
    static const wchar_t* texts[TIP_COUNT] = {
        nullptr,
        L"Настройки: горячие клавиши, таймер, внешний вид каждого элемента.",
        HELP_ACT[A_LOCK],
        L"Текущая секунда минуты по точному времени. У всех, кто запустил Lockstep, она меняется одновременно - "
        L"независимо от задержки в Discord. Десятые доли справа помогают нажать точнее.",
        L"Прогресс текущей минуты. За 5 секунд до секунды старта полоса и цифры становятся желтыми, на ней - зелеными.",
        L"Точность синхронизации с серверами точного времени (NTP).\n"
        L"Зеленый (до 50 мс) - отлично, желтый - терпимо.\n"
        L"\"нет NTP\" - нет интернета или закрыт UDP-порт 123; тогда используются часы ПК и синхронность не гарантируется.",
        nullptr,
        L"Список друзей.",
    };
    static wchar_t targetTip[700];
    swprintf(targetTip, 700, T(L"%ls\n\nЗначок динамика - звуковой отсчет включен."), T(HELP_TARGET));
    for (int id = 1; id < TIP_COUNT; ++id) {
        TTTOOLINFOW ti = {};
        ti.cbSize = sizeof(ti);
        ti.uFlags = TTF_SUBCLASS;
        ti.hwnd = g_hwnd;
        ti.uId = id;
        ti.lpszText = (LPWSTR)(id == TIP_TARGET ? targetTip : texts[id]);
        SendMessageW(g_ovTip, TTM_ADDTOOLW, 0, (LPARAM)&ti);
    }
}

static void ovTipsRects() {
    if (!g_ovTip) return;
    RECT r[TIP_COUNT] = {};
    if (cfg.compact) {
        r[TIP_DIGITS] = {0, 0, W, H};
        for (int id = 1; id < TIP_COUNT; ++id) {
            TTTOOLINFOW ti = {};
            ti.cbSize = sizeof(ti);
            ti.hwnd = g_hwnd;
            ti.uId = id;
            ti.rect = r[id];
            SendMessageW(g_ovTip, TTM_NEWTOOLRECTW, 0, (LPARAM)&ti);
        }
        return;
    }
    int hy = hintShown() ? OV_HINT_H : 0;
    if (!cfg.locked) r[TIP_GEAR] = {W - px(32), px(6), W - px(6), px(30)};
    if (!cfg.locked) r[TIP_FRIENDS] = {W - px(57), px(6), W - px(33), px(30)};
    if (hy) r[TIP_HINT] = {px(12), px(30), W - px(10), px(45)};
    r[TIP_DIGITS] = {px(12), px(34 + hy), W - px(12), px(84 + hy)};
    r[TIP_BAR] = {px(14), px(84 + hy), W - px(12), px(96 + hy)};
    r[TIP_STATUS] = {px(44), px(97 + hy), W / 2 + px(30), H};
    r[TIP_TARGET] = {W / 2 + px(30), px(97 + hy), W, H};
    for (int id = 1; id < TIP_COUNT; ++id) {
        TTTOOLINFOW ti = {};
        ti.cbSize = sizeof(ti);
        ti.hwnd = g_hwnd;
        ti.uId = id;
        ti.rect = r[id];
        SendMessageW(g_ovTip, TTM_NEWTOOLRECTW, 0, (LPARAM)&ti);
    }
}

static void applyStyle() {
    LONG_PTR ex = GetWindowLongPtrW(g_hwnd, GWL_EXSTYLE);
    ex |= WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_TOPMOST;
    if (cfg.locked) ex |= WS_EX_TRANSPARENT | WS_EX_NOACTIVATE;  // клики проходят в игру
    else ex &= ~(LONG_PTR)(WS_EX_TRANSPARENT | WS_EX_NOACTIVATE);
    SetWindowLongPtrW(g_hwnd, GWL_EXSTYLE, ex);
    raiseTopmost(SWP_FRAMECHANGED);
    if (g_ovTip) SendMessageW(g_ovTip, TTM_ACTIVATE, cfg.locked ? FALSE : TRUE, 0);
    renderOverlay();
}

static void layout() {
    W = px(baseW());
    H = px(baseH());
    int vx = GetSystemMetrics(SM_XVIRTUALSCREEN), vy = GetSystemMetrics(SM_YVIRTUALSCREEN);
    int vw = GetSystemMetrics(SM_CXVIRTUALSCREEN), vh = GetSystemMetrics(SM_CYVIRTUALSCREEN);
    if (cfg.x == INT_MIN || cfg.y == INT_MIN) {
        cfg.x = (GetSystemMetrics(SM_CXSCREEN) - W) / 2;
        cfg.y = px(30);
    }
    if (cfg.x < vx) cfg.x = vx;
    if (cfg.y < vy) cfg.y = vy;
    if (cfg.x > vx + vw - W) cfg.x = vx + vw - W;
    if (cfg.y > vy + vh - H) cfg.y = vy + vh - H;
    SetWindowPos(g_hwnd, HWND_TOPMOST, cfg.x, cfg.y, W, H, SWP_NOACTIVATE);
    ovTipsRects();
    renderOverlay();
}

static void ovSyncPend();  // размер/видимость сменили на самом оверлее - подтянуть в открытые настройки

// Меняет масштаб, сохраняя центр по горизонтали и верхний край (без синхронизации с окном настроек - для предпросмотра)
static void setScaleCenteredRaw(int s) {
    if (s < 60) s = 60;
    if (s > 400) s = 400;
    if (s == cfg.scale) return;
    int cx = cfg.x + W / 2;
    cfg.scale = s;
    makeOverlayFonts();
    cfg.x = cx - px(baseW()) / 2;
    layout();
}
// Масштаб изменен с самого оверлея (клавиши, колесико): окно настроек должно знать новый размер,
// иначе "Применить"/"Сохранить" вернут старый
static void setScaleCentered(int s) {
    setScaleCenteredRaw(s);
    ovSyncPend();
}

static int hitEdges(POINT p) {
    if (cfg.locked) return 0;
    int z = px(7) < 6 ? 6 : px(7);
    int e = 0;
    if (p.x < z) e |= EDGE_L;
    if (p.x >= W - z) e |= EDGE_R;
    if (p.y < z) e |= EDGE_T;
    if (p.y >= H - z) e |= EDGE_B;
    return e;
}

static LPCWSTR edgeCursor(int e) {
    if (e == (EDGE_L | EDGE_T) || e == (EDGE_R | EDGE_B)) return IDC_SIZENWSE;
    if (e == (EDGE_R | EDGE_T) || e == (EDGE_L | EDGE_B)) return IDC_SIZENESW;
    if (e & (EDGE_L | EDGE_R)) return IDC_SIZEWE;
    return IDC_SIZENS;
}

// окно настроек
// Самописный интерфейс (immediate-mode): одна функция и рисует, и проверяет попадание мыши.
// Боковое меню: Клавиши | Таймер | Внешний вид | Общие.

enum { PG_KEYS, PG_TIMER, PG_LOOK, PG_GENERAL, PG_ACCOUNT, PG_SOUND, PG_COUNT };

enum {
    W_NONE = 0,
    W_TAB0 = 10,
    W_WMIN = 30, W_WCLOSE,
    W_TUTNEXT = 40, W_TUTBACK, W_TUTSKIP, W_TUTSTART, W_TUTBLOCK,
    W_LANG0 = 46, W_LANG1, W_LANG2, W_SPLASH, W_RESYNCBTN, W_UPDBTN, W_PROFILE, W_FEEDBACK, W_FRIENDS, W_TGLINK,
    W_CHIP0 = 100,
    W_HELPKEYS = 200, W_HELP0 = 201,
    W_HELPTARGET = 230, W_HELPSOUND, W_HELPAUTO, W_HELPOVERLAY, W_HELPTHEME, W_HELPELEM, W_HELPALL, W_HELPSHARE,
    W_HELPCOLOR, W_HELPTEXT, W_HELPFLASH, W_HELPGAME, W_HELPCOMPACT, W_HELPQUICK, W_HELPSNDSTYLE, W_HELPRSMOVE, W_HELPCDSEC,
    W_HELPABOUT, W_HELPLANG, W_HELPSPLASH, W_HELPSYNC, W_HELPTUT, W_HELPUPD, W_HELPPROF, W_HELPTIMERSTART,
    W_SEG0 = 300,
    W_STEPM = 310, W_STEPP,
    W_SOUND = 320, W_AUTO,
    W_SCALE = 330, W_OPAC,
    W_THEME0 = 340, W_THEME1, W_THEME2, W_THEME3,  // тема; новогоднее: окна (1), оверлеи (2); тема на оверлеях (3)
    W_DEF = 350, W_CANCEL, W_APPLY, W_SAVE,
    W_OPENDIR = 360,
    W_SNDSTYLE0 = 370,
    W_VOLUME = 380, W_TESTSND, W_FLASH, W_GAMEONLY, W_COMPACT, W_QUICKPOS, W_RSMOVE, W_FROVL, W_RSRESET, W_OVLPICK,
    W_OVLONLINE = 770, W_OVLAWAY,  // фильтры списка друзей (вне диапазона вкладки «Аккаунт» 700..759)
    W_OVLMAX_DN = 772, W_OVLMAX_UP,  // число друзей в оверлее (стрелки)
    W_CDSEC_DN = 774, W_CDSEC_UP,  // секунды обратного отсчёта (стрелки)
    W_OVBTNS = 776, W_GOCOLOR = 777,  // показывать значки на оверлее; цвет анимации GO
    W_GOCOLOR_RST = 779,  // сброс цвета анимации GO на дефолт
    W_TIMERSTART = 778,  // показывать секунду старта на оверлее таймера (метка + вспышка GO)
    W_NVOL0 = 390, W_NPLAY0 = 395,
    W_KGRP0 = 680,
    W_TBLK0 = 690,  // раскрывающиеся блоки вкладки «Оверлей» (4)
    W_MERGE = 790, W_MERGEON0 = 791, W_MERGEUP0 = 794, W_MERGEDN0 = 797,  // совмещённое прикрепление: мастер, 3 галочки, 3 «вверх», 3 «вниз»
    W_GSEARCH = 808,  // поле глобального поиска по настройкам
    W_SRES0 = 810,    // строки результатов глобального поиска (до 40)
    W_NUM0 = 600,  // число у ползунка: нажатие - ввести своё (8 штук)  // группы на вкладке «Управление» (5)  // звуки уведомлений: 4 ползунка и 4 кнопки «Послушать»
    W_EL0 = 400,
    W_BOLD = 450, W_ITALIC, W_ELSIZE, W_ELRESET, W_CCOPY, W_CPASTE, W_EYE, W_WHEEL, W_VAL, W_ALPHA,
    W_ALLFONT, W_ALLCOLOR, W_ALLSTYLE, W_COPYSTYLE, W_PASTESTYLE, W_LOOKSEC0, W_LOOKSEC1, W_LOOKSEC2, W_LOOKSEC3, W_MYSTYLES,
    W_SW0 = 500,
    W_PRE0 = 520,
    W_ACC0 = 700,  // вкладка "Аккаунт" (friends.inc): 700..759
};

enum { IDC_EDTEXT = 2001, IDC_EDHEX, IDC_CBFONT, IDC_EDKEYS, IDC_EDNUM, IDC_EDSEARCH };

struct Pending {
    UINT mods[A_COUNT], vk[A_COUNT];
    int target, sound, autostart, theme, scale, opacity;
    int soundStyle, volume, flashGo, gameOnly, compact, quickPos, rsMoveShow, timerStart;
    int lang, splash, winter, winterOv, themeOv;
    int nvol[5];  // громкость звуков уведомлений, %
};

static Pending g_pend, g_snap;     // правка в окне; g_snap - примененное состояние (для "Отмены")
// Размер и видимость меняются и на самом оверлее, пока открыты настройки. Переносим их в g_pend/g_snap,
// чтобы "Применить"/"Сохранить"/"Отмена" не откатывали их к значениям на момент открытия окна.
static void ovSyncPend() {
    if (!g_set) return;
    g_pend.scale = g_snap.scale = cfg.scale;
    g_pend.opacity = g_snap.opacity = cfg.opacity;
    InvalidateRect(g_set, nullptr, FALSE);
}
static Look g_snapLook[E_COUNT];
static int g_sDpi = 96;
static int g_page = PG_ACCOUNT;
// порядок вкладок в меню: Мой аккаунт, Внешний вид, Управление, Таймер, Общие
static const int TAB_ORDER[PG_COUNT] = {PG_ACCOUNT, PG_LOOK, PG_KEYS, PG_TIMER, PG_SOUND, PG_GENERAL};
static int tabPos(int page) {
    for (int i = 0; i < PG_COUNT; ++i)
        if (TAB_ORDER[i] == page) return i;
    return 0;
}
static int g_hover = W_NONE, g_drag = W_NONE;
static int g_cap = -1;             // какое действие сейчас "слушает" новое сочетание
static wchar_t g_capErr[200];
static wchar_t g_setMsg[160];
static bool g_setMsgBad = false;
static ULONGLONG g_setMsgUntil = 0;
static HWND g_setTip, g_edText, g_edHex, g_cbFont, g_edKeys, g_edNum, g_edSearch;  // g_edNum - ввод числа у ползунка; g_edSearch - глобальный поиск по настройкам
static int g_numSlot = -1;  // какой ползунок сейчас правится числом (-1 - никакой)  // g_edKeys - поиск на вкладке «Управление»
static void applyMergeDock();  // совмещённое закрепление: раскладывает оверлеи стопкой (определена в overlay.inc)
// выпадающий список в стиле приложения (реализация - ниже, у окна обратной связи)
struct DropCtl {
    HWND field, list;
    int count, sel;                   // sel: -1 - ничего не выбрано
    const wchar_t* (*label)(int);
    const wchar_t* placeholder;
    void (*onChange)(int);
    bool settings, onCard, fontPreview;  // settings - масштаб и палитра окна настроек; onCard - поле лежит на карточке
    REAL itemH, minListW;
    int maxVisible;
    int hot, top, alpha;
    bool hover, dragThumb;
    REAL dragOff;
    ULONGLONG closedAt, typedAt;
    wchar_t typed[32];
};
static DropCtl g_fbDrop, g_fontDrop;
static void dropSetSel(DropCtl* d, int sel, bool notify);
static void dropClose(DropCtl* d);
static HWND dropCreate(DropCtl* d, HWND parent, int x, int y, int w, int h, int id);
static const wchar_t* fontLabel(int i);
static void fontChanged(int i);
static HFONT g_ctlFont;
static HBRUSH g_ctlBrush;
static bool g_ctlLock = false;     // программно меняем текст контролов - не реагировать
static Font *sTut, *sBody, *sSemi, *sSmall, *sSmallSemi, *sCap, *sH1, *sH2, *sSub, *sKey, *sIcon, *sIconL, *sBrand, *sBrand2, *sByline;
static const int SET_W = 880, SET_H = 720;
static const int CX = 220, CWID = 640;  // контентная область

// редактор внешнего вида
static int g_selEl = E_HINT;
static int g_lookSec = 0;  // раскрытый раздел "Внешнего вида": 0 - оверлей таймера, 1 - оверлей друзей, 2 - список друзей; -1 - все свернуты
static double g_hh = 0, g_ss = 0, g_vv = 1;
static int g_aa = 255;
static Bitmap* g_wheelBmp;
static int g_wheelPx = 0;
static RectF g_rcWheel, g_rcVal, g_rcAlpha, g_rcElSize, g_rcScale, g_rcOpac, g_rcVolume, g_rcNvol[5];
static int g_demoStep = 0;
static int g_stepHold = 0;            // W_STEPM/W_STEPP, пока кнопка зажата
static ULONGLONG g_stepHoldT = 0, g_stepLast = 0;

static const ARGB PALETTE[8] = {
    0xFFFFFFFF, 0xFF0D1016, 0xFF4DA3FF, 0xFF3DDC84, 0xFFFFB020, 0xFFFF5D5D, 0xFF9B5CFF, 0xFF2DE2E6,
};

static REAL SF(REAL v) { return v * g_sDpi / 96.0f; }
static const Pal& spal() { return palWin(); }  // окно настроек: тема меняется сразу (previewVisual пишет cfg.theme)
static bool isTextEl(int e) { return e < E_TEXT_COUNT; }
// Название и подпись - фирменные, их оформление не меняется
static bool isLockedEl(int e) { return e == E_TITLE || e == E_BY; }

enum { UI_PAINT, UI_HIT, UI_TIPS };
struct UI {
    Graphics* g;
    int mode;
    POINT pt;
    int hit;
};

struct TipRec { int id; RectF r; const wchar_t* text; };
static TipRec g_tips[40];
static int g_tipCount = 0;

// цвет: HSV
static void hsvToRgb(double h, double s, double v, BYTE& r, BYTE& g, BYTE& b) {
    h = fmod(h, 360.0);
    if (h < 0) h += 360.0;
    double c = v * s, x = c * (1 - fabs(fmod(h / 60.0, 2.0) - 1)), m = v - c;
    double rr = 0, gg = 0, bb = 0;
    switch ((int)(h / 60.0)) {
    case 0: rr = c; gg = x; break;
    case 1: rr = x; gg = c; break;
    case 2: gg = c; bb = x; break;
    case 3: gg = x; bb = c; break;
    case 4: rr = x; bb = c; break;
    default: rr = c; bb = x; break;
    }
    r = (BYTE)lround((rr + m) * 255);
    g = (BYTE)lround((gg + m) * 255);
    b = (BYTE)lround((bb + m) * 255);
}

static void rgbToHsv(BYTE R, BYTE G, BYTE B, double& h, double& s, double& v) {
    double r = R / 255.0, g = G / 255.0, b = B / 255.0;
    double mx = max(r, max(g, b)), mn = min(r, min(g, b)), d = mx - mn;
    v = mx;
    s = mx > 0 ? d / mx : 0;
    if (d <= 1e-9) return;  // оттенок не определен - оставляем прежний
    if (mx == r) h = 60 * fmod((g - b) / d, 6.0);
    else if (mx == g) h = 60 * ((b - r) / d + 2);
    else h = 60 * ((r - g) / d + 4);
    if (h < 0) h += 360;
}

static ARGB hsvArgb() {
    BYTE r, g, b;
    hsvToRgb(g_hh, g_ss, g_vv, r, g, b);
    return Color::MakeARGB((BYTE)g_aa, r, g, b);
}

static void syncHsvFrom(ARGB c) {
    Color col(c);
    rgbToHsv(col.GetR(), col.GetG(), col.GetB(), g_hh, g_ss, g_vv);
    g_aa = col.GetA();
}

static void buildWheel(int size) {
    if (g_wheelBmp && g_wheelPx == size) return;
    delete g_wheelBmp;
    g_wheelBmp = new Bitmap(size, size, PixelFormat32bppPARGB);
    g_wheelPx = size;
    BitmapData bd;
    Rect rc(0, 0, size, size);
    if (g_wheelBmp->LockBits(&rc, ImageLockModeWrite, PixelFormat32bppPARGB, &bd) != Ok) return;
    double R = size / 2.0;
    for (int y = 0; y < size; ++y) {
        UINT32* row = (UINT32*)((BYTE*)bd.Scan0 + y * bd.Stride);
        for (int x = 0; x < size; ++x) {
            double dx = x + 0.5 - R, dy = y + 0.5 - R, dist = sqrt(dx * dx + dy * dy);
            double a = R - dist;  // сглаживание края
            if (a <= 0) { row[x] = 0; continue; }
            if (a > 1) a = 1;
            double h = atan2(dy, dx) * 180.0 / 3.14159265358979;
            BYTE r, g, b;
            hsvToRgb(h, min(1.0, dist / R), 1.0, r, g, b);
            BYTE A = (BYTE)lround(a * 255);
            row[x] = ((UINT32)A << 24) | ((UINT32)(r * A / 255) << 16) | ((UINT32)(g * A / 255) << 8) | (UINT32)(b * A / 255);
        }
    }
    g_wheelBmp->UnlockBits(&bd);
}

static void pushRecent(ARGB c) {
    int i = 0;
    for (; i < 8; ++i) if (g_recent[i] == c) break;
    if (i == 8) i = 7;
    for (; i > 0; --i) g_recent[i] = g_recent[i - 1];
    g_recent[0] = c;
}

// мелкие элементы интерфейса

