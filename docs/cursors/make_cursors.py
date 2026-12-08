from urllib.parse import quote
S='#111317';W='#FFFFFF'
def svg(body,vb=32): return f"<svg xmlns='http://www.w3.org/2000/svg' width='32' height='32' viewBox='0 0 {vb} {vb}'>{body}</svg>"
def two(shapes,extra='',sh=True):
    # общий контур: сначала толстая черная обводка всех частей, потом белая заливка - части сливаются
    sha=f"<g transform='translate(.8 1.4)' opacity='.28'>{''.join(s.replace('/>',f' fill=\"#000\" stroke=\"#000\" stroke-width=\"3\"/>') for s in shapes)}</g>" if sh else ''
    out=''.join(s.replace('/>',f' fill=\"{S}\" stroke=\"{S}\" stroke-width=\"2.6\" stroke-linejoin=\"round\"/>') for s in shapes)
    fill=''.join(s.replace('/>',f' fill=\"{W}\"/>') for s in shapes)
    return sha+out+fill+extra
C={}
# 1 стрелка
A="<path d='M6 3.5v20.2l4.9-4.6 3.3 7.6 3.4-1.5-3.3-7.4h6.8z'/>"
C['arrow']=(svg(f"<g transform='translate(.8 1.4)' opacity='.3'>{A.replace('/>',' fill=\"#000\"/>')}</g>"+A.replace('/>',f" fill='{S}' stroke='{W}' stroke-width='1.6' stroke-linejoin='round'/>")),6,4)
# 2 I-образный
I="M11.5 5.5h3.2c.8 0 1.3.4 1.3 1.3 0-.9.5-1.3 1.3-1.3h3.2M16 6.8v18.4M11.5 26.5h3.2c.8 0 1.3-.4 1.3-1.3 0 .9.5 1.3 1.3 1.3h3.2M13.6 16h4.8"
C['text']=(svg(f"<path d='{I}' fill='none' stroke='{W}' stroke-width='3.6' stroke-linecap='round' stroke-linejoin='round'/><path d='{I}' fill='none' stroke='{S}' stroke-width='1.5' stroke-linecap='round' stroke-linejoin='round'/>"),16,16)
# 3 указательный палец
P=["<rect x='11' y='3' width='5.2' height='16' rx='2.6'/>","<rect x='15.6' y='11.4' width='4.6' height='9' rx='2.3'/>","<rect x='19.8' y='12.6' width='4.4' height='8.6' rx='2.2'/>","<rect x='23.6' y='14' width='4' height='8' rx='2'/>",
   "<rect x='9.5' y='15.5' width='18' height='12.5' rx='5'/>","<rect x='4.2' y='15.4' width='5' height='9.5' rx='2.5' transform='rotate(-38 6.7 20)'/>"]
lines=f"<path d='M15.9 13.2v4.8M20 14.4v4.2M23.8 15.6v3.6' stroke='{S}' stroke-width='1.1' stroke-linecap='round'/>"
C['pointer']=(svg(two(P,lines)),13,3)
# 4 ладонь
O=["<rect x='9.2' y='4.5' width='4.4' height='14' rx='2.2' transform='rotate(-8 11.4 11)'/>","<rect x='13.8' y='2.8' width='4.4' height='15' rx='2.2'/>","<rect x='18.4' y='4' width='4.4' height='14' rx='2.2' transform='rotate(6 20.6 11)'/>",
   "<rect x='22.4' y='7.5' width='4' height='12' rx='2' transform='rotate(14 24.4 13.5)'/>","<rect x='8.6' y='14' width='17.8' height='14' rx='6'/>","<rect x='3.8' y='14.6' width='5' height='10.5' rx='2.5' transform='rotate(-42 6.3 19.8)'/>"]
C['grab']=(svg(two(O)),16,16)
# 8 кулачок
F=["<rect x='9' y='10.6' width='4.4' height='7.5' rx='2.2'/>","<rect x='13.3' y='9.8' width='4.4' height='8' rx='2.2'/>","<rect x='17.6' y='10.2' width='4.4' height='8' rx='2.2'/>","<rect x='21.8' y='11.4' width='4' height='7' rx='2'/>",
   "<rect x='8.4' y='14' width='18' height='13.5' rx='6'/>","<rect x='5.2' y='15.6' width='5' height='8.5' rx='2.5' transform='rotate(-30 7.7 19.8)'/>"]
C['grabbing']=(svg(two(F,f"<path d='M13.4 12.4v3.4M17.7 12v3.6M21.9 12.8v3.2' stroke='{S}' stroke-width='1.1' stroke-linecap='round'/>")),16,16)
# 5 влево-вправо, 9 вверх-вниз
EW="M3.5 16l5.8-5.6v3.4h5.4V10h2.6v3.8h5.4v-3.4l5.8 5.6-5.8 5.6v-3.4h-5.4V22h-2.6v-3.8H9.3v3.4z"
C['ew']=(svg(f"<g transform='translate(.6 1)' opacity='.25'><path d='{EW}' fill='#000'/></g><path d='{EW}' fill='{S}' stroke='{W}' stroke-width='1.4' stroke-linejoin='round'/>"),16,16)
C['ns']=(svg(f"<g transform='rotate(90 16 16)'><g transform='translate(1 -.6)' opacity='.25'><path d='{EW}' fill='#000'/></g><path d='{EW}' fill='{S}' stroke='{W}' stroke-width='1.4' stroke-linejoin='round'/></g>"),16,16)
# 10 перекрестие
X="M16 4v24M4 16h24"
C['cross']=(svg(f"<path d='{X}' stroke='{W}' stroke-width='3.4' stroke-linecap='round'/><path d='{X}' stroke='{S}' stroke-width='1.4' stroke-linecap='round'/>"),16,16)
# 11 нет разрешения: стрелка + знак
NA=f"<circle cx='22.5' cy='22.5' r='6.3' fill='{W}' stroke='{S}' stroke-width='1.2'/><circle cx='22.5' cy='22.5' r='4.6' fill='none' stroke='#E5484D' stroke-width='2'/><path d='M19.3 25.7l6.4-6.4' stroke='#E5484D' stroke-width='2'/>"
C['no']=(svg(A.replace('/>',f" fill='{S}' stroke='{W}' stroke-width='1.6' stroke-linejoin='round' transform='scale(.82)'/>")+NA),5,3)
# 7 ожидание: синее кольцо с разрывом (свое, не радужный круг)
RING=f"<circle cx='16' cy='16' r='10.5' fill='none' stroke='{W}' stroke-width='6'/><circle cx='16' cy='16' r='10.5' fill='none' stroke='#2B3442' stroke-width='3.6'/><path d='M16 5.5a10.5 10.5 0 0 1 10.5 10.5' fill='none' stroke='#4DA3FF' stroke-width='3.6' stroke-linecap='round'/>"
C['wait']=(svg(RING),16,16)
# 6 объекты загружаются: стрелка + маленькое кольцо
C['progress']=(svg(A.replace('/>',f" fill='{S}' stroke='{W}' stroke-width='1.6' stroke-linejoin='round' transform='scale(.82)'/>")+f"<g transform='translate(13 13) scale(.55)'>{RING}</g>"),5,3)
import json
json.dump({k:[v[0],v[1],v[2]] for k,v in C.items()},open('cur.json','w'))
names=[('arrow','1. Стрелка'),('text','2. I-образный'),('pointer','3. Указательный палец'),('grab','4. Ладонь'),('ew','5. Влево-вправо'),('progress','6. Объекты загружаются'),('wait','7. Ожидание'),('grabbing','8. Кулачок'),('ns','9. Вверх-вниз'),('cross','10. Перекрестие'),('no','11. Нет разрешения')]
cells=''.join(f"<div class='c'><div class='b'><img src=\"data:image/svg+xml,{quote(C[k][0])}\" width='64' height='64'><img src=\"data:image/svg+xml,{quote(C[k][0])}\" width='32' height='32'></div><span>{n}</span></div>" for k,n in names)
open('sheet.html','w').write("<html><body style='margin:0;background:#E9ECF1;font:13px Segoe UI,sans-serif;padding:16px'><div style='display:grid;grid-template-columns:repeat(4,1fr);gap:10px'>"+cells.replace("<div class='c'>","<div class='c' style='background:#fff;border-radius:12px;padding:12px;text-align:center'>").replace("<div class='b'>","<div style='display:flex;gap:16px;align-items:center;justify-content:center;height:72px'>")+"</div><div style='margin-top:12px;display:grid;grid-template-columns:repeat(11,1fr);gap:6px;background:#0D1016;padding:14px;border-radius:12px'>"+''.join(f"<img src=\"data:image/svg+xml,{quote(C[k][0])}\" width='32' height='32'>" for k,_ in names)+"</div></body></html>")
