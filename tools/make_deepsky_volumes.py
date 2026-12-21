# Объёмы известных туманностей и галактик по снимкам из assets/sky/galaxies.jpg.
#
# Для каждого объекта строится поле S(x, y, z): как свет одного пикселя снимка
# распределён по глубине. По каждому столбику интеграл S по z равен единице, поэтому
# с точки съёмки рендер даёт ровно снимок, а форма в глубину берётся из модели:
#  - «луковица» по яркости: каждый уровень яркости получает свою толщину, равную
#    половине ширины области этого уровня на снимке (дистанционное преобразование).
#    Узкое (волокна, столбы, струи) становится круглыми трубками, широкое - толстым слоем;
#  - средняя поверхность по известной геометрии: чаша Ориона и Карины за звёздами,
#    изогнутый лист Вуали, оболочки планетарных туманностей, вытянутый эллипсоид Краба.
#
# Выход: assets/sky/volumes/<имя>.jpg
#   заголовок: 4 x int32 (N, N, D, число объектов), затем float16 [объект][z][строка][столбец]
#   строка 0 - верх снимка, z от -1 (к Земле) до +1, единица - радиус объекта.
#
# python tools/make_deepsky_volumes.py

import os
import sys
import numpy as np
from PIL import Image
from scipy import ndimage

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ATLAS = os.path.join(ROOT, "assets", "sky", "galaxies.jpg")
OUT = os.path.join(ROOT, "assets", "sky", "volumes")

N = 160          # по снимку
D = 160           # по глубине
PH_S = 1.2       # снимок занимает |x|,|y| < 1/PH_S радиуса (как в DeepSky.glsl)
QMAX = 1.0 / PH_S

# порядок слотов должен совпадать с SkyObjects.h (поле slot)
OBJECTS = [
    ("crab", 28),
    ("horse", 29),
    ("carina", 30),
    ("pillars", 31),
    ("orion", 32),
    ("helix", 33),
    ("ring", 34),
    ("cat", 35),
    ("veil", 36),
    ("cena", 27),
    ("herca", 41),
    ("qso", 42),
    ("m87", 43),
    ("n4449", 37),
    ("n1427a", 38),
]

rng = np.random.default_rng(7)
qs = (np.arange(N) + 0.5) / N * 2.0 - 1.0          # uv снимка
qx = qs[None, :] * QMAX                              # x вправо
qy = -qs[:, None] * QMAX                             # y вверх (строка 0 - верх)
zs = ((np.arange(D) + 0.5) / D * 2.0 - 1.0) * QMAX
dz = 2.0 * QMAX / D
PX = 2.0 * QMAX / N                                  # пиксель в единицах радиуса


def load_layer(layer):
    im = Image.open(ATLAS).convert("RGB")
    w = im.size[0]
    tile = im.crop((0, layer * w, w, (layer + 1) * w)).resize((N, N), Image.BOX)
    a = np.asarray(tile, dtype=np.float32) / 255.0
    lin = np.where(a <= 0.04045, a / 12.92, ((a + 0.055) / 1.055) ** 2.4)
    return lin @ np.array([0.2126, 0.7152, 0.0722], dtype=np.float32)


def noise3(sigma, seed):
    r = np.random.default_rng(seed).standard_normal((D, N, N)).astype(np.float32)
    r = ndimage.gaussian_filter(r, sigma, mode="wrap")
    return r / (r.std() + 1e-6)


def noise2(sigma, seed):
    r = np.random.default_rng(seed).standard_normal((N, N)).astype(np.float32)
    r = ndimage.gaussian_filter(r, sigma, mode="wrap")
    return r / (r.std() + 1e-6)


def normalize_columns(S):
    s = S.sum(axis=0) * dz
    return S / np.maximum(s, 1e-8)[None]


def gauss_col(Z, T):
    # [D, N, N]: нормированный по z гаусс со средним Z и шириной T (обе [N, N])
    x = (zs[:, None, None] - Z[None]) / T[None]
    return normalize_columns(np.exp(-x * x))


def onion(L, Z, k=0.75, tmin=0.03, tmax=0.55, clump=0.55, seed=1, spread=0.22):
    """Слои по яркости: у каждого своя толщина по ширине области на снимке.
    Z - средняя поверхность или список поверхностей (свет делится между ними поровну).
    spread - насколько отдельные структуры расходятся по глубине от поверхности."""
    Zs = Z if isinstance(Z, list) else [Z]
    Lb = ndimage.gaussian_filter(L, 0.8)
    top = np.percentile(Lb, 99.7) + 1e-6
    ts = top * np.array([0.0, 0.01, 0.03, 0.08, 0.18, 0.38, 0.7])
    S = np.zeros((D, N, N), np.float32)
    Lc = np.maximum(Lb, 1e-7)
    nz = noise3(2.5, seed)
    for i, t in enumerate(ts):
        t1 = ts[i + 1] if i + 1 < len(ts) else np.inf
        f = (np.clip(Lb, t, t1) - t) / Lc
        if f.max() <= 1e-5:
            continue
        mask = Lb > t
        dist = ndimage.distance_transform_edt(mask) * PX
        dist = ndimage.gaussian_filter(dist, 1.0)
        T = np.clip(k * dist, tmin, tmax)
        # у каждого уровня свой рельеф на масштабе его структур: волокна не в одной плоскости
        jit = spread * noise2(3.0 + 3.0 * i, seed * 31 + i)
        P = sum(gauss_col(Zi + jit, T) for Zi in Zs) / len(Zs)
        # толстым слоям - комки газа, тонким трубкам - нет
        w = np.clip((T - 0.08) / 0.25, 0.0, 1.0)[None]
        P = normalize_columns(P * np.maximum(0.0, 1.0 + clump * w * nz))
        S += f[None] * P
    # где снимок пустой - что угодно, лишь бы с единичной суммой
    S += 1e-4 * gauss_col(Zs[0], np.full((N, N), 0.3, np.float32))
    return normalize_columns(S)


def bright_center(L, sigma=6.0):
    b = ndimage.gaussian_filter(L, sigma)
    r, c = np.unravel_index(np.argmax(b), b.shape)
    return qs[c] * QMAX, -qs[r] * QMAX


def ring_radius(L):
    # радиус, где яркость по кольцу максимальна (для оболочек)
    rr = np.sqrt(qx ** 2 + qy ** 2)
    bins = np.linspace(0, QMAX, 40)
    idx = np.digitize(rr, bins)
    prof = np.array([L[idx == i].mean() if np.any(idx == i) else 0 for i in range(1, len(bins))])
    return bins[np.argmax(prof[3:]) + 3]


def shell(a, c, w, fill=0.0, axis_tilt=(0.0, 0.0)):
    X = qx[None] - axis_tilt[0] * zs[:, None, None]
    Y = qy[None] - axis_tilt[1] * zs[:, None, None]
    Zz = zs[:, None, None]
    rho = np.sqrt((X / a) ** 2 + (Y / a) ** 2 + (Zz / c) ** 2)
    return np.exp(-((rho - 1.0) / w) ** 2) + fill * np.exp(-rho * rho / 0.35)


def revolve(L, cx=0.0, cy=0.0, squash=1.0):
    """Шар: свет в точке берём со снимка на том же азимуте, но на радиусе |p|.
    Для круглых тел (эллиптические, оболочки) сбоку это тот же вид, что спереди."""
    Lb = ndimage.gaussian_filter(L, 1.0)
    X = (qx - cx)[None]; Y = (qy - cy)[None]
    rho = np.sqrt(X * X + Y * Y) + 1e-6
    r3 = np.sqrt(rho * rho + (zs[:, None, None] / squash) ** 2)
    sx = cx + X * r3 / rho; sy = cy + Y * r3 / rho
    col = (sx / QMAX + 1.0) * 0.5 * N - 0.5
    row = (-sy / QMAX + 1.0) * 0.5 * N - 0.5
    S = ndimage.map_coordinates(Lb, [row.ravel(), col.ravel()], order=1, mode="constant").reshape(D, N, N)
    return normalize_columns(np.maximum(S, 0.0) + 1e-9)


def build(name, L):
    Zflat = 0.12 * noise2(10.0, sum(map(ord, name)))
    if name == "orion":
        # фронт ионизации - вогнутая чаша за Трапецией, края загибаются к нам
        cx, cy = bright_center(L)
        r2 = (qx - cx) ** 2 + (qy - cy) ** 2
        Z = 0.3 - 0.9 * r2 + 0.08 * noise2(8.0, 11)
        return onion(L, Z, k=0.6, tmax=0.35)
    if name == "carina":
        cx, cy = bright_center(L, 10.0)
        r2 = (qx - cx) ** 2 + (qy - cy) ** 2
        Z = 0.2 - 0.6 * r2 + 0.12 * noise2(9.0, 12)
        return onion(L, Z, k=0.6, tmax=0.4)
    if name == "pillars":
        # столбы - круглые колонны: толщина = ширине, стоят в одной плоскости
        return onion(L, 0.06 * noise2(12.0, 13), k=0.95, tmax=0.4, clump=0.35, spread=0.12)
    if name == "horse":
        return onion(L, Zflat, k=0.8, tmax=0.45)
    if name == "veil":
        # волокна лежат на краю огромного пузыря: изогнутый лист
        u = (qx * 0.7 + qy * 0.7)           # поперёк дуги
        Z = 0.9 * (u + 0.1) ** 2 - 0.25 + 0.05 * noise2(8.0, 14)
        return onion(L, Z, k=0.7, tmax=0.2)
    if name in ("ring", "helix", "cat"):
        a = ring_radius(L)
        if name == "ring":
            sh = shell(a, a * 1.5, 0.22, fill=0.25)       # бочка, смотрим вдоль оси
        elif name == "helix":
            sh = shell(a, a * 0.75, 0.3, fill=0.2, axis_tilt=(0.25, 0.1))
        else:
            # Кошачий Глаз: вложенные сферические оболочки - вращение снимка честное
            cx, cy = bright_center(L, 3.0)
            rv = revolve(L, cx, cy)
            on = onion(L, np.zeros((N, N), np.float32), k=0.8, tmax=0.4, spread=0.1)
            return normalize_columns(0.7 * rv + 0.3 * on)
        sh = normalize_columns(sh * np.maximum(0.0, 1.0 + 0.4 * noise3(2.0, 21)))
        c = {"ring": 1.5, "helix": 0.75}.get(name, 1.0) * a
        h = c * np.sqrt(np.clip(1.0 - (qx ** 2 + qy ** 2) / (a * a), 0.0, 1.0))
        on = onion(L, [h, -h], k=0.6, tmax=0.35, spread=0.08)
        return normalize_columns(0.5 * sh + 0.5 * on)
    if name == "crab":
        # вытянутый эллипсоид: внутри синхротронный туман, по краю клетка волокон
        w = L / L.sum()
        mx, my = (w * qx).sum(), (w * qy).sum()
        cxx = (w * (qx - mx) ** 2).sum(); cyy = (w * (qy - my) ** 2).sum(); cxy = (w * (qx - mx) * (qy - my)).sum()
        ev, evec = np.linalg.eigh([[cxx, cxy], [cxy, cyy]])
        a1, a0 = 2.2 * np.sqrt(ev[1]), 2.2 * np.sqrt(ev[0])
        e1 = evec[:, 1]
        U = ((qx - mx) * e1[0] + (qy - my) * e1[1])[None]
        V = (-(qx - mx) * e1[1] + (qy - my) * e1[0])[None]
        Zz = zs[:, None, None]
        rho = np.sqrt((U / a1) ** 2 + (V / a0) ** 2 + (Zz / a0) ** 2)
        cage = np.exp(-((rho - 0.85) / 0.25) ** 2) * (0.4 + np.abs(noise3(1.6, 31))) + 0.25 * (rho < 1.0)
        h = 0.85 * a0 * np.sqrt(np.clip(1.0 - (U[0] / a1) ** 2 - (V[0] / a0) ** 2, 0.0, 1.0))
        on = onion(L, [h, -h], k=0.6, tmax=0.35, spread=0.1)
        return normalize_columns(0.5 * normalize_columns(cage) + 0.5 * on)
    # эллиптические и квазар: широкое тело само становится эллипсоидом, струи - трубками
    if name == "herca":
        # две далёкие лопасти и струи: не шар, только слои
        return onion(L, 0.05 * noise2(10.0, 41), k=0.9, tmax=0.5, clump=0.3, spread=0.1)
    cx, cy = bright_center(L, 4.0)
    rv = revolve(L, cx, cy, squash=0.8 if name == "cena" else 1.0)
    on = onion(L, np.zeros((N, N), np.float32), k=0.9, tmax=0.7, clump=0.2, spread=0.05)
    return normalize_columns(0.6 * rv + 0.4 * on)


def inv_tone(y):
    """Обратная к тонмаппингу сцены (InvTone в BufferA.glsl): свет, который на экране даст снимок."""
    y = np.clip(y, 0, 0.97)
    c = y ** (2.2 / 0.7) / 1.01
    c = c ** (1 / np.array([1.3, 1.2, 1.0], np.float32))
    c = 0.5 - np.sin(np.arcsin(np.clip(1 - 2 * c, -1, 1)) / 3)
    c = c ** 1.5
    c = c / np.maximum(1 - c, 1e-3)
    return (c ** (1 / 1.5)).astype(np.float32)


# туманности из газа: глубина по размеру деталей. Остальные (эллиптические, струи) - build()
GAS = ("crab", "horse", "carina", "pillars", "orion", "veil", "ring", "helix", "cat", "n4449", "n1427a")


def disc(r):
    k = np.arange(-r, r + 1)
    return (k[:, None] ** 2 + k[None] ** 2) <= r * r + 0.5


def middle(name, L, rgb):
    """Средняя поверхность облака и полутолщина оболочки (0 - оболочки нет)."""
    cx, cy = bright_center(L, 8.0)
    r2 = (qx - cx) ** 2 + (qy - cy) ** 2
    zero = np.zeros((N, N), np.float32)
    if name == "orion":
        return 0.28 - 0.8 * np.minimum(r2, 0.8), zero          # чаша, края загнуты к нам
    if name == "carina":
        return 0.2 - 0.6 * np.minimum(r2, 0.8), zero
    if name == "veil":
        return 0.9 * ((qx + qy) * 0.7 + 0.1) ** 2 - 0.25, zero   # край огромного пузыря
    if name in ("pillars", "horse"):
        # тёмное облако стоит перед светящимся фоном
        b = rgb[..., 2] - 0.6 * rgb[..., 0] if name == "pillars" else L
        b = ndimage.gaussian_filter(b, 2.5)
        lo, hi = np.percentile(b, [25, 80])
        m = np.clip((b - lo) / (hi - lo + 1e-6), 0, 1)
        return -0.18 + 0.5 * m * m * (3 - 2 * m), zero
    if name == "crab":
        rho2 = (qx / 0.78) ** 2 + (qy / 0.62) ** 2
        return zero, 0.40 * np.sqrt(np.clip(1.0 - rho2, 0.0, 1.0))
    if name in ("n4449", "n1427a"):
        # неправильные галактики - толстые рваные облака звёзд
        return 0.14 * noise2(16.0, 77), 0.16 * np.sqrt(np.clip(1.0 - r2 / 0.6, 0.0, 1.0))
    a = ring_radius(L)
    c = {"ring": 1.5, "helix": 0.75, "cat": 1.0}[name] * a
    return zero, c * np.sqrt(np.clip(1.0 - (qx ** 2 + qy ** 2) / (1.3 * a * a), 0.0, 1.0))


def ridges(sigma, seed, w):
    """Трёхмерные волокна и плёнки: там, где гладкий шум проходит через ноль."""
    n = noise3(sigma, seed)
    return np.exp(-(n / w) ** 2)


def gas(name, L, F, edge):
    """Снимок делится на две части. Мелкие детали (уже 12 точек) шейдер берёт с самого
    снимка в полном разрешении и кладёт на две изогнутые поверхности внутри облака
    (карты глубины - в служебных слоях). Широкое свечение - облако из трёхмерных волокон:
    сумма вдоль луча съёмки равна снимку, а сбоку видны свои волокна, а не полосы."""
    seed = sum(map(ord, name))
    Z, H = middle(name, L, F / (F.max() + 1e-6))
    wave = lambda sg, k: noise2(sg, seed * 7 + k)
    # поверхности пологие: иначе снимок на них растянется в глубину
    Z1 = Z - H - 0.05 + 0.07 * wave(22.0, 1)
    Z2 = Z + H + 0.09 + 0.07 * wave(22.0, 2)
    Z1, Z2 = (np.clip(ndimage.gaussian_filter(q, 4.0), -0.62, 0.62) for q in (Z1, Z2))
    side = np.clip(0.5 + 1.1 * wave(9.0, 3), 0, 1)

    def broad_of(r):
        o = np.stack([ndimage.grey_opening(F[..., c], footprint=disc(r)) for c in range(3)], -1)
        return np.minimum(ndimage.gaussian_filter(o, (r * 0.45, r * 0.45, 0)), F)
    B1 = broad_of(3)
    warp = 0.10 * noise3(9.0, seed + 5)
    fil = 0.28 + 0.75 * ridges(8.0, seed + 11, 0.55) * (0.4 + ridges(3.4, seed + 12, 0.6)) + 0.3 * ridges(1.8, seed + 13, 0.5)
    fil *= np.exp(0.5 * noise3(13.0, seed + 14) + 0.3 * noise3(5.0, seed + 15))
    # тело облака заполнено целиком: рваный эллипсоид, с любой стороны похожий на вид спереди
    w = F.sum(-1) + 1e-6
    w = w / w.sum()
    mx, my = (w * qx).sum(), (w * qy).sum()
    rad = 1.9 * np.sqrt((w * ((qx - mx) ** 2 + (qy - my) ** 2)).sum() / 2)      # видимый радиус
    dep = {"veil": 0.45, "helix": 0.85, "ring": 1.2, "n4449": 0.7, "n1427a": 0.6}.get(name, 0.9) * rad
    zz = zs[:, None, None]
    Zm = np.clip(ndimage.gaussian_filter(0.5 * (Z1 + Z2), 10.0), -0.3, 0.3) * 0.6
    ro = np.sqrt(((qx - mx) ** 2 + (qy - my) ** 2)[None] * 0.55 / rad ** 2 + ((zz - Zm) / dep) ** 2) + warp * 2.2
    body = np.clip((1.12 - ro) / 0.55, 0, 1)
    body = body * body * (3 - 2 * body)
    if name in ("ring", "helix", "cat", "crab"):
        body *= 0.45 + 0.75 * np.exp(-((ro - 0.72) / 0.24) ** 2)                   # к стенкам плотнее, но и внутри дымка
    P = body * fil + 1e-6
    # цвет и узор снимка в глубине смещаются турбулентностью: столбики не тянутся полосами
    dxv = 13.0 * noise3(8.0, seed + 21) + 5.0 * noise3(3.0, seed + 22)
    dyv = 13.0 * noise3(8.0, seed + 23) + 5.0 * noise3(3.0, seed + 24)
    rr_, cc_ = np.meshgrid(np.arange(N), np.arange(N), indexing="ij")
    at = [np.clip(rr_[None] + dyv, 0, N - 1).ravel(), np.clip(cc_[None] + dxv, 0, N - 1).ravel()]
    V = np.zeros((D, N, N, 3), np.float32)
    for ch in range(3):
        soft = ndimage.gaussian_filter(B1[..., ch], 1.2)
        g = P * (ndimage.map_coordinates(soft, at, order=1).reshape(D, N, N) + 0.02 * soft.max())
        # сумма вдоль луча съёмки обязана быть снимком
        V[..., ch] = g * (B1[..., ch] / np.maximum(g.sum(0) * dz, 1e-7))[None]
    return V, B1, Z1, Z2, side


META = 3          # служебные слои в начале объёма: глубины, широкое свечение, край
BMAX = 6.0


def volume(name, layer):
    """Цветной объём [z][строка][столбец][rgb]: сумма вдоль луча съёмки - ровно снимок."""
    im = Image.open(ATLAS).convert("RGB")
    w = im.size[0]
    a = np.asarray(im.crop((0, layer * w, w, (layer + 1) * w)).resize((N, N), Image.BOX), np.float32) / 255
    a = np.maximum(a - 0.012, 0)
    lum = (a @ np.array([0.3, 0.55, 0.15], np.float32))[..., None]
    F = inv_tone(np.maximum(lum + (a - lum) * 0.85, 0) * 0.8)
    seed = sum(map(ord, name))
    rr = np.sqrt(qx ** 2 + qy ** 2) / QMAX
    meta = np.zeros((META, N, N, 3), np.float32)
    if name in GAS:
        # рваный край вместо рамки снимка
        k = 0.0 if name in ("ring", "helix", "cat", "crab") else 1.0
        e = np.clip((1.0 - rr - k * (0.10 * noise2(9.0, seed) + 0.04 * noise2(3.0, seed + 1))) / (0.12 + 0.2 * k), 0, 1)
        if name == "n4449":
            # снимок обрезан кадром: край гасим по рваному эллипсу
            q = np.sqrt((qx / 0.66) ** 2 + (qy / 0.40) ** 2) + 0.16 * noise2(10.0, seed + 3) + 0.07 * noise2(3.0, seed + 4)
            e *= np.clip((1.15 - q) / 0.6, 0, 1)
        e = e * e * (3 - 2 * e)
        F = F * e[..., None]
        V, B1, Z1, Z2, side = gas(name, load_layer(layer), F, e)
        meta[0] = np.stack([Z1 * 0.5 / QMAX + 0.5, Z2 * 0.5 / QMAX + 0.5, side], -1)
        meta[1] = np.clip(B1 / BMAX, 0, 1) ** (1 / 3)
        meta[2] = np.stack([e, e * 0, e * 0], -1)
    else:
        V = build(name, load_layer(layer))[..., None] * F[None]
    m = float(np.percentile(V.max(axis=3), 99.98))
    V = np.clip(V / m, 0, 1) ** (1 / 3)
    V[:META] = meta
    return V, m


def main():
    names = sys.argv[1:]
    os.makedirs(OUT, exist_ok=True)
    for name, layer in OBJECTS:
        if names and name not in names:
            continue
        E, m = volume(name, layer)
        C = 13                                  # 160 слоёв мозаикой 13 x 13
        big = np.zeros((C * N, C * N, 3), np.uint8)
        for k in range(D):
            big[k // C * N:(k // C + 1) * N, k % C * N:(k % C + 1) * N] = E[k] * 255 + 0.5
        Image.fromarray(big).save(os.path.join(OUT, name + ".jpg"), quality=93, subsampling=0)
        print(f"{name} {m:.4f}", flush=True)


if __name__ == "__main__":
    sys.exit(main())
