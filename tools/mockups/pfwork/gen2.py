# «10 лучших» профилей + свой профиль + приватность и оформление. Страница best на том же холсте.
import json, os
R = '/mnt/user-data/outputs/artifacts/d12edfa9-b969-4463-93b7-5713bc6f82c5/project'
AV = {'me': '/_blob/966bb08c0b7206f3c906de2f8bc5a02e', 'user_1': '/_blob/b193651bcb130f8ed218ba291ba7067a',
      'user_2': '/_blob/c678df5fb9992af7e8c280d9e639474c', 'user_3': '/_blob/0fda0e1728423699fbbc98f363a276f3',
      'user_4': '/_blob/7bf73bfcaf074f927519516a7e0355e2', 'user_5': '/_blob/a3f24a78b895658ca8761d83e1abcea2',
      'user_6': '/_blob/b94ae8869ba7a6df68502234289d83af'}
BG, TX, MU, BL, GO, GR, RD, VI = '#16181e', '#eceef3', '#9aa1b0', '#5aa9ff', '#e8b04a', '#3ddc84', '#ff6b5e', '#a78bfa'
W = 1280
HS = json.load(open('/home/claude/pfwork/hs2.json')) if os.path.exists('/home/claude/pfwork/hs2.json') else {}

def ic(d, c, s=18, sw=1.8):
    return f'<svg width="{s}" height="{s}" viewBox="0 0 24 24" fill="none" stroke="{c}" stroke-width="{sw}" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><path d="{d}"/></svg>'
I = {'crown': 'M4 18l2-10 6 5 6-5 2 10z', 'bee': 'M12 5a5 5 0 015 5v5a5 5 0 01-10 0v-5a5 5 0 015-5zM7 12h10M7 15h10M9 4l-2-2M15 4l2-2',
     'cake': 'M5 20h14v-8H5zM5 15h14M12 12V8M12 5v.5', 'shield': 'M12 3l7 3v6c0 4-3 7-7 9-4-2-7-5-7-9V6z',
     'hundred': 'M4 8v8M8 8h3v8H8zM14 8h3v8h-3z', 'squad': 'M8 11a3 3 0 100-6 3 3 0 000 6zM16 11a3 3 0 100-6 3 3 0 000 6zM3 19c0-3 2-5 5-5s5 2 5 5M11 19c0-3 2-5 5-5s5 2 5 5',
     'moon': 'M20 14A8 8 0 019 4a8 8 0 1011 10z', 'flag': 'M5 21V4h11l-2 4 2 4H5', 'lock': 'M6 11h12v9H6zM9 11V8a3 3 0 016 0v3',
     'edit': 'M4 20h4L19 9l-4-4L4 16zM14 6l4 4', 'msg': 'M4 5h16v11H9l-5 4z', 'plus': 'M12 5v14M5 12h14', 'dots': 'M5 12h.01M12 12h.01M19 12h.01',
     'cal': 'M4 6h16v14H4zM4 10h16M8 3v4M16 3v4', 'clock': 'M12 7v5l3 2M12 21a9 9 0 100-18 9 9 0 000 18z', 'eye': 'M2 12s4-7 10-7 10 7 10 7-4 7-10 7S2 12 2 12zM12 15a3 3 0 100-6 3 3 0 000 6z'}

def av(k, s, ring=None, r=None):
    r = s * 0.24 if r is None else r
    img = f'<img src="{AV[k]}" alt="" style="width: {s}px; height: {s}px; border-radius: {r:.0f}px; object-fit: cover; display: block">'
    if not ring: return img
    return f'<div style="padding: 4px; border-radius: {r + 6:.0f}px; background: {ring}; flex-shrink: 0">{img}</div>'
RING = f'conic-gradient(from 200deg, {GO}, #fff3c4, {GO}, #b07a20, {GO})'

NICK, STATUS = 'user_1', ('в рейде · 14 мин', GR)
def lvl(n=12, s=28):
    return f'<div style="height: {s}px; min-width: {s}px; padding: 0 8px; box-sizing: border-box; border-radius: {s//2}px; border: 1.5px solid {GO}; color: {GO}; font-size: {s*0.46:.0f}px; font-weight: 700; display: flex; align-items: center; justify-content: center">{n}</div>'
def status(t=STATUS[0], c=STATUS[1]):
    return f'<div style="display: flex; align-items: center; gap: 7px; font-size: 13px; color: {c}"><span style="width: 8px; height: 8px; border-radius: 4px; background: {c}; box-shadow: 0 0 0 3px {c}33"></span>{t}</div>'
def since(c=MU):
    return f'<div style="display: flex; align-items: center; gap: 6px; font-size: 12px; color: {c}">{ic(I["cal"], c, 14)}В Lockstep с 5 декабря 2026</div>'
def nick(n=NICK, s=30):
    return f'<div style="font-size: {s}px; font-weight: 700; letter-spacing: -0.02em; line-height: 1.1">{n}</div>'

def btn(t, kind='ghost', icon=None):
    st = {'primary': f'background: {BL}; color: #0a1424; border: none', 'ghost': f'background: rgba(255,255,255,0.06); color: {TX}; border: 1px solid rgba(255,255,255,0.12)',
          'gold': f'background: rgba(232,176,74,0.14); color: {GO}; border: 1px solid rgba(232,176,74,0.45)'}[kind]
    i = ic(I[icon], '#0a1424' if kind == 'primary' else (GO if kind == 'gold' else TX), 16) if icon else ''
    lab = f'<span>{t}</span>' if t else ''
    aria = f' aria-label="{icon}"' if not t else ''
    pad = '0 18px' if t else '0'
    w = '' if t else 'width: 44px;'
    return f'<button type="button"{aria} style="height: 44px; {w} padding: {pad}; border-radius: 12px; font: inherit; font-size: 14px; font-weight: 600; display: inline-flex; align-items: center; justify-content: center; gap: 8px; white-space: nowrap; {st}">{i}{lab}</button>'
def actions(own=False, center=False):
    j = 'center' if center else 'flex-start'
    if own: return f'<div style="display: flex; gap: 10px; justify-content: {j}">{btn("Редактировать профиль", "gold", "edit")}</div>'
    return f'<div style="display: flex; gap: 10px; justify-content: {j}">{btn("Написать", "primary", "msg")}{btn("Пригласить в группу", "ghost", "plus")}{btn("", "ghost", "dots")}</div>'

def card(inner, extra='', pad=20):
    return f'<section class="c" style="padding: {pad}px; {extra}">{inner}</section>'
def head(t, right=''):
    return f'<div style="display: flex; align-items: center; justify-content: space-between; gap: 12px"><h2 class="t">{t}</h2>{right}</div>'
def priv(t):
    return f'<div style="display: flex; align-items: center; gap: 5px; font-size: 11px; color: {MU}">{ic(I["lock"], MU, 12)}{t}</div>'

BADGES = [('Бета-тестер', GO, 'crown'), ('Пчёлка', '#f2c94c', 'bee'), ('Год с нами', GR, 'cake'), ('Без жалоб', BL, 'shield')]
def badge_tile(t, c, i, s=56, label=True):
    tl = f'<div style="font-size: 12px; font-weight: 600; text-align: center">{t}</div>' if label else ''
    return f'<div style="display: flex; flex-direction: column; align-items: center; gap: 8px; min-width: 0"><div style="width: {s}px; height: {s}px; border-radius: {s*0.3:.0f}px; background: {c}1f; border: 1px solid {c}55; display: flex; align-items: center; justify-content: center">{ic(I[i], c, int(s*0.5))}</div>{tl}</div>'
def badges(s=56, label=True, n=4):
    return f'<div style="display: grid; grid-template-columns: repeat({n}, minmax(0, 1fr)); gap: 12px">' + ''.join(badge_tile(*b, s=s, label=label) for b in BADGES[:n]) + '</div>'
def badges_inline(s=24):
    return '<div style="display: flex; gap: 6px">' + ''.join(f'<div title="{t}" style="width: {s}px; height: {s}px; border-radius: 7px; background: {c}1f; border: 1px solid {c}55; display: flex; align-items: center; justify-content: center">{ic(I[i], c, int(s*0.58))}</div>' for t, c, i in BADGES) + '</div>'

ACH = [('Сотня', '100 рейдов', 100, 'hundred', '12%'), ('Отряд', '10 рейдов вчетвером', 100, 'squad', '8%'), ('Полуночник', '20 рейдов после полуночи', 75, 'moon', '5%'), ('Лидер', '50 стартов отсчёта', 40, 'flag', '3%')]
def ach_tile(t, d, p, i, rare, compact=False):
    done = p >= 100
    c = VI if done else MU
    bar = '' if done else f'<div style="height: 4px; border-radius: 2px; background: rgba(255,255,255,0.08)"><div style="width: {p}%; height: 4px; border-radius: 2px; background: {VI}"></div></div>'
    foot = f'<div class="s">{"Получено · есть у " + rare + " игроков" if done else str(p) + "%"}</div>'
    return f'<div style="display: flex; gap: 12px; align-items: center; padding: 12px; border-radius: 14px; background: rgba(255,255,255,0.035); border: 1px solid rgba(255,255,255,0.06); min-width: 0"><div style="width: 44px; height: 44px; border-radius: 12px; background: {c}22; display: flex; align-items: center; justify-content: center; flex-shrink: 0">{ic(I[i], c, 22)}</div><div style="display: flex; flex-direction: column; gap: 5px; min-width: 0; flex: 1"><div style="font-size: 14px; font-weight: 700">{t}</div><div class="s">{d}</div>{bar if not compact else ""}{foot if not compact else ""}</div></div>'
def achs(cols=2, n=4, compact=False):
    return f'<div style="display: grid; grid-template-columns: repeat({cols}, minmax(0, 1fr)); gap: 10px">' + ''.join(ach_tile(*a, compact=compact) for a in ACH[:n]) + '</div>'

def xpbar(w='100%', big=False):
    return f'<div style="display: flex; flex-direction: column; gap: 8px; width: {w}"><div style="display: flex; justify-content: space-between; font-size: {14 if big else 12}px"><span style="font-weight: 700; color: {GO}">Уровень 12</span><span style="color: {MU}">640 / 1000 опыта</span></div><div style="height: {10 if big else 6}px; border-radius: 6px; background: rgba(255,255,255,0.08)"><div style="width: 64%; height: 100%; border-radius: 6px; background: linear-gradient(90deg, #b07a20, {GO})"></div></div></div>'
def ring(s=132):
    return f'<div style="width: {s}px; height: {s}px; border-radius: {s//2}px; background: conic-gradient({GO} 0 64%, rgba(255,255,255,0.08) 64% 100%); display: flex; align-items: center; justify-content: center"><div style="width: {s-16}px; height: {s-16}px; border-radius: {(s-16)//2}px; background: {BG}; display: flex; flex-direction: column; align-items: center; justify-content: center; gap: 2px"><div style="font-size: {s*0.3:.0f}px; font-weight: 700; color: {GO}; line-height: 1">12</div><div class="s">уровень</div></div></div>'

ABOUT = 'Играю по вечерам, чаще всего в Голубых вратах. Беру в группу всех, кто не уходит без лута.'
def about(cl=3):
    return f'<p style="margin: 0; font-size: 14px; line-height: 1.6; color: {TX}">{ABOUT}</p>'

def num(v, l, c=TX, s=26):
    return f'<div style="display: flex; flex-direction: column; gap: 4px; min-width: 0"><div style="font-size: {s}px; font-weight: 700; color: {c}; line-height: 1.1">{v}</div><div class="s">{l}</div></div>'
def stats3(s=26):
    return '<div style="display: grid; grid-template-columns: repeat(3, minmax(0, 1fr)); gap: 12px">' + num('214', 'рейдов', s=s) + num('96 ч', 'в рейдах', s=s) + num('41 ч', 'в Сперанце', s=s) + '</div>'
def week(h=72):
    vals = [30, 55, 20, 70, 95, 100, 60]
    return '<div style="display: grid; grid-template-columns: repeat(7, minmax(0, 1fr)); gap: 8px; align-items: end">' + ''.join(f'<div style="display: flex; flex-direction: column; align-items: center; gap: 6px"><div style="width: 100%; height: {v*h//100}px; border-radius: 6px 6px 3px 3px; background: {BL}; opacity: {0.4+v/170:.2f}"></div><div class="s">{d}</div></div>' for v, d in zip(vals, ['Пн', 'Вт', 'Ср', 'Чт', 'Пт', 'Сб', 'Вс'])) + '</div>'

def together(vertical=False):
    pair = f'<div style="display: flex; align-items: center"><div style="border-radius: 14px; border: 3px solid {BG}">{av("me", 40, r=11)}</div><div style="margin-left: -12px; border-radius: 14px; border: 3px solid {BG}">{av("user_1", 40, r=11)}</div></div>'
    nums = '<div style="display: grid; grid-template-columns: repeat(3, minmax(0, 1fr)); gap: 12px">' + num('48', 'рейдов вместе', BL, 24) + num('21 ч', 'в одном рейде', BL, 24) + num('вчера', 'последний раз', BL, 24) + '</div>'
    return f'<div style="display: flex; align-items: center; gap: 12px">{pair}<div style="font-size: 14px; color: {MU}">horr1zzon и user_1</div></div>' + nums

COMM = [('user_2', 'вчера', 'Лучший лидер группы, всегда считает старт ровно.'), ('user_3', '8 декабря', 'Спасибо за вынос с Плотины, без тебя бы не вышли.'), ('me', '5 декабря', 'Завтра в 21:00 как обычно?')]
def comments(n=3, input_=True):
    rows = ''.join(f'<div style="display: flex; gap: 12px">{av(k, 36, r=10)}<div style="display: flex; flex-direction: column; gap: 4px; min-width: 0"><div style="font-size: 13px"><b>{"horr1zzon" if k == "me" else k}</b><span style="color: {MU}"> · {d}</span></div><div style="font-size: 14px; line-height: 1.45">{t}</div></div></div>' for k, d, t in COMM[:n])
    inp = f'<label style="display: flex; gap: 10px; align-items: center">{av("me", 36, r=10)}<span style="position: absolute; left: -9999px">Комментарий</span><input type="text" placeholder="Оставить комментарий" style="flex: 1; height: 44px; border-radius: 12px; border: 1px solid rgba(255,255,255,0.12); background: rgba(0,0,0,0.25); color: {TX}; padding: 0 14px; font: inherit; font-size: 14px; min-width: 0"></label>' if input_ else ''
    return inp + f'<div style="display: flex; flex-direction: column; gap: 16px">{rows}</div>'

def banner(h, r=20, extra=''):
    return f'<div style="height: {h}px; border-radius: {r}px; background: radial-gradient(520px 220px at 78% 20%, rgba(90,169,255,0.45), transparent 70%), radial-gradient(460px 240px at 18% 90%, rgba(167,139,250,0.35), transparent 70%), linear-gradient(120deg, #1f2a44, #2a2140); position: relative; overflow: hidden; {extra}"><div style="position: absolute; inset: 0; background: repeating-linear-gradient(135deg, rgba(255,255,255,0.025) 0 2px, transparent 2px 14px)"></div></div>'

def page(title, body, w=W, h=900, bg=None):
    h = HS.get(title, h)
    bgc = bg or f'radial-gradient(820px 520px at 88% 0%, #2e3344, transparent 70%), radial-gradient(700px 520px at 0% 100%, #2a2e3d, transparent 70%), {BG}'
    return f'''<!doctype html>
<html lang="ru">
<head>
<meta charset="utf-8">
<title>{title}</title>
<script src="./support.js"></script>
</head>
<body>
<x-dc>
<helmet>
<link rel="stylesheet" href="https://fonts.googleapis.com/css2?family=Montserrat:wght@400;500;600;700&amp;display=swap">
<style>
body{{margin:0}}
.c{{background:rgba(255,255,255,0.04);border:1px solid rgba(255,255,255,0.08);border-radius:18px;display:flex;flex-direction:column;gap:16px;box-sizing:border-box;min-width:0}}
.t{{margin:0;font-size:12px;font-weight:700;letter-spacing:0.09em;text-transform:uppercase;color:{MU}}}
.s{{font-size:12px;color:{MU}}}
input::placeholder{{color:{MU}}}
a{{color:{BL}}}a:hover{{color:#8cc4ff}}
</style>
</helmet>
<div style="width: {w}px; height: {h}px; box-sizing: border-box; padding: 32px; overflow: hidden; font-family: Montserrat, sans-serif; color: {TX}; background: {bgc}; display: flex; flex-direction: column; gap: 20px">
{body}
</div>
</x-dc>
<script type="text/x-dc" data-dc-script data-props='{{"$preview":{{"width":{w},"height":{h}}}}}'>
class Component extends DCLogic {{
renderVals() {{ return {{}}; }}
}}
</script>
</body>
</html>
'''

def cols(*parts, tpl=None, gap=20):
    n = len(parts)
    tpl = tpl or f'repeat({n}, minmax(0, 1fr))'
    return f'<div style="display: grid; grid-template-columns: {tpl}; gap: {gap}px; align-items: start">' + ''.join(parts) + '</div>'
def stack(*parts, gap=20):
    return f'<div style="display: flex; flex-direction: column; gap: {gap}px; min-width: 0">' + ''.join(parts) + '</div>'

STD = {  # стандартные карточки
    'badges': lambda: card(head('Витрина значков', '<span class="s">4 из 9</span>') + badges()),
    'ach': lambda: card(head('Витрина достижений', '<span class="s">4 из 18</span>') + achs()),
    'ach1': lambda: card(head('Витрина достижений', '<span class="s">4 из 18</span>') + achs(1)),
    'about': lambda: card(head('О себе') + about()),
    'stats': lambda: card(head('Статистика Lockstep') + stats3() + week()),
    'together': lambda: card(head('Вы играли вместе') + together()),
    'comments': lambda: card(head('Комментарии · 3', priv('видят друзья')) + comments()),
    'level': lambda: card(head('Уровень Lockstep') + xpbar(big=True) + '<div class="s">Опыт даётся за рейды, совместную игру и достижения.</div>'),
}
V = []
# 1 Симметричный центр
V.append(('Центр', banner(180) + f'<div style="margin-top: -96px; display: flex; flex-direction: column; align-items: center; gap: 10px; text-align: center">{av("user_1", 120, RING)}<div style="display: flex; align-items: center; gap: 10px">{nick()}{lvl()}</div>{status()}{since()}{actions(center=True)}</div>' +
    cols(stack(STD['about'](), STD['level'](), STD['badges'](), STD['ach']()), stack(STD['together'](), STD['stats'](), STD['comments']()))))
# 2 Три равные колонки
V.append(('Три колонки', banner(150) + f'<div style="margin-top: -70px; padding: 0 24px; display: flex; align-items: flex-end; gap: 20px">{av("user_1", 116, RING)}<div style="display: flex; flex-direction: column; gap: 8px; padding-bottom: 6px; flex: 1"><div style="display: flex; align-items: center; gap: 10px">{nick()}{lvl()}{badges_inline()}</div><div style="display: flex; gap: 18px">{status()}{since()}</div></div>{actions()}</div>' +
    cols(stack(STD['about'](), STD['level'](), STD['badges']()), stack(STD['together'](), STD['stats']()), stack(STD['ach1'](), STD['comments']()))))
# 3 Одна колонка
V.append(('Лента в одну колонку', f'<div style="width: 820px; margin: 0 auto; display: flex; flex-direction: column; gap: 20px">' + banner(170) + f'<div style="margin-top: -84px; padding: 0 28px; display: flex; align-items: flex-end; justify-content: space-between; gap: 16px">{av("user_1", 112, RING)}{actions()}</div>' +
    f'<div style="padding: 0 28px; display: flex; flex-direction: column; gap: 8px"><div style="display: flex; align-items: center; gap: 10px">{nick()}{lvl()}</div><div style="display: flex; gap: 18px">{status()}{since()}</div><div style="padding-top: 6px">{about()}</div></div>' +
    STD['together']() + cols(STD['badges'](), STD['level']()) + STD['ach']() + STD['stats']() + STD['comments']() + '</div>'))
# 4 Карточка слева, сетка 2x2 справа
V.append(('Карточка и сетка', cols(card(f'<div style="display: flex; flex-direction: column; align-items: center; gap: 12px; text-align: center">{banner(110, 14, "width: 100%")}<div style="margin-top: -70px">{av("user_1", 112, RING)}</div><div style="display: flex; align-items: center; gap: 10px">{nick(s=28)}{lvl()}</div>{status()}{since()}</div>' + about() + xpbar() + badges(46) + actions(center=True).replace('Пригласить в группу', 'В группу'), 'gap: 18px'),
    stack(cols(STD['together'](), STD['stats']()), STD['ach'](), STD['comments']()), tpl='360px minmax(0, 1fr)')))
# 5 Бенто
V.append(('Бенто', '<div style="display: grid; grid-template-columns: repeat(4, minmax(0, 1fr)); gap: 20px">' +
    card(f'<div style="display: flex; align-items: center; gap: 18px">{av("user_1", 96, RING)}<div style="display: flex; flex-direction: column; gap: 8px"><div style="display: flex; align-items: center; gap: 10px">{nick()}{lvl()}</div>{status()}{since()}</div></div>' + actions(), 'grid-column: span 2') +
    card(head('Уровень') + f'<div style="display: flex; justify-content: center">{ring(112)}</div>', '') + card(head('Вместе') + num('48', 'рейдов с тобой', BL, 40) + num('21 ч · вчера', 'в одном рейде, последний раз', BL, 16)) +
    card(head('О себе') + about(), 'grid-column: span 2') + card(head('Значки') + badges(40, False, 4), 'grid-column: span 2') +
    card(head('Достижения') + achs(2, 4, True), 'grid-column: span 2') + card(head('Статистика') + stats3(22) + week(56), 'grid-column: span 2') +
    card(head('Комментарии · 3', priv('видят друзья')) + comments(2), 'grid-column: span 4') + '</div>'))
# 6 Вкладки
tabs = ''.join(f'<a href="#" style="padding: 12px 18px; border-radius: 12px; font-size: 14px; font-weight: 600; text-decoration: none; {"background: rgba(90,169,255,0.16); color: " + BL if i == 0 else "color: " + MU}">{t}</a>' for i, t in enumerate(['Обзор', 'Достижения', 'Значки', 'Комментарии']))
V.append(('Вкладки', banner(200) + f'<div style="margin-top: -110px; display: flex; flex-direction: column; align-items: center; gap: 10px">{av("user_1", 116, RING)}<div style="display: flex; align-items: center; gap: 10px">{nick()}{lvl()}</div><div style="display: flex; gap: 18px">{status()}{since()}</div>{actions(center=True)}</div>' +
    f'<nav style="display: flex; justify-content: center; gap: 6px; padding: 6px; border-radius: 16px; background: rgba(255,255,255,0.04); align-self: center">{tabs}</nav>' +
    cols(stack(STD['about'](), STD['level'](), STD['badges']()), stack(STD['together'](), STD['stats']()))))
# 7 Пополам
V.append(('Пополам', cols(stack(card(f'<div style="display: flex; align-items: center; gap: 18px">{av("user_1", 104, RING)}<div style="display: flex; flex-direction: column; gap: 8px"><div style="display: flex; align-items: center; gap: 10px">{nick()}{lvl()}</div>{status()}{since()}</div></div>' + about() + xpbar() + actions()), STD['badges'](), STD['ach']()),
    stack(STD['together'](), STD['stats'](), STD['comments']()))))
# 8 Кольцо уровня по центру
V.append(('Уровень в центре', banner(150) + cols(stack(card(head('О себе') + about()), STD['badges']()), f'<div style="display: flex; flex-direction: column; align-items: center; gap: 12px; margin-top: -110px; text-align: center">{av("user_1", 128, RING)}{nick(s=32)}{status()}{since()}{ring(120)}{actions(center=True)}</div>', stack(STD['together'](), card(head('Статистика') + stats3(22))), tpl='minmax(0, 1fr) 380px minmax(0, 1fr)') +
    cols(STD['ach1'](), card(head('Неделя') + week(80)), STD['comments']())))
# 9 Журнал (без карточек, разделители)
hr = '<div style="height: 1px; background: rgba(255,255,255,0.1)"></div>'
sec = lambda t, b: f'<div style="display: grid; grid-template-columns: 220px minmax(0, 1fr); gap: 24px; align-items: start"><h2 class="t" style="padding-top: 4px">{t}</h2><div style="display: flex; flex-direction: column; gap: 14px; min-width: 0">{b}</div></div>'
V.append(('Журнал', f'<div style="display: flex; align-items: center; gap: 28px">{av("user_1", 136, RING)}<div style="display: flex; flex-direction: column; gap: 10px; flex: 1"><div style="display: flex; align-items: center; gap: 12px">{nick(s=48)}{lvl(12, 34)}</div><div style="display: flex; gap: 20px">{status()}{since()}</div>{xpbar("420px")}</div>{actions()}</div>' + hr +
    sec('О себе', f'<p style="margin: 0; font-size: 18px; line-height: 1.55">{ABOUT}</p>') + hr + sec('Вы играли вместе', together()) + hr + sec('Статистика', stats3(30)) + hr +
    sec('Витрина', badges(52) + achs(4, 4, True)) + hr + sec('Комментарии', comments(2))))
# 10 Стекло на сиянии (как программа), зеркальные стороны
glow = 'radial-gradient(900px 600px at 50% -10%, rgba(90,169,255,0.22), transparent 70%), radial-gradient(700px 500px at 100% 100%, rgba(167,139,250,0.18), transparent 70%), radial-gradient(600px 500px at 0% 80%, rgba(61,220,132,0.08), transparent 70%), #14161c'
V.append(('Стекло на сиянии', f'<div style="display: flex; flex-direction: column; align-items: center; gap: 10px; padding-top: 8px; text-align: center">{av("user_1", 128, RING)}<div style="display: flex; align-items: center; gap: 10px">{nick(s=34)}{lvl()}</div><div style="display: flex; gap: 18px">{status()}{since()}</div><div style="max-width: 560px">{about()}</div>{actions(center=True)}</div>' +
    cols(stack(STD['badges'](), STD['level']()), stack(STD['together'](), STD['stats']()), stack(STD['ach1']())) + STD['comments']()))

# 11 Свой профиль (вариант «Центр»): «Редактировать», вместо «Вы играли вместе» - кто что видит
privcard = card(head('Кто что видит', '<a href="#" style="font-size: 13px">Настроить</a>') + ''.join(f'<div style="display: flex; justify-content: space-between; font-size: 14px"><span style="color: {MU}">{a}</span><span>{b}</span></div>' for a, b in [('Профиль', 'Все'), ('Статистика', 'Друзья, кроме 1'), ('Комментарии', 'Друзья'), ('Страна', 'Никто')]))
own = banner(180) + f'<div style="margin-top: -96px; display: flex; flex-direction: column; align-items: center; gap: 10px; text-align: center">{av("me", 120, RING)}<div style="display: flex; align-items: center; gap: 10px">{nick("horr1zzon")}{lvl(14)}</div>{status("в сети", BL)}{since()}{actions(own=True, center=True)}</div>' + cols(stack(STD['about']().replace(ABOUT, 'Собираю группу каждый вечер. Пиши, если нужен четвёртый.'), STD['badges'](), STD['ach']()), stack(privcard, STD['stats'](), STD['comments']().replace('Оставить комментарий', 'Ответить в комментариях')))

# 12 Настройки: приватность и оформление
def seg(sel):
    return '<div role="radiogroup" style="display: inline-flex; padding: 4px; border-radius: 12px; background: rgba(0,0,0,0.3); gap: 4px">' + ''.join(f'<button type="button" role="radio" aria-checked="{"true" if o == sel else "false"}" style="height: 36px; padding: 0 16px; border-radius: 9px; border: none; font: inherit; font-size: 13px; font-weight: 600; {"background: " + BL + "; color: #0a1424" if o == sel else "background: transparent; color: " + MU}">{o}</button>' for o in ['Все', 'Друзья', 'Никто']) + '</div>'
prow = lambda t, d, sel, extra='': f'<div style="display: flex; flex-direction: column; gap: 10px; padding: 14px 0; border-bottom: 1px solid rgba(255,255,255,0.07)"><div style="display: flex; align-items: center; justify-content: space-between; gap: 16px"><div style="display: flex; flex-direction: column; gap: 4px"><div style="font-size: 15px; font-weight: 600">{t}</div><div class="s">{d}</div></div>{seg(sel)}</div>{extra}</div>'
hidden = f'<div style="display: flex; align-items: center; gap: 10px; flex-wrap: wrap"><span class="s">Скрыть от:</span><div style="display: flex; align-items: center; gap: 6px; padding: 4px 10px 4px 4px; border-radius: 20px; background: rgba(255,107,94,0.12); border: 1px solid rgba(255,107,94,0.4); font-size: 13px">{av("user_4", 24, r=12)}user_4<span style="color: {RD}; padding-left: 4px">×</span></div><button type="button" style="height: 32px; padding: 0 12px; border-radius: 16px; border: 1px dashed rgba(255,255,255,0.25); background: transparent; color: {MU}; font: inherit; font-size: 13px">+ выбрать друзей</button></div>'
privacy = card(head('Приватность') + prow('Профиль', 'Кто может открыть профиль целиком', 'Все') + prow('Статистика', 'Рейды, часы, неделя активности, «вы играли вместе»', 'Друзья', hidden) + prow('Комментарии', 'Кто видит стену комментариев. Писать могут только друзья', 'Друзья') + prow('Страна', 'Из Steam, если профиль Steam открытый', 'Никто'), 'flex: 1')
def bnr(t, g, sel=False, lock=None):
    lk = f'<div style="position: absolute; inset: 0; background: rgba(10,12,16,0.6); display: flex; align-items: center; justify-content: center; gap: 6px; font-size: 12px; color: {TX}">{ic(I["lock"], TX, 14)}{lock}</div>' if lock else ''
    return f'<div style="display: flex; flex-direction: column; gap: 6px"><div style="height: 72px; border-radius: 12px; background: {g}; position: relative; overflow: hidden; {"outline: 2px solid " + BL + "; outline-offset: 2px" if sel else ""}">{lk}</div><div class="s">{t}</div></div>'
frames = lambda: '<div style="display: grid; grid-template-columns: repeat(4, minmax(0, 1fr)); gap: 12px">' + ''.join(f'<div style="display: flex; flex-direction: column; align-items: center; gap: 6px; position: relative"><div style="{"outline: 2px solid " + BL + "; outline-offset: 3px; border-radius: 22px" if s else ""}">{av("me", 56, rg)}</div><div class="s" style="text-align: center">{t}</div></div>' for t, rg, s in [('Без рамки', 'rgba(255,255,255,0.08)', False), ('Золото', RING, True), ('Сияние', f'conic-gradient({BL}, {VI}, {BL})', False), ('Отряд · за достижение', f'conic-gradient({GR}, #0f5132, {GR})', False)]) + '</div>'
design = card(head('Оформление') + '<div class="s">Баннер профиля</div><div style="display: grid; grid-template-columns: repeat(3, minmax(0, 1fr)); gap: 12px">' +
    bnr('Сумерки', 'linear-gradient(120deg, #1f2a44, #2a2140)', True) + bnr('Сперанца', 'linear-gradient(120deg, #3a2a1a, #5a3d1e)') + bnr('Голубые врата', 'linear-gradient(120deg, #13314f, #1d5b8f)') +
    bnr('Ночь', 'linear-gradient(120deg, #0e1016, #23263a)') + bnr('Золото', f'linear-gradient(120deg, #3a2c10, {GO})', lock='уровень 20') + bnr('Полуночник', 'linear-gradient(120deg, #1a1036, #3b2a7a)', lock='достижение') + '</div>' +
    '<div class="s">Рамка аватара</div>' + frames() + '<div class="s">Витрины: выбери до 4 значков и до 4 достижений. Остальные видны по кнопке «Все».</div>', 'flex: 1')
settings = f'<div style="display: flex; align-items: center; justify-content: space-between"><div style="display: flex; align-items: center; gap: 14px">{av("me", 48)}<div style="display: flex; flex-direction: column; gap: 4px">{nick("Редактирование профиля", 22)}<div class="s">horr1zzon</div></div></div><div style="display: flex; gap: 10px">{btn("Отмена")}{btn("Сохранить", "primary")}</div></div>' + f'<div style="display: flex; gap: 20px; align-items: flex-start">{privacy}{design}</div>'

boards, order = {}, []
names = []
for i, (t, body) in enumerate(V):
    fn = f'B{i+1:02d}.dc.html'; title = f'Лучший {i+1:02d} · {t}'
    open(f'{R}/{fn}', 'w').write(page(title, body, bg=glow if i == 9 else None)); names.append((fn, title))
open(f'{R}/B11.dc.html', 'w').write(page('Свой профиль · Редактировать', own)); names.append(('B11.dc.html', 'Свой профиль · Редактировать'))
open(f'{R}/B12.dc.html', 'w').write(page('Приватность и оформление', settings)); names.append(('B12.dc.html', 'Приватность и оформление'))
json.dump(names, open('/home/claude/pfwork/names2.json', 'w'), ensure_ascii=False)
print('ok', len(names))
