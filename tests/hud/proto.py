from PIL import Image
import numpy as np
fs=['b93368e9','681888b2','da4bdf86','eb9c8fb6','e7d1bd64','336a7ed8','99afa2ce']
H=1439.0
c2,c1,c0=9.39954270e-05,-1.58911257e-01,1.37438604e+03
# normalized: u=x/H ; yHP(u)/H = a2 u^2 + a1 u + a0
a2,a1,a0=c2*H,c1,c0/H
print('consts',a2,a1,a0, 'x0',60/H,'x1',407/H,'armor dy',27/H)
def vit(a):
    Hh=a.shape[0]
    x0=int(Hh*60/H); x1=int(Hh*407/H)
    def yc(x,dy=0): u=x/Hh; return int(round((a2*u*u+a1*u+a0)*Hh - dy*Hh))
    # HP
    last=-1; gap=0
    for x in range(x0,x1+1):
        y=yc(x); p=a[y-1:y+2,x]
        if p.min(axis=1).max()>200: last=x; gap=0
        else:
            gap+=1
            if gap>max(3,int(Hh*4/H)): break
    hp=0 if last<0 else (last-x0+1)/(x1-x0+1)
    # armor
    cls=[]
    for x in range(x0,x1+1):
        y=yc(x,27/H); p=a[y-1:y+2,x].mean(axis=0); r,g,b=p
        if b>140 and b-r>60: cls.append('B')
        elif abs(r-g)<22 and abs(b-g)<32 and 45<g<115: cls.append('g')
        else: cls.append('.')
    n=len(cls); cover=sum(c!='.' for c in cls)/n
    if cover<0.8: return round(hp*100),None
    runs=[];cur=None;ln=0
    for c in cls+['#']:
        if c==cur: ln+=1
        else:
            if cur in('B','g') and ln>=int(n*0.05): runs.append((cur,ln))
            cur=c;ln=1
    # block width estimate
    nb=None
    lens=sorted(l for _,l in runs)
    med=lens[len(lens)//2] if lens else 0
    best=min([4,7,9],key=lambda N: abs(med - n/N))
    blue=sum(c=='B' for c in cls); tot=blue+sum(c=='g' for c in cls)
    filled=round(blue/tot*best) if tot else 0
    return round(hp*100),(filled,best,runs)
for i,f in enumerate(fs,1):
    a=np.asarray(Image.open(f'/mnt/user-data/uploads/{f}-image.png').convert('RGB')).astype(int)
    print(i,vit(a))
