# Рендер выбранных звуков из docs/mockups/sounds.html через headless Chrome (OfflineAudioContext).
# Перед запуском: собрать /tmp/render/r.html (страница + window.__render), затем моно 22 кГц, пик -9 дБ.
import json,asyncio,numpy as np,wave
from playwright.async_api import async_playwright
JOBS=[("in",0,False,"invite_squad"),("ms",0,False,"message_drop"),("mon",6,True,"knock_heart"),("mon",6,False,"knock_heart_clean"),("up",0,False,"update_glass")]
async def main():
  async with async_playwright() as p:
    b=await p.chromium.launch(executable_path="/usr/bin/google-chrome",args=["--autoplay-policy=no-user-gesture-required"])
    pg=await b.new_page();await pg.goto("file:///tmp/render/r.html")
    for k,i,nz,name in JOBS:
      r=await pg.evaluate(f"window.__render('{k}',{i},{'true' if nz else 'false'})")
      x=np.stack([np.array(r['l']),np.array(r['r'])],1)
      a=np.abs(x).max(1);thr=a.max()*10**(-60/20);last=np.nonzero(a>thr)[0][-1]
      x=x[:last+1]
      fade=min(2205,len(x));x[-fade:]*=np.linspace(1,0,fade)[:,None]
      x=x/np.abs(x).max()*10**(-9/20)
      pcm=(x*32767).astype('<i2')
      with wave.open(f"/tmp/render/{name}.wav","wb") as w:
        w.setnchannels(2);w.setsampwidth(2);w.setframerate(44100);w.writeframes(pcm.tobytes())
      print(name,round(len(x)/44100,2),"s",r['ms'])
    await b.close()
asyncio.run(main())
