# Ручные значки в стиле 07 Эскадрилья: Cadenta Studio (красный), Модератор (зелёный), Создатель контента (переливающийся).
src = open('/home/claude/bdwork/gen2.py').read().split('# ---------- рамки v2')[0]
src = src.replace("exec(open('/home/claude/bdwork/gen.py').read())", "exec(open('/home/claude/bdwork/gen.py').read().replace('/mnt/user-data/outputs/artifacts/29960bba-ad09-4bf2-bd4b-9dc51a335359/project', '/tmp/junk'))")
exec(src)
R = '/mnt/user-data/outputs/artifacts/29960bba-ad09-4bf2-bd4b-9dc51a335359/project'
MAT.update({
    'red1': ('#ffe1df', '#e5383b', '#6e0d12', '#14030a'),      # алый
    'red2': ('#ffd6dc', '#c1121f', '#4a0710', '#0d0206'),      # рубин
    'red3': ('#ffe7cf', '#ff5a36', '#7a1a0a', '#140604'),      # кармин с огнём
    'red4': ('#f2f2f2', '#9b111e', '#2a0508', '#050203'),      # тёмный гранат
    'grn1': ('#e3ffe9', '#2ecc71', '#0c5a2c', '#03140a'),      # изумруд
    'grn2': ('#e8fff7', '#1abc9c', '#08514a', '#021411'),      # бирюзово-зелёный
    'grn3': ('#f2ffd9', '#7ed957', '#2d6a12', '#081404'),      # молодая зелень
    'grn4': ('#e0f5ea', '#0f9d58', '#053a20', '#010a05'),      # тёмный малахит
})
ST = ('wing', 'glass', 'wings')


def B(kind, m, lvl, s=120):
    return badge2(ST[0], ST[1], ST[2], kind, m, lvl, '', s)


def row(title, kind, mats, note):
    cells = ''.join(cell2(B(kind, m, 5, 120), n) for m, n in mats)
    small = ''.join(f'<div style="display: flex; gap: 8px; align-items: center">{B(kind, m, 5, 40)}{B(kind, m, 5, 24)}</div>' for m, _ in mats)
    return sect(title, [cells.replace('width: 104px', 'width: 132px')], note) + f'<div style="display: flex; gap: 40px; margin-top: -8px">{small}</div>'


import math as _m
ap = '<circle cx="12" cy="12" r="8.5"/>' + ''.join(f'<path d="M{12 + 3.6 * _m.cos(_m.radians(k * 60)):.2f} {12 + 3.6 * _m.sin(_m.radians(k * 60)):.2f}L{12 + 8.5 * _m.cos(_m.radians(k * 60 + 75)):.2f} {12 + 8.5 * _m.sin(_m.radians(k * 60 + 75)):.2f}"/>' for k in range(6)) + '<path d="' + 'M' + 'L'.join(f'{12 + 3.6 * _m.cos(_m.radians(k * 60)):.2f} {12 + 3.6 * _m.sin(_m.radians(k * 60)):.2f}' for k in range(6)) + 'Z"/>'
CG = [('c_air', 'Эфир', '<circle cx="12" cy="12" r="2"/><path d="M8.5 8.5a5 5 0 000 7M15.5 8.5a5 5 0 010 7M5.6 5.6a9 9 0 000 12.8M18.4 5.6a9 9 0 010 12.8"/>'),
      ('c_mic', 'Микрофон', '<rect x="9" y="3" width="6" height="11" rx="3"/><path d="M5.5 11a6.5 6.5 0 0013 0M12 17.5V21M8.5 21h7"/>'),
      ('c_ap', 'Объектив', ap),
      ('c_clap', 'Хлопушка', '<rect x="4" y="9.5" width="16" height="10.5" rx="1.5"/><path d="M4.2 9.3L5.4 4.6l15.1 3.1-.6 1.8M9.6 5.5l1.7 3.3M14.6 6.5l1.7 3.1"/>'),
      ('c_rec', 'Запись', '<rect x="3.5" y="4.5" width="17" height="12" rx="2"/><path d="M9 21h6M12 16.5V21"/><circle cx="12" cy="10.5" r="2.6"/>'),
      ('c_star', 'Звезда эфира', '<path d="M12 3.5l2.4 5 5.4.7-4 3.8 1 5.4L12 15.8l-4.8 2.6 1-5.4-4-3.8 5.4-.7z"/><path d="M20 2.5v3M18.5 4h3"/>'),
      ('c_head', 'Гарнитура', '<path d="M4 14v-2a8 8 0 0116 0v2"/><rect x="3" y="13" width="4.5" height="6.5" rx="1.6"/><rect x="16.5" y="13" width="4.5" height="6.5" rx="1.6"/><path d="M18.8 19.5c0 1.4-2.2 2.2-5 2.2"/>'),
      ('c_frame', 'Кадр', '<path d="M3.5 8V3.5H8M16 3.5h4.5V8M20.5 16v4.5H16M8 20.5H3.5V16"/><circle cx="12" cy="12" r="3.2"/><circle cx="12" cy="12" r=".6"/>')]
CG += [('c_tower', 'Вышка', '<path d="M12 10.5V21M8 21h8M9.5 14l2.5-3.5 2.5 3.5M7.6 6.6a6.2 6.2 0 018.8 0M5.2 4.2a9.6 9.6 0 0113.6 0"/><circle cx="12" cy="9" r="1.3"/>'),
       ('c_pod', 'Подкаст', '<rect x="8.5" y="2.5" width="7" height="10" rx="3.5"/><path d="M8.5 6.5h2.5M13 6.5h2.5M8.5 9h2.5M13 9h2.5M12 12.5v4M7 21l5-4.5 5 4.5"/>'),
       ('c_cam', 'Камера', '<rect x="3" y="7" width="12" height="10" rx="2"/><path d="M15 10.5l6-3.5v10l-6-3.5z"/><circle cx="7" cy="10" r=".8"/>'),
       ('c_film', 'Плёнка', '<rect x="4" y="3" width="16" height="18" rx="1.5"/><path d="M8 3v18M16 3v18M4 7.5h4M4 12h4M4 16.5h4M16 7.5h4M16 12h4M16 16.5h4"/>'),
       ('c_mega', 'Мегафон', '<path d="M3 10v4h3l9 5V5L6 10z"/><path d="M18 9a4 4 0 010 6M6.5 14.3l1.3 4.7h2.4l-1-4"/>'),
       ('c_eq', 'Эквалайзер', '<path d="M4 10v4M7.5 7v10M11 4v16M14.5 8v8M18 6v12M21 10v4"/>'),
       ('c_pen', 'Перо', '<path d="M20 4C11 4 6 10 5 19l2-1.2c2-6 6-9.8 12-11.8"/><path d="M5 19l-1.2 2M9.5 14H14"/>'),
       ('c_bolt', 'Разряд', '<path d="M13 2L5 14h6l-1 8 8-12h-6z"/>'),
       ('c_live', 'В эфире', '<rect x="3" y="7" width="18" height="10" rx="5"/><circle cx="8" cy="12" r="2.2"/><path d="M12.5 12h5"/>'),
       ('c_dish', 'Тарелка', '<path d="M4.5 19.5A10 10 0 0115 5z"/><path d="M9.8 14.2l4.2-4.2"/><circle cx="15.2" cy="8.8" r="1.6"/><path d="M4 19.5h6"/>'),
       ('c_recbtn', 'Кнопка записи', '<circle cx="12" cy="12" r="9"/><circle cx="12" cy="12" r="4.5"/>'),
       ('c_pulse', 'Пульс эфира', '<path d="M2 12h4l2-5 3 10 3-8 2 3h6"/>'),
       ('c_prism', 'Призма', '<path d="M12 4l7 13H5z"/><path d="M2 13l6.3-1M15.6 11.4L22 8.5M15.9 12.5l6.1.3M15.6 13.6l6.4 3"/>'),
       ('c_focus', 'Фокус', '<path d="M12 3l9 9-9 9-9-9z"/><circle cx="12" cy="12" r="2.6"/>'),
       ('c_eye', 'Просмотры', '<path d="M2 12s3.5-6.5 10-6.5S22 12 22 12s-3.5 6.5-10 6.5S2 12 2 12z"/><circle cx="12" cy="12" r="3"/>'),
       ('c_chat', 'Чат', '<path d="M4 5h16v11H9l-5 4z"/><path d="M8 9.5h8M8 12.5h5"/>'),
       ('c_rocket', 'Ракета', '<path d="M12 2c4 3 5 8 3 13H9C7 10 8 5 12 2z"/><circle cx="12" cy="9" r="1.8"/><path d="M9 15l-3 3 1 3 3-2M15 15l3 3-1 3-3-2"/>'),
       ('c_spot', 'Прожектор', '<path d="M3 8.5l6-3 3 6-6 3z"/><path d="M12 11.5l9 3M12 11.5l7-5.5M7.5 14l-2 7M4.5 21h6"/>'),
       ('c_wide', 'Широкий кадр', '<rect x="2.5" y="5.5" width="19" height="13" rx="2"/><path d="M12 8.5l1.2 2.4 2.6.4-1.9 1.8.5 2.6L12 14.5l-2.3 1.2.5-2.6-1.9-1.8 2.6-.4z"/>'),
       ('c_cursor', 'Гайд', '<path d="M5 3l14 7-6 2-2 6z"/><path d="M13 12l6 6"/>'),
       ('c_mono', 'Монограмма', '<path d="M16.5 6.5a7.5 7.5 0 100 11"/><circle cx="12.5" cy="12" r="1.5"/><path d="M15 9.3a3.8 3.8 0 010 5.4"/>'),
       ('c_script', 'Сценарий', '<path d="M7 3h10v15a3 3 0 01-3 3H6a3 3 0 01-3-3v-1h11"/><path d="M10 7h4M10 10.5h4M10 14h2"/>')]
for k, _, g in CG: GLYPH[k] = g
body = defs2() + head('Ручные значки: стиль 07 Эскадрилья', 'Выдаются через админку. Оттенки выбраны: Cadenta Studio Гранат, Модератор Малахит, Создатель контента Перелив. Для создателя контента 30 своих рисунков без логотипов площадок: подходят стримерам, авторам видео и подкастов.') + \
    sect('Выбрано', [cell2(B('studio', 'red4', 5, 120), 'Cadenta Studio').replace('width: 104px', 'width: 150px'), cell2(B('mod', 'grn4', 5, 120), 'Модератор').replace('width: 104px', 'width: 150px')]) + \
    sect('Создатель контента: 30 рисунков', [cell2(B(k, 'obs', 5, 112), f'{j + 1:02d}. {n}').replace('width: 104px', 'width: 150px') for j, (k, n, _) in enumerate(CG)], 'оттенок Перелив, без логотипов площадок') + \
    sect('Размер 24 px', [f'<div style="display: flex; flex-direction: column; align-items: center; gap: 2px; width: 34px">{B(k, "obs", 5, 24)}<span style="font-size: 10px; color: #a3a9b6">{j + 1:02d}</span></div>' for j, (k, _, _) in enumerate(CG)])
html = page('Ручные значки', body, 1360, 1500)
open(f'{R}/Manual.dc.html', 'w').write(html)
print(len(html))
