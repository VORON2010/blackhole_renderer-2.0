"""Карты планет-гигантов из архива Хаббла OPAL (NASA/ESA, PI A. Simon, archive.stsci.edu/hlsp/opal).

Каждая карта - цельный оборот планеты, снятый за один год. Скрипт заполняет незаснятые полюса
тоном ближайшей снятой широты и переводит цвета узких фильтров в видимые глазом.
Запуск: python -I tools/make_giant_maps.py <папка с tif> <папка вывода>
"""
import sys, os
import numpy as np
from PIL import Image
from scipy import ndimage
Image.MAX_IMAGE_PIXELS = None
W, H = 4096, 2048
# имя, исходник, средний цвет глазом (sRGB; None - цвет карты верный), сила рисунка, насыщенность
MAPS = [
    ('jupiter_a', 'jupiter23', None, 1.0, 0.62), ('jupiter_b', 'jupiter25', None, 1.0, 0.62),
    ('jupiter_c', 'jupiter27', None, 1.0, 0.62), ('jupiter_d', 'jupiter31', (205, 185, 160), 1.0, 0.7),
    ('saturn_a', 'saturn25', (226, 204, 160), 1.0, 0.5),
    ('neptune_a', 'neptune26', (112, 160, 206), 1.7, 0.3), ('neptune_b', 'neptune23', (112, 160, 206), 1.7, 0.3),
    ('uranus_a', 'uranus31', (168, 214, 222), 1.0, 0.3),
]


def make(src, dst, name, f, tone, k, sat):
    a = np.asarray(Image.open(os.path.join(src, f + '.tif')).convert('RGB')).astype(np.float32)
    h, w = a.shape[:2]
    er = max(3, h // 45) if f[0] in 'nu' else max(4, h // 110)
    ok = ndimage.binary_fill_holes(a.min(2) > 14) if f[0] == 'j' else a.min(2) > 14
    # бахрома у края съёмки и щели тени колец
    ok = ndimage.binary_opening(ok, iterations=2)
    ok = ndimage.binary_erosion(np.pad(ok, ((0, 0), (er * 3, er * 3)), 'wrap'), iterations=er * (3 if f[0] in 'nu' else 1), border_value=1)[:, er * 3:-er * 3]
    if ok[0].mean() > .9: ok[:er] = ok[er]
    m = ok.sum(1)
    # средний тон широты; где снято мало - у ближайшей снятой
    good = ndimage.binary_erosion(m > w * 0.97, iterations=max(2, h // 45), border_value=1)
    if f[0] == 's':
        # щель от тени колец и тёмное полушарие Сатурна: полосы у него почти зеркальны
        for y in range(h // 2, h):
            if not good[y] and good[h - 1 - y]:
                a[y], ok[y] = a[h - 1 - y], ok[h - 1 - y]
        m = ok.sum(1); good = m > w * 0.97
    row = np.where(ok[..., None], a, 0).sum(1) / np.maximum(m, 1)[:, None]
    ys = np.arange(h)
    row = np.stack([np.interp(ys, ys[good], row[good, c]) for c in range(3)], 1)
    # плавные вертикальные швы между кадрами убираем: крупный ход по долготе в каждой широте
    det = np.where(ok[..., None], a - row[:, None], 0)
    ws = ndimage.gaussian_filter(ok.astype(np.float32), (h / 60, w / 14), mode=('nearest', 'wrap')) + 1e-3
    for c in range(3):
        det[..., c] -= ndimage.gaussian_filter(det[..., c], (h / 60, w / 14), mode=('nearest', 'wrap')) / ws * (0.8 if f[0] in 'nus' else 0.3)
    fade = ndimage.gaussian_filter(ok.astype(np.float32), er * 0.8, mode=('nearest', 'wrap'))
    fade = np.clip(fade * 2 - 1, 0, 1)[..., None]
    # пустая широта не должна быть гладкой: берём рисунок ближайшей снятой, отражённый
    top = ys[good][0]; bot = ys[good][-1]
    for y in range(h):
        if y < top: s = min(2 * top - y, bot)
        elif y > bot: s = max(2 * bot - y, top)
        elif good[y]: continue
        else: s = ys[good][np.abs(ys[good] - y).argmin()]
        det[y] = det[s] * np.clip(1.15 - abs(y - s) / h, 0.4, 1); fade[y] = 1
    row = ndimage.gaussian_filter1d(row, h / 700, axis=0, mode='nearest')
    if f[0] in 'nu':
        # Нептун и Уран: рисунок - яркость, облака - там, где светлее в красном (метан его гасит)
        r = det[..., 0] * fade[..., 0]; L = det.mean(2) * fade[..., 0]
        rl = row.mean(1); rl = ndimage.gaussian_filter1d(rl, h / 60, mode='nearest')
        base = np.array(tone, np.float32)[None, None] * (1 + k * 0.5 * (rl / rl.mean() - 1))[:, None, None]
        o = base * (1 + k * np.clip(L, -30, 30) / 160)[..., None]
        cl = np.clip((r - 9) / 60, 0, 1)[..., None] ** 0.8
        o = o * (1 - cl * 0.85) + np.array([240, 246, 250], np.float32) * cl * 0.85
    else:
        o = row[:, None] + det * fade * k
        if tone is not None: o *= (np.array(tone, np.float32) / row[h // 6:-h // 6].mean(0))
        g = o @ np.array([0.3, 0.55, 0.15], np.float32)
        o = g[..., None] + (o - g[..., None]) * sat
    im = Image.fromarray(np.clip(o, 0, 255).astype(np.uint8)).resize((W, H), Image.LANCZOS)
    im.save(os.path.join(dst, name + '.jpg'), quality=91)
    print(name, 'снято %.0f%%' % (100 * ok.mean()))


if __name__ == '__main__':
    os.makedirs(sys.argv[2], exist_ok=True)
    for x in MAPS: make(sys.argv[1], sys.argv[2], *x)
