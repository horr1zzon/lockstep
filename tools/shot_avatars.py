# Заготовленные аватарки для снимков и макетов: user_1..user_12 и me (horr1zzon).
# Один и тот же user_N всегда получает одну и ту же картинку (фиксированный seed).
import random, math, sys
from PIL import Image, ImageDraw, ImageFilter
OUT = sys.argv[1] if len(sys.argv) > 1 else "docs/shot_avatars"
S = 256
PAL = [((255,94,87),(255,190,92)),((74,144,255),(120,230,255)),((61,220,132),(20,120,90)),((170,110,255),(255,120,200)),
       ((255,170,60),(200,60,40)),((40,200,200),(30,80,160)),((240,220,90),(90,170,60)),((255,120,160),(120,60,200)),
       ((90,110,140),(170,190,220)),((230,90,60),(70,40,120)),((120,220,170),(60,120,240)),((200,160,110),(90,60,40)),
       ((60,70,95),(110,140,255))]
def make(seed, name):
    r = random.Random(seed)
    a, b = PAL[seed % len(PAL)]
    im = Image.new("RGB", (S, S))
    px = im.load()
    ang = r.uniform(0, math.pi)
    ca, sa = math.cos(ang), math.sin(ang)
    for y in range(S):
        for x in range(S):
            t = ((x - S/2) * ca + (y - S/2) * sa) / S + 0.5
            t = min(1, max(0, t))
            px[x, y] = tuple(int(a[i] * (1 - t) + b[i] * t) for i in range(3))
    lay = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(lay)
    kind = seed % 4
    for k in range(r.randint(3, 6)):
        c = (255, 255, 255, r.randint(40, 110)) if r.random() < .6 else (0, 0, 0, r.randint(40, 90))
        cx, cy, rr = r.uniform(0, S), r.uniform(0, S), r.uniform(S*.12, S*.42)
        if kind == 0: d.ellipse((cx-rr, cy-rr, cx+rr, cy+rr), fill=c)
        elif kind == 1: d.rectangle((cx-rr, cy-rr*.6, cx+rr, cy+rr*.6), fill=c)
        elif kind == 2: d.polygon([(cx, cy-rr), (cx+rr, cy+rr*.8), (cx-rr, cy+rr*.8)], fill=c)
        else: d.ellipse((cx-rr, cy-rr, cx+rr, cy+rr), outline=c, width=int(S*.05))
    lay = lay.filter(ImageFilter.GaussianBlur(2))
    im = Image.alpha_composite(im.convert("RGBA"), lay).convert("RGB")
    im.save(f"{OUT}/{name}.png")
for n in range(1, 13): make(n * 7919, f"user_{n}")
make(424242, "me")
