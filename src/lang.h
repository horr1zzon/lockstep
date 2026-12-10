// Перевод интерфейса. Ключ - русская строка из кода, значение - перевод.
// T() применяется там, где текст выводится на экран, поэтому в коде строки остаются русскими.
// g_lang: 0 - русский, 1 - English, 2 - Deutsch. Нет немецкого перевода - берется английский.
#pragma once
#include <string>
#include <unordered_map>

static const wchar_t* const LANG_EN[][2] = {
#include "lang_en.inc"
};
static const wchar_t* const LANG_DE[][2] = {
#include "lang_de.inc"
};

static const wchar_t* T(const wchar_t* s) {
    if (!s || g_lang == 0 || !s[0]) return s;
    static std::unordered_map<std::wstring, const wchar_t*>* en = nullptr;
    static std::unordered_map<std::wstring, const wchar_t*>* de = nullptr;
    if (!en) {
        en = new std::unordered_map<std::wstring, const wchar_t*>();
        for (const auto& e : LANG_EN) (*en)[e[0]] = e[1];
        de = new std::unordered_map<std::wstring, const wchar_t*>();
        for (const auto& e : LANG_DE) (*de)[e[0]] = e[1];
    }
    if (g_lang == 2) {
        auto it = de->find(s);
        if (it != de->end()) return it->second;
    }
    auto it = en->find(s);
    return it == en->end() ? s : it->second;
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
        std::wstring r = e[g_lang == 2 ? 2 : 1], o;
        for (size_t i = 0; i < r.size(); ++i) {
            if (r[i] == L'%' && i + 1 < r.size() && (r[i + 1] == L'1' || r[i + 1] == L'2')) { o += cap[r[i + 1] - L'1']; ++i; }
            else o += r[i];
        }
        return o;
    }
    return s;
}
// код языка для сервера и журналов
static const char* langCode() { return g_lang == 2 ? "de" : g_lang == 1 ? "en" : "ru"; }
