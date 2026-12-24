// ---------- окно "Друзья" ----------
static int g_frDpi = 96;
static REAL FS(REAL v) { return v * g_frDpi / 96.0f; }

// Переливающийся градиент - единый «фирменный» перелив для особых/новых элементов (полоса и обводка).
// Цвета бегут по горизонтали со временем; нужна перерисовка по таймеру (подсказки/оверлеи так и делают).
static void shimmerSetup(LinearGradientBrush& br, BYTE a) {
    Color cs[7] = { Color(a, 0x39, 0xd0, 0xff), Color(a, 0x5b, 0x8c, 0xff), Color(a, 0xa0, 0x6b, 0xff),
                    Color(a, 0xff, 0x6b, 0xd0), Color(a, 0xff, 0xb2, 0x4a), Color(a, 0x49, 0xe0, 0xa6), Color(a, 0x39, 0xd0, 0xff) };
    REAL pos[7] = {0.f, .17f, .34f, .5f, .67f, .84f, 1.f};
    br.SetInterpolationColors(cs, pos, 7);
    br.SetWrapMode(WrapModeTile);
    Matrix m; double t = (double)(GetTickCount64() % 2200) / 2200.0; m.Translate((REAL)(t * FS(160)), 0);
    br.SetTransform(&m);
}
// переливающаяся полоса (rad=0 - прямоугольник, иначе скруглённая)
static void shimmerBand(Graphics& g, REAL x, REAL y, REAL w, REAL h, REAL rad, BYTE a = 255) {
    Color c0(a, 0x39, 0xd0, 0xff);
    LinearGradientBrush br(PointF(x, y), PointF(x + FS(160), y), c0, c0);
    shimmerSetup(br, a);
    if (rad > 0) { GraphicsPath p; roundPath(p, x, y, w, h, rad); g.FillPath(&br, &p); }
    else g.FillRectangle(&br, x, y, w, h);
}
// переливающаяся обводка скруглённого прямоугольника
static void shimmerStroke(Graphics& g, const RectF& r, REAL rad, REAL wdt, BYTE a = 255) {
    Color c0(a, 0x39, 0xd0, 0xff);
    LinearGradientBrush br(PointF(r.X, r.Y), PointF(r.X + FS(160), r.Y), c0, c0);
    shimmerSetup(br, a);
    GraphicsPath p; roundPath(p, r.X, r.Y, r.Width, r.Height, rad);
    Pen pen(&br, wdt); g.DrawPath(&pen, &p);
}
static int FR_W = 460, FR_H = 660;  // размер окна друзей (в точках при 96 dpi), меняется мышью
static const int FR_MINW = 400, FR_MINH = 600;
static bool g_frMax = false;  // развернуто на весь экран (по высоте рабочей области)
static RECT g_frRestore = {};
static int g_frSizing = 0;    // тянем за край окна: EDGE_*
static POINT g_frSizePt;
static RECT g_frSizeRc;
static int g_frTab = 0;  // 0 друзья, 1 аккаунт
static HWND g_frEdAdd, g_frEdCode;
static bool g_frAddMode = false;  // поле сверху: false - поиск среди друзей, true - добавить по нику
static HFONT g_frFont;
static HBRUSH g_frBrush;
static int g_frHot = -1, g_frScroll = 0, g_frContentH = 0;
static REAL g_frSearchBot = 0;  // низ нативного поля поиска (чтобы подсказка значка не пряталась под него)
// плавная (инерционная) прокрутка списка друзей: цель g_frScrollTo, к ней доезжает g_frScrollF, g_frScroll = его округление
static float g_frScrollF = 0, g_frScrollTo = 0;
static ULONGLONG g_frScrollT0 = 0;
static inline void frScrollSync() { g_frScrollF = (float)g_frScroll; g_frScrollTo = (float)g_frScroll; g_frScrollT0 = 0; }
static int g_frHotAct = 0;
static std::wstring g_frHotArg;
static REAL g_frViewH = 300;
static ULONGLONG g_frConfirmAt = 0;
static std::wstring g_frConfirmId;
void grpShow();
static void dndSet(bool on);  // notify.inc
static REAL g_frUmX = 0;    // левый край меню своего ника в окне друзей
static void grpShowSettings(bool create);
static void grpJoinByCode();
enum { FA_NONE, FA_CLOSE, FA_TAB0, FA_TAB1, FA_LOGIN_STEAM, FA_LOGIN_DISCORD, FA_CANCEL, FA_ADD, FA_ACCEPT, FA_DECLINE, FA_REMOVE, FA_CANCELREQ,
       FA_SUGADD, FA_CODE, FA_LINK, FA_UNLINK, FA_LOGOUT, FA_TOGSTRIP, FA_TOGRAID, FA_TOGSAMPLES, FA_OPENSAMPLES, FA_NICK, FA_MENU, FA_SECTION, FA_PROFILE, FA_PROFBACK, FA_COPYNICK, FA_REMOVEF, FA_PLINK, FA_PLINKADD, FA_AVATAR, FA_ROW, FA_MIN, FA_MAX, FA_FAVHINT, FA_SEARCH, FA_PADD, FA_PACCEPT, FA_PCANCEL, FA_GROUP, FA_BADGE, FA_GJOIN, FA_CHAT, FA_DND, FA_UMENU, FA_DNDTIP };
enum { AD_CLOSE = 300, AD_PROF, AD_ADD, AD_ACCEPT, AD_CANCEL, AD_ROW };  // поиск игроков (profile.inc): отдельное окно и панель в окне друзей
struct FrHit { RectF r; int act; std::wstring arg; };
static std::vector<FrHit> g_frHits;
static const wchar_t* PROV[5] = {L"steam", L"discord", L"telegram", L"twitch", L"youtube"};
static const wchar_t* PROVN[5] = {L"Steam", L"Discord", L"Telegram", L"Twitch", L"YouTube"};

static int g_pnX = INT_MIN, g_pnY = INT_MIN;  // место окна "Друзья поверх игры"
static int g_pnScale = 0;  // свой размер окна друзей, % (0 - как у таймера)
static int g_pnDock = 0;   // прикреплено к таймеру: 0 нет, 1 сверху, 2 снизу, 3 слева, 4 справа
static HWND friendsPanelWnd();
static bool g_frCollapsed[7] = {};  // свернутые группы списка друзей (6 - избранные)
static std::vector<std::wstring> g_frFav;  // избранные друзья (id), в порядке добавления
static std::vector<std::wstring> g_ovlList;  // кого показывать в оверлее друзей (id); пусто - никого (18.12)
static bool ovlShown(const std::wstring& id) { for (auto& f : g_ovlList) if (f == id) return true; return false; }
static bool g_frFavHint = true;            // показывать пустую плашку "перетащите сюда"
static std::wstring g_frDragId;            // перетаскиваем друга
static bool g_frDragging = false;
static POINT g_frDragPt;
static REAL g_frDragX = 0, g_frDragY = 0;  // где сейчас курсор (клиентские)
static RectF g_frFavZone;                  // куда бросать
static int g_frPressAct = 0;               // нажали (срабатывает при отпускании над тем же местом)
static std::wstring g_frPressArg;
static void drawStar(Graphics& g, REAL x, REAL y, REAL d, const Color& c) {  // пятиконечная звезда в квадрате d
    PointF pt[10];
    REAL cx = x + d / 2, cy = y + d / 2 + d * 0.04f, ro = d / 2, ri = ro * 0.45f;
    for (int i = 0; i < 10; ++i) {
        double a = -3.14159265 / 2 + i * 3.14159265 / 5;
        REAL rr = (i & 1) ? ri : ro;
        pt[i] = PointF(cx + (REAL)cos(a) * rr, cy + (REAL)sin(a) * rr);
    }
    SolidBrush b(c);
    g.FillPolygon(&b, pt, 10);
}
static bool frIsFav(const std::wstring& id) {
    for (auto& f : g_frFav) if (f == id) return true;
    return false;
}

static void frCfgLoad() {
    g_frCfgStrip = GetPrivateProfileIntW(L"friends", L"panel", 1, g_cfgPath) ? 1 : 0;
    g_dnd = GetPrivateProfileIntW(L"friends", L"dnd", 0, g_cfgPath) != 0;
    g_pnX = (int)GetPrivateProfileIntW(L"friends", L"px", INT_MIN, g_cfgPath);
    g_pnY = (int)GetPrivateProfileIntW(L"friends", L"py", INT_MIN, g_cfgPath);
    if (g_pnY == INT_MIN) g_pnX = INT_MIN;
    g_pnScale = GetPrivateProfileIntW(L"friends", L"ps", 0, g_cfgPath);
    g_pnDock = GetPrivateProfileIntW(L"friends", L"dock", 0, g_cfgPath);
    if (g_pnDock < 0 || g_pnDock > 4) g_pnDock = 0;
    if (g_pnScale && (g_pnScale < 60 || g_pnScale > 400)) g_pnScale = 0;
    {
        int fold = GetPrivateProfileIntW(L"friends", L"fold", 0, g_cfgPath);
        for (int i = 0; i < 7; ++i) g_frCollapsed[i] = (fold >> i) & 1;
    }
    {
        wchar_t b[2048];
        GetPrivateProfileStringW(L"friends", L"fav", L"", b, 2048, g_cfgPath);
        g_frFav.clear();
        std::wstring cur;
        for (wchar_t* q = b;; ++q) {
            if (*q == L',' || !*q) { if (!cur.empty()) g_frFav.push_back(cur); cur.clear(); if (!*q) break; }
            else cur += *q;
        }
        GetPrivateProfileStringW(L"friends", L"ovl", L"", b, 2048, g_cfgPath);  // список оверлея
        g_ovlList.clear(); cur.clear();
        for (wchar_t* q = b;; ++q) {
            if (*q == L',' || !*q) { if (!cur.empty()) g_ovlList.push_back(cur); cur.clear(); if (!*q) break; }
            else cur += *q;
        }
        g_frFavHint = GetPrivateProfileIntW(L"friends", L"favhint", 1, g_cfgPath) != 0;
        int fw = GetPrivateProfileIntW(L"friends", L"fw", 460, g_cfgPath), fh = GetPrivateProfileIntW(L"friends", L"fh", 660, g_cfgPath);
        FR_W = max(FR_MINW, min(1600, fw));
        FR_H = max(FR_MINH, min(1600, fh));
    }
    g_frCfgRaid = GetPrivateProfileIntW(L"friends", L"raid", 1, g_cfgPath) ? 1 : 0;
#ifdef TEST_BUILD
    g_frCfgSamples = GetPrivateProfileIntW(L"friends", L"samples", 1, g_cfgPath) ? 1 : 0;
#else
    g_frCfgSamples = GetPrivateProfileIntW(L"friends", L"samples", 0, g_cfgPath) ? 1 : 0;
#endif
}
static void frCfgSave() {
    CreateDirectoryW(g_cfgDir, nullptr);
    WritePrivateProfileStringW(L"friends", L"raid", g_frCfgRaid ? L"1" : L"0", g_cfgPath);
    WritePrivateProfileStringW(L"friends", L"samples", g_frCfgSamples ? L"1" : L"0", g_cfgPath);
    int fold = 0;
    for (int i = 0; i < 7; ++i) fold |= g_frCollapsed[i] ? 1 << i : 0;
    wchar_t b[16];
    swprintf(b, 16, L"%d", fold);
    WritePrivateProfileStringW(L"friends", L"fold", b, g_cfgPath);
    std::wstring fv;
    for (auto& f : g_frFav) { if (!fv.empty()) fv += L","; fv += f; }
    WritePrivateProfileStringW(L"friends", L"fav", fv.c_str(), g_cfgPath);
    std::wstring ov;
    for (auto& f : g_ovlList) { if (!ov.empty()) ov += L","; ov += f; }
    WritePrivateProfileStringW(L"friends", L"ovl", ov.c_str(), g_cfgPath);
    WritePrivateProfileStringW(L"friends", L"favhint", g_frFavHint ? L"1" : L"0", g_cfgPath);
    if (!g_frMax) {
        swprintf(b, 16, L"%d", FR_W);
        WritePrivateProfileStringW(L"friends", L"fw", b, g_cfgPath);
        swprintf(b, 16, L"%d", FR_H);
        WritePrivateProfileStringW(L"friends", L"fh", b, g_cfgPath);
    }
}

static void frHit(const RectF& r, int act, const std::wstring& arg = L"") { g_frHits.push_back({r, act, arg}); }
static REAL frMeasure(const std::wstring& s, Font* f) {  // ширина текста и без окна (для мест нажатия)
    static Bitmap* bm = nullptr;
    static Graphics* mg = nullptr;
    if (!mg) { bm = new Bitmap(4, 4, PixelFormat32bppPARGB); mg = new Graphics(bm); mg->SetTextRenderingHint(TextRenderingHintClearTypeGridFit); }
    return textW(*mg, s.c_str(), f);
}
// значки после ника: место нажатия (подсказка) у каждого; возвращает занятую ширину
// значок чата: облачко с хвостиком
static void frChatIcon(Graphics& g, const RectF& r, const Color& c) {
    REAL w = FS(16), h = FS(12), x = r.X + (r.Width - w) / 2, y = r.Y + (r.Height - h) / 2 - FS(1.5f);
    Pen p(c, FS(1.4f));
    p.SetLineJoin(LineJoinRound);
    GraphicsPath gp;
    roundPath(gp, x, y, w, h, FS(4));
    g.DrawPath(&p, &gp);
    PointF t[3] = {PointF(x + FS(4), y + h - FS(0.5f)), PointF(x + FS(3), y + h + FS(4)), PointF(x + FS(8), y + h - FS(0.5f))};
    SolidBrush sb(c);
    g.FillPolygon(&sb, t, 3);
    for (int i = 0; i < 3; ++i) fillCircle(g, c, x + w / 2 - FS(4) + i * FS(4), y + h / 2, FS(1.1f));
}
// непрочитанное от друга: красная капсула с числом; пропущенное приглашение в группу - золотая
static void frChatBadge(Graphics& g, const Pal& P, const RectF& r, int n, bool inv, bool hot) {
    wchar_t s[8]; swprintf(s, 8, n > 99 ? L"99+" : L"%d", n);
    FontFamily ff(L"Segoe UI");
    Font f(&ff, FS(11), FontStyleBold, UnitPixel);
    REAL tw = textW(g, s, &f), w = max(FS(20), tw + FS(12)), h = FS(20);
    RectF b(r.X + (r.Width - w) / 2, r.Y + (r.Height - h) / 2, w, h);
    Color c = inv ? Color(255, 255, 196, 46) : P.bad;
    fillRound(g, withA(c, hot ? 70 : 40), RectF(b.X - FS(3), b.Y - FS(3), b.Width + FS(6), b.Height + FS(6)), FS(13));  // мягкое свечение
    LinearGradientBrush lg(PointF(b.X, b.Y), PointF(b.X, b.GetBottom()), c, withA(c, 210));
    GraphicsPath gp; roundPath(gp, b.X, b.Y, b.Width, b.Height, h / 2);
    g.FillPath(&lg, &gp);
    drawTextIn(g, s, &f, inv ? Color(255, 28, 20, 4) : Color(255, 255, 255, 255), b, 1);
}
static REAL frBadges(Graphics* g, const std::wstring& bd, REAL x, REAL cy, REAL sz, const std::wstring& who) {
    REAL w = 0;
    for (auto& k : bdList(bd)) {
        RectF r(x + w, cy - sz / 2, sz, sz);
        frHit(r, FA_BADGE, k + L"|" + who);
        if (g) bdDraw(*g, k, r);
        w += sz + FS(4);
    }
    return w ? w + FS(2) : 0;
}
// подсказка значка «Графит с бликом»: название - вертикальный графитовый градиент с бликом сверху, описание - тёмный фон; непрозрачность ~97%
static void bdTipDraw(Graphics& g, const std::wstring& title, const std::wstring& desc, const RectF& anchor, REAL W0, REAL belowFloor = 0, bool preferAbove = false) {
    Font ft(g_ffSemi, FS(14), g_semiStyle, UnitPixel);      // название
    Font fdd(g_ffUI, FS(12), FontStyleRegular, UnitPixel);  // описание
    const BYTE A = 247;  // ~97% непрозрачности
    const REAL padX = FS(14), rad = FS(9), tH = FS(28), dH = FS(26);
    bool hasD = !desc.empty();
    REAL tw = max(frMeasure(title, &ft), hasD ? frMeasure(desc, &fdd) : 0.0f) + padX * 2;
    tw = min(tw, max(FS(160), W0 - FS(12)));
    REAL th = hasD ? (tH + dH) : tH;
    REAL x = max(FS(6), min(W0 - tw - FS(6), anchor.X + anchor.Width / 2 - tw / 2)), y = anchor.Y - th - FS(6);
    if (preferAbove) {  // всегда над значком (в шапке), просто прижать к верху окна - чтобы не уезжало вниз и не мешало списку
        if (y < FS(4)) y = FS(4);
    } else if (y < FS(4)) {  // над значком нет места - вниз; и ниже нативного поля ввода (иначе оно перекроет подсказку)
        y = anchor.GetBottom() + FS(6);
        if (belowFloor > 0 && y < belowFloor) y = belowFloor;
    }
    if (y < FS(4)) y = FS(4);
    GraphicsState gs0 = g.Save(); g.ResetClip();  // подсказка - поверх всего: не режем её по области списка/баннера (сброс только на время подсказки)
    Color descBg(A, 0x16, 0x1a, 0x22), descTx(255, 0x9a, 0xa0, 0xac), titleTx(255, 0xe8, 0xea, 0xf0);
    Color gTop(A, 0x2a, 0x30, 0x40), gBot(A, 0x1c, 0x21, 0x29);
    { GraphicsPath sp; roundPath(sp, x, y + FS(3), tw, th, rad); SolidBrush sb(Color(90, 0, 0, 0)); g.FillPath(&sb, &sp); }  // мягкая тень
    // блок названия: градиент + блик сверху (клип по скруглённому пути)
    REAL tbH = hasD ? tH : th;
    GraphicsPath tp; roundPathTB(tp, x, y, tw, tbH, rad, true, !hasD);
    GraphicsState st = g.Save();
    g.SetClip(&tp, CombineModeReplace);
    LinearGradientBrush gr(PointF(x, y - 0.5f), PointF(x, y + tbH + 0.5f), gTop, gBot);
    g.FillRectangle(&gr, x, y, tw, tbH);
    LinearGradientBrush sh(PointF(x, y - 0.5f), PointF(x, y + tbH * 0.45f + 0.5f), Color((BYTE)(0.07f * A), 255, 255, 255), Color(0, 255, 255, 255));
    g.FillRectangle(&sh, x, y, tw, tbH * 0.45f);
    g.Restore(st);
    if (hasD) { GraphicsPath dp; roundPathTB(dp, x, y + tH, tw, dH, rad, false, true); SolidBrush db(descBg); g.FillPath(&db, &dp); }  // описание
    if (hasD) {  // мягкий переход название->описание вместо полосы (шов закрыт цветом, дырки у обводки нет)
        REAL sy = y + tH - FS(5), sh2 = FS(10);
        LinearGradientBrush seam(PointF(x, sy - 0.5f), PointF(x, sy + sh2 + 0.5f), gBot, descBg);
        g.FillRectangle(&seam, x + FS(1), sy, tw - FS(2), sh2);
    }
    shimmerStroke(g, RectF(x + FS(1), y + FS(1), tw - FS(2), th - FS(2)), rad, FS(1.3f), A);  // переливающаяся обводка (тонкая)
    drawTextFit(g, title.c_str(), &ft, titleTx, RectF(x + padX, y, tw - padX * 2, tbH), 0);
    if (hasD) drawTextFit(g, desc.c_str(), &fdd, descTx, RectF(x + padX, y + tH, tw - padX * 2, dH), 0);
    g.Restore(gs0);  // вернуть клип, который был до подсказки
}
static void frBadgeTip(Graphics& g, const Pal& P, REAL W0) {  // подсказка над значком под курсором
    if (g_frHotAct != FA_BADGE) return;
    const RectF* rp = nullptr;
    for (auto& h : g_frHits) if (h.act == FA_BADGE && h.arg == g_frHotArg) rp = &h.r;
    if (!rp) return;
    std::wstring k = g_frHotArg.substr(0, g_frHotArg.find(L'|'));
    bdTipDraw(g, bdTitle(k), bdDesc(k), *rp, W0, 0, true);  // в списке друзей - всегда над значком (в шапке), не уводим вниз
}
static void frDndTip(Graphics& g, REAL W0) {  // подсказка над значком «не беспокоить»
    if (g_frHotAct != FA_DNDTIP) return;
    const RectF* rp = nullptr;
    for (auto& h : g_frHits) if (h.act == FA_DNDTIP && h.arg == g_frHotArg) rp = &h.r;
    if (!rp) return;
    bdTipDraw(g, T(L"Не беспокоить"), L"", *rp, W0, 0, true);
}
static bool frIsHot(int act, const std::wstring& arg = L"") {
    return g_frHotAct != 0 && g_frHotAct == act && g_frHotArg == arg;
}

// маленькая кнопка; kind: 0 обычная, 1 главная, 2 опасная (текст красный)
static void frBtn(Graphics* g, const Pal& P, const RectF& r, const wchar_t* label, int act, const std::wstring& arg, int kind, Font* f,
                  bool clip = false, REAL clipTop = 0, REAL clipBot = 0) {
    if (clip && (r.Y < clipTop || r.GetBottom() > clipBot)) return;
    bool hot = frIsHot(act, arg);
    frHit(r, act, arg);
    if (!g) return;
    premiumBtn(*g, P, r, FS(9), kind == 1 ? 1 : kind == 2 ? 2 : kind == 3 ? 3 : 0, hot ? 1.0f : 0.0f);  // общий премиальный фон
    Color tc = CARBON_TEXT;
    if (!wcscmp(label, L"✕")) {  // крестик линиями: в Segoe UI этого символа может не быть
        Pen x(tc, FS(1.6f));
        x.SetStartCap(LineCapRound);
        x.SetEndCap(LineCapRound);
        REAL c = FS(4.5f), cx = r.X + r.Width / 2, cy = r.Y + r.Height / 2;
        g->DrawLine(&x, cx - c, cy - c, cx + c, cy + c);
        g->DrawLine(&x, cx - c, cy + c, cx + c, cy - c);
        return;
    }
    drawTextIn(*g, label, f, tc, r, 1);
}
static void frToggle(Graphics* g, const Pal& P, REAL x, REAL cy, bool on, int act) {
    RectF tr(x, cy - FS(10), FS(38), FS(20));
    frHit(RectF(tr.X - FS(4), tr.Y - FS(4), tr.Width + FS(8), tr.Height + FS(8)), act);
    if (!g) return;
    bool hot = frIsHot(act);
    // включен - зеленый #046A23, выключен - темно-красный #470702 (непрозрачность F6)
    fillRound(*g, on ? Color(255, 59, 130, 246) : (hot ? Color(255, 56, 59, 67) : Color(255, 42, 44, 51)), tr, FS(10));
    SolidBrush kb(on ? Color(255, 255, 255, 255) : Color(255, 128, 133, 143));
    REAL kd = FS(14), kx = on ? tr.GetRight() - FS(3) - kd : tr.X + FS(3);
    g->FillEllipse(&kb, kx, cy - kd / 2, kd, kd);
}

// цвета статусов: играет с тобой - золотой, в игре - зеленый, онлайн - синий, не в сети - серый
static const Color FR_GOLD(255, 255, 196, 46);
static Color frStColor(const Pal& P, int st, int same) {
    if (same) return P.dark ? FR_GOLD : Color(255, 214, 150, 0);
    // «в сети» - всегда синий: цвет статуса - смысл, а не тема (в палитре окон 12.12 акцент серый, и «в сети» стал серым)
    return st == 2 ? P.go : st == 1 ? (P.dark ? PAL_DARK.accent : PAL_LIGHT.accent) : withA(P.muted, 140);
}
// цвет точки/статуса с учетом бездействия (приглушенный)
static Color frRowColor(const Pal& P, const FrRow& r) {
    Color c = frStColor(P, r.st, r.same);
    return r.idle && !r.same && r.st ? withA(c, 120) : c;
}

static std::wstring frStText(const FrRow& r) {
    // формат: "в сети (подробность)" / "не в сети (был(а) ... назад)"
    // АФК: в игре / в одном рейде - "бездействует", просто в сети - "нет на месте"
    auto on = [](const wchar_t* d) {
        std::wstring s = T(L"в сети");
        if (d) s += std::wstring(L" (") + T(d) + L")";
        return s;
    };
    // в игре "в сети" не пишем - и так понятно: "в рейде · 12 мин", "в Сперанце", "играет с тобой"
    if (r.same && r.ss != 2 && !r.idle) return T(L"играет с тобой");
    // «не беспокоить» в тексте не пишем: показываем значком Zzz слева от ника (в окнах), в рейд-оверлее не показываем;
    // текст статуса остаётся по реальной активности (в сети / в рейде / играет с тобой)
    if (r.idle && r.st) return r.st == 2 || r.same ? std::wstring(T(L"бездействует")) : on(L"нет на месте");
    if (r.same) return T(L"играет с тобой");
    if (r.st == 2 && r.loc == 2 && r.rt >= 0) {  // "в рейде · 12 мин"
        wchar_t d[64];
        swprintf(d, 64, T(L"в рейде · %d мин"), r.rt);
        return d;
    }
    if (r.st == 2) return T(r.loc == 1 ? L"в Сперанце" : r.loc == 2 ? L"в рейде" : r.loc == 3 ? L"на учебном полигоне" : L"в игре");
    if (r.st == 1) return on(nullptr);
    wchar_t b[64];
    if (r.seen < 60) swprintf(b, 64, T(L"был(а) %d мин назад"), max(1, r.seen));
    else if (r.seen < 48 * 60) swprintf(b, 64, T(L"был(а) %d ч назад"), r.seen / 60);
    else swprintf(b, 64, T(L"был(а) %d дн назад"), r.seen / 1440);
    return std::wstring(T(L"не в сети")) + L" (" + b + L")";
}

// раскладка и отрисовка (g == nullptr - только области нажатия)

// ---------- список друзей: свёрнутые группы, мой статус, аватарка с тонкой рамкой ----------
static std::wstring g_frProfId;  // открытый профиль (в отдельном окне): L"me" - свой, иначе id; пусто - закрыт
static HWND g_pfWnd;            // окно профиля
static void pfShow();

static FrRow frMe() {
    FrRow me;
    me.st = g_gameOn ? 2 : 1;
    me.idle = g_idle;
    me.loc = !g_gameOn ? 0 : g_inMenu ? 1 : g_raidHash[0] ? (g_polygon ? 3 : 2) : 0;
    me.down = g_downed && g_gameOn && !g_inMenu ? 1 : 0;
    me.ss = g_dnd ? 2 : g_accSteamSt;  // «Не беспокоить» в программе - как в Steam
    if (me.loc == 2 && g_raidStartAt) me.rt = (int)((GetTickCount64() - g_raidStartAt) / 60000);
    if (me.ss == 3 || me.ss == 4) me.idle = 1;
    return me;
}

// квадратная аватарка со скруглением (как в Steam); рамка - тонкая (1 px), полупрозрачная, цвета статуса
static void frAvatar(Graphics& g, const Pal& P, const std::wstring& url, const std::wstring& nick, const RectF& r, const Color* ring, bool dim) {
    REAL rad = r.Width * 0.2f;
    drawAvatar(g, url, nick, r, rad);
    if (dim) fillRound(g, withA(P.bg, 120), r, rad);
    if (ring) {
        RectF o(r.X - 1.5f, r.Y - 1.5f, r.Width + 3, r.Height + 3);
        strokeRound(g, withA(*ring, 160), 1.0f, o, rad + 1.5f);
    }
}

// аватарка в рамке (13.12): рамки квадратные под квадратные аватарки. В картинке рамки (384x384) отверстие - квадрат
// по центру со стороной FR_HOLE ширины; аватарка чуть больше отверстия (края уходят под рамку). Рамки нет или
// не загрузилась - обычная аватарка. Возвращает true, если рамка нарисована
static const REAL FR_HOLE = 0.60f, FR_AV = 1.0f;  // 13.12: аватарка ровно по отверстию - рамка вокруг, не наезжает
static REAL frFrameSize(REAL av) { return av / (FR_HOLE * FR_AV); }
static bool frFramed(Graphics& g, const Pal& P, const std::wstring& url, const std::wstring& nick, const RectF& r, const Color* ring, bool dim, const std::wstring& fmUrl) {
    Bitmap* fb = fmUrl.empty() ? nullptr : avGet(fmUrl);
    if (!fb) { frAvatar(g, P, url, nick, r, ring, dim); return false; }
    REAL rad = r.Width * 0.08f;
    drawAvatar(g, url, nick, r, rad);
    if (dim) fillRound(g, withA(P.bg, 120), r, rad);
    REAL F = frFrameSize(r.Width), cx = r.X + r.Width / 2, cy = r.Y + r.Height / 2;
    InterpolationMode im = g.GetInterpolationMode();
    g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
    g.DrawImage(fb, RectF(cx - F / 2, cy - F / 2, F, F));
    g.SetInterpolationMode(im);
    return true;
}
// аватарка в рамке, если она есть и загружена: аватарка уменьшается (k), чтобы рамка поместилась на месте прежней аватарки
static void frAvatarFm(Graphics& g, const Pal& P, const std::wstring& url, const std::wstring& nick, const RectF& r, const Color* ring, bool dim, const std::wstring& fmCode, REAL k) {
    std::wstring u = fmUrlOf(fmCode);
    if (u.empty() || !avGet(u)) { frAvatar(g, P, url, nick, r, ring, dim); return; }
    REAL s = r.Width * k;
    frFramed(g, P, url, nick, RectF(r.X + (r.Width - s) / 2, r.Y + (r.Height - s) / 2, s, s), nullptr, dim, u);
}

// ---------- профиль (свой и друга) ----------
struct ProfLink { std::wstring p, name, url; };
struct ProfData {
    bool loaded = false;
    std::wstring id, nick, av, err;
    double created = 0, since = 0;
    bool me = false;
    std::vector<ProfLink> links;
    int raids = 0, raidMin = 0, sperMin = 0, together = -1, togetherMin = 0;
    int week[7] = {};
    int rel = 3;  // 3 - друг (или свой), 0 - не друг, 1 - я отправил запрос, 2 - он мне
    bool blk = false;  // я его заблокировал
    // из Steam: страна, во что играет сейчас, часы в ARC Raiders (arcOk: 1 есть, -1 скрыто, 2 нет игры, 0 еще не загружено)
    bool stLinked = false;
    std::wstring cc, loc, game, gid;  // loc - место как в профиле Steam: "Astana, Kazakhstan"
    int arcOk = 0, arcMin = 0, arc2w = 0;  // arcOk: -2 Steam не ответил, -3 на сервере нет ключа Steam API
    double arcLast = 0;
    std::wstring about;                 // "О себе"
    double stCreated = 0, lastTogether = 0;
    int level = -1;                     // уровень Steam (-1 - неизвестен)
    bool bansOk = false;
    int vac = 0, gban = 0, banDays = 0, comm = 0;
    struct Bd { std::wstring k; double at = 0; };
    std::vector<Bd> badges;              // значки (выдает админ)
    std::wstring bn, bnUrl;              // баннер шапки (код и картинка)
    std::wstring bds;                    // значки у ника: "ручной,авто"
    // 13.12: фон профиля, приватность, напарники, друзья, комментарии
    std::wstring pbg, pbgUrl;
    std::wstring fm, fmUrl;             // рамка аватара (выдаёт админ)
    int pv[5] = {1, 1, 1, 0, 1};        // fr, ac, mt, cm, cw (кто пишет комментарии): 0 все, 1 друзья, 2 никто (только свой профиль)
    bool hid[4] = {};                    // блок скрыт приватностью
    struct Pm { std::wstring id, nick, av, bd; int n = 0, st = 0; double seen = 0; };
    std::vector<Pm> mates, fr;
    int frN = 0;
    struct Cm { long long id = 0; std::wstring frm, nick, av, t; double at = 0; bool del = false; };
    std::vector<Cm> cm;
    int cmN = 0;
    bool cmCan = false, cmLoaded = false;
};
static ProfData g_pf;
static float g_pfHover[8] = {};  // анимация наведения на привязки (0..1)

static ProfData frParseProfile(int code, const std::string& out) {
    JV j;
    ProfData d;
    d.loaded = true;
    if (code == 200 && jParseUtf8(out, j)) {
        d.id = j[L"id"].str();
        d.nick = j[L"nick"].str();
        d.av = j[L"av"].str();
        d.created = j[L"created"].n;
        d.since = j[L"since"].n;
        d.me = j[L"me"].num() != 0;
        if (j[L"rel"].t) d.rel = j[L"rel"].num();
        d.blk = j[L"blk"].num() == 1;
        if (j[L"steam"].t) {
            const JV& sj = j[L"steam"];
            d.stLinked = true;
            d.cc = sj[L"cc"].str();
            d.loc = sj[L"loc"].str();
            d.game = sj[L"game"].str();
            d.gid = sj[L"gid"].str();
            d.arcOk = sj[L"arcOk"].num();
            d.arcMin = sj[L"arcMin"].num();
            d.arc2w = sj[L"arc2w"].num();
            d.arcLast = sj[L"arcLast"].n;
            d.stCreated = sj[L"created"].n;
            if (sj[L"level"].t) d.level = sj[L"level"].num();
            const JV& bj = sj[L"bans"];
            if (bj.t == 5 || bj[L"vac"].t) {
                d.bansOk = true;
                d.vac = bj[L"vac"].num();
                d.gban = bj[L"game"].num();
                d.banDays = bj[L"days"].num();
                d.comm = bj[L"comm"].num();
            }
        }
        d.about = j[L"about"].str();
        d.bn = j[L"bn"].str();
        d.bnUrl = j[L"bnUrl"].str();
        d.bds = j[L"bds"].str();
        d.pbg = j[L"pbg"].str();
        d.pbgUrl = j[L"pbgUrl"].str();
        d.fm = j[L"fm"].str();
        d.fmUrl = j[L"fmUrl"].str();
        static const wchar_t* pk[5] = {L"fr", L"ac", L"mt", L"cm", L"cw"};
        for (int i = 0; i < 5; ++i) {
            if (j[L"pv"][pk[i]].t) d.pv[i] = j[L"pv"][pk[i]].num();
            if (i < 4) d.hid[i] = j[L"hid"][pk[i]].num() != 0;
        }
        for (auto& x : j[L"mates"].a) { ProfData::Pm m; m.id = x[L"id"].str(); m.nick = x[L"nick"].str(); m.av = x[L"av"].str(); m.n = x[L"n"].num(); d.mates.push_back(m); }
        for (auto& x : j[L"fr"].a) { ProfData::Pm m; m.id = x[L"id"].str(); m.nick = x[L"nick"].str(); m.av = x[L"av"].str(); m.st = x[L"st"].num(); m.seen = x[L"seen"].n; m.bd = x[L"bd"].str(); d.fr.push_back(m); }
        d.frN = j[L"frN"].num();
        d.cmLoaded = j[L"cm"].t != 0;
        for (auto& x : j[L"cm"].a) { ProfData::Cm c; c.id = (long long)x[L"id"].n; c.frm = x[L"frm"].str(); c.nick = x[L"nick"].str(); c.av = x[L"av"].str(); c.t = x[L"t"].str(); c.at = x[L"at"].n; c.del = x[L"del"].num() != 0; d.cm.push_back(c); }
        d.cmN = j[L"cmN"].num();
        d.cmCan = j[L"cmCan"].num() != 0;
        d.lastTogether = j[L"lastTogether"].n;
        for (auto& x : j[L"links"].a) d.links.push_back({x[L"p"].str(), x[L"name"].str(), x[L"url"].str()});
        for (auto& x : j[L"badges"].a) if (bdKnown(x[L"k"].str())) d.badges.push_back({x[L"k"].str(), x[L"at"].n});
        d.raids = j[L"raids"].num();
        d.raidMin = j[L"raidMin"].num();
        d.sperMin = j[L"sperMin"].num();
        if (j[L"together"].t) d.together = j[L"together"].num();
        d.togetherMin = j[L"togetherMin"].num();
        auto& w = j[L"week"].a;
        for (int i = 0; i < 7 && i < (int)w.size(); ++i) d.week[i] = w[i].num();
    } else if (jParseUtf8(out, j) && j[L"err"].t == 3) d.err = srvT(j[L"err"].str());
    else d.err = T(L"Не удалось загрузить профиль");
    return d;
}

// картинки профиля в очередь загрузки (под accLock): баннер, фон, аватарки напарников, друзей, комментаторов
static void pfWantImages(const ProfData& d) {
    auto add = [](const std::wstring& u) { if (!u.empty() && g_avExtra.size() < 120) g_avExtra.push_back(u); };
    add(d.bnUrl); add(d.pbgUrl); add(d.fmUrl);
    for (auto& m : d.mates) add(m.av);
    for (auto& m : d.fr) add(m.av);
    for (auto& c : d.cm) add(c.av);
}
// перечитать открытый профиль без сброса (после комментария, правки)
static void pfReload() {
    std::wstring sid = g_frProfId == L"me" ? L"" : g_frProfId;
    accPushLoad([sid]() {
        std::string out;
        int code = apiCall(L"POST", L"/a/profile", "{\"id\":\"" + u8(sid) + "\"}", &out);
        ProfData d = frParseProfile(code, out);
        accLock();
        if (d.err.empty() && ((g_frProfId == L"me" && sid.empty()) || g_frProfId == sid)) g_pf = d;
        pfWantImages(d);
        accUnlock();
        avFetchMissing();
        accNotify();
    });
}
// история переходов в окне профиля, как в браузере: страница = id, место прокрутки и данные (назад - сразу, затем обновление)
static int g_pfScroll = 0, g_pfContentH = 0;
static std::map<std::wstring, std::pair<ULONGLONG, ProfData>> g_miniCache;
struct PfNav { std::wstring id; int scroll = 0; ProfData d; };
static std::vector<PfNav> g_pfBack, g_pfFwd;
static ULONGLONG g_pfUpAt = 0; static int g_pfUpFrom = 0;  // подъём наверх после «назад/вперёд»
static int g_pfNavScroll = -1;  // прокрутка, которую вернуть, когда данные загрузятся
static void frOpenProfile(const std::wstring& id) {
    if (!g_pfWnd) { g_pfBack.clear(); g_pfFwd.clear(); }
    else if (!g_frProfId.empty() && g_frProfId != id) {
        PfNav n; n.id = g_frProfId; n.scroll = g_pfScroll;
        accLock(); n.d = g_pf; accUnlock();
        g_pfBack.push_back(n);
        if (g_pfBack.size() > 30) g_pfBack.erase(g_pfBack.begin());
        g_pfFwd.clear();
    }
    g_pfNavScroll = -1;
    pfShow();
    g_frProfId = id;
    g_frScroll = 0;
    frScrollSync();
    accLock();
    g_pf = ProfData();
    {   // 13.12: есть свежие данные мини-профиля (наводили на друга) - показываем сразу, полные догружаются
        auto mc = g_miniCache.find(id == L"me" ? g_accId : id);
        if (mc != g_miniCache.end() && mc->second.second.loaded && mc->second.second.err.empty()) g_pf = mc->second.second;
    }
    accUnlock();
    std::wstring sid = id == L"me" ? L"" : id;
    accPushLoad([sid]() {
        // 16.12: сбой связи или сервера - ещё попытка через 1,5 с; уже показанный профиль ошибкой не затираем
        // (было: профиль становился пустым - без статистики, значков и комментариев, - а текст ошибки уходил в самый низ)
        std::string out;
        int code = 0;
        ProfData d;
        for (int a = 0; a < 2; ++a) {
            out.clear();
            code = apiCall(L"POST", L"/a/profile", "{\"id\":\"" + u8(sid) + "\"}", &out);
            d = frParseProfile(code, out);
            if (d.err.empty() || (code >= 400 && code < 500)) break;
            Sleep(1500);
        }
        accLock();
        if ((g_frProfId == L"me" && sid.empty()) || g_frProfId == sid) {
            bool have = g_pf.loaded && g_pf.err.empty() && !g_pf.nick.empty();
            if (d.err.empty() || !have) g_pf = d;
            else { accUnlock(); accSetMsg(d.err.c_str(), true); accLock(); }
        }
        pfWantImages(d);
        accUnlock();
        avFetchMissing();  // баннер, фон и аватарки - сразу, не ждём следующего сигнала
        accNotify();
    });
}

// свой профиль открыт: перечитать без мигания (после выдачи/забора награды, смены баннера)
static void pfReloadMe() {
    accPushLoad([]() {
        std::string out;
        int code = apiCall(L"POST", L"/a/profile", "{\"id\":\"\"}", &out);
        ProfData d = frParseProfile(code, out);
        accLock();
        if (g_frProfId == L"me" && d.err.empty()) g_pf = d;
        pfWantImages(d);
        accUnlock();
        avFetchMissing();
        accNotify();
    });
}

// мини-профиль при наведении на аватарку: данные профиля кэшируются на минуту
static std::wstring g_miniId;
static RectF g_miniR;
static bool g_frMovePress = false;  // нажали на пустое место окна друзей, ждём сдвига мыши
static POINT g_frMovePt;
static int g_frPrefetchN = 0;  // сколько мини-профилей предзагружено с открытия окна
// prefetch: тихая предзагрузка (видимые друзья при открытии окна) - в конец очереди; наведение - в начало.
// Старые данные показываются, пока идёт обновление (не мигает «…»); обновляются раз в 2 мин
static void frMiniFetch(const std::wstring& id, bool prefetch = false) {
    accLock();
    auto it = g_miniCache.find(id);
    bool have = it != g_miniCache.end();
    bool need = !have || GetTickCount64() - it->second.first > 120000;
    if (need) { if (have) it->second.first = GetTickCount64(); else g_miniCache[id] = {GetTickCount64(), ProfData()}; }  // метка «грузится»: не дёргать сервер на каждое движение мыши
    accUnlock();
    if (!need) return;
    miPush([id]() {
        std::string out;
        int code = apiCall(L"POST", L"/a/profile", "{\"id\":\"" + u8(id) + "\"}", &out);
        ProfData d = frParseProfile(code, out);
        accLock();
        auto it2 = g_miniCache.find(id);
        if (d.loaded || it2 == g_miniCache.end() || !it2->second.second.loaded) g_miniCache[id] = {GetTickCount64(), d};  // ошибка сети - старое не стираем
        if (!d.bnUrl.empty()) g_avExtra.push_back(bnThumb(d.bnUrl, 3));
        if (!d.fmUrl.empty()) g_avExtra.push_back(d.fmUrl);
        accUnlock();
        accNotify();  // данные - сразу, баннер следом
        if (!d.bnUrl.empty()) { avFetchMissing(); accNotify(); }
    }, !prefetch);
}

static std::wstring frDate(double ms) {
    if (ms <= 0) return L"";
    static const wchar_t* mon[12] = {L"января", L"февраля", L"марта", L"апреля", L"мая", L"июня", L"июля", L"августа", L"сентября", L"октября", L"ноября", L"декабря"};
    static const wchar_t* monEn[12] = {L"January", L"February", L"March", L"April", L"May", L"June", L"July", L"August", L"September", L"October", L"November", L"December"};
    ULONGLONG ft = (ULONGLONG)(ms + 5 * 3600000.0) * 10000ULL + 116444736000000000ULL;  // время Астаны
    FILETIME f = {(DWORD)ft, (DWORD)(ft >> 32)};
    SYSTEMTIME st;
    FileTimeToSystemTime(&f, &st);
    wchar_t b[64];
    static const wchar_t* monDe[12] = {L"Januar", L"Februar", L"März", L"April", L"Mai", L"Juni", L"Juli", L"August", L"September", L"Oktober", L"November", L"Dezember"};
    if (g_lang == 2) swprintf(b, 64, L"%d. %ls %d", st.wDay, monDe[st.wMonth - 1], st.wYear);
    else if (g_lang == 1) swprintf(b, 64, L"%ls %d, %d", monEn[st.wMonth - 1], st.wDay, st.wYear);
    else swprintf(b, 64, L"%d %ls %d", st.wDay, mon[st.wMonth - 1], st.wYear);
    return b;
}

static std::wstring frHours(int min) {
    wchar_t b[32];
    if (min < 60) swprintf(b, 32, T(L"%d мин"), min);
    else swprintf(b, 32, T(L"%d ч"), min / 60);
    return b;
}

// значок привязки: скругленный квадрат цвета сервиса с буквой (настоящие логотипы - когда будут файлы из брендбуков)
// логотипы сервисов (из ресурсов 10-14, PNG с прозрачностью)
static Bitmap* brandLogo(const std::wstring& p) {
    static const wchar_t* ids[5] = {L"steam", L"discord", L"telegram", L"twitch", L"youtube"};
    static Bitmap* cache[5] = {};
    static bool tried[5] = {};
    for (int i = 0; i < 5; ++i) {
        if (p != ids[i]) continue;
        if (!tried[i]) {
            tried[i] = true;
            HRSRC r = FindResourceW(g_inst, MAKEINTRESOURCEW(10 + i), (LPCWSTR)RT_RCDATA);
            HGLOBAL gl = r ? LoadResource(g_inst, r) : nullptr;
            if (gl) {
                IStream* st = SHCreateMemStream((const BYTE*)LockResource(gl), SizeofResource(g_inst, r));
                if (st) {
                    Bitmap* b = Bitmap::FromStream(st);
                    st->Release();
                    if (b && b->GetLastStatus() == Ok) {  // копия - поток больше не нужен
                        Bitmap* c = new Bitmap(b->GetWidth(), b->GetHeight(), PixelFormat32bppPARGB);
                        { Graphics cg(c); cg.DrawImage(b, 0, 0, b->GetWidth(), b->GetHeight()); }
                        cache[i] = c;
                    }
                    delete b;
                }
            }
        }
        return cache[i];
    }
    return nullptr;
}
static Color brandColor(const std::wstring& p) {
    if (p == L"steam") return Color(255, 30, 110, 170);
    if (p == L"discord") return Color(255, 88, 101, 242);
    if (p == L"twitch") return Color(255, 145, 70, 255);
    if (p == L"youtube") return Color(255, 255, 0, 0);
    if (p == L"telegram") return Color(255, 42, 171, 238);
    return Color(255, 120, 130, 150);
}
// логотип в стиле программы: привязан - цветной, нет - серый и приглушенный; наведение - чуть растет и светится цветом сервиса
static void drawBrand(Graphics& g, const std::wstring& p, const RectF& r, float hov, bool on) {
    REAL grow = r.Width * 0.12f * hov;
    RectF rr(r.X - grow / 2, r.Y - grow / 2, r.Width + grow, r.Height + grow);
    if (hov > 0.01f) {  // мягкое свечение
        GraphicsPath gp;
        RectF gr(rr.X - rr.Width * 0.45f, rr.Y - rr.Height * 0.45f, rr.Width * 1.9f, rr.Height * 1.9f);
        gp.AddEllipse(gr);
        PathGradientBrush pb(&gp);
        Color bc = brandColor(p);
        Color mid((BYTE)(110 * hov), bc.GetR(), bc.GetG(), bc.GetB());
        pb.SetCenterColor(mid);
        Color edge(0, bc.GetR(), bc.GetG(), bc.GetB());
        int n = 1;
        pb.SetSurroundColors(&edge, &n);
        g.FillPath(&pb, &gp);
    }
    Bitmap* b = brandLogo(p);
    if (!b) return;
    InterpolationMode im = g.GetInterpolationMode();
    g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
    if (on) {
        g.DrawImage(b, rr);
    } else {
        REAL a = 0.45f + 0.35f * hov;
        ColorMatrix cm = {{{0.30f, 0.30f, 0.30f, 0, 0}, {0.59f, 0.59f, 0.59f, 0, 0}, {0.11f, 0.11f, 0.11f, 0, 0}, {0, 0, 0, a, 0}, {0, 0, 0, 0, 1}}};
        ImageAttributes ia;
        ia.SetColorMatrix(&cm);
        g.DrawImage(b, rr, 0, 0, (REAL)b->GetWidth(), (REAL)b->GetHeight(), UnitPixel, &ia);
    }
    g.SetInterpolationMode(im);
}
static void frLinkBadge(Graphics& g, const std::wstring& p, const RectF& r, float hov, bool on) {
    RectF rr(r.X - r.Width * 0.1f, r.Y - r.Height * 0.1f, r.Width * 1.2f, r.Height * 1.2f);
    drawBrand(g, p, rr, hov, on);
}

static void frSendCancel(const std::wstring& id);
static void frCancelBtn(Graphics& g, const Pal& P, const RectF& r, bool hot, Font* f);
static void frDrawMini(Graphics& g, const Pal& P, const std::vector<FrRow>& fr, REAL W0);
static void frFriendMenu(const std::wstring& id, HWND owner = nullptr);
static void frRemoveFriend(const std::wstring& id, const std::wstring& nick);
static void frBlockUser(HWND owner, const std::wstring& id, const std::wstring& nick, bool block);
static void showReportDialog(HWND owner, const std::wstring& id, const std::wstring& nick);

// панель «Добавить друга»: список друзей переворачивается (как «Пригласить друзей» в окне группы) и становится поиском игроков
struct Pal;
static void adPaintList(Graphics* g, const Pal& P, REAL left, REAL W, REAL listTop, REAL listBot, REAL sbX, const std::wstring& q);
static void adSearchNow();
static void adPanelWheel(int d);
static ULONGLONG g_frAddT = 0;  // когда начался переворот
static const ULONGLONG FR_FLIP_MS = 560;
static double frAddPhase() {  // 0 - друзья, 1 - поиск игроков
    double t = g_frAddT ? (double)(GetTickCount64() - g_frAddT) / FR_FLIP_MS : 1.0;
    if (t < 1.0) g_btnAnimAt = GetTickCount64();  // пока крутится - окно перерисовывается
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    double e = t < 0.5 ? 4 * t * t * t : 1 - pow(-2 * t + 2, 3) / 2;
    return g_frAddMode ? e : 1 - e;
}
static void frAddToggle(bool open) {
    if (open == g_frAddMode) return;
    double ph = frAddPhase();
    g_frAddMode = open;
    g_frAddT = GetTickCount64() - (ULONGLONG)((open ? ph : 1 - ph) * FR_FLIP_MS * 0.5);  // с того места, где остановились
    if (g_frWnd) KillTimer(g_frWnd, 7);
    if (g_frEdAdd) { SetWindowTextW(g_frEdAdd, L""); SetFocus(g_frEdAdd); }  // поле сверху: поиск друзей или ник игрока
    adSearchNow();  // пустой запрос - очистить прошлые результаты
    if (g_frWnd) InvalidateRect(g_frWnd, nullptr, FALSE);
}
static void frLayout(Graphics* g) {
    const Pal& P = pal();
    g_frHits.clear();
    Font fh(g_ffSemi, FS(19), g_semiStyle, UnitPixel), fb(g_ffUI, FS(13.5f), FontStyleRegular, UnitPixel),
        fs(g_ffUI, FS(12), FontStyleRegular, UnitPixel), fl(g_ffSemi, FS(12), g_semiStyle, UnitPixel),
        fbtn(g_ffSemi, FS(12.5f), g_semiStyle, UnitPixel), fn(g_ffSemi, FS(14), g_semiStyle, UnitPixel);
    // список друзей - шрифты и цвета из "Внешний вид -> Список друзей"
    FontFamily *lfn, *lfs, *lfh;
    INT lsn, lss, lsh;
    elemFamily(E_FL_NICK, lfn, lsn);
    elemFamily(E_FL_STAT, lfs, lss);
    elemFamily(E_FL_HEAD, lfh, lsh);
    auto lsz = [&](int e) { return FS(ELEM[e].baseSize * g_look[e].size / 100.0f); };
    Font fln(lfn, lsz(E_FL_NICK), lsn, UnitPixel), fls(lfs, lsz(E_FL_STAT), lss, UnitPixel), flh(lfh, lsz(E_FL_HEAD), lsh, UnitPixel);
    Color lNick = lookColor(E_FL_NICK), lHead = lookColor(E_FL_HEAD), lSame = lookColor(E_FL_SAME);
    bool lStatOwn = g_look[E_FL_STAT].hasColor != 0, lHeadOwn = g_look[E_FL_HEAD].hasColor != 0;
    REAL W0 = FS(FR_W), pad = FS(22);
    if (g) {
        {
            RECT crc;
            GetClientRect(g_frWnd, &crc);
            if (g_look[E_FL_BG].hasColor) {  // свой цвет фона - та же фактура (пятна и шум), но на этом цвете
                Pal P2 = P;
                Color c(g_look[E_FL_BG].color);
                P2.bg = Color(255, c.GetR(), c.GetG(), c.GetB());
                drawAppBg(*g, crc.right, crc.bottom, P2);
                // в тёмной теме фон - сияние темы: свой цвет ложится поверх (прозрачность цвета - насколько видно сияние)
                if (P.dark) { SolidBrush tb(Color((BYTE)min(235, (int)c.GetA()), c.GetR(), c.GetG(), c.GetB())); g->FillRectangle(&tb, 0, 0, crc.right, crc.bottom); }
            } else drawAppBg(*g, crc.right, crc.bottom, P);
        }
        g_profDpi = g_frDpi;
        dlgChrome(*g, P, FR_W, FR_H, false, false);
    }
    // кнопки окна - впритык к верхнему-правому углу, во всю высоту бара (как в профиле): свернуть, развернуть, закрыть
    auto closeBtn = [&]() {
        REAL BW = FS(46), BH = FS(44);
        RectF r(W0 - BW, 0, BW, BH), rmax(W0 - BW * 2, 0, BW, BH), rmin(W0 - BW * 3, 0, BW, BH);
        frHit(r, FA_CLOSE);
        frHit(rmax, FA_MAX);
        frHit(rmin, FA_MIN);
        if (g) {
            winBtnClose(*g, r, frIsHot(FA_CLOSE));
            winBtnMax(*g, rmax, frIsHot(FA_MAX), g_frMax);
            winBtnMin(*g, rmin, frIsHot(FA_MIN));
        }
    };
    // сообщение - всплывает поверх низа окна на 6 секунд (рисуется последним, непрозрачно)
    auto drawMsg = [&]() {
        if (!g) return;
        accLock();
        std::wstring m = g_accMsg;
        bool bad = g_accMsgBad;
        bool fresh = g_accMsg[0] && GetTickCount64() - g_accMsgAt < 6000;
        accUnlock();
        if (!fresh) return;
        Color mc = bad ? P.bad : P.go;
        RectF box(pad, FS(FR_H - 56), W0 - 2 * pad, FS(40));
        fillRound(*g, Color(110, 0, 0, 0), RectF(box.X, box.Y + FS(3), box.Width, box.Height), FS(10));
        fillRound(*g, P.card, box, FS(10));
        fillRound(*g, withA(mc, P.dark ? 46 : 34), box, FS(10));
        strokeRound(*g, withA(mc, 170), 1.0f, box, FS(10));
        drawTextIn(*g, m.c_str(), &fs, mc, RectF(box.X + FS(14), box.Y, box.Width - FS(28), box.Height));
    };
    if (g_frEdCode) ShowWindow(g_frEdCode, SW_HIDE);  // ручная сверка кода больше не нужна - программа читает код сама

    bool logged = accLoggedIn();

    // шапка: аватарка (нажатие - мой профиль), ник, мой статус - как его видят друзья
    {
        std::wstring title, sub, myAv;
        accLock();
        myAv = g_accAvatar;
        if (logged) title = g_accNick.empty() ? std::wstring(T(L"загрузка...")) : g_accNick;
        else { title = T(L"Lockstep"); sub = T(L"вход не выполнен"); }
        accUnlock();
        if (g_accOffline && logged) sub = T(L"нет связи с сервером");
        if (logged) {
            FrRow me = frMe();
            me.nick = title;
            RectF av(pad, FS(16), FS(42), FS(42));
            Color sc = frRowColor(P, me);
            REAL tx = pad + FS(56);
            // 16.12: аватарка, ник и статус - одна область, нажатие открывает меню своего ника (usermenu.inc)
            // зона только по аватарке, нику и строке статуса - значки рядом не задевает
            g_frUmX = av.X - FS(4);
            if (sub.empty()) frHit(RectF(av.X - FS(4), av.Y - FS(4), av.Width + FS(8), av.Height + FS(8)), FA_UMENU, L"");
            else frHit(av, FA_PROFILE, L"me");
            if (g) {
                frAvatarFm(*g, P, myAv, title, av, sub.empty() ? &sc : nullptr, false, g_accFm, 1.0f);  // своя рамка
            }
            std::wstring myBd; accLock(); myBd = g_accBd; accUnlock();
            REAL bdW = bdList(myBd).size() * FS(26);
            REAL dndW = (sub.empty() && frIsDnd(me)) ? FS(22) : 0;  // значок «не беспокоить» слева от своего ника
            REAL ttx = tx + dndW;
            REAL tw = W0 - ttx - FS(126) - (me.idle && sub.empty() ? FS(24) : 0) - bdW;  // до кнопок свернуть/развернуть/закрыть
            REAL bx = ttx + min(tw, frMeasure(title, &fh)) + FS(6);
            if (sub.empty()) {
                frHit(RectF(av.GetRight() + FS(4), FS(10), bx - FS(4) - av.GetRight() - FS(4), FS(26)), FA_UMENU, L"");  // ник до значков
                frHit(RectF(av.GetRight() + FS(4), FS(36), min(tw, frMeasure(frStText(me), &fs) + FS(17)) + tx - av.GetRight() - FS(4), FS(22)), FA_UMENU, L"");  // статус
            }
            bx += frBadges(g, myBd, bx, FS(25), FS(22), L"me");
            if (g) {
                if (dndW) drawZzz(*g, tx + FS(1), FS(24), FS(16), Color(255, 241, 243, 247));  // «не беспокоить» - белый Zzz слева от своего ника
                drawTextFit(*g, title.c_str(), &fh, P.text, RectF(ttx, FS(13), tw, FS(24)), 0);
                if (me.idle && sub.empty()) drawZzz(*g, bx, FS(26), FS(16), withA(P.muted, 200));
                if (sub.empty()) {  // свой статус: нажатие включает и выключает «Не беспокоить»
                    std::wstring stt = frStText(me);
                    Color hsc = lStatOwn ? Color(g_look[E_FL_STAT].color) : sc;  // свой цвет статуса из «Внешнего вида» - и у точки
                    fillCircle(*g, hsc, tx + FS(4), FS(38) + FS(17) / 2, FS(3.6f));
                    drawTextIn(*g, stt.c_str(), &fs, hsc, RectF(tx + FS(13), FS(38), FS(300), FS(17)));
                } else drawTextIn(*g, sub.c_str(), &fs, P.bad, RectF(tx, FS(38), FS(330), FS(17)));
            }
        } else if (g) {
            drawLogo(*g, pad, FS(20), FS(34));
            drawTextIn(*g, title.c_str(), &fh, P.text, RectF(pad + FS(46), FS(18), FS(330), FS(24)));
            drawTextIn(*g, sub.c_str(), &fs, P.muted, RectF(pad + FS(46), FS(41), FS(330), FS(18)));
        }
    }
    closeBtn();
    REAL y = FS(78);

    if (!logged) {
        if (g_frEdAdd) ShowWindow(g_frEdAdd, SW_HIDE);
        if (g) {
            drawTextIn(*g, T(L"Войдите, чтобы добавлять друзей"), &fn, P.text, RectF(pad, y + FS(10), W0 - 2 * pad, FS(24)));
            drawTextWrap(*g, T(L"Аккаунт Lockstep создается автоматически при первом входе. Пароль не нужен: вход подтверждается "
                                L"на сайте Steam или Discord, программа ваш пароль не видит.\n\nПосле входа можно привязать "
                                L"Twitch и YouTube, а друзья увидят, в игре ли вы и в одном ли вы рейде."),
                         &fb, P.muted, RectF(pad, y + FS(42), W0 - 2 * pad, FS(150)));
        }
        REAL by = y + FS(200);
        if (g_accLogging) {
            if (g) {
                wchar_t t[160];
                swprintf(t, 160, T(L"Подтвердите вход в браузере (%ls)..."), g_accPendingP.c_str());
                drawTextIn(*g, t, &fb, P.accent, RectF(pad, by, W0 - 2 * pad, FS(24)));
            }
            frBtn(g, P, RectF(pad, by + FS(34), FS(140), FS(36)), L"Отмена", FA_CANCEL, L"", 0, &fbtn);
        } else {
            frBtn(g, P, RectF(pad, by, W0 - 2 * pad, FS(42)), L"Войти через Steam", FA_LOGIN_STEAM, L"", 1, &fbtn);
            frBtn(g, P, RectF(pad, by + FS(52), W0 - 2 * pad, FS(42)), L"Войти через Discord", FA_LOGIN_DISCORD, L"", 0, &fbtn);
            if (g) {
                drawBrand(*g, L"steam", RectF(pad + FS(14), by + FS(10), FS(22), FS(22)), frIsHot(FA_LOGIN_STEAM) ? 1.0f : 0.0f, true);
                drawBrand(*g, L"discord", RectF(pad + FS(14), by + FS(52) + FS(10), FS(22), FS(22)), frIsHot(FA_LOGIN_DISCORD) ? 1.0f : 0.0f, true);
            }
        }
        drawMsg();
        return;
    }

    // верх: поле поиска среди друзей (кнопка "лупа+человек" внутри) и рядом кнопка "добавить друга" (человек+плюс).
    // Нажатие на "добавить" переключает поле в режим ввода ника: Enter или кнопка - отправить запрос, Esc - назад к поиску.
    REAL fH = FS(42);
    RectF addB(W0 - pad - fH, y, fH, fH);
    RectF box(pad, y, addB.X - FS(10) - pad, fH);
    g_frSearchBot = box.GetBottom();  // низ поля поиска - ниже него подсказку значка не режет нативное поле ввода
    RectF icoB(box.GetRight() - FS(4) - FS(34), box.Y + FS(4), FS(34), fH - FS(8));
    REAL edX = box.X + (g_frAddMode ? FS(38) : FS(16));
    std::wstring filter;
    if (g_frEdAdd) {
        int n = GetWindowTextLengthW(g_frEdAdd);
        if (n > 0) {
            filter.resize(n + 1);
            GetWindowTextW(g_frEdAdd, &filter[0], n + 1);
            filter.resize(n);
            for (auto& c : filter) c = towlower(c);
        }
    }
    bool hasText = !filter.empty();
    if (g_frAddMode) filter.clear();  // в режиме добавления список не фильтруем
    bool focus = GetFocus() == g_frEdAdd;
    // человечек: голова и плечи
    auto person = [&](REAL cx, REAL cy, REAL sz, const Color& c, REAL wpx) {
        Pen pn(c, wpx);
        pn.SetStartCap(LineCapRound);
        pn.SetEndCap(LineCapRound);
        REAL hr = sz * 0.22f;
        g->DrawEllipse(&pn, cx - hr, cy - sz * 0.5f, hr * 2, hr * 2);
        g->DrawArc(&pn, cx - sz * 0.42f, cy + sz * 0.04f, sz * 0.84f, sz * 0.84f, 200, 140);
    };
    if (g) {
        // поле: простое и плоское - ровная заливка (тот же цвет, что под текстом ввода), без рамки;
        // в фокусе или при добавлении - тонкая рамка акцента
        bool lit = focus || g_frAddMode;
        fillRound(*g, P.chip, box, FS(12));
        if (lit) strokeRound(*g, withA(P.accent, 200), FS(1.2f), box, FS(12));
        if (g_frAddMode) {  // режим добавления - "+" акцентом слева
            Pen pp(P.accent, FS(1.6f));
            pp.SetStartCap(LineCapRound);
            pp.SetEndCap(LineCapRound);
            REAL cx = box.X + FS(21), cy = box.Y + box.Height / 2;
            g->DrawLine(&pp, cx - FS(5), cy, cx + FS(5), cy);
            g->DrawLine(&pp, cx, cy - FS(5), cx, cy + FS(5));
        }
        if (g_frEdAdd && GetWindowTextLengthW(g_frEdAdd) == 0) {
            const wchar_t* ph = g_frAddMode ? T(L"Ник игрока") : T(L"Поиск друзей");
            drawTextIn(*g, ph, &fb, withA(P.muted, focus ? 140 : 175), RectF(edX, box.Y, icoB.X - edX - FS(6), box.Height));
        }
    }
    if (g_frEdAdd)
        SetWindowPos(g_frEdAdd, nullptr, (int)edX, (int)(box.Y + (box.Height - FS(20)) / 2), (int)(icoB.X - FS(6) - edX), (int)FS(20),
                     SWP_NOZORDER | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    // кнопка внутри поля: поиск - "лупа+человек" (с текстом - крестик "очистить"), добавление - стрелка "отправить"
    frHit(icoB, FA_SEARCH);
    if (g) {
        bool hot = frIsHot(FA_SEARCH);
        REAL cx = icoB.X + icoB.Width / 2, cy = icoB.Y + icoB.Height / 2;
        if (false) {  // (была стрелка "отправить" для старого режима добавления по нику)
            Pen ap(hasText ? (hot ? P.text : P.accent) : withA(P.muted, 150), FS(1.8f));
            ap.SetStartCap(LineCapRound);
            ap.SetEndCap(LineCapRound);
            g->DrawLine(&ap, cx - FS(6), cy, cx + FS(6), cy);
            g->DrawLine(&ap, cx + FS(1.5f), cy - FS(4.5f), cx + FS(6), cy);
            g->DrawLine(&ap, cx + FS(1.5f), cy + FS(4.5f), cx + FS(6), cy);
        } else {
            Color ic = hot ? P.text : withA(P.muted, 220);
            if (hasText) {
                Pen xp(ic, FS(1.6f));
                xp.SetStartCap(LineCapRound);
                xp.SetEndCap(LineCapRound);
                g->DrawLine(&xp, cx - FS(4.5f), cy - FS(4.5f), cx + FS(4.5f), cy + FS(4.5f));
                g->DrawLine(&xp, cx - FS(4.5f), cy + FS(4.5f), cx + FS(4.5f), cy - FS(4.5f));
            } else {  // человек, поверх справа снизу - лупа
                person(cx - FS(3), cy - FS(1), FS(15), ic, FS(1.5f));
                REAL mx = cx + FS(4), my = cy + FS(2.5f), mr = FS(4.2f);
                {   // "вырез" под лупой цветом поля, чтобы линии не путались
                    SolidBrush cut(P.chip);
                    g->FillEllipse(&cut, mx - mr - FS(1.6f), my - mr - FS(1.6f), (mr + FS(1.6f)) * 2, (mr + FS(1.6f)) * 2);
                }
                Pen mp(ic, FS(1.5f));
                mp.SetStartCap(LineCapRound);
                mp.SetEndCap(LineCapRound);
                g->DrawEllipse(&mp, mx - mr, my - mr, mr * 2, mr * 2);
                g->DrawLine(&mp, mx + mr * 0.72f, my + mr * 0.72f, mx + mr * 0.72f + FS(3.2f), my + mr * 0.72f + FS(3.2f));
            }
        }
    }
    // кнопка "добавить друга": человек и плюс; в режиме добавления - акцентная, повторное нажатие - назад к поиску
    frHit(addB, FA_ADD);
    if (g) {
        bool hot = frIsHot(FA_ADD);
        // плоская кнопка: обычная - как поле, при наведении чуть светлее; режим добавления - залита акцентом
        premiumBtn(*g, P, addB, FS(12), g_frAddMode ? 1 : 0, hot ? 1.0f : 0.0f);
        wxDrift(*g, addB, 29);
        Color ic = hot || g_frAddMode ? CARBON_TEXT : withA(CARBON_TEXT, 215);
        REAL cx = addB.X + addB.Width / 2, cy = addB.Y + addB.Height / 2;
        person(cx - FS(2.5f), cy + FS(0.5f), FS(16), ic, FS(1.6f));
        Pen pp(ic, FS(1.7f));
        pp.SetStartCap(LineCapRound);
        pp.SetEndCap(LineCapRound);
        REAL px = cx + FS(7), py = cy - FS(5);
        g->DrawLine(&pp, px - FS(3.5f), py, px + FS(3.5f), py);
        g->DrawLine(&pp, px, py - FS(3.5f), px, py + FS(3.5f));
    }
    y += FS(56);

    // список: прокручиваемая область
    bool grpIn; accLock(); grpIn = g_grp.in; accUnlock();
    REAL footH = grpIn ? FS(46) : FS(46) + FS(28) + 1;  // снизу во всю ширину: «Войти в группу по коду» и «Создать группу» (или «Открыть группу»)
    REAL listTop = y, listBot = FS(FR_H) - footH - FS(8);
    g_frViewH = listBot - listTop;
    if (g) {
        Region clip(RectF(0, listTop, W0, listBot - listTop));
        g->SetClip(&clip);
    }
    REAL W = W0 - 2 * pad;
    g_miniId.clear();
    std::vector<FrRow> fr, in, out, sug;
    double addPh = frAddPhase();
    bool addFace = addPh >= 0.5, addFlip = addPh > 0.0 && addPh < 1.0;
    GraphicsState gsFlip = g ? g->Save() : 0;
    if (g && addFlip) {  // поворот вокруг вертикальной оси: ширина сжимается к середине и раскрывается обратно
        REAL sx = (REAL)fabs(cos(addPh * 3.14159265)), cx = W0 / 2, cy = (listTop + listBot) / 2;
        g->TranslateTransform(cx, cy);
        g->ScaleTransform(max(0.002f, sx), 1.0f - 0.04f * (1.0f - sx));
        g->TranslateTransform(-cx, -cy);
    }
    if (addFace) {
        std::wstring q;
        if (g_frEdAdd) { int n = GetWindowTextLengthW(g_frEdAdd); std::wstring t(n + 1, 0); GetWindowTextW(g_frEdAdd, &t[0], n + 1); t.resize(n); for (wchar_t c : t) if (c != L' ') q += c; }
        RectF hr(pad, listTop + FS(2), W, FS(22));
        if (g) drawTextIn(*g, T(L"ПОИСК ИГРОКОВ"), &flh, lHead, RectF(hr.X + FS(4), hr.Y, hr.Width, hr.Height));
        RectF back(hr.GetRight() - FS(130), hr.Y, FS(130), hr.Height);
        if (!addFlip) frHit(back, FA_ADD);
        if (g) drawTextIn(*g, T(L"Назад к друзьям"), &fls, frIsHot(FA_ADD) ? P.text : P.muted, RectF(back.X, back.Y, back.Width - FS(4), back.Height), 2);
        size_t mark = g_frHits.size();
        adPaintList(g, P, pad, W, hr.GetBottom() + FS(6), listBot, W0 - FS(9), q);
        if (addFlip) g_frHits.resize(mark);  // во время переворота не нажимается
        g_frContentH = 0;
    } else {
    REAL ly = listTop - g_frScroll;
    auto vis = [&](const RectF& r) { return r.GetBottom() > listTop && r.Y < listBot; };
    auto clipHit = [&](RectF r) {
        if (r.Y < listTop) { r.Height -= listTop - r.Y; r.Y = listTop; }
        if (r.GetBottom() > listBot) r.Height = listBot - r.Y;
        return r;
    };
    // заголовок группы: нажатие - свернуть/развернуть
    auto section = [&](int key, const wchar_t* title, int n, const Color* col) {
        RectF hr(pad, ly, W, FS(24));
        bool col_ = g_frCollapsed[key];
        if (vis(hr)) {
            frHit(clipHit(hr), FA_SECTION, std::to_wstring(key));
            if (g) {
                if (frIsHot(FA_SECTION, std::to_wstring(key))) fillRound(*g, withA(P.text, 12), hr, FS(6));
                std::wstring t = T(title);
                drawTextIn(*g, t.c_str(), &flh, lHeadOwn ? lHead : col ? *col : P.muted, RectF(hr.X + FS(2), hr.Y, FS(260), hr.Height));
                wchar_t nb[16];
                swprintf(nb, 16, L"%d", n);
                drawTextIn(*g, nb, &flh, withA(lHeadOwn ? lHead : P.muted, 170), RectF(hr.X + FS(2) + textW(*g, t.c_str(), &flh) + FS(7), hr.Y, FS(40), hr.Height));
                Pen cp(withA(P.muted, 200), FS(1.5f));
                REAL sx = hr.GetRight() - FS(12), sy = hr.Y + hr.Height / 2;
                if (col_) { g->DrawLine(&cp, sx - FS(2.5f), sy - FS(4), sx + FS(1.5f), sy); g->DrawLine(&cp, sx + FS(1.5f), sy, sx - FS(2.5f), sy + FS(4)); }
                else { g->DrawLine(&cp, sx - FS(4), sy - FS(2), sx, sy + FS(2)); g->DrawLine(&cp, sx, sy + FS(2), sx + FS(4), sy - FS(2)); }
            }
        }
        ly += FS(28);
        return !col_;
    };
    auto match = [&](const FrRow& r) {
        if (filter.empty()) return true;
        std::wstring n = r.nick;
        for (auto& c : n) c = towlower(c);
        return n.find(filter) != std::wstring::npos;
    };

    accLock();
    fr = g_fr; in = g_frIn; out = g_frOut; sug = g_frSug;
    accUnlock();

    // запросы в друзья - плашки сверху
    for (auto& r : in) {
        if (!match(r)) continue;
        RectF rr(pad, ly, W, FS(50));
        if (g && vis(rr)) {
            fillRound(*g, withA(P.accent, P.dark ? 26 : 20), rr, FS(12));
            strokeRound(*g, withA(P.accent, 90), 1.0f, rr, FS(12));
            frAvatar(*g, P, r.av, r.nick, RectF(rr.X + FS(10), rr.Y + FS(10), FS(30), FS(30)), nullptr, false);
            drawTextIn(*g, r.nick.c_str(), &fn, P.text, RectF(rr.X + FS(50), rr.Y + FS(6), FS(170), FS(20)));
            frBadges(g, r.bd, rr.X + FS(50) + min(FS(170), frMeasure(r.nick, &fn)) + FS(5), rr.Y + FS(16), FS(16), r.id);
            drawTextIn(*g, T(L"хочет добавить вас в друзья"), &fs, P.muted, RectF(rr.X + FS(50), rr.Y + FS(25), FS(190), FS(17)));
        }
        frBtn(g, P, RectF(rr.GetRight() - FS(10) - FS(34), rr.Y + FS(10), FS(34), FS(30)), L"✕", FA_DECLINE, r.id, 0, &fbtn, true, listTop, listBot);
        frBtn(g, P, RectF(rr.GetRight() - FS(10) - FS(34) - FS(8) - FS(92), rr.Y + FS(10), FS(92), FS(30)), L"Принять", FA_ACCEPT, r.id, 1, &fbtn, true, listTop, listBot);
        ly += FS(58);
    }
    if (!in.empty()) ly += FS(4);

    // 14.12: своя группа - строкой-диалогом в начале списка (как у друзей): нажатие открывает окно группы,
    // справа число непрочитанных - чтобы было видно, откуда цифра на кнопке друзей у таймера
    {
        bool gin; std::wstring gname, prev; int gmem = 0;
        accLock();
        gin = g_grp.in; gname = g_grp.name; gmem = (int)g_grp.mem.size();
        for (auto it = g_grpMsgs.rbegin(); it != g_grpMsgs.rend(); ++it) if (!it->sys) { prev = it->nick + L": " + it->txt; break; }
        accUnlock();
        if (gin && filter.empty()) {
            RectF rr(pad, ly, W, FS(52));
            if (vis(rr)) {
                frHit(clipHit(rr), FA_GROUP, L"row");
                if (g) {
                    bool hot = frIsHot(FA_GROUP, L"row");
                    fillRound(*g, withA(P.accent, (BYTE)(hot ? 34 : 18)), rr, FS(12));
                    strokeRound(*g, withA(P.accent, hot ? 120 : 60), 1.0f, rr, FS(12));
                    RectF ic(rr.X + FS(10), rr.Y + FS(9), FS(34), FS(34));
                    SolidBrush cb(withA(P.accent, 70)); g->FillEllipse(&cb, ic);
                    if (g_ffIcon) { Font fi(g_ffIcon, FS(15), FontStyleRegular, UnitPixel); wchar_t gi[2] = {0xE716, 0}; drawTextIn(*g, gi, &fi, P.text, ic, 1); }
                    std::wstring nm = std::wstring(T(L"Группа")) + (gname.empty() ? L"" : L" «" + gname + L"»");
                    REAL tx = rr.X + FS(54), tw = rr.Width - FS(54) - FS(50);
                    drawTextIn(*g, nm.c_str(), &fn, P.text, RectF(tx, rr.Y + FS(7), tw, FS(20)));
                    std::wstring sub = prev.empty() ? std::wstring(T(L"Участников: ")) + std::to_wstring(gmem) : prev;
                    drawTextIn(*g, sub.c_str(), &fs, g_grpUnread ? P.text : P.muted, RectF(tx, rr.Y + FS(27), tw, FS(17)));
                    if (g_grpUnread > 0) frChatBadge(*g, P, RectF(rr.GetRight() - FS(42), rr.Y + FS(12), FS(32), FS(28)), g_grpUnread, false, false);
                }
            }
            ly += FS(60);
        }
    }

    // строка друга: аватарка - профиль, "⋯" (или правая кнопка) - меню, строку можно перетащить в избранные
    auto row = [&](const FrRow& r) {
        RectF rr(pad, ly, W, FS(52));
        if (vis(rr)) {
            frHit(clipHit(rr), FA_ROW, r.id);
            RectF mb(rr.GetRight() - FS(40), rr.Y + FS(12), FS(30), FS(28));
            RectF avr(rr.X + FS(10), rr.Y + FS(9), FS(34), FS(34));
            bool hot = !g_frDragging && (frIsHot(FA_ROW, r.id) || frIsHot(FA_MENU, r.id) || frIsHot(FA_AVATAR, r.id) || (g_frHotAct == FA_BADGE && g_frHotArg.size() > r.id.size() && g_frHotArg.compare(g_frHotArg.size() - r.id.size() - 1, std::wstring::npos, L"|" + r.id) == 0));
            RectF cb(mb.X - FS(36), rr.Y + FS(12), FS(32), FS(28));  // метка непрочитанного (только показывает; чат - двойным щелчком по строке)
            frHit(clipHit(mb), FA_MENU, r.id);  // всегда в списке - номера не сдвигаются, обводка не дергается
            frHit(clipHit(avr), FA_AVATAR, r.id);
            bool dragged = g_frDragging && g_frDragId == r.id;
            if (g && hot && !frIsHot(FA_AVATAR, r.id)) frMiniFetch(r.id);  // мышь на строке - данные загружаются заранее
            if (g && r.st && g_frPrefetchN < 12) { ++g_frPrefetchN; frMiniFetch(r.id, true); }  // видимые друзья в сети - тихо, в фоне
            if (frIsHot(FA_AVATAR, r.id) && !g_frDragging) {
                g_miniId = r.id;
                g_miniR = avr;
                if (g) frMiniFetch(r.id);
            }
            if (g && dragged) {  // место, откуда тащим - пустая рамка
                Pen dp(withA(P.muted, 120), 1.0f);
                dp.SetDashStyle(DashStyleDash);
                GraphicsPath pp;
                roundPath(pp, rr.X + 0.5f, rr.Y + 0.5f, rr.Width - 1, rr.Height - 1, FS(12));
                g->DrawPath(&dp, &pp);
            }
            // после ника: значки (место для подсказки - и без отрисовки), zzz, звездочка
            REAL nx = rr.X + FS(56);
            REAL dndW = frIsDnd(r) ? FS(22) : 0;   // значок «не беспокоить» слева от ника
            REAL nnx = nx + dndW;                   // ник сдвигается вправо на значок (статус-строка остаётся на nx)
            REAL bdW = bdList(r.bd).size() * FS(26);
            REAL nickW = rr.GetRight() - FS(48) - FS(36) - nnx - (frIsFav(r.id) ? FS(20) : 0) - (r.idle ? FS(22) : 0) - bdW;  // ник - до кнопок чата и «⋯»
            REAL ax = nnx + min(nickW, frMeasure(r.nick, &fln)) + FS(5);
            if (bdW && !dragged && !g) frBadges(nullptr, r.bd, ax, rr.Y + FS(16.5f), FS(22), r.id);
            if (dndW && !dragged) frHit(clipHit(RectF(nx - FS(2), rr.Y + FS(5), dndW, FS(21))), FA_DNDTIP, r.id);  // наведение - подсказка «Не беспокоить»
            if (g && !dragged) {
                Color gold = lSame;
                if (frIsHot(FA_AVATAR, r.id)) fillRound(*g, withA(P.text, 30), RectF(avr.X - FS(3), avr.Y - FS(3), avr.Width + FS(6), avr.Height + FS(6)), FS(9));
                if (r.same) {
                    fillRound(*g, withA(gold, P.dark ? 26 : 30), rr, FS(12));
                    strokeRound(*g, withA(gold, 140), 1.0f, rr, FS(12));
                } else if (hot) glassCard(*g, P, rr, FS(12), P.dark ? 150 : 220);
                Color sc = r.same ? lSame : frRowColor(P, r);
                frAvatarFm(*g, P, r.av, r.nick, RectF(rr.X + FS(10), rr.Y + FS(9), FS(34), FS(34)), r.st ? &sc : nullptr, !r.st, r.fm, 1.0f);  // рамка друга
                REAL bw = frBadges(g, r.bd, ax, rr.Y + FS(16.5f), FS(22), r.id);
                if (frIsFav(r.id)) {  // звездочка у избранных
                    REAL sx = ax + bw + FS(1);
                    if (r.idle) sx += FS(22);
                    drawStar(*g, sx, rr.Y + FS(9), FS(11), FR_GOLD);
                }
                if (dndW) drawZzz(*g, nx + FS(1), rr.Y + FS(16), FS(15), Color(255, 241, 243, 247));  // «не беспокоить» - белый Zzz слева от ника
                drawTextFit(*g, r.nick.c_str(), &fln, r.st ? lNick : withA(lNick, 150), RectF(nnx, rr.Y + FS(6), nickW, FS(21)), 0);
                if (r.idle) drawZzz(*g, ax + bw, rr.Y + FS(17), FS(14), withA(P.muted, 200));
                Color tc = r.st ? sc : withA(P.muted, 190);
                Color stc = lStatOwn && r.st && !r.same ? Color(g_look[E_FL_STAT].color) : tc;  // свой цвет статуса - и у точки
                fillCircle(*g, stc, nx + FS(3.5f), rr.Y + FS(27) + FS(17) / 2, FS(3.3f));
                drawTextIn(*g, frStText(r).c_str(), &fls, stc,
                           RectF(nx + FS(12), rr.Y + FS(27), W - FS(110), FS(17)));
                DUnread du;
                accLock(); { auto it = g_dmU.find(r.id); if (it != g_dmU.end()) du = it->second; } accUnlock();
                if (du.n > 0) frChatBadge(*g, P, cb, du.n, du.inv > 0, false);
                if (hot) {
                    if (frIsHot(FA_MENU, r.id)) fillRound(*g, withA(P.text, 24), mb, FS(7));
                    for (int k = 0; k < 3; ++k) fillCircle(*g, P.text, mb.X + mb.Width / 2 - FS(7) + k * FS(7), mb.Y + mb.Height / 2, FS(1.9f));
                }
            }
        }
        ly += FS(56);
    };

    // избранные - в самом верху; пустая плашка "перетащите сюда", пока не скрыта; во время перетаскивания - всегда
    {
        std::vector<const FrRow*> favRows;
        for (auto& id : g_frFav)
            for (auto& r : fr)
                if (r.id == id && match(r)) favRows.push_back(&r);
        REAL zTop = ly;
        bool showEmpty = favRows.empty() && filter.empty() && (g_frFavHint || g_frDragging);
        if (!favRows.empty()) {
            Color gold = FR_GOLD;
            if (section(6, L"ИЗБРАННЫЕ", (int)favRows.size(), &gold))
                for (auto* r : favRows) row(*r);
            ly += FS(4);
        } else if (showEmpty) {
            RectF zb(pad, ly, W, FS(58));
            if (g && vis(zb)) {
                bool over = g_frDragging && g_frFavZone.Contains(g_frDragX, g_frDragY);
                fillRound(*g, withA(over ? FR_GOLD : P.accent, (BYTE)(over ? 40 : (P.dark ? 14 : 10))), zb, FS(12));
                Pen dp(withA(over ? FR_GOLD : P.accent, over ? 230 : 130), FS(1.2f));
                dp.SetDashStyle(DashStyleDash);
                GraphicsPath zp;
                roundPath(zp, zb.X + 0.5f, zb.Y + 0.5f, zb.Width - 1, zb.Height - 1, FS(12));
                g->DrawPath(&dp, &zp);
                drawStar(*g, zb.X + FS(16), zb.Y + zb.Height / 2 - FS(7), FS(14), withA(FR_GOLD, over ? 255 : 200));
                drawTextIn(*g, T(L"Перетащите сюда избранных друзей"), &fl, over ? FR_GOLD : P.accent,
                           RectF(zb.X + FS(40), zb.Y + FS(10), zb.Width - FS(110), FS(20)));
                drawTextIn(*g, T(L"или правая кнопка по другу - «В избранное»"), &fs, P.muted,
                           RectF(zb.X + FS(40), zb.Y + FS(29), zb.Width - FS(110), FS(18)));
            }
            if (!g_frDragging)
                frBtn(g, P, RectF(zb.GetRight() - FS(10) - FS(62), zb.Y + (zb.Height - FS(26)) / 2, FS(62), FS(26)), L"Ясно", FA_FAVHINT, L"", 0, &fs,
                      true, listTop, listBot);
            ly += FS(66);
        } else if (g_frDragging) {
            ly += 0;
        }
        g_frFavZone = RectF(pad, max(listTop, zTop), W, max(FS(30), ly - zTop));
        if (g && g_frDragging && !favRows.empty() && g_frFavZone.Contains(g_frDragX, g_frDragY) && !frIsFav(g_frDragId))
            strokeRound(*g, withA(FR_GOLD, 220), FS(1.5f), g_frFavZone, FS(12));
    }

    // группы
    struct Grp { int key; const wchar_t* title; std::vector<const FrRow*> rows; bool gold; };
    Grp grps[4] = {{0, L"ИГРАЮТ С ТОБОЙ", {}, true}, {1, L"В ИГРЕ", {}, false}, {2, L"В СЕТИ", {}, false}, {3, L"НЕ В СЕТИ", {}, false}};
    for (auto& r : fr) {
        if (!match(r) || frIsFav(r.id)) continue;  // избранные - только в своей группе
        grps[r.same ? 0 : r.st == 2 ? 1 : r.st == 1 ? 2 : 3].rows.push_back(&r);
    }
    // пусто: друзей нет вовсе или поиск никого не нашел. Высота - по реальному тексту (узкое окно - больше строк)
    bool noneFound = !fr.empty() && !filter.empty() && std::none_of(fr.begin(), fr.end(), [&](const FrRow& r) { return match(r); });
    if (fr.empty() || noneFound) {
        const wchar_t* et = T(fr.empty() ? L"Пока никого. Нажмите кнопку с человечком и плюсом справа сверху и найдите друга по нику - он увидит запрос у себя."
                                         : L"Среди друзей никого с таким ником. Чтобы найти нового игрока, нажмите кнопку с человечком и плюсом.");
        REAL th = FS(44);
        if (g) {
            StringFormat sf;
            RectF br;
            g->MeasureString(et, -1, &fb, RectF(0, 0, W, FS(400)), &sf, &br);
            th = br.Height + FS(4);
        } else {
            HDC dc = GetDC(nullptr);
            {
                Graphics mg(dc);
                StringFormat sf;
                RectF br;
                mg.MeasureString(et, -1, &fb, RectF(0, 0, W, FS(400)), &sf, &br);
                th = br.Height + FS(4);
            }
            ReleaseDC(nullptr, dc);
        }
        if (g && vis(RectF(pad, ly, W, th))) drawTextWrap(*g, et, &fb, P.muted, RectF(pad, ly, W, th));
        ly += th + FS(8);
    }
    for (auto& gr : grps) {
        if (gr.rows.empty()) continue;
        Color gold = frStColor(P, 2, 1);
        if (section(gr.key, gr.title, (int)gr.rows.size(), gr.gold ? &gold : nullptr))
            for (auto* r : gr.rows) row(*r);
        ly += FS(4);
    }
    // исходящие запросы
    std::vector<const FrRow*> outF;
    for (auto& r : out) if (match(r)) outF.push_back(&r);
    if (!outF.empty() && section(4, L"ОЖИДАЮТ ОТВЕТА", (int)outF.size(), nullptr)) {
        for (auto* r : outF) {
            RectF rr(pad, ly, W, FS(46));
            if (g && vis(rr)) {
                frAvatar(*g, P, r->av, r->nick, RectF(rr.X + FS(10), rr.Y + FS(7), FS(32), FS(32)), nullptr, true);
                drawTextIn(*g, r->nick.c_str(), &fn, P.muted, RectF(rr.X + FS(54), rr.Y, FS(200), rr.Height));
            }
            frBtn(g, P, RectF(rr.GetRight() - FS(8) - FS(100), rr.Y + FS(8), FS(100), FS(30)), L"Отменить", FA_CANCELREQ, r->id, 0, &fbtn, true, listTop, listBot);
            ly += FS(50);
        }
        ly += FS(4);
    }
    // подсказки из Steam
    std::vector<const FrRow*> sugF;
    for (auto& r : sug) if (match(r)) sugF.push_back(&r);
    if (!sugF.empty() && section(5, L"ДРУЗЬЯ ИЗ STEAM С LOCKSTEP", (int)sugF.size(), nullptr)) {
        for (auto* r : sugF) {
            RectF rr(pad, ly, W, FS(46));
            if (g && vis(rr)) {
                std::wstring t = r->nick + (r->extra.empty() || r->extra == r->nick ? L"" : L"  (" + r->extra + L")");
                frAvatar(*g, P, r->av, r->nick, RectF(rr.X + FS(10), rr.Y + FS(7), FS(32), FS(32)), nullptr, false);
                drawTextIn(*g, t.c_str(), &fb, P.text, RectF(rr.X + FS(54), rr.Y, FS(230), rr.Height));
            }
            frBtn(g, P, RectF(rr.GetRight() - FS(8) - FS(100), rr.Y + FS(8), FS(100), FS(30)), L"Добавить", FA_SUGADD, r->nick, 1, &fbtn, true, listTop, listBot);
            ly += FS(50);
        }
    }
    g_frContentH = (int)(ly + g_frScroll - listTop);
    }
    if (g) { g->Restore(gsFlip); g->ResetClip(); }
    {   // низ окна: кнопки во всю ширину, вплотную к краям. Список растворяется в них, между ними - тонкая гаснущая линия
        REAL H0 = FS(FR_H), y0 = H0 - footH;
        if (g) {
            RectF fade(0, y0 - FS(34), W0, FS(34));
            LinearGradientBrush fb2(PointF(0, fade.Y - 1), PointF(0, fade.GetBottom() + 1), Color(0, P.bg.GetR(), P.bg.GetG(), P.bg.GetB()), Color(235, P.bg.GetR(), P.bg.GetG(), P.bg.GetB()));
            g->FillRectangle(&fb2, fade);
        }
        Font fk(g_ffUI, FS(11.5f), FontStyleRegular, UnitPixel), fg(g_ffSemi, FS(13.5f), g_semiStyle, UnitPixel);
        auto bar = [&](const RectF& r, int act, int kind, const std::wstring& text, wchar_t icon) {
            frHit(r, act);
            if (!g) return;
            Color tc = goldBtn(*g, r, 0, kind, frIsHot(act) ? 1.0f : 0.0f);
            Font* f = kind == 8 ? &fk : &fg;
            REAL tw = textW(*g, text.c_str(), f), iw = icon ? FS(kind == 8 ? 14 : 16) + FS(8) : 0, x = r.X + (r.Width - tw - iw) / 2;
            if (icon && g_ffIcon) { Font fi(g_ffIcon, FS(kind == 8 ? 12 : 14), FontStyleRegular, UnitPixel); drawIcon(*g, icon, L"", &fi, f, tc, RectF(x, r.Y, FS(kind == 8 ? 14 : 16), r.Height)); }
            else if (icon) { iw = 0; x = r.X + (r.Width - tw) / 2; }
            drawTextIn(*g, text.c_str(), f, tc, RectF(x + iw, r.Y, tw + FS(4), r.Height), 0);
        };
        REAL y = y0;
        if (!grpIn) {
            bar(RectF(0, y, W0, FS(28)), FA_GJOIN, 8, T(L"Войти в группу по коду"), 0xE8D7);
            y += FS(28);
            if (g) {  // разделитель: тонкая линия, к краям гаснет
                LinearGradientBrush sl(PointF(0, 0), PointF(W0, 0), Color(0, 160, 180, 210), Color(0, 160, 180, 210));
                Color cs[3] = {Color(0, 160, 180, 210), Color(46, 160, 180, 210), Color(0, 160, 180, 210)}; REAL ps[3] = {0, 0.5f, 1};
                sl.SetInterpolationColors(cs, ps, 3);
                g->FillRectangle(&sl, RectF(0, y, W0, 1.0f));
            }
            y += 1;
        }
        std::wstring t = grpIn ? T(L"Открыть группу") : T(L"Создать группу");
        if (grpIn && g_grpUnread) t += L"  ·  " + std::to_wstring(g_grpUnread);
        bar(RectF(0, y, W0, FS(46)), FA_GROUP, 7, t, grpIn ? 0xE716 : 0xE8FA);
        if (g) wxDrift(*g, RectF(FS(8), y0, W0 - FS(16), FS(10)), 23);  // новогодняя тема: снег по верху нижнего блока (не на кнопке «Войти по коду»)
    }
    // полоса прокрутки
    REAL viewH = listBot - listTop;
    if (g && g_frContentH > viewH) {
        REAL th = max(FS(30), viewH * viewH / g_frContentH);
        REAL ty = listTop + (viewH - th) * g_frScroll / (g_frContentH - viewH);
        fillRound(*g, withA(P.muted, 110), RectF(W0 - FS(9), ty, FS(4), th), FS(2));
    }
    // перетаскиваемый друг - полупрозрачная карточка у курсора
    if (g && g_frDragging) {
        for (auto& r : fr)
            if (r.id == g_frDragId) {
                RectF dr(g_frDragX - FS(40), g_frDragY - FS(20), min(W, FS(300)), FS(40));
                fillRound(*g, Color(90, 0, 0, 0), RectF(dr.X, dr.Y + FS(3), dr.Width, dr.Height), FS(10));
                glassCard(*g, P, dr, FS(10), 235);
                strokeRound(*g, withA(FR_GOLD, 160), 1.0f, dr, FS(10));
                frAvatar(*g, P, r.av, r.nick, RectF(dr.X + FS(8), dr.Y + FS(6), FS(28), FS(28)), nullptr, !r.st);
                drawTextIn(*g, r.nick.c_str(), &fn, P.text, RectF(dr.X + FS(44), dr.Y, dr.Width - FS(52), dr.Height));
                break;
            }
    }
    if (g && !g_miniId.empty()) frDrawMini(*g, P, fr, W0);
    if (g) { frBadgeTip(*g, P, W0); frDndTip(*g, W0); }
    drawMsg();
}


// ---------- свои всплывающие меню и подтверждения в стиле программы ----------
struct PopItem { std::wstring text; wchar_t icon = 0; bool danger = false, disabled = false, sep = false; int flag = -1; };
static void grpFriendMenuItems(const FrRow& r, std::vector<PopItem>& items, std::vector<int>& codes);
static void dmOpen(const std::wstring& id, const std::wstring& nick);
static void grpFriendMenuDo(const FrRow& r, int code);
static void dwDraw(Graphics& g, const std::wstring& t, const RectF& r, REAL px, const Color& c, bool wrap, int align, bool bold, const RectF* clip, int valign);  // определена в group.inc (один TU)

static struct {
    int kind = 0;  // 1 меню, 2 подтверждение
    std::vector<PopItem> items;
    std::vector<std::wstring> react;  // непустой - сверху меню полоска быстрых реакций + кнопка «ещё»; хиты идут первыми
    std::wstring title, text, ok, cancel;  // cancel пустой - "Отмена"
    bool danger = false;
    bool xClose = false;  // крестик справа сверху (закрыть без выбора, -1) и главная кнопка слева, вторая справа (14.12)
    std::wstring checkLabel;  // kind==2: строка-галочка между текстом и кнопками (напр. «Удалить для всех»)
    bool checkOn = false;     // состояние галочки
    int checkIdx = -1;        // индекс чекбокса в hits (клик по нему переключает, не закрывает)
    int hot = -1, result = -1;
    bool done = false;
    std::vector<RectF> hits;
} g_pop;

static REAL popItemH() { return FS(34); }
static REAL popReactCell() { return FS(40); }
static REAL popReactH() { return g_pop.react.empty() ? 0 : FS(8) + popReactCell() + FS(4) + FS(8); }  // высота полоски реакций + разделитель
static int popReactBase() { return g_pop.react.empty() ? 0 : (int)g_pop.react.size() + 1; }  // сколько хитов до пунктов (смайлики + «ещё»)

static void popPaint(HWND w, Graphics& g) {
    const Pal& P = pal();
    RECT rc;
    GetClientRect(w, &rc);
    RectF all(0, 0, (REAL)rc.right, (REAL)rc.bottom);
    drawAppBg(g, (int)all.Width, (int)all.Height, P);
    glassCard(g, P, RectF(0.5f, 0.5f, all.Width - 1, all.Height - 1), FS(10), P.dark ? 150 : 220);
    Font fi(g_ffSemi, FS(13), g_semiStyle, UnitPixel), ft(g_ffSemi, FS(15.5f), g_semiStyle, UnitPixel),
        fb(g_ffUI, FS(13), FontStyleRegular, UnitPixel);
    Font* ico = g_ffIcon ? new Font(g_ffIcon, FS(13), FontStyleRegular, UnitPixel) : nullptr;
    g_pop.hits.clear();
    if (g_pop.kind == 1) {
        REAL y = FS(6);
        if (!g_pop.react.empty()) {  // полоска быстрых реакций сверху + кнопка «ещё» (полная панель)
            REAL cs = popReactCell(), sx = FS(8), sy = FS(8);
            int n = (int)g_pop.react.size();
            for (int i = 0; i < n; ++i) {
                RectF cell(sx, sy, cs - FS(6), cs - FS(6));
                g_pop.hits.push_back(cell);
                if (i == g_pop.hot) fillRound(g, P.hover, cell, FS(9));
                dwDraw(g, g_pop.react[i], cell, FS(22), P.text, false, 1, false, nullptr, 1);
                sx += cs;
            }
            RectF dd(sx, sy, cs - FS(6), cs - FS(6));  // «ещё» - шеврон вниз, открывает полную панель
            g_pop.hits.push_back(dd);
            if (n == g_pop.hot) fillRound(g, P.hover, dd, FS(9));
            { Pen cp(P.muted, FS(1.6f)); cp.SetStartCap(LineCapRound); cp.SetEndCap(LineCapRound); REAL cx = dd.X + dd.Width / 2, cy = dd.Y + dd.Height / 2; PointF ch[3] = {PointF(cx - FS(5), cy - FS(2)), PointF(cx, cy + FS(3)), PointF(cx + FS(5), cy - FS(2))}; g.DrawLines(&cp, ch, 3); }
            y = sy + cs + FS(4);
            fillRound(g, P.border, RectF(FS(12), y, all.Width - FS(24), 1), 0);
            y += FS(8);
        }
        for (size_t i = 0; i < g_pop.items.size(); ++i) {
            auto& it = g_pop.items[i];
            if (it.sep) {
                g_pop.hits.push_back(RectF());
                fillRound(g, P.border, RectF(FS(12), y + FS(4), all.Width - FS(24), 1), 0);
                y += FS(9);
                continue;
            }
            RectF r(FS(6), y, all.Width - FS(12), popItemH());
            g_pop.hits.push_back(r);
            bool hot = g_pop.hot == (int)i + popReactBase() && !it.disabled;  // хиты пунктов идут после полоски реакций
            if (hot) fillRound(g, it.danger ? withA(P.bad, 40) : P.hover, r, FS(7));
            Color c = it.disabled ? withA(P.muted, 140) : it.danger ? P.bad : P.text;
            if (it.flag >= 0) {  // пункт языка: флаг слева, галочка выбранного справа
                langFlag(g, it.flag, RectF(r.X + FS(9), r.Y + (r.Height - FS(15)) / 2, FS(23), FS(15)));
                drawTextIn(g, it.text.c_str(), &fi, c, RectF(r.X + FS(42), r.Y, r.Width - FS(74), r.Height));
                if (it.icon && ico) drawIcon(g, it.icon, L"", ico, &fi, P.accent, RectF(r.GetRight() - FS(28), r.Y, FS(20), r.Height));
            } else {
                if (it.icon && ico) drawIcon(g, it.icon, L"", ico, &fi, it.disabled ? c : (it.danger ? P.bad : P.muted), RectF(r.X + FS(8), r.Y, FS(20), r.Height));
                drawTextIn(g, it.text.c_str(), &fi, c, RectF(r.X + FS(36), r.Y, r.Width - FS(44), r.Height));
            }
            y += popItemH();
        }
    } else {
        REAL pad = FS(22);
        drawTextIn(g, g_pop.title.c_str(), &ft, P.text, RectF(pad, FS(18), all.Width - pad * 2, FS(24)));
        RectF tr(pad, FS(48), all.Width - pad * 2, all.Height - FS(48) - FS(70));
        SolidBrush tb(P.muted);
        StringFormat sf;
        g.DrawString(g_pop.text.c_str(), -1, &fb, tr, &sf, &tb);
        const wchar_t* noT = g_pop.cancel.empty() ? T(L"Отмена") : g_pop.cancel.c_str();
        REAL bh = FS(36), by = all.Height - FS(18) - bh;  // ширина кнопок по тексту, не меньше 120: длинная подпись не сжимается
        REAL bwOk = max(FS(120), textW(g, g_pop.ok.c_str(), &fi) + FS(40)), bwNo = max(FS(120), textW(g, noT, &fi) + FS(40));
        RectF ok(all.Width - pad - bwOk, by, bwOk, bh), no(ok.X - FS(10) - bwNo, by, bwNo, bh);
        if (g_pop.xClose) { no = RectF(all.Width - pad - bwNo, by, bwNo, bh); ok = RectF(no.X - FS(10) - bwOk, by, bwOk, bh); }
        g_pop.hits.push_back(no);
        g_pop.hits.push_back(ok);
        if (g_pop.xClose) {  // крестик как у окон программы
            RectF x(all.Width - FS(14) - FS(30), FS(12), FS(30), FS(30));
            g_pop.hits.push_back(x);
            if (g_pop.hot == 2) fillRound(g, P.hover, x, FS(7));
            Pen xp(g_pop.hot == 2 ? P.text : P.muted, FS(1.5f));
            REAL c = x.X + x.Width / 2, m = x.Y + x.Height / 2, d = FS(5);
            g.DrawLine(&xp, c - d, m - d, c + d, m + d); g.DrawLine(&xp, c - d, m + d, c + d, m - d);
        }
        premiumBtn(g, P, no, FS(9), 0, g_pop.hot == 0 ? 1.0f : 0.0f);
        drawTextIn(g, noT, &fi, CARBON_TEXT, no, 1);
        premiumBtn(g, P, ok, FS(9), 1, g_pop.hot == 1 ? 1.0f : 0.0f, g_pop.danger ? P.bad : Color(0, 0, 0, 0));
        drawTextIn(g, g_pop.ok.c_str(), &fi, CARBON_TEXT, ok, 1);
        g_pop.checkIdx = -1;
        if (!g_pop.checkLabel.empty()) {  // галочка между текстом и кнопками
            REAL bs = FS(20), cy = by - FS(16) - bs;
            RectF box(pad, cy, bs, bs);
            g_pop.checkIdx = (int)g_pop.hits.size();
            g_pop.hits.push_back(RectF(pad, cy - FS(4), all.Width - pad * 2, bs + FS(8)));  // вся строка кликабельна
            bool chot = g_pop.hot == g_pop.checkIdx;
            if (g_pop.checkOn) { fillRound(g, P.accent, box, FS(5));
                Pen ck(Color(255, 255, 255, 255), FS(2)); ck.SetStartCap(LineCapRound); ck.SetEndCap(LineCapRound); ck.SetLineJoin(LineJoinRound);
                REAL cx = box.X + bs / 2, my = box.Y + bs / 2; PointF p[3] = {PointF(cx - FS(5), my), PointF(cx - FS(1.5f), my + FS(4)), PointF(cx + FS(5), my - FS(4))}; g.DrawLines(&ck, p, 3); }
            else { fillRound(g, P.chip, box, FS(5)); strokeRound(g, withA(P.text, chot ? 150 : 80), 1.4f, box, FS(5)); }
            drawTextIn(g, g_pop.checkLabel.c_str(), &fb, P.text, RectF(box.GetRight() + FS(10), cy - FS(1), all.Width - box.GetRight() - FS(10) - pad, bs + FS(2)), 0);
        }
    }
    delete ico;
}

static LRESULT CALLBACK popProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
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
            g_dwDC = mdc; g_dwRc = rc;  // смайлики реакций в меню - через DirectWrite-буфер
            popPaint(w, g);
            g_dwDC = nullptr;
        }
        BitBlt(hdc, 0, 0, rc.right, rc.bottom, mdc, 0, 0, SRCCOPY);
        SelectObject(mdc, old);
        DeleteObject(bmp);
        DeleteDC(mdc);
        EndPaint(w, &ps);
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_MOUSEMOVE: {
        REAL x = (short)LOWORD(lp), y = (short)HIWORD(lp);
        int h = -1;
        for (size_t i = 0; i < g_pop.hits.size(); ++i)
            if (g_pop.hits[i].Contains(x, y)) h = (int)i;
        if (g_pop.kind == 1 && h >= popReactBase()) { int ii = h - popReactBase(); if (ii >= 0 && ii < (int)g_pop.items.size() && (g_pop.items[ii].sep || g_pop.items[ii].disabled)) h = -1; }
        if (h != g_pop.hot) { g_pop.hot = h; InvalidateRect(w, nullptr, FALSE); }
        SetCursor(LoadCursor(nullptr, h >= 0 ? IDC_HAND : IDC_ARROW));
        TRACKMOUSEEVENT t = {sizeof(t), TME_LEAVE, w, 0};
        TrackMouseEvent(&t);
        return 0;
    }
    case WM_MOUSELEAVE:
        if (g_pop.hot != -1) { g_pop.hot = -1; InvalidateRect(w, nullptr, FALSE); }
        return 0;
    case WM_LBUTTONUP:
        if (g_pop.kind == 2 && g_pop.hot >= 0 && g_pop.hot == g_pop.checkIdx) { g_pop.checkOn = !g_pop.checkOn; InvalidateRect(w, nullptr, FALSE); return 0; }  // галочка: переключить, не закрывать
        if (g_pop.hot >= 0) {
            g_pop.result = g_pop.kind == 1 ? g_pop.hot : (g_pop.hot == 1 ? 1 : g_pop.hot == 2 ? -1 : 0);
            g_pop.done = true;
        }
        return 0;
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE) { g_pop.result = -1; g_pop.done = true; }
        if (wp == VK_RETURN && g_pop.kind == 2) { g_pop.result = 1; g_pop.done = true; }
        return 0;
    case WM_ACTIVATE:
        if (LOWORD(wp) == WA_INACTIVE && g_pop.kind == 1) g_pop.done = true;  // меню закрывается кликом мимо
        return 0;
    case WM_CLOSE:
        g_pop.done = true;
        return 0;
    }
    return DefWindowProcW(w, msg, wp, lp);
}

static int popRun(HWND owner, int x, int y, int w, int h) {
    static bool reg = false;
    if (!reg) {
        WNDCLASSW wc = {};
        wc.lpfnWndProc = popProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = L"ArcSyncPopup_horr1zzon";
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
        wc.style = CS_DROPSHADOW;
        RegisterClassW(&wc);
        reg = true;
    }
    // не вылезать за экран
    HMONITOR mon = MonitorFromPoint(POINT{x, y}, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi = {sizeof(mi)};
    GetMonitorInfoW(mon, &mi);
    if (x + w > mi.rcWork.right) x = mi.rcWork.right - w;
    if (y + h > mi.rcWork.bottom) y = mi.rcWork.bottom - h;
    if (x < mi.rcWork.left) x = mi.rcWork.left;
    if (y < mi.rcWork.top) y = mi.rcWork.top;
    g_pop.hot = -1;
    g_pop.result = -1;
    g_pop.done = false;
    g_popMenuOpen = true;
    HWND pw = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"ArcSyncPopup_horr1zzon", L"Lockstep", WS_POPUP,
                              x, y, w, h, owner, nullptr, GetModuleHandleW(nullptr), nullptr);
    DWORD corner = 2;  // скругленные углы Windows 11
    DwmSetWindowAttribute(pw, 33, &corner, sizeof(corner));
    BOOL dark = pal().dark;
    DwmSetWindowAttribute(pw, 20, &dark, sizeof(dark));
    if (g_pop.kind == 2 && owner) EnableWindow(owner, FALSE);
    ShowWindow(pw, SW_SHOW);
    SetForegroundWindow(pw);
    MSG m;
    while (!g_pop.done && GetMessageW(&m, nullptr, 0, 0)) {
        if (m.message == WM_QUIT) { PostQuitMessage((int)m.wParam); break; }
        // клик в окне-владельце, пока открыто меню - закрываем меню
        if (g_pop.kind == 1 && (m.message == WM_LBUTTONDOWN || m.message == WM_RBUTTONDOWN || m.message == WM_NCLBUTTONDOWN) && m.hwnd != pw) {
            g_pop.done = true;
            break;
        }
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    g_popMenuOpen = false;
    if (g_pop.kind == 2 && owner) EnableWindow(owner, TRUE);
    DestroyWindow(pw);
    if (owner) SetForegroundWindow(owner);
    return g_pop.result;
}

// меню в стиле программы у курсора; вернет индекс пункта или -1
static int appMenu(HWND owner, const std::vector<PopItem>& items);
static int themeMenu(HWND owner, int cur) {  // тема окон: список, у текущей - галочка
    std::vector<PopItem> it;
    for (int i = 0; i < THEME_N; ++i) { PopItem p; p.text = T(THEMES[i].name); p.icon = i == cur ? 0xE73E : 0; it.push_back(p); }
    return appMenu(owner, it);
}
static int langMenu(HWND owner, int cur) {  // выбор языка: флаг + название на своём языке, у текущего галочка
    std::vector<PopItem> it;
    for (int i = 0; i < LANG_COUNT; ++i) { PopItem p; p.text = LANGS[i].name; p.flag = i; p.icon = i == cur ? 0xE73E : 0; it.push_back(p); }
    return appMenu(owner, it);
}
static int appMenu(HWND owner, const std::vector<PopItem>& items) {
    g_pop.kind = 1; g_pop.checkLabel.clear();
    g_pop.items = items;
    g_pop.react.clear();
    int h = (int)FS(12);
    for (auto& it : items) h += it.sep ? (int)FS(9) : (int)popItemH();
    int w = (int)FS(240);
    {  // ширина по самой длинной подписи, чтобы текст не обрезался
        Font fi(g_ffSemi, FS(13), g_semiStyle, UnitPixel);
        for (auto& it : items) if (!it.sep) w = max(w, (int)(frMeasure(it.text, &fi) + FS(60)));
        w = min(w, (int)FS(420));
    }
    POINT pt;
    GetCursorPos(&pt);
    return popRun(owner, pt.x + 2, pt.y + 2, w, h);
}
// меню с полоской быстрых реакций сверху. Возврат: -1 отмена; 0..react.size()-1 - смайлик; react.size() - «ещё» (полная панель); дальше - пункт (вычесть popReactBase через react.size()+1)
static int appReactMenu(HWND owner, const std::vector<std::wstring>& react, const std::vector<PopItem>& items) {
    g_pop.kind = 1; g_pop.checkLabel.clear();
    g_pop.items = items;
    g_pop.react = react;
    int h = (int)(FS(12) + popReactH());
    for (auto& it : items) h += it.sep ? (int)FS(9) : (int)popItemH();
    int w = (int)FS(240);
    {
        Font fi(g_ffSemi, FS(13), g_semiStyle, UnitPixel);
        for (auto& it : items) if (!it.sep) w = max(w, (int)(frMeasure(it.text, &fi) + FS(60)));
    }
    w = max(w, (int)(FS(8) * 2 + popReactCell() * ((int)react.size() + 1)));  // не уже полоски
    w = min(w, (int)FS(520));
    POINT pt;
    GetCursorPos(&pt);
    int r = popRun(owner, pt.x + 2, pt.y + 2, w, h);
    g_pop.react.clear();
    return r;
}

// Меню правой кнопки у полей ввода - в стиле программы вместо стандартного меню Windows.
// Подключается к каждому полю через edMenu(); работает и с клавиши меню / Shift+F10.
static LRESULT CALLBACK edMenuProc(HWND w, UINT m, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR) {
    if (m == WM_CONTEXTMENU) {
        SetFocus(w);
        DWORD a = 0, b = 0;
        SendMessageW(w, EM_GETSEL, (WPARAM)&a, (LPARAM)&b);
        LONG_PTR st = GetWindowLongPtrW(w, GWL_STYLE);
        bool sel = b > a, ro = (st & ES_READONLY) != 0, pw = (st & ES_PASSWORD) != 0;
        bool undo = SendMessageW(w, EM_CANUNDO, 0, 0) != 0, clip = IsClipboardFormatAvailable(CF_UNICODETEXT) != 0;
        std::vector<PopItem> it(8);
        it[0].text = T(L"Отменить");     it[0].disabled = ro || !undo;
        it[1].sep = true;
        it[2].text = T(L"Вырезать");     it[2].disabled = ro || !sel || pw;
        it[3].text = T(L"Копировать");   it[3].disabled = !sel || pw;
        it[4].text = T(L"Вставить");     it[4].disabled = ro || !clip;
        it[5].text = T(L"Удалить");      it[5].disabled = ro || !sel;
        it[6].sep = true;
        it[7].text = T(L"Выделить все"); it[7].disabled = GetWindowTextLengthW(w) == 0;
        int r = appMenu(GetAncestor(w, GA_ROOT), it);
        if (IsWindow(w)) {
            SetFocus(w);
            switch (r) {
            case 0: SendMessageW(w, WM_UNDO, 0, 0); break;
            case 2: SendMessageW(w, WM_CUT, 0, 0); break;
            case 3: SendMessageW(w, WM_COPY, 0, 0); break;
            case 4: SendMessageW(w, WM_PASTE, 0, 0); break;
            case 5: SendMessageW(w, WM_CLEAR, 0, 0); break;
            case 7: SendMessageW(w, EM_SETSEL, 0, -1); break;
            }
        }
        return 0;
    }
    if (m == WM_NCDESTROY) RemoveWindowSubclass(w, edMenuProc, id);
    return DefSubclassProc(w, m, wp, lp);
}
// крестик очистки справа в однострочных полях: виден, когда есть текст; клик стирает всё
static const int EDX_W = 22;
static int edxDpi(HWND w) { UINT d = GetDpiForWindow(w); return d ? (int)d : 96; }
static bool edxOn(HWND w) {
    LONG_PTR st = GetWindowLongPtrW(w, GWL_STYLE);
    return !(st & (ES_MULTILINE | ES_READONLY | ES_NUMBER));
}
static RECT edxRect(HWND w) {  // в координатах окна (включая рамку)
    RECT wr; GetWindowRect(w, &wr);
    int W = wr.right - wr.left, H = wr.bottom - wr.top, cw = MulDiv(EDX_W, edxDpi(w), 96);
    RECT r = {W - cw, 0, W, H};
    return r;
}
static void edxPaint(HWND w) {
    HDC dc = GetWindowDC(w);
    if (!dc) return;
    RECT r = edxRect(w);
    HBRUSH br = (HBRUSH)SendMessageW(GetParent(w), WM_CTLCOLOREDIT, (WPARAM)dc, (LPARAM)w);
    LOGBRUSH lb = {}; bool dark = true;
    if (br && GetObjectW(br, sizeof lb, &lb)) dark = GetRValue(lb.lbColor) + GetGValue(lb.lbColor) + GetBValue(lb.lbColor) < 384;
    FillRect(dc, &r, br ? br : (HBRUSH)GetStockObject(BLACK_BRUSH));
    if (GetWindowTextLengthW(w) > 0 && !(GetWindowLongW(w, GWL_STYLE) & ES_READONLY)) {  // поле стало только для чтения - крестика нет
        bool hot = GetPropW(w, L"edxHot") != nullptr;
        Graphics g(dc);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        REAL cx = (r.left + r.right) / 2.0f, cy = (r.top + r.bottom) / 2.0f, d = MulDiv(8, edxDpi(w), 96) / 2.0f;
        if (hot) { SolidBrush hb(dark ? Color(40, 255, 255, 255) : Color(24, 0, 0, 0)); g.FillEllipse(&hb, cx - d * 2.1f, cy - d * 2.1f, d * 4.2f, d * 4.2f); }
        Color c = hot ? Color(255, 0xF6, 0x6A, 0x5E) : (dark ? Color(200, 150, 156, 170) : Color(200, 110, 115, 125));
        Pen p(c, MulDiv(16, edxDpi(w), 96) / 10.0f);
        p.SetStartCap(LineCapRound); p.SetEndCap(LineCapRound);
        g.DrawLine(&p, cx - d, cy - d, cx + d, cy + d);
        g.DrawLine(&p, cx + d, cy - d, cx - d, cy + d);
    }
    ReleaseDC(w, dc);
}
static LRESULT CALLBACK edxProc(HWND w, UINT m, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR) {
    if (m == WM_KEYDOWN && wp == 'F' && GetKeyState(VK_CONTROL) < 0 && g_set && GetParent(w) == g_set && g_tut < 0) {
        searchFocus();  // Ctrl+F в любом поле окна настроек - встать в глобальный поиск
        return 0;
    }
    switch (m) {
    case WM_NCCALCSIZE: {
        LRESULT r = DefSubclassProc(w, m, wp, lp);
        RECT* rc = wp ? &((NCCALCSIZE_PARAMS*)lp)->rgrc[0] : (RECT*)lp;
        rc->right -= MulDiv(EDX_W, edxDpi(w), 96);
        return r;
    }
    case WM_NCPAINT: { LRESULT r = DefSubclassProc(w, m, wp, lp); edxPaint(w); return r; }
    case WM_NCHITTEST: {
        POINT p = {(short)LOWORD(lp), (short)HIWORD(lp)};
        RECT wr; GetWindowRect(w, &wr);
        RECT r = edxRect(w); OffsetRect(&r, wr.left, wr.top);
        if (PtInRect(&r, p)) return HTBORDER;
        break;
    }
    case WM_NCMOUSEMOVE: {
        if (!GetPropW(w, L"edxHot")) {
            SetPropW(w, L"edxHot", (HANDLE)1); edxPaint(w);
            TRACKMOUSEEVENT t = {sizeof t, TME_LEAVE | TME_NONCLIENT, w, 0}; TrackMouseEvent(&t);
        }
        SetCursor(LoadCursorW(nullptr, GetWindowTextLengthW(w) > 0 ? IDC_HAND : IDC_ARROW));
        return 0;
    }
    case WM_NCMOUSELEAVE: RemovePropW(w, L"edxHot"); edxPaint(w); break;
    case WM_SETCURSOR:
        if (LOWORD(lp) == HTBORDER) { SetCursor(LoadCursorW(nullptr, GetWindowTextLengthW(w) > 0 ? IDC_HAND : IDC_ARROW)); return TRUE; }
        break;
    case WM_NCLBUTTONDOWN:
    case WM_NCLBUTTONDBLCLK:
        if (wp == HTBORDER) {
            if (GetWindowTextLengthW(w) > 0 && !(GetWindowLongW(w, GWL_STYLE) & ES_READONLY)) {
                SendMessageW(w, EM_SETSEL, 0, -1);
                SendMessageW(w, EM_REPLACESEL, TRUE, (LPARAM)L"");  // через замену - чтобы работала отмена и пришёл EN_CHANGE
            }
            SetFocus(w);
            edxPaint(w);
            return 0;
        }
        break;
    case WM_NCDESTROY: RemovePropW(w, L"edxHot"); RemoveWindowSubclass(w, edxProc, id); break;
    }
    int before = (m == WM_CHAR || m == WM_KEYDOWN || m == WM_PASTE || m == WM_CUT || m == WM_CLEAR || m == WM_UNDO || m == WM_SETTEXT ||
                  m == EM_REPLACESEL || m == EM_UNDO) ? GetWindowTextLengthW(w) : -1;
    LRESULT r = DefSubclassProc(w, m, wp, lp);
    if (before >= 0 && (before == 0) != (GetWindowTextLengthW(w) == 0)) edxPaint(w);  // крестик появился/пропал
    return r;
}
// поле ввода обычно нарисовано шире самого EDIT (скругление, отступы): над ним тоже курсор-палочка, клик ставит курсор в поле
static HWND edNear(HWND parent, LPARAM lp) {
    POINT pt = {(short)LOWORD(lp), (short)HIWORD(lp)};
    UINT dpi = GetDpiForWindow(parent); if (!dpi) dpi = 96;
    int dx = MulDiv(36, dpi, 96), dy = MulDiv(14, dpi, 96);
    for (HWND c = GetWindow(parent, GW_CHILD); c; c = GetWindow(c, GW_HWNDNEXT)) {
        wchar_t cls[16] = {}; GetClassNameW(c, cls, 16);
        if (_wcsicmp(cls, L"EDIT") || !IsWindowVisible(c) || !IsWindowEnabled(c) || (GetWindowLongW(c, GWL_STYLE) & ES_READONLY)) continue;
        RECT r; GetWindowRect(c, &r); MapWindowPoints(nullptr, parent, (POINT*)&r, 2);
        RECT in = r; InflateRect(&in, dx, dy);
        if (PtInRect(&in, pt) && !PtInRect(&r, pt)) return c;
    }
    return nullptr;
}
static LRESULT CALLBACK edBoxProc(HWND w, UINT m, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR) {
    static HCURSOR arrow = LoadCursorW(nullptr, IDC_ARROW), beam = LoadCursorW(nullptr, IDC_IBEAM);
    if (m == WM_MOUSEMOVE) {
        LRESULT r = DefSubclassProc(w, m, wp, lp);
        if (GetCursor() == arrow && edNear(w, lp)) SetCursor(beam);  // кнопки рядом (смайлики, отправить) оставляют свою руку
        return r;
    }
    if (m == WM_LBUTTONDOWN && GetCursor() == beam) {
        if (HWND e = edNear(w, lp)) {
            SetFocus(e);
            int n = GetWindowTextLengthW(e); SendMessageW(e, EM_SETSEL, n, n);
            return 0;
        }
    }
    return DefSubclassProc(w, m, wp, lp);
}
static void edMenu(HWND ed) {
    if (!ed) return;
    SetWindowSubclass(ed, edMenuProc, 77, 0);
    if (HWND p = GetParent(ed)) SetWindowSubclass(p, edBoxProc, 79, 0);
    if (edxOn(ed)) {
        SetWindowSubclass(ed, edxProc, 78, 0);
        SetWindowPos(ed, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    }
}

// подтверждение в стиле программы по центру окна-владельца
static bool appConfirm(HWND owner, const std::wstring& title, const std::wstring& text, const std::wstring& ok, bool danger,
                       const std::wstring& cancel = L"", int hExtra = 0) {
    g_pop.kind = 2;
    g_pop.title = title;
    g_pop.text = text;
    g_pop.ok = ok;
    g_pop.cancel = cancel;
    g_pop.danger = danger;
    g_pop.checkLabel.clear();
    int w = (int)FS(380), h = (int)FS(170 + hExtra);
    RECT r = {0, 0, 0, 0};
    if (owner) GetWindowRect(owner, &r);
    else SystemParametersInfoW(SPI_GETWORKAREA, 0, &r, 0);
    return popRun(owner, (r.left + r.right - w) / 2, (r.top + r.bottom - h) / 2, w, h) == 1;
}

// выбор из двух действий с крестиком: 1 - ok (слева), 0 - вторая кнопка (справа), -1 - крестик или Esc
static int appChoice(HWND owner, const std::wstring& title, const std::wstring& text, const std::wstring& ok, bool danger, const std::wstring& other) {
    g_pop.kind = 2; g_pop.title = title; g_pop.text = text; g_pop.ok = ok; g_pop.cancel = other; g_pop.danger = danger; g_pop.xClose = true;
    g_pop.checkLabel.clear();
    int w = (int)FS(420), h = (int)FS(text.size() > 110 ? 205 : 185);
    RECT r = {0, 0, 0, 0};
    if (owner) GetWindowRect(owner, &r); else SystemParametersInfoW(SPI_GETWORKAREA, 0, &r, 0);
    int res = popRun(owner, (r.left + r.right - w) / 2, (r.top + r.bottom - h) / 2, w, h);
    g_pop.xClose = false;
    return res;
}
// подтверждение с галочкой: заголовок + строка-галочка + Отмена/действие. Возврат 1 - подтверждено (*checkOut = галочка), иначе 0/-1
static int appConfirmCheck(HWND owner, const std::wstring& title, const std::wstring& checkLabel, bool checkInit, const std::wstring& ok, bool danger, bool* checkOut) {
    g_pop.kind = 2; g_pop.title = title; g_pop.text = L""; g_pop.ok = ok; g_pop.cancel = L""; g_pop.danger = danger; g_pop.xClose = false;
    g_pop.checkLabel = checkLabel; g_pop.checkOn = checkInit;
    int w = (int)FS(360), h = (int)FS(176);
    RECT r = {0, 0, 0, 0};
    if (owner) GetWindowRect(owner, &r); else SystemParametersInfoW(SPI_GETWORKAREA, 0, &r, 0);
    int res = popRun(owner, (r.left + r.right - w) / 2, (r.top + r.bottom - h) / 2, w, h);
    if (checkOut) *checkOut = g_pop.checkOn;
    g_pop.checkLabel.clear();
    return res;
}
static void frRepaint() {
    if (g_frWnd) InvalidateRect(g_frWnd, nullptr, FALSE);
}

static void frDoAdd() {
    wchar_t n[64];
    GetWindowTextW(g_frEdAdd, n, 64);
    std::wstring nick = n;
    while (!nick.empty() && nick.back() == L' ') nick.pop_back();
    while (!nick.empty() && nick[0] == L' ') nick.erase(0, 1);
    if (nick.empty()) { accSetMsg(L"Введите никнейм друга", true); return; }
    SetWindowTextW(g_frEdAdd, L"");
    g_frAddMode = false;  // запрос ушел - поле снова для поиска
    accPush([nick]() { accSimple(L"/a/friends", "{\"act\":\"add\",\"nick\":\"" + jEsc(nick) + "\"}", false); });
}
static void frDoCode() {
    wchar_t c[64];
    GetWindowTextW(g_frEdCode, c, 64);
    std::wstring code;
    if (!normCode(c, code)) { accSetMsg(L"Код выглядит так: p5004-abcde-12345", true); return; }
    SetWindowTextW(g_frEdCode, L"");
    int learned = learnFromShot(code);
    setRaidCode(code, true);
    if (learned > 0) {
        wchar_t m[160];
        swprintf(m, 160, T(L"Код принят. Программа запомнила %d новых символов"), learned);
        accSetMsg(m, false);
    } else if (learned == -1) {
        accSetMsg(L"Код принят. Для обучения откройте игру и введите код в течение минуты", false);
    } else if (learned == -2 || learned == -3) {
        accSetMsg(L"Код принят, но угол экрана не разобрался на символы - образец сохранен", false);
        std::lock_guard<std::mutex> lk(g_raidMx);
        if (!g_lastShot.empty()) saveSample(g_lastShot.data(), g_lastShotW, g_lastShotH, (L"fail_" + code.substr(6)).c_str());
    } else {
        accSetMsg(L"Код принят, сверяем с друзьями", false);
    }
    raidWake();
}

static void frSetFav(const std::wstring& id, bool on) {
    for (size_t i = 0; i < g_frFav.size(); ++i)
        if (g_frFav[i] == id) { g_frFav.erase(g_frFav.begin() + i); break; }
    if (on) g_frFav.push_back(id);
    if (on) g_frFavHint = false;  // плашка "перетащите сюда" больше не нужна
    frCfgSave();
    accSetMsg(on ? L"Добавлен в избранные" : L"Убран из избранных", false);
}

// меню друга: избранное, скопировать ник, удалить
static void frFriendMenu(const std::wstring& id, HWND owner) {
    FrRow r;
    bool found = false;
    accLock();
    for (auto& x : g_fr) if (x.id == id) { r = x; found = true; break; }
    accUnlock();
    if (!found) return;
    // меню друга: только то, чего нет в профиле (профиль - нажатием на друга; Steam - в профиле, в разделе привязок)
    enum { M_OPEN = 0, M_FAV, M_COPY, M_SEP, M_REMOVE, M_REPORT, M_BLOCK, M_PROF = 100, M_STEAM = 101 };
    std::vector<PopItem> items(7);
    items[M_REPORT].text = T(L"Пожаловаться");
    items[M_REPORT].icon = 0xE7BA;
    items[M_BLOCK].text = T(L"Заблокировать");
    items[M_BLOCK].icon = 0xF140;
    items[M_BLOCK].danger = true;
    items[M_OPEN].text = T(L"Открыть профиль");
    items[M_OPEN].icon = 0xE77B;
    bool fav = frIsFav(r.id);
    items[M_FAV].text = fav ? T(L"Убрать из избранного") : T(L"В избранное");
    items[M_FAV].icon = fav ? 0xE8D9 : 0xE734;
    items[M_COPY].text = T(L"Скопировать ник");
    items[M_COPY].icon = 0xE8C8;
    items[M_SEP].sep = true;
    items[M_REMOVE].text = T(L"Удалить из друзей");
    items[M_REMOVE].icon = 0xE74D;
    items[M_REMOVE].danger = true;
    std::vector<PopItem> gi; std::vector<int> gc;  // группа: пригласить / запрет приглашать меня
    grpFriendMenuItems(r, gi, gc);
    items.insert(items.begin() + M_SEP, gi.begin(), gi.end());
    int gN = (int)gi.size();
    int c = appMenu(owner ? owner : g_frWnd, items);
    if (c >= M_SEP && c < M_SEP + gN) { grpFriendMenuDo(r, gc[c - M_SEP]); frRepaint(); return; }
    if (c >= M_SEP + gN) c -= gN;
    g_frHot = -1;
    g_frHotAct = 0;
    g_frHotArg.clear();
    if (c == M_OPEN) {
        g_miniId.clear();
        frOpenProfile(r.id);
    } else if (c == M_FAV) {
        frSetFav(r.id, !fav);
    } else if (c == M_PROF) {
        frOpenProfile(r.id);
    } else if (c == M_STEAM) {
        std::wstring u = L"https://steamcommunity.com/profiles/" + r.sid;
        ShellExecuteW(nullptr, L"open", u.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    } else if (c == M_COPY) {
        if (OpenClipboard(g_frWnd)) {
            EmptyClipboard();
            size_t n = (r.nick.size() + 1) * sizeof(wchar_t);
            if (HGLOBAL hg = GlobalAlloc(GMEM_MOVEABLE, n)) {
                memcpy(GlobalLock(hg), r.nick.c_str(), n);
                GlobalUnlock(hg);
                if (!SetClipboardData(CF_UNICODETEXT, hg)) GlobalFree(hg);
            }
            CloseClipboard();
            accSetMsg(L"Ник скопирован", false);
        }
    } else if (c == M_REMOVE) {
        frRemoveFriend(r.id, r.nick);
    } else if (c == M_REPORT) {
        showReportDialog(g_frWnd, r.id, r.nick);
    } else if (c == M_BLOCK) {
        frBlockUser(g_frWnd, r.id, r.nick, true);
    }
    frRepaint();
}

static void frRemoveFriend(const std::wstring& id, const std::wstring& nick) {
    wchar_t q[256];
    swprintf(q, 256, T(L"%ls пропадет из вашего списка, а вы - из его. Добавить снова можно будет по нику."), nick.c_str());
    wchar_t t[128];
    swprintf(t, 128, T(L"Удалить %ls из друзей?"), nick.c_str());
    if (appConfirm(g_frWnd, t, q, T(L"Удалить"), true)) {
        auto fid = id;
        accPush([fid]() { accSimple(L"/a/friends", "{\"act\":\"remove\",\"id\":\"" + u8(fid) + "\"}", false); });
        if (g_frProfId == id && g_pfWnd) DestroyWindow(g_pfWnd);
    }
}

static void showReportDialog(HWND owner, const std::wstring& id, const std::wstring& nick);
// блокировка игрока (12.12): пропадает из друзей, не может добавить, написать и позвать в группу
static void frBlockUser(HWND owner, const std::wstring& id, const std::wstring& nick, bool block) {
    if (block) {
        wchar_t t[128], q[400];
        swprintf(t, 128, T(L"Заблокировать %ls?"), nick.c_str());
        swprintf(q, 400, T(L"%ls пропадёт из друзей и не сможет добавить вас, написать вам или позвать в группу. Разблокировать можно в его профиле."), nick.c_str());
        if (!appConfirm(owner, t, q, T(L"Заблокировать"), true, L"", 20)) return;
    }
    std::wstring fid = id;
    accPush([fid, block]() {
        std::string out;
        int code = apiCall(L"POST", L"/a/block", "{\"to\":\"" + u8(fid) + "\",\"v\":" + (block ? "1" : "0") + "}", &out);
        JV j; bool p = jParseUtf8(out, j);
        if (code == 200 && p && j[L"ok"].num() == 1) {
            accLock();
            if (g_frProfId == fid) { g_pf.blk = block; if (block) g_pf.rel = 0; }
            accUnlock();
            accSetMsg(block ? L"Игрок заблокирован" : L"Игрок разблокирован", false);
        } else { std::wstring em = p && !j[L"err"].str().empty() ? std::wstring(srvT(j[L"err"].str())) : std::wstring(T(L"Нет связи с сервером")); accSetMsg(em.c_str(), true); }
        hbKick();
        accNotify();
    });
}
static void frCopyText(const std::wstring& t) {
    if (!OpenClipboard(g_frWnd)) return;
    EmptyClipboard();
    size_t n = (t.size() + 1) * sizeof(wchar_t);
    if (HGLOBAL hg = GlobalAlloc(GMEM_MOVEABLE, n)) {
        memcpy(GlobalLock(hg), t.c_str(), n);
        GlobalUnlock(hg);
        if (!SetClipboardData(CF_UNICODETEXT, hg)) GlobalFree(hg);
    }
    CloseClipboard();
    accSetMsg(L"Ник скопирован", false);
}


// карточка мини-профиля рядом с аватаркой
// мини-профиль у якоря anchor внутри окна W0 x H0 (переиспользуется в окне чата)
static void frDrawMiniCard(Graphics& g, const Pal& P, const std::vector<FrRow>& fr, REAL W0, REAL H0, const std::wstring& id, const RectF& anchor) {
    const FrRow* r = nullptr;
    for (auto& x : fr) if (x.id == id) r = &x;
    if (!r) return;
    ProfData d;
    accLock();
    auto it = g_miniCache.find(id);
    if (it != g_miniCache.end()) d = it->second.second;
    accUnlock();
    Font fh(g_ffSemi, FS(15), g_semiStyle, UnitPixel), fs(g_ffUI, FS(11.5f), FontStyleRegular, UnitPixel),
        fv(g_ffSemi, FS(15), g_semiStyle, UnitPixel);
    bool fmOk = !d.fmUrl.empty() && avGet(d.fmUrl);  // 13.12: рамка вокруг аватарки того же размера - карточка чуть выше, текст правее
    REAL fy = FS(16), fx = FS(24);  // место под рамку всегда: аватарка и текст не прыгают, когда рамка появляется
    REAL w = FS(300), h = FS(156) + fy;
    REAL x = anchor.GetRight() + FS(10), y = anchor.Y - FS(8);
    if (x + w > W0 - FS(8)) {  // справа не помещается (узкое окно): под аватаркой или над ней, не наезжая на саму аватарку
        x = max(FS(8), min(anchor.X - FS(4), W0 - FS(8) - w));
        y = anchor.GetBottom() + FS(8);
        if (y + h > H0 - FS(10)) y = anchor.Y - FS(8) - h;
        if (y < FS(8)) y = FS(8);
    } else if (y + h > H0 - FS(10)) y = H0 - FS(10) - h;
    RectF c(x, y, w, h);
    fillRound(g, Color(110, 0, 0, 0), RectF(c.X, c.Y + FS(4), c.Width, c.Height), FS(14));
    fillRound(g, P.card, c, FS(14));
    glassCard(g, P, c, FS(14), 250);
    if (Bitmap* bb = d.bnUrl.empty() ? nullptr : avGet(bnThumb(d.bnUrl, 3))) {  // баннер друга: верх карточки, к низу уходит в фон
        RectF br(c.X, c.Y, c.Width, FS(82));
        GraphicsPath cp; roundPath(cp, c.X, c.Y, c.Width, c.Height, FS(14));
        g.SetClip(&cp);
        g.SetClip(br, CombineModeIntersect);  // только верхняя полоса: под плитками статистики баннера нет
        REAL iw = (REAL)bb->GetWidth(), ih = (REAL)bb->GetHeight(), k = max(br.Width / iw, br.Height / ih);
        g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
        g.DrawImage(bb, RectF(br.GetRight() - iw * k, br.Y + (br.Height - ih * k) / 2, iw * k, ih * k));
        LinearGradientBrush lg(PointF(br.X - 1, 0), PointF(br.GetRight() + 1, 0), Color(190, 12, 13, 16), Color(30, 12, 13, 16));
        g.FillRectangle(&lg, br);
        Color cb = P.card;
        LinearGradientBrush bg(PointF(0, br.Y + br.Height * 0.4f), PointF(0, br.GetBottom() + 1), Color(0, cb.GetR(), cb.GetG(), cb.GetB()), Color(255, cb.GetR(), cb.GetG(), cb.GetB()));
        g.FillRectangle(&bg, RectF(br.X, br.Y + br.Height * 0.4f, br.Width, br.Height * 0.6f + 1));
        g.ResetClip();
    }
    Color sc = r->st ? frRowColor(P, *r) : withA(P.muted, 190);
    if (!fmOk) frAvatar(g, P, r->av, r->nick, RectF(c.X + FS(22), c.Y + FS(22), FS(54), FS(54)), r->st ? &sc : nullptr, !r->st);
    else frFramed(g, P, r->av, r->nick, RectF(c.X + FS(22), c.Y + FS(22), FS(54), FS(54)), nullptr, !r->st, d.fmUrl);  // рамка вокруг аватарки
    REAL ty = c.Y + fy / 2, tx = c.X + fx;
    REAL mdnd = frIsDnd(*r) ? FS(22) : 0;  // значок «не беспокоить» слева от ника
    if (mdnd) drawZzz(g, tx + FS(81), ty + FS(26), FS(15), Color(255, 241, 243, 247));
    drawTextIn(g, r->nick.c_str(), &fh, P.text, RectF(tx + FS(80) + mdnd, ty + FS(16), w - FS(92) - fx - mdnd, FS(22)));
    {  // значки после ника
        REAL bx = tx + FS(80) + mdnd + min(w - FS(120) - fx - mdnd, frMeasure(r->nick, &fh)) + FS(6);
        for (auto& k : bdList(r->bd)) { RectF br(bx, ty + FS(15), FS(22), FS(22)); bdShadow(g, br, true); bdDraw(g, k, br); bx += FS(28); }  // на баннере - с тенью
    }
    fillCircle(g, sc, tx + FS(84), ty + FS(46), FS(3.3f));
    drawTextIn(g, frStText(*r).c_str(), &fs, sc, RectF(tx + FS(92), ty + FS(38), w - FS(104) - fx, FS(16)));
    if (d.loaded && d.since > 0)
        drawTextIn(g, (std::wstring(T(L"в друзьях с ")) + frDate(d.since)).c_str(), &fs, P.muted, RectF(tx + FS(80), ty + FS(54), w - FS(92) - fx, FS(16)));
    // нижняя строка: рейды вместе / часы вместе / рейдов всего
    REAL cy = c.Y + FS(84) + fy, cw = (w - FS(28) - FS(12)) / 3;
    wchar_t b1[16], b3[16];
    swprintf(b1, 16, L"%d", d.loaded ? max(0, d.together) : 0);
    swprintf(b3, 16, L"%d", d.loaded ? d.raids : 0);
    std::wstring v[3] = {d.loaded ? b1 : L"…", d.loaded ? frHours(d.togetherMin) : L"…", d.loaded ? b3 : L"…"};
    const wchar_t* l[3] = {T(L"вместе"), T(L"часов вместе"), T(L"рейдов")};
    for (int i = 0; i < 3; ++i) {
        RectF cr(c.X + FS(14) + i * (cw + FS(6)), cy, cw, FS(52));
        fillRound(g, P.dark ? Color(22, 255, 255, 255) : Color(14, 0, 0, 0), cr, FS(10));
        drawTextIn(g, v[i].c_str(), &fv, i < 2 ? frStColor(P, 2, 1) : P.text, RectF(cr.X, cr.Y + FS(5), cr.Width, FS(24)), 1);
        drawTextIn(g, l[i], &fs, P.muted, RectF(cr.X, cr.Y + FS(29), cr.Width, FS(16)), 1);
    }
}
static void frDrawMini(Graphics& g, const Pal& P, const std::vector<FrRow>& fr, REAL W0) {
    frDrawMiniCard(g, P, fr, W0, FS(FR_H), g_miniId, g_miniR);
}

static void frShowAdd();
static void frSendAdd(const std::wstring& id);
static void frSendAccept(const std::wstring& id);
static void frApplySize() {  // окно поменяло размер - пересчитать FR_W/FR_H и перерисовать
    RECT rc;
    GetClientRect(g_frWnd, &rc);
    FR_W = (int)lround(rc.right * 96.0 / g_frDpi);
    FR_H = (int)lround(rc.bottom * 96.0 / g_frDpi);
    int maxS = max(0, (int)(g_frContentH - g_frViewH));
    if (g_frScroll > maxS) g_frScroll = maxS;
    frScrollSync();
    frLayout(nullptr);
    frRepaint();
}
static void frToggleMax() {
    if (!g_frMax) {
        GetWindowRect(g_frWnd, &g_frRestore);
        MONITORINFO mi = {sizeof(mi)};
        GetMonitorInfoW(MonitorFromWindow(g_frWnd, MONITOR_DEFAULTTONEAREST), &mi);
        g_frMax = true;
        SetWindowPos(g_frWnd, nullptr, mi.rcWork.left, mi.rcWork.top, mi.rcWork.right - mi.rcWork.left, mi.rcWork.bottom - mi.rcWork.top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
    } else {
        g_frMax = false;
        SetWindowPos(g_frWnd, nullptr, g_frRestore.left, g_frRestore.top, g_frRestore.right - g_frRestore.left,
                     g_frRestore.bottom - g_frRestore.top, SWP_NOZORDER | SWP_NOACTIVATE);
    }
    DWORD corner = g_frMax ? 1 : 2;  // развернутое - без скругления
    DwmSetWindowAttribute(g_frWnd, 33, &corner, sizeof(corner));
    frApplySize();
    frCfgSave();
}
static int frEdgesAt(POINT cp) {  // клиентские координаты
    if (g_frMax) return 0;
    RECT rc;
    GetClientRect(g_frWnd, &rc);
    int z = (int)FS(6), e = 0;
    if (cp.x < z) e |= EDGE_L;
    if (cp.x >= rc.right - z) e |= EDGE_R;
    if (cp.y < z) e |= EDGE_T;
    if (cp.y >= rc.bottom - z) e |= EDGE_B;
    return e;
}

static void frClick(int idx) {
    if (idx < 0 || idx >= (int)g_frHits.size()) return;
    FrHit h = g_frHits[idx];
    switch (h.act) {
    case FA_CLOSE: waClose(g_frWnd); return;
    case FA_TAB0: case FA_TAB1:
        g_frTab = h.act - FA_TAB0;
        g_frScroll = 0;
        frScrollSync();
        break;
    case FA_LOGIN_STEAM: accPushLong([]() { accBrowserFlow(L"steam", false); }); break;
    case FA_LOGIN_DISCORD: accPushLong([]() { accBrowserFlow(L"discord", false); }); break;
    case FA_CANCEL: InterlockedExchange(&g_accCancel, 1); break;
    case FA_ADD: frAddToggle(!g_frAddMode); return;  // список друзей переворачивается в поиск игроков и обратно
    case AD_PROF: g_miniId.clear(); frOpenProfile(h.arg); break;
    case AD_ADD: frSendAdd(h.arg); break;
    case AD_ACCEPT: frSendAccept(h.arg); break;
    case AD_CANCEL: frSendCancel(h.arg); break;
    case FA_PADD: frSendAdd(h.arg); break;
    case FA_PACCEPT: frSendAccept(h.arg); break;
    case FA_PCANCEL: frSendCancel(h.arg); break;
    case FA_SEARCH:
        if (GetWindowTextLengthW(g_frEdAdd) > 0) SetWindowTextW(g_frEdAdd, L"");  // очистить поиск
        SetFocus(g_frEdAdd);
        break;
    case FA_ACCEPT: { auto id = h.arg; accPush([id]() { accSimple(L"/a/friends", "{\"act\":\"accept\",\"id\":\"" + u8(id) + "\"}", false); }); break; }
    case FA_DECLINE: { auto id = h.arg; accPush([id]() { accSimple(L"/a/friends", "{\"act\":\"decline\",\"id\":\"" + u8(id) + "\"}", false); }); break; }
    case FA_CANCELREQ: { auto id = h.arg; accPush([id]() { accSimple(L"/a/friends", "{\"act\":\"cancel\",\"id\":\"" + u8(id) + "\"}", false); }); break; }
    case FA_SUGADD: { auto n = h.arg; accPush([n]() { accSimple(L"/a/friends", "{\"act\":\"add\",\"nick\":\"" + jEsc(n) + "\"}", false); }); break; }
    case FA_REMOVE:
        if (g_frConfirmId == h.arg && GetTickCount64() - g_frConfirmAt < 4000) {
            auto id = h.arg;
            g_frConfirmId.clear();
            accPush([id]() { accSimple(L"/a/friends", "{\"act\":\"remove\",\"id\":\"" + u8(id) + "\"}", false); });
        } else {
            g_frConfirmId = h.arg;
            g_frConfirmAt = GetTickCount64();
            SetTimer(g_frWnd, 2, 4100, nullptr);
        }
        break;
    case FA_MENU: frFriendMenu(h.arg); return;
    case FA_CHAT: {
        std::wstring nick;
        accLock(); for (auto& r : g_fr) if (r.id == h.arg) nick = r.nick; accUnlock();
        dmOpen(h.arg, nick);
        return;
    }
    case FA_SECTION: { int k = _wtoi(h.arg.c_str()); if (k >= 0 && k < 6) g_frCollapsed[k] = !g_frCollapsed[k]; frCfgSave(); break; }
    case FA_PROFILE: case FA_AVATAR: g_miniId.clear(); frOpenProfile(h.arg); break;
    case FA_BADGE: return;  // значок - только подсказка
    case FA_DNDTIP: return;  // значок «не беспокоить» - только подсказка
    case FA_DND: dndSet(!g_dnd); return;
    case FA_UMENU: {  // меню своего ника: под шапкой, по левому краю аватарки
        POINT a = {(LONG)g_frUmX, (LONG)FS(6)}, b = {(LONG)(g_frUmX + FS(228)), (LONG)FS(62)};
        ClientToScreen(g_frWnd, &a); ClientToScreen(g_frWnd, &b);
        umToggle(g_frWnd, RECT{a.x, a.y, b.x, b.y}, 1);
        return;
    }
    case FA_ROW: break;  // нажатие на строку ничего не делает - профиль только по аватарке
    case FA_FAVHINT: g_frFavHint = false; frCfgSave(); break;
    case FA_MIN: waMin(g_frWnd); return;
    case FA_GJOIN: grpJoinByCode(); return;
    case FA_GROUP: { bool in; accLock(); in = g_grp.in; accUnlock(); if (in) grpShow(); else grpShowSettings(true); return; }
    case FA_MAX: frToggleMax(); return;
    case FA_PROFBACK: g_frProfId.clear(); g_frScroll = 0; frScrollSync(); break;
    case FA_COPYNICK: frCopyText(h.arg); break;
    case FA_REMOVEF: {
        std::wstring nick;
        accLock();
        nick = g_pf.nick;
        accUnlock();
        frRemoveFriend(h.arg, nick);
        break;
    }
    case FA_PLINK: if (!h.arg.empty()) ShellExecuteW(nullptr, L"open", h.arg.c_str(), nullptr, nullptr, SW_SHOWNORMAL); break;
    case FA_PLINKADD: { auto p = h.arg; accPushLong([p]() { accBrowserFlow(p, true); }); break; }
    case FA_CODE: frDoCode(); break;
    case FA_LINK: { auto p = h.arg; accPushLong([p]() { accBrowserFlow(p, true); }); break; }
    case FA_UNLINK: { auto p = h.arg; accPush([p]() { accSimple(L"/a/unlink", "{\"p\":\"" + u8(p) + "\"}", true); }); break; }
    case FA_LOGOUT:
        accPush([]() {
            apiCall(L"POST", L"/a/logout", "{}", nullptr);
            accClearLocal();
            logLine(L"аккаунт: выход");
            accSetMsg(L"Вы вышли из аккаунта", false);
        });
        break;
    case FA_NICK: showProfileDialog(g_frWnd); break;
    case FA_TOGSTRIP: g_frCfgStrip = !g_frCfgStrip; frCfgSave(); break;
    case FA_TOGRAID: g_frCfgRaid = !g_frCfgRaid; frCfgSave(); raidWake(); break;
    case FA_TOGSAMPLES: g_frCfgSamples = !g_frCfgSamples; frCfgSave(); break;
    case FA_OPENSAMPLES: {
        wchar_t dir[MAX_PATH];
        swprintf(dir, MAX_PATH, L"%ls\\raid_samples", g_cfgDir);
        CreateDirectoryW(dir, nullptr);
        ShellExecuteW(nullptr, L"open", dir, nullptr, nullptr, SW_SHOWNORMAL);
        break;
    }
    }
    frRepaint();
}

static LRESULT CALLBACK frEditProc(HWND e, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR) {
    if (msg == WM_KEYDOWN && wp == VK_RETURN) {
        if (e == g_frEdAdd) { if (g_frAddMode) { KillTimer(g_frWnd, 7); adSearchNow(); } }  // поиск друзей фильтруется сразу, игроков - Enter или пауза
        else frDoCode();
        frRepaint();
        return 0;
    }
    if (msg == WM_KEYDOWN && wp == VK_ESCAPE) {  // Esc: из добавления - в поиск, затем очистить, затем закрыть
        if (e == g_frEdAdd && g_frAddMode) { frAddToggle(false); return 0; }
        if (e == g_frEdAdd && GetWindowTextLengthW(e) > 0) { SetWindowTextW(e, L""); frRepaint(); return 0; }
        DestroyWindow(g_frWnd);
        return 0;
    }
    if (msg == WM_CHAR && (wp == L'\r' || wp == 27)) return 0;
    if (msg == WM_CHAR && e == g_frEdAdd && wp == L' ') return 0;
    return DefSubclassProc(e, msg, wp, lp);
}

static LRESULT CALLBACK frProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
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
            wxBegin(w, FS(1));
            frLayout(&g);
            wxEnd(g, rc.right, rc.bottom);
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
        if (HIWORD(wp) == EN_CHANGE && (HWND)lp == g_frEdAdd && g_frAddMode) { adPanelWheel(0); SetTimer(w, 7, 280, nullptr); }  // ищем, когда перестали печатать
        if (HIWORD(wp) == EN_CHANGE || HIWORD(wp) == EN_SETFOCUS || HIWORD(wp) == EN_KILLFOCUS) frRepaint();
        return 0;
    case WM_MOVE: wxFollow(w); break;
    case WM_TIMER:
        if (wp == 7) { KillTimer(w, 7); adSearchNow(); return 0; }
        if (wp == 9) { if (g_frHotAct == FA_BADGE) frRepaint(); else KillTimer(w, 9); return 0; }  // перелив подсказки значка
        if (wp == 8) {  // плавный доезд прокрутки списка к цели (экспоненциальное сглаживание по времени - ровно при любом fps)
            int maxS = max(0, (int)(g_frContentH - g_frViewH));  // предел мог измениться (список обновился)
            if (g_frScrollTo > maxS) g_frScrollTo = (float)maxS;
            float dd = g_frScrollTo - g_frScrollF;
            if (fabsf(dd) < 0.5f) { g_frScrollF = g_frScrollTo; g_frScroll = (int)lroundf(g_frScrollF); KillTimer(w, 8); g_frScrollT0 = 0; }
            else {
                ULONGLONG now2 = GetTickCount64();
                float dt = g_frScrollT0 ? (float)(now2 - g_frScrollT0) : 16.0f; g_frScrollT0 = now2;
                if (dt > 80) dt = 80;
                g_frScrollF += dd * (1.0f - expf(-dt / 49.0f));
                g_frScroll = (int)lroundf(g_frScrollF);
            }
            frRepaint();
            return 0;
        }
        if (wp == WX_TIMER) { wxTick(w); return 0; }
        frRepaint();  // статусы, сообщения
        return 0;
    case WM_MOUSEMOVE: {
        REAL x = (short)LOWORD(lp), y = (short)HIWORD(lp);
        if (g_frMovePress) {
            POINT c; GetCursorPos(&c);
            if (abs(c.x - g_frMovePt.x) > GetSystemMetrics(SM_CXDRAG) || abs(c.y - g_frMovePt.y) > GetSystemMetrics(SM_CYDRAG)) {
                g_frMovePress = false;
                ReleaseCapture();
                SendMessageW(w, WM_NCLBUTTONDOWN, HTCAPTION, MAKELPARAM(c.x, c.y));
            }
            return 0;
        }
        if (g_frSizing) {  // меняем размер окна
            POINT c;
            GetCursorPos(&c);
            int dx = c.x - g_frSizePt.x, dy = c.y - g_frSizePt.y;
            RECT r = g_frSizeRc;
            int mw = (int)FS(FR_MINW), mh = (int)FS(FR_MINH);
            if (g_frSizing & EDGE_R) r.right = max(r.left + mw, (LONG)(g_frSizeRc.right + dx));
            if (g_frSizing & EDGE_B) r.bottom = max(r.top + mh, (LONG)(g_frSizeRc.bottom + dy));
            if (g_frSizing & EDGE_L) r.left = min(r.right - mw, (LONG)(g_frSizeRc.left + dx));
            if (g_frSizing & EDGE_T) r.top = min(r.bottom - mh, (LONG)(g_frSizeRc.top + dy));
            SetWindowPos(w, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOZORDER | SWP_NOACTIVATE);
            frApplySize();
            UpdateWindow(w);
            return 0;
        }
        if (!g_frDragId.empty()) {  // перетаскивание друга
            POINT c = {(LONG)x, (LONG)y};
            if (!g_frDragging && (abs(c.x - g_frDragPt.x) > 5 || abs(c.y - g_frDragPt.y) > 5)) {
                g_frDragging = true;
                g_miniId.clear();
            }
            if (g_frDragging) {
                g_frDragX = x;
                g_frDragY = y;
                // у краев списка - прокрутка
                RECT rc;
                GetClientRect(w, &rc);
                int maxS = max(0, (int)(g_frContentH - g_frViewH));
                if (y < FS(140)) { g_frScroll = max(0, g_frScroll - (int)FS(8)); frScrollSync(); }
                else if (y > rc.bottom - FS(30)) { g_frScroll = min(maxS, g_frScroll + (int)FS(8)); frScrollSync(); }
                SetCursor(LoadCursorW(nullptr, IDC_SIZEALL));
                frRepaint();
            }
            return 0;
        }
        frLayout(nullptr);
        int h = -1;
        for (int i = (int)g_frHits.size() - 1; i >= 0; --i)
            if (g_frHits[i].r.Contains(x, y)) { h = i; break; }
        int ha = h >= 0 ? g_frHits[h].act : 0;
        std::wstring hs = h >= 0 ? g_frHits[h].arg : L"";
        g_frHot = h;
        if (ha != g_frHotAct || hs != g_frHotArg) {
            g_frHotAct = ha; g_frHotArg = hs; frRepaint();
            if (ha == FA_BADGE) SetTimer(w, 9, 33, nullptr); else KillTimer(w, 9);  // перелив подсказки значка - плавно по таймеру
        }
        TRACKMOUSEEVENT t = {sizeof(t), TME_LEAVE, w, 0};
        TrackMouseEvent(&t);
        int e = frEdgesAt(POINT{(LONG)x, (LONG)y});
        SetCursor(LoadCursorW(nullptr, e ? edgeCursor(e) : (h >= 0 && ha != FA_ROW) ? IDC_HAND : IDC_ARROW));
        return 0;
    }
    case WM_MOUSELEAVE:
        if (g_frHotAct && !g_frSizing && g_frDragId.empty()) { g_frHot = -1; g_frHotAct = 0; g_frHotArg.clear(); KillTimer(w, 9); frRepaint(); }
        return 0;
    case WM_SETCURSOR:
        if ((HWND)wp == w && LOWORD(lp) == HTCLIENT) return TRUE;  // курсор ставим сами в WM_MOUSEMOVE (в поле ввода - свой)
        break;
    case WM_LBUTTONUP: {
        if (g_frMovePress) { g_frMovePress = false; ReleaseCapture(); return 0; }
        if (g_frSizing) { ReleaseCapture(); return 0; }
        int pa = g_frPressAct;
        std::wstring pg = g_frPressArg;
        g_frPressAct = 0;
        g_frPressArg.clear();
        auto clickIfSame = [&](REAL x, REAL y) {  // отпустили над тем же, что нажимали - срабатывает
            if (!pa) return;
            frLayout(nullptr);
            for (int i = (int)g_frHits.size() - 1; i >= 0; --i)
                if (g_frHits[i].r.Contains(x, y)) {
                    if (g_frHits[i].act == pa && g_frHits[i].arg == pg) frClick(i);
                    break;
                }
        };
        if (g_frDragId.empty()) {
            if (GetCapture() == w) ReleaseCapture();
            clickIfSame((short)LOWORD(lp), (short)HIWORD(lp));
            return 0;
        }
        if (!g_frDragId.empty()) {
            REAL x = (short)LOWORD(lp), y = (short)HIWORD(lp);
            std::wstring id = g_frDragId;
            bool was = g_frDragging;
            g_frDragId.clear();
            g_frDragging = false;
            ReleaseCapture();
            if (was) {
                bool inZone = g_frFavZone.Contains(x, y);
                if (inZone && !frIsFav(id)) frSetFav(id, true);
                else if (!inZone && frIsFav(id)) frSetFav(id, false);  // вытащили из избранных
            } else if (pa == FA_AVATAR) {
                clickIfSame(x, y);  // просто нажали на аватарку - профиль
            }
            frRepaint();
        }
        return 0;
    }
    case WM_CAPTURECHANGED:
        g_frMovePress = false;
        if (g_frSizing) { g_frSizing = 0; frCfgSave(); }
        if (!g_frDragId.empty()) { g_frDragId.clear(); g_frDragging = false; frRepaint(); }
        return 0;
    case WM_LBUTTONDBLCLK: {  // двойной щелчок по пустому месту шапки - развернуть
        REAL x = (short)LOWORD(lp), y = (short)HIWORD(lp);
        frLayout(nullptr);
        bool onHit = false;
        for (auto& hh : g_frHits) if (hh.r.Contains(x, y)) { onHit = true; break; }
        int top = -1;  // верхняя зона под курсором: аватарка, «⋯», значок перекрывают строку
        for (int i = (int)g_frHits.size() - 1; i >= 0; --i) if (g_frHits[i].r.Contains(x, y)) { top = i; break; }
        if (top >= 0 && g_frHits[top].act == FA_ROW) {  // двойной щелчок по строке друга - чат с ним
            std::wstring id = g_frHits[top].arg, nick;
            accLock(); for (auto& r : g_fr) if (r.id == id) nick = r.nick; accUnlock();
            if (!g_frDragId.empty()) { g_frDragId.clear(); g_frDragging = false; if (GetCapture() == w) ReleaseCapture(); }
            if (!nick.empty()) dmOpen(id, nick);
            return 0;
        }
        if (y < FS(70) && !onHit && !frEdgesAt(POINT{(LONG)x, (LONG)y})) frToggleMax();
        else SendMessageW(w, WM_LBUTTONDOWN, wp, lp);  // быстрый второй щелчок по кнопке - обычное нажатие
        return 0;
    }
    case WM_MOUSEWHEEL: {
        int d = GET_WHEEL_DELTA_WPARAM(wp);
        if (g_frAddMode) { adPanelWheel(d); frRepaint(); return 0; }
        int maxS = max(0, (int)(g_frContentH - g_frViewH));
        // плавный инерционный скролл: двигаем цель, к ней доезжаем по таймеру 8
        g_frScrollTo -= (float)d / WHEEL_DELTA * FS(90);
        if (g_frScrollTo < 0) g_frScrollTo = 0;
        if (g_frScrollTo > maxS) g_frScrollTo = (float)maxS;
        SetTimer(w, 8, 16, nullptr);
        return 0;
    }
    case WM_LBUTTONDOWN: {
        REAL x = (short)LOWORD(lp), y = (short)HIWORD(lp);
        {   // новогоднее оформление: снег с нажатой кнопки или строки
            const RectF* best = nullptr;
            for (auto& h : g_frHits) if (h.r.Contains(x, y) && (!best || h.r.Width * h.r.Height < best->Width * best->Height)) best = &h.r;
            if (best) wxBurstAt(w, POINT{(LONG)x, (LONG)y}, best);
        }
        if (int e = frEdgesAt(POINT{(LONG)x, (LONG)y})) {
            g_frSizing = e;
            GetCursorPos(&g_frSizePt);
            GetWindowRect(w, &g_frSizeRc);
            SetCapture(w);
            return 0;
        }
        frLayout(nullptr);
        int h = -1;
        for (int i = (int)g_frHits.size() - 1; i >= 0; --i)
            if (g_frHits[i].r.Contains(x, y)) { h = i; break; }
        g_frPressAct = h >= 0 ? g_frHits[h].act : 0;
        g_frPressArg = h >= 0 ? g_frHits[h].arg : L"";
        if (h >= 0 && (g_frHits[h].act == FA_ROW || g_frHits[h].act == FA_AVATAR)) {
            // строка или аватарка друга: зажали - можно перетащить в избранные; отпустили на месте - нажатие
            g_frDragId = g_frHits[h].arg;
            g_frDragging = false;
            g_frDragPt = POINT{(LONG)x, (LONG)y};
            g_frDragX = x;
            g_frDragY = y;
            SetCapture(w);
            return 0;
        }
        if (h >= 0) {
            SetCapture(w);  // действие - при отпускании (WM_LBUTTONUP)
            return 0;
        } else {
            SetFocus(w);  // перемещение окна - системой только после сдвига мыши: нажатие без движения не замораживает снег
            GetCursorPos(&g_frMovePt);
            g_frMovePress = true;
            SetCapture(w);
        }
        return 0;
    }
    case WM_RBUTTONUP: {  // правая кнопка по другу - меню
        REAL x = (short)LOWORD(lp), y = (short)HIWORD(lp);
        frLayout(nullptr);
        for (int i = (int)g_frHits.size() - 1; i >= 0; --i)
            if (g_frHits[i].r.Contains(x, y)) {
                int a = g_frHits[i].act;
                if ((a == FA_ROW || a == FA_MENU || a == FA_AVATAR) && g_frHits[i].arg != L"me") frFriendMenu(g_frHits[i].arg);
                break;
            }
        return 0;
    }
    case WM_ACC_UPDATE:
        frRepaint();
        return 0;
    case WM_CLOSE: waClose(w); return 0;
    case WM_DESTROY:
        g_frWnd = nullptr;
        g_frSizing = 0;
        g_frDragId.clear();
        g_frDragging = false;
        g_frProfId.clear();
        g_frEdAdd = g_frEdCode = nullptr;
        return 0;
    }
    return DefWindowProcW(w, msg, wp, lp);
}

static void showFriends() {
    if (g_frWnd) {
        bringFront(g_frWnd);
        return;
    }
    static bool reg = false;
    if (!reg) {
        WNDCLASSEXW wc = {};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = frProc;
        wc.hInstance = g_inst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hIcon = g_iconBig;
        wc.hIconSm = g_iconSmall;
        wc.style = CS_DROPSHADOW | CS_DBLCLKS;
        wc.lpszClassName = L"ArcSyncFriends_horr1zzon";
        RegisterClassExW(&wc);
        reg = true;
    }
    HDC sdc = GetDC(nullptr);
    g_frDpi = GetDeviceCaps(sdc, LOGPIXELSY);
    g_profDpi = g_frDpi;  // dlgChrome рисует рамку в масштабе PS()
    ReleaseDC(nullptr, sdc);
    const Pal& P = pal();
    if (g_frBrush) DeleteObject(g_frBrush);
    g_frBrush = CreateSolidBrush(RGB(P.chip.GetR(), P.chip.GetG(), P.chip.GetB()));
    if (g_frFont) DeleteObject(g_frFont);
    g_frFont = CreateFontW(-(int)FS(15), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                           DEFAULT_PITCH, g_gdiFace);
    RECT wa;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    FR_W = min(FR_W, (int)((wa.right - wa.left) * 96.0 / g_frDpi));
    FR_H = min(FR_H, (int)((wa.bottom - wa.top) * 96.0 / g_frDpi));
    int ww = (int)FS(FR_W), wh = (int)FS(FR_H);
    // обычное окно (не поверх других программ, 11.12)
    g_frPrefetchN = 0;
    g_frWnd = CreateWindowExW(WS_EX_APPWINDOW, L"ArcSyncFriends_horr1zzon", T(L"Lockstep - друзья"), WS_POPUP | WS_MINIMIZEBOX | WS_CLIPCHILDREN,
                              wa.left + (wa.right - wa.left - ww) / 2, wa.top + (wa.bottom - wa.top - wh) / 2, ww, wh, nullptr, nullptr, g_inst,
                              nullptr);
    if (!g_frWnd) return;
    dlgFrame(g_frWnd, P);
    auto mk = [&](int limit) {
        HWND e = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | ES_AUTOHSCROLL | WS_TABSTOP, 0, 0, 10, 10, g_frWnd, nullptr, g_inst, nullptr);
        edMenu(e);
        SendMessageW(e, WM_SETFONT, (WPARAM)g_frFont, TRUE);
        SendMessageW(e, EM_LIMITTEXT, limit, 0);
        SetWindowSubclass(e, frEditProc, 1, 0);
        return e;
    };
    g_frEdAdd = mk(20);
    g_frEdCode = mk(24);
    g_frHot = -1;
    g_frHotAct = 0;
    g_frHotArg.clear();
    g_frScroll = 0;
    frScrollSync();
    g_frTab = 0;
    g_frMax = false;
    g_frAddMode = false;
    SetTimer(g_frWnd, 1, 1000, nullptr);
    frLayout(nullptr);  // расставить поля ввода
    waIn(g_frWnd);
    ShowWindow(g_frWnd, SW_SHOWNORMAL);
    bringFront(g_frWnd);
    if (accLoggedIn()) {
        accPushLoad([]() { accFetchMe(); accFetchSuggest(); accNotify(); }); hbKick();
    }
}

