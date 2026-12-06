// Lockstep | by horr1zzon  v2.4.0
// Оверлей-таймер 0-59 поверх Arc Raiders для одновременного нажатия "ПРИГОТОВИТЬСЯ".
//
// Синхронность без своего сервера: каждая копия сверяет время с публичными
// NTP-серверами (точность обычно 5-30 мс) и показывает секунду текущей минуты.
// Чистый WinAPI + GDI+ (входит в Windows), без внешних зависимостей: один .exe.

#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define _WIN32_WINNT 0x0A00
#define WIN32_LEAN_AND_MEAN
#include <ctime>
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <shlwapi.h>
#include <map>
#include <winhttp.h>
#include <commctrl.h>
#include <shellapi.h>
#include <commdlg.h>
#include <mmsystem.h>
#include <dwmapi.h>
#include <uxtheme.h>
#include <vector>
#include "sounds_synth.h"
#include <algorithm>
using std::max;
using std::min;
#include <gdiplus.h>
#include <climits>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <cwchar>

using namespace Gdiplus;

#define IDI_APP 1
#define IDR_LOGO 2
#define IDR_FONT_REG 4    // Montserrat Regular (SIL OFL 1.1), латиница + кириллица
#define IDR_FONT_SEMI 5   // Montserrat SemiBold
#define IDR_BRANDFONT 3  // Unbounded Bold (SIL OFL 1.1), только латиница - для "LOCKSTEP" и "by horr1zzon"
static const int LOGO_SRC = 192;  // логотип в ресурсах: 192×192 BGRA, premultiplied alpha

static const wchar_t* APP_TITLE = L"Lockstep | by horr1zzon";
static const wchar_t* APP_VERSION = L"v2.6.6";
static const wchar_t* WND_CLASS = L"ArcSyncOverlay_horr1zzon";
static const wchar_t* SET_CLASS = L"ArcSyncSettings_horr1zzon";
static const wchar_t* RUN_KEY = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
static const wchar_t* RUN_VALUE = L"Lockstep";
static const wchar_t* RUN_VALUE_OLD = L"ArcSync";  // до 2.5.0 (Arc Sync)

static const char* NTP_SERVERS[] = {
    "time.google.com", "time.cloudflare.com", "time.windows.com",
    "pool.ntp.org", "kz.pool.ntp.org",
};
static const int NTP_SAMPLES = 3;
static const DWORD RESYNC_MS = 5 * 60 * 1000;
static const DWORD RETRY_MS = 15 * 1000;

static const int BASE_W = 240, BASE_H = 126, COMPACT_W = 150, COMPACT_H = 62;

enum { WM_TRAY = WM_APP + 1, WM_OPEN_SETTINGS = WM_APP + 2, WM_UPD_RESULT = WM_APP + 3, WM_UPD_READY = WM_APP + 4 };
enum { TIMER_FRAME = 1, TIMER_HOLD = 2, TIMER_HKRETRY = 3 };
enum { EDGE_L = 1, EDGE_R = 2, EDGE_T = 4, EDGE_B = 8 };
enum { ID_FRIENDS = 160, ID_HIDETIMER, ID_HIDEFR };
enum { ID_SETTINGS = 100, ID_FEEDBACK = 150, ID_LOCK, ID_HIDE, ID_SOUND, ID_RESYNC, ID_AUTOSTART, ID_QUIT, ID_TARGET = 200, ID_POS0 = 300 };

// палитры

struct Pal {
    Color bg, card, border, text, muted, accent, onAccent, go, warn, bad, track, chip, chipEdge, toggleOff, hover;
    bool dark;
};

static const Pal PAL_DARK = {
    Color(255, 13, 16, 22), Color(255, 21, 26, 35), Color(255, 38, 44, 56), Color(255, 233, 237, 244),
    Color(255, 123, 133, 151), Color(255, 77, 163, 255), Color(255, 10, 14, 20), Color(255, 61, 220, 132),
    Color(255, 255, 176, 32), Color(255, 255, 93, 93), Color(255, 31, 37, 48), Color(255, 35, 42, 54),
    Color(255, 51, 60, 75), Color(255, 46, 54, 70), Color(255, 30, 36, 48), true};

static const Pal PAL_LIGHT = {
    Color(255, 246, 247, 251), Color(255, 255, 255, 255), Color(255, 224, 228, 237), Color(255, 20, 24, 33),
    Color(255, 104, 112, 130), Color(255, 41, 121, 222), Color(255, 255, 255, 255), Color(255, 22, 160, 94),
    Color(255, 214, 134, 0), Color(255, 222, 68, 68), Color(255, 226, 230, 238), Color(255, 241, 243, 248),
    Color(255, 209, 215, 227), Color(255, 204, 211, 223), Color(255, 238, 241, 247), false};

static Color withA(const Color& c, BYTE a) { return Color(a, c.GetR(), c.GetG(), c.GetB()); }
// аккаунт и друзья (friends.inc)
static void showFriends();
static bool nickOk();
static bool accLoggedIn();
static bool gateIntercept(bool tut);  // без входа через Steam программа не работает - окно входа
static void accNickChanged();
static void stripTick(ULONGLONG now);
static void friendsPanelToggle();
struct UI;
static void pageAccount(UI& u);
static void accountClick(int k);
static void accOnUpdate(WPARAM wp);
static void accStart();

// действия и горячие клавиши

enum {
    A_LOCK, A_HIDE, A_HIDETIMER, A_SOUND, A_RESYNC, A_BIGGER, A_SMALLER,
    A_FAINTER, A_STRONGER, A_FRIENDS, A_SETTINGS, A_QUIT, A_COUNT
};

struct Action {
    const wchar_t* key;
    const wchar_t* label;
    UINT defMods, defVk;
    UINT mods, vk;
};

static const UINT CA = MOD_CONTROL | MOD_ALT;
static Action g_act[A_COUNT] = {
    {L"lock", L"Свободное перемещение/изменение", CA, 'L', 0, 0},
    {L"hide", L"Скрыть / показать все", CA, 'H', 0, 0},
    {L"hidetimer", L"Скрыть / показать таймер", CA, 'T', 0, 0},
    {L"sound", L"Звуковой отсчет", CA, 'B', 0, 0},
    {L"resync", L"Синхронизировать время", CA, 'S', 0, 0},
    {L"bigger", L"Размер больше", CA, VK_UP, 0, 0},
    {L"smaller", L"Размер меньше", CA, VK_DOWN, 0, 0},
    {L"fainter", L"Прозрачность -", CA, VK_LEFT, 0, 0},
    {L"stronger", L"Прозрачность +", CA, VK_RIGHT, 0, 0},
    {L"friends", L"Скрыть / показать друзей", CA, 'F', 0, 0},
    {L"settings", L"Настройки программы", CA, 'O', 0, 0},
    {L"quit", L"Закрыть программу", CA, 'Q', 0, 0},
};

static const wchar_t* HELP_TARGET =
    L"Это секунда, на которой вы с друзьями договорились жать \"ПРИГОТОВИТЬСЯ\".\n"
    L"По умолчанию - :00.\n\n"
    L"От нее зависит подсветка: за 5 секунд до заданной секунды счетчик становится желтым, "
    L"а на ней самой - зеленым. Если звуковой отсчет включен, на последних трех секундах "
    L"звучат короткие сигналы, а на заданной секунде - длинный.";

static const wchar_t* HELP_ACT[A_COUNT] = {
    L"Включает и выключает свободное перемещение/изменение оверлея.\n"
    L"Включено - оверлей можно перетаскивать мышью, а размер менять, потянув за край или колесиком мыши.\n"
    L"Выключено - оверлей закреплен: клики проходят сквозь него в игру, фокус он не забирает.",
    L"Убирает с экрана оба оверлея - таймер и друзей. Вернуть - тем же сочетанием или двойным кликом по значку Lockstep в трее.",
    L"Прячет и показывает только оверлей таймера. Оверлей друзей остается на месте.",
    L"Включает и выключает звуковой отсчет: три коротких сигнала перед секундой старта и длинный - на ней.",
    L"Заново сверяет время с серверами точного времени (NTP). Lockstep и так делает это сам каждые 5 минут - "
    L"вручную нужно, если погрешность на оверлее стала большой.",
    L"Короткое нажатие - +1%.\nУдержание дольше 0,3 с - плавное увеличение с разгоном: сначала медленно, "
    L"за 2 с скорость нарастает до максимума.\nНа 100% размер ненадолго задерживается - так легко вернуть исходный.",
    L"Короткое нажатие - -1%.\nУдержание дольше 0,3 с - плавное уменьшение с разгоном: сначала медленно, "
    L"за 2 с скорость нарастает до максимума.\nНа 100% размер ненадолго задерживается - так легко вернуть исходный.",
    L"Оверлей становится бледнее (шаг 5%), чтобы меньше закрывать игру.",
    L"Оверлей становится плотнее и заметнее (шаг 5%).",
    L"Прячет и показывает только оверлей друзей поверх игры (кто в игре и кто в одном рейде с вами). Таймер остается на месте.\n"
    L"Окно двигается отдельно от таймера: включите свободное перемещение и перетащите его мышью.",
    L"Открывает окно настроек программы.",
    L"Полностью закрывает Lockstep, значок в трее тоже исчезнет.",
};

static const wchar_t* HELP_HOTKEYS =
    L"Нажмите на сочетание справа, затем нажмите новое сочетание клавиш.\n"
    L"Esc - отменить, Backspace - очистить (действие останется без клавиши).\n\n"
    L"Без Ctrl, Alt или Shift можно назначить только F1-F24: иначе клавиша перестала бы работать "
    L"в игре и других программах. Одно сочетание нельзя назначить на два действия.\n\n"
    L"Изменения вступают в силу после \"Применить\" или \"Сохранить\".";
static const wchar_t* HELP_SOUND =
    L"Звуковой отсчет к секунде старта: три коротких сигнала на последних трех секундах и длинный - "
    L"на самой секунде старта. Удобно, если не смотришь на оверлей.";
static const wchar_t* HELP_AUTO =
    L"Lockstep будет сам запускаться при входе в Windows и сразу показывать таймер. Значок появится в трее.";
static const wchar_t* HELP_OVERLAY =
    L"Размер и видимость оверлея. Изменения видны сразу - так удобно подобрать вид прямо поверх игры. "
    L"\"Отмена\" вернет как было.";
static const wchar_t* HELP_THEME =
    L"Оформление оверлея и окна настроек: темное или светлое.";

static bool isExtendedVk(UINT vk) {
    switch (vk) {
    case VK_LEFT: case VK_UP: case VK_RIGHT: case VK_DOWN:
    case VK_PRIOR: case VK_NEXT: case VK_HOME: case VK_END:
    case VK_INSERT: case VK_DELETE: case VK_DIVIDE: case VK_NUMLOCK:
        return true;
    }
    return false;
}

static void keyName(UINT vk, wchar_t* k, size_t n) {
    k[0] = 0;
    if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) { k[0] = (wchar_t)vk; k[1] = 0; return; }
    if (vk >= VK_F1 && vk <= VK_F24) { swprintf(k, n, L"F%u", vk - VK_F1 + 1); return; }
    if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) { swprintf(k, n, L"Num %u", vk - VK_NUMPAD0); return; }
    const wchar_t* s = nullptr;
    switch (vk) {
    case VK_UP: s = L"↑"; break;
    case VK_DOWN: s = L"↓"; break;
    case VK_LEFT: s = L"←"; break;
    case VK_RIGHT: s = L"→"; break;
    case VK_PRIOR: s = L"PgUp"; break;
    case VK_NEXT: s = L"PgDn"; break;
    case VK_HOME: s = L"Home"; break;
    case VK_END: s = L"End"; break;
    case VK_INSERT: s = L"Ins"; break;
    case VK_DELETE: s = L"Del"; break;
    case VK_SPACE: s = L"Space"; break;
    case VK_RETURN: s = L"Enter"; break;
    case VK_TAB: s = L"Tab"; break;
    case VK_ADD: s = L"Num Plus"; break;
    case VK_SUBTRACT: s = L"Num Minus"; break;
    case VK_MULTIPLY: s = L"Num *"; break;
    case VK_DIVIDE: s = L"Num /"; break;
    case VK_DECIMAL: s = L"Num ."; break;
    case VK_PAUSE: s = L"Pause"; break;
    case VK_SCROLL: s = L"ScrLk"; break;
    }
    if (s) { wcsncpy(k, s, n); k[n - 1] = 0; return; }
    LONG sc = (LONG)MapVirtualKeyW(vk, MAPVK_VK_TO_VSC) << 16;
    if (isExtendedVk(vk)) sc |= 1 << 24;
    if (!GetKeyNameTextW(sc, k, (int)n)) swprintf(k, n, L"0x%02X", vk);
}

// Части сочетания по отдельности (для "клавиш-чипов")
static int hotkeyParts(UINT mods, UINT vk, wchar_t parts[5][32]) {
    int n = 0;
    if (mods & MOD_CONTROL) wcscpy(parts[n++], L"Ctrl");
    if (mods & MOD_ALT) wcscpy(parts[n++], L"Alt");
    if (mods & MOD_SHIFT) wcscpy(parts[n++], L"Shift");
    if (mods & MOD_WIN) wcscpy(parts[n++], L"Win");
    if (vk) keyName(vk, parts[n++], 32);
    return n;
}

static void hotkeyName(UINT mods, UINT vk, wchar_t* out, size_t n) {
    out[0] = 0;
    if (!vk) { wcsncpy(out, L"-", n); return; }
    wchar_t parts[5][32];
    int c = hotkeyParts(mods, vk, parts);
    for (int i = 0; i < c; ++i) {
        if (i) wcsncat(out, L"+", n - wcslen(out) - 1);
        wcsncat(out, parts[i], n - wcslen(out) - 1);
    }
}

// состояние

struct Config {
    int x = INT_MIN, y = INT_MIN;
    int scale = 0;      // % (0 = по DPI)
    int opacity = 92;   // %
    int locked = 1;     // с первого запуска клики сквозь
    int sound = 0;
    int target = 0;     // секунда старта
    int theme = 0;      // 0 темная, 1 светлая
    int soundStyle = 0; // 0..8, см. snd::STYLE_NAMES
    int volume = 70;    // %
    int flashGo = 1;    // вспышка на секунде старта
    int gameOnly = 0;   // показывать только поверх Arc Raiders
    int compact = 0;    // компактный режим
    int quickPos = 0;   // быстрые позиции в меню трея
    int lang = 0;       // 0 русский, 1 English
    int splash = 1;     // заставка при запуске
    int tutDone = 0;    // обучение пройдено/пропущено
    int hintRuns = 0;   // сколько запусков подсказка уже показывалась
} cfg;
static bool g_hintIntro = false;  // первые запуски: подсказку показываем и закрепленному
static wchar_t g_profName[40], g_profNick[40];  // имя и никнейм - по желанию пользователя
static bool g_firstRun = false;  // настроек еще не было (первый запуск)
static int g_lang = 0;           // текущий язык интерфейса (в настройках - предпросмотр до "Применить")
#include "lang.h"
static void langChanged();
static void showProfileDialog(HWND owner);
static void showFeedbackDialog(HWND owner);
static void showMyStyles(HWND owner);
static HWND friendsPanelWnd();
static void showPasteStyle(HWND owner);
static const wchar_t* accNickLocked(const wchar_t* nick);
static bool accNickConfirm(HWND owner, const wchar_t* nick);

static int baseW() { return cfg.compact ? COMPACT_W : BASE_W; }
static bool hintShown();
static const int OV_HINT_H = 14;  // высота строки подсказки
static int baseH() { return cfg.compact ? COMPACT_H : BASE_H + (hintShown() ? OV_HINT_H : 0); }

// Тема "Темная/Светлая" - только для окон программы. Оверлеи (таймер и друзья поверх игры) всегда в своем
// темном оформлении: пока рисуется оверлей, действует OvPal и pal() отдает темную палитру.
static int g_ovPal = 0;
struct OvPal { OvPal() { ++g_ovPal; } ~OvPal() { --g_ovPal; } };
static const Pal& pal() { return g_ovPal || cfg.theme != 1 ? PAL_DARK : PAL_LIGHT; }

static HINSTANCE g_inst;
static HWND g_hwnd, g_set, g_ovTip;
static HICON g_iconBig, g_iconSmall;
static ULONG_PTR g_gdipToken;
static Bitmap* g_logo;
static int W, H;
static RECT g_gearRect, g_frBtnRect;  // шестеренка и кнопка списка друзей на оверлее
static bool g_gearDown = false, g_frBtnDown = false;
static bool g_hidden = false;      // скрыт вручную (оба оверлея)
static bool g_timerHidden = false; // скрыт только оверлей таймера
static bool g_gameHidden = false;  // скрыт, потому что игра не на переднем плане
static ULONGLONG g_lastGameCheck = 0;
static int g_lastSec = -1, g_lastTenth = -1;
static bool g_dirty = true;
static wchar_t g_flash[128];
static ULONGLONG g_flashUntil = 0;
static wchar_t g_cfgDir[MAX_PATH], g_cfgPath[MAX_PATH], g_exeDir[MAX_PATH];
static UINT g_msgTaskbarCreated;
static NOTIFYICONDATAW g_nid;
// изменение размера мышью
static int g_resizeEdges = 0;
static POINT g_resizeStartPt;
static RECT g_resizeStartRc;
// удержание клавиш размера
static int g_holdAction = -1;
static UINT g_holdVk = 0;
static ULONGLONG g_holdStart, g_holdLast;
static bool g_holdRepeating = false;
static double g_holdScaleF = 100;
static ULONGLONG g_holdPauseUntil = 0;

// часы

static CRITICAL_SECTION g_cs;
static LARGE_INTEGER g_freq;
static double g_anchorTrue, g_anchorPerf;
static volatile LONG g_synced = 0, g_syncing = 1, g_errMs = 0;
static volatile LONG g_syncHost = -1;     // индекс сервера в NTP_SERVERS, давшего лучший ответ
static volatile LONGLONG g_syncTick = 0;  // GetTickCount64 последней удачной синхронизации
static HANDLE g_wake;

static double perfNow() {
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    return (double)c.QuadPart / (double)g_freq.QuadPart;
}

static double sysNow() {
    FILETIME ft;
    GetSystemTimePreciseAsFileTime(&ft);
    ULARGE_INTEGER u;
    u.LowPart = ft.dwLowDateTime;
    u.HighPart = ft.dwHighDateTime;
    return (double)(u.QuadPart - 116444736000000000ULL) / 1e7;
}

static double clockNow() {
    EnterCriticalSection(&g_cs);
    double v = g_anchorTrue + (perfNow() - g_anchorPerf);
    LeaveCriticalSection(&g_cs);
    return v;
}

static double ntpTs(const unsigned char* b) {
    unsigned long sec = ((unsigned long)b[0] << 24) | ((unsigned long)b[1] << 16) | ((unsigned long)b[2] << 8) | b[3];
    unsigned long frac = ((unsigned long)b[4] << 24) | ((unsigned long)b[5] << 16) | ((unsigned long)b[6] << 8) | b[7];
    return (double)sec - 2208988800.0 + (double)frac / 4294967296.0;
}

static bool sntpQuery(const char* host, double& trueAt, double& delay, double& perfAt) {
    addrinfo hints = {};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_DGRAM;
    addrinfo* res = nullptr;
    if (getaddrinfo(host, "123", &hints, &res) != 0 || !res) return false;
    SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s == INVALID_SOCKET) { freeaddrinfo(res); return false; }
    DWORD timeout = 1000;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char*)&timeout, sizeof(timeout));

    unsigned char pkt[48] = {0};
    pkt[0] = 0x23;  // LI=0, VN=4, Mode=3
    bool ok = false;
    double t1 = sysNow(), p1 = perfNow();
    if (sendto(s, (const char*)pkt, 48, 0, res->ai_addr, (int)res->ai_addrlen) == 48) {
        unsigned char buf[512];
        sockaddr_in from;
        int fromLen = sizeof(from);
        int n = recvfrom(s, (char*)buf, sizeof(buf), 0, (sockaddr*)&from, &fromLen);
        double p4 = perfNow();
        if (n >= 48 && buf[1] != 0) {  // stratum 0 = отказ
            double t4 = t1 + (p4 - p1);
            double t2 = ntpTs(buf + 32), t3 = ntpTs(buf + 40);
            double d = (t4 - t1) - (t3 - t2);
            double off = ((t2 - t1) + (t3 - t4)) / 2.0;
            if (d >= 0 && fabs(off) < 86400.0) {
                trueAt = t4 + off;
                delay = d;
                perfAt = p4;
                ok = true;
            }
        }
    }
    closesocket(s);
    freeaddrinfo(res);
    return ok;
}

static bool syncOnce() {
    bool have = false;
    double bTrue = 0, bDelay = 1e9, bPerf = 0;
    int bHost = -1, hi = 0;
    for (const char* host : NTP_SERVERS) {
        for (int i = 0; i < NTP_SAMPLES; ++i) {
            double t, d, p;
            if (!sntpQuery(host, t, d, p)) break;
            if (d < bDelay) { bTrue = t; bDelay = d; bPerf = p; have = true; bHost = hi; }
        }
        ++hi;
        if (have && bDelay < 0.010) break;
    }
    if (!have) return false;
    EnterCriticalSection(&g_cs);
    g_anchorTrue = bTrue;
    g_anchorPerf = bPerf;
    LeaveCriticalSection(&g_cs);
    int err = (int)lround(bDelay * 1000.0 / 2.0);
    InterlockedExchange(&g_errMs, err < 1 ? 1 : err);
    InterlockedExchange(&g_syncHost, bHost);
    InterlockedExchange64(&g_syncTick, (LONGLONG)GetTickCount64());
    InterlockedExchange(&g_synced, 1);
    return true;
}

static DWORD WINAPI syncThread(LPVOID) {
    WSADATA wsa;
    WSAStartup(MAKEWORD(2, 2), &wsa);
    for (;;) {
        InterlockedExchange(&g_syncing, 1);
        bool ok = syncOnce();
        InterlockedExchange(&g_syncing, 0);
        WaitForSingleObject(g_wake, ok ? RESYNC_MS : RETRY_MS);
    }
}

// Текст и цвет статуса синхронизации (общий для оверлея и настроек)
static void syncStatus(wchar_t* out, size_t n, Color& c, bool brief = false) {
    const Pal& P = pal();
    if (g_synced) {
        LONG e = g_errMs;
        swprintf(out, n, T(L"NTP ±%ld мс"), (long)e);
        c = e <= 50 ? P.go : P.warn;
    } else if (g_syncing) {
        wcsncpy(out, brief ? T(L"синхр...") : T(L"синхронизация..."), n);
        c = P.warn;
    } else {
        wcsncpy(out, brief ? T(L"нет NTP") : T(L"нет NTP (часы ПК)"), n);
        c = P.bad;
    }
}

// лог
// lockstep.log рядом с config.ini: запуск, регистрация горячих клавиш, их срабатывания.
static wchar_t g_logPath[MAX_PATH];

static void edMenu(HWND ed);  // меню правой кнопки у полей ввода в стиле программы (friends.inc)
static void logLine(const wchar_t* fmt, ...) {
    if (!g_logPath[0]) return;
    wchar_t body[512];
    va_list ap;
    va_start(ap, fmt);
    vswprintf(body, 512, fmt, ap);
    va_end(ap);
    SYSTEMTIME st;
    GetLocalTime(&st);
    wchar_t line[600];
    swprintf(line, 600, L"%04d-%02d-%02d %02d:%02d:%02d.%03d  %ls\r\n", st.wYear, st.wMonth, st.wDay,
             st.wHour, st.wMinute, st.wSecond, st.wMilliseconds, body);
    char utf8[1800];
    int n = WideCharToMultiByte(CP_UTF8, 0, line, -1, utf8, sizeof(utf8), nullptr, nullptr);
    if (n <= 1) return;
    HANDLE h = CreateFileW(g_logPath, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                           OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return;
    DWORD w;
    WriteFile(h, utf8, (DWORD)(n - 1), &w, nullptr);
    CloseHandle(h);
}

static void logInit(const wchar_t* dir) {
    swprintf(g_logPath, MAX_PATH, L"%ls\\lockstep.log", dir);
    WIN32_FILE_ATTRIBUTE_DATA fa;
    if (GetFileAttributesExW(g_logPath, GetFileExInfoStandard, &fa) && fa.nFileSizeLow > 256 * 1024)
        DeleteFileW(g_logPath);  // не даем логу разрастаться
}

// конфиг

static int readInt(const wchar_t* sec, const wchar_t* key, int def) {
    wchar_t buf[32];
    GetPrivateProfileStringW(sec, key, L"", buf, 32, g_cfgPath);
    if (!buf[0]) return def;
    return _wtoi(buf);
}

static void writeInt(const wchar_t* key, int v) {
    wchar_t buf[32];
    swprintf(buf, 32, L"%d", v);
    WritePrivateProfileStringW(L"overlay", key, buf, g_cfgPath);
}

// config.ini лежит рядом с ArcSync.exe. Если туда нельзя писать (например, Program Files) -
// запасной вариант %APPDATA%\ArcSync. Старый конфиг из %APPDATA% переносится автоматически.
static void cfgResolvePath() {
    wchar_t appdata[MAX_PATH], oldDir[MAX_PATH], oldPath[MAX_PATH];
    if (!GetEnvironmentVariableW(L"APPDATA", appdata, MAX_PATH)) wcscpy(appdata, L".");
    swprintf(oldDir, MAX_PATH, L"%ls\\Lockstep", appdata);
    swprintf(oldPath, MAX_PATH, L"%ls\\config.ini", oldDir);
    {  // запасная папка Arc Sync (до 2.5.0) -> Lockstep
        wchar_t arcDir[MAX_PATH], arcPath[MAX_PATH];
        swprintf(arcDir, MAX_PATH, L"%ls\\ArcSync", appdata);
        swprintf(arcPath, MAX_PATH, L"%ls\\config.ini", arcDir);
        if (GetFileAttributesW(oldPath) == INVALID_FILE_ATTRIBUTES && GetFileAttributesW(arcPath) != INVALID_FILE_ATTRIBUTES) {
            CreateDirectoryW(oldDir, nullptr);
            CopyFileW(arcPath, oldPath, TRUE);
        }
    }

    wchar_t exeDir[MAX_PATH];
    DWORD n = GetModuleFileNameW(nullptr, exeDir, MAX_PATH);
    wchar_t* slash = (n > 0 && n < MAX_PATH) ? wcsrchr(exeDir, L'\\') : nullptr;
    if (slash) {
        *slash = 0;
        wcscpy(g_exeDir, exeDir);
        wchar_t path[MAX_PATH];
        swprintf(path, MAX_PATH, L"%ls\\config.ini", exeDir);
        bool exists = GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES;
        if (!exists && GetFileAttributesW(oldPath) != INVALID_FILE_ATTRIBUTES)
            exists = CopyFileW(oldPath, path, TRUE) != 0;  // перенос старых настроек
        bool writable = false;
        HANDLE h = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                               OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h != INVALID_HANDLE_VALUE) {
            writable = true;
            CloseHandle(h);
        }
        if (writable) {
            wcscpy(g_cfgDir, exeDir);
            wcscpy(g_cfgPath, path);
            return;
        }
    }
    wcscpy(g_cfgDir, oldDir);
    wcscpy(g_cfgPath, oldPath);
}

static void cfgLoad() {
    cfgResolvePath();
    logInit(g_cfgDir);
    cfg.x = readInt(L"overlay", L"x", INT_MIN);
    cfg.y = readInt(L"overlay", L"y", INT_MIN);
    cfg.scale = readInt(L"overlay", L"scale", 0);
    cfg.opacity = readInt(L"overlay", L"opacity", 92);
    cfg.locked = readInt(L"overlay", L"locked", 1);
    cfg.sound = readInt(L"overlay", L"sound", 0);
    cfg.target = ((readInt(L"overlay", L"target", 0) % 60) + 60) % 60;
    cfg.theme = readInt(L"overlay", L"theme", 0) == 1 ? 1 : 0;
    cfg.soundStyle = readInt(L"overlay", L"soundSet", -1);
    if (cfg.soundStyle < 0) {  // конфиг до 1.9: 0 мягкий, 1 колокольчик, 2 щелчок, 3 8-бит, 4 свои
        static const int map[5] = {0, 1, 7, 8, 0};
        int old = readInt(L"overlay", L"soundStyle", 0);
        cfg.soundStyle = old >= 0 && old <= 4 ? map[old] : 0;
    }
    if (cfg.soundStyle >= snd::STYLE_COUNT) cfg.soundStyle = 0;
    cfg.volume = readInt(L"overlay", L"volume", 70);
    if (cfg.volume < 0 || cfg.volume > 100) cfg.volume = 70;
    cfg.flashGo = readInt(L"overlay", L"flashGo", 1) ? 1 : 0;
    cfg.gameOnly = readInt(L"overlay", L"gameOnly", 0) ? 1 : 0;
    cfg.compact = readInt(L"overlay", L"compact", 0) ? 1 : 0;
    cfg.quickPos = readInt(L"overlay", L"quickPos", 0) ? 1 : 0;
    {
        wchar_t sec[64];  // файл мог быть только что создан пустым (проверка записи) - смотрим, есть ли в нем настройки
        g_firstRun = GetPrivateProfileSectionW(L"overlay", sec, 64, g_cfgPath) == 0;
    }
    {
        LANGID ui = GetUserDefaultUILanguage();
        int prim = PRIMARYLANGID(ui);
        int defLang = (prim == LANG_RUSSIAN || prim == LANG_UKRAINIAN || prim == LANG_BELARUSIAN || prim == LANG_KAZAK) ? 0
                    : prim == LANG_GERMAN ? 2 : 1;
        int l = readInt(L"overlay", L"lang", defLang);
        cfg.lang = l >= 0 && l <= 2 ? l : 1;
    }
    cfg.splash = readInt(L"overlay", L"splash", 1) ? 1 : 0;
    cfg.hintRuns = readInt(L"overlay", L"hintRuns", 0);
    GetPrivateProfileStringW(L"profile", L"name", L"", g_profName, 40, g_cfgPath);
    GetPrivateProfileStringW(L"profile", L"nick", L"", g_profNick, 40, g_cfgPath);
    cfg.tutDone = readInt(L"overlay", L"tutDone", g_firstRun ? 0 : 1) ? 1 : 0;
    if (cfg.opacity < 30 || cfg.opacity > 100) cfg.opacity = 92;
    if (cfg.scale && (cfg.scale < 60 || cfg.scale > 400)) cfg.scale = 0;

    for (auto& a : g_act) {
        a.mods = a.defMods;
        a.vk = a.defVk;
        wchar_t buf[32];
        GetPrivateProfileStringW(L"hotkeys", a.key, L"", buf, 32, g_cfgPath);
        unsigned m = 0, v = 0;
        if (buf[0] && swscanf(buf, L"%u %u", &m, &v) == 2) {
            a.mods = m & (MOD_CONTROL | MOD_ALT | MOD_SHIFT | MOD_WIN);
            a.vk = v & 0xFF;
        }
    }
}

static void cfgSave() {
    CreateDirectoryW(g_cfgDir, nullptr);
    writeInt(L"x", cfg.x);
    writeInt(L"y", cfg.y);
    writeInt(L"scale", cfg.scale);
    writeInt(L"opacity", cfg.opacity);
    writeInt(L"locked", cfg.locked);
    writeInt(L"sound", cfg.sound);
    writeInt(L"target", cfg.target);
    writeInt(L"theme", cfg.theme);
    writeInt(L"soundSet", cfg.soundStyle);
    WritePrivateProfileStringW(L"overlay", L"soundStyle", nullptr, g_cfgPath);
    writeInt(L"volume", cfg.volume);
    writeInt(L"flashGo", cfg.flashGo);
    writeInt(L"gameOnly", cfg.gameOnly);
    writeInt(L"compact", cfg.compact);
    writeInt(L"quickPos", cfg.quickPos);
    writeInt(L"lang", cfg.lang);
    writeInt(L"splash", cfg.splash);
    writeInt(L"tutDone", cfg.tutDone);
    writeInt(L"hintRuns", cfg.hintRuns);
    WritePrivateProfileStringW(L"overlay", L"customTick", nullptr, g_cfgPath);  // остатки 1.8
    WritePrivateProfileStringW(L"overlay", L"customGo", nullptr, g_cfgPath);
    for (auto& a : g_act) {
        wchar_t buf[32];
        swprintf(buf, 32, L"%u %u", a.mods, a.vk);
        WritePrivateProfileStringW(L"hotkeys", a.key, buf, g_cfgPath);
    }
}

static void setAutostart(bool on);
static bool autostartEnabled() {
    HKEY k;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, RUN_KEY, 0, KEY_READ | KEY_SET_VALUE, &k) != ERROR_SUCCESS) return false;
    bool on = RegQueryValueExW(k, RUN_VALUE, nullptr, nullptr, nullptr, nullptr) == ERROR_SUCCESS;
    // автозапуск от Arc Sync (до 2.5.0): убрать старую запись и, если она была, завести новую - на этот exe
#ifdef TEST_BUILD
    bool old = false;  // тестовая сборка не трогает автозапуск установленной версии
#else
    bool old = RegQueryValueExW(k, RUN_VALUE_OLD, nullptr, nullptr, nullptr, nullptr) == ERROR_SUCCESS;
#endif
    if (old) RegDeleteValueW(k, RUN_VALUE_OLD);
    RegCloseKey(k);
    if (old && !on) { setAutostart(true); on = true; }
    return on;
}

static void setAutostart(bool on) {
    HKEY k;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, RUN_KEY, 0, KEY_SET_VALUE, &k) != ERROR_SUCCESS) return;
    if (on) {
        wchar_t exe[MAX_PATH], val[MAX_PATH + 16];
        GetModuleFileNameW(nullptr, exe, MAX_PATH);
        swprintf(val, MAX_PATH + 16, L"\"%ls\" --autostart", exe);
        RegSetValueExW(k, RUN_VALUE, 0, REG_SZ, (const BYTE*)val, (DWORD)((wcslen(val) + 1) * sizeof(wchar_t)));
    } else {
        RegDeleteValueW(k, RUN_VALUE);
    }
    RegCloseKey(k);
}

// горячие клавиши: регистрация

// Клавиши цифрового блока при выключенном NumLock приходят как Insert/End/стрелки и т.д.
// Поэтому для них регистрируем еще и "двойника", чтобы бинд работал при любом NumLock.
static const int HK_ALT_BASE = 100;
static UINT g_lastHotkeyVk = 0;
static bool g_hkFailed[A_COUNT];
static bool hintShown() { return !cfg.locked || g_hintIntro || (g_act[A_LOCK].vk && g_hkFailed[A_LOCK]); }
static int g_hkRetries = 0;

static UINT numpadTwin(UINT vk) {
    switch (vk) {
    case VK_NUMPAD0: return VK_INSERT;
    case VK_NUMPAD1: return VK_END;
    case VK_NUMPAD2: return VK_DOWN;
    case VK_NUMPAD3: return VK_NEXT;
    case VK_NUMPAD4: return VK_LEFT;
    case VK_NUMPAD5: return VK_CLEAR;
    case VK_NUMPAD6: return VK_RIGHT;
    case VK_NUMPAD7: return VK_HOME;
    case VK_NUMPAD8: return VK_UP;
    case VK_NUMPAD9: return VK_PRIOR;
    case VK_DECIMAL: return VK_DELETE;
    }
    return 0;
}

static void unregisterHotkeys() {
    for (int i = 0; i < A_COUNT; ++i) {
        UnregisterHotKey(g_hwnd, i + 1);
        UnregisterHotKey(g_hwnd, HK_ALT_BASE + i + 1);
    }
}

// Возвращает список не зарегистрированных (занятых другой программой) сочетаний
static void registerHotkeys(wchar_t* failed, size_t n) {
    failed[0] = 0;
    unregisterHotkeys();
    for (int i = 0; i < A_COUNT; ++i) {
        g_hkFailed[i] = false;
        if (!g_act[i].vk) continue;
        wchar_t name[96];
        hotkeyName(g_act[i].mods, g_act[i].vk, name, 96);
        if (!RegisterHotKey(g_hwnd, i + 1, g_act[i].mods | MOD_NOREPEAT, g_act[i].vk)) {
            DWORD err = GetLastError();
            g_hkFailed[i] = true;
            logLine(L"hotkey %ls (%ls): НЕ зарегистрирован, ошибка %lu", g_act[i].key, name, err);
            if (failed[0]) wcsncat(failed, L", ", n - wcslen(failed) - 1);
            wcsncat(failed, name, n - wcslen(failed) - 1);
        } else {
            logLine(L"hotkey %ls (%ls): ок", g_act[i].key, name);
        }
    }
    // двойники для цифрового блока - после основных, чтобы не отнять сочетание у другого действия
    for (int i = 0; i < A_COUNT; ++i) {
        UINT twin = numpadTwin(g_act[i].vk);
        if (!twin || g_hkFailed[i]) continue;
        bool ok = RegisterHotKey(g_hwnd, HK_ALT_BASE + i + 1, g_act[i].mods | MOD_NOREPEAT, twin) != 0;
        logLine(L"hotkey %ls: вариант при выключенном NumLock (vk 0x%02X) - %ls", g_act[i].key, twin,
                ok ? L"ок" : L"занят");
    }
}

// GDI+: общие инструменты

static FontFamily* g_ffUI;      // Segoe UI
static FontFamily* g_ffSemi;    // Segoe UI Semibold (или Segoe UI + Bold)
static FontFamily* g_ffNum;     // Bahnschrift SemiBold (или запасные)
static FontFamily* g_ffIcon;    // Segoe Fluent Icons / Segoe MDL2 Assets (может отсутствовать)
static FontFamily* g_ffBrand;   // встроенный Unbounded
static PrivateFontCollection* g_pfc;
static const wchar_t* g_gdiFace = L"Segoe UI";  // шрифт для полей ввода (GDI): встроенный Montserrat, если загрузился
static INT g_semiStyle = FontStyleRegular, g_numStyle = FontStyleRegular;

static FontFamily* tryFamily(const wchar_t* name) {
    FontFamily* f = new FontFamily(name);
    if (f->GetLastStatus() != Ok || !f->IsAvailable()) {
        delete f;
        return nullptr;
    }
    return f;
}

// шрифт из ресурсов: отдельная коллекция на каждый, для полей ввода - еще и в GDI
static FontFamily* loadResFont(int id) {
    HRSRC r = FindResourceW(g_inst, MAKEINTRESOURCEW(id), (LPCWSTR)RT_RCDATA);
    HGLOBAL gl = r ? LoadResource(g_inst, r) : nullptr;
    void* data = gl ? LockResource(gl) : nullptr;
    if (!data) return nullptr;
    DWORD n = 0;
    AddFontMemResourceEx(data, SizeofResource(g_inst, r), nullptr, &n);
    PrivateFontCollection* pc = new PrivateFontCollection();
    if (pc->AddMemoryFont(data, (INT)SizeofResource(g_inst, r)) != Ok || pc->GetFamilyCount() < 1) return nullptr;
    FontFamily* fams = new FontFamily[1];
    INT found = 0;
    pc->GetFamilies(1, fams, &found);
    return found == 1 ? &fams[0] : nullptr;
}

static void initFonts() {
    // основной шрифт программы - встроенный Montserrat
    if (FontFamily* r = loadResFont(IDR_FONT_REG)) {
        FontFamily* sb = loadResFont(IDR_FONT_SEMI);
        g_ffUI = r;
        g_ffSemi = sb ? sb : r->Clone();
        g_semiStyle = sb ? FontStyleRegular : FontStyleBold;
        g_ffNum = g_ffSemi->Clone();
        g_numStyle = g_semiStyle;
        g_gdiFace = L"Montserrat ArcSync";
        g_ffIcon = tryFamily(L"Segoe Fluent Icons");
        if (!g_ffIcon) g_ffIcon = tryFamily(L"Segoe MDL2 Assets");
        goto brand;
    }
    g_ffUI = tryFamily(L"Segoe UI");
    if (!g_ffUI) g_ffUI = FontFamily::GenericSansSerif()->Clone();
    g_ffSemi = tryFamily(L"Segoe UI Semibold");
    if (!g_ffSemi) { g_ffSemi = g_ffUI->Clone(); g_semiStyle = FontStyleBold; }
    g_ffNum = tryFamily(L"Bahnschrift SemiBold");
    if (!g_ffNum) {
        g_ffNum = tryFamily(L"Bahnschrift");
        if (g_ffNum) g_numStyle = FontStyleBold;
        else { g_ffNum = g_ffSemi->Clone(); g_numStyle = g_semiStyle; }
    }
    g_ffIcon = tryFamily(L"Segoe Fluent Icons");
    if (!g_ffIcon) g_ffIcon = tryFamily(L"Segoe MDL2 Assets");
brand:
    // фирменный шрифт из ресурсов
    {
    HRSRC r = FindResourceW(g_inst, MAKEINTRESOURCEW(IDR_BRANDFONT), (LPCWSTR)RT_RCDATA);
    HGLOBAL gl = r ? LoadResource(g_inst, r) : nullptr;
    void* data = gl ? LockResource(gl) : nullptr;
    if (data) {
        g_pfc = new PrivateFontCollection();
        if (g_pfc->AddMemoryFont(data, (INT)SizeofResource(g_inst, r)) == Ok && g_pfc->GetFamilyCount() > 0) {
            FontFamily* fams = new FontFamily[1];
            INT found = 0;
            g_pfc->GetFamilies(1, fams, &found);
            if (found == 1) g_ffBrand = &fams[0];
        }
    }
    }
}

// Семейство шрифта без Font::GetFamily: для встроенных шрифтов (PrivateFontCollection) временный FontFamily
// из GetFamily при удалении освобождает семейство коллекции - дальше программа падает. Поэтому помним сами.
static std::map<Font*, FontFamily*> g_fontFam;
static FontFamily* famOf(Font* f) {
    auto it = g_fontFam.find(f);
    if (it != g_fontFam.end()) return it->second;
    FontFamily* fam = new FontFamily();  // не удаляем - см. выше
    f->GetFamily(fam);
    g_fontFam[f] = fam;
    return fam;
}
static Font* mkFont(FontFamily* fam, REAL px, INT style) {
    Font* f = new Font(fam, px < 4 ? 4 : px, style, UnitPixel);
    g_fontFam[f] = fam;
    return f;
}

static void roundPath(GraphicsPath& p, REAL x, REAL y, REAL w, REAL h, REAL r) {
    p.Reset();
    if (r * 2 > w) r = w / 2;
    if (r * 2 > h) r = h / 2;
    if (r <= 0.5f) { p.AddRectangle(RectF(x, y, w, h)); return; }
    REAL d = r * 2;
    p.AddArc(x, y, d, d, 180, 90);
    p.AddArc(x + w - d, y, d, d, 270, 90);
    p.AddArc(x + w - d, y + h - d, d, d, 0, 90);
    p.AddArc(x, y + h - d, d, d, 90, 90);
    p.CloseFigure();
}

static void fillRound(Graphics& g, const Color& c, const RectF& r, REAL rad) {
    GraphicsPath p;
    roundPath(p, r.X, r.Y, r.Width, r.Height, rad);
    SolidBrush b(c);
    g.FillPath(&b, &p);
}

static void strokeRound(Graphics& g, const Color& c, REAL w, const RectF& r, REAL rad, bool dashed = false) {
    GraphicsPath p;
    roundPath(p, r.X, r.Y, r.Width, r.Height, rad);
    Pen pen(c, w);
    if (dashed) pen.SetDashStyle(DashStyleDash);
    g.DrawPath(&pen, &p);
}

static void fillCircle(Graphics& g, const Color& c, REAL cx, REAL cy, REAL r) {
    SolidBrush b(c);
    g.FillEllipse(&b, cx - r, cy - r, r * 2, r * 2);
}

static StringFormat* typoFormat() {
    static StringFormat* sf = nullptr;
    if (!sf) {
        sf = new StringFormat(StringFormat::GenericTypographic());
        sf->SetFormatFlags(StringFormatFlagsNoWrap | StringFormatFlagsMeasureTrailingSpaces);
    }
    return sf;
}

static REAL textW(Graphics& g, const wchar_t* s, Font* f) {
    s = T(s);
    RectF out;
    g.MeasureString(s, -1, f, PointF(0, 0), typoFormat(), &out);
    return out.Width;
}

// Текст в прямоугольнике: h - 0 слева, 1 по центру, 2 справа; по вертикали - по центру

// ---------- стиль "Стекло": фон окон (сдержанная аврора + зерно + виньетка) и стеклянные карточки ----------
struct BgCache { Bitmap* bmp; int w, h; bool dark; COLORREF acc, bgc; ULONGLONG used; };
static BgCache g_bgc[4] = {};
static void drawAppBg(Graphics& g, int w, int h, const Pal& P) {
    if (w <= 0 || h <= 0) return;
    COLORREF acc = RGB(P.accent.GetR(), P.accent.GetG(), P.accent.GetB()), bgc = RGB(P.bg.GetR(), P.bg.GetG(), P.bg.GetB());
    BgCache* e = nullptr;
    for (auto& c : g_bgc)
        if (c.bmp && c.w == w && c.h == h && c.dark == P.dark && c.acc == acc && c.bgc == bgc) e = &c;
    if (!e) {  // нет в кэше - строим на месте самой старой записи (окна разных размеров не мешают друг другу)
        e = &g_bgc[0];
        for (auto& c : g_bgc)
            if (!c.bmp || c.used < e->used) e = &c;
        delete e->bmp;
        e->bmp = new Bitmap(w, h, PixelFormat32bppARGB);
        e->w = w;
        e->h = h;
        e->dark = P.dark;
        e->acc = acc;
        e->bgc = bgc;
        Bitmap* bmpNew = e->bmp;
        BitmapData bd;
        Rect lr(0, 0, w, h);
        if (bmpNew->LockBits(&lr, ImageLockModeWrite, PixelFormat32bppARGB, &bd) == Ok) {
            const Color& b = P.bg;
            const Color& a = P.accent;
            unsigned rnd = 12345;
            auto blob = [](float x, float y, float cx, float cy, float rx, float ry) {
                float dx = (x - cx) / rx, dy = (y - cy) / ry;
                return expf(-(dx * dx + dy * dy));
            };
            float k1 = P.dark ? 0.10f : 0.06f, k2 = P.dark ? 0.07f : 0.04f, k3 = P.dark ? 0.04f : 0.03f;
            for (int y = 0; y < h; ++y) {
                DWORD* row = (DWORD*)((BYTE*)bd.Scan0 + (size_t)y * bd.Stride);
                for (int x = 0; x < w; ++x) {
                    float b1 = blob((float)x, (float)y, w * 0.15f, -h * 0.06f, w * 0.6f, h * 0.24f + 60);
                    float b2 = blob((float)x, (float)y, w * 0.92f, h * 0.02f, w * 0.45f, h * 0.18f + 50);
                    float b3 = blob((float)x, (float)y, w * 0.5f, h * 1.08f, w * 0.7f, h * 0.2f + 50);
                    rnd = rnd * 1664525u + 1013904223u;
                    float gr = ((rnd >> 24) / 255.0f - 0.5f) * (P.dark ? 5.0f : 4.0f);
                    float vx = (x - w / 2.0f) / (w * 0.75f), vy = (y - h / 2.0f) / (h * 0.75f);
                    float vg = vx * vx + vy * vy - 0.35f;
                    vg = vg < 0 ? 0 : vg > 1 ? 1 : vg;
                    vg *= P.dark ? -6.0f : -4.0f;
                    float r = b.GetR() + a.GetR() * (b1 * k1 + b3 * k3) + 110 * b2 * k2 + gr + vg;
                    float gg = b.GetG() + a.GetG() * (b1 * k1 + b3 * k3) + 90 * b2 * k2 + gr + vg;
                    float bb = b.GetB() + a.GetB() * (b1 * k1 + b3 * k3) + 255 * b2 * k2 + gr + vg;
                    auto cl = [](float v) { return (DWORD)(v < 0 ? 0 : v > 255 ? 255 : v); };
                    row[x] = 0xFF000000u | (cl(r) << 16) | (cl(gg) << 8) | cl(bb);
                }
            }
            bmpNew->UnlockBits(&bd);
        }
    }
    e->used = GetTickCount64();
    g.DrawImage(e->bmp, 0, 0, w, h);
}

// стеклянная карточка: полупрозрачная заливка + тонкая рамка, ярче сверху и гаснет книзу
static void glassCard(Graphics& g, const Pal& P, const RectF& r, REAL rad, BYTE alpha = 0) {
    Color c = P.card;
    fillRound(g, Color(alpha ? alpha : (BYTE)(P.dark ? 175 : 215), c.GetR(), c.GetG(), c.GetB()), r, rad);
    GraphicsPath p;
    roundPath(p, r.X + 0.5f, r.Y + 0.5f, r.Width - 1, r.Height - 1, rad);
    LinearGradientBrush lb(PointF(0, r.Y - 1), PointF(0, r.GetBottom() + 1),
                           P.dark ? Color(46, 255, 255, 255) : Color(40, 0, 0, 0), P.dark ? Color(12, 255, 255, 255) : Color(18, 0, 0, 0));
    Pen pen(&lb, 1.0f);
    g.DrawPath(&pen, &p);
}

// --- кнопка "Карбон": общий стиль всех кнопок программы ---
// Темная карбоновая текстура, тонкая световая грань сверху, черная кромка и тень. Слева - цветная полоса-индикатор
// со свечением (цвет = смысл кнопки); при наведении (hot 0..1) полоса растекается на всю кнопку полупрозрачной заливкой.
// kind: 0 обычная (серая полоса), 1 главная (акцент), 2 опасная (красная), 3 зеленая, 4 включенная (акцент + тон), 5 неактивная
// custom - свой цвет полосы (зеленая "Сохранить", фирменные Steam/Discord...)
static Color liftC(const Color& c, int d) {
    auto f = [d](BYTE v) { int x = v + d; return (BYTE)(x < 0 ? 0 : x > 255 ? 255 : x); };
    return Color(c.GetA(), f(c.GetR()), f(c.GetG()), f(c.GetB()));
}
static const Color CARBON_TEXT(255, 236, 239, 245);  // текст на карбоне - светлый в любой теме
static Color carbonText(int kind) { return kind == 5 ? Color(255, 120, 128, 142) : CARBON_TEXT; }
static Color carbonBar(const Pal& P, int kind, Color custom) {
    if (custom.GetA()) return Color(255, custom.GetR(), custom.GetG(), custom.GetB());
    return kind == 1 || kind == 4 ? P.accent : kind == 2 ? P.bad : kind == 3 ? Color(255, 61, 220, 132) : Color(255, 142, 153, 173);
}
// плавность наведения для всех кнопок: значение тянется к цели за ~350 мс (как в превью: полоса растекается не спеша).
// Окна перерисовываются главным таймером, пока что-то движется (g_btnAnimAt).
struct BtnAnim { REAL cur, tgt; ULONGLONG t; };
static std::map<long long, BtnAnim> g_btnAnim;
static volatile ULONGLONG g_btnAnimAt = 0;
static REAL btnAnimate(const RectF& r, int kind, REAL target) {
    long long key = ((long long)((int)(r.X + r.Width / 2) >> 2) << 36) ^ ((long long)((int)(r.Y + r.Height / 2) >> 2) << 14) ^ ((long long)((int)r.Width >> 3) << 4) ^ kind;
    ULONGLONG now = GetTickCount64();
    auto it = g_btnAnim.find(key);
    if (it == g_btnAnim.end()) {
        if (g_btnAnim.size() > 600) g_btnAnim.clear();
        g_btnAnim[key] = {target, target, now};
        return target;
    }
    BtnAnim& a = it->second;
    if (a.cur == a.tgt) a.t = now;  // стояло - отсчет с этого кадра (без рывка)
    a.tgt = target;
    REAL dt = (REAL)(now - a.t) / 350.0f;
    a.t = now;
    if (a.cur < target) a.cur = min(target, a.cur + dt);
    else if (a.cur > target) a.cur = max(target, a.cur - dt);
    if (a.cur != target) g_btnAnimAt = now;
    return a.cur;
}
// Единый стиль кнопок программы ("Прицел"), см. ниже.
static void premiumBtn(Graphics& g, const Pal& P, const RectF& r, REAL rad, int kind, REAL hot = 0, Color custom = Color(0, 0, 0, 0)) {
    if (r.Width < 2 || r.Height < 2) return;
    hot = hot < 0 ? 0 : hot > 1 ? 1 : hot;
    if (kind == 5) hot = 0;
    hot = btnAnimate(r, kind, hot);
    REAL e = 1 - (1 - hot) * (1 - hot) * (1 - hot);
    // сглаживание - в любом окне, откуда бы ни рисовали
    SmoothingMode smOld = g.GetSmoothingMode();
    PixelOffsetMode poOld = g.GetPixelOffsetMode();
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetPixelOffsetMode(PixelOffsetModeHalf);
    // стиль "Прицел": плоская темная плашка, тонкая рамка, цветные уголки слева-сверху и справа-снизу.
    // При наведении уголки разъезжаются в полную рамку, плашка чуть подкрашивается цветом кнопки.
    REAL u = r.Height / 36.0f;
    if (u < 0.6f) u = 0.6f;
    (void)rad;
    Color bc = kind == 5 ? Color(255, 0x2E, 0x35, 0x42)
             : (kind == 0 && !custom.GetA()) ? Color(255, 0x6B, 0x75, 0x88) : carbonBar(P, kind, custom);
    REAL fr = kind == 4 ? 1.0f : e;  // включенная - рамка собрана всегда
    {
        SolidBrush base(Color(255, 0x1A, 0x20, 0x2B));
        g.FillRectangle(&base, r);
        BYTE ta = (BYTE)(kind == 5 ? 0 : kind == 4 ? 46 + 20 * e : 31 * e);
        if (ta) {
            SolidBrush tint(withA(bc, ta));
            g.FillRectangle(&tint, r);
        }
        Pen kp(Color(255, 0x26, 0x2C, 0x38), 1.0f);
        g.DrawRectangle(&kp, r.X + 0.5f, r.Y + 0.5f, r.Width - 1, r.Height - 1);
    }
    {
        REAL pw = max(1.5f, 2 * u);
        Pen bp(bc, pw);
        bp.SetLineJoin(LineJoinMiter);
        bp.SetStartCap(LineCapFlat);
        bp.SetEndCap(LineCapFlat);
        REAL o = pw / 2, L0 = 7 * u;
        REAL x0 = r.X + o, y0 = r.Y + o, x1 = r.GetRight() - o, y1 = r.GetBottom() - o;
        REAL hl = L0 + (x1 - x0 - L0) * fr, vl = L0 + (y1 - y0 - L0) * fr;
        if (fr >= 0.999f) {
            g.DrawRectangle(&bp, x0, y0, x1 - x0, y1 - y0);
        } else {
            PointF tl[3] = {PointF(x0, y0 + vl), PointF(x0, y0), PointF(x0 + hl, y0)};
            PointF brp[3] = {PointF(x1, y1 - vl), PointF(x1, y1), PointF(x1 - hl, y1)};
            g.DrawLines(&bp, tl, 3);
            g.DrawLines(&bp, brp, 3);
        }
    }
    g.SetSmoothingMode(smOld);
    g.SetPixelOffsetMode(poOld);
}

static void drawTextIn(Graphics& g, const wchar_t* s, Font* f, const Color& c, const RectF& r, int h = 0) {
    s = T(s);
    StringFormat sf(typoFormat());
    sf.SetAlignment(h == 0 ? StringAlignmentNear : (h == 1 ? StringAlignmentCenter : StringAlignmentFar));
    sf.SetLineAlignment(StringAlignmentCenter);
    sf.SetTrimming(StringTrimmingEllipsisCharacter);
    SolidBrush b(c);
    g.DrawString(s, -1, f, r, &sf, &b);
}

// Текст по базовой линии (для цифр таймера)
static void drawTextBaseline(Graphics& g, const wchar_t* s, Font* f, const Color& c, REAL x, REAL baseline) {
    FontFamily& fam = *famOf(f);
    INT st = f->GetStyle();
    UINT16 em = fam.GetEmHeight(st);
    REAL asc = em ? f->GetSize() * fam.GetCellAscent(st) / em : f->GetSize() * 0.8f;
    SolidBrush b(c);
    g.DrawString(s, -1, f, PointF(x, baseline - asc), typoFormat(), &b);
}

static void drawIcon(Graphics& g, wchar_t glyph, const wchar_t* fallback, Font* iconFont, Font* textFont,
                     const Color& c, const RectF& r) {
    wchar_t s[2] = {glyph, 0};
    if (iconFont) drawTextIn(g, s, iconFont, c, r, 1);
    else drawTextIn(g, fallback, textFont, c, r, 1);
}

static void drawMark(Graphics& g, REAL x, REAL y, REAL size);
static void drawLogo(Graphics& g, REAL x, REAL y, REAL size) {
    if (!g_logo || size <= 0) return;
    InterpolationMode im = g.GetInterpolationMode();
    g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
    g.DrawImage(g_logo, RectF(x, y, size, size), 0, 0, (REAL)LOGO_SRC, (REAL)LOGO_SRC, UnitPixel);
    g.SetInterpolationMode(im);
}

// Фирменные полосы Lockstep: четыре диагональные "гоночные" полосы цветов таймера
// (синий - ход, зеленый - "жми", желтый - "готовься", красный - ошибка), срезающие угол под 45°.
// k - угол карточки; a и b - единичные векторы вдоль двух сторон угла внутрь карточки;
// d0 - расстояние первой полосы от угла (по сторонам), band - толщина, step - шаг между полосами.
static void drawStripes(Graphics& g, const Color* cols, PointF k, PointF a, PointF b, REAL d0, REAL band, REAL step,
                        GraphicsPath* clip) {
    GraphicsState st = g.Save();
    if (clip) {
        Region rg(clip);
        g.SetClip(&rg, CombineModeIntersect);
    }
    REAL pad = band * 2;
    for (int i = 0; i < 4; ++i) {
        if (cols[i].GetA() == 0) continue;
        REAL d = d0 + i * step * 1.41421356f;
        PointF p1(k.X + b.X * (d + pad) - a.X * pad, k.Y + b.Y * (d + pad) - a.Y * pad);
        PointF p2(k.X + a.X * (d + pad) - b.X * pad, k.Y + a.Y * (d + pad) - b.Y * pad);
        Pen pen(cols[i], band);
        pen.SetStartCap(LineCapFlat);
        pen.SetEndCap(LineCapFlat);
        g.DrawLine(&pen, p1, p2);
    }
    g.Restore(st);
}

static void loadLogo() {
    HRSRC r = FindResourceW(g_inst, MAKEINTRESOURCEW(IDR_LOGO), (LPCWSTR)RT_RCDATA);
    if (!r) return;
    HGLOBAL gl = LoadResource(g_inst, r);
    BYTE* data = gl ? (BYTE*)LockResource(gl) : nullptr;
    if (!data || SizeofResource(g_inst, r) < (DWORD)(LOGO_SRC * LOGO_SRC * 4)) return;
    g_logo = new Bitmap(LOGO_SRC, LOGO_SRC, LOGO_SRC * 4, PixelFormat32bppPARGB, data);
}

// Темные/светлые контекстные меню (недокументированный uxtheme, Windows 10 1903+; на старых - без эффекта)
static void setMenuTheme(bool dark) {
    static HMODULE ux = LoadLibraryExW(L"uxtheme.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!ux) return;
    typedef int(WINAPI * SetPAM)(int);
    typedef void(WINAPI * Flush)();
    SetPAM set = (SetPAM)(void*)GetProcAddress(ux, MAKEINTRESOURCEA(135));
    Flush fl = (Flush)(void*)GetProcAddress(ux, MAKEINTRESOURCEA(136));
    if (set) set(dark ? 2 : 3);  // 2 = ForceDark, 3 = ForceLight
    if (fl) fl();
}

// Темный/светлый заголовок окна и скругления (Windows 11; на Windows 10 - частично)
static void setWindowFrameTheme(HWND w, const Pal& P) {
    BOOL dark = P.dark ? TRUE : FALSE;
    if (FAILED(DwmSetWindowAttribute(w, 20, &dark, sizeof(dark))))  // DWMWA_USE_IMMERSIVE_DARK_MODE
        DwmSetWindowAttribute(w, 19, &dark, sizeof(dark));         // старые сборки Windows 10
    int corner = 2;                                                 // DWMWCP_ROUND
    DwmSetWindowAttribute(w, 33, &corner, sizeof(corner));
    COLORREF cap = RGB(P.bg.GetR(), P.bg.GetG(), P.bg.GetB());
    COLORREF txt = RGB(P.text.GetR(), P.text.GetG(), P.text.GetB());
    COLORREF brd = RGB(P.border.GetR(), P.border.GetG(), P.border.GetB());
    DwmSetWindowAttribute(w, 35, &cap, sizeof(cap));  // DWMWA_CAPTION_COLOR
    DwmSetWindowAttribute(w, 36, &txt, sizeof(txt));  // DWMWA_TEXT_COLOR
    DwmSetWindowAttribute(w, 34, &brd, sizeof(brd));  // DWMWA_BORDER_COLOR
}

// стили элементов оверлея
// Каждый элемент оверлея можно настроить: текст, шрифт, размер, жирный/курсив и цвет (с прозрачностью).

enum {
    E_TITLE, E_BY, E_HINT, E_DIGITS, E_TENTHS, E_STATUS, E_START,
    E_FR_NICK, E_FR_STAT, E_FR_HEAD,  // оверлей друзей (панель поверх игры)
    E_FL_NICK, E_FL_STAT, E_FL_HEAD, E_TEXT_COUNT,  // список друзей (окно "Друзья")
    E_BG = E_TEXT_COUNT, E_BORDER, E_BAR, E_TRACK, E_WARN, E_GO, E_ST1, E_ST2, E_ST3, E_ST4, E_GEAR, E_FRBTN,
    E_FR_BG, E_FR_BORDER, E_FR_SAME, E_FR_KOBORDER, E_FR_KOBG, E_FR_KOHEART, E_FR_HP, E_FR_ARMOR, E_FL_BG, E_FL_SAME, E_COUNT
};

struct ElemDef {
    const wchar_t* key;
    const wchar_t* name;
    const wchar_t* defText;  // nullptr - у элемента нет редактируемого текста
    REAL baseSize;
    int defBold;
    int numFamily;           // 1 - цифровой шрифт (Bahnschrift)
    const wchar_t* help;
};

static const ElemDef ELEM[E_COUNT] = {
    {L"title", L"Название", L"LOCKSTEP", 10.5f, 1, 0, L"Название в левом верхнем углу оверлея."},
    {L"by", L"Подпись", L"by horr1zzon", 7.2f, 1, 0, L"Подпись под названием."},
    {L"hint", L"Подсказка", L"{key} - свободное перемещение/изменение", 9.5f, 1, 0,
     L"Подсказка под шестеренкой. {key} заменяется на ваше сочетание \"Свободное перемещение/изменение\". "
     L"Если текст не помещается, он автоматически уменьшается."},
    {L"digits", L"Секунды", nullptr, 54, 1, 1, L"Большие цифры таймера. Цвета \"готовься\" и \"жми\" настраиваются отдельно."},
    {L"tenths", L"Десятые доли", nullptr, 21, 1, 1, L"Маленькая цифра десятых долей секунды справа от секунд."},
    {L"status", L"Статус синхронизации", nullptr, 10, 1, 0,
     L"\"Пилюля\" NTP внизу. Без своего цвета она меняет цвет по состоянию: зеленый - отлично, желтый - терпимо, красный - нет связи."},
    {L"start", L"Секунда старта", L"старт :{sec}", 9.5f, 0, 0, L"Надпись справа внизу. {sec} заменяется на секунду старта."},
    {L"frnick", L"Ники", nullptr, 11.5f, 1, 0, L"Ники в панели друзей поверх игры (и ваш ник в верхней строке)."},
    {L"frstatus", L"Статусы", nullptr, 10, 0, 0,
     L"Надписи \"в рейде\", \"в Сперанце\" и т.п. Без своего цвета они окрашены по статусу: зеленый - в игре, синий - в сети."},
    {L"frhead", L"Заголовок", nullptr, 9.5f, 1, 0, L"Строка \"ДРУЗЬЯ · 3 из 5 в сети\"."},
    {L"flnick", L"Ники", nullptr, 14, 1, 0, L"Ники друзей в окне \"Друзья\"."},
    {L"flstatus", L"Статусы", nullptr, 12, 0, 0,
     L"Статус под ником в окне \"Друзья\". Без своего цвета окрашен по статусу: зеленый - в игре, синий - в сети, серый - не в сети."},
    {L"flhead", L"Заголовки групп", nullptr, 12, 1, 0, L"Названия групп в окне \"Друзья\": \"ИЗБРАННЫЕ\", \"В ИГРЕ\", \"В СЕТИ\" и т.д."},
    {L"bg", L"Фон", nullptr, 0, 0, 0, L"Цвет фона карточки. Прозрачность фона - ползунком справа от круга."},
    {L"border", L"Рамка", nullptr, 0, 0, 0, L"Рамка вокруг оверлея таймера. Когда оверлей откреплен, она толще - так видно режим."},
    {L"bar", L"Полоса минуты", nullptr, 0, 0, 0, L"Заполнение полосы прогресса минуты."},
    {L"track", L"Дорожка полосы", nullptr, 0, 0, 0, L"Фон под полосой прогресса."},
    {L"warn", L"Цвет \"готовься\"", nullptr, 0, 0, 0, L"Цвет цифр и полосы за 5 секунд до секунды старта."},
    {L"go", L"Цвет \"жми\"", nullptr, 0, 0, 0, L"Цвет цифр и полосы на самой секунде старта."},
    {L"stripe1", L"Полоса 1", nullptr, 0, 0, 0, L"Ближняя к углу декоративная полоса. Прозрачность 0% - полоса скрыта."},
    {L"stripe2", L"Полоса 2", nullptr, 0, 0, 0, L"Вторая декоративная полоса."},
    {L"stripe3", L"Полоса 3", nullptr, 0, 0, 0, L"Третья декоративная полоса."},
    {L"stripe4", L"Полоса 4", nullptr, 0, 0, 0, L"Дальняя от угла декоративная полоса."},
    {L"gear", L"Шестеренка", nullptr, 0, 0, 0, L"Значок настроек в правом верхнем углу."},
    {L"frbtn", L"Кнопка друзей", nullptr, 0, 0, 0, L"Значок слева от шестеренки - открывает список друзей. Виден, когда оверлей откреплен."},
    {L"frbg", L"Фон панели", nullptr, 0, 0, 0, L"Фон панели друзей. Прозрачность - ползунком справа от круга."},
    {L"frborder", L"Рамка панели", nullptr, 0, 0, 0, L"Тонкая рамка вокруг панели друзей."},
    {L"frsame", L"\"Играет с тобой\"", nullptr, 0, 0, 0, L"Цвет друга, который в одном рейде с вами (по умолчанию золотой)."},
    {L"frkoborder", L"Нокаут: обводка", nullptr, 0, 0, 0, L"Обводка строки друга, который нокнут в одном рейде с вами."},
    {L"frkobg", L"Нокаут: фон", nullptr, 0, 0, 0, L"Фон строки нокнутого друга. Прозрачность - ползунком справа от круга."},
    {L"frkoheart", L"Нокаут: сердце", nullptr, 0, 0, 0, L"Значок разбитого сердца справа в строке нокнутого друга."},
    {L"frhp", L"Здоровье", nullptr, 0, 0, 0, L"Полоса здоровья друга в одном рейде с вами. Когда здоровья мало (30% и меньше), она красная."},
    {L"frarmor", L"Броня", nullptr, 0, 0, 0, L"Блоки брони друга в одном рейде с вами: 4, 7 или 9 - смотря какой щит надет."},
    {L"flbg", L"Фон окна", nullptr, 0, 0, 0, L"Фон окна \"Друзья\". Без своего цвета - как у всей программы."},
    {L"flsame", L"\"Играет с тобой\"", nullptr, 0, 0, 0, L"Подсветка друга, который в одном рейде с вами (по умолчанию золотая)."},
};
// раздел настройки элемента: 0 - оверлей таймера, 1 - оверлей друзей (панель поверх игры), 2 - список друзей (окно)
static int elSec(int e) {
    if ((e >= E_FR_NICK && e <= E_FR_HEAD) || (e >= E_FR_BG && e <= E_FR_ARMOR)) return 1;
    if ((e >= E_FL_NICK && e <= E_FL_HEAD) || e >= E_FL_BG) return 2;
    return 0;
}

struct Look {
    wchar_t text[96];
    wchar_t font[64];
    int size;      // %
    int bold;
    int italic;
    int hasColor;
    ARGB color;
};

static Look g_look[E_COUNT];
static ARGB g_recent[8];
static volatile LONG g_lookGen = 0;  // меняется при любой правке оформления - панель друзей перерисовывается

static void lookReset(int e) {
    Look& l = g_look[e];
    l.text[0] = 0;
    l.font[0] = 0;
    l.size = 100;
    l.bold = ELEM[e].defBold;
    l.italic = 0;
    l.hasColor = 0;
    l.color = 0;
}

static bool lookIsDefault(int e) {
    const Look& l = g_look[e];
    return !l.text[0] && !l.font[0] && l.size == 100 && l.bold == ELEM[e].defBold && !l.italic && !l.hasColor;
}

static Color lookDefault(int e) {
    const Pal& P = elSec(e) == 2 ? pal() : PAL_DARK;  // оверлеи не зависят от темы, окно "Друзья" - зависит
    switch (e) {
    case E_TITLE: return P.text;
    case E_BY: return P.muted;
    case E_HINT: return P.muted;
    case E_DIGITS: return P.text;
    case E_TENTHS: return P.muted;
    case E_STATUS: return P.go;
    case E_START: return P.muted;
    case E_BG: return withA(P.bg, 246);
    case E_BORDER: return P.dark ? Color(30, 255, 255, 255) : Color(26, 0, 0, 0);
    case E_BAR: return P.accent;
    case E_TRACK: return P.track;
    case E_WARN: return P.warn;
    case E_GO: return P.go;
    case E_ST1: return P.accent;
    case E_ST2: return P.go;
    case E_ST3: return P.warn;
    case E_ST4: return P.bad;
    case E_GEAR: return P.muted;
    case E_FRBTN: return P.text;
    case E_FR_NICK: return P.text;
    case E_FR_STAT: return P.go;
    case E_FR_HEAD: return P.muted;
    case E_FR_BG: return withA(P.bg, 235);
    case E_FR_BORDER: return P.dark ? Color(80, 255, 255, 255) : Color(60, 0, 0, 0);
    case E_FR_SAME: return P.dark ? Color(255, 255, 196, 46) : Color(255, 214, 150, 0);
    case E_FR_KOBORDER: return P.bad;
    case E_FR_KOBG: return withA(P.bad, 230);
    case E_FR_KOHEART: return Color(255, 255, 255, 255);
    case E_FR_HP: return Color(255, 242, 244, 248);
    case E_FR_ARMOR: return Color(255, 74, 163, 255);
    case E_FL_NICK: return P.text;
    case E_FL_STAT: return P.go;
    case E_FL_HEAD: return P.muted;
    case E_FL_BG: return P.bg;
    case E_FL_SAME: return P.dark ? Color(255, 255, 196, 46) : Color(255, 214, 150, 0);
    }
    return P.text;
}

static Color lookColor(int e) { return g_look[e].hasColor ? Color(g_look[e].color) : lookDefault(e); }
static const wchar_t* lookText(int e) { return g_look[e].text[0] ? g_look[e].text : T(ELEM[e].defText); }

// "#RRGGBB" или "#RRGGBBAA" (как в CSS)
static bool parseHex(const wchar_t* s, ARGB& out) {
    while (*s == L' ' || *s == L'\t') ++s;
    if (*s == L'#') ++s;
    int n = 0;
    unsigned v[8];
    for (; s[n] && n < 9; ++n) {
        wchar_t c = s[n];
        if (c >= L'0' && c <= L'9') v[n] = c - L'0';
        else if (c >= L'a' && c <= L'f') v[n] = c - L'a' + 10;
        else if (c >= L'A' && c <= L'F') v[n] = c - L'A' + 10;
        else if (c == L' ') break;
        else return false;
        if (n >= 8) return false;
    }
    if (n != 6 && n != 8) return false;
    unsigned r = v[0] * 16 + v[1], g = v[2] * 16 + v[3], b = v[4] * 16 + v[5];
    unsigned a = n == 8 ? v[6] * 16 + v[7] : 255;
    out = Color::MakeARGB((BYTE)a, (BYTE)r, (BYTE)g, (BYTE)b);
    return true;
}

static void formatHex(ARGB c, wchar_t* out, size_t n) {
    Color col(c);
    if (col.GetA() == 255) swprintf(out, n, L"#%02x%02x%02x", col.GetR(), col.GetG(), col.GetB());
    else swprintf(out, n, L"#%02x%02x%02x%02x", col.GetR(), col.GetG(), col.GetB(), col.GetA());
}

static void lookLoad() {
    for (int e = 0; e < E_COUNT; ++e) {
        lookReset(e);
        if (e == E_TITLE || e == E_BY) continue;  // фирменные - не настраиваются
        Look& l = g_look[e];
        wchar_t k[64], buf[128];
        swprintf(k, 64, L"%ls.text", ELEM[e].key);
        GetPrivateProfileStringW(L"look", k, L"", l.text, 96, g_cfgPath);
        swprintf(k, 64, L"%ls.font", ELEM[e].key);
        GetPrivateProfileStringW(L"look", k, L"", l.font, 64, g_cfgPath);
        swprintf(k, 64, L"%ls.size", ELEM[e].key);
        l.size = readInt(L"look", k, 100);
        if (l.size < 40 || l.size > 250) l.size = 100;
        swprintf(k, 64, L"%ls.bold", ELEM[e].key);
        l.bold = readInt(L"look", k, ELEM[e].defBold) ? 1 : 0;
        swprintf(k, 64, L"%ls.italic", ELEM[e].key);
        l.italic = readInt(L"look", k, 0) ? 1 : 0;
        swprintf(k, 64, L"%ls.color", ELEM[e].key);
        GetPrivateProfileStringW(L"look", k, L"", buf, 128, g_cfgPath);
        ARGB c;
        if (buf[0] && parseHex(buf, c)) { l.hasColor = 1; l.color = c; }
    }
    wchar_t buf[256];
    GetPrivateProfileStringW(L"look", L"recent", L"", buf, 256, g_cfgPath);
    int n = 0;
    wchar_t* save = nullptr;
    for (wchar_t* tok = wcstok_s(buf, L";", &save); tok && n < 8; tok = wcstok_s(nullptr, L";", &save)) {
        ARGB c;
        if (parseHex(tok, c)) g_recent[n++] = c;
    }
}

static void lookSave() {
    for (int e = 0; e < E_COUNT; ++e) {
        const Look& l = g_look[e];
        wchar_t k[64], v[128];
        swprintf(k, 64, L"%ls.text", ELEM[e].key);
        WritePrivateProfileStringW(L"look", k, l.text[0] ? l.text : nullptr, g_cfgPath);
        swprintf(k, 64, L"%ls.font", ELEM[e].key);
        WritePrivateProfileStringW(L"look", k, l.font[0] ? l.font : nullptr, g_cfgPath);
        swprintf(k, 64, L"%ls.size", ELEM[e].key);
        swprintf(v, 128, L"%d", l.size);
        WritePrivateProfileStringW(L"look", k, l.size != 100 ? v : nullptr, g_cfgPath);
        swprintf(k, 64, L"%ls.bold", ELEM[e].key);
        swprintf(v, 128, L"%d", l.bold);
        WritePrivateProfileStringW(L"look", k, l.bold != ELEM[e].defBold ? v : nullptr, g_cfgPath);
        swprintf(k, 64, L"%ls.italic", ELEM[e].key);
        WritePrivateProfileStringW(L"look", k, l.italic ? L"1" : nullptr, g_cfgPath);
        swprintf(k, 64, L"%ls.color", ELEM[e].key);
        formatHex(l.color, v, 128);
        WritePrivateProfileStringW(L"look", k, l.hasColor ? v : nullptr, g_cfgPath);
    }
    wchar_t buf[256] = L"";
    for (int i = 0; i < 8 && g_recent[i]; ++i) {
        wchar_t h[16];
        formatHex(g_recent[i], h, 16);
        if (buf[0]) wcscat(buf, L";");
        wcscat(buf, h);
    }
    WritePrivateProfileStringW(L"look", L"recent", buf[0] ? buf : nullptr, g_cfgPath);
}

// код стиля: оформление одной строкой, чтобы поделиться с друзьями
static const char B64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

// sec - раздел "Внешнего вида", из которого скопирован код (-1 - весь стиль, например "Мои стили").
// Строку "#sec" старые версии пропускают (в ней меньше 7 полей).
static void styleToCode(wchar_t* out, size_t n, int sec = -1) {
    static wchar_t plain[8192];
    plain[0] = 0;
    if (sec >= 0) swprintf(plain, 8192, L"#sec\t%d\n", sec);
    for (int e = 0; e < E_COUNT; ++e) {
        const Look& l = g_look[e];
        if (lookIsDefault(e)) continue;
        wchar_t line[400], hex[16];
        formatHex(l.color, hex, 16);
        swprintf(line, 400, L"%ls\t%ls\t%ls\t%d\t%d\t%d\t%ls\n", ELEM[e].key, l.text, l.font, l.size, l.bold, l.italic,
                 l.hasColor ? hex : L"");
        wcsncat(plain, line, 8191 - wcslen(plain));
    }
    static char utf8[16384];
    int len = WideCharToMultiByte(CP_UTF8, 0, plain, -1, utf8, sizeof(utf8), nullptr, nullptr) - 1;
    if (len < 0) len = 0;
    wcsncpy(out, L"ARCSYNC1:", n);
    size_t o = wcslen(out);
    for (int i = 0; i < len && o + 5 < n; i += 3) {
        unsigned v = (unsigned char)utf8[i] << 16;
        if (i + 1 < len) v |= (unsigned char)utf8[i + 1] << 8;
        if (i + 2 < len) v |= (unsigned char)utf8[i + 2];
        out[o++] = B64[(v >> 18) & 63];
        out[o++] = B64[(v >> 12) & 63];
        out[o++] = i + 1 < len ? B64[(v >> 6) & 63] : L'=';
        out[o++] = i + 2 < len ? B64[v & 63] : L'=';
    }
    out[o] = 0;
}

// Код стиля применяется во всех разделах. Если в коде нет настроек какого-то раздела (например, код сделан
// в "Оверлее друзей", а вставлен в "Оверлей таймера"), раздел получает оформление по смыслу из другого:
// основной текст -> основной текст, второстепенный -> второстепенный, фон -> фон, рамка -> рамка.
// Переносятся шрифт, размер, жирный/курсив и цвет; сам текст надписей - нет.
enum { R_NONE, R_MAIN, R_SUB, R_HEAD, R_BG, R_BORDER, R_SAME };
static int elRole(int e) {
    switch (e) {
    case E_DIGITS: case E_TENTHS: case E_FR_NICK: case E_FL_NICK: return R_MAIN;
    case E_HINT: case E_START: case E_FR_STAT: case E_FL_STAT: return R_SUB;
    case E_FR_HEAD: case E_FL_HEAD: return R_HEAD;
    case E_BG: case E_FR_BG: case E_FL_BG: return R_BG;
    case E_BORDER: case E_FR_BORDER: return R_BORDER;
    case E_FR_SAME: case E_FL_SAME: return R_SAME;
    }
    return R_NONE;  // название, подпись, статус NTP, полосы, цвета "готовься"/"жми", нокаут - только свои
}
static void styleAdapt(const bool* has) {
    bool secHas[3] = {};
    for (int e = 0; e < E_COUNT; ++e)
        if (has[e] && e != E_TITLE && e != E_BY) secHas[elSec(e)] = true;
    // откуда брать для пустого раздела: оверлей друзей и список друзей похожи - сначала друг из друга
    static const int pref[3][2] = {{1, 2}, {2, 0}, {1, 0}};
    for (int t = 0; t < 3; ++t) {
        if (secHas[t]) continue;
        int src = -1;
        for (int i = 0; i < 2 && src < 0; ++i)
            if (secHas[pref[t][i]]) src = pref[t][i];
        if (src < 0) continue;
        auto find = [&](int role) {
            for (int e = 0; e < E_COUNT; ++e)
                if (has[e] && elSec(e) == src && elRole(e) == role) return e;
            return -1;
        };
        for (int e = 0; e < E_COUNT; ++e) {
            int r = elRole(e);
            if (elSec(e) != t || r == R_NONE) continue;
            int from = find(r);
            if (from < 0 && r == R_HEAD) from = find(R_SUB);  // у таймера нет заголовка - берем второстепенный текст
            if (from < 0 && (r == R_HEAD || r == R_SUB)) from = find(R_MAIN);
            if (from < 0) continue;
            const Look& a = g_look[from];
            Look& l = g_look[e];
            bool text = r == R_MAIN || r == R_SUB || r == R_HEAD;
            if (text) {
                wcscpy(l.font, a.font);
                l.size = a.size;
                l.bold = a.bold;
                l.italic = a.italic;
            }
            l.hasColor = a.hasColor;
            l.color = a.color;
        }
    }
}

// Перенос настроек одного элемента на другой из другого раздела: только то, что в источнике изменено
// (шрифт, размер, жирный, курсив, цвет). Текст надписей не переносится.
static bool lookTransfer(int to, int from, const Look& a) {
    Look& l = g_look[to];
    bool any = false;
    if (a.font[0]) { wcscpy(l.font, a.font); any = true; }
    if (a.size != 100) { l.size = a.size; any = true; }
    if (a.bold != ELEM[from].defBold) { l.bold = a.bold; any = true; }
    if (a.italic) { l.italic = 1; any = true; }
    if (a.hasColor) { l.hasColor = 1; l.color = a.color; any = true; }
    return any;
}

// Результат: 0 - не код стиля, 1 - применен весь стиль, 2 - перенесен из другого раздела в раздел targetSec,
// 3 - код из другого раздела, но общих с targetSec настроек в нем нет (ничего не изменено).
// targetSec - раскрытый раздел "Внешнего вида" (-1 - применить весь стиль как есть).
static int styleFromCode(const wchar_t* code, int targetSec = -1) {
    while (*code == L' ' || *code == L'\r' || *code == L'\n') ++code;
    if (wcsncmp(code, L"ARCSYNC1:", 9) != 0) return false;
    code += 9;
    static char utf8[16384];
    int o = 0;
    unsigned acc = 0;
    int bits = 0;
    for (; *code && o < (int)sizeof(utf8) - 1; ++code) {
        const char* p = strchr(B64, (char)*code);
        if (*code == L'=' || !p || !*code) {
            if (*code == L'=' || *code == L' ' || *code == L'\r' || *code == L'\n') continue;
            return false;
        }
        acc = (acc << 6) | (unsigned)(p - B64);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            utf8[o++] = (char)((acc >> bits) & 0xFF);
        }
    }
    utf8[o] = 0;
    static wchar_t plain[8192];
    if (!MultiByteToWideChar(CP_UTF8, 0, utf8, -1, plain, 8192)) return false;
    static Look backup[E_COUNT];
    memcpy(backup, g_look, sizeof(g_look));
    for (int e = 0; e < E_COUNT; ++e) lookReset(e);
    bool has[E_COUNT] = {};
    int srcSec = -1;
    wchar_t* save = nullptr;
    for (wchar_t* line = wcstok_s(plain, L"\n", &save); line; line = wcstok_s(nullptr, L"\n", &save)) {
        if (!wcsncmp(line, L"#sec\t", 5)) { srcSec = _wtoi(line + 5); if (srcSec < 0 || srcSec > 2) srcSec = -1; continue; }
        wchar_t* f[7] = {};
        int nf = 0;
        wchar_t* p = line;
        f[nf++] = p;
        while (*p && nf < 7) {
            if (*p == L'\t') { *p = 0; f[nf++] = p + 1; }
            ++p;
        }
        if (nf < 7) continue;
        for (int e = 0; e < E_COUNT; ++e) {
            if (wcscmp(f[0], ELEM[e].key) || e == E_TITLE || e == E_BY) continue;
            Look& l = g_look[e];
            wcsncpy(l.text, f[1], 95);
            l.text[95] = 0;
            wcsncpy(l.font, f[2], 63);
            l.font[63] = 0;
            l.size = _wtoi(f[3]);
            if (l.size < 40 || l.size > 250) l.size = 100;
            l.bold = _wtoi(f[4]) ? 1 : 0;
            l.italic = _wtoi(f[5]) ? 1 : 0;
            ARGB c;
            if (f[6][0] && parseHex(f[6], c)) { l.hasColor = 1; l.color = c; }
            has[e] = !lookIsDefault(e);
        }
    }
    if (srcSec < 0 || targetSec < 0 || srcSec == targetSec) {
        styleAdapt(has);  // весь стиль; пустые в коде разделы - по смыслу из других
        return 1;
    }
    // Код скопирован в другом разделе: остальное оформление не трогаем, в раздел targetSec переносим
    // изменения из раздела srcSec по общим параметрам (см. elRole).
    static Look src[E_COUNT];
    memcpy(src, g_look, sizeof(g_look));
    memcpy(g_look, backup, sizeof(g_look));
    auto find = [&](int role) {
        for (int e = 0; e < E_COUNT; ++e)
            if (has[e] && elSec(e) == srcSec && elRole(e) == role) return e;
        return -1;
    };
    bool any = false;
    for (int e = 0; e < E_COUNT; ++e) {
        int r = elRole(e);
        if (elSec(e) != targetSec || r == R_NONE) continue;
        int from = find(r);
        if (from < 0 && r == R_HEAD) from = find(R_SUB);  // у таймера нет заголовка - второстепенный текст
        if (from < 0) continue;
        bool text = r == R_MAIN || r == R_SUB || r == R_HEAD;
        Look a = src[from];
        if (!text) { a.font[0] = 0; a.size = 100; a.bold = ELEM[from].defBold; a.italic = 0; }  // у фона/рамки только цвет
        any |= lookTransfer(e, from, a);
    }
    return any ? 2 : 3;
}

// шрифты элементов
static FontFamily* g_ffNumReg;  // Bahnschrift обычный (для "не жирных" цифр)
struct FamCache { wchar_t name[64]; FontFamily* f; };
static FamCache g_famCache[64];
static int g_famCount = 0;

static FontFamily* familyByName(const wchar_t* n) {
    for (int i = 0; i < g_famCount; ++i)
        if (!wcscmp(g_famCache[i].name, n)) return g_famCache[i].f;
    FontFamily* f = tryFamily(n);
    if (g_famCount < 64) {
        wcsncpy(g_famCache[g_famCount].name, n, 63);
        g_famCache[g_famCount].name[63] = 0;
        g_famCache[g_famCount].f = f;
        ++g_famCount;
    }
    return f;
}

static void elemFamily(int e, FontFamily*& fam, INT& style) {
    if ((e == E_TITLE || e == E_BY) && g_ffBrand) {  // фирменные надписи - всегда встроенным шрифтом
        fam = g_ffBrand;
        style = FontStyleRegular;  // шрифт уже жирный
        return;
    }
    const Look& l = g_look[e];
    INT it = l.italic ? FontStyleItalic : 0;
    if (l.font[0]) {
        FontFamily* f = familyByName(l.font);
        if (f) {
            fam = f;
            style = (l.bold ? FontStyleBold : FontStyleRegular) | it;
            if (!f->IsStyleAvailable(style)) style = f->IsStyleAvailable(FontStyleRegular | it) ? (FontStyleRegular | it) : FontStyleRegular;
            return;
        }
    }
    if (ELEM[e].numFamily) {
        if (l.bold) { fam = g_ffNum; style = g_numStyle | it; }
        else { fam = g_ffNumReg ? g_ffNumReg : g_ffUI; style = FontStyleRegular | it; }
    } else {
        if (l.bold) { fam = g_ffSemi; style = g_semiStyle | it; }
        else { fam = g_ffUI; style = FontStyleRegular | it; }
    }
}

// Подстановки в шаблонах: {key} - сочетание "Свободное перемещение/изменение", {sec} - секунда старта
static void expandText(const wchar_t* tpl, wchar_t* out, size_t n) {
    out[0] = 0;
    wchar_t key[96];
    if (g_act[A_LOCK].vk) hotkeyName(g_act[A_LOCK].mods, g_act[A_LOCK].vk, key, 96);
    else wcscpy(key, L"меню в трее");
    wchar_t sec[8];
    swprintf(sec, 8, L"%02d", cfg.target);
    size_t o = 0;
    for (const wchar_t* p = tpl; *p && o + 1 < n;) {
        const wchar_t* rep = nullptr;
        if (!wcsncmp(p, L"{key}", 5)) { rep = key; p += 5; }
        else if (!wcsncmp(p, L"{sec}", 5)) { rep = sec; p += 5; }
        if (rep) {
            for (; *rep && o + 1 < n; ++rep) out[o++] = *rep;
        } else {
            out[o++] = *p++;
        }
    }
    out[o] = 0;
}

// оверлей

static Font* oFont[E_TEXT_COUNT];
static Font *oIcon, *oIconSm;
static REAL g_digCell = 0;

static int px(double v) { return (int)lround(v * cfg.scale / 100.0); }
static REAL X(REAL v) { return v * cfg.scale / 100.0f; }

static void makeOverlayFonts() {
    InterlockedIncrement(&g_lookGen);
    for (Font*& f : oFont) { delete f; f = nullptr; }
    delete oIcon;
    delete oIconSm;
    oIcon = oIconSm = nullptr;
    for (int e = 0; e < E_TEXT_COUNT; ++e) {
        FontFamily* fam;
        INT st;
        elemFamily(e, fam, st);
        REAL k = cfg.compact && (e == E_DIGITS || e == E_TENTHS) ? 0.72f : 1.0f;
        oFont[e] = mkFont(fam, X(ELEM[e].baseSize * g_look[e].size / 100.0f * k), st);
    }
    if (g_ffIcon) {
        oIcon = mkFont(g_ffIcon, X(12.5f), FontStyleRegular);
        oIconSm = mkFont(g_ffIcon, X(10), FontStyleRegular);
    }
    // ширина "ячейки" цифры: у шрифта цифры могут быть разной ширины - выравниваем вручную, чтобы не прыгали
    Bitmap tmp(1, 1, PixelFormat32bppPARGB);
    Graphics g(&tmp);
    g_digCell = 0;
    for (wchar_t ch = L'0'; ch <= L'9'; ++ch) {
        wchar_t s[2] = {ch, 0};
        REAL w = textW(g, s, oFont[E_DIGITS]);
        if (w > g_digCell) g_digCell = w;
    }
}

static void flash(const wchar_t* text, DWORD ms = 2000) {
    wcsncpy(g_flash, text, 127);
    g_flash[127] = 0;
    g_flashUntil = GetTickCount64() + ms;
    g_dirty = true;
}

// плавная смена цвета
struct ColorAnim { ARGB from = 0, to = 0; ULONGLONG start = 0; };
static ColorAnim g_animDig, g_animBar;
static bool g_animActive = false;

static Color animColor(ColorAnim& a, const Color& target, ULONGLONG now, int ms = 220) {
    ARGB t = target.GetValue();
    if (!a.to) { a.from = a.to = t; a.start = 0; }
    if (t != a.to) {
        Color cur = animColor(a, Color(a.to), now, ms);  // от текущего промежуточного цвета
        a.from = cur.GetValue();
        a.to = t;
        a.start = now;
    }
    if (!a.start || now - a.start >= (ULONGLONG)ms) return Color(a.to);
    double k = (double)(now - a.start) / ms;
    k = k * k * (3 - 2 * k);
    Color f(a.from), to(a.to);
    g_animActive = true;
    return Color((BYTE)lround(f.GetA() + (to.GetA() - f.GetA()) * k), (BYTE)lround(f.GetR() + (to.GetR() - f.GetR()) * k),
                 (BYTE)lround(f.GetG() + (to.GetG() - f.GetG()) * k), (BYTE)lround(f.GetB() + (to.GetB() - f.GetB()) * k));
}

// вспышка карточки на секунде старта
static ULONGLONG g_goFlashStart = 0;
static const int GO_FLASH_MS = 700;

static void drawGoFlash(Graphics& g, GraphicsPath& card, ULONGLONG now) {
    if (!g_goFlashStart || now - g_goFlashStart >= (ULONGLONG)GO_FLASH_MS) return;
    double t = (double)(now - g_goFlashStart) / GO_FLASH_MS;
    double a = (1 - t) * (1 - t);
    Color go = lookColor(E_GO);
    SolidBrush b(withA(go, (BYTE)lround(a * 70)));
    g.FillPath(&b, &card);
    Pen pen(withA(go, (BYTE)lround(a * 255)), max(2.0f, X(2.5f)));
    g.DrawPath(&pen, &card);
    g_animActive = true;
}

// появление и исчезновение
static double g_fade = 0, g_fadeFrom = 0, g_fadeTo = 0;
static ULONGLONG g_fadeStart = 0;
static const int FADE_MS = 220;

// Текст, который сам уменьшается, если не помещается по ширине
static void drawTextFit(Graphics& g, const wchar_t* s, Font* f, const Color& c, const RectF& r, int h) {
    s = T(s);
    REAL w = textW(g, s, f);
    if (w <= r.Width || w <= 0) { drawTextIn(g, s, f, c, r, h); return; }
    Font f2(famOf(f), max(4.0f, f->GetSize() * r.Width / w * 0.92f), f->GetStyle(), UnitPixel);
    drawTextIn(g, s, &f2, c, r, h);
}

// Значок "друзья": два силуэта (голова + плечи), задний меньше и прозрачнее. r - половина размера значка.
static void drawFriendsIcon(Graphics& g, REAL cx, REAL cy, REAL r, Color c) {
    auto person = [&](REAL x, REAL y, REAL s, Color col) {
        SolidBrush b(col);
        REAL hr = s * 0.34f;                        // голова
        g.FillEllipse(&b, x - hr, y - s * 0.62f - hr, hr * 2, hr * 2);
        GraphicsPath p;                             // плечи - полукруг с плоским низом
        REAL sw = s * 0.78f, top = y - s * 0.12f;
        p.AddArc(x - sw, top, sw * 2, s * 1.5f, 180.0f, 180.0f);
        p.CloseFigure();
        Region clip(RectF(x - sw - 1, top - 1, sw * 2 + 2, y + s * 0.62f - top + 1));
        Region old;
        g.GetClip(&old);
        g.SetClip(&clip, CombineModeIntersect);
        g.FillPath(&b, &p);
        g.SetClip(&old);
    };
    person(cx + r * 0.42f, cy - r * 0.05f, r * 0.78f, withA(c, (BYTE)(c.GetA() * 0.55f)));  // сзади справа
    person(cx - r * 0.22f, cy + r * 0.12f, r * 0.98f, c);
}

static void paintOverlay(Graphics& g) {
    OvPal ovp;
    const Pal& P = pal();
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetPixelOffsetMode(PixelOffsetModeHalf);
    g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    g.Clear(Color(0, 0, 0, 0));

    // карточка "Стекло": градиент сверху вниз (чуть светлее сверху), мягкое свечение акцента у верхнего края
    REAL rad = X(cfg.compact ? 16 : 18);
    GraphicsPath card;
    roundPath(card, 0.5f, 0.5f, W - 1.0f, H - 1.0f, rad);
    {
        Color bc = lookColor(E_BG);
        auto mix = [](const Color& c, int d, BYTE a) {
            return Color(a, (BYTE)max(0, min(255, c.GetR() + d)), (BYTE)max(0, min(255, c.GetG() + d)), (BYTE)max(0, min(255, c.GetB() + d)));
        };
        LinearGradientBrush lg(PointF(0, 0), PointF(0, (REAL)H + 1), mix(bc, P.dark ? 9 : 4, bc.GetA()), mix(bc, P.dark ? -4 : -6, bc.GetA()));
        g.FillPath(&lg, &card);
        Region old;
        g.GetClip(&old);
        g.SetClip(&card);
        GraphicsPath gp;
        gp.AddEllipse((REAL)W * 0.08f, -(REAL)H * 0.55f, (REAL)W * 0.84f, (REAL)H * 0.9f);
        PathGradientBrush pg(&gp);
        Color ac = lookColor(E_BAR);
        Color cen(P.dark ? 46 : 28, ac.GetR(), ac.GetG(), ac.GetB()), edge(0, ac.GetR(), ac.GetG(), ac.GetB());
        pg.SetCenterColor(cen);
        INT n = 1;
        pg.SetSurroundColors(&edge, &n);
        g.FillPath(&pg, &gp);
        g.SetClip(&old);
    }

    ULONGLONG nowT = GetTickCount64();
    g_animActive = false;

    // рамка: закрепленный - тонкая подсветка, ярче сверху и гаснет книзу; открепленный - акцентная, чтобы видно режим
    if (cfg.locked) {
        Color b = lookColor(E_BORDER);
        bool custom = g_look[E_BORDER].hasColor;
        Color top = custom ? b : (P.dark ? Color(90, 255, 255, 255) : Color(60, 0, 0, 0));
        Color bot = custom ? withA(b, (BYTE)(b.GetA() / 3)) : (P.dark ? Color(16, 255, 255, 255) : Color(20, 0, 0, 0));
        LinearGradientBrush lb(PointF(0, 0), PointF(0, (REAL)H + 1), top, bot);
        Pen pen(&lb, 1.0f);
        g.DrawPath(&pen, &card);
    } else {  // открепленный - рамка толще, чтобы видно режим; свой цвет рамки действует и здесь
        Pen pen(g_look[E_BORDER].hasColor ? lookColor(E_BORDER) : P.accent, max(1.5f, X(1.5f)));
        g.DrawPath(&pen, &card);
    }

    if (cfg.compact) {
        // компактный режим: только секунды, полоса и точка статуса
        double m = fmod(clockNow(), 60.0);
        if (m < 0) m += 60.0;
        int sec = (int)m;
        int tenth = min(9, (int)((m - sec) * 10.0));
        int d = ((cfg.target - sec) % 60 + 60) % 60;
        Color secColor = animColor(g_animDig, d == 0 ? lookColor(E_GO) : (d <= 5 ? lookColor(E_WARN) : lookColor(E_DIGITS)), nowT);
        wchar_t sTen[4];
        swprintf(sTen, 4, L".%d", tenth);
        REAL tenW = textW(g, sTen, oFont[E_TENTHS]), gap = X(2);
        REAL x0 = max(X(12), (W - X(54) - (g_digCell * 2 + gap + tenW)) / 2), baseline = X(42);  // слева, справа - кольцо
        for (int i = 0; i < 2; ++i) {
            wchar_t ch[2] = {(wchar_t)(L'0' + (i == 0 ? sec / 10 : sec % 10)), 0};
            REAL cw = textW(g, ch, oFont[E_DIGITS]);
            drawTextBaseline(g, ch, oFont[E_DIGITS], secColor, x0 + i * g_digCell + (g_digCell - cw) / 2, baseline);
        }
        drawTextBaseline(g, sTen, oFont[E_TENTHS], lookColor(E_TENTHS), x0 + g_digCell * 2 + gap, baseline);
        // кольцо-прогресс минуты справа, внутри - сколько секунд до старта
        {
            Color barC = animColor(g_animBar, d <= 5 ? secColor : lookColor(E_BAR), nowT);
            REAL rr = X(15), cx = W - X(27), cy = H / 2.0f, pw = X(3);
            Pen tp(lookColor(E_TRACK), pw);
            g.DrawEllipse(&tp, cx - rr, cy - rr, rr * 2, rr * 2);
            Pen fp(barC, pw);
            fp.SetStartCap(LineCapRound);
            fp.SetEndCap(LineCapRound);
            REAL sweep = (REAL)(360.0 * m / 60.0);
            if (sweep > 1) g.DrawArc(&fp, cx - rr, cy - rr, rr * 2, rr * 2, -90.0f, sweep);
            wchar_t dn[8];
            swprintf(dn, 8, L"%d", d);
            Font df(g_ffSemi, X(10), g_semiStyle, UnitPixel);
            drawTextIn(g, dn, &df, d == 0 ? lookColor(E_GO) : lookColor(E_TENTHS), RectF(cx - rr, cy - rr, rr * 2, rr * 2), 1);
        }
        wchar_t st[64];
        Color sc;
        syncStatus(st, 64, sc, true);
        if (g_look[E_STATUS].hasColor) sc = lookColor(E_STATUS);
        fillCircle(g, sc, W - X(11), X(11), X(3.5f));
        g_gearRect = {0, 0, 0, 0};
        g_frBtnRect = {0, 0, 0, 0};
        drawGoFlash(g, card, nowT);
        return;
    }

    // Раскладка 2.1: шапка в одну строку, подсказка только когда нужна, метка старта на полосе,
    // статус синхронизации "тихий", пока все в порядке.
    wchar_t t[192];
    bool showHint = hintShown();
    REAL hy = showHint ? X(OV_HINT_H) : 0;  // сдвиг всего, что ниже подсказки

    // шапка: логотип и название
    drawLogo(g, X(11), X(8), X(20));
    expandText(lookText(E_TITLE), t, 192);
    REAL titleMax = W - X(cfg.locked ? 80 : 104);  // справа шестеренка и кнопка друзей
    drawTextFit(g, t, oFont[E_TITLE], lookColor(E_TITLE), RectF(X(37), X(10), titleMax, X(15)), 0);
    {   // версия программы - мелко справа от названия
        REAL tw = min(textW(g, t, oFont[E_TITLE]), titleMax);
        Font vf(g_ffUI, X(7.5f), FontStyleRegular, UnitPixel);
        const wchar_t* ver = APP_VERSION;
        REAL vx = X(37) + tw + X(5), vw = textW(g, ver, &vf);
        if (vx + vw < X(37) + titleMax + X(20))
            drawTextIn(g, ver, &vf, withA(lookColor(E_TITLE), 120), RectF(vx, X(11.5f), vw + X(4), X(13)), 0);
    }

    // шестеренка - только в режиме перемещения (закрепленный оверлей ее все равно не нажмет)
    if (!cfg.locked) {
        REAL gcx = W - X(19), gcy = X(18), gr = X(10);
        g_gearRect = {(LONG)(gcx - gr - X(2)), (LONG)(gcy - gr - X(2)), (LONG)(gcx + gr + X(2)), (LONG)(gcy + gr + X(2))};
        fillCircle(g, P.card, gcx, gcy, gr);
        Pen pen(P.border, 1.0f);
        g.DrawEllipse(&pen, gcx - gr, gcy - gr, gr * 2, gr * 2);
        Color gearC = g_look[E_GEAR].hasColor ? lookColor(E_GEAR) : P.text;
        drawIcon(g, 0xE713, L"⚙", oIcon, oFont[E_STATUS], gearC, RectF(gcx - gr, gcy - gr, gr * 2, gr * 2));
        // кнопка списка друзей - слева от шестеренки, такой же круг
        REAL fcx = gcx - gr * 2 - X(5);
        g_frBtnRect = {(LONG)(fcx - gr - X(2)), (LONG)(gcy - gr - X(2)), (LONG)(fcx + gr + X(2)), (LONG)(gcy + gr + X(2))};
        fillCircle(g, P.card, fcx, gcy, gr);
        g.DrawEllipse(&pen, fcx - gr, gcy - gr, gr * 2, gr * 2);
        drawFriendsIcon(g, fcx, gcy, gr * 0.62f, g_look[E_FRBTN].hasColor ? lookColor(E_FRBTN) : P.text);
    } else {
        g_gearRect = {0, 0, 0, 0};
        g_frBtnRect = {0, 0, 0, 0};
    }

    // подсказка: в режиме перемещения, первые запуски и если сочетание занято
    if (showHint) {
        Color hintColor = g_look[E_HINT].hasColor ? lookColor(E_HINT) : (cfg.locked ? P.muted : P.accent);
        if (g_act[A_LOCK].vk && g_hkFailed[A_LOCK]) {
            wchar_t hk[96];
            hotkeyName(g_act[A_LOCK].mods, g_act[A_LOCK].vk, hk, 96);
            swprintf(t, 192, T(L"%ls занято! меню в трее"), hk);
            hintColor = P.bad;
        } else {
            expandText(lookText(E_HINT), t, 192);
        }
        drawTextFit(g, t, oFont[E_HINT], hintColor, RectF(X(12), X(32), W - X(24), X(12)), 0);
    }

    // секунды
    double now = clockNow();
    double m = fmod(now, 60.0);
    if (m < 0) m += 60.0;
    int sec = (int)m;
    int tenth = (int)((m - sec) * 10.0);
    if (tenth > 9) tenth = 9;
    int d = ((cfg.target - sec) % 60 + 60) % 60;
    Color secColor = animColor(g_animDig, d == 0 ? lookColor(E_GO) : (d <= 5 ? lookColor(E_WARN) : lookColor(E_DIGITS)), nowT);

    wchar_t sTen[4];
    swprintf(sTen, 4, L".%d", tenth);
    REAL tenW = textW(g, sTen, oFont[E_TENTHS]);
    REAL gap = X(3);
    REAL total = g_digCell * 2 + gap + tenW;
    REAL x0 = (W - total) / 2;
    REAL baseline = X(80) + hy;
    for (int i = 0; i < 2; ++i) {
        wchar_t ch[2] = {(wchar_t)(L'0' + (i == 0 ? sec / 10 : sec % 10)), 0};
        REAL cw = textW(g, ch, oFont[E_DIGITS]);
        drawTextBaseline(g, ch, oFont[E_DIGITS], secColor, x0 + i * g_digCell + (g_digCell - cw) / 2, baseline);
    }
    drawTextBaseline(g, sTen, oFont[E_TENTHS], lookColor(E_TENTHS), x0 + g_digCell * 2 + gap, baseline);

    // полоса минуты с меткой секунды старта
    RectF track(X(20), X(88) + hy, W - X(40), X(4));
    fillRound(g, lookColor(E_TRACK), track, track.Height / 2);
    REAL fw = (REAL)(track.Width * (m / 60.0));
    if (fw > 0.5f) {
        RectF fill(track.X, track.Y, max(fw, track.Height), track.Height);
        Color fc = animColor(g_animBar, d <= 5 ? secColor : lookColor(E_BAR), nowT);
        for (int k = 3; k >= 1; --k)  // мягкое свечение под заполнением
            fillRound(g, withA(fc, (BYTE)(14 * (4 - k))), RectF(fill.X - X(k), fill.Y - X(k), fill.Width + X(2 * k), fill.Height + X(2 * k)), fill.Height / 2 + X(k));
        LinearGradientBrush fb(PointF(fill.X - 1, 0), PointF(fill.GetRight() + 1, 0), withA(fc, 150), fc);
        GraphicsPath fpth;
        roundPath(fpth, fill.X, fill.Y, fill.Width, fill.Height, fill.Height / 2);
        g.FillPath(&fb, &fpth);
    }
    {
        REAL mx = track.X + track.Width * (cfg.target / 60.0f);
        Color mc = lookColor(E_GO);
        RectF mk(mx - X(1.5f), track.Y - X(4), X(3), track.Height + X(8));
        fillRound(g, Color(140, 0, 0, 0), RectF(mk.X - X(1), mk.Y - X(1), mk.Width + X(2), mk.Height + X(2)), X(2));
        fillRound(g, mc, mk, X(1.5f));
    }

    // нижняя строка: статус и секунда старта
    wchar_t st[128];
    Color sc;
    bool flashing = g_flash[0] && GetTickCount64() < g_flashUntil;
    bool healthy = g_synced && g_errMs <= 50;
    if (flashing) {
        wcscpy(st, g_flash);
        sc = P.accent;
    } else if (healthy) {
        swprintf(st, 128, T(L"±%ld мс"), (long)g_errMs);
        sc = g_look[E_STATUS].hasColor ? lookColor(E_STATUS) : P.go;
    } else {
        syncStatus(st, 128, sc, true);
        if (g_look[E_STATUS].hasColor) sc = lookColor(E_STATUS);
    }
    Font* sf = oFont[E_STATUS];
    REAL pillX = X(48), pillY = X(100) + hy, pillH = X(17);
    REAL tw = textW(g, st, sf);
    RectF pill(pillX, pillY, X(8) + X(6) + X(5) + tw + X(9), pillH);
    if (pill.GetRight() > W - X(10)) pill.Width = W - X(10) - pill.X;
    if (healthy && !flashing) {
        // все хорошо - только точка и цифра, без плашки
        fillCircle(g, sc, pill.X + X(5), pill.Y + pillH / 2, X(3));
        drawTextIn(g, st, sf, withA(P.muted, 230), RectF(pill.X + X(13), pill.Y, pill.Width, pillH));
        pill.Width = X(13) + tw;
    } else {
        fillRound(g, withA(sc, P.dark ? 40 : 32), pill, pillH / 2);
        fillCircle(g, sc, pill.X + X(8) + X(3), pill.Y + pillH / 2, X(3));
        drawTextIn(g, st, sf, sc, RectF(pill.X + X(19), pill.Y, pill.Width - X(19) - X(6), pillH));
    }

    {
        wchar_t rs[96];
        expandText(lookText(E_START), rs, 96);
        Font* rf = oFont[E_START];
        REAL rw = textW(g, rs, rf);
        REAL right = W - X(12);
        REAL left = right - rw - (cfg.sound ? X(16) : 0);
        Color rc = g_look[E_START].hasColor ? lookColor(E_START) : P.text;
        if (left > pill.GetRight() + X(6)) {  // не рисуем поверх длинного статуса
            // зеленая черточка - та же, что метка на полосе
            fillRound(g, lookColor(E_GO), RectF(left - X(7), pillY + pillH / 2 - X(4), X(3), X(8)), X(1.5f));
            drawTextIn(g, rs, rf, rc, RectF(right - rw - X(1), pillY, rw + X(2), pillH));
            if (cfg.sound)
                drawIcon(g, 0xE767, L"♪", oIconSm, rf, withA(rc, 190), RectF(right - rw - X(16), pillY, X(14), pillH));
        }
    }
    drawGoFlash(g, card, nowT);
}

static HDC g_ovDC;
static HBITMAP g_ovDib;
static void* g_ovBits;
static int g_ovDibW, g_ovDibH;

static void renderOverlay() {
    if (!g_hwnd || W <= 0 || H <= 0) return;
    HDC sdc = GetDC(nullptr);
    if (!g_ovDC) g_ovDC = CreateCompatibleDC(sdc);
    if (!g_ovDib || g_ovDibW != W || g_ovDibH != H) {
        if (g_ovDib) DeleteObject(g_ovDib);
        BITMAPINFO bi = {};
        bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
        bi.bmiHeader.biWidth = W;
        bi.bmiHeader.biHeight = -H;
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        bi.bmiHeader.biCompression = BI_RGB;
        g_ovDib = CreateDIBSection(sdc, &bi, DIB_RGB_COLORS, &g_ovBits, nullptr, 0);
        g_ovDibW = W;
        g_ovDibH = H;
    }
    if (!g_ovDib) { ReleaseDC(nullptr, sdc); return; }
    HGDIOBJ old = SelectObject(g_ovDC, g_ovDib);
    {
        Bitmap bmp(W, H, W * 4, PixelFormat32bppPARGB, (BYTE*)g_ovBits);
        Graphics g(&bmp);
        paintOverlay(g);
    }
    POINT src = {0, 0};
    SIZE sz = {W, H};
    BLENDFUNCTION bf = {AC_SRC_OVER, 0, (BYTE)lround(cfg.opacity * 2.55 * g_fade), AC_SRC_ALPHA};
    UpdateLayeredWindow(g_hwnd, sdc, nullptr, &sz, g_ovDC, &src, 0, &bf, ULW_ALPHA);
    SelectObject(g_ovDC, old);
    ReleaseDC(nullptr, sdc);
    g_dirty = false;
}

// Звуки отсчета синтезируются в памяти (WAV 16 бит, 44,1 кГц) и играются асинхронно.
// 9 встроенных стилей, см. sounds_synth.h
static BYTE* g_wavTick;
static BYTE* g_wavGo;

static void buildSounds(int style, int vol) {
    PlaySoundW(nullptr, nullptr, 0);  // остановить, пока буферы не освобождены
    free(g_wavTick);
    free(g_wavGo);
    if (style < 0 || style >= snd::STYLE_COUNT) style = 0;
    g_wavTick = snd::makeWav(style, false, vol);
    g_wavGo = snd::makeWav(style, true, vol);
}

static void playTick(bool go) {
    BYTE* b = go ? g_wavGo : g_wavTick;
    if (b) PlaySoundW((LPCWSTR)b, nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
}

// Arc Raiders: процесс PioneerGame*.exe (PioneerGame-d.exe с Denuvo) или окно с заголовком "ARC Raiders"
static bool isGameOrOurWindow(HWND h) {
    if (!h) return false;
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    if (pid == GetCurrentProcessId()) return true;  // наши окна: оверлей, настройки, меню
    wchar_t title[256];
    if (GetWindowTextW(h, title, 256)) {
        CharUpperW(title);
        if (wcsstr(title, L"ARC RAIDERS")) return true;
    }
    bool ok = false;
    HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (p) {
        wchar_t path[MAX_PATH];
        DWORD n = MAX_PATH;
        if (QueryFullProcessImageNameW(p, 0, path, &n)) {
            const wchar_t* f = wcsrchr(path, L'\\');
            f = f ? f + 1 : path;
            ok = _wcsnicmp(f, L"PioneerGame", 11) == 0 || _wcsicmp(f, L"ArcRaiders.exe") == 0;
        }
        CloseHandle(p);
    }
    return ok;
}

static void startFade(double to, ULONGLONG now) {
    if (g_fadeTo == to) return;
    g_fadeFrom = g_fade;
    g_fadeTo = to;
    g_fadeStart = now;
}

static void updateVisibility(ULONGLONG now) {
    bool want = !g_hidden && !g_timerHidden && !g_gameHidden && accLoggedIn();  // без входа через Steam оверлей не показывается
    if (want) {
        if (!IsWindowVisible(g_hwnd)) {
            g_fade = 0;
            g_dirty = true;
            ShowWindow(g_hwnd, SW_SHOWNOACTIVATE);
        }
        startFade(1, now);
    } else {
        startFade(0, now);
    }
    if (g_fadeStart) {
        double k = min(1.0, (double)(now - g_fadeStart) / FADE_MS);
        g_fade = g_fadeFrom + (g_fadeTo - g_fadeFrom) * k;
        if (k >= 1) {
            g_fadeStart = 0;
            g_fade = g_fadeTo;
            if (g_fade <= 0 && IsWindowVisible(g_hwnd)) ShowWindow(g_hwnd, SW_HIDE);
        }
        g_dirty = true;
    }
}

static HWND friendsPanelWnd();
static void raiseTopmost(UINT extra = 0) {
    // таймер встает сразу ПОД список друзей поверх игры - иначе раз в секунду таймер мелькал поверх него
    HWND p = friendsPanelWnd();
    if (p) {
        SetWindowPos(p, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        SetWindowPos(g_hwnd, p, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | extra);
    } else SetWindowPos(g_hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | extra);
}

// всплывающие подсказки на оверлее (только в открепленном виде)
enum { TIP_GEAR = 1, TIP_HINT, TIP_DIGITS, TIP_BAR, TIP_STATUS, TIP_TARGET, TIP_FRIENDS, TIP_COUNT };

// подсказки в стиле приложения: темная (или светлая) карточка, свой шрифт, отступы, скругление
static HFONT g_tipFont;
static void tipTheme(HWND t, bool dark) {
    if (!t) return;
    const Pal& P = dark ? PAL_DARK : PAL_LIGHT;
    SetWindowTheme(t, L" ", L" ");  // без системного стиля - тогда работают свои цвета
    (void)P;
    // почти черная карточка в любой теме - заметно темнее окон, чтобы подсказка выделялась; кромка с оттенком акцента
    SendMessageW(t, TTM_SETTIPBKCOLOR, RGB(7, 9, 13), 0);
    SendMessageW(t, TTM_SETTIPTEXTCOLOR, RGB(236, 239, 245), 0);
    int corner = 3;  // DWMWCP_ROUNDSMALL
    DwmSetWindowAttribute(t, 33, &corner, sizeof(corner));
    COLORREF brd = RGB(52, 74, 108);
    DwmSetWindowAttribute(t, 34, &brd, sizeof(brd));
}
static HWND makeTooltip(HWND owner, bool dark) {
    HWND t = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr, WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX | TTS_NOANIMATE,
                             CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, owner, nullptr, g_inst, nullptr);
    if (!t) return nullptr;
    HDC sdc = GetDC(nullptr);
    int dpi = GetDeviceCaps(sdc, LOGPIXELSX);
    ReleaseDC(nullptr, sdc);
    if (!g_tipFont)
        g_tipFont = CreateFontW(-MulDiv(14, dpi, 96), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
                                CLEARTYPE_QUALITY, DEFAULT_PITCH, g_gdiFace);
    SendMessageW(t, WM_SETFONT, (WPARAM)g_tipFont, FALSE);
    int m = MulDiv(9, dpi, 96);
    RECT mr = {m + MulDiv(2, dpi, 96), m - MulDiv(2, dpi, 96), m + MulDiv(2, dpi, 96), m - MulDiv(2, dpi, 96)};
    SendMessageW(t, TTM_SETMARGIN, 0, (LPARAM)&mr);
    tipTheme(t, dark);
    SendMessageW(t, TTM_SETMAXTIPWIDTH, 0, MulDiv(340, dpi, 96));
    SendMessageW(t, TTM_SETDELAYTIME, TTDT_INITIAL, 250);
    SendMessageW(t, TTM_SETDELAYTIME, TTDT_AUTOPOP, 30000);
    return t;
}

static void ovTipsInit() {
    g_ovTip = makeTooltip(g_hwnd, true);  // оверлей всегда темный
    if (!g_ovTip) return;
    static const wchar_t* texts[TIP_COUNT] = {
        nullptr,
        L"Настройки: горячие клавиши, таймер, внешний вид каждого элемента.",
        HELP_ACT[A_LOCK],
        L"Текущая секунда минуты по точному времени. У всех, кто запустил Lockstep, она меняется одновременно - "
        L"независимо от задержки в Discord. Десятые доли справа помогают нажать точнее.",
        L"Прогресс текущей минуты. За 5 секунд до секунды старта полоса и цифры становятся желтыми, на ней - зелеными.",
        L"Точность синхронизации с серверами точного времени (NTP).\n"
        L"Зеленый (до 50 мс) - отлично, желтый - терпимо.\n"
        L"\"нет NTP\" - нет интернета или закрыт UDP-порт 123; тогда используются часы ПК и синхронность не гарантируется.",
        nullptr,
        L"Список друзей.",
    };
    static wchar_t targetTip[700];
    swprintf(targetTip, 700, T(L"%ls\n\nЗначок динамика - звуковой отсчет включен."), T(HELP_TARGET));
    for (int id = 1; id < TIP_COUNT; ++id) {
        TTTOOLINFOW ti = {};
        ti.cbSize = sizeof(ti);
        ti.uFlags = TTF_SUBCLASS;
        ti.hwnd = g_hwnd;
        ti.uId = id;
        ti.lpszText = (LPWSTR)(id == TIP_TARGET ? targetTip : texts[id]);
        SendMessageW(g_ovTip, TTM_ADDTOOLW, 0, (LPARAM)&ti);
    }
}

static void ovTipsRects() {
    if (!g_ovTip) return;
    RECT r[TIP_COUNT] = {};
    if (cfg.compact) {
        r[TIP_DIGITS] = {0, 0, W, H};
        for (int id = 1; id < TIP_COUNT; ++id) {
            TTTOOLINFOW ti = {};
            ti.cbSize = sizeof(ti);
            ti.hwnd = g_hwnd;
            ti.uId = id;
            ti.rect = r[id];
            SendMessageW(g_ovTip, TTM_NEWTOOLRECTW, 0, (LPARAM)&ti);
        }
        return;
    }
    int hy = hintShown() ? OV_HINT_H : 0;
    if (!cfg.locked) r[TIP_GEAR] = {W - px(32), px(6), W - px(6), px(30)};
    if (!cfg.locked) r[TIP_FRIENDS] = {W - px(57), px(6), W - px(33), px(30)};
    if (hy) r[TIP_HINT] = {px(12), px(30), W - px(10), px(45)};
    r[TIP_DIGITS] = {px(12), px(34 + hy), W - px(12), px(84 + hy)};
    r[TIP_BAR] = {px(14), px(84 + hy), W - px(12), px(96 + hy)};
    r[TIP_STATUS] = {px(44), px(97 + hy), W / 2 + px(30), H};
    r[TIP_TARGET] = {W / 2 + px(30), px(97 + hy), W, H};
    for (int id = 1; id < TIP_COUNT; ++id) {
        TTTOOLINFOW ti = {};
        ti.cbSize = sizeof(ti);
        ti.hwnd = g_hwnd;
        ti.uId = id;
        ti.rect = r[id];
        SendMessageW(g_ovTip, TTM_NEWTOOLRECTW, 0, (LPARAM)&ti);
    }
}

static void applyStyle() {
    LONG_PTR ex = GetWindowLongPtrW(g_hwnd, GWL_EXSTYLE);
    ex |= WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_TOPMOST;
    if (cfg.locked) ex |= WS_EX_TRANSPARENT | WS_EX_NOACTIVATE;  // клики проходят в игру
    else ex &= ~(LONG_PTR)(WS_EX_TRANSPARENT | WS_EX_NOACTIVATE);
    SetWindowLongPtrW(g_hwnd, GWL_EXSTYLE, ex);
    raiseTopmost(SWP_FRAMECHANGED);
    if (g_ovTip) SendMessageW(g_ovTip, TTM_ACTIVATE, cfg.locked ? FALSE : TRUE, 0);
    renderOverlay();
}

static void layout() {
    W = px(baseW());
    H = px(baseH());
    int vx = GetSystemMetrics(SM_XVIRTUALSCREEN), vy = GetSystemMetrics(SM_YVIRTUALSCREEN);
    int vw = GetSystemMetrics(SM_CXVIRTUALSCREEN), vh = GetSystemMetrics(SM_CYVIRTUALSCREEN);
    if (cfg.x == INT_MIN || cfg.y == INT_MIN) {
        cfg.x = (GetSystemMetrics(SM_CXSCREEN) - W) / 2;
        cfg.y = px(30);
    }
    if (cfg.x < vx) cfg.x = vx;
    if (cfg.y < vy) cfg.y = vy;
    if (cfg.x > vx + vw - W) cfg.x = vx + vw - W;
    if (cfg.y > vy + vh - H) cfg.y = vy + vh - H;
    SetWindowPos(g_hwnd, HWND_TOPMOST, cfg.x, cfg.y, W, H, SWP_NOACTIVATE);
    ovTipsRects();
    renderOverlay();
}

static void ovSyncPend();  // размер/видимость сменили на самом оверлее - подтянуть в открытые настройки

// Меняет масштаб, сохраняя центр по горизонтали и верхний край (без синхронизации с окном настроек - для предпросмотра)
static void setScaleCenteredRaw(int s) {
    if (s < 60) s = 60;
    if (s > 400) s = 400;
    if (s == cfg.scale) return;
    int cx = cfg.x + W / 2;
    cfg.scale = s;
    makeOverlayFonts();
    cfg.x = cx - px(baseW()) / 2;
    layout();
}
// Масштаб изменен с самого оверлея (клавиши, колесико): окно настроек должно знать новый размер,
// иначе "Применить"/"Сохранить" вернут старый
static void setScaleCentered(int s) {
    setScaleCenteredRaw(s);
    ovSyncPend();
}

static int hitEdges(POINT p) {
    if (cfg.locked) return 0;
    int z = px(7) < 6 ? 6 : px(7);
    int e = 0;
    if (p.x < z) e |= EDGE_L;
    if (p.x >= W - z) e |= EDGE_R;
    if (p.y < z) e |= EDGE_T;
    if (p.y >= H - z) e |= EDGE_B;
    return e;
}

static LPCWSTR edgeCursor(int e) {
    if (e == (EDGE_L | EDGE_T) || e == (EDGE_R | EDGE_B)) return IDC_SIZENWSE;
    if (e == (EDGE_R | EDGE_T) || e == (EDGE_L | EDGE_B)) return IDC_SIZENESW;
    if (e & (EDGE_L | EDGE_R)) return IDC_SIZEWE;
    return IDC_SIZENS;
}

// окно настроек
// Самописный интерфейс (immediate-mode): одна функция и рисует, и проверяет попадание мыши.
// Боковое меню: Клавиши | Таймер | Внешний вид | Общие.

enum { PG_KEYS, PG_TIMER, PG_LOOK, PG_GENERAL, PG_ACCOUNT, PG_COUNT };

enum {
    W_NONE = 0,
    W_TAB0 = 10,
    W_WMIN = 30, W_WCLOSE,
    W_TUTNEXT = 40, W_TUTBACK, W_TUTSKIP, W_TUTSTART, W_TUTBLOCK,
    W_LANG0 = 46, W_LANG1, W_LANG2, W_SPLASH, W_RESYNCBTN, W_UPDBTN, W_PROFILE, W_FEEDBACK, W_FRIENDS,
    W_CHIP0 = 100,
    W_HELPKEYS = 200, W_HELP0 = 201,
    W_HELPTARGET = 230, W_HELPSOUND, W_HELPAUTO, W_HELPOVERLAY, W_HELPTHEME, W_HELPELEM, W_HELPALL, W_HELPSHARE,
    W_HELPCOLOR, W_HELPTEXT, W_HELPFLASH, W_HELPGAME, W_HELPCOMPACT, W_HELPQUICK, W_HELPSNDSTYLE,
    W_HELPABOUT, W_HELPLANG, W_HELPSPLASH, W_HELPSYNC, W_HELPTUT, W_HELPUPD, W_HELPPROF,
    W_SEG0 = 300,
    W_STEPM = 310, W_STEPP,
    W_SOUND = 320, W_AUTO,
    W_SCALE = 330, W_OPAC,
    W_THEME0 = 340, W_THEME1,
    W_DEF = 350, W_CANCEL, W_APPLY, W_SAVE,
    W_OPENDIR = 360,
    W_SNDSTYLE0 = 370,
    W_VOLUME = 380, W_TESTSND, W_FLASH, W_GAMEONLY, W_COMPACT, W_QUICKPOS,
    W_EL0 = 400,
    W_BOLD = 450, W_ITALIC, W_ELSIZE, W_ELRESET, W_CCOPY, W_CPASTE, W_EYE, W_WHEEL, W_VAL, W_ALPHA,
    W_ALLFONT, W_ALLCOLOR, W_ALLSTYLE, W_COPYSTYLE, W_PASTESTYLE, W_LOOKSEC0, W_LOOKSEC1, W_LOOKSEC2, W_MYSTYLES,
    W_SW0 = 500,
    W_PRE0 = 520,
    W_ACC0 = 700,  // вкладка "Аккаунт" (friends.inc): 700..759
};

enum { IDC_EDTEXT = 2001, IDC_EDHEX, IDC_CBFONT };

struct Pending {
    UINT mods[A_COUNT], vk[A_COUNT];
    int target, sound, autostart, theme, scale, opacity;
    int soundStyle, volume, flashGo, gameOnly, compact, quickPos;
    int lang, splash;
};

static Pending g_pend, g_snap;     // правка в окне; g_snap - примененное состояние (для "Отмены")
// Размер и видимость меняются и на самом оверлее, пока открыты настройки. Переносим их в g_pend/g_snap,
// чтобы "Применить"/"Сохранить"/"Отмена" не откатывали их к значениям на момент открытия окна.
static void ovSyncPend() {
    if (!g_set) return;
    g_pend.scale = g_snap.scale = cfg.scale;
    g_pend.opacity = g_snap.opacity = cfg.opacity;
    InvalidateRect(g_set, nullptr, FALSE);
}
static Look g_snapLook[E_COUNT];
static int g_sDpi = 96;
static int g_page = PG_ACCOUNT;
// порядок вкладок в меню: Мой аккаунт, Внешний вид, Управление, Таймер, Общие
static const int TAB_ORDER[PG_COUNT] = {PG_ACCOUNT, PG_LOOK, PG_KEYS, PG_TIMER, PG_GENERAL};
static int tabPos(int page) {
    for (int i = 0; i < PG_COUNT; ++i)
        if (TAB_ORDER[i] == page) return i;
    return 0;
}
static int g_hover = W_NONE, g_drag = W_NONE;
static int g_cap = -1;             // какое действие сейчас "слушает" новое сочетание
static wchar_t g_capErr[200];
static wchar_t g_setMsg[160];
static bool g_setMsgBad = false;
static ULONGLONG g_setMsgUntil = 0;
static HWND g_setTip, g_edText, g_edHex, g_cbFont;
// выпадающий список в стиле приложения (реализация - ниже, у окна обратной связи)
struct DropCtl {
    HWND field, list;
    int count, sel;                   // sel: -1 - ничего не выбрано
    const wchar_t* (*label)(int);
    const wchar_t* placeholder;
    void (*onChange)(int);
    bool settings, onCard, fontPreview;  // settings - масштаб и палитра окна настроек; onCard - поле лежит на карточке
    REAL itemH, minListW;
    int maxVisible;
    int hot, top, alpha;
    bool hover, dragThumb;
    REAL dragOff;
    ULONGLONG closedAt, typedAt;
    wchar_t typed[32];
};
static DropCtl g_fbDrop, g_fontDrop;
static void dropSetSel(DropCtl* d, int sel, bool notify);
static void dropClose(DropCtl* d);
static HWND dropCreate(DropCtl* d, HWND parent, int x, int y, int w, int h, int id);
static const wchar_t* fontLabel(int i);
static void fontChanged(int i);
static HFONT g_ctlFont;
static HBRUSH g_ctlBrush;
static bool g_ctlLock = false;     // программно меняем текст контролов - не реагировать
static Font *sTut, *sBody, *sSemi, *sSmall, *sSmallSemi, *sCap, *sH1, *sH2, *sSub, *sKey, *sIcon, *sIconL, *sBrand, *sBrand2, *sByline;
static const int SET_W = 880, SET_H = 720;
static const int CX = 220, CWID = 640;  // контентная область

// редактор внешнего вида
static int g_selEl = E_HINT;
static int g_lookSec = 0;  // раскрытый раздел "Внешнего вида": 0 - оверлей таймера, 1 - оверлей друзей, 2 - список друзей; -1 - все свернуты
static double g_hh = 0, g_ss = 0, g_vv = 1;
static int g_aa = 255;
static Bitmap* g_wheelBmp;
static int g_wheelPx = 0;
static RectF g_rcWheel, g_rcVal, g_rcAlpha, g_rcElSize, g_rcScale, g_rcOpac, g_rcVolume;
static int g_demoStep = 0;
static int g_stepHold = 0;            // W_STEPM/W_STEPP, пока кнопка зажата
static ULONGLONG g_stepHoldT = 0, g_stepLast = 0;

static const ARGB PALETTE[8] = {
    0xFFFFFFFF, 0xFF0D1016, 0xFF4DA3FF, 0xFF3DDC84, 0xFFFFB020, 0xFFFF5D5D, 0xFF9B5CFF, 0xFF2DE2E6,
};

static REAL SF(REAL v) { return v * g_sDpi / 96.0f; }
static const Pal& spal() { return g_pend.theme == 1 ? PAL_LIGHT : PAL_DARK; }
static bool isTextEl(int e) { return e < E_TEXT_COUNT; }
// Название и подпись - фирменные, их оформление не меняется
static bool isLockedEl(int e) { return e == E_TITLE || e == E_BY; }

enum { UI_PAINT, UI_HIT, UI_TIPS };
struct UI {
    Graphics* g;
    int mode;
    POINT pt;
    int hit;
};

struct TipRec { int id; RectF r; const wchar_t* text; };
static TipRec g_tips[40];
static int g_tipCount = 0;

// цвет: HSV
static void hsvToRgb(double h, double s, double v, BYTE& r, BYTE& g, BYTE& b) {
    h = fmod(h, 360.0);
    if (h < 0) h += 360.0;
    double c = v * s, x = c * (1 - fabs(fmod(h / 60.0, 2.0) - 1)), m = v - c;
    double rr = 0, gg = 0, bb = 0;
    switch ((int)(h / 60.0)) {
    case 0: rr = c; gg = x; break;
    case 1: rr = x; gg = c; break;
    case 2: gg = c; bb = x; break;
    case 3: gg = x; bb = c; break;
    case 4: rr = x; bb = c; break;
    default: rr = c; bb = x; break;
    }
    r = (BYTE)lround((rr + m) * 255);
    g = (BYTE)lround((gg + m) * 255);
    b = (BYTE)lround((bb + m) * 255);
}

static void rgbToHsv(BYTE R, BYTE G, BYTE B, double& h, double& s, double& v) {
    double r = R / 255.0, g = G / 255.0, b = B / 255.0;
    double mx = max(r, max(g, b)), mn = min(r, min(g, b)), d = mx - mn;
    v = mx;
    s = mx > 0 ? d / mx : 0;
    if (d <= 1e-9) return;  // оттенок не определен - оставляем прежний
    if (mx == r) h = 60 * fmod((g - b) / d, 6.0);
    else if (mx == g) h = 60 * ((b - r) / d + 2);
    else h = 60 * ((r - g) / d + 4);
    if (h < 0) h += 360;
}

static ARGB hsvArgb() {
    BYTE r, g, b;
    hsvToRgb(g_hh, g_ss, g_vv, r, g, b);
    return Color::MakeARGB((BYTE)g_aa, r, g, b);
}

static void syncHsvFrom(ARGB c) {
    Color col(c);
    rgbToHsv(col.GetR(), col.GetG(), col.GetB(), g_hh, g_ss, g_vv);
    g_aa = col.GetA();
}

static void buildWheel(int size) {
    if (g_wheelBmp && g_wheelPx == size) return;
    delete g_wheelBmp;
    g_wheelBmp = new Bitmap(size, size, PixelFormat32bppPARGB);
    g_wheelPx = size;
    BitmapData bd;
    Rect rc(0, 0, size, size);
    if (g_wheelBmp->LockBits(&rc, ImageLockModeWrite, PixelFormat32bppPARGB, &bd) != Ok) return;
    double R = size / 2.0;
    for (int y = 0; y < size; ++y) {
        UINT32* row = (UINT32*)((BYTE*)bd.Scan0 + y * bd.Stride);
        for (int x = 0; x < size; ++x) {
            double dx = x + 0.5 - R, dy = y + 0.5 - R, dist = sqrt(dx * dx + dy * dy);
            double a = R - dist;  // сглаживание края
            if (a <= 0) { row[x] = 0; continue; }
            if (a > 1) a = 1;
            double h = atan2(dy, dx) * 180.0 / 3.14159265358979;
            BYTE r, g, b;
            hsvToRgb(h, min(1.0, dist / R), 1.0, r, g, b);
            BYTE A = (BYTE)lround(a * 255);
            row[x] = ((UINT32)A << 24) | ((UINT32)(r * A / 255) << 16) | ((UINT32)(g * A / 255) << 8) | (UINT32)(b * A / 255);
        }
    }
    g_wheelBmp->UnlockBits(&bd);
}

static void pushRecent(ARGB c) {
    int i = 0;
    for (; i < 8; ++i) if (g_recent[i] == c) break;
    if (i == 8) i = 7;
    for (; i > 0; --i) g_recent[i] = g_recent[i - 1];
    g_recent[0] = c;
}

// мелкие элементы интерфейса

// --- анимация интерфейса настроек ---
// Наведение, нажатие и переключатели плавно догоняют свое состояние; смена вкладки - короткий fade + сдвиг.
static int g_tut = -1;  // шаг обучения (-1 - не идет)
static const int ANIM_IDS = 1024;
static float g_hovA[ANIM_IDS];          // 0..1 подсветка наведения
static float g_onA[ANIM_IDS];           // 0..1 положение переключателя
static signed char g_onT[ANIM_IDS];     // цель переключателя (-1 - еще не видели)
static int g_pressId = 0;
static bool g_pressDown = false;
static float g_pressA = 0;
static float g_tabA = 0;                // плавающая позиция выделения вкладки
static ULONGLONG g_pageT = 0;           // момент смены вкладки
static ULONGLONG g_animLast = 0;
static const int PAGE_ANIM_MS = 220;

static void animReset() {
    memset(g_hovA, 0, sizeof(g_hovA));
    memset(g_onT, -1, sizeof(g_onT));
    g_pressA = 0;
    g_pressDown = false;
    g_animLast = 0;
}
static REAL hovAmt(int id) { return id > 0 && id < ANIM_IDS ? g_hovA[id] : 0; }
static REAL pressAmt(int id) { return id == g_pressId ? g_pressA : 0; }
static REAL easeOut(REAL t) { t = t < 0 ? 0 : (t > 1 ? 1 : t); return 1 - (1 - t) * (1 - t) * (1 - t); }
static REAL pageAnim() { return easeOut((REAL)(GetTickCount64() - g_pageT) / PAGE_ANIM_MS); }

// один шаг; true - что-то еще движется
static bool animStep(int page) {
    ULONGLONG now = GetTickCount64();
    float dt = g_animLast ? (float)(now - g_animLast) / 1000.0f : 0.016f;
    if (dt > 0.1f) dt = 0.1f;
    g_animLast = now;
    float kH = 1 - expf(-dt / 0.055f), kT = 1 - expf(-dt / 0.045f), kP = 1 - expf(-dt / (g_pressDown ? 0.03f : 0.07f));
    bool act = false;
    for (int i = 1; i < ANIM_IDS; ++i) {
        float t = g_hover == i ? 1.0f : 0.0f;
        float d = t - g_hovA[i];
        if (fabsf(d) > 0.004f) { g_hovA[i] += d * kH; act = true; }
        else g_hovA[i] = t;
        if (g_onT[i] >= 0) {
            float d2 = g_onT[i] - g_onA[i];
            if (fabsf(d2) > 0.004f) { g_onA[i] += d2 * kT; act = true; }
            else g_onA[i] = g_onT[i];
        }
    }
    float pt = g_pressDown ? 1.0f : 0.0f;
    if (fabsf(pt - g_pressA) > 0.004f) { g_pressA += (pt - g_pressA) * kP; act = true; }
    else g_pressA = pt;
    float tb = (float)tabPos(page) - g_tabA;
    if (fabsf(tb) > 0.003f) { g_tabA += tb * (1 - expf(-dt / 0.06f)); act = true; }
    else g_tabA = (float)tabPos(page);
    if (now - g_pageT < (ULONGLONG)PAGE_ANIM_MS + 20) act = true;
    return act;
}

static void animKick() {
    if (g_set) SetTimer(g_set, 3, 15, nullptr);
}

static void hoverFill(Graphics& g, int id, const RectF& r, REAL rad, const Color& hov) {
    REAL h = hovAmt(id);
    if (h > 0.01f) fillRound(g, withA(hov, (BYTE)(hov.GetA() * h)), r, rad);
}
// нажатие: кнопка чуть "проседает"
static RectF pressed(int id, const RectF& r) {
    REAL k = pressAmt(id) * SF(1.6f);
    return RectF(r.X + k, r.Y + k * 0.8f, r.Width - 2 * k, r.Height - 1.6f * k);
}
static Color mixC(const Color& a, const Color& b, REAL t) {
    auto m = [&](BYTE x, BYTE y) { return (BYTE)(x + (y - x) * t); };
    return Color(m(a.GetA(), b.GetA()), m(a.GetR(), b.GetR()), m(a.GetG(), b.GetG()), m(a.GetB(), b.GetB()));
}

static bool uiRegion(UI& u, int id, const RectF& r) {
    if (u.mode == UI_HIT && r.Contains((REAL)u.pt.x, (REAL)u.pt.y)) u.hit = id;
    return g_hover == id;
}

static void drawTextWrap(Graphics& g, const wchar_t* s, Font* f, const Color& c, const RectF& r) {
    s = T(s);
    StringFormat sf;
    sf.SetLineAlignment(StringAlignmentNear);
    SolidBrush b(c);
    g.DrawString(s, -1, f, r, &sf, &b);
}

static const wchar_t* g_helpTip = nullptr;  // подсказка "?" под курсором - рисуется поверх всего в конце кадра
static RectF g_helpTipR;
static void drawHelpTip(Graphics& g, const Pal& P, REAL cw, REAL ch) {
    if (!g_helpTip) return;
    Font* f = sSmall;
    REAL w = SF(300);
    RectF lay(0, 0, w - SF(24), SF(400));
    RectF box;
    StringFormat sf;
    g.MeasureString(g_helpTip, -1, f, lay, &sf, &box);
    REAL h = box.Height + SF(20);
    REAL x = g_helpTipR.X + g_helpTipR.Width / 2 - w / 2, y = g_helpTipR.GetBottom() + SF(8);
    x = max(SF(8), min(cw - w - SF(8), x));
    if (y + h > ch - SF(8)) y = g_helpTipR.Y - h - SF(8);
    RectF r(x, y, w, h);
    fillRound(g, Color(90, 0, 0, 0), RectF(r.X, r.Y + SF(3), r.Width, r.Height), SF(10));
    fillRound(g, P.card, r, SF(10));
    glassCard(g, P, r, SF(10), 250);
    SolidBrush tb(P.text);
    g.DrawString(g_helpTip, -1, f, RectF(r.X + SF(12), r.Y + SF(10), w - SF(24), h - SF(20)), &sf, &tb);
}
static void uiHelp(UI& u, int id, REAL x, REAL cy, const wchar_t* text) {
    const Pal& P = spal();
    REAL d = SF(15);
    RectF r(x, cy - d / 2, d, d);
    bool hot = uiRegion(u, id, r);
    if (u.mode == UI_TIPS && g_tipCount < 40 && g_tut < 0) g_tips[g_tipCount++] = {id, r, T(text)};
    if (u.mode != UI_PAINT) return;
    // "?" в стиле программы: стеклянный кружок; при наведении - акцентный, рядом своя подсказка
    REAL a = hovAmt(id);
    Color fillc = mixC(P.dark ? Color(28, 255, 255, 255) : Color(20, 0, 0, 0), withA(P.accent, 60), a);
    SolidBrush hb(fillc);
    u.g->FillEllipse(&hb, r);
    Pen pen(mixC(P.dark ? Color(70, 255, 255, 255) : Color(60, 0, 0, 0), P.accent, a), 1.0f);
    u.g->DrawEllipse(&pen, r.X + 0.5f, r.Y + 0.5f, d - 1.0f, d - 1.0f);
    drawTextIn(*u.g, L"?", sCap, mixC(P.muted, P.text, a), RectF(r.X, r.Y + SF(0.5f), d, d), 1);
    if (hot) { g_helpTip = T(text); g_helpTipR = r; }
}

static void uiCard(UI& u, const RectF& r, const wchar_t* title, int helpId, const wchar_t* help) {
    const Pal& P = spal();
    if (u.mode == UI_PAINT) {
        glassCard(*u.g, P, r, SF(14));
        if (title) drawTextIn(*u.g, title, sCap, P.muted, RectF(r.X + SF(16), r.Y + SF(14), r.Width - SF(32), SF(16)));
    }
    if (helpId && title) uiHelp(u, helpId, r.X + SF(16) + textW(*u.g, title, sCap) + SF(7), r.Y + SF(22), help);
}

static void uiLabel(UI& u, const wchar_t* s, const RectF& r, bool muted = false, Font* f = nullptr) {
    if (u.mode != UI_PAINT) return;
    const Pal& P = spal();
    drawTextIn(*u.g, s, f ? f : sBody, muted ? P.muted : P.text, r);
}

static void uiToggle(UI& u, int id, const RectF& r, bool on) {
    const Pal& P = spal();
    uiRegion(u, id, r);
    if (u.mode != UI_PAINT) return;
    if (g_onT[id] < 0) g_onA[id] = on ? 1.0f : 0.0f;  // первый показ - без анимации
    g_onT[id] = on ? 1 : 0;
    REAL a = g_onA[id];
    // включен - зеленый #046A23, выключен - темно-красный #470702 (непрозрачность F6)
    Color onC(0xF6, 0x04, 0x6A, 0x23), offC(0xF6, 0x47, 0x07, 0x02);
    Color off = mixC(offC, Color(0xF6, 0x6A, 0x12, 0x0C), hovAmt(id) * 0.6f);
    fillRound(*u.g, mixC(off, onC, a), r, r.Height / 2);
    REAL kd = r.Height - SF(6);
    REAL kx = r.X + SF(3) + (r.Width - SF(6) - kd) * a;
    fillCircle(*u.g, Color(255, 255, 255, 255), kx + kd / 2, r.Y + r.Height / 2, kd / 2);
}

static void uiSegmented(UI& u, int idBase, const RectF& r, const wchar_t* const* labels, int n, int sel,
                        Font* f = nullptr) {
    const Pal& P = spal();
    REAL iw = (r.Width - SF(6)) / n;
    if (u.mode == UI_PAINT) {
        fillRound(*u.g, P.bg, r, SF(8));
        strokeRound(*u.g, P.border, 1.0f, r, SF(8));
    }
    for (int i = 0; i < n; ++i) {
        RectF ir(r.X + SF(3) + i * iw, r.Y + SF(3), iw, r.Height - SF(6));
        bool hot = uiRegion(u, idBase + i, ir);
        if (u.mode != UI_PAINT) continue;
        if (i == sel) premiumBtn(*u.g, P, pressed(idBase + i, ir), SF(6), 1, hovAmt(idBase + i));
        else hoverFill(*u.g, idBase + i, pressed(idBase + i, ir), SF(6), P.hover);
        drawTextIn(*u.g, labels[i], f ? f : sSemi, i == sel ? CARBON_TEXT : (hot ? P.text : P.muted), ir, 1);
    }
}

// Кнопка своего цвета (нижняя панель настроек); при наведении чуть светлее
static void uiColorButton(UI& u, int id, const RectF& r, const wchar_t* label, Color bg, Color fg) {
    bool hot = uiRegion(u, id, r);
    if (u.mode != UI_PAINT) return;
    auto lift = [&](BYTE c) { return (BYTE)(c + (255 - c) * 12 / 100); };
    (void)hot;
    (void)lift;
    RectF pr = pressed(id, r);
    premiumBtn(*u.g, spal(), pr, SF(8), 1, hovAmt(id), bg);
    (void)fg;
    drawTextIn(*u.g, label, sSemi, CARBON_TEXT, pr, 1);
}

// kind: 0 обычная, 1 главная, 2 "призрачная", 3 переключатель (on - подсвечена)
static void uiButton(UI& u, int id, const RectF& rIn, const wchar_t* label, int kind, wchar_t icon = 0,
                     bool on = false, Font* f = nullptr) {
    const Pal& P = spal();
    bool hot = uiRegion(u, id, rIn);
    if (u.mode != UI_PAINT) return;
    RectF r = pressed(id, rIn);
    REAL h = hovAmt(id);
    Font* tf = f ? f : sSemi;
    Color tc = P.text;
    if (kind == 1) {
        premiumBtn(*u.g, P, r, SF(10), 1, h);  // главная - акцентная
        tc = CARBON_TEXT;
    } else if (kind == 0 || kind == 3) {
        if (kind == 3 && on) {
            premiumBtn(*u.g, P, r, SF(10), 4, h);  // включенная - акцентный тон
            tc = CARBON_TEXT;
        } else {
            premiumBtn(*u.g, P, r, SF(10), 0, h);  // обычная
            tc = CARBON_TEXT;
        }
    } else {
        hoverFill(*u.g, id, r, SF(8), P.hover);
        tc = hot ? P.text : P.muted;
    }
    if (icon && label && label[0]) {
        REAL tw = textW(*u.g, label, tf);
        REAL iw = SF(16), gap = SF(6);
        REAL x0 = r.X + (r.Width - (iw + gap + tw)) / 2;
        drawIcon(*u.g, icon, L"↺", sIcon, tf, tc, RectF(x0, r.Y, iw, r.Height));
        drawTextIn(*u.g, label, tf, tc, RectF(x0 + iw + gap, r.Y, tw + SF(4), r.Height));
    } else if (icon) {
        drawIcon(*u.g, icon, label ? label : L"", sIcon, tf, tc, r);
    } else {
        drawTextIn(*u.g, label, tf, tc, r, 1);
    }
}

static void uiSlider(UI& u, int id, const RectF& r, int val, int lo, int hi, RectF* store) {
    const Pal& P = spal();
    if (store) *store = r;
    bool hot = uiRegion(u, id, r) || g_drag == id;
    if (u.mode != UI_PAINT) return;
    REAL cy = r.Y + r.Height / 2;
    RectF tr(r.X + SF(8), cy - SF(2), r.Width - SF(16), SF(4));
    fillRound(*u.g, P.track, tr, SF(2));
    REAL t = (REAL)(val - lo) / (hi - lo);
    if (t < 0) t = 0;
    if (t > 1) t = 1;
    REAL kx = tr.X + tr.Width * t;
    fillRound(*u.g, P.accent, RectF(tr.X, tr.Y, kx - tr.X, tr.Height), SF(2));
    REAL kr = hot ? SF(8.5f) : SF(7.5f);
    fillCircle(*u.g, Color(255, 255, 255, 255), kx, cy, kr);
    Pen pen(P.accent, SF(2));
    u.g->DrawEllipse(&pen, kx - kr, cy - kr, kr * 2, kr * 2);
}

static int sliderValue(const RectF& r, int x, int lo, int hi) {
    REAL tx = r.X + SF(8), tw = r.Width - SF(16);
    REAL t = ((REAL)x - tx) / tw;
    if (t < 0) t = 0;
    if (t > 1) t = 1;
    return lo + (int)lround(t * (hi - lo));
}

static void drawChecker(Graphics& g, const RectF& r, REAL cell) {
    SolidBrush a(Color(255, 200, 200, 200)), b(Color(255, 255, 255, 255));
    g.FillRectangle(&b, r);
    for (REAL y = r.Y; y < r.GetBottom(); y += cell)
        for (REAL x = r.X; x < r.GetRight(); x += cell)
            if (((int)((x - r.X) / cell) + (int)((y - r.Y) / cell)) % 2)
                g.FillRectangle(&a, x, y, min(cell, r.GetRight() - x), min(cell, r.GetBottom() - y));
}

static void drawSwatch(Graphics& g, const RectF& r, const Color& c, REAL rad, bool outline) {
    const Pal& P = spal();
    GraphicsPath p;
    roundPath(p, r.X, r.Y, r.Width, r.Height, rad);
    GraphicsState st = g.Save();
    Region rg(&p);
    g.SetClip(&rg, CombineModeIntersect);
    if (c.GetA() < 255) drawChecker(g, r, SF(5));
    SolidBrush b(c);
    g.FillRectangle(&b, r);
    g.Restore(st);
    if (outline) {
        Pen pen(P.chipEdge, 1.0f);
        g.DrawPath(&pen, &p);
    }
}

// клавиши-"чипы" одного действия; во время захвата - пунктирная рамка
static void uiChip(UI& u, int i, const RectF& area) {
    const Pal& P = spal();
    int id = W_CHIP0 + i;
    bool hot = uiRegion(u, id, area);
    if (u.mode != UI_PAINT) return;
    Graphics& g = *u.g;
    if (g_cap == i) {
        fillRound(g, withA(P.accent, P.dark ? 28 : 22), area, SF(7));
        strokeRound(g, P.accent, SF(1.3f), area, SF(7), true);
        wchar_t live[64] = L"";
        if (GetKeyState(VK_CONTROL) < 0) wcscat(live, L"Ctrl + ");
        if (GetKeyState(VK_MENU) < 0) wcscat(live, L"Alt + ");
        if (GetKeyState(VK_SHIFT) < 0) wcscat(live, L"Shift + ");
        if (live[0]) wcscat(live, L"...");
        else wcscpy(live, L"Нажмите сочетание...");
        drawTextIn(g, live, sSemi, P.accent, area, 1);
        return;
    }
    (void)hot;
    hoverFill(g, id, area, SF(7), P.hover);
    UINT vk = g_pend.vk[i], mods = g_pend.mods[i];
    if (!vk) {
        drawTextIn(g, L"не назначено", sBody, P.muted, RectF(area.X, area.Y, area.Width - SF(8), area.Height), 2);
        return;
    }
    bool conflict = g_hkFailed[i] && vk == g_act[i].vk && mods == g_act[i].mods;
    wchar_t parts[5][32];
    int n = hotkeyParts(mods, vk, parts);
    REAL kh = SF(24), pad = SF(8), gap = SF(4);
    REAL widths[5], total = 0;
    for (int k = 0; k < n; ++k) {
        widths[k] = max(textW(g, parts[k], sKey) + pad * 2, kh);
        total += widths[k] + (k ? gap : 0);
    }
    REAL x = area.GetRight() - SF(4) - total;
    REAL y = area.Y + (area.Height - kh) / 2;
    for (int k = 0; k < n; ++k) {
        RectF kr(x, y, widths[k], kh);
        fillRound(g, conflict ? P.bad : P.chipEdge, kr, SF(6));
        fillRound(g, P.chip, RectF(kr.X + 1, kr.Y + 1, kr.Width - 2, kr.Height - SF(3)), SF(5));
        drawTextIn(g, parts[k], sKey, P.text, RectF(kr.X, kr.Y, kr.Width, kr.Height - SF(2)), 1);
        x += widths[k] + gap;
    }
    if (conflict) {
        REAL cw = textW(g, L"занято", sSmall);
        drawTextIn(g, L"занято", sSmall, P.bad, RectF(area.GetRight() - SF(10) - total - cw - SF(6), area.Y, cw + SF(2), area.Height));
    }
}

// рамка-"поле" под нативный EDIT/COMBOBOX
static void uiFieldBox(UI& u, const RectF& r, HWND ctl) {
    if (u.mode != UI_PAINT) return;
    const Pal& P = spal();
    fillRound(*u.g, P.chip, r, SF(7));
    strokeRound(*u.g, ctl && GetFocus() == ctl ? P.accent : P.chipEdge, 1.0f, r, SF(7));
}

// прямоугольники нативных контролов на вкладке "Внешний вид"
static REAL edX0() { return SF(CX + 232); }
static RectF rcTextBox() { return RectF(edX0() + SF(84), SF(110), SF(308), SF(30)); }
static RectF rcFontBox() { return RectF(edX0() + SF(84), SF(148), SF(232), SF(30)); }
static RectF rcHexBox() { return RectF(edX0() + SF(122), SF(226), SF(104), SF(30)); }

// вкладки

static void pageKeys(UI& u) {
    const Pal& P = spal();
    Graphics& g = *u.g;
    RectF kc(SF(CX), SF(64), SF(CWID), SF(548));
    uiCard(u, kc, L"ДЕЙСТВИЯ И СОЧЕТАНИЯ", W_HELPKEYS, HELP_HOTKEYS);
    for (int i = 0; i < A_COUNT; ++i) {
        REAL y = kc.Y + SF(46) + i * SF(37);
        RectF lab(kc.X + SF(20), y, SF(330), SF(34));
        uiLabel(u, g_act[i].label, lab);
        uiHelp(u, W_HELP0 + i, lab.X + textW(g, g_act[i].label, sBody) + SF(8), y + SF(17), HELP_ACT[i]);
        uiChip(u, i, RectF(kc.GetRight() - SF(16) - SF(220), y + SF(2), SF(220), SF(30)));
    }
    if (u.mode == UI_PAINT) {
        RectF hr(kc.X + SF(20), kc.GetBottom() - SF(38), kc.Width - SF(40), SF(24));
        if (g_capErr[0]) drawTextIn(g, g_capErr, sSmall, P.bad, hr);
        else drawTextIn(g, L"Клик по сочетанию - изменить | Esc - отмена | Backspace - очистить", sSmall, P.muted, hr);
    }
}

static void pageTimer(UI& u) {
    const Pal& P = spal();
    Graphics& g = *u.g;
    RectF tc(SF(CX), SF(64), SF(CWID), SF(326));
    uiCard(u, tc, L"ТАЙМЕР И ЗВУК", 0, nullptr);
    RectF lab(tc.X + SF(20), tc.Y + SF(42), SF(260), SF(24));
    uiLabel(u, L"Секунда старта", lab);
    uiHelp(u, W_HELPTARGET, lab.X + textW(g, L"Секунда старта", sBody) + SF(8), lab.Y + SF(12), HELP_TARGET);
    static const wchar_t* segs[4] = {L":00", L":15", L":30", L":45"};
    int sel = g_pend.target % 15 == 0 ? g_pend.target / 15 : -1;
    uiSegmented(u, W_SEG0, RectF(tc.X + SF(20), tc.Y + SF(72), SF(240), SF(34)), segs, 4, sel);
    RectF sm(tc.X + SF(276), tc.Y + SF(72), SF(34), SF(34));
    RectF sv(sm.GetRight(), sm.Y, SF(50), SF(34));
    RectF sp(sv.GetRight(), sm.Y, SF(34), SF(34));
    bool hm = uiRegion(u, W_STEPM, sm), hp = uiRegion(u, W_STEPP, sp);
    if (u.mode == UI_PAINT) {
        RectF box(sm.X, sm.Y, sp.GetRight() - sm.X, sm.Height);
        fillRound(g, P.bg, box, SF(8));
        strokeRound(g, P.border, 1.0f, box, SF(8));
        hoverFill(g, W_STEPM, pressed(W_STEPM, RectF(sm.X + SF(3), sm.Y + SF(3), sm.Width - SF(4), sm.Height - SF(6))), SF(6), P.hover);
        hoverFill(g, W_STEPP, pressed(W_STEPP, RectF(sp.X + SF(1), sp.Y + SF(3), sp.Width - SF(4), sp.Height - SF(6))), SF(6), P.hover);
        drawIcon(g, 0xE738, L"-", sIcon, sSemi, hm ? P.text : P.muted, sm);
        drawIcon(g, 0xE710, L"+", sIcon, sSemi, hp ? P.text : P.muted, sp);
        wchar_t v[8];
        swprintf(v, 8, L":%02d", g_pend.target);
        drawTextIn(g, v, sSemi, sel < 0 ? P.accent : P.text, sv, 1);
    }
    RectF sl(tc.X + SF(20), tc.Y + SF(122), SF(300), SF(30));
    uiLabel(u, L"Звуковой отсчет 3-2-1", sl);
    uiHelp(u, W_HELPSOUND, sl.X + textW(g, L"Звуковой отсчет 3-2-1", sBody) + SF(8), sl.Y + SF(15), HELP_SOUND);
    uiToggle(u, W_SOUND, RectF(tc.GetRight() - SF(20) - SF(44), sl.Y + SF(4), SF(44), SF(22)), g_pend.sound != 0);
    {
        RectF ls(tc.X + SF(20), tc.Y + SF(162), SF(140), SF(34));
        uiLabel(u, L"Звук", ls);
        uiHelp(u, W_HELPSNDSTYLE, ls.X + textW(g, L"Звук", sBody) + SF(8), ls.Y + SF(17),
               L"Тембр сигналов отсчета. Короткий сигнал звучит на трех последних секундах, длинный - на секунде старта. "
               L"Нажмите на плитку, чтобы услышать звук старта, или \"Проверить\" - весь отсчет 3-2-1.");
        // сетка 3x3: клик выбирает стиль и сразу проигрывает сигнал старта
        REAL gx = tc.X + SF(180), gw = tc.Width - SF(180) - SF(20), gap = SF(6);
        REAL tw = (gw - 2 * gap) / 3, th = SF(30);
        for (int i = 0; i < snd::STYLE_COUNT; ++i) {
            RectF tr(gx + (i % 3) * (tw + gap), ls.Y + (i / 3) * (th + gap), tw, th);
            uiButton(u, W_SNDSTYLE0 + i, tr, snd::STYLE_NAMES[i], 3, 0, g_pend.soundStyle == i, sSmallSemi);
        }
        RectF lv(tc.X + SF(20), tc.Y + SF(274), SF(140), SF(34));
        uiLabel(u, L"Громкость", lv);
        uiSlider(u, W_VOLUME, RectF(tc.X + SF(180), lv.Y, tc.Width - SF(180) - SF(200), SF(34)), g_pend.volume, 0, 100, &g_rcVolume);
        if (u.mode == UI_PAINT) {
            wchar_t v[16];
            swprintf(v, 16, L"%d%%", g_pend.volume);
            drawTextIn(g, v, sSemi, P.text, RectF(tc.GetRight() - SF(20) - SF(170), lv.Y, SF(50), SF(34)), 2);
        }
        uiButton(u, W_TESTSND, RectF(tc.GetRight() - SF(20) - SF(110), lv.Y, SF(110), SF(34)), L"Проверить", 0);
    }

    RectF oc(SF(CX), SF(404), SF(CWID), SF(166));
    uiCard(u, oc, L"ОВЕРЛЕЙ", W_HELPOVERLAY, HELP_OVERLAY);
    const wchar_t* names[2] = {L"Размер", L"Видимость"};
    for (int k = 0; k < 2; ++k) {
        REAL y = oc.Y + SF(44) + k * SF(40);
        uiLabel(u, names[k], RectF(oc.X + SF(20), y, SF(150), SF(32)));
        RectF sr(oc.X + SF(180), y, oc.Width - SF(180) - SF(90), SF(32));
        int val = k == 0 ? g_pend.scale : g_pend.opacity;
        if (k == 0) uiSlider(u, W_SCALE, sr, val, 60, 400, &g_rcScale);
        else uiSlider(u, W_OPAC, sr, val, 30, 100, &g_rcOpac);
        if (u.mode == UI_PAINT) {
            wchar_t v[16];
            swprintf(v, 16, L"%d%%", val);
            drawTextIn(g, v, sSemi, P.text, RectF(oc.GetRight() - SF(20) - SF(60), y, SF(60), SF(32)), 2);
        }
    }
    RectF cl(oc.X + SF(20), oc.Y + SF(124), SF(300), SF(30));
    uiLabel(u, L"Компактный режим", cl);
    uiHelp(u, W_HELPCOMPACT, cl.X + textW(g, L"Компактный режим", sBody) + SF(8), cl.Y + SF(15),
           L"Маленький оверлей: только секунды, полоса минуты и точка статуса синхронизации. Меньше закрывает игру. "
           L"Настройки в этом режиме открываются через Ctrl+Alt+O или меню значка в трее.");
    uiToggle(u, W_COMPACT, RectF(oc.GetRight() - SF(20) - SF(44), cl.Y + SF(4), SF(44), SF(22)), g_pend.compact != 0);
}

static void pageLook(UI& u) {
    const Pal& P = spal();
    Graphics& g = *u.g;
    // тема - справа от заголовка
    static const wchar_t* themes[2] = {L"Темная", L"Светлая"};
    uiSegmented(u, W_THEME0, RectF(SF(CX + CWID - 300), SF(18), SF(210), SF(34)), themes, 2, g_pend.theme);
    uiHelp(u, W_HELPTHEME, SF(CX + CWID - 322), SF(35), HELP_THEME);

    // список элементов: раскрывающиеся разделы - оверлей таймера, оверлей друзей, список друзей
    RectF lc(SF(CX), SF(64), SF(220), SF(508));
    uiCard(u, lc, nullptr, 0, nullptr);
    static const wchar_t* secs[3] = {L"Оверлей таймера", L"Оверлей друзей", L"Список друзей"};
    REAL ly = lc.Y + SF(8);
    for (int sec = 0; sec < 3; ++sec) {
        bool open = g_lookSec == sec;
        RectF hr(lc.X + SF(8), ly, lc.Width - SF(16), SF(32));
        bool hh = uiRegion(u, W_LOOKSEC0 + sec, hr);
        if (u.mode == UI_PAINT) {
            if (open) fillRound(g, withA(P.accent, P.dark ? 28 : 20), hr, SF(7));
            else hoverFill(g, W_LOOKSEC0 + sec, hr, SF(7), P.hover);
            Pen cp(open ? P.accent : (hh ? P.text : P.muted), SF(1.6f));
            cp.SetStartCap(LineCapRound);
            cp.SetEndCap(LineCapRound);
            REAL sx = hr.X + SF(14), sy = hr.Y + hr.Height / 2;
            if (open) { g.DrawLine(&cp, sx - SF(4), sy - SF(2), sx, sy + SF(2)); g.DrawLine(&cp, sx, sy + SF(2), sx + SF(4), sy - SF(2)); }
            else { g.DrawLine(&cp, sx - SF(2), sy - SF(4), sx + SF(2), sy); g.DrawLine(&cp, sx + SF(2), sy, sx - SF(2), sy + SF(4)); }
            drawTextFit(g, secs[sec], sSemi, open || hh ? P.text : P.muted, RectF(hr.X + SF(28), hr.Y, hr.Width - SF(34), hr.Height), 0);
            // точка: в разделе есть измененные элементы
            bool changed = false;
            for (int e = 0; e < E_COUNT; ++e)
                if (elSec(e) == sec && !isLockedEl(e) && !lookIsDefault(e)) changed = true;
            if (changed) fillCircle(g, P.accent, hr.GetRight() - SF(9), sy, SF(3));
        }
        ly += SF(36);
        if (!open) continue;
        for (int pass = 0; pass < 2; ++pass) {
            if (u.mode == UI_PAINT) drawTextIn(g, pass ? L"ЦВЕТА" : L"ТЕКСТ", sCap, P.muted, RectF(lc.X + SF(18), ly, SF(150), SF(16)));
            ly += SF(18);
            for (int e = 0; e < E_COUNT; ++e) {
                if (isLockedEl(e) || elSec(e) != sec || isTextEl(e) == (pass == 1)) continue;
                if (e >= E_ST1 && e <= E_ST4) continue;  // декоративные полосы старого оформления - на оверлее больше не рисуются
                REAL y = ly;
                ly += SF(24);
                RectF row(lc.X + SF(12), y, lc.Width - SF(20), SF(23));
                bool hot = uiRegion(u, W_EL0 + e, row);
                if (u.mode != UI_PAINT) continue;
                if (e == g_selEl) fillRound(g, withA(P.accent, P.dark ? 55 : 40), row, SF(6));
                else hoverFill(g, W_EL0 + e, row, SF(6), P.hover);
                drawSwatch(g, RectF(row.X + SF(8), y + SF(5), SF(13), SF(13)), lookColor(e), SF(6.5f), true);
                drawTextFit(g, ELEM[e].name, e == g_selEl ? sSemi : sBody, e == g_selEl ? P.text : (hot ? P.text : P.muted),
                            RectF(row.X + SF(30), y, row.Width - SF(46), SF(23)), 0);
                if (!lookIsDefault(e)) fillCircle(g, P.accent, row.GetRight() - SF(9), y + SF(11.5f), SF(3));
            }
            ly += SF(6);
        }
        ly += SF(6);
    }

    // редактор выбранного элемента
    REAL x0 = edX0();
    RectF ec(x0, SF(64), SF(408), SF(508));
    uiCard(u, ec, nullptr, 0, nullptr);
    int e = g_selEl;
    if (u.mode == UI_PAINT) drawTextIn(g, ELEM[e].name, sH2, P.text, RectF(x0 + SF(16), SF(74), SF(260), SF(26)));
    uiHelp(u, W_HELPELEM, x0 + SF(16) + textW(g, ELEM[e].name, sH2) + SF(8), SF(87), ELEM[e].help);
    uiButton(u, W_ELRESET, RectF(x0 + SF(408 - 16 - 104), SF(72), SF(104), SF(30)), L"Сбросить", 2, 0xE72C);

    if (isTextEl(e)) {
        if (ELEM[e].defText) {
            uiLabel(u, L"Текст", RectF(x0 + SF(16), SF(110), SF(64), SF(30)), true);
            uiFieldBox(u, rcTextBox(), g_edText);
        } else if (u.mode == UI_PAINT) {
            drawTextIn(g, L"Текст у этого элемента живой - меняется только вид", sSmall, P.muted,
                       RectF(x0 + SF(16), SF(110), SF(376), SF(30)));
        }
        uiLabel(u, L"Шрифт", RectF(x0 + SF(16), SF(148), SF(64), SF(30)), true);
        if (u.mode == UI_PAINT) {
            RectF fb = rcFontBox();
            fillRound(g, P.chip, fb, SF(7));
        }
        uiButton(u, W_BOLD, RectF(x0 + SF(324), SF(148), SF(32), SF(30)), L"Ж", 3, 0, g_look[e].bold != 0);
        uiButton(u, W_ITALIC, RectF(x0 + SF(360), SF(148), SF(32), SF(30)), L"К", 3, 0, g_look[e].italic != 0);
        uiLabel(u, L"Размер", RectF(x0 + SF(16), SF(186), SF(64), SF(30)), true);
        uiSlider(u, W_ELSIZE, RectF(x0 + SF(76), SF(186), SF(260), SF(30)), g_look[e].size, 40, 250, &g_rcElSize);
        if (u.mode == UI_PAINT) {
            wchar_t v[16];
            swprintf(v, 16, L"%d%%", g_look[e].size);
            drawTextIn(g, v, sSemi, P.text, RectF(x0 + SF(336), SF(186), SF(56), SF(30)), 2);
        }
    } else if (u.mode == UI_PAINT) {
        drawTextWrap(g, ELEM[e].help, sBody, P.muted, RectF(x0 + SF(16), SF(114), SF(376), SF(96)));
    }

    // цвет
    uiLabel(u, L"Цвет", RectF(x0 + SF(16), SF(226), SF(64), SF(30)), true);
    uiHelp(u, W_HELPCOLOR, x0 + SF(16) + textW(g, L"Цвет", sBody) + SF(6), SF(241),
           L"Круг - оттенок и насыщенность, левый ползунок - яркость, правый - прозрачность.\n"
           L"Код цвета можно скопировать и вставить в другой элемент.\n"
           L"Пипетка: зажмите ее и проведите по любому месту экрана - даже по игре - отпустите на нужном цвете.");
    Color cur = lookColor(e);
    if (u.mode == UI_PAINT) drawSwatch(g, RectF(x0 + SF(84), SF(226), SF(30), SF(30)), cur, SF(7), true);
    uiFieldBox(u, rcHexBox(), g_edHex);
    uiButton(u, W_CCOPY, RectF(x0 + SF(232), SF(226), SF(50), SF(30)), L"Копир.", 0, 0, false, sSmallSemi);
    uiButton(u, W_CPASTE, RectF(x0 + SF(286), SF(226), SF(50), SF(30)), L"Встав.", 0, 0, false, sSmallSemi);
    {
        RectF er(x0 + SF(340), SF(226), SF(52), SF(30));
        bool hot = uiRegion(u, W_EYE, er) || g_drag == W_EYE;
        if (u.mode == UI_PAINT) {
            if (g_drag == W_EYE) fillRound(g, withA(P.accent, 60), er, SF(8));
            else hoverFill(g, W_EYE, er, SF(8), P.hover);
            strokeRound(g, g_drag == W_EYE ? P.accent : P.chipEdge, 1.0f, er, SF(8));
            // значок пипетки
            Pen pen(hot || g_drag == W_EYE ? P.accent : P.text, SF(2.2f));
            pen.SetStartCap(LineCapRound);
            pen.SetEndCap(LineCapRound);
            REAL cx = er.X + er.Width / 2, cy = er.Y + er.Height / 2;
            g.DrawLine(&pen, cx - SF(7), cy + SF(7), cx + SF(2), cy - SF(2));
            fillCircle(g, hot || g_drag == W_EYE ? P.accent : P.text, cx + SF(4.5f), cy - SF(4.5f), SF(3.6f));
        }
    }

    // круговая палитра
    REAL ws = SF(168);
    RectF wr(x0 + SF(16), SF(268), ws, ws);
    g_rcWheel = wr;
    uiRegion(u, W_WHEEL, wr);
    if (u.mode == UI_PAINT) {
        buildWheel((int)ws);
        if (g_wheelBmp) g.DrawImage(g_wheelBmp, wr);
        if (g_vv < 1) fillCircle(g, Color((BYTE)lround((1 - g_vv) * 255), 0, 0, 0), wr.X + ws / 2, wr.Y + ws / 2, ws / 2 - 0.5f);
        REAL R = ws / 2, ang = (REAL)(g_hh * 3.14159265 / 180.0);
        REAL mx = wr.X + R + cosf(ang) * (REAL)g_ss * R, my = wr.Y + R + sinf(ang) * (REAL)g_ss * R;
        Pen p1(Color(255, 255, 255, 255), SF(2.5f)), p2(Color(160, 0, 0, 0), SF(1));
        g.DrawEllipse(&p2, mx - SF(8), my - SF(8), SF(16), SF(16));
        g.DrawEllipse(&p1, mx - SF(7), my - SF(7), SF(14), SF(14));
    }
    // яркость
    RectF vr(x0 + SF(196), SF(268), SF(16), ws);
    g_rcVal = vr;
    uiRegion(u, W_VAL, vr);
    RectF ar(x0 + SF(222), SF(268), SF(16), ws);
    g_rcAlpha = ar;
    uiRegion(u, W_ALPHA, ar);
    if (u.mode == UI_PAINT) {
        BYTE r, gg, b;
        hsvToRgb(g_hh, g_ss, 1, r, gg, b);
        {
            GraphicsPath p;
            roundPath(p, vr.X, vr.Y, vr.Width, vr.Height, SF(8));
            LinearGradientBrush lb(PointF(vr.X, vr.Y - 1), PointF(vr.X, vr.GetBottom() + 1), Color(255, r, gg, b), Color(255, 0, 0, 0));
            g.FillPath(&lb, &p);
            Pen pe(P.chipEdge, 1.0f);
            g.DrawPath(&pe, &p);
        }
        {
            GraphicsPath p;
            roundPath(p, ar.X, ar.Y, ar.Width, ar.Height, SF(8));
            GraphicsState st = g.Save();
            Region rg(&p);
            g.SetClip(&rg, CombineModeIntersect);
            drawChecker(g, ar, SF(4));
            BYTE r2, g2, b2;
            hsvToRgb(g_hh, g_ss, g_vv, r2, g2, b2);
            LinearGradientBrush lb(PointF(ar.X, ar.Y - 1), PointF(ar.X, ar.GetBottom() + 1), Color(255, r2, g2, b2), Color(0, r2, g2, b2));
            g.FillRectangle(&lb, ar);
            g.Restore(st);
            Pen pe(P.chipEdge, 1.0f);
            g.DrawPath(&pe, &p);
        }
        REAL vy = vr.Y + (REAL)(1 - g_vv) * vr.Height, ay = ar.Y + (1 - g_aa / 255.0f) * ar.Height;
        Pen pk(Color(255, 255, 255, 255), SF(2)), pd(Color(160, 0, 0, 0), 1.0f);
        g.DrawRectangle(&pd, vr.X - SF(3), vy - SF(3.5f), vr.Width + SF(6), SF(7));
        g.DrawRectangle(&pk, vr.X - SF(2), vy - SF(2.5f), vr.Width + SF(4), SF(5));
        g.DrawRectangle(&pd, ar.X - SF(3), ay - SF(3.5f), ar.Width + SF(6), SF(7));
        g.DrawRectangle(&pk, ar.X - SF(2), ay - SF(2.5f), ar.Width + SF(4), SF(5));
    }
    // недавние и палитра
    if (u.mode == UI_PAINT) {
        drawTextIn(g, L"НЕДАВНИЕ", sCap, P.muted, RectF(x0 + SF(252), SF(266), SF(140), SF(16)));
        drawTextIn(g, L"ПАЛИТРА", sCap, P.muted, RectF(x0 + SF(252), SF(352), SF(140), SF(16)));
    }
    for (int i = 0; i < 16; ++i) {
        bool pal = i >= 8;
        int k = i % 8;
        REAL sx = x0 + SF(252) + (k % 4) * SF(35), sy = (pal ? SF(370) : SF(284)) + (k / 4) * SF(32);
        RectF r(sx, sy, SF(27), SF(27));
        ARGB c = pal ? PALETTE[k] : g_recent[k];
        if (!pal && !c) {
            if (u.mode == UI_PAINT) strokeRound(g, P.border, 1.0f, r, SF(6), true);
            continue;
        }
        bool hot = uiRegion(u, W_SW0 + i, r);
        if (u.mode == UI_PAINT) {
            drawSwatch(g, r, Color(c), SF(6), true);
            if (hot) strokeRound(g, P.accent, SF(2), r, SF(6));
        }
    }

    // ко всему тексту
    uiLabel(u, L"Ко всему тексту:", RectF(x0 + SF(16), SF(448), SF(120), SF(28)), true, sSmall);
    uiHelp(u, W_HELPALL, x0 + SF(16) + textW(g, L"Ко всему тексту:", sSmall) + SF(4), SF(462),
           L"Применяет настройку выбранного элемента ко всем надписям оверлея (кроме названия и подписи): шрифт, цвет или размер и начертание "
           L"(жирный/курсив).");
    uiButton(u, W_ALLFONT, RectF(x0 + SF(140), SF(448), SF(70), SF(28)), L"Шрифт", 0, 0, false, sSmallSemi);
    uiButton(u, W_ALLCOLOR, RectF(x0 + SF(214), SF(448), SF(64), SF(28)), L"Цвет", 0, 0, false, sSmallSemi);
    uiButton(u, W_ALLSTYLE, RectF(x0 + SF(282), SF(448), SF(110), SF(28)), L"Размер и стиль", 0, 0, false, sSmallSemi);

    // готовые стили
    uiLabel(u, L"Стили:", RectF(x0 + SF(16), SF(486), SF(56), SF(28)), true, sSmall);
    static const wchar_t* pre[5] = {L"Стандарт", L"Неон", L"Минимал", L"Ретро", L"Контраст"};
    for (int i = 0; i < 5; ++i)
        uiButton(u, W_PRE0 + i, RectF(x0 + SF(66) + i * SF(65.2f), SF(486), SF(62), SF(28)), pre[i], 0, 0, false, sSmallSemi);

    // код стиля
    uiButton(u, W_COPYSTYLE, RectF(x0 + SF(16), SF(524), SF(124), SF(32)), L"Копировать код", 0, 0, false, sSmallSemi);
    uiButton(u, W_PASTESTYLE, RectF(x0 + SF(146), SF(524), SF(112), SF(32)), L"Вставить код", 0, 0, false, sSmallSemi);
    uiButton(u, W_MYSTYLES, RectF(x0 + SF(264), SF(524), SF(112), SF(32)), L"Мои стили", 1, 0, false, sSmallSemi);
    uiHelp(u, W_HELPSHARE, x0 + SF(390), SF(540),
           L"Код стиля - все ваше оформление (таймер и панель друзей) одной строкой. Скопируйте его и отправьте друзьям: они нажмут "
           L"\"Вставить код\" и вставят его - и оверлей у всей пати будет выглядеть одинаково.\n"
           L"\"Мои стили\" - до 10 своих оформлений со своими названиями, переключаются в один клик.");
}


// --- обновления через GitHub Releases ---
// Публичный репозиторий только с установщиками. В нем latest.json:
//   {"version": "2.2.1", "url": "https://raw.githubusercontent.com/.../ArcSync-Setup_v2.4.0.exe", "notes": "..."}
// Программа сравнивает версию и по согласию скачивает установщик, ставит его тихо поверх и перезапускается.
// Формат ответа GitHub Releases API (tag_name, browser_download_url, body) тоже понимается.
static const wchar_t* UPD_API = L"https://raw.githubusercontent.com/horr1zzon/lockstep_prod_releases/main/latest.json";
#ifdef TEST_BUILD
#ifdef DBG_LOCAL
static const wchar_t* TEST_STATS_URL = L"http://localhost:8787";  // только для проверки у разработчика
#else
static const wchar_t* TEST_STATS_URL = L"https://test.cadentastudio.com";
#endif
#endif
// боевой сервер (аккаунты, друзья, статистика). latest.json может подменить его полем "stats" - на случай переезда
static const wchar_t* PROD_STATS_URL = L"https://api.cadentastudio.com";
static wchar_t g_updApi[512];  // можно подменить аргументом --update-url=... (для проверки)
enum { UPD_IDLE, UPD_CHECKING, UPD_LATEST, UPD_AVAILABLE, UPD_ERROR, UPD_DOWNLOADING, UPD_FAILED };
static volatile LONG g_updState = UPD_IDLE, g_updPct = 0;
static wchar_t g_updVer[32], g_updUrl[1024], g_updNotes[700], g_updFile[MAX_PATH];
static bool g_updAsked = false;
static wchar_t g_statsId[40], g_statsUrl[512];  // анонимная статистика (ниже)
static wchar_t g_deviceId[40];  // номер компьютера: переживает переустановку (реестр, деинсталлятор не трогает)
static void statsLaunch();
static volatile LONG g_updDone = 0;  // загрузка: 0 - идет/не начата, 1 - готово, -1 - ошибка

// GET по https/http; в out - тело, в file - сохранить на диск (тогда out не заполняется). Возвращает HTTP-код или 0.
static int httpGet(const wchar_t* url, std::string* out, HANDLE file, volatile LONG* pct) {
    URL_COMPONENTS uc = {};
    uc.dwStructSize = sizeof(uc);
    wchar_t host[256], path[2048];
    uc.lpszHostName = host;
    uc.dwHostNameLength = 256;
    uc.lpszUrlPath = path;
    uc.dwUrlPathLength = 2048;
    if (!WinHttpCrackUrl(url, 0, 0, &uc)) return 0;
    wchar_t extra[1024] = L"";
    if (uc.dwExtraInfoLength) wcsncpy(extra, uc.lpszExtraInfo, min((DWORD)1023, uc.dwExtraInfoLength));
    std::wstring fullPath = std::wstring(path) + extra;
    HINTERNET ses = WinHttpOpen(L"Lockstep-Updater", 4 /* WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY */, nullptr, nullptr, 0);
    if (!ses) ses = WinHttpOpen(L"Lockstep-Updater", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, nullptr, nullptr, 0);
    if (!ses) return 0;
    WinHttpSetTimeouts(ses, 4000, 4000, 6000, file ? 30000 : 6000);
    int code = 0;
    HINTERNET con = WinHttpConnect(ses, host, uc.nPort, 0);
    if (con) {
        HINTERNET req = WinHttpOpenRequest(con, L"GET", fullPath.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                           uc.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0);
        if (req) {
            const wchar_t* hdr = L"Accept: application/vnd.github+json\r\n";
            if (WinHttpSendRequest(req, file ? WINHTTP_NO_ADDITIONAL_HEADERS : hdr, file ? 0 : (DWORD)-1, nullptr, 0, 0, 0) &&
                WinHttpReceiveResponse(req, nullptr)) {
                DWORD sc = 0, sl = sizeof(sc);
                WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &sc, &sl, nullptr);
                code = (int)sc;
                DWORD total = 0, tl = sizeof(total);
                WinHttpQueryHeaders(req, WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &total, &tl, nullptr);
                if (code == 200) {
                    DWORD got = 0;
                    char buf[16384];
                    for (;;) {
                        DWORD n = 0;
                        if (!WinHttpReadData(req, buf, sizeof(buf), &n)) { code = 0; break; }
                        if (!n) break;
                        if (file) {
                            DWORD w = 0;
                            if (!WriteFile(file, buf, n, &w, nullptr) || w != n) { code = 0; break; }
                        } else {
                            out->append(buf, n);
                            if (out->size() > 2 * 1024 * 1024) { code = 0; break; }
                        }
                        got += n;
                        if (pct && total) InterlockedExchange(pct, (LONG)((ULONGLONG)got * 100 / total));
                    }
                }
            }
            WinHttpCloseHandle(req);
        }
        WinHttpCloseHandle(con);
    }
    WinHttpCloseHandle(ses);
    return code;
}

// значение строкового поля JSON (первое после from), с разбором \n, \", \uXXXX
static bool jsonStr(const std::wstring& j, const wchar_t* key, std::wstring& val, size_t from = 0, size_t* endPos = nullptr) {
    std::wstring k = L"\"" + std::wstring(key) + L"\"";
    size_t p = j.find(k, from);
    if (p == std::wstring::npos) return false;
    p = j.find(L':', p + k.size());
    if (p == std::wstring::npos) return false;
    p = j.find_first_not_of(L" \t\r\n", p + 1);
    if (p == std::wstring::npos || j[p] != L'"') return false;
    val.clear();
    for (size_t i = p + 1; i < j.size(); ++i) {
        wchar_t c = j[i];
        if (c == L'"') {
            if (endPos) *endPos = i;
            return true;
        }
        if (c == L'\\' && i + 1 < j.size()) {
            wchar_t e = j[++i];
            if (e == L'n') val += L'\n';
            else if (e == L'r') {}
            else if (e == L't') val += L' ';
            else if (e == L'u' && i + 4 < j.size()) {
                val += (wchar_t)wcstol(j.substr(i + 1, 4).c_str(), nullptr, 16);
                i += 4;
            } else val += e;
        } else val += c;
    }
    return false;
}

// "v2.4.0" -> 2001005
static long verNum(const wchar_t* v) {
    while (*v && (*v < L'0' || *v > L'9')) ++v;
    int a = 0, b = 0, c = 0;
    swscanf(v, L"%d.%d.%d", &a, &b, &c);
    return a * 1000000L + b * 1000L + c;
}

static SYSTEMTIME g_updCheckedAt;  // когда последний раз проверяли вручную (для подписи "проверено в ...")
static volatile LONG g_updManualShown = 0;
static DWORD WINAPI updCheckThread(LPVOID manual) {
    InterlockedExchange(&g_updState, UPD_CHECKING);
    if (g_hwnd) PostMessageW(g_hwnd, WM_UPD_RESULT, (WPARAM)manual, 0);  // сразу показать "Проверка обновлений..."
    ULONGLONG t0 = GetTickCount64();
    std::string body;
    // GitHub отдает файл через кэш (~5 мин): с меткой времени в адресе получаем свежий latest.json сразу после выкладки
    wchar_t url[1200];
    swprintf(url, 1200, L"%ls%lst=%llu", g_updApi, wcschr(g_updApi, L'?') ? L"&" : L"?", (unsigned long long)time(nullptr));
    int code = httpGet(url, &body, nullptr, nullptr);
    if (code != 200 && code != 404) code = httpGet(g_updApi, &body, nullptr, nullptr);  // запасной путь - без метки
    LONG st = UPD_ERROR;
    if (code == 404) st = UPD_LATEST;  // релизов еще нет
    else if (code == 200) {
        int n = MultiByteToWideChar(CP_UTF8, 0, body.data(), (int)body.size(), nullptr, 0);
        std::wstring j(n, L'\0');
        MultiByteToWideChar(CP_UTF8, 0, body.data(), (int)body.size(), &j[0], n);
        std::wstring tag, url, notes, su;
        if (jsonStr(j, L"stats", su) && su.compare(0, 8, L"https://") == 0 && su.size() < 500 && su.find(L".workers.dev") == std::wstring::npos) {
            while (!su.empty() && su.back() == L'/') su.pop_back();
            if (wcscmp(su.c_str(), g_statsUrl)) {
                wcscpy(g_statsUrl, su.c_str());
                WritePrivateProfileStringW(L"stats", L"url", g_statsUrl, g_cfgPath);
            }
        }
        if (jsonStr(j, L"version", tag) && jsonStr(j, L"url", url)) {
            jsonStr(j, L"notes", notes);
            if (verNum(tag.c_str()) > verNum(APP_VERSION)) {
                wcsncpy(g_updVer, tag[0] == L'v' || tag[0] == L'V' ? tag.c_str() + 1 : tag.c_str(), 31);
                wcsncpy(g_updUrl, url.c_str(), 1023);
                if (notes.size() > 600) notes = notes.substr(0, 600) + L"...";
                wcsncpy(g_updNotes, notes.c_str(), 699);
                st = UPD_AVAILABLE;
            } else {
                st = UPD_LATEST;
            }
        } else if (jsonStr(j, L"tag_name", tag)) {
            // установщик среди файлов релиза: .exe, лучше с "Setup" в имени
            size_t pos = 0, e = 0;
            std::wstring u, best;
            while (jsonStr(j, L"browser_download_url", u, pos, &e)) {
                pos = e + 1;
                std::wstring lu = u;
                for (auto& ch : lu) ch = towlower(ch);
                if (lu.size() > 4 && lu.compare(lu.size() - 4, 4, L".exe") == 0) {
                    if (best.empty() || lu.find(L"setup") != std::wstring::npos) best = u;
                }
            }
            jsonStr(j, L"body", notes);
            if (verNum(tag.c_str()) > verNum(APP_VERSION) && !best.empty()) {
                wcsncpy(g_updVer, tag[0] == L'v' || tag[0] == L'V' ? tag.c_str() + 1 : tag.c_str(), 31);
                wcsncpy(g_updUrl, best.c_str(), 1023);
                if (notes.size() > 600) notes = notes.substr(0, 600) + L"...";
                wcsncpy(g_updNotes, notes.c_str(), 699);
                st = UPD_AVAILABLE;
            } else {
                st = UPD_LATEST;
            }
        }
    }
    if (manual) {  // ручная проверка: "Проверка..." видна хотя бы мгновение, потом - время проверки
        ULONGLONG dt = GetTickCount64() - t0;
        if (dt < 700) Sleep((DWORD)(700 - dt));
        GetLocalTime(&g_updCheckedAt);
        InterlockedExchange(&g_updManualShown, 1);
    }
    InterlockedExchange(&g_updState, st);
    if (!manual) statsLaunch();  // после проверки - адрес сервера статистики уже известен
    logLine(L"обновления: код %d, состояние %ld, версия на GitHub %ls", code, st, st == UPD_AVAILABLE ? g_updVer : L"-");
    if (g_hwnd) PostMessageW(g_hwnd, WM_UPD_RESULT, (WPARAM)manual, 0);
    return 0;
}

static void updCheck(bool manual) {
    if (g_updState == UPD_CHECKING || g_updState == UPD_DOWNLOADING) return;
    CloseHandle(CreateThread(nullptr, 0, updCheckThread, (LPVOID)(INT_PTR)(manual ? 1 : 0), 0, nullptr));
}

static DWORD WINAPI updDownloadThread(LPVOID) {
    InterlockedExchange(&g_updPct, 0);
    wchar_t tmp[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    swprintf(g_updFile, MAX_PATH, L"%lsLockstep-Setup_v%ls.exe", tmp, g_updVer);
    bool ok = false;
    HANDLE f = CreateFileW(g_updFile, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f != INVALID_HANDLE_VALUE) {
        int code = httpGet(g_updUrl, nullptr, f, &g_updPct);
        LARGE_INTEGER sz = {};
        GetFileSizeEx(f, &sz);
        CloseHandle(f);
        ok = code == 200 && sz.QuadPart > 100 * 1024;
        if (ok) {  // это должен быть exe-файл
            HANDLE r = CreateFileW(g_updFile, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
            char mz[2] = {0, 0};
            DWORD rd = 0;
            if (r != INVALID_HANDLE_VALUE) {
                ReadFile(r, mz, 2, &rd, nullptr);
                CloseHandle(r);
            }
            ok = rd == 2 && mz[0] == 'M' && mz[1] == 'Z';
        }
        logLine(L"обновление: загрузка %ls, код %d, %lld байт", ok ? L"ок" : L"ошибка", code, (long long)sz.QuadPart);
        if (!ok) DeleteFileW(g_updFile);
    }
    InterlockedExchange(&g_updState, ok ? UPD_DOWNLOADING : UPD_FAILED);
    InterlockedExchange(&g_updDone, ok ? 1 : -1);
    if (g_hwnd) PostMessageW(g_hwnd, WM_UPD_READY, ok ? 1 : 0, 0);
    return 0;
}

static void updDownload() {
    if (g_updState != UPD_AVAILABLE && g_updState != UPD_FAILED) return;
    InterlockedExchange(&g_updState, UPD_DOWNLOADING);
    InterlockedExchange(&g_updDone, 0);
    CloseHandle(CreateThread(nullptr, 0, updDownloadThread, nullptr, 0, nullptr));
}


// --- анонимная статистика ---
// Случайный номер установки (не связан с человеком и железом), события install/start/update/uninstall,
// версия и язык. Страну сервер определяет сам по запросу, IP не хранится. Адрес сервера - поле "stats"
// в latest.json на GitHub (кэшируется в config.ini). Описано в пользовательском соглашении (п. 4).

static int httpPost(const wchar_t* url, const std::string& body, std::string* out = nullptr, int tmo = 3000,
                    const wchar_t* ctype = L"Content-Type: application/json\r\n") {
    URL_COMPONENTS uc = {};
    uc.dwStructSize = sizeof(uc);
    wchar_t host[256], path[1024];
    uc.lpszHostName = host;
    uc.dwHostNameLength = 256;
    uc.lpszUrlPath = path;
    uc.dwUrlPathLength = 1024;
    if (!WinHttpCrackUrl(url, 0, 0, &uc)) return 0;
    HINTERNET ses = WinHttpOpen(L"Lockstep", 4, nullptr, nullptr, 0);
    if (!ses) ses = WinHttpOpen(L"Lockstep", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, nullptr, nullptr, 0);
    if (!ses) return 0;
    WinHttpSetTimeouts(ses, 3000, 3000, tmo, tmo);
    int code = 0;
    if (HINTERNET con = WinHttpConnect(ses, host, uc.nPort, 0)) {
        if (HINTERNET req = WinHttpOpenRequest(con, L"POST", path, nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                               uc.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0)) {
            if (WinHttpSendRequest(req, ctype, (DWORD)-1, (LPVOID)body.data(), (DWORD)body.size(),
                                   (DWORD)body.size(), 0) &&
                WinHttpReceiveResponse(req, nullptr)) {
                DWORD sc = 0, sl = sizeof(sc);
                WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &sc, &sl, nullptr);
                code = (int)sc;
                if (out) {  // тело ответа (короткое: ответ сервера статистики)
                    DWORD avail = 0;
                    while (WinHttpQueryDataAvailable(req, &avail) && avail && out->size() < 8192) {
                        std::string chunk(avail, '\0');
                        DWORD got = 0;
                        if (!WinHttpReadData(req, &chunk[0], avail, &got) || !got) break;
                        out->append(chunk.data(), got);
                    }
                }
            }
            WinHttpCloseHandle(req);
        }
        WinHttpCloseHandle(con);
    }
    WinHttpCloseHandle(ses);
    return code;
}

// --- отпечаток ПК (для блокировок): необратимые хеши, сами серийные номера не передаются ---
// u - UUID системной платы (SMBIOS, переживает переустановку Windows), m - идентификатор Windows, v - серийный номер системного диска
static wchar_t g_fpU[40], g_fpM[40], g_fpV[40];
static bool g_fpDone = false;
static void fpHash(const std::wstring& src, wchar_t* out) {
    std::wstring s = L"ArcSync|fp|" + src;
    unsigned long long h1 = 1469598103934665603ULL, h2 = 0x9E3779B97F4A7C15ULL;
    for (wchar_t c : s) {
        h1 = (h1 ^ (unsigned)c) * 1099511628211ULL;
        h2 = (h2 ^ (unsigned)c) * 0x100000001B3ULL;
        h2 ^= h2 >> 29;
    }
    swprintf(out, 40, L"%016llx%016llx", h1, h2);
}
static void fpCollect() {
    if (g_fpDone) return;
    g_fpDone = true;
    // UUID системной платы из таблицы SMBIOS (тип 1)
    UINT sz = GetSystemFirmwareTable('RSMB', 0, nullptr, 0);
    if (sz > 8 && sz < (1u << 20)) {
        std::vector<BYTE> buf(sz);
        if (GetSystemFirmwareTable('RSMB', 0, buf.data(), sz) == sz) {
            DWORD len = *(DWORD*)(buf.data() + 4);
            const BYTE* p = buf.data() + 8;
            const BYTE* end = p + min((size_t)len, (size_t)sz - 8);
            while (p + 4 <= end) {
                BYTE type = p[0], flen = p[1];
                if (flen < 4 || p + flen > end) break;
                if (type == 1 && flen >= 24) {
                    const BYTE* u = p + 8;
                    bool all0 = true, allF = true;
                    for (int i = 0; i < 16; ++i) { all0 &= u[i] == 0; allF &= u[i] == 0xFF; }
                    static const BYTE junk[16] = {0x03, 0x00, 0x02, 0x00, 0x04, 0x00, 0x05, 0x00, 0x00, 0x06, 0x00, 0x07, 0x00, 0x08, 0x00, 0x09};
                    if (!all0 && !allF && memcmp(u, junk, 16)) {
                        wchar_t hx[40];
                        for (int i = 0; i < 16; ++i) swprintf(hx + i * 2, 3, L"%02x", u[i]);
                        fpHash(std::wstring(L"u:") + hx, g_fpU);
                    }
                    break;
                }
                if (type == 127) break;
                const BYTE* q = p + flen;  // строки структуры заканчиваются двумя нулями
                while (q + 1 < end && (q[0] || q[1])) ++q;
                p = q + 2;
            }
        }
    }
    HKEY k;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Cryptography", 0, KEY_READ | KEY_WOW64_64KEY, &k) == ERROR_SUCCESS) {
        wchar_t g[80] = L"";
        DWORD cb = sizeof(g) - sizeof(wchar_t), t = 0;
        if (RegQueryValueExW(k, L"MachineGuid", nullptr, &t, (BYTE*)g, &cb) == ERROR_SUCCESS && t == REG_SZ && g[0])
            fpHash(std::wstring(L"m:") + g, g_fpM);
        RegCloseKey(k);
    }
    wchar_t win[MAX_PATH] = L"C:\\";
    GetWindowsDirectoryW(win, MAX_PATH);
    wchar_t root[4] = {win[0], L':', L'\\', 0};
    DWORD serial = 0;
    if (GetVolumeInformationW(root, nullptr, 0, &serial, nullptr, nullptr, nullptr, 0) && serial) {
        wchar_t sv[16];
        swprintf(sv, 16, L"%08lx", serial);
        fpHash(std::wstring(L"v:") + sv, g_fpV);
    }
}
static std::string fpJson() {
    fpCollect();
    auto a = [](const wchar_t* w) {
        char u[48];
        WideCharToMultiByte(CP_UTF8, 0, w, -1, u, 48, nullptr, nullptr);
        return std::string(u);
    };
    std::string o;
    if (g_fpU[0]) o += "\"u\":\"" + a(g_fpU) + "\"";
    if (g_fpM[0]) o += std::string(o.empty() ? "" : ",") + "\"m\":\"" + a(g_fpM) + "\"";
    if (g_fpV[0]) o += std::string(o.empty() ? "" : ",") + "\"v\":\"" + a(g_fpV) + "\"";
    return o.empty() ? std::string() : ",\"fp\":{" + o + "}";
}

// --- блокировка (ответ сервера статистики) ---
static volatile LONG g_banFull = 0, g_banFb = 0, g_banShown = 0;
static wchar_t g_banReason[260];
enum { WM_BANNED = WM_APP + 30 };
// {"ban":{"full":1,"reason":"..."}} -> запомнить и сообщить окну программы
static void banParse(const std::string& body) {
    if (body.find("\"ban\"") == std::string::npos) return;
    int n = MultiByteToWideChar(CP_UTF8, 0, body.data(), (int)body.size(), nullptr, 0);
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, body.data(), (int)body.size(), &w[0], n);
    std::wstring reason;
    jsonStr(w, L"reason", reason);
    wcsncpy(g_banReason, reason.c_str(), 259);
    g_banReason[259] = 0;
    bool full = w.find(L"\"full\":1") != std::wstring::npos;
    InterlockedExchange(&g_banFb, 1);
    if (full) InterlockedExchange(&g_banFull, 1);
    logLine(L"сервер: доступ ограничен (%ls), причина: %ls", full ? L"полностью" : L"обратная связь", g_banReason);
}

// номер установки: создается при первом запуске и хранится в config.ini; true - создан только что
static bool statsEnsureId() {
    GetPrivateProfileStringW(L"stats", L"id", L"", g_statsId, 40, g_cfgPath);
    bool ok = wcslen(g_statsId) == 32;
    for (int i = 0; ok && i < 32; ++i) ok = iswxdigit(g_statsId[i]) != 0;
    if (ok) return false;
    GUID gd;
    CoCreateGuid(&gd);
    swprintf(g_statsId, 40, L"%08lx%04x%04x%02x%02x%02x%02x%02x%02x%02x%02x", gd.Data1, gd.Data2, gd.Data3, gd.Data4[0], gd.Data4[1],
             gd.Data4[2], gd.Data4[3], gd.Data4[4], gd.Data4[5], gd.Data4[6], gd.Data4[7]);
    CreateDirectoryW(g_cfgDir, nullptr);
    WritePrivateProfileStringW(L"stats", L"id", g_statsId, g_cfgPath);
    return true;
}


// Характеристики ПК для статистики (как в опросах железа Steam): процессор, видеокарта, ОЗУ, Windows, экран.
// Никаких серийных номеров и идентификаторов оборудования - только модели и объемы.
static std::string g_hwJson;
static void hwCollect() {
    if (!g_hwJson.empty()) return;
    auto u8 = [](const wchar_t* w) {
        char b[256];
        WideCharToMultiByte(CP_UTF8, 0, w, -1, b, 256, nullptr, nullptr);
        std::string o;
        for (const char* p = b; *p; ++p) {
            if (*p == '"' || *p == '\\') { o += '\\'; o += *p; }
            else if ((unsigned char)*p >= 0x20) o += *p;
        }
        while (!o.empty() && o.back() == ' ') o.pop_back();
        size_t f = o.find_first_not_of(' ');
        return f == std::string::npos ? std::string() : o.substr(f, 96);
    };
    wchar_t cpu[128] = L"";
    HKEY k;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", 0, KEY_READ, &k) == ERROR_SUCCESS) {
        DWORD sz = sizeof(cpu);
        RegQueryValueExW(k, L"ProcessorNameString", nullptr, nullptr, (BYTE*)cpu, &sz);
        RegCloseKey(k);
    }
    // видеокарта: первая активная (основной экран); виртуальные адаптеры пропускаем
    wchar_t gpu[128] = L"";
    DISPLAY_DEVICEW dd = {};
    dd.cb = sizeof(dd);
    for (DWORD i = 0; EnumDisplayDevicesW(nullptr, i, &dd, 0); ++i) {
        if (dd.StateFlags & DISPLAY_DEVICE_MIRRORING_DRIVER) continue;
        if (!gpu[0] || (dd.StateFlags & DISPLAY_DEVICE_PRIMARY_DEVICE)) wcsncpy(gpu, dd.DeviceString, 127);
        if (dd.StateFlags & DISPLAY_DEVICE_PRIMARY_DEVICE) break;
        dd.cb = sizeof(dd);
    }
    MEMORYSTATUSEX ms = {};
    ms.dwLength = sizeof(ms);
    GlobalMemoryStatusEx(&ms);
    int ramGb = (int)((ms.ullTotalPhys + (512ull << 20)) >> 30);
    // версия Windows: номер сборки из ntdll (GetVersionEx врет без манифеста)
    DWORD build = 0, major = 0;
    if (HMODULE nt = GetModuleHandleW(L"ntdll.dll")) {
        typedef LONG(WINAPI * RtlGetVersionFn)(OSVERSIONINFOW*);
        if (auto f = (RtlGetVersionFn)GetProcAddress(nt, "RtlGetVersion")) {
            OSVERSIONINFOW vi = {};
            vi.dwOSVersionInfoSize = sizeof(vi);
            if (f(&vi) == 0) { build = vi.dwBuildNumber; major = vi.dwMajorVersion; }
        }
    }
    wchar_t os[48];
    if (major >= 10) swprintf(os, 48, L"Windows %d (%lu)", build >= 22000 ? 11 : 10, build);
    else swprintf(os, 48, L"Windows %lu (%lu)", major, build);
    wchar_t res[32];
    swprintf(res, 32, L"%dx%d", GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN));
    DEVMODEW dm = {};
    dm.dmSize = sizeof(dm);
    int hz = EnumDisplaySettingsW(nullptr, ENUM_CURRENT_SETTINGS, &dm) ? (int)dm.dmDisplayFrequency : 0;
    wchar_t sl[LOCALE_NAME_MAX_LENGTH] = L"";
    LCIDToLocaleName(MAKELCID(GetUserDefaultUILanguage(), SORT_DEFAULT), sl, LOCALE_NAME_MAX_LENGTH, 0);
    TIME_ZONE_INFORMATION tzi;
    DWORD tzr = GetTimeZoneInformation(&tzi);
    int bias = -(int)tzi.Bias - (tzr == TIME_ZONE_ID_DAYLIGHT ? (int)tzi.DaylightBias : 0);  // минуты к UTC
    wchar_t tz[16];
    swprintf(tz, 16, L"UTC%+d%ls", bias / 60, bias % 60 ? (abs(bias % 60) == 30 ? L":30" : L":45") : L"");
    g_hwJson = ",\"cpu\":\"" + u8(cpu) + "\",\"gpu\":\"" + u8(gpu) + "\",\"ram\":" + std::to_string(ramGb) + ",\"os\":\"" + u8(os) +
               "\",\"res\":\"" + u8(res) + "\",\"hz\":" + std::to_string(hz) + ",\"mon\":" + std::to_string(GetSystemMetrics(SM_CMONITORS)) +
               ",\"sl\":\"" + u8(sl) + "\",\"tz\":\"" + u8(tz) + "\"";
}

// Постоянный номер компьютера: HKCU\Software\horr1zzon\ArcSync\DeviceId. Нужен, чтобы в статистике
// переустановка на том же ПК была тем же пользователем. Случайный, с человеком и железом не связан.
static void statsEnsureDevice() {
    if (g_deviceId[0]) return;
    HKEY k;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\horr1zzon\\ArcSync", 0, nullptr, 0, KEY_READ | KEY_WRITE, nullptr, &k, nullptr) !=
        ERROR_SUCCESS)
        return;
    wchar_t v[40] = L"";
    DWORD sz = sizeof(v), type = 0;
    bool ok = RegQueryValueExW(k, L"DeviceId", nullptr, &type, (BYTE*)v, &sz) == ERROR_SUCCESS && type == REG_SZ && wcslen(v) == 32;
    for (int i = 0; ok && i < 32; ++i) ok = iswxdigit(v[i]) != 0;
    if (!ok) {
        GUID gd;
        CoCreateGuid(&gd);
        swprintf(v, 40, L"%08lx%04x%04x%02x%02x%02x%02x%02x%02x%02x%02x", gd.Data1, gd.Data2, gd.Data3, gd.Data4[0], gd.Data4[1],
                 gd.Data4[2], gd.Data4[3], gd.Data4[4], gd.Data4[5], gd.Data4[6], gd.Data4[7]);
        RegSetValueExW(k, L"DeviceId", 0, REG_SZ, (const BYTE*)v, (DWORD)((wcslen(v) + 1) * sizeof(wchar_t)));
    }
    RegCloseKey(k);
    wcscpy(g_deviceId, v);
}

static bool statsSend(const char* ev) {
    if (!g_statsUrl[0] || !g_statsId[0]) return false;
    statsEnsureDevice();
    char id[40], ver[16], url[600], dev[40];
    WideCharToMultiByte(CP_UTF8, 0, g_deviceId, -1, dev, 40, nullptr, nullptr);
    WideCharToMultiByte(CP_UTF8, 0, g_statsId, -1, id, 40, nullptr, nullptr);
    WideCharToMultiByte(CP_UTF8, 0, APP_VERSION + 1, -1, ver, 16, nullptr, nullptr);
    auto jesc = [](const wchar_t* w) {
        char u[160];
        WideCharToMultiByte(CP_UTF8, 0, w, -1, u, 160, nullptr, nullptr);
        std::string o;
        for (const char* p = u; *p; ++p) {
            if (*p == '"' || *p == '\\') { o += '\\'; o += *p; }
            else if ((unsigned char)*p >= 0x20) o += *p;
        }
        return o;
    };
    bool light = !strcmp(ev, "uninstall") || !strcmp(ev, "hb") || !strcmp(ev, "stop");  // без железа и настроек
    std::string body = std::string("{\"id\":\"") + id + "\",\"e\":\"" + ev + "\",\"v\":\"" + ver + "\",\"l\":\"" +
                       (cfg.lang == 2 ? "de" : cfg.lang ? "en" : "ru") + "\",\"n\":\"" + jesc(g_profName) + "\",\"k\":\"" + jesc(g_profNick) + "\",\"d\":\"" + dev + "\"" +
                       (!light ? (hwCollect(), g_hwJson) : std::string()) + (strcmp(ev, "uninstall") ? fpJson() : std::string()) +
                       (!light ? ",\"ntp\":" + std::to_string(g_synced ? (long)g_errMs : -1) +
                                                      ",\"set\":{\"snd\":" + std::to_string(cfg.sound) + ",\"sty\":" + std::to_string(cfg.soundStyle) +
                                                      ",\"tgt\":" + std::to_string(cfg.target) + ",\"thm\":" + std::to_string(cfg.theme) +
                                                      ",\"cmp\":" + std::to_string(cfg.compact) + ",\"game\":" + std::to_string(cfg.gameOnly) +
                                                      ",\"scl\":" + std::to_string(cfg.scale) + "}"
                                                : std::string()) + "}";
    wchar_t full[600];
    swprintf(full, 600, L"%ls/e", g_statsUrl);
    (void)url;
    std::string resp;
    int code = httpPost(full, body, &resp);
    if (strcmp(ev, "hb") || (code != 200 && code != 204)) logLine(L"статистика: %hs -> %d", ev, code);
    if (code == 200 && strcmp(ev, "uninstall")) {
        LONG wasFull = g_banFull;
        banParse(resp);
        if (g_banFull && !wasFull) {
            for (int i = 0; i < 300 && !g_hwnd; ++i) Sleep(100);  // окно программы еще создается (заставка)
            if (g_hwnd) PostMessageW(g_hwnd, WM_BANNED, 1, 0);
        }
    }
    return code == 200 || code == 204;
}
// "в сети": пока программа запущена, раз в 5 минут короткий сигнал; при выходе - "stop"
static volatile LONG g_statsLive = 0;
static DWORD WINAPI statsStopThread(LPVOID) {
    statsSend("stop");
    return 0;
}
static void statsStop() {
    if (!InterlockedExchange(&g_statsLive, 0) || !g_statsUrl[0] || !g_statsId[0]) return;
    HANDLE t = CreateThread(nullptr, 0, statsStopThread, nullptr, 0, nullptr);
    if (t) {
        WaitForSingleObject(t, 1500);  // не задерживаем выход дольше 1,5 с
        CloseHandle(t);
    }
}

// события запуска: отправляются после проверки обновлений (там же приходит адрес сервера)
static DWORD WINAPI statsThread(LPVOID) {
    bool fresh = statsEnsureId();
    wchar_t sentVer[32];
    GetPrivateProfileStringW(L"stats", L"ver", L"", sentVer, 32, g_cfgPath);
    wchar_t inst[8];
    GetPrivateProfileStringW(L"stats", L"installed", L"", inst, 8, g_cfgPath);
    if (fresh || !inst[0]) {
        if (statsSend("install")) WritePrivateProfileStringW(L"stats", L"installed", L"1", g_cfgPath);
    } else if (wcscmp(sentVer, APP_VERSION + 1)) {
        statsSend("update");
    }
    if (statsSend("start")) WritePrivateProfileStringW(L"stats", L"ver", APP_VERSION + 1, g_cfgPath);
    InterlockedExchange(&g_statsLive, 1);
    for (;;) {
        Sleep(5 * 60 * 1000);
        if (!g_statsLive) break;
        statsSend("hb");
    }
    return 0;
}

static void statsLaunch() {
    if (!g_statsUrl[0]) GetPrivateProfileStringW(L"stats", L"url", L"", g_statsUrl, 512, g_cfgPath);
    if (!g_statsUrl[0]) return;
    CloseHandle(CreateThread(nullptr, 0, statsThread, nullptr, 0, nullptr));
}

static void updStatusText(wchar_t* out, size_t n) {
#ifdef TEST_BUILD
    wcsncpy(out, T(L"Тестовая сборка - обновления отключены"), n);
    return;
#endif
    switch (g_updState) {
    case UPD_CHECKING: wcsncpy(out, T(L"Проверка обновлений..."), n); break;
    case UPD_LATEST:
        if (g_updManualShown) swprintf(out, n, T(L"У вас последняя версия (%ls) · проверено в %02d:%02d"), APP_VERSION, g_updCheckedAt.wHour, g_updCheckedAt.wMinute);
        else swprintf(out, n, T(L"У вас последняя версия (%ls)"), APP_VERSION);
        break;
    case UPD_AVAILABLE: swprintf(out, n, T(L"Доступна новая версия %ls"), g_updVer); break;
    case UPD_ERROR: wcsncpy(out, T(L"Не удалось проверить - нет связи с GitHub"), n); break;
    case UPD_DOWNLOADING: swprintf(out, n, T(L"Загрузка обновления: %ld%%"), (long)g_updPct); break;
    case UPD_FAILED: wcsncpy(out, T(L"Не удалось скачать обновление"), n); break;
    default: swprintf(out, n, T(L"Установлена версия %ls"), APP_VERSION); break;
    }
}

// Подробности синхронизации: "±9 мс · time.google.com · 2 мин назад"
static void syncDetail(wchar_t* out, size_t n) {
    if (!g_synced) {
        wcsncpy(out, g_syncing ? T(L"Синхронизация...") : T(L"Нет связи с серверами времени - идут часы ПК"), n);
        return;
    }
    LONG host = g_syncHost;
    const char* h = host >= 0 && host < (LONG)(sizeof(NTP_SERVERS) / sizeof(NTP_SERVERS[0])) ? NTP_SERVERS[host] : "NTP";
    ULONGLONG ago = (GetTickCount64() - (ULONGLONG)g_syncTick) / 1000;
    wchar_t when[48];
    if (ago < 60) wcscpy(when, T(L"только что"));
    else swprintf(when, 48, T(L"%d мин назад"), (int)(ago / 60));
    swprintf(out, n, T(L"Точность ±%ld мс · %hs · %ls"), (long)g_errMs, h, when);
}

// Подсказка значка в трее: точность синхронизации и сервер
static void trayTipText(wchar_t* out, size_t n) {
    wchar_t st[96];
    if (g_synced) {
        LONG host = g_syncHost;
        const char* h = host >= 0 && host < (LONG)(sizeof(NTP_SERVERS) / sizeof(NTP_SERVERS[0])) ? NTP_SERVERS[host] : "NTP";
        swprintf(st, 96, T(L"точность ±%ld мс, %hs"), (long)g_errMs, h);
    } else {
        wcscpy(st, g_syncing ? T(L"синхронизация...") : T(L"нет NTP (часы ПК)"));
    }
    swprintf(out, n, T(L"Lockstep - %ls\nПКМ: меню, двойной клик: скрыть/показать"), st);
}

static void trayTip() {
    if (!g_nid.hWnd) return;
    wchar_t t[128];
    trayTipText(t, 128);
    if (!wcscmp(t, g_nid.szTip)) return;
    wcscpy(g_nid.szTip, t);
    g_nid.uFlags = NIF_TIP;
    Shell_NotifyIconW(NIM_MODIFY, &g_nid);
    g_nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
}

static void pageGeneral(UI& u) {
    const Pal& P = spal();
    Graphics& g = *u.g;
    auto rowLabel = [&](const wchar_t* lab, const RectF& r, int helpId, const wchar_t* help) {
        uiLabel(u, lab, r);
        if (helpId) uiHelp(u, helpId, r.X + textW(g, T(lab), sBody) + SF(8), r.Y + r.Height / 2, help);  // по центру строки
    };
    RectF c1(SF(CX), SF(64), SF(CWID), SF(232));
    uiCard(u, c1, L"СИСТЕМА", 0, nullptr);
    RectF al(c1.X + SF(20), c1.Y + SF(42), SF(320), SF(32));
    rowLabel(L"Запускать вместе с Windows", al, W_HELPAUTO, HELP_AUTO);
    uiToggle(u, W_AUTO, RectF(c1.GetRight() - SF(20) - SF(44), al.Y + SF(5), SF(44), SF(22)), g_pend.autostart != 0);
    RectF ll(c1.X + SF(20), c1.Y + SF(78), SF(320), SF(32));
    rowLabel(L"Язык", ll, W_HELPLANG, L"Язык интерфейса программы. Меняется сразу, сохраняется кнопкой \"Сохранить\" или \"Применить\".");
    static const wchar_t* langs[3] = {L"Русский", L"English", L"Deutsch"};
    uiSegmented(u, W_LANG0, RectF(c1.GetRight() - SF(20) - SF(300), ll.Y, SF(300), SF(32)), langs, 3, g_pend.lang);
    RectF sl(c1.X + SF(20), c1.Y + SF(114), SF(320), SF(32));
    rowLabel(L"Заставка при запуске", sl, W_HELPSPLASH, L"Короткая заставка на 5-6 секунд при старте программы, пока сверяется время и проверяются обновления.");
    uiToggle(u, W_SPLASH, RectF(c1.GetRight() - SF(20) - SF(44), sl.Y + SF(5), SF(44), SF(22)), g_pend.splash != 0);
    RectF pl(c1.X + SF(20), c1.Y + SF(150), SF(380), SF(32));
    rowLabel(L"Имя и никнейм", pl, W_HELPPROF, L"При входе через Steam никнейм подставляется сам, здесь его можно сменить на свой. Имя - по желанию.");
    if (u.mode == UI_PAINT) {
        wchar_t pv[96];
        if (g_profNick[0] && g_profName[0]) swprintf(pv, 96, L"%ls (%ls)", g_profNick, g_profName);
        else if (g_profNick[0] || g_profName[0]) wcscpy(pv, g_profNick[0] ? g_profNick : g_profName);
        else wcscpy(pv, T(L"гость - войдите через Steam"));
        REAL lx = pl.X + textW(g, T(L"Имя и никнейм"), sBody) + SF(34);
        drawTextFit(g, pv, sBody, g_profNick[0] || g_profName[0] ? P.text : P.muted,
                    RectF(lx, pl.Y, c1.GetRight() - SF(20) - SF(130) - lx, pl.Height), 2);
    }
    uiButton(u, W_PROFILE, RectF(c1.GetRight() - SF(20) - SF(120), pl.Y, SF(120), SF(32)), L"Изменить", 0);
    RectF dl(c1.X + SF(20), c1.Y + SF(186), SF(380), SF(32));
    uiLabel(u, L"Папка с настройками и логом", dl);
    uiButton(u, W_OPENDIR, RectF(c1.GetRight() - SF(20) - SF(120), dl.Y, SF(120), SF(32)), L"Открыть", 0);

    RectF cb(SF(CX), SF(308), SF(CWID), SF(160));
    uiCard(u, cb, L"ПОВЕДЕНИЕ", 0, nullptr);
    struct Row { const wchar_t* label; int id, help; const wchar_t* text; int val; };
    Row rows[3] = {
        {L"Визуальное уведомление на секунде старта", W_FLASH, W_HELPFLASH,
         L"В момент \"жми\" вся карточка оверлея коротко загорается зеленым - это видно даже боковым зрением.", g_pend.flashGo},
        {L"Показывать только поверх Arc Raiders", W_GAMEONLY, W_HELPGAME,
         L"Оверлей сам прячется, когда игра не на переднем плане (свернули в Discord, браузер и т.п.), и появляется, "
         L"когда вы вернулись в игру. Окна Lockstep оверлей не прячут.", g_pend.gameOnly},
        {L"Быстрые позиции в меню трея", W_QUICKPOS, W_HELPQUICK,
         L"Добавляет в меню значка в трее пункт \"Позиция на экране\": оверлей одним кликом встает в угол или по центру "
         L"того монитора, где он сейчас находится.", g_pend.quickPos},
    };
    for (int k = 0; k < 3; ++k) {
        RectF rl(cb.X + SF(20), cb.Y + SF(42) + k * SF(36), SF(420), SF(32));
        rowLabel(rows[k].label, rl, rows[k].help, rows[k].text);
        uiToggle(u, rows[k].id, RectF(cb.GetRight() - SF(20) - SF(44), rl.Y + SF(5), SF(44), SF(22)), rows[k].val != 0);
    }

    RectF c2(SF(CX), SF(480), SF(CWID), SF(164));
    uiCard(u, c2, L"СИНХРОНИЗАЦИЯ И ПОМОЩЬ", W_HELPSYNC,
           L"Точность - насколько время может отличаться от эталонного: половина задержки ответа сервера. "
           L"До 50 мс - отлично, у друзей с такой же точностью секунда меняется одновременно. Время сверяется каждые 5 минут.\n\n"
           L"Обновления проверяются при каждом запуске программы. \"Обновить\" скачивает новую версию, ставит ее поверх "
           L"с сохранением настроек и перезапускает Lockstep.");
    RectF yl(c2.X + SF(20), c2.Y + SF(42), SF(400), SF(32));
    if (u.mode == UI_PAINT) {
        wchar_t d[160];
        syncDetail(d, 160);
        Color sc;
        wchar_t st[64];
        syncStatus(st, 64, sc);
        fillCircle(g, sc, yl.X + SF(5), yl.Y + yl.Height / 2, SF(4));
        drawTextFit(g, d, sBody, P.text, RectF(yl.X + SF(18), yl.Y, c2.Width - SF(40) - SF(18) - SF(190), yl.Height), 0);
    }
    uiButton(u, W_RESYNCBTN, RectF(c2.GetRight() - SF(20) - SF(170), yl.Y, SF(170), SF(32)), L"Синхронизировать", 0, 0xE72C);
    // обновления
    RectF ul(c2.X + SF(20), c2.Y + SF(78), SF(400), SF(32));
    if (u.mode == UI_PAINT) {
        wchar_t us[160];
        updStatusText(us, 160);
        Color uc = g_updState == UPD_AVAILABLE ? P.go : (g_updState == UPD_ERROR || g_updState == UPD_FAILED ? P.warn : P.text);
        drawTextFit(g, us, sBody, uc, RectF(ul.X, ul.Y, c2.Width - SF(40) - SF(170), ul.Height), 0);
    }
    {
        bool avail = g_updState == UPD_AVAILABLE || g_updState == UPD_FAILED;
        const wchar_t* lab = g_updState == UPD_DOWNLOADING ? L"Загрузка..." : (avail ? L"Обновить" : L"Проверить");
        uiButton(u, W_UPDBTN, RectF(c2.GetRight() - SF(20) - SF(150), ul.Y, SF(150), SF(32)), lab, avail ? 1 : 0);
    }
    RectF tl(c2.X + SF(20), c2.Y + SF(114), SF(400), SF(32));
    rowLabel(L"Обучение по программе", tl, W_HELPTUT, L"Пошаговая экскурсия по всем настройкам с объяснениями. Занимает около минуты.");
    uiButton(u, W_TUTSTART, RectF(c2.GetRight() - SF(20) - SF(150), tl.Y, SF(150), SF(32)), L"Пройти", 1);
}


// --- пошаговое обучение ---
// Затемняем окно, оставляя "окно" на объясняемом пункте; карточка с текстом и кнопками Назад/Далее.
// Координаты - в логических единицах окна настроек (как SF()).
struct TutStep { int page; float x, y, w, h; const wchar_t* title; const wchar_t* text; };
static const TutStep TUT[] = {
    {PG_KEYS, 0, 0, 0, 0, L"Добро пожаловать в Lockstep",
     L"Оверлей поверх игры показывает секунды, синхронные у вас и у друзей. Договоритесь о секунде старта - и все жмут "
     L"кнопку запуска рейда в один момент. За минуту покажем, что где настраивается."},
    {PG_KEYS, 12, 72, 176, 36, L"Синхронизация времени",
     L"Время сверяется с серверами точного времени. Зеленый - все в порядке, ±мс - погрешность. Красный \"нет NTP\" "
     L"значит, что программа идет по часам ПК и у пользователей секунды могут расходиться."},
    {PG_KEYS, 8, 120, 184, 180, L"Разделы настроек",
     L"Клавиши, таймер со звуком, внешний вид оверлея и общие параметры. Пройдемся по каждому."},
    {PG_KEYS, 220, 64, 640, 548, L"Горячие клавиши",
     L"Все действия работают прямо из игры. Кликните по сочетанию справа и нажмите новое. Esc - отмена, "
     L"Backspace - очистить."},
    {PG_KEYS, 230, 106, 620, 40, L"Свободное перемещение",
     L"Обычно оверлей пропускает клики в игру. Нажмите это сочетание, чтобы перетащить оверлей мышкой и менять размер "
     L"за края, затем нажмите еще раз - он снова закрепится."},
    {PG_KEYS, 230, 146, 620, 40, L"Скрыть / показать",
     L"Полностью убирает оверлей с экрана и возвращает его обратно. Пока оверлей скрыт, звуковой отсчет не играет."},
    {PG_KEYS, 230, 186, 620, 40, L"Звуковой отсчет",
     L"Включает и выключает звуковые сигналы 3-2-1 прямо из игры."},
    {PG_KEYS, 230, 226, 620, 40, L"Синхронизировать время",
     L"Заново сверяет время с серверами. Программа и так делает это каждые 5 минут - вручную нужно, если погрешность стала большой."},
    {PG_KEYS, 230, 266, 620, 40, L"Размер больше",
     L"Увеличивает оверлей. Короткое нажатие - на 1%, удержание - плавно, с разгоном."},
    {PG_KEYS, 230, 306, 620, 40, L"Размер меньше",
     L"Уменьшает оверлей. Короткое нажатие - на 1%, удержание - плавно, с разгоном."},
    {PG_KEYS, 230, 346, 620, 40, L"Прозрачность -",
     L"Делает оверлей бледнее, чтобы он меньше закрывал игру."},
    {PG_KEYS, 230, 386, 620, 40, L"Прозрачность +",
     L"Делает оверлей плотнее и заметнее."},
    {PG_KEYS, 230, 426, 620, 40, L"Настройки программы",
     L"Открывает это окно настроек."},
    {PG_KEYS, 230, 466, 620, 40, L"Закрыть программу",
     L"Полностью закрывает Lockstep вместе со значком в трее."},
    {PG_TIMER, 230, 100, 400, 78, L"Секунда старта",
     L"Секунда, на которой поступит звуковое уведомление, если установить переключатель на \"Звуковой отсчет 3-2-1\", "
     L"в ином случае будет обычное визуальное уведомление оверлея."},
    {PG_TIMER, 230, 180, 620, 42, L"Звуковой отсчет",
     L"Короткие сигналы на трех последних секундах и длинный - на секунде старта. Можно не смотреть на таймер."},
    {PG_TIMER, 230, 222, 620, 110, L"Звук сигналов",
     L"Набор готовых звуков, которые можно использовать для звуковых уведомлений."},
    {PG_TIMER, 230, 334, 620, 46, L"Громкость и проверка",
     L"Громкость сигналов отдельно от системной. \"Проверить\" проигрывает весь отсчет 3-2-1."},
    {PG_TIMER, 220, 404, 640, 166, L"Оверлей",
     L"Размер и видимость карточки таймера, компактный режим - только секунды и полоса."},
    {PG_LOOK, 532, 12, 252, 46, L"Тема",
     L"Темная или светлая тема для окон программы. Оверлеи поверх игры не меняются."},
    {PG_LOOK, 220, 64, 220, 508, L"Элементы оверлея",
     L"Каждую надпись и каждый цвет оверлея можно настроить. Выберите элемент в списке - справа появится его редактор."},
    {PG_LOOK, 452, 64, 408, 158, L"Текст и шрифт",
     L"Свой текст надписи, любой установленный шрифт, жирный/курсив и размер."},
    {PG_LOOK, 452, 216, 408, 224, L"Цвет",
     L"Цветовой круг, яркость и прозрачность, HEX-код, пипетка с любого места экрана, недавние цвета и палитра."},
    {PG_LOOK, 452, 440, 408, 132, L"Стили",
     L"Применить шрифт или цвет ко всему тексту, готовые стили и код стиля, который можно скопировать и отправить друзьям."},
    {PG_GENERAL, 220, 64, 640, 232, L"Система",
     L"Автозапуск с Windows, язык программы, заставка при запуске, имя и никнейм и папка с настройками."},
    {PG_GENERAL, 220, 308, 640, 160, L"Поведение",
     L"Визуальное уведомление на секунде старта, показ только поверх Arc Raiders и быстрые позиции в меню трея."},
    {PG_GENERAL, 220, 480, 640, 164, L"Синхронизация и помощь",
     L"Точность, сервер и время последней сверки, проверка обновлений. Здесь же можно снова пройти это обучение."},
    {PG_GENERAL, 210, SET_H - 60, 660, 54, L"Сохранение",
     L"\"Применить\" - включить изменения, не закрывая окно. \"Сохранить\" - применить и закрыть. "
     L"\"Отмена\" - вернуть как было. \"По умолчанию\" - сбросить настройки на открытой вкладке."},
    {PG_GENERAL, 0, 0, 0, 0, L"Готово!",
     L"Настройки открываются сочетанием Ctrl+Alt+O или через значок Lockstep в трее. Удачных рейдов!"},
};
static const int TUT_N = sizeof(TUT) / sizeof(TUT[0]);
static ULONGLONG g_tutT = 0;
static RectF g_tutFrom, g_tutCur;
static const int TUT_ANIM_MS = 280;

static void setPage(int p);
static void layoutControls();
static void settingsTips(HWND w);

static RectF tutTarget(int i) {
    const TutStep& s = TUT[i];
    if (s.w <= 0) return RectF(SF(SET_W / 2), SF(SET_H / 2), 0, 0);
    return RectF(SF(s.x), SF(s.y), SF(s.w), SF(s.h));
}

static void tutGo(int i) {
    if (i < 0) i = 0;
    g_tutFrom = g_tutCur;
    g_tut = i;
    g_tutT = GetTickCount64();
    if (TUT[i].page != g_page) setPage(TUT[i].page);
    animKick();
    if (g_set) InvalidateRect(g_set, nullptr, FALSE);
}

static void tutStart() {
    g_tutCur = RectF(SF(SET_W / 2), SF(SET_H / 2), 0, 0);
    tutGo(0);
    layoutControls();
    settingsTips(g_set);
}

static void tutEnd() {
    g_tut = -1;
    if (!cfg.tutDone) {
        cfg.tutDone = 1;
        CreateDirectoryW(g_cfgDir, nullptr);
        WritePrivateProfileStringW(L"overlay", L"tutDone", L"1", g_cfgPath);
    }
    layoutControls();
    settingsTips(g_set);
    if (g_set) InvalidateRect(g_set, nullptr, FALSE);
}



// Абзац с ручным переносом по словам и увеличенным межстрочным интервалом (для обучения).
// draw=false - только измерить высоту.
static REAL paragraph(Graphics& g, const wchar_t* s, Font* f, const Color& c, REAL x, REAL y, REAL w, REAL lineK, bool draw) {
    REAL lh = f->GetHeight(&g) * lineK;
    std::wstring line, word;
    REAL yy = y;
    SolidBrush b(c);
    StringFormat* sf = typoFormat();
    auto flush = [&]() {
        if (draw && !line.empty()) g.DrawString(line.c_str(), -1, f, PointF(x, yy), sf, &b);
        yy += lh;
        line.clear();
    };
    const wchar_t* p = s;
    while (true) {
        if (*p == L' ' || *p == L'\n' || *p == 0) {
            if (!word.empty()) {
                std::wstring test = line.empty() ? word : line + L" " + word;
                if (!line.empty() && textW(g, test.c_str(), f) > w) {
                    flush();
                    line = word;
                } else {
                    line = test;
                }
                word.clear();
            }
            if (*p == L'\n') flush();
            if (*p == 0) break;
        } else {
            word += *p;
        }
        ++p;
    }
    if (!line.empty()) flush();
    return yy - y;
}

static void tutDraw(UI& u) {
    if (g_tut < 0) return;
    const Pal& P = spal();
    Graphics& g = *u.g;
    if (u.mode == UI_HIT) u.hit = W_TUTBLOCK;  // под затемнением ничего не нажимается
    REAL a = easeOut((REAL)(GetTickCount64() - g_tutT) / TUT_ANIM_MS);
    RectF to = tutTarget(g_tut);
    RectF h(g_tutFrom.X + (to.X - g_tutFrom.X) * a, g_tutFrom.Y + (to.Y - g_tutFrom.Y) * a,
            g_tutFrom.Width + (to.Width - g_tutFrom.Width) * a, g_tutFrom.Height + (to.Height - g_tutFrom.Height) * a);
    if (u.mode == UI_PAINT) g_tutCur = h;
    REAL W0 = SF(SET_W), H0 = SF(SET_H);
    if (u.mode == UI_PAINT) {
        GraphicsPath dim(FillModeAlternate);
        dim.AddRectangle(RectF(0, 0, W0, H0));
        if (h.Width > 1 && h.Height > 1) {
            GraphicsPath hole;
            roundPath(hole, h.X, h.Y, h.Width, h.Height, SF(12));
            dim.AddPath(&hole, FALSE);
        }
        SolidBrush db(Color(P.dark ? 190 : 140, 4, 6, 10));
        g.FillPath(&db, &dim);
        if (h.Width > 1 && h.Height > 1) {
            REAL pulse = 0.5f + 0.5f * sinf((REAL)(GetTickCount64() % 1600) / 1600.0f * 6.2832f);
            strokeRound(g, withA(P.accent, (BYTE)(150 + 105 * pulse)), SF(2), h, SF(12));
        }
    }
    // карточка: справа, слева, снизу или сверху от подсветки - где помещается
    const TutStep& st = TUT[g_tut];
    REAL cw = SF(370), pad = SF(22);
    const wchar_t* title = T(st.title);
    const wchar_t* text = T(st.text);
    REAL textH = paragraph(g, text, sTut, P.text, 0, 0, cw - 2 * pad, 1.45f, false);
    REAL ch = pad + SF(16) + SF(6) + SF(28) + SF(10) + textH + SF(14) + SF(34) + pad;
    REAL m = SF(16);
    RectF c;
    if (to.Width <= 0) c = RectF((W0 - cw) / 2, (H0 - ch) / 2, cw, ch);
    else if (to.GetRight() + m + cw <= W0 - SF(10)) c = RectF(to.GetRight() + m, to.Y + to.Height / 2 - ch / 2, cw, ch);
    else if (to.X - m - cw >= SF(10)) c = RectF(to.X - m - cw, to.Y + to.Height / 2 - ch / 2, cw, ch);
    else if (to.GetBottom() + m + ch <= H0 - SF(10)) c = RectF(to.X + to.Width / 2 - cw / 2, to.GetBottom() + m, cw, ch);
    else c = RectF(to.X + to.Width / 2 - cw / 2, to.Y - m - ch, cw, ch);
    if (c.X < SF(10)) c.X = SF(10);
    if (c.GetRight() > W0 - SF(10)) c.X = W0 - SF(10) - cw;
    if (c.Y < SF(48)) c.Y = SF(48);
    if (c.GetBottom() > H0 - SF(10)) c.Y = H0 - SF(10) - ch;
    REAL ca = easeOut((REAL)(GetTickCount64() - g_tutT) / 200.0f);
    c.Y += SF(8) * (1 - ca);
    if (u.mode == UI_PAINT) {
        RectF sh(c.X, c.Y + SF(4), c.Width, c.Height);
        fillRound(g, Color(90, 0, 0, 0), sh, SF(14));
        fillRound(g, P.dark ? Color(255, 0x1B, 0x21, 0x2C) : Color(255, 255, 255, 255), c, SF(14));
        strokeRound(g, withA(P.accent, 140), 1.0f, c, SF(14));
        wchar_t step[48];
        swprintf(step, 48, T(L"ШАГ %d ИЗ %d"), g_tut + 1, TUT_N);
        drawTextIn(g, step, sCap, P.accent, RectF(c.X + pad, c.Y + pad, cw - 2 * pad, SF(16)));
        // точки прогресса
        REAL dx = c.GetRight() - pad - TUT_N * SF(7);
        for (int i = 0; i < TUT_N; ++i)
            fillCircle(g, i == g_tut ? P.accent : withA(P.muted, 90), dx + i * SF(7) + SF(2.5f), c.Y + pad + SF(8), i == g_tut ? SF(2.8f) : SF(2));
        drawTextIn(g, title, sH1, P.text, RectF(c.X + pad, c.Y + pad + SF(22), cw - 2 * pad, SF(30)));
        paragraph(g, text, sTut, P.dark ? Color(255, 255, 255, 255) : P.text, c.X + pad, c.Y + pad + SF(60), cw - 2 * pad, 1.45f, true);
    }
    REAL by = c.GetBottom() - pad - SF(34);
    bool last = g_tut == TUT_N - 1;
    if (!last) uiButton(u, W_TUTSKIP, RectF(c.X + pad - SF(8), by, SF(110), SF(34)), L"Пропустить", 2, 0, false, nullptr);
    if (g_tut > 0) uiButton(u, W_TUTBACK, RectF(c.GetRight() - pad - SF(110) - SF(8) - SF(84), by, SF(84), SF(34)), L"Назад", 0, 0, false, nullptr);
    uiButton(u, W_TUTNEXT, RectF(c.GetRight() - pad - SF(110), by, SF(110), SF(34)), last ? L"Готово" : L"Далее", 1, 0, false, nullptr);
}

static void settingsUI(UI& u, int cw, int ch) {
    const Pal& P = spal();
    Graphics& g = *u.g;
    if (u.mode == UI_PAINT) { drawAppBg(g, cw, ch, P); g_helpTip = nullptr; }

    // боковое меню - стеклянная панель; отступы слева и справа одинаковые
    RectF side(0, 0, SF(200), (REAL)ch);
    const REAL sx = SF(10), sw = SF(180), ix = sx + SF(8), iw = sw - SF(16);  // панель и пункты внутри нее
    wchar_t sub[64];
    wcscpy(sub, L"by horr1zzon");  // версия - внизу бокового меню
    if (u.mode == UI_PAINT) {
        glassCard(g, P, RectF(sx, SF(10), sw, (REAL)ch - SF(20)), SF(14), P.dark ? 140 : 200);
        drawMark(g, ix + SF(2), SF(22), SF(40));
        drawTextFit(g, L"LOCKSTEP", sBrand, P.text, RectF(ix + SF(50), SF(21), iw - SF(52), SF(22)), 0);
        drawTextFit(g, sub, sByline, P.muted, RectF(ix + SF(50), SF(43), iw - SF(74), SF(20)), 0);
        // версия - тихой строкой внизу бокового меню
        wchar_t ver[48];
#ifdef TEST_BUILD
        swprintf(ver, 48, L"%ls TEST", APP_VERSION);
#else
        swprintf(ver, 48, L"Lockstep %ls", APP_VERSION);
#endif
        drawTextIn(g, ver, sSmall, withA(P.muted, 170), RectF(sx, (REAL)ch - SF(44), sw, SF(20)), 1);
        wchar_t st[64];
        Color sc;
        syncStatus(st, 64, sc);
        REAL tw = textW(g, st, sSmallSemi);
        RectF pill(ix, SF(78), min(iw, SF(28) + tw), SF(24));
        fillRound(g, withA(sc, P.dark ? 40 : 30), pill, pill.Height / 2);
        fillCircle(g, sc, pill.X + SF(12), pill.Y + pill.Height / 2, SF(3.5f));
        drawTextIn(g, st, sSmallSemi, sc, RectF(pill.X + SF(22), pill.Y, pill.Width - SF(26), pill.Height));
    }
    // "?" - сразу после строки версии, по ее центру
    uiHelp(u, W_HELPABOUT, ix + SF(50) + min(iw - SF(74), textW(g, sub, sByline)) + SF(6), SF(53),
           L"Lockstep - таймер синхронного старта рейда для Arc Raiders. Время сверяется с серверами точного времени (NTP), "
           L"поэтому у всех друзей секунда меняется одновременно. Неофициальная фанатская программа, не связана с Embark Studios.");
    static const wchar_t* tabs[PG_COUNT] = {L"Управление", L"Таймер", L"Внешний вид", L"Общие", L"Мой аккаунт"};
    static const wchar_t icons[PG_COUNT] = {0xE765, 0xE916, 0xE790, 0xE713, 0xE77B};
    if (u.mode == UI_PAINT) {  // выделение вкладки плавно переезжает
        RectF r(ix, SF(124) + g_tabA * SF(44), iw, SF(40));
        fillRound(g, withA(P.accent, P.dark ? 50 : 36), r, SF(9));
        fillRound(g, P.accent, RectF(r.X, r.Y + SF(10), SF(3), r.Height - SF(20)), SF(1.5f));
    }
    for (int k = 0; k < PG_COUNT; ++k) {
        int i = TAB_ORDER[k];
        RectF r(ix, SF(124) + k * SF(44), iw, SF(40));
        bool hot = uiRegion(u, W_TAB0 + i, r);
        if (u.mode != UI_PAINT) continue;
        bool sel = g_page == i;
        if (!sel) hoverFill(g, W_TAB0 + i, r, SF(9), P.hover);
        Color tc = sel ? P.text : (hot ? P.text : P.muted);
        drawIcon(g, icons[i], L"•", sIconL, sSemi, sel ? P.accent : tc, RectF(r.X + SF(10), r.Y, SF(24), r.Height));
        drawTextIn(g, tabs[i], sel ? sSemi : sBody, tc, RectF(r.X + SF(42), r.Y, r.Width - SF(48), r.Height));
    }

    // заголовок вкладки
    static const wchar_t* titles[PG_COUNT] = {L"Управление", L"Таймер и оверлей", L"Внешний вид", L"Общие", L"Мой аккаунт"};
    REAL pa = u.mode == UI_PAINT ? pageAnim() : 1;
    if (pa < 1) g.TranslateTransform(0, SF(10) * (1 - pa));
    if (u.mode == UI_PAINT) drawTextIn(g, titles[g_page], sH1, P.text, RectF(SF(CX), SF(18), SF(300), SF(34)));

    switch (g_page) {
    case PG_KEYS: pageKeys(u); break;
    case PG_TIMER: pageTimer(u); break;
    case PG_LOOK: pageLook(u); break;
    case PG_GENERAL: pageGeneral(u); break;
    case PG_ACCOUNT: pageAccount(u); break;
    }
    if (pa < 1) g.ResetTransform();  // новая вкладка въезжает снизу (без заливки - под ней фон-аврора)

    // обратная связь - в боковом меню, под вкладками
    uiButton(u, W_FEEDBACK, RectF(SF(18), SF(356), SF(164), SF(36)), L"Обратная связь", 0, 0xE8BD);
    // нижняя панель
    REAL by = SF(SET_H - 52), bh = SF(36);
    uiButton(u, W_DEF, RectF(SF(CX - 8), by, SF(170), bh), L"По умолчанию", 2, 0xE72C);
    REAL right = SF(CX + CWID);
    // слева направо: Сохранить, Применить, Отмена
    RectF bc(right - SF(100), by, SF(100), bh);
    RectF ba(bc.X - SF(10) - SF(114), by, SF(114), bh);
    RectF bs(ba.X - SF(10) - SF(124), by, SF(124), bh);
    uiColorButton(u, W_SAVE, bs, L"Сохранить", Color(0xF6, 0x51, 0xE1, 0x5D), Color(255, 10, 32, 14));
    uiButton(u, W_APPLY, ba, L"Применить", 1);
    uiColorButton(u, W_CANCEL, bc, L"Отмена", Color(0xF6, 0x9E, 0x16, 0x1C), Color(255, 255, 255, 255));
    if (u.mode == UI_PAINT && g_setMsg[0] && GetTickCount64() < g_setMsgUntil) {
        // уведомление - карточкой в боковом меню
        Color mc = g_setMsgBad ? P.bad : P.go;
        RectF box(SF(12), SF(448), SF(176), SF(96));
        fillRound(g, withA(mc, P.dark ? 34 : 26), box, SF(10));
        strokeRound(g, withA(mc, 140), 1.0f, box, SF(10));
        drawTextWrap(g, g_setMsg, sSmallSemi, mc, RectF(box.X + SF(12), box.Y + SF(10), box.Width - SF(24), box.Height - SF(16)));
    }
    tutDraw(u);
    // свои кнопки окна: свернуть и закрыть
    {
        REAL bw = SF(34), bh2 = SF(28), top = SF(10);
        RectF rc(SF(SET_W) - SF(10) - bw, top, bw, bh2), rm(rc.X - SF(4) - bw, top, bw, bh2);
        bool hm = uiRegion(u, W_WMIN, rm), hc = uiRegion(u, W_WCLOSE, rc);
        if (u.mode == UI_PAINT) {
            REAL am = hovAmt(W_WMIN), ac = hovAmt(W_WCLOSE);
            if (am > 0.01f) fillRound(g, withA(P.hover, (BYTE)(P.hover.GetA() * am)), rm, SF(8));
            if (ac > 0.01f) fillRound(g, Color((BYTE)(235 * ac), 0xE5, 0x48, 0x4D), rc, SF(8));
            Pen pm(hm ? P.text : P.muted, SF(1.4f));
            REAL cx = rm.X + rm.Width / 2, cy = rm.Y + rm.Height / 2;
            g.DrawLine(&pm, cx - SF(5), cy, cx + SF(5), cy);
            Color xc = hc ? Color(255, 255, 255, 255) : P.muted;
            Pen px2(xc, SF(1.4f));
            cx = rc.X + rc.Width / 2;
            cy = rc.Y + rc.Height / 2;
            REAL d = SF(4.6f);
            g.DrawLine(&px2, cx - d, cy - d, cx + d, cy + d);
            g.DrawLine(&px2, cx - d, cy + d, cx + d, cy - d);
        }
    }
    if (u.mode == UI_PAINT) drawHelpTip(g, P, (REAL)cw, (REAL)ch);
}

static int settingsHit(HWND w, POINT pt) {
    HDC dc = GetDC(w);
    int id;
    {
        Graphics g(dc);
        RECT rc;
        GetClientRect(w, &rc);
        g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);  // ширина текста - как при отрисовке, иначе "?" съезжает
        UI u = {&g, UI_HIT, pt, W_NONE};
        settingsUI(u, rc.right, rc.bottom);
        id = u.hit;
    }
    ReleaseDC(w, dc);
    return id;
}

static void settingsTips(HWND w) {
    if (g_setTip) DestroyWindow(g_setTip);
    g_setTip = nullptr;
    return;  // подсказки "?" рисуются самой программой (системные подсказки забирали мышь - обводка мигала)
    g_setTip = makeTooltip(w, spal().dark);
    if (!g_setTip) return;
    HDC dc = GetDC(w);
    {
        Graphics g(dc);
        RECT rc;
        GetClientRect(w, &rc);
        g_tipCount = 0;
        UI u = {&g, UI_TIPS, {-1, -1}, W_NONE};
        settingsUI(u, rc.right, rc.bottom);
    }
    ReleaseDC(w, dc);
    for (int i = 0; i < g_tipCount; ++i) {
        TTTOOLINFOW ti = {};
        ti.cbSize = sizeof(ti);
        ti.uFlags = TTF_SUBCLASS;
        ti.hwnd = w;
        ti.uId = g_tips[i].id;
        ti.rect = {(LONG)g_tips[i].r.X, (LONG)g_tips[i].r.Y, (LONG)g_tips[i].r.GetRight(), (LONG)g_tips[i].r.GetBottom()};
        ti.lpszText = (LPWSTR)g_tips[i].text;
        SendMessageW(g_setTip, TTM_ADDTOOLW, 0, (LPARAM)&ti);
    }
}

static void setMsg(const wchar_t* s, bool bad = false) {
    wcsncpy(g_setMsg, s, 159);
    g_setMsg[159] = 0;
    g_setMsgBad = bad;
    g_setMsgUntil = GetTickCount64() + 3000;
    if (g_set) InvalidateRect(g_set, nullptr, FALSE);
}

// нативные поля (текст, код цвета, шрифт)

static wchar_t (*g_fontNames)[64];
static int g_fontCount = 0;

static int CALLBACK fontEnumProc(const LOGFONTW* lf, const TEXTMETRICW*, DWORD, LPARAM) {
    if (lf->lfFaceName[0] == L'@' || g_fontCount >= 1500) return 1;
    if (lf->lfCharSet == SYMBOL_CHARSET) return 1;  // Wingdings, Webdings, Symbol и т.п. - значки вместо букв
    wcsncpy(g_fontNames[g_fontCount], lf->lfFaceName, 63);
    g_fontNames[g_fontCount][63] = 0;
    ++g_fontCount;
    return 1;
}

static int fontCmp(const void* a, const void* b) { return _wcsicmp((const wchar_t*)a, (const wchar_t*)b); }

static void enumFonts() {
    if (g_fontNames) return;
    g_fontNames = (wchar_t(*)[64])calloc(1500, sizeof(*g_fontNames));
    HDC dc = GetDC(nullptr);
    LOGFONTW lf = {};
    lf.lfCharSet = DEFAULT_CHARSET;
    EnumFontFamiliesExW(dc, &lf, (FONTENUMPROCW)fontEnumProc, 0, 0);
    ReleaseDC(nullptr, dc);
    qsort(g_fontNames, g_fontCount, sizeof(*g_fontNames), fontCmp);
    int o = 0;
    for (int i = 0; i < g_fontCount; ++i)
        if (!o || _wcsicmp(g_fontNames[o - 1], g_fontNames[i])) memmove(g_fontNames[o++], g_fontNames[i], sizeof(*g_fontNames));
    g_fontCount = o;
    // убираем шрифты-значки и "кракозябры": нужны обычные латинские буквы и цифры, а для русского интерфейса - и кириллица
    HDC mdc = CreateCompatibleDC(nullptr);
    const wchar_t* need = cfg.lang == 0 ? L"AaZz09АаЯяЖж" : L"AaZz09";
    int nn = (int)wcslen(need);
    o = 0;
    for (int i = 0; i < g_fontCount; ++i) {
        const wchar_t* n = g_fontNames[i];
        if (wcsstr(n, L"MDL2") || wcsstr(n, L"Icons") || wcsstr(n, L"Emoji") || wcsstr(n, L"Assets") || !_wcsicmp(n, L"Marlett") ||
            !_wcsnicmp(n, L"Wingdings", 9) || !_wcsnicmp(n, L"Webdings", 8) || !_wcsicmp(n, L"Symbol") || !_wcsicmp(n, L"MT Extra"))
            continue;
        HFONT f = CreateFontW(-20, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, 0, 0, n);
        bool ok = false;
        if (f) {
            HGDIOBJ old = SelectObject(mdc, f);
            WORD gi[16];
            ok = GetGlyphIndicesW(mdc, need, nn, gi, GGI_MARK_NONEXISTING_GLYPHS) == (DWORD)nn;
            for (int k = 0; ok && k < nn; ++k) if (gi[k] == 0xFFFF) ok = false;
            // буквы есть, но рисуются одинаковыми значками: у разных букв не может быть одного глифа
            if (ok && (gi[0] == gi[2] || gi[1] == gi[3] || gi[4] == gi[5])) ok = false;
            SelectObject(mdc, old);
            DeleteObject(f);
        }
        if (ok) memmove(g_fontNames[o++], g_fontNames[i], sizeof(*g_fontNames));
    }
    DeleteDC(mdc);
    g_fontCount = o;
}

static COLORREF cref(const Color& c) { return RGB(c.GetR(), c.GetG(), c.GetB()); }

static void applyCtlTheme() {
    const Pal& P = spal();
    if (g_ctlBrush) DeleteObject(g_ctlBrush);
    g_ctlBrush = CreateSolidBrush(cref(P.chip));
    if (g_edText) InvalidateRect(g_edText, nullptr, TRUE);
    if (g_edHex) InvalidateRect(g_edHex, nullptr, TRUE);
    if (g_cbFont) InvalidateRect(g_cbFont, nullptr, TRUE);
}

static void updateHexEdit() {
    if (!g_edHex) return;
    wchar_t h[16];
    formatHex(lookColor(g_selEl).GetValue(), h, 16);
    g_ctlLock = true;
    SetWindowTextW(g_edHex, h);
    g_ctlLock = false;
}

static void layoutControls() {
    if (!g_set) return;
    bool look = g_page == PG_LOOK && g_tut < 0;  // в обучении нативные поля прячем под затемнение
    bool textEl = look && isTextEl(g_selEl);
    bool hasText = textEl && ELEM[g_selEl].defText;
    RectF tb = rcTextBox(), fb = rcFontBox(), hb = rcHexBox();
    REAL eh = SF(20);
    SetWindowPos(g_edText, nullptr, (int)(tb.X + SF(9)), (int)(tb.Y + (tb.Height - eh) / 2), (int)(tb.Width - SF(18)), (int)eh,
                 SWP_NOZORDER | SWP_NOACTIVATE | (hasText ? SWP_SHOWWINDOW : SWP_HIDEWINDOW));
    SetWindowPos(g_edHex, nullptr, (int)(hb.X + SF(9)), (int)(hb.Y + (hb.Height - eh) / 2), (int)(hb.Width - SF(18)), (int)eh,
                 SWP_NOZORDER | SWP_NOACTIVATE | (look ? SWP_SHOWWINDOW : SWP_HIDEWINDOW));
    SetWindowPos(g_cbFont, nullptr, (int)fb.X, (int)fb.Y, (int)fb.Width, (int)fb.Height,
                 SWP_NOZORDER | SWP_NOACTIVATE | (textEl ? SWP_SHOWWINDOW : SWP_HIDEWINDOW));
}

static void refreshControls() {
    if (!g_set) return;
    g_ctlLock = true;
    int e = g_selEl;
    if (isTextEl(e) && ELEM[e].defText) SetWindowTextW(g_edText, lookText(e));
    int idx = 0;
    if (g_look[e].font[0])
        for (int i = 0; i < g_fontCount; ++i)
            if (!_wcsicmp(g_fontNames[i], g_look[e].font)) { idx = i + 1; break; }
    dropSetSel(&g_fontDrop, idx, false);
    g_ctlLock = false;
    updateHexEdit();
    layoutControls();
}

static void selectElement(int e) {
    g_selEl = e;
    syncHsvFrom(lookColor(e).GetValue());
    refreshControls();
    settingsTips(g_set);
    InvalidateRect(g_set, nullptr, FALSE);
}

static void frRepaint();
static void lookChanged(bool fonts) {
    InterlockedIncrement(&g_lookGen);
    frRepaint();
    if (fonts) makeOverlayFonts();
    g_dirty = true;
    renderOverlay();
    if (g_set) InvalidateRect(g_set, nullptr, FALSE);
}

static void setSelColor(ARGB c, bool updateHex) {
    g_look[g_selEl].hasColor = 1;
    g_look[g_selEl].color = c;
    if (updateHex) updateHexEdit();
    lookChanged(false);
}

static bool clipSet(const wchar_t* s) {
    if (!OpenClipboard(g_set)) return false;
    EmptyClipboard();
    size_t n = (wcslen(s) + 1) * sizeof(wchar_t);
    HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, n);
    if (h) {
        memcpy(GlobalLock(h), s, n);
        GlobalUnlock(h);
        SetClipboardData(CF_UNICODETEXT, h);
    }
    CloseClipboard();
    return h != nullptr;
}

static bool clipGet(wchar_t* out, size_t n) {
    out[0] = 0;
    if (!OpenClipboard(g_set)) return false;
    HANDLE h = GetClipboardData(CF_UNICODETEXT);
    if (h) {
        const wchar_t* p = (const wchar_t*)GlobalLock(h);
        if (p) {
            wcsncpy(out, p, n - 1);
            out[n - 1] = 0;
        }
        GlobalUnlock(h);
    }
    CloseClipboard();
    return out[0] != 0;
}

// готовые стили
struct PresetCol { int e; ARGB c; };

static void applyPreset(int i) {
    for (int e = 0; e < E_COUNT; ++e) lookReset(e);
    auto col = [](int e, ARGB c) {
        if (e == E_TITLE || e == E_BY) return;  // фирменные - не трогаем
        g_look[e].hasColor = 1;
        g_look[e].color = c;
    };
    switch (i) {
    case 1:  // Неон
        col(E_TITLE, 0xFF2DE2E6); col(E_BY, 0xFFFF4FD8); col(E_HINT, 0xFF9AA0FF); col(E_DIGITS, 0xFFEFFFFF);
        col(E_TENTHS, 0xFFFF4FD8); col(E_START, 0xFF9AA0FF); col(E_BG, 0xF00A0612); col(E_BORDER, 0x80FF4FD8);
        col(E_BAR, 0xFF2DE2E6); col(E_TRACK, 0xFF2A1E3A); col(E_WARN, 0xFFFFE14F); col(E_GO, 0xFF39FF88);
        col(E_ST1, 0xFF2DE2E6); col(E_ST2, 0xFFFF4FD8); col(E_ST3, 0xFF9B5CFF); col(E_ST4, 0xFFFFE14F);
        col(E_GEAR, 0xFF2DE2E6);
        col(E_FRBTN, 0xFF2DE2E6);
        break;
    case 2:  // Минимал
        col(E_TITLE, 0xFFB8C0CC); col(E_DIGITS, 0xFFFFFFFF); col(E_BG, 0xD8101318); col(E_BORDER, 0x00000000);
        col(E_BAR, 0xFFFFFFFF); col(E_TRACK, 0xFF2A2F3A); col(E_ST1, 0x00000000); col(E_ST2, 0x00000000);
        col(E_ST3, 0x00000000); col(E_ST4, 0x00000000);
        break;
    case 3:  // Ретро
        col(E_TITLE, 0xFFFFCF7A); col(E_BY, 0xFFB08A5A); col(E_HINT, 0xFFB08A5A); col(E_DIGITS, 0xFFFFE6B3);
        col(E_TENTHS, 0xFFFF8A3D); col(E_START, 0xFFB08A5A); col(E_BG, 0xF51B1410); col(E_BORDER, 0x60FFCF7A);
        col(E_BAR, 0xFFFF8A3D); col(E_TRACK, 0xFF3A2A1E); col(E_WARN, 0xFFFFCF7A); col(E_GO, 0xFF8FD16A);
        col(E_ST1, 0xFFFF8A3D); col(E_ST2, 0xFFFFCF7A); col(E_ST3, 0xFFE85D3A); col(E_ST4, 0xFF8FD16A);
        col(E_GEAR, 0xFFFFCF7A);
        col(E_FRBTN, 0xFFFFCF7A);
        wcscpy(g_look[E_DIGITS].font, L"Consolas");
        wcscpy(g_look[E_TENTHS].font, L"Consolas");
        break;
    case 4:  // Контраст
        col(E_TITLE, 0xFFFFFFFF); col(E_BY, 0xFFCCCCCC); col(E_HINT, 0xFFCCCCCC); col(E_DIGITS, 0xFFFFFFFF);
        col(E_TENTHS, 0xFFFFFFFF); col(E_START, 0xFFFFFFFF); col(E_BG, 0xFF000000); col(E_BORDER, 0xA0FFFFFF);
        col(E_BAR, 0xFFFFFFFF); col(E_TRACK, 0xFF333333); col(E_WARN, 0xFFFFD000); col(E_GO, 0xFF00FF6A);
        g_look[E_DIGITS].size = 112;
        break;
    }
}

static void pendFromCurrent(Pending& p) {
    for (int i = 0; i < A_COUNT; ++i) { p.mods[i] = g_act[i].mods; p.vk[i] = g_act[i].vk; }
    p.target = cfg.target;
    p.sound = cfg.sound;
    p.autostart = autostartEnabled();
    p.theme = cfg.theme;
    p.scale = cfg.scale;
    p.opacity = cfg.opacity;
    p.soundStyle = cfg.soundStyle;
    p.volume = cfg.volume;
    p.flashGo = cfg.flashGo;
    p.gameOnly = cfg.gameOnly;
    p.compact = cfg.compact;
    p.quickPos = cfg.quickPos;
    p.lang = cfg.lang;
    p.splash = cfg.splash;
}

static void startCapture(int i) {
    g_cap = i;
    g_capErr[0] = 0;
    unregisterHotkeys();  // иначе глобальные сочетания не дойдут до окна
    SetFocus(g_set);
    InvalidateRect(g_set, nullptr, FALSE);
}

static void endCapture() {
    if (g_cap < 0) return;
    g_cap = -1;
    wchar_t failed[256];
    registerHotkeys(failed, 256);  // вернуть действующие (примененные) сочетания
    if (g_set) InvalidateRect(g_set, nullptr, FALSE);
}

// Живой предпросмотр: тема, размер и прозрачность сразу видны на оверлее
static void previewVisual() {
    bool themeChanged = cfg.theme != g_pend.theme;
    cfg.theme = g_pend.theme;
    cfg.opacity = g_pend.opacity;
    if (cfg.compact != g_pend.compact) {
        int cx = cfg.x + W / 2;
        cfg.compact = g_pend.compact;
        makeOverlayFonts();
        cfg.x = cx - px(baseW()) / 2;
        layout();
    }
    if (cfg.scale != g_pend.scale) setScaleCenteredRaw(g_pend.scale);
    else renderOverlay();
    (void)themeChanged;  // подсказки оверлея всегда темные, как сам оверлей
    if (themeChanged && g_set) {
        tipTheme(g_setTip, spal().dark);
        setWindowFrameTheme(g_set, spal());
        applyCtlTheme();
        InvalidateRect(g_set, nullptr, FALSE);
    }
}

static void revertVisual() {
    g_pend.theme = g_snap.theme;
    g_pend.opacity = g_snap.opacity;
    g_pend.scale = g_snap.scale;
    g_pend.compact = g_snap.compact;
    if (g_lang != cfg.lang) {
        g_pend.lang = g_snap.lang;
        g_lang = cfg.lang;
        langChanged();
    }
    buildSounds(cfg.soundStyle, cfg.volume);
    memcpy(g_look, g_snapLook, sizeof(g_look));
    makeOverlayFonts();
    previewVisual();
}

static void commitSettings() {
    for (int i = 0; i < A_COUNT; ++i) {
        g_act[i].mods = g_pend.mods[i];
        g_act[i].vk = g_pend.vk[i];
    }
    cfg.target = g_pend.target;
    cfg.sound = g_pend.sound;
    cfg.soundStyle = g_pend.soundStyle;
    cfg.volume = g_pend.volume;
    cfg.flashGo = g_pend.flashGo;
    cfg.gameOnly = g_pend.gameOnly;
    cfg.quickPos = g_pend.quickPos;
    cfg.lang = g_pend.lang;
    g_lang = cfg.lang;
    cfg.splash = g_pend.splash;
    buildSounds(cfg.soundStyle, cfg.volume);
    previewVisual();
    if ((bool)g_pend.autostart != autostartEnabled()) setAutostart(g_pend.autostart != 0);
    cfgSave();
    lookSave();
    wchar_t failed[256];
    registerHotkeys(failed, 256);
    if (failed[0]) swprintf(g_capErr, 200, T(L"Заняты другой программой: %ls - назначьте другие"), failed);
    else g_capErr[0] = 0;
    g_snap = g_pend;
    memcpy(g_snapLook, g_look, sizeof(g_look));
    g_dirty = true;
    renderOverlay();
    logLine(L"настройки применены");
}

static void setPage(int p) {
    endCapture();
    if (p != g_page) g_pageT = GetTickCount64();
    g_page = p;
    animKick();
    layoutControls();
    settingsTips(g_set);
    InvalidateRect(g_set, nullptr, FALSE);
}

static void dragUpdate(POINT pt) {
    if (g_drag == W_SCALE) {
        g_pend.scale = sliderValue(g_rcScale, pt.x, 60, 400);
        previewVisual();
    } else if (g_drag == W_OPAC) {
        g_pend.opacity = sliderValue(g_rcOpac, pt.x, 30, 100);
        previewVisual();
    } else if (g_drag == W_VOLUME) {
        g_pend.volume = sliderValue(g_rcVolume, pt.x, 0, 100);
        InvalidateRect(g_set, nullptr, FALSE);
    } else if (g_drag == W_ELSIZE) {
        g_look[g_selEl].size = sliderValue(g_rcElSize, pt.x, 40, 250);
        lookChanged(true);
    } else if (g_drag == W_WHEEL) {
        REAL R = g_rcWheel.Width / 2;
        double dx = pt.x - (g_rcWheel.X + R), dy = pt.y - (g_rcWheel.Y + R);
        double d = sqrt(dx * dx + dy * dy);
        g_ss = min(1.0, d / R);
        if (d > 0.5) {
            g_hh = atan2(dy, dx) * 180.0 / 3.14159265358979;
            if (g_hh < 0) g_hh += 360;
        }
        if (g_vv < 0.05) g_vv = 1;  // из черного сразу в цвет
        setSelColor(hsvArgb(), true);
    } else if (g_drag == W_VAL) {
        double t = (pt.y - g_rcVal.Y) / g_rcVal.Height;
        g_vv = 1 - max(0.0, min(1.0, t));
        setSelColor(hsvArgb(), true);
    } else if (g_drag == W_ALPHA) {
        double t = (pt.y - g_rcAlpha.Y) / g_rcAlpha.Height;
        g_aa = (int)lround(255 * (1 - max(0.0, min(1.0, t))));
        setSelColor(hsvArgb(), true);
    } else if (g_drag == W_EYE) {
        POINT sp;
        GetCursorPos(&sp);
        HDC sdc = GetDC(nullptr);
        COLORREF c = GetPixel(sdc, sp.x, sp.y);
        ReleaseDC(nullptr, sdc);
        if (c != CLR_INVALID) {
            ARGB a = Color::MakeARGB(255, GetRValue(c), GetGValue(c), GetBValue(c));
            syncHsvFrom(a);
            setSelColor(a, true);
        }
    }
}

// Язык сменился: обновить все, что нарисовано не нами (заголовок окна, подсказки, списки, трей, оверлей)
static void langChanged() {
    if (g_set) {
        SetWindowTextW(g_set, T(L"Lockstep - настройки"));
        g_ctlLock = true;
        if (g_cbFont) InvalidateRect(g_cbFont, nullptr, FALSE);
        g_ctlLock = false;
        refreshControls();
        settingsTips(g_set);
        InvalidateRect(g_set, nullptr, FALSE);
    }
    trayTip();
    makeOverlayFonts();
    g_dirty = true;
    renderOverlay();
}

static void settingsClick(HWND w, int id, POINT pt) {
    if (g_cap >= 0 && id != W_CHIP0 + g_cap) endCapture();
    if (id >= W_TAB0 && id < W_TAB0 + PG_COUNT) { setPage(id - W_TAB0); return; }
    if (id >= W_ACC0 && id < W_ACC0 + 60) { accountClick(id - W_ACC0); return; }
    if (id >= W_CHIP0 && id < W_CHIP0 + A_COUNT) {
        int i = id - W_CHIP0;
        if (g_cap == i) endCapture();
        else startCapture(i);
        return;
    }
    if (id >= W_EL0 && id < W_EL0 + E_COUNT) { selectElement(id - W_EL0); return; }
    if (id >= W_SW0 && id < W_SW0 + 16) {
        int k = id - W_SW0;
        ARGB c = k >= 8 ? PALETTE[k - 8] : g_recent[k];
        if (c) {
            syncHsvFrom(c);
            setSelColor(c, true);
        }
        return;
    }
    if (id >= W_PRE0 && id < W_PRE0 + 5) {
        applyPreset(id - W_PRE0);
        syncHsvFrom(lookColor(g_selEl).GetValue());
        refreshControls();
        lookChanged(true);
        setMsg(L"Стиль применен для предпросмотра - нажмите \"Применить\"");
        return;
    }
    switch (id) {
    case W_SEG0: case W_SEG0 + 1: case W_SEG0 + 2: case W_SEG0 + 3: g_pend.target = (id - W_SEG0) * 15; break;
    case W_STEPM: g_pend.target = (g_pend.target + 59) % 60; break;
    case W_STEPP: g_pend.target = (g_pend.target + 1) % 60; break;
    case W_SOUND: g_pend.sound = !g_pend.sound; break;
    case W_FLASH: g_pend.flashGo = !g_pend.flashGo; break;
    case W_GAMEONLY: g_pend.gameOnly = !g_pend.gameOnly; break;
    case W_QUICKPOS: g_pend.quickPos = !g_pend.quickPos; break;
    case W_COMPACT:
        g_pend.compact = !g_pend.compact;
        previewVisual();
        break;
    case W_SNDSTYLE0: case W_SNDSTYLE0 + 1: case W_SNDSTYLE0 + 2: case W_SNDSTYLE0 + 3: case W_SNDSTYLE0 + 4:
    case W_SNDSTYLE0 + 5: case W_SNDSTYLE0 + 6: case W_SNDSTYLE0 + 7: case W_SNDSTYLE0 + 8:
        g_pend.soundStyle = id - W_SNDSTYLE0;
        buildSounds(g_pend.soundStyle, g_pend.volume);
        playTick(true);
        break;
    case W_TESTSND:
        // демо: 3 коротких и длинный, как перед стартом
        buildSounds(g_pend.soundStyle, g_pend.volume);
        g_demoStep = 0;
        playTick(false);
        SetTimer(w, 2, 450, nullptr);
        break;
    case W_AUTO: g_pend.autostart = !g_pend.autostart; break;
    case W_LOOKSEC0:
    case W_LOOKSEC1:
    case W_LOOKSEC2: {
        int sec = id - W_LOOKSEC0;
        g_lookSec = g_lookSec == sec ? -1 : sec;  // повторное нажатие - свернуть
        if (g_lookSec >= 0 && elSec(g_selEl) != g_lookSec) selectElement(g_lookSec == 2 ? E_FL_NICK : g_lookSec == 1 ? E_FR_NICK : E_HINT);
        if (g_lookSec == 1 && !friendsPanelWnd()) setMsg(L"Оверлей друзей сейчас скрыт - покажите его, чтобы видеть изменения");
        if (g_lookSec == 2) setMsg(L"Изменения видны в окне \"Друзья\"");
        InvalidateRect(w, nullptr, FALSE);
        break;
    }
    case W_MYSTYLES:
        showMyStyles(w);
        break;
    case W_THEME0:
    case W_THEME1:
        g_pend.theme = id - W_THEME0;
        previewVisual();
        syncHsvFrom(lookColor(g_selEl).GetValue());
        updateHexEdit();
        break;
    case W_SCALE: case W_OPAC: case W_ELSIZE: case W_WHEEL: case W_VAL: case W_ALPHA: case W_EYE: case W_VOLUME:
        g_drag = id;
        SetCapture(w);
        if (id == W_EYE) SetCursor(LoadCursorW(nullptr, IDC_CROSS));
        else dragUpdate(pt);
        break;
    case W_BOLD:
        g_look[g_selEl].bold = !g_look[g_selEl].bold;
        lookChanged(true);
        break;
    case W_ITALIC:
        g_look[g_selEl].italic = !g_look[g_selEl].italic;
        lookChanged(true);
        break;
    case W_ELRESET:
        lookReset(g_selEl);
        syncHsvFrom(lookColor(g_selEl).GetValue());
        refreshControls();
        lookChanged(true);
        break;
    case W_CCOPY: {
        wchar_t h[16];
        formatHex(lookColor(g_selEl).GetValue(), h, 16);
        clipSet(h);
        setMsg(L"Код цвета скопирован");
        break;
    }
    case W_CPASTE: {
        wchar_t buf[64];
        ARGB c;
        if (clipGet(buf, 64) && parseHex(buf, c)) {
            syncHsvFrom(c);
            setSelColor(c, true);
            pushRecent(c);
        } else {
            setMsg(L"В буфере нет кода цвета вида #ff0000", true);
        }
        break;
    }
    case W_ALLFONT:
    case W_ALLSTYLE:
        if (!isTextEl(g_selEl)) { setMsg(L"Выберите текстовый элемент слева", true); break; }
        for (int e = 0; e < E_TEXT_COUNT; ++e) {
            if (isLockedEl(e) || elSec(e) != elSec(g_selEl)) continue;
            if (id == W_ALLFONT) wcscpy(g_look[e].font, g_look[g_selEl].font);
            else {
                g_look[e].size = g_look[g_selEl].size;
                g_look[e].bold = g_look[g_selEl].bold;
                g_look[e].italic = g_look[g_selEl].italic;
            }
        }
        lookChanged(true);
        setMsg(id == W_ALLFONT ? L"Шрифт применен ко всему тексту" : L"Размер и стиль применены ко всему тексту");
        break;
    case W_ALLCOLOR: {
        ARGB c = lookColor(g_selEl).GetValue();
        for (int e = 0; e < E_TEXT_COUNT; ++e) {
            if (isLockedEl(e) || elSec(e) != elSec(g_selEl)) continue;
            g_look[e].hasColor = 1;
            g_look[e].color = c;
        }
        lookChanged(false);
        setMsg(L"Цвет применен ко всему тексту");
        break;
    }
    case W_COPYSTYLE: {
        static wchar_t code[12000];
        styleToCode(code, 12000, g_lookSec >= 0 ? g_lookSec : elSec(g_selEl));  // помечаем раздел - для переноса в другой
        clipSet(code);
        setMsg(L"Код стиля скопирован - отправьте его друзьям");
        break;
    }
    case W_PASTESTYLE:
        showPasteStyle(w);
        break;
    case W_WMIN:
        ShowWindow(w, SW_MINIMIZE);
        break;
    case W_TUTNEXT:
        if (g_tut + 1 >= TUT_N) tutEnd();
        else tutGo(g_tut + 1);
        break;
    case W_TUTBACK: tutGo(g_tut - 1); break;
    case W_TUTSKIP: tutEnd(); break;
    case W_TUTBLOCK: break;
    case W_LANG0:
    case W_LANG1:
    case W_LANG2:
        g_pend.lang = id - W_LANG0;
        if (g_lang != g_pend.lang) {
            g_lang = g_pend.lang;  // предпросмотр; "Отмена" вернет прежний
            langChanged();
        }
        break;
    case W_SPLASH: g_pend.splash = !g_pend.splash; break;
    case W_RESYNCBTN:
        InterlockedExchange(&g_synced, 0);
        InterlockedExchange(&g_syncing, 1);
        SetEvent(g_wake);
        break;
    case W_TUTSTART:
        tutStart();
        break;
    case W_FEEDBACK:
        showFeedbackDialog(w);
        break;
    case W_FRIENDS:
        showFriends();
        break;
    case W_PROFILE:
        showProfileDialog(w);
        InvalidateRect(w, nullptr, FALSE);
        break;
    case W_UPDBTN:
#ifndef TEST_BUILD
        if (g_updState == UPD_AVAILABLE || g_updState == UPD_FAILED) updDownload();
        else updCheck(true);
#endif
        break;
    case W_OPENDIR: {
        wchar_t args[MAX_PATH + 16];
        swprintf(args, MAX_PATH + 16, L"/select,\"%ls\"", g_cfgPath);
        ShellExecuteW(nullptr, L"open", L"explorer.exe", args, nullptr, SW_SHOWNORMAL);
        break;
    }
    case W_DEF:
        if (g_page == PG_KEYS) {
            for (int i = 0; i < A_COUNT; ++i) { g_pend.mods[i] = g_act[i].defMods; g_pend.vk[i] = g_act[i].defVk; }
        } else if (g_page == PG_TIMER) {
            g_pend.target = 0;
            g_pend.sound = 0;
            g_pend.opacity = 92;
            g_pend.soundStyle = 0;
            g_pend.volume = 70;
            g_pend.compact = 0;
            previewVisual();
        } else if (g_page == PG_LOOK) {
            for (int e = 0; e < E_COUNT; ++e) lookReset(e);
            g_pend.theme = 0;
            previewVisual();
            syncHsvFrom(lookColor(g_selEl).GetValue());
            refreshControls();
            lookChanged(true);
        } else {
            g_pend.autostart = 0;
            g_pend.flashGo = 1;
            g_pend.gameOnly = 0;
            g_pend.quickPos = 0;
        }
        setMsg(L"Сброшено на этой вкладке - нажмите \"Применить\"");
        break;
    case W_CANCEL:
        SendMessageW(w, WM_CLOSE, 0, 0);
        return;
    case W_APPLY:
        commitSettings();
        setMsg(L"Применено");
        break;
    case W_SAVE:
        commitSettings();
        DestroyWindow(w);
        return;
    }
    InvalidateRect(w, nullptr, FALSE);
}

static bool isModifierVk(UINT vk) {
    switch (vk) {
    case VK_SHIFT: case VK_CONTROL: case VK_MENU: case VK_LSHIFT: case VK_RSHIFT:
    case VK_LCONTROL: case VK_RCONTROL: case VK_LMENU: case VK_RMENU: case VK_LWIN: case VK_RWIN:
        return true;
    }
    return false;
}

static void captureKey(UINT vk) {
    int i = g_cap;
    UINT mods = (GetKeyState(VK_CONTROL) < 0 ? MOD_CONTROL : 0) | (GetKeyState(VK_MENU) < 0 ? MOD_ALT : 0) |
                (GetKeyState(VK_SHIFT) < 0 ? MOD_SHIFT : 0);
    if (!mods && vk == VK_ESCAPE) { endCapture(); return; }
    if (!mods && (vk == VK_BACK || vk == VK_DELETE)) {
        g_pend.vk[i] = 0;
        g_pend.mods[i] = 0;
        endCapture();
        return;
    }
    if (!mods && !(vk >= VK_F1 && vk <= VK_F24)) {
        wcscpy(g_capErr, L"Нужен Ctrl, Alt или Shift - без них можно только F1-F24");
        InvalidateRect(g_set, nullptr, FALSE);
        return;
    }
    for (int j = 0; j < A_COUNT; ++j)
        if (j != i && g_pend.vk[j] == vk && g_pend.mods[j] == mods) {
            swprintf(g_capErr, 200, T(L"Это сочетание уже у действия \"%ls\""), T(g_act[j].label));
            InvalidateRect(g_set, nullptr, FALSE);
            return;
        }
    g_pend.vk[i] = vk;
    g_pend.mods[i] = mods;
    g_capErr[0] = 0;
    endCapture();
}

static LRESULT CALLBACK setProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_MOUSEWHEEL) {  // колесико, пока открыт список шрифтов/категорий - листаем его, где бы ни был фокус
        if (g_fontDrop.list) return SendMessageW(g_fontDrop.list, msg, wp, lp);
        if (g_fbDrop.list) return SendMessageW(g_fbDrop.list, msg, wp, lp);
    }
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(w, &ps);
        RECT rc;
        GetClientRect(w, &rc);
        HDC mdc = CreateCompatibleDC(hdc);
        HBITMAP bmp = CreateCompatibleBitmap(hdc, rc.right, rc.bottom);
        HGDIOBJ old = SelectObject(mdc, bmp);
        {
            Graphics g(mdc);
            g.SetSmoothingMode(SmoothingModeAntiAlias);
            g.SetPixelOffsetMode(PixelOffsetModeHalf);
            g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
            UI u = {&g, UI_PAINT, {-1, -1}, W_NONE};
            settingsUI(u, rc.right, rc.bottom);
        }
        BitBlt(hdc, 0, 0, rc.right, rc.bottom, mdc, 0, 0, SRCCOPY);
        SelectObject(mdc, old);
        DeleteObject(bmp);
        DeleteDC(mdc);
        EndPaint(w, &ps);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_NCCALCSIZE:
        if (wp) return 0;  // без рамки и заголовка
        break;
    case WM_NCACTIVATE:
        return DefWindowProcW(w, msg, wp, -1);  // не перерисовывать системную шапку
    case WM_TIMER:
        if (wp == 2) {  // демо звука
            ++g_demoStep;
            if (g_demoStep < 3) playTick(false);
            else {
                playTick(true);
                KillTimer(w, 2);
            }
            return 0;
        }
        if (wp == 4) {  // удержание "-"/"+" у секунды старта
            if (!g_stepHold) { KillTimer(w, 4); return 0; }
            ULONGLONG now = GetTickCount64(), held = now - g_stepHoldT;
            if (held < 400) return 0;  // короткое нажатие - один шаг
            // интервал плавно сокращается со 180 до 45 мс за 2 с удержания
            double k = min(1.0, (held - 400) / 2000.0);
            ULONGLONG iv = (ULONGLONG)(180 - 135 * k * (2 - k));
            if (now - g_stepLast >= iv) {
                g_stepLast = now;
                g_pend.target = (g_pend.target + (g_stepHold == W_STEPP ? 1 : 59)) % 60;
                InvalidateRect(w, nullptr, FALSE);
            }
            return 0;
        }
        if (wp == 3) {  // кадр анимации
            if (!animStep(g_page) && g_tut < 0) KillTimer(w, 3);  // в обучении рамка пульсирует
            InvalidateRect(w, nullptr, FALSE);
            return 0;
        }
        InvalidateRect(w, nullptr, FALSE);  // живой статус NTP и сообщения
        return 0;
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORLISTBOX: {
        const Pal& P = spal();
        HDC dc = (HDC)wp;
        SetTextColor(dc, cref(P.text));
        SetBkColor(dc, cref(P.chip));
        return (LRESULT)g_ctlBrush;
    }
    case WM_MEASUREITEM: {
        MEASUREITEMSTRUCT* m = (MEASUREITEMSTRUCT*)lp;
        if (m->CtlType == ODT_COMBOBOX) {
            m->itemHeight = (UINT)SF(24);
            return TRUE;
        }
        break;
    }
    case WM_DRAWITEM: {
        DRAWITEMSTRUCT* d = (DRAWITEMSTRUCT*)lp;
        if (d->CtlType != ODT_COMBOBOX) break;
        const Pal& P = spal();
        bool sel = (d->itemState & ODS_SELECTED) && !(d->itemState & ODS_COMBOBOXEDIT);
        HBRUSH br = CreateSolidBrush(cref(sel ? P.accent : P.chip));
        FillRect(d->hDC, &d->rcItem, br);
        DeleteObject(br);
        if ((int)d->itemID < 0) return TRUE;
        wchar_t name[96] = L"";
        SendMessageW(d->hwndItem, CB_GETLBTEXT, d->itemID, (LPARAM)name);
        HFONT f = d->itemID == 0 ? nullptr
                                 : CreateFontW(-(int)SF(15), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_PRECIS,
                                               CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, name);
        HGDIOBJ of = SelectObject(d->hDC, f ? f : g_ctlFont);
        SetBkMode(d->hDC, TRANSPARENT);
        SetTextColor(d->hDC, cref(sel ? P.onAccent : P.text));
        RECT r = d->rcItem;
        r.left += (int)SF(8);
        DrawTextW(d->hDC, name, -1, &r, DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS);
        SelectObject(d->hDC, of);
        if (f) DeleteObject(f);
        return TRUE;
    }
    case WM_COMMAND: {
        if (g_ctlLock) break;
        HWND src = (HWND)lp;
        int code = HIWORD(wp);
        if (src == g_edText && code == EN_CHANGE) {
            wchar_t t[96];
            GetWindowTextW(g_edText, t, 96);
            Look& l = g_look[g_selEl];
            if (ELEM[g_selEl].defText && (!wcscmp(t, ELEM[g_selEl].defText) || !wcscmp(t, T(ELEM[g_selEl].defText)))) l.text[0] = 0;
            else wcscpy(l.text, t);
            lookChanged(false);
            return 0;
        }
        if (src == g_edHex && code == EN_CHANGE) {
            wchar_t t[32];
            GetWindowTextW(g_edHex, t, 32);
            ARGB c;
            if (parseHex(t, c)) {
                syncHsvFrom(c);
                setSelColor(c, false);
            }
            return 0;
        }
        if ((src == g_edText || src == g_edHex) && (code == EN_SETFOCUS || code == EN_KILLFOCUS)) {
            InvalidateRect(w, nullptr, FALSE);  // подсветка рамки поля
            return 0;
        }
        break;
    }
    case WM_MOUSEMOVE: {
        POINT pt = {(short)LOWORD(lp), (short)HIWORD(lp)};
        if (g_drag) {
            dragUpdate(pt);
            return 0;
        }
        int id = settingsHit(w, pt);
        if (id != g_hover) {
            g_hover = id;
            animKick();
            InvalidateRect(w, nullptr, FALSE);
        }
        TRACKMOUSEEVENT tme = {sizeof(tme), TME_LEAVE, w, 0};
        TrackMouseEvent(&tme);
        return 0;
    }
    case WM_MOUSELEAVE:
        if (g_hover) {
            g_hover = W_NONE;
            animKick();
            InvalidateRect(w, nullptr, FALSE);
        }
        return 0;
    case WM_LBUTTONDOWN: {
        POINT pt = {(short)LOWORD(lp), (short)HIWORD(lp)};
        int id = settingsHit(w, pt);
        if (id == W_NONE || id == W_TUTBLOCK) {
            // пустое место - тянем окно, как за заголовок
            endCapture();
            SetFocus(w);
            ReleaseCapture();
            SendMessageW(w, WM_NCLBUTTONDOWN, HTCAPTION, 0);
            return 0;
        }
        SetFocus(w);
        if (id != g_pressId) g_pressA = 0;
        g_pressId = id;
        g_pressDown = true;
        animKick();
        if (id == W_STEPM || id == W_STEPP) {  // удержание: повтор с разгоном
            settingsClick(w, id, pt);
            g_stepHold = id;
            g_stepHoldT = g_stepLast = GetTickCount64();
            SetCapture(w);
            SetTimer(w, 4, 15, nullptr);
            return 0;
        }
        if (id == W_WCLOSE) {  // окно закрываем после отпускания, чтобы было видно нажатие
            SetCapture(w);
            return 0;
        }
        settingsClick(w, id, pt);
        return 0;
    }
    case WM_LBUTTONUP:
        if (g_stepHold) {
            g_stepHold = 0;
            KillTimer(w, 4);
            ReleaseCapture();
        }
        if (g_pressDown) {
            g_pressDown = false;
            animKick();
            if (g_pressId == W_WCLOSE) {
                ReleaseCapture();
                POINT pt = {(short)LOWORD(lp), (short)HIWORD(lp)};
                if (settingsHit(w, pt) == W_WCLOSE) PostMessageW(w, WM_CLOSE, 0, 0);
                return 0;
            }
        }
        if (g_drag) {
            int d = g_drag;
            g_drag = W_NONE;
            ReleaseCapture();
            if (d == W_WHEEL || d == W_VAL || d == W_ALPHA || d == W_EYE) pushRecent(lookColor(g_selEl).GetValue());
            if (d == W_VOLUME) {
                buildSounds(g_pend.soundStyle, g_pend.volume);
                playTick(true);
            }
            InvalidateRect(w, nullptr, FALSE);
        }
        return 0;
    case WM_CAPTURECHANGED:
        g_drag = W_NONE;
        if (g_stepHold) {
            g_stepHold = 0;
            KillTimer(w, 4);
        }
        return 0;
    case WM_SETCURSOR:
        if (g_drag == W_EYE) {
            SetCursor(LoadCursorW(nullptr, IDC_CROSS));
            return TRUE;
        }
        if (LOWORD(lp) == HTCLIENT && (HWND)wp == w) {
            POINT pt;
            GetCursorPos(&pt);
            ScreenToClient(w, &pt);
            int id = settingsHit(w, pt);
            bool clickable = id != W_NONE && !(id >= W_HELPKEYS && id < W_SEG0);
            SetCursor(LoadCursorW(nullptr, id == W_WHEEL ? IDC_CROSS : (clickable ? IDC_HAND : IDC_ARROW)));
            return TRUE;
        }
        break;
    case WM_KEYDOWN:
    case WM_SYSKEYDOWN:
        if (g_cap >= 0) {
            UINT vk = (UINT)wp;
            if (isModifierVk(vk)) InvalidateRect(w, nullptr, FALSE);  // показать "Ctrl + Alt + ..."
            else captureKey(vk);
            return 0;
        }
        if (msg == WM_KEYDOWN && g_tut >= 0) {
            if (wp == VK_ESCAPE) tutEnd();
            else if (wp == VK_RIGHT || wp == VK_RETURN || wp == VK_SPACE) settingsClick(w, W_TUTNEXT, POINT{0, 0});
            else if (wp == VK_LEFT && g_tut > 0) tutGo(g_tut - 1);
            return 0;
        }
        if (msg == WM_KEYDOWN && wp == VK_ESCAPE) {
            SendMessageW(w, WM_CLOSE, 0, 0);
            return 0;
        }
        break;
    case WM_KEYUP:
    case WM_SYSKEYUP:
        if (g_cap >= 0) {
            InvalidateRect(w, nullptr, FALSE);
            return 0;
        }
        break;
    case WM_CHAR:
    case WM_SYSCHAR:
        if (g_cap >= 0) return 0;
        break;
    case WM_SYSCOMMAND:
        if (g_cap >= 0 && (wp & 0xFFF0) == SC_KEYMENU) return 0;  // Alt не должен открывать меню окна
        break;
    case WM_KILLFOCUS:
        endCapture();
        return 0;
    case WM_CLOSE:
        endCapture();
        revertVisual();  // "Отмена": непримененные изменения откатываются
        DestroyWindow(w);
        return 0;
    case WM_DESTROY:
        if (g_tut >= 0) tutEnd();
        KillTimer(w, 1);
        KillTimer(w, 3);
        KillTimer(w, 4);
        g_set = nullptr;
        g_edText = g_edHex = g_cbFont = nullptr;
        g_fontDrop.field = g_fontDrop.list = nullptr;
        g_cap = -1;
        g_drag = W_NONE;
        g_hover = W_NONE;
        if (g_setTip) {
            DestroyWindow(g_setTip);
            g_setTip = nullptr;
        }
        {
            wchar_t failed[256];
            registerHotkeys(failed, 256);
        }
        renderOverlay();
        return 0;
    }
    return DefWindowProcW(w, msg, wp, lp);
}


// --- имя и никнейм (по желанию) ---
// Небольшое окно: два поля, "Сохранить" и "Пропустить". Показывается при первом запуске и из настроек.
// Изменение пишется в лог и отправляется в статистику событием "profile".
static DWORD WINAPI statsProfileThread(LPVOID) {
    statsSend("profile");
    return 0;
}

static void profileClean(wchar_t* s) {
    // без управляющих символов и лишних пробелов по краям, не длиннее 32
    wchar_t t[40];
    int n = 0;
    for (const wchar_t* p = s; *p && n < 32; ++p)
        if (*p >= 0x20 && *p != 0x7F) t[n++] = *p;
    t[n] = 0;
    wchar_t* b = t;
    while (*b == L' ') ++b;
    int len = (int)wcslen(b);
    while (len > 0 && b[len - 1] == L' ') b[--len] = 0;
    wcscpy(s, b);
}

static void profileSave(const wchar_t* name, const wchar_t* nick) {
    wchar_t n[40], k[40];
    wcsncpy(n, name, 39); n[39] = 0;
    wcsncpy(k, nick, 39); k[39] = 0;
    profileClean(n);
    profileClean(k);
    bool changed = wcscmp(n, g_profName) || wcscmp(k, g_profNick);
    wcscpy(g_profName, n);
    wcscpy(g_profNick, k);
    CreateDirectoryW(g_cfgDir, nullptr);
    WritePrivateProfileStringW(L"profile", L"name", g_profName, g_cfgPath);
    WritePrivateProfileStringW(L"profile", L"nick", g_profNick, g_cfgPath);
    WritePrivateProfileStringW(L"profile", L"asked", L"1", g_cfgPath);
    if (changed) {
        logLine(L"профиль: имя \"%ls\", никнейм \"%ls\"", g_profName, g_profNick);
        accNickChanged();
        if (g_statsUrl[0]) CloseHandle(CreateThread(nullptr, 0, statsProfileThread, nullptr, 0, nullptr));
    }
}

static HWND g_prof, g_profEdName, g_profEdNick;
static HFONT g_profFont;
static HBRUSH g_profBrush;
static int g_profHover = 0, g_profDpi = 96;
static bool g_profDone = false, g_profCanCancel = false;
static const wchar_t* g_profErr[2];  // ошибки полей: 0 - имя, 1 - никнейм (nullptr - все хорошо)
static REAL PS(REAL v) { return v * g_profDpi / 96.0f; }
static const int PROF_W = 460, PROF_H = 352;

// Оформление своих диалогов без системной рамки: тонкая обводка, акцентная полоска сверху и кнопка-крестик
static RectF dlgCloseRect(int w) { return RectF(PS(w - 44), PS(12), PS(30), PS(30)); }
static void dlgChrome(Graphics& g, const Pal& P, int w, int h, bool showClose, bool closeHot) {
    // рамка окна "Стекло": тонкая, ярче сверху и гаснет книзу
    LinearGradientBrush fb(PointF(0, -1), PointF(0, PS(h) + 1), P.dark ? Color(60, 255, 255, 255) : Color(50, 0, 0, 0),
                           P.dark ? Color(14, 255, 255, 255) : Color(20, 0, 0, 0));
    Pen bp(&fb, 1.0f);
    g.DrawRectangle(&bp, 0.5f, 0.5f, PS(w) - 1.0f, PS(h) - 1.0f);
    if (!showClose) return;
    RectF r = dlgCloseRect(w);
    if (closeHot) fillRound(g, withA(P.bad, 200), r, PS(7));
    Pen x(closeHot ? Color(255, 255, 255, 255) : P.muted, PS(1.6f));
    x.SetStartCap(LineCapRound);
    x.SetEndCap(LineCapRound);
    REAL c = PS(5);
    REAL cx = r.X + r.Width / 2, cy = r.Y + r.Height / 2;
    g.DrawLine(&x, cx - c, cy - c, cx + c, cy + c);
    g.DrawLine(&x, cx - c, cy + c, cx + c, cy - c);
}
// окно без рамки: скругление и тень (Windows 11), цвет обводки
static void dlgFrame(HWND w, const Pal& P) {
    int corner = 2;
    DwmSetWindowAttribute(w, 33, &corner, sizeof(corner));
    COLORREF brd = RGB(P.border.GetR(), P.border.GetG(), P.border.GetB());
    DwmSetWindowAttribute(w, 34, &brd, sizeof(brd));
}
enum { PB_SKIP = 1, PB_SAVE = 2, PB_CLOSE = 3 };  // PB_SKIP - "Отмена" (только из настроек)
static RectF profBtn(int b) {
    return b == PB_SAVE ? RectF(PS(PROF_W - 24 - 140), PS(PROF_H - 24 - 38), PS(140), PS(38))
                        : RectF(PS(PROF_W - 24 - 140 - 12 - 120), PS(PROF_H - 24 - 38), PS(120), PS(38));
}

// --- проверка имени и никнейма ---
static bool isLetterW(wchar_t c) {
    return (c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') || (c >= 0x0410 && c <= 0x044F) || c == 0x0401 || c == 0x0451 ||
           (c >= 0x0400 && c <= 0x04FF);  // латиница и кириллица (вкл. казахские буквы)
}
static bool isJunk(const wchar_t* s, const wchar_t* const* list) {
    wchar_t low[40];
    int n = 0;
    for (const wchar_t* p = s; *p && n < 39; ++p) low[n++] = (wchar_t)towlower(*p);
    low[n] = 0;
    for (const wchar_t* const* j = list; *j; ++j)
        if (!wcscmp(low, *j)) return true;
    return false;
}
static bool hasRun(const wchar_t* s, int k) {  // k одинаковых символов подряд
    int run = 1;
    for (const wchar_t* p = s + 1; *p; ++p) {
        run = towlower(*p) == towlower(p[-1]) ? run + 1 : 1;
        if (run >= k) return true;
    }
    return false;
}
static const wchar_t* const JUNK_NICK[] = {L"asd", L"asdf", L"asdasd", L"qwe", L"qwerty", L"qweqwe", L"zxc", L"test", L"tester",
    L"admin", L"user", L"nick", L"nickname", L"name", L"player", L"gamer", L"null", L"none", L"anonymous", L"anon", L"guest",
    L"никнейм", L"ник", L"игрок", L"тест", L"админ", L"гость", L"фыв", L"йцу", L"йцукен", nullptr};
static const wchar_t* const JUNK_NAME[] = {L"asd", L"asdf", L"qwe", L"qwerty", L"test", L"name", L"имя", L"тест", L"фыв", L"йцу",
    L"йцукен", L"нет", L"no", L"none", nullptr};

static const wchar_t* checkNick(const wchar_t* s) {
    int n = (int)wcslen(s);
    if (n == 0) return T(L"Введите никнейм - это обязательно");
    if (n < 3) return T(L"Никнейм: минимум 3 символа");
    if (n > 20) return T(L"Никнейм: максимум 20 символов");
    bool letter = false;
    for (int i = 0; i < n; ++i) {
        wchar_t c = s[i];
        bool sep = c == L'_' || c == L'-' || c == L'.';
        if (c == L' ') return T(L"Никнейм без пробелов");
        if (!isLetterW(c) && !(c >= L'0' && c <= L'9') && !sep) return T(L"Только буквы, цифры и _ - .");
        if (isLetterW(c)) letter = true;
        if (sep && (i == 0 || i == n - 1)) return T(L"Не начинайте и не заканчивайте знаком _ - .");
        if (sep && i > 0 && (s[i - 1] == L'_' || s[i - 1] == L'-' || s[i - 1] == L'.')) return T(L"Два знака подряд нельзя");
    }
    if (!letter) return T(L"Нужна хотя бы одна буква");
    if (hasRun(s, 4)) return T(L"Слишком много одинаковых символов подряд");
    if (isJunk(s, JUNK_NICK)) return T(L"Придумайте настоящий никнейм");
    return nullptr;
}
static const wchar_t* checkName(const wchar_t* s) {
    int n = (int)wcslen(s);
    if (n == 0) return nullptr;  // имя необязательно
    if (n < 2) return T(L"Имя: минимум 2 буквы");
    if (n > 30) return T(L"Имя: максимум 30 символов");
    for (int i = 0; i < n; ++i) {
        wchar_t c = s[i];
        if (!isLetterW(c) && c != L' ' && c != L'-') return T(L"Имя: только буквы, пробел и дефис");
        if ((c == L' ' || c == L'-') && (i == 0 || i == n - 1 || s[i - 1] == L' ' || s[i - 1] == L'-')) return T(L"Проверьте пробелы и дефисы");
    }
    if (hasRun(s, 3)) return T(L"Слишком много одинаковых букв подряд");
    if (isJunk(s, JUNK_NAME)) return T(L"Введите настоящее имя или оставьте поле пустым");
    return nullptr;
}
// "станислав иванов-петров" -> "Станислав Иванов-Петров"
static void capWords(wchar_t* s) {
    bool start = true;
    for (wchar_t* p = s; *p; ++p) {
        if (*p == L' ' || *p == L'-') { start = true; continue; }
        *p = start ? (wchar_t)towupper(*p) : (wchar_t)towlower(*p);
        start = false;
    }
}
static void profValidate() {
    wchar_t n[64], k[64];
    GetWindowTextW(g_profEdName, n, 64);
    GetWindowTextW(g_profEdNick, k, 64);
    profileClean(n);
    profileClean(k);
    g_profErr[0] = checkName(n);
    g_profErr[1] = checkNick(k);
    if (!g_profErr[1]) g_profErr[1] = accNickLocked(k);  // аккаунт: раз в 30 дней
}
static bool profValid() { return !g_profErr[0] && !g_profErr[1]; }

static void profFinish(bool save) {
    if (save) {
        profValidate();
        if (!profValid()) {
            InvalidateRect(g_prof, nullptr, FALSE);
            return;
        }
        wchar_t n[64], k[64];
        GetWindowTextW(g_profEdName, n, 64);
        GetWindowTextW(g_profEdNick, k, 64);
        profileClean(n);
        capWords(n);
        profileClean(k);
        if (!accNickConfirm(g_prof, k)) return;  // предупредить о 30 днях
        profileSave(n, k);
    } else if (!g_profCanCancel) {
        return;  // при первом запуске никнейм обязателен
    }
    g_profDone = true;
    DestroyWindow(g_prof);
}

static LRESULT CALLBACK profProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    const Pal& P = pal();
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(w, &ps);
        RECT rc;
        GetClientRect(w, &rc);
        HDC mdc = CreateCompatibleDC(hdc);
        HBITMAP bmp = CreateCompatibleBitmap(hdc, rc.right, rc.bottom);
        HGDIOBJ old = SelectObject(mdc, bmp);
        {
            Graphics g(mdc);
            g.SetSmoothingMode(SmoothingModeAntiAlias);
            g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
            { RECT crc; GetClientRect(w, &crc); drawAppBg(g, crc.right, crc.bottom, P); }
            Font fh(g_ffSemi, PS(19), g_semiStyle, UnitPixel), fb(g_ffUI, PS(13.5f), FontStyleRegular, UnitPixel),
                fl(g_ffSemi, PS(12.5f), g_semiStyle, UnitPixel), fbtn(g_ffSemi, PS(13.5f), g_semiStyle, UnitPixel),
                fe(g_ffUI, PS(12.5f), FontStyleRegular, UnitPixel);
            dlgChrome(g, P, PROF_W, PROF_H, g_profCanCancel, g_profHover == PB_CLOSE);
            drawLogo(g, PS(24), PS(22), PS(36));
            drawTextIn(g, T(L"Ваш никнейм"), &fh, P.text, RectF(PS(72), PS(20), PS(360), PS(26)));
            drawTextIn(g, T(L"Его видят друзья и поиск. Имя - по желанию"), &fb, P.muted, RectF(PS(72), PS(44), PS(360), PS(20)));
            drawTextWrap(g, T(L"Новый ник сразу увидят друзья. Менять его можно раз в 30 дней - свободен ли он, проверит сервер."),
                         &fb, P.muted, RectF(PS(24), PS(76), PS(PROF_W - 48), PS(40)));
            const wchar_t* labs[2] = {L"Имя (необязательно)", L"Никнейм *"};
            for (int i = 0; i < 2; ++i) {
                REAL y = PS(124 + i * 78);
                drawTextIn(g, T(labs[i]), &fl, P.muted, RectF(PS(24), y, PS(300), PS(18)));
                RectF box(PS(24), y + PS(20), PS(PROF_W - 48), PS(34));
                HWND ed = i ? g_profEdNick : g_profEdName;
                bool bad = g_profErr[i] && GetWindowTextLengthW(ed) > 0;
                if (i == 1 && g_profErr[1] && GetWindowTextLengthW(ed) == 0) bad = false;  // пустой ник - подсказка, не ошибка
                fillRound(g, P.chip, box, PS(8));
                Color edge = bad ? P.bad : (GetFocus() == ed ? P.accent : P.chipEdge);
                strokeRound(g, edge, GetFocus() == ed || bad ? 1.5f : 1.0f, box, PS(8));
                if (g_profErr[i] && (GetWindowTextLengthW(ed) > 0 || i == 1))
                    drawTextFit(g, g_profErr[i], &fe, bad ? P.bad : P.muted, RectF(PS(26), y + PS(56), PS(PROF_W - 52), PS(18)), 0);
                else if (i == 1) {  // под ником всегда видно правило: можно сейчас или с какой даты
                    const wchar_t* lk = accNickLocked(L"\x01");
                    drawTextFit(g, lk ? lk : T(L"Сменить можно сейчас, следующая смена - через 30 дней"), &fe, lk ? P.warn : P.muted,
                                RectF(PS(26), y + PS(56), PS(PROF_W - 52), PS(18)), 0);
                }
            }
            bool ok = profValid();
            RectF bv = profBtn(PB_SAVE);
            if (g_profCanCancel) {
                RectF bs = profBtn(PB_SKIP);
                premiumBtn(g, P, bs, PS(9), 0, g_profHover == PB_SKIP ? 1.0f : 0.0f);
                drawTextIn(g, T(L"Отмена"), &fbtn, CARBON_TEXT, bs, 1);
            }
            premiumBtn(g, P, bv, PS(9), ok ? 1 : 5, ok && g_profHover == PB_SAVE ? 1.0f : 0.0f);
            drawTextIn(g, T(L"Сохранить"), &fbtn, carbonText(ok ? 1 : 5), bv, 1);
        }
        BitBlt(hdc, 0, 0, rc.right, rc.bottom, mdc, 0, 0, SRCCOPY);
        SelectObject(mdc, old);
        DeleteObject(bmp);
        DeleteDC(mdc);
        EndPaint(w, &ps);
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_CTLCOLOREDIT: {
        HDC dc = (HDC)wp;
        SetTextColor(dc, RGB(P.text.GetR(), P.text.GetG(), P.text.GetB()));
        SetBkColor(dc, RGB(P.chip.GetR(), P.chip.GetG(), P.chip.GetB()));
        return (LRESULT)g_profBrush;
    }
    case WM_COMMAND:
        if (HIWORD(wp) == EN_CHANGE) profValidate();
        if (HIWORD(wp) == EN_CHANGE || HIWORD(wp) == EN_SETFOCUS || HIWORD(wp) == EN_KILLFOCUS) InvalidateRect(w, nullptr, FALSE);
        return 0;
    case WM_MOUSEMOVE: {
        REAL x = (short)LOWORD(lp), y = (short)HIWORD(lp);
        int h = profBtn(PB_SAVE).Contains(x, y) ? PB_SAVE : (g_profCanCancel && profBtn(PB_SKIP).Contains(x, y) ? PB_SKIP
                : g_profCanCancel && dlgCloseRect(PROF_W).Contains(x, y) ? PB_CLOSE : 0);
        if (h != g_profHover) {
            g_profHover = h;
            InvalidateRect(w, nullptr, FALSE);
        }
        if (h) {
            TRACKMOUSEEVENT t = {sizeof(t), TME_LEAVE, w, 0};
            TrackMouseEvent(&t);
        }
        SetCursor(LoadCursorW(nullptr, h == PB_SKIP || h == PB_CLOSE || (h == PB_SAVE && profValid()) ? IDC_HAND : IDC_ARROW));
        return 0;
    }
    case WM_LBUTTONDOWN: {
        REAL x = (short)LOWORD(lp), y = (short)HIWORD(lp);
        if (profBtn(PB_SAVE).Contains(x, y)) profFinish(true);
        else if (g_profCanCancel && (profBtn(PB_SKIP).Contains(x, y) || dlgCloseRect(PROF_W).Contains(x, y))) profFinish(false);
        else {
            ReleaseCapture();
            SendMessageW(w, WM_NCLBUTTONDOWN, HTCAPTION, 0);
        }
        return 0;
    }
    case WM_MOUSELEAVE:
        if (g_profHover) { g_profHover = 0; InvalidateRect(w, nullptr, FALSE); }
        return 0;
    case WM_CLOSE:
        if (g_profCanCancel) profFinish(false);
        return 0;  // при первом запуске окно не закрывается без никнейма
    case WM_DESTROY:
        g_prof = nullptr;
        return 0;
    }
    return DefWindowProcW(w, msg, wp, lp);
}

// Enter - сохранить, Esc - отмена (если можно), Tab - следующее поле
static LRESULT CALLBACK profEditProc(HWND e, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR) {
    if (msg == WM_KEYDOWN) {
        if (wp == VK_RETURN) { profFinish(true); return 0; }
        if (wp == VK_ESCAPE) { profFinish(false); return 0; }
        if (wp == VK_TAB) { SetFocus(e == g_profEdName ? g_profEdNick : g_profEdName); return 0; }
    }
    if (msg == WM_CHAR && (wp == L'\r' || wp == 27 || wp == L'\t')) return 0;
    if (msg == WM_CHAR && e == g_profEdNick && wp == L' ') return 0;  // пробелы в нике сразу не даем
    return DefSubclassProc(e, msg, wp, lp);
}

// модальное окно профиля; canCancel = false - при запуске: никнейм обязателен, закрыть без него нельзя
static void showProfileDialog(HWND owner) {
    if (g_prof) {
        SetForegroundWindow(g_prof);
        return;
    }
    g_profCanCancel = true;  // окно открывает сам пользователь ("Изменить ник") - всегда можно отменить
    static bool reg = false;
    if (!reg) {
        WNDCLASSEXW wc = {};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = profProc;
        wc.hInstance = g_inst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hIcon = g_iconBig;
        wc.hIconSm = g_iconSmall;
        wc.style = CS_DROPSHADOW;
        wc.lpszClassName = L"ArcSyncProfile_horr1zzon";
        RegisterClassExW(&wc);
        reg = true;
    }
    HDC sdc = GetDC(nullptr);
    g_profDpi = GetDeviceCaps(sdc, LOGPIXELSY);
    ReleaseDC(nullptr, sdc);
    const Pal& P = pal();
    if (g_profBrush) DeleteObject(g_profBrush);
    g_profBrush = CreateSolidBrush(RGB(P.chip.GetR(), P.chip.GetG(), P.chip.GetB()));
    if (g_profFont) DeleteObject(g_profFont);
    g_profFont = CreateFontW(-(int)PS(15), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
                             CLEARTYPE_QUALITY, DEFAULT_PITCH, g_gdiFace);
    RECT wa;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    DWORD style = WS_POPUP | WS_CLIPCHILDREN;  // своя рамка; крестика нет, если никнейм обязателен
    int ww = (int)PS(PROF_W), wh = (int)PS(PROF_H);
    g_prof = CreateWindowExW(WS_EX_TOPMOST, L"ArcSyncProfile_horr1zzon", T(L"Lockstep - знакомство"), style,
                             wa.left + (wa.right - wa.left - ww) / 2, wa.top + (wa.bottom - wa.top - wh) / 2, ww, wh, owner, nullptr,
                             g_inst, nullptr);
    if (!g_prof) return;
    dlgFrame(g_prof, P);
    for (int i = 0; i < 2; ++i) {
        REAL y = PS(124 + i * 78) + PS(20);
        HWND ed = CreateWindowExW(0, L"EDIT", i ? g_profNick : g_profName, WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL | WS_TABSTOP,
                                  (int)PS(36), (int)(y + (PS(34) - PS(20)) / 2), (int)PS(PROF_W - 72), (int)PS(20), g_prof, nullptr,
                                  g_inst, nullptr);
        SendMessageW(ed, WM_SETFONT, (WPARAM)g_profFont, TRUE);
        SendMessageW(ed, EM_LIMITTEXT, i ? 20 : 30, 0);
        SetWindowSubclass(ed, profEditProc, 1, 0);
        edMenu(ed);
        (i ? g_profEdNick : g_profEdName) = ed;
    }
    profValidate();
    g_profDone = false;
    g_profHover = 0;
    if (owner) EnableWindow(owner, FALSE);
    ShowWindow(g_prof, SW_SHOWNORMAL);
    SetForegroundWindow(g_prof);
    SetFocus(g_profNick[0] ? g_profEdName : g_profEdNick);
    MSG m;
    while (!g_profDone && GetMessageW(&m, nullptr, 0, 0) > 0) {
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    if (owner) {
        EnableWindow(owner, TRUE);
        SetForegroundWindow(owner);
    }
}


// --- небольшое окно ввода строки (вставка кода стиля, имя своего стиля) ---
// mode 0 - "Вставить код стиля": кнопки "Применить" и "Закрыть", окно после применения не закрывается.
// mode 1 - имя стиля: "Сохранить" / "Отмена", окно закрывается после сохранения.
static HWND g_td, g_tdEd;
static bool g_tdDone = false;
static int g_tdHover = 0, g_tdMode = 0;
static std::wstring g_tdTitle, g_tdSub, g_tdStatus, g_tdResult;
static bool g_tdStatusBad = false, g_tdOk = false;
static HFONT g_tdFont;
static HBRUSH g_tdBrush;
static const int TD_W = 540, TD_H = 300;
enum { TB_OK = 1, TB_CLOSE, TB_X };
static RectF tdBtn(int b) {
    return b == TB_OK ? RectF(PS(TD_W - 24 - 150), PS(TD_H - 24 - 38), PS(150), PS(38))
                      : RectF(PS(TD_W - 24 - 150 - 12 - 120), PS(TD_H - 24 - 38), PS(120), PS(38));
}
static void tdSubmit() {
    int n = GetWindowTextLengthW(g_tdEd);
    std::wstring t(n + 1, L'\0');
    GetWindowTextW(g_tdEd, &t[0], n + 1);
    t.resize(n);
    while (!t.empty() && iswspace(t.back())) t.pop_back();
    while (!t.empty() && iswspace(t[0])) t.erase(0, 1);
    if (g_tdMode == 0) {
        if (t.empty()) { g_tdStatus = T(L"Вставьте код в поле (Ctrl+V)"); g_tdStatusBad = true; }
        else if (int res = styleFromCode(t.c_str(), g_lookSec >= 0 ? g_lookSec : elSec(g_selEl))) {
            if (res == 3) {
                g_tdStatus = T(L"В этом коде нет изменений, общих с открытым разделом (цвета текста, шрифт, фон, рамка)");
                g_tdStatusBad = true;
            } else {
                syncHsvFrom(lookColor(g_selEl).GetValue());
                refreshControls();
                lookChanged(true);
                g_tdStatus = T(res == 2 ? L"Изменения перенесены в открытый раздел. Чтобы оставить их, нажмите \"Сохранить\" в настройках"
                                        : L"Стиль применен. Чтобы оставить его, нажмите \"Сохранить\" в настройках");
                g_tdStatusBad = false;
                g_tdOk = true;
            }
        } else { g_tdStatus = T(L"Это не код стиля Lockstep - проверьте, что скопировали его целиком"); g_tdStatusBad = true; }
        InvalidateRect(g_td, nullptr, FALSE);
        return;
    }
    if (t.empty()) { g_tdStatus = T(L"Введите название"); g_tdStatusBad = true; InvalidateRect(g_td, nullptr, FALSE); return; }
    g_tdResult = t.substr(0, 30);
    g_tdOk = true;
    g_tdDone = true;
    DestroyWindow(g_td);
}
static LRESULT CALLBACK tdProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    const Pal& P = pal();
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(w, &ps);
        RECT rc;
        GetClientRect(w, &rc);
        HDC mdc = CreateCompatibleDC(hdc);
        HBITMAP bmp = CreateCompatibleBitmap(hdc, rc.right, rc.bottom);
        HGDIOBJ old = SelectObject(mdc, bmp);
        {
            Graphics g(mdc);
            g.SetSmoothingMode(SmoothingModeAntiAlias);
            g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
            drawAppBg(g, rc.right, rc.bottom, P);
            Font fh(g_ffSemi, PS(19), g_semiStyle, UnitPixel), fb(g_ffUI, PS(13.5f), FontStyleRegular, UnitPixel),
                fbtn(g_ffSemi, PS(13.5f), g_semiStyle, UnitPixel), fe(g_ffUI, PS(12.5f), FontStyleRegular, UnitPixel);
            dlgChrome(g, P, TD_W, TD_H, true, g_tdHover == TB_X);
            drawLogo(g, PS(24), PS(22), PS(36));
            drawTextIn(g, g_tdTitle.c_str(), &fh, P.text, RectF(PS(72), PS(20), PS(TD_W - 130), PS(26)));
            drawTextWrap(g, g_tdSub.c_str(), &fb, P.muted, RectF(PS(72), PS(48), PS(TD_W - 96), PS(68)));  // до 3 строк
            RectF box(PS(24), PS(124), PS(TD_W - 48), PS(38));
            fillRound(g, P.chip, box, PS(8));
            strokeRound(g, g_tdStatusBad && !g_tdStatus.empty() ? P.bad : (GetFocus() == g_tdEd ? P.accent : P.chipEdge), 1.5f, box, PS(8));
            if (!g_tdStatus.empty())
                drawTextWrap(g, g_tdStatus.c_str(), &fe, g_tdStatusBad ? P.bad : P.go, RectF(PS(26), PS(170), PS(TD_W - 52), PS(40)));
            RectF bc = tdBtn(TB_CLOSE), bo = tdBtn(TB_OK);
            premiumBtn(g, P, bc, PS(9), 0, g_tdHover == TB_CLOSE ? 1.0f : 0.0f);
            drawTextIn(g, T(g_tdMode == 0 ? L"Закрыть" : L"Отмена"), &fbtn, CARBON_TEXT, bc, 1);
            premiumBtn(g, P, bo, PS(9), 1, g_tdHover == TB_OK ? 1.0f : 0.0f);
            drawTextIn(g, T(g_tdMode == 0 ? L"Применить" : L"Сохранить"), &fbtn, CARBON_TEXT, bo, 1);
        }
        BitBlt(hdc, 0, 0, rc.right, rc.bottom, mdc, 0, 0, SRCCOPY);
        SelectObject(mdc, old);
        DeleteObject(bmp);
        DeleteDC(mdc);
        EndPaint(w, &ps);
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_CTLCOLOREDIT: {
        HDC dc = (HDC)wp;
        SetTextColor(dc, RGB(P.text.GetR(), P.text.GetG(), P.text.GetB()));
        SetBkColor(dc, RGB(P.chip.GetR(), P.chip.GetG(), P.chip.GetB()));
        return (LRESULT)g_tdBrush;
    }
    case WM_COMMAND:
        if (HIWORD(wp) == EN_CHANGE && g_tdStatusBad) { g_tdStatus.clear(); }
        if (HIWORD(wp) == EN_CHANGE || HIWORD(wp) == EN_SETFOCUS || HIWORD(wp) == EN_KILLFOCUS) InvalidateRect(w, nullptr, FALSE);
        return 0;
    case WM_MOUSEMOVE: {
        REAL x = (short)LOWORD(lp), y = (short)HIWORD(lp);
        int h = tdBtn(TB_OK).Contains(x, y) ? TB_OK : tdBtn(TB_CLOSE).Contains(x, y) ? TB_CLOSE : dlgCloseRect(TD_W).Contains(x, y) ? TB_X : 0;
        if (h != g_tdHover) { g_tdHover = h; InvalidateRect(w, nullptr, FALSE); }
        if (h) { TRACKMOUSEEVENT t = {sizeof(t), TME_LEAVE, w, 0}; TrackMouseEvent(&t); }
        SetCursor(LoadCursorW(nullptr, h ? IDC_HAND : IDC_ARROW));
        return 0;
    }
    case WM_MOUSELEAVE:
        if (g_tdHover) { g_tdHover = 0; InvalidateRect(w, nullptr, FALSE); }
        return 0;
    case WM_LBUTTONDOWN: {
        REAL x = (short)LOWORD(lp), y = (short)HIWORD(lp);
        if (tdBtn(TB_OK).Contains(x, y)) tdSubmit();
        else if (tdBtn(TB_CLOSE).Contains(x, y) || dlgCloseRect(TD_W).Contains(x, y)) { g_tdDone = true; DestroyWindow(w); }
        else { ReleaseCapture(); SendMessageW(w, WM_NCLBUTTONDOWN, HTCAPTION, 0); }
        return 0;
    }
    case WM_CLOSE: g_tdDone = true; DestroyWindow(w); return 0;
    case WM_DESTROY: g_td = nullptr; g_tdDone = true; return 0;
    }
    return DefWindowProcW(w, msg, wp, lp);
}
static LRESULT CALLBACK tdEditProc(HWND e, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR) {
    if (msg == WM_KEYDOWN) {
        if (wp == VK_RETURN) { tdSubmit(); return 0; }
        if (wp == VK_ESCAPE) { g_tdDone = true; DestroyWindow(g_td); return 0; }
        if (wp == 'A' && GetKeyState(VK_CONTROL) < 0) { SendMessageW(e, EM_SETSEL, 0, -1); return 0; }
    }
    if (msg == WM_CHAR && (wp == L'\r' || wp == 27 || wp == 1)) return 0;
    return DefSubclassProc(e, msg, wp, lp);
}
// модальное окно; возвращает true, если нажали "Сохранить" (mode 1) или хоть раз успешно применили код (mode 0)
static bool textDialog(HWND owner, int mode, const wchar_t* title, const wchar_t* sub, const wchar_t* cue, const wchar_t* init, int limit,
                       std::wstring* out) {
    if (g_td) { SetForegroundWindow(g_td); return false; }
    static bool reg = false;
    if (!reg) {
        WNDCLASSEXW wc = {};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = tdProc;
        wc.hInstance = g_inst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hIcon = g_iconBig;
        wc.hIconSm = g_iconSmall;
        wc.style = CS_DROPSHADOW;
        wc.lpszClassName = L"LockstepTextDlg_horr1zzon";
        RegisterClassExW(&wc);
        reg = true;
    }
    HDC sdc = GetDC(nullptr);
    g_profDpi = GetDeviceCaps(sdc, LOGPIXELSY);
    ReleaseDC(nullptr, sdc);
    const Pal& P = pal();
    if (g_tdBrush) DeleteObject(g_tdBrush);
    g_tdBrush = CreateSolidBrush(RGB(P.chip.GetR(), P.chip.GetG(), P.chip.GetB()));
    if (g_tdFont) DeleteObject(g_tdFont);
    g_tdFont = CreateFontW(-(int)PS(15), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                           DEFAULT_PITCH, g_gdiFace);
    g_tdMode = mode;
    g_tdTitle = T(title);
    g_tdSub = T(sub);
    g_tdStatus.clear();
    g_tdStatusBad = false;
    g_tdOk = false;
    g_tdResult.clear();
    g_tdHover = 0;
    RECT orc;
    GetWindowRect(owner ? owner : GetDesktopWindow(), &orc);
    int ww = (int)PS(TD_W), wh = (int)PS(TD_H);
    g_td = CreateWindowExW(WS_EX_TOPMOST, L"LockstepTextDlg_horr1zzon", g_tdTitle.c_str(), WS_POPUP | WS_CLIPCHILDREN, (orc.left + orc.right - ww) / 2,
                           (orc.top + orc.bottom - wh) / 2, ww, wh, owner, nullptr, g_inst, nullptr);
    if (!g_td) return false;
    dlgFrame(g_td, P);
    g_tdEd = CreateWindowExW(0, L"EDIT", init ? init : L"", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL | WS_TABSTOP, (int)PS(36),
                             (int)(PS(124) + (PS(38) - PS(20)) / 2), (int)PS(TD_W - 72), (int)PS(20), g_td, nullptr, g_inst, nullptr);
    SendMessageW(g_tdEd, WM_SETFONT, (WPARAM)g_tdFont, TRUE);
    SendMessageW(g_tdEd, EM_LIMITTEXT, limit, 0);
    if (cue) SendMessageW(g_tdEd, EM_SETCUEBANNER, TRUE, (LPARAM)T(cue));
    SendMessageW(g_tdEd, EM_SETSEL, 0, -1);
    SetWindowSubclass(g_tdEd, tdEditProc, 3, 0);
    edMenu(g_tdEd);
    g_tdDone = false;
    if (owner) EnableWindow(owner, FALSE);
    ShowWindow(g_td, SW_SHOWNORMAL);
    SetForegroundWindow(g_td);
    SetFocus(g_tdEd);
    MSG m;
    while (!g_tdDone && GetMessageW(&m, nullptr, 0, 0) > 0) {
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    if (owner) { EnableWindow(owner, TRUE); SetForegroundWindow(owner); }
    if (out) *out = g_tdResult;
    return g_tdOk;
}
static void showPasteStyle(HWND owner) {
    textDialog(owner, 0, L"Вставить код стиля",
               L"Вставьте код, который вам прислали (Ctrl+V), и нажмите \"Применить\". Окно останется открытым - можно попробовать другой код.",
               L"ARCSYNC1:...", nullptr, 12000, nullptr);
}

// --- свои стили: до 10 штук, со своими названиями (хранятся в config.ini, раздел [mystyles]) ---
static const int MS_MAX = 10, MS_W = 520;
struct MyStyle { std::wstring name, code; };
static std::vector<MyStyle> g_my;
static HWND g_ms;
static bool g_msDone = false;
static int g_msHover = 0, g_msArm = -1;  // g_msArm - строка, где ждем второго нажатия "удалить"
static ULONGLONG g_msArmAt = 0;
static std::wstring g_msStatus;
static bool g_msStatusBad = false;
static int msH() { return 150 + MS_MAX * 44 + 76; }
static void myStylesLoad() {
    g_my.clear();
    for (int i = 0; i < MS_MAX; ++i) {
        wchar_t k[16], n[64];
        static wchar_t c[12000];
        swprintf(k, 16, L"n%d", i);
        GetPrivateProfileStringW(L"mystyles", k, L"", n, 64, g_cfgPath);
        swprintf(k, 16, L"c%d", i);
        GetPrivateProfileStringW(L"mystyles", k, L"", c, 12000, g_cfgPath);
        if (n[0] && c[0]) g_my.push_back({n, c});
    }
}
static void myStylesSave() {
    WritePrivateProfileStringW(L"mystyles", nullptr, nullptr, g_cfgPath);  // раздел целиком заново
    for (size_t i = 0; i < g_my.size() && i < (size_t)MS_MAX; ++i) {
        wchar_t k[16];
        swprintf(k, 16, L"n%d", (int)i);
        WritePrivateProfileStringW(L"mystyles", k, g_my[i].name.c_str(), g_cfgPath);
        swprintf(k, 16, L"c%d", (int)i);
        WritePrivateProfileStringW(L"mystyles", k, g_my[i].code.c_str(), g_cfgPath);
    }
}
// части строки: 0 - вся строка, 1 - "Применить", 2 - переименовать, 3 - удалить
static RectF msRect(int i, int part) {
    REAL y = PS(150 + i * 44);
    RectF row(PS(24), y, PS(MS_W - 48), PS(38));
    if (part == 3) return RectF(row.GetRight() - PS(38), y, PS(38), PS(38));
    if (part == 2) return RectF(row.GetRight() - PS(38 + 6 + 38), y, PS(38), PS(38));
    if (part == 1) return RectF(row.GetRight() - PS(38 + 6 + 38 + 6 + 110), y, PS(110), PS(38));
    return row;
}
enum { MB_SAVE = 100, MB_CLOSE, MB_X };
static RectF msBtn(int b) {
    int H = msH();
    return b == MB_SAVE ? RectF(PS(MS_W - 24 - 230), PS(H - 24 - 38), PS(230), PS(38))
                        : RectF(PS(MS_W - 24 - 230 - 12 - 120), PS(H - 24 - 38), PS(120), PS(38));
}
static int msHit(REAL x, REAL y) {
    if (msBtn(MB_SAVE).Contains(x, y)) return MB_SAVE;
    if (msBtn(MB_CLOSE).Contains(x, y)) return MB_CLOSE;
    if (dlgCloseRect(MS_W).Contains(x, y)) return MB_X;
    for (int i = 0; i < (int)g_my.size(); ++i)
        for (int p = 1; p <= 3; ++p)
            if (msRect(i, p).Contains(x, y)) return (i + 1) * 10 + p;
    return 0;
}
static void msSet(const std::wstring& s, bool bad) { g_msStatus = s; g_msStatusBad = bad; if (g_ms) InvalidateRect(g_ms, nullptr, FALSE); }
static void msClick(int h) {
    if (h == MB_CLOSE || h == MB_X) { g_msDone = true; DestroyWindow(g_ms); return; }
    if (h == MB_SAVE) {
        if ((int)g_my.size() >= MS_MAX) { msSet(T(L"Сохранено уже 10 стилей - удалите ненужный"), true); return; }
        wchar_t def[64];
        swprintf(def, 64, T(L"Мой стиль %d"), (int)g_my.size() + 1);
        std::wstring name;
        if (!textDialog(g_ms, 1, L"Название стиля", L"Как назвать текущее оформление? Его можно будет применить в один клик.", nullptr, def, 30, &name))
            return;
        static wchar_t code[12000];
        styleToCode(code, 12000);
        g_my.push_back({name, code});
        myStylesSave();
        msSet(std::wstring(T(L"Сохранено: ")) + name, false);
        return;
    }
    int i = h / 10 - 1, p = h % 10;
    if (i < 0 || i >= (int)g_my.size()) return;
    if (p == 1) {
        if (styleFromCode(g_my[i].code.c_str())) {
            syncHsvFrom(lookColor(g_selEl).GetValue());
            refreshControls();
            lookChanged(true);
            msSet(std::wstring(T(L"Применен стиль: ")) + g_my[i].name + T(L". Чтобы оставить его, нажмите \"Сохранить\" в настройках"), false);
        } else msSet(T(L"Не удалось прочитать этот стиль"), true);
    } else if (p == 2) {
        std::wstring name;
        if (textDialog(g_ms, 1, L"Переименовать стиль", L"Новое название стиля.", nullptr, g_my[i].name.c_str(), 30, &name)) {
            g_my[i].name = name;
            myStylesSave();
            msSet(T(L"Название изменено"), false);
        }
    } else if (p == 3) {
        if (g_msArm == i && GetTickCount64() - g_msArmAt < 4000) {
            std::wstring n = g_my[i].name;
            g_my.erase(g_my.begin() + i);
            myStylesSave();
            g_msArm = -1;
            msSet(std::wstring(T(L"Удален стиль: ")) + n, false);
        } else {
            g_msArm = i;
            g_msArmAt = GetTickCount64();
            msSet(std::wstring(T(L"Нажмите еще раз, чтобы удалить: ")) + g_my[i].name, true);
        }
    }
    if (g_ms) InvalidateRect(g_ms, nullptr, FALSE);
}
static LRESULT CALLBACK msProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    const Pal& P = pal();
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(w, &ps);
        RECT rc;
        GetClientRect(w, &rc);
        HDC mdc = CreateCompatibleDC(hdc);
        HBITMAP bmp = CreateCompatibleBitmap(hdc, rc.right, rc.bottom);
        HGDIOBJ old = SelectObject(mdc, bmp);
        {
            Graphics g(mdc);
            g.SetSmoothingMode(SmoothingModeAntiAlias);
            g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
            drawAppBg(g, rc.right, rc.bottom, P);
            Font fh(g_ffSemi, PS(19), g_semiStyle, UnitPixel), fb(g_ffUI, PS(13.5f), FontStyleRegular, UnitPixel),
                fn(g_ffSemi, PS(14), g_semiStyle, UnitPixel), fbtn(g_ffSemi, PS(13), g_semiStyle, UnitPixel),
                fe(g_ffUI, PS(12.5f), FontStyleRegular, UnitPixel);
            int H = msH();
            dlgChrome(g, P, MS_W, H, true, g_msHover == MB_X);
            drawLogo(g, PS(24), PS(22), PS(36));
            drawTextIn(g, T(L"Мои стили"), &fh, P.text, RectF(PS(72), PS(20), PS(360), PS(26)));
            wchar_t cnt[64];
            swprintf(cnt, 64, T(L"Сохранено %d из %d"), (int)g_my.size(), MS_MAX);
            drawTextIn(g, cnt, &fb, P.muted, RectF(PS(72), PS(46), PS(360), PS(20)));
            drawTextWrap(g, T(L"Сохраните текущее оформление под своим названием и переключайтесь между стилями в один клик."), &fb,
                         P.muted, RectF(PS(24), PS(84), PS(MS_W - 48), PS(44)));
            if (g_my.empty())
                drawTextWrap(g, T(L"Пока нет своих стилей. Настройте оформление и нажмите \"Сохранить текущий стиль\"."), &fb,
                             withA(P.muted, 200), RectF(PS(24), PS(160), PS(MS_W - 48), PS(44)));
            for (int i = 0; i < (int)g_my.size(); ++i) {
                RectF row = msRect(i, 0);
                glassCard(g, P, row, PS(9), P.dark ? 150 : 220);
                drawTextFit(g, g_my[i].name.c_str(), &fn, P.text, RectF(row.X + PS(14), row.Y, msRect(i, 1).X - row.X - PS(22), row.Height), 0);
                RectF ba = msRect(i, 1), br = msRect(i, 2), bd = msRect(i, 3);
                premiumBtn(g, P, ba, PS(8), 1, g_msHover == (i + 1) * 10 + 1 ? 1.0f : 0.0f);
                drawTextIn(g, T(L"Применить"), &fbtn, CARBON_TEXT, ba, 1);
                premiumBtn(g, P, br, PS(8), 0, g_msHover == (i + 1) * 10 + 2 ? 1.0f : 0.0f);
                bool armed = g_msArm == i && GetTickCount64() - g_msArmAt < 4000;
                premiumBtn(g, P, bd, PS(8), armed ? 2 : 0, g_msHover == (i + 1) * 10 + 3 || armed ? 1.0f : 0.0f);
                // карандаш и крестик линиями
                Pen pn(CARBON_TEXT, PS(1.6f));
                pn.SetStartCap(LineCapRound);
                pn.SetEndCap(LineCapRound);
                REAL cx = br.X + br.Width / 2, cy = br.Y + br.Height / 2;
                g.DrawLine(&pn, cx - PS(5), cy + PS(5), cx + PS(4), cy - PS(4));
                g.DrawLine(&pn, cx - PS(5), cy + PS(5), cx - PS(5.5f), cy + PS(1.5f));
                g.DrawLine(&pn, cx - PS(5), cy + PS(5), cx - PS(1.5f), cy + PS(5.5f));
                cx = bd.X + bd.Width / 2;
                g.DrawLine(&pn, cx - PS(4.5f), cy - PS(4.5f), cx + PS(4.5f), cy + PS(4.5f));
                g.DrawLine(&pn, cx - PS(4.5f), cy + PS(4.5f), cx + PS(4.5f), cy - PS(4.5f));
            }
            if (!g_msStatus.empty())
                drawTextWrap(g, g_msStatus.c_str(), &fe, g_msStatusBad ? P.warn : P.go,
                             RectF(PS(24), PS(150 + MS_MAX * 44 + 4), PS(MS_W - 48), PS(36)));
            bool full = (int)g_my.size() >= MS_MAX;
            RectF bs = msBtn(MB_SAVE), bc = msBtn(MB_CLOSE);
            premiumBtn(g, P, bc, PS(9), 0, g_msHover == MB_CLOSE ? 1.0f : 0.0f);
            drawTextIn(g, T(L"Закрыть"), &fbtn, CARBON_TEXT, bc, 1);
            premiumBtn(g, P, bs, PS(9), full ? 5 : 3, !full && g_msHover == MB_SAVE ? 1.0f : 0.0f);
            drawTextIn(g, T(L"Сохранить текущий стиль"), &fbtn, carbonText(full ? 5 : 3), bs, 1);
        }
        BitBlt(hdc, 0, 0, rc.right, rc.bottom, mdc, 0, 0, SRCCOPY);
        SelectObject(mdc, old);
        DeleteObject(bmp);
        DeleteDC(mdc);
        EndPaint(w, &ps);
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_MOUSEMOVE: {
        int h = msHit((short)LOWORD(lp), (short)HIWORD(lp));
        if (h != g_msHover) { g_msHover = h; InvalidateRect(w, nullptr, FALSE); }
        if (h) { TRACKMOUSEEVENT t = {sizeof(t), TME_LEAVE, w, 0}; TrackMouseEvent(&t); }
        SetCursor(LoadCursorW(nullptr, h ? IDC_HAND : IDC_ARROW));
        return 0;
    }
    case WM_MOUSELEAVE:
        if (g_msHover) { g_msHover = 0; InvalidateRect(w, nullptr, FALSE); }
        return 0;
    case WM_LBUTTONDOWN: {
        int h = msHit((short)LOWORD(lp), (short)HIWORD(lp));
        if (h) msClick(h);
        else { ReleaseCapture(); SendMessageW(w, WM_NCLBUTTONDOWN, HTCAPTION, 0); }
        return 0;
    }
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE) { g_msDone = true; DestroyWindow(w); }
        return 0;
    case WM_CLOSE: g_msDone = true; DestroyWindow(w); return 0;
    case WM_DESTROY: g_ms = nullptr; g_msDone = true; return 0;
    }
    return DefWindowProcW(w, msg, wp, lp);
}
static void showMyStyles(HWND owner) {
    if (g_ms) { SetForegroundWindow(g_ms); return; }
    static bool reg = false;
    if (!reg) {
        WNDCLASSEXW wc = {};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = msProc;
        wc.hInstance = g_inst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hIcon = g_iconBig;
        wc.hIconSm = g_iconSmall;
        wc.style = CS_DROPSHADOW;
        wc.lpszClassName = L"LockstepMyStyles_horr1zzon";
        RegisterClassExW(&wc);
        reg = true;
    }
    HDC sdc = GetDC(nullptr);
    g_profDpi = GetDeviceCaps(sdc, LOGPIXELSY);
    ReleaseDC(nullptr, sdc);
    myStylesLoad();
    g_msStatus.clear();
    g_msArm = -1;
    g_msHover = 0;
    const Pal& P = pal();
    RECT orc;
    GetWindowRect(owner ? owner : GetDesktopWindow(), &orc);
    int ww = (int)PS(MS_W), wh = (int)PS(msH());
    RECT wa;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    int x = (orc.left + orc.right - ww) / 2, y = max((int)wa.top, (int)(orc.top + orc.bottom - wh) / 2);
    g_ms = CreateWindowExW(WS_EX_TOPMOST, L"LockstepMyStyles_horr1zzon", T(L"Мои стили"), WS_POPUP, x, y, ww, wh, owner, nullptr, g_inst,
                           nullptr);
    if (!g_ms) return;
    dlgFrame(g_ms, P);
    g_msDone = false;
    if (owner) EnableWindow(owner, FALSE);
    ShowWindow(g_ms, SW_SHOWNORMAL);
    SetForegroundWindow(g_ms);
    SetFocus(g_ms);
    MSG m;
    while (!g_msDone && GetMessageW(&m, nullptr, 0, 0) > 0) {
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    if (owner) { EnableWindow(owner, TRUE); SetForegroundWindow(owner); }
}

// --- окно сообщения в стиле приложения (вместо стандартного MessageBox) ---
// kind: 0 - успех (зеленая галочка), 1 - информация, 2 - предупреждение
static HWND g_mb;
static bool g_mbDone = false;
static int g_mbHover = 0, g_mbKind = 0, g_mbAlpha = 0;
// знак логотипа без плашки (ресурс 15), растворяется книзу - для окна "Обращение зарегистрировано" (вид 5)
static Bitmap* markSrc() {
    static Bitmap* src = nullptr;
    if (!src) {
        HRSRC r = FindResourceW(g_inst, MAKEINTRESOURCEW(15), (LPCWSTR)RT_RCDATA);
        HGLOBAL gl = r ? LoadResource(g_inst, r) : nullptr;
        if (!gl) return nullptr;
        IStream* st = SHCreateMemStream((const BYTE*)LockResource(gl), SizeofResource(g_inst, r));
        if (!st) return nullptr;
        Bitmap* b = Bitmap::FromStream(st);
        st->Release();
        if (!b || b->GetLastStatus() != Ok) { delete b; return nullptr; }
        src = new Bitmap(b->GetWidth(), b->GetHeight(), PixelFormat32bppPARGB);
        { Graphics g(src); g.DrawImage(b, 0, 0, (INT)b->GetWidth(), (INT)b->GetHeight()); }
        delete b;
    }
    return src;
}
// знак без подложки, с кэшем под нужный размер (боковое меню настроек)
static void drawMark(Graphics& g, REAL x, REAL y, REAL size) {
    static Bitmap* cache = nullptr;
    static int cs = 0;
    int n = (int)(size + 0.5f);
    Bitmap* src = markSrc();
    if (!src || n < 2) return;
    if (!cache || cs != n) {
        delete cache;
        cache = new Bitmap(n, n, PixelFormat32bppPARGB);
        Graphics cg(cache);
        cg.SetInterpolationMode(InterpolationModeHighQualityBicubic);
        cg.SetPixelOffsetMode(PixelOffsetModeHalf);
        cg.DrawImage(src, RectF(0, 0, (REAL)n, (REAL)n));
        cs = n;
    }
    g.DrawImage(cache, (INT)(x + 0.5f), (INT)(y + 0.5f), n, n);
}
static Bitmap* markFaded(int size) {
    static Bitmap* cache = nullptr;
    static int cacheSize = 0;
    Bitmap* src = markSrc();
    if (!src) return nullptr;
    if (cache && cacheSize == size) return cache;
    delete cache;
    cache = new Bitmap(size, size, PixelFormat32bppPARGB);
    {
        Graphics g(cache);
        g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
        g.SetPixelOffsetMode(PixelOffsetModeHalf);
        g.DrawImage(src, RectF(0, 0, (REAL)size, (REAL)size));
    }
    BitmapData bd;
    Rect rr(0, 0, size, size);
    if (cache->LockBits(&rr, ImageLockModeRead | ImageLockModeWrite, PixelFormat32bppPARGB, &bd) == Ok) {
        for (int y = 0; y < size; ++y) {
            REAL k = (REAL)y / size, f = k < 0.38f ? 1.0f : powf(max(0.0f, 1 - (k - 0.38f) / 0.5f), 1.2f);
            BYTE* row = (BYTE*)bd.Scan0 + y * bd.Stride;
            for (int x = 0; x < size * 4; ++x) row[x] = (BYTE)(row[x] * f);  // premultiplied - умножаем все каналы
        }
        cache->UnlockBits(&bd);
    }
    cacheSize = size;
    return cache;
}
static const wchar_t *g_mbTitle, *g_mbText;
static REAL g_mbW = 420, g_mbTextH = 20;
static RectF mbBtn() {
    RECT rc;
    GetClientRect(g_mb, &rc);
    if (g_mbKind == 5) return RectF((REAL)rc.right / 2 - PS(70), (REAL)rc.bottom - PS(22) - PS(38), PS(140), PS(38));  // по центру
    return RectF((REAL)rc.right - PS(24) - PS(120), (REAL)rc.bottom - PS(22) - PS(38), PS(120), PS(38));
}
static void mbClose() {
    g_mbDone = true;
    if (g_mb) DestroyWindow(g_mb);
}
static LRESULT CALLBACK mbProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    const Pal& P = pal();
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(w, &ps);
        RECT rc;
        GetClientRect(w, &rc);
        HDC mdc = CreateCompatibleDC(hdc);
        HBITMAP bmp = CreateCompatibleBitmap(hdc, rc.right, rc.bottom);
        HGDIOBJ old = SelectObject(mdc, bmp);
        {
            Graphics g(mdc);
            g.SetSmoothingMode(SmoothingModeAntiAlias);
            g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
            { RECT crc; GetClientRect(w, &crc); drawAppBg(g, crc.right, crc.bottom, P); }
            // тонкая рамка и акцентная полоска сверху
            Pen bp(P.border, 1.0f);
            g.DrawRectangle(&bp, 0.5f, 0.5f, (REAL)rc.right - 1.0f, (REAL)rc.bottom - 1.0f);
            Color kc = g_mbKind == 0 ? P.go : g_mbKind == 2 ? P.warn : g_mbKind == 3 ? P.bad : P.accent;
            {
                LinearGradientBrush lb(PointF(0, 0), PointF((REAL)rc.right, 0), withA(kc, 0), withA(kc, 0));
                Color cols[3] = {withA(kc, 0), withA(kc, 230), withA(kc, 0)};
                REAL pos[3] = {0.0f, 0.5f, 1.0f};
                lb.SetInterpolationColors(cols, pos, 3);
                g.FillRectangle(&lb, 0.0f, 0.0f, (REAL)rc.right, PS(2.5f));
            }
            Font fh(g_ffSemi, PS(17), g_semiStyle, UnitPixel), fb(g_ffUI, PS(14), FontStyleRegular, UnitPixel),
                fbtn(g_ffSemi, PS(13.5f), g_semiStyle, UnitPixel), fi(g_ffSemi, PS(20), g_semiStyle, UnitPixel);
            if (g_mbKind == 5) {  // фирменное окно: свечение сверху, знак растворяется к заголовку, все по центру
                REAL W = (REAL)rc.right;
                {
                    GraphicsPath gp;
                    gp.AddEllipse(RectF(W / 2 - PS(190), -PS(130), PS(380), PS(270)));
                    PathGradientBrush pb(&gp);
                    pb.SetCenterColor(withA(P.accent, P.dark ? 78 : 50));
                    Color e0 = withA(P.accent, 0);
                    int one = 1;
                    pb.SetSurroundColors(&e0, &one);
                    g.FillPath(&pb, &gp);
                }
                int ms = (int)PS(110);
                if (Bitmap* mk = markFaded(ms)) g.DrawImage(mk, (INT)(W / 2 - ms / 2), (INT)PS(12), ms, ms);
                Font ft5(g_ffSemi, PS(18), g_semiStyle, UnitPixel);
                drawTextIn(g, g_mbTitle, &ft5, P.text, RectF(PS(24), PS(126), W - PS(48), PS(26)), 1);
                {
                    StringFormat sf;
                    sf.SetAlignment(StringAlignmentCenter);
                    SolidBrush tb(withA(P.text, 210));
                    g.DrawString(g_mbText, -1, &fb, RectF(PS(28), PS(162), W - PS(56), g_mbTextH + PS(6)), &sf, &tb);
                }
                RectF bv = mbBtn();
                premiumBtn(g, P, bv, PS(9), 1, g_mbHover ? 1.0f : 0.0f);
                drawTextIn(g, T(L"Закрыть"), &fbtn, CARBON_TEXT, bv, 1);
            } else {
            // значок: кружок с галочкой / i / !
            REAL d = PS(44), ix = PS(24), iy = PS(26);
            SolidBrush cb(withA(kc, 38));
            g.FillEllipse(&cb, ix, iy, d, d);
            Pen ring(withA(kc, 150), PS(1.5f));
            g.DrawEllipse(&ring, ix + PS(0.75f), iy + PS(0.75f), d - PS(1.5f), d - PS(1.5f));
            if (g_mbKind == 0) {
                Pen ck(kc, PS(3));
                ck.SetStartCap(LineCapRound);
                ck.SetEndCap(LineCapRound);
                ck.SetLineJoin(LineJoinRound);
                PointF pts[3] = {PointF(ix + d * 0.29f, iy + d * 0.52f), PointF(ix + d * 0.44f, iy + d * 0.66f), PointF(ix + d * 0.71f, iy + d * 0.37f)};
                g.DrawLines(&ck, pts, 3);
            } else if (g_mbKind == 3) {
                Pen xp(kc, PS(3));
                xp.SetStartCap(LineCapRound);
                xp.SetEndCap(LineCapRound);
                REAL c = d * 0.17f, cx = ix + d / 2, cy = iy + d / 2;
                g.DrawLine(&xp, cx - c, cy - c, cx + c, cy + c);
                g.DrawLine(&xp, cx - c, cy + c, cx + c, cy - c);
            } else {
                drawTextIn(g, g_mbKind == 2 ? L"!" : L"i", &fi, kc, RectF(ix, iy, d, d), 1);
            }
            REAL tx = PS(84);
            drawTextIn(g, g_mbTitle, &fh, P.text, RectF(tx, PS(24), PS(g_mbW) - tx - PS(24), PS(24)));
            drawTextWrap(g, g_mbText, &fb, withA(P.text, 210), RectF(tx, PS(52), PS(g_mbW) - tx - PS(24), g_mbTextH + PS(4)));
            RectF bv = mbBtn();
            premiumBtn(g, P, bv, PS(9), 1, g_mbHover ? 1.0f : 0.0f);
            drawTextIn(g, T(L"Понятно"), &fbtn, CARBON_TEXT, bv, 1);
            }
        }
        BitBlt(hdc, 0, 0, rc.right, rc.bottom, mdc, 0, 0, SRCCOPY);
        SelectObject(mdc, old);
        DeleteObject(bmp);
        DeleteDC(mdc);
        EndPaint(w, &ps);
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_TIMER:
        g_mbAlpha = min(255, g_mbAlpha + 40);
        SetLayeredWindowAttributes(w, 0, (BYTE)g_mbAlpha, LWA_ALPHA);
        if (g_mbAlpha >= 255) KillTimer(w, 1);
        return 0;
    case WM_MOUSEMOVE: {
        int h = mbBtn().Contains((REAL)(short)LOWORD(lp), (REAL)(short)HIWORD(lp)) ? 1 : 0;
        if (h != g_mbHover) {
            g_mbHover = h;
            InvalidateRect(w, nullptr, FALSE);
        }
        SetCursor(LoadCursorW(nullptr, h ? IDC_HAND : IDC_ARROW));
        return 0;
    }
    case WM_LBUTTONDOWN:
        if (mbBtn().Contains((REAL)(short)LOWORD(lp), (REAL)(short)HIWORD(lp))) mbClose();
        else { ReleaseCapture(); SendMessageW(w, WM_NCLBUTTONDOWN, HTCAPTION, 0); }
        return 0;
    case WM_KEYDOWN:
        if (wp == VK_RETURN || wp == VK_ESCAPE || wp == VK_SPACE) mbClose();
        return 0;
    case WM_CLOSE: mbClose(); return 0;
    case WM_DESTROY: g_mb = nullptr; g_mbDone = true; return 0;
    }
    return DefWindowProcW(w, msg, wp, lp);
}
static void appMessage(HWND owner, const wchar_t* title, const wchar_t* text, int kind) {
    if (g_mb) DestroyWindow(g_mb);
    static bool reg = false;
    if (!reg) {
        WNDCLASSEXW wc = {};
        wc.cbSize = sizeof(wc);
        wc.style = CS_DROPSHADOW;
        wc.lpfnWndProc = mbProc;
        wc.hInstance = g_inst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hIcon = g_iconBig;
        wc.hIconSm = g_iconSmall;
        wc.lpszClassName = L"ArcSyncMessage_horr1zzon";
        RegisterClassExW(&wc);
        reg = true;
    }
    HDC sdc = GetDC(nullptr);
    g_profDpi = GetDeviceCaps(sdc, LOGPIXELSY);
    g_mbTitle = title;
    g_mbText = T(text);
    g_mbKind = kind;
    g_mbW = kind == 5 ? 500 : 420;
    {
        Graphics g(sdc);
        Font fb(g_ffUI, PS(14), FontStyleRegular, UnitPixel);
        RectF lay(0, 0, kind == 5 ? PS(g_mbW) - PS(56) : PS(g_mbW) - PS(84) - PS(24), 2000), out;
        StringFormat sf;
        g.MeasureString(g_mbText, -1, &fb, lay, &sf, &out);
        g_mbTextH = out.Height;
    }
    ReleaseDC(nullptr, sdc);
    REAL contentB = kind == 5 ? PS(162) + g_mbTextH + PS(4) : max(PS(52) + g_mbTextH, PS(26) + PS(44));
    int ww = (int)PS(g_mbW), wh = (int)(contentB + PS(kind == 5 ? 26 : 22) + PS(38) + PS(22));
    RECT wa;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    int x = wa.left + (wa.right - wa.left - ww) / 2, y = wa.top + (wa.bottom - wa.top - wh) / 2;
    if (owner && IsWindowVisible(owner)) {  // по центру окна-владельца
        RECT orc;
        GetWindowRect(owner, &orc);
        x = (orc.left + orc.right - ww) / 2;
        y = (orc.top + orc.bottom - wh) / 2;
    }
    g_mb = CreateWindowExW(WS_EX_TOPMOST | WS_EX_LAYERED, L"ArcSyncMessage_horr1zzon", title, WS_POPUP, x, y, ww, wh, owner, nullptr,
                           g_inst, nullptr);
    if (!g_mb) return;
    const Pal& P = pal();
    int corner = 2;
    DwmSetWindowAttribute(g_mb, 33, &corner, sizeof(corner));
    COLORREF brd = RGB(P.border.GetR(), P.border.GetG(), P.border.GetB());
    DwmSetWindowAttribute(g_mb, 34, &brd, sizeof(brd));
    g_mbAlpha = 0;
    SetLayeredWindowAttributes(g_mb, 0, 0, LWA_ALPHA);
    SetTimer(g_mb, 1, 15, nullptr);
    g_mbHover = 0;
    g_mbDone = false;
    if (owner) EnableWindow(owner, FALSE);
    ShowWindow(g_mb, SW_SHOWNORMAL);
    SetForegroundWindow(g_mb);
    SetFocus(g_mb);
    // без звука: системный "дзинь" убран; окно появляется плавно
    MSG m;
    while (!g_mbDone && GetMessageW(&m, nullptr, 0, 0) > 0) {
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    if (owner) {
        EnableWindow(owner, TRUE);
        SetForegroundWindow(owner);
    }
}

// --- обратная связь ---
// Окно: никнейм, категория (список), тема, текст - все обязательны. Отправка на сервер статистики (POST /fb).
static const wchar_t* const FB_CATS[] = {L"Предложение по улучшению", L"Ошибка в работе программы", L"Вопрос",
                                         L"Внешний вид и интерфейс", L"Звуки и уведомления", L"Другое"};
static const int FB_NCATS = 6;
static HWND g_fb, g_fbNick, g_fbCat, g_fbSubj, g_fbText, g_fbContact;
static bool g_fbDone = false, g_fbSending = false;
static const wchar_t* g_fbErr[5];
static wchar_t g_fbStatus[160];
static bool g_fbStatusBad = false;
static int g_fbHover = 0;
static ULONGLONG g_fbLastSent = 0;
static const int FB_W = 520, FB_H = 716;
enum { WM_FB_SENT = WM_APP + 20, WM_FB_PROG = WM_APP + 21 };
static RectF fbBtn(int b) {
    return b == 2 ? RectF(PS(FB_W - 24 - 150), PS(FB_H - 24 - 38), PS(150), PS(38))
                  : RectF(PS(FB_W - 24 - 150 - 12 - 120), PS(FB_H - 24 - 38), PS(120), PS(38));
}
static const REAL FB_Y[4] = {100, 176, 252, 328};  // верх подписей полей
static const REAL FB_TEXT_H = 150;
// поля: 0 ник и 4 контакт - в одной строке пополам, остальные на всю ширину
static RectF fbBox(int i) {
    REAL half = (FB_W - 48 - 12) / 2.0f;
    int row = i == 4 ? 0 : i;
    REAL y = PS(FB_Y[row]) + PS(20), h = i == 3 ? PS(FB_TEXT_H) : PS(34);
    if (i == 0) return RectF(PS(24), y, PS(half), h);
    if (i == 4) return RectF(PS(24 + half + 12), y, PS(half), h);
    return RectF(PS(24), y, PS(FB_W - 48), h);
}

static HWND volatile g_gameWndSeen = nullptr;  // окно игры, замеченное на переднем плане главным потоком

// --- вложения: картинки, скриншоты, логи, zip ---
// До 5 файлов, до 8 МБ каждый, до 20 МБ вместе. Картинки сжимаются: шире 1920 точек - уменьшаем, bmp и тяжелые png -> jpeg.
// Исполняемые файлы не берем (сервер тоже проверяет, по содержимому).
static const int FB_ATT_N = 5;
static const size_t FB_ATT_MAX = 8u * 1024 * 1024, FB_ATT_TOTAL = 20u * 1024 * 1024;
struct FbAtt { std::wstring name; std::string data; bool img = false; Bitmap* thumb = nullptr; };
static std::vector<FbAtt> g_fbAtt;
static int g_fbAttHot = -1;  // плитка под мышью (для крестика)

static void fbAttClear() {
    for (auto& a : g_fbAtt) delete a.thumb;
    g_fbAtt.clear();
}
static std::wstring fbExt(const std::wstring& n) {
    size_t d = n.find_last_of(L'.');
    std::wstring e = d == std::wstring::npos ? L"" : n.substr(d + 1);
    for (auto& c : e) c = towlower(c);
    return e;
}
static bool encoderClsid(const wchar_t* mime, CLSID* out) {
    UINT n = 0, sz = 0;
    GetImageEncodersSize(&n, &sz);
    if (!sz) return false;
    std::vector<BYTE> buf(sz);
    ImageCodecInfo* ci = (ImageCodecInfo*)buf.data();
    GetImageEncoders(n, sz, ci);
    for (UINT i = 0; i < n; ++i)
        if (!wcscmp(ci[i].MimeType, mime)) { *out = ci[i].Clsid; return true; }
    return false;
}
// картинка -> jpeg (качество 85), не шире 1920 точек
static std::string fbJpeg(Bitmap* src) {
    UINT w = src->GetWidth(), h = src->GetHeight();
    if (!w || !h) return "";
    UINT nw = w, nh = h;
    if (nw > 1920) { nh = (UINT)((double)h * 1920 / w); nw = 1920; }
    Bitmap dst(nw, nh, PixelFormat24bppRGB);
    {
        Graphics g(&dst);
        g.Clear(Color(255, 255, 255, 255));  // прозрачность - на белом
        g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
        g.DrawImage(src, 0, 0, (INT)nw, (INT)nh);
    }
    CLSID jpg;
    if (!encoderClsid(L"image/jpeg", &jpg)) return "";
    EncoderParameters ep;
    ULONG q = 85;
    ep.Count = 1;
    ep.Parameter[0].Guid = EncoderQuality;
    ep.Parameter[0].Type = EncoderParameterValueTypeLong;
    ep.Parameter[0].NumberOfValues = 1;
    ep.Parameter[0].Value = &q;
    IStream* st = nullptr;
    if (CreateStreamOnHGlobal(nullptr, TRUE, &st) != S_OK) return "";
    std::string out;
    if (dst.Save(st, &jpg, &ep) == Ok) {
        STATSTG ss = {};
        st->Stat(&ss, STATFLAG_NONAME);
        out.resize((size_t)ss.cbSize.QuadPart);
        LARGE_INTEGER z = {};
        st->Seek(z, STREAM_SEEK_SET, nullptr);
        ULONG got = 0;
        st->Read(&out[0], (ULONG)out.size(), &got);
        out.resize(got);
    }
    st->Release();
    return out;
}
static Bitmap* fbThumb(Bitmap* src) {  // миниатюра для плитки: квадрат 120, "обрезка по центру"
    UINT w = src->GetWidth(), h = src->GetHeight();
    if (!w || !h) return nullptr;
    Bitmap* t = new Bitmap(120, 120, PixelFormat32bppPARGB);
    Graphics g(t);
    g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
    REAL s = max(120.0f / w, 120.0f / h);
    REAL dw = w * s, dh = h * s;
    g.DrawImage(src, RectF((120 - dw) / 2, (120 - dh) / 2, dw, dh));
    return t;
}
static Bitmap* bitmapFromBytes(const std::string& d) {
    IStream* st = SHCreateMemStream((const BYTE*)d.data(), (UINT)d.size());
    if (!st) return nullptr;
    Bitmap* b = Bitmap::FromStream(st);
    st->Release();
    if (b && b->GetLastStatus() != Ok) { delete b; b = nullptr; }
    return b;
}
static wchar_t g_fbAttErr[160];  // почему файл не прикрепился - строкой под вложениями
static void fbAttMsg(const wchar_t* m) {
    wcsncpy(g_fbAttErr, T(m), 159);
    g_fbAttErr[159] = 0;
    if (g_fb) InvalidateRect(g_fb, nullptr, FALSE);
}
// добавить вложение (уже прочитанное); false - отказано, причина в строке состояния
static bool fbAttAdd(std::wstring name, std::string data) {
    if ((int)g_fbAtt.size() >= FB_ATT_N) { fbAttMsg(L"Можно прикрепить не больше 5 файлов"); return false; }
    std::wstring e = fbExt(name);
    static const wchar_t* imgs[] = {L"png", L"jpg", L"jpeg", L"gif", L"webp", L"bmp"};
    static const wchar_t* texts[] = {L"txt", L"log", L"ini", L"json", L"csv", L"zip"};
    bool img = false, ok = false;
    for (auto x : imgs) if (e == x) img = ok = true;
    for (auto x : texts) if (e == x) ok = true;
    if (!ok || (data.size() >= 2 && data[0] == 'M' && data[1] == 'Z')) {
        fbAttMsg(L"Такой файл нельзя прикрепить: только картинки, txt, log, ini, json, csv и zip");
        return false;
    }
    FbAtt a;
    a.img = img;
    if (img) {
        Bitmap* b = (e == L"gif" || e == L"webp") ? nullptr : bitmapFromBytes(data);  // gif (анимация) и webp - как есть
        if (b) {
            if (b->GetWidth() > 1920 || e == L"bmp" || (e == L"png" && data.size() > 1500000) || data.size() > FB_ATT_MAX) {
                std::string j = fbJpeg(b);
                if (!j.empty()) {
                    data.swap(j);
                    size_t d = name.find_last_of(L'.');
                    name = (d == std::wstring::npos ? name : name.substr(0, d)) + L".jpg";
                }
            }
            a.thumb = fbThumb(b);
            delete b;
        } else if (e != L"gif" && e != L"webp") {
            fbAttMsg(L"Не удалось открыть картинку");
            return false;
        } else if (Bitmap* t = bitmapFromBytes(data)) {  // миниатюра gif/webp, если Windows умеет
            a.thumb = fbThumb(t);
            delete t;
        }
    }
    if (data.empty() || data.size() > FB_ATT_MAX) {
        delete a.thumb;
        fbAttMsg(L"Файл больше 8 МБ - уменьшите его или сожмите в zip");
        return false;
    }
    size_t total = data.size();
    for (auto& x : g_fbAtt) total += x.data.size();
    if (total > FB_ATT_TOTAL) {
        delete a.thumb;
        fbAttMsg(L"Все вложения вместе - не больше 20 МБ");
        return false;
    }
    a.name = name;
    a.data.swap(data);
    g_fbAtt.push_back(std::move(a));
    g_fbAttErr[0] = 0;
    if (g_fb) InvalidateRect(g_fb, nullptr, FALSE);
    return true;
}
static void fbAttAddFile(const wchar_t* path) {
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) { fbAttMsg(L"Не удалось открыть файл"); return; }
    LARGE_INTEGER sz = {};
    GetFileSizeEx(f, &sz);
    const wchar_t* nm = wcsrchr(path, L'\\');
    std::wstring name = nm ? nm + 1 : path, e = fbExt(name);
    bool img = e == L"png" || e == L"jpg" || e == L"jpeg" || e == L"bmp";
    // большие картинки можно - их сожмем; остальное - до 8 МБ сразу
    if (sz.QuadPart > (LONGLONG)(img ? 60u * 1024 * 1024 : FB_ATT_MAX)) {
        CloseHandle(f);
        fbAttMsg(L"Файл больше 8 МБ - уменьшите его или сожмите в zip");
        return;
    }
    std::string d((size_t)sz.QuadPart, '\0');
    DWORD got = 0;
    bool ok = sz.QuadPart == 0 || ReadFile(f, &d[0], (DWORD)d.size(), &got, nullptr);
    CloseHandle(f);
    if (!ok || got != d.size()) { fbAttMsg(L"Не удалось прочитать файл"); return; }
    fbAttAdd(name, std::move(d));
}
static void fbAttPick() {
    std::vector<wchar_t> buf(32768, 0);
    OPENFILENAMEW of = {};
    of.lStructSize = sizeof(of);
    of.hwndOwner = g_fb;
    of.lpstrFilter = cfg.lang == 2 ? L"Bilder, Logs, Archive\0*.png;*.jpg;*.jpeg;*.gif;*.webp;*.bmp;*.txt;*.log;*.ini;*.json;*.csv;*.zip\0"
                                     L"Bilder\0*.png;*.jpg;*.jpeg;*.gif;*.webp;*.bmp\0Text und Logs\0*.txt;*.log;*.ini;*.json;*.csv\0Archive\0*.zip\0"
                   : cfg.lang ? L"Images, logs, archives\0*.png;*.jpg;*.jpeg;*.gif;*.webp;*.bmp;*.txt;*.log;*.ini;*.json;*.csv;*.zip\0"
                                L"Images\0*.png;*.jpg;*.jpeg;*.gif;*.webp;*.bmp\0Text and logs\0*.txt;*.log;*.ini;*.json;*.csv\0Archives\0*.zip\0"
                              : L"Картинки, логи, архивы\0*.png;*.jpg;*.jpeg;*.gif;*.webp;*.bmp;*.txt;*.log;*.ini;*.json;*.csv;*.zip\0"
                                L"Картинки\0*.png;*.jpg;*.jpeg;*.gif;*.webp;*.bmp\0Текст и логи\0*.txt;*.log;*.ini;*.json;*.csv\0Архивы\0*.zip\0";
    of.lpstrFile = buf.data();
    of.nMaxFile = (DWORD)buf.size();
    of.Flags = OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_ALLOWMULTISELECT | OFN_HIDEREADONLY;
    if (!GetOpenFileNameW(&of)) return;
    std::wstring dir = buf.data();
    const wchar_t* p = buf.data() + dir.size() + 1;
    if (!*p) { fbAttAddFile(dir.c_str()); return; }  // один файл - полный путь
    for (; *p; p += wcslen(p) + 1) fbAttAddFile((dir + L"\\" + p).c_str());
}
static std::wstring fbNowName(const wchar_t* prefix) {
    SYSTEMTIME t;
    GetLocalTime(&t);
    wchar_t b[96];
    swprintf(b, 96, L"%ls %04d-%02d-%02d %02d-%02d-%02d.jpg", T(prefix), t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    return b;
}
static void fbAttBitmap(Bitmap* b, const wchar_t* prefix) {
    std::string j = fbJpeg(b);
    if (j.empty()) { fbAttMsg(L"Не удалось сохранить картинку"); return; }
    fbAttAdd(fbNowName(prefix), std::move(j));
}
// снимок экрана, где идет игра (или основного), без окна обратной связи
static void fbAttScreenshot() {
    if ((int)g_fbAtt.size() >= FB_ATT_N) { fbAttMsg(L"Можно прикрепить не больше 5 файлов"); return; }
    HWND src = g_gameWndSeen && IsWindow(g_gameWndSeen) ? g_gameWndSeen : nullptr;
    MONITORINFO mi = {sizeof(mi)};
    GetMonitorInfoW(src ? MonitorFromWindow(src, MONITOR_DEFAULTTOPRIMARY) : MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY), &mi);
    RECT r = mi.rcMonitor;
    ShowWindow(g_fb, SW_HIDE);
    Sleep(250);  // окно успело исчезнуть с экрана
    int w = r.right - r.left, h = r.bottom - r.top;
    HDC sdc = GetDC(nullptr), mdc = CreateCompatibleDC(sdc);
    HBITMAP hb = CreateCompatibleBitmap(sdc, w, h);
    HGDIOBJ old = SelectObject(mdc, hb);
    BitBlt(mdc, 0, 0, w, h, sdc, r.left, r.top, SRCCOPY | CAPTUREBLT);
    SelectObject(mdc, old);
    DeleteDC(mdc);
    ReleaseDC(nullptr, sdc);
    ShowWindow(g_fb, SW_SHOWNORMAL);
    SetForegroundWindow(g_fb);
    Bitmap* b = Bitmap::FromHBITMAP(hb, nullptr);
    if (b) { fbAttBitmap(b, L"Снимок экрана"); delete b; }
    DeleteObject(hb);
}
// Ctrl+V: файлы из проводника или картинка из буфера (скриншот); true - обработали
static bool fbAttPaste() {
    if (IsClipboardFormatAvailable(CF_HDROP)) {
        if (!OpenClipboard(g_fb)) return false;
        HDROP hd = (HDROP)GetClipboardData(CF_HDROP);
        std::vector<std::wstring> files;
        if (hd) {
            UINT n = DragQueryFileW(hd, 0xFFFFFFFF, nullptr, 0);
            for (UINT i = 0; i < n; ++i) {
                wchar_t p[MAX_PATH * 2];
                if (DragQueryFileW(hd, i, p, MAX_PATH * 2)) files.push_back(p);
            }
        }
        CloseClipboard();
        for (auto& f : files) fbAttAddFile(f.c_str());
        return !files.empty();
    }
    if ((IsClipboardFormatAvailable(CF_BITMAP) || IsClipboardFormatAvailable(CF_DIB)) && !IsClipboardFormatAvailable(CF_UNICODETEXT)) {
        if (!OpenClipboard(g_fb)) return false;
        HBITMAP hb = (HBITMAP)GetClipboardData(CF_BITMAP);
        Bitmap* b = hb ? Bitmap::FromHBITMAP(hb, (HPALETTE)GetClipboardData(CF_PALETTE)) : nullptr;
        CloseClipboard();
        if (!b) return false;
        fbAttBitmap(b, L"Скриншот");
        delete b;
        return true;
    }
    return false;
}
// раскладка блока вложений
static const REAL FB_ATT_Y = 526;  // строка "Вложения" с кнопками
static RectF fbAttBtn(int k) {    // 0 - прикрепить файл, 1 - снимок экрана
    return k == 0 ? RectF(PS(FB_W - 24 - 160 - 8 - 150), PS(FB_ATT_Y), PS(150), PS(30)) : RectF(PS(FB_W - 24 - 160), PS(FB_ATT_Y), PS(160), PS(30));
}
static RectF fbAttZone() { return RectF(PS(24), PS(FB_ATT_Y + 40), PS(FB_W - 48), PS(64)); }
static RectF fbAttTile(int i) { return RectF(PS(24) + i * PS(92), PS(FB_ATT_Y + 40), PS(84), PS(64)); }
static RectF fbAttX(int i) { RectF t = fbAttTile(i); return RectF(t.GetRight() - PS(24), t.Y + PS(4), PS(20), PS(20)); }
static std::wstring fbSize(size_t n) {
    wchar_t b[32];
    if (n >= 1048576) swprintf(b, 32, T(L"%.1f МБ"), n / 1048576.0);
    else swprintf(b, 32, T(L"%d КБ"), (int)max((size_t)1, n / 1024));
    return b;
}
static void fbAttPaint(Graphics& g, const Pal& P) {
    if (g_fbAttErr[0]) {
        Font fe(g_ffUI, PS(12.5f), FontStyleRegular, UnitPixel);
        drawTextFit(g, g_fbAttErr, &fe, P.bad, RectF(PS(26), PS(FB_ATT_Y + 108), PS(FB_W - 52), PS(18)), 0);
    }
    Font fl(g_ffSemi, PS(12.5f), g_semiStyle, UnitPixel), fs(g_ffUI, PS(11.5f), FontStyleRegular, UnitPixel),
        fbt(g_ffSemi, PS(12.5f), g_semiStyle, UnitPixel), fx(g_ffSemi, PS(11), g_semiStyle, UnitPixel);
    drawTextIn(g, T(L"Вложения"), &fl, P.muted, RectF(PS(24), PS(FB_ATT_Y), PS(110), PS(30)));
    wchar_t cnt[48];
    swprintf(cnt, 48, L"%d / 5", (int)g_fbAtt.size());
    drawTextIn(g, cnt, &fs, withA(P.muted, 170), RectF(PS(24) + PS(78), PS(FB_ATT_Y), PS(140), PS(30)));
    const wchar_t* lab[2] = {L"Прикрепить файл", L"Снимок экрана"};
    for (int k = 0; k < 2; ++k) {
        RectF b = fbAttBtn(k);
        bool hot = g_fbHover == 10 + k;
        premiumBtn(g, P, b, PS(8), 0, hot ? 1.0f : 0.0f);
        // значок: скрепка / рамка снимка
        Pen ip(hot ? CARBON_TEXT : Color(255, 160, 168, 182), PS(1.5f));
        ip.SetStartCap(LineCapRound);
        ip.SetEndCap(LineCapRound);
        REAL ix = b.X + PS(16), iy = b.Y + b.Height / 2;
        if (k == 0) {
            g.DrawArc(&ip, ix - PS(4), iy - PS(7), PS(8), PS(8), 180, 180);
            g.DrawLine(&ip, ix - PS(4), iy - PS(3), ix - PS(4), iy + PS(4));
            g.DrawLine(&ip, ix + PS(4), iy - PS(3), ix + PS(4), iy + PS(2));
            g.DrawArc(&ip, ix - PS(4), iy + PS(1), PS(8), PS(6), 0, 180);
        } else {
            REAL c = PS(6), l = PS(3);
            g.DrawLine(&ip, ix - c, iy - c + l, ix - c, iy - c); g.DrawLine(&ip, ix - c, iy - c, ix - c + l, iy - c);
            g.DrawLine(&ip, ix + c - l, iy - c, ix + c, iy - c); g.DrawLine(&ip, ix + c, iy - c, ix + c, iy - c + l);
            g.DrawLine(&ip, ix - c, iy + c - l, ix - c, iy + c); g.DrawLine(&ip, ix - c, iy + c, ix - c + l, iy + c);
            g.DrawLine(&ip, ix + c - l, iy + c, ix + c, iy + c); g.DrawLine(&ip, ix + c, iy + c, ix + c, iy + c - l);
            fillCircle(g, hot ? CARBON_TEXT : Color(255, 160, 168, 182), ix, iy, PS(2));
        }
        drawTextFit(g, T(lab[k]), &fbt, CARBON_TEXT, RectF(b.X + PS(30), b.Y, b.Width - PS(36), b.Height), 0);
    }
    if (g_fbAtt.empty()) {  // пусто - подсказка: перетащить или Ctrl+V
        RectF z = fbAttZone();
        Pen dp(withA(P.muted, 110), 1.0f);
        dp.SetDashStyle(DashStyleDash);
        GraphicsPath zp;
        roundPath(zp, z.X + 0.5f, z.Y + 0.5f, z.Width - 1, z.Height - 1, PS(10));
        g.DrawPath(&dp, &zp);
        drawTextFit(g, T(L"Перетащите сюда скрины, логи или zip - или вставьте скриншот через Ctrl+V"), &fs, withA(P.muted, 200), RectF(z.X + PS(12), z.Y, z.Width - PS(24), z.Height), 1);
        return;
    }
    for (int i = 0; i < (int)g_fbAtt.size(); ++i) {
        const FbAtt& a = g_fbAtt[i];
        RectF t = fbAttTile(i);
        GraphicsPath tp;
        roundPath(tp, t.X, t.Y, t.Width, t.Height, PS(10));
        if (a.thumb) {
            GraphicsState st = g.Save();
            Region rg(&tp);
            g.SetClip(&rg, CombineModeIntersect);
            REAL s = max(t.Width, t.Height);
            g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
            g.DrawImage(a.thumb, RectF(t.X + (t.Width - s) / 2, t.Y + (t.Height - s) / 2, s, s));
            LinearGradientBrush sh(PointF(0, t.GetBottom() - PS(22)), PointF(0, t.GetBottom() + 1), Color(0, 0, 0, 0), Color(190, 0, 0, 0));
            g.FillRectangle(&sh, RectF(t.X, t.GetBottom() - PS(22), t.Width, PS(22)));
            g.Restore(st);
            drawTextIn(g, fbSize(a.data.size()).c_str(), &fx, Color(255, 255, 255, 255), RectF(t.X + PS(6), t.GetBottom() - PS(18), t.Width - PS(10), PS(16)));
        } else {
            fillRound(g, P.chip, t, PS(10));
            std::wstring e = fbExt(a.name);
            for (auto& c : e) c = towupper(c);
            drawTextIn(g, e.c_str(), &fl, P.accent, RectF(t.X, t.Y + PS(8), t.Width, PS(20)), 1);
            drawTextFit(g, a.name.c_str(), &fx, P.text, RectF(t.X + PS(6), t.Y + PS(27), t.Width - PS(12), PS(16)), 1);
            drawTextIn(g, fbSize(a.data.size()).c_str(), &fx, P.muted, RectF(t.X, t.Y + PS(43), t.Width, PS(16)), 1);
        }
        strokeRound(g, g_fbAttHot == i ? withA(P.accent, 170) : P.chipEdge, 1.0f, t, PS(10));
        if (g_fbAttHot == i) {  // крестик - убрать
            RectF x = fbAttX(i);
            bool xh = g_fbHover == 20 + i;
            fillCircle(g, xh ? P.bad : Color(200, 0, 0, 0), x.X + x.Width / 2, x.Y + x.Height / 2, x.Width / 2);
            Pen xp(Color(255, 255, 255, 255), PS(1.5f));
            xp.SetStartCap(LineCapRound);
            xp.SetEndCap(LineCapRound);
            REAL cx = x.X + x.Width / 2, cy = x.Y + x.Height / 2, c = PS(3.5f);
            g.DrawLine(&xp, cx - c, cy - c, cx + c, cy + c);
            g.DrawLine(&xp, cx - c, cy + c, cx + c, cy - c);
        }
    }
}
// какой элемент блока вложений под мышью: 10/11 кнопки, 20+i крестик плитки; tile - номер плитки
static int fbAttHit(REAL x, REAL y, int* tile) {
    *tile = -1;
    for (int k = 0; k < 2; ++k) if (fbAttBtn(k).Contains(x, y)) return 10 + k;
    for (int i = 0; i < (int)g_fbAtt.size(); ++i)
        if (fbAttTile(i).Contains(x, y)) {
            *tile = i;
            if (fbAttX(i).Contains(x, y)) return 20 + i;
            return 0;
        }
    return 0;
}
static std::string urlEnc(const std::wstring& w) {
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string u(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &u[0], n, nullptr, nullptr);
    std::string o;
    char hx[4];
    for (unsigned char c : u) {
        if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') o += (char)c;
        else { snprintf(hx, 4, "%%%02X", c); o += hx; }
    }
    return o;
}


// --- выпадающий список в стиле приложения (категории обратной связи, шрифты в "Стилях") ---
// Поле - дочернее окно, рисуется само; список - всплывающее окно со скруглением, тенью, плавным появлением,
// прокруткой (колесо, свой тонкий ползунок) и поиском по первым буквам.
static REAL dS(const DropCtl* d, REAL v) { return d->settings ? SF(v) : PS(v); }
static const Pal& dPal(const DropCtl* d) { return d->settings ? spal() : pal(); }
static DropCtl* dropOf(HWND w) { return (DropCtl*)GetWindowLongPtrW(w, GWLP_USERDATA); }
static int dropVisible(const DropCtl* d) { return min(d->count, d->maxVisible); }
static void dropEnsureVisible(DropCtl* d) {
    int vis = dropVisible(d);
    if (d->hot < 0) return;
    if (d->hot < d->top) d->top = d->hot;
    if (d->hot >= d->top + vis) d->top = d->hot - vis + 1;
    d->top = max(0, min(d->top, d->count - vis));
}
static void dropClose(DropCtl* d) {
    if (!d->list) return;
    HWND l = d->list;
    d->list = nullptr;
    d->closedAt = GetTickCount64();
    if (GetCapture() == l) ReleaseCapture();
    DestroyWindow(l);
    if (d->field) InvalidateRect(d->field, nullptr, FALSE);
}
static void dropSetSel(DropCtl* d, int sel, bool notify) {
    if (sel < 0 || sel >= d->count) return;
    bool changed = sel != d->sel;
    d->sel = sel;
    if (d->field) InvalidateRect(d->field, nullptr, FALSE);
    if (notify && changed && d->onChange) d->onChange(sel);
}
static void drawChevron(Graphics& g, REAL cx, REAL cy, REAL s, REAL w, const Color& c, bool up) {
    Pen pn(c, w);
    pn.SetStartCap(LineCapRound);
    pn.SetEndCap(LineCapRound);
    pn.SetLineJoin(LineJoinRound);
    REAL dy = up ? -s / 2 : s / 2;
    PointF pts[3] = {PointF(cx - s, cy - dy), PointF(cx, cy + dy), PointF(cx + s, cy - dy)};
    g.DrawLines(&pn, pts, 3);
}
// текст пункта; для списка шрифтов - самим шрифтом (если он есть в системе)
static void dropDrawLabel(Graphics& g, const DropCtl* d, int i, const RectF& r, const Color& c, bool semi) {
    const wchar_t* s = d->label(i);
    REAL fs = dS(d, d->settings ? 14 : 14.5f);
    if (d->fontPreview && i > 0) {
        FontFamily ff(s);
        if (ff.GetLastStatus() == Ok && ff.IsStyleAvailable(FontStyleRegular)) {
            Font f(&ff, fs + dS(d, 1), FontStyleRegular, UnitPixel);
            drawTextIn(g, s, &f, c, r);
            return;
        }
    }
    Font f(semi ? g_ffSemi : g_ffUI, fs, semi ? g_semiStyle : FontStyleRegular, UnitPixel);
    drawTextIn(g, s, &f, c, r);
}
static int dropHitList(DropCtl* d, int x, int y) {
    RECT rc;
    GetClientRect(d->list, &rc);
    REAL pad = dS(d, 6), ih = dS(d, d->itemH);
    if (x < 0 || x >= rc.right || y < pad || y >= rc.bottom - pad) return -1;
    int i = d->top + (int)((y - pad) / ih);
    return i < d->count ? i : -1;
}
static LRESULT CALLBACK dropListProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCCREATE) SetWindowLongPtrW(w, GWLP_USERDATA, (LONG_PTR)((CREATESTRUCTW*)lp)->lpCreateParams);
    DropCtl* d = dropOf(w);
    if (!d) return DefWindowProcW(w, msg, wp, lp);
    switch (msg) {
    case WM_PAINT: {
        const Pal& P = dPal(d);
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(w, &ps);
        RECT rc;
        GetClientRect(w, &rc);
        HDC mdc = CreateCompatibleDC(hdc);
        HBITMAP bmp = CreateCompatibleBitmap(hdc, rc.right, rc.bottom);
        HGDIOBJ old = SelectObject(mdc, bmp);
        {
            Graphics g(mdc);
            g.SetSmoothingMode(SmoothingModeAntiAlias);
            g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
            g.Clear(P.card);
            Pen bp(P.chipEdge, 1.0f);
            g.DrawRectangle(&bp, 0.5f, 0.5f, (REAL)rc.right - 1.0f, (REAL)rc.bottom - 1.0f);
            REAL pad = dS(d, 6), ih = dS(d, d->itemH);
            int vis = dropVisible(d);
            bool scroll = d->count > vis;
            REAL right = (REAL)rc.right - pad - (scroll ? dS(d, 8) : 0);
            for (int k = 0; k < vis; ++k) {
                int i = d->top + k;
                RectF r(pad, pad + k * ih, right - pad, ih);
                bool sel = d->sel == i, hot = d->hot == i;
                if (hot) fillRound(g, sel ? withA(P.accent, 46) : P.hover, r, dS(d, 7));
                else if (sel) fillRound(g, withA(P.accent, 28), r, dS(d, 7));
                if (sel) {
                    SolidBrush ab(P.accent);
                    g.FillRectangle(&ab, r.X + dS(d, 2), r.Y + r.Height * 0.28f, dS(d, 3), r.Height * 0.44f);
                }
                dropDrawLabel(g, d, i, RectF(r.X + dS(d, 14), r.Y, r.Width - dS(d, 46), r.Height),
                              sel ? P.accent : (hot ? P.text : withA(P.text, 215)), sel && !d->fontPreview);
                if (sel) {
                    Pen ck(P.accent, dS(d, 2));
                    ck.SetStartCap(LineCapRound);
                    ck.SetEndCap(LineCapRound);
                    ck.SetLineJoin(LineJoinRound);
                    REAL cx = r.GetRight() - dS(d, 20), cy = r.Y + r.Height / 2;
                    PointF pts[3] = {PointF(cx - dS(d, 6), cy), PointF(cx - dS(d, 2), cy + dS(d, 4)), PointF(cx + dS(d, 6), cy - dS(d, 4))};
                    g.DrawLines(&ck, pts, 3);
                }
            }
            if (scroll) {  // тонкий ползунок прокрутки
                REAL th = (REAL)rc.bottom - pad * 2, tx = (REAL)rc.right - pad - dS(d, 4);
                REAL kh = max(dS(d, 24), th * vis / d->count);
                REAL ky = pad + (th - kh) * d->top / (REAL)(d->count - vis);
                fillRound(g, withA(P.text, 18), RectF(tx, pad, dS(d, 4), th), dS(d, 2));
                fillRound(g, withA(P.text, d->dragThumb ? 150 : 90), RectF(tx, ky, dS(d, 4), kh), dS(d, 2));
            }
        }
        BitBlt(hdc, 0, 0, rc.right, rc.bottom, mdc, 0, 0, SRCCOPY);
        SelectObject(mdc, old);
        DeleteObject(bmp);
        DeleteDC(mdc);
        EndPaint(w, &ps);
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_MOUSEWHEEL: {  // колесико над открытым списком (шрифты и т.п.) - листаем список
        int dir = GET_WHEEL_DELTA_WPARAM(wp) < 0 ? 1 : -1;
        int vis = dropVisible(d);
        d->top = max(0, min(d->count - vis, d->top + dir * 3));
        InvalidateRect(w, nullptr, FALSE);
        return 0;
    }
    case WM_TIMER:
        d->alpha = min(255, d->alpha + 50);
        SetLayeredWindowAttributes(w, 0, (BYTE)d->alpha, LWA_ALPHA);
        if (d->alpha >= 255) KillTimer(w, 1);
        return 0;
    case WM_MOUSEMOVE: {
        int x = (short)LOWORD(lp), y = (short)HIWORD(lp);
        if (d->dragThumb) {  // перетаскивание ползунка
            RECT rc;
            GetClientRect(w, &rc);
            REAL pad = dS(d, 6), th = (REAL)rc.bottom - pad * 2;
            int vis = dropVisible(d);
            REAL kh = max(dS(d, 24), th * vis / d->count);
            REAL f = (y - d->dragOff - pad) / max(1.0f, th - kh);
            d->top = max(0, min(d->count - vis, (int)(f * (d->count - vis) + 0.5f)));
            InvalidateRect(w, nullptr, FALSE);
            return 0;
        }
        int h = dropHitList(d, x, y);
        if (h != d->hot && h >= 0) {
            d->hot = h;
            InvalidateRect(w, nullptr, FALSE);
        }
        SetCursor(LoadCursorW(nullptr, h >= 0 ? IDC_HAND : IDC_ARROW));
        return 0;
    }
    case WM_LBUTTONDOWN: {
        int x = (short)LOWORD(lp), y = (short)HIWORD(lp);
        RECT rc;
        GetClientRect(w, &rc);
        int vis = dropVisible(d);
        if (d->count > vis && x >= rc.right - dS(d, 18) && x < rc.right && y >= 0 && y < rc.bottom) {  // полоса прокрутки
            REAL pad = dS(d, 6), th = (REAL)rc.bottom - pad * 2;
            REAL kh = max(dS(d, 24), th * vis / d->count);
            REAL ky = pad + (th - kh) * d->top / (REAL)(d->count - vis);
            if (y >= ky && y <= ky + kh) {
                d->dragThumb = true;
                d->dragOff = y - ky;
            } else {
                d->top = max(0, min(d->count - vis, d->top + (y < ky ? -vis : vis)));
            }
            InvalidateRect(w, nullptr, FALSE);
            return 0;
        }
        int h = dropHitList(d, x, y);
        dropClose(d);  // клик мимо списка - просто закрыть
        if (h >= 0) dropSetSel(d, h, true);
        return 0;
    }
    case WM_LBUTTONUP:
        if (d->dragThumb) {
            d->dragThumb = false;
            InvalidateRect(w, nullptr, FALSE);
        }
        return 0;
    case WM_RBUTTONDOWN: dropClose(d); return 0;
    case WM_CAPTURECHANGED:
        if ((HWND)lp != w && d->list == w) dropClose(d);
        return 0;
    }
    return DefWindowProcW(w, msg, wp, lp);
}
static void dropOpen(DropCtl* d) {
    if (d->list || !d->field) return;
    static bool reg = false;
    if (!reg) {
        WNDCLASSEXW wc = {};
        wc.cbSize = sizeof(wc);
        wc.style = CS_DROPSHADOW;
        wc.lpfnWndProc = dropListProc;
        wc.hInstance = g_inst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = L"ArcSyncDropList_horr1zzon";
        RegisterClassExW(&wc);
        reg = true;
    }
    RECT fr;
    GetWindowRect(d->field, &fr);
    int vis = dropVisible(d);
    int lw = max((int)(fr.right - fr.left), (int)dS(d, d->minListW)), lh = (int)(dS(d, 6) * 2 + dS(d, d->itemH) * vis);
    int y = fr.bottom + (int)dS(d, 4);
    MONITORINFO mi = {sizeof(mi)};
    GetMonitorInfoW(MonitorFromRect(&fr, MONITOR_DEFAULTTONEAREST), &mi);
    if (y + lh > mi.rcWork.bottom) y = fr.top - (int)dS(d, 4) - lh;  // не влезает вниз - открываем вверх
    int x = min((int)fr.left, (int)mi.rcWork.right - lw);
    d->hot = d->sel >= 0 ? d->sel : 0;
    d->top = d->hot - vis / 2;
    d->top = max(0, min(d->top, d->count - vis));
    d->dragThumb = false;
    d->list = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_LAYERED, L"ArcSyncDropList_horr1zzon", L"",
                              WS_POPUP, x, y, lw, lh, GetAncestor(d->field, GA_ROOT), nullptr, g_inst, d);
    if (!d->list) return;
    int corner = 3;  // DWMWCP_ROUNDSMALL
    DwmSetWindowAttribute(d->list, 33, &corner, sizeof(corner));
    const Pal& P = dPal(d);
    COLORREF brd = RGB(P.chipEdge.GetR(), P.chipEdge.GetG(), P.chipEdge.GetB());
    DwmSetWindowAttribute(d->list, 34, &brd, sizeof(brd));
    d->alpha = 60;
    SetLayeredWindowAttributes(d->list, 0, (BYTE)d->alpha, LWA_ALPHA);
    SetTimer(d->list, 1, 15, nullptr);
    ShowWindow(d->list, SW_SHOWNOACTIVATE);
    SetCapture(d->list);
    InvalidateRect(d->field, nullptr, FALSE);
}
// поиск по первым буквам (удобно в длинном списке шрифтов)
static void dropTypeAhead(DropCtl* d, wchar_t ch) {
    ULONGLONG now = GetTickCount64();
    size_t n = now - d->typedAt > 900 ? 0 : wcslen(d->typed);
    if (n < 30) { d->typed[n] = ch; d->typed[n + 1] = 0; }
    d->typedAt = now;
    size_t tl = wcslen(d->typed);
    int start = d->list ? max(0, d->hot) : max(0, d->sel);
    for (int k = 0; k < d->count; ++k) {
        int i = (start + (tl == 1 ? 1 : 0) + k) % d->count;
        if (!_wcsnicmp(d->label(i), d->typed, tl)) {
            if (d->list) {
                d->hot = i;
                dropEnsureVisible(d);
                InvalidateRect(d->list, nullptr, FALSE);
            } else {
                dropSetSel(d, i, true);
            }
            return;
        }
    }
}
static LRESULT CALLBACK dropFieldProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCCREATE) SetWindowLongPtrW(w, GWLP_USERDATA, (LONG_PTR)((CREATESTRUCTW*)lp)->lpCreateParams);
    DropCtl* d = dropOf(w);
    if (!d) return DefWindowProcW(w, msg, wp, lp);
    switch (msg) {
    case WM_PAINT: {
        const Pal& P = dPal(d);
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(w, &ps);
        RECT rc;
        GetClientRect(w, &rc);
        HDC mdc = CreateCompatibleDC(hdc);
        HBITMAP bmp = CreateCompatibleBitmap(hdc, rc.right, rc.bottom);
        HGDIOBJ old = SelectObject(mdc, bmp);
        {
            Graphics g(mdc);
            g.SetSmoothingMode(SmoothingModeAntiAlias);
            g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
            g.Clear(d->onCard ? P.card : P.bg);
            RectF box(0.5f, 0.5f, (REAL)rc.right - 1.0f, (REAL)rc.bottom - 1.0f);
            bool open = d->list != nullptr, foc = GetFocus() == w;
            fillRound(g, d->hover && !open ? P.hover : P.chip, box, dS(d, d->settings ? 7 : 8));
            strokeRound(g, open || foc ? P.accent : (d->hover ? withA(P.text, 90) : P.chipEdge), open || foc ? 1.5f : 1.0f, box,
                        dS(d, d->settings ? 7 : 8));
            RectF tr(dS(d, d->settings ? 10 : 12), 0, (REAL)rc.right - dS(d, 44), (REAL)rc.bottom);
            if (d->sel >= 0) dropDrawLabel(g, d, d->sel, tr, P.text, false);
            else {
                Font f(g_ffUI, dS(d, 14.5f), FontStyleRegular, UnitPixel);
                drawTextIn(g, d->placeholder ? d->placeholder : L"", &f, P.muted, tr);
            }
            drawChevron(g, (REAL)rc.right - dS(d, 18), (REAL)rc.bottom / 2, dS(d, 4.5f), dS(d, 1.8f), open || foc ? P.accent : P.muted, open);
        }
        BitBlt(hdc, 0, 0, rc.right, rc.bottom, mdc, 0, 0, SRCCOPY);
        SelectObject(mdc, old);
        DeleteObject(bmp);
        DeleteDC(mdc);
        EndPaint(w, &ps);
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_SETFOCUS:
    case WM_KILLFOCUS:
        if (msg == WM_KILLFOCUS) dropClose(d);
        InvalidateRect(w, nullptr, FALSE);
        InvalidateRect(GetParent(w), nullptr, FALSE);
        return 0;
    case WM_MOUSEMOVE:
        if (!d->hover) {
            d->hover = true;
            TRACKMOUSEEVENT t = {sizeof(t), TME_LEAVE, w, 0};
            TrackMouseEvent(&t);
            InvalidateRect(w, nullptr, FALSE);
        }
        SetCursor(LoadCursorW(nullptr, IDC_HAND));
        return 0;
    case WM_MOUSELEAVE:
        d->hover = false;
        InvalidateRect(w, nullptr, FALSE);
        return 0;
    case WM_LBUTTONDOWN:
        SetFocus(w);
        if (!d->list && GetTickCount64() - d->closedAt > 200) dropOpen(d);  // повторный клик по полю - закрыть
        return 0;
    case WM_MOUSEWHEEL: {
        int dir = GET_WHEEL_DELTA_WPARAM(wp) < 0 ? 1 : -1;
        if (d->list) {
            int vis = dropVisible(d);
            d->top = max(0, min(d->count - vis, d->top + dir * 3));
            InvalidateRect(d->list, nullptr, FALSE);
        } else if (GetFocus() == w) {
            dropSetSel(d, max(0, min(d->count - 1, d->sel + dir)), true);
        }
        return 0;
    }
    case WM_GETDLGCODE: return DLGC_WANTARROWS | DLGC_WANTCHARS;
    case WM_KEYDOWN:
        if (d->list) {
            int vis = dropVisible(d);
            if (wp == VK_DOWN || wp == VK_UP || wp == VK_NEXT || wp == VK_PRIOR || wp == VK_HOME || wp == VK_END) {
                int h = d->hot < 0 ? 0 : d->hot;
                h = wp == VK_DOWN ? h + 1 : wp == VK_UP ? h - 1 : wp == VK_NEXT ? h + vis : wp == VK_PRIOR ? h - vis : wp == VK_HOME ? 0 : d->count - 1;
                d->hot = max(0, min(d->count - 1, h));
                dropEnsureVisible(d);
                InvalidateRect(d->list, nullptr, FALSE);
            } else if (wp == VK_RETURN || wp == VK_SPACE || wp == VK_TAB) {
                int h = d->hot;
                dropClose(d);
                if (h >= 0) dropSetSel(d, h, true);
            } else if (wp == VK_ESCAPE || wp == VK_F4) {
                dropClose(d);
            }
            return 0;
        }
        if (wp == VK_SPACE || wp == VK_F4) { dropOpen(d); return 0; }
        if (wp == VK_DOWN) { dropSetSel(d, min(d->count - 1, d->sel + 1), true); return 0; }
        if (wp == VK_UP) { dropSetSel(d, max(0, d->sel - 1), true); return 0; }
        if (wp == VK_HOME) { dropSetSel(d, 0, true); return 0; }
        if (wp == VK_END) { dropSetSel(d, d->count - 1, true); return 0; }
        break;
    case WM_SYSKEYDOWN:
        if (wp == VK_DOWN || wp == VK_UP) { d->list ? dropClose(d) : dropOpen(d); return 0; }
        break;
    case WM_CHAR:
        if (wp > L' ' && wp != 127) dropTypeAhead(d, (wchar_t)wp);
        return 0;
    case WM_DESTROY: dropClose(d); return 0;
    }
    return DefWindowProcW(w, msg, wp, lp);
}
static HWND dropCreate(DropCtl* d, HWND parent, int x, int y, int w, int h, int id) {
    static bool reg = false;
    if (!reg) {
        WNDCLASSEXW wc = {};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = dropFieldProc;
        wc.hInstance = g_inst;
        wc.hCursor = LoadCursorW(nullptr, IDC_HAND);
        wc.lpszClassName = L"ArcSyncDropField_horr1zzon";
        RegisterClassExW(&wc);
        reg = true;
    }
    d->hover = false;
    d->list = nullptr;
    d->field = CreateWindowExW(0, L"ArcSyncDropField_horr1zzon", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP, x, y, w, h, parent,
                               (HMENU)(INT_PTR)id, g_inst, d);
    return d->field;
}

static const wchar_t* fontLabel(int i) { return i <= 0 ? T(L"По умолчанию") : g_fontNames[i - 1]; }
static void fontChanged(int i) {
    Look& l = g_look[g_selEl];
    if (i <= 0) l.font[0] = 0;
    else { wcsncpy(l.font, g_fontNames[i - 1], 63); l.font[63] = 0; }
    lookChanged(true);
}
static const wchar_t* fbCatLabel(int i) { return T(FB_CATS[i]); }
static void fbCatChanged(int) {
    if (g_fb) SendMessageW(g_fb, WM_COMMAND, MAKEWPARAM(0, CBN_SELCHANGE), (LPARAM)g_fbCat);
}
static int countLetters(const wchar_t* s) {
    int n = 0;
    for (; *s; ++s) n += isLetterW(*s) ? 1 : 0;
    return n;
}
static void fbValidate() {
    wchar_t k[64], subj[128];
    GetWindowTextW(g_fbNick, k, 64);
    profileClean(k);
    g_fbErr[0] = checkNick(k);
    g_fbErr[1] = (g_fbDrop.sel + 1) <= 0 ? T(L"Выберите категорию") : nullptr;
    GetWindowTextW(g_fbSubj, subj, 128);
    profileClean(subj);
    int ns = (int)wcslen(subj);
    g_fbErr[2] = ns == 0 ? T(L"Укажите тему") : ns < 5 ? T(L"Тема: минимум 5 символов") : ns > 80 ? T(L"Тема: максимум 80 символов")
               : countLetters(subj) < 3 ? T(L"Тема должна содержать слова") : hasRun(subj, 5) ? T(L"Слишком много одинаковых символов подряд") : nullptr;
    int nt = GetWindowTextLengthW(g_fbText);
    std::wstring t(nt + 1, L'\0');
    GetWindowTextW(g_fbText, &t[0], nt + 1);
    t.resize(nt);
    int letters = countLetters(t.c_str());
    g_fbErr[3] = nt == 0 ? T(L"Напишите сообщение") : nt < 20 ? T(L"Сообщение: минимум 20 символов") : nt > 2000 ? T(L"Сообщение: максимум 2000 символов")
               : letters < 10 ? T(L"Сообщение должно содержать слова") : hasRun(t.c_str(), 8) ? T(L"Слишком много одинаковых символов подряд") : nullptr;
    wchar_t ct[128];
    GetWindowTextW(g_fbContact, ct, 128);
    profileClean(ct);
    int nc = (int)wcslen(ct);
    g_fbErr[4] = nc > 0 && nc < 3 ? T(L"Контакт: минимум 3 символа") : nullptr;  // поле необязательное
}
static bool fbValid() { return !g_fbErr[0] && !g_fbErr[1] && !g_fbErr[2] && !g_fbErr[3] && !g_fbErr[4]; }

struct FbJob { std::string body; HWND w; std::vector<std::pair<std::wstring, std::string>> files; };
static DWORD WINAPI fbSendThread(LPVOID p) {
    FbJob* j = (FbJob*)p;
    wchar_t full[1200];
    std::string ids;
    int code = 200;
    for (size_t i = 0; i < j->files.size(); ++i) {  // сначала вложения: каждое отдельным запросом, сервер отвечает {"id":"..."}
        PostMessageW(j->w, WM_FB_PROG, (WPARAM)(i + 1), (LPARAM)j->files.size());
        std::wstring q = L"?id=" + std::wstring(g_statsId) + L"&d=" + g_deviceId + L"&n=";
        std::string ne = urlEnc(j->files[i].first);
        swprintf(full, 1200, L"%ls/fb/up%ls%hs", g_statsUrl, q.c_str(), ne.c_str());
        std::string resp;
        int tmo = 15000 + (int)(j->files[i].second.size() / 1024 / 25);  // не меньше ~25 КБ/с
        code = httpPost(full, j->files[i].second, &resp, tmo, L"Content-Type: application/octet-stream\r\n");
        logLine(L"обратная связь: вложение %d -> %d", (int)i + 1, code);
        size_t a = resp.find("\"id\":\"");
        if (code != 200 || a == std::string::npos) { if (code == 200) code = 0; break; }
        a += 6;
        size_t b = resp.find('"', a);
        if (b == std::string::npos || b - a > 64) { code = 0; break; }
        ids += (ids.empty() ? "\"" : ",\"") + resp.substr(a, b - a) + "\"";
    }
    if (code == 200) {
        PostMessageW(j->w, WM_FB_PROG, 0, 0);
        swprintf(full, 1200, L"%ls/fb", g_statsUrl);
        code = httpPost(full, j->body + (ids.empty() ? "" : ",\"f\":[" + ids + "]") + "}", nullptr, 8000);
        logLine(L"обратная связь: отправка -> %d", code);
    }
    PostMessageW(j->w, WM_FB_SENT, (WPARAM)code, 0);
    delete j;
    return 0;
}
static void fbSend() {
    fbValidate();
    if (!fbValid() || g_fbSending) {
        InvalidateRect(g_fb, nullptr, FALSE);
        return;
    }
    if (!g_statsUrl[0]) GetPrivateProfileStringW(L"stats", L"url", L"", g_statsUrl, 512, g_cfgPath);
    if (!g_statsUrl[0]) {
        wcscpy(g_fbStatus, T(L"Нет связи с сервером - попробуйте позже"));
        g_fbStatusBad = true;
        InvalidateRect(g_fb, nullptr, FALSE);
        return;
    }
    if (g_fbLastSent && GetTickCount64() - g_fbLastSent < 60000) {
        wcscpy(g_fbStatus, T(L"Можно отправлять не чаще раза в минуту"));
        g_fbStatusBad = true;
        InvalidateRect(g_fb, nullptr, FALSE);
        return;
    }
    auto get = [](HWND e) {
        int n = GetWindowTextLengthW(e);
        std::wstring t(n + 1, L'\0');
        GetWindowTextW(e, &t[0], n + 1);
        t.resize(n);
        return t;
    };
    auto j8 = [](const std::wstring& w) {
        int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
        std::string u(n, '\0');
        WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &u[0], n, nullptr, nullptr);
        std::string o;
        for (char c : u) {
            if (c == '"' || c == '\\') { o += '\\'; o += c; }
            else if (c == '\n') o += "\\n";
            else if (c == '\r' || c == '\t') o += ' ';
            else if ((unsigned char)c >= 0x20) o += c;
        }
        return o;
    };
    statsEnsureId();
    statsEnsureDevice();
    wchar_t nick[64];
    GetWindowTextW(g_fbNick, nick, 64);
    profileClean(nick);
    wchar_t ct[128];
    GetWindowTextW(g_fbContact, ct, 128);
    profileClean(ct);
    std::wstring subj = get(g_fbSubj);
    wchar_t sb[128];
    wcsncpy(sb, subj.c_str(), 127);
    sb[127] = 0;
    profileClean(sb);
    int cat = (g_fbDrop.sel + 1) - 1;
    char ver[16];
    WideCharToMultiByte(CP_UTF8, 0, APP_VERSION + 1, -1, ver, 16, nullptr, nullptr);
    FbJob* job = new FbJob;
    job->w = g_fb;
    job->body = "{\"id\":\"" + j8(g_statsId) + "\",\"d\":\"" + j8(g_deviceId) + "\",\"k\":\"" + j8(nick) + "\",\"n\":\"" + j8(g_profName) +
                "\",\"c\":" + std::to_string(cat) + ",\"s\":\"" + j8(sb) + "\",\"t\":\"" + j8(get(g_fbText)) + "\",\"m\":\"" + j8(ct) + "\",\"v\":\"" + ver +
                "\",\"l\":\"" + (cfg.lang == 2 ? "de" : cfg.lang ? "en" : "ru") + "\"" + fpJson();  // "}" и список вложений - в потоке
    for (auto& a : g_fbAtt) job->files.push_back({a.name, a.data});
    g_fbSending = true;
    wcscpy(g_fbStatus, T(job->files.empty() ? L"Отправка..." : L"Загрузка вложений..."));
    g_fbStatusBad = false;
    InvalidateRect(g_fb, nullptr, FALSE);
    CloseHandle(CreateThread(nullptr, 0, fbSendThread, job, 0, nullptr));
}

static LRESULT CALLBACK fbProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    const Pal& P = pal();
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(w, &ps);
        RECT rc;
        GetClientRect(w, &rc);
        HDC mdc = CreateCompatibleDC(hdc);
        HBITMAP bmp = CreateCompatibleBitmap(hdc, rc.right, rc.bottom);
        HGDIOBJ old = SelectObject(mdc, bmp);
        {
            Graphics g(mdc);
            g.SetSmoothingMode(SmoothingModeAntiAlias);
            g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
            { RECT crc; GetClientRect(w, &crc); drawAppBg(g, crc.right, crc.bottom, P); }
            Font fh(g_ffSemi, PS(19), g_semiStyle, UnitPixel), fb(g_ffUI, PS(13.5f), FontStyleRegular, UnitPixel),
                fl(g_ffSemi, PS(12.5f), g_semiStyle, UnitPixel), fbtn(g_ffSemi, PS(13.5f), g_semiStyle, UnitPixel),
                fe(g_ffUI, PS(12.5f), FontStyleRegular, UnitPixel);
            dlgChrome(g, P, FB_W, FB_H, true, g_fbHover == 3);
            drawLogo(g, PS(24), PS(22), PS(36));
            drawTextIn(g, T(L"Обратная связь"), &fh, P.text, RectF(PS(72), PS(20), PS(400), PS(26)));
            drawTextWrap(g, T(L"Идеи, ошибки, вопросы - автор прочитает каждое сообщение. Поля со звездочкой обязательны."), &fb, P.muted,
                         RectF(PS(72), PS(46), PS(FB_W - 96), PS(44)));
            const wchar_t* labs[5] = {L"Никнейм (из аккаунта)", L"Категория *", L"Тема *", L"Текст *", L"Связь с вами (необязательно)"};
            HWND eds[5] = {g_fbNick, g_fbCat, g_fbSubj, g_fbText, g_fbContact};
            for (int i = 0; i < 5; ++i) {
                RectF box = fbBox(i);
                REAL y = box.Y - PS(20), bh = box.Height;
                drawTextFit(g, T(labs[i]), &fl, P.muted, RectF(box.X, y, box.Width, PS(18)), 0);
                bool touched = i == 1 ? (g_fbDrop.sel + 1) > 0 : GetWindowTextLengthW(eds[i]) > 0;
                bool bad = g_fbErr[i] && touched;
                if (i == 0) {  // ник только для чтения: приглушенное поле с замком
                    fillRound(g, P.chip, box, PS(8));
                    strokeRound(g, withA(P.chipEdge, 140), 1.0f, box, PS(8));
                    REAL lx = box.GetRight() - PS(22), ly = box.Y + box.Height / 2;
                    Pen lp(withA(P.muted, 200), PS(1.4f));
                    g.DrawArc(&lp, lx - PS(3.5f), ly - PS(7), PS(7), PS(7), 180, 180);
                    fillRound(g, withA(P.muted, 200), RectF(lx - PS(5), ly - PS(3), PS(10), PS(8)), PS(1.5f));
                } else if (i != 1) {  // у списка своя рамка
                    fillRound(g, P.chip, box, PS(8));
                    strokeRound(g, bad ? P.bad : (GetFocus() == eds[i] ? P.accent : P.chipEdge), bad || GetFocus() == eds[i] ? 1.5f : 1.0f, box, PS(8));
                }
                REAL ey = y + PS(20) + bh + PS(3);
                if (g_fbErr[i]) drawTextFit(g, g_fbErr[i], &fe, bad ? P.bad : P.muted, RectF(box.X + PS(2), ey, i == 3 ? PS(FB_W - 140) : box.Width - PS(2), PS(18)), 0);
                if (i == 3) {
                    wchar_t cnt[32];
                    swprintf(cnt, 32, L"%d / 2000", GetWindowTextLengthW(g_fbText));
                    drawTextIn(g, cnt, &fe, GetWindowTextLengthW(g_fbText) > 2000 ? P.bad : P.muted, RectF(PS(FB_W - 140), ey, PS(116), PS(18)), 2);
                }
            }
            fbAttPaint(g, P);
            if (g_fbStatus[0])
                drawTextWrap(g, g_fbStatus, &fe, g_fbStatusBad ? P.bad : P.go, RectF(PS(24), PS(FB_H - 24 - 38), PS(FB_W - 24 - 150 - 12 - 120 - 36), PS(40)));
            bool ok = fbValid() && !g_fbSending;
            RectF bs = fbBtn(1), bv = fbBtn(2);
            premiumBtn(g, P, bs, PS(9), 0, g_fbHover == 1 ? 1.0f : 0.0f);
            drawTextIn(g, T(L"Отмена"), &fbtn, CARBON_TEXT, bs, 1);
            premiumBtn(g, P, bv, PS(9), ok ? 1 : 5, ok && g_fbHover == 2 ? 1.0f : 0.0f);
            drawTextIn(g, T(L"Отправить"), &fbtn, carbonText(ok ? 1 : 5), bv, 1);
        }
        BitBlt(hdc, 0, 0, rc.right, rc.bottom, mdc, 0, 0, SRCCOPY);
        SelectObject(mdc, old);
        DeleteObject(bmp);
        DeleteDC(mdc);
        EndPaint(w, &ps);
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_CTLCOLORSTATIC: {  // поле ника (только чтение) - приглушенный текст
        HDC dc = (HDC)wp;
        SetTextColor(dc, RGB(P.muted.GetR(), P.muted.GetG(), P.muted.GetB()));
        SetBkColor(dc, RGB(P.chip.GetR(), P.chip.GetG(), P.chip.GetB()));
        return (LRESULT)g_profBrush;
    }
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORLISTBOX: {
        HDC dc = (HDC)wp;
        SetTextColor(dc, RGB(P.text.GetR(), P.text.GetG(), P.text.GetB()));
        SetBkColor(dc, RGB(P.chip.GetR(), P.chip.GetG(), P.chip.GetB()));
        return (LRESULT)g_profBrush;
    }
    case WM_COMMAND:
        if (HIWORD(wp) == EN_CHANGE || HIWORD(wp) == CBN_SELCHANGE) {
            fbValidate();
            if (!g_fbSending) g_fbStatus[0] = 0;
        }
        InvalidateRect(w, nullptr, FALSE);
        return 0;
    case WM_FB_PROG:
        if (wp) swprintf(g_fbStatus, 160, T(L"Загрузка вложений %d из %d..."), (int)wp, (int)lp);
        else wcscpy(g_fbStatus, T(L"Отправка..."));
        g_fbStatusBad = false;
        InvalidateRect(w, nullptr, FALSE);
        return 0;
    case WM_DROPFILES: {
        HDROP hd = (HDROP)wp;
        UINT n = DragQueryFileW(hd, 0xFFFFFFFF, nullptr, 0);
        for (UINT i = 0; i < n && !g_fbSending; ++i) {
            wchar_t pth[MAX_PATH * 2];
            if (DragQueryFileW(hd, i, pth, MAX_PATH * 2) && !(GetFileAttributesW(pth) & FILE_ATTRIBUTE_DIRECTORY)) fbAttAddFile(pth);
        }
        DragFinish(hd);
        SetForegroundWindow(w);
        return 0;
    }
    case WM_FB_SENT:
        g_fbSending = false;
        if (wp == 200 || wp == 204) {
            g_fbLastSent = GetTickCount64();
            dropClose(&g_fbDrop);
            ShowWindow(w, SW_HIDE);
            appMessage(nullptr, T(L"Обращение зарегистрировано"),
                       L"Ваше сообщение получено.\n\nСпасибо, что помогаете улучшать Lockstep.\nМы рассмотрим его и при необходимости свяжемся с вами.", 5);
            g_fbDone = true;
            DestroyWindow(w);
            return 0;
        }
        wcscpy(g_fbStatus, wp == 429 ? T(g_fbAtt.empty() ? L"Слишком много сообщений - попробуйте завтра" : L"Слишком много вложений за час - попробуйте позже или отправьте без них")
                           : wp == 413 ? T(L"Вложения слишком большие: до 8 МБ каждое и до 20 МБ вместе")
                           : wp == 415 ? T(L"Сервер не принял один из файлов: такой тип прикреплять нельзя")
                           : wp == 503 && !g_fbAtt.empty() ? T(L"Вложения сейчас недоступны - отправьте сообщение без них")
                           : wp == 403 ? T(L"Отправка сообщений для вашего компьютера ограничена автором")
                           : T(L"Не удалось отправить - проверьте интернет и попробуйте еще раз"));
        if (wp == 403) InterlockedExchange(&g_banFb, 1);
        g_fbStatusBad = true;
        InvalidateRect(w, nullptr, FALSE);
        return 0;
    case WM_MOUSEMOVE: {
        REAL x = (short)LOWORD(lp), y = (short)HIWORD(lp);
        int tile = -1;
        int h = fbBtn(2).Contains(x, y) ? 2 : fbBtn(1).Contains(x, y) ? 1 : dlgCloseRect(FB_W).Contains(x, y) ? 3 : fbAttHit(x, y, &tile);
        if (g_fbSending && h >= 10) h = 0;
        if (h != g_fbHover || tile != g_fbAttHot) {
            g_fbHover = h;
            g_fbAttHot = tile;
            InvalidateRect(w, nullptr, FALSE);
        }
        if (h || tile >= 0) {
            TRACKMOUSEEVENT t = {sizeof(t), TME_LEAVE, w, 0};
            TrackMouseEvent(&t);
        }
        SetCursor(LoadCursorW(nullptr, h == 1 || h == 3 || h >= 10 || (h == 2 && fbValid()) ? IDC_HAND : IDC_ARROW));
        return 0;
    }
    case WM_LBUTTONDOWN: {
        REAL x = (short)LOWORD(lp), y = (short)HIWORD(lp);
        int tile = -1, ah = g_fbSending ? -1 : fbAttHit(x, y, &tile);
        if (fbBtn(2).Contains(x, y)) fbSend();
        else if (ah == 10) fbAttPick();
        else if (ah == 11) fbAttScreenshot();
        else if (ah >= 20) {
            int i = ah - 20;
            delete g_fbAtt[i].thumb;
            g_fbAtt.erase(g_fbAtt.begin() + i);
            g_fbAttHot = -1;
            g_fbHover = 0;
            g_fbAttErr[0] = 0;
            InvalidateRect(w, nullptr, FALSE);
        } else if (tile >= 0) {}
        else if (fbBtn(1).Contains(x, y) || dlgCloseRect(FB_W).Contains(x, y)) { if (!g_fbSending) { g_fbDone = true; DestroyWindow(w); } }
        else { ReleaseCapture(); SendMessageW(w, WM_NCLBUTTONDOWN, HTCAPTION, 0); }
        return 0;
    }
    case WM_MOUSELEAVE:
        if (g_fbHover || g_fbAttHot >= 0) { g_fbHover = 0; g_fbAttHot = -1; InvalidateRect(w, nullptr, FALSE); }
        return 0;
    case WM_CLOSE:
        if (!g_fbSending) { g_fbDone = true; DestroyWindow(w); }
        return 0;
    case WM_DESTROY:
        fbAttClear();
        g_fb = nullptr;
        g_fbDone = true;
        return 0;
    }
    return DefWindowProcW(w, msg, wp, lp);
}

static LRESULT CALLBACK fbEditProc(HWND e, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR) {
    if (e == g_fbCat && g_fbDrop.list && (msg == WM_KEYDOWN || msg == WM_CHAR)) return DefSubclassProc(e, msg, wp, lp);
    if (msg == WM_KEYDOWN) {
        if (wp == VK_ESCAPE) { SendMessageW(g_fb, WM_CLOSE, 0, 0); return 0; }
        if (wp == VK_TAB) {
            HWND order[4] = {g_fbContact, g_fbCat, g_fbSubj, g_fbText};
            int i = 0;
            while (i < 4 && order[i] != e) ++i;
            SetFocus(order[(i + (GetKeyState(VK_SHIFT) < 0 ? 3 : 1)) % 4]);
            return 0;
        }
        if (wp == VK_RETURN && e != g_fbText) { fbSend(); return 0; }
        if (wp == 'A' && GetKeyState(VK_CONTROL) < 0 && e == g_fbText) { SendMessageW(e, EM_SETSEL, 0, -1); return 0; }
        if (wp == 'V' && GetKeyState(VK_CONTROL) < 0 && !g_fbSending && fbAttPaste()) return 0;  // файлы или картинка - во вложения
    }
    if (msg == WM_CHAR && wp == 22 && (IsClipboardFormatAvailable(CF_HDROP) ||
                                       ((IsClipboardFormatAvailable(CF_BITMAP) || IsClipboardFormatAvailable(CF_DIB)) && !IsClipboardFormatAvailable(CF_UNICODETEXT))))
        return 0;  // Ctrl+V уже обработан как вложение
    if (msg == WM_CHAR && (wp == 27 || wp == L'\t' || (wp == L'\r' && e != g_fbText) || (wp == 1 && e == g_fbText))) return 0;
    if (msg == WM_CHAR && e == g_fbNick && wp == L' ') return 0;
    return DefSubclassProc(e, msg, wp, lp);
}

static void showFeedbackDialog(HWND owner) {
    if (g_fb) {
        SetForegroundWindow(g_fb);
        return;
    }
    if (g_banFb) {
        static wchar_t m[512];
        swprintf(m, 512, T(L"Отправка сообщений для вашего компьютера ограничена автором.\nПричина: %ls"),
                 g_banReason[0] ? g_banReason : T(L"не указана"));
        appMessage(owner, T(L"Обратная связь недоступна"), m, 3);
        return;
    }
    static bool reg = false;
    if (!reg) {
        WNDCLASSEXW wc = {};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = fbProc;
        wc.hInstance = g_inst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hIcon = g_iconBig;
        wc.hIconSm = g_iconSmall;
        wc.style = CS_DROPSHADOW;
        wc.lpszClassName = L"ArcSyncFeedback_horr1zzon";
        RegisterClassExW(&wc);
        reg = true;
    }
    HDC sdc = GetDC(nullptr);
    g_profDpi = GetDeviceCaps(sdc, LOGPIXELSY);
    ReleaseDC(nullptr, sdc);
    const Pal& P = pal();
    if (g_profBrush) DeleteObject(g_profBrush);
    g_profBrush = CreateSolidBrush(RGB(P.chip.GetR(), P.chip.GetG(), P.chip.GetB()));
    if (g_profFont) DeleteObject(g_profFont);
    g_profFont = CreateFontW(-(int)PS(15), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
                             CLEARTYPE_QUALITY, DEFAULT_PITCH, g_gdiFace);
    RECT wa;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    DWORD style = WS_POPUP | WS_CLIPCHILDREN;  // своя рамка и крестик
    int ww = (int)PS(FB_W), wh = (int)PS(FB_H);
    g_fb = CreateWindowExW(WS_EX_TOPMOST, L"ArcSyncFeedback_horr1zzon", T(L"Lockstep - обратная связь"), style,
                           wa.left + (wa.right - wa.left - ww) / 2, wa.top + max(0L, (wa.bottom - wa.top - wh) / 2), ww, wh, owner,
                           nullptr, g_inst, nullptr);
    if (!g_fb) return;
    dlgFrame(g_fb, P);
    auto mkEdit = [&](int i, DWORD extra, const wchar_t* text, int limit) {
        RectF bx = fbBox(i);
        REAL y = bx.Y;
        bool multi = i == 3;
        HWND ed = CreateWindowExW(0, L"EDIT", text, WS_CHILD | WS_VISIBLE | WS_TABSTOP | extra, (int)(bx.X + PS(12)),
                                  (int)(multi ? y + PS(8) : y + (PS(34) - PS(20)) / 2), (int)(bx.Width - (i == 0 ? PS(40) : PS(24))),
                                  (int)(multi ? PS(FB_TEXT_H) - PS(16) : PS(20)), g_fb, nullptr, g_inst, nullptr);
        SendMessageW(ed, WM_SETFONT, (WPARAM)g_profFont, TRUE);
        SendMessageW(ed, EM_LIMITTEXT, limit, 0);
        SetWindowSubclass(ed, fbEditProc, 2, 0);
        edMenu(ed);
        if (multi) SetWindowTheme(ed, P.dark ? L"DarkMode_Explorer" : nullptr, nullptr);
        return ed;
    };
    g_fbNick = mkEdit(0, ES_AUTOHSCROLL | ES_READONLY, g_profNick, 20);  // ник - из аккаунта, здесь не меняется
    SetWindowLongPtrW(g_fbNick, GWL_STYLE, GetWindowLongPtrW(g_fbNick, GWL_STYLE) & ~WS_TABSTOP);
    g_fbDrop = DropCtl{};
    g_fbDrop.count = FB_NCATS;
    g_fbDrop.sel = -1;
    g_fbDrop.label = fbCatLabel;
    g_fbDrop.placeholder = T(L"Выберите категорию...");
    g_fbDrop.onChange = fbCatChanged;
    g_fbDrop.itemH = 36;
    g_fbDrop.maxVisible = 10;
    g_fbCat = dropCreate(&g_fbDrop, g_fb, (int)PS(24), (int)(PS(FB_Y[1]) + PS(20)), (int)PS(FB_W - 48), (int)PS(34), 0);
    SetWindowSubclass(g_fbCat, fbEditProc, 2, 0);
    g_fbSubj = mkEdit(2, ES_AUTOHSCROLL, L"", 80);
    g_fbText = mkEdit(3, ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN | WS_VSCROLL, L"", 2000);
    g_fbContact = mkEdit(4, ES_AUTOHSCROLL, L"", 100);
    SendMessageW(g_fbContact, EM_SETCUEBANNER, FALSE, (LPARAM)T(L"Telegram, Discord или e-mail"));
    g_fbStatus[0] = 0;
    g_fbSending = false;
    g_fbHover = 0;
    fbAttClear();
    g_fbAttHot = -1;
    g_fbAttErr[0] = 0;
    DragAcceptFiles(g_fb, TRUE);
    fbValidate();
    g_fbDone = false;
    if (owner) EnableWindow(owner, FALSE);
    ShowWindow(g_fb, SW_SHOWNORMAL);
    SetForegroundWindow(g_fb);
    SetFocus(g_fbCat);
    MSG m;
    while (!g_fbDone && GetMessageW(&m, nullptr, 0, 0) > 0) {
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    if (owner) {
        EnableWindow(owner, TRUE);
        SetForegroundWindow(owner);
    }
}

static void openSettings() {
    if (g_set) {
        ShowWindow(g_set, SW_SHOWNORMAL);
        SetForegroundWindow(g_set);
        return;
    }
    static bool registered = false;
    if (!registered) {
        WNDCLASSEXW wc = {};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = setProc;
        wc.hInstance = g_inst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hIcon = g_iconBig;
        wc.hIconSm = g_iconSmall;
        wc.lpszClassName = SET_CLASS;
        RegisterClassExW(&wc);
        registered = true;
    }
    HDC sdc = GetDC(nullptr);
    g_sDpi = GetDeviceCaps(sdc, LOGPIXELSY);
    ReleaseDC(nullptr, sdc);
    Font** fonts[] = {&sBody, &sSemi, &sSmall, &sSmallSemi, &sCap, &sH1, &sH2, &sSub, &sKey, &sIcon, &sIconL, &sBrand, &sBrand2, &sByline};
    for (Font** f : fonts) { delete *f; *f = nullptr; }
    sBody = mkFont(g_ffUI, SF(13.5f), FontStyleRegular);
    delete sTut;
    sTut = mkFont(g_ffUI, SF(15), FontStyleRegular);
    sSemi = mkFont(g_ffSemi, SF(13), g_semiStyle);
    sSmall = mkFont(g_ffUI, SF(12), FontStyleRegular);
    sSmallSemi = mkFont(g_ffSemi, SF(12), g_semiStyle);
    sByline = mkFont(g_ffUI, SF(12.5f), FontStyleRegular);  // "by horr1zzon" под LOCKSTEP
    sCap = mkFont(g_ffSemi, SF(11), g_semiStyle);
    sH1 = mkFont(g_ffSemi, SF(20), g_semiStyle);
    sH2 = mkFont(g_ffSemi, SF(16), g_semiStyle);
    sSub = mkFont(g_ffUI, SF(12.5f), FontStyleRegular);
    sKey = mkFont(g_ffSemi, SF(12), g_semiStyle);
    sBrand = g_ffBrand ? mkFont(g_ffBrand, SF(15.5f), FontStyleRegular) : mkFont(g_ffSemi, SF(20), g_semiStyle);
    sBrand2 = g_ffBrand ? mkFont(g_ffBrand, SF(14), FontStyleRegular) : mkFont(g_ffSemi, SF(16), g_semiStyle);
    if (g_ffIcon) {
        sIcon = mkFont(g_ffIcon, SF(13), FontStyleRegular);
        sIconL = mkFont(g_ffIcon, SF(16), FontStyleRegular);
    }
    if (g_ctlFont) DeleteObject(g_ctlFont);
    g_ctlFont = CreateFontW(-(int)SF(14), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
                            CLEARTYPE_QUALITY, DEFAULT_PITCH, g_gdiFace);

    pendFromCurrent(g_pend);
    animReset();
    g_tabA = (float)tabPos(g_page);
    g_pageT = 0;
    g_snap = g_pend;
    memcpy(g_snapLook, g_look, sizeof(g_look));
    g_capErr[0] = 0;
    g_setMsg[0] = 0;
    syncHsvFrom(lookColor(g_selEl).GetValue());

    // системная шапка убрана (WM_NCCALCSIZE): окно целиком - наша клиентская область, кнопки окна рисуем сами,
    // а тень, скругление и анимация сворачивания остаются от DWM
    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN;
    DWORD ex = WS_EX_TOPMOST;
    RECT wa;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    int ww = (int)SF(SET_W), wh = (int)SF(SET_H);
    g_set = CreateWindowExW(ex, SET_CLASS, T(L"Lockstep - настройки"), style,
                            wa.left + (wa.right - wa.left - ww) / 2, wa.top + max(0L, (wa.bottom - wa.top - wh) / 2),
                            ww, wh, nullptr, nullptr, g_inst, nullptr);
    if (!g_set) return;
    SetWindowPos(g_set, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);

    // нативные поля для вкладки "Внешний вид"
    g_edText = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | ES_AUTOHSCROLL | WS_TABSTOP, 0, 0, 10, 10, g_set,
                               (HMENU)(INT_PTR)IDC_EDTEXT, g_inst, nullptr);
    g_edHex = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | ES_AUTOHSCROLL | WS_TABSTOP, 0, 0, 10, 10, g_set,
                              (HMENU)(INT_PTR)IDC_EDHEX, g_inst, nullptr);
    edMenu(g_edText);
    edMenu(g_edHex);
    SendMessageW(g_edText, WM_SETFONT, (WPARAM)g_ctlFont, TRUE);
    SendMessageW(g_edHex, WM_SETFONT, (WPARAM)g_ctlFont, TRUE);
    SendMessageW(g_edText, EM_LIMITTEXT, 95, 0);
    SendMessageW(g_edHex, EM_LIMITTEXT, 9, 0);
    enumFonts();
    g_fontDrop = DropCtl{};
    g_fontDrop.count = g_fontCount + 1;
    g_fontDrop.sel = 0;
    g_fontDrop.label = fontLabel;
    g_fontDrop.onChange = fontChanged;
    g_fontDrop.settings = g_fontDrop.onCard = g_fontDrop.fontPreview = true;
    g_fontDrop.itemH = 30;
    g_fontDrop.minListW = 280;
    g_fontDrop.maxVisible = 12;
    g_cbFont = dropCreate(&g_fontDrop, g_set, 0, 0, 10, 10, IDC_CBFONT);
    ShowWindow(g_cbFont, SW_HIDE);

    setWindowFrameTheme(g_set, spal());
    applyCtlTheme();
    refreshControls();
    settingsTips(g_set);
    SetTimer(g_set, 1, 500, nullptr);
    ShowWindow(g_set, SW_SHOWNORMAL);
    SetForegroundWindow(g_set);
}

// действия

#include "friends.inc"

static void trayAdd() {
    g_nid = {};
    g_nid.cbSize = sizeof(g_nid);
    g_nid.hWnd = g_hwnd;
    g_nid.uID = 1;
    g_nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    g_nid.uCallbackMessage = WM_TRAY;
    g_nid.hIcon = g_iconSmall;
    trayTipText(g_nid.szTip, 128);
    Shell_NotifyIconW(NIM_ADD, &g_nid);
}

static void quitApp() {
    cfgSave();
    statsStop();
    if (g_set) DestroyWindow(g_set);
    Shell_NotifyIconW(NIM_DELETE, &g_nid);
    DestroyWindow(g_hwnd);
}

static void doAction(int a) {
    wchar_t buf[64];
    switch (a) {
    case A_LOCK:
        cfg.locked = !cfg.locked;
        logLine(L"%ls", cfg.locked ? L"закреплен" : L"откреплен");
        flash(cfg.locked ? L"закреплен" : L"свободное перемещение");
        applyStyle();
        layout();  // подсказка и шестеренка появляются только в режиме перемещения
        break;
    case A_HIDE:
        g_hidden = !g_hidden;
        if (!g_hidden) g_timerHidden = false;  // "показать все" возвращает и таймер
        updateVisibility(GetTickCount64());
        break;
    case A_HIDETIMER:
        g_timerHidden = !g_timerHidden;
        if (!g_timerHidden) g_hidden = false;
        updateVisibility(GetTickCount64());
        break;
    case A_SOUND:
        cfg.sound = !cfg.sound;
        flash(cfg.sound ? L"звук вкл" : L"звук выкл");
        break;
    case A_RESYNC:
        InterlockedExchange(&g_synced, 0);
        InterlockedExchange(&g_syncing, 1);
        SetEvent(g_wake);
        flash(L"синхронизация...", 1200);
        break;
    case A_BIGGER:
    case A_SMALLER:
        // короткое нажатие - шаг 1%; удержание дольше 0,3 с - плавно (см. TIMER_HOLD)
        setScaleCentered(cfg.scale + ((a == A_BIGGER) ? 1 : -1));
        swprintf(buf, 64, T(L"размер %d%%"), cfg.scale);
        flash(buf);
        g_holdAction = a;
        g_holdVk = g_lastHotkeyVk ? g_lastHotkeyVk : g_act[a].vk;
        g_holdStart = g_holdLast = GetTickCount64();
        g_holdRepeating = false;
        SetTimer(g_hwnd, TIMER_HOLD, 30, nullptr);
        break;
    case A_FAINTER:
    case A_STRONGER:
        cfg.opacity += (a == A_STRONGER) ? 5 : -5;
        if (cfg.opacity < 30) cfg.opacity = 30;
        if (cfg.opacity > 100) cfg.opacity = 100;
        ovSyncPend();
        swprintf(buf, 64, T(L"видимость %d%%"), cfg.opacity);
        flash(buf);
        break;
    case A_FRIENDS:
        friendsPanelToggle();
        break;
    case A_SETTINGS:
        openSettings();
        return;
    case A_QUIT:
        quitApp();
        return;
    }
    cfgSave();
    renderOverlay();
}

// Быстрые позиции: на том мониторе, где сейчас оверлей
static void moveToPosition(int k) {
    MONITORINFO mi = {};
    mi.cbSize = sizeof(mi);
    GetMonitorInfoW(MonitorFromWindow(g_hwnd, MONITOR_DEFAULTTONEAREST), &mi);
    RECT a = mi.rcWork;
    int mg = px(16);
    int cx = (a.left + a.right - W) / 2;
    int xs[3] = {a.left + mg, cx, a.right - W - mg};
    cfg.x = xs[k % 3];
    cfg.y = k < 3 ? a.top + mg : a.bottom - H - mg;
    layout();
    cfgSave();
}

// --- меню значка в трее в стиле приложения ---
// Свое всплывающее окно вместо системного меню: шапка с версией и точностью времени, иконки, переключатели,
// секунда старта и позиция на экране - прямо в меню, без подменю. Переключатели меню не закрывают.
enum { MK_ITEM, MK_TOGGLE, MK_SEP, MK_TARGET, MK_POS };
struct MRow { int kind, cmd, act; const wchar_t* text; wchar_t icon; bool danger; };
struct MHit { RectF r; int cmd; int row; };
static HWND g_tm;
static bool g_tmDone = false, g_tmAuto = false;
static int g_tmHot = -1, g_tmAlpha = 0, g_tmCmd = 0, g_tmRows = 0, g_tmHits = 0;
static MRow g_tmRow[24];
static MHit g_tmHit[40];
static const REAL TM_W = 340, TM_HEAD = 58, TM_ROW = 36, TM_SEP = 9, TM_PAD = 6;

static REAL tmRowH(const MRow& r) { return r.kind == MK_SEP ? TM_SEP : r.kind == MK_POS ? 44 : TM_ROW; }
static REAL tmHeight() {
    REAL h = TM_HEAD + TM_PAD;
    for (int i = 0; i < g_tmRows; ++i) h += tmRowH(g_tmRow[i]);
    return h + TM_PAD;
}
static bool tmOn(int cmd) {
    switch (cmd) {
    case ID_LOCK: return !cfg.locked;
    case ID_HIDE: return g_hidden;
    case ID_HIDETIMER: return g_timerHidden;
    case ID_HIDEFR: return !g_frCfgStrip;
    case ID_SOUND: return cfg.sound != 0;
    case ID_AUTOSTART: return g_tmAuto;
    }
    return false;
}
static void tmDrawIcon(Graphics& g, wchar_t ic, REAL x, REAL cy, const Color& c) {
    if (!g_ffIcon || !ic) return;
    Font f(g_ffIcon, PS(15), FontStyleRegular, UnitPixel);
    wchar_t s[2] = {ic, 0};
    drawTextIn(g, s, &f, c, RectF(x, cy - PS(12), PS(24), PS(24)), 1);
}
static void tmToggle(Graphics& g, const Pal& P, REAL x, REAL cy, bool on, bool hot) {
    RectF tr(x, cy - PS(9), PS(32), PS(18));
    fillRound(g, on ? Color(0xF6, 0x04, 0x6A, 0x23) : (hot ? Color(0xF6, 0x6A, 0x12, 0x0C) : Color(0xF6, 0x47, 0x07, 0x02)), tr, PS(9));
    SolidBrush kb(Color(255, 255, 255, 255));
    REAL kd = PS(12), kx = on ? tr.GetRight() - PS(3) - kd : tr.X + PS(3);
    g.FillEllipse(&kb, kx, cy - kd / 2, kd, kd);
}
// раскладка + отрисовка (g == nullptr - только посчитать области нажатия)
static void tmLayout(Graphics* g) {
    const Pal& P = pal();
    g_tmHits = 0;
    Font fi(g_ffUI, PS(14), FontStyleRegular, UnitPixel), fk(g_ffUI, PS(12.5f), FontStyleRegular, UnitPixel),
        fc(g_ffSemi, PS(12.5f), g_semiStyle, UnitPixel);
    if (g) {
        RECT rc;
        GetClientRect(g_tm, &rc);
        drawAppBg(*g, rc.right, rc.bottom, P);  // меню трея - тот же фон "Стекло"
        LinearGradientBrush fb(PointF(0, -1), PointF(0, (REAL)rc.bottom + 1), P.dark ? Color(60, 255, 255, 255) : Color(50, 0, 0, 0),
                               P.dark ? Color(14, 255, 255, 255) : Color(20, 0, 0, 0));
        Pen bp(&fb, 1.0f);
        g->DrawRectangle(&bp, 0.5f, 0.5f, (REAL)rc.right - 1.0f, (REAL)rc.bottom - 1.0f);
        // шапка
        drawLogo(*g, PS(14), PS(13), PS(32));
        Font fh(g_ffSemi, PS(15), g_semiStyle, UnitPixel), fs(g_ffUI, PS(12), FontStyleRegular, UnitPixel);
        drawTextIn(*g, L"Lockstep", &fh, P.text, RectF(PS(56), PS(11), PS(200), PS(20)));
        wchar_t sub[96];
        if (g_synced) swprintf(sub, 96, T(L"%ls · точное время ±%ld мс"), APP_VERSION, (long)g_errMs);
        else swprintf(sub, 96, T(L"%ls · нет связи с NTP"), APP_VERSION);
        REAL dx = PS(56);
        SolidBrush db(g_synced ? P.go : P.warn);
        g->FillEllipse(&db, dx, PS(37), PS(7), PS(7));
        drawTextIn(*g, sub, &fs, P.muted, RectF(dx + PS(12), PS(31), PS(260), PS(18)));
        SolidBrush lb(P.border);
        g->FillRectangle(&lb, PS(1), PS(TM_HEAD) - PS(1), PS(TM_W) - PS(2), PS(1));
    }
    REAL y = PS(TM_HEAD + TM_PAD), x0 = PS(TM_PAD), x1 = PS(TM_W - TM_PAD);
    for (int i = 0; i < g_tmRows; ++i) {
        const MRow& r = g_tmRow[i];
        REAL h = PS(tmRowH(r)), cy = y + h / 2;
        if (r.kind == MK_SEP) {
            if (g) {
                SolidBrush lb(P.border);
                g->FillRectangle(&lb, x0 + PS(8), cy, x1 - x0 - PS(16), PS(1));
            }
            y += h;
            continue;
        }
        RectF rr(x0, y + PS(1), x1 - x0, h - PS(2));
        bool rowHit = r.kind == MK_ITEM || r.kind == MK_TOGGLE;
        int hitIdx = g_tmHits;
        if (rowHit && g_tmHits < 40) g_tmHit[g_tmHits++] = {rr, r.cmd, i};
        bool hot = rowHit && g_tmHot == hitIdx;
        if (g && rowHit) {  // у "Секунды старта" и "Позиции" название рисуется ниже, вместе с их кнопками (иначе текст был дважды)
            if (hot) fillRound(*g, r.danger ? withA(P.bad, 34) : P.hover, rr, PS(8));
            Color tc = r.danger ? P.bad : P.text;
            tmDrawIcon(*g, r.icon, x0 + PS(8), cy, r.danger ? P.bad : (hot ? P.accent : P.muted));
            REAL kr = x1 - PS(10);
            if (r.kind == MK_TOGGLE) {
                tmToggle(*g, P, kr - PS(32), cy, tmOn(r.cmd), hot);
                kr -= PS(42);
            }
            if (r.act >= 0 && g_act[r.act].vk) {
                wchar_t name[64];
                hotkeyName(g_act[r.act].mods, g_act[r.act].vk, name, 64);
                REAL nw = min(PS(130), textW(*g, name, &fk));
                drawTextIn(*g, name, &fk, withA(P.muted, 200), RectF(kr - nw, y, nw + PS(2), h), 2);
                kr -= nw + PS(10);
            }
            REAL tx = x0 + (g_ffIcon ? PS(40) : PS(14));
            drawTextFit(*g, r.text, &fi, tc, RectF(tx, y, kr - tx - PS(4), h), 0);  // все место до переключателя/клавиш
        }
        if (r.kind == MK_TARGET) {  // секунда старта: 4 кнопки
            REAL cw = PS(38), gap = PS(4), cx = x1 - PS(6) - 4 * cw - 3 * gap;
            if (g) {
                tmDrawIcon(*g, r.icon, x0 + PS(8), cy, P.muted);
                REAL tx = x0 + (g_ffIcon ? PS(40) : PS(14));
                drawTextFit(*g, r.text, &fi, P.text, RectF(tx, y, cx - tx - PS(8), h), 0);
            }
            for (int k = 0; k < 4; ++k) {
                RectF cr(cx + k * (cw + gap), cy - PS(13), cw, PS(26));
                int hi = g_tmHits;
                if (g_tmHits < 40) g_tmHit[g_tmHits++] = {cr, ID_TARGET + k * 15, i};
                if (g) {
                    bool on = cfg.target == k * 15, hh = g_tmHot == hi;
                    premiumBtn(*g, P, cr, PS(7), on ? 1 : 0, hh ? 1.0f : 0.0f);
                    wchar_t lbl[8];
                    swprintf(lbl, 8, L":%02d", k * 15);
                    drawTextIn(*g, lbl, &fc, CARBON_TEXT, cr, 1);
                }
            }
        }
        if (r.kind == MK_POS) {  // позиция: мини-экран 3x2
            REAL cw = PS(30), chh = PS(16), gap = PS(4), gx = x1 - PS(6) - 3 * cw - 2 * gap, gy = cy - chh - gap / 2;
            if (g) {
                tmDrawIcon(*g, r.icon, x0 + PS(8), cy, P.muted);
                REAL tx = x0 + (g_ffIcon ? PS(40) : PS(14));
                drawTextFit(*g, r.text, &fi, P.text, RectF(tx, y, gx - tx - PS(8), h), 0);
            }
            static const wchar_t* posName[6] = {L"Вверху слева", L"Вверху по центру", L"Вверху справа",
                                                L"Внизу слева", L"Внизу по центру", L"Внизу справа"};
            (void)posName;
            for (int k = 0; k < 6; ++k) {
                RectF cr(gx + (k % 3) * (cw + gap), gy + (k / 3) * (chh + gap), cw, chh);
                int hi = g_tmHits;
                if (g_tmHits < 40) g_tmHit[g_tmHits++] = {cr, ID_POS0 + k, i};
                if (g) {
                    bool hh = g_tmHot == hi;
                    fillRound(*g, hh ? withA(P.accent, 60) : P.chip, cr, PS(4));
                    strokeRound(*g, hh ? P.accent : P.chipEdge, 1.0f, cr, PS(4));
                    // полоска оверлея в нужном углу
                    REAL bw = PS(10), bh = PS(4);
                    REAL bx = k % 3 == 0 ? cr.X + PS(3) : k % 3 == 1 ? cr.X + (cw - bw) / 2 : cr.GetRight() - PS(3) - bw;
                    REAL by = k / 3 == 0 ? cr.Y + PS(3) : cr.GetBottom() - PS(3) - bh;
                    fillRound(*g, hh ? P.accent : withA(P.text, 150), RectF(bx, by, bw, bh), PS(1.5f));
                }
            }
        }
        y += h;
    }
}
static int tmHitAt(int x, int y) {
    tmLayout(nullptr);
    for (int i = 0; i < g_tmHits; ++i)
        if (g_tmHit[i].r.Contains((REAL)x, (REAL)y)) return i;
    return -1;
}
// выполнить пункт; true - закрыть меню
static bool tmExec(int cmd) {
    if (cmd >= ID_TARGET && cmd < ID_TARGET + 60) {
        cfg.target = cmd - ID_TARGET;
        cfgSave();
        renderOverlay();
        return false;
    }
    if (cmd >= ID_POS0 && cmd < ID_POS0 + 6) {
        moveToPosition(cmd - ID_POS0);
        return false;
    }
    switch (cmd) {
    case ID_LOCK: doAction(A_LOCK); return false;
    case ID_HIDE: doAction(A_HIDE); return false;
    case ID_HIDETIMER: doAction(A_HIDETIMER); return false;
    case ID_HIDEFR: doAction(A_FRIENDS); return false;
    case ID_SOUND: doAction(A_SOUND); return false;
    case ID_AUTOSTART:
        setAutostart(!autostartEnabled());
        g_tmAuto = autostartEnabled();
        flash(g_tmAuto ? L"автозапуск вкл" : L"автозапуск выкл");
        renderOverlay();
        return false;
    }
    g_tmCmd = cmd;  // остальное - после закрытия меню
    return true;
}
static void tmClose() {
    g_tmDone = true;
    if (g_tm) DestroyWindow(g_tm);
}
static LRESULT CALLBACK tmProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(w, &ps);
        RECT rc;
        GetClientRect(w, &rc);
        HDC mdc = CreateCompatibleDC(hdc);
        HBITMAP bmp = CreateCompatibleBitmap(hdc, rc.right, rc.bottom);
        HGDIOBJ old = SelectObject(mdc, bmp);
        {
            Graphics g(mdc);
            g.SetSmoothingMode(SmoothingModeAntiAlias);
            g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
            tmLayout(&g);
        }
        BitBlt(hdc, 0, 0, rc.right, rc.bottom, mdc, 0, 0, SRCCOPY);
        SelectObject(mdc, old);
        DeleteObject(bmp);
        DeleteDC(mdc);
        EndPaint(w, &ps);
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_TIMER:
        if (wp == 1) {
            g_tmAlpha = min(255, g_tmAlpha + 45);
            SetLayeredWindowAttributes(w, 0, (BYTE)g_tmAlpha, LWA_ALPHA);
            if (g_tmAlpha >= 255) KillTimer(w, 1);
        } else {
            InvalidateRect(w, nullptr, FALSE);  // точность времени в шапке
        }
        return 0;
    case WM_MOUSEMOVE: {
        int h = tmHitAt((short)LOWORD(lp), (short)HIWORD(lp));
        if (h != g_tmHot) {
            g_tmHot = h;
            InvalidateRect(w, nullptr, FALSE);
        }
        TRACKMOUSEEVENT t = {sizeof(t), TME_LEAVE, w, 0};
        TrackMouseEvent(&t);
        SetCursor(LoadCursorW(nullptr, h >= 0 ? IDC_HAND : IDC_ARROW));
        return 0;
    }
    case WM_MOUSELEAVE:
        g_tmHot = -1;
        InvalidateRect(w, nullptr, FALSE);
        return 0;
    case WM_LBUTTONUP: {
        int h = tmHitAt((short)LOWORD(lp), (short)HIWORD(lp));
        if (h >= 0 && tmExec(g_tmHit[h].cmd)) tmClose();
        else InvalidateRect(w, nullptr, FALSE);
        return 0;
    }
    case WM_KEYDOWN: {
        tmLayout(nullptr);
        if (wp == VK_ESCAPE) { tmClose(); return 0; }
        if (!g_tmHits) return 0;
        int h = g_tmHot;
        if (wp == VK_DOWN || wp == VK_UP) {  // по строкам
            int curRow = h >= 0 ? g_tmHit[h].row : (wp == VK_DOWN ? -1 : 99);
            int best = -1;
            if (wp == VK_DOWN) { for (int i = 0; i < g_tmHits; ++i) if (g_tmHit[i].row > curRow) { best = i; break; } }
            else { for (int i = g_tmHits - 1; i >= 0; --i) if (g_tmHit[i].row < curRow) { best = i; while (best > 0 && g_tmHit[best - 1].row == g_tmHit[i].row) --best; break; } }
            if (best < 0) best = wp == VK_DOWN ? 0 : g_tmHits - 1;
            if (wp == VK_UP && best == g_tmHits - 1) while (best > 0 && g_tmHit[best - 1].row == g_tmHit[best].row) --best;
            g_tmHot = best;
        } else if ((wp == VK_RIGHT || wp == VK_LEFT) && h >= 0) {  // внутри строки (секунды, позиция)
            int n = h + (wp == VK_RIGHT ? 1 : -1);
            if (n >= 0 && n < g_tmHits && g_tmHit[n].row == g_tmHit[h].row) g_tmHot = n;
        } else if ((wp == VK_RETURN || wp == VK_SPACE) && h >= 0) {
            if (tmExec(g_tmHit[h].cmd)) { tmClose(); return 0; }
        }
        InvalidateRect(w, nullptr, FALSE);
        return 0;
    }
    case WM_ACTIVATE:
        if (LOWORD(wp) == WA_INACTIVE && !g_tmDone) tmClose();  // клик мимо меню
        return 0;
    case WM_DESTROY:
        g_tm = nullptr;
        g_tmDone = true;
        return 0;
    }
    return DefWindowProcW(w, msg, wp, lp);
}
static void showMenu() {
    if (g_tm) return;
    g_tmRows = 0;
    auto add = [](int kind, int cmd, int act, const wchar_t* text, wchar_t icon, bool danger = false) {
        g_tmRow[g_tmRows++] = {kind, cmd, act, text, icon, danger};
    };
    add(MK_ITEM, ID_SETTINGS, A_SETTINGS, L"Настройки программы...", 0xE713);
    add(MK_ITEM, ID_FRIENDS, -1, L"Друзья...", 0xE716);
    add(MK_ITEM, ID_FEEDBACK, -1, L"Обратная связь...", 0xE8BD);
    add(MK_SEP, 0, -1, nullptr, 0);
    add(MK_TOGGLE, ID_LOCK, A_LOCK, L"Свободное перемещение", 0xE7C2);
    add(MK_TOGGLE, ID_HIDE, A_HIDE, L"Скрыть все оверлеи", 0xED1A);
    add(MK_TOGGLE, ID_HIDETIMER, A_HIDETIMER, L"Скрыть таймер", 0xE916);
    add(MK_TOGGLE, ID_HIDEFR, A_FRIENDS, L"Скрыть друзей", 0xE716);
    add(MK_TOGGLE, ID_SOUND, A_SOUND, L"Звуковой отсчет", 0xE767);
    add(MK_ITEM, ID_RESYNC, A_RESYNC, L"Синхронизировать время", 0xE895);
    add(MK_TARGET, 0, -1, L"Секунда старта", 0xE916);
    if (cfg.quickPos) add(MK_POS, 0, -1, L"Позиция на экране", 0xE7F4);
    add(MK_SEP, 0, -1, nullptr, 0);
    add(MK_TOGGLE, ID_AUTOSTART, -1, L"Запускать вместе с Windows", 0xE7E8);
    add(MK_SEP, 0, -1, nullptr, 0);
    add(MK_ITEM, ID_QUIT, A_QUIT, L"Закрыть программу", 0xE8BB, true);
    g_tmAuto = autostartEnabled();

    static bool reg = false;
    if (!reg) {
        WNDCLASSEXW wc = {};
        wc.cbSize = sizeof(wc);
        wc.style = CS_DROPSHADOW;
        wc.lpfnWndProc = tmProc;
        wc.hInstance = g_inst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = L"ArcSyncTrayMenu_horr1zzon";
        RegisterClassExW(&wc);
        reg = true;
    }
    POINT p;
    GetCursorPos(&p);
    HDC sdc = GetDC(nullptr);
    g_profDpi = GetDeviceCaps(sdc, LOGPIXELSY);
    ReleaseDC(nullptr, sdc);
    int mw = (int)PS(TM_W), mh = (int)PS(tmHeight());
    MONITORINFO mi = {sizeof(mi)};
    GetMonitorInfoW(MonitorFromPoint(p, MONITOR_DEFAULTTONEAREST), &mi);
    int x = p.x + mw > mi.rcWork.right ? p.x - mw : p.x;
    int y = p.y + mh > mi.rcWork.bottom ? p.y - mh : p.y;
    x = max((int)mi.rcWork.left, min(x, (int)mi.rcWork.right - mw));
    y = max((int)mi.rcWork.top, min(y, (int)mi.rcWork.bottom - mh));
    g_tm = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_LAYERED, L"ArcSyncTrayMenu_horr1zzon", L"Lockstep", WS_POPUP, x, y, mw,
                           mh, nullptr, nullptr, g_inst, nullptr);
    if (!g_tm) return;
    const Pal& P = pal();
    int corner = 2;
    DwmSetWindowAttribute(g_tm, 33, &corner, sizeof(corner));
    COLORREF brd = RGB(P.chipEdge.GetR(), P.chipEdge.GetG(), P.chipEdge.GetB());
    DwmSetWindowAttribute(g_tm, 34, &brd, sizeof(brd));
    g_tmAlpha = 40;
    SetLayeredWindowAttributes(g_tm, 0, (BYTE)g_tmAlpha, LWA_ALPHA);
    SetTimer(g_tm, 1, 15, nullptr);
    SetTimer(g_tm, 2, 1000, nullptr);
    g_tmHot = -1;
    g_tmCmd = 0;
    g_tmDone = false;
    ShowWindow(g_tm, SW_SHOW);
    SetForegroundWindow(g_tm);
    SetFocus(g_tm);
    MSG m;
    BOOL gr = 1;
    while (!g_tmDone && (gr = GetMessageW(&m, nullptr, 0, 0)) > 0) {
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    if (gr == 0) PostQuitMessage((int)m.wParam);  // выход пришел, пока меню было открыто
    if (g_tm) DestroyWindow(g_tm);
    switch (g_tmCmd) {
    case ID_SETTINGS: doAction(A_SETTINGS); break;
    case ID_FEEDBACK: showFeedbackDialog(nullptr); break;
    case ID_FRIENDS: showFriends(); break;
    case ID_RESYNC: doAction(A_RESYNC); break;
    case ID_QUIT: quitApp(); break;
    }
}

// окно оверлея

static bool cursorOnGear() {
    POINT p;
    GetCursorPos(&p);
    ScreenToClient(g_hwnd, &p);
    return PtInRect(&g_gearRect, p) != 0 || PtInRect(&g_frBtnRect, p) != 0;
}

static LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_ACC_UPDATE) {  // поток аккаунта: обновились друзья/вход
        accOnUpdate(wp);
        return 0;
    }
    if (msg == g_msgTaskbarCreated && g_msgTaskbarCreated) {
        trayAdd();
        return 0;
    }
    switch (msg) {
    case WM_TIMER: {
        if (wp == TIMER_FRAME && GetTickCount64() - g_btnAnimAt < 80) {  // идет анимация кнопок - перерисовать окна программы
            EnumThreadWindows(GetCurrentThreadId(), [](HWND w, LPARAM) -> BOOL {
                if (w != g_hwnd && IsWindowVisible(w)) {
                    // поля ввода не перерисовываем вместе с окном: без WS_CLIPCHILDREN серая подсказка в поле мерцала
                    LONG_PTR st = GetWindowLongPtrW(w, GWL_STYLE);
                    if (!(st & WS_CLIPCHILDREN)) SetWindowLongPtrW(w, GWL_STYLE, st | WS_CLIPCHILDREN);
                    InvalidateRect(w, nullptr, FALSE);
                }
                return TRUE;
            }, 0);
        }
        if (wp == TIMER_HKRETRY) {
            if (g_set) return 0;
            wchar_t failed[256];
            registerHotkeys(failed, 256);
            ++g_hkRetries;
            if (!failed[0]) {
                KillTimer(hwnd, TIMER_HKRETRY);
                logLine(L"повтор %d: все горячие клавиши зарегистрированы", g_hkRetries);
                layout();
                flash(L"горячие клавиши работают", 2500);
            } else if (g_hkRetries >= 15) {
                KillTimer(hwnd, TIMER_HKRETRY);
                logLine(L"сдаюсь: заняты %ls", failed);
                wchar_t m[512];
                swprintf(m, 512, T(L"Эти сочетания заняты другой программой и не работают:\n%ls\n\n"
                                 L"Назначьте другие в настройках (меню значка Lockstep в трее)."), failed);
                appMessage(nullptr, APP_TITLE, m, 2);
            }
            g_dirty = true;
            return 0;
        }
        if (wp == TIMER_HOLD) {
            if (g_holdAction < 0 || !(GetAsyncKeyState((int)g_holdVk) & 0x8000)) {
                KillTimer(hwnd, TIMER_HOLD);
                g_holdAction = -1;
                cfgSave();
                return 0;
            }
            ULONGLONG now = GetTickCount64();
            if (!g_holdRepeating && now - g_holdStart >= 300) {
                g_holdRepeating = true;
                g_holdLast = now;
                g_holdScaleF = cfg.scale;
                g_holdPauseUntil = 0;
            }
            if (g_holdRepeating) {
                if (now < g_holdPauseUntil) {  // задержка на 100%
                    g_holdLast = now;
                    return 0;
                }
                double dt = (double)(now - g_holdLast) / 1000.0;
                g_holdLast = now;
                // плавный разгон: скорость растет от 20%/с до 100%/с за 2 с (smoothstep), дальше постоянна.
                // Скорость относительная (от текущего размера) - на любом размере выглядит одинаково.
                double t = (double)(now - g_holdStart - 300) / 2000.0;
                if (t > 1.0) t = 1.0;
                double ease = t * t * (3.0 - 2.0 * t);
                double rate = 0.20 + 0.80 * ease;
                double f = exp(rate * dt);
                double old = g_holdScaleF;
                double nv = (g_holdAction == A_BIGGER) ? old * f : old / f;
                if (nv < 60) nv = 60;
                if (nv > 400) nv = 400;
                if ((old < 100.0 && nv >= 100.0) || (old > 100.0 && nv <= 100.0)) {
                    nv = 100.0;
                    g_holdPauseUntil = now + 300;
                }
                g_holdScaleF = nv;
                int sNew = (int)lround(nv);
                if (sNew != cfg.scale) {
                    wchar_t b[64];
                    swprintf(b, 64, T(L"размер %d%%"), sNew);
                    flash(b, 1200);
                    setScaleCentered(sNew);
                }
            }
            return 0;
        }
        ULONGLONG nowF = GetTickCount64();
        {   // запоминаем окно игры, когда она на переднем плане (для сверки рейда)
            static ULONGLONG lastSeen = 0;
            if (nowF - lastSeen >= 500) {
                lastSeen = nowF;
                HWND fg = GetForegroundWindow();
                DWORD fp = 0;
                if (fg) GetWindowThreadProcessId(fg, &fp);
                if (fg && fp != GetCurrentProcessId() && isGameOrOurWindow(fg)) g_gameWndSeen = fg;
            }
        }
        if (cfg.gameOnly) {
            if (nowF - g_lastGameCheck >= 250) {
                g_lastGameCheck = nowF;
                g_gameHidden = !isGameOrOurWindow(GetForegroundWindow());
            }
        } else {
            g_gameHidden = false;
        }
        {
            static ULONGLONG lastTip = 0;
            if (nowF - lastTip >= 2000) { lastTip = nowF; trayTip(); }
            static ULONGLONG lastUpd = 0;
            if (g_updState == UPD_DOWNLOADING && nowF - lastUpd >= 400) {
                lastUpd = nowF;
                wchar_t b[64];
                swprintf(b, 64, T(L"обновление %ld%%"), (long)g_updPct);
                flash(b, 1000);
            }
        }
        updateVisibility(nowF);
        stripTick(nowF);  // друзья под оверлеем
        if (!IsWindowVisible(g_hwnd)) return 0;
        double m = fmod(clockNow(), 60.0);
        if (m < 0) m += 60.0;
        int sec = (int)m;
        int tenth = (int)((m - sec) * 10.0);
        if (sec != g_lastSec) {
            int d = ((cfg.target - sec) % 60 + 60) % 60;
            if (cfg.sound && g_lastSec >= 0) {
                if (d >= 1 && d <= 3) playTick(false);
                else if (d == 0) playTick(true);
            }
            if (d == 0 && cfg.flashGo && g_lastSec >= 0) g_goFlashStart = nowF;
            g_lastSec = sec;
            raiseTopmost();
        }
        if (tenth != g_lastTenth || g_dirty || g_animActive || g_fadeStart) {
            g_lastTenth = tenth;
            renderOverlay();  // перерисовка 10 раз в секунду - экономно и достаточно плавно
        }
        return 0;
    }
    case WM_LBUTTONDOWN: {
        POINT p = {(short)LOWORD(lp), (short)HIWORD(lp)};
        if (PtInRect(&g_gearRect, p)) {
            g_gearDown = true;
            SetCapture(hwnd);
            return 0;
        }
        if (PtInRect(&g_frBtnRect, p)) {
            g_frBtnDown = true;
            SetCapture(hwnd);
            return 0;
        }
        if (!cfg.locked) {
            int e = hitEdges(p);
            if (e) {
                g_resizeEdges = e;
                GetCursorPos(&g_resizeStartPt);
                GetWindowRect(hwnd, &g_resizeStartRc);
                SetCapture(hwnd);
                return 0;
            }
            ReleaseCapture();
            SendMessageW(hwnd, WM_NCLBUTTONDOWN, HTCAPTION, 0);
        }
        return 0;
    }
    case WM_MOUSEMOVE: {
        if (!g_resizeEdges) return 0;
        POINT c;
        GetCursorPos(&c);
        int dx = c.x - g_resizeStartPt.x, dy = c.y - g_resizeStartPt.y;
        int sw = g_resizeStartRc.right - g_resizeStartRc.left, sh = g_resizeStartRc.bottom - g_resizeStartRc.top;
        double wH = -1, wV = -1;
        if (g_resizeEdges & EDGE_R) wH = sw + dx;
        if (g_resizeEdges & EDGE_L) wH = sw - dx;
        if (g_resizeEdges & EDGE_B) wV = (sh + dy) * (double)baseW() / baseH();
        if (g_resizeEdges & EDGE_T) wV = (sh - dy) * (double)baseW() / baseH();
        double nw = wH > wV ? wH : wV;  // пропорции окна сохраняются
        int s = (int)lround(nw * 100.0 / baseW());
        if (s < 60) s = 60;
        if (s > 400) s = 400;
        if (s != cfg.scale) {
            cfg.scale = s;
            makeOverlayFonts();
            int nW = px(baseW()), nH = px(baseH());
            cfg.x = (g_resizeEdges & EDGE_L) ? g_resizeStartRc.right - nW : g_resizeStartRc.left;
            cfg.y = (g_resizeEdges & EDGE_T) ? g_resizeStartRc.bottom - nH : g_resizeStartRc.top;
            wchar_t b[64];
            swprintf(b, 64, T(L"размер %d%%"), cfg.scale);
            flash(b, 1200);
            layout();
            ovSyncPend();
        }
        return 0;
    }
    case WM_MOUSEWHEEL: {
        if (cfg.locked) return 0;
        double steps = (double)GET_WHEEL_DELTA_WPARAM(wp) / WHEEL_DELTA;
        double old = cfg.scale;
        double nv = old * pow(1.05, steps);  // 5% за щелчок колесика
        if ((old < 100.0 && nv >= 100.0) || (old > 100.0 && nv <= 100.0)) nv = 100.0;
        int sNew = (int)lround(nv);
        if (sNew == cfg.scale) sNew += steps > 0 ? 1 : -1;
        wchar_t b[64];
        swprintf(b, 64, T(L"размер %d%%"), max(60, min(400, sNew)));
        flash(b, 1200);
        setScaleCentered(sNew);
        cfgSave();
        return 0;
    }
    case WM_CAPTURECHANGED:
        if (g_resizeEdges) {
            g_resizeEdges = 0;
            cfgSave();
        }
        g_gearDown = g_frBtnDown = false;
        return 0;
    case WM_LBUTTONUP: {
        if (g_resizeEdges) {
            g_resizeEdges = 0;
            ReleaseCapture();
            cfgSave();
            return 0;
        }
        if (g_gearDown) {
            g_gearDown = false;
            ReleaseCapture();
            POINT p = {(short)LOWORD(lp), (short)HIWORD(lp)};
            if (PtInRect(&g_gearRect, p)) openSettings();
        }
        if (g_frBtnDown) {
            g_frBtnDown = false;
            ReleaseCapture();
            POINT p = {(short)LOWORD(lp), (short)HIWORD(lp)};
            if (PtInRect(&g_frBtnRect, p)) showFriends();
        }
        return 0;
    }
    case WM_EXITSIZEMOVE: {
        RECT r;
        GetWindowRect(hwnd, &r);
        cfg.x = r.left;
        cfg.y = r.top;
        cfgSave();
        return 0;
    }
    case WM_RBUTTONUP:
        if (!cfg.locked) showMenu();
        return 0;
    case WM_TRAY:
        if (LOWORD(lp) == WM_RBUTTONUP || LOWORD(lp) == WM_CONTEXTMENU) showMenu();
        else if (LOWORD(lp) == WM_LBUTTONDBLCLK) doAction(A_HIDE);
        return 0;
    case WM_UPD_RESULT:
        if (g_set) InvalidateRect(g_set, nullptr, FALSE);
        // нашли обновление после заставки (или без нее) - ставим тихо в фоне, без вопросов
        if (g_updState == UPD_AVAILABLE && !wp && !g_updAsked) {
            g_updAsked = true;
            updDownload();
        }
        return 0;
    case WM_UPD_READY:
        if (wp) {
            // тихая установка поверх; установщик сам закроет программу и запустит новую версию
            HINSTANCE r = ShellExecuteW(nullptr, L"open", g_updFile, L"/S", nullptr, SW_SHOWNORMAL);
            if ((INT_PTR)r > 32) {
                logLine(L"обновление: запущен установщик %ls", g_updFile);
                quitApp();
                return 0;
            }
            InterlockedExchange(&g_updState, UPD_FAILED);
        }
        flash(T(L"обновление не удалось"), 3000);
        if (g_set) InvalidateRect(g_set, nullptr, FALSE);
        return 0;
    case WM_OPEN_SETTINGS:
        if (wp == 2) return 0;  // раньше здесь спрашивали ник - теперь он берется из Steam при входе
        if (gateIntercept(wp == 1)) return 0;  // сначала вход через Steam, обучение - после
        openSettings();
        if (wp == 1 && g_set) tutStart();
        return 0;
    case WM_HOTKEY: {
        int id = (int)wp;
        if (id > HK_ALT_BASE) id -= HK_ALT_BASE;  // сработал "двойник" с цифрового блока
        if (id >= 1 && id <= A_COUNT && id - 1 != A_QUIT && gateIntercept(false)) return 0;  // сначала вход
        if (id >= 1 && id <= A_COUNT) {
            g_lastHotkeyVk = HIWORD(lp);
            logLine(L"нажато: %ls (vk 0x%02X)", g_act[id - 1].key, g_lastHotkeyVk);
            doAction(id - 1);
            g_lastHotkeyVk = 0;
        }
        return 0;
    }
    case WM_MOUSEACTIVATE:
        return cfg.locked ? MA_NOACTIVATE : MA_ACTIVATE;
    case WM_DPICHANGED:
        return 0;  // размер задаем сами
    case WM_SETCURSOR: {
        POINT p;
        GetCursorPos(&p);
        ScreenToClient(hwnd, &p);
        int e = g_resizeEdges ? g_resizeEdges : hitEdges(p);
        if (cursorOnGear()) SetCursor(LoadCursorW(nullptr, IDC_HAND));
        else if (e) SetCursor(LoadCursorW(nullptr, edgeCursor(e)));
        else SetCursor(LoadCursorW(nullptr, cfg.locked ? IDC_ARROW : IDC_SIZEALL));
        return TRUE;
    }
#ifdef DBG_LOCAL
    case WM_APP + 77: showMenu(); return 0;
    case WM_APP + 78: showFriends(); return 0;
#endif
    case WM_BANNED: {  // полная блокировка: показать причину и закрыться
        if (InterlockedExchange(&g_banShown, 1)) return 0;
        if (g_set) DestroyWindow(g_set);
        if (g_fb) DestroyWindow(g_fb);
        g_hidden = true;
        updateVisibility(GetTickCount64());
        ShowWindow(hwnd, SW_HIDE);
        static wchar_t m[600];
        swprintf(m, 600, T(L"Автор ограничил использование Lockstep на этом компьютере.\nПричина: %ls\n\nЕсли это ошибка - напишите автору."),
                 g_banReason[0] ? g_banReason : T(L"не указана"));
        appMessage(nullptr, T(L"Доступ к Lockstep заблокирован"), m, 3);
        quitApp();
        ExitProcess(0);  // могли быть во вложенном окне (знакомство) - выходим сразу
        return 0;
    }
    case WM_ENDSESSION:  // выключение/выход из Windows - отметить, что программа закрыта
        if (wp) statsStop();
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}


// --- заставка при запуске ---
// Свое окно с попиксельной прозрачностью: логотип, название, полосы и прогресс. Пока она идет, поток уже
// сверяет время, поэтому статус показывает реальный результат. Пропустить нельзя.
static const int SPL_MIN_MS = 5000, SPL_MAX_MS = 6000, SPL_FADE_IN = 260, SPL_FADE_OUT = 320;
static ULONGLONG g_splT0 = 0, g_splOutT = 0;
static bool g_splUpd = false;  // обновление скачивается во время заставки
// финал: этапы уходят, "Всё готово", волны от логотипа, блик - и карточка перетекает в следующее окно
static int g_splFinMs = SPL_FADE_OUT;  // длительность финала (клик - короче, установка обновления - просто затухание)
static bool g_splMorph = false;        // перетекать в окно входа (не вошли в аккаунт)
static RectF g_splGate;                // где появится окно входа - в координатах заставки
static REAL splSeg(REAL x, REAL a, REAL b) { return x <= a ? 0 : x >= b ? 1 : (x - a) / (b - a); }

static void splashPaint(Graphics& g, int w, int h, ULONGLONG now) {
    REAL k = w / 800.0f;
    auto S = [&](REAL v) { return v * k; };
    REAL t = (REAL)(now - g_splT0) / 1000.0f;
    const Pal& P = pal();
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetPixelOffsetMode(PixelOffsetModeHalf);
    g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    g.Clear(Color(0, 0, 0, 0));
    // финал (после всех этапов): fo от 0 до 1
    bool fin = g_splOutT && g_splFinMs > SPL_FADE_OUT;
    REAL fo = fin ? min(1.0f, (REAL)(now - g_splOutT) / g_splFinMs) : 0;
    REAL fStages = splSeg(fo, 0.18f, 0.42f);   // этапы и полоса уходят вниз
    REAL fBadge = splSeg(fo, 0.22f, 0.50f);    // появляется "Всё готово"
    REAL fMorph = easeOut(splSeg(fo, 0.56f, 0.92f));  // карточка перетекает в следующее окно
    REAL ca = 1 - splSeg(fo, 0.52f, 0.74f);    // содержимое заставки гаснет перед перетеканием
    // карточка "Стекло" с мягкой тенью вокруг
    RectF card(S(20), S(16), w - S(40), h - S(40));
    REAL rad = S(24);
    if (fMorph > 0) {  // к окну входа - или чуть сжимаясь к центру, если сразу работаем
        RectF to = g_splMorph ? g_splGate : RectF(card.X + card.Width * 0.06f, card.Y + card.Height * 0.06f, card.Width * 0.88f, card.Height * 0.88f);
        card = RectF(card.X + (to.X - card.X) * fMorph, card.Y + (to.Y - card.Y) * fMorph, card.Width + (to.Width - card.Width) * fMorph,
                     card.Height + (to.Height - card.Height) * fMorph);
        rad = S(24) + (S(g_splMorph ? 8 : 24) - S(24)) * fMorph;
    }
    for (int q = 6; q >= 1; --q)
        fillRound(g, Color((BYTE)(10 + 4 * (6 - q)), 0, 0, 0), RectF(card.X - q * S(2.5f), card.Y - q * S(1.5f) + S(6), card.Width + q * S(5), card.Height + q * S(4)), rad + q * S(2.5f));
    GraphicsPath cp;
    roundPath(cp, card.X, card.Y, card.Width, card.Height, rad);
    {
        GraphicsState st = g.Save();
        Region rg(&cp);
        g.SetClip(&rg, CombineModeReplace);
        g.TranslateTransform(card.X, card.Y);
        drawAppBg(g, (int)card.Width + 1, (int)card.Height + 1, P);  // тот же фон, что у окон программы
        g.Restore(st);
    }
    // свечение акцента за логотипом - мягко "дышит"
    {
        float br = (0.85f + 0.15f * (float)sin(t * 2.2)) * (0.35f + 0.65f * ca) * (1 + 0.6f * (fBadge - fMorph > 0 ? fBadge - fMorph : 0));
        GraphicsPath gp;
        RectF gr(w / 2 - S(260), S(10), S(520), S(400));
        gp.AddEllipse(gr);
        PathGradientBrush pb(&gp);
        pb.SetCenterColor(withA(P.accent, (BYTE)((P.dark ? 80 : 50) * br)));
        Color edge = withA(P.accent, 0);
        int one = 1;
        pb.SetSurroundColors(&edge, &one);
        GraphicsState st = g.Save();
        Region rg(&cp);
        g.SetClip(&rg, CombineModeIntersect);
        g.FillEllipse(&pb, gr);
        g.Restore(st);
    }
    // рамка: светлее сверху, гаснет книзу (как у окон)
    {
        LinearGradientBrush fb(PointF(0, card.Y - 1), PointF(0, card.GetBottom() + 1), P.dark ? Color(70, 255, 255, 255) : Color(60, 0, 0, 0),
                               P.dark ? Color(12, 255, 255, 255) : Color(18, 0, 0, 0));
        Pen bp(&fb, 1.0f);
        g.DrawPath(&bp, &cp);
    }

    // логотип: появление с легким увеличением
    REAL la = easeOut((t - 0.1f) / 0.6f) * ca;
    REAL ls = S(132) * (0.86f + 0.14f * la) * (1 + 0.07f * (REAL)sin(3.14159 * splSeg(fo, 0.2f, 0.62f)));  // логотип "вздыхает"
    REAL ly = S(186);
    if (fin) {  // две волны от логотипа
        for (int q = 0; q < 2; ++q) {
            REAL wv = splSeg(fo, 0.16f + q * 0.13f, 0.62f + q * 0.13f);
            if (wv <= 0 || wv >= 1) continue;
            REAL r = S(70) + S(190) * easeOut(wv);
            Pen wp(withA(P.accent, (BYTE)(130 * (1 - wv) * (1 - wv))), S(2.0f - 1.2f * wv));
            g.DrawEllipse(&wp, w / 2 - r, ly - r, 2 * r, 2 * r);
        }
    }
    if (la > 0 && g_logo) {
        ColorMatrix cm = {{{1, 0, 0, 0, 0}, {0, 1, 0, 0, 0}, {0, 0, 1, 0, 0}, {0, 0, 0, la, 0}, {0, 0, 0, 0, 1}}};
        ImageAttributes ia;
        ia.SetColorMatrix(&cm);
        g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
        g.DrawImage(g_logo, RectF(w / 2 - ls / 2, ly - ls / 2, ls, ls), 0, 0, (REAL)LOGO_SRC, (REAL)LOGO_SRC, UnitPixel, &ia);
    }
    // название и подпись
    REAL ta = easeOut((t - 0.35f) / 0.6f) * ca;
    if (ta > 0) {
        Font fb(g_ffBrand ? g_ffBrand : g_ffSemi, S(48), g_ffBrand ? FontStyleRegular : g_semiStyle, UnitPixel);
        Font fs(g_ffBrand ? g_ffBrand : g_ffUI, S(15), FontStyleRegular, UnitPixel);
        REAL dy = S(14) * (1 - ta);
        drawTextIn(g, L"LOCKSTEP", &fb, withA(P.text, (BYTE)(255 * ta)), RectF(0, S(266) + dy, (REAL)w, S(64)), 1);
        drawTextIn(g, L"by horr1zzon", &fs, withA(P.muted, (BYTE)(255 * ta)), RectF(0, S(326) + dy, (REAL)w, S(24)), 1);
    }
    // этапы и прогресс: идет по времени, но ждет синхронизации (не дольше SPL_MAX_MS)
    REAL el = (REAL)(now - g_splT0);
    REAL pr = el / SPL_MIN_MS;
    if (!g_synced && pr > 0.85f) pr = 0.85f + 0.1f * (el - SPL_MIN_MS * 0.85f) / (SPL_MAX_MS - SPL_MIN_MS * 0.85f);
    if (g_splOutT) pr = 1;
    if (g_splUpd && g_updDone == 0) pr = g_updPct / 100.0f;  // полоса показывает загрузку обновления
    if (pr > 1) pr = 1;
    int stage = g_splOutT ? 4 : el < 1200 ? 0 : el < 2400 ? 1 : el < 3600 ? 2 : (g_synced ? 4 : 3);
    if (g_splUpd && !g_splOutT && el >= 2400) stage = 2;  // идет обновление - этап "Обновления" крутится, пока не скачается
    REAL ba = easeOut((t - 0.5f) / 0.5f) * (1 - fStages);
    GraphicsState stStages = g.Save();
    g.TranslateTransform(0, S(16) * easeOut(fStages));  // уходят вниз
    if (ba > 0) {
        // 4 этапа: точка-кольцо (идет - пульсирует), готово - залитый кружок с галочкой
        static const wchar_t* names[4] = {L"Настройки", L"Оверлей", L"Обновления", L"Время"};
        Font fst(g_ffSemi, S(12), g_semiStyle, UnitPixel);
        REAL sw = S(520), sx = w / 2 - sw / 2, sy = S(392), step = sw / 4;
        // когда этап закончился - от этого момента идут анимации галочки и заполнения линии
        static ULONGLONG doneAt[4] = {}, doneT0 = 0;
        if (doneT0 != g_splT0) { doneT0 = g_splT0; memset(doneAt, 0, sizeof(doneAt)); }
        for (int i = 0; i < 4; ++i) if (i < stage && !doneAt[i]) doneAt[i] = now;
        auto since = [&](int i) { return doneAt[i] ? (REAL)(now - doneAt[i]) / 1000.0f : 0.0f; };
        Pen ln(withA(P.muted, (BYTE)(60 * ba)), S(1.5f));
        for (int i = 0; i < 3; ++i) {  // линии между этапами: после галочки заполняются акцентом слева направо
            REAL x1 = sx + step * i + step / 2 + S(14), x2 = sx + step * (i + 1) + step / 2 - S(14);
            g.DrawLine(&ln, x1, sy, x2, sy);
            REAL f = i < stage ? easeOut((since(i) - 0.25f) / 0.45f) : 0;
            if (f > 0) {
                REAL xe = x1 + (x2 - x1) * f;
                LinearGradientBrush lb(PointF(x1 - 1, 0), PointF(xe + 1, 0), withA(P.accent, (BYTE)(140 * ba)), withA(P.accent, (BYTE)(240 * ba)));
                Pen lp(&lb, S(1.5f));
                g.DrawLine(&lp, x1, sy, xe, sy);
                if (f < 1) fillCircle(g, withA(P.accent, (BYTE)(120 * ba * (1 - f))), xe, sy, S(3));  // искра на конце
            }
        }
        for (int i = 0; i < 4; ++i) {
            REAL cx = sx + step * i + step / 2;
            bool done = i < stage, cur = i == stage;
            if (done) {
                // галочка: кружок "выпрыгивает", затем галочка прорисовывается, вокруг - расходящаяся волна
                REAL d = since(i);
                REAL pop = (REAL)easeOutBack(min(1.0, max(0.0, d / 0.35)));
                fillCircle(g, withA(P.accent, (BYTE)(255 * ba)), cx, sy, S(9) * pop);
                REAL wv = d / 0.6f;
                if (wv < 1) {
                    Pen wp(withA(P.accent, (BYTE)(150 * ba * (1 - wv))), S(1.5f));
                    REAL r = S(9) + S(10) * easeOut(wv);
                    g.DrawEllipse(&wp, cx - r, sy - r, 2 * r, 2 * r);
                }
                REAL ck = easeOut((d - 0.15f) / 0.35f);
                if (ck > 0) {
                    Pen cp(Color((BYTE)(255 * ba), 255, 255, 255), S(1.8f));
                    cp.SetStartCap(LineCapRound);
                    cp.SetEndCap(LineCapRound);
                    cp.SetLineJoin(LineJoinRound);
                    PointF a(cx - S(4), sy), b(cx - S(1), sy + S(3)), c(cx + S(4.5f), sy - S(3.5f));
                    REAL l1 = hypotf(b.X - a.X, b.Y - a.Y), l2 = hypotf(c.X - b.X, c.Y - b.Y), L = (l1 + l2) * ck;
                    if (L <= l1) g.DrawLine(&cp, a.X, a.Y, a.X + (b.X - a.X) * L / l1, a.Y + (b.Y - a.Y) * L / l1);
                    else {
                        REAL q = (L - l1) / l2;
                        PointF pts[3] = {a, b, PointF(b.X + (c.X - b.X) * q, b.Y + (c.Y - b.Y) * q)};
                        g.DrawLines(&cp, pts, 3);
                    }
                }
            } else if (cur) {
                // текущий этап: вращающаяся дуга переменной длины на бледном кольце + мягкое свечение
                float pu = 0.5f + 0.5f * (float)sin(t * 4.0);
                fillCircle(g, withA(P.accent, (BYTE)(40 * pu * ba)), cx, sy, S(12));
                Pen tr(withA(P.accent, (BYTE)(55 * ba)), S(2));
                g.DrawEllipse(&tr, cx - S(8), sy - S(8), S(16), S(16));
                Pen arc(withA(P.accent, (BYTE)(255 * ba)), S(2.2f));
                arc.SetStartCap(LineCapRound);
                arc.SetEndCap(LineCapRound);
                REAL sweep = 70 + 160 * (0.5f + 0.5f * (float)sin(t * 3.1));
                REAL start = fmodf(t * 400.0f, 360.0f);
                g.DrawArc(&arc, cx - S(8), sy - S(8), S(16), S(16), start, sweep);
                fillCircle(g, withA(P.accent, (BYTE)(200 * ba)), cx, sy, S(2.2f));
            } else {
                // ждет своей очереди: кольцо мягко мигает, у соседних - со сдвигом, как "волна ожидания"
                float bl = 0.5f + 0.5f * (float)sin(t * 3.4 - i * 0.9);
                Pen rp(withA(P.muted, (BYTE)((50 + 120 * bl) * ba)), S(1.5f));
                g.DrawEllipse(&rp, cx - S(7), sy - S(7), S(14), S(14));
                fillCircle(g, withA(P.muted, (BYTE)(90 * bl * ba)), cx, sy, S(1.8f));
            }
            drawTextIn(g, T(names[i]), &fst, done || cur ? withA(P.text, (BYTE)(235 * ba)) : withA(P.muted, (BYTE)(170 * ba)),
                       RectF(cx - step / 2, sy + S(16), step, S(18)), 1);
        }
        // полоса прогресса: дорожка, градиентная заливка, светящийся край и бегущий блик
        RectF tr(w / 2 - S(220), S(454), S(440), S(4));
        fillRound(g, withA(P.dark ? Color(255, 255, 255, 255) : Color(255, 0, 0, 0), (BYTE)(26 * ba)), tr, S(2));
        if (pr > 0.01f) {
            RectF fr(tr.X, tr.Y, tr.Width * pr, tr.Height);
            Color ac = P.accent;
            Color hi(255, (BYTE)min(255, ac.GetR() + 70), (BYTE)min(255, ac.GetG() + 70), (BYTE)min(255, ac.GetB() + 70));
            LinearGradientBrush lb(PointF(tr.X - 1, 0), PointF(fr.GetRight() + 1, 0), withA(ac, (BYTE)(200 * ba)), withA(hi, (BYTE)(255 * ba)));
            GraphicsPath fp;
            roundPath(fp, fr.X, fr.Y, fr.Width, fr.Height, S(2));
            g.FillPath(&lb, &fp);
            // блик бежит по заливке
            REAL sh = fmodf(t * 0.9f, 1.4f) - 0.2f;
            REAL bx = fr.X + fr.Width * sh;
            {
                GraphicsState st = g.Save();
                Region rg(&fp);
                g.SetClip(&rg, CombineModeIntersect);
                LinearGradientBrush gl(PointF(bx - S(40), 0), PointF(bx + S(40), 0), Color(0, 255, 255, 255), Color(0, 255, 255, 255));
                Color cs[3] = {Color(0, 255, 255, 255), Color((BYTE)(150 * ba), 255, 255, 255), Color(0, 255, 255, 255)};
                REAL ps[3] = {0, 0.5f, 1};
                gl.SetInterpolationColors(cs, ps, 3);
                g.FillRectangle(&gl, RectF(bx - S(40), fr.Y, S(80), fr.Height));
                g.Restore(st);
            }
            // светящийся край
            GraphicsPath hp;
            hp.AddEllipse(fr.GetRight() - S(14), fr.Y - S(10), S(28), S(24));
            PathGradientBrush hb(&hp);
            hb.SetCenterColor(withA(hi, (BYTE)(170 * ba)));
            Color e0 = withA(hi, 0);
            int one = 1;
            hb.SetSurroundColors(&e0, &one);
            g.FillPath(&hb, &hp);
        }
        const wchar_t* st;
        wchar_t buf[96];
        if (g_splUpd && g_updDone == 1) st = T(L"Установка обновления...");
        else if (g_splUpd && g_updDone == 0) {
            swprintf(buf, 96, T(L"Загрузка обновления %ls: %ld%%"), g_updVer, (long)g_updPct);
            st = buf;
        } else if (g_splOutT) st = T(L"Готово! Удачных рейдов!");
        else if (el < 1200) st = T(L"Загрузка настроек...");
        else if (el < 2400) st = T(L"Подготовка оверлея...");
        else if (el < 3600) st = T(L"Проверка обновлений...");
        else if (g_synced) {
            swprintf(buf, 96, T(L"Время сверено: NTP ±%ld мс"), (long)g_errMs);
            st = buf;
        } else st = T(L"Синхронизация времени...");
        Font ff(g_ffUI, S(13), FontStyleRegular, UnitPixel);
        drawTextIn(g, st, &ff, withA(P.muted, (BYTE)(230 * ba)), RectF(0, S(468), (REAL)w, S(24)), 1);
    }
    g.Restore(stStages);
    // "Всё готово": плашка выпрыгивает на место этапов, галочка рисуется, текст проявляется с разлетом букв
    if (fin && fBadge > 0 && ca > 0) {
        REAL pop = (REAL)easeOutBack(fBadge), a = min(1.0f, fBadge * 2.2f) * ca;
        Font f1(g_ffSemi, S(17), g_semiStyle, UnitPixel), f2(g_ffUI, S(14), FontStyleRegular, UnitPixel);
        bool upd = g_splUpd && g_updDone == 1;
        wchar_t uv[64];
        swprintf(uv, 64, T(L"Обновление %ls загружено"), g_updVer);
        const wchar_t* t1 = upd ? uv : T(L"Всё готово");
        const wchar_t* t2 = upd ? T(L"перезапуск...") : T(L"удачных рейдов!");
        REAL w1 = textW(g, t1, &f1), w2 = textW(g, t2, &f2), sep = S(18);
        REAL bw = S(44) + w1 + sep + w2 + S(26), bh = S(46);
        REAL cx = w / 2.0f, cy = S(418);
        GraphicsState st = g.Save();
        g.TranslateTransform(cx, cy);
        g.ScaleTransform(0.7f + 0.3f * pop, 0.7f + 0.3f * pop);
        g.TranslateTransform(-cx, -cy);
        RectF b(cx - bw / 2, cy - bh / 2, bw, bh);
        // свечение под плашкой
        {
            GraphicsPath gp;
            gp.AddEllipse(RectF(b.X - S(30), b.Y - S(22), b.Width + S(60), b.Height + S(44)));
            PathGradientBrush pb(&gp);
            pb.SetCenterColor(withA(P.accent, (BYTE)(70 * a)));
            Color e0 = withA(P.accent, 0);
            int one = 1;
            pb.SetSurroundColors(&e0, &one);
            g.FillPath(&pb, &gp);
        }
        fillRound(g, P.dark ? Color((BYTE)(30 * a), 255, 255, 255) : Color((BYTE)(200 * a), 255, 255, 255), b, bh / 2);
        strokeRound(g, withA(P.accent, (BYTE)(150 * a)), 1.0f, b, bh / 2);
        REAL ix = b.X + S(25), iy = cy;
        fillCircle(g, withA(P.accent, (BYTE)(255 * a)), ix, iy, S(11) * (REAL)easeOutBack(splSeg(fBadge, 0.1f, 0.6f)));
        REAL ck = easeOut(splSeg(fBadge, 0.35f, 0.85f));
        if (ck > 0) {
            Pen cp(Color((BYTE)(255 * a), 255, 255, 255), S(2.0f));
            cp.SetStartCap(LineCapRound);
            cp.SetEndCap(LineCapRound);
            cp.SetLineJoin(LineJoinRound);
            PointF p0(ix - S(5), iy), p1(ix - S(1.5f), iy + S(3.5f)), p2(ix + S(5.5f), iy - S(4));
            REAL l1 = hypotf(p1.X - p0.X, p1.Y - p0.Y), l2 = hypotf(p2.X - p1.X, p2.Y - p1.Y), L = (l1 + l2) * ck;
            if (L <= l1) g.DrawLine(&cp, p0.X, p0.Y, p0.X + (p1.X - p0.X) * L / l1, p0.Y + (p1.Y - p0.Y) * L / l1);
            else {
                REAL q = (L - l1) / l2;
                PointF pts[3] = {p0, p1, PointF(p1.X + (p2.X - p1.X) * q, p1.Y + (p2.Y - p1.Y) * q)};
                g.DrawLines(&cp, pts, 3);
            }
        }
        REAL ta1 = easeOut(splSeg(fBadge, 0.3f, 0.8f)), ta2 = easeOut(splSeg(fBadge, 0.5f, 1.0f));
        REAL tx = ix + S(19);
        drawTextIn(g, t1, &f1, withA(P.text, (BYTE)(255 * a * ta1)), RectF(tx + S(10) * (1 - ta1), b.Y, w1 + S(6), bh));
        fillCircle(g, withA(P.muted, (BYTE)(160 * a * ta2)), tx + w1 + sep / 2, cy, S(1.8f));
        drawTextIn(g, t2, &f2, withA(P.muted, (BYTE)(240 * a * ta2)), RectF(tx + w1 + sep + S(10) * (1 - ta2), b.Y, w2 + S(6), bh));
        g.Restore(st);
    }
    // блик проходит по карточке наискосок
    if (fin) {
        REAL sh = splSeg(fo, 0.3f, 0.66f);
        if (sh > 0 && sh < 1) {
            GraphicsState st = g.Save();
            Region rg(&cp);
            g.SetClip(&rg, CombineModeIntersect);
            REAL x0 = card.X - S(200) + (card.Width + S(400)) * easeOut(sh);
            PointF poly[4] = {PointF(x0 - S(60), card.GetBottom()), PointF(x0 + S(40), card.Y), PointF(x0 + S(130), card.Y), PointF(x0 + S(30), card.GetBottom())};
            LinearGradientBrush lb(PointF(x0 - S(60), 0), PointF(x0 + S(130), 0), Color(0, 255, 255, 255), Color(0, 255, 255, 255));
            Color cs[3] = {Color(0, 255, 255, 255), Color((BYTE)((P.dark ? 34 : 60) * sin(3.14159 * sh)), 255, 255, 255), Color(0, 255, 255, 255)};
            REAL ps[3] = {0, 0.5f, 1};
            lb.SetInterpolationColors(cs, ps, 3);
            g.FillPolygon(&lb, poly, 4);
            g.Restore(st);
        }
    }
    // низ: подсказка "пропустить" и версия плашкой
    Font fsm(g_ffUI, S(11.5f), FontStyleRegular, UnitPixel);
    REAL ha = easeOut((t - 1.4f) / 0.6f);
    (void)ha;  // заставку пропустить нельзя - подсказки нет
    if (ca > 0.01f) {
        REAL vw = textW(g, APP_VERSION, &fsm) + S(20);
        RectF vr(card.GetRight() - S(22) - vw, card.GetBottom() - S(38), vw, S(22));
        fillRound(g, P.dark ? Color((BYTE)(26 * ca), 255, 255, 255) : Color((BYTE)(16 * ca), 0, 0, 0), vr, S(11));
        drawTextIn(g, APP_VERSION, &fsm, withA(P.muted, (BYTE)(200 * ca)), vr, 1);
    }
}

static LRESULT CALLBACK splashProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_SETCURSOR:
        SetCursor(LoadCursorW(nullptr, IDC_ARROW));
        return TRUE;
    }
    return DefWindowProcW(w, msg, wp, lp);
}

static bool runSplash() {
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = splashProc;
    wc.hInstance = g_inst;
    wc.lpszClassName = L"ArcSyncSplash_horr1zzon";
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    RegisterClassExW(&wc);
    HDC sdc = GetDC(nullptr);
    int dpi = GetDeviceCaps(sdc, LOGPIXELSY);
    ReleaseDC(nullptr, sdc);
    RECT wa;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    int w = MulDiv(800, dpi, 96), h = MulDiv(600, dpi, 96);
    int maxW = (wa.right - wa.left) * 8 / 10, maxH = (wa.bottom - wa.top) * 8 / 10;
    if (w > maxW || h > maxH) {
        double f = min((double)maxW / w, (double)maxH / h);
        w = (int)(w * f);
        h = (int)(h * f);
    }
    int x = wa.left + (wa.right - wa.left - w) / 2, y = wa.top + (wa.bottom - wa.top - h) / 2;
    // не вошли в аккаунт - после заставки откроется окно входа: карточка перетечет прямо в него
    accLoadToken();
    g_splMorph = !accLoggedIn();
    {
        int gw = MulDiv(GATE_W, dpi, 96), gh = MulDiv(GATE_H, dpi, 96);
        g_splGate = RectF((REAL)(wa.left + (wa.right - wa.left - gw) / 2 - x), (REAL)(wa.top + (wa.bottom - wa.top - gh) / 2 - y), (REAL)gw, (REAL)gh);
        if (gw > w || gh > h) g_splMorph = false;  // окно входа больше заставки - просто сжимаемся
    }
    g_splFinMs = SPL_FADE_OUT;
    HWND sw = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW, wc.lpszClassName, L"Lockstep", WS_POPUP, x, y, w, h,
                              nullptr, nullptr, g_inst, nullptr);
    if (!sw) return false;
    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    void* bits = nullptr;
    HDC mdc = CreateCompatibleDC(nullptr);
    HBITMAP dib = CreateDIBSection(mdc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    HGDIOBJ old = SelectObject(mdc, dib);
    g_splT0 = GetTickCount64();
    g_splOutT = 0;
    ShowWindow(sw, SW_SHOWNOACTIVATE);
    SetForegroundWindow(sw);
    for (;;) {
        MSG m;
        while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&m);
            DispatchMessageW(&m);
        }
        ULONGLONG now = GetTickCount64();
        ULONGLONG el = now - g_splT0;
        // найдено обновление - качаем прямо в заставке и ставим тихо
        if (g_updState == UPD_AVAILABLE && !g_splUpd) {
            g_splUpd = true;
            updDownload();
        }
        bool updBusy = g_splUpd && g_updDone == 0 && el < 120000;  // скачивание (не дольше 2 мин)
        bool checking = g_updState == UPD_CHECKING && el < (ULONGLONG)SPL_MAX_MS;
        if (g_splUpd && g_updDone == 1 && !g_splOutT) { g_splFinMs = 1700; g_splMorph = false; g_splOutT = now; }  // скачали - финал "перезапуск"
        if (!g_splOutT && !updBusy && !checking && ((el >= (ULONGLONG)SPL_MIN_MS && g_synced) || el >= (ULONGLONG)SPL_MAX_MS)) {
            g_splFinMs = 1700;
            g_splOutT = now;
        }
        double a = min(1.0, (double)el / SPL_FADE_IN);
        if (g_splOutT) {
            double o = (double)(now - g_splOutT) / g_splFinMs;
            if (o >= 1) break;
            if (g_splFinMs > SPL_FADE_OUT) o = max(0.0, (o - 0.86) / 0.14);  // финал: затухание - в самом конце, уже в форме нового окна
            a = min(a, 1 - o);
        }
        {
            Bitmap bmp(w, h, w * 4, PixelFormat32bppPARGB, (BYTE*)bits);
            Graphics g(&bmp);
            splashPaint(g, w, h, now);
        }
        POINT src = {0, 0}, pos = {x, y};
        SIZE sz = {w, h};
        BLENDFUNCTION bf = {AC_SRC_OVER, 0, (BYTE)(255 * a * a * (3 - 2 * a)), AC_SRC_ALPHA};
        UpdateLayeredWindow(sw, nullptr, &pos, &sz, mdc, &src, 0, &bf, ULW_ALPHA);
        MsgWaitForMultipleObjects(0, nullptr, FALSE, 15, QS_ALLINPUT);
    }
    DestroyWindow(sw);
    SelectObject(mdc, old);
    DeleteObject(dib);
    DeleteDC(mdc);
    logLine(L"заставка: %llu мс", (unsigned long long)(GetTickCount64() - g_splT0));
    if (g_splUpd && g_updDone == 1) {
        // установщик сам закроет старую версию (если что-то осталось) и запустит новую
        HINSTANCE r = ShellExecuteW(nullptr, L"open", g_updFile, L"/S /splash", nullptr, SW_SHOWNORMAL);  // новая версия - снова с заставкой
        if ((INT_PTR)r > 32) {
            logLine(L"обновление из заставки: запущен установщик %ls", g_updFile);
            return true;
        }
        InterlockedExchange(&g_updState, UPD_FAILED);
    }
    return false;
}

static void setDpiAware() {
    typedef BOOL(WINAPI * Fn)(HANDLE);
    HMODULE u = GetModuleHandleW(L"user32.dll");
    Fn f = u ? (Fn)(void*)GetProcAddress(u, "SetProcessDpiAwarenessContext") : nullptr;
    if (!f || !f((HANDLE)-4)) SetProcessDPIAware();  // -4 = PER_MONITOR_AWARE_V2
}

// ---------- клик по окну, которое заблокировано диалогом ----------
// Windows в этом случае играет системный звук. Вместо него - диалог, который "мешает", коротко трясется.
// Все наши окна верхнего уровня получают подкласс при создании (хук WH_CBT на поток интерфейса).
static struct { HWND w; RECT r; ULONGLONG t0; UINT_PTR id; } g_shk;
static void CALLBACK shakeTick(HWND, UINT, UINT_PTR, DWORD) {
    if (!g_shk.w) return;
    REAL t = (REAL)(GetTickCount64() - g_shk.t0) / 1000.0f, dur = 0.42f;
    if (t >= dur || !IsWindow(g_shk.w)) {
        if (IsWindow(g_shk.w)) SetWindowPos(g_shk.w, nullptr, g_shk.r.left, g_shk.r.top, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        KillTimer(nullptr, g_shk.id);
        g_shk.w = nullptr;
        return;
    }
    HDC dc = GetDC(nullptr);
    int dpi = GetDeviceCaps(dc, LOGPIXELSX);
    ReleaseDC(nullptr, dc);
    REAL k = 1 - t / dur;
    int dx = (int)lroundf(MulDiv(10, dpi, 96) * sinf(6.2831853f * 13.0f * t) * k * k);
    SetWindowPos(g_shk.w, nullptr, g_shk.r.left + dx, g_shk.r.top, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}
static void shakeWindow(HWND w) {
    if (!w || !IsWindow(w)) return;
    if (g_shk.w == w) { g_shk.t0 = GetTickCount64(); return; }  // уже трясется - начать заново с того же места
    if (g_shk.w && IsWindow(g_shk.w))
        SetWindowPos(g_shk.w, nullptr, g_shk.r.left, g_shk.r.top, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    if (g_shk.id) KillTimer(nullptr, g_shk.id);
    g_shk.w = w;
    GetWindowRect(w, &g_shk.r);
    g_shk.t0 = GetTickCount64();
    g_shk.id = SetTimer(nullptr, 0, 10, shakeTick);
    SetForegroundWindow(w);
}
// какое окно мешает: последний активный "владелец" -> попап, иначе любое видимое включенное наше окно поверх
static HWND blockerFor(HWND w) {
    HWND p = GetLastActivePopup(w);
    if (p && p != w && IsWindowVisible(p) && IsWindowEnabled(p)) return p;
    HWND fg = GetForegroundWindow();
    DWORD pid = 0;
    if (fg) GetWindowThreadProcessId(fg, &pid);
    if (fg && fg != w && pid == GetCurrentProcessId() && IsWindowEnabled(fg) && fg != g_hwnd) return fg;
    struct Ctx { HWND w, found; } c = {w, nullptr};
    EnumThreadWindows(GetCurrentThreadId(), [](HWND h, LPARAM lp) -> BOOL {
        Ctx* c = (Ctx*)lp;
        if (h != c->w && h != g_hwnd && IsWindowVisible(h) && IsWindowEnabled(h) && !(GetWindowLongW(h, GWL_EXSTYLE) & WS_EX_TOOLWINDOW)) {
            c->found = h;
            return FALSE;
        }
        return TRUE;
    }, (LPARAM)&c);
    return c.found;
}
static LRESULT CALLBACK blockSubProc(HWND w, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR) {
    if (msg == WM_SETCURSOR && (short)LOWORD(lp) == HTERROR &&
        (HIWORD(lp) == WM_LBUTTONDOWN || HIWORD(lp) == WM_RBUTTONDOWN || HIWORD(lp) == WM_MBUTTONDOWN)) {
        shakeWindow(blockerFor(w));
        return TRUE;  // без системного звука
    }
    if (msg == WM_NCDESTROY) RemoveWindowSubclass(w, blockSubProc, 77);
    return DefSubclassProc(w, msg, wp, lp);
}
static LRESULT CALLBACK cbtProc(int code, WPARAM wp, LPARAM lp) {
    if (code == HCBT_CREATEWND) {
        CBT_CREATEWNDW* cw = (CBT_CREATEWNDW*)lp;
        if (cw && cw->lpcs && !(cw->lpcs->style & WS_CHILD)) SetWindowSubclass((HWND)wp, blockSubProc, 77, 0);
    }
    return CallNextHookEx(nullptr, code, wp, lp);
}

// ---------- отчет о падении: код, адрес внутри exe и шаг запуска - в %TEMP%\Lockstep_crash.txt и окном ----------
static const wchar_t* volatile g_step = L"старт";
static LONG WINAPI crashFilter(EXCEPTION_POINTERS* ep) {
    static volatile LONG once = 0;
    if (InterlockedExchange(&once, 1)) return EXCEPTION_EXECUTE_HANDLER;
    HMODULE base = GetModuleHandleW(nullptr);
    ULONG_PTR addr = (ULONG_PTR)ep->ExceptionRecord->ExceptionAddress;
    HMODULE mod = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)addr, &mod);
    wchar_t mname[MAX_PATH] = L"?";
    if (mod) GetModuleFileNameW(mod, mname, MAX_PATH);
    const wchar_t* mn = wcsrchr(mname, L'\\');
    wchar_t t[1024];
    swprintf(t, 1024, L"Lockstep %ls упал.\n\nКод: 0x%08lX\nМодуль: %ls + 0x%llX\nexe + 0x%llX\nШаг: %ls\n\nОтчет сохранен в %%TEMP%%\\Lockstep_crash.txt",
             APP_VERSION, (unsigned long)ep->ExceptionRecord->ExceptionCode, mn ? mn + 1 : mname,
             (unsigned long long)(addr - (ULONG_PTR)mod), (unsigned long long)(addr - (ULONG_PTR)base), g_step);
    // стек: адреса внутри exe (по ним по map-файлу видно, какие функции вызывались)
    {
        IMAGE_NT_HEADERS* nt = (IMAGE_NT_HEADERS*)((BYTE*)base + ((IMAGE_DOS_HEADER*)base)->e_lfanew);
        ULONG_PTR lo = (ULONG_PTR)base, hi = lo + nt->OptionalHeader.SizeOfImage;
        ULONG_PTR* sp = (ULONG_PTR*)ep->ContextRecord->Rsp;
        wchar_t* p = t + wcslen(t);
        size_t left = 1024 - (p - t);
        int n = swprintf(p, left, L"\nrip=0x%llX rsp=0x%llX\nстек:", (unsigned long long)ep->ContextRecord->Rip, (unsigned long long)ep->ContextRecord->Rsp);
        p += n; left -= n;
        int found = 0;
        ULONG_PTR slo = 0, shi = 0;
        GetCurrentThreadStackLimits(&slo, &shi);
        for (int i = 0; i < 4096 && found < 16 && left > 24; ++i) {
            if ((ULONG_PTR)(sp + i + 1) > shi || (ULONG_PTR)(sp + i) < slo) break;
            ULONG_PTR v = sp[i];
            if (v > lo + 0x1000 && v < hi) {
                n = swprintf(p, left, L" %llX", (unsigned long long)(v - lo));
                p += n; left -= n;
                ++found;
            }
        }
    }
    wchar_t path[MAX_PATH];
    GetTempPathW(MAX_PATH, path);
    wcscat(path, L"Lockstep_crash.txt");
    if (FILE* f = _wfopen(path, L"w, ccs=UTF-8")) { fputws(t, f); fclose(f); }
    if (g_cfgDir[0]) logLine(L"ПАДЕНИЕ: код 0x%08lX, exe+0x%llX, шаг: %ls", (unsigned long)ep->ExceptionRecord->ExceptionCode,
                             (unsigned long long)(addr - (ULONG_PTR)base), g_step);
    MessageBoxW(nullptr, t, L"Lockstep", MB_ICONERROR | MB_TOPMOST);
    return EXCEPTION_EXECUTE_HANDLER;
}

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR, int) {
    SetUnhandledExceptionFilter(crashFilter);
    SetWindowsHookExW(WH_CBT, cbtProc, nullptr, GetCurrentThreadId());  // клик по заблокированному окну - тряска вместо звука
    if (wcsstr(GetCommandLineW(), L"--stats-uninstall")) {
        // вызывает деинсталлятор: отправить "удалено" и выйти (окон не создаем)
        g_inst = hInst;
        cfgResolvePath();
        logInit(g_cfgDir);
        GetPrivateProfileStringW(L"stats", L"id", L"", g_statsId, 40, g_cfgPath);
        GetPrivateProfileStringW(L"stats", L"url", L"", g_statsUrl, 512, g_cfgPath);
        g_lang = GetPrivateProfileIntW(L"overlay", L"lang", 0, g_cfgPath);
        if (g_lang < 0 || g_lang > 2) g_lang = 0;
        cfg.lang = g_lang;
        if (g_statsId[0] && g_statsUrl[0]) statsSend("uninstall");
        return 0;
    }
    bool wantSettings = wcsstr(GetCommandLineW(), L"--settings") != nullptr;
    HANDLE mutex = CreateMutexW(nullptr, FALSE, L"Local\\ArcSync_by_horr1zzon");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND other = FindWindowW(WND_CLASS, nullptr);
        if (other && wantSettings) {
            DWORD pid = 0;
            GetWindowThreadProcessId(other, &pid);
            AllowSetForegroundWindow(pid);
            PostMessageW(other, WM_OPEN_SETTINGS, 0, 0);
            return 0;
        }
        cfgResolvePath();
        logInit(g_cfgDir);
        logLine(L"вторая копия: уже запущен другой Lockstep, выхожу");
        g_inst = hInst;
        setDpiAware();
        cfgLoad();
        g_lang = cfg.lang;
        GdiplusStartupInput gsi1;
        GdiplusStartup(&g_gdipToken, &gsi1, nullptr);
        initFonts();
        appMessage(nullptr, T(L"Lockstep уже запущен"), L"Программа уже работает - ее значок в трее, рядом с часами. Нажмите на него правой кнопкой, чтобы открыть настройки.", 1);
        return 0;
    }
    g_inst = hInst;
    setDpiAware();
    INITCOMMONCONTROLSEX icc = {sizeof(icc), ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&icc);
    GdiplusStartupInput gsi;
    GdiplusStartup(&g_gdipToken, &gsi, nullptr);
    g_step = L"шрифты";
    initFonts();
    g_step = L"настройки";

    InitializeCriticalSection(&g_cs);
    QueryPerformanceFrequency(&g_freq);
    g_anchorTrue = sysNow();
    g_anchorPerf = perfNow();
    g_wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    cfgLoad();
    lookLoad();
    g_ffNumReg = nullptr;  // "не жирные" цифры - тем же основным шрифтом (Montserrat)
    logLine(L"запуск %ls, конфиг: %ls, закреплен=%d, тема=%d", APP_VERSION, g_cfgPath, cfg.locked, cfg.theme);
    logLine(L"шрифт: %ls", g_gdiFace);
    g_step = L"после настроек";
    timeBeginPeriod(1);
    g_lang = cfg.lang;
    CloseHandle(CreateThread(nullptr, 0, syncThread, nullptr, 0, nullptr));  // сверка времени идет уже во время заставки
    {
        const wchar_t* uo = wcsstr(GetCommandLineW(), L"--update-url=");
        if (uo) {
            uo += 13;
            int i = 0;
            while (uo[i] && uo[i] != L' ' && i < 511) { g_updApi[i] = uo[i]; ++i; }
            g_updApi[i] = 0;
        } else {
            wcscpy(g_updApi, UPD_API);
        }
    }
#ifdef TEST_BUILD
    // тестовая сборка: без обновлений, статистика и обратная связь - только на тестовый сервер
    g_updApi[0] = 0;
    wcscpy(g_statsUrl, TEST_STATS_URL);
    statsLaunch();
#ifdef DBG_LOCAL
    if (wcsstr(GetCommandLineW(), L"--dbg-quit"))
        CloseHandle(CreateThread(nullptr, 0, [](LPVOID) -> DWORD { Sleep(6000); statsStop(); logLine(L"dbg: stop sent"); ExitProcess(0); }, nullptr, 0, nullptr));
    if (wcsstr(GetCommandLineW(), L"--dbg-menu"))
        CloseHandle(CreateThread(nullptr, 0, [](LPVOID) -> DWORD { Sleep(4000); PostMessageW(g_hwnd, WM_APP + 77, 0, 0); return 0; }, nullptr, 0, nullptr));
    if (wcsstr(GetCommandLineW(), L"--dbg-fb")) { showFeedbackDialog(nullptr); return 0; }
    if (wcsstr(GetCommandLineW(), L"--dbg-msg")) { appMessage(nullptr, APP_TITLE, L"Эти сочетания заняты другой программой и не работают:\nCtrl+Alt+S\n\nНазначьте другие в настройках (меню значка Lockstep в трее).", 2); return 0; }
#endif
#else
    // адрес сервера: из config.ini; пусто или старый адрес Arc Sync (workers.dev, без аккаунтов) - боевой по умолчанию
    GetPrivateProfileStringW(L"stats", L"url", L"", g_statsUrl, 512, g_cfgPath);
    if (!g_statsUrl[0] || wcsstr(g_statsUrl, L".workers.dev")) {
        wcscpy(g_statsUrl, PROD_STATS_URL);
        WritePrivateProfileStringW(L"stats", L"url", g_statsUrl, g_cfgPath);
    }
    updCheck(false);  // проверка обновлений идет параллельно с заставкой
#endif

    g_iconBig = (HICON)LoadImageW(hInst, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON,
                                  GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), 0);
    g_iconSmall = (HICON)LoadImageW(hInst, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON,
                                    GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0);
    loadLogo();
    bool autostarted = wcsstr(GetCommandLineW(), L"--autostart") != nullptr;
    g_step = L"заставка";
    if (cfg.splash && !autostarted && !wcsstr(GetCommandLineW(), L"--nosplash") && runSplash()) {
        timeEndPeriod(1);
        CloseHandle(mutex);
        return 0;  // идет обновление: новая версия запустится сама
    }

    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = wndProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = g_iconBig;
    wc.hIconSm = g_iconSmall;
    wc.lpszClassName = WND_CLASS;
    RegisterClassExW(&wc);

    g_step = L"окно оверлея";
    g_hwnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW, WND_CLASS, APP_TITLE,
                             WS_POPUP, 0, 0, 10, 10, nullptr, nullptr, hInst, nullptr);
    if (!g_hwnd) return 1;

    if (!cfg.scale) cfg.scale = 170;  // стартовый размер
    g_hintIntro = cfg.hintRuns < 3;   // первые три запуска подсказка видна и у закрепленного
    if (g_hintIntro) {
        ++cfg.hintRuns;
        writeInt(L"hintRuns", cfg.hintRuns);
    }
    buildSounds(cfg.soundStyle, cfg.volume);
    makeOverlayFonts();
    ovTipsInit();
    layout();
    applyStyle();
    ShowWindow(g_hwnd, SW_SHOWNOACTIVATE);
    startFade(1, GetTickCount64());  // мягкое появление

    g_msgTaskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    g_step = L"значок в трее";
    trayAdd();
    wchar_t failed[256];
    registerHotkeys(failed, 256);
    layout();  // строка подсказки нужна, если сочетание занято
    if (failed[0]) {
        // часто клавиши еще держит только что закрытая копия - пробуем снова каждые 2 с (до 30 с)
        g_hkRetries = 0;
        SetTimer(g_hwnd, TIMER_HKRETRY, 2000, nullptr);
        wchar_t m[300];
        swprintf(m, 300, T(L"заняты: %ls"), failed);
        flash(m, 6000);
    }
    SetTimer(g_hwnd, TIMER_FRAME, 10, nullptr);
    // результат проверки обновлений мог прийти еще во время заставки, когда окна не было
    if (g_updState != UPD_CHECKING && g_updState != UPD_IDLE) PostMessageW(g_hwnd, WM_UPD_RESULT, 0, 0);
    if (!cfg.tutDone) PostMessageW(g_hwnd, WM_OPEN_SETTINGS, 1, 0);  // первый запуск: настройки с обучением
    else {
        if (wantSettings) PostMessageW(g_hwnd, WM_OPEN_SETTINGS, 0, 0);
    }

    if (!g_statsUrl[0]) GetPrivateProfileStringW(L"stats", L"url", L"", g_statsUrl, 512, g_cfgPath);
#ifdef DBG_LOCAL
    if (const wchar_t* t = wcsstr(GetCommandLineW(), L"--dbg-token=")) {
        for (int i = 0; i < 64; ++i) g_accTok[i] = (char)t[12 + i];
        g_accTok[64] = 0;
        accSaveToken();
    }
    if (wcsstr(GetCommandLineW(), L"--dbg-friends"))
        CloseHandle(CreateThread(nullptr, 0, [](LPVOID) -> DWORD { Sleep(2500); PostMessageW(g_hwnd, WM_APP + 78, 0, 0); return 0; }, nullptr, 0, nullptr));
#endif
    g_step = L"аккаунт";
    autostartEnabled();  // перенос автозапуска Arc Sync -> Lockstep (если был)
    accStart();  // аккаунт, друзья, сверка рейда
    gateIntercept(false);  // не вошли - сразу окно входа через Steam

    MSG msg;
    g_step = L"работа";
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    timeEndPeriod(1);
    CloseHandle(mutex);
    return 0;
}
