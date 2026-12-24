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
#include <set>
#include <winhttp.h>
#include <commctrl.h>
#include <shellapi.h>
#include <commdlg.h>
#include <mmsystem.h>
#include <dwmapi.h>
#include <d2d1.h>
#include <dwrite.h>
#include <uxtheme.h>
#include <vector>
#include <cstdint>
#include "sounds_synth.h"
#include <algorithm>
#include <deque>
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
static const wchar_t* APP_VERSION = L"v2.9.18";
static const int APP_BUILD = 39;  // номер сборки внутри версии: тестовые перезаливы одной версии (2.8.3 сборка 1, 2...)
// номер сборки показывается только тестерам (13.12): программа ставилась из тестового канала - config.ini [update] tb = версия.сборка
static const wchar_t* appVer();  // v2.8.5 у всех, v2.8.5.3 у тестера на тестовой сборке
static int g_updBuild = 0;      // номер сборки найденной версии (0 - не указан)
static bool g_updTest = false;  // найденная версия - тестовая (только для тестеров)
static const wchar_t* updVerShow(const wchar_t* v, int b) { static wchar_t o[48]; if (b > 0 && (g_updTest || !wcscmp(v, APP_VERSION + (APP_VERSION[0] == L'v')) || !wcscmp(v, APP_VERSION))) swprintf(o, 48, L"%ls.%d", v, b); else swprintf(o, 48, L"%ls", v); return o; }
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
enum { ID_FRIENDS = 160, ID_HIDETIMER, ID_HIDEFR, ID_DND, ID_MYPROFILE, ID_OPENGRP, ID_AWARDS };
enum { ID_SETTINGS = 100, ID_FEEDBACK = 150, ID_LOCK, ID_HIDE, ID_SOUND, ID_RESYNC, ID_AUTOSTART, ID_QUIT, ID_UPDATE, ID_TARGET = 200, ID_POS0 = 300 };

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

// окна в тёмной теме (настройки, друзья, профиль, группа, чат): акцент и подписи из палитры 12.12; оверлеи - PAL_DARK
static const Pal PAL_WIN = {
    Color(255, 13, 16, 22), Color(255, 21, 26, 35), Color(255, 38, 44, 56), Color(255, 233, 237, 244),
    Color(255, 95, 100, 109), Color(255, 114, 114, 116), Color(255, 10, 14, 20), Color(255, 61, 220, 132),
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
static void raidTick(ULONGLONG now);
static void raidOverlayToggle();
static bool friendsOverlayOn();
static void friendsOverlaySet(bool on);
static void resetOverlaysLayout();
static void ovlFilterChanged();  // число/фильтры списка друзей в оверлее изменились - обновить
static void cdApplySec();         // число секунд обратного отсчёта изменили в настройках
static void ovlPickerShow();
static void friendsPanelToggle();
struct UI;
static void pageAccount(UI& u);
static void accountClick(int k);
static void accOnUpdate(WPARAM wp);
static void accStart();

// действия и горячие клавиши

enum {
    A_LOCK, A_HIDE, A_HIDETIMER, A_SOUND, A_RESYNC, A_BIGGER, A_SMALLER,
    A_FAINTER, A_STRONGER, A_FRIENDS, A_CDVIEW, A_CDSTART, A_SETTINGS, A_QUIT, A_DND, A_FRWIN, A_RAID, A_MERGE, A_COUNT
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
    {L"cdview", L"Таймер / обратный отсчёт", CA, 'C', 0, 0},
    {L"cdstart", L"Старт / стоп обратного отсчёта", CA, 'X', 0, 0},
    {L"settings", L"Настройки программы", CA, 'O', 0, 0},
    {L"quit", L"Закрыть программу", CA, 'Q', 0, 0},
    {L"dnd", L"Не беспокоить", CA, 'D', 0, 0},
    {L"frwin", L"Открыть список друзей", CA, 'U', 0, 0},
    {L"raid", L"Скрыть / показать оверлей рейда", CA, 'R', 0, 0},
    {L"merge", L"Единая панель оверлеев", 0, 0, 0, 0},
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
    L"Переключает оверлей между таймером и обратным отсчётом.\n"
    L"В группе экран переключает лидер: у остальных он сменится сам через секунду после перехода у лидера.",
    L"Запускает обратный отсчёт, повторное нажатие - останавливает.\n"
    L"В группе отсчёт запускает лидер, и у всех участников он идёт одновременно. Длительность лидер задаёт в окне группы.",
    L"Открывает окно настроек программы.",
    L"Полностью закрывает Lockstep, значок в трее тоже исчезнет.",
    L"Включает и выключает статус «Не беспокоить»: уведомления справа снизу не появляются, друзья видят статус у ника "
    L"и не могут пригласить тебя в группу. Сообщения приходят как обычно и ждут в чате.",
    L"Открывает окно со списком друзей. Если оно уже открыто - выводит его на передний план.",
    L"Прячет и показывает отдельный оверлей с теми, кто сейчас с вами в одном рейде. "
    L"Оверлей друзей и таймер остаются на месте.",
    L"Включает и выключает единую панель оверлеев: отмеченные оверлеи сливаются в один блок без зазоров, "
    L"швы помечены тонкой линией. Настройка - во вкладке «Оверлей».",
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
    L"Оформление окон программы: фон, стекло и акцент. Оверлеи в игре не меняются.";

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
    int rsMoveShow = 1; // показывать пустой оверлей "в рейде" в режиме перемещения (чтобы заранее поставить место)
    int cdSec = 10;     // секунды обратного отсчёта (соло; у лидера подставляется и в группу)
    int ovBtns = 1;     // показывать значки (таймер/отсчёт, друзья, шестерёнка) на активном оверлее
    int goColor = 0x3a9dcf;  // цвет анимации «GO» (RRGGBB)
    int timerStart = 1; // показывать секунду старта на оверлее ТАЙМЕРА (метка, предстартовая подсветка, вспышка GO); обратный отсчёт не трогает
    int ovlMax = 8;     // сколько друзей показывать в оверлее списка (1-30)
    int ovlOnline = 1;  // показывать только друзей онлайн
    int ovlAway = 1;    // показывать тех, кого нет на месте (бездействие / отошёл)
    int winter = 1;     // новогоднее оформление окон (12.12): снег, сугробы, сосульки; у обновившихся включено
    int winterOv = 1;   // новогоднее оформление оверлеев: снег и льдинки на таймере, отсчёте, друзьях
    int themeOv = 0;    // тема окон и на оверлеях (фон, рамка, подписи); свой дизайн оверлея не трогается и вернётся при выключении
    int quickPos = 0;   // быстрые позиции в меню трея
    int lang = 0;       // 0 русский, 1 English
    int splash = 1;     // заставка при запуске
    int tutDone = 0;    // обучение пройдено/пропущено
    int hintRuns = 0;   // сколько запусков подсказка уже показывалась
    int mergeDock = 0;  // совмещённое прикрепление оверлеев: мастер-переключатель (пока только настройка, склейка подключается отдельно)
    int mergeTimer = 0, mergeFriends = 0, mergeRaid = 0;  // какие оверлеи входят в совмещённую панель (таймер/друзья/кто в рейде); по умолчанию выкл
    int mergeOrder[3] = {0, 1, 2};  // порядок секций сверху вниз: 0 таймер, 1 друзья, 2 кто в рейде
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
static const Pal& palWin();
static const Pal& ovPal();  // оверлеи: PAL_DARK или с темой окон (cfg.themeOv)
static const Pal& pal() { return g_ovPal ? ovPal() : palWin(); }  // светлой темы больше нет (12.12)

static HINSTANCE g_inst;
static HWND g_hwnd, g_set, g_ovTip;

// Единая панель оверлеев (cfg.mergeDock): отмеченные склеиваются в один бесшовный блок.
// Раскладку считает mergeLayout() в overlay.inc; эти флаги читает отрисовка (paintOverlay/panelPaint).
struct MergeState {
    bool on = false;         // мастер включён и склеено >=2 видимых оверлея
    bool tIn = false, fIn = false, rIn = false;              // оверлей входит в стопку (виден при mergeDock)
    bool tRoundTop = true, tRoundBot = true, tSeamTop = false;  // таймер: скругление внешних углов + шов сверху
    bool fRoundTop = true, fRoundBot = true, fSeamTop = false;  // друзья
    bool rRoundTop = true, rRoundBot = true, rSeamTop = false;  // кто в рейде
    bool hover = false;      // курсор над любой секцией блока - подсветить весь блок
    float tBlur = 0, fBlur = 0, rBlur = 0;  // смаз при перестановке/присоединении (стиль «Размытие»), 0..1
};
static MergeState g_merge;
static bool g_mergeKick = false;  // переключили мастер единой панели - следующую раскладку проиграть анимацией (не снапом)
// Переключение мастера единой панели: короткий кадровый перелив яркости (вкл и выкл одинаково).
// Раскладку не трогает - только на миг приглушает и возвращает оверлеи, чтобы сборка/распад блока
// не читались резким скачком размера/позиции (жалоба пользователя).
static ULONGLONG g_mergeToggleT0 = 0;
static const int MERGE_TOGGLE_MS = 300;
static bool mergeToggleActive() { return g_mergeToggleT0 && GetTickCount64() - g_mergeToggleT0 < (ULONGLONG)MERGE_TOGGLE_MS; }
static float mergeToggleFade() {  // 1 -> ~0.32 в середине -> 1: провал маскирует момент переключения
    if (!g_mergeToggleT0) return 1.0f;
    ULONGLONG d = GetTickCount64() - g_mergeToggleT0;
    if (d >= (ULONGLONG)MERGE_TOGGLE_MS) return 1.0f;
    double p = (double)d / MERGE_TOGGLE_MS;
    return (float)(0.32 + 0.68 * fabs(cos(3.14159265 * p)));
}
static bool g_popMenuOpen = false;  // открыто контекстное меню (ПКМ) - оверлеи не переустанавливают topmost, чтобы не перекрыть меню
static HICON g_iconBig, g_iconSmall;
static ULONG_PTR g_gdipToken;
static Bitmap* g_logo;
static int W, H;
static RECT g_gearRect, g_frBtnRect, g_cdBtnRect;  // + кнопка «таймер / обратный отсчёт»
static bool g_cdBtnDown = false;
static bool g_cdShow = false;           // на оверлее обратный отсчёт вместо таймера
static bool g_cdInFrame = false;        // рисуется кадр для перехода (не трогать состояние)
static ULONGLONG g_cdFadeT0 = 0;        // переход таймер <-> отсчёт: начало
static bool g_cdFadeTo = false;
static int g_cdLeadSync = -2;           // лидер: какой экран (0/1) уже синхронизировали на сервер (чтобы не слать каждый кадр)
static REAL g_cdFadeK = 1;              // множитель прозрачности оверлея во время перехода
static void cdPaintBody(Graphics& g, REAL hy, ULONGLONG nowT, bool compact = false);
static void cdToggleView();
static void cdStartStop();
static bool cdFollowLeader();  // шестеренка и кнопка списка друзей на оверлее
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
static const wchar_t* appVer() {
    static wchar_t b[32]; static int st = -1;  // -1 - ещё не знаем (config.ini не прочитан), 0 - обычная, 1 - тестовая
    if (st < 0 && g_cfgPath[0]) {
        wchar_t tb[32] = {}, me[32];
        GetPrivateProfileStringW(L"update", L"tb", L"", tb, 32, g_cfgPath);
        swprintf(me, 32, L"%ls.%d", APP_VERSION + (APP_VERSION[0] == L'v'), APP_BUILD);
        st = !wcscmp(tb, me) ? 1 : 0;
        b[0] = 0;
    }
    if (!b[0] || st < 0) { if (st == 1) swprintf(b, 32, L"%ls.%d", APP_VERSION, APP_BUILD); else wcsncpy(b, APP_VERSION, 31); }
    return b;
}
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
    cfg.theme = readInt(L"overlay", L"theme2", 0);  // номер темы окон (12.12); старый ключ theme - тёмная/светлая - не читаем
    if (cfg.theme < 0 || cfg.theme > 63) cfg.theme = 0;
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
    cfg.timerStart = readInt(L"overlay", L"timerstart", 1) ? 1 : 0;
    cfg.gameOnly = readInt(L"overlay", L"gameOnly", 0) ? 1 : 0;
    cfg.compact = readInt(L"overlay", L"compact", 0) ? 1 : 0;
    cfg.rsMoveShow = readInt(L"overlay", L"rsmoveshow", 1) ? 1 : 0;
    cfg.cdSec = readInt(L"overlay", L"cd", 10);
    cfg.ovBtns = readInt(L"overlay", L"ovbtns", 1) ? 1 : 0;
    cfg.goColor = readInt(L"overlay", L"gocolor", 0x3a9dcf) & 0xFFFFFF;
    if (cfg.cdSec < 1 || cfg.cdSec > 600) cfg.cdSec = 10;
    cfg.ovlMax = readInt(L"overlay", L"ovlmax", 8);
    if (cfg.ovlMax < 1 || cfg.ovlMax > 30) cfg.ovlMax = 8;
    cfg.ovlOnline = readInt(L"overlay", L"ovlonline", 1) ? 1 : 0;
    cfg.ovlAway = readInt(L"overlay", L"ovlaway", 1) ? 1 : 0;
    cfg.winter = readInt(L"overlay", L"winter", 1) ? 1 : 0;
    cfg.winterOv = readInt(L"overlay", L"winterov", 1) ? 1 : 0;
    cfg.themeOv = readInt(L"overlay", L"themeov", 0) ? 1 : 0;
    cfg.mergeDock = readInt(L"overlay", L"mergedock", 0) ? 1 : 0;
    cfg.mergeTimer = readInt(L"overlay", L"mergetimer", 0) ? 1 : 0;
    cfg.mergeFriends = readInt(L"overlay", L"mergefriends", 0) ? 1 : 0;
    cfg.mergeRaid = readInt(L"overlay", L"mergeraid", 0) ? 1 : 0;
    {   // порядок секций совмещённой панели - строкой "0,1,2"; принимаем только перестановку {0,1,2}
        wchar_t mo[32]; GetPrivateProfileStringW(L"overlay", L"mergeorder", L"0,1,2", mo, 32, g_cfgPath);
        int a = 0, b = 1, c = 2;
        if (swscanf(mo, L"%d,%d,%d", &a, &b, &c) == 3 && a >= 0 && a < 3 && b >= 0 && b < 3 && c >= 0 && c < 3 &&
            ((1 << a) | (1 << b) | (1 << c)) == 7) { cfg.mergeOrder[0] = a; cfg.mergeOrder[1] = b; cfg.mergeOrder[2] = c; }
    }
    g_timerHidden = readInt(L"overlay", L"timerhidden", 0) != 0;  // скрытый таймер остаётся скрытым после перезапуска и обновления (12.12)
    cfg.quickPos = readInt(L"overlay", L"quickPos", 0) ? 1 : 0;
    {
        wchar_t sec[64];  // файл мог быть только что создан пустым (проверка записи) - смотрим, есть ли в нем настройки
        g_firstRun = GetPrivateProfileSectionW(L"overlay", sec, 64, g_cfgPath) == 0;
    }
    {
        int defLang = 1;  // первый запуск (окно входа): английский; дальше - язык, выбранный пользователем (решение 11.12)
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
    writeInt(L"cd", cfg.cdSec);
    writeInt(L"ovbtns", cfg.ovBtns);
    writeInt(L"mergedock", cfg.mergeDock);
    writeInt(L"mergetimer", cfg.mergeTimer);
    writeInt(L"mergefriends", cfg.mergeFriends);
    writeInt(L"mergeraid", cfg.mergeRaid);
    {   wchar_t mo[32]; swprintf(mo, 32, L"%d,%d,%d", cfg.mergeOrder[0], cfg.mergeOrder[1], cfg.mergeOrder[2]);
        WritePrivateProfileStringW(L"overlay", L"mergeorder", mo, g_cfgPath); }
    writeInt(L"gocolor", cfg.goColor);
    writeInt(L"ovlmax", cfg.ovlMax);
    writeInt(L"ovlonline", cfg.ovlOnline);
    writeInt(L"ovlaway", cfg.ovlAway);
    writeInt(L"theme2", cfg.theme);
    writeInt(L"soundSet", cfg.soundStyle);
    WritePrivateProfileStringW(L"overlay", L"soundStyle", nullptr, g_cfgPath);
    writeInt(L"volume", cfg.volume);
    writeInt(L"flashGo", cfg.flashGo);
    writeInt(L"timerstart", cfg.timerStart);
    writeInt(L"gameOnly", cfg.gameOnly);
    writeInt(L"compact", cfg.compact);
    writeInt(L"rsmoveshow", cfg.rsMoveShow);
    writeInt(L"winter", cfg.winter);
    writeInt(L"winterov", cfg.winterOv);
    writeInt(L"themeov", cfg.themeOv);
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
#ifdef TEST_BUILD
    (void)on;
    return;  // тестовая сборка не трогает автозапуск обычной версии
#endif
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

// Плавный (инерционный) скролл: цель target, к ней доезжает cur по времени (ровно при любом fps). Держит int-переменную скролла окна в синхроне.
struct SmoothScroll {
    float cur = 0, target = 0;
    float tau = 49.0f;  // плавность доезда: больше - дольше «плывёт» (49 - собранно, 320 - ультра-плавно)
    ULONGLONG t0 = 0;
    void set(float lo, float hi, float t) { target = t < lo ? lo : t > hi ? hi : t; }
    void add(float lo, float hi, float d) { set(lo, hi, target + d); }
    bool step() {  // true - ещё едет
        float dd = target - cur;
        if (fabsf(dd) < 0.5f) { cur = target; t0 = 0; return false; }
        ULONGLONG now = GetTickCount64();
        float dt = t0 ? (float)(now - t0) : 16.0f; t0 = now;
        if (dt > 80) dt = 80;
        cur += dd * (1.0f - expf(-dt / tau));
        return true;
    }
    void sync(float v) { cur = target = v; t0 = 0; }  // внешний сброс/клампинг скролла - подхватить
};
// в обработчике колеса: сдвинуть цель и завести таймер плавного доезда
static void ssKick(HWND w, SmoothScroll& ss, UINT id, float lo, float hi, float delta) { ss.add(lo, hi, delta); SetTimer(w, id, 16, nullptr); }
// в WM_TIMER: клампит цель/текущее к [lo,hi] (предел мог измениться), двигает; true - ещё едет
static bool ssTick(SmoothScroll& ss, float lo, float hi) {
    if (ss.target < lo) ss.target = lo; if (ss.target > hi) ss.target = hi;
    bool going = ss.step();
    if (ss.cur < lo) ss.cur = lo; if (ss.cur > hi) ss.cur = hi;
    return going;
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
// скругление только верхних и/или только нижних углов (для блоков название/описание в подсказке значка)
static void roundPathTB(GraphicsPath& p, REAL x, REAL y, REAL w, REAL h, REAL r, bool top, bool bot) {
    p.Reset();
    if (r * 2 > w) r = w / 2;
    if (r * 2 > h) r = h / 2;
    if (r <= 0.5f) { p.AddRectangle(RectF(x, y, w, h)); return; }
    REAL d = r * 2;
    if (top) { p.AddArc(x, y, d, d, 180, 90); p.AddArc(x + w - d, y, d, d, 270, 90); }
    else { p.AddLine(x, y, x + w, y); }
    if (bot) { p.AddArc(x + w - d, y + h - d, d, d, 0, 90); p.AddArc(x, y + h - d, d, d, 90, 90); }
    else { p.AddLine(x + w, y + h, x, y + h); }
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

// Флаги языков в окне выбора (индекс = g_lang / позиция в LANGS). Рисуются векторно, упрощённо.
static void langFlag(Graphics& g, int idx, const RectF& r) {
    REAL x = r.X, y = r.Y, w = r.Width, h = r.Height;
    auto bar = [&](REAL y0, REAL y1, Color c) { SolidBrush b(c); g.FillRectangle(&b, x, y + y0 * h, w, (y1 - y0) * h); };
    auto vbar = [&](REAL x0, REAL x1, Color c) { SolidBrush b(c); g.FillRectangle(&b, x + x0 * w, y, (x1 - x0) * w, h); };
    GraphicsPath clip; roundPath(clip, x, y, w, h, min(w, h) * 0.18f);
    GraphicsState st = g.Save();
    g.SetClip(&clip);
    const Color W(255, 255, 255, 255), K(255, 20, 20, 20);
    switch (idx) {
    case 0:  // ru
        bar(0, 1 / 3.f, W); bar(1 / 3.f, 2 / 3.f, Color(255, 0, 57, 166)); bar(2 / 3.f, 1, Color(255, 213, 43, 30)); break;
    case 1: {  // en (Union Jack, упрощённо)
        SolidBrush nb(Color(255, 1, 33, 105)); g.FillRectangle(&nb, x, y, w, h);
        Pen wx(W, h * 0.26f), rx(Color(255, 200, 16, 46), h * 0.14f);
        g.DrawLine(&wx, x, y, x + w, y + h); g.DrawLine(&wx, x + w, y, x, y + h);
        Pen wp(W, h * 0.34f), rp(Color(255, 200, 16, 46), h * 0.2f);
        g.DrawLine(&wp, x + w / 2, y, x + w / 2, y + h); g.DrawLine(&wp, x, y + h / 2, x + w, y + h / 2);
        g.DrawLine(&rp, x + w / 2, y, x + w / 2, y + h); g.DrawLine(&rp, x, y + h / 2, x + w, y + h / 2);
        break;
    }
    case 2:  // de
        bar(0, 1 / 3.f, K); bar(1 / 3.f, 2 / 3.f, Color(255, 221, 0, 0)); bar(2 / 3.f, 1, Color(255, 255, 206, 0)); break;
    case 3:  // uk
        bar(0, 0.5f, Color(255, 0, 91, 187)); bar(0.5f, 1, Color(255, 255, 213, 0)); break;
    case 4: {  // be
        bar(0, 0.66f, Color(255, 206, 23, 32)); bar(0.66f, 1, Color(255, 0, 124, 48));
        vbar(0, 0.22f, W);
        SolidBrush rb(Color(255, 206, 23, 32));
        for (int i = 0; i < 5; i++) g.FillRectangle(&rb, x + w * 0.05f + (i % 2) * w * 0.07f, y + h * 0.08f + i * h * 0.17f, w * 0.05f, h * 0.08f);
        break;
    }
    case 5:  // pl
        bar(0, 0.5f, W); bar(0.5f, 1, Color(255, 220, 20, 60)); break;
    case 6:  // es
        bar(0, 0.25f, Color(255, 170, 21, 27)); bar(0.25f, 0.75f, Color(255, 241, 191, 0)); bar(0.75f, 1, Color(255, 170, 21, 27)); break;
    case 7: {  // pt-BR
        SolidBrush gb(Color(255, 0, 155, 58)); g.FillRectangle(&gb, x, y, w, h);
        PointF rh[4] = {PointF(x + w / 2, y + h * 0.12f), PointF(x + w * 0.9f, y + h / 2), PointF(x + w / 2, y + h * 0.88f), PointF(x + w * 0.1f, y + h / 2)};
        SolidBrush yb(Color(255, 254, 223, 0)); g.FillPolygon(&yb, rh, 4);
        SolidBrush bb(Color(255, 0, 39, 118)); g.FillEllipse(&bb, x + w / 2 - h * 0.22f, y + h / 2 - h * 0.22f, h * 0.44f, h * 0.44f);
        break;
    }
    case 8:  // fr
        vbar(0, 1 / 3.f, Color(255, 0, 85, 164)); vbar(1 / 3.f, 2 / 3.f, W); vbar(2 / 3.f, 1, Color(255, 239, 65, 53)); break;
    case 9: {  // tr
        SolidBrush rb(Color(255, 227, 10, 23)); g.FillRectangle(&rb, x, y, w, h);
        SolidBrush wb(W); g.FillEllipse(&wb, x + w * 0.26f, y + h / 2 - h * 0.26f, h * 0.52f, h * 0.52f);
        g.FillEllipse(&rb, x + w * 0.33f, y + h / 2 - h * 0.21f, h * 0.42f, h * 0.42f);
        PointF star[5]; REAL cx = x + w * 0.56f, cy = y + h / 2, rr = h * 0.17f;
        for (int i = 0; i < 5; i++) { REAL a = -1.5708f + i * 2.513f; star[i] = PointF(cx + rr * cosf(a), cy + rr * sinf(a)); }
        PointF s2[5] = {star[0], star[2], star[4], star[1], star[3]};
        g.FillPolygon(&wb, s2, 5);
        break;
    }
    case 10:  // it
        vbar(0, 1 / 3.f, Color(255, 0, 146, 70)); vbar(1 / 3.f, 2 / 3.f, W); vbar(2 / 3.f, 1, Color(255, 206, 43, 55)); break;
    case 11: {  // cs
        bar(0, 0.5f, W); bar(0.5f, 1, Color(255, 215, 20, 26));
        PointF tr[3] = {PointF(x, y), PointF(x + w * 0.5f, y + h / 2), PointF(x, y + h)};
        SolidBrush bb(Color(255, 17, 69, 126)); g.FillPolygon(&bb, tr, 3);
        break;
    }
    default: { SolidBrush gb(Color(255, 60, 64, 72)); g.FillRectangle(&gb, x, y, w, h); break; }
    }
    g.Restore(st);
    strokeRound(g, Color(60, 0, 0, 0), 1.0f, RectF(x + 0.5f, y + 0.5f, w - 1, h - 1), min(w, h) * 0.18f);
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

#include "ui/style.inc"
#include "ui/winanim.inc"
#include "ui/winter.inc"
#include "ui/look.inc"
#include "ui/overlay_timer.inc"
#include "ui/nsound.inc"
#include "ui/settings_anim.inc"
#include "net/update_stats.inc"
#include "ui/settings.inc"
#include "ui/dialogs.inc"
#include "ui/feedback.inc"
#include "friends.inc"
#include "ui/tray_main.inc"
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
            swprintf(buf, 96, T(L"Загрузка обновления %ls: %ld%%"), updVerShow(g_updVer, g_updBuild), (long)g_updPct);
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
        swprintf(uv, 64, T(L"Обновление %ls загружено"), updVerShow(g_updVer, g_updBuild));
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
        REAL vw = textW(g, appVer(), &fsm) + S(20);
        RectF vr(card.GetRight() - S(22) - vw, card.GetBottom() - S(38), vw, S(22));
        fillRound(g, P.dark ? Color((BYTE)(26 * ca), 255, 255, 255) : Color((BYTE)(16 * ca), 0, 0, 0), vr, S(11));
        drawTextIn(g, appVer(), &fsm, withA(P.muted, (BYTE)(200 * ca)), vr, 1);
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
    swprintf(t, 1024, T(L"Lockstep %ls упал.\n\nКод: 0x%08lX\nМодуль: %ls + 0x%llX\nexe + 0x%llX\nШаг: %ls\n\nОтчет сохранен в %%TEMP%%\\Lockstep_crash.txt"),
             appVer(), (unsigned long)ep->ExceptionRecord->ExceptionCode, mn ? mn + 1 : mname,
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

#include "site_shots.inc"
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
        if (g_lang < 0 || g_lang >= LANG_COUNT) g_lang = 0;
        cfg.lang = g_lang;
        if (g_statsId[0] && g_statsUrl[0]) statsSend("uninstall");
        return 0;
    }
#ifdef TEST_BUILD
    // тестовая сборка: скачанный exe копируется в %LOCALAPPDATA%\Lockstep-Test\Lockstep-TEST.exe (там же его config.ini),
    // запускается оттуда, а скачанный файл удаляется - старые тестовые версии у людей не остаются
    {
        wchar_t me[MAX_PATH], la[MAX_PATH], dir[MAX_PATH], dst[MAX_PATH];
        GetModuleFileNameW(nullptr, me, MAX_PATH);
        DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", la, MAX_PATH);
        if (n && n < MAX_PATH - 40) {
            swprintf(dir, MAX_PATH, L"%ls\\Lockstep-Test", la);
            swprintf(dst, MAX_PATH, L"%ls\\Lockstep-TEST.exe", dir);
            const wchar_t* cl = GetCommandLineW();
            const wchar_t* from = wcsstr(cl, L"--del-src=\"");
            if (from) {  // запущены из копии: дождаться выхода скачанного exe и удалить его
                std::wstring src(from + 11);
                size_t q = src.find(L'"');
                if (q != std::wstring::npos) src.resize(q);
                const wchar_t* pp = wcsstr(cl, L"--ppid=");
                if (pp) {
                    if (HANDLE ph = OpenProcess(SYNCHRONIZE, FALSE, (DWORD)_wtoi(pp + 7))) { WaitForSingleObject(ph, 10000); CloseHandle(ph); }
                }
                for (int i = 0; i < 40 && !DeleteFileW(src.c_str()) && GetFileAttributesW(src.c_str()) != INVALID_FILE_ATTRIBUTES; ++i) Sleep(250);
            } else if (_wcsicmp(me, dst) != 0) {  // запущен скачанный exe: закрыть прежнюю тестовую копию, заменить ее и запустить
                CreateDirectoryW(dir, nullptr);
                STARTUPINFOW si = {sizeof(si)};
                PROCESS_INFORMATION pi;
                wchar_t kill[] = L"taskkill /IM Lockstep-TEST.exe /F";
                if (CreateProcessW(nullptr, kill, nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
                    WaitForSingleObject(pi.hProcess, 5000); CloseHandle(pi.hProcess); CloseHandle(pi.hThread);
                }
                bool ok = false;
                for (int i = 0; i < 20 && !(ok = CopyFileW(me, dst, FALSE) != 0); ++i) Sleep(250);
                if (ok) {
                    wchar_t cmd[3 * MAX_PATH];
                    swprintf(cmd, 3 * MAX_PATH, L"\"%ls\" --del-src=\"%ls\" --ppid=%lu", dst, me, GetCurrentProcessId());
                    STARTUPINFOW s2 = {sizeof(s2)};
                    if (CreateProcessW(dst, cmd, nullptr, nullptr, FALSE, 0, nullptr, dir, &s2, &pi)) {
                        CloseHandle(pi.hProcess); CloseHandle(pi.hThread);
                        return 0;
                    }
                }
                // не вышло скопировать - работаем как есть
            }
        }
    }
#endif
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
    logLine(L"запуск %ls, конфиг: %ls, закреплен=%d, тема=%d", appVer(), g_cfgPath, cfg.locked, cfg.theme);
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
    updBackground();  // и дальше - раз в 20 минут, пока программа работает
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
#ifdef SITE_SHOTS
    siteShots();
    ExitProcess(0);
#endif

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
