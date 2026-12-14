import json, datetime
LOGO="/_blob/409144815afc0ebce0a70220fcdf5943"
IC={
"move":"M5 9l-3 3 3 3M9 5l3-3 3 3M15 19l-3 3-3-3M19 9l3 3-3 3M2 12h20M12 2v20",
"eye":"M3 3l18 18M10.6 10.6a2 2 0 002.8 2.8M9.9 5.1A9.8 9.8 0 0112 5c5 0 9 4.5 10 7-.4 1-1.2 2.3-2.4 3.5M6.1 6.1C4 7.5 2.6 9.5 2 12c1 2.5 5 7 10 7 1.6 0 3.1-.5 4.4-1.2",
"timer":"M12 9v4l2 2M9 2h6M12 21a8 8 0 100-16 8 8 0 000 16z",
"plus":"M12 5v14M5 12h14","minus":"M5 12h14",
"dim":"M12 3v2M12 19v2M3 12h2M19 12h2M12 8a4 4 0 100 8 4 4 0 000-8z",
"swap":"M7 7h13l-3-3M17 17H4l3 3","play":"M7 4l12 8-12 8z",
"bell":"M6 8a6 6 0 0112 0c0 7 3 8 3 8H3s3-1 3-8M10 21h4",
"sync":"M21 12a9 9 0 01-15 6.7L3 16M3 12a9 9 0 0115-6.7L21 8M21 3v5h-5M3 21v-5h5",
"users":"M16 19v-1a4 4 0 00-4-4H6a4 4 0 00-4 4v1M9 10a3 3 0 100-6 3 3 0 000 6zM22 19v-1a4 4 0 00-3-3.9M16 4.1a3 3 0 010 5.8",
"moon":"M21 13A9 9 0 1111 3a7 7 0 0010 10z",
"gear":"M12 15a3 3 0 100-6 3 3 0 000 6zM12 2v3M12 19v3M2 12h3M19 12h3M4.9 4.9L7 7M17 17l2.1 2.1M4.9 19.1L7 17M17 7l2.1-2.1",
"power":"M12 2v10M18.4 6.6a9 9 0 11-12.8 0",
"user":"M20 21v-2a4 4 0 00-4-4H8a4 4 0 00-4 4v2M12 11a4 4 0 100-8 4 4 0 000 8z",
"brush":"M9.1 14.9L3 21M14 4l6 6-8.5 8.5a3 3 0 01-4.2-4.2z",
"keyb":"M3 6h18v12H3zM7 10h.01M11 10h.01M15 10h.01M7 14h10",
"sound":"M11 5L6 9H2v6h4l5 4zM15.5 8.5a5 5 0 010 7M19 5a10 10 0 010 14",
"search":"M11 18a7 7 0 100-14 7 7 0 000 14zM21 21l-4.3-4.3",
"reset":"M3 12a9 9 0 1015-6.7L21 8M21 3v5h-5",
"x":"M6 6l12 12M18 6L6 18","chev":"M6 9l6 6 6-6","chevr":"M9 6l6 6-6 6","msg":"M21 15a2 2 0 01-2 2H7l-4 4V5a2 2 0 012-2h14a2 2 0 012 2z"}
G=[("ОВЕРЛЕЙ",[("move","Свободное перемещение",["Ctrl","Alt","L"],"Двигать оверлей мышью и менять размер"),("eye","Скрыть / показать все",["Ctrl","Alt","H"],"Убирает таймер и друзей с экрана"),("timer","Скрыть / показать таймер",["Ctrl","Alt","T"],"Только оверлей таймера")]),
 ("РАЗМЕР И ПРОЗРАЧНОСТЬ",[("plus","Размер больше",["Ctrl","Alt","↑"],"Удержание - плавно"),("minus","Размер меньше",["Ctrl","Alt","↓"],"Удержание - плавно"),("dim","Прозрачность -",["Ctrl","Alt","←"],"Шаг 5%"),("dim","Прозрачность +",["Ctrl","Alt","→"],"Шаг 5%")]),
 ("ТАЙМЕР И ОТСЧЁТ",[("swap","Таймер / обратный отсчёт",["Ctrl","Alt","C"],"В группе переключает лидер"),("play","Старт / стоп отсчёта",["Ctrl","Alt","X"],"У всех в группе одновременно"),("bell","Звуковой отсчёт",["Ctrl","Alt","B"],"Сигналы 3-2-1"),("sync","Синхронизировать время",["Ctrl","Alt","S"],"Сверка с серверами времени")]),
 ("ДРУЗЬЯ И ГРУППА",[("users","Скрыть / показать друзей",["Ctrl","Alt","F"],"Оверлей друзей поверх игры"),("moon","Не беспокоить",["Ctrl","Alt","D"],"Без уведомлений и звуков")]),
 ("ПРОГРАММА",[("gear","Настройки программы",["Ctrl","Alt","O"],"Это окно"),("power","Закрыть программу",["Ctrl","Alt","Q"],"Значок в трее тоже исчезнет")])]
TABS=[("user","Мой аккаунт"),("brush","Внешний вид"),("keyb","Управление"),("timer","Таймер"),("sound","Звуки"),("gear","Общие")]
TH={
"dark":dict(bg="#0b0f16",side="#0e131c",card="#121925",card2="#172030",line="#222c3d",text="#e8edf5",mute="#8a95a8",acc="#4da3ff",keybg="#1b2434",keyline="#2c384d",keytext="#dfe6f1"),
"light":dict(bg="#eef2f7",side="#e4e9f1",card="#ffffff",card2="#f4f7fb",line="#d9e0ea",text="#141b26",mute="#5a6578",acc="#1d6fe0",keybg="#f2f5f9",keyline="#c9d2df",keytext="#1b2433"),
"glass":dict(bg="#070b14",side="rgba(255,255,255,0.04)",card="rgba(255,255,255,0.05)",card2="rgba(255,255,255,0.08)",line="rgba(255,255,255,0.10)",text="#eef2f8",mute="#9aa6ba",acc="#6fb6ff",keybg="rgba(255,255,255,0.08)",keyline="rgba(255,255,255,0.16)",keytext="#f1f5fb"),
"gold":dict(bg="#0a0c10",side="#0f1116",card="#13161c",card2="#191d25",line="#2a2a26",text="#efece4",mute="#9a958a",acc="#e9b949",keybg="#1c1a14",keyline="#4a4128",keytext="#f2d98c"),
"mono":dict(bg="#0a0d0b",side="#0d110e",card="#0f1511",card2="#131b16",line="#1f2a22",text="#d6e8da",mute="#7c917f",acc="#3ddc84",keybg="#0f1511",keyline="#2c4a35",keytext="#7ff0ad"),
}
def svg(name,c,s=16,w=1.8): return f'<svg width="{s}" height="{s}" viewBox="0 0 24 24" fill="none" stroke="{c}" stroke-width="{w}" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><path d="{IC[name]}"/></svg>'
def keys(ks,st,T,font):
    if st=="caps":
        return '<div style="display:flex;gap:4px">'+"".join(f'<span style="min-width:22px;height:24px;padding:0 7px;box-sizing:border-box;display:inline-flex;align-items:center;justify-content:center;border-radius:6px;background:{T["keybg"]};border:1px solid {T["keyline"]};color:{T["keytext"]};font-size:11.5px;font-weight:600">{k}</span>' for k in ks)+'</div>'
    if st=="pill":
        inner=f'<span style="opacity:.45;margin:0 5px">+</span>'.join(ks)
        return f'<span style="display:inline-flex;align-items:center;height:26px;padding:0 10px;border-radius:13px;background:{T["keybg"]};border:1px solid {T["keyline"]};color:{T["keytext"]};font-size:11.5px;font-weight:600;white-space:nowrap">{inner}</span>'
    if st=="kbd":
        return '<div style="display:flex;gap:5px">'+"".join(f'<span style="min-width:24px;height:25px;padding:0 8px;box-sizing:border-box;display:inline-flex;align-items:center;justify-content:center;border-radius:6px;background:linear-gradient(#2a3446,#1d2535);border:1px solid #3a4660;box-shadow:0 3px 0 #0a0e15;color:#eef3fa;font-size:11.5px;font-weight:700">{k}</span>' for k in ks)+'</div>'
    if st=="text":
        return f'<span style="color:{T["mute"]};font-size:12.5px;font-weight:500;white-space:nowrap;font-family:{font}">{" + ".join(ks)}</span>'
    if st=="accent":
        inner=f'<span style="opacity:.55;margin:0 4px">+</span>'.join(ks)
        return f'<span style="display:inline-flex;align-items:center;height:26px;padding:0 11px;border-radius:7px;background:{T["acc"]}22;border:1px solid {T["acc"]}66;color:{T["acc"]};font-size:12px;font-weight:700;white-space:nowrap">{inner}</span>'
    if st=="mono":
        return f'<span style="font-family:\'JetBrains Mono\',monospace;font-size:12px;color:{T["keytext"]};border:1px solid {T["keyline"]};padding:3px 8px;border-radius:4px;white-space:nowrap">[{"+".join(ks)}]</span>'
def row(a,V,T,font,h=30,hot=False,state=None,color=None,desc=False,tint=False):
    ic,name,ks,d=a
    ic_html=""
    if V.get("icons"):
        c=color or T["acc"]
        if tint: ic_html=f'<span style="width:26px;height:26px;border-radius:7px;background:{c}22;display:inline-flex;align-items:center;justify-content:center;flex:none">{svg(ic,c,15)}</span>'
        else: ic_html=f'<span style="width:18px;display:inline-flex;flex:none">{svg(ic,T["mute"] if not hot else c,16)}</span>'
    k=keys(ks,V["keys"],T,font)
    right=k
    extra=""
    if state=="conflict":
        right=f'<span style="display:inline-flex;align-items:center;height:26px;padding:0 10px;border-radius:13px;background:#ff5d5d1f;border:1px solid #ff5d5d88;color:#ff8a8a;font-size:12px;font-weight:600">Ctrl + Alt + D</span>'
        extra=f'<div style="font-size:11px;color:#ff8a8a;margin-top:2px">Занято: «Не беспокоить»</div>'
    if state=="empty":
        right=f'<span style="display:inline-flex;align-items:center;height:26px;padding:0 12px;border-radius:13px;border:1px dashed {T["keyline"]};color:{T["mute"]};font-size:12px">Не назначено</span>'
    if state=="listen":
        right=f'<span style="display:inline-flex;align-items:center;height:26px;padding:0 12px;border-radius:13px;background:{T["acc"]}26;border:1px solid {T["acc"]};color:{T["acc"]};font-size:12px;font-weight:600">Нажмите сочетание</span>'
    dot=f'<span style="width:6px;height:6px;border-radius:3px;background:{T["acc"]};flex:none" title="изменено"></span>' if state=="changed" else ""
    tools=""
    if hot and V.get("tools"):
        tools=f'<span style="display:inline-flex;gap:2px;margin-right:6px"><button aria-label="Стандартное" style="width:24px;height:24px;border:0;border-radius:6px;background:{T["card2"]};display:inline-flex;align-items:center;justify-content:center">{svg("reset",T["mute"],13)}</button><button aria-label="Очистить" style="width:24px;height:24px;border:0;border-radius:6px;background:{T["card2"]};display:inline-flex;align-items:center;justify-content:center">{svg("x",T["mute"],13)}</button></span>'
    bg=f'background:{T["card2"]};' if hot else ''
    namecol=T["text"]
    sub=f'<div style="font-size:11px;color:{T["mute"]};margin-top:2px">{d}</div>' if desc else ""
    return f'<div style="display:flex;align-items:center;gap:10px;min-height:{h}px;padding:0 10px;border-radius:8px;{bg}">{ic_html}<div style="flex:1;min-width:0"><div style="display:flex;align-items:center;gap:6px;font-size:13px;color:{namecol};line-height:1.25">{name}{dot}</div>{sub}{extra}</div>{tools}{right}</div>'
def head(t,T,color=None):
    c=color or T["acc"]
    return f'<div style="font-size:10.5px;font-weight:700;letter-spacing:.12em;color:{c};padding:0 10px 4px">{t}</div>'
GC=["#4da3ff","#b18cff","#3ddc84","#ffb020","#ff7a7a"]
def groupcard(gi,V,T,font,h,states):
    t,acts=G[gi]
    color=GC[gi] if V.get("gcolor") else None
    rows="".join(row(a,V,T,font,h,hot=(gi,i)==V.get("hot"),state=states.get((gi,i)),color=color,desc=V.get("desc"),tint=V.get("tint")) for i,a in enumerate(acts))
    bord=f'border:1px solid {T["line"]};' 
    top=f'border-top:2px solid {color};' if color else ''
    return f'<div style="background:{T["card"]};{bord}{top}border-radius:14px;padding:12px 8px 8px;display:flex;flex-direction:column;gap:2px">{head(t,T,color)}{rows}</div>'
def content(V,T,font):
    lay=V["layout"]; states=V.get("states",{}); h=V.get("rowh",32)
    pre=""
    if V.get("search"):
        pre+=f'<div style="display:flex;gap:10px;align-items:center"><label style="flex:1;display:flex;align-items:center;gap:8px;height:36px;padding:0 12px;border-radius:10px;background:{T["card"]};border:1px solid {T["line"]};color:{T["mute"]};font-size:13px">{svg("search",T["mute"],15)}<input aria-label="Поиск действия" placeholder="Найти действие" style="flex:1;border:0;background:transparent;color:{T["text"]};font:inherit;outline:none"></label>'
        if V.get("modsw"): pre+=f'<div style="display:flex;align-items:center;gap:8px;height:36px;padding:0 12px;border-radius:10px;background:{T["card"]};border:1px solid {T["line"]};font-size:12.5px;color:{T["mute"]}">Основа<span style="display:inline-flex;border-radius:7px;overflow:hidden;border:1px solid {T["line"]}"><span style="padding:4px 8px;background:{T["acc"]};color:#06101f;font-weight:700">Ctrl+Alt</span><span style="padding:4px 8px;color:{T["text"]}">Ctrl+Shift</span></span></div>'
        pre+='</div>'
    if lay in ("cards2",):
        c1="".join(groupcard(i,V,T,font,h,states) for i in (0,1))
        c2="".join(groupcard(i,V,T,font,h,states) for i in (2,3,4))
        body=f'<div style="display:grid;grid-template-columns:repeat(2, minmax(0, 1fr));gap:12px;align-items:start"><div style="display:flex;flex-direction:column;gap:12px">{c1}</div><div style="display:flex;flex-direction:column;gap:12px">{c2}</div></div>'
    elif lay=="list":
        parts=[]
        for gi,(t,acts) in enumerate(G):
            if gi: parts.append(f'<div style="height:1px;background:{T["line"]};margin:4px 10px"></div>')
            parts.append(head(t,T))
            parts+= [row(a,V,T,font,h,hot=(gi,i)==V.get("hot"),state=states.get((gi,i)),tint=V.get("tint")) for i,a in enumerate(acts)]
        body=f'<div style="background:{T["card"]};border:1px solid {T["line"]};border-radius:14px;padding:12px 8px;display:flex;flex-direction:column;gap:1px">{"".join(parts)}</div>'
    elif lay=="table":
        rws=""
        for gi,(t,acts) in enumerate(G):
            for i,a in enumerate(acts):
                rws+=f'<tr style="border-top:1px solid {T["line"]}"><td style="padding:3px 12px;font-size:13px;color:{T["text"]};height:26px">{a[1]}</td><td style="padding:3px 8px;font-size:11.5px;color:{GC[gi]}">{t.capitalize()}</td><td style="padding:3px 12px">{keys(a[2],V["keys"],T,font)}</td></tr>'
        body=f'<div style="background:{T["card"]};border:1px solid {T["line"]};border-radius:14px;overflow:hidden"><table style="width:100%;border-collapse:collapse"><thead><tr style="background:{T["card2"]}"><th style="text-align:left;padding:8px 12px;font-size:11px;color:{T["mute"]};font-weight:600">Действие</th><th style="text-align:left;padding:8px;font-size:11px;color:{T["mute"]};font-weight:600">Группа</th><th style="text-align:left;padding:8px 12px;font-size:11px;color:{T["mute"]};font-weight:600">Сочетание</th></tr></thead><tbody>{rws}</tbody></table></div>'
    elif lay=="tiles":
        tl=""
        for gi,(t,acts) in enumerate(G):
            for a in acts:
                tl+=f'<div style="background:{T["card"]};border:1px solid {T["line"]};border-radius:12px;padding:10px 12px;display:flex;flex-direction:column;gap:8px"><div style="display:flex;align-items:center;gap:8px"><span style="width:24px;height:24px;border-radius:7px;background:{GC[gi]}22;display:inline-flex;align-items:center;justify-content:center">{svg(a[0],GC[gi],14)}</span><span style="font-size:12.5px;color:{T["text"]};line-height:1.2">{a[1]}</span></div>{keys(a[2],V["keys"],T,font)}</div>'
        body=f'<div style="display:grid;grid-template-columns:repeat(3, minmax(0, 1fr));gap:8px">{tl}</div>'
    elif lay=="accordion":
        parts=""
        for gi,(t,acts) in enumerate(G):
            op=gi==V.get("open",2)
            hdr=f'<div style="display:flex;align-items:center;gap:10px;height:44px;padding:0 14px">{svg(acts[0][0],T["acc"],16)}<span style="flex:1;font-size:13.5px;font-weight:600;color:{T["text"]}">{t.capitalize()}</span><span style="font-size:12px;color:{T["mute"]}">{len(acts)} действ.</span><span style="display:inline-flex;transform:rotate({0 if op else -90}deg)">{svg("chev",T["mute"],14)}</span></div>'
            rows="".join(row(a,V,T,font,h) for a in acts) if op else ""
            inner=f'<div style="padding:0 6px 8px;display:flex;flex-direction:column;gap:2px">{rows}</div>' if op else ""
            parts+=f'<div style="background:{T["card"]};border:1px solid {T["acc"] if op else T["line"]};border-radius:12px">{hdr}{inner}</div>'
        body=f'<div style="display:flex;flex-direction:column;gap:8px">{parts}</div>'
    return pre+body
def sidebar(V,T,font,w=190):
    st=V.get("side","dots")
    if st=="rail":
        it="".join(f'<span style="width:40px;height:40px;border-radius:10px;display:flex;align-items:center;justify-content:center;{"background:"+T["acc"]+"26;" if n=="Управление" else ""}" title="{n}">{svg(i,T["acc"] if n=="Управление" else T["mute"],18)}</span>' for i,n in TABS)
        return f'<div style="width:64px;flex:none;background:{T["side"]};border-right:1px solid {T["line"]};display:flex;flex-direction:column;align-items:center;gap:6px;padding:16px 0"><img src="{LOGO}" alt="" style="width:34px;height:34px;margin-bottom:14px">{it}</div>'
    items=""
    for i,n in TABS:
        sel=n=="Управление"
        if st=="dots":
            items+=f'<div style="display:flex;align-items:center;gap:12px;height:38px;padding:0 12px;border-radius:9px;{"background:"+T["acc"]+"2a;box-shadow:inset 3px 0 0 "+T["acc"]+";" if sel else ""}font-size:13.5px;color:{T["text"] if sel else T["mute"]};font-weight:{600 if sel else 400}"><span style="width:4px;height:4px;border-radius:2px;background:{T["acc"] if sel else T["mute"]}"></span>{n}</div>'
        else:
            items+=f'<div style="display:flex;align-items:center;gap:11px;height:38px;padding:0 12px;border-radius:{19 if st=="pill" else 9}px;{"background:"+T["acc"]+("" if st=="pill" else "22")+";" if sel else ""}font-size:13.5px;color:{("#071222" if st=="pill" else T["text"]) if sel else T["mute"]};font-weight:{600 if sel else 400}">{svg(i,("#071222" if st=="pill" else T["acc"]) if sel else T["mute"],16)}{n}</div>'
    return f'<div style="width:{w}px;flex:none;box-sizing:border-box;background:{T["side"]};border-right:1px solid {T["line"]};padding:18px 12px;display:flex;flex-direction:column;gap:4px"><div style="display:flex;align-items:center;gap:10px;padding:0 6px 14px"><img src="{LOGO}" alt="" style="width:34px;height:34px"><div><div style="font-weight:800;font-size:15px;letter-spacing:.06em;color:{T["text"]}">LOCKSTEP</div><div style="font-size:11px;color:{T["mute"]}">v2.8.3</div></div></div>{items}<div style="flex:1"></div><div style="display:flex;align-items:center;gap:8px;height:34px;padding:0 12px;border-radius:9px;border:1px solid {T["line"]};font-size:12.5px;color:{T["mute"]}">{svg("msg",T["mute"],14)}Обратная связь</div></div>'
def bottom(V,T):
    st=V.get("bottom","current")
    if st=="single":
        return f'<div style="display:flex;align-items:center;gap:12px"><span style="font-size:12px;color:{T["mute"]};flex:1">Изменения применяются сразу</span><button style="height:36px;padding:0 16px;border-radius:9px;border:1px solid {T["line"]};background:transparent;color:{T["mute"]};font:inherit;font-size:13px">Вернуть как было</button><button style="height:36px;padding:0 22px;border-radius:9px;border:0;background:{T["acc"]};color:#071222;font:inherit;font-size:13px;font-weight:700">Готово</button></div>'
    if st=="solid":
        return f'<div style="display:flex;align-items:center;gap:10px"><button style="height:36px;padding:0 14px;border-radius:9px;border:0;background:transparent;color:{T["mute"]};font:inherit;font-size:13px;display:inline-flex;align-items:center;gap:6px">{svg("reset",T["mute"],14)}По умолчанию</button><div style="flex:1"></div><button style="height:36px;padding:0 16px;border-radius:9px;border:1px solid {T["line"]};background:transparent;color:{T["text"]};font:inherit;font-size:13px">Отмена</button><button style="height:36px;padding:0 16px;border-radius:9px;border:1px solid {T["line"]};background:{T["card2"]};color:{T["text"]};font:inherit;font-size:13px">Применить</button><button style="height:36px;padding:0 20px;border-radius:9px;border:0;background:{T["acc"]};color:#071222;font:inherit;font-size:13px;font-weight:700">Сохранить</button></div>'
    b=lambda t,c: f'<button style="height:36px;padding:0 18px;border-radius:6px;border:1px solid {T["line"]};background:{T["card"]};color:{T["text"]};font:inherit;font-size:13px;font-weight:600;box-shadow:inset 0 -2px 0 {c}">{t}</button>'
    return f'<div style="display:flex;align-items:center;gap:10px"><span style="font-size:13px;color:{T["mute"]};padding-left:8px">По умолчанию</span><div style="flex:1"></div>{b("Сохранить","#3ddc84")}{b("Применить","#4da3ff")}{b("Отмена","#ff5d5d")}</div>'
def topbar(V,T):
    it="".join(f'<span style="padding:8px 12px;border-radius:9px;font-size:13px;{"background:"+T["acc"]+"26;color:"+T["text"]+";font-weight:600" if n=="Управление" else "color:"+T["mute"]}">{n}</span>' for i,n in TABS)
    return f'<div style="display:flex;align-items:center;gap:6px;padding:14px 20px;border-bottom:1px solid {T["line"]};background:{T["side"]}"><img src="{LOGO}" alt="" style="width:28px;height:28px;margin-right:10px">{it}</div>'
def page(n,title,V):
    T=TH[V.get("theme","dark")]; font=V.get("font","Montserrat, sans-serif")
    bgx=""
    if V.get("theme")=="glass": bgx=";background:radial-gradient(600px 400px at 70% 10%, #1d3f7a 0%, transparent 70%),radial-gradient(500px 400px at 10% 90%, #3a1f6b 0%, transparent 70%),#070b14"
    main=f'<div style="flex:1;min-width:0;display:flex;flex-direction:column;gap:14px;padding:22px 24px 18px"><div style="display:flex;align-items:baseline;gap:12px"><h1 style="margin:0;font-size:22px;font-weight:700;color:{T["text"]}">Управление</h1><span style="font-size:12px;color:{T["mute"]}">{V.get("subtitle","Горячие клавиши работают поверх игры")}</span></div><div style="flex:1;min-height:0;display:flex;flex-direction:column;gap:12px;overflow:hidden">{content(V,T,font)}</div>{bottom(V,T)}</div>'
    if V.get("side")=="top":
        inner=f'<div style="display:flex;flex-direction:column;height:100%">{topbar(V,T)}{main}</div>'
    else:
        inner=f'<div style="display:flex;height:100%">{sidebar(V,T,font)}{main}</div>'
    html=f'''<!doctype html>
<html lang="ru">
<head>
<meta charset="utf-8">
<title>{title}</title>
<script src="./support.js"></script>
</head>
<body>
<x-dc>
<helmet>
<link rel="stylesheet" href="https://fonts.googleapis.com/css2?family=Montserrat:wght@400;500;600;700;800&amp;family=Manrope:wght@400;600;700;800&amp;family=JetBrains+Mono:wght@400;600&amp;display=swap">
<style>
body{{margin:0}}
</style>
</helmet>
<div style="width:880px;height:720px;box-sizing:border-box;overflow:hidden;font-family:{font};background:{T["bg"]}{bgx};border-radius:14px">{inner}</div>
</x-dc>
<script type="text/x-dc" data-dc-script data-props='{{"$preview":{{"width":880,"height":720}}}}'>
class Component extends DCLogic {{
renderVals() {{ return {{}}; }}
}}
</script>
</body>
</html>'''
    return html
VARS=[
 ("Карточки, капсулы и иконки", dict(layout="cards2",keys="pill",icons=True,hot=(0,1),side="icons",bottom="solid")),
 ("Карточки, клавиши как сейчас", dict(layout="cards2",keys="caps",bottom="current")),
 ("Один список, капсулы и иконки", dict(layout="list",keys="pill",icons=True,hot=(2,1),rowh=26,side="icons",bottom="solid")),
 ("Объёмные клавиши", dict(layout="cards2",keys="kbd",icons=True,side="icons",bottom="solid")),
 ("Минимализм: сочетания текстом", dict(layout="cards2",keys="text",search=True,side="dots",bottom="solid")),
 ("Иконки в цветных квадратах", dict(layout="cards2",keys="pill",icons=True,tint=True,side="icons",bottom="solid",rowh=34)),
 ("Состояния: занято, пусто, ожидание", dict(layout="cards2",keys="pill",icons=True,hot=(0,0),tools=True,states={(0,2):"conflict",(1,3):"empty",(2,2):"listen",(3,0):"changed",(2,0):"changed"},side="icons",bottom="solid",subtitle="Точка - изменено вами")),
 ("Светлая тема", dict(theme="light",layout="cards2",keys="pill",icons=True,side="icons",bottom="solid")),
 ("Стекло на фоне сияния", dict(theme="glass",layout="cards2",keys="pill",icons=True,side="icons",bottom="solid")),
 ("Таблица", dict(layout="table",keys="pill",side="icons",bottom="solid")),
 ("Узкое меню из иконок", dict(layout="cards2",keys="pill",icons=True,side="rail",bottom="solid",rowh=34)),
 ("Плитки", dict(layout="tiles",keys="pill",side="icons",bottom="solid")),
 ("Раскрывающиеся группы", dict(layout="accordion",keys="pill",icons=True,open=2,side="icons",bottom="solid",rowh=36)),
 ("Одна кнопка «Готово»", dict(layout="cards2",keys="pill",icons=True,side="icons",bottom="single")),
 ("Свой цвет у каждой группы", dict(layout="cards2",keys="pill",icons=True,gcolor=True,tint=True,side="icons",bottom="solid")),
 ("Терминал", dict(theme="mono",layout="list",keys="mono",rowh=26,font="'JetBrains Mono', monospace",side="dots",bottom="solid")),
 ("С пояснением под каждым действием", dict(layout="cards2",keys="pill",icons=True,desc=True,rowh=40,side="icons",bottom="solid")),
 ("Золото Lockstep", dict(theme="gold",layout="cards2",keys="accent",icons=True,tint=True,side="pill",bottom="solid")),
 ("Вкладки сверху", dict(layout="cards2",keys="pill",icons=True,side="top",bottom="solid",rowh=34)),
 ("Итог: всё лучшее вместе", dict(layout="cards2",keys="pill",icons=True,tint=True,hot=(0,1),tools=True,search=True,modsw=True,states={(3,1):"changed"},side="pill",bottom="solid")),
]
boards={}; order=[]
for i,(t,V) in enumerate(VARS):
    fn="Main.dc.html" if i==0 else f"V{i+1:02d}.dc.html"
    open(f"/home/claude/keysd/project/{fn}","w").write(page(i+1,t,V))
    x=(i%4)*(880+80); y=(i//4)*(720+120+40)
    boards[fn]={"x":x,"y":y,"w":880,"h":720,"title":f"{i+1:02d} · {t}"}
    order.append(fn)
c={"v":3,"createdOnFiles":{"v":1,"at":datetime.datetime.now(datetime.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")},"title":"Lockstep: вкладка «Управление», 20 вариантов","launch":{"view":"canvas"},"pages":[],"boards":boards,"order":order,"notes":{},"designSystems":[]}
json.dump(c,open("/home/claude/keysd/project/canvas.json","w"),ensure_ascii=False)
import os
print(sorted((f,os.path.getsize("/home/claude/keysd/project/"+f)) for f in os.listdir("/home/claude/keysd/project"))[:3])
