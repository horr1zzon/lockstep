import base64,io,json
from PIL import Image
def b64(p,s=None,fmt='PNG',q=80):
    im=Image.open(p).convert('RGBA' if fmt=='PNG' else 'RGB')
    if s: im=im.resize(s,Image.LANCZOS)
    b=io.BytesIO(); im.save(b,fmt,quality=q); return f'data:image/{fmt.lower()};base64,'+base64.b64encode(b.getvalue()).decode()
A='/home/claude/lockstep/docs/shot_avatars/'
AV=b64(A+'user_1.png',(96,96)); AV2=b64(A+'user_2.png',(48,48)); AV3=b64(A+'user_3.png',(48,48)); AVME=b64(A+'me.png',(48,48)); AV4=b64(A+'user_4.png',(48,48)); AV5=b64(A+'user_5.png',(48,48)); AV6=b64(A+'user_6.png',(48,48)); AV7=b64(A+'user_7.png',(48,48))
BETA=b64('/home/claude/lockstep/src/badges/beta_96.png'); BEE=b64('/home/claude/lockstep/src/badges/bee_96.png')
BN=b64('/home/claude/lockstep/assets/banners/speranza.jpg',(1200,400),'JPEG',76)
STEAM=b64('/home/claude/lockstep/src/logo_steam.png',(40,40)); DISC=b64('/home/claude/lockstep/src/logo_discord.png',(40,40))
BGS={k:b64(f'/home/claude/lockstep/assets/banners/{k}.jpg',(1920,640),'JPEG',72) for k in ['sunset','dam','giant','observ','sphere','works']}
html=open('tpl.html',encoding='utf-8').read()
for k,v in dict(AV4=AV4,AV5=AV5,AV6=AV6,AV7=AV7,AV=AV,AV2=AV2,AV3=AV3,AVME=AVME,BETA=BETA,BEE=BEE,BN=BN,STEAM=STEAM,DISC=DISC).items(): html=html.replace('%%'+k+'%%',v)
import json
html=html.replace('%%BGS%%',json.dumps(BGS))
open('index.html','w',encoding='utf-8').write(html)
