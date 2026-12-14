import numpy as np, cv2, math
W,H=848,1100
rng=np.random.default_rng(7)
def save(n,img): cv2.imwrite(f'bg/{n}.jpg',np.clip(img,0,255).astype(np.uint8),[cv2.IMWRITE_JPEG_QUALITY,82])
yy,xx=np.mgrid[0:H,0:W].astype(np.float32)
def glow(cx,cy,rx,ry,col,a):
    d=((xx-cx)/rx)**2+((yy-cy)/ry)**2; g=np.exp(-d*1.6)*a
    return g[...,None]*np.array(col,np.float32)[None,None,::-1]
def base(c): return np.ones((H,W,3),np.float32)*np.array(c,np.float32)[::-1]
def grain(img,s=4): return img+rng.normal(0,s,(H,W,1)).astype(np.float32)
def smooth_noise(scale,seed):
    r=np.random.default_rng(seed).random((H//scale+2,W//scale+2)).astype(np.float32)
    return cv2.resize(cv2.GaussianBlur(r,(0,0),1.2),(W,H),interpolation=cv2.INTER_CUBIC)
# 1 aurora
im=base((12,13,18))+glow(W*.85,H*.1,520,420,(59,130,246),.55)+glow(W*.1,H*.85,500,560,(124,58,237),.45)+glow(W*.5,H*.5,400,300,(20,184,166),.10)
save('aurora',grain(im))
# 2 depth: teal
im=base((8,14,18))+glow(W*.5,-80,800,700,(16,110,120),.55)+glow(W*.5,H+100,700,500,(5,30,60),.6)
save('depth',grain(im,3))
# 3 grid
im=base((13,15,20))+glow(W*.5,H*.35,600,500,(40,70,140),.35)
g=np.zeros((H,W),np.float32)
for x in range(0,W,40): g[:,x]=1
for y in range(0,H,40): g[y,:]=1
for x in range(0,W,200): g[:,x:x+2]=2
for y in range(0,H,200): g[y:y+2,:]=2
g=cv2.GaussianBlur(g,(0,0),0.6)
im+=g[...,None]*np.array([255,170,90],np.float32)[None,None]*0.09
save('grid',grain(im,3))
# 4 topo
n=smooth_noise(90,3)*0.6+smooth_noise(40,5)*0.4
v=(n*14)%1.0; line=np.exp(-((np.minimum(v,1-v))/0.035)**2)
im=base((14,15,19))+glow(W*.2,H*.2,600,500,(70,90,120),.25)
im+=line[...,None]*np.array([200,190,170],np.float32)[None,None]*0.16
save('topo',grain(im,3))
# 5 hex
im=base((15,14,18))+glow(W*.8,H*.8,600,600,(180,120,40),.22)
hexm=np.zeros((H,W),np.uint8); R=46
for row in range(-1,H//int(R*1.5)+3):
    for col in range(-1,W//int(R*1.732)+3):
        cx=col*R*1.732+(R*0.866 if row%2 else 0); cy=row*R*1.5
        pts=np.array([[cx+R*math.cos(math.radians(60*i+30)),cy+R*math.sin(math.radians(60*i+30))] for i in range(6)],np.int32)
        cv2.polylines(hexm,[pts],True,255,1,cv2.LINE_AA)
im+=hexm[...,None].astype(np.float32)/255*np.array([120,170,230],np.float32)[None,None]*0.11
save('hex',grain(im,3))
# 6 stars
im=base((8,9,16))+glow(W*.6,H*.3,700,400,(60,40,120),.35)+glow(W*.2,H*.9,500,400,(20,60,120),.3)
st=np.zeros((H,W),np.float32)
for _ in range(900):
    x,y=rng.integers(0,W),rng.integers(0,H); st[y,x]=rng.random()**3*255
for _ in range(40):
    x,y=rng.integers(0,W),rng.integers(0,H); cv2.circle(st,(int(x),int(y)),2,230,-1,cv2.LINE_AA)
st=cv2.GaussianBlur(st,(0,0),0.7)+cv2.GaussianBlur(st,(0,0),3)*0.8
im+=st[...,None]*np.array([1,0.95,0.9],np.float32)[None,None]
save('stars',grain(im,2))
# 7 snow
im=base((14,18,26))+glow(W*.5,-50,700,600,(120,170,230),.35)
sn=np.zeros((H,W),np.float32)
for _ in range(500):
    x,y=rng.integers(0,W),rng.integers(0,H); r=rng.choice([1,1,1,2,2,3]); cv2.circle(sn,(int(x),int(y)),int(r),float(rng.uniform(80,200)),-1,cv2.LINE_AA)
sn=cv2.GaussianBlur(sn,(0,0),1.0)
im+=sn[...,None]*0.55
# drift bottom
drift=(yy>H-90+18*np.sin(xx/70)+10*np.sin(xx/23)).astype(np.float32); drift=cv2.GaussianBlur(drift,(0,0),2)
im=im*(1-drift[...,None]*0.75)+drift[...,None]*np.array([235,225,215],np.float32)[None,None]*0.75*0.35
save('snow',grain(im,3))
# 8 ember
im=base((14,10,10))+glow(W*.5,H+60,800,520,(200,70,30),.55)+glow(W*.9,H*.2,400,400,(120,40,20),.2)
em=np.zeros((H,W),np.float32)
for _ in range(160):
    x,y=rng.integers(0,W),int(H*rng.random()**0.5); cv2.circle(em,(int(x),int(y)),int(rng.choice([1,2,2,3])),float(rng.uniform(100,255)),-1,cv2.LINE_AA)
em=cv2.GaussianBlur(em,(0,0),1.2)+cv2.GaussianBlur(em,(0,0),5)*1.5
im+=em[...,None]*np.array([0.25,0.55,1.0],np.float32)[None,None]
save('ember',grain(im,3))
# 9-12 banner scenes portrait, blurred+darkened
for k in ['speranza','dam','observ','sunset']:
    b=cv2.imread(f'/home/claude/lockstep/assets/banners/{k}.jpg'); bh,bw=b.shape[:2]
    cw=int(bh*W/H); x0=(bw-cw)//2 if k!='sunset' else int(bw*0.55-cw/2)
    c=cv2.resize(b[:,x0:x0+cw],(W,H),interpolation=cv2.INTER_CUBIC)
    c=cv2.GaussianBlur(c,(0,0),2.2).astype(np.float32)
    v=np.linspace(0.62,0.40,H,dtype=np.float32)[:,None,None]
    save(k,grain(c*v,2))
print('ok')
