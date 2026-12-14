# Холст «Lockstep: значки, рамки и баннеры». 16 стилей значков, рамки аватара, баннеры.
import json, os, math, datetime
R = '/mnt/user-data/outputs/artifacts/29960bba-ad09-4bf2-bd4b-9dc51a335359/project'
os.makedirs(R, exist_ok=True)
AV_ME = '/_blob/53337f2bad49c82e0f4ae8d5a276dcee'
BG, TX, MU, GO = '#16181e', '#e9ebf1', '#a3a9b6', '#e8b04a'

# материалы: светлый, средний, тёмный, лицо (тёмная подложка), гравировка-тень
MAT = {
    'steel': ('#e3e6ec', '#9299a5', '#4b515c', '#23262d'),
    'bronze': ('#f6d2a6', '#b97a48', '#5c351c', '#2a1a10'),
    'silver': ('#ffffff', '#c3c9d2', '#717986', '#22262e'),
    'gold': ('#fff3c2', '#e2ae40', '#7a5410', '#2b1f08'),
    'plat': ('#f4fcff', '#a7d4ea', '#4b7a92', '#132530'),
    'obs': ('#ffe7a3', '#c99632', '#6b4a10', '#0b0c10'),  # обсидиан: золото по чёрному
    'rare': ('#d8ecff', '#5aa9ff', '#1c4f8f', '#0e1f36'),
    'epic': ('#efe2ff', '#a970ff', '#4a2a86', '#1c1233'),
}
MAT_RU = {'steel': 'сталь', 'bronze': 'бронза', 'silver': 'серебро', 'gold': 'золото', 'plat': 'платина', 'obs': 'обсидиан', 'rare': 'редкое', 'epic': 'эпическое'}
ENAMEL = {'raid': '#7d2a22', 'hours': '#1f4a86', 'streak': '#8a4a12', 'tenure': '#1d5a3c', 'bug': '#6e1f2b', 'idea': '#6b5208',
          'creator': '#4b2468', 'mod': '#155352', 'studio': '#0c0c0f', 'pair': '#2a3442', 'squad': '#2a3442', 'lead': '#2a3442'}


def laurel():
    b = ['<path d="M%.2f %.2f A7.6 7.6 0 0 1 %.2f %.2f"/>' % (12 + 7.6 * math.cos(math.radians(100)), 12 + 7.6 * math.sin(math.radians(100)),
                                                             12 + 7.6 * math.cos(math.radians(228)), 12 + 7.6 * math.sin(math.radians(228)))]
    for k in range(5):
        t = 118 + k * 26
        x, y = 12 + 7.6 * math.cos(math.radians(t)), 12 + 7.6 * math.sin(math.radians(t))
        b.append(f'<ellipse cx="{x:.2f}" cy="{y:.2f}" rx="2.7" ry="1.15" transform="rotate({t + 90 + 35:.0f} {x:.2f} {y:.2f}) translate(-1.4 0)"/>')
    g = ''.join(b)
    return g + f'<g transform="translate(24 0) scale(-1 1)">{g}</g>'


GLYPH = {
    'raid': '<path d="M12 3v11M7 9.5l5 5 5-5M5 20h14"/>',
    'hours': '<path d="M7 3h10M7 21h10M8 3c0 5 8 5 8 9s-8 4-8 9M16 3c0 5-8 5-8 9s8 4 8 9"/>',
    'streak': '<path d="M3 18h18M6.5 18a5.5 5.5 0 0111 0M12 5.5v3M5.4 9.2l2 2M18.6 9.2l-2 2"/>',
    'tenure': laurel(),
    'bug': '<path d="M12 2.5v5M12 16.5v5M2.5 12h5M16.5 12h5"/><circle cx="12" cy="12" r="6.5"/><circle cx="12" cy="12" r="1.2"/>',
    'idea': '<path d="M12 7L7 20M12 7l5 13M8.6 15.5h6.8"/><circle cx="12" cy="5.2" r="1.8"/>',
    'creator': '<rect x="3.5" y="5.5" width="17" height="13" rx="2.5"/><path d="M10.3 9.3v5.4l4.4-2.7z"/>',
    'mod': '<path d="M12 3l7 2.8v5.4c0 4.6-3 7.6-7 9.8-4-2.2-7-5.2-7-9.8V5.8z"/><path d="M9 12.2l2.2 2.2 4-4"/>',
    'studio': '<path d="M17.5 6.6a7.5 7.5 0 100 10.8"/><path d="M10 10v4M12.6 8.5v7M15.2 10.4v3.2"/>',
    'pair': '<circle cx="9" cy="12" r="5.2"/><circle cx="15" cy="12" r="5.2"/>',
    'squad': '<circle cx="12" cy="6.5" r="2.6"/><circle cx="6.5" cy="16.5" r="2.6"/><circle cx="17.5" cy="16.5" r="2.6"/><path d="M10.6 8.8l-2.7 5.4M13.4 8.8l2.7 5.4M9.1 16.5h5.8"/>',
    'lead': '<path d="M6 21V3.5M6 4.2h11l-2.6 3.6L17 11.4H6"/>',
}


def defs():
    o = ['<svg width="0" height="0" style="position: absolute" aria-hidden="true"><defs>']
    for k, (l, m, d, f) in MAT.items():
        o.append(f'<linearGradient id="g_{k}" gradientUnits="userSpaceOnUse" x1="10" y1="0" x2="90" y2="100"><stop offset="0" stop-color="{l}"/><stop offset=".45" stop-color="{m}"/><stop offset=".55" stop-color="{l}"/><stop offset="1" stop-color="{d}"/></linearGradient>')
        o.append(f'<linearGradient id="l_{k}" gradientUnits="userSpaceOnUse" x1="2" y1="0" x2="22" y2="24"><stop offset="0" stop-color="{l}"/><stop offset=".6" stop-color="{m}"/><stop offset="1" stop-color="{l}"/></linearGradient>')
        o.append(f'<radialGradient id="f_{k}" cx=".5" cy=".35" r=".75"><stop offset="0" stop-color="{d}"/><stop offset="1" stop-color="{f}"/></radialGradient>')
    o.append('</defs></svg>')
    return ''.join(o)


def star(n, ro, ri, cx=50, cy=50, rot=-90):
    p = []
    for i in range(n * 2):
        r = ro if i % 2 == 0 else ri
        a = math.radians(rot + i * 180 / n)
        p.append(f'{cx + r * math.cos(a):.1f} {cy + r * math.sin(a):.1f}')
    return 'M' + 'L'.join(p) + 'Z'


CROSS = 'M50 4L60 30L86 22L74 50L86 78L60 70L50 96L40 70L14 78L26 50L14 22L40 30Z'
SHAPES = {
    'hex': 'M50 4L90 27V73L50 96L10 73V27Z',
    'shield': 'M50 4L88 14V46C88 70 72 86 50 96C28 86 12 70 12 46V14Z',
    'round': 'M50 4a46 46 0 100 92a46 46 0 100-92Z',
    'patch': 'M26 8H74Q92 8 92 26V74Q92 92 74 92H26Q8 92 8 74V26Q8 8 26 8Z',
    'diamond': 'M50 3L97 50L50 97L3 50Z',
    'tag': 'M32 6H68Q84 6 84 22V78Q84 94 68 94H32Q16 94 16 78V22Q16 6 32 6Z',
    'star': star(8, 48, 38),
    'ring': None,
    'oct': 'M30 4H70L96 30V70L70 96H30L4 70V30Z',
    'enamel': 'M50 4a46 46 0 100 92a46 46 0 100-92Z',
    'coin': 'M50 4a46 46 0 100 92a46 46 0 100-92Z',
    'pennant': 'M18 4H82V78L50 96L18 78Z',
    'seal': star(24, 48, 43, rot=0),
    'cross': CROSS,
    'bar': 'M10 24H90Q96 24 96 30V70Q96 76 90 76H10Q4 76 4 70V30Q4 24 10 24Z',
    'gem': 'M28 6H72L96 50L72 94H28L4 50Z',
}
STYLES = [('hex', 'Гекс-медаль', 'Шестигранник, металлический кант, тёмное поле. Самый универсальный.'),
          ('shield', 'Щит', 'Геральдика. Читается как заслуга, хорош для ручных значков.'),
          ('round', 'Медаль', 'Классическая круглая медаль, у высоких ступеней металл ярче.'),
          ('patch', 'Шеврон-нашивка', 'Тактическая нашивка с прострочкой, как на снаряжении.'),
          ('diamond', 'Ромб', 'Острый силуэт, хорошо различим на 20 px.'),
          ('tag', 'Жетон', 'Армейский жетон с отверстием.'),
          ('star', 'Орден-звезда', 'Восьмиконечная звезда за диском, торжественно.'),
          ('ring', 'Кольцо', 'Минимализм: тонкое кольцо и рисунок металлом, без заливки.'),
          ('oct', 'Октагон', 'Срезанные углы и риски, интерфейс в стиле HUD.'),
          ('enamel', 'Эмаль', 'Металлический обод и цветная эмаль своя у каждого вида.'),
          ('coin', 'Монета', 'Рифлёный гурт, крупная цифра.'),
          ('pennant', 'Вымпел', 'Вертикальный вымпел с вырезом снизу.'),
          ('seal', 'Печать', 'Зубчатый край, как у сургучной печати.'),
          ('cross', 'Крест', 'Расширяющиеся лучи и диск в центре, орденский.'),
          ('bar', 'Орденская планка', 'Горизонтальная планка: рисунок слева, цифра справа.'),
          ('gem', 'Грань', 'Огранённый шестиугольник с гранями, как кристалл.')]


def scaled(d, k=0.84):
    c = 50 * (1 - k)
    return f'<path d="{d}" transform="translate({c:.1f} {c:.1f}) scale({k})"'


def badge(style, kind, mat, num='', size=84):
    l, m, dk, f = MAT[mat]
    o = []
    face = f'url(#f_{mat})'
    if style == 'enamel':
        face = ENAMEL[kind]
    gx, gy, gs = 50, 43 if num else 50, 46 if num else 54
    if style in ('diamond', 'cross'):
        gs = 34 if num else 40; gy = 44 if num else 50
    if style == 'star':
        gs = 38 if num else 44
    if style == 'bar':
        gx, gy, gs = (30, 50, 38) if num else (50, 50, 44)
    sh = SHAPES[style]
    if style == 'ring':
        o.append(f'<circle cx="50" cy="50" r="44" fill="{f}" fill-opacity=".55" stroke="url(#g_{mat})" stroke-width="3"/>')
        o.append(f'<circle cx="50" cy="50" r="37" fill="none" stroke="{m}" stroke-opacity=".35" stroke-width="1"/>')
    else:
        o.append(f'<path d="{sh}" fill="url(#g_{mat})"/>')
        if style == 'star':
            o.append(f'<circle cx="50" cy="50" r="34" fill="url(#g_{mat})"/><circle cx="50" cy="50" r="30" fill="{face}"/>')
        elif style == 'cross':
            o.append(f'<path d="{sh}" fill="{dk}" transform="translate(9 9) scale(.82)"/><circle cx="50" cy="50" r="28" fill="url(#g_{mat})"/><circle cx="50" cy="50" r="24.5" fill="{face}"/>')
        elif style == 'seal':
            o.append(f'<circle cx="50" cy="50" r="38" fill="{face}"/><circle cx="50" cy="50" r="34" fill="none" stroke="{m}" stroke-opacity=".5" stroke-width="1"/>')
        elif style == 'coin':
            o.append(f'<circle cx="50" cy="50" r="40" fill="{face}"/>')
            for i in range(36):
                a = math.radians(i * 10)
                o.append(f'<path d="M{50 + 42 * math.cos(a):.1f} {50 + 42 * math.sin(a):.1f}L{50 + 45.5 * math.cos(a):.1f} {50 + 45.5 * math.sin(a):.1f}" stroke="{dk}" stroke-width="1.4"/>')
        elif style == 'enamel':
            o.append(f'<circle cx="50" cy="50" r="38" fill="{face}"/><circle cx="50" cy="50" r="38" fill="url(#f_{mat})" fill-opacity=".25"/>')
        elif style == 'bar':
            o.append(f'<path d="M12 30H88Q90 30 90 32V68Q90 70 88 70H12Q10 70 10 68V32Q10 30 12 30Z" fill="{face}"/>')
            o.append(f'<path d="M52 30V70" stroke="{m}" stroke-opacity=".5"/>' if num else '')
        elif style == 'gem':
            o.append(scaled(sh, 0.86) + f' fill="{face}"/>')
            o.append(f'<path d="M28 6L36 22M72 6L64 22M96 50H86M72 94L64 78M28 94L36 78M4 50H14" stroke="{l}" stroke-opacity=".55" stroke-width="1.2"/>')
        else:
            o.append(scaled(sh) + f' fill="{face}"/>')
        if style == 'patch':
            o.append(scaled(sh, 0.92) + f' fill="none" stroke="{l}" stroke-opacity=".6" stroke-width="1.4" stroke-dasharray="3 3"/>')
        if style == 'oct':
            o.append(f'<path d="M50 9V15M50 85V91M9 50H15M85 50H91" stroke="{l}" stroke-width="2"/>')
        if style == 'tag':
            o.append(f'<circle cx="50" cy="15" r="4.2" fill="{BG}" stroke="{dk}" stroke-width="1.5"/>')
            gy += 4
        if style == 'pennant':
            gy -= 4
    k = gs / 24
    gl = GLYPH[kind]
    tr = f'translate({gx - 12 * k:.2f} {gy - 12 * k:.2f}) scale({k:.3f})'
    attrs = 'fill="none" stroke-linecap="round" stroke-linejoin="round"'
    o.append(f'<g transform="{tr}" {attrs} stroke="#000" stroke-opacity=".55" stroke-width="2.4"><g transform="translate(0 .45)">{gl}</g></g>')
    o.append(f'<g transform="{tr}" {attrs} stroke="url(#l_{mat})" stroke-width="1.9">{gl}</g>')
    if num:
        if style == 'bar':
            o.append(f'<text x="71" y="56.5" text-anchor="middle" font-family="Montserrat, sans-serif" font-weight="700" font-size="{17 if len(num) < 4 else 14 if len(num) < 5 else 12}" fill="{l}">{num}</text>')
        else:
            fs = 13 if len(num) < 4 else 11.5 if len(num) < 5 else 10
            w = len(num) * fs * 0.66 + 10
            y = {'diamond': 64, 'cross': 66, 'star': 70, 'pennant': 70, 'tag': 79}.get(style, 76)
            o.append(f'<rect x="{50 - w / 2:.1f}" y="{y - 9:.1f}" width="{w:.1f}" height="15" rx="4" fill="#000" fill-opacity=".45" stroke="{m}" stroke-opacity=".5" stroke-width=".8"/>')
            o.append(f'<text x="50" y="{y + 2.6:.1f}" text-anchor="middle" font-family="Montserrat, sans-serif" font-weight="700" font-size="{fs}" fill="{l}">{num}</text>')
    return f'<svg width="{size}" height="{size}" viewBox="0 0 100 100" aria-hidden="true">{"".join(o)}</svg>'


# семейства: (заголовок, вид, [(цифра на значке, подпись, материал)])
RAIDS = [('1', 'Первый рейд', 'steel'), ('10', '10 рейдов', 'steel'), ('50', '50 рейдов', 'bronze'), ('100', '100 рейдов', 'bronze'),
         ('300', '300 рейдов', 'silver'), ('500', '500 рейдов', 'silver'), ('1000', '1000 рейдов', 'gold'), ('2000', '2000 рейдов', 'gold'),
         ('5000', '5000 рейдов', 'plat'), ('10K', '10 000 рейдов', 'obs')]
HOURS = [('10', '10 часов', 'steel'), ('50', '50 часов', 'bronze'), ('100', '100 часов', 'bronze'), ('250', '250 часов', 'silver'),
         ('500', '500 часов', 'gold'), ('750', '750 часов', 'gold'), ('1000', '1000 часов', 'plat'), ('2000', '2000 часов', 'obs')]
STREAK = [('3', '3 дня подряд', 'steel'), ('7', 'Неделя подряд', 'bronze'), ('14', '14 дней', 'silver'), ('30', 'Месяц подряд', 'silver'),
          ('60', '60 дней', 'gold'), ('100', '100 дней', 'plat'), ('365', 'Год подряд', 'obs')]
TENURE = [('1м', 'Месяц', 'steel'), ('3м', '3 месяца', 'bronze'), ('6м', 'Полгода', 'silver'), ('1г', 'Год', 'gold'),
          ('2г', '2 года', 'gold'), ('3г', '3 года', 'plat'), ('5л', '5 лет', 'obs')]
TIERS5 = [('I', 'Бронза', 'bronze'), ('II', 'Серебро', 'silver'), ('III', 'Золото', 'gold'), ('IV', 'Платина', 'plat'), ('V', 'Обсидиан', 'obs')]
SPECIAL = [('creator', 'Создатель контента', 'rare'), ('mod', 'Модератор', 'plat'), ('studio', 'Cadenta Studio', 'obs')]
ACH = [('pair', '', 'Не один', 'steel', 'обычное'), ('pair', '10', 'Пара', 'steel', 'обычное'), ('pair', '50', 'Напарники', 'rare', 'редкое'),
       ('pair', '200', 'Неразлучные', 'epic', 'эпическое'), ('squad', '', 'Отряд', 'steel', 'обычное'), ('squad', '10', 'Отряд: 10', 'rare', 'редкое'),
       ('squad', '50', 'Отряд: 50', 'epic', 'эпическое'), ('squad', '200', 'Отряд: 200', 'gold', 'легендарное'),
       ('lead', '', 'Старт лидера', 'steel', 'обычное'), ('lead', '10', 'Лидер: 10', 'rare', 'редкое'), ('lead', '50', 'Лидер: 50', 'epic', 'эпическое')]


def cell(svg, t, sub=''):
    s = f'<div style="font-size: 11px; color: {MU}">{sub}</div>' if sub else ''
    return f'<div style="display: flex; flex-direction: column; align-items: center; gap: 6px; width: 100px; text-align: center">{svg}<div style="font-size: 12px; font-weight: 600; line-height: 1.25">{t}</div>{s}</div>'


def sect(title, cells, note=''):
    n = f'<span style="font-size: 12px; font-weight: 500; color: {MU}; letter-spacing: 0; text-transform: none">{note}</span>' if note else ''
    return (f'<div style="display: flex; flex-direction: column; gap: 12px"><div style="display: flex; gap: 12px; align-items: baseline; font-size: 12px; font-weight: 700; letter-spacing: .08em; text-transform: uppercase; color: {GO}">{title}{n}</div>'
            f'<div style="display: flex; flex-wrap: wrap; gap: 14px 10px">{"".join(cells)}</div></div>')


def page(title, body, w, h, extra_style=''):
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
a{{color:#8cc4ff}}a:hover{{color:#b5d8ff}}
{extra_style}
</style>
</helmet>
<div style="width: {w}px; min-height: {h}px; box-sizing: border-box; padding: 36px 40px; display: flex; flex-direction: column; gap: 26px; font-family: Montserrat, sans-serif; color: {TX}; background: radial-gradient(800px 500px at 90% 0%, #2c3040, transparent), radial-gradient(700px 500px at 0% 100%, #2a2d3b, transparent), {BG}">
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


def head(t, sub):
    return f'<div style="display: flex; flex-direction: column; gap: 8px"><h1 style="margin: 0; font-size: 30px; font-weight: 700">{t}</h1><p style="margin: 0; font-size: 14px; color: {MU}; max-width: 980px; line-height: 1.5">{sub}</p></div>'


def style_board(i, st, name, desc):
    sm = lambda k, m, n: f'<div style="display: flex; gap: 8px; align-items: center">{badge(st, k, m, n, 32)}{badge(st, k, m, n, 20)}</div>'
    body = defs() + head(f'{i + 1:02d}. {name}', desc) + \
        sect('Рейды', [cell(badge(st, 'raid', m, n), t) for n, t, m in RAIDS], 'рейд засчитан от 10 минут') + \
        sect('Часы в рейдах', [cell(badge(st, 'hours', m, n), t) for n, t, m in HOURS]) + \
        sect('Дни подряд', [cell(badge(st, 'streak', m, n), t) for n, t, m in STREAK], 'хотя бы один засчитанный рейд в день') + \
        sect('Заслуга лет', [cell(badge(st, 'tenure', m, n), t) for n, t, m in TENURE], 'со дня регистрации') + \
        '<div style="display: flex; gap: 48px; flex-wrap: wrap">' + \
        sect('Охотник за ошибками', [cell(badge(st, 'bug', m, n), t) for n, t, m in TIERS5]) + \
        sect('Автор идеи', [cell(badge(st, 'idea', m, n), t) for n, t, m in TIERS5]) + '</div>' + \
        sect('Выдаются вручную', [cell(badge(st, k, m), t) for k, t, m in SPECIAL]) + \
        sect('Достижения', [cell(badge(st, k, m, n), t, r) for k, n, t, m, r in ACH]) + \
        sect('Размер в программе: 32 и 20 px', [sm('raid', 'gold', '1000'), sm('hours', 'silver', '250'), sm('bug', 'plat', 'IV'), sm('studio', 'obs', ''), sm('pair', 'epic', '200')])
    return page(f'{i + 1:02d} {name}', body, 1360, 1500)


# ---------- главная: правила ----------
def rule(t, d):
    return f'<div style="display: flex; flex-direction: column; gap: 6px; padding: 16px 18px; border-radius: 14px; background: rgba(255,255,255,0.045); border: 1px solid rgba(255,255,255,0.08)"><div style="font-size: 15px; font-weight: 700">{t}</div><div style="font-size: 13px; color: {MU}; line-height: 1.5">{d}</div></div>'


def grid(items, cols):
    return f'<div style="display: grid; grid-template-columns: repeat({cols}, minmax(0, 1fr)); gap: 14px">{"".join(items)}</div>'


MAIN = head('Lockstep: значки, рамки и баннеры', 'Всё считает и выдаёт сервер. Ниже правила и пороги, дальше 16 стилей значков (в каждом все виды целиком, чтобы выбрать один стиль на всю систему), 16 рамок аватара и 16 баннеров. Рамки и баннеры с пометкой «За достижение» купить нельзя, остальные для магазина.') + \
    '<div style="font-size: 12px; font-weight: 700; letter-spacing: .08em; text-transform: uppercase; color: #e8b04a">Что засчитывается</div>' + grid([
        rule('Рейд', 'Программа видела код лобби, игра запущена, рейд длился не меньше 10 минут. В профиле в «Рейды» идут только такие.'),
        rule('Рейд вместе', 'Два аккаунта в одном рейде (одинаковый хеш кода) не меньше 10 минут подряд.'),
        rule('Старт лидера', 'После отсчёта лидера он и ещё минимум двое из группы за 3 минуты оказались в одном рейде и провели там вместе не меньше 10 минут.'),
        rule('День серии', 'Хотя бы один засчитанный рейд за календарный день по часовому поясу аккаунта. Пропуск дня обнуляет серию, лучший результат сохраняется.'),
        rule('Баллы за ошибки', 'Обращение с категорией «Ошибка» помечено «Решено» после взятия в работу: 1 балл, критическая ошибка: 3 балла (выбор в админке). Баллы игрок не видит.'),
        rule('Баллы за идеи', 'Обращение с категорией «Идея» вошло в программу: 1 балл, крупная функция: 3 балла. Повтор чужой идеи баллов не даёт.'),
    ], 3) + \
    '<div style="font-size: 12px; font-weight: 700; letter-spacing: .08em; text-transform: uppercase; color: #e8b04a">Пороги</div>' + grid([
        rule('Рейды, 10 ступеней', '1, 10, 50, 100, 300, 500, 1000, 2000, 5000, 10 000. Твой вариант 1, 100, 300 оставляет пустой разрыв на старте: 10 и 50 дают первые значки в первую неделю.'),
        rule('Часы в рейдах, 8 ступеней', '10, 50, 100, 250, 500, 750, 1000, 2000. Шаг по 100 часов давал 11 почти одинаковых значков.'),
        rule('Дни подряд, 7 ступеней', '3, 7, 14, 30, 60, 100, 365.'),
        rule('Заслуга лет, 7 ступеней', '1 месяц, 3 месяца, полгода, год, 2 года, 3 года, 5 лет.'),
        rule('Ошибки и идеи, 5 уровней', 'Ошибки: бронза 1, серебро 5, золото 15, платина 40, обсидиан 100 баллов. Идеи: 1, 3, 8, 20, 50 баллов.'),
        rule('Достижения вместе', 'Не один: первый рейд вместе. Пара 10, Напарники 50, Неразлучные 200 рейдов с одним другом. Отряд (3+ из группы): 1, 10, 50, 200. Старт лидера: 1, 10, 50.'),
    ], 3) + \
    '<div style="font-size: 12px; font-weight: 700; letter-spacing: .08em; text-transform: uppercase; color: #e8b04a">Материалы ступеней</div>' + defs() + \
    '<div style="display: flex; gap: 18px; flex-wrap: wrap">' + ''.join(cell(badge('hex', 'raid', m), MAT_RU[m]) for m in MAT) + '</div>' + \
    rule('Вручную, через админку', 'Создатель контента (стример или автор видео о Lockstep), Модератор (помогает в сообществе), Cadenta Studio (команда разработки).')

# ---------- рамки ----------
FR_CSS = '''@keyframes spin{to{transform:rotate(360deg)}}
@keyframes pulse{0%,100%{box-shadow:0 0 0 2px rgba(90,169,255,.9),0 0 10px 2px rgba(90,169,255,.35)}50%{box-shadow:0 0 0 2px rgba(90,169,255,1),0 0 26px 8px rgba(90,169,255,.55)}}
@keyframes hue{to{filter:hue-rotate(360deg)}}
@keyframes drift{0%{background-position:0% 50%}100%{background-position:200% 50%}}
@keyframes twinkle{0%,100%{opacity:.25}50%{opacity:1}}
@keyframes scan{0%{transform:translateY(-100%)}100%{transform:translateY(100%)}}'''


def av(s=112):
    return f'<img src="{AV_ME}" alt="" style="position: absolute; left: {(140 - s) / 2}px; top: {(140 - s) / 2}px; width: {s}px; height: {s}px; border-radius: 50%; object-fit: cover">'


def ringsvg(inner):
    return f'<svg width="140" height="140" viewBox="0 0 140 140" style="position: absolute; left: 0; top: 0" aria-hidden="true">{inner}</svg>'


def tick_ring(n, r1, r2, col, w=2, skip=None):
    o = ''
    for i in range(n):
        if skip and skip(i): continue
        a = math.radians(i * 360 / n - 90)
        o += f'<path d="M{70 + r1 * math.cos(a):.1f} {70 + r1 * math.sin(a):.1f}L{70 + r2 * math.cos(a):.1f} {70 + r2 * math.sin(a):.1f}" stroke="{col}" stroke-width="{w}" stroke-linecap="round"/>'
    return o


def laurel_ring(col):
    o = ''
    for side in (-1, 1):
        for k in range(9):
            a = math.radians(90 + side * (25 + k * 15))
            x, y = 70 + 63 * math.cos(a), 70 + 63 * math.sin(a)
            o += f'<ellipse cx="{x:.1f}" cy="{y:.1f}" rx="6" ry="2.4" fill="{col}" transform="rotate({math.degrees(a) + 90 + side * 30:.0f} {x:.1f} {y:.1f})"/>'
    return o


FRAMES = [
    ('Сталь', 'За достижение: 100 рейдов', ringsvg('<circle cx="70" cy="70" r="62" fill="none" stroke="url(#g_steel)" stroke-width="5" transform="scale(1.4) translate(-20 -20)"/>'.replace(' transform="scale(1.4) translate(-20 -20)"', '').replace('url(#g_steel)', '#a9b0bb')), ''),
    ('Бронзовые насечки', 'За достижение: 7 дней подряд', ringsvg('<circle cx="70" cy="70" r="60" fill="none" stroke="#b97a48" stroke-width="3"/>' + tick_ring(36, 63, 68, '#e0a878', 2)), ''),
    ('Серебряный венок', 'За достижение: год в Lockstep', ringsvg('<circle cx="70" cy="70" r="58" fill="none" stroke="#c3c9d2" stroke-width="2.5"/>' + laurel_ring('#dfe3e9')), ''),
    ('Золотой гекс', 'За достижение: 1000 рейдов', ringsvg('<path d="M70 4L127 37V103L70 136L13 103V37Z" fill="none" stroke="#e2ae40" stroke-width="5" stroke-linejoin="round"/><path d="M70 12L120 41V99L70 128L20 99V41Z" fill="none" stroke="#7a5410" stroke-width="1.5"/>'), 'hex'),
    ('Ветеран', 'За достижение: 2000 часов', ringsvg('<circle cx="70" cy="70" r="61" fill="none" stroke="#e2ae40" stroke-width="4"/>' + ''.join(f'<path d="{star(5, 6, 2.6, cx, 128)}" fill="#fff3c2"/>' for cx in (56, 70, 84))), ''),
    ('Отряд', 'За достижение: Отряд 50', ringsvg('<circle cx="70" cy="70" r="61" fill="none" stroke="#5aa9ff" stroke-width="3"/>' + ''.join(f'<path d="M{58} {118 + j * 6}L70 {124 + j * 6}L82 {118 + j * 6}" fill="none" stroke="#d8ecff" stroke-width="2.6" stroke-linecap="round" stroke-linejoin="round"/>' for j in range(3))), ''),
    ('Охотник', 'За достижение: Охотник за ошибками III', ringsvg('<circle cx="70" cy="70" r="60" fill="none" stroke="#b03a48" stroke-width="2.5"/>' + tick_ring(4, 54, 70, '#ff7a86', 3) + tick_ring(72, 62, 65, '#b03a48', 1, lambda i: i % 6)), ''),
    ('Чертёж', 'За достижение: Автор идеи III', ringsvg('<circle cx="70" cy="70" r="61" fill="none" stroke="#e2ae40" stroke-width="1.5" stroke-dasharray="4 3"/><circle cx="70" cy="70" r="66" fill="none" stroke="#e2ae40" stroke-width="1"/>' + tick_ring(8, 58, 68, '#fff3c2', 2)), ''),
    ('Аврора', 'с анимацией', '<div style="position: absolute; inset: 6px; border-radius: 50%; background: conic-gradient(#3ddc84, #5aa9ff, #a970ff, #ff6bb5, #3ddc84); animation: spin 6s linear infinite"></div><div style="position: absolute; inset: 11px; border-radius: 50%; background: #16181e"></div>', ''),
    ('Пульс', 'с анимацией', '<div style="position: absolute; inset: 12px; border-radius: 50%; animation: pulse 2.4s ease-in-out infinite"></div>', ''),
    ('Сканер', 'с анимацией', '<div style="position: absolute; inset: 6px; border-radius: 50%; border: 2px solid rgba(61,220,132,.25)"></div><div style="position: absolute; inset: 6px; border-radius: 50%; background: conic-gradient(rgba(61,220,132,0) 0deg, rgba(61,220,132,0) 250deg, #3ddc84 360deg); animation: spin 2.2s linear infinite"></div><div style="position: absolute; inset: 11px; border-radius: 50%; background: #16181e"></div>', ''),
    ('Орбита', 'с анимацией', '<div style="position: absolute; inset: 4px; border-radius: 50%; border: 1px solid rgba(232,176,74,.35); animation: spin 5s linear infinite"><div style="position: absolute; left: 62px; top: -4px; width: 8px; height: 8px; border-radius: 50%; background: #ffe7a3; box-shadow: 0 0 10px #e8b04a"></div><div style="position: absolute; left: 62px; bottom: -4px; width: 5px; height: 5px; border-radius: 50%; background: #e8b04a"></div></div>', ''),
    ('Двойной неон', 'с анимацией', '<div style="position: absolute; inset: 6px; border-radius: 50%; background: conic-gradient(#ff3d6e 0 25%, transparent 25% 50%, #3dd9ff 50% 75%, transparent 75%); animation: spin 3s linear infinite; filter: drop-shadow(0 0 6px rgba(255,61,110,.6))"></div><div style="position: absolute; inset: 10px; border-radius: 50%; background: #16181e"></div>', ''),
    ('Карбон', 'без анимации', '<div style="position: absolute; inset: 5px; border-radius: 50%; background: repeating-linear-gradient(45deg, #2b2e36 0 3px, #1c1e24 3px 6px), #222; box-shadow: inset 0 0 0 1px rgba(255,255,255,.18)"></div><div style="position: absolute; inset: 13px; border-radius: 50%; background: #16181e"></div>', ''),
    ('Голограмма', 'с анимацией', '<div style="position: absolute; inset: 6px; border-radius: 50%; background: linear-gradient(135deg, #b8fff4, #a9b8ff, #ffb8e9, #fff2a8, #b8fff4); animation: hue 5s linear infinite"></div><div style="position: absolute; inset: 11px; border-radius: 50%; background: #16181e"></div>', ''),
    ('Обсидиан', 'с анимацией', '<div style="position: absolute; inset: 4px; border-radius: 50%; background: #0b0c10; box-shadow: inset 0 0 0 1px rgba(255,231,163,.25)"></div><div style="position: absolute; inset: 4px; border-radius: 50%; background: conic-gradient(transparent 0 70%, #c99632 85%, #ffe7a3 92%, transparent 100%); animation: spin 4s linear infinite"></div><div style="position: absolute; inset: 11px; border-radius: 50%; background: #16181e"></div>', ''),
]


def frame_cell(i, n, sub, inner, shape):
    img = av(100 if shape == 'hex' else 112)
    if shape == 'hex':
        img = img.replace('border-radius: 50%', 'clip-path: polygon(50% 0, 100% 25%, 100% 75%, 50% 100%, 0 75%, 0 25%); border-radius: 0')
    order = (img + inner) if i < 8 and not inner.startswith('<div') else (inner + img)
    free = i < 8
    tag = f'<div style="font-size: 11px; font-weight: 600; padding: 3px 8px; border-radius: 6px; background: {"rgba(232,176,74,.14)" if free else "rgba(90,169,255,.14)"}; color: {"#e8b04a" if free else "#8cc4ff"}">{"За достижение" if free else "Магазин"}</div>'
    return (f'<div style="display: flex; flex-direction: column; align-items: center; gap: 10px; padding: 18px 10px; border-radius: 14px; background: rgba(255,255,255,0.035); border: 1px solid rgba(255,255,255,0.07)">'
            f'<div style="position: relative; width: 140px; height: 140px">{order}</div>'
            f'<div style="font-size: 14px; font-weight: 700">{i + 1:02d}. {n}</div>{tag}<div style="font-size: 12px; color: {MU}; text-align: center">{sub.split(": ", 1)[1] if ": " in sub else sub}</div></div>')


FR_BODY = head('Рамки аватара', '01 to 08 выдаются за достижения, статичные и сдержанные, купить нельзя. 09 to 16 для магазина: анимация и цвет. Под рамкой написано, за что она.'.replace(' to ', '–')) + \
    grid([frame_cell(i, n, s, inner, sh) for i, (n, s, inner, sh) in enumerate(FRAMES)], 4)

# ---------- баннеры ----------
def contour(seed, col, n=9):
    o = ''
    for j in range(n):
        y0 = 12 + j * 14
        pts = []
        for x in range(0, 621, 20):
            y = y0 + 8 * math.sin(x / 60 + j * 0.7 + seed) + 5 * math.sin(x / 23 + j * 1.3)
            pts.append(f'{x} {y:.1f}')
        o += f'<path d="M{"L".join(pts)}" fill="none" stroke="{col}" stroke-opacity="{0.18 + 0.05 * (j % 3)}" stroke-width="1.2"/>'
    return o


def hexgrid(col):
    o = ''
    for r in range(7):
        for c in range(26):
            x, y = c * 26 + (13 if r % 2 else 0), r * 22
            o += f'<path d="M{x} {y - 12}L{x + 11} {y - 6}V{y + 6}L{x} {y + 12}L{x - 11} {y + 6}V{y - 6}Z"/>'
    return f'<g fill="none" stroke="{col}" stroke-opacity=".22">{o}</g>'


def dunes():
    o = ''
    for j, (c, op) in enumerate([('#c98a4a', .55), ('#a86c35', .7), ('#7d4d24', .85)]):
        y0 = 70 + j * 22
        pts = ' '.join(f'L{x} {y0 + 14 * math.sin(x / (90 + j * 30) + j):.1f}' for x in range(0, 621, 20))
        o += f'<path d="M0 140{pts}L620 140Z" fill="{c}" fill-opacity="{op}"/>'
    return o


def bsvg(bg, inner):
    return f'<svg width="620" height="140" viewBox="0 0 620 140" preserveAspectRatio="none" style="position: absolute; inset: 0" aria-hidden="true"><rect width="620" height="140" fill="{bg}"/>{inner}</svg>'


def stars_static(n=60):
    import random
    rnd = random.Random(7)
    return ''.join(f'<circle cx="{rnd.uniform(0, 620):.0f}" cy="{rnd.uniform(0, 140):.0f}" r="{rnd.choice([0.6, 0.8, 1.2])}" fill="#fff" fill-opacity="{rnd.uniform(.3, .9):.2f}"/>' for _ in range(n))


BANNERS = [
    ('Пустошь', 'Год в Lockstep', bsvg('#2a1d14', '<rect width="620" height="140" fill="url(#sky)"/>' + dunes()).replace('<rect width="620" height="140" fill="url(#sky)"/>', '<defs><linearGradient id="sky" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#3b2a20"/><stop offset="1" stop-color="#d79a52"/></linearGradient></defs><rect width="620" height="140" fill="url(#sky)"/><circle cx="470" cy="62" r="20" fill="#ffe2a8" fill-opacity=".8"/>')),
    ('Топография', '500 рейдов', bsvg('#151b20', contour(0.3, '#7fd1b9', 10))),
    ('Соты', 'Отряд 10', bsvg('#141821', hexgrid('#5aa9ff'))),
    ('Чертёж', 'Автор идеи II', bsvg('#0f2440', '<g stroke="#8cc4ff" stroke-opacity=".18">' + ''.join(f'<path d="M{x} 0V140"/>' for x in range(0, 620, 20)) + ''.join(f'<path d="M0 {y}H620"/>' for y in range(0, 140, 20)) + '</g><circle cx="480" cy="70" r="46" fill="none" stroke="#8cc4ff" stroke-opacity=".5"/><path d="M420 70H540M480 10V130" stroke="#8cc4ff" stroke-opacity=".5"/>')),
    ('Рассвет', '30 дней подряд', bsvg('#1a1420', '<defs><linearGradient id="dawn" x1="0" y1="1" x2="0" y2="0"><stop offset="0" stop-color="#e07a3a"/><stop offset=".5" stop-color="#5a2f4a"/><stop offset="1" stop-color="#1a1420"/></linearGradient></defs><rect width="620" height="140" fill="url(#dawn)"/><path d="M0 120H620" stroke="#ffd2a1" stroke-opacity=".6"/>' + ''.join(f'<path d="M310 120L{310 + 400 * math.cos(math.radians(a)):.0f} {120 - 400 * math.sin(math.radians(a)):.0f}" stroke="#ffd2a1" stroke-opacity=".07" stroke-width="10"/>' for a in range(15, 170, 15)))),
    ('Сталь', '1000 рейдов', bsvg('#30343c', '<defs><linearGradient id="brush" x1="0" y1="0" x2="1" y2="1"><stop offset="0" stop-color="#5d636e"/><stop offset=".5" stop-color="#9aa1ad"/><stop offset="1" stop-color="#3a3f48"/></linearGradient></defs><rect width="620" height="140" fill="url(#brush)"/>' + ''.join(f'<path d="M0 {y}H620" stroke="#fff" stroke-opacity="{0.03 + (y % 7) * 0.006:.3f}"/>' for y in range(0, 140, 2)))),
    ('Дождь', '100 часов', bsvg('#11161d', ''.join(f'<path d="M{(i * 37) % 640} {(i * 53) % 140}l-6 18" stroke="#8cb4d8" stroke-opacity=".35" stroke-width="1.2"/>' for i in range(110)))),
    ('Карта рейдов', 'Неразлучные', bsvg('#161a16', contour(1.7, '#c9b36a', 9) + '<circle cx="180" cy="60" r="5" fill="#e8b04a"/><circle cx="420" cy="90" r="5" fill="#e8b04a"/><path d="M180 60C260 20 340 130 420 90" fill="none" stroke="#e8b04a" stroke-dasharray="4 4"/>')),
    ('Аврора', '', '<div style="position: absolute; inset: 0; background: linear-gradient(120deg, #0d1b2a, #1b4332, #3ddc84, #5aa9ff, #a970ff, #0d1b2a); background-size: 300% 100%; animation: drift 9s linear infinite"></div>'),
    ('Звёздное небо', '', '<div style="position: absolute; inset: 0; background: radial-gradient(500px 140px at 70% 120%, #2a3a6a, transparent), #0a0d18"></div>' + bsvg('transparent', stars_static()).replace('<rect width="620" height="140" fill="transparent"/>', '') + ''.join(f'<div style="position: absolute; left: {x}px; top: {y}px; width: 3px; height: 3px; border-radius: 50%; background: #fff; box-shadow: 0 0 6px #fff; animation: twinkle {d}s ease-in-out infinite"></div>' for x, y, d in [(80, 30, 2.1), (240, 90, 3.0), (390, 22, 2.6), (520, 70, 1.8), (600, 40, 3.4)])),
    ('Скан', '', '<div style="position: absolute; inset: 0; background: repeating-linear-gradient(0deg, rgba(61,220,132,.07) 0 1px, transparent 1px 4px), #08140e"></div><div style="position: absolute; inset: 0; overflow: hidden"><div style="position: absolute; left: 0; right: 0; top: 0; height: 100%; background: linear-gradient(180deg, transparent, rgba(61,220,132,.35), transparent); animation: scan 3s linear infinite"></div></div>'),
    ('Песчаная буря', '', '<div style="position: absolute; inset: 0; background: linear-gradient(90deg, #6b4423, #c98a4a, #e8c08a, #a86c35, #6b4423); background-size: 200% 100%; animation: drift 7s linear infinite"></div>' + bsvg('transparent', dunes()).replace('<rect width="620" height="140" fill="transparent"/>', '')),
    ('Неон', '', '<div style="position: absolute; inset: 0; background: #0b0a14"></div>' + bsvg('transparent', contour(2.4, '#ff3d6e', 5) + contour(0.9, '#3dd9ff', 5)).replace('<rect width="620" height="140" fill="transparent"/>', '') + '<div style="position: absolute; inset: 0; animation: hue 8s linear infinite; background: radial-gradient(260px 90px at 30% 50%, rgba(255,61,110,.25), transparent)"></div>'),
    ('Карбон', '', '<div style="position: absolute; inset: 0; background: repeating-linear-gradient(45deg, #24272e 0 6px, #191b20 6px 12px), repeating-linear-gradient(-45deg, rgba(255,255,255,.03) 0 6px, transparent 6px 12px)"></div><div style="position: absolute; inset: 0; background: linear-gradient(100deg, transparent 30%, rgba(255,255,255,.1) 50%, transparent 70%); background-size: 200% 100%; animation: drift 5s linear infinite"></div>'),
    ('Голограмма', '', '<div style="position: absolute; inset: 0; background: linear-gradient(120deg, #b8fff4, #a9b8ff, #ffb8e9, #fff2a8); animation: hue 7s linear infinite; opacity: .85"></div>' + bsvg('transparent', hexgrid('#ffffff')).replace('<rect width="620" height="140" fill="transparent"/>', '')),
    ('Обсидиан', '', '<div style="position: absolute; inset: 0; background: #0b0c10"></div>' + bsvg('transparent', contour(3.1, '#c99632', 7)).replace('<rect width="620" height="140" fill="transparent"/>', '') + '<div style="position: absolute; inset: 0; background: linear-gradient(100deg, transparent 35%, rgba(255,231,163,.22) 50%, transparent 65%); background-size: 250% 100%; animation: drift 6s linear infinite"></div>'),
]


def banner_cell(i, n, sub, inner):
    free = i < 8
    tag = f'<span style="font-size: 11px; font-weight: 600; padding: 3px 8px; border-radius: 6px; background: {"rgba(232,176,74,.14)" if free else "rgba(90,169,255,.14)"}; color: {"#e8b04a" if free else "#8cc4ff"}">{"За достижение: " + sub if free else "Магазин, анимация"}</span>'
    return (f'<div style="display: flex; flex-direction: column; gap: 10px"><div style="position: relative; width: 620px; height: 140px; border-radius: 14px; overflow: hidden">{inner}'
            f'<img src="{AV_ME}" alt="" style="position: absolute; left: 18px; bottom: 16px; width: 64px; height: 64px; border-radius: 50%; box-shadow: 0 0 0 3px rgba(22,24,30,.9)">'
            f'<div style="position: absolute; left: 96px; bottom: 34px; font-size: 20px; font-weight: 700; color: #fff; text-shadow: 0 1px 6px rgba(0,0,0,.7)">horr1zzon</div></div>'
            f'<div style="display: flex; gap: 10px; align-items: center"><span style="font-size: 14px; font-weight: 700">{i + 1:02d}. {n}</span>{tag}</div></div>')


BN_BODY = head('Баннеры профиля', 'Полоса над шапкой профиля. 01–08 за достижения, статичные. 09–16 для магазина, с анимацией. Ник и аватар показаны поверх, чтобы было видно, как читается текст.') + \
    grid([banner_cell(i, n, s, inner) for i, (n, s, inner) in enumerate(BANNERS)], 2)

# ---------- запись ----------
boards, order = {}, []
files = [('Main.dc.html', 'Правила и пороги', page('Правила и пороги', MAIN, 1360, 1180), 1360, 1180)]
for i, (st, name, desc) in enumerate(STYLES):
    files.append((f'S{i + 1:02d}.dc.html', f'{i + 1:02d} · {name}', style_board(i, st, name, desc), 1360, 1500))
files.append(('Frames.dc.html', 'Рамки аватара', page('Рамки аватара', FR_BODY, 1360, 920, FR_CSS), 1360, 920))
files.append(('Banners.dc.html', 'Баннеры профиля', page('Баннеры профиля', BN_BODY, 1360, 1460, FR_CSS), 1360, 1460))
HS = json.load(open('/home/claude/bdwork/hs.json')) if os.path.exists('/home/claude/bdwork/hs.json') else {}
x = y = 0; rowh = 0
for k, (fn, t, html, w, h) in enumerate(files):
    h = HS.get(fn, h)
    html = html.replace(f'min-height: {files[k][4]}px', f'min-height: {h}px').replace(f'"height":{files[k][4]}', f'"height":{h}')
    open(f'{R}/{fn}', 'w').write(html)
    # раскладка: правила, рамки, баннеры в первом ряду, стили по 4 в ряд ниже
    boards[fn] = {'w': w, 'h': h, 'title': t}
    order.append(fn)
first = ['Main.dc.html', 'Frames.dc.html', 'Banners.dc.html']
x = 0
for fn in first:
    boards[fn].update(x=x, y=0); x += boards[fn]['w'] + 80
y = max(boards[f]['h'] for f in first) + 360
styl = [f for f in order if f.startswith('S')]
for r in range(0, len(styl), 4):
    x = 0
    for fn in styl[r:r + 4]:
        boards[fn].update(x=x, y=y); x += boards[fn]['w'] + 80
    y += max(boards[f]['h'] for f in styl[r:r + 4]) + 120
idx = {'v': 3, 'createdOnFiles': {'v': 1, 'at': datetime.datetime.utcnow().strftime('%Y-%m-%dT%H:%M:%SZ')}, 'title': 'Lockstep: значки, рамки и баннеры',
       'launch': {'view': 'canvas'}, 'pages': [], 'boards': boards, 'order': order,
       'notes': {'t2': {'x': 0, 'y': max(boards[f]['h'] for f in first) + 60, 'text': '16 стилей значков', 'kind': 'title1', 'maxW': 4 * 1360 + 3 * 80}}, 'designSystems': []}
json.dump(idx, open(f'{R}/canvas.json', 'w'), ensure_ascii=False, indent=1)
print({f: len(open(f'{R}/{f}').read()) for f in order})
