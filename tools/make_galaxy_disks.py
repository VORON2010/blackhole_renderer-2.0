"""Диски спиральных галактик для объёмного рендера: assets/sky/disks/<имя>.jpg и <имя>_dust.jpg.

Снимки ESA/Hubble и ESO (CC BY 4.0). Галактика выпрямляется до вида плашмя (наклон и угол
большой оси известны из наблюдений), звёзды нашей Галактики убираются, фон вычитается.
Пыль - насколько место темнее и рыжее сглаженной окрестности.
Запуск: python -I tools/make_galaxy_disks.py <папка со снимками> <папка вывода> [имя]
"""
import sys, os
import numpy as np
from PIL import Image
from scipy import ndimage
Image.MAX_IMAGE_PIXELS = None
N = 4096
# центр и радиус в долях ширины снимка; наклон; угол большой оси на снимке (от +x по часовой);
# порог звёзд (меньше - строже), спутник, который надо закрыть (x, y, r)
G = {
    'm101':  (0.488, 0.398, 0.47, 18, 40, 0.30, None),
    'm51':   (0.383, 0.337, 0.36, 20, 0, 0.30, (0.845, 0.23, 0.125)),
    'n1232': (0.622, 0.527, 0.46, 28, 0, 0.30, (0.055, 0.70, 0.07)),
    'm83':   (0.488, 0.486, 0.33, 24, -45, 0.10, None),
    'n1300': (0.500, 0.262, 0.50, 45, 14, 0.14, None),
    'n6744': (0.470, 0.420, 0.42, 48, -10, 0.09, None),
    'hoag':  (0.5270, 0.4960, 0.40, 5, 0, 0.14, None),
    'n4449': (0.5150, 0.2700, 0.50, 25, 0, 0.30, None),
    'm33':   (0.5125, 0.419, 0.42, 52, -25, 0.12, None),
    'm31':   (0.5060, 0.3375, 0.42, 75, 37, 0.10, (0.447, 0.460, 0.03)),
    'n1427a': (0.5450, 0.5400, 0.50, 20, 60, 0.12, (0.20, 0.285, 0.05)),
}
# отдельные яркие звёзды, которые остались: место и радиус на готовом диске (доли стороны)
SPOTS = {
    'n1232': [(0.281, 0.152, 0.018), (0.508, 0.230, 0.018)],
    'm83': [(0.172, 0.769, 0.032), (0.239, 0.883, 0.036), (0.752, 0.684, 0.014), (0.18, 0.78, 0.02)],
    'n1300': [(0.457, 0.355, 0.016), (0.853, 0.450, 0.020)],
    'n6744': [(0.844, 0.711, 0.045), (0.660, 0.281, 0.028)],
}


def lin(a): return np.where(a <= 0.04045, a / 12.92, ((a + 0.055) / 1.055) ** 2.4)
def srgb(a):
    a = np.clip(a, 0, 1)
    return np.where(a <= 0.0031308, a * 12.92, 1.055 * a ** (1 / 2.4) - 0.055)


def make(src, dst, name):
    cx, cy, rad, inc, pa, thr, comp = G[name]
    im = Image.open(os.path.join(src, name + '.jpg'))
    im.draft('RGB', (8200, 8200))
    im = im.convert('RGB')
    if im.width > 7000: im = im.resize((7000, round(im.height * 7000 / im.width)), Image.LANCZOS, reducing_gap=2)
    W, H = im.size
    a = np.asarray(im).astype(np.float32) / 255
    L = a.max(2)
    # звёзды переднего плана: маленькие яркие круглые пятна, не розовые и не голубые, как в рукавах
    k = max(9, W // 110) | 1
    small = L[::4, ::4]
    med = np.repeat(np.repeat(ndimage.median_filter(small, k // 4 | 1), 4, 0), 4, 1)[:H, :W]
    med = np.pad(med, ((0, H - med.shape[0]), (0, W - med.shape[1])), 'edge')
    lab, n = ndimage.label(L - med > thr)
    if n:
        ob = ndimage.find_objects(lab)
        area = np.bincount(lab.ravel())[1:]
        kill = np.zeros(n + 1, bool)
        mean = np.stack([ndimage.mean(a[:, :, c], lab, np.arange(1, n + 1)) for c in range(3)], 1)
        pk = ndimage.maximum(L, lab, np.arange(1, n + 1))
        for j, o in enumerate(ob):
            h, w = o[0].stop - o[0].start, o[1].stop - o[1].start
            y, x = (o[0].start + o[0].stop) / 2 / W, (o[1].start + o[1].stop) / 2 / W
            r = np.hypot(x - cx, y - cy)
            if r < 0.05 * rad / 0.4: continue
            sat = (mean[j].max() - mean[j].min()) / max(mean[j].max(), 1e-3)
            rnd = max(h, w) < 1.8 * min(h, w) + 2 and area[j] > 0.45 * h * w
            out = r > 0.95 * rad
            big_ = max(h, w)
            if name in ('m83', 'n6744', 'm33', 'm31'): ok = pk[j] > (0.8 if name == 'm83' else 0.45) and sat < (0.2 if name == 'm83' else 0.4)
            else: ok = pk[j] > 0.93 and sat < 0.25 and big_ > W * 0.003
            kill[j + 1] = (out and big_ > 3) or (rnd and ok and big_ < W * 0.03)
        m = ndimage.binary_dilation(kill[lab], iterations=max(3, W // 700))
        fill = np.stack([np.asarray(Image.fromarray((a[:, :, c] * 255).astype(np.uint8)).resize((W // 4, H // 4), Image.BOX)) for c in range(3)], 2)
        fill = np.stack([ndimage.median_filter(fill[:, :, c], max(7, k // 3) | 1) for c in range(3)], 2)
        fill = np.asarray(Image.fromarray(fill).resize((W, H), Image.BICUBIC)).astype(np.float32) / 255
        ms = ndimage.gaussian_filter(m.astype(np.float32), 1.5)[..., None]
        a = a * (1 - ms) + fill * ms
        print(name, 'objects', n, 'removed', int(kill.sum()))
    a = lin(a)
    # фон: тёмные края снимка
    bg = np.percentile(a[::8, ::8].reshape(-1, 3), 3, axis=0)
    a = np.maximum(a - bg, 0)
    # край кадра растушёвываем
    yy, xx = np.mgrid[0:H, 0:W].astype(np.float32)
    ed = np.minimum(np.minimum(xx, W - 1 - xx), np.minimum(yy, H - 1 - yy)) / (0.07 * W)
    ed = np.clip(ed, 0, 1); ed = ed * ed * (3 - 2 * ed)
    if comp:
        d = np.hypot(xx / W - comp[0], yy / W - comp[1]) / comp[2]
        d = np.clip((d - 0.75) / 0.6, 0, 1); ed = ed * d * d * (3 - 2 * d)
    a *= ed[..., None]
    # выпрямление
    v, u = np.mgrid[0:N, 0:N].astype(np.float32)
    u = (u + 0.5) / N * 2 - 1; v = (v + 0.5) / N * 2 - 1
    c, s, ci = np.cos(np.radians(pa)), np.sin(np.radians(pa)), np.cos(np.radians(inc))
    al, be = c * u + s * v, (-s * u + c * v) * ci
    X, Y = (cx + rad * (c * al - s * be)) * W, (cy + rad * (s * al + c * be)) * W
    sig = max(rad * 2 * W / N / 2 - 0.5, 0) * 0.7
    o = np.stack([ndimage.map_coordinates(ndimage.gaussian_filter(a[:, :, q], sig) if sig > 0.2 else a[:, :, q], [Y, X], order=1, cval=0) for q in range(3)], 2)
    for sx, sy, sr in SPOTS.get(name, []):
        w0 = np.clip((sr * 2 * 1.15 - np.hypot(u - (sx * 2 - 1), v - (sy * 2 - 1))) / (sr * 0.5), 0, 1).astype(np.float32)
        x0, x1 = [int(np.clip((sx + q * sr * 4) * N, 0, N)) for q in (-1, 1)]
        y0, y1 = [int(np.clip((sy + q * sr * 4) * N, 0, N)) for q in (-1, 1)]
        ww = w0[y0:y1, x0:x1]; keep = 1 - ww; g = sr * N * 0.45
        nrm = ndimage.gaussian_filter(keep, g) + 1e-4
        for q in range(3):
            p = o[y0:y1, x0:x1, q]
            o[y0:y1, x0:x1, q] = p * keep + ww * ndimage.gaussian_filter(p * keep, g) / nrm
    r = np.hypot(u, v)
    e = np.clip((1 - r) / 0.22, 0, 1); o *= (e * e * (3 - 2 * e))[..., None]
    # пыль
    Lo = o @ np.array([0.3, 0.55, 0.15], np.float32)
    big = ndimage.gaussian_filter(Lo, 52) + 1e-4
    dust = np.clip(1 - (ndimage.gaussian_filter(Lo, 2.4) + 1e-4) / big, 0, 1) * np.clip(big / 0.012, 0, 1)
    b1, r1 = ndimage.gaussian_filter(o[:, :, 2], 4), ndimage.gaussian_filter(o[:, :, 0], 4)
    red = np.clip((r1 + 1e-4) / (b1 + 1e-4) * (ndimage.gaussian_filter(o[:, :, 2], 52) + 1e-4) / (ndimage.gaussian_filter(o[:, :, 0], 52) + 1e-4) - 0.8, 0, 1.5)
    dust = np.clip(dust * (0.6 + 0.8 * red), 0, 1)
    os.makedirs(dst, exist_ok=True)
    Image.fromarray((srgb(o) * 255 + 0.5).astype(np.uint8)).save(os.path.join(dst, name + '.jpg'), quality=90)
    Image.fromarray((dust * 255).astype(np.uint8)).save(os.path.join(dst, name + '_dust.jpg'), quality=88)


if __name__ == '__main__':
    for nm in (sys.argv[3:] or G): make(sys.argv[1], sys.argv[2], nm)
