import math
DEFS = '''<defs>
<linearGradient id="au" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#fff4c2"/><stop offset=".28" stop-color="#ffd35a"/><stop offset=".55" stop-color="#c88a12"/><stop offset=".78" stop-color="#ffe08a"/><stop offset="1" stop-color="#8f5c06"/></linearGradient>
<linearGradient id="am" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#ffe27a"/><stop offset=".5" stop-color="#ffb81c"/><stop offset="1" stop-color="#e08a00"/></linearGradient>
<linearGradient id="pt" x1="0" y1="0" x2="1" y2="1"><stop offset="0" stop-color="#ffffff"/><stop offset=".3" stop-color="#c9d1de"/><stop offset=".5" stop-color="#8d97a8"/><stop offset=".72" stop-color="#e8edf5"/><stop offset="1" stop-color="#6f798b"/></linearGradient>
<radialGradient id="dk" cx=".4" cy=".3" r=".9"><stop offset="0" stop-color="#2c313b"/><stop offset="1" stop-color="#0b0d12"/></radialGradient>
<radialGradient id="hn" cx=".4" cy=".3" r=".9"><stop offset="0" stop-color="#ffcf4a"/><stop offset="1" stop-color="#b86f00"/></radialGradient>
<linearGradient id="wg" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#ffffff" stop-opacity=".95"/><stop offset="1" stop-color="#bfe3ff" stop-opacity=".55"/></linearGradient>
<radialGradient id="gl" cx=".5" cy=".5" r=".5"><stop offset="0" stop-color="#ffd35a" stop-opacity=".55"/><stop offset="1" stop-color="#ffd35a" stop-opacity="0"/></radialGradient>
</defs>'''
SCH = {  # тело, полоски, голова, крылья, обводка
 'gold':   ('url(#au)', '#1a1206', '#1a1206', 'url(#wg)', '#7a4d04'),
 'nat':    ('url(#am)', '#1b1610', '#1b1610', 'url(#wg)', '#5a3a00'),
 'dark':   ('url(#dk)', 'url(#au)', 'url(#au)', 'url(#pt)', '#7a4d04'),
 'plat':   ('url(#pt)', '#20242c', '#20242c', 'url(#wg)', '#4a5160'),
}
def hexpath(cx, cy, r, rot=30):
    pts = [(cx + r*math.cos(math.radians(rot+60*i)), cy + r*math.sin(math.radians(rot+60*i))) for i in range(6)]
    return 'M' + ' L'.join(f'{x:.2f} {y:.2f}' for x, y in pts) + ' Z'
uid = [0]
def bee_side(cx, cy, s, sch, tilt=-12, line=False):
    b, st, hd, wg, ol = SCH[sch]
    uid[0] += 1; c = f'c{uid[0]}'
    if line:
        return f'''<g transform="translate({cx} {cy}) rotate({tilt}) scale({s})" fill="none" stroke="url(#au)" stroke-width="2.2" stroke-linecap="round" stroke-linejoin="round">
<ellipse cx="-4" cy="-12" rx="7" ry="10" transform="rotate(-25 -4 -12)"/><ellipse cx="6" cy="-11" rx="5" ry="8" transform="rotate(20 6 -11)"/>
<ellipse cx="0" cy="2" rx="14" ry="9"/><path d="M-4 -6 V10 M3 -7 V11"/><circle cx="-17" cy="-1" r="5.5"/><path d="M-20 -6 Q-23 -13 -27 -14 M-17 -6 Q-17 -13 -20 -16"/><path d="M14 2 L19 3"/></g>'''
    return f'''<g transform="translate({cx} {cy}) rotate({tilt}) scale({s})">
<clipPath id="{c}"><ellipse cx="0" cy="2" rx="14" ry="9"/></clipPath>
<ellipse cx="-4" cy="-12" rx="7" ry="10" transform="rotate(-25 -4 -12)" fill="{wg}" stroke="#ffffff" stroke-opacity=".5" stroke-width=".6"/>
<ellipse cx="6" cy="-11" rx="5" ry="8" transform="rotate(20 6 -11)" fill="{wg}" stroke="#ffffff" stroke-opacity=".4" stroke-width=".6"/>
<path d="M13 2 L20 3.5 L13 5.5 Z" fill="{hd}"/>
<ellipse cx="0" cy="2" rx="14" ry="9" fill="{b}" stroke="{ol}" stroke-width=".7"/>
<g clip-path="url(#{c})" fill="{st}"><rect x="-7" y="-10" width="4.5" height="24"/><rect x="1" y="-10" width="4.5" height="24"/><rect x="9" y="-10" width="4.5" height="24"/></g>
<ellipse cx="-2" cy="-3" rx="8" ry="2.2" fill="#ffffff" opacity=".35"/>
<circle cx="-17" cy="-1" r="6" fill="{hd}" stroke="{ol}" stroke-width=".6"/><circle cx="-19" cy="-2.5" r="1.4" fill="#ffffff" opacity=".9"/>
<path d="M-20 -6 Q-23 -13 -27 -14 M-17 -6 Q-17 -13 -20 -16" stroke="{hd}" stroke-width="1.4" fill="none" stroke-linecap="round"/>
<circle cx="-27" cy="-14" r="1.6" fill="{hd}"/><circle cx="-20" cy="-16" r="1.6" fill="{hd}"/></g>'''
def bee_top(cx, cy, s, sch):
    b, st, hd, wg, ol = SCH[sch]
    uid[0] += 1; c = f'c{uid[0]}'
    return f'''<g transform="translate({cx} {cy}) scale({s})">
<clipPath id="{c}"><ellipse cx="0" cy="4" rx="8.5" ry="12"/></clipPath>
<ellipse cx="-9" cy="-3" rx="9" ry="6" transform="rotate(-30 -9 -3)" fill="{wg}" stroke="#ffffff" stroke-opacity=".5" stroke-width=".6"/>
<ellipse cx="9" cy="-3" rx="9" ry="6" transform="rotate(30 9 -3)" fill="{wg}" stroke="#ffffff" stroke-opacity=".5" stroke-width=".6"/>
<path d="M-2.5 15 L0 21 L2.5 15 Z" fill="{hd}"/>
<ellipse cx="0" cy="4" rx="8.5" ry="12" fill="{b}" stroke="{ol}" stroke-width=".7"/>
<g clip-path="url(#{c})" fill="{st}"><rect x="-10" y="0" width="20" height="3.5"/><rect x="-10" y="6.5" width="20" height="3.5"/><rect x="-10" y="13" width="20" height="3.5"/></g>
<ellipse cx="-3" cy="-1" rx="2" ry="6" fill="#ffffff" opacity=".3"/>
<circle cx="0" cy="-10" r="5.5" fill="{hd}" stroke="{ol}" stroke-width=".6"/>
<path d="M-2 -14 Q-5 -20 -8 -21 M2 -14 Q5 -20 8 -21" stroke="{hd}" stroke-width="1.4" fill="none" stroke-linecap="round"/>
<circle cx="-8" cy="-21" r="1.5" fill="{hd}"/><circle cx="8" cy="-21" r="1.5" fill="{hd}"/></g>'''
def frame(kind, inner='url(#dk)'):
    if kind == 'circle': return f'<circle cx="32" cy="32" r="28" fill="url(#au)"/><circle cx="32" cy="32" r="25" fill="{inner}"/>'
    if kind == 'circle_thin': return f'<circle cx="32" cy="32" r="28" fill="url(#au)"/><circle cx="32" cy="32" r="26.5" fill="{inner}"/>'
    if kind == 'hex': return f'<path d="{hexpath(32,32,29)}" fill="url(#au)" stroke="#7a4d04" stroke-width=".6"/><path d="{hexpath(32,32,25.5)}" fill="{inner}"/>'
    if kind == 'hexflat': return f'<path d="{hexpath(32,32,29,0)}" fill="url(#au)" stroke="#7a4d04" stroke-width=".6"/><path d="{hexpath(32,32,25.5,0)}" fill="{inner}"/>'
    if kind == 'shield': return f'<path d="M32 3 L56 11 V30 C56 45 45 55 32 61 C19 55 8 45 8 30 V11 Z" fill="url(#au)"/><path d="M32 7 L52.5 14 V30 C52.5 43 43 51.5 32 57 C21 51.5 11.5 43 11.5 30 V14 Z" fill="{inner}"/>'
    if kind == 'squircle': return f'<rect x="4" y="4" width="56" height="56" rx="17" fill="url(#au)"/><rect x="7" y="7" width="50" height="50" rx="14.5" fill="{inner}"/>'
    if kind == 'none': return ''
def comb(cx=32, cy=32, r=25, op=.18):
    out = []
    for i in range(-3, 4):
        for j in range(-3, 4):
            x = cx + i*7.8 + (j % 2)*3.9; y = cy + j*6.75
            if (x-cx)**2 + (y-cy)**2 < (r-3)**2: out.append(f'<path d="{hexpath(x,y,3.7)}" fill="none" stroke="#ffd35a" stroke-opacity="{op}" stroke-width=".8"/>')
    return ''.join(out)
def trail(): return '<path d="M8 46 Q18 50 22 40 T34 34" fill="none" stroke="url(#au)" stroke-width="1.6" stroke-dasharray="2.5 2.5" stroke-linecap="round" opacity=".9"/>'
def sparkle(x, y, r): return f'<path d="M{x} {y-r} L{x+r*.28} {y-r*.28} L{x+r} {y} L{x+r*.28} {y+r*.28} L{x} {y+r} L{x-r*.28} {y+r*.28} L{x-r} {y} L{x-r*.28} {y-r*.28} Z" fill="url(#pt)"/>'
def crownmini(): return '<path d="M20 12 L23 5 L27 9 L32 2 L37 9 L41 5 L44 12 Z" fill="url(#au)" stroke="#7a4d04" stroke-width=".5"/>'
V = []
def add(name, body): V.append((name, body))
add('Медальон, золотая пчела', frame('circle') + bee_side(36, 35, .78, 'gold'))
add('Медальон, пчела сверху', frame('circle') + bee_top(32, 35, .85, 'gold'))
add('Медальон, живые цвета', frame('circle') + bee_side(36, 35, .78, 'nat'))
add('Медальон, соты на фоне', frame('circle') + comb() + bee_side(36, 35, .78, 'gold'))
add('Медальон, след полёта', frame('circle') + trail() + bee_side(38, 30, .8, 'gold'))
add('Медальон, искра', frame('circle') + bee_side(35, 36, .78, 'gold') + sparkle(48, 16, 4))
add('Сота, золотая пчела', frame('hex') + bee_side(36, 35, .78, 'gold'))
add('Сота, пчела сверху', frame('hex') + bee_top(32, 35, .88, 'gold'))
add('Сота, живые цвета', frame('hex') + bee_top(32, 35, .88, 'nat'))
add('Сота с узором', frame('hex') + comb(op=.22) + bee_top(32, 34, .95, 'gold'))
add('Плоская сота', frame('hexflat') + bee_side(36, 35, .78, 'gold'))
add('Сота, тёмная пчела', frame('hex', 'url(#hn)') + bee_side(36, 35, .78, 'dark'))
add('Медовая сота', frame('hex', 'url(#hn)') + comb(op=.35) + bee_top(32, 34, .95, 'dark'))
add('Щит, золотая пчела', frame('shield') + bee_side(36, 33, .78, 'gold'))
add('Щит, пчела сверху', frame('shield') + bee_top(32, 32, 1.0, 'gold'))
add('Щит, соты', frame('shield') + comb(32, 31, 22) + bee_top(32, 32, .95, 'gold'))
add('Плитка, золотая пчела', frame('squircle') + bee_side(36, 35, .78, 'gold'))
add('Плитка, живые цвета', frame('squircle') + bee_top(32, 34, 1.05, 'nat'))
add('Плитка медовая', frame('squircle', 'url(#hn)') + bee_side(36, 35, .78, 'dark'))
add('Без рамки, золото', bee_side(34, 36, 1.25, 'gold'))
add('Без рамки, сверху', bee_top(32, 34, 1.3, 'gold'))
add('Без рамки, живые цвета', bee_side(34, 36, 1.25, 'nat'))
add('Без рамки, со свечением', '<circle cx="32" cy="32" r="30" fill="url(#gl)"/>' + bee_side(34, 36, 1.15, 'gold'))
add('Контур, медальон', frame('circle') + bee_side(36, 35, .78, 'gold', line=True))
add('Контур, сота', frame('hex') + bee_side(36, 35, .78, 'gold', line=True))
add('Платина в золоте', frame('circle') + bee_side(36, 35, .78, 'plat'))
add('Королева (корона)', frame('circle_thin') + bee_top(32, 37, .95, 'gold') + crownmini())
add('Тёмная пчела, медальон', frame('circle', 'url(#hn)') + bee_top(32, 34, 1.0, 'dark'))
add('Две пчелы', frame('circle') + bee_side(26, 40, .6, 'gold', tilt=-5) + bee_side(42, 24, .55, 'gold', tilt=-20))
add('Пчела и капля мёда', frame('hex') + bee_side(30, 30, .8, 'gold') + '<path d="M44 38 C44 38 38 45 38 49 A6 6 0 0 0 50 49 C50 45 44 38 44 38 Z" fill="url(#hn)" stroke="#7a4d04" stroke-width=".6"/><ellipse cx="42" cy="47" rx="1.3" ry="2.2" fill="#fff" opacity=".6"/>')
assert len(V) == 30
def svg(body, size): return f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64" width="{size}" height="{size}">{DEFS}{body}</svg>'
import json
json.dump([(n, svg(b, 64)) for n, b in V], open('/tmp/bee/v.json', 'w'), ensure_ascii=False)
cards = ''.join(f'''<div class="c"><div class="n">{i+1}</div><div class="big">{svg(b, 96)}</div>
<div class="row"><span class="av">H</span><span class="nk">horr1zzon</span>{svg(b, 20)}</div><div class="t">{n}</div></div>''' for i, (n, b) in enumerate(V))
html = f'''<!DOCTYPE html><html lang="ru"><head><meta charset="utf-8"><title>Значок «Пчёлка»: 30 вариантов</title>
<style>body{{margin:0;background:#0c0f15;color:#e6eaf2;font-family:Montserrat,Segoe UI,sans-serif;padding:28px}}
h1{{font-size:20px;font-weight:600;color:#e9b949;margin:0 0 4px}}p{{color:#8d97a8;margin:0 0 22px;font-size:13px}}
.g{{display:grid;grid-template-columns:repeat(auto-fill,minmax(190px,1fr));gap:14px}}
.c{{position:relative;background:linear-gradient(180deg,#1b2029,#141820);border:1px solid #2b313c;border-radius:14px;padding:16px 12px 12px;text-align:center}}
.n{{position:absolute;left:10px;top:8px;font-size:12px;font-weight:700;color:#e9b949}}.big{{height:100px;display:grid;place-items:center}}
.row{{display:inline-flex;align-items:center;gap:6px;margin-top:8px;background:#0f1218;border-radius:9px;padding:5px 10px}}
.av{{width:20px;height:20px;border-radius:6px;background:#a866f0;font-size:11px;font-weight:700;display:grid;place-items:center}}.nk{{font-size:13px;font-weight:600}}
.t{{font-size:11.5px;color:#8d97a8;margin-top:8px}}</style></head><body>
<h1>Значок «Пчёлка»: 30 вариантов</h1><p>Сверху крупно, ниже так, как значок будет стоять у ника в списке друзей. Назови номер.</p><div class="g">{cards}</div></body></html>'''
open('/home/claude/lockstep/docs/mockups/badge_bee.html', 'w').write(html)
print('ok')
