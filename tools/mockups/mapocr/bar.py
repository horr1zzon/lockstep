import numpy as np, glob, sys
from PIL import Image
TH=13
def mask(a, gh):
    # a: RGB crop; gh: game height -> 1080 units scale
    sc=gh/1080.0
    H=int(a.shape[0]/sc); W=int(a.shape[1]/sc)
    ys=(np.arange(H)*sc).astype(int); xs=(np.arange(W)*sc).astype(int)
    b=a[ys][:,xs].astype(int); mn=b.min(axis=2); mx=b.max(axis=2)
    return (mn>200)&((mx-mn)<40)
def line(m, x0):
    cnt=m[:,x0:].sum(axis=1); H=len(cnt); run=0; best=None
    for y in range(H+1):
        ok=y<H and cnt[y]>=6
        if ok: run+=1
        else:
            if 8<=run<=30:
                a,z=y-run,y-1; mxc=cnt[a:z+1].max()
                rr=[i for i in range(a,z+1) if cnt[i]>=0.3*mxc]
                if rr and 8<=rr[-1]-rr[0]+1<=20: best=(rr[0],rr[-1])
            run=0
    return best   # нижняя подходящая строка
def words(m,s,e,x0):
    rows=[s+(r*(e-s+1))//TH for r in range(TH)]
    b=m[rows][:,x0:]
    occ=b.any(axis=0); ws=[];st=None;gap=0;last=-1
    for i,o in enumerate(list(occ)+[False]*10):
        if o:
            if st is None: st=i
            last=i; gap=0
        elif st is not None:
            gap+=1
            if gap>=5: ws.append((st,last)); st=None
    return b,ws
def dil(b):
    p=np.pad(b,1); o=np.zeros_like(b)
    for dy in range(3):
        for dx in range(3): o|=p[dy:dy+b.shape[0],dx:dx+b.shape[1]]
    return o
def strip(m,s,e,x0):
    rows=[s+(r*(e-s+1))//TH for r in range(TH)]
    return m[rows][:,x0:]
def slide(b,t):
    # лучший счёт окна ширины t по полосе b (без растяжения)
    tw=t.shape[1]; W=b.shape[1]
    if W<tw: return 0,-1
    db=dil(b); dt=dil(t); nt=t.sum(); best=(0,-1)
    for x in range(0,W-tw+1):
        c=b[:,x:x+tw]; nc=c.sum()
        if nc<nt*0.6 or nc>nt*1.6: continue
        pr=(c&dt).sum()/nc; rc=(t&db[:,x:x+tw]).sum()/nt
        s=min(pr,rc)
        if s>best[0]: best=(s,x)
    return best
