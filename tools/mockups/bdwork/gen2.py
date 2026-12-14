# Значки v2: современный стиль, форма растёт со ступенью. Рамки v2. Баннеры из gen.py без изменений.
import math, json, os, datetime
exec(open('/home/claude/bdwork/gen.py').read())  # пишет старые доски; ниже перезаписываем стили и рамки

MAT = {
    'steel': ('#f2f4f8', '#8d96a6', '#353b47', '#111318'),
    'bronze': ('#ffe0c8', '#d9804c', '#6e3216', '#160c07'),
    'silver': ('#ffffff', '#cdd6e2', '#5c6879', '#0f1218'),
    'gold': ('#fff7d1', '#f4bd3c', '#8e5c06', '#150e03'),
    'plat': ('#effdff', '#7fe6ff', '#1b7aa3', '#04121a'),
    'obs': ('#fff0c2', '#c78bff', '#2a1748', '#06050b'),
    'rare': ('#e6f3ff', '#4ea6ff', '#123f78', '#060f1d'),
    'epic': ('#f5e9ff', '#b56cff', '#431c78', '#0e0719'),
}


def defs2():
    o = ['<svg width="0" height="0" style="position: absolute" aria-hidden="true"><defs>',
         '<filter id="glow" x="-50%" y="-50%" width="200%" height="200%"><feGaussianBlur stdDeviation="1.1" result="b"/><feMerge><feMergeNode in="b"/><feMergeNode in="SourceGraphic"/></feMerge></filter>',
         '<filter id="soft" x="-50%" y="-50%" width="200%" height="200%"><feGaussianBlur stdDeviation="6"/></filter>',
         '<linearGradient id="sheen" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#fff" stop-opacity=".35"/><stop offset=".5" stop-color="#fff" stop-opacity=".04"/><stop offset="1" stop-color="#fff" stop-opacity="0"/></linearGradient>',
         '<linearGradient id="irid" gradientUnits="userSpaceOnUse" x1="0" y1="0" x2="140" y2="140"><stop offset="0" stop-color="#fff0c2"/><stop offset=".3" stop-color="#ff8ad8"/><stop offset=".55" stop-color="#8b7bff"/><stop offset=".8" stop-color="#5be3ff"/><stop offset="1" stop-color="#fff0c2"/></linearGradient>']
    for k, (l, m, d, f) in MAT.items():
        if k == 'obs':
            o.append('<linearGradient id="m_obs" gradientUnits="userSpaceOnUse" x1="10" y1="10" x2="130" y2="130"><stop offset="0" stop-color="#fff0c2"/><stop offset=".3" stop-color="#ff8ad8"/><stop offset=".55" stop-color="#8b7bff"/><stop offset=".8" stop-color="#5be3ff"/><stop offset="1" stop-color="#ffd27a"/></linearGradient>')
        else:
            o.append(f'<linearGradient id="m_{k}" gradientUnits="userSpaceOnUse" x1="20" y1="10" x2="120" y2="130"><stop offset="0" stop-color="{l}"/><stop offset=".38" stop-color="{m}"/><stop offset=".5" stop-color="{l}"/><stop offset=".62" stop-color="{m}"/><stop offset="1" stop-color="{d}"/></linearGradient>')
        o.append(f'<linearGradient id="t_{k}" gradientUnits="userSpaceOnUse" x1="0" y1="0" x2="0" y2="24"><stop offset="0" stop-color="#fff"/><stop offset="1" stop-color="{l if k != "obs" else "#d9c4ff"}"/></linearGradient>')
        o.append(f'<radialGradient id="h_{k}" cx=".5" cy=".5" r=".5"><stop offset="0" stop-color="{m}" stop-opacity=".55"/><stop offset=".6" stop-color="{m}" stop-opacity=".12"/><stop offset="1" stop-color="{m}" stop-opacity="0"/></radialGradient>')
        o.append(f'<radialGradient id="fc_{k}" cx=".5" cy=".3" r=".8"><stop offset="0" stop-color="{d}"/><stop offset=".7" stop-color="{f}"/><stop offset="1" stop-color="#000"/></radialGradient>')
    o.append('</defs></svg>')
    return ''.join(o)


def P(d, k=1.0):  # путь из 0..100 в поле 140 с центром 70, с масштабом k
    s = 0.92 * k
    return f'<path d="{d}" transform="translate({70 - 50 * s:.2f} {70 - 50 * s:.2f}) scale({s:.3f})"'


SQUIR = 'M50 4C86 4 96 14 96 50S86 96 50 96 4 86 4 50 14 4 50 4Z'
SH2 = {
    'crystal': 'M50 2L92 26V74L50 98L8 74V26Z',
    'shield': 'M50 3L90 13V48C90 72 74 88 50 98C26 88 10 72 10 48V13Z',
    'neon': 'M50 4L90 27V73L50 96L10 73V27Z',
    'orbit': 'M50 6a44 44 0 100 88a44 44 0 100-88Z',
    'mono': 'M30 3H70Q86 3 86 19V81Q86 97 70 97H30Q14 97 14 81V19Q14 3 30 3Z',
    'prism': star(4, 50, 30),
    'wing': 'M50 4L78 18V54C78 72 66 86 50 96C34 86 22 72 22 54V18Z',
    'holo': 'M50 4a46 46 0 100 92a46 46 0 100-92Z',
    'lux': 'M50 2L98 50L50 98L2 50Z',
    'esport': 'M50 2L88 16L96 50L80 88L50 98L20 88L4 50L12 16Z',
    'squircle': SQUIR,
    'crown': star(16, 48, 42, rot=0),
}
# (ключ, название, описание, лицо, вид роста)
STY2 = [('crystal', 'Кристалл', 'Огранённый шестигранник. Грани ловят свет, рисунок светится изнутри. С ростом ступени появляются лучи и ореол.', 'gem', 'rays'),
        ('shield', 'Хром', 'Зеркальный щит, тёмное стекло внутри. С каждой ступенью вокруг добавляется ещё один кант, на высоких камень на гребне.', 'glass', 'layers'),
        ('neon', 'Неон', 'Чёрное стекло и светящийся контур в цвет ступени. Растёт обвесом из острых граней.', 'neon', 'spikes'),
        ('orbit', 'Орбита', 'Шар с орбитами. Каждая ступень добавляет кольцо и спутник.', 'glass', 'rings'),
        ('mono', 'Монолит', 'Вертикальная плитка, как премиальная карта. Сверху растёт корона.', 'chrome', 'crown'),
        ('prism', 'Призма', 'Четырёхлучевая звезда-призма. С ростом лучей становится больше.', 'gem', 'rays'),
        ('wing', 'Эскадрилья', 'Авиационный знак: щит и крылья, которые раскрываются со ступенью.', 'glass', 'wings'),
        ('holo', 'Голограмма', 'Переливающаяся фольга, рисунок вырезан. Растёт кольцами.', 'foil', 'rings'),
        ('lux', 'Люкс', 'Ромб, как ювелирная вставка. Каждая ступень добавляет кант вокруг.', 'glass', 'layers'),
        ('esport', 'Киберспорт', 'Угловатая эмблема в духе киберспортивных лиг. Обрастает лезвиями.', 'chrome', 'spikes'),
        ('squircle', 'Иконка', 'Мягкая объёмная иконка, как в приложениях. С ростом получает свечение и лучи.', 'soft', 'rays'),
        ('crown', 'Розетка', 'Розетка-печать. На высоких ступенях превращается в коронованный орден.', 'glass', 'crown')]


def esc(kind, lvl, mat, back=True, sh=''):
    g = f'url(#m_{mat})'
    o = []
    if back:
        if lvl >= 4:
            o.append(f'<circle cx="70" cy="70" r="{62 if lvl == 4 else 68}" fill="url(#h_{mat})"/>')
        if kind == 'rays' and lvl >= 2:
            n = {2: 4, 3: 8, 4: 12, 5: 16}[lvl]
            ln = {2: 10, 3: 13, 4: 16, 5: 20}[lvl]
            for i in range(n):
                a = i * 360 / n + 45
                long_ = ln if i % 2 == 0 or lvl < 4 else ln * 0.6
                o.append(f'<path d="M70 {70 - 47 - long_:.1f}L{72.6:.1f} {70 - 44}H67.4Z" fill="{g}" transform="rotate({a:.1f} 70 70)"/>')
        if kind == 'wings' and lvl >= 2:
            n = {2: 2, 3: 3, 4: 4, 5: 5}[lvl]
            for s in (-1, 1):
                for j in range(n):
                    y = 50 + j * 9
                    x0, x1 = 70 + s * 30, 70 + s * (66 - j * 5)
                    o.append(f'<path d="M{x0} {y}L{x1} {y - 10 + j * 2}L{x1 - s * 6} {y + 4}L{x0} {y + 8}Z" fill="{g}" stroke="#000" stroke-opacity=".35" stroke-width=".6"/>')
        if kind == 'rings' and lvl >= 1:
            for j in range(min(lvl, 4)):
                rot = [-22, 22, 70, -70][j]
                o.append(f'<ellipse cx="70" cy="70" rx="{64 - j * 2}" ry="{18 + j * 2}" fill="none" stroke="{g}" stroke-width="{2.2 - j * 0.3:.1f}" transform="rotate({rot} 70 70)"/>')
        if kind == 'spikes' and lvl >= 2:
            sets = {2: [(90, 16), (270, 16)], 3: [(90, 20), (270, 20), (0, 14), (180, 12)],
                    4: [(90, 22), (270, 22), (0, 16), (180, 14), (45, 10), (135, 10), (225, 10), (315, 10)],
                    5: [(90, 26), (270, 26), (0, 20), (180, 16), (45, 13), (135, 13), (225, 13), (315, 13), (22, 8), (158, 8), (202, 8), (338, 8)]}[lvl]
            for a, ln in sets:
                o.append(f'<path d="M70 {70 - 44 - ln}L76 {70 - 36}L70 {70 - 40}L64 {70 - 36}Z" fill="{g}" stroke="#000" stroke-opacity=".3" stroke-width=".5" transform="rotate({a} 70 70)"/>')
        if kind == 'layers' and lvl >= 1:
            for j in range(lvl):
                o.append(P(sh, 1.0 + 0.075 * (j + 1)) + f' fill="none" stroke="{g}" stroke-width="{1.8 - 0.25 * j:.2f}" stroke-opacity="{0.95 - 0.13 * j:.2f}"/>')
        if kind == 'crown' and lvl >= 4:
            for s in (-1, 1):
                for k in range(5):
                    a = math.radians(90 + s * (40 + k * 18))
                    x, y = 70 + 58 * math.cos(a), 70 + 58 * math.sin(a)
                    o.append(f'<ellipse cx="{x:.1f}" cy="{y:.1f}" rx="7" ry="2.8" fill="{g}" transform="rotate({math.degrees(a) + 90 + s * 35:.0f} {x:.1f} {y:.1f})"/>')
    else:  # поверх основы
        if kind == 'crown' and lvl >= 3:
            gems = '' if lvl < 5 else '<circle cx="70" cy="9" r="2.6" fill="#fff"/>'
            o.append(f'<path d="M50 24L48 8L59 16L70 3L81 16L92 8L90 24Z" fill="{g}" stroke="#000" stroke-opacity=".4" stroke-width=".8"/><circle cx="59" cy="16" r="1.8" fill="#fff" fill-opacity=".8"/><circle cx="81" cy="16" r="1.8" fill="#fff" fill-opacity=".8"/>{gems}')
        if kind in ('wings', 'layers') and lvl >= 4:
            o.append(f'<path d="M70 0L76 9L70 16L64 9Z" fill="{g}" stroke="#000" stroke-opacity=".4" stroke-width=".6"/><path d="M70 3L73.5 9L70 13Z" fill="#fff" fill-opacity=".6"/>')
        if kind == 'rings' and lvl >= 2:
            for j in range(min(lvl - 1, 3)):
                a = math.radians([30, 200, 300][j])
                o.append(f'<circle cx="{70 + 63 * math.cos(a):.1f}" cy="{70 + 19 * math.sin(a):.1f}" r="3.2" fill="#fff" filter="url(#glow)" transform="rotate({[-22, 22, 70][j]} 70 70)"/>')
    return ''.join(o)


def badge2(style, face, kind_esc, kind, mat, lvl, num='', size=96):
    l, m, d, f = MAT[mat]
    g = f'url(#m_{mat})'
    sh = SH2[style]
    o = [esc(kind_esc, lvl, mat, True, sh)]
    # кант: с 1-й ступени двойной, с 3-й тройной
    if lvl >= 3:
        o.append(P(sh, 1.07) + f' fill="none" stroke="{g}" stroke-width="1.4" stroke-opacity=".7"/>')
    if lvl >= 1:
        o.append(P(sh, 1.0) + f' fill="{g}"/>')
    else:
        o.append(P(sh, 1.0) + f' fill="{m}"/>')
    inner = 0.86 if style not in ('lux', 'prism') else 0.8
    if face == 'gem':
        o.append(P(sh, inner) + f' fill="url(#fc_{mat})"/>')
        # грани: лучи от центра к вершинам
        o.append(P(sh, inner) + f' fill="none" stroke="{l}" stroke-opacity=".25" stroke-width="1"/>')
        for i in range(6 if style == 'crystal' else 4):
            a = math.radians(-90 + i * (60 if style == 'crystal' else 90))
            r = 46 * 0.92 * inner
            o.append(f'<path d="M70 70L{70 + r * math.cos(a):.1f} {70 + r * math.sin(a):.1f}" stroke="{l}" stroke-opacity=".18"/>')
        o.append(f'<path d="M70 70L{70 - 40 * 0.92 * inner:.1f} {70 - 22:.1f}L70 {70 - 46 * 0.92 * inner:.1f}Z" fill="#fff" fill-opacity=".07"/>')
    elif face == 'chrome':
        o.append(P(sh, inner) + f' fill="url(#fc_{mat})"/>')
        o.append(P(sh, inner * 0.94) + f' fill="none" stroke="{g}" stroke-width="1.2"/>')
    elif face == 'neon':
        o.append(P(sh, 0.9) + f' fill="#07080c"/>')
        o.append(P(sh, 0.9) + f' fill="none" stroke="{l if mat != "obs" else "url(#irid)"}" stroke-width="2.4" filter="url(#glow)"/>')
    elif face == 'foil':
        o.append(P(sh, inner) + ' fill="url(#irid)" fill-opacity=".9"/>')
        o.append(P(sh, inner) + f' fill="{d}" fill-opacity=".35"/>')
    elif face == 'soft':
        o.append(P(sh, inner) + f' fill="{m}"/>')
        o.append(P(sh, inner) + f' fill="url(#fc_{mat})" fill-opacity=".55"/>')
    else:  # glass
        o.append(P(sh, inner) + f' fill="url(#fc_{mat})"/>')
    # блик стекла по верхней половине
    o.append(f'<clipPath id="c_{style}_{mat}_{lvl}_{kind}{num}">' + P(sh, inner) + '/></clipPath>')
    o.append(f'<rect x="0" y="0" width="140" height="70" fill="url(#sheen)" clip-path="url(#c_{style}_{mat}_{lvl}_{kind}{num})"/>')
    o.append(esc(kind_esc, lvl, mat, False, sh))
    # рисунок: светится
    gs = 44 if num else 50
    if style in ('lux', 'prism'): gs -= 8
    gy = 66 if num else 70
    k = gs / 24
    tr = f'translate({70 - 12 * k:.2f} {gy - 12 * k:.2f}) scale({k:.3f})'
    col = f'url(#t_{mat})'
    if face in ('foil',):
        col = '#0a0a12'
    gl = GLYPH[kind]
    o.append(f'<g transform="{tr}" fill="none" stroke="{col}" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round" {"" if face == "foil" else "filter=\"url(#glow)\""}>{gl}</g>')
    if num:
        fs = 12.5 if len(num) < 4 else 11 if len(num) < 5 else 10
        w = len(num) * fs * 0.66 + 14
        y = 104 if style not in ('lux', 'prism') else 98
        o.append(f'<rect x="{70 - w / 2:.1f}" y="{y - 8:.1f}" width="{w:.1f}" height="16" rx="8" fill="#0b0c12" fill-opacity=".92" stroke="{g}" stroke-width="1.2"/>')
        o.append(f'<text x="70" y="{y + 4.2:.1f}" text-anchor="middle" font-family="Montserrat, sans-serif" font-weight="700" font-size="{fs}" fill="{l if mat != "obs" else "#fff0c2"}" letter-spacing=".3">{num}</text>')
    return f'<svg width="{size}" height="{size}" viewBox="0 0 140 140" aria-hidden="true">{"".join(o)}</svg>'


def lv(i, n):
    return round(i * 5 / (n - 1)) if n > 1 else 0


def cell2(svg, t, sub=''):
    s = f'<div style="font-size: 11px; color: {MU}">{sub}</div>' if sub else ''
    return f'<div style="display: flex; flex-direction: column; align-items: center; gap: 4px; width: 104px; text-align: center">{svg}<div style="font-size: 12px; font-weight: 600; line-height: 1.25">{t}</div>{s}</div>'


ACH_LV = {'обычное': 0, 'редкое': 2, 'эпическое': 4, 'легендарное': 5}


def style2_board(i, st, name, desc, face, ek):
    B = lambda kind, m, lvl, n='', s=96: badge2(st, face, ek, kind, m, lvl, n, s)
    sm = lambda kind, m, lvl, n: f'<div style="display: flex; gap: 8px; align-items: center">{B(kind, m, lvl, n, 40)}{B(kind, m, lvl, n, 24)}</div>'
    body = defs2() + head(f'{i + 1:02d}. {name}', desc) + \
        sect('Рейды', [cell2(B('raid', m, lv(j, 10), n), t) for j, (n, t, m) in enumerate(RAIDS)], 'форма растёт вместе со ступенью') + \
        sect('Часы в рейдах', [cell2(B('hours', m, lv(j, 8), n), t) for j, (n, t, m) in enumerate(HOURS)]) + \
        sect('Дни подряд', [cell2(B('streak', m, lv(j, 7), n), t) for j, (n, t, m) in enumerate(STREAK)]) + \
        sect('Заслуга лет', [cell2(B('tenure', m, lv(j, 7), n), t) for j, (n, t, m) in enumerate(TENURE)]) + \
        '<div style="display: flex; gap: 40px; flex-wrap: wrap">' + \
        sect('Охотник за ошибками', [cell2(B('bug', m, j + 1, n), t) for j, (n, t, m) in enumerate(TIERS5)]) + \
        sect('Автор идеи', [cell2(B('idea', m, j + 1, n), t) for j, (n, t, m) in enumerate(TIERS5)]) + '</div>' + \
        sect('Выдаются вручную', [cell2(B(k, m, {'creator': 3, 'mod': 3, 'studio': 5}[k]), t) for k, t, m in SPECIAL]) + \
        sect('Достижения', [cell2(B(k, m, ACH_LV[r], n), t, r) for k, n, t, m, r in ACH]) + \
        sect('Размер в программе: 40 и 24 px', [sm('raid', 'gold', 3, '1000'), sm('hours', 'silver', 2, '250'), sm('bug', 'plat', 4, 'IV'), sm('studio', 'obs', 5, ''), sm('pair', 'epic', 4, '200')])
    return page(f'{i + 1:02d} {name}', body, 1360, 1700)


# ---------- рамки v2 ----------
FR2_CSS = FR_CSS + '''
@keyframes spinr{to{transform:rotate(-360deg)}}
@keyframes breathe{0%,100%{opacity:.55;transform:scale(.96)}50%{opacity:1;transform:scale(1.04)}}
@keyframes flick{0%,100%{opacity:.7}45%{opacity:1}55%{opacity:.85}}'''

A0 = 200  # поле рамки


def avc(s=112):
    return f'<img src="{AV_ME}" alt="" style="position: absolute; left: {(A0 - s) / 2}px; top: {(A0 - s) / 2}px; width: {s}px; height: {s}px; border-radius: 50%; object-fit: cover">'


def fsvg(inner, anim=''):
    st = f'position: absolute; left: 0; top: 0{"; " + anim if anim else ""}'
    return f'<svg width="{A0}" height="{A0}" viewBox="0 0 200 200" style="{st}" aria-hidden="true">{inner}</svg>'


def arcs(r, n, gap, col, w):
    o = ''
    seg = 360 / n
    for i in range(n):
        a0, a1 = math.radians(i * seg + gap / 2 - 90), math.radians((i + 1) * seg - gap / 2 - 90)
        o += f'<path d="M{100 + r * math.cos(a0):.1f} {100 + r * math.sin(a0):.1f}A{r} {r} 0 0 1 {100 + r * math.cos(a1):.1f} {100 + r * math.sin(a1):.1f}" fill="none" stroke="{col}" stroke-width="{w}" stroke-linecap="round"/>'
    return o


def wings_frame(col, n=5, span=1.0):
    o = ''
    for s in (-1, 1):
        for j in range(n):
            y = 72 + j * 13
            x0, x1 = 100 + s * 56, 100 + s * (96 - j * 7) * span if span == 1 else 100 + s * (96 - j * 7)
            o += f'<path d="M{x0} {y}L{x1} {y - 16 + j * 3}L{x1 - s * 8} {y + 5}L{x0} {y + 10}Z" fill="{col}" stroke="#000" stroke-opacity=".35" stroke-width=".8"/>'
    return o


def shards(col, n=10, r0=62, r1=92, seed=3):
    import random
    rnd = random.Random(seed)
    o = ''
    for i in range(n):
        a = i * 360 / n + rnd.uniform(-8, 8)
        ln = rnd.uniform(r1 - 14, r1)
        o += f'<path d="M100 {100 - ln:.1f}L106 {100 - r0:.1f}L100 {100 - r0 + 6:.1f}L94 {100 - r0:.1f}Z" fill="{col}" transform="rotate({a:.0f} 100 100)"/>'
    return o


FDEF = defs2()
FR2 = [
    # бесплатные: статичные, сдержанные, но современные
    ('Сегменты', '100 рейдов', fsvg(arcs(64, 6, 10, 'url(#m_steel)', 4)), False),
    ('Медь', '7 дней подряд', fsvg(f'<circle cx="100" cy="100" r="64" fill="none" stroke="url(#m_bronze)" stroke-width="3"/>' + arcs(70, 24, 8, '#d9804c', 2)), False),
    ('Хромовый венок', 'Год в Lockstep', fsvg(f'<circle cx="100" cy="100" r="62" fill="none" stroke="url(#m_silver)" stroke-width="2.5"/>' + ''.join(f'<ellipse cx="{100 + 70 * math.cos(math.radians(90 + s * (30 + k * 14))):.1f}" cy="{100 + 70 * math.sin(math.radians(90 + s * (30 + k * 14))):.1f}" rx="8" ry="3" fill="url(#m_silver)" transform="rotate({90 + s * (30 + k * 14) + 90 + s * 35} {100 + 70 * math.cos(math.radians(90 + s * (30 + k * 14))):.1f} {100 + 70 * math.sin(math.radians(90 + s * (30 + k * 14))):.1f})"/>' for s in (-1, 1) for k in range(8))), False),
    ('Золотой гекс', '1000 рейдов', fsvg('<path d="M100 26L164 63V137L100 174L36 137V63Z" fill="none" stroke="url(#m_gold)" stroke-width="6" stroke-linejoin="round"/><path d="M100 18L171 59V141L100 182L29 141V59Z" fill="none" stroke="#f4bd3c" stroke-opacity=".5" stroke-width="1.2"/><circle cx="100" cy="18" r="4" fill="#fff7d1"/>'), 'hex'),
    ('Ветеран', '2000 часов', fsvg('<circle cx="100" cy="100" r="64" fill="none" stroke="url(#m_gold)" stroke-width="4"/>' + ''.join(f'<path d="{star(5, 8, 3.4, cx, 168)}" fill="url(#m_gold)"/>' for cx in (80, 100, 120)) + arcs(72, 2, 120, '#f4bd3c', 1.5)), False),
    ('Отряд', 'Отряд 50', fsvg('<circle cx="100" cy="100" r="64" fill="none" stroke="url(#m_rare)" stroke-width="3"/>' + ''.join(f'<path d="M86 {166 + j * 7}L100 {174 + j * 7}L114 {166 + j * 7}" fill="none" stroke="#e6f3ff" stroke-width="3" stroke-linecap="round" stroke-linejoin="round"/>' for j in range(3))), False),
    ('Прицел', 'Охотник за ошибками III', fsvg('<circle cx="100" cy="100" r="63" fill="none" stroke="#ff5b6e" stroke-width="2"/>' + ''.join(f'<path d="M100 {y0}V{y1}" stroke="#ff8a98" stroke-width="3" stroke-linecap="round" transform="rotate({a} 100 100)"/>' for a in (0, 90, 180, 270) for y0, y1 in [(18, 40)]) + arcs(70, 4, 50, '#ff5b6e', 2)), False),
    ('Чертёж', 'Автор идеи III', fsvg('<circle cx="100" cy="100" r="63" fill="none" stroke="url(#m_gold)" stroke-width="1.6" stroke-dasharray="5 4"/><circle cx="100" cy="100" r="70" fill="none" stroke="#f4bd3c" stroke-opacity=".6"/><path d="M100 22V40M100 160V178M22 100H40M160 100H178" stroke="#fff7d1" stroke-width="2"/>'), False),
    # магазин: крупные, объёмные, с анимацией
    ('Крылья', 'с анимацией', fsvg(wings_frame('url(#m_silver)', 5)) + fsvg('<circle cx="100" cy="100" r="62" fill="none" stroke="url(#m_silver)" stroke-width="5"/><path d="M100 22L108 34L100 44L92 34Z" fill="url(#m_plat)"/>') + fsvg('<circle cx="100" cy="100" r="68" fill="none" stroke="#7fe6ff" stroke-opacity=".6" stroke-width="2" stroke-dasharray="40 300"/>', 'animation: spin 3s linear infinite'), True),
    ('Корона', 'с анимацией', fsvg('<circle cx="100" cy="100" r="68" fill="url(#h_gold)" style="animation: breathe 2.8s ease-in-out infinite; transform-origin: 100px 100px"/>') + fsvg('<circle cx="100" cy="100" r="62" fill="none" stroke="url(#m_gold)" stroke-width="6"/><path d="M66 48L60 14L82 32L100 4L118 32L140 14L134 48Z" fill="url(#m_gold)" stroke="#000" stroke-opacity=".35"/><circle cx="100" cy="20" r="4" fill="#fff"/><circle cx="82" cy="32" r="2.5" fill="#ff5b6e"/><circle cx="118" cy="32" r="2.5" fill="#5be3ff"/>' + ''.join(f'<ellipse cx="{100 + 72 * math.cos(math.radians(90 + s * (40 + k * 16))):.1f}" cy="{100 + 72 * math.sin(math.radians(90 + s * (40 + k * 16))):.1f}" rx="9" ry="3.4" fill="url(#m_gold)" transform="rotate({90 + s * (40 + k * 16) + 90 + s * 35} {100 + 72 * math.cos(math.radians(90 + s * (40 + k * 16))):.1f} {100 + 72 * math.sin(math.radians(90 + s * (40 + k * 16))):.1f})"/>' for s in (-1, 1) for k in range(6))), True),
    ('Кристаллы', 'с анимацией', fsvg(shards('url(#m_plat)', 12, 62, 94), 'animation: spin 24s linear infinite') + fsvg('<circle cx="100" cy="100" r="62" fill="none" stroke="url(#m_plat)" stroke-width="4" filter="url(#glow)"/>'), True),
    ('Пульсар', 'с анимацией', fsvg(''.join(f'<path d="M100 {100 - 96}L103 {100 - 66}H97Z" fill="#7fe6ff" transform="rotate({a} 100 100)"/>' for a in range(0, 360, 15)), 'animation: flick 1.6s ease-in-out infinite') + fsvg('<circle cx="100" cy="100" r="64" fill="none" stroke="#7fe6ff" stroke-width="3" filter="url(#glow)"/><circle cx="100" cy="100" r="70" fill="none" stroke="#7fe6ff" stroke-opacity=".35"/>'), True),
    ('Плазма', 'с анимацией', '<div style="position: absolute; inset: 30px; border-radius: 50%; background: conic-gradient(#ff3d6e, #ffb13d, #3dd9ff, #a970ff, #ff3d6e); filter: blur(10px); animation: spin 4s linear infinite"></div><div style="position: absolute; inset: 36px; border-radius: 50%; background: conic-gradient(#ff3d6e, #ffb13d, #3dd9ff, #a970ff, #ff3d6e); animation: spin 4s linear infinite"></div><div style="position: absolute; inset: 42px; border-radius: 50%; background: #16181e"></div>', True),
    ('Гироскоп', 'с анимацией', fsvg('<ellipse cx="100" cy="100" rx="92" ry="30" fill="none" stroke="url(#m_gold)" stroke-width="2.4" transform="rotate(-24 100 100)"/>', 'animation: spin 9s linear infinite') + fsvg('<ellipse cx="100" cy="100" rx="90" ry="26" fill="none" stroke="url(#m_silver)" stroke-width="2" transform="rotate(36 100 100)"/><circle cx="190" cy="100" r="4" fill="#fff" transform="rotate(36 100 100)"/>', 'animation: spinr 7s linear infinite') + fsvg('<circle cx="100" cy="100" r="62" fill="none" stroke="url(#m_gold)" stroke-width="4"/>'), True),
    ('Голограмма', 'с анимацией', '<div style="position: absolute; inset: 30px; border-radius: 50%; background: linear-gradient(135deg, #b8fff4, #a9b8ff, #ffb8e9, #fff2a8, #b8fff4); animation: hue 5s linear infinite"></div><div style="position: absolute; inset: 37px; border-radius: 50%; background: #16181e"></div>' + fsvg(shards('url(#irid)', 8, 70, 92, 5), 'animation: spinr 18s linear infinite; opacity: .85'), True),
    ('Обсидиан', 'с анимацией', fsvg(wings_frame('#0b0c10', 4).replace('stroke="#000" stroke-opacity=".35"', 'stroke="url(#m_obs)" stroke-opacity="1"') + '<circle cx="100" cy="100" r="64" fill="none" stroke="#0b0c10" stroke-width="9"/><circle cx="100" cy="100" r="64" fill="none" stroke="url(#m_obs)" stroke-width="1.5"/><path d="M100 18L108 30L100 42L92 30Z" fill="url(#m_obs)"/>') + fsvg('<circle cx="100" cy="100" r="64" fill="none" stroke="#fff0c2" stroke-width="3" stroke-dasharray="30 372" filter="url(#glow)"/>', 'animation: spin 2.6s linear infinite'), True),
]


def frame2_cell(i, n, sub, inner, paid):
    img = avc(112)
    if paid == 'hex':
        img = img.replace('border-radius: 50%', 'clip-path: polygon(50% 0, 100% 25%, 100% 75%, 50% 100%, 0 75%, 0 25%); border-radius: 0'); paid = False
    body = inner + img
    tag = f'<div style="font-size: 11px; font-weight: 600; padding: 3px 8px; border-radius: 6px; background: {"rgba(90,169,255,.14)" if paid else "rgba(232,176,74,.14)"}; color: {"#8cc4ff" if paid else "#e8b04a"}">{"Магазин" if paid else "За достижение"}</div>'
    return (f'<div style="display: flex; flex-direction: column; align-items: center; gap: 8px; padding: 14px 8px 18px; border-radius: 14px; background: rgba(255,255,255,0.035); border: 1px solid rgba(255,255,255,0.07)">'
            f'<div style="position: relative; width: {A0}px; height: {A0}px">{body}</div>'
            f'<div style="font-size: 14px; font-weight: 700">{i + 1:02d}. {n}</div>{tag}<div style="font-size: 12px; color: {MU}; text-align: center">{sub}</div></div>')


FR2_BODY = FDEF + head('Рамки аватара', '01–08 за достижения: статичные, строгие, купить нельзя. 09–16 для магазина: крупные, выходят за аватар, с анимацией. Под рамкой написано, за что она.') + \
    grid([frame2_cell(i, n, s, inner, p) for i, (n, s, inner, p) in enumerate(FR2)], 4)

# ---------- запись ----------
for f in os.listdir(R):
    if f.startswith('S') and f.endswith('.dc.html'): os.remove(f'{R}/{f}')
files = []
for i, (st, name, desc, face, ek) in enumerate(STY2):
    files.append((f'S{i + 1:02d}.dc.html', f'{i + 1:02d} · {name}', style2_board(i, st, name, desc, face, ek)))
files.append(('Frames.dc.html', 'Рамки аватара', page('Рамки аватара', FR2_BODY, 1360, 1300, FR2_CSS)))
HS2 = json.load(open('/home/claude/bdwork/hs2.json')) if os.path.exists('/home/claude/bdwork/hs2.json') else {}
idx = json.load(open(f'{R}/canvas.json'))
for fn, t, html in files:
    h0 = 1700 if fn.startswith('S') else 1300
    h = HS2.get(fn, h0)
    html = html.replace(f'min-height: {h0}px', f'min-height: {h}px').replace(f'"height":{h0}', f'"height":{h}')
    open(f'{R}/{fn}', 'w').write(html)
    idx['boards'].setdefault(fn, {'w': 1360})
    idx['boards'][fn].update(h=h, title=t)
for fn in list(idx['boards']):
    if fn.startswith('S') and not os.path.exists(f'{R}/{fn}'):
        del idx['boards'][fn]
idx['order'] = ['Main.dc.html', 'Frames.dc.html', 'Banners.dc.html'] + sorted(f for f in idx['boards'] if f.startswith('S'))
first = ['Main.dc.html', 'Frames.dc.html', 'Banners.dc.html']
x = 0
for fn in first:
    idx['boards'][fn].update(x=x, y=0); x += 1440
top = max(idx['boards'][f]['h'] for f in first)
y = top + 360
styl = idx['order'][3:]
for r in range(0, len(styl), 4):
    x = 0
    for fn in styl[r:r + 4]:
        idx['boards'][fn].update(x=x, y=y, w=1360); x += 1440
    y += max(idx['boards'][f]['h'] for f in styl[r:r + 4]) + 120
idx['notes'] = {'t2': {'x': 0, 'y': top + 60, 'text': '12 стилей значков', 'kind': 'title1', 'maxW': 4 * 1360 + 3 * 80}}
json.dump(idx, open(f'{R}/canvas.json', 'w'), ensure_ascii=False, indent=1)
print('ok', len(styl))
