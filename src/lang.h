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
// код языка для сервера и журналов
static const char* langCode() { return g_lang == 2 ? "de" : g_lang == 1 ? "en" : "ru"; }
