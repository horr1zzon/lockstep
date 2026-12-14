import sys,glob,numpy as np
from PIL import Image
def load(p):
    im=Image.open(p).convert('RGB')
    if im.width!=652: im=im.resize((652,round(im.height*652/im.width)),Image.BILINEAR)
    a=np.asarray(im).astype(int); return a
def lines(a):
    x0,x1=int(652*0.33),int(652*0.95)
    r=a[:,x0:x1]; mx=r.min(axis=2)  # white text: all channels high
    bright=(mx>185).sum(axis=1)
    rows=[i for i,v in enumerate(bright) if v>=3]
    # group
    gs=[];s=None;p=None
    for i in rows:
        if s is None: s=i
        elif i-p>2: gs.append((s,p)); s=i
        p=i
    if s is not None: gs.append((s,p))
    return [(s,e) for s,e in gs if e-s>=5], bright
for p in sorted(glob.glob(sys.argv[1]+'/*_00_panel_*.png')):
    a=load(p); gs,_=lines(a); print(p.split('/')[-1][:16], gs)
