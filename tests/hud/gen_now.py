# Проверка ХП/брони/нока по скринам из админки «Скрины ХП» (12.12): собирает тест из текущего detect.inc.
# Имя снимка: <ник>_<W>x<H>_cy<Y>_hp<N>_ar<N>_an<N>_*.png (cy - где снимок в окне игры). Запуск: python3 gen_now.py
import re, glob, subprocess, struct
from PIL import Image
src=open('../../src/friends/detect.inc',encoding='utf-8').read()
a=src.index('static const double HUD_A2'); b=src.index('// Снимок полос ХП и брони на сервер')
c=src.index('// Нокнут: своя полоса здоровья'); d=src.index('// Таймер рейда: обратный отсчет')
hdr=open('hud_scale_test.cpp').read(); hdr=hdr[:hdr.index('static const double HUD_A2')]
main=r'''
int main(int argc,char**argv){ IW=atoi(argv[2]); IH=atoi(argv[3]); FILE*f=fopen(argv[1],"rb"); IMG.resize((size_t)IW*IH*4); size_t r=fread(IMG.data(),1,IMG.size(),f);(void)r; fclose(f);
 for(int i=0;i<3;++i) hudScale(nullptr,IW,IH);
 int hs=healthBarState(nullptr); int hp=-9,a=-9,n=-9; hudVitals(nullptr,hp,a,n); printf("%d %d %d %d\n",hs,hp,a,n); }
'''
open('/tmp/hud_now.cpp','w').write(hdr+'static double g_hudS = 0; static double g_hudKy = 1.0, g_hudC = 0.0;\n'+src[a:b]+src[c:d]+main)
subprocess.run(['g++','-O1','-std=c++17','/tmp/hud_now.cpp','-o','/tmp/hud_now'],check=True)
for f in sorted(glob.glob('shots/*.png')):
    m=re.search(r'_(\d+)x(\d+)_cy(\d+)_hp(\d+)_ar(\d+)_an(\d+)',f); W,H,cy,hp,ar,an=map(int,m.groups())
    im=Image.open(f).convert('RGBA'); F=Image.new('RGBA',(W,H),(0,0,0,255)); F.paste(im,(0,cy))
    bb=bytearray(F.tobytes()); bb[0::4],bb[2::4]=bb[2::4],bb[0::4]; open('/tmp/hud_in.raw','wb').write(bytes(bb))
    out=subprocess.run(['/tmp/hud_now','/tmp/hud_in.raw',str(W),str(H)],capture_output=True,text=True).stdout.split()
    hs,ghp,gar,gan=map(int,out); ok=hs==0 and abs(ghp-hp)<=2 and abs(gar-ar)<=3 and gan==an
    print(('OK  ' if ok else 'FAIL'), f, 'нок', hs, 'ХП', ghp, 'броня', gar, 'из', gan)
