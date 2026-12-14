import re, os, json, asyncio
from playwright.async_api import async_playwright
R='/mnt/user-data/outputs/artifacts/d12edfa9-b969-4463-93b7-5713bc6f82c5/project'
names=json.load(open('/home/claude/pfwork/names2.json'))
HSO={}
async def main():
    async with async_playwright() as p:
        b=await p.chromium.launch(); pg=await b.new_page(viewport={'width':1280,'height':900})
        for fn,t in names:
            s=open(R+'/'+fn).read()
            helm=re.search(r'<helmet>(.*?)</helmet>',s,re.S).group(1); body=re.search(r'</helmet>(.*?)</x-dc>',s,re.S).group(1)
            body=re.sub(r'height: \d+px; box-sizing: border-box; padding: 32px; overflow: hidden','height: auto; box-sizing: border-box; padding: 32px; overflow: visible',body,1)
            await pg.set_content('<html><head>'+re.sub(r'<link[^>]*>','',helm)+'</head><body>'+body+'</body></html>')
            h=await pg.evaluate('()=>Math.ceil(document.body.firstElementChild.getBoundingClientRect().height)')
            wide=await pg.evaluate('''()=>{const r=document.body.firstElementChild.getBoundingClientRect();let bad=[];document.querySelectorAll('*').forEach(e=>{const b=e.getBoundingClientRect();if(b.right>r.right+1)bad.push(e.tagName+Math.round(b.right))});return bad.slice(0,3)}''')
            if wide: print(fn,wide)
            HSO[t]=h
            await pg.set_viewport_size({'width':1280,'height':h}); await pg.screenshot(path=f'prev/{fn}.png',full_page=True)
        await b.close()
asyncio.run(main()); json.dump(HSO,open('/home/claude/pfwork/hs2.json','w'),ensure_ascii=False); print(HSO)
