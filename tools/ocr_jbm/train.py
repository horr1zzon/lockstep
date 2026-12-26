# Обучение теневого ридера кода (ocrCode2): корпус tests/ocr/shadow -> src/friends/glyphbank2.inc
# Имя кадра: <любое>_<верный код p...-.....-.....>.png. Код в имени сверять ГЛАЗАМИ: боевое чтение путает 9/0 и 6/8.
# Буквы режутся теми же проходами, что в программе (code2Passes из detect.inc). Эталон = среднее по букве, отдельно
# для мелкого и крупного текста и для порогов / маски обводки. Кривые разборы строки отбрасываются.
# Запуск: python3 tools/ocr_jbm/train.py        проверка на кодах, которых нет в обучении, и новый банк
#         python3 tools/ocr_jbm/train.py --check  прогнать готовый банк через саму ocrCode2 (C++)
import glob,os,re,struct,subprocess,sys,tempfile,collections
import numpy as np
from PIL import Image
HERE=os.path.dirname(os.path.abspath(__file__)); ROOT=os.path.normpath(os.path.join(HERE,'..','..'))
OCR=os.path.join(ROOT,'tests','ocr'); INC=os.path.join(ROOT,'src','friends','glyphbank2.inc')
ABC='bcdfghjklmnpqrstvwxz2456789'; W,H=20,28; OK=95
subprocess.run([sys.executable,'-I','gen_test.py'],cwd=OCR,check=True)
src=open(os.path.join(OCR,'ocr_test.cpp'),encoding='utf-8').read(); tmp=tempfile.mkdtemp()
open(tmp+'/d.cpp','w',encoding='utf-8').write(src[:src.index('int main(')]+r'''
int main(int c,char**v){ for(int a=1;a<c;++a){ FILE*f=fopen(v[a],"rb"); if(!fread(&IW,4,1,f)||!fread(&IH,4,1,f))return 1; IMG.assign((size_t)IW*IH*4,0); if(!fread(IMG.data(),1,IMG.size(),f))return 1; fclose(f);
 int cf=0; std::wstring r=ocrCode2(IMG.data(),IW,IH,&cf); printf("F\t%d\t%ls\t%d\n",a-1,r.c_str(),cf);
 code2Passes(IMG.data(),IW,IH,[&](const BYTE*q,int y0,int y1,const std::vector<Seg>&s,int no){ printf("P\t%d\t%d\t",no,y1-y0+1); unsigned char b[GL2_W*GL2_H];
  for(int k=0;k<17;++k){ if(k==5||k==11)continue; glyphBits2(q,IW,y0,y1,s[k],b); for(int i=0;i<GL2_W*GL2_H;++i)putchar(b[i]?'1':'0'); putchar(' '); } putchar('\n'); }); } return 0; }''')
subprocess.run(['g++','-O2','-std=c++17','-w','-I'+os.path.join(ROOT,'src','friends'),tmp+'/d.cpp','-o',tmp+'/d'],check=True)
files=[f for f in sorted(glob.glob(OCR+'/shadow/*.png'))]; lab=[re.search(r'(p\d{4}-\w{5}-\w{5})\.png$',f).group(1) for f in files]
raw=[]
for i,f in enumerate(files):
    im=Image.open(f).convert('RGBA'); b=bytearray(im.tobytes()); b[0::4],b[2::4]=b[2::4],b[0::4]
    raw.append(f'{tmp}/{i}'); open(raw[-1],'wb').write(struct.pack('ii',*im.size)+bytes(b))
D=[[] for _ in files]; R=[None]*len(files); cur=0
for l in subprocess.run([tmp+'/d']+raw,capture_output=True,text=True,check=True).stdout.splitlines():
    p=l.split('\t')
    if p[0]=='F': cur=int(p[1]); R[cur]=(p[2],int(p[3]))
    else: D[cur].append((int(p[1]),int(p[2]),np.array([[c=='1' for c in g] for g in p[3].split()],bool).reshape(15,H,W)))
def report(res,t):
    good=lambda i: res[i][0].replace('g','q')[-5:]==lab[i].replace('g','q')[-5:]
    kinds=collections.OrderedDict((('new','боевой прочитал'),('u','боевой сомневался'),('f','боевой не прочитал')))
    kind=lambda i: os.path.basename(files[i])[0] if os.path.basename(files[i])[0] in 'uf' else 'new'
    print(t+':'); [print(f"  {n}: {sum(good(i) for i in range(len(files)) if kind(i)==k)}/{sum(kind(i)==k for i in range(len(files)))}") for k,n in kinds.items()]
    print(f"  уверенность >= {OK}: верно {sum(good(i) for i in range(len(files)) if res[i][1]>=OK)}, неверно {sum(not good(i) for i in range(len(files)) if res[i][1]>=OK)}")
if '--check' in sys.argv: report(R,'готовый банк через ocrCode2 (кадры из обучения)'); sys.exit()
def dil(a):
    p=np.pad(a,((0,0),(1,1),(1,1))); r=np.zeros_like(a)
    for y in range(3):
        for x in range(3): r|=p[:,y:y+H,x:x+W]
    return r
def score(G,T):
    f=lambda a:a.reshape(len(a),-1).astype(np.float32); g,dg,t,dt=f(G),f(dil(G)),f(T),f(dil(T))
    return np.minimum(g@dt.T/np.maximum(g.sum(1),1)[:,None],(dg@t.T)/np.maximum(t.sum(1),1)[None])
def collect(tr,skip=()):
    s=collections.defaultdict(list)
    for i in tr:
        gt=lab[i].replace('-','')
        for n,(no,h,G) in enumerate(D[i]):
            if (i,n) in skip: continue
            for k in range(15): s[gt[k],int(h>=18),int(no>=7)].append(G[k])
    o=[(k[0],np.mean(v,0)>=.5) for k,v in sorted(s.items()) if len(v)>=2]
    return np.array([c for c,_ in o]),np.array([t for _,t in o])
def train(tr):
    ch,T=collect(tr); skip=set()
    for i in tr:
        gt=lab[i].replace('-','')
        for n,(no,h,G) in enumerate(D[i]):
            s=score(G,T)
            if np.median([s[k][ch==gt[k]].max(initial=0) for k in range(15)])<.85: skip.add((i,n))
    return collect(tr,skip)
codes=sorted(set(lab)); res=[('',0)]*len(files)
for k in range(5):
    te=[i for i in range(len(files)) if codes.index(lab[i])%5==k]; ch,T=train([i for i in range(len(files)) if i not in te])
    al=np.array([c in ABC for c in ch]); c2,T2=ch[al],T[al]
    for i in te:
        for no,h,G in D[i]:
            s=score(G[5:],T2); cf=int(s[5:].max(1).min()*100)
            if cf>res[i][1]: res[i]=(''.join(c2[s.argmax(1)]),cf)
report(res,f'коды, которых не было в обучении (кадров {len(files)}, разных кодов {len(codes)})')
ch,T=train(range(len(files)))
jbm={m.group(1):m.group(2) for m in reversed(list(re.finditer(r"\{L'(.)',\s*\"([01]{560})\"\}",open(os.path.join(HERE,'jbm_base.inc')).read())))}
rows=[(c,''.join('1' if x else '0' for x in t.ravel()),'') for c,t in zip(ch,T)]+[(c,jbm[c],'  // запас: в кадрах не было') for c in '0123456789'+ABC if c not in set(ch) and not (c in '2456789' and c in set(ch))]
with open(INC,'w',encoding='utf-8') as f:
    f.write('// Банк букв теневого ридера кода (ocrCode2), 20x28. Вырезаны из кадров игры: tools/ocr_jbm/train.py. НЕ править руками.\nstatic const Glyph2 g_glyphs2[] = {\n')
    for c,b,n in rows: f.write(f"    {{L'{c}', \"{b}\"}},{n}\n")
    f.write(f'}};\nstatic const int g_glyphs2N = {len(rows)};\n')
print('банк:',len(rows),'эталонов, из запаса:',''.join(c for c,_,n in rows if n) or 'нет')
