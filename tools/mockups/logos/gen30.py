IMG="/_blob/76f5361b6d18e5ee86aa9857d0c2a25f"
W="#eaf0fa"; M="#8d9ab2"; B="#4da3ff"; G="#e9b949"; DK="#0b1222"
U="Unbounded,sans-serif"; MO="Montserrat,sans-serif"; MA="Manrope,sans-serif"; SG="'Space Grotesk',sans-serif"
def im(s): return f'<img src="{IMG}" alt="" style="width:{s}px;height:{s}px;display:block;flex:none">'
def t(txt, f, sz, w=700, c=W, ls=".04em", extra=""): return f'<div style="font-family:{f};font-size:{sz}px;font-weight:{w};color:{c};letter-spacing:{ls};line-height:1.1;{extra}">{txt}</div>'
def col(*xs, gap=8, al="center"): return f'<div style="display:flex;flex-direction:column;align-items:{al};gap:{gap}px">{"".join(xs)}</div>'
def row(*xs, gap=14, al="center"): return f'<div style="display:flex;align-items:{al};gap:{gap}px">{"".join(xs)}</div>'
def bar(w=1, h=44, c="#2a3755"): return f'<div style="width:{w}px;height:{h}px;background:{c};flex:none"></div>'
def hl(w=120, c=G, h=2): return f'<div style="width:{w}px;height:{h}px;background:{c}"></div>'
CS = lambda sz=10, c=M, f=MO, ls=".34em": t("CADENTA STUDIO", f, sz, 600, c, ls)
V = [
 ("Классика в столбик", "dark", col(im(110), t("LOCKSTEP", U, 26), CS())),
 ("Горизонтально", "dark", row(im(84), col(t("LOCKSTEP", U, 26), CS(), gap=6, al="flex-start"))),
 ("By Cadenta", "dark", row(im(80), col(t("Lockstep", U, 28, 500, ls="0"), t("by Cadenta Studio", MO, 13, 400, M, "0"), gap=4, al="flex-start"))),
 ("Студия сверху", "dark", col(CS(9, G), im(96), t("LOCKSTEP", U, 26), gap=10)),
 ("Через черту", "dark", row(im(70), t("LOCKSTEP", U, 22), bar(), t("CADENTA<br>STUDIO", MO, 10, 600, M, ".3em", "line-height:1.5"), gap=16)),
 ("Золотая линия", "dark", col(im(96), t("LOCKSTEP", U, 26), hl(150), CS(9, G), gap=10)),
 ("Синий акцент", "dark", col(im(100), t(f'LOCK<span style="color:{B}">STEP</span>', U, 28), CS())),
 ("Тонкий шрифт", "dark", col(im(100), t("LOCKSTEP", MA, 30, 300, W, ".42em"), CS(9, M, MA, ".5em"), gap=10)),
 ("Space Grotesk", "dark", row(im(82), col(t("Lockstep", SG, 34, 600, ls="-.01em"), t("Cadenta Studio", SG, 13, 400, M, ".02em"), gap=4, al="flex-start"))),
 ("Знак справа", "dark", row(col(t("LOCKSTEP", U, 26), CS(), gap=6, al="flex-end"), im(84))),
 ("Большой знак", "dark", col(im(150), row(t("LOCKSTEP", U, 16), t("·", MO, 16, 700, G), CS(9), gap=10), gap=4)),
 ("Плашка", "dark", f'<div style="display:flex;align-items:center;gap:14px;padding:14px 26px 14px 14px;border:1px solid #2a3755;border-radius:999px;background:#0d1528">{im(58)}{col(t("LOCKSTEP", U, 20), CS(8), gap=4, al="flex-start")}</div>'),
 ("Карточка", "dark", f'<div style="display:flex;flex-direction:column;align-items:center;gap:8px;padding:22px 30px;border:1px solid #2a3755;border-radius:20px;background:#0d1528">{im(80)}{t("LOCKSTEP", U, 22)}{CS(9)}</div>'),
 ("Студия как подпись", "dark", col(row(im(66), t("LOCKSTEP", U, 28), gap=10), t("a Cadenta Studio app", MO, 12, 400, M, ".06em"), gap=10)),
 ("Две строки знака", "dark", row(im(96), col(t("LOCK", U, 30), t("STEP", U, 30, 700, B), CS(8), gap=2, al="flex-start"), gap=12)),
 ("Светлая, столбик", "light", col(im(104), t("LOCKSTEP", U, 26, 700, DK), CS(10, "#5a6680"))),
 ("Светлая, строка", "light", row(im(82), col(t("LOCKSTEP", U, 26, 700, DK), CS(10, "#5a6680"), gap=6, al="flex-start"))),
 ("Светлая, by", "light", row(im(78), col(t("Lockstep", U, 28, 500, DK, "0"), t("by Cadenta Studio", MO, 13, 400, "#5a6680", "0"), gap=4, al="flex-start"))),
 ("Синий фон", "blue", col(im(104), t("LOCKSTEP", U, 26), CS(10, "#bcd6ff"))),
 ("Синий фон, строка", "blue", row(im(80), col(t("LOCKSTEP", U, 24), CS(9, "#bcd6ff"), gap=6, al="flex-start"))),
 ("Студия главная", "dark", col(im(96), t("CADENTA", U, 26), t("STUDIO", MO, 11, 600, M, ".6em"), hl(60, B), t("LOCKSTEP", MO, 11, 600, B, ".4em"), gap=8)),
 ("Две марки", "dark", row(col(im(76), t("LOCKSTEP", U, 15), gap=6), bar(1, 80), col(t("CADENTA", U, 18), t("STUDIO", MO, 10, 600, M, ".5em"), gap=6), gap=22)),
 ("Широкий трекинг", "dark", col(im(90), t("L O C K S T E P", MO, 20, 600, W, ".2em"), t("CADENTA STUDIO", MO, 9, 400, G, ".5em"), gap=12)),
 ("Знак в кольце", "dark", col(f'<div style="width:128px;height:128px;border-radius:50%;border:1px solid #2a3755;display:flex;align-items:center;justify-content:center">{im(96)}</div>', t("LOCKSTEP", U, 22), CS(9), gap=10)),
 ("Нижний регистр", "dark", row(im(80), col(t("lockstep", U, 30, 500, W, "0"), t("cadenta studio", MO, 13, 600, M, ".14em"), gap=4, al="flex-start"))),
 ("Курсив студии", "dark", col(im(100), t("LOCKSTEP", U, 26), t("Cadenta Studio", "Georgia,serif", 15, 400, G, ".02em", "font-style:italic"), gap=8)),
 ("Иконка программы", "dark", row(f'<div style="width:96px;height:96px;border-radius:24px;background:#0f1a33;border:1px solid #24345a;display:flex;align-items:center;justify-content:center;flex:none">{im(78)}</div>', col(t("Lockstep", U, 24, 700, ls="0"), t("Cadenta Studio", MO, 12, 600, M, ".06em"), gap=6, al="flex-start"), gap=16)),
 ("Знак над чертой", "dark", col(im(92), hl(200, "#2a3755", 1), row(t("LOCKSTEP", U, 16), t("CADENTA STUDIO", MO, 9, 600, M, ".3em"), gap=16), gap=12)),
 ("Золото целиком", "dark", col(im(100), t("LOCKSTEP", U, 26, 700, G), CS(10, "#b7a26e"))),
 ("Компактный знак", "dark", row(im(48), t("LOCKSTEP", U, 18), t("/", MO, 18, 300, "#3a4a6e"), t("Cadenta Studio", MO, 13, 600, M, ".02em"), gap=10)),
]
BG = {"dark": "#060a14", "light": "#f4f7fc", "blue": "#1d4fb8"}
cards=[]
for i,(name,bg,logo) in enumerate(V,1):
    lc = "#5a6680" if bg=="light" else ("#bcd6ff" if bg=="blue" else M)
    bd = "#dbe3f0" if bg=="light" else "#1f2b45"
    cards.append(f'<div style="background:{BG[bg]};border:1px solid {bd};border-radius:16px;padding:18px;height:300px;box-sizing:border-box;display:flex;flex-direction:column"><div style="font-size:12px;color:{lc};letter-spacing:.04em">{i:02d} · {name}</div><div style="flex:1;display:flex;align-items:center;justify-content:center">{logo}</div></div>')
html=f'''<!doctype html>
<html lang="ru">
<head>
<meta charset="utf-8">
<title>Логотип Lockstep: 30 вариантов со знаком</title>
<script src="./support.js"></script>
</head>
<body>
<x-dc>
<helmet>
<link rel="stylesheet" href="https://fonts.googleapis.com/css2?family=Unbounded:wght@500;700&amp;family=Montserrat:wght@400;600;700&amp;family=Manrope:wght@300;600&amp;family=Space+Grotesk:wght@400;600&amp;display=swap">
<style>
body{{margin:0}}
</style>
</helmet>
<div style="width:1440px;box-sizing:border-box;padding:56px 48px;background:#04070f;font-family:Montserrat,sans-serif;display:flex;flex-direction:column;gap:32px">
<div style="display:flex;flex-direction:column;gap:8px"><h1 style="margin:0;font-family:Unbounded,sans-serif;font-size:36px;color:{W}">Наш знак: 30 вариантов с названиями</h1><p style="margin:0;color:{M};font-size:15px">Знак Lockstep без изменений, меняется только расположение и шрифт названий. Тёмные, светлые и на синем фоне.</p></div>
<div style="display:grid;grid-template-columns:repeat(3, minmax(0, 1fr));gap:20px">
{"".join(cards)}
</div>
</div>
</x-dc>
<script type="text/x-dc" data-dc-script data-props='{{"$preview":{{"width":1440,"height":3500}}}}'>
class Component extends DCLogic {{
renderVals() {{ return {{}}; }}
}}
</script>
</body>
</html>'''
open("project/Logo30.dc.html","w").write(html)
import json
c=json.load(open("project/canvas.json"))
c["title"]="Логотип Cadenta Studio и Lockstep"
c["boards"]["Logo30.dc.html"]={"x":1520,"y":0,"w":1440,"h":3500,"title":"Наш знак: 30 вариантов"}
c["order"].append("Logo30.dc.html")
json.dump(c,open("project/canvas.json","w"),ensure_ascii=False)
print(len(html))
