// ===== Чат с другом =====
// Окно в стиле окна группы. История хранится на сервере 7 дней (не больше 300 сообщений на пару).
// Новые сообщения приходят в сигнале (/a/hb: dp - открытый чат, dl - последнее полученное), пока окно в фокусе - раз в секунду.
// Приглашение в группу, пришедшее во время рейда, показывается карточкой с кнопкой «Вступить».

static const int DW_W = 460, DW_H = 640;
enum { DA_NONE, DA_CLOSE = DA_CLOSE_, DA_MIN = DA_MIN_, DA_SEND = 3, DA_EMOJI, DA_MORE, DA_JOIN, DA_PROFILE, DA_GROUP, DA_PIN, DA_BG, DA_BADGE,
       DA_MSG, DA_REACT, DA_PINBAR, DA_UNPIN, DA_EDCANCEL, DA_SELDEL, DA_SELCANCEL, DA_GOTO, DA_DOWN,
       DA_TAB, DA_TABX, DA_TABMORE, DA_TABAV };  // вкладки: переключить (arg=id), закрыть (arg=id), выпадающий список, аватарка вкладки (наведение - мини-профиль)  // DA_MSG - зона сообщения (ПКМ/двойной клик), DA_REACT - чип реакции (id|смайлик), DA_GOTO - перейти к сообщению (id)
static bool g_dmPin = false;  // чат закреплён: поверх всех окон и прозрачнее на 30% (13.12)
static const BYTE DM_PIN_ALPHA = 217;  // 85%: прозрачнее на 15% (решение 13.12)
static HWND g_dw, g_dwEd;
// вкладки открытых диалогов (18.12): один список, максимум DM_TAB_MAX; в полосе видно DM_TAB_SHOWN, остальные - в выпадающем списке
struct DmTab { std::wstring id, nick; };
static std::vector<DmTab> g_dmTabs;
static const int DM_TAB_MAX = 10;    // максимум открытых диалогов (11-й замещает самый старый)
static const int DM_TAB_SHOWN = 2;   // сколько вкладок видно в полосе
static bool g_dmTabDrop = false;     // открыт выпадающий список вкладок
static REAL g_dmTabDropK = 0;        // анимация появления списка 0..1
static void dmOpen(const std::wstring& id, const std::wstring& nick);
static void dmTabClose(const std::wstring& id);
// чат перед глазами: на переднем плане или закреплён поверх всех и не свёрнут (15.12). Иначе - уведомление и не «прочитано»
static bool dmChatActive() { HWND w = g_dw; return w && IsWindowVisible(w) && !IsIconic(w) && (GetForegroundWindow() == w || g_dmPin); }
static std::wstring g_dmNick;
static bool g_dmLoading = false, g_dmMore = false, g_dmMoreBusy = false;
static std::vector<GHit> g_dHits;
static GHit g_dHotH{RectF(), -1, L""};
static REAL g_dScroll = 0, g_dTotal = 0, g_dViewH = 0;
static REAL g_dScrollTo = 0, g_dMaxScroll = 0;  // плавный инерционный скролл: цель и предел (из последней отрисовки)
static ULONGLONG g_dScrollT0 = 0;               // время прошлого кадра доводки - доводка привязана ко времени, а не к числу кадров (ровно при любом fps)
static REAL g_dDownK = 0;                        // кнопка «вниз» (к концу переписки): прогресс появления 0..1
// --- кнопка «вниз», значения из редактора tools/mockups/dmdown/editor.html ---
static const int  DM_DN_POS   = 1;               // 0 слева, 1 центр, 2 справа
static const REAL DM_DN_DX    = 120;             // отступ от края, DIP (для слева/справа)
static const REAL DM_DN_DY    = 35;              // отступ снизу (от низа ленты), DIP
static const REAL DM_DN_RAD   = 25;              // радиус, DIP
static const BYTE DM_DN_BG_R  = 58, DM_DN_BG_G = 65, DM_DN_BG_B = 80, DM_DN_BG_A = 204;   // фон (80%)
static const bool DM_DN_BORDER= true;
static const BYTE DM_DN_BD_R  = 120, DM_DN_BD_G = 120, DM_DN_BD_B = 120, DM_DN_BD_A = 90; // обводка
static const REAL DM_DN_BD_W  = 1.2f;
static const BYTE DM_DN_ARR_R = 120, DM_DN_ARR_G = 120, DM_DN_ARR_B = 120, DM_DN_ARR_A = 235;  // стрелка
static const REAL DM_DN_ARR_W = 2.2f, DM_DN_ARR_S = 5;
static const bool DM_DN_SHADOW= true;
static const BYTE DM_DN_SH_A  = 0; static const REAL DM_DN_SH_DY = 0;                      // тень
static const REAL DM_DN_SHOW  = 150;             // порог появления: пролистано вверх, px (появляется, как только отошёл от низа)
static REAL g_dViewY = 0;                       // верх области сообщений (для автопрокрутки у краёв)
static REAL g_dmMouseX = 0, g_dmMouseY = 0;     // последняя позиция мыши - для автопрокрутки при выделении
static bool g_dmMidPan = false; static REAL g_dmMidY0 = 0;  // средняя кнопка мыши - автопрокрутка перетягиванием
static std::map<long long, REAL> g_dmMsgOff;  // id сообщения -> смещение сверху контента (пишется при отрисовке, для перехода к сообщению)
static long long g_dmFlash = 0; static ULONGLONG g_dmFlashAt = 0;  // подсветка сообщения (переход по цитате/закрепу, ответ)
// раскладка списка сообщений (высоты) не зависит от скролла - кэшируем и пересобираем только при изменении сообщений/ширины/масштаба (иначе дорогие замеры текста на каждом кадре прокрутки)
struct DmIt { int kind; int mi; std::wstring day; REAL h; REAL w; bool one; REAL metaW; };  // kind: 0 заметка, 1 раньше, 2 дата, 3 сообщение, 4 карточка, 5 моё приглашение; one - время на одной строке с текстом
static std::vector<DmIt> g_dmLayItems; static unsigned long long g_dmLaySig = 0;
// --- подсветка сообщения, значения можно подобрать в редакторе tools/mockups/dmhl/editor.html ---
static const REAL DM_HL_MS     = 1400;   // длительность, мс
static const int  DM_HL_PULSES = 2;      // число вспышек-волн за время
static const BYTE DM_HL_FILL   = 90;     // пик заливки пузыря (0-255)
static const BYTE DM_HL_EDGE   = 150;    // пик обводки пузыря (0-255)
static const REAL DM_HL_EDGEW  = 2.0f;   // толщина обводки, DIP
static const bool DM_HL_CUSTOM = true;   // true - свой цвет ниже, false - акцент темы (в основной палитре он серый - подсветка была тусклой)
static const BYTE DM_HL_R = 104, DM_HL_G = 162, DM_HL_B = 255;  // свой цвет подсветки (если DM_HL_CUSTOM) - синий, как в редакторе
static void dmFlashSet(long long id) {  // подсветить сообщение id (ответ/переход)
    g_dmFlash = id; g_dmFlashAt = GetTickCount64();
    if (g_dw) { SetTimer(g_dw, 15, 16, nullptr); InvalidateRect(g_dw, nullptr, FALSE); }
}
static std::wstring g_dToast;
static ULONGLONG g_dToastAt = 0;
static long long g_dmTmp = 0;  // свои сообщения до ответа сервера: отрицательные номера
static long long g_dmReply = 0;   // ответ: id цитируемого сообщения при наборе
static long long g_dmEditId = 0;  // правка: id своего редактируемого сообщения (поле ввода содержит его текст)
static bool g_dmSelMode = false;              // режим выделения: выбрать несколько сообщений и удалить разом
static std::vector<long long> g_dmSel;        // выделенные id
static bool g_dmDragSel = false, g_dmDragAdd = true;  // перетягивание выделения (как в Telegram)
static long long g_dmPressMid = 0;            // долгое нажатие по сообщению вне режима выделения: id, место
static int g_dmPressX = 0, g_dmPressY = 0;
static const int DM_HOLD_MS = 300;            // через сколько зажатие включает выделение
static ULONGLONG g_dmSelModeAt = 0;           // вход в режим - для плавного появления кружков
static std::map<long long, ULONGLONG> g_dmSelAnim;  // время последнего переключения (анимация галочки)
static const int DM_SEL_MS = 170;
static std::map<long long, char> g_dmSeen;         // id сообщений, уже показанных без анимации (история при открытии)
static bool g_dmAppInit = false;                   // история открытого чата уже засеяна в g_dmSeen
static std::map<long long, ULONGLONG> g_dmAppear;  // id -> время начала анимации «въезда» нового сообщения
static const int DM_APP_MS = 460;
static std::vector<std::pair<long long, long long>> g_dmConfirm;  // {временный id -> настоящий id} - перенести анимацию, не дёргать второй раз (под accLock)
static HDC g_dwBufDC = nullptr; static HBITMAP g_dwBuf = nullptr; static HGDIOBJ g_dwBufOld = nullptr; static int g_dwBufW = 0, g_dwBufH = 0;  // кэш бэкбуфера окна чата (не аллоцируем битмап на каждый кадр)
static void dwFreeBuf() { if (g_dwBufDC) { SelectObject(g_dwBufDC, g_dwBufOld); DeleteObject(g_dwBuf); DeleteDC(g_dwBufDC); } g_dwBufDC = nullptr; g_dwBuf = nullptr; g_dwBufW = g_dwBufH = 0; }
static bool dmSelHas(long long id) { for (long long x : g_dmSel) if (x == id) return true; return false; }
static void dmSelAnimKick() { if (g_dw) { SetTimer(g_dw, 8, 16, nullptr); InvalidateRect(g_dw, nullptr, FALSE); } }
static void dmSelSet(long long id, bool on) {  // явно выставить состояние (перетягивание)
    bool has = dmSelHas(id); if (has == on) return;
    if (on) g_dmSel.push_back(id); else for (size_t i = 0; i < g_dmSel.size(); ++i) if (g_dmSel[i] == id) { g_dmSel.erase(g_dmSel.begin() + i); break; }
    g_dmSelAnim[id] = GetTickCount64(); dmSelAnimKick();
}
static void dmSelToggle(long long id) { dmSelSet(id, !dmSelHas(id)); }
static void dmSelEnd() { g_dmSelMode = false; g_dmSel.clear(); g_dmSelAnim.clear(); g_dmDragSel = false; if (g_dwEd) ShowWindow(g_dwEd, SW_SHOW); if (g_dw) InvalidateRect(g_dw, nullptr, FALSE); }
static void dmSelStart(long long id) { g_dmSelMode = true; g_dmSel.clear(); g_dmSelAnim.clear(); g_dmSelModeAt = GetTickCount64(); if (id) { g_dmSel.push_back(id); g_dmSelAnim[id] = g_dmSelModeAt; } g_dmReply = 0; g_dmEditId = 0; if (g_dwEd) { SetWindowTextW(g_dwEd, L""); ShowWindow(g_dwEd, SW_HIDE); } dmSelAnimKick(); }

static std::map<long long, ULONGLONG> g_dmDelAnim;  // id -> время начала анимации «распыления» при удалении
static const int DM_DEL_MS = 1200;
static const int DM_DEL_MAX = 6;  // при массовом удалении частицами анимируем не больше стольких видимых сообщений, остальные убираем мгновенно (иначе лаги)
// кэш исходных пикселей удаляемого сообщения (пузырь с текстом рендерим один раз) + рабочий слой частиц
struct DmDelSrc { int sw, sh, dw, dh, padX, padTop; std::vector<unsigned> s, d; };
static std::map<long long, DmDelSrc> g_dmDelSrc;
static std::map<long long, PointF> g_dmDelAnchor;  // точка пузыря на первом кадре удаления - распыление доигрывает на месте, пока верхние опускаются
// распыление пузыря на мелкие частицы его же цветов (как в Telegram): p 0..1 (0 - целый, 1 - исчез)
static void cbBubColors(Color& me, Color& them, Color& brd);  // цвета пузырей под текущий фон чата
static void dmDissolve(Graphics& g, const RectF& b, bool me, REAL p, long long id,
                       const std::wstring& txt, REAL tPx, REAL tPad, bool cbOn) {
    REAL pe = p; if (pe < 0) pe = 0; if (pe > 1) pe = 1;
    auto it = g_dmDelSrc.find(id);
    if (it == g_dmDelSrc.end()) {  // первый кадр - рендерим пузырь в буфер и читаем пиксели
        int sw = max(1, (int)(b.Width + 0.999f)), sh = max(1, (int)(b.Height + 0.999f));
        DmDelSrc ds; ds.sw = sw; ds.sh = sh;
        Bitmap src(sw, sh, PixelFormat32bppARGB);
        {   Graphics sg(&src); sg.Clear(Color(0, 0, 0, 0));
            sg.SetSmoothingMode(SmoothingModeAntiAlias); sg.SetTextRenderingHint(TextRenderingHintAntiAlias);
            RectF rb(0, 0, (REAL)sw, (REAL)sh);
            Color bMe, bThem, bBrd; cbBubColors(bMe, bThem, bBrd);
            fillRound(sg, me ? bMe : bThem, rb, FS(12));
            strokeRound(sg, bBrd, 1.0f, rb, FS(12));
            Font tf(g_ffSemi, tPx, g_semiStyle, UnitPixel); SolidBrush tb(Color(236, 238, 242));  // текст (без смайликов - для распыления формы хватает)
            StringFormat sf; sf.SetFormatFlags(StringFormatFlagsNoWrap); sf.SetTrimming(StringTrimmingNone); sf.SetLineAlignment(StringAlignmentCenter);
            sg.DrawString(txt.c_str(), -1, &tf, RectF(tPad, FS(2), sw - tPad * 2, sh - FS(4)), &sf, &tb);
        }
        BitmapData bd; Rect lr(0, 0, sw, sh);
        src.LockBits(&lr, ImageLockModeRead, PixelFormat32bppARGB, &bd);
        ds.s.resize((size_t)sw * sh);
        for (int y = 0; y < sh; ++y) { unsigned* row = (unsigned*)((BYTE*)bd.Scan0 + (size_t)y * bd.Stride); for (int x = 0; x < sw; ++x) ds.s[(size_t)y * sw + x] = row[x]; }
        src.UnlockBits(&bd);
        int pad = (int)(FS(30) * 1.6f) + 5;  // запас на разлёт/подъём/гравитацию
        ds.padX = pad; ds.padTop = pad + (int)FS(38);
        int padBot = pad + (int)FS(120);
        ds.dw = sw + 2 * ds.padX; ds.dh = sh + ds.padTop + padBot;
        ds.d.assign((size_t)ds.dw * ds.dh, 0u);
        it = g_dmDelSrc.emplace(id, std::move(ds)).first;
    }
    DmDelSrc& ds = it->second;
    std::fill(ds.d.begin(), ds.d.end(), 0u);
    const REAL SPREAD = FS(30), RISE = FS(38), GRAV = FS(120), WAVE = 0.10f, FADE = 1.6f, FLICK = 0.90f;
    int step = max(1, (int)(FS(1) + 0.5f));
    int sw = ds.sw, sh = ds.sh, dw = ds.dw, dh = ds.dh, padX = ds.padX, padTop = ds.padTop;
    unsigned idx = 0;
    for (int sy = 0; sy < sh; sy += step) for (int sx = 0; sx < sw; sx += step, ++idx) {
        unsigned spx = ds.s[(size_t)sy * sw + sx];
        unsigned sA = spx >> 24; if (sA < 10) continue;
        unsigned h = (unsigned)id * 2654435761u + idx * 2246822519u; h ^= h >> 13; h *= 3266489917u; h ^= h >> 16;
        REAL lead = (REAL)sx / sw * WAVE;
        REAL q = (pe - lead) / (1 - WAVE * 0.999f); if (q <= 0) continue; if (q > 1) q = 1;
        REAL ang = (h & 4095) / 4095.0f * 6.2832f;
        REAL spd = 0.4f + ((h >> 12) & 255) / 255.0f * 1.2f;
        REAL dist = spd * q * SPREAD;
        REAL dx = sx + cosf(ang) * dist + padX;
        REAL dy = sy + sinf(ang) * dist - q * RISE + q * q * GRAV + padTop;
        REAL a = powf(1 - q, FADE);
        a *= (1 - FLICK * 0.5f) + FLICK * 0.5f * (((h >> 20) & 255) / 255.0f);  // мерцание яркости
        a *= sA / 255.0f; if (a < 0.02f) continue; if (a > 1) a = 1;
        unsigned R = (spx >> 16) & 255, G = (spx >> 8) & 255, B = spx & 255, A2 = (unsigned)(a * 255);
        unsigned pm = (A2 << 24) | ((R * A2 / 255) << 16) | ((G * A2 / 255) << 8) | (B * A2 / 255);  // премультиплай
        int ix = (int)(dx + 0.5f), iy = (int)(dy + 0.5f);
        if (ix < 0 || ix >= dw || iy < 0 || iy >= dh) continue;
        unsigned& cell = ds.d[(size_t)iy * dw + ix];
        if ((pm >> 24) >= (cell >> 24)) cell = pm;  // держим самую яркую точку
    }
    Bitmap dstbm(dw, dh, dw * 4, PixelFormat32bppPARGB, (BYTE*)ds.d.data());
    g.DrawImage(&dstbm, b.X - padX, b.Y - padTop);
}
static void dToast(const std::wstring& t) { g_dToast = t; g_dToastAt = GetTickCount64(); if (g_dw) InvalidateRect(g_dw, nullptr, FALSE); }
static bool dmToastIf(const std::wstring& t) { if (!g_dw) return false; dToast(t); return true; }
static void dmSyncTotals() {  // число на кнопке друзей и метки в списке
    LONG n = 0, inv = 0;
    accLock();
    for (auto& u : g_dmU) { n += u.second.n; inv += u.second.inv; }
    accUnlock();
    InterlockedExchange(&g_dmTotal, n); InterlockedExchange(&g_dmInv, inv);
    gNotifSync();
    if (g_frWnd) InvalidateRect(g_frWnd, nullptr, FALSE);
}
// дата над сообщениями: «Сегодня», «Вчера» или «9 декабря»
static std::wstring dDay(double ms, int* key) {
    ULONGLONG v = (ULONGLONG)((ms + 11644473600000.0) * 10000.0);
    FILETIME ft = {(DWORD)v, (DWORD)(v >> 32)}, lf; SYSTEMTIME st;
    FileTimeToLocalFileTime(&ft, &lf); FileTimeToSystemTime(&lf, &st);
    *key = st.wYear * 1000 + st.wMonth * 40 + st.wDay;
    wchar_t out[96];  // всегда полная дата: «понедельник, 14 декабря 2026 г.»
    const wchar_t* loc = g_lang == 1 ? L"en-US" : g_lang == 2 ? L"de-DE" : L"ru-RU";
    const wchar_t* fmt = g_lang == 1 ? L"dddd, MMMM d, yyyy" : g_lang == 2 ? L"dddd, d. MMMM yyyy" : L"dddd, d MMMM yyyy 'г.'";
    if (!GetDateFormatEx(loc, 0, &st, fmt, out, 96, nullptr)) swprintf(out, 96, L"%02d.%02d.%04d", st.wDay, st.wMonth, st.wYear);
    return out;
}
static void dmLoad(const std::wstring& peer, long long before) {
    accPushLoad([peer, before]() {
        std::string r;
        std::string body = "{\"a\":\"hist\",\"peer\":\"" + u8(peer) + "\"" + (before ? ",\"before\":" + std::to_string(before) : std::string()) + "}";
        int code = apiCall(L"POST", L"/a/dm", body, &r);
        JV j;
        bool ok = code == 200 && jParseUtf8(r, j);
        std::wstring err = code == 0 ? T(L"Нет связи с сервером") : ok ? L"" : (jParseUtf8(r, j) && !j[L"err"].str().empty() ? srvT(j[L"err"].str()) : T(L"Не удалось загрузить переписку"));
        accLock();
        if (peer == g_dmPeer) {
            if (ok) {
                std::vector<DMsg> h;
                dmParseMsgs(j[L"msgs"], h);
                for (auto& m : g_dmMsgs) {  // то, что уже пришло сигналом, - не терять
                    bool have = false;
                    for (auto& o : h) if (o.id == m.id) have = true;
                    if (!have && (before ? m.id < before : true)) {}
                    if (!have) h.push_back(m);
                }
                std::sort(h.begin(), h.end(), [](const DMsg& a, const DMsg& b) {
                    if ((a.id < 0) != (b.id < 0)) return a.id > 0;  // неотправленные - в конце
                    return a.id < 0 ? a.id > b.id : a.id < b.id;
                });
                g_dmMsgs = h;
                for (auto& m : h) if (m.id > g_dmLast) g_dmLast = m.id;
                g_dmMore = j[L"more"].num() != 0;
                g_dmReadId = max(g_dmReadId, (long long)j[L"rd"].num());
                if (!before) {  // закрепы - из первой загрузки (не из подгрузки старых), новые сверху
                    std::vector<long long> pv;
                    const JV& pj = j[L"pins"];
                    if (pj.t == 4) { for (auto& x : pj.a) { long long id = (long long)x.num(); if (id) pv.push_back(id); } }
                    else { long long m = (long long)j[L"pin"].num(); if (m) pv.push_back(m); }  // старый сервер - один
                    g_dmPins = pv; g_dmPinIdx = 0;
                }
            }
            g_dmLoading = false; g_dmMoreBusy = false;
        }
        accUnlock();
        if (!err.empty()) { GRes* res = new GRes; res->kind = 1; res->msg = err; res->dm = true; if (g_hwnd) PostMessageW(g_hwnd, WM_GRP_RESULT, 0, (LPARAM)res); else delete res; }
        if (g_hwnd) PostMessageW(g_hwnd, WM_GRP_UPDATE, 0, 0);
    });
}
static void dmRestoreText(const std::wstring& peer, const std::wstring& t) {  // неотправленное сообщение - обратно в поле
    if (!g_dwEd || peer != g_dmPeer || GetWindowTextLengthW(g_dwEd) > 0) return;
    SetWindowTextW(g_dwEd, t.c_str());
    SendMessageW(g_dwEd, EM_SETSEL, t.size(), t.size());
}
// react/edit/del/pin: подтверждает сигнал (rt), поэтому просто отправляем и будим опрос; показ - оптимистично
static void dmSimpleCall(const std::string& body) {
    g_dmFastUntil = GetTickCount64() + 8000;
    accPush([body]() { std::string r; apiCall(L"POST", L"/a/dm", body, &r); hbKick(); });
}
static void dmReactById(long long mid, const std::wstring& e) {  // поставить/снять свою реакцию
    std::wstring peer; accLock(); peer = g_dmPeer;
    for (auto& o : g_dmMsgs) if (o.id == mid) {
        bool found = false, added = false;
        for (size_t i = 0; i < o.rc.size(); ++i) if (o.rc[i].e == e) {
            found = true;
            if (o.rc[i].mine) { o.rc[i].mine = false; if (--o.rc[i].n <= 0) o.rc.erase(o.rc.begin() + i); }
            else { o.rc[i].mine = true; ++o.rc[i].n; added = true; }
            break;
        }
        if (!found) { o.rc.push_back({ e, 1, true }); added = true; }
        if (added) {  // не больше 3 своих реакций: 4-я вытесняет самую старую
            int mine = 0; for (auto& r : o.rc) if (r.mine) ++mine;
            while (mine > 3) {
                for (size_t i = 0; i < o.rc.size(); ++i) if (o.rc[i].mine) { o.rc[i].mine = false; if (--o.rc[i].n <= 0) o.rc.erase(o.rc.begin() + i); break; }
                --mine;
            }
        }
        break;
    }
    accUnlock();
    if (g_dw) InvalidateRect(g_dw, nullptr, FALSE);
    dmSimpleCall("{\"a\":\"react\",\"peer\":\"" + u8(peer) + "\",\"id\":" + std::to_string(mid) + ",\"e\":\"" + gJs(e) + "\"}");
}
static void dmEditSend(long long mid, const std::wstring& t) {
    std::wstring peer; accLock(); peer = g_dmPeer;
    for (auto& o : g_dmMsgs) if (o.id == mid) { o.txt = t; o.ed = true; break; }
    accUnlock();
    if (g_dw) InvalidateRect(g_dw, nullptr, FALSE);
    dmSimpleCall("{\"a\":\"edit\",\"peer\":\"" + u8(peer) + "\",\"id\":" + std::to_string(mid) + ",\"txt\":\"" + gJs(t) + "\"}");
}
static void dmDelLocal(long long mid, bool animate) {  // локально: убрать из закрепов, запустить анимацию распыления или убрать сразу (без запроса на сервер)
    accLock();
    for (size_t i = 0; i < g_dmPins.size(); ++i) if (g_dmPins[i] == mid) { g_dmPins.erase(g_dmPins.begin() + i); break; }  // убираем из закрепов сразу
    if (g_dmPinIdx >= (int)g_dmPins.size()) g_dmPinIdx = 0;
    if (!animate) for (size_t i = 0; i < g_dmMsgs.size(); ++i) if (g_dmMsgs[i].id == mid) { g_dmMsgs.erase(g_dmMsgs.begin() + i); break; }  // без частиц - убрать сразу
    accUnlock();
    if (animate) { g_dmDelAnim[mid] = GetTickCount64(); if (g_dw) { SetTimer(g_dw, 9, 16, nullptr); InvalidateRect(g_dw, nullptr, FALSE); } }  // «распыление», само сообщение убираем по концу анимации (таймер 9)
    else if (g_dw) { g_dmLaySig = 0; InvalidateRect(g_dw, nullptr, FALSE); }  // раскладка изменилась - пересобрать
}
static void dmDelMsg(long long mid, bool all, bool animate = true) {
    std::wstring peer; accLock(); peer = g_dmPeer; accUnlock();
    dmDelLocal(mid, animate);
    dmSimpleCall("{\"a\":\"del\",\"peer\":\"" + u8(peer) + "\",\"id\":" + std::to_string(mid) + ",\"v\":" + (all ? "1" : "0") + "}");
}
static const wchar_t* ruMsgWord(int n) {  // склонение: 1 сообщение, 2 сообщения, 5 сообщений
    int a = n % 100, b = n % 10;
    if (a >= 11 && a <= 14) return L"сообщений";
    if (b == 1) return L"сообщение";
    if (b >= 2 && b <= 4) return L"сообщения";
    return L"сообщений";
}
static void dmDelMany(bool all) {  // удалить все выделенные (у меня / у всех)
    std::vector<long long> ids = g_dmSel;
    dmSelEnd();
    if (ids.empty()) return;
    std::wstring peer; accLock(); peer = g_dmPeer; accUnlock();
    REAL top = g_dTotal - g_dScroll - g_dViewH, bot = g_dTotal - g_dScroll;  // диапазон смещений, попадающих в видимую область
    int animN = 0;
    std::string js;  // один пакет на сервер: собеседник получит все тумбстоны одним сигналом и распылит разом
    for (long long id : ids) {
        auto f = g_dmMsgOff.find(id);
        bool vis = f != g_dmMsgOff.end() && f->second >= top - FS(60) && f->second <= bot + FS(60);  // частицами - только видимые
        bool animate = vis && animN < DM_DEL_MAX;
        if (animate) ++animN;
        dmDelLocal(id, animate);
        js += (js.empty() ? "" : ",") + std::to_string(id);
    }
    dmSimpleCall("{\"a\":\"del\",\"peer\":\"" + u8(peer) + "\",\"ids\":[" + js + "],\"v\":" + (all ? "1" : "0") + "}");
}
static void dmPinCall(long long mid, bool all) {  // закрепить (несколько, как в Telegram): новые сверху, сразу показываем новый
    std::wstring peer; accLock(); peer = g_dmPeer;
    bool has = false; for (long long p : g_dmPins) if (p == mid) has = true;
    if (!has) { g_dmPins.push_back(mid); std::sort(g_dmPins.begin(), g_dmPins.end(), std::greater<long long>()); }  // mid DESC - как отдаёт сервер
    for (size_t i = 0; i < g_dmPins.size(); ++i) if (g_dmPins[i] == mid) { g_dmPinIdx = (int)i; break; }
    accUnlock();
    if (g_dw) InvalidateRect(g_dw, nullptr, FALSE);
    dmSimpleCall("{\"a\":\"pin\",\"peer\":\"" + u8(peer) + "\",\"id\":" + std::to_string(mid) + ",\"v\":" + (all ? "1" : "0") + "}");
}
static void dmUnpin(long long mid) {  // открепить один (у себя)
    std::wstring peer; accLock(); peer = g_dmPeer;
    for (size_t i = 0; i < g_dmPins.size(); ++i) if (g_dmPins[i] == mid) { g_dmPins.erase(g_dmPins.begin() + i); break; }
    if (g_dmPinIdx >= (int)g_dmPins.size()) g_dmPinIdx = 0;
    accUnlock();
    if (g_dw) InvalidateRect(g_dw, nullptr, FALSE);
    dmSimpleCall("{\"a\":\"pin\",\"peer\":\"" + u8(peer) + "\",\"id\":" + std::to_string(mid) + ",\"un\":1}");
}
static void dmUnpinAll() {  // открепить все
    std::wstring peer; accLock(); peer = g_dmPeer; g_dmPins.clear(); g_dmPinIdx = 0; accUnlock();
    if (g_dw) InvalidateRect(g_dw, nullptr, FALSE);
    dmSimpleCall("{\"a\":\"pin\",\"peer\":\"" + u8(peer) + "\",\"id\":0}");
}
static bool g_dmReactInit = (g_emoReactFn = dmReactById, true);  // панель смайликов в режиме реакции зовёт эту функцию
static void dmSend() {
    if (!g_dwEd) return;
    wchar_t buf[700];
    GetWindowTextW(g_dwEd, buf, 700);
    std::wstring t = buf;
    while (!t.empty() && iswspace(t.back())) t.pop_back();
    size_t p0 = 0; while (p0 < t.size() && iswspace(t[p0])) ++p0;
    t = t.substr(p0);
    if (t.empty()) { if (g_dmEditId) { g_dmEditId = 0; InvalidateRect(g_dw, nullptr, FALSE); } return; }
    SetWindowTextW(g_dwEd, L"");
    if (g_dmEditId) { long long eid = g_dmEditId; g_dmEditId = 0; dmEditSend(eid, t); return; }  // режим правки: меняем своё сообщение
    long long reply = g_dmReply; g_dmReply = 0;
    std::wstring peer;
    long long tmp;
    accLock();
    peer = g_dmPeer;
    DMsg m; m.id = tmp = --g_dmTmp; m.at = gNowMs(); m.me = true; m.txt = t; m.rp = reply;
    if (reply) for (auto& o : g_dmMsgs) if (o.id == reply) { m.rpm = o.me; m.rpt = o.txt; break; }  // цитата для мгновенного показа
    g_dmMsgs.push_back(m);
    accUnlock();
    g_dScroll = 0; g_dScrollTo = 0; g_dScrollT0 = 0; if (g_dw) KillTimer(g_dw, 12);
    g_dmFastUntil = GetTickCount64() + 20000;
    InvalidateRect(g_dw, nullptr, FALSE);
    accPush([peer, t, tmp, reply]() {
        std::string r;
        int code = apiCall(L"POST", L"/a/dm", "{\"a\":\"send\",\"peer\":\"" + u8(peer) + "\",\"txt\":\"" + gJs(t) + "\"" + (reply ? ",\"reply\":" + std::to_string(reply) : std::string()) + "}", &r);
        JV j;
        bool parsed = jParseUtf8(r, j);
        std::wstring err = code == 0 ? T(L"Нет связи с сервером") : parsed && !j[L"err"].str().empty() ? srvT(j[L"err"].str()) : code != 200 ? T(L"Не удалось отправить сообщение") : L"";
        accLock();
        for (size_t i = 0; i < g_dmMsgs.size(); ++i) if (g_dmMsgs[i].id == tmp) {
            if (!err.empty() || code != 200) { g_dmMsgs.erase(g_dmMsgs.begin() + i); break; }
            long long id = (long long)j[L"id"].n;
            bool have = false;
            for (auto& o : g_dmMsgs) if (o.id == id) have = true;
            if (have) g_dmMsgs.erase(g_dmMsgs.begin() + i);  // сигнал успел принести это сообщение
            else { g_dmMsgs[i].id = id; g_dmMsgs[i].at = j[L"at"].n; }
            g_dmConfirm.push_back({tmp, id});  // перенести анимацию появления на настоящий id (без второго дёрганья)
            break;
        }
        accUnlock();
        if (!err.empty()) {  // не ушло - текст вернуть в поле, чтобы не набирать заново
            GRes* res = new GRes; res->kind = 1; res->msg = err; res->dm = true; res->code = t; res->gid = peer;
            if (g_hwnd) PostMessageW(g_hwnd, WM_GRP_RESULT, 0, (LPARAM)res); else delete res;
        }
        hbKick();
        accNotify();
        if (g_hwnd) PostMessageW(g_hwnd, WM_GRP_UPDATE, 0, 0);
    });
}
// вступить по пропущенному приглашению (при необходимости - после подтверждения выхода из текущей группы)
static void dmJoinCall(const std::string& body) {
    g_grpFastUntil = GetTickCount64() + 15000;
    g_grpForceFull = true;
    std::wstring peer = g_dmPeer;
    accPush([body, peer]() {
        std::string r;
        int code = apiCall(L"POST", L"/a/dm", body, &r);
        JV j;
        bool parsed = jParseUtf8(r, j);
        GRes* res = nullptr;
        if (code == 0) { res = new GRes; res->kind = 1; res->msg = T(L"Нет связи с сервером"); }
        else if (parsed && j[L"gone"].num()) {  // устарело или отозвано - строкой ниже в чате
            wchar_t t[240];
            swprintf(t, 240, j[L"err"].str() == L"Приглашение отменено" ? T(L"Приглашение в группу «%ls» отменено") : T(L"Приглашение в группу «%ls» устарело и больше не действует"), j[L"gn"].str().c_str());
            accLock();
            if (peer == g_dmPeer) { DMsg m; m.id = --g_dmTmp; m.at = gNowMs(); m.k = 9; m.txt = t; m.me = false; g_dmMsgs.push_back(m); }
            accUnlock();
            if (g_hwnd) PostMessageW(g_hwnd, WM_GRP_UPDATE, 0, 0);
        }
        else if (parsed && !j[L"err"].str().empty()) { res = new GRes; res->kind = 1; res->msg = srvT(j[L"err"].str()); }
        else if (parsed && j[L"need"].str() == L"leave") { res = new GRes; res->kind = 2; res->cur = j[L"cur"].str(); res->to = j[L"to"].str(); res->body = body; }
        else if (code == 200) g_gOpenOnJoin = true;
        if (res) { res->dm = true; if (g_hwnd) PostMessageW(g_hwnd, WM_GRP_RESULT, 0, (LPARAM)res); else delete res; }
        hbKick();
        accNotify();
    });
}

// ---------- фон чата (13.12): у каждого чата свой, только у себя (config.ini [chatbg] id_друга = код,затемнение) ----------
struct CbDef { const wchar_t* k; const wchar_t* t; int res; };
static const CbDef CB_DEF[] = {{L"town", L"Город", 600}, {L"dam", L"Плотина", 601}, {L"overpass", L"Эстакада", 602}, {L"observatory", L"Обсерватория", 603},
    {L"flood", L"Наводнение", 604}, {L"robot", L"Робот", 605}, {L"radar", L"Радары", 606}, {L"bunker", L"Бункер", 607},
    {L"desert", L"Пустыня", 608}, {L"tower", L"Вышка", 609}, {L"aurora", L"Сияние", 610}, {L"topography", L"Топография", 611}};
static const int CB_N = (int)(sizeof(CB_DEF) / sizeof(CB_DEF[0]));
static Bitmap* g_cbSrc[16] = {};
static std::wstring g_cbKey;  // фон открытого чата ("" - без фона)
static int g_cbDim = 0;       // затемнение 0..80 %
// цвета пузырей под каждый фон чата (своё, входящее, прозрачность обводки) - подобраны пользователем в редакторе
struct CbBub { const wchar_t* k; BYTE mr, mg, mb, ma, tr, tg, tb, ta, brd; };
static const CbBub CB_BUB[] = {
    {L"",            0x0a,0x69,0xaa,190, 0x03,0x1b,0x2b,190, 60},  // без фона
    {L"town",        0x5a,0x46,0x46,190, 0x2c,0x20,0x20,190, 60},
    {L"dam",         0x0f,0x43,0x4d,190, 0x24,0x31,0x47,190, 60},
    {L"overpass",    0x78,0x32,0x1e,190, 0x13,0x09,0x06,190, 60},
    {L"observatory", 0x3c,0x28,0x5a,190, 0x13,0x0b,0x1e,190, 60},
    {L"flood",       0x82,0x5f,0x46,190, 0x32,0x24,0x1a,190, 60},
    {L"robot",       0x46,0x28,0x14,190, 0x1f,0x12,0x0a,190, 60},
    {L"radar",       0x1e,0x41,0x5a,190, 0x0a,0x19,0x24,190, 60},
    {L"bunker",      0x3c,0x1e,0x23,190, 0x11,0x08,0x0a,190, 60},
    {L"desert",      0x37,0x32,0x2d,190, 0x1f,0x1c,0x19,199, 60},
    {L"tower",       0x64,0x64,0x5a,224, 0x2c,0x2c,0x26,199, 60},
    {L"aurora",      0x4b,0x5a,0x3c,224, 0x1f,0x27,0x16,199, 60},
    {L"topography",  0x05,0x41,0x41,224, 0x02,0x1d,0x1d,199, 60},
};
static void cbBubColors(Color& me, Color& them, Color& brd) {
    const CbBub* b = &CB_BUB[0];
    for (auto& x : CB_BUB) if (g_cbKey == x.k) { b = &x; break; }
    me = Color(b->ma, b->mr, b->mg, b->mb);
    them = Color(b->ta, b->tr, b->tg, b->tb);
    brd = Color(b->brd, 255, 255, 255);
}
static HWND g_cbWnd = nullptr;
static ULONGLONG g_cbClosedAt = 0;
// окошко фона примагничено к правому краю чата (нет места справа - к левому): не двигается само, едет за чатом,
// выезжает из-под края и заезжает обратно; закрылся чат - пропадает сразу
static ULONGLONG g_cbAnimAt = 0;
static bool g_cbClosing = false, g_cbLeft = false;
static const int CB_IN_MS = 240, CB_OUT_MS = 170;
static float cbAnimE() {  // 0 - спрятано за краем чата, 1 - выехало целиком
    if (!g_cbAnimAt) return g_cbClosing ? 0.0f : 1.0f;
    float t = (GetTickCount64() - g_cbAnimAt) / (float)(g_cbClosing ? CB_OUT_MS : CB_IN_MS);
    if (t > 1) t = 1;
    return g_cbClosing ? 1.0f - t * t * t : 1.0f - powf(1.0f - t, 3.0f);
}
static void cbApplyRgn(HWND w) {
    RECT rc; GetClientRect(w, &rc);
    int W = rc.right, H = rc.bottom, vis = max(1, (int)(W * cbAnimE() + 0.5f));
    HRGN rg = g_cbLeft ? CreateRoundRectRgn(W - vis, 0, W + 1, H + 1, (int)FS(24), (int)FS(24)) : CreateRoundRectRgn(0, 0, vis + 1, H + 1, (int)FS(24), (int)FS(24));
    SetWindowRgn(w, rg, TRUE);
}
static void cbFollow() {  // место окошка у края чата
    if (!g_cbWnd || !g_dw) return;
    RECT cr, wr; GetWindowRect(g_dw, &cr); GetWindowRect(g_cbWnd, &wr);
    int W = wr.right - wr.left, H = wr.bottom - wr.top, gap = (int)FS(8);
    MONITORINFO mi = {sizeof(mi)};
    GetMonitorInfoW(MonitorFromWindow(g_dw, MONITOR_DEFAULTTONEAREST), &mi);
    g_cbLeft = cr.right + gap + W > mi.rcWork.right && cr.left - gap - W >= mi.rcWork.left;
    int x = g_cbLeft ? cr.left - gap - W : cr.right + gap;
    int y = cr.top + (int)FS(58);
    y = max((int)mi.rcWork.top, min(y, (int)mi.rcWork.bottom - H));
    SetWindowPos(g_cbWnd, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}
static void cbHide() {  // заехать обратно, затем закрыться
    if (!g_cbWnd || g_cbClosing) return;
    float e = cbAnimE();
    g_cbClosing = true;
    // продолжить с текущего места: подобрать время так, чтобы 1 - t^3 = e
    float t = powf(max(0.0f, 1.0f - e), 1.0f / 3.0f);
    g_cbAnimAt = GetTickCount64() - (ULONGLONG)(t * CB_OUT_MS);
    SetTimer(g_cbWnd, 77, 15, nullptr);
}
static int cbIdx(const std::wstring& k) { for (int i = 0; i < CB_N; ++i) if (k == CB_DEF[i].k) return i; return -1; }
static Bitmap* cbSrc(int i) {
    if (i < 0 || i >= CB_N) return nullptr;
    if (!g_cbSrc[i]) {
        HRSRC r = FindResourceW(g_inst, MAKEINTRESOURCEW(CB_DEF[i].res), (LPCWSTR)RT_RCDATA);
        HGLOBAL gl = r ? LoadResource(g_inst, r) : nullptr;
        if (!gl) return nullptr;
        IStream* st = SHCreateMemStream((const BYTE*)LockResource(gl), SizeofResource(g_inst, r));
        if (!st) return nullptr;
        Bitmap* b = Bitmap::FromStream(st);
        st->Release();
        if (!b || b->GetLastStatus() != Ok) { delete b; return nullptr; }
        g_cbSrc[i] = b;
    }
    return g_cbSrc[i];
}
static void cbLoad(const std::wstring& peer) {
    g_cbKey.clear(); g_cbDim = 0;
    if (peer.empty()) return;
    wchar_t v[64] = {};
    GetPrivateProfileStringW(L"chatbg", peer.c_str(), L"", v, 64, g_cfgPath);
    std::wstring s = v;
    size_t c = s.find(L',');
    std::wstring k = c == std::wstring::npos ? s : s.substr(0, c);
    if (cbIdx(k) < 0) return;
    g_cbKey = k;
    if (c != std::wstring::npos) g_cbDim = max(0, min(80, _wtoi(s.c_str() + c + 1)));
}
static void cbSave(const std::wstring& peer) {
    if (peer.empty()) return;
    if (g_cbKey.empty()) { WritePrivateProfileStringW(L"chatbg", peer.c_str(), nullptr, g_cfgPath); return; }
    wchar_t v[64]; swprintf(v, 64, L"%ls,%d", g_cbKey.c_str(), g_cbDim);
    WritePrivateProfileStringW(L"chatbg", peer.c_str(), v, g_cfgPath);
}
// готовый кадр под размер панели: картинка «по размеру» и затемнение - один раз, дальше только копия (без лагов при перерисовке)
static Bitmap* g_cbFrame = nullptr;
static std::wstring g_cbFrameKey;
static Bitmap* cbFrame(int w, int h) {
    int i = cbIdx(g_cbKey);
    if (i < 0 || w < 8 || h < 8) return nullptr;
    wchar_t kb[96]; swprintf(kb, 96, L"%ls|%d|%d|%d", g_cbKey.c_str(), w, h, g_cbDim);
    if (g_cbFrame && g_cbFrameKey == kb) return g_cbFrame;
    Bitmap* src = cbSrc(i);
    if (!src) return nullptr;
    delete g_cbFrame;
    g_cbFrame = new Bitmap(w, h, PixelFormat32bppPARGB);
    {
        Graphics cg(g_cbFrame);
        cg.SetInterpolationMode(InterpolationModeHighQualityBicubic);
        cg.SetPixelOffsetMode(PixelOffsetModeHighQuality);
        REAL iw = (REAL)src->GetWidth(), ih = (REAL)src->GetHeight(), k = max(w / iw, h / ih);
        cg.DrawImage(src, RectF((w - iw * k) / 2, (h - ih * k) / 2, iw * k, ih * k));
        if (g_cbDim > 0) { SolidBrush d(Color((BYTE)(g_cbDim * 255 / 100), 9, 10, 13)); cg.FillRectangle(&d, 0, 0, w, h); }
    }
    g_cbFrameKey = kb;
    return g_cbFrame;
}
// окошко выбора фона: под кисточкой, выбор не закрывает его; закрывается кликом мимо, Esc или кисточкой
static int g_cbHot = -2;  // -1 - «без фона», 0.. - фон, -3 - ползунок
static bool g_cbDrag = false;
static Bitmap* g_cbThumb[16] = {};
static const int CB_COLS = 4;
static void cbGeom(REAL& pad, REAL& top, REAL& tw, REAL& th, REAL& gap, REAL& lab) { pad = FS(14); top = FS(58); tw = FS(74); th = FS(92); gap = FS(8); lab = FS(20); }
static RectF cbTile(int n) {  // n: 0 - «без фона», 1.. - фоны
    REAL pad, top, tw, th, gap, lab; cbGeom(pad, top, tw, th, gap, lab);
    return RectF(pad + (n % CB_COLS) * (tw + gap), top + (n / CB_COLS) * (th + lab + gap), tw, th + lab);
}
static RectF cbSlider(REAL W) {
    REAL pad, top, tw, th, gap, lab; cbGeom(pad, top, tw, th, gap, lab);
    int rows = (CB_N + 1 + CB_COLS - 1) / CB_COLS;
    return RectF(pad, top + rows * (th + lab + gap) + FS(4), W - pad * 2, FS(34));
}
static void cbSetDim(REAL x, REAL W) {
    RectF s = cbSlider(W);
    REAL tx = s.X + FS(118), tw = s.Width - FS(118) - FS(44);
    int v = (int)lround(max(0.0f, min(1.0f, (x - tx) / tw)) * 80);
    if (v != g_cbDim) { g_cbDim = v; if (g_dw) InvalidateRect(g_dw, nullptr, FALSE); if (g_cbWnd) InvalidateRect(g_cbWnd, nullptr, FALSE); }
}
static Bitmap* cbThumb(int i) {
    if (i < 0 || i >= CB_N) return nullptr;
    if (!g_cbThumb[i]) {
        Bitmap* src = cbSrc(i);
        if (!src) return nullptr;
        int w = (int)FS(74), h = (int)FS(92);
        g_cbThumb[i] = new Bitmap(w, h, PixelFormat32bppPARGB);
        Graphics cg(g_cbThumb[i]);
        cg.SetInterpolationMode(InterpolationModeHighQualityBicubic);
        REAL iw = (REAL)src->GetWidth(), ih = (REAL)src->GetHeight(), k = max(w / iw, h / ih);
        cg.DrawImage(src, RectF((w - iw * k) / 2, (h - ih * k) / 2, iw * k, ih * k));
    }
    return g_cbThumb[i];
}
static LRESULT CALLBACK cbProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC hdc = BeginPaint(w, &ps); RECT rc; GetClientRect(w, &rc);
        HDC mdc = CreateCompatibleDC(hdc); HBITMAP bmp = CreateCompatibleBitmap(hdc, rc.right, rc.bottom); HGDIOBJ old = SelectObject(mdc, bmp);
        {
            Graphics g(mdc);
            {   // выезд: содержимое едет вместе с краем
                float e = cbAnimE();
                if (e < 1.0f) g.TranslateTransform((g_cbLeft ? 1.0f : -1.0f) * (1.0f - e) * rc.right, 0);
            }
            g.SetSmoothingMode(SmoothingModeAntiAlias);
            g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
            const Pal& P = pal();
            REAL W = (REAL)rc.right, H = (REAL)rc.bottom;
            SolidBrush bgb(Color(255, 21, 22, 27)); g.FillRectangle(&bgb, 0, 0, (INT)W, (INT)H);
            strokeRound(g, Color(255, 46, 49, 57), 1.0f, RectF(0.5f, 0.5f, W - 1, H - 1), FS(12));
            Font ft(g_ffSemi, FS(15), g_semiStyle, UnitPixel), fs(g_ffUI, FS(11.5f), FontStyleRegular, UnitPixel), fn(g_ffUI, FS(11), FontStyleRegular, UnitPixel);
            drawTextIn(g, T(L"Фон чата"), &ft, P.text, RectF(FS(14), FS(12), W - FS(28), FS(22)));
            drawTextFit(g, T(L"Только для этого чата и только у тебя"), &fs, P.muted, RectF(FS(14), FS(34), W - FS(28), FS(16)), 0);
            for (int n = 0; n <= CB_N; ++n) {
                RectF r = cbTile(n);
                int i = n - 1;
                bool sel = i < 0 ? g_cbKey.empty() : g_cbKey == CB_DEF[i].k, hot = g_cbHot == i;
                RectF im(r.X, r.Y, r.Width, r.Height - FS(20));
                GraphicsPath cp; roundPath(cp, im.X, im.Y, im.Width, im.Height, FS(8));
                if (i < 0) {
                    SolidBrush hb(Color(255, 28, 30, 36)); g.FillPath(&hb, &cp);
                    drawTextIn(g, T(L"без фона"), &fn, P.muted, im, 1);
                } else if (Bitmap* tb = cbThumb(i)) {
                    g.SetClip(&cp); g.DrawImage(tb, RectF(im.X, im.Y, im.Width, im.Height)); g.ResetClip();
                }
                if (sel) strokeRound(g, Color(255, 59, 130, 246), FS(2), RectF(im.X + FS(1), im.Y + FS(1), im.Width - FS(2), im.Height - FS(2)), FS(7));
                else strokeRound(g, hot ? Color(255, 90, 96, 108) : Color(255, 42, 45, 52), 1.0f, im, FS(8));
                if (sel) {  // галочка в синем круге
                    REAL cx = im.GetRight() - FS(11), cy = im.Y + FS(11);
                    fillCircle(g, Color(255, 59, 130, 246), cx, cy, FS(8));
                    Pen ck(Color(255, 255, 255, 255), FS(1.6f)); ck.SetStartCap(LineCapRound); ck.SetEndCap(LineCapRound); ck.SetLineJoin(LineJoinRound);
                    PointF pp[3] = {PointF(cx - FS(3.5f), cy), PointF(cx - FS(1), cy + FS(2.5f)), PointF(cx + FS(3.8f), cy - FS(2.6f))};
                    g.DrawLines(&ck, pp, 3);
                }
                drawTextFit(g, i < 0 ? T(L"Без фона") : T(CB_DEF[i].t), &fn, sel || hot ? P.text : withA(P.text, 200), RectF(r.X, im.GetBottom() + FS(3), r.Width, FS(16)), 1);
            }
            RectF s = cbSlider(W);  // ползунок затемнения
            drawTextIn(g, T(L"Затемнение"), &fs, g_cbKey.empty() ? withA(P.muted, 140) : P.text, RectF(s.X, s.Y, FS(112), s.Height));
            REAL tx = s.X + FS(118), tw = s.Width - FS(118) - FS(44), cy = s.Y + s.Height / 2, k = g_cbDim / 80.0f;
            fillRound(g, Color(255, 42, 44, 51), RectF(tx, cy - FS(2), tw, FS(4)), FS(2));
            fillRound(g, Color(255, 59, 130, 246), RectF(tx, cy - FS(2), max(FS(4), tw * k), FS(4)), FS(2));
            fillCircle(g, Color(255, 255, 255, 255), tx + tw * k, cy, g_cbHot == -3 || g_cbDrag ? FS(8) : FS(7));
            wchar_t pv[16]; swprintf(pv, 16, L"%d%%", g_cbDim);
            drawTextIn(g, pv, &fs, P.muted, RectF(s.GetRight() - FS(40), s.Y, FS(40), s.Height), 2);
        }
        BitBlt(hdc, 0, 0, rc.right, rc.bottom, mdc, 0, 0, SRCCOPY); SelectObject(mdc, old); DeleteObject(bmp); DeleteDC(mdc); EndPaint(w, &ps);
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_MOUSEMOVE: {
        RECT rc; GetClientRect(w, &rc);
        REAL x = (short)LOWORD(lp), y = (short)HIWORD(lp);
        if (g_cbDrag) { cbSetDim(x, (REAL)rc.right); return 0; }
        int h = -2;
        for (int n = 0; n <= CB_N; ++n) if (cbTile(n).Contains(x, y)) h = n - 1;
        RectF s = cbSlider((REAL)rc.right);
        if (h == -2 && !g_cbKey.empty() && RectF(s.X + FS(110), s.Y, s.Width - FS(110) - FS(36), s.Height).Contains(x, y)) h = -3;
        if (h != g_cbHot) { g_cbHot = h; InvalidateRect(w, nullptr, FALSE); }
        SetCursor(LoadCursorW(nullptr, h != -2 ? IDC_HAND : IDC_ARROW));
        TRACKMOUSEEVENT t = {sizeof(t), TME_LEAVE, w, 0}; TrackMouseEvent(&t);
        return 0;
    }
    case WM_MOUSELEAVE: if (!g_cbDrag) { g_cbHot = -2; InvalidateRect(w, nullptr, FALSE); } return 0;
    case WM_SETCURSOR: if (LOWORD(lp) == HTCLIENT) return TRUE; break;
    case WM_LBUTTONDOWN: {
        RECT rc; GetClientRect(w, &rc);
        REAL x = (short)LOWORD(lp), y = (short)HIWORD(lp);
        if (g_cbHot == -3) { g_cbDrag = true; SetCapture(w); cbSetDim(x, (REAL)rc.right); return 0; }
        for (int n = 0; n <= CB_N; ++n) if (cbTile(n).Contains(x, y)) {
            std::wstring k = n == 0 ? std::wstring() : std::wstring(CB_DEF[n - 1].k);
            if (k != g_cbKey) {
                if (g_cbKey.empty() && !k.empty() && g_cbDim == 0) g_cbDim = 40;  // фоны яркие: сразу затемнение 40%, ползунком можно убрать
                g_cbKey = k;
                std::wstring peer; accLock(); peer = g_dmPeer; accUnlock();
                cbSave(peer);
                if (g_dw) InvalidateRect(g_dw, nullptr, FALSE);
                InvalidateRect(w, nullptr, FALSE);
            }
            return 0;
        }
        return 0;
    }
    case WM_LBUTTONUP:
        if (g_cbDrag) {
            g_cbDrag = false; ReleaseCapture();
            std::wstring peer; accLock(); peer = g_dmPeer; accUnlock();
            cbSave(peer);
            InvalidateRect(w, nullptr, FALSE);
        }
        return 0;
    case WM_CAPTURECHANGED: g_cbDrag = false; return 0;
    case WM_KEYDOWN: if (wp == VK_ESCAPE) cbHide(); return 0;
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;  // окошко - часть чата: фокус остаётся в чате
    case WM_TIMER:
        if (wp == 77) {
            bool done = g_cbAnimAt && GetTickCount64() - g_cbAnimAt >= (ULONGLONG)(g_cbClosing ? CB_OUT_MS : CB_IN_MS);
            if (done && g_cbClosing) { DestroyWindow(w); return 0; }
            if (done) { g_cbAnimAt = 0; KillTimer(w, 77); }
            cbApplyRgn(w);
            InvalidateRect(w, nullptr, FALSE);
        }
        return 0;
    case WM_CLOSE: cbHide(); return 0;
    case WM_DESTROY:
        if (g_cbWnd == w) { g_cbWnd = nullptr; g_cbClosedAt = GetTickCount64(); g_cbClosing = false; g_cbAnimAt = 0; }
        if (g_dw) InvalidateRect(g_dw, nullptr, FALSE);
        return 0;
    }
    return DefWindowProcW(w, msg, wp, lp);
}
static void cbShow(const RectF& btn) {  // btn - кисточка в координатах окна чата (окошко встаёт у края чата)
    (void)btn;
    if (g_cbWnd) { if (g_cbClosing) { g_cbClosing = false; g_cbAnimAt = GetTickCount64(); SetTimer(g_cbWnd, 77, 15, nullptr); } else cbHide(); return; }
    if (!g_dw) return;
    static bool reg = false;
    if (!reg) {
        WNDCLASSW wc = {}; wc.lpfnWndProc = cbProc; wc.hInstance = g_inst; wc.hCursor = LoadCursorW(nullptr, IDC_ARROW); wc.lpszClassName = L"LockstepChatBg";
        RegisterClassW(&wc); reg = true;
    }
    REAL pad, top, tw, th, gap, lab; cbGeom(pad, top, tw, th, gap, lab);
    int W = (int)(pad * 2 + CB_COLS * tw + (CB_COLS - 1) * gap);
    RectF s = cbSlider((REAL)W);
    int H = (int)(s.GetBottom() + FS(12));
    g_cbHot = -2; g_cbDrag = false; g_cbClosing = false;
    g_cbWnd = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"LockstepChatBg", L"", WS_POPUP, 0, 0, W, H, g_dw, nullptr, g_inst, nullptr);
    if (!g_cbWnd) return;
    cbFollow();
    g_cbAnimAt = GetTickCount64();
    cbApplyRgn(g_cbWnd);
    ShowWindow(g_cbWnd, SW_SHOWNOACTIVATE);
    SetTimer(g_cbWnd, 77, 15, nullptr);
}
// анимация закрепа (13.12): прозрачность плавно 100% <-> 85% за 260 мс, булавка наклоняется и «втыкается», от кнопки расходится кольцо
static ULONGLONG g_dmPinT0 = 0;
static BYTE g_dmPinFrom = 255;
static const int DM_PIN_MS = 260, DM_PIN_FX_MS = 480;
static void dmPinTick() {
    if (!g_dw) return;
    double t = min(1.0, (double)(GetTickCount64() - g_dmPinT0) / DM_PIN_MS);
    double e = 1 - pow(1 - t, 3);
    BYTE to = g_dmPin ? DM_PIN_ALPHA : 255;
    waSetAlpha(g_dw, (BYTE)lround(g_dmPinFrom + (to - g_dmPinFrom) * e));
    InvalidateRect(g_dw, nullptr, FALSE);
    if (GetTickCount64() - g_dmPinT0 >= (ULONGLONG)max(DM_PIN_MS, DM_PIN_FX_MS)) { KillTimer(g_dw, 7); waSetAlpha(g_dw, to); }
}
static void dmPinSet(bool on, bool anim = true) {
    g_dmPin = on;
    if (!g_dw) return;
    SetWindowPos(g_dw, on ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    if (!anim) { g_dmPinT0 = 0; waSetAlpha(g_dw, on ? DM_PIN_ALPHA : 255); InvalidateRect(g_dw, nullptr, FALSE); return; }
    BYTE cur = 255;
    { BYTE a = 255; DWORD fl = 0; if ((GetWindowLongPtrW(g_dw, GWL_EXSTYLE) & WS_EX_LAYERED) && GetLayeredWindowAttributes(g_dw, nullptr, &a, &fl) && (fl & LWA_ALPHA)) cur = a; }
    g_dmPinFrom = cur;  // повторное нажатие посреди анимации - от текущей прозрачности, без скачка
    g_dmPinT0 = GetTickCount64();
    SetTimer(g_dw, 7, 15, nullptr);
    dmPinTick();
}
static void dwPaint(HWND w, Graphics& g) {
    const Pal& P = pal();
    g_dHits.clear();
    RECT rc; GetClientRect(w, &rc);
    drawAppBg(g, rc.right, rc.bottom, P);
    g_profDpi = g_frDpi;
    dlgChrome(g, P, DW_W, DW_H, false, false);
    Font fh(g_ffSemi, FS(17), g_semiStyle, UnitPixel), fs(g_ffUI, FS(12), FontStyleRegular, UnitPixel), fb(g_ffSemi, FS(12.5f), g_semiStyle, UnitPixel),
        ft(g_ffUI, FS(10.5f), FontStyleRegular, UnitPixel), fd(g_ffSemi, FS(11), g_semiStyle, UnitPixel), fg(g_ffSemi, FS(15), g_semiStyle, UnitPixel),
        fm(g_ffUI, FS(11.5f), FontStyleRegular, UnitPixel),  // время у сообщения - почти как текст
        ftab(g_ffSemi, FS(13.5f), g_semiStyle, UnitPixel);   // ник во вкладке - читаемый, не ужимается
    std::vector<DMsg> msgs; std::wstring peer; bool loading, more; long long readId = 0;
    FrRow fr; bool haveRow = false;
    std::vector<std::pair<long long, long long>> conf;
    std::vector<std::wstring> tabAv(g_dmTabs.size());  // аватарки вкладок
    std::vector<FrRow> allFr;  // для мини-профиля друга по наведению на вкладку
    accLock();
    msgs = g_dmMsgs; peer = g_dmPeer; loading = g_dmLoading; more = g_dmMore; readId = g_dmReadId;
    for (auto& r : g_fr) if (r.id == peer) { fr = r; haveRow = true; }
    for (size_t i = 0; i < g_dmTabs.size(); ++i) for (auto& r : g_fr) if (r.id == g_dmTabs[i].id) { tabAv[i] = r.av; break; }
    allFr = g_fr;
    conf.swap(g_dmConfirm);
    accUnlock();
    std::wstring hovTabId; RectF hovTabAv;  // наведённая вкладка - для мини-профиля
    {   // новые сообщения (своё отправленное и входящее) въезжают с анимацией; история при открытии - без неё
        ULONGLONG nowT = GetTickCount64();
        for (auto& c : conf) {  // своё сообщение подтвердил сервер: id временного сменился на настоящий - продолжаем ту же анимацию, не запускаем новую
            if (g_dmSeen.count(c.first)) { g_dmSeen[c.second] = 1; g_dmSeen.erase(c.first); }
            auto a = g_dmAppear.find(c.first); if (a != g_dmAppear.end()) { g_dmAppear[c.second] = a->second; g_dmAppear.erase(a); }
            g_dmSeen[c.second] = 1;  // в любом случае настоящий id считаем показанным (без повторного въезда)
        }
        if (!g_dmAppInit) { for (auto& m : msgs) if (m.id && m.k == 0) g_dmSeen[m.id] = 1; g_dmAppInit = true; }
        else for (auto& m : msgs) if (m.id && m.k == 0 && !g_dmSeen.count(m.id)) { g_dmSeen[m.id] = 1; g_dmAppear[m.id] = nowT; if (g_dw) SetTimer(g_dw, 11, 16, nullptr); }
        for (auto it2 = g_dmAppear.begin(); it2 != g_dmAppear.end(); ) { if (nowT - it2->second >= (ULONGLONG)DM_APP_MS) it2 = g_dmAppear.erase(it2); else ++it2; }
    }
    REAL W0 = FS(DW_W), H0 = FS(DW_H), pad = FS(18);
    // шапка: полоса вкладок открытых диалогов (18.12)
    RectF moreRc;  // кнопка выпадающего списка (используется ниже для отрисовки списка)
    {
        REAL btnsLeft = W0 - FS(168);                       // левее кнопок окна (свернуть/закрыть впритык + закреп + кисточка)
        bool overflow = (int)g_dmTabs.size() > DM_TAB_SHOWN;
        REAL stripR = btnsLeft - FS(8), moreW = overflow ? FS(34) : 0, tabsR = stripR - moreW, tabsL = pad;
        int nShown = min(DM_TAB_SHOWN, (int)g_dmTabs.size());
        int activeIdx = -1; for (int i = 0; i < (int)g_dmTabs.size(); ++i) if (g_dmTabs[i].id == peer) activeIdx = i;
        std::vector<int> shown; for (int i = 0; i < nShown; ++i) shown.push_back(i);
        if (activeIdx >= nShown && nShown > 0) shown[nShown - 1] = activeIdx;  // активная всегда видна
        // активная вкладка шире (под полное имя), неактивные - уже; у неактивных крестик появляется при наведении, освобождая место под имя
        REAL totalW = tabsR - tabsL - FS(6) * (nShown - 1);
        REAL wsum = 0; for (int si : shown) wsum += (g_dmTabs[si].id == peer ? 1.8f : 1.0f);
        REAL tx = tabsL;
        for (int si : shown) {
            auto& tb = g_dmTabs[si]; bool act = tb.id == peer;
            REAL tabW = nShown > 0 ? min(FS(200), totalW * (act ? 1.8f : 1.0f) / max(1.0f, wsum)) : 0;
            RectF tr(tx, FS(14), tabW, FS(36));
            bool hot = (g_dHotH.act == DA_TAB || g_dHotH.act == DA_TABAV) && g_dHotH.arg == tb.id;
            bool hx = g_dHotH.act == DA_TABX && g_dHotH.arg == tb.id;
            fillRound(g, act ? withA(P.accent, 40) : hot ? withA(P.text, 18) : withA(P.text, 8), tr, FS(9));
            if (act) strokeRound(g, withA(P.accent, 150), FS(1.2f), tr, FS(9));
            gHit(g_dHits, tr, DA_TAB, tb.id);  // зона вкладки - первой, крестик и аватарка ниже её перекрывают
            RectF av(tr.X + FS(7), tr.Y + FS(8), FS(20), FS(20)); frAvatar(g, P, tabAv[si], tb.nick, av, nullptr, false);
            gHit(g_dHits, av, DA_TABAV, tb.id);  // аватарка поверх зоны вкладки
            bool hotAv = g_dHotH.act == DA_TABAV && g_dHotH.arg == tb.id;
            if (hotAv) { hovTabId = tb.id; hovTabAv = av; frMiniFetch(tb.id); }  // мини-профиль только при наведении на аватарку
            bool showX = act || hot || hx;  // крестик: на активной всегда, на неактивной - при наведении
            REAL nxR = tr.GetRight() - FS(10);
            if (showX) {
                RectF xr(tr.GetRight() - FS(23), tr.Y + (tr.Height - FS(18)) / 2, FS(18), FS(18));
                if (hx) fillRound(g, withA(P.text, 30), xr, FS(5));
                Pen xp(hx ? P.text : P.muted, FS(1.3f)); REAL cx = xr.X + xr.Width / 2, cy = xr.Y + xr.Height / 2, d = FS(3.5f);
                g.DrawLine(&xp, cx - d, cy - d, cx + d, cy + d); g.DrawLine(&xp, cx - d, cy + d, cx + d, cy - d);
                gHit(g_dHits, xr, DA_TABX, tb.id);
                nxR = xr.X - FS(5);
            }
            REAL nxL = av.GetRight() + FS(7);
            drawTextIn(g, tb.nick.c_str(), &ftab, act ? P.text : withA(P.text, 235), RectF(nxL, tr.Y + FS(8), max(FS(10), nxR - nxL), FS(19)), 0);  // фиксированный шрифт, длинное - многоточием
            tx += tabW + FS(6);
        }
        if (overflow) {
            moreRc = RectF(tabsR + FS(2), FS(18), FS(30), FS(30));
            gHit(g_dHits, moreRc, DA_TABMORE);
            bool hot = g_dHotH.act == DA_TABMORE || g_dmTabDrop;
            if (hot) fillRound(g, withA(P.text, 26), moreRc, FS(7));
            Pen cp(hot ? P.text : P.muted, FS(1.8f)); cp.SetStartCap(LineCapRound); cp.SetEndCap(LineCapRound); cp.SetLineJoin(LineJoinRound);
            REAL cx = moreRc.X + moreRc.Width / 2, cy = moreRc.Y + moreRc.Height / 2, d = FS(4.5f);
            PointF chv[3] = {PointF(cx - d, cy - d * 0.4f), PointF(cx, cy + d * 0.5f), PointF(cx + d, cy - d * 0.4f)};
            g.DrawLines(&cp, chv, 3);
        }
    }
    {   // кнопки окна - впритык к верхнему-правому углу (как в профиле): свернуть и закрыть
        REAL BW = FS(46), BH = FS(44);
        RectF rClose(W0 - BW, 0, BW, BH), rMin(W0 - BW * 2, 0, BW, BH);
        gHit(g_dHits, rClose, DA_CLOSE); winBtnClose(g, rClose, g_dHotH.act == DA_CLOSE);
        gHit(g_dHits, rMin, DA_MIN); winBtnMin(g, rMin, g_dHotH.act == DA_MIN);
    }
    REAL bx = W0 - FS(46) * 2 - FS(6) - FS(32);  // закреп и кисточка - левее кнопок окна, в своём стиле
    {   // закреп: поверх всех окон и прозрачнее; включён - синяя плитка
        RectF pr(bx, FS(8), FS(32), FS(32));
        gHit(g_dHits, pr, DA_PIN);
        bool hot = g_dHotH.act == DA_PIN;
        REAL pt = g_dmPinT0 ? min(1.0f, (REAL)(GetTickCount64() - g_dmPinT0) / DM_PIN_FX_MS) : 1.0f;
        if (g_dmPin && pt < 1) {  // кольцо расходится от кнопки
            REAL rr = FS(16) + FS(14) * pt;
            Pen rp(Color((BYTE)(170 * (1 - pt)), 104, 162, 255), FS(2) * (1 - pt) + FS(0.5f));
            g.DrawEllipse(&rp, pr.X + pr.Width / 2 - rr, pr.Y + pr.Height / 2 - rr, rr * 2, rr * 2);
        }
        Color tc = goldBtn(g, pr, FS(9), g_dmPin ? 1 : 6, hot ? 1.0f : 0.0f);
        // булавка: закрепили - наклон -45° с пружинкой и «втыкание» (сжатие), открепили - обратно
        REAL q = min(1.0f, pt / 0.75f), ease = 1 - (1 - q) * (1 - q) * (1 - q);
        REAL rot = g_dmPin ? -45 * ease + 10 * sinf(q * 3.14159f) * (1 - q) : -45 * (1 - ease);
        REAL sc = g_dmPin && pt < 1 ? 1 - 0.18f * sinf(min(1.0f, pt / 0.5f) * 3.14159f) : 1;
        dmPinIcon(g, pr, g_dmPin ? Color(255, 255, 255, 255) : tc, rot, sc);
        bx -= FS(38);
    }
    {   // кисточка: фон этого чата (открыто окошко выбора - синяя)
        RectF br(bx, FS(8), FS(32), FS(32));
        gHit(g_dHits, br, DA_BG);
        bool hot = g_dHotH.act == DA_BG, open = g_cbWnd != nullptr;
        Color tc = goldBtn(g, br, FS(9), open ? 1 : 6, hot ? 1.0f : 0.0f);
        GraphicsPath bp; REAL s16 = FS(16), k = s16 / 24; pfBrushPath(bp, br.X + (br.Width - s16) / 2, br.Y + (br.Height - s16) / 2, k);
        Pen bpn(open ? Color(255, 255, 255, 255) : tc, FS(1.5f)); bpn.SetLineJoin(LineJoinRound); bpn.SetStartCap(LineCapRound); bpn.SetEndCap(LineCapRound);
        g.DrawPath(&bpn, &bp);
    }
    // переписка
    REAL top = FS(72), inH = FS(44);
    RectF chat(pad, top, W0 - pad * 2, H0 - pad - top);
    Bitmap* cbf = cbFrame((int)chat.Width, (int)chat.Height);
    bool cbOn = cbf != nullptr;
    if (cbOn) {  // фон чата: готовый кадр, скруглённый по панели
        GraphicsPath cp; roundPath(cp, chat.X, chat.Y, (REAL)(int)chat.Width, (REAL)(int)chat.Height, FS(12));
        g.SetClip(&cp);
        g.DrawImage(cbf, RectF(chat.X, chat.Y, (REAL)cbf->GetWidth(), (REAL)cbf->GetHeight()));
        g.ResetClip();
    } else fillRound(g, withA(P.card, 230), chat, FS(12));
    // закреплённые сообщения - плашка сверху чата (несколько, как в Telegram; показываем текущий g_dmPinIdx, клик листает к следующему выше)
    REAL pinH = 0; DMsg pinM; bool hasPin = false, pinLoaded = false;
    RectF pinBar, pinX;  // зоны плашки закрепа - навешиваются после цикла сообщений, чтобы их не перекрыли зоны сообщений при прокрутке
    int pinN = (int)g_dmPins.size();
    long long pinId = dmPinTop();
    if (pinId) { hasPin = true; pinH = FS(46); for (auto& o : msgs) if (o.id == pinId && o.k == 0) { pinM = o; pinLoaded = true; break; } }  // выше - чтобы под текстом/смайликами был отступ снизу
    if (hasPin) {
        RectF pb(chat.X + FS(8), chat.Y + FS(8), chat.Width - FS(16), pinH - FS(6));
        fillRound(g, cbOn ? Color(210, 16, 18, 23) : withA(P.card, 240), pb, FS(9));
        fillRound(g, withA(P.accent, 28), pb, FS(9));  // лёгкий акцентный оттенок - плашка слегка выделяется
        // слева столбик делений: по одному на каждый закреп, текущий ярче (как в Telegram)
        REAL barX = pb.X + FS(3), barTop = pb.Y + FS(6), barH = pb.Height - FS(12);
        int segN = min(pinN, 6); REAL gap = FS(2), segH = segN > 0 ? (barH - gap * (segN - 1)) / segN : barH;
        for (int s = 0; s < segN; ++s) { RectF sr(barX, barTop + s * (segH + gap), FS(3), segH); fillRound(g, withA(P.accent, s == min(g_dmPinIdx, segN - 1) ? 255 : 90), sr, FS(1.5f)); }
        REAL txtR = FS(60);  // место справа под счётчик и крестик
        std::wstring title = T(L"Закреплённое сообщение");
        if (pinN > 1) title += L"  " + std::to_wstring(g_dmPinIdx + 1) + L"/" + std::to_wstring(pinN);  // счётчик при нескольких
        drawTextIn(g, title.c_str(), &ft, P.accent, RectF(pb.X + FS(12), pb.Y + FS(4), pb.Width - txtR, FS(14)), 0);
        if (pinLoaded) { EmoK ek(1.25f); dwDraw(g, pinM.txt, RectF(pb.X + FS(12), pb.Y + FS(17), pb.Width - txtR, FS(18)), FS(12), P.text, false, 0, false, &pb, 1); }  // цветные смайлики в превью закрепа - маленькие под размер строки
        else drawTextIn(g, L"…", &ft, P.muted, RectF(pb.X + FS(12), pb.Y + FS(17), pb.Width - txtR, FS(18)), 0);
        RectF ux(pb.GetRight() - FS(36), pb.Y + (pb.Height - FS(30)) / 2, FS(32), FS(30));  // открепить - шире и поверх DA_PINBAR
        bool hx = g_dHotH.act == DA_UNPIN; if (hx) fillRound(g, P.hover, ux, FS(7));
        Pen xp(hx ? P.text : P.muted, FS(1.5f)); REAL cx = ux.X + ux.Width / 2, cy = ux.Y + ux.Height / 2, dd = FS(4.5f);
        g.DrawLine(&xp, cx - dd, cy - dd, cx + dd, cy + dd); g.DrawLine(&xp, cx - dd, cy + dd, cx + dd, cy - dd);
        pinBar = pb; pinX = ux;
    }
    RectF view(chat.X + FS(12), chat.Y + FS(10) + pinH, chat.Width - FS(24), chat.Height - FS(20) - inH - FS(10) - pinH);
    g_dViewH = view.Height; g_dViewY = view.Y;
    REAL bubMax = view.Width * 0.78f, tPx = FS(13.5f), tPad = FS(11);
    // элементы ленты: заметка о хранении, «показать раньше», даты, сообщения
    using It = DmIt;
    // сигнатура входов раскладки (всё, что влияет на высоты): пересобираем только при изменении, на прокрутке - из кэша
    unsigned long long sig = 1469598103934665603ULL;
    auto mixv = [&](unsigned long long v) { sig ^= v; sig *= 1099511628211ULL; };
    mixv((unsigned long long)(long long)(view.Width * 4)); mixv((unsigned long long)FS(1000)); mixv(more ? 1 : 2); mixv((unsigned long long)msgs.size());
    for (auto& m : msgs) {
        mixv((unsigned long long)m.id); mixv((unsigned long long)m.at); mixv(m.me ? 3 : 4); mixv((unsigned long long)m.k); mixv(m.ed ? 5 : 6); mixv((unsigned long long)m.rp); mixv(m.rpd ? 7 : 8);
        for (wchar_t c : m.txt) mixv((unsigned long long)(unsigned short)c);
        for (auto& rr : m.rc) { mixv((unsigned long long)rr.n); for (wchar_t c : rr.e) mixv((unsigned long long)(unsigned short)c); }
    }
    std::vector<It>& items = g_dmLayItems;
    if (sig != g_dmLaySig || items.empty()) {
    g_dmLaySig = sig;
    items.clear();
    items.push_back({0, -1, L"", FS(34), 0, false, 0});
    if (more) items.push_back({1, -1, L"", FS(36), 0, false, 0});
    int lastKey = 0; int lastMe = -1; double lastAt = 0;
    for (size_t i = 0; i < msgs.size(); ++i) {
        auto& m = msgs[i];
        int key; std::wstring d = dDay(m.at, &key);
        if (key != lastKey) { items.push_back({2, -1, d, FS(32), 0, false, 0}); lastKey = key; lastMe = -1; }
        if (m.k == 9) { items.push_back({6, (int)i, L"", dwHeight(m.txt, FS(12), view.Width - FS(60)) + FS(14), 0, false, 0}); lastMe = -1; continue; }
        if (m.k == 1 && !m.me) { items.push_back({4, (int)i, L"", m.txt == L"r" ? FS(142) : FS(132), 0, false, 0}); lastMe = -1; continue; }
        if (m.k == 1) { items.push_back({5, (int)i, L"", dwHeight(m.txt.empty() ? L"x" : m.txt, FS(12), view.Width - FS(60)) + FS(18), 0, false, 0}); lastMe = -1; continue; }
        EmoK ek(emoMsgK(m.txt, tPx));  // смайлики в сообщении 24, одни смайлики 40
        REAL tw = dwWidth(m.txt, tPx);
        REAL maxInner = bubMax - tPad * 2;
        // время у сообщения (как в Telegram): справа, почти как текст; на одной строке с текстом, если помещается
        std::wstring tmS = (m.id < 0 ? std::wstring(L"…") : gTime(m.at)) + (m.ed ? std::wstring(L"  ") + T(L"изм.") : std::wstring());
        REAL ckW = m.me ? FS(17) : 0;
        REAL metaW = textW(g, tmS.c_str(), &fm) + ckW + FS(10);  // время + галочки + зазор слева
        REAL chipsW = 0;  // ширина ряда реакций (максимум 3) - под неё подгоняем минимум пузыря
        for (auto& rr : m.rc) { wchar_t c[12]; swprintf(c, 12, L"%d", rr.n); chipsW += dwWidth(rr.e, FS(13)) + textW(g, c, &ft) + FS(16) + FS(6); }
        if (chipsW > 0) chipsW -= FS(6);
        bool oneLine = (tw + metaW) <= maxInner;  // текст в одну строку и время рядом помещаются
        REAL inner;
        if (oneLine) inner = min(maxInner, max(max(tw + metaW, chipsW), m.rp ? FS(150) : FS(40)));
        else inner = min(maxInner, max(max(max(tw, metaW), chipsW), m.rp ? FS(150) : (m.me ? FS(60) : FS(40))));
        REAL th = dwHeight(m.txt, tPx, inner);
        REAL replyH = m.rp ? FS(20) : 0;              // цитата ответа над текстом (внутри пузыря)
        REAL chipH = m.rc.empty() ? 0 : FS(26);       // чипы реакций под пузырём
        REAL metaLine = oneLine ? 0 : FS(17);         // время отдельной строкой снизу, если не поместилось рядом
        REAL bubH = FS(7) + replyH + th + metaLine + FS(8);
        bool joined = lastMe == (int)m.me && m.at - lastAt < 5 * 60000.0;  // подряд от одного - плотнее
        items.push_back({3, (int)i, joined ? L"j" : L"", bubH + (joined ? FS(3) : FS(8)) + chipH, inner + tPad * 2, oneLine, metaW});
        lastMe = m.me; lastAt = m.at;
    }
    }  // конец пересборки раскладки (иначе items взят из кэша)
    ULONGLONG nowDel = GetTickCount64();
    auto effH = [&](const It& it) -> REAL {  // во время удаления слот сообщения схлопывается за ~300 мс, остальные сразу занимают место
        if (it.kind == 3 && it.mi >= 0) {
            auto f = g_dmDelAnim.find(msgs[it.mi].id);
            if (f != g_dmDelAnim.end()) { REAL cp = min(1.0f, (REAL)(nowDel - f->second) / 300.0f); cp = cp * cp * (3 - 2 * cp); return it.h * (1 - cp); }
        }
        return it.h;
    };
    REAL total = 0;
    for (auto& it : items) total += effH(it);
    g_dTotal = total;
    REAL maxScroll = max(0.0f, total - view.Height);
    g_dMaxScroll = maxScroll;
    { g_dmMsgOff.clear(); REAL off = 0; for (auto& it : items) { if (it.kind == 3 && it.mi >= 0 && msgs[it.mi].id > 0) g_dmMsgOff[msgs[it.mi].id] = off; off += effH(it); } }  // смещения сообщений сверху контента - для перехода по цитате
    if (g_dScrollTo > maxScroll) g_dScrollTo = maxScroll; if (g_dScrollTo < 0) g_dScrollTo = 0;
    if (g_dScroll > maxScroll) g_dScroll = maxScroll;
    if (more && !g_dmMoreBusy && g_dScroll >= maxScroll - FS(2) && maxScroll > 0) {  // докрутили до верха - подгрузить раньше
        g_dmMoreBusy = true;
        long long first = 0; for (auto& m : msgs) if (m.id > 0) { first = m.id; break; }
        if (first) dmLoad(peer, first);
    }
    g.SetClip(view);
    REAL y = total < view.Height ? view.Y : view.GetBottom() - total + g_dScroll;
    double now = gNowMs();
    dwBatchBegin();  // весь текст ленты - одним BeginDraw/EndDraw (а не десятками за кадр): снимает главный тормоз прокрутки
    for (auto& it : items) {
        REAL h = effH(it);
        if (y + h < view.Y || y > view.GetBottom()) { y += h; continue; }
        if (it.kind == 0) {  // заметка: сколько хранится переписка
            std::wstring t = T(L"Переписка хранится 7 дней");
            REAL w = textW(g, t.c_str(), &ft) + FS(24);
            RectF r(view.X + (view.Width - w) / 2, y + FS(6), w, FS(22));
            fillRound(g, cbOn ? Color(185, 12, 13, 17) : withA(P.text, 14), r, FS(11));
            drawTextIn(g, t.c_str(), &ft, cbOn ? withA(P.text, 200) : P.muted, r, 1);
        } else if (it.kind == 1) {
            RectF r(view.X + (view.Width - FS(170)) / 2, y + FS(4), FS(170), FS(28));
            gBtn(g, P, g_dHits, g_dHotH, r, g_dmMoreBusy ? T(L"Загрузка…") : T(L"Показать раньше"), DA_MORE, 0, &fs);
        } else if (it.kind == 2) {  // дата посередине между тонкими линиями
            REAL w = textW(g, it.day.c_str(), &fd) + FS(20), cy = y + h / 2;
            Pen lp(withA(P.text, 22), 1.0f);
            g.DrawLine(&lp, view.X + FS(8), cy, view.X + (view.Width - w) / 2 - FS(6), cy);
            g.DrawLine(&lp, view.X + (view.Width + w) / 2 + FS(6), cy, view.GetRight() - FS(8), cy);
            if (cbOn) fillRound(g, Color(185, 12, 13, 17), RectF(view.X + (view.Width - w) / 2, cy - FS(10), w, FS(20)), FS(10));  // на фоне - подложка под дату
            drawTextIn(g, it.day.c_str(), &fd, cbOn ? withA(P.text, 210) : P.muted, RectF(view.X + (view.Width - w) / 2, y, w, h), 1);
        } else if (it.kind == 3) {
            auto& m = msgs[it.mi];
            bool joined = !it.day.empty();
            REAL replyH = m.rp ? FS(20) : 0, chipH = m.rc.empty() ? 0 : FS(26);
            REAL by = y + (joined ? FS(1) : FS(5)), bh = h - (joined ? FS(3) : FS(8)) - chipH;  // пузырь без зоны чипов
            RectF b(m.me ? view.GetRight() - it.w - FS(2) : view.X + FS(2), by, it.w, bh);
            // зоны нажатия сообщения регистрируем только в видимой области чата: сообщение, прокрученное выше view, иначе клало бы зону в шапку и перекрывало кнопки (кисточка/булавка) - gHitAt берёт последнюю зону
            bool rowVis = by + bh > view.Y && by < view.GetBottom();
            if (g_dmAppear.count(m.id)) {  // новое сообщение мягко въезжает со своей стороны (один лёгкий переезд, без качания)
                REAL ap = min(1.0f, (REAL)(GetTickCount64() - g_dmAppear[m.id]) / DM_APP_MS);
                const REAL c1 = 1.15f, c3 = c1 + 1;  // easeOutBack: мягкий доезд с небольшим переездом
                REAL e = 1 + c3 * powf(ap - 1, 3) + c1 * powf(ap - 1, 2);
                b.X += (m.me ? 1 : -1) * (1 - e) * FS(34);  // текст и всё внутри считаются от b.X - едут вместе с пузырём
            }
            if (g_dmDelAnim.count(m.id)) {  // удаляется - распыление на частицы вместо пузыря
                REAL dp = min(1.0f, (REAL)(GetTickCount64() - g_dmDelAnim[m.id]) / DM_DEL_MS);
                auto ai = g_dmDelAnchor.find(m.id);  // место фиксируется на первом кадре: частицы доигрывают на месте, верхние тем временем опускаются
                if (ai == g_dmDelAnchor.end()) ai = g_dmDelAnchor.emplace(m.id, PointF(b.X, b.Y)).first;
                RectF ab(ai->second.X, ai->second.Y, b.Width, b.Height);
                dmDissolve(g, ab, m.me, dp, m.id, m.txt, tPx, tPad, cbOn);
                y += h; continue;
            }
            if (rowVis && m.id > 0) gHit(g_dHits, RectF(view.X, by, view.Width, bh), DA_MSG, std::to_wstring(m.id));  // невидимая зона во всю ширину: взять/тянуть выделение можно и мимо пузыря (пузырь и чипы добавляются позже и перекрывают для точных кликов)
            {   // пузыри: цвет и прозрачность под текущий фон чата (своё / входящее), обводка - из таблицы
                Color bMe, bThem, bBrd; cbBubColors(bMe, bThem, bBrd);
                fillRound(g, m.me ? bMe : bThem, b, FS(12));
                strokeRound(g, bBrd, 1.0f, b, FS(12));
            }
            REAL selP = 0;  // прогресс анимации выделения этого сообщения 0..1
            if (g_dmSelMode) { ULONGLONG t0 = g_dmSelAnim.count(m.id) ? g_dmSelAnim[m.id] : 0; REAL p = t0 ? min(1.0f, (REAL)(GetTickCount64() - t0) / DM_SEL_MS) : 1.0f; p = p * p * (3 - 2 * p); selP = dmSelHas(m.id) ? p : 0; }
            if (selP > 0) fillRound(g, withA(P.accent, (BYTE)(55 * selP)), b, FS(12));  // выделенное - акцентная подсветка
            if (g_dmFlash == m.id) {  // подсветка сообщения (переход по цитате/закрепу, ответ) - волны затухают
                REAL fp = (REAL)(GetTickCount64() - g_dmFlashAt) / DM_HL_MS;
                if (fp >= 1) g_dmFlash = 0;
                else {
                    REAL env = fabsf(sinf(fp * 3.14159265f * DM_HL_PULSES)) * (1 - fp);
                    Color hc = DM_HL_CUSTOM ? Color(255, DM_HL_R, DM_HL_G, DM_HL_B) : P.accent;
                    if (DM_HL_FILL) fillRound(g, withA(hc, (BYTE)(DM_HL_FILL * env)), b, FS(12));
                    if (DM_HL_EDGE) strokeRound(g, withA(hc, (BYTE)(DM_HL_EDGE * env)), FS(DM_HL_EDGEW), b, FS(12));
                }
            }
            Color tc(255, 236, 238, 242);  // текст сообщений - светлый в обоих пузырях
            REAL ty = b.Y + FS(7);
            RectF qRect; bool hasQ = false;  // область цитаты ответа - кликабельна (переход к сообщению)
            if (m.rp) {  // цитата ответа над текстом
                qRect = RectF(b.X + tPad - FS(2), ty - FS(2), b.Width - tPad * 2 + FS(4), FS(20)); hasQ = true;
                REAL qx = b.X + tPad;
                Pen ql(Color(170, 236, 238, 242), FS(2)); ql.SetStartCap(LineCapRound); ql.SetEndCap(LineCapRound);
                g.DrawLine(&ql, qx, ty + FS(1), qx, ty + FS(15));
                std::wstring who = m.rpd ? std::wstring(T(L"сообщение удалено")) : (m.rpm ? std::wstring(T(L"Вы")) : g_dmNick) + L": " + m.rpt;
                emoLine(g, who, ft, Color(200, 236, 238, 242), qx + FS(8), ty, b.Width - tPad * 2 - FS(8), FS(13));  // превью с нашими смайликами
                ty += replyH;
            }
            { EmoK ek(emoMsgK(m.txt, tPx)); dwDraw(g, m.txt, RectF(b.X + tPad, ty, b.Width - tPad * 2, 10000), tPx, tc, true, 0, false, &view); }
            std::wstring tm = (m.id < 0 ? std::wstring(L"…") : gTime(m.at)) + (m.ed ? std::wstring(L"  ") + T(L"изм.") : std::wstring());
            REAL ckW = m.me ? FS(17) : 0;
            REAL metaY = it.one ? ty : b.GetBottom() - FS(18);  // время: на строке текста (коротко) или отдельной строкой снизу
            drawTextIn(g, tm.c_str(), &fm, Color(185, 236, 238, 242), RectF(b.X + tPad, metaY, b.Width - tPad * 2 - ckW, FS(16)), 2);
            if (m.me && m.id > 0) {  // одна галочка - дошло до сервера, две - друг прочитал
                bool rd = m.id <= readId;
                Pen ck(Color(205, 236, 238, 242), FS(1.4f));  // как в макете: прочитано - две галочки того же цвета
                ck.SetStartCap(LineCapRound); ck.SetEndCap(LineCapRound); ck.SetLineJoin(LineJoinRound);
                REAL cx = b.GetRight() - tPad - FS(13), cy = metaY + FS(9);
                auto tick = [&](REAL x) { PointF p[3] = {PointF(x, cy), PointF(x + FS(2.8f), cy + FS(2.8f)), PointF(x + FS(7.5f), cy - FS(3.2f))}; g.DrawLines(&ck, p, 3); };
                tick(cx);
                if (rd) tick(cx + FS(4.5f));
            }
            if (!m.rc.empty()) {  // чипы реакций под пузырём
                REAL ry = b.GetBottom() + FS(3), rx = b.X;
                for (auto& rr : m.rc) {
                    std::wstring cnt = std::to_wstring(rr.n);
                    REAL ew = dwWidth(rr.e, FS(13)), cw = textW(g, cnt.c_str(), &ft);
                    RectF chip(rx, ry, ew + cw + FS(16), FS(22));
                    fillRound(g, rr.mine ? withA(P.accent, 70) : (cbOn ? Color(150, 20, 22, 28) : P.chip), chip, FS(11));
                    if (rowVis) gHit(g_dHits, chip, DA_REACT, std::to_wstring(m.id) + L"|" + rr.e);
                    dwDraw(g, rr.e, RectF(chip.X + FS(6), chip.Y, ew + FS(2), chip.Height), FS(13), tc, false, 0, false, &view, 1);
                    drawTextIn(g, cnt.c_str(), &ft, tc, RectF(chip.X + FS(8) + ew, chip.Y, cw + FS(4), chip.Height), 0);
                    rx += chip.Width + FS(6);
                }
            }
            if (rowVis && m.id > 0) gHit(g_dHits, b, DA_MSG, std::to_wstring(m.id));  // зона ПКМ (меню) и двойного клика (ответ)
            if (rowVis && hasQ && m.rp && !m.rpd && !g_dmSelMode) gHit(g_dHits, qRect, DA_GOTO, std::to_wstring(m.rp));  // клик по цитате - перейти к тому сообщению (поверх DA_MSG)
            if (g_dmSelMode && m.id > 0) {  // кружок-галочка с внутренней стороны пузыря
                bool on = dmSelHas(m.id);
                REAL modeP = min(1.0f, (REAL)(GetTickCount64() - g_dmSelModeAt) / DM_SEL_MS); modeP = modeP * modeP * (3 - 2 * modeP);
                REAL cr = FS(9), slide = (1 - modeP) * FS(10) * (m.me ? 1 : -1);
                REAL ccx = (m.me ? b.X - FS(13) : b.GetRight() + FS(13)) + slide, ccy = b.Y + bh / 2;
                RectF cc(ccx - cr, ccy - cr, cr * 2, cr * 2);
                Pen op(withA(P.text, (BYTE)(120 * modeP)), FS(1.6f)); g.DrawEllipse(&op, cc);  // контур всегда
                if (selP > 0) {  // заливка и галочка растут от selP
                    REAL fr = cr * selP; RectF fc(ccx - fr, ccy - fr, fr * 2, fr * 2);
                    SolidBrush ab(withA(P.accent, (BYTE)(255 * modeP))); g.FillEllipse(&ab, fc);
                    if (selP > 0.35f) { Pen ck(Color((BYTE)(255 * modeP), 255, 255, 255), FS(1.8f)); ck.SetStartCap(LineCapRound); ck.SetEndCap(LineCapRound); ck.SetLineJoin(LineJoinRound);
                        PointF p[3] = {PointF(ccx - FS(4), ccy), PointF(ccx - FS(1), ccy + FS(3.5f)), PointF(ccx + FS(4.5f), ccy - FS(3))}; g.DrawLines(&ck, p, 3); }
                }
            }
        } else if (it.kind == 4) {  // пропущенное приглашение в группу - карточка с золотой кромкой
            auto& m = msgs[it.mi];
            RectF c(view.X + FS(2), y + FS(6), min(view.Width - FS(4), FS(320)), h - FS(12));
            bool cardVis = c.GetBottom() > view.Y && c.Y < view.GetBottom();  // зону кнопки регистрируем только в видимой области (как у сообщений)
            bool raid = m.txt == L"r";
            REAL bandH = raid ? FS(30) : 0, oy = raid ? bandH : 0;  // в рейде - сверху полоса с пояснением, текст ниже
            if (cbOn) fillRound(g, Color(214, 16, 18, 23), c, FS(12));  // на фоне - плотная подложка, иначе картинка просвечивает
            glassCard(g, P, c, FS(12));  // серое стекло, как карточки программы
            {   // всё, что у края, - по скруглению карточки, внутри рамки
                GraphicsPath cp; roundPath(cp, c.X + 0.5f, c.Y + 0.5f, c.Width - 1, c.Height - 1, FS(12) - 0.5f);
                Region old; g.GetClip(&old); g.SetClip(&cp, CombineModeIntersect);
                {   // мягкий блик сверху вниз по всей карточке
                    LinearGradientBrush sh(PointF(0, c.Y), PointF(0, c.GetBottom()), P.dark ? Color(14, 255, 255, 255) : Color(30, 255, 255, 255), Color(0, 255, 255, 255));
                    g.FillRectangle(&sh, c);
                }
                if (raid) {  // шапка: стекло чуть светлее, снизу тонкая линия
                    RectF bd(c.X, c.Y, c.Width, bandH);
                    LinearGradientBrush lg(PointF(0, bd.Y), PointF(0, bd.GetBottom()), P.dark ? Color(22, 255, 255, 255) : Color(14, 0, 0, 0),
                                           P.dark ? Color(10, 255, 255, 255) : Color(6, 0, 0, 0));
                    g.FillRectangle(&lg, bd);
                    LinearGradientBrush ln(PointF(bd.X, 0), PointF(bd.GetRight(), 0), withA(P.text, 34), withA(P.text, 8));
                    g.FillRectangle(&ln, bd.X, bd.GetBottom() - 1.0f, bd.Width, 1.0f);
                    REAL dx = c.X + FS(18), dy = bd.Y + bandH / 2;  // золотая точка-маячок
                    fillCircle(g, withA(FR_GOLD, 55), dx, dy, FS(5));
                    fillCircle(g, FR_GOLD, dx, dy, FS(2.6f));
                    Font fr(g_ffSemi, FS(11.5f), g_semiStyle, UnitPixel);
                    drawTextFit(g, T(L"Приглашение поступило, пока ты был в рейде"), &fr, withA(P.text, 225), RectF(c.X + FS(30), bd.Y, c.Width - FS(42), bandH), 0);
                }
                SolidBrush sb(FR_GOLD); g.FillRectangle(&sb, c.X, c.Y, FS(3), c.Height);  // золотая полоса слева во всю высоту
                g.SetClip(&old);
            }
            drawTextIn(g, T(L"Приглашение в группу"), &ft, withA(FR_GOLD, 230), RectF(c.X + FS(16), c.Y + oy + FS(10), c.Width - FS(30), FS(16)), 0);
            drawTextFit(g, (L"«" + m.gn + L"»").c_str(), &fg, P.text, RectF(c.X + FS(16), c.Y + oy + FS(27), c.Width - FS(30), FS(22)), 0);
            if (!raid) {
                wchar_t sub[200];
                swprintf(sub, 200, T(L"Пришло в %ls"), gTime(m.at).c_str());
                drawTextIn(g, sub, &fs, P.muted, RectF(c.X + FS(16), c.Y + FS(50), c.Width - FS(30), FS(18)), 0);
            }
            RectF br(c.X + FS(16), c.GetBottom() - FS(42), FS(130), FS(30));
            if (m.g == 1 || m.g == 4) gBtn(g, P, g_dHits, g_dHotH, br, T(L"Вступить"), DA_JOIN, 3, &fb, std::to_wstring(m.id), !cardVis);
            else if (m.g == 2) gBtn(g, P, g_dHits, g_dHotH, RectF(br.X, br.Y, FS(160), br.Height), T(L"Открыть группу"), DA_GROUP, 0, &fb, L"", !cardVis);
            else {
                const wchar_t* why = m.g == 3 ? T(L"Группа заполнена") : m.g == 5 ? T(L"Приглашение отменено") : T(L"Группа расформирована");
                drawTextIn(g, why, &fs, withA(P.muted, 220), RectF(br.X, br.Y, c.Width - FS(30), br.Height), 0);
            }
        } else if (it.kind == 6) {  // строка от программы: приглашение устарело / отозвано
            auto& m = msgs[it.mi];
            if (cbOn) fillRound(g, Color(185, 12, 13, 17), RectF(view.X + FS(22), y + FS(1), view.Width - FS(44), h - FS(2)), FS(10));
            dwDraw(g, m.txt, RectF(view.X + FS(30), y + FS(4), view.Width - FS(60), h - FS(6)), FS(12), Color(255, 255, 138, 138), true, 1, false, &view);
        } else if (it.kind == 5) {  // моё приглашение, пока друг был в рейде
            auto& m = msgs[it.mi];
            wchar_t t[240];
            if (m.txt == L"r") swprintf(t, 240, T(L"Вы пригласили в группу «%ls». Друг был в рейде, приглашение ждёт его здесь. %ls"), m.gn.c_str(), gTime(m.at).c_str());
            else swprintf(t, 240, T(L"Вы пригласили в группу «%ls». Друг не ответил за 5 минут. %ls"), m.gn.c_str(), gTime(m.at).c_str());
            if (cbOn) fillRound(g, Color(185, 12, 13, 17), RectF(view.X + FS(22), y + FS(2), view.Width - FS(44), h - FS(2)), FS(10));
            dwDraw(g, t, RectF(view.X + FS(30), y + FS(6), view.Width - FS(60), h - FS(8)), FS(12), cbOn ? withA(P.text, 200) : P.muted, true, 1, false, &view);
        }
        y += h;
    }
    dwBatchEnd(g);  // отрисовать весь собранный текст ленты одним заходом
    g.ResetClip();
    if (hasPin) { gHit(g_dHits, pinBar, DA_PINBAR); gHit(g_dHits, pinX, DA_UNPIN); }  // зоны плашки закрепа - последними, поверх зон сообщений (клик по всей плашке переходит к закреплённому, крестик открепляет)
    if (cbOn && msgs.empty() && !loading) fillRound(g, Color(185, 12, 13, 17), RectF(view.X + FS(30), view.Y + view.Height / 2 - FS(2), view.Width - FS(60), FS(36)), FS(12));
    if (loading && msgs.empty()) drawTextIn(g, T(L"Загрузка…"), &fs, P.muted, view, 1);
    else if (msgs.empty()) drawTextIn(g, T(L"Сообщений пока нет. Напишите первым."), &fs, P.muted, RectF(view.X, view.Y + FS(30), view.Width, view.Height - FS(30)), 1);
    // всплывающее сообщение
    if (!g_dToast.empty() && GetTickCount64() - g_dToastAt < 4000) {
        RectF tr(chat.X + FS(20), chat.Y + FS(10), chat.Width - FS(40), FS(30));
        fillRound(g, withA(P.accent, 70), tr, FS(9));
        drawTextIn(g, g_dToast.c_str(), &fs, P.text, tr, 1);
    }
    // поле ввода: смайлики, отправить, счётчик
    REAL iy = chat.GetBottom() - FS(10) - inH;
    RectF in(chat.X + FS(12), iy, chat.Width - FS(24) - FS(52), inH);
    bool canWrite = haveRow;
    if (g_dmSelMode) {  // режим выделения: вместо поля ввода - панель «Удалить (N) / Отмена»
        if (g_dwEd) ShowWindow(g_dwEd, SW_HIDE);
        RectF bar(chat.X + FS(12), iy, chat.Width - FS(24), inH);
        fillRound(g, cbOn ? Color(230, 16, 18, 23) : withA(P.card, 244), bar, FS(12));
        int n = (int)g_dmSel.size();
        wchar_t cap[80]; swprintf(cap, 80, L"%ls: %d", T(L"Выделено"), n);
        drawTextIn(g, cap, &ft, P.text, RectF(bar.X + FS(14), bar.Y, FS(140), bar.Height), 0);
        RectF cb(bar.GetRight() - FS(102), bar.Y + FS(6), FS(94), bar.Height - FS(12));  // «Отмена»
        gBtn(g, P, g_dHits, g_dHotH, cb, T(L"Отмена"), DA_SELCANCEL, 0, &fs);
        wchar_t dl[64]; swprintf(dl, 64, L"%ls (%d)", T(L"Удалить"), n);
        RectF db(cb.X - FS(138), bar.Y + FS(6), FS(130), bar.Height - FS(12));  // «Удалить (N)» - красная
        gBtn(g, P, g_dHits, g_dHotH, db, dl, DA_SELDEL, 2, &fs, L"", n == 0);
    } else {
    fillRound(g, cbOn ? Color(255, P.chip.GetR(), P.chip.GetG(), P.chip.GetB()) : P.chip, in, FS(12));  // на фоне - плотное, как само поле ввода
    if ((g_dmReply || g_dmEditId) && canWrite) {  // баннер ответа/правки над полем ввода
        RectF rb(in.X, iy - FS(34), in.Width + FS(48), FS(30));
        fillRound(g, cbOn ? Color(214, 16, 18, 23) : withA(P.card, 242), rb, FS(9));
        SolidBrush ac(P.accent); g.FillRectangle(&ac, rb.X + FS(4), rb.Y + FS(5), FS(3), rb.Height - FS(10));
        std::wstring head = g_dmEditId ? std::wstring(T(L"Изменение сообщения")) : std::wstring(T(L"Ответ"));
        std::wstring body; long long tid = g_dmEditId ? g_dmEditId : g_dmReply;
        accLock(); for (auto& o : g_dmMsgs) if (o.id == tid) { body = o.txt; break; } accUnlock();
        drawTextIn(g, head.c_str(), &ft, P.accent, RectF(rb.X + FS(12), rb.Y + FS(3), rb.Width - FS(44), FS(13)), 0);
        emoLine(g, body, fs, P.muted, rb.X + FS(12), rb.Y + FS(15), rb.Width - FS(44), FS(13));  // превью с нашими смайликами, не квадратики
        RectF cxr(rb.GetRight() - FS(28), rb.Y + (rb.Height - FS(24)) / 2, FS(24), FS(24));
        bool hx = g_dHotH.act == DA_EDCANCEL; if (hx) fillRound(g, P.hover, cxr, FS(7));
        Pen xp(hx ? P.text : P.muted, FS(1.5f)); REAL ccx = cxr.X + cxr.Width / 2, ccy = cxr.Y + cxr.Height / 2, dd = FS(4);
        g.DrawLine(&xp, ccx - dd, ccy - dd, ccx + dd, ccy + dd); g.DrawLine(&xp, ccx - dd, ccy + dd, ccx + dd, ccy - dd);
        gHit(g_dHits, cxr, DA_EDCANCEL);
    }
    if (g_dwEd) {
        ShowWindow(g_dwEd, canWrite ? SW_SHOW : SW_HIDE);
        MoveWindow(g_dwEd, (int)(in.X + FS(14)), (int)(in.Y + FS(12)), (int)(in.Width - FS(60)), (int)FS(27), TRUE);
    }
    if (canWrite) {
        RectF eb(in.GetRight() - FS(40), in.Y + FS(7), FS(32), FS(30));
        bool he = g_dHotH.act == DA_EMOJI || (g_gEmo && g_emoOwner == g_dw);
        if (he) fillRound(g, Color(255, 37, 45, 59), eb, FS(8));
        gHit(g_dHits, eb, DA_EMOJI);
        gSmileIcon(g, eb, he);
        int len = g_dwEd ? GetWindowTextLengthW(g_dwEd) : 0;
        if (len > 250) {
            wchar_t c[16]; swprintf(c, 16, L"%d", 300 - len);
            drawTextIn(g, c, &ft, len >= 300 ? P.bad : P.muted, RectF(in.GetRight() - FS(78), in.Y, FS(34), in.Height), 2);
        }
        RectF sb(in.GetRight() + FS(8), iy + FS(2), FS(40), FS(40));  // круглая кнопка отправки со стрелкой
        bool hs = g_dHotH.act == DA_SEND;
        gHit(g_dHits, sb, DA_SEND);
        fillCircle(g, hs ? Color(255, 128, 124, 130) : Color(255, 110, 106, 110), sb.X + sb.Width / 2, sb.Y + sb.Height / 2, sb.Width / 2);  // как в макете: серый круг, белая стрелка
        Pen ap(Color(255, 255, 255, 255), FS(2));
        ap.SetStartCap(LineCapRound); ap.SetEndCap(LineCapRound); ap.SetLineJoin(LineJoinRound);
        REAL cx = sb.X + sb.Width / 2, cy = sb.Y + sb.Height / 2;
        g.DrawLine(&ap, cx, cy + FS(7), cx, cy - FS(7));
        PointF arr[3] = {PointF(cx - FS(6), cy - FS(1)), PointF(cx, cy - FS(7)), PointF(cx + FS(6), cy - FS(1))};
        g.DrawLines(&ap, arr, 3);
    } else {
        drawTextIn(g, T(L"Переписка доступна только с друзьями"), &fs, P.muted, in, 1);
    }
    }  // конец обычного поля ввода (не в режиме выделения)
    if (!g_dmSelMode) {  // кнопка «вниз»: к концу переписки, если пролистано вверх; появляется и исчезает с анимацией
        bool want = g_dScrollTo > FS(DM_DN_SHOW) && g_dMaxScroll > FS(8);
        REAL tg = want ? 1.0f : 0.0f;
        if (fabsf(g_dDownK - tg) > 0.001f) { g_dDownK += (tg - g_dDownK) * 0.22f; if (fabsf(g_dDownK - tg) < 0.01f) g_dDownK = tg; SetTimer(w, 16, 16, nullptr); }
        if (g_dDownK > 0.01f) {
            REAL e = g_dDownK, sc = 0.5f + 0.5f * e;  // проявление + лёгкий рост
            REAL rad = FS(DM_DN_RAD) * sc;
            REAL cx = DM_DN_POS == 0 ? view.X + FS(DM_DN_DX) : DM_DN_POS == 2 ? view.GetRight() - FS(DM_DN_DX) : view.X + view.Width / 2;
            REAL cy = view.GetBottom() - FS(DM_DN_DY);
            RectF cbx(cx - rad, cy - rad, rad * 2, rad * 2);
            bool hot = g_dHotH.act == DA_DOWN;
            if (DM_DN_SHADOW && DM_DN_SH_A) fillCircle(g, Color((BYTE)(DM_DN_SH_A * e), 0, 0, 0), cx, cy + FS(DM_DN_SH_DY), rad);
            fillCircle(g, withA(Color(255, DM_DN_BG_R, DM_DN_BG_G, DM_DN_BG_B), (BYTE)(DM_DN_BG_A * e)), cx, cy, rad);
            if (DM_DN_BORDER) { Pen rp(withA(hot ? P.accent : Color(255, DM_DN_BD_R, DM_DN_BD_G, DM_DN_BD_B), (BYTE)(DM_DN_BD_A * e)), FS(DM_DN_BD_W)); g.DrawEllipse(&rp, cx - rad, cy - rad, rad * 2, rad * 2); }
            Pen ap(withA(hot ? P.accent : Color(255, DM_DN_ARR_R, DM_DN_ARR_G, DM_DN_ARR_B), (BYTE)(DM_DN_ARR_A * e)), FS(DM_DN_ARR_W)); ap.SetStartCap(LineCapRound); ap.SetEndCap(LineCapRound); ap.SetLineJoin(LineJoinRound);
            REAL d = FS(DM_DN_ARR_S) * sc;
            PointF arr[3] = {PointF(cx - d, cy - d * 0.5f), PointF(cx, cy + d * 0.7f), PointF(cx + d, cy - d * 0.5f)};  // шеврон вниз
            g.DrawLines(&ap, arr, 3);
            if (e > 0.5f) gHit(g_dHits, cbx, DA_DOWN);
        }
    }
    if (g_dHotH.act == DA_BADGE && !g_dHotH.arg.empty()) {  // подсказка у значка: название одним фоном, описание - другим
        const std::wstring& k = g_dHotH.arg;
        bdTipDraw(g, bdTitle(k), bdDesc(k), g_dHotH.r, W0);
    }
    if (g_dmTabDrop && !g_dmTabs.empty() && moreRc.Width > 0) {  // выпадающий список всех открытых диалогов
        REAL dw = FS(252), rowH = FS(40);
        REAL dx = moreRc.GetRight() - dw; if (dx + dw > W0 - pad) dx = W0 - pad - dw; if (dx < pad) dx = pad;
        REAL dy = moreRc.GetBottom() + FS(4), dh = g_dmTabs.size() * rowH + FS(8);
        RectF dr(dx, dy, dw, dh);
        fillRound(g, Color(120, 0, 0, 0), RectF(dr.X, dr.Y + FS(3), dr.Width, dr.Height), FS(12));
        fillRound(g, Color(252, 24, 27, 34), dr, FS(12));
        strokeRound(g, withA(P.text, 40), 1.0f, dr, FS(12));
        REAL ry = dy + FS(4);
        for (size_t i = 0; i < g_dmTabs.size(); ++i) {
            auto& tb = g_dmTabs[i]; bool act = tb.id == peer, hot = g_dHotH.act == DA_TAB && g_dHotH.arg == tb.id;
            RectF rr(dx + FS(4), ry, dw - FS(8), rowH);
            if (act) fillRound(g, withA(P.accent, 34), rr, FS(8)); else if (hot) fillRound(g, withA(P.text, 18), rr, FS(8));
            RectF av(rr.X + FS(7), rr.Y + FS(8), FS(24), FS(24)); frAvatar(g, P, tabAv[i], tb.nick, av, nullptr, false);
            RectF xr(rr.GetRight() - FS(32), rr.Y + (rr.Height - FS(22)) / 2, FS(22), FS(22));
            bool hx = g_dHotH.act == DA_TABX && g_dHotH.arg == tb.id;
            if (hx) fillRound(g, withA(P.text, 30), xr, FS(6));
            { Pen xp(hx ? P.text : P.muted, FS(1.4f)); REAL cx = xr.X + xr.Width / 2, cy = xr.Y + xr.Height / 2, d = FS(4); g.DrawLine(&xp, cx - d, cy - d, cx + d, cy + d); g.DrawLine(&xp, cx - d, cy + d, cx + d, cy - d); }
            drawTextFit(g, tb.nick.c_str(), &fb, act ? P.text : withA(P.text, 220), RectF(av.GetRight() + FS(8), rr.Y + FS(11), xr.X - av.GetRight() - FS(12), FS(18)), 0);
            gHit(g_dHits, rr, DA_TAB, tb.id);
            gHit(g_dHits, xr, DA_TABX, tb.id);
            ry += rowH;
        }
    }
    if (!hovTabId.empty() && !g_dmTabDrop)  // мини-профиль друга по наведению на вкладку - поверх всего
        frDrawMiniCard(g, P, allFr, W0, H0, hovTabId, hovTabAv);
}
static LRESULT CALLBACK dEdProc(HWND e, UINT m, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR) {
    if (m == WM_KEYDOWN && wp == VK_RETURN) { dmSend(); return 0; }
    if (m == WM_KEYDOWN && wp == VK_ESCAPE) { waMin(g_dw); return 0; }
    if (m == WM_CHAR && (wp == L'\r' || wp == 27)) return 0;
    LRESULT r = DefSubclassProc(e, m, wp, lp);
    if (m == WM_CHAR) InvalidateRect(g_dw, nullptr, FALSE);
    return r;
}
static void dAct(const GHit& h) {
    switch (h.act) {
    case DA_CLOSE: if (g_cbWnd) DestroyWindow(g_cbWnd); waClose(g_dw); return;  // окошко фона пропадает сразу, без ожидания анимации чата
    case DA_MIN: waMin(g_dw); return;
    case DA_PIN: dmPinSet(!g_dmPin); return;
    case DA_BG: cbShow(h.r); InvalidateRect(g_dw, nullptr, FALSE); return;
    case DA_SEND: dmSend(); return;
    case DA_EMOJI: emoHoverEnter(g_dw, g_dwEd, h.r); return;  // клик по кнопке тоже открывает (панель и так открыта по наведению)
    case DA_MORE: {
        if (g_dmMoreBusy) return;
        long long first = 0;
        accLock(); for (auto& m : g_dmMsgs) if (m.id > 0) { first = m.id; break; } accUnlock();
        if (first) { g_dmMoreBusy = true; dmLoad(g_dmPeer, first); }
        break;
    }
    case DA_JOIN: dmJoinCall("{\"a\":\"join\",\"id\":" + u8(h.arg) + "}"); dToast(T(L"Вступаем в группу…")); break;
    case DA_GROUP: grpShow(); return;
    case DA_PROFILE: if (!g_dmPeer.empty()) frOpenProfile(g_dmPeer); return;
    case DA_MSG: if (g_dmSelMode) { dmSelToggle(_wtoi64(h.arg.c_str())); InvalidateRect(g_dw, nullptr, FALSE); } return;  // в режиме выделения клик отмечает; иначе ничего (ПКМ - меню, двойной - ответ)
    case DA_SELCANCEL: dmSelEnd(); return;
    case DA_SELDEL: {  // удалить все выделенные - окно с галочкой «для всех»
        if (g_dmSel.empty()) { dmSelEnd(); return; }
        int n = (int)g_dmSel.size(); bool all = true;
        wchar_t ttl[96]; swprintf(ttl, 96, L"%ls %d %ls?", T(L"Удалить"), n, ruMsgWord(n));
        if (appConfirmCheck(g_dw, ttl, T(L"Удалить для всех"), true, T(L"Удалить"), true, &all) == 1) dmDelMany(all);
        return;
    }
    case DA_REACT: {  // клик по чипу реакции - снять/поставить
        size_t p = h.arg.find(L'|');
        if (p != std::wstring::npos) dmReactById(_wtoi64(h.arg.c_str()), h.arg.substr(p + 1));
        return;
    }
    case DA_PINBAR: {  // клик по плашке закрепа - промотать к текущему закрепу, затем листнуть к следующему выше (как в Telegram)
        long long cur = dmPinTop();
        if (cur) {
            GHit gg{RectF(), DA_GOTO, std::to_wstring(cur)}; dAct(gg);
            if ((int)g_dmPins.size() > 1) { g_dmPinIdx = (g_dmPinIdx + 1) % (int)g_dmPins.size(); if (g_dw) InvalidateRect(g_dw, nullptr, FALSE); }  // следующий по иерархии (новые сверху -> листаем к более старым)
        }
        return;
    }
    case DA_GOTO: {  // перейти к цитируемому (или закреплённому) сообщению: плавная прокрутка + мягкая вспышка
        long long id = _wtoi64(h.arg.c_str());
        auto f = g_dmMsgOff.find(id);
        REAL to = g_dMaxScroll;  // не загружено (старше истории) - прокрутить к верху, подгрузится само
        if (f != g_dmMsgOff.end()) { to = g_dMaxScroll - f->second + g_dViewH * 0.30f; if (to < 0) to = 0; if (to > g_dMaxScroll) to = g_dMaxScroll;
            dmFlashSet(id); }
        g_dScrollTo = to; if (g_dw) SetTimer(g_dw, 12, 16, nullptr);
        return;
    }
    case DA_DOWN: g_dScrollTo = 0; g_dScrollT0 = 0; if (g_dw) SetTimer(g_dw, 12, 16, nullptr); return;  // к концу переписки - плавно вниз
    case DA_TABAV:
    case DA_TAB: { std::wstring nk; for (auto& t : g_dmTabs) if (t.id == h.arg) { nk = t.nick; break; } g_dmTabDrop = false; dmOpen(h.arg, nk); return; }  // переключить вкладку
    case DA_TABX: dmTabClose(h.arg); return;  // закрыть вкладку
    case DA_TABMORE: g_dmTabDrop = !g_dmTabDrop; if (g_dw) InvalidateRect(g_dw, nullptr, FALSE); return;
    case DA_UNPIN: { long long cur = dmPinTop(); if (cur) dmUnpin(cur); return; }  // открепить текущий показанный закреп
    case DA_EDCANCEL: g_dmEditId = 0; g_dmReply = 0; if (g_dwEd) SetWindowTextW(g_dwEd, L""); InvalidateRect(g_dw, nullptr, FALSE); return;
    }
    InvalidateRect(g_dw, nullptr, FALSE);
}
// меню по правой кнопке на сообщении: полоска реакций + пункты
static void dmMsgMenu(long long mid) {
    DMsg msg; bool found = false;
    accLock(); for (auto& o : g_dmMsgs) if (o.id == mid) { msg = o; found = true; break; } accUnlock();
    if (!found || mid <= 0 || msg.k != 0) return;  // приглашения, системные и неотправленные - без меню
    std::vector<std::wstring> quick;
    for (int i = 0; i < 8 && i < (int)(sizeof(G_EMOJI) / sizeof(G_EMOJI[0])); ++i) quick.push_back(G_EMOJI[i]);
    std::vector<PopItem> it;
    bool canEdit = msg.me && gNowMs() - msg.at <= 600000;  // своё и не позже 10 минут
    PopItem reply; reply.text = T(L"Ответить"); reply.icon = 0xE8CA; it.push_back(reply);
    if (canEdit) { PopItem ed; ed.text = T(L"Изменить"); ed.icon = 0xE70F; it.push_back(ed); }
    bool pinned = false; for (long long p : g_dmPins) if (p == mid) pinned = true;
    PopItem pin; pin.text = pinned ? T(L"Открепить") : T(L"Закрепить"); pin.icon = 0xE718; it.push_back(pin);
    PopItem cp; cp.text = T(L"Копировать текст"); cp.icon = 0xE8C8; it.push_back(cp);
    PopItem sel; sel.text = T(L"Выделить"); sel.icon = 0xE762; it.push_back(sel);
    PopItem del; del.text = T(L"Удалить"); del.icon = 0xE74D; del.danger = true; it.push_back(del);
    int r = appReactMenu(g_dw, quick, it);
    if (r < 0) return;
    if (r < (int)quick.size()) { dmReactById(mid, quick[r]); return; }  // быстрый смайлик
    if (r == (int)quick.size()) {  // «ещё» - полная панель смайликов в режиме реакции
        POINT pt; GetCursorPos(&pt); ScreenToClient(g_dw, &pt);
        g_emoReactFn = dmReactById;  // общий указатель мог быть выставлен группой - вернуть на личку
        gEmojiPanel(RectF((REAL)pt.x, (REAL)pt.y, FS(1), FS(1)), g_dw, nullptr, mid);
        return;
    }
    int idx = r - ((int)quick.size() + 1);
    if (idx < 0 || idx >= (int)it.size()) return;
    const std::wstring lab = it[idx].text;
    if (lab == reply.text) { g_dmReply = mid; g_dmEditId = 0; if (g_dwEd) { SetWindowTextW(g_dwEd, L""); SetFocus(g_dwEd); } dmFlashSet(mid); }
    else if (canEdit && lab == T(L"Изменить")) { g_dmEditId = mid; g_dmReply = 0; if (g_dwEd) { SetWindowTextW(g_dwEd, msg.txt.c_str()); SendMessageW(g_dwEd, EM_SETSEL, (WPARAM)msg.txt.size(), (LPARAM)msg.txt.size()); SetFocus(g_dwEd); } InvalidateRect(g_dw, nullptr, FALSE); }
    else if (lab == pin.text) { if (pinned) dmUnpin(mid); else { int c = appChoice(g_dw, T(L"Закрепить сообщение"), T(L"Закрепить вверху чата только для себя или для вас обоих?"), T(L"Для всех"), false, T(L"Для меня")); if (c == 1) dmPinCall(mid, true); else if (c == 0) dmPinCall(mid, false); } }
    else if (lab == cp.text) frCopyText(msg.txt);
    else if (lab == sel.text) dmSelStart(mid);  // режим выделения нескольких сообщений
    else if (lab == del.text) { bool all = true; if (appConfirmCheck(g_dw, T(L"Удалить сообщение?"), T(L"Удалить для всех"), true, T(L"Удалить"), true, &all) == 1) dmDelMsg(mid, all); }
}
static LRESULT CALLBACK dwProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    const Pal& P = pal();
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC hdc = BeginPaint(w, &ps); RECT rc; GetClientRect(w, &rc);
        if (!g_dwBufDC || g_dwBufW != rc.right || g_dwBufH != rc.bottom) {  // битмап создаём один раз и держим, пока не сменится размер
            dwFreeBuf();
            g_dwBufDC = CreateCompatibleDC(hdc); g_dwBuf = CreateCompatibleBitmap(hdc, rc.right, rc.bottom);
            g_dwBufOld = SelectObject(g_dwBufDC, g_dwBuf); g_dwBufW = rc.right; g_dwBufH = rc.bottom;
        }
        HDC mdc = g_dwBufDC;
        g_dwDC = mdc; g_dwRc = rc;
        { Graphics g(mdc); g.SetSmoothingMode(SmoothingModeAntiAlias); g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit); dwPaint(w, g); }
        g_dwDC = nullptr;
        BitBlt(hdc, 0, 0, rc.right, rc.bottom, mdc, 0, 0, SRCCOPY); EndPaint(w, &ps);
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_CTLCOLOREDIT: {
        HDC dc = (HDC)wp;
        SetTextColor(dc, RGB(P.text.GetR(), P.text.GetG(), P.text.GetB()));
        SetBkColor(dc, RGB(P.chip.GetR(), P.chip.GetG(), P.chip.GetB()));
        return (LRESULT)g_gBrush;
    }
    case WM_TIMER:
        if (wp == 7) { dmPinTick(); return 0; }
        if (wp == 8) {  // анимация выделения
            ULONGLONG now = GetTickCount64(); bool busy = (now - g_dmSelModeAt < (ULONGLONG)DM_SEL_MS);
            for (auto& kv : g_dmSelAnim) if (now - kv.second < (ULONGLONG)DM_SEL_MS) { busy = true; break; }
            InvalidateRect(w, nullptr, FALSE);
            if (!busy) KillTimer(w, 8);
            return 0;
        }
        if (wp == 10) {  // долгое нажатие по сообщению - включаем выделение и тянем
            KillTimer(w, 10);
            if (g_dmPressMid && (GetAsyncKeyState(VK_LBUTTON) & 0x8000)) {
                long long mid = g_dmPressMid; g_dmPressMid = 0;
                dmSelStart(mid); g_dmDragSel = true; g_dmDragAdd = true; SetCapture(w);
            } else g_dmPressMid = 0;
            return 0;
        }
        if (wp == 9) {  // анимация удаления: по концу убираем сообщения
            ULONGLONG now = GetTickCount64(); bool busy = false;
            std::vector<long long> done;
            for (auto& kv : g_dmDelAnim) { if (now - kv.second >= (ULONGLONG)DM_DEL_MS) done.push_back(kv.first); else busy = true; }
            if (!done.empty()) {
                accLock();
                for (long long id : done) { for (size_t i = 0; i < g_dmMsgs.size(); ++i) if (g_dmMsgs[i].id == id) { g_dmMsgs.erase(g_dmMsgs.begin() + i); break; } g_dmDelAnim.erase(id); g_dmDelSrc.erase(id); g_dmDelAnchor.erase(id); }
                accUnlock();
            }
            InvalidateRect(w, nullptr, FALSE);
            if (!busy) KillTimer(w, 9);
            return 0;
        }
        if (wp == 11) {  // анимация въезда новых сообщений
            InvalidateRect(w, nullptr, FALSE);
            if (g_dmAppear.empty()) KillTimer(w, 11);
            return 0;
        }
        if (wp == 12) {  // плавный доезд скролла к цели: экспоненциальное сглаживание, привязанное ко времени (а не к числу кадров - ровно при любом fps)
            REAL d = g_dScrollTo - g_dScroll;
            if (fabsf(d) < 0.5f) { g_dScroll = g_dScrollTo; KillTimer(w, 12); g_dScrollT0 = 0; }
            else {
                ULONGLONG now2 = GetTickCount64();
                REAL dt = g_dScrollT0 ? (REAL)(now2 - g_dScrollT0) : 16.0f; g_dScrollT0 = now2;
                if (dt > 80) dt = 80;  // был долгий провал кадра - не прыгать разом
                g_dScroll += d * (1 - expf(-dt / 49.0f));  // при 16 мс даёт прежние ~0.28 за кадр, при просадке fps доезжает на столько же по времени
            }
            InvalidateRect(w, nullptr, FALSE);
            return 0;
        }
        if (wp == 15) {  // вспышка сообщения, к которому перешли по цитате - затухает
            if (!g_dmFlash || GetTickCount64() - g_dmFlashAt >= (ULONGLONG)DM_HL_MS) { g_dmFlash = 0; KillTimer(w, 15); }
            InvalidateRect(w, nullptr, FALSE);
            return 0;
        }
        if (wp == 16) { KillTimer(w, 16); InvalidateRect(w, nullptr, FALSE); return 0; }  // анимация появления/исчезания кнопки «вниз» (dwPaint сам доводит и перезаводит таймер, пока не осядет)
        if (wp == 13) {  // автопрокрутка у краёв во время выделения: тянешь вниз/вверх - список листается и выделяет
            if (!(g_dmDragSel && (GetAsyncKeyState(VK_LBUTTON) & 0x8000))) { KillTimer(w, 13); return 0; }
            REAL top = g_dViewY, bot = g_dViewY + g_dViewH, edge = FS(28), dv = 0;
            if (g_dmMouseY < top + edge) dv = top + edge - g_dmMouseY;          // к верху - показать старые
            else if (g_dmMouseY > bot - edge) dv = -(g_dmMouseY - (bot - edge));  // к низу - показать новые
            if (dv != 0) {
                g_dScroll += max(-FS(26), min(FS(26), dv * 0.5f));
                if (g_dScroll < 0) g_dScroll = 0; if (g_dScroll > g_dMaxScroll) g_dScroll = g_dMaxScroll;
                g_dScrollTo = g_dScroll;
                InvalidateRect(w, nullptr, FALSE); UpdateWindow(w);  // пересобрать g_dHits под новым скроллом
                int h2 = gHitAt(g_dHits, g_dmMouseX, g_dmMouseY);
                if (h2 >= 0 && g_dHits[h2].act == DA_MSG) dmSelSet(_wtoi64(g_dHits[h2].arg.c_str()), g_dmDragAdd);
            }
            return 0;
        }
        if (wp == 14) {  // средняя кнопка мыши: тянешь от точки нажатия - лист листается (как в браузере)
            if (!g_dmMidPan) { KillTimer(w, 14); return 0; }
            REAL dy = g_dmMouseY - g_dmMidY0;
            if (fabsf(dy) > FS(10)) {
                REAL sp = (dy > 0 ? dy - FS(10) : dy + FS(10)) * 0.12f;  // ниже точки - к новым (меньше scroll)
                g_dScroll -= sp; if (g_dScroll < 0) g_dScroll = 0; if (g_dScroll > g_dMaxScroll) g_dScroll = g_dMaxScroll;
                g_dScrollTo = g_dScroll;
                InvalidateRect(w, nullptr, FALSE);
            }
            return 0;
        }
        if (GetForegroundWindow() == w || (g_gEmo && g_emoOwner == w)) g_dmFastUntil = max((ULONGLONG)g_dmFastUntil, GetTickCount64() + 3000);
        InvalidateRect(w, nullptr, FALSE);
        return 0;
    case WM_ACTIVATE:
        if (LOWORD(wp) != WA_INACTIVE) {  // открыли чат - непрочитанное от этого друга снято
            bool had = false;
            accLock(); auto it = g_dmU.find(g_dmPeer); if (it != g_dmU.end()) { g_dmU.erase(it); had = true; } accUnlock();
            if (had) {
                std::wstring peer = g_dmPeer;
                accPush([peer]() { std::string r; apiCall(L"POST", L"/a/dm", "{\"a\":\"read\",\"peer\":\"" + u8(peer) + "\"}", &r); });
                dmSyncTotals();
            }
            if (g_dwEd) SetFocus(g_dwEd);
        }
        break;
    case WM_MOUSEMOVE: {
        REAL x = (short)LOWORD(lp), y = (short)HIWORD(lp);
        g_dmMouseX = x; g_dmMouseY = y;
        int h = gHitAt(g_dHits, x, y);
        if (g_dmDragSel && (wp & MK_LBUTTON)) {  // протягивание выделения по сообщениям
            if (h >= 0 && g_dHits[h].act == DA_MSG) dmSelSet(_wtoi64(g_dHits[h].arg.c_str()), g_dmDragAdd);
            SetTimer(w, 13, 30, nullptr);  // у краёв - автопрокрутка
            return 0;
        }
        if (g_dmPressMid && (abs((int)x - g_dmPressX) > (int)FS(6) || abs((int)y - g_dmPressY) > (int)FS(6))) {  // зажал и потянул - включить выделение сразу, не дожидаясь долгого нажатия
            long long mid = g_dmPressMid; g_dmPressMid = 0; KillTimer(w, 10);
            dmSelStart(mid); g_dmDragSel = true; g_dmDragAdd = true; SetCapture(w);
            if (h >= 0 && g_dHits[h].act == DA_MSG) dmSelSet(_wtoi64(g_dHits[h].arg.c_str()), true);  // отметить и то, куда тянем
            return 0;
        }
        GHit nh = h >= 0 ? g_dHits[h] : GHit{RectF(), -1, L""};
        if (nh.act != g_dHotH.act || nh.arg != g_dHotH.arg) { g_dHotH = nh; InvalidateRect(w, nullptr, FALSE); }
        if (nh.act == DA_EMOJI) emoHoverEnter(g_dw, g_dwEd, nh.r);  // панель смайликов открывается по наведению
        SetCursor(LoadCursorW(nullptr, h >= 0 && nh.act != DA_NONE && nh.act != DA_MSG ? IDC_HAND : IDC_ARROW));
        TRACKMOUSEEVENT t = {sizeof(t), TME_LEAVE, w, 0}; TrackMouseEvent(&t);
        return 0;
    }
    case WM_LBUTTONUP:
        if (g_dmPressMid) { KillTimer(w, 10); g_dmPressMid = 0; }  // отпустил до срабатывания - обычный клик
        if (g_dmDragSel) { g_dmDragSel = false; ReleaseCapture(); KillTimer(w, 13); }
        return 0;
    case WM_MBUTTONDOWN:  // средняя кнопка - автопрокрутка как в браузере: клик включает, ещё клик выключает
        if (g_dmMidPan) { g_dmMidPan = false; ReleaseCapture(); KillTimer(w, 14); }
        else { g_dmMidPan = true; g_dmMidY0 = (short)HIWORD(lp); g_dmMouseY = (short)HIWORD(lp); g_dmMouseX = (short)LOWORD(lp); SetCapture(w); SetTimer(w, 14, 16, nullptr); }
        InvalidateRect(w, nullptr, FALSE);
        return 0;
    case WM_MBUTTONUP: return 0;  // отпускание колёсика ничего не делает - режим держится до повторного клика
    case WM_SETCURSOR: if ((HWND)wp == w && LOWORD(lp) == HTCLIENT) return TRUE; break;  // над полем ввода - его курсор
    case WM_MOUSELEAVE: g_dHotH.act = -1; InvalidateRect(w, nullptr, FALSE); return 0;
    case WM_MOUSEWHEEL: {  // плавный инерционный скролл: двигаем цель, к ней доезжаем по таймеру 12
        if (g_dmMidPan) { g_dmMidPan = false; ReleaseCapture(); KillTimer(w, 14); }  // крутанул колесо - выйти из автопрокрутки
        g_dScrollTo += (REAL)GET_WHEEL_DELTA_WPARAM(wp) / WHEEL_DELTA * FS(90);
        if (g_dScrollTo < 0) g_dScrollTo = 0;
        if (g_dScrollTo > g_dMaxScroll) g_dScrollTo = g_dMaxScroll;
        SetTimer(w, 12, 16, nullptr);
        return 0;
    }
    case WM_LBUTTONDBLCLK: {  // двойной клик по сообщению - ответить
        if (g_dmMidPan) { g_dmMidPan = false; ReleaseCapture(); KillTimer(w, 14); return 0; }
        if (g_dmPressMid) { KillTimer(w, 10); g_dmPressMid = 0; }  // двойной клик - не долгое нажатие
        int h = gHitAt(g_dHits, (short)LOWORD(lp), (short)HIWORD(lp));
        if (g_dmSelMode && h >= 0 && g_dHits[h].act == DA_MSG) { long long mid = _wtoi64(g_dHits[h].arg.c_str()); bool ns = !dmSelHas(mid); dmSelSet(mid, ns); g_dmDragSel = true; g_dmDragAdd = ns; SetCapture(w); return 0; }
        if (h >= 0 && g_dHits[h].act == DA_MSG) { long long mid = _wtoi64(g_dHits[h].arg.c_str()); g_dmReply = mid; g_dmEditId = 0; if (g_dwEd) SetFocus(g_dwEd); dmFlashSet(mid); return 0; }
        if (h >= 0 && g_dHits[h].act != DA_NONE && g_dHits[h].act != DA_MSG) { GHit hit = g_dHits[h]; dAct(hit); }
        return 0;
    }
    case WM_LBUTTONDOWN: {
        if (g_dmMidPan) { g_dmMidPan = false; ReleaseCapture(); KillTimer(w, 14); return 0; }  // клик гасит автопрокрутку (сам клик не действует)
        int h = gHitAt(g_dHits, (short)LOWORD(lp), (short)HIWORD(lp));
        if (g_dmTabDrop) {  // открыт список вкладок: клик мимо вкладок/списка - закрыть его
            int a = h >= 0 ? g_dHits[h].act : -1;
            if (a != DA_TAB && a != DA_TABAV && a != DA_TABX && a != DA_TABMORE) { g_dmTabDrop = false; InvalidateRect(w, nullptr, FALSE); return 0; }
        }
        bool inHeader = (short)HIWORD(lp) < (int)g_dViewY;  // выше области сообщений - шапка (тянет окно, а не выделяет)
        if (!inHeader && g_dmSelMode && h >= 0 && g_dHits[h].act == DA_MSG) {  // выделение: клик отмечает, протягивание выделяет цепочкой
            long long mid = _wtoi64(g_dHits[h].arg.c_str()); bool ns = !dmSelHas(mid);
            dmSelSet(mid, ns); g_dmDragSel = true; g_dmDragAdd = ns; SetCapture(w);
            return 0;
        }
        if (!inHeader && !g_dmSelMode && h >= 0 && g_dHits[h].act == DA_MSG) {  // вне режима: зажатие на сообщении включает выделение
            g_dmPressMid = _wtoi64(g_dHits[h].arg.c_str()); g_dmPressX = (short)LOWORD(lp); g_dmPressY = (short)HIWORD(lp);
            SetTimer(w, 10, DM_HOLD_MS, nullptr);
            return 0;
        }
        if (h < 0 || g_dHits[h].act == DA_NONE || g_dHits[h].act == DA_MSG) {
            if (inHeader || (short)HIWORD(lp) < (int)FS(66)) { ReleaseCapture(); SendMessageW(w, WM_NCLBUTTONDOWN, HTCAPTION, 0); }  // шапка или верх окна - тянем окно
            return 0;
        }
        GHit hit = g_dHits[h];
        dAct(hit);
        return 0;
    }
    case WM_RBUTTONDOWN: {  // правый клик по сообщению - меню (реакции, ответ, правка, закреп, копировать, удалить)
        if (g_dmMidPan) { g_dmMidPan = false; ReleaseCapture(); KillTimer(w, 14); return 0; }  // клик гасит автопрокрутку
        int h = gHitAt(g_dHits, (short)LOWORD(lp), (short)HIWORD(lp));
        if (h >= 0 && g_dHits[h].act == DA_REACT) {  // ПКМ по чипу реакции - кто поставил и когда
            std::wstring a = g_dHits[h].arg; size_t bar = a.find(L'|'); if (bar != std::wstring::npos) {
                long long mid = _wtoi64(a.substr(0, bar).c_str()); std::wstring em = a.substr(bar + 1);
                RECT an{ (LONG)g_dHits[h].r.X, (LONG)g_dHits[h].r.Y, (LONG)g_dHits[h].r.GetRight(), (LONG)g_dHits[h].r.GetBottom() };
                POINT tl{ an.left, an.top }, br{ an.right, an.bottom }; ClientToScreen(w, &tl); ClientToScreen(w, &br); an = { tl.x, tl.y, br.x, br.y };
                std::wstring peer; accLock(); peer = g_dmPeer; accUnlock();
                reactWhoFetch(false, peer, mid, em, an, w);
            }
            return 0;
        }
        if (h >= 0 && g_dHits[h].act == DA_MSG) dmMsgMenu(_wtoi64(g_dHits[h].arg.c_str()));
        else if (h >= 0 && (g_dHits[h].act == DA_TAB || g_dHits[h].act == DA_TABAV)) frFriendMenu(g_dHits[h].arg, g_dw);  // ПКМ по вкладке - меню друга, как в списке
        return 0;
    }
    case WM_RWHO_SHOW: reactWhoShow(w); return 0;  // список «кто поставил реакцию» готов - показать
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE) {
            if (g_dmMidPan) { g_dmMidPan = false; ReleaseCapture(); KillTimer(w, 14); return 0; }  // Esc выходит из автопрокрутки
            if (g_dmSelMode) { dmSelEnd(); return 0; }
            if (g_dmEditId || g_dmReply) { g_dmEditId = 0; g_dmReply = 0; if (g_dwEd) SetWindowTextW(g_dwEd, L""); InvalidateRect(w, nullptr, FALSE); return 0; }
            ShowWindow(w, SW_MINIMIZE);
        }
        if (wp == VK_DELETE && g_dmSelMode && !g_dmSel.empty()) { GHit h{RectF(), DA_SELDEL, L""}; dAct(h); return 0; }  // Delete - удалить выделенные
        return 0;
    case WM_MOVE: cbFollow(); break;
    case WM_DESTROY:
        KillTimer(w, 13); KillTimer(w, 14); KillTimer(w, 15); KillTimer(w, 16); g_dmMidPan = false; g_dmDragSel = false; g_dmFlash = 0; g_dDownK = 0; g_dmMsgOff.clear(); g_dmLayItems.clear(); g_dmLaySig = 0;
        if (g_cbWnd) DestroyWindow(g_cbWnd);
        if (g_gEmo && g_emoOwner == w) DestroyWindow(g_gEmo);
        g_dw = g_dwEd = nullptr;
        g_dmPin = false;  // закрыли чат - закреп снят (новое окно откроется обычным)
        accLock(); g_dmPeer.clear(); g_dmMsgs.clear(); g_dmLast = 0; g_dmRt = 0; g_dmPins.clear(); g_dmPinIdx = 0; g_dmReadId = 0; accUnlock();
        g_dmReply = 0; g_dmEditId = 0;
        g_dmSelMode = false; g_dmSel.clear(); g_dmSelAnim.clear(); g_dmDelAnim.clear(); g_dmDelSrc.clear(); g_dmDelAnchor.clear(); g_dmAppear.clear(); g_dmSeen.clear(); g_dmAppInit = false; g_dmPressMid = 0; g_dmDragSel = false;
        accLock(); g_dmConfirm.clear(); accUnlock();
        dwFreeBuf();
        g_dmFastUntil = 0;
        g_dmTabs.clear(); g_dmTabDrop = false; g_dmTabDropK = 0;
        return 0;
    }
    return DefWindowProcW(w, msg, wp, lp);
}
static void dmOpen(const std::wstring& id, const std::wstring& nick) {
    if (id.empty()) return;
    {   // список вкладок: если диалога нет - добавить (сверх максимума вытесняем самый старый)
        bool found = false;
        for (auto& t : g_dmTabs) if (t.id == id) { if (!nick.empty()) t.nick = nick; found = true; break; }
        if (!found) { if ((int)g_dmTabs.size() >= DM_TAB_MAX) g_dmTabs.erase(g_dmTabs.begin()); g_dmTabs.push_back({id, nick}); }
    }
    g_dmTabDrop = false;
    bool same;
    accLock();
    same = g_dw && g_dmPeer == id;
    if (!same) { g_dmPeer = id; g_dmMsgs.clear(); g_dmLast = 0; g_dmRt = 0; g_dmPins.clear(); g_dmPinIdx = 0; g_dmReadId = 0; g_dmMore = false; g_dmReply = 0; g_dmEditId = 0; g_dmSelMode = false; g_dmSel.clear(); g_dmDelAnim.clear(); g_dmDelSrc.clear(); g_dmDelAnchor.clear(); g_dmAppear.clear(); g_dmSeen.clear(); g_dmConfirm.clear(); g_dmAppInit = false; g_dmFlash = 0; g_dDownK = 0; g_dmMsgOff.clear(); g_dmLayItems.clear(); g_dmLaySig = 0; }
    g_dmU.erase(id);
    accUnlock();
    g_dmNick = nick;
    dmSyncTotals();
    g_dmFastUntil = GetTickCount64() + 20000;
    if (!same) { g_dmLoading = true; g_dmMoreBusy = false; g_dScroll = 0; g_dScrollTo = 0; g_dScrollT0 = 0; g_dToast.clear(); dmLoad(id, 0); if (g_cbWnd) DestroyWindow(g_cbWnd); cbLoad(id); }
    if (g_dw) {
        wchar_t t[120]; swprintf(t, 120, L"Lockstep - %ls", nick.c_str());
        SetWindowTextW(g_dw, t);
        if (!same && g_dwEd) SetWindowTextW(g_dwEd, L"");
        if (IsIconic(g_dw)) ShowWindow(g_dw, SW_RESTORE); else ShowWindow(g_dw, SW_SHOWNORMAL);
        SetForegroundWindow(g_dw);  // закреплённое окно остаётся поверх всех и прозрачным
        InvalidateRect(g_dw, nullptr, FALSE);
        return;
    }
    gEnsureGdi();
    wchar_t t[120]; swprintf(t, 120, L"Lockstep - %ls", nick.c_str());
    g_dw = gMakeWnd(L"LockstepChat_horr1zzon", dwProc, t, DW_W, DW_H, g_frWnd && IsWindowVisible(g_frWnd) ? nullptr : nullptr);
    if (!g_dw) return;
    if (g_frWnd && IsWindowVisible(g_frWnd)) {  // рядом с окном друзей, справа (если влезает)
        RECT fr, wr, wa; GetWindowRect(g_frWnd, &fr); GetWindowRect(g_dw, &wr);
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
        int ww = wr.right - wr.left, x = fr.right + (int)FS(10);
        if (x + ww > wa.right) x = fr.left - ww - (int)FS(10);
        if (x >= wa.left) SetWindowPos(g_dw, nullptr, x, fr.top, 0, 0, SWP_NOSIZE | SWP_NOZORDER);
    }
    g_dwEd = gMakeEdit(g_dw, 300, dEdProc);
    emoEditAttach(g_dwEd);  // смайлики в поле ввода цветные
    {   // поле - шрифтом Segoe UI: Windows подставит смайлики
        static HFONT ef = CreateFontW(-(int)FS(15), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
        SendMessageW(g_dwEd, WM_SETFONT, (WPARAM)ef, TRUE);
    }
    SetTimer(g_dw, 1, 500, nullptr);
    waIn(g_dw);
    ShowWindow(g_dw, SW_SHOWNORMAL);
    SetForegroundWindow(g_dw);
    SetFocus(g_dwEd);
}
static void dmTabClose(const std::wstring& id) {  // закрыть вкладку: если активная - перейти на соседнюю; если последняя - закрыть окно
    size_t idx = SIZE_MAX;
    for (size_t i = 0; i < g_dmTabs.size(); ++i) if (g_dmTabs[i].id == id) { idx = i; break; }
    if (idx == SIZE_MAX) return;
    std::wstring cur; accLock(); cur = g_dmPeer; accUnlock();
    bool wasActive = (id == cur);
    g_dmTabs.erase(g_dmTabs.begin() + idx);
    if (g_dmTabs.empty()) { if (g_dw) DestroyWindow(g_dw); return; }
    if (wasActive) { size_t ni = idx < g_dmTabs.size() ? idx : g_dmTabs.size() - 1; dmOpen(g_dmTabs[ni].id, g_dmTabs[ni].nick); }
    else if (g_dw) InvalidateRect(g_dw, nullptr, FALSE);
}
// сигнал принёс новое: перерисовать чат, метки и кнопку друзей; новое сообщение в свёрнутом чате - мигнуть в панели задач
static void ntDmCheck();
static void dmOnUpdate(int newMsgs) {
    ntDmCheck();  // новое сообщение от друга - карточка справа снизу
    {   // удалённые у собеседника сообщения: та же анимация распыления, что у автора (или сразу убрать, если чат закрыт)
        std::vector<long long> inc;
        accLock(); inc.swap(g_dmDelInc); accUnlock();
        for (long long id : inc) {
            accLock();
            bool present = false; for (auto& o : g_dmMsgs) if (o.id == id) { present = true; break; }
            if (present && !g_dmDelAnim.count(id)) {
                if (g_dw) { g_dmDelAnim[id] = GetTickCount64(); SetTimer(g_dw, 9, 16, nullptr); }  // таймер 9 уберёт по концу анимации
                else for (size_t i = 0; i < g_dmMsgs.size(); ++i) if (g_dmMsgs[i].id == id) { g_dmMsgs.erase(g_dmMsgs.begin() + i); break; }  // чат закрыт - анимировать негде
            }
            accUnlock();
        }
    }
    LONG n = 0, inv = 0;
    accLock(); for (auto& u : g_dmU) { n += u.second.n; inv += u.second.inv; } accUnlock();
    (void)n; (void)inv;
    if (g_dw) {
        InvalidateRect(g_dw, nullptr, FALSE);
        if (newMsgs > 0 && GetForegroundWindow() != g_dw) { FLASHWINFO fi = {sizeof(fi), g_dw, FLASHW_TRAY | FLASHW_TIMERNOFG, 3, 0}; FlashWindowEx(&fi); }
    }
    if (g_frWnd) InvalidateRect(g_frWnd, nullptr, FALSE);
    if (g_hwnd) InvalidateRect(g_hwnd, nullptr, FALSE);
}
