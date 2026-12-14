import base64,json,cv2
def b64f(p,q=None,size=None):
    im=cv2.imread(p,cv2.IMREAD_UNCHANGED)
    if size: im=cv2.resize(im,size,interpolation=cv2.INTER_AREA)
    ext='.png' if p.endswith('.png') else '.jpg'
    ok,buf=cv2.imencode(ext,im,[cv2.IMWRITE_JPEG_QUALITY,q or 80] if ext=='.jpg' else [])
    return f'data:image/{"png" if ext==".png" else "jpeg"};base64,'+base64.b64encode(buf).decode()
ks=['aurora','depth','grid','topo','hex','stars','snow','ember','speranza','dam','observ','sunset']
BG={k:b64f(f'bg/{k}.jpg',78) for k in ks}
import glob,os
for p in sorted(glob.glob('bg2/*.jpg')): BG['g_'+os.path.basename(p)[:-4]]=b64f(p,80)
h=open('tpl.html',encoding='utf-8').read()
h=h.replace('%%BGS%%',json.dumps(BG)).replace('%%AV2%%',b64f('/home/claude/lockstep/docs/shot_avatars/user_2.png',size=(80,80))).replace('%%AV3%%',b64f('/home/claude/lockstep/docs/shot_avatars/user_3.png',size=(80,80))).replace('%%AV1%%',b64f('/home/claude/lockstep/docs/shot_avatars/user_1.png',size=(80,80))).replace('%%BADGE%%',b64f('/home/claude/lockstep/src/badges/beta_32.png')).replace('%%DESK%%',b64f('/home/claude/lockstep/assets/banners/speranza.jpg',70,(1280,427)))
open('index.html','w',encoding='utf-8').write(h);print(len(h))
