// =====================================================================================================
// Аккаунт, друзья и сверка рейда (тестовая версия)
// Подключается из arc_sync.cpp (перед trayAdd). Сервер - тот же, что у статистики (g_statsUrl), пути /a/...
//
// Вход: через Steam или Discord в браузере (программа не видит пароль). Сервер отдает токен, он хранится
// в config.ini, зашифрованный средствами Windows (DPAPI) - на другом ПК или у другого пользователя Windows
// его не расшифровать.
// Привязки: Steam, Discord, Telegram (через бота), Twitch, YouTube.
// Друзья: по никнейму, запросы, статусы (не в сети / в программе / в игре), "в одном рейде".
// Сверка рейда: снимок полоски в правом нижнем углу окна игры, где игра пишет ID сессии (p5004-xxxxx-xxxxx),
// распознавание по шаблонам символов, на сервер уходит только SHA-256 последних двух групп.
// Шаблоны символов программа набирает сама: когда пользователь вводит код вручную, последний снимок
// режется на символы и каждый символ запоминается (raid_glyphs.txt рядом с config.ini).
// =====================================================================================================

#include <wincrypt.h>
#include <bcrypt.h>
#include <functional>
#include <deque>
#include <mutex>
#include <map>
#include <shlwapi.h>

enum { WM_ACC_UPDATE = WM_APP + 40 };

// ---------- мини-JSON (только для ответов нашего сервера) ----------
struct JV {
    int t = 0;  // 0 null, 1 bool, 2 число, 3 строка, 4 массив, 5 объект
    double n = 0;
    std::wstring s;
    std::vector<JV> a;
    std::vector<std::pair<std::wstring, JV>> o;
    const JV& operator[](const wchar_t* k) const {
        static const JV nul;
        if (t == 5)
            for (auto& p : o)
                if (p.first == k) return p.second;
        return nul;
    }
    std::wstring str() const { return t == 3 ? s : std::wstring(); }
    int num() const { return t == 2 || t == 1 ? (int)n : 0; }
};
static void jWs(const std::wstring& j, size_t& i) {
    while (i < j.size() && (j[i] == L' ' || j[i] == L'\n' || j[i] == L'\r' || j[i] == L'\t')) ++i;
}
static bool jParse(const std::wstring& j, size_t& i, JV& v, int depth = 0) {
    if (depth > 20) return false;
    jWs(j, i);
    if (i >= j.size()) return false;
    wchar_t c = j[i];
    if (c == L'{') {
        v.t = 5;
        ++i;
        jWs(j, i);
        if (i < j.size() && j[i] == L'}') { ++i; return true; }
        for (;;) {
            JV k;
            if (!jParse(j, i, k, depth + 1) || k.t != 3) return false;
            jWs(j, i);
            if (i >= j.size() || j[i] != L':') return false;
            ++i;
            JV val;
            if (!jParse(j, i, val, depth + 1)) return false;
            v.o.emplace_back(k.s, std::move(val));
            jWs(j, i);
            if (i < j.size() && j[i] == L',') { ++i; continue; }
            if (i < j.size() && j[i] == L'}') { ++i; return true; }
            return false;
        }
    }
    if (c == L'[') {
        v.t = 4;
        ++i;
        jWs(j, i);
        if (i < j.size() && j[i] == L']') { ++i; return true; }
        for (;;) {
            JV val;
            if (!jParse(j, i, val, depth + 1)) return false;
            v.a.push_back(std::move(val));
            jWs(j, i);
            if (i < j.size() && j[i] == L',') { ++i; continue; }
            if (i < j.size() && j[i] == L']') { ++i; return true; }
            return false;
        }
    }
    if (c == L'"') {
        v.t = 3;
        for (++i; i < j.size(); ++i) {
            wchar_t ch = j[i];
            if (ch == L'"') { ++i; return true; }
            if (ch == L'\\' && i + 1 < j.size()) {
                wchar_t e = j[++i];
                if (e == L'n') v.s += L'\n';
                else if (e == L't') v.s += L' ';
                else if (e == L'r' || e == L'b' || e == L'f') {}
                else if (e == L'u' && i + 4 < j.size()) {
                    v.s += (wchar_t)wcstol(j.substr(i + 1, 4).c_str(), nullptr, 16);
                    i += 4;
                } else v.s += e;
            } else v.s += ch;
        }
        return false;
    }
    if (c == L't' && j.compare(i, 4, L"true") == 0) { v.t = 1; v.n = 1; i += 4; return true; }
    if (c == L'f' && j.compare(i, 5, L"false") == 0) { v.t = 1; v.n = 0; i += 5; return true; }
    if (c == L'n' && j.compare(i, 4, L"null") == 0) { v.t = 0; i += 4; return true; }
    if (c == L'-' || (c >= L'0' && c <= L'9')) {
        size_t s = i;
        while (i < j.size() && (j[i] == L'-' || j[i] == L'+' || j[i] == L'.' || j[i] == L'e' || j[i] == L'E' || (j[i] >= L'0' && j[i] <= L'9'))) ++i;
        v.t = 2;
        v.n = wcstod(j.substr(s, i - s).c_str(), nullptr);
        return true;
    }
    return false;
}
static bool jParseUtf8(const std::string& body, JV& v) {
    int n = MultiByteToWideChar(CP_UTF8, 0, body.data(), (int)body.size(), nullptr, 0);
    std::wstring w(n, L'\0');
    if (n) MultiByteToWideChar(CP_UTF8, 0, body.data(), (int)body.size(), &w[0], n);
    size_t i = 0;
    return jParse(w, i, v);
}
static std::string u8(const std::wstring& w) {
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0');
    if (n) WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], n, nullptr, nullptr);
    return s;
}
static std::string jEsc(const std::wstring& w) {
    std::string s = u8(w), o;
    for (char c : s) {
        if (c == '"' || c == '\\') { o += '\\'; o += c; }
        else if ((unsigned char)c >= 0x20) o += c;
    }
    return o;
}

// ---------- запросы к серверу ----------
static char g_accTok[65];  // токен сессии (64 hex), пустой - не вошли
static CRITICAL_SECTION g_accCs;
static bool g_accCsInit = false;

// method: L"GET" | L"POST"; path: L"/a/..."; возвращает HTTP-код (0 - нет связи)
static int apiCall(const wchar_t* method, const wchar_t* path, const std::string& body, std::string* out, bool auth = true) {
    if (!g_statsUrl[0]) return 0;
    std::wstring url = std::wstring(g_statsUrl) + path;
    URL_COMPONENTS uc = {};
    uc.dwStructSize = sizeof(uc);
    wchar_t host[256], upath[1024];
    uc.lpszHostName = host;
    uc.dwHostNameLength = 256;
    uc.lpszUrlPath = upath;
    uc.dwUrlPathLength = 1024;
    if (!WinHttpCrackUrl(url.c_str(), 0, 0, &uc)) return 0;
    std::wstring fullPath = upath;
    if (uc.dwExtraInfoLength) fullPath += std::wstring(uc.lpszExtraInfo, uc.dwExtraInfoLength);
    HINTERNET ses = WinHttpOpen(L"Lockstep", 4, nullptr, nullptr, 0);
    if (!ses) ses = WinHttpOpen(L"Lockstep", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, nullptr, nullptr, 0);
    if (!ses) return 0;
    WinHttpSetTimeouts(ses, 5000, 5000, 6000, 8000);
    int code = 0;
    if (HINTERNET con = WinHttpConnect(ses, host, uc.nPort, 0)) {
        if (HINTERNET req = WinHttpOpenRequest(con, method, fullPath.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                               uc.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0)) {
            std::wstring hdr = L"Content-Type: application/json\r\n";
            if (auth && g_accTok[0]) {
                wchar_t t[80];
                swprintf(t, 80, L"%hs", g_accTok);
                hdr += L"Authorization: Bearer " + std::wstring(t) + L"\r\n";
            }
            bool post = wcscmp(method, L"POST") == 0;
            if (WinHttpSendRequest(req, hdr.c_str(), (DWORD)-1, post ? (LPVOID)body.data() : nullptr, post ? (DWORD)body.size() : 0,
                                   post ? (DWORD)body.size() : 0, 0) &&
                WinHttpReceiveResponse(req, nullptr)) {
                DWORD sc = 0, sl = sizeof(sc);
                WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &sc, &sl, nullptr);
                code = (int)sc;
                if (out) {
                    char buf[8192];
                    for (;;) {
                        DWORD n = 0;
                        if (!WinHttpReadData(req, buf, sizeof(buf), &n) || !n) break;
                        out->append(buf, n);
                        if (out->size() > 256 * 1024) break;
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

// ---------- хранение токена (DPAPI) ----------
static void accSaveToken() {
    CreateDirectoryW(g_cfgDir, nullptr);
    if (!g_accTok[0]) {
        WritePrivateProfileStringW(L"account", L"tok", nullptr, g_cfgPath);
        return;
    }
    DATA_BLOB in = {(DWORD)strlen(g_accTok), (BYTE*)g_accTok}, outb = {};
    if (!CryptProtectData(&in, L"ArcSync", nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &outb)) return;
    std::wstring hx;
    wchar_t b[3];
    for (DWORD i = 0; i < outb.cbData; ++i) { swprintf(b, 3, L"%02x", outb.pbData[i]); hx += b; }
    LocalFree(outb.pbData);
    WritePrivateProfileStringW(L"account", L"tok", hx.c_str(), g_cfgPath);
}
static void accLoadToken() {
    wchar_t hx[4096] = L"";
    GetPrivateProfileStringW(L"account", L"tok", L"", hx, 4096, g_cfgPath);
    size_t n = wcslen(hx);
    g_accTok[0] = 0;
    if (n < 2 || n % 2) return;
    std::vector<BYTE> raw(n / 2);
    for (size_t i = 0; i < raw.size(); ++i) raw[i] = (BYTE)wcstol(std::wstring(hx + i * 2, 2).c_str(), nullptr, 16);
    DATA_BLOB in = {(DWORD)raw.size(), raw.data()}, outb = {};
    if (!CryptUnprotectData(&in, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &outb)) return;
    if (outb.cbData == 64) {
        memcpy(g_accTok, outb.pbData, 64);
        g_accTok[64] = 0;
        for (int i = 0; i < 64; ++i)
            if (!isxdigit((unsigned char)g_accTok[i])) { g_accTok[0] = 0; break; }
    }
    SecureZeroMemory(outb.pbData, outb.cbData);
    LocalFree(outb.pbData);
}

// ---------- состояние ----------
struct FrRow { std::wstring id, nick, extra, av, sid; int st = 0, same = 0, seen = 0, idle = 0, loc = 0, ss = 0, rt = -1, down = 0, hp = -1, ar = 0, an = 0; };  // hp 0..100 (-1 нет данных), ar - броня 0..100%, an - блоков у щита (4/7/9, 0 - брони нет)  // down - нокнут  // rt - минут в рейде  // ss - статус Steam: 2 не беспокоить, 3/4 нет на месте  // loc: 1 - Сперанца, 2 - рейд
struct AccLink { std::wstring p, name; };
static std::vector<FrRow> g_fr, g_frIn, g_frOut, g_frSug;
static std::vector<AccLink> g_accLinks;
static std::wstring g_accNick, g_accId, g_accAvatar;
static double g_accNickNext = 0;  // когда снова можно сменить ник (мс от 1970, 0 - можно сейчас)
static int g_accSteamSt = 0;  // свой статус Steam (с сервера): 1 в сети, 2 не беспокоить, 3/4 нет на месте
static volatile LONG g_accLogging = 0;   // идет вход/привязка в браузере
static volatile LONG g_accCancel = 0;
static std::wstring g_accPendingP;      // через что сейчас входим/привязываем
static wchar_t g_accMsg[260];
static bool g_accMsgBad = false;
static ULONGLONG g_accMsgAt = 0;
static ULONGLONG g_accLastHb = 0;
static bool g_accOffline = false;        // последний запрос не дошел до сервера
static HANDLE g_accEvt;                  // разбудить поток аккаунта
static std::deque<std::function<void()>> g_accJobs;
static HWND g_frWnd, g_frStrip;
static int g_frCfgStrip = 1, g_frCfgRaid = 1, g_frCfgSamples = 1;

// сверка рейда
static volatile LONG g_gameOn = 0;       // окно игры найдено
static volatile LONG g_idle = 0;         // бездействует: нет мыши/клавиатуры/геймпада больше 5 минут
static wchar_t g_raidCode[32];           // последний подтвержденный код (для показа)
static char g_raidHash[65];              // SHA-256 последних двух групп; пусто - не в рейде
static ULONGLONG g_raidStartAt = 0;      // когда появился текущий код (начало рейда, экран загрузки)
static ULONGLONG g_raidSeenAt = 0;       // когда код последний раз был виден
// компас вверху экрана есть только в рейде: в меню код висит прежний, но "играет с тобой" не показываем
static volatile LONG g_inMenu = 0;        // компас не виден >= 45 с, пока игра на переднем плане
static bool g_compassEver = false;        // компас хоть раз нашелся (иначе проверку не применяем)
static ULONGLONG g_compassMiss = 0;       // сколько мс подряд компаса нет (только пока игра на экране)
static ULONGLONG g_compLast = 0;          // когда последний раз видели компас (0 - с запуска программы ни разу)
static volatile LONG g_hp = -1, g_arF = 0, g_arN = 0;  // свое здоровье 0..100% (-1 неизвестно), броня 0..100% и блоков у щита (0 - брони нет)
static volatile LONG g_downed = 0;        // нокнут: своя полоса здоровья пустая/красная (мигает)
static volatile LONG g_polygon = 0;       // код есть, компас есть, а таймера рейда нет - Учебный полигон
static ULONGLONG g_timerLast = 0;         // когда последний раз видели таймер рейда (обратный отсчет под компасом)
static ULONGLONG g_menuSeenAt = 0;        // когда последний раз видели меню (логотип, хранилище, кнопку "Играть")
static wchar_t g_raidStatus[160];        // строка состояния сверки для окна друзей
static volatile LONG g_raidManual = 0;   // код введен вручную (держим, пока игра открыта)

static bool accLoggedIn() { return g_accTok[0] != 0; }
static void accLock() {
    if (!g_accCsInit) {  // первый вызов - еще в главном потоке, до запуска потоков
        InitializeCriticalSection(&g_accCs);
        g_accCsInit = true;
    }
    EnterCriticalSection(&g_accCs);
}
static void accUnlock() { LeaveCriticalSection(&g_accCs); }
static void accNotify() {
    if (g_hwnd) PostMessageW(g_hwnd, WM_ACC_UPDATE, 0, 0);
}
static void accSetMsg(const wchar_t* m, bool bad) {
    accLock();
    wcsncpy(g_accMsg, T(m), 259);
    g_accMsg[259] = 0;
    g_accMsgBad = bad;
    g_accMsgAt = GetTickCount64();
    accUnlock();
    accNotify();
}
static void accPush(std::function<void()> f) {
    accLock();
    g_accJobs.push_back(std::move(f));
    accUnlock();
    if (g_accEvt) SetEvent(g_accEvt);
}

static void accClearLocal() {
    g_accTok[0] = 0;
    accSaveToken();
    accLock();
    g_fr.clear(); g_frIn.clear(); g_frOut.clear(); g_frSug.clear(); g_accLinks.clear();
    g_accNick.clear(); g_accId.clear();
    accUnlock();
}

static void parseRows(const JV& arr, std::vector<FrRow>& out) {
    out.clear();
    for (auto& x : arr.a) {
        FrRow r;
        r.id = x[L"id"].str();
        r.nick = x[L"nick"].str();
        r.extra = x[L"name"].str();
        r.st = x[L"st"].num();
        r.same = x[L"same"].num();
        r.seen = x[L"seen"].num();
        r.av = x[L"av"].str();
        r.idle = x[L"idle"].num();
        r.loc = x[L"loc"].num();
        r.down = x[L"down"].num();
        r.hp = x[L"hp"].t ? (int)x[L"hp"].num() : -1;
        r.ar = x[L"ar"].num();
        r.an = x[L"an"].num();
        r.ss = x[L"ss"].num();
        r.rt = x[L"rt"].t ? (int)x[L"rt"].num() : -1;
        if (r.st && (r.ss == 3 || r.ss == 4)) r.idle = 1;  // "нет на месте" в Steam - как АФК
        r.sid = x[L"sid"].str();
        if (r.id.size() == 32) out.push_back(r);
    }
}

// ответ 401 - токен больше не действует (вышли на другом ПК, аккаунт удален)
static bool accCheckAuth(int code) {
    if (code != 401) return true;
    accClearLocal();
    accSetMsg(L"Сессия истекла - войдите снова", true);
    logLine(L"аккаунт: сервер не принял токен, выход");
    return false;
}

static void accFetchMe() {
    std::string r;
    int code = apiCall(L"GET", L"/a/me", "", &r);
    if (!accCheckAuth(code) || code != 200) return;
    JV j;
    if (!jParseUtf8(r, j)) return;
    accLock();
    g_accId = j[L"id"].str();
    g_accNick = j[L"nick"].str();
    g_accNickNext = j[L"nickNext"].t == 2 ? j[L"nickNext"].n : 0;
    g_accAvatar = j[L"av"].str();
    g_accLinks.clear();
    for (auto& x : j[L"links"].a) g_accLinks.push_back({x[L"p"].str(), x[L"name"].str()});
    accUnlock();
}

static void accHeartbeat() {
    if (!accLoggedIn()) return;
    std::string body = std::string("{\"game\":") + (g_gameOn ? "1" : "0") + ",\"idle\":" + (g_idle ? "1" : "0") + ",\"loc\":" + (!g_gameOn ? "0" : g_inMenu ? "1" : g_raidHash[0] ? (g_polygon ? "3" : "2") : "0") +
                       ",\"down\":" + (g_downed && g_gameOn && !g_inMenu ? "1" : "0") +
                       (g_gameOn && g_raidHash[0] && g_hp >= 0 ? ",\"hp\":" + std::to_string((long)g_hp) + ",\"ar\":" + std::to_string((long)g_arF) + ",\"an\":" + std::to_string((long)g_arN) : std::string()) + ",\"raid\":\"" + (g_inMenu ? "" : g_raidHash) +
                       "\",\"v\":\"" + u8(APP_VERSION + 1) + "\"}";
    std::string r;
    int code = apiCall(L"POST", L"/a/hb", body, &r);
    g_accOffline = code == 0;
    if (!accCheckAuth(code) || code != 200) return;
    JV j;
    if (!jParseUtf8(r, j)) return;
    accLock();
    std::wstring nick = j[L"nick"].str();
    if (!nick.empty()) g_accNick = nick;
    if (j[L"av"].t == 3) g_accAvatar = j[L"av"].str();
    g_accSteamSt = j[L"ss"].num();
    parseRows(j[L"friends"], g_fr);
    parseRows(j[L"inc"], g_frIn);
    parseRows(j[L"out"], g_frOut);
    accUnlock();
    g_accLastHb = GetTickCount64();
}

static void accFetchSuggest() {
    std::string r;
    int code = apiCall(L"GET", L"/a/suggest", "", &r);
    if (code != 200) return;
    JV j;
    if (!jParseUtf8(r, j)) return;
    accLock();
    parseRows(j[L"list"], g_frSug);
    accUnlock();
}

// ---------- аватарки из Steam ----------
// Скачиваются один раз, хранятся в папке avatars рядом с config.ini и в памяти (64x64).
static std::map<std::wstring, Bitmap*> g_av;  // адрес -> картинка (nullptr - не удалось, повтор по g_avRetry)
struct AvRetry { ULONGLONG at; int n; };
static std::map<std::wstring, AvRetry> g_avRetry;  // неудачные загрузки: когда пробовать снова (30 с, 2 мин, 10 мин...)
static std::vector<std::wstring> g_avExtra;         // аватарки, которые просили нарисовать вне списков друзей (поиск, профиль)

static bool avUrlOk(const std::wstring& u) {
    return u.size() < 300 && u.compare(0, 8, L"https://") == 0 &&
           (u.find(L".steamstatic.com/") != std::wstring::npos || u.find(L"steamcdn-a.akamaihd.net/") != std::wstring::npos);
}
static bool httpGetAbs(const std::wstring& url, std::string& out) {
    URL_COMPONENTS uc = {};
    uc.dwStructSize = sizeof(uc);
    wchar_t host[256], path[1024];
    uc.lpszHostName = host;
    uc.dwHostNameLength = 256;
    uc.lpszUrlPath = path;
    uc.dwUrlPathLength = 1024;
    if (!WinHttpCrackUrl(url.c_str(), 0, 0, &uc) || uc.nScheme != INTERNET_SCHEME_HTTPS) return false;
    HINTERNET ses = WinHttpOpen(L"Lockstep", 4, nullptr, nullptr, 0);
    if (!ses) ses = WinHttpOpen(L"Lockstep", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, nullptr, nullptr, 0);
    if (!ses) return false;
    WinHttpSetTimeouts(ses, 5000, 5000, 6000, 8000);
    bool ok = false;
    if (HINTERNET con = WinHttpConnect(ses, host, uc.nPort, 0)) {
        if (HINTERNET req = WinHttpOpenRequest(con, L"GET", path, nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE)) {
            if (WinHttpSendRequest(req, WINHTTP_NO_ADDITIONAL_HEADERS, 0, nullptr, 0, 0, 0) && WinHttpReceiveResponse(req, nullptr)) {
                DWORD sc = 0, sl = sizeof(sc);
                WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &sc, &sl, nullptr);
                if (sc == 200) {
                    char buf[8192];
                    for (;;) {
                        DWORD n = 0;
                        if (!WinHttpReadData(req, buf, sizeof(buf), &n) || !n) break;
                        out.append(buf, n);
                        if (out.size() > 1024 * 1024) { out.clear(); break; }
                    }
                    ok = !out.empty();
                }
            }
            WinHttpCloseHandle(req);
        }
        WinHttpCloseHandle(con);
    }
    WinHttpCloseHandle(ses);
    return ok;
}
static Bitmap* avDecode(const std::string& data) {
    IStream* s = SHCreateMemStream((const BYTE*)data.data(), (UINT)data.size());
    if (!s) return nullptr;
    Bitmap* out = nullptr;
    {
        Bitmap src(s);
        if (src.GetLastStatus() == Ok && src.GetWidth() > 0) {
            out = new Bitmap(64, 64, PixelFormat32bppPARGB);
            Graphics g(out);
            g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
            g.SetPixelOffsetMode(PixelOffsetModeHalf);
            g.DrawImage(&src, Rect(0, 0, 64, 64));
        }
    }
    s->Release();
    return out;
}
static void avPath(const std::wstring& url, wchar_t* p) {
    unsigned long long h = 1469598103934665603ULL;
    for (wchar_t c : url) h = (h ^ c) * 1099511628211ULL;
    swprintf(p, MAX_PATH, L"%ls\\avatars\\%016llx.img", g_cfgDir, h);
}
// поток аккаунта: догрузить недостающие аватарки
static void avFetchMissing() {
    std::vector<std::wstring> want;
    accLock();
    ULONGLONG now = GetTickCount64();
    auto need = [&](const std::wstring& u) {
        if (!avUrlOk(u) || std::find(want.begin(), want.end(), u) != want.end()) return;
        auto it = g_av.find(u);
        if (it != g_av.end()) {
            if (it->second) return;  // уже есть
            auto rt = g_avRetry.find(u);
            if (rt != g_avRetry.end() && (rt->second.n >= 6 || now < rt->second.at)) return;  // ждем повтора
        }
        want.push_back(u);
    };
    need(g_accAvatar);
    for (auto* v : {&g_fr, &g_frIn, &g_frOut, &g_frSug})
        for (auto& r : *v) need(r.av);
    for (auto& u : g_avExtra) need(u);
    g_avExtra.clear();
    accUnlock();
    if (want.empty()) return;
    wchar_t dir[MAX_PATH];
    swprintf(dir, MAX_PATH, L"%ls\\avatars", g_cfgDir);
    CreateDirectoryW(g_cfgDir, nullptr);
    CreateDirectoryW(dir, nullptr);
    bool any = false;
    for (auto& u : want) {
        wchar_t p[MAX_PATH];
        avPath(u, p);
        std::string data;
        if (FILE* f = _wfopen(p, L"rb")) {  // уже скачивали
            char buf[8192];
            size_t n;
            while ((n = fread(buf, 1, sizeof(buf), f)) > 0) data.append(buf, n);
            fclose(f);
        }
        Bitmap* b = data.empty() ? nullptr : avDecode(data);
        if (!b) {  // в кэше нет или файл битый - качаем заново
            if (!data.empty()) DeleteFileW(p);
            data.clear();
            if (httpGetAbs(u, data) && (b = avDecode(data)) != nullptr)
                if (FILE* f = _wfopen(p, L"wb")) { fwrite(data.data(), 1, data.size(), f); fclose(f); }
        }
        accLock();
        g_av[u] = b;
        if (b) g_avRetry.erase(u);
        else {
            static const DWORD steps[6] = {30000, 120000, 600000, 1800000, 3600000, 3600000};
            AvRetry& r = g_avRetry[u];
            r.at = GetTickCount64() + steps[min(r.n, 5)];
            ++r.n;
            logLine(L"аватарка не загрузилась (попытка %d): %ls", r.n, u.c_str());
        }
        accUnlock();
        any = any || b;
    }
    if (any) accNotify();
}
static Bitmap* avGet(const std::wstring& u) {
    accLock();
    auto it = g_av.find(u);
    Bitmap* b = it == g_av.end() ? nullptr : it->second;
    accUnlock();
    return b;
}
// аватарка в квадрате со скругленными углами; нет картинки - первая буква ника на цветном фоне
static void drawAvatar(Graphics& g, const std::wstring& url, const std::wstring& nick, const RectF& r, REAL rad) {
    GraphicsPath gp;
    REAL d = rad * 2;
    gp.AddArc(r.X, r.Y, d, d, 180, 90);
    gp.AddArc(r.GetRight() - d, r.Y, d, d, 270, 90);
    gp.AddArc(r.GetRight() - d, r.GetBottom() - d, d, d, 0, 90);
    gp.AddArc(r.X, r.GetBottom() - d, d, d, 90, 90);
    gp.CloseFigure();
    if (Bitmap* b = avGet(url)) {
        Region old;
        g.GetClip(&old);
        g.SetClip(&gp, CombineModeIntersect);
        InterpolationMode im = g.GetInterpolationMode();
        g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
        g.DrawImage(b, r);
        g.SetInterpolationMode(im);
        g.SetClip(&old);
        return;
    }
    if (avUrlOk(url)) {  // картинки еще нет - попросить поток аккаунта скачать (поиск, чужой профиль и т.п.)
        bool wake = false;
        accLock();
        if (!g_av.count(url) && std::find(g_avExtra.begin(), g_avExtra.end(), url) == g_avExtra.end() && g_avExtra.size() < 64) {
            g_avExtra.push_back(url);
            wake = true;
        }
        accUnlock();
        if (wake && g_accEvt) SetEvent(g_accEvt);
    }
    static const Color cols[6] = {Color(255, 77, 163, 255), Color(255, 61, 190, 120), Color(255, 230, 140, 40),
                                  Color(255, 170, 110, 240), Color(255, 235, 90, 110), Color(255, 40, 180, 190)};
    unsigned h = 0;
    for (wchar_t c : nick) h = h * 31 + towlower(c);
    SolidBrush sb(cols[h % 6]);
    g.FillPath(&sb, &gp);
    wchar_t l[2] = {nick.empty() ? L'?' : (wchar_t)towupper(nick[0]), 0};
    Font f(g_ffSemi, r.Height * 0.48f, g_semiStyle, UnitPixel);
    drawTextIn(g, l, &f, Color(255, 255, 255, 255), r, 1);
}
// "zzz" после ника - бездействует
static void drawZzz(Graphics& g, REAL x, REAL cy, REAL h, Color c) {
    Font f(g_ffSemi, h * 0.62f, g_semiStyle, UnitPixel), f2(g_ffSemi, h * 0.48f, g_semiStyle, UnitPixel);
    drawTextIn(g, L"z", &f2, c, RectF(x, cy - h * 0.25f, h, h * 0.6f));
    drawTextIn(g, L"z", &f2, c, RectF(x + h * 0.32f, cy - h * 0.42f, h, h * 0.6f));
    drawTextIn(g, L"z", &f, c, RectF(x + h * 0.62f, cy - h * 0.62f, h, h * 0.7f));
}

// ---------- бездействие ----------
// Мышь/клавиатура - GetLastInputInfo; геймпад Windows не учитывает, поэтому смотрим XInput отдельно.
typedef DWORD(WINAPI* XInputGetState_t)(DWORD, void*);
static ULONGLONG g_lastActive = 0;
static void idleTick() {
    ULONGLONG now = GetTickCount64();
    if (!g_lastActive) g_lastActive = now;
    LASTINPUTINFO li = {sizeof(li), 0};
    if (GetLastInputInfo(&li)) {
        ULONGLONG t = now - (DWORD)(GetTickCount() - li.dwTime);
        if (t > g_lastActive) g_lastActive = t;
    }
    static XInputGetState_t xget = nullptr;
    static bool tried = false;
    static DWORD lastPkt[4];
    if (!tried) {
        tried = true;
        HMODULE m = LoadLibraryW(L"xinput1_4.dll");
        if (!m) m = LoadLibraryW(L"xinput9_1_0.dll");
        if (m) xget = (XInputGetState_t)GetProcAddress(m, "XInputGetState");
    }
    if (xget)
        for (DWORD i = 0; i < 4; ++i) {
            struct { DWORD pkt; BYTE pad[12]; } st = {};
            if (xget(i, &st) == 0) {
                if (lastPkt[i] && st.pkt != lastPkt[i]) g_lastActive = now;
                lastPkt[i] = st.pkt;
            }
        }
    LONG idle = now - g_lastActive > 5 * 60000ULL ? 1 : 0;
    if (InterlockedExchange(&g_idle, idle) != idle) {
        logLine(L"бездействие: %ls", idle ? L"да" : L"нет");
        if (g_accEvt) SetEvent(g_accEvt);  // сразу сообщить друзьям
    }
}

// вход или привязка: открыть браузер и ждать подтверждения
static void accBrowserFlow(const std::wstring& p, bool link) {
    InterlockedExchange(&g_accCancel, 0);
    InterlockedExchange(&g_accLogging, 1);
    g_accPendingP = p;
    accNotify();
    std::string body = std::string("{\"mode\":\"") + (link ? "link" : "login") + "\",\"p\":\"" + u8(p) + "\",\"k\":\"" + jEsc(g_profNick) +
                       "\",\"d\":\"" + u8(g_deviceId) + "\",\"id\":\"" + u8(g_statsId) + "\"}";
    std::string r;
    int code = apiCall(L"POST", L"/a/auth/start", body, &r, link);
    JV j;
    jParseUtf8(r, j);
    std::wstring err = j[L"err"].str(), url = j[L"url"].str(), pc = j[L"code"].str();
    if (code == 0) err = T(L"Нет связи с сервером Lockstep");
    bool urlOk = url.compare(0, 8, L"https://") == 0 || url.compare(0, 7, L"http://") == 0;
    if (!err.empty() || !urlOk || pc.size() != 32) {
        if (err.empty()) err = T(L"Сервер не начал вход, попробуйте позже");
        InterlockedExchange(&g_accLogging, 0);
        accSetMsg(err.c_str(), true);
        return;
    }
    ShellExecuteW(nullptr, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    logLine(L"аккаунт: %ls через %ls - открыт браузер", link ? L"привязка" : L"вход", p.c_str());
    std::string pb = "{\"code\":\"" + u8(pc) + "\"}";
    ULONGLONG t0 = GetTickCount64();
    while (!g_accCancel && GetTickCount64() - t0 < 10 * 60 * 1000) {
        Sleep(2000);
        if (g_accCancel) break;
        std::string pr;
        int c2 = apiCall(L"POST", L"/a/auth/poll", pb, &pr, false);
        if (c2 != 200) continue;
        JV pj;
        if (!jParseUtf8(pr, pj)) continue;
        std::wstring st = pj[L"st"].str();
        if (st == L"wait") continue;
        if (st == L"err") {
            InterlockedExchange(&g_accLogging, 0);
            accSetMsg(pj[L"err"].str().c_str(), true);
            return;
        }
        if (st == L"ok") {
            if (!link) {
                std::wstring tk = pj[L"token"].str();
                if (tk.size() != 64) break;
                for (int i = 0; i < 64; ++i) g_accTok[i] = (char)tk[i];
                g_accTok[64] = 0;
                accSaveToken();
                logLine(L"аккаунт: вход выполнен");
            }
            accFetchMe();
            accHeartbeat();
            accFetchSuggest();
            InterlockedExchange(&g_accLogging, 0);
            if (!link) PostMessageW(g_hwnd, WM_ACC_UPDATE, 1, 0);  // 1 - сверить ник программы с ником аккаунта
            wchar_t m[160];
            if (link) swprintf(m, 160, T(L"%ls привязан"), p == L"youtube" ? L"YouTube" : p == L"twitch" ? L"Twitch" : p == L"telegram" ? L"Telegram" : p == L"discord" ? L"Discord" : L"Steam");
            else wcscpy(m, T(L"Вход выполнен"));
            accSetMsg(m, false);
            return;
        }
    }
    InterlockedExchange(&g_accLogging, 0);
    if (!g_accCancel) accSetMsg(L"Время входа истекло, попробуйте еще раз", true);
    else accNotify();
}

static void accSimple(const wchar_t* path, const std::string& body, bool refreshMe) {
    std::string r;
    int code = apiCall(L"POST", path, body, &r);
    if (!accCheckAuth(code)) return;
    JV j;
    jParseUtf8(r, j);
    std::wstring err = j[L"err"].str(), msg = j[L"msg"].str();
    if (code == 0) accSetMsg(L"Нет связи с сервером Lockstep", true);
    else if (!err.empty()) accSetMsg(err.c_str(), true);
    else if (!msg.empty()) accSetMsg(msg.c_str(), false);
    if (refreshMe) accFetchMe();
    accHeartbeat();
    if (wcsstr(path, L"/friends")) accFetchSuggest();
    accNotify();
}

static void raidWake();
static DWORD WINAPI accThread(LPVOID) {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (accLoggedIn()) {
        accFetchMe();
        accHeartbeat();
        accFetchSuggest();
        accNotify();
        PostMessageW(g_hwnd, WM_ACC_UPDATE, 1, 0);
    }
    for (;;) {
        // частота: панель друзей поверх игры видна - раз в секунду (статусы и минуты в рейде почти сразу);
        // окно друзей открыто - 10 с; просто игра запущена - 60 с; иначе - 2 мин ("в сети" на сервере - 3 минуты)
        bool strip = g_frStrip && IsWindowVisible(g_frStrip);
        DWORD wait = strip ? 1000 : g_frWnd ? 10000 : (g_gameOn ? 60000 : 120000);
        WaitForSingleObject(g_accEvt, wait);
        for (;;) {
            std::function<void()> job;
            accLock();
            if (!g_accJobs.empty()) { job = std::move(g_accJobs.front()); g_accJobs.pop_front(); }
            accUnlock();
            if (!job) break;
            job();
        }
        if (accLoggedIn() && GetTickCount64() - g_accLastHb > (strip ? 900u : 4000u)) {
            accHeartbeat();
            accNotify();
        }
        if (accLoggedIn()) avFetchMissing();
    }
    return 0;
}

// ---------- сверка рейда: поиск окна игры ----------
static BOOL CALLBACK findGameProc(HWND h, LPARAM lp) {
    if (!IsWindowVisible(h)) return TRUE;
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    if (pid == GetCurrentProcessId()) return TRUE;
    wchar_t title[128];
    if (GetWindow(h, GW_OWNER)) return TRUE;
    RECT rc;
    if (!GetWindowRect(h, &rc) || rc.right - rc.left < 400 || rc.bottom - rc.top < 300) return TRUE;
    // по процессу: PioneerGame*.exe / ArcRaiders.exe - заголовок окна у игры может быть любым
    {
        bool byProc = false;
        HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
        if (p) {
            wchar_t path[MAX_PATH];
            DWORD n = MAX_PATH;
            if (QueryFullProcessImageNameW(p, 0, path, &n)) {
                const wchar_t* f = wcsrchr(path, L'\\');
                f = f ? f + 1 : path;
                byProc = _wcsnicmp(f, L"PioneerGame", 11) == 0 || _wcsicmp(f, L"ArcRaiders.exe") == 0;
            }
            CloseHandle(p);
        }
        if (byProc) { *(HWND*)lp = h; return FALSE; }
    }
    if (!GetWindowTextW(h, title, 128)) return TRUE;
    CharUpperW(title);
    if (wcsstr(title, L"ARC RAIDERS") && !wcsstr(title, L"LOCKSTEP")) {
        wchar_t cls[64] = L"";
        GetClassNameW(h, cls, 64);
        // браузер с вкладкой про игру - не игра
        if (!wcscmp(cls, L"Chrome_WidgetWin_1") || !wcscmp(cls, L"MozillaWindowClass")) return TRUE;
        *(HWND*)lp = h;
        return FALSE;
    }
    return TRUE;
}
static HWND findGameWindow() {
    HWND h = nullptr;
    EnumWindows(findGameProc, (LPARAM)&h);
    if (!h) {
        HWND s = g_gameWndSeen;
        if (s && IsWindow(s)) h = s;
    }
    // в лог - один раз при смене окна, чтобы было видно, что нашлось
    static HWND logged = (HWND)-1;
    if (h != logged) {
        logged = h;
        wchar_t t[128] = L"";
        if (h) GetWindowTextW(h, t, 128);
        logLine(L"сверка рейда: окно игры %ls", h ? t : L"не найдено");
    }
    return h;
}

// ---------- распознавание кода ----------
// Снимок полоски внизу справа (32 бита BGRA, сверху вниз) -> строка вида "p5004-zwzfv-j8ngr" или пусто.
static const int GL_W = 10, GL_H = 14;
struct Glyph { wchar_t c; unsigned char bits[GL_W * GL_H]; bool user = false; };  // user - выучен у этого пользователя
static std::vector<Glyph> g_glyphs;
static bool g_glyphsLoaded = false;
static std::mutex g_raidMx;
static std::vector<BYTE> g_lastShot;   // последний снимок (для обучения по ручному вводу)
static int g_lastShotW = 0, g_lastShotH = 0;
static ULONGLONG g_lastShotAt = 0;

static void glyphPath(wchar_t* p) { swprintf(p, MAX_PATH, L"%ls\\raid_glyphs2.txt", g_cfgDir); }  // 2 - новый формат шаблонов
// встроенный набор шаблонов (собран по образцам из игры) - работает сразу, без обучения
static const char* GLYPHS_BUILTIN[] = {  // с экрана: 2560x1440 (все 30 символов) + 1920x1080 (частично)
    "p:00000000000000000000000000000001101000000111111100011000011001100000100110000010011000001001100001100111111100011000000001100000000110000000",
    "5:01111111000111111100010000000001000000000100000000011111100001100001000000000110000000011001100011000011111000000010000000000000000000000000",
    "0:00001100000011111100011000011001000000100100000010010000001001000000100100000010010000001001100001100011111100000011000000000000000000000000",
    "4:00000100000000110000000010000000001000000001100010000100001000110000100111111111011111111100000000100000000010000000001000000000000000000000",
    "8:00001100000001111100001100011000100000100011111110000111110000110001100010000010001000001000110001100001111100000001000000000000000000000000",
    "q:00000000000000000000000000000000001001100111111110011000011001000001100100000110010000011001100011100011111110000010011000000001100000000110",
    "2:00001000000011111000011000110001000001000000001100000000100000000100000000100000000110000001110000000111111110011111111000000000000000000000",
    "w:00000000000000000000000000000011000100011100110001010011000101001110100101001010010100101000110011100011000100001000010000000000000000000000",
    "7:01111111100111111110010000011000000001000000001100000000100000000110000000110000000011000000001000000000100000000000000000000000000000000000",
    "k:01000000000100000000010000000001000011000100011000010010000001111100000110010000011001100001000011000100000100010000011000000000000000000000",
    "g:00000000000000000000000000000000001001100111111110010000011001000001100100000110010000011001100011100011111110000010011000000011000001111000",
    "p:00000000000000000000000000000001101000000111111100011000011001100000100110000010011000001001110001100111111100011001000001100000000110000000",
    "5:01111111000111111100010000000001000000000100000000011111100001100011000000000110000000011001100011000011111000000010000000000000000000000000",
    "k:01000000000100000000010000000001000011000100011000010010000001111100000111010000011001100001000011000100000100010000011000000000000000000000",
    "p:00000000000000000000000000000001101100000111111100011000011001100000100110000010011000011001110001100111111100011001000001100000000110000000",
    "5:01111111000111111100010000000001000000000100010000011111100001100011000000000110000000011001100011000011111000000010000000000000000000000000",
    "4:00000100000000110000000011000000001000000001100010000100001000110000100111111111011111111100000000100000000010000000001000000000000000000000",
    "z:00000000000000000000000000000000111111100011111110000000110000000110000000110000000010000000010000000011111110001111111000000000000000000000",
    "w:00000000000000000000000000000011000100011100110001010011000101001110110101001010010100101000110011100011000100001000010000000000000000000000",
    "f:00000011000000111100000011000000011111000001111100000010000000001000000000100000000010000000001000000000100000000000000000000000000000000000",
    "v:00000000000000000000000000000001100000100110000110001100010000110011000001101000000111100000001110000000110000000001000000000000000000000000",
    "n:00000000000000000000000000000001001100000111111100011000011001000001100100000110010000011001000001100100000110010000011000000000000000000000",
    "c:00000000000000000000000000000000001000000111111100010000011001000000000100000000010000000001100001100011111000000010000000000000000000000000",
    "n:00000000000000000000000000000001001100000111111100011000010001000001100100000110010000011001000001100100000110010000011000000000000000000000",
    "n:00000000000000000000000000000001001100000111111100011000010001000001100100000110010000011001000001100100000110010000010000000000000000000000",
    "v:00000000000000000000000000000001100000100110000110001100010000110011000001101000000110100000001110000000110000000001000000000000000000000000",
    "c:00000000000000000000000000000000001000000111111100010000011001000000000100000000010000000001100001100011111000000000000000000000000000000000",
    "p:00000000000000000000000000000001101000000111111100011000011001100000100110000010011000001001100001100111111100011001000001100000000110000000",
    "h:01000000000100000000010000000001001100000111111100011000010001000001100100000110010000011001000001100100000110010000010000000000000000000000",
    "b:01000000000100000000010000000001001000000111111100011000011001100001100100000010011000011001100001100111111000010000000000000000000000000000",
    "l:00001000000000100000000010000000001000000000100000000010000000001000000000100000000010000000001000000000100000000000000000000000000000000000",
    "p:00000000000000000000000000000001101100000111111100011000011001100000100110000010011000001001110001100111111100011001000001100000000110000000",
    "h:01000000000100000000010000000001001100000111111100011000010001000001100100000110010000011001000001100100000110010000011000000000000000000000",
    "b:01000000000100000000010000000001001100000111111100011000011001100001100110000010011000011001100001100111111100010001000000000000000000000000",
    "5:01111111000111111100010000000001000000000100110000011111100001100011000000000110000000011001100011000011111000000010000000000000000000000000",
    "4:00001000000000100000000110000000011000000011000100001000010001100001001111111111111111111100000001000000000100000000010000000000000000000000",
    "8:00001100000001111100001100011000100000100011111110000111110000110001100110000011011000001100110001100001111100000001100000000000000000000000",
    "2:00001000000011111000011000110001000001100000001100000001100000000110000000100000000110000001110000000111111110011111111000000000000000000000",
    "8:00001000000011111000011000110001000001000111111100001111100001100011000100000110010000011001100011000011111000000010000000000000000000000000",
    "h:01000000000100000000010000000001001100000111111100011000011001000001100100000110010000011001000001100110000110010000011000000000000000000000",
    "k:01000000000100000000010000000001000011000100011000010011000001111100000111010000011001100001100011000110000100010000011000000000000000000000",
    "b:01100000000100000000011000000001001100000111111100011000011001100001100110000110011000011001110011100111111100010001000000000000000000000000",
    "l:00001000000000100000000010000000001000000000100000000010000000001100000000100000000010000000001100000000100000000000000000000000000000000000",
    "p:00000000000000000000000000000001101100000111111100011000011001100001100110000010011000011001110001100111111100011001000001100000000110000000",
    "b:01000000000100000000010000000001001100000111111100011000011001100001100110000010011000011001100001100111111100010000000000000000000000000000",
    "x:00000000000000000000000000000001100000100011001110000110100000001110000000110000000011000000010011000010000110011000001000000000000000000000",
    "r:00000000000000000000000000000000010010000001111100000110000000010000000001000000000100000000010000000001000000000100000000000000000000000000",
    "j:00000100000000011000000000000000000100000000010000000001000000000100000000010000000001000000000100000000010000000001000000000100000001110000",
    "8:00001000000011111000011000110001000001000111111100001111100001100011000100000100010000011001100011000011111000000010000000000000000000000000",
    "x:00000000000000000000000000000001100000100011001110000110100000001110000000110000000011100000010011000011000110011000001000000000000000000000",
    "j:00000100000000011000000001000000000110000000011000000001100000000110000000011000000001100000000110000000011000000001100000000100000001110000",
    "t:00000000000000100000000010000000011111000001111100000010000000001000000000100000000010000000001100000000111100000000110000000000000000000000",
    "b:01000000000100000000010000000001001100000111111100011000011001100001100110000110011000011001100001100111111100010001000000000000000000000000",
    "7:01111111100111111110010000011000000001000000001100000000100000000110000000110000000011000000001000000000100000000100000000000000000000000000",
    "p:00000000000000000000000000000001111111000111101110011100001101100000010110000001011000000101110000110111100111011111111001100000000110000000",
    "3:01111111110000001111000001111000001110000000111000000011111000000000100000000011010000001101100001100111001110001111110000000000000000000000",
    "1:00001110000001111000000001100000000110000000011000000001100000000110000000011000000001100000000110000000011000000001100000000000000000000000",
    "8:00011111000011101110011000011001100000110110000110001111111001110001100110000011011000001101100000110111001110001111110000000000000000000000",
    "l:00001100000000110000000011000000001100000000110000000011000000001100000000110000000011000000001100000000110000000011000000000000000000000000",
    "2:00011110000111001110011000011001000001100000000110000000111000000110000000111000000111000000110000000111000000011111111000000000000000000000",
    "w:00000000000000000000000000000011001100011100110001010011001101011100110101111010011100111001110011000011001100001000010000000000000000000000",
    "f:00000111000000111000000011000000011111000000111000000011000000001100000000110000000011000000001100000000110000000011000000000000000000000000",
    "q:00000000000000000000000000000000011111110011111111011000011101000000111100000011011000001101100001110011001111001111111100000000110000000011",
    "d:00000000110000000011000000001100011111110011111111011000011101000000111100000011111000001101100001110011001111001111111000000000000000000000",
    "5:11111111101110000000111000000011000000001111111000111111111000000001100000000011000000001001100001100111001110001111110000000000000000000000",
    "5:11111111101110000000110000000011000000001111111000111111111000000001100000000011000000001001100001100111001110001111110000000000000000000000",
    "c:00000000000000000000000000000000011110000011101110011000011011000000001100000000111000000001100000110011000110000111110000000000000000000000",
    "p:00000000000000000000000000000001101111000111101110011000011001100000110110000011011000001101100000110111000110011111110001100000000110000000",
    "3:01111111100000011110000001110000001110000001110000000111110000000001100000000110010000011001100001100110001100001111100000000000000000000000",
    "8:00001111000001111110001100001100110000110011000011000111111000110000110011000011011000000100110000110011100111000111111000000000000000000000",
    "8:00011110000011101110011000011001100000110110000110001111111001110001100110000011011000001101100000110111000110000111110000000000000000000000",
    "7:11111111111100000111000000011000000001000000001100000000110000000110000000011000000011000000001100000001100000000110000000000000000000000000",
    "r:00000000000000000000000000000000110111000011100000001100000000110000000011000000001100000000110000000011000000001100000000000000000000000000",
    "v:00000000000000000000000000000001100000110110000011001100011000010001100001000100000111110000001111000000111000000011100000000000000000000000",
    "x:00000000000000000000000000000001100000110110000110001110110000001110000000110000000111100000111011000011000110011000001000000000000000000000",
    "2:00011111000011101110011000001101000000110000000011000000011000000011000000011000000111000000111000000111000000011111111000000000000000000000",
    "q:00000000000000000000000000000000001111110011101111011100001101100000010110000001011000001101110000110011100111000111111100000000010000000001",
    "w:00000000000000000000000000000010001100011100110001110011100101001010010110101011011100111000110001100011000110000100011000000000000000000000",
    "d:00000000110000000011000000001100011111110011101111011000011101000000110100000011011000001101100001110011001111000111111000000000000000000000",
    "b:01100000000110000000011000000001101111000111101110011000011001100000110110000011011000001101100000110111000110011111110000000000000000000000",
    "3:00111111100011111110000000111000000110000000111000000000010000000001100000000010011000001000110001100001111100000001000000000000000000000000",
    "0:00001000000011111100011000011001000000100100000010010000001001000000100100000010010000001001100001100011111100000011000000000000000000000000",
    "1:00000110000000111000000001100000000110000000011000000001100000000110000000011000000001100000000110000000011000000000100000000000000000000000",
    "m:00000000000000000000000000000010010001101111111111110001000110000100011000010001100001000110000100011000010001100000000000000000000000000000",
    "t:00000000000000100000000010000000011111000001111100000010000000001000000000100000000010000000001000000000111100000000110000000000000000000000",
    "3:01111111110011111111000000111000000110000000111000000011111000000000110000000011011000001100110000110011111110000011110000000000000000000000",
    "3:01111111110011011110000001111000001110000000111000000011111000000000100000000011011000001001100001100011111110000111100000000000000000000000",
    "0:00011111000011111110011000001101000000110100000011010000001101000000110100000011011000001101100000110011111110000111110000000000000000000000",
    "1:00000110000001111000000000100000000010000000001000000000100000000010000000001000000000100000000010000000001000000000100000000000000000000000",
    "9:00001111000011111110011100001101100000010110000011001110011100011111110000000001001000000100110000110011111111000011110000000000000000000000",
    "r:00000000000000000000000000000000011111000001110000000110000000010000000001000000000100000000010000000001000000000100000000000000000000000000",
    "q:00000000000000000000000000000000011110110011001111011000011101100000110110000011011000001101100001110011111111000111101100000000110000000011",
    "t:00000000000000100000000111000000111111000001110000000010000000001000000000100000000010000000001100000000111000000001110000000000000000000000",
    "7:01111111110111111111000000011000000001100000001100000000110000000110000000011000000011000000001100000001100000000110000000000000000000000000",
    "f:00000111000000111000000011000000111111000001110000000011000000001100000000110000000011000000001100000000110000000011000000000000000000000000",
    "2:00011110000011111110011000011000000000110000000110000000111000000110000000111000000111000000110000000111110010011111111000000000000000000000",
    "j:00000011000000001100000000000000000011000000001100000000110000000011000000001100000000110000000011000000001100000000110000000111000001111000",
    "s:00000000000000000000000000000000011111000011001110011000001000111000000000111100000000011001100000100011111110000111110000000000000000000000",
    "3:01111111110011111111000000111000000110000000111000000011111000000000110000000011011000001101100001100011111110000111100000000000000000000000",
    "3:01111111100011111110000001111000001110000001110000000011111000000001100000000010010000011001100001100011111100000111100000000000000000000000",
    "2:00011110000111111100111000011000000001100000000110000000110000000110000000110000001110000001100000000111111110111111111000000000000000000000",
    "8:00011110000011111110011000011001100000100011000110001111111001100001100110000011011000001101100001100011111110000111100000000000000000000000",
    "l:00000100000000010000000001000000000100000000010000000001000000000100000000010000000001000000000100000000010000000001000000000000000000000000",
    "d:00000000110000000011000000001100011110110011101111011100001101100000110110000011011000001100110000110011111111000011101000000000000000000000",
    "k:01100000000110000000011000000001100001100110001100011011100001111110000111001000011000110001100001100110000110011000001000000000000000000000",
    "x:00000000000000000000000000000001100000110011000110001111110000001110000000111000000111110000110001000011000110011000001000000000000000000000",
    "7:01111111110111111111000000001100000001100000000110000000111000000011000000001000000001100000001100000000110000000011000000000000000000000000",
    "m:00000000000000000000000000000011111001111111111011110011000110001100011000110001100011000110001100011000110001100001000000000000000000000000",
    "n:00000000000000000000000000000001101111000111001110011000011001100000110110000011011000001101100000110110000011011000001000000000000000000000",
    "q:00000000000000000000000000000000011110110011100111011100001101100000110110000011011000001100110000110011111111000011101100000000010000000001",
    "4:00000100000000110000000111000000011000000011000000011100011001100001100110000111111111111100000001100000000110000000011000000000000000000000",
    "6:00011111000011111110011100001101100000000110000000011111111001110000110110000001011000001100110000110011111110000011110000000000000000000000",
    "p:00000000000000000000000000000000110111000011101110001100001000110000100011000010001100001000110000100011101110001101110000110000000011000000",
    "5:00111111100011000000001000000000100000000011111100001100010000100001100000000010000000001000110001100001101100000011100000000000000000000000",
    "0:00001111000001100110001100001000110000100011000010001100001000110000100011000010001100001000110000100001100110000011110000000000000000000000",
    "0:00001110000001100110001100001000110000100011000010001100001000110000100011000010001100001000110000100001100110000011110000000000000000000000",
    "4:00001100000000100000000110000000010000000011001100001000110011100011001111111110000000110000000011000000001100000000110000000000000000000000",
    "8:00001110000001101100001100011000110001100001000100000111110000010001000011000110001000001000110001100001101100000011100000000000000000000000",
    "q:00000000000000000000000000000000001110100001101110001100011000110000100010000010001100001000110001100001101110000011101000000000100000000010",
    "2:00001110000001101100001100011000100001100000000110000000110000000010000000011000000011000000011000000011000000001111111000000000000000000000",
    "8:00001110000001101100001100011000110001100001000100000111110000010011000011000110001000011000110001100001101100000011100000000000000000000000",
    "w:00000000000000000000000000000010000100011000110001110011100101001010010100101011010100101001110011100011000110001100011000000000000000000000",
    "l:00001100000000110000000011000000001100000000110000000011000000001100000000110000000011000000001100000000110000000011000000000000000000000000",
    "r:00000000000000000000000000000000011011000001110000000110000000011000000001100000000110000000011000000001100000000110000000000000000000000000",
    "d:00000000100000000010000000001000001110100001101110001100011000110000100010000010001100001000110001100001101110000011101000000000000000000000",
};
// шаблоны по шрифту игры (Barlow), отрисованные в нескольких размерах/толщинах -
// для символов, которых еще нет среди снятых с экрана. Формат: символ + 35 hex-цифр (140 бит), подряд.
static const char* GLYPHS_FONT =
    "00C0FC619024090240902409863F0000000000E07C318822088220882208C61F0100000000E07C3198360D8360D8360CC61F0100000000E07E71D8360D8360D8360DC73B87C0000000E0CE60D8360D8360D8360CCE1F0000000000E0EE6098360D8360D8360D823B87800000"
    "00E0FC619826098260982609C61F0100000000E0FC7198360D8360D8360DCE1F0100000000E0FC7398360D8360D8360DC63F87C0000000E0FC739866198661986619CE3F0000000000E0FC7398761D8761D8761DCE3F0300000000E0FE60D8360D8360D8360DFE1F00000000"
    "00E0FE70D8360D8360D8370CEE1F0000000000E0FE7198360D8360D8360DC61F0380000000E0FE71DC370DC370DC370DCE1F8380000000E1FE61D8360D8360D8361DDE1F0000000000F07E31DC370DC370DC370CC71F8180000000F0EE20D8360D8360D8320CCE0F00000000"
    "00F0EE30D8360D8360D8360CC33B83C0000000F0FE70D81605816058160CC33F83C0000000F0FE70D8360D8360D8360DC33B87C0000000F0FE70DC370DC370DC370CFE1F0000000000F0FE70DC370DC370DC370DFF1F8100000000F0FE71D8360D8360D8360DC73F83C00000"
    "01C0DC61906419064190641986330780000001C0FC6190641906419064198E3E0200000001E0C66090340D0340D0360D82338780000001E0C6E0B03C0F03C0F03C0F03C0F83E08FE01E0CC61902409024090240986330780000001E0CE609024090240902409027387800000"
    "01E0CE6190340D0340D03409863B8780000001E0CEE0B02C0B02C0B02C0B02C0B02E18FC01E0EC61982609826098260986330780000001E0EEE0B03C0F03C0F03C0F03C0F03E18FC01E0FC61902C0F03C0F03C0F03C0D02618FC01E0FC6198360D8360D8360D863B87800000"
    "01E0FC619866198661986619863F0300000001E0FC6390641906419064198E3F0700000001E0FC719826098260982609C63F0300000001E0FE6090340D0340D0340D83618FC0000001E0FE6190340D0340D0360D863F8780000001E0FE61B83E0F83E0F83E0D837F87800000"
    "01E0FE71D8360D8360D8360DC73F8780000001E0FEE1B83C0F03C0F03C0F03C0F83E18FE01E0FEF1F83E0F83E0F83E0F83E0F83F1CFE01E1CC41902409024090240902738780000001E1DE6098360D8360D83609CE1E0000000001E1DE619024090240902619CE1E00000000"
    "01E1FCE1B07C1F07C1F07C19867F0780000001E1FE619864090240986619DE1E0000000001E1FE61B03C0F03C0F03C0F03C0F03618FC01E1FE61D8761D8761D8761DFE1F0000000001E1FE71D8360D8360D8360DFE1F0000000001F0C660D81605816058160C833983800000"
    "01F0E660D816058160581604C33B83C0000001F0E660D8360D8360D8360C833B87C0000001F0FE60D8360D8360D8360DCE1F0000000001F0FE7198360D8360D8360DC73B87C0000001F1CE6190340D0340D0340D863F8780000001F1FEF1B83E0F83E0F83E1DC67F87C00000"
    "03C19CC320681A0681A0681A04F70F00000003E19CC1306C1B06C1B06C1B06F70F00000003E1FCE3B06C1B06C1B06C1B06FF8F80000003E1FEE3B07C1F07C1F07E1D8E7F8F8000001000380A0080200802008020080200000000104038160180601806018060180601000000"
    "1060380200802008020080200802008000001060380E01806018060180601806000000001060781E008020080200802008020080000010607C1F01C0701C0701C0701C07008000002080F863104030180C020181C07F8000000020C0F8631040301806020180C07F80000000"
    "20C0FC619860300806020080C07F8000000020C0FC619860380C06020180C07F8FE0000020C0FC739860381C06020181C07F8000000020E0EC619020180C06030180C0701FE0000020E0FC619820180C06030080C0301FE0000020E0FC719860380C06030180C07FC0000000"
    "20E0FC739860380C06030180E07FCFE0000020E0FE608830080E030181C0C03FCFE0000020E0FE719830180E070300C0E07FDFE0000020E0FE71D8300C0E070381C0C07FDFE0000020E0FE71D870181E06030181FE7FC000000020E1FE609860181C0E030181C07FC0000000"
    "20E1FE619860181C0E030181FE7FC000000020E1FE71DC70181E0E038181FE7FC000000020F0FE70D8300C0E030181C0C07FDFE0000021C0DC619060180C0603018080601FE0000021C0F863104030180C020181C07F9FC0000021C0FC619060300806020180C0601FE00000"
    "21C0FC619860180C06020080C0701FE0000021C0FC639860301806020180C07F9FE0000021C0FC739860380C06020180C07F9FE0000021C1DC419060100C0403038180601FE0000021E0FC619020180C06030180C07F9FE0000021E0FC619860180E060303C1C07FDFE00000"
    "21E0FC739860381C0E030181C07FDFE0000021E0FC739C60381C07030181E07FDFE0000021E0FE719830180E060381C0C07FDFE0000021E1FC619060181C06030381C07F9FE0000021E1FCE19060181C0E030381C0FFDFE0000021E1FE619060301C0C060381FE7F80000000"
    "21E1FE619860301C0C030181C07FC000000021E1FE619860301C0C030181FE7FC000000021E1FE719870181E060383C1C07FDFE0000021E1FE71D860381E0E070181FE7FC000000021F0FE71D8301C0E070381C0E07FDFE0000023E1FCE3B860181E0E0303C1C0FFFFE00000"
    "3000FE038180E00C01802208C61F0100000033F8FE038180E00C01802208C61B0380000033FCFE030180E00E0098360CCE1F0000000033FCFF0381C0E03E00C0360CC63F8380000037F00C070301C07C0100641904330700000037F1FC070301C018030064198C7707800000"
    "37F1FC070301C07C0180641984770780000037F9FE070380E03E01987619FE1F0000000037F9FE070381E01C03806619CE3E0200000037F9FE078380E03C01806619C63F87C0000037F9FE078381E03C03806619DE3F0300000037FCFF038180E03E00C0360CC23F83C00000"
    "37FDFF0381C0E03E00C0370CC73F87C000004000100C0201804031B86C1BFF018060180640002008060110C4611FE03004010000000040002008060310CC631FE0300C03004000004000300802019044311FF018040100000000400030080601804031184413FF0180401004"
    "4020180403008060108C220B87FFC02008024020180C020180C2209877F80200802000004020180C020180C2209FF7F80200802000004040100C0201804031886E1B86FFC06018064040100C020180403198661BFF01806018064040100C060100C6619867F8060180400000"
    "4040100C060100C6619FE7F806018060000040403008020110C4611FF03804010040000040403008020110C4611FF7F804010040000040403008020110C6319FF7FC06018060000040403008020198C6219FF01806018000000040403008060100C4611867F8040100400000"
    "4040300806030084613FEFF80401004000004040300C020190C6319FF0180601804000004040300C02019846319FF3FC0601806000004040300C02019866319FF0180601806000004040300C020198E6719FF0180601800000004040300C060180C07198641BFF0180601806"
    "40403018060301C6619FE7F80601804000004040301C060301C661BFF7F80601806000004060100C060100C2209867F80200802000004060100C060180C6219FF7F80601802000004060301C060100C6619FF7F806018060000040802008060310C4611FE7F8040100400000"
    "408020180C02018CC33FCFF80C0300C00000408060180C07318CE33FE0300C030000000040C02008060310CC631FE7F80C0300C0000040C02008060311CC631FE0300C030000000040C02018060311CCE33FFFFC0C0300C0000040C02018060330CC639FF0380C0300000000"
    "40C02018060331CCFFBFF0380C030040000040C020180E0311CCE33FF0300C030000000040C020180E0331CEE3BFF0380E038000000040C03008060110C4611FF01004010000000040C03008060318C6739FF03806018000000040C03008060330CC631FE0380C0300400000"
    "40C03008060398C6719FF7FC06018060000040C03008060398C67F9FF03806018040000040C03008060398CE7F9FF0380E038060000040C03008060399C6619FF01806018000000040C03018060300C061184C13FFFFC040100440C03018060310C661BFFFFC060180600000"
    "40C03018060311C661BFF01806018000000040C03018060338CE7FBFF0380E038040000040C030180C030184C13FFFF804010040000040C030180C03018EE3BFFFF80E038040000040C030180E0319CE63BFF0380E038000000040C060180C0733CCE33FF0300C0300000000"
    "40C060380C07018CC33FFFF80C0300C0000040C070180C0301CEE3BFFFF80E0380E0000040E0301C060381C661BFFFF80601806000005000FE200802E0EC31802008C61F010000005000FE20080360EE30802008C61F010000005001FC601806E1CC61806019CE1E00000000"
    "5003FCC0300C0300FF3060180200B06E10FC5003FEC0300C0300FFB820080200B82218FC5003FEE0380E0380FFB8200C0300F833187C53F0FE200802E0EE31802008C61F0100000053F0FE200803F0FE31802208C61F0380000053F1FC601806E1FC61806019CE3F03000000"
    "53F8FE200802E0EC31802008C63B0380000053F9FE60180601FE20C0320CC23B8380000053F9FE60180601FE60C0300C8330C7E0000053F9FE601806E1FE00803208CE1E0000000053F9FE701C07F1FE7180721CCE1F0100000053FBFEE0380E0380FFB8300C0300F83318FE"
    "53FDFF701C0701FE30C0330CC71F83C0000057F10040100401FC4100641904770700000057F18040100401FC4180241986330780000057F18040100401FC6180200902738780000057F1FC40100401FC4180641986370780000057F1FC40100401FC63806019067787800000"
    "57F1FC401004C1FC6180601986370780000057F1FC401005E1FC01806619DC1E0000000057F1FC601806E1FC6180200986330780000057F1FC601806E1FC61806019863F0780000057F1FC601806E1FE01806619DE1E0000000057F1FC601807E1DC610060198C3E03000000"
    "57F1FC601807E1FC61806619CE3F0000000057F1FC601807E1FC63006439DC3E0200000057F1FC601807E1FC638064198C3E0300000057F1FC601807E1FC63806619DE3E0300000057F1FE40100401FE418066198E3F0780000057F1FE601806E1FC738060198E3F07800000"
    "57F1FE601807E1FC73806619CE3F0300000057F98060180601FE2080260886330380000057F9FC60180601FE41802609863B0780000057F9FC601806E1FE01802618CE1E0000000057F9FE60180601FC71802009823B8780000057F9FE60180601FE20C0360CC23F87C00000"
    "57F9FE60180601FE60802608863B8780000057F9FE60180601FE6080360D863F8780000057F9FE60180601FE60C0360CC63F8380000057F9FE60180601FE61806619863F0780000057F9FE60180641FE61C0361DC63F8780000057F9FE60180661FE7180300DC63F87C00000"
    "57F9FE601806E1FC73806019C63F87C0000057F9FE601806E1FE20C0360CCE1F0000000057F9FE601806E1FE21C0361CFE1F0000000057F9FE601806E1FE61806619DE1F0000000057F9FE601807F1FE71806219CE1F0100000057F9FE701C07E1FE61C0771CFE1F00000000"
    "57F9FE701C07F1FE71806619CE3F0300000057F9FE701C07F1FE7180731CCE1F0380000057F9FF60180661FE60C0370DC73F87C0000057FDFF701C0761FE70C0370CC73F83C000005FF380C0300C0300FE384C180200B06E18FC5FF3FCC0300C03FCF380601B067F87800000"
    "5FF3FCC0300C83F8E700E03B0CFF0F0000005FFB80E0380E0380FF3C62080200B82218FC5FFBFEE0380E0380FF3CEE180600B86E18FC5FFBFEE0380E0380FFB820080300F82E18FC5FFBFEE0380E0380FFB8600C03C0F82E18FC5FFBFEE0380E0380FFBC6E0C0300F83318FE"
    "60E0EC21B82E0380FF3C6E0B82E0B82218FC60E0EC318802E0FC31882208C61B0380000060E0FC61982601FC71982609823B8780000060E0FC719806E1FC7198360CC63B83C0000060E0FC739806E1FE71986618CE1F0100000060E0FC739867F1FE7198761DCE1F01000000"
    "60E0FCE1B82C0300FF386E0B02E0B82218FC61C0FC73986641FC73986619C63F07C0000061E0FC739C67F1FE739C771DCE1F0380000061E0FCE1B82E0B80FFB86E0B83E0F82218FC61E0FCE1B86E0B80FFB86E0F83E0F82F18FC61E0FE61980601FE6198360D863F87800000"
    "61E0FE619826E1FE6098360CCE1F0000000061E0FEF1B86E0380FF3CEE1F83E0F83F18FE61E1FE619866E1FE61986619FE1F0000000061F0FE71980661FE71D8361DC63F87C0000063C1FCE330EC83F8E7B06C1B0EFF0F0000007001FE4180C0201804030080200800000000"
    "7003FEC08060100C03018040100C020180607003FFC0C02008060300C02018040100C02073F9FF6180603018060300C030080000000073FDFF208060180C03018060300C0200000073FDFF60C02018060300C060100C0300000073FDFF618060380C06018040300802000000"
    "73FFFFE0C03018060300C02018060300C02077F1FE4180C070180403008020180000000077F9060180C02008060100C020180400000077F986408060100C0601804030080600000077F9FE0100C020180C03008020180000000077F9FE0180E030180E0300C0201800000000"
    "77F9FE4100C060180403008020080400000077F9FE4180403008060300C020080000000077F9FE418040300C060180C030080600000077F9FE4180403018060100C020180400000077F9FE4180C030180603008020080400000077F9FE4180E0701C0E0300C0601800000000"
    "77F9FE4380C07018060300C020180000000077F9FE6180E03018060300C030080400000077F9FE6380C070180E0300C060180400000077F9FF6180603008060100C030080200000077FDFE0180E0301C060180C020080000000077FDFF21C0E0301C060380C0300800000000"
    "77FDFF418060100C060180E0300C0600000077FDFF418060300C060180C030180600000077FDFF4180E0301C060380C030180000000077FDFF618060301C060380C030080600000077FDFF618060381C060180E0301C0600000077FDFF61C060180E0301C0E0300C07000000"
    "7FFBFE8100C02018060300C06018040000007FFBFEC180E0301C060300C03018060000007FFF8300806018040300C02018040100C0207FFFFFE0C03018060380C03018060180C0307FFFFFE0C03018060380C06018060300C03080C07C318863307833186619CE1E00000000"
    "80C0DC61906610DC6110641986330780000080C0FC6318677078731866198C3E0300000080C0FC739863787C73986619CE3F0100000080C0FC73986738FC77986619863F87C0000080C0FC73986738FC779866198E7F0F80000080C0FC73986770F873986619CE3F00000000"
    "80C0FE61986338FC61986619DE1F0000000080C1FC61986730FC61986619DE3E0000000080E06C318823187C33882208C63B8380000080E06C318823383C31882208C61F0100000080E06C31882338783398260986330780000080E06C318C21183C318C2308C61F01000000"
    "80E07C318863387833886208C61F0100000080E07C318863387C33886618C61F0300000080E07C318C23387C33882208C61F0380000080E07C338C63787C33986618CE1F0100000080E07E308823087C3088360CC23B83C0000080E07E318C73F87C319C370CCE1F01800000"
    "80E07E338C73F87C339C771CCE1F8380000080E0DE21986330FC21986618CE1E0000000080E0EC21B82E08823F8C6E0B82E0B82218FC80E0EE308C63987E31982208CE1F0000000080E0FC319863387C33986609863B0780000080E0FC339C63F87C7398761DCE1F01000000"
    "80E0FC61986338787398661986330780000080E0FC719863387873986619CE3F0300000080E0FC739867F8FC73986619CE3F0300000080E0FC739C63F87C739C771DCE1F0380000080E0FE21B82E0F823F8C6E0B83E0F82E18FC80E0FE308C63B8FE3198360CCE1F00000000"
    "80E0FE318C33187E3198360CC73F8380000080E0FE31CC33987E31DC330CFE1F0000000080E0FE31CC7398FE319C370CEE1F0000000080E0FE71986318FC3198360DC63F8380000080E0FE71DC73B8FE31DC771DFE1F0100000080E1FE61986338FC71986619FE1F00000000"
    "80F07E318833187E3098360CC33F87C0000080F07E31CC331C7E30CC370CC73F83C0000080F0FE31CC739CFE31DC370CFF1F8100000080F0FE719C3318FE31D8360CC73F83C0000080F0FE71DC331CFE31DC370CC73F87C0000081C0DC61104610D841106419047307000000"
    "81C0DCE1304C1384360D8C1306C1B06C13FC81C0F87318C770F873186619DE3E0200000081C0FC61106610F87F106C1906770780000081E0DE61986330FC61986619CE1E0000000081E0FC61986610FC6190641986370780000081E0FC63986618FC61986619863F07800000"
    "81E0FC63986638FC7F986E19867F8780000081E0FC71986718FC61986619C63F8780000081E0FC73986718FC7198761DC63F8780000081E0FCE3B86E1B863F0FCE1B86C1B86E18FC81E0FE619C6338FC21986619DE1E0000000081E0FE71987318FE7198360DC63F87800000"
    "81E0FEE1B83E0F863F8C6E0B83E0F83E18FC81E1FE719C6738FC7198661DFE3F0000000081F0FE71987718FE7198761DC73F87C0000090C0FC73986618CE3F806218CE1F0100000090E07E30C83E0F8330C7F0EC0320C8330C7E90E0EC21B82E0B82208C61E80200882208FE"
    "90E0FE30DC330CFF1FC0330CFF1F8000000090F0FE30C83E0F83F0CFF0EC0320CC330C7E91C0FC739866198E7F806019867F0F80000091C0FCE1306C0B02E18FE1C802C0B06E18FC91C1F843304C1B067F80601904770F00000091E0FC61986619863F806019863307800000"
    "91E0FC73986619CE3F806619CE3F0300000091E0FCE1B86E0B86E18EE3F80200B86F18FE91E0FE6198360DC71FC0360CC63F87C0000091E0FE7198761DFF3FC0761DC63F87C0000091E1FE61986619FE1F806619DE1E0000000093C1F8E330EC3B0EFF80E03B0EFF0F000000"
    "b00080200803F8C230882308C63F01000000b00300C0300C03FCE1B02C0B02C0B86E1BFCb00380E0380E03FCF1B83E0F83E0F82F1BFCb20080200803F8C620882208C63B0B800000b20080200B03F8C631882308C63F09800000b20180601FC719C660D83609CE6E00000000"
    "b201C0701F87F9C671DC371DCE7F09800000b301C0701FC7F9C770DC370DFE7F00000000b40100401007F18441906419867717800000b40100401107F1864090240986619FC00000b40100401307F18441902409067317800000b40100401307F18641902419847317800000"
    "b40100401387F18641906419867717800000b40100401F87318E61986619DC7E00000000b40180601807F1866198661986731B800000b40180601807F18E619866198E7F1F800000b40180601A07F184619866198C7E13000000b40180601A07F18C61986619DC7E00000000"
    "b40180601B87F18660982609867313800000b40180601B87F18660982619867F17800000b40180601B87F18661982609827F93800000b60180601807F18660982609867B1B800000b60180601807F1CE61986619C67F1F800000b60180601B07F18661986619867F1F800000"
    "b60180601B07F9C661986619CE7F01000000b60180601B07F9C671987719CE7F09000000b60180601B87F18660983609867B1B800000b60180601B87F1C661982619C67F1B800000b60180601B87F1CE61D87619C67F1B800000b60180601B87F9C660D83609867F9B800000"
    "b60180601BC7F9C660D8361DC67F9BC00000b60180601BC7F9C760D8370DC77F9BC00000b60180601FC7398660982619CE6E00000000b60180601FC7F9C661D87619DE7F00000000b60180601FC7F9CE61986619FE7F00000000b701C0701F87F9C771DC771DCE7F09800000"
    "bC0300C0300CC3FCE1B82C0B02C0B82E1BFCbC0300C0370FF38CC3B06C1B0EFF37000000bE0380E0380E63FEF1F83E0F83E0F83F1BFEbE0380E0380EE3FEF1B87E0F83E0F86F1BFEc0000000000000FCE1B00C0300C0302E18FCc00000000000607E30C80E03802008130C7E"
    "c00000000000607E30F80E0380E008130C7Ec00000000000E0FE31F83E0380E038331CFEc00000000001C0FCE1B02C0300C0300E18FCc00000000003F18660100601863F00000000c00000000003F88220080200C61F01000000c00000000003F88260180601863B83800000"
    "c00000000003F9C660980601C63F87C00000c00000000007F10640100401843707800000c00000000103F8C360180600C21B83C00000c00000000203F18660180601CE3F00000000c00000000303F88260180200C61F01000000c00000000303F8C660180600C61F03800000"
    "c00000000303F98660180601CE1F01000000c00000000307F98661180601DE3F03000000c00000000381F8C360180600C31B83C00000c00000000383F18640100601823303800000c00000000383F18660180609863B87800000c00000000383F9C760180608C73F83800000"
    "c000000003C1F8C360180608C33F83C00000c00000000703F18640100401863307800000c00000000703F186C1B00C01007787800000c00000000787F38EC1B00C0306FF87800000c000000007C318C260180208CE0F00000000c000000007C3198260180608CE1F00000000"
    "c000000007C3F9C660180608FE1F00000000c000000007C3F9C760180609C73F87C00000c000000007C3F9C76018070DFE1F00000000d0000200802008FEE1B02C0B02C0B86E18FEd00002008023F88621882218C61F80000000d00802008020C8FE21B82C0B02C0B82E18FE"
    "d00802008020C8FEF1B82C0B02E0B86E18FEd00802008021C8FEF1B86E1B82E1B86F18FEd00802008023F88660982609863B87A00000d00802008723F9C661982619C63F87200000d008020087A3F98660982619863F87A00000d008020087A3F98661982609827B87A00000"
    "d008020087E339C661986618DE1E80000000d0080300C7F3FDC761D8761CFF1FC0000000d00806018063F98661986619863387200000d00806018263F8C661986218C61F83200000d00806018263F8C661986618CE1F80000000d008060187E3398661986619CE1F80000000"
    "d0080701C373FCC771D8771CCF1FC3200000d0080701C7F3FDC761D8761DC73FC7A00000d00C0300C3B1FCC360D8360CC33BC3A00000d00C0300C3B3FCC760D8360CC73FC3A00000d00C0701C7F3FDC761D8771DFF1FC0000000d01006018763F98641906419863387000000"
    "d0100E038FE7FB8EC3B0EC3B0EFF8F400000d01806018063F9C661986619C63F87E00000d0180701CFF3FDCF61D8761DFF1FC0000000d01C0701C373FDC771DC771DCF1FC3200000f0001C0C0200C0FC08020080200802008020f0001C0C0301F02008020080200800000000"
    "f00038080201E02008020080200800000000f0101C0C03C1F0300C0300C0300C00000000f0101C0C07C3F0300C0300C0300C03000000f02038080781E02008020080200800000000f0301C0C0301F0300C0300C0300C01000000f030380C0FC0C02008020080200802000000"
    "f0303C0C07C0C0300C0300C0300C00000000f0303C0C07C1F02008020080200800000000f0303E0C0FC3F8300C0300C0300C03000000f0381E0E07E3F8300C0300C0300C03000000f06038080F81802008020080200802000000f0603C080783F02008020080200802000000"
    "f07038080201F02008020080200802000000f07038080FC3E02008020080200802000000f07038180FC3E06018060180601806000000f0703C0807C0802008020080200800000000f0703C0C0303F02008020080200800000000f0703C0C07C1F0300C0300C0300C00000000"
    "f0703C1C0FC3F0701C0701C0701C02000000f0F03C0C0F83F02008020080200802000000g00000000003F88220882208C61F8020183Cg00000000003F88660982609C63B8320183Cg00000000003F9864190641986378760107Cg00000000003F98661906619CE3F80603038"
    "g00000000203F8C661986618CE1F8060383Cg00000000207F98661986619CE3F8060307Cg00000000207F98E61986619DE3F80E03078g00000000223F88660982208C61F8060183Cg00000000247F986419064198E3F82603078g00000000263F98661986619CE3F8260303C"
    "g00000000267F98661986619DE3F8060387Cg00000000323B98260982608823B8320183Cg00000000323F8C660982608C61F8160183Cg00000000323F98640902609863F8320183Cg00000000323FCC770DC330CCF1FC070383Eg00000000323FDC771D8771DCF1FC060383C"
    "g00000000323FDC771DC771DFF1FC360383Cg00000000333FCC771DC771CEF1FC170383Eg00000000367F98E61986619DE3F82E0387Cg000000003A3FDC760D8360C873FC3A0183Cg000000003B1FCC360D8360CC31FC3B0083Eg000000003B1FCC770DC370CE71FC3B01C3E"
    "g000000003B3FDC360D8360CC33FC3B0183Eg000000003F3FCE770DC370CE73FC3B01C3Eg00000000723F98641906419863F8760107Cg00000000723F98660982609863F8720183Cg00000000723F9C660982619C63F8360187Cg00000000763F986619066198E3F8760387C"
    "g000000007A3F98660982609863F87E0187Cg000000007A3FDC761D8761DC73FC760187Cg000000007B3FDC760D8360CC73FC330183Eg000000007B3FDC760D8360DC73FC3F0187Eg000000007E3198660982608DE1E8060383Cg000000007E3398660986618FE1F8060383C"
    "g000000007E3BDC760D8370CFF1EC070383Cg000000007E3F9C661986619FE1F8060387Cg000000007E3FDC760D8361DFF1FC060383Cg000000007E3FDC761D8761DFF1FC060787Cg000000007E3FDC770DC370CFF1FC070383Cg000000007F3FDC761D8761DCF3FC7F0387E"
    "g00000000FE7398641906619DE1D80603078h00080200803F08621886218862180000000h00080200803F88620882208822080000000h20080200903F8C621886218862188200000h20080200983B88220882208822088200000h200C0300D03F8C6318C6318C63180000000"
    "h20180601B07F18661986619866188000000h20180601B87F9C660D8360D8360C8200000h201C0701F87F9C6719C6719C67188200000h301C0701FC7F9C771DC771DC771C0000000h40180601807F18461986619866198600000h40180601FC7318661986619866180000000"
    "h60180601B07F18E6398E6398E6390400000h60180601B87F18661986619866198600000h60180601BC7F9C760D8360D8360D8200000h60180601BC7F9CE61986619866198600000h60180601FC7F18E61986619866180000000h701C0701F87F9C671DC771DC771C8600000"
    "j02018000080200802008020080200802078j02018020000200802008020080200806038j06018000000401004010040100401004030j06018000000601806018060180601806030j06018000180601806018060180601806078j06018000180E0380E0380E0380E0380E070"
    "j06018060000601806018060180601806078j06018060180601806018060180601806030j0601C0601806018060180601806018060F8j0603806018060180601806018060180E078j0701C0001C0701C0701C0701C0701C06078j0C038000100C0300C0300C0300C0300C070"
    "j0C038000180E0380E0380E0380E0380C070k0008020080270903E0C8330862080000000k0008020080270B03C0C82208C2180000000k000C0300C0330D83E0E8330C63080000000k000C0300C2338D83E0EC330C63080200000k2008020080270983E0E83308C2188200000"
    "k2008020080270B03C0D82208C2188200000k2008020082210982E0E8310862088200000k2008020084270B03E0D83308E2188200000k2008020086230B82E0C8230862088200000k200802008E260B83E0CC230862080000000k200C0300C4370F03E0E8330C63188200000"
    "k2018060186631B87E1C8631866188200000k201806018C661B07E1D8631866180000000k201C0701C6739FC7E1EC739C670C8200000k300C0300C2378D83E0EC330C6308C200000k301C0701CE771D87E1DC731C671C0000000k4010040104421387C1D86610C4110600000"
    "k401004010C471387C1D86710C4110600000k401004011C4E1707C1D84610C4180000000k4018060180671B07C1D06618C6118600000k401806018C661B07C1D86218C6180000000k6018060180671B07C1D86618C6180000000k6018060180671B07C1F87619C6318600000"
    "k6018060180671B07E1D87318C6180000000k6018060180671B87C1F87618C6198600000k6018060184671B07C1D86618C6398600000k6018060184671B07E1F87718E6188200000k6018060186631B87E1D8731866198200000k601806018C661B87C1F86718E6180000000"
    "k601806018E661B07E1DC6318E6180000000k601806018E671B87C1D86318E6180000000k601C0701C6771F87E1F8771CE7198600000k701C0701C7739FC7E1EC739C671DC200000k701C0701CE771F87E1FC731CE71C0000000l00020080200802008020080200800000000"
    "l000300C0300C0300C0300C0300C00000000l04010040100401004010040100401000000l040380E0380E0380E0380E0380E01000000l0C0300C0300C0300C0300C0300C03000000l0E0380E0380E0380E0380E0380E03800000m0000000000FFE318C6318C6318C40000000"
    "m0000000000FFF11C4711C4711C460000000m0000000000FFF31CC711C4711C461100000m0000000046FFF11C4711C4711C440000000m00000001E6FFF19C4711C4711C451000000m0000000244FFE318C6318C6318C60000000m0000000246FEE3184611846118461000000"
    "m00000002C6FFF318C6318C6318C61000000m000000036EFFF33CCF33CCF33CCE1000000m00000003E7FFF39CC731CC731CC71000000m00000003EECC711C4711C4711C440000000m00000003EEFFF33CCF33CCF33CCE2300000n00000000003F08621886218862180000000"
    "n00000000003F88620882208822088200000n00000000003F8C220882208822080000000n00000000003F8C2308C2308C23080000000n00000000007F18E63986619866198600000n00000000207F18661986619866180400000n00000000307F9C661986619866180000000"
    "n00000000903F8C2308C2308C23088200000n00000000983B88220882208822088200000n00000000B07F18661986619866188000000n00000000B87F9C660D8360D8360C8200000n00000000B87F9C661986619866188600000n00000000FC318C620882208822080000000"
    "n00000001307F18E6398E6398E6390400000n00000001387F18640902409024090200000n00000001387F18660982609826090200000n00000001387F18661986619866190200000n00000001B87F9C660982609826098200000n00000001B87F9C6719C6719C67198600000"
    "n00000001BC7F9C661D8761D8761D8200000n00000001BC7F9C760D8360D8360D8200000n00000001F87F18E61986619866180000000n00000001FC7398661986619866180000000n00000001FC7F9C671DC771DC771C0000000p0000000000003FCE1B02C0B02C0B86E1BFC"
    "p00000000003F08621882218C63F09020080p00000000003F88620882208C63B0B820080p00000000003F8C620882208C63F09020080p00000000007F184419064198E7717840100p00000000007F18461986619CC7E18060180p00000000007F1866098260986731B860180"
    "p00000000007F1866198661986731F860180p00000000007F18E619866198E7F1F860180p00000000007F9C66198361DC67F9FC60180p0000000000CC3DCE1304C1B06C1B06E13FCp0000000000CC3FCE1B82C0B02E0B86E1BFCp0000000000CE3FCE3B86E1B06E1B86E3BFC"
    "p00000000207F18661986619CE7E1B060180p00000000207F98661982609C67B1B860180p00000000307F1C661986619CE7F19060180p00000000B03F8C630882308C63F09820080p00000000B07F9C671987719CE7F19060180p00000000B87F9C660D8360DC27B9BC60180"
    "p00000000B87F9C671DC371DCE7F1D8701C0p00000000BC7F9C770DC370DC77F9FC701C0p00000001107F1C66098360D82619FC60180p00000001207F18C61986619CC7E1B060180p00000001307718441906419847717040100p00000001307F18640902419847317840100"
    "p00000001307F18640902609867313840100p00000001307F18641906419867717840100p00000001307F18661986619867F1F860180p00000001307F18E61986619DE7F1B060180p00000001387F1866098260982739B860180p00000001387F18E619066198E7F13840100"
    "p0000000170FF38CC1B06C1B06F7378C0300p00000001787F18641906619867F17840100p0000000178FF38EE1B86E1B86FFBF8E0380p00000001B07F9C661986619DE7F1B060180p00000001B87F18660983609867B1B860180p00000001B87F1C660D83609867F9B860180"
    "p00000001B87F1C661982619C67F1B860180p00000001B87F1C661D87619CE7F1B860180p00000001B87F9C660D8361DC67F9B860180p00000001BC7F9C660D8370DC77F9BC60180p00000001F87318641906619DC7E10040100p00000001F87318661986619DE7E18060180"
    "p00000001FC719C660D83609CE6E18060180p00000001FC7398660982619CE6E18060180p00000001FC7F1CE61986619FE7F18060180p00000001FC7F9C661D87619DE7F18060180p00000001FC7F9C770DC370DFE7F1C0701C0p00000001FC7F9E770DC370DE77F9FC701C0"
    "q00000000003F88660982609C63B87A00802q00000000003F88661986618CE1F80601806q00000000003F8C620882208C61F81200802q00000000003F98661986619863387601806q00000000003F9C661986619C63F87E01806q00000000203F98661986619CE3F83601806"
    "q00000000203F9C661986619CE1F80601806q00000000207F98E61986619DE3F82601806q00000000323B98660982608863B83A00802q00000000323F8C630882308C61F83200802q00000000323F98640902609863387200802q00000000323FCC771D8771CCF1FC3701C06"
    "q00000000323FCC771DC331CCF1FC1300C03q00000000323FDC771DC771DCF1FC3701C07q00000000363F9C661986619CE3F83601806q00000000367F98E61986619DE3F83601806q000000003A3FD8760D8360C873BC7B00C02q000000003B1FCC730DC370CE71FC3B00C03"
    "q000000003B3FCC760D8370CC73FC3B00C03q00000000723F98660982609863B87A00802q00000000763F98E619066198E3F87601806q00000000763F98E61986619DE3D80601806q000000007A3FDC760D8360CC73FC7B00C02q000000007B3FDC760D8361DC73FC7B00C03"
    "q000000007E3398660982618CE1E80200802q000000007E3398661986618DE1F80200802q000000007E3398661986619CE1F80601806q000000007E3F9C661986619DE1F80601806q000000007E3FCC730DC330CFF1FC0300C03q000000007E3FDC761D8761DFF1FC0701C06"
    "r00000000000005C18040100401004010040r00000000001F06010040100401000000000r00000000001F06018060180601800000000r00000000003F0E0300C0300C0300C000000r000000004C1F06010040100401004000000r000000004C1F06018060180601804000000"
    "r00000000583F0E0380E0380E03804000000r000000005C1804010040100401000000000r00000000983E0C030080200802008000000r00000000CC3F0E0300C0300C0300C000000r00000000DC3E0E0300C0300C03000000000r00000000FC3F0E0380E0380E03800000000"
    "s00000000003F18470038031863307800000s00000000003F8C21C01C018C61F00000000s00000000003F8C63807C078C63B87C00000s00000000203F9867C03C039CE3F01000000s00000000307F9C67C07C079CE3F03000000s00000000383F8C23C03C018C61F81800000"
    "s00000000703718630078039863F07000000s00000000783F18630078439863F07800000s00000000787F18E700F8079867F07800000s000000007C3B8C63807E019CE1F00000000s000000007C3F9C63807C038C33F87C00000s000000007C3F9C63C07E01DFE1F00000000"
    "s000000007C3F9C73C07C07DC73F87C00000s00000000FC631863803C019CE1E00000000s00000000FC731863807C219DE1E00000000t00000080201C0FC0802008020080200C03Ct00000080201E02008020080200C01800000t00000080301F02008020080300F00000000"
    "t00000080781F02008020080200C01C00000t000000807C1F02008020080300F00C00000t00000080FC1C02008020080200E01800000t000200807C0802008020080300F00000000t00020080FC3F02008020080300E01C00000t000200C07C1F0300C0300C0300F00800000"
    "t000200C0FC3F0300C0300C0300F01C00000t000201C0FC3F0701C0701C0700F01C00000t000300C0FC1F0300C0300C03C0F00000000v000000000000382E18C43304C120780E030v0000000000308461902C0A0380C00000000v0000000000318C4130680A0380C00000000"
    "v0000000000318C61106C0A0380C01000000v00000000006188C330581E0700C02000000v0000000000718C63386C1F0780E03000000v0000000000718C63B86C1B0380E01000000v0000000000718CC330781E0380C00000000v0000000000718CE3B06C1E0380C00000000"
    "v0000000082318C61306C0E0380C01000000v0000000082718CE3B07C1E0380C01000000v0000000100638CC330781E0700C00000000v000000010260986310CC1B0780E03000000v0000000102618863104C120680E03000000v0000000102618C63304C1E0380C03000000"
    "v000000010261984230C8160700C03000000v00000001064118C220C8360701C02000000v0000000106618CC330581E0780C03000000v00000001066198E330CC1E0780C03000000v0000000182619C6330CC1E0780C03000000v000000018320CC6118641B0380E01800000"
    "v0000000183618C63306C1F0380E03000000v000000018361DC6338EC1F0780E03000000v000000018370CC63186C1F0380E01800000v000000018371CC63986E1F03C0E03800000v0000000186618CC330581E0300C00000000v0000000186618CE3307C1E0380C00000000"
    "v0000000186619CE330CC1F0780E03000000v00000001866318C360D81C0700800000000v0000000186719CE330FC1E0780C00000000v0000000186738CC330781E0780C00000000v0000000186738CE3707C1E0780C01000000v00000001C631CC61B86C0F0380E00000000"
    "w000000000000331CC5396ACAA3B8C631044w00000000008C7394A54B72CCE3180000000w0000000000CC5314E9EA338CC3100000000w0000000000CC5314ECAA3B8C63100000000w0000000000CC5314ED6A728CE3108400000w0000000000CC5394A5AB3B8C63184000000"
    "w0000000000CC5396ACAB298C63100000000w0000000000CC7314EDEB7A8CE3100400000w0000000000CC7396EDAF3B8CE3180000000w0000000000CCD334EDFE738CE3100000000w0000000000CCD335E95E778CC3300000000w0000000000CCD3B6E9EA7A8CE338C400000"
    "w0000000000CCF73DCD5E579CE7308C00000w0000000011CE5B96ACAF2B8C63180000000w0000000111CC53B6EDFF7B8EE3180400000w0000000111CCD337EDFE7B8CE3300000000w0000000201CC5396ECAA3B8CE3100000000w0000000201CC7396EDAB3A8CE318C400000"
    "w00000002108C7394A56B728CA3384400000w00000002114CD3B6E9EA7B8CE3380000000w00000002118C7315AD4A728CC3308400000w00000002118C7394A56B728CE3300400000w00000002118C7395ADEB728CE3380400000w0000000211C65394A5A9328CE1180400000"
    "w0000000211C65396A4A92AC461180400000w0000000211C67396A5EB3A8CE3180400000w0000000211CC739CA5EB72CCE3180400000w0000000211CE7396A5EB7A8CE3380600000w0000000220CC7334E9EA338CE3100000000w0000000221CC731CEDEB7B8CE3104400000"
    "w0000000221CC7335EDEA7B8CE3100400000w0000000221CC7336EDFE738CC3300400000w0000000221CC73BFEDFB7B8CE3100400000w00000002314C5335EDEA738CC3100000000w0000000231CC5396EDEB3B8CE3100000000w0000000231CC53B5EDEB738CE3100000000"
    "w0000000231CC7335EDFA739CE3100000000w0000000231CC7394EDEA338C63100000000w0000000231CC73B5EDFF7B8CE3180000000w0000000231CCF3B5EDFE779CE3300000000w0000000231CE7B96EDEF3BCCE3184000000w00000003114EDBB6EDAA3B8CE3380000000"
    "w00000003116E5B96BCAF3BCE63984200000w0000000311CC7396A5EB398C63100000000w0000000311CCD337EDFE7F8CE3308400000w0000000311CCD3B7EDFA7B8CE3380000000w0000000311CCD735E9FE779CE3308000000w0000000311CE5B96ECAF3B8E63184000000"
    "w0000000318E719C7FCF73DC6318C4300000w0000000319C65396A4A93BCCE1184600000w00000003314C5BB6ECAB3B8E63104400000w0000000331CC53B6EDAA3B8CC3104400000w0000000331CC5B96ACAB3B8E63184400000w0000000331CC5BB6ECAF3B8E63984400000"
    "w0000000331CC7396ADEF3B8C63100000000w0000000331CCF336EDFE7F8CC3304400000w0000000331CCF3B7EDFE7F8CE330C400000w0000000331CE7BB6EDEF7BCEE3184400000w0000000331EE5BB6EDAF3B8EE3984400000w0000000333CCD337FDFE7F8CC3308C00000"
    "x00000000003182C0E0380A06E3080000000x0000000000338680C0300C0CC2180000000x00000000003386C0E0300E0EE3180000000x00000000007186C0F0380E07C399C200000x0000000000738480E0300C05C3118600000x0000000000738581C0200C0D82118600000"
    "x00000000007387C1E0301E0DC7180000000x0000000002338780E0300E0CC2180200000x00000000823387C0E0380E0EE3188200000x0000000102218CC0E0301E0C42190200000x0000000102738581E0300C0DC6318600000x0000000106730781C0301C0DC6110600000"
    "x00000001822186C0E0301F0442198200000x0000000182338780E0300E0DC3198200000x0000000182618EC1E0301E0CC6198200000x00000001827387C1E0301E0DC7198200000x0000000183318EC0E0381F0C43198200000x000000018331C6E0E0381F06631D8200000"
    "x000000018331CFE0F0381F0E631D8200000x0000000183618FC1E0381F0CC7198200000x00000001837387C0E0380E0FE7198200000x0000000186330780C0301E0CE6180000000x0000000186330F80C0701E1CC6180000000x0000000187718FE1E0381F0CE7198200000"
    "x00000001C63187C0E0381F0CE71C0000000z0000000000000FE038080603008040300FEz00000000003F01804020080C03F00000000z00000000003F80806020080C03F80000000z00000000003F80806020080C0701FE00000z00000000003F80C0603008060300FE00000"
    "z00000000003F80C06030180E03F80000000z00000000003F81C06020180C07F80000000z00000000007F80C06030080C07F9FE00000z00000000FC3F80C06020080C03F8FC00000z00000000FC3F80C06020080C0701FE00000z00000000FC3F81806020180C07F0FC00000"
    "z00000000FC7F81C06020181C07F8FC00000z00000000FE0180C06030180C0701FE00000z00000000FE0181C0C030180C07F80000000z00000000FE0301C0C020181C07F80000000z00000000FE0381C0C030180FE7F80000000z00000000FE3F80C0603008060300FE00000"
    "z00000000FE3F80C06030080C03F9FE00000z00000000FE3F80C06030180E07F8FE00000z00000000FE3F80E060181C0C03F8FE00000z00000000FE3F80E060301C0C07F9FE00000z00000000FE3FC0E030181C060301FE00000z00000000FE7F81C0E030181E07F9FE00000"
    "z00000000FE7FC0E070381C0C07FCFE00000z00000001FC030080E020180C0601FC00000z00000001FE0301C0C060181FC7F80000000z00000001FE3F81C06030380C07F1FE00000z00000001FE7F80E06030381C07F9FE00000z00000001FE7F81C0C030381807F1FE00000"
    "z00000001FE7F81C0C070181FC7F80000000z00000003FFDFF07C3A1C8E0201FC7F00000";
static bool glyphParse(const char* line, Glyph& g) {
    if (strlen(line) < 2 + GL_W * GL_H || line[1] != ':') return false;
    g.c = (wchar_t)(unsigned char)line[0];
    for (int i = 0; i < GL_W * GL_H; ++i) g.bits[i] = line[2 + i] == '1';
    return true;
}
static void glyphsLoad() {
    g_glyphsLoaded = true;
    g_glyphs.clear();
    for (auto l : GLYPHS_BUILTIN) {
        Glyph g;
        if (glyphParse(l, g)) g_glyphs.push_back(g);
    }
    // запасные шаблоны по шрифту: снятые с экрана стоят первыми и при равенстве выигрывают
    for (const char* q = GLYPHS_FONT; q[0] && strlen(q) >= 36; q += 36) {
        Glyph g;
        g.c = (wchar_t)(unsigned char)q[0];
        for (int i = 0; i < GL_W * GL_H; ++i) {
            char hc = q[1 + i / 4];
            int v = hc <= '9' ? hc - '0' : hc - 'A' + 10;
            g.bits[i] = (v >> (3 - i % 4)) & 1;
        }
        g_glyphs.push_back(g);
    }
    wchar_t p[MAX_PATH];
    glyphPath(p);
    FILE* f = _wfopen(p, L"rt");
    if (!f) return;
    char line[512];
    while (fgets(line, sizeof(line), f)) {
        Glyph g;
        if (!glyphParse(line, g)) continue;
        g.user = true;
        bool dup = false;
        for (auto& e : g_glyphs) dup = dup || (e.c == g.c && !memcmp(e.bits, g.bits, sizeof(g.bits)));
        if (!dup) g_glyphs.push_back(g);
    }
    fclose(f);
}
static void glyphsSave() {
    wchar_t p[MAX_PATH];
    glyphPath(p);
    FILE* f = _wfopen(p, L"wt");
    if (!f) return;
    for (auto& g : g_glyphs) {
        if (!g.user) continue;  // встроенные шаблоны не дублируем в файл
        fputc((char)g.c, f);
        fputc(':', f);
        for (int i = 0; i < GL_W * GL_H; ++i) fputc(g.bits[i] ? '1' : '0', f);
        fputc('\n', f);
    }
    fclose(f);
}

// пиксель "чернил": светлый и почти серый (белый текст кода)
// порог яркости "чернил": сначала строгий (яркий фон не путается с текстом),
// если код не нашелся - мягкий (мелкий текст при низком разрешении тусклее)
static thread_local int t_inkMin = 190;
static inline bool inkPx(const BYTE* p) {
    int b = p[0], g = p[1], r = p[2];
    int mx = max(r, max(g, b)), mn = min(r, min(g, b));
    return mn >= t_inkMin && mx - mn <= 45;  // белый текст; яркий песок/небо сюда почти не попадают
}

struct Seg { int x0, x1, id = -1; };
// метки связных областей строки (символ = своя область; так "r" и хвост "j" под ней не слипаются)
static thread_local std::vector<int> t_lab;
static thread_local int t_labW = 0;
// найти строку текста и символы в ней; true - нашли
static bool segmentText(const BYTE* px, int w, int h, int& y0, int& y1, std::vector<Seg>& segs, bool trim = false) {
    std::vector<int> rowInk(h, 0);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) rowInk[y] += inkPx(px + (y * w + x) * 4);
    // полоса строк с "чернилами", ближайшая к низу, высотой 6-60 px
    int best0 = -1, best1 = -1;
    for (int y = h - 1; y >= 0;) {
        if (rowInk[y] < 2) { --y; continue; }
        int e = y;
        while (y >= 0 && rowInk[y] >= 1) --y;
        int s = y + 1;
        int hh = e - s + 1;
        if (hh >= 6 && hh <= 60) { best0 = s; best1 = e; break; }
    }
    if (best0 < 0) return false;
    // trim: над кодом бывает значок (метка/микрофон) - он вплотную к строке и раздувает ее вверх.
    // Срезаем сверху строки, где "чернил" мало (меньше 1/5 самой плотной строки): у текста верхняя строка - верх цифр, она плотная
    if (trim) {
        int peak = 0;
        for (int y = best0; y <= best1; ++y) peak = max(peak, rowInk[y]);
        while (best0 < best1 && rowInk[best0] * 5 < peak) ++best0;
        if (best1 - best0 + 1 < 6) return false;
    }
    y0 = best0;
    y1 = best1;
    int bh = y1 - y0 + 1;
    // связные области (8 соседей) внутри строки
    t_lab.assign((size_t)w * h, -1);
    t_labW = w;
    std::vector<Seg> comps;
    std::vector<int> stk;
    for (int y = y0; y <= y1; ++y)
        for (int x = 0; x < w; ++x) {
            if (t_lab[(size_t)y * w + x] >= 0 || !inkPx(px + (y * w + x) * 4)) continue;
            int id = (int)comps.size();
            Seg c{x, x, id};
            stk.assign(1, y * w + x);
            t_lab[(size_t)y * w + x] = id;
            while (!stk.empty()) {
                int q = stk.back();
                stk.pop_back();
                int qx = q % w, qy = q / w;
                c.x0 = min(c.x0, qx);
                c.x1 = max(c.x1, qx);
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx) {
                        int nx = qx + dx, ny = qy + dy;
                        if (nx < 0 || nx >= w || ny < y0 || ny > y1) continue;
                        size_t k = (size_t)ny * w + nx;
                        if (t_lab[k] >= 0 || !inkPx(px + k * 4)) continue;
                        t_lab[k] = id;
                        stk.push_back((int)k);
                    }
            }
            comps.push_back(c);
        }
    if (comps.empty()) return false;
    std::sort(comps.begin(), comps.end(), [](const Seg& a, const Seg& b) { return a.x0 < b.x0; });
    // точка над i/j и прочие куски, почти целиком лежащие над/под другим - одна буква
    segs.clear();
    for (auto& c : comps) {
        if (!segs.empty()) {
            Seg& l = segs.back();
            int ov = min(l.x1, c.x1) - max(l.x0, c.x0) + 1;
            int nw = min(l.x1 - l.x0, c.x1 - c.x0) + 1;
            if (ov * 2 >= nw) {
                for (auto& v : t_lab) if (v == c.id) v = l.id;
                l.x0 = min(l.x0, c.x0);
                l.x1 = max(l.x1, c.x1);
                continue;
            }
        }
        segs.push_back(c);
    }
    // берем правый кластер: символы, идущие подряд с промежутками не больше ~0.6 высоты строки.
    // Если справа маленький кластер (остатки значка) - берем ближайший слева, где символов хватает на код
    int maxGap = max(3, bh * 6 / 10);
    {
        int last = (int)segs.size() - 1, pick0 = -1, pick1 = -1;
        int r1 = last;
        while (r1 >= 0) {
            int r0 = r1;
            while (r0 > 0 && segs[r0].x0 - segs[r0 - 1].x1 - 1 <= maxGap) --r0;
            if (pick0 < 0) { pick0 = r0; pick1 = r1; }  // по умолчанию - самый правый, как раньше
            if (r1 - r0 + 1 >= 12) { pick0 = r0; pick1 = r1; break; }
            r1 = r0 - 1;
        }
        segs = std::vector<Seg>(segs.begin() + pick0, segs.begin() + pick1 + 1);
    }
    // слипшиеся символы (шире ~0.9 высоты) делим пополам
    std::vector<Seg> out;
    for (auto& s : segs) {
        int sw = s.x1 - s.x0 + 1;
        if (sw > bh * 9 / 10 && sw < bh * 2) {
            int m = s.x0 + sw / 2;
            out.push_back({s.x0, m - 1, s.id});
            out.push_back({m, s.x1, s.id});
        } else out.push_back(s);
    }
    segs = out;
    return segs.size() >= 5;
}
static void glyphBits(const BYTE* px, int w, int y0, int y1, const Seg& s, unsigned char* bits) {
    // символ кладем в рамку постоянной ширины (~0.6 высоты строки) по центру: узкие l/i/1 не растягиваются
    int gh = y1 - y0 + 1, sw = s.x1 - s.x0 + 1;
    int gw = max(sw, gh * 6 / 10);
    int bx = s.x0 - (gw - sw) / 2;
    for (int gy = 0; gy < GL_H; ++gy)
        for (int gx = 0; gx < GL_W; ++gx) {
            int xa = bx + gx * gw / GL_W, xb = bx + (gx + 1) * gw / GL_W;
            int ya = y0 + gy * gh / GL_H, yb = y0 + (gy + 1) * gh / GL_H;
            if (xb <= xa) xb = xa + 1;
            if (yb <= ya) yb = ya + 1;
            int ink = 0, tot = 0;
            for (int y = ya; y < yb; ++y)
                for (int x = xa; x < xb; ++x) {
                    ++tot;
                    if (x >= s.x0 && x <= s.x1 && (s.id < 0 || t_lab[(size_t)y * w + x] == s.id))  // только точки этой буквы
                        ink += inkPx(px + (y * w + x) * 4);
                }
            bits[gy * GL_W + gx] = ink * 100 >= tot * 35;
        }
}
// узкий низкий символ посередине строки - дефис
static bool isDash(const BYTE* px, int w, int y0, int y1, const Seg& s) {
    int top = y1, bot = y0;
    for (int y = y0; y <= y1; ++y)
        for (int x = s.x0; x <= s.x1; ++x)
            if (inkPx(px + (y * w + x) * 4) && (s.id < 0 || t_lab[(size_t)y * w + x] == s.id)) { top = min(top, y); bot = max(bot, y); }
    int bh = y1 - y0 + 1, gh = bot - top + 1;
    int mid = (top + bot) / 2;
    return gh * 4 <= bh && mid > y0 + bh / 4 && mid < y1 - bh / 6;
}
static std::wstring ocrCode1(const BYTE* px, int w, int h, bool trim);
static std::wstring ocrCode(const BYTE* px, int w, int h) {
    for (bool trim : {false, true})  // сначала как раньше; не вышло - со срезом значка над кодом
        for (int thr : {190, 140}) {
            t_inkMin = thr;
            std::wstring c = ocrCode1(px, w, h, trim);
            if (!c.empty()) { t_inkMin = 190; return c; }
        }
    t_inkMin = 190;
    return L"";
}
static std::wstring ocrCode1(const BYTE* px, int w, int h, bool trim) {
    int y0, y1;
    std::vector<Seg> segs;
    if (!segmentText(px, w, h, y0, y1, segs, trim)) return L"";
    std::wstring s;
    for (auto& sg : segs) {
        if (isDash(px, w, y0, y1, sg)) { s += L'-'; continue; }
        if (g_glyphs.empty()) return L"";
        unsigned char b[GL_W * GL_H];
        glyphBits(px, w, y0, y1, sg, b);
        int best = INT_MAX;
        wchar_t bc = 0;
        for (auto& g : g_glyphs) {
            int d = 0;
            for (int i = 0; i < GL_W * GL_H; ++i) d += g.bits[i] != b[i];
            if (d < best) { best = d; bc = g.c; }
        }
        if (best > GL_W * GL_H * 8 / 100) return L"";  // не уверены - этот кадр пропускаем, прочитаем следующий
        s += bc;
    }
    // дефис по краям - это кусок значка рядом с кодом, не часть кода
    while (!s.empty() && s.back() == L'-') s.pop_back();
    while (!s.empty() && s[0] == L'-') s.erase(0, 1);
    // формат: 5-5-5, первая группа - версия игры (p + цифры)
    if (s.size() != 17 || s[5] != L'-' || s[11] != L'-') return L"";
    for (int i = 0; i < 17; ++i)
        if (i != 5 && i != 11 && !((s[i] >= L'a' && s[i] <= L'z') || (s[i] >= L'0' && s[i] <= L'9'))) return L"";
    // в кодах игры нет гласных и y (проверено по ~85 рейдам) - такой код считаем ошибкой чтения
    if (s.find_first_of(L"aeiouy") != std::wstring::npos) return L"";
    return s;
}
// обучение: снимок + код, который пользователь видит сам
static int learnFromShot(const std::wstring& code) {
    std::lock_guard<std::mutex> lk(g_raidMx);
    if (g_lastShot.empty() || GetTickCount64() - g_lastShotAt > 60000) return -1;
    int y0 = 0, y1 = 0;
    std::vector<Seg> segs;
    int res = -2;
    for (int thr : {190, 140}) {  // какой порог дал ровно столько символов, сколько в коде
        t_inkMin = thr;
        if (!segmentText(g_lastShot.data(), g_lastShotW, g_lastShotH, y0, y1, segs)) continue;
        if (segs.size() == code.size()) { res = 0; break; }
        res = -3;
    }
    if (res < 0) { t_inkMin = 190; return res; }
    int added = 0;
    for (size_t i = 0; i < segs.size(); ++i) {
        wchar_t c = code[i];
        if (c == L'-') continue;
        Glyph g;
        g.c = c;
        g.user = true;
        glyphBits(g_lastShot.data(), g_lastShotW, y0, y1, segs[i], g.bits);
        // не больше 6 вариантов одного символа; точные дубликаты не храним
        int same = 0;
        bool dup = false;
        for (auto& e : g_glyphs)
            if (e.c == c) {
                if (e.user) ++same;
                if (!memcmp(e.bits, g.bits, sizeof(g.bits))) dup = true;
            }
        if (dup || same >= 10) continue;
        g_glyphs.push_back(g);
        ++added;
    }
    t_inkMin = 190;
    glyphsSave();
    return added;
}

// SHA-256 через Windows CNG
static void sha256Hex(const std::string& s, char* out) {
    out[0] = 0;
    BCRYPT_ALG_HANDLE alg = nullptr;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) != 0) return;
    UCHAR hash[32];
    if (BCryptHash(alg, nullptr, 0, (PUCHAR)s.data(), (ULONG)s.size(), hash, 32) == 0)
        for (int i = 0; i < 32; ++i) sprintf(out + i * 2, "%02x", hash[i]);
    BCryptCloseAlgorithmProvider(alg, 0);
}
// код -> хеш рейда (только последние две группы: первая - версия игры, у всех одинакова)
static void setRaidCode(const std::wstring& code, bool manual) {
    std::wstring c = code;
    for (auto& ch : c) ch = (wchar_t)towlower(ch);
    // g и q на мелком шрифте (1080p и ниже) различаются одной-двумя точками и путаются:
    // для сравнения с друзьями считаем их одной буквой (на экране код показываем как прочитали)
    std::wstring k = c.substr(c.size() - 11);
    for (auto& ch : k) if (ch == L'g') ch = L'q';
    std::string key = "arcsync-raid|" + u8(k);
    char h[65];
    sha256Hex(key, h);
    bool changed = strcmp(h, g_raidHash) != 0;
    accLock();
    wcsncpy(g_raidCode, c.c_str(), 31);
    g_raidCode[31] = 0;
    strcpy(g_raidHash, h);
    accUnlock();
    g_raidSeenAt = GetTickCount64();
    InterlockedExchange(&g_raidManual, manual ? 1 : 0);
    if (changed) {
        g_raidStartAt = GetTickCount64();
        g_compassMiss = 0;  // новый код - новый рейд
        // новый код появляется уже при поиске матча, пока человек еще в Сперанце: если меню видно прямо сейчас,
        // остаемся "в Сперанце" - "в рейде" поставит компас на карте (2 проверки подряд)
        bool menuNow = g_menuSeenAt && GetTickCount64() - g_menuSeenAt < 4000;
        InterlockedExchange(&g_inMenu, menuNow ? 1 : 0);
        logLine(L"рейд: код %ls%ls", c.c_str(), manual ? L" (вручную)" : L"");
        if (g_accEvt) SetEvent(g_accEvt);  // сразу отправить на сервер
    }
}
static void clearRaid() {
    if (!g_raidHash[0]) return;
    accLock();
    g_raidHash[0] = 0;
    g_raidCode[0] = 0;
    accUnlock();
    InterlockedExchange(&g_raidManual, 0);
    logLine(L"рейд: код больше не виден");
    if (g_accEvt) SetEvent(g_accEvt);
}

// проверка ввода вручную: xxxxx-xxxxx-xxxxx (буквы a-z и цифры)
static bool normCode(const wchar_t* in, std::wstring& out) {
    out.clear();
    for (const wchar_t* p = in; *p; ++p) {
        wchar_t c = (wchar_t)towlower(*p);
        if (c == L' ') continue;
        out += c;
    }
    if (out.size() != 17 || out[5] != L'-' || out[11] != L'-') return false;
    for (int i = 0; i < 17; ++i)
        if (i != 5 && i != 11 && !((out[i] >= L'a' && out[i] <= L'z') || (out[i] >= L'0' && out[i] <= L'9'))) return false;
    return true;
}

static HANDLE g_raidEvt;
static void raidWake() { if (g_raidEvt) SetEvent(g_raidEvt); }

// PNG-кодировщик GDI+ (для образцов)
static bool pngClsid(CLSID* c) {
    UINT n = 0, sz = 0;
    GetImageEncodersSize(&n, &sz);
    if (!sz) return false;
    std::vector<BYTE> buf(sz);
    ImageCodecInfo* ici = (ImageCodecInfo*)buf.data();
    GetImageEncoders(n, sz, ici);
    for (UINT i = 0; i < n; ++i)
        if (!wcscmp(ici[i].MimeType, L"image/png")) { *c = ici[i].Clsid; return true; }
    return false;
}
static void saveSample(const BYTE* px, int w, int h, const wchar_t* tag) {
    static int saved = 0;
    if (saved >= 300) return;
    wchar_t dir[MAX_PATH], p[MAX_PATH];
    swprintf(dir, MAX_PATH, L"%ls\\raid_samples", g_cfgDir);
    CreateDirectoryW(dir, nullptr);
    SYSTEMTIME st;
    GetLocalTime(&st);
    swprintf(p, MAX_PATH, L"%ls\\%04d%02d%02d_%02d%02d%02d_%ls.png", dir, st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, tag);
    CLSID c;
    if (!pngClsid(&c)) return;
    Bitmap bmp(w, h, w * 4, PixelFormat32bppRGB, (BYTE*)px);
    if (bmp.Save(p, &c, nullptr) == Ok) ++saved;
}

// Снимок части окна игры. Обычно - копия экрана (BitBlt): быстро, но в нее попадает все, что поверх игры,
// в том числе наши окна. Поэтому, если в нужном месте лежит окно Lockstep (таймер, друзья), берем кадр самой
// игры через PrintWindow(PW_RENDERFULLCONTENT): DWM отдает содержимое окна игры без окон поверх.
// Кадр игры кэшируется на 250 мс (за один проход проверок нужен несколько раз). Если так снять не вышло
// (черный кадр - бывает в эксклюзивном полноэкранном режиме), на 2 минуты возвращаемся к копии экрана.
#ifndef PW_RENDERFULLCONTENT
#define PW_RENDERFULLCONTENT 0x00000002
#endif
#ifndef PW_CLIENTONLY
#define PW_CLIENTONLY 0x00000001
#endif
struct OwnRectsCtx { RECT r; bool hit; };
static BOOL CALLBACK ownWinHit(HWND w, LPARAM lp) {
    OwnRectsCtx* c = (OwnRectsCtx*)lp;
    DWORD pid = 0;
    GetWindowThreadProcessId(w, &pid);
    if (pid != GetCurrentProcessId() || !IsWindowVisible(w) || IsIconic(w)) return TRUE;
    RECT wr, x;
    if (GetWindowRect(w, &wr) && IntersectRect(&x, &wr, &c->r)) { c->hit = true; return FALSE; }
    return TRUE;
}
static bool ownWindowOver(const RECT& r) {
    OwnRectsCtx c = {r, false};
    EnumWindows(ownWinHit, (LPARAM)&c);
    return c.hit;
}
static ULONGLONG g_pwFailUntil = 0;  // PrintWindow отдал черный кадр - до этого времени не пробуем
static bool grabGameFrame(HWND gw, int cw, int ch, std::vector<BYTE>*& out) {
    static std::vector<BYTE> frame;
    static HWND fw = nullptr;
    static int fcw = 0, fch = 0;
    static ULONGLONG at = 0;
    ULONGLONG now = GetTickCount64();
    if (now < g_pwFailUntil) return false;
    if (fw == gw && fcw == cw && fch == ch && now - at < 250 && !frame.empty()) { out = &frame; return true; }
    HDC sdc = GetDC(nullptr);
    HDC mdc = CreateCompatibleDC(sdc);
    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
    bi.bmiHeader.biWidth = cw;
    bi.bmiHeader.biHeight = -ch;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HBITMAP dib = CreateDIBSection(sdc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    bool ok = false;
    if (dib) {
        HGDIOBJ old = SelectObject(mdc, dib);
        ok = PrintWindow(gw, mdc, PW_CLIENTONLY | PW_RENDERFULLCONTENT) != 0;
        GdiFlush();
        SelectObject(mdc, old);
        if (ok) {
            // черный кадр = снять не удалось; проверяем редкой сеткой
            const BYTE* b = (const BYTE*)bits;
            int lit = 0;
            for (int y = ch / 16; y < ch && !lit; y += ch / 8)
                for (int x = cw / 16; x < cw; x += cw / 8) {
                    const BYTE* q = b + ((size_t)y * cw + x) * 4;
                    if (q[0] > 12 || q[1] > 12 || q[2] > 12) { lit = 1; break; }
                }
            if (lit) frame.assign(b, b + (size_t)cw * ch * 4);
            else ok = false;
        }
        DeleteObject(dib);
    }
    // Проверка "кадр живой": на части игр (DirectX 12) PrintWindow отдает застывший старый кадр - тогда ХП и нок
    // перестают меняться. Сверяем середину кадра с тем, что сейчас на экране (снято сразу же, в тот же момент).
    // Три расхождения подряд - кадр устарел, 10 минут снимаем экран.
    static int staleHits = 0;
    bool stale = false;
    if (ok) {
        POINT o = {0, 0};
        ClientToScreen(gw, &o);
        int sx = cw * 2 / 5, sy = ch * 2 / 5, sw = cw / 5, sh = ch / 5;
        RECT need = {o.x + sx, o.y + sy, o.x + sx + sw, o.y + sy + sh};
        if (sw > 16 && sh > 16 && !ownWindowOver(need) && GetForegroundWindow() == gw) {
            BITMAPINFO b2 = bi;
            b2.bmiHeader.biWidth = sw;
            b2.bmiHeader.biHeight = -sh;
            void* sb = nullptr;
            HBITMAP d2 = CreateDIBSection(sdc, &b2, DIB_RGB_COLORS, &sb, nullptr, 0);
            if (d2) {
                HGDIOBJ old = SelectObject(mdc, d2);
                if (BitBlt(mdc, 0, 0, sw, sh, sdc, need.left, need.top, SRCCOPY)) {
                    GdiFlush();
                    long long diff = 0, cnt = 0;
                    for (int y = 0; y < sh; y += 6)
                        for (int x = 0; x < sw; x += 6) {
                            const BYTE* p1 = (const BYTE*)sb + ((size_t)y * sw + x) * 4;
                            const BYTE* p2 = &frame[((size_t)(sy + y) * cw + sx + x) * 4];
                            diff += abs(p1[0] - p2[0]) + abs(p1[1] - p2[1]) + abs(p1[2] - p2[2]);
                            ++cnt;
                        }
                    int md = cnt ? (int)(diff / (cnt * 3)) : 0;
                    staleHits = md > 28 ? staleHits + 1 : 0;
                    stale = staleHits >= 3;
                }
                SelectObject(mdc, old);
                DeleteObject(d2);
            }
        }
    }
    DeleteDC(mdc);
    ReleaseDC(nullptr, sdc);
    if (stale) {
        staleHits = 0;
        g_pwFailUntil = now + 600000;
        frame.clear();
        logLine(L"снимок игры: PrintWindow отдает застывший кадр - 10 мин беру копию экрана");
        return false;
    }
    if (!ok) {
        g_pwFailUntil = now + 120000;
        static ULONGLONG logAt = 0;
        if (now - logAt > 600000) { logAt = now; logLine(L"снимок игры: PrintWindow не дал кадр - беру копию экрана"); }
        return false;
    }
    fw = gw; fcw = cw; fch = ch; at = now;
    out = &frame;
    static bool logged = false;
    if (!logged) { logged = true; logLine(L"снимок игры: PrintWindow работает (%dx%d)", cw, ch); }
    return true;
}

// снимок части окна игры: доли от ширины/высоты клиентской области
// gameOnly - всегда кадр самой игры (PrintWindow), даже если поверх ничего нашего нет: так в снимок не попадут
// и чужие окна поверх игры (Discord, браузер, другие оверлеи). Если игра так не снимается - копия экрана.
static bool grabPart(HWND gw, double fx, double fy, double fw, double fh, int minH, std::vector<BYTE>& px, int& w, int& h, int* cwOut = nullptr,
                     bool gameOnly = false) {
    RECT rc;
    if (!GetClientRect(gw, &rc) || rc.right < 640 || rc.bottom < 360) return false;
    POINT o = {0, 0};
    ClientToScreen(gw, &o);
    int cw = rc.right, ch = rc.bottom;
    if (cwOut) *cwOut = cw;
    w = (int)(cw * fw);
    h = max(minH, (int)(ch * fh));
    int cx0 = (int)(cw * fx), cy0 = (int)(ch * fy);
    if (cx0 < 0) cx0 = 0;
    if (cy0 < 0) cy0 = 0;
    if (cx0 + w > cw) w = cw - cx0;
    if (cy0 + h > ch) h = ch - cy0;
    if (w <= 0 || h <= 0) return false;
    int x0 = o.x + cx0, y0 = o.y + cy0;
    RECT need = {x0, y0, x0 + w, y0 + h};
    if (gameOnly || ownWindowOver(need)) {  // снимаем саму игру: так нужно или поверх лежит наше окно
        std::vector<BYTE>* f = nullptr;
        if (grabGameFrame(gw, cw, ch, f)) {
            px.resize((size_t)w * h * 4);
            for (int y = 0; y < h; ++y)
                memcpy(&px[(size_t)y * w * 4], &(*f)[((size_t)(cy0 + y) * cw + cx0) * 4], (size_t)w * 4);
            return true;
        }
    }
    HDC sdc = GetDC(nullptr);
    HDC mdc = CreateCompatibleDC(sdc);
    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HBITMAP dib = CreateDIBSection(sdc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    bool ok = false;
    if (dib) {
        HGDIOBJ old = SelectObject(mdc, dib);
        ok = BitBlt(mdc, 0, 0, w, h, sdc, x0, y0, SRCCOPY) != 0;
        SelectObject(mdc, old);
        if (ok) px.assign((BYTE*)bits, (BYTE*)bits + (size_t)w * h * 4);
        DeleteObject(dib);
    }
    DeleteDC(mdc);
    ReleaseDC(nullptr, sdc);
    return ok;
}
// код - в самом углу: ~8% ширины справа, ~2% высоты снизу; берем с запасом
static bool grabCorner(HWND gw, std::vector<BYTE>& px, int& w, int& h) {
    RECT rc;
    if (!GetClientRect(gw, &rc) || rc.right < 640 || rc.bottom < 360) return false;
    int hh = max(24, (int)(rc.bottom * 45 / 1000));
    return grabPart(gw, 0.78, 1.0 - (double)hh / rc.bottom, 0.22, (double)hh / rc.bottom, 24, px, w, h);
}

// Меню игры: радужный логотип Embark вверху слева - голубая, зеленая, желтая, красная полосы слева направо.
// От языка игры не зависит. В рейде и на экране загрузки его нет.
static bool menuLogoVisible(HWND gw) {
    std::vector<BYTE> px;
    int w = 0, h = 0;
    if (!grabPart(gw, 0.0, 0.0, 0.04, 0.06, 12, px, w, h)) return false;
    int cnt[4] = {0, 0, 0, 0};
    double sx[4] = {0, 0, 0, 0};
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const BYTE* q = &px[((size_t)y * w + x) * 4];
            int b = q[0], g = q[1], r = q[2], k = -1;
            if (g > 190 && b > 190 && r < 150) k = 0;                 // голубая
            else if (g > 160 && r < 120 && b < 160) k = 1;            // зеленая
            else if (r > 190 && g > 170 && b < 90) k = 2;             // желтая
            else if (r > 190 && g < 90 && b < 90) k = 3;              // красная
            if (k >= 0) { ++cnt[k]; sx[k] += x; }
        }
    int n = w * h;
    for (int k = 0; k < 4; ++k)
        if (cnt[k] * 1000 < n * 10) return false;  // на 1080p и меньше логотип мелкий: хватает 1% точек каждого цвета
    for (int k = 0; k < 3; ++k)
        if (sx[k] / cnt[k] >= sx[k + 1] / cnt[k + 1]) return false;
    return true;
}

// Масштаб интерфейса игры. Строка отряда привязана к левому нижнему углу и растет с размером окна, но не
// обязательно по высоте: при 16:9 масштаб = высота/1439 (замерено на 2560x1440), при 4:3 (1440x1080) и других
// соотношениях игра может уменьшать интерфейс. Поэтому масштаб ищем сами: He = s*H - "высота", на которую
// рассчитана раскладка; x = u*He от левого края, y = H - (1 - v)*He от нижнего. Найденный s запоминаем для
// этого размера окна; если строка отряда долго не находится - ищем заново.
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

// Нокнут: своя полоса здоровья внизу слева (самая нижняя строка отряда) без белого, мигает красным/пустым.
// Координаты - от высоты окна (интерфейс игры привязан к левому нижнему углу и масштабируется по высоте).
// Возвращает: -1 - интерфейса отряда не видно (карта, инвентарь, меню), 0 - здоровье есть, 1 - пусто, 2 - красное.
static int healthBarState(HWND gw) {
    RECT rc;
    if (!GetClientRect(gw, &rc) || rc.bottom < 360 || rc.right < 640) return -1;
    double W = rc.right, H = rc.bottom;
    std::vector<BYTE> px;
    int w = 0, h = 0;
    double sc = hudScale(gw, (int)W, (int)H);  // строка отряда - в масштабе интерфейса игры
    if (!grabHud(gw, (int)W, (int)H, sc, 0.035, 0.875, 0.255, 0.085, 20, px, w, h)) return -1;  // нок - только по кадру игры
    auto count = [&](double y0f, double y1f, double x0f, double x1f, int kind) {  // доли в пределах снимка
        int x0 = (int)(w * x0f), x1 = (int)(w * x1f), y0 = (int)(h * y0f), y1 = (int)(h * y1f), n = 0;
        for (int y = y0; y < y1; ++y)
            for (int x = x0; x < x1; ++x) {
                const BYTE* q = &px[((size_t)y * w + x) * 4];
                int b = q[0], g = q[1], r = q[2], mn = min(r, min(g, b)), mx = max(r, max(g, b));
                if (kind == 0 && mn > 200) ++n;                                        // белый
                if (kind == 1 && r > 150 && g < 120 && b < 120 && r - g > 60) ++n;    // красный
                if (kind == 2 && mn > 95 && mx < 215 && mx - mn < 35) ++n;             // серые рамки полос
            }
        return (double)n / max(1, (x1 - x0) * (y1 - y0));
    };
    // имя игрока: верх снимка (0.875..0.905 H), x до 0.16 H; полоса здоровья: 0.905..0.96 H
    double name = count(0, 0.353, 0.039, 0.49, 0), barW = count(0.353, 1, 0, 1, 0), barR = count(0.353, 1, 0, 1, 1),
           edge = count(0.353, 1, 0, 1, 2);
    if (name < 0.02 || edge < 0.03) return -1;
    if (barW >= 0.01) return 0;
    return barR >= 0.03 ? 2 : 1;
}

// Здоровье и броня из своей строки отряда (левый нижний угол). Полосы идут с наклоном (перспектива интерфейса):
// осевая линия полосы ХП - y/H = A2*u^2 + A1*u + A0, где u = x/H; полоса брони - на 0.01876*H выше.
// Замерено на 2560x1440, интерфейс масштабируется по высоте окна и привязан к левому нижнему углу.
// ХП - длина белой заливки от левого края (в %, точно); броня - синие блоки на сером/штриховке (в %, с частью блока).
// Видов брони три: 4, 7 и 9 блоков, вид определяется по расположению зазоров между блоками. Возвращает false, если полос не видно.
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

// Таймер рейда: обратный отсчет "28:08" под компасом. Есть всегда в обычном рейде, нет на Учебном полигоне.
// Ищем двоеточие (две точки друг над другом) и по две цифры слева и справа. Белый текст на любом фоне - по контрасту.
static bool raidTimerVisible(HWND gw) {
    std::vector<BYTE> px;
    int w = 0, h = 0;
    RECT rc;
    if (!GetClientRect(gw, &rc) || rc.bottom < 360) return false;
    int H = rc.bottom;
    if (!grabPart(gw, 0.42, 0.075, 0.16, 0.06, 20, px, w, h)) return false;
    std::vector<int> L((size_t)w * h);
    for (int i = 0; i < w * h; ++i) { const BYTE* q = &px[(size_t)i * 4]; L[i] = (q[2] * 77 + q[1] * 150 + q[0] * 29) >> 8; }
    // среднее по окну (2k+1)^2 через интегральную сумму
    int k = max(5, H * 8 / 1000) | 1;
    std::vector<long long> I((size_t)(w + 1) * (h + 1), 0);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            I[(size_t)(y + 1) * (w + 1) + x + 1] = L[(size_t)y * w + x] + I[(size_t)y * (w + 1) + x + 1] + I[(size_t)(y + 1) * (w + 1) + x] - I[(size_t)y * (w + 1) + x];
    auto mean = [&](int x, int y) {
        int x0 = max(0, x - k), y0 = max(0, y - k), x1 = min(w, x + k + 1), y1 = min(h, y + k + 1);
        long long s = I[(size_t)y1 * (w + 1) + x1] - I[(size_t)y0 * (w + 1) + x1] - I[(size_t)y1 * (w + 1) + x0] + I[(size_t)y0 * (w + 1) + x0];
        return (int)(s / ((x1 - x0) * (y1 - y0)));
    };
    std::vector<unsigned char> m((size_t)w * h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const BYTE* q = &px[((size_t)y * w + x) * 4];
            int mn = min(q[0], min(q[1], q[2])), mx = max(q[0], max(q[1], q[2]));
            m[(size_t)y * w + x] = mn >= 185 && mx - mn <= 50 && L[(size_t)y * w + x] - mean(x, y) >= 14;
        }
    struct Bx { int x0, y0, x1, y1, n; };
    std::vector<Bx> cs;
    std::vector<int> st;
    std::vector<unsigned char> seen((size_t)w * h, 0);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            size_t i0 = (size_t)y * w + x;
            if (!m[i0] || seen[i0]) continue;
            Bx b{x, y, x, y, 0};
            st.assign(1, (int)i0);
            seen[i0] = 1;
            while (!st.empty()) {
                int q = st.back();
                st.pop_back();
                int qx = q % w, qy = q / w;
                ++b.n;
                b.x0 = min(b.x0, qx); b.x1 = max(b.x1, qx); b.y0 = min(b.y0, qy); b.y1 = max(b.y1, qy);
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx) {
                        int nx = qx + dx, ny = qy + dy;
                        if (nx < 0 || ny < 0 || nx >= w || ny >= h) continue;
                        size_t j = (size_t)ny * w + nx;
                        if (m[j] && !seen[j]) { seen[j] = 1; st.push_back((int)j); }
                    }
            }
            if (b.n >= 3) cs.push_back(b);
        }
    double th = H * 0.012;
    std::vector<Bx> digs, dots;
    for (auto& b : cs) {
        int bw = b.x1 - b.x0 + 1, bh = b.y1 - b.y0 + 1;
        if (bh >= th * 0.8 && bh <= th * 2.2 && bw <= bh * 2.4) digs.push_back(b);
        if (bh <= th * 0.5 && bw <= th * 0.5) dots.push_back(b);
    }
    auto nd = [](const Bx& d) { int bw = d.x1 - d.x0 + 1, bh = d.y1 - d.y0 + 1; return max(1, (int)lround(bw / (bh * 0.62))); };
    for (size_t i = 0; i < dots.size(); ++i)
        for (size_t j = i + 1; j < dots.size(); ++j) {
            const Bx &a = dots[i], &b = dots[j];
            double ca = (a.x0 + a.x1) / 2.0, cb = (b.x0 + b.x1) / 2.0;
            if (fabs(ca - cb) > 2 || a.y0 == b.y0 || abs(a.y0 - b.y0) > th * 1.2) continue;
            int top = min(a.y0, b.y0), bot = max(a.y1, b.y1);
            int nl = 0, nr = 0;
            for (auto& d : digs) {
                if (d.y0 > bot || d.y1 < top) continue;
                if (d.x1 < ca && ca - d.x1 < th * 3) nl += nd(d);
                if (d.x0 > ca && d.x0 - ca < th * 3) nr += nd(d);
            }
            if (nl >= 2 && nr >= 2) return true;
        }
    return false;
}

// Главный экран Сперанцы: большая желтая кнопка "ИГРАТЬ" справа внизу. От языка не зависит - ищем широкий
// сплошной ярко-желтый прямоугольник. Нужен, когда логотип Embark слева вверху закрыт (например, нашим таймером).
static bool playButtonVisible(HWND gw) {
    std::vector<BYTE> px;
    int w = 0, h = 0;
    RECT rc;
    if (!GetClientRect(gw, &rc) || rc.bottom < 360) return false;
    if (!grabPart(gw, 0.70, 0.70, 0.29, 0.25, 40, px, w, h)) return false;
    int rows = 0;
    for (int y = 0; y < h; ++y) {
        int run = 0, mx = 0;
        const BYTE* q = &px[(size_t)y * w * 4];
        for (int x = 0; x < w; ++x, q += 4) {
            int b = q[0], g = q[1], r = q[2];
            if (r > 200 && g > 150 && g < 215 && b < 80) { if (++run > mx) mx = run; }
            else run = 0;
        }
        if (mx * 100 > w * 30) ++rows;
    }
    return rows * 1000 >= (int)rc.bottom * 25;
}

// Хранилище в Сперанце (инвентарь с хранилищем): слева столбец круглых кнопок-категорий (10 штук с равным шагом).
// В рейде хранилища нет. Ищем вертикальную полосу, где серые круги идут подряд с одинаковым шагом ~4,6% высоты.
static bool stashVisible(HWND gw) {
    std::vector<BYTE> px;
    int w = 0, h = 0;
    RECT rc;
    if (!GetClientRect(gw, &rc) || rc.bottom < 360) return false;
    int H = rc.bottom;
    if (!grabPart(gw, 0.015, 0.18, 0.085, 0.64, 60, px, w, h)) return false;
    int rmin = H * 25 / 1000, rmax = H * 50 / 1000, pmin = H * 35 / 1000, pmax = H * 60 / 1000;
    int best = 0;
    std::vector<std::pair<int, int>> good;
    std::vector<int> st;
    for (int x = 2; x < w - 2; x += 2) {
        good.clear();
        int y = 0;
        auto in = [&](int yy) {
            const BYTE* q = &px[((size_t)yy * w + x) * 4];
            int b = q[0], g = q[1], r = q[2];
            int L = (r * 77 + g * 150 + b * 29) >> 8;
            return L >= 40 && max(r, max(g, b)) - min(r, min(g, b)) < 45;
        };
        while (y < h) {
            if (in(y)) {
                int s0 = y;
                while (y < h && in(y)) ++y;
                if (y - s0 >= rmin && y - s0 <= rmax) good.push_back({s0, y});
            } else ++y;
        }
        if (good.size() < 6) continue;
        st.clear();
        for (size_t i = 0; i + 1 < good.size(); ++i) st.push_back(good[i + 1].first - good[i].first);
        std::vector<int> ss = st;
        std::sort(ss.begin(), ss.end());
        int med = ss[ss.size() / 2];
        if (med < pmin || med > pmax) continue;
        int ok = 0;
        for (int d : st) ok += abs(d - med) <= max(3, med * 8 / 100);
        best = max(best, ok);
    }
    return best >= 6;
}

// Компас вверху по центру: ряд коротких вертикальных черточек с равным шагом (~0.85% ширины).
// Ищем строку, где много черточек высотой >= 3 px, и большинство стоит на одной сетке.
static bool compassVisible(HWND gw) {
    std::vector<BYTE> px;
    int w = 0, h = 0, cw = 0;
    if (!grabPart(gw, 0.30, 0.0, 0.40, 0.08, 20, px, w, h, &cw)) return false;
    std::vector<int> L((size_t)w * h);
    for (int i = 0; i < w * h; ++i) {
        const BYTE* q = &px[(size_t)i * 4];
        L[i] = (q[2] * 77 + q[1] * 150 + q[0] * 29) >> 8;
    }
    auto at = [&](int x, int y) { return L[(size_t)y * w + max(0, min(w - 1, x))]; };
    std::vector<unsigned char> b((size_t)w * h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            int side = max(max(at(x - 5, y), at(x - 4, y)), max(at(x + 4, y), at(x + 5, y)));
            b[(size_t)y * w + x] = at(x, y) - side > 9;
        }
    int dmin = max(4, cw * 4 / 1000), dmax = cw * 14 / 1000;
    int bestOk = 0, bestN = 0;
    std::vector<int> p;
    for (int y = 0; y + 2 < h; ++y) {
        p.clear();
        for (int x = 0; x < w; ++x)
            if (b[(size_t)y * w + x] && b[(size_t)(y + 1) * w + x] && b[(size_t)(y + 2) * w + x])
                if (p.empty() || x - p.back() > 2) p.push_back(x);
        if (p.size() < 10 || p.size() > 200) continue;
        for (int d = dmin; d <= dmax; ++d) {
            int ok = 0;
            size_t j = 0;
            for (size_t i = 0; i < p.size(); ++i) {
                int t = p[i] + d;
                while (j < p.size() && p[j] < t - 1) ++j;
                if (j < p.size() && p[j] <= t + 1) ++ok;
            }
            if (ok > bestOk) { bestOk = ok; bestN = (int)p.size(); }
        }
    }
    bool found = bestOk >= 12 && bestOk * 100 >= bestN * 55;
    // для настройки: раз в минуту сохраняем полоску компаса в образцы и пишем оценку в лог
    static ULONGLONG lastSave = 0;
    ULONGLONG now = GetTickCount64();
    if (g_frCfgSamples && now - lastSave > 60000) {
        lastSave = now;
        wchar_t tag[48];
        swprintf(tag, 48, L"compass_%d_%d_%ls", bestOk, bestN, found ? L"yes" : L"no");
        saveSample(px.data(), w, h, tag);
        logLine(L"компас: совпало %d из %d -> %ls", bestOk, bestN, found ? L"есть" : L"нет");
    }
    return found;
}

static DWORD WINAPI raidThread(LPVOID) {
    glyphsLoad();
    unsigned long long lastSig = 0;
    std::wstring cand;
    int candN = 0;
    ULONGLONG lastSample = 0;
    ULONGLONG lastCompass = 0;
    for (;;) {
        DWORD wait = 500;  // игра на экране: угол, логотип меню и компас - раз в полсекунды
        idleTick();
        HWND gw = findGameWindow();
        InterlockedExchange(&g_gameOn, gw ? 1 : 0);
        ULONGLONG now = GetTickCount64();
        if (!gw) {
            if (g_raidHash[0] && now - g_raidSeenAt > 60000) clearRaid();  // игра закрыта
            g_compassEver = false;
            g_compassMiss = 0;
            lastCompass = 0;
            InterlockedExchange(&g_inMenu, 0);
            accLock();
            wcscpy(g_raidStatus, T(L"Игра не запущена"));
            accUnlock();
            wait = 5000;
        } else if (!g_frCfgRaid) {
            accLock();
            wcscpy(g_raidStatus, T(L"Сверка рейда выключена"));
            accUnlock();
            if (g_raidHash[0] && !g_raidManual) clearRaid();
            wait = 5000;
        } else {
            HWND fg = GetForegroundWindow();
            DWORD fpid = 0;
            if (fg) GetWindowThreadProcessId(fg, &fpid);
            DWORD gpid = 0;
            GetWindowThreadProcessId(gw, &gpid);
            bool gameFront = fg == gw || (fpid && fpid == gpid);  // только когда игра на переднем плане: угол ничем не закрыт
            if (!gameFront || IsIconic(gw)) {
                wait = 1000;  // игра под другими окнами - угол закрыт, не снимаем
                // игра не на экране (AFK, свернута, другое окно), а код в углу мы видели только в Сперанце: с запуска программы
                // компаса не было ни разу и прошло 1,5 минуты - это старый код прошлого рейда, человек не в рейде
                if (!g_inMenu && g_raidHash[0] && !g_raidManual && !g_compLast && now - g_raidStartAt > 90000) {
                    InterlockedExchange(&g_inMenu, 1);
                    logLine(L"рейд: не в рейде (компаса не было с запуска, игра не на экране) - код не отправляем");
                    if (g_accEvt) SetEvent(g_accEvt);
                }
            } else {
                // меню игры: радужный логотип вверху слева. Увидели 2 проверки подряд - "в меню" до нового кода
                // (новый код появляется уже на экране загрузки) или пока снова не виден компас.
                if (now - lastCompass >= 450) {
                    lastCompass = now;
                    static int menuHits = 0, compHits = 0;
                    static ULONGLONG compLogAt = 0;
                    ULONGLONG& compLast = g_compLast;  // когда последний раз видели компас
                    bool logo = menuLogoVisible(gw);
                    bool comp = !logo && compassVisible(gw);
                    bool tmr = !logo && raidTimerVisible(gw);  // таймер рейда - тоже признак рейда (виден и без компаса не бывает)
                    if (tmr) g_timerLast = now;
                    comp = comp || tmr;
                    bool stash = !logo && !comp && (stashVisible(gw) || playButtonVisible(gw));  // хранилище или кнопка "Играть" - тоже Сперанца
                    if (stash && !logo && g_raidHash[0] && !g_inMenu) logLine(L"рейд: вижу хранилище - Сперанца");
                    logo = logo || stash;
                    if (logo) g_menuSeenAt = now;
                    menuHits = logo ? menuHits + 1 : 0;
                    compHits = comp ? compHits + 1 : 0;
                    if (comp) compLast = now;
                    LONG menu = g_inMenu;
                    if (g_raidHash[0] && now - compLogAt > 60000) {  // для разбора: раз в минуту - видим ли компас
                        compLogAt = now;
                        logLine(L"рейд: компас %ls, последний раз %llu с назад, меню %ld", comp ? L"виден" : L"не виден",
                                compLast ? (unsigned long long)((now - compLast) / 1000) : 0ULL, (long)menu);
                    }
                    const wchar_t* why = L"";
                    if (menuHits >= 2) { menu = 1; why = stash ? L"хранилище" : L"логотип меню"; }
                    // в Сперанце после рейда в углу висит прежний код, а логотипа на экране может не быть:
                    // компаса не было полторы минуты с начала рейда / последнего раза - значит, не в рейде
                    // пока нокнут, компаса может не быть сколько угодно - это не выход из рейда
                    else if (!menu && g_raidHash[0] && !g_raidManual && !g_downed && now - max(compLast, g_raidStartAt) > 90000) { menu = 1; why = L"компаса нет 1,5 мин"; }
                    // обратно в рейд - только если компас виден 2 проверки подряд (одиночное совпадение бывает и в меню)
                    else if (menu && compHits >= 2) { menu = 0; why = L"компас виден"; }
                    if (InterlockedExchange(&g_inMenu, menu) != menu) {
                        logLine(menu ? L"рейд: не в рейде (%ls) - код не отправляем" : L"рейд: снова в рейде (%ls)", why);
                        if (g_accEvt) SetEvent(g_accEvt);  // сразу сообщить серверу
                    }
                    // Учебный полигон: код и компас есть, а таймера рейда с начала нет уже 25 с после первого компаса
                    static ULONGLONG compFirst = 0;  // первый компас в текущем "рейде"
                    if (comp && compFirst < g_raidStartAt) compFirst = now;
                    LONG poly = (!g_inMenu && g_raidHash[0] && compFirst >= g_raidStartAt && compFirst && now - compFirst > 25000 &&
                                 g_timerLast < g_raidStartAt) ? 1 : 0;
                    if (InterlockedExchange(&g_polygon, poly) != poly) {
                        logLine(poly ? L"рейд: таймера рейда нет - Учебный полигон" : L"рейд: таймер рейда виден - обычный рейд");
                        if (g_accEvt) SetEvent(g_accEvt);
                    }
                    // нокнут: полоса здоровья мигает красным/пустым. Красное - сразу "нокнут".
                    // Снимаем нок только когда подняли (в полосе снова есть здоровье - 2 проверки подряд) или рейд кончился.
                    // Пустая полоса, пауза в мигании, скрытый интерфейс (карта, инвентарь) нок не снимают.
                    static int okHits = 0;
                    LONG down = g_downed;
                    int hs = -1;  // -1 - строки отряда не видно (карта, инвентарь, меню)
                    if (!g_inMenu && g_raidHash[0]) {
                        hs = healthBarState(gw);
                        // строки отряда долго (30 с) не видно, хотя в рейде - возможно, масштаб интерфейса найден неверно
                        if (hs < 0) { if (++g_hudMiss > 60) { g_hudS = 0; g_hudMiss = 0; } }
                        else g_hudMiss = 0;
                        if (hs == 2) { down = 1; okHits = 0; }
                        else if (hs == 0) { if (++okHits >= 2) down = 0; }
                        else okHits = 0;
                    } else { down = 0; okHits = 0; }
                    if (InterlockedExchange(&g_downed, down) != down) {
                        logLine(down ? L"рейд: нокнут" : L"рейд: снова на ногах");
                        if (g_accEvt) SetEvent(g_accEvt);  // сразу сообщить друзьям
                    }
                    // здоровье и броня - для полосок у друзей. Читаем, только когда строка отряда на экране: пока открыты
                    // карта или инвентарь, полос не видно - держим последние известные значения, а не "0"
                    if (!g_inMenu && g_raidHash[0] && !down && hs >= 0) {
                        int hp, arF, arN;
                        if (hudVitals(gw, hp, arF, arN)) {
                            // точные значения. От дрожания распознавания: значение принимаем, только если два замера
                            // подряд (через 0,5 с) совпали с точностью до 1%; на сервер - не чаще раза в секунду
                            static int pHp = -9, pAr = -9, pAn = -9;
                            static ULONGLONG sentAt = 0;
                            bool stable = abs(hp - pHp) <= 1 && abs(arF - pAr) <= 1 && arN == pAn;
                            pHp = hp; pAr = arF; pAn = arN;
                            if (stable && (hp != g_hp || arF != g_arF || arN != g_arN) && now - sentAt >= 1000) {
                                InterlockedExchange(&g_hp, hp);
                                InterlockedExchange(&g_arF, arF);
                                InterlockedExchange(&g_arN, arN);
                                sentAt = now;
                                static ULONGLONG logAt = 0;
                                if (now - logAt > 5000) { logAt = now; logLine(L"здоровье: %d%%, броня %d%% (%d блоков)", hp, arF, arN); }
                                if (g_accEvt) SetEvent(g_accEvt);
                            }
                        }
                    } else if (!g_raidHash[0]) InterlockedExchange(&g_hp, -1);  // рейд кончился - значений нет
                }
                std::vector<BYTE> px;
                int w = 0, h = 0;
                if (grabCorner(gw, px, w, h)) {
                    // подпись снимка: если ничего не поменялось - не распознаем
                    unsigned long long sig = 1469598103934665603ULL;
                    for (size_t i = 0; i < px.size(); i += 4) sig = (sig ^ (inkPx(&px[i]) ? 1u : 0u) ^ (i * 31)) * 1099511628211ULL;
                    {
                        std::lock_guard<std::mutex> lk(g_raidMx);
                        g_lastShot = px;
                        g_lastShotW = w;
                        g_lastShotH = h;
                        g_lastShotAt = now;
                    }
                    if (sig != lastSig) {
                        lastSig = sig;
                        std::wstring code;
                        {
                            std::lock_guard<std::mutex> lk(g_raidMx);
                            code = ocrCode(px.data(), w, h);
                        }
                        int y0, y1;
                        std::vector<Seg> segs;
                        bool hasText = segmentText(px.data(), w, h, y0, y1, segs);
                        if (g_frCfgSamples && hasText && now - lastSample > 8000) {
                            lastSample = now;
                            saveSample(px.data(), w, h, code.empty() ? L"unk" : code.substr(6).c_str());
                        }
                        if (!code.empty()) {
                            if (code == cand) ++candN;
                            else { cand = code; candN = 1; }
                            if (candN >= 2 || (g_raidCode[0] && code == g_raidCode)) setRaidCode(code, false);
                            else wait = 300;  // перепроверить быстро
                        }
                    }
                    if (g_raidHash[0] && wcscmp(cand.c_str(), g_raidCode) == 0) g_raidSeenAt = now;
                    accLock();
                    if (g_glyphs.empty())
                        wcscpy(g_raidStatus, T(L"Автосверка еще не обучена - введите код вручную"));
                    else if (g_raidCode[0])
                        swprintf(g_raidStatus, 160, T(L"Код рейда: %ls%ls%ls"), g_raidCode, g_raidManual ? T(L" (вручную)") : L"",
                                 g_inMenu ? T(L" · в меню") : L"");
                    else
                        wcscpy(g_raidStatus, T(L"Код рейда не найден"));
                    accUnlock();
                    // код найден - проверяем так же, раз в полсекунды (распознаем, только если картинка в углу изменилась)
                }
                // код давно не виден (меню, загрузка) - рейд закончился; ручной код живет 20 минут
                if (g_raidHash[0] && now - g_raidSeenAt > (g_raidManual ? 20 * 60000ULL : 120000ULL)) clearRaid();
            }
        }
        WaitForSingleObject(g_raidEvt, wait);
    }
    return 0;
}

// ---------- окно "Друзья" ----------
static int g_frDpi = 96;
static REAL FS(REAL v) { return v * g_frDpi / 96.0f; }
static int FR_W = 460, FR_H = 660;  // размер окна друзей (в точках при 96 dpi), меняется мышью
static const int FR_MINW = 400, FR_MINH = 600;
static bool g_frMax = false;  // развернуто на весь экран (по высоте рабочей области)
static RECT g_frRestore = {};
static int g_frSizing = 0;    // тянем за край окна: EDGE_*
static POINT g_frSizePt;
static RECT g_frSizeRc;
static int g_frTab = 0;  // 0 друзья, 1 аккаунт
static HWND g_frEdAdd, g_frEdCode;
static bool g_frAddMode = false;  // поле сверху: false - поиск среди друзей, true - добавить по нику
static HFONT g_frFont;
static HBRUSH g_frBrush;
static int g_frHot = -1, g_frScroll = 0, g_frContentH = 0;
static int g_frHotAct = 0;
static std::wstring g_frHotArg;
static REAL g_frViewH = 300;
static ULONGLONG g_frConfirmAt = 0;
static std::wstring g_frConfirmId;
enum { FA_NONE, FA_CLOSE, FA_TAB0, FA_TAB1, FA_LOGIN_STEAM, FA_LOGIN_DISCORD, FA_CANCEL, FA_ADD, FA_ACCEPT, FA_DECLINE, FA_REMOVE, FA_CANCELREQ,
       FA_SUGADD, FA_CODE, FA_LINK, FA_UNLINK, FA_LOGOUT, FA_TOGSTRIP, FA_TOGRAID, FA_TOGSAMPLES, FA_OPENSAMPLES, FA_NICK, FA_MENU, FA_SECTION, FA_PROFILE, FA_PROFBACK, FA_COPYNICK, FA_REMOVEF, FA_PLINK, FA_PLINKADD, FA_AVATAR, FA_ROW, FA_MIN, FA_MAX, FA_FAVHINT, FA_SEARCH, FA_PADD, FA_PACCEPT, FA_PCANCEL };
struct FrHit { RectF r; int act; std::wstring arg; };
static std::vector<FrHit> g_frHits;
static const wchar_t* PROV[5] = {L"steam", L"discord", L"telegram", L"twitch", L"youtube"};
static const wchar_t* PROVN[5] = {L"Steam", L"Discord", L"Telegram", L"Twitch", L"YouTube"};

static int g_pnX = INT_MIN, g_pnY = INT_MIN;  // место окна "Друзья поверх игры"
static int g_pnScale = 0;  // свой размер окна друзей, % (0 - как у таймера)
static int g_pnDock = 0;   // прикреплено к таймеру: 0 нет, 1 сверху, 2 снизу, 3 слева, 4 справа
static HWND friendsPanelWnd();
static bool g_frCollapsed[7] = {};  // свернутые группы списка друзей (6 - избранные)
static std::vector<std::wstring> g_frFav;  // избранные друзья (id), в порядке добавления
static bool g_frFavHint = true;            // показывать пустую плашку "перетащите сюда"
static std::wstring g_frDragId;            // перетаскиваем друга
static bool g_frDragging = false;
static POINT g_frDragPt;
static REAL g_frDragX = 0, g_frDragY = 0;  // где сейчас курсор (клиентские)
static RectF g_frFavZone;                  // куда бросать
static int g_frPressAct = 0;               // нажали (срабатывает при отпускании над тем же местом)
static std::wstring g_frPressArg;
static void drawStar(Graphics& g, REAL x, REAL y, REAL d, const Color& c) {  // пятиконечная звезда в квадрате d
    PointF pt[10];
    REAL cx = x + d / 2, cy = y + d / 2 + d * 0.04f, ro = d / 2, ri = ro * 0.45f;
    for (int i = 0; i < 10; ++i) {
        double a = -3.14159265 / 2 + i * 3.14159265 / 5;
        REAL rr = (i & 1) ? ri : ro;
        pt[i] = PointF(cx + (REAL)cos(a) * rr, cy + (REAL)sin(a) * rr);
    }
    SolidBrush b(c);
    g.FillPolygon(&b, pt, 10);
}
static bool frIsFav(const std::wstring& id) {
    for (auto& f : g_frFav) if (f == id) return true;
    return false;
}

static void frCfgLoad() {
    g_frCfgStrip = GetPrivateProfileIntW(L"friends", L"panel", 1, g_cfgPath) ? 1 : 0;
    g_pnX = (int)GetPrivateProfileIntW(L"friends", L"px", INT_MIN, g_cfgPath);
    g_pnY = (int)GetPrivateProfileIntW(L"friends", L"py", INT_MIN, g_cfgPath);
    if (g_pnY == INT_MIN) g_pnX = INT_MIN;
    g_pnScale = GetPrivateProfileIntW(L"friends", L"ps", 0, g_cfgPath);
    g_pnDock = GetPrivateProfileIntW(L"friends", L"dock", 0, g_cfgPath);
    if (g_pnDock < 0 || g_pnDock > 4) g_pnDock = 0;
    if (g_pnScale && (g_pnScale < 60 || g_pnScale > 400)) g_pnScale = 0;
    {
        int fold = GetPrivateProfileIntW(L"friends", L"fold", 0, g_cfgPath);
        for (int i = 0; i < 7; ++i) g_frCollapsed[i] = (fold >> i) & 1;
    }
    {
        wchar_t b[2048];
        GetPrivateProfileStringW(L"friends", L"fav", L"", b, 2048, g_cfgPath);
        g_frFav.clear();
        std::wstring cur;
        for (wchar_t* q = b;; ++q) {
            if (*q == L',' || !*q) { if (!cur.empty()) g_frFav.push_back(cur); cur.clear(); if (!*q) break; }
            else cur += *q;
        }
        g_frFavHint = GetPrivateProfileIntW(L"friends", L"favhint", 1, g_cfgPath) != 0;
        int fw = GetPrivateProfileIntW(L"friends", L"fw", 460, g_cfgPath), fh = GetPrivateProfileIntW(L"friends", L"fh", 660, g_cfgPath);
        FR_W = max(FR_MINW, min(1600, fw));
        FR_H = max(FR_MINH, min(1600, fh));
    }
    g_frCfgRaid = GetPrivateProfileIntW(L"friends", L"raid", 1, g_cfgPath) ? 1 : 0;
#ifdef TEST_BUILD
    g_frCfgSamples = GetPrivateProfileIntW(L"friends", L"samples", 1, g_cfgPath) ? 1 : 0;
#else
    g_frCfgSamples = GetPrivateProfileIntW(L"friends", L"samples", 0, g_cfgPath) ? 1 : 0;
#endif
}
static void frCfgSave() {
    CreateDirectoryW(g_cfgDir, nullptr);
    WritePrivateProfileStringW(L"friends", L"raid", g_frCfgRaid ? L"1" : L"0", g_cfgPath);
    WritePrivateProfileStringW(L"friends", L"samples", g_frCfgSamples ? L"1" : L"0", g_cfgPath);
    int fold = 0;
    for (int i = 0; i < 7; ++i) fold |= g_frCollapsed[i] ? 1 << i : 0;
    wchar_t b[16];
    swprintf(b, 16, L"%d", fold);
    WritePrivateProfileStringW(L"friends", L"fold", b, g_cfgPath);
    std::wstring fv;
    for (auto& f : g_frFav) { if (!fv.empty()) fv += L","; fv += f; }
    WritePrivateProfileStringW(L"friends", L"fav", fv.c_str(), g_cfgPath);
    WritePrivateProfileStringW(L"friends", L"favhint", g_frFavHint ? L"1" : L"0", g_cfgPath);
    if (!g_frMax) {
        swprintf(b, 16, L"%d", FR_W);
        WritePrivateProfileStringW(L"friends", L"fw", b, g_cfgPath);
        swprintf(b, 16, L"%d", FR_H);
        WritePrivateProfileStringW(L"friends", L"fh", b, g_cfgPath);
    }
}

static void frHit(const RectF& r, int act, const std::wstring& arg = L"") { g_frHits.push_back({r, act, arg}); }
static bool frIsHot(int act, const std::wstring& arg = L"") {
    return g_frHotAct != 0 && g_frHotAct == act && g_frHotArg == arg;
}

// маленькая кнопка; kind: 0 обычная, 1 главная, 2 опасная (текст красный)
static void frBtn(Graphics* g, const Pal& P, const RectF& r, const wchar_t* label, int act, const std::wstring& arg, int kind, Font* f,
                  bool clip = false, REAL clipTop = 0, REAL clipBot = 0) {
    if (clip && (r.Y < clipTop || r.GetBottom() > clipBot)) return;
    bool hot = frIsHot(act, arg);
    frHit(r, act, arg);
    if (!g) return;
    premiumBtn(*g, P, r, FS(9), kind == 1 ? 1 : kind == 2 ? 2 : kind == 3 ? 3 : 0, hot ? 1.0f : 0.0f);  // общий премиальный фон
    Color tc = CARBON_TEXT;
    if (!wcscmp(label, L"✕")) {  // крестик линиями: в Segoe UI этого символа может не быть
        Pen x(tc, FS(1.6f));
        x.SetStartCap(LineCapRound);
        x.SetEndCap(LineCapRound);
        REAL c = FS(4.5f), cx = r.X + r.Width / 2, cy = r.Y + r.Height / 2;
        g->DrawLine(&x, cx - c, cy - c, cx + c, cy + c);
        g->DrawLine(&x, cx - c, cy + c, cx + c, cy - c);
        return;
    }
    drawTextIn(*g, label, f, tc, r, 1);
}
static void frToggle(Graphics* g, const Pal& P, REAL x, REAL cy, bool on, int act) {
    RectF tr(x, cy - FS(10), FS(38), FS(20));
    frHit(RectF(tr.X - FS(4), tr.Y - FS(4), tr.Width + FS(8), tr.Height + FS(8)), act);
    if (!g) return;
    bool hot = frIsHot(act);
    // включен - зеленый #046A23, выключен - темно-красный #470702 (непрозрачность F6)
    fillRound(*g, on ? Color(0xF6, 0x04, 0x6A, 0x23) : (hot ? Color(0xF6, 0x6A, 0x12, 0x0C) : Color(0xF6, 0x47, 0x07, 0x02)), tr, FS(10));
    SolidBrush kb(Color(255, 255, 255, 255));
    REAL kd = FS(14), kx = on ? tr.GetRight() - FS(3) - kd : tr.X + FS(3);
    g->FillEllipse(&kb, kx, cy - kd / 2, kd, kd);
}

// цвета статусов: играет с тобой - золотой, в игре - зеленый, онлайн - синий, не в сети - серый
static const Color FR_GOLD(255, 255, 196, 46);
static Color frStColor(const Pal& P, int st, int same) {
    if (same) return P.dark ? FR_GOLD : Color(255, 214, 150, 0);
    return st == 2 ? P.go : st == 1 ? P.accent : withA(P.muted, 140);
}
// цвет точки/статуса с учетом бездействия (приглушенный)
static Color frRowColor(const Pal& P, const FrRow& r) {
    Color c = frStColor(P, r.st, r.same);
    return r.idle && !r.same && r.st ? withA(c, 120) : c;
}

static std::wstring frStText(const FrRow& r) {
    // формат: "в сети (подробность)" / "не в сети (был(а) ... назад)"
    // АФК: в игре / в одном рейде - "бездействует", просто в сети - "нет на месте"
    auto on = [](const wchar_t* d) {
        std::wstring s = T(L"в сети");
        if (d) s += std::wstring(L" (") + T(d) + L")";
        return s;
    };
    // в игре "в сети" не пишем - и так понятно: "в рейде · 12 мин", "в Сперанце", "играет с тобой"
    if (r.same && r.ss != 2 && !r.idle) return T(L"играет с тобой");
    if (r.st && r.ss == 2) return on(L"не беспокоить");  // статус Steam
    if (r.idle && r.st) return r.st == 2 || r.same ? std::wstring(T(L"бездействует")) : on(L"нет на месте");
    if (r.same) return T(L"играет с тобой");
    if (r.st == 2 && r.loc == 2 && r.rt >= 0) {  // "в рейде · 12 мин"
        wchar_t d[64];
        swprintf(d, 64, T(L"в рейде · %d мин"), r.rt);
        return d;
    }
    if (r.st == 2) return T(r.loc == 1 ? L"в Сперанце" : r.loc == 2 ? L"в рейде" : r.loc == 3 ? L"на учебном полигоне" : L"в игре");
    if (r.st == 1) return on(nullptr);
    wchar_t b[64];
    if (r.seen < 60) swprintf(b, 64, T(L"был(а) %d мин назад"), max(1, r.seen));
    else if (r.seen < 48 * 60) swprintf(b, 64, T(L"был(а) %d ч назад"), r.seen / 60);
    else swprintf(b, 64, T(L"был(а) %d дн назад"), r.seen / 1440);
    return std::wstring(T(L"не в сети")) + L" (" + b + L")";
}

// раскладка и отрисовка (g == nullptr - только области нажатия)

// ---------- список друзей: свёрнутые группы, мой статус, аватарка с тонкой рамкой ----------
static std::wstring g_frProfId;  // открытый профиль (в отдельном окне): L"me" - свой, иначе id; пусто - закрыт
static HWND g_pfWnd;            // окно профиля
static void pfShow();

static FrRow frMe() {
    FrRow me;
    me.st = g_gameOn ? 2 : 1;
    me.idle = g_idle;
    me.loc = !g_gameOn ? 0 : g_inMenu ? 1 : g_raidHash[0] ? (g_polygon ? 3 : 2) : 0;
    me.down = g_downed && g_gameOn && !g_inMenu ? 1 : 0;
    me.ss = g_accSteamSt;
    if (me.loc == 2 && g_raidStartAt) me.rt = (int)((GetTickCount64() - g_raidStartAt) / 60000);
    if (me.ss == 3 || me.ss == 4) me.idle = 1;
    return me;
}

// квадратная аватарка со скруглением (как в Steam); рамка - тонкая (1 px), полупрозрачная, цвета статуса
static void frAvatar(Graphics& g, const Pal& P, const std::wstring& url, const std::wstring& nick, const RectF& r, const Color* ring, bool dim) {
    REAL rad = r.Width * 0.2f;
    drawAvatar(g, url, nick, r, rad);
    if (dim) fillRound(g, withA(P.bg, 120), r, rad);
    if (ring) {
        RectF o(r.X - 1.5f, r.Y - 1.5f, r.Width + 3, r.Height + 3);
        strokeRound(g, withA(*ring, 160), 1.0f, o, rad + 1.5f);
    }
}

// ---------- профиль (свой и друга) ----------
struct ProfLink { std::wstring p, name, url; };
struct ProfData {
    bool loaded = false;
    std::wstring id, nick, av, err;
    double created = 0, since = 0;
    bool me = false;
    std::vector<ProfLink> links;
    int raids = 0, raidMin = 0, sperMin = 0, together = -1, togetherMin = 0;
    int week[7] = {};
    int rel = 3;  // 3 - друг (или свой), 0 - не друг, 1 - я отправил запрос, 2 - он мне
    // из Steam: страна, во что играет сейчас, часы в ARC Raiders (arcOk: 1 есть, -1 скрыто, 2 нет игры, 0 еще не загружено)
    bool stLinked = false;
    std::wstring cc, loc, game, gid;  // loc - место как в профиле Steam: "Astana, Kazakhstan"
    int arcOk = 0, arcMin = 0, arc2w = 0;  // arcOk: -2 Steam не ответил, -3 на сервере нет ключа Steam API
    double arcLast = 0;
    std::wstring about;                 // "О себе"
    double stCreated = 0, lastTogether = 0;
    int level = -1;                     // уровень Steam (-1 - неизвестен)
    bool bansOk = false;
    int vac = 0, gban = 0, banDays = 0, comm = 0;
};
static ProfData g_pf;
static float g_pfHover[8] = {};  // анимация наведения на привязки (0..1)

static ProfData frParseProfile(int code, const std::string& out) {
    JV j;
    ProfData d;
    d.loaded = true;
    if (code == 200 && jParseUtf8(out, j)) {
        d.id = j[L"id"].str();
        d.nick = j[L"nick"].str();
        d.av = j[L"av"].str();
        d.created = j[L"created"].n;
        d.since = j[L"since"].n;
        d.me = j[L"me"].num() != 0;
        if (j[L"rel"].t) d.rel = j[L"rel"].num();
        if (j[L"steam"].t) {
            const JV& sj = j[L"steam"];
            d.stLinked = true;
            d.cc = sj[L"cc"].str();
            d.loc = sj[L"loc"].str();
            d.game = sj[L"game"].str();
            d.gid = sj[L"gid"].str();
            d.arcOk = sj[L"arcOk"].num();
            d.arcMin = sj[L"arcMin"].num();
            d.arc2w = sj[L"arc2w"].num();
            d.arcLast = sj[L"arcLast"].n;
            d.stCreated = sj[L"created"].n;
            if (sj[L"level"].t) d.level = sj[L"level"].num();
            const JV& bj = sj[L"bans"];
            if (bj.t == 5 || bj[L"vac"].t) {
                d.bansOk = true;
                d.vac = bj[L"vac"].num();
                d.gban = bj[L"game"].num();
                d.banDays = bj[L"days"].num();
                d.comm = bj[L"comm"].num();
            }
        }
        d.about = j[L"about"].str();
        d.lastTogether = j[L"lastTogether"].n;
        for (auto& x : j[L"links"].a) d.links.push_back({x[L"p"].str(), x[L"name"].str(), x[L"url"].str()});
        d.raids = j[L"raids"].num();
        d.raidMin = j[L"raidMin"].num();
        d.sperMin = j[L"sperMin"].num();
        if (j[L"together"].t) d.together = j[L"together"].num();
        d.togetherMin = j[L"togetherMin"].num();
        auto& w = j[L"week"].a;
        for (int i = 0; i < 7 && i < (int)w.size(); ++i) d.week[i] = w[i].num();
    } else if (jParseUtf8(out, j) && j[L"err"].t == 3) d.err = j[L"err"].str();
    else d.err = T(L"Не удалось загрузить профиль");
    return d;
}

static void frOpenProfile(const std::wstring& id) {
    pfShow();
    g_frProfId = id;
    g_frScroll = 0;
    accLock();
    g_pf = ProfData();
    accUnlock();
    std::wstring sid = id == L"me" ? L"" : id;
    accPush([sid]() {
        std::string out;
        int code = apiCall(L"POST", L"/a/profile", "{\"id\":\"" + u8(sid) + "\"}", &out);
        ProfData d = frParseProfile(code, out);
        accLock();
        if ((g_frProfId == L"me" && sid.empty()) || g_frProfId == sid) g_pf = d;
        accUnlock();
        accNotify();
    });
}

// мини-профиль при наведении на аватарку: данные профиля кэшируются на минуту
static std::map<std::wstring, std::pair<ULONGLONG, ProfData>> g_miniCache;
static std::wstring g_miniId;
static RectF g_miniR;
static void frMiniFetch(const std::wstring& id) {
    accLock();
    auto it = g_miniCache.find(id);
    bool need = it == g_miniCache.end() || GetTickCount64() - it->second.first > 60000;
    if (need) g_miniCache[id] = {GetTickCount64(), ProfData()};  // помечаем "грузится", чтобы не дергать сервер на каждое движение мыши
    accUnlock();
    if (!need) return;
    accPush([id]() {
        std::string out;
        int code = apiCall(L"POST", L"/a/profile", "{\"id\":\"" + u8(id) + "\"}", &out);
        ProfData d = frParseProfile(code, out);
        accLock();
        g_miniCache[id] = {GetTickCount64(), d};
        accUnlock();
        accNotify();
    });
}

static std::wstring frDate(double ms) {
    if (ms <= 0) return L"";
    static const wchar_t* mon[12] = {L"января", L"февраля", L"марта", L"апреля", L"мая", L"июня", L"июля", L"августа", L"сентября", L"октября", L"ноября", L"декабря"};
    static const wchar_t* monEn[12] = {L"January", L"February", L"March", L"April", L"May", L"June", L"July", L"August", L"September", L"October", L"November", L"December"};
    ULONGLONG ft = (ULONGLONG)(ms + 5 * 3600000.0) * 10000ULL + 116444736000000000ULL;  // время Астаны
    FILETIME f = {(DWORD)ft, (DWORD)(ft >> 32)};
    SYSTEMTIME st;
    FileTimeToSystemTime(&f, &st);
    wchar_t b[64];
    static const wchar_t* monDe[12] = {L"Januar", L"Februar", L"März", L"April", L"Mai", L"Juni", L"Juli", L"August", L"September", L"Oktober", L"November", L"Dezember"};
    if (g_lang == 2) swprintf(b, 64, L"%d. %ls %d", st.wDay, monDe[st.wMonth - 1], st.wYear);
    else if (g_lang == 1) swprintf(b, 64, L"%ls %d, %d", monEn[st.wMonth - 1], st.wDay, st.wYear);
    else swprintf(b, 64, L"%d %ls %d", st.wDay, mon[st.wMonth - 1], st.wYear);
    return b;
}

static std::wstring frHours(int min) {
    wchar_t b[32];
    if (min < 60) swprintf(b, 32, T(L"%d мин"), min);
    else swprintf(b, 32, T(L"%d ч"), min / 60);
    return b;
}

// значок привязки: скругленный квадрат цвета сервиса с буквой (настоящие логотипы - когда будут файлы из брендбуков)
// логотипы сервисов (из ресурсов 10-14, PNG с прозрачностью)
static Bitmap* brandLogo(const std::wstring& p) {
    static const wchar_t* ids[5] = {L"steam", L"discord", L"telegram", L"twitch", L"youtube"};
    static Bitmap* cache[5] = {};
    static bool tried[5] = {};
    for (int i = 0; i < 5; ++i) {
        if (p != ids[i]) continue;
        if (!tried[i]) {
            tried[i] = true;
            HRSRC r = FindResourceW(g_inst, MAKEINTRESOURCEW(10 + i), (LPCWSTR)RT_RCDATA);
            HGLOBAL gl = r ? LoadResource(g_inst, r) : nullptr;
            if (gl) {
                IStream* st = SHCreateMemStream((const BYTE*)LockResource(gl), SizeofResource(g_inst, r));
                if (st) {
                    Bitmap* b = Bitmap::FromStream(st);
                    st->Release();
                    if (b && b->GetLastStatus() == Ok) {  // копия - поток больше не нужен
                        Bitmap* c = new Bitmap(b->GetWidth(), b->GetHeight(), PixelFormat32bppPARGB);
                        { Graphics cg(c); cg.DrawImage(b, 0, 0, b->GetWidth(), b->GetHeight()); }
                        cache[i] = c;
                    }
                    delete b;
                }
            }
        }
        return cache[i];
    }
    return nullptr;
}
static Color brandColor(const std::wstring& p) {
    if (p == L"steam") return Color(255, 30, 110, 170);
    if (p == L"discord") return Color(255, 88, 101, 242);
    if (p == L"twitch") return Color(255, 145, 70, 255);
    if (p == L"youtube") return Color(255, 255, 0, 0);
    if (p == L"telegram") return Color(255, 42, 171, 238);
    return Color(255, 120, 130, 150);
}
// логотип в стиле программы: привязан - цветной, нет - серый и приглушенный; наведение - чуть растет и светится цветом сервиса
static void drawBrand(Graphics& g, const std::wstring& p, const RectF& r, float hov, bool on) {
    REAL grow = r.Width * 0.12f * hov;
    RectF rr(r.X - grow / 2, r.Y - grow / 2, r.Width + grow, r.Height + grow);
    if (hov > 0.01f) {  // мягкое свечение
        GraphicsPath gp;
        RectF gr(rr.X - rr.Width * 0.45f, rr.Y - rr.Height * 0.45f, rr.Width * 1.9f, rr.Height * 1.9f);
        gp.AddEllipse(gr);
        PathGradientBrush pb(&gp);
        Color bc = brandColor(p);
        Color mid((BYTE)(110 * hov), bc.GetR(), bc.GetG(), bc.GetB());
        pb.SetCenterColor(mid);
        Color edge(0, bc.GetR(), bc.GetG(), bc.GetB());
        int n = 1;
        pb.SetSurroundColors(&edge, &n);
        g.FillPath(&pb, &gp);
    }
    Bitmap* b = brandLogo(p);
    if (!b) return;
    InterpolationMode im = g.GetInterpolationMode();
    g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
    if (on) {
        g.DrawImage(b, rr);
    } else {
        REAL a = 0.45f + 0.35f * hov;
        ColorMatrix cm = {{{0.30f, 0.30f, 0.30f, 0, 0}, {0.59f, 0.59f, 0.59f, 0, 0}, {0.11f, 0.11f, 0.11f, 0, 0}, {0, 0, 0, a, 0}, {0, 0, 0, 0, 1}}};
        ImageAttributes ia;
        ia.SetColorMatrix(&cm);
        g.DrawImage(b, rr, 0, 0, (REAL)b->GetWidth(), (REAL)b->GetHeight(), UnitPixel, &ia);
    }
    g.SetInterpolationMode(im);
}
static void frLinkBadge(Graphics& g, const std::wstring& p, const RectF& r, float hov, bool on) {
    RectF rr(r.X - r.Width * 0.1f, r.Y - r.Height * 0.1f, r.Width * 1.2f, r.Height * 1.2f);
    drawBrand(g, p, rr, hov, on);
}

static void frSendCancel(const std::wstring& id);
static void frCancelBtn(Graphics& g, const Pal& P, const RectF& r, bool hot, Font* f);
static void frDrawMini(Graphics& g, const Pal& P, const std::vector<FrRow>& fr, REAL W0);
static void frFriendMenu(const std::wstring& id);
static void frRemoveFriend(const std::wstring& id, const std::wstring& nick);

static void frLayout(Graphics* g) {
    const Pal& P = pal();
    g_frHits.clear();
    Font fh(g_ffSemi, FS(19), g_semiStyle, UnitPixel), fb(g_ffUI, FS(13.5f), FontStyleRegular, UnitPixel),
        fs(g_ffUI, FS(12), FontStyleRegular, UnitPixel), fl(g_ffSemi, FS(12), g_semiStyle, UnitPixel),
        fbtn(g_ffSemi, FS(12.5f), g_semiStyle, UnitPixel), fn(g_ffSemi, FS(14), g_semiStyle, UnitPixel);
    // список друзей - шрифты и цвета из "Внешний вид -> Список друзей"
    FontFamily *lfn, *lfs, *lfh;
    INT lsn, lss, lsh;
    elemFamily(E_FL_NICK, lfn, lsn);
    elemFamily(E_FL_STAT, lfs, lss);
    elemFamily(E_FL_HEAD, lfh, lsh);
    auto lsz = [&](int e) { return FS(ELEM[e].baseSize * g_look[e].size / 100.0f); };
    Font fln(lfn, lsz(E_FL_NICK), lsn, UnitPixel), fls(lfs, lsz(E_FL_STAT), lss, UnitPixel), flh(lfh, lsz(E_FL_HEAD), lsh, UnitPixel);
    Color lNick = lookColor(E_FL_NICK), lHead = lookColor(E_FL_HEAD), lSame = lookColor(E_FL_SAME);
    bool lStatOwn = g_look[E_FL_STAT].hasColor != 0, lHeadOwn = g_look[E_FL_HEAD].hasColor != 0;
    REAL W0 = FS(FR_W), pad = FS(22);
    if (g) {
        {
            RECT crc;
            GetClientRect(g_frWnd, &crc);
            if (g_look[E_FL_BG].hasColor) {  // свой цвет фона - та же фактура (пятна и шум), но на этом цвете
                Pal P2 = P;
                Color c(g_look[E_FL_BG].color);
                P2.bg = Color(255, c.GetR(), c.GetG(), c.GetB());
                drawAppBg(*g, crc.right, crc.bottom, P2);
            } else drawAppBg(*g, crc.right, crc.bottom, P);
        }
        g_profDpi = g_frDpi;
        dlgChrome(*g, P, FR_W, FR_H, false, false);
    }
    // крестик - в любом режиме
    auto closeBtn = [&]() {
        RectF r(W0 - FS(44), FS(14), FS(30), FS(30));
        RectF rmax(r.X - FS(34), r.Y, r.Width, r.Height), rmin(rmax.X - FS(34), r.Y, r.Width, r.Height);
        frHit(r, FA_CLOSE);
        frHit(rmax, FA_MAX);
        frHit(rmin, FA_MIN);
        if (g) {
            bool hot = frIsHot(FA_CLOSE);
            if (hot) fillRound(*g, withA(P.bad, 200), r, FS(7));
            Pen x(hot ? Color(255, 255, 255, 255) : P.muted, FS(1.6f));
            x.SetStartCap(LineCapRound);
            x.SetEndCap(LineCapRound);
            REAL c = FS(5), cx = r.X + r.Width / 2, cy = r.Y + r.Height / 2;
            g->DrawLine(&x, cx - c, cy - c, cx + c, cy + c);
            g->DrawLine(&x, cx - c, cy + c, cx + c, cy - c);
            // развернуть: квадрат (или два, если уже развернуто)
            bool hm = frIsHot(FA_MAX);
            if (hm) fillRound(*g, withA(P.text, 24), rmax, FS(7));
            Pen mp(hm ? P.text : P.muted, FS(1.4f));
            REAL mx = rmax.X + rmax.Width / 2, my = rmax.Y + rmax.Height / 2, m = FS(5);
            if (g_frMax) {
                GraphicsPath a, b;
                roundPath(a, mx - m, my - m + FS(2.5f), m * 2 - FS(2.5f), m * 2 - FS(2.5f), FS(2));
                g->DrawPath(&mp, &a);
                g->DrawLine(&mp, mx - m + FS(2.5f), my - m, mx + m, my - m);
                g->DrawLine(&mp, mx + m, my - m, mx + m, my + m - FS(2.5f));
            } else {
                GraphicsPath a;
                roundPath(a, mx - m, my - m, m * 2, m * 2, FS(2.5f));
                g->DrawPath(&mp, &a);
            }
            // свернуть: черта
            bool hn = frIsHot(FA_MIN);
            if (hn) fillRound(*g, withA(P.text, 24), rmin, FS(7));
            Pen np(hn ? P.text : P.muted, FS(1.6f));
            np.SetStartCap(LineCapRound);
            np.SetEndCap(LineCapRound);
            REAL nx = rmin.X + rmin.Width / 2, ny = rmin.Y + rmin.Height / 2;
            g->DrawLine(&np, nx - FS(5), ny, nx + FS(5), ny);
        }
    };
    // сообщение - всплывает поверх низа окна на 6 секунд (рисуется последним, непрозрачно)
    auto drawMsg = [&]() {
        if (!g) return;
        accLock();
        std::wstring m = g_accMsg;
        bool bad = g_accMsgBad;
        bool fresh = g_accMsg[0] && GetTickCount64() - g_accMsgAt < 6000;
        accUnlock();
        if (!fresh) return;
        Color mc = bad ? P.bad : P.go;
        RectF box(pad, FS(FR_H - 56), W0 - 2 * pad, FS(40));
        fillRound(*g, Color(110, 0, 0, 0), RectF(box.X, box.Y + FS(3), box.Width, box.Height), FS(10));
        fillRound(*g, P.card, box, FS(10));
        fillRound(*g, withA(mc, P.dark ? 46 : 34), box, FS(10));
        strokeRound(*g, withA(mc, 170), 1.0f, box, FS(10));
        drawTextIn(*g, m.c_str(), &fs, mc, RectF(box.X + FS(14), box.Y, box.Width - FS(28), box.Height));
    };
    if (g_frEdCode) ShowWindow(g_frEdCode, SW_HIDE);  // ручная сверка кода больше не нужна - программа читает код сама

    bool logged = accLoggedIn();

    // шапка: аватарка (нажатие - мой профиль), ник, мой статус - как его видят друзья
    {
        std::wstring title, sub, myAv;
        accLock();
        myAv = g_accAvatar;
        if (logged) title = g_accNick.empty() ? std::wstring(T(L"загрузка...")) : g_accNick;
        else { title = T(L"Lockstep"); sub = T(L"вход не выполнен"); }
        accUnlock();
        if (g_accOffline && logged) sub = T(L"нет связи с сервером");
        if (logged) {
            FrRow me = frMe();
            me.nick = title;
            RectF av(pad, FS(16), FS(42), FS(42));
            Color sc = frRowColor(P, me);
            REAL tx = pad + FS(56);
            frHit(av, FA_PROFILE, L"me");  // профиль - только нажатием на аватарку
            if (g) {
                if (frIsHot(FA_PROFILE, L"me")) fillRound(*g, withA(P.text, 30), RectF(av.X - FS(3), av.Y - FS(3), av.Width + FS(6), av.Height + FS(6)), FS(10));
                frAvatar(*g, P, myAv, title, av, sub.empty() ? &sc : nullptr, false);
                REAL tw = W0 - tx - FS(126) - (me.idle && sub.empty() ? FS(24) : 0);  // до кнопок свернуть/развернуть/закрыть
                drawTextFit(*g, title.c_str(), &fh, P.text, RectF(tx, FS(13), tw, FS(24)), 0);
                if (me.idle && sub.empty()) drawZzz(*g, tx + min(tw, textW(*g, title.c_str(), &fh)) + FS(5), FS(26), FS(16), withA(P.muted, 200));
                if (sub.empty()) {
                    fillCircle(*g, sc, tx + FS(4), FS(38) + FS(17) / 2, FS(3.6f));
                    drawTextIn(*g, frStText(me).c_str(), &fs, sc, RectF(tx + FS(13), FS(38), FS(300), FS(17)));
                } else drawTextIn(*g, sub.c_str(), &fs, P.bad, RectF(tx, FS(38), FS(330), FS(17)));
            }
        } else if (g) {
            drawLogo(*g, pad, FS(20), FS(34));
            drawTextIn(*g, title.c_str(), &fh, P.text, RectF(pad + FS(46), FS(18), FS(330), FS(24)));
            drawTextIn(*g, sub.c_str(), &fs, P.muted, RectF(pad + FS(46), FS(41), FS(330), FS(18)));
        }
    }
    closeBtn();
    REAL y = FS(78);

    if (!logged) {
        if (g_frEdAdd) ShowWindow(g_frEdAdd, SW_HIDE);
        if (g) {
            drawTextIn(*g, T(L"Войдите, чтобы добавлять друзей"), &fn, P.text, RectF(pad, y + FS(10), W0 - 2 * pad, FS(24)));
            drawTextWrap(*g, T(L"Аккаунт Lockstep создается автоматически при первом входе. Пароль не нужен: вход подтверждается "
                                L"на сайте Steam или Discord, программа ваш пароль не видит.\n\nПосле входа можно привязать "
                                L"Twitch и YouTube, а друзья увидят, в игре ли вы и в одном ли вы рейде."),
                         &fb, P.muted, RectF(pad, y + FS(42), W0 - 2 * pad, FS(150)));
        }
        REAL by = y + FS(200);
        if (g_accLogging) {
            if (g) {
                wchar_t t[160];
                swprintf(t, 160, T(L"Подтвердите вход в браузере (%ls)..."), g_accPendingP.c_str());
                drawTextIn(*g, t, &fb, P.accent, RectF(pad, by, W0 - 2 * pad, FS(24)));
            }
            frBtn(g, P, RectF(pad, by + FS(34), FS(140), FS(36)), L"Отмена", FA_CANCEL, L"", 0, &fbtn);
        } else {
            frBtn(g, P, RectF(pad, by, W0 - 2 * pad, FS(42)), L"Войти через Steam", FA_LOGIN_STEAM, L"", 1, &fbtn);
            frBtn(g, P, RectF(pad, by + FS(52), W0 - 2 * pad, FS(42)), L"Войти через Discord", FA_LOGIN_DISCORD, L"", 0, &fbtn);
            if (g) {
                drawBrand(*g, L"steam", RectF(pad + FS(14), by + FS(10), FS(22), FS(22)), frIsHot(FA_LOGIN_STEAM) ? 1.0f : 0.0f, true);
                drawBrand(*g, L"discord", RectF(pad + FS(14), by + FS(52) + FS(10), FS(22), FS(22)), frIsHot(FA_LOGIN_DISCORD) ? 1.0f : 0.0f, true);
            }
        }
        drawMsg();
        return;
    }

    // верх: поле поиска среди друзей (кнопка "лупа+человек" внутри) и рядом кнопка "добавить друга" (человек+плюс).
    // Нажатие на "добавить" переключает поле в режим ввода ника: Enter или кнопка - отправить запрос, Esc - назад к поиску.
    REAL fH = FS(42);
    RectF addB(W0 - pad - fH, y, fH, fH);
    RectF box(pad, y, addB.X - FS(10) - pad, fH);
    RectF icoB(box.GetRight() - FS(4) - FS(34), box.Y + FS(4), FS(34), fH - FS(8));
    REAL edX = box.X + (g_frAddMode ? FS(38) : FS(16));
    std::wstring filter;
    if (g_frEdAdd) {
        int n = GetWindowTextLengthW(g_frEdAdd);
        if (n > 0) {
            filter.resize(n + 1);
            GetWindowTextW(g_frEdAdd, &filter[0], n + 1);
            filter.resize(n);
            for (auto& c : filter) c = towlower(c);
        }
    }
    bool hasText = !filter.empty();
    if (g_frAddMode) filter.clear();  // в режиме добавления список не фильтруем
    bool focus = GetFocus() == g_frEdAdd;
    // человечек: голова и плечи
    auto person = [&](REAL cx, REAL cy, REAL sz, const Color& c, REAL wpx) {
        Pen pn(c, wpx);
        pn.SetStartCap(LineCapRound);
        pn.SetEndCap(LineCapRound);
        REAL hr = sz * 0.22f;
        g->DrawEllipse(&pn, cx - hr, cy - sz * 0.5f, hr * 2, hr * 2);
        g->DrawArc(&pn, cx - sz * 0.42f, cy + sz * 0.04f, sz * 0.84f, sz * 0.84f, 200, 140);
    };
    if (g) {
        // поле: простое и плоское - ровная заливка (тот же цвет, что под текстом ввода), без рамки;
        // в фокусе или при добавлении - тонкая рамка акцента
        bool lit = focus || g_frAddMode;
        fillRound(*g, P.chip, box, FS(12));
        if (lit) strokeRound(*g, withA(P.accent, 200), FS(1.2f), box, FS(12));
        if (g_frAddMode) {  // режим добавления - "+" акцентом слева
            Pen pp(P.accent, FS(1.6f));
            pp.SetStartCap(LineCapRound);
            pp.SetEndCap(LineCapRound);
            REAL cx = box.X + FS(21), cy = box.Y + box.Height / 2;
            g->DrawLine(&pp, cx - FS(5), cy, cx + FS(5), cy);
            g->DrawLine(&pp, cx, cy - FS(5), cx, cy + FS(5));
        }
        if (g_frEdAdd && GetWindowTextLengthW(g_frEdAdd) == 0) {
            const wchar_t* ph = g_frAddMode ? T(L"Ник друга и Enter") : T(L"Поиск друзей");
            drawTextIn(*g, ph, &fb, withA(P.muted, focus ? 140 : 175), RectF(edX, box.Y, icoB.X - edX - FS(6), box.Height));
        }
    }
    if (g_frEdAdd)
        SetWindowPos(g_frEdAdd, nullptr, (int)edX, (int)(box.Y + (box.Height - FS(20)) / 2), (int)(icoB.X - FS(6) - edX), (int)FS(20),
                     SWP_NOZORDER | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    // кнопка внутри поля: поиск - "лупа+человек" (с текстом - крестик "очистить"), добавление - стрелка "отправить"
    frHit(icoB, FA_SEARCH);
    if (g) {
        bool hot = frIsHot(FA_SEARCH);
        REAL cx = icoB.X + icoB.Width / 2, cy = icoB.Y + icoB.Height / 2;
        if (g_frAddMode) {  // стрелка "отправить": горит акцентом, когда ник введен
            Pen ap(hasText ? (hot ? P.text : P.accent) : withA(P.muted, 150), FS(1.8f));
            ap.SetStartCap(LineCapRound);
            ap.SetEndCap(LineCapRound);
            g->DrawLine(&ap, cx - FS(6), cy, cx + FS(6), cy);
            g->DrawLine(&ap, cx + FS(1.5f), cy - FS(4.5f), cx + FS(6), cy);
            g->DrawLine(&ap, cx + FS(1.5f), cy + FS(4.5f), cx + FS(6), cy);
        } else {
            Color ic = hot ? P.text : withA(P.muted, 220);
            if (hasText) {
                Pen xp(ic, FS(1.6f));
                xp.SetStartCap(LineCapRound);
                xp.SetEndCap(LineCapRound);
                g->DrawLine(&xp, cx - FS(4.5f), cy - FS(4.5f), cx + FS(4.5f), cy + FS(4.5f));
                g->DrawLine(&xp, cx - FS(4.5f), cy + FS(4.5f), cx + FS(4.5f), cy - FS(4.5f));
            } else {  // человек, поверх справа снизу - лупа
                person(cx - FS(3), cy - FS(1), FS(15), ic, FS(1.5f));
                REAL mx = cx + FS(4), my = cy + FS(2.5f), mr = FS(4.2f);
                {   // "вырез" под лупой цветом поля, чтобы линии не путались
                    SolidBrush cut(P.chip);
                    g->FillEllipse(&cut, mx - mr - FS(1.6f), my - mr - FS(1.6f), (mr + FS(1.6f)) * 2, (mr + FS(1.6f)) * 2);
                }
                Pen mp(ic, FS(1.5f));
                mp.SetStartCap(LineCapRound);
                mp.SetEndCap(LineCapRound);
                g->DrawEllipse(&mp, mx - mr, my - mr, mr * 2, mr * 2);
                g->DrawLine(&mp, mx + mr * 0.72f, my + mr * 0.72f, mx + mr * 0.72f + FS(3.2f), my + mr * 0.72f + FS(3.2f));
            }
        }
    }
    // кнопка "добавить друга": человек и плюс; в режиме добавления - акцентная, повторное нажатие - назад к поиску
    frHit(addB, FA_ADD);
    if (g) {
        bool hot = frIsHot(FA_ADD);
        // плоская кнопка: обычная - как поле, при наведении чуть светлее; режим добавления - залита акцентом
        premiumBtn(*g, P, addB, FS(12), g_frAddMode ? 1 : 0, hot ? 1.0f : 0.0f);
        Color ic = hot || g_frAddMode ? CARBON_TEXT : withA(CARBON_TEXT, 215);
        REAL cx = addB.X + addB.Width / 2, cy = addB.Y + addB.Height / 2;
        person(cx - FS(2.5f), cy + FS(0.5f), FS(16), ic, FS(1.6f));
        Pen pp(ic, FS(1.7f));
        pp.SetStartCap(LineCapRound);
        pp.SetEndCap(LineCapRound);
        REAL px = cx + FS(7), py = cy - FS(5);
        g->DrawLine(&pp, px - FS(3.5f), py, px + FS(3.5f), py);
        g->DrawLine(&pp, px, py - FS(3.5f), px, py + FS(3.5f));
    }
    y += FS(56);

    // список: прокручиваемая область
    REAL listTop = y, listBot = FS(FR_H) - FS(14);
    g_frViewH = listBot - listTop;
    if (g) {
        Region clip(RectF(0, listTop, W0, listBot - listTop));
        g->SetClip(&clip);
    }
    REAL ly = listTop - g_frScroll;
    REAL W = W0 - 2 * pad;
    g_miniId.clear();
    auto vis = [&](const RectF& r) { return r.GetBottom() > listTop && r.Y < listBot; };
    auto clipHit = [&](RectF r) {
        if (r.Y < listTop) { r.Height -= listTop - r.Y; r.Y = listTop; }
        if (r.GetBottom() > listBot) r.Height = listBot - r.Y;
        return r;
    };
    // заголовок группы: нажатие - свернуть/развернуть
    auto section = [&](int key, const wchar_t* title, int n, const Color* col) {
        RectF hr(pad, ly, W, FS(24));
        bool col_ = g_frCollapsed[key];
        if (vis(hr)) {
            frHit(clipHit(hr), FA_SECTION, std::to_wstring(key));
            if (g) {
                if (frIsHot(FA_SECTION, std::to_wstring(key))) fillRound(*g, withA(P.text, 12), hr, FS(6));
                std::wstring t = T(title);
                drawTextIn(*g, t.c_str(), &flh, lHeadOwn ? lHead : col ? *col : P.muted, RectF(hr.X + FS(2), hr.Y, FS(260), hr.Height));
                wchar_t nb[16];
                swprintf(nb, 16, L"%d", n);
                drawTextIn(*g, nb, &flh, withA(lHeadOwn ? lHead : P.muted, 170), RectF(hr.X + FS(2) + textW(*g, t.c_str(), &flh) + FS(7), hr.Y, FS(40), hr.Height));
                Pen cp(withA(P.muted, 200), FS(1.5f));
                REAL sx = hr.GetRight() - FS(12), sy = hr.Y + hr.Height / 2;
                if (col_) { g->DrawLine(&cp, sx - FS(2.5f), sy - FS(4), sx + FS(1.5f), sy); g->DrawLine(&cp, sx + FS(1.5f), sy, sx - FS(2.5f), sy + FS(4)); }
                else { g->DrawLine(&cp, sx - FS(4), sy - FS(2), sx, sy + FS(2)); g->DrawLine(&cp, sx, sy + FS(2), sx + FS(4), sy - FS(2)); }
            }
        }
        ly += FS(28);
        return !col_;
    };
    auto match = [&](const FrRow& r) {
        if (filter.empty()) return true;
        std::wstring n = r.nick;
        for (auto& c : n) c = towlower(c);
        return n.find(filter) != std::wstring::npos;
    };

    accLock();
    std::vector<FrRow> fr = g_fr, in = g_frIn, out = g_frOut, sug = g_frSug;
    accUnlock();

    // запросы в друзья - плашки сверху
    for (auto& r : in) {
        if (!match(r)) continue;
        RectF rr(pad, ly, W, FS(50));
        if (g && vis(rr)) {
            fillRound(*g, withA(P.accent, P.dark ? 26 : 20), rr, FS(12));
            strokeRound(*g, withA(P.accent, 90), 1.0f, rr, FS(12));
            frAvatar(*g, P, r.av, r.nick, RectF(rr.X + FS(10), rr.Y + FS(10), FS(30), FS(30)), nullptr, false);
            drawTextIn(*g, r.nick.c_str(), &fn, P.text, RectF(rr.X + FS(50), rr.Y + FS(6), FS(170), FS(20)));
            drawTextIn(*g, T(L"хочет добавить вас в друзья"), &fs, P.muted, RectF(rr.X + FS(50), rr.Y + FS(25), FS(190), FS(17)));
        }
        frBtn(g, P, RectF(rr.GetRight() - FS(10) - FS(34), rr.Y + FS(10), FS(34), FS(30)), L"✕", FA_DECLINE, r.id, 0, &fbtn, true, listTop, listBot);
        frBtn(g, P, RectF(rr.GetRight() - FS(10) - FS(34) - FS(8) - FS(92), rr.Y + FS(10), FS(92), FS(30)), L"Принять", FA_ACCEPT, r.id, 1, &fbtn, true, listTop, listBot);
        ly += FS(58);
    }
    if (!in.empty()) ly += FS(4);

    // строка друга: аватарка - профиль, "⋯" (или правая кнопка) - меню, строку можно перетащить в избранные
    auto row = [&](const FrRow& r) {
        RectF rr(pad, ly, W, FS(52));
        if (vis(rr)) {
            frHit(clipHit(rr), FA_ROW, r.id);
            RectF mb(rr.GetRight() - FS(40), rr.Y + FS(12), FS(30), FS(28));
            RectF avr(rr.X + FS(10), rr.Y + FS(9), FS(34), FS(34));
            bool hot = !g_frDragging && (frIsHot(FA_ROW, r.id) || frIsHot(FA_MENU, r.id) || frIsHot(FA_AVATAR, r.id));
            frHit(clipHit(mb), FA_MENU, r.id);  // всегда в списке - номера не сдвигаются, обводка не дергается
            frHit(clipHit(avr), FA_AVATAR, r.id);
            bool dragged = g_frDragging && g_frDragId == r.id;
            if (frIsHot(FA_AVATAR, r.id) && !g_frDragging) {
                g_miniId = r.id;
                g_miniR = avr;
                if (g) frMiniFetch(r.id);
            }
            if (g && dragged) {  // место, откуда тащим - пустая рамка
                Pen dp(withA(P.muted, 120), 1.0f);
                dp.SetDashStyle(DashStyleDash);
                GraphicsPath pp;
                roundPath(pp, rr.X + 0.5f, rr.Y + 0.5f, rr.Width - 1, rr.Height - 1, FS(12));
                g->DrawPath(&dp, &pp);
            }
            if (g && !dragged) {
                Color gold = lSame;
                if (frIsHot(FA_AVATAR, r.id)) fillRound(*g, withA(P.text, 30), RectF(avr.X - FS(3), avr.Y - FS(3), avr.Width + FS(6), avr.Height + FS(6)), FS(9));
                if (r.same) {
                    fillRound(*g, withA(gold, P.dark ? 26 : 30), rr, FS(12));
                    strokeRound(*g, withA(gold, 140), 1.0f, rr, FS(12));
                } else if (hot) glassCard(*g, P, rr, FS(12), P.dark ? 150 : 220);
                Color sc = r.same ? lSame : frRowColor(P, r);
                frAvatar(*g, P, r.av, r.nick, RectF(rr.X + FS(10), rr.Y + FS(9), FS(34), FS(34)), r.st ? &sc : nullptr, !r.st);
                REAL nx = rr.X + FS(56);
                REAL nickW = rr.GetRight() - FS(48) - nx - (frIsFav(r.id) ? FS(20) : 0) - (r.idle ? FS(22) : 0);  // ник - до кнопки «⋯», с местом под звездочку и zzz
                if (frIsFav(r.id)) {  // звездочка у избранных
                    REAL sx = nx + min(nickW, textW(*g, r.nick.c_str(), &fln)) + FS(6);
                    if (r.idle) sx += FS(22);
                    drawStar(*g, sx, rr.Y + FS(9), FS(11), FR_GOLD);
                }
                drawTextFit(*g, r.nick.c_str(), &fln, r.st ? lNick : withA(lNick, 150), RectF(nx, rr.Y + FS(6), nickW, FS(21)), 0);
                if (r.idle) drawZzz(*g, nx + min(nickW, textW(*g, r.nick.c_str(), &fln)) + FS(5), rr.Y + FS(17), FS(14), withA(P.muted, 200));
                Color tc = r.st ? sc : withA(P.muted, 190);
                fillCircle(*g, tc, nx + FS(3.5f), rr.Y + FS(27) + FS(17) / 2, FS(3.3f));
                drawTextIn(*g, frStText(r).c_str(), &fls, lStatOwn && r.st && !r.same ? Color(g_look[E_FL_STAT].color) : tc,
                           RectF(nx + FS(12), rr.Y + FS(27), W - FS(110), FS(17)));
                if (hot) {
                    if (frIsHot(FA_MENU, r.id)) fillRound(*g, withA(P.text, 24), mb, FS(7));
                    for (int k = 0; k < 3; ++k) fillCircle(*g, P.text, mb.X + mb.Width / 2 - FS(7) + k * FS(7), mb.Y + mb.Height / 2, FS(1.9f));
                }
            }
        }
        ly += FS(56);
    };

    // избранные - в самом верху; пустая плашка "перетащите сюда", пока не скрыта; во время перетаскивания - всегда
    {
        std::vector<const FrRow*> favRows;
        for (auto& id : g_frFav)
            for (auto& r : fr)
                if (r.id == id && match(r)) favRows.push_back(&r);
        REAL zTop = ly;
        bool showEmpty = favRows.empty() && filter.empty() && (g_frFavHint || g_frDragging);
        if (!favRows.empty()) {
            Color gold = FR_GOLD;
            if (section(6, L"ИЗБРАННЫЕ", (int)favRows.size(), &gold))
                for (auto* r : favRows) row(*r);
            ly += FS(4);
        } else if (showEmpty) {
            RectF zb(pad, ly, W, FS(58));
            if (g && vis(zb)) {
                bool over = g_frDragging && g_frFavZone.Contains(g_frDragX, g_frDragY);
                fillRound(*g, withA(over ? FR_GOLD : P.accent, (BYTE)(over ? 40 : (P.dark ? 14 : 10))), zb, FS(12));
                Pen dp(withA(over ? FR_GOLD : P.accent, over ? 230 : 130), FS(1.2f));
                dp.SetDashStyle(DashStyleDash);
                GraphicsPath zp;
                roundPath(zp, zb.X + 0.5f, zb.Y + 0.5f, zb.Width - 1, zb.Height - 1, FS(12));
                g->DrawPath(&dp, &zp);
                drawStar(*g, zb.X + FS(16), zb.Y + zb.Height / 2 - FS(7), FS(14), withA(FR_GOLD, over ? 255 : 200));
                drawTextIn(*g, T(L"Перетащите сюда избранных друзей"), &fl, over ? FR_GOLD : P.accent,
                           RectF(zb.X + FS(40), zb.Y + FS(10), zb.Width - FS(110), FS(20)));
                drawTextIn(*g, T(L"или правая кнопка по другу - «В избранное»"), &fs, P.muted,
                           RectF(zb.X + FS(40), zb.Y + FS(29), zb.Width - FS(110), FS(18)));
            }
            if (!g_frDragging)
                frBtn(g, P, RectF(zb.GetRight() - FS(10) - FS(62), zb.Y + (zb.Height - FS(26)) / 2, FS(62), FS(26)), L"Ясно", FA_FAVHINT, L"", 0, &fs,
                      true, listTop, listBot);
            ly += FS(66);
        } else if (g_frDragging) {
            ly += 0;
        }
        g_frFavZone = RectF(pad, max(listTop, zTop), W, max(FS(30), ly - zTop));
        if (g && g_frDragging && !favRows.empty() && g_frFavZone.Contains(g_frDragX, g_frDragY) && !frIsFav(g_frDragId))
            strokeRound(*g, withA(FR_GOLD, 220), FS(1.5f), g_frFavZone, FS(12));
    }

    // группы
    struct Grp { int key; const wchar_t* title; std::vector<const FrRow*> rows; bool gold; };
    Grp grps[4] = {{0, L"ИГРАЮТ С ТОБОЙ", {}, true}, {1, L"В ИГРЕ", {}, false}, {2, L"В СЕТИ", {}, false}, {3, L"НЕ В СЕТИ", {}, false}};
    for (auto& r : fr) {
        if (!match(r) || frIsFav(r.id)) continue;  // избранные - только в своей группе
        grps[r.same ? 0 : r.st == 2 ? 1 : r.st == 1 ? 2 : 3].rows.push_back(&r);
    }
    // пусто: друзей нет вовсе или поиск никого не нашел. Высота - по реальному тексту (узкое окно - больше строк)
    bool noneFound = !fr.empty() && !filter.empty() && std::none_of(fr.begin(), fr.end(), [&](const FrRow& r) { return match(r); });
    if (fr.empty() || noneFound) {
        const wchar_t* et = T(fr.empty() ? L"Пока никого. Нажмите кнопку с человечком и плюсом справа сверху и найдите друга по нику - он увидит запрос у себя."
                                         : L"Среди друзей никого с таким ником. Чтобы найти нового игрока, нажмите кнопку с человечком и плюсом.");
        REAL th = FS(44);
        if (g) {
            StringFormat sf;
            RectF br;
            g->MeasureString(et, -1, &fb, RectF(0, 0, W, FS(400)), &sf, &br);
            th = br.Height + FS(4);
        } else {
            HDC dc = GetDC(nullptr);
            {
                Graphics mg(dc);
                StringFormat sf;
                RectF br;
                mg.MeasureString(et, -1, &fb, RectF(0, 0, W, FS(400)), &sf, &br);
                th = br.Height + FS(4);
            }
            ReleaseDC(nullptr, dc);
        }
        if (g && vis(RectF(pad, ly, W, th))) drawTextWrap(*g, et, &fb, P.muted, RectF(pad, ly, W, th));
        ly += th + FS(8);
    }
    for (auto& gr : grps) {
        if (gr.rows.empty()) continue;
        Color gold = frStColor(P, 2, 1);
        if (section(gr.key, gr.title, (int)gr.rows.size(), gr.gold ? &gold : nullptr))
            for (auto* r : gr.rows) row(*r);
        ly += FS(4);
    }
    // исходящие запросы
    std::vector<const FrRow*> outF;
    for (auto& r : out) if (match(r)) outF.push_back(&r);
    if (!outF.empty() && section(4, L"ОЖИДАЮТ ОТВЕТА", (int)outF.size(), nullptr)) {
        for (auto* r : outF) {
            RectF rr(pad, ly, W, FS(46));
            if (g && vis(rr)) {
                frAvatar(*g, P, r->av, r->nick, RectF(rr.X + FS(10), rr.Y + FS(7), FS(32), FS(32)), nullptr, true);
                drawTextIn(*g, r->nick.c_str(), &fn, P.muted, RectF(rr.X + FS(54), rr.Y, FS(200), rr.Height));
            }
            frBtn(g, P, RectF(rr.GetRight() - FS(8) - FS(100), rr.Y + FS(8), FS(100), FS(30)), L"Отменить", FA_CANCELREQ, r->id, 0, &fbtn, true, listTop, listBot);
            ly += FS(50);
        }
        ly += FS(4);
    }
    // подсказки из Steam
    std::vector<const FrRow*> sugF;
    for (auto& r : sug) if (match(r)) sugF.push_back(&r);
    if (!sugF.empty() && section(5, L"ДРУЗЬЯ ИЗ STEAM С LOCKSTEP", (int)sugF.size(), nullptr)) {
        for (auto* r : sugF) {
            RectF rr(pad, ly, W, FS(46));
            if (g && vis(rr)) {
                std::wstring t = r->nick + (r->extra.empty() || r->extra == r->nick ? L"" : L"  (" + r->extra + L")");
                frAvatar(*g, P, r->av, r->nick, RectF(rr.X + FS(10), rr.Y + FS(7), FS(32), FS(32)), nullptr, false);
                drawTextIn(*g, t.c_str(), &fb, P.text, RectF(rr.X + FS(54), rr.Y, FS(230), rr.Height));
            }
            frBtn(g, P, RectF(rr.GetRight() - FS(8) - FS(100), rr.Y + FS(8), FS(100), FS(30)), L"Добавить", FA_SUGADD, r->nick, 1, &fbtn, true, listTop, listBot);
            ly += FS(50);
        }
    }
    g_frContentH = (int)(ly + g_frScroll - listTop);
    if (g) g->ResetClip();
    // полоса прокрутки
    REAL viewH = listBot - listTop;
    if (g && g_frContentH > viewH) {
        REAL th = max(FS(30), viewH * viewH / g_frContentH);
        REAL ty = listTop + (viewH - th) * g_frScroll / (g_frContentH - viewH);
        fillRound(*g, withA(P.muted, 110), RectF(W0 - FS(9), ty, FS(4), th), FS(2));
    }
    // перетаскиваемый друг - полупрозрачная карточка у курсора
    if (g && g_frDragging) {
        for (auto& r : fr)
            if (r.id == g_frDragId) {
                RectF dr(g_frDragX - FS(40), g_frDragY - FS(20), min(W, FS(300)), FS(40));
                fillRound(*g, Color(90, 0, 0, 0), RectF(dr.X, dr.Y + FS(3), dr.Width, dr.Height), FS(10));
                glassCard(*g, P, dr, FS(10), 235);
                strokeRound(*g, withA(FR_GOLD, 160), 1.0f, dr, FS(10));
                frAvatar(*g, P, r.av, r.nick, RectF(dr.X + FS(8), dr.Y + FS(6), FS(28), FS(28)), nullptr, !r.st);
                drawTextIn(*g, r.nick.c_str(), &fn, P.text, RectF(dr.X + FS(44), dr.Y, dr.Width - FS(52), dr.Height));
                break;
            }
    }
    if (g && !g_miniId.empty()) frDrawMini(*g, P, fr, W0);
    drawMsg();
}


// ---------- свои всплывающие меню и подтверждения в стиле программы ----------
struct PopItem { std::wstring text; wchar_t icon = 0; bool danger = false, disabled = false, sep = false; };
static struct {
    int kind = 0;  // 1 меню, 2 подтверждение
    std::vector<PopItem> items;
    std::wstring title, text, ok;
    bool danger = false;
    int hot = -1, result = -1;
    bool done = false;
    std::vector<RectF> hits;
} g_pop;

static REAL popItemH() { return FS(34); }

static void popPaint(HWND w, Graphics& g) {
    const Pal& P = pal();
    RECT rc;
    GetClientRect(w, &rc);
    RectF all(0, 0, (REAL)rc.right, (REAL)rc.bottom);
    drawAppBg(g, (int)all.Width, (int)all.Height, P);
    glassCard(g, P, RectF(0.5f, 0.5f, all.Width - 1, all.Height - 1), FS(10), P.dark ? 150 : 220);
    Font fi(g_ffSemi, FS(13), g_semiStyle, UnitPixel), ft(g_ffSemi, FS(15.5f), g_semiStyle, UnitPixel),
        fb(g_ffUI, FS(13), FontStyleRegular, UnitPixel);
    Font* ico = g_ffIcon ? new Font(g_ffIcon, FS(13), FontStyleRegular, UnitPixel) : nullptr;
    g_pop.hits.clear();
    if (g_pop.kind == 1) {
        REAL y = FS(6);
        for (size_t i = 0; i < g_pop.items.size(); ++i) {
            auto& it = g_pop.items[i];
            if (it.sep) {
                g_pop.hits.push_back(RectF());
                fillRound(g, P.border, RectF(FS(12), y + FS(4), all.Width - FS(24), 1), 0);
                y += FS(9);
                continue;
            }
            RectF r(FS(6), y, all.Width - FS(12), popItemH());
            g_pop.hits.push_back(r);
            bool hot = (int)i == g_pop.hot && !it.disabled;
            if (hot) fillRound(g, it.danger ? withA(P.bad, 40) : P.hover, r, FS(7));
            Color c = it.disabled ? withA(P.muted, 140) : it.danger ? P.bad : P.text;
            if (it.icon && ico) drawIcon(g, it.icon, L"", ico, &fi, it.disabled ? c : (it.danger ? P.bad : P.muted), RectF(r.X + FS(8), r.Y, FS(20), r.Height));
            drawTextIn(g, it.text.c_str(), &fi, c, RectF(r.X + FS(36), r.Y, r.Width - FS(44), r.Height));
            y += popItemH();
        }
    } else {
        REAL pad = FS(22);
        drawTextIn(g, g_pop.title.c_str(), &ft, P.text, RectF(pad, FS(18), all.Width - pad * 2, FS(24)));
        RectF tr(pad, FS(48), all.Width - pad * 2, all.Height - FS(48) - FS(70));
        SolidBrush tb(P.muted);
        StringFormat sf;
        g.DrawString(g_pop.text.c_str(), -1, &fb, tr, &sf, &tb);
        REAL bw = FS(120), bh = FS(36), by = all.Height - FS(18) - bh;
        RectF ok(all.Width - pad - bw, by, bw, bh), no(all.Width - pad - bw * 2 - FS(10), by, bw, bh);
        g_pop.hits.push_back(no);
        g_pop.hits.push_back(ok);
        premiumBtn(g, P, no, FS(9), 0, g_pop.hot == 0 ? 1.0f : 0.0f);
        drawTextIn(g, T(L"Отмена"), &fi, CARBON_TEXT, no, 1);
        premiumBtn(g, P, ok, FS(9), 1, g_pop.hot == 1 ? 1.0f : 0.0f, g_pop.danger ? P.bad : Color(0, 0, 0, 0));
        drawTextIn(g, g_pop.ok.c_str(), &fi, CARBON_TEXT, ok, 1);
    }
    delete ico;
}

static LRESULT CALLBACK popProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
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
            popPaint(w, g);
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
        REAL x = (short)LOWORD(lp), y = (short)HIWORD(lp);
        int h = -1;
        for (size_t i = 0; i < g_pop.hits.size(); ++i)
            if (g_pop.hits[i].Contains(x, y)) h = (int)i;
        if (g_pop.kind == 1 && h >= 0 && (g_pop.items[h].sep || g_pop.items[h].disabled)) h = -1;
        if (h != g_pop.hot) { g_pop.hot = h; InvalidateRect(w, nullptr, FALSE); }
        SetCursor(LoadCursor(nullptr, h >= 0 ? IDC_HAND : IDC_ARROW));
        TRACKMOUSEEVENT t = {sizeof(t), TME_LEAVE, w, 0};
        TrackMouseEvent(&t);
        return 0;
    }
    case WM_MOUSELEAVE:
        if (g_pop.hot != -1) { g_pop.hot = -1; InvalidateRect(w, nullptr, FALSE); }
        return 0;
    case WM_LBUTTONUP:
        if (g_pop.hot >= 0) {
            g_pop.result = g_pop.kind == 1 ? g_pop.hot : (g_pop.hot == 1 ? 1 : 0);
            g_pop.done = true;
        }
        return 0;
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE) { g_pop.result = -1; g_pop.done = true; }
        if (wp == VK_RETURN && g_pop.kind == 2) { g_pop.result = 1; g_pop.done = true; }
        return 0;
    case WM_ACTIVATE:
        if (LOWORD(wp) == WA_INACTIVE && g_pop.kind == 1) g_pop.done = true;  // меню закрывается кликом мимо
        return 0;
    case WM_CLOSE:
        g_pop.done = true;
        return 0;
    }
    return DefWindowProcW(w, msg, wp, lp);
}

static int popRun(HWND owner, int x, int y, int w, int h) {
    static bool reg = false;
    if (!reg) {
        WNDCLASSW wc = {};
        wc.lpfnWndProc = popProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = L"ArcSyncPopup_horr1zzon";
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
        wc.style = CS_DROPSHADOW;
        RegisterClassW(&wc);
        reg = true;
    }
    // не вылезать за экран
    HMONITOR mon = MonitorFromPoint(POINT{x, y}, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi = {sizeof(mi)};
    GetMonitorInfoW(mon, &mi);
    if (x + w > mi.rcWork.right) x = mi.rcWork.right - w;
    if (y + h > mi.rcWork.bottom) y = mi.rcWork.bottom - h;
    if (x < mi.rcWork.left) x = mi.rcWork.left;
    if (y < mi.rcWork.top) y = mi.rcWork.top;
    g_pop.hot = -1;
    g_pop.result = -1;
    g_pop.done = false;
    HWND pw = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"ArcSyncPopup_horr1zzon", L"Lockstep", WS_POPUP,
                              x, y, w, h, owner, nullptr, GetModuleHandleW(nullptr), nullptr);
    DWORD corner = 2;  // скругленные углы Windows 11
    DwmSetWindowAttribute(pw, 33, &corner, sizeof(corner));
    BOOL dark = pal().dark;
    DwmSetWindowAttribute(pw, 20, &dark, sizeof(dark));
    if (g_pop.kind == 2 && owner) EnableWindow(owner, FALSE);
    ShowWindow(pw, SW_SHOW);
    SetForegroundWindow(pw);
    MSG m;
    while (!g_pop.done && GetMessageW(&m, nullptr, 0, 0)) {
        if (m.message == WM_QUIT) { PostQuitMessage((int)m.wParam); break; }
        // клик в окне-владельце, пока открыто меню - закрываем меню
        if (g_pop.kind == 1 && (m.message == WM_LBUTTONDOWN || m.message == WM_RBUTTONDOWN || m.message == WM_NCLBUTTONDOWN) && m.hwnd != pw) {
            g_pop.done = true;
            break;
        }
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    if (g_pop.kind == 2 && owner) EnableWindow(owner, TRUE);
    DestroyWindow(pw);
    if (owner) SetForegroundWindow(owner);
    return g_pop.result;
}

// меню в стиле программы у курсора; вернет индекс пункта или -1
static int appMenu(HWND owner, const std::vector<PopItem>& items) {
    g_pop.kind = 1;
    g_pop.items = items;
    int h = (int)FS(12);
    for (auto& it : items) h += it.sep ? (int)FS(9) : (int)popItemH();
    int w = (int)FS(240);
    POINT pt;
    GetCursorPos(&pt);
    return popRun(owner, pt.x + 2, pt.y + 2, w, h);
}

// Меню правой кнопки у полей ввода - в стиле программы вместо стандартного меню Windows.
// Подключается к каждому полю через edMenu(); работает и с клавиши меню / Shift+F10.
static LRESULT CALLBACK edMenuProc(HWND w, UINT m, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR) {
    if (m == WM_CONTEXTMENU) {
        SetFocus(w);
        DWORD a = 0, b = 0;
        SendMessageW(w, EM_GETSEL, (WPARAM)&a, (LPARAM)&b);
        LONG_PTR st = GetWindowLongPtrW(w, GWL_STYLE);
        bool sel = b > a, ro = (st & ES_READONLY) != 0, pw = (st & ES_PASSWORD) != 0;
        bool undo = SendMessageW(w, EM_CANUNDO, 0, 0) != 0, clip = IsClipboardFormatAvailable(CF_UNICODETEXT) != 0;
        std::vector<PopItem> it(8);
        it[0].text = T(L"Отменить");     it[0].disabled = ro || !undo;
        it[1].sep = true;
        it[2].text = T(L"Вырезать");     it[2].disabled = ro || !sel || pw;
        it[3].text = T(L"Копировать");   it[3].disabled = !sel || pw;
        it[4].text = T(L"Вставить");     it[4].disabled = ro || !clip;
        it[5].text = T(L"Удалить");      it[5].disabled = ro || !sel;
        it[6].sep = true;
        it[7].text = T(L"Выделить все"); it[7].disabled = GetWindowTextLengthW(w) == 0;
        int r = appMenu(GetAncestor(w, GA_ROOT), it);
        if (IsWindow(w)) {
            SetFocus(w);
            switch (r) {
            case 0: SendMessageW(w, WM_UNDO, 0, 0); break;
            case 2: SendMessageW(w, WM_CUT, 0, 0); break;
            case 3: SendMessageW(w, WM_COPY, 0, 0); break;
            case 4: SendMessageW(w, WM_PASTE, 0, 0); break;
            case 5: SendMessageW(w, WM_CLEAR, 0, 0); break;
            case 7: SendMessageW(w, EM_SETSEL, 0, -1); break;
            }
        }
        return 0;
    }
    if (m == WM_NCDESTROY) RemoveWindowSubclass(w, edMenuProc, id);
    return DefSubclassProc(w, m, wp, lp);
}
static void edMenu(HWND ed) {
    if (ed) SetWindowSubclass(ed, edMenuProc, 77, 0);
}

// подтверждение в стиле программы по центру окна-владельца
static bool appConfirm(HWND owner, const std::wstring& title, const std::wstring& text, const std::wstring& ok, bool danger) {
    g_pop.kind = 2;
    g_pop.title = title;
    g_pop.text = text;
    g_pop.ok = ok;
    g_pop.danger = danger;
    int w = (int)FS(380), h = (int)FS(170);
    RECT r = {0, 0, 0, 0};
    if (owner) GetWindowRect(owner, &r);
    else SystemParametersInfoW(SPI_GETWORKAREA, 0, &r, 0);
    return popRun(owner, (r.left + r.right - w) / 2, (r.top + r.bottom - h) / 2, w, h) == 1;
}

static void frRepaint() {
    if (g_frWnd) InvalidateRect(g_frWnd, nullptr, FALSE);
}

static void frDoAdd() {
    wchar_t n[64];
    GetWindowTextW(g_frEdAdd, n, 64);
    std::wstring nick = n;
    while (!nick.empty() && nick.back() == L' ') nick.pop_back();
    while (!nick.empty() && nick[0] == L' ') nick.erase(0, 1);
    if (nick.empty()) { accSetMsg(L"Введите никнейм друга", true); return; }
    SetWindowTextW(g_frEdAdd, L"");
    g_frAddMode = false;  // запрос ушел - поле снова для поиска
    accPush([nick]() { accSimple(L"/a/friends", "{\"act\":\"add\",\"nick\":\"" + jEsc(nick) + "\"}", false); });
}
static void frDoCode() {
    wchar_t c[64];
    GetWindowTextW(g_frEdCode, c, 64);
    std::wstring code;
    if (!normCode(c, code)) { accSetMsg(L"Код выглядит так: p5004-abcde-12345", true); return; }
    SetWindowTextW(g_frEdCode, L"");
    int learned = learnFromShot(code);
    setRaidCode(code, true);
    if (learned > 0) {
        wchar_t m[160];
        swprintf(m, 160, T(L"Код принят. Программа запомнила %d новых символов"), learned);
        accSetMsg(m, false);
    } else if (learned == -1) {
        accSetMsg(L"Код принят. Для обучения откройте игру и введите код в течение минуты", false);
    } else if (learned == -2 || learned == -3) {
        accSetMsg(L"Код принят, но угол экрана не разобрался на символы - образец сохранен", false);
        std::lock_guard<std::mutex> lk(g_raidMx);
        if (!g_lastShot.empty()) saveSample(g_lastShot.data(), g_lastShotW, g_lastShotH, (L"fail_" + code.substr(6)).c_str());
    } else {
        accSetMsg(L"Код принят, сверяем с друзьями", false);
    }
    raidWake();
}

static void frSetFav(const std::wstring& id, bool on) {
    for (size_t i = 0; i < g_frFav.size(); ++i)
        if (g_frFav[i] == id) { g_frFav.erase(g_frFav.begin() + i); break; }
    if (on) g_frFav.push_back(id);
    if (on) g_frFavHint = false;  // плашка "перетащите сюда" больше не нужна
    frCfgSave();
    accSetMsg(on ? L"Добавлен в избранные" : L"Убран из избранных", false);
}

// меню друга: избранное, скопировать ник, удалить
static void frFriendMenu(const std::wstring& id) {
    FrRow r;
    bool found = false;
    accLock();
    for (auto& x : g_fr) if (x.id == id) { r = x; found = true; break; }
    accUnlock();
    if (!found) return;
    // меню друга: только то, чего нет в профиле (профиль - нажатием на друга; Steam - в профиле, в разделе привязок)
    enum { M_OPEN = 0, M_FAV, M_COPY, M_SEP, M_REMOVE, M_PROF = 100, M_STEAM = 101 };
    std::vector<PopItem> items(5);
    items[M_OPEN].text = T(L"Открыть профиль");
    items[M_OPEN].icon = 0xE77B;
    bool fav = frIsFav(r.id);
    items[M_FAV].text = fav ? T(L"Убрать из избранного") : T(L"В избранное");
    items[M_FAV].icon = fav ? 0xE8D9 : 0xE734;
    items[M_COPY].text = T(L"Скопировать ник");
    items[M_COPY].icon = 0xE8C8;
    items[M_SEP].sep = true;
    items[M_REMOVE].text = T(L"Удалить из друзей");
    items[M_REMOVE].icon = 0xE74D;
    items[M_REMOVE].danger = true;
    int c = appMenu(g_frWnd, items);
    g_frHot = -1;
    g_frHotAct = 0;
    g_frHotArg.clear();
    if (c == M_OPEN) {
        g_miniId.clear();
        frOpenProfile(r.id);
    } else if (c == M_FAV) {
        frSetFav(r.id, !fav);
    } else if (c == M_PROF) {
        frOpenProfile(r.id);
    } else if (c == M_STEAM) {
        std::wstring u = L"https://steamcommunity.com/profiles/" + r.sid;
        ShellExecuteW(nullptr, L"open", u.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    } else if (c == M_COPY) {
        if (OpenClipboard(g_frWnd)) {
            EmptyClipboard();
            size_t n = (r.nick.size() + 1) * sizeof(wchar_t);
            if (HGLOBAL hg = GlobalAlloc(GMEM_MOVEABLE, n)) {
                memcpy(GlobalLock(hg), r.nick.c_str(), n);
                GlobalUnlock(hg);
                if (!SetClipboardData(CF_UNICODETEXT, hg)) GlobalFree(hg);
            }
            CloseClipboard();
            accSetMsg(L"Ник скопирован", false);
        }
    } else if (c == M_REMOVE) {
        frRemoveFriend(r.id, r.nick);
    }
    frRepaint();
}

static void frRemoveFriend(const std::wstring& id, const std::wstring& nick) {
    wchar_t q[256];
    swprintf(q, 256, T(L"%ls пропадет из вашего списка, а вы - из его. Добавить снова можно будет по нику."), nick.c_str());
    wchar_t t[128];
    swprintf(t, 128, T(L"Удалить %ls из друзей?"), nick.c_str());
    if (appConfirm(g_frWnd, t, q, T(L"Удалить"), true)) {
        auto fid = id;
        accPush([fid]() { accSimple(L"/a/friends", "{\"act\":\"remove\",\"id\":\"" + u8(fid) + "\"}", false); });
        if (g_frProfId == id && g_pfWnd) DestroyWindow(g_pfWnd);
    }
}

static void frCopyText(const std::wstring& t) {
    if (!OpenClipboard(g_frWnd)) return;
    EmptyClipboard();
    size_t n = (t.size() + 1) * sizeof(wchar_t);
    if (HGLOBAL hg = GlobalAlloc(GMEM_MOVEABLE, n)) {
        memcpy(GlobalLock(hg), t.c_str(), n);
        GlobalUnlock(hg);
        if (!SetClipboardData(CF_UNICODETEXT, hg)) GlobalFree(hg);
    }
    CloseClipboard();
    accSetMsg(L"Ник скопирован", false);
}


// карточка мини-профиля рядом с аватаркой
static void frDrawMini(Graphics& g, const Pal& P, const std::vector<FrRow>& fr, REAL W0) {
    const FrRow* r = nullptr;
    for (auto& x : fr) if (x.id == g_miniId) r = &x;
    if (!r) return;
    ProfData d;
    accLock();
    auto it = g_miniCache.find(g_miniId);
    if (it != g_miniCache.end()) d = it->second.second;
    accUnlock();
    Font fh(g_ffSemi, FS(15), g_semiStyle, UnitPixel), fs(g_ffUI, FS(11.5f), FontStyleRegular, UnitPixel),
        fv(g_ffSemi, FS(15), g_semiStyle, UnitPixel);
    REAL w = FS(260), h = FS(150);
    REAL x = g_miniR.GetRight() + FS(10), y = g_miniR.Y - FS(8);
    if (x + w > W0 - FS(8)) x = W0 - FS(8) - w;
    if (y + h > FS(FR_H) - FS(10)) y = FS(FR_H) - FS(10) - h;
    RectF c(x, y, w, h);
    fillRound(g, Color(110, 0, 0, 0), RectF(c.X, c.Y + FS(4), c.Width, c.Height), FS(14));
    fillRound(g, P.card, c, FS(14));
    glassCard(g, P, c, FS(14), 250);
    Color sc = r->st ? frRowColor(P, *r) : withA(P.muted, 190);
    frAvatar(g, P, r->av, r->nick, RectF(c.X + FS(14), c.Y + FS(14), FS(54), FS(54)), r->st ? &sc : nullptr, !r->st);
    drawTextIn(g, r->nick.c_str(), &fh, P.text, RectF(c.X + FS(80), c.Y + FS(16), w - FS(92), FS(22)));
    fillCircle(g, sc, c.X + FS(84), c.Y + FS(46), FS(3.3f));
    drawTextIn(g, frStText(*r).c_str(), &fs, sc, RectF(c.X + FS(92), c.Y + FS(38), w - FS(104), FS(16)));
    if (d.loaded && d.since > 0)
        drawTextIn(g, (std::wstring(T(L"в друзьях с ")) + frDate(d.since)).c_str(), &fs, P.muted, RectF(c.X + FS(80), c.Y + FS(54), w - FS(92), FS(16)));
    // нижняя строка: рейды вместе / часы вместе / рейдов всего
    REAL cy = c.Y + FS(84), cw = (w - FS(28) - FS(12)) / 3;
    wchar_t b1[16], b3[16];
    swprintf(b1, 16, L"%d", d.loaded ? max(0, d.together) : 0);
    swprintf(b3, 16, L"%d", d.loaded ? d.raids : 0);
    std::wstring v[3] = {d.loaded ? b1 : L"…", d.loaded ? frHours(d.togetherMin) : L"…", d.loaded ? b3 : L"…"};
    const wchar_t* l[3] = {T(L"вместе"), T(L"часов вместе"), T(L"рейдов")};
    for (int i = 0; i < 3; ++i) {
        RectF cr(c.X + FS(14) + i * (cw + FS(6)), cy, cw, FS(52));
        fillRound(g, P.dark ? Color(22, 255, 255, 255) : Color(14, 0, 0, 0), cr, FS(10));
        drawTextIn(g, v[i].c_str(), &fv, i < 2 ? frStColor(P, 2, 1) : P.text, RectF(cr.X, cr.Y + FS(5), cr.Width, FS(24)), 1);
        drawTextIn(g, l[i], &fs, P.muted, RectF(cr.X, cr.Y + FS(29), cr.Width, FS(16)), 1);
    }
}

static void frShowAdd();
static void frSendAdd(const std::wstring& id);
static void frSendAccept(const std::wstring& id);
static void frApplySize() {  // окно поменяло размер - пересчитать FR_W/FR_H и перерисовать
    RECT rc;
    GetClientRect(g_frWnd, &rc);
    FR_W = (int)lround(rc.right * 96.0 / g_frDpi);
    FR_H = (int)lround(rc.bottom * 96.0 / g_frDpi);
    int maxS = max(0, (int)(g_frContentH - g_frViewH));
    if (g_frScroll > maxS) g_frScroll = maxS;
    frLayout(nullptr);
    frRepaint();
}
static void frToggleMax() {
    if (!g_frMax) {
        GetWindowRect(g_frWnd, &g_frRestore);
        MONITORINFO mi = {sizeof(mi)};
        GetMonitorInfoW(MonitorFromWindow(g_frWnd, MONITOR_DEFAULTTONEAREST), &mi);
        g_frMax = true;
        SetWindowPos(g_frWnd, nullptr, mi.rcWork.left, mi.rcWork.top, mi.rcWork.right - mi.rcWork.left, mi.rcWork.bottom - mi.rcWork.top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
    } else {
        g_frMax = false;
        SetWindowPos(g_frWnd, nullptr, g_frRestore.left, g_frRestore.top, g_frRestore.right - g_frRestore.left,
                     g_frRestore.bottom - g_frRestore.top, SWP_NOZORDER | SWP_NOACTIVATE);
    }
    DWORD corner = g_frMax ? 1 : 2;  // развернутое - без скругления
    DwmSetWindowAttribute(g_frWnd, 33, &corner, sizeof(corner));
    frApplySize();
    frCfgSave();
}
static int frEdgesAt(POINT cp) {  // клиентские координаты
    if (g_frMax) return 0;
    RECT rc;
    GetClientRect(g_frWnd, &rc);
    int z = (int)FS(6), e = 0;
    if (cp.x < z) e |= EDGE_L;
    if (cp.x >= rc.right - z) e |= EDGE_R;
    if (cp.y < z) e |= EDGE_T;
    if (cp.y >= rc.bottom - z) e |= EDGE_B;
    return e;
}

static void frClick(int idx) {
    if (idx < 0 || idx >= (int)g_frHits.size()) return;
    FrHit h = g_frHits[idx];
    switch (h.act) {
    case FA_CLOSE: DestroyWindow(g_frWnd); return;
    case FA_TAB0: case FA_TAB1:
        g_frTab = h.act - FA_TAB0;
        g_frScroll = 0;
        break;
    case FA_LOGIN_STEAM: accPush([]() { accBrowserFlow(L"steam", false); }); break;
    case FA_LOGIN_DISCORD: accPush([]() { accBrowserFlow(L"discord", false); }); break;
    case FA_CANCEL: InterlockedExchange(&g_accCancel, 1); break;
    case FA_ADD: frShowAdd(); return;  // отдельное окно поиска игроков
    case FA_PADD: frSendAdd(h.arg); break;
    case FA_PACCEPT: frSendAccept(h.arg); break;
    case FA_PCANCEL: frSendCancel(h.arg); break;
    case FA_SEARCH:
        if (g_frAddMode) { if (GetWindowTextLengthW(g_frEdAdd) > 0) frDoAdd(); }
        else if (GetWindowTextLengthW(g_frEdAdd) > 0) SetWindowTextW(g_frEdAdd, L"");  // очистить поиск
        SetFocus(g_frEdAdd);
        break;
    case FA_ACCEPT: { auto id = h.arg; accPush([id]() { accSimple(L"/a/friends", "{\"act\":\"accept\",\"id\":\"" + u8(id) + "\"}", false); }); break; }
    case FA_DECLINE: { auto id = h.arg; accPush([id]() { accSimple(L"/a/friends", "{\"act\":\"decline\",\"id\":\"" + u8(id) + "\"}", false); }); break; }
    case FA_CANCELREQ: { auto id = h.arg; accPush([id]() { accSimple(L"/a/friends", "{\"act\":\"cancel\",\"id\":\"" + u8(id) + "\"}", false); }); break; }
    case FA_SUGADD: { auto n = h.arg; accPush([n]() { accSimple(L"/a/friends", "{\"act\":\"add\",\"nick\":\"" + jEsc(n) + "\"}", false); }); break; }
    case FA_REMOVE:
        if (g_frConfirmId == h.arg && GetTickCount64() - g_frConfirmAt < 4000) {
            auto id = h.arg;
            g_frConfirmId.clear();
            accPush([id]() { accSimple(L"/a/friends", "{\"act\":\"remove\",\"id\":\"" + u8(id) + "\"}", false); });
        } else {
            g_frConfirmId = h.arg;
            g_frConfirmAt = GetTickCount64();
            SetTimer(g_frWnd, 2, 4100, nullptr);
        }
        break;
    case FA_MENU: frFriendMenu(h.arg); return;
    case FA_SECTION: { int k = _wtoi(h.arg.c_str()); if (k >= 0 && k < 6) g_frCollapsed[k] = !g_frCollapsed[k]; frCfgSave(); break; }
    case FA_PROFILE: case FA_AVATAR: g_miniId.clear(); frOpenProfile(h.arg); break;
    case FA_ROW: break;  // нажатие на строку ничего не делает - профиль только по аватарке
    case FA_FAVHINT: g_frFavHint = false; frCfgSave(); break;
    case FA_MIN: ShowWindow(g_frWnd, SW_MINIMIZE); return;
    case FA_MAX: frToggleMax(); return;
    case FA_PROFBACK: g_frProfId.clear(); g_frScroll = 0; break;
    case FA_COPYNICK: frCopyText(h.arg); break;
    case FA_REMOVEF: {
        std::wstring nick;
        accLock();
        nick = g_pf.nick;
        accUnlock();
        frRemoveFriend(h.arg, nick);
        break;
    }
    case FA_PLINK: if (!h.arg.empty()) ShellExecuteW(nullptr, L"open", h.arg.c_str(), nullptr, nullptr, SW_SHOWNORMAL); break;
    case FA_PLINKADD: { auto p = h.arg; accPush([p]() { accBrowserFlow(p, true); }); break; }
    case FA_CODE: frDoCode(); break;
    case FA_LINK: { auto p = h.arg; accPush([p]() { accBrowserFlow(p, true); }); break; }
    case FA_UNLINK: { auto p = h.arg; accPush([p]() { accSimple(L"/a/unlink", "{\"p\":\"" + u8(p) + "\"}", true); }); break; }
    case FA_LOGOUT:
        accPush([]() {
            apiCall(L"POST", L"/a/logout", "{}", nullptr);
            accClearLocal();
            logLine(L"аккаунт: выход");
            accSetMsg(L"Вы вышли из аккаунта", false);
        });
        break;
    case FA_NICK: showProfileDialog(g_frWnd); break;
    case FA_TOGSTRIP: g_frCfgStrip = !g_frCfgStrip; frCfgSave(); break;
    case FA_TOGRAID: g_frCfgRaid = !g_frCfgRaid; frCfgSave(); raidWake(); break;
    case FA_TOGSAMPLES: g_frCfgSamples = !g_frCfgSamples; frCfgSave(); break;
    case FA_OPENSAMPLES: {
        wchar_t dir[MAX_PATH];
        swprintf(dir, MAX_PATH, L"%ls\\raid_samples", g_cfgDir);
        CreateDirectoryW(dir, nullptr);
        ShellExecuteW(nullptr, L"open", dir, nullptr, nullptr, SW_SHOWNORMAL);
        break;
    }
    }
    frRepaint();
}

static LRESULT CALLBACK frEditProc(HWND e, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR) {
    if (msg == WM_KEYDOWN && wp == VK_RETURN) {
        if (e == g_frEdAdd) { if (g_frAddMode) frDoAdd(); }  // в поиске Enter не нужен - список фильтруется сразу
        else frDoCode();
        frRepaint();
        return 0;
    }
    if (msg == WM_KEYDOWN && wp == VK_ESCAPE) {  // Esc: из добавления - в поиск, затем очистить, затем закрыть
        if (e == g_frEdAdd && g_frAddMode) { g_frAddMode = false; SetWindowTextW(e, L""); frRepaint(); return 0; }
        if (e == g_frEdAdd && GetWindowTextLengthW(e) > 0) { SetWindowTextW(e, L""); frRepaint(); return 0; }
        DestroyWindow(g_frWnd);
        return 0;
    }
    if (msg == WM_CHAR && (wp == L'\r' || wp == 27)) return 0;
    if (msg == WM_CHAR && e == g_frEdAdd && wp == L' ') return 0;
    return DefSubclassProc(e, msg, wp, lp);
}

static LRESULT CALLBACK frProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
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
            frLayout(&g);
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
        return (LRESULT)g_frBrush;
    }
    case WM_COMMAND:
        if (HIWORD(wp) == EN_CHANGE || HIWORD(wp) == EN_SETFOCUS || HIWORD(wp) == EN_KILLFOCUS) frRepaint();
        return 0;
    case WM_TIMER:
        frRepaint();  // статусы, сообщения
        return 0;
    case WM_MOUSEMOVE: {
        REAL x = (short)LOWORD(lp), y = (short)HIWORD(lp);
        if (g_frSizing) {  // меняем размер окна
            POINT c;
            GetCursorPos(&c);
            int dx = c.x - g_frSizePt.x, dy = c.y - g_frSizePt.y;
            RECT r = g_frSizeRc;
            int mw = (int)FS(FR_MINW), mh = (int)FS(FR_MINH);
            if (g_frSizing & EDGE_R) r.right = max(r.left + mw, (LONG)(g_frSizeRc.right + dx));
            if (g_frSizing & EDGE_B) r.bottom = max(r.top + mh, (LONG)(g_frSizeRc.bottom + dy));
            if (g_frSizing & EDGE_L) r.left = min(r.right - mw, (LONG)(g_frSizeRc.left + dx));
            if (g_frSizing & EDGE_T) r.top = min(r.bottom - mh, (LONG)(g_frSizeRc.top + dy));
            SetWindowPos(w, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOZORDER | SWP_NOACTIVATE);
            frApplySize();
            UpdateWindow(w);
            return 0;
        }
        if (!g_frDragId.empty()) {  // перетаскивание друга
            POINT c = {(LONG)x, (LONG)y};
            if (!g_frDragging && (abs(c.x - g_frDragPt.x) > 5 || abs(c.y - g_frDragPt.y) > 5)) {
                g_frDragging = true;
                g_miniId.clear();
            }
            if (g_frDragging) {
                g_frDragX = x;
                g_frDragY = y;
                // у краев списка - прокрутка
                RECT rc;
                GetClientRect(w, &rc);
                int maxS = max(0, (int)(g_frContentH - g_frViewH));
                if (y < FS(140)) g_frScroll = max(0, g_frScroll - (int)FS(8));
                else if (y > rc.bottom - FS(30)) g_frScroll = min(maxS, g_frScroll + (int)FS(8));
                SetCursor(LoadCursorW(nullptr, IDC_SIZEALL));
                frRepaint();
            }
            return 0;
        }
        frLayout(nullptr);
        int h = -1;
        for (int i = (int)g_frHits.size() - 1; i >= 0; --i)
            if (g_frHits[i].r.Contains(x, y)) { h = i; break; }
        int ha = h >= 0 ? g_frHits[h].act : 0;
        std::wstring hs = h >= 0 ? g_frHits[h].arg : L"";
        g_frHot = h;
        if (ha != g_frHotAct || hs != g_frHotArg) { g_frHotAct = ha; g_frHotArg = hs; frRepaint(); }
        TRACKMOUSEEVENT t = {sizeof(t), TME_LEAVE, w, 0};
        TrackMouseEvent(&t);
        int e = frEdgesAt(POINT{(LONG)x, (LONG)y});
        SetCursor(LoadCursorW(nullptr, e ? edgeCursor(e) : (h >= 0 && ha != FA_ROW) ? IDC_HAND : IDC_ARROW));
        return 0;
    }
    case WM_MOUSELEAVE:
        if (g_frHotAct && !g_frSizing && g_frDragId.empty()) { g_frHot = -1; g_frHotAct = 0; g_frHotArg.clear(); frRepaint(); }
        return 0;
    case WM_SETCURSOR:
        if ((HWND)wp == w && LOWORD(lp) == HTCLIENT) return TRUE;  // курсор ставим сами в WM_MOUSEMOVE (в поле ввода - свой)
        break;
    case WM_LBUTTONUP: {
        if (g_frSizing) { ReleaseCapture(); return 0; }
        int pa = g_frPressAct;
        std::wstring pg = g_frPressArg;
        g_frPressAct = 0;
        g_frPressArg.clear();
        auto clickIfSame = [&](REAL x, REAL y) {  // отпустили над тем же, что нажимали - срабатывает
            if (!pa) return;
            frLayout(nullptr);
            for (int i = (int)g_frHits.size() - 1; i >= 0; --i)
                if (g_frHits[i].r.Contains(x, y)) {
                    if (g_frHits[i].act == pa && g_frHits[i].arg == pg) frClick(i);
                    break;
                }
        };
        if (g_frDragId.empty()) {
            if (GetCapture() == w) ReleaseCapture();
            clickIfSame((short)LOWORD(lp), (short)HIWORD(lp));
            return 0;
        }
        if (!g_frDragId.empty()) {
            REAL x = (short)LOWORD(lp), y = (short)HIWORD(lp);
            std::wstring id = g_frDragId;
            bool was = g_frDragging;
            g_frDragId.clear();
            g_frDragging = false;
            ReleaseCapture();
            if (was) {
                bool inZone = g_frFavZone.Contains(x, y);
                if (inZone && !frIsFav(id)) frSetFav(id, true);
                else if (!inZone && frIsFav(id)) frSetFav(id, false);  // вытащили из избранных
            } else if (pa == FA_AVATAR) {
                clickIfSame(x, y);  // просто нажали на аватарку - профиль
            }
            frRepaint();
        }
        return 0;
    }
    case WM_CAPTURECHANGED:
        if (g_frSizing) { g_frSizing = 0; frCfgSave(); }
        if (!g_frDragId.empty()) { g_frDragId.clear(); g_frDragging = false; frRepaint(); }
        return 0;
    case WM_LBUTTONDBLCLK: {  // двойной щелчок по пустому месту шапки - развернуть
        REAL x = (short)LOWORD(lp), y = (short)HIWORD(lp);
        frLayout(nullptr);
        bool onHit = false;
        for (auto& hh : g_frHits) if (hh.r.Contains(x, y)) { onHit = true; break; }
        if (y < FS(70) && !onHit && !frEdgesAt(POINT{(LONG)x, (LONG)y})) frToggleMax();
        else SendMessageW(w, WM_LBUTTONDOWN, wp, lp);  // быстрый второй щелчок по кнопке - обычное нажатие
        return 0;
    }
    case WM_MOUSEWHEEL: {
        int d = GET_WHEEL_DELTA_WPARAM(wp);
        int maxS = max(0, (int)(g_frContentH - g_frViewH));
        g_frScroll = max(0, min(maxS, g_frScroll - d * (int)FS(40) / 120));
        frRepaint();
        return 0;
    }
    case WM_LBUTTONDOWN: {
        REAL x = (short)LOWORD(lp), y = (short)HIWORD(lp);
        if (int e = frEdgesAt(POINT{(LONG)x, (LONG)y})) {
            g_frSizing = e;
            GetCursorPos(&g_frSizePt);
            GetWindowRect(w, &g_frSizeRc);
            SetCapture(w);
            return 0;
        }
        frLayout(nullptr);
        int h = -1;
        for (int i = (int)g_frHits.size() - 1; i >= 0; --i)
            if (g_frHits[i].r.Contains(x, y)) { h = i; break; }
        g_frPressAct = h >= 0 ? g_frHits[h].act : 0;
        g_frPressArg = h >= 0 ? g_frHits[h].arg : L"";
        if (h >= 0 && (g_frHits[h].act == FA_ROW || g_frHits[h].act == FA_AVATAR)) {
            // строка или аватарка друга: зажали - можно перетащить в избранные; отпустили на месте - нажатие
            g_frDragId = g_frHits[h].arg;
            g_frDragging = false;
            g_frDragPt = POINT{(LONG)x, (LONG)y};
            g_frDragX = x;
            g_frDragY = y;
            SetCapture(w);
            return 0;
        }
        if (h >= 0) {
            SetCapture(w);  // действие - при отпускании (WM_LBUTTONUP)
            return 0;
        } else {
            SetFocus(w);
            ReleaseCapture();
            SendMessageW(w, WM_NCLBUTTONDOWN, HTCAPTION, 0);
        }
        return 0;
    }
    case WM_RBUTTONUP: {  // правая кнопка по другу - меню
        REAL x = (short)LOWORD(lp), y = (short)HIWORD(lp);
        frLayout(nullptr);
        for (int i = (int)g_frHits.size() - 1; i >= 0; --i)
            if (g_frHits[i].r.Contains(x, y)) {
                int a = g_frHits[i].act;
                if ((a == FA_ROW || a == FA_MENU || a == FA_AVATAR) && g_frHits[i].arg != L"me") frFriendMenu(g_frHits[i].arg);
                break;
            }
        return 0;
    }
    case WM_ACC_UPDATE:
        frRepaint();
        return 0;
    case WM_CLOSE: DestroyWindow(w); return 0;
    case WM_DESTROY:
        g_frWnd = nullptr;
        g_frSizing = 0;
        g_frDragId.clear();
        g_frDragging = false;
        g_frProfId.clear();
        g_frEdAdd = g_frEdCode = nullptr;
        return 0;
    }
    return DefWindowProcW(w, msg, wp, lp);
}

static void showFriends() {
    if (g_frWnd) {
        ShowWindow(g_frWnd, SW_SHOWNORMAL);
        SetWindowPos(g_frWnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
        SetForegroundWindow(g_frWnd);
        return;
    }
    static bool reg = false;
    if (!reg) {
        WNDCLASSEXW wc = {};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = frProc;
        wc.hInstance = g_inst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hIcon = g_iconBig;
        wc.hIconSm = g_iconSmall;
        wc.style = CS_DROPSHADOW | CS_DBLCLKS;
        wc.lpszClassName = L"ArcSyncFriends_horr1zzon";
        RegisterClassExW(&wc);
        reg = true;
    }
    HDC sdc = GetDC(nullptr);
    g_frDpi = GetDeviceCaps(sdc, LOGPIXELSY);
    g_profDpi = g_frDpi;  // dlgChrome рисует рамку в масштабе PS()
    ReleaseDC(nullptr, sdc);
    const Pal& P = pal();
    if (g_frBrush) DeleteObject(g_frBrush);
    g_frBrush = CreateSolidBrush(RGB(P.chip.GetR(), P.chip.GetG(), P.chip.GetB()));
    if (g_frFont) DeleteObject(g_frFont);
    g_frFont = CreateFontW(-(int)FS(15), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                           DEFAULT_PITCH, g_gdiFace);
    RECT wa;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    FR_W = min(FR_W, (int)((wa.right - wa.left) * 96.0 / g_frDpi));
    FR_H = min(FR_H, (int)((wa.bottom - wa.top) * 96.0 / g_frDpi));
    int ww = (int)FS(FR_W), wh = (int)FS(FR_H);
    // поверх остальных окон, как настройки - иначе прячется за ними
    g_frWnd = CreateWindowExW(WS_EX_APPWINDOW | WS_EX_TOPMOST, L"ArcSyncFriends_horr1zzon", T(L"Lockstep - друзья"), WS_POPUP | WS_MINIMIZEBOX,
                              wa.left + (wa.right - wa.left - ww) / 2, wa.top + (wa.bottom - wa.top - wh) / 2, ww, wh, nullptr, nullptr, g_inst,
                              nullptr);
    if (!g_frWnd) return;
    dlgFrame(g_frWnd, P);
    auto mk = [&](int limit) {
        HWND e = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | ES_AUTOHSCROLL | WS_TABSTOP, 0, 0, 10, 10, g_frWnd, nullptr, g_inst, nullptr);
        edMenu(e);
        SendMessageW(e, WM_SETFONT, (WPARAM)g_frFont, TRUE);
        SendMessageW(e, EM_LIMITTEXT, limit, 0);
        SetWindowSubclass(e, frEditProc, 1, 0);
        return e;
    };
    g_frEdAdd = mk(20);
    g_frEdCode = mk(24);
    g_frHot = -1;
    g_frHotAct = 0;
    g_frHotArg.clear();
    g_frScroll = 0;
    g_frTab = 0;
    g_frMax = false;
    g_frAddMode = false;
    SetTimer(g_frWnd, 1, 1000, nullptr);
    frLayout(nullptr);  // расставить поля ввода
    ShowWindow(g_frWnd, SW_SHOWNORMAL);
    SetForegroundWindow(g_frWnd);
    if (accLoggedIn()) {
        accPush([]() { accFetchMe(); accHeartbeat(); accFetchSuggest(); accNotify(); });
    }
}

// ---------- окно "Добавить друга": поиск игроков по нику ----------
// Ищет среди всех игроков Lockstep, кроме тех, кто уже в друзьях. Самые подходящие - сверху (сортирует сервер).
// Аватарка, ник или кнопка с человечком - открыть профиль игрока в окне друзей, не добавляя его.
static HWND g_adWnd, g_adEd;
static const int AD_W = 420, AD_H = 540;
struct AdUser { std::wstring id, nick, av; int raids = 0; double created = 0; int rel = 0; };
static std::vector<AdUser> g_adRes;
static std::wstring g_adQ;          // запрос, по которому получен g_adRes
static bool g_adBusy = false;
static int g_adSeq = 0;
static std::vector<FrHit> g_adHits;
static int g_adHotAct = 0, g_adPressAct = 0;
static std::wstring g_adHotArg, g_adPressArg;
static int g_adScroll = 0, g_adContentH = 0;
static REAL g_adViewH = 300;
enum { AD_CLOSE = 1, AD_PROF, AD_ADD, AD_ACCEPT, AD_CANCEL };

static std::wstring adText() {
    if (!g_adEd) return L"";
    int n = GetWindowTextLengthW(g_adEd);
    std::wstring t(n + 1, 0);
    GetWindowTextW(g_adEd, &t[0], n + 1);
    t.resize(n);
    std::wstring o;
    for (wchar_t c : t) if (c != L' ') o += c;
    return o;
}
static void adSearchNow() {
    std::wstring q = adText();
    int seq = ++g_adSeq;
    if (q.size() < 2) {
        accLock();
        g_adRes.clear();
        g_adQ = q;
        g_adBusy = false;
        accUnlock();
        if (g_adWnd) InvalidateRect(g_adWnd, nullptr, FALSE);
        return;
    }
    g_adBusy = true;
    accPush([q, seq]() {
        std::string out;
        int code = apiCall(L"POST", L"/a/search", "{\"q\":\"" + jEsc(q) + "\"}", &out);
        std::vector<AdUser> res;
        JV j;
        if (code == 200 && jParseUtf8(out, j))
            for (auto& x : j[L"users"].a) {
                AdUser u;
                u.id = x[L"id"].str();
                u.nick = x[L"nick"].str();
                u.av = x[L"av"].str();
                u.raids = x[L"raids"].num();
                u.created = x[L"created"].n;
                u.rel = x[L"rel"].num();
                res.push_back(u);
            }
        else if (code == 0) accSetMsg(L"Нет связи с сервером Lockstep", true);
        accLock();
        if (seq == g_adSeq) {
            g_adRes = res;
            g_adQ = q;
            g_adBusy = false;
        }
        accUnlock();
        if (g_adWnd) PostMessageW(g_adWnd, WM_ACC_UPDATE, 0, 0);
    });
    if (g_adWnd) InvalidateRect(g_adWnd, nullptr, FALSE);
}
static void adSetRel(const std::wstring& id, int rel) {
    accLock();
    for (auto& u : g_adRes) if (u.id == id) u.rel = rel;
    if (g_pf.id == id) g_pf.rel = rel;
    accUnlock();
}
// запрос в друзья / принять - и из окна поиска, и из профиля
static void frSendAdd(const std::wstring& id) {
    adSetRel(id, 1);
    accPush([id]() { accSimple(L"/a/friends", "{\"act\":\"add\",\"id\":\"" + u8(id) + "\"}", false); });
}
static void frSendAccept(const std::wstring& id) {
    adSetRel(id, 3);
    accLock();
    for (size_t i = 0; i < g_adRes.size(); ++i)
        if (g_adRes[i].id == id) { g_adRes.erase(g_adRes.begin() + i); break; }  // теперь друг - из поиска убираем
    accUnlock();
    accPush([id]() { accSimple(L"/a/friends", "{\"act\":\"accept\",\"id\":\"" + u8(id) + "\"}", false); });
}

// "дек. 2026"
static std::wstring frMonthYear(double ms) {
    static const wchar_t* ru[12] = {L"янв.", L"февр.", L"марта", L"апр.", L"мая", L"июня", L"июля", L"авг.", L"сент.", L"окт.", L"нояб.", L"дек."};
    static const wchar_t* en[12] = {L"Jan", L"Feb", L"Mar", L"Apr", L"May", L"Jun", L"Jul", L"Aug", L"Sep", L"Oct", L"Nov", L"Dec"};
    ULONGLONG t = (ULONGLONG)(ms / 1000.0 + 11644473600.0) * 10000000ULL;
    FILETIME ft = {(DWORD)t, (DWORD)(t >> 32)}, lt;
    SYSTEMTIME s;
    FileTimeToLocalFileTime(&ft, &lt);
    FileTimeToSystemTime(&lt, &s);
    wchar_t b[32];
    static const wchar_t* de[12] = {L"Jan.", L"Feb.", L"März", L"Apr.", L"Mai", L"Juni", L"Juli", L"Aug.", L"Sep.", L"Okt.", L"Nov.", L"Dez."};
    swprintf(b, 32, L"%ls %d", (g_lang == 2 ? de : g_lang == 1 ? en : ru)[(s.wMonth + 11) % 12], s.wYear);
    return b;
}
// "1 рейд", "3 рейда", "12 рейдов"
static std::wstring frRaidsN(int n) {
    wchar_t b[32];
    if (g_lang == 1) { swprintf(b, 32, n == 1 ? L"%d raid" : L"%d raids", n); return b; }
    if (g_lang == 2) { swprintf(b, 32, n == 1 ? L"%d Raid" : L"%d Raids", n); return b; }
    int a = n % 100, c = n % 10;
    const wchar_t* w = (a >= 11 && a <= 14) ? L"рейдов" : c == 1 ? L"рейд" : (c >= 2 && c <= 4) ? L"рейда" : L"рейдов";
    swprintf(b, 32, L"%d %ls", n, w);
    return b;
}
// ник с подсвеченным совпадением
static void adDrawNick(Graphics& g, const std::wstring& nick, const std::wstring& q, Font* f, const Pal& P, const RectF& r) {
    std::wstring lo = nick, ql = q;
    for (auto& c : lo) c = towlower(c);
    for (auto& c : ql) c = towlower(c);
    size_t i = ql.empty() ? std::wstring::npos : lo.find(ql);
    if (i == std::wstring::npos) { drawTextIn(g, nick.c_str(), f, P.text, r); return; }
    std::wstring a = nick.substr(0, i), m = nick.substr(i, ql.size()), b = nick.substr(i + ql.size());
    REAL x = r.X;
    if (!a.empty()) { drawTextIn(g, a.c_str(), f, P.text, RectF(x, r.Y, r.Width, r.Height)); x += textW(g, a.c_str(), f); }
    drawTextIn(g, m.c_str(), f, P.accent, RectF(x, r.Y, max((REAL)0, r.GetRight() - x), r.Height));
    x += textW(g, m.c_str(), f);
    if (!b.empty() && x < r.GetRight()) drawTextIn(g, b.c_str(), f, P.text, RectF(x, r.Y, r.GetRight() - x, r.Height));
}

// кнопка "Запрос отправлен" -> при наведении красная "Отменить запрос"
static void frCancelBtn(Graphics& g, const Pal& P, const RectF& r, bool hot, Font* f) {
    if (hot) {
        premiumBtn(g, P, r, FS(9), 2, 0.35f);  // красноватое стекло - "отменить"
        drawTextIn(g, T(L"Отменить запрос"), f, CARBON_TEXT, r, 1);
    } else {
        premiumBtn(g, P, r, FS(9), 5);
        drawTextIn(g, T(L"Запрос отправлен"), f, carbonText(5), r, 1);
    }
}
static void frSendCancel(const std::wstring& id) {
    adSetRel(id, 0);
    accPush([id]() { accSimple(L"/a/friends", "{\"act\":\"cancel\",\"id\":\"" + u8(id) + "\"}", false); });
}
static void adLayout(Graphics* g) {
    const Pal& P = pal();
    // кнопки frBtn пишут в g_frHits и смотрят наведение в g_frHot* - на время рисования подменяем на свои
    struct Swap {
        Swap() { std::swap(g_frHits, g_adHits); std::swap(g_frHotAct, g_adHotAct); std::swap(g_frHotArg, g_adHotArg); }
        ~Swap() { std::swap(g_frHits, g_adHits); std::swap(g_frHotAct, g_adHotAct); std::swap(g_frHotArg, g_adHotArg); }
    } sw;
    g_frHits.clear();
    Font fh(g_ffSemi, FS(19), g_semiStyle, UnitPixel), fb(g_ffUI, FS(13.5f), FontStyleRegular, UnitPixel),
        fs(g_ffUI, FS(12), FontStyleRegular, UnitPixel), fn(g_ffSemi, FS(14), g_semiStyle, UnitPixel),
        fbtn(g_ffSemi, FS(12.5f), g_semiStyle, UnitPixel);
    REAL W0 = FS(AD_W), H0 = FS(AD_H), pad = FS(22), W = W0 - 2 * pad;
    if (g) {
        drawAppBg(*g, (int)W0, (int)H0, P);
        dlgChrome(*g, P, AD_W, AD_H, false, false);
        drawTextIn(*g, T(L"Добавить друга"), &fh, P.text, RectF(pad, FS(16), W - FS(40), FS(26)));
        drawTextIn(*g, T(L"Найдите игрока по нику"), &fs, P.muted, RectF(pad, FS(42), W - FS(40), FS(18)));
    }
    {   // закрыть
        RectF r(W0 - FS(44), FS(14), FS(30), FS(30));
        frHit(r, AD_CLOSE);
        if (g) {
            bool hot = frIsHot(AD_CLOSE);
            if (hot) fillRound(*g, withA(P.bad, 200), r, FS(7));
            Pen x(hot ? Color(255, 255, 255, 255) : P.muted, FS(1.6f));
            x.SetStartCap(LineCapRound);
            x.SetEndCap(LineCapRound);
            REAL c = FS(5), cx = r.X + r.Width / 2, cy = r.Y + r.Height / 2;
            g->DrawLine(&x, cx - c, cy - c, cx + c, cy + c);
            g->DrawLine(&x, cx - c, cy + c, cx + c, cy - c);
        }
    }
    // поле ввода - такое же простое, как поиск в списке друзей
    RectF box(pad, FS(74), W, FS(42));
    bool focus = GetFocus() == g_adEd;
    std::wstring q = adText();
    if (g) {
        fillRound(*g, P.chip, box, FS(12));
        if (focus) strokeRound(*g, withA(P.accent, 200), FS(1.2f), box, FS(12));
        Pen lp(focus ? P.text : withA(P.muted, 210), FS(1.5f));
        lp.SetEndCap(LineCapRound);
        REAL lx = box.X + FS(19), ly0 = box.Y + box.Height / 2 - FS(1);
        g->DrawEllipse(&lp, lx - FS(5.5f), ly0 - FS(5.5f), FS(11), FS(11));
        g->DrawLine(&lp, lx + FS(4), ly0 + FS(4), lx + FS(7.5f), ly0 + FS(7.5f));
        if (q.empty() && GetWindowTextLengthW(g_adEd) == 0)
            drawTextIn(*g, T(L"Ник игрока"), &fb, withA(P.muted, focus ? 140 : 175), RectF(box.X + FS(38), box.Y, box.Width - FS(50), box.Height));
    }
    if (g_adEd)
        SetWindowPos(g_adEd, nullptr, (int)(box.X + FS(38)), (int)(box.Y + (box.Height - FS(20)) / 2), (int)(box.Width - FS(50)), (int)FS(20),
                     SWP_NOZORDER | SWP_NOACTIVATE | SWP_SHOWWINDOW);

    accLock();
    std::vector<AdUser> res = g_adRes;
    std::wstring rq = g_adQ;
    bool busy = g_adBusy;
    accUnlock();

    REAL listTop = box.GetBottom() + FS(14), listBot = H0 - FS(14);
    g_adViewH = listBot - listTop;
    auto centerMsg = [&](const wchar_t* t1, const wchar_t* t2) {
        if (!g) return;
        REAL cy = listTop + FS(60);
        // значок: человечек и лупа, приглушенно
        Pen pn(withA(P.muted, 120), FS(2));
        pn.SetStartCap(LineCapRound);
        pn.SetEndCap(LineCapRound);
        REAL cx = W0 / 2;
        g->DrawEllipse(&pn, cx - FS(9), cy - FS(22), FS(18), FS(18));
        g->DrawArc(&pn, cx - FS(17), cy - FS(2), FS(34), FS(34), 200, 140);
        drawTextIn(*g, t1, &fn, P.text, RectF(pad, cy + FS(24), W, FS(22)), 1);
        if (t2) {
            StringFormat sf;
            sf.SetAlignment(StringAlignmentCenter);
            SolidBrush tb(P.muted);
            g->DrawString(t2, -1, &fs, RectF(pad + FS(20), cy + FS(50), W - FS(40), FS(44)), &sf, &tb);
        }
    };
    if (q.size() < 2) {
        centerMsg(T(L"Введите ник игрока"), T(L"Хватит пары букв - покажем всех, кто подходит. Друзья здесь не показываются."));
        g_adContentH = 0;
    } else if (res.empty()) {
        if (busy || rq != q) centerMsg(T(L"Ищем..."), nullptr);
        else centerMsg(T(L"Никого не нашли"), T(L"Проверьте ник. Те, кто уже у вас в друзьях, в поиске не показываются."));
        g_adContentH = 0;
    } else {
        if (g) {
            Region clip(RectF(0, listTop, W0, listBot - listTop));
            g->SetClip(&clip);
        }
        REAL ly = listTop - g_adScroll;
        auto clipHit = [&](RectF r) {
            if (r.Y < listTop) { r.Height -= listTop - r.Y; r.Y = listTop; }
            if (r.GetBottom() > listBot) r.Height = listBot - r.Y;
            return r;
        };
        for (auto& u : res) {
            RectF rr(pad, ly, W, FS(58));
            if (rr.GetBottom() > listTop && rr.Y < listBot) {
                RectF avr(rr.X + FS(10), rr.Y + FS(10), FS(38), FS(38));
                REAL abw = u.rel == 1 ? FS(140) : u.rel == 0 ? FS(150) : FS(100);
                RectF ab(rr.GetRight() - FS(10) - abw, rr.Y + FS(13), abw, FS(32));
                RectF nameR(rr.X + FS(60), rr.Y + FS(9), ab.X - FS(10) - (rr.X + FS(60)), FS(21));
                frHit(clipHit(rr), FA_ROW, u.id);
                frHit(clipHit(avr), AD_PROF, u.id);
                bool hot = frIsHot(FA_ROW, u.id) || frIsHot(AD_PROF, u.id) || frIsHot(AD_ADD, u.id) || frIsHot(AD_ACCEPT, u.id) || frIsHot(AD_CANCEL, u.id);
                if (g) {
                    if (hot) glassCard(*g, P, rr, FS(12), P.dark ? 150 : 220);
                    if (frIsHot(AD_PROF, u.id)) fillRound(*g, withA(P.text, 30), RectF(avr.X - FS(3), avr.Y - FS(3), avr.Width + FS(6), avr.Height + FS(6)), FS(10));
                    frAvatar(*g, P, u.av, u.nick, avr, nullptr, false);
                    adDrawNick(*g, u.nick, rq, &fn, P, nameR);
                    std::wstring sub;
                    Color sc = P.muted;
                    if (u.rel == 2) { sub = T(L"хочет добавить вас в друзья"); sc = P.go; }
                    else {  // "12 рейдов · в Lockstep с дек. 2026"
                        if (u.raids > 0) sub = frRaidsN(u.raids) + L" · ";
                        if (u.created > 0) sub += std::wstring(T(L"в Lockstep с ")) + frMonthYear(u.created);
                    }
                    drawTextIn(*g, sub.c_str(), &fs, sc, RectF(nameR.X, rr.Y + FS(31), nameR.Width, FS(17)));
                }
                if (u.rel == 0) frBtn(g, P, ab, L"Отправить запрос", AD_ADD, u.id, 3, &fbtn, true, listTop, listBot);
                else if (u.rel == 2) frBtn(g, P, ab, L"Принять", AD_ACCEPT, u.id, 1, &fbtn, true, listTop, listBot);
                else {  // запрос отправлен; наведение - красная "Отменить запрос"
                    frHit(clipHit(ab), AD_CANCEL, u.id);
                    if (g) frCancelBtn(*g, P, ab, frIsHot(AD_CANCEL, u.id), &fbtn);
                }
            }
            ly += FS(62);
        }
        g_adContentH = (int)(ly + g_adScroll - listTop);
        if (g) g->ResetClip();
        if (g && g_adContentH > g_adViewH) {
            REAL th = max(FS(30), g_adViewH * g_adViewH / g_adContentH);
            REAL ty = listTop + (g_adViewH - th) * g_adScroll / (g_adContentH - g_adViewH);
            fillRound(*g, withA(P.muted, 110), RectF(W0 - FS(9), ty, FS(4), th), FS(2));
        }
    }
    // сообщение (запрос отправлен / ошибка) - внизу, как в окне друзей
    if (g) {
        accLock();
        std::wstring m = g_accMsg;
        bool bad = g_accMsgBad, fresh = g_accMsg[0] && GetTickCount64() - g_accMsgAt < 6000;
        accUnlock();
        if (fresh) {
            Color mc = bad ? P.bad : P.go;
            RectF bx(pad, H0 - FS(56), W, FS(40));
            fillRound(*g, Color(110, 0, 0, 0), RectF(bx.X, bx.Y + FS(3), bx.Width, bx.Height), FS(10));
            fillRound(*g, P.card, bx, FS(10));
            fillRound(*g, withA(mc, P.dark ? 46 : 34), bx, FS(10));
            strokeRound(*g, withA(mc, 170), 1.0f, bx, FS(10));
            drawTextIn(*g, m.c_str(), &fs, mc, RectF(bx.X + FS(14), bx.Y, bx.Width - FS(28), bx.Height));
        }
    }
}

static int adHitAt(REAL x, REAL y) {
    adLayout(nullptr);
    for (int i = (int)g_adHits.size() - 1; i >= 0; --i)
        if (g_adHits[i].r.Contains(x, y)) return i;
    return -1;
}
static void adClick(int act, const std::wstring& arg) {
    switch (act) {
    case AD_CLOSE: DestroyWindow(g_adWnd); return;
    case AD_PROF:
        g_miniId.clear();
        frOpenProfile(arg);
        break;
    case AD_ADD: frSendAdd(arg); break;
    case AD_ACCEPT: frSendAccept(arg); break;
    case AD_CANCEL: frSendCancel(arg); break;
    }
    if (g_adWnd) InvalidateRect(g_adWnd, nullptr, FALSE);
}

static LRESULT CALLBACK adEditProc(HWND e, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR) {
    if (msg == WM_KEYDOWN && wp == VK_RETURN) { KillTimer(g_adWnd, 5); adSearchNow(); return 0; }
    if (msg == WM_KEYDOWN && wp == VK_ESCAPE) { DestroyWindow(g_adWnd); return 0; }
    if (msg == WM_CHAR && (wp == L'\r' || wp == 27 || wp == L' ')) return 0;
    return DefSubclassProc(e, msg, wp, lp);
}

static LRESULT CALLBACK adProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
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
            adLayout(&g);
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
        return (LRESULT)g_frBrush;
    }
    case WM_COMMAND:
        if (HIWORD(wp) == EN_CHANGE) {  // ищем, когда перестали печатать
            g_adScroll = 0;
            SetTimer(w, 5, 280, nullptr);
        }
        InvalidateRect(w, nullptr, FALSE);
        return 0;
    case WM_TIMER:
        if (wp == 5) { KillTimer(w, 5); adSearchNow(); return 0; }
        InvalidateRect(w, nullptr, FALSE);
        return 0;
    case WM_ACC_UPDATE:
        InvalidateRect(w, nullptr, FALSE);
        return 0;
    case WM_MOUSEMOVE: {
        int h = adHitAt((short)LOWORD(lp), (short)HIWORD(lp));
        int ha = h >= 0 ? g_adHits[h].act : 0;
        std::wstring hs = h >= 0 ? g_adHits[h].arg : L"";
        if (ha != g_adHotAct || hs != g_adHotArg) { g_adHotAct = ha; g_adHotArg = hs; InvalidateRect(w, nullptr, FALSE); }
        TRACKMOUSEEVENT t = {sizeof(t), TME_LEAVE, w, 0};
        TrackMouseEvent(&t);
        SetCursor(LoadCursorW(nullptr, (h >= 0 && ha != FA_ROW) ? IDC_HAND : IDC_ARROW));
        return 0;
    }
    case WM_MOUSELEAVE:
        if (g_adHotAct) { g_adHotAct = 0; g_adHotArg.clear(); InvalidateRect(w, nullptr, FALSE); }
        return 0;
    case WM_SETCURSOR:
        if ((HWND)wp == w && LOWORD(lp) == HTCLIENT) return TRUE;
        break;
    case WM_MOUSEWHEEL: {
        int maxS = max(0, (int)(g_adContentH - g_adViewH));
        g_adScroll = max(0, min(maxS, g_adScroll - GET_WHEEL_DELTA_WPARAM(wp) * (int)FS(40) / 120));
        InvalidateRect(w, nullptr, FALSE);
        return 0;
    }
    case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK: {
        int h = adHitAt((short)LOWORD(lp), (short)HIWORD(lp));
        if (h >= 0 && g_adHits[h].act != FA_ROW) {  // срабатывает при отпускании
            g_adPressAct = g_adHits[h].act;
            g_adPressArg = g_adHits[h].arg;
            SetCapture(w);
        } else {
            SetFocus(w);
            ReleaseCapture();
            SendMessageW(w, WM_NCLBUTTONDOWN, HTCAPTION, 0);
        }
        return 0;
    }
    case WM_LBUTTONUP: {
        int pa = g_adPressAct;
        std::wstring pg = g_adPressArg;
        g_adPressAct = 0;
        if (GetCapture() == w) ReleaseCapture();
        if (!pa) return 0;
        int h = adHitAt((short)LOWORD(lp), (short)HIWORD(lp));
        if (h >= 0 && g_adHits[h].act == pa && g_adHits[h].arg == pg) adClick(pa, pg);
        return 0;
    }
    case WM_RBUTTONUP: {  // правая кнопка по игроку - меню
        int h = adHitAt((short)LOWORD(lp), (short)HIWORD(lp));
        if (h < 0 || g_adHits[h].arg.empty() || g_adHits[h].act == AD_CLOSE) return 0;
        std::wstring id = g_adHits[h].arg;
        int rel = -1;
        accLock();
        for (auto& u : g_adRes) if (u.id == id) rel = u.rel;
        accUnlock();
        if (rel < 0) return 0;
        std::vector<PopItem> items(2);
        items[0].text = T(L"Открыть профиль");
        items[0].icon = 0xE77B;
        if (rel == 0) { items[1].text = T(L"Добавить в друзья"); items[1].icon = 0xE8FA; }
        else if (rel == 2) { items[1].text = T(L"Принять запрос"); items[1].icon = 0xE8FB; }
        else { items[1].text = T(L"Отменить запрос"); items[1].icon = 0xE711; items[1].danger = true; }
        g_adHotAct = 0;
        int c = appMenu(w, items);
        if (c == 0) adClick(AD_PROF, id);
        else if (c == 1) adClick(rel == 0 ? AD_ADD : rel == 2 ? AD_ACCEPT : AD_CANCEL, id);
        InvalidateRect(w, nullptr, FALSE);
        return 0;
    }
    case WM_CLOSE: DestroyWindow(w); return 0;
    case WM_DESTROY:
        g_adWnd = nullptr;
        g_adEd = nullptr;
        return 0;
    }
    return DefWindowProcW(w, msg, wp, lp);
}

static void frShowAdd() {
    if (g_adWnd) {
        ShowWindow(g_adWnd, SW_SHOWNORMAL);
        SetForegroundWindow(g_adWnd);
        SetFocus(g_adEd);
        return;
    }
    static bool reg = false;
    if (!reg) {
        WNDCLASSEXW wc = {};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = adProc;
        wc.hInstance = g_inst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hIcon = g_iconBig;
        wc.hIconSm = g_iconSmall;
        wc.style = CS_DROPSHADOW | CS_DBLCLKS;
        wc.lpszClassName = L"ArcSyncAddFriend_horr1zzon";
        RegisterClassExW(&wc);
        reg = true;
    }
    int ww = (int)FS(AD_W), wh = (int)FS(AD_H);
    // рядом с окном друзей: справа, если влезает, иначе слева
    RECT fr = {0, 0, 0, 0};
    if (g_frWnd) GetWindowRect(g_frWnd, &fr);
    MONITORINFO mi = {sizeof(mi)};
    GetMonitorInfoW(MonitorFromRect(&fr, MONITOR_DEFAULTTONEAREST), &mi);
    int gap = (int)FS(10);
    int x = fr.right + gap;
    if (x + ww > mi.rcWork.right) x = fr.left - gap - ww;
    if (x < mi.rcWork.left) x = max((int)mi.rcWork.left, (int)(fr.left + (fr.right - fr.left - ww) / 2));
    int y = max((int)mi.rcWork.top, min((int)fr.top, (int)mi.rcWork.bottom - wh));
    g_adWnd = CreateWindowExW(WS_EX_TOPMOST, L"ArcSyncAddFriend_horr1zzon", T(L"Lockstep - добавить друга"), WS_POPUP, x, y, ww, wh,
                              g_frWnd, nullptr, g_inst, nullptr);
    if (!g_adWnd) return;
    dlgFrame(g_adWnd, pal());
    g_adEd = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | ES_AUTOHSCROLL | WS_TABSTOP, 0, 0, 10, 10, g_adWnd, nullptr, g_inst, nullptr);
    edMenu(g_adEd);
    SendMessageW(g_adEd, WM_SETFONT, (WPARAM)g_frFont, TRUE);
    SendMessageW(g_adEd, EM_LIMITTEXT, 20, 0);
    SetWindowSubclass(g_adEd, adEditProc, 1, 0);
    accLock();
    g_adRes.clear();
    g_adQ.clear();
    g_adBusy = false;
    accUnlock();
    g_adScroll = 0;
    g_adHotAct = 0;
    g_adHotArg.clear();
    SetTimer(g_adWnd, 1, 1000, nullptr);  // сообщения внизу гаснут сами
    adLayout(nullptr);
    ShowWindow(g_adWnd, SW_SHOWNORMAL);
    SetForegroundWindow(g_adWnd);
    SetFocus(g_adEd);
}

// ---------- окно профиля ----------
// Отдельное большое окно: баннер, аватарка, ник и страна, "сейчас играет", часы в ARC Raiders (из Steam),
// статистика Lockstep, активность за неделю, привязки. Свой профиль, друга или игрока из поиска.
static const int PF_W = 780;
static int PF_H = 720;
static HWND g_pfAboutEd;  // поле "О себе" (только пока редактируем)
static RectF g_pfAboutR;
static std::vector<FrHit> g_pfHits;
static int g_pfHotAct = 0, g_pfPressAct = 0;
static std::wstring g_pfHotArg, g_pfPressArg;
static int g_pfScroll = 0, g_pfContentH = 0;
enum { PFA_CLOSE = 200, PFA_MORE, PFA_ABOUT, PFA_ABOUT_SAVE, PFA_ABOUT_CANCEL };

static std::wstring countryName(const std::wstring& cc) {
    if (cc.size() != 2) return L"";
    typedef int(WINAPI * GeoFn)(LPCWSTR, int, LPWSTR, int);
    static GeoFn fn = (GeoFn)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "GetGeoInfoEx");
    if (fn) {
        wchar_t b[128] = {};
        if (fn(cc.c_str(), 8 /* GEO_FRIENDLYNAME */, b, 128) > 0 && b[0]) return b;
    }
    return cc;
}
static std::wstring frAgo(double unixSec) {  // "сегодня", "вчера", "5 дн. назад", дата
    if (unixSec <= 0) return L"";
    FILETIME ft;
    GetSystemTimeAsFileTime(&ft);
    ULONGLONG now = (((ULONGLONG)ft.dwHighDateTime << 32) | ft.dwLowDateTime) / 10000000ULL - 11644473600ULL;
    double days = (now - unixSec) / 86400.0;
    if (days < 1) return T(L"сегодня");
    if (days < 2) return T(L"вчера");
    wchar_t b[64];
    if (days < 31) { swprintf(b, 64, T(L"%d дн. назад"), (int)days); return b; }
    return frDate(unixSec * 1000.0);
}

static void pfLayout(Graphics* g) {
    const Pal& P = pal();
    struct Swap {
        Swap() { std::swap(g_frHits, g_pfHits); std::swap(g_frHotAct, g_pfHotAct); std::swap(g_frHotArg, g_pfHotArg); }
        ~Swap() { std::swap(g_frHits, g_pfHits); std::swap(g_frHotAct, g_pfHotAct); std::swap(g_frHotArg, g_pfHotArg); }
    } sw;
    g_frHits.clear();
    Font fNick(g_ffSemi, FS(24), g_semiStyle, UnitPixel), fb(g_ffUI, FS(13.5f), FontStyleRegular, UnitPixel),
        fs(g_ffUI, FS(12.5f), FontStyleRegular, UnitPixel), fl(g_ffSemi, FS(11.5f), g_semiStyle, UnitPixel),
        fbtn(g_ffSemi, FS(12.5f), g_semiStyle, UnitPixel), fv(g_ffSemi, FS(21), g_semiStyle, UnitPixel),
        fBig(g_ffSemi, FS(36), g_semiStyle, UnitPixel), fn(g_ffSemi, FS(14.5f), g_semiStyle, UnitPixel),
        fx(g_ffUI, FS(10.5f), FontStyleRegular, UnitPixel), fGame(g_ffSemi, FS(17), g_semiStyle, UnitPixel),
        fchip(g_ffSemi, FS(11.5f), g_semiStyle, UnitPixel);
    REAL W0 = FS(PF_W), H0 = FS(PF_H), pad = FS(28);
    REAL so = -(REAL)g_pfScroll;
    if (g) drawAppBg(*g, (int)W0, (int)H0, P);
    accLock();
    ProfData d = g_pf;
    std::vector<FrRow> fr = g_fr;
    std::wstring myAv = g_accAvatar, myNick = g_accNick;
    accUnlock();
    bool me = g_frProfId == L"me";
    FrRow st;
    std::wstring nick = d.loaded && !d.nick.empty() ? d.nick : (me ? myNick : L"");
    std::wstring av = d.loaded ? d.av : (me ? myAv : L"");
    bool isFriend = false;
    if (me) st = frMe();
    else
        for (auto& r : fr)
            if (r.id == g_frProfId) { st = r; isFriend = true; if (nick.empty()) nick = r.nick; if (av.empty()) av = r.av; }
    bool stranger = !me && d.loaded && d.rel != 3;
    Color sc = st.st ? frRowColor(P, st) : withA(P.muted, 190);
    Color tint = st.st && !stranger ? sc : P.accent;
    auto cardShadow = [&](const RectF& c, REAL r) { fillRound(*g, Color(P.dark ? 60 : 18, 0, 0, 0), RectF(c.X, c.Y + FS(3), c.Width, c.Height), r); };
    auto label = [&](REAL x, REAL y, REAL w, const wchar_t* t) {
        if (g) drawTextIn(*g, T(t), &fl, P.muted, RectF(x + FS(2), y, w, FS(18)));
    };

    // ---------- баннер
    REAL bH = FS(150);
    if (g && so + bH > 0) {
        LinearGradientBrush lg(PointF(0, so), PointF(W0, so + bH), Color(255, (BYTE)(tint.GetR() * 0.5f), (BYTE)(tint.GetG() * 0.5f), (BYTE)(tint.GetB() * 0.5f)),
                               Color(255, P.bg.GetR(), P.bg.GetG(), P.bg.GetB()));
        g->FillRectangle(&lg, RectF(0, so, W0, bH));
        auto blob = [&](REAL cx, REAL cy, REAL r, BYTE a) {
            GraphicsPath gp;
            gp.AddEllipse(cx - r, cy - r, r * 2, r * 2);
            PathGradientBrush pb(&gp);
            pb.SetCenterColor(Color(a, tint.GetR(), tint.GetG(), tint.GetB()));
            Color e(0, tint.GetR(), tint.GetG(), tint.GetB());
            int n = 1;
            pb.SetSurroundColors(&e, &n);
            g->FillPath(&pb, &gp);
        };
        blob(W0 * 0.82f, so + bH * 0.1f, W0 * 0.34f, 120);
        blob(W0 * 0.35f, so + bH * 0.95f, W0 * 0.22f, 50);
        Pen lp(Color(P.dark ? 9 : 14, 255, 255, 255), 1.0f);
        for (REAL x = -bH; x < W0; x += FS(14)) g->DrawLine(&lp, x, so + bH, x + bH, so);
        LinearGradientBrush fade(PointF(0, so + bH * 0.4f), PointF(0, so + bH + 1), Color(0, P.bg.GetR(), P.bg.GetG(), P.bg.GetB()),
                                 Color(255, P.bg.GetR(), P.bg.GetG(), P.bg.GetB()));
        g->FillRectangle(&fade, RectF(0, so + bH * 0.4f, W0, bH * 0.6f + 1));
    }

    // ---------- левая колонка: аватарка, ник, страна, статус, кнопки, о себе, привязки
    REAL LX = pad, LW = FS(252);
    REAL avS = FS(132);
    RectF avr(LX, so + bH - avS * 0.62f, avS, avS);
    REAL ly = avr.GetBottom() + FS(16);
    if (g) {
        fillRound(*g, P.bg, RectF(avr.X - FS(5), avr.Y - FS(5), avr.Width + FS(10), avr.Height + FS(10)), avS * 0.24f);
        frAvatar(*g, P, av, nick, avr, (st.st && !stranger) ? &sc : nullptr, false);
        drawTextFit(*g, nick.c_str(), &fNick, P.text, RectF(LX, ly, LW, FS(32)), 0);
    }
    ly += FS(36);
    if (!d.cc.empty()) {  // страна
        if (g) {
            std::wstring cn = d.loc.empty() ? countryName(d.cc) : d.loc;
            REAL cw = min(LW, FS(36) + textW(*g, cn.c_str(), &fs) + FS(12));
            RectF cp(LX, ly, cw, FS(24));
            fillRound(*g, P.dark ? Color(30, 255, 255, 255) : Color(16, 0, 0, 0), cp, FS(12));
            RectF code(cp.X + FS(4), cp.Y + FS(4), FS(26), FS(16));
            fillRound(*g, withA(P.accent, 70), code, FS(8));
            drawTextIn(*g, d.cc.c_str(), &fx, P.text, code, 1);
            drawTextIn(*g, cn.c_str(), &fs, P.text, RectF(code.GetRight() + FS(7), cp.Y, cp.GetRight() - code.GetRight() - FS(9), cp.Height));
        }
        ly += FS(32);
    }
    if (g) {
        if (stranger) {
            const wchar_t* t = d.rel == 1 ? T(L"запрос отправлен") : d.rel == 2 ? T(L"хочет добавить вас в друзья") : T(L"не в друзьях");
            drawTextIn(*g, t, &fb, d.rel == 2 ? P.go : d.rel == 1 ? P.accent : P.muted, RectF(LX, ly, LW, FS(20)));
        } else {
            fillCircle(*g, sc, LX + FS(4.5f), ly + FS(10), FS(4));
            drawTextFit(*g, frStText(st).c_str(), &fb, sc, RectF(LX + FS(15), ly, LW - FS(15), FS(20)), 0);
            if (st.idle) drawZzz(*g, LX + FS(15) + min(LW - FS(40), textW(*g, frStText(st).c_str(), &fb)) + FS(6), ly + FS(10), FS(14), withA(P.muted, 200));
        }
        std::wstring sub;
        if ((me || stranger) && d.created > 0) sub = std::wstring(T(L"в Lockstep с ")) + frDate(d.created);
        else if (!me && d.since > 0) sub = std::wstring(T(L"в друзьях с ")) + frDate(d.since);
        drawTextIn(*g, sub.c_str(), &fs, P.muted, RectF(LX, ly + FS(22), LW, FS(18)));
    }
    ly += FS(52);
    // кнопки
    {
        RectF rb(LX, ly, LW, FS(36));
        if (me) frBtn(g, P, rb, L"Изменить ник", FA_NICK, L"", 0, &fbtn);
        else if (stranger) {
            if (d.rel == 0) frBtn(g, P, rb, L"Отправить запрос", FA_PADD, g_frProfId, 3, &fbtn);
            else if (d.rel == 2) frBtn(g, P, rb, L"Принять запрос", FA_PACCEPT, g_frProfId, 1, &fbtn);
            else { frHit(rb, FA_PCANCEL, g_frProfId); if (g) frCancelBtn(*g, P, rb, frIsHot(FA_PCANCEL, g_frProfId), &fbtn); }
        } else {
            RectF mb(LX + LW - FS(40), ly, FS(40), FS(36));
            frBtn(g, P, RectF(LX, ly, LW - FS(48), FS(36)), L"Скопировать ник", FA_COPYNICK, nick, 0, &fbtn);
            frHit(mb, PFA_MORE);
            if (g) {
                bool hot = frIsHot(PFA_MORE);
                glassCard(*g, P, mb, FS(9), (BYTE)((P.dark ? 120 : 200) + (hot ? 60 : 0)));
                for (int k = 0; k < 3; ++k) fillCircle(*g, P.text, mb.X + mb.Width / 2 - FS(6) + k * FS(6), mb.Y + mb.Height / 2, FS(1.8f));
            }
        }
        ly += FS(52);
    }
    // о себе
    bool editing = g_pfAboutEd != nullptr;
    if (d.loaded && (me || !d.about.empty())) {
        label(LX, ly, LW, L"О СЕБЕ");
        if (me && !editing) {  // "Изменить" справа от заголовка
            RectF er(LX + LW - FS(80), ly - FS(3), FS(80), FS(22));
            frHit(er, PFA_ABOUT);
            if (g) drawTextIn(*g, T(L"Изменить"), &fchip, frIsHot(PFA_ABOUT) ? P.text : P.accent, er, 2);
        }
        ly += FS(24);
        REAL ah = FS(96);
        if (!editing) {  // высота по тексту - одинаково и при рисовании, и при проверке наведения (g == nullptr),
                         // иначе зоны нажатия ниже съезжают относительно нарисованного
            bool ph = d.about.empty();
            const wchar_t* mt = ph ? T(L"Расскажите о себе: роль в отряде, когда обычно играете, ваш Discord...") : d.about.c_str();
            RectF lay(0, 0, LW - FS(28), FS(400)), bb;
            StringFormat sf;
            HDC mdc = g ? nullptr : GetDC(nullptr);
            {
                Graphics* mg = g ? g : new Graphics(mdc);
                mg->MeasureString(mt, -1, ph ? &fs : &fb, lay, &sf, &bb);
                if (!g) delete mg;
            }
            if (mdc) ReleaseDC(nullptr, mdc);
            ah = max(FS(56), bb.Height + FS(28));
        }
        RectF ac(LX, ly, LW, ah);
        g_pfAboutR = ac;
        if (me && !editing && d.about.empty()) frHit(ac, PFA_ABOUT);
        if (g) {
            glassCard(*g, P, ac, FS(14), P.dark ? 150 : 220);
            if (editing) {
                strokeRound(*g, withA(P.accent, 200), FS(1.2f), ac, FS(14));
                wchar_t cnt[16];
                swprintf(cnt, 16, L"%d/200", GetWindowTextLengthW(g_pfAboutEd));
                drawTextIn(*g, cnt, &fx, P.muted, RectF(ac.X, ac.GetBottom() - FS(22), ac.Width - FS(12), FS(18)), 2);
            } else if (d.about.empty()) {
                drawTextWrap(*g, T(L"Расскажите о себе: роль в отряде, когда обычно играете, ваш Discord..."), &fs,
                             frIsHot(PFA_ABOUT) ? P.text : withA(P.muted, 200), RectF(ac.X + FS(14), ac.Y + FS(12), ac.Width - FS(28), ac.Height - FS(16)));
            } else {
                drawTextWrap(*g, d.about.c_str(), &fb, P.text, RectF(ac.X + FS(14), ac.Y + FS(13), ac.Width - FS(28), ac.Height - FS(16)));
            }
        }
        if (g_pfAboutEd) {
            bool vis = ac.Y > 0 && ac.GetBottom() < H0;
            SetWindowPos(g_pfAboutEd, nullptr, (int)(ac.X + FS(13)), (int)(ac.Y + FS(11)), (int)(ac.Width - FS(26)), (int)(ac.Height - FS(36)),
                         SWP_NOZORDER | SWP_NOACTIVATE | (vis ? SWP_SHOWWINDOW : SWP_HIDEWINDOW));
        }
        ly += ah + FS(10);
        if (editing) {
            REAL bw = (LW - FS(8)) / 2;
            frBtn(g, P, RectF(LX, ly, bw, FS(32)), L"Отмена", PFA_ABOUT_CANCEL, L"", 0, &fbtn);
            frBtn(g, P, RectF(LX + bw + FS(8), ly, bw, FS(32)), L"Сохранить", PFA_ABOUT_SAVE, L"", 1, &fbtn);
            ly += FS(44);
        }
        ly += FS(8);
    }
    // привязки - компактно
    bool animating = false;
    if (d.loaded) {
        static const wchar_t* order[4] = {L"steam", L"discord", L"twitch", L"youtube"};
        static const wchar_t* names[4] = {L"Steam", L"Discord", L"Twitch", L"YouTube"};
        label(LX, ly, LW, L"ПРИВЯЗАННЫЕ АККАУНТЫ");
        ly += FS(24);
        int shown = 0;
        for (int i = 0; i < 4; ++i) {
            const ProfLink* l = nullptr;
            for (auto& x : d.links) if (x.p == order[i]) l = &x;
            if (!l && !me) continue;
            RectF rr(LX, ly, LW, FS(42));
            bool canOpen = l && !l->url.empty();
            int act = l ? FA_PLINK : FA_PLINKADD;
            std::wstring arg = l ? l->url : std::wstring(order[i]);
            frHit(rr, act, arg);
            bool hot = frIsHot(act, arg) && (canOpen || !l);
            float& hv = g_pfHover[i];
            float target = hot ? 1.0f : 0.0f;
            hv += (target - hv) * 0.3f;
            if (fabsf(target - hv) < 0.02f) hv = target;
            else animating = true;
            if (g) {
                glassCard(*g, P, rr, FS(11), (BYTE)((P.dark ? 140 : 210) + 50 * hv));
                if (hv > 0.01f) strokeRound(*g, withA(l ? brandColor(order[i]) : P.accent, (BYTE)(120 * hv)), 1.0f, rr, FS(11));
                drawBrand(*g, order[i], RectF(rr.X + FS(11), rr.Y + FS(10), FS(22), FS(22)), hv, l != nullptr);
                if (l) {
                    std::wstring nm = l->name.empty() ? std::wstring(names[i]) : l->name;
                    drawTextIn(*g, nm.c_str(), &fn, P.text, RectF(rr.X + FS(42), rr.Y, rr.Width - FS(70), rr.Height));
                    if (canOpen) {
                        REAL ax = rr.GetRight() - FS(20) + FS(3) * hv, ay = rr.Y + rr.Height / 2;
                        Pen ap(withA(P.text, (BYTE)(120 + 135 * hv)), FS(1.5f));
                        ap.SetStartCap(LineCapRound);
                        ap.SetEndCap(LineCapRound);
                        g->DrawLine(&ap, ax - FS(5), ay + FS(5), ax + FS(3), ay - FS(3));
                        g->DrawLine(&ap, ax - FS(2), ay - FS(3), ax + FS(3), ay - FS(3));
                        g->DrawLine(&ap, ax + FS(3), ay - FS(3), ax + FS(3), ay + FS(2));
                    }
                } else {
                    drawTextIn(*g, names[i], &fn, P.muted, RectF(rr.X + FS(42), rr.Y, FS(100), rr.Height));
                    drawTextIn(*g, T(L"Привязать"), &fchip, P.accent, RectF(rr.GetRight() - FS(100), rr.Y, FS(88), rr.Height), 2);
                }
            }
            ly += FS(48);
            ++shown;
        }
        if (shown == 0) {
            if (g) drawTextIn(*g, stranger ? T(L"Видны только друзьям") : T(L"Нет привязанных аккаунтов"), &fs, P.muted, RectF(LX + FS(2), ly, LW, FS(20)));
            ly += FS(26);
        }
    }

    // ---------- правая колонка
    REAL RX = LX + LW + FS(28), RW = W0 - pad - RX;
    REAL ry = so + bH + FS(6);
    if (d.loaded && !d.err.empty()) {
        if (g) drawTextWrap(*g, d.err.c_str(), &fb, P.bad, RectF(RX, ry, RW, FS(40)));
        ry += FS(50);
    } else if (!d.loaded) {
        if (g) drawTextIn(*g, T(L"Загрузка профиля..."), &fb, P.muted, RectF(RX, ry, RW, FS(24)));
        ry += FS(40);
    } else {
        // --- сейчас играет
        std::wstring game = d.game;
        bool arc = d.gid == L"1808500";
        if (!stranger && st.st == 2 && game.empty()) { game = L"ARC Raiders"; arc = true; }
        if (!stranger && !game.empty()) {
            label(RX, ry, RW, L"АКТИВНОСТЬ");
            ry += FS(24);
            RectF c(RX, ry, RW, FS(84));
            if (g) {
                // состояние: 0 - в игре, 1 - в Сперанце, 2 - в рейде, 3 - играет с тобой
                bool poly = arc && st.loc == 3 && !(!me && st.same);  // Учебный полигон
                bool downed = false;  // нокаут показываем только на оверлее друзей (рамка и разбитое сердце)
                int kind = !arc ? 0 : (!me && st.same) ? 3 : st.loc >= 2 ? 2 : st.loc == 1 ? 1 : 0;
                Color gc = downed ? P.bad : poly ? P.warn : kind == 3 ? FR_GOLD : kind == 2 ? P.go : kind == 1 ? P.accent : (arc ? FR_GOLD : P.accent);
                const wchar_t* head = downed ? T(L"Нокнут!") : poly ? T(L"На учебном полигоне") : kind == 3 ? T(L"Играет с тобой") : kind == 2 ? T(L"В рейде") : kind == 1 ? T(L"В Сперанце")
                                      : arc ? T(L"В игре") : T(L"Играет");
                cardShadow(c, FS(16));
                glassCard(*g, P, c, FS(16), P.dark ? 170 : 230);
                GraphicsPath gp;
                roundPath(gp, c.X, c.Y, c.Width, c.Height, FS(16));
                {  // мягкое свечение цвета состояния слева направо, по всей ширине (без резкого края)
                    LinearGradientBrush gl(PointF(c.X - 1, 0), PointF(c.GetRight() + 1, 0), withA(gc, P.dark ? 58 : 40), withA(gc, 0));
                    Color cs[3] = {withA(gc, P.dark ? 58 : 40), withA(gc, P.dark ? 16 : 10), withA(gc, 0)};
                    REAL ps[3] = {0, 0.55f, 1};
                    gl.SetInterpolationColors(cs, ps, 3);
                    g->FillPath(&gl, &gp);
                }
                strokeRound(*g, withA(gc, 70), 1.0f, c, FS(16));
                {  // уголки "прицела", как у кнопок программы
                    Pen bp(withA(gc, 220), FS(2));
                    bp.SetStartCap(LineCapRound);
                    bp.SetEndCap(LineCapRound);
                    REAL o = FS(7), L = FS(13);
                    PointF tl[3] = {PointF(c.X + o, c.Y + o + L), PointF(c.X + o, c.Y + o), PointF(c.X + o + L, c.Y + o)};
                    PointF br[3] = {PointF(c.GetRight() - o, c.GetBottom() - o - L), PointF(c.GetRight() - o, c.GetBottom() - o),
                                    PointF(c.GetRight() - o - L, c.GetBottom() - o)};
                    g->DrawLines(&bp, tl, 3);
                    g->DrawLines(&bp, br, 3);
                }
                // значок состояния в круге с тонким кольцом
                REAL ic = FS(48), ix = c.X + FS(20), iy = c.Y + (c.Height - ic) / 2, cx = ix + ic / 2, cy = iy + ic / 2;
                fillCircle(*g, withA(gc, 40), cx, cy, ic / 2);
                {
                    Pen rp(withA(gc, 150), FS(1.5f));
                    g->DrawEllipse(&rp, ix + FS(1), iy + FS(1), ic - FS(2), ic - FS(2));
                    Pen ip(gc, FS(2));
                    ip.SetStartCap(LineCapRound);
                    ip.SetEndCap(LineCapRound);
                    if (kind == 2 || kind == 3) {  // прицел
                        REAL r = FS(9);
                        g->DrawEllipse(&ip, cx - r, cy - r, 2 * r, 2 * r);
                        g->DrawLine(&ip, cx, cy - r - FS(5), cx, cy - r + FS(3));
                        g->DrawLine(&ip, cx, cy + r - FS(3), cx, cy + r + FS(5));
                        g->DrawLine(&ip, cx - r - FS(5), cy, cx - r + FS(3), cy);
                        g->DrawLine(&ip, cx + r - FS(3), cy, cx + r + FS(5), cy);
                        fillCircle(*g, gc, cx, cy, FS(2));
                    } else if (kind == 1) {  // дом (Сперанца)
                        PointF roof[3] = {PointF(cx - FS(11), cy - FS(1)), PointF(cx, cy - FS(10)), PointF(cx + FS(11), cy - FS(1))};
                        g->DrawLines(&ip, roof, 3);
                        g->DrawRectangle(&ip, cx - FS(7.5f), cy - FS(1), FS(15), FS(11));
                        g->DrawLine(&ip, cx, cy + FS(10), cx, cy + FS(5));
                    } else {  // "в игре" - геймпад: корпус с ручками, крестовина слева, две кнопки справа
                        GraphicsPath pad;
                        REAL w2 = FS(13), h2 = FS(7.5f);
                        pad.AddArc(cx - w2, cy - h2, FS(10), FS(10), 180, 90);
                        pad.AddLine(cx - w2 + FS(5), cy - h2, cx + w2 - FS(5), cy - h2);
                        pad.AddArc(cx + w2 - FS(10), cy - h2, FS(10), FS(10), 270, 90);
                        pad.AddBezier(PointF(cx + w2, cy - h2 + FS(5)), PointF(cx + w2 + FS(1.5f), cy + FS(6)),
                                      PointF(cx + w2 + FS(1), cy + h2 + FS(3)), PointF(cx + w2 - FS(4), cy + h2 + FS(2)));
                        pad.AddBezier(PointF(cx + w2 - FS(4), cy + h2 + FS(2)), PointF(cx + FS(6), cy + h2 - FS(1)),
                                      PointF(cx + FS(4), cy + FS(3)), PointF(cx, cy + FS(3)));
                        pad.AddBezier(PointF(cx, cy + FS(3)), PointF(cx - FS(4), cy + FS(3)), PointF(cx - FS(6), cy + h2 - FS(1)),
                                      PointF(cx - w2 + FS(4), cy + h2 + FS(2)));
                        pad.AddBezier(PointF(cx - w2 + FS(4), cy + h2 + FS(2)), PointF(cx - w2 - FS(1), cy + h2 + FS(3)),
                                      PointF(cx - w2 - FS(1.5f), cy + FS(6)), PointF(cx - w2, cy - h2 + FS(5)));
                        pad.CloseFigure();
                        Pen pp(gc, FS(1.8f));
                        pp.SetLineJoin(LineJoinRound);
                        g->DrawPath(&pp, &pad);
                        Pen dp(gc, FS(1.8f));
                        dp.SetStartCap(LineCapRound);
                        dp.SetEndCap(LineCapRound);
                        REAL lx = cx - FS(6.5f), ly2 = cy - FS(1.5f);
                        g->DrawLine(&dp, lx - FS(3), ly2, lx + FS(3), ly2);
                        g->DrawLine(&dp, lx, ly2 - FS(3), lx, ly2 + FS(3));
                        fillCircle(*g, gc, cx + FS(5), cy - FS(0.5f), FS(1.6f));
                        fillCircle(*g, gc, cx + FS(8.5f), cy - FS(3.5f), FS(1.6f));
                    }
                }
                // справа: минуты в рейде крупно
                REAL rightW = 0;
                if (kind >= 2 && !poly && st.rt >= 0) {
                    wchar_t mb[16];
                    swprintf(mb, 16, L"%d", st.rt);
                    REAL nw = textW(*g, mb, &fv), uw = textW(*g, T(L"мин"), &fs);
                    REAL rx = c.GetRight() - FS(26) - nw - uw - FS(4);
                    drawTextIn(*g, mb, &fv, P.text, RectF(rx, c.Y + FS(16), nw + FS(4), FS(30)));
                    drawTextIn(*g, T(L"мин"), &fs, P.muted, RectF(rx + nw + FS(4), c.Y + FS(24), uw + FS(4), FS(20)));
                    REAL lw = textW(*g, T(L"в рейде"), &fx);
                    drawTextIn(*g, T(L"в рейде"), &fx, withA(P.muted, 220), RectF(c.GetRight() - FS(26) - lw, c.Y + FS(48), lw + FS(4), FS(16)));
                    rightW = max(nw + uw + FS(4), lw) + FS(36);
                    Pen sp(P.dark ? Color(30, 255, 255, 255) : Color(22, 0, 0, 0), 1.0f);
                    g->DrawLine(&sp, c.GetRight() - rightW, c.Y + FS(18), c.GetRight() - rightW, c.GetBottom() - FS(18));
                }
                REAL tx = ix + ic + FS(16), tw = c.GetRight() - tx - FS(16) - rightW;
                drawTextFit(*g, head, &fGame, P.text, RectF(tx, c.Y + FS(17), tw, FS(26)), 0);
                // вторая строка: точка "сейчас", игра и бездействие
                fillCircle(*g, gc, tx + FS(4), c.Y + FS(56), FS(3.5f));
                std::wstring sub = game;
                if (st.idle) sub += std::wstring(L" · ") + T(L"бездействует");
                drawTextFit(*g, sub.c_str(), &fs, P.muted, RectF(tx + FS(13), c.Y + FS(46), tw - FS(13), FS(20)), 0);
            }
            ry += FS(98);
        }
        // --- ARC Raiders из Steam: часы + уровень, возраст аккаунта, баны
        if (d.stLinked && d.arcOk != -3) {
            label(RX, ry, RW, L"ARC RAIDERS · STEAM");
            ry += FS(24);
            bool chips = d.level >= 0 || d.stCreated > 0 || d.bansOk;
            RectF c(RX, ry, RW, chips ? FS(150) : FS(104));
            if (g) {
                cardShadow(c, FS(16));
                glassCard(*g, P, c, FS(16), P.dark ? 160 : 225);
                REAL topH = FS(104);
                if (d.arcOk == 1) {
                    wchar_t b[32];
                    swprintf(b, 32, L"%d", d.arcMin / 60);
                    REAL hx = c.X + FS(22);
                    drawTextIn(*g, b, &fBig, P.text, RectF(hx, c.Y + FS(12), FS(200), FS(48)));
                    REAL bw = textW(*g, b, &fBig);
                    drawTextIn(*g, T(L"ч"), &fGame, P.muted, RectF(hx + bw + FS(5), c.Y + FS(27), FS(40), FS(24)));
                    drawTextIn(*g, T(L"в игре всего"), &fs, P.muted, RectF(hx, c.Y + FS(62), FS(200), FS(18)));
                    REAL cw = (c.Width - FS(40)) / 3;
                    Pen sep(P.dark ? Color(28, 255, 255, 255) : Color(22, 0, 0, 0), 1.0f);
                    for (int k = 1; k < 3; ++k) {
                        REAL cx = c.X + FS(20) + cw * k;
                        g->DrawLine(&sep, cx - FS(10), c.Y + FS(18), cx - FS(10), c.Y + topH - FS(16));
                        const wchar_t* lb = k == 1 ? T(L"за 2 недели") : T(L"последний запуск");
                        std::wstring v = k == 1 ? (d.arc2w > 0 ? frHours(d.arc2w) : std::wstring(T(L"не играл"))) : (d.arcLast > 0 ? frAgo(d.arcLast) : std::wstring(L"—"));
                        drawTextIn(*g, lb, &fs, P.muted, RectF(cx, c.Y + FS(26), cw - FS(14), FS(18)));
                        drawTextIn(*g, v.c_str(), &fn, P.text, RectF(cx, c.Y + FS(46), cw - FS(14), FS(22)));
                    }
                } else {
                    const wchar_t* t1 = d.arcOk == -1 ? T(L"Игровая информация скрыта в Steam")
                                        : d.arcOk == 2 ? T(L"ARC Raiders нет на этом аккаунте Steam")
                                        : d.arcOk == -2 ? T(L"Steam сейчас не ответил - попробуем еще раз через 5 минут")
                                                        : T(L"Получаем данные из Steam...");
                    const wchar_t* t2 = d.arcOk == -1 && me ? T(L"Откройте ее в настройках приватности Steam, чтобы друзья видели ваши часы") : nullptr;
                    drawBrand(*g, L"steam", RectF(c.X + FS(22), c.Y + (topH - FS(34)) / 2, FS(34), FS(34)), 0, d.arcOk != -1);
                    REAL tx = c.X + FS(72);
                    drawTextWrap(*g, t1, &fn, P.text, RectF(tx, c.Y + (t2 ? FS(22) : FS(34)), c.GetRight() - tx - FS(16), FS(40)));
                    if (t2) drawTextWrap(*g, t2, &fs, P.muted, RectF(tx, c.Y + FS(50), c.GetRight() - tx - FS(16), FS(40)));
                }
                if (chips) {  // нижняя полоса: уровень Steam, возраст аккаунта, баны
                    Pen sep(P.dark ? Color(26, 255, 255, 255) : Color(20, 0, 0, 0), 1.0f);
                    g->DrawLine(&sep, c.X + FS(16), c.Y + topH, c.GetRight() - FS(16), c.Y + topH);
                    REAL cx = c.X + FS(18), cy = c.Y + topH + FS(12);
                    auto chip = [&](const std::wstring& t, Color fg, Color bgc) {
                        REAL w = textW(*g, t.c_str(), &fchip) + FS(22);
                        if (cx + w > c.GetRight() - FS(12)) return;
                        RectF r(cx, cy, w, FS(24));
                        fillRound(*g, bgc, r, FS(12));
                        drawTextIn(*g, t.c_str(), &fchip, fg, r, 1);
                        cx += w + FS(8);
                    };
                    Color neutralBg = P.dark ? Color(30, 255, 255, 255) : Color(16, 0, 0, 0);
                    if (d.level >= 0) {
                        wchar_t b[48];
                        swprintf(b, 48, T(L"Steam ур. %d"), d.level);
                        chip(b, P.text, neutralBg);
                    }
                    if (d.stCreated > 0) {
                        FILETIME ft;
                        GetSystemTimeAsFileTime(&ft);
                        double nowS = (double)((((ULONGLONG)ft.dwHighDateTime << 32) | ft.dwLowDateTime) / 10000000ULL - 11644473600ULL);
                        int yrs = (int)((nowS - d.stCreated) / (365.25 * 86400));
                        wchar_t b[64];
                        if (yrs >= 1) swprintf(b, 64, T(L"аккаунту %d лет"), yrs);
                        else swprintf(b, 64, T(L"аккаунт моложе года"));
                        chip(b, yrs >= 1 ? P.text : FR_GOLD, yrs >= 1 ? neutralBg : withA(FR_GOLD, 40));
                    }
                    if (d.bansOk) {
                        if (!d.vac && !d.gban && !d.comm) chip(T(L"банов нет"), P.go, withA(P.go, 40));
                        else {
                            wchar_t b[96];
                            if (d.vac) swprintf(b, 96, T(L"VAC-бан: %d · %d дн. назад"), d.vac, d.banDays);
                            else if (d.gban) swprintf(b, 96, T(L"игровой бан: %d · %d дн. назад"), d.gban, d.banDays);
                            else swprintf(b, 96, T(L"бан сообщества Steam"));
                            chip(b, P.bad, withA(P.bad, 40));
                        }
                    }
                }
            }
            ry += c.Height + FS(14);
        }
        // --- статистика Lockstep: 4 карточки
        label(RX, ry, RW, L"СТАТИСТИКА LOCKSTEP");
        ry += FS(24);
        {
            struct Cell { std::wstring v, l; bool gold; };
            std::vector<Cell> cells;
            auto avgRaid = [&]() { return d.raids > 0 ? frHours(d.raidMin / d.raids) : std::wstring(L"—"); };
            if (me || stranger) {
                cells = {{std::to_wstring(d.raids), T(L"рейдов"), false}, {frHours(d.raidMin), T(L"в рейдах"), false},
                         {frHours(d.sperMin), T(L"в Сперанце"), false}, {avgRaid(), T(L"средний рейд"), false}};
            } else {
                cells = {{std::to_wstring(max(0, d.together)), T(L"рейдов вместе"), true}, {frHours(d.togetherMin), T(L"вместе в рейдах"), true},
                         {d.lastTogether > 0 ? frAgo(d.lastTogether / 1000.0) : std::wstring(L"—"), T(L"последний вместе"), true},
                         {std::to_wstring(d.raids), T(L"рейдов всего"), false}};
            }
            REAL cw = (RW - FS(30)) / 4;
            for (int i = 0; i < 4; ++i) {
                RectF cr(RX + i * (cw + FS(10)), ry, cw, FS(78));
                if (g) {
                    glassCard(*g, P, cr, FS(14), P.dark ? 150 : 220);
                    drawTextFit(*g, cells[i].v.c_str(), &fv, cells[i].gold ? frStColor(P, 2, 1) : P.text, RectF(cr.X + FS(6), cr.Y + FS(12), cr.Width - FS(12), FS(30)), 1);
                    drawTextFit(*g, cells[i].l.c_str(), &fs, P.muted, RectF(cr.X + FS(6), cr.Y + FS(46), cr.Width - FS(12), FS(18)), 1);
                }
            }
            ry += FS(92);
        }
        // --- активность за 7 дней: часы в игре по дням, итог за неделю
        {
            int tot = 0;
            for (int v : d.week) tot += v;
            label(RX, ry, RW, L"АКТИВНОСТЬ ЗА 7 ДНЕЙ");
            if (g) {
                std::wstring t = frHours(tot) + T(L" за неделю");
                drawTextIn(*g, t.c_str(), &fchip, P.text, RectF(RX, ry - FS(1), RW, FS(18)), 2);
            }
            ry += FS(24);
            RectF cr(RX, ry, RW, FS(128));
            if (g) {
                glassCard(*g, P, cr, FS(14), P.dark ? 150 : 220);
                int mx = 1;
                for (int v : d.week) mx = max(mx, v);
                static const wchar_t* dn[7] = {L"пн", L"вт", L"ср", L"чт", L"пт", L"сб", L"вс"};
                static const wchar_t* dnEn[7] = {L"Mo", L"Tu", L"We", L"Th", L"Fr", L"Sa", L"Su"};
                static const wchar_t* dnDe[7] = {L"Mo", L"Di", L"Mi", L"Do", L"Fr", L"Sa", L"So"};
                SYSTEMTIME now;
                GetLocalTime(&now);
                int today = (now.wDayOfWeek + 6) % 7;
                REAL bw = (cr.Width - FS(32)) / 7, top = cr.Y + FS(30), hMax = FS(60);
                for (int i = 0; i < 7; ++i) {
                    REAL bx = cr.X + FS(16) + i * bw;
                    REAL hgt = hMax * d.week[i] / mx;
                    if (d.week[i] > 0) hgt = max(hgt, FS(4));
                    RectF bar(bx + bw * 0.28f, top + hMax - hgt, bw * 0.44f, max(hgt, FS(3)));
                    if (d.week[i] > 0) {
                        LinearGradientBrush lb(PointF(0, bar.Y), PointF(0, bar.GetBottom() + 1), withA(P.accent, i == 6 ? 255 : 200), withA(P.accent, i == 6 ? 150 : 90));
                        GraphicsPath bp;
                        roundPath(bp, bar.X, bar.Y, bar.Width, bar.Height, FS(4));
                        g->FillPath(&lb, &bp);
                        drawTextIn(*g, frHours(d.week[i]).c_str(), &fx, P.muted, RectF(bx, bar.Y - FS(17), bw, FS(15)), 1);
                    } else fillRound(*g, withA(P.muted, 40), bar, FS(2));
                    int wd = (today - 6 + i + 14) % 7;
                    drawTextIn(*g, g_lang == 2 ? dnDe[wd] : g_lang == 1 ? dnEn[wd] : dn[wd], &fx, i == 6 ? P.text : P.muted, RectF(bx, top + hMax + FS(8), bw, FS(16)), 1);
                }
            }
            ry += FS(140);
        }
    }
    if (g && g_pfWnd) {
        if (animating) SetTimer(g_pfWnd, 3, 16, nullptr);
        else KillTimer(g_pfWnd, 3);
    }
    g_pfContentH = (int)(max(ly, ry) + FS(12) - so);
    if (g && g_pfContentH > H0) {
        REAL th = max(FS(30), H0 * H0 / g_pfContentH);
        REAL ty = (H0 - th) * g_pfScroll / (g_pfContentH - H0);
        fillRound(*g, withA(P.muted, 110), RectF(W0 - FS(8), ty, FS(4), th), FS(2));
    }
    // закрыть - поверх всего
    {
        RectF r(W0 - FS(44), FS(14), FS(30), FS(30));  // как во всех окнах программы
        frHit(r, PFA_CLOSE);
        if (g) {
            bool hot = frIsHot(PFA_CLOSE);
            if (hot) fillRound(*g, withA(P.bad, 200), r, FS(7));
            Pen x(hot ? Color(255, 255, 255, 255) : P.muted, FS(1.6f));
            x.SetStartCap(LineCapRound);
            x.SetEndCap(LineCapRound);
            REAL c = FS(5), cx = r.X + r.Width / 2, cy = r.Y + r.Height / 2;
            g->DrawLine(&x, cx - c, cy - c, cx + c, cy + c);
            g->DrawLine(&x, cx - c, cy + c, cx + c, cy - c);
        }
    }
    if (g) dlgChrome(*g, P, PF_W, PF_H, false, false);
    if (g) {
        accLock();
        std::wstring m = g_accMsg;
        bool bad = g_accMsgBad, fresh = g_accMsg[0] && GetTickCount64() - g_accMsgAt < 6000;
        accUnlock();
        if (fresh) {
            Color mc = bad ? P.bad : P.go;
            RectF bx(W0 / 2 - FS(220), H0 - FS(58), FS(440), FS(42));
            fillRound(*g, Color(110, 0, 0, 0), RectF(bx.X, bx.Y + FS(3), bx.Width, bx.Height), FS(10));
            fillRound(*g, P.card, bx, FS(10));
            fillRound(*g, withA(mc, P.dark ? 46 : 34), bx, FS(10));
            strokeRound(*g, withA(mc, 170), 1.0f, bx, FS(10));
            drawTextIn(*g, m.c_str(), &fs, mc, RectF(bx.X + FS(14), bx.Y, bx.Width - FS(28), bx.Height));
        }
    }
}

static int pfHitAt(REAL x, REAL y) {
    pfLayout(nullptr);
    for (int i = (int)g_pfHits.size() - 1; i >= 0; --i)
        if (g_pfHits[i].r.Contains(x, y)) return i;
    return -1;
}
static void pfAboutEnd() {
    if (g_pfAboutEd) DestroyWindow(g_pfAboutEd);
    g_pfAboutEd = nullptr;
    if (g_pfWnd) { SetFocus(g_pfWnd); InvalidateRect(g_pfWnd, nullptr, FALSE); }
}
static void pfAboutSave() {
    if (!g_pfAboutEd) return;
    int n = GetWindowTextLengthW(g_pfAboutEd);
    std::wstring t(n + 1, 0);
    GetWindowTextW(g_pfAboutEd, &t[0], n + 1);
    t.resize(n);
    // JSON: строки по отдельности, перенос строки - \n
    std::string body = "{\"text\":\"";
    std::wstring clean;
    for (wchar_t c : t) if (c != L'\r') clean += c;
    size_t st = 0;
    for (size_t k = 0; k <= clean.size(); ++k)
        if (k == clean.size() || clean[k] == L'\n') {
            if (st) body += "\\n";
            body += jEsc(clean.substr(st ? st : 0, k - (st ? st : 0)));
            st = k + 1;
        }
    body += "\"}";
    accLock();
    g_pf.about = clean;
    accUnlock();
    pfAboutEnd();
    accPush([body]() {
        std::string out;
        int code = apiCall(L"POST", L"/a/about", body, &out);
        JV j;
        if (code == 200 && jParseUtf8(out, j) && j[L"ok"].t) {
            accLock();
            if (g_frProfId == L"me") g_pf.about = j[L"about"].str();
            accUnlock();
            accSetMsg(L"Сохранено", false);
        } else accSetMsg(code == 0 ? L"Нет связи с сервером Lockstep" : L"Не удалось сохранить", true);
        if (g_pfWnd) PostMessageW(g_pfWnd, WM_ACC_UPDATE, 0, 0);
    });
}
static LRESULT CALLBACK pfAboutProc(HWND e, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR) {
    if (msg == WM_KEYDOWN && wp == VK_ESCAPE) { pfAboutEnd(); return 0; }
    if (msg == WM_KEYDOWN && wp == VK_RETURN && (GetKeyState(VK_CONTROL) & 0x8000)) { pfAboutSave(); return 0; }
    if (msg == WM_CHAR && (wp == 27 || ((GetKeyState(VK_CONTROL) & 0x8000) && wp == 10))) return 0;
    if (msg == WM_CHAR && wp == L'\r') {  // не больше 4 строк
        int lines = (int)SendMessageW(e, EM_GETLINECOUNT, 0, 0);
        if (lines >= 4) return 0;
    }
    return DefSubclassProc(e, msg, wp, lp);
}
static void pfAboutStart() {
    if (g_pfAboutEd || !g_pfWnd) return;
    g_pfAboutEd = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN, 0, 0, 10, 10, g_pfWnd, nullptr, g_inst, nullptr);
    edMenu(g_pfAboutEd);
    SendMessageW(g_pfAboutEd, WM_SETFONT, (WPARAM)g_frFont, TRUE);
    SendMessageW(g_pfAboutEd, EM_LIMITTEXT, 200, 0);
    SetWindowSubclass(g_pfAboutEd, pfAboutProc, 1, 0);
    accLock();
    std::wstring a = g_pf.about;
    accUnlock();
    std::wstring w;
    for (wchar_t c : a) { if (c == L'\n') w += L"\r\n"; else w += c; }
    SetWindowTextW(g_pfAboutEd, w.c_str());
    pfLayout(nullptr);  // поставить поле на место
    SetFocus(g_pfAboutEd);
    SendMessageW(g_pfAboutEd, EM_SETSEL, w.size(), w.size());
    InvalidateRect(g_pfWnd, nullptr, FALSE);
}
static void pfClick(int act, const std::wstring& arg) {
    switch (act) {
    case PFA_CLOSE: DestroyWindow(g_pfWnd); return;
    case PFA_MORE: {
        std::vector<PopItem> items(1);
        items[0].text = T(L"Удалить из друзей");
        items[0].icon = 0xE74D;
        items[0].danger = true;
        g_pfHotAct = 0;
        if (appMenu(g_pfWnd, items) == 0) {
            std::wstring nick;
            accLock();
            nick = g_pf.nick;
            accUnlock();
            frRemoveFriend(g_frProfId, nick);
        }
        break;
    }
    case FA_NICK: showProfileDialog(g_pfWnd); break;
    case PFA_ABOUT: pfAboutStart(); return;
    case PFA_ABOUT_SAVE: pfAboutSave(); return;
    case PFA_ABOUT_CANCEL: pfAboutEnd(); return;
    case FA_COPYNICK: frCopyText(arg); break;
    case FA_PLINK: if (!arg.empty()) ShellExecuteW(nullptr, L"open", arg.c_str(), nullptr, nullptr, SW_SHOWNORMAL); break;
    case FA_PLINKADD: { auto p = arg; accPush([p]() { accBrowserFlow(p, true); }); break; }
    case FA_PADD: frSendAdd(arg); break;
    case FA_PACCEPT: frSendAccept(arg); break;
    case FA_PCANCEL: frSendCancel(arg); break;
    }
    if (g_pfWnd) InvalidateRect(g_pfWnd, nullptr, FALSE);
    frRepaint();
}

static LRESULT CALLBACK pfProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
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
            pfLayout(&g);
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
        if (wp == 4) {  // раз в 30 секунд - свежие данные (во что играет, часы)
            if (!g_frProfId.empty()) {
                std::wstring sid = g_frProfId == L"me" ? L"" : g_frProfId;
                accPush([sid]() {
                    std::string out;
                    int code = apiCall(L"POST", L"/a/profile", "{\"id\":\"" + u8(sid) + "\"}", &out);
                    ProfData d = frParseProfile(code, out);
                    accLock();
                    if (d.err.empty() && ((g_frProfId == L"me" && sid.empty()) || g_frProfId == sid)) g_pf = d;
                    accUnlock();
                    if (g_pfWnd) PostMessageW(g_pfWnd, WM_ACC_UPDATE, 0, 0);
                });
            }
            return 0;
        }
        InvalidateRect(w, nullptr, FALSE);
        return 0;
    case WM_ACC_UPDATE:
        InvalidateRect(w, nullptr, FALSE);
        return 0;
    case WM_MOUSEMOVE: {
        int h = pfHitAt((short)LOWORD(lp), (short)HIWORD(lp));
        int ha = h >= 0 ? g_pfHits[h].act : 0;
        std::wstring hs = h >= 0 ? g_pfHits[h].arg : L"";
        if (ha != g_pfHotAct || hs != g_pfHotArg) { g_pfHotAct = ha; g_pfHotArg = hs; InvalidateRect(w, nullptr, FALSE); }
        TRACKMOUSEEVENT t = {sizeof(t), TME_LEAVE, w, 0};
        TrackMouseEvent(&t);
        SetCursor(LoadCursorW(nullptr, h >= 0 ? IDC_HAND : IDC_ARROW));
        return 0;
    }
    case WM_MOUSELEAVE:
        if (g_pfHotAct) { g_pfHotAct = 0; g_pfHotArg.clear(); InvalidateRect(w, nullptr, FALSE); }
        return 0;
    case WM_SETCURSOR:
        if ((HWND)wp == w && LOWORD(lp) == HTCLIENT) return TRUE;
        break;
    case WM_CTLCOLOREDIT: {
        const Pal& P = pal();
        HDC dc = (HDC)wp;
        SetTextColor(dc, RGB(P.text.GetR(), P.text.GetG(), P.text.GetB()));
        SetBkColor(dc, RGB(P.chip.GetR(), P.chip.GetG(), P.chip.GetB()));
        return (LRESULT)g_frBrush;
    }
    case WM_COMMAND:
        if (HIWORD(wp) == EN_CHANGE) InvalidateRect(w, nullptr, FALSE);
        return 0;
    case WM_MOUSEWHEEL: {
        int maxS = max(0, (int)(g_pfContentH - FS(PF_H)));
        g_pfScroll = max(0, min(maxS, g_pfScroll - GET_WHEEL_DELTA_WPARAM(wp) * (int)FS(48) / 120));
        InvalidateRect(w, nullptr, FALSE);
        return 0;
    }
    case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK: {
        int h = pfHitAt((short)LOWORD(lp), (short)HIWORD(lp));
        if (h >= 0) {
            g_pfPressAct = g_pfHits[h].act;
            g_pfPressArg = g_pfHits[h].arg;
            SetCapture(w);
        } else {  // пустое место - тащим окно
            ReleaseCapture();
            SendMessageW(w, WM_NCLBUTTONDOWN, HTCAPTION, 0);
        }
        return 0;
    }
    case WM_LBUTTONUP: {
        int pa = g_pfPressAct;
        std::wstring pg = g_pfPressArg;
        g_pfPressAct = 0;
        if (GetCapture() == w) ReleaseCapture();
        if (!pa) return 0;
        int h = pfHitAt((short)LOWORD(lp), (short)HIWORD(lp));
        if (h >= 0 && g_pfHits[h].act == pa && g_pfHits[h].arg == pg) pfClick(pa, pg);
        return 0;
    }
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE) DestroyWindow(w);
        return 0;
    case WM_CLOSE: DestroyWindow(w); return 0;
    case WM_DESTROY:
        g_pfWnd = nullptr;
        g_pfAboutEd = nullptr;
        g_frProfId.clear();
        frRepaint();
        return 0;
    }
    return DefWindowProcW(w, msg, wp, lp);
}

// открыть (или переключить) окно профиля
static void pfShow() {
    g_pfScroll = 0;
    if (g_pfAboutEd) { DestroyWindow(g_pfAboutEd); g_pfAboutEd = nullptr; }
    if (g_pfWnd) {
        ShowWindow(g_pfWnd, SW_SHOWNORMAL);
        SetForegroundWindow(g_pfWnd);
        InvalidateRect(g_pfWnd, nullptr, FALSE);
        return;
    }
    static bool reg = false;
    if (!reg) {
        WNDCLASSEXW wc = {};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = pfProc;
        wc.hInstance = g_inst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hIcon = g_iconBig;
        wc.hIconSm = g_iconSmall;
        wc.style = CS_DROPSHADOW | CS_DBLCLKS;
        wc.lpszClassName = L"ArcSyncUserProfile_horr1zzon";
        RegisterClassExW(&wc);
        reg = true;
    }
    RECT fr = {0, 0, 0, 0};
    if (g_frWnd) GetWindowRect(g_frWnd, &fr);
    MONITORINFO mi = {sizeof(mi)};
    GetMonitorInfoW(MonitorFromRect(&fr, MONITOR_DEFAULTTONEAREST), &mi);
    PF_H = min(740, (int)((mi.rcWork.bottom - mi.rcWork.top) * 96.0 / g_frDpi) - 40);
    int ww = (int)FS(PF_W), wh = (int)FS(PF_H), gap = (int)FS(10);
    // рядом с окном друзей; если открыто окно поиска - рядом с ним
    RECT anchor = fr;
    if (g_adWnd) GetWindowRect(g_adWnd, &anchor);
    int x = anchor.right + gap;
    if (x + ww > mi.rcWork.right) x = min((LONG)fr.left, anchor.left) - gap - ww;
    if (x < mi.rcWork.left) x = mi.rcWork.left + (mi.rcWork.right - mi.rcWork.left - ww) / 2;
    int y = max((int)mi.rcWork.top, min((int)fr.top, (int)mi.rcWork.bottom - wh));
    g_pfWnd = CreateWindowExW(WS_EX_TOPMOST, L"ArcSyncUserProfile_horr1zzon", T(L"Lockstep - профиль"), WS_POPUP, x, y, ww, wh, g_frWnd, nullptr, g_inst,
                              nullptr);
    if (!g_pfWnd) return;
    dlgFrame(g_pfWnd, pal());
    g_pfHotAct = 0;
    g_pfHotArg.clear();
    SetTimer(g_pfWnd, 1, 1000, nullptr);   // сообщения гаснут, статус обновляется
    SetTimer(g_pfWnd, 4, 30000, nullptr);  // свежие данные с сервера
    ShowWindow(g_pfWnd, SW_SHOWNORMAL);
    SetForegroundWindow(g_pfWnd);
}

// ---------- окно "Друзья поверх игры" ----------
// Отдельное окно поверх игры, как таймер: свое место на экране, своя горячая клавиша (по умолчанию Ctrl+Alt+F).
// Закреплено - клики проходят в игру; в режиме свободного перемещения (Ctrl+Alt+L) его можно перетащить мышью.
static HDC g_stDC;
static HBITMAP g_stDib;
static void* g_stBits;
static int g_stW, g_stH;
static std::wstring g_stSig;
static bool g_pnDragging = false;
static bool g_pnForce = false;     // перерисовать сразу, без паузы 250 мс
static int g_pnEdges = 0;          // тянем за край - меняем размер
static POINT g_pnStartPt;
static RECT g_pnStartRc;
static int g_pnStartScale = 0;
static int panelScale() { return g_pnScale ? g_pnScale : cfg.scale; }
static int panelDpi() {
    HDC d = GetDC(nullptr);
    int v = GetDeviceCaps(d, LOGPIXELSY);
    ReleaseDC(nullptr, d);
    return v;
}
static int panelHitEdges(HWND w, POINT sp) {  // sp - экранные координаты
    if (g_pnDock) return 0;  // прикреплено - ширина как у таймера, размер мышью не меняем
    RECT r;
    GetWindowRect(w, &r);
    int z = max(6, (int)(8 * panelScale() / 100.0 * panelDpi() / 96.0));
    int e = 0;
    if (sp.x < r.left + z) e |= EDGE_L;
    if (sp.x >= r.right - z) e |= EDGE_R;
    if (sp.y < r.top + z) e |= EDGE_T;
    if (sp.y >= r.bottom - z) e |= EDGE_B;
    return e;
}
static void panelSetScale(int s) {
    s = max(60, min(400, s));
    if (s == panelScale()) return;
    g_pnScale = s;
    g_pnForce = true;
    wchar_t b[64];
    swprintf(b, 64, T(L"друзья: размер %d%%"), s);
    flash(b, 1200);
}

static void panelCfgSave() {
    CreateDirectoryW(g_cfgDir, nullptr);
    wchar_t b[32];
    WritePrivateProfileStringW(L"friends", L"panel", g_frCfgStrip ? L"1" : L"0", g_cfgPath);
    if (g_pnX != INT_MIN) {
        swprintf(b, 32, L"%d", g_pnX);
        WritePrivateProfileStringW(L"friends", L"px", b, g_cfgPath);
        swprintf(b, 32, L"%d", g_pnY);
        WritePrivateProfileStringW(L"friends", L"py", b, g_cfgPath);
    }
    swprintf(b, 32, L"%d", g_pnScale);
    WritePrivateProfileStringW(L"friends", L"ps", b, g_cfgPath);
}

// ---------- прикрепление списка друзей к таймеру ----------
// Тащим панель друзей к таймеру - вокруг таймера появляются 4 места (сверху, снизу, слева, справа),
// подсвечивается то, что под курсором; отпустили - панель плавно встает на место и берет ширину таймера.
// "Открепить" (меню по правой кнопке или настройки) - панель плавно отъезжает и возвращает свой размер.
static int g_pnDockHover = 0;     // место под курсором во время перетаскивания
static bool g_pnDragFromDock = false;
static struct { bool on = false; int kind = 0; ULONGLONG t0 = 0; DWORD dur = 0; RECT from = {}, to = {}; } g_pnAnim;  // 1 прикрепить, 2 открепить, 3 вернуть размер
static ULONGLONG g_pnFlashT0 = 0;  // вспышка рамки после прикрепления
static float g_pnFlash = 0;        // 0..1 - для panelPaint
static BYTE g_pnAlpha = 255;       // прозрачность во время анимации
static HWND g_pnGuide;             // окно с местами для прикрепления
static float g_guideA = 0;         // плавное появление мест (0..1)
static bool g_guideWant = false;
static RECT g_guideRc = {};
static float g_pnRowsU = 1;        // высота списка в строках (дробная: рамка "В твоем рейде" и анимации)
static const int PN_TOP = 52;       // верх панели: строка "я" (ник и мой статус) + заголовок "ДРУЗЬЯ"

static REAL panelFreeK() { return panelScale() / 100.0f * panelDpi() / 96.0f; }
// прикреплена - масштаб целиком от ширины таймера (текст, строки, высота), иначе - свой
static REAL panelK() {
    if (g_pnDock && g_hwnd) {
        RECT t;
        GetWindowRect(g_hwnd, &t);
        return max(0.3f, (t.right - t.left) / 280.0f);
    }
    return panelFreeK();
}
static int panelFreeW() { return (int)(280 * panelFreeK()); }
static bool g_pnGrpDrag = false;   // прикреплена: тащим вместе с таймером
static POINT g_pnGrpPt;
static RECT g_pnGrpRc;
static bool g_pnIconHot = false, g_pnIconPress = false;  // значок "открепить" на панели
static RECT panelIconRect() {  // экранные координаты значка цепочки
    RECT wr;
    GetWindowRect(g_frStrip, &wr);
    REAL k = (wr.right - wr.left) / 280.0f;
    int cx = wr.right - (int)(18 * k), cy = wr.top + (int)(15 * k), r = (int)(13 * k);
    return RECT{cx - r, cy - r, cx + r, cy + r};
}
static int panelH() { REAL k = panelK(); return (int)(PN_TOP * k + g_pnRowsU * 22 * k + 6 * k); }
// слева/справа - высота прикрепления: сдвиг верха панели от верха таймера (в единицах масштаба таймера)
static float g_pnDockOff = 0;
// сдвиг, который выбрал человек (по тому, где сейчас панель), с ограничением: панель не уходит от таймера
static float panelSideOff(const RECT& t, int panelTop) {
    REAL kd = max(0.3f, (t.right - t.left) / 280.0f);
    float rowsH = PN_TOP + g_pnRowsU * 22 + 6;
    float off = (panelTop - t.top) / kd;
    float lo = -(rowsH - 16), hi = (t.bottom - t.top) / kd - 16;
    return max(lo, min(hi, off));
}
// место прикрепления: ширина и масштаб как у таймера
static RECT panelDockRect(int side, float off) {
    RECT t;
    GetWindowRect(g_hwnd, &t);
    REAL kd = max(0.3f, (t.right - t.left) / 280.0f);
    int w = t.right - t.left, h = (int)(PN_TOP * kd + g_pnRowsU * 22 * kd + 6 * kd), gap = (int)(8 * kd);
    RECT r = {t.left, t.bottom + gap, t.left + w, t.bottom + gap + h};
    int sy = t.top + (int)lround(off * kd);
    if (side == 1) { r.top = t.top - gap - h; r.bottom = t.top - gap; }
    else if (side == 3) { r.left = t.left - gap - w; r.right = t.left - gap; r.top = sy; r.bottom = sy + h; }
    else if (side == 4) { r.left = t.right + gap; r.right = t.right + gap + w; r.top = sy; r.bottom = sy + h; }
    return r;
}
static RECT panelDockRect(int side) { return panelDockRect(side, g_pnDockOff); }
// во время перетаскивания: сдвиг слева/справа - от текущего места панели
static float guideOff() {
    if (!g_frStrip) return 0;
    RECT t, pr;
    GetWindowRect(g_hwnd, &t);
    GetWindowRect(g_frStrip, &pr);
    return panelSideOff(t, pr.top);
}
static void panelCfgSaveDock() {
    wchar_t b[16];
    swprintf(b, 16, L"%d", g_pnDock);
    WritePrivateProfileStringW(L"friends", L"dock", b, g_cfgPath);
    swprintf(b, 16, L"%d", (int)lround(g_pnDockOff * 10));
    WritePrivateProfileStringW(L"friends", L"dockoff", b, g_cfgPath);
}
static void panelLoadDockOff() {  // может быть отрицательным - читаем строкой
    wchar_t b[16] = L"";
    GetPrivateProfileStringW(L"friends", L"dockoff", L"0", b, 16, g_cfgPath);
    g_pnDockOff = _wtoi(b) / 10.0f;
}
static double easeOutBack(double t) {  // с легким перелетом - "магнитом" встает на место
    const double c1 = 1.2, c3 = c1 + 1;
    return 1 + c3 * pow(t - 1, 3) + c1 * pow(t - 1, 2);
}
static double easeOutCubic(double t) { return 1 - pow(1 - t, 3); }

static void panelStartAnim(int kind, const RECT& from, const RECT& to, DWORD dur) {
    g_pnAnim.on = true;
    g_pnAnim.kind = kind;
    g_pnAnim.t0 = GetTickCount64();
    g_pnAnim.dur = dur;
    g_pnAnim.from = from;
    g_pnAnim.to = to;
    g_pnForce = true;
}
static void panelUndock() {
    if (!g_pnDock || !g_frStrip) { g_pnDock = 0; panelCfgSaveDock(); return; }
    RECT from;
    GetWindowRect(g_frStrip, &from);
    int side = g_pnDock;
    g_pnDock = 0;
    panelCfgSaveDock();
    int off = (int)(44 * panelK()), w = panelFreeW(), h = from.bottom - from.top;
    RECT to = {from.left, from.top, from.left + w, from.top + h};
    if (side == 1) OffsetRect(&to, 0, -off);
    else if (side == 2) OffsetRect(&to, 0, off);
    else if (side == 3) OffsetRect(&to, -off - (w - (from.right - from.left)), 0);
    else OffsetRect(&to, off, 0);
    panelStartAnim(2, from, to, 460);
    flash(T(L"друзья: откреплены от таймера"), 1500);
}

// --- места для прикрепления вокруг таймера
static void guidesRender() {
    if (!g_hwnd) return;
    const Pal& P = pal();
    REAL k = panelK();
    RECT t;
    GetWindowRect(g_hwnd, &t);
    RECT s[5];
    RECT all = t;
    float go = guideOff();
    for (int i = 1; i <= 4; ++i) { s[i] = panelDockRect(i, go); UnionRect(&all, &all, &s[i]); }
    int m = (int)(26 * k);
    InflateRect(&all, m, m);
    int W = all.right - all.left, H = all.bottom - all.top;
    if (W <= 0 || H <= 0) return;
    if (!g_pnGuide) {
        static bool reg = false;
        if (!reg) {
            WNDCLASSEXW wc = {};
            wc.cbSize = sizeof(wc);
            wc.lpfnWndProc = DefWindowProcW;
            wc.hInstance = g_inst;
            wc.lpszClassName = L"ArcSyncDockGuide_horr1zzon";
            RegisterClassExW(&wc);
            reg = true;
        }
        g_pnGuide = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
                                    L"ArcSyncDockGuide_horr1zzon", L"", WS_POPUP, 0, 0, 10, 10, nullptr, nullptr, g_inst, nullptr);
        if (!g_pnGuide) return;
    }
    HDC sdc = GetDC(nullptr);
    HDC mdc = CreateCompatibleDC(sdc);
    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
    bi.bmiHeader.biWidth = W;
    bi.bmiHeader.biHeight = -H;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    void* bits = nullptr;
    HBITMAP dib = CreateDIBSection(sdc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    HGDIOBJ old = SelectObject(mdc, dib);
    {
        Bitmap bmp(W, H, W * 4, PixelFormat32bppPARGB, (BYTE*)bits);
        Graphics g(&bmp);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
        g.Clear(Color(0, 0, 0, 0));
        Font f(g_ffSemi, 11 * k, g_semiStyle, UnitPixel);
        double ph = (GetTickCount64() % 1400) / 1400.0;
        float pulse = 0.5f + 0.5f * (float)sin(ph * 6.2831853);
        static const wchar_t* lbl[5] = {L"", L"Прикрепить сверху", L"Прикрепить снизу", L"Прикрепить слева", L"Прикрепить справа"};
        Color ac = P.accent;
        for (int i = 1; i <= 4; ++i) {
            RectF r((REAL)(s[i].left - all.left), (REAL)(s[i].top - all.top), (REAL)(s[i].right - s[i].left), (REAL)(s[i].bottom - s[i].top));
            bool hot = g_pnDockHover == i;
            REAL rad = 14 * k;
            if (hot) {
                for (int q = 4; q >= 1; --q)  // мягкое свечение, "дышит"
                    strokeRound(g, withA(ac, (BYTE)((14 + 10 * pulse) * (5 - q))), 2.2f * k * q,
                                RectF(r.X - q * 1.6f * k, r.Y - q * 1.6f * k, r.Width + q * 3.2f * k, r.Height + q * 3.2f * k), rad + q * 1.6f * k);
                LinearGradientBrush lb(PointF(0, r.Y), PointF(0, r.GetBottom() + 1), withA(ac, 95), withA(ac, 45));
                GraphicsPath gp;
                roundPath(gp, r.X, r.Y, r.Width, r.Height, rad);
                g.FillPath(&lb, &gp);
                strokeRound(g, withA(ac, 255), 1.6f * k, r, rad);
                drawTextIn(g, T(lbl[i]), &f, Color(255, 255, 255, 255), r, 1);
                // "магнит": светящаяся линия по краю таймера, к которому прикрепится
                RectF tr((REAL)(t.left - all.left), (REAL)(t.top - all.top), (REAL)(t.right - t.left), (REAL)(t.bottom - t.top));
                REAL lw = 3 * k;
                RectF edge = i == 1 ? RectF(tr.X + rad, tr.Y - lw / 2, tr.Width - rad * 2, lw)
                           : i == 2 ? RectF(tr.X + rad, tr.GetBottom() - lw / 2, tr.Width - rad * 2, lw)
                           : i == 3 ? RectF(tr.X - lw / 2, tr.Y + rad, lw, tr.Height - rad * 2)
                                    : RectF(tr.GetRight() - lw / 2, tr.Y + rad, lw, tr.Height - rad * 2);
                for (int q = 3; q >= 1; --q)
                    fillRound(g, withA(ac, (BYTE)(40 * (4 - q))), RectF(edge.X - q * 2 * k, edge.Y - q * 2 * k, edge.Width + q * 4 * k, edge.Height + q * 4 * k), lw + q * 2 * k);
                fillRound(g, withA(ac, 255), edge, lw / 2);
            } else {
                fillRound(g, withA(ac, 22), r, rad);
                Pen dp(withA(ac, 150), 1.4f * k);
                dp.SetDashStyle(DashStyleDash);
                GraphicsPath gp;
                roundPath(gp, r.X, r.Y, r.Width, r.Height, rad);
                g.DrawPath(&dp, &gp);
            }
        }
    }
    POINT src = {0, 0}, dst = {all.left, all.top};
    SIZE sz = {W, H};
    BLENDFUNCTION bf = {AC_SRC_OVER, 0, (BYTE)lround(255 * g_guideA), AC_SRC_ALPHA};
    UpdateLayeredWindow(g_pnGuide, sdc, &dst, &sz, mdc, &src, 0, &bf, ULW_ALPHA);
    SelectObject(mdc, old);
    DeleteObject(dib);
    DeleteDC(mdc);
    ReleaseDC(nullptr, sdc);
    g_guideRc = all;
    // места - под панелью (панель тащим поверх них), но над игрой
    SetWindowPos(g_pnGuide, g_frStrip ? g_frStrip : HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    if (!IsWindowVisible(g_pnGuide)) ShowWindow(g_pnGuide, SW_SHOWNOACTIVATE);
}
// какое место под курсором; и надо ли вообще показывать места (панель рядом с таймером)
static void guidesHitTest() {
    POINT c;
    GetCursorPos(&c);
    REAL k = panelK();
    RECT t;
    GetWindowRect(g_hwnd, &t);
    RECT near_ = t;
    InflateRect(&near_, (int)(t.right - t.left + 140 * k), (int)(panelH() + 140 * k));
    g_guideWant = PtInRect(&near_, c) != 0;
    int hov = 0;
    if (g_guideWant) {
        int best = INT_MAX;
        float go = guideOff();
        for (int i = 1; i <= 4; ++i) {
            RECT s = panelDockRect(i, go);
            InflateRect(&s, (int)(26 * k), (int)(26 * k));
            if (!PtInRect(&s, c)) continue;
            int cx = (s.left + s.right) / 2 - c.x, cy = (s.top + s.bottom) / 2 - c.y, d = cx * cx + cy * cy;
            if (d < best) { best = d; hov = i; }
        }
    }
    g_pnDockHover = hov;
}
// кадр мест: плавное появление/исчезновение и "дыхание" выбранного
static void guidesTick(HWND panel) {
    float target = g_guideWant ? 1.0f : 0.0f;
    g_guideA += (target - g_guideA) * 0.25f;
    if (fabsf(target - g_guideA) < 0.02f) g_guideA = target;
    if (g_guideA <= 0.001f) {
        if (g_pnGuide && IsWindowVisible(g_pnGuide)) ShowWindow(g_pnGuide, SW_HIDE);
        if (!g_pnDragging) KillTimer(panel, 7);
        return;
    }
    // перерисовываем, только когда что-то меняется: прозрачность, выбранное место ("дышит") или таймер сдвинулся
    static float lastA = -1;
    static int lastHov = -1;
    static RECT lastT = {};
    RECT t;
    GetWindowRect(g_hwnd, &t);
    if (!g_pnDockHover && lastHov == 0 && fabsf(g_guideA - lastA) < 0.001f && EqualRect(&t, &lastT)) return;
    lastA = g_guideA;
    lastHov = g_pnDockHover;
    lastT = t;
    guidesRender();
}

static HWND friendsPanelWnd() { return g_frStrip && IsWindowVisible(g_frStrip) ? g_frStrip : nullptr; }

// разбитое сердце: контур сердца с полупрозрачной заливкой и трещиной-зигзагом посередине
static void drawBrokenHeart(Graphics& g, REAL cx, REAL cy, REAL s, const Color& c, const Color& gap) {
    GraphicsPath hp;
    hp.AddBezier(PointF(cx, cy + 0.45f * s), PointF(cx - 0.62f * s, cy + 0.02f * s), PointF(cx - 0.52f * s, cy - 0.52f * s), PointF(cx, cy - 0.2f * s));
    hp.AddBezier(PointF(cx, cy - 0.2f * s), PointF(cx + 0.52f * s, cy - 0.52f * s), PointF(cx + 0.62f * s, cy + 0.02f * s), PointF(cx, cy + 0.45f * s));
    hp.CloseFigure();
    SolidBrush fb(withA(c, 90));
    g.FillPath(&fb, &hp);
    Pen op(c, max(1.0f, s * 0.11f));
    op.SetLineJoin(LineJoinRound);
    g.DrawPath(&op, &hp);
    PointF cr[4] = {PointF(cx + 0.03f * s, cy - 0.24f * s), PointF(cx - 0.11f * s, cy - 0.01f * s), PointF(cx + 0.09f * s, cy + 0.13f * s),
                    PointF(cx - 0.02f * s, cy + 0.36f * s)};
    Pen gp(gap, max(1.2f, s * 0.13f));
    gp.SetLineJoin(LineJoinMiter);
    gp.SetStartCap(LineCapRound);
    gp.SetEndCap(LineCapRound);
    g.DrawLines(&gp, cr, 4);
}

// ---- эффекты строк оверлея друзей ----
// "в одном рейде": один золотой блик 5 с -> фон "Золотое стекло"
// нокнут: золото плавно перетекает в красный + красный блик, сердце "выпрыгивает" и бьется
// подняли (дефиб): красный плавно уходит обратно в золото + золотой блик
struct RowFx { bool same = false, down = false; ULONGLONG sameT0 = 0, downT0 = 0, upT0 = 0; };
static std::map<std::wstring, RowFx> g_rowFx;
static bool g_rowFxBusy = false;  // идет анимация - панель рисуется ~30 к/с
static const ULONGLONG FX_SAME = 5000, FX_KO = 1800, FX_MIX = 700;

static float fx01(float x) { return x < 0 ? 0 : x > 1 ? 1 : x; }
static float fxEase(float t) { return t < 0.5f ? 2 * t * t : 1 - (-2 * t + 2) * (-2 * t + 2) / 2; }
static Color fxMix(const Color& a, const Color& b, float t) {
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    auto L = [&](BYTE x, BYTE y) { return (BYTE)lroundf(x + (y - x) * t); };
    return Color(L(a.GetA(), b.GetA()), L(a.GetR(), b.GetR()), L(a.GetG(), b.GetG()), L(a.GetB(), b.GetB()));
}
static Color fxA(const Color& c, float f) { return withA(c, (BYTE)lroundf(c.GetA() * fx01(f))); }

static bool rowFxUpdate(const std::wstring& key, bool same, bool down, ULONGLONG now) {
    RowFx& f = g_rowFx[key];
    if (same && !f.same) f.sameT0 = now;
    if (!same) f.sameT0 = 0;
    if (down && !f.down) { f.downT0 = now; f.upT0 = 0; }
    if (!down && f.down) { f.downT0 = 0; f.upT0 = now; }
    if (!down && !same) f.upT0 = 0;  // вышел из рейда - без анимации подъема
    f.same = same;
    f.down = down;
    return (f.sameT0 && now - f.sameT0 < FX_SAME) || f.down || (f.upT0 && now - f.upT0 < FX_KO);
}

// доля "красного" состояния 0..1
static float rowFxKo(const RowFx& f, ULONGLONG now) {
    if (f.down) return fxEase(fx01((float)(now - f.downT0) / FX_MIX));
    if (f.upT0) return 1 - fxEase(fx01((float)(now - f.upT0) / FX_MIX));
    return 0;
}

// блик 1:1 как "Двойной блик" из превью: широкая мягкая волна (1.2 ширины строки),
// яркий почти белый центр, за ним теплый цвет; наклон ~10 градусов; p 0..1 - проход слева направо
static void fxGlint(Graphics& g, const RectF& fr, REAL rad, float p, const Color& c, float a) {
    if (a <= 0.01f) return;
    GraphicsPath clip;
    roundPath(clip, fr.X, fr.Y, fr.Width, fr.Height, rad);
    Region old;
    g.GetClip(&old);
    g.SetClip(&clip, CombineModeIntersect);
    REAL W = fr.Width, bw = 1.2f * W;
    REAL peak = fr.X - 0.99f * W + 2.8f * W * p;  // центр блика: из-за левого края за правый
    REAL bx = peak - 0.425f * bw, my = fr.Y + fr.Height / 2;
    Matrix om;
    g.GetTransform(&om);
    Matrix sh(1, 0, -0.176f, 1, 0.176f * my, 0);  // наклон как у linear-gradient(100deg)
    g.MultiplyTransform(&sh);
    LinearGradientBrush lb(PointF(bx - 1, 0), PointF(bx + bw + 1, 0), Color(0, 0, 0, 0), Color(0, 0, 0, 0));
    Color cols[4] = {withA(c, 0), Color((BYTE)(242 * fx01(a)), 255, 250, 220), fxA(withA(c, 153), a), withA(c, 0)};
    REAL pos[4] = {0, 0.425f, 0.55f, 1};
    lb.SetInterpolationColors(cols, pos, 4);
    g.FillRectangle(&lb, RectF(bx, fr.Y - 4, bw, fr.Height + 8));
    g.SetTransform(&om);
    g.SetClip(&old);
}

// ---- полоски здоровья и брони друга (вариант А: под ником) ----
// Значения точные (0..100%). Броня рисуется по блокам щита (4/7/9), неполный блок - частично заполнен.
// Урон: заливка быстро (0,15 с) опускается, потерянный кусок остается "следом" (у ХП светло-красный, у брони белый),
//   0,4 с держится, потом за 0,5 с стекает к заливке.
// Лечение / починка брони: заливка плавно (0,6 с) растет, прибавка подсвечена (ХП - зеленым, броня - белым) и гаснет
//   за 0,9 с; по полосе ХП пробегает блик.
// Мало здоровья (30% и меньше): полоса красная и мягко пульсирует.
struct VAnim {
    int v = -1;
    float from = 0;
    ULONGLONG dmgT = 0, healT = 0;
};
struct VitFx { VAnim hp, ar; int an = 0; };
static std::map<std::wstring, VitFx> g_vit;
static const ULONGLONG VIT_DROP = 150, VIT_HOLD = 400, VIT_DRAIN = 500, VIT_HEAL = 600, VIT_HEALGLOW = 900;
static float vaFill(const VAnim& a, ULONGLONG now) {
    if (a.dmgT && now - a.dmgT < VIT_DROP) return a.from + (a.v - a.from) * fxEase(fx01((float)(now - a.dmgT) / VIT_DROP));
    if (a.healT && now - a.healT < VIT_HEAL) {
        float t = fx01((float)(now - a.healT) / VIT_HEAL);
        return a.from + (a.v - a.from) * (1 - (1 - t) * (1 - t) * (1 - t));
    }
    return (float)a.v;
}
static float vaTrail(const VAnim& a, ULONGLONG now) {
    if (!a.dmgT) return -1;
    ULONGLONG t = now - a.dmgT;
    if (t < VIT_HOLD) return a.from;
    if (t < VIT_HOLD + VIT_DRAIN) return a.from + (a.v - a.from) * fxEase((float)(t - VIT_HOLD) / VIT_DRAIN);
    return -1;
}
static void vaSet(VAnim& a, int nv, ULONGLONG now) {
    if (a.v < 0) { a.v = nv; a.from = (float)nv; return; }
    if (nv == a.v) return;
    float cur = vaFill(a, now), tr = vaTrail(a, now);
    if (nv < a.v) { a.from = tr >= 0 ? max(tr, cur) : cur; a.dmgT = now; a.healT = 0; }
    else { a.from = cur; a.healT = now; a.dmgT = 0; }
    a.v = nv;
}
static bool vaBusy(const VAnim& a, ULONGLONG now) {
    return (a.dmgT && now - a.dmgT < VIT_HOLD + VIT_DRAIN) || (a.healT && now - a.healT < VIT_HEALGLOW);
}
// обновить состояние по свежим данным; true - идет анимация (нужна частая перерисовка)
static bool vitUpdate(const FrRow& r, ULONGLONG now) {
    VitFx& v = g_vit[r.id];
    if (!r.same) { v = VitFx(); return false; }
    if (r.hp < 0) return vaBusy(v.hp, now) || vaBusy(v.ar, now);  // данных на миг нет - показываем последние
    vaSet(v.hp, r.hp, now);
    if (r.an != v.an) { v.an = r.an; v.ar = VAnim(); }  // сменил щит - без анимации
    vaSet(v.ar, r.an ? r.ar : 0, now);
    return vaBusy(v.hp, now) || vaBusy(v.ar, now) || v.hp.v <= 30;
}
// полоски в прямоугольнике bar (по ширине - вся область под ником)
static void vitDraw(Graphics& g, const Pal& P, const RectF& bar, REAL k, const FrRow& r, ULONGLONG now) {
    VitFx& v = g_vit[r.id];
    if (v.hp.v < 0) return;
    Color empty(P.dark ? 38 : 44, 255, 255, 255);
    Color arC = lookColor(E_FR_ARMOR), white(255, 255, 255, 255);
    REAL hpH = 3 * k, arH = 2.5f * k, gap = 1.2f * k;
    REAL hy = bar.GetBottom() - hpH;
    if (v.an > 0) {  // броня: блоки щита, значение 0..100% раскладывается по блокам
        REAL ay = hy - gap - arH, bg = 1.5f * k, sw = (bar.Width - bg * (v.an - 1)) / v.an;
        // закрасить часть [p0, p1] (в процентах) по блокам
        auto paint = [&](float p0, float p1, const Color& c) {
            if (p1 <= p0) return;
            SolidBrush b(c);
            for (int i = 0; i < v.an; ++i) {
                float b0 = 100.0f * i / v.an, b1 = 100.0f * (i + 1) / v.an;
                float a0 = max(p0, b0), a1 = min(p1, b1);
                if (a1 <= a0) continue;
                REAL x = bar.X + i * (sw + bg);
                g.FillRectangle(&b, RectF(x + sw * (a0 - b0) / (b1 - b0), ay, sw * (a1 - a0) / (b1 - b0), arH));
            }
        };
        paint(0, 100, empty);
        float f = vaFill(v.ar, now), tr = vaTrail(v.ar, now);
        if (tr > f) {  // потерянная броня: белая вспышка, тает вместе со следом
            float t = fx01((float)(now - v.ar.dmgT) / (VIT_HOLD + VIT_DRAIN));
            paint(f, tr, fxA(fxMix(white, arC, fx01(t * 2)), 1 - 0.6f * t));
        }
        paint(0, f, arC);
        if (v.ar.healT && now - v.ar.healT < VIT_HEALGLOW) {  // починка: прибавка вспыхивает белым и наливается цветом
            float t = (float)(now - v.ar.healT) / VIT_HEALGLOW;
            paint(v.ar.from, f, fxA(white, 0.8f * (1 - fxEase(t))));
        }
    }
    // здоровье
    SolidBrush eb(empty);
    g.FillRectangle(&eb, RectF(bar.X, hy, bar.Width, hpH));
    bool low = v.hp.v <= 30;
    Color hpc = low && !g_look[E_FR_HP].hasColor ? P.bad : lookColor(E_FR_HP);
    if (low) {  // мягкая пульсация, период 1,2 с
        float ph = (float)(now % 1200) / 1200.0f;
        hpc = fxMix(hpc, white, 0.25f * (0.5f - 0.5f * cosf(ph * 6.2832f)));
    }
    float fill = vaFill(v.hp, now), tr = vaTrail(v.hp, now);
    if (tr > fill) {  // след урона: сначала вспышка, потом светло-красный
        ULONGLONG t = now - v.hp.dmgT;
        Color tc = fxMix(white, Color(255, 255, 120, 110), fx01((float)t / 120.0f));
        SolidBrush tb(fxA(tc, t < VIT_HOLD ? 0.95f : 0.8f));
        g.FillRectangle(&tb, RectF(bar.X + bar.Width * fill / 100, hy, bar.Width * (tr - fill) / 100, hpH));
    }
    if (fill > 0) {
        SolidBrush hb(hpc);
        g.FillRectangle(&hb, RectF(bar.X, hy, max(1.5f * k, bar.Width * fill / 100), hpH));
    }
    if (v.hp.healT && now - v.hp.healT < VIT_HEALGLOW) {  // прибавка подсвечена зеленым, по заливке - блик
        float t = (float)(now - v.hp.healT) / VIT_HEALGLOW;
        REAL x0 = bar.X + bar.Width * v.hp.from / 100, x1 = bar.X + bar.Width * fill / 100;
        if (x1 > x0) {
            SolidBrush gb(fxA(P.go, 0.85f * (1 - fxEase(t))));
            g.FillRectangle(&gb, RectF(x0, hy, x1 - x0, hpH));
        }
        RectF hr(bar.X, hy - 1 * k, max(2.0f, bar.Width * fill / 100), hpH + 2 * k);
        fxGlint(g, hr, 0, fx01(t * 1.3f), white, 1 - t);
    }
}

// фон "Золотое стекло": светлый верх, теплый низ, кант и блик по верхней кромке
static void fxGoldGlass(Graphics& g, const RectF& fr, REAL rad, const Color& c, float a) {
    if (a <= 0.01f) return;
    GraphicsPath p;
    roundPath(p, fr.X, fr.Y, fr.Width, fr.Height, rad);
    LinearGradientBrush lb(PointF(0, fr.Y - 1), PointF(0, fr.GetBottom() + 1), Color(0, 0, 0, 0), Color(0, 0, 0, 0));
    Color cols[3] = {Color((BYTE)(46 * a), 255, 240, 200), fxA(withA(c, 18), a), fxA(withA(c, 31), a)};
    REAL pos[3] = {0, 0.55f, 1};
    lb.SetInterpolationColors(cols, pos, 3);
    g.FillPath(&lb, &p);
    PixelOffsetMode pom = g.GetPixelOffsetMode();
    g.SetPixelOffsetMode(PixelOffsetModeHalf);
    strokeRound(g, fxA(withA(c, 95), a), 1.0f, fr, rad);
    Pen hp(Color((BYTE)(200 * a), 255, 235, 180), 1.0f);
    g.DrawLine(&hp, fr.X + rad, fr.Y + 1, fr.GetRight() - rad, fr.Y + 1);
    g.SetPixelOffsetMode(pom);
}

// весь эффект строки. Возвращает ширину, занятую сердцем справа (0 - сердца нет)
static REAL rowFxDraw(Graphics& g, const RectF& fr, REAL k, const RowFx& f, bool same, const Color& gold, ULONGLONG now) {
    REAL rad = 6 * k;
    float ko = rowFxKo(f, now);
    float intro = same && f.sameT0 ? fx01((float)(now - f.sameT0) / 600.0f) : (same ? 1.0f : 0.0f);
    fxGoldGlass(g, fr, rad, gold, intro * (1 - ko));
    // красное состояние + "Кардиограмма": линия ЭКГ бежит по строке слева направо,
    // 2 комплекса на ширину строки, проход за 2.2 с -> удар раз в 1.1 с; сердце и рамка бьются на пике R
    float beat = 0;
    const float ECG_SWEEP = 2200.0f;
    REAL ex0 = fr.X + 4 * k, ex1 = fr.GetRight() - 30 * k, ew = ex1 - ex0;
    float head = 0;  // позиция "пера" 0..1
    auto ecgWave = [](float u) {  // один комплекс PQRST, u 0..1
        auto gs = [](float x, float m, float s) { return expf(-(x - m) * (x - m) / (2 * s * s)); };
        return 0.12f * gs(u, 0.15f, 0.03f) - 0.14f * gs(u, 0.30f, 0.008f) + 1.0f * gs(u, 0.33f, 0.011f) - 0.35f * gs(u, 0.365f, 0.01f) + 0.22f * gs(u, 0.56f, 0.05f);
    };
    if (f.down) {
        head = fmodf((float)(now - f.downT0), ECG_SWEEP) / ECG_SWEEP;
        float u = fmodf(head * 2, 1.0f);  // фаза внутри текущего комплекса
        float d = u - 0.335f;
        beat = d >= 0 ? expf(-d / 0.06f) : expf(-d * d / 0.0004f);  // резкий удар на пике R и спад
    }
    if (ko > 0.01f) {
        fillRound(g, fxA(lookColor(E_FR_KOBG), ko), fr, rad);
        PixelOffsetMode pom = g.GetPixelOffsetMode();
        g.SetPixelOffsetMode(PixelOffsetModeHalf);
        strokeRound(g, fxA(lookColor(E_FR_KOBORDER), ko * (0.7f + 0.3f * fx01(beat))), 1.0f, fr, rad);
        g.SetPixelOffsetMode(pom);
    }
    float ecgA = f.down ? fx01((float)(now - f.downT0 - 500) / 500.0f) * ko : ko;  // появляется после перехода, при подъеме гаснет
    if (ecgA > 0.01f && ew > 20) {
        if (!f.down) head = 1.0f;  // подъем: линия замирает и тает
        Color lc = lookColor(E_FR_KOHEART);
        REAL my = fr.Y + fr.Height * 0.62f, amp = fr.Height * 0.42f, step = max(1.0f, 1.5f * k * 0.5f);
        REAL hx = ex0 + ew * head, trail = ew * 0.7f;
        Region old;
        g.GetClip(&old);
        GraphicsPath clip;
        roundPath(clip, fr.X, fr.Y, fr.Width, fr.Height, rad);
        g.SetClip(&clip, CombineModeIntersect);
        Pen glow(Color(0, 0, 0, 0), 3.2f * k * 0.5f + 1.5f), ln(Color(0, 0, 0, 0), max(1.0f, 0.65f * k));
        glow.SetStartCap(LineCapRound);
        glow.SetEndCap(LineCapRound);
        ln.SetStartCap(LineCapRound);
        ln.SetEndCap(LineCapRound);
        Color redc = lookColor(E_FR_KOBORDER);
        PointF prev;
        bool havePrev = false;
        for (REAL x = ex0; x <= ex1; x += step) {
            float u = fmodf((x - ex0) / ew * 2, 1.0f);
            PointF p(x, my - amp * ecgWave(u));
            REAL dist = hx - x;
            if (dist < 0) dist += ew;  // хвост с прошлого прохода
            float a = dist <= trail ? powf(1 - dist / trail, 1.6f) : 0;
            if (havePrev && a > 0.02f) {
                glow.SetColor(fxA(withA(redc, 90), a * ecgA));
                ln.SetColor(fxA(withA(lc, 170), a * ecgA));
                g.DrawLine(&glow, prev, p);
                g.DrawLine(&ln, prev, p);
            }
            prev = p;
            havePrev = true;
        }
        if (f.down) {  // светящееся "перо"
            float u = fmodf(head * 2, 1.0f);
            REAL py = my - amp * ecgWave(u);
            fillCircle(g, fxA(withA(redc, 120), ecgA), hx, py, 3.2f * k);
            fillCircle(g, fxA(withA(lc, 255), ecgA), hx, py, 1.3f * k);
        }
        g.SetClip(&old);
    }
    // блики
    if (f.down && now - f.downT0 < FX_KO) {
        float t = (float)(now - f.downT0) / FX_KO;
        fxGlint(g, fr, rad, fxEase(t), Color(255, 255, 90, 80), fx01((1 - t) / 0.1f));
    } else if (!f.down && f.upT0 && now - f.upT0 < FX_KO && same) {
        float t = (float)(now - f.upT0) / FX_KO;
        fxGlint(g, fr, rad, fxEase(t), gold, fx01((1 - t) / 0.1f));
    } else if (!f.down && f.sameT0 && now - f.sameT0 < FX_SAME) {
        float t = (float)(now - f.sameT0) / FX_SAME;
        fxGlint(g, fr, rad, fxEase(t), gold, fx01((1 - t) / 0.1f));
    }
    if (ko <= 0.01f) return 0;
    // сердце: при нокауте "выпрыгивает" (0 -> 1.25 -> 1), потом бьется; при подъеме сжимается и гаснет
    float s = 1;
    if (f.down) {
        float t = (float)(now - f.downT0);
        s = t < 250 ? t / 250 * 1.25f : t < 450 ? 1.25f - 0.25f * (t - 250) / 200 : 1.0f;
        s *= 1 + 0.16f * fx01(beat);
    } else s = ko;
    if (s > 0.02f)
        drawBrokenHeart(g, fr.GetRight() - 14 * k, fr.Y + fr.Height / 2 + 0.5f * k, 12 * k * s, fxA(lookColor(E_FR_KOHEART), ko), fxA(lookColor(E_FR_KOBG), ko));
    return 18 * k;
}


// ---- рамка "В твоем рейде" сверху списка друзей ----
// появление: "Две кометы" - от середины верха контур прорисовывается в обе стороны, по линии бегут
// световые импульсы (белые отрезки), встречаются внизу вспышкой; затем по заголовку 5 с идет блик.
// друг попадает в рамку "Магнитом": разгоняется к своему месту, рамка пружинит при прилете.
// все размеры - в единицах панели (умножаются на k)
struct RowLay { float y = -1, from = 0, to = 0; ULONGLONG t0 = 0; int dur = 0; bool enter = false, grp = false; };
static std::map<std::wstring, RowLay> g_rowLay;
static int g_grpN = 0;                              // сколько друзей в рамке
static float g_grpH = 0, g_grpA = 0;                // текущая высота и прозрачность рамки (анимируются)
static ULONGLONG g_grpT0 = 0, g_grpBounce = 0, g_grpLast = 0;
static const int GRP_HEAD = 14, GRP_PAD = 4, GRP_APPEAR = 1000, GRP_ENTER = 900, GRP_MOVE = 600;
static const float GRP_Y0 = PN_TOP - 2;

static float grpEaseOut(float t) { return 1 - (1 - t) * (1 - t) * (1 - t); }
static float rowLayY(const RowLay& L, ULONGLONG now) {
    if (!L.t0 || now >= L.t0 + L.dur) return L.y;
    if (now < L.t0) return L.from;
    float p = fx01((float)(now - L.t0) / L.dur);
    float e = L.enter ? p * p * p : grpEaseOut(p);  // "Магнит" - с разгоном
    return L.from + (L.to - L.from) * e;
}

static bool grpLayoutUpdate(std::vector<FrRow>& rows, ULONGLONG now) {
    // порядок: сначала друзья в твоем рейде (кто раньше попал - выше), остальные как были
    std::stable_sort(rows.begin(), rows.end(), [](const FrRow& a, const FrRow& b) {
        if ((a.same != 0) != (b.same != 0)) return a.same != 0;
        if (a.same) return g_rowFx[a.id].sameT0 < g_rowFx[b.id].sameT0;
        return false;
    });
    int n = 0;
    for (auto& r : rows) n += r.same ? 1 : 0;
    bool first = g_grpN == 0 && n > 0;
    if (first) g_grpT0 = now;
    g_grpN = n;
    bool busy = false;
    int gi = 0, ri = 0;
    for (auto& r : rows) {
        float to = r.same ? GRP_Y0 + GRP_HEAD + gi++ * 22 : GRP_Y0 + (n ? GRP_HEAD + n * 22 + GRP_PAD * 2 : 0) + ri++ * 22;
        RowLay& L = g_rowLay[r.id];
        bool joined = r.same && !L.grp;  // только что попал в твой рейд
        L.grp = r.same != 0;
        if (L.y < 0) { L.y = to; continue; }
        if (fabsf(L.to - to) > 0.01f || (L.t0 == 0 && fabsf(L.y - to) > 0.01f)) {
            float cur = rowLayY(L, now);
            bool enter = joined || (L.t0 && L.enter && r.same);  // летит в рамку "магнитом"
            L.from = cur;
            L.to = to;
            L.y = to;
            L.enter = enter;
            L.dur = enter ? GRP_ENTER : GRP_MOVE;
            L.t0 = now + (enter && first ? 350 : 0);  // первый друг ждет, пока прорисуется рамка
        }
        if (L.t0 && now >= L.t0 + L.dur) {
            if (L.enter) g_grpBounce = now;  // прилетел - рамка пружинит
            L.t0 = 0;
        }
        if (L.t0) busy = true;
    }
    // высота рамки и ее прозрачность - плавно (экспонента по времени)
    float dt = g_grpLast ? (float)min<ULONGLONG>(now - g_grpLast, 100) : 16;
    g_grpLast = now;
    float target = n ? (float)(GRP_HEAD + n * 22 + GRP_PAD) : 0, a = 1 - expf(-dt / 90.0f);
    if (n && g_grpH < 1) g_grpH = target;  // первая рамка сразу нужного размера - ее "рисуют" кометы
    g_grpH += (target - g_grpH) * a;
    if (fabsf(target - g_grpH) < 0.05f) g_grpH = target;
    g_grpA += ((n ? 1.0f : 0.0f) - g_grpA) * a;
    if (fabsf((n ? 1.0f : 0.0f) - g_grpA) < 0.01f) g_grpA = n ? 1.0f : 0.0f;
    if (!n && g_grpA == 0) g_grpH = 0;
    busy |= g_grpH != target || (g_grpA != 0 && g_grpA != 1);
    busy |= g_grpT0 && now - g_grpT0 < GRP_APPEAR + 5600;
    busy |= g_grpBounce && now - g_grpBounce < 350;
    // высота панели: по нижней строке (с учетом летящих) и рамке
    float bottom = GRP_Y0 + 22;
    for (auto& r : rows) bottom = max(bottom, max(g_rowLay[r.id].y, rowLayY(g_rowLay[r.id], now)) + 22);
    if (g_grpA > 0) bottom = max(bottom, GRP_Y0 + g_grpH + GRP_PAD);
    g_pnRowsU = max(1.0f, (bottom - GRP_Y0) / 22.0f);
    return busy;
}

static void fxGlow(Graphics& g, REAL cx, REAL cy, REAL r, float a) {
    if (a <= 0.01f || r < 0.5f) return;
    GraphicsPath p;
    p.AddEllipse(cx - r, cy - r, 2 * r, 2 * r);
    PathGradientBrush pb(&p);
    pb.SetCenterColor(Color((BYTE)(255 * fx01(a)), 255, 250, 220));
    Color e(0, 255, 196, 46);
    INT c = 1;
    pb.SetSurroundColors(&e, &c);
    g.FillPath(&pb, &p);
}

// половина контура скругленного прямоугольника: от середины верха до середины низа, по часовой (cw) или против
static void grpHalfPath(GraphicsPath& p, REAL x, REAL y, REAL w, REAL h, REAL r, bool cw) {
    if (r * 2 > h) r = h / 2;
    REAL cx = x + w / 2, d = r * 2;
    if (cw) {
        p.AddLine(cx, y, x + w - r, y);
        p.AddArc(x + w - d, y, d, d, 270, 90);
        p.AddLine(x + w, y + r, x + w, y + h - r);
        p.AddArc(x + w - d, y + h - d, d, d, 0, 90);
        p.AddLine(x + w - r, y + h, cx, y + h);
    } else {
        p.AddLine(cx, y, x + r, y);
        p.AddArc(x, y, d, d, 270, -90);
        p.AddLine(x, y + r, x, y + h - r);
        p.AddArc(x, y + h - d, d, d, 180, -90);
        p.AddLine(x + r, y + h, cx, y + h);
    }
}
// точка на половине контура (без учета скругления - для головы импульса хватает)
static PointF grpPt(REAL x, REAL y, REAL w, REAL h, REAL s, int dir) {
    REAL hw = w / 2;
    if (s < hw) return PointF(x + hw + dir * s, y);
    if (s < hw + h) return PointF(dir > 0 ? x + w : x, y + (s - hw));
    return PointF(x + hw + dir * (hw - (s - hw - h)), y + h);
}

static void grpFrameDraw(Graphics& g, int w, REAL k, Font& font, ULONGLONG now) {
    if (g_grpA <= 0.01f || g_grpH < 2) return;
    Color gold = lookColor(E_FR_SAME);
    REAL x = 3.5f * k, y = GRP_Y0 * k - 0.5f, fw = w - 7 * k, fh = g_grpH * k, rad = 8 * k;
    x = floorf(x) + 0.5f;
    y = floorf(y) + 0.5f;
    float pulse = g_grpBounce && now - g_grpBounce < 350 ? 1 - (float)(now - g_grpBounce) / 350 : 0;
    if (pulse > 0) { REAL d = pulse * 2 * k; x -= d; y -= d * 0.5f; fw += 2 * d; fh += d; }
    float t = g_grpT0 ? fx01((float)(now - g_grpT0) / GRP_APPEAR) : 1, e = fxEase(t);
    float A = g_grpA;
    // фон
    {
        GraphicsPath p;
        roundPath(p, x, y, fw, fh, rad);
        LinearGradientBrush lb(PointF(0, y - 1), PointF(0, y + fh + 1), fxA(withA(gold, 26), e * A), fxA(withA(gold, 8), e * A));
        g.FillPath(&lb, &p);
    }
    PixelOffsetMode pom = g.GetPixelOffsetMode();
    g.SetPixelOffsetMode(PixelOffsetModeHalf);
    if (t >= 1) {
        strokeRound(g, fxA(gold, 0.95f * A), 1.0f, RectF(x, y, fw, fh), rad);
    } else {
        // две кометы: каждая прорисовывает свою половину контура
        REAL half = fw / 2 + fh + fw / 2, s = half * e;
        for (int dir = 1; dir >= -1; dir -= 2) {
            GraphicsPath hp;
            grpHalfPath(hp, x, y, fw, fh, rad, dir > 0);
            Pen pen(fxA(gold, 0.95f * A), 1.0f);
            REAL dash[2] = {max(0.01f, s), half * 2 + 10};
            pen.SetDashPattern(dash, 2);
            g.DrawPath(&pen, &hp);
            // голова - "Световой импульс": белый отрезок бежит по линии и тает к хвосту
            float ha = t < 0.92f ? 1 : 1 - (t - 0.92f) / 0.08f;
            REAL len = 23 * k;
            for (int i = 0; i < 16; i++) {
                REAL s1 = s - len * i / 16, s2 = s - len * (i + 1) / 16;
                if (s2 < 0) break;
                float kk = 1 - i / 16.0f, a = ha * (kk > 0.15f ? 1 : kk / 0.15f) * 0.95f;
                Pen hpn(Color((BYTE)(255 * fx01(a * A)), 255, 255, 255), max(1.2f, 1.2f * k * (1 - i / 20.0f)));
                hpn.SetStartCap(LineCapRound);
                hpn.SetEndCap(LineCapRound);
                g.DrawLine(&hpn, grpPt(x, y, fw, fh, s1, dir), grpPt(x, y, fw, fh, s2, dir));
            }
            PointF hd = grpPt(x, y, fw, fh, s, dir);
            fxGlow(g, hd.X, hd.Y, 2.5f * k, 0.7f * ha * A);
        }
        if (t > 0.88f) fxGlow(g, x + fw / 2, y + fh, (13 * (1 - (t - 0.88f) / 0.12f) + 2) * k, 0.85f * A);  // встреча внизу
    }
    if (t >= 1 && g_grpT0 && now - g_grpT0 < GRP_APPEAR + 300) {  // догорает вспышка встречи
        float q = (float)(now - g_grpT0 - GRP_APPEAR) / 300;
        fxGlow(g, x + fw / 2, y + fh, 15 * (1 - q) * k, 0.7f * (1 - q) * A);
    }
    g.SetPixelOffsetMode(pom);
    // блик по заголовку рамки - тот же, что у строки, 5 с
    if (g_grpT0 && now - g_grpT0 > GRP_APPEAR * 6 / 10 && now - g_grpT0 < GRP_APPEAR * 6 / 10 + 5000) {
        float tt = (float)(now - g_grpT0 - GRP_APPEAR * 6 / 10) / 5000;
        fxGlint(g, RectF(x, y, fw, min(fh, (GRP_HEAD + 2) * k)), rad, fxEase(tt), gold, fx01((1 - tt) / 0.1f) * 0.8f * A);
    }
    wchar_t lb[64];
    swprintf(lb, 64, T(L"В ТВОЁМ РЕЙДЕ · %d"), max(1, g_grpN));
    drawTextIn(g, lb, &font, fxA(gold, fx01((t - 0.3f) * 2) * A), RectF(x + 7 * k, y, fw - 14 * k, GRP_HEAD * k));
}

static void panelPaint(Graphics& g, const std::vector<FrRow>& rows, int total, int w, int h, REAL k, bool unlocked) {
    OvPal ovp;  // оверлей друзей не зависит от темы программы
    ULONGLONG fxNow = GetTickCount64();
    const Pal& P = pal();
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    g.Clear(Color(0, 0, 0, 0));
    RectF card(0.5f, 0.5f, (REAL)w - 1, (REAL)h - 1);
    // "Стекло", как у таймера: градиент сверху вниз, свечение акцента у верхнего края, рамка-подсветка
    {
        GraphicsPath cp;
        roundPath(cp, card.X, card.Y, card.Width, card.Height, 14 * k);
        Color bc = P.bg;
        auto mix = [](const Color& c, int d, BYTE a) {
            return Color(a, (BYTE)max(0, min(255, c.GetR() + d)), (BYTE)max(0, min(255, c.GetG() + d)), (BYTE)max(0, min(255, c.GetB() + d)));
        };
        if (g_look[E_FR_BG].hasColor) {  // свой цвет фона панели
            SolidBrush sb(Color(g_look[E_FR_BG].color));
            g.FillPath(&sb, &cp);
        } else {
            LinearGradientBrush lg(PointF(0, 0), PointF(0, (REAL)h + 1), mix(bc, P.dark ? 12 : 4, 235), mix(bc, P.dark ? -2 : -6, 240));
            g.FillPath(&lg, &cp);
        }
        Region old;
        g.GetClip(&old);
        g.SetClip(&cp);
        GraphicsPath gp;
        gp.AddEllipse((REAL)w * 0.1f, -26 * k, (REAL)w * 0.8f, 46 * k);
        PathGradientBrush pg(&gp);
        Color cen(P.dark ? 40 : 24, P.accent.GetR(), P.accent.GetG(), P.accent.GetB()), edge(0, P.accent.GetR(), P.accent.GetG(), P.accent.GetB());
        pg.SetCenterColor(cen);
        INT n = 1;
        pg.SetSurroundColors(&edge, &n);
        g.FillPath(&pg, &gp);
        g.SetClip(&old);
    }
    if (unlocked) strokeRound(g, P.accent, 1.5f * k, card, 14 * k, true);  // пунктир: можно двигать
    else if (g_look[E_FR_BORDER].hasColor) {  // своя рамка панели
        if (Color(g_look[E_FR_BORDER].color).GetA()) strokeRound(g, Color(g_look[E_FR_BORDER].color), 1.0f, card, 14 * k);
    } else {
        LinearGradientBrush fb(PointF(0, -1), PointF(0, (REAL)h + 1), P.dark ? Color(80, 255, 255, 255) : Color(60, 0, 0, 0),
                               P.dark ? Color(14, 255, 255, 255) : Color(20, 0, 0, 0));
        Pen bp(&fb, 1.0f);
        GraphicsPath cp2;
        roundPath(cp2, card.X, card.Y, card.Width, card.Height, 14 * k);
        g.DrawPath(&bp, &cp2);
    }
    if (g_pnFlash > 0.01f) {  // вспышка после прикрепления: рамка и легкая заливка акцентом
        fillRound(g, withA(P.accent, (BYTE)(46 * g_pnFlash)), card, 14 * k);
        strokeRound(g, withA(P.accent, (BYTE)(255 * g_pnFlash)), 2.2f * k, RectF(card.X + k, card.Y + k, card.Width - 2 * k, card.Height - 2 * k), 13 * k);
    }
    if (g_pnDock && unlocked) {  // прикреплено: значок цепочки справа в заголовке - нажатие открепляет
        REAL cx = w - 18 * k, cy = 15 * k;
        if (g_pnIconHot) fillCircle(g, withA(P.bad, 70), cx, cy, 11 * k);
        Pen lp(g_pnIconHot ? Color(255, 255, 255, 255) : withA(P.accent, 230), 1.4f * k);
        GraphicsPath a, b;
        roundPath(a, cx - 7 * k, cy - 3 * k, 8 * k, 6 * k, 3 * k);
        roundPath(b, cx - 1 * k, cy - 3 * k, 8 * k, 6 * k, 3 * k);
        g.DrawPath(&lp, &a);
        g.DrawPath(&lp, &b);
    }
    // шрифты и цвета - из "Внешний вид -> Друзья"
    FontFamily *ffh, *ffn, *ffs;
    INT sth, stn, sts;
    elemFamily(E_FR_HEAD, ffh, sth);
    elemFamily(E_FR_NICK, ffn, stn);
    elemFamily(E_FR_STAT, ffs, sts);
    auto fsz = [&](int e) { return ELEM[e].baseSize * g_look[e].size / 100.0f * k; };
    Font fh(ffh, fsz(E_FR_HEAD), sth, UnitPixel), fn(ffn, fsz(E_FR_NICK), stn, UnitPixel), fs(ffs, fsz(E_FR_STAT), sts, UnitPixel);
    Color nickC = lookColor(E_FR_NICK), headC = lookColor(E_FR_HEAD);
    bool statOwn = g_look[E_FR_STAT].hasColor != 0;
    Color sameC = lookColor(E_FR_SAME);
    auto statC = [&](const FrRow& r) { return r.same ? sameC : statOwn ? Color(g_look[E_FR_STAT].color) : frRowColor(P, r); };
    int online = (int)rows.size();
    REAL rh = 22 * k;
    // сверху - я: аватарка, ник и мой статус (в рейде / в Сперанце / в игре / в сети)
    {
        FrRow me = frMe();
        accLock();
        me.nick = g_accNick;
        me.av = g_accAvatar;
        accUnlock();
        REAL y0 = 5 * k;
        RectF av(10 * k, y0 + 3 * k, rh - 6 * k, rh - 6 * k);
        Color rc = statC(me);
        Color ring = frRowColor(P, me);
        REAL hr = 0;
        REAL tr = w - (g_pnDock && unlocked ? 38 : 12) * k - hr;  // справа может быть значок цепочки
        frAvatar(g, P, me.av, me.nick, av, &ring, false);
        std::wstring t = frStText(me);
        REAL tw = min(150 * k, w * 0.5f), nx = av.GetRight() + 7 * k;
        REAL nw = max(20 * k, w - nx - tw - (g_pnDock && unlocked ? 36 : 10) * k - hr);
        drawTextIn(g, me.nick.c_str(), &fn, nickC, RectF(nx, y0, nw, rh));
        Color mc = rc;
        drawTextIn(g, t.c_str(), &fs, mc, RectF(tr - tw, y0, tw, rh), 2);
        fillCircle(g, mc, tr - min(tw, textW(g, t.c_str(), &fs)) - 6 * k, y0 + rh / 2, 2.8f * k);
        Pen sp(P.dark ? Color(28, 255, 255, 255) : Color(22, 0, 0, 0), 1.0f);
        g.DrawLine(&sp, 10 * k, 30 * k, w - 10 * k, 30 * k);
    }
    wchar_t hd[64];
    swprintf(hd, 64, T(L"ДРУЗЬЯ · %d из %d в сети"), online, total);
    drawTextIn(g, hd, &fh, headC, RectF(12 * k, 32 * k, w - 24 * k, 18 * k));
    REAL y = (PN_TOP - 2) * k;
    if (rows.empty()) {
        drawTextIn(g, T(L"никого нет в сети"), &fs, P.muted, RectF(12 * k, y, w - 24 * k, rh));
        return;
    }
    grpFrameDraw(g, w, k, fh, fxNow);
    // летящие в рамку - поверх остальных
    std::vector<const FrRow*> ord;
    for (auto& r : rows) if (!g_rowLay[r.id].enter || !g_rowLay[r.id].t0) ord.push_back(&r);
    for (auto& r : rows) if (g_rowLay[r.id].enter && g_rowLay[r.id].t0) ord.push_back(&r);
    for (auto* rp : ord) {
        const FrRow& r = *rp;
        y = rowLayY(g_rowLay[r.id], fxNow) * k;
        RectF av(10 * k, y + 3 * k, rh - 6 * k, rh - 6 * k);
        Color rc = r.same ? sameC : frRowColor(P, r);
        std::wstring t = frStText(r);
        // фон строки: "Золотое стекло" в одном рейде, красный при нокауте, с анимацией переходов
        // по целым пикселям +0.5: тонкая линия ровная, без "лесенки" и размытия
        RectF fr(floorf(5 * k) + 0.5f, floorf(y + 1.5f * k) + 0.5f, floorf(w - 10 * k), floorf(rh - 3 * k));
        REAL hr = rowFxDraw(g, fr, k, g_rowFx[r.id], r.same != 0, sameC, fxNow);  // место под сердце
        frAvatar(g, P, r.av, r.nick, av, &rc, false);
        REAL tw = min(150 * k, w * 0.5f), nx = av.GetRight() + 7 * k, nw = max(20 * k, w - nx - tw - 10 * k - hr);
        // нокнут: надпись и точка плавно становятся белыми
        float kom = rowFxKo(g_rowFx[r.id], fxNow);
        Color stc = fxMix(statC(r), Color(255, 255, 255, 255), kom), dotc = fxMix(rc, Color(255, 255, 255, 255), kom);
        // в одном рейде "играет с тобой" не пишем - и так видно по золотой строке и рамке "В ТВОЕМ РЕЙДЕ"
        bool noText = r.same && t == T(L"играет с тобой") && kom < 0.5f;
        if (noText) tw = 0, nw = max(20 * k, w - nx - 10 * k - hr);
        bool vit = r.same && kom < 0.5f && g_vit[r.id].hp.v >= 0;
        REAL ny = vit ? y - 3.5f * k : y;  // с полосками ник чуть выше, полоски под ним
        drawTextIn(g, r.nick.c_str(), &fn, nickC, RectF(nx, ny, nw, rh));
        if (r.idle) drawZzz(g, nx + min(nw, textW(g, r.nick.c_str(), &fn)) + 3 * k, ny + rh / 2, 10 * k, withA(P.muted, 200));
        if (vit) {
            REAL bx1 = w - 12 * k - hr - (noText ? 0 : tw + 12 * k);
            vitDraw(g, P, RectF(nx, y + 13 * k, max(20 * k, bx1 - nx), 6.7f * k), k, r, fxNow);
        }
        if (!noText) {
            drawTextIn(g, t.c_str(), &fs, stc, RectF(w - 12 * k - tw - hr, y, tw, rh), 2);
            // точка статуса - слева от надписи, на одной линии с ней (цвет статуса - всегда по состоянию)
            fillCircle(g, dotc, w - 12 * k - hr - min(tw, textW(g, t.c_str(), &fs)) - 6 * k, y + rh / 2, 2.8f * k);
        }
        y += rh;
    }
}

// меню панели (правая кнопка, когда оверлей откреплен)
static void panelMenu() {
    wchar_t hk[64] = L"", hide[128];
    if (g_act[A_FRIENDS].vk) hotkeyName(g_act[A_FRIENDS].mods, g_act[A_FRIENDS].vk, hk, 64);
    swprintf(hide, 128, T(L"Скрыть список друзей%ls%ls%ls"), hk[0] ? L" (" : L"", hk, hk[0] ? L")" : L"");
    std::vector<PopItem> items(4);
    items[0].text = T(L"Открыть окно друзей");
    items[0].icon = 0xE716;
    if (g_pnDock) { items[1].text = T(L"Открепить от таймера"); items[1].icon = 0xE77A; }
    else { items[1].text = T(L"Прикрепить: перетащите к таймеру"); items[1].icon = 0xE71B; items[1].disabled = true; }
    items[2].sep = true;
    items[3].text = hide;
    items[3].icon = 0xED1A;
    int c = appMenu(nullptr, items);
    if (c == 0) showFriends();
    else if (c == 1) panelUndock();
    else if (c == 3) friendsPanelToggle();
}

static LRESULT CALLBACK panelProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_NCHITTEST: {
        if (cfg.locked) return HTTRANSPARENT;
        if (g_pnDock) return HTCLIENT;  // прикреплена: перетаскиваем сами - вместе с таймером
        POINT sp = {(short)LOWORD(lp), (short)HIWORD(lp)};
        return (g_pnEdges || panelHitEdges(w, sp)) ? HTCLIENT : HTCAPTION;  // края - размер, остальное - перемещение
    }
    case WM_SETCURSOR: {
        if (LOWORD(lp) != HTCLIENT) break;
        POINT sp;
        GetCursorPos(&sp);
        if (g_pnDock) {
            RECT ir = panelIconRect();
            SetCursor(LoadCursorW(nullptr, PtInRect(&ir, sp) ? IDC_HAND : IDC_SIZEALL));
            return TRUE;
        }
        int e = g_pnEdges ? g_pnEdges : panelHitEdges(w, sp);
        LPCWSTR c = IDC_SIZEALL;
        if (e == (EDGE_L | EDGE_T) || e == (EDGE_R | EDGE_B)) c = IDC_SIZENWSE;
        else if (e == (EDGE_R | EDGE_T) || e == (EDGE_L | EDGE_B)) c = IDC_SIZENESW;
        else if (e & (EDGE_L | EDGE_R)) c = IDC_SIZEWE;
        else if (e) c = IDC_SIZENS;
        SetCursor(LoadCursorW(nullptr, c));
        return TRUE;
    }
    case WM_LBUTTONDOWN: {
        if (cfg.locked) return 0;
        POINT sp;
        GetCursorPos(&sp);
        if (g_pnDock) {
            RECT ir = panelIconRect();
            if (PtInRect(&ir, sp)) { g_pnIconPress = true; SetCapture(w); return 0; }
            g_pnGrpDrag = true;  // тянем панель - едет и таймер
            g_pnGrpPt = sp;
            GetWindowRect(g_hwnd, &g_pnGrpRc);
            SetCapture(w);
            return 0;
        }
        g_pnEdges = panelHitEdges(w, sp);
        if (!g_pnEdges) return 0;
        g_pnStartPt = sp;
        GetWindowRect(w, &g_pnStartRc);
        g_pnStartScale = panelScale();
        g_pnDragging = true;
        SetCapture(w);
        return 0;
    }
    case WM_MOUSEMOVE: {
        if (g_pnDock) {
            POINT c;
            GetCursorPos(&c);
            if (g_pnGrpDrag) {
                cfg.x = g_pnGrpRc.left + c.x - g_pnGrpPt.x;
                cfg.y = g_pnGrpRc.top + c.y - g_pnGrpPt.y;
                SetWindowPos(g_hwnd, nullptr, cfg.x, cfg.y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
                RECT dr = panelDockRect(g_pnDock);  // панель - сразу следом, без задержки
                SetWindowPos(w, nullptr, dr.left, dr.top, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
                return 0;
            }
            RECT ir = panelIconRect();
            bool hot = PtInRect(&ir, c) != 0;
            if (hot != g_pnIconHot) { g_pnIconHot = hot; g_pnForce = true; }
            TRACKMOUSEEVENT t = {sizeof(t), TME_LEAVE, w, 0};
            TrackMouseEvent(&t);
            return 0;
        }
        if (!g_pnEdges) return 0;
        POINT c;
        GetCursorPos(&c);
        int dx = c.x - g_pnStartPt.x, dy = c.y - g_pnStartPt.y;
        int sw = g_pnStartRc.right - g_pnStartRc.left, sh = g_pnStartRc.bottom - g_pnStartRc.top;
        double fH = -1, fV = -1;  // во сколько раз изменить; пропорции сохраняются
        if (g_pnEdges & EDGE_R) fH = (double)(sw + dx) / sw;
        if (g_pnEdges & EDGE_L) fH = (double)(sw - dx) / sw;
        if (g_pnEdges & EDGE_B) fV = (double)(sh + dy) / sh;
        if (g_pnEdges & EDGE_T) fV = (double)(sh - dy) / sh;
        double f = fH > fV ? fH : fV;
        if (f <= 0) return 0;
        int s = max(60, min(400, (int)lround(g_pnStartScale * f)));
        if (s != panelScale()) {
            panelSetScale(s);
            REAL k = s / 100.0f * panelDpi() / 96.0f;
            int nW = (int)(280 * k);
            int nH = (int)lround(sh * (double)s / g_pnStartScale);  // примерно: высота зависит от числа строк
            g_pnX = (g_pnEdges & EDGE_L) ? g_pnStartRc.right - nW : g_pnStartRc.left;
            g_pnY = (g_pnEdges & EDGE_T) ? g_pnStartRc.bottom - nH : g_pnStartRc.top;
        }
        return 0;
    }
    case WM_LBUTTONUP:
        if (g_pnGrpDrag) {
            g_pnGrpDrag = false;
            ReleaseCapture();
            cfgSave();  // новое место таймера
            return 0;
        }
        if (g_pnIconPress) {
            g_pnIconPress = false;
            ReleaseCapture();
            POINT c;
            GetCursorPos(&c);
            RECT ir = panelIconRect();
            if (PtInRect(&ir, c)) { g_pnIconHot = false; panelUndock(); }
            return 0;
        }
        if (g_pnEdges) ReleaseCapture();
        return 0;
    case WM_MOUSELEAVE:
        if (g_pnIconHot) { g_pnIconHot = false; g_pnForce = true; }
        return 0;
    case WM_CAPTURECHANGED:
        if (g_pnGrpDrag) { g_pnGrpDrag = false; cfgSave(); }
        g_pnIconPress = false;
        if (g_pnEdges) {
            g_pnEdges = 0;
            g_pnDragging = false;
            g_pnForce = true;
            panelCfgSave();
        }
        return 0;
    case WM_MOUSEWHEEL: {  // колесико - размер, как у таймера
        if (cfg.locked || g_pnDock) return 0;  // прикреплена - размер берется от таймера
        double steps = (double)GET_WHEEL_DELTA_WPARAM(wp) / WHEEL_DELTA;
        double old = panelScale();
        double nv = old * pow(1.05, steps);
        if ((old < 100.0 && nv >= 100.0) || (old > 100.0 && nv <= 100.0)) nv = 100.0;
        int sNew = (int)lround(nv);
        if (sNew == (int)old) sNew += steps > 0 ? 1 : -1;
        RECT r;
        GetWindowRect(w, &r);
        int s0 = (int)old;
        panelSetScale(sNew);
        // растем от центра
        double f = (double)panelScale() / s0;
        int cw = r.right - r.left, ch = r.bottom - r.top;
        g_pnX = (int)lround(r.left + cw / 2.0 - cw * f / 2.0);
        g_pnY = (int)lround(r.top + ch / 2.0 - ch * f / 2.0);
        panelCfgSave();
        return 0;
    }
    case WM_MBUTTONUP:  // средняя кнопка - снова как у таймера
        if (!cfg.locked && g_pnScale) {
            g_pnScale = 0;
            g_pnForce = true;
            panelCfgSave();
            flash(T(L"друзья: размер как у таймера"), 1200);
        }
        return 0;
    case WM_RBUTTONUP:
        if (!cfg.locked) panelMenu();
        return 0;
    case WM_ENTERSIZEMOVE:
        g_pnDragging = true;
        g_pnAnim.on = false;
        g_pnDragFromDock = g_pnDock != 0;
        if (g_pnDock) { g_pnDock = 0; panelCfgSaveDock(); }  // потащили прикрепленную - отцепляем
        g_pnDockHover = 0;
        guidesHitTest();
        SetTimer(w, 7, 16, nullptr);  // места для прикрепления: появление, "дыхание"
        return 0;
    case WM_MOVING:
        guidesHitTest();
        return 0;
    case WM_TIMER:
        if (wp == 7) guidesTick(w);
        return 0;
    case WM_EXITSIZEMOVE: {
        g_pnDragging = false;
        RECT r;
        GetWindowRect(w, &r);
        g_pnX = r.left;
        g_pnY = r.top;
        int side = g_pnDockHover;
        g_pnDockHover = 0;
        g_guideWant = false;  // места плавно гаснут (таймер 7 доработает и остановится)
        if (side) {  // прикрепить: плавно встает на место и берет ширину таймера
            if (side >= 3) g_pnDockOff = guideOff();  // слева/справа - на той высоте, где отпустили
            g_pnDock = side;
            panelCfgSaveDock();
            panelStartAnim(1, r, panelDockRect(side), 420);
            static const wchar_t* nm[5] = {L"", L"друзья: прикреплены сверху", L"друзья: прикреплены снизу", L"друзья: прикреплены слева", L"друзья: прикреплены справа"};
            flash(T(nm[side]), 1500);
        } else if (g_pnDragFromDock) {  // отцепили перетаскиванием - возвращаем свой размер
            RECT to = {r.left, r.top, r.left + panelFreeW(), r.top + (r.bottom - r.top)};
            panelStartAnim(3, r, to, 320);
        }
        g_pnDragFromDock = false;
        panelCfgSave();
        return 0;
    }
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_NCRBUTTONUP:
        if (!cfg.locked) panelMenu();  // правый клик в режиме перемещения - меню
        return 0;
    }
    return DefWindowProcW(w, msg, wp, lp);
}

static void friendsPanelToggle() {
    if (!accLoggedIn()) {
        flash(T(L"войдите в аккаунт: Настройки - Аккаунт"));
        showFriends();
        return;
    }
    g_frCfgStrip = !g_frCfgStrip;
    panelCfgSave();
    flash(g_frCfgStrip ? T(L"друзья: показаны") : T(L"друзья: скрыты"));
    g_stSig.clear();
    if (g_set) InvalidateRect(g_set, nullptr, FALSE);
}

// вызывается из таймера кадра оверлея: показать/спрятать/перерисовать
static void stripTick(ULONGLONG now) {
    static ULONGLONG last = 0;
    static bool offLoaded = false;
    if (!offLoaded) { offLoaded = true; panelLoadDockOff(); }
    // анимация или вспышка - рисуем каждый кадр
    g_pnFlash = g_pnFlashT0 && now - g_pnFlashT0 < 700 ? 1.0f - (float)(now - g_pnFlashT0) / 700.0f : 0.0f;
    if ((g_pnAnim.on || g_pnFlash > 0) && !g_pnDragging) g_pnForce = true;
    {  // анимации строк (блик, нокаут, подъем) - ~30 кадров в секунду
        static ULONGLONG fxLast = 0;
        if (g_rowFxBusy && !g_pnDragging && now - fxLast >= 33) { fxLast = now; g_pnForce = true; }
    }
    // прикреплено: сразу следуем за таймером (его тащат или меняют размер), без ожидания 250 мс
    if (g_pnDock && !g_pnAnim.on && !g_pnDragging && g_frStrip && IsWindowVisible(g_frStrip)) {
        RECT want = panelDockRect(g_pnDock), cur;
        GetWindowRect(g_frStrip, &cur);
        if (want.right - want.left != g_stW || want.bottom - want.top != g_stH) g_pnForce = true;
        else if (want.left != cur.left || want.top != cur.top)
            SetWindowPos(g_frStrip, nullptr, want.left, want.top, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    }
    if (!g_pnForce && (now - last < 250 || (g_pnDragging && !g_pnEdges))) return;
    if (g_pnEdges && !g_pnForce) return;  // во время изменения размера рисуем только при смене размера
    g_pnForce = false;
    last = now;
    bool logged = accLoggedIn();
    std::vector<FrRow> rows;
    int total = 0;
    if (logged) {
        accLock();
        total = (int)g_fr.size();
        for (auto& r : g_fr)
            if (r.st > 0 && rows.size() < 8) rows.push_back(r);
        accUnlock();
    }
    // видно, когда включено, вошли в аккаунт и оверлей сейчас может показываться (игра на переднем плане и т.д.)
    bool want = g_frCfgStrip && logged && !g_gameHidden && !g_hidden;  // общий бинд "скрыть/показать" прячет и друзей
    if (!g_frStrip) {
        if (!want) return;
        static bool reg = false;
        if (!reg) {
            WNDCLASSEXW wc = {};
            wc.cbSize = sizeof(wc);
            wc.lpfnWndProc = panelProc;
            wc.hInstance = g_inst;
            wc.hCursor = LoadCursorW(nullptr, IDC_SIZEALL);
            wc.lpszClassName = L"ArcSyncFriendPanel_horr1zzon";
            RegisterClassExW(&wc);
            reg = true;
        }
        g_frStrip = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"ArcSyncFriendPanel_horr1zzon", L"",
                                    WS_POPUP, 0, 0, 10, 10, nullptr, nullptr, g_inst, nullptr);
        if (!g_frStrip) return;
    }
    if (!want) {
        if (IsWindowVisible(g_frStrip)) ShowWindow(g_frStrip, SW_HIDE);
        g_stSig.clear();
        return;
    }
    // закреплено - клики сквозь окно
    LONG_PTR ex = GetWindowLongPtrW(g_frStrip, GWL_EXSTYLE), nex = ex;
    if (cfg.locked) nex |= WS_EX_TRANSPARENT;
    else nex &= ~(LONG_PTR)WS_EX_TRANSPARENT;
    if (nex != ex) SetWindowLongPtrW(g_frStrip, GWL_EXSTYLE, nex);

    REAL k = panelK();
    // эффекты строк: состояние "в одном рейде"/"нокнут", рамка "В твоем рейде" и раскладка строк
    bool fxBusy = false;
    // нок друга держим до подъема: короткий сбой "в одном рейде" (распознавание кода, сеть) анимацию не обрывает
    static std::map<std::wstring, ULONGLONG> sameAt;
    for (auto& r : rows) {
        if (r.same) sameAt[r.id] = now;
        auto it = sameAt.find(r.id);
        bool sameHold = r.same || (it != sameAt.end() && now - it->second < 15000);
        fxBusy |= rowFxUpdate(r.id, r.same != 0, sameHold && r.down && r.st == 2, now);
    }
    for (auto& r : rows) fxBusy |= vitUpdate(r, now);  // анимации здоровья и брони
    fxBusy |= grpLayoutUpdate(rows, now);  // сортирует rows: сначала те, кто с тобой в рейде
    g_rowFxBusy = fxBusy;
    int w = (int)(280 * k);  // статус вида "в сети (играет с тобой)" - шире
    int h = (int)(PN_TOP * k + g_pnRowsU * 22 * k + 6 * k);
    bool placed = false;  // место задано прикреплением или анимацией - без проверки краев экрана
    int ax = 0, ay = 0;
    g_pnAlpha = 255;
    if (g_pnAnim.on) {
        double t = (double)(now - g_pnAnim.t0) / g_pnAnim.dur;
        if (t >= 1) t = 1;
        RECT to = g_pnAnim.kind == 1 ? panelDockRect(g_pnDock) : g_pnAnim.to;  // к таймеру - цель живая
        to.bottom = to.top + h;
        double e = g_pnAnim.kind == 1 ? easeOutBack(t) : easeOutCubic(t);
        auto L = [&](LONG a, LONG b) { return (int)lround(a + (b - a) * e); };
        RECT& f = g_pnAnim.from;
        ax = L(f.left, to.left);
        ay = L(f.top, to.top);
        w = max((int)(60 * panelDpi() / 96.0f), L(f.right - f.left, to.right - to.left));
        if (g_pnAnim.kind == 2) g_pnAlpha = (BYTE)lround(255 * (1.0 - 0.35 * sin(t * 3.14159)));  // открепление: легкое "мерцание"
        placed = true;
        if (t >= 1) {
            g_pnAnim.on = false;
            if (g_pnAnim.kind == 1) g_pnFlashT0 = now;  // встали на место - вспышка рамки
            else { g_pnX = to.left; g_pnY = to.top; panelCfgSave(); }
        }
    } else if (g_pnDock) {
        RECT dr = panelDockRect(g_pnDock);
        ax = dr.left;
        ay = dr.top;
        w = dr.right - dr.left;
        placed = true;
    }
    // место: сохраненное, иначе - под таймером
    if (g_pnX == INT_MIN) {
        RECT orc;
        GetWindowRect(g_hwnd, &orc);
        g_pnX = orc.left;
        g_pnY = orc.bottom + (int)(8 * k);
    }
    // не даем уйти за пределы экранов
    RECT want_rc = {g_pnX, g_pnY, g_pnX + w, g_pnY + h};
    MONITORINFO mi = {sizeof(mi)};
    GetMonitorInfoW(MonitorFromRect(&want_rc, MONITOR_DEFAULTTONEAREST), &mi);
    int x = max((int)mi.rcWork.left, min(g_pnX, (int)mi.rcWork.right - w));
    int y = max((int)mi.rcWork.top, min(g_pnY, (int)mi.rcWork.bottom - h));
    if (placed) { x = ax; y = ay; }
    // масштаб всегда от ширины: свободная - свой размер, прикрепленная - ширина таймера, в анимации - плавно между ними
    k = w / 280.0f;
    h = (int)(PN_TOP * k + g_pnRowsU * 22 * k + 6 * k);

    std::wstring sig;
    if (g_grpN) sig += L"grp" + std::to_wstring(g_grpN) + L";";
    if (fxBusy) sig += L"fx" + std::to_wstring(now / 33) + L";";
    for (auto& r : rows) sig += r.nick + L"|" + frStText(r) + (r.same && r.down ? L"!" : L"") + L"/" + std::to_wstring(r.hp) + L"." + std::to_wstring(r.ar) + L"." + std::to_wstring(r.an) + L";";
    {
        FrRow me = frMe();
        accLock();
        sig += L"me:" + g_accNick + L"|" + g_accAvatar + L"|";
        accUnlock();
        sig += frStText(me) + L";";
        sig += L"lk" + std::to_wstring(g_lookGen);
    }
    sig += std::to_wstring(total) + L"/" + std::to_wstring(w) + L"x" + std::to_wstring(h) + L"@" + std::to_wstring(cfg.theme) + L"/" +
           std::to_wstring(cfg.opacity) + (cfg.locked ? L"L" : L"U") + std::to_wstring(x) + L"," + std::to_wstring(y) + L"d" + std::to_wstring(g_pnDock) + (g_pnIconHot ? L"h" : L"") +
           L"f" + std::to_wstring((int)(g_pnFlash * 40)) + L"a" + std::to_wstring(g_pnAlpha);
    if (sig != g_stSig) {
        g_stSig = sig;
        HDC sdc = GetDC(nullptr);
        if (!g_stDC) g_stDC = CreateCompatibleDC(sdc);
        if (!g_stDib || g_stW != w || g_stH != h) {
            if (g_stDib) DeleteObject(g_stDib);
            BITMAPINFO bi = {};
            bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
            bi.bmiHeader.biWidth = w;
            bi.bmiHeader.biHeight = -h;
            bi.bmiHeader.biPlanes = 1;
            bi.bmiHeader.biBitCount = 32;
            bi.bmiHeader.biCompression = BI_RGB;
            g_stDib = CreateDIBSection(sdc, &bi, DIB_RGB_COLORS, &g_stBits, nullptr, 0);
            g_stW = w;
            g_stH = h;
        }
        if (g_stDib) {
            HGDIOBJ old = SelectObject(g_stDC, g_stDib);
            {
                Bitmap bmp(w, h, w * 4, PixelFormat32bppPARGB, (BYTE*)g_stBits);
                Graphics gg(&bmp);
                panelPaint(gg, rows, total, w, h, k, !cfg.locked);
            }
            POINT src = {0, 0}, dst = {x, y};
            SIZE sz = {w, h};
            BLENDFUNCTION bf = {AC_SRC_OVER, 0, (BYTE)lround(cfg.opacity * 2.55 * g_pnAlpha / 255.0), AC_SRC_ALPHA};
            UpdateLayeredWindow(g_frStrip, sdc, &dst, &sz, g_stDC, &src, 0, &bf, ULW_ALPHA);
            SelectObject(g_stDC, old);
        }
        ReleaseDC(nullptr, sdc);
    }
    SetWindowPos(g_frStrip, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    if (!IsWindowVisible(g_frStrip)) ShowWindow(g_frStrip, SW_SHOWNOACTIVATE);
}

// ---------- вкладка настроек "Аккаунт" ----------
enum { AK_STEAM, AK_DISCORD, AK_CANCEL, AK_NICK, AK_FRIENDS, AK_LOGOUT, AK_PANEL, AK_SAMPLES, AK_SAMPDIR, AK_LINK0 = 20, AK_UNLINK0 = 30, AK_HELP = 40, AK_UNDOCK = 50 };

static void pageAccount(UI& u) {
    const Pal& P = spal();
    Graphics& g = *u.g;
    bool logged = accLoggedIn();
    REAL y0 = SF(64);
    if (!logged) {
        RectF c(SF(CX), y0, SF(CWID), SF(250));
        uiCard(u, c, L"АККАУНТ", 0, nullptr);
        if (u.mode == UI_PAINT)
            drawTextWrap(g, T(L"Аккаунт нужен для друзей: добавлять их по никнейму, видеть, кто в игре и кто с вами в одном рейде. "
                              L"Пароль не нужен - вход подтверждается на сайте Steam или Discord, программа ваш пароль не видит. "
                              L"Аккаунт создается автоматически при первом входе."),
                         sBody, P.muted, RectF(c.X + SF(20), c.Y + SF(42), c.Width - SF(40), SF(100)));
        REAL by = c.Y + SF(160);
        if (g_accLogging) {
            if (u.mode == UI_PAINT) {
                wchar_t t[160];
                swprintf(t, 160, T(L"Подтвердите вход в браузере (%ls)..."), g_accPendingP.c_str());
                drawTextIn(g, t, sBody, P.accent, RectF(c.X + SF(20), by, SF(400), SF(36)));
            }
            uiButton(u, W_ACC0 + AK_CANCEL, RectF(c.GetRight() - SF(20) - SF(140), by, SF(140), SF(36)), L"Отмена", 0);
        } else {
            RectF b1(c.X + SF(20), by, SF(290), SF(40)), b2(c.X + SF(20) + SF(300), by, SF(280), SF(40));
            uiButton(u, W_ACC0 + AK_STEAM, b1, L"Войти через Steam", 1);
            uiButton(u, W_ACC0 + AK_DISCORD, b2, L"Войти через Discord", 0);
            if (u.mode == UI_PAINT) {
                drawBrand(g, L"steam", RectF(b1.X + SF(12), b1.Y + SF(9), SF(22), SF(22)), hovAmt(W_ACC0 + AK_STEAM), true);
                drawBrand(g, L"discord", RectF(b2.X + SF(12), b2.Y + SF(9), SF(22), SF(22)), hovAmt(W_ACC0 + AK_DISCORD), true);
            }
        }
        return;
    }
    // аккаунт
    RectF c1(SF(CX), y0, SF(CWID), SF(168));
    uiCard(u, c1, L"АККАУНТ", 0, nullptr);
    accLock();
    std::wstring nick = g_accNick;
    std::vector<AccLink> ls = g_accLinks;
    int nfr = (int)g_fr.size(), non = 0;
    for (auto& r : g_fr) non += r.st > 0;
    accUnlock();
    RectF r1(c1.X + SF(20), c1.Y + SF(42), SF(300), SF(32));
    uiLabel(u, L"Никнейм", r1);
    if (u.mode == UI_PAINT) {
        accLock();
        std::wstring myAv = g_accAvatar;
        accUnlock();
        drawAvatar(g, myAv, nick, RectF(c1.X + SF(170), r1.Y + SF(2), SF(28), SF(28)), SF(5));
        REAL nx = c1.X + SF(208), nw = c1.GetRight() - SF(20) - SF(140) - SF(14) - nx;  // все место до кнопки
        drawTextFit(g, nick.c_str(), sSemi, P.text, RectF(nx, r1.Y, nw, r1.Height), 0);
    }
    uiButton(u, W_ACC0 + AK_NICK, RectF(c1.GetRight() - SF(20) - SF(140), r1.Y, SF(140), SF(32)), L"Изменить", 0);
    RectF r2(c1.X + SF(20), c1.Y + SF(80), SF(300), SF(32));
    uiLabel(u, L"Друзья", r2);
    if (u.mode == UI_PAINT) {
        wchar_t t[64];
        swprintf(t, 64, T(L"%d, в сети: %d"), nfr, non);
        drawTextIn(g, t, sBody, P.muted, RectF(c1.X + SF(170), r2.Y, SF(300), r2.Height));
    }
    uiButton(u, W_ACC0 + AK_FRIENDS, RectF(c1.GetRight() - SF(20) - SF(140), r2.Y, SF(140), SF(32)), L"Открыть список", 1);
    RectF r3(c1.X + SF(20), c1.Y + SF(118), SF(300), SF(32));
    uiLabel(u, L"Выйти из аккаунта на этом ПК", r3, true);
    uiButton(u, W_ACC0 + AK_LOGOUT, RectF(c1.GetRight() - SF(20) - SF(140), r3.Y, SF(140), SF(32)), L"Выйти", 0);

    // привязки
    RectF c2(SF(CX), c1.GetBottom() + SF(12), SF(CWID), SF(198));
    uiCard(u, c2, L"ПРИВЯЗАННЫЕ АККАУНТЫ", 0, nullptr);
    for (int i = 0, row = 0; i < 5; ++i) {
        if (PROV[i] == std::wstring(L"telegram")) continue;  // привязку Telegram убрали
        RectF r(c2.X + SF(20), c2.Y + SF(40) + row++ * SF(38), SF(150), SF(32));
        const AccLink* L = nullptr;
        for (auto& l : ls)
            if (l.p == PROV[i]) L = &l;
        if (u.mode == UI_PAINT) drawBrand(g, PROV[i], RectF(r.X, r.Y + (r.Height - SF(22)) / 2, SF(22), SF(22)), 0, L != nullptr);
        uiLabel(u, PROVN[i], RectF(r.X + SF(32), r.Y, r.Width - SF(32), r.Height));
        if (u.mode == UI_PAINT) {
            std::wstring t = L ? (L->name.empty() ? std::wstring(T(L"привязан")) : L->name) : std::wstring(T(L"не привязан"));
            drawTextIn(g, t.c_str(), sBody, L ? P.go : P.muted, RectF(c2.X + SF(170), r.Y, SF(280), r.Height));
        }
        RectF br(c2.GetRight() - SF(20) - SF(140), r.Y, SF(140), SF(30));
        if (L) uiButton(u, W_ACC0 + AK_UNLINK0 + i, br, L"Отвязать", 0);
        else if (!g_accLogging) uiButton(u, W_ACC0 + AK_LINK0 + i, br, L"Привязать", 1);
        else if (g_accPendingP == PROV[i]) uiButton(u, W_ACC0 + AK_CANCEL, br, L"Отмена", 0);
    }

    // друзья поверх игры
    RectF c3(SF(CX), c2.GetBottom() + SF(12), SF(CWID), SF(
#ifdef TEST_BUILD
        150
#else
        96
#endif
        ));
    uiCard(u, c3, L"ДРУЗЬЯ ПОВЕРХ ИГРЫ", 0, nullptr);
    RectF t1(c3.X + SF(20), c3.Y + SF(40), g_pnDock ? SF(380) : SF(520), SF(32));
    if (u.mode == UI_PAINT) {
        wchar_t hk[64] = L"", lab[160];
        if (g_act[A_FRIENDS].vk) hotkeyName(g_act[A_FRIENDS].mods, g_act[A_FRIENDS].vk, hk, 64);
        swprintf(lab, 160, T(L"Показывать окно друзей поверх игры%ls%ls%ls"), hk[0] ? L" (" : L"", hk, hk[0] ? L")" : L"");
        drawTextIn(g, lab, sBody, P.text, t1);
    }
    uiToggle(u, W_ACC0 + AK_PANEL, RectF(c3.GetRight() - SF(20) - SF(44), t1.Y + SF(5), SF(44), SF(22)), g_frCfgStrip != 0);
    if (g_pnDock) uiButton(u, W_ACC0 + AK_UNDOCK, RectF(c3.GetRight() - SF(20) - SF(44) - SF(16) - SF(130), t1.Y, SF(130), SF(30)), L"Открепить", 0);
#ifdef TEST_BUILD
    RectF t2(c3.X + SF(20), c3.Y + SF(80), SF(400), SF(32));
    uiLabel(u, L"Сохранять образцы кода рейда (тест)", t2);
    uiButton(u, W_ACC0 + AK_SAMPDIR, RectF(c3.GetRight() - SF(20) - SF(44) - SF(16) - SF(150), t2.Y, SF(150), SF(30)), L"Папка", 0);
    uiToggle(u, W_ACC0 + AK_SAMPLES, RectF(c3.GetRight() - SF(20) - SF(44), t2.Y + SF(5), SF(44), SF(22)), g_frCfgSamples != 0);
#endif
}

static void accountClick(int k) {
    if (k == AK_STEAM) accPush([]() { accBrowserFlow(L"steam", false); });
    else if (k == AK_DISCORD) accPush([]() { accBrowserFlow(L"discord", false); });
    else if (k == AK_CANCEL) InterlockedExchange(&g_accCancel, 1);
    else if (k == AK_NICK) showProfileDialog(g_set);
    else if (k == AK_FRIENDS) showFriends();
    else if (k == AK_LOGOUT)
        accPush([]() {
            apiCall(L"POST", L"/a/logout", "{}", nullptr);
            accClearLocal();
            logLine(L"аккаунт: выход");
            accSetMsg(L"Вы вышли из аккаунта", false);
        });
    else if (k == AK_UNDOCK) panelUndock();
    else if (k == AK_PANEL) {
        g_frCfgStrip = !g_frCfgStrip;
        panelCfgSave();
        g_stSig.clear();
    } else if (k == AK_SAMPLES) {
        g_frCfgSamples = !g_frCfgSamples;
        frCfgSave();
    } else if (k == AK_SAMPDIR) {
        wchar_t dir[MAX_PATH];
        swprintf(dir, MAX_PATH, L"%ls\\raid_samples", g_cfgDir);
        CreateDirectoryW(dir, nullptr);
        ShellExecuteW(nullptr, L"open", dir, nullptr, nullptr, SW_SHOWNORMAL);
    } else if (k >= AK_LINK0 && k < AK_LINK0 + 5) {
        std::wstring p = PROV[k - AK_LINK0];
        accPush([p]() { accBrowserFlow(p, true); });
    } else if (k >= AK_UNLINK0 && k < AK_UNLINK0 + 5) {
        std::wstring p = PROV[k - AK_UNLINK0];
        accPush([p]() { accSimple(L"/a/unlink", "{\"p\":\"" + u8(p) + "\"}", true); });
    }
    if (g_set) InvalidateRect(g_set, nullptr, FALSE);
}

// ---------- связь с остальной программой ----------
// главное окно получило WM_ACC_UPDATE; wp = 1 - сверить ник программы с ником аккаунта
// ---------- вход при запуске ----------
// Без входа через Steam программа не работает: оверлей и горячие клавиши ждут, пока человек войдет.
// Ник берется из Steam (на сервере), сменить его можно потом в программе.
static HWND g_gate;
static bool g_gateTut = false;  // после входа открыть настройки с обучением (первый запуск)
static int g_gateHot = 0, g_gatePress = 0;
enum { GA_STEAM = 1, GA_CANCEL, GA_QUIT, GA_DISCORD, GA_LANG0 = 10 };  // GA_LANG0..+2 - язык: RU / EN / DE
static const int GATE_W = 440, GATE_H = 540;

static RectF gateRect(int a) {
    REAL W0 = FS(GATE_W), pad = FS(32);
    if (a >= GA_LANG0 && a <= GA_LANG0 + 2) {  // переключатель языка - вверху справа
        REAL cw = FS(38), x0 = W0 - FS(16) - 3 * cw;
        return RectF(x0 + (a - GA_LANG0) * cw, FS(16), cw, FS(26));
    }
    if (a == GA_STEAM) return RectF(pad, FS(276), W0 - 2 * pad, FS(52));
    if (a == GA_DISCORD) return RectF(pad, FS(340), W0 - 2 * pad, FS(52));
    if (a == GA_CANCEL) return RectF(W0 / 2 - FS(70), FS(348), FS(140), FS(32));
    return RectF(W0 / 2 - FS(80), FS(GATE_H - 44), FS(160), FS(28));
}
static void gatePaint(Graphics& g) {
    const Pal& P = pal();
    REAL W0 = FS(GATE_W), H0 = FS(GATE_H), pad = FS(32);
    drawAppBg(g, (int)W0, (int)H0, P);
    // мягкое свечение акцента сверху
    {
        GraphicsPath gp;
        gp.AddEllipse(W0 * 0.1f, -FS(120), W0 * 0.8f, FS(260));
        PathGradientBrush pb(&gp);
        pb.SetCenterColor(withA(P.accent, 60));
        Color e = withA(P.accent, 0);
        int n = 1;
        pb.SetSurroundColors(&e, &n);
        g.FillPath(&pb, &gp);
    }
    drawLogo(g, W0 / 2 - FS(34), FS(34), FS(68));
    Font ft(g_ffSemi, FS(24), g_semiStyle, UnitPixel), fb(g_ffUI, FS(13.5f), FontStyleRegular, UnitPixel),
        fbtn(g_ffSemi, FS(15), g_semiStyle, UnitPixel), fs(g_ffUI, FS(12), FontStyleRegular, UnitPixel);
    drawTextIn(g, T(L"Вход в Lockstep"), &ft, P.text, RectF(pad, FS(118), W0 - 2 * pad, FS(32)), 1);
    {
        StringFormat sf;
        sf.SetAlignment(StringAlignmentCenter);
        SolidBrush tb(P.muted);
        g.DrawString(T(L"Войдите через Steam или Discord - ник подставится сам."), -1, &fb, RectF(pad, FS(162), W0 - 2 * pad, FS(44)), &sf, &tb);
        SolidBrush tb2(withA(P.muted, 170));
        g.DrawString(T(L"Пароль программа не видит: вход подтверждается в браузере."), -1, &fs, RectF(pad, FS(212), W0 - 2 * pad, FS(40)), &sf, &tb2);
    }
    bool busy = g_accLogging != 0;
    RectF sb = gateRect(GA_STEAM);
    if (busy) {
        glassCard(g, P, sb, FS(14), P.dark ? 150 : 220);
        drawTextIn(g, T(L"Подтвердите вход в браузере..."), &fbtn, P.accent, sb, 1);
        RectF cb = gateRect(GA_CANCEL);
        if (g_gateHot == GA_CANCEL) fillRound(g, withA(P.text, 20), cb, FS(8));
        drawTextIn(g, T(L"Отмена"), &fs, P.muted, cb, 1);
    } else {
        // кнопки в цветах сервисов: градиент, логотип, светлеют и светятся при наведении
        auto brandBtn = [&](int id, const wchar_t* prov, const wchar_t* label, Color top, Color bot, Color glow) {
            RectF b = gateRect(id);
            bool hot = g_gateHot == id;
            int d = hot ? 22 : 0;
            for (int q = 3; q >= 1 && hot; --q)
                strokeRound(g, withA(glow, (BYTE)(22 * (4 - q))), FS(1.5f) * q,
                            RectF(b.X - q * FS(1.2f), b.Y - q * FS(1.2f), b.Width + q * FS(2.4f), b.Height + q * FS(2.4f)), FS(14) + q);
            (void)d;
            // фирменный цвет в премиальной подаче: градиент, отблеск, стеклянная грань сверху
            Color mid((BYTE)255, (BYTE)((top.GetR() + bot.GetR()) / 2), (BYTE)((top.GetG() + bot.GetG()) / 2), (BYTE)((top.GetB() + bot.GetB()) / 2));
            (void)mid;
            premiumBtn(g, P, b, FS(14), 1, hot ? 1.0f : 0.0f, glow);  // карбон с фирменной полосой
            std::wstring t = T(label);
            REAL tw = textW(g, t.c_str(), &fbtn), ls = FS(26), gx = b.X + (b.Width - (ls + FS(12) + tw)) / 2;
            if (std::wstring(prov) == L"discord") {  // белый логотип на фирменном фоне - рисуем силуэт белым
                Bitmap* bm = brandLogo(prov);
                if (bm) {
                    ColorMatrix cm = {{{0, 0, 0, 0, 0}, {0, 0, 0, 0, 0}, {0, 0, 0, 0, 0}, {0, 0, 0, 1, 0}, {1, 1, 1, 0, 1}}};
                    ImageAttributes ia;
                    ia.SetColorMatrix(&cm);
                    g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
                    g.DrawImage(bm, RectF(gx, b.Y + (b.Height - ls) / 2, ls, ls), 0, 0, (REAL)bm->GetWidth(), (REAL)bm->GetHeight(), UnitPixel, &ia);
                }
            } else drawBrand(g, prov, RectF(gx, b.Y + (b.Height - ls) / 2, ls, ls), hot ? 1.0f : 0.0f, true);
            drawTextIn(g, t.c_str(), &fbtn, Color(255, 255, 255, 255), RectF(gx + ls + FS(12), b.Y, tw + FS(10), b.Height));
        };
        brandBtn(GA_STEAM, L"steam", L"Войти через Steam", Color(255, 42, 71, 94), Color(255, 23, 26, 33), Color(255, 102, 192, 244));
        brandBtn(GA_DISCORD, L"discord", L"Войти через Discord", Color(255, 104, 117, 245), Color(255, 71, 82, 196), Color(255, 160, 170, 255));
    }
    // ошибка входа
    accLock();
    std::wstring m = g_accMsg;
    bool bad = g_accMsgBad, fresh = g_accMsg[0] && GetTickCount64() - g_accMsgAt < 8000;
    accUnlock();
    if (fresh && bad) {  // ошибка - плашкой под кнопками, в стиле программы
        RectF eb(pad, FS(410), W0 - 2 * pad, FS(48));
        fillRound(g, withA(P.bad, P.dark ? 34 : 26), eb, FS(12));
        strokeRound(g, withA(P.bad, 150), 1.0f, eb, FS(12));
        // значок "!" в кружке
        REAL cx = eb.X + FS(24), cy = eb.Y + eb.Height / 2;
        fillCircle(g, withA(P.bad, 230), cx, cy, FS(10));
        Pen ip(Color(255, 255, 255, 255), FS(2));
        ip.SetStartCap(LineCapRound);
        ip.SetEndCap(LineCapRound);
        g.DrawLine(&ip, cx, cy - FS(5), cx, cy + FS(1));
        fillCircle(g, Color(255, 255, 255, 255), cx, cy + FS(4.5f), FS(1.2f));
        drawTextFit(g, m.c_str(), &fs, P.text, RectF(eb.X + FS(44), eb.Y, eb.Width - FS(56), eb.Height), 0);
    }
    RectF qb = gateRect(GA_QUIT);
    if (g_gateHot == GA_QUIT) fillRound(g, withA(P.text, 16), qb, FS(8));
    drawTextIn(g, T(L"Выйти из программы"), &fs, g_gateHot == GA_QUIT ? P.text : withA(P.muted, 200), qb, 1);
    // язык: RU / EN / DE - сегменты в общей рамке, выбранный подсвечен акцентом
    {
        static const wchar_t* codes[3] = {L"RU", L"EN", L"DE"};
        RectF all(gateRect(GA_LANG0).X, gateRect(GA_LANG0).Y, gateRect(GA_LANG0).Width * 3, gateRect(GA_LANG0).Height);
        fillRound(g, withA(P.dark ? Color(255, 0, 0, 0) : Color(255, 255, 255, 255), P.dark ? 70 : 160), all, FS(8));
        strokeRound(g, P.dark ? Color(36, 255, 255, 255) : Color(30, 0, 0, 0), 1.0f, all, FS(8));
        Font fl(g_ffSemi, FS(11.5f), g_semiStyle, UnitPixel);
        for (int k = 0; k < 3; ++k) {
            RectF r = gateRect(GA_LANG0 + k);
            bool sel = g_lang == k, hot = g_gateHot == GA_LANG0 + k;
            RectF in(r.X + FS(2), r.Y + FS(2), r.Width - FS(4), r.Height - FS(4));
            if (sel) fillRound(g, withA(P.accent, P.dark ? 70 : 55), in, FS(6));
            else if (hot) fillRound(g, P.dark ? Color(20, 255, 255, 255) : Color(16, 0, 0, 0), in, FS(6));
            drawTextIn(g, codes[k], &fl, sel ? P.text : hot ? P.text : P.muted, r, 1);
        }
    }
    dlgChrome(g, P, GATE_W, GATE_H, false, false);
}
static int gateHitAt(REAL x, REAL y) {
    bool busy = g_accLogging != 0;
    if (!busy && gateRect(GA_STEAM).Contains(x, y)) return GA_STEAM;
    if (!busy && gateRect(GA_DISCORD).Contains(x, y)) return GA_DISCORD;
    if (busy && gateRect(GA_CANCEL).Contains(x, y)) return GA_CANCEL;
    if (gateRect(GA_QUIT).Contains(x, y)) return GA_QUIT;
    for (int k = 0; k < 3; ++k) if (gateRect(GA_LANG0 + k).Contains(x, y)) return GA_LANG0 + k;
    return 0;
}
static LRESULT CALLBACK gateProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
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
            gatePaint(g);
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
        if (wp == 7) {  // плавное появление (из заставки)
            static ULONGLONG t0 = 0;
            if (!t0) t0 = GetTickCount64();
            REAL k = min(1.0f, (GetTickCount64() - t0) / 260.0f);
            if (k >= 1) {
                KillTimer(w, 7);
                t0 = 0;
                SetWindowLongW(w, GWL_EXSTYLE, GetWindowLongW(w, GWL_EXSTYLE) & ~WS_EX_LAYERED);
                RedrawWindow(w, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_ALLCHILDREN);
            } else SetLayeredWindowAttributes(w, 0, (BYTE)(255 * k * k * (3 - 2 * k)), LWA_ALPHA);
            return 0;
        }
        // fallthrough
    case WM_ACC_UPDATE:
        InvalidateRect(w, nullptr, FALSE);
        return 0;
    case WM_MOUSEMOVE: {
        int h = gateHitAt((short)LOWORD(lp), (short)HIWORD(lp));
        if (h != g_gateHot) { g_gateHot = h; InvalidateRect(w, nullptr, FALSE); }
        TRACKMOUSEEVENT t = {sizeof(t), TME_LEAVE, w, 0};
        TrackMouseEvent(&t);
        SetCursor(LoadCursorW(nullptr, h ? IDC_HAND : IDC_ARROW));
        return 0;
    }
    case WM_MOUSELEAVE:
        if (g_gateHot) { g_gateHot = 0; InvalidateRect(w, nullptr, FALSE); }
        return 0;
    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT) return TRUE;
        break;
    case WM_LBUTTONDOWN: {
        int h = gateHitAt((short)LOWORD(lp), (short)HIWORD(lp));
        if (h) { g_gatePress = h; SetCapture(w); }
        else { ReleaseCapture(); SendMessageW(w, WM_NCLBUTTONDOWN, HTCAPTION, 0); }
        return 0;
    }
    case WM_LBUTTONUP: {
        int pa = g_gatePress;
        g_gatePress = 0;
        if (GetCapture() == w) ReleaseCapture();
        if (!pa || gateHitAt((short)LOWORD(lp), (short)HIWORD(lp)) != pa) return 0;
        if (pa == GA_STEAM) accPush([]() { accBrowserFlow(L"steam", false); });
        else if (pa == GA_DISCORD) accPush([]() { accBrowserFlow(L"discord", false); });
        else if (pa == GA_CANCEL) InterlockedExchange(&g_accCancel, 1);
        else if (pa == GA_QUIT) PostMessageW(g_hwnd, WM_CLOSE, 0, 0);
        else if (pa >= GA_LANG0 && pa <= GA_LANG0 + 2 && g_lang != pa - GA_LANG0) {  // язык - сразу и навсегда
            cfg.lang = g_lang = pa - GA_LANG0;
            wchar_t v[4];
            swprintf(v, 4, L"%d", cfg.lang);
            WritePrivateProfileStringW(L"overlay", L"lang", v, g_cfgPath);
            SetWindowTextW(w, T(L"Lockstep - вход"));
            langChanged();
        }
        InvalidateRect(w, nullptr, FALSE);
        return 0;
    }
    case WM_KEYDOWN:
        if (wp == VK_RETURN && !g_accLogging) accPush([]() { accBrowserFlow(L"steam", false); });
        return 0;
    case WM_CLOSE: return 0;  // закрыть можно только входом или "Выйти из программы"
    case WM_DESTROY:
        g_gate = nullptr;
        return 0;
    }
    return DefWindowProcW(w, msg, wp, lp);
}
static void showLoginGate() {
    if (g_gate) {
        ShowWindow(g_gate, SW_SHOWNORMAL);
        SetForegroundWindow(g_gate);
        return;
    }
    static bool reg = false;
    if (!reg) {
        WNDCLASSEXW wc = {};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = gateProc;
        wc.hInstance = g_inst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hIcon = g_iconBig;
        wc.hIconSm = g_iconSmall;
        wc.style = CS_DROPSHADOW;
        wc.lpszClassName = L"ArcSyncLoginGate_horr1zzon";
        RegisterClassExW(&wc);
        reg = true;
    }
    HDC sdc = GetDC(nullptr);
    g_frDpi = GetDeviceCaps(sdc, LOGPIXELSY);
    g_profDpi = g_frDpi;
    ReleaseDC(nullptr, sdc);
    RECT wa;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    int ww = (int)FS(GATE_W), wh = (int)FS(GATE_H);
    g_gate = CreateWindowExW(WS_EX_APPWINDOW | WS_EX_TOPMOST | WS_EX_LAYERED, L"ArcSyncLoginGate_horr1zzon", T(L"Lockstep - вход"), WS_POPUP | WS_MINIMIZEBOX,
                             wa.left + (wa.right - wa.left - ww) / 2, wa.top + (wa.bottom - wa.top - wh) / 2, ww, wh, nullptr, nullptr, g_inst, nullptr);
    if (!g_gate) return;
    dlgFrame(g_gate, pal());
    SetTimer(g_gate, 1, 500, nullptr);  // состояние входа и сообщения
    SetLayeredWindowAttributes(g_gate, 0, 0, LWA_ALPHA);  // появляется плавно - продолжение заставки
    SetTimer(g_gate, 7, 15, nullptr);
    ShowWindow(g_gate, SW_SHOWNORMAL);
    SetForegroundWindow(g_gate);
}
// вызывается при изменениях аккаунта: вошли - закрыть окно входа (и, если это первый запуск, открыть обучение); вышли - показать снова
static void gateCheck() {
    if (accLoggedIn()) {
        if (g_gate) {
            DestroyWindow(g_gate);
            flash(T(L"вход выполнен"), 1500);
            if (g_gateTut) { g_gateTut = false; PostMessageW(g_hwnd, WM_OPEN_SETTINGS, 1, 0); }
        }
    } else if (!g_gate) {  // вышли из аккаунта: закрыть все окна программы - остается только окно входа
        if (g_mb) { g_mbDone = true; DestroyWindow(g_mb); }
        if (g_prof) { g_profDone = true; DestroyWindow(g_prof); }
        if (g_fb && !g_fbSending) { g_fbDone = true; DestroyWindow(g_fb); }
        if (g_pfWnd) DestroyWindow(g_pfWnd);
        if (g_adWnd) DestroyWindow(g_adWnd);
        if (g_frWnd) DestroyWindow(g_frWnd);
        if (g_set) SendMessageW(g_set, WM_CLOSE, 0, 0);  // как "Отмена": несохраненные изменения откатываются
        showLoginGate();
    }
}
// из главного окна: нужен вход? тогда показать окно входа (tut - после входа открыть обучение)
static bool gateIntercept(bool tut) {
    if (accLoggedIn()) return false;
    if (tut) g_gateTut = true;
    showLoginGate();
    return true;
}

static void accOnUpdate(WPARAM wp) {
    if (wp == 1) {
        accLock();
        std::wstring n = g_accNick;
        accUnlock();
        if (!n.empty() && wcscmp(n.c_str(), g_profNick)) profileSave(g_profName, n.c_str());
    }
    if (g_frWnd) PostMessageW(g_frWnd, WM_ACC_UPDATE, 0, 0);
    if (g_adWnd) PostMessageW(g_adWnd, WM_ACC_UPDATE, 0, 0);
    if (g_pfWnd) PostMessageW(g_pfWnd, WM_ACC_UPDATE, 0, 0);
    if (g_gate) PostMessageW(g_gate, WM_ACC_UPDATE, 0, 0);
    gateCheck();
    if (g_set) InvalidateRect(g_set, nullptr, FALSE);
    g_stSig.clear();
}
// --- смена ника: раз в 30 дней, перед сменой - предупреждение ---
static double nowMs() {
    FILETIME ft;
    GetSystemTimeAsFileTime(&ft);
    ULARGE_INTEGER u = {{ft.dwLowDateTime, ft.dwHighDateTime}};
    return (double)((u.QuadPart - 116444736000000000ULL) / 10000ULL);
}
static std::wstring msDate(double ms) {  // мс от 1970 -> "05.01.2027" (местное время)
    ULARGE_INTEGER u;
    u.QuadPart = (ULONGLONG)ms * 10000ULL + 116444736000000000ULL;
    FILETIME ft = {u.LowPart, u.HighPart}, lf;
    SYSTEMTIME st;
    FileTimeToLocalFileTime(&ft, &lf);
    FileTimeToSystemTime(&lf, &st);
    wchar_t b[32];
    swprintf(b, 32, L"%02d.%02d.%04d", st.wDay, st.wMonth, st.wYear);
    return b;
}
static bool nickCaseOnly(const wchar_t* a, const wchar_t* b) { return _wcsicmp(a, b) == 0; }
// нельзя сменить ник сейчас? - текст ошибки для поля (nullptr - можно)
static const wchar_t* accNickLocked(const wchar_t* nick) {
    if (!accLoggedIn()) return nullptr;
    accLock();
    std::wstring cur = g_accNick;
    double next = g_accNickNext;
    accUnlock();
    if (cur.empty() || nickCaseOnly(nick, cur.c_str()) || next <= nowMs()) return nullptr;
    static wchar_t m[128];
    swprintf(m, 128, T(L"Никнейм можно менять раз в 30 дней - следующая смена %ls"), msDate(next).c_str());
    return m;
}
// перед сменой ника - предупредить; false - передумали
static bool accNickConfirm(HWND owner, const wchar_t* nick) {
    if (!accLoggedIn()) return true;
    accLock();
    std::wstring cur = g_accNick;
    accUnlock();
    if (cur.empty() || nickCaseOnly(nick, cur.c_str())) return true;
    wchar_t t[512];
    swprintf(t, 512, T(L"Новый никнейм: %ls\nСейчас: %ls\n\nСменить никнейм можно раз в 30 дней: следующая смена будет доступна %ls."),
             nick, cur.c_str(), msDate(nowMs() + 30 * 86400000.0).c_str());
    return appConfirm(owner, T(L"Сменить никнейм?"), t, T(L"Сменить"), false);
}

// ник изменили в окне профиля: если вошли в аккаунт - поменять и на сервере
static void accNickChanged() {
    if (!accLoggedIn()) return;
    std::wstring n = g_profNick;
    accLock();
    bool same = n == g_accNick;
    accUnlock();
    if (same) return;
    accPush([n]() {
        std::string r;
        int code = apiCall(L"POST", L"/a/nick", "{\"nick\":\"" + jEsc(n) + "\"}", &r);
        JV j;
        jParseUtf8(r, j);
        if (j[L"nickNext"].t == 2) { accLock(); g_accNickNext = j[L"nickNext"].n; accUnlock(); }
        if (code == 200 && j[L"ok"].num()) {
            accLock();
            g_accNick = j[L"nick"].str();
            accUnlock();
            accSetMsg(L"Никнейм изменен", false);
        } else {
            std::wstring e = j[L"err"].str();
            accSetMsg(e.empty() ? T(L"Не удалось изменить никнейм") : e.c_str(), true);
            PostMessageW(g_hwnd, WM_ACC_UPDATE, 1, 0);  // вернуть ник аккаунта
        }
    });
}

static bool nickOk() { return g_profNick[0] && !checkNick(g_profNick); }

static void accStart() {
    accLock();
    accUnlock();
    frCfgLoad();
    accLoadToken();
    g_accEvt = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    g_raidEvt = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    CloseHandle(CreateThread(nullptr, 0, accThread, nullptr, 0, nullptr));
    CloseHandle(CreateThread(nullptr, 0, raidThread, nullptr, 0, nullptr));
}
