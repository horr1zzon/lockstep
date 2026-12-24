static bool appConfirm(HWND owner, const std::wstring& title, const std::wstring& text, const std::wstring& ok, bool danger, const std::wstring& cancel, int hExtra);
static void frRepaint();  // окно друзей (window.inc)
static void panelRedraw();  // оверлей друзей (overlay.inc)
static int themeMenu(HWND owner, int cur);  // список тем (window.inc)
static int langMenu(HWND owner, int cur);   // выбор языка с флагами (window.inc)
// --- пошаговое обучение ---
// Затемняем окно, оставляя "окно" на объясняемом пункте; карточка с текстом и кнопками Назад/Далее.
// Координаты - в логических единицах окна настроек (как SF()).
struct TutStep { int page; float x, y, w, h; const wchar_t* title; const wchar_t* text; int kgrp; int scroll; };
// kgrp: 1..5 - раскрыть группу «Управления» и подсветить её целиком (место считается по раскладке); scroll: 1 - «Внешний вид» пролистан вниз
// Порядок - как вкладки в боковом меню. Карточка с текстом ставится рядом с подсветкой, не закрывая её.
static const TutStep TUT[] = {
    {PG_ACCOUNT, 0, 0, 0, 0, L"Добро пожаловать в Lockstep",
     L"Оверлей поверх игры показывает секунды, синхронные у вас и у друзей. Договоритесь о секунде старта - и все жмут "
     L"кнопку запуска рейда в один момент. За минуту покажем, что где настраивается."},
    {PG_ACCOUNT, 12, 72, 176, 36, L"Синхронизация времени",
     L"Время сверяется с серверами точного времени. Зеленый - все в порядке, ±мс - погрешность. Красный \"нет NTP\" "
     L"значит, что программа идет по часам ПК и у пользователей секунды могут расходиться."},
    {PG_ACCOUNT, 8, 120, 184, 268, L"Разделы настроек",
     L"Аккаунт, внешний вид, клавиши, таймер, звуки уведомлений и общие параметры. Пройдемся по каждому."},
    {PG_ACCOUNT, 14, 396, 172, 44, L"Обратная связь",
     L"Сообщить об ошибке или предложить идею. К сообщению можно приложить скриншот."},
    {PG_ACCOUNT, 220, 64, 640, 252, L"Мой аккаунт",
     L"Вход через Steam или Discord. После входа появятся друзья, группы, личный чат и профиль со значками и баннером."},
    {PG_LOOK, 470, 10, 310, 82, L"Тема",
     L"16 тем для окон программы. \"Применить к оверлеям\" - та же тема и на оверлеях поверх игры."},
    {PG_LOOK, 220, 98, 220, 512, L"Элементы оверлея",
     L"Каждую надпись и каждый цвет оверлея можно настроить. Выберите элемент в списке - справа появится его редактор."},
    {PG_LOOK, 452, 98, 408, 190, L"Текст и шрифт",
     L"Свой текст надписи, любой установленный шрифт, жирный/курсив и размер."},
    {PG_LOOK, 452, 288, 408, 286, L"Цвет",
     L"Цветовой круг, яркость и прозрачность, HEX-код, пипетка с любого места экрана, недавние цвета и палитра."},
    {PG_LOOK, 452, 322, 408, 222, L"Стили",
     L"Применить шрифт или цвет ко всему тексту, готовые стили и код стиля, который можно скопировать и отправить друзьям. "
     L"Вкладка листается колесиком мыши.", 0, 1},
    {PG_LOOK, 220, 558, 640, 92, L"Новогоднее оформление",
     L"Снег и сосульки в окнах программы и на оверлеях. Включается отдельно для программы и для оверлеев.", 0, 1},
    {PG_KEYS, 220, 64, 640, 590, L"Горячие клавиши",
     L"Все действия работают прямо из игры. Кликните по сочетанию справа и нажмите новое. Esc - отмена, "
     L"Backspace - очистить."},
    {PG_KEYS, 220, 64, 640, 38, L"Поиск",
     L"Найдите действие по названию, не раскрывая группы."},
    {PG_KEYS, 0, 0, 0, 0, L"Оверлей",
     L"Свободное перемещение: перетащить оверлей и менять размер за края, затем нажать еще раз, чтобы закрепить. "
     L"Скрыть или показать все оверлеи, скрыть только таймер.", 1},
    {PG_KEYS, 0, 0, 0, 0, L"Размер и прозрачность",
     L"Оверлей больше и меньше: короткое нажатие - на 1%, удержание - с разгоном. Прозрачность бледнее и плотнее.", 2},
    {PG_KEYS, 0, 0, 0, 0, L"Таймер и обратный отсчёт",
     L"Переключение таймера и обратного отсчета, старт и стоп отсчета, звуковой отсчет 3-2-1 и ручная сверка времени.", 3},
    {PG_KEYS, 0, 0, 0, 0, L"Друзья и группа",
     L"Открыть окно друзей и включить или выключить \"Не беспокоить\".", 4},
    {PG_KEYS, 0, 0, 0, 0, L"Программа",
     L"Открыть это окно настроек и полностью закрыть Lockstep вместе со значком в трее.", 5},
    {PG_TIMER, 230, 100, 400, 78, L"Секунда старта",
     L"Секунда, на которую все договариваются нажать запуск рейда. На ней оверлей подаст сигнал: звуком, если включен звуковой "
     L"отсчет, иначе вспышкой."},
    {PG_TIMER, 230, 180, 620, 42, L"Звуковой отсчет",
     L"Короткие сигналы на трех последних секундах и длинный - на секунде старта. Можно не смотреть на таймер."},
    {PG_TIMER, 230, 222, 620, 110, L"Звук сигналов",
     L"Набор готовых звуков для отсчета."},
    {PG_TIMER, 230, 334, 620, 46, L"Громкость и проверка",
     L"Громкость сигналов отдельно от системной. \"Проверить\" проигрывает весь отсчет 3-2-1."},
    {PG_TIMER, 220, 404, 640, 166, L"Оверлей",
     L"Размер и видимость карточки таймера, компактный режим - только секунды и полоса."},
    {PG_SOUND, 220, 64, 640, 288, L"Звуки уведомлений",
     L"Громкость каждого звука отдельно: нок друга, сообщение, приглашение, обновление и награда. 0% выключает звук, "
     L"\"Послушать\" проигрывает его."},
    {PG_GENERAL, 220, 64, 640, 232, L"Система",
     L"Автозапуск с Windows, язык программы, заставка при запуске, имя и никнейм и папка с настройками."},
    {PG_GENERAL, 220, 308, 640, 160, L"Поведение",
     L"Визуальное уведомление на секунде старта, показ только поверх Arc Raiders и быстрые позиции в меню трея."},
    {PG_GENERAL, 220, 480, 640, 164, L"Синхронизация и помощь",
     L"Точность, сервер и время последней сверки, проверка обновлений. Здесь же можно снова пройти это обучение."},
    {PG_GENERAL, 210, SET_H - 60, 660, 54, L"Сохранение",
     L"\"Применить\" - включить изменения, не закрывая окно. \"Сохранить\" - применить и закрыть. "
     L"\"Отмена\" - вернуть как было. \"По умолчанию\" - сбросить настройки на открытой вкладке."},
    {PG_GENERAL, 0, 0, 0, 0, L"Готово!",
     L"Настройки открываются сочетанием Ctrl+Alt+O или через значок Lockstep в трее. Удачных рейдов!"},
};
static const int TUT_N = sizeof(TUT) / sizeof(TUT[0]);
static ULONGLONG g_tutT = 0;
static RectF g_tutFrom, g_tutCur;
static const int TUT_ANIM_MS = 280;

static void setPage(int p);
static void layoutControls();
static void settingsTips(HWND w);

static int kGrpCount(int b);
static RectF tutTarget(int i) {
    const TutStep& s = TUT[i];
    if (s.kgrp > 0) {  // группа «Управления»: остальные свёрнуты, эта раскрыта
        REAL y = SF(64 + 38 + 12);
        for (int b = 0; b < s.kgrp - 1; ++b) y += SF(46 + 8);
        return RectF(SF(CX), y, SF(CWID), SF(46) + kGrpCount(s.kgrp - 1) * SF(36) + SF(8));
    }
    if (s.w <= 0) return RectF(SF(SET_W / 2), SF(SET_H / 2), 0, 0);
    RectF r(SF(s.x), SF(s.y), SF(s.w), SF(s.h));
    // содержимое вкладок сдвинуто вниз на полосу поиска; шапку (тема, y<58), саму полосу поиска (тонкая на y=64) и футер не трогаем
    if (s.x >= CX && s.y >= 58 && s.y < SET_H - 70 && !(s.h <= 40 && s.y <= 70)) {
        r.Y += SF(SRCH);
        if (r.GetBottom() > SF(SET_H - 66)) r.Height = SF(SET_H - 66) - r.Y;
    }
    return r;
}

static void tutGo(int i) {
    if (i < 0) i = 0;
    g_tutFrom = g_tutCur;
    g_tut = i;
    g_tutT = GetTickCount64();
    if (TUT[i].page != g_page) setPage(TUT[i].page);
    if (TUT[i].page == PG_LOOK) { g_lookScroll = TUT[i].scroll ? lookMaxScroll() : 0; layoutControls(); g_lookSS.sync(g_lookScroll); }
    if (TUT[i].page == PG_KEYS) {
        int want = TUT[i].kgrp > 0 ? TUT[i].kgrp - 1 : -1;
        if (want >= 0 && !g_kOpenB[want]) kToggle(want);
        if (want < 0 && TUT[i].w > 0 && !g_kOpenB[0]) kToggle(0);  // страница целиком - как при открытии: первая группа раскрыта
    }
    animKick();
    if (g_set) InvalidateRect(g_set, nullptr, FALSE);
}

static void tutStart() {
    g_tutCur = RectF(SF(SET_W / 2), SF(SET_H / 2), 0, 0);
    tutGo(0);
    layoutControls();
    settingsTips(g_set);
}

static void tutEnd() {
    g_tut = -1;
    if (!cfg.tutDone) {
        cfg.tutDone = 1;
        CreateDirectoryW(g_cfgDir, nullptr);
        WritePrivateProfileStringW(L"overlay", L"tutDone", L"1", g_cfgPath);
    }
    layoutControls();
    settingsTips(g_set);
    if (g_set) InvalidateRect(g_set, nullptr, FALSE);
}



// Абзац с ручным переносом по словам и увеличенным межстрочным интервалом (для обучения).
// draw=false - только измерить высоту.
static REAL paragraph(Graphics& g, const wchar_t* s, Font* f, const Color& c, REAL x, REAL y, REAL w, REAL lineK, bool draw) {
    REAL lh = f->GetHeight(&g) * lineK;
    std::wstring line, word;
    REAL yy = y;
    SolidBrush b(c);
    StringFormat* sf = typoFormat();
    auto flush = [&]() {
        if (draw && !line.empty()) g.DrawString(line.c_str(), -1, f, PointF(x, yy), sf, &b);
        yy += lh;
        line.clear();
    };
    const wchar_t* p = s;
    while (true) {
        if (*p == L' ' || *p == L'\n' || *p == 0) {
            if (!word.empty()) {
                std::wstring test = line.empty() ? word : line + L" " + word;
                if (!line.empty() && textW(g, test.c_str(), f) > w) {
                    flush();
                    line = word;
                } else {
                    line = test;
                }
                word.clear();
            }
            if (*p == L'\n') flush();
            if (*p == 0) break;
        } else {
            word += *p;
        }
        ++p;
    }
    if (!line.empty()) flush();
    return yy - y;
}

static void tutDraw(UI& u) {
    if (g_tut < 0) return;
    const Pal& P = spal();
    Graphics& g = *u.g;
    if (u.mode == UI_HIT) u.hit = W_TUTBLOCK;  // под затемнением ничего не нажимается
    REAL a = easeOut((REAL)(GetTickCount64() - g_tutT) / TUT_ANIM_MS);
    RectF to = tutTarget(g_tut);
    RectF h(g_tutFrom.X + (to.X - g_tutFrom.X) * a, g_tutFrom.Y + (to.Y - g_tutFrom.Y) * a,
            g_tutFrom.Width + (to.Width - g_tutFrom.Width) * a, g_tutFrom.Height + (to.Height - g_tutFrom.Height) * a);
    if (u.mode == UI_PAINT) g_tutCur = h;
    REAL W0 = SF(SET_W), H0 = SF(SET_H);
    if (u.mode == UI_PAINT) {
        GraphicsPath dim(FillModeAlternate);
        dim.AddRectangle(RectF(0, 0, W0, H0));
        if (h.Width > 1 && h.Height > 1) {
            GraphicsPath hole;
            roundPath(hole, h.X, h.Y, h.Width, h.Height, SF(12));
            dim.AddPath(&hole, FALSE);
        }
        SolidBrush db(Color(P.dark ? 190 : 140, 4, 6, 10));
        g.FillPath(&db, &dim);
        if (h.Width > 1 && h.Height > 1) {
            REAL pulse = 0.5f + 0.5f * sinf((REAL)(GetTickCount64() % 1600) / 1600.0f * 6.2832f);
            strokeRound(g, withA(P.accent, (BYTE)(150 + 105 * pulse)), SF(2), h, SF(12));
        }
    }
    // карточка: справа, слева, снизу или сверху от подсветки - где помещается
    const TutStep& st = TUT[g_tut];
    REAL cw = SF(370), pad = SF(22);
    const wchar_t* title = T(st.title);
    const wchar_t* text = T(st.text);
    REAL textH = paragraph(g, text, sTut, P.text, 0, 0, cw - 2 * pad, 1.45f, false);
    REAL ch = pad + SF(16) + SF(6) + SF(28) + SF(10) + textH + SF(14) + SF(34) + pad;
    REAL m = SF(16);
    RectF c;
    if (to.Width <= 0) c = RectF((W0 - cw) / 2, (H0 - ch) / 2, cw, ch);
    else if (to.GetRight() + m + cw <= W0 - SF(10)) c = RectF(to.GetRight() + m, to.Y + to.Height / 2 - ch / 2, cw, ch);
    else if (to.X - m - cw >= SF(10)) c = RectF(to.X - m - cw, to.Y + to.Height / 2 - ch / 2, cw, ch);
    else if (to.GetBottom() + m + ch <= H0 - SF(10)) c = RectF(to.X + to.Width / 2 - cw / 2, to.GetBottom() + m, cw, ch);
    else c = RectF(to.X + to.Width / 2 - cw / 2, to.Y - m - ch, cw, ch);
    if (c.X < SF(10)) c.X = SF(10);
    if (c.GetRight() > W0 - SF(10)) c.X = W0 - SF(10) - cw;
    if (c.Y < SF(48)) c.Y = SF(48);
    if (c.GetBottom() > H0 - SF(10)) c.Y = H0 - SF(10) - ch;
    REAL ca = easeOut((REAL)(GetTickCount64() - g_tutT) / 200.0f);
    c.Y += SF(8) * (1 - ca);
    if (u.mode == UI_PAINT) {
        RectF sh(c.X, c.Y + SF(4), c.Width, c.Height);
        fillRound(g, Color(90, 0, 0, 0), sh, SF(14));
        fillRound(g, P.dark ? Color(255, 0x1B, 0x21, 0x2C) : Color(255, 255, 255, 255), c, SF(14));
        strokeRound(g, withA(P.accent, 140), 1.0f, c, SF(14));
        wchar_t step[48];
        swprintf(step, 48, T(L"ШАГ %d ИЗ %d"), g_tut + 1, TUT_N);
        drawTextIn(g, step, sCap, P.accent, RectF(c.X + pad, c.Y + pad, cw - 2 * pad, SF(16)));
        // точки прогресса
        REAL dx = c.GetRight() - pad - TUT_N * SF(7);
        for (int i = 0; i < TUT_N; ++i)
            fillCircle(g, i == g_tut ? P.accent : withA(P.muted, 90), dx + i * SF(7) + SF(2.5f), c.Y + pad + SF(8), i == g_tut ? SF(2.8f) : SF(2));
        drawTextIn(g, title, sH1, P.text, RectF(c.X + pad, c.Y + pad + SF(22), cw - 2 * pad, SF(30)));
        paragraph(g, text, sTut, P.dark ? Color(255, 255, 255, 255) : P.text, c.X + pad, c.Y + pad + SF(60), cw - 2 * pad, 1.45f, true);
    }
    REAL by = c.GetBottom() - pad - SF(34);
    bool last = g_tut == TUT_N - 1;
    if (!last) uiButton(u, W_TUTSKIP, RectF(c.X + pad - SF(8), by, SF(110), SF(34)), L"Пропустить", 2, 0, false, nullptr);
    if (g_tut > 0) uiButton(u, W_TUTBACK, RectF(c.GetRight() - pad - SF(110) - SF(8) - SF(84), by, SF(84), SF(34)), L"Назад", 0, 0, false, nullptr);
    uiButton(u, W_TUTNEXT, RectF(c.GetRight() - pad - SF(110), by, SF(110), SF(34)), last ? L"Готово" : L"Далее", 1, 0, false, nullptr);
}

static void settingsUI(UI& u, int cw, int ch) {
    const Pal& P = spal();
    Graphics& g = *u.g;
    if (u.mode == UI_PAINT) { if (P.dark) drawAuroraBg(g, cw, ch); else drawAppBg(g, cw, ch, P); g_helpTip = nullptr; }

    // боковое меню - стеклянная панель; отступы слева и справа одинаковые
    RectF side(0, 0, SF(200), (REAL)ch);
    const REAL sx = SF(10), sw = SF(180), ix = sx + SF(8), iw = sw - SF(16);  // панель и пункты внутри нее
    wchar_t sub[64];
    wcscpy(sub, L"by horr1zzon");  // версия - внизу бокового меню
    if (u.mode == UI_PAINT) {
        if (P.dark) glassPane(g, RectF(sx, SF(10), sw, (REAL)ch - SF(20)), SF(14));
        else glassCard(g, P, RectF(sx, SF(10), sw, (REAL)ch - SF(20)), SF(14), 200);
        wxDrift(g, RectF(sx + SF(4), SF(10), sw - SF(8), SF(10)), 11);
        drawMark(g, ix + SF(2), SF(22), SF(40));
        drawTextFit(g, L"LOCKSTEP", sBrand, P.text, RectF(ix + SF(50), SF(21), iw - SF(52), SF(22)), 0);
        drawTextFit(g, sub, sByline, P.muted, RectF(ix + SF(50), SF(43), iw - SF(74), SF(20)), 0);
        // версия - тихой строкой внизу бокового меню
        wchar_t ver[48];
#ifdef TEST_BUILD
        swprintf(ver, 48, L"%ls TEST", appVer());
#else
        swprintf(ver, 48, L"Lockstep %ls", appVer());
#endif
        drawTextIn(g, ver, sSmall, withA(P.muted, 170), RectF(sx, (REAL)ch - SF(44), sw, SF(20)), 1);
        wchar_t st[64];
        Color sc;
        syncStatus(st, 64, sc);
        REAL tw = textW(g, st, sSmallSemi);
        RectF pill(ix, SF(78), min(iw, SF(28) + tw), SF(24));
        fillRound(g, withA(sc, P.dark ? 40 : 30), pill, pill.Height / 2);
        fillCircle(g, sc, pill.X + SF(12), pill.Y + pill.Height / 2, SF(3.5f));
        drawTextIn(g, st, sSmallSemi, sc, RectF(pill.X + SF(22), pill.Y, pill.Width - SF(26), pill.Height));
    }
    // "?" - сразу после строки версии, по ее центру
    uiHelp(u, W_HELPABOUT, ix + SF(50) + min(iw - SF(74), textW(g, sub, sByline)) + SF(6), SF(53),
           L"Lockstep - таймер синхронного старта рейда для Arc Raiders. Время сверяется с серверами точного времени (NTP), "
           L"поэтому у всех друзей секунда меняется одновременно. Неофициальная фанатская программа, не связана с Embark Studios.");
    static const wchar_t* tabs[PG_COUNT] = {L"Управление", L"Оверлей", L"Внешний вид", L"Общие", L"Мой аккаунт", L"Звуки"};
    static const wchar_t icons[PG_COUNT] = {0xE765, 0xE916, 0xE790, 0xE713, 0xE77B, 0xE767};
    if (u.mode == UI_PAINT) {  // выделение вкладки плавно переезжает
        RectF r(ix, SF(124) + g_tabA * SF(44), iw, SF(40));
        premiumBtn(g, P, r, SF(10), 4, 0);  // «Плитки»: выбранная вкладка залита синим
    }
    for (int k = 0; k < PG_COUNT; ++k) {
        int i = TAB_ORDER[k];
        RectF r(ix, SF(124) + k * SF(44), iw, SF(40));
        bool hot = uiRegion(u, W_TAB0 + i, r);
        if (u.mode != UI_PAINT) continue;
        bool sel = g_page == i;
        if (!sel) hoverFill(g, W_TAB0 + i, r, SF(9), P.hover);
        Color tc = sel ? Color(255, 255, 255, 255) : (hot ? P.text : P.muted);
        drawIcon(g, icons[i], L"•", sIconL, sSemi, tc, RectF(r.X + SF(10), r.Y, SF(24), r.Height));
        drawTextIn(g, tabs[i], sel ? sSemi : sBody, tc, RectF(r.X + SF(42), r.Y, r.Width - SF(48), r.Height));
    }

    {   // глобальный поиск по настройкам - полоса во всю ширину на всех вкладках (на месте бывшего поиска «Управления»)
        RectF gsb(SF(CX), SF(64), SF(CWID), SF(38));
        if (u.mode == UI_PAINT) { uiFieldBox(u, gsb, g_edSearch); drawIcon(g, 0xE721, L"", sIcon, sSemi, P.muted, RectF(gsb.X + SF(12), gsb.Y, SF(20), gsb.Height)); }
    }
    // заголовок вкладки
    static const wchar_t* titles[PG_COUNT] = {L"Управление", L"Таймер и оверлей", L"Внешний вид", L"Общие", L"Мой аккаунт", L"Звуки уведомлений"};
    REAL pa = u.mode == UI_PAINT ? pageAnim() : 1;
    if (pa < 1) g.TranslateTransform(0, SF(10) * (1 - pa));
    if (u.mode == UI_PAINT) drawTextIn(g, titles[g_page], sH1, P.text, RectF(SF(CX), SF(18), SF(300), SF(34)));

    std::wstring gq;
    if (g_edSearch) { wchar_t qb[64] = L""; GetWindowTextW(g_edSearch, qb, 64); gq = lowerW(qb); }
    while (!gq.empty() && gq.back() == L' ') gq.pop_back();
    bool searchActive = !gq.empty() && g_tut < 0;
    if (u.mode == UI_PAINT) g_srchFlashHit = false;  // ряд настройки ловится заново на каждом кадре в uiRegion
    bool scrollPage = !searchActive && (g_page == PG_TIMER || g_page == PG_LOOK);  // эти вкладки сами сдвигают содержимое под полосу поиска
    GraphicsState cst = 0;
    if (!scrollPage) { if (u.mode == UI_PAINT) { cst = g.Save(); g.TranslateTransform(0, SF(SRCH)); } g_uiDy = SF(SRCH); }  // остальные вкладки сдвигаем централизованно
    if (searchActive) pageSearch(u, gq);
    else switch (g_page) {
    case PG_KEYS: pageKeys(u); break;
    case PG_TIMER: pageTimer(u); break;
    case PG_LOOK: pageLook(u); break;
    case PG_GENERAL: pageGeneral(u); break;
    case PG_ACCOUNT: pageAccount(u); break;
    case PG_SOUND: pageSound(u); break;
    }
    if (!scrollPage) { if (u.mode == UI_PAINT) g.Restore(cst); g_uiDy = 0; }
    if (pa < 1) g.ResetTransform();  // новая вкладка въезжает снизу (без заливки - под ней фон-аврора)
    if (u.mode == UI_PAINT && g_srchFlashAt && !searchActive) {
        if (g_srchFlashId) {                                  // точная подсветка ряда настройки (поймана в uiRegion)
            if (g_srchFlashHit && g_srchFlashRC.GetBottom() > SF(60) && g_srchFlashRC.Y < SF(SET_H - 62)) srchFlashRect(g, g_srchFlashRC, SF(10));
        } else if (g_srchFlashPg == g_page) {                 // нет точного контрола - подсветка области вкладки
            REAL top = (g_page == PG_LOOK ? SF(LOOK_TOP) : SF(64)) + SF(SRCH);
            srchFlashRect(g, RectF(SF(CX), top, SF(CWID), SF(SET_H - 62) - top), SF(14));
        }
    }
    if (u.mode == UI_PAINT && g_srchScrollWant && g_srchFlashHit && g_srchScrollVC > 0) {  // прокрутить к найденной настройке: центр, либо край списка (кламп), плавно
        REAL cc = g_srchFlashRC.Y + g_srchFlashRC.Height / 2, delta = cc - g_srchScrollVC;
        if (fabsf(delta) > 1.0f) {
            if (g_page == PG_TIMER) { g_timerSS.cur = g_timerScroll; g_timerSS.set(0.0f, timerMaxScroll(), g_timerScroll + delta); SetTimer(g_set, 9, 16, nullptr); }
            else if (g_page == PG_LOOK) { g_lookSS.cur = g_lookScroll; g_lookSS.set(0.0f, lookMaxScroll(), g_lookScroll + delta); SetTimer(g_set, 9, 16, nullptr); }
        }
        g_srchScrollWant = false;
    }

    // канал в Telegram - под обратной связью: тихая карточка с голубым оттенком Telegram (не кнопка, не кричит),
    // значок - круг с градиентом и самолётиком, две строки; при наведении оттенок и рамка ярче, самолётик чуть взлетает
    {
        RectF tr(SF(18), SF(444), SF(164), SF(40));
        bool th = uiRegion(u, W_TGLINK, tr);
        if (u.mode == UI_PAINT) {
            static ULONGLONG hotAt = 0; static bool was = false;
            if (th && !was) hotAt = GetTickCount64();
            was = th;
            REAL k = th ? min(1.0f, (GetTickCount64() - hotAt) / 180.0f) : 0;
            if (th && k < 1) InvalidateRect(g_set, nullptr, FALSE);
            {   // фон: слева голубой оттенок, к правому краю гаснет
                GraphicsPath gp; roundPath(gp, tr.X, tr.Y, tr.Width, tr.Height, SF(10));
                LinearGradientBrush lb(PointF(tr.X, 0), PointF(tr.X + tr.Width, 0),
                                       Color((BYTE)(26 + 22 * k), 42, 171, 238), Color((BYTE)(6 + 8 * k), 42, 171, 238));
                g.FillPath(&lb, &gp);
                Pen pn(Color((BYTE)(46 + 50 * k), 64, 180, 240), SF(1)); g.DrawPath(&pn, &gp);
            }
            REAL cx = tr.X + SF(19), cy = tr.Y + tr.Height / 2, rr = SF(11);
            {   // круг с градиентом как у Telegram
                GraphicsPath cp; cp.AddEllipse(cx - rr, cy - rr, rr * 2, rr * 2);
                LinearGradientBrush cb(PointF(cx, cy - rr), PointF(cx, cy + rr), Color(255, 55, 174, 226), Color(255, 30, 150, 200));
                g.FillPath(&cb, &cp);
            }
            REAL dx = SF(1.2f) * k, dy = -SF(1.2f) * k;
            PointF pl[4] = {PointF(cx - rr * 0.52f + dx, cy + rr * 0.02f + dy), PointF(cx + rr * 0.50f + dx, cy - rr * 0.42f + dy),
                            PointF(cx + rr * 0.30f + dx, cy + rr * 0.46f + dy), PointF(cx - rr * 0.08f + dx, cy + rr * 0.20f + dy)};
            SolidBrush wb(Color(255, 255, 255, 255)); g.FillPolygon(&wb, pl, 4);
            REAL tx = tr.X + SF(36), tw = tr.Width - SF(40);
            drawTextIn(g, L"Наш Telegram", sSmallSemi, th ? P.text : Color(235, 225, 232, 240), RectF(tx, tr.Y + SF(3), tw, SF(18)));
            drawTextIn(g, L"новости проекта", sSmall, Color((BYTE)(150 + 60 * k), 120, 190, 235), RectF(tx, tr.Y + SF(19), tw, SF(16)));
        }
    }
    // обратная связь - в боковом меню, под вкладками
    uiButton(u, W_FEEDBACK, RectF(SF(18), SF(400), SF(164), SF(36)), L"Обратная связь", 0, 0xE8BD);
    // нижняя панель
    REAL by = SF(SET_H - 52), bh = SF(36);
    uiButton(u, W_DEF, RectF(SF(CX - 8), by, SF(170), bh), L"По умолчанию", 2, 0xE72C);
    REAL right = SF(CX + CWID);
    // слева направо: Сохранить, Применить, Отмена
    RectF bc(right - SF(100), by, SF(100), bh);
    RectF ba(bc.X - SF(10) - SF(114), by, SF(114), bh);
    RectF bs(ba.X - SF(10) - SF(196), by, SF(196), bh);
    uiButton(u, W_SAVE, bs, L"Сохранить и закрыть", 1);  // «Плитки»: главная - синяя, шире под длинную надпись
    uiButton(u, W_APPLY, ba, L"Применить", 0);
    uiColorButton(u, W_CANCEL, bc, L"Отмена", Color(0xF6, 0x9E, 0x16, 0x1C), Color(255, 255, 255, 255));
    if (u.mode == UI_PAINT && g_setMsg[0] && GetTickCount64() < g_setMsgUntil) {
        // уведомление - карточкой в боковом меню
        Color mc = g_setMsgBad ? P.bad : P.go;
        RectF box(SF(12), SF(492), SF(176), SF(96));
        fillRound(g, withA(mc, P.dark ? 34 : 26), box, SF(10));
        strokeRound(g, withA(mc, 140), 1.0f, box, SF(10));
        drawTextWrap(g, g_setMsg, sSmallSemi, mc, RectF(box.X + SF(12), box.Y + SF(10), box.Width - SF(24), box.Height - SF(16)));
    }
    tutDraw(u);
    // свои кнопки окна: свернуть и закрыть
    {
        REAL bw = SF(34), bh2 = SF(28), top = SF(10);
        RectF rc(SF(SET_W) - SF(10) - bw, top, bw, bh2), rm(rc.X - SF(4) - bw, top, bw, bh2);
        bool hm = uiRegion(u, W_WMIN, rm), hc = uiRegion(u, W_WCLOSE, rc);
        if (u.mode == UI_PAINT) {
            REAL am = hovAmt(W_WMIN), ac = hovAmt(W_WCLOSE);
            if (am > 0.01f) fillRound(g, withA(P.hover, (BYTE)(P.hover.GetA() * am)), rm, SF(8));
            if (ac > 0.01f) fillRound(g, Color((BYTE)(235 * ac), 0xE5, 0x48, 0x4D), rc, SF(8));
            Pen pm(hm ? P.text : P.muted, SF(1.4f));
            REAL cx = rm.X + rm.Width / 2, cy = rm.Y + rm.Height / 2;
            g.DrawLine(&pm, cx - SF(5), cy, cx + SF(5), cy);
            Color xc = hc ? Color(255, 255, 255, 255) : P.muted;
            Pen px2(xc, SF(1.4f));
            cx = rc.X + rc.Width / 2;
            cy = rc.Y + rc.Height / 2;
            REAL d = SF(4.6f);
            g.DrawLine(&px2, cx - d, cy - d, cx + d, cy + d);
            g.DrawLine(&px2, cx - d, cy + d, cx + d, cy - d);
        }
    }
    if (u.mode == UI_PAINT) { RECT was = g_helpTipBox; drawHelpTip(g, P, (REAL)cw, (REAL)ch); if (!EqualRect(&was, &g_helpTipBox)) { tipClipChildren(g_set); RECT u2; UnionRect(&u2, &was, &g_helpTipBox); InvalidateRect(g_set, &u2, FALSE); } }
}

static int settingsHit(HWND w, POINT pt) {
    HDC dc = GetDC(w);
    int id;
    {
        Graphics g(dc);
        RECT rc;
        GetClientRect(w, &rc);
        g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);  // ширина текста - как при отрисовке, иначе "?" съезжает
        UI u = {&g, UI_HIT, pt, W_NONE};
        settingsUI(u, rc.right, rc.bottom);
        id = u.hit;
    }
    ReleaseDC(w, dc);
    return id;
}

static void settingsTips(HWND w) {
    if (g_setTip) DestroyWindow(g_setTip);
    g_setTip = nullptr;
    return;  // подсказки "?" рисуются самой программой (системные подсказки забирали мышь - обводка мигала)
    g_setTip = makeTooltip(w, spal().dark);
    if (!g_setTip) return;
    HDC dc = GetDC(w);
    {
        Graphics g(dc);
        RECT rc;
        GetClientRect(w, &rc);
        g_tipCount = 0;
        UI u = {&g, UI_TIPS, {-1, -1}, W_NONE};
        settingsUI(u, rc.right, rc.bottom);
    }
    ReleaseDC(w, dc);
    for (int i = 0; i < g_tipCount; ++i) {
        TTTOOLINFOW ti = {};
        ti.cbSize = sizeof(ti);
        ti.uFlags = TTF_SUBCLASS;
        ti.hwnd = w;
        ti.uId = g_tips[i].id;
        ti.rect = {(LONG)g_tips[i].r.X, (LONG)g_tips[i].r.Y, (LONG)g_tips[i].r.GetRight(), (LONG)g_tips[i].r.GetBottom()};
        ti.lpszText = (LPWSTR)g_tips[i].text;
        SendMessageW(g_setTip, TTM_ADDTOOLW, 0, (LPARAM)&ti);
    }
}

static void setMsg(const wchar_t* s, bool bad = false) {
    wcsncpy(g_setMsg, s, 159);
    g_setMsg[159] = 0;
    g_setMsgBad = bad;
    g_setMsgUntil = GetTickCount64() + 3000;
    if (g_set) InvalidateRect(g_set, nullptr, FALSE);
}

// нативные поля (текст, код цвета, шрифт)

static wchar_t (*g_fontNames)[64];
static int g_fontCount = 0;

static int CALLBACK fontEnumProc(const LOGFONTW* lf, const TEXTMETRICW*, DWORD, LPARAM) {
    if (lf->lfFaceName[0] == L'@' || g_fontCount >= 1500) return 1;
    if (lf->lfCharSet == SYMBOL_CHARSET) return 1;  // Wingdings, Webdings, Symbol и т.п. - значки вместо букв
    wcsncpy(g_fontNames[g_fontCount], lf->lfFaceName, 63);
    g_fontNames[g_fontCount][63] = 0;
    ++g_fontCount;
    return 1;
}

static int fontCmp(const void* a, const void* b) { return _wcsicmp((const wchar_t*)a, (const wchar_t*)b); }

static void enumFonts() {
    if (g_fontNames) return;
    g_fontNames = (wchar_t(*)[64])calloc(1500, sizeof(*g_fontNames));
    HDC dc = GetDC(nullptr);
    LOGFONTW lf = {};
    lf.lfCharSet = DEFAULT_CHARSET;
    EnumFontFamiliesExW(dc, &lf, (FONTENUMPROCW)fontEnumProc, 0, 0);
    ReleaseDC(nullptr, dc);
    qsort(g_fontNames, g_fontCount, sizeof(*g_fontNames), fontCmp);
    int o = 0;
    for (int i = 0; i < g_fontCount; ++i)
        if (!o || _wcsicmp(g_fontNames[o - 1], g_fontNames[i])) memmove(g_fontNames[o++], g_fontNames[i], sizeof(*g_fontNames));
    g_fontCount = o;
    // убираем шрифты-значки и "кракозябры": нужны обычные латинские буквы и цифры, а для русского интерфейса - и кириллица
    HDC mdc = CreateCompatibleDC(nullptr);
    const wchar_t* need = cfg.lang == 0 ? L"AaZz09АаЯяЖж" : L"AaZz09";
    int nn = (int)wcslen(need);
    o = 0;
    for (int i = 0; i < g_fontCount; ++i) {
        const wchar_t* n = g_fontNames[i];
        if (wcsstr(n, L"MDL2") || wcsstr(n, L"Icons") || wcsstr(n, L"Emoji") || wcsstr(n, L"Assets") || !_wcsicmp(n, L"Marlett") ||
            !_wcsnicmp(n, L"Wingdings", 9) || !_wcsnicmp(n, L"Webdings", 8) || !_wcsicmp(n, L"Symbol") || !_wcsicmp(n, L"MT Extra"))
            continue;
        HFONT f = CreateFontW(-20, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, 0, 0, n);
        bool ok = false;
        if (f) {
            HGDIOBJ old = SelectObject(mdc, f);
            WORD gi[16];
            ok = GetGlyphIndicesW(mdc, need, nn, gi, GGI_MARK_NONEXISTING_GLYPHS) == (DWORD)nn;
            for (int k = 0; ok && k < nn; ++k) if (gi[k] == 0xFFFF) ok = false;
            // буквы есть, но рисуются одинаковыми значками: у разных букв не может быть одного глифа
            if (ok && (gi[0] == gi[2] || gi[1] == gi[3] || gi[4] == gi[5])) ok = false;
            SelectObject(mdc, old);
            DeleteObject(f);
        }
        if (ok) memmove(g_fontNames[o++], g_fontNames[i], sizeof(*g_fontNames));
    }
    DeleteDC(mdc);
    g_fontCount = o;
}

static COLORREF cref(const Color& c) { return RGB(c.GetR(), c.GetG(), c.GetB()); }

static void applyCtlTheme() {
    const Pal& P = spal();
    if (g_ctlBrush) DeleteObject(g_ctlBrush);
    g_ctlBrush = CreateSolidBrush(cref(P.chip));
    if (g_edText) InvalidateRect(g_edText, nullptr, TRUE);
    if (g_edHex) InvalidateRect(g_edHex, nullptr, TRUE);
    if (g_cbFont) InvalidateRect(g_cbFont, nullptr, TRUE);
}

static void updateHexEdit() {
    if (!g_edHex) return;
    wchar_t h[16];
    formatHex(lookColor(g_selEl).GetValue(), h, 16);
    g_ctlLock = true;
    SetWindowTextW(g_edHex, h);
    g_ctlLock = false;
}

static void layoutControls() {
    if (!g_set) return;
    std::wstring gq2; if (g_edSearch) { wchar_t gb[64] = L""; GetWindowTextW(g_edSearch, gb, 64); gq2 = gb; }
    bool searching = !gq2.empty() && g_tut < 0;  // активен глобальный поиск - поля страницы прячем
    bool look = g_page == PG_LOOK && g_tut < 0 && !searching;  // в обучении нативные поля прячем под затемнение
    bool textEl = look && isTextEl(g_selEl);
    bool hasText = textEl && ELEM[g_selEl].defText && g_selEl != E_HINT;  // подсказку оверлея не редактируем
    RectF tb = rcTextBox(), fb = rcFontBox(), hb = rcHexBox();
    {   // вкладка листается: поля - вместе с содержимым; ушли за нижнюю панель или под заголовок - прячем
        REAL dy = lookDy() + SF(SRCH);
        tb.Y += dy; fb.Y += dy; hb.Y += dy;
        REAL top = SF(LOOK_TOP) + SF(SRCH), bot = SF(SET_H - 62);
        auto vis = [&](const RectF& r) { return r.Y >= top && r.GetBottom() <= bot; };
        if (!vis(tb)) hasText = false;
        if (!vis(fb)) textEl = false;
        if (!vis(hb)) look = false;
    }
    REAL eh = SF(20);
    SetWindowPos(g_edText, nullptr, (int)(tb.X + SF(9)), (int)(tb.Y + (tb.Height - eh) / 2), (int)(tb.Width - SF(18)), (int)eh,
                 SWP_NOZORDER | SWP_NOACTIVATE | (hasText ? SWP_SHOWWINDOW : SWP_HIDEWINDOW));
    SetWindowPos(g_edHex, nullptr, (int)(hb.X + SF(9)), (int)(hb.Y + (hb.Height - eh) / 2), (int)(hb.Width - SF(18)), (int)eh,
                 SWP_NOZORDER | SWP_NOACTIVATE | (look ? SWP_SHOWWINDOW : SWP_HIDEWINDOW));
    SetWindowPos(g_cbFont, nullptr, (int)fb.X, (int)fb.Y, (int)fb.Width, (int)fb.Height,
                 SWP_NOZORDER | SWP_NOACTIVATE | (textEl ? SWP_SHOWWINDOW : SWP_HIDEWINDOW));
    SetWindowPos(g_edKeys, nullptr, 0, 0, 10, 10, SWP_NOZORDER | SWP_NOACTIVATE | SWP_HIDEWINDOW);  // свой поиск «Управления» убран - поиск теперь глобальный
    SetWindowPos(g_edSearch, nullptr, (int)SF(CX + 40), (int)(SF(64) + (SF(38) - eh) / 2), (int)SF(CWID - 56), (int)eh,
                 SWP_NOZORDER | SWP_NOACTIVATE | (g_tut < 0 ? SWP_SHOWWINDOW : SWP_HIDEWINDOW));  // глобальный поиск - полоса на y=64 во всю ширину, на всех вкладках
}

static void refreshControls() {
    if (!g_set) return;
    g_ctlLock = true;
    int e = g_selEl;
    if (isTextEl(e) && ELEM[e].defText && e != E_HINT) SetWindowTextW(g_edText, lookText(e));
    int idx = 0;
    if (g_look[e].font[0])
        for (int i = 0; i < g_fontCount; ++i)
            if (!_wcsicmp(g_fontNames[i], g_look[e].font)) { idx = i + 1; break; }
    dropSetSel(&g_fontDrop, idx, false);
    g_ctlLock = false;
    updateHexEdit();
    layoutControls();
}

static void selectElement(int e) {
    g_selEl = e;
    syncHsvFrom(lookColor(e).GetValue());
    refreshControls();
    settingsTips(g_set);
    InvalidateRect(g_set, nullptr, FALSE);
}

static void frRepaint();
static void lookChanged(bool fonts) {
    InterlockedIncrement(&g_lookGen);
    frRepaint();
    if (fonts) makeOverlayFonts();
    g_dirty = true;
    renderOverlay();
    if (g_set) InvalidateRect(g_set, nullptr, FALSE);
}

static void setSelColor(ARGB c, bool updateHex) {
    g_look[g_selEl].hasColor = 1;
    g_look[g_selEl].color = c;
    if (updateHex) updateHexEdit();
    lookChanged(false);
}

static bool clipSet(const wchar_t* s) {
    if (!OpenClipboard(g_set)) return false;
    EmptyClipboard();
    size_t n = (wcslen(s) + 1) * sizeof(wchar_t);
    HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, n);
    if (h) {
        memcpy(GlobalLock(h), s, n);
        GlobalUnlock(h);
        SetClipboardData(CF_UNICODETEXT, h);
    }
    CloseClipboard();
    return h != nullptr;
}

static bool clipGet(wchar_t* out, size_t n) {
    out[0] = 0;
    if (!OpenClipboard(g_set)) return false;
    HANDLE h = GetClipboardData(CF_UNICODETEXT);
    if (h) {
        const wchar_t* p = (const wchar_t*)GlobalLock(h);
        if (p) {
            wcsncpy(out, p, n - 1);
            out[n - 1] = 0;
        }
        GlobalUnlock(h);
    }
    CloseClipboard();
    return out[0] != 0;
}

// готовые стили
struct PresetCol { int e; ARGB c; };

static void applyPreset(int i) {
    for (int e = 0; e < E_COUNT; ++e) lookReset(e);
    auto col = [](int e, ARGB c) {
        if (e == E_TITLE || e == E_BY) return;  // фирменные - не трогаем
        g_look[e].hasColor = 1;
        g_look[e].color = c;
    };
    switch (i) {
    case 1:  // Неон
        col(E_TITLE, 0xFF2DE2E6); col(E_BY, 0xFFFF4FD8); col(E_HINT, 0xFF9AA0FF); col(E_DIGITS, 0xFFEFFFFF);
        col(E_TENTHS, 0xFFFF4FD8); col(E_START, 0xFF9AA0FF); col(E_BG, 0xF00A0612); col(E_BORDER, 0x80FF4FD8);
        col(E_BAR, 0xFF2DE2E6); col(E_TRACK, 0xFF2A1E3A); col(E_WARN, 0xFFFFE14F); col(E_GO, 0xFF39FF88);
        col(E_ST1, 0xFF2DE2E6); col(E_ST2, 0xFFFF4FD8); col(E_ST3, 0xFF9B5CFF); col(E_ST4, 0xFFFFE14F);
        col(E_GEAR, 0xFF2DE2E6);
        col(E_FRBTN, 0xFF2DE2E6);
        break;
    case 2:  // Минимал
        col(E_TITLE, 0xFFB8C0CC); col(E_DIGITS, 0xFFFFFFFF); col(E_BG, 0xD8101318); col(E_BORDER, 0x00000000);
        col(E_BAR, 0xFFFFFFFF); col(E_TRACK, 0xFF2A2F3A); col(E_ST1, 0x00000000); col(E_ST2, 0x00000000);
        col(E_ST3, 0x00000000); col(E_ST4, 0x00000000);
        break;
    case 3:  // Ретро
        col(E_TITLE, 0xFFFFCF7A); col(E_BY, 0xFFB08A5A); col(E_HINT, 0xFFB08A5A); col(E_DIGITS, 0xFFFFE6B3);
        col(E_TENTHS, 0xFFFF8A3D); col(E_START, 0xFFB08A5A); col(E_BG, 0xF51B1410); col(E_BORDER, 0x60FFCF7A);
        col(E_BAR, 0xFFFF8A3D); col(E_TRACK, 0xFF3A2A1E); col(E_WARN, 0xFFFFCF7A); col(E_GO, 0xFF8FD16A);
        col(E_ST1, 0xFFFF8A3D); col(E_ST2, 0xFFFFCF7A); col(E_ST3, 0xFFE85D3A); col(E_ST4, 0xFF8FD16A);
        col(E_GEAR, 0xFFFFCF7A);
        col(E_FRBTN, 0xFFFFCF7A);
        wcscpy(g_look[E_DIGITS].font, L"Consolas");
        wcscpy(g_look[E_TENTHS].font, L"Consolas");
        break;
    case 4:  // Контраст
        col(E_TITLE, 0xFFFFFFFF); col(E_BY, 0xFFCCCCCC); col(E_HINT, 0xFFCCCCCC); col(E_DIGITS, 0xFFFFFFFF);
        col(E_TENTHS, 0xFFFFFFFF); col(E_START, 0xFFFFFFFF); col(E_BG, 0xFF000000); col(E_BORDER, 0xA0FFFFFF);
        col(E_BAR, 0xFFFFFFFF); col(E_TRACK, 0xFF333333); col(E_WARN, 0xFFFFD000); col(E_GO, 0xFF00FF6A);
        g_look[E_DIGITS].size = 112;
        break;
    }
}

static void pendFromCurrent(Pending& p) {
    for (int i = 0; i < A_COUNT; ++i) { p.mods[i] = g_act[i].mods; p.vk[i] = g_act[i].vk; }
    p.target = cfg.target;
    p.sound = cfg.sound;
    p.autostart = autostartEnabled();
    p.theme = cfg.theme;
    p.winter = cfg.winter;
    p.winterOv = cfg.winterOv;
    p.themeOv = cfg.themeOv;
    p.scale = cfg.scale;
    p.opacity = cfg.opacity;
    p.soundStyle = cfg.soundStyle;
    p.volume = cfg.volume;
    for (int k = 0; k < 5; ++k) p.nvol[k] = g_nvol[k];
    p.flashGo = cfg.flashGo;
    p.timerStart = cfg.timerStart;
    p.gameOnly = cfg.gameOnly;
    p.compact = cfg.compact;
    p.rsMoveShow = cfg.rsMoveShow;
    p.quickPos = cfg.quickPos;
    p.lang = cfg.lang;
    p.splash = cfg.splash;
}

static void startCapture(int i) {
    g_cap = i;
    g_capErr[0] = 0;
    unregisterHotkeys();  // иначе глобальные сочетания не дойдут до окна
    SetFocus(g_set);
    InvalidateRect(g_set, nullptr, FALSE);
}

static void endCapture() {
    if (g_cap < 0) return;
    g_cap = -1;
    wchar_t failed[256];
    registerHotkeys(failed, 256);  // вернуть действующие (примененные) сочетания
    if (g_set) InvalidateRect(g_set, nullptr, FALSE);
}

// Живой предпросмотр: тема, размер и прозрачность сразу видны на оверлее
static void previewVisual() {
    bool themeChanged = cfg.theme != g_pend.theme;
    cfg.theme = g_pend.theme;
    if (cfg.winter != g_pend.winter) { cfg.winter = g_pend.winter; frRepaint(); }  // окно друзей - сразу со снегом или без
    if (cfg.winterOv != g_pend.winterOv || cfg.themeOv != g_pend.themeOv) {  // оверлеи - сразу (таймер, отсчёт, друзья)
        cfg.winterOv = g_pend.winterOv; cfg.themeOv = g_pend.themeOv;
        g_dirty = true; panelRedraw();
    }
    cfg.opacity = g_pend.opacity;
    cfg.rsMoveShow = g_pend.rsMoveShow;
    if (cfg.compact != g_pend.compact) {
        int cx = cfg.x + W / 2;
        cfg.compact = g_pend.compact;
        makeOverlayFonts();
        cfg.x = cx - px(baseW()) / 2;
        layout();
    }
    if (cfg.scale != g_pend.scale) setScaleCenteredRaw(g_pend.scale);
    else renderOverlay();
    (void)themeChanged;  // подсказки оверлея всегда темные, как сам оверлей
    if (themeChanged && g_set) {
        tipTheme(g_setTip, spal().dark);
        setWindowFrameTheme(g_set, spal());
        applyCtlTheme();
        InvalidateRect(g_set, nullptr, FALSE);
    }
}

static void revertVisual() {
    g_pend.theme = g_snap.theme;
    g_pend.winter = g_snap.winter;
    g_pend.winterOv = g_snap.winterOv;
    g_pend.themeOv = g_snap.themeOv;
    g_pend.opacity = g_snap.opacity;
    g_pend.scale = g_snap.scale;
    g_pend.compact = g_snap.compact;
    g_pend.rsMoveShow = g_snap.rsMoveShow;
    if (g_lang != cfg.lang) {
        g_pend.lang = g_snap.lang;
        g_lang = cfg.lang;
        langChanged();
    }
    buildSounds(cfg.soundStyle, cfg.volume);
    memcpy(g_look, g_snapLook, sizeof(g_look));
    makeOverlayFonts();
    previewVisual();
}

static void commitSettings() {
    // ничего не меняли (например, «Применить» нажали много раз подряд) - не пересобирать звуки, не писать файл,
    // не перерегистрировать бинды: это заметные десятки миллисекунд, из-за них подтормаживал снег в окне
    if (!memcmp(&g_pend, &g_snap, sizeof(Pending)) && !memcmp(g_snapLook, g_look, sizeof(g_look))) return;
    bool sndChanged = cfg.soundStyle != g_pend.soundStyle || cfg.volume != g_pend.volume;
    bool keysChanged = memcmp(g_pend.mods, g_snap.mods, sizeof(g_pend.mods)) || memcmp(g_pend.vk, g_snap.vk, sizeof(g_pend.vk));
    for (int i = 0; i < A_COUNT; ++i) {
        g_act[i].mods = g_pend.mods[i];
        g_act[i].vk = g_pend.vk[i];
    }
    cfg.target = g_pend.target;
    cfg.sound = g_pend.sound;
    cfg.soundStyle = g_pend.soundStyle;
    cfg.volume = g_pend.volume;
    for (int k = 0; k < 5; ++k) g_nvol[k] = g_pend.nvol[k];
    nvolSave();
    cfg.flashGo = g_pend.flashGo;
    cfg.timerStart = g_pend.timerStart;
    cfg.gameOnly = g_pend.gameOnly;
    cfg.quickPos = g_pend.quickPos;
    cfg.lang = g_pend.lang;
    g_lang = cfg.lang;
    cfg.splash = g_pend.splash;
    if (sndChanged) buildSounds(cfg.soundStyle, cfg.volume);
    previewVisual();
    if ((bool)g_pend.autostart != autostartEnabled()) setAutostart(g_pend.autostart != 0);
    cfgSave();
    lookSave();
    if (keysChanged) {
        wchar_t failed[256];
        registerHotkeys(failed, 256);
        if (failed[0]) swprintf(g_capErr, 200, T(L"Заняты другой программой: %ls - назначьте другие"), failed);
        else g_capErr[0] = 0;
    }
    g_snap = g_pend;
    memcpy(g_snapLook, g_look, sizeof(g_look));
    g_dirty = true;
    renderOverlay();
    logLine(L"настройки применены");
}

// ---- своё число у ползунка: нажатие на «70%» - поле ввода, Enter - принять, Esc - отмена
static void numRange(int slot, int* lo, int* hi, int** val) {
    static int dummy = 0;
    *val = &dummy; *lo = 0; *hi = 100;
    switch (slot) {
    case 0: *val = &g_pend.volume; *lo = 0; *hi = 100; break;
    case 1: *val = &g_pend.scale; *lo = 60; *hi = 400; break;
    case 2: *val = &g_pend.opacity; *lo = 30; *hi = 100; break;
    case 3: *val = &g_look[g_selEl].size; *lo = 40; *hi = 250; break;
    case 9: *val = &cfg.ovlMax; *lo = 1; *hi = 30; break;    // число друзей в оверлее
    case 10: *val = &cfg.cdSec; *lo = 1; *hi = 600; break;   // секунды обратного отсчёта
    default: if (slot >= 4 && slot < 9) { *val = &g_pend.nvol[slot - 4]; *lo = 0; *hi = 200; } break;
    }
}
static void numEnd(bool apply) {
    if (g_numSlot < 0 || !g_edNum) return;
    int slot = g_numSlot;
    g_numSlot = -1;
    if (apply) {
        wchar_t b[16] = L""; GetWindowTextW(g_edNum, b, 16);
        int lo, hi, *val; numRange(slot, &lo, &hi, &val);
        if (b[0]) {
            int v = _wtoi(b); v = v < lo ? lo : v > hi ? hi : v;
            *val = v;
            if (slot == 1 || slot == 2) previewVisual();
            else if (slot == 3) lookChanged(true);
            else if (slot == 9) { writeInt(L"ovlmax", cfg.ovlMax); ovlFilterChanged(); }
            else if (slot == 10) { writeInt(L"cd", cfg.cdSec); cdApplySec(); }
            else if (slot >= 4) snPreviewVol(slot - 4, v);
        }
    }
    ShowWindow(g_edNum, SW_HIDE);
    if (g_set) { SetFocus(g_set); InvalidateRect(g_set, nullptr, FALSE); }
}
static LRESULT CALLBACK numEditProc(HWND e, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR) {
    if (msg == WM_KEYDOWN && (wp == VK_RETURN || wp == VK_ESCAPE)) { numEnd(wp == VK_RETURN); return 0; }
    if (msg == WM_CHAR && (wp == VK_RETURN || wp == VK_ESCAPE)) return 0;  // без звука Windows
    if (msg == WM_KILLFOCUS) { LRESULT r = DefSubclassProc(e, msg, wp, lp); numEnd(true); return r; }
    return DefSubclassProc(e, msg, wp, lp);
}
// ---- ползунки стрелками и колесиком (14.12): ползунок под курсором (или последний тронутый) - стрелки ←/→ по 1%,
// удержание стрелки - быстрее (как размер оверлея), колесико - 1 щелчок = 1% без ускорения
static int g_slKey = -1;          // последний тронутый ползунок (id W_...)
static ULONGLONG g_slHoldAt = 0;  // когда начали держать стрелку
static int sliderSlot(int id) {
    if (id == W_VOLUME) return 0;
    if (id == W_SCALE) return 1;
    if (id == W_OPAC) return 2;
    if (id == W_ELSIZE) return 3;
    if (id >= W_NVOL0 && id < W_NVOL0 + 5) return 4 + (id - W_NVOL0);
    if (id >= W_NUM0 && id < W_NUM0 + 11) return id - W_NUM0;  // число у ползунка - тот же ползунок
    return -1;
}
static bool sliderNudge(int slot, int delta) {
    if (slot < 0 || slot > 8 || !delta) return false;
    if (slot == 3 && g_selEl < 0) return false;
    int lo, hi, *val; numRange(slot, &lo, &hi, &val);
    int v = *val + delta; v = v < lo ? lo : v > hi ? hi : v;
    if (v == *val) return true;
    *val = v;
    if (slot == 1 || slot == 2) previewVisual();
    else if (slot == 3) lookChanged(true);
    else if (slot >= 4) snPreviewVol(slot - 4, v);
    if (g_set) InvalidateRect(g_set, nullptr, FALSE);
    return true;
}
static int sliderUnderMouse(HWND w) {
    POINT pt; GetCursorPos(&pt); ScreenToClient(w, &pt);
    RECT rc; GetClientRect(w, &rc);
    if (!PtInRect(&rc, pt)) return -1;
    return sliderSlot(settingsHit(w, pt));
}
static void numStart(int slot) {
    if (!g_edNum || slot < 0 || slot >= 11) return;
    if (g_numSlot >= 0) numEnd(true);
    int lo, hi, *val; numRange(slot, &lo, &hi, &val);
    g_numSlot = slot;
    RectF r = g_numRect[slot];
    REAL eh = SF(22), ew = max(r.Width, SF(56));
    SetWindowPos(g_edNum, HWND_TOP, (int)(r.GetRight() - ew), (int)(r.Y + (r.Height - eh) / 2), (int)ew, (int)eh, SWP_SHOWWINDOW);
    wchar_t b[16]; swprintf(b, 16, L"%d", *val);
    SetWindowTextW(g_edNum, b);
    SetFocus(g_edNum);
    SendMessageW(g_edNum, EM_SETSEL, 0, -1);
    InvalidateRect(g_set, nullptr, FALSE);
}

static void setPage(int p) {
    numEnd(false);
    endCapture();
    if (p != g_page) g_pageT = GetTickCount64();
    g_page = p;
    g_lookScroll = 0; g_lookSS.sync(0);
    g_timerScroll = 0; g_timerSS.sync(0);
    animKick();
    layoutControls();
    settingsTips(g_set);
    InvalidateRect(g_set, nullptr, FALSE);
}

static void dragUpdate(POINT pt) {
    if (g_drag == W_SCALE) {
        g_pend.scale = sliderValue(g_rcScale, pt.x, 60, 400);
        previewVisual();
    } else if (g_drag == W_OPAC) {
        g_pend.opacity = sliderValue(g_rcOpac, pt.x, 30, 100);
        previewVisual();
    } else if (g_drag >= W_NVOL0 && g_drag < W_NVOL0 + 5) {
        g_pend.nvol[g_drag - W_NVOL0] = sliderValue(g_rcNvol[g_drag - W_NVOL0], pt.x, 0, 200);
        snPreviewVol(g_drag - W_NVOL0, g_pend.nvol[g_drag - W_NVOL0]);  // если этот звук сейчас звучит - громкость меняется сразу
        InvalidateRect(g_set, nullptr, FALSE);
    } else if (g_drag == W_VOLUME) {
        g_pend.volume = sliderValue(g_rcVolume, pt.x, 0, 100);
        InvalidateRect(g_set, nullptr, FALSE);
    } else if (g_drag == W_ELSIZE) {
        g_look[g_selEl].size = sliderValue(g_rcElSize, pt.x, 40, 250);
        lookChanged(true);
    } else if (g_drag == W_WHEEL) {
        REAL R = g_rcWheel.Width / 2;
        double dx = pt.x - (g_rcWheel.X + R), dy = pt.y - (g_rcWheel.Y + R);
        double d = sqrt(dx * dx + dy * dy);
        g_ss = min(1.0, d / R);
        if (d > 0.5) {
            g_hh = atan2(dy, dx) * 180.0 / 3.14159265358979;
            if (g_hh < 0) g_hh += 360;
        }
        if (g_vv < 0.05) g_vv = 1;  // из черного сразу в цвет
        setSelColor(hsvArgb(), true);
    } else if (g_drag == W_VAL) {
        double t = (pt.y - g_rcVal.Y) / g_rcVal.Height;
        g_vv = 1 - max(0.0, min(1.0, t));
        setSelColor(hsvArgb(), true);
    } else if (g_drag == W_ALPHA) {
        double t = (pt.y - g_rcAlpha.Y) / g_rcAlpha.Height;
        g_aa = (int)lround(255 * (1 - max(0.0, min(1.0, t))));
        setSelColor(hsvArgb(), true);
    } else if (g_drag == W_EYE) {
        POINT sp;
        GetCursorPos(&sp);
        HDC sdc = GetDC(nullptr);
        COLORREF c = GetPixel(sdc, sp.x, sp.y);
        ReleaseDC(nullptr, sdc);
        if (c != CLR_INVALID) {
            ARGB a = Color::MakeARGB(255, GetRValue(c), GetGValue(c), GetBValue(c));
            syncHsvFrom(a);
            setSelColor(a, true);
        }
    }
}

// Язык сменился: обновить все, что нарисовано не нами (заголовок окна, подсказки, списки, трей, оверлей)
static void langChanged() {
    if (g_set) {
        SetWindowTextW(g_set, T(L"Lockstep - настройки"));
        g_ctlLock = true;
        if (g_cbFont) InvalidateRect(g_cbFont, nullptr, FALSE);
        g_ctlLock = false;
        refreshControls();
        settingsTips(g_set);
        InvalidateRect(g_set, nullptr, FALSE);
    }
    trayTip();
    makeOverlayFonts();
    g_dirty = true;
    renderOverlay();
}

static void settingsClick(HWND w, int id, POINT pt) {
    if (g_cap >= 0 && id != W_CHIP0 + g_cap) endCapture();
    if (id >= W_TAB0 && id < W_TAB0 + PG_COUNT) { setPage(id - W_TAB0); return; }
    if (id >= W_NUM0 && id < W_NUM0 + 11) { numStart(id - W_NUM0); return; }  // своё число у ползунка или степпера
    if (g_numSlot >= 0) numEnd(true);
    if (id >= W_KGRP0 && id < W_KGRP0 + 5) { kToggle(id - W_KGRP0); InvalidateRect(w, nullptr, FALSE); return; }  // группа «Управления»
    if (id >= W_TBLK0 && id < W_TBLK0 + 4) { tToggle(id - W_TBLK0); InvalidateRect(w, nullptr, FALSE); return; }  // раскрытие блока вкладки «Оверлей»
    if (id >= W_SRES0 && id < W_SRES0 + 40) {  // клик по строке результата глобального поиска: перейти на вкладку и раскрыть блок
        int n = id - W_SRES0;
        if (n < (int)g_srHits.size()) {
            const GSearch& e = GSEARCH[g_srHits[n]];
            if (g_edSearch) SetWindowTextW(g_edSearch, L"");  // поиск закрывается
            setPage(e.pg);
            if (e.pg == PG_TIMER && e.blk >= 0 && e.blk < 4 && !g_tOpen[e.blk]) tToggle(e.blk);
            if (e.pg == PG_KEYS && e.blk >= 0 && e.blk < 5 && !g_kOpenB[e.blk]) kToggle(e.blk);
            g_srchFlashAt = GetTickCount64(); g_srchFlashPg = e.pg; g_srchFlashBlk = e.blk; g_srchFlashId = e.rid;  // временно подсветить, куда перешли (точно по контролу, иначе область)
            g_srchScrollWant = (e.rid != 0);  // прокрутить к найденной настройке (к центру, или край списка)
            animKick();  // таймер кадров держит подсветку живой
            InvalidateRect(w, nullptr, FALSE);
        }
        return;
    }
    if (id >= W_MERGEON0 && id < W_MERGEON0 + 3) {  // галочка «какой оверлей входит в совмещённую панель»
        int* f[3] = {&cfg.mergeTimer, &cfg.mergeFriends, &cfg.mergeRaid}; int ov = id - W_MERGEON0;
        *f[ov] = !*f[ov]; writeInt(ov == 0 ? L"mergetimer" : ov == 1 ? L"mergefriends" : L"mergeraid", *f[ov]);
        if (cfg.mergeDock) applyMergeDock();  // при выключенном мастере прикрепление не трогаем (иначе оверлеи отцепятся)
        InvalidateRect(w, nullptr, FALSE); return;
    }
    if (id >= W_MERGEON0 + 100 && id < W_MERGEON0 + 103) return;  // строка-ручка: захват в WM_LBUTTONDOWN, клик сам по себе ничего не делает
    if (sliderSlot(id) >= 0) g_slKey = sliderSlot(id);  // стрелки дальше двигают этот ползунок
    if (id >= W_NVOL0 && id < W_NVOL0 + 5) { g_drag = id; SetCapture(w); dragUpdate(pt); return; }  // ползунок громкости уведомления
    if (id >= W_NPLAY0 && id < W_NPLAY0 + 5) { snPreview(id - W_NPLAY0, g_pend.nvol[id - W_NPLAY0]); return; }  // «Послушать»: один звук за раз, с начала (и в «Не беспокоить»)
    if (id >= W_ACC0 && id < W_ACC0 + 60) { accountClick(id - W_ACC0); return; }
    if (id >= W_CHIP0 && id < W_CHIP0 + A_COUNT) {
        int i = id - W_CHIP0;
        if (g_cap == i) endCapture();
        else startCapture(i);
        return;
    }
    if (id >= W_EL0 && id < W_EL0 + E_COUNT) { selectElement(id - W_EL0); return; }
    if (id >= W_SW0 && id < W_SW0 + 16) {
        int k = id - W_SW0;
        ARGB c = k >= 8 ? PALETTE[k - 8] : g_recent[k];
        if (c) {
            syncHsvFrom(c);
            setSelColor(c, true);
        }
        return;
    }
    if (id >= W_PRE0 && id < W_PRE0 + 5) {
        applyPreset(id - W_PRE0);
        syncHsvFrom(lookColor(g_selEl).GetValue());
        refreshControls();
        lookChanged(true);
        setMsg(L"Стиль применен для предпросмотра - нажмите \"Применить\"");
        return;
    }
    switch (id) {
    case W_SEG0: case W_SEG0 + 1: case W_SEG0 + 2: case W_SEG0 + 3: g_pend.target = (id - W_SEG0) * 15; break;
    case W_STEPM: g_pend.target = (g_pend.target + 59) % 60; break;
    case W_STEPP: g_pend.target = (g_pend.target + 1) % 60; break;
    case W_SOUND: g_pend.sound = !g_pend.sound; break;
    case W_FLASH: g_pend.flashGo = !g_pend.flashGo; break;
    case W_TIMERSTART: g_pend.timerStart = !g_pend.timerStart; break;
    case W_GAMEONLY: g_pend.gameOnly = !g_pend.gameOnly; break;
    case W_QUICKPOS: g_pend.quickPos = !g_pend.quickPos; break;
    case W_RSMOVE: g_pend.rsMoveShow = !g_pend.rsMoveShow; break;
    case W_FROVL: friendsOverlaySet(!friendsOverlayOn()); break;  // живой тумблер: оверлей списка друзей
    case W_RSRESET: resetOverlaysLayout(); break;                 // по центру экрана столбиком
    case W_OVLPICK: ovlPickerShow(); break;                       // окно «Настроить список» оверлея друзей
    case W_OVLMAX_UP: cfg.ovlMax = min(30, cfg.ovlMax + 1); writeInt(L"ovlmax", cfg.ovlMax); ovlFilterChanged(); break;  // число друзей в списке
    case W_OVLMAX_DN: cfg.ovlMax = max(1, cfg.ovlMax - 1); writeInt(L"ovlmax", cfg.ovlMax); ovlFilterChanged(); break;
    case W_OVLONLINE: cfg.ovlOnline = !cfg.ovlOnline; writeInt(L"ovlonline", cfg.ovlOnline); ovlFilterChanged(); break;  // только онлайн
    case W_OVLAWAY: cfg.ovlAway = !cfg.ovlAway; writeInt(L"ovlaway", cfg.ovlAway); ovlFilterChanged(); break;           // показывать «нет на месте»
    case W_CDSEC_UP: cfg.cdSec = min(600, cfg.cdSec + 1); writeInt(L"cd", cfg.cdSec); cdApplySec(); if (g_set) InvalidateRect(g_set, nullptr, FALSE); break;  // секунды отсчёта
    case W_CDSEC_DN: cfg.cdSec = max(1, cfg.cdSec - 1); writeInt(L"cd", cfg.cdSec); cdApplySec(); if (g_set) InvalidateRect(g_set, nullptr, FALSE); break;
    case W_OVBTNS: cfg.ovBtns = !cfg.ovBtns; writeInt(L"ovbtns", cfg.ovBtns); renderOverlay(); if (g_set) InvalidateRect(g_set, nullptr, FALSE); break;  // значки на оверлее
    case W_MERGE: cfg.mergeDock = !cfg.mergeDock; writeInt(L"mergedock", cfg.mergeDock); g_mergeKick = true; g_mergeToggleT0 = GetTickCount64(); applyMergeDock(); if (g_set) InvalidateRect(g_set, nullptr, FALSE); break;  // совмещённое прикрепление: мастер + раскладка стопкой (с анимацией)
    case W_GOCOLOR_RST:  // сброс цвета анимации GO на дефолт
        if ((cfg.goColor & 0xFFFFFF) != 0x3a9dcf) { cfg.goColor = 0x3a9dcf; writeInt(L"gocolor", cfg.goColor); renderOverlay(); if (g_set) InvalidateRect(g_set, nullptr, FALSE); }
        break;
    case W_GOCOLOR: {  // цвет анимации GO - палитра Windows
        static COLORREF custGo[16] = {};
        CHOOSECOLORW cc = {sizeof(cc)};
        cc.hwndOwner = g_set;
        cc.lpCustColors = custGo;
        cc.rgbResult = RGB((cfg.goColor >> 16) & 255, (cfg.goColor >> 8) & 255, cfg.goColor & 255);
        cc.Flags = CC_FULLOPEN | CC_RGBINIT;
        if (ChooseColorW(&cc)) {
            cfg.goColor = (GetRValue(cc.rgbResult) << 16) | (GetGValue(cc.rgbResult) << 8) | GetBValue(cc.rgbResult);
            writeInt(L"gocolor", cfg.goColor);
            renderOverlay();
            if (g_set) InvalidateRect(g_set, nullptr, FALSE);
        }
        break;
    }
    case W_COMPACT:
        g_pend.compact = !g_pend.compact;
        previewVisual();
        break;
    case W_THEME1:  // новогоднее оформление окон
        g_pend.winter = !g_pend.winter;
        previewVisual();
        InvalidateRect(w, nullptr, FALSE);
        break;
    case W_THEME2:  // новогоднее оформление оверлеев
        g_pend.winterOv = !g_pend.winterOv;
        previewVisual();
        InvalidateRect(w, nullptr, FALSE);
        break;
    case W_THEME3:  // тема и на оверлеях
        g_pend.themeOv = !g_pend.themeOv;
        previewVisual();
        InvalidateRect(w, nullptr, FALSE);
        break;
    case W_SNDSTYLE0: case W_SNDSTYLE0 + 1: case W_SNDSTYLE0 + 2: case W_SNDSTYLE0 + 3: case W_SNDSTYLE0 + 4:
    case W_SNDSTYLE0 + 5: case W_SNDSTYLE0 + 6: case W_SNDSTYLE0 + 7: case W_SNDSTYLE0 + 8:
        g_pend.soundStyle = id - W_SNDSTYLE0;
        buildSounds(g_pend.soundStyle, g_pend.volume);
        playTick(true);
        break;
    case W_TESTSND:
        // демо: 3 коротких и длинный, как перед стартом
        buildSounds(g_pend.soundStyle, g_pend.volume);
        g_demoStep = 0;
        playTick(false);
        SetTimer(w, 2, 450, nullptr);
        break;
    case W_AUTO: g_pend.autostart = !g_pend.autostart; break;
    case W_LOOKSEC0:
    case W_LOOKSEC1:
    case W_LOOKSEC2:
    case W_LOOKSEC3: {
        int sec = id - W_LOOKSEC0;
        g_lookSec = g_lookSec == sec ? -1 : sec;  // повторное нажатие - свернуть
        if (g_lookSec >= 0 && elSec(g_selEl) != g_lookSec) selectElement(g_lookSec == 3 ? E_CD_DIGITS : g_lookSec == 2 ? E_FL_NICK : g_lookSec == 1 ? E_FR_NICK : E_HINT);
        if (g_lookSec == 1 && !friendsPanelWnd()) setMsg(L"Оверлей друзей сейчас скрыт - покажите его, чтобы видеть изменения");
        if (g_lookSec == 2) setMsg(L"Изменения видны в окне \"Друзья\"");
        if (g_lookSec == 3 && !g_cdShow) setMsg(L"Изменения видны на экране обратного отсчёта - переключите оверлей на отсчёт");
        InvalidateRect(w, nullptr, FALSE);
        break;
    }
    case W_MYSTYLES:
        showMyStyles(w);
        break;
    case W_THEME0: {
        int r = themeMenu(w, g_pend.theme);
        if (r < 0) break;
        g_pend.theme = r;
        previewVisual();
        InvalidateRect(w, nullptr, FALSE);
        syncHsvFrom(lookColor(g_selEl).GetValue());
        updateHexEdit();
        break;
    }
    case W_SCALE: case W_OPAC: case W_ELSIZE: case W_WHEEL: case W_VAL: case W_ALPHA: case W_EYE: case W_VOLUME:
        g_drag = id;
        SetCapture(w);
        if (id == W_EYE) SetCursor(LoadCursorW(nullptr, IDC_CROSS));
        else dragUpdate(pt);
        break;
    case W_BOLD:
        g_look[g_selEl].bold = !g_look[g_selEl].bold;
        lookChanged(true);
        break;
    case W_ITALIC:
        g_look[g_selEl].italic = !g_look[g_selEl].italic;
        lookChanged(true);
        break;
    case W_ELRESET: {
        wchar_t t[300];
        swprintf(t, 300, T(L"Цвет, шрифт, размер и надпись элемента «%ls» вернутся к стандартным."), T(ELEM[g_selEl].name));
        if (!appConfirm(w, T(L"Сбросить элемент?"), t, T(L"Да, сбросить"), true, T(L"Отмена"), 0)) break;
    }
        lookReset(g_selEl);
        syncHsvFrom(lookColor(g_selEl).GetValue());
        refreshControls();
        lookChanged(true);
        break;
    case W_CCOPY: {
        wchar_t h[16];
        formatHex(lookColor(g_selEl).GetValue(), h, 16);
        clipSet(h);
        setMsg(L"Код цвета скопирован");
        break;
    }
    case W_CPASTE: {
        wchar_t buf[64];
        ARGB c;
        if (clipGet(buf, 64) && parseHex(buf, c)) {
            syncHsvFrom(c);
            setSelColor(c, true);
            pushRecent(c);
        } else {
            setMsg(L"В буфере нет кода цвета вида #ff0000", true);
        }
        break;
    }
    case W_ALLFONT:
    case W_ALLSTYLE:
        if (!isTextEl(g_selEl)) { setMsg(L"Выберите текстовый элемент слева", true); break; }
        for (int e = 0; e < E_TEXT_COUNT; ++e) {
            if (isLockedEl(e) || elSec(e) != elSec(g_selEl)) continue;
            if (id == W_ALLFONT) wcscpy(g_look[e].font, g_look[g_selEl].font);
            else {
                g_look[e].size = g_look[g_selEl].size;
                g_look[e].bold = g_look[g_selEl].bold;
                g_look[e].italic = g_look[g_selEl].italic;
            }
        }
        lookChanged(true);
        setMsg(id == W_ALLFONT ? L"Шрифт применен ко всему тексту" : L"Размер и стиль применены ко всему тексту");
        break;
    case W_ALLCOLOR: {
        ARGB c = lookColor(g_selEl).GetValue();
        for (int e = 0; e < E_TEXT_COUNT; ++e) {
            if (isLockedEl(e) || elSec(e) != elSec(g_selEl)) continue;
            g_look[e].hasColor = 1;
            g_look[e].color = c;
        }
        lookChanged(false);
        setMsg(L"Цвет применен ко всему тексту");
        break;
    }
    case W_COPYSTYLE: {
        static wchar_t code[12000];
        styleToCode(code, 12000, g_lookSec >= 0 ? g_lookSec : elSec(g_selEl));  // помечаем раздел - для переноса в другой
        clipSet(code);
        setMsg(L"Код стиля скопирован - отправьте его друзьям");
        break;
    }
    case W_PASTESTYLE:
        showPasteStyle(w);
        break;
    case W_WMIN:
        waMin(w);
        break;
    case W_TUTNEXT:
        if (g_tut + 1 >= TUT_N) tutEnd();
        else tutGo(g_tut + 1);
        break;
    case W_TUTBACK: tutGo(g_tut - 1); break;
    case W_TUTSKIP: tutEnd(); break;
    case W_TUTBLOCK: break;
    case W_LANG0: {
        int r = langMenu(w, g_pend.lang);
        if (r < 0 || r == g_pend.lang) break;
        g_pend.lang = r;
        g_lang = r;  // предпросмотр; "Отмена" вернёт прежний
        langChanged();
        break;
    }
    case W_SPLASH: g_pend.splash = !g_pend.splash; break;
    case W_RESYNCBTN:
        InterlockedExchange(&g_synced, 0);
        InterlockedExchange(&g_syncing, 1);
        SetEvent(g_wake);
        break;
    case W_TUTSTART:
        tutStart();
        break;
    case W_FEEDBACK:
        showFeedbackDialog(w);
        break;
    case W_TGLINK:
        ShellExecuteW(nullptr, L"open", L"https://t.me/lockstep_app", nullptr, nullptr, SW_SHOWNORMAL);
        break;
    case W_FRIENDS:
        showFriends();
        break;
    case W_PROFILE:
        showProfileDialog(w);
        InvalidateRect(w, nullptr, FALSE);
        break;
    case W_UPDBTN:
#ifndef TEST_BUILD
        if (g_updState == UPD_AVAILABLE || g_updState == UPD_FAILED) updDownload();
        else updCheck(true);
#endif
        break;
    case W_OPENDIR: {
        wchar_t args[MAX_PATH + 16];
        swprintf(args, MAX_PATH + 16, L"/select,\"%ls\"", g_cfgPath);
        ShellExecuteW(nullptr, L"open", L"explorer.exe", args, nullptr, SW_SHOWNORMAL);
        break;
    }
    case W_DEF:
        if (g_page == PG_KEYS) {
            for (int i = 0; i < A_COUNT; ++i) { g_pend.mods[i] = g_act[i].defMods; g_pend.vk[i] = g_act[i].defVk; }
        } else if (g_page == PG_TIMER) {
            g_pend.target = 0;
            g_pend.sound = 0;
            g_pend.scale = 170;      // стандартный размер оверлея (раньше «По умолчанию» размер не сбрасывал)
            g_pend.opacity = 92;
            g_pend.soundStyle = 0;
            g_pend.volume = 70;
            g_pend.compact = 0;
            g_pend.rsMoveShow = 1;
            cfg.goColor = 0x3a9dcf; writeInt(L"gocolor", cfg.goColor);   // цвет анимации GO - к дефолту (применяется сразу)
            previewVisual();
        } else if (g_page == PG_SOUND) {
            for (int k = 0; k < 5; ++k) g_pend.nvol[k] = 40;  // по умолчанию 40% (2.9.1)
            previewVisual();
        } else if (g_page == PG_LOOK) {
            if (!appConfirm(w, T(L"Сбросить внешний вид?"), T(L"Все цвета, шрифты и надписи оверлеев и списка друзей вернутся к стандартным, тема станет «Основная», новогоднее оформление включится. Изменения вступят в силу после «Применить»."),
                            T(L"Да, сбросить"), true, T(L"Отмена"), 40)) break;
            for (int e = 0; e < E_COUNT; ++e) lookReset(e);
            g_pend.theme = 0;
            g_pend.winter = 1;
            g_pend.winterOv = 1;
            g_pend.themeOv = 0;
            previewVisual();
            syncHsvFrom(lookColor(g_selEl).GetValue());
            refreshControls();
            lookChanged(true);
        } else {
            g_pend.autostart = 0;
            g_pend.flashGo = 1;
            g_pend.timerStart = 1;
            g_pend.gameOnly = 0;
            g_pend.quickPos = 0;
        }
        setMsg(L"Сброшено на этой вкладке - нажмите \"Применить\"");
        break;
    case W_CANCEL:
        SendMessageW(w, WM_CLOSE, 0, 0);
        return;
    case W_APPLY:
        commitSettings();
        setMsg(L"Применено");
        break;
    case W_SAVE:
        commitSettings();
        waClose(w);
        return;
    }
    InvalidateRect(w, nullptr, FALSE);
}

static bool isModifierVk(UINT vk) {
    switch (vk) {
    case VK_SHIFT: case VK_CONTROL: case VK_MENU: case VK_LSHIFT: case VK_RSHIFT:
    case VK_LCONTROL: case VK_RCONTROL: case VK_LMENU: case VK_RMENU: case VK_LWIN: case VK_RWIN:
        return true;
    }
    return false;
}

static void captureKey(UINT vk) {
    int i = g_cap;
    UINT mods = (GetKeyState(VK_CONTROL) < 0 ? MOD_CONTROL : 0) | (GetKeyState(VK_MENU) < 0 ? MOD_ALT : 0) |
                (GetKeyState(VK_SHIFT) < 0 ? MOD_SHIFT : 0);
    if (!mods && vk == VK_ESCAPE) { endCapture(); return; }
    if (!mods && (vk == VK_BACK || vk == VK_DELETE)) {
        g_pend.vk[i] = 0;
        g_pend.mods[i] = 0;
        endCapture();
        return;
    }
    if (!mods && !(vk >= VK_F1 && vk <= VK_F24)) {
        wcscpy(g_capErr, L"Нужен Ctrl, Alt или Shift - без них можно только F1-F24");
        InvalidateRect(g_set, nullptr, FALSE);
        return;
    }
    for (int j = 0; j < A_COUNT; ++j)
        if (j != i && g_pend.vk[j] == vk && g_pend.mods[j] == mods) {
            swprintf(g_capErr, 200, T(L"Это сочетание уже у действия \"%ls\""), T(g_act[j].label));
            InvalidateRect(g_set, nullptr, FALSE);
            return;
        }
    g_pend.vk[i] = vk;
    g_pend.mods[i] = mods;
    g_capErr[0] = 0;
    endCapture();
}

// Ctrl+F - встать в поле глобального поиска по настройкам (откуда бы ни был фокус в окне)
static void searchFocus() {
    if (!g_set || g_tut >= 0 || !g_edSearch) return;
    if (g_cap >= 0) endCapture();
    SetFocus(g_edSearch);
    SendMessageW(g_edSearch, EM_SETSEL, 0, -1);  // всё выделено - можно сразу печатать поверх
}

static LRESULT CALLBACK setProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_MOUSEWHEEL) {  // колесико, пока открыт список шрифтов/категорий - листаем его, где бы ни был фокус
        if (g_fontDrop.list) return SendMessageW(g_fontDrop.list, msg, wp, lp);
        if (g_fbDrop.list) return SendMessageW(g_fbDrop.list, msg, wp, lp);
        if (g_page == PG_LOOK && g_tut < 0 && lookMaxScroll() > 0) {  // «Внешний вид» листается (плавно)
            int sl = g_tut < 0 && g_numSlot < 0 ? sliderUnderMouse(w) : -1;  // над ползунком - двигаем его, а не листаем
            if (sl >= 0) { g_slKey = sl; sliderNudge(sl, GET_WHEEL_DELTA_WPARAM(wp) > 0 ? 1 : -1); return 0; }
            if (g_lookSS.cur != g_lookScroll) g_lookSS.sync(g_lookScroll);  // подхватить, если скролл меняли мимо (полоса/обучение)
            ssKick(w, g_lookSS, 9, 0.0f, lookMaxScroll(), -(REAL)GET_WHEEL_DELTA_WPARAM(wp) / WHEEL_DELTA * SF(64));
            return 0;
        }
        if (g_page == PG_TIMER && g_tut < 0 && timerMaxScroll() > 0) {  // «Таймер и оверлей» листается (плавно)
            int sl = g_numSlot < 0 ? sliderUnderMouse(w) : -1;  // над ползунком - двигаем его, а не листаем
            if (sl >= 0) { g_slKey = sl; sliderNudge(sl, GET_WHEEL_DELTA_WPARAM(wp) > 0 ? 1 : -1); return 0; }
            if (g_timerSS.cur != g_timerScroll) g_timerSS.sync(g_timerScroll);
            ssKick(w, g_timerSS, 9, 0.0f, timerMaxScroll(), -(REAL)GET_WHEEL_DELTA_WPARAM(wp) / WHEEL_DELTA * SF(64));
            return 0;
        }
        if (g_tut < 0 && g_numSlot < 0) {
            int sl = sliderUnderMouse(w);
            if (sl >= 0) { g_slKey = sl; sliderNudge(sl, GET_WHEEL_DELTA_WPARAM(wp) > 0 ? 1 : -1); return 0; }
        }
    }
    switch (msg) {
    case WM_PAINT: {
        static HDC g_setBufDC = nullptr; static HBITMAP g_setBuf = nullptr; static int g_setBufW = 0, g_setBufH = 0;
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(w, &ps);
        RECT rc;
        GetClientRect(w, &rc);
        if (!g_setBufDC) g_setBufDC = CreateCompatibleDC(hdc);
        if (!g_setBuf || g_setBufW != rc.right || g_setBufH != rc.bottom) {  // кэш бэкбуфера: пересоздаём только при смене размера, не на каждый кадр (плавные ползунки)
            if (g_setBuf) DeleteObject(g_setBuf);
            g_setBuf = CreateCompatibleBitmap(hdc, rc.right, rc.bottom);
            g_setBufW = rc.right; g_setBufH = rc.bottom;
        }
        HGDIOBJ old = SelectObject(g_setBufDC, g_setBuf);
        {
            Graphics g(g_setBufDC);
            g.SetSmoothingMode(SmoothingModeAntiAlias);
            g.SetPixelOffsetMode(PixelOffsetModeHalf);
            g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
            UI u = {&g, UI_PAINT, {-1, -1}, W_NONE};
            wxBegin(w, SF(1));
            settingsUI(u, rc.right, rc.bottom);
            wxEnd(g, rc.right, rc.bottom);
        }
        BitBlt(hdc, 0, 0, rc.right, rc.bottom, g_setBufDC, 0, 0, SRCCOPY);
        SelectObject(g_setBufDC, old);
        EndPaint(w, &ps);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_NCCALCSIZE:
        if (wp) return 0;  // без рамки и заголовка
        break;
    case WM_NCACTIVATE:
        return DefWindowProcW(w, msg, wp, -1);  // не перерисовывать системную шапку
    case WM_MOVE: wxFollow(w); break;
    case WM_TIMER:
        if (wp == WX_TIMER) { wxTick(w); return 0; }
        if (wp == 9) {  // плавный доезд страницы «Внешний вид» / «Таймер»
            if (g_page == PG_LOOK) {
                bool go = ssTick(g_lookSS, 0.0f, lookMaxScroll());
                if (g_lookScroll != g_lookSS.cur) { g_lookScroll = g_lookSS.cur; layoutControls(); }
                InvalidateRect(w, nullptr, FALSE);
                if (!go) KillTimer(w, 9);
            } else if (g_page == PG_TIMER) {
                bool go = ssTick(g_timerSS, 0.0f, timerMaxScroll());
                g_timerScroll = g_timerSS.cur;
                InvalidateRect(w, nullptr, FALSE);
                if (!go) KillTimer(w, 9);
            } else KillTimer(w, 9);
            return 0;
        }
        if (wp == 2) {  // демо звука
            ++g_demoStep;
            if (g_demoStep < 3) playTick(false);
            else {
                playTick(true);
                KillTimer(w, 2);
            }
            return 0;
        }
        if (wp == 4) {  // удержание "-"/"+" у секунды старта
            if (!g_stepHold) { KillTimer(w, 4); return 0; }
            ULONGLONG now = GetTickCount64(), held = now - g_stepHoldT;
            if (held < 400) return 0;  // короткое нажатие - один шаг
            // интервал плавно сокращается со 180 до 45 мс за 2 с удержания
            double k = min(1.0, (held - 400) / 2000.0);
            ULONGLONG iv = (ULONGLONG)(180 - 135 * k * (2 - k));
            if (now - g_stepLast >= iv) {
                g_stepLast = now;
                g_pend.target = (g_pend.target + (g_stepHold == W_STEPP ? 1 : 59)) % 60;
                InvalidateRect(w, nullptr, FALSE);
            }
            return 0;
        }
        if (wp == 3) {  // кадр анимации
            if (!animStep(g_page) && g_tut < 0 && !srchFlashLive()) KillTimer(w, 3);  // в обучении рамка пульсирует; подсветка перехода тоже держит таймер
            InvalidateRect(w, nullptr, FALSE);
            return 0;
        }
        InvalidateRect(w, nullptr, FALSE);  // живой статус NTP и сообщения
        return 0;
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORLISTBOX: {
        const Pal& P = spal();
        HDC dc = (HDC)wp;
        SetTextColor(dc, cref(P.text));
        SetBkColor(dc, cref(P.chip));
        return (LRESULT)g_ctlBrush;
    }
    case WM_MEASUREITEM: {
        MEASUREITEMSTRUCT* m = (MEASUREITEMSTRUCT*)lp;
        if (m->CtlType == ODT_COMBOBOX) {
            m->itemHeight = (UINT)SF(24);
            return TRUE;
        }
        break;
    }
    case WM_DRAWITEM: {
        DRAWITEMSTRUCT* d = (DRAWITEMSTRUCT*)lp;
        if (d->CtlType != ODT_COMBOBOX) break;
        const Pal& P = spal();
        bool sel = (d->itemState & ODS_SELECTED) && !(d->itemState & ODS_COMBOBOXEDIT);
        HBRUSH br = CreateSolidBrush(cref(sel ? P.accent : P.chip));
        FillRect(d->hDC, &d->rcItem, br);
        DeleteObject(br);
        if ((int)d->itemID < 0) return TRUE;
        wchar_t name[96] = L"";
        SendMessageW(d->hwndItem, CB_GETLBTEXT, d->itemID, (LPARAM)name);
        HFONT f = d->itemID == 0 ? nullptr
                                 : CreateFontW(-(int)SF(15), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_PRECIS,
                                               CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, name);
        HGDIOBJ of = SelectObject(d->hDC, f ? f : g_ctlFont);
        SetBkMode(d->hDC, TRANSPARENT);
        SetTextColor(d->hDC, cref(sel ? P.onAccent : P.text));
        RECT r = d->rcItem;
        r.left += (int)SF(8);
        DrawTextW(d->hDC, name, -1, &r, DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS);
        SelectObject(d->hDC, of);
        if (f) DeleteObject(f);
        return TRUE;
    }
    case WM_COMMAND: {
        if (g_ctlLock) break;
        HWND src = (HWND)lp;
        int code = HIWORD(wp);
        if (src == g_edText && code == EN_CHANGE) {
            wchar_t t[96];
            GetWindowTextW(g_edText, t, 96);
            Look& l = g_look[g_selEl];
            if (ELEM[g_selEl].defText && (!wcscmp(t, ELEM[g_selEl].defText) || !wcscmp(t, T(ELEM[g_selEl].defText)))) l.text[0] = 0;
            else wcscpy(l.text, t);
            lookChanged(false);
            return 0;
        }
        if (src == g_edKeys && code == EN_CHANGE) { if (g_cap >= 0) endCapture(); InvalidateRect(w, nullptr, FALSE); return 0; }  // поиск действий
        if (src == g_edSearch && code == EN_CHANGE) { if (g_cap >= 0) endCapture(); layoutControls(); InvalidateRect(w, nullptr, FALSE); return 0; }  // глобальный поиск
        if (src == g_edHex && code == EN_CHANGE) {
            wchar_t t[32];
            GetWindowTextW(g_edHex, t, 32);
            ARGB c;
            if (parseHex(t, c)) {
                syncHsvFrom(c);
                setSelColor(c, false);
            }
            return 0;
        }
        if ((src == g_edText || src == g_edHex || src == g_edKeys || src == g_edSearch) && (code == EN_SETFOCUS || code == EN_KILLFOCUS)) {
            InvalidateRect(w, nullptr, FALSE);  // подсветка рамки поля
            return 0;
        }
        break;
    }
    case WM_MOUSEMOVE: {
        POINT pt = {(short)LOWORD(lp), (short)HIWORD(lp)};
        if (g_mergeDrag >= 0) {  // перетаскивание строки порядка в «Совмещённом закреплении»
            int rel = pt.y - g_mergeDragDY;  // верх перетаскиваемой строки
            int tgt = g_mergeRowH > 0 ? (int)(((REAL)rel + g_mergeRowH / 2 - g_mergeRowsTop) / g_mergeRowH) : g_mergeDrag;
            if (tgt < 0) tgt = 0; if (tgt > 2) tgt = 2;
            if (tgt != g_mergeDrag) {
                int v = cfg.mergeOrder[g_mergeDrag];
                if (tgt > g_mergeDrag) for (int i = g_mergeDrag; i < tgt; ++i) cfg.mergeOrder[i] = cfg.mergeOrder[i + 1];
                else for (int i = g_mergeDrag; i > tgt; --i) cfg.mergeOrder[i] = cfg.mergeOrder[i - 1];
                cfg.mergeOrder[tgt] = v; g_mergeDrag = tgt;
            }
            InvalidateRect(w, nullptr, FALSE);
            return 0;
        }
        if (g_lsbGrab >= 0) {  // тянем полосу прокрутки «Внешнего вида»
            REAL mx = lookMaxScroll(), span = g_lsbH - g_lsbVis;
            if (mx > 0 && span > 0) {
                REAL was = g_lookScroll;
                g_lookScroll = max(0.0f, min(mx, ((REAL)pt.y - g_lsbGrab - g_lsbTop) / span * mx)); g_lookSS.sync(g_lookScroll);
                if (g_lookScroll != was) { layoutControls(); InvalidateRect(w, nullptr, FALSE); }
            }
            return 0;
        }
        {   // наведение на полосу прокрутки
            bool hot = g_page == PG_LOOK && g_tut < 0 && lookMaxScroll() > 0 && g_lsbH > 0 && fabsf((REAL)pt.x - g_lsbX) <= SF(9) && pt.y >= g_lsbTop && pt.y <= g_lsbTop + g_lsbH;
            if (hot != g_lsbHot) { g_lsbHot = hot; InvalidateRect(w, nullptr, FALSE); }
        }
        if (g_drag) {
            dragUpdate(pt);
            return 0;
        }
        {   // та же точка (Windows присылает WM_MOUSEMOVE и без движения) - раскладку заново не считаем
            static POINT lastPt = {-1, -1};
            static ULONGLONG lastAt = 0;
            if (pt.x == lastPt.x && pt.y == lastPt.y && GetTickCount64() - lastAt < 500) return 0;
            lastPt = pt; lastAt = GetTickCount64();
        }
        int id = settingsHit(w, pt);
        if (id != g_hover) {
            g_hover = id;
            animKick();
            InvalidateRect(w, nullptr, FALSE);
        }
        TRACKMOUSEEVENT tme = {sizeof(tme), TME_LEAVE, w, 0};
        TrackMouseEvent(&tme);
        return 0;
    }
    case WM_MOUSELEAVE:
        if (g_hover) {
            g_hover = W_NONE;
            animKick();
            InvalidateRect(w, nullptr, FALSE);
        }
        return 0;
    case WM_LBUTTONDOWN: {
        POINT pt = {(short)LOWORD(lp), (short)HIWORD(lp)};
        if (g_page == PG_TIMER && g_tut < 0 && g_mergeRowH > 0 && g_tOpen[2]) {  // захват строки порядка в «Совмещённом закреплении»
            for (int r = 0; r < 3; ++r)
                if (g_mergeRowRC[r].Contains((REAL)pt.x, (REAL)pt.y)) {
                    g_mergeDrag = r; g_mergeDragDY = pt.y - (int)g_mergeRowRC[r].Y;
                    SetFocus(w); SetCapture(w); InvalidateRect(w, nullptr, FALSE); return 0;
                }
        }
        if (g_page == PG_LOOK && g_tut < 0 && lookMaxScroll() > 0 && g_lsbH > 0 && fabsf((REAL)pt.x - g_lsbX) <= SF(9) && pt.y >= g_lsbTop && pt.y <= g_lsbTop + g_lsbH) {
            // полоса прокрутки: за бегунок - тянем с места захвата, мимо бегунка - бегунок встаёт серединой под курсор
            REAL mx = lookMaxScroll(), span = g_lsbH - g_lsbVis;
            REAL ty = g_lsbTop + (span > 0 ? span * g_lookScroll / mx : 0);
            if (pt.y >= ty && pt.y <= ty + g_lsbVis) g_lsbGrab = (REAL)pt.y - ty;
            else {
                g_lsbGrab = g_lsbVis / 2;
                if (span > 0) { g_lookScroll = max(0.0f, min(mx, ((REAL)pt.y - g_lsbGrab - g_lsbTop) / span * mx)); layoutControls(); g_lookSS.sync(g_lookScroll); }
            }
            SetCapture(w);
            InvalidateRect(w, nullptr, FALSE);
            return 0;
        }
        int id = settingsHit(w, pt);
        if (id != W_NONE && id != W_TUTBLOCK && id != W_SCALE && id != W_OPAC && id != W_ELSIZE && id != W_WHEEL && id != W_VAL && id != W_ALPHA && id != W_VOLUME) wxBurstAt(w, pt, nullptr);  // снег с кнопки (не с ползунков и круга цвета)
        if (id == W_NONE || id == W_TUTBLOCK) {
            // пустое место - тянем окно, как за заголовок
            endCapture();
            SetFocus(w);
            ReleaseCapture();
            SendMessageW(w, WM_NCLBUTTONDOWN, HTCAPTION, 0);
            return 0;
        }
        SetFocus(w);
        if (id != g_pressId) g_pressA = 0;
        g_pressId = id;
        g_pressDown = true;
        animKick();
        if (id == W_STEPM || id == W_STEPP) {  // удержание: повтор с разгоном
            settingsClick(w, id, pt);
            g_stepHold = id;
            g_stepHoldT = g_stepLast = GetTickCount64();
            SetCapture(w);
            SetTimer(w, 4, 15, nullptr);
            return 0;
        }
        if (id == W_WCLOSE) {  // окно закрываем после отпускания, чтобы было видно нажатие
            SetCapture(w);
            return 0;
        }
        settingsClick(w, id, pt);
        return 0;
    }
    case WM_LBUTTONUP:
        if (g_mergeDrag >= 0) {  // отпустили строку порядка - сохраняем
            g_mergeDrag = -1; ReleaseCapture();
            wchar_t mo[32]; swprintf(mo, 32, L"%d,%d,%d", cfg.mergeOrder[0], cfg.mergeOrder[1], cfg.mergeOrder[2]);
            WritePrivateProfileStringW(L"overlay", L"mergeorder", mo, g_cfgPath);
            applyMergeDock(); InvalidateRect(w, nullptr, FALSE); return 0;
        }
        if (g_lsbGrab >= 0) { g_lsbGrab = -1; ReleaseCapture(); InvalidateRect(w, nullptr, FALSE); return 0; }
        if (g_stepHold) {
            g_stepHold = 0;
            KillTimer(w, 4);
            ReleaseCapture();
        }
        if (g_pressDown) {
            g_pressDown = false;
            animKick();
            if (g_pressId == W_WCLOSE) {
                ReleaseCapture();
                POINT pt = {(short)LOWORD(lp), (short)HIWORD(lp)};
                if (settingsHit(w, pt) == W_WCLOSE) PostMessageW(w, WM_CLOSE, 0, 0);
                return 0;
            }
        }
        if (g_drag) {
            int d = g_drag;
            g_drag = W_NONE;
            ReleaseCapture();
            if (d == W_WHEEL || d == W_VAL || d == W_ALPHA || d == W_EYE) pushRecent(lookColor(g_selEl).GetValue());
            if (d == W_VOLUME) {
                buildSounds(g_pend.soundStyle, g_pend.volume);
                playTick(true);
            }
            InvalidateRect(w, nullptr, FALSE);
        }
        return 0;
    case WM_CAPTURECHANGED:
        g_drag = W_NONE;
        g_lsbGrab = -1;
        g_mergeDrag = -1;
        if (g_stepHold) {
            g_stepHold = 0;
            KillTimer(w, 4);
        }
        return 0;
    case WM_SETCURSOR:
        if (g_drag == W_EYE) {
            SetCursor(LoadCursorW(nullptr, IDC_CROSS));
            return TRUE;
        }
        if (g_mergeDrag >= 0) { SetCursor(LoadCursorW(nullptr, IDC_SIZEALL)); return TRUE; }
        if (LOWORD(lp) == HTCLIENT && (HWND)wp == w && g_page == PG_TIMER && g_mergeRowH > 0 && g_tOpen[2]) {
            POINT cp; GetCursorPos(&cp); ScreenToClient(w, &cp);
            for (int r = 0; r < 3; ++r) if (g_mergeRowRC[r].Contains((REAL)cp.x, (REAL)cp.y)) { SetCursor(LoadCursorW(nullptr, IDC_SIZEALL)); return TRUE; }
        }
        if (LOWORD(lp) == HTCLIENT && (HWND)wp == w) {
            POINT pt;
            GetCursorPos(&pt);
            ScreenToClient(w, &pt);
            int id = settingsHit(w, pt);
            bool clickable = id != W_NONE && !(id >= W_HELPKEYS && id < W_SEG0);
            SetCursor(LoadCursorW(nullptr, id == W_WHEEL ? IDC_CROSS : (clickable ? IDC_HAND : IDC_ARROW)));
            return TRUE;
        }
        break;
    case WM_KEYDOWN:
    case WM_SYSKEYDOWN:
        if (g_cap >= 0) {
            UINT vk = (UINT)wp;
            if (isModifierVk(vk)) InvalidateRect(w, nullptr, FALSE);  // показать "Ctrl + Alt + ..."
            else captureKey(vk);
            return 0;
        }
        if (msg == WM_KEYDOWN && g_tut >= 0) {
            if (wp == VK_ESCAPE) tutEnd();
            else if (wp == VK_RIGHT || wp == VK_RETURN || wp == VK_SPACE) settingsClick(w, W_TUTNEXT, POINT{0, 0});
            else if (wp == VK_LEFT && g_tut > 0) tutGo(g_tut - 1);
            return 0;
        }
        if (msg == WM_KEYDOWN && wp == 'F' && GetKeyState(VK_CONTROL) < 0 && g_tut < 0) {
            searchFocus();
            return 0;
        }
        if (msg == WM_KEYDOWN && wp == VK_ESCAPE) {
            SendMessageW(w, WM_CLOSE, 0, 0);
            return 0;
        }
        if (msg == WM_KEYDOWN && (wp == VK_LEFT || wp == VK_RIGHT) && g_numSlot < 0) {
            int sl = sliderUnderMouse(w);
            if (sl < 0) sl = g_slKey;
            if (sl >= 0) {
                g_slKey = sl;
                ULONGLONG now = GetTickCount64();
                bool rep = (lp & (1 << 30)) != 0;  // стрелку держат (автоповтор)
                if (!rep) g_slHoldAt = now;
                int step = 1;
                if (rep && now - g_slHoldAt > 300) { ULONGLONG k = 1 + (now - g_slHoldAt - 300) / 250; step = k > 10 ? 10 : (int)k; }  // держат дольше 0,3 с - разгон до 10% за шаг
                sliderNudge(sl, wp == VK_RIGHT ? step : -step);
                return 0;
            }
        }
        break;
    case WM_KEYUP:
    case WM_SYSKEYUP:
        if (g_cap >= 0) {
            InvalidateRect(w, nullptr, FALSE);
            return 0;
        }
        break;
    case WM_CHAR:
    case WM_SYSCHAR:
        if (g_cap >= 0) return 0;
        break;
    case WM_SYSCOMMAND:
        if (g_cap >= 0 && (wp & 0xFFF0) == SC_KEYMENU) return 0;  // Alt не должен открывать меню окна
        break;
    case WM_KILLFOCUS:
        endCapture();
        return 0;
    case WM_CLOSE:
        endCapture();
        revertVisual();  // "Отмена": непримененные изменения откатываются
        waClose(w);
        return 0;
    case WM_DESTROY:
        if (g_tut >= 0) tutEnd();
        KillTimer(w, 1);
        KillTimer(w, 3);
        KillTimer(w, 4);
        g_set = nullptr;
        g_edText = g_edHex = g_cbFont = g_edKeys = g_edNum = g_edSearch = nullptr;
        g_numSlot = -1;
        snPreviewStop();  // закрыли настройки - «Послушать» замолкает
        g_fontDrop.field = g_fontDrop.list = nullptr;
        g_cap = -1;
        g_drag = W_NONE;
        g_hover = W_NONE;
        if (g_setTip) {
            DestroyWindow(g_setTip);
            g_setTip = nullptr;
        }
        {
            wchar_t failed[256];
            registerHotkeys(failed, 256);
        }
        renderOverlay();
        return 0;
    }
    return DefWindowProcW(w, msg, wp, lp);
}


