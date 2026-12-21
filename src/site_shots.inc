// Снимки для сайта: сборка с -DSITE_SHOTS, запуск "Lockstep.exe --nosplash" - рисует настоящими функциями
// программы оверлей, панель друзей, отсчёт и окно группы с примерными данными и сохраняет PNG в папку shots рядом с exe.
#ifdef SITE_SHOTS
static wchar_t g_shotDir[MAX_PATH];
static bool shotClsid(CLSID* c) {
    UINT n = 0, s = 0;
    GetImageEncodersSize(&n, &s);
    std::vector<BYTE> b(s);
    auto* p = (ImageCodecInfo*)b.data();
    GetImageEncoders(n, s, p);
    for (UINT i = 0; i < n; i++) if (!wcscmp(p[i].MimeType, L"image/png")) { *c = p[i].Clsid; return true; }
    return false;
}
static void shotSave(Bitmap& b, const wchar_t* name) {
    CLSID c; shotClsid(&c);
    wchar_t p[MAX_PATH]; swprintf(p, MAX_PATH, L"%ls\\%ls.png", g_shotDir, name);
    b.Save(p, &c, nullptr);
}
static void shotClock(double sec) {  // часы программы: нужная секунда минуты
    double now = sysNow();
    EnterCriticalSection(&g_cs);
    g_anchorTrue = floor(now / 60) * 60 + 60 + sec;
    g_anchorPerf = perfNow();
    LeaveCriticalSection(&g_cs);
}
static void shotOverlay(const wchar_t* name, int frames = 2) {
    Bitmap bmp(W, H, PixelFormat32bppPARGB);
    for (int i = 0; i < frames; i++) {  // второй кадр - после плавной смены цвета
        Graphics g(&bmp);
        paintOverlay(g);
        if (i + 1 < frames) Sleep(700);
    }
    shotSave(bmp, name);
}
static void shotHide(int e, bool hide) {
    static Look saved[E_COUNT];
    if (hide) { saved[e] = g_look[e]; Color c = lookColor(e); g_look[e].hasColor = 1; g_look[e].color = Color(0, c.GetR(), c.GetG(), c.GetB()).GetValue(); }
    else g_look[e] = saved[e];
}
static std::string shotJ(const wchar_t* k, double v) { char b[64]; snprintf(b, 64, "\"%ls\":%.3f,", k, v); return b; }
static JV shotJson(const std::wstring& s) { JV v; size_t i = 0; jParse(s, i, v); return v; }
static std::wstring shotId(int n) { wchar_t b[40]; swprintf(b, 40, L"%032d", n); return b; }

static const wchar_t* g_shotSfx = L"";
static void shotLog(const char* m) { wchar_t p[MAX_PATH]; swprintf(p, MAX_PATH, L"%ls\\log.txt", g_shotDir); FILE* f = _wfopen(p, L"ab"); if (f) { fprintf(f, "%s\n", m); fclose(f); } }
static void shotName(wchar_t* b, const wchar_t* n) { swprintf(b, 64, L"%ls%ls", n, g_shotSfx); }
static void shotOv(const wchar_t* n, double sec) {  // кадр таймера: часы ставим с запасом на плавную смену цвета
    shotClock(sec - 1.5);
    wchar_t b[64]; shotName(b, n);
    Bitmap bmp(W, H, PixelFormat32bppPARGB);
    for (int i = 0; i < 2; i++) { Graphics g(&bmp); g.Clear(Color(0, 0, 0, 0)); paintOverlay(g); if (!i) Sleep(1500); }
    shotSave(bmp, b);
}
static void shotLang(int lang) {
    static const wchar_t* sfx[] = {L"_ru", L"_en", L"_de"};
    g_shotSfx = sfx[lang];
    g_lang = cfg.lang = lang;
    makeOverlayFonts(); layout();
    wchar_t b[64];
    // фон таймера без цифр и заполнения полосы: секунда 0.0 (полоса пустая), цифры прозрачные; старт :00 и :30
    g_shotBase = true;
    for (int tg : {0, 30}) { cfg.target = tg; shotOv(tg ? L"ov_base30" : L"ov_base00", 12.5); }
    g_shotBase = false;
    if (wcsstr(GetCommandLineW(), L"--base-only")) return;
    cfg.target = 30;
    shotOv(L"ov_full_21", 21.6); shotOv(L"ov_full_27", 27.4); shotOv(L"ov_full_30", 30.3);
    {   // свой вид
        Look sv[E_COUNT]; memcpy(sv, g_look, sizeof(sv));
        auto setc = [](int e, ARGB c) { g_look[e].hasColor = 1; g_look[e].color = c; };
        setc(E_DIGITS, 0xFFF3C969); setc(E_BAR, 0xFFE0A83A); setc(E_TENTHS, 0xFFB89A5A); setc(E_BG, 0xF0181208); setc(E_TITLE, 0xFFF3E3B8);
        ++g_lookGen; makeOverlayFonts(); layout();
        shotOv(L"ov_style_gold", 14.2);
        memcpy(g_look, sv, sizeof(sv));
        setc(E_DIGITS, 0xFF7CF5E4); setc(E_BAR, 0xFF2FD3C0); setc(E_BG, 0xF0061A1C);
        ++g_lookGen; makeOverlayFonts(); layout();
        shotOv(L"ov_style_teal", 44.6);
        memcpy(g_look, sv, sizeof(sv));
        ++g_lookGen; makeOverlayFonts(); layout();
    }
    // друзья
    std::wstring fr = L"[{\"id\":\"" + shotId(2) + L"\",\"nick\":\"user_1\",\"st\":2,\"loc\":2,\"same\":1,\"rt\":14,\"hp\":78,\"ar\":64,\"an\":7,\"bd\":\"beta\"},"
                      L"{\"id\":\"" + shotId(3) + L"\",\"nick\":\"user_2\",\"st\":2,\"loc\":2,\"rt\":6},"
                      L"{\"id\":\"" + shotId(4) + L"\",\"nick\":\"user_3\",\"st\":2,\"loc\":1},"
                      L"{\"id\":\"" + shotId(6) + L"\",\"nick\":\"user_5\",\"st\":1},"
                      L"{\"id\":\"" + shotId(5) + L"\",\"nick\":\"user_4\",\"st\":0,\"seen\":300}]";
    std::vector<FrRow> rows;
    parseRows(shotJson(fr), rows);
    {
        int w = 1120; REAL k = w / 280.0f;
        ULONGLONG t0 = GetTickCount64();
        while (GetTickCount64() - t0 < 9000) { ULONGLONG n = GetTickCount64(); grpLayoutUpdate(rows, n); for (auto& r : rows) vitUpdate(r, n); Sleep(16); }
        int h = (int)(PN_TOP * k + g_pnRowsU * 22 * k + 6 * k);
        Bitmap bmp(w, h, PixelFormat32bppPARGB);
        { Graphics g(&bmp); panelPaint(g, rows, (int)rows.size(), w, h, k, false); }
        shotName(b, L"friends"); shotSave(bmp, b);
    }
    // группа
    double ms = sysNow() * 1000.0;
    auto mem = [&](int n, const wchar_t* nick, int rd, int ld, int me, int st, int loc) {
        wchar_t q[300]; swprintf(q, 300, L"{\"id\":\"%ls\",\"nick\":\"%ls\",\"st\":%d,\"loc\":%d,\"rd\":%d,\"ld\":%d,\"me\":%d}", shotId(n).c_str(), nick, st, loc, rd, ld, me); return std::wstring(q); };
    auto msg = [&](int id, int n, const wchar_t* nick, const wchar_t* txt, double ago, const std::wstring& react) {
        wchar_t q[700]; swprintf(q, 700, L"{\"id\":%d,\"at\":%.0f,\"from\":\"%ls\",\"nick\":\"%ls\",\"txt\":\"%ls\"%ls}", id, ms - ago, shotId(n).c_str(), nick, txt, react.c_str()); return std::wstring(q); };
    std::wstring r2 = L",\"react\":{\"\U0001F44D\":[\"" + shotId(1) + L"\",\"" + shotId(3) + L"\"]}";
    static const wchar_t* TX[3][6] = {
        {L"Вечерний рейд", L"Собираемся, через пару минут заходим 🔥", L"Я готов, жду в Сперанце", L"Пять минут, докупаю патроны", L"Как все будут готовы, ставлю отсчёт на 10", L"Иду"},
        {L"Evening raid", L"Gathering up, we queue in a couple of minutes 🔥", L"Ready, waiting in Speranza", L"Five minutes, buying ammo", L"Once everyone is ready I'll set a 10 s countdown", L"Coming"},
        {L"Abendraid", L"Wir sammeln uns, in ein paar Minuten geht's los 🔥", L"Bin bereit, warte in Speranza", L"Fünf Minuten, kaufe noch Munition", L"Wenn alle bereit sind, stelle ich 10 s Countdown ein", L"Komme"}};
    wchar_t head[500];
    swprintf(head, 500, L"{\"grp\":{\"id\":\"g%d\",\"ver\":1,\"name\":\"%ls\",\"lead\":\"%ls\",\"me\":\"%ls\",\"code\":\"K7M2QX\",\"inv\":1,\"chat\":1,\"ready\":1,\"max\":4,\"cd\":10,\"cdAt\":0,\"viewAt\":0,\"view\":0,\"rc\":0,\"now\":%.0f,",
             lang + 1, TX[lang][0], shotId(1).c_str(), shotId(1).c_str(), ms);
    std::wstring js = head;
    js += L"\"mem\":[" + mem(1, L"horr1zzon", 1, 1, 1, 2, 1) + L"," + mem(2, L"user_1", 1, 0, 0, 2, 1) + L"," + mem(3, L"user_2", 1, 0, 0, 2, 1) + L"," + mem(4, L"user_3", 0, 0, 0, 1, 0) + L"],";
    js += L"\"msgs\":[" + msg(1, 1, L"horr1zzon", TX[lang][1], 240000, L"") + L"," + msg(2, 2, L"user_1", TX[lang][2], 180000, L"") + L"," +
          msg(3, 3, L"user_2", TX[lang][3], 150000, r2) + L"," + msg(4, 1, L"horr1zzon", TX[lang][4], 60000, L"") + L"," + msg(5, 4, L"user_3", TX[lang][5], 20000, L"") + L"]}}";
    std::vector<std::wstring> notes; int nm = 0;
    accLock(); grpParse(shotJson(js), notes, nm); accUnlock();
    InterlockedExchange(&g_grpIn, 1);
    g_cdShow = true;
    auto cdShot = [&](const wchar_t* n, double left) {
        shotClock(12.0);
        accLock(); g_grp.cdAt = left < 0 ? 0 : clockNow() * 1000.0 - (10000 - left * 1000) + 1500; accUnlock();
        shotOv(n, 13.5);
    };
    cdShot(L"ov_countdown", 7.6); cdShot(L"ov_countdown_warn", 3.4); cdShot(L"ov_countdown_idle", -1);
    cfg.compact = true; layout();  // компактный вид с отсчётом (12.12)
    cdShot(L"ov_countdown_compact", 7.6); cdShot(L"ov_countdown_compact_warn", 3.4); cdShot(L"ov_countdown_compact_idle", -1);
    cfg.compact = false; layout();
    g_cdShow = false;
    if (g_gw) { DestroyWindow(g_gw); g_gw = nullptr; }
    SetCursorPos(2500, 1550);
    shotLog("grpShow"); grpShow(); shotLog("shown");
    ULONGLONG t0 = GetTickCount64();
    MSG m;
    while (GetTickCount64() - t0 < 2500) { while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); } Sleep(15); }
    shotLog("pumped");
    if (g_gw) {
        SetWindowPos(g_gw, HWND_TOP, 40, 40, 0, 0, SWP_NOSIZE);
        InvalidateRect(g_gw, nullptr, TRUE); UpdateWindow(g_gw);
        t0 = GetTickCount64();
        while (GetTickCount64() - t0 < 600) { while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); } Sleep(15); }
        RECT wr; GetWindowRect(g_gw, &wr);
        int w = wr.right - wr.left, h = wr.bottom - wr.top;
        HDC sdc = GetDC(nullptr), mdc = CreateCompatibleDC(sdc);
        HBITMAP hb = CreateCompatibleBitmap(sdc, w, h);
        HGDIOBJ o = SelectObject(mdc, hb);
        BitBlt(mdc, 0, 0, w, h, sdc, wr.left, wr.top, SRCCOPY);
        SelectObject(mdc, o);
        { Bitmap bb(hb, nullptr); shotName(b, L"group"); shotSave(bb, b); }
        DeleteObject(hb); DeleteDC(mdc); ReleaseDC(nullptr, sdc);
    }
}


// окно чата с другом и точка на закреплённом оверлее
static void shotDm() {
    std::wstring fr = L"[{\"id\":\"" + shotId(2) + L"\",\"nick\":\"user_1\",\"st\":2,\"loc\":1,\"bd\":\"beta\"}]";
    accLock(); parseRows(shotJson(fr), g_fr); accUnlock();
    dmOpen(shotId(2), L"user_1");
    MSG m; ULONGLONG t0 = GetTickCount64();
    while (GetTickCount64() - t0 < 1500) { while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); } Sleep(15); }
    double now = sysNow() * 1000.0;
    auto mk = [&](long long id, double ago, bool me, const wchar_t* t, int k = 0, const wchar_t* gn = L"", int gs = 0) { DMsg d; d.id = id; d.at = now - ago; d.me = me; d.txt = t; d.k = k; d.gn = gn; d.g = gs; return d; };
    static const wchar_t* TX[3][6] = {
        {L"Вечером будешь?", L"Да, после девяти", L"Звал тебя в группу, пока ты был в рейде", L"Видел, сейчас зайду", L"Вечерний рейд", L"Ок, жду"},
        {L"Playing tonight?", L"Yes, after nine", L"Invited you to the group while you were in a raid", L"Saw it, joining now", L"Evening raid", L"Ok, waiting"},
        {L"Spielst du heute Abend?", L"Ja, nach neun", L"Habe dich in die Gruppe eingeladen, als du im Raid warst", L"Gesehen, komme gleich", L"Abendraid", L"Ok, warte"}};
    int l = g_lang;
    accLock();
    g_dmMsgs = {mk(1, 26 * 3600000.0, false, TX[l][0]), mk(2, 26 * 3600000.0 - 60000, true, TX[l][1]),
                mk(3, 25 * 60000.0, false, L"", 1, TX[l][4], 1), mk(4, 24 * 60000.0, false, TX[l][2]),
                mk(5, 2 * 60000.0, true, TX[l][3]), mk(6, 90000.0, false, TX[l][5])};
    g_dmLoading = false; g_dmMore = false;
    accUnlock();
    g_dToast.clear();
    SetCursorPos(2500, 1550);
    if (g_dw) {
        SetWindowPos(g_dw, HWND_TOP, 40, 40, 0, 0, SWP_NOSIZE);
        InvalidateRect(g_dw, nullptr, TRUE); UpdateWindow(g_dw);
        t0 = GetTickCount64();
        while (GetTickCount64() - t0 < 1500) { while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); } Sleep(15); }
        g_dToast.clear(); InvalidateRect(g_dw, nullptr, TRUE); UpdateWindow(g_dw); Sleep(300);
        RECT wr; GetWindowRect(g_dw, &wr);
        int w = wr.right - wr.left, h = wr.bottom - wr.top;
        HDC sdc = GetDC(nullptr), mdc = CreateCompatibleDC(sdc);
        HBITMAP hb = CreateCompatibleBitmap(sdc, w, h);
        HGDIOBJ o = SelectObject(mdc, hb);
        BitBlt(mdc, 0, 0, w, h, sdc, wr.left, wr.top, SRCCOPY);
        SelectObject(mdc, o);
        wchar_t b[64]; shotName(b, L"dm"); { Bitmap bb(hb, nullptr); shotSave(bb, b); }
        DeleteObject(hb); DeleteDC(mdc); ReleaseDC(nullptr, sdc);
        DestroyWindow(g_dw);
    }
    // точка на закреплённом оверлее: непрочитанное и приглашение
    InterlockedExchange(&g_notifN, 2); InterlockedExchange(&g_dmInv, 1); g_notifT0 = 0;
    cfg.target = 30;
    shotOv(L"ov_dot", 21.6);
    InterlockedExchange(&g_dmInv, 0);
    shotOv(L"ov_dot_red", 21.6);
    InterlockedExchange(&g_notifN, 0);
}

static void shotPump(int ms) { MSG m; ULONGLONG t0 = GetTickCount64(); while (GetTickCount64() - t0 < (ULONGLONG)ms) { while (GetTickCount64() - t0 < (ULONGLONG)ms && PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); } Sleep(15); } }  // снег перерисовывает окна постоянно - не застревать
static void shotWnd(HWND w, const wchar_t* name) {
    if (!w) return;
    SetWindowPos(w, HWND_TOP, 40, 40, 0, 0, SWP_NOSIZE);
    InvalidateRect(w, nullptr, TRUE); UpdateWindow(w); shotPump(500);
    InvalidateRect(w, nullptr, TRUE); UpdateWindow(w); Sleep(200);
    RECT wr; GetWindowRect(w, &wr);
    int ww = wr.right - wr.left, hh = wr.bottom - wr.top;
    HDC sdc = GetDC(nullptr), mdc = CreateCompatibleDC(sdc);
    HBITMAP hb = CreateCompatibleBitmap(sdc, ww, hh);
    HGDIOBJ o = SelectObject(mdc, hb);
    BitBlt(mdc, 0, 0, ww, hh, sdc, wr.left, wr.top, SRCCOPY);
    SelectObject(mdc, o);
    wchar_t b[64]; shotName(b, name); { Bitmap bb(hb, nullptr); shotSave(bb, b); }
    DeleteObject(hb); DeleteDC(mdc); ReleaseDC(nullptr, sdc);
}
// новая версия: точка на шестерёнке, строка «Доступна X», своё всплывающее окно
static void shotUpd() {
    for (int l = 0; l < 3; l++) {
        g_lang = cfg.lang = l; g_shotSfx = l == 0 ? L"_ru" : l == 1 ? L"_en" : L"_de"; makeOverlayFonts(); layout();
        g_updState = UPD_AVAILABLE; wcscpy(g_updVer, L"2.7.6"); updAvailSync(); g_updOverlay = 1;
        shotClock(25.3); wchar_t b[64]; shotName(b, L"upd_overlay"); shotOverlay(b);
        if (l == 0) { bool lk = cfg.locked; cfg.locked = true; InterlockedExchange(&g_notifN, 2); shotName(b, L"upd_overlay_locked"); shotOverlay(b); cfg.locked = lk; InterlockedExchange(&g_notifN, 0); }
        utShow(); shotPump(700);
        if (g_ut) { KillTimer(g_ut, 1); shotWnd(g_ut, L"upd_toast"); DestroyWindow(g_ut); shotPump(100); }
    }
}
// уведомления справа снизу: три карточки (приглашение, личка, заявка) и одна в очереди
static void shotNt() {
    for (int l = 0; l < 3; l++) {
        g_lang = cfg.lang = l; g_shotSfx = l == 0 ? L"_ru" : l == 1 ? L"_en" : L"_de"; makeOverlayFonts(); layout();
        GInv v; v.gid = L"g1"; v.name = L"Трио #1"; v.from = L"user_7"; v.fromId = shotId(8); v.exp = (double)GetTickCount64() + 190000;
        accLock(); g_grpInv.clear(); g_grpInv.push_back(v); accUnlock();
        auto keep = []() { for (auto* t : g_nt) t->life = 600000; for (auto* t : g_ntQ) t->life = 600000; };  // снимок: не закрывать по времени
        ntInvite(v); keep();
        NToast d; d.kind = NT_DM; d.key = L"dm|x"; d.peer = shotId(2); d.nick = L"user_1"; d.title = L"user_1"; d.text = L"идём на Плотину? жду у лифта"; d.n = 2; d.h = 112; d.life = 600000; ntPush(d); keep();
        { NToast gm; gm.kind = NT_GROUP; gm.key = L"grp"; gm.nick = L"user_2"; gm.title = std::wstring(T(L"Чат группы")) + L" «Трио #1»"; gm.text = L"user_2: стартуем через минуту"; gm.h = 112; gm.life = 600000; ntPush(gm); keep(); }
        ntFriendReq(L"Rasta_Kid"); keep();
        ntNote(T(L"Группа")); keep();
        shotPump(900);
        for (size_t i = 0; i < g_nt.size(); ++i) { wchar_t b[32]; swprintf(b, 32, L"nt_%d", (int)i); if (g_nt[i]->w) shotWnd(g_nt[i]->w, b); }
        for (auto* t : g_nt) { if (t->w) DestroyWindow(t->w); delete t; }
        g_nt.clear(); for (auto* t : g_ntQ) delete t; g_ntQ.clear();
        shotPump(100);
        {   // награды: значок с баннерами и отдельный баннер
            AwNote a; a.kind = L"badge"; a.code = L"beta"; a.bn = {L"speranza", L"sphere"}; ntAward(a); keep();
            AwNote b; b.kind = L"bn"; b.bn = {L"works"}; ntAward(b); keep();
            shotPump(900);
            for (size_t i = 0; i < g_nt.size(); ++i) { wchar_t n[32]; swprintf(n, 32, L"nt_aw_%d", (int)i); if (g_nt[i]->w) shotWnd(g_nt[i]->w, n); }
            for (auto* t : g_nt) { if (t->w) DestroyWindow(t->w); delete t; }
            g_nt.clear(); for (auto* t : g_ntQ) delete t; g_ntQ.clear();
            shotPump(100);
        }
    }
}
// окно друзей: панель «Поиск игроков» (переворот и результаты)
static void shotFrAdd() {
    for (int l = 0; l < 3; l++) {
        g_lang = cfg.lang = l; g_shotSfx = l == 0 ? L"_ru" : l == 1 ? L"_en" : L"_de"; makeOverlayFonts(); layout();
        strcpy(g_accTok, "x");
        std::wstring fr = L"[{\"id\":\"" + shotId(2) + L"\",\"nick\":\"user_1\",\"st\":2,\"loc\":1},{\"id\":\"" + shotId(8) + L"\",\"nick\":\"user_7\",\"st\":1}]";
        accLock(); parseRows(shotJson(fr), g_fr); accUnlock();
        showFriends(); shotPump(800);
        frAddToggle(true);
        SetWindowTextW(g_frEdAdd, L"ra"); KillTimer(g_frWnd, 7);
        accLock();
        g_adRes.clear();
        const wchar_t* nn[4] = {L"Raider", L"Rasta_Kid", L"Grave_ra", L"raven7"};
        for (int i = 0; i < 4; i++) { AdUser u; u.id = shotId(20 + i); u.nick = nn[i]; u.raids = 3 + i * 17; u.created = 1.7639e12; u.rel = i == 1 ? 1 : i == 2 ? 2 : 0; g_adRes.push_back(u); }
        g_adQ = L"ra"; g_adBusy = false; g_adSeq++;
        accUnlock();
        g_frAddT = GetTickCount64() - 200;  // середина переворота
        { InvalidateRect(g_frWnd, nullptr, TRUE); UpdateWindow(g_frWnd); }
        RECT wr; GetWindowRect(g_frWnd, &wr);
        { HDC sdc = GetDC(nullptr), mdc = CreateCompatibleDC(sdc); HBITMAP hb = CreateCompatibleBitmap(sdc, wr.right - wr.left, wr.bottom - wr.top); HGDIOBJ o = SelectObject(mdc, hb);
          BitBlt(mdc, 0, 0, wr.right - wr.left, wr.bottom - wr.top, sdc, wr.left, wr.top, SRCCOPY); SelectObject(mdc, o); wchar_t b[64]; shotName(b, L"fradd_flip"); { Bitmap bb(hb, nullptr); shotSave(bb, b); } DeleteObject(hb); DeleteDC(mdc); ReleaseDC(nullptr, sdc); }
        g_frAddT = 0;
        shotWnd(g_frWnd, L"fradd");
        SetWindowTextW(g_frEdAdd, L""); KillTimer(g_frWnd, 7);
        accLock(); g_adRes.clear(); g_adQ.clear(); accUnlock();
        shotWnd(g_frWnd, L"fradd_empty");
        DestroyWindow(g_frWnd); g_frAddMode = false; shotPump(200);
        g_accTok[0] = 0;
    }
}
// окно друзей (низ), окно группы с панелью приглашения, чат с карточками приглашений
static void shotUi() {
    g_shotSfx = L"_ru"; g_lang = cfg.lang = 0;
    strcpy(g_accTok, "x");
    SetCursorPos(2500, 1550);
    std::wstring fr = L"[{\"id\":\"" + shotId(2) + L"\",\"nick\":\"user_1\",\"st\":2,\"loc\":1,\"bd\":\"beta\",\"fm\":\"crown\"},"
                      L"{\"id\":\"" + shotId(4) + L"\",\"nick\":\"user_3\",\"st\":2,\"loc\":1,\"fm\":\"orbit\"},"
                      L"{\"id\":\"" + shotId(3) + L"\",\"nick\":\"user_2\",\"st\":2,\"loc\":2,\"rt\":9},"
                      L"{\"id\":\"" + shotId(6) + L"\",\"nick\":\"user_5\",\"st\":2,\"loc\":1},"
                      L"{\"id\":\"" + shotId(7) + L"\",\"nick\":\"user_6\",\"st\":2,\"loc\":2,\"rt\":3},"
                      L"{\"id\":\"" + shotId(8) + L"\",\"nick\":\"user_7\",\"st\":1},"
                      L"{\"id\":\"" + shotId(5) + L"\",\"nick\":\"user_4\",\"st\":0,\"seen\":300}]";
    accLock(); parseRows(shotJson(fr), g_fr); { DUnread u; u.n = 2; g_dmU[shotId(4)] = u; }
    for (const wchar_t* k : {L"crown", L"orbit", L"honey"}) {  // рамки из fr_<код>.png рядом с exe
        std::string data; wchar_t fn[64]; swprintf(fn, 64, L"fr_%ls.png", k);
        if (FILE* f = _wfopen(fn, L"rb")) { char b[8192]; size_t n; while ((n = fread(b, 1, sizeof(b), f)) > 0) data.append(b, n); fclose(f); }
        if (!data.empty()) g_av[fmUrlOf(k)] = avDecode(data, 4);
    }
    g_accFm = L"honey";
    accUnlock();
    showFriends(); shotPump(1200);
    shotWnd(g_frWnd, L"ui_friends");
    {   // 16.12: окно YouTube (рамка и панель; плеер под wine не открывается)
        ytWinOpen(L"eBGIQ7ZuuiU", L""); g_ytTitle = L"Как пройти рейд на Плотине за 10 минут"; InvalidateRect(g_ytWnd, nullptr, FALSE); shotPump(400);
        shotWnd(g_ytWnd, L"yt_win");
        g_ytHot = YTB_CLOSE; InvalidateRect(g_ytWnd, nullptr, FALSE); shotPump(200); shotWnd(g_ytWnd, L"yt_win_close_hot"); g_ytHot = 0;
        DestroyWindow(g_ytWnd); shotPump(100);
    }
    {   // 16.12: меню своего ника из окна друзей
        g_umSnapFn = shotSave; g_umForceT = 900; g_umSnapName = L"um_friends_menu";
        RECT a = {0, 0, 200, 62}; umToggle(g_frWnd, a, 1); shotPump(200);
        g_umForceT = -1; umHide(); shotPump(150);
    }
    {   // мини-профиль с баннером (как при наведении на аватарку user_1)
        ProfData d; d.loaded = true; d.since = 1796515200000.0; d.together = 48; d.togetherMin = 21 * 60; d.raids = 214;
        d.bn = L"speranza"; d.bnUrl = L"https://api.cadentastudio.com/lockstep/bn/speranza.jpg?v=1";
        std::string data; if (FILE* f = _wfopen(L"bn_speranza.jpg", L"rb")) { char b[8192]; size_t n; while ((n = fread(b, 1, sizeof(b), f)) > 0) data.append(b, n); fclose(f); }
        accLock(); if (!data.empty()) g_av[bnThumb(d.bnUrl, 3)] = avDecode(data, 3); g_miniCache[shotId(2)] = {GetTickCount64(), d}; accUnlock();
        g_frHotAct = FA_AVATAR; g_frHotArg = shotId(2);  // как будто мышь на аватарке
        InvalidateRect(g_frWnd, nullptr, FALSE); shotPump(600);
        shotWnd(g_frWnd, L"ui_friends_mini");
        g_frHotAct = 0; g_frHotArg.clear(); g_miniId.clear();
    }
    if (g_frWnd) DestroyWindow(g_frWnd);
    g_accTok[0] = 0;  // дальше без сети: сигнал не нужен
    shotPump(500);
    double ms = sysNow() * 1000.0;
    static wchar_t head[4000];
    swprintf(head, 4000, L"{\"grp\":{\"id\":\"g9\",\"ver\":1,\"name\":\"Вечерний рейд\",\"lead\":\"%ls\",\"me\":\"%ls\",\"code\":\"K7M2QX\",\"inv\":1,\"chat\":1,\"ready\":0,\"max\":0,\"cd\":10,\"cdAt\":0,\"now\":%.0f,\"pinv\":[\"%ls\"],"
             L"\"mem\":[{\"id\":\"%ls\",\"nick\":\"horr1zzon\",\"st\":2,\"loc\":1,\"rd\":1,\"ld\":1,\"me\":1},{\"id\":\"%ls\",\"nick\":\"user_1\",\"st\":2,\"loc\":1,\"rd\":1},{\"id\":\"%ls\",\"nick\":\"user_3\",\"st\":2,\"loc\":1}],"
             L"\"msgs\":[{\"id\":1,\"at\":%.0f,\"from\":\"\",\"nick\":\"\",\"txt\":\"horr1zzon создал(а) группу «Вечерний рейд»\",\"sys\":1},{\"id\":2,\"at\":%.0f,\"from\":\"%ls\",\"nick\":\"horr1zzon\",\"txt\":\"Собираемся, через пару минут заходим 🔥👍\"},{\"id\":3,\"at\":%.0f,\"from\":\"%ls\",\"nick\":\"user_1\",\"txt\":\"Я готов, жду в Сперанце 😎\"}]}}",
             shotId(1).c_str(), shotId(1).c_str(), ms, shotId(6).c_str(), shotId(1).c_str(), shotId(2).c_str(), shotId(4).c_str(), ms - 300000, ms - 200000, shotId(1).c_str(), ms - 100000, shotId(2).c_str());
    std::vector<std::wstring> notes; int nm = 0;
    accLock(); grpParse(shotJson(head), notes, nm); accUnlock();
    InterlockedExchange(&g_grpIn, 1);
    grpShow(); shotPump(1200);
    shotWnd(g_gw, L"ui_group");
    gInvToggle(true); shotPump(900);
    shotWnd(g_gw, L"ui_group_inv");
    if (wcsstr(GetCommandLineW(), L"--grp-fix")) {
        gToast(T(L"Приглашение отправлено")); shotPump(400); shotWnd(g_gw, L"ui_group_toast");
        gInvToggle(false); shotPump(900); g_gToast.clear();
        gCdEdit(); shotPump(300); shotWnd(g_gw, L"ui_group_cdedit"); gCdEditEnd(false);
        shotWnd(g_gw, L"ui_group_emo_chat");
        gEmojiPanel(RectF(600, 500, 40, 40)); shotPump(600); shotWnd(g_gEmo, L"ui_emoji_recent");
        if (g_gEmo) { g_emoTab = 1; SendMessageW(g_gEmo, WM_CREATE, 0, 0); g_emoHot = 9; InvalidateRect(g_gEmo, nullptr, FALSE); shotPump(300); shotWnd(g_gEmo, L"ui_emoji_faces"); }
        if (g_gEmo) { g_emoTab = 3; SendMessageW(g_gEmo, WM_CREATE, 0, 0); g_emoHot = -1; InvalidateRect(g_gEmo, nullptr, FALSE); shotPump(300); shotWnd(g_gEmo, L"ui_emoji_game"); }
        return;
    }
    g_gHotH = GHit{RectF(), GA_INVUN, shotId(6)};
    shotWnd(g_gw, L"ui_group_inv_hover");
    g_gHotH = GHit{RectF(), GA_INVROW, shotId(2)};
    shotWnd(g_gw, L"ui_group_inv_tip");
    g_gHotH = GHit{RectF(), -1, L""};
    gInvToggle(false); g_gInvT = GetTickCount64() - 280;  // середина переворота
    shotWnd(g_gw, L"ui_group_flip");
    DestroyWindow(g_gw);
    // чат: приглашения - живое (рейд), отозванное, устаревшее с попыткой вступить
    dmOpen(shotId(2), L"user_1"); shotPump(1200);
    double now = sysNow() * 1000.0;
    auto mk = [&](long long id, double ago, bool me, const wchar_t* t, int k = 0, const wchar_t* gn = L"", int gs = 0) { DMsg d; d.id = id; d.at = now - ago; d.me = me; d.txt = t; d.k = k; d.gn = gn; d.g = gs; return d; };
    accLock();
    g_dmMsgs = {mk(1, 40 * 60000.0, false, L"", 1, L"Вечерний рейд", 4), mk(2, 39 * 60000.0, false, L"Звал тебя, ты не ответил"),
                mk(-5, 38 * 60000.0, false, L"Приглашение в группу «Вечерний рейд» устарело и больше не действует", 9),
                mk(3, 9 * 60000.0, false, L"r", 1, L"Ночной забег", 5), mk(4, 2 * 60000.0, false, L"r", 1, L"Ночной забег", 1)};
    g_dmLoading = false; g_dmMore = false;
    accUnlock();
    g_dToast.clear();
    shotWnd(g_dw, L"ui_dm");
    dmPinSet(true); shotPump(600); KillTimer(g_dw, 7); g_dmPinT0 = GetTickCount64() - 160; InvalidateRect(g_dw, nullptr, FALSE); UpdateWindow(g_dw); shotWnd(g_dw, L"ui_dm_pin_anim"); g_dmPinT0 = 0; shotPump(600); shotWnd(g_dw, L"ui_dm_pin"); dmPinSet(false, false);
    g_cbKey = L"town"; g_cbDim = 0; InvalidateRect(g_dw, nullptr, FALSE); shotPump(300); shotWnd(g_dw, L"ui_dm_bg"); if (g_dwEd) { SetWindowTextW(g_dwEd, L"привет \U0001F602\U0001F44D ок \U0001F525"); SetFocus(g_dwEd); SendMessageW(g_dwEd, EM_SETSEL, 99, 99); shotPump(400); shotWnd(g_dw, L"ui_dm_emoji"); SetWindowTextW(g_dwEd, L""); }
    {   // окошко выбора фона
        RectF br(FS(DW_W) - FS(18) - FS(32) - FS(38) * 3, FS(18), FS(32), FS(32));
        g_cbClosedAt = 0; cbShow(br); shotPump(400); if (g_cbWnd) { shotWnd(g_cbWnd, L"ui_dm_bgpick"); DestroyWindow(g_cbWnd); }
    }
    g_cbKey = L"robot"; g_cbDim = 30; InvalidateRect(g_dw, nullptr, FALSE); shotPump(300); shotWnd(g_dw, L"ui_dm_bg2"); g_cbKey.clear();
    if (g_dw) DestroyWindow(g_dw);
}
// окно настроек: вкладки «Звуки» и «Управление»
static void shotSet() {
    for (int l = 0; l < 2; l++) {
        g_lang = cfg.lang = l; g_shotSfx = l == 0 ? L"_ru" : L"_en"; makeOverlayFonts(); layout();
        g_nvol[1] = 140; g_nvol[3] = 0;
        openSettings(); shotPump(600);
        const int pg[6] = {PG_ACCOUNT, PG_LOOK, PG_KEYS, PG_TIMER, PG_SOUND, PG_GENERAL};
        const wchar_t* nm[6] = {L"set_account", L"set_look", L"set_keys", L"set_timer", L"set_sound", L"set_general"};
        for (int i = 0; i < (l ? 3 : 6); i++) { setPage(pg[l ? 2 + (i == 2 ? 2 : i == 1 ? 0 : -2) : i]); shotPump(900); shotWnd(g_set, nm[l ? 2 + (i == 2 ? 2 : i == 1 ? 0 : -2) : i]); }
        if (!l) { setPage(PG_LOOK); shotPump(600); g_lookScroll = lookMaxScroll(); layoutControls(); InvalidateRect(g_set, nullptr, FALSE); shotPump(600); shotWnd(g_set, L"set_look_scrolled");
            {   // полоса прокрутки тянется мышью: схватить внизу и протянуть вверх
                int x = (int)g_lsbX, y0 = (int)(g_lsbTop + g_lsbH - g_lsbVis / 2), y1 = (int)(g_lsbTop + 5);
                SendMessageW(g_set, WM_MOUSEMOVE, 0, MAKELPARAM(x, y0));
                SendMessageW(g_set, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(x, y0));
                SendMessageW(g_set, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(x, (y0 + y1) / 2)); shotPump(300); shotWnd(g_set, L"set_look_drag_mid");
                SendMessageW(g_set, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(x, y1));
                SendMessageW(g_set, WM_LBUTTONUP, 0, MAKELPARAM(x, y1)); shotPump(300); shotWnd(g_set, L"set_look_drag_top");
            } }
        setPage(PG_KEYS); for (int _i = 0; _i < 5; _i++) g_kOpenB[_i] = (_i == 2); InvalidateRect(g_set, nullptr, FALSE); shotPump(500); shotWnd(g_set, L"set_keys_open");
        SetWindowTextW(g_edKeys, l ? L"hide" : L"скрыть"); shotPump(500); shotWnd(g_set, L"set_keys_search");
        SetWindowTextW(g_edKeys, L""); for (int _i = 0; _i < 5; _i++) g_kOpenB[_i] = (_i == 0);
        setPage(PG_SOUND); shotPump(700); numStart(5); SetWindowTextW(g_edNum, L"175"); shotPump(400); shotWnd(g_set, L"set_sound_num"); numEnd(true); shotPump(400); shotWnd(g_set, L"set_sound_num2");
        DestroyWindow(g_set); shotPump(200);
    }
}
static void shotLook() {  // 2.8.4: стекло во всех окнах, крестик в полях, анимация групп «Управления»
    g_shotSfx = L"_ru"; g_lang = cfg.lang = 0; makeOverlayFonts(); layout();
    strcpy(g_accTok, "x");
    SetTimer(nullptr, 0, 1500, [](HWND, UINT, UINT_PTR id, DWORD) {  // окно модальное: снимок из его цикла сообщений
        KillTimer(nullptr, id);
        SetWindowTextW(g_fbContact, L"@horr1zzon"); UpdateWindow(g_fb);
        shotWnd(g_fb, L"look_fb");
        g_fbDone = true; DestroyWindow(g_fb);
    });
    showFeedbackDialog(nullptr); shotPump(300);
    openSettings(); shotPump(600); setPage(PG_KEYS); shotPump(800);
    SetWindowTextW(g_edKeys, L"скрыть"); shotPump(400); shotWnd(g_set, L"look_keys_x");
    SetWindowTextW(g_edKeys, L""); shotPump(300);
    {   // подсказка «?» у логотипа поверх поля поиска
        RECT wr; GetWindowRect(g_set, &wr); POINT p = {wr.left + 163, wr.top + 53};
        SetCursorPos(p.x, p.y); ScreenToClient(g_set, &p);
        SendMessageW(g_set, WM_MOUSEMOVE, 0, MAKELPARAM(p.x, p.y)); shotPump(600);
        InvalidateRect(g_set, nullptr, FALSE); shotPump(400); shotWnd(g_set, L"look_tip");
        SetCursorPos(2500, 1550); SendMessageW(g_set, WM_MOUSEMOVE, 0, MAKELPARAM(5, 700)); shotPump(400);
    }
    for (int _i = 0; _i < 5; _i++) g_kOpenB[_i] = (_i == 0); kToggle(1);
    const int at[4] = {60, 140, 230, 420};
    for (int i = 0; i < 4; i++) { g_kNowFix = g_kT[1] + at[i]; g_kT[0] = g_kT[1]; InvalidateRect(g_set, nullptr, FALSE); UpdateWindow(g_set);
        wchar_t n[32]; swprintf(n, 32, L"look_acc_%d", at[i]); shotWnd(g_set, n); }
    g_kNowFix = 0; DestroyWindow(g_set); shotPump(300);
    {   // профиль «Бенто»: друг user_1 и свой
        std::wstring fr = L"[{\"id\":\"" + shotId(2) + L"\",\"nick\":\"user_1\",\"st\":2,\"loc\":2,\"rt\":14,\"bd\":\"beta,bee\"}]";
        accLock(); parseRows(shotJson(fr), g_fr); accUnlock();
        ProfData d; d.loaded = true; d.id = shotId(2); d.nick = L"user_1"; d.created = 1796428800000.0; d.since = 1796515200000.0;
        d.raids = 214; d.raidMin = 96 * 60; d.sperMin = 41 * 60; d.together = 48; d.togetherMin = 21 * 60; d.lastTogether = (sysNow() - 86400) * 1000.0;
        int wk[7] = {30, 55, 20, 70, 95, 100, 60}; for (int i = 0; i < 7; i++) d.week[i] = wk[i];
        d.about = L"Играю по вечерам, чаще всего в Голубых вратах. Беру в группу всех, кто не уходит без лута.";
        d.stLinked = true; d.arcOk = 1; d.arcMin = 312 * 60; d.arc2w = 18 * 60;
        d.links = {{L"steam", L"user_1", L"https://steamcommunity.com"}, {L"discord", L"user_1", L""}};
        d.badges = {{L"beta", 0}, {L"bee", 0}};
        {   // баннер: картинка из файла рядом с exe (bn_speranza.jpg), как будто уже скачана
            d.bn = L"speranza"; d.bnUrl = L"https://api.cadentastudio.com/lockstep/bn/speranza.jpg?v=1";
            std::string data; if (FILE* f = _wfopen(L"bn_speranza.jpg", L"rb")) { char b[8192]; size_t n; while ((n = fread(b, 1, sizeof(b), f)) > 0) data.append(b, n); fclose(f); }
            if (!data.empty()) { accLock(); g_av[d.bnUrl] = avDecode(data, true); accUnlock(); }
        }
        d.bds = L"beta";
        {   // фон профиля (13.12): bg_sunset.jpg рядом с exe; напарники, друзья, комментарии
            d.pbg = L"sunset"; d.pbgUrl = L"https://api.cadentastudio.com/lockstep/bn/sunset.jpg?v=1";
            std::string data; if (FILE* f = _wfopen(L"bg_sunset.jpg", L"rb")) { char b[8192]; size_t n; while ((n = fread(b, 1, sizeof(b), f)) > 0) data.append(b, n); fclose(f); }
            if (!data.empty()) { accLock(); g_av[d.pbgUrl] = avDecode(data, true); accUnlock(); }
            const wchar_t* mn[3] = {L"horr1zzon", L"user_2", L"user_3"}; int mc[3] = {48, 21, 9};
            for (int i = 0; i < 3; i++) { ProfData::Pm m; m.id = shotId(i == 0 ? 1 : i + 2); m.nick = mn[i]; m.n = mc[i]; d.mates.push_back(m); }
            const wchar_t* fnk[7] = {L"horr1zzon", L"user_2", L"user_3", L"user_4", L"user_5", L"user_6", L"user_7"}; int fst[7] = {2, 2, 1, 1, 3, 0, 0};
            for (int i = 0; i < 7; i++) { ProfData::Pm m; m.id = shotId(i == 0 ? 1 : i + 2); m.nick = fnk[i]; m.st = fst[i]; m.seen = (sysNow() - 86400.0 * (i - 4)) * 1000.0; d.fr.push_back(m); }
            d.frN = 37;
            const wchar_t* cn[3] = {L"horr1zzon", L"user_2", L"user_3"};
            const wchar_t* ct[3] = {L"Отличный напарник, всегда прикрывает. Играли вместе почти каждый вечер на прошлой неделе.", L"Спасибо за рейд на Плотине, вытащил меня из-под дрона.", L"Лучший лидер группы, отсчёт всегда вовремя."};
            for (int i = 0; i < 3; i++) { ProfData::Cm c; c.id = 10 - i; c.frm = shotId(i == 0 ? 1 : i + 2); c.nick = cn[i]; c.t = ct[i]; c.at = (sysNow() - 3600.0 * 30 * (i + 1)) * 1000.0; c.del = i == 0; d.cm.push_back(c); }
            { ProfData::Cm c; c.id = 11; c.frm = shotId(5); c.nick = L"user_4"; c.t = L"Вот наш рейд: https://www.youtube.com/watch?v=eBGIQ7ZuuiU"; c.at = (sysNow() - 600) * 1000.0; d.cm.insert(d.cm.begin(), c); }
            d.cmN = 3; d.cmCan = true;
        }
        g_frProfId = shotId(2); accLock(); g_pf = d; accUnlock();
        pfShow(); shotPump(1200); shotWnd(g_pfWnd, L"look_profile");
        g_pfScroll = 700; InvalidateRect(g_pfWnd, nullptr, FALSE); shotPump(400); shotWnd(g_pfWnd, L"look_profile_scroll"); g_pfScroll = 0;
        { PfNav n; n.id = L"x"; g_pfBack.push_back(n); g_pfHotAct = PFA_BACK; InvalidateRect(g_pfWnd, nullptr, FALSE); shotPump(300); shotWnd(g_pfWnd, L"look_profile_nav"); g_pfBack.clear(); g_pfHotAct = 0; }
        {   // 15.12: все значки под списком друзей
            ProfData f = d; f.badges = {{L"beta", 0}, {L"bee", 0}, {L"dev", 0}, {L"creator", 0}, {L"wprism", 0}, {L"beta", 0}, {L"bee", 0}}; f.fr[0].bd = L"dev"; f.fr[1].bd = L"beta,bee"; f.fr[3].bd = L"creator";
            accLock(); g_pf = f; accUnlock(); InvalidateRect(g_pfWnd, nullptr, FALSE); shotPump(300); shotWnd(g_pfWnd, L"look_profile_bdmore");
            {   // кадры анимации панелей (15.12)
                float ts[4] = {0.1f, 0.2f, 0.32f, 0.5f};
                pfPanPtFrom(0, PFA_FRMORE); pflShow(); KillTimer(g_pflWnd, 77);
                for (int k = 0; k < 4; k++) { g_pfAnimFreeze = ts[k]; wchar_t n[40]; swprintf(n, 40, L"anim_pfl_in%d", k); shotWnd(g_pfWnd, n); }
                g_pflClosing = true; KillTimer(g_pflWnd, 77);
                for (int k = 0; k < 3; k++) { g_pfAnimFreeze = ts[k + 1]; wchar_t n[40]; swprintf(n, 40, L"anim_pfl_out%d", k); shotWnd(g_pfWnd, n); }
                g_pfAnimFreeze = -1; DestroyWindow(g_pflWnd); shotPump(200);
                pfPanPtFrom(1, PFA_BDMORE); pfbShow(); KillTimer(g_pfbWnd, 77);
                for (int k = 0; k < 4; k++) { g_pfAnimFreeze = ts[k]; wchar_t n[40]; swprintf(n, 40, L"anim_pfb_in%d", k); shotWnd(g_pfWnd, n); }
                g_pfbClosing = true;
                for (int k = 0; k < 3; k++) { g_pfAnimFreeze = ts[k + 1]; wchar_t n[40]; swprintf(n, 40, L"anim_pfb_out%d", k); shotWnd(g_pfWnd, n); }
                g_pfAnimFreeze = -1; DestroyWindow(g_pfbWnd); shotPump(200);
            }
            pflShow(); shotPump(800); shotWnd(g_pfWnd, L"look_profile_pfl"); pfbShow(); shotPump(1400); g_pfbHot = 2; InvalidateRect(g_pfWnd, nullptr, FALSE); shotPump(300); shotWnd(g_pfWnd, L"look_profile_pfb"); g_pfbHot = -1;
            g_pfbHot = -1;
            if (g_pflWnd) DestroyWindow(g_pflWnd); if (g_pfbWnd) DestroyWindow(g_pfbWnd);
            accLock(); g_pf = d; accUnlock();
        }
        {   // рамки аватара (13.12): fr_<код>.png рядом с exe
            const wchar_t* fk[7] = {L"orbit", L"crown", L"bloom", L"prism", L"amethyst", L"wings", L"honey"};
            const wchar_t* ft[7] = {L"Орбита", L"Королевская корона", L"Цветущая ветвь", L"Призма", L"Аметистовые крылья", L"Хрустальные крылья", L"Медовые соты"};
            accLock(); g_fmList.clear();
            for (int i = 0; i < 7; i++) {
                std::wstring u = fmUrlOf(fk[i]);
                std::string data; wchar_t fn[64]; swprintf(fn, 64, L"fr_%ls.png", fk[i]);
                if (FILE* f = _wfopen(fn, L"rb")) { char b[8192]; size_t n; while ((n = fread(b, 1, sizeof(b), f)) > 0) data.append(b, n); fclose(f); }
                if (!data.empty()) g_av[u] = avDecode(data, 4);
                BnItem b; b.k = fk[i]; b.how = ft[i]; b.url = u; b.own = i != 3; g_fmList.push_back(b);
            }
            g_fmSel = L"crown"; g_accAvatar = L""; 
            ProfData f = d; f.fm = L"crown"; f.fmUrl = g_fmList[1].url; g_pf = f;
            accUnlock();
            InvalidateRect(g_pfWnd, nullptr, FALSE); shotPump(400); shotWnd(g_pfWnd, L"look_profile_frame");
            accLock(); g_pf.fmUrl = g_fmList[0].url; accUnlock();
            InvalidateRect(g_pfWnd, nullptr, FALSE); shotPump(300); shotWnd(g_pfWnd, L"look_profile_frame2");
            pkShow(4); shotPump(500); if (g_pkWnd) { shotWnd(g_pkWnd, L"look_pick_frame"); DestroyWindow(g_pkWnd); }
            accLock(); g_pf = d; accUnlock();
        }
        {   // чужой профиль со скрытыми блоками
            ProfData h = d; h.hid[0] = h.hid[1] = h.hid[2] = true; h.rel = 0; accLock(); g_pf = h; accUnlock();
            g_pfScroll = 400; InvalidateRect(g_pfWnd, nullptr, FALSE); shotPump(400); shotWnd(g_pfWnd, L"look_profile_hidden"); g_pfScroll = 0;
            accLock(); g_pf = d; accUnlock();
        }
        SetWindowPos(g_pfWnd, nullptr, 0, 0, 1500, 900, SWP_NOMOVE | SWP_NOZORDER); shotPump(800); shotWnd(g_pfWnd, L"look_profile_max"); SetWindowPos(g_pfWnd, nullptr, 0, 0, 940, 600, SWP_NOMOVE | SWP_NOZORDER); shotPump(800); shotWnd(g_pfWnd, L"look_profile_min");
        if (g_pfWnd) DestroyWindow(g_pfWnd);
        d.nick = L"horr1zzon"; d.together = -1; g_frProfId = L"me"; accLock(); g_pf = d; accUnlock();
        accLock(); g_accBd = L"dev"; accUnlock();
        pfShow(); shotPump(1200); shotWnd(g_pfWnd, L"look_profile_me");
        {   // 16.12: верхняя панель, колокольчик, список уведомлений, окно «Мои награды»
            auto loadImg = [](const wchar_t* file, const std::wstring& url, int big) {
                std::string data; if (FILE* f = _wfopen(file, L"rb")) { char b[8192]; size_t n; while ((n = fread(b, 1, sizeof(b), f)) > 0) data.append(b, n); fclose(f); }
                if (!data.empty()) { accLock(); g_av[url] = avDecode(data, big); accUnlock(); }
            };
            loadImg(L"bn_sunset.jpg", awImgUrl(L"bn", L"sunset"), 2); loadImg(L"bn_speranza.jpg", awImgUrl(L"bn", L"speranza"), 2);
            loadImg(L"bg_valley.jpg", awImgUrl(L"pb", L"valley"), 2); loadImg(L"bg_lake.jpg", awImgUrl(L"pb", L"lake"), 2);
            loadImg(L"fr_crown.png", awImgUrl(L"fm", L"crown"), 4); loadImg(L"fr_orbit.png", awImgUrl(L"fm", L"orbit"), 4);
            InterlockedExchange(&g_nn, 0); InvalidateRect(g_pfWnd, nullptr, FALSE); shotPump(300); shotWnd(g_pfWnd, L"nf_bar_off");
            InterlockedExchange(&g_nn, 3); InvalidateRect(g_pfWnd, nullptr, FALSE); shotPump(300); shotWnd(g_pfWnd, L"nf_bar_on");
            g_pfHotAct = g_frHotAct = PFA_CLOSE; InvalidateRect(g_pfWnd, nullptr, FALSE); shotPump(300); shotWnd(g_pfWnd, L"nf_bar_close_hot"); g_pfHotAct = g_frHotAct = 0;
            double now = (double)time(nullptr) * 1000.0;
            NfItem a; a.kind = L"aw"; a.at = now - 20000; a.rd = 0; a.its = {{L"bd", L"dev", L"Cadenta Studio"}, {L"bd", L"bee", L"Пчёлка"}, {L"bn", L"sunset", L"Машина на закате"}};
            NfItem f; f.kind = L"fr"; f.at = now - 120000; f.rd = 0; f.pend = 1; f.n = L"user_4"; f.f = shotId(5);
            NfItem gi; gi.kind = L"gi"; gi.at = now - 18 * 60000.0; gi.rd = 1; gi.n = L"user_1"; gi.gn = L"Рейд"; gi.act = 0;
            NfItem f2; f2.kind = L"fr"; f2.at = now - 26 * 3600000.0; f2.rd = 1; f2.pend = 0; f2.n = L"user_2";
            NfItem fa; fa.kind = L"fa"; fa.at = now - 5 * 60000.0; fa.rd = 0; fa.n = L"user_3";
            NfItem cm; cm.kind = L"cm"; cm.at = now - 9 * 60000.0; cm.rd = 0; cm.n = L"user_1"; cm.t = L"Хороший рейд был вчера";
            NfItem dmi; dmi.kind = L"dm"; dmi.at = now - 40 * 60000.0; dmi.rd = 0; dmi.n = L"user_2"; dmi.c = 3; dmi.t = L"Заходи, собираем отряд";
            NfItem fbi; fbi.kind = L"fb"; fbi.at = now - 3 * 3600000.0; fbi.rd = 1; fbi.k = L"done"; fbi.s = L"Не приходит приглашение";
            accLock(); g_nfItems = {a, f, fa, cm, dmi, gi, fbi, f2}; accUnlock();
            nfToggle(); shotPump(600); shotWnd(g_pfWnd, L"nf_list");
            g_nfHot = 11; InvalidateRect(g_nfWnd, nullptr, FALSE); shotPump(300); shotWnd(g_pfWnd, L"nf_list_hot"); g_nfHot = -1;
            nfHide(); shotPump(200);
            auto it = [](const wchar_t* t, const wchar_t* k, const wchar_t* n, double at, int nw) { AwwIt x; x.t = t; x.k = k; x.n = n; x.at = at; x.nw = nw; return x; };
            accLock();
            g_awwItems = {it(L"bd", L"dev", L"Cadenta Studio", now - 60000, 1), it(L"bd", L"bee", L"Пчёлка", now - 60000, 1), it(L"bn", L"sunset", L"Машина на закате", now - 60000, 1),
                          it(L"pb", L"lake", L"Горное озеро", now - 2 * 86400000.0, 0), it(L"bd", L"creator", L"Создатель контента", now - 3 * 86400000.0, 0),
                          it(L"fm", L"orbit", L"Орбита", now - 3.2 * 86400000.0, 0), it(L"pb", L"valley", L"Долина", now - 3.3 * 86400000.0, 0),
                          it(L"fm", L"crown", L"Королевская корона", now - 3.4 * 86400000.0, 0), it(L"bd", L"beta", L"Бета-тестер", now - 4 * 86400000.0, 0),
                          it(L"bn", L"speranza", L"Сперанца", now - 4 * 86400000.0, 0)};
            accUnlock();
            awwShow(); shotPump(900); shotWnd(g_awwWnd, L"aww_all");
            awwClick(3); shotPump(300); shotWnd(g_awwWnd, L"aww_banners");
            awwClick(1); g_awwOpened[0] = true; awwClick(100); shotPump(300); shotWnd(g_awwWnd, L"aww_seen_one");
            if (g_awwWnd) DestroyWindow(g_awwWnd);
            InterlockedExchange(&g_nn, 0);
            // 16.12: плашка своего ника и меню (кадры анимации и готовое)
            accLock(); g_accNick = L"horr1zzon"; g_pf.bnUrl = L"https://api.cadentastudio.com/lockstep/bn/speranza.jpg?v=1"; accUnlock();
            loadImg(L"bn_speranza.jpg", bnThumb(g_pf.bnUrl, 3), 3);
            InvalidateRect(g_pfWnd, nullptr, FALSE); shotPump(300); shotWnd(g_pfWnd, L"um_bar");
            g_umSnapFn = shotSave; InterlockedExchange(&g_umNewAw, 3);
            pfClick(PFA_UMENU, L""); shotPump(200);
            const float ts[5] = {60, 140, 220, 340, 900}; const wchar_t* tn[5] = {L"um_anim0", L"um_anim1", L"um_anim2", L"um_anim3", L"um_menu"};
            for (int i = 0; i < 5; ++i) { g_umForceT = ts[i]; g_umSnapName = tn[i]; umRender(); }
            g_umHot = UM_AWARDS; g_umSnapName = L"um_menu_hot"; umRender(); g_umHot = 0;
            shotWnd(g_pfWnd, L"um_bar_open");
            g_umForceT = -1; umHide(); shotPump(200);
        }
        // правка профиля: кисточка и места значков, затем окна выбора
        g_pfEdit = true; g_bdLoaded = true; g_bdL[1] = {L"dev", L"beta", L"bee", L"wprism", L"creator"}; g_bdSelS[1] = L"dev";
        InvalidateRect(g_pfWnd, nullptr, FALSE); shotPump(800); shotWnd(g_pfWnd, L"look_profile_edit");
        g_pfScroll = 400; InvalidateRect(g_pfWnd, nullptr, FALSE); shotPump(400); shotWnd(g_pfWnd, L"look_profile_edit_scroll"); g_pfScroll = 0;
        g_bdL[2] = {L"creator"}; g_bdSelS[2] = L"creator"; accLock(); g_accBd = L"dev,creator"; accUnlock();
        InvalidateRect(g_pfWnd, nullptr, FALSE); shotPump(400); shotWnd(g_pfWnd, L"look_profile_edit2");
        {   // 15.12: настройки приватности - кадры открытия/закрытия и открытая панель
            float ts[4] = {0.1f, 0.2f, 0.32f, 0.5f};
            pfPanPtSet(2, g_pfPvBtn); pfvShow(); if (g_pfvWnd) KillTimer(g_pfvWnd, 77);
            for (int k = 0; k < 4; k++) { g_pfAnimFreeze = ts[k]; wchar_t n[40]; swprintf(n, 40, L"anim_pfv_in%d", k); shotWnd(g_pfWnd, n); }
            g_pfvClosing = true;
            for (int k = 0; k < 3; k++) { g_pfAnimFreeze = ts[k + 1]; wchar_t n[40]; swprintf(n, 40, L"anim_pfv_out%d", k); shotWnd(g_pfWnd, n); }
            g_pfAnimFreeze = -1; g_pfvClosing = false; g_pfvAnimAt = 0;
            g_pfPPv[0] = 0; g_pfvHot = 21; InvalidateRect(g_pfvWnd, nullptr, FALSE); InvalidateRect(g_pfWnd, nullptr, FALSE); shotPump(500); shotWnd(g_pfWnd, L"look_profile_edit_pv");
            g_pfvHot = -1; g_pfPPv[0] = -1; if (g_pfvWnd) DestroyWindow(g_pfvWnd); shotPump(200);
            g_bdL[2].clear(); accLock(); g_accBd = L"dev"; accUnlock();
        }
        g_frHotAct = PFA_BANNER; g_frHotArg = L""; InvalidateRect(g_pfWnd, nullptr, FALSE); shotPump(300); shotWnd(g_pfWnd, L"look_profile_edit_hot"); g_frHotAct = 0;
        g_pfHotAct = g_frHotAct = PFA_PBG; g_pfHotArg = g_frHotArg = L""; InvalidateRect(g_pfWnd, nullptr, FALSE); shotPump(300); shotWnd(g_pfWnd, L"look_profile_edit_hot_pbg"); g_pfHotAct = g_frHotAct = PFA_PVOPEN; InvalidateRect(g_pfWnd, nullptr, FALSE); shotPump(300); shotWnd(g_pfWnd, L"look_profile_edit_hot_pv"); g_pfHotAct = g_frHotAct = 0;
        pkShow(1); shotPump(600); if (g_pkWnd) { shotWnd(g_pkWnd, L"look_pick_badge"); g_pkHot = 2; InvalidateRect(g_pkWnd, nullptr, FALSE); shotPump(300); shotWnd(g_pkWnd, L"look_pick_badge_hot"); g_pkHot = -1; }
        if (g_pkWnd) DestroyWindow(g_pkWnd);
        {
            g_bnList.clear(); g_bnSel = L"speranza";
            const wchar_t* ks[] = {L"dam", L"radar", L"giant", L"observ", L"speranza", L"sphere", L"sunset", L"overpass", L"launch", L"works"};
            for (auto k : ks) { BnItem b; b.k = k; b.url = std::wstring(L"https://api.cadentastudio.com/lockstep/bn/") + k + L".jpg?v=1"; b.own = wcscmp(k, L"sunset") && wcscmp(k, L"launch"); b.how = b.own ? L"free" : L"ach"; g_bnList.push_back(b); }
            accLock(); g_av[bnThumb(g_bnList[4].url, 2)] = g_av[d.bnUrl]; accUnlock();
        }
        pkShow(0); shotPump(600); if (g_pkWnd) shotWnd(g_pkWnd, L"look_pick_banner");
        if (g_pkWnd) { KillTimer(g_pkWnd, 1); DestroyWindow(g_pkWnd); }
        g_pfEdit = false;
        if (g_pfWnd) DestroyWindow(g_pfWnd);
    }
}
static void CALLBACK shotTrayTimer(HWND, UINT, UINT_PTR id, DWORD) {
    KillTimer(nullptr, id);
    if (g_tm) { SetLayeredWindowAttributes(g_tm, 0, 255, LWA_ALPHA); g_tmAlpha = 255; InvalidateRect(g_tm, nullptr, TRUE); UpdateWindow(g_tm); shotWnd(g_tm, L"tray_menu"); tmClose(); }
}
static void CALLBACK shotRepTimer(HWND, UINT, UINT_PTR id, DWORD) {
    KillTimer(nullptr, id);
    if (g_fb) { SetWindowTextW(g_fbSubj, L"Оскорбления в чате группы"); SetWindowTextW(g_fbText, L"Весь рейд писал оскорбления в чат группы, снимки приложил.");
        g_fbDrop.sel = 0; fbValidate(); InvalidateRect(g_fb, nullptr, TRUE); UpdateWindow(g_fb); shotWnd(g_fb, L"report"); g_fbDone = true; DestroyWindow(g_fb); }
}
static void shotAppeal() {  // обжалование из окна блокировки: категория закреплена, причина и дата подставлены
    g_shotSfx = L"_ru"; g_lang = cfg.lang = 0; makeOverlayFonts(); layout();
    wcscpy(g_banReason, L"Использование читов"); g_banAt = 1797400800000LL; g_banAppeal = true;
    SetTimer(nullptr, 0, 1200, [](HWND, UINT, UINT_PTR id, DWORD) {
        KillTimer(nullptr, id);
        SetWindowTextW(g_fbText, L"Я не пользовался читами, это ошибка. Прошу проверить ещё раз."); UpdateWindow(g_fb); shotPump(300);
        InvalidateRect(g_fb, nullptr, FALSE); shotPump(300);
        shotWnd(g_fb, L"fb_appeal");
        g_fbDone = true; DestroyWindow(g_fb);
    });
    showFeedbackDialog(nullptr); shotPump(300);
    g_banAppeal = false;
}
static void shotRep() { SetTimer(nullptr, 0, 900, shotRepTimer); showReportDialog(nullptr, L"x", L"user_3"); }
static void shotTray() { SetTimer(nullptr, 0, 700, shotTrayTimer); showMenu(); }
static void shotTut() {  // все шаги обучения
    g_shotSfx = L"_ru"; g_lang = cfg.lang = 0; makeOverlayFonts(); layout();
    openSettings(); shotPump(600);
    tutStart();
    for (int i = 0; i < TUT_N; ++i) {
        tutGo(i); g_tutT = GetTickCount64() - 5000; g_tutFrom = tutTarget(i);
        layoutControls(); InvalidateRect(g_set, nullptr, FALSE); shotPump(700);
        wchar_t n[32]; swprintf(n, 32, L"tut_%02d", i + 1); shotWnd(g_set, n);
    }
    tutEnd();
    DestroyWindow(g_set); shotPump(200);
}
static void siteShots() {
    cfg.winter = wcsstr(GetCommandLineW(), L"--winter") ? 1 : 0;  // снимки без новогоднего оформления, если не просили
    cfg.winterOv = cfg.winter;
    if (const wchar_t* t = wcsstr(GetCommandLineW(), L"--themeov=")) { cfg.themeOv = 1; cfg.theme = _wtoi(t + 10); }  // тема на оверлеях (номер темы)
    GetModuleFileNameW(nullptr, g_shotDir, MAX_PATH);
    *wcsrchr(g_shotDir, L'\\') = 0;
    {   // заготовленные аватарки (docs/shot_avatars, кладутся в папку av рядом с exe): user_1..user_12 и me
        auto ld = [&](const wchar_t* nm) {
            wchar_t p[MAX_PATH]; swprintf(p, MAX_PATH, L"%ls\\av\\%ls.png", g_shotDir, nm);
            Bitmap* b = Bitmap::FromFile(p);
            if (b && b->GetLastStatus() == Ok) { accLock(); g_av[std::wstring(L"shot:") + nm] = b; accUnlock(); } else delete b;
        };
        for (int i = 1; i <= 12; i++) { wchar_t n[16]; swprintf(n, 16, L"user_%d", i); ld(n); }
        ld(L"me");
    }
    wcscat(g_shotDir, L"\\shots");
    CreateDirectoryW(g_shotDir, nullptr);
    cfg.locked = 1; g_hintIntro = false; cfg.theme = 0; cfg.opacity = 100; cfg.compact = 0;
    InterlockedExchange(&g_synced, 1); InterlockedExchange(&g_errMs, 4);
    cfg.scale = 400; makeOverlayFonts(); layout();
    g_accNick = L"horr1zzon"; g_accId = shotId(1); g_accBd = L"beta";
    std::string meta = "{";
    meta += shotJ(L"W", W) + shotJ(L"H", H) + shotJ(L"cell", g_digCell) + shotJ(L"gap", X(3)) +
            shotJ(L"base", X(80)) + shotJ(L"tx", X(20)) + shotJ(L"ty", X(88)) + shotJ(L"tw", W - X(40)) + shotJ(L"th", X(4)) + shotJ(L"k", X(1));
    Bitmap t1(1, 1, PixelFormat32bppPARGB); Graphics gt(&t1);
    meta += "\"tenW\":[";
    int tw = 0;
    for (int i = 0; i < 10; i++) { wchar_t q[4]; swprintf(q, 4, L".%d", i); REAL v = textW(gt, q, oFont[E_TENTHS]); tw = max(tw, (int)ceil(v)); char c[32]; snprintf(c, 32, "%s%.3f", i ? "," : "", v); meta += c; }
    meta += "],";
    auto col = [&](const char* k, int e) { Color c = lookColor(e); char q[64]; snprintf(q, 64, "\"%s\":[%d,%d,%d,%d],", k, c.GetR(), c.GetG(), c.GetB(), c.GetA()); meta += q; };
    col("cDig", E_DIGITS); col("cWarn", E_WARN); col("cGo", E_GO); col("cTen", E_TENTHS); col("cBar", E_BAR); col("cTrack", E_TRACK);
    int cols = max((int)ceil(g_digCell), tw) + 2;
    {   // спрайты цифр: строки - обычный, жёлтый, зелёный; четвертая - десятые
        Bitmap sp(cols * 10, H * 4, PixelFormat32bppPARGB);
        Graphics g(&sp);
        g.SetSmoothingMode(SmoothingModeAntiAlias); g.SetPixelOffsetMode(PixelOffsetModeHalf); g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
        g.Clear(Color(0, 0, 0, 0));
        int es[3] = {E_DIGITS, E_WARN, E_GO};
        for (int r = 0; r < 3; r++)
            for (int d = 0; d < 10; d++) {
                wchar_t ch[2] = {(wchar_t)(L'0' + d), 0};
                REAL w = textW(g, ch, oFont[E_DIGITS]);
                drawTextBaseline(g, ch, oFont[E_DIGITS], lookColor(es[r]), d * cols + (g_digCell - w) / 2, X(80) + r * H);
            }
        for (int d = 0; d < 10; d++) { wchar_t q[4]; swprintf(q, 4, L".%d", d); drawTextBaseline(g, q, oFont[E_TENTHS], lookColor(E_TENTHS), d * cols, X(80) + 3 * H); }
        shotSave(sp, L"ov_digits");
    }
    char c[32]; snprintf(c, 32, "\"cols\":%d}", cols); meta += c;
    { wchar_t p[MAX_PATH]; swprintf(p, MAX_PATH, L"%ls\\ov_meta.json", g_shotDir); FILE* f = _wfopen(p, L"wb"); fwrite(meta.data(), 1, meta.size(), f); fclose(f); }
    if (wcsstr(GetCommandLineW(), L"--snow")) cfg.theme = 1;  // новогодняя тема для снимков
    if (wcsstr(GetCommandLineW(), L"--upd-only")) { shotUpd(); return; }
    if (wcsstr(GetCommandLineW(), L"--nt-only")) { shotNt(); return; }
    if (wcsstr(GetCommandLineW(), L"--tut-only")) { shotTut(); return; }
    if (wcsstr(GetCommandLineW(), L"--tray-only")) { shotTray(); return; }
    if (wcsstr(GetCommandLineW(), L"--rep-only")) { shotRep(); return; }
    if (wcsstr(GetCommandLineW(), L"--appeal-only")) { shotAppeal(); return; }
    if (wcsstr(GetCommandLineW(), L"--set-only")) { shotSet(); return; }
    if (wcsstr(GetCommandLineW(), L"--fradd-only")) { shotFrAdd(); return; }
    if (wcsstr(GetCommandLineW(), L"--grp-fix")) { shotUi(); return; }
    if (wcsstr(GetCommandLineW(), L"--ui-only")) { shotUi(); return; }
    if (wcsstr(GetCommandLineW(), L"--look-only")) { shotLook(); shotUi(); return; }
    if (wcsstr(GetCommandLineW(), L"--dm-only")) { for (int l = 0; l < 3; l++) { g_lang = cfg.lang = l; g_shotSfx = l == 0 ? L"_ru" : l == 1 ? L"_en" : L"_de"; makeOverlayFonts(); layout(); shotDm(); } return; }
    for (int l = 0; l < 3; l++) shotLang(l);
}
#endif
