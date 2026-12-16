// --- обновления через GitHub Releases ---
// Публичный репозиторий только с установщиками. В нем latest.json:
//   {"version": "2.2.1", "url": "https://raw.githubusercontent.com/.../ArcSync-Setup_v2.4.0.exe", "notes": "..."}
// Программа сравнивает версию и по согласию скачивает установщик, ставит его тихо поверх и перезапускается.
// Формат ответа GitHub Releases API (tag_name, browser_download_url, body) тоже понимается.
// свой сайт (Cloudflare), запасной - GitHub
static const wchar_t* UPD_API = L"https://lockstep.cadentastudio.com/lockstep/latest.json";
static const wchar_t* UPD_API_GH = L"https://raw.githubusercontent.com/horr1zzon/lockstep_prod_releases/main/latest.json";
static const wchar_t* UPD_DL_SITE = L"https://lockstep.cadentastudio.com/download/%ls";
static const wchar_t* UPD_DL_GH = L"https://raw.githubusercontent.com/horr1zzon/lockstep_prod_releases/main/releases/Lockstep-Setup_v%ls.exe";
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
static wchar_t g_updVer[32], g_updUrl[1024], g_updNotes[700], g_updFile[MAX_PATH], g_updSha[72];
static void statsEnsureDevice();  // ниже: постоянный номер ПК
// g_updBuild объявлен в arc_sync.cpp (рядом с appVer): нужен раньше, в overlay_timer.inc
static int g_updHbBuild = 0; static bool g_updHbTest = false; static wchar_t g_updHbSha[72];  // из сигнала, для WM_UPD_HB
static bool g_updAsked = false;
static bool g_updPending = false, g_updNotified = false;  // фоновая проверка нашла обновление: показать уведомление (не в рейде), один раз
static int g_balloonKind = 0;                             // последнее уведомление у часов: 0 - друзья, 1 - обновление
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

// числовое поле JSON: "build": 2
static int jsonInt(const std::wstring& j, const wchar_t* key, int def = 0) {
    std::wstring k = L"\"" + std::wstring(key) + L"\"";
    size_t p = j.find(k);
    if (p == std::wstring::npos) return def;
    p = j.find(L':', p + k.size());
    if (p == std::wstring::npos) return def;
    p = j.find_first_not_of(L" \t\r\n\"", p + 1);
    if (p == std::wstring::npos || j[p] < L'0' || j[p] > L'9') return def;
    return (int)wcstol(j.c_str() + p, nullptr, 10);
}
// "v2.4.0" -> 2001005
static long verNum(const wchar_t* v) {
    while (*v && (*v < L'0' || *v > L'9')) ++v;
    int a = 0, b = 0, c = 0;
    swscanf(v, L"%d.%d.%d", &a, &b, &c);
    return a * 1000000L + b * 1000L + c;
}
// версия + сборка: 2.8.3 сборка 2 новее 2.8.3 сборка 1
static long long verKey(const wchar_t* v, int b) { return (long long)verNum(v) * 1000 + (b < 0 ? 0 : b > 999 ? 999 : b); }

static SYSTEMTIME g_updCheckedAt;  // когда последний раз проверяли вручную (для подписи "проверено в ...")
static volatile LONG g_updManualShown = 0;
static DWORD WINAPI updCheckThread(LPVOID manual) {
    InterlockedExchange(&g_updState, UPD_CHECKING);
    if (g_hwnd) PostMessageW(g_hwnd, WM_UPD_RESULT, (WPARAM)manual, 0);  // сразу показать "Проверка обновлений..."
    ULONGLONG t0 = GetTickCount64();
    std::string body;
    // GitHub отдает файл через кэш (~5 мин): с меткой времени в адресе получаем свежий latest.json сразу после выкладки
    wchar_t url[1200];
    if (!g_deviceId[0]) statsEnsureDevice();
    swprintf(url, 1200, L"%ls%lst=%llu&d=%ls", g_updApi, wcschr(g_updApi, L'?') ? L"&" : L"?", (unsigned long long)time(nullptr), g_deviceId);  // d - тестерам сервер отдаёт тестовую версию
    int code = httpGet(url, &body, nullptr, nullptr);
    if (code != 200 && code != 404) code = httpGet(g_updApi, &body, nullptr, nullptr);  // запасной путь - без метки
    if (code != 200 && !wcscmp(g_updApi, UPD_API)) {  // сайт недоступен - GitHub
        swprintf(url, 1200, L"%ls?t=%llu", UPD_API_GH, (unsigned long long)time(nullptr));
        body.clear();
        code = httpGet(url, &body, nullptr, nullptr);
    }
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
            int bld = jsonInt(j, L"build");
            if (verKey(tag.c_str(), bld) > verKey(APP_VERSION, APP_BUILD)) {
                wcsncpy(g_updVer, tag[0] == L'v' || tag[0] == L'V' ? tag.c_str() + 1 : tag.c_str(), 31);
                wcsncpy(g_updUrl, url.c_str(), 1023);
                g_updBuild = bld;
                g_updTest = jsonInt(j, L"test") == 1;
                if (notes.size() > 600) notes = notes.substr(0, 600) + L"...";
                wcsncpy(g_updNotes, notes.c_str(), 699);
                std::wstring sh;
                jsonStr(j, L"sha256", sh);
                wcsncpy(g_updSha, sh.size() == 64 ? sh.c_str() : L"", 71);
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
    if ((INT_PTR)manual == 1) {  // ручная проверка: "Проверка..." видна хотя бы мгновение, потом - время проверки
        ULONGLONG dt = GetTickCount64() - t0;
        if (dt < 700) Sleep((DWORD)(700 - dt));
        GetLocalTime(&g_updCheckedAt);
        InterlockedExchange(&g_updManualShown, 1);
    }
    InterlockedExchange(&g_updState, st);
    if (!manual) statsLaunch();  // 2 - фоновая проверка во время работы: статистика уже запущена  // после проверки - адрес сервера статистики уже известен
    logLine(L"обновления: код %d, состояние %ld, версия на GitHub %ls", code, st, st == UPD_AVAILABLE ? g_updVer : L"-");
    if (g_hwnd) PostMessageW(g_hwnd, WM_UPD_RESULT, (WPARAM)manual, 0);
    return 0;
}

static void updCheck(bool manual) {
    if (g_updState == UPD_CHECKING || g_updState == UPD_DOWNLOADING) return;
    CloseHandle(CreateThread(nullptr, 0, updCheckThread, (LPVOID)(INT_PTR)(manual ? 1 : 0), 0, nullptr));
}
// пока программа работает - проверять раз в 20 минут; найденное обновление не ставится само, а предлагается уведомлением
static void updBackground() {
    CloseHandle(CreateThread(nullptr, 0, [](LPVOID) -> DWORD {
        for (;;) {
            Sleep(20 * 60 * 1000);
            if (!g_updApi[0]) continue;  // и после уведомления: могла выйти еще более новая версия
            if (g_updState == UPD_CHECKING || g_updState == UPD_DOWNLOADING) continue;
            CloseHandle(CreateThread(nullptr, 0, updCheckThread, (LPVOID)(INT_PTR)2, 0, nullptr));
        }
    }, nullptr, 0, nullptr));
}

#include <bcrypt.h>
// sha256 файла строчными hex; пусто - не удалось прочитать
static std::wstring updFileSha(const wchar_t* path) {
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return L"";
    BCRYPT_ALG_HANDLE a = nullptr; BCRYPT_HASH_HANDLE h = nullptr;
    std::wstring out;
    if (BCryptOpenAlgorithmProvider(&a, BCRYPT_SHA256_ALGORITHM, nullptr, 0) == 0 && BCryptCreateHash(a, &h, nullptr, 0, nullptr, 0, 0) == 0) {
        std::vector<BYTE> buf(65536); DWORD got = 0;
        while (ReadFile(f, buf.data(), (DWORD)buf.size(), &got, nullptr) && got) BCryptHashData(h, buf.data(), got, 0);
        BYTE d[32];
        if (BCryptFinishHash(h, d, 32, 0) == 0) { wchar_t hx[3]; for (BYTE b : d) { swprintf(hx, 3, L"%02x", b); out += hx; } }
    }
    if (h) BCryptDestroyHash(h);
    if (a) BCryptCloseAlgorithmProvider(a, 0);
    CloseHandle(f);
    return out;
}
static DWORD WINAPI updDownloadThread(LPVOID) {
    InterlockedExchange(&g_updPct, 0);
    {  // перед загрузкой сверить с latest.json: могла выйти версия новее (старые установщики убираются), и нужен sha256
        wchar_t lu[600];
        std::string body;
        if (!g_deviceId[0]) statsEnsureDevice();
        swprintf(lu, 600, L"%ls?t=%llu&d=%ls", g_updApi[0] ? g_updApi : UPD_API, (unsigned long long)time(nullptr), g_deviceId);
        int code = httpGet(lu, &body, nullptr, nullptr);
        if (code != 200) {
            body.clear();
            swprintf(lu, 600, L"%ls?t=%llu", UPD_API_GH, (unsigned long long)time(nullptr));
            code = httpGet(lu, &body, nullptr, nullptr);
        }
        if (code == 200) {
            int n = MultiByteToWideChar(CP_UTF8, 0, body.data(), (int)body.size(), nullptr, 0);
            std::wstring j(n, L'\0'), v, u, sh;
            MultiByteToWideChar(CP_UTF8, 0, body.data(), (int)body.size(), &j[0], n);
            int bld = jsonInt(j, L"build");
            if (jsonStr(j, L"version", v) && jsonStr(j, L"url", u) && verKey(v.c_str(), bld) >= verKey(g_updVer, g_updBuild) && verKey(v.c_str(), bld) > verKey(APP_VERSION, APP_BUILD)) {
                jsonStr(j, L"sha256", sh);
                g_updBuild = bld;
                g_updTest = jsonInt(j, L"test") == 1;
                wcsncpy(g_updVer, v[0] == L'v' || v[0] == L'V' ? v.c_str() + 1 : v.c_str(), 31);
                wcsncpy(g_updUrl, u.c_str(), 1023);
                wcsncpy(g_updSha, sh.size() == 64 ? sh.c_str() : L"", 71);
            }
        }
    }
    wchar_t tmp[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    if (g_updTest && !g_updSha[0]) {  // тестовая сборка - только с проверкой sha256
        logLine(L"обновление: тестовая сборка без sha256, загрузка отменена");
        InterlockedExchange(&g_updDone, -1);
        if (g_hwnd) PostMessageW(g_hwnd, WM_UPD_READY, 0, 0);  // «обновление не удалось», а не молча
        return 0;
    }
    swprintf(g_updFile, MAX_PATH, L"%lsLockstep-Setup_v%ls_b%d.exe", tmp, g_updVer, g_updBuild);
    bool ok = false;
    HANDLE f = CreateFileW(g_updFile, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
    // откуда качать: адрес из latest.json, затем свой сайт, затем GitHub
    wchar_t urls[3][1024]; int nu = 0;
    wcsncpy(urls[nu++], g_updUrl, 1023);
    if (!g_updTest) {  // запасные адреса - только для обычной версии (там лежит обычный установщик)
        swprintf(urls[nu], 1024, UPD_DL_SITE, g_updVer); if (wcscmp(urls[nu], urls[0])) ++nu;
        swprintf(urls[nu], 1024, UPD_DL_GH, g_updVer); if (wcscmp(urls[nu], urls[0])) ++nu;
    }
    for (int ui = 0; ui < nu && !ok && f != INVALID_HANDLE_VALUE; ui++) {
        f = CreateFileW(g_updFile, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (f == INVALID_HANDLE_VALUE) break;
        InterlockedExchange(&g_updPct, 0);
        int code = httpGet(urls[ui], nullptr, f, &g_updPct);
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
        if (ok && g_updSha[0]) {  // файл должен совпасть с опубликованным: обрыв, подмена, чужая страница вместо exe
            std::wstring got = updFileSha(g_updFile), want = g_updSha;
            for (auto& ch : want) ch = towlower(ch);
            ok = got == want;
            if (!ok) logLine(L"обновление: sha256 не совпал (%ls)", got.c_str());
        }
        logLine(L"обновление: загрузка %ls, код %d, %lld байт", ok ? L"ок" : L"ошибка", code, (long long)sz.QuadPart);
        if (!ok) DeleteFileW(g_updFile);
    }
    if (ok) {  // запомнить, тестовая ли ставится версия: номер сборки в программе видят только тестеры
        wchar_t tb[48]; swprintf(tb, 48, L"%ls.%d", g_updVer + (g_updVer[0] == L'v'), g_updBuild);
        WritePrivateProfileStringW(L"update", L"tb", g_updTest ? tb : nullptr, g_cfgPath);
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
static bool g_banAppeal = false;  // полная блокировка: открыто окно "Написать автору" (обжалование)
static wchar_t g_banReason[260];
static long long g_banUntil = 0;  // блокировка до (мс с 1970, UTC); 0 - навсегда
static long long g_banAt = 0;  // когда заблокировали (мс с 1970, UTC); 0 - сервер не прислал
enum { WM_BANNED = WM_APP + 30 };
// {"ban":{"full":1,"reason":"...","until":<мс>}} -> запомнить и сообщить окну программы
static void banParse(const std::string& body) {
    if (body.find("\"ban\"") == std::string::npos) return;
    int n = MultiByteToWideChar(CP_UTF8, 0, body.data(), (int)body.size(), nullptr, 0);
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, body.data(), (int)body.size(), &w[0], n);
    {   // только сам объект ban: в сигнале рядом много других полей (at, until у друзей и наград)
        size_t b0 = w.find(L"\"ban\":{");
        if (b0 != std::wstring::npos) { size_t b1 = w.find(L'}', b0); w = w.substr(b0, b1 == std::wstring::npos ? std::wstring::npos : b1 - b0 + 1); }
    }
    std::wstring reason;
    jsonStr(w, L"reason", reason);
    wcsncpy(g_banReason, reason.c_str(), 259);
    g_banReason[259] = 0;
    bool full = w.find(L"\"full\":1") != std::wstring::npos;
    size_t up = w.find(L"\"until\":");
    g_banUntil = up == std::wstring::npos ? 0 : _wtoi64(w.c_str() + up + 8);
    size_t ap = w.find(L"\"at\":");
    g_banAt = ap == std::wstring::npos ? 0 : _wtoi64(w.c_str() + ap + 5);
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
    // все мониторы: «2560x1440@165/125*~Dell S2721DGF» - разрешение, Гц, масштаб Windows в %, * основной, ~ марка и модель (из EDID);
    // через «|», основной первым
    std::wstring mons;
#ifndef LS_NO_MONS  // для проверки ложных срабатываний: сборка без перебора мониторов
    static std::map<std::wstring, std::wstring> monName;  // \\.\DISPLAY1 -> «Dell S2721DGF»
    monName.clear();
    {
#ifndef LS_NO_EDID  // для проверки ложных срабатываний антивирусов: сборка без чтения EDID
        UINT32 np = 0, nm = 0;
        if (GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &np, &nm) == ERROR_SUCCESS && np) {
            std::vector<DISPLAYCONFIG_PATH_INFO> paths(np);
            std::vector<DISPLAYCONFIG_MODE_INFO> modes(nm);
            if (QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &np, paths.data(), &nm, modes.data(), nullptr) == ERROR_SUCCESS)
                for (UINT32 i = 0; i < np; ++i) {
                    DISPLAYCONFIG_SOURCE_DEVICE_NAME sn = {};
                    sn.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME; sn.header.size = sizeof(sn);
                    sn.header.adapterId = paths[i].sourceInfo.adapterId; sn.header.id = paths[i].sourceInfo.id;
                    DISPLAYCONFIG_TARGET_DEVICE_NAME tn = {};
                    tn.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_TARGET_NAME; tn.header.size = sizeof(tn);
                    tn.header.adapterId = paths[i].targetInfo.adapterId; tn.header.id = paths[i].targetInfo.id;
                    if (DisplayConfigGetDeviceInfo(&sn.header) != ERROR_SUCCESS || DisplayConfigGetDeviceInfo(&tn.header) != ERROR_SUCCESS) continue;
                    // производитель - три буквы PnP из EDID (сжатые по 5 бит), модель - имя монитора из EDID
                    UINT16 id = tn.edidManufactureId; id = (UINT16)((id >> 8) | (id << 8));
                    wchar_t pnp[4] = {(wchar_t)(L'A' - 1 + ((id >> 10) & 31)), (wchar_t)(L'A' - 1 + ((id >> 5) & 31)), (wchar_t)(L'A' - 1 + (id & 31)), 0};
                    static const struct { const wchar_t *k, *v; } BR[] = {{L"SAM", L"Samsung"}, {L"DEL", L"Dell"}, {L"GSM", L"LG"}, {L"AUS", L"ASUS"},
                        {L"ACR", L"Acer"}, {L"AOC", L"AOC"}, {L"BNQ", L"BenQ"}, {L"MSI", L"MSI"}, {L"PHL", L"Philips"}, {L"HWP", L"HP"}, {L"HPN", L"HP"},
                        {L"LEN", L"Lenovo"}, {L"VSC", L"ViewSonic"}, {L"GBT", L"Gigabyte"}, {L"XMI", L"Xiaomi"}, {L"HKC", L"HKC"}, {L"IVM", L"Iiyama"},
                        {L"NEC", L"NEC"}, {L"SNY", L"Sony"}, {L"AAA", L"Asus/Eizo"}, {L"ENC", L"Eizo"}, {L"HUW", L"Huawei"}, {L"KOS", L"KOORUI"},
                        {L"TCL", L"TCL"}, {L"MAX", L"Maxdata"}, {L"BOE", L"BOE"}, {L"AUO", L"AU Optronics"}, {L"LGD", L"LG Display"}, {L"SHP", L"Sharp"},
                        {L"CMN", L"Chimei Innolux"}, {L"SDC", L"Samsung Display"}, {L"APP", L"Apple"}, {L"MZT", L"Titan Army"}, {L"FNK", L"Fnatic"}};
                    std::wstring br = pnp[0] >= L'A' && pnp[0] <= L'Z' && pnp[1] >= L'A' && pnp[1] <= L'Z' && pnp[2] >= L'A' && pnp[2] <= L'Z' ? pnp : L"";
                    for (auto& b : BR) if (br == b.k) { br = b.v; break; }
                    std::wstring nm2 = tn.monitorFriendlyDeviceName;
                    std::wstring full = nm2;
                    if (!br.empty()) {  // марку не повторяем, если она уже есть в имени
                        std::wstring up = nm2, ub = br;
                        for (auto& c : up) c = towupper(c);
                        for (auto& c : ub) c = towupper(c);
                        full = up.find(ub) != std::wstring::npos ? nm2 : br + (nm2.empty() ? L"" : L" " + nm2);
                    }
                    for (auto& c : full) if (c == L'|' || c == L'~' || c == L'"' || c == L'\\' || c < 32) c = L' ';
                    if (full.size() > 40) full.resize(40);
                    monName[sn.viewGdiDeviceName] = full;
                }
        }
#endif
    }
    {
        struct M { std::wstring s; bool prim; };
        static std::vector<M> list; list.clear();
        EnumDisplayMonitors(nullptr, nullptr, [](HMONITOR hm, HDC, LPRECT, LPARAM) -> BOOL {
            MONITORINFOEXW mi = {}; mi.cbSize = sizeof(mi);
            if (!GetMonitorInfoW(hm, &mi)) return TRUE;
            DEVMODEW d = {}; d.dmSize = sizeof(d);
            int w = mi.rcMonitor.right - mi.rcMonitor.left, h = mi.rcMonitor.bottom - mi.rcMonitor.top, f = 0;
            if (EnumDisplaySettingsW(mi.szDevice, ENUM_CURRENT_SETTINGS, &d)) { w = d.dmPelsWidth; h = d.dmPelsHeight; f = d.dmDisplayFrequency; }
            int sc = 0;
            typedef HRESULT(WINAPI * GDFM)(HMONITOR, int, UINT*, UINT*);
            static GDFM gd = (GDFM)GetProcAddress(LoadLibraryW(L"shcore.dll"), "GetDpiForMonitor");
            UINT dx = 0, dy = 0;
            if (gd && SUCCEEDED(gd(hm, 0, &dx, &dy)) && dx) sc = (int)(dx * 100 / 96);
            bool pr = (mi.dwFlags & MONITORINFOF_PRIMARY) != 0;
            wchar_t b[64]; swprintf(b, 64, L"%dx%d@%d/%d%ls", w, h, f, sc, pr ? L"*" : L"");
            std::wstring one = b;
            auto it = monName.find(mi.szDevice);
            if (it != monName.end() && !it->second.empty()) one += L"~" + it->second;
            list.push_back({one, pr});
            return list.size() < 8;
        }, 0);
        std::stable_sort(list.begin(), list.end(), [](const M& a, const M& b) { return a.prim && !b.prim; });
        for (auto& m : list) { if (!mons.empty()) mons += L"|"; mons += m.s; }
    }
#endif
    g_hwJson = ",\"mons\":\"" + u8(mons.c_str()) + "\",\"cpu\":\"" + u8(cpu) + "\",\"gpu\":\"" + u8(gpu) + "\",\"ram\":" + std::to_string(ramGb) + ",\"os\":\"" + u8(os) +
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
        if (g_updManualShown) swprintf(out, n, T(L"У вас последняя версия (%ls) · проверено в %02d:%02d"), appVer(), g_updCheckedAt.wHour, g_updCheckedAt.wMinute);
        else swprintf(out, n, T(L"У вас последняя версия (%ls)"), appVer());
        break;
    case UPD_AVAILABLE:
        if (g_updTest) swprintf(out, n, T(L"Доступна тестовая версия %ls, сборка %d"), g_updVer, g_updBuild);
        else swprintf(out, n, T(L"Доступна новая версия %ls"), updVerShow(g_updVer, g_updBuild));
        break;
    case UPD_ERROR: wcsncpy(out, T(L"Не удалось проверить - нет связи с GitHub"), n); break;
    case UPD_DOWNLOADING: swprintf(out, n, T(L"Загрузка обновления: %ld%%"), (long)g_updPct); break;
    case UPD_FAILED: wcsncpy(out, T(L"Не удалось скачать обновление"), n); break;
    default: swprintf(out, n, T(L"Установлена версия %ls"), appVer()); break;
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
    if (g_updAvail) swprintf(out, n, T(L"Lockstep - доступна версия %ls\nПКМ: меню, «Обновить»"), updVerShow(g_updAvailVer, g_updBuild));
    else swprintf(out, n, T(L"Lockstep - %ls\nПКМ: меню, двойной клик: скрыть/показать"), st);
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


