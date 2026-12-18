// вывести обычное (не «поверх всех») окно вперёд: если Windows не дала фокус, поднять над всеми на миг и вернуть обычный уровень
static void bringFront(HWND w) {
    if (!w) return;
    if (IsIconic(w)) ShowWindow(w, SW_RESTORE); else ShowWindow(w, SW_SHOWNORMAL);
    if (GetWindowLongPtrW(w, GWL_EXSTYLE) & WS_EX_TOPMOST) { SetForegroundWindow(w); return; }  // закреплено поверх всех - не снимать
    if (!SetForegroundWindow(w) || GetForegroundWindow() != w) {
        SetWindowPos(w, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
        SetWindowPos(w, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
        SetForegroundWindow(w);
    }
}
// ---------- стиль "Стекло": фон окон (сдержанная аврора + зерно + виньетка) и стеклянные карточки ----------
// Окно настроек (тёмная тема): «стекло на фоне сияния» - глубокий фон, синее сияние справа сверху и фиолетовое слева снизу.
// Цвета и места сияний - в AUR (подобраны в превью «Цвета окна настроек»). Кэш на 4 размера окна.
struct AuroraCfg { BYTE base[3], c1[3], c2[3]; float x1, y1, rx1, ry1, x2, y2, rx2, ry2; };
// Темы окон (12.12): фон с двумя сияниями, стекло, акцент и подписи. cfg.theme - номер темы, 0 - основная (палитра пользователя).
struct ThemeDef { const wchar_t* name; AuroraCfg a; BYTE gf, ge1, ge2; BYTE acc[3], mu[3]; bool snow; };
static const ThemeDef THEMES[] = {
    {L"Основная", {{16, 17, 19}, {9, 11, 22}, {14, 17, 26}, 0.72f, 0.08f, 600, 420, 0.08f, 0.95f, 235, 1200}, 10, 33, 11, {114, 114, 116}, {95, 100, 109}, false},
    {L"Графит-ночь", {{17, 18, 20}, {28, 31, 40}, {10, 11, 14}, 0.72f, 0.08f, 700, 480, 0.08f, 0.95f, 420, 900}, 10, 33, 11, {114, 114, 116}, {95, 100, 109}},
    {L"Сталь", {{15, 16, 18}, {34, 38, 46}, {21, 23, 28}, 0.85f, 0.00f, 760, 520, 0.00f, 1.00f, 520, 520}, 10, 33, 11, {138, 141, 148}, {102, 106, 114}},
    {L"Холодный уголь", {{13, 15, 19}, {22, 32, 58}, {10, 12, 18}, 0.72f, 0.08f, 640, 460, 0.08f, 0.95f, 235, 1200}, 10, 33, 11, {111, 118, 132}, {91, 96, 107}},
    {L"Тёплый уголь", {{18, 17, 16}, {35, 29, 23}, {13, 12, 11}, 0.72f, 0.08f, 600, 420, 0.08f, 0.95f, 235, 1200}, 10, 33, 11, {138, 129, 120}, {102, 96, 90}},
    {L"Полночь", {{11, 13, 18}, {20, 32, 58}, {26, 16, 40}, 0.72f, 0.08f, 600, 420, 0.05f, 1.00f, 460, 620}, 10, 33, 11, {122, 127, 140}, {95, 100, 109}},
    {L"Бездна", {{8, 9, 11}, {21, 23, 28}, {4, 5, 6}, 0.72f, 0.08f, 820, 560, 0.08f, 0.95f, 235, 1200}, 8, 28, 8, {114, 114, 116}, {95, 100, 109}},
    {L"Дымка", {{19, 20, 22}, {42, 44, 52}, {28, 29, 34}, 0.60f, 0.00f, 900, 380, 0.08f, 0.95f, 235, 1200}, 12, 36, 11, {124, 125, 130}, {95, 100, 109}},
    {L"Оникс", {{14, 14, 16}, {30, 30, 37}, {18, 18, 21}, 1.00f, 0.50f, 520, 900, 0.08f, 0.95f, 235, 1200}, 10, 33, 11, {154, 154, 160}, {98, 98, 106}},
    {L"Изумрудная ночь", {{11, 15, 14}, {16, 36, 29}, {10, 13, 12}, 0.72f, 0.08f, 600, 420, 0.08f, 0.95f, 235, 1200}, 10, 33, 11, {111, 122, 118}, {89, 98, 95}},
    {L"Винная ночь", {{17, 13, 15}, {38, 20, 28}, {13, 10, 12}, 0.72f, 0.08f, 600, 420, 0.08f, 0.95f, 235, 1200}, 10, 33, 11, {125, 113, 117}, {101, 91, 95}},
    {L"Индиго", {{13, 14, 20}, {28, 31, 58}, {11, 12, 18}, 0.72f, 0.08f, 600, 420, 0.20f, 1.00f, 600, 500}, 10, 33, 11, {118, 122, 144}, {92, 95, 112}},
    {L"Диагональ", {{15, 16, 19}, {27, 30, 39}, {27, 30, 39}, 1.00f, 0.00f, 620, 620, 0.00f, 1.00f, 620, 620}, 10, 33, 11, {114, 114, 116}, {95, 100, 109}},
    {L"Свет сверху", {{13, 14, 16}, {32, 35, 43}, {13, 14, 16}, 0.50f, 0.00f, 900, 300, 0.50f, 1.00f, 900, 300}, 10, 33, 11, {114, 114, 116}, {95, 100, 109}},
    {L"Туман снизу", {{14, 15, 17}, {14, 15, 17}, {29, 32, 39}, 0.50f, 0.00f, 300, 300, 0.50f, 1.00f, 1000, 420}, 10, 33, 11, {114, 114, 116}, {95, 100, 109}},
    {L"Пятно в центре", {{12, 13, 16}, {29, 32, 41}, {12, 13, 16}, 0.55f, 0.45f, 560, 460, 0.00f, 0.00f, 100, 100}, 10, 33, 11, {114, 114, 116}, {95, 100, 109}},
};
static const int THEME_N = sizeof(THEMES) / sizeof(THEMES[0]);
static int thIdx() { return cfg.theme >= 0 && cfg.theme < THEME_N ? cfg.theme : 0; }
#define AUR (THEMES[thIdx()].a)
#define GLASS_FILL (THEMES[thIdx()].gf)
#define GLASS_EDGE_TOP (THEMES[thIdx()].ge1)
#define GLASS_EDGE_BOT (THEMES[thIdx()].ge2)
static const Pal& palWin() {  // палитра окон: PAL_WIN с акцентом и подписями темы
    static Pal p[THEME_N]; static bool ready = false;
    if (!ready) {
        for (int i = 0; i < THEME_N; ++i) {
            p[i] = PAL_WIN;
            const ThemeDef& t = THEMES[i];
            p[i].accent = Color(255, t.acc[0], t.acc[1], t.acc[2]);
            p[i].muted = Color(255, t.mu[0], t.mu[1], t.mu[2]);
        }
        ready = true;
    }
    return p[thIdx()];
}  // стекло: белая дымка и рамка (0..255)
// оверлеи: при «Тема на оверлеях» - фон и подписи из темы, акцент и цвета состояний прежние (полоса, «готовься», «жми»)
static const Pal& ovPal() {
    if (!cfg.themeOv) return PAL_DARK;
    static Pal p[THEME_N]; static bool ready = false;
    if (!ready) {
        for (int i = 0; i < THEME_N; ++i) {
            p[i] = PAL_DARK;
            const ThemeDef& t = THEMES[i];
            p[i].bg = Color(255, t.a.base[0], t.a.base[1], t.a.base[2]);
            p[i].muted = Color(255, t.mu[0], t.mu[1], t.mu[2]);
        }
        ready = true;
    }
    return p[thIdx()];
}
// сияния темы внутри карточки оверлея (как фон окон, но в размер карточки)
static void ovThemeAur(Graphics& g, GraphicsPath* clip, REAL w, REAL h) {
    if (!cfg.themeOv) return;
    const AuroraCfg& A = AUR;
    Region old; g.GetClip(&old);
    if (clip) g.SetClip(clip, CombineModeIntersect);
    REAL k = max(w, h * 1.6f) / 880.0f;
    auto blob = [&](float cx, float cy, float rx, float ry, const BYTE* c) {
        GraphicsPath gp; gp.AddEllipse(w * cx - rx * k, h * cy - ry * k, rx * k * 2, ry * k * 2);
        PathGradientBrush pb(&gp); Color c0(200, c[0], c[1], c[2]), c1(0, c[0], c[1], c[2]); int n = 1;
        pb.SetCenterColor(c0); pb.SetSurroundColors(&c1, &n);
        g.FillPath(&pb, &gp);
    };
    blob(A.x1, A.y1, A.rx1, A.ry1, A.c1);
    blob(A.x2, A.y2, A.rx2, A.ry2, A.c2);
    g.SetClip(&old);
}
static void wxBg(Graphics& g, int w, int h);
struct AurCache { Bitmap* bmp; int w, h; ULONGLONG used; int th; };
static AurCache g_aur[4] = {};
static void drawAuroraBg(Graphics& g, int w, int h) {
    if (w <= 0 || h <= 0) return;
    AurCache* e = nullptr;
    for (auto& c : g_aur) if (c.bmp && c.w == w && c.h == h && c.th == thIdx()) e = &c;
    if (!e) {
        e = &g_aur[0];
        for (auto& c : g_aur) if (!c.bmp || c.used < e->used) e = &c;
        delete e->bmp;
        e->bmp = new Bitmap(w, h, PixelFormat32bppARGB); e->w = w; e->h = h; e->th = thIdx();
        BitmapData bd; Rect lr(0, 0, w, h);
        if (e->bmp->LockBits(&lr, ImageLockModeWrite, PixelFormat32bppARGB, &bd) == Ok) {
            unsigned rnd = 777;
            float k = w / 880.0f;
            const AuroraCfg& A = AUR;
            for (int y = 0; y < h; ++y) {
                DWORD* row = (DWORD*)((BYTE*)bd.Scan0 + (size_t)y * bd.Stride);
                for (int x = 0; x < w; ++x) {
                    auto blob = [&](float cx, float cy, float rx, float ry) { float dx = (x - cx) / rx, dy = (y - cy) / ry; float d = dx * dx + dy * dy; return d >= 1 ? 0.0f : (1 - d) * (1 - d); };
                    float b1 = blob(w * A.x1, h * A.y1, A.rx1 * k, A.ry1 * k), b2 = blob(w * A.x2, h * A.y2, A.rx2 * k, A.ry2 * k);
                    rnd = rnd * 1664525u + 1013904223u;
                    float gr = ((rnd >> 24) / 255.0f - 0.5f) * 3.0f;
                    float ch[3];
                    for (int i = 0; i < 3; ++i) ch[i] = A.base[i] + (A.c1[i] - A.base[i]) * b1 + (A.c2[i] - A.base[i]) * b2 + gr;
                    auto cl = [](float v) { return (DWORD)(v < 0 ? 0 : v > 255 ? 255 : v); };
                    row[x] = 0xFF000000u | (cl(ch[0]) << 16) | (cl(ch[1]) << 8) | cl(ch[2]);
                }
            }
            e->bmp->UnlockBits(&bd);
        }
    }
    e->used = GetTickCount64();
    g.DrawImage(e->bmp, 0, 0, w, h);
    wxBg(g, w, h);  // новогодняя тема: падающий снег (только в окне, которое сейчас рисуется с wxBegin)
}
// прозрачная стеклянная панель: белая дымка 5% и светлая рамка, ярче сверху
static void glassPane(Graphics& g, const RectF& r, REAL rad, BYTE fillA = GLASS_FILL, bool hot = false) {
    fillRound(g, Color(hot ? (BYTE)(fillA + 10) : fillA, 255, 255, 255), r, rad);
    GraphicsPath p;
    roundPath(p, r.X + 0.5f, r.Y + 0.5f, r.Width - 1, r.Height - 1, rad);
    LinearGradientBrush lb(PointF(0, r.Y - 1), PointF(0, r.GetBottom() + 1), Color(hot ? (BYTE)min(255, GLASS_EDGE_TOP + 26) : GLASS_EDGE_TOP, 255, 255, 255), Color(GLASS_EDGE_BOT, 255, 255, 255));
    Pen pen(&lb, 1.0f);
    g.DrawPath(&pen, &p);
}

struct BgCache { Bitmap* bmp; int w, h; bool dark; COLORREF acc, bgc; ULONGLONG used; };
static BgCache g_bgc[4] = {};
static void drawAppBg(Graphics& g, int w, int h, const Pal& P) {
    if (w <= 0 || h <= 0) return;
    if (P.dark) { drawAuroraBg(g, w, h); return; }  // тёмная тема: стекло на фоне сияния во всех окнах (оверлеи рисуются отдельно)
    COLORREF acc = RGB(P.accent.GetR(), P.accent.GetG(), P.accent.GetB()), bgc = RGB(P.bg.GetR(), P.bg.GetG(), P.bg.GetB());
    BgCache* e = nullptr;
    for (auto& c : g_bgc)
        if (c.bmp && c.w == w && c.h == h && c.dark == P.dark && c.acc == acc && c.bgc == bgc) e = &c;
    if (!e) {  // нет в кэше - строим на месте самой старой записи (окна разных размеров не мешают друг другу)
        e = &g_bgc[0];
        for (auto& c : g_bgc)
            if (!c.bmp || c.used < e->used) e = &c;
        delete e->bmp;
        e->bmp = new Bitmap(w, h, PixelFormat32bppARGB);
        e->w = w;
        e->h = h;
        e->dark = P.dark;
        e->acc = acc;
        e->bgc = bgc;
        Bitmap* bmpNew = e->bmp;
        BitmapData bd;
        Rect lr(0, 0, w, h);
        if (bmpNew->LockBits(&lr, ImageLockModeWrite, PixelFormat32bppARGB, &bd) == Ok) {
            const Color& b = P.bg;
            const Color& a = P.accent;
            unsigned rnd = 12345;
            auto blob = [](float x, float y, float cx, float cy, float rx, float ry) {
                float dx = (x - cx) / rx, dy = (y - cy) / ry;
                return expf(-(dx * dx + dy * dy));
            };
            float k1 = P.dark ? 0.10f : 0.06f, k2 = P.dark ? 0.07f : 0.04f, k3 = P.dark ? 0.04f : 0.03f;
            for (int y = 0; y < h; ++y) {
                DWORD* row = (DWORD*)((BYTE*)bd.Scan0 + (size_t)y * bd.Stride);
                for (int x = 0; x < w; ++x) {
                    float b1 = blob((float)x, (float)y, w * 0.15f, -h * 0.06f, w * 0.6f, h * 0.24f + 60);
                    float b2 = blob((float)x, (float)y, w * 0.92f, h * 0.02f, w * 0.45f, h * 0.18f + 50);
                    float b3 = blob((float)x, (float)y, w * 0.5f, h * 1.08f, w * 0.7f, h * 0.2f + 50);
                    rnd = rnd * 1664525u + 1013904223u;
                    float gr = ((rnd >> 24) / 255.0f - 0.5f) * (P.dark ? 5.0f : 4.0f);
                    float vx = (x - w / 2.0f) / (w * 0.75f), vy = (y - h / 2.0f) / (h * 0.75f);
                    float vg = vx * vx + vy * vy - 0.35f;
                    vg = vg < 0 ? 0 : vg > 1 ? 1 : vg;
                    vg *= P.dark ? -6.0f : -4.0f;
                    float r = b.GetR() + a.GetR() * (b1 * k1 + b3 * k3) + 110 * b2 * k2 + gr + vg;
                    float gg = b.GetG() + a.GetG() * (b1 * k1 + b3 * k3) + 90 * b2 * k2 + gr + vg;
                    float bb = b.GetB() + a.GetB() * (b1 * k1 + b3 * k3) + 255 * b2 * k2 + gr + vg;
                    auto cl = [](float v) { return (DWORD)(v < 0 ? 0 : v > 255 ? 255 : v); };
                    row[x] = 0xFF000000u | (cl(r) << 16) | (cl(gg) << 8) | cl(bb);
                }
            }
            bmpNew->UnlockBits(&bd);
        }
    }
    e->used = GetTickCount64();
    g.DrawImage(e->bmp, 0, 0, w, h);
}

// стеклянная карточка: полупрозрачная заливка + тонкая рамка, ярче сверху и гаснет книзу
static void glassCard(Graphics& g, const Pal& P, const RectF& r, REAL rad, BYTE alpha = 0) {
    if (P.dark) {  // тёмная тема: прозрачное стекло; почти непрозрачные (меню, всплывающие) - плотная графитовая подложка
        BYTE A = alpha ? alpha : 175;
        if (A >= 230) {
            fillRound(g, Color(250, (BYTE)min(255, AUR.base[0] + 16), (BYTE)min(255, AUR.base[1] + 16), (BYTE)min(255, AUR.base[2] + 18)), r, rad);
            glassPane(g, r, rad, 8);
        } else glassPane(g, r, rad, (BYTE)min(60, GLASS_FILL + max(0, (int)A - 150) / 6));
        return;
    }
    Color c = P.card;
    fillRound(g, Color(alpha ? alpha : (BYTE)(P.dark ? 175 : 215), c.GetR(), c.GetG(), c.GetB()), r, rad);
    GraphicsPath p;
    roundPath(p, r.X + 0.5f, r.Y + 0.5f, r.Width - 1, r.Height - 1, rad);
    LinearGradientBrush lb(PointF(0, r.Y - 1), PointF(0, r.GetBottom() + 1),
                           P.dark ? Color(46, 255, 255, 255) : Color(40, 0, 0, 0), P.dark ? Color(12, 255, 255, 255) : Color(18, 0, 0, 0));
    Pen pen(&lb, 1.0f);
    g.DrawPath(&pen, &p);
}


// --- кнопка "Карбон": общий стиль всех кнопок программы ---
// Темная карбоновая текстура, тонкая световая грань сверху, черная кромка и тень. Слева - цветная полоса-индикатор
// со свечением (цвет = смысл кнопки); при наведении (hot 0..1) полоса растекается на всю кнопку полупрозрачной заливкой.
// kind: 0 обычная (серая полоса), 1 главная (акцент), 2 опасная (красная), 3 зеленая, 4 включенная (акцент + тон), 5 неактивная
// custom - свой цвет полосы (зеленая "Сохранить", фирменные Steam/Discord...)
static Color liftC(const Color& c, int d) {
    auto f = [d](BYTE v) { int x = v + d; return (BYTE)(x < 0 ? 0 : x > 255 ? 255 : x); };
    return Color(c.GetA(), f(c.GetR()), f(c.GetG()), f(c.GetB()));
}
static const Color CARBON_TEXT(255, 236, 239, 245);  // текст на карбоне - светлый в любой теме
static Color carbonText(int kind) { return kind == 5 ? Color(255, 120, 128, 142) : CARBON_TEXT; }
static Color carbonBar(const Pal& P, int kind, Color custom) {
    if (custom.GetA()) return Color(255, custom.GetR(), custom.GetG(), custom.GetB());
    return kind == 1 || kind == 4 ? P.accent : kind == 2 ? P.bad : kind == 3 ? Color(255, 61, 220, 132) : Color(255, 142, 153, 173);
}
// плавность наведения для всех кнопок: значение тянется к цели за ~350 мс (как в превью: полоса растекается не спеша).
// Окна перерисовываются главным таймером, пока что-то движется (g_btnAnimAt).
struct BtnAnim { REAL cur, tgt; ULONGLONG t; };
static std::map<long long, BtnAnim> g_btnAnim;
static volatile ULONGLONG g_btnAnimAt = 0;
static REAL btnAnimate(const RectF& r, int kind, REAL target) {
    long long key = ((long long)((int)(r.X + r.Width / 2) >> 2) << 36) ^ ((long long)((int)(r.Y + r.Height / 2) >> 2) << 14) ^ ((long long)((int)r.Width >> 3) << 4) ^ kind;
    ULONGLONG now = GetTickCount64();
    auto it = g_btnAnim.find(key);
    if (it == g_btnAnim.end()) {
        if (g_btnAnim.size() > 600) g_btnAnim.clear();
        g_btnAnim[key] = {target, target, now};
        return target;
    }
    BtnAnim& a = it->second;
    if (a.cur == a.tgt) a.t = now;  // стояло - отсчет с этого кадра (без рывка)
    a.tgt = target;
    REAL dt = (REAL)(now - a.t) / 350.0f;
    a.t = now;
    if (a.cur < target) a.cur = min(target, a.cur + dt);
    else if (a.cur > target) a.cur = max(target, a.cur - dt);
    if (a.cur != target) g_btnAnimAt = now;
    return a.cur;
}
// Золотые кнопки окон группы, чата и друзей: мягкая золотая заливка, кромка и луч по верхнему краю при наведении.
// kind: 0 - второстепенная, 1 - основная, 2 - опасная (красная), 4 - нажата/выбрана, 6 - значок (свернуть/закрыть, серая),
// 7 - полоса во всю ширину (без скругления, кромка только сверху), 8 - тише полосы 7. Возвращает цвет текста.
// прежние золотые кнопки: только окно обновления справа внизу (уведомления оставлены как были - решение 13.12)
static Color goldBtnClassic(Graphics& g, const RectF& r, REAL rad, int kind, REAL hot, bool off = false) {
    if (r.Width < 2 || r.Height < 2) return Color(255, 233, 199, 112);
    hot = off ? 0 : btnAnimate(r, 40 + kind, hot < 0 ? 0 : hot > 1 ? 1 : hot);
    REAL e = 1 - (1 - hot) * (1 - hot) * (1 - hot);
    SmoothingMode sm = g.GetSmoothingMode();
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    auto mix = [](int a, int b, REAL t) { return (BYTE)(a + (b - a) * t); };
    if (kind == 6) {  // значок: тёмная плашка, при наведении светлее
        fillRound(g, Color(255, mix(21, 31, e), mix(26, 38, e), mix(35, 50, e)), r, rad);
        g.SetSmoothingMode(sm);
        return Color(255, mix(141, 240, e), mix(151, 244, e), mix(168, 250, e));
    }
    bool red = kind == 2, bar = kind == 7 || kind == 8;
    int cr = red ? 255 : 233, cg = red ? 93 : 185, cb = red ? 93 : 73;  // база: золото или красный
    int a0 = kind == 4 ? 56 : kind == 0 || kind == 8 ? 13 : 20, a1 = kind == 4 ? 20 : kind == 0 || kind == 8 ? 3 : 5;  // заливка сверху/снизу
    int h0 = kind == 4 ? 70 : 41, h1 = kind == 4 ? 26 : 13;
    if (off) { a0 = 8; a1 = 2; }
    REAL top0 = (REAL)mix(a0, h0, e), top1 = (REAL)mix(a1, h1, e);
    LinearGradientBrush lg(PointF(r.X, r.Y - 1), PointF(r.X, r.GetBottom() + 1), Color((BYTE)top0, cr, cg, cb), Color((BYTE)top1, cr, cg, cb));
    if (bar) g.FillRectangle(&lg, r);
    else { GraphicsPath gp; roundPath(gp, r.X, r.Y, r.Width, r.Height, rad); g.FillPath(&lg, &gp); }
    int ba = off ? 30 : kind == 4 ? 140 : kind == 0 || kind == 8 ? 46 : 71;  // кромка
    if (bar) {  // полоса: тонкая линия сверху, к краям гаснет
        LinearGradientBrush ln(PointF(r.X, 0), PointF(r.GetRight(), 0), Color(0, cr, cg, cb), Color(0, cr, cg, cb));
        Color cs[3] = {Color(0, cr, cg, cb), Color((BYTE)ba, cr, cg, cb), Color(0, cr, cg, cb)}; REAL ps[3] = {0, 0.5f, 1};
        ln.SetInterpolationColors(cs, ps, 3);
        g.FillRectangle(&ln, RectF(r.X, r.Y, r.Width, 1.0f));
    } else strokeRound(g, Color((BYTE)ba, cr, cg, cb), 1.0f, r, rad);
    if (e > 0.01f) {  // луч: из центра к краям по верхней кромке
        REAL w = r.Width * 0.8f * e, h = max(1.5f, r.Height * 0.055f);
        int lr = red ? 255 : 255, lgc = red ? 122 : 211, lb = red ? 122 : 107;
        RectF br(r.X + (r.Width - w) / 2, r.Y, w, h);
        LinearGradientBrush bb(PointF(br.X - 1, 0), PointF(br.GetRight() + 1, 0), Color(0, lr, lgc, lb), Color(0, lr, lgc, lb));
        Color cs[3] = {Color(0, lr, lgc, lb), Color(255, lr, lgc, lb), Color(0, lr, lgc, lb)}; REAL ps[3] = {0, 0.5f, 1};
        bb.SetInterpolationColors(cs, ps, 3);
        GraphicsPath cp;
        if (!bar) { roundPath(cp, r.X, r.Y, r.Width, r.Height, rad); g.SetClip(&cp); }
        g.FillRectangle(&bb, br);
        if (!bar) g.ResetClip();
    }
    g.SetSmoothingMode(sm);
    if (off) return Color(255, 74, 84, 104);
    if (red) return Color(255, 255, mix(138, 192, e), mix(138, 192, e));
    if (kind == 0 || kind == 8) return Color(255, mix(179, 255, e), mix(154, 226, e), mix(92, 160, e));
    if (kind == 4) return Color(255, 255, 226, 160);
    return Color(255, mix(233, 255, e), mix(199, 226, e), mix(112, 160, e));
}
static Color goldBtn(Graphics& g, const RectF& r, REAL rad, int kind, REAL hot, bool off = false) {
    // стиль «Плитки» (13.12): прежние золотые кнопки окон группы, чата и друзей. Графит с рамкой; 1 основная и 4 выбранная - синие;
    // 2 опасная - графит с красной рамкой и красным текстом; 6 значок; 7/8 - полоса во всю ширину (кромка только сверху)
    if (r.Width < 2 || r.Height < 2) return Color(255, 236, 239, 245);
    hot = off ? 0 : btnAnimate(r, 40 + kind, hot < 0 ? 0 : hot > 1 ? 1 : hot);
    REAL e = 1 - (1 - hot) * (1 - hot) * (1 - hot);
    SmoothingMode sm = g.GetSmoothingMode();
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    auto mix = [](int a, int b, REAL t) { return (BYTE)(a + (b - a) * t); };
    bool bar = kind == 7 || kind == 8, blue = (kind == 1 || kind == 4) && !off, red = kind == 2;
    REAL rr = bar ? 0 : max(rad, min(r.Height * 0.26f, r.Width / 2));
    GraphicsPath gp;
    if (bar) gp.AddRectangle(r); else roundPath(gp, r.X, r.Y, r.Width, r.Height, rr);
    if (kind == 6) {  // значок (свернуть/закрыть)
        SolidBrush b(Color(255, mix(28, 40, e), mix(30, 43, e), mix(36, 50, e))); g.FillPath(&b, &gp);
        Pen bp(Color(255, mix(40, 60, e), mix(43, 64, e), mix(50, 72, e)), 1.0f); g.DrawPath(&bp, &gp);
        g.SetSmoothingMode(sm);
        return Color(255, mix(150, 245, e), mix(155, 247, e), mix(166, 250, e));
    }
    if (blue) {
        if (!bar) fillRound(g, Color((BYTE)(36 + 30 * e), 59, 130, 246), RectF(r.X, r.Y + 2, r.Width, r.Height), rr);
        LinearGradientBrush b(PointF(r.X, r.Y - 1), PointF(r.GetRight(), r.GetBottom() + 1), Color(255, mix(64, 86, e), mix(136, 152, e), mix(248, 255, e)),
                              Color(255, mix(40, 54, e), mix(92, 108, e), mix(192, 214, e)));
        g.FillPath(&b, &gp);
        if (!bar) { Pen bp(Color(230, 104, 162, 255), 1.0f); g.DrawPath(&bp, &gp); }
        Pen hl(Color(64, 255, 255, 255), 1.0f); g.DrawLine(&hl, r.X + rr, r.Y + 1, r.GetRight() - rr, r.Y + 1);
        g.SetSmoothingMode(sm);
        return Color(255, 255, 255, 255);
    }
    int b0 = bar ? (kind == 8 ? 20 : 24) : 29, b1 = bar ? (kind == 8 ? 17 : 20) : 24;
    LinearGradientBrush b(PointF(0, r.Y - 1), PointF(0, r.GetBottom() + 1), off ? Color(255, 24, 25, 29) : Color(255, mix(b0, b0 + 9, e), mix(b0 + 2, b0 + 11, e), mix(b0 + 7, b0 + 17, e)),
                          off ? Color(255, 20, 21, 25) : Color(255, mix(b1, b1 + 6, e), mix(b1 + 1, b1 + 7, e), mix(b1 + 6, b1 + 13, e)));
    g.FillPath(&b, &gp);
    if (red && !off) { SolidBrush tb(Color((BYTE)(16 + 26 * e), 255, 93, 93)); g.FillPath(&tb, &gp); }
    Color edge = off ? Color(255, 34, 36, 42) : red ? Color((BYTE)(110 + 100 * e), 255, 93, 93) : Color(255, mix(40, 62, e), mix(43, 66, e), mix(50, 74, e));
    if (bar) {  // полоса: тонкая линия сверху, к краям гаснет
        LinearGradientBrush ln(PointF(r.X, 0), PointF(r.GetRight(), 0), Color(0, 120, 126, 138), Color(0, 120, 126, 138));
        Color cs[3] = {Color(0, 120, 126, 138), Color((BYTE)(70 + 60 * e), 120, 126, 138), Color(0, 120, 126, 138)}; REAL ps[3] = {0, 0.5f, 1};
        ln.SetInterpolationColors(cs, ps, 3);
        g.FillRectangle(&ln, RectF(r.X, r.Y, r.Width, 1.0f));
    } else { Pen bp(edge, 1.0f); g.DrawPath(&bp, &gp); Pen hl(Color((BYTE)(10 + 14 * e), 255, 255, 255), 1.0f); g.DrawLine(&hl, r.X + rr, r.Y + 1, r.GetRight() - rr, r.Y + 1); }
    g.SetSmoothingMode(sm);
    if (off) return Color(255, 84, 90, 102);
    if (red) return Color(255, 255, mix(130, 175, e), mix(130, 175, e));
    return Color(255, mix(222, 255, e), mix(226, 255, e), mix(234, 255, e));
}
// Единый стиль кнопок программы ("Прицел"), см. ниже.
static void premiumBtn(Graphics& g, const Pal& P, const RectF& r, REAL rad, int kind, REAL hot = 0, Color custom = Color(0, 0, 0, 0)) {
    if (r.Width < 2 || r.Height < 2) return;
    hot = hot < 0 ? 0 : hot > 1 ? 1 : hot;
    if (kind == 5) hot = 0;
    hot = btnAnimate(r, kind, hot);
    REAL e = 1 - (1 - hot) * (1 - hot) * (1 - hot);
    // сглаживание - в любом окне, откуда бы ни рисовали
    SmoothingMode smOld = g.GetSmoothingMode();
    PixelOffsetMode poOld = g.GetPixelOffsetMode();
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetPixelOffsetMode(PixelOffsetModeHalf);
    // стиль «Плитки» (12.12, вариант 04): графитовая плитка с тонкой рамкой; главная/включённая - залита синим;
    // свой цвет (custom), опасная и зелёная - графит с цветной рамкой и лёгким оттенком. При наведении светлее.
    (void)rad;
    REAL rr = min(r.Height * 0.26f, r.Width / 2);
    GraphicsPath gp; roundPath(gp, r.X, r.Y, r.Width, r.Height, rr);
    auto mixI = [](int a, int b, REAL t) { return (BYTE)(a + (b - a) * t); };
    bool blue = (kind == 1 || kind == 4) && !custom.GetA();
    if (blue) {
        fillRound(g, Color((BYTE)(40 + 30 * e), 59, 130, 246), RectF(r.X, r.Y + 2, r.Width, r.Height), rr);  // мягкое свечение снизу
        LinearGradientBrush b(PointF(r.X, r.Y - 1), PointF(r.GetRight(), r.GetBottom() + 1), Color(255, mixI(64, 86, e), mixI(136, 152, e), mixI(248, 255, e)),
                              Color(255, mixI(40, 54, e), mixI(92, 108, e), mixI(192, 214, e)));
        g.FillPath(&b, &gp);
        Pen bp(Color(230, 104, 162, 255), 1.0f); g.DrawPath(&bp, &gp);
        Pen hl(Color(64, 255, 255, 255), 1.0f); g.DrawLine(&hl, r.X + rr, r.Y + 1, r.GetRight() - rr, r.Y + 1);
    } else {
        bool off = kind == 5;
        LinearGradientBrush b(PointF(0, r.Y - 1), PointF(0, r.GetBottom() + 1), off ? Color(255, 24, 25, 29) : Color(255, mixI(30, 38, e), mixI(32, 41, e), mixI(38, 48, e)),
                              off ? Color(255, 20, 21, 25) : Color(255, mixI(25, 30, e), mixI(26, 32, e), mixI(31, 38, e)));
        g.FillPath(&b, &gp);
        Color edge = Color(255, mixI(40, 60, e), mixI(43, 64, e), mixI(50, 72, e));
        Color tintC(0, 0, 0, 0);
        if (custom.GetA()) tintC = Color(255, custom.GetR(), custom.GetG(), custom.GetB());
        else if (kind == 2) tintC = P.bad;
        else if (kind == 3) tintC = Color(255, 61, 220, 132);
        if (tintC.GetA() && !off) {
            SolidBrush tb(withA(tintC, (BYTE)(18 + 26 * e))); g.FillPath(&tb, &gp);
            edge = withA(tintC, (BYTE)(120 + 100 * e));
        }
        Pen bp(off ? Color(255, 34, 36, 42) : edge, 1.0f); g.DrawPath(&bp, &gp);
        if (!off) { Pen hl(Color((BYTE)(10 + 14 * e), 255, 255, 255), 1.0f); g.DrawLine(&hl, r.X + rr, r.Y + 1, r.GetRight() - rr, r.Y + 1); }
    }
    g.SetSmoothingMode(smOld);
    g.SetPixelOffsetMode(poOld);
}

static void drawTextIn(Graphics& g, const wchar_t* s, Font* f, const Color& c, const RectF& r, int h = 0) {
    s = T(s);
    StringFormat sf(typoFormat());
    sf.SetAlignment(h == 0 ? StringAlignmentNear : (h == 1 ? StringAlignmentCenter : StringAlignmentFar));
    sf.SetLineAlignment(StringAlignmentCenter);
    sf.SetTrimming(StringTrimmingEllipsisCharacter);
    SolidBrush b(c);
    g.DrawString(s, -1, f, r, &sf, &b);
}

// Текст с переносом по словам (для подсказок-заглушек): перенос разрешён, по центру
static void drawWrap(Graphics& g, const wchar_t* s, Font* f, const Color& c, const RectF& r, int h = 1) {
    s = T(s);
    StringFormat sf(StringFormat::GenericTypographic());
    sf.SetFormatFlags(StringFormatFlagsMeasureTrailingSpaces);  // без NoWrap - перенос по словам
    sf.SetAlignment(h == 0 ? StringAlignmentNear : (h == 1 ? StringAlignmentCenter : StringAlignmentFar));
    sf.SetLineAlignment(StringAlignmentCenter);
    sf.SetTrimming(StringTrimmingEllipsisCharacter);
    SolidBrush b(c);
    g.DrawString(s, -1, f, r, &sf, &b);
}

// Кнопки окна в стиле профиля: впритык к углу, во всю высоту бара, ховер - полная заливка (красная у закрытия).
// Размеры считаются от высоты ячейки, чтобы работало при любом масштабе окна.
static void winBtnClose(Graphics& g, const RectF& r, bool hot) {
    if (hot) { SolidBrush hb(Color(255, 196, 43, 28)); g.FillRectangle(&hb, r); }
    REAL cx = r.X + r.Width / 2, cy = r.Y + r.Height / 2, c = r.Height * 0.11f;
    Pen x(Color(255, 230, 232, 236), max(1.0f, r.Height * 0.028f));
    x.SetStartCap(LineCapRound); x.SetEndCap(LineCapRound);
    g.DrawLine(&x, cx - c, cy - c, cx + c, cy + c);
    g.DrawLine(&x, cx - c, cy + c, cx + c, cy - c);
}
static void winBtnMin(Graphics& g, const RectF& r, bool hot) {
    if (hot) { SolidBrush hb(Color(26, 255, 255, 255)); g.FillRectangle(&hb, r); }
    REAL cx = r.X + r.Width / 2, cy = r.Y + r.Height / 2, c = r.Height * 0.12f;
    Pen q(Color(255, 230, 232, 236), max(1.0f, r.Height * 0.026f));
    q.SetStartCap(LineCapRound); q.SetEndCap(LineCapRound);
    g.DrawLine(&q, cx - c, cy, cx + c, cy);
}
static void winBtnMax(Graphics& g, const RectF& r, bool hot, bool restored) {
    if (hot) { SolidBrush hb(Color(26, 255, 255, 255)); g.FillRectangle(&hb, r); }
    REAL cx = r.X + r.Width / 2, cy = r.Y + r.Height / 2, m = r.Height * 0.12f;
    Pen mp(Color(255, 230, 232, 236), max(1.0f, r.Height * 0.03f));
    if (restored) {  // уже развёрнуто - значок «вернуть» (квадрат со сдвигом)
        GraphicsPath a; roundPath(a, cx - m, cy - m + m * 0.4f, m * 2 - m * 0.4f, m * 2 - m * 0.4f, m * 0.3f);
        g.DrawPath(&mp, &a);
        g.DrawLine(&mp, cx - m + m * 0.4f, cy - m, cx + m, cy - m);
        g.DrawLine(&mp, cx + m, cy - m, cx + m, cy + m - m * 0.4f);
    } else {
        GraphicsPath a; roundPath(a, cx - m, cy - m, m * 2, m * 2, m * 0.35f);
        g.DrawPath(&mp, &a);
    }
}

// Текст по базовой линии (для цифр таймера)
static void drawTextBaseline(Graphics& g, const wchar_t* s, Font* f, const Color& c, REAL x, REAL baseline) {
    FontFamily& fam = *famOf(f);
    INT st = f->GetStyle();
    UINT16 em = fam.GetEmHeight(st);
    REAL asc = em ? f->GetSize() * fam.GetCellAscent(st) / em : f->GetSize() * 0.8f;
    SolidBrush b(c);
    g.DrawString(s, -1, f, PointF(x, baseline - asc), typoFormat(), &b);
}

static void drawIcon(Graphics& g, wchar_t glyph, const wchar_t* fallback, Font* iconFont, Font* textFont,
                     const Color& c, const RectF& r) {
    wchar_t s[2] = {glyph, 0};
    if (iconFont) drawTextIn(g, s, iconFont, c, r, 1);
    else drawTextIn(g, fallback, textFont, c, r, 1);
}

static void drawMark(Graphics& g, REAL x, REAL y, REAL size);
static void drawLogo(Graphics& g, REAL x, REAL y, REAL size) {
    if (!g_logo || size <= 0) return;
    InterpolationMode im = g.GetInterpolationMode();
    g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
    g.DrawImage(g_logo, RectF(x, y, size, size), 0, 0, (REAL)LOGO_SRC, (REAL)LOGO_SRC, UnitPixel);
    g.SetInterpolationMode(im);
}

// Фирменные полосы Lockstep: четыре диагональные "гоночные" полосы цветов таймера
// (синий - ход, зеленый - "жми", желтый - "готовься", красный - ошибка), срезающие угол под 45°.
// k - угол карточки; a и b - единичные векторы вдоль двух сторон угла внутрь карточки;
// d0 - расстояние первой полосы от угла (по сторонам), band - толщина, step - шаг между полосами.
static void drawStripes(Graphics& g, const Color* cols, PointF k, PointF a, PointF b, REAL d0, REAL band, REAL step,
                        GraphicsPath* clip) {
    GraphicsState st = g.Save();
    if (clip) {
        Region rg(clip);
        g.SetClip(&rg, CombineModeIntersect);
    }
    REAL pad = band * 2;
    for (int i = 0; i < 4; ++i) {
        if (cols[i].GetA() == 0) continue;
        REAL d = d0 + i * step * 1.41421356f;
        PointF p1(k.X + b.X * (d + pad) - a.X * pad, k.Y + b.Y * (d + pad) - a.Y * pad);
        PointF p2(k.X + a.X * (d + pad) - b.X * pad, k.Y + a.Y * (d + pad) - b.Y * pad);
        Pen pen(cols[i], band);
        pen.SetStartCap(LineCapFlat);
        pen.SetEndCap(LineCapFlat);
        g.DrawLine(&pen, p1, p2);
    }
    g.Restore(st);
}

static void loadLogo() {
    HRSRC r = FindResourceW(g_inst, MAKEINTRESOURCEW(IDR_LOGO), (LPCWSTR)RT_RCDATA);
    if (!r) return;
    HGLOBAL gl = LoadResource(g_inst, r);
    BYTE* data = gl ? (BYTE*)LockResource(gl) : nullptr;
    if (!data || SizeofResource(g_inst, r) < (DWORD)(LOGO_SRC * LOGO_SRC * 4)) return;
    g_logo = new Bitmap(LOGO_SRC, LOGO_SRC, LOGO_SRC * 4, PixelFormat32bppPARGB, data);
}

// Темные/светлые контекстные меню (недокументированный uxtheme, Windows 10 1903+; на старых - без эффекта)
static void setMenuTheme(bool dark) {
    static HMODULE ux = LoadLibraryExW(L"uxtheme.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!ux) return;
    typedef int(WINAPI * SetPAM)(int);
    typedef void(WINAPI * Flush)();
    SetPAM set = (SetPAM)(void*)GetProcAddress(ux, MAKEINTRESOURCEA(135));
    Flush fl = (Flush)(void*)GetProcAddress(ux, MAKEINTRESOURCEA(136));
    if (set) set(dark ? 2 : 3);  // 2 = ForceDark, 3 = ForceLight
    if (fl) fl();
}

// Темный/светлый заголовок окна и скругления (Windows 11; на Windows 10 - частично)
static void setWindowFrameTheme(HWND w, const Pal& P) {
    BOOL dark = P.dark ? TRUE : FALSE;
    if (FAILED(DwmSetWindowAttribute(w, 20, &dark, sizeof(dark))))  // DWMWA_USE_IMMERSIVE_DARK_MODE
        DwmSetWindowAttribute(w, 19, &dark, sizeof(dark));         // старые сборки Windows 10
    int corner = 2;                                                 // DWMWCP_ROUND
    DwmSetWindowAttribute(w, 33, &corner, sizeof(corner));
    COLORREF cap = RGB(P.bg.GetR(), P.bg.GetG(), P.bg.GetB());
    COLORREF txt = RGB(P.text.GetR(), P.text.GetG(), P.text.GetB());
    COLORREF brd = RGB(P.border.GetR(), P.border.GetG(), P.border.GetB());
    DwmSetWindowAttribute(w, 35, &cap, sizeof(cap));  // DWMWA_CAPTION_COLOR
    DwmSetWindowAttribute(w, 36, &txt, sizeof(txt));  // DWMWA_TEXT_COLOR
    DwmSetWindowAttribute(w, 34, &brd, sizeof(brd));  // DWMWA_BORDER_COLOR
}

