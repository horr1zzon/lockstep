import glob,sys
import sys; sys.path.insert(0,"/home/claude/mapocr")
from alg import *
L={'2318':('КОСМОПОРТ','ПРЕКРАЩЕНИЕ ОГНЯ'),'3033':('ПЕРЕВАЛ ПЕНДОЛА',None),'4b9b':('СИНИЕ ВОРОТА','ЗАМОРОЗКИ'),'78a7':('ПЕРЕВАЛ ПЕНДОЛА',None),
'8071':('СИНИЕ ВОРОТА','ПРЕКРАЩЕНИЕ ОГНЯ'),'836a':('СИНИЕ ВОРОТА','ЗАМОРОЗКИ'),'9c99':('ПЕРЕВАЛ ПЕНДОЛА','ПРЕКРАЩЕНИЕ ОГНЯ'),'a17a':('БУРНЫЕ ПОТОКИ',None),
'ccdd':('СИНИЕ ВОРОТА','ПРЕКРАЩЕНИЕ ОГНЯ'),'e749':('ПЕРЕВАЛ ПЕНДОЛА','ПРЕКРАЩЕНИЕ ОГНЯ'),'e9c9':('СИНИЕ ВОРОТА','ЗАМОРОЗКИ')}
R={}
for p in sorted(glob.glob('/tmp/trn/map/shots/*_00_panel_*.png')):
    k=p.split('/')[-1][:4]; r=read(p)
    print(k, None if r is None else [(x.shape if x is not None else None) for x in r], L.get(k))
    if r: R[k]=r
names=[(k,R[k][0],L[k][0]) for k in R]; conds=[(k,R[k][1],L[k][1]) for k in R if R[k][1] is not None]
def test(items):
    for k,b,lab in items:
        best=sorted(((iou(b,b2),lab2,k2) for k2,b2,lab2 in items if k2!=k),reverse=True)[:3]
        print(k,lab,[(round(s,2),l) for s,l,_ in best])
test(names); print(); test(conds)
