# Трёхмерные туманности без снимков: плотность газа и пыли задана формой и турбулентностью,
# свет звезды гаснет в пыли, газ светится там, куда дошёл ультрафиолет. Форма честная,
# поэтому с любой стороны это один и тот же объект.
#
# Выход: assets/sky/volumes/<имя>.jpg (свечение, кубический корень) и <имя>_d.jpg (пыль),
# 224 слоя мозаикой 15 x 15. Порядок имён - как в Renderer.cpp.
#
# python tools/make_nebula_volumes.py [имя ...]   (--preview: только картинка с трёх сторон)
import os
import sys
import numpy as np
from PIL import Image
from scipy import ndimage
from scipy.spatial import cKDTree

N = 224
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "assets", "sky", "volumes")
g = ((np.arange(N) + 0.5) / N * 2 - 1).astype(np.float32) / 1.2      # как PH_S в DeepSky.glsl
Z, Y, X = np.meshgrid(g, -g, g, indexing="ij")                       # строка 0 - верх
STEP = float(g[1] - g[0])
KZ, KY, KX = np.meshgrid(np.fft.fftfreq(N) * N, np.fft.fftfreq(N) * N, np.fft.rfftfreq(N) * N, indexing="ij")
KK = np.sqrt(KX ** 2 + KY ** 2 + KZ ** 2).astype(np.float32); KK[0, 0, 0] = 1
del KZ, KY, KX
PX = N / 160                                                        # радиусы размытия заданы для сетки 160

# цвета линий (линейный свет)
HA = np.array([1.0, 0.13, 0.17]); O3 = np.array([0.10, 0.62, 0.66]); N2 = np.array([1.0, 0.20, 0.06])
HB = np.array([0.30, 0.42, 1.0]); REFL = np.array([0.35, 0.52, 1.0]); WARM = np.array([1.0, 0.72, 0.42])


def field(seed, k0, slope=3.4, k1=0.40 * N):
    """Изотропный шум: степенной спектр от масштаба k0 (волн на куб), дисперсия 1."""
    r = np.random.default_rng(seed).standard_normal((N, N, N)).astype(np.float32)
    a = np.where(KK < k0, (KK / k0) ** 2, (KK / k0) ** (-slope / 2 - 0.0)) * np.exp(-(KK / k1) ** 2)
    f = np.fft.irfftn(np.fft.rfftn(r) * a, s=(N, N, N), axes=(0, 1, 2)).astype(np.float32)
    return (f - f.mean()) / f.std()


def ridge(f, w):
    return np.exp(-(f / w) ** 2)


def rmf(seed, k0, oct=4, amp=0.05):
    """Ридж-мультифрактал: 1 - |шум| с искривлением координат, каждая октава живёт на гребнях прошлой."""
    out = np.zeros((N, N, N), np.float32); w = 1.0; a = 1.0; tot = 0.0
    for o in range(oct):
        n = field(seed + o, k0 * 2.0 ** o, 8.0, 0.40 * N)
        r = np.clip(1.0 - np.abs(n) * 0.95, 0, 1) ** 2
        out += a * r * w; tot += a
        w = np.clip(r * 1.7, 0, 1); a *= 0.62
    return warp(out / tot, seed + 50, amp, 4.0) if amp > 0 else out / tot


def warp(f, seed, amp, k=3.0):
    d = [field(seed + i, k, 4.0, 20.0) * amp / STEP for i in range(3)]
    i = np.indices((N, N, N), np.float32)
    return ndimage.map_coordinates(f, [i[0] + d[0], i[1] + d[1], i[2] + d[2]], order=1, mode="wrap")


def sm(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def tau_from(star, dens, steps=26):
    """Сколько вещества между звездой и точкой (на сетке вдвое реже)."""
    d = dens[::2, ::2, ::2] * 0.5 + ndimage.uniform_filter(dens, 2)[::2, ::2, ::2] * 0.5
    P = np.stack([Z, Y, X])[:, ::2, ::2, ::2]
    s = np.array([star[2], star[1], star[0]], np.float32)[:, None, None, None]
    L = np.sqrt(((P - s) ** 2).sum(0))
    t = np.zeros_like(d)
    h = STEP * 2
    for k in range(steps):
        q = s + (P - s) * ((k + 0.5) / steps)
        c = [(q[0] - g[0]) / h, (-q[1] - g[0]) / h, (q[2] - g[0]) / h]
        t += ndimage.map_coordinates(d, c, order=1, mode="nearest")
    t = t * L / steps
    c = np.indices((N, N, N), np.float32) / 2
    return ndimage.map_coordinates(t, c, order=1, mode="nearest"), np.sqrt((X - star[0]) ** 2 + (Y - star[1]) ** 2 + (Z - star[2]) ** 2)


def mix(*parts):
    return sum(a[..., None] * np.asarray(c, np.float32) for a, c in parts).astype(np.float32)


def envelope(seed, a, b, c, soft=0.45, rag=0.16):
    r = np.sqrt((X / a) ** 2 + (Y / b) ** 2 + (Z / c) ** 2) + rag * field(seed, 3, 3.6) * 0.7
    return sm(1.0, 1.0 - soft, r), r


def lobes(seed, L, rag=0.35, fine=0.9):
    """Каркас облака: несколько смещённых вытянутых объёмов, слитых в один, с рваным краем.
    0 - примерно поверхность, больше - глубже внутрь. Общей сферы нет, у каждого вида свой силуэт."""
    m = np.zeros_like(X)
    for c, r in L:
        r = (r, r, r) if np.isscalar(r) else r
        m += np.exp(np.clip(-1.8 * (((X - c[0]) / r[0]) ** 2 + ((Y - c[1]) / r[1]) ** 2 + ((Z - c[2]) / r[2]) ** 2 - 1), -30, 5))
    return np.log(m + 1e-9) + rag * field(seed, 3, 3.6) + fine * (rmf(seed + 1, 4.0, 4, 0.06) - 0.45)


def hii(seed, stars, cav, e, contrast=1.15, tdust=9.0, rich=1.0):
    """Область HII: турбулентное облако, полости вокруг скоплений, фронты ионизации."""
    f = 0.75 * field(seed + 3, 1.7, 4.6) + 0.75 * warp(field(seed + 1, 4.0, 3.6), seed + 5, 0.06)
    n = np.exp(contrast * f)
    n *= 0.22 + 3.0 * rmf(seed + 200, 3.0) ** 1.5
    n *= e
    for s, r in zip(stars, cav):
        d = np.sqrt((X - s[0]) ** 2 + (Y - s[1]) ** 2 + (Z - s[2]) ** 2) / r + 0.22 * f
        n *= 0.10 + 0.90 * sm(0.55, 1.25, d)
    em = np.zeros((N, N, N, 3), np.float32)
    for s in stars:
        t, d = tau_from(s, n)
        ion = np.exp(-tdust * 0.42 * t)
        fl = 0.35 / (d * d * d + 0.035) + 0.25
        n2 = n * n
        hot = np.exp(-(d / 0.34) ** 2) * ion
        em += mix((n2 * ion * fl * 0.30, HA), (n2 * hot * 3.2, O3 * 0.85 + HB * 0.45), (n * ion * ion * fl * 0.10 * rich, REFL),
                  (n2 * ion * (1 - ion) * fl * 0.35, N2))
    return em, n * tdust


def shell_nebula(seed, R, r0, high, tilt, knots=1.0, outer=0.0, arc=0.0):
    """Планетарная туманность: толстый бублик-бочка вокруг белого карлика (так устроены
    Улитка и Кольцо). Вдоль оси видно кольцо, сбоку - бочку с двумя слабыми куполами.
    Цвет - по ионизации: у звезды кислород, дальше водород, снаружи азот."""
    ct, st = np.cos(tilt), np.sin(tilt)
    y, z = Y * ct - Z * st, Y * st + Z * ct
    f = field(seed, 3, 3.8); g2 = field(seed + 1, 2.0, 5.0)
    x1 = X * (1 + 0.05 * g2); y1 = y * 1.10
    a = np.sqrt(x1 * x1 + y1 * y1) + 1e-5
    L = np.sqrt(x1 * x1 + y1 * y1 + z * z) + 1e-5
    # хвосты кометных узелков лежат вдоль радиуса от ОСИ, а не от центра: сбоку видна
    # стенка кольца, а не лучистый ёж
    k = 0.42
    c = [((v - g[0]) / STEP) for v in (z, -y1 / a * k + 0.10 * a, x1 / a * k)]
    kn = 0.45 * ndimage.map_coordinates(field(seed + 3, 12, 2.6), c, order=1, mode="wrap") + 1.0 * ndimage.map_coordinates(field(seed + 4, 28, 1.8), c, order=1, mode="wrap")
    # кольцо овальное и неровное: одна сторона толще и ярче
    th = np.arctan2(y1, x1)
    R = R * (1 + 0.07 * np.cos(2 * th - 0.8) + 0.04 * np.cos(3 * th + 1.0))
    w = r0 * (1 + 0.10 * f)
    q = np.sqrt(((a - R) / w) ** 2 + (np.abs(z) / (high * (1 + 0.16 * f))) ** 1.7)
    tor = np.exp(-q ** 2.0)
    x = (a - R) / w                                             # -1 внутренний край, +1 внешний
    streak = np.exp(0.75 * knots * kn * sm(-0.7, 0.4, x))
    cl = np.exp(0.40 * f + 0.25 * field(seed + 6, 9, 3.2))
    n = tor * streak * cl * (1 + 0.35 * field(seed + 7, 1.8, 5.0)).clip(0.3)
    cav = sm(R * 1.05, R * 0.5, np.sqrt(a * a + (z * 0.8) ** 2)) * (0.8 + 0.25 * f)
    dome = np.exp(-((np.sqrt(a * a + (z / 1.35) ** 2) - R * 0.95) / 0.05) ** 2) * np.exp(0.4 * f)
    out_ = np.exp(-((a - R - 1.9 * r0 - 0.03 * f) / 0.045) ** 2) * np.exp(-(z / 0.12) ** 2) * streak * ridge(field(seed + 9, 4, 4.0), 0.9)
    em = mix((cav * 0.24, [0.01, 0.19, 0.62]), (dome * 0.05, [0.05, 0.42, 0.55]),
             (n * np.exp(-((x + 0.75) / 0.42) ** 2) * 0.55, [0.06, 0.56, 0.62]),
             (n * np.exp(-((x + 0.10) / 0.40) ** 2) * 0.60, [0.85, 0.66, 0.42]),
             (n * sm(-0.1, 0.8, x) * 1.15, [1.0, 0.20, 0.035]), (out_ * outer, [1.0, 0.16, 0.04]))
    em *= (1 + 0.30 * np.cos(th - 2.2))[..., None]
    if arc > 0:
        # второе, внешнее кольцо Улитки стоит под углом к первому и видно только дугами
        cb, sb = np.cos(0.95), np.sin(0.95)
        xx, zz = X * cb - z * sb, X * sb + z * cb
        aa = np.sqrt(xx * xx + (y * 1.12) ** 2) + 1e-5
        q2 = np.sqrt(((aa - 0.60 - 0.02 * f) / 0.055) ** 2 + ((zz - 0.03 * f) / 0.045) ** 2)
        part = sm(-0.4, 0.7, np.cos(np.arctan2(y, xx) - 0.7)) + 0.7 * sm(0.2, 0.9, np.cos(np.arctan2(y, xx) - 3.6))
        em += mix((np.exp(-q2 ** 1.6) * part * np.exp(0.5 * f) * (0.3 + 1.6 * rmf(seed + 40, 6.0, 3, 0.03)) * arc, [1.0, 0.26, 0.07]))
    return em, n * sm(-0.3, 0.6, x) * 6


def filaments(seed, k, w, amp=0.06):
    """Нити: пересечение двух искривлённых поверхностей."""
    a = warp(field(seed, k, 9.0, 22), seed + 20, amp, 6.0); b = warp(field(seed + 1, k, 9.0, 22), seed + 30, amp, 6.0)
    return ridge(a, w) * ridge(b, w * 1.5), ridge(a, w * 0.6)


def web(seed, cell, shell, amp=0.05, width=0.010):
    """Сеть нитей, как у Краба: рёбра между ячейками случайных пузырей (три ближайших
    центра на равном расстоянии). shell - маска, где сеть нужна."""
    rng = np.random.default_rng(seed)
    pts = rng.uniform(-0.95, 0.95, (int((1.9 / cell) ** 3), 3)).astype(np.float32)
    w = [field(seed + 1 + i, 5.0, 4.2, 40) * amp for i in range(3)]
    m = shell > 0.02
    q = np.stack([(X + w[0])[m], (Y + w[1])[m], (Z + w[2])[m]], 1)
    d, _ = cKDTree(pts).query(q, k=3, workers=1)
    line = np.exp(-((d[:, 2] - d[:, 0]) / (2.4 * width)) ** 2)
    film = np.exp(-((d[:, 1] - d[:, 0]) / (1.2 * width)) ** 2)
    L = np.zeros_like(X); F = np.zeros_like(X)
    L[m] = line; F[m] = film
    return L, F


def crab():
    """Два независимых слоя: гладкий синий туман пульсара и тонкая сеть нитей на оболочке."""
    # остаток раздуло неровно: главный объём, левая нижняя доля, вздутия вбок и вглубь
    m = lobes(3, [((0.13, 0.10, 0.0), (0.46, 0.36, 0.40)), ((-0.40, -0.20, 0.12), (0.30, 0.28, 0.26)), ((0.46, 0.30, -0.16), (0.24, 0.22, 0.28)),
                  ((-0.12, -0.30, -0.26), (0.30, 0.22, 0.26)), ((0.16, 0.02, 0.42), (0.28, 0.26, 0.24)), ((-0.28, 0.24, -0.10), (0.24, 0.22, 0.30))], 0.22, 0.5)
    b = np.sqrt(((X - 0.12) / 0.55) ** 2 + ((Y - 0.10) / 0.42) ** 2 + ((Z - 0.04) / 0.48) ** 2) + 0.06 * field(4, 1.6, 5.0)
    b2 = np.sqrt(((X + 0.38) / 0.30) ** 2 + ((Y + 0.18) / 0.26) ** 2 + ((Z - 0.10) / 0.26) ** 2)
    fog = sm(1.0, 0.0, b) ** 1.4 + 0.35 * sm(1.0, 0.1, b2)
    core = np.exp(-(b / 0.38) ** 2)
    cage = np.exp(-((m - 0.30) / 0.42) ** 2) + 0.22 * sm(0.4, 1.0, m)
    L1, _ = web(11, 0.36, cage, 0.060, 0.0085); L2, _ = web(21, 0.20, cage, 0.045, 0.0060)
    # нити рвутся: где-то толстый жгут, где-то пусто
    p1 = sm(-1.0, 0.7, field(16, 3.5, 3.6)); p2 = sm(-0.1, 0.9, field(17, 3, 3.6))
    F = cage * (p1 * sm(0.15, 0.75, L1) + 0.55 * p2 * sm(0.2, 0.8, L2))
    gold = cage * (p1 * sm(0.75, 1.0, L1) + 0.4 * p2 * sm(0.8, 1.0, L2))
    red = sm(0.40, -0.10, m); green = sm(-0.2, 0.8, field(18, 1.8, 4.6) - 0.8 * X - 0.4 * Y)
    return mix((fog * 0.30, [0.10, 0.30, 1.0]), (core * 0.20, [0.30, 0.75, 1.0]), (F * (1 - red) * (1 - 0.75 * green) * 4.6, [1.0, 0.40, 0.12]), (F * green * 1.7, [0.42, 0.66, 0.26]),
               (F * red * (1 - 0.5 * green) * 3.2, [1.0, 0.20, 0.05]), (gold * 7.0, [1.0, 0.82, 0.50])), F * 14


def veil():
    rr = np.sqrt((X / 0.74) ** 2 + (Y / 0.70) ** 2 + (Z / 0.72) ** 2) + 0.07 * field(71, 2.5, 4.0)
    a = field(72, 4, 3.6, 40)
    sh = np.exp(-((rr - 0.90) / 0.035) ** 2) + 0.8 * np.exp(-((rr - 0.80 - 0.05 * a) / 0.03) ** 2)
    f1, s1 = filaments(75, 1.8, 0.075, 0.03); f2, s2 = filaments(85, 2.6, 0.085, 0.03); f3, s3 = filaments(95, 5.0, 0.12, 0.02)
    patch = np.exp(0.8 * field(78, 1.8, 4.5))
    F = sh * patch * (0.008 + 1.0 * s1 + 0.9 * s2 + 0.35 * s3 + 3.0 * f1 + 2.0 * f2 + f3)
    # кислород светится впереди водорода: у каждой нити голубой и красный край
    c = field(75, 1.8, 9.0, 22) * 2.4 + 0.7 * field(79, 2.5, 4.0)
    inner = sm(0.95, 0.4, rr) * filaments(98, 6.0, 0.14, 0.04)[0] * 0.10
    return mix((F * sm(-0.3, 0.6, c), HA + 0.1), (F * sm(0.4, -0.4, c), O3 * 0.8 + HB * 0.5), (inner, WARM * 0.8)), F * 0.12


def pillars():
    star = (0.10, 0.80, -0.05)
    f = field(101, 4, 3.2); f2 = 2.6 * (rmf(102, 7.0, 3, 0.03) - 0.45) + 0.4 * field(105, 14, 3.0)
    d = np.zeros_like(X)
    wob = [0.05 * field(103 + i, 3, 4.0, 15) for i in range(2)]
    # колонны: круглые в сечении, поэтому с любой стороны - столбы
    for x0, z0, top, r, lean in ((-0.24, 0.05, 0.58, 0.085, 0.06), (0.06, -0.10, 0.36, 0.070, -0.10), (0.27, 0.08, 0.16, 0.050, -0.06)):
        h = top - Y
        rad = r * (0.72 + 0.55 * np.clip(h, 0, 1.2)) * (1 + 0.20 * f + 0.17 * f2)
        q = np.sqrt((X - x0 - lean * Y + wob[0]) ** 2 + (Z - z0 + wob[1]) ** 2) / np.maximum(rad, 0.01)
        cap = np.sqrt(np.minimum(q, 3) ** 2 + (np.minimum(h, 0) / (r * 0.9)) ** 2)
        d = np.maximum(d, sm(1.12, 0.80, cap))
    # испаряющиеся глобулы на верхушках
    rg = np.random.default_rng(9)
    for x0, z0, top in ((-0.24, 0.05, 0.58), (0.06, -0.10, 0.36), (0.27, 0.08, 0.16)):
        for _ in range(6):
            o = rg.normal(0, 1, 3) * (0.055, 0.06, 0.055); r_ = rg.uniform(0.009, 0.019)
            d = np.maximum(d, sm(1.1, 0.8, np.sqrt((X - x0 - o[0] - 0.05 * top) ** 2 + ((Y - top + 0.02 - o[1]) * 0.7) ** 2 + (Z - z0 - o[2]) ** 2) / r_ + 0.5 * f2))
    # стена облака, из которой столпы растут: рельеф, а не дно шара
    H = -0.50 + 0.09 * f + 0.05 * f2 + 0.10 * np.exp(-((X + 0.30) ** 2 + (Z - 0.10) ** 2) / 0.06) - 0.12 * sm(0.2, 0.8, X + 0.4 * Z)
    ext = lobes(107, [((-0.15, -0.62, 0.05), (0.50, 0.34, 0.40)), ((0.35, -0.66, -0.12), (0.38, 0.26, 0.42)), ((-0.05, -0.60, 0.42), (0.36, 0.28, 0.28))], 0.3, 0.9)
    d = np.maximum(d, sm(0.0, 0.07, H - Y) * sm(-0.35, 0.15, ext))
    m = lobes(110, [((-0.12, 0.10, 0.32), (0.40, 0.42, 0.26)), ((0.38, 0.18, 0.05), (0.26, 0.36, 0.30)), ((-0.42, 0.14, -0.02), (0.24, 0.38, 0.28)),
                    ((0.10, -0.10, -0.46), (0.40, 0.30, 0.20)), ((0.05, 0.60, 0.10), (0.30, 0.16, 0.26))], 0.65, 1.4)
    gas = sm(-2.6, 1.7, m) * np.exp(0.55 * field(108, 3, 3.4)) * (0.35 + 1.5 * rmf(109, 3.0, 4, 0.05)) * (1 - d)
    gas = gas * (0.12 + 0.88 * sm(0.20, 0.50, np.sqrt(X * X + Z * Z) + 0.05 * f))          # колонны стоят в полости
    t, L = tau_from(star, d * 60 + gas * 0.6)
    lit = np.exp(-t)
    skin = ndimage.gaussian_filter(d, 1.6 * PX) * (1 - ndimage.gaussian_filter(d, 0.7 * PX)) * 4
    em = mix((gas * 0.042 * (0.5 + lit) * sm(-0.8, 0.4, Y), [0.04, 0.34, 0.42]), (gas * 0.016, [0.10, 0.18, 0.50]), (skin * lit * 0.30, [0.92, 0.70, 0.22]), (skin * lit * lit * 0.12, [0.25, 0.85, 0.60]),
             (d * (0.05 + 0.75 * lit) * (0.6 + 0.5 * f2).clip(0.1), [0.62, 0.30, 0.12]), (skin * 0.07, [0.75, 0.26, 0.10]))
    return em, d * 46 + gas * 0.3


def horse():
    f = field(131, 4, 3.2); f2 = field(132, 9, 3.0)
    # голова из шаров: шея, затылок, морда, грива
    B = [(0.16, -0.60, 0.02, 0.24), (0.15, -0.42, 0.02, 0.19), (0.14, -0.24, 0.01, 0.165), (0.13, -0.06, 0.0, 0.165), (0.09, 0.11, 0.0, 0.17),
         (-0.03, 0.17, 0.0, 0.135), (-0.13, 0.13, 0.0, 0.105), (-0.23, 0.07, 0.0, 0.085), (-0.31, 0.01, 0.0, 0.070), (0.12, 0.27, 0.0, 0.055), (0.24, 0.05, 0.04, 0.10), (0.25, -0.16, 0.05, 0.10)]
    m = np.zeros_like(X)
    for x, y, z, r in B:
        m += np.exp(-1.6 * (((X - x) ** 2 + (Y - y) ** 2 + ((Z - z) / 0.95) ** 2) / r ** 2 - 1))
    m = np.log(m + 1e-6) + 0.22 * f + 0.9 * (rmf(134, 6.0, 3, 0.03) - 0.45)
    d = sm(-0.18, 0.22, m)
    # тёмная гряда, из которой выходит шея: тянется вбок и к зрителю
    H = -0.42 + 0.12 * f + 0.25 * (rmf(135, 4.0, 3, 0.04) - 0.45) + 0.10 * X - 0.25 * sm(0.0, 0.5, Z)
    ext = lobes(137, [((-0.30, -0.58, -0.12), (0.44, 0.26, 0.34)), ((0.30, -0.56, -0.05), (0.42, 0.30, 0.34)), ((0.05, -0.62, -0.42), (0.40, 0.20, 0.26))], 0.3, 0.8)
    d = np.maximum(d, sm(0.0, 0.10, H - Y) * sm(-0.35, 0.2, ext))
    # водород - занавес ПОЗАДИ гряды: сбоку видно, что голова стоит перед ним
    m = lobes(141, [((-0.05, 0.16, 0.32), (0.42, 0.36, 0.22)), ((-0.40, -0.06, 0.20), (0.26, 0.34, 0.26)), ((0.40, 0.10, 0.30), (0.26, 0.34, 0.24)), ((0.10, -0.26, 0.22), (0.46, 0.24, 0.30)), ((0.22, 0.40, 0.18), (0.22, 0.18, 0.24))], 0.65, 1.6)
    e = sm(-2.4, 1.6, m)
    # светящийся водород вокруг, вертикальные струи вдоль поля
    c = np.indices((N, N, N), np.float32); c[1] *= 0.35
    st = ndimage.map_coordinates(field(138, 8, 2.8), c, order=1, mode="wrap")
    gas = e * np.exp(0.45 * field(139, 3, 3.4) + 0.38 * st) * (1 - d)
    t, L = tau_from((0.15, 0.75, 0.1), d * 50)
    lit = np.exp(-t)
    skin = ndimage.gaussian_filter(d, 1.7 * PX) * (1 - ndimage.gaussian_filter(d, 0.7 * PX)) * 4
    return mix((gas * 0.30, [1.0, 0.20, 0.24]), (gas * 0.02, HB), (skin * (0.15 + lit) * 0.5, [1.0, 0.50, 0.35]), (d * (0.03 + 0.55 * lit) * (0.7 + 0.4 * f2).clip(0.1), [0.50, 0.33, 0.24])), d * 58 + gas * 0.1


def cat():
    em = np.zeros((N, N, N, 3), np.float32); du = np.zeros_like(X)
    for i, (ax, tilt, r0, c) in enumerate((((0.26, 0.40, 0.26), 0.5, 1.0, 1.0), ((0.40, 0.25, 0.27), 0.4, 1.0, 0.8), ((0.17, 0.17, 0.20), 0.0, 1.0, 1.2))):
        ct, st = np.cos(tilt), np.sin(tilt)
        x, y = X * ct - Y * st, X * st + Y * ct
        rr = np.sqrt((x / ax[0]) ** 2 + (y / ax[1]) ** 2 + (Z / ax[2]) ** 2) * (1 + 0.03 * field(150 + i, 4, 3.6))
        n = np.exp(-((rr - 1) / np.where(rr < 1, 0.085, 0.045)) ** 2) * (0.35 + 1.6 * rmf(155 + i * 10, 5.0, 3, 0.03)) * c
        em += mix((n, [0.30, 0.42, 0.85]), (n * sm(0.95, 1.10, rr) * 2.0, [1.0, 0.34, 0.16]), (sm(1.0, 0.3, rr) * 0.07, [0.12, 0.34, 0.60]))
        du += n * 0.3
    r = np.sqrt(X * X + Y * Y + Z * Z)
    ring = 0.5 + 0.5 * np.cos(r * 62)
    jx = X * np.cos(0.9) + Y * np.sin(0.9); jl = np.sqrt((X * np.sin(0.9) - Y * np.cos(0.9)) ** 2 + Z ** 2)
    jet = np.exp(-(jl / 0.022) ** 2) * sm(0.34, 0.42, np.abs(jx)) * sm(0.58, 0.48, np.abs(jx)) * np.exp(0.6 * field(163, 8, 3.0))
    em += mix((jet * 1.6, [1.0, 0.32, 0.12]))
    halo = sm(0.36, 0.42, r) * sm(0.80, 0.45, r) * (0.3 + ring ** 3) * np.exp(0.5 * field(160, 6, 3.0))
    return em + mix((halo * 0.045, [0.25, 0.5, 0.75]), (halo * ridge(field(161, 5, 3.0), 0.3) * 0.05, HA)), du


def irregular(seed, ax, bars):
    e, r = envelope(seed, *ax, 0.75, 0.22)
    old = np.exp(-r * 2.6) * e * np.exp(0.4 * field(seed + 1, 4, 3.2))
    c = np.exp(1.5 * field(seed + 2, 5, 2.8)) * e * np.exp(-r * 1.3)
    pts = np.maximum(field(seed + 3, 30, 1.0) - 1.6, 0) ** 2 * c
    knots = np.maximum(field(seed + 4, 12, 2.0) - 1.7, 0) ** 1.5 * sm(1.0, 0.3, r)
    du = np.maximum(field(seed + 5, 6, 3.0) - 0.7, 0) * e * np.exp(-r)
    return mix((old * 1.0, [1.0, 0.70, 0.44]), (c * 0.13, [0.42, 0.60, 1.0]), (pts * 1.0, [0.62, 0.78, 1.0]), (knots * 2.6, [1.0, 0.16, 0.28])), du * 5


def radio(kind):
    f = field(201, 4, 3.4)
    r = np.sqrt(X * X + Y * Y + Z * Z)
    ell = lambda a, q: 60 * (1 + (X * X + (Y / q) ** 2 + Z * Z) / a ** 2) ** -1.95
    ax = np.sqrt(X * X + Z * Z)
    if kind == "cena":
        body = np.minimum(ell(0.075, 0.9), 60)
        h = Y + 0.10 * X + 0.05 * np.sin(5 * np.arctan2(Z, X)) * ax + 0.02 * f
        lane = np.exp(-(h / (0.022 + 0.05 * ax)) ** 2) * sm(0.50, 0.30, ax) * np.exp(0.6 * field(203, 9, 3.0))
        young = lane * np.maximum(field(204, 16, 1.6) - 1, 0)
        return mix((body * 0.05, WARM), (young * 0.7, [0.6, 0.7, 1.0]), (young * 0.4, HA)), lane * 26
    if kind == "m87" or kind == "qso":
        body = np.minimum(ell(0.055 if kind == "m87" else 0.022, 0.95), 80)
        jet = np.exp(-(np.sqrt(Y * Y + Z * Z) / (0.008 + 0.03 * np.maximum(X, 0))) ** 2) * sm(0.02, 0.05, X) * sm(0.62, 0.40, X) * (0.35 + np.maximum(np.sin(X * 58 + f), 0) ** 2)
        return mix((body * 0.05, WARM), (jet * 1.6, [0.45, 0.62, 1.0])), body * 0
    body = np.minimum(ell(0.022, 0.8), 60)
    s = np.abs(X); lat = np.sqrt((Y + 0.03 * f) ** 2 + (Z + 0.03 * field(207, 4, 3.4)) ** 2)
    jet = np.exp(-(lat / (0.012 + 0.02 * s)) ** 2) * sm(0.55, 0.35, s)
    lr = np.sqrt(((s - 0.50) / 0.24) ** 2 + (lat / 0.19) ** 2)
    lobe = sm(1.0, 0.55, lr + 0.12 * f) * (0.10 + 1.6 * filaments(208, 5, 0.2)[1]) + 0.7 * np.exp(-((lr - 0.88) / 0.08) ** 2) * np.exp(0.5 * f)
    return mix((body * 0.07, WARM), (jet * 1.2, [1.0, 0.45, 0.62]), (lobe * 0.20, [0.95, 0.22, 0.34])), body * 0


def build(name):
    if name == "orion":
        f = 0.7 * field(303, 1.8, 4.6) + 0.6 * warp(field(301, 4.0, 3.8), 305, 0.06); f2 = field(302, 9, 3.2)
        cx, cy, cz = 0.02, 0.10, -0.06                             # Трапеция
        lat = np.sqrt((X - cx) ** 2 + ((Y - cy) * 1.05) ** 2)
        # стенка чаши: за звёздами, края загнуты вперёд, над ними нависает тёмный залив
        zw = 0.22 - 1.05 * lat ** 2 + 0.085 * f + 0.02 * f2
        depth = Z - zw
        # веер: широкие крылья, залитый светом низ, рваный верх
        m = lobes(307, [((0.02, -0.02, 0.10), (0.42, 0.36, 0.30)), ((0.46, -0.10, -0.02), (0.30, 0.36, 0.24)), ((-0.44, 0.02, 0.02), (0.26, 0.24, 0.26)),
                        ((0.12, -0.46, 0.02), (0.38, 0.24, 0.28)), ((0.30, 0.40, 0.20), (0.24, 0.20, 0.22)), ((-0.05, 0.10, 0.46), (0.36, 0.34, 0.20))], 0.45, 0.9)
        e = sm(-0.8, 0.9, m)
        wall = sm(-0.05, 0.05, depth) * e
        skin = np.exp(-(depth / 0.040) ** 2) * e * np.exp(0.7 * f2 * 0.8) * (0.15 + 3.2 * rmf(304, 3.0) ** 1.6)
        haze = sm(0.05, -0.12, depth) * e * np.exp(0.5 * f) * 0.10
        # залив - язык пыли, растёт из холодного облака сзади-сверху и нависает над скоплением
        bm = lobes(312, [((-0.16, 0.62, 0.24), (0.30, 0.16, 0.22)), ((-0.22, 0.52, 0.06), (0.24, 0.13, 0.17)), ((-0.16, 0.40, -0.10), (0.19, 0.10, 0.12)), ((-0.05, 0.30, -0.18), (0.13, 0.07, 0.09))], 0.35, 1.3)
        bay = sm(-0.5, 0.7, bm)
        d = np.sqrt((X - cx) ** 2 + (Y - cy) ** 2 + (Z - cz) ** 2)
        fl = 0.030 / (d * d + 0.032) + 0.20 * np.exp(-d / 0.50)
        # «Бар Ориона»: прямой фронт ионизации; широкие дуги ударных волн вокруг скопления
        u = (X - cx) * 0.62 + (Y - cy) * 0.78; v_ = (X - cx) * 0.78 - (Y - cy) * 0.62
        bar = np.exp(-((u + 0.20 + 0.012 * f2) / 0.016) ** 2) * sm(0.26, 0.12, np.abs(v_ + 0.03)) * sm(0.20, 0.02, np.abs(Z - 0.12))
        arcs = sum(np.exp(-((np.sqrt((X - cx - ax_) ** 2 + (Y - cy - ay_) ** 2 + (Z - cz) ** 2) + 0.018 * f - r_) / 0.014) ** 2) * sm(-0.2, 0.5, (X * ux_ + Y * uy_) / (np.sqrt(X * X + Y * Y + Z * Z) + 0.05))
                   for ax_, ay_, r_, ux_, uy_ in ((0.10, -0.08, 0.46, 1.0, -0.3), (0.05, -0.12, 0.56, 0.7, -0.8), (-0.06, -0.05, 0.42, -0.9, -0.5))) * e
        skin = skin + bar * 5.0 + arcs * 2.2 * rmf(311, 3.0, 3) ** 1.5
        t, _ = tau_from((cx, cy, cz), bay * 30 + wall * 3)
        li = np.exp(-t) * 0.85 + 0.15
        g_ = (skin * 1.6 + haze) * fl * li
        hot = sm(0.36, 0.08, d); mid = sm(0.75, 0.25, d)
        em = mix((g_ * 0.75, [0.95, 0.17, 0.20]), (g_ * hot * 1.2, [0.50, 0.86, 1.0]), (g_ * mid * 0.45, [0.50, 0.28, 0.80]),
                 (g_ * (1 - mid) * 1.1, [1.0, 0.42, 0.18]), (g_ * sm(-0.2, 0.9, f) * 0.8, [0.75, 0.62, 0.28]))
        # соседнее облачко M43 со своей звездой
        m = np.sqrt((X + 0.20) ** 2 + (Y - 0.52) ** 2 + (Z - 0.02) ** 2) / 0.12 + 0.18 * f
        em += mix((sm(1.0, 0.3, m) * np.exp(0.4 * f2) * 0.05, [0.95, 0.24, 0.42]))
        return em, bay * 30 + wall * 11 * sm(0.0, 0.12, depth)
    if name == "carina":
        em, d = hii(331, [(0.12, 0.16, 0.05), (-0.22, -0.12, -0.08), (0.16, -0.24, 0.14)], [0.20, 0.17, 0.15],
                    sm(-2.6, 1.3, lobes(331, [((0.0, 0.38, 0.05), (0.36, 0.28, 0.28)), ((-0.38, -0.26, 0.12), (0.30, 0.32, 0.30)), ((0.34, -0.36, -0.10), (0.28, 0.28, 0.30)), ((0.10, 0.06, 0.16), (0.22, 0.20, 0.20)),
                                          ((0.48, 0.14, 0.06), (0.20, 0.20, 0.22)), ((-0.46, 0.26, -0.22), (0.20, 0.18, 0.20)), ((0.10, -0.10, -0.42), (0.28, 0.32, 0.20)), ((-0.12, -0.12, 0.50), (0.22, 0.24, 0.16))], 0.45, 1.0)), 0.80, 6.0, 2.0)
        lane = ridge(warp(field(340, 2.2, 4.0, 14), 345, 0.05) + 0.14 * field(341, 9, 3.0), 0.17) * sm(0.8, 0.5, np.sqrt(X * X + Y * Y + Z * Z))
        # тёмная развилка «V» посередине
        v = np.minimum(np.abs(X - 0.55 * (Y + 0.25)), np.abs(X + 0.75 * (Y + 0.25))) + 0.05 * field(342, 4, 3.6)
        v = sm(0.10, 0.02, v) * sm(-0.35, -0.15, Y) * sm(0.55, 0.3, np.abs(Z))
        lane = np.maximum(lane * 0.8, v)
        lum = em @ np.array([0.35, 0.45, 0.2], np.float32)
        t = sm(-0.8, 0.9, 0.7 * field(343, 1.8, 5.0) - 1.3 * X - 0.5 * Y)
        em = em * (0.55 + 0.45 * t)[..., None] + mix((lum * (1 - t) * 1.1, [0.45, 0.62, 0.85]), (lum * t * 1.1, [1.0, 0.28, 0.42]))
        return em * (1 - 0.9 * lane[..., None]), d + lane * 30
    if name == "helix":
        return shell_nebula(401, 0.37, 0.115, 0.15, 0.30, 0.9, 0.0, 0.75)
    if name == "ring":
        return shell_nebula(431, 0.36, 0.105, 0.19, 0.25, 0.5, 0.12)
    if name == "n4449":
        return irregular(501, (0.60, 0.44, 0.48), 1)
    if name == "n1427a":
        return irregular(541, (0.66, 0.34, 0.42), 1)
    if name in ("cena", "herca", "qso", "m87"):
        return radio(name)
    return {"crab": crab, "veil": veil, "pillars": pillars, "horse": horse, "cat": cat}[name]()


NAMES = ["crab", "horse", "carina", "pillars", "orion", "helix", "ring", "cat", "veil", "cena", "herca", "qso", "m87", "n4449", "n1427a"]


def look(em, du, axis):
    """Вид вдоль оси: 0 спереди, 2 сбоку, 1 сверху."""
    e = np.moveaxis(em, axis, 0); d = np.moveaxis(du, axis, 0)
    T = np.exp(-np.cumsum(d, 0)[..., None] * STEP * np.array([0.85, 1.0, 1.2]))
    im = (e * T).sum(0) * STEP
    return np.moveaxis(im, 0, 1) if axis == 2 else im


# Средний цвет на экране у настоящих туманностей (измерен): к нему подтягиваем каналы
TONE = {"crab": (.54, .60, .56), "orion": (.45, .29, .29), "carina": (.53, .40, .46), "pillars": (.30, .33, .37),
        "cat": (.42, .44, .50), "veil": (.41, .32, .38)}


def quarter(em, du):
    """Вид под 45 градусов (вдвое грубее)."""
    A = np.concatenate([em, du[..., None]], -1)[::2, ::2, ::2]
    n = A.shape[0]; c = (n - 1) / 2; q = np.sqrt(0.5)
    M = np.array([[q, 0, -q], [0, 1, 0], [q, 0, q]])
    B = np.stack([ndimage.affine_transform(A[..., i], M, offset=np.array([c, c, c]) - M @ np.array([c, c, c]), order=1) for i in range(4)], -1)
    return np.kron(look(B[..., :3], B[..., 3] * 2, 0) * 2, np.ones((2, 2, 1)))


def main():
    names = [a for a in sys.argv[1:] if not a.startswith("--")] or NAMES
    prev = os.environ.get("NEB_PREVIEW")
    for name in names:
        em, du = build(name)
        # за край куба и шара отрисовки вещество не выходит; сам край рваный
        w = 0.05 * np.abs(field(990, 4, 3.4))
        edge = sm(0.83, 0.74, np.maximum(np.maximum(np.abs(X), np.abs(Y)), np.abs(Z)) + w) * sm(0.99, 0.86, np.sqrt(X * X + Y * Y + Z * Z) + w)
        em = np.maximum(em, 0) * edge[..., None]; du = np.maximum(du, 0) * edge
        # одинаковая экспозиция со всех сторон: по яркости трёх видов
        V = [look(em, du, a) for a in (0, 1, 2)]
        if name in TONE:
            for _ in range(2):
                P = np.concatenate([v.reshape(-1, 3) for v in V]); l = P.sum(-1); a, b = np.percentile(l[l > l.max() * 0.01], (35, 93))
                cur = P[(l > a) & (l < b)].mean(0); tgt = np.asarray(TONE[name]) ** 2.2
                q = np.clip((tgt / tgt.sum()) / (cur / cur.sum()), 0.4, 2.5) ** 0.7
                em = em * q.astype(np.float32); V = [v * q for v in V]
        p = np.mean([np.percentile(v.max(-1), 98.5) for v in V])
        k = {"orion": 0.75, "carina": 1.0, "horse": 0.6, "pillars": 0.6, "helix": 1.1, "ring": 1.2, "crab": 1.0, "veil": 1.3, "cat": 1.1, "n4449": 0.9, "n1427a": 0.9, "cena": 1.6, "m87": 1.6, "qso": 1.8, "herca": 1.0}.get(name, 1.25) / p
        em *= k
        if prev:
            im = np.concatenate([V[0] * k, quarter(em, du), V[2] * k, V[1] * k], 1)
            mx = im.max(-1, keepdims=True)
            im = 0.45 * (1 - np.exp(-im * 0.85)) + 0.55 * im / np.maximum(mx, 1e-5) * (1 - np.exp(-mx * 0.85))
            im = im ** (1 / 2.2) * 0.86
            Image.fromarray((np.clip(im, 0, 1) * 255).astype(np.uint8)).resize((1280, 320), 3).save(os.path.join(prev, name + ".png"))
        m = min(float(np.percentile(em.max(-1), 99.97)), 45.0)
        E = np.clip(em / m, 0, 1) ** (1 / 3)
        Dm = np.clip(du / 60.0, 0, 1) ** 0.5
        C = 15
        for tag, A in (("", E), ("_d", Dm)):
            big = np.zeros((C * N, C * N) + A.shape[3:], np.uint8)
            for q in range(N):
                big[q // C * N:(q // C + 1) * N, q % C * N:(q % C + 1) * N] = A[q] * 255 + 0.5
            Image.fromarray(big).save(os.path.join(OUT, name + tag + ".jpg"), quality=92, **({"subsampling": 0} if tag == "" else {}))
        print(f"{name} {m:.4f}", flush=True)


if __name__ == "__main__":
    main()
