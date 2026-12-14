# 01. Пустошь на закате: машина в пыльной дымке, лучи низкого солнца.
from paint import *
from shapes import *

img = vgrad([(0, '#1a1530'), (0.25, '#3a2440'), (0.48, '#a2503a'), (0.62, '#e8955a'), (0.72, '#f2b878'), (1, '#6a3a28')])
SX, SY = 1430, 330
# облака: вытянутые полосы, подсвечены снизу
cl = fbm(W, H, 260, 6, seed=3, aspect=0.22)
yy = np.mgrid[0:H, 0:W][0].astype(np.float32)
band = np.clip(1 - np.abs(yy - 190) / 150, 0, 1)
cmask = np.clip((cl - 0.52) * 3.2, 0, 1) * band
lit = radial(SX, SY, 900, 380, 1.4)
img = over(img, cmask, img * 0.55 + hexc('#2a1a2a') * 0.45, 0.85)
img = add(img, cmask * lit, hexc('#ff9a55'), 0.55)
# солнце и ореол
img = screen(img, radial(SX, SY, 520, 300, 2.2), hexc('#ffb36b'), 0.9)
img = screen(img, radial(SX, SY, 60, 60, 1.2), hexc('#fff0cc'), 1.0)
haze_col = hexc('#e3946a')

# дальние горы
m, _ = ridge_mask(372, 70, 380, seed=11, persist=0.55)
img = over(img, m, img * 0.55 + haze_col * 0.45, 0.75)
# дальний город-руины
cv = Cv(); cv.c.set_source_rgba(0, 0, 0, 1)
ruins(cv, 392, 0, W, 20, 70, seed=5, wmin=14, wmax=42)
m = cv.mask(); img = over(img, m, haze_col * 0.62 + hexc('#6a3a3a') * 0.38, 0.9)
# машина в средней дымке
cv = Cv(); cv.c.set_source_rgba(0, 0, 0, 1)
eye = walker(cv, 1520, 420, 0.62, seed=4)
wm = cv.mask()
img = over(img, wm, hexc('#5a3036'), 0.92)
# край машины подсвечен солнцем
edge = np.clip(wm - cv2.erode(wm, np.ones((3, 3), np.uint8), iterations=2), 0, 1) * radial(SX, SY, 600, 400, 1.0)
img = add(img, edge, hexc('#ffb070'), 0.9)
cv = Cv(); cv.c.set_source_rgba(0, 0, 0, 1); walker_lights(cv, 1520, 420, 0.62)
lm = cv.mask()
img = screen(img, glow(lm, 60), hexc('#ff5a3a'), 2.2)
img = screen(img, lm, hexc('#ffd0b0'), 1.0)
# пылевая завеса между планами
dust = fbm(W, H, 300, 5, seed=21, aspect=0.4)
dm = np.clip((dust - 0.35) * 1.6, 0, 1) * np.clip(1 - np.abs(yy - 420) / 120, 0, 1)
img = over(img, dm, haze_col * 0.9, 0.45)
# средний план: дюны с руинами
m, top = ridge_mask(470, 60, 520, seed=8, persist=0.5)
cv = Cv(); cv.c.set_source_rgba(0, 0, 0, 1)
ruins(cv, 470, 1100, 1900, 40, 120, seed=17, wmin=26, wmax=70)
rm = np.maximum(m, cv.mask())
img = over(img, rm, hexc('#3a2020'), 0.96)
rim = np.clip(rm - cv2.erode(rm, np.ones((3, 3), np.uint8)), 0, 1) * radial(SX, SY, 1100, 500, 0.8)
img = add(img, rim, hexc('#ff9a5a'), 0.8)
# фактура песка на дюнах
sand = fbm(W, H, 40, 4, seed=30, aspect=0.25)
img = img * (1 + (sand[..., None] - 0.5) * 0.25 * rm[..., None])
# лучи солнца сквозь пыль
src = radial(SX, SY, 140, 140, 1.0) * (1 - wm) * (1 - rm)
r = rays(src, SX, SY, steps=36, length=1.4)
img = screen(img, r, hexc('#ffb070'), 1.6)
# передний план: тёмный склон и обломки
m, _ = ridge_mask(560, 50, 700, seed=41)
cv = Cv(); cv.c.set_source_rgba(0, 0, 0, 1); debris(cv, 548, seed=7, n=16, xr=(900, 2000))
fm = np.maximum(m, cv.mask())
img = over(img, fm, hexc('#160e10'), 1.0)
frim = np.clip(fm - cv2.erode(fm, np.ones((3, 3), np.uint8)), 0, 1) * radial(SX, SY, 1300, 600, 0.6)
img = add(img, frim, hexc('#ff8a4a'), 0.7)
# пылинки в свету
p = particles(5, 420, (900, 120, 2000, 560), (0.5, 1.8))
img = screen(img, p * radial(SX, SY, 800, 400, 0.8), hexc('#ffd2a0'), 1.0)
img = finish(img, seed=1)
save(img, '/tmp/bn/s01.png')
