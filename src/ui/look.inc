// стили элементов оверлея
// Каждый элемент оверлея можно настроить: текст, шрифт, размер, жирный/курсив и цвет (с прозрачностью).

enum {
    E_TITLE, E_BY, E_HINT, E_DIGITS, E_TENTHS, E_STATUS, E_START,
    E_FR_NICK, E_FR_STAT, E_FR_HEAD,  // оверлей друзей (панель поверх игры)
    E_FL_NICK, E_FL_STAT, E_FL_HEAD,  // список друзей (окно "Друзья")
    E_CD_DIGITS, E_CD_TENTHS, E_CD_STATUS, E_TEXT_COUNT,  // обратный отсчёт (экран оверлея)
    E_BG = E_TEXT_COUNT, E_BORDER, E_BAR, E_TRACK, E_WARN, E_GO, E_ST1, E_ST2, E_ST3, E_ST4, E_GEAR, E_FRBTN,
    E_FR_BG, E_FR_BORDER, E_FR_SAME, E_FR_KOBORDER, E_FR_KOBG, E_FR_KOHEART, E_FR_HP, E_FR_ARMOR, E_FL_BG, E_FL_SAME,
    E_CD_BAR, E_CD_TRACK, E_CD_WARN, E_CD_GO, E_CD_BTN, E_COUNT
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
    {L"cddigits", L"Секунды", nullptr, 54, 1, 1, L"Большие цифры обратного отсчёта. Пока не настроены - как у таймера."},
    {L"cdtenths", L"Десятые доли", nullptr, 21, 1, 1, L"Десятые доли секунды справа. Пока не настроены - как у таймера."},
    {L"cdstatus", L"Строка состояния", nullptr, 10.5f, 0, 0, L"Строка под полосой: кто ведёт отсчёт, \"Запуск...\", \"Старт!\" и сочетание для старта."},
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
    {L"cdbar", L"Полоса отсчёта", nullptr, 0, 0, 0, L"Заполнение полосы - сколько осталось. Пока не настроена - как полоса минуты у таймера."},
    {L"cdtrack", L"Дорожка полосы", nullptr, 0, 0, 0, L"Фон под полосой отсчёта. Пока не настроена - как у таймера."},
    {L"cdwarn", L"Цвет \"готовься\"", nullptr, 0, 0, 0, L"Цвет цифр и полосы на последних 5 секундах. Пока не настроен - как у таймера."},
    {L"cdgo", L"Цвет \"старт\"", nullptr, 0, 0, 0, L"Цвет нуля, полосы и надписи \"Старт!\". Пока не настроен - как \"жми\" у таймера."},
    {L"cdbtn", L"Кнопка отсчёта", nullptr, 0, 0, 0, L"Значок-секундомер на оверлее - переключает таймер и обратный отсчёт. Виден, когда оверлей откреплён."},
};
// раздел настройки элемента: 0 - оверлей таймера, 1 - оверлей друзей (панель поверх игры), 2 - список друзей (окно),
// 3 - обратный отсчёт
static const int LOOK_SECS = 4;
static int elSec(int e) {
    if ((e >= E_CD_DIGITS && e <= E_CD_STATUS) || (e >= E_CD_BAR && e <= E_CD_BTN)) return 3;
    if ((e >= E_FR_NICK && e <= E_FR_HEAD) || (e >= E_FR_BG && e <= E_FR_ARMOR)) return 1;
    if ((e >= E_FL_NICK && e <= E_FL_HEAD) || e == E_FL_BG || e == E_FL_SAME) return 2;
    return 0;
}

// точное соответствие элементов таймера и обратного отсчёта (одинаковые по смыслу): перенос кода стиля
// между этими разделами идет по ним, а не по общим ролям, и ненастроенный элемент отсчёта выглядит как у таймера
static int elTwin(int e) {
    static const int P[][2] = {{E_DIGITS, E_CD_DIGITS}, {E_TENTHS, E_CD_TENTHS}, {E_START, E_CD_STATUS}, {E_BAR, E_CD_BAR},
                               {E_TRACK, E_CD_TRACK}, {E_WARN, E_CD_WARN}, {E_GO, E_CD_GO}, {E_FRBTN, E_CD_BTN}};
    for (auto& p : P) { if (p[0] == e) return p[1]; if (p[1] == e) return p[0]; }
    return -1;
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

static Color lookColor(int e);
static Color lookDefault(int e) {
    if (elSec(e) == 3) { int t = elTwin(e); if (t >= 0) return lookColor(t); }  // обратный отсчёт: как у таймера
    const Pal& P = elSec(e) == 2 ? pal() : ovPal();  // оверлеи - своя палитра (тема только при «Тема на оверлеях»), окно "Друзья" - тема окон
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

// «Тема на оверлеях»: фон и рамка оверлеев берутся из темы, даже если свои заданы; свои не стираются и вернутся при выключении
static bool ovThemed(int e) {
    if (!cfg.themeOv) return false;
    int b = elSec(e) == 3 && elTwin(e) >= 0 ? elTwin(e) : e;
    return b == E_BG || b == E_BORDER || b == E_FR_BG || b == E_FR_BORDER;
}
static bool lookOwn(int e) { return g_look[e].hasColor && !ovThemed(e); }  // свой цвет, если «Тема и на оверлеях» его не перекрывает
static Color lookColor(int e) { return g_look[e].hasColor && !ovThemed(e) ? Color(g_look[e].color) : lookDefault(e); }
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
static bool isTextElem(int e) { return e < E_TEXT_COUNT; }
static int elRole(int e) {
    switch (e) {
    case E_DIGITS: case E_TENTHS: case E_FR_NICK: case E_FL_NICK: case E_CD_DIGITS: case E_CD_TENTHS: return R_MAIN;
    case E_HINT: case E_START: case E_FR_STAT: case E_FL_STAT: case E_CD_STATUS: return R_SUB;
    case E_FR_HEAD: case E_FL_HEAD: return R_HEAD;
    case E_BG: case E_FR_BG: case E_FL_BG: return R_BG;
    case E_BORDER: case E_FR_BORDER: return R_BORDER;
    case E_FR_SAME: case E_FL_SAME: return R_SAME;
    }
    return R_NONE;  // название, подпись, статус NTP, полосы, цвета "готовься"/"жми", нокаут - только свои
}
static void styleAdapt(const bool* has) {
    bool secHas[LOOK_SECS] = {};
    for (int e = 0; e < E_COUNT; ++e)
        if (has[e] && e != E_TITLE && e != E_BY) secHas[elSec(e)] = true;
    // откуда брать для пустого раздела: оверлей друзей и список друзей похожи - сначала друг из друга
    // обратный отсчёт без своих настроек и так выглядит как таймер - его не заполняем (иначе перестанет следовать за таймером)
    static const int pref[LOOK_SECS][3] = {{3, 1, 2}, {2, 0, 3}, {1, 0, 3}, {0, 1, 2}};
    for (int t = 0; t < LOOK_SECS; ++t) {
        if (secHas[t] || t == 3) continue;
        int src = -1;
        for (int i = 0; i < 3 && src < 0; ++i)
            if (secHas[pref[t][i]]) src = pref[t][i];
        if (src < 0) continue;
        auto find = [&](int role) {
            for (int e = 0; e < E_COUNT; ++e)
                if (has[e] && elSec(e) == src && elRole(e) == role) return e;
            return -1;
        };
        for (int e = 0; e < E_COUNT; ++e) {
            int r = elRole(e), tw = elTwin(e);
            bool twin = tw >= 0 && elSec(tw) == src && has[tw];
            if (elSec(e) != t || (r == R_NONE && !twin)) continue;
            int from = twin ? tw : find(r);  // таймер <-> отсчёт: точно своему двойнику
            if (from < 0 && r == R_HEAD) from = find(R_SUB);  // у таймера нет заголовка - берем второстепенный текст
            if (from < 0 && (r == R_HEAD || r == R_SUB)) from = find(R_MAIN);
            if (from < 0) continue;
            const Look& a = g_look[from];
            Look& l = g_look[e];
            bool text = isTextElem(e);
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
        if (!wcsncmp(line, L"#sec\t", 5)) { srcSec = _wtoi(line + 5); if (srcSec < 0 || srcSec >= LOOK_SECS) srcSec = -1; continue; }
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
        int r = elRole(e), tw = elTwin(e);
        bool twin = tw >= 0 && elSec(tw) == srcSec;  // таймер <-> отсчёт: элемент к своему двойнику (секунды к секундам, десятые к десятым)
        if (elSec(e) != targetSec || (r == R_NONE && !twin)) continue;
        int from = twin ? (has[tw] ? tw : -1) : find(r);
        if (!twin && from < 0 && r == R_HEAD) from = find(R_SUB);  // у таймера нет заголовка - второстепенный текст
        if (from < 0) continue;
        bool text = isTextElem(e);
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

// анимация секунды старта / нуля отсчёта: «Сияние снизу» - мягкий зелёный свет поднимается от нижнего края
static ULONGLONG g_goFlashStart = 0;
static const int GO_FLASH_MS = 1300;

static void drawGoFlash(Graphics& g, GraphicsPath& card, ULONGLONG now) {
    if (!g_goFlashStart || now - g_goFlashStart >= (ULONGLONG)GO_FLASH_MS) return;
    float t = (float)(now - g_goFlashStart) / GO_FLASH_MS;
    if (t < 0) t = 0; else if (t > 1) t = 1;
    float k = sinf(t * 3.14159265f);  // плавно 0 -> 1 -> 0
    Color go = lookColor(E_GO);
    Region old; g.GetClip(&old); g.SetClip(&card);
    // сияние снизу: яркий градиент от нижнего края вверх почти на три четверти карточки
    REAL top = (REAL)H * 0.26f;
    LinearGradientBrush lg(PointF(0, (REAL)H + 1), PointF(0, top), withA(go, (BYTE)lround(k * 160)), withA(go, 0));
    lg.SetWrapMode(WrapModeClamp);
    g.FillRectangle(&lg, 0.0f, top, (REAL)W, (REAL)H - top);
    // яркая мягкая полоса у самого низа
    for (int q = 3; q >= 1; --q) {
        REAL hh = X(9) * q;
        LinearGradientBrush eg(PointF(0, (REAL)H), PointF(0, (REAL)H - hh), withA(go, (BYTE)lround(k * 70)), withA(go, 0));
        eg.SetWrapMode(WrapModeClamp);
        g.FillRectangle(&eg, 0.0f, (REAL)H - hh, (REAL)W, hh);
    }
    // блум под цифрами (хорошо заметный)
    GraphicsPath gp;
    gp.AddEllipse((REAL)W * 0.10f, (REAL)H * 0.08f, (REAL)W * 0.80f, (REAL)H * 1.0f);
    PathGradientBrush pg(&gp);
    pg.SetCenterColor(withA(go, (BYTE)lround(k * 60)));
    Color e2 = withA(go, 0); INT nn = 1; pg.SetSurroundColors(&e2, &nn);
    g.FillPath(&pg, &gp);
    // короткий всплеск «GO» поверх цифр (в режиме таймера; на экране отсчёта «GO» уже стоит как цифра)
    if (!g_cdShow) {
        float gt = t / 0.70f;  // живёт первые 70% вспышки
        if (gt < 1.0f) {
            float ga = sinf((gt < 1.0f ? gt : 1.0f) * 3.14159265f);                      // прозрачность 0 -> 1 -> 0
            float s = gt < 0.40f ? 0.70f + 0.45f * (gt / 0.40f) : 1.15f - 0.15f * ((gt - 0.40f) / 0.60f);  // пружинка 0.7 -> 1.15 -> 1.0
            REAL cx = (REAL)W / 2, cy = (REAL)H * 0.45f, fh = X(40) * s;
            GraphicsPath hb; hb.AddEllipse(cx - fh * 1.3f, cy - fh * 0.95f, fh * 2.6f, fh * 1.9f);  // мягкий ореол за текстом
            PathGradientBrush hg(&hb); hg.SetCenterColor(withA(go, (BYTE)lround(ga * 120)));
            Color he = withA(go, 0); INT hn = 1; hg.SetSurroundColors(&he, &hn); g.FillPath(&hg, &hb);
            Font gof(g_ffSemi, fh, g_semiStyle, UnitPixel);
            StringFormat sf; sf.SetAlignment(StringAlignmentCenter); sf.SetLineAlignment(StringAlignmentCenter);
            RectF box(0, cy - fh, (REAL)W, fh * 2);
            SolidBrush gl(withA(go, (BYTE)lround(ga * 130)));  // подсветка цветом акцента
            for (int d2 = 2; d2 >= 1; --d2) { RectF b2(box.X, box.Y + X(d2), box.Width, box.Height); g.DrawString(L"GO", -1, &gof, b2, &sf, &gl); }
            SolidBrush tb(Color((BYTE)lround(ga * 240), 255, 255, 255));  // яркий белый «GO»
            g.DrawString(L"GO", -1, &gof, box, &sf, &tb);
        }
    }
    g.SetClip(&old);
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

