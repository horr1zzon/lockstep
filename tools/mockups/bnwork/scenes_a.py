# Баннеры 01-10.
from paint import *
from shapes import *

C = hexc
yy, xx = np.mgrid[0:H, 0:W].astype(np.float32)


def cvmask(fn, *a, **k):
    cv = Cv(); cv.c.set_source_rgba(0, 0, 0, 1)
    r = fn(cv, *a, **k)
    return cv.mask(), r


def s01():  # Пустошь на закате
    img = vgrad([(0, '#1b1433'), (0.28, '#4a2450'), (0.5, '#c0503c'), (0.64, '#f29a54'), (0.74, '#ffd08a'), (1, '#7a3a26')])
    SX, SY = 1420, 345
    img, _ = clouds(img, 40, 300, 320, 3, C('#3a2238'), C('#ffae6a'), (SX, SY), 0.5, 3.0, 0.22, 0.9, 1.2)
    img = screen(img, radial(SX, SY, 560, 300, 2.0), C('#ffb06a'), 1.0)
    img = screen(img, radial(SX, SY, 46, 46, 1.0), C('#fff3d6'), 1.2)
    img, _ = terrain(img, 380, 80, 420, 11, C('#a85a48'), C('#e89a70'), (1, 0), 0.2, fog=C('#e6946a'), fog_k=0.55)
    m, _ = cvmask(ruins, 396, 0, W, 18, 66, seed=5, wmin=12, wmax=40)
    img = over(img, m, C('#9a5048'), 0.85)
    wm, eye = cvmask(walker, 1560, 440, 0.55, seed=4)
    img = over(img, wm, C('#4a2630'), 0.95)
    img = add(img, edge(wm) * radial(SX, SY, 700, 400, 0.8), C('#ffb070'), 1.0)
    lm, _ = cvmask(walker_lights, 1560, 440, 0.55)
    img = screen(img, glow(lm, 50), C('#ff4a2a'), 2.5); img = screen(img, lm, C('#ffe0c0'), 1)
    dust = fbm(W, H, 300, 5, 21, aspect=0.35)
    img = over(img, np.clip((dust - 0.4) * 1.8, 0, 1) * np.clip(1 - np.abs(yy - 430) / 110, 0, 1), C('#e8956a'), 0.5)
    img, rm = terrain(img, 480, 70, 560, 8, C('#2a1418'), C('#8a4430'), (1, 0), 0.4, rim=C('#ffa060'), rim_k=0.9)
    src = radial(SX, SY, 150, 150, 1.0) * (1 - wm) * (1 - rm)
    img = screen(img, rays(src, SX, SY, 36, 0.97, 1.5), C('#ffb070'), 1.5)
    img, fm = terrain(img, 572, 46, 700, 41, C('#120a0c'), C('#4a2620'), (1, 0), 0.5, rim=C('#ff8a4a'), rim_k=0.7)
    dm, _ = cvmask(debris, 560, 7, 16, (900, 2000)); img = over(img, dm, C('#120a0c'))
    img = screen(img, particles(5, 500, (800, 100, 2000, 580), (0.5, 1.8)) * radial(SX, SY, 900, 450, 0.7), C('#ffd2a0'), 1.2)
    return img


def s02():  # Гроза над руинами
    img = vgrad([(0, '#07090f'), (0.5, '#141a2a'), (1, '#0a0c12')])
    LX, LY = 1360, 120
    img, cd = clouds(img, 0, 330, 260, 12, C('#0c0f18'), C('#b8c8ff'), (LX, LY), 0.42, 2.6, 0.35, 0.95, 1.3, 600)
    # молния: фрактальная ломаная
    r = random.Random(7); m = np.zeros((H, W), np.float32)
    def bolt(x, y, ang, L, w, depth):
        while L > 0 and y < 470:
            nx, ny = x + math.cos(ang) * 14, y + math.sin(ang) * 14
            cv2.line(m, (int(x * 4), int(y * 4)), (int(nx * 4), int(ny * 4)), 1.0, max(1, int(w * 4)), cv2.LINE_AA, 2)
            x, y = nx, ny; ang = math.pi / 2 + r.uniform(-0.7, 0.7); L -= 14
            if depth < 3 and r.random() < 0.08:
                bolt(x, y, ang + r.choice([-0.8, 0.8]), L * 0.4, w * 0.5, depth + 1)
    bolt(LX, 60, math.pi / 2, 420, 3.2, 0)
    img = screen(img, glow(m, 160), C('#7a8cff'), 1.6)
    img = screen(img, glow(m, 24, 2), C('#c8d4ff'), 1.8)
    img = screen(img, m, C('#ffffff'), 1.0)
    flash = radial(LX, 300, 900, 380, 1.4)
    img, _ = terrain(img, 400, 60, 380, 31, C('#141826'), C('#3a4466'), (-1, 0), 0.3, fog=C('#202840'), fog_k=0.4)
    rm, _ = cvmask(ruins, 470, 0, W, 50, 190, seed=9, wmin=40, wmax=120)
    img = over(img, rm, C('#0c0f18'))
    img = add(img, edge(rm) * flash, C('#a8b8ff'), 1.1)
    wm, _ = cvmask(walker, 1700, 470, 0.42, seed=2)
    img = over(img, wm * (1 - rm), C('#0a0c14'))
    img = add(img, edge(wm) * flash, C('#a8b8ff'), 1.0)
    lm, _ = cvmask(walker_lights, 1700, 470, 0.42); img = screen(img, glow(lm, 40), C('#ff3030'), 2.4)
    # окна-огоньки
    rain = streaks(3, 2600, math.radians(100), (14, 34), (0, -40, W, H), 1, (0.08, 0.35))
    img = screen(img, blur(rain, 3), C('#9fb0e0'), 1.0)
    img, gm = terrain(img, 540, 30, 800, 44, C('#07080d'), C('#1c2236'), (-1, 0), 0.3)
    # отражение вспышки в лужах
    pud = np.clip((fbm(W, H, 120, 4, 50, aspect=0.15) - 0.55) * 4, 0, 1) * gm * np.clip((yy - 545) / 20, 0, 1)
    img = add(img, pud * radial(LX, 560, 700, 120, 1), C('#8a9cff'), 0.7)
    return img


def s03():  # Северное сияние над снежными обломками
    img = vgrad([(0, '#03060f'), (0.6, '#0b1a2a'), (1, '#0a1218')])
    img = screen(img, stars(3, 900, 0.65), C('#ffffff'), 1.0)
    # сияние: занавесы
    band_y = 150 + 60 * np.sin(xx / 260 + 1.2) + 30 * np.sin(xx / 97)
    curtain = fbm(W, H, 60, 4, 8, aspect=8.0)
    up = np.clip((band_y - yy) / 170, 0, 1)
    a = np.clip(1 - up, 0, 1) ** 1.6 * np.clip((yy - band_y + 170) / 30, 0, 1) * (yy < band_y + 6)
    a = a + np.clip(1 - np.abs(yy - band_y) / 8, 0, 1) * 0.8
    aur = a * (0.15 + curtain ** 2 * 1.4) * (0.5 + 0.5 * fbm(W, H, 400, 3, 18))
    colg = C('#2bff9a'); colv = C('#8a5cff')
    t = np.clip((band_y - yy) / 160, 0, 1)[..., None]
    img = screen(img, aur, 1.0, 0)  # нулевой проход для формы
    img = img + (aur[..., None] * (colg * (1 - t) + colv * t)) * 0.9
    img = screen(img, glow(aur, 80), C('#1a8a6a'), 0.6)
    img, _ = terrain(img, 380, 90, 360, 14, C('#1a2a3a'), C('#9ad0d8'), (1, -0.3), 0.35, fog=C('#14323a'), fog_k=0.35)
    img, m2 = terrain(img, 450, 70, 520, 15, C('#0e1824'), C('#c8eef0'), (1, -0.3), 0.4, rim=C('#6affc8'), rim_k=0.5)
    wm, _ = cvmask(walker, 1560, 452, 0.3, seed=6)
    img = over(img, wm, C('#08101a')); img = add(img, edge(wm), C('#7adcc8'), 0.5)
    lm, _ = cvmask(walker_lights, 1560, 452, 0.3); img = screen(img, glow(lm, 30), C('#3affc0'), 2.0)
    img, gm = terrain(img, 540, 40, 700, 16, C('#101a26'), C('#dff6ff'), (1, -0.3), 0.3)
    # костёр отряда
    FX, FY = 1180, 532
    img = screen(img, radial(FX, FY, 260, 120, 1.6), C('#ff7a2a'), 1.2)
    img = screen(img, radial(FX, FY - 6, 16, 22, 1.0), C('#ffe2a0'), 1.5)
    smoke = fbm(W, H, 50, 4, 9) * np.clip(1 - np.abs(xx - FX - (FY - yy) * 0.3) / 40, 0, 1) * np.clip((FY - yy) / 200, 0, 1) * (yy < FY)
    img = over(img, smoke, C('#3a4a58'), 0.5)
    snow = particles(9, 900, (0, 0, W, H), (0.4, 1.6), (0.2, 0.9))
    img = screen(img, snow, C('#ffffff'), 0.9)
    return img


def s04():  # Рой дронов на рассвете над каньоном
    img = vgrad([(0, '#20304a'), (0.35, '#5a7088'), (0.55, '#e8a888'), (0.66, '#ffd0a0'), (1, '#7a4a3a')])
    SX, SY = 1500, 380
    img = screen(img, radial(SX, SY, 700, 260, 2), C('#ffc890'), 1.0)
    img, _ = clouds(img, 60, 260, 300, 22, C('#5a5a78'), C('#ffd6b0'), (SX, SY), 0.55, 3, 0.2, 0.8, 1.2)
    img, _ = terrain(img, 400, 120, 300, 24, C('#a8706a'), C('#ffc8a0'), (1, 0), 0.4, fog=C('#e8b090'), fog_k=0.5)  # столовые горы
    img, _ = terrain(img, 470, 110, 260, 25, C('#5a2e2a'), C('#e08a5a'), (1, 0), 0.5, rim=C('#ffc080'), rim_k=0.8)
    cv = Cv(); c = cv.c; c.set_source_rgba(0, 0, 0, 1)
    r = random.Random(3)
    lights = []
    for i in range(42):
        t = i / 70
        x = 1050 + t * 800 + r.gauss(0, 50); y = 200 + math.sin(t * 5) * 60 + r.gauss(0, 30)
        s = 0.9 + (1 - t) * 2.2 + r.random() * 0.5
        drone(c, x, y, s, r.uniform(-0.2, 0.2)); lights.append((x, y, s))
    dm = cv.mask(); img = over(img, dm, C('#2a1a20'), 0.95)
    lm = np.zeros((H, W), np.float32)
    for x, y, s in lights:
        cv2.circle(lm, (int(x + 12 * s), int(y)), max(1, int(1.5 * s)), 1.0, -1, cv2.LINE_AA)
    img = screen(img, glow(lm, 20, 2), C('#ff3a3a'), 2.0); img = screen(img, lm, C('#ffd0d0'), 1)
    img = screen(img, rays(radial(SX, SY, 120, 120, 1) * (1 - dm), SX, SY, 30, 0.97, 1.3), C('#ffd0a0'), 1.2)
    img, _ = terrain(img, 560, 50, 700, 26, C('#1a0e10'), C('#6a3428'), (1, 0), 0.5, rim=C('#ffa070'), rim_k=0.7)
    return img


def s05():  # Неоновый город под дождём
    img = vgrad([(0, '#0a0614'), (0.6, '#2a0e3a'), (1, '#0a0812')])
    img, _ = clouds(img, 0, 260, 300, 31, C('#140a20'), C('#ff3aa8'), (1300, 400), 0.45, 2.5, 0.3, 0.9, 0.8, 1200)
    for i, (gh, col, sd, a) in enumerate([(260, '#2a1440', 61, 0.7), (330, '#170a26', 62, 0.9), (420, '#0b0612', 63, 1.0)]):
        cv = Cv(); cv.c.set_source_rgba(0, 0, 0, 1)
        wins = ruins(cv, 600, -40, W + 40, gh * 0.4, gh, seed=sd, broken=0.1, wmin=50 + i * 20, wmax=110 + i * 40)
        m = cv.mask(); img = over(img, m, C(col), a)
        wl = np.zeros((H, W), np.float32)
        rr = random.Random(sd)
        for x, y in wins * 3:
            cv2.rectangle(wl, (int(x + rr.uniform(-20, 20)), int(y)), (int(x + rr.uniform(-20, 20)) + 3, int(y) + 2), rr.uniform(0.3, 1), -1)
        wl *= m
        img = screen(img, wl, C(rr.choice(['#5af0ff', '#ff4ac8', '#ffd25a'])), 0.8 + i * 0.3)
    # неоновые вывески
    sg = np.zeros((H, W), np.float32); sc = np.zeros((H, W, 3), np.float32)
    rr = random.Random(5)
    for k in range(16):
        x, y = rr.uniform(800, 1950), rr.uniform(200, 470)
        w, h = rr.uniform(30, 120), rr.uniform(6, 14)
        if rr.random() < 0.35: w, h = h, w * 0.8
        col = C(rr.choice(['#ff2a9a', '#2af0ff', '#ffb02a', '#9a4aff']))
        t = np.zeros((H, W), np.float32); cv2.rectangle(t, (int(x), int(y)), (int(x + w), int(y + h)), 1.0, -1)
        sc += glow(t, 70)[..., None] * col * 2.2 + t[..., None] * (col * 0.6 + 0.4)
    img = 1 - (1 - img) * (1 - np.clip(sc, 0, 1))
    rain = streaks(11, 3000, math.radians(97), (16, 40), (0, -40, W, H), 1, (0.06, 0.3))
    img = screen(img, blur(rain, 3), C('#c0a0ff'), 1.0)
    # мокрый асфальт с отражениями
    refl = cv2.flip(img[2 * 560 - H:560] if False else img[120:560], 0)
    rh = H - 560
    ref = cv2.resize(refl[:rh * 2], (W, rh))
    ref = cv2.GaussianBlur(ref, (1, 21), 0)
    img[560:] = img[560:] * 0.3 + ref * 0.55
    return img


def s06():  # Ретро-горизонт
    img = vgrad([(0, '#0c0430'), (0.35, '#3a0a5a'), (0.55, '#c0247a'), (0.62, '#ff6a5a'), (0.63, '#1a0630'), (1, '#0a0218')])
    SX, SY = 1380, 330
    sun = radial(SX, SY, 170, 170, 0.05)
    sun = (sun > 0.5).astype(np.float32)
    sunc = np.dstack([np.interp(yy, [160, 370], [1.0, 1.0]), np.interp(yy, [160, 370], [0.9, 0.25]), np.interp(yy, [160, 370], [0.3, 0.55])])
    gaps = ((np.mod(yy - 250, 24) < np.clip((yy - 250) / 12, 0, 10)) & (yy > 250)).astype(np.float32)
    sm = sun * (1 - gaps) * (yy < 375)
    img = screen(img, glow(sm, 160), C('#ff3a8a'), 1.3)
    img = img * (1 - sm[..., None]) + sunc * sm[..., None]
    img = screen(img, stars(5, 500, 0.45), C('#ffffff'), 0.9)
    img, _ = terrain(img, 378, 120, 320, 7, C('#1a0636'), C('#ff3aa0'), (1, 0), 0.45, rim=C('#ff7ae0'), rim_k=1.2)
    # сетка-пол
    g = np.zeros((H, W), np.float32); hz = 378
    for i in range(1, 30):
        y = hz + (H - hz) * (i / 30) ** 2.2
        cv2.line(g, (0, int(y)), (W, int(y)), 1.0, 1, cv2.LINE_AA)
    for k in range(-40, 41):
        x2 = SX + k * 140
        cv2.line(g, (SX + k * 6, hz), (x2, H), 1.0, 1, cv2.LINE_AA)
    g *= (yy > hz)
    img[hz:] = C('#0e0220') * 1.0
    img = screen(img, glow(g, 12, 2), C('#ff2ad0'), 1.6); img = screen(img, g, C('#ffb0f0'), 1.0)
    img = screen(img, radial(SX, hz, 900, 70, 1.5), C('#ff4aa0'), 0.8)
    return img


def s07():  # Туманность и планета
    img = np.zeros((H, W, 3), np.float32) + C('#05040c')
    n1 = fbm(W, H, 420, 7, 70, 0.6); n2 = fbm(W, H, 260, 7, 71, 0.6); n3 = fbm(W, H, 120, 6, 72, 0.55)
    neb = np.clip((n1 - 0.38) * 2.2, 0, 1) * np.clip((n3 - 0.3) * 1.5, 0, 1)
    img = img + neb[..., None] * (C('#c02a7a') * n2[..., None] + C('#2a4aff') * (1 - n2[..., None])) * 0.9
    dustl = np.clip((fbm(W, H, 180, 6, 73) - 0.55) * 3, 0, 1)
    img = img * (1 - dustl[..., None] * 0.7)
    img = screen(img, stars(7, 2500, 1.0, 0.03), C('#ffffff'), 1.0)
    img, pm = planet(img, 1450, 330, 190, C('#ffb07a'), C('#120814'), (-0.7, -0.4), C('#ff7ab0'), bands=0.8, seed=5,
                     rings=(1.25, 1.9, 0.22, C('#ffd0b0')))
    img, _ = planet(img, 1020, 140, 34, C('#8ab0ff'), C('#060814'), (-0.7, -0.4), C('#8ab0ff'), seed=9)
    return img


def s08():  # Гиперпрыжок
    img = np.zeros((H, W, 3), np.float32) + C('#020410')
    CX, CY = 1380, 290
    r = rng(4); m = np.zeros((H, W), np.float32); mc = np.zeros((H, W, 3), np.float32)
    for _ in range(1400):
        a = r.uniform(0, 2 * math.pi); d0 = r.uniform(20, 300) ** 1.0; L = r.uniform(80, 900)
        x0, y0 = CX + math.cos(a) * d0, CY + math.sin(a) * d0 * 0.6
        x1, y1 = CX + math.cos(a) * (d0 + L), CY + math.sin(a) * (d0 + L) * 0.6
        t = np.zeros((H, W), np.float32)
        cv2.line(t, (int(x0), int(y0)), (int(x1), int(y1)), r.uniform(0.2, 1), 1, cv2.LINE_AA)
        col = C('#7ab8ff') if r.random() < 0.6 else (C('#c08aff') if r.random() < 0.5 else C('#ffffff'))
        mc += t[..., None] * col
    img = img + mc
    img = screen(img, glow(np.clip(mc.max(2), 0, 1), 30, 2), C('#3a6aff'), 1.4)
    img = screen(img, radial(CX, CY, 340, 230, 1.6), C('#6aa0ff'), 1.2)
    img = screen(img, radial(CX, CY, 70, 50, 1.0), C('#ffffff'), 1.5)
    cv = Cv(); c = cv.c; c.set_source_rgba(0, 0, 0, 1)
    c.move_to(0, 530); c.curve_to(600, 505, 1400, 505, W, 530); c.line_to(W, H); c.line_to(0, H); c.close_path(); c.fill()
    fm = cv.mask(); img = over(img, fm, C('#06080e')); img = add(img, edge(fm), C('#5a8aff'), 0.8)
    hud = np.zeros((H, W), np.float32)
    for k in range(9):
        cv2.rectangle(hud, (300 + k * 150, 540), (300 + k * 150 + 80, 548), 0.8 if k % 3 else 0.3, -1)
    img = screen(img, glow(hud, 20, 2), C('#3ac8ff'), 1.2)
    return img


def s09():  # Летающие острова
    img = vgrad([(0, '#1a4a9a'), (0.45, '#5aa0e8'), (0.75, '#bfe4ff'), (1, '#6a8ab0')])
    SX, SY = 1600, 120
    img = screen(img, radial(SX, SY, 600, 400, 2), C('#fff4d0'), 0.9)
    img, _ = clouds(img, 300, 600, 260, 41, C('#8aa8d0'), C('#ffffff'), (SX, SY), 0.4, 2.2, 0.45, 0.95, 1.1, 1400)
    def island(x, y, w, h, seed, col, lit, fog):
        r = random.Random(seed); cv = Cv(); c = cv.c; c.set_source_rgba(0, 0, 0, 1)
        c.move_to(x - w / 2, y)
        n = 14
        for i in range(n + 1):
            c.line_to(x - w / 2 + w * i / n, y - r.uniform(0, h * 0.25))
        c.line_to(x + w / 2, y)
        for i in range(n, -1, -1):
            t = i / n
            c.line_to(x - w / 2 + w * t, y + h * (1 - abs(t * 2 - 1) ** 1.6) * r.uniform(0.6, 1.1))
        c.close_path(); c.fill()
        m = cv.mask()
        tex = fbm(W, H, 30, 4, seed, aspect=2.5)
        sh = np.clip(0.3 + (tex - 0.5) + (yy < y + 4) * 0.5 - np.clip((yy - y) / h, 0, 1) * 0.4, 0, 1)
        colm = col * (1 - sh[..., None]) + lit * sh[..., None]
        colm = colm * (1 - fog) + C('#a8d0f8') * fog
        return m, colm
    for (x, y, w, h, sd, fog) in [(700, 300, 160, 70, 1, 0.55), (1150, 230, 260, 120, 2, 0.35), (1640, 300, 420, 200, 3, 0.0)]:
        m, colm = island(x, y, w, h, sd, C('#3a3040'), C('#c8b090'), fog)
        img = img * (1 - m[..., None]) + colm * m[..., None]
        top = m * (np.abs(yy - y) < 12)
        img = over(img, top, C('#5ab84a') * (1 - fog) + C('#a8d0f8') * fog, 0.9)
        # водопад
        if w > 300:
            wf = np.clip(1 - np.abs(xx - (x + 60)) / 6, 0, 1) * (yy > y) * (yy < y + 320)
            img = screen(img, blur(wf, 7), C('#ffffff'), 0.8)
    # сооружение на большом острове: башня-антенна
    cv = Cv(); c = cv.c; c.set_source_rgba(0, 0, 0, 1)
    c.move_to(1700, 300); c.line_to(1706, 150); c.line_to(1720, 150); c.line_to(1726, 300); c.close_path(); c.fill(); c.rectangle(1698, 136, 30, 16); c.fill(); c.move_to(1696, 136); c.line_to(1713, 118); c.line_to(1730, 136); c.close_path(); c.fill()
    tm = cv.mask(); img = over(img, tm, C('#2a2a3a')); img = add(img, edge(tm), C('#fff0c0'), 0.8)
    bm = radial(1713, 144, 9, 7, 1); img = screen(img, glow(bm, 40, 2), C('#5af0ff'), 2.5)
    birds = particles(2, 0, (0, 0, 1, 1))
    return img


def s10():  # Светящиеся джунгли
    img = vgrad([(0, '#020a10'), (0.5, '#062028'), (1, '#03080a')])
    img = screen(img, radial(1400, 300, 900, 300, 1.6), C('#0a6a6a'), 0.9)
    r = random.Random(10)
    for layer, (n, hmin, hmax, colv, fog) in enumerate([(30, 150, 330, '#0a3038', 0.6), (22, 200, 420, '#071a20', 0.3), (14, 260, 560, '#030a0c', 0.0)]):
        cv = Cv(); c = cv.c; c.set_source_rgba(0, 0, 0, 1)
        caps = []
        for _ in range(n):
            x = r.uniform(-50, W + 50); h = r.uniform(hmin, hmax); w = r.uniform(10, 26) * (1 + layer * 0.4)
            c.move_to(x - w / 2, H); c.curve_to(x - w / 2, H - h * 0.5, x + r.uniform(-30, 30), H - h * 0.8, x, H - h)
            c.line_to(x + w / 2, H - h); c.curve_to(x + w / 2, H - h * 0.6, x + w / 2, H - h * 0.3, x + w / 2, H); c.close_path(); c.fill()
            cw = r.uniform(60, 160) * (1 + layer * 0.3)
            c.save(); c.translate(x, H - h); c.scale(1, 0.38); c.arc(0, 0, cw / 2, math.pi, 2 * math.pi); c.restore(); c.fill()
            caps.append((x, H - h, cw))
        m = cv.mask(); img = over(img, m, C(colv))
        # светящиеся края шляпок и споры
        cm = np.zeros((H, W), np.float32)
        for x, y, cw in caps:
            cv2.ellipse(cm, (int(x), int(y)), (int(cw / 2), int(cw * 0.19)), 0, 0, 180, 1.0, 2, cv2.LINE_AA)
            for k in range(8):
                cv2.circle(cm, (int(x + r.uniform(-cw / 2, cw / 2)), int(y + r.uniform(4, 30))), 1, r.uniform(0.3, 1), -1)
        col = C(['#2af0c8', '#ff4af0', '#5ab0ff'][layer])
        img = screen(img, glow(cm, 30, 2), col, 1.3 - fog); img = screen(img, cm, col * 0.5 + 0.5, 1 - fog)
    sp = particles(12, 700, (0, 0, W, H), (0.4, 1.6), (0.2, 1))
    img = screen(img, glow(sp, 8, 2), C('#3affd0'), 1.5); img = screen(img, sp, C('#c0fff0'), 1)
    return img


SCENES = [(1, s01, 'Пустошь на закате'), (2, s02, 'Гроза над руинами'), (3, s03, 'Сияние над обломками'),
          (4, s04, 'Рой на рассвете'), (5, s05, 'Неоновый ливень'), (6, s06, 'Ретро-горизонт'),
          (7, s07, 'Кольца гиганта'), (8, s08, 'Гиперпрыжок'), (9, s09, 'Небесные острова'), (10, s10, 'Светящийся лес')]
