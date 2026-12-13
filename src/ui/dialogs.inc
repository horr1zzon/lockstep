// --- имя и никнейм (по желанию) ---
// Небольшое окно: два поля, "Сохранить" и "Пропустить". Показывается при первом запуске и из настроек.
// Изменение пишется в лог и отправляется в статистику событием "profile".
static DWORD WINAPI statsProfileThread(LPVOID) {
    statsSend("profile");
    return 0;
}

static void profileClean(wchar_t* s) {
    // без управляющих символов и лишних пробелов по краям, не длиннее 32
    wchar_t t[40];
    int n = 0;
    for (const wchar_t* p = s; *p && n < 32; ++p)
        if (*p >= 0x20 && *p != 0x7F) t[n++] = *p;
    t[n] = 0;
    wchar_t* b = t;
    while (*b == L' ') ++b;
    int len = (int)wcslen(b);
    while (len > 0 && b[len - 1] == L' ') b[--len] = 0;
    wcscpy(s, b);
}

static void profileSave(const wchar_t* name, const wchar_t* nick) {
    wchar_t n[40], k[40];
    wcsncpy(n, name, 39); n[39] = 0;
    wcsncpy(k, nick, 39); k[39] = 0;
    profileClean(n);
    profileClean(k);
    bool changed = wcscmp(n, g_profName) || wcscmp(k, g_profNick);
    wcscpy(g_profName, n);
    wcscpy(g_profNick, k);
    CreateDirectoryW(g_cfgDir, nullptr);
    WritePrivateProfileStringW(L"profile", L"name", g_profName, g_cfgPath);
    WritePrivateProfileStringW(L"profile", L"nick", g_profNick, g_cfgPath);
    WritePrivateProfileStringW(L"profile", L"asked", L"1", g_cfgPath);
    if (changed) {
        logLine(L"профиль: имя \"%ls\", никнейм \"%ls\"", g_profName, g_profNick);
        accNickChanged();
        if (g_statsUrl[0]) CloseHandle(CreateThread(nullptr, 0, statsProfileThread, nullptr, 0, nullptr));
    }
}

static HWND g_prof, g_profEdName, g_profEdNick;
static HFONT g_profFont;
static HBRUSH g_profBrush;
static int g_profHover = 0, g_profDpi = 96;
static bool g_profDone = false, g_profCanCancel = false;
static const wchar_t* g_profErr[2];  // ошибки полей: 0 - имя, 1 - никнейм (nullptr - все хорошо)
static REAL PS(REAL v) { return v * g_profDpi / 96.0f; }
static const int PROF_W = 460, PROF_H = 352;

// Оформление своих диалогов без системной рамки: тонкая обводка, акцентная полоска сверху и кнопка-крестик
static RectF dlgCloseRect(int w) { return RectF(PS(w - 44), PS(12), PS(30), PS(30)); }
static void dlgChrome(Graphics& g, const Pal& P, int w, int h, bool showClose, bool closeHot) {
    // рамка окна "Стекло": тонкая, ярче сверху и гаснет книзу
    LinearGradientBrush fb(PointF(0, -1), PointF(0, PS(h) + 1), P.dark ? Color(60, 255, 255, 255) : Color(50, 0, 0, 0),
                           P.dark ? Color(14, 255, 255, 255) : Color(20, 0, 0, 0));
    Pen bp(&fb, 1.0f);
    g.DrawRectangle(&bp, 0.5f, 0.5f, PS(w) - 1.0f, PS(h) - 1.0f);
    if (!showClose) return;
    RectF r = dlgCloseRect(w);
    if (closeHot) fillRound(g, withA(P.bad, 200), r, PS(7));
    Pen x(closeHot ? Color(255, 255, 255, 255) : P.muted, PS(1.6f));
    x.SetStartCap(LineCapRound);
    x.SetEndCap(LineCapRound);
    REAL c = PS(5);
    REAL cx = r.X + r.Width / 2, cy = r.Y + r.Height / 2;
    g.DrawLine(&x, cx - c, cy - c, cx + c, cy + c);
    g.DrawLine(&x, cx - c, cy + c, cx + c, cy - c);
}
// окно без рамки: скругление и тень (Windows 11), цвет обводки
static void dlgFrame(HWND w, const Pal& P) {
    int corner = 2;
    DwmSetWindowAttribute(w, 33, &corner, sizeof(corner));
    COLORREF brd = RGB(P.border.GetR(), P.border.GetG(), P.border.GetB());
    DwmSetWindowAttribute(w, 34, &brd, sizeof(brd));
}
enum { PB_SKIP = 1, PB_SAVE = 2, PB_CLOSE = 3 };  // PB_SKIP - "Отмена" (только из настроек)
static RectF profBtn(int b) {
    return b == PB_SAVE ? RectF(PS(PROF_W - 24 - 140), PS(PROF_H - 24 - 38), PS(140), PS(38))
                        : RectF(PS(PROF_W - 24 - 140 - 12 - 120), PS(PROF_H - 24 - 38), PS(120), PS(38));
}

// --- проверка имени и никнейма ---
static bool isLetterW(wchar_t c) {
    return (c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') || (c >= 0x0410 && c <= 0x044F) || c == 0x0401 || c == 0x0451 ||
           (c >= 0x0400 && c <= 0x04FF);  // латиница и кириллица (вкл. казахские буквы)
}
static bool isJunk(const wchar_t* s, const wchar_t* const* list) {
    wchar_t low[40];
    int n = 0;
    for (const wchar_t* p = s; *p && n < 39; ++p) low[n++] = (wchar_t)towlower(*p);
    low[n] = 0;
    for (const wchar_t* const* j = list; *j; ++j)
        if (!wcscmp(low, *j)) return true;
    return false;
}
static bool hasRun(const wchar_t* s, int k) {  // k одинаковых символов подряд
    int run = 1;
    for (const wchar_t* p = s + 1; *p; ++p) {
        run = towlower(*p) == towlower(p[-1]) ? run + 1 : 1;
        if (run >= k) return true;
    }
    return false;
}
static const wchar_t* const JUNK_NICK[] = {L"asd", L"asdf", L"asdasd", L"qwe", L"qwerty", L"qweqwe", L"zxc", L"test", L"tester",
    L"admin", L"user", L"nick", L"nickname", L"name", L"player", L"gamer", L"null", L"none", L"anonymous", L"anon", L"guest",
    L"никнейм", L"ник", L"игрок", L"тест", L"админ", L"гость", L"фыв", L"йцу", L"йцукен", nullptr};
static const wchar_t* const JUNK_NAME[] = {L"asd", L"asdf", L"qwe", L"qwerty", L"test", L"name", L"имя", L"тест", L"фыв", L"йцу",
    L"йцукен", L"нет", L"no", L"none", nullptr};

static const wchar_t* checkNick(const wchar_t* s) {
    int n = (int)wcslen(s);
    if (n == 0) return T(L"Введите никнейм - это обязательно");
    if (n < 3) return T(L"Никнейм: минимум 3 символа");
    if (n > 20) return T(L"Никнейм: максимум 20 символов");
    bool letter = false;
    for (int i = 0; i < n; ++i) {
        wchar_t c = s[i];
        bool sep = c == L'_' || c == L'-' || c == L'.';
        if (c == L' ') return T(L"Никнейм без пробелов");
        if (!isLetterW(c) && !(c >= L'0' && c <= L'9') && !sep) return T(L"Только буквы, цифры и _ - .");
        if (isLetterW(c)) letter = true;
        if (sep && (i == 0 || i == n - 1)) return T(L"Не начинайте и не заканчивайте знаком _ - .");
        if (sep && i > 0 && (s[i - 1] == L'_' || s[i - 1] == L'-' || s[i - 1] == L'.')) return T(L"Два знака подряд нельзя");
    }
    if (!letter) return T(L"Нужна хотя бы одна буква");
    if (hasRun(s, 4)) return T(L"Слишком много одинаковых символов подряд");
    if (isJunk(s, JUNK_NICK)) return T(L"Придумайте настоящий никнейм");
    return nullptr;
}
static const wchar_t* checkName(const wchar_t* s) {
    int n = (int)wcslen(s);
    if (n == 0) return nullptr;  // имя необязательно
    if (n < 2) return T(L"Имя: минимум 2 буквы");
    if (n > 30) return T(L"Имя: максимум 30 символов");
    for (int i = 0; i < n; ++i) {
        wchar_t c = s[i];
        if (!isLetterW(c) && c != L' ' && c != L'-') return T(L"Имя: только буквы, пробел и дефис");
        if ((c == L' ' || c == L'-') && (i == 0 || i == n - 1 || s[i - 1] == L' ' || s[i - 1] == L'-')) return T(L"Проверьте пробелы и дефисы");
    }
    if (hasRun(s, 3)) return T(L"Слишком много одинаковых букв подряд");
    if (isJunk(s, JUNK_NAME)) return T(L"Введите настоящее имя или оставьте поле пустым");
    return nullptr;
}
// "станислав иванов-петров" -> "Станислав Иванов-Петров"
static void capWords(wchar_t* s) {
    bool start = true;
    for (wchar_t* p = s; *p; ++p) {
        if (*p == L' ' || *p == L'-') { start = true; continue; }
        *p = start ? (wchar_t)towupper(*p) : (wchar_t)towlower(*p);
        start = false;
    }
}
static void profValidate() {
    wchar_t n[64], k[64];
    GetWindowTextW(g_profEdName, n, 64);
    GetWindowTextW(g_profEdNick, k, 64);
    profileClean(n);
    profileClean(k);
    g_profErr[0] = checkName(n);
    g_profErr[1] = checkNick(k);
    if (!g_profErr[1]) g_profErr[1] = accNickLocked(k);  // аккаунт: раз в 30 дней
}
static bool profValid() { return !g_profErr[0] && !g_profErr[1]; }

static void profFinish(bool save) {
    if (save) {
        profValidate();
        if (!profValid()) {
            InvalidateRect(g_prof, nullptr, FALSE);
            return;
        }
        wchar_t n[64], k[64];
        GetWindowTextW(g_profEdName, n, 64);
        GetWindowTextW(g_profEdNick, k, 64);
        profileClean(n);
        capWords(n);
        profileClean(k);
        if (!accNickConfirm(g_prof, k)) return;  // предупредить о 30 днях
        profileSave(n, k);
    } else if (!g_profCanCancel) {
        return;  // при первом запуске никнейм обязателен
    }
    g_profDone = true;
    waClose(g_prof);
}

static LRESULT CALLBACK profProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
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
            { RECT crc; GetClientRect(w, &crc); if (P.dark) drawAuroraBg(g, crc.right, crc.bottom); else drawAppBg(g, crc.right, crc.bottom, P); }
            Font fh(g_ffSemi, PS(19), g_semiStyle, UnitPixel), fb(g_ffUI, PS(13.5f), FontStyleRegular, UnitPixel),
                fl(g_ffSemi, PS(12.5f), g_semiStyle, UnitPixel), fbtn(g_ffSemi, PS(13.5f), g_semiStyle, UnitPixel),
                fe(g_ffUI, PS(12.5f), FontStyleRegular, UnitPixel);
            dlgChrome(g, P, PROF_W, PROF_H, g_profCanCancel, g_profHover == PB_CLOSE);
            drawLogo(g, PS(24), PS(22), PS(36));
            drawTextIn(g, T(L"Ваш никнейм"), &fh, P.text, RectF(PS(72), PS(20), PS(360), PS(26)));
            drawTextIn(g, T(L"Его видят друзья и поиск. Имя - по желанию"), &fb, P.muted, RectF(PS(72), PS(44), PS(360), PS(20)));
            drawTextWrap(g, T(L"Новый ник сразу увидят друзья. Менять его можно раз в 30 дней - свободен ли он, проверит сервер."),
                         &fb, P.muted, RectF(PS(24), PS(76), PS(PROF_W - 48), PS(40)));
            const wchar_t* labs[2] = {L"Имя (необязательно)", L"Никнейм *"};
            for (int i = 0; i < 2; ++i) {
                REAL y = PS(124 + i * 78);
                drawTextIn(g, T(labs[i]), &fl, P.muted, RectF(PS(24), y, PS(300), PS(18)));
                RectF box(PS(24), y + PS(20), PS(PROF_W - 48), PS(34));
                HWND ed = i ? g_profEdNick : g_profEdName;
                bool bad = g_profErr[i] && GetWindowTextLengthW(ed) > 0;
                if (i == 1 && g_profErr[1] && GetWindowTextLengthW(ed) == 0) bad = false;  // пустой ник - подсказка, не ошибка
                fillRound(g, P.chip, box, PS(8));
                Color edge = bad ? P.bad : (GetFocus() == ed ? P.accent : P.chipEdge);
                strokeRound(g, edge, GetFocus() == ed || bad ? 1.5f : 1.0f, box, PS(8));
                if (g_profErr[i] && (GetWindowTextLengthW(ed) > 0 || i == 1))
                    drawTextFit(g, g_profErr[i], &fe, bad ? P.bad : P.muted, RectF(PS(26), y + PS(56), PS(PROF_W - 52), PS(18)), 0);
                else if (i == 1) {  // под ником всегда видно правило: можно сейчас или с какой даты
                    const wchar_t* lk = accNickLocked(L"\x01");
                    drawTextFit(g, lk ? lk : T(L"Сменить можно сейчас, следующая смена - через 30 дней"), &fe, lk ? P.warn : P.muted,
                                RectF(PS(26), y + PS(56), PS(PROF_W - 52), PS(18)), 0);
                }
            }
            bool ok = profValid();
            RectF bv = profBtn(PB_SAVE);
            if (g_profCanCancel) {
                RectF bs = profBtn(PB_SKIP);
                premiumBtn(g, P, bs, PS(9), 0, g_profHover == PB_SKIP ? 1.0f : 0.0f);
                drawTextIn(g, T(L"Отмена"), &fbtn, CARBON_TEXT, bs, 1);
            }
            premiumBtn(g, P, bv, PS(9), ok ? 1 : 5, ok && g_profHover == PB_SAVE ? 1.0f : 0.0f);
            drawTextIn(g, T(L"Сохранить"), &fbtn, carbonText(ok ? 1 : 5), bv, 1);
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
        return (LRESULT)g_profBrush;
    }
    case WM_COMMAND:
        if (HIWORD(wp) == EN_CHANGE) profValidate();
        if (HIWORD(wp) == EN_CHANGE || HIWORD(wp) == EN_SETFOCUS || HIWORD(wp) == EN_KILLFOCUS) InvalidateRect(w, nullptr, FALSE);
        return 0;
    case WM_MOUSEMOVE: {
        REAL x = (short)LOWORD(lp), y = (short)HIWORD(lp);
        int h = profBtn(PB_SAVE).Contains(x, y) ? PB_SAVE : (g_profCanCancel && profBtn(PB_SKIP).Contains(x, y) ? PB_SKIP
                : g_profCanCancel && dlgCloseRect(PROF_W).Contains(x, y) ? PB_CLOSE : 0);
        if (h != g_profHover) {
            g_profHover = h;
            InvalidateRect(w, nullptr, FALSE);
        }
        if (h) {
            TRACKMOUSEEVENT t = {sizeof(t), TME_LEAVE, w, 0};
            TrackMouseEvent(&t);
        }
        SetCursor(LoadCursorW(nullptr, h == PB_SKIP || h == PB_CLOSE || (h == PB_SAVE && profValid()) ? IDC_HAND : IDC_ARROW));
        return 0;
    }
    case WM_LBUTTONDOWN: {
        REAL x = (short)LOWORD(lp), y = (short)HIWORD(lp);
        if (profBtn(PB_SAVE).Contains(x, y)) profFinish(true);
        else if (g_profCanCancel && (profBtn(PB_SKIP).Contains(x, y) || dlgCloseRect(PROF_W).Contains(x, y))) profFinish(false);
        else {
            ReleaseCapture();
            SendMessageW(w, WM_NCLBUTTONDOWN, HTCAPTION, 0);
        }
        return 0;
    }
    case WM_MOUSELEAVE:
        if (g_profHover) { g_profHover = 0; InvalidateRect(w, nullptr, FALSE); }
        return 0;
    case WM_CLOSE:
        if (g_profCanCancel) profFinish(false);
        return 0;  // при первом запуске окно не закрывается без никнейма
    case WM_DESTROY:
        g_prof = nullptr;
        return 0;
    }
    return DefWindowProcW(w, msg, wp, lp);
}

// Enter - сохранить, Esc - отмена (если можно), Tab - следующее поле
static LRESULT CALLBACK profEditProc(HWND e, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR) {
    if (msg == WM_KEYDOWN) {
        if (wp == VK_RETURN) { profFinish(true); return 0; }
        if (wp == VK_ESCAPE) { profFinish(false); return 0; }
        if (wp == VK_TAB) { SetFocus(e == g_profEdName ? g_profEdNick : g_profEdName); return 0; }
    }
    if (msg == WM_CHAR && (wp == L'\r' || wp == 27 || wp == L'\t')) return 0;
    if (msg == WM_CHAR && e == g_profEdNick && wp == L' ') return 0;  // пробелы в нике сразу не даем
    return DefSubclassProc(e, msg, wp, lp);
}

// модальное окно профиля; canCancel = false - при запуске: никнейм обязателен, закрыть без него нельзя
static void showProfileDialog(HWND owner) {
    if (g_prof) {
        SetForegroundWindow(g_prof);
        return;
    }
    g_profCanCancel = true;  // окно открывает сам пользователь ("Изменить ник") - всегда можно отменить
    static bool reg = false;
    if (!reg) {
        WNDCLASSEXW wc = {};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = profProc;
        wc.hInstance = g_inst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hIcon = g_iconBig;
        wc.hIconSm = g_iconSmall;
        wc.style = CS_DROPSHADOW;
        wc.lpszClassName = L"ArcSyncProfile_horr1zzon";
        RegisterClassExW(&wc);
        reg = true;
    }
    HDC sdc = GetDC(nullptr);
    g_profDpi = GetDeviceCaps(sdc, LOGPIXELSY);
    ReleaseDC(nullptr, sdc);
    const Pal& P = pal();
    if (g_profBrush) DeleteObject(g_profBrush);
    g_profBrush = CreateSolidBrush(RGB(P.chip.GetR(), P.chip.GetG(), P.chip.GetB()));
    if (g_profFont) DeleteObject(g_profFont);
    g_profFont = CreateFontW(-(int)PS(15), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
                             CLEARTYPE_QUALITY, DEFAULT_PITCH, g_gdiFace);
    RECT wa;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    DWORD style = WS_POPUP | WS_CLIPCHILDREN;  // своя рамка; крестика нет, если никнейм обязателен
    int ww = (int)PS(PROF_W), wh = (int)PS(PROF_H);
    g_prof = CreateWindowExW(0, L"ArcSyncProfile_horr1zzon", T(L"Lockstep - знакомство"), style,
                             wa.left + (wa.right - wa.left - ww) / 2, wa.top + (wa.bottom - wa.top - wh) / 2, ww, wh, owner, nullptr,
                             g_inst, nullptr);
    if (!g_prof) return;
    dlgFrame(g_prof, P);
    for (int i = 0; i < 2; ++i) {
        REAL y = PS(124 + i * 78) + PS(20);
        HWND ed = CreateWindowExW(0, L"EDIT", i ? g_profNick : g_profName, WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL | WS_TABSTOP,
                                  (int)PS(36), (int)(y + (PS(34) - PS(20)) / 2), (int)PS(PROF_W - 72), (int)PS(20), g_prof, nullptr,
                                  g_inst, nullptr);
        SendMessageW(ed, WM_SETFONT, (WPARAM)g_profFont, TRUE);
        SendMessageW(ed, EM_LIMITTEXT, i ? 20 : 30, 0);
        SetWindowSubclass(ed, profEditProc, 1, 0);
        edMenu(ed);
        (i ? g_profEdNick : g_profEdName) = ed;
    }
    profValidate();
    g_profDone = false;
    g_profHover = 0;
    if (owner) EnableWindow(owner, FALSE);
    waIn(g_prof);
    ShowWindow(g_prof, SW_SHOWNORMAL);
    SetForegroundWindow(g_prof);
    SetFocus(g_profNick[0] ? g_profEdName : g_profEdNick);
    MSG m;
    while (!g_profDone && GetMessageW(&m, nullptr, 0, 0) > 0) {
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    if (owner) {
        EnableWindow(owner, TRUE);
        SetForegroundWindow(owner);
    }
}


// --- небольшое окно ввода строки (вставка кода стиля, имя своего стиля) ---
// mode 0 - "Вставить код стиля": кнопки "Применить" и "Закрыть", окно после применения не закрывается.
// mode 1 - имя стиля: "Сохранить" / "Отмена", окно закрывается после сохранения.
static HWND g_td, g_tdEd;
static bool g_tdDone = false;
static int g_tdHover = 0, g_tdMode = 0;
static std::wstring g_tdTitle, g_tdSub, g_tdStatus, g_tdResult;
static bool g_tdStatusBad = false, g_tdOk = false;
static const wchar_t* g_tdOkText = nullptr;  // подпись главной кнопки вместо "Сохранить" (сбрасывается после окна)
static HFONT g_tdFont;
static HBRUSH g_tdBrush;
static const int TD_W = 540, TD_H = 300;
enum { TB_OK = 1, TB_CLOSE, TB_X, TB_EMO };
// смайлики в окне комментария (mode 2): панель, значок и цветная отрисовка в поле - из group.inc/emoji.inc
static void (*g_tdEmoPanel)(const RectF&, HWND, HWND) = nullptr;
static void (*g_tdEmoIcon)(Graphics&, const RectF&, bool) = nullptr;
static void (*g_tdEmoAttach)(HWND) = nullptr;
static RectF tdEmoRect();
static RectF tdBtn(int b) {
    return b == TB_OK ? RectF(PS(TD_W - 24 - 150), PS(TD_H - 24 - 38), PS(150), PS(38))
                      : RectF(PS(TD_W - 24 - 150 - 12 - 120), PS(TD_H - 24 - 38), PS(120), PS(38));
}
static void tdSubmit() {
    int n = GetWindowTextLengthW(g_tdEd);
    std::wstring t(n + 1, L'\0');
    GetWindowTextW(g_tdEd, &t[0], n + 1);
    t.resize(n);
    while (!t.empty() && iswspace(t.back())) t.pop_back();
    while (!t.empty() && iswspace(t[0])) t.erase(0, 1);
    if (g_tdMode == 0) {
        if (t.empty()) { g_tdStatus = T(L"Вставьте код в поле (Ctrl+V)"); g_tdStatusBad = true; }
        else if (int res = styleFromCode(t.c_str(), g_lookSec >= 0 ? g_lookSec : elSec(g_selEl))) {
            if (res == 3) {
                g_tdStatus = T(L"В этом коде нет изменений, общих с открытым разделом (цвета текста, шрифт, фон, рамка)");
                g_tdStatusBad = true;
            } else {
                syncHsvFrom(lookColor(g_selEl).GetValue());
                refreshControls();
                lookChanged(true);
                g_tdStatus = T(res == 2 ? L"Изменения перенесены в открытый раздел. Чтобы оставить их, нажмите \"Сохранить\" в настройках"
                                        : L"Стиль применен. Чтобы оставить его, нажмите \"Сохранить\" в настройках");
                g_tdStatusBad = false;
                g_tdOk = true;
            }
        } else { g_tdStatus = T(L"Это не код стиля Lockstep - проверьте, что скопировали его целиком"); g_tdStatusBad = true; }
        InvalidateRect(g_td, nullptr, FALSE);
        return;
    }
    if (t.empty()) { g_tdStatus = T(g_tdMode == 2 ? L"Напишите комментарий" : L"Введите название"); g_tdStatusBad = true; InvalidateRect(g_td, nullptr, FALSE); return; }
    g_tdResult = g_tdMode == 2 ? t.substr(0, 300) : t.substr(0, 30);  // 2 - комментарий в профиле
    g_tdOk = true;
    g_tdDone = true;
    waClose(g_td);
}
static LRESULT CALLBACK tdProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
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
            if (P.dark) drawAuroraBg(g, rc.right, rc.bottom); else drawAppBg(g, rc.right, rc.bottom, P);
            Font fh(g_ffSemi, PS(19), g_semiStyle, UnitPixel), fb(g_ffUI, PS(13.5f), FontStyleRegular, UnitPixel),
                fbtn(g_ffSemi, PS(13.5f), g_semiStyle, UnitPixel), fe(g_ffUI, PS(12.5f), FontStyleRegular, UnitPixel);
            dlgChrome(g, P, TD_W, TD_H, true, g_tdHover == TB_X);
            drawLogo(g, PS(24), PS(22), PS(36));
            drawTextIn(g, g_tdTitle.c_str(), &fh, P.text, RectF(PS(72), PS(20), PS(TD_W - 130), PS(26)));
            drawTextWrap(g, g_tdSub.c_str(), &fb, P.muted, RectF(PS(72), PS(48), PS(TD_W - 96), PS(68)));  // до 3 строк
            RectF box(PS(24), PS(124), PS(TD_W - 48), PS(38));
            fillRound(g, P.chip, box, PS(8));
            strokeRound(g, g_tdStatusBad && !g_tdStatus.empty() ? P.bad : (GetFocus() == g_tdEd ? P.accent : P.chipEdge), 1.5f, box, PS(8));
            if (g_tdMode == 2 && g_tdEmoIcon) {
                RectF eb = tdEmoRect();
                bool he = g_tdHover == TB_EMO;
                if (he) fillRound(g, Color(255, 37, 45, 59), eb, PS(8));
                g_tdEmoIcon(g, eb, he);
            }
            if (!g_tdStatus.empty())
                drawTextWrap(g, g_tdStatus.c_str(), &fe, g_tdStatusBad ? P.bad : P.go, RectF(PS(26), PS(170), PS(TD_W - 52), PS(40)));
            RectF bc = tdBtn(TB_CLOSE), bo = tdBtn(TB_OK);
            premiumBtn(g, P, bc, PS(9), 0, g_tdHover == TB_CLOSE ? 1.0f : 0.0f);
            drawTextIn(g, T(g_tdMode == 0 ? L"Закрыть" : L"Отмена"), &fbtn, CARBON_TEXT, bc, 1);
            premiumBtn(g, P, bo, PS(9), 1, g_tdHover == TB_OK ? 1.0f : 0.0f);
            drawTextIn(g, T(g_tdMode == 0 ? L"Применить" : g_tdOkText ? g_tdOkText : L"Сохранить"), &fbtn, CARBON_TEXT, bo, 1);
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
        return (LRESULT)g_tdBrush;
    }
    case WM_COMMAND:
        if (HIWORD(wp) == EN_CHANGE && g_tdStatusBad) { g_tdStatus.clear(); }
        if (HIWORD(wp) == EN_CHANGE || HIWORD(wp) == EN_SETFOCUS || HIWORD(wp) == EN_KILLFOCUS) InvalidateRect(w, nullptr, FALSE);
        return 0;
    case WM_MOUSEMOVE: {
        REAL x = (short)LOWORD(lp), y = (short)HIWORD(lp);
        int h = g_tdMode == 2 && g_tdEmoPanel && tdEmoRect().Contains(x, y) ? TB_EMO : tdBtn(TB_OK).Contains(x, y) ? TB_OK : tdBtn(TB_CLOSE).Contains(x, y) ? TB_CLOSE : dlgCloseRect(TD_W).Contains(x, y) ? TB_X : 0;
        if (h != g_tdHover) { g_tdHover = h; InvalidateRect(w, nullptr, FALSE); }
        if (h) { TRACKMOUSEEVENT t = {sizeof(t), TME_LEAVE, w, 0}; TrackMouseEvent(&t); }
        SetCursor(LoadCursorW(nullptr, h ? IDC_HAND : IDC_ARROW));
        return 0;
    }
    case WM_MOUSELEAVE:
        if (g_tdHover) { g_tdHover = 0; InvalidateRect(w, nullptr, FALSE); }
        return 0;
    case WM_LBUTTONDOWN: {
        REAL x = (short)LOWORD(lp), y = (short)HIWORD(lp);
        if (g_tdMode == 2 && g_tdEmoPanel && tdEmoRect().Contains(x, y)) g_tdEmoPanel(tdEmoRect(), w, g_tdEd);
        else if (tdBtn(TB_OK).Contains(x, y)) tdSubmit();
        else if (tdBtn(TB_CLOSE).Contains(x, y) || dlgCloseRect(TD_W).Contains(x, y)) { g_tdDone = true; waClose(w); }
        else { ReleaseCapture(); SendMessageW(w, WM_NCLBUTTONDOWN, HTCAPTION, 0); }
        return 0;
    }
    case WM_CLOSE: g_tdDone = true; waClose(w); return 0;
    case WM_DESTROY: g_td = nullptr; g_tdDone = true; return 0;
    }
    return DefWindowProcW(w, msg, wp, lp);
}
static LRESULT CALLBACK tdEditProc(HWND e, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR) {
    if (msg == WM_KEYDOWN) {
        if (wp == VK_RETURN) { tdSubmit(); return 0; }
        if (wp == VK_ESCAPE) { g_tdDone = true; waClose(g_td); return 0; }
        if (wp == 'A' && GetKeyState(VK_CONTROL) < 0) { SendMessageW(e, EM_SETSEL, 0, -1); return 0; }
    }
    if (msg == WM_CHAR && (wp == L'\r' || wp == 27 || wp == 1)) return 0;
    return DefSubclassProc(e, msg, wp, lp);
}
// модальное окно; возвращает true, если нажали "Сохранить" (mode 1) или хоть раз успешно применили код (mode 0)
static RectF tdEmoRect() { return RectF(PS(TD_W - 24 - 40), PS(124 + 3), PS(36), PS(32)); }
static bool textDialog(HWND owner, int mode, const wchar_t* title, const wchar_t* sub, const wchar_t* cue, const wchar_t* init, int limit,
                       std::wstring* out) {
    if (g_td) { SetForegroundWindow(g_td); return false; }
    static bool reg = false;
    if (!reg) {
        WNDCLASSEXW wc = {};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = tdProc;
        wc.hInstance = g_inst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hIcon = g_iconBig;
        wc.hIconSm = g_iconSmall;
        wc.style = CS_DROPSHADOW;
        wc.lpszClassName = L"LockstepTextDlg_horr1zzon";
        RegisterClassExW(&wc);
        reg = true;
    }
    HDC sdc = GetDC(nullptr);
    g_profDpi = GetDeviceCaps(sdc, LOGPIXELSY);
    ReleaseDC(nullptr, sdc);
    const Pal& P = pal();
    if (g_tdBrush) DeleteObject(g_tdBrush);
    g_tdBrush = CreateSolidBrush(RGB(P.chip.GetR(), P.chip.GetG(), P.chip.GetB()));
    if (g_tdFont) DeleteObject(g_tdFont);
    g_tdFont = CreateFontW(-(int)PS(15), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                           DEFAULT_PITCH, g_gdiFace);
    g_tdMode = mode;
    g_tdTitle = T(title);
    g_tdSub = T(sub);
    g_tdStatus.clear();
    g_tdStatusBad = false;
    g_tdOk = false;
    g_tdResult.clear();
    g_tdHover = 0;
    RECT orc;
    GetWindowRect(owner ? owner : GetDesktopWindow(), &orc);
    int ww = (int)PS(TD_W), wh = (int)PS(TD_H);
    g_td = CreateWindowExW(0, L"LockstepTextDlg_horr1zzon", g_tdTitle.c_str(), WS_POPUP | WS_CLIPCHILDREN, (orc.left + orc.right - ww) / 2,
                           (orc.top + orc.bottom - wh) / 2, ww, wh, owner, nullptr, g_inst, nullptr);
    if (!g_td) return false;
    dlgFrame(g_td, P);
    g_tdEd = CreateWindowExW(0, L"EDIT", init ? init : L"", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL | WS_TABSTOP, (int)PS(36),
                             (int)(PS(124) + (PS(38) - PS(20)) / 2), (int)PS(TD_W - 72 - (mode == 2 ? 44 : 0)), (int)PS(mode == 2 ? 27 : 20), g_td, nullptr, g_inst, nullptr);
    SendMessageW(g_tdEd, WM_SETFONT, (WPARAM)g_tdFont, TRUE);
    SendMessageW(g_tdEd, EM_LIMITTEXT, limit, 0);
    if (cue) SendMessageW(g_tdEd, EM_SETCUEBANNER, TRUE, (LPARAM)T(cue));
    SendMessageW(g_tdEd, EM_SETSEL, 0, -1);
    SetWindowSubclass(g_tdEd, tdEditProc, 3, 0);
    edMenu(g_tdEd);
    if (mode == 2 && g_tdEmoAttach) g_tdEmoAttach(g_tdEd);  // цветные смайлики в поле
    g_tdDone = false;
    if (owner) EnableWindow(owner, FALSE);
    waIn(g_td);
    ShowWindow(g_td, SW_SHOWNORMAL);
    SetForegroundWindow(g_td);
    SetFocus(g_tdEd);
    MSG m;
    while (!g_tdDone && GetMessageW(&m, nullptr, 0, 0) > 0) {
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    if (owner) { EnableWindow(owner, TRUE); SetForegroundWindow(owner); }
    if (out) *out = g_tdResult;
    return g_tdOk;
}
static void showPasteStyle(HWND owner) {
    textDialog(owner, 0, L"Вставить код стиля",
               L"Вставьте код, который вам прислали (Ctrl+V), и нажмите \"Применить\". Окно останется открытым - можно попробовать другой код.",
               L"ARCSYNC1:...", nullptr, 12000, nullptr);
}

// --- свои стили: до 10 штук, со своими названиями (хранятся в config.ini, раздел [mystyles]) ---
static const int MS_MAX = 10, MS_W = 520;
struct MyStyle { std::wstring name, code; };
static std::vector<MyStyle> g_my;
static HWND g_ms;
static bool g_msDone = false;
static int g_msHover = 0, g_msArm = -1;  // g_msArm - строка, где ждем второго нажатия "удалить"
static ULONGLONG g_msArmAt = 0;
static std::wstring g_msStatus;
static bool g_msStatusBad = false;
static int msH() { return 150 + MS_MAX * 44 + 76 + 34; }  // + место под строку состояния над кнопками
static void myStylesLoad() {
    g_my.clear();
    for (int i = 0; i < MS_MAX; ++i) {
        wchar_t k[16], n[64];
        static wchar_t c[12000];
        swprintf(k, 16, L"n%d", i);
        GetPrivateProfileStringW(L"mystyles", k, L"", n, 64, g_cfgPath);
        swprintf(k, 16, L"c%d", i);
        GetPrivateProfileStringW(L"mystyles", k, L"", c, 12000, g_cfgPath);
        if (n[0] && c[0]) g_my.push_back({n, c});
    }
}
static void myStylesSave() {
    WritePrivateProfileStringW(L"mystyles", nullptr, nullptr, g_cfgPath);  // раздел целиком заново
    for (size_t i = 0; i < g_my.size() && i < (size_t)MS_MAX; ++i) {
        wchar_t k[16];
        swprintf(k, 16, L"n%d", (int)i);
        WritePrivateProfileStringW(L"mystyles", k, g_my[i].name.c_str(), g_cfgPath);
        swprintf(k, 16, L"c%d", (int)i);
        WritePrivateProfileStringW(L"mystyles", k, g_my[i].code.c_str(), g_cfgPath);
    }
}
// части строки: 0 - вся строка, 1 - "Применить", 2 - переименовать, 3 - удалить
static RectF msRect(int i, int part) {
    REAL y = PS(150 + i * 44);
    RectF row(PS(24), y, PS(MS_W - 48), PS(38));
    if (part == 3) return RectF(row.GetRight() - PS(38), y, PS(38), PS(38));
    if (part == 2) return RectF(row.GetRight() - PS(38 + 6 + 38), y, PS(38), PS(38));
    if (part == 1) return RectF(row.GetRight() - PS(38 + 6 + 38 + 6 + 110), y, PS(110), PS(38));
    return row;
}
enum { MB_SAVE = 100, MB_CLOSE, MB_X };
static RectF msBtn(int b) {
    int H = msH();
    return b == MB_SAVE ? RectF(PS(MS_W - 24 - 230), PS(H - 24 - 38), PS(230), PS(38))
                        : RectF(PS(MS_W - 24 - 230 - 12 - 120), PS(H - 24 - 38), PS(120), PS(38));
}
static int msHit(REAL x, REAL y) {
    if (msBtn(MB_SAVE).Contains(x, y)) return MB_SAVE;
    if (msBtn(MB_CLOSE).Contains(x, y)) return MB_CLOSE;
    if (dlgCloseRect(MS_W).Contains(x, y)) return MB_X;
    for (int i = 0; i < (int)g_my.size(); ++i)
        for (int p = 1; p <= 3; ++p)
            if (msRect(i, p).Contains(x, y)) return (i + 1) * 10 + p;
    return 0;
}
static void msSet(const std::wstring& s, bool bad) { g_msStatus = s; g_msStatusBad = bad; if (g_ms) InvalidateRect(g_ms, nullptr, FALSE); }
static void msClick(int h) {
    if (h == MB_CLOSE || h == MB_X) { g_msDone = true; waClose(g_ms); return; }
    if (h == MB_SAVE) {
        if ((int)g_my.size() >= MS_MAX) { msSet(T(L"Сохранено уже 10 стилей - удалите ненужный"), true); return; }
        wchar_t def[64];
        swprintf(def, 64, T(L"Мой стиль %d"), (int)g_my.size() + 1);
        std::wstring name;
        if (!textDialog(g_ms, 1, L"Название стиля", L"Как назвать текущее оформление? Его можно будет применить в один клик.", nullptr, def, 30, &name))
            return;
        static wchar_t code[12000];
        styleToCode(code, 12000);
        g_my.push_back({name, code});
        myStylesSave();
        msSet(std::wstring(T(L"Сохранено: ")) + name, false);
        return;
    }
    int i = h / 10 - 1, p = h % 10;
    if (i < 0 || i >= (int)g_my.size()) return;
    if (p == 1) {
        if (styleFromCode(g_my[i].code.c_str())) {
            syncHsvFrom(lookColor(g_selEl).GetValue());
            refreshControls();
            lookChanged(true);
            msSet(std::wstring(T(L"Применен стиль: ")) + g_my[i].name + T(L". Чтобы оставить его, нажмите \"Сохранить\" в настройках"), false);
        } else msSet(T(L"Не удалось прочитать этот стиль"), true);
    } else if (p == 2) {
        std::wstring name;
        if (textDialog(g_ms, 1, L"Переименовать стиль", L"Новое название стиля.", nullptr, g_my[i].name.c_str(), 30, &name)) {
            g_my[i].name = name;
            myStylesSave();
            msSet(T(L"Название изменено"), false);
        }
    } else if (p == 3) {
        if (g_msArm == i && GetTickCount64() - g_msArmAt < 4000) {
            std::wstring n = g_my[i].name;
            g_my.erase(g_my.begin() + i);
            myStylesSave();
            g_msArm = -1;
            msSet(std::wstring(T(L"Удален стиль: ")) + n, false);
        } else {
            g_msArm = i;
            g_msArmAt = GetTickCount64();
            msSet(std::wstring(T(L"Нажмите еще раз, чтобы удалить: ")) + g_my[i].name, true);
        }
    }
    if (g_ms) InvalidateRect(g_ms, nullptr, FALSE);
}
static LRESULT CALLBACK msProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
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
            if (P.dark) drawAuroraBg(g, rc.right, rc.bottom); else drawAppBg(g, rc.right, rc.bottom, P);
            Font fh(g_ffSemi, PS(19), g_semiStyle, UnitPixel), fb(g_ffUI, PS(13.5f), FontStyleRegular, UnitPixel),
                fn(g_ffSemi, PS(14), g_semiStyle, UnitPixel), fbtn(g_ffSemi, PS(13), g_semiStyle, UnitPixel),
                fe(g_ffUI, PS(12.5f), FontStyleRegular, UnitPixel);
            int H = msH();
            dlgChrome(g, P, MS_W, H, true, g_msHover == MB_X);
            drawLogo(g, PS(24), PS(22), PS(36));
            drawTextIn(g, T(L"Мои стили"), &fh, P.text, RectF(PS(72), PS(20), PS(360), PS(26)));
            wchar_t cnt[64];
            swprintf(cnt, 64, T(L"Сохранено %d из %d"), (int)g_my.size(), MS_MAX);
            drawTextIn(g, cnt, &fb, P.muted, RectF(PS(72), PS(46), PS(360), PS(20)));
            drawTextWrap(g, T(L"Сохраните текущее оформление под своим названием и переключайтесь между стилями в один клик."), &fb,
                         P.muted, RectF(PS(24), PS(84), PS(MS_W - 48), PS(44)));
            if (g_my.empty())
                drawTextWrap(g, T(L"Пока нет своих стилей. Настройте оформление и нажмите \"Сохранить текущий стиль\"."), &fb,
                             withA(P.muted, 200), RectF(PS(24), PS(160), PS(MS_W - 48), PS(44)));
            for (int i = 0; i < (int)g_my.size(); ++i) {
                RectF row = msRect(i, 0);
                if (P.dark) glassPane(g, row, PS(9), 14); else glassCard(g, P, row, PS(9), 220);
                drawTextFit(g, g_my[i].name.c_str(), &fn, P.text, RectF(row.X + PS(14), row.Y, msRect(i, 1).X - row.X - PS(22), row.Height), 0);
                RectF ba = msRect(i, 1), br = msRect(i, 2), bd = msRect(i, 3);
                premiumBtn(g, P, ba, PS(8), 1, g_msHover == (i + 1) * 10 + 1 ? 1.0f : 0.0f);
                drawTextIn(g, T(L"Применить"), &fbtn, CARBON_TEXT, ba, 1);
                premiumBtn(g, P, br, PS(8), 0, g_msHover == (i + 1) * 10 + 2 ? 1.0f : 0.0f);
                bool armed = g_msArm == i && GetTickCount64() - g_msArmAt < 4000;
                premiumBtn(g, P, bd, PS(8), armed ? 2 : 0, g_msHover == (i + 1) * 10 + 3 || armed ? 1.0f : 0.0f);
                // карандаш и крестик линиями
                Pen pn(CARBON_TEXT, PS(1.6f));
                pn.SetStartCap(LineCapRound);
                pn.SetEndCap(LineCapRound);
                REAL cx = br.X + br.Width / 2, cy = br.Y + br.Height / 2;
                g.DrawLine(&pn, cx - PS(5), cy + PS(5), cx + PS(4), cy - PS(4));
                g.DrawLine(&pn, cx - PS(5), cy + PS(5), cx - PS(5.5f), cy + PS(1.5f));
                g.DrawLine(&pn, cx - PS(5), cy + PS(5), cx - PS(1.5f), cy + PS(5.5f));
                cx = bd.X + bd.Width / 2;
                g.DrawLine(&pn, cx - PS(4.5f), cy - PS(4.5f), cx + PS(4.5f), cy + PS(4.5f));
                g.DrawLine(&pn, cx - PS(4.5f), cy + PS(4.5f), cx + PS(4.5f), cy - PS(4.5f));
            }
            if (!g_msStatus.empty()) {  // состояние - плашкой во всю ширину над кнопками: стекло, цветная обводка, мелкий шрифт
                Font fst(g_ffUI, PS(12.5f), FontStyleRegular, UnitPixel);
                Color sc = g_msStatusBad ? P.warn : P.go;
                REAL ph = PS(34);
                RectF pill(PS(24), PS(msH() - 24 - 38 - 12) - ph, PS(MS_W - 48), ph);
                glassCard(g, P, pill, PS(10), P.dark ? 120 : 200);
                fillRound(g, withA(sc, P.dark ? 22 : 16), pill, PS(10));
                strokeRound(g, withA(sc, 140), 1.0f, pill, PS(10));
                fillCircle(g, sc, pill.X + PS(16), pill.Y + ph / 2, PS(3.5f));
                drawTextFit(g, g_msStatus.c_str(), &fst, withA(sc, 235), RectF(pill.X + PS(28), pill.Y, pill.Width - PS(40), pill.Height), 0);
            }
            bool full = (int)g_my.size() >= MS_MAX;
            RectF bs = msBtn(MB_SAVE), bc = msBtn(MB_CLOSE);
            premiumBtn(g, P, bc, PS(9), 0, g_msHover == MB_CLOSE ? 1.0f : 0.0f);
            drawTextIn(g, T(L"Закрыть"), &fbtn, CARBON_TEXT, bc, 1);
            premiumBtn(g, P, bs, PS(9), full ? 5 : 3, !full && g_msHover == MB_SAVE ? 1.0f : 0.0f);
            drawTextIn(g, T(L"Сохранить текущий стиль"), &fbtn, carbonText(full ? 5 : 3), bs, 1);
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
        int h = msHit((short)LOWORD(lp), (short)HIWORD(lp));
        if (h != g_msHover) { g_msHover = h; InvalidateRect(w, nullptr, FALSE); }
        if (h) { TRACKMOUSEEVENT t = {sizeof(t), TME_LEAVE, w, 0}; TrackMouseEvent(&t); }
        SetCursor(LoadCursorW(nullptr, h ? IDC_HAND : IDC_ARROW));
        return 0;
    }
    case WM_MOUSELEAVE:
        if (g_msHover) { g_msHover = 0; InvalidateRect(w, nullptr, FALSE); }
        return 0;
    case WM_LBUTTONDOWN: {
        int h = msHit((short)LOWORD(lp), (short)HIWORD(lp));
        if (h) msClick(h);
        else { ReleaseCapture(); SendMessageW(w, WM_NCLBUTTONDOWN, HTCAPTION, 0); }
        return 0;
    }
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE) { g_msDone = true; waClose(w); }
        return 0;
    case WM_CLOSE: g_msDone = true; waClose(w); return 0;
    case WM_DESTROY: g_ms = nullptr; g_msDone = true; return 0;
    }
    return DefWindowProcW(w, msg, wp, lp);
}
static void showMyStyles(HWND owner) {
    if (g_ms) { SetForegroundWindow(g_ms); return; }
    static bool reg = false;
    if (!reg) {
        WNDCLASSEXW wc = {};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = msProc;
        wc.hInstance = g_inst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hIcon = g_iconBig;
        wc.hIconSm = g_iconSmall;
        wc.style = CS_DROPSHADOW;
        wc.lpszClassName = L"LockstepMyStyles_horr1zzon";
        RegisterClassExW(&wc);
        reg = true;
    }
    HDC sdc = GetDC(nullptr);
    g_profDpi = GetDeviceCaps(sdc, LOGPIXELSY);
    ReleaseDC(nullptr, sdc);
    myStylesLoad();
    g_msStatus.clear();
    g_msArm = -1;
    g_msHover = 0;
    const Pal& P = pal();
    RECT orc;
    GetWindowRect(owner ? owner : GetDesktopWindow(), &orc);
    int ww = (int)PS(MS_W), wh = (int)PS(msH());
    RECT wa;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    int x = (orc.left + orc.right - ww) / 2, y = max((int)wa.top, (int)(orc.top + orc.bottom - wh) / 2);
    g_ms = CreateWindowExW(0, L"LockstepMyStyles_horr1zzon", T(L"Мои стили"), WS_POPUP, x, y, ww, wh, owner, nullptr, g_inst,
                           nullptr);
    if (!g_ms) return;
    dlgFrame(g_ms, P);
    g_msDone = false;
    if (owner) EnableWindow(owner, FALSE);
    waIn(g_ms);
    ShowWindow(g_ms, SW_SHOWNORMAL);
    SetForegroundWindow(g_ms);
    SetFocus(g_ms);
    MSG m;
    while (!g_msDone && GetMessageW(&m, nullptr, 0, 0) > 0) {
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    if (owner) { EnableWindow(owner, TRUE); SetForegroundWindow(owner); }
}

// --- окно сообщения в стиле приложения (вместо стандартного MessageBox) ---
// kind: 0 - успех (зеленая галочка), 1 - информация, 2 - предупреждение
static HWND g_mb;
static bool g_mbDone = false;
static int g_mbHover = 0, g_mbKind = 0, g_mbAlpha = 0;
// знак логотипа без плашки (ресурс 15), растворяется книзу - для окна "Обращение зарегистрировано" (вид 5)
static Bitmap* markSrc() {
    static Bitmap* src = nullptr;
    if (!src) {
        HRSRC r = FindResourceW(g_inst, MAKEINTRESOURCEW(15), (LPCWSTR)RT_RCDATA);
        HGLOBAL gl = r ? LoadResource(g_inst, r) : nullptr;
        if (!gl) return nullptr;
        IStream* st = SHCreateMemStream((const BYTE*)LockResource(gl), SizeofResource(g_inst, r));
        if (!st) return nullptr;
        Bitmap* b = Bitmap::FromStream(st);
        st->Release();
        if (!b || b->GetLastStatus() != Ok) { delete b; return nullptr; }
        src = new Bitmap(b->GetWidth(), b->GetHeight(), PixelFormat32bppPARGB);
        { Graphics g(src); g.DrawImage(b, 0, 0, (INT)b->GetWidth(), (INT)b->GetHeight()); }
        delete b;
    }
    return src;
}
// знак без подложки, с кэшем под нужный размер (боковое меню настроек)
static void drawMark(Graphics& g, REAL x, REAL y, REAL size) {
    static Bitmap* cache = nullptr;
    static int cs = 0;
    int n = (int)(size + 0.5f);
    Bitmap* src = markSrc();
    if (!src || n < 2) return;
    if (!cache || cs != n) {
        delete cache;
        cache = new Bitmap(n, n, PixelFormat32bppPARGB);
        Graphics cg(cache);
        cg.SetInterpolationMode(InterpolationModeHighQualityBicubic);
        cg.SetPixelOffsetMode(PixelOffsetModeHalf);
        cg.DrawImage(src, RectF(0, 0, (REAL)n, (REAL)n));
        cs = n;
    }
    g.DrawImage(cache, (INT)(x + 0.5f), (INT)(y + 0.5f), n, n);
}
static Bitmap* markFaded(int size) {
    static Bitmap* cache = nullptr;
    static int cacheSize = 0;
    Bitmap* src = markSrc();
    if (!src) return nullptr;
    if (cache && cacheSize == size) return cache;
    delete cache;
    cache = new Bitmap(size, size, PixelFormat32bppPARGB);
    {
        Graphics g(cache);
        g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
        g.SetPixelOffsetMode(PixelOffsetModeHalf);
        g.DrawImage(src, RectF(0, 0, (REAL)size, (REAL)size));
    }
    BitmapData bd;
    Rect rr(0, 0, size, size);
    if (cache->LockBits(&rr, ImageLockModeRead | ImageLockModeWrite, PixelFormat32bppPARGB, &bd) == Ok) {
        for (int y = 0; y < size; ++y) {
            REAL k = (REAL)y / size, f = k < 0.38f ? 1.0f : powf(max(0.0f, 1 - (k - 0.38f) / 0.5f), 1.2f);
            BYTE* row = (BYTE*)bd.Scan0 + y * bd.Stride;
            for (int x = 0; x < size * 4; ++x) row[x] = (BYTE)(row[x] * f);  // premultiplied - умножаем все каналы
        }
        cache->UnlockBits(&bd);
    }
    cacheSize = size;
    return cache;
}
static const wchar_t *g_mbTitle, *g_mbText;
static REAL g_mbW = 420, g_mbTextH = 20;
static RectF mbBtn() {
    RECT rc;
    GetClientRect(g_mb, &rc);
    if (g_mbKind == 5) return RectF((REAL)rc.right / 2 - PS(70), (REAL)rc.bottom - PS(22) - PS(38), PS(140), PS(38));  // по центру
    return RectF((REAL)rc.right - PS(24) - PS(120), (REAL)rc.bottom - PS(22) - PS(38), PS(120), PS(38));
}
static void mbClose() {
    g_mbDone = true;
    if (g_mb) DestroyWindow(g_mb);
}
static LRESULT CALLBACK mbProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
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
            { RECT crc; GetClientRect(w, &crc); if (P.dark) drawAuroraBg(g, crc.right, crc.bottom); else drawAppBg(g, crc.right, crc.bottom, P); }
            // тонкая рамка и акцентная полоска сверху
            Pen bp(P.border, 1.0f);
            g.DrawRectangle(&bp, 0.5f, 0.5f, (REAL)rc.right - 1.0f, (REAL)rc.bottom - 1.0f);
            Color kc = g_mbKind == 0 ? P.go : g_mbKind == 2 ? P.warn : g_mbKind == 3 ? P.bad : P.accent;
            {
                LinearGradientBrush lb(PointF(0, 0), PointF((REAL)rc.right, 0), withA(kc, 0), withA(kc, 0));
                Color cols[3] = {withA(kc, 0), withA(kc, 230), withA(kc, 0)};
                REAL pos[3] = {0.0f, 0.5f, 1.0f};
                lb.SetInterpolationColors(cols, pos, 3);
                g.FillRectangle(&lb, 0.0f, 0.0f, (REAL)rc.right, PS(2.5f));
            }
            Font fh(g_ffSemi, PS(17), g_semiStyle, UnitPixel), fb(g_ffUI, PS(14), FontStyleRegular, UnitPixel),
                fbtn(g_ffSemi, PS(13.5f), g_semiStyle, UnitPixel), fi(g_ffSemi, PS(20), g_semiStyle, UnitPixel);
            if (g_mbKind == 5) {  // фирменное окно: свечение сверху, знак растворяется к заголовку, все по центру
                REAL W = (REAL)rc.right;
                {
                    GraphicsPath gp;
                    gp.AddEllipse(RectF(W / 2 - PS(190), -PS(130), PS(380), PS(270)));
                    PathGradientBrush pb(&gp);
                    pb.SetCenterColor(withA(P.accent, P.dark ? 78 : 50));
                    Color e0 = withA(P.accent, 0);
                    int one = 1;
                    pb.SetSurroundColors(&e0, &one);
                    g.FillPath(&pb, &gp);
                }
                int ms = (int)PS(110);
                if (Bitmap* mk = markFaded(ms)) g.DrawImage(mk, (INT)(W / 2 - ms / 2), (INT)PS(12), ms, ms);
                Font ft5(g_ffSemi, PS(18), g_semiStyle, UnitPixel);
                drawTextIn(g, g_mbTitle, &ft5, P.text, RectF(PS(24), PS(126), W - PS(48), PS(26)), 1);
                {
                    StringFormat sf;
                    sf.SetAlignment(StringAlignmentCenter);
                    SolidBrush tb(withA(P.text, 210));
                    g.DrawString(g_mbText, -1, &fb, RectF(PS(28), PS(162), W - PS(56), g_mbTextH + PS(6)), &sf, &tb);
                }
                RectF bv = mbBtn();
                premiumBtn(g, P, bv, PS(9), 1, g_mbHover ? 1.0f : 0.0f);
                drawTextIn(g, T(L"Закрыть"), &fbtn, CARBON_TEXT, bv, 1);
            } else {
            // значок: кружок с галочкой / i / !
            REAL d = PS(44), ix = PS(24), iy = PS(26);
            SolidBrush cb(withA(kc, 38));
            g.FillEllipse(&cb, ix, iy, d, d);
            Pen ring(withA(kc, 150), PS(1.5f));
            g.DrawEllipse(&ring, ix + PS(0.75f), iy + PS(0.75f), d - PS(1.5f), d - PS(1.5f));
            if (g_mbKind == 0) {
                Pen ck(kc, PS(3));
                ck.SetStartCap(LineCapRound);
                ck.SetEndCap(LineCapRound);
                ck.SetLineJoin(LineJoinRound);
                PointF pts[3] = {PointF(ix + d * 0.29f, iy + d * 0.52f), PointF(ix + d * 0.44f, iy + d * 0.66f), PointF(ix + d * 0.71f, iy + d * 0.37f)};
                g.DrawLines(&ck, pts, 3);
            } else if (g_mbKind == 3) {
                Pen xp(kc, PS(3));
                xp.SetStartCap(LineCapRound);
                xp.SetEndCap(LineCapRound);
                REAL c = d * 0.17f, cx = ix + d / 2, cy = iy + d / 2;
                g.DrawLine(&xp, cx - c, cy - c, cx + c, cy + c);
                g.DrawLine(&xp, cx - c, cy + c, cx + c, cy - c);
            } else {
                drawTextIn(g, g_mbKind == 2 ? L"!" : L"i", &fi, kc, RectF(ix, iy, d, d), 1);
            }
            REAL tx = PS(84);
            drawTextIn(g, g_mbTitle, &fh, P.text, RectF(tx, PS(24), PS(g_mbW) - tx - PS(24), PS(24)));
            drawTextWrap(g, g_mbText, &fb, withA(P.text, 210), RectF(tx, PS(52), PS(g_mbW) - tx - PS(24), g_mbTextH + PS(4)));
            RectF bv = mbBtn();
            premiumBtn(g, P, bv, PS(9), 1, g_mbHover ? 1.0f : 0.0f);
            drawTextIn(g, T(L"Понятно"), &fbtn, CARBON_TEXT, bv, 1);
            }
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
        g_mbAlpha = min(255, g_mbAlpha + 40);
        SetLayeredWindowAttributes(w, 0, (BYTE)g_mbAlpha, LWA_ALPHA);
        if (g_mbAlpha >= 255) KillTimer(w, 1);
        return 0;
    case WM_MOUSEMOVE: {
        int h = mbBtn().Contains((REAL)(short)LOWORD(lp), (REAL)(short)HIWORD(lp)) ? 1 : 0;
        if (h != g_mbHover) {
            g_mbHover = h;
            InvalidateRect(w, nullptr, FALSE);
        }
        SetCursor(LoadCursorW(nullptr, h ? IDC_HAND : IDC_ARROW));
        return 0;
    }
    case WM_LBUTTONDOWN:
        if (mbBtn().Contains((REAL)(short)LOWORD(lp), (REAL)(short)HIWORD(lp))) mbClose();
        else { ReleaseCapture(); SendMessageW(w, WM_NCLBUTTONDOWN, HTCAPTION, 0); }
        return 0;
    case WM_KEYDOWN:
        if (wp == VK_RETURN || wp == VK_ESCAPE || wp == VK_SPACE) mbClose();
        return 0;
    case WM_CLOSE: mbClose(); return 0;
    case WM_DESTROY: g_mb = nullptr; g_mbDone = true; return 0;
    }
    return DefWindowProcW(w, msg, wp, lp);
}
static void appMessage(HWND owner, const wchar_t* title, const wchar_t* text, int kind) {
    if (g_mb) DestroyWindow(g_mb);
    static bool reg = false;
    if (!reg) {
        WNDCLASSEXW wc = {};
        wc.cbSize = sizeof(wc);
        wc.style = CS_DROPSHADOW;
        wc.lpfnWndProc = mbProc;
        wc.hInstance = g_inst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hIcon = g_iconBig;
        wc.hIconSm = g_iconSmall;
        wc.lpszClassName = L"ArcSyncMessage_horr1zzon";
        RegisterClassExW(&wc);
        reg = true;
    }
    HDC sdc = GetDC(nullptr);
    g_profDpi = GetDeviceCaps(sdc, LOGPIXELSY);
    g_mbTitle = title;
    g_mbText = T(text);
    g_mbKind = kind;
    g_mbW = kind == 5 ? 500 : 420;
    {
        Graphics g(sdc);
        Font fb(g_ffUI, PS(14), FontStyleRegular, UnitPixel);
        RectF lay(0, 0, kind == 5 ? PS(g_mbW) - PS(56) : PS(g_mbW) - PS(84) - PS(24), 2000), out;
        StringFormat sf;
        g.MeasureString(g_mbText, -1, &fb, lay, &sf, &out);
        g_mbTextH = out.Height;
    }
    ReleaseDC(nullptr, sdc);
    REAL contentB = kind == 5 ? PS(162) + g_mbTextH + PS(4) : max(PS(52) + g_mbTextH, PS(26) + PS(44));
    int ww = (int)PS(g_mbW), wh = (int)(contentB + PS(kind == 5 ? 26 : 22) + PS(38) + PS(22));
    RECT wa;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    int x = wa.left + (wa.right - wa.left - ww) / 2, y = wa.top + (wa.bottom - wa.top - wh) / 2;
    if (owner && IsWindowVisible(owner)) {  // по центру окна-владельца
        RECT orc;
        GetWindowRect(owner, &orc);
        x = (orc.left + orc.right - ww) / 2;
        y = (orc.top + orc.bottom - wh) / 2;
    }
    g_mb = CreateWindowExW(WS_EX_TOPMOST | WS_EX_LAYERED, L"ArcSyncMessage_horr1zzon", title, WS_POPUP, x, y, ww, wh, owner, nullptr,
                           g_inst, nullptr);
    if (!g_mb) return;
    const Pal& P = pal();
    int corner = 2;
    DwmSetWindowAttribute(g_mb, 33, &corner, sizeof(corner));
    COLORREF brd = RGB(P.border.GetR(), P.border.GetG(), P.border.GetB());
    DwmSetWindowAttribute(g_mb, 34, &brd, sizeof(brd));
    g_mbAlpha = 0;
    SetLayeredWindowAttributes(g_mb, 0, 0, LWA_ALPHA);
    SetTimer(g_mb, 1, 15, nullptr);
    g_mbHover = 0;
    g_mbDone = false;
    if (owner) EnableWindow(owner, FALSE);
    ShowWindow(g_mb, SW_SHOWNORMAL);
    SetForegroundWindow(g_mb);
    SetFocus(g_mb);
    // без звука: системный "дзинь" убран; окно появляется плавно
    MSG m;
    while (!g_mbDone && GetMessageW(&m, nullptr, 0, 0) > 0) {
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    if (owner) {
        EnableWindow(owner, TRUE);
        SetForegroundWindow(owner);
    }
}

