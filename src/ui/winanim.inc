// ---------- анимации окон (12.12): появление, закрытие, сворачивание ----------
// Появление: прозрачность 0 -> 1 и подъём на 10 px за 200 мс (по таймеру, программа не ждёт).
// Закрытие и сворачивание: за 140 мс окно гаснет и чуть опускается; всё это время сообщения обрабатываются
// (снег, оверлеи и таймер идут дальше), потом окно закрывается или сворачивается уже невидимым - без мигания.
// Окна со своей плавностью (окно сообщения, вход, уведомления, меню) этим не пользуются.
struct WaIn { ULONGLONG t0; POINT base; bool hadLayered; int dy; };
static std::map<HWND, WaIn> g_waIn;
static const UINT_PTR WA_TIMER = 0x7A11;
// своя прозрачность окна (13.12, закреп чата): анимации гаснут и появляются от неё, а не от полной непрозрачности
struct WaAlpha { BYTE a; bool added; };
static std::map<HWND, WaAlpha> g_waAlpha;
static BYTE waBase(HWND w) { auto it = g_waAlpha.find(w); return it == g_waAlpha.end() ? 255 : it->second.a; }
static int waDy(HWND w, int px) { UINT d = GetDpiForWindow(w); return MulDiv(px, d ? d : 96, 96); }
static void waEnd(HWND w, bool keepAlpha0 = false) {
    auto it = g_waIn.find(w);
    if (it == g_waIn.end()) return;
    KillTimer(w, WA_TIMER);
    if (IsWindow(w)) {
        SetWindowPos(w, nullptr, it->second.base.x, it->second.base.y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        if (!keepAlpha0) {
            BYTE b = waBase(w);
            SetLayeredWindowAttributes(w, 0, b, LWA_ALPHA);
            if (b == 255 && !it->second.hadLayered) SetWindowLongPtrW(w, GWL_EXSTYLE, GetWindowLongPtrW(w, GWL_EXSTYLE) & ~(LONG_PTR)WS_EX_LAYERED);
        }
    }
    g_waIn.erase(it);
}
static void CALLBACK waTick(HWND w, UINT, UINT_PTR, DWORD) {
    auto it = g_waIn.find(w);
    if (it == g_waIn.end() || !IsWindow(w)) { KillTimer(w, WA_TIMER); if (it != g_waIn.end()) g_waIn.erase(it); return; }
    double t = (double)(GetTickCount64() - it->second.t0) / 200.0;
    if (t >= 1) { waEnd(w); return; }
    double e = 1 - pow(1 - t, 3);  // easeOutCubic
    SetLayeredWindowAttributes(w, 0, (BYTE)lround(waBase(w) * e), LWA_ALPHA);
    SetWindowPos(w, nullptr, it->second.base.x, it->second.base.y + (int)lround(it->second.dy * (1 - e)), 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}
// ---- место окон (12.12): каждое окно открывается там, где его оставили (config.ini [windows], ключ - класс окна).
// Окна, которые тянут за края (профиль), помнят и размер. Окно вне экранов (монитор отключили) - подвигается в видимую область.
static bool waSizable(HWND) { return false; }  // 13.12: профиль постоянного размера - размер не запоминается
// окно, открытое над другим видимым окном («Мои стили», ввод названия, смена ника из настроек), встаёт по центру этого окна, место не запоминается
static bool waOwned(HWND w) { HWND o = GetWindow(w, GW_OWNER); return o && o != g_hwnd && IsWindowVisible(o); }
static int waDpi(HWND w) { UINT d = GetDpiForWindow(w); return d ? (int)d : 96; }
static void waPosSave(HWND w) {
    if (!w || !IsWindow(w) || IsIconic(w) || waOwned(w)) return;
    RECT r; GetWindowRect(w, &r);
    auto it = g_waIn.find(w);
    if (it != g_waIn.end()) OffsetRect(&r, it->second.base.x - r.left, it->second.base.y - r.top);
    MONITORINFO mi = {sizeof(mi)};
    if (GetMonitorInfoW(MonitorFromRect(&r, MONITOR_DEFAULTTONEAREST), &mi) && EqualRect(&r, &mi.rcWork)) return;  // развёрнуто во весь экран - не запоминаем
    wchar_t k[96], v[64];
    GetClassNameW(w, k, 96);
    int d = waDpi(w);  // размер - в пикселях при 96 DPI: при другом масштабе Windows окно не сожмётся ниже своего минимума
    swprintf(v, 64, L"%ld,%ld,%d,%d", r.left, r.top, MulDiv(r.right - r.left, 96, d), MulDiv(r.bottom - r.top, 96, d));
    WritePrivateProfileStringW(L"windows", k, v, g_cfgPath);
}
static void waPosLoad(HWND w) {
    if (waOwned(w)) return;
    wchar_t k[96], v[64];
    GetClassNameW(w, k, 96);
    GetPrivateProfileStringW(L"windows", k, L"", v, 64, g_cfgPath);
    int x, y, cw, ch;
    if (!v[0] || swscanf(v, L"%d,%d,%d,%d", &x, &y, &cw, &ch) != 4) return;
    RECT cur; GetWindowRect(w, &cur);
    int ww = cur.right - cur.left, hh = cur.bottom - cur.top;
    if (waSizable(w) && cw >= 200 && ch >= 150) { int d = waDpi(w); ww = MulDiv(cw, d, 96); hh = MulDiv(ch, d, 96); }  // сохранено при 96 DPI - пересчёт под текущий масштаб
    RECT r = {x, y, x + ww, y + hh};
    MONITORINFO mi = {sizeof(mi)};
    GetMonitorInfoW(MonitorFromRect(&r, MONITOR_DEFAULTTONEAREST), &mi);
    RECT wa = mi.rcWork;
    ww = min(ww, (int)(wa.right - wa.left)); hh = min(hh, (int)(wa.bottom - wa.top));
    x = max((int)wa.left, min(x, (int)wa.right - ww));
    y = max((int)wa.top, min(y, (int)wa.bottom - hh));
    SetWindowPos(w, nullptr, x, y, ww, hh, SWP_NOZORDER | SWP_NOACTIVATE);
}
static LRESULT CALLBACK waSub(HWND w, UINT m, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR) {
    if (m == WM_EXITSIZEMOVE) waPosSave(w);
    if (m == WM_DESTROY) { waPosSave(w); g_waAlpha.erase(w); RemoveWindowSubclass(w, waSub, id); }
    return DefSubclassProc(w, m, wp, lp);
}
// вызывать сразу перед первым ShowWindow нового окна
static void waIn(HWND w) {
    if (!w || IsWindowVisible(w) || g_waIn.count(w)) return;
    waPosLoad(w);
    SetWindowSubclass(w, waSub, 0x7A12, 0);
    LONG_PTR ex = GetWindowLongPtrW(w, GWL_EXSTYLE);
    WaIn a;
    a.hadLayered = (ex & WS_EX_LAYERED) != 0;
    a.dy = waDy(w, 10);
    RECT r; GetWindowRect(w, &r);
    a.base = {r.left, r.top};
    a.t0 = GetTickCount64();
    if (!a.hadLayered) SetWindowLongPtrW(w, GWL_EXSTYLE, ex | WS_EX_LAYERED);
    SetLayeredWindowAttributes(w, 0, 0, LWA_ALPHA);
    SetWindowPos(w, nullptr, a.base.x, a.base.y + a.dy, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    g_waIn[w] = a;
    SetTimer(w, WA_TIMER, 10, waTick);
}
// окно гаснет и опускается; после возврата оно невидимо (прозрачность 0), его можно закрыть или свернуть
static bool g_waOutBusy = false;
static bool waOut(HWND w) {
    if (!w || !IsWindow(w) || !IsWindowVisible(w) || IsIconic(w) || g_waOutBusy) return false;
    waEnd(w);
    g_waOutBusy = true;
    LONG_PTR ex = GetWindowLongPtrW(w, GWL_EXSTYLE);
    BYTE b0 = waBase(w);
    if (!(ex & WS_EX_LAYERED)) { SetWindowLongPtrW(w, GWL_EXSTYLE, ex | WS_EX_LAYERED); SetLayeredWindowAttributes(w, 0, b0, LWA_ALPHA); }
    RECT r; GetWindowRect(w, &r);
    int dy = waDy(w, 8);
    ULONGLONG t0 = GetTickCount64();
    for (;;) {
        if (!IsWindow(w)) break;
        double t = (double)(GetTickCount64() - t0) / 80.0;  // закрытие/сворачивание быстрее - окно закрывается почти сразу
        if (t > 1) t = 1;
        double e = t * t * (3 - 2 * t);
        SetLayeredWindowAttributes(w, 0, (BYTE)lround(b0 * (1 - e)), LWA_ALPHA);
        SetWindowPos(w, nullptr, r.left, r.top + (int)lround(dy * e), 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        if (t >= 1) break;
        MSG m;
        bool quit = false;
        while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) {
            if (m.message == WM_QUIT) { PostQuitMessage((int)m.wParam); quit = true; break; }
            // пока окно гаснет, его самого не трогаем мышью и клавиатурой
            if ((m.hwnd == w || IsChild(w, m.hwnd)) && ((m.message >= WM_MOUSEFIRST && m.message <= WM_MOUSELAST) || (m.message >= WM_KEYFIRST && m.message <= WM_KEYLAST))) continue;
            TranslateMessage(&m);
            DispatchMessageW(&m);
        }
        if (quit) break;
        MsgWaitForMultipleObjects(0, nullptr, FALSE, 8, QS_ALLINPUT);
    }
    if (IsWindow(w)) SetWindowPos(w, nullptr, r.left, r.top, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);  // место - прежнее (окно уже невидимо)
    g_waOutBusy = false;
    return IsWindow(w) != 0;
}
// закрыть окно с анимацией; модальное окно сначала возвращает владельцу ввод - иначе Windows на миг
// активирует другое окно и окно настроек мигает
static std::vector<HWND> g_waClosing;  // окна, которые уже гаснут: повторное закрытие (пришло во время анимации) ничего не делает
static void waClose(HWND w) {
    if (!w || !IsWindow(w)) return;
    if (std::find(g_waClosing.begin(), g_waClosing.end(), w) != g_waClosing.end()) return;
    g_waClosing.push_back(w);
    HWND owner = GetWindow(w, GW_OWNER);
    if (owner && !IsWindowEnabled(owner)) { EnableWindow(owner, TRUE); }
    EnumThreadWindows(GetCurrentThreadId(), [](HWND c, LPARAM lp) -> BOOL {  // прикреплённые к окну (фон чата, выбор) пропадают сразу
        if (GetWindow(c, GW_OWNER) == (HWND)lp && IsWindowVisible(c)) ShowWindow(c, SW_HIDE);
        return TRUE;
    }, (LPARAM)w);
    waOut(w);
    g_waClosing.erase(std::remove(g_waClosing.begin(), g_waClosing.end(), w), g_waClosing.end());
    if (IsWindow(w)) DestroyWindow(w);
}
// свернуть с анимацией; после сворачивания окно снова непрозрачное
static void waMin(HWND w) {
    if (!w || !IsWindow(w)) return;
    bool had = (GetWindowLongPtrW(w, GWL_EXSTYLE) & WS_EX_LAYERED) != 0;
    bool done = waOut(w);
    ShowWindow(w, SW_MINIMIZE);
    if (done && IsWindow(w)) {
        BYTE b = waBase(w);
        SetLayeredWindowAttributes(w, 0, b, LWA_ALPHA);
        if (!had && b == 255) SetWindowLongPtrW(w, GWL_EXSTYLE, GetWindowLongPtrW(w, GWL_EXSTYLE) & ~(LONG_PTR)WS_EX_LAYERED);
    }
}
// задать окну постоянную прозрачность (255 - непрозрачное); во время анимации появления - применится в её конце
static void waSetAlpha(HWND w, BYTE a) {
    if (!w || !IsWindow(w)) return;
    LONG_PTR ex = GetWindowLongPtrW(w, GWL_EXSTYLE);
    auto it = g_waAlpha.find(w);
    bool added = it != g_waAlpha.end() ? it->second.added : !(ex & WS_EX_LAYERED);
    if (a == 255) g_waAlpha.erase(w); else g_waAlpha[w] = {a, added};
    if (g_waIn.count(w) || g_waOutBusy) return;  // идёт анимация - она сама закончит на новой прозрачности
    if (!(ex & WS_EX_LAYERED)) SetWindowLongPtrW(w, GWL_EXSTYLE, ex | WS_EX_LAYERED);
    SetLayeredWindowAttributes(w, 0, a, LWA_ALPHA);
    if (a == 255 && added) SetWindowLongPtrW(w, GWL_EXSTYLE, GetWindowLongPtrW(w, GWL_EXSTYLE) & ~(LONG_PTR)WS_EX_LAYERED);
}
