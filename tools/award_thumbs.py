#!/usr/bin/env python3
# Миниатюры наград для админки (15.12.2026): из картинок, встроенных в воркер (worker_banners.js, worker_pbg.js,
# worker_frames.js), пишет worker_thumbs.js с TH_IMG {"bn/<код>": webp base64, "pg/..", "fr/..", "bd/.."}.
# Воркер копирует их в R2 (img/th/<вид>/<код>.webp) и отдаёт по /lockstep/th/<вид>/<код>.webp.
import re, base64, io, sys
from PIL import Image
ROOT = sys.argv[1] if len(sys.argv) > 1 else "."
def load(fn, var):
    s = open(f"{ROOT}/{fn}", encoding="utf-8").read()
    i = s.index(f"export const {var} = {{"); j = s.index("\n};", i)
    return dict(re.findall(r'^\s*"?([a-z0-9_]+)"?\s*:\s*"([A-Za-z0-9+/=]+)"', s[i:j], re.M))
SIZE = {"bn": (384, 128), "pg": (300, 200), "fr": (192, 192), "bd": (128, 128)}
src = {"bn": load("worker_banners.js", "BN_IMG"), "pg": load("worker_pbg.js", "PG_IMG"),
       "fr": load("worker_frames.js", "FR_IMG"), "bd": load("worker_banners.js", "BD_IMG")}
out, tot = {}, 0
for kind, d in src.items():
    for k, b in sorted(d.items()):
        im = Image.open(io.BytesIO(base64.b64decode(b)))
        im = im.convert("RGBA" if kind in ("fr", "bd") else "RGB")
        W, H = SIZE[kind]
        if kind in ("fr", "bd"): im.thumbnail((W, H), Image.LANCZOS)
        else:  # обрезка по центру под пропорцию
            r = W / H; w, h = im.size
            if w / h > r: nw = int(h * r); im = im.crop(((w - nw) // 2, 0, (w - nw) // 2 + nw, h))
            else: nh = int(w / r); im = im.crop((0, (h - nh) // 2, w, (h - nh) // 2 + nh))
            im = im.resize((W, H), Image.LANCZOS)
        bio = io.BytesIO(); im.save(bio, "WEBP", quality=80, method=6)
        out[f"{kind}/{k}"] = base64.b64encode(bio.getvalue()).decode(); tot += len(bio.getvalue())
with open(f"{ROOT}/worker_thumbs.js", "w", encoding="utf-8") as f:
    f.write("// Миниатюры наград для админки (webp), генерирует tools/award_thumbs.py. Воркер копирует их в R2.\nexport const TH_IMG = {\n")
    for k, v in out.items(): f.write(f'  "{k}": "{v}",\n')
    f.write("};\n")
print(len(out), "миниатюр,", tot // 1024, "КБ", {k: len(v) for k, v in src.items()})
