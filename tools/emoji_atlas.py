# Атлас смайликов Noto (Google, Apache 2.0) для панели и чата: src/emoji/atlas.png + src/friends/emoji_tbl.inc
# Запуск: python3 tools/emoji_atlas.py <папка noto-emoji> <icons.json набора tabler из @iconify-json/tabler>
import sys, json, os, subprocess, tempfile
from PIL import Image
noto, tabler = sys.argv[1], sys.argv[2]
root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CATS = [
 ('faces', "1f600 1f603 1f604 1f601 1f606 1f605 1f923 1f602 1f642 1f643 1f609 1f60a 1f607 1f970 1f60d 1f929 1f618 1f60b 1f61b 1f61c 1f92a 1f61d 1f911 1f917 1f92d 1f92b 1f914 1f910 1f928 1f610 1f611 1f636 1f60f 1f612 1f644 1f62c 1f60c 1f614 1f62a 1f924 1f634 1f637 1f912 1f915 1f922 1f92e 1f975 1f976 1f974 1f635 1f92f 1f920 1f973 1f60e 1f913 1f9d0 1f615 1f61f 1f641 1f62e 1f62f 1f632 1f633 1f97a 1f626 1f627 1f628 1f630 1f625 1f622 1f62d 1f631 1f616 1f623 1f61e 1f613 1f629 1f62b 1f971 1f624 1f621 1f620 1f92c 1f608 1f47f 1f480 1f4a9 1f921 1f47b 1f47d 1f916"),
 ('hands', "1f44d 1f44e 1f44c 1f90c 270c 1f91e 1f91f 1f918 1f919 1f448 1f449 1f446 1f447 261d 270b 1f91a 1f590 1f596 1f44b 1f91d 1f64f 1f44f 1f64c 1f450 1f932 1f4aa 1f9be 270d 1f485 1f933 1f440 1f9e0 1fae1"),
 ('game', "1f3af 1f52b 1f6e1 2694 1f5e1 1f3f9 1f4a3 1f9e8 1f4a5 1f3ae 1f579 1f3c6 1f947 1f948 1f949 1f396 1f48e 1f4b0 1fa99 1f511 1f5dd 1f9f0 1fa79 1f48a 1f691 23f1 23f3 1f4e6 1f392 1f5fa 1f9ed 1f526 1f4e1 1f6f0 1f680 1f681 2708 1f697 1f3c3 1f9df 1f47e"),
 ('hearts', "2764 1f9e1 1f49b 1f49a 1f499 1f49c 1f5a4 1f90d 1f494 2763 1f495 1f49e 1f525 2728 2b50 1f31f 1f4ab 1f4af 1f4a2 1f4a4 1f389 1f38a 1f381 1f382 1f37b 1f37a 2615 1f355 1f354 1f37f"),
 ('sym', "2705 274c 26a0 2753 2757 2795 2796 2714 1f197 1f192 1f195 2b06 2b07 2b05 27a1 1f504 23f8 25b6 23f9 1f514 1f515 1f507 1f4cd 1f6ab 26d4 1f4e2 1f4ac 1f4a1 1f512 1f513"),
]
# символы, которые без FE0F выглядят текстом - в строке смайлика добавляем FE0F
VS = {0x2764,0x270c,0x261d,0x270d,0x1f6e1,0x2694,0x1f5e1,0x1f579,0x1f396,0x1f5dd,0x23f1,0x1f5fa,0x1f6f0,0x2708,0x2763,0x26a0,0x2714,0x2b06,0x2b07,0x2b05,0x27a1,0x23f8,0x25b6,0x23f9,0x1f590}
RECENT = "1f44d 2764 1f602 1f525 1f44c 1f62e 1f622 1f621 1f60e 1f914 1f64f 1f44f 1f4aa 1f480 1f389 2705 274c 26a0 1f3af 1f52b 1f6e1 1f48e 1f4b0 23f1 1f60a 1f605 1f923 1f610 1f634 1f92f 1f440 1f44b".split()
TABS = ['clock', 'mood-smile', 'hand-stop', 'target-arrow', 'heart', 'circle-check']
C = 72
codes, cat = [], []
for i, (_, s) in enumerate(CATS):
    for c in s.split():
        if c not in codes: codes.append(c); cat.append(i)
cols = 16
rows = (len(codes) + cols - 1) // cols + 1   # последняя строка - значки вкладок
at = Image.new('RGBA', (cols * C, rows * C), (0, 0, 0, 0))
for i, c in enumerate(codes):
    im = Image.open(f'{noto}/2D/png/128/emoji_u{c}.png').convert('RGBA').resize((C - 4, C - 4), Image.LANCZOS)
    at.alpha_composite(im, ((i % cols) * C + 2, (i // cols) * C + 2))
tb = json.load(open(tabler))
with tempfile.TemporaryDirectory() as td:
    for k, n in enumerate(TABS):
        ic = tb['icons'][n]
        p = os.path.join(td, 't.svg'); o = os.path.join(td, 't.png')
        open(p, 'w').write(f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24">{ic["body"].replace("currentColor", "#ffffff")}</svg>')
        subprocess.run(['rsvg-convert', '-w', str(C - 8), '-h', str(C - 8), p, '-o', o], check=True)
        at.alpha_composite(Image.open(o).convert('RGBA'), (k * C + 4, (rows - 1) * C + 4))
at.save(os.path.join(root, 'src/emoji/atlas.png'), optimize=True)
def wstr(c):
    cp = int(c, 16); s = ''.join(f'\\U{cp:08X}' if cp > 0xFFFF else f'\\u{cp:04X}' for _ in [0])
    return s + ('\\uFE0F' if cp in VS else '')
with open(os.path.join(root, 'src/friends/emoji_tbl.inc'), 'w') as f:
    f.write('// создано tools/emoji_atlas.py - не править руками. Смайлики Noto (Google, Apache 2.0), атлас src/emoji/atlas.png\n')
    f.write(f'static const int EMO_CELL = {C}, EMO_ACOLS = {cols}, EMO_TABROW = {rows - 1}, EMO_NCAT = {len(CATS)};\n')
    f.write('struct EmoDef { const wchar_t* s; int cat; };\nstatic const EmoDef EMO[] = {\n')
    for i, c in enumerate(codes): f.write(f'    {{L"{wstr(c)}", {cat[i]}}},\n')
    f.write('};\nstatic const int EMO_N = (int)(sizeof(EMO) / sizeof(EMO[0]));\n')
    f.write('static const int EMO_RECENT0[] = {' + ', '.join(str(codes.index(c)) for c in RECENT) + '};  // «Часто» по умолчанию\n')
print(len(codes), 'смайликов, атлас', at.size, os.path.getsize(os.path.join(root, 'src/emoji/atlas.png')) // 1024, 'КБ')
