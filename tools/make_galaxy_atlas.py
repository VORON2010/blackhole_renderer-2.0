# Атлас галактик из снимков: вырезка, убрать звёзды переднего плана, вычесть фон, мягкий край.
import sys, numpy as np
from PIL import Image
from scipy import ndimage
SRC = sys.argv[1]; OUT = sys.argv[2]; PREV = sys.argv[3]
N = 512
# файл, (cx, cy, half) в долях ширины/высоты исходника, поворот (градусы)
items = [
 "heic0506a.jpg",     # M51
 "heic0602a.jpg",     # M101
 "heic0604a.jpg",     # M82
 "heic0615a.jpg",     # Антенны
 "heic0710a.jpg",     # NGC 4603
 "heic1107a.jpg",     # Arp 273
 "heic1308a.jpg",     # NGC 6872? спираль
 "opo0328a.jpg",      # Сомбреро
 "b/opo0501a.jpg",    # NGC 1300
 "b/heic1302a.jpg",   # M106
 "heic0817a.jpg",     # NGC 1275
 "b/m31.jpg",         # Андромеда
 "b/heic1106a.jpg",   # скопление Abell 383
]
def to_lin(a): return np.where(a <= 0.04045, a / 12.92, ((a + 0.055) / 1.055) ** 2.4)
def to_srgb(a): a = np.clip(a, 0, 1); return np.where(a <= 0.0031308, a * 12.92, 1.055 * a ** (1 / 2.4) - 0.055)
tiles = []
for f in items:
    im = Image.open(SRC + "/" + f).convert("RGB")
    W, H = im.size
    # снимок целиком, дополненный до квадрата чёрным (без обрезки галактики)
    S = max(W, H)
    # края исходного кадра растушёвываем, иначе обрезанная галактика даёт прямую кромку
    arr = np.asarray(im).astype(np.float64)
    ex = np.minimum(np.arange(W), np.arange(W)[::-1]) / (0.16 * W)
    ey = np.minimum(np.arange(H), np.arange(H)[::-1]) / (0.16 * H)
    m = np.clip(np.minimum(ex[None, :], ey[:, None]), 0, 1)
    arr = arr * (m * m * (3 - 2 * m))[:, :, None]
    im = Image.fromarray(arr.astype(np.uint8))
    sq = Image.new("RGB", (S, S), (0, 0, 0))
    sq.paste(im, ((S - W) // 2, (S - H) // 2))
    im = sq.resize((N, N), Image.LANCZOS)
    a = to_lin(np.asarray(im).astype(np.float64) / 255.0)
    L = a.mean(axis=2)
    # звёзды: маленькие яркие точки над окрестностью (галактика - гладкая на этом масштабе)
    med = ndimage.median_filter(L, size=9)
    peak = (L - med) > np.maximum(0.06, 0.35 * med)
    lab, n = ndimage.label(ndimage.binary_dilation(peak, iterations=2))
    sizes = ndimage.sum(np.ones_like(L), lab, range(1, n + 1))
    small = np.zeros_like(peak)
    for i, s in enumerate(sizes):
        if s < 140: small |= lab == (i + 1)
    for c in range(3):
        mc = ndimage.median_filter(a[:, :, c], size=11)
        a[:, :, c] = np.where(small, mc, a[:, :, c])
    # второй проход: слабые звёзды фона (одиночные точки чуть ярче соседей)
    L = a.mean(axis=2)
    med = ndimage.median_filter(L, size=5)
    faint = ndimage.binary_dilation((L - med) > np.maximum(0.004, 0.25 * med), iterations=1)
    for c in range(3):
        mc = ndimage.median_filter(a[:, :, c], size=5)
        a[:, :, c] = np.where(faint, mc, a[:, :, c])
    # фон: по краю кадра
    yy, xx = np.mgrid[0:N, 0:N]
    r = np.hypot(xx - N / 2 + 0.5, yy - N / 2 + 0.5) / (N / 2)
    edge = (r > 0.7) & (a.mean(axis=2) > 1e-4)
    bg = np.percentile(a[edge], 40, axis=0)
    a = np.clip(a - bg * 1.3 - 0.002, 0, None)
    # мягкий край
    fade = np.clip((1.0 - r) / 0.15, 0, 1); fade = fade * fade * (3 - 2 * fade)
    a *= fade[:, :, None]
    tiles.append(a)
atlas = np.concatenate(tiles, axis=0)
Image.fromarray((to_srgb(atlas) * 255 + 0.5).astype(np.uint8)).save(OUT, quality=93)
# просмотр сеткой
cols = 5; T = 220
prev = Image.new("RGB", (cols * T, ((len(tiles) + cols - 1) // cols) * T))
for i, t in enumerate(tiles):
    prev.paste(Image.fromarray((to_srgb(t) * 255).astype(np.uint8)).resize((T, T)), ((i % cols) * T, (i // cols) * T))
prev.save(PREV)
print(len(tiles), atlas.shape)
