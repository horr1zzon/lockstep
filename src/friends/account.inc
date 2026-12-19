// ---------- вкладка настроек "Аккаунт" ----------
enum { AK_STEAM, AK_DISCORD, AK_CANCEL, AK_NICK, AK_FRIENDS, AK_LOGOUT, AK_PANEL, AK_SAMPLES, AK_SAMPDIR, AK_LINK0 = 20, AK_UNLINK0 = 30, AK_HELP = 40, AK_UNDOCK = 50 };

static void pageAccount(UI& u) {
    const Pal& P = spal();
    Graphics& g = *u.g;
    bool logged = accLoggedIn();
    REAL y0 = SF(64);
    if (!logged) {
        RectF c(SF(CX), y0, SF(CWID), SF(250));
        uiCard(u, c, L"АККАУНТ", 0, nullptr);
        if (u.mode == UI_PAINT)
            drawTextWrap(g, T(L"Аккаунт нужен для друзей: добавлять их по никнейму, видеть, кто в игре и кто с вами в одном рейде. "
                              L"Пароль не нужен - вход подтверждается на сайте Steam или Discord, программа ваш пароль не видит. "
                              L"Аккаунт создается автоматически при первом входе."),
                         sBody, P.muted, RectF(c.X + SF(20), c.Y + SF(42), c.Width - SF(40), SF(100)));
        REAL by = c.Y + SF(160);
        if (g_accLogging) {
            if (u.mode == UI_PAINT) {
                wchar_t t[160];
                swprintf(t, 160, T(L"Подтвердите вход в браузере (%ls)..."), g_accPendingP.c_str());
                drawTextIn(g, t, sBody, P.accent, RectF(c.X + SF(20), by, SF(400), SF(36)));
            }
            uiButton(u, W_ACC0 + AK_CANCEL, RectF(c.GetRight() - SF(20) - SF(140), by, SF(140), SF(36)), L"Отмена", 0);
        } else {
            RectF b1(c.X + SF(20), by, SF(290), SF(40)), b2(c.X + SF(20) + SF(300), by, SF(280), SF(40));
            uiButton(u, W_ACC0 + AK_STEAM, b1, L"Войти через Steam", 1);
            uiButton(u, W_ACC0 + AK_DISCORD, b2, L"Войти через Discord", 0);
            if (u.mode == UI_PAINT) {
                drawBrand(g, L"steam", RectF(b1.X + SF(12), b1.Y + SF(9), SF(22), SF(22)), hovAmt(W_ACC0 + AK_STEAM), true);
                drawBrand(g, L"discord", RectF(b2.X + SF(12), b2.Y + SF(9), SF(22), SF(22)), hovAmt(W_ACC0 + AK_DISCORD), true);
            }
        }
        return;
    }
    // аккаунт
    RectF c1(SF(CX), y0, SF(CWID), SF(168));
    uiCard(u, c1, L"АККАУНТ", 0, nullptr);
    accLock();
    std::wstring nick = g_accNick;
    std::vector<AccLink> ls = g_accLinks;
    int nfr = (int)g_fr.size(), non = 0;
    for (auto& r : g_fr) non += r.st > 0;
    accUnlock();
    RectF r1(c1.X + SF(20), c1.Y + SF(42), SF(300), SF(32));
    uiLabel(u, L"Никнейм", r1);
    if (u.mode == UI_PAINT) {
        accLock();
        std::wstring myAv = g_accAvatar;
        accUnlock();
        drawAvatar(g, myAv, nick, RectF(c1.X + SF(170), r1.Y + SF(2), SF(28), SF(28)), SF(5));
        REAL nx = c1.X + SF(208), nw = c1.GetRight() - SF(20) - SF(140) - SF(14) - nx;  // все место до кнопки
        drawTextFit(g, nick.c_str(), sSemi, P.text, RectF(nx, r1.Y, nw, r1.Height), 0);
    }
    uiButton(u, W_ACC0 + AK_NICK, RectF(c1.GetRight() - SF(20) - SF(140), r1.Y, SF(140), SF(32)), L"Изменить", 0);
    RectF r2(c1.X + SF(20), c1.Y + SF(80), SF(300), SF(32));
    uiLabel(u, L"Друзья", r2);
    if (u.mode == UI_PAINT) {
        wchar_t t[64];
        swprintf(t, 64, T(L"%d, в сети: %d"), nfr, non);
        drawTextIn(g, t, sBody, P.muted, RectF(c1.X + SF(170), r2.Y, SF(300), r2.Height));
    }
    uiButton(u, W_ACC0 + AK_FRIENDS, RectF(c1.GetRight() - SF(20) - SF(140), r2.Y, SF(140), SF(32)), L"Открыть список", 1);
    RectF r3(c1.X + SF(20), c1.Y + SF(118), SF(300), SF(32));
    uiLabel(u, L"Выйти из аккаунта на этом ПК", r3, true);
    uiButton(u, W_ACC0 + AK_LOGOUT, RectF(c1.GetRight() - SF(20) - SF(140), r3.Y, SF(140), SF(32)), L"Выйти", 0);

    // привязки
    RectF c2(SF(CX), c1.GetBottom() + SF(12), SF(CWID), SF(198));
    uiCard(u, c2, L"ПРИВЯЗАННЫЕ АККАУНТЫ", 0, nullptr);
    for (int i = 0, row = 0; i < 5; ++i) {
        if (PROV[i] == std::wstring(L"telegram")) continue;  // привязку Telegram убрали
        RectF r(c2.X + SF(20), c2.Y + SF(40) + row++ * SF(38), SF(150), SF(32));
        const AccLink* L = nullptr;
        for (auto& l : ls)
            if (l.p == PROV[i]) L = &l;
        if (u.mode == UI_PAINT) drawBrand(g, PROV[i], RectF(r.X, r.Y + (r.Height - SF(22)) / 2, SF(22), SF(22)), 0, L != nullptr);
        uiLabel(u, PROVN[i], RectF(r.X + SF(32), r.Y, r.Width - SF(32), r.Height));
        bool ytSoon = PROV[i] == std::wstring(L"youtube");  // привязку YouTube на сервере пока не сделали - кнопки нет, статус «скоро»
        if (u.mode == UI_PAINT) {
            std::wstring t = L ? (L->name.empty() ? std::wstring(T(L"привязан")) : L->name) : std::wstring(T(ytSoon ? L"скоро" : L"не привязан"));
            drawTextIn(g, t.c_str(), sBody, L ? P.go : P.muted, RectF(c2.X + SF(170), r.Y, SF(280), r.Height));
        }
        RectF br(c2.GetRight() - SF(20) - SF(140), r.Y, SF(140), SF(30));
        if (L) uiButton(u, W_ACC0 + AK_UNLINK0 + i, br, L"Отвязать", 0);
        else if (ytSoon) {}  // кнопки «Привязать» для YouTube нет
        else if (!g_accLogging) uiButton(u, W_ACC0 + AK_LINK0 + i, br, L"Привязать", 1);
        else if (g_accPendingP == PROV[i]) uiButton(u, W_ACC0 + AK_CANCEL, br, L"Отмена", 0);
    }

    // друзья поверх игры
    RectF c3(SF(CX), c2.GetBottom() + SF(12), SF(CWID), SF(
#ifdef TEST_BUILD
        150
#else
        96
#endif
        ));
    uiCard(u, c3, L"ДРУЗЬЯ ПОВЕРХ ИГРЫ", 0, nullptr);
    RectF t1(c3.X + SF(20), c3.Y + SF(40), g_pnDock ? SF(380) : SF(520), SF(32));
    if (u.mode == UI_PAINT) {
        wchar_t hk[64] = L"", lab[160];
        if (g_act[A_FRIENDS].vk) hotkeyName(g_act[A_FRIENDS].mods, g_act[A_FRIENDS].vk, hk, 64);
        swprintf(lab, 160, T(L"Показывать окно друзей поверх игры%ls%ls%ls"), hk[0] ? L" (" : L"", hk, hk[0] ? L")" : L"");
        drawTextIn(g, lab, sBody, P.text, t1);
    }
    uiToggle(u, W_ACC0 + AK_PANEL, RectF(c3.GetRight() - SF(20) - SF(44), t1.Y + SF(5), SF(44), SF(22)), g_frCfgStrip != 0);
    if (g_pnDock) uiButton(u, W_ACC0 + AK_UNDOCK, RectF(c3.GetRight() - SF(20) - SF(44) - SF(16) - SF(130), t1.Y, SF(130), SF(30)), L"Открепить", 0);
#ifdef TEST_BUILD
    RectF t2(c3.X + SF(20), c3.Y + SF(80), SF(400), SF(32));
    uiLabel(u, L"Сохранять образцы кода рейда (тест)", t2);
    uiButton(u, W_ACC0 + AK_SAMPDIR, RectF(c3.GetRight() - SF(20) - SF(44) - SF(16) - SF(150), t2.Y, SF(150), SF(30)), L"Папка", 0);
    uiToggle(u, W_ACC0 + AK_SAMPLES, RectF(c3.GetRight() - SF(20) - SF(44), t2.Y + SF(5), SF(44), SF(22)), g_frCfgSamples != 0);
#endif
}

static void accountClick(int k) {
    if (k == AK_STEAM) accPushLong([]() { accBrowserFlow(L"steam", false); });
    else if (k == AK_DISCORD) accPushLong([]() { accBrowserFlow(L"discord", false); });
    else if (k == AK_CANCEL) InterlockedExchange(&g_accCancel, 1);
    else if (k == AK_NICK) showProfileDialog(g_set);
    else if (k == AK_FRIENDS) showFriends();
    else if (k == AK_LOGOUT)
        accPush([]() {
            apiCall(L"POST", L"/a/logout", "{}", nullptr);
            accClearLocal();
            logLine(L"аккаунт: выход");
            accSetMsg(L"Вы вышли из аккаунта", false);
        });
    else if (k == AK_UNDOCK) panelUndock();
    else if (k == AK_PANEL) {
        g_frCfgStrip = !g_frCfgStrip;
        panelCfgSave();
        g_stSig.clear();
    } else if (k == AK_SAMPLES) {
        g_frCfgSamples = !g_frCfgSamples;
        frCfgSave();
    } else if (k == AK_SAMPDIR) {
        wchar_t dir[MAX_PATH];
        swprintf(dir, MAX_PATH, L"%ls\\raid_samples", g_cfgDir);
        CreateDirectoryW(dir, nullptr);
        ShellExecuteW(nullptr, L"open", dir, nullptr, nullptr, SW_SHOWNORMAL);
    } else if (k >= AK_LINK0 && k < AK_LINK0 + 5) {
        std::wstring p = PROV[k - AK_LINK0];
        accPushLong([p]() { accBrowserFlow(p, true); });
    } else if (k >= AK_UNLINK0 && k < AK_UNLINK0 + 5) {
        std::wstring p = PROV[k - AK_UNLINK0];
        accPush([p]() { accSimple(L"/a/unlink", "{\"p\":\"" + u8(p) + "\"}", true); });
    }
    if (g_set) InvalidateRect(g_set, nullptr, FALSE);
}

// ---------- связь с остальной программой ----------
// главное окно получило WM_ACC_UPDATE; wp = 1 - сверить ник программы с ником аккаунта
// ---------- вход при запуске ----------
// Без входа через Steam программа не работает: оверлей и горячие клавиши ждут, пока человек войдет.
// Ник берется из Steam (на сервере), сменить его можно потом в программе.
static HWND g_gate;
static bool g_gateTut = false;  // после входа открыть настройки с обучением (первый запуск)
static int g_gateHot = 0, g_gatePress = 0;
enum { GA_STEAM = 1, GA_CANCEL, GA_QUIT, GA_DISCORD, GA_LANG0 = 10 };  // GA_LANG0..+2 - язык: RU / EN / DE
static const int GATE_W = 440, GATE_H = 540;

static RectF gateRect(int a) {
    REAL W0 = FS(GATE_W), pad = FS(32);
    if (a == GA_LANG0) {  // поле выбора языка - вверху справа
        REAL fw = FS(152);
        return RectF(W0 - FS(16) - fw, FS(14), fw, FS(28));
    }
    if (a == GA_STEAM) return RectF(pad, FS(276), W0 - 2 * pad, FS(52));
    if (a == GA_DISCORD) return RectF(pad, FS(340), W0 - 2 * pad, FS(52));
    if (a == GA_CANCEL) return RectF(W0 / 2 - FS(70), FS(348), FS(140), FS(32));
    return RectF(W0 / 2 - FS(80), FS(GATE_H - 44), FS(160), FS(28));
}
static void gatePaint(Graphics& g) {
    const Pal& P = pal();
    REAL W0 = FS(GATE_W), H0 = FS(GATE_H), pad = FS(32);
    drawAppBg(g, (int)W0, (int)H0, P);
    // мягкое свечение акцента сверху
    {
        GraphicsPath gp;
        gp.AddEllipse(W0 * 0.1f, -FS(120), W0 * 0.8f, FS(260));
        PathGradientBrush pb(&gp);
        pb.SetCenterColor(withA(P.accent, 60));
        Color e = withA(P.accent, 0);
        int n = 1;
        pb.SetSurroundColors(&e, &n);
        g.FillPath(&pb, &gp);
    }
    drawLogo(g, W0 / 2 - FS(34), FS(34), FS(68));
    Font ft(g_ffSemi, FS(24), g_semiStyle, UnitPixel), fb(g_ffUI, FS(13.5f), FontStyleRegular, UnitPixel),
        fbtn(g_ffSemi, FS(15), g_semiStyle, UnitPixel), fs(g_ffUI, FS(12), FontStyleRegular, UnitPixel);
    drawTextIn(g, T(L"Вход в Lockstep"), &ft, P.text, RectF(pad, FS(118), W0 - 2 * pad, FS(32)), 1);
    {
        StringFormat sf;
        sf.SetAlignment(StringAlignmentCenter);
        SolidBrush tb(P.muted);
        g.DrawString(T(L"Войдите через Steam или Discord - ник подставится сам."), -1, &fb, RectF(pad, FS(162), W0 - 2 * pad, FS(44)), &sf, &tb);
        SolidBrush tb2(withA(P.muted, 170));
        g.DrawString(T(L"Пароль программа не видит: вход подтверждается в браузере."), -1, &fs, RectF(pad, FS(212), W0 - 2 * pad, FS(40)), &sf, &tb2);
    }
    bool busy = g_accLogging != 0;
    RectF sb = gateRect(GA_STEAM);
    if (busy) {
        glassCard(g, P, sb, FS(14), P.dark ? 150 : 220);
        drawTextIn(g, T(L"Подтвердите вход в браузере..."), &fbtn, P.accent, sb, 1);
        RectF cb = gateRect(GA_CANCEL);
        if (g_gateHot == GA_CANCEL) fillRound(g, withA(P.text, 20), cb, FS(8));
        drawTextIn(g, T(L"Отмена"), &fs, P.muted, cb, 1);
    } else {
        // кнопки в цветах сервисов: градиент, логотип, светлеют и светятся при наведении
        auto brandBtn = [&](int id, const wchar_t* prov, const wchar_t* label, Color top, Color bot, Color glow) {
            RectF b = gateRect(id);
            bool hot = g_gateHot == id;
            int d = hot ? 22 : 0;
            for (int q = 3; q >= 1 && hot; --q)
                strokeRound(g, withA(glow, (BYTE)(22 * (4 - q))), FS(1.5f) * q,
                            RectF(b.X - q * FS(1.2f), b.Y - q * FS(1.2f), b.Width + q * FS(2.4f), b.Height + q * FS(2.4f)), FS(14) + q);
            (void)d;
            // фирменный цвет в премиальной подаче: градиент, отблеск, стеклянная грань сверху
            Color mid((BYTE)255, (BYTE)((top.GetR() + bot.GetR()) / 2), (BYTE)((top.GetG() + bot.GetG()) / 2), (BYTE)((top.GetB() + bot.GetB()) / 2));
            (void)mid;
            premiumBtn(g, P, b, FS(14), 1, hot ? 1.0f : 0.0f, glow);  // карбон с фирменной полосой
            std::wstring t = T(label);
            REAL tw = textW(g, t.c_str(), &fbtn), ls = FS(26), gx = b.X + (b.Width - (ls + FS(12) + tw)) / 2;
            if (std::wstring(prov) == L"discord") {  // белый логотип на фирменном фоне - рисуем силуэт белым
                Bitmap* bm = brandLogo(prov);
                if (bm) {
                    ColorMatrix cm = {{{0, 0, 0, 0, 0}, {0, 0, 0, 0, 0}, {0, 0, 0, 0, 0}, {0, 0, 0, 1, 0}, {1, 1, 1, 0, 1}}};
                    ImageAttributes ia;
                    ia.SetColorMatrix(&cm);
                    g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
                    g.DrawImage(bm, RectF(gx, b.Y + (b.Height - ls) / 2, ls, ls), 0, 0, (REAL)bm->GetWidth(), (REAL)bm->GetHeight(), UnitPixel, &ia);
                }
            } else drawBrand(g, prov, RectF(gx, b.Y + (b.Height - ls) / 2, ls, ls), hot ? 1.0f : 0.0f, true);
            drawTextIn(g, t.c_str(), &fbtn, Color(255, 255, 255, 255), RectF(gx + ls + FS(12), b.Y, tw + FS(10), b.Height));
        };
        brandBtn(GA_STEAM, L"steam", L"Войти через Steam", Color(255, 42, 71, 94), Color(255, 23, 26, 33), Color(255, 102, 192, 244));
        brandBtn(GA_DISCORD, L"discord", L"Войти через Discord", Color(255, 104, 117, 245), Color(255, 71, 82, 196), Color(255, 160, 170, 255));
    }
    // ошибка входа
    accLock();
    std::wstring m = g_accMsg;
    bool bad = g_accMsgBad, fresh = g_accMsg[0] && GetTickCount64() - g_accMsgAt < 8000;
    accUnlock();
    if (fresh && bad) {  // ошибка - плашкой под кнопками, в стиле программы
        RectF eb(pad, FS(410), W0 - 2 * pad, FS(48));
        fillRound(g, withA(P.bad, P.dark ? 34 : 26), eb, FS(12));
        strokeRound(g, withA(P.bad, 150), 1.0f, eb, FS(12));
        // значок "!" в кружке
        REAL cx = eb.X + FS(24), cy = eb.Y + eb.Height / 2;
        fillCircle(g, withA(P.bad, 230), cx, cy, FS(10));
        Pen ip(Color(255, 255, 255, 255), FS(2));
        ip.SetStartCap(LineCapRound);
        ip.SetEndCap(LineCapRound);
        g.DrawLine(&ip, cx, cy - FS(5), cx, cy + FS(1));
        fillCircle(g, Color(255, 255, 255, 255), cx, cy + FS(4.5f), FS(1.2f));
        drawTextFit(g, m.c_str(), &fs, P.text, RectF(eb.X + FS(44), eb.Y, eb.Width - FS(56), eb.Height), 0);
    }
    RectF qb = gateRect(GA_QUIT);
    if (g_gateHot == GA_QUIT) fillRound(g, withA(P.text, 16), qb, FS(8));
    drawTextIn(g, T(L"Выйти из программы"), &fs, g_gateHot == GA_QUIT ? P.text : withA(P.muted, 200), qb, 1);
    // язык: поле с флагом и названием, клик открывает выпадающий список
    {
        RectF r = gateRect(GA_LANG0);
        bool hot = g_gateHot == GA_LANG0;
        fillRound(g, withA(P.dark ? Color(255, 0, 0, 0) : Color(255, 255, 255, 255), hot ? (P.dark ? 110 : 200) : (P.dark ? 70 : 160)), r, FS(8));
        strokeRound(g, P.dark ? Color(36, 255, 255, 255) : Color(30, 0, 0, 0), 1.0f, r, FS(8));
        RectF fr(r.X + FS(10), r.Y + (r.Height - FS(15)) / 2, FS(23), FS(15));
        langFlag(g, g_lang, fr);
        Font fl(g_ffSemi, FS(12), g_semiStyle, UnitPixel);
        const wchar_t* nm = (g_lang >= 0 && g_lang < LANG_COUNT) ? LANGS[g_lang].name : L"";
        drawTextIn(g, nm, &fl, hot ? P.text : withA(P.text, 220), RectF(fr.GetRight() + FS(8), r.Y, r.Width - FS(58), r.Height), 0);
        drawTextIn(g, L"\u25BE", &fl, hot ? P.text : P.muted, RectF(r.GetRight() - FS(22), r.Y, FS(16), r.Height), 1);
    }
    dlgChrome(g, P, GATE_W, GATE_H, false, false);
}
static int gateHitAt(REAL x, REAL y) {
    bool busy = g_accLogging != 0;
    if (!busy && gateRect(GA_STEAM).Contains(x, y)) return GA_STEAM;
    if (!busy && gateRect(GA_DISCORD).Contains(x, y)) return GA_DISCORD;
    if (busy && gateRect(GA_CANCEL).Contains(x, y)) return GA_CANCEL;
    if (gateRect(GA_QUIT).Contains(x, y)) return GA_QUIT;
    if (gateRect(GA_LANG0).Contains(x, y)) return GA_LANG0;
    return 0;
}
static LRESULT CALLBACK gateProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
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
            gatePaint(g);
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
        if (wp == 7) {  // плавное появление (из заставки)
            static ULONGLONG t0 = 0;
            if (!t0) t0 = GetTickCount64();
            REAL k = min(1.0f, (GetTickCount64() - t0) / 260.0f);
            if (k >= 1) {
                KillTimer(w, 7);
                t0 = 0;
                SetWindowLongW(w, GWL_EXSTYLE, GetWindowLongW(w, GWL_EXSTYLE) & ~WS_EX_LAYERED);
                RedrawWindow(w, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_ALLCHILDREN);
            } else SetLayeredWindowAttributes(w, 0, (BYTE)(255 * k * k * (3 - 2 * k)), LWA_ALPHA);
            return 0;
        }
        // fallthrough
    case WM_ACC_UPDATE:
        InvalidateRect(w, nullptr, FALSE);
        return 0;
    case WM_MOUSEMOVE: {
        int h = gateHitAt((short)LOWORD(lp), (short)HIWORD(lp));
        if (h != g_gateHot) { g_gateHot = h; InvalidateRect(w, nullptr, FALSE); }
        TRACKMOUSEEVENT t = {sizeof(t), TME_LEAVE, w, 0};
        TrackMouseEvent(&t);
        SetCursor(LoadCursorW(nullptr, h ? IDC_HAND : IDC_ARROW));
        return 0;
    }
    case WM_MOUSELEAVE:
        if (g_gateHot) { g_gateHot = 0; InvalidateRect(w, nullptr, FALSE); }
        return 0;
    case WM_SETCURSOR:
        if ((HWND)wp == w && LOWORD(lp) == HTCLIENT) return TRUE;
        break;
    case WM_LBUTTONDOWN: {
        int h = gateHitAt((short)LOWORD(lp), (short)HIWORD(lp));
        if (h) { g_gatePress = h; SetCapture(w); }
        else { ReleaseCapture(); SendMessageW(w, WM_NCLBUTTONDOWN, HTCAPTION, 0); }
        return 0;
    }
    case WM_LBUTTONUP: {
        int pa = g_gatePress;
        g_gatePress = 0;
        if (GetCapture() == w) ReleaseCapture();
        if (!pa || gateHitAt((short)LOWORD(lp), (short)HIWORD(lp)) != pa) return 0;
        if (pa == GA_STEAM) accPushLong([]() { accBrowserFlow(L"steam", false); });
        else if (pa == GA_DISCORD) accPushLong([]() { accBrowserFlow(L"discord", false); });
        else if (pa == GA_CANCEL) InterlockedExchange(&g_accCancel, 1);
        else if (pa == GA_QUIT) PostMessageW(g_hwnd, WM_CLOSE, 0, 0);
        else if (pa == GA_LANG0) {  // язык - выпадающий список, выбор сразу и навсегда
            int r = langMenu(w, g_lang);
            if (r >= 0 && r != g_lang) {
                cfg.lang = g_lang = r;
                wchar_t v[8];
                swprintf(v, 8, L"%d", cfg.lang);
                WritePrivateProfileStringW(L"overlay", L"lang", v, g_cfgPath);
                SetWindowTextW(w, T(L"Lockstep - вход"));
                langChanged();
            }
        }
        InvalidateRect(w, nullptr, FALSE);
        return 0;
    }
    case WM_KEYDOWN:
        if (wp == VK_RETURN && !g_accLogging) accPushLong([]() { accBrowserFlow(L"steam", false); });
        return 0;
    case WM_CLOSE: return 0;  // закрыть можно только входом или "Выйти из программы"
    case WM_DESTROY:
        g_gate = nullptr;
        return 0;
    }
    return DefWindowProcW(w, msg, wp, lp);
}
static void showLoginGate() {
    if (g_gate) {
        ShowWindow(g_gate, SW_SHOWNORMAL);
        SetForegroundWindow(g_gate);
        return;
    }
    static bool reg = false;
    if (!reg) {
        WNDCLASSEXW wc = {};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = gateProc;
        wc.hInstance = g_inst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hIcon = g_iconBig;
        wc.hIconSm = g_iconSmall;
        wc.style = CS_DROPSHADOW;
        wc.lpszClassName = L"ArcSyncLoginGate_horr1zzon";
        RegisterClassExW(&wc);
        reg = true;
    }
    HDC sdc = GetDC(nullptr);
    g_frDpi = GetDeviceCaps(sdc, LOGPIXELSY);
    g_profDpi = g_frDpi;
    ReleaseDC(nullptr, sdc);
    RECT wa;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    int ww = (int)FS(GATE_W), wh = (int)FS(GATE_H);
    g_gate = CreateWindowExW(WS_EX_APPWINDOW | WS_EX_TOPMOST | WS_EX_LAYERED, L"ArcSyncLoginGate_horr1zzon", T(L"Lockstep - вход"), WS_POPUP | WS_MINIMIZEBOX,
                             wa.left + (wa.right - wa.left - ww) / 2, wa.top + (wa.bottom - wa.top - wh) / 2, ww, wh, nullptr, nullptr, g_inst, nullptr);
    if (!g_gate) return;
    dlgFrame(g_gate, pal());
    SetTimer(g_gate, 1, 500, nullptr);  // состояние входа и сообщения
    SetLayeredWindowAttributes(g_gate, 0, 0, LWA_ALPHA);  // появляется плавно - продолжение заставки
    SetTimer(g_gate, 7, 15, nullptr);
    ShowWindow(g_gate, SW_SHOWNORMAL);
    SetForegroundWindow(g_gate);
}
// вызывается при изменениях аккаунта: вошли - закрыть окно входа (и, если это первый запуск, открыть обучение); вышли - показать снова
static void gateCheck() {
    if (accLoggedIn()) {
        if (g_gate) {
            DestroyWindow(g_gate);
            flash(T(L"вход выполнен"), 1500);
            if (g_gateTut) { g_gateTut = false; PostMessageW(g_hwnd, WM_OPEN_SETTINGS, 1, 0); }
        }
    } else if (!g_gate) {  // вышли из аккаунта: закрыть все окна программы - остается только окно входа
        if (g_mb) { g_mbDone = true; DestroyWindow(g_mb); }
        if (g_prof) { g_profDone = true; DestroyWindow(g_prof); }
        if (g_fb && !g_fbSending) { g_fbDone = true; DestroyWindow(g_fb); }
        if (g_pfWnd) DestroyWindow(g_pfWnd);
        if (g_adWnd) DestroyWindow(g_adWnd);
        if (g_frWnd) DestroyWindow(g_frWnd);
        if (g_set) SendMessageW(g_set, WM_CLOSE, 0, 0);  // как "Отмена": несохраненные изменения откатываются
        showLoginGate();
    }
}
// из главного окна: нужен вход? тогда показать окно входа (tut - после входа открыть обучение)
static bool gateIntercept(bool tut) {
    if (accLoggedIn()) return false;
    if (tut) g_gateTut = true;
    showLoginGate();
    return true;
}

static void accOnUpdate(WPARAM wp) {
    if (wp == 1) {
        accLock();
        std::wstring n = g_accNick;
        accUnlock();
        if (!n.empty() && wcscmp(n.c_str(), g_profNick)) profileSave(g_profName, n.c_str());
    }
    if (g_frWnd) PostMessageW(g_frWnd, WM_ACC_UPDATE, 0, 0);
    if (g_adWnd) PostMessageW(g_adWnd, WM_ACC_UPDATE, 0, 0);
    if (g_pfWnd) PostMessageW(g_pfWnd, WM_ACC_UPDATE, 0, 0);
    if (g_gate) PostMessageW(g_gate, WM_ACC_UPDATE, 0, 0);
    gateCheck();
    if (g_set) InvalidateRect(g_set, nullptr, FALSE);
    g_stSig.clear();
}
// --- смена ника: раз в 30 дней, перед сменой - предупреждение ---
static double nowMs() {
    FILETIME ft;
    GetSystemTimeAsFileTime(&ft);
    ULARGE_INTEGER u = {{ft.dwLowDateTime, ft.dwHighDateTime}};
    return (double)((u.QuadPart - 116444736000000000ULL) / 10000ULL);
}
static std::wstring msDate(double ms) {  // мс от 1970 -> "05.01.2027" (местное время)
    ULARGE_INTEGER u;
    u.QuadPart = (ULONGLONG)ms * 10000ULL + 116444736000000000ULL;
    FILETIME ft = {u.LowPart, u.HighPart}, lf;
    SYSTEMTIME st;
    FileTimeToLocalFileTime(&ft, &lf);
    FileTimeToSystemTime(&lf, &st);
    wchar_t b[32];
    swprintf(b, 32, L"%02d.%02d.%04d", st.wDay, st.wMonth, st.wYear);
    return b;
}
static bool nickCaseOnly(const wchar_t* a, const wchar_t* b) { return _wcsicmp(a, b) == 0; }
// нельзя сменить ник сейчас? - текст ошибки для поля (nullptr - можно)
static const wchar_t* accNickLocked(const wchar_t* nick) {
    if (!accLoggedIn()) return nullptr;
    accLock();
    std::wstring cur = g_accNick;
    double next = g_accNickNext;
    accUnlock();
    if (cur.empty() || nickCaseOnly(nick, cur.c_str()) || next <= nowMs()) return nullptr;
    static wchar_t m[128];
    swprintf(m, 128, T(L"Никнейм можно менять раз в 30 дней - следующая смена %ls"), msDate(next).c_str());
    return m;
}
// перед сменой ника - предупредить; false - передумали
static bool accNickConfirm(HWND owner, const wchar_t* nick) {
    if (!accLoggedIn()) return true;
    accLock();
    std::wstring cur = g_accNick;
    accUnlock();
    if (cur.empty() || nickCaseOnly(nick, cur.c_str())) return true;
    wchar_t t[512];
    swprintf(t, 512, T(L"Новый никнейм: %ls\nСейчас: %ls\n\nСменить никнейм можно раз в 30 дней: следующая смена будет доступна %ls."),
             nick, cur.c_str(), msDate(nowMs() + 30 * 86400000.0).c_str());
    return appConfirm(owner, T(L"Сменить никнейм?"), t, T(L"Сменить"), false);
}

// ник изменили в окне профиля: если вошли в аккаунт - поменять и на сервере
static void accNickChanged() {
    if (!accLoggedIn()) return;
    std::wstring n = g_profNick;
    accLock();
    bool same = n == g_accNick;
    accUnlock();
    if (same) return;
    accPush([n]() {
        std::string r;
        int code = apiCall(L"POST", L"/a/nick", "{\"nick\":\"" + jEsc(n) + "\"}", &r);
        JV j;
        jParseUtf8(r, j);
        if (j[L"nickNext"].t == 2) { accLock(); g_accNickNext = j[L"nickNext"].n; accUnlock(); }
        if (code == 200 && j[L"ok"].num()) {
            accLock();
            g_accNick = j[L"nick"].str();
            accUnlock();
            accSetMsg(L"Никнейм изменен", false);
        } else {
            std::wstring e = j[L"err"].str();
            accSetMsg(e.empty() ? T(L"Не удалось изменить никнейм") : e.c_str(), true);
            PostMessageW(g_hwnd, WM_ACC_UPDATE, 1, 0);  // вернуть ник аккаунта
        }
    });
}

static bool nickOk() { return g_profNick[0] && !checkNick(g_profNick); }

static void accStart() {
    accLock();
    accUnlock();
    frCfgLoad();
    nvolLoad();
    accLoadToken();
    g_accEvt = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    g_raidEvt = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    CloseHandle(CreateThread(nullptr, 0, accThread, nullptr, 0, nullptr));
    CloseHandle(CreateThread(nullptr, 0, bellThread, nullptr, 0, nullptr));  // «звонок»: мгновенные толчки с сервера
    CloseHandle(CreateThread(nullptr, 0, raidThread, nullptr, 0, nullptr));
}

