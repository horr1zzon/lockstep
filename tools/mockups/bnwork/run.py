import sys, time, importlib, cv2, numpy as np
from paint import finish, save
mod = importlib.import_module(sys.argv[1])
only = set(int(a) for a in sys.argv[2:])
for n, fn, name in mod.SCENES:
    if only and n not in only: continue
    t = time.time()
    try:
        img = finish(fn(), seed=n)
        save(img, f'/tmp/bn/b{n:02d}.png')
        print(n, name, f'{time.time()-t:.1f}s')
    except Exception as e:
        import traceback; traceback.print_exc(); print(n, 'FAIL')
