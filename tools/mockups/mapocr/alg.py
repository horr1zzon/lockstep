import numpy as np
from PIL import Image
NW=652; TH=13
def white_mask(bgra_rgb, w, h):
    # sample to 652 width, nearest (same as C++)
    sc=w/NW; H=int(h*NW/w)
    ys=(np.arange(H)*sc).astype(int); xs=(np.arange(NW)*sc).astype(int)
    a=bgra_rgb[ys][:,xs].astype(int)
    mn=a.min(axis=2); mx=a.max(axis=2)
    return (mn>200)&((mx-mn)<40), mx
def find_line(m, mx):
    H=m.shape[0]; x0,x1=int(NW*0.34),int(NW*0.92)
    cnt=m[:,x0:x1].sum(axis=1)
    med=np.median(mx[:,x0:x1],axis=1)
    run=0
    for y in range(H+1):
        ok = y<H and cnt[y]>=25 and med[y]<70
        if ok: run+=1
        else:
            if 9<=run<=18: return y-run, y-1
            run=0
    return None
def strip(m, s, e):
    x0,x1=int(NW*0.34),int(NW*0.97)
    rows=[s+ (r*(e-s+1))//TH for r in range(TH)]
    b=m[rows][:,x0:x1]
    cols=np.where(b.any(axis=0))[0]
    if len(cols)==0: return None
    b=b[:,cols[0]:]
    end=0; gap=0
    for i in range(b.shape[1]):
        if b[:,i].any(): end=i; gap=0
        else:
            gap+=1
            if gap>14: break
    return b[:,:end+1]
def blobs(b):
    occ=b.any(axis=0); out=[];st=None
    for i,o in enumerate(list(occ)+[False]):
        if o and st is None: st=i
        if not o and st is not None: out.append((st,i-1)); st=None
    return out
def split(b):
    # dash: blob width 3..12, rows used only within 4..9, at most 4 rows
    for (a,z) in blobs(b):
        wdt=z-a+1; rr=np.where(b[:,a:z+1].any(axis=1))[0]
        if 3<=wdt<=12 and len(rr)<=4 and rr.min()>=4 and rr.max()<=9 and a>20:
            # name = before, trimmed
            left=b[:,:a]; right=b[:,z+1:]
            lc=np.where(left.any(axis=0))[0]; rc=np.where(right.any(axis=0))[0]
            return left[:,:lc[-1]+1] if len(lc) else None, right[:,rc[0]:rc[-1]+1] if len(rc) else None
    return b, None
def resample(b, W):
    xs=(np.arange(W)*b.shape[1])//W
    return b[:,xs]
def iou(c, t):
    if abs(c.shape[1]-t.shape[1])>max(3,0.08*t.shape[1]): return 0
    r=resample(c,t.shape[1])
    def dil(b):
        p=np.pad(b,1); o=np.zeros_like(b)
        for dy in range(3):
            for dx in range(3): o|=p[dy:dy+b.shape[0],dx:dx+b.shape[1]]
        return o
    if r.sum()==0 or t.sum()==0: return 0
    pr=(r&dil(t)).sum()/r.sum(); rc=(t&dil(r)).sum()/t.sum()
    return min(pr,rc)
def read(path):
    im=np.asarray(Image.open(path).convert('RGB'))
    m,mx=white_mask(im, im.shape[1], im.shape[0])
    ln=find_line(m,mx)
    if not ln: return None
    b=strip(m,*ln)
    if b is None: return None
    return split(b)
