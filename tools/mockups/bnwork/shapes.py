# Силуэты: шагающая машина, руины, обломки, дроны.
import math, random
from paint import Cv, W, H


def walker(cv, x, ground, s, seed=1, lean=0.0):
    """Огромная шагающая машина (своя, не из игры). x - центр корпуса, ground - y земли, s - масштаб.
    Возвращает (x, y) глаза для свечения."""
    c = cv.c
    r = random.Random(seed)
    bx, by = x, ground - 330 * s          # центр корпуса
    # ноги: 4 штуки, колено выше корпуса
    feet = [(-470, 4), (-230, 22), (210, 16), (480, 0)]
    knees = [(-360, -480), (-170, -440), (150, -455), (370, -490)]
    hips = [(-150, -20), (-60, 20), (60, 20), (160, -16)]
    for (fx, fy), (kx, ky), (hx, hy) in zip(feet, knees, hips):
        X = lambda v: bx + v * s
        Y = lambda v: ground + v * s
        hip = (X(hx), by + hy * s)
        knee = (X(kx + lean * 40), Y(ky))
        foot = (X(fx), Y(fy))
        for (a, b, w0, w1) in ((hip, knee, 26, 18), (knee, foot, 18, 9)):
            ang = math.atan2(b[1] - a[1], b[0] - a[0])
            nx, ny = -math.sin(ang), math.cos(ang)
            c.move_to(a[0] + nx * w0 * s, a[1] + ny * w0 * s)
            c.line_to(b[0] + nx * w1 * s, b[1] + ny * w1 * s)
            c.line_to(b[0] - nx * w1 * s, b[1] - ny * w1 * s)
            c.line_to(a[0] - nx * w0 * s, a[1] - ny * w0 * s)
            c.close_path(); c.fill()
            # поршень вдоль сегмента
            c.set_line_width(5 * s)
            c.move_to(a[0] + nx * (w0 + 10) * s, a[1] + ny * (w0 + 10) * s)
            c.line_to((a[0] + b[0]) / 2 + nx * (w0 + 8) * s, (a[1] + b[1]) / 2 + ny * (w0 + 8) * s)
            c.stroke()
        c.arc(knee[0], knee[1], 26 * s, 0, 2 * math.pi); c.fill()
        # ступня-коготь
        c.move_to(foot[0] - 34 * s, foot[1]); c.line_to(foot[0] + 34 * s, foot[1])
        c.line_to(foot[0] + 12 * s, foot[1] - 26 * s); c.line_to(foot[0] - 12 * s, foot[1] - 26 * s); c.close_path(); c.fill()
    # корпус: бронированный панцирь из пластин
    c.save(); c.translate(bx, by); c.scale(s, s)
    c.move_to(-210, 30)
    c.curve_to(-230, -40, -150, -120, -20, -128)
    c.curve_to(120, -134, 220, -80, 236, -10)
    c.curve_to(244, 30, 200, 60, 120, 70)
    c.line_to(-150, 70); c.curve_to(-200, 64, -214, 50, -210, 30); c.close_path(); c.fill()
    # голова-сенсор спереди
    c.move_to(220, -40); c.line_to(300, -30); c.line_to(318, 6); c.line_to(290, 34); c.line_to(214, 30); c.close_path(); c.fill()
    # антенны и трубы
    c.set_line_width(4)
    for ax, ah in ((-40, 120), (10, 170), (60, 90), (-120, 70)):
        c.move_to(ax, -126); c.line_to(ax + r.uniform(-14, 14), -126 - ah); c.stroke()
        c.arc(ax, -126, 7, 0, 2 * math.pi); c.fill()
    # свисающие кабели
    c.set_line_width(3)
    for k in range(7):
        x0 = -180 + k * 55
        c.move_to(x0, 66); c.curve_to(x0 + 10, 110, x0 + 30, 120, x0 + 40, 70); c.stroke()
    # подвесное орудие
    c.rectangle(40, 64, 120, 26); c.fill(); c.rectangle(150, 70, 90, 10); c.fill()
    c.restore()
    return (bx + 300 * s, by - 6 * s)


def walker_lights(cv, x, ground, s):
    """Огни машины: глаз и бортовые огни (для свечения)."""
    c = cv.c
    bx, by = x, ground - 330 * s
    c.arc(bx + 300 * s, by - 6 * s, 11 * s, 0, 2 * math.pi); c.fill()
    for dx in (-150, -100, -50, 0, 50, 100):
        c.arc(bx + dx * s, by + 52 * s, 3.5 * s, 0, 2 * math.pi); c.fill()


def ruins(cv, ground, x0, x1, hmin, hmax, seed, broken=0.6, wmin=30, wmax=110):
    """Разрушенные высотки: зубчатые верхушки, арматура, провалы."""
    c = cv.c
    r = random.Random(seed)
    x = x0
    wins = []
    while x < x1:
        w = r.uniform(wmin, wmax)
        h = r.uniform(hmin, hmax)
        top = ground - h
        c.move_to(x, ground); c.line_to(x, top)
        if r.random() < broken:
            # обломанный верх: ломаная
            n = r.randint(3, 6)
            for i in range(1, n + 1):
                c.line_to(x + w * i / n, top + r.uniform(0, h * 0.25))
        else:
            c.line_to(x + w, top)
        c.line_to(x + w, ground); c.close_path(); c.fill()
        # арматура
        c.set_line_width(1.6)
        for _ in range(r.randint(0, 4)):
            ax = x + r.uniform(0, w)
            c.move_to(ax, top + 6); c.line_to(ax + r.uniform(-8, 8), top - r.uniform(8, 30)); c.stroke()
        # кран или мачта иногда
        if r.random() < 0.12:
            mx = x + w * 0.5
            c.set_line_width(3)
            c.move_to(mx, top); c.line_to(mx, top - h * 0.5); c.line_to(mx + r.choice([-1, 1]) * w * 1.4, top - h * 0.45); c.stroke()
        for _ in range(r.randint(0, 5)):
            wins.append((x + r.uniform(4, w - 4), top + r.uniform(10, h - 10)))
        x += w + r.uniform(-8, 14)
    return wins


def debris(cv, ground, seed, n=14, xr=(0, W)):
    """Обломки на переднем плане: балки, листы, торчащая арматура."""
    c = cv.c
    r = random.Random(seed)
    for _ in range(n):
        x = r.uniform(*xr)
        kind = r.random()
        if kind < 0.4:
            a = r.uniform(-1.2, -0.3) if r.random() < 0.5 else r.uniform(0.3, 1.2)
            L = r.uniform(60, 200)
            c.set_line_width(r.uniform(5, 12))
            c.move_to(x, ground + 4); c.line_to(x + math.cos(a) * L, ground - abs(math.sin(a)) * L); c.stroke()
        elif kind < 0.75:
            w, h = r.uniform(40, 140), r.uniform(10, 40)
            c.move_to(x, ground + 4); c.line_to(x + w * 0.2, ground - h); c.line_to(x + w * 0.8, ground - h * r.uniform(0.4, 1)); c.line_to(x + w, ground + 4)
            c.close_path(); c.fill()
        else:
            c.set_line_width(2)
            for k in range(r.randint(3, 6)):
                c.move_to(x + k * 6, ground + 2); c.line_to(x + k * 6 + r.uniform(-20, 20), ground - r.uniform(30, 90)); c.stroke()


def drone(c, x, y, s, a=0.0):
    c.save(); c.translate(x, y); c.rotate(a); c.scale(s, s)
    c.move_to(-14, 0); c.line_to(-4, -4); c.line_to(6, -3); c.line_to(16, 0); c.line_to(6, 3); c.line_to(-4, 4); c.close_path(); c.fill()
    c.set_line_width(1.6)
    for px in (-10, 10):
        c.move_to(px - 7, -6); c.line_to(px + 7, -6); c.stroke()
        c.move_to(px, -4); c.line_to(px, -6); c.stroke()
    c.restore()
