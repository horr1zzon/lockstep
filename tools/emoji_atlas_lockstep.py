# Атлас смайликов в стиле Lockstep (перерисованы через ChatGPT по нашим листам 4x4, assets/emoji_lockstep/sheet_01..15.png).
# Порядок и коды те же, что в tools/emoji_atlas.py (emoji_tbl.inc не меняется, кроме EMO_CELL).
# Запуск: python3 tools/emoji_atlas_lockstep.py <icons.json набора tabler>
import sys, os, re, json, subprocess, tempfile
from PIL import Image
root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
tabler = sys.argv[1]
C, FIT, N, cols = 128, 122, 225, 16
TABS = ['clock', 'mood-smile', 'hand-stop', 'target-arrow', 'heart', 'circle-check']
rows = (N + cols - 1) // cols + 1
at = Image.new('RGBA', (cols * C, rows * C), (0, 0, 0, 0))
for i in range(N):
    sh = Image.open(os.path.join(root, f'assets/emoji_lockstep/sheet_{i // 16 + 1:02d}.png')).convert('RGBA')
    W = sh.size[0] // 4; k = i % 16
    cell = sh.crop(((k % 4) * W, (k // 4) * W, (k % 4 + 1) * W, (k // 4 + 1) * W))
    a = cell.getchannel('A').point(lambda v: 255 if v > 8 else 0)
    bb = a.getbbox(); cell = cell.crop(bb)
    w, h = cell.size; s = FIT / max(w, h)
    nw, nh = max(1, round(w * s)), max(1, round(h * s))
    im = cell.convert('RGBa').resize((nw, nh), Image.LANCZOS).convert('RGBA')
    at.alpha_composite(im, ((i % cols) * C + (C - nw) // 2, (i // cols) * C + (C - nh) // 2))
tb = json.load(open(tabler))
with tempfile.TemporaryDirectory() as td:
    for k, n in enumerate(TABS):
        ic = tb['icons'][n]
        p = os.path.join(td, 't.svg'); o = os.path.join(td, 't.png')
        open(p, 'w').write(f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24">{ic["body"].replace("currentColor", "#ffffff")}</svg>')
        subprocess.run(['rsvg-convert', '-w', str(C - 14), '-h', str(C - 14), p, '-o', o], check=True)
        at.alpha_composite(Image.open(o).convert('RGBA'), (k * C + 7, (rows - 1) * C + 7))
at.save(os.path.join(root, 'src/emoji/atlas.png'), optimize=True)
t = os.path.join(root, 'src/friends/emoji_tbl.inc')
s = open(t).read(); s = re.sub(r'EMO_CELL = \d+', f'EMO_CELL = {C}', s); open(t, 'w').write(s)
# 256 цветов (pngquant): на глаз без разницы, 1,2 МБ вместо 4,9
ap = os.path.join(root, 'src/emoji/atlas.png')
subprocess.run(['pngquant', '256', '--speed', '1', '-f', '-o', ap, ap], check=True)
print('атлас', at.size, os.path.getsize(os.path.join(root, 'src/emoji/atlas.png')) // 1024, 'КБ')
