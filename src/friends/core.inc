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
static HDC g_dwDC;   // буфер окна, которое сейчас рисуется (текст DirectWrite со смайликами); нужен и в меню окна друзей
static RECT g_dwRc;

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

// ---------- общее соединение (14.12) ----------
// Раньше каждый запрос открывал свою сессию WinHTTP: новое TCP + TLS рукопожатие на каждый сигнал, сообщение, приглашение
// (до Cloudflare это 3-4 круга по сети вместо одного). Теперь одна сессия на всю программу: соединения переиспользуются (keep-alive),
// HTTP/2 (несколько запросов в одном соединении), HTTP/3 на Windows 11 (QUIC поверх UDP, обходит обрывы TCP у провайдера,
// при сбое WinHTTP сам откатывается на TCP), ответы сжаты gzip (Cloudflare сжимает JSON сам, WinHTTP распаковывает).
// config.ini [net] h3=0 - выключить HTTP/3, gz=0 - выключить сжатие (на случай проблем у конкретного игрока)
#ifndef WINHTTP_PROTOCOL_FLAG_HTTP2
#define WINHTTP_PROTOCOL_FLAG_HTTP2 0x1
#endif
#ifndef WINHTTP_PROTOCOL_FLAG_HTTP3
#define WINHTTP_PROTOCOL_FLAG_HTTP3 0x2
#endif
static volatile LONG g_apiErr = 0;  // код ошибки Windows последнего запроса без ответа (12002 тайм-аут, 12007 имя не найдено, 12029 нет соединения, 12175 TLS)
static INIT_ONCE g_httpOnce = INIT_ONCE_STATIC_INIT;
static HINTERNET g_httpSes = nullptr;
static CRITICAL_SECTION g_httpCs;
static std::map<std::wstring, HINTERNET> g_httpCon;  // host:port -> соединение (WinHttpConnect, живёт всю программу)
static volatile LONG g_httpProto = -1;               // последний протокол ответа: 0 - HTTP/1.1, 1 - HTTP/2, 2 - HTTP/3
static volatile LONG g_netNoH3 = 0;                  // HTTP/3 отключён автоматически (нестабилен на этой сети - VPN и т.п.)
static volatile LONG g_h3Fail = 0;                   // подряд тайм-аутов на HTTP/3
static void httpSetProtocols(HINTERNET ses, bool h3) {  // HTTP/3 есть только в Windows 11; нет - откат на HTTP/2
    DWORD v = WINHTTP_PROTOCOL_FLAG_HTTP2 | (h3 ? WINHTTP_PROTOCOL_FLAG_HTTP3 : 0);
    if (!WinHttpSetOption(ses, WINHTTP_OPTION_ENABLE_HTTP_PROTOCOL, &v, sizeof(v))) {
        v = WINHTTP_PROTOCOL_FLAG_HTTP2;
        WinHttpSetOption(ses, WINHTTP_OPTION_ENABLE_HTTP_PROTOCOL, &v, sizeof(v));
    }
}
static BOOL CALLBACK httpInitOnce(PINIT_ONCE, PVOID, PVOID*) {
    InitializeCriticalSection(&g_httpCs);
    HINTERNET ses = WinHttpOpen(L"Lockstep", 4 /* WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY */, nullptr, nullptr, 0);
    if (!ses) ses = WinHttpOpen(L"Lockstep", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, nullptr, nullptr, 0);
    if (!ses) return TRUE;
    WinHttpSetTimeouts(ses, 4000, 4000, 5000, 6000);  // 14.12: ответа ждём 6 с (было 8, с повтором выходило 16)
    DWORD v = 8;
    WinHttpSetOption(ses, WINHTTP_OPTION_MAX_CONNS_PER_SERVER, &v, sizeof(v));  // HTTP/1.1: не 2 соединения, а до 8 (сигнал не ждёт снимки)
    bool h3 = GetPrivateProfileIntW(L"net", L"h3", 1, g_cfgPath) != 0, gz = GetPrivateProfileIntW(L"net", L"gz", 1, g_cfgPath) != 0;
    if (gz) { v = WINHTTP_DECOMPRESSION_FLAG_ALL; if (!WinHttpSetOption(ses, WINHTTP_OPTION_DECOMPRESSION, &v, sizeof(v))) logLine(L"сеть: сжатие ответов недоступно"); }
    httpSetProtocols(ses, h3);
    g_httpSes = ses;
    return TRUE;
}
// HTTP/3 (QUIC поверх UDP) нестабилен на некоторых сетях (VPN часто рвёт/глушит UDP): после нескольких тайм-аутов подряд
// программа сама уходит на HTTP/2 (TCP) на эту сессию, без правки конфига. Сессию не пересоздаём (её держат другие потоки):
// меняем протоколы на лету и сбрасываем соединения, чтобы новые запросы поднялись по HTTP/2.
static void httpDowngradeH3() {
    if (InterlockedExchange(&g_netNoH3, 1)) return;  // уже перешли
    EnterCriticalSection(&g_httpCs);
    if (g_httpSes) httpSetProtocols(g_httpSes, false);
    for (auto& kv : g_httpCon) if (kv.second) WinHttpCloseHandle(kv.second);
    g_httpCon.clear();
    LeaveCriticalSection(&g_httpCs);
    InterlockedExchange(&g_httpProto, -1);
    logLine(L"сеть: HTTP/3 нестабилен, переход на HTTP/2");
}
static HINTERNET httpCon(const wchar_t* host, INTERNET_PORT port) {
    InitOnceExecuteOnce(&g_httpOnce, httpInitOnce, nullptr, nullptr);
    if (!g_httpSes) return nullptr;
    std::wstring k = std::wstring(host) + L":" + std::to_wstring(port);
    EnterCriticalSection(&g_httpCs);
    HINTERNET c = g_httpCon[k];
    if (!c) c = g_httpCon[k] = WinHttpConnect(g_httpSes, host, port, 0);
    LeaveCriticalSection(&g_httpCs);
    return c;
}
// после обрыва связи соединения протухают - сбросить, чтобы следующий запрос поднял свежее (иначе «работает только после перезапуска»)
static void httpDropCons() {
    EnterCriticalSection(&g_httpCs);
    for (auto& kv : g_httpCon) if (kv.second) WinHttpCloseHandle(kv.second);
    g_httpCon.clear();
    LeaveCriticalSection(&g_httpCs);
}
static void httpNoteProto(HINTERNET req) {
    DWORD p = 0, l = sizeof(p);
    if (!WinHttpQueryOption(req, WINHTTP_OPTION_HTTP_PROTOCOL_USED, &p, &l)) return;
    LONG k = (p & WINHTTP_PROTOCOL_FLAG_HTTP3) ? 2 : (p & WINHTTP_PROTOCOL_FLAG_HTTP2) ? 1 : 0;
    if (InterlockedExchange(&g_httpProto, k) != k) logLine(k == 2 ? L"сеть: HTTP/3" : k == 1 ? L"сеть: HTTP/2" : L"сеть: HTTP/1.1");
}
// один запрос по общему соединению. sendFailed - запрос не ушёл (тогда его можно безопасно повторить: сервер его не видел)
static int httpDo(HINTERNET con, const wchar_t* method, const wchar_t* path, bool secure, const std::wstring& hdr, const std::string* body,
                  std::string* out, size_t maxOut, bool& sendFailed) {
    sendFailed = false;
    int code = 0;
    HINTERNET req = WinHttpOpenRequest(con, method, path, nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, secure ? WINHTTP_FLAG_SECURE : 0);
    if (!req) { InterlockedExchange(&g_apiErr, (LONG)GetLastError()); return 0; }
    bool post = body != nullptr;
    if (!WinHttpSendRequest(req, hdr.empty() ? WINHTTP_NO_ADDITIONAL_HEADERS : hdr.c_str(), hdr.empty() ? 0 : (DWORD)-1,
                            post ? (LPVOID)body->data() : nullptr, post ? (DWORD)body->size() : 0, post ? (DWORD)body->size() : 0, 0)) {
        sendFailed = true;
    } else if (WinHttpReceiveResponse(req, nullptr)) {
        DWORD sc = 0, sl = sizeof(sc);
        WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &sc, &sl, nullptr);
        code = (int)sc;
        httpNoteProto(req);
        if (out) {
            char buf[16384];
            for (;;) {
                DWORD n = 0;
                if (!WinHttpReadData(req, buf, sizeof(buf), &n) || !n) break;
                out->append(buf, n);
                if (out->size() > maxOut) break;
            }
        }
    }
    if (!code) InterlockedExchange(&g_apiErr, (LONG)GetLastError());
    WinHttpCloseHandle(req);
    return code;
}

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
    HINTERNET con = httpCon(host, uc.nPort);
    if (!con) { InterlockedExchange(&g_apiErr, (LONG)GetLastError()); return 0; }
    std::wstring hdr = L"Content-Type: application/json\r\n";
    if (auth && g_accTok[0]) {
        wchar_t t[80];
        swprintf(t, 80, L"%hs", g_accTok);
        hdr += L"Authorization: Bearer " + std::wstring(t) + L"\r\n";
    }
    bool post = wcscmp(method, L"POST") == 0, sendFailed = false;
    int code = 0;
    for (int attempt = 0; attempt < 2; ++attempt) {  // повтор - только если запрос не ушёл (старое соединение закрыто сервером)
        if (out) out->clear();
        code = httpDo(con, method, fullPath.c_str(), uc.nScheme == INTERNET_SCHEME_HTTPS, hdr, post ? &body : nullptr, out, 256 * 1024, sendFailed);
        if (code || !sendFailed) break;
    }
    // автоподстройка: HTTP/3 стабилен - счётчик обнуляется; тайм-ауты подряд на HTTP/3 - уходим на HTTP/2
    if (code) InterlockedExchange(&g_h3Fail, 0);
    else if (!g_netNoH3 && g_httpProto == 2 && g_apiErr == 12002 /* ERROR_WINHTTP_TIMEOUT */) {
        if (InterlockedIncrement(&g_h3Fail) >= 3) httpDowngradeH3();
    }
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
struct FrRow { std::wstring id, nick, extra, av, sid, bd, fm; int st = 0, same = 0, seen = 0, idle = 0, loc = 0, ss = 0, rt = -1, down = 0, hp = -1, ar = 0, an = 0; };  // hp 0..100 (-1 нет данных), ar - броня 0..100%, an - блоков у щита (4/7/9, 0 - брони нет)  // down - нокнут  // rt - минут в рейде  // ss - статус Steam: 2 не беспокоить, 3/4 нет на месте  // loc: 1 - Сперанца, 2 - рейд
struct AccLink { std::wstring p, name; };
static std::vector<FrRow> g_fr, g_frIn, g_frOut, g_frSug;
static std::vector<AccLink> g_accLinks;
static std::wstring g_accNick, g_accId, g_accAvatar, g_accBd;  // g_accBd - свои значки (коды через запятую)
static std::wstring g_accFm;  // своя рамка аватара (код)
static int g_fmVer = 2;       // версия картинок рамок с сервера (fmv)
static std::wstring fmUrlOf(const std::wstring& k) { return k.empty() ? std::wstring() : L"https://api.cadentastudio.com/lockstep/fr/" + k + L".png?v=" + std::to_wstring(g_fmVer); }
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
static HWND g_frWnd, g_frStrip;
static int g_frCfgStrip = 1, g_frCfgRaid = 1, g_frCfgSamples = 1;

// сверка рейда
static volatile LONG g_gameOn = 0;       // окно игры найдено
static volatile LONG g_idle = 0;         // бездействует: нет мыши/клавиатуры/геймпада больше 5 минут
static wchar_t g_raidCode[32];           // последний подтвержденный код (для показа)
static char g_raidHash2[65], g_raidPrev[65];  // 26.12: хеш кода с похожими знаками, сведёнными к одному; прежний хеш того же рейда, если код исправлен
static char g_raidHash[65];              // SHA-256 последних двух групп; пусто - не в рейде
static ULONGLONG g_raidStartAt = 0;      // когда появился текущий код (начало рейда, экран загрузки)
static ULONGLONG g_raidSeenAt = 0;       // когда код последний раз был виден
// компас вверху экрана есть только в рейде: в меню код висит прежний, но "играет с тобой" не показываем
static volatile LONG g_inMenu = 0;
static volatile LONG g_mapShots = 0;
static volatile LONG g_codeShotsOff = 0, g_hpShotsOff = 0;  // сбор снимков кода и ХП выключен в админке (hb osh: 0, hsh: 0)      // сервер включил сбор снимков карт (hb msh, 12.12)        // компас не виден >= 45 с, пока игра на переднем плане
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
    wcsncpy(g_accMsg, srvT(m).c_str(), 259);
    g_accMsg[259] = 0;
    g_accMsgBad = bad;
    g_accMsgAt = GetTickCount64();
    accUnlock();
    accNotify();
}
// очереди работы с сервером (14.12). Раньше всё шло одной очередью в потоке сигнала: отправка сообщения ждала сигнал
// (при плохой сети до 8 с), загрузку профиля и аватарок, а привязка аккаунта (ожидание входа в браузере до 10 мин) держала
// вообще все действия. Теперь:
//  accPush     - действия игрока (сообщение, приглашение, «Готов», отсчёт, друзья): свой поток, по порядку, ничего не ждут
//  accPushLoad - загрузки (профиль, история чата, поиск, списки баннеров/значков): свой поток, действия не задерживают
//  accPushLong - долгое (вход и привязка через браузер): каждый раз отдельный поток
// После действия свежее состояние забирает поток сигнала (hbKick), а не само действие: следующее сообщение не ждёт ответа сигнала
struct JobQ {
    CRITICAL_SECTION cs;
    HANDLE evt = nullptr;
    std::deque<std::function<void()>> q;
};
static DWORD WINAPI jobQThread(LPVOID p) {
    JobQ* j = (JobQ*)p;
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    for (;;) {
        WaitForSingleObject(j->evt, INFINITE);
        for (;;) {
            std::function<void()> f;
            EnterCriticalSection(&j->cs);
            if (!j->q.empty()) { f = std::move(j->q.front()); j->q.pop_front(); }
            LeaveCriticalSection(&j->cs);
            if (!f) break;
            f();
        }
    }
    return 0;
}
static void jobQPush(JobQ*& j, std::function<void()> f) {
    static INIT_ONCE once = INIT_ONCE_STATIC_INIT;
    static CRITICAL_SECTION mk;
    InitOnceExecuteOnce(&once, [](PINIT_ONCE, PVOID, PVOID*) -> BOOL { InitializeCriticalSection(&mk); return TRUE; }, nullptr, nullptr);
    EnterCriticalSection(&mk);
    if (!j) {
        JobQ* n = new JobQ;
        InitializeCriticalSection(&n->cs);
        n->evt = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        CloseHandle(CreateThread(nullptr, 0, jobQThread, n, 0, nullptr));
        j = n;
    }
    LeaveCriticalSection(&mk);
    EnterCriticalSection(&j->cs);
    j->q.push_back(std::move(f));
    LeaveCriticalSection(&j->cs);
    SetEvent(j->evt);
}
static JobQ* g_actQ = nullptr;
static JobQ* g_loadQ = nullptr;
static void accPush(std::function<void()> f) { jobQPush(g_actQ, std::move(f)); }
static void accPushLoad(std::function<void()> f) { jobQPush(g_loadQ, std::move(f)); }
static DWORD WINAPI longJobThread(LPVOID p) {
    auto* f = (std::function<void()>*)p;
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    (*f)();
    delete f;
    return 0;
}
static void accPushLong(std::function<void()> f) {
    auto* h = new std::function<void()>(std::move(f));
    HANDLE t = CreateThread(nullptr, 0, longJobThread, h, 0, nullptr);
    if (t) CloseHandle(t); else delete h;
}
// попросить поток сигнала забрать свежее состояние сразу (после своего действия), не дожидаясь обычного интервала и паузы после ошибок
static volatile LONG g_hbKick = 0;
static void hbKick() {
    InterlockedExchange(&g_hbKick, 1);
    if (g_accEvt) SetEvent(g_accEvt);
}

// ---------- «звонок» (14.12): постоянное соединение WebSocket /a/ws ----------
// Сервер шлёт по нему только толчок "r" («у тебя новое»: сообщение, приглашение, «Готов», отсчёт, заявка), программа сразу
// делает обычный сигнал (hbKick). Пинг "p" раз в 25 с, сервер отвечает "q"; тишина 70 с - соединение считается мёртвым.
// Обрыв - переподключение через 2, 5, 15, 30, 60 с; пока соединения нет, всё работает опросом, как раньше.
// Своя сессия WinHTTP без HTTP/2/3 (WebSocket в WinHTTP только поверх HTTP/1.1). config.ini [net] bell=0 - выключить
static void bellApply(const std::string& s);  // ниже, после разбора группы
static CRITICAL_SECTION g_bellCs;
static HINTERNET g_bellWs = nullptr;
static volatile LONG g_bellOn = 0;          // соединение открыто
static volatile ULONGLONG g_bellRx = 0;     // когда последний раз что-то пришло
static void bellCloseLocked() {
    if (g_bellWs) { WinHttpCloseHandle(g_bellWs); g_bellWs = nullptr; }  // Receive в потоке звонка сразу вернёт ошибку
}
static DWORD WINAPI bellPingThread(LPVOID) {
    for (;;) {
        Sleep(8000);
        EnterCriticalSection(&g_bellCs);
        if (g_bellWs) {
            if (!accLoggedIn() || GetTickCount64() - g_bellRx > 18000) {
                logLine(!accLoggedIn() ? L"звонок: выход из аккаунта - закрыто" : L"звонок: нет ответа 18 с - переподключение");
                bellCloseLocked();
            } else WinHttpWebSocketSend(g_bellWs, WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE, (void*)"p", 1);
        }
        LeaveCriticalSection(&g_bellCs);
    }
    return 0;
}
static DWORD WINAPI bellThread(LPVOID) {
    InitializeCriticalSection(&g_bellCs);
    CloseHandle(CreateThread(nullptr, 0, bellPingThread, nullptr, 0, nullptr));
    HINTERNET ses = nullptr;
    int fails = 0;
    static const DWORD waits[] = {2000, 5000, 15000, 30000, 60000};
    for (;;) {
        if (!accLoggedIn() || !g_statsUrl[0] || GetPrivateProfileIntW(L"net", L"bell", 1, g_cfgPath) == 0) { Sleep(3000); continue; }
        if (!ses) {
            ses = WinHttpOpen(L"Lockstep", 4, nullptr, nullptr, 0);
            if (!ses) ses = WinHttpOpen(L"Lockstep", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, nullptr, nullptr, 0);
            if (!ses) { Sleep(30000); continue; }
            WinHttpSetTimeouts(ses, 8000, 8000, 8000, 0);  // ожидание толчка - без тайм-аута, живость проверяет пинг
        }
        std::wstring url = std::wstring(g_statsUrl) + L"/a/ws?v=2";  // v=2: сервер шлёт изменения группы сразу с данными (JSON), а не только толчок
        URL_COMPONENTS uc = {};
        uc.dwStructSize = sizeof(uc);
        wchar_t host[256], upath[1024];
        uc.lpszHostName = host; uc.dwHostNameLength = 256; uc.lpszUrlPath = upath; uc.dwUrlPathLength = 1024;
        if (!WinHttpCrackUrl(url.c_str(), 0, 0, &uc)) { Sleep(60000); continue; }
        DWORD code = 0, err = 0;
        ULONGLONG t0 = GetTickCount64();
        HINTERNET con = WinHttpConnect(ses, host, uc.nPort, 0), ws = nullptr;
        if (con) {
            HINTERNET req = WinHttpOpenRequest(con, L"GET", upath, nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                               uc.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0);
            if (req) {
                WinHttpSetOption(req, WINHTTP_OPTION_UPGRADE_TO_WEB_SOCKET, nullptr, 0);
                wchar_t hdr[120];
                swprintf(hdr, 120, L"Authorization: Bearer %hs\r\n", g_accTok);
                if (WinHttpSendRequest(req, hdr, (DWORD)-1, nullptr, 0, 0, 0) && WinHttpReceiveResponse(req, nullptr)) {
                    DWORD sl = sizeof(code);
                    WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &code, &sl, nullptr);
                    if (code == 101) ws = WinHttpWebSocketCompleteUpgrade(req, 0);
                }
                if (!ws) err = GetLastError();
                WinHttpCloseHandle(req);
            }
        } else err = GetLastError();
        if (ws) {
            EnterCriticalSection(&g_bellCs);
            g_bellWs = ws; g_bellRx = GetTickCount64();
            LeaveCriticalSection(&g_bellCs);
            InterlockedExchange(&g_bellOn, 1);
            logLine(L"звонок: подключено");
            hbKick();  // пока не было соединения, могло что-то прийти
            std::string msg;
            for (;;) {
                char buf[8192];
                DWORD n = 0;
                WINHTTP_WEB_SOCKET_BUFFER_TYPE bt;
                DWORD e = WinHttpWebSocketReceive(ws, buf, sizeof(buf), &n, &bt);
                if (e) { err = e; break; }
                g_bellRx = GetTickCount64();
                if (bt == WINHTTP_WEB_SOCKET_CLOSE_BUFFER_TYPE) break;
                msg.append(buf, n);
                if (bt == WINHTTP_WEB_SOCKET_UTF8_FRAGMENT_BUFFER_TYPE || bt == WINHTTP_WEB_SOCKET_BINARY_FRAGMENT_BUFFER_TYPE) {
                    if (msg.size() > 512 * 1024) msg.clear();
                    continue;
                }
                if (!msg.empty() && msg[0] == 'r') hbKick();
                else if (!msg.empty() && msg[0] == '{') bellApply(msg);
                msg.clear();
            }
            InterlockedExchange(&g_bellOn, 0);
            EnterCriticalSection(&g_bellCs);
            if (g_bellWs == ws) bellCloseLocked();
            LeaveCriticalSection(&g_bellCs);
        }
        if (con) WinHttpCloseHandle(con);
        bool lasted = GetTickCount64() - t0 > 60000;
        if (lasted) fails = 0;
        logLine(L"звонок: %ls (код %lu, ошибка %lu), повтор через %lu с", ws ? L"разрыв" : L"не подключилось", code, err, (code == 401 ? 60000 : waits[min(fails, 4)]) / 1000);
        Sleep(code == 401 ? 60000 : waits[min(fails, 4)]);
        if (!lasted) ++fails;
    }
    return 0;
}
// отправка снимков (код, ХП, карты) - своей очередью в своём потоке (12.12): большие запросы больше не задерживают
// сигнал и статус друзей. Очередь не больше 6 заданий: если сеть не успевает, новые снимки просто пропускаются
static CRITICAL_SECTION g_upCs;
static HANDLE g_upEvt = nullptr;
static std::deque<std::function<void()>> g_upJobs;
static DWORD WINAPI upThread(LPVOID) {
    for (;;) {
        WaitForSingleObject(g_upEvt, INFINITE);
        for (;;) {
            std::function<void()> f;
            EnterCriticalSection(&g_upCs);
            if (!g_upJobs.empty()) { f = std::move(g_upJobs.front()); g_upJobs.pop_front(); }
            LeaveCriticalSection(&g_upCs);
            if (!f) break;
            f();
        }
    }
}
static void upPush(std::function<void()> f) {
    static bool init = false;
    if (!init) {
        init = true;
        InitializeCriticalSection(&g_upCs);
        g_upEvt = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        CloseHandle(CreateThread(nullptr, 0, upThread, nullptr, 0, nullptr));
    }
    EnterCriticalSection(&g_upCs);
    bool ok = g_upJobs.size() < 6;
    if (ok) g_upJobs.push_back(std::move(f));
    LeaveCriticalSection(&g_upCs);
    if (ok) SetEvent(g_upEvt);
}

static void accClearLocal() {
    g_accTok[0] = 0;
    accSaveToken();
    accLock();
    g_fr.clear(); g_frIn.clear(); g_frOut.clear(); g_frSug.clear(); g_accLinks.clear();
    g_accNick.clear(); g_accId.clear(); g_accBd.clear();
    accUnlock();
}

// ---- значки (выдает админ). Картинки - заранее нарисованные PNG (ресурсы 400.. по размерам, src/badges)
static const int BD_SIZES[] = {16, 18, 20, 22, 24, 26, 28, 32, 36, 40, 48, 56, 64, 72, 96, 128};
// код, первый ресурс картинок, выдаёт админ (1) или автоматически (0). Новый значок: строка здесь + PNG в rc + BADGES на сервере
struct BdDef { const wchar_t* k; int res; int man; };
static const BdDef BD_DEF[] = {{L"beta", 400, 1}, {L"bee", 430, 1}, {L"dev", 470, 1}, {L"creator", 490, 1}, {L"wprism", 510, 1}};
static const int BD_N = sizeof(BD_DEF) / sizeof(BD_DEF[0]);
static int bdIdx(const std::wstring& k) { for (int i = 0; i < BD_N; ++i) if (k == BD_DEF[i].k) return i; return -1; }
static int bdSlot(const std::wstring& k) { int i = bdIdx(k); return i >= 0 && !BD_DEF[i].man ? 2 : 1; }  // 1 - выданный вручную, 2 - автоматический
static bool bdKnown(const std::wstring& k) { return bdIdx(k) >= 0; }
static std::vector<std::wstring> bdList(const std::wstring& s) {
    std::vector<std::wstring> o;
    size_t a = 0;
    while (a <= s.size()) {
        size_t b = s.find(L',', a);
        if (b == std::wstring::npos) b = s.size();
        std::wstring k = s.substr(a, b - a);
        if (bdKnown(k)) o.push_back(k);
        a = b + 1;
    }
    return o;
}
static const wchar_t* bdTitle(const std::wstring& k) { return k == L"beta" ? T(L"Бета-тестер") : k == L"bee" ? T(L"Пчёлка") : k == L"dev" ? L"Cadenta Studio" : k == L"creator" ? T(L"Создатель контента") : k == L"wprism" ? T(L"Крылатая призма Lockstep") : L""; }
// баннеры шапки профиля (сервер BANNERS): код -> название
static const wchar_t* bnTitle(const std::wstring& k) {
    static const wchar_t* t[][2] = {{L"dam", L"Плотина"}, {L"radar", L"Радары в снегу"}, {L"giant", L"Упавший гигант"}, {L"observ", L"Обсерватория"},
        {L"sunset", L"Машина на закате"}, {L"overpass", L"Эстакада"}, {L"launch", L"Стартовая площадка"}, {L"works", L"Цех"},
        {L"speranza", L"Сперанца"}, {L"sphere", L"Затопленный город"},
        {L"depths", L"Затерянные глубины"}, {L"signal", L"Перехват сигнала"}, {L"waste", L"Сквозь пустошь"}, {L"match", L"Последний матч"},
        {L"eclipse", L"Солнечное затмение"}, {L"workshop", L"Мастерская рейдера"}, {L"park", L"Заброшенный парк"}, {L"autumn", L"Осенняя находка"},
        {L"chase", L"Погоня"}, {L"bunker", L"Подземный комплекс"},
        {L"bee_real", L"Пчёлы"}, {L"bee_neon", L"Неоновые пчёлы"}, {L"bee_toon", L"Пчёлки"}, {L"bee_side", L"Пчёлка и соты"}};
    for (auto& x : t) if (k == x[0]) return T(x[1]);
    return L"";
}
// уведомления о наградах из сигнала (aw): значок, открытые баннеры; rev - только обновить профиль
struct AwIt { std::wstring t, k, n; };  // награда из пачки: вид (bd, bn, pb, fm), код, название
struct AwNote { std::wstring kind, code; std::vector<std::wstring> bn; std::vector<AwIt> its; };
static volatile LONG g_nn = 0;           // непрочитанных уведомлений (лента, 16.12) - колокольчик в профиле
static ULONGLONG g_nnRingAt = 0;         // пришло новое: колокольчик покачивается несколько секунд
static void awwShow();    // окно «Мои награды» (awards.inc)
static void awwReload();
static void nfToggle();   // список уведомлений под колокольчиком профиля
static void nfHide();
static bool nfIsOpen();
static HWND g_umWnd = nullptr, g_umOwner = nullptr;
static void updStart();
static void umToggle(HWND owner, RECT anchor, int mode);  // меню своего ника (usermenu.inc)
static bool umIsOpen();
static void umHide();
static std::vector<AwNote> g_awQ;
enum { WM_AWARD = WM_APP + 90, WM_PF_BNMENU = WM_APP + 91, WM_PF_CMBACK = WM_APP + 93 };
static const wchar_t* bdDesc(const std::wstring& k) { return k == L"beta" ? T(L"Участник тестирования Lockstep") : k == L"bee" ? T(L"Особый значок Lockstep") : k == L"dev" ? T(L"Разработчик Lockstep") : k == L"creator" ? T(L"Делает видео и стримы о Lockstep") : k == L"wprism" ? T(L"Уникальный значок, выданный Основателем Cadenta Studio") : L""; }
static Bitmap* bdBmp(int kind, int px) {  // наименьший размер не меньше нужного (уменьшаем качественно)
    static Bitmap* cacheAll[16][16] = {};
    if (kind < 0 || kind >= BD_N || kind >= 16) return nullptr;
    Bitmap** cache = cacheAll[kind];
    int i = 0;
    while (i < 15 && BD_SIZES[i] < px) ++i;
    if (!cache[i]) {
        HRSRC r = FindResourceW(g_inst, MAKEINTRESOURCEW(BD_DEF[kind].res + i), (LPCWSTR)RT_RCDATA);
        HGLOBAL gl = r ? LoadResource(g_inst, r) : nullptr;
        if (!gl) return nullptr;
        IStream* st = SHCreateMemStream((const BYTE*)LockResource(gl), SizeofResource(g_inst, r));
        if (!st) return nullptr;
        Bitmap* b = Bitmap::FromStream(st);
        st->Release();
        if (!b || b->GetLastStatus() != Ok) { delete b; return nullptr; }
        cache[i] = new Bitmap(b->GetWidth(), b->GetHeight(), PixelFormat32bppPARGB);
        { Graphics g(cache[i]); g.DrawImage(b, 0, 0, (INT)b->GetWidth(), (INT)b->GetHeight()); }
        delete b;
    }
    return cache[i];
}
// мягкая тень под значком (12.12, профиль и мини-профиль на баннере): тёмный круг чуть шире значка, края размыты
// тень значка: небольшая мягкая тень снизу (значок «стоит» на поверхности); на баннере добавляется лёгкий ореол, чтобы значок отделялся от картинки
static void bdSoftEllipse(Graphics& g, REAL cx, REAL cy, REAL rx, REAL ry, BYTE a) {
    GraphicsPath p; p.AddEllipse(cx - rx, cy - ry, rx * 2, ry * 2);
    PathGradientBrush b(&p);
    b.SetCenterColor(Color(a, 0, 0, 0));
    Color edge(0, 0, 0, 0); INT n = 1;
    b.SetSurroundColors(&edge, &n);
    REAL fac[3] = {0.0f, 0.6f, 1.0f}, pos[3] = {0.0f, 0.45f, 1.0f};
    b.SetBlend(fac, pos, 3);
    g.FillPath(&b, &p);
}
static void bdShadow(Graphics& g, const RectF& r, bool onBanner = false) {
    REAL cx = r.X + r.Width / 2;
    if (onBanner) bdSoftEllipse(g, cx, r.Y + r.Height * 0.52f, r.Width * 0.6f, r.Height * 0.6f, 70);
    bdSoftEllipse(g, cx, r.GetBottom() - r.Height * 0.04f, r.Width * 0.42f, r.Height * 0.12f, 120);
}
// редкий/уникальный значок - под него идёт переливающееся кольцо (фирменный перелив)
static bool bdRare(const std::wstring& k) {
    return k == L"wprism" || k == L"dev" || k == L"creator";
}
static void bdDraw(Graphics& g, const std::wstring& k, const RectF& r, BYTE alpha = 255) {
    if (!bdKnown(k)) return;
    Bitmap* b = bdBmp(bdIdx(k), (int)(r.Width + 0.5f));
    if (!b) return;
    InterpolationMode im = g.GetInterpolationMode();
    g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
    if (alpha >= 255) g.DrawImage(b, r);
    else {
        ColorMatrix cm = {{{1, 0, 0, 0, 0}, {0, 1, 0, 0, 0}, {0, 0, 1, 0, 0}, {0, 0, 0, alpha / 255.0f, 0}, {0, 0, 0, 0, 1}}};
        ImageAttributes ia; ia.SetColorMatrix(&cm);
        g.DrawImage(b, r, 0, 0, (REAL)b->GetWidth(), (REAL)b->GetHeight(), UnitPixel, &ia);
    }
    g.SetInterpolationMode(im);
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
        r.bd = x[L"bd"].str();
        r.fm = x[L"fm"].str();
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

// ---- группы (docs/GROUPS.md): состояние с сервера, разбирается в accHeartbeat; окна - friends/group.inc
enum { WM_GRP_UPDATE = WM_APP + 42, WM_GRP_RESULT = WM_APP + 43 };
struct GMem : FrRow { int rd = 0, ld = 0, me = 0; };
struct GMsg { long long id = 0; double at = 0; std::wstring from, nick, txt; int sys = 0; long long reply = 0; std::vector<std::pair<std::wstring, std::vector<std::wstring>>> react; };
struct GInv { std::wstring gid, name, from, fromId; int n = 0; double exp = 0, sexp = 0; std::vector<GMsg> pv; };
struct GState {
    bool in = false;
    std::wstring id, name, lead, me, code;
    int inv = 0, chat = 1, ready = 0, max = 0, cd = 10;
    double cdAt = 0, viewAt = 0, rc = 0, skew = 0;  // skew = время сервера - мое (мс)
    int view = 0;
    std::vector<GMem> mem;
    std::vector<std::wstring> pinv;  // кому из группы уже отправлено приглашение (ждёт ответа)
};
static GState g_grp;                       // под accLock
static std::vector<GMsg> g_grpMsgs;        // чат (под accLock)
static long long g_grpTmp = 0;               // свои сообщения до ответа сервера: отрицательные номера
static int g_grpRdPend = -1;                 // своё «Готов» нажато, сервер ещё не подтвердил (0/1, -1 - нет)
static ULONGLONG g_grpRdPendAt = 0;
static double g_grpReactAt = 0;            // время сервера в прошлом ответе группы: сервер пришлет сообщения с новыми реакциями (gr)
static long long g_grpLastMsg = 0;          // id последнего полученного сообщения (для gm в сигнале)
static std::vector<GInv> g_grpInv;          // приглашения мне
static std::vector<std::wstring> g_grpNotes;  // уведомления (отклонил, расформирована...) - забирает окно группы
static struct { int all = 0; std::vector<std::wstring> ids, allow; } g_gno;  // мои запреты приглашать
static volatile LONG g_grpIn = 0;           // состою в группе - сигнал раз в секунду
static int g_grpUnread = 0;                 // непрочитанные сообщения (окно группы закрыто/не в фокусе)
static double jnum(const JV& v) { return v.t == 2 || v.t == 1 ? v.n : 0; }
static GMsg grpMsgOf(const JV& x) {
    GMsg m;
    m.id = (long long)jnum(x[L"id"]); m.at = jnum(x[L"at"]); m.from = x[L"from"].str(); m.nick = x[L"nick"].str(); m.txt = x[L"txt"].str();
    m.sys = x[L"sys"].num(); if (m.sys) m.txt = srvT(m.txt); m.reply = (long long)jnum(x[L"reply"]);
    const JV& r = x[L"react"];
    if (r.t == 5) for (auto& p : r.o) { std::vector<std::wstring> who; for (auto& w : p.second.a) who.push_back(w.str()); if (!who.empty()) m.react.push_back({p.first, who}); }
    return m;
}
// вызывается из accHeartbeat под accLock; возвращает true, если что-то поменялось для окон
static int g_grpVer = -1;                 // версия группы с сервера: не изменилась - участников сервер не присылает (gv)
static ULONGLONG g_grpFullAt = 0;         // последний полный сигнал (участники, приглашения, запреты) - раз в 30 с
static volatile bool g_grpForceFull = true;  // после своего действия с группой - следующий сигнал полный
static bool dmChatActive();  // dm.inc: окно личного чата перед глазами
static volatile bool g_frAnySame = false;    // кто-то из друзей в одном рейде со мной - сигнал раз в секунду (ХП/броня)
static volatile ULONGLONG g_grpFastUntil = 0;  // до этого момента в группе сигнал раз в секунду (отсчет, проверка готовности, переписка, свои действия)
static bool grpParse(const JV& j, std::vector<std::wstring>& notesOut, int& newMsgs) {
    newMsgs = 0;
    const JV& n = j[L"gnote"];
    for (auto& x : n.a) notesOut.push_back(srvT(x.str()));
    // приглашения приходят только в полном ответе (раз в 30 с и после своих действий); в облегченном поля нет - оставляем прежние
    if (j[L"ginv"].t == 4) g_grpInv.clear();
    else if (!g_grpInv.empty()) {  // истекшие убираем сами
        ULONGLONG t = GetTickCount64();
        g_grpInv.erase(std::remove_if(g_grpInv.begin(), g_grpInv.end(), [t](const GInv& v) { return v.exp < (double)t; }), g_grpInv.end());
    }
    for (auto& x : j[L"ginv"].a) {
        GInv v; v.gid = x[L"gid"].str(); v.name = x[L"name"].str(); v.from = x[L"from"].str(); v.fromId = x[L"fromId"].str(); v.n = x[L"n"].num();
        double now = jnum(x[L"now"]); v.sexp = jnum(x[L"exp"]); v.exp = jnum(x[L"exp"]) - now;  // сколько мс осталось
        v.exp = (double)GetTickCount64() + v.exp;
        for (auto& m : x[L"pv"].a) { GMsg g; g.nick = m[L"nick"].str(); g.txt = m[L"txt"].str(); g.sys = m[L"sys"].num(); if (g.sys) g.txt = srvT(g.txt); v.pv.push_back(g); }
        g_grpInv.push_back(v);
    }
    const JV& no = j[L"gno"];
    if (no.t == 5) { g_gno.all = no[L"all"].num(); g_gno.ids.clear(); g_gno.allow.clear(); for (auto& x : no[L"ids"].a) g_gno.ids.push_back(x.str()); for (auto& x : no[L"allow"].a) g_gno.allow.push_back(x.str()); }
    const JV& g = j[L"grp"];
    if (g.t != 5) {
        if (g_grp.in) { g_grp = GState(); g_grpMsgs.clear(); g_grpLastMsg = 0; g_grpUnread = 0; g_grpVer = -1; }
        InterlockedExchange(&g_grpIn, 0);
        return true;
    }
    std::wstring gid = g[L"id"].str();
    if (gid != g_grp.id) { g_grpMsgs.clear(); g_grpLastMsg = 0; g_grpUnread = 0; g_grp.mem.clear(); }
    g_grpVer = g[L"ver"].num();
    g_grp.in = true; g_grp.id = gid; g_grp.name = g[L"name"].str(); g_grp.lead = g[L"lead"].str(); g_grp.me = g[L"me"].str(); g_grp.code = g[L"code"].str();
    if (g[L"pinv"].t == 4) { g_grp.pinv.clear(); for (auto& x : g[L"pinv"].a) g_grp.pinv.push_back(x.str()); }
    g_grp.inv = g[L"inv"].num(); g_grp.chat = g[L"chat"].num(); g_grp.ready = g[L"ready"].num(); g_grp.max = g[L"max"].num(); if (GetTickCount64() - g_cdPendAt > 2500) g_grp.cd = g[L"cd"].num();
    {
        double va = jnum(g[L"viewAt"]);
        if (va != g_grp.viewAt && va > 0) logLine(L"группа: сервер - экран %ls в %.0f (лидер %ls)", g[L"view"].num() ? L"отсчёт" : L"таймер", va, g[L"lead"].str() == g[L"me"].str() ? L"я" : L"не я");
    }
    g_grp.cdAt = jnum(g[L"cdAt"]); g_grp.viewAt = jnum(g[L"viewAt"]); g_grp.view = g[L"view"].num(); g_grp.rc = jnum(g[L"rc"]);
    SYSTEMTIME st; GetSystemTime(&st); FILETIME ft; SystemTimeToFileTime(&st, &ft);
    double mine = (double)((((ULONGLONG)ft.dwHighDateTime << 32) | ft.dwLowDateTime) / 10000ULL - 11644473600000ULL);
    g_grp.skew = jnum(g[L"now"]) - mine;
    g_grpReactAt = jnum(g[L"now"]) - 1500;  // с запасом: реакция, поставленная во время ответа, не потеряется
    std::vector<FrRow> rows;
    if (g[L"mem"].t == 4) {  // участников нет в ответе - группа не менялась, оставляем прежних
    parseRows(g[L"mem"], rows);
    g_grp.mem.clear();
    size_t k = 0;
    for (auto& x : g[L"mem"].a) {
        if (k >= rows.size()) break;
        if (x[L"id"].str() != rows[k].id) continue;
        GMem m; static_cast<FrRow&>(m) = rows[k++];
        m.rd = x[L"rd"].num(); m.ld = x[L"ld"].num(); m.me = x[L"me"].num();
        if (m.me && g_grpRdPend >= 0) {  // своё нажатие «Готов» ещё не дошло до этого ответа - показываем нажатое
            // подтверждено (сервер показал то, что нажали) или вышел предел попыток (15 с) - перестаём дожимать
            if (m.rd == g_grpRdPend || GetTickCount64() - g_grpRdPendAt > 15000) g_grpRdPend = -1;
            else m.rd = g_grpRdPend;
        }
        g_grp.mem.push_back(m);
    }
    }
    for (auto& x : g[L"msgs"].a) {
        GMsg m = grpMsgOf(x);
        bool dup = false;
        for (auto& o : g_grpMsgs) if (o.id == m.id) { o = m; dup = true; break; }  // реакции обновились
        if (!dup && !m.sys && m.from == g_grp.me)  // своё сообщение пришло с сервера - убрать его временную копию
            for (size_t i = 0; i < g_grpMsgs.size(); ++i) if (g_grpMsgs[i].id < 0 && g_grpMsgs[i].txt == m.txt) { g_grpMsgs.erase(g_grpMsgs.begin() + i); break; }
        if (!dup) { g_grpMsgs.push_back(m); if (!m.sys && m.from != g_grp.me) ++newMsgs; }
        if (m.id > g_grpLastMsg) g_grpLastMsg = m.id;
    }
    if (g_grpMsgs.size() > 200) g_grpMsgs.erase(g_grpMsgs.begin(), g_grpMsgs.end() - 200);
    {   // что-то происходит - чаще: идет/скоро отсчет, переключение экрана, проверка готовности, новые сообщения
        double sn = mine + g_grp.skew;
        ULONGLONG t = GetTickCount64();
        if (g_grp.cdAt > sn - 15000 || g_grp.viewAt > sn - 2000 || g_grp.rc > sn) g_grpFastUntil = max((ULONGLONG)g_grpFastUntil, t + 5000);
        if (newMsgs > 0) g_grpFastUntil = max((ULONGLONG)g_grpFastUntil, t + 20000);
    }
    InterlockedExchange(&g_grpIn, 1);
    return true;
}
// ---------- чат с друзьями ----------
struct DReact { std::wstring e; int n = 0; bool mine = false; };  // реакция: смайлик, сколько, моя ли
struct DMsg { long long id = 0; double at = 0; bool me = false; std::wstring txt; int k = 0; std::wstring gn; int g = 0;  // k = 1 - приглашение в группу
    std::vector<DReact> rc;        // реакции
    bool ed = false;               // отредактировано
    long long rt = 0;              // время последнего изменения (для досыла)
    long long rp = 0;              // id сообщения, на которое это ответ
    bool rpm = false;              // цитируемое - моё
    std::wstring rpt;              // текст цитаты
    bool rpd = false;              // цитируемое удалено
    bool del = false; };           // тумбстон удаления (приходит в сигнале, в списке не держится)
struct DUnread { int n = 0, inv = 0; long long l = 0; std::wstring t; };  // l, t - последнее непрочитанное (для уведомления)
// g_dnd («Не беспокоить», config.ini [friends] dnd) - в ui/nsound.inc
static std::map<std::wstring, DUnread> g_dmU;  // непрочитанное по другу (id)
static std::wstring g_dmPeer;                   // открытый чат
static std::vector<DMsg> g_dmMsgs;
static std::vector<long long> g_dmDelInc;        // id удалённых у собеседника - запустить анимацию распыления (UI-поток в dmOnUpdate)
static long long g_dmLast = 0;                  // последнее полученное сообщение открытого чата
static long long g_dmRt = 0;                    // наибольшее rt (реакции/правки/удаления) - шлём как drt, чтобы досылать изменения
static std::vector<long long> g_dmPins;         // закреплённые сообщения открытого чата, новые сверху (как в Telegram)
static int g_dmPinIdx = 0;                       // какой закреп сейчас показан в плашке
static void dmPinsSet(std::vector<long long> v) {  // вызывать под accLock; сбрасывает индекс, если список сменился
    if (v != g_dmPins) { g_dmPins = std::move(v); if (g_dmPinIdx >= (int)g_dmPins.size()) g_dmPinIdx = 0; }
}
static long long dmPinTop() { return g_dmPins.empty() ? 0 : g_dmPins[min((int)g_dmPins.size() - 1, max(0, g_dmPinIdx))]; }  // показываемый закреп
static long long g_dmReadId = 0;                // до какого моего сообщения друг прочитал (две галочки)
static volatile ULONGLONG g_dmFastUntil = 0;     // чат открыт и в фокусе - сигнал раз в секунду
static void dmParseMsgs(const JV& a, std::vector<DMsg>& out) {
    if (a.t != 4) return;
    for (auto& v : a.a) {
        DMsg m;
        m.id = (long long)v[L"id"].n; m.at = v[L"at"].n; m.me = v[L"me"].num() != 0; m.txt = v[L"txt"].str();
        m.k = (int)v[L"k"].num(); m.gn = v[L"gn"].str(); m.g = (int)v[L"g"].num();
        m.rt = (long long)v[L"rt"].num(); if (m.rt > g_dmRt) g_dmRt = m.rt;
        m.ed = v[L"ed"].num() != 0; m.del = v[L"del"].num() != 0;
        m.rp = (long long)v[L"rp"].num(); m.rpm = v[L"rpm"].num() != 0; m.rpt = v[L"rpt"].str(); m.rpd = v[L"rpd"].num() != 0;
        if (v[L"rc"].t == 4) for (auto& rv : v[L"rc"].a) m.rc.push_back({ rv[L"e"].str(), (int)rv[L"n"].num(), rv[L"mine"].num() != 0 });
        if (m.id > 0) out.push_back(m);
    }
}
// вызывать под accLock
static int dmParseHb(const JV& j) {
    int newMsgs = 0;
    if (j[L"dmu"].t == 4) {
        g_dmU.clear();
        LONG n = 0, inv = 0;
        for (auto& v : j[L"dmu"].a) {
            DUnread u; u.n = (int)v[L"n"].num(); u.inv = (int)v[L"i"].num(); u.l = (long long)v[L"l"].num(); u.t = v[L"t"].str();
            std::wstring p = v[L"p"].str();
            // открытый чат: непрочитанное держим, если чат не перед глазами (свёрнут, под другим окном) - тогда будет
            // уведомление (15.12: раньше открытый чат отбрасывался всегда, и уведомления не было)
            if (p.empty() || (p == g_dmPeer && dmChatActive())) continue;
            g_dmU[p] = u; n += u.n; inv += u.inv;
        }
        InterlockedExchange(&g_dmTotal, n); InterlockedExchange(&g_dmInv, inv);
    }
    if (j[L"drd"].t == 5 && j[L"drd"][L"p"].str() == g_dmPeer && !g_dmPeer.empty()) {
        long long rd = (long long)j[L"drd"][L"rd"].num();
        if (rd > g_dmReadId) g_dmReadId = rd;
    }
    if (j[L"dm"].t == 5 && j[L"dm"][L"p"].str() == g_dmPeer && !g_dmPeer.empty()) {
        std::vector<DMsg> nm;
        dmParseMsgs(j[L"dm"][L"msgs"], nm);
        for (auto& m : nm) {
            if (m.del) {  // удалено (у всех или у меня) - распылить, как у автора; само сообщение уберёт анимация
                bool present = false;
                for (auto& o : g_dmMsgs) if (o.id == m.id) { present = true; break; }
                if (present) g_dmDelInc.push_back(m.id);  // анимацию запустит dmOnUpdate (UI-поток)
                for (size_t i = 0; i < g_dmPins.size(); ++i) if (g_dmPins[i] == m.id) { g_dmPins.erase(g_dmPins.begin() + i); break; }
                if (g_dmPinIdx >= (int)g_dmPins.size()) g_dmPinIdx = 0;
                continue;
            }
            bool have = false;
            for (auto& o : g_dmMsgs) if (o.id == m.id) { o = m; have = true; break; }
            if (!have) { g_dmMsgs.push_back(m); if (!m.me) ++newMsgs; }
            if (m.id > g_dmLast) g_dmLast = m.id;
        }
    }
    if (j[L"dpin"].t == 5 && j[L"dpin"][L"p"].str() == g_dmPeer && !g_dmPeer.empty()) {
        const JV& md = j[L"dpin"][L"mids"];
        std::vector<long long> v;
        if (md.t == 4) { for (auto& x : md.a) { long long id = (long long)x.num(); if (id) v.push_back(id); } }  // список закрепов (новые сверху)
        else { long long m = (long long)j[L"dpin"][L"mid"].num(); if (m) v.push_back(m); }  // старый формат - один
        dmPinsSet(std::move(v));
    }
    return newMsgs;
}
static ULONGLONG g_hbPauseUntil = 0;  // пауза сигнала после ошибок сервера
static void accHeartbeat0();
// Данные со звонка (14.12): сервер сразу после действия в группе присылает состояние группы в том же виде, что и сигнал
// ({"grp":{...}}). Показываем сразу, без отдельного запроса. {"gx":1} - группа для меня изменилась целиком
// (исключили, расформировали): забрать полный сигнал. arm - лидер нажал «Старт»: подтвердить получение, сервер
// назначит общий старт, когда подтвердят все.
static double g_cdAckAt = 0;
static void bellApply(const std::string& s) {
    JV j;
    if (!jParseUtf8(s, j)) return;
    if (j[L"gx"].t) { g_grpForceFull = true; hbKick(); return; }
    const JV& g = j[L"grp"];
    if (g.t != 5) return;
    std::vector<std::wstring> notes;
    int gNew = 0;
    double cdAt; bool arm;
    accLock();
    grpParse(j, notes, gNew);
    cdAt = g_grp.cdAt; arm = g[L"arm"].num() != 0;
    accUnlock();
    if (g_hwnd) PostMessageW(g_hwnd, WM_GRP_UPDATE, (WPARAM)gNew, 0);
    if (arm && cdAt != g_cdAckAt) {
        g_cdAckAt = cdAt;
        accPush([]() { std::string r; apiCall(L"POST", L"/a/grp", "{\"a\":\"cdack\"}", &r); });
    }
}
// сигнал только один за раз (14.12): его зовут и поток сигнала, и поток действий; второй ждёт первого, ответы не путаются местами
static CRITICAL_SECTION g_hbCs;
static INIT_ONCE g_hbOnce = INIT_ONCE_STATIC_INIT;
static BOOL CALLBACK hbInitOnce(PINIT_ONCE, PVOID, PVOID*) { InitializeCriticalSection(&g_hbCs); return TRUE; }
static void accHeartbeat() {
    InitOnceExecuteOnce(&g_hbOnce, hbInitOnce, nullptr, nullptr);
    EnterCriticalSection(&g_hbCs);
    accHeartbeat0();
    LeaveCriticalSection(&g_hbCs);
}
static void accHeartbeat0() {
    if (!accLoggedIn()) return;
    std::string body = std::string("{\"game\":") + (g_gameOn ? "1" : "0") + ",\"idle\":" + (g_idle ? "1" : "0") + ",\"loc\":" + (!g_gameOn ? "0" : g_inMenu ? "1" : g_raidHash[0] ? (g_polygon ? "3" : "2") : "0") +
                       ",\"down\":" + (g_downed && g_gameOn && !g_inMenu ? "1" : "0") +
                       (g_gameOn && g_raidHash[0] && g_hp >= 0 ? ",\"hp\":" + std::to_string((long)g_hp) + ",\"ar\":" + std::to_string((long)g_arF) + ",\"an\":" + std::to_string((long)g_arN) : std::string()) + ",\"raid\":\"" + (g_inMenu ? "" : g_raidHash) +
                       "\",\"raid2\":\"" + (g_inMenu ? "" : g_raidHash2) + (g_raidPrev[0] && !g_inMenu ? std::string("\",\"rprev\":\"") + g_raidPrev : std::string()) +
                       "\",\"v\":\"" + u8(APP_VERSION + 1) + "\",\"b\":" + std::to_string(APP_BUILD) + ",\"gm\":" + std::to_string(g_grpLastMsg) + (g_dnd ? ",\"dnd\":1" : "") + ",\"gr\":" + std::to_string((long long)g_grpReactAt);
    {   // облегченный сигнал: ig - я в группе, gv - известная версия группы, gf - полный ответ (раз в 30 с и после своих действий)
        ULONGLONG t = GetTickCount64();
        bool full = g_grpForceFull || t - g_grpFullAt > 30000;
        if (full) { g_grpForceFull = false; g_grpFullAt = t; }
        body += std::string(",\"ig\":") + (g_grpIn ? "1" : "0") + ",\"gf\":" + (full ? "1" : "0") + ",\"gv\":" + std::to_string(g_grpVer);
        std::wstring dp; long long dl, drt;
        accLock(); dp = g_dmPeer; dl = g_dmLast; drt = g_dmRt; accUnlock();
        body += ",\"dmv\":1";  // чат с друзьями: непрочитанное и новые сообщения открытого чата
        // dpa: чат перед глазами (на переднем плане или закреплён поверх). Свёрнут или под другим окном - сервер не помечает
        // прочитанным, приходит уведомление (15.12). drt - досыл изменений (реакции/правки/удаления)
        if (!dp.empty()) body += ",\"dp\":\"" + u8(dp) + "\",\"dl\":" + std::to_string(dl) + ",\"drt\":" + std::to_string(drt) + ",\"dpa\":" + (dmChatActive() ? "1" : "0");
        body += "}";
    }
    std::string r;
    int code = apiCall(L"POST", L"/a/hb", body, &r);
    g_accOffline = code == 0;
    // сервер не отвечает или отвечает ошибкой (лимит, сбой): не долбить его тем же темпом - пауза 5, 15, затем 60 с (12.12)
    {
        static int fails = 0;
        if (code == 0 || code == 429 || code >= 500) {
            ++fails;
            if (code == 0) httpDropCons();  // нет ответа (обрыв связи) - сбросить протухшие соединения, следующий сигнал поднимет свежее
            g_hbPauseUntil = GetTickCount64() + (fails <= 1 ? 2000 : fails == 2 ? 5000 : 10000);  // 14.12: было 5, 15, 60 с - выход участника видели через минуту
            if (fails == 3) logLine(L"сервер: ошибка %d (Windows %ld), сигнал раз в 10 с, пока не ответит", code, code ? 0L : (long)g_apiErr);
            else if (code == 0) logLine(L"сервер: нет ответа, ошибка Windows %ld", (long)g_apiErr);
        } else { if (fails >= 3) logLine(L"сервер снова отвечает"); fails = 0; g_hbPauseUntil = 0; }
    }
    if (!accCheckAuth(code) || code != 200) return;
    JV j;
    if (!jParseUtf8(r, j)) return;
    accLock();
    std::wstring nick = j[L"nick"].str();
    if (!nick.empty()) g_accNick = nick;
    if (j[L"av"].t == 3) g_accAvatar = j[L"av"].str();
    g_accSteamSt = j[L"ss"].num();
    if (j[L"bd"].t == 3) g_accBd = j[L"bd"].str();
    if (j[L"fmv"].t) g_fmVer = max(1, (int)j[L"fmv"].num());
    if (j[L"fm"].t == 3) g_accFm = j[L"fm"].str();
    InterlockedExchange(&g_mapShots, j[L"msh"].num() == 1 ? 1 : 0);
    InterlockedExchange(&g_codeShotsOff, j[L"osh"].t && j[L"osh"].num() == 0 ? 1 : 0);
    InterlockedExchange(&g_hpShotsOff, j[L"hsh"].t && j[L"hsh"].num() == 0 ? 1 : 0);
    bool awAny = false;
    for (auto& x : j[L"aw"].a) {  // награды: выдали или забрали значок, открылись баннеры
        AwNote a; a.kind = x[L"k"].str(); a.code = x[L"c"].str();
        for (auto& b : x[L"bn"].a) a.bn.push_back(b[L"k"].str());
        for (auto& b : x[L"its"].a) a.its.push_back({b[L"t"].str(), b[L"k"].str(), b[L"n"].str()});
        g_awQ.push_back(a);
        awAny = true;
    }
    if (j[L"nn"].t) {  // лента уведомлений: число непрочитанных
        LONG v = (LONG)j[L"nn"].num(), old = InterlockedExchange(&g_nn, v);
        if (v > old) g_nnRingAt = GetTickCount64();
        if (v != old && !awAny && g_hwnd) PostMessageW(g_hwnd, WM_AWARD, 1, 0);
    }
    if (awAny && g_hwnd) PostMessageW(g_hwnd, WM_AWARD, 0, 0);
    parseRows(j[L"friends"], g_fr);
    { bool any = false; for (auto& f : g_fr) if (f.same) any = true; for (auto& m : g_grp.mem) if (m.same && !m.me) any = true;
      static ULONGLONG anyAt = 0; if (any) anyAt = GetTickCount64();
      g_frAnySame = any || (anyAt && GetTickCount64() - anyAt < 60000); }  // ещё минуту раз в секунду: вернётся в рейд - увидим сразу (15.12)  // и участник группы не из друзей
    parseRows(j[L"inc"], g_frIn);
    parseRows(j[L"out"], g_frOut);
    std::vector<std::wstring> gNotes;
    int gNew = 0;
    grpParse(j, gNotes, gNew);
    LONG dmWas = g_dmTotal + g_dmInv;
    int dmNew = dmParseHb(j);
    bool dmMore = g_dmTotal + g_dmInv > dmWas;
    for (auto& n : gNotes) g_grpNotes.push_back(n);
    LONG nIn = (LONG)g_frIn.size();
    std::wstring who = nIn ? g_frIn.back().nick : L"";
    accUnlock();
    g_accLastHb = GetTickCount64();
    if (g_hwnd) PostMessageW(g_hwnd, WM_GRP_UPDATE, (WPARAM)gNew, (LPARAM)dmNew);  // окна групп и чата: перерисовать, приглашения, уведомления
    // уведомления: число на кнопке друзей; новое (после первого сигнала) - пульсация и сообщение в трее
    static bool first = true;
    static LONG was = 0;  // заявки в прошлый раз (на кнопке - заявки + непрочитанное в группе)
    InterlockedExchange(&g_notifN, nIn + g_grpUnread + g_dmTotal);
    if (dmMore && !first) g_notifT0 = GetTickCount64();  // новое сообщение от друга - кольца на кнопке друзей
    bool more = nIn > was;
    was = nIn;
    if (more && !first) {
        g_notifT0 = GetTickCount64();
        static wchar_t nb[80];
        wcsncpy(nb, who.c_str(), 79); nb[79] = 0;
        if (g_hwnd) PostMessageW(g_hwnd, WM_FR_NOTIFY, (WPARAM)nIn, (LPARAM)nb);
    }
    first = false;
    // блокировка: сервер присылает ее в сигнале аккаунта - окно блокировки сразу, а не через 5 минут
    if (r.find("\"ban\":{") != std::string::npos) {
        LONG wasFull = g_banFull;
        banParse(r);
        if (g_banFull && !wasFull && g_hwnd) PostMessageW(g_hwnd, WM_BANNED, 1, 0);
    }
    // вышла новая версия: сервер сообщает в сигнале (без задержки кэша GitHub) - уведомление вне рейда
    JV uj;
    static wchar_t sv[32], su[1024], ss[72];
    if (r.find("\"upd\":{") != std::string::npos && jParseUtf8(r, uj)) {
        std::wstring v = uj[L"upd"][L"v"].str(), u = uj[L"upd"][L"url"].str(), sh = uj[L"upd"][L"sha256"].str();
        int bld = (int)uj[L"upd"][L"build"].num(), tst = (int)uj[L"upd"][L"test"].num();
        bool host = u.rfind(L"https://raw.githubusercontent.com/horr1zzon/", 0) == 0 || u.rfind(L"https://github.com/horr1zzon/", 0) == 0 || u.rfind(L"https://lockstep.cadentastudio.com/", 0) == 0;
        if (!v.empty() && host && u.size() < 1000 && verKey(v.c_str(), bld) > verKey(APP_VERSION, APP_BUILD) && g_hwnd) {
            wcsncpy(sv, v.c_str(), 31); sv[31] = 0;
            wcsncpy(su, u.c_str(), 1023); su[1023] = 0;
            wcsncpy(ss, sh.size() == 64 ? sh.c_str() : L"", 71); ss[71] = 0;
            g_updHbBuild = bld; g_updHbTest = tst == 1; wcscpy(g_updHbSha, ss);
            PostMessageW(g_hwnd, WM_UPD_HB, (WPARAM)sv, (LPARAM)su);
        }
    } else if (g_updTest && g_hwnd && r.find("\"nick\"") != std::string::npos) {
        PostMessageW(g_hwnd, WM_UPD_HB, 0, 0);  // тестовую версию больше не предлагают (убрали из тестеров) - снять «Доступна»
    }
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
           (u.find(L".steamstatic.com/") != std::wstring::npos || u.find(L"steamcdn-a.akamaihd.net/") != std::wstring::npos ||
            u.compare(0, 42, L"https://api.cadentastudio.com/lockstep/bn/") == 0 ||   // баннеры профиля
            u.compare(0, 42, L"https://api.cadentastudio.com/lockstep/fr/") == 0);   // рамки аватара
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
    std::wstring fp = path;
    if (uc.dwExtraInfoLength) fp += std::wstring(uc.lpszExtraInfo, uc.dwExtraInfoLength);
    HINTERNET con = httpCon(host, uc.nPort);
    if (!con) return false;
    bool sendFailed = false;
    int code = 0;
    for (int attempt = 0; attempt < 2; ++attempt) {
        out.clear();
        code = httpDo(con, L"GET", fp.c_str(), true, L"", nullptr, &out, 1024 * 1024, sendFailed);
        if (code || !sendFailed) break;
    }
    if (code != 200 || out.size() > 1024 * 1024) { out.clear(); return false; }
    return !out.empty();
}
static bool avIsBanner(const std::wstring& u) { return u.find(L"/lockstep/bn/") != std::wstring::npos; }
// уменьшенные баннеры (12.12): тот же файл, но в памяти меньше - выбор баннера 480, мини-профиль 640 по ширине (полный 1920 - 4,9 МБ)
static std::wstring bnThumb(const std::wstring& u, int kind) { return u.empty() ? u : u + (kind == 2 ? L"&th=2" : L"&th=3"); }
static bool avIsFrame(const std::wstring& u) { return u.find(L"/lockstep/fr/") != std::wstring::npos; }  // рамка аватара: 384x384 с прозрачностью
static int avBigKind(const std::wstring& u) { return avIsFrame(u) ? 4 : !avIsBanner(u) ? 0 : u.find(L"&th=2") != std::wstring::npos ? 2 : u.find(L"&th=3") != std::wstring::npos ? 3 : 1; }
static std::wstring avBase(const std::wstring& u) { size_t p = u.find(L"&th="); return p == std::wstring::npos ? u : u.substr(0, p); }
static Bitmap* avDecode(const std::string& data, int big = 0) {
    IStream* s = SHCreateMemStream((const BYTE*)data.data(), (UINT)data.size());
    if (!s) return nullptr;
    Bitmap* out = nullptr;
    {
        Bitmap src(s);
        if (src.GetLastStatus() == Ok && src.GetWidth() > 0) {
            int w = 64, h = 64;
            if (big) { w = (int)min(big == 2 ? 480u : big == 3 ? 640u : big == 4 ? 384u : 1920u, src.GetWidth()); h = (int)((double)src.GetHeight() * w / src.GetWidth()); }
            out = new Bitmap(w, h, PixelFormat32bppPARGB);
            Graphics g(out);
            g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
            g.SetPixelOffsetMode(PixelOffsetModeHalf);
            g.DrawImage(&src, Rect(0, 0, w, h));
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
// большие картинки (баннеры) в памяти не копятся (12.12): держим не больше 6, давно не показанные уходят.
// Удаляются не сразу, а через 15 с - картинку в этот момент может рисовать окно
static std::map<std::wstring, ULONGLONG> g_avUsed;
static std::vector<std::pair<ULONGLONG, Bitmap*>> g_avGrave;
static void avTrimBanners() {  // под accLock
    ULONGLONG now = GetTickCount64();
    for (auto it = g_avGrave.begin(); it != g_avGrave.end();) {
        if (now - it->first > 15000) { delete it->second; it = g_avGrave.erase(it); } else ++it;
    }
    std::vector<std::pair<ULONGLONG, std::wstring>> bn;
    for (auto& kv : g_av) if (kv.second && avIsBanner(kv.first)) { auto u = g_avUsed.find(kv.first); bn.push_back({u == g_avUsed.end() ? 0 : u->second, kv.first}); }
    if (bn.size() <= 6) return;
    std::sort(bn.begin(), bn.end());
    for (size_t i = 0; i + 6 < bn.size(); ++i) {
        if (now - bn[i].first < 60000) continue;  // недавно показывали - оставляем
        auto it = g_av.find(bn[i].second);
        g_avGrave.push_back({now, it->second});
        g_av.erase(it);
        g_avUsed.erase(bn[i].second);
    }
}
// поток аккаунта: догрузить недостающие аватарки
// загрузка картинок может идти из двух потоков (общая очередь и очередь мини-профиля) - по одному за раз
static CRITICAL_SECTION g_avFetchCs;
static volatile LONG g_avFetchCsOn = 0;
static void avFetchMissing0();
static void avFetchMissing() {
    if (!g_avFetchCsOn) { avFetchMissing0(); return; }
    EnterCriticalSection(&g_avFetchCs);
    avFetchMissing0();
    LeaveCriticalSection(&g_avFetchCs);
}
// очередь мини-профиля (12.12): свой поток, чтобы данные и баннер при наведении не ждали сигнала и остальных запросов
static CRITICAL_SECTION g_miCs;
static HANDLE g_miEvt = nullptr;
static std::deque<std::function<void()>> g_miJobs;
static DWORD WINAPI miThread(LPVOID) {
    for (;;) {
        WaitForSingleObject(g_miEvt, INFINITE);
        for (;;) {
            std::function<void()> f;
            EnterCriticalSection(&g_miCs);
            if (!g_miJobs.empty()) { f = std::move(g_miJobs.front()); g_miJobs.pop_front(); }
            LeaveCriticalSection(&g_miCs);
            if (!f) break;
            f();
        }
    }
}
static void miPush(std::function<void()> f, bool front) {  // front - наведение мышью: вперёд очереди предзагрузки
    static bool init = false;
    if (!init) {  // только из потока окна
        init = true;
        InitializeCriticalSection(&g_avFetchCs);
        InterlockedExchange(&g_avFetchCsOn, 1);
        InitializeCriticalSection(&g_miCs);
        g_miEvt = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        CloseHandle(CreateThread(nullptr, 0, miThread, nullptr, 0, nullptr));
    }
    EnterCriticalSection(&g_miCs);
    if (front) g_miJobs.push_front(std::move(f));
    else if (g_miJobs.size() < 40) g_miJobs.push_back(std::move(f));
    LeaveCriticalSection(&g_miCs);
    SetEvent(g_miEvt);
}
static void avFetchMissing0() {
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
    need(fmUrlOf(g_accFm));
    for (auto* v : {&g_fr, &g_frIn, &g_frOut, &g_frSug})
        for (auto& r : *v) { need(r.av); need(fmUrlOf(r.fm)); }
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
        avPath(avBase(u), p);  // уменьшенный баннер - из того же файла
        std::string data;
        if (FILE* f = _wfopen(p, L"rb")) {  // уже скачивали
            char buf[8192];
            size_t n;
            while ((n = fread(buf, 1, sizeof(buf), f)) > 0) data.append(buf, n);
            fclose(f);
        }
        int big = avBigKind(u);
        Bitmap* b = data.empty() ? nullptr : avDecode(data, big);
        if (!b) {  // в кэше нет или файл битый - качаем заново
            if (!data.empty()) DeleteFileW(p);
            data.clear();
            if (httpGetAbs(avBase(u), data) && (b = avDecode(data, big)) != nullptr)
                if (FILE* f = _wfopen(p, L"wb")) { fwrite(data.data(), 1, data.size(), f); fclose(f); }
        }
        accLock();
        g_av[u] = b;
        if (b) { g_avRetry.erase(u); if (avIsBanner(u)) { g_avUsed[u] = GetTickCount64(); avTrimBanners(); } }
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
    if (b && avIsBanner(u)) g_avUsed[u] = GetTickCount64();
    accUnlock();
    return b;
}
// аватарка в квадрате со скругленными углами; нет картинки - первая буква ника на цветном фоне
static void drawAvatar(Graphics& g, const std::wstring& url, const std::wstring& nick, const RectF& r, REAL rad) {
#ifdef SITE_SHOTS
    if (url.empty() || url.compare(0, 5, L"shot:")) {  // снимки: у user_N и у меня всегда свои заготовленные аватарки
        if (!nick.compare(0, 5, L"user_")) { drawAvatar(g, L"shot:" + nick, L"", r, rad); return; }
        if (nick == L"horr1zzon") { drawAvatar(g, L"shot:me", L"", r, rad); return; }
    }
#endif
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
// «Не беспокоить»: в сети + статус Steam 2. Показываем белым значком Zzz слева от ника (в окнах),
// текст «(не беспокоить)» убран из frStText; в рейд-оверлее значок не рисуем.
static bool frIsDnd(const FrRow& r) { return r.st && r.ss == 2; }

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
static volatile LONG g_accFlowGen = 0;  // вход/привязка идут отдельным потоком (14.12): новый вход отменяет прежний
static void accBrowserFlow(const std::wstring& p, bool link) {
    LONG myGen = InterlockedIncrement(&g_accFlowGen);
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
        if (g_accFlowGen != myGen) return;  // начат новый вход - этот больше не нужен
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
    hbKick();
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
        bool grp = g_grpIn != 0;  // в группе - раз в секунду: чат, готовность, отсчет, приглашения
        // в группе: раз в секунду, когда что-то происходит, иначе раз в 4 с. Не в группе - как раньше по смыслу, но чаще в игре:
        // приглашение ждет доставки до 3 минут, а 1 минута на ответ считается с момента, когда оно пришло
        // раз в секунду - только когда это видно: друг в одном рейде (ХП/броня), отсчет группы, переписка и свои действия;
        // иначе панель друзей или группа - раз в 5 с, окно друзей - 10 с, игра - 20 с, фон - 60 с
        // экран отсчёта в группе: раз в секунду первые 3 минуты (ждём старта от лидера), дальше раз в 3 с;
        // сам отсчёт и переключение экрана ускоряют опрос через g_grpFastUntil (12.12: раньше раз в секунду всё время)
        static bool cdWas = false;
        static ULONGLONG cdSince = 0;
        if (g_cdShow && !cdWas) cdSince = GetTickCount64();
        cdWas = g_cdShow;
        bool cdView = grp && g_cdShow, cdFresh = cdView && GetTickCount64() - cdSince < 180000;
        bool fast = (strip && g_frAnySame) || GetTickCount64() < g_grpFastUntil || GetTickCount64() < g_dmFastUntil || cdFresh;
        DWORD wait = fast ? 1000 : cdView ? 3000 : strip || grp ? 5000 : g_set ? 5000 : g_frWnd ? 10000 : g_gameOn ? 20000 : 60000;  // окно настроек открыто - опрос чаще (быстрее видно новую версию)
        WaitForSingleObject(g_accEvt, wait);  // действия игрока - в actThread, тут только сигнал и аватарки
        bool kick = InterlockedExchange(&g_hbKick, 0) != 0;
        if (accLoggedIn() && (kick || (GetTickCount64() - g_accLastHb > (strip || grp ? 900u : 4000u) && GetTickCount64() >= g_hbPauseUntil))) {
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
        // по заголовку - только окно движка игры: вкладка браузера, папка, чат, Steam с таким названием - не игра
        if (wcscmp(cls, L"UnrealWindow")) return TRUE;
        *(HWND*)lp = h;
        return FALSE;
    }
    return TRUE;
}
static HWND findGameWindow() {
    HWND h = nullptr;
    EnumWindows(findGameProc, (LPARAM)&h);
    if (!h) {
        HWND s = g_gameWndSeen;  // замеченное на переднем плане - только если это всё ещё окно игры
        DWORD sp = 0; if (s) GetWindowThreadProcessId(s, &sp);
        if (s && IsWindow(s) && IsWindowVisible(s) && sp != GetCurrentProcessId() && isGameOrOurWindow(s)) h = s;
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

