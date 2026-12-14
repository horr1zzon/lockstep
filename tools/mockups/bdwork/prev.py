import re, glob, os, asyncio, json
from playwright.async_api import async_playwright
R='/mnt/user-data/outputs/artifacts/29960bba-ad09-4bf2-bd4b-9dc51a335359/project'
os.makedirs('prev', exist_ok=True); HS={}
async def main():
    async with async_playwright() as p:
        b = await p.chromium.launch(); pg = await b.new_page(viewport={'width':1360,'height':900})
        for f in sorted(glob.glob(R+'/*.dc.html')):
            s=open(f).read()
            helm=re.search(r'<helmet>(.*?)</helmet>',s,re.S).group(1); body=re.search(r'</helmet>(.*?)</x-dc>',s,re.S).group(1)
            await pg.set_content('<html><head>'+re.sub(r'<link[^>]*>','',helm)+'</head><body>'+body+'</body></html>')
            n=os.path.basename(f)
            h = await pg.evaluate('()=>{const r=document.body.firstElementChild;const R=r.getBoundingClientRect();let m=0;for(const c of r.children){const b=c.getBoundingClientRect();if(b.height)m=Math.max(m,b.bottom-R.top)}return Math.ceil(m+40)}')
            w = await pg.evaluate('()=>document.body.firstElementChild.scrollWidth')
            HS[n]=h
            await pg.screenshot(path=f'prev/{n[:-8]}.png', full_page=True)
            print(n, w, h)
        await b.close()
asyncio.run(main()); json.dump(HS, open('hs2.json','w'))
