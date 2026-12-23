// ============================================================================
// Единая панель оверлеев: ОКНО-ПОВЕРХНОСТЬ (единое целое вместо трёх окон)
// ----------------------------------------------------------------------------
// Три оверлея (таймер g_hwnd, друзья g_frStrip, рейд g_rsStrip) остаются отдельными
// окнами ТОЛЬКО для ввода (клики, прокрутка, перетаскивание, меню). В режиме склейки
// их содержимое выводится почти прозрачным (альфа 2), поэтому окна ловят мышь, но на
// экране не видны. Видимую «цельную карточку» рисует одно слоёное окно g_mwWnd: оно
// складывает уже готовые кадры секций (g_ovBits/g_stBits/g_rsBits) встык в один битмап.
// Так исчезают межоконные швы и субпиксельные стыки, а весь ввод секций работает как был.
// Окно-поверхность сквозное (WS_EX_TRANSPARENT): клики проходят сквозь него на окна секций.
// ============================================================================

static HWND g_mwWnd = nullptr;
static HDC g_mwDC = nullptr;
static HBITMAP g_mwDib = nullptr;
static void* g_mwBits = nullptr;
static int g_mwW = 0, g_mwH = 0;

static LRESULT CALLBACK mwProc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    if (m == WM_NCHITTEST) return HTTRANSPARENT;  // клики сквозь поверхность - ввод на окнах секций
    return DefWindowProcW(w, m, wp, lp);
}

struct MwSeg { int which; HWND wnd; const BYTE* bits; int bw, bh; RECT rc; };

// Собрать отмеченные и видимые секции склейки с их готовыми кадрами и экранными прямоугольниками.
static int mergeSegs(MwSeg out[3]) {
    if (!cfg.mergeDock) return 0;
    // Поверхность-композитор работает только когда таймер на экране (виден и не скрыт).
    // Таймер скрыт -> поверхность не собираем: оставшиеся секции рисуются обычными окнами (друзья — главный).
    if (g_timerHidden || !(g_hwnd && IsWindowVisible(g_hwnd))) return 0;
    bool vis[3] = {g_hwnd && IsWindowVisible(g_hwnd) && !g_timerHidden,
                   g_frStrip && IsWindowVisible(g_frStrip),
                   g_rsStrip && IsWindowVisible(g_rsStrip) && !g_rsHidden};
    bool chk[3] = {cfg.mergeTimer != 0, cfg.mergeFriends != 0, cfg.mergeRaid != 0};
    HWND wnd[3] = {g_hwnd, g_frStrip, g_rsStrip};
    const BYTE* bits[3] = {(const BYTE*)g_ovBits, (const BYTE*)g_stBits, (const BYTE*)g_rsBits};
    int bw[3] = {W, g_stW, g_rsW}, bh[3] = {H, g_stH, g_rsH};
    int n = 0;
    for (int id = 0; id < 3; ++id) {
        if (!chk[id] || !vis[id] || !bits[id] || bw[id] <= 0 || bh[id] <= 0) continue;
        RECT r;
        if (!GetWindowRect(wnd[id], &r)) continue;
        out[n++] = {id, wnd[id], bits[id], bw[id], bh[id], r};
    }
    return n;
}

// true, когда секция входит в единый блок (>= 2 секций) - тогда её собственное окно выводится невидимо.
static bool mergeHideSection(int which) {
    MwSeg s[3];
    int n = mergeSegs(s);
    if (n < 2) return false;
    for (int i = 0; i < n; ++i)
        if (s[i].which == which) return true;
    return false;
}

// Собрать единый кадр блока из кадров секций и вывести его в окно-поверхность.
// Вызывается после рендера любой секции; при n < 2 блока нет - поверхность прячется.
static void mergeCompose() {
    MwSeg seg[3];
    int n = mergeSegs(seg);
    // Состав блока сменился (секцию скрыли/сняли/показали): форсим перерисовку всех секций.
    // Без этого секция, вышедшая из блока, остаётся выведенной почти прозрачной (альфа 2) и «пропадает».
    static int prevMask = -1;
    int mask = 0;
    if (n >= 2) for (int i = 0; i < n; ++i) mask |= (1 << seg[i].which);
    if (mask != prevMask) { prevMask = mask; g_pnForce = true; g_stSig.clear(); g_rsSig.clear(); g_dirty = true; }
    if (n < 2) {
        if (g_mwWnd && IsWindowVisible(g_mwWnd)) ShowWindow(g_mwWnd, SW_HIDE);
        return;
    }
    RECT blk = seg[0].rc;
    for (int i = 1; i < n; ++i) UnionRect(&blk, &blk, &seg[i].rc);
    int bw = blk.right - blk.left, bh = blk.bottom - blk.top;
    if (bw <= 0 || bh <= 0 || bw > 20000 || bh > 20000) return;

    HDC sdc = GetDC(nullptr);
    if (!g_mwWnd) {
        static bool reg = false;
        if (!reg) {
            WNDCLASSEXW wc = {};
            wc.cbSize = sizeof(wc);
            wc.lpfnWndProc = mwProc;
            wc.hInstance = g_inst;
            wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
            wc.lpszClassName = L"LockstepMergeSurface_horr1zzon";
            RegisterClassExW(&wc);
            reg = true;
        }
        g_mwWnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
                                  L"LockstepMergeSurface_horr1zzon", L"", WS_POPUP, 0, 0, 10, 10, nullptr, nullptr, g_inst, nullptr);
        if (!g_mwWnd) { ReleaseDC(nullptr, sdc); return; }
    }
    if (!g_mwDC) g_mwDC = CreateCompatibleDC(sdc);
    if (!g_mwDib || g_mwW != bw || g_mwH != bh) {
        if (g_mwDib) DeleteObject(g_mwDib);
        BITMAPINFO bi = {};
        bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
        bi.bmiHeader.biWidth = bw;
        bi.bmiHeader.biHeight = -bh;
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        bi.bmiHeader.biCompression = BI_RGB;
        g_mwDib = CreateDIBSection(sdc, &bi, DIB_RGB_COLORS, &g_mwBits, nullptr, 0);
        g_mwW = bw;
        g_mwH = bh;
    }
    if (!g_mwDib) { ReleaseDC(nullptr, sdc); return; }

    memset(g_mwBits, 0, (size_t)bw * bh * 4);
    BYTE* dst0 = (BYTE*)g_mwBits;
    for (int i = 0; i < n; ++i) {
        int ox = seg[i].rc.left - blk.left;  // блок = объединение секций, поэтому ox, oy >= 0
        int oy = seg[i].rc.top - blk.top;
        if (ox < 0 || oy < 0) continue;
        int sw = seg[i].bw, sh = seg[i].bh;
        if (ox + sw > bw) sw = bw - ox;  // страховка, если окно секции на пиксель разошлось с кадром
        if (oy + sh > bh) sh = bh - oy;
        if (sw <= 0 || sh <= 0) continue;
        int srcStride = seg[i].bw * 4;
        for (int y = 0; y < sh; ++y)
            memcpy(dst0 + (size_t)(oy + y) * bw * 4 + (size_t)ox * 4,
                   seg[i].bits + (size_t)y * srcStride, (size_t)sw * 4);
    }

    POINT pos = {blk.left, blk.top}, src0 = {0, 0};
    SIZE sz = {bw, bh};
    BLENDFUNCTION bf = {AC_SRC_OVER, 0, (BYTE)lround(cfg.opacity * 2.55 * g_fade * mergeToggleFade()), AC_SRC_ALPHA};  // перелив на момент переключения мастера
    HGDIOBJ old = SelectObject(g_mwDC, g_mwDib);
    UpdateLayeredWindow(g_mwWnd, sdc, &pos, &sz, g_mwDC, &src0, 0, &bf, ULW_ALPHA);
    SelectObject(g_mwDC, old);
    if (!IsWindowVisible(g_mwWnd)) ShowWindow(g_mwWnd, SW_SHOWNOACTIVATE);
    ReleaseDC(nullptr, sdc);
}
