#include <vector>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <algorithm>
typedef unsigned char BYTE; typedef void* HWND; struct RECT{int left,top,right,bottom;};
using std::min; using std::max;
static int IW=2559, IH=1439; static std::vector<BYTE> IMG;
static bool GetClientRect(HWND, RECT* r){r->left=r->top=0;r->right=IW;r->bottom=IH;return true;}
static bool grabPart(HWND gw,double fx,double fy,double fw,double fh,int minH,std::vector<BYTE>&px,int&w,int&h,int* =nullptr,bool =false){
 int cw=IW,ch=IH; w=(int)(cw*fw); h=max(minH,(int)(ch*fh)); int cx0=(int)(cw*fx),cy0=(int)(ch*fy);
 px.resize((size_t)w*h*4); for(int y=0;y<h;++y) for(int x=0;x<w;++x) for(int c=0;c<4;++c) px[((size_t)y*w+x)*4+c]=IMG[((size_t)(cy0+y)*IW+cx0+x)*4+c]; return true;}
static bool hudVitals(HWND gw, int& hp, int& arF, int& arN) {
    const double A2 = 0.135259, A1 = -0.158911, A0 = 0.955098, U0 = 0.041696, U1 = 0.282835, DY = 0.018763;
    RECT rc;
    if (!GetClientRect(gw, &rc) || rc.bottom < 360 || rc.right < 640) return false;
    double Wd = rc.right, Hd = rc.bottom;
    const double gx = 0.03, gy = 0.885, gw_ = 0.26, gh = 0.08;  // снимаем с запасом: x 0.03H..0.29H, y 0.885H..0.965H
    std::vector<BYTE> px;
    int w = 0, h = 0;
    if (!grabPart(gw, gx * Hd / Wd, gy, gw_ * Hd / Wd, gh, 20, px, w, h, nullptr, true)) return false;  // ХП и броня - только по кадру игры
    int ox = (int)(Wd * (gx * Hd / Wd)), oy = (int)(Hd * gy);
    auto at = [&](int x, int y) -> const BYTE* {
        x -= ox; y -= oy;
        if (x < 0 || y < 0 || x >= w || y >= h) return nullptr;
        return &px[((size_t)y * w + x) * 4];
    };
    auto yc = [&](int x, double dy) { double u = x / Hd; return (int)lround((A2 * u * u + A1 * u + A0 - dy) * Hd); };
    int x0 = (int)(Hd * U0), x1 = (int)(Hd * U1), n = x1 - x0 + 1;
    if (n < 50) return false;
    // ХП: белая заливка от левого края (допускаем разрывы в пару пикселей)
    int last = -1, gap = 0, maxGap = max(3, (int)(Hd * 4 / 1439));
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

int main(int argc,char**argv){ for(int k=1;k<argc;++k){ FILE*f=fopen(argv[k],"rb"); IMG.resize((size_t)IW*IH*4); size_t r=fread(IMG.data(),1,IMG.size(),f); (void)r; fclose(f);
 int hp,a,b; bool ok=hudVitals(nullptr,hp,a,b); printf("%s ok=%d hp=%d armor=%d%% of %d\n",argv[k],ok,hp,a,b);} }
