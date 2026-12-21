// --- обратная связь ---
// Окно: никнейм, категория (список), тема, текст - все обязательны. Отправка на сервер статистики (POST /fb).
static const wchar_t* const FB_CATS[] = {L"Предложение по улучшению", L"Ошибка в работе программы", L"Вопрос",
                                         L"Внешний вид и интерфейс", L"Звуки и уведомления", L"Другое",
                                         L"Обжалование наказания"};
static const int FB_NCATS = 7;
static const int FB_CAT_APPEAL = 6;  // «Обжалование наказания»: тема = причина блокировки (из сервера), под ней дата блокировки
// жалоба на игрока (12.12): то же окно, другие подписи и причины, отправка в /a/report от имени аккаунта
static const wchar_t* const REP_CATS[] = {L"Оскорбления или травля", L"Читы или нечестная игра", L"Спам или реклама",
                                          L"Обман или мошенничество", L"Неприемлемый ник, аватар или баннер", L"Другое"};
static bool g_fbRep = false;
static std::wstring g_fbRepId, g_fbRepNick;
static int apiCall(const wchar_t* method, const wchar_t* path, const std::string& body, std::string* out, bool auth);
static HWND g_fb, g_fbNick, g_fbCat, g_fbSubj, g_fbText, g_fbContact;
static bool g_fbDone = false, g_fbSending = false;
static const wchar_t* g_fbErr[5];
static wchar_t g_fbStatus[160];
static bool g_fbStatusBad = false;
static int g_fbHover = 0;
static ULONGLONG g_fbLastSent = 0;
static const int FB_W = 520, FB_H = 716;
enum { WM_FB_SENT = WM_APP + 20, WM_FB_PROG = WM_APP + 21, WM_FB_FOCUS = WM_APP + 22 };
static RectF fbBtn(int b) {
    return b == 2 ? RectF(PS(FB_W - 24 - 120 - 12 - 150), PS(FB_H - 24 - 38), PS(150), PS(38))  // «Отправить» слева, «Отмена» справа
                  : RectF(PS(FB_W - 24 - 120), PS(FB_H - 24 - 38), PS(120), PS(38));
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
    case WM_SIZE: {  // скруглённое окно: квадратные углы (другого цвета, чем фон под полем) больше не видны
        RECT rc; GetClientRect(w, &rc);
        int rr = (int)(dS(d, d->settings ? 7 : 8) * 2) + 1;
        SetWindowRgn(w, CreateRoundRectRgn(0, 0, rc.right + 1, rc.bottom + 1, rr, rr), TRUE);
        break;
    }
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
            if (!IsWindowEnabled(w)) {  // выбор закреплён (обжалование из окна блокировки) - замок вместо стрелки
                REAL lx = (REAL)rc.right - dS(d, 18), ly = (REAL)rc.bottom / 2;
                Pen lp(withA(P.muted, 200), dS(d, 1.4f));
                g.DrawArc(&lp, lx - dS(d, 3.5f), ly - dS(d, 7), dS(d, 7), dS(d, 7), 180, 180);
                fillRound(g, withA(P.muted, 200), RectF(lx - dS(d, 5), ly - dS(d, 3), dS(d, 10), dS(d, 8)), dS(d, 1.5f));
            } else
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
static const wchar_t* fbCatLabel(int i) { return T(g_fbRep ? REP_CATS[i] : FB_CATS[i]); }
static bool fbAppeal() { return !g_fbRep && g_fbDrop.sel == FB_CAT_APPEAL; }
// причина блокировки известна (сервер прислал) - поле «Причина блокировки» заполнено и только для чтения
static bool fbAppealLocked() { return fbAppeal() && g_banReason[0]; }
static bool g_fbSubjAuto = false;  // текст темы подставлен программой (при смене категории - убрать)
static void fbApplyCat() {
    if (!g_fbSubj) return;
    bool lock = fbAppealLocked();
    if (lock) {
        SetWindowTextW(g_fbSubj, g_banReason);
        g_fbSubjAuto = true;
    } else if (g_fbSubjAuto) {
        SetWindowTextW(g_fbSubj, L"");
        g_fbSubjAuto = false;
    }
    SendMessageW(g_fbSubj, EM_SETREADONLY, lock, 0);
    SetWindowPos(g_fbSubj, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);  // перерисовать крестик очистки
    LONG_PTR st = GetWindowLongPtrW(g_fbSubj, GWL_STYLE);
    SetWindowLongPtrW(g_fbSubj, GWL_STYLE, lock ? st & ~WS_TABSTOP : st | WS_TABSTOP);
}
// дата и время блокировки в местном времени; пусто - не знаем
static std::wstring fbBanAt() {
    if (g_banAt <= 0) return L"";
    ULONGLONG ft = (ULONGLONG)g_banAt * 10000ULL + 116444736000000000ULL;
    FILETIME fu = {(DWORD)ft, (DWORD)(ft >> 32)}, fl;
    SYSTEMTIME st;
    FileTimeToLocalFileTime(&fu, &fl);
    FileTimeToSystemTime(&fl, &st);
    wchar_t b[64];
    swprintf(b, 64, L"%02d.%02d.%04d %02d:%02d", st.wDay, st.wMonth, st.wYear, st.wHour, st.wMinute);
    return b;
}
static void fbCatChanged(int) {
    fbApplyCat();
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
    g_fbErr[0] = g_fbRep ? nullptr : checkNick(k);
    g_fbErr[1] = (g_fbDrop.sel + 1) <= 0 ? T(g_fbRep ? L"Выберите причину" : L"Выберите категорию") : nullptr;
    GetWindowTextW(g_fbSubj, subj, 128);
    profileClean(subj);
    int ns = (int)wcslen(subj);
    if (fbAppealLocked()) g_fbErr[2] = nullptr;
    else if (fbAppeal()) g_fbErr[2] = ns == 0 ? T(L"Укажите причину блокировки") : nullptr;
    else g_fbErr[2] = ns == 0 ? T(L"Укажите тему") : ns < 5 ? T(L"Тема: минимум 5 символов") : ns > 80 ? T(L"Тема: максимум 80 символов")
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
    g_fbErr[4] = nc > 0 && nc < 3 ? T(g_fbRep ? L"Ссылка: минимум 3 символа" : L"Контакт: минимум 3 символа") : nullptr;  // поле необязательное
}
static bool fbValid() { return !g_fbErr[0] && !g_fbErr[1] && !g_fbErr[2] && !g_fbErr[3] && !g_fbErr[4]; }

struct FbJob { std::string body; HWND w; std::vector<std::pair<std::wstring, std::string>> files; bool rep = false; };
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
        if (j->rep) {  // жалоба: от имени аккаунта
            std::string out;
            code = apiCall(L"POST", L"/a/report", j->body + (ids.empty() ? "" : ",\"f\":[" + ids + "]") + "}", &out, true);
            logLine(L"жалоба: отправка -> %d", code);
        } else {
            swprintf(full, 1200, L"%ls/fb", g_statsUrl);
            code = httpPost(full, j->body + (ids.empty() ? "" : ",\"f\":[" + ids + "]") + "}", nullptr, 8000);
            logLine(L"обратная связь: отправка -> %d", code);
        }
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
                "\",\"l\":\"" + (cfg.lang == 2 ? "de" : cfg.lang ? "en" : "ru") + "\"" + (g_banAppeal ? ",\"ap\":1" : "") + fpJson();  // "}" и список вложений - в потоке
    if (g_fbRep) {
        job->rep = true;
        job->body = "{\"to\":\"" + j8(g_fbRepId) + "\",\"c\":" + std::to_string(cat) + ",\"s\":\"" + j8(sb) + "\",\"t\":\"" + j8(get(g_fbText)) +
                    "\",\"m\":\"" + j8(ct) + "\",\"id\":\"" + j8(g_statsId) + "\",\"d\":\"" + j8(g_deviceId) + "\"";
    }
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
            { RECT crc; GetClientRect(w, &crc); if (P.dark) drawAuroraBg(g, crc.right, crc.bottom); else drawAppBg(g, crc.right, crc.bottom, P); }
            Font fh(g_ffSemi, PS(19), g_semiStyle, UnitPixel), fb(g_ffUI, PS(13.5f), FontStyleRegular, UnitPixel),
                fl(g_ffSemi, PS(12.5f), g_semiStyle, UnitPixel), fbtn(g_ffSemi, PS(13.5f), g_semiStyle, UnitPixel),
                fe(g_ffUI, PS(12.5f), FontStyleRegular, UnitPixel);
            dlgChrome(g, P, FB_W, FB_H, true, g_fbHover == 3);
            drawLogo(g, PS(24), PS(22), PS(36));
            drawTextIn(g, T(g_fbRep ? L"Жалоба на игрока" : L"Обратная связь"), &fh, P.text, RectF(PS(72), PS(20), PS(400), PS(26)));
            drawTextWrap(g, T(g_fbRep ? L"Жалобу увидит только администрация, игрок не узнает, кто её отправил. Можно приложить снимки экрана."
                                      : L"Идеи, ошибки, вопросы - автор прочитает каждое сообщение. Поля со звездочкой обязательны."), &fb, P.muted,
                         RectF(PS(72), PS(46), PS(FB_W - 96), PS(44)));
            const wchar_t* labs[5] = {L"Никнейм (из аккаунта)", L"Категория *", fbAppeal() ? L"Причина блокировки" : L"Тема *", L"Обращение *",
                                     L"Связь с вами (необязательно)"};
            if (g_fbRep) { labs[0] = L"На кого"; labs[1] = L"Причина *"; labs[4] = L"Ссылка на видео (необязательно)"; }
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
                } else if (i == 2 && fbAppealLocked()) {  // причина блокировки - только для чтения, как ник
                    fillRound(g, P.chip, box, PS(8));
                    strokeRound(g, withA(P.chipEdge, 140), 1.0f, box, PS(8));
                } else if (i != 1) {  // у списка своя рамка
                    fillRound(g, P.chip, box, PS(8));
                    strokeRound(g, bad ? P.bad : (GetFocus() == eds[i] ? P.accent : P.chipEdge), bad || GetFocus() == eds[i] ? 1.5f : 1.0f, box, PS(8));
                }
                REAL ey = y + PS(20) + bh + PS(3);
                if (i == 2 && fbAppealLocked()) {  // под причиной - когда заблокировали
                    std::wstring at = fbBanAt();
                    if (!at.empty()) drawTextFit(g, (std::wstring(T(L"Дата и время блокировки: ")) + at).c_str(), &fe, P.muted,
                                                 RectF(box.X + PS(2), ey, box.Width - PS(2), PS(18)), 0);
                } else if (g_fbErr[i]) drawTextFit(g, g_fbErr[i], &fe, bad ? P.bad : P.muted, RectF(box.X + PS(2), ey, i == 3 ? PS(FB_W - 140) : box.Width - PS(2), PS(18)), 0);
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
            premiumBtn(g, P, bs, PS(9), 1, g_fbHover == 1 ? 1.0f : 0.0f, Color(0xF6, 0x9E, 0x16, 0x1C));  // красная, как «Отмена» в настройках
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
    case WM_FB_FOCUS:
        if (IsWindow((HWND)wp)) SetFocus((HWND)wp);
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
            if (g_fbRep) appMessage(nullptr, T(L"Жалоба отправлена"), T(L"Спасибо. Администрация рассмотрит жалобу."), 5);
            else appMessage(nullptr, T(L"Обращение зарегистрировано"),
                       L"Ваше сообщение получено.\n\nСпасибо, что помогаете улучшать Lockstep.\nМы рассмотрим его и при необходимости свяжемся с вами.", 5);
            g_fbDone = true;
            DestroyWindow(w);
            return 0;
        }
        if (g_fbRep && wp == 429) { wcscpy(g_fbStatus, T(L"Жалоба на этого игрока уже отправлена недавно, или их слишком много за сутки")); g_fbStatusBad = true; InvalidateRect(w, nullptr, FALSE); return 0; }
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
        else if (fbBtn(1).Contains(x, y) || dlgCloseRect(FB_W).Contains(x, y)) { if (!g_fbSending) { g_fbDone = true; waClose(w); } }
        else { ReleaseCapture(); SendMessageW(w, WM_NCLBUTTONDOWN, HTCAPTION, 0); }
        return 0;
    }
    case WM_MOUSELEAVE:
        if (g_fbHover || g_fbAttHot >= 0) { g_fbHover = 0; g_fbAttHot = -1; InvalidateRect(w, nullptr, FALSE); }
        return 0;
    case WM_CLOSE:
        if (!g_fbSending) { g_fbDone = true; waClose(w); }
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
    // поле только для чтения (ник, причина блокировки) - заблокировано как список категории: ни курсора ввода, ни выделения, ни меню
    if (e != g_fbCat && (GetWindowLongW(e, GWL_STYLE) & ES_READONLY)) {
        switch (msg) {
        case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK: case WM_RBUTTONDOWN: case WM_RBUTTONUP: case WM_MBUTTONDOWN:
        case WM_CONTEXTMENU:
            return 0;
        case WM_SETCURSOR: SetCursor(LoadCursorW(nullptr, IDC_ARROW)); return TRUE;
        case WM_SETFOCUS: {  // попали Tab-ом или программно - сразу дальше, в «Обращение»
            HWND to = g_fbText && g_fbText != e ? g_fbText : g_fbContact;
            PostMessageW(g_fb, WM_FB_FOCUS, (WPARAM)to, 0);
            HideCaret(e);
            return 0;
        }
        }
    }
    if (msg == WM_KEYDOWN) {
        if (wp == VK_ESCAPE) { SendMessageW(g_fb, WM_CLOSE, 0, 0); return 0; }
        if (wp == VK_TAB) {
            HWND order[4] = {g_fbContact, g_fbCat, g_fbSubj, g_fbText};
            int i = 0;
            while (i < 4 && order[i] != e) ++i;
            int step = GetKeyState(VK_SHIFT) < 0 ? 3 : 1, j = (i + step) % 4;
            for (int k = 0; k < 4 && (!IsWindowEnabled(order[j]) || (order[j] != g_fbCat && (GetWindowLongW(order[j], GWL_STYLE) & ES_READONLY))); ++k)
                j = (j + step) % 4;  // заблокированные поля пропускаются
            SetFocus(order[j]);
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

static void showFeedbackDialog(HWND owner);
static void showReportDialog(HWND owner, const std::wstring& id, const std::wstring& nick) {
    if (g_fb) { SetForegroundWindow(g_fb); return; }
    g_fbRep = true; g_fbRepId = id; g_fbRepNick = nick;
    showFeedbackDialog(owner);
    g_fbRep = false;
}
static void showFeedbackDialog(HWND owner) {
    if (g_fb) {
        SetForegroundWindow(g_fb);
        return;
    }
    if (g_banFb && !g_banAppeal && !g_fbRep) {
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
    g_fb = CreateWindowExW(0, L"ArcSyncFeedback_horr1zzon", T(L"Lockstep - обратная связь"), style,
                           wa.left + (wa.right - wa.left - ww) / 2, wa.top + max(0L, (wa.bottom - wa.top - wh) / 2), ww, wh, owner,
                           nullptr, g_inst, nullptr);
    if (!g_fb) return;
    dlgFrame(g_fb, P);
    auto mkEdit = [&](int i, DWORD extra, const wchar_t* text, int limit) {
        RectF bx = fbBox(i);
        REAL y = bx.Y;
        bool multi = i == 3;
        int eh = (int)PS(20);
        {   // высота поля - не меньше высоты шрифта, иначе мигающий курсор в пустом поле обрезается
            HDC dc = GetDC(g_fb); HGDIOBJ of = SelectObject(dc, g_profFont); TEXTMETRICW tm; GetTextMetricsW(dc, &tm); SelectObject(dc, of); ReleaseDC(g_fb, dc);
            eh = max(eh, (int)tm.tmHeight + 2);
        }
        HWND ed = CreateWindowExW(0, L"EDIT", text, WS_CHILD | WS_VISIBLE | WS_TABSTOP | extra, (int)(bx.X + PS(12)),
                                  (int)(multi ? y + PS(8) : y + (PS(34) - eh) / 2), (int)(bx.Width - (i == 0 ? PS(40) : PS(24))),
                                  (int)(multi ? PS(FB_TEXT_H) - PS(16) : eh), g_fb, nullptr, g_inst, nullptr);
        SendMessageW(ed, WM_SETFONT, (WPARAM)g_profFont, TRUE);
        SendMessageW(ed, EM_LIMITTEXT, limit, 0);
        SetWindowSubclass(ed, fbEditProc, 2, 0);
        edMenu(ed);
        if (multi) SetWindowTheme(ed, P.dark ? L"DarkMode_Explorer" : nullptr, nullptr);
        return ed;
    };
    g_fbNick = mkEdit(0, ES_AUTOHSCROLL | ES_READONLY, g_fbRep ? g_fbRepNick.c_str() : g_profNick, 32);  // ник - из аккаунта, здесь не меняется
    SetWindowLongPtrW(g_fbNick, GWL_STYLE, GetWindowLongPtrW(g_fbNick, GWL_STYLE) & ~WS_TABSTOP);
    g_fbDrop = DropCtl{};
    g_fbDrop.count = g_fbRep ? 6 : FB_NCATS;
    g_fbDrop.sel = g_banAppeal && !g_fbRep ? FB_CAT_APPEAL : -1;  // из окна блокировки - сразу «Обжалование наказания», сменить нельзя
    g_fbDrop.label = fbCatLabel;
    g_fbDrop.placeholder = T(g_fbRep ? L"Выберите причину..." : L"Выберите категорию...");
    g_fbDrop.onChange = fbCatChanged;
    g_fbDrop.itemH = 36;
    g_fbDrop.maxVisible = 10;
    g_fbCat = dropCreate(&g_fbDrop, g_fb, (int)PS(24), (int)(PS(FB_Y[1]) + PS(20)), (int)PS(FB_W - 48), (int)PS(34), 0);
    SetWindowSubclass(g_fbCat, fbEditProc, 2, 0);
    g_fbSubj = mkEdit(2, ES_AUTOHSCROLL, L"", 80);
    g_fbText = mkEdit(3, ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN | WS_VSCROLL, L"", 2000);
    g_fbContact = mkEdit(4, ES_AUTOHSCROLL, L"", g_fbRep ? 300 : 100);
    g_fbSubjAuto = false;
    fbApplyCat();
    if (g_banAppeal && !g_fbRep) EnableWindow(g_fbCat, FALSE);
    SendMessageW(g_fbContact, EM_SETCUEBANNER, FALSE, (LPARAM)T(g_fbRep ? L"YouTube, Twitch или облако" : L"Telegram, Discord или e-mail"));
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
    waIn(g_fb);
    ShowWindow(g_fb, SW_SHOWNORMAL);
    SetForegroundWindow(g_fb);
    SetFocus(g_banAppeal && !g_fbRep ? g_fbText : g_fbCat);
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
    if (g_set) { settingsCollapseAll(); InvalidateRect(g_set, nullptr, FALSE); bringFront(g_set); return; }  // окно свёрнуто/живо - тоже сворачиваем списки при каждом открытии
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
    settingsCollapseAll();  // при каждом открытии настроек все раскрывающиеся списки свёрнуты
    syncHsvFrom(lookColor(g_selEl).GetValue());

    // системная шапка убрана (WM_NCCALCSIZE): окно целиком - наша клиентская область, кнопки окна рисуем сами,
    // а тень, скругление и анимация сворачивания остаются от DWM
    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN;
    DWORD ex = 0;  // обычное окно: не поверх других программ (11.12)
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
    g_edKeys = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | ES_AUTOHSCROLL | WS_TABSTOP, 0, 0, 10, 10, g_set,
                               (HMENU)(INT_PTR)IDC_EDKEYS, g_inst, nullptr);
    edMenu(g_edKeys);
    g_edNum = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | ES_NUMBER | ES_RIGHT | ES_AUTOHSCROLL, 0, 0, 10, 10, g_set,
                              (HMENU)(INT_PTR)IDC_EDNUM, g_inst, nullptr);
    SendMessageW(g_edNum, WM_SETFONT, (WPARAM)g_ctlFont, TRUE);
    SendMessageW(g_edNum, EM_LIMITTEXT, 3, 0);
    SetWindowSubclass(g_edNum, numEditProc, 9, 0);
    SendMessageW(g_edKeys, WM_SETFONT, (WPARAM)g_ctlFont, TRUE);
    SendMessageW(g_edKeys, EM_LIMITTEXT, 40, 0);
    SendMessageW(g_edKeys, EM_SETCUEBANNER, TRUE, (LPARAM)T(L"Найти действие"));
    g_edSearch = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | ES_AUTOHSCROLL | WS_TABSTOP, 0, 0, 10, 10, g_set,
                                 (HMENU)(INT_PTR)IDC_EDSEARCH, g_inst, nullptr);
    edMenu(g_edSearch);
    SendMessageW(g_edSearch, WM_SETFONT, (WPARAM)g_ctlFont, TRUE);
    SendMessageW(g_edSearch, EM_LIMITTEXT, 40, 0);
    SendMessageW(g_edSearch, EM_SETCUEBANNER, TRUE, (LPARAM)T(L"Поиск по настройкам"));
    SetWindowTextW(g_edSearch, L"");  // при каждом открытии поиск пуст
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
    waIn(g_set);
    ShowWindow(g_set, SW_SHOWNORMAL);
    bringFront(g_set);
}

// действия

