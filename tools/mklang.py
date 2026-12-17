#!/usr/bin/env python3
# Сборка файлов перевода lang_<code>.inc из lang_en.inc.
# Русский ключ копируется из lang_en.inc байт в байт (не искажается).
# Переводы - в tools/lang_src/tr_data.py: TR = {"english": [uk,be,pl,es,pt,fr,tr,it,cs], ...}
# Чего нет (или пустая строка) - подставляется английский (фоллбэк движок добьёт сам).
# Запуск:  python3 -I tools/mklang.py           (собрать все .inc)
#          python3 -I tools/mklang.py --dump     (список англ строк в tools/lang_src/_en.txt)
import os, sys, importlib.util

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
EN = os.path.join(ROOT, "src", "lang_en.inc")
SRC = os.path.join(ROOT, "tools", "lang_src")
CODES = ["uk", "be", "pl", "es", "pt", "fr", "tr", "it", "cs"]

def read_wstr(s, i):
    assert s[i] == 'L' and s[i + 1] == '"', s[i:i+4]
    i += 2; out = []
    while s[i] != '"':
        if s[i] == '\\':
            out.append(s[i]); out.append(s[i + 1]); i += 2
        else:
            out.append(s[i]); i += 1
    return ''.join(out), i + 1

def decode(raw):
    out = []; i = 0
    while i < len(raw):
        c = raw[i]
        if c == '\\' and i + 1 < len(raw):
            n = raw[i + 1]
            out.append({'n': '\n', 't': '\t', 'r': '\r', '"': '"', '\\': '\\'}.get(n, n)); i += 2
        else:
            out.append(c); i += 1
    return ''.join(out)

def encode(u):
    out = []
    for c in u:
        if c == '\\': out.append('\\\\')
        elif c == '"': out.append('\\"')
        elif c == '\n': out.append('\\n')
        elif c == '\t': out.append('\\t')
        elif c == '\r': out.append('\\r')
        else: out.append(c)
    return ''.join(out)

def parse():
    entries = []
    with open(EN, encoding="utf-8") as f:
        for line in f:
            line = line.rstrip("\n")
            st = line.find('{L"')
            if st < 0: continue
            i = st + 1
            key_raw, i = read_wstr(line, i)
            while line[i] in ', \t': i += 1
            val_raw, i = read_wstr(line, i)
            entries.append((key_raw, decode(val_raw)))
    return entries

def load_tr():
    p = os.path.join(SRC, "tr_data.py")
    if not os.path.exists(p): return {}
    spec = importlib.util.spec_from_file_location("tr_data", p)
    m = importlib.util.module_from_spec(spec); spec.loader.exec_module(m)
    return getattr(m, "TR", {})

def main():
    entries = parse()
    if "--dump" in sys.argv:
        os.makedirs(SRC, exist_ok=True)
        seen = []; s = set()
        for _, en in entries:
            if en not in s: s.add(en); seen.append(en)
        with open(os.path.join(SRC, "_en.txt"), "w", encoding="utf-8") as f:
            for en in seen: f.write(en.replace("\n", "\\n") + "\n")
        print(f"{len(entries)} строк, уникальных англ: {len(seen)}")
        return
    TR = load_tr()
    for ci, code in enumerate(CODES):
        out = []; miss = 0
        for key_raw, en in entries:
            v = TR.get(en)
            v = v[ci] if (v and ci < len(v) and v[ci]) else None
            if not v: v = en; miss += 1
            out.append('{L"%s", L"%s"},' % (key_raw, encode(v)))
        with open(os.path.join(ROOT, "src", "lang_%s.inc" % code), "w", encoding="utf-8") as f:
            f.write("\n".join(out) + "\n")
        print(f"lang_{code}.inc: {len(entries)} строк, без перевода {miss}")

if __name__ == "__main__":
    main()
