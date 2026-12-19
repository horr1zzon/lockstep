# Генератор банка эталонов для теневого ридера кода (ocrCode2).
# Рисует JetBrains Mono (ПЛОСКИЙ ноль, без точки) и нормализует каждый символ
# тем же способом, что glyphBits2 в detect.inc (фикс. рамка gw=max(sw, gh*0.6), порог 35%).
# Запуск: python3 -I tools/ocr_jbm/genbank.py
# Шрифт JetBrainsMono-Regular.ttf должен лежать рядом (OFL, в репо не кладём - gitignore).
# Скачать: https://raw.githubusercontent.com/JetBrains/JetBrainsMono/master/fonts/ttf/JetBrainsMono-Regular.ttf
# Выход: src/friends/glyphbank2.inc
import os, numpy as np
from PIL import Image, ImageFont, ImageDraw
HERE=os.path.dirname(os.path.abspath(__file__))
FONT=os.path.join(HERE,'JetBrainsMono-Regular.ttf')
GW,GH=20,28
CHARS='0123456789abcdefghijklmnopqrstuvwxyz'

PX=200
def draw_big(ch):
    # рисуем глиф на холсте с ФИКСИРОВАННОЙ базовой линией, возвращаем серое изображение и его ink-bbox
    f=ImageFont.truetype(FONT,PX)
    asc,desc=f.getmetrics(); base=asc+40
    W=PX*2; H=asc+desc+80
    im=Image.new('L',(W,H),0); d=ImageDraw.Draw(im)
    b=f.getbbox(ch)
    d.text((40 - b[0], base - asc), ch, font=f, fill=255)  # базовая линия на y=base для всех символов
    a=np.asarray(im)
    ys,xs=np.where(a>128)
    return im, (xs.min(), xs.max(), ys.min(), ys.max())

# общая рамка строки: верх самого высокого и низ самого нижнего символа (как y0..y1 в игре)
_boxes={ch:draw_big(ch) for ch in CHARS}
_top=min(bb[2] for _,bb in _boxes.values()); _bot=max(bb[3] for _,bb in _boxes.values())
BAND=22  # высота строки кода в кадре на 1440p (прибл.), для мелкой выборки как в игре

def glyph_mask(ch):
    im, bb = _boxes[ch]
    # по вертикали - общая рамка строки, по горизонтали - своя ширина символа
    im = im.crop((bb[0], _top, bb[1]+1, _bot+1))
    im = im.resize((max(1, round(im.width*BAND/im.height)), BAND), Image.BILINEAR)
    a = (np.asarray(im) > 100).astype(np.uint8)
    if ch == '0':  # убрать точку в центре: оставить только кольцо (самый крупный компонент)
        a = keep_largest(a)
    return a

def keep_largest(a):
    lab=np.zeros_like(a,dtype=int); nid=0; from collections import deque
    for y in range(a.shape[0]):
        for x in range(a.shape[1]):
            if a[y,x] and not lab[y,x]:
                nid+=1; q=deque([(y,x)]); lab[y,x]=nid
                while q:
                    cy,cx=q.popleft()
                    for dy in(-1,0,1):
                        for dx in(-1,0,1):
                            ny,nx=cy+dy,cx+dx
                            if 0<=ny<a.shape[0] and 0<=nx<a.shape[1] and a[ny,nx] and not lab[ny,nx]:
                                lab[ny,nx]=nid; q.append((ny,nx))
    if nid<=1: return a
    best=max(range(1,nid+1), key=lambda i:(lab==i).sum())
    return (lab==best).astype(np.uint8)

def normalize(mask):
    # повтор glyphBits2: фикс. рамка по центру, выборка в сетку GWxGH, порог 35%
    gh,sw=mask.shape
    gw=max(sw, gh*6//10); bx=-(gw-sw)//2
    out=np.zeros((GH,GW),np.uint8)
    for gy in range(GH):
        ya=gy*gh//GH; yb=(gy+1)*gh//GH; yb=max(yb,ya+1)
        for gx in range(GW):
            xa=bx+gx*gw//GW; xb=bx+(gx+1)*gw//GW; xb=max(xb,xa+1)
            tot=0; ink=0
            for y in range(ya,yb):
                for x in range(xa,xb):
                    tot+=1
                    if 0<=x<sw and mask[y,x]: ink+=1
            out[gy,gx]=1 if ink*100>=tot*35 else 0
    return out

lines=[]
for ch in CHARS:
    g=normalize(glyph_mask(ch))
    bits=''.join('1' if g[r,c] else '0' for r in range(GH) for c in range(GW))
    lines.append('    {L\'%s\', "%s"},'%(ch,bits))
out='// Банк эталонов теневого ридера кода (ocrCode2). Сгенерирован tools/ocr_jbm/genbank.py из JetBrains Mono\n'
out+='// (шрифт игрового HUD, ноль плоский). Нормализация как в glyphBits2 (%dx%d). НЕ править руками.\n'%(GW,GH)
out+='static const Glyph2 g_glyphs2[] = {\n'+'\n'.join(lines)+'\n};\n'
out+='static const int g_glyphs2N = (int)(sizeof(g_glyphs2)/sizeof(g_glyphs2[0]));\n'
open(os.path.join(HERE,'..','..','src','friends','glyphbank2.inc'),'w',encoding='utf-8').write(out)
print('ok: %d глифов, %dx%d, %d бит каждый'%(len(CHARS),GW,GH,GW*GH))
