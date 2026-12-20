# Извлечение реальных глифов кода из размеченного корпуса (tests/ocr/shadow) + честная оценка.
# Корпус: tests/ocr/shadow/<любое>_<истинный код p...-...-...>.png
# Делает: собирает офлайн-инструмент ocr_dump из tests/ocr/ocr_test.cpp (сегментация + ocrCode2 из detect.inc),
#   прогоняет на каждом кропе, по истинному коду размечает сегменты, пишет real_glyphs_raw.json (реальные глифы 20x28),
#   печатает leave-one-out оценку (обучение на N-1, проверка на отложенном) по хвосту из 5 символов.
# Запуск: cd tests/ocr && python3 -I gen_test.py   (сначала пересобрать ocr_test.cpp из detect.inc)
#         python3 -I ../../tools/ocr_jbm/shadow_extract.py
import subprocess, struct, glob, re, os, json
from PIL import Image
HERE=os.path.dirname(os.path.abspath(__file__))
ROOT=os.path.normpath(os.path.join(HERE,'..','..'))
OCR=os.path.join(ROOT,'tests','ocr')
CORP=os.path.join(OCR,'shadow')
W,H=20,28
# 1) собрать ocr_dump из ocr_test.cpp (заменой main на выгрузку глифов)
src=open(os.path.join(OCR,'ocr_test.cpp'),encoding='utf-8').read()
head=src[:src.index('int main(')]
dump_main=r'''
int main(int c, char**v){
  FILE*f=fopen(v[1],"rb"); fread(&IW,4,1,f); fread(&IH,4,1,f); IMG.resize((size_t)IW*IH*4); fread(IMG.data(),1,IMG.size(),f); fclose(f);
  glyphsLoad(); const BYTE* px=IMG.data(); int w=IW,h=IH;
  int conf=0; std::wstring r2=ocrCode2(px,w,h,&conf);
  printf("READ2\t%ls\t%d\n", r2.c_str(), conf);
  std::string gta = c>2 ? v[2] : ""; std::wstring gt(gta.begin(), gta.end());
  t_inkMin=190; t_satMax=45; int y0,y1; std::vector<Seg> segs;
  if(segmentText(px,w,h,y0,y1,segs,false)){
    printf("NSEG\t%d\tGT\t%d\n",(int)segs.size(),(int)gt.size());
    if(!gt.empty() && segs.size()==gt.size())
      for(size_t i=0;i<segs.size();++i){ wchar_t ch=gt[i]; if(ch==L'-') continue;
        unsigned char b[GL2_W*GL2_H]; glyphBits2(px,w,y0,y1,segs[i],b);
        printf("GLYPH\t%c\t",(char)ch); for(int k=0;k<GL2_W*GL2_H;++k) putchar(b[k]?'1':'0'); putchar('\n'); }
  }
  return 0; }
'''
open('/tmp/ocr_dump.cpp','w').write(head+dump_main)
if subprocess.run(['g++','-O2','-std=c++17','-I'+os.path.join(ROOT,'src','friends'),'/tmp/ocr_dump.cpp','-o','/tmp/ocr_dump']).returncode:
    raise SystemExit('не собрался ocr_dump')
def conv(p):
    im=Image.open(p).convert('RGBA'); w,h=im.size; b=bytearray(im.tobytes())
    b[0::4],b[2::4]=b[2::4],b[0::4]; open('/tmp/d.raw','wb').write(struct.pack('ii',w,h)+bytes(b))
# 2) прогон по корпусу
crops=[]
for p in sorted(glob.glob(f'{CORP}/*.png')):
    m=re.search(r'(p[0-9a-z]+-[0-9a-z]+-[0-9a-z]+)', os.path.basename(p))
    if not m: continue
    gt=m.group(1); conv(p)
    out=subprocess.run(['/tmp/ocr_dump','/tmp/d.raw',gt],capture_output=True,text=True).stdout
    gl=[l.split('\t') for l in out.splitlines() if l.startswith('GLYPH')]
    if gl: crops.append({'gt':gt,'glyphs':[(g[1],g[2]) for g in gl]})
# 3) real_glyphs_raw.json (все образцы по символам)
samp={}
for c in crops:
    for ch,bits in c['glyphs']: samp.setdefault(ch,[]).append(bits)
json.dump(samp, open(os.path.join(HERE,'real_glyphs_raw.json'),'w'))
print(f"кропов: {len(crops)}; образцов на символ:", {k:len(v) for k,v in sorted(samp.items())})
# 4) leave-one-out оценка по хвосту
def tb(s):return [1 if x=='1' else 0 for x in s]
def near(g,y,x):
    for dy in(-1,0,1):
        for dx in(-1,0,1):
            yy,xx=y+dy,x+dx
            if 0<=yy<H and 0<=xx<W and g[yy*W+xx]: return True
    return False
def score(c,t):
    nc=nt=hc=ht=0
    for y in range(H):
        for x in range(W):
            i=y*W+x
            if c[i]:
                nc+=1
                if near(t,y,x): hc+=1
            if t[i]:
                nt+=1
                if near(c,y,x): ht+=1
    return 0.0 if not nc or not nt else min(hc/nc,ht/nt)
def maj(bl):
    n=len(bl); return [1 if sum(b[i] for b in bl)*2>=n else 0 for i in range(W*H)]
# запасной JBM (как в реальном банке - есть всегда для всех символов)
JBM={}
for m in re.finditer(r"\{L'(.)',\s*\"([01]{560})\"\}", open(os.path.join(HERE,'jbm_base.inc')).read()):
    JBM.setdefault(m.group(1), tb(m.group(2)))
def bank(train):
    s={}
    for c in train:
        for ch,bits in c['glyphs']: s.setdefault(ch,[]).append(tb(bits))
    bk={ch:[t] for ch,t in JBM.items()}           # JBM-запас по всем символам
    for ch,v in s.items(): bk.setdefault(ch,[]).insert(0, maj(v))  # реальный глиф впереди
    return bk
def rd(c,bk):
    best=-1;bc='?'
    for ch,tpls in bk.items():
        for t in tpls:
            sc=score(c,t)
            if sc>best:best=sc;bc=ch
    return bc
tok=0
print("\nleave-one-out (обучение на остальных, проверка на отложенном):")
for i,c in enumerate(crops):
    bk=bank([x for j,x in enumerate(crops) if j!=i])
    pred=''.join(rd(tb(b),bk) for _,b in c['glyphs']); truth=''.join(ch for ch,_ in c['glyphs'])
    ok=pred[-5:]==truth[-5:]; tok+=ok
    print(f"  {'OK ' if ok else 'xx '}{truth} -> {pred}")
print(f"\nхвост 5/5 верно (честно, LOO): {tok}/{len(crops)}")
