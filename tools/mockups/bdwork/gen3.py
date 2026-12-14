# Баннеры v3: многослойные сцены. Каждый показан в шапке профиля (аватар, ник, статус, значки).
import math, random, json, os
src = open('/home/claude/bdwork/gen2.py').read().split('# ---------- рамки v2')[0]
src = src.replace("exec(open('/home/claude/bdwork/gen.py').read())", "exec(open('/home/claude/bdwork/gen.py').read().replace('/mnt/user-data/outputs/artifacts/29960bba-ad09-4bf2-bd4b-9dc51a335359/project', '/tmp/junk'))")
exec(src)  # старые доски уходят в /tmp/junk
R = '/mnt/user-data/outputs/artifacts/29960bba-ad09-4bf2-bd4b-9dc51a335359/project'

BW, BH = 630, 190


def lin(id_, stops, x2=0, y2=1):
    s = ''.join(f'<stop offset="{o}" stop-color="{c}"{f" stop-opacity={chr(34)}{a}{chr(34)}" if a is not None else ""}/>' for o, c, a in [(t + (None,))[:3] for t in stops])
    return f'<linearGradient id="{id_}" x1="0" y1="0" x2="{x2}" y2="{y2}">{s}</linearGradient>'


def rad(id_, stops, cx=.5, cy=.5, r=.5):
    s = ''.join(f'<stop offset="{o}" stop-color="{c}" stop-opacity="{a}"/>' for o, c, a in stops)
    return f'<radialGradient id="{id_}" cx="{cx}" cy="{cy}" r="{r}">{s}</radialGradient>'


def ridge(seed, y0, amp, rough, step=10):
    rnd = random.Random(seed)
    pts, y = [], y0
    ph = rnd.uniform(0, 6)
    for x in range(0, BW + step, step):
        y = y0 + amp * math.sin(x / 90 + ph) + amp * 0.5 * math.sin(x / 37 + ph * 2) + rnd.uniform(-rough, rough)
        pts.append(f'L{x} {y:.1f}')
    return f'M0 {BH}' + ''.join(pts) + f'L{BW} {BH}Z'


def dust(seed, n, col, rmax=1.4, y0=0, y1=BH, op=(0.2, 0.8)):
    rnd = random.Random(seed)
    return ''.join(f'<circle cx="{rnd.uniform(0, BW):.0f}" cy="{rnd.uniform(y0, y1):.0f}" r="{rnd.uniform(.4, rmax):.1f}" fill="{col}" fill-opacity="{rnd.uniform(*op):.2f}"/>' for _ in range(n))


def skyline(seed, base, hmin, hmax, col, wmin=14, wmax=40, lights=None, op=1):
    rnd = random.Random(seed)
    x, o = -10, ''
    while x < BW + 10:
        w = rnd.randint(wmin, wmax); h = rnd.randint(hmin, hmax)
        o += f'<rect x="{x}" y="{base - h}" width="{w}" height="{h + 2}" fill="{col}" fill-opacity="{op}"/>'
        if rnd.random() < .3:
            o += f'<rect x="{x + w / 2 - 1}" y="{base - h - rnd.randint(6, 18)}" width="2" height="20" fill="{col}" fill-opacity="{op}"/>'
        if lights:
            for _ in range(rnd.randint(1, 6)):
                o += f'<rect x="{x + rnd.randint(2, max(3, w - 4))}" y="{base - rnd.randint(4, max(5, h - 4))}" width="2" height="2" fill="{rnd.choice(lights)}" fill-opacity="{rnd.uniform(.5, 1):.2f}"/>'
        x += w + rnd.randint(-2, 3)
    return o


def lowpoly(seed, c1, c2, c3):
    rnd = random.Random(seed)
    cols, rows = 14, 5
    P_ = [[(c * BW / (cols - 1) + (rnd.uniform(-18, 18) if 0 < c < cols - 1 else 0), r * BH / (rows - 1) + (rnd.uniform(-14, 14) if 0 < r < rows - 1 else 0)) for c in range(cols)] for r in range(rows)]

    def mix(a, b, t):
        a, b = int(a[1:], 16), int(b[1:], 16)
        return '#%02x%02x%02x' % tuple(int(((a >> s) & 255) * (1 - t) + ((b >> s) & 255) * t) for s in (16, 8, 0))
    o = ''
    for r in range(rows - 1):
        for c in range(cols - 1):
            for tri in ((P_[r][c], P_[r][c + 1], P_[r + 1][c]), (P_[r][c + 1], P_[r + 1][c + 1], P_[r + 1][c])):
                cx = sum(p[0] for p in tri) / 3; cy = sum(p[1] for p in tri) / 3
                t = cx / BW
                col = mix(c1, c2, t) if t < .6 else mix(c2, c3, (t - .6) / .4)
                lightk = 0.55 + 0.45 * (1 - cy / BH) + rnd.uniform(-.12, .12)
                o += f'<path d="M{tri[0][0]:.0f} {tri[0][1]:.0f}L{tri[1][0]:.0f} {tri[1][1]:.0f}L{tri[2][0]:.0f} {tri[2][1]:.0f}Z" fill="{col}" fill-opacity="{min(1, lightk):.2f}" stroke="{col}" stroke-width=".6"/>'
    return o


def vignette(id_):
    return rad(id_, [(0, '#000', 0), (.7, '#000', 0), (1, '#000', .55)], r=.75) , f'<rect width="{BW}" height="{BH}" fill="url(#{id_})"/>'


def scene(i, defs, body, cls=''):
    vd, vr = vignette(f'vg{i}')
    return f'<svg width="{BW}" height="{BH}" viewBox="0 0 {BW} {BH}" preserveAspectRatio="xMidYMid slice" style="position: absolute; inset: 0" aria-hidden="true"><defs>{defs}{vd}</defs>{body}{vr}</svg>'


B = []
# 01 Пустошь на закате
B.append(('Пустошь на закате', 'Год в Lockstep', scene(1,
    lin('s1', [(0, '#1c1430'), (.45, '#6b2f4a'), (.75, '#d9733a'), (1, '#f3b56a')]) + rad('sun1', [(0, '#fff3cf', 1), (.25, '#ffd08a', .9), (1, '#ff9a4a', 0)]) +
    lin('d1a', [(0, '#a4582e'), (1, '#4a2414')]) + lin('d1b', [(0, '#7a3d1f'), (1, '#2b140a')]) + lin('d1c', [(0, '#4a2412'), (1, '#140804')]),
    f'<rect width="{BW}" height="{BH}" fill="url(#s1)"/><circle cx="430" cy="104" r="120" fill="url(#sun1)"/><circle cx="430" cy="104" r="26" fill="#fff1c9"/>'
    + ''.join(f'<path d="M0 {60 + j * 9}H{BW}" stroke="#ffd7a0" stroke-opacity=".06" stroke-width="3"/>' for j in range(6))
    + f'<g fill="#3a1d1a" fill-opacity=".55">{skyline(11, 128, 10, 46, "#3a1d1a", 10, 30)}</g>'
    + f'<path d="{ridge(1, 128, 7, 1)}" fill="url(#d1a)"/><path d="{ridge(2, 148, 10, 1)}" fill="url(#d1b)"/><path d="{ridge(3, 170, 9, 1)}" fill="url(#d1c)"/>'
    + dust(4, 70, '#ffe2b0', 1.1, 60, 170))))
# 02 Ночной город
B.append(('Ночной город', '500 рейдов', scene(2,
    lin('s2', [(0, '#05070f'), (.7, '#121a33'), (1, '#2a2350')]) + rad('m2', [(0, '#dfe8ff', 1), (.2, '#a9bfff', .5), (1, '#5a6fd8', 0)]) + lin('f2', [(0, '#3d4b8a', 0), (1, '#3d4b8a', .5)]),
    f'<rect width="{BW}" height="{BH}" fill="url(#s2)"/>' + dust(5, 90, '#ffffff', 1, 0, 100) + f'<circle cx="120" cy="50" r="70" fill="url(#m2)"/><circle cx="120" cy="50" r="14" fill="#eef3ff"/>'
    + skyline(21, 150, 40, 110, '#141a30', 16, 40, ['#ffd27a', '#7fd1ff'], .9) + f'<rect y="110" width="{BW}" height="80" fill="url(#f2)"/>' + skyline(22, 190, 30, 70, '#090c18', 20, 50, ['#ffb35a', '#ff6b8a', '#7fd1ff'])
    + f'<rect y="176" width="{BW}" height="14" fill="#05070f"/>')))
# 03 Тактическая карта
tac = ''.join(f'<path d="M{x} 0V{BH}" stroke="#7fd1b9" stroke-opacity=".08"/>' for x in range(0, BW, 30)) + ''.join(f'<path d="M0 {y}H{BW}" stroke="#7fd1b9" stroke-opacity=".08"/>' for y in range(0, BH, 30))
B.append(('Тактическая карта', 'Отряд 10', scene(3,
    rad('z3', [(0, '#3ddc84', .28), (1, '#3ddc84', 0)]),
    f'<rect width="{BW}" height="{BH}" fill="#0c1513"/>' + tac + contour(0.4, '#7fd1b9', 13).replace('M0', 'M-10') + f'<circle cx="420" cy="90" r="90" fill="url(#z3)"/>'
    + '<circle cx="420" cy="90" r="60" fill="none" stroke="#3ddc84" stroke-opacity=".5" stroke-dasharray="3 5"/><circle cx="420" cy="90" r="30" fill="none" stroke="#3ddc84" stroke-opacity=".35"/>'
    + '<path d="M180 140C240 70 330 150 420 90S520 40 590 70" fill="none" stroke="#e8b04a" stroke-width="2" stroke-dasharray="6 5"/>'
    + ''.join(f'<g transform="translate({x} {y})"><path d="M0 0C-7 -9 -7 -16 0 -16S7 -9 0 0Z" fill="{c}"/><circle cy="-10.5" r="2.4" fill="#0c1513"/></g>' for x, y, c in [(180, 140, '#e8b04a'), (420, 92, '#3ddc84'), (590, 70, '#ff6b6b')])
    + ''.join(f'<text x="{x}" y="{y}" font-family="Montserrat, sans-serif" font-size="8" font-weight="600" fill="#7fd1b9" fill-opacity=".6">{t}</text>' for x, y, t in [(10, 14, 'A1'), (40, 14, 'A2'), (70, 14, 'A3'), (200, 152, 'ВЫСАДКА'), (432, 76, 'ЦЕЛЬ'), (530, 60, 'ЭВАК')]))))
# 04 Горы и сияние (статично)
B.append(('Северные хребты', '30 дней подряд', scene(4,
    lin('s4', [(0, '#040812'), (1, '#122a3a')]) + lin('a4', [(0, '#3ddc84', 0), (.5, '#3ddc84', .55), (1, '#5aa9ff', 0)], 1, 0) + lin('m4a', [(0, '#2a3e58'), (1, '#0e1828')]) + lin('m4b', [(0, '#1a2840'), (1, '#070c16')]),
    f'<rect width="{BW}" height="{BH}" fill="url(#s4)"/>' + dust(6, 80, '#fff', .9, 0, 110)
    + ''.join(f'<path d="M-20 {70 + j * 10}C150 {20 + j * 14} 330 {110 - j * 6} 650 {40 + j * 12}" fill="none" stroke="url(#a4)" stroke-width="{18 - j * 4}" stroke-opacity="{.7 - j * .15:.2f}"/>' for j in range(4))
    + f'<path d="{ridge(7, 120, 22, 3, 8)}" fill="url(#m4a)"/><path d="{ridge(8, 150, 16, 2, 8)}" fill="url(#m4b)"/>'
    + f'<path d="{ridge(7, 120, 22, 3, 8)}" fill="none" stroke="#dfe8ff" stroke-opacity=".25"/>')))
# 05 Грани
B.append(('Грани', '1000 рейдов', scene(5, rad('g5', [(0, '#fff', .25), (1, '#fff', 0)]),
    lowpoly(9, '#1b2a4a', '#3a2f6b', '#7a3d6e') + '<circle cx="470" cy="40" r="160" fill="url(#g5)"/>')))
# 06 Хромовые ленты
B.append(('Хромовые ленты', '100 часов', scene(6,
    lin('r6', [(0, '#3a3f48'), (.45, '#e9edf3'), (.55, '#8a93a3'), (1, '#1e2229')]) + lin('r6b', [(0, '#e8b04a'), (.5, '#fff3cf'), (1, '#7a5410')]),
    f'<rect width="{BW}" height="{BH}" fill="#0f1116"/>'
    + ''.join(f'<path d="M-20 {40 + j * 26}C160 {-10 + j * 30} 340 {150 + j * 8} 660 {50 + j * 22}L660 {64 + j * 22}C340 {164 + j * 8} 160 {4 + j * 30} -20 {54 + j * 26}Z" fill="url(#{"r6b" if j == 2 else "r6"})" fill-opacity="{.95 - j * .12:.2f}"/>' for j in range(5)))))
# 07 Гроза
B.append(('Гроза', '2000 часов', scene(7,
    lin('s7', [(0, '#0a0d14'), (1, '#1d2433')]) + rad('fl7', [(0, '#cfe3ff', .6), (1, '#cfe3ff', 0)]),
    f'<rect width="{BW}" height="{BH}" fill="url(#s7)"/><circle cx="380" cy="40" r="120" fill="url(#fl7)"/>'
    + ''.join(f'<ellipse cx="{x}" cy="{y}" rx="{rx}" ry="{ry}" fill="#2a3346" fill-opacity=".85"/>' for x, y, rx, ry in [(60, 20, 120, 40), (220, 10, 140, 44), (420, 0, 160, 46), (590, 16, 120, 40), (140, 40, 90, 26), (500, 36, 100, 28)])
    + '<path d="M380 30L362 82L380 80L356 140L398 70L378 72L396 30Z" fill="#eef5ff" filter="url(#glow)"/>'
    + ''.join(f'<path d="M{(i * 41) % 650} {(i * 67) % 190}l-7 22" stroke="#9fb7d8" stroke-opacity=".35"/>' for i in range(140))
    + f'<path d="{ridge(12, 172, 4, 1)}" fill="#07090e"/>')))
# 08 Эскадрилья
B.append(('Эскадрилья', 'Неразлучные', scene(8,
    lin('s8', [(0, '#0e2240'), (.6, '#2f6db3'), (1, '#8cc4ff')]) + lin('ct8', [(0, '#fff', 0), (1, '#fff', .8)], 1, 0),
    f'<rect width="{BW}" height="{BH}" fill="url(#s8)"/>' + ''.join(f'<ellipse cx="{x}" cy="{y}" rx="{rx}" ry="12" fill="#fff" fill-opacity=".12"/>' for x, y, rx in [(80, 150, 140), (330, 170, 180), (560, 140, 120)])
    + ''.join(f'<path d="M{x - 220} {y + 40}L{x - 8} {y + 2}" stroke="url(#ct8)" stroke-width="3" stroke-linecap="round"/><path d="M{x} {y}l-14 4l-4 -4l4 -4z" fill="#f0f4fa"/>' for x, y in [(470, 60), (440, 84), (500, 84)]))))
# ---- магазин, с анимацией ----
B.append(('Живое сияние', '', scene(9,
    lin('s9', [(0, '#02040a'), (1, '#0b1a2a')]) + lin('a9', [(0, '#3ddc84', 0), (.4, '#3ddc84', .7), (.7, '#a970ff', .55), (1, '#5aa9ff', 0)], 1, 0) + lin('m9', [(0, '#162436'), (1, '#04070c')]),
    f'<rect width="{BW}" height="{BH}" fill="url(#s9)"/>' + f'<g class="tw">{dust(13, 110, "#fff", 1, 0, 120)}</g>'
    + f'<g class="drift">' + ''.join(f'<path d="M-200 {60 + j * 12}C100 {10 + j * 16} 400 {120 - j * 8} 1000 {30 + j * 14}" fill="none" stroke="url(#a9)" stroke-width="{26 - j * 5}" stroke-opacity="{.8 - j * .15:.2f}"/>' for j in range(5)) + '</g>'
    + f'<path d="{ridge(14, 140, 20, 3, 8)}" fill="url(#m9)"/><path d="{ridge(15, 165, 10, 2, 8)}" fill="#03060a"/>')))
B.append(('Неоновый квартал', '', scene(10,
    lin('s10', [(0, '#080512'), (1, '#2a0f3a')]) + lin('fl10', [(0, '#ff3d9a', 0), (1, '#ff3d9a', .35)]),
    f'<rect width="{BW}" height="{BH}" fill="url(#s10)"/><rect y="90" width="{BW}" height="100" fill="url(#fl10)"/>'
    + skyline(31, 160, 50, 120, '#14092a', 18, 44, ['#ff3d9a', '#3dd9ff', '#ffd27a'])
    + ''.join(f'<rect class="fl{k % 3}" x="{x}" y="{y}" width="{w}" height="6" rx="3" fill="{c}" filter="url(#glow)"/>' for k, (x, y, w, c) in enumerate([(70, 70, 40, '#ff3d9a'), (230, 52, 56, '#3dd9ff'), (380, 84, 34, '#ffd27a'), (520, 60, 48, '#ff3d9a'), (150, 104, 30, '#3dd9ff')]))
    + skyline(32, 190, 20, 60, '#06030e', 24, 60) + f'<rect y="178" width="{BW}" height="12" fill="#06030e"/>'
    + '<g class="car"><rect x="0" y="174" width="16" height="3" rx="1.5" fill="#ff6b6b" filter="url(#glow)"/></g>')))
B.append(('Гиперпрыжок', '', scene(11, rad('c11', [(0, '#cfe3ff', .9), (.2, '#5aa9ff', .35), (1, '#000', 0)]),
    f'<rect width="{BW}" height="{BH}" fill="#020309"/><circle cx="315" cy="95" r="260" fill="url(#c11)"/>'
    + '<g class="warp" style="transform-origin: 315px 95px">' + ''.join(
        (lambda a, r0, ln: f'<path d="M{315 + r0 * math.cos(a):.0f} {95 + r0 * math.sin(a):.0f}L{315 + (r0 + ln) * math.cos(a):.0f} {95 + (r0 + ln) * math.sin(a):.0f}" stroke="{random.Random(k).choice(["#ffffff", "#9fd0ff", "#c9a8ff"])}" stroke-width="{random.Random(k + 1).uniform(.6, 1.8):.1f}" stroke-opacity=".85" stroke-linecap="round"/>')(
            random.Random(k).uniform(0, 6.283), random.Random(k + 2).uniform(30, 200), random.Random(k + 3).uniform(20, 90)) for k in range(160)) + '</g>')))
B.append(('Буря в пустоши', '', scene(12,
    lin('s12', [(0, '#6b4423'), (.6, '#c98a4a'), (1, '#e8c08a')]) + lin('dd12', [(0, '#e8c08a', 0), (.5, '#f3d7a8', .55), (1, '#e8c08a', 0)], 1, 0),
    f'<rect width="{BW}" height="{BH}" fill="url(#s12)"/>' + f'<g fill-opacity=".5">{skyline(41, 130, 16, 60, "#7a4a24", 12, 34)}</g>'
    + f'<path d="{ridge(16, 132, 8, 1)}" fill="#a86c35"/><path d="{ridge(17, 156, 10, 1)}" fill="#7d4d24"/>'
    + '<g class="drift2">' + ''.join(f'<rect x="{-630 + j * 210}" y="{20 + (j % 3) * 50}" width="420" height="40" rx="20" fill="url(#dd12)"/>' for j in range(9)) + '</g>'
    + f'<g class="drift">{dust(18, 160, "#fff2d6", 1.2, 0, 190)}</g>' + f'<path d="{ridge(19, 176, 6, 1)}" fill="#4a2a12"/>')))
B.append(('Цифровой поток', '', scene(13, lin('s13', [(0, '#020a06'), (1, '#04140c')]),
    f'<rect width="{BW}" height="{BH}" fill="url(#s13)"/>'
    + ''.join(f'<g class="rain{k % 3}"><text x="{k * 18 + 4}" y="{random.Random(k + 9).randint(-160, -40)}" font-family="monospace" font-size="11" fill="#3ddc84" fill-opacity="{random.Random(k).uniform(.25, .9):.2f}" writing-mode="tb">{"".join(random.Random(k).choice("01ABCDEF") for _ in range(40))}</text></g>' for k in range(35))
    + '<rect y="0" width="630" height="190" fill="url(#s13)" fill-opacity=".35"/>' + ''.join(f'<path d="M0 {y}H{BW}" stroke="#3ddc84" stroke-opacity=".05"/>' for y in range(0, BH, 3)))))
B.append(('Плазменное ядро', '', scene(14,
    rad('c14', [(0, '#fff', 1), (.15, '#ffb13d', .9), (.4, '#ff3d6e', .45), (1, '#2a0b30', 0)]) + lin('s14', [(0, '#12051a'), (1, '#05020a')]),
    f'<rect width="{BW}" height="{BH}" fill="url(#s14)"/>' + ''.join(f'<ellipse cx="{x}" cy="{y}" rx="{rx}" ry="{ry}" fill="{c}" fill-opacity=".14" filter="url(#soft)"/>' for x, y, rx, ry, c in [(120, 60, 160, 50, '#a970ff'), (300, 140, 200, 40, '#ff3d6e'), (560, 40, 140, 40, '#5aa9ff')]) + dust(20, 90, '#ffd9a0', 1, 0, 190)
    + '<g class="pulse" style="transform-origin: 470px 95px"><circle cx="470" cy="95" r="120" fill="url(#c14)"/></g>'
    + '<g class="spin" style="transform-origin: 470px 95px"><ellipse cx="470" cy="95" rx="110" ry="26" fill="none" stroke="#ffb13d" stroke-opacity=".6" transform="rotate(-18 470 95)"/><circle cx="580" cy="95" r="3" fill="#fff" transform="rotate(-18 470 95)"/></g>'
    + '<g class="spinr" style="transform-origin: 470px 95px"><ellipse cx="470" cy="95" rx="90" ry="20" fill="none" stroke="#ff3d6e" stroke-opacity=".5" transform="rotate(28 470 95)"/></g>')))
B.append(('Ретро-горизонт', '', scene(15,
    lin('s15', [(0, '#0b0420'), (.6, '#3a0f5a'), (1, '#ff3d9a')]) + lin('sun15', [(0, '#ffe066'), (1, '#ff3d9a')]),
    f'<rect width="{BW}" height="110" fill="url(#s15)"/>' + dust(21, 50, '#fff', .9, 0, 70)
    + '<circle cx="315" cy="100" r="58" fill="url(#sun15)"/>' + ''.join(f'<rect x="250" y="{78 + j * 7}" width="130" height="{1 + j * .6:.1f}" fill="#3a0f5a"/>' for j in range(5))
    + f'<path d="{ridge(22, 104, 6, 2, 10)}" fill="#1a0630"/>'
    + f'<rect y="108" width="{BW}" height="82" fill="#0b0420"/>'
    + ''.join(f'<path d="M315 108L{315 + (k - 10) * 90} 190" stroke="#ff3d9a" stroke-opacity=".7"/>' for k in range(21))
    + '<g class="floor">' + ''.join(f'<path d="M0 {108 + 82 * (j / 8) ** 2:.1f}H{BW}" stroke="#ff3d9a" stroke-opacity=".7"/>' for j in range(1, 9)) + '</g>')))
B.append(('Обсидиан и золото', '', scene(16,
    lin('s16', [(0, '#0b0c10'), (1, '#16131c')]) + lin('v16', [(0, '#7a5410'), (.5, '#ffe7a3'), (1, '#7a5410')], 1, 0) + lin('sh16', [(0, '#fff', 0), (.5, '#ffe7a3', .45), (1, '#fff', 0)], 1, 0),
    f'<rect width="{BW}" height="{BH}" fill="url(#s16)"/>' + lowpoly(23, '#0d0e13', '#1a1722', '#0d0e13').replace('fill-opacity', 'data-x')
    + ''.join(f'<path d="M{-20 + k * 40} {random.Random(k).uniform(0, 190):.0f}C{100 + k * 30} {random.Random(k + 1).uniform(0, 190):.0f} {250 + k * 20} {random.Random(k + 2).uniform(0, 190):.0f} {650} {random.Random(k + 3).uniform(0, 190):.0f}" fill="none" stroke="url(#v16)" stroke-width="{random.Random(k).uniform(.6, 2.2):.1f}" stroke-opacity=".8"/>' for k in range(7))
    + '<g class="sheen"><rect x="-300" y="0" width="200" height="190" fill="url(#sh16)" transform="skewX(-20)"/></g>')))

BN_CSS = FR_CSS + '''
.drift{animation:dx 14s linear infinite}.drift2{animation:dx 6s linear infinite}
@keyframes dx{from{transform:translateX(0)}to{transform:translateX(210px)}}
.tw circle:nth-child(3n){animation:twinkle 2.2s ease-in-out infinite}.tw circle:nth-child(5n){animation:twinkle 3.1s ease-in-out infinite}
.fl0{animation:flk 2.4s steps(1) infinite}.fl1{animation:flk 3.3s steps(1) infinite .7s}.fl2{animation:flk 4s steps(1) infinite 1.3s}
@keyframes flk{0%,100%{opacity:1}8%{opacity:.2}10%{opacity:1}52%{opacity:.4}54%{opacity:1}}
.car{animation:carx 5s linear infinite}@keyframes carx{from{transform:translateX(-20px)}to{transform:translateX(650px)}}
.warp{animation:warp 1.6s ease-in infinite}@keyframes warp{from{transform:scale(.6);opacity:.3}to{transform:scale(1.6);opacity:1}}
.rain0{animation:rn 5s linear infinite}.rain1{animation:rn 7s linear infinite}.rain2{animation:rn 9s linear infinite}
@keyframes rn{from{transform:translateY(-40px)}to{transform:translateY(120px)}}
.pulse{animation:breathe 3s ease-in-out infinite}.spin{animation:spin 8s linear infinite}.spinr{animation:spinr 11s linear infinite}
.floor{animation:fl 1.2s linear infinite}@keyframes fl{from{transform:translateY(0)}to{transform:translateY(10px)}}
.sheen{animation:sh 4s ease-in-out infinite}@keyframes sh{from{transform:translateX(0)}to{transform:translateX(1100px)}}
@keyframes spinr{to{transform:rotate(-360deg)}}
@keyframes breathe{0%,100%{opacity:.7;transform:scale(.94)}50%{opacity:1;transform:scale(1.06)}}'''

# значки в шапке: выбранные стили
SHOW = [('mono', 'chrome', 'crown', 'raid', 'gold', 3, '1000'), ('lux', 'glass', 'layers', 'hours', 'silver', 3, '250'),
        ('shield', 'glass', 'layers', 'streak', 'plat', 4, '100'), ('prism', 'gem', 'rays', 'bug', 'gold', 3, 'III')]


def bcell(i, n, sub, sc):
    free = i < 8
    tag = f'<span style="font-size: 11px; font-weight: 600; padding: 3px 8px; border-radius: 6px; background: {"rgba(232,176,74,.14)" if free else "rgba(90,169,255,.14)"}; color: {"#e8b04a" if free else "#8cc4ff"}">{"За достижение: " + sub if free else "Магазин, с анимацией"}</span>'
    bd = ''.join(badge2(st, fc, ek, k, m, lv_, nm, 40) for st, fc, ek, k, m, lv_, nm in SHOW)
    return (f'<div style="display: flex; flex-direction: column; gap: 10px">'
            f'<div style="border-radius: 16px; overflow: hidden; background: #14161c; border: 1px solid rgba(255,255,255,.08)">'
            f'<div style="position: relative; width: {BW}px; height: {BH}px; overflow: hidden">{sc}</div>'
            f'<div style="position: relative; height: 70px; padding: 0 18px 0 120px; display: flex; align-items: center; gap: 14px">'
            f'<img src="{AV_ME}" alt="" style="position: absolute; left: 18px; top: -42px; width: 88px; height: 88px; border-radius: 50%; border: 4px solid #14161c; object-fit: cover">'
            f'<div style="display: flex; flex-direction: column; gap: 3px; flex: 1"><div style="font-size: 19px; font-weight: 700">horr1zzon</div><div style="font-size: 12px; font-weight: 600; color: #3ddc84">В рейде, 14 мин</div></div>'
            f'<div style="display: flex; gap: 2px">{bd}</div></div></div>'
            f'<div style="display: flex; gap: 10px; align-items: center"><span style="font-size: 14px; font-weight: 700">{i + 1:02d}. {n}</span>{tag}</div></div>')


BODY = defs2() + head('Баннеры профиля', 'Многослойные сцены: свет, глубина, частицы. Каждый показан в шапке профиля с аватаром, статусом и витриной значков. 01–08 за достижения, статичные. 09–16 для магазина, с анимацией.') + \
    grid([bcell(i, n, s, sc) for i, (n, s, sc) in enumerate(B)], 2)
html = page('Баннеры профиля', BODY, 1360, 2400, BN_CSS)
open(f'{R}/Banners.dc.html', 'w').write(html)
print(len(html))
