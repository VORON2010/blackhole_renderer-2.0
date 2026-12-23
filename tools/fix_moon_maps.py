# Доводка карт спутников: python tools/fix_moon_maps.py папка_с_исходными_картами имя ...
#   triton, pluto - полушария, которые аппараты сняли издалека или не видели, на карте размыты
#                   в пятна. Крупная раскладка остаётся, край ломается, мелочь достраивается шумом.
#   rhea ...      - тени впечатаны в снимок и спорят с нашей звездой: приглушаем мелкий контраст.
#   io            - у полюсов снимок растянут в полосы: сглаживаем вдоль долготы.
import os
import sys
import numpy as np
from PIL import Image
from scipy import ndimage

SRC = sys.argv[1]
OUT = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "assets", "planets", "moons")
W, H = 4096, 2048
lon = (np.arange(W, dtype=np.float32) + 0.5) / W * 2 * np.pi
lat = np.pi / 2 - (np.arange(H, dtype=np.float32) + 0.5) / H * np.pi
P = np.stack([np.cos(lat)[:, None] * np.cos(lon)[None], np.repeat(np.sin(lat)[:, None], W, 1), np.cos(lat)[:, None] * np.sin(lon)[None]])


def noise(p, seed):
    g = np.random.default_rng(seed).uniform(-1, 1, (64, 64, 64)).astype(np.float32)
    i = np.floor(p); f = p - i; f = f * f * (3 - 2 * f)
    return ndimage.map_coordinates(g, i + f, order=1, mode="grid-wrap")


def fbm(p, seed, n):
    return sum(noise(p * 2.03 ** k + 7.3 * k + 32, seed + k) * 0.55 ** k for k in range(n))


def sm(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1); return t * t * (3 - 2 * t)


def look(im, p):
    p = p / np.linalg.norm(p, axis=0)
    u = (np.arctan2(p[2], p[0]) % (2 * np.pi)) / (2 * np.pi) * W - 0.5; v = (0.5 - np.arcsin(np.clip(p[1], -1, 1)) / np.pi) * H - 0.5
    return np.stack([ndimage.map_coordinates(im[..., c], [np.clip(v, 0, H - 1), u], order=1, mode="grid-wrap") for c in range(3)], -1)


def blur(im, s):
    return np.stack([ndimage.gaussian_filter(im[..., c], s, mode=("nearest", "wrap")) for c in range(3)], -1)


for name in sys.argv[2:]:
    im = (np.asarray(Image.open(os.path.join(SRC, name + ".jpg")).convert("RGB"), np.float32) / 255) ** 2.2
    if name in ("triton", "pluto"):
        u = (np.arange(W) / W)[None]; v = (np.arange(H) / H)[:, None]
        jag = 0.03 * fbm(P * 5, 5, 4)
        if name == "triton":
            seen = sm(0.27, 0.32, u + jag) * sm(0.70, 0.64, u + jag) * sm(0.10, 0.2, v) * sm(0.90, 0.82, v)
        else:
            seen = np.maximum(sm(0.66, 0.74, u + jag), sm(0.14, 0.06, u + jag)) * sm(0.70, 0.64, v + jag)
        w = np.stack([fbm(P * 4, 20 + 10 * k, 6) for k in range(3)])
        far = look(blur(im, 10), P + 0.075 * w)
        a = fbm(P * 9 + 0.9 * w, 60, 8)
        pit = np.abs(fbm(P * 17 + 0.8 * w, 80, 4)); fine = fbm(P * 60, 95, 5)
        h = 1.2 * sm(0.0, 0.35, pit) + 0.35 * fine                        # ячейки "дынной корки"
        if name == "pluto":
            h = 0.5 * a + 0.4 * fine
        # тот же лёгкий боковой свет, что впечатан в снятую половину
        hs = ndimage.gaussian_filter(h, 0.8); sh = np.clip((np.roll(hs, 3, 1) - np.roll(hs, -3, 1)) * 0.35, -0.16, 0.16)
        k = np.exp(0.26 * a) * (1 + sh) * (1 - 0.13 * sm(0.10, 0.0, pit))
        im = im * seen[..., None] + np.clip(far * k[..., None], 0, 1) * (1 - seen[..., None])
    elif name == "io":
        pole = sm(0.72, 0.90, np.abs(P[1]))[..., None]
        im = im * (1 - pole) + look(blur(im, 5), P + 0.05 * np.stack([fbm(P * 5, 20 + 10 * k, 6) for k in range(3)])) * np.exp(0.22 * fbm(P * 14, 70, 7))[..., None] * pole
    else:
        L = im @ np.array([0.3, 0.55, 0.15], np.float32); m = ndimage.gaussian_filter(L, 22, mode=("nearest", "wrap"))
        r = np.clip(L / np.maximum(m, 1e-3), 0.05, 6)
        im = im * (r ** -0.52)[..., None]
    Image.fromarray((np.clip(im, 0, 1) ** (1 / 2.2) * 255 + 0.5).astype(np.uint8)).save(os.path.join(OUT, name + ".jpg"), quality=94)
    print(name, flush=True)
