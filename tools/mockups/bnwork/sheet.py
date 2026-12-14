import sys, cv2, numpy as np
ns = [int(a) for a in sys.argv[2:]]
tiles = []
for n in ns:
    im = cv2.imread(f'/tmp/bn/b{n:02d}.png'); im = cv2.resize(im, (800, 240), interpolation=cv2.INTER_AREA)
    cv2.putText(im, f'{n:02d}', (10, 26), cv2.FONT_HERSHEY_SIMPLEX, 0.8, (255,255,255), 2)
    tiles.append(im)
while len(tiles) % 2: tiles.append(np.zeros_like(tiles[0]))
rows = [np.hstack([tiles[i], np.zeros((240, 8, 3), np.uint8), tiles[i+1]]) for i in range(0, len(tiles), 2)]
out = np.vstack([np.vstack([r, np.zeros((8, r.shape[1], 3), np.uint8)]) for r in rows])
cv2.imwrite(sys.argv[1], out, [cv2.IMWRITE_JPEG_QUALITY, 85])
