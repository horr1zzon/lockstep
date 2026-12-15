import pickle,numpy as np
from PIL import Image
S=pickle.load(open('/tmp/ocrp/samples.pkl','rb'))
TH=20; HH=TH+4
out=['// шаблоны символов кода лобби (15.12): средняя яркость по образцам из tests/ocr, высота цифр 20 точек, окно 24 строки',
     '// (2 точки над цифрами и 2 под). Собрано tools/ocr_tpl.py из снимков, которые прежнее чтение прочитало верно.',
     'static const int OT_TH = %d, OT_H = %d;' % (TH,HH), 'struct OTpl { char c; int w; const unsigned char* px; };']
names=[]
for c in sorted(S):
    v=S[c]; w=int(np.median([p.shape[1] for p in v]))
    t=np.mean([np.array(Image.fromarray(p).resize((w,HH),Image.BILINEAR)) for p in v],0)
    t=np.clip(np.round(t),0,255).astype(int)
    n='OT_%s'%('dash' if c=='-' else c)
    out.append('static const unsigned char %s[] = {%s};'%(n,','.join(map(str,t.flatten()))))
    names.append((c,w,n))
out.append('static const OTpl OT_ALL[] = {%s};'%(', '.join("{'%s', %d, %s}"%(c,w,n) for c,w,n in names)))
out.append('static const int OT_N = %d;'%len(names))
open('/home/claude/lockstep/src/friends/ocr_tpl.inc','w').write('\n'.join(out)+'\n')
print(len(names))
