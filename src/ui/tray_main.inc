static void updStart();

static void trayAdd() {
    g_nid = {};
    g_nid.cbSize = sizeof(g_nid);
    g_nid.hWnd = g_hwnd;
    g_nid.uID = 1;
    g_nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    g_nid.uCallbackMessage = WM_TRAY;
    g_nid.hIcon = g_iconSmall;
    trayTipText(g_nid.szTip, 128);
    Shell_NotifyIconW(NIM_ADD, &g_nid);
}

static void quitApp() {
    cfgSave();
    statsStop();
    if (g_set) DestroyWindow(g_set);
    Shell_NotifyIconW(NIM_DELETE, &g_nid);
    DestroyWindow(g_hwnd);
}

// «Сбросить расположение оверлеев»: показать таймер, друзей и рейд и поставить их столбиком по центру экрана
static void resetOverlaysLayout() {
    g_hidden = false;
    if (g_timerHidden) {
        g_timerHidden = false;
        WritePrivateProfileStringW(L"overlay", L"timerhidden", L"0", g_cfgPath);
        if (!cfg.mergeDock) panelTimerHidden(false);  // в единой панели раскладку держит mergeLayout
    }
    friendsOverlaySet(true);  // оверлей друзей показан
    g_rsHidden = false;        // оверлей рейда показан
    g_pnDock = 0; panelCfgSaveDock(); g_pnWideF = 1.0f;  // друзья - откреплены, ширина по умолчанию
    g_rsDock = 0; g_rsDockTo = 0; g_rsDockOff = 0; g_rsScale = 0;  // рейд - откреплён, размер по умолчанию

    RECT tr; GetWindowRect(g_hwnd, &tr);
    int tw = tr.right - tr.left, th = tr.bottom - tr.top;
    REAL fk = panelFreeK();
    int fw = (int)(280 * fk), fh = panelH();
    int rw = (int)(280 * fk), rh = (int)((RS_TOP + g_rsRowsU * 22 + 6) * fk);
    int gap = (int)(10 * fk);
    MONITORINFO mi = {sizeof(mi)};
    GetMonitorInfoW(MonitorFromWindow(g_hwnd, MONITOR_DEFAULTTOPRIMARY), &mi);
    RECT wa = mi.rcWork;
    int cx = (wa.left + wa.right) / 2;
    int totalH = th + gap + fh + gap + rh;
    int top = (wa.top + wa.bottom) / 2 - totalH / 2;
    if (top < wa.top + 8) top = wa.top + 8;

    cfg.x = cx - tw / 2; cfg.y = top;
    SetWindowPos(g_hwnd, nullptr, cfg.x, cfg.y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    cfgSave();
    g_pnX = cx - fw / 2; g_pnY = top + th + gap; panelCfgSave();
    g_rsX = cx - rw / 2; g_rsY = top + th + gap + fh + gap; raidCfgSave();
    g_stSig.clear(); g_rsSig.clear();
    updateVisibility(GetTickCount64());
    flash(T(L"расположение оверлеев сброшено"), 1500);
}

static void doAction(int a) {
    wchar_t buf[64];
    switch (a) {
    case A_LOCK:
        cfg.locked = !cfg.locked;
        logLine(L"%ls", cfg.locked ? L"закреплен" : L"откреплен");
        flash(cfg.locked ? L"закреплен" : L"свободное перемещение");
        applyStyle();
        layout();  // подсказка и шестеренка появляются только в режиме перемещения
        break;
    case A_HIDE:
        // общий гейт показа/скрытия всех оверлеев. Индивидуально скрытые (таймер g_timerHidden,
        // рейд g_rsHidden, друзья) остаются скрытыми при «показать всё»: их возвращает свой бинд
        // или «Сбросить расположение оверлеев». Раньше «показать всё» принудительно возвращало таймер.
        g_hidden = !g_hidden;
        updateVisibility(GetTickCount64());
        break;
    case A_HIDETIMER:
        g_timerHidden = !g_timerHidden;
        WritePrivateProfileStringW(L"overlay", L"timerhidden", g_timerHidden ? L"1" : L"0", g_cfgPath);
        if (!g_timerHidden) g_hidden = false;
        updateVisibility(GetTickCount64());
        if (cfg.mergeDock) mergeTimerHidden(g_timerHidden);  // единая панель: блок уезжает на сохранённое свободное место и обратно
        else panelTimerHidden(g_timerHidden);
        break;
    case A_SOUND:
        cfg.sound = !cfg.sound;
        flash(cfg.sound ? L"звук вкл" : L"звук выкл");
        break;
    case A_RESYNC:
        InterlockedExchange(&g_synced, 0);
        InterlockedExchange(&g_syncing, 1);
        SetEvent(g_wake);
        flash(L"синхронизация...", 1200);
        break;
    case A_BIGGER:
    case A_SMALLER:
        // короткое нажатие - шаг 1%; удержание дольше 0,3 с - плавно (см. TIMER_HOLD)
        setScaleCentered(cfg.scale + ((a == A_BIGGER) ? 1 : -1));
        swprintf(buf, 64, T(L"размер %d%%"), cfg.scale);
        flash(buf);
        g_holdAction = a;
        g_holdVk = g_lastHotkeyVk ? g_lastHotkeyVk : g_act[a].vk;
        g_holdStart = g_holdLast = GetTickCount64();
        g_holdRepeating = false;
        SetTimer(g_hwnd, TIMER_HOLD, 30, nullptr);
        break;
    case A_FAINTER:
    case A_STRONGER:
        cfg.opacity += (a == A_STRONGER) ? 5 : -5;
        if (cfg.opacity < 30) cfg.opacity = 30;
        if (cfg.opacity > 100) cfg.opacity = 100;
        ovSyncPend();
        swprintf(buf, 64, T(L"видимость %d%%"), cfg.opacity);
        flash(buf);
        break;
    case A_FRIENDS:
        friendsPanelToggle();
        break;
    case A_RAID:
        raidOverlayToggle();
        break;
    case A_CDVIEW: cdToggleView(); break;
    case A_CDSTART: cdStartStop(); break;
    case A_DND: dndSet(!g_dnd); return;
    case A_FRWIN: showFriends(); return;
    case A_MERGE:
        cfg.mergeDock = !cfg.mergeDock;
        writeInt(L"mergedock", cfg.mergeDock);
        g_mergeKick = true;  // переключение проигрывается анимацией, не снапом
        g_mergeToggleT0 = GetTickCount64();  // короткий перелив яркости на момент переключения
        applyMergeDock();
        flash(cfg.mergeDock ? L"единая панель вкл" : L"единая панель выкл");
        if (g_set) InvalidateRect(g_set, nullptr, FALSE);
        break;
    case A_SETTINGS:
        openSettings();
        return;
    case A_QUIT:
        if (grpQuitAsk()) quitApp();
        return;
    }
    cfgSave();
    renderOverlay();
}

// Быстрые позиции: на том мониторе, где сейчас оверлей
static void moveToPosition(int k) {
    MONITORINFO mi = {};
    mi.cbSize = sizeof(mi);
    GetMonitorInfoW(MonitorFromWindow(g_hwnd, MONITOR_DEFAULTTONEAREST), &mi);
    RECT a = mi.rcWork;
    int mg = px(16);
    int cx = (a.left + a.right - W) / 2;
    int xs[3] = {a.left + mg, cx, a.right - W - mg};
    cfg.x = xs[k % 3];
    cfg.y = k < 3 ? a.top + mg : a.bottom - H - mg;
    layout();
    cfgSave();
}

// --- меню значка в трее в стиле приложения ---
// Свое всплывающее окно вместо системного меню: шапка с версией и точностью времени, иконки, переключатели,
// секунда старта и позиция на экране - прямо в меню, без подменю. Переключатели меню не закрывают.
enum { MK_ITEM, MK_TOGGLE, MK_SEP, MK_TARGET, MK_POS, MK_TILE, MK_LABEL };  // MK_TILE - плитка быстрого переключателя (идут подряд, сеткой по 3)
struct MRow { int kind, cmd, act; const wchar_t* text; wchar_t icon; bool danger; };
struct MHit { RectF r; int cmd; int row; };
static HWND g_tm;
static bool g_tmDone = false, g_tmAuto = false;
static int g_tmHot = -1, g_tmAlpha = 0, g_tmCmd = 0, g_tmRows = 0, g_tmHits = 0;
static MRow g_tmRow[24];
static MHit g_tmHit[40];
static const REAL TM_W = 350, TM_HEAD = 58, TM_ROW = 36, TM_SEP = 9, TM_PAD = 8, TM_TILE = 78, TM_TGAP = 6, TM_LBL = 26;

static REAL tmRowH(const MRow& r) { return r.kind == MK_SEP ? TM_SEP : r.kind == MK_POS ? 44 : r.kind == MK_LABEL ? TM_LBL : r.kind == MK_TARGET ? 40 : TM_ROW; }
static int tmTileRun(int i) { int n = 0; while (i + n < g_tmRows && g_tmRow[i + n].kind == MK_TILE) ++n; return n; }
static REAL tmTilesH(int n) { int rows = (n + 2) / 3; return rows * TM_TILE + (rows - 1) * TM_TGAP + 4; }
static REAL tmHeight() {
    REAL h = TM_HEAD + TM_PAD;
    for (int i = 0; i < g_tmRows; ++i) {
        if (g_tmRow[i].kind == MK_TILE) { int n = tmTileRun(i); h += tmTilesH(n); i += n - 1; continue; }
        h += tmRowH(g_tmRow[i]);
    }
    return h + TM_PAD;
}
// плитка в стиле «Плитки»: графит с тонкой рамкой, включённая - залита синим
static Color tmLerp(const Color& a, const Color& b, float t) {
    return Color((BYTE)(a.GetA() + (b.GetA() - a.GetA()) * t), (BYTE)(a.GetR() + (b.GetR() - a.GetR()) * t), (BYTE)(a.GetG() + (b.GetG() - a.GetG()) * t), (BYTE)(a.GetB() + (b.GetB() - a.GetB()) * t));
}
static void tileDraw(Graphics& g, const RectF& r, bool on, bool hot, REAL rad);
// плитка с долей включения k: под ней выключенная, сверху включённая с прозрачностью k
static void tileDrawK(Graphics& g, const RectF& r, float k, bool hot, REAL rad) {
    if (k <= 0.01f) { tileDraw(g, r, false, hot, rad); return; }
    if (k >= 0.99f) { tileDraw(g, r, true, hot, rad); return; }
    tileDraw(g, r, false, hot, rad);
    BYTE a = (BYTE)(255 * k);
    fillRound(g, Color((BYTE)(60 * k), 59, 130, 246), RectF(r.X, r.Y + PS(3), r.Width, r.Height), rad);
    LinearGradientBrush b(PointF(r.X, r.Y - 1), PointF(r.GetRight(), r.GetBottom() + 1), Color(a, 64, 136, 248), Color(a, 40, 92, 192));
    GraphicsPath p; roundPath(p, r.X, r.Y, r.Width, r.Height, rad); g.FillPath(&b, &p);
    strokeRound(g, Color((BYTE)((hot ? 255 : 220) * k), 96, 156, 255), 1.0f, r, rad);
}
static void tileDraw(Graphics& g, const RectF& r, bool on, bool hot, REAL rad) {
    if (on) {
        fillRound(g, Color(60, 59, 130, 246), RectF(r.X, r.Y + PS(3), r.Width, r.Height), rad);  // мягкое свечение снизу
        LinearGradientBrush b(PointF(r.X, r.Y - 1), PointF(r.GetRight(), r.GetBottom() + 1), Color(255, 64, 136, 248), Color(255, 40, 92, 192));
        GraphicsPath p; roundPath(p, r.X, r.Y, r.Width, r.Height, rad); g.FillPath(&b, &p);
        strokeRound(g, Color(hot ? 255 : 220, 96, 156, 255), 1.0f, r, rad);
        Pen hl(Color(60, 255, 255, 255), 1.0f); g.DrawLine(&hl, r.X + rad, r.Y + 1, r.GetRight() - rad, r.Y + 1);
    } else {
        LinearGradientBrush b(PointF(0, r.Y - 1), PointF(0, r.GetBottom() + 1), hot ? Color(255, 36, 39, 46) : Color(255, 29, 31, 37), hot ? Color(255, 28, 30, 36) : Color(255, 24, 25, 30));
        GraphicsPath p; roundPath(p, r.X, r.Y, r.Width, r.Height, rad); g.FillPath(&b, &p);
        strokeRound(g, hot ? Color(255, 56, 60, 68) : Color(255, 40, 43, 50), 1.0f, r, rad);
    }
}
// анимация плиток (14.12): цвет включения переливается ~180 мс, нажатие - плитка проседает и пружинит обратно
static float g_tmOnK[24];             // текущая доля «включено» 0..1 по строке
static int g_tmPressRow = -1;         // какая плитка нажата
static ULONGLONG g_tmPressAt = 0, g_tmRelAt = 0;
static bool tmOn(int cmd);
static float tmPressK(int row) {      // 0 - обычный размер, 1 - сильнее всего вдавлена
    if (row != g_tmPressRow) return 0;
    ULONGLONG now = GetTickCount64();
    if (!g_tmRelAt) return min(1.0f, (now - g_tmPressAt) / 70.0f);
    float t = (now - g_tmRelAt) / 260.0f;
    if (t >= 1) return 0;
    return (float)(cos(t * 3.14159265 * 1.5) * (1 - t));  // отпустили: возвращается с лёгким перелётом
}
static bool tmAnimating() {
    for (int i = 0; i < g_tmRows; ++i) if (g_tmRow[i].kind == MK_TILE && fabsf(g_tmOnK[i] - (tmOn(g_tmRow[i].cmd) ? 1.0f : 0.0f)) > 0.001f) return true;
    return g_tmPressRow >= 0 && (!g_tmRelAt || GetTickCount64() - g_tmRelAt < 260);
}
static bool tmOn(int cmd) {
    switch (cmd) {
    case ID_LOCK: return !cfg.locked;
    case ID_HIDE: return g_hidden;
    case ID_HIDETIMER: return g_timerHidden;
    case ID_HIDEFR: return !g_frCfgStrip;
    case ID_DND: return g_dnd;
    case ID_SOUND: return cfg.sound != 0;
    case ID_AUTOSTART: return g_tmAuto;
    }
    return false;
}
static void tmDrawIcon(Graphics& g, wchar_t ic, REAL x, REAL cy, const Color& c) {
    if (!g_ffIcon || !ic) return;
    Font f(g_ffIcon, PS(15), FontStyleRegular, UnitPixel);
    wchar_t s[2] = {ic, 0};
    drawTextIn(g, s, &f, c, RectF(x, cy - PS(12), PS(24), PS(24)), 1);
}
static void tmToggle(Graphics& g, const Pal& P, REAL x, REAL cy, bool on, bool hot) {
    RectF tr(x, cy - PS(9), PS(32), PS(18));
    fillRound(g, on ? Color(255, 59, 130, 246) : (hot ? Color(255, 52, 55, 63) : Color(255, 42, 44, 51)), tr, PS(9));
    SolidBrush kb(on ? Color(255, 255, 255, 255) : Color(255, 123, 128, 138));
    REAL kd = PS(12), kx = on ? tr.GetRight() - PS(3) - kd : tr.X + PS(3);
    g.FillEllipse(&kb, kx, cy - kd / 2, kd, kd);
}
// раскладка + отрисовка (g == nullptr - только посчитать области нажатия)
static void tmLayout(Graphics* g) {
    const Pal& P = pal();
    g_tmHits = 0;
    Font fi(g_ffUI, PS(14), FontStyleRegular, UnitPixel), fk(g_ffUI, PS(12.5f), FontStyleRegular, UnitPixel),
        fc(g_ffSemi, PS(12.5f), g_semiStyle, UnitPixel);
    if (g) {
        RECT rc;
        GetClientRect(g_tm, &rc);
        {  // фон «Плитки»: графит сверху светлее
            LinearGradientBrush bgb(PointF(0, -1), PointF(0, (REAL)rc.bottom + 1), Color(255, 22, 24, 29), Color(255, 16, 17, 20));
            g->FillRectangle(&bgb, 0, 0, rc.right, rc.bottom);
        }
        LinearGradientBrush fb(PointF(0, -1), PointF(0, (REAL)rc.bottom + 1), P.dark ? Color(60, 255, 255, 255) : Color(50, 0, 0, 0),
                               P.dark ? Color(14, 255, 255, 255) : Color(20, 0, 0, 0));
        Pen bp(&fb, 1.0f);
        g->DrawRectangle(&bp, 0.5f, 0.5f, (REAL)rc.right - 1.0f, (REAL)rc.bottom - 1.0f);
        // шапка
        drawLogo(*g, PS(14), PS(13), PS(32));
        Font fh(g_ffSemi, PS(15), g_semiStyle, UnitPixel), fs(g_ffUI, PS(12), FontStyleRegular, UnitPixel);
        drawTextIn(*g, L"Lockstep", &fh, P.text, RectF(PS(56), PS(11), PS(200), PS(20)));
        wchar_t sub[96];
        if (g_synced) swprintf(sub, 96, T(L"%ls · точное время ±%ld мс"), appVer(), (long)g_errMs);
        else swprintf(sub, 96, T(L"%ls · нет связи с NTP"), appVer());
        REAL dx = PS(56);
        SolidBrush db(g_synced ? P.go : P.warn);
        g->FillEllipse(&db, dx, PS(37), PS(7), PS(7));
        drawTextIn(*g, sub, &fs, P.muted, RectF(dx + PS(12), PS(31), PS(260), PS(18)));
        SolidBrush lb(P.border);
        g->FillRectangle(&lb, PS(1), PS(TM_HEAD) - PS(1), PS(TM_W) - PS(2), PS(1));
    }
    REAL y = PS(TM_HEAD + TM_PAD), x0 = PS(TM_PAD), x1 = PS(TM_W - TM_PAD);
    for (int i = 0; i < g_tmRows; ++i) {
        const MRow& r = g_tmRow[i];
        REAL h = PS(tmRowH(r)), cy = y + h / 2;
        if (r.kind == MK_LABEL) {  // подпись раздела мелкими заглавными
            if (g) {
                Font fl(g_ffSemi, PS(10.5f), g_semiStyle, UnitPixel);
                std::wstring up = T(r.text);
                for (auto& ch : up) ch = towupper(ch);
                drawTextIn(*g, up.c_str(), &fl, Color(255, 108, 113, 123), RectF(x0 + PS(8), y + PS(8), x1 - x0, PS(16)));
            }
            y += h;
            continue;
        }
        if (r.kind == MK_TILE) {  // сетка плиток по 3
            int n = tmTileRun(i);
            REAL tw = (x1 - x0 - PS(4) - 2 * PS(TM_TGAP)) / 3;
            Font ft(g_ffUI, PS(12), FontStyleRegular, UnitPixel), fsm(g_ffUI, PS(10.5f), FontStyleRegular, UnitPixel);
            for (int k = 0; k < n; ++k) {
                const MRow& t = g_tmRow[i + k];
                RectF tr(x0 + PS(2) + (k % 3) * (tw + PS(TM_TGAP)), y + (k / 3) * PS(TM_TILE + TM_TGAP), tw, PS(TM_TILE));
                int hi = g_tmHits;
                if (g_tmHits < 40) g_tmHit[g_tmHits++] = {tr, t.cmd, i + k};
                if (!g) continue;
                bool hh = g_tmHot == hi;
                float kk = g_tmOnK[i + k];
                bool on = kk >= 0.5f; (void)on;
                {   // нажатие: плитка чуть уменьшается к центру
                    float pk = tmPressK(i + k);
                    REAL dx = tr.Width * 0.035f * pk, dy = tr.Height * 0.035f * pk;
                    tr = RectF(tr.X + dx, tr.Y + dy, tr.Width - 2 * dx, tr.Height - 2 * dy);
                }
                tileDrawK(*g, tr, kk, hh, PS(10));
                Color tc = tmLerp(P.text, Color(255, 255, 255, 255), kk), sc = tmLerp(Color(255, 108, 113, 123), Color(255, 212, 227, 255), kk);
                if (g_ffIcon && t.icon) {
                    Font fi2(g_ffIcon, PS(14), FontStyleRegular, UnitPixel);
                    wchar_t ic2[2] = {t.icon, 0};
                    drawTextIn(*g, ic2, &fi2, tmLerp(withA(P.text, 200), tc, kk), RectF(tr.X + PS(8), tr.Y + PS(6), PS(20), PS(18)), 0);
                }
                REAL bottomH = 0;
                if (t.act >= 0 && g_act[t.act].vk) {
                    wchar_t name[64];
                    hotkeyName(g_act[t.act].mods, g_act[t.act].vk, name, 64);
                    drawTextFit(*g, name, &fsm, sc, RectF(tr.X + PS(9), tr.GetBottom() - PS(17), tr.Width - PS(14), PS(14)), 0);
                    bottomH = PS(15);
                }
                StringFormat sf; sf.SetTrimming(StringTrimmingEllipsisWord);
                SolidBrush tb(tc);
                RectF txr(tr.X + PS(9), tr.Y + PS(27), tr.Width - PS(13), tr.Height - PS(29) - bottomH);
                g->DrawString(T(t.text), -1, &ft, txr, &sf, &tb);
            }
            y += PS(tmTilesH(n));
            i += n - 1;
            continue;
        }
        if (r.kind == MK_SEP) {
            if (g) {
                SolidBrush lb(P.border);
                g->FillRectangle(&lb, x0 + PS(8), cy, x1 - x0 - PS(16), PS(1));
            }
            y += h;
            continue;
        }
        RectF rr(x0, y + PS(1), x1 - x0, h - PS(2));
        bool rowHit = r.kind == MK_ITEM || r.kind == MK_TOGGLE;
        int hitIdx = g_tmHits;
        if (rowHit && g_tmHits < 40) g_tmHit[g_tmHits++] = {rr, r.cmd, i};
        bool hot = rowHit && g_tmHot == hitIdx;
        if (g && rowHit) {  // у "Секунды старта" и "Позиции" название рисуется ниже, вместе с их кнопками (иначе текст был дважды)
            if (hot) fillRound(*g, r.danger ? withA(P.bad, 34) : P.hover, rr, PS(8));
            Color tc = r.danger ? P.bad : P.text;
            tmDrawIcon(*g, r.icon, x0 + PS(8), cy, r.danger ? P.bad : (hot ? P.accent : P.muted));
            REAL kr = x1 - PS(10);
            if (r.kind == MK_TOGGLE) {
                tmToggle(*g, P, kr - PS(32), cy, tmOn(r.cmd), hot);
                kr -= PS(42);
            }
            if (r.act >= 0 && g_act[r.act].vk) {
                wchar_t name[64];
                hotkeyName(g_act[r.act].mods, g_act[r.act].vk, name, 64);
                REAL nw = min(PS(130), textW(*g, name, &fk));
                drawTextIn(*g, name, &fk, withA(P.muted, 200), RectF(kr - nw, y, nw + PS(2), h), 2);
                kr -= nw + PS(10);
            }
            REAL tx = x0 + (g_ffIcon ? PS(40) : PS(14));
            drawTextFit(*g, r.text, &fi, tc, RectF(tx, y, kr - tx - PS(4), h), 0);  // все место до переключателя/клавиш
        }
        if (r.kind == MK_TARGET) {  // секунда старта: 4 плитки во всю ширину (подпись раздела - строкой выше)
            REAL gap = PS(TM_TGAP), cw = (x1 - x0 - PS(4) - 3 * gap) / 4;
            for (int k = 0; k < 4; ++k) {
                RectF cr(x0 + PS(2) + k * (cw + gap), y + PS(2), cw, h - PS(6));
                int hi = g_tmHits;
                if (g_tmHits < 40) g_tmHit[g_tmHits++] = {cr, ID_TARGET + k * 15, i};
                if (g) {
                    bool on = cfg.target == k * 15, hh = g_tmHot == hi;
                    tileDraw(*g, cr, on, hh, PS(9));
                    wchar_t lbl[8];
                    swprintf(lbl, 8, L":%02d", k * 15);
                    drawTextIn(*g, lbl, &fc, on ? Color(255, 255, 255, 255) : P.text, cr, 1);
                }
            }
        }
        if (r.kind == MK_POS) {  // позиция: мини-экран 3x2
            REAL cw = PS(30), chh = PS(16), gap = PS(4), gx = x1 - PS(6) - 3 * cw - 2 * gap, gy = cy - chh - gap / 2;
            if (g) {
                tmDrawIcon(*g, r.icon, x0 + PS(8), cy, P.muted);
                REAL tx = x0 + (g_ffIcon ? PS(40) : PS(14));
                drawTextFit(*g, r.text, &fi, P.text, RectF(tx, y, gx - tx - PS(8), h), 0);
            }
            static const wchar_t* posName[6] = {L"Вверху слева", L"Вверху по центру", L"Вверху справа",
                                                L"Внизу слева", L"Внизу по центру", L"Внизу справа"};
            (void)posName;
            for (int k = 0; k < 6; ++k) {
                RectF cr(gx + (k % 3) * (cw + gap), gy + (k / 3) * (chh + gap), cw, chh);
                int hi = g_tmHits;
                if (g_tmHits < 40) g_tmHit[g_tmHits++] = {cr, ID_POS0 + k, i};
                if (g) {
                    bool hh = g_tmHot == hi;
                    fillRound(*g, hh ? withA(P.accent, 60) : P.chip, cr, PS(4));
                    strokeRound(*g, hh ? P.accent : P.chipEdge, 1.0f, cr, PS(4));
                    // полоска оверлея в нужном углу
                    REAL bw = PS(10), bh = PS(4);
                    REAL bx = k % 3 == 0 ? cr.X + PS(3) : k % 3 == 1 ? cr.X + (cw - bw) / 2 : cr.GetRight() - PS(3) - bw;
                    REAL by = k / 3 == 0 ? cr.Y + PS(3) : cr.GetBottom() - PS(3) - bh;
                    fillRound(*g, hh ? P.accent : withA(P.text, 150), RectF(bx, by, bw, bh), PS(1.5f));
                }
            }
        }
        y += h;
    }
}
static int tmHitAt(int x, int y) {
    tmLayout(nullptr);
    for (int i = 0; i < g_tmHits; ++i)
        if (g_tmHit[i].r.Contains((REAL)x, (REAL)y)) return i;
    return -1;
}
// выполнить пункт; true - закрыть меню
static bool tmExec(int cmd) {
    if (cmd >= ID_TARGET && cmd < ID_TARGET + 60) {
        cfg.target = cmd - ID_TARGET;
        cfgSave();
        renderOverlay();
        return false;
    }
    if (cmd >= ID_POS0 && cmd < ID_POS0 + 6) {
        moveToPosition(cmd - ID_POS0);
        return false;
    }
    switch (cmd) {
    case ID_LOCK: doAction(A_LOCK); return false;
    case ID_HIDE: doAction(A_HIDE); return false;
    case ID_HIDETIMER: doAction(A_HIDETIMER); return false;
    case ID_HIDEFR: doAction(A_FRIENDS); return false;
    case ID_DND: dndSet(!g_dnd); return false;
    case ID_SOUND: doAction(A_SOUND); return false;
    case ID_AUTOSTART:
        setAutostart(!autostartEnabled());
        g_tmAuto = autostartEnabled();
        flash(g_tmAuto ? L"автозапуск вкл" : L"автозапуск выкл");
        renderOverlay();
        return false;
    }
    g_tmCmd = cmd;  // остальное - после закрытия меню
    return true;
}
static void tmClose() {
    g_tmDone = true;
    if (g_tm) DestroyWindow(g_tm);
}
static LRESULT CALLBACK tmProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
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
            tmLayout(&g);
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
        if (wp == 1) {
            g_tmAlpha = min(255, g_tmAlpha + 45);
            SetLayeredWindowAttributes(w, 0, (BYTE)g_tmAlpha, LWA_ALPHA);
            if (g_tmAlpha >= 255) KillTimer(w, 1);
        } else if (wp == 3) {  // анимация плиток
            bool any = false;
            for (int i = 0; i < g_tmRows; ++i) {
                if (g_tmRow[i].kind != MK_TILE) continue;
                float tgt = tmOn(g_tmRow[i].cmd) ? 1.0f : 0.0f, d = tgt - g_tmOnK[i];
                if (fabsf(d) > 0.001f) { g_tmOnK[i] += d > 0 ? min(d, 15.0f / 180) : max(d, -15.0f / 180); any = true; }
            }
            if (g_tmPressRow >= 0 && g_tmRelAt && GetTickCount64() - g_tmRelAt >= 260) g_tmPressRow = -1;
            InvalidateRect(w, nullptr, FALSE);
            if (!any && !tmAnimating()) KillTimer(w, 3);
        } else {
            InvalidateRect(w, nullptr, FALSE);  // точность времени в шапке
        }
        return 0;
    case WM_MOUSEMOVE: {
        int h = tmHitAt((short)LOWORD(lp), (short)HIWORD(lp));
        if (h != g_tmHot) {
            g_tmHot = h;
            InvalidateRect(w, nullptr, FALSE);
        }
        TRACKMOUSEEVENT t = {sizeof(t), TME_LEAVE, w, 0};
        TrackMouseEvent(&t);
        SetCursor(LoadCursorW(nullptr, h >= 0 ? IDC_HAND : IDC_ARROW));
        return 0;
    }
    case WM_MOUSELEAVE:
        g_tmHot = -1;
        InvalidateRect(w, nullptr, FALSE);
        return 0;
    case WM_LBUTTONDOWN: {
        int h = tmHitAt((short)LOWORD(lp), (short)HIWORD(lp));
        if (h >= 0 && g_tmRow[g_tmHit[h].row].kind == MK_TILE) {
            g_tmPressRow = g_tmHit[h].row; g_tmPressAt = GetTickCount64(); g_tmRelAt = 0;
            SetTimer(w, 3, 15, nullptr);
        }
        return 0;
    }
    case WM_LBUTTONUP: {
        int h = tmHitAt((short)LOWORD(lp), (short)HIWORD(lp));
        if (g_tmPressRow >= 0 && !g_tmRelAt) { g_tmRelAt = GetTickCount64(); SetTimer(w, 3, 15, nullptr); }
        if (h >= 0 && tmExec(g_tmHit[h].cmd)) tmClose();
        else { SetTimer(w, 3, 15, nullptr); InvalidateRect(w, nullptr, FALSE); }
        return 0;
    }
    case WM_KEYDOWN: {
        tmLayout(nullptr);
        if (wp == VK_ESCAPE) { tmClose(); return 0; }
        if (!g_tmHits) return 0;
        int h = g_tmHot;
        if (wp == VK_DOWN || wp == VK_UP) {  // по строкам
            int curRow = h >= 0 ? g_tmHit[h].row : (wp == VK_DOWN ? -1 : 99);
            int best = -1;
            if (wp == VK_DOWN) { for (int i = 0; i < g_tmHits; ++i) if (g_tmHit[i].row > curRow) { best = i; break; } }
            else { for (int i = g_tmHits - 1; i >= 0; --i) if (g_tmHit[i].row < curRow) { best = i; while (best > 0 && g_tmHit[best - 1].row == g_tmHit[i].row) --best; break; } }
            if (best < 0) best = wp == VK_DOWN ? 0 : g_tmHits - 1;
            if (wp == VK_UP && best == g_tmHits - 1) while (best > 0 && g_tmHit[best - 1].row == g_tmHit[best].row) --best;
            g_tmHot = best;
        } else if ((wp == VK_RIGHT || wp == VK_LEFT) && h >= 0) {  // внутри строки (секунды, позиция)
            int n = h + (wp == VK_RIGHT ? 1 : -1);
            if (n >= 0 && n < g_tmHits && g_tmHit[n].row == g_tmHit[h].row) g_tmHot = n;
        } else if ((wp == VK_RETURN || wp == VK_SPACE) && h >= 0) {
            if (g_tmRow[g_tmHit[h].row].kind == MK_TILE) { g_tmPressRow = g_tmHit[h].row; g_tmPressAt = g_tmRelAt = GetTickCount64(); SetTimer(w, 3, 15, nullptr); }
            if (tmExec(g_tmHit[h].cmd)) { tmClose(); return 0; }
            SetTimer(w, 3, 15, nullptr);
        }
        InvalidateRect(w, nullptr, FALSE);
        return 0;
    }
    case WM_ACTIVATE:
        if (LOWORD(wp) == WA_INACTIVE && !g_tmDone) tmClose();  // клик мимо меню
        return 0;
    case WM_DESTROY:
        g_tm = nullptr;
        g_tmDone = true;
        return 0;
    }
    return DefWindowProcW(w, msg, wp, lp);
}
static void showMenu() {
    if (g_tm) return;
    g_tmRows = 0;
    auto add = [](int kind, int cmd, int act, const wchar_t* text, wchar_t icon, bool danger = false) {
        g_tmRow[g_tmRows++] = {kind, cmd, act, text, icon, danger};
    };
    static wchar_t updLabel[64];
    if (g_updAvail && g_updState != UPD_DOWNLOADING) {  // новая версия - первым пунктом
        swprintf(updLabel, 64, T(L"Обновить до %ls"), updVerShow(g_updAvailVer, g_updBuild));
        add(MK_ITEM, ID_UPDATE, -1, updLabel, 0xE896);
        add(MK_SEP, 0, -1, nullptr, 0);
    }
    // 14.12 (пользователь): Мой профиль, Друзья | Настройки, Обратная связь | плитки
    add(MK_ITEM, ID_MYPROFILE, -1, L"Мой профиль", 0xE77B);
    add(MK_ITEM, ID_AWARDS, -1, L"Мои награды", 0xE734);
    add(MK_ITEM, ID_FRIENDS, A_FRWIN, L"Друзья", 0xE716);
    { bool gin; accLock(); gin = g_grp.in; accUnlock(); add(MK_ITEM, ID_OPENGRP, -1, gin ? L"Открыть группу" : L"Создать группу", 0xE902); }
    add(MK_SEP, 0, -1, nullptr, 0);
    add(MK_ITEM, ID_SETTINGS, A_SETTINGS, L"Настройки", 0xE713);
    add(MK_ITEM, ID_FEEDBACK, -1, L"Обратная связь", 0xE8BD);
    add(MK_SEP, 0, -1, nullptr, 0);
    add(MK_LABEL, 0, -1, L"Быстрые переключатели", 0);
    add(MK_TILE, ID_LOCK, A_LOCK, L"Свободное перемещение", 0xE7C2);
    add(MK_TILE, ID_HIDE, A_HIDE, L"Скрыть все оверлеи", 0xED1A);
    add(MK_TILE, ID_HIDETIMER, A_HIDETIMER, L"Скрыть таймер", 0xE916);
    add(MK_TILE, ID_HIDEFR, A_FRIENDS, L"Скрыть друзей", 0xE716);
    add(MK_TILE, ID_DND, A_DND, L"Не беспокоить", 0xE708);
    add(MK_TILE, ID_SOUND, A_SOUND, L"Звуковой отсчет", 0xE767);
    add(MK_LABEL, 0, -1, L"Секунда старта", 0);
    add(MK_TARGET, 0, -1, L"Секунда старта", 0xE916);
    if (cfg.quickPos) add(MK_POS, 0, -1, L"Позиция на экране", 0xE7F4);
    add(MK_SEP, 0, -1, nullptr, 0);
    add(MK_ITEM, ID_RESYNC, A_RESYNC, L"Синхронизировать время", 0xE895);
    add(MK_TOGGLE, ID_AUTOSTART, -1, L"Запускать вместе с Windows", 0xE7E8);
    add(MK_SEP, 0, -1, nullptr, 0);
    add(MK_ITEM, ID_QUIT, A_QUIT, L"Закрыть программу", 0xE8BB, true);
    g_tmAuto = autostartEnabled();

    static bool reg = false;
    if (!reg) {
        WNDCLASSEXW wc = {};
        wc.cbSize = sizeof(wc);
        wc.style = CS_DROPSHADOW;
        wc.lpfnWndProc = tmProc;
        wc.hInstance = g_inst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = L"ArcSyncTrayMenu_horr1zzon";
        RegisterClassExW(&wc);
        reg = true;
    }
    POINT p;
    GetCursorPos(&p);
    HDC sdc = GetDC(nullptr);
    g_profDpi = GetDeviceCaps(sdc, LOGPIXELSY);
    ReleaseDC(nullptr, sdc);
    int mw = (int)PS(TM_W), mh = (int)PS(tmHeight());
    MONITORINFO mi = {sizeof(mi)};
    GetMonitorInfoW(MonitorFromPoint(p, MONITOR_DEFAULTTONEAREST), &mi);
    int x = p.x + mw > mi.rcWork.right ? p.x - mw : p.x;
    int y = p.y + mh > mi.rcWork.bottom ? p.y - mh : p.y;
    x = max((int)mi.rcWork.left, min(x, (int)mi.rcWork.right - mw));
    y = max((int)mi.rcWork.top, min(y, (int)mi.rcWork.bottom - mh));
    g_tm = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_LAYERED, L"ArcSyncTrayMenu_horr1zzon", L"Lockstep", WS_POPUP, x, y, mw,
                           mh, nullptr, nullptr, g_inst, nullptr);
    if (!g_tm) return;
    const Pal& P = pal();
    int corner = 2;
    DwmSetWindowAttribute(g_tm, 33, &corner, sizeof(corner));
    COLORREF brd = RGB(P.chipEdge.GetR(), P.chipEdge.GetG(), P.chipEdge.GetB());
    DwmSetWindowAttribute(g_tm, 34, &brd, sizeof(brd));
    g_tmAlpha = 40;
    SetLayeredWindowAttributes(g_tm, 0, (BYTE)g_tmAlpha, LWA_ALPHA);
    SetTimer(g_tm, 1, 15, nullptr);
    SetTimer(g_tm, 2, 1000, nullptr);
    g_tmHot = -1;
    g_tmCmd = 0;
    g_tmDone = false;
    g_tmPressRow = -1;
    for (int i = 0; i < g_tmRows; ++i) g_tmOnK[i] = g_tmRow[i].kind == MK_TILE && tmOn(g_tmRow[i].cmd) ? 1.0f : 0.0f;  // при открытии - без анимации
    ShowWindow(g_tm, SW_SHOW);
    SetForegroundWindow(g_tm);
    SetFocus(g_tm);
    g_popMenuOpen = true;  // пока меню открыто - оверлеи не лезут поверх него
    MSG m;
    BOOL gr = 1;
    while (!g_tmDone && (gr = GetMessageW(&m, nullptr, 0, 0)) > 0) {
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    g_popMenuOpen = false;
    if (gr == 0) PostQuitMessage((int)m.wParam);  // выход пришел, пока меню было открыто
    if (g_tm) DestroyWindow(g_tm);
    switch (g_tmCmd) {
    case ID_SETTINGS: doAction(A_SETTINGS); break;
    case ID_FEEDBACK: showFeedbackDialog(nullptr); break;
    case ID_FRIENDS: showFriends(); break;
    case ID_OPENGRP: { bool in; accLock(); in = g_grp.in; accUnlock(); if (in) grpShow(); else if (accLoggedIn()) grpShowSettings(true); else showFriends(); break; }  // в группе - открыть, иначе - создать (без входа - окно друзей)
    case ID_MYPROFILE: if (accLoggedIn()) frOpenProfile(L"me"); else showFriends(); break;  // без входа - окно друзей (там вход)
    case ID_AWARDS: if (accLoggedIn()) awwShow(); else showFriends(); break;
    case ID_RESYNC: doAction(A_RESYNC); break;
    case ID_QUIT: if (grpQuitAsk()) quitApp(); break;
    case ID_UPDATE: updStart(); break;
    }
}

// окно оверлея

static bool cursorOnGear() {
    POINT p;
    GetCursorPos(&p);
    ScreenToClient(g_hwnd, &p);
    return PtInRect(&g_gearRect, p) != 0 || PtInRect(&g_frBtnRect, p) != 0 || PtInRect(&g_cdBtnRect, p) != 0;
}


// ======================= новая версия: своё всплывающее окно, точка на значке в трее =======================
// Windows прячет свои уведомления, пока игра открыта на весь экран, - поэтому окно своё: справа внизу, поверх всего,
// не забирает фокус. Показывается вне рейда; «Позже» или 15 с без внимания - напомнит через 3 часа.
static HWND g_ut;
static HWND utWnd() { return g_ut; }
static ULONGLONG g_utT0 = 0, g_utCloseT = 0, g_utRemindAt = 0;
static int g_utHot = -1;
static REAL g_utK = 1;
static RectF g_utBtn[2];
static const int UT_W = 384, UT_H = 132;
static void updStart() {
    // окно обновления показано, а состояние за это время сменилось (проверка ответила «последняя», сбой сети):
    // версия известна и новее - всё равно качаем, загрузка сама перечитает latest.json
    if (g_updState == UPD_DOWNLOADING) { flash(T(L"скачиваю обновление..."), 2500); return; }
    if (g_updState != UPD_AVAILABLE && g_updState != UPD_FAILED && g_updState != UPD_CHECKING && g_updVer[0] && g_updUrl[0]
        && verKey(g_updVer, g_updBuild) > verKey(APP_VERSION, APP_BUILD)) {
        logLine(L"обновление: состояние %ld, качаю %ls.%d по нажатию", (long)g_updState, g_updVer, g_updBuild);
        InterlockedExchange(&g_updState, UPD_AVAILABLE);
    }
    if (g_updState == UPD_AVAILABLE || g_updState == UPD_FAILED) { flash(T(L"скачиваю обновление..."), 2500); updDownload(); }
    else { logLine(L"обновление: нажато «Обновить», состояние %ld - нечего качать", (long)g_updState); updCheck(true); }
}
static HICON g_iconUpd = nullptr;
static void trayIconSync() {  // значок в трее: с золотой точкой, пока есть новая версия
    if (!g_nid.hWnd) return;
    if (g_updAvail && !g_iconUpd && g_iconSmall) {
        ICONINFO ii;
        if (GetIconInfo(g_iconSmall, &ii)) {
            BITMAP bm; GetObject(ii.hbmColor, sizeof(bm), &bm);
            int w = bm.bmWidth, h = bm.bmHeight;
            BITMAPINFO bi = {}; bi.bmiHeader.biSize = sizeof(bi.bmiHeader); bi.bmiHeader.biWidth = w; bi.bmiHeader.biHeight = -h;
            bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; bi.bmiHeader.biCompression = BI_RGB;
            std::vector<BYTE> px((size_t)w * h * 4);
            HDC dc = GetDC(nullptr); GetDIBits(dc, ii.hbmColor, 0, h, px.data(), &bi, DIB_RGB_COLORS); ReleaseDC(nullptr, dc);
            {
                Bitmap b(w, h, w * 4, PixelFormat32bppARGB, px.data());
                Bitmap out(w, h, PixelFormat32bppARGB);
                Graphics g(&out); g.SetSmoothingMode(SmoothingModeAntiAlias);
                g.DrawImage(&b, 0, 0, w, h);
                REAL r = w * 0.2f, cx = w - r - 0.5f, cy = h - r - 0.5f;
                SolidBrush ring(Color(255, 10, 13, 18)), dot(Color(255, 255, 196, 46));
                g.FillEllipse(&ring, cx - r - 1, cy - r - 1, (r + 1) * 2, (r + 1) * 2);
                g.FillEllipse(&dot, cx - r, cy - r, r * 2, r * 2);
                out.GetHICON(&g_iconUpd);
            }
            DeleteObject(ii.hbmColor); DeleteObject(ii.hbmMask);
        }
    }
    HICON want = g_updAvail && g_iconUpd ? g_iconUpd : g_iconSmall;
    if (g_nid.hIcon != want) {
        g_nid.hIcon = want;
        g_nid.uFlags = NIF_ICON | NIF_TIP;
        trayTipText(g_nid.szTip, 128);
        Shell_NotifyIconW(NIM_MODIFY, &g_nid);
        g_nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    }
}
static void updAvailSync() {  // после проверки/сигнала: флаги для оверлея, трея и меню
    LONG a = (g_updState == UPD_AVAILABLE || g_updState == UPD_FAILED || g_updState == UPD_DOWNLOADING) && g_updVer[0] ? 1 : 0;
    if (a) { wcsncpy(g_updAvailVer, g_updVer, 31); g_updAvailVer[31] = 0; }
    InterlockedExchange(&g_updAvail, a);
    trayIconSync();
    if (g_hwnd) InvalidateRect(g_hwnd, nullptr, FALSE);
}
static void utClose(bool remind) {
    if (!g_ut || g_utCloseT) return;
    g_utCloseT = GetTickCount64();
    if (remind) g_utRemindAt = GetTickCount64() + 3 * 3600000ULL;
}
static void utPaint(HWND w, Graphics& g) {
    const Pal& P = pal();
    REAL k = g_utK, W = UT_W * k, H = UT_H * k;
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
    SolidBrush bg(Color(255, 15, 19, 27)); g.FillRectangle(&bg, 0.0f, 0.0f, W, H);
    {   // мягкое золотое сияние слева сверху
        GraphicsPath gp; gp.AddEllipse(-W * 0.3f, -H * 0.9f, W * 0.9f, H * 1.6f);
        PathGradientBrush pg(&gp); Color c0(38, 233, 185, 73), c1(0, 233, 185, 73); int n = 1;
        pg.SetCenterColor(c0); pg.SetSurroundColors(&c1, &n); g.FillPath(&pg, &gp);
    }
    Pen bp(Color(90, 233, 185, 73), 1.0f); g.DrawRectangle(&bp, 0.5f, 0.5f, W - 1, H - 1);
    { SolidBrush gb(Color(255, 255, 196, 46)); g.FillRectangle(&gb, 0.0f, 0.0f, 3.5f * k, H); }
    if (g_logo) g.DrawImage(g_logo, RectF(18 * k, 18 * k, 40 * k, 40 * k), 0, 0, (REAL)LOGO_SRC, (REAL)LOGO_SRC, UnitPixel);
    Font ft(g_ffSemi, 14.5f * k, g_semiStyle, UnitPixel), fs(g_ffUI, 12 * k, FontStyleRegular, UnitPixel), fb(g_ffSemi, 12.5f * k, g_semiStyle, UnitPixel);
    wchar_t t[96];
    if (g_updTest) swprintf(t, 96, T(L"Тестовая версия %ls, сборка %d"), g_updAvailVer, g_updBuild);  // для тестеров
    else swprintf(t, 96, T(L"Вышла версия Lockstep %ls"), updVerShow(g_updAvailVer, g_updBuild));
    drawTextIn(g, t, &ft, Color(255, 236, 240, 247), RectF(70 * k, 16 * k, W - 86 * k, 22 * k), 0);
    {   // описание в две строки
        StringFormat sf; sf.SetTrimming(StringTrimmingEllipsisWord);
        SolidBrush tb(Color(255, 141, 151, 168));
        g.DrawString(T(L"Обновление займёт меньше минуты, программа перезапустится сама."), -1, &fs, RectF(70 * k, 40 * k, W - 86 * k, 34 * k), &sf, &tb);
    }
    g_utBtn[0] = RectF(W - 16 * k - 124 * k, H - 16 * k - 32 * k, 124 * k, 32 * k);
    g_utBtn[1] = RectF(g_utBtn[0].X - 8 * k - 92 * k, g_utBtn[0].Y, 92 * k, 32 * k);
    Color c0 = goldBtnClassic(g, g_utBtn[0], 9 * k, 1, g_utHot == 0 ? 1.0f : 0.0f);
    drawTextIn(g, T(L"Обновить"), &fb, c0, g_utBtn[0], 1);
    Color c1 = goldBtnClassic(g, g_utBtn[1], 9 * k, 0, g_utHot == 1 ? 1.0f : 0.0f);
    drawTextIn(g, T(L"Позже"), &fb, c1, g_utBtn[1], 1);
}
static LRESULT CALLBACK utProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC hdc = BeginPaint(w, &ps); RECT rc; GetClientRect(w, &rc);
        HDC mdc = CreateCompatibleDC(hdc); HBITMAP bmp = CreateCompatibleBitmap(hdc, rc.right, rc.bottom); HGDIOBJ old = SelectObject(mdc, bmp);
        { Graphics g(mdc); utPaint(w, g); }
        BitBlt(hdc, 0, 0, rc.right, rc.bottom, mdc, 0, 0, SRCCOPY); SelectObject(mdc, old); DeleteObject(bmp); DeleteDC(mdc); EndPaint(w, &ps);
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_TIMER: {  // въезд справа с проявлением, выезд обратно; сам закрывается через 15 с, если не навели
        ULONGLONG now = GetTickCount64();
        RECT wa; HMONITOR mon = MonitorFromWindow(g_hwnd ? g_hwnd : w, MONITOR_DEFAULTTOPRIMARY);
        MONITORINFO mi = {sizeof(mi)}; GetMonitorInfoW(mon, &mi); wa = mi.rcWork;
        int ww = (int)(UT_W * g_utK), hh = (int)(UT_H * g_utK);
        double t = g_utCloseT ? 1.0 - min(1.0, (now - g_utCloseT) / 220.0) : min(1.0, (now - g_utT0) / 320.0);
        double e = 1 - pow(1 - t, 3);
        int x = wa.right - ww - (int)(16 * g_utK) + (int)((1 - e) * 46 * g_utK), y = wa.bottom - hh - (int)(16 * g_utK);
        SetWindowPos(w, HWND_TOPMOST, x, y, ww, hh, SWP_NOACTIVATE);
        SetLayeredWindowAttributes(w, 0, (BYTE)(250 * e), LWA_ALPHA);
        if (g_utCloseT && t <= 0) { DestroyWindow(w); return 0; }
        POINT cp; GetCursorPos(&cp); RECT wr; GetWindowRect(w, &wr);
        if (PtInRect(&wr, cp)) g_utT0 = max(g_utT0, now - 15000 + 4000);  // навели - не закрывать, пока смотрят
        else if (!g_utCloseT && now - g_utT0 > 15000) utClose(true);
        InvalidateRect(w, nullptr, FALSE);
        return 0;
    }
    case WM_MOUSEMOVE: {
        REAL x = (short)LOWORD(lp), y = (short)HIWORD(lp);
        int h = g_utBtn[0].Contains(x, y) ? 0 : g_utBtn[1].Contains(x, y) ? 1 : -1;
        if (h != g_utHot) { g_utHot = h; InvalidateRect(w, nullptr, FALSE); }
        SetCursor(LoadCursorW(nullptr, h >= 0 ? IDC_HAND : IDC_ARROW));
        TRACKMOUSEEVENT tm = {sizeof(tm), TME_LEAVE, w, 0}; TrackMouseEvent(&tm);
        return 0;
    }
    case WM_SETCURSOR: return TRUE;
    case WM_MOUSELEAVE: g_utHot = -1; InvalidateRect(w, nullptr, FALSE); return 0;
    case WM_LBUTTONUP:
        if (g_utHot == 0) { utClose(false); updStart(); }
        else if (g_utHot == 1) utClose(true);
        return 0;
    case WM_DESTROY: g_ut = nullptr; g_utCloseT = 0; g_utHot = -1; return 0;
    }
    return DefWindowProcW(w, msg, wp, lp);
}
static void utShow() {
    if (g_ut) return;
    static bool reg = false;
    if (!reg) {
        WNDCLASSEXW wc = {}; wc.cbSize = sizeof(wc); wc.lpfnWndProc = utProc; wc.hInstance = g_inst; wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.style = CS_DROPSHADOW; wc.lpszClassName = L"LockstepUpdate_horr1zzon"; RegisterClassExW(&wc); reg = true;
    }
    HDC sdc = GetDC(nullptr); g_utK = GetDeviceCaps(sdc, LOGPIXELSY) / 96.0f; ReleaseDC(nullptr, sdc);
    g_ut = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_LAYERED, L"LockstepUpdate_horr1zzon", L"Lockstep", WS_POPUP,
                           0, 0, (int)(UT_W * g_utK), (int)(UT_H * g_utK), nullptr, nullptr, g_inst, nullptr);
    if (!g_ut) return;
    int corner = 2; DwmSetWindowAttribute(g_ut, 33, &corner, sizeof(corner));
    SetLayeredWindowAttributes(g_ut, 0, 0, LWA_ALPHA);
    g_utT0 = GetTickCount64(); g_utCloseT = 0;
    SetTimer(g_ut, 1, 15, nullptr);
    ShowWindow(g_ut, SW_SHOWNOACTIVATE);
    nSound(SN_UPDATE);
}
// уведомление у часов о новой версии: только когда человек не в рейде (в меню игры, в Сперанце или игра не запущена)
static wchar_t g_updNotifiedVer[32];
static void updMaybeNotify() {
    if (!g_updPending || g_updNotified) return;
    bool inRaid = g_gameOn && !g_inMenu && g_raidHash[0];
    if (inRaid) return;
    static ULONGLONG last = 0;  // не чаще раза в 2 с проверять (вызывается из таймера кадров)
    if (GetTickCount64() - last < 2000) return;
    last = GetTickCount64();
    g_updPending = false;
    g_updNotified = true;
    wcsncpy(g_updNotifiedVer, g_updVer, 31);
    updAvailSync();
    utShow();  // своё окно справа внизу: уведомления Windows скрыты, пока игра на весь экран
    logLine(L"обновления: уведомление о версии %ls", g_updVer);
}

static bool g_ovPress = false;  // нажали на таймер, ждём сдвига мыши, чтобы начать перемещение
static POINT g_ovPressPt;
static LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_ACC_UPDATE) {  // поток аккаунта: обновились друзья/вход
        accOnUpdate(wp);
        return 0;
    }
    if (msg == g_msgTaskbarCreated && g_msgTaskbarCreated) {
        trayAdd();
        return 0;
    }
    switch (msg) {
    case WM_TIMER: {
        if (wp == TIMER_FRAME) {
            bool inRaidNow = g_gameOn && !g_inMenu && g_raidHash[0];
            LONG ov = g_updAvail && !inRaidNow ? 1 : 0;
            if (ov != g_updOverlay) { InterlockedExchange(&g_updOverlay, ov); InvalidateRect(hwnd, nullptr, FALSE); }
            if (g_utRemindAt && GetTickCount64() >= g_utRemindAt && (g_updState == UPD_AVAILABLE || g_updState == UPD_FAILED)) {
                g_utRemindAt = 0; g_updNotified = false; g_updPending = true;
            }
        }
        if (wp == TIMER_FRAME && cdFollowLeader()) renderOverlay();  // лидер группы переключил экран: сменить здесь в назначенный момент (не из отрисовки)
        if (wp == TIMER_FRAME && g_updPending) updMaybeNotify();
        if (wp == TIMER_FRAME) ntTick();  // уведомления справа снизу: очередь (после рейда), закрытие
        if (wp == TIMER_FRAME) {  // программу удалили, пока она работала (файла больше нет) - закрыться
            static ULONGLONG chkAt = 0; static int miss = 0;
            if (GetTickCount64() - chkAt > 3000) {
                chkAt = GetTickCount64();
                static wchar_t me[MAX_PATH] = L"";
                if (!me[0]) GetModuleFileNameW(nullptr, me, MAX_PATH);
                miss = GetFileAttributesW(me) == INVALID_FILE_ATTRIBUTES && GetLastError() == ERROR_FILE_NOT_FOUND ? miss + 1 : 0;
                if (miss >= 2) { logLine(L"файл программы удален - выход"); quitApp(); ExitProcess(0); }
            }
        }
        if (wp == TIMER_FRAME && GetTickCount64() - g_btnAnimAt < 80) {  // идет анимация кнопок - перерисовать окна программы
            EnumThreadWindows(GetCurrentThreadId(), [](HWND w, LPARAM) -> BOOL {
                if (w != g_hwnd && IsWindowVisible(w)) {
                    // поля ввода не перерисовываем вместе с окном: без WS_CLIPCHILDREN серая подсказка в поле мерцала
                    LONG_PTR st = GetWindowLongPtrW(w, GWL_STYLE);
                    if (!(st & WS_CLIPCHILDREN)) SetWindowLongPtrW(w, GWL_STYLE, st | WS_CLIPCHILDREN);
                    InvalidateRect(w, nullptr, FALSE);
                }
                return TRUE;
            }, 0);
        }
        if (wp == TIMER_HKRETRY) {
            if (g_set) return 0;
            wchar_t failed[256];
            registerHotkeys(failed, 256);
            ++g_hkRetries;
            if (!failed[0]) {
                KillTimer(hwnd, TIMER_HKRETRY);
                logLine(L"повтор %d: все горячие клавиши зарегистрированы", g_hkRetries);
                layout();
                flash(L"горячие клавиши работают", 2500);
            } else if (g_hkRetries >= 15) {
                KillTimer(hwnd, TIMER_HKRETRY);
                logLine(L"сдаюсь: заняты %ls", failed);
                wchar_t m[512];
                swprintf(m, 512, T(L"Эти сочетания заняты другой программой и не работают:\n%ls\n\n"
                                 L"Назначьте другие в настройках (меню значка Lockstep в трее)."), failed);
                appMessage(nullptr, APP_TITLE, m, 2);
            }
            g_dirty = true;
            return 0;
        }
        if (wp == TIMER_HOLD) {
            if (g_holdAction < 0 || !(GetAsyncKeyState((int)g_holdVk) & 0x8000)) {
                KillTimer(hwnd, TIMER_HOLD);
                g_holdAction = -1;
                cfgSave();
                return 0;
            }
            ULONGLONG now = GetTickCount64();
            if (!g_holdRepeating && now - g_holdStart >= 300) {
                g_holdRepeating = true;
                g_holdLast = now;
                g_holdScaleF = cfg.scale;
                g_holdPauseUntil = 0;
            }
            if (g_holdRepeating) {
                if (now < g_holdPauseUntil) {  // задержка на 100%
                    g_holdLast = now;
                    return 0;
                }
                double dt = (double)(now - g_holdLast) / 1000.0;
                g_holdLast = now;
                // плавный разгон: скорость растет от 20%/с до 100%/с за 2 с (smoothstep), дальше постоянна.
                // Скорость относительная (от текущего размера) - на любом размере выглядит одинаково.
                double t = (double)(now - g_holdStart - 300) / 2000.0;
                if (t > 1.0) t = 1.0;
                double ease = t * t * (3.0 - 2.0 * t);
                double rate = 0.20 + 0.80 * ease;
                double f = exp(rate * dt);
                double old = g_holdScaleF;
                double nv = (g_holdAction == A_BIGGER) ? old * f : old / f;
                if (nv < 60) nv = 60;
                if (nv > 400) nv = 400;
                if ((old < 100.0 && nv >= 100.0) || (old > 100.0 && nv <= 100.0)) {
                    nv = 100.0;
                    g_holdPauseUntil = now + 300;
                }
                g_holdScaleF = nv;
                int sNew = (int)lround(nv);
                if (sNew != cfg.scale) {
                    wchar_t b[64];
                    swprintf(b, 64, T(L"размер %d%%"), sNew);
                    flash(b, 1200);
                    setScaleCentered(sNew);
                }
            }
            return 0;
        }
        ULONGLONG nowF = GetTickCount64();
        {   // запоминаем окно игры, когда она на переднем плане (для сверки рейда)
            static ULONGLONG lastSeen = 0;
            if (nowF - lastSeen >= 500) {
                lastSeen = nowF;
                HWND fg = GetForegroundWindow();
                DWORD fp = 0;
                if (fg) GetWindowThreadProcessId(fg, &fp);
                if (fg && fp != GetCurrentProcessId() && isGameOrOurWindow(fg)) g_gameWndSeen = fg;
            }
        }
        if (cfg.gameOnly) {
            if (nowF - g_lastGameCheck >= 250) {
                g_lastGameCheck = nowF;
                g_gameHidden = !isGameOrOurWindow(GetForegroundWindow());
            }
        } else {
            g_gameHidden = false;
        }
        {
            static ULONGLONG lastTip = 0;
            if (nowF - lastTip >= 2000) { lastTip = nowF; trayTip(); }
            static ULONGLONG lastUpd = 0;
            if (g_updState == UPD_DOWNLOADING && nowF - lastUpd >= 400) {
                lastUpd = nowF;
                wchar_t b[64];
                swprintf(b, 64, T(L"обновление %ld%%"), (long)g_updPct);
                flash(b, 1000);
            }
        }
        updateVisibility(nowF);
        stripTick(nowF);  // друзья под оверлеем
        raidTick(nowF);   // отдельный оверлей "в рейде"
        if (!IsWindowVisible(g_hwnd)) return 0;
        double m = fmod(clockNow(), 60.0);
        if (m < 0) m += 60.0;
        int sec = (int)m;
        int tenth = (int)((m - sec) * 10.0);
        if (sec != g_lastSec) {
            int d = ((cfg.target - sec) % 60 + 60) % 60;
            if (cfg.sound && g_lastSec >= 0 && !g_cdShow) {  // на экране отсчёта свои сигналы
                if (d >= 1 && d <= 3) playTick(false);
                else if (d == 0) playTick(true);
            }
            if (d == 0 && cfg.flashGo && cfg.timerStart && g_lastSec >= 0 && !g_cdShow) g_goFlashStart = nowF;  // вспышка на таймере (выключается тумблером секунды старта); на экране отсчёта - свой триггер
            g_lastSec = sec;
            raiseTopmost();
        }
        static ULONGLONG snowAt = 0;  // снег на оверлее - 20 кадров в секунду (глазу хватает, вдвое меньше работы, чем 30-40)
        bool snow = winterOvOn() && IsWindowVisible(hwnd) && GetTickCount64() - snowAt >= 50;  // скрытый таймер не рисуем
        if (snow) snowAt = GetTickCount64();
        if (tenth != g_lastTenth || g_dirty || g_animActive || g_fadeStart || snow) {
            g_lastTenth = tenth;
            renderOverlay();  // перерисовка 10 раз в секунду - экономно и достаточно плавно
        }
        return 0;
    }
    case WM_LBUTTONDOWN: {
        POINT p = {(short)LOWORD(lp), (short)HIWORD(lp)};
        if (PtInRect(&g_gearRect, p)) {
            g_gearDown = true;
            SetCapture(hwnd);
            return 0;
        }
        if (PtInRect(&g_frBtnRect, p)) {
            g_frBtnDown = true;
            SetCapture(hwnd);
            return 0;
        }
        if (PtInRect(&g_cdBtnRect, p)) {
            g_cdBtnDown = true;
            SetCapture(hwnd);
            return 0;
        }
        if (!cfg.locked) {
            int e = hitEdges(p);
            if (e) {
                g_resizeEdges = e;
                GetCursorPos(&g_resizeStartPt);
                GetWindowRect(hwnd, &g_resizeStartRc);
                SetCapture(hwnd);
                return 0;
            }
            // перемещение - только когда мышь сдвинулась: нажатие на заголовок без движения держит поток программы
            // ~0,5-1 с (Windows ждёт, клик это или перетаскивание), и на это время замирали снег и анимации всех оверлеев
            g_ovPress = true;
            GetCursorPos(&g_ovPressPt);
            SetCapture(hwnd);
        }
        return 0;
    }
    case WM_MOUSEMOVE: {
        if (g_ovPress) {
            POINT c; GetCursorPos(&c);
            if (abs(c.x - g_ovPressPt.x) > GetSystemMetrics(SM_CXDRAG) || abs(c.y - g_ovPressPt.y) > GetSystemMetrics(SM_CYDRAG)) {
                g_ovPress = false;
                ReleaseCapture();
                SendMessageW(hwnd, WM_NCLBUTTONDOWN, HTCAPTION, MAKELPARAM(c.x, c.y));
            }
            return 0;
        }
        if (!g_resizeEdges) return 0;
        POINT c;
        GetCursorPos(&c);
        int dx = c.x - g_resizeStartPt.x, dy = c.y - g_resizeStartPt.y;
        int sw = g_resizeStartRc.right - g_resizeStartRc.left, sh = g_resizeStartRc.bottom - g_resizeStartRc.top;
        double wH = -1, wV = -1;
        if (g_resizeEdges & EDGE_R) wH = sw + dx;
        if (g_resizeEdges & EDGE_L) wH = sw - dx;
        if (g_resizeEdges & EDGE_B) wV = (sh + dy) * (double)baseW() / baseH();
        if (g_resizeEdges & EDGE_T) wV = (sh - dy) * (double)baseW() / baseH();
        double nw = wH > wV ? wH : wV;  // пропорции окна сохраняются
        int s = (int)lround(nw * 100.0 / baseW());
        if (s < 60) s = 60;
        if (s > 400) s = 400;
        if (s != cfg.scale) {
            cfg.scale = s;
            makeOverlayFonts();
            int nW = px(baseW()), nH = px(baseH());
            cfg.x = (g_resizeEdges & EDGE_L) ? g_resizeStartRc.right - nW : g_resizeStartRc.left;
            cfg.y = (g_resizeEdges & EDGE_T) ? g_resizeStartRc.bottom - nH : g_resizeStartRc.top;
            wchar_t b[64];
            swprintf(b, 64, T(L"размер %d%%"), cfg.scale);
            flash(b, 1200);
            layout();
            ovSyncPend();
        }
        return 0;
    }
    case WM_MOUSEWHEEL: {
        if (cfg.locked) return 0;
        double steps = (double)GET_WHEEL_DELTA_WPARAM(wp) / WHEEL_DELTA;
        double old = cfg.scale;
        double nv = old * pow(1.05, steps);  // 5% за щелчок колесика
        if ((old < 100.0 && nv >= 100.0) || (old > 100.0 && nv <= 100.0)) nv = 100.0;
        int sNew = (int)lround(nv);
        if (sNew == cfg.scale) sNew += steps > 0 ? 1 : -1;
        wchar_t b[64];
        swprintf(b, 64, T(L"размер %d%%"), max(60, min(400, sNew)));
        flash(b, 1200);
        setScaleCentered(sNew);
        cfgSave();
        return 0;
    }
    case WM_CAPTURECHANGED:
        g_ovPress = false;
        if (g_resizeEdges) {
            g_resizeEdges = 0;
            cfgSave();
        }
        g_gearDown = g_frBtnDown = g_cdBtnDown = false;
        return 0;
    case WM_LBUTTONUP: {
        if (g_ovPress) { g_ovPress = false; ReleaseCapture(); return 0; }
        if (g_resizeEdges) {
            g_resizeEdges = 0;
            ReleaseCapture();
            cfgSave();
            return 0;
        }
        if (g_gearDown) {
            g_gearDown = false;
            ReleaseCapture();
            POINT p = {(short)LOWORD(lp), (short)HIWORD(lp)};
            if (PtInRect(&g_gearRect, p)) openSettings();
        }
        if (g_frBtnDown) {
            g_frBtnDown = false;
            ReleaseCapture();
            POINT p = {(short)LOWORD(lp), (short)HIWORD(lp)};
            if (PtInRect(&g_frBtnRect, p)) showFriends();
        }
        if (g_cdBtnDown) {
            g_cdBtnDown = false;
            ReleaseCapture();
            POINT p = {(short)LOWORD(lp), (short)HIWORD(lp)};
            if (PtInRect(&g_cdBtnRect, p)) cdToggleView();
        }
        return 0;
    }
    case WM_ENTERSIZEMOVE:
        g_timerDragging = true;  // дочерние оверлеи двигаем синхронно в WM_MOVING
        return 0;
    case WM_MOVING:
        dockFollowTimer(*(RECT*)lp);  // прикреплённые друзья и рейд - сразу за таймером, без отцепления
        return TRUE;
    case WM_EXITSIZEMOVE: {
        g_timerDragging = false;
        RECT r;
        GetWindowRect(hwnd, &r);
        cfg.x = r.left;
        cfg.y = r.top;
        dockFollowTimer(r);  // финальное точное место
        cfgSave();
        return 0;
    }
    case WM_RBUTTONUP:
        if (!cfg.locked) showMenu();
        return 0;
    case WM_GRP_UPDATE: grpOnUpdate((int)wp); dmOnUpdate((int)lp); return 0;
    case WM_GRP_RESULT: grpOnResult(lp); return 0;
    case WM_FR_NOTIFY: {  // новая заявка в друзья: карточка справа снизу
        ntFriendReq((const wchar_t*)lp);
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    }
    case WM_TRAY:
        if (LOWORD(lp) == NIN_BALLOONUSERCLICK) {
            if (g_balloonKind == 1) {  // уведомление об обновлении: скачать и поставить (программа перезапустится сама)
                g_balloonKind = 0;
                updStart();
                return 0;
            }
            showFriends();
            return 0;
        }
        if (LOWORD(lp) == WM_RBUTTONUP || LOWORD(lp) == WM_CONTEXTMENU) showMenu();
        else if (LOWORD(lp) == WM_LBUTTONDBLCLK) doAction(A_HIDE);
        return 0;
    case WM_UPD_RESULT:
        if (g_set) InvalidateRect(g_set, nullptr, FALSE);
        // нашли обновление после заставки (или без нее) - ставим тихо в фоне, без вопросов
        if (g_updState == UPD_AVAILABLE && !wp && !g_updAsked) {
            g_updAsked = true;
            updDownload();
        }
        if (wp == 2 && g_updState == UPD_AVAILABLE && g_updNotified && wcscmp(g_updNotifiedVer, g_updVer)) g_updNotified = false;  // вышла еще новее
        if (wp == 2 && g_updState == UPD_AVAILABLE && !g_updNotified) g_updPending = true;  // фоновая: уведомить, когда не в рейде
        updAvailSync();
        updMaybeNotify();
        return 0;
    case WM_AWARD: {  // выдали/забрали значок или баннер: карточка и свежий профиль, если открыт свой
        std::vector<AwNote> q;
        accLock(); q.swap(g_awQ); accUnlock();
        for (auto& a : q) if (a.kind != L"rev" || !a.its.empty()) ntAward(a);
        if (g_pfWnd && g_frProfId == L"me" && !q.empty()) pfReloadMe();
        if (g_pfWnd) InvalidateRect(g_pfWnd, nullptr, FALSE);  // колокольчик
        if (!q.empty()) awwReload();
        if (g_frWnd) InvalidateRect(g_frWnd, nullptr, FALSE);
        return 0;
    }
    case WM_UPD_HB:  // сервер сообщил о новой версии - сразу (не ждем проверки раз в 20 минут)
        if (!wp) {  // сервер перестал предлагать тестовую версию: только если 3 сигнала подряд за минуту и окно обновления не открыто
            static int miss = 0; static ULONGLONG missAt = 0;
            ULONGLONG nw = GetTickCount64();
            if (!miss || nw - missAt > 120000) { miss = 0; missAt = nw; }
            if (++miss < 3 || nw - missAt < 60000 || g_ut) return 0;
            miss = 0;
            if (g_updTest && g_updState == UPD_AVAILABLE && !g_updAsked) {
                logLine(L"обновления: тестовую версию больше не предлагают");
                g_updTest = false; g_updPending = false; g_updBuild = 0;
                InterlockedExchange(&g_updState, UPD_LATEST);
                updAvailSync();
                if (g_set) InvalidateRect(g_set, nullptr, FALSE);
            }
            return 0;
        }
        if (!g_updNotified && g_updState != UPD_DOWNLOADING && g_updState != UPD_CHECKING && !g_updAsked) {
            wcsncpy(g_updVer, (const wchar_t*)wp, 31);
            wcsncpy(g_updUrl, (const wchar_t*)lp, 1023);
            g_updBuild = g_updHbBuild; g_updTest = g_updHbTest;
            wcsncpy(g_updSha, g_updHbSha, 71);  // нет sha256 - возьмет загрузка из latest.json
            InterlockedExchange(&g_updState, UPD_AVAILABLE);
            g_updPending = true;
            updAvailSync();
            updMaybeNotify();
            if (g_set) InvalidateRect(g_set, nullptr, FALSE);
        }
        return 0;
    case WM_UPD_READY:
        if (wp) {
            // тихая установка поверх; установщик сам закроет программу и запустит новую версию
            HINSTANCE r = ShellExecuteW(nullptr, L"open", g_updFile, L"/S", nullptr, SW_SHOWNORMAL);
            if ((INT_PTR)r > 32) {
                logLine(L"обновление: запущен установщик %ls", g_updFile);
                quitApp();
                return 0;
            }
            InterlockedExchange(&g_updState, UPD_FAILED);
        }
        flash(T(L"обновление не удалось"), 3000);
        if (g_set) InvalidateRect(g_set, nullptr, FALSE);
        return 0;
    case WM_OPEN_SETTINGS:
        if (wp == 2) return 0;  // раньше здесь спрашивали ник - теперь он берется из Steam при входе
        if (gateIntercept(wp == 1)) return 0;  // сначала вход через Steam, обучение - после
        openSettings();
        if (wp == 1 && g_set) tutStart();
        return 0;
    case WM_HOTKEY: {
        int id = (int)wp;
        if (id > HK_ALT_BASE) id -= HK_ALT_BASE;  // сработал "двойник" с цифрового блока
        if (id >= 1 && id <= A_COUNT && id - 1 != A_QUIT && gateIntercept(false)) return 0;  // сначала вход
        if (id >= 1 && id <= A_COUNT) {
            g_lastHotkeyVk = HIWORD(lp);
            logLine(L"нажато: %ls (vk 0x%02X)", g_act[id - 1].key, g_lastHotkeyVk);
            doAction(id - 1);
            g_lastHotkeyVk = 0;
        }
        return 0;
    }
    case WM_MOUSEACTIVATE:
        return cfg.locked ? MA_NOACTIVATE : MA_ACTIVATE;
    case WM_DPICHANGED:
        return 0;  // размер задаем сами
    case WM_SETCURSOR: {
        POINT p;
        GetCursorPos(&p);
        ScreenToClient(hwnd, &p);
        int e = g_resizeEdges ? g_resizeEdges : hitEdges(p);
        if (cursorOnGear()) SetCursor(LoadCursorW(nullptr, IDC_HAND));
        else if (e) SetCursor(LoadCursorW(nullptr, edgeCursor(e)));
        else SetCursor(LoadCursorW(nullptr, cfg.locked ? IDC_ARROW : IDC_SIZEALL));
        return TRUE;
    }
#ifdef DBG_LOCAL
    case WM_APP + 77: showMenu(); return 0;
    case WM_APP + 78: showFriends(); return 0;
#endif
    case WM_BANNED: {  // полная блокировка: показать причину и закрыться
        if (InterlockedExchange(&g_banShown, 1)) return 0;
        logLine(L"блокировка: показ окна, закрываю остальные окна");
        // всё, что держит мышь или висит поверх, - снять: захват, перетаскивание, открытое меню/подтверждение
        ReleaseCapture();
        if (g_pop.kind) g_pop.done = true;
        if (g_set) DestroyWindow(g_set);
        if (g_fb) DestroyWindow(g_fb);
        g_hidden = true;
        updateVisibility(GetTickCount64());
        ShowWindow(hwnd, SW_HIDE);
        // спрятать и разблокировать все окна программы (друзья, профиль, группа, чат, YouTube, карточки, панели, оверлеи):
        // раньше оставались открытыми, а отключённое модальным окном так и оставалось отключённым
        EnumThreadWindows(GetCurrentThreadId(), [](HWND w, LPARAM) -> BOOL {
            if (!IsWindowEnabled(w)) EnableWindow(w, TRUE);
            if (IsWindowVisible(w)) ShowWindow(w, SW_HIDE);
            return TRUE;
        }, 0);
        // запасной выход: после «Закрыть» процесс снимается сам, даже если выход повиснет
        static auto hardExit = [](DWORD ms) {
            CloseHandle(CreateThread(nullptr, 0, [](LPVOID p) -> DWORD { Sleep((DWORD)(UINT_PTR)p); TerminateProcess(GetCurrentProcess(), 0); return 0; },
                                     (LPVOID)(UINT_PTR)ms, 0, nullptr));
        };
        static wchar_t m[700], until[64];
        if (g_banUntil > 0) {  // срок - в местном времени
            ULONGLONG ft = (ULONGLONG)g_banUntil * 10000ULL + 116444736000000000ULL;
            FILETIME fu = {(DWORD)ft, (DWORD)(ft >> 32)}, fl;
            SYSTEMTIME st;
            FileTimeToLocalFileTime(&fu, &fl);
            FileTimeToSystemTime(&fl, &st);
            swprintf(until, 64, L"%02d.%02d.%04d %02d:%02d", st.wDay, st.wMonth, st.wYear, st.wHour, st.wMinute);
        } else wcscpy(until, T(L"навсегда"));
        swprintf(m, 700, T(L"Вам ограничен доступ на использование Lockstep.\n\nПричина: %ls\nБлокировка до: %ls\n\nЕсли это ошибка - свяжитесь с нами."),
                 g_banReason[0] ? g_banReason : T(L"не указана"), until);
        // "Написать автору" - обжалование через обычное окно обратной связи (сервер примет его, несмотря на блокировку)
        if (appConfirm(nullptr, T(L"Доступ к Lockstep заблокирован"), m, T(L"Написать в поддержку"), false, T(L"Закрыть"), 70)) {
            g_banAppeal = true;
            showFeedbackDialog(nullptr);
            MSG q;  // ждем, пока окно обратной связи открыто, потом закрываемся
            while (g_fb && IsWindow(g_fb) && GetMessageW(&q, nullptr, 0, 0) > 0) {
                TranslateMessage(&q);
                DispatchMessageW(&q);
            }
        }
        logLine(L"блокировка: выход");
        hardExit(3000);  // выход не должен зависнуть (выгрузка библиотек, сеть): через 3 с процесс снимается сам
        quitApp();
        TerminateProcess(GetCurrentProcess(), 0);  // без выгрузки библиотек: ExitProcess мог повиснуть, а окна оставались на экране
        return 0;
    }
    case WM_ENDSESSION:  // выключение/выход из Windows - отметить, что программа закрыта
        if (wp) statsStop();
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}


