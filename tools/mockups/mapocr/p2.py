import sys,glob,numpy as np
from PIL import Image
exec(open('proto.py').read().split('for p in')[0])
for p in sorted(glob.glob(sys.argv[1]+'/*_00_panel_*.png')):
    a=load(p); x0,x1=int(652*0.34),int(652*0.92)
    r=a[:,x0:x1]; mn=r.min(axis=2); mxx=r.max(axis=2)
    # panel bg: dark bluish; row median
    med=np.median(mxx,axis=1)
    band=[i for i in range(len(med)) if med[i]<60]
    w=(mn>200)&( (mxx-mn)<40)
    cnt=w.sum(axis=1)
    s=' '.join(f'{i}:{cnt[i]}' for i in range(len(cnt)) if cnt[i]>=4 and med[i]<70)
    print(p.split('/')[-1][:8], 'band',(band[0],band[-1]) if band else None, s[:300])
