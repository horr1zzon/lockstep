#!/usr/bin/env python3
# Новые картинки наград (15.12.2026). Картинки живут в R2 (img/...), в воркере их нет.
# Добавить: python3 tools/award_img.py <вид> <код> <файл> [...ещё тройки]   вид: bn (баннер 3:1), pg (фон профиля 3:2), fr (рамка), bd (значок)
# Пишет worker_newimg.js (NEW_IMG: путь -> base64, полная картинка + миниатюра webp). Затем: код и название в каталог воркера
# (BANNERS / PBGS / FRAMES / BADGES), пуш; cron за 5-10 мин переложит в R2 (/lockstep/r2: img.have = img.want),
# после этого `python3 tools/award_img.py --clear` и пуш - модуль снова пустой.
import sys, io, base64, re, os
from PIL import Image
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FN = os.path.join(ROOT, "worker_newimg.js")
FULL = {"bn": ((1920, 640), "jpg"), "pg": ((1536, 1024), "jpg"), "fr": ((384, 384), "png"), "bd": ((96, 96), "png")}
TH = {"bn": (384, 128), "pg": (300, 200), "fr": (192, 192), "bd": (128, 128)}
def cover(im, W, H):
    r = W / H; w, h = im.size
    if w / h > r: nw = int(h * r); im = im.crop(((w - nw) // 2, 0, (w - nw) // 2 + nw, h))
    else: nh = int(w / r); im = im.crop((0, (h - nh) // 2, w, (h - nh) // 2 + nh))
    return im.resize((W, H), Image.LANCZOS)
def enc(im, fmt):
    b = io.BytesIO()
    if fmt == "jpg": im.convert("RGB").save(b, "JPEG", quality=86, optimize=True, progressive=True)
    elif fmt == "png": im.save(b, "PNG")
    else: im.save(b, "WEBP", quality=80, method=6)
    return base64.b64encode(b.getvalue()).decode()
def write(d):
    with open(FN, "w", encoding="utf-8") as f:
        f.write("// Новые картинки наград по пути в R2 (img/<путь>); генерирует tools/award_img.py. Cron переносит их в R2, потом модуль очищается.\nexport const NEW_IMG = {\n")
        for k, v in d.items(): f.write(f'  "{k}": "{v}",\n')
        f.write("};\n")
if sys.argv[1:] == ["--clear"]: write({}); print("worker_newimg.js очищен"); sys.exit()
d = {}
if os.path.exists(FN): d = dict(re.findall(r'"([^"]+)": "([^"]+)"', open(FN, encoding="utf-8").read()))
a = sys.argv[1:]
assert a and len(a) % 3 == 0, __doc__
for i in range(0, len(a), 3):
    kind, code, path = a[i:i + 3]
    assert kind in FULL and re.fullmatch(r"[a-z0-9_]+", code), "вид bn|pg|fr|bd, код латиницей"
    im = Image.open(path); (W, H), ext = FULL[kind]
    im = im.convert("RGBA") if ext == "png" else im.convert("RGB")
    full = cover(im, W, H) if ext == "jpg" else (im.resize((W, H), Image.LANCZOS) if im.size != (W, H) else im)
    th = cover(im, *TH[kind]) if ext == "jpg" else full.copy()
    if ext == "png": th.thumbnail(TH[kind], Image.LANCZOS)
    d[f"{'bn' if kind in ('bn', 'pg') else kind}/{code}.{ext}"] = enc(full, ext)
    d[f"th/{kind}/{code}.webp"] = enc(th, "webp")
    print(kind, code, "ок")
write(d)
