#!/usr/bin/env python3
# Картинка слева в установщике (страницы «Добро пожаловать» и «Готово»): python3 tools/installer_welcome.py -> src/welcome.bmp (164x314)
import os
from PIL import Image, ImageDraw, ImageFont, ImageFilter
root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
K = 4
W, H = 164 * K, 314 * K
bg = Image.new('RGB', (W, H), (16, 17, 19))
glow = Image.new('RGB', (W, H), (0, 0, 0)); g = ImageDraw.Draw(glow)
g.ellipse((-260, -200, 520, 640), fill=(34, 58, 120))
g.ellipse((120, 760, 900, 1500), fill=(60, 44, 18))
bg = Image.blend(bg, glow.filter(ImageFilter.GaussianBlur(150)), 0.55).convert('RGBA')
L = 104 * K
logo = Image.open(os.path.join(root, 'src/logo_mark.png')).convert('RGBA').resize((L, L), Image.LANCZOS)
bg.alpha_composite(logo, ((W - L) // 2, 66 * K))
d = ImageDraw.Draw(bg)
fb = ImageFont.truetype(os.path.join(root, 'src/brand.ttf'), 19 * K)
fs = ImageFont.truetype(os.path.join(root, 'src/mont_r.ttf'), 11 * K)
t = "LOCKSTEP"
d.text(((W - d.textlength(t, font=fb)) / 2, 188 * K), t, font=fb, fill=(240, 244, 252))
s = "Cadenta Studio"
d.text(((W - d.textlength(s, font=fs)) / 2, 220 * K), s, font=fs, fill=(233, 199, 112))
d.rounded_rectangle(((W - 56 * K) // 2, 282 * K, (W + 56 * K) // 2, 285 * K), radius=2 * K, fill=(59, 130, 246))
out = bg.convert('RGB').resize((164, 314), Image.LANCZOS)
out.save(os.path.join(root, 'src/welcome.bmp'))
out.resize((328, 628), Image.LANCZOS).save('/tmp/welcome_x2.png')
print('ok')
