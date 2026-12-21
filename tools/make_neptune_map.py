"""Нептун по снимку «Вояджера-2» PIA01492 (NASA/JPL, 1989): диск разворачивается в карту.
Обратная сторона - средний тон каждой широты и облака этого же снимка без Большого тёмного пятна.
Запуск: python -I tools/make_neptune_map.py PIA01492.jpg assets/planets/giants/neptune_voyager.jpg
"""
import sys
import numpy as np
from PIL import Image
from scipy import ndimage as nd
W, H = 4096, 2048
a = np.asarray(Image.open(sys.argv[1]).convert('RGB')).astype(np.float32)
lum = a.max(2); m = lum > 40
m = nd.binary_opening(m, iterations=4)
ys, xs = np.nonzero(m)
# светлый край (слева) и верх чёткие, справа терминатор
top, left, bot = np.percentile(ys, .01), np.percentile(xs, .01), np.percentile(ys, 99.99)
r = (bot - top) / 2; cy = (top + bot) / 2; cx = left + r
print('диск', cx, cy, r, a.shape)
lat = (0.5 - (np.arange(H) + .5) / H)[:, None] * np.pi
lon = ((np.arange(W) + .5) / W - .5)[None] * 2 * np.pi
sl = np.radians(-28.0)
x = np.cos(lat) * np.sin(lon); mu = np.sin(sl) * np.sin(lat) + np.cos(sl) * np.cos(lat) * np.cos(lon)
y = np.cos(sl) * np.sin(lat) - np.sin(sl) * np.cos(lat) * np.cos(lon)
a = nd.gaussian_filter(a, (0.7, 0.7, 0))
c = np.stack([nd.map_coordinates(a[..., k], [cy - y * r * .992, cx + x * r * .992], order=1, mode='nearest') for k in range(3)], -1)
L = c @ np.array([.4, .45, .15], np.float32) + 4
vis = np.clip((mu - .30) / .2, 0, 1) * np.clip((np.radians(48) - lon) / .3, 0, 1)
def blur(z, s): return nd.gaussian_filter(z, s, mode=('nearest', 'wrap'))
gds = np.exp(-(((lat + np.radians(20)) / np.radians(15)) ** 2) ** 2 - ((lon - np.radians(3)) / np.radians(38)) ** 4)
# освещение: гладкая поверхность по диску, подогнанная под снимок без пятен и облаков
lg = np.log(L); st = 8
P = [(i, j) for i in range(9) for j in range(9 - i)]
X = np.stack([x[::st, ::st] ** i * y[::st, ::st] ** j for i, j in P], -1)
ok = (mu[::st, ::st] > .2) & (np.broadcast_to(lon, mu.shape)[::st, ::st] < np.radians(56)) & (gds[::st, ::st] < .1)
Y = lg[::st, ::st]; area = np.broadcast_to(np.cos(lat), mu.shape)[::st, ::st]
for _ in range(8):
    q = np.linalg.lstsq(X[ok] * area[ok][:, None], Y[ok] * area[ok], rcond=None)[0]
    res = Y - X @ q; ok &= np.abs(res) < 2.5 * res[ok].std()
fit = sum(q[k] * x ** i * y ** j for k, (i, j) in enumerate(P))
res = np.where(vis > 0, lg - fit, 0)
# тон широты - медиана по диску; крупные остатки света убираем, пятна оставляем
w = vis * (1 - gds)
good = (w > .5).sum(1) > 250
row = np.array([np.median(res[k][w[k] > .5]) if good[k] else 0 for k in range(H)])
ii = np.arange(H); row = np.interp(ii, ii[good], row[good]); row = nd.gaussian_filter1d(row, 3)
res = (res - row[:, None]) * (vis > 0)
sg = (H * .03, W * .05)
res -= blur(np.clip(res, -.15, .15) * w, sg) / np.maximum(blur(w, sg), .05)
# где снимок растянут (ближе к краю диска), зерно камеры приглушаем
g = np.clip((mu - .35) / .35, 0, 1)
res = res * g + nd.gaussian_filter(res, (2, 5)) * (1 - g)
# ровный газ чистим от зерна вдоль широты, облака и края пятен остаются как сняты
sm = nd.gaussian_filter(res, (1.6, 14), mode=('nearest', 'wrap')); md = nd.gaussian_filter(res, (2.0, 3.0), mode=('nearest', 'wrap'))
k = np.clip((np.abs(md - nd.gaussian_filter(res, (10, 30), mode=('nearest', 'wrap'))) - .025) / .05, 0, 1)
k = nd.gaussian_filter(k, 2)
res = sm * (1 - k) + (res * .6 + md * .4) * k
det = np.where(vis > 0, np.exp(res) - 1, 0)
# пояса: крупный ход яркости по широте с карты освещения + медианный тон
mid = np.array([np.median(fit[k][(vis[k] > .8)]) if (vis[k] > .8).sum() > 100 else np.nan for k in range(H)])
gm = np.isfinite(mid); mid = np.interp(ii, ii[gm], mid[gm])
band = np.exp(row + .6 * (mid - nd.gaussian_filter1d(mid, H * .13, mode='nearest')))
spot = np.exp(-((lat + np.radians(55)) / np.radians(8)) ** 4 - ((lon + np.radians(45)) / np.radians(20)) ** 4)
other = det * vis * (1 - np.clip(gds + spot, 0, 1))
o2 = np.roll(other[:, ::-1], W // 2, 1)
# и третья копия в разрыве между полушариями, чтобы не было пустых полос
o3 = np.roll(other, W // 4, 1) + np.roll(other[:, ::-1], -W // 4, 1)
d = det * vis + (1 - vis) * np.where(np.abs(o2) > np.abs(o3) * .8, o2, o3 * .8)
t = band[:, None] ** 1.5 * (1 + np.clip(d, -.45, 2.5) * np.where(d < 0, 1.5, 1.0))
t = nd.gaussian_filter(t, .8)
cloud = np.clip((d - .10) / .75, 0, 1)[..., None] ** .8
blue = np.array([92, 134, 186], np.float32) * np.clip(t, .35, 1.35)[..., None] ** np.array([1.25, 1.0, .75], np.float32)
o = blue * (1 - cloud) + np.array([236, 243, 250], np.float32) * cloud
Image.fromarray(np.clip(o, 0, 255).astype(np.uint8)).save(sys.argv[2], quality=93)
