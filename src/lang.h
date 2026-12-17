// Перевод интерфейса. Ключ - русская строка из кода, значение - перевод.
// T() применяется там, где текст выводится на экран, поэтому в коде строки остаются русскими.
// g_lang: индекс в таблице LANGS (0 - русский). Порядок менять нельзя: индекс пишется в config.ini [overlay] lang.
// Нет перевода строки в выбранном языке - берётся английский, нет и там - остаётся русская.
#pragma once
#include <string>
#include <unordered_map>

static const wchar_t* const LANG_EN[][2] = {
#include "lang_en.inc"
};
static const wchar_t* const LANG_DE[][2] = {
#include "lang_de.inc"
};
static const wchar_t* const LANG_UK[][2] = {
#include "lang_uk.inc"
};
static const wchar_t* const LANG_BE[][2] = {
#include "lang_be.inc"
};
static const wchar_t* const LANG_PL[][2] = {
#include "lang_pl.inc"
};
static const wchar_t* const LANG_ES[][2] = {
#include "lang_es.inc"
};
static const wchar_t* const LANG_PT[][2] = {
#include "lang_pt.inc"
};
static const wchar_t* const LANG_FR[][2] = {
#include "lang_fr.inc"
};
static const wchar_t* const LANG_TR[][2] = {
#include "lang_tr.inc"
};
static const wchar_t* const LANG_IT[][2] = {
#include "lang_it.inc"
};
static const wchar_t* const LANG_CS[][2] = {
#include "lang_cs.inc"
};

struct LangInfo { const char* code; const wchar_t* name; const wchar_t* const (*tbl)[2]; size_t n; };
#define LS_LT(a) (a), (sizeof(a) / sizeof((a)[0]))
static const LangInfo LANGS[] = {
    { "ru",    L"Русский",            nullptr,  0 },
    { "en",    L"English",            LS_LT(LANG_EN) },
    { "de",    L"Deutsch",            LS_LT(LANG_DE) },
    { "uk",    L"Українська",         LS_LT(LANG_UK) },
    { "be",    L"Беларуская",         LS_LT(LANG_BE) },
    { "pl",    L"Polski",             LS_LT(LANG_PL) },
    { "es",    L"Español",            LS_LT(LANG_ES) },
    { "pt-BR", L"Português (Brasil)", LS_LT(LANG_PT) },
    { "fr",    L"Français",           LS_LT(LANG_FR) },
    { "tr",    L"Türkçe",             LS_LT(LANG_TR) },
    { "it",    L"Italiano",           LS_LT(LANG_IT) },
    { "cs",    L"Čeština",            LS_LT(LANG_CS) },
};
static const int LANG_COUNT = (int)(sizeof(LANGS) / sizeof(LANGS[0]));

static std::unordered_map<std::wstring, const wchar_t*>* langMap(int idx) {
    static std::unordered_map<std::wstring, const wchar_t*>* m[LANG_COUNT] = {};
    if (idx <= 0 || idx >= LANG_COUNT || !LANGS[idx].tbl) return nullptr;
    if (!m[idx]) {
        auto* mm = new std::unordered_map<std::wstring, const wchar_t*>();
        for (size_t i = 0; i < LANGS[idx].n; i++) (*mm)[LANGS[idx].tbl[i][0]] = LANGS[idx].tbl[i][1];
        m[idx] = mm;
    }
    return m[idx];
}

static const wchar_t* T(const wchar_t* s) {
    if (!s || g_lang == 0 || !s[0]) return s;
    if (g_lang > 0 && g_lang < LANG_COUNT) {
        auto* m = langMap(g_lang);
        if (m) { auto it = m->find(s); if (it != m->end() && it->second && it->second[0]) return it->second; }
    }
    if (g_lang != 1) {  // фоллбэк на английский
        auto* en = langMap(1);
        if (en) { auto it = en->find(s); if (it != en->end() && it->second && it->second[0]) return it->second; }
    }
    return s;
}
// тексты с сервера (он пишет по-русски): точное совпадение - T(), иначе шаблоны с подстановкой (%1, %2)
static const wchar_t* const LANG_SRV[][3] = {
#include "lang_srv.inc"
};
static bool srvMatch(const std::wstring& pat, const std::wstring& s, std::wstring cap[3]) {
    // шаблон: куски текста и %1/%2 между ними; подстановка - самая короткая, кроме последней (до конца строки)
    size_t pi = 0, si = 0;
    while (pi < pat.size()) {
        if (pat[pi] == L'%' && pi + 1 < pat.size() && pat[pi + 1] >= L'1' && pat[pi + 1] <= L'2') {
            int n = pat[pi + 1] - L'1';
            pi += 2;
            size_t nx = pat.find(L'%', pi);
            std::wstring lit = pat.substr(pi, nx == std::wstring::npos ? std::wstring::npos : nx - pi);
            size_t at;
            if (lit.empty()) at = s.size();
            else if (nx == std::wstring::npos) { if (s.size() < lit.size() + si || s.compare(s.size() - lit.size(), lit.size(), lit)) return false; at = s.size() - lit.size(); }
            else { at = s.find(lit, si); if (at == std::wstring::npos) return false; }
            if (at <= si) return false;
            cap[n] = s.substr(si, at - si);
            si = at;
        } else {
            size_t nx = pat.find(L'%', pi);
            std::wstring lit = pat.substr(pi, nx == std::wstring::npos ? std::wstring::npos : nx - pi);
            if (s.compare(si, lit.size(), lit)) return false;
            si += lit.size(); pi += lit.size();
            if (nx == std::wstring::npos) break;
        }
    }
    return si == s.size();
}
static std::wstring srvT(const std::wstring& s) {
    if (g_lang == 0 || s.empty()) return s;
    const wchar_t* t = T(s.c_str());
    if (t != s.c_str()) return t;
    static const std::wstring chg = L"Настройки изменены: ";
    if (!s.compare(0, chg.size(), chg)) {  // список изменений через запятую
        std::wstring out = T(chg.c_str()), rest = s.substr(chg.size());
        size_t p = 0;
        while (p <= rest.size()) {
            size_t c = rest.find(L", ", p);
            std::wstring part = rest.substr(p, c == std::wstring::npos ? std::wstring::npos : c - p);
            out += srvT(part);
            if (c == std::wstring::npos) break;
            out += L", "; p = c + 2;
        }
        return out;
    }
    for (const auto& e : LANG_SRV) {
        std::wstring cap[3];
        if (!srvMatch(e[0], s, cap)) continue;
        std::wstring r = e[g_lang == 2 ? 2 : 1], o;  // шаблоны сервера пока только EN/DE, прочие языки - английский
        for (size_t i = 0; i < r.size(); ++i) {
            if (r[i] == L'%' && i + 1 < r.size() && (r[i + 1] == L'1' || r[i + 1] == L'2')) { o += cap[r[i + 1] - L'1']; ++i; }
            else o += r[i];
        }
        return o;
    }
    return s;
}
// код языка для сервера и журналов
static const char* langCode() { return (g_lang >= 0 && g_lang < LANG_COUNT) ? LANGS[g_lang].code : "ru"; }
