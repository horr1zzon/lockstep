// Смайлики Noto (Google, Apache 2.0): свой атлас картинок вместо шрифта Windows - одинаково на Windows 10 и 11.
// Атлас и таблица - tools/emoji_atlas.py (src/emoji/atlas.png -> ресурс 420, src/friends/emoji_tbl.inc).
// В тексте (DirectWrite) смайлик из таблицы заменяется встроенным объектом с картинкой; остальное рисует шрифт.
#include "emoji_tbl.inc"
static Bitmap* g_emoAtlas;
static Bitmap* emoAtlas() {
    static bool tried = false;
    if (g_emoAtlas || tried) return g_emoAtlas;
    tried = true;
    HRSRC r = FindResourceW(g_inst, MAKEINTRESOURCEW(420), (LPCWSTR)RT_RCDATA);
    HGLOBAL gl = r ? LoadResource(g_inst, r) : nullptr;
    if (!gl) return nullptr;
    IStream* st = SHCreateMemStream((const BYTE*)LockResource(gl), SizeofResource(g_inst, r));
    if (!st) return nullptr;
    Bitmap* b = Bitmap::FromStream(st);
    st->Release();
    if (!b || b->GetLastStatus() != Ok) { delete b; return nullptr; }
    g_emoAtlas = b;
    return b;
}
static RectF emoSrc(int i) { return RectF((REAL)(i % EMO_ACOLS) * EMO_CELL, (REAL)(i / EMO_ACOLS) * EMO_CELL, (REAL)EMO_CELL, (REAL)EMO_CELL); }
// смайлик в строке s (с позиции): индекс в таблице и сколько символов занимает (с FE0F); -1 - не наш
static int emoMatch(const wchar_t* s, size_t n, size_t* len) {
    static std::map<UINT, int> idx;
    if (idx.empty())
        for (int i = 0; i < EMO_N; ++i) {
            const wchar_t* e = EMO[i].s;
            UINT cp = IS_HIGH_SURROGATE(e[0]) ? 0x10000 + ((e[0] - 0xD800) << 10) + (e[1] - 0xDC00) : e[0];
            idx[cp] = i;
        }
    if (!n) return -1;
    UINT cp = s[0];
    size_t k = 1;
    if (IS_HIGH_SURROGATE(s[0]) && n > 1 && IS_LOW_SURROGATE(s[1])) { cp = 0x10000 + ((s[0] - 0xD800) << 10) + (s[1] - 0xDC00); k = 2; }
    auto it = idx.find(cp);
    if (it == idx.end()) return -1;
    if (k < n && s[k] == 0x200D) return -1;               // часть составного смайлика - пусть рисует шрифт
    if (k < n && s[k] >= 0xD83C && s[k] <= 0xD83C && n > k + 1 && s[k + 1] >= 0xDFFB && s[k + 1] <= 0xDFFF) return -1;  // цвет кожи
    if (k < n && s[k] == 0xFE0E) return -1;                // явно текстовый вид
    if (k < n && s[k] == 0xFE0F) ++k;
    *len = k;
    return it->second;
}
static int emoWhole(const std::wstring& t) {  // вся строка - один наш смайлик
    size_t l = 0;
    int i = emoMatch(t.c_str(), t.size(), &l);
    return i >= 0 && l == t.size() ? i : -1;
}
static void emoDraw(Graphics& g, int i, const RectF& r, BYTE alpha = 255) {
    Bitmap* a = emoAtlas();
    if (!a || i < 0 || i >= EMO_N) return;
    InterpolationMode im = g.GetInterpolationMode();
    PixelOffsetMode pm = g.GetPixelOffsetMode();
    g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
    g.SetPixelOffsetMode(PixelOffsetModeHighQuality);
    RectF s = emoSrc(i);
    if (alpha < 255) {
        ColorMatrix cm = {{{1, 0, 0, 0, 0}, {0, 1, 0, 0, 0}, {0, 0, 1, 0, 0}, {0, 0, 0, alpha / 255.0f, 0}, {0, 0, 0, 0, 1}}};
        ImageAttributes ia; ia.SetColorMatrix(&cm);
        g.DrawImage(a, r, s.X, s.Y, s.Width, s.Height, UnitPixel, &ia);
    } else g.DrawImage(a, r, s.X, s.Y, s.Width, s.Height, UnitPixel);
    g.SetInterpolationMode(im);
    g.SetPixelOffsetMode(pm);
}
static void emoTabIcon(Graphics& g, int k, const RectF& r, const Color& c) {  // значок вкладки (белый в атласе) нужным цветом
    Bitmap* a = emoAtlas();
    if (!a) return;
    ColorMatrix cm = {{{0, 0, 0, 0, 0}, {0, 0, 0, 0, 0}, {0, 0, 0, 0, 0}, {0, 0, 0, c.GetA() / 255.0f, 0},
                       {c.GetR() / 255.0f, c.GetG() / 255.0f, c.GetB() / 255.0f, 0, 1}}};
    ImageAttributes ia; ia.SetColorMatrix(&cm);
    InterpolationMode im = g.GetInterpolationMode();
    g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
    g.DrawImage(a, r, (REAL)k * EMO_CELL, (REAL)EMO_TABROW * EMO_CELL, (REAL)EMO_CELL, (REAL)EMO_CELL, UnitPixel, &ia);
    g.SetInterpolationMode(im);
}
// ---- то же для DirectWrite: атлас одной картинкой Direct2D (привязан к цели рисования)
static ID2D1Bitmap* g_emoD2;
static ID2D1RenderTarget* g_emoD2rt;
static void emoD2Reset() { if (g_emoD2) g_emoD2->Release(); g_emoD2 = nullptr; g_emoD2rt = nullptr; }
static ID2D1Bitmap* emoD2(ID2D1RenderTarget* rt) {
    if (g_emoD2 && g_emoD2rt == rt) return g_emoD2;
    emoD2Reset();
    Bitmap* a = emoAtlas();
    if (!a || !rt) return nullptr;
    UINT w = a->GetWidth(), h = a->GetHeight();
    BitmapData bd;
    Rect rr(0, 0, (INT)w, (INT)h);
    if (a->LockBits(&rr, ImageLockModeRead, PixelFormat32bppPARGB, &bd) != Ok) return nullptr;
    rt->CreateBitmap(D2D1::SizeU(w, h), bd.Scan0, bd.Stride,
                     D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED)), &g_emoD2);
    a->UnlockBits(&bd);
    g_emoD2rt = rt;
    return g_emoD2;
}
struct EmoInline : IDWriteInlineObject {
    LONG ref = 1; int idx; float px;
    EmoInline(int i, float p) : idx(i), px(p) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** o) override {
        if (id == __uuidof(IUnknown) || id == __uuidof(IDWriteInlineObject)) { *o = this; AddRef(); return S_OK; }
        *o = nullptr; return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return InterlockedIncrement(&ref); }
    ULONG STDMETHODCALLTYPE Release() override { LONG r = InterlockedDecrement(&ref); if (!r) delete this; return r; }
    HRESULT STDMETHODCALLTYPE Draw(void*, IDWriteTextRenderer*, FLOAT x, FLOAT y, BOOL, BOOL, IUnknown*) override {
        ID2D1Bitmap* b = emoD2(g_dcrt);
        if (!b) return S_OK;
        RectF s = emoSrc(idx);
        float sz = px * 1.22f;
        g_dcrt->DrawBitmap(b, D2D1::RectF(x + px * 0.06f, y, x + px * 0.06f + sz, y + sz), 1.0f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR,
                           D2D1::RectF(s.X, s.Y, s.X + s.Width, s.Y + s.Height));
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetMetrics(DWRITE_INLINE_OBJECT_METRICS* m) override {
        m->width = px * 1.34f; m->height = px * 1.22f; m->baseline = px * 1.0f; m->supportsSideways = FALSE;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetOverhangMetrics(DWRITE_OVERHANG_METRICS* o) override { *o = {}; return S_OK; }
    HRESULT STDMETHODCALLTYPE GetBreakConditions(DWRITE_BREAK_CONDITION* a, DWRITE_BREAK_CONDITION* b) override {
        *a = *b = DWRITE_BREAK_CONDITION_NEUTRAL; return S_OK;
    }
};
static void emoInlineAll(IDWriteTextLayout* l, const std::wstring& t, float px) {
    if (!l || !emoAtlas()) return;
    for (size_t i = 0; i < t.size();) {
        size_t len = 0;
        int e = emoMatch(t.c_str() + i, t.size() - i, &len);
        if (e >= 0) {
            EmoInline* o = new EmoInline(e, px);
            l->SetInlineObject(o, {(UINT32)i, (UINT32)len});
            o->Release();
            i += len;
        } else i += IS_HIGH_SURROGATE(t[i]) ? 2 : 1;
    }
}
// ---- «Часто»: сколько раз выбирали каждый смайлик (config.ini, [emoji] use = 1f44d:5,2764:3,...)
static std::map<int, int> g_emoUse;
static bool g_emoUseLoaded = false;
static std::wstring emoKey(int i) {
    const wchar_t* e = EMO[i].s;
    UINT cp = IS_HIGH_SURROGATE(e[0]) ? 0x10000 + ((e[0] - 0xD800) << 10) + (e[1] - 0xDC00) : e[0];
    wchar_t b[16]; swprintf(b, 16, L"%x", cp); return b;
}
static void emoUseLoad() {
    if (g_emoUseLoaded) return;
    g_emoUseLoaded = true;
    wchar_t b[4096] = L"";
    GetPrivateProfileStringW(L"emoji", L"use", L"", b, 4096, g_cfgPath);
    std::map<std::wstring, int> k2i;
    for (int i = 0; i < EMO_N; ++i) k2i[emoKey(i)] = i;
    for (wchar_t* p = b; *p;) {
        wchar_t* c = wcschr(p, L':'); if (!c) break;
        *c = 0; int n = _wtoi(c + 1);
        auto it = k2i.find(p); if (it != k2i.end() && n > 0) g_emoUse[it->second] = n;
        wchar_t* nx = wcschr(c + 1, L','); if (!nx) break; p = nx + 1;
    }
}
static void emoUsed(int i) {
    emoUseLoad();
    g_emoUse[i]++;
    std::vector<std::pair<int, int>> v(g_emoUse.begin(), g_emoUse.end());
    std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.second > b.second; });
    if (v.size() > 48) v.resize(48);
    std::wstring s;
    for (auto& x : v) { if (!s.empty()) s += L","; s += emoKey(x.first) + L":" + std::to_wstring(x.second); }
    WritePrivateProfileStringW(L"emoji", L"use", s.c_str(), g_cfgPath);
}
static void emoUsedStr(const std::wstring& t) { int i = emoWhole(t); if (i >= 0) emoUsed(i); }
static std::vector<int> emoRecent() {  // часто используемые сначала, дальше - набор по умолчанию, всего 32
    emoUseLoad();
    std::vector<std::pair<int, int>> v(g_emoUse.begin(), g_emoUse.end());
    std::stable_sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.second > b.second; });
    std::vector<int> r;
    for (auto& x : v) if (r.size() < 32) r.push_back(x.first);
    for (int i : EMO_RECENT0) if (r.size() < 32 && std::find(r.begin(), r.end(), i) == r.end()) r.push_back(i);
    return r;
}
