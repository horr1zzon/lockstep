import glob,re,subprocess,struct,numpy as np,os,sys
sys.path.insert(0,'/tmp/ocrp')
D='/home/claude/lockstep/tests/ocr'
src=open('/home/claude/lockstep/src/friends/ocr_tpl.inc').read()
OT_H=int(re.search(r'OT_H = (\d+)',src).group(1))
W={}
for m in re.finditer(r"\{'(.)', (\d+), OT_\w+\}",src): W[m.group(1)]=int(m.group(2))
acc={c:[] for c in W}
fs=[f for f in sorted(glob.glob(D+'/crop_*.png')) if os.environ.get('EXCL','@@') not in f]
used=0
for f in fs:
    want=re.search(r'p[0-9a-z]+-[0-9a-z]+-[0-9a-z]+',f).group(0)
    if any(ch not in W for ch in want): continue
    subprocess.run(['python3','/tmp/toraw.py',f,'/tmp/ocrp/r.raw'])
    o=subprocess.run(['/tmp/ocrp/align','/tmp/ocrp/r.raw',want],capture_output=True,text=True).stdout.split()
    if not o or float(o[1])<0.55: continue
    b=open('/tmp/ocrp/al_%s.bin'%o[0],'rb').read()
    w,h=struct.unpack('ii',b[:8]); img=np.frombuffer(b[8:8+4*w*h],np.float32).reshape(h,w)
    n=struct.unpack('i',b[8+4*w*h:12+4*w*h])[0]; pos=np.frombuffer(b[12+4*w*h:12+4*w*h+4*n],np.int32)
    if n!=34: continue
    used+=1
    for i,ch in enumerate(want):
        x,y=pos[2*i],pos[2*i+1]; tw=W[ch]
        if x<0 or y<0 or x+tw>w or y+OT_H>h: continue
        acc[ch].append(img[y:y+OT_H,x:x+tw])
print('used',used,{c:len(v) for c,v in sorted(acc.items())})
out=['// шаблоны символов кода лобби (15.12) в виде «обводки» (насколько точка темнее самой светлой соседней 3x3):',
     '// высота цифр 20, окно 24 строки. Собрано tools/ocr_retrain.py выравниванием по известным кодам из tests/ocr.',
     'static const int OT_TH = 20, OT_H = %d;'%OT_H, 'struct OTpl { char c; int w; const unsigned char* px; };']
names=[]
oldpx={m.group(1):m.group(2) for m in re.finditer(r'static const unsigned char (OT_\w+)\[\] = \{([^}]*)\};',src)}
for ch in sorted(W):
    n='OT_%s'%('dash' if ch=='-' else ch)
    if len(acc[ch])>=3:
        t=np.clip(np.round(np.mean(acc[ch],0)),0,255).astype(int)
        out.append('static const unsigned char %s[] = {%s};'%(n,','.join(map(str,t.flatten()))))
    else:
        out.append('static const unsigned char %s[] = {%s};'%(n,oldpx[n]))
    names.append((ch,W[ch],n))
out.append('static const OTpl OT_ALL[] = {%s};'%(', '.join("{'%s', %d, %s}"%(c,w,n) for c,w,n in names)))
out.append('static const int OT_N = %d;'%len(names))
open('/home/claude/lockstep/src/friends/ocr_tpl.inc','w').write('\n'.join(out)+'\n')
