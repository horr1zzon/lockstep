import base64,io
from PIL import Image
def b64(p,s=None):
    im=Image.open(p).convert('RGBA')
    if s: im=im.resize((s,s),Image.LANCZOS)
    b=io.BytesIO(); im.save(b,'PNG'); return 'data:image/png;base64,'+base64.b64encode(b.getvalue()).decode()
A='/home/claude/lockstep/docs/shot_avatars/'
AV={'me':b64(A+'me.png',64)}
for i in range(1,9): AV[f'user_{i}']=b64(A+f'user_{i}.png',64)
LOGO=b64('/home/claude/lockstep/src/logo_mark.png',64)
BETA=b64('/home/claude/lockstep/src/badges/beta_48.png'); BEE=b64('/home/claude/lockstep/src/badges/bee_48.png')
BETA64=b64('/home/claude/lockstep/src/badges/beta_96.png'); BEE64=b64('/home/claude/lockstep/src/badges/bee_96.png')
im=Image.open('/home/claude/lockstep/assets/banners/speranza.jpg').convert('RGB').resize((900,300)); b=io.BytesIO(); im.save(b,'JPEG',quality=78)
BN='data:image/jpeg;base64,'+base64.b64encode(b.getvalue()).decode()
I={
'set':'<circle cx="12" cy="12" r="3"/><path d="M12 2.5v3M12 18.5v3M2.5 12h3M18.5 12h3M5.3 5.3l2.1 2.1M16.6 16.6l2.1 2.1M5.3 18.7l2.1-2.1M16.6 7.4l2.1-2.1"/>',
'fr':'<circle cx="9" cy="8" r="3.2"/><path d="M3.5 19c.6-3.2 2.8-5 5.5-5s4.9 1.8 5.5 5"/><circle cx="17" cy="9" r="2.4"/><path d="M16 14.2c2.4 0 4 1.5 4.5 4"/>',
'fb':'<path d="M4 17.5V6.5A2.5 2.5 0 0 1 6.5 4h11A2.5 2.5 0 0 1 20 6.5v7a2.5 2.5 0 0 1-2.5 2.5H8z"/><path d="M8.5 9h7M8.5 12h4.5"/>',
'mv':'<path d="M12 3v18M3 12h18M12 3l-2.5 2.5M12 3l2.5 2.5M12 21l-2.5-2.5M12 21l2.5-2.5M3 12l2.5-2.5M3 12l2.5 2.5M21 12l-2.5-2.5M21 12l-2.5 2.5"/>',
'eye':'<path d="M3 12s3.2-6 9-6 9 6 9 6-3.2 6-9 6-9-6-9-6z"/><circle cx="12" cy="12" r="2.6"/><path d="M4 4l16 16"/>',
'tm':'<circle cx="12" cy="13" r="7.5"/><path d="M12 9.5V13l2.2 1.6M10 3h4"/>',
'moon':'<path d="M19.5 14.5A8 8 0 0 1 9.5 4.5a8 8 0 1 0 10 10z"/>',
'snd':'<path d="M4 9.5h3.5L12 6v12l-4.5-3.5H4z"/><path d="M15.5 9.5a3.5 3.5 0 0 1 0 5M18 7a7 7 0 0 1 0 10"/>',
'sync':'<path d="M19.5 9A8 8 0 0 0 5.2 7.5M4.5 15a8 8 0 0 0 14.3 1.5"/><path d="M19.5 4.5V9H15M4.5 19.5V15H9"/>',
'win':'<path d="M12 3.5v8"/><path d="M7.2 6.5a7.5 7.5 0 1 0 9.6 0"/>',
'x':'<path d="M6 6l12 12M18 6L6 18"/>',
'user':'<circle cx="12" cy="8" r="3.5"/><path d="M5 20c.8-4 3.6-6 7-6s6.2 2 7 6"/>',
'pal':'<path d="M12 3a9 9 0 1 0 0 18c1.2 0 1.6-1 1.1-1.9-.6-1 .1-2.1 1.2-2.1H17a4 4 0 0 0 4-4c0-5.5-4-10-9-10z"/><circle cx="7.5" cy="11" r="1"/><circle cx="10" cy="7" r="1"/><circle cx="15" cy="7.5" r="1"/>',
'kb':'<rect x="3" y="6.5" width="18" height="11" rx="2"/><path d="M7 10h.01M10.5 10h.01M14 10h.01M17 10h.01M7.5 14h9"/>',
'gen':'<path d="M4 7h10M18 7h2M4 17h4M12 17h8"/><circle cx="16" cy="7" r="2"/><circle cx="10" cy="17" r="2"/>',
'flash':'<path d="M13 3L5 13.5h6L10 21l8-10.5h-6z"/>',
'game':'<rect x="3" y="7.5" width="18" height="10" rx="4"/><path d="M8 10.5v4M6 12.5h4M15.5 11.5h.01M17.5 13.5h.01"/>',
'tray':'<rect x="4" y="5" width="16" height="14" rx="2"/><path d="M4 14h4l1.5 2h5L16 14h4"/>',
'globe':'<circle cx="12" cy="12" r="8.5"/><path d="M3.5 12h17M12 3.5c2.5 2.6 3.5 5.4 3.5 8.5s-1 5.9-3.5 8.5c-2.5-2.6-3.5-5.4-3.5-8.5s1-5.9 3.5-8.5z"/>',
'img':'<rect x="4" y="5" width="16" height="14" rx="2"/><circle cx="9" cy="10" r="1.6"/><path d="M5 17l4.5-4 3 2.5L15 13l4 4"/>',
'fold':'<path d="M3.5 7.5A2 2 0 0 1 5.5 5.5h4l2 2h7a2 2 0 0 1 2 2v8a2 2 0 0 1-2 2h-13a2 2 0 0 1-2-2z"/>',
'id':'<rect x="3.5" y="5.5" width="17" height="13" rx="2"/><circle cx="9" cy="11" r="2"/><path d="M6 16c.6-1.6 1.6-2.3 3-2.3s2.4.7 3 2.3M14.5 10h3.5M14.5 13h2.5"/>',
'up':'<path d="M12 16V5M7.5 9.5L12 5l4.5 4.5M5 19h14"/>',
'hat':'<path d="M3 9l9-4 9 4-9 4z"/><path d="M7 11v4c1.5 1.4 3 2 5 2s3.5-.6 5-2v-4"/>',
'search':'<circle cx="11" cy="11" r="6"/><path d="M20 20l-4.5-4.5"/>',
'plus':'<path d="M12 5v14M5 12h14"/>',
'chat':'<path d="M4 18V7a2.5 2.5 0 0 1 2.5-2.5h11A2.5 2.5 0 0 1 20 7v7a2.5 2.5 0 0 1-2.5 2.5H8.5z"/>',
'check':'<path d="M5 12.5l4.5 4.5L19 7.5"/>',
'crown':'<path d="M4 17.5l-1-10 5 4 4-6 4 6 5-4-1 10z"/>',
'key':'<circle cx="8" cy="14" r="4"/><path d="M11 11l8.5-8.5M16 6l2.5 2.5M14 8l2 2"/>',
'play':'<path d="M8 5.5v13l10.5-6.5z"/>',
'bell':'<path d="M6 16V11a6 6 0 1 1 12 0v5l1.5 2h-15z"/><path d="M10 20.5a2.2 2.2 0 0 0 4 0"/>',
'msg':'<path d="M4 6.5A2.5 2.5 0 0 1 6.5 4h11A2.5 2.5 0 0 1 20 6.5v8A2.5 2.5 0 0 1 17.5 17H10l-4.5 3.5V17H6.5A2.5 2.5 0 0 1 4 14.5z"/>',
'inv':'<circle cx="10" cy="8.5" r="3.5"/><path d="M3.5 19.5c.7-3.5 3.2-5.5 6.5-5.5 1.6 0 3 .4 4.1 1.2M18 13v6M15 16h6"/>',
'gift':'<rect x="4" y="9" width="16" height="11" rx="1.5"/><path d="M3 9h18v3H3zM12 9v11M12 9c-1-3-4.5-4-5-2s2.5 2 5 2c2.5 0 5.5 0 5-2s-4-1-5 2"/>',
'dots':'<circle cx="6" cy="12" r="1.2"/><circle cx="12" cy="12" r="1.2"/><circle cx="18" cy="12" r="1.2"/>',
'snow':'<path d="M12 3v18M4.2 7.5l15.6 9M4.2 16.5l15.6-9M9.5 4.5L12 7l2.5-2.5M9.5 19.5L12 17l2.5 2.5"/>',
'brush':'<path d="M3 21v-4a4 4 0 1 1 4 4h-4"/><path d="M21 3a16 16 0 0 0-12.8 10.2M21 3a16 16 0 0 1-10.2 12.8M10.6 9a9 9 0 0 1 4.4 4.4"/>',
'min':'<path d="M6 12h12"/>','max':'<rect x="6" y="6" width="12" height="12" rx="1.5"/>',
}
def ic(k,c=''): return f'<svg viewBox="0 0 24 24" class="ic {c}">{I[k]}</svg>'
def kb(s): return '<span class="kb">'+''.join(f'<i>{p}</i>' for p in s.split('+'))+'</span>'
def tile(k,t,sub='',on=False,cls=''):
    return f'<div class="tile{" on" if on else ""} {cls}">{ic(k)}<span>{t}</span>{f"<small>{sub}</small>" if sub else ""}</div>'
def seg(opts,a,cls=''):
    return f'<div class="seg {cls}">'+''.join(f'<i class="{"a" if o==a else ""}">{o}</i>' for o in opts)+'</div>'
def sld(p,val):
    return f'<div class="sl"><div class="tr"><div class="fl" style="width:{p}%"></div><div class="kn" style="left:{p}%"></div></div><b>{val}</b></div>'
def chrome(title, inner, w=880, h=None, cls=''):
    st=f'width:{w}px' + (f';height:{h}px' if h else '')
    return f'<div class="win {cls}" style="{st}"><div class="wc">{ic("min")}{ic("max")}{ic("x")}</div>{inner}</div>'
TABS=[('user','Мой аккаунт'),('pal','Внешний вид'),('kb','Управление'),('tm','Таймер'),('snd','Звуки'),('gen','Общие')]
def side(act):
    h=f'<div class="side"><div class="brand"><img src="{LOGO}"><div><b>LOCKSTEP</b><small>by horr1zzon</small></div></div><div class="ntp"><span class="dot"></span>NTP ±4 мс</div><div class="tabs">'
    for k,t in TABS: h+=f'<div class="tab{" a" if t==act else ""}">{ic(k)}<span>{t}</span></div>'
    h+=f'</div><div class="tab fbk">{ic("fb")}<span>Обратная связь</span></div><div class="ver">Lockstep v2.8.4.40</div></div>'
    return h
def foot(): return '<div class="foot"><span class="ghost">По умолчанию</span><span class="sp"></span><span class="btn">Отмена</span><span class="btn">Применить</span><span class="btn pri">Сохранить</span></div>'
def settings(act,body):
    return chrome('', f'<div class="set">{side(act)}<div class="main"><h1>{act}</h1>{body}</div>{foot()}</div>', 880, 640)
# --- pages
gen=f'''<div class="lbl">Система</div><div class="tiles c3">{tile("win","Запуск с Windows","при входе в систему",True)}{tile("img","Заставка","при запуске",True)}{tile("tray","Быстрые позиции","в меню трея",False)}</div>
<div class="row">{ic("globe")}<span class="t">Язык</span>{seg(["Русский","English","Deutsch"],"Русский")}</div>
<div class="row">{ic("id")}<span class="t">Имя и никнейм</span><span class="mut">horr1zzon</span><span class="btn sm">Изменить</span></div>
<div class="row">{ic("fold")}<span class="t">Папка с настройками и логом</span><span class="btn sm">Открыть</span></div>
<div class="lbl">Поведение</div><div class="tiles c3">{tile("flash","Вспышка","на секунде старта",True)}{tile("game","Только поверх","Arc Raiders",False)}{tile("moon","Не беспокоить","без звуков",False)}</div>
<div class="lbl">Синхронизация и помощь</div><div class="tiles c3">{tile("sync","Синхронизировать","±4 мс · 6 мин назад")}{tile("up","Проверить","v2.8.4.40 последняя")}{tile("hat","Обучение","пройти снова")}</div>'''
tim=f'''<div class="lbl">Секунда старта</div><div class="tiles c5">{"".join(f'<div class="tile big{" on" if s==":00" else ""}"><span class="num">{s}</span></div>' for s in [":00",":15",":30",":45"])}<div class="tile big cus"><span class="num">:07</span><small>своя</small></div></div>
<div class="lbl">Звуковой отсчет</div><div class="tiles c3">{tile("snd","Звуковой отсчет","3-2-1 и старт",True)}{tile("play","Проверить","проиграть отсчет")}<div class="tile vol"><span>Громкость</span>{sld(70,"70%")}</div></div>
<div class="lbl">Звук сигналов</div><div class="tiles c5 sm">{"".join(f'<div class="tile s{" on" if n=="Мягкий" else ""}"><span>{n}</span></div>' for n in ["Мягкий","Колокольчик","Маримба","Кристалл","Капля","Сканер","Трофей","Щелчок","8-бит","Импульс"])}</div>
<div class="lbl">Оверлей</div><div class="tiles c3"><div class="tile vol"><span>Размер</span>{sld(80,"100%")}</div><div class="tile vol"><span>Видимость</span>{sld(100,"100%")}</div>{tile("min","Компактный","только секунды",False)}</div>'''
snd=f'''<div class="lbl">Звуки уведомлений</div><div class="tiles c2">'''+''.join(f'<div class="tile vrow">{ic(k)}<span class="t">{t}</span>{sld(p,v)}<span class="pl">{ic("play")}</span></div>' for k,t,p,v in [("fr","Нок друга из группы",50,"100%"),("msg","Новое сообщение",50,"100%"),("inv","Приглашение в группу",65,"130%"),("up","Вышло обновление",50,"100%"),("gift","Новая награда",35,"70%"),("moon","Не беспокоить",0,"выкл")])+'</div><p class="hint">0% выключает звук. «Не беспокоить» глушит все звуки, кроме наград.</p>'
look=f'''<div class="lbl">Тема и оформление</div><div class="tiles c4">'''+''.join(f'<div class="tile th{" on" if i==0 else ""}"><div class="sw4" style="background:{c}"></div><span>{n}</span></div>' for i,(n,c) in enumerate([("Основная","linear-gradient(135deg,#101113,#0e111a 60%,#1c2440)"),("Полночь","linear-gradient(135deg,#0b1020,#16224a)"),("Изумруд","linear-gradient(135deg,#0c1512,#123b2e)"),("Закат","linear-gradient(135deg,#1a1012,#4a2030)")]))+f'''</div>
<div class="tiles c3">{tile("pal","На оверлеях","та же тема",False)}{tile("snow","Снег в окнах","новогоднее",True)}{tile("snow","Снег на оверлеях","новогоднее",True)}</div>
<div class="lbl">Элементы оверлея</div><div class="tiles c4 sm">'''+''.join(f'<div class="tile s{" on" if n=="Секунды" else ""}"><span class="cdot" style="background:{c}"></span><span>{n}</span></div>' for n,c in [("Подсказка","#e8eaef"),("Секунды","#ffffff"),("Десятые","#8a8f99"),("Секунда старта","#3ddc84"),("Фон","#111216"),("Рамка","#2b2e35"),("Полоса минуты","#3b82f6"),("Кнопка друзей","#e8eaef")])+f'''</div><div class="lbl">Цвет: Секунды</div><div class="tiles c2"><div class="tile wheel"><div class="cw"></div><div><b>#FFFFFF</b><small>прозрачность 100%</small><div class="pal">{"".join(f'<i style="background:{c}"></i>' for c in ["#fff","#3b82f6","#3ddc84","#ffc42e","#ff6b6b","#a78bfa","#2dd4bf","#f472b6"])}</div></div></div><div class="tile"><span>Готовые стили</span><div class="seg wrap">{"".join(f"<i>{n}</i>" for n in ["Стандарт","Неон","Минимал","Ретро","Контраст"])}</div><small>Код стиля: копировать, вставить, мои стили</small></div></div>'''
keys=f'''<div class="srch">{ic("search")}<span>Найти действие</span></div><div class="lbl">Оверлей</div><div class="tiles c3">'''+''.join(f'<div class="tile kt">{ic(k)}<span>{t}</span>{kb(b)}</div>' for k,t,b in [("mv","Свободное перемещение","Ctrl+Alt+L"),("eye","Скрыть / показать все","Ctrl+Alt+H"),("tm","Скрыть / показать таймер","Ctrl+Alt+T")])+'</div><div class="lbl">Таймер и обратный отсчёт</div><div class="tiles c4">'+''.join(f'<div class="tile kt">{ic(k)}<span>{t}</span>{kb(b)}</div>' for k,t,b in [("tm","Таймер / отсчёт","Ctrl+Alt+C"),("play","Старт / стоп","Ctrl+Alt+X"),("snd","Звуковой отсчет","Ctrl+Alt+B"),("sync","Сверка времени","Ctrl+Alt+S")])+'</div><div class="lbl">Друзья, группа, программа</div><div class="tiles c4">'+''.join(f'<div class="tile kt{" on" if i==1 else ""}">{ic(k)}<span>{t}</span>{kb(b)}</div>' for i,(k,t,b) in enumerate([("fr","Окно друзей","Ctrl+Alt+F"),("moon","Не беспокоить","нажмите клавиши"),("set","Настройки","Ctrl+Alt+O"),("x","Закрыть программу","Ctrl+Alt+Q")]))+'</div><p class="hint">Нажмите на плитку и затем новое сочетание. Esc - отмена, Backspace - очистить.</p>'
acc=f'''<div class="hero" style="background-image:linear-gradient(90deg,rgba(16,17,20,.95) 30%,rgba(16,17,20,.25)),url({BN})"><img class="av" src="{AV["me"]}"><div><b class="nick">horr1zzon <img src="{BETA}"></b><div class="on"><span class="dot b"></span>в сети</div></div></div>
<div class="tiles c3">{tile("user","Профиль","открыть")}{tile("brush","Оформление","баннер и значки")}{tile("id","Никнейм","horr1zzon")}</div>
<div class="lbl">Привязанные аккаунты</div><div class="tiles c3">{tile("game","Steam","user_1",True)}{tile("chat","Discord","user_1",True)}{tile("plus","Привязать","Twitch, YouTube")}</div>'''
# --- tray
TOG=[('mv','Свободное перемещение','Alt+E',0),('eye','Скрыть все оверлеи','Alt+W',1),('tm','Скрыть таймер','Alt+A',0),('fr','Скрыть друзей','Ctrl+Alt+F',0),('moon','Не беспокоить','Ctrl+Alt+D',0),('snd','Звуковой отсчет','Ctrl+Alt+B',0)]
tray=f'''<div class="tray"><div class="hd"><img src="{LOGO}"><div><b>Lockstep</b><div class="sub"><span class="dot"></span>v2.8.4.40 · точное время ±3 мс</div></div></div>
<div class="it">{ic("set")}<span class="t">Настройки</span>{kb("Ctrl+Alt+O")}</div><div class="it hv">{ic("fr")}<span class="t">Друзья</span></div><div class="it">{ic("fb")}<span class="t">Обратная связь</span></div>
<div class="lbl">Быстрые переключатели</div><div class="tiles c3">'''+''.join(tile(k,t,b,on) for k,t,b,on in TOG)+f'''</div><div class="lbl">Секунда старта</div><div class="tiles c4 sm">{"".join(f'<div class="tile s{" on" if s==":00" else ""}"><span>{s}</span></div>' for s in [":00",":15",":30",":45"])}</div>
<div class="it">{ic("sync")}<span class="t">Синхронизировать время</span>{kb("Alt+S")}</div><div class="it q">{ic("x")}<span class="t">Закрыть программу</span>{kb("Alt+Q")}</div></div>'''
# --- friends
def frow(n,st,col,av,extra=''):
    return f'<div class="frow"><img src="{AV[av]}"><div><b>{n}</b><small style="color:{col}"><span class="dot2" style="background:{col}"></span>{st}</small></div>{extra}<span class="dots">{ic("dots")}</span></div>'
friends=f'''<div class="frw"><div class="fh"><img src="{AV["me"]}"><div><b>horr1zzon <img class="bd" src="{BETA}"></b><small><span class="dot2" style="background:#3b82f6"></span>в сети</small></div></div>
<div class="fsr"><div class="srch">{ic("search")}<span>Поиск друзей</span></div><div class="tile ico">{ic("plus")}</div></div>
<div class="tiles c3 ffl">{tile("game","В игре","3",True)}{tile("fr","В сети","1")}{tile("moon","Не в сети","4")}</div>
<div class="lbl">В игре · 3</div>{frow("user_1","в рейде · 14 мин","#3ddc84","user_1",'<span class="same">в твоём рейде</span>')}{frow("user_2","в Сперанце","#3ddc84","user_2")}{frow("user_3","в рейде · 3 мин","#3ddc84","user_3")}
<div class="lbl">В сети · 1</div>{frow("user_4","в сети","#3b82f6","user_4")}<div class="lbl">Не в сети · 4</div>{frow("user_5","был(а) 2 ч назад","#6c717b","user_5")}
<div class="fb2"><div class="tiles c2">{tile("key","По коду","войти в группу")}{tile("plus","Создать группу","",True)}</div></div></div>'''
# --- group
group=f'''<div class="grw"><div class="gchat"><div class="gh"><b>Группа user_1</b><small>4 из 4 · код P1234-AB7K2</small></div>
<div class="msg"><img src="{AV["user_1"]}"><div><b>user_1</b><p>через минуту стартуем на :30</p></div></div>
<div class="msg me"><div><p>ок, я готов</p></div></div>
<div class="msg"><img src="{AV["user_2"]}"><div><b>user_2</b><p>беру Голубые врата</p></div></div>
<div class="inp"><span>Сообщение</span>{ic("chat")}</div></div>
<div class="gside"><div class="cd"><span class="num">10</span><small>обратный отсчёт</small><div class="tiles c3 sm"><div class="tile s"><span>-</span></div><div class="tile s on"><span>Старт</span></div><div class="tile s"><span>+</span></div></div></div>
<div class="lbl">Участники</div>'''+''.join(f'<div class="mem{" rd" if r else ""}"><img src="{AV[a]}"><b>{n}</b>{ic("crown","gold") if l else ""}<span class="sp"></span>{ic("check") if r else "<small>ждём</small>"}</div>' for n,a,r,l in [("user_1","user_1",1,1),("horr1zzon","me",1,0),("user_2","user_2",1,0),("user_3","user_3",0,0)])+f'''<div class="tiles c2">{tile("check","Готов","",True)}{tile("inv","Пригласить","")}{tile("bell","Проверка","готовности")}{tile("x","Покинуть","",False,"dang")}</div></div></div>'''
# --- profile
prof=f'''<div class="pfw"><div class="hero big" style="background-image:linear-gradient(90deg,rgba(16,17,20,.95) 30%,rgba(16,17,20,.2)),url({BN})"><img class="av" src="{AV["user_1"]}"><div><b class="nick">user_1 <img src="{BETA}"></b><div class="on g"><span class="dot"></span>в рейде · 14 мин</div><small class="mut">в Lockstep с 5 декабря 2026</small></div></div>
<div class="tiles c4">{tile("msg","Написать","",True)}{tile("inv","В группу","")}<div class="tile stat"><span class="num">312 ч</span><small>в игре всего</small></div><div class="tile stat"><span class="num g">48</span><small>рейдов вместе</small></div></div>
<div class="tiles c2"><div class="tile ab"><span class="lb">О себе</span><p>Играю по вечерам, чаще всего в Голубых вратах.</p></div><div class="tile ab"><span class="lb">Витрина значков</span><div class="bds"><figure><img src="{BETA64}"><figcaption>Бета-тестер</figcaption></figure><figure><img src="{BEE64}"><figcaption>Пчёлка</figcaption></figure></div></div></div>
<div class="tiles c3"><div class="tile stat"><span class="num">214</span><small>рейдов</small></div><div class="tile stat"><span class="num">96 ч</span><small>в рейдах</small></div><div class="tile stat"><span class="num">41 ч</span><small>в Сперанце</small></div></div></div>'''
# --- notifications
notes=f'''<div class="nts"><div class="nt"><img src="{AV["user_2"]}"><div><b>user_2 зовёт в группу</b><small>Группа user_2 · 3 из 4</small><div class="tiles c2 sm"><div class="tile s on"><span>Принять</span></div><div class="tile s"><span>Позже</span></div></div></div></div>
<div class="nt"><img class="bdg" src="{BEE64}"><div><b>Новая награда</b><small>Значок «Пчёлка»</small></div></div>
<div class="nt"><img src="{AV["user_3"]}"><div><b>user_3</b><small>ну что, заходим?</small></div></div></div>'''
SEC=[("Меню в трее","Переключатели плитками, вторая строка - сочетание клавиш. Включённая плитка залита синим.",tray),
("Настройки: Общие","Все «да/нет» стали плитками: включённая залита. Действия (синхронизация, проверка обновлений, обучение) - тоже плитки с подписью-состоянием.",settings("Общие",gen)),
("Настройки: Таймер","Секунда старта - крупные плитки. Звук сигналов - сетка плиток, выбранный залит. Громкость и размер - плитки с ползунком.",settings("Таймер",tim)),
("Настройки: Внешний вид","Темы - плитки с превью. Снег и «на оверлеях» - плитки. Элементы оверлея - сетка с цветной точкой.",settings("Внешний вид",look)),
("Настройки: Управление","Каждое действие - плитка с клавишами. Ждущая новое сочетание плитка залита синим.",settings("Управление",keys)),
("Настройки: Звуки","Каждый звук - строка-плитка с ползунком и кнопкой «послушать».",settings("Звуки",snd)),
("Настройки: Мой аккаунт","Шапка с баннером, ниже плитки действий и привязанных аккаунтов.",settings("Мой аккаунт",acc)),
("Друзья","Фильтр «В игре / В сети / Не в сети» плитками со счётчиком, низ окна - две плитки.",chrome('',friends,380,700)),
("Группа","Отсчёт и действия - плитки, «Готов» залит синим, «Покинуть» - красная подпись.",chrome('',group,760,520)),
("Профиль","Действия и цифры - одинаковые плитки одной сеткой.",chrome('',prof,880)),
("Уведомления","Карточки справа снизу в том же стиле, кнопки - плитки.",notes)]
body=''.join(f'<section><h2><b>{i+1:02d}</b> {t}</h2><p>{d}</p><div class="stage">{h}</div></section>' for i,(t,d,h) in enumerate(SEC))
css=open('style.css').read()
open('index.html','w').write(f'<!DOCTYPE html><html lang="ru"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>Lockstep: стиль «Плитки» во всей программе</title><style>{css}</style></head><body><h1>Стиль «Плитки» во всей программе</h1><p class="lead">Вариант 04 из меню в трее, перенесённый на все окна. Общие правила: графитовые плитки с тонкой рамкой, включённое или выбранное залито синим, сочетания клавиш - клавишами, подписи разделов мелкими заглавными. Окна уменьшены под экран.</p>{body}</body></html>')
