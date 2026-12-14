import re, glob, os, asyncio
from playwright.async_api import async_playwright
R='/mnt/user-data/outputs/artifacts/d12edfa9-b969-4463-93b7-5713bc6f82c5/project'
os.makedirs('prev', exist_ok=True)
HSO={}
async def main():
    async with async_playwright() as p:
        b = await p.chromium.launch()
        pg = await b.new_page(viewport={'width':1600,'height':780})
        for f in sorted(glob.glob(R+'/*.dc.html')):
            s=open(f).read()
            helm=re.search(r'<helmet>(.*?)</helmet>',s,re.S).group(1)
            body=re.search(r'</helmet>(.*?)</x-dc>',s,re.S).group(1)
            for k in ['966bb08c0b7206f3c906de2f8bc5a02e','b193651bcb130f8ed218ba291ba7067a','c678df5fb9992af7e8c280d9e639474c','0fda0e1728423699fbbc98f363a276f3','7bf73bfcaf074f927519516a7e0355e2','a3f24a78b895658ca8761d83e1abcea2','b94ae8869ba7a6df68502234289d83af']: pass
            html='<html><head>'+re.sub(r'<link[^>]*>','',helm)+'</head><body>'+body+'</body></html>'
            await pg.set_content(html)
            n=os.path.basename(f).split('.')[0]
            # overflow check
            ov = await pg.evaluate('''()=>{const r=document.body.firstElementChild;let bad=[];r.querySelectorAll('*').forEach(e=>{const b=e.getBoundingClientRect(), R=r.getBoundingClientRect(); if(b.bottom>R.bottom+1||b.right>R.right+1) bad.push(e.tagName+':'+Math.round(b.bottom)+'/'+Math.round(b.right))}); return bad.slice(0,3)}''')
            if ov: print(n, ov)
            t = re.search(r'<title>(.*?)</title>', s).group(1)
            hb = await pg.evaluate('''()=>{const r=document.body.firstElementChild;const R=r.getBoundingClientRect();let m=0;r.querySelectorAll('*').forEach(e=>{m=Math.max(m,e.getBoundingClientRect().bottom-R.top)});return Math.ceil(m)}''')
            HSO[t] = max(560, min(1000, hb + 28))
            await pg.screenshot(path=f'prev/{n}.png', clip={'x':0,'y':0,'width':1600 if n=='P20' else 1200,'height':780})
        await b.close()
asyncio.run(main())
import json; json.dump(HSO, open('/home/claude/pfwork/hs.json','w'), ensure_ascii=False)
print(HSO)
