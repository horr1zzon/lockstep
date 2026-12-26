// Чтение кода лобби по шаблонам (15.12): запасной путь для светлого и пёстрого фона (снег, песок, металл).
// Прежнее чтение ищет белые «чернила» и режет строку на буквы - на светлом фоне буквы сливаются с фоном.
// Здесь буквы не выделяются: каждая сравнивается с образцом целиком (нормированная корреляция по яркости),
// а белый текст с тёмной обводкой узнаётся и на светлом фоне по рисунку обводки.
// 1) масштаб: высота цифр ~1/4 высоты снимка, пробуем 3-5 вариантов; 2) якорь «pNNNN-» («p» + 4 цифры версии игры + дефис,
// 15.12: было жёстко «p5043-», с новой версией игры стало p5078) -
// задаёт строку и начало; 3) остальные 11 знаков - лучевой поиск по сумме корреляций, на 6-м месте всегда дефис.
#include "ocr_tpl.inc"
static int otMode = 0; static int OT_PAD = 4, OT_BEAM = 40; static float OT_TAILK = 0.5f;
static const char* g_otForce = nullptr;  // отладка (tests/ocr): заданный код - только выравнивание
static void (*g_otDump)(const std::vector<float>&, int, int, int, const char*, const std::vector<int>&) = nullptr;  // шаблоны уже в виде «обводки»
struct OtImg { int w = 0, h = 0; std::vector<float> v; float at(int x, int y) const { return v[(size_t)y * w + x]; } };
// корреляция окна картинки (x, y) с шаблоном t шириной tw (+pad столбцов края шаблона справа)
static float otNcc(const OtImg& g, int x, int y, const OTpl& t, int pad) {
    int tw = t.w + pad;
    if (x < 0 || y < 0 || x + tw > g.w || y + OT_H > g.h) return -2;
    double sp = 0, st = 0, spp = 0, stt = 0, spt = 0;
    int n = tw * OT_H;
    for (int r = 0; r < OT_H; ++r) {
        const float* row = &g.v[(size_t)(y + r) * g.w + x];
        const unsigned char* tr = t.px + r * t.w;
        float edge = (tr[0] + tr[t.w - 1]) * 0.5f;  // продолжение шаблона справа - фон между буквами
        for (int c = 0; c < tw; ++c) {
            double p = row[c], q = c < t.w ? tr[c] : edge;
            sp += p; st += q; spp += p * p; stt += q * q; spt += p * q;
        }
    }
    double cp = spp - sp * sp / n, ct = stt - st * st / n, cpt = spt - sp * st / n;
    if (cp <= 1e-3 || ct <= 1e-3) return -1;
    return (float)(cpt / sqrt(cp * ct));
}
static std::vector<OTpl> g_ot; static std::vector<std::vector<unsigned char>> g_otPx;
static void otInit() {
    if (!g_ot.empty()) return;
    g_otPx.resize(OT_N);
    for (int i = 0; i < OT_N; ++i) {
        const OTpl& t = OT_ALL[i]; auto& v = g_otPx[i]; v.resize((size_t)t.w * OT_H);
        for (int y = 0; y < OT_H; ++y) for (int x = 0; x < t.w; ++x) {
            int c = t.px[y * t.w + x], m = 0;
            for (int dy = -1; dy <= 1; ++dy) for (int dx = -1; dx <= 1; ++dx) { int xx = x + dx, yy = y + dy; if (xx >= 0 && yy >= 0 && xx < t.w && yy < OT_H) m = max(m, (int)t.px[yy * t.w + xx]); }
            v[(size_t)y * t.w + x] = (unsigned char)(otMode ? m - c : c);
        }
        g_ot.push_back({t.c, t.w, v.data()});
    }
}
static const OTpl* otFind(char c) { for (auto& t : g_ot) if (t.c == c) return &t; return nullptr; }
// одна попытка при заданной высоте цифр hd; возвращает код и среднюю корреляцию
static std::wstring otDecode(const BYTE* px, int w, int h, int hd, float& score) {
    score = -1;
    float s = (float)OT_TH / hd;
    int sh = (int)(h * s), sw = (int)(w * s);
    int rows = min(sh, (int)(OT_H * 2.2f));  // код у нижнего края снимка
    if (sw < 120 || rows < OT_H) return L"";
    OtImg g; g.w = sw; g.h = rows; g.v.resize((size_t)sw * rows);
    int yoff = sh - rows;
    // «обводка» на родном разрешении: насколько точка темнее самой светлой соседней (3x3) - одинаково на тёмном и светлом фоне
    std::vector<float> nat((size_t)w * h), dn((size_t)w * h);
    for (size_t i = 0; i < nat.size(); ++i) { const BYTE* q = px + i * 4; nat[i] = (q[0] + q[1] + q[2]) / 3.0f; }
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
        float m = 0;
        for (int dy = -1; dy <= 1; ++dy) for (int dx = -1; dx <= 1; ++dx) { int xx = x + dx, yy = y + dy; if (xx >= 0 && yy >= 0 && xx < w && yy < h) m = max(m, nat[(size_t)yy * w + xx]); }
        dn[(size_t)y * w + x] = m - nat[(size_t)y * w + x];
    }
    for (int y = 0; y < rows; ++y) {  // билинейное уменьшение/увеличение яркости
        float fy = (y + yoff + 0.5f) / s - 0.5f; int y0 = (int)floorf(fy); float ay = fy - y0;
        int ya = max(0, min(h - 1, y0)), yb = max(0, min(h - 1, y0 + 1));
        for (int x = 0; x < sw; ++x) {
            float fx = (x + 0.5f) / s - 0.5f; int x0 = (int)floorf(fx); float ax = fx - x0;
            int xa = max(0, min(w - 1, x0)), xb = max(0, min(w - 1, x0 + 1));
            auto L = [&](int xx, int yy) { return dn[(size_t)yy * w + xx]; };
            g.v[(size_t)y * sw + x] = (L(xa, ya) * (1 - ax) + L(xb, ya) * ax) * (1 - ay) + (L(xa, yb) * (1 - ax) + L(xb, yb) * ax) * ay;
        }
    }
    // якорь: «p», 4 цифры (лучшая из шаблонов цифр), «-»; номер версии игры в коде меняется с патчами
    const OTpl* tp = otFind('p');
    float best = -9; int by = 0, bx = 0, bend = 0; std::vector<int> apos, cur; std::string anch = "p5043-", ach;
    for (int y = 0; y + OT_H <= rows; ++y)
        for (int x0 = 0; x0 + 90 < sw; ++x0) {
            float v0 = otNcc(g, x0, y, *tp, 0);
            if (v0 < 0.35f) continue;
            int x = x0 + tp->w; float sum = v0; bool ok = true;
            cur.assign({x0, y}); ach = "p";
            for (int k = 1; k <= 5; ++k) {
                float bb = -9; int bxe = x, bxs = x; char bc = '-';
                for (auto& t : g_ot) {
                    if (k <= 4 ? !(t.c >= '0' && t.c <= '9') : t.c != '-') continue;
                    for (int dx = -1; dx <= 2; ++dx) { float v = otNcc(g, x + dx, y, t, 0); if (v > bb) { bb = v; bxe = x + dx + t.w; bxs = x + dx; bc = t.c; } }
                }
                if (bb < 0.2f) { ok = false; break; }
                sum += bb; x = bxe; cur.push_back(bxs); cur.push_back(y); ach += bc;
            }
            if (ok && sum > best) { best = sum; by = y; bx = x0; bend = x; apos = cur; anch = ach; }
        }
    if (best < 0) return L"";
    (void)bx;
    // остальные 11 знаков: лучевой поиск (6 лучей); дефис на 6-м месте
    struct B { float sc; int x; std::string s; std::vector<int> pos; };
    std::vector<B> beams{{0, bend, "", apos}}, nb;
    for (int i = 0; i < 11; ++i) {
        nb.clear();
        for (auto& b : beams)
            for (auto& t : g_ot) {
                if ((i == 5) != (t.c == '-') || (i != 5 && !wcschr(CODE_ABC, (wchar_t)t.c))) continue;  // 0, 1, 3 там не бывает
                if (g_otForce && t.c != g_otForce[6 + i]) continue;
                float bb = -9; int bxe = b.x, px0 = b.x, py0 = by;
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 2; ++dx) { float v = otNcc(g, b.x + dx, by + dy, t, OT_PAD) - (dy ? 0.02f : 0); if (v > bb) { bb = v; bxe = b.x + dx + t.w; px0 = b.x + dx; py0 = by + dy; } }
                if (bb > -2) { B z{b.sc + bb, bxe, b.s + t.c, b.pos}; z.pos.push_back(px0); z.pos.push_back(py0); nb.push_back(std::move(z)); }
            }
        if (nb.empty()) return L"";
        std::sort(nb.begin(), nb.end(), [](const B& a, const B& b) { return a.sc > b.sc; });
        if (nb.size() > (size_t)OT_BEAM) nb.resize(OT_BEAM);
        beams = nb;
        if (i == 3 && beams[0].sc < 4 * 0.35f && !g_otForce) return L"";  // дальше фон, а не код (в Сперанце виден только «pNNNN»)
    }
    // после последнего знака должен быть фон: иначе «n» вместо «m», «r» вместо «n» (последний знак прочитан не целиком)
    {
        auto band = [&](int xa, int xb, int y) { double e = 0; int n = 0; xa = max(0, xa); xb = min(g.w, xb);
            for (int yy = max(0, y + 2); yy < min(g.h, y + OT_H - 3); ++yy) for (int x = xa; x < xb; ++x) { e += g.v[(size_t)yy * g.w + x]; ++n; }
            return n ? e / n : 0.0; };
        double txt = band(apos.empty() ? 0 : apos[0], bend, by);
        if (txt > 0.5) {
            for (auto& b : beams) b.sc -= OT_TAILK * (float)min(2.0, band(b.x + 1, b.x + 7, by) / txt);
            std::sort(beams.begin(), beams.end(), [](const B& a, const B& b) { return a.sc > b.sc; });
        }
    }
    score = (best + beams[0].sc) / 17;
    if (g_otDump) g_otDump(g.v, g.w, g.h, hd, (anch + beams[0].s).c_str(), beams[0].pos);
    std::wstring out;
    for (char c : anch) out += (wchar_t)c;
    for (char c : beams[0].s) out += (wchar_t)c;
    return out;
}
static std::wstring ocrCodeTpl(const BYTE* px, int w, int h, float* scoreOut = nullptr) {
    otInit();
    std::wstring bestS; float bestV = -9;
    int c = (h + 2) / 4;  // высота цифр ~1/4 снимка угла (48 -> 12, 64 -> 16)
    for (int k = 0; k < 5; ++k) {  // c, c-1, c+1, c-2, c+2; уверенно прочитано - дальше не ищем
        int hd = c + ((k + 1) / 2) * (k % 2 ? -1 : 1);
        if (hd < 7) continue;
        float v; std::wstring r = otDecode(px, w, h, hd, v);
        if (!r.empty() && v > bestV) { bestV = v; bestS = r; }
        if (bestV >= 0.8f) break;
    }
    if (scoreOut) *scoreOut = bestV;
    return bestS;
}
