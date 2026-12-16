# Проверка чтения карты из панели «Места назначения» (13.12): собирает mapRead из detect.inc и прогоняет снимки.
# Запуск: python3 tests/map/run.py. Ожидаемое - expected.txt (пусто - на снимке нет панели).
import glob, os, subprocess, numpy as np
from PIL import Image
D=os.path.dirname(os.path.abspath(__file__)); S=os.path.join(D,'../../src/friends/detect.inc')
s=open(S,encoding='utf-8').read(); a=s.index('// ---- какая карта выбрана'); z=s.index('static std::wstring g_mapBarName;')
body=s[a:z].replace('#include "map_tpl.inc"','#include "'+os.path.join(D,'../../src/friends/map_tpl.inc')+'"')
open('/tmp/map_t.cpp','w').write('''#include <vector>
#include <string>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <clocale>
typedef unsigned char BYTE; using std::min; using std::max;
'''+body+'''
int main(int c,char**v){ setlocale(LC_ALL,"C.UTF-8"); int w=atoi(v[2]),h=atoi(v[3]); std::vector<BYTE> px((size_t)w*h*4); FILE*f=fopen(v[1],"rb"); size_t r=fread(px.data(),1,px.size(),f); (void)r; fclose(f);
 if(c>4) printf("%ls\\n",mapBarRead(px.data(),w,h,atoi(v[4]),c>5?atof(v[5]):0.25,c>6?atof(v[6]):0.50,nullptr,c>7?atoi(v[7]):0).c_str()); else printf("%ls\\n",mapRead(px.data(),w,h).c_str()); }''')
subprocess.run(['g++','-O2','-std=c++17','/tmp/map_t.cpp','-o','/tmp/map_t'],check=True)
exp=dict((l[:4],l[5:].rstrip('\n')) for l in open(os.path.join(D,'expected.txt'),encoding='utf-8'))
bad=0
for p in sorted(x for x in glob.glob(os.path.join(D,'*.png')) if not os.path.basename(x).startswith('bar_')):
    k=os.path.basename(p)[:4]; a=np.asarray(Image.open(p).convert('RGB')); h,w,_=a.shape
    b=np.zeros((h,w,4),np.uint8); b[...,0]=a[...,2]; b[...,1]=a[...,1]; b[...,2]=a[...,0]
    open('/tmp/map_in.raw','wb').write(b.tobytes())
    got=subprocess.run(['/tmp/map_t','/tmp/map_in.raw',str(w),str(h)],capture_output=True,text=True).stdout.strip()
    ok=got==exp.get(k,''); bad+=not ok; print('OK  ' if ok else 'FAIL', k, got)
# нижняя строка (снимки старого размера: от 25% до 75% ширины экрана)
expb=dict((l[:4],l[5:].rstrip('\n')) for l in open(os.path.join(D,'expected_bar.txt'),encoding='utf-8'))
for p in sorted(glob.glob(os.path.join(D,'bar_*.png'))):
    nm=os.path.basename(p)[:-4].split('_'); k=nm[1]; gh=nm[2]
    a=np.asarray(Image.open(p).convert('RGB')); h,w,_=a.shape
    b=np.zeros((h,w,4),np.uint8); b[...,0]=a[...,2]; b[...,1]=a[...,1]; b[...,2]=a[...,0]
    open('/tmp/map_in.raw','wb').write(b.tobytes())
    xs=['0.30','0.65'] if len(nm)>3 and nm[3]=='n' else []  # _n - снимок нового размера (от 30% до 95%)
    if len(nm)>4: xs+= [nm[4]]  # _<ширина окна игры> (16.12: 4:3 и прочие не 16:9)
    got=subprocess.run(['/tmp/map_t','/tmp/map_in.raw',str(w),str(h),gh]+xs,capture_output=True,text=True).stdout.strip()
    ok=got==expb.get(k,''); bad+=not ok; print('OK  ' if ok else 'FAIL', 'снизу', k, got)
print('ошибок', bad)
