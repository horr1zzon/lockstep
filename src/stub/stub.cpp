// Онлайн-установщик Lockstep (Lockstep-Setup.exe на сайте).
// Маленький файл, который почти не меняется: его репутация в Chrome и SmartScreen копится, а не начинается заново с каждой версией.
// Что делает: читает latest.json (сайт, запасной - GitHub), скачивает полный установщик актуальной версии,
// сверяет его sha256 с latest.json и открыто запускает обычную установку. Ничего не ставит скрыто.
// Сборка: ./build_stub.sh -> out/Lockstep-Setup.exe
#define UNICODE
#define _UNICODE
#include <cstdarg>
#include <windows.h>
#include <winhttp.h>
#include <shellapi.h>
#include <shlwapi.h>
#include <bcrypt.h>
#include <dwmapi.h>
#include <gdiplus.h>
#include <string>
#include <vector>
using namespace Gdiplus;

static const wchar_t* STUB_VER = L"1.0";
static const wchar_t* API_SITE = L"https://lockstep.cadentastudio.com/lockstep/latest.json";
static const wchar_t* API_GH = L"https://raw.githubusercontent.com/horr1zzon/lockstep_prod_releases/main/latest.json";
static const wchar_t* DL_GH = L"https://raw.githubusercontent.com/horr1zzon/lockstep_prod_releases/main/releases/Lockstep-Setup_v%ls.exe";
static const wchar_t* FULL_PAGE = L"https://github.com/horr1zzon/lockstep_prod_releases/tree/main/releases";

// ---------- язык: русский, немецкий, иначе английский ----------
static int g_lang = 2;  // 0 ru, 1 de, 2 en
static const wchar_t* tr(const wchar_t* ru, const wchar_t* de, const wchar_t* en) { return g_lang == 0 ? ru : g_lang == 1 ? de : en; }

// ---------- состояние ----------
enum { ST_INFO, ST_DL, ST_CHECK, ST_RUN, ST_ERR };
static volatile LONG g_state = ST_INFO, g_cancel = 0;
static volatile LONGLONG g_got = 0, g_total = 0;
static wchar_t g_ver[32] = L"", g_err[256] = L"";
static std::wstring g_file;
static HWND g_wnd;
static HINSTANCE g_inst;
static Bitmap* g_logo;
static int g_hot = -1;  // 0 - основная кнопка, 1 - вторая
static RectF g_btn[2];
static float g_k = 1;
#define WM_STUB (WM_APP + 1)

// ---------- сеть ----------
static bool httpGet(const wchar_t* url, std::string* mem, HANDLE file, bool progress) {
    URL_COMPONENTS uc = {sizeof(uc)};
    wchar_t host[256], path[2048];
    uc.lpszHostName = host; uc.dwHostNameLength = 256; uc.lpszUrlPath = path; uc.dwUrlPathLength = 2048;
    if (!WinHttpCrackUrl(url, 0, 0, &uc) || uc.nScheme != INTERNET_SCHEME_HTTPS) return false;
    HINTERNET s = WinHttpOpen(L"Lockstep-Setup/1.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0);
    if (!s) s = WinHttpOpen(L"Lockstep-Setup/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, nullptr, nullptr, 0);
    if (!s) return false;
    WinHttpSetTimeouts(s, 15000, 15000, 20000, 60000);
    bool ok = false;
    HINTERNET c = WinHttpConnect(s, host, uc.nPort, 0);
    HINTERNET r = nullptr;
    if (c) r = WinHttpOpenRequest(c, L"GET", path, nullptr, nullptr, nullptr, WINHTTP_FLAG_SECURE);
    if (r && WinHttpSendRequest(r, nullptr, 0, nullptr, 0, 0, 0) && WinHttpReceiveResponse(r, nullptr)) {
        DWORD code = 0, sz = sizeof(code);
        WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &code, &sz, nullptr);
        if (code == 200) {
            wchar_t lenb[32] = L""; DWORD ls = sizeof(lenb);
            if (progress && WinHttpQueryHeaders(r, WINHTTP_QUERY_CONTENT_LENGTH, nullptr, lenb, &ls, nullptr)) g_total = _wtoi64(lenb);
            ok = true;
            std::vector<char> buf(65536);
            for (;;) {
                if (g_cancel) { ok = false; break; }
                DWORD got = 0;
                if (!WinHttpReadData(r, buf.data(), (DWORD)buf.size(), &got)) { ok = false; break; }
                if (!got) break;
                if (mem) { mem->append(buf.data(), got); if (mem->size() > 1 << 20) { ok = false; break; } }
                if (file) { DWORD w = 0; if (!WriteFile(file, buf.data(), got, &w, nullptr) || w != got) { ok = false; break; } }
                if (progress) { g_got += got; PostMessageW(g_wnd, WM_STUB, 0, 0); }
            }
        }
    }
    if (r) WinHttpCloseHandle(r);
    if (c) WinHttpCloseHandle(c);
    WinHttpCloseHandle(s);
    return ok;
}
// значение строкового поля из простого JSON: "key":"value"
static std::string jsonStr(const std::string& j, const char* key) {
    std::string k = std::string("\"") + key + "\"";
    size_t p = j.find(k);
    if (p == std::string::npos) return "";
    p = j.find(':', p + k.size());
    if (p == std::string::npos) return "";
    p = j.find('"', p);
    if (p == std::string::npos) return "";
    size_t e = j.find('"', p + 1);
    return e == std::string::npos ? "" : j.substr(p + 1, e - p - 1);
}
static std::wstring wide(const std::string& s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring w(n, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n);
    return w;
}
static std::string sha256File(const std::wstring& path) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return "";
    BCRYPT_ALG_HANDLE a = nullptr; BCRYPT_HASH_HANDLE h = nullptr;
    std::string out;
    if (BCryptOpenAlgorithmProvider(&a, BCRYPT_SHA256_ALGORITHM, nullptr, 0) == 0 && BCryptCreateHash(a, &h, nullptr, 0, nullptr, 0, 0) == 0) {
        std::vector<BYTE> buf(65536); DWORD got = 0;
        while (ReadFile(f, buf.data(), (DWORD)buf.size(), &got, nullptr) && got) BCryptHashData(h, buf.data(), got, 0);
        BYTE d[32];
        if (BCryptFinishHash(h, d, 32, 0) == 0) { char hx[3]; for (BYTE b : d) { wsprintfA(hx, "%02x", b); out += hx; } }
    }
    if (h) BCryptDestroyHash(h);
    if (a) BCryptCloseAlgorithmProvider(a, 0);
    CloseHandle(f);
    return out;
}
static void fail(const wchar_t* msg) {
    lstrcpynW(g_err, msg, 256);
    InterlockedExchange(&g_state, ST_ERR);
    PostMessageW(g_wnd, WM_STUB, 0, 0);
}
static void slog(const char* fmt, ...) {  // %TEMP%\Lockstep\stub.log - для разбора проблем у людей
    wchar_t tmp[MAX_PATH]; GetTempPathW(MAX_PATH, tmp);
    std::wstring dir = std::wstring(tmp) + L"Lockstep"; CreateDirectoryW(dir.c_str(), nullptr);
    HANDLE f = CreateFileW((dir + L"\\stub.log").c_str(), FILE_APPEND_DATA, FILE_SHARE_READ, nullptr, OPEN_ALWAYS, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;
    char b[600]; SYSTEMTIME st; GetLocalTime(&st);
    int n = wsprintfA(b, "%02d:%02d:%02d ", st.wHour, st.wMinute, st.wSecond);
    va_list a; va_start(a, fmt); n += wvsprintfA(b + n, fmt, a); va_end(a);
    b[n++] = '\r'; b[n++] = '\n'; DWORD w; WriteFile(f, b, n, &w, nullptr); CloseHandle(f);
}
static DWORD WINAPI work(LPVOID) {
    g_got = g_total = 0; g_err[0] = 0;
    std::string js;
    if (!httpGet(API_SITE, &js, nullptr, false) || jsonStr(js, "version").empty() || jsonStr(js, "sha256").size() != 64) { js.clear(); if (!httpGet(API_GH, &js, nullptr, false)) js.clear(); }
    if (g_cancel) return 0;
    std::string ver = jsonStr(js, "version"), url = jsonStr(js, "url"), sha = jsonStr(js, "sha256");
    slog("stub %ls: latest %s, url %s, sha %d", STUB_VER, ver.substr(0, 15).c_str(), url.substr(0, 200).c_str(), (int)sha.size());
    for (auto& c : sha) c = (char)tolower(c);
    bool verOk = !ver.empty() && ver.size() < 16 && ver.find_first_not_of("0123456789.") == std::string::npos;
    if (!verOk || sha.size() != 64) { fail(tr(L"Не удалось узнать, какая версия последняя. Проверьте интернет и нажмите «Повторить».", L"Die aktuelle Version konnte nicht ermittelt werden. Prüfe die Internetverbindung und klicke auf „Wiederholen“.", L"Could not find out the latest version. Check your internet connection and click \"Retry\".")); return 0; }
    lstrcpynW(g_ver, wide(ver).c_str(), 32);
    InterlockedExchange(&g_state, ST_DL);
    PostMessageW(g_wnd, WM_STUB, 0, 0);
    wchar_t tmp[MAX_PATH]; GetTempPathW(MAX_PATH, tmp);
    std::wstring dir = std::wstring(tmp) + L"Lockstep";
    CreateDirectoryW(dir.c_str(), nullptr);
    g_file = dir + L"\\Lockstep-Setup_v" + g_ver + L".exe";
    // откуда качать: ссылка из latest.json (только наш сайт или GitHub), запасной - GitHub напрямую
    std::vector<std::wstring> urls;
    std::wstring wu = wide(url);
    if (wu.rfind(L"https://lockstep.cadentastudio.com/", 0) == 0 || wu.rfind(L"https://github.com/horr1zzon/", 0) == 0 || wu.rfind(L"https://raw.githubusercontent.com/horr1zzon/", 0) == 0) urls.push_back(wu);
    wchar_t gh[512]; wsprintfW(gh, DL_GH, g_ver); if (wu != gh) urls.push_back(gh);
    // старая версия из закэшированного latest.json уже убрана с GitHub - сайт отдаст ее из своего хранилища
    wchar_t st[512]; wsprintfW(st, L"https://lockstep.cadentastudio.com/download/%ls", g_ver); if (wu != st) urls.push_back(st);
    bool got = false;
    for (auto& u : urls) {
        if (g_cancel) return 0;
        g_got = g_total = 0;
        HANDLE f = CreateFileW(g_file.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (f == INVALID_HANDLE_VALUE) break;
        bool ok = httpGet(u.c_str(), nullptr, f, true);
        CloseHandle(f);
        slog("download %ls: %s, %d bytes", u.c_str(), ok ? "ok" : "fail", (int)g_got);
        if (ok && g_got > 100000) { got = true; break; }
    }
    if (g_cancel) { DeleteFileW(g_file.c_str()); return 0; }
    if (!got) { DeleteFileW(g_file.c_str()); fail(tr(L"Не удалось скачать Lockstep. Проверьте интернет и нажмите «Повторить».", L"Lockstep konnte nicht heruntergeladen werden. Prüfe die Internetverbindung und klicke auf „Wiederholen“.", L"Could not download Lockstep. Check your internet connection and click \"Retry\".")); return 0; }
    InterlockedExchange(&g_state, ST_CHECK);
    PostMessageW(g_wnd, WM_STUB, 0, 0);
    std::string fsha = sha256File(g_file);
    slog("sha %s", fsha == sha ? "ok" : fsha.c_str());
    if (fsha != sha) {  // файл не совпал с опубликованным - не запускаем
        DeleteFileW(g_file.c_str());
        fail(tr(L"Скачанный файл не прошёл проверку. Нажмите «Повторить».", L"Die heruntergeladene Datei hat die Prüfung nicht bestanden. Klicke auf „Wiederholen“.", L"The downloaded file failed the check. Click \"Retry\"."));
        return 0;
    }
    InterlockedExchange(&g_state, ST_RUN);
    PostMessageW(g_wnd, WM_STUB, 0, 0);
    // обычная установка, с окнами и запросом прав - как если бы человек сам запустил полный установщик
    HINSTANCE h = ShellExecuteW(nullptr, L"open", g_file.c_str(), nullptr, dir.c_str(), SW_SHOWNORMAL);
    slog("run: %d", (int)(INT_PTR)h);
    if ((INT_PTR)h <= 32) { fail(tr(L"Не удалось запустить установку. Нажмите «Повторить».", L"Die Installation konnte nicht gestartet werden. Klicke auf „Wiederholen“.", L"Could not start the installation. Click \"Retry\".")); return 0; }
    Sleep(1200);
    PostMessageW(g_wnd, WM_CLOSE, 0, 0);
    return 0;
}

// ---------- окно ----------
static const int W = 460, H = 250;
static void fillRound(Graphics& g, const Color& c, RectF r, float rad) {
    GraphicsPath p; float d = rad * 2;
    p.AddArc(r.X, r.Y, d, d, 180, 90); p.AddArc(r.GetRight() - d, r.Y, d, d, 270, 90);
    p.AddArc(r.GetRight() - d, r.GetBottom() - d, d, d, 0, 90); p.AddArc(r.X, r.GetBottom() - d, d, d, 90, 90); p.CloseFigure();
    SolidBrush b(c); g.FillPath(&b, &p);
}
static void strokeRound(Graphics& g, const Color& c, RectF r, float rad) {
    GraphicsPath p; float d = rad * 2;
    p.AddArc(r.X, r.Y, d, d, 180, 90); p.AddArc(r.GetRight() - d, r.Y, d, d, 270, 90);
    p.AddArc(r.GetRight() - d, r.GetBottom() - d, d, d, 0, 90); p.AddArc(r.X, r.GetBottom() - d, d, d, 90, 90); p.CloseFigure();
    Pen pen(c, 1.0f); g.DrawPath(&pen, &p);
}
static void text(Graphics& g, const wchar_t* s, float px, bool bold, const Color& c, RectF r, int align = 0, bool wrap = false) {
    FontFamily ff(bold ? L"Segoe UI Semibold" : L"Segoe UI");
    Font f(&ff, px, FontStyleRegular, UnitPixel);
    StringFormat sf; sf.SetAlignment(align == 1 ? StringAlignmentCenter : StringAlignmentNear); sf.SetLineAlignment(wrap ? StringAlignmentNear : StringAlignmentCenter);
    if (!wrap) sf.SetFormatFlags(StringFormatFlagsNoWrap);
    sf.SetTrimming(StringTrimmingEllipsisCharacter);
    SolidBrush b(c); g.DrawString(s, -1, &f, r, &sf, &b);
}
static void button(Graphics& g, int i, const wchar_t* label, bool main) {
    RectF r = g_btn[i];
    bool hot = g_hot == i;
    if (main) {
        LinearGradientBrush lg(PointF(0, r.Y), PointF(0, r.GetBottom()), hot ? Color(255, 255, 214, 102) : Color(255, 244, 196, 72), hot ? Color(255, 214, 150, 28) : Color(255, 196, 134, 18));
        GraphicsPath p; float d = 9 * g_k * 2;
        p.AddArc(r.X, r.Y, d, d, 180, 90); p.AddArc(r.GetRight() - d, r.Y, d, d, 270, 90);
        p.AddArc(r.GetRight() - d, r.GetBottom() - d, d, d, 0, 90); p.AddArc(r.X, r.GetBottom() - d, d, d, 90, 90); p.CloseFigure();
        g.FillPath(&lg, &p);
        text(g, label, 13.5f * g_k, true, Color(255, 26, 18, 4), r, 1);
    } else {
        fillRound(g, hot ? Color(255, 44, 50, 62) : Color(255, 32, 37, 47), r, 9 * g_k);
        strokeRound(g, Color(255, 60, 66, 78), r, 9 * g_k);
        text(g, label, 13.5f * g_k, true, Color(255, 214, 220, 230), r, 1);
    }
}
static void paint(HDC hdc) {
    float k = g_k, w = W * k, h = H * k;
    Bitmap bmp((INT)w, (INT)h, PixelFormat32bppARGB);
    Graphics g(&bmp);
    g.SetSmoothingMode(SmoothingModeAntiAlias); g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
    g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
    SolidBrush bg(Color(255, 15, 19, 26)); g.FillRectangle(&bg, 0.0f, 0.0f, w, h);
    {   // мягкое золотое сияние за логотипом
        GraphicsPath gp; gp.AddEllipse(-80 * k, -110 * k, 300 * k, 260 * k);
        PathGradientBrush pg(&gp); Color c0(40, 233, 185, 73), c1(0, 233, 185, 73); int n = 1;
        pg.SetCenterColor(c0); pg.SetSurroundColors(&c1, &n); g.FillPath(&pg, &gp);
    }
    if (g_logo) g.DrawImage(g_logo, RectF(24 * k, 26 * k, 56 * k, 56 * k));
    text(g, L"Lockstep", 22 * k, true, Color(255, 236, 240, 247), RectF(94 * k, 26 * k, 340 * k, 30 * k));
    LONG st = g_state;
    const wchar_t* sub = st == ST_ERR ? tr(L"Установка не удалась", L"Installation fehlgeschlagen", L"Installation failed")
                                      : tr(L"Установщик загрузит последнюю версию", L"Der Installer lädt die neueste Version", L"The installer downloads the latest version");
    text(g, sub, 13 * k, false, Color(255, 141, 151, 168), RectF(94 * k, 56 * k, 340 * k, 22 * k));
    // статус и полоса
    wchar_t s[300];
    RectF line(24 * k, 112 * k, w - 48 * k, 22 * k);
    if (st == ST_ERR) text(g, g_err, 13 * k, false, Color(255, 236, 140, 128), RectF(24 * k, 104 * k, w - 48 * k, 48 * k), 0, true);
    else {
        if (st == ST_INFO) lstrcpyW(s, tr(L"Узнаю последнюю версию", L"Ermittle die neueste Version", L"Checking the latest version"));
        else if (st == ST_DL) {
            if (g_total > 0) wsprintfW(s, tr(L"Скачиваю Lockstep %ls: %d из %d КБ", L"Lade Lockstep %ls herunter: %d von %d KB", L"Downloading Lockstep %ls: %d of %d KB"), g_ver, (int)(g_got / 1024), (int)(g_total / 1024));
            else wsprintfW(s, tr(L"Скачиваю Lockstep %ls", L"Lade Lockstep %ls herunter", L"Downloading Lockstep %ls"), g_ver);
        } else if (st == ST_CHECK) lstrcpyW(s, tr(L"Проверяю файл", L"Prüfe die Datei", L"Checking the file"));
        else lstrcpyW(s, tr(L"Запускаю установку", L"Starte die Installation", L"Starting the installation"));
        text(g, s, 13 * k, false, Color(255, 214, 220, 230), line);
        RectF bar(24 * k, 140 * k, w - 48 * k, 6 * k);
        fillRound(g, Color(255, 34, 39, 49), bar, 3 * k);
        float p = st == ST_DL ? (g_total > 0 ? (float)g_got / (float)g_total : 0.05f) : st >= ST_CHECK ? 1.0f : 0.02f;
        if (p > 1) p = 1;
        if (p > 0) { RectF f = bar; f.Width = bar.Width * p < bar.Height ? bar.Height : bar.Width * p; fillRound(g, Color(255, 244, 190, 66), f, 3 * k); }
    }
    // кнопки
    g_btn[0] = g_btn[1] = RectF(0, 0, 0, 0);
    float by = h - 24 * k - 36 * k;
    if (st == ST_ERR) {
        g_btn[0] = RectF(w - 24 * k - 130 * k, by, 130 * k, 36 * k);
        g_btn[1] = RectF(24 * k, by, 200 * k, 36 * k);
        button(g, 0, tr(L"Повторить", L"Wiederholen", L"Retry"), true);
        button(g, 1, tr(L"Полный установщик", L"Vollständiger Installer", L"Full installer"), false);
    } else if (st != ST_RUN) {
        g_btn[1] = RectF(w - 24 * k - 110 * k, by, 110 * k, 36 * k);
        button(g, 1, tr(L"Отмена", L"Abbrechen", L"Cancel"), false);
    }
    Graphics out(hdc); out.DrawImage(&bmp, 0, 0);
#ifdef STUB_SHOT  // снимок окна для проверки (сборка с -DSTUB_SHOT): сохраняет картинку при каждой отрисовке
    CLSID png; UINT n = 0, sz = 0; GetImageEncodersSize(&n, &sz);
    std::vector<BYTE> eb(sz); ImageCodecInfo* ic = (ImageCodecInfo*)eb.data(); GetImageEncoders(n, sz, ic);
    for (UINT i = 0; i < n; ++i) if (!wcscmp(ic[i].MimeType, L"image/png")) png = ic[i].Clsid;
    wchar_t fn[64]; wsprintfW(fn, L"Z:\\tmp\\stub_shot_%d.png", (int)g_state); bmp.Save(fn, &png, nullptr);
#endif
}
static void start() { g_cancel = 0; InterlockedExchange(&g_state, ST_INFO); CloseHandle(CreateThread(nullptr, 0, work, nullptr, 0, nullptr)); InvalidateRect(g_wnd, nullptr, FALSE); }
static LRESULT CALLBACK wndProc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    switch (m) {
    case WM_PAINT: { PAINTSTRUCT ps; HDC dc = BeginPaint(w, &ps); paint(dc); EndPaint(w, &ps); return 0; }
    case WM_ERASEBKGND: return 1;
    case WM_STUB: InvalidateRect(w, nullptr, FALSE); return 0;
    case WM_MOUSEMOVE: {
        float x = (short)LOWORD(lp), y = (short)HIWORD(lp);
        int h = g_btn[0].Contains(x, y) ? 0 : g_btn[1].Contains(x, y) ? 1 : -1;
        if (h != g_hot) { g_hot = h; InvalidateRect(w, nullptr, FALSE); }
        SetCursor(LoadCursorW(nullptr, h >= 0 ? IDC_HAND : IDC_ARROW));
        TRACKMOUSEEVENT t = {sizeof(t), TME_LEAVE, w, 0}; TrackMouseEvent(&t);
        return 0;
    }
    case WM_SETCURSOR: if (LOWORD(lp) == HTCLIENT) return TRUE; break;
    case WM_MOUSELEAVE: g_hot = -1; InvalidateRect(w, nullptr, FALSE); return 0;
    case WM_LBUTTONUP: {
        LONG st = g_state;
        if (g_hot == 0 && st == ST_ERR) start();
        else if (g_hot == 1 && st == ST_ERR) ShellExecuteW(nullptr, L"open", FULL_PAGE, nullptr, nullptr, SW_SHOWNORMAL);
        else if (g_hot == 1) { InterlockedExchange(&g_cancel, 1); DestroyWindow(w); }
        return 0;
    }
    case WM_CLOSE: InterlockedExchange(&g_cancel, 1); DestroyWindow(w); return 0;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(w, m, wp, lp);
}
static Bitmap* loadPng(int id) {
    HRSRC r = FindResourceW(g_inst, MAKEINTRESOURCEW(id), (LPCWSTR)RT_RCDATA);
    HGLOBAL gl = r ? LoadResource(g_inst, r) : nullptr;
    if (!gl) return nullptr;
    IStream* st = SHCreateMemStream((const BYTE*)LockResource(gl), SizeofResource(g_inst, r));
    if (!st) return nullptr;
    Bitmap* b = Bitmap::FromStream(st);
    st->Release();
    return b;
}
int WINAPI wWinMain(HINSTANCE hi, HINSTANCE, LPWSTR, int) {
    g_inst = hi;
    SetProcessDPIAware();
    LANGID lid = PRIMARYLANGID(GetUserDefaultUILanguage());
    g_lang = lid == LANG_RUSSIAN || lid == LANG_UKRAINIAN || lid == LANG_BELARUSIAN || lid == LANG_KAZAK ? 0 : lid == LANG_GERMAN ? 1 : 2;
    GdiplusStartupInput gsi; ULONG_PTR tok; GdiplusStartup(&tok, &gsi, nullptr);
    g_logo = loadPng(2);
    HDC sdc = GetDC(nullptr); g_k = GetDeviceCaps(sdc, LOGPIXELSY) / 96.0f; ReleaseDC(nullptr, sdc);
    WNDCLASSEXW wc = {sizeof(wc)}; wc.lpfnWndProc = wndProc; wc.hInstance = hi; wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = LoadIconW(hi, MAKEINTRESOURCEW(1)); wc.hIconSm = wc.hIcon; wc.lpszClassName = L"LockstepWebSetup";
    RegisterClassExW(&wc);
    RECT rc = {0, 0, (LONG)(W * g_k), (LONG)(H * g_k)};
    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    AdjustWindowRect(&rc, style, FALSE);
    int ww = rc.right - rc.left, hh = rc.bottom - rc.top;
    g_wnd = CreateWindowExW(0, wc.lpszClassName, tr(L"Установка Lockstep", L"Lockstep-Installation", L"Lockstep Setup"), style,
                            (GetSystemMetrics(SM_CXSCREEN) - ww) / 2, (GetSystemMetrics(SM_CYSCREEN) - hh) / 2, ww, hh, nullptr, nullptr, hi, nullptr);
    BOOL dark = TRUE; DwmSetWindowAttribute(g_wnd, 20, &dark, sizeof(dark));  // тёмный заголовок окна (Windows 10 20H1+ и 11)
    ShowWindow(g_wnd, SW_SHOWNORMAL);
    start();
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    delete g_logo;
    GdiplusShutdown(tok);
    return 0;
}
