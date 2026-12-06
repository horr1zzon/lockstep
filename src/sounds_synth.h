// Встроенные звуки Arc Sync: синтез в памяти, без файлов.
// Каждый стиль - набор "голосов" (нот) для короткого сигнала отсчета и сигнала старта.
#pragma once
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace snd {

const int RATE = 44100;
const int STYLE_COUNT = 9;

// Названия для интерфейса (в порядке стилей)
static const wchar_t* const STYLE_NAMES[STYLE_COUNT] = {
    L"Мягкий", L"Колокольчик", L"Маримба", L"Кристалл", L"Капля", L"Сканер", L"Трофей", L"Щелчок", L"8-бит",
};

enum Timbre { SOFT, BELL, MARIMBA, GLASS, DROP, CLICK, SQUARE, CHIRP };

struct Voice {
    double start;  // с
    double f0, f1; // частота в начале и в конце (для скольжения)
    double dur;    // с
    double decay;  // скорость затухания
    double gain;
    Timbre t;
};

static void render(std::vector<double>& out, const Voice& v) {
    const double TAU = 6.283185307179586;
    size_t s0 = (size_t)(v.start * RATE), n = (size_t)(v.dur * RATE);
    if (out.size() < s0 + n) out.resize(s0 + n, 0.0);
    double ph = 0;
    for (size_t i = 0; i < n; ++i) {
        double t = (double)i / RATE, k = (double)i / n;
        double f;
        if (v.t == DROP) f = v.f1 + (v.f0 - v.f1) * std::exp(-t * 45.0);  // быстрый спад высоты
        else f = v.f0 * std::pow(v.f1 / v.f0, k);                           // экспоненциальное скольжение
        ph += TAU * f / RATE;
        double x;
        switch (v.t) {
        case BELL: x = (std::sin(ph) + 0.45 * std::sin(ph * 2.76) + 0.2 * std::sin(ph * 5.4)) / 1.65; break;
        case MARIMBA:
            x = (std::sin(ph) + 0.35 * std::sin(ph * 4.0) * std::exp(-t * 35.0) + 0.12 * std::sin(ph * 9.8) * std::exp(-t * 70.0)) / 1.47;
            break;
        case GLASS: x = (std::sin(ph) + 0.5 * std::sin(ph * 2.003) + 0.22 * std::sin(ph * 3.011) + 0.1 * std::sin(ph * 4.2)) / 1.82; break;
        case CLICK: x = std::sin(ph * 2.2); break;
        case SQUARE: x = std::sin(ph) >= 0 ? 0.6 : -0.6; break;
        case CHIRP: x = (std::sin(ph) + 0.35 * std::sin(ph * 2.0) + 0.15 * std::sin(ph * 3.0)) / 1.5; break;
        default: x = std::sin(ph); break;  // SOFT, DROP
        }
        double attack = std::fmin(1.0, t / 0.004);         // без щелчка в начале
        double release = std::fmin(1.0, (1.0 - k) / 0.06); // и в конце
        out[s0 + i] += x * std::exp(-t * v.decay) * attack * release * v.gain;
    }
}

// go=false - короткий сигнал отсчета, go=true - сигнал старта
static void styleVoices(int style, bool go, std::vector<Voice>& v) {
    const double C6 = 1046.5, E6 = 1318.5, G6 = 1568.0, C7 = 2093.0, A6 = 1760.0, E7 = 2637.0;
    switch (style) {
    case 1:  // Колокольчик
        if (!go) v.push_back({0, 880, 880, 0.30, 7, 1, BELL});
        else v.push_back({0, 1320, 1320, 0.80, 4.5, 1, BELL});
        break;
    case 2:  // Маримба
        if (!go) v.push_back({0, C6, C6, 0.20, 14, 1, MARIMBA});
        else {
            v.push_back({0.00, C6, C6, 0.25, 12, 0.8, MARIMBA});
            v.push_back({0.07, E6, E6, 0.25, 12, 0.8, MARIMBA});
            v.push_back({0.14, G6, G6, 0.25, 12, 0.8, MARIMBA});
            v.push_back({0.21, C7, C7, 0.55, 7, 1.0, MARIMBA});
        }
        break;
    case 3:  // Кристалл
        if (!go) v.push_back({0, A6, A6, 0.25, 10, 1, GLASS});
        else {
            v.push_back({0, A6, A6, 0.90, 3.5, 0.8, GLASS});
            v.push_back({0.04, E7, E7, 0.85, 3.8, 0.6, GLASS});
        }
        break;
    case 4:  // Капля
        if (!go) v.push_back({0, 1500, 750, 0.16, 18, 1, DROP});
        else {
            v.push_back({0.00, 1300, 650, 0.20, 14, 0.9, DROP});
            v.push_back({0.09, 1900, 950, 0.22, 14, 0.8, DROP});
            v.push_back({0.16, 1320, 1320, 0.45, 6, 0.5, SOFT});
        }
        break;
    case 5:  // Сканер
        if (!go) {
            v.push_back({0.00, 1400, 1400, 0.05, 25, 1, SOFT});
            v.push_back({0.06, 1900, 1900, 0.06, 25, 1, SOFT});
        } else {
            v.push_back({0.00, 500, 2200, 0.42, 3, 1, CHIRP});
            v.push_back({0.38, 2200, 2200, 0.50, 5, 0.8, CHIRP});
        }
        break;
    case 6:  // Трофей
        if (!go) v.push_back({0, C6, C6, 0.18, 14, 1, MARIMBA});
        else {
            v.push_back({0.00, C6, C6, 0.70, 4.5, 0.7, BELL});
            v.push_back({0.09, E6, E6, 0.70, 4.5, 0.7, BELL});
            v.push_back({0.18, G6, G6, 0.80, 4.5, 0.7, BELL});
            v.push_back({0.27, C7, C7, 1.00, 4.0, 0.8, BELL});
        }
        break;
    case 7:  // Щелчок
        if (!go) v.push_back({0, 880, 880, 0.06, 60, 1, CLICK});
        else v.push_back({0, 1320, 1320, 0.14, 40, 1, CLICK});
        break;
    case 8:  // 8-бит
        if (!go) v.push_back({0, 880, 880, 0.14, 3, 1, SQUARE});
        else {
            v.push_back({0.00, 1046.5, 1046.5, 0.08, 3, 1, SQUARE});
            v.push_back({0.08, 1568.0, 1568.0, 0.30, 3, 1, SQUARE});
        }
        break;
    default:  // 0 Мягкий
        if (!go) v.push_back({0, 880, 880, 0.14, 5, 1, SOFT});
        else v.push_back({0, 1320, 1320, 0.38, 5, 1, SOFT});
        break;
    }
}

// Готовый WAV (16 бит, моно) в памяти; освобождать через free(). vol - 0..100
static unsigned char* makeWav(int style, bool go, int vol) {
    std::vector<Voice> vs;
    styleVoices(style, go, vs);
    std::vector<double> mix;
    for (const Voice& v : vs) render(mix, v);
    double peak = 1e-9;
    for (double x : mix) peak = std::fmax(peak, std::fabs(x));
    double gain = 0.6 * vol / 100.0 / peak;  // все стили одной громкости
    size_t n = mix.size();
    unsigned char* buf = (unsigned char*)std::calloc(1, 44 + n * 2);
    if (!buf) return nullptr;
    auto u32 = [&](int off, unsigned v) { std::memcpy(buf + off, &v, 4); };
    auto u16 = [&](int off, unsigned short v) { std::memcpy(buf + off, &v, 2); };
    std::memcpy(buf, "RIFF", 4); u32(4, (unsigned)(36 + n * 2)); std::memcpy(buf + 8, "WAVEfmt ", 8);
    u32(16, 16); u16(20, 1); u16(22, 1); u32(24, RATE); u32(28, RATE * 2); u16(32, 2); u16(34, 16);
    std::memcpy(buf + 36, "data", 4); u32(40, (unsigned)(n * 2));
    short* pcm = (short*)(buf + 44);
    for (size_t i = 0; i < n; ++i) pcm[i] = (short)std::lround(mix[i] * gain * 32767.0);
    return buf;
}

}  // namespace snd
