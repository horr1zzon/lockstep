import sys,glob,re,os,pickle
sys.path.insert(0,'/tmp/ocrp')
from lib import *
from scipy import ndimage as ndi
D='/home/claude/lockstep/tests/ocr'
oks=[l.split()[1] for l in open('/tmp/ocr_res.txt') if l.startswith('OK')]
def segs_plain(a):
    m=mask_plain(a,160,45)
    rows=m.sum(1); H=len(rows)
    y=H-1
    while y>=0 and rows[y]<2: y-=1
    e=y
    while y>=0 and rows[y]>=1: y-=1
    s=y+1
    band=m[s:e+1]
    lab,n=ndi.label(band,structure=np.ones((3,3)))
    objs=ndi.find_objects(lab)
    boxes=sorted([(o[1].start,o[1].stop-1,o[0].start+s,o[0].stop-1+s) for o in objs])
    # merge overlapping in x
    out=[]
    for b in boxes:
        if out:
            l=out[-1]; ov=min(l[1],b[1])-max(l[0],b[0])+1; nw=min(l[1]-l[0],b[1]-b[0])+1
            if ov*2>=nw: out[-1]=(min(l[0],b[0]),max(l[1],b[1]),min(l[2],b[2]),max(l[3],b[3])); continue
        out.append(b)
    # right cluster of >=17
    return out[-17:] if len(out)>=17 else None
samples={}
TH=20  # высота цифр в шаблоне
for f in oks:
    if not f.startswith('crop_'): continue
    want=re.search(r'p[0-9a-z]+-[0-9a-z]+-[0-9a-z]+',f).group(0)
    a=load(os.path.join(D,f)); sg=segs_plain(a)
    if not sg: continue
    # цифры 5043: индексы 1..4
    tops=[sg[i][2] for i in range(1,5)]; bots=[sg[i][3] for i in range(1,5)]
    top=int(np.median(tops)); bot=int(np.median(bots)); h=bot-top+1
    if not ((a.shape[0]==48 and h==12) or (a.shape[0]==64 and h==16)): continue
    sc=TH/h
    g=a.mean(2)
    for ch,b in zip(want,sg):
        x0=b[0]-1; x1=b[1]+1
        y0=top-int(round(2/sc)); y1=bot+int(round(2/sc))
        if y0<0 or y1>=a.shape[0] or x0<0 or x1>=a.shape[1]: continue
        p=g[y0:y1+1,x0:x1+1]
        w=max(1,int(round(p.shape[1]*sc))); hh=TH+4
        p=np.array(Image.fromarray(p.astype(np.float32)).resize((w,hh),Image.BILINEAR))
        samples.setdefault(ch,[]).append(p)
print({k:len(v) for k,v in sorted(samples.items())})
pickle.dump(samples,open('/tmp/ocrp/samples.pkl','wb'))
