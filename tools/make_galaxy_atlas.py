# Атлас галактик для процедурного неба: квадраты N x N друг под другом.
# python make_galaxy_atlas.py ПАПКА_СО_СНИМКАМИ galaxies.jpg preview.png
# Звёзды переднего плана убираются, фон вычитается, края растушёвываются.
# Порядок слоёв важен: шейдер берёт 0-10 для обычных галактик, 11 - Андромеда, 12 - скопление.
import sys, numpy as np
from PIL import Image
from scipy import ndimage

SRC, OUT, PREV = sys.argv[1], sys.argv[2], sys.argv[3]
N = 1024
Image.MAX_IMAGE_PIXELS = None

# файл, вырезка (x0, y0, x1, y1 в долях кадра), чистить ли звёзды
items = [
    ("heic0506a.jpg", None, True),            # M51
    ("heic0602a.jpg", None, True),            # M101
    ("heic0604a.jpg", None, True),            # M82
    ("heic0615a.jpg", None, True),            # Антенны
    ("heic0710a.jpg", None, True),            # NGC 4603
    ("heic1107a.jpg", None, True),            # Arp 273
    ("c/heic1709a.jpg", None, True),          # NGC 4302 ребром и NGC 4298
    ("opo0328a.jpg", None, True),             # Сомбреро
    ("b/opo0501a.jpg", None, True),           # NGC 1300
    ("b/heic1302a.jpg", None, True),          # M106
    ("heic0817a.jpg", None, True),            # NGC 1275
    ("c/m31_3840.jpg", (0.12, 0.08, 0.88, 0.92), True),   # Андромеда
    ("c/heic1317a_large.jpg", (0.2, 0.18, 0.8, 0.82), False),  # скопление Abell 2744
]


def to_lin(a):
    return np.where(a <= 0.04045, a / 12.92, ((a + 0.055) / 1.055) ** 2.4)


def to_srgb(a):
    a = np.clip(a, 0, 1)
    return np.where(a <= 0.0031308, a * 12.92, 1.055 * a ** (1 / 2.4) - 0.055)


def unstar(a, size_big, thr_big, fine):
    L = a.mean(axis=2)
    med = ndimage.median_filter(L, size=size_big)
    peak = (L - med) > np.maximum(thr_big, 0.35 * med)
    lab, n = ndimage.label(ndimage.binary_dilation(peak, iterations=2))
    if n:
        sizes = ndimage.sum(np.ones_like(L), lab, range(1, n + 1))
        keep = np.zeros(n + 1, bool)
        keep[1:] = sizes < 0.0006 * L.size
        mask = keep[lab]
        for c in range(3):
            a[:, :, c] = np.where(mask, ndimage.median_filter(a[:, :, c], size=size_big + 4), a[:, :, c])
    if fine:
        # слабые звёзды - только на тёмном фоне, чтобы не стереть узлы в рукавах
        L = a.mean(axis=2)
        med = ndimage.median_filter(L, size=7)
        faint = ((L - med) > np.maximum(0.004, 0.25 * med)) & (med < 0.01)
        faint = ndimage.binary_dilation(faint, iterations=1)
        for c in range(3):
            a[:, :, c] = np.where(faint, ndimage.median_filter(a[:, :, c], size=7), a[:, :, c])
    return a


tiles = []
for f, crop, clean in items:
    im = Image.open(SRC + "/" + f).convert("RGB")
    W, H = im.size
    if crop:
        im = im.crop((int(crop[0] * W), int(crop[1] * H), int(crop[2] * W), int(crop[3] * H)))
        W, H = im.size
    # края кадра растушёвываем, иначе обрезанная галактика даёт прямую кромку
    arr = np.asarray(im).astype(np.float64)
    fe = 0.16 if clean else 0.08
    ex = np.minimum(np.arange(W), np.arange(W)[::-1]) / (fe * W)
    ey = np.minimum(np.arange(H), np.arange(H)[::-1]) / (fe * H)
    m = np.clip(np.minimum(ex[None, :], ey[:, None]), 0, 1)
    arr = arr * (m * m * (3 - 2 * m))[:, :, None]
    S = max(W, H)
    sq = Image.new("RGB", (S, S), (0, 0, 0))
    sq.paste(Image.fromarray(arr.astype(np.uint8)), ((S - W) // 2, (S - H) // 2))
    a = to_lin(np.asarray(sq.resize((N, N), Image.LANCZOS)).astype(np.float64) / 255.0)
    if clean:
        a = unstar(a, 13, 0.06, True)
    yy, xx = np.mgrid[0:N, 0:N]
    r = np.hypot(xx - N / 2 + 0.5, yy - N / 2 + 0.5) / (N / 2)
    # фон - по краю кадра, где есть данные
    edge = (r > 0.7) & (a.mean(axis=2) > 1e-4)
    bg = np.percentile(a[edge], 40, axis=0) if edge.any() else np.zeros(3)
    a = np.clip(a - (bg * 1.3 + 0.002 if clean else bg * 0.6), 0, None)
    fade = np.clip((1.0 - r) / (0.15 if clean else 0.35), 0, 1)
    a *= (fade * fade * (3 - 2 * fade))[:, :, None]
    tiles.append(a)
    print(f, "ok")

atlas = np.concatenate(tiles, axis=0)
Image.fromarray((to_srgb(atlas) * 255 + 0.5).astype(np.uint8)).save(OUT, quality=92)
cols, T = 5, 240
prev = Image.new("RGB", (cols * T, ((len(tiles) + cols - 1) // cols) * T))
for i, t in enumerate(tiles):
    prev.paste(Image.fromarray((to_srgb(t) * 255).astype(np.uint8)).resize((T, T)), ((i % cols) * T, (i // cols) * T))
prev.save(PREV)
print(len(tiles), atlas.shape)
