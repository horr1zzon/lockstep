# Растровые баннеры профиля Lockstep: живописные сцены в несколько планов.
import numpy as np, cv2, cairocffi as cairo, math, random

W, H = 2000, 600
BG = np.array([0x10, 0x11, 0x13], np.float32) / 255  # нижний край в цвет окна


def rng(seed):
    return np.random.default_rng(seed)


def fbm(w, h, scale, octaves=5, seed=0, persist=0.5, aspect=1.0):
    """Гладкий шум 0..1 (сумма октав увеличенной случайной сетки)."""
    r = rng(seed)
    out = np.zeros((h, w), np.float32)
    amp, tot = 1.0, 0.0
    s = scale
    for _ in range(octaves):
        gw, gh = max(2, int(w / s) + 3), max(2, int(h / (s * aspect)) + 3)
        g = r.random((gh, gw)).astype(np.float32)
        up = cv2.resize(g, (int(gw * s), int(gh * s * aspect)), interpolation=cv2.INTER_CUBIC)
        ox, oy = r.integers(0, max(1, up.shape[1] - w)), r.integers(0, max(1, up.shape[0] - h))
        out += amp * up[oy:oy + h, ox:ox + w]
        tot += amp
        amp *= persist
        s /= 2
    out /= tot
    return np.clip((out - out.min()) / (out.max() - out.min() + 1e-6), 0, 1)


def line1d(n, scale, octaves=5, seed=0, persist=0.5):
    return fbm(n, 1, scale, octaves, seed, persist)[0]


def hexc(s):
    s = s.lstrip('#')
    return np.array([int(s[i:i + 2], 16) for i in (0, 2, 4)], np.float32) / 255


def vgrad(stops):
    """Вертикальный градиент: [(t, '#rrggbb'), ...] -> H x W x 3."""
    ys = np.linspace(0, 1, H)
    cols = np.zeros((H, 3), np.float32)
    ts = [t for t, _ in stops]
    cs = [hexc(c) for _, c in stops]
    for ch in range(3):
        cols[:, ch] = np.interp(ys, ts, [c[ch] for c in cs])
    return np.repeat(cols[:, None, :], W, 1)


def radial(cx, cy, rx, ry=None, power=2.0):
    ry = ry or rx
    yy, xx = np.mgrid[0:H, 0:W].astype(np.float32)
    d = np.sqrt(((xx - cx) / rx) ** 2 + ((yy - cy) / ry) ** 2)
    return np.clip(1 - d, 0, 1) ** power


def over(img, mask, col, a=1.0):
    m = (np.clip(mask, 0, 1) * a)[..., None]
    c = col if isinstance(col, np.ndarray) and col.ndim == 3 else np.asarray(col, np.float32)
    return img * (1 - m) + c * m


def add(img, mask, col, k=1.0):
    return img + np.clip(mask, 0, None)[..., None] * np.asarray(col, np.float32) * k


def screen(img, mask, col, k=1.0):
    c = np.clip(mask, 0, None)[..., None] * np.asarray(col, np.float32) * k
    return 1 - (1 - img) * (1 - np.clip(c, 0, 1))


def ridge_mask(base_y, amp, scale, seed, octaves=6, persist=0.55, sharp=False):
    """Маска гор/дюн: всё ниже линии профиля."""
    p = line1d(W, scale, octaves, seed, persist)
    if sharp:
        p = 1 - np.abs(p * 2 - 1)
    top = base_y - p * amp
    yy = np.arange(H, dtype=np.float32)[:, None]
    m = np.clip((yy - top[None, :]) * 1.2, 0, 1)
    return m, top


def blur(m, k):
    k = int(k) | 1
    return cv2.GaussianBlur(m, (k, k), 0)


def glow(m, k, small=4):
    """Широкое свечение на уменьшенной копии."""
    s = cv2.resize(m, (W // small, H // small), interpolation=cv2.INTER_AREA)
    kk = max(3, int(k / small) | 1)
    s = cv2.GaussianBlur(s, (kk, kk), 0)
    return cv2.resize(s, (W, H), interpolation=cv2.INTER_LINEAR)


def rays(src, cx, cy, steps=28, decay=0.965, length=0.55, small=4):
    """Объёмные лучи: радиальное размытие яркой маски от точки."""
    s = cv2.resize(src, (W // small, H // small), interpolation=cv2.INTER_AREA)
    c = (cx / small, cy / small)
    acc = np.zeros_like(s)
    w = 1.0
    for i in range(steps):
        sc = 1 + length * i / steps
        M = cv2.getRotationMatrix2D(c, 0, sc)
        acc += cv2.warpAffine(s, M, (s.shape[1], s.shape[0]), flags=cv2.INTER_LINEAR) * w
        w *= decay
    acc /= steps
    return cv2.resize(acc, (W, H), interpolation=cv2.INTER_LINEAR)


class Cv:
    """Рисование силуэтов cairo в маску 0..1."""

    def __init__(self):
        self.s = cairo.ImageSurface(cairo.FORMAT_A8, W, H)
        self.c = cairo.Context(self.s)
        self.c.set_antialias(cairo.ANTIALIAS_BEST)

    def mask(self):
        self.s.flush()
        st = self.s.get_stride()
        a = np.frombuffer(self.s.get_data(), np.uint8).reshape(H, st)[:, :W]
        return a.astype(np.float32) / 255


def finish(img, seed=0, grain=0.025, vig=0.45, fade=(0.62, 1.0), left_dark=0.5):
    r = rng(seed + 999)
    # тёмная зона слева снизу под аватар и ник
    yy, xx = np.mgrid[0:H, 0:W].astype(np.float32)
    ld = np.clip(1 - np.sqrt((xx / (W * 0.55)) ** 2 + ((H - yy) / (H * 0.75)) ** 2), 0, 1) ** 1.3
    img = img * (1 - ld[..., None] * left_dark)
    # виньетка
    v = np.sqrt(((xx - W * 0.6) / (W * 0.75)) ** 2 + ((yy - H * 0.45) / (H * 0.9)) ** 2)
    img = img * (1 - np.clip(v - 0.35, 0, 1)[..., None] * vig)
    # низ в цвет окна
    t = np.clip((yy / H - fade[0]) / (fade[1] - fade[0]), 0, 1) ** 1.6
    img = img * (1 - t[..., None]) + BG * t[..., None]
    # плёночное зерно
    img = img + (r.standard_normal((H, W)).astype(np.float32) * grain)[..., None]
    # мягкая тональная кривая
    img = np.clip(img, 0, None)
    img = img / (1 + img * 0.12)
    return np.clip(img, 0, 1)


def save(img, path):
    cv2.imwrite(path, (img[..., ::-1] * 255 + 0.5).astype(np.uint8))


def particles(seed, n, region, size=(0.6, 2.2), bright=(0.3, 1.0)):
    r = rng(seed)
    m = np.zeros((H, W), np.float32)
    x0, y0, x1, y1 = region
    for _ in range(n):
        x, y = r.uniform(x0, x1), r.uniform(y0, y1)
        rad = r.uniform(*size)
        cv2.circle(m, (int(x * 4), int(y * 4)), int(rad * 4), float(r.uniform(*bright)), -1, cv2.LINE_AA, 2)
    return m


def terrain(img, base_y, amp, scale, seed, dark, lit, light=(1.0, -0.4), detail=0.35, ridged=True, rim=None, rim_k=0.8, fog=None, fog_k=0.0):
    """Слой гор/холмов с фактурой и светом сбоку. Возвращает (img, mask)."""
    p = line1d(W, scale, 7, seed, 0.55)
    if ridged:
        p = 0.65 * p + 0.35 * (1 - np.abs(line1d(W, scale / 3, 5, seed + 1) * 2 - 1))
    top = base_y - p * amp
    yy = np.arange(H, dtype=np.float32)[:, None]
    m = np.clip((yy - top[None, :]) * 1.3, 0, 1)
    depth = np.clip((yy - top[None, :]) / (amp * 0.9 + 1), 0, 1)
    # фактура скал: свет по наклону 2D-шума (грани), а не по столбцам
    N = fbm(W, H, scale / 4, 6, seed + 7, 0.55, 1.1)
    gx = cv2.Sobel(N, cv2.CV_32F, 1, 0, ksize=5) / 8
    gy = cv2.Sobel(N, cv2.CV_32F, 0, 1, ksize=5) / 8
    facet = np.clip(0.5 + (gx * light[0] + gy * light[1]) * 60, 0, 1)
    fine = fbm(W, H, scale / 16, 4, seed + 9)
    crest = np.clip(1 - (yy - top[None, :]) / 18, 0, 1)
    shade = np.clip(0.25 + (facet - 0.5) * detail * 2.2 + (fine - 0.5) * 0.25 + crest * 0.35, 0, 1)
    shade = shade * (1 - depth * 0.6)
    col = dark[None, None, :] * (1 - shade[..., None]) + lit[None, None, :] * shade[..., None]
    if fog is not None:
        col = col * (1 - fog_k) + fog * fog_k
    img = img * (1 - m[..., None]) + col * m[..., None]
    if rim is not None:
        e = np.clip(m - cv2.erode(m, np.ones((3, 3), np.uint8), iterations=2), 0, 1)
        img = add(img, e, rim, rim_k)
    return img, m


def stars(seed, n, ymax=0.7, big=0.04):
    r = rng(seed)
    m = np.zeros((H, W), np.float32)
    for _ in range(n):
        x, y = int(r.uniform(0, W)), int(r.uniform(0, H * ymax) ** 1.0)
        b = r.uniform(0.2, 1.0) ** 2
        if r.random() < big:
            cv2.circle(m, (x, y), 2, b, -1, cv2.LINE_AA)
            cv2.line(m, (x - 6, y), (x + 6, y), b * 0.5, 1, cv2.LINE_AA)
            cv2.line(m, (x, y - 6), (x, y + 6), b * 0.5, 1, cv2.LINE_AA)
        else:
            m[y % H, x % W] = max(m[y % H, x % W], b)
    return m


def clouds(img, y0, y1, scale, seed, col_dark, col_lit, light_xy, thresh=0.5, k=3.0, aspect=0.3, alpha=0.9, lit_k=1.0, lr=900):
    """Облака: плотность из шума, подсветка снизу/сбоку от источника."""
    n = fbm(W, H, scale, 7, seed, 0.55, aspect)
    yy = np.mgrid[0:H, 0:W][0].astype(np.float32)
    band = np.clip(np.minimum((yy - y0) / 40, (y1 - yy) / 40), 0, 1)
    d = np.clip((n - thresh) * k, 0, 1) * band
    # освещённость: сдвиг плотности к источнику
    sh = cv2.GaussianBlur(d, (0, 0), 6)
    lx, ly = light_xy
    dx, dy = np.sign(lx - W / 2) * 8, 8
    M = np.float32([[1, 0, -dx], [0, 1, -dy]])
    shifted = cv2.warpAffine(sh, M, (W, H))
    litm = np.clip(d - shifted * 0.9 + 0.25, 0, 1) * radial(lx, ly, lr, lr * 0.55, 1.2)
    col = col_dark[None, None, :] * (1 - litm[..., None]) + col_lit[None, None, :] * litm[..., None] * lit_k
    return img * (1 - d[..., None] * alpha) + col * d[..., None] * alpha, d


def planet(img, cx, cy, R, base, dark, light_dir=(-0.6, -0.5), atmo=None, bands=0.0, seed=0, rings=None):
    yy, xx = np.mgrid[0:H, 0:W].astype(np.float32)
    dx, dy = (xx - cx) / R, (yy - cy) / R
    d2 = dx * dx + dy * dy
    m = np.clip((1 - np.sqrt(d2)) * R * 0.8, 0, 1)
    z = np.sqrt(np.clip(1 - d2, 0, 1))
    lx, ly = light_dir
    lz = math.sqrt(max(0, 1 - lx * lx - ly * ly))
    lam = np.clip(dx * lx + dy * ly + z * lz, 0, 1)
    tex = fbm(W, H, R * 0.35, 6, seed, 0.55, 0.25 if bands else 1.0)
    if bands:
        tex = 0.5 + 0.5 * np.sin(dy * 18 + tex * 6) * bands + (tex - 0.5) * 0.5
    col = dark * (1 - lam[..., None]) + base * lam[..., None]
    col = col * (0.75 + 0.5 * tex[..., None])
    if rings:
        rin, rout, tilt, rcol = rings
        # задняя половина кольца
        ry = (yy - cy) / (R * tilt); rx = (xx - cx) / R
        rr = np.sqrt(rx * rx + ry * ry)
        ring = np.clip(1 - np.abs(rr - (rin + rout) / 2) / ((rout - rin) / 2), 0, 1)
        ring *= 0.6 + 0.4 * np.sin(rr * 60) ** 2
        back = ring * (yy < cy)
        img = add(img, back, rcol, 0.8)
    img = img * (1 - m[..., None]) + col * m[..., None]
    if atmo is not None:
        rim = np.clip(1 - np.abs(np.sqrt(d2) - 1) * 14, 0, 1) * np.clip(0.3 + lam * 1.5 + (np.sqrt(d2) > 1) * 0.6, 0, 1)
        img = screen(img, glow(rim, 30, 2), atmo, 1.4)
    if rings:
        front = ring * (yy >= cy)
        img = img * (1 - (front * 0.7)[..., None]) + np.asarray(rcol) * (front * 0.9)[..., None]
    return img, m


def streaks(seed, n, angle, length, region, width=1, bright=(0.3, 1.0)):
    r = rng(seed)
    m = np.zeros((H, W), np.float32)
    x0, y0, x1, y1 = region
    ca, sa = math.cos(angle), math.sin(angle)
    for _ in range(n):
        x, y = r.uniform(x0, x1), r.uniform(y0, y1)
        L = r.uniform(*length) if isinstance(length, tuple) else length
        cv2.line(m, (int(x), int(y)), (int(x + ca * L), int(y + sa * L)), float(r.uniform(*bright)), width, cv2.LINE_AA)
    return m


def edge(m, it=2):
    return np.clip(m - cv2.erode(m, np.ones((3, 3), np.uint8), iterations=it), 0, 1)
