B="#4da3ff"; B2="#2f6fe0"; G="#e9b949"; W="#eaf0fa"; M="#8d9ab2"
S='stroke-linecap="round" stroke-linejoin="round" fill="none"'
marks = [
 ("Орбита", f'<ellipse cx="50" cy="50" rx="44" ry="15" transform="rotate(-14 50 50)" stroke="{M}" stroke-width="3" {S}/><ellipse cx="50" cy="50" rx="44" ry="15" transform="rotate(16 50 50)" stroke="{B}" stroke-width="3.5" {S}/><circle cx="50" cy="50" r="18" fill="{B2}"/><circle cx="50" cy="50" r="18" fill="{B}" opacity=".5"/>', "stack"),
 ("Метроном", f'<path d="M30 88 L42 14 H58 L70 88 Z" stroke="{W}" stroke-width="4" {S}/><path d="M50 78 L66 28" stroke="{B}" stroke-width="5" {S}/><circle cx="60" cy="46" r="5" fill="{G}"/>', "row"),
 ("Два маятника", f'<path d="M14 20 H86" stroke="{M}" stroke-width="3" {S}/><path d="M34 20 L26 70 M66 20 L58 70" stroke="{W}" stroke-width="3.5" {S}/><circle cx="26" cy="74" r="9" fill="{B}"/><circle cx="58" cy="74" r="9" fill="{B}"/>', "stack"),
 ("Ступени", f'<path d="M12 84 H36 V60 H60 V36 H84 V12" stroke="{B}" stroke-width="7" {S}/><circle cx="84" cy="12" r="6" fill="{G}"/>', "row"),
 ("Циферблат", f'<circle cx="50" cy="50" r="38" stroke="{M}" stroke-width="3" {S}/><path d="M50 12 A38 38 0 0 1 88 50" stroke="{B}" stroke-width="7" {S}/><path d="M50 50 L50 24" stroke="{W}" stroke-width="5" {S}/><circle cx="50" cy="50" r="5" fill="{W}"/>', "stack"),
 ("Монограмма CL", f'<path d="M72 22 A34 34 0 1 0 72 78" stroke="{W}" stroke-width="8" {S}/><path d="M46 32 V66 H64" stroke="{B}" stroke-width="8" {S}/>', "row"),
 ("Пульс", f'<path d="M6 50 H26 L34 26 L44 74 L54 34 L62 50 H94" stroke="{B}" stroke-width="5" {S}/>', "stack"),
 ("Двойной шеврон", f'<path d="M18 22 L46 50 L18 78" stroke="{M}" stroke-width="9" {S}/><path d="M48 22 L76 50 L48 78" stroke="{B}" stroke-width="9" {S}/>', "row"),
 ("Замок и секунды", f'<rect x="22" y="44" width="56" height="44" rx="10" stroke="{W}" stroke-width="5" {S}/><path d="M34 44 V32 A16 16 0 0 1 66 32 V44" stroke="{W}" stroke-width="5" {S}/><text x="50" y="74" text-anchor="middle" font-family="Unbounded" font-weight="700" font-size="20" fill="{B}">59</text>', "stack"),
 ("Синхронные стрелки", f'<path d="M14 36 H80 M66 24 L80 36 L66 48" stroke="{B}" stroke-width="6" {S}/><path d="M14 66 H80 M66 54 L80 66 L66 78" stroke="{W}" stroke-width="6" {S}/>', "row"),
 ("Шестигранник", f'<path d="M50 8 L86 29 V71 L50 92 L14 71 V29 Z" stroke="{B}" stroke-width="5" {S}/><path d="M40 32 V66 H62" stroke="{W}" stroke-width="7" {S}/>', "stack"),
 ("Ритм точек", f'<circle cx="16" cy="50" r="7" fill="{M}"/><circle cx="38" cy="50" r="7" fill="{M}"/><circle cx="60" cy="50" r="7" fill="{M}"/><rect x="76" y="26" width="10" height="48" rx="5" fill="{B}"/>', "row"),
 ("Шкала 60", "".join(f'<path d="M50 8 V{16 if i%5 else 22}" transform="rotate({i*6} 50 50)" stroke="{B if i<15 else M}" stroke-width="{3 if i%5 else 4}" {S}/>' for i in range(60)) + f'<circle cx="50" cy="50" r="10" fill="{W}"/>', "stack"),
 ("LS слитно", f'<path d="M22 16 V82 H48" stroke="{W}" stroke-width="9" {S}/><path d="M82 26 C70 14 52 18 54 32 C56 46 84 44 84 62 C84 80 62 86 50 76" stroke="{B}" stroke-width="9" {S}/>', "row"),
 ("Только надпись", "", "word"),
 ("Печать", f'<circle cx="50" cy="50" r="42" stroke="{G}" stroke-width="3" {S}/><circle cx="50" cy="50" r="33" stroke="{G}" stroke-width="1.5" {S}/><path d="M38 34 V64 H60" stroke="{G}" stroke-width="7" {S}/>', "stack"),
 ("Такты", f'<rect x="12" y="40" width="10" height="20" rx="5" fill="{M}"/><rect x="30" y="28" width="10" height="44" rx="5" fill="{M}"/><rect x="48" y="16" width="10" height="68" rx="5" fill="{B}"/><rect x="66" y="28" width="10" height="44" rx="5" fill="{M}"/><rect x="84" y="40" width="10" height="20" rx="5" fill="{M}"/>', "row"),
 ("Сцепка", f'<circle cx="36" cy="50" r="24" stroke="{W}" stroke-width="7" {S}/><circle cx="64" cy="50" r="24" stroke="{B}" stroke-width="7" {S}/>', "stack"),
 ("Прицел старта", f'<circle cx="50" cy="50" r="34" stroke="{W}" stroke-width="4" {S}/><path d="M50 6 V26 M50 74 V94 M6 50 H26 M74 50 H94" stroke="{B}" stroke-width="5" {S}/><circle cx="50" cy="50" r="7" fill="{G}"/>', "row"),
 ("Золотая дуга", f'<path d="M14 70 A40 40 0 0 1 86 70" stroke="{G}" stroke-width="8" {S}/><circle cx="50" cy="30" r="9" fill="{G}"/><path d="M14 84 H86" stroke="{M}" stroke-width="3" {S}/>', "stack"),
]
def card(i, name, svg, kind):
    n = f'<div style="font-size:12px;color:{M};letter-spacing:.04em">{i:02d} · {name}</div>'
    svgh = f'<svg width="84" height="84" viewBox="0 0 100 100" aria-hidden="true">{svg}</svg>' if svg else ""
    ls = f'font-family:Unbounded,sans-serif;font-weight:700;color:{W};letter-spacing:.06em'
    cs = f'font-family:Montserrat,sans-serif;font-weight:600;color:{M};letter-spacing:.32em;font-size:10px'
    if kind == "stack":
        logo = f'<div style="display:flex;flex-direction:column;align-items:center;gap:10px">{svgh}<div style="{ls};font-size:22px">LOCKSTEP</div><div style="{cs}">CADENTA STUDIO</div></div>'
    elif kind == "row":
        logo = f'<div style="display:flex;align-items:center;gap:14px">{svgh}<div style="display:flex;flex-direction:column;gap:6px"><div style="{ls};font-size:22px">LOCKSTEP</div><div style="{cs}">BY CADENTA STUDIO</div></div></div>'
    else:
        logo = f'<div style="display:flex;flex-direction:column;align-items:center;gap:8px"><div style="font-family:Unbounded,sans-serif;font-weight:700;font-size:28px;letter-spacing:.04em;color:{W}">LOCK<span style="color:{B}">STEP</span></div><div style="height:2px;width:100%;background:{G}"></div><div style="{cs}">CADENTA STUDIO</div></div>'
    return f'<div style="background:#111a2e;border:1px solid #1f2b45;border-radius:16px;padding:20px;display:flex;flex-direction:column;gap:12px;height:300px;box-sizing:border-box">{n}<div style="flex:1;display:flex;align-items:center;justify-content:center">{logo}</div></div>'
cards = "\n".join(card(i+1, *m) for i, m in enumerate(marks))
html = f'''<!doctype html>
<html lang="ru">
<head>
<meta charset="utf-8">
<title>Логотипы Cadenta Studio и Lockstep</title>
<script src="./support.js"></script>
</head>
<body>
<x-dc>
<helmet>
<link rel="stylesheet" href="https://fonts.googleapis.com/css2?family=Unbounded:wght@500;700&amp;family=Montserrat:wght@400;600&amp;display=swap">
<style>
body{{margin:0}}
</style>
</helmet>
<div style="width:1440px;box-sizing:border-box;padding:56px 48px;background:#060a14;font-family:Montserrat,sans-serif;display:flex;flex-direction:column;gap:32px">
<div style="display:flex;flex-direction:column;gap:8px"><h1 style="margin:0;font-family:Unbounded,sans-serif;font-size:36px;color:{W}">Логотип: 20 вариантов</h1><p style="margin:0;color:{M};font-size:15px">Знак, название программы и название студии. Номер у каждого варианта, чтобы проще выбирать.</p></div>
<div style="display:grid;grid-template-columns:repeat(4, minmax(0, 1fr));gap:20px">
{cards}
</div>
</div>
</x-dc>
<script type="text/x-dc" data-dc-script data-props='{{"$preview":{{"width":1440,"height":1830}}}}'>
class Component extends DCLogic {{
renderVals() {{ return {{}}; }}
}}
</script>
</body>
</html>'''
open("project/Main.dc.html","w").write(html)
import json, datetime
now=datetime.datetime.utcnow().strftime("%Y-%m-%dT%H:%M:%SZ")
json.dump({"v":3,"createdOnFiles":{"v":1,"at":now},"title":"Логотип Cadenta Studio и Lockstep: 20 вариантов","launch":{"view":"canvas"},"pages":[],"boards":{"Main.dc.html":{"x":0,"y":0,"w":1440,"h":1830,"title":"20 вариантов"}},"order":["Main.dc.html"],"notes":{},"designSystems":[]}, open("project/canvas.json","w"), ensure_ascii=False)
print(len(html))
