#include <vector>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstdarg>
#include <cwchar>
#include <algorithm>
typedef unsigned char BYTE; typedef void* HWND; typedef unsigned long long ULONGLONG; struct RECT{int left,top,right,bottom;};
using std::min; using std::max;
static int IW, IH; static std::vector<BYTE> IMG; static ULONGLONG T=100000;
static ULONGLONG GetTickCount64(){ return T+=3000; }
static void logLine(const wchar_t*,...){}
static bool GetClientRect(HWND, RECT* r){r->left=r->top=0;r->right=IW;r->bottom=IH;return true;}
static bool grabPart(HWND gw,double fx,double fy,double fw,double fh,int minH,std::vector<BYTE>&px,int&w,int&h,int* =nullptr,bool =false){
 int cw=IW,ch=IH; w=(int)(cw*fw); h=max(minH,(int)(ch*fh)); int cx0=(int)(cw*fx),cy0=(int)(ch*fy);
 if(cx0+w>cw) w=cw-cx0; if(cy0+h>ch) h=ch-cy0;
 px.resize((size_t)w*h*4); for(int y=0;y<h;++y) for(int x=0;x<w;++x) for(int c=0;c<4;++c) px[((size_t)y*w+x)*4+c]=IMG[((size_t)(cy0+y)*IW+cx0+x)*4+c]; return true;}
static const double HUD_A2 = 0.135259, HUD_A1 = -0.158911, HUD_A0 = 0.955098, HUD_U0 = 0.041696, HUD_U1 = 0.282835, HUD_DY = 0.018763;
static double g_hudS = 0;           // найденный масштаб (0 - еще не найден)
static int g_hudSW = 0, g_hudSH = 0;  // для какого размера окна
static int g_hudMiss = 0;           // сколько проверок подряд полос не видно
static ULONGLONG g_hudSearchAt = 0;
static double hudScale(HWND gw, int W, int H) {
    if (W != g_hudSW || H != g_hudSH) { g_hudS = 0; g_hudSW = W; g_hudSH = H; g_hudMiss = 0; }
    double def = min(1.0, W * 9.0 / 16.0 / H);  // если не нашли: по высоте, а у окон уже 16:9 - по ширине
    if (g_hudS > 0) return g_hudS;
    ULONGLONG now = GetTickCount64();
    if (now - g_hudSearchAt < 2000) return def;
    g_hudSearchAt = now;
    // один снимок левого нижнего угла с запасом под любой масштаб от 0.5 до 1
    std::vector<BYTE> px;
    int w = 0, h = 0;
    const double fy = 0.80;
    if (!grabPart(gw, 0.0, fy, min(1.0, 0.32 * H / W), 1.0 - fy, 20, px, w, h, nullptr, true)) return def;
    int oy = (int)(H * fy);
    auto white = [&](int x, int y) {
        y -= oy;
        if (x < 0 || y < 0 || x >= w || y >= h) return false;
        const BYTE* q = &px[((size_t)y * w + x) * 4];
        return min(q[0], min(q[1], q[2])) > 200;
    };
    // для каждого масштаба: где по расчету должна быть полоса ХП (левый край и наклонная осевая линия) -
    // насколько точно с этим совпадает белая заливка. Ошибка = сдвиг левого края + среднее смещение середины
    // белой полосы от осевой линии (по высоте). Берем масштаб с наименьшей ошибкой.
    auto costOf = [&](double sc) -> double {
        double He = sc * H;
        int x0 = (int)(He * HUD_U0), x1 = (int)(He * HUD_U1), n = x1 - x0 + 1;
        if (n < 40) return 1e9;
        auto ycf = [&](int x) { double u = x / He; return H - (1 - (HUD_A2 * u * u + HUD_A1 * u + HUD_A0)) * He; };
        int half = max(3, (int)lround(He * 5 / 1439)), reach = half * 3;
        // левый край заливки: ищем первый белый рядом с расчетным x0
        int first = -1;
        for (int x = x0 - half * 2; x <= x0 + half * 2 && first < 0; ++x) {
            int y = (int)lround(ycf(x));
            if (white(x, y) || white(x, y - 1) || white(x, y + 1)) first = x;
        }
        if (first < 0) return 1e9;
        // идем вдоль расчетной линии, меряем середину белого по высоте
        double offSum = 0;
        int cnt = 0, gap = 0, last = first;
        for (int x = first; x <= x1; x += 2) {
            int yc = (int)lround(ycf(x)), top = 99999, bot = -99999;
            for (int d = -reach; d <= reach; ++d)
                if (white(x, yc + d)) { top = min(top, d); bot = max(bot, d); }
            if (bot < top || bot - top > half * 4) { if (++gap > 3) break; continue; }  // нет белого или слишком толсто
            gap = 0;
            last = x;
            offSum += fabs((top + bot) / 2.0);
            ++cnt;
        }
        if (cnt < 8 || last - first < n / 20) return 1e9;
        return abs(first - x0) * 0.5 + offSum / cnt;
    };
    // для каждого масштаба: где по расчету должна быть полоса ХП (левый край и наклонная осевая линия) -
    // насколько точно с этим совпадает белая заливка. Сначала грубо (шаг 0.01), потом точнее вокруг лучшего.
    double bestS = 0, bestCost = 1e9;
    for (int si = 100; si >= 50; --si) {
        double c = costOf(si / 100.0);
        if (c < bestCost - 0.05) { bestCost = c; bestS = si / 100.0; }
    }
    if (bestS > 0) {
        double c0 = bestS;
        for (int k = -6; k <= 6; ++k) {
            double sc = c0 + k * 0.002;
            if (sc > 1.0 || sc < 0.5) continue;
            double c = costOf(sc);
            if (c < bestCost - 0.01) { bestCost = c; bestS = sc; }
        }
    }
    if (bestCost > 3) bestS = 0;  // ничего похожего на полосу ХП
    if (bestS > 0) {
        g_hudS = bestS;
        logLine(L"интерфейс игры: масштаб %.3f для окна %dx%d", bestS, W, H);
        return bestS;
    }
    return def;
}
// Регион снимка в масштабе интерфейса: x - доли He от левого края, y - доли "высоты раскладки" (как на 16:9)
static bool grabHud(HWND gw, int W, int H, double s, double x0, double y0, double ww, double hh, int minH, std::vector<BYTE>& px, int& w, int& h,
                    int* ox = nullptr, int* oy = nullptr) {
    double He = s * H, top = H - (1 - y0) * He;
    if (ox) *ox = (int)(W * (x0 * He / W));
    if (oy) *oy = (int)(H * (top / H));
    return grabPart(gw, x0 * He / W, top / H, min(1.0, ww * He / W), hh * He / H, minH, px, w, h, nullptr, true);
}

static bool hudVitals(HWND gw, int& hp, int& arF, int& arN) {
    const double A2 = HUD_A2, A1 = HUD_A1, A0 = HUD_A0, U0 = HUD_U0, U1 = HUD_U1, DY = HUD_DY;
    RECT rc;
    if (!GetClientRect(gw, &rc) || rc.bottom < 360 || rc.right < 640) return false;
    double Wd = rc.right, Hd = rc.bottom;
    double sc = hudScale(gw, (int)Wd, (int)Hd), He = sc * Hd;  // He - "высота раскладки" интерфейса
    std::vector<BYTE> px;
    int w = 0, h = 0, ox = 0, oy = 0;
    // снимаем с запасом: x 0.03..0.29, y 0.885..0.965 (доли раскладки) - только кадр игры
    if (!grabHud(gw, (int)Wd, (int)Hd, sc, 0.03, 0.885, 0.26, 0.08, 20, px, w, h, &ox, &oy)) return false;
    auto at = [&](int x, int y) -> const BYTE* {
        x -= ox; y -= oy;
        if (x < 0 || y < 0 || x >= w || y >= h) return nullptr;
        return &px[((size_t)y * w + x) * 4];
    };
    auto yc = [&](int x, double dy) { double u = x / He; return (int)lround(Hd - (1 - (A2 * u * u + A1 * u + A0 - dy)) * He); };
    int x0 = (int)(He * U0), x1 = (int)(He * U1), n = x1 - x0 + 1;
    if (n < 50) return false;
    // ХП: белая заливка от левого края (допускаем разрывы в пару пикселей)
    int last = -1, gap = 0, maxGap = max(3, (int)(He * 4 / 1439));
    for (int x = x0; x <= x1; ++x) {
        bool white = false;
        for (int d = -1; d <= 1 && !white; ++d) {
            const BYTE* q = at(x, yc(x, 0) + d);
            if (q && min(q[0], min(q[1], q[2])) > 200) white = true;
        }
        if (white) { last = x; gap = 0; }
        else if (++gap > maxGap) break;
    }
    hp = last < 0 ? 0 : (int)lround(100.0 * (last - x0 + 1) / n);
    if (hp > 100) hp = 100;
    // броня: B - синий, g - пустое место полосы (серое или штриховка "можно вылечить"), остальное - зазор/фон
    std::vector<char> cls(n);
    std::vector<float> L(n);  // яркость, усредненная по высоте полосы (сглаживает диагональную штриховку)
    int cover = 0;
    for (int i = 0; i < n; ++i) {
        int x = x0 + i, y = yc(x, DY), r = 0, g = 0, b = 0, k = 0, ls = 0, lk = 0;
        for (int d = -2; d <= 2; ++d) {
            const BYTE* q = at(x, y + d);
            if (!q) continue;
            ls += q[0] + q[1] + q[2]; ++lk;
            if (d < -1 || d > 1) continue;
            b += q[0]; g += q[1]; r += q[2]; ++k;
        }
        L[i] = lk ? ls / (3.0f * lk) : 0;
        if (!k) { cls[i] = '.'; continue; }
        r /= k; g /= k; b /= k;
        char c = '.';
        if (b > 140 && b - r > 60) c = 'B';
        else if (abs(r - g) < 22 && abs(b - g) < 32 && g > 40 && g < 180) c = 'g';
        cls[i] = c;
        if (c != '.') ++cover;
    }
    arF = arN = 0;
    // вид щита - по зазорам между блоками: их места (доли длины полосы) замерены для 4, 7 и 9 блоков.
    // Зазор отличается по яркости от соседей с обеих сторон; верный вид дает заметно больший отклик.
    static const float G4[] = {0.2464f, 0.5f, 0.7536f};
    static const float G7[] = {0.1383f, 0.2824f, 0.428f, 0.572f, 0.7176f, 0.8617f};
    static const float G9[] = {0.1052f, 0.219f, 0.3314f, 0.4438f, 0.5562f, 0.6686f, 0.7824f, 0.8948f};
    const float* gaps[3] = {G4, G7, G9};
    const int kinds[3] = {4, 7, 9};
    int dd = max(3, n * 4 / 347);
    float score[3];
    for (int t = 0; t < 3; ++t) {
        float sum = 0;
        for (int gi = 0; gi < kinds[t] - 1; ++gi) {
            int c = (int)lround(gaps[t][gi] * n);
            float best = 0;
            for (int d = -1; d <= 1; ++d) {
                int cc = c + d;
                if (cc - dd < 0 || cc + dd >= n) continue;
                best = max(best, fabsf(L[cc] - (L[cc - dd] + L[cc + dd]) / 2));
            }
            sum += best;
        }
        score[t] = sum / (kinds[t] - 1);
    }
    int bt = 0;
    for (int t = 1; t < 3; ++t) if (score[t] > score[bt]) bt = t;
    float second = 0;
    for (int t = 0; t < 3; ++t) if (t != bt) second = max(second, score[t]);
    if (cover * 10 >= n * 8 && score[bt] >= 25 && score[bt] >= 2 * second) {  // полоса брони есть
        int N = kinds[bt];
        arN = N;
        // точно, с частью блока: по каждому блоку - доля синего между зазорами (края у зазоров не берем)
        int m = max(3, n / 60);
        double sum = 0;
        for (int bi = 0; bi < N; ++bi) {
            int b0 = bi == 0 ? m / 2 : (int)lround(gaps[bt][bi - 1] * n) + m;
            int b1 = bi == N - 1 ? n - m / 2 : (int)lround(gaps[bt][bi] * n) - m;
            int nb = 0, cnt = 0;
            for (int i = b0; i < b1; ++i, ++cnt) nb += cls[i] == 'B';
            if (cnt > 0) sum += (double)nb / cnt;
        }
        arF = (int)lround(100.0 * sum / N);
        if (arF > 100) arF = 100;
    }
    return true;
}
int main(int argc,char**argv){ for(int k=1;k+2<argc;k+=3){ IW=atoi(argv[k+1]); IH=atoi(argv[k+2]); FILE*f=fopen(argv[k],"rb"); IMG.resize((size_t)IW*IH*4); size_t r=fread(IMG.data(),1,IMG.size(),f); (void)r; fclose(f);
 g_hudS=0; g_hudSW=0; int hp,a,b; hudVitals(nullptr,hp,a,b); printf("%s %dx%d s=%.3f hp=%d armor=%d%% of %d\n",argv[k],IW,IH,g_hudS,hp,a,b);} }
