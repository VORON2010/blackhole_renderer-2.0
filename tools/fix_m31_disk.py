# Диск Андромеды: python tools/fix_m31_disk.py исходный_m31.jpg
# Снимок сделан почти с ребра, и при развороте плашмя звёзды и пыль вытянулись в чёрточки.
# Со снимка берём только цвет и яркость по радиусу и крупные пятна, а рисунок - туго закрученные
# рукава, кольцо звёздных яслей на 10 кпк, пылевые дорожки - строим в плоскости диска.
import os
import sys
import numpy as np
from PIL import Image
from scipy import ndimage

OUT = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "assets", "sky", "disks")
N = 4096
im = np.asarray(Image.open(sys.argv[1]).convert("RGB").resize((1024, 1024), Image.BOX), np.float32) / 255
im = ndimage.median_filter(im, (9, 9, 1)) ** 2.2
u = (np.arange(N, dtype=np.float32) + 0.5) / N * 2 - 1
X, Y = np.meshgrid(u, u); r = np.hypot(X, Y); th = np.arctan2(Y, X)
v = np.hypot(*np.meshgrid((np.arange(1024) + 0.5) / 512 - 1, (np.arange(1024) + 0.5) / 512 - 1))
b = np.linspace(0, 1.0, 90)
prof = np.stack([[np.median(im[..., c][np.abs(v - x) < 0.02]) for x in b] for c in range(3)], -1)
prof = ndimage.gaussian_filter1d(prof, 2, axis=0)
rng = np.random.default_rng(31)
G = [rng.uniform(-1, 1, (256, 256)).astype(np.float32) for _ in range(12)]


def n2(x, y, k):
    i, j = np.floor(x), np.floor(y); fx, fy = x - i, y - j
    fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy)
    return ndimage.map_coordinates(G[k % 12], [j + fy, i + fx], order=1, mode="grid-wrap")


def fbm(x, y, k, o, g=0.55):
    return sum(n2(x * 2.05 ** j + 17.1 * j, y * 2.05 ** j + 5.3 * j, k + j) * g ** j for j in range(o))


def sm(a, c, x):
    t = np.clip((x - a) / (c - a), 0, 1); return t * t * (3 - 2 * t)


wx, wy = fbm(X * 5, Y * 5, 0, 5), fbm(X * 5 + 9, Y * 5, 3, 5)
x1, y1 = X + 0.016 * wx, Y + 0.016 * wy; r1 = np.hypot(x1, y1); t1 = np.arctan2(y1, x1)
arm = 2 * t1 + 9.5 * np.log(r1 + 0.03)                    # два рукава, угол закрутки ~12 градусов
tw = 3.4 * np.log(r1 + 0.05); xs = (np.cos(tw) * x1 - np.sin(tw) * y1); ys = (np.sin(tw) * x1 + np.cos(tw) * y1)
sh = fbm(xs * 9, ys * 9, 6, 7, 0.6); fine = fbm(X * 60, Y * 60, 2, 5, 0.65)
A = 0.5 + 0.5 * np.cos(arm + 1.1 * fbm(X * 3 + 3, Y * 3, 8, 3)); A2 = 0.5 + 0.5 * np.cos(2 * arm + 1.3)
ring = np.exp(-((r1 - 0.47) / 0.050) ** 2) + 0.45 * np.exp(-((r1 - 0.27) / 0.030) ** 2) + 0.35 * np.exp(-((r1 - 0.66) / 0.05) ** 2)
disk = sm(0.09, 0.20, r) * sm(0.98, 0.62, r)
blue = np.clip((0.75 * A ** 3 + 0.9 * ring) * (0.45 + 1.1 * sh + 0.5 * fine), 0, 3) * disk
lane = np.exp(-((np.mod(arm / (2 * np.pi) + 0.17 + 0.05 * sh, 1) - 0.5) / 0.10) ** 2) + 0.7 * np.exp(-((np.mod(2 * arm / (2 * np.pi) + 0.4 + 0.08 * sh, 1) - 0.5) / 0.09) ** 2)
dust = np.clip(lane * (0.55 + 1.5 * sh + 0.8 * fine) + 0.8 * sm(0.25, 0.8, sh + 0.6 * fine), 0, 1.6) * sm(0.10, 0.20, r) * sm(0.86, 0.55, r)
P = np.stack([np.interp(r, b, prof[:, c]) for c in range(3)], -1)
big = np.stack([ndimage.zoom(ndimage.gaussian_filter(im[..., c], 26), 4, order=1) for c in range(3)], -1)
P = P * np.clip((big / np.maximum(np.stack([np.interp(r, b, ndimage.gaussian_filter1d(prof[:, c], 4)) for c in range(3)], -1), 1e-3)), 0.75, 1.35) ** 0.5
L = P.mean(-1, keepdims=True); P = 0.45 * L + 0.55 * P
out = P * (0.72 + 0.30 * A2[..., None] * disk[..., None]) + blue[..., None] * L * np.array([0.55, 0.80, 1.35], np.float32) * 1.1 + blue[..., None] * np.array([0.010, 0.016, 0.032], np.float32)
out *= np.exp(-dust[..., None] * np.array([0.95, 1.25, 1.60], np.float32))
# скопления и облака водорода вдоль рукавов
pt = np.zeros((N, N, 3), np.float32); w = (blue + 0.02 * disk).ravel()[::16]; w = w / w.sum(); cd = np.cumsum(w)
idx = np.searchsorted(cd, rng.uniform(0, 1, 52000)) * 16 + rng.integers(0, 16, 52000); idx = np.clip(idx, 0, N * N - 1)
br = rng.uniform(0, 1, idx.size) ** 9 * 7 + 0.10
np.add.at(pt.reshape(-1, 3), idx, (br[:, None] * np.array([0.72, 0.86, 1.25])).astype(np.float32))
h = np.zeros((N, N), np.float32); q = np.clip(np.searchsorted(cd, rng.uniform(0, 1, 900)) * 16, 0, N * N - 1); h.ravel()[q] = rng.uniform(0.2, 1, 900) ** 2
out += np.stack([ndimage.gaussian_filter(pt[..., c], 0.8) for c in range(3)], -1) * 0.9 + ndimage.gaussian_filter(h, 4.0)[..., None] * np.array([26, 5, 9], np.float32)
out *= (1 + 0.16 * fine * disk)[..., None]
Image.fromarray((np.clip(out, 0, 1) ** (1 / 2.2) * 255 + 0.5).astype(np.uint8)).save(os.path.join(OUT, "m31.jpg"), quality=93)
Image.fromarray((np.clip(dust * 0.55, 0, 1) * 255 + 0.5).astype(np.uint8)).save(os.path.join(OUT, "m31_dust.jpg"), quality=92)
