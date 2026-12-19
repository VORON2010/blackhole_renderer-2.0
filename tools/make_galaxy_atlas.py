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

# файл, вырезка (x0, y0, x1, y1 в долях кадра), тип: "g" - галактика (звёзды чистим),
# "f" - поле (скопление, туманность во весь кадр: звёзды оставляем, край шире),
# "n" - как "f", но фон не вычитаем: тёмная туманность видна только на светлом фоне
# Слои 0-23 - галактики для случайного неба, дальше - отдельные объекты на своих местах.
items = [
    ("heic0506a.jpg", None, "g"),             # 0 M51
    ("heic0602a.jpg", None, "g"),             # 1 M101
    ("heic0604a.jpg", None, "g"),             # 2 M82, неправильная со вспышкой звездообразования
    ("heic0615a.jpg", None, "g"),             # 3 Антенны, слияние
    ("heic0710a.jpg", None, "g"),             # 4 NGC 4603
    ("heic1107a.jpg", None, "g"),             # 5 Arp 273
    ("c/heic1709a.jpg", None, "g"),           # 6 NGC 4302 ребром и NGC 4298
    ("opo0328a.jpg", None, "g"),              # 7 Сомбреро
    ("b/opo0501a.jpg", None, "g"),            # 8 NGC 1300, перемычка
    ("b/heic1302a.jpg", None, "e"),           # 9 M106
    ("heic0817a.jpg", None, "g"),             # 10 NGC 1275
    ("d/opo0221a.jpg", None, "g"),            # 11 объект Хога
    ("d/heic0912a.jpg", None, "g"),           # 12 NGC 2623, слияние
    ("d/potw1035a.jpg", None, "g"),           # 13 спираль
    ("d/heic1104a.jpg", None, "e"),           # 14 NGC 2841
    ("d/heic1208a.jpg", None, "g"),           # 15 NGC 3314, две галактики одна за другой
    ("d/x_opo0404a.jpg", None, "g"),            # 16 Чёрный Глаз M64
    ("d/h_heic0710b.jpg", None, "g"),         # 17 M81
    ("d/h_potw1736a.jpg", None, "g"),         # 18 спираль под углом
    ("d/h_potw1931a.jpg", None, "g"),         # 19 взаимодействующая пара
    ("d/h_potw1411a.jpg", None, "g"),         # 20 ребром с пылью
    ("b/heic0905a.jpg", None, "e"),           # 21 NGC 7049, линзовидная
    ("b/heic1602a.jpg", (0.3, 0.33, 0.74, 0.91), "e"),   # 22 эллиптическая
    ("d/w_weic2208a.jpg", None, "g"),         # 23 Квинтет Стефана (Уэбб)
    ("c/m31_3840.jpg", (0.12, 0.08, 0.88, 0.92), "g"),   # 24 Андромеда
    ("c/heic1317a_large.jpg", (0.2, 0.18, 0.8, 0.82), "f"),  # 25 скопление Abell 2744
    ("d/eso1424a.jpg", None, "g"),            # 26 Треугольник M33
    ("d/e_eso0903a.jpg", (0.15, 0.15, 0.85, 0.85), "f"),  # 27 Центавр A с радиолепестками
    ("d/heic0515a.jpg", None, "f"),           # 28 Крабовидная
    ("d/eso0202a.jpg", None, "n"),            # 29 Конская Голова
    ("d/eso1250a.jpg", None, "f"),            # 30 Карина
    ("d/heic1501a.jpg", None, "n"),           # 31 Столпы Творения
    ("d/heic0601a.jpg", None, "f"),           # 32 Орион
    ("d/eso0907a.jpg", None, "f"),            # 33 Улитка
    ("d/heic1310a.jpg", None, "f"),           # 34 Кольцо M57
    ("d/heic0414a.jpg", None, "f"),           # 35 Кошачий Глаз
    ("d/heic1520a.jpg", None, "f"),           # 36 Вуаль
    ("d/k_heic0711a.jpg", None, "g"),         # 37 NGC 4449, неправильная
    ("d/k_opo0509a.jpg", None, "g"),          # 38 NGC 1427A, неправильная
    ("d/k_opo0838a.jpg", None, "g"),          # 39 NGC 1569, неправильная со вспышкой
    ("d/k_potw1036a.jpg", (0.3, 0.0, 1.0, 1.0), "g"),   # 40 Колесо Телеги
    ("d/k_opo1247a.jpg", None, "f"),          # 41 Геркулес A, радиоджеты
    ("d/k_potw1346a.jpg", (0.3, 0.3, 0.7, 0.7), "f"),   # 42 квазар 3C 273
    ("d/k_heic0815j.jpg", None, "f"),         # 43 M87: радио, рентген и свет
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
for f, crop, kind in items:
    clean = kind in ("g", "e")
    im = Image.open(SRC + "/" + f).convert("RGB")
    W, H = im.size
    if crop:
        im = im.crop((int(crop[0] * W), int(crop[1] * H), int(crop[2] * W), int(crop[3] * H)))
        W, H = im.size
    # края кадра растушёвываем, иначе обрезанная галактика даёт прямую кромку
    arr = np.asarray(im).astype(np.float64)
    fe = 0.01 if kind == "e" else (0.16 if clean else 0.08)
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
    if kind == "e":
        # гладкое гало выходит за кадр: вычитаем его уровень у края и гасим кругом
        ring = (r > 0.85) & (r < 0.95)
        bg = np.percentile(a[ring], 92, axis=0) / 1.3
    if kind == "n":
        bg = np.zeros(3)
    a = np.clip(a - (bg * 1.3 + 0.002 if clean else bg * 0.6), 0, None)
    if kind in ("f", "n"):
        # край неровный: идеальный круг выглядит как виньетка объектива
        rng = np.random.default_rng(len(tiles) + 7)
        nz = ndimage.gaussian_filter(rng.standard_normal((N, N)), N / 10)
        nz /= np.abs(nz).max() + 1e-9
        rr = r * (1.0 + 0.22 * nz)
        fade = np.clip((1.0 - rr) / 0.5, 0, 1)
    else:
        fade = np.clip((1.0 - r) / (0.4 if kind == "e" else 0.15), 0, 1)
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
