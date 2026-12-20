# Гибридный банк теневого ридера (ocrCode2): реальные глифы из кадров игры + запасной JetBrains Mono.
# Реальные глифы извлечены из размеченных кропов кода офлайн-инструментом (tests/ocr/ocr_dump) и
# усреднены по ячейкам (мажоритарно). JBM остаётся для символов, которых ещё нет в реальных кадрах.
# Пересобрать: python3 -I tools/ocr_jbm/realbank.py  (читает real_glyphs_raw.json + текущий JBM-блок genbank).
import json, re, os
HERE=os.path.dirname(os.path.abspath(__file__))
INC=os.path.join(HERE,'..','..','src','friends','glyphbank2.inc')
W,H=20,28
# 1) JBM-эталоны: берём из существующего файла (его чистый JBM-блок генерит genbank.py)
jbm={}
for m in re.finditer(r"\{L'(.)',\s*\"([01]{560})\"\}", open(os.path.join(HERE,'jbm_base.inc') if os.path.exists(os.path.join(HERE,'jbm_base.inc')) else INC).read()):
    jbm.setdefault(m.group(1), m.group(2))  # первый (JBM) на символ
# 2) реальные образцы -> мажоритарный глиф
raw=json.load(open(os.path.join(HERE,'real_glyphs_raw.json')))
def majority(bitstrs):
    n=len(bitstrs); out=[]
    for i in range(W*H):
        s=sum(1 for b in bitstrs if b[i]=='1')
        out.append('1' if s*2>=n else '0')
    return ''.join(out)
real={ch:majority(v) for ch,v in raw.items() if v}
# 3) порядок символов 0-9 a-z
order=[chr(c) for c in range(ord('0'),ord('9')+1)]+[chr(c) for c in range(ord('a'),ord('z')+1)]
lines=[]
lines.append("// Банк эталонов теневого ридера кода (ocrCode2): ГИБРИД.")
lines.append("// Реальные глифы из кадров игры (усреднены по размеченным кропам, tools/ocr_jbm/realbank.py)")
lines.append("// + запасной JetBrains Mono для символов, которых ещё нет в реальных кадрах. НЕ править руками.")
lines.append("static const Glyph2 g_glyphs2[] = {")
cnt=0
# сначала JBM по всем символам (запас), затем реальные поверх (матчер берёт лучший скор)
for ch in order:
    if ch in jbm:
        lines.append(f'    {{L\'{ch}\', "{jbm[ch]}"}},'); cnt+=1
for ch in order:
    if ch in real:
        lines.append(f'    {{L\'{ch}\', "{real[ch]}"}},  // реальный глиф игры'); cnt+=1
lines.append("};")
lines.append(f"static const int g_glyphs2N = {cnt};")
open(INC,'w').write('\n'.join(lines)+'\n')
print(f"glyphbank2.inc пересобран: JBM {sum(1 for ch in order if ch in jbm)} + реальных {len(real)} = {cnt} эталонов")
print("реальные:", ''.join(sorted(real)))
