#!/usr/bin/env python3
# Картинка к посту в Telegram: логотип и номер версии. python3 tools/post_cover.py 2.8.2 -> out/post_2.8.2.png (1280x720)
import sys, os
from PIL import Image, ImageDraw, ImageFont, ImageFilter
ver = sys.argv[1]
root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
W, H = 1280, 720
bg = Image.new('RGB', (W, H), (9, 13, 24))
glow = Image.new('RGB', (W, H), (0, 0, 0)); g = ImageDraw.Draw(glow)
g.ellipse((-150, -250, 650, 450), fill=(40, 70, 140)); g.ellipse((650, 330, 1450, 1030), fill=(70, 50, 20))
bg = Image.blend(bg, glow.filter(ImageFilter.GaussianBlur(170)), 0.5).convert('RGBA')
logo = Image.open(os.path.join(root, 'src/logo_mark.png')).convert('RGBA').resize((220, 220), Image.LANCZOS)
bg.alpha_composite(logo, ((W - 220) // 2, 130))
d = ImageDraw.Draw(bg)
fb = ImageFont.truetype(os.path.join(root, 'src/mont_sb.ttf'), 92)
for sz in range(92, 40, -4):  # длинная строка (две версии через дефис) - шрифт меньше, чтобы влезла с полями
    fb = ImageFont.truetype(os.path.join(root, 'src/mont_sb.ttf'), sz)
    if ImageDraw.Draw(bg).textlength(f"Lockstep {ver}", font=fb) <= W - 160: break
fs = ImageFont.truetype(os.path.join(root, 'src/mont_r.ttf'), 28)
t = f"Lockstep {ver}"
d.text(((W - d.textlength(t, font=fb)) / 2, 380), t, font=fb, fill=(240, 244, 252))
s = "Cadenta Studio"
d.text(((W - d.textlength(s, font=fs)) / 2, 510), s, font=fs, fill=(233, 199, 112))
os.makedirs(os.path.join(root, 'out'), exist_ok=True)
p = os.path.join(root, 'out', f'post_{ver.replace(" ", "")}.png')
bg.convert('RGB').save(p); print(p)
