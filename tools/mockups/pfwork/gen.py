# Генератор холста «Профиль игрока: 20 вариантов» (Design canvas). Игроки - horr1zzon и user_N, аватарки заготовленные.
import json, os, datetime
R = '/mnt/user-data/outputs/artifacts/d12edfa9-b969-4463-93b7-5713bc6f82c5/project'
os.makedirs(R, exist_ok=True)
AV = {'me': '/_blob/966bb08c0b7206f3c906de2f8bc5a02e', 'user_1': '/_blob/b193651bcb130f8ed218ba291ba7067a',
      'user_2': '/_blob/c678df5fb9992af7e8c280d9e639474c', 'user_3': '/_blob/0fda0e1728423699fbbc98f363a276f3',
      'user_4': '/_blob/7bf73bfcaf074f927519516a7e0355e2', 'user_5': '/_blob/a3f24a78b895658ca8761d83e1abcea2',
      'user_6': '/_blob/b94ae8869ba7a6df68502234289d83af'}
BG, CARD, TX, MU, BL, GO, GR, RD = '#1a1c23', 'rgba(255,255,255,0.045)', '#e9ebf1', '#9aa0ae', '#5aa9ff', '#e8b04a', '#3ddc84', '#ff6b5e'
W, H = 1200, 780

def av(k, s, r=None):
    r = r if r is not None else s // 5
    return f'<img src="{AV[k]}" alt="" style="width: {s}px; height: {s}px; border-radius: {r}px; object-fit: cover; flex-shrink: 0">'

def card(inner, extra=''):
    return f'<div class="c" style="{extra}">{inner}</div>'

def ttl(t):
    return f'<div class="t">{t}</div>'

def stat(v, l, c=TX):
    return f'<div style="display: flex; flex-direction: column; gap: 2px"><div class="k" style="color: {c}">{v}</div><div class="s">{l}</div></div>'

STATS = [('214', 'рейдов'), ('96 ч', 'в рейдах'), ('41 ч', 'в Сперанце'), ('312 ч', 'в Arc Raiders')]

def stats(n=4, cols=4):
    return '<div style="display: grid; grid-template-columns: repeat(%d, minmax(0, 1fr)); gap: 16px">' % cols + ''.join(stat(v, l) for v, l in STATS[:n]) + '</div>'

def badges(big=False):
    s = 44 if big else 30
    items = [('Бета-тестер', GO, 'M5 17l2-9 5 4 5-4 2 9z'), ('Пчёлка', '#f2c94c', 'M12 4a5 5 0 015 5v6a5 5 0 01-10 0V9a5 5 0 015-5zM7 12h10M7 15h10'),
             ('100 рейдов', BL, 'M12 3l2.5 6 6.5.5-5 4.3 1.6 6.2L12 17l-5.6 3 1.6-6.2-5-4.3 6.5-.5z'), ('Год с нами', GR, 'M6 4h12v6a6 6 0 01-12 0zM9 20h6M12 16v4')]
    out = ''
    for t, c, d in items:
        sv = f'<svg width="{s*0.55:.0f}" height="{s*0.55:.0f}" viewBox="0 0 24 24" fill="none" stroke="{c}" stroke-width="1.8" stroke-linejoin="round" aria-hidden="true"><path d="{d}"/></svg>'
        lab = f'<div class="s" style="text-align: center">{t}</div>' if big else ''
        out += f'<div style="display: flex; flex-direction: column; align-items: center; gap: 6px"><div style="width: {s}px; height: {s}px; border-radius: 10px; background: rgba(255,255,255,0.06); border: 1px solid rgba(255,255,255,0.1); display: flex; align-items: center; justify-content: center">{sv}</div>{lab}</div>'
    return f'<div style="display: flex; gap: {16 if big else 8}px; flex-wrap: wrap">{out}</div>'

def status(t='в рейде · 14 мин', c=GR):
    return f'<div style="display: flex; align-items: center; gap: 6px; font-size: 13px; color: {c}"><span style="width: 8px; height: 8px; border-radius: 4px; background: {c}"></span>{t}</div>'

def nick(size=28):
    return f'<div style="font-size: {size}px; font-weight: 700; letter-spacing: -0.01em">horr1zzon</div>'

ABOUT = 'Играю по вечерам, чаще всего в Голубых вратах. Беру в группу всех, кто не уходит без лута.'
def about():
    return card(ttl('О себе') + f'<p style="margin: 0; font-size: 14px; line-height: 1.5; color: {TX}">{ABOUT}</p>')

def week(h=90):
    vals = [30, 55, 20, 70, 95, 100, 60]
    days = ['Пн', 'Вт', 'Ср', 'Чт', 'Пт', 'Сб', 'Вс']
    bars = ''.join(f'<div style="flex: 1; display: flex; flex-direction: column; align-items: center; gap: 6px; justify-content: flex-end; height: {h+20}px"><div style="width: 100%; height: {v*h//100}px; border-radius: 5px 5px 2px 2px; background: {BL}; opacity: {0.45+v/200:.2f}"></div><div class="s">{d}</div></div>' for v, d in zip(vals, days))
    return f'<div style="display: flex; gap: 8px; align-items: flex-end">{bars}</div>'

FR = [('user_1', 'в рейде · 14 мин', GR), ('user_2', 'в Сперанце', GR), ('user_3', 'в сети', BL), ('user_4', 'не беспокоить', RD), ('user_5', 'был 2 ч назад', MU), ('user_6', 'был вчера', MU)]
def friends(n=6, size=36):
    rows = ''.join(f'<div style="display: flex; align-items: center; gap: 10px">{av(k, size)}<div style="display: flex; flex-direction: column; gap: 2px; min-width: 0"><div style="font-size: 14px; font-weight: 600">{k}</div><div style="font-size: 12px; color: {c}">{t}</div></div></div>' for k, t, c in FR[:n])
    return f'<div style="display: flex; flex-direction: column; gap: 12px">{rows}</div>'

def friendsGrid(n=6, size=56):
    return '<div style="display: grid; grid-template-columns: repeat(3, minmax(0, 1fr)); gap: 12px">' + ''.join(f'<div style="display: flex; flex-direction: column; align-items: center; gap: 6px">{av(k, size)}<div style="font-size: 12px; font-weight: 600">{k}</div></div>' for k, _, _ in FR[:n]) + '</div>'

FEED = [('Сегодня, 21:40', 'Рейд в Голубых вратах, 32 мин, вместе с user_1 и user_2'), ('Сегодня, 20:55', 'Получен значок «100 рейдов»'),
        ('Вчера, 23:10', 'Рейд на Плотине, 18 мин, вместе с user_3'), ('Вчера, 22:30', 'Создал группу «Вечерний рейд»'), ('9 декабря', 'Добавил в друзья user_6')]
def feed(n=5):
    return '<div style="display: flex; flex-direction: column; gap: 12px">' + ''.join(f'<div style="display: flex; gap: 12px"><div style="width: 8px; height: 8px; border-radius: 4px; background: {BL}; margin-top: 6px; flex-shrink: 0"></div><div style="display: flex; flex-direction: column; gap: 2px"><div style="font-size: 14px">{t}</div><div class="s">{d}</div></div></div>' for d, t in FEED[:n]) + '</div>'

def together():
    return card(ttl('Вы играли вместе') + f'<div style="display: flex; align-items: center; gap: 10px">{av("me", 40)}{av("user_1", 40)}<div style="font-size: 14px">horr1zzon и user_1</div></div>' +
                '<div style="display: grid; grid-template-columns: repeat(3, minmax(0, 1fr)); gap: 12px">' + stat('48', 'рейдов вместе', BL) + stat('21 ч', 'в одном рейде', BL) + stat('вчера', 'последний раз', BL) + '</div>')

def steam():
    rows = [('Уровень Steam', '27'), ('Аккаунт Steam', '9 лет'), ('Страна', 'Казахстан'), ('Arc Raiders', '312 ч, 18 ч за 2 недели'), ('Блокировки VAC', 'нет'), ('Игровые блокировки', 'нет')]
    return card(ttl('Steam') + '<div style="display: flex; flex-direction: column; gap: 8px">' + ''.join(f'<div style="display: flex; justify-content: space-between; gap: 12px; font-size: 13px"><span style="color: {MU}">{a}</span><span>{b}</span></div>' for a, b in rows) + '</div>')

def links():
    def pill(t, c): return f'<div style="display: flex; align-items: center; gap: 8px; padding: 8px 12px; border-radius: 10px; background: rgba(255,255,255,0.05); font-size: 13px"><span style="width: 10px; height: 10px; border-radius: 3px; background: {c}"></span>{t}</div>'
    return card(ttl('Аккаунты') + '<div style="display: flex; gap: 8px; flex-wrap: wrap">' + pill('Steam', '#66c0f4') + pill('Discord', '#5865f2') + '</div>')

def heat():
    import random
    r = random.Random(7)
    cells = ''
    for w in range(26):
        col = ''.join(f'<div style="width: 13px; height: 13px; border-radius: 3px; background: rgba(90,169,255,{[0.06,0.25,0.5,0.85][r.choice([0,0,0,1,1,2,3])]})"></div>' for _ in range(7))
        cells += f'<div style="display: flex; flex-direction: column; gap: 3px">{col}</div>'
    return f'<div style="display: flex; gap: 3px">{cells}</div>'

COMM = [('user_2', 'Вчера', 'Лучший лидер группы, всегда считает старт ровно.'), ('user_3', '8 декабря', 'Спасибо за вынос с Плотины, без тебя бы не вышли.'), ('user_1', '5 декабря', 'Завтра в 21:00 как обычно?')]
def comments(n=3):
    return '<div style="display: flex; flex-direction: column; gap: 14px">' + ''.join(f'<div style="display: flex; gap: 10px">{av(k, 32)}<div style="display: flex; flex-direction: column; gap: 3px"><div style="font-size: 13px"><b>{k}</b> <span style="color: {MU}">· {d}</span></div><div style="font-size: 14px; line-height: 1.4">{t}</div></div></div>' for k, d, t in COMM[:n]) + '</div>'

def input_(ph):
    return f'<label style="display: flex; flex-direction: column; gap: 6px"><span class="s">{ph}</span><input type="text" style="height: 40px; border-radius: 10px; border: 1px solid rgba(255,255,255,0.12); background: rgba(0,0,0,0.25); color: {TX}; padding: 0 12px; font: inherit"></label>'

def btn(t, primary=False):
    st = f'background: {BL}; color: #0b1220; border: none' if primary else f'background: rgba(255,255,255,0.06); color: {TX}; border: 1px solid rgba(255,255,255,0.12)'
    return f'<button type="button" style="height: 40px; padding: 0 18px; border-radius: 10px; font: inherit; font-size: 14px; font-weight: 600; {st}">{t}</button>'

TAGS = [('Надёжный', 31), ('Держит старт', 24), ('Делится лутом', 17), ('Спокойный', 12)]
def tags():
    return '<div style="display: flex; gap: 8px; flex-wrap: wrap">' + ''.join(f'<div style="padding: 8px 12px; border-radius: 20px; background: rgba(61,220,132,0.1); border: 1px solid rgba(61,220,132,0.35); font-size: 13px; color: {GR}">{t} · {n}</div>' for t, n in TAGS) + '</div>'

def xp():
    return card(ttl('Уровень Lockstep') + f'<div style="display: flex; align-items: center; gap: 14px"><div style="width: 52px; height: 52px; border-radius: 26px; border: 2px solid {GO}; display: flex; align-items: center; justify-content: center; font-size: 20px; font-weight: 700; color: {GO}">12</div><div style="flex: 1; display: flex; flex-direction: column; gap: 6px"><div style="height: 8px; border-radius: 4px; background: rgba(255,255,255,0.08)"><div style="width: 64%; height: 8px; border-radius: 4px; background: {GO}"></div></div><div class="s">640 из 1000 до 13 уровня</div></div></div>')

def banner(h, extra=''):
    return f'<div style="height: {h}px; border-radius: 16px; background: radial-gradient(600px 260px at 75% 10%, #3a4563, transparent), radial-gradient(500px 300px at 10% 100%, #2b3a4f, transparent), #22252e; {extra}"></div>'

def actions():
    return f'<div style="display: flex; gap: 8px">{btn("Написать", True)}{btn("Пригласить в группу")}{btn("Ещё")}</div>'

def page(title, body, w=W, h=H, pad=28):
    h = HS.get(title, h)
    return f'''<!doctype html>
<html lang="ru">
<head>
<meta charset="utf-8">
<title>{title}</title>
<script src="./support.js"></script>
</head>
<body>
<x-dc>
<helmet>
<link rel="stylesheet" href="https://fonts.googleapis.com/css2?family=Montserrat:wght@400;500;600;700&amp;display=swap">
<style>
body{{margin:0}}
.c{{background:{CARD};border:1px solid rgba(255,255,255,0.08);border-radius:14px;padding:18px;display:flex;flex-direction:column;gap:14px;box-sizing:border-box;min-width:0}}
.t{{font-size:12px;font-weight:600;letter-spacing:0.08em;text-transform:uppercase;color:{MU}}}
.k{{font-size:22px;font-weight:700}}
.s{{font-size:12px;color:{MU}}}
a{{color:{BL}}}a:hover{{color:#8cc4ff}}
</style>
</helmet>
<div style="width: {w}px; height: {h}px; box-sizing: border-box; padding: {pad}px; overflow: hidden; font-family: Montserrat, sans-serif; color: {TX}; background: radial-gradient(700px 420px at 85% 5%, #363a49, transparent), radial-gradient(600px 460px at 5% 95%, #383c4d, transparent), {BG}; display: flex; flex-direction: column; gap: 16px">
{body}
</div>
</x-dc>
<script type="text/x-dc" data-dc-script data-props='{{"$preview":{{"width":{w},"height":{h}}}}}'>
class Component extends DCLogic {{
renderVals() {{ return {{}}; }}
}}
</script>
</body>
</html>
'''

def row(*parts, gap=16, align='stretch'):
    return f'<div style="display: flex; gap: {gap}px; align-items: {align}; min-height: 0">' + ''.join(parts) + '</div>'
def col(*parts, w=None, flex=None, gap=16):
    sz = f'width: {w}px; flex-shrink: 0;' if w else f'flex: {flex or 1}; min-width: 0;'
    return f'<div style="{sz} display: flex; flex-direction: column; gap: {gap}px; min-height: 0">' + ''.join(parts) + '</div>'

def head(avs=96, extra=''):
    return f'<div style="display: flex; align-items: center; gap: 20px; {extra}">{av("me", avs)}<div style="display: flex; flex-direction: column; gap: 8px">{row(nick(), badges(), gap=12, align="center")}{status()}</div><div style="flex: 1"></div>{actions()}</div>'

HS = json.load(open('/home/claude/pfwork/hs.json')) if os.path.exists('/home/claude/pfwork/hs.json') else {}
V = []
# 01 Классика Steam
V.append(('Классика Steam', banner(120) + f'<div style="margin-top: -76px; padding: 0 20px">{head(112)}</div>' +
    row(col(about(), card(ttl('Статистика') + stats()), card(ttl('Недавняя активность') + feed(3)), flex=2),
        col(xp(), card(ttl('Значки') + badges()), card(ttl('Друзья · 6') + friends(4)), w=330))))
# 02 Шапка с вкладками
tabs = ''.join(f'<a href="#" style="padding: 10px 16px; border-radius: 10px; font-size: 14px; font-weight: 600; text-decoration: none; {"background: rgba(90,169,255,0.15); color: " + BL if i == 0 else "color: " + MU}">{t}</a>' for i, t in enumerate(['Обзор', 'Рейды', 'Значки', 'Друзья', 'Комментарии']))
V.append(('Большая шапка и вкладки', f'<div style="height: 220px; border-radius: 18px; background: radial-gradient(700px 300px at 50% 0%, #46506e, transparent), #23262f; display: flex; flex-direction: column; align-items: center; justify-content: center; gap: 10px">{av("me", 96, 48)}{nick(30)}{status()}</div>' +
    f'<div style="display: flex; gap: 6px; justify-content: center">{tabs}</div>' + row(card(ttl('Статистика') + stats(), 'flex: 2'), card(ttl('Активность за неделю') + week(70), 'flex: 2'), card(ttl('Значки') + badges(), 'flex: 1'))))
# 03 Боковая карточка
V.append(('Боковая карточка', row(col(card(f'<div style="display: flex; flex-direction: column; align-items: center; gap: 12px">{av("me", 140, 28)}{nick(26)}{status()}{badges()}</div>' + f'<p style="margin: 0; font-size: 13px; line-height: 1.5; color: {MU}; text-align: center">{ABOUT}</p>' + btn("Написать", True) + btn("Пригласить в группу"), 'height: 724px'), w=300),
    col(row(card(stats(2, 2)), card(stats(4, 4)[0:0] + '<div style="display: grid; grid-template-columns: repeat(2, minmax(0, 1fr)); gap: 16px">' + stat('312 ч', 'в Arc Raiders') + stat('27', 'уровень Steam') + '</div>')),
        card(ttl('Активность за неделю') + week(110)), row(card(ttl('Недавнее') + feed(3), 'flex: 3'), card(ttl('Друзья') + friends(3), 'flex: 2'))))))
# 04 Дашборд статистики
big = lambda v, l, c: card(f'<div style="font-size: 40px; font-weight: 700; color: {c}">{v}</div><div class="s" style="font-size: 13px">{l}</div>', 'gap: 4px')
V.append(('Дашборд цифр', head(72) + '<div style="display: grid; grid-template-columns: repeat(4, minmax(0, 1fr)); gap: 16px">' + big('214', 'рейдов всего', TX) + big('96 ч', 'в рейдах', BL) + big('41 ч', 'в Сперанце', GR) + big('48', 'рейдов с тобой', GO) + '</div>' +
    row(card(ttl('Часы в рейдах по дням') + week(170), 'flex: 2'), col(steam(), w=340))))
# 05 Витрина значков
V.append(('Витрина значков', head(88) + card(ttl('Витрина значков') + badges(True) + '<div class="s">Выбранные значки показываются первыми. Остальные: 3 из 9 открыто.</div>') +
    row(about(), card(ttl('Статистика') + stats(4, 2)), card(ttl('Друзья · 6') + friends(4)))))
# 06 Лента активности
V.append(('Лента активности', head(80) + row(card(ttl('Лента') + feed(5) + f'<a href="#" style="font-size: 13px">Показать всё</a>', 'flex: 2'), col(card(ttl('Статистика') + stats(4, 2)), card(ttl('Значки') + badges()), w=360))))
# 07 Вместе с тобой
V.append(('Акцент на совместной игре', head(80) + row(col(together(), card(ttl('Последние совместные рейды') + feed(3)), flex=3), col(card(ttl('Его статистика') + stats(4, 2)), card(ttl('Общие друзья · 3') + friends(3)), flex=2))))
# 08 Карточка игрока
V.append(('Карточка игрока', row(card(f'<div style="height: 200px; border-radius: 12px; background: radial-gradient(300px 200px at 50% 0%, #4a5576, transparent), #20232b; display: flex; align-items: flex-end; justify-content: center; padding-bottom: 16px">{av("me", 120, 60)}</div>' + f'<div style="display: flex; flex-direction: column; align-items: center; gap: 8px">{nick(30)}{status()}{badges()}</div>' + stats(4, 2) + actions(), 'width: 380px; height: 724px; flex-shrink: 0'),
    col(about(), card(ttl('Активность') + heat()), row(steam(), links())))))
# 09 Три колонки
V.append(('Три колонки', head(72) + row(col(about(), xp(), links(), flex=1), col(card(ttl('Статистика') + stats(4, 2)), card(ttl('Неделя') + week(80)), flex=1), col(card(ttl('Друзья · 6') + friends(5)), flex=1))))
# 10 Меню слева
menu = ''.join(f'<a href="#" style="display: block; padding: 12px 14px; border-radius: 10px; font-size: 14px; font-weight: 600; text-decoration: none; {"background: rgba(90,169,255,0.15); color: " + BL if i == 0 else "color: " + TX}">{t}</a>' for i, t in enumerate(['Обзор', 'Статистика', 'Рейды', 'Значки', 'Друзья', 'Комментарии', 'Steam']))
V.append(('Разделы слева', row(col(card(f'<div style="display: flex; align-items: center; gap: 12px">{av("me", 56)}<div style="display: flex; flex-direction: column; gap: 4px">{nick(18)}{status()}</div></div>' + f'<nav style="display: flex; flex-direction: column; gap: 2px">{menu}</nav>', 'height: 724px'), w=260),
    col(card(ttl('Обзор') + stats()), row(about(), xp()), card(ttl('Недавнее') + feed(4))))))
# 11 Стена комментариев
V.append(('Стена комментариев', head(80) + row(col(card(ttl('Комментарии · 3') + input_('Написать комментарий') + comments(3)), flex=3), col(card(ttl('Статистика') + stats(4, 2)), card(ttl('Значки') + badges()), w=340))))
# 12 Отзывы тиммейтов
V.append(('Отзывы тиммейтов', head(80) + card(ttl('Как его отмечают тиммейты') + tags() + '<div class="s">Отметить можно после совместного рейда, один раз на рейд.</div>') + row(together(), card(ttl('Статистика') + stats(4, 2)), card(ttl('Друзья') + friends(3)))))
# 13 Тепловая карта
V.append(('Календарь активности', head(80) + card(ttl('Рейды за полгода') + heat() + '<div class="s">Чем ярче клетка, тем больше рейдов в этот день.</div>') + row(card(ttl('Статистика') + stats()), card(ttl('Чаще всего играет') + '<div style="font-size: 15px">пятница и суббота, 21:00 - 01:00</div>'))))
# 14 Уровень и достижения
ach = ''.join(card(f'<div style="font-size: 14px; font-weight: 600">{t}</div><div style="height: 6px; border-radius: 3px; background: rgba(255,255,255,0.08)"><div style="width: {p}%; height: 6px; border-radius: 3px; background: {GO}"></div></div><div class="s">{d}</div>', 'gap: 8px') for t, p, d in [('100 рейдов', 100, 'Получено 20.11'), ('Отряд', 60, '3 из 5 рейдов вчетвером'), ('Лидер', 40, '20 из 50 стартов отсчёта'), ('Ночной рейдер', 75, '15 из 20 рейдов после полуночи')])
V.append(('Уровень и достижения', head(80) + row(col(xp(), card(ttl('Значки') + badges(True)), w=380), col('<div style="display: grid; grid-template-columns: repeat(2, minmax(0, 1fr)); gap: 16px">' + ach + '</div>', card(ttl('Статистика') + stats())))))
# 15 Минимализм
V.append(('Минимализм', f'<div style="display: flex; flex-direction: column; align-items: center; gap: 14px; padding-top: 40px">{av("me", 128, 64)}{nick(34)}{status()}<p style="margin: 0; max-width: 520px; text-align: center; font-size: 15px; line-height: 1.55; color: {MU}">{ABOUT}</p>{actions()}</div>' +
    f'<div style="display: flex; justify-content: center; gap: 64px; padding-top: 30px">' + ''.join(stat(v, l) for v, l in STATS) + '</div>' + f'<div style="display: flex; justify-content: center; padding-top: 20px">{badges()}</div>'))
# 16 Ты и он
cmp_ = lambda l, a, b: f'<div style="display: grid; grid-template-columns: 1fr 160px 1fr; gap: 12px; align-items: center; font-size: 15px"><div style="text-align: right; font-weight: 700">{a}</div><div class="s" style="text-align: center">{l}</div><div style="font-weight: 700">{b}</div></div>'
V.append(('Сравнение: ты и он', f'<div style="display: grid; grid-template-columns: 1fr 160px 1fr; gap: 12px; align-items: center"><div style="display: flex; justify-content: flex-end; align-items: center; gap: 14px"><div style="display: flex; flex-direction: column; align-items: flex-end; gap: 6px">{nick(24)}{status()}</div>{av("me", 88)}</div><div style="text-align: center; font-size: 13px; color: {MU}">сравнение</div><div style="display: flex; align-items: center; gap: 14px">{av("user_1", 88)}<div style="display: flex; flex-direction: column; gap: 6px"><div style="font-size: 24px; font-weight: 700">user_1</div>{status("в сети", BL)}</div></div></div>' +
    card(''.join(cmp_(l, a, b) for l, a, b in [('рейдов', '214', '187'), ('в рейдах', '96 ч', '80 ч'), ('в Сперанце', '41 ч', '55 ч'), ('Arc Raiders', '312 ч', '260 ч'), ('уровень Lockstep', '12', '10')]), 'gap: 16px') + row(together(), card(ttl('Значки') + badges(True)))))
# 17 Steam и аккаунты
V.append(('Steam и аккаунты', head(80) + row(col(steam(), links(), w=420), col(card(ttl('Часы в Arc Raiders по неделям') + week(150)), card(ttl('Статистика Lockstep') + stats())))))
# 18 Последний рейд
V.append(('Последний рейд', head(80) + card(f'<div style="display: flex; gap: 20px; align-items: center"><div style="width: 220px; height: 120px; border-radius: 12px; background: radial-gradient(200px 120px at 30% 20%, #2f6db3, transparent), #1d2633; flex-shrink: 0"></div><div style="display: flex; flex-direction: column; gap: 8px"><div class="t">Последний рейд</div><div style="font-size: 22px; font-weight: 700">Голубые врата, 32 мин</div><div style="display: flex; align-items: center; gap: 8px">{av("user_1", 28)}{av("user_2", 28)}<span class="s">вместе с user_1 и user_2</span></div></div></div>') +
    row(card(ttl('Статистика') + stats()), card(ttl('Друзья') + friendsGrid(3, 48)))))
# 19 Мозаика
V.append(('Мозаика', '<div style="display: grid; grid-template-columns: repeat(4, minmax(0, 1fr)); grid-template-rows: 150px 190px 190px; gap: 16px; flex: 1">' +
    card(f'<div style="display: flex; align-items: center; gap: 16px">{av("me", 88)}<div style="display: flex; flex-direction: column; gap: 8px">{nick()}{status()}</div></div>', 'grid-column: span 2') + card(ttl('Значки') + badges()) + card(ttl('Уровень') + '<div style="font-size: 34px; font-weight: 700; color: ' + GO + '">12</div>') +
    card(ttl('Неделя') + week(80), 'grid-column: span 2') + card(ttl('Рейдов') + '<div style="font-size: 40px; font-weight: 700">214</div>') + card(ttl('Друзья') + friends(2, 32)) +
    about().replace('class="c" style="', 'class="c" style="grid-column: span 2; ') + card(ttl('Вместе') + '<div style="font-size: 40px; font-weight: 700; color: ' + BL + '">48</div><div class="s">рейдов с тобой</div>') + card(ttl('Steam') + '<div style="font-size: 15px">312 ч в Arc Raiders</div>') + '</div>'))
# 20 Развёрнуто на весь экран
WIDE = 1600
V.append(('На весь экран (1600 px)', banner(110) + f'<div style="margin-top: -70px; padding: 0 24px">{head(108)}</div>' +
    row(col(about(), card(ttl('Статистика') + stats()), card(ttl('Активность за полгода') + heat()), flex=3), col(together(), card(ttl('Комментарии') + comments(2)), flex=2), col(xp(), card(ttl('Друзья · 6') + friends(5)), w=320))))

boards, order = {}, []
x = y = rowh = 0
for i, (t, body) in enumerate(V):
    w = WIDE if i == 19 else W
    hh = HS.get(f'{i+1:02d} {t}', H)
    fn = 'Main.dc.html' if i == 0 else f'P{i+1:02d}.dc.html'
    open(f'{R}/{fn}', 'w').write(page(f'{i+1:02d} {t}', body, w=w))
    if i and i % 4 == 0: x = 0; y += rowh + 120; rowh = 0
    rowh = max(rowh, hh)
    boards[fn] = {'x': x, 'y': y, 'w': w, 'h': hh, 'title': f'{i+1:02d} · {t}'}
    order.append(fn); x += w + 80
idx = {'v': 3, 'createdOnFiles': {'v': 1, 'at': datetime.datetime.utcnow().strftime('%Y-%m-%dT%H:%M:%SZ')}, 'title': 'Lockstep: профиль игрока, 20 вариантов',
       'launch': {'view': 'canvas'}, 'pages': [], 'boards': boards, 'order': order,
       'notes': {'t': {'x': 0, 'y': -300, 'text': 'Профиль игрока: 20 вариантов', 'kind': 'title1', 'maxW': 4 * W + 3 * 80}}, 'designSystems': []}
json.dump(idx, open(f'{R}/canvas.json', 'w'), ensure_ascii=False, indent=1)
print(sorted(os.listdir(R)))
