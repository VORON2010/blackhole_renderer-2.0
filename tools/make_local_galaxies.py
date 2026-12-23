# Диски Андромеды и Магеллановых Облаков: python tools/make_local_galaxies.py [m31 lmc smc]
# Снимать их плашмя неоткуда (Андромеда видна почти с ребра, Облака - на полнеба), поэтому диск
# строится по известному устройству: профиль яркости, угол закрутки рукавов, кольцо на 10 кпк,
# перемычка БМО, Тарантул. Турбулентность - случайное поле со степенным спектром, без сетки.
# Выход: assets/sky/disks/<имя>.jpg и <имя>_dust.jpg
import os
import sys
import numpy as np
from PIL import Image
from scipy import ndimage

OUT = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "assets", "sky", "disks")
N, M = 4096, 2048
F32 = np.float32
u = (np.arange(N, dtype=F32) + 0.5) / N * 2 - 1
X, Y = np.meshgrid(u, u)
r = np.hypot(X, Y)


def field(seed, slope, lo=2, hi=700):
    """периодическое поле: спектр f^-slope между lo и hi волн на плитку"""
    g = np.random.default_rng(seed)
    f = np.hypot(np.fft.fftfreq(M)[:, None], np.fft.rfftfreq(M)[None]) * M
    a = np.where(f > 0, np.maximum(f, 1e-3) ** -slope, 0) * np.exp(-(f / hi) ** 2) * (1 - np.exp(-(f / lo) ** 4))
    z = np.fft.irfft2(np.fft.rfft2(g.standard_normal((M, M))) * a, s=(M, M))
    return (z / z.std()).astype(F32)


def at(T, x, y, k):
    """поле T в точках (x, y); k - сколько плиток на единицу"""
    return ndimage.map_coordinates(T, [y * k * M, x * k * M], order=1, mode="grid-wrap")


def ridges(seed):
    """нити: гребни нескольких масштабов, мелкие живут на крупных"""
    s = np.zeros((M, M), F32); w = 1.0
    for j, c in enumerate((7, 16, 36, 80, 170)):
        b = field(seed + j, 1.0, c * 0.6, c * 1.5)
        q = np.exp(-np.abs(b) / 0.34); s += w * q * (0.35 + 0.65 * np.clip(s, 0, 1.5) if j else 1); w *= 0.62
    return s / s.max()


def sm(a, c, x):
    t = np.clip((x - a) / (c - a), 0, 1); return t * t * (3 - 2 * t)


def col(*c): return np.array(c, F32)


def points(rng, w, n, pw, amp, c0, c1, blur):
    """звёзды и скопления, рассыпанные по плотности w"""
    cd = np.cumsum(w.ravel()[::7].astype(np.float64)); i = np.clip(np.searchsorted(cd, rng.uniform(0, cd[-1], n)) * 7 + rng.integers(0, 7, n), 0, N * N - 1)
    b = (rng.uniform(0, 1, n) ** pw * amp + 0.04 * amp ** 0.3).astype(F32); t = rng.uniform(0, 1, n)[:, None] ** 1.5
    c = (c0 * (1 - t) + c1 * t).astype(F32) * b[:, None]
    return np.stack([ndimage.gaussian_filter(np.bincount(i, c[:, k], N * N).reshape(N, N).astype(F32), blur) for k in range(3)], -1)


def nebulae(rng, w, n, r0, r1, seed, pw=3.0, torn=0.24):
    """облака водорода: рваные оболочки и клочья, крупных мало"""
    out = np.zeros((N, N), F32); T, G = field(seed, 1.6), ridges(seed + 30)
    cd = np.cumsum(w.ravel()[::7].astype(np.float64)); idx = np.searchsorted(cd, rng.uniform(0, cd[-1], n)) * 7
    for q in idx:
        cy, cx = divmod(int(min(q, N * N - 1)), N); a = r0 + (r1 - r0) * rng.uniform() ** pw; e = int(a * (2.2 if torn < 0.3 else 3.4)) + 2
        y0, y1, x0, x1 = max(cy - e, 0), min(cy + e, N), max(cx - e, 0), min(cx + e, N)
        yy, xx = np.mgrid[y0:y1, x0:x1]; o = rng.integers(0, M, 2)
        t = T[(yy + o[0]) % M, (xx + o[1]) % M]; g = G[(yy * 2 + o[1]) % M, (xx * 2 + o[0]) % M]
        d = np.hypot(yy - cy, (xx - cx) * rng.uniform(0.8, 1.25)) / a + torn * t
        if torn > 0.3: d = d + 0.30 * (T[(yy * 4 + o[1]) % M, (xx * 4 + o[0]) % M]) - 0.45 * g
        sh = rng.uniform(0, 1)
        out[y0:y1, x0:x1] += (rng.uniform(0.35, 1) * ((1 - sh) * np.exp(-np.maximum(d, 0) ** 2 * 2.5) + sh * np.exp(-((d - 0.75) / 0.17) ** 2)) * (0.22 + 0.55 * np.exp(0.8 * T[(yy * 3 + o[1]) % M, (xx * 3 + o[0]) % M] - 0.3) + 0.35 * g)).astype(F32)
    return out


def save(name, rgb, dust):
    rgb = 1.0 - np.exp(-np.maximum(rgb, 0))
    Image.fromarray((np.clip(rgb, 0, 1) ** (1 / 2.2) * 255 + 0.5).astype(np.uint8)).save(os.path.join(OUT, name + ".jpg"), quality=93)
    Image.fromarray((np.clip(dust, 0, 1) * 255 + 0.5).astype(np.uint8)).save(os.path.join(OUT, name + "_dust.jpg"), quality=92)
    print(name, "mean", rgb.mean().round(3), flush=True)


def m31():
    rng = np.random.default_rng(31); T, T2, G, G2 = field(1, 1.55), field(2, 1.25), ridges(10), ridges(20)
    # рукава закручены туго (~9 градусов); сдвиг по логарифму радиуса вытягивает клочья вдоль них
    x1, y1 = X + 0.014 * at(T, X, Y, 0.30), Y + 0.014 * at(T, Y + 0.37, X, 0.30)
    r1 = np.hypot(x1, y1); th = np.arctan2(y1, x1); lr = np.log(r1 + 0.02)
    a = 4.6 * lr; xs, ys = np.cos(a) * x1 - np.sin(a) * y1, np.sin(a) * x1 + np.cos(a) * y1
    n, nf, g, gf = at(T, xs, ys, 0.55), at(T2, xs, ys, 1.6), at(G, xs, ys, 0.75), at(G2, xs, ys, 1.9)
    ph = 2 * th + 12.5 * lr + 0.55 * at(T, X + 0.6, Y, 0.22)
    arm = np.exp(-(1 - np.cos(ph)) / 0.55) + 0.45 * np.exp(-(1 - np.cos(2 * ph + 1.7)) / 0.5) * sm(0.25, 0.5, r1)
    ring = np.exp(-((r1 - 0.46) / 0.050) ** 2) + 0.40 * np.exp(-((r1 - 0.27) / 0.028) ** 2) + 0.40 * np.exp(-((r1 - 0.66) / 0.055) ** 2)
    disk = sm(0.10, 0.24, r) * sm(0.97, 0.60, r)
    old = 0.62 * np.exp(-r / 0.30) * (1 + 0.10 * n) + 1.5 * np.exp(-(r / 0.050) ** 0.75) + 0.9 * np.exp(-(r / 0.020) ** 1.2)
    old *= 1 + 0.16 * (arm - 0.4) * disk
    young = np.clip((0.50 * arm + 0.95 * ring) * np.exp(0.60 * n + 0.30 * nf - 0.40), 0, 3) * disk
    # пыль: тонкие нити по внутренней кромке рукавов и колец, у ядра - свои закрученные прожилки
    la = np.exp(-(1 - np.cos(ph + 0.95)) / 0.40) + 0.55 * np.exp(-(1 - np.cos(2 * ph + 2.7)) / 0.35) + 0.8 * np.exp(-((r1 - 0.41) / 0.030) ** 2) + 0.6 * np.exp(-((r1 - 0.24) / 0.022) ** 2) + 0.5 * np.exp(-((r1 - 0.60) / 0.03) ** 2)
    dust = (la * (0.16 + 1.2 * g ** 1.3 + 0.9 * gf * g + 0.30 * np.clip(nf, 0, 3)) * np.exp(0.55 * n + 0.25 * nf) + 0.55 * g * gf) * sm(0.035, 0.17, r) * sm(0.90, 0.55, r)
    dust = np.clip(dust, 0, 2.2)
    warm = sm(0.55, 0.05, r)[..., None]
    c = old[..., None] * (warm * col(1.18, 0.98, 0.72) + (1 - warm) * col(0.92, 0.96, 1.08))
    c += young[..., None] * col(0.042, 0.066, 0.125) * (0.7 + 0.5 * np.exp(0.5 * nf))[..., None]
    c *= np.exp(-dust[..., None] * col(0.95, 1.28, 1.70))
    w = young ** 1.5 * np.exp(0.8 * nf) + 1e-4 * disk
    c += points(rng, w, 260000, 9, 7.0, col(0.62, 0.82, 1.30), col(1.0, 0.95, 0.9), 0.85) * np.exp(-0.7 * dust)[..., None]
    c += points(rng, old * disk + 0.02 * disk, 200000, 8, 2.0, col(1.15, 0.90, 0.62), col(1.0, 1.0, 1.0), 0.8)
    c += nebulae(rng, w, 1100, 3, 20, 71)[..., None] * col(0.62, 0.16, 0.26) * 0.55
    save("m31", c * sm(1.0, 0.80, r)[..., None], dust * 0.5)


def cloud(name, seed, ang, bar, off, disk_a, n_h2, blue, giant):
    rng = np.random.default_rng(seed); T, T2, G, G2 = field(seed, 1.7), field(seed + 1, 1.3), ridges(seed + 10), ridges(seed + 40)
    ca, sa = np.cos(ang), np.sin(ang); wx, wy = at(T, X, Y, 0.25), at(T, Y + 0.4, X, 0.25)
    xr, yr = ca * X + sa * Y + 0.045 * wx, -sa * X + ca * Y + 0.045 * wy
    n, nf, g, gf = at(T, X + 0.2, Y, 0.45), at(T2, X, Y + 0.3, 1.3), at(G, X, Y, 0.55), at(G2, X, Y, 1.5)
    # перемычка смещена от центра диска: спутник раскачан притяжением большой соседки
    b = np.exp(-(((xr - off[0]) / bar[0]) ** 2 + ((yr - off[1]) / bar[1]) ** 2) ** 0.80)
    e = np.hypot(xr / disk_a[0], yr / disk_a[1]); d = np.exp(-(e / 0.33) ** 1.35) * np.exp(0.45 * n)
    th = np.arctan2(yr, xr); lr = np.log(e + 0.08)
    arm = np.exp(-(1 - np.cos(th + 2.1 * lr + 0.8)) / 0.30) * sm(0.18, 0.42, e) * sm(1.0, 0.55, e)
    old = 0.62 * b * (1 + 0.16 * n + 0.10 * nf) + 0.17 * d
    young = np.clip((0.20 + 1.2 * arm + 0.5 * b) * np.exp(1.05 * n + 0.6 * nf - 0.9), 0, 2.6) * d ** 0.5 * sm(1.0, 0.50, e)
    dn = at(T, Y + 0.15, X, 0.8) + 0.55 * at(T2, Y, X, 1.7); dust = np.clip((np.clip(dn - 0.75, 0, 3) * (0.35 + 1.1 * gf)) * (0.5 * d + 0.5 * b), 0, 1.4)
    c = old[..., None] * (col(1.10, 0.95, 0.76) * (1 - blue) + col(0.70, 0.92, 1.28) * blue) + young[..., None] * col(0.065, 0.110, 0.215) * (0.75 + 0.5 * gf)[..., None]
    c *= np.exp(-dust[..., None] * col(0.75, 1.0, 1.35))
    w = np.minimum(young, 1.3) ** 1.2 * np.exp(0.7 * nf)
    c += points(rng, w + 1e-4, 420000, 10, 6.0, col(0.62, 0.82, 1.30), col(1.0, 0.97, 0.95), 0.85)
    c += points(rng, old + 0.02 * sm(1.2, 0.4, e), 700000, 9, 2.6, col(1.15, 0.86, 0.58), col(0.95, 1.0, 1.1), 0.8)
    h = nebulae(rng, w, n_h2, 5, 62, seed + 60, 4.0, 0.55)
    h *= np.clip(0.35 + 0.45 * np.exp(0.8 * nf - 0.3), 0, 1.6)
    hot = sm(0.25, 1.1, ndimage.gaussian_filter(h, 5))[..., None]      # в середине облака ярче кислород, водород к краям
    c += h[..., None] * 0.62 * (col(1.10, 0.30, 0.42) * (1 - 0.6 * hot) + col(0.78, 0.72, 0.80) * 0.6 * hot) + (ndimage.gaussian_filter(h, 22) * 0.5)[..., None] * col(0.34, 0.12, 0.20)
    for (gx, gy, ga, gi) in giant:
        # огромная область звездообразования (Тарантул, NGC 346): паутина петель вокруг скопления
        rx, ry = X - gx, Y - gy; q = np.hypot(rx, ry) / ga; pa = np.arctan2(ry, rx)
        q2 = q * (1 + 0.20 * at(T, X, Y, 1.6)); wb = at(G, X + 0.1, Y, 2.6); wf = at(G2, X, Y, 5.0)
        body = np.exp(-(q2 / 0.70) ** 1.5) * (0.10 + 0.55 * np.exp(0.9 * at(T2, X, Y, 3.0) - 0.4) + 0.9 * wb ** 1.5 * np.exp(0.4 * nf) + 0.8 * wb * wf)
        body *= 0.62 * np.clip(0.45 + 0.6 * np.exp(0.7 * nf - 0.25), 0, 2)
        c += gi * body[..., None] * (col(1.20, 0.46, 0.55) * sm(0.05, 0.5, q)[..., None] + col(0.30, 0.36, 0.42) * sm(0.5, 0.0, q)[..., None]) + gi * 1.2 * np.exp(-(q / 0.05) ** 1.2)[..., None] * col(0.9, 1.0, 1.2)
    # самые плотные скопления не выгорают в белое пятно
    lb = ndimage.gaussian_filter(c.mean(-1), 26); c = c / (1 + (lb / 0.95) ** 2.0)[..., None]
    save(name, c * (sm(1.02, 0.30, r + 0.07 * wx + 0.06 * n + 0.025 * nf - 0.05 * g) ** 1.3)[..., None], dust * 0.45)


J = dict(m31=m31,
         lmc=lambda: cloud("lmc", 101, -0.35, (0.36, 0.085), (-0.05, 0.03), (1.0, 0.86), 260, 0.25, [(0.27, -0.23, 0.085, 1.5), (-0.42, -0.28, 0.035, 0.8), (-0.10, 0.36, 0.030, 0.6), (0.33, 0.12, 0.028, 0.6)]),
         smc=lambda: cloud("smc", 211, 0.85, (0.44, 0.150), (0.05, 0.0), (0.98, 0.58), 90, 0.55, [(-0.20, -0.26, 0.045, 1.0), (0.24, 0.17, 0.028, 0.6)]))
for k in (sys.argv[1:] or J):
    J[k]()
