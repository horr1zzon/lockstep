#include <vector>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <algorithm>
typedef unsigned char BYTE; typedef void* HWND; struct RECT{int left,top,right,bottom;};
using std::min; using std::max;
static int IW=2559, IH=1439; static std::vector<BYTE> IMG;
static bool GetClientRect(HWND, RECT* r){r->left=r->top=0;r->right=IW;r->bottom=IH;return true;}
static bool grabPart(HWND gw,double fx,double fy,double fw,double fh,int minH,std::vector<BYTE>&px,int&w,int&h){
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
    if (!grabPart(gw, gx * Hd / Wd, gy, gw_ * Hd / Wd, gh, 20, px, w, h)) return false;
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
    // броня: B - синий блок, g - пустой (серый), остальное - зазор/фон
    std::vector<char> cls(n);
    int cover = 0, blue = 0, gray = 0;
    for (int i = 0; i < n; ++i) {
        int x = x0 + i, y = yc(x, DY), r = 0, g = 0, b = 0, k = 0;
        for (int d = -1; d <= 1; ++d) {
            const BYTE* q = at(x, y + d);
            if (!q) continue;
            b += q[0]; g += q[1]; r += q[2]; ++k;
        }
        if (!k) { cls[i] = '.'; continue; }
        r /= k; g /= k; b /= k;
        char c = '.';
        if (b > 140 && b - r > 60) c = 'B';
        else if (abs(r - g) < 22 && abs(b - g) < 32 && g > 45 && g < 115) c = 'g';
        cls[i] = c;
        if (c != '.') ++cover;
        if (c == 'B') ++blue;
        if (c == 'g') ++gray;
    }
    arF = arN = 0;
    if (cover * 10 >= n * 8) {  // полоса брони есть
        std::vector<int> runs;
        char cur = 0;
        int ln = 0;
        for (int i = 0; i <= n; ++i) {
            char c = i < n ? cls[i] : '#';
            if (c == cur) { ++ln; continue; }
            if ((cur == 'B' || cur == 'g') && ln >= n / 20) runs.push_back(ln);
            cur = c;
            ln = 1;
        }
        if (!runs.empty()) {
            std::sort(runs.begin(), runs.end());
            int med = runs[runs.size() / 2];
            static const int kinds[3] = {4, 7, 9};
            int best = 7;
            double bd = 1e9;
            for (int N : kinds) {
                double d = fabs(med - (double)n / N);
                if (d < bd) { bd = d; best = N; }
            }
            arN = best;
            // точно, с частью блока: по каждому блоку - доля синего внутри него (края у зазоров не берем:
            // на светлом фоне зазор между блоками похож на серый пустой блок)
            int m = max(3, n / 60);
            double sum = 0;
            for (int bi = 0; bi < best; ++bi) {
                int b0 = bi * n / best + m, b1 = (bi + 1) * n / best - m, nb = 0, cnt = 0;
                for (int i = b0; i < b1; ++i, ++cnt) nb += cls[i] == 'B';
                if (cnt > 0) sum += (double)nb / cnt;
            }
            arF = (int)lround(100.0 * sum / best);
            if (arF > 100) arF = 100;
        }
    }
    return true;
}

int main(int argc,char**argv){ for(int k=1;k<=7;++k){ char n[32]; sprintf(n,"r%d.raw",k); FILE*f=fopen(n,"rb"); IMG.resize((size_t)IW*IH*4); fread(IMG.data(),1,IMG.size(),f); fclose(f);
 int hp,a,b; bool ok=hudVitals(nullptr,hp,a,b); printf("%d ok=%d hp=%d armor=%d/%d\n",k,ok,hp,a,b);} }
