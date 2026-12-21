# Трёхмерные туманности без снимков: плотность газа и пыли задана формой и турбулентностью,
# свет звезды гаснет в пыли, газ светится там, куда дошёл ультрафиолет. Форма честная,
# поэтому с любой стороны это один и тот же объект.
#
# Выход: assets/sky/volumes/<имя>.jpg (свечение, кубический корень) и <имя>_d.jpg (пыль),
# <имя>_s.jpg - расстояния до трёх поверхностей: тонкие нити и кромки сетка не удержит,
# их рисует шейдер (DeepSky.glsl) по расстоянию, compose() ниже повторяет его формулы.
# 224 слоя мозаикой 15 x 15. Порядок имён - как в Renderer.cpp.
#
# python tools/make_nebula_volumes.py [имя ...]   (--preview: только картинка с трёх сторон)
import os
import sys
import numpy as np
from PIL import Image
from scipy import ndimage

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


# новые виды шейдер рисует по правилам старых (NebClass в DeepSky.glsl)
LIKE = {"butterfly": "helix", "dumbbell": "helix", "rosette": "carina", "crescent": "cat", "jelly": "veil", "trunk": "horse"}
PHI = 0.12                                                           # предел расстояния в файле


def dist(f):
    """Поле -> примерно расстояние до его нуля."""
    G = np.sqrt(sum(q * q for q in np.gradient(f, STEP)))
    return f / np.maximum(G, 0.35 * np.median(G))


def sheets(seed, k, amp=0.05):
    return dist(warp(field(seed, k, 9.0, 18), seed + 20, amp, 5.0) + 0.10 * field(seed + 7, 12, 3.4))


def sech(p, w):
    q = max(w, 0.75 * STEP)
    return (w / q) / np.cosh(np.clip(p / q, -12, 12)) ** 2


def compose(name, E, du, ph):
    """То же, что шейдер делает из огибающей и расстояний (без мелкого дрожания)."""
    if ph is None: return E, du
    name = LIKE.get(name, name)
    a, b, c = ph
    if name == "crab":
        g = lambda p: np.exp(-(p / 0.013) ** 2)
        F = sech(a, .0035) * g(b) + sech(b, .0035) * g(c) + sech(c, .0035) * g(a)
        return E * (F + 0.03 * (sech(a, .0035) + sech(b, .0035)))[..., None], F * 20
    if name == "veil":
        r = E[..., 0] * (sech(a, .003) + 0.7 * sech(b, .003)) + 0.3 * E[..., 0] * sech(c, .0025)
        o = E[..., 1] * (sech(a - .009, .003) + 0.7 * sech(b - .009, .003)) + 0.3 * E[..., 1] * sech(c - .007, .0025)
        return mix((r, [1.0, 0.20, 0.22]), (o, [0.12, 0.62, 0.85]), (E[..., 2] * sech(c, .0025), [1.0, 0.62, 0.30])), du * 0
    if name == "cat": return E * (0.15 + 7 * (sech(a, .005) + sech(b, .005) + sech(c, .005)))[..., None], du
    if name in ("helix", "ring"): return E * (0.55 + 4 * sech(a, .007) + 9 * sech(b, .004) + 6 * sech(c, .006))[..., None], du
    if name in ("orion", "carina"):
        ins = sm(0.012, -0.02, b)
        return E * ((0.35 + 8 * sech(a, .0045) + 4 * sech(c, .004)) * (1 - 0.9 * ins))[..., None], du + 40 * ins
    d = sm(0.006, -0.006, a)                                    # столпы и голова: твёрдое тело, газ вокруг
    return E * ((0.6 + 4 * sech(c, .005)) * (1 - d))[..., None], 90 * d + 2.5 * np.exp(-np.maximum(a, 0) / 0.035)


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


def shell_nebula(seed, R, r0, high, tilt, knots=1.0, outer=0.0, arc=0.0, ell=1.10, cavc=(0.01, 0.19, 0.62), petals=0.0):
    """Планетарная туманность: толстый бублик-бочка вокруг белого карлика (так устроены
    Улитка и Кольцо). Вдоль оси видно кольцо, сбоку - бочку с двумя слабыми куполами.
    Цвет - по ионизации: у звезды кислород, дальше водород, снаружи азот."""
    ct, st = np.cos(tilt), np.sin(tilt)
    y, z = Y * ct - Z * st, Y * st + Z * ct
    f = field(seed, 3, 3.8); g2 = field(seed + 1, 2.0, 5.0)
    x1 = X * (1 + 0.05 * g2); y1 = y * ell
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
    streak = np.exp(0.75 * knots * kn * sm(-1.5, -0.2, x)) * (1 - 0.65 * sm(0.5, 1.5, -kn) * sm(-1.3, 0.0, x))      # у внутренней кромки узелки с хвостами, между ними просветы
    cl = np.exp(0.40 * f + 0.25 * field(seed + 6, 9, 3.2))
    n = tor * streak * cl * (1 + 0.35 * field(seed + 7, 1.8, 5.0)).clip(0.3)
    cav = sm(R * 1.05, R * 0.5, np.sqrt(a * a + (z * 0.8) ** 2)) * (0.8 + 0.25 * f) * (0.25 + 1.9 * rmf(seed + 60, 2.6, 4) ** 1.4)
    pb = dist(np.sqrt(a * a + (z / 1.45) ** 2) - R * 0.98 + 0.020 * f + 0.012 * field(seed + 8, 6, 4.0))
    dome = np.exp(-(pb / 0.04) ** 2) * np.exp(0.5 * f)
    out_ = np.exp(-((a - R - 1.9 * r0 - 0.03 * f) / 0.045) ** 2) * np.exp(-(z / 0.12) ** 2) * streak * ridge(field(seed + 9, 4, 4.0), 0.9)
    em = mix((cav * 0.24, cavc), (dome * 0.10, [0.10, 0.50, 0.60]),
             (n * np.exp(-((x + 0.75) / 0.42) ** 2) * 0.55, [0.06, 0.56, 0.62]),
             (n * np.exp(-((x + 0.10) / 0.40) ** 2) * 0.60, [0.85, 0.66, 0.42]),
             (n * sm(-0.1, 0.8, x) * 1.15, [1.0, 0.20, 0.035]), (out_ * outer, [1.0, 0.16, 0.04]))
    pa = dist(q - 0.80 + 0.10 * field(seed + 11, 7, 3.6)); pc = np.full_like(X, PHI)
    em *= (1 + 0.30 * np.cos(th - 2.2))[..., None]
    if petals > 0:
        # гало Кольца: лепестки старого ветра
        for rp, np_, k in ((0.56, 4.5, 1.0), (0.70, 6.0, 0.6)):
            sh = dist(L - rp * (1 + 0.09 * np.abs(np.sin(np_ * th + 1.5 * np.sin(z * 6)))) - 0.012 * f)
            em += mix((np.exp(-(sh / 0.012) ** 2) * (0.2 + 1.5 * rmf(seed + 70, 4.0, 3)) * k * petals, [1.0, 0.20, 0.10]),
                      (sm(0.0, -0.10, sh) * sm(R * 1.0, R * 1.5, a) * 0.10 * k * petals, [1.0, 0.24, 0.12]))
    if arc > 0:
        # второе, внешнее кольцо Улитки стоит под углом к первому и видно только дугами
        cb, sb = np.cos(0.95), np.sin(0.95)
        xx, zz = X * cb - z * sb, X * sb + z * cb
        aa = np.sqrt(xx * xx + (y * 1.12) ** 2) + 1e-5
        q2 = np.sqrt(((aa - 0.60 - 0.02 * f) / 0.055) ** 2 + ((zz - 0.03 * f) / 0.045) ** 2)
        pc = dist(q2 - 0.9 + 0.25 * field(seed + 12, 6, 3.6))
        part = sm(-0.4, 0.7, np.cos(np.arctan2(y, xx) - 0.7)) + 0.7 * sm(0.2, 0.9, np.cos(np.arctan2(y, xx) - 3.6))
        em += mix((np.exp(-q2 ** 1.6) * part * np.exp(0.5 * f) * (0.3 + 1.6 * rmf(seed + 40, 6.0, 3, 0.03)) * arc, [1.0, 0.26, 0.07]))
    return em, n * sm(-0.3, 0.6, x) * 6, [pa, pb, pc]


def filaments(seed, k, w, amp=0.06):
    """Нити: пересечение двух искривлённых поверхностей."""
    a = warp(field(seed, k, 9.0, 22), seed + 20, amp, 6.0); b = warp(field(seed + 1, k, 9.0, 22), seed + 30, amp, 6.0)
    return ridge(a, w) * ridge(b, w * 1.5), ridge(a, w * 0.6)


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
    p = [sheets(11, 2.4, 0.06), sheets(41, 3.2, 0.05), sheets(71, 4.4, 0.04)]
    amt = cage * np.exp(0.7 * field(16, 3.0, 4.0))
    red = sm(0.40, -0.10, m); green = sm(-0.2, 0.8, field(18, 1.8, 4.6) - 0.8 * X - 0.4 * Y)
    em = mix((amt * (1 - red) * (1 - 0.7 * green), [1.0, 0.55, 0.24]), (amt * green * 0.7, [0.55, 0.80, 0.36]), (amt * red * (1 - 0.5 * green), [1.0, 0.24, 0.06]))
    return em, np.clip(fog * 0.7 + core * 0.3, 0, 1) * 60, p


def veil():
    """Остаток взрыва: тонкие смятые листы ударной волны. Лист виден там, где стоит к нам
    ребром, поэтому нити получаются сами. Кислород светится чуть впереди водорода."""
    m = lobes(71, [((0.05, 0.05, 0.0), (0.52, 0.48, 0.46)), ((-0.40, -0.18, 0.18), (0.30, 0.32, 0.30)), ((0.42, 0.26, -0.22), (0.28, 0.30, 0.30)),
                   ((0.18, -0.42, -0.10), (0.34, 0.24, 0.32)), ((-0.20, 0.42, 0.24), (0.28, 0.24, 0.28)), ((0.12, 0.0, 0.50), (0.30, 0.34, 0.22))], 0.30, 0.0)
    a = dist(m + 0.32 * field(72, 3.2, 5.0, 24)); b = dist(m - 0.55 + 0.42 * field(73, 3.8, 5.0, 24))
    c = sheets(75, 3.0, 0.06)
    env = np.exp(-((m - 0.25) / 0.85) ** 2)
    pat = sm(-0.7, 1.1, field(78, 1.7, 5.0)); hue = sm(-0.7, 0.7, field(79, 1.6, 5.0))
    return np.stack([env * pat * (0.25 + 0.75 * hue), env * pat * (1.0 - 0.75 * hue), env * sm(0.3, 1.5, field(80, 2.2, 4.6)) * 0.35], -1).astype(np.float32), np.zeros_like(X), [a, b, c]


def terrain(seed, H, ext):
    """Расстояние до рельефа H(x, y, z), обрезанного рваным каркасом."""
    return np.maximum((Y - H) * 0.8, -dist(ext))


def ragged(s, seed, R=0.72):
    """Низ твёрдого тела тает рваными клочьями, а не обрезан кубом."""
    n = rmf(seed, 4.0, 4, 0.06) - 0.42
    r = np.sqrt(X * X + (Y * 0.95) ** 2 + Z * Z) + 0.05 * field(seed + 9, 3, 3.6) + n * (0.12 + 0.75 * sm(-0.20, -0.62, Y))
    return np.maximum(s, dist(r - R))


def rays(seed, k, slope, pull=0.12):
    """Шум, вытянутый вдоль лучей из центра: хвосты узелков, пряди ветра."""
    L = np.sqrt(X * X + Y * Y + Z * Z) + 1e-4
    c = [((v / L * 0.42 + pull * v) - g[0]) / STEP for v in (Z, -Y, X)]
    return ndimage.map_coordinates(field(seed, k, slope), c, order=1, mode="wrap")


def butterfly():
    """Двухполюсная: два рваных крыла из узкой талии, поперёк - тёмное пылевое кольцо."""
    ct, st = np.cos(0.35), np.sin(0.35); cy, sy = np.cos(0.45), np.sin(0.45)
    x, y = X * ct + Y * st, -X * st + Y * ct
    x, z = x * cy - Z * sy, x * sy + Z * cy
    f = field(601, 3, 3.8); k1 = rays(603, 14, 2.4); k2 = rays(604, 34, 1.8)
    h = np.abs(x) + 1e-4; a = np.sqrt(y * y + (z * 1.12) ** 2); side = np.sign(x)
    th = np.arctan2(z, y)
    W = 0.045 + 0.58 * h ** 0.80 * (1 + 0.16 * f + 0.16 * np.cos(2 * th + side) + 0.10 * np.cos(3 * th - 2 * side))
    L = np.sqrt(h * h + a * a)
    end = sm(0.86, 0.42, L + 0.07 * k1 + 0.05 * f + 0.05 * side)
    q = (a - W) / (0.030 + 0.10 * h)
    st_ = np.exp(0.45 * k1 + 0.40 * k2)
    wall = np.exp(-q * q) * end * st_; ins = sm(0.3, -1.2, q) * end * np.exp(0.6 * k1)
    out_ = np.exp(-((a - W * 1.5) / (0.06 + 0.12 * h)) ** 2) * end * st_ * 0.18
    fall = 0.05 / (L * L + 0.05) + 0.25
    em = mix((wall * fall * 1.5, [1.0, 0.36, 0.13]), (wall * np.exp(-L / 0.22) * 2.2, [1.0, 0.86, 0.72]), (ins * fall * 0.75, [0.20, 0.55, 0.85]), (out_ * fall, [1.0, 0.20, 0.08]))
    tor = np.exp(-((a - 0.13) / 0.075) ** 2 - ((x + 0.02 * f) / (0.022 + 0.10 * a)) ** 2) * np.exp(0.5 * k1)
    pa = dist(q * 0.05 + 0.012 * k1); pb = dist(a - 0.62 * W + 0.018 * k2 + 0.02 * f); pc = dist(k1 * 0.05 + 0.02 * field(609, 7, 4.0))
    return em, tor * 34 + wall * 1.2, [pa, pb, pc]


def dumbbell():
    """Гантель: плотная бочка поперёк, слабые «уши» по бокам, красные шапки."""
    ct, st = np.cos(0.5), np.sin(0.5)
    x, y = X * ct - Y * st, X * st + Y * ct
    y, z = y * 0.96 - Z * 0.28, y * 0.28 + Z * 0.96
    f = field(621, 3, 3.8); k1 = rays(623, 12, 2.4); k2 = rays(624, 30, 1.8)
    a = np.sqrt(x * x + (z * 1.1) ** 2); r = np.sqrt((a / 0.66) ** 2 + (y / 0.60) ** 2) * (1 + 0.05 * f)
    body = sm(1.05, 0.80, r + 0.03 * k1)
    core = sm(0.16, -0.20, a - 0.20 - 0.42 * np.abs(y) + 0.05 * f)          # песочные часы
    rim = np.exp(-((r - 0.93) / 0.07) ** 2) * sm(-0.25, 0.12, np.abs(y) - 0.45 * a)
    cl = np.exp(0.42 * f + 0.38 * k1 + 0.30 * k2)
    em = mix((body * (0.12 + 0.9 * core) * cl * 0.8, [0.12, 0.62, 0.62]), (body * core * cl * np.exp(-((r - 0.55) / 0.25) ** 2) * 0.55, [0.95, 0.62, 0.45]),
             (rim * cl * (0.3 + core) * 1.3, [1.0, 0.22, 0.14]), (sm(1.45, 0.95, r) * np.exp(0.7 * k1) * 0.035, [0.9, 0.25, 0.25]))
    return em, body * core * np.exp(1.2 * k2) * 1.4, [dist(r - 0.93 + 0.02 * k1), dist(a - 0.17 - 0.42 * np.abs(y) + 0.05 * f + 0.02 * k1), sheets(629, 4.0)]


def rosette():
    """Розетка: венок газа, в середине ветром выметена дыра, внутрь смотрят тёмные хоботы."""
    f = field(641, 2.4, 4.2); k = rays(643, 9, 3.0, 0.45)
    m = lobes(645, [((0.42, 0.10, 0.02), (0.30, 0.34, 0.32)), ((0.16, 0.44, 0.12), (0.34, 0.26, 0.30)), ((-0.30, 0.34, -0.10), (0.30, 0.28, 0.32)), ((-0.46, -0.08, 0.08), (0.26, 0.34, 0.34)),
                    ((-0.22, -0.42, -0.06), (0.32, 0.26, 0.30)), ((0.26, -0.40, 0.08), (0.32, 0.28, 0.34)), ((0.10, 0.30, 0.34), (0.26, 0.24, 0.18))], 0.35, 1.0)
    d = np.sqrt((X / 1.0) ** 2 + (Y / 0.92) ** 2 + (Z / 2.6) ** 2) + 0.045 * f + 0.03 * k   # ветер прорвал облако насквозь
    shell = sm(-1.8, 1.0, m) * (0.03 + 0.97 * sm(0.22, 0.36, d))
    em, du = hii(647, [(0.0, 0.0, 0.0)], [0.24], shell, 0.70, 3.2, 1.0)
    front = np.exp(-((d - 0.35) / 0.07) ** 2) * sm(-1.8, 1.0, m)
    em = em + mix((em.sum(-1) * front * 0.8, [0.9, 0.75, 0.6]), (sm(0.42, 0.1, d) * 0.05, O3))
    globs = dist(1.75 - rays(651, 5, 3.8, 0.75) - 0.22 * field(653, 14, 3.0))
    ln = np.maximum(np.maximum(globs, (0.27 - d)), -0.16 * (m + 0.8))
    return em, du, [sheets(655, 2.8), ln, sheets(657, 4.0)]


def crescent():
    """Пузырь, выдутый горячей звездой: рваная оболочка, с одной стороны плотнее."""
    f = field(661, 2.6, 4.2); f2 = field(662, 7, 3.4)
    ct, st = np.cos(0.6), np.sin(0.6)
    x, y = X * ct - Y * st, X * st + Y * ct
    r = np.sqrt(((x + 0.05) / 0.70) ** 2 + (y / 0.50) ** 2 + (Z / 0.54) ** 2) * (1 + 0.07 * f + 0.022 * f2)
    p = dist(r - 0.94); q = dist(r - 0.80 + 0.10 * field(664, 4.0, 4.0))
    arc = 0.22 + 0.78 * sm(-0.5, 0.8, x / 0.5 + 0.5 * y + 0.5 * f)
    net = 0.15 + 2.6 * rmf(666, 4.0, 4, 0.05) ** 1.4
    sh = (np.exp(-(p / 0.035) ** 2) + 0.6 * np.exp(-(q / 0.05) ** 2)) * arc * net
    em = mix((sh, [1.0, 0.24, 0.24]), (np.exp(-((p - 0.022) / 0.020) ** 2) * (0.3 + 0.7 * arc) * 0.75, [0.10, 0.66, 0.85]), (sm(1.0, 0.5, r) * np.exp(0.5 * f) * 0.05, [0.20, 0.45, 0.85]))
    return em, sh * 0.3, [p, q, sheets(669, 4.2, 0.07)]


def jelly():
    """Медуза: купол ударной волны наткнулся на облако, снизу тянутся щупальца."""
    f = field(681, 2.2, 4.4)
    m = lobes(683, [((0.02, 0.18, 0.0), (0.46, 0.36, 0.42)), ((-0.30, 0.02, 0.14), (0.26, 0.26, 0.28)), ((0.34, 0.06, -0.12), (0.26, 0.28, 0.28))], 0.20, 0.0)
    c = np.indices((N, N, N), np.float32); c[1] *= 0.22; c[2] += 9 * field(695, 2.5, 5.0); c[0] += 9 * field(696, 2.5, 5.0)
    str_ = ndimage.map_coordinates(field(685, 5, 4.6), c, order=1, mode="wrap")
    dome = np.exp(-((m - 0.15) / 0.55) ** 2) * sm(-0.22, 0.10, Y + 0.08 * f)
    tent = sm(0.12, -0.12, Y + 0.06 * f) * sm(-0.80, -0.20, Y + 0.10 * str_) * np.exp(-((np.sqrt(X * X + Z * Z) - 0.24) / 0.20) ** 2) * sm(0.35, 1.5, str_) * 1.6
    env = dome + tent * 1.3
    hue = sm(-0.8, 0.8, f + 1.2 * X); pat = 0.25 + 0.75 * sm(-0.9, 1.0, field(687, 2.0, 4.8))
    a = dist(m + 0.30 * field(689, 3.2, 5.0, 24)); b = dist(m - 0.5 + 0.42 * field(691, 4.0, 5.0, 24)); c3 = dist(str_ + 0.25 * field(693, 5, 4.0))
    return np.stack([env * pat * (0.55 + 0.45 * hue), env * pat * (1 - hue) * 0.8, (dome * 0.35 + tent * 0.8) * pat], -1).astype(np.float32), np.zeros_like(X), [a, b, c3]


def trunk():
    """Хобот слона: изогнутый тёмный столб в светящемся газе, рядом мелкие глобулы."""
    f = field(701, 4, 3.6); f2 = 2.6 * (rmf(702, 6.0, 3, 0.03) - 0.45)
    P = [(-0.30, -0.66, 0.10, 0.150), (-0.24, -0.50, 0.08, 0.125), (-0.15, -0.35, 0.05, 0.110), (-0.05, -0.21, 0.02, 0.098), (0.04, -0.07, -0.02, 0.090), (0.09, 0.08, -0.05, 0.085),
         (0.08, 0.22, -0.07, 0.085), (0.01, 0.33, -0.08, 0.088), (-0.10, 0.38, -0.08, 0.078), (-0.19, 0.34, -0.08, 0.055), (-0.24, 0.27, -0.07, 0.036),
         (0.40, -0.52, -0.22, 0.095), (0.42, -0.38, -0.23, 0.070), (0.46, -0.26, -0.24, 0.052), (0.48, -0.16, -0.25, 0.036), (-0.34, 0.02, 0.34, 0.040), (0.30, 0.20, 0.26, 0.030), (-0.44, -0.20, -0.26, 0.045)]
    m = np.zeros_like(X)
    for x, y, z, r in P: m += np.exp(-1.7 * (((X - x) ** 2 + (Y - y) ** 2 + (Z - z) ** 2) / r ** 2 - 1))
    s = -dist(np.maximum(np.log(m + 1e-6), -6) + 0.30 * f + 0.34 * f2)
    s = np.minimum(s, terrain(705, -0.62 + 0.10 * f + 0.05 * f2, lobes(705, [((-0.20, -0.72, 0.05), (0.42, 0.22, 0.36)), ((0.36, -0.70, -0.20), (0.26, 0.20, 0.26))], 0.4, 1.0)))
    s = ragged(s, 707); d = sm(0.012, -0.012, s)
    mm = lobes(711, [((0.0, 0.10, 0.15), (0.50, 0.44, 0.40)), ((-0.36, -0.16, -0.15), (0.28, 0.34, 0.32)), ((0.36, 0.0, -0.05), (0.28, 0.40, 0.36)), ((0.10, 0.46, -0.05), (0.32, 0.22, 0.30))], 0.7, 1.6)
    gas = sm(-2.6, 1.6, mm) * np.exp(0.6 * field(713, 3, 3.6)) * (0.35 + 1.5 * rmf(715, 3.0, 4) ** 1.4)
    t, _ = tau_from((0.15, 0.75, 0.1), d * 50); lit = np.exp(-t); w = sm(-0.9, 0.9, field(717, 1.8, 4.6) + 1.2 * Y)
    return mix((gas * (1 - 0.6 * w), [1.0, 0.24, 0.22]), (gas * w * 0.9, [0.22, 0.50, 0.66])), gas * 0.4, [s, (lit * 2 - 1) * PHI, sheets(719, 3.4)]


def pillars():
    star = (0.10, 0.80, -0.05)
    f = field(101, 4, 3.6); f2 = 2.6 * (rmf(102, 7.0, 3, 0.03) - 0.45)
    s = np.full_like(X, 1.0)
    wob = [0.05 * field(103 + i, 3, 4.0, 15) for i in range(2)]
    # колонны круглые в сечении, стоят на разной глубине: с любой стороны - лес столбов
    P = ((-0.26, 0.04, 0.60, 0.125, 0.05), (0.06, -0.10, 0.34, 0.105, -0.08), (0.33, 0.06, 0.12, 0.085, -0.05),
         (-0.04, 0.42, 0.08, 0.075, -0.05), (0.52, -0.32, -0.16, 0.060, 0.05))
    rg = np.random.default_rng(9)
    for x0, z0, top, r, lean in P:
        h = top - Y
        rad = r * (0.80 + 0.65 * np.clip(h, 0, 1.2)) * (1 + 0.16 * f + 0.05 * f2)
        q = np.sqrt((X - x0 - lean * Y + wob[0]) ** 2 + (Z - z0 + wob[1]) ** 2) / np.maximum(rad, 0.01)
        cap = np.sqrt(np.minimum(q, 4) ** 2 + (np.minimum(h, 0) / (r * 0.9)) ** 2)
        s = np.minimum(s, (cap - 1) * np.maximum(rad, 0.01))
        for _ in range(4):                                      # испаряющиеся глобулы
            o = rg.normal(0, 1, 3) * (0.05, 0.06, 0.05); r_ = rg.uniform(0.010, 0.020)
            s = np.minimum(s, np.sqrt((X - x0 - o[0] - lean * top) ** 2 + ((Y - top + 0.03 - o[1]) * 0.7) ** 2 + (Z - z0 - o[2]) ** 2) - r_ * (1 + 0.4 * f2))
    H = -0.57 + 0.09 * f + 0.05 * f2 + 0.12 * np.exp(-((X + 0.30) ** 2 + (Z - 0.10) ** 2) / 0.06) - 0.14 * sm(0.2, 0.8, X + 0.4 * Z)
    ext = lobes(107, [((-0.15, -0.62, 0.05), (0.50, 0.34, 0.40)), ((0.35, -0.66, -0.12), (0.38, 0.26, 0.42)), ((-0.05, -0.60, 0.42), (0.36, 0.28, 0.28))], 0.3, 0.9)
    s = ragged(np.minimum(s, terrain(107, H, ext)), 171)
    d = sm(0.012, -0.012, s)
    m = lobes(110, [((-0.12, 0.10, 0.32), (0.40, 0.42, 0.26)), ((0.38, 0.18, 0.05), (0.26, 0.36, 0.30)), ((-0.42, 0.14, -0.02), (0.24, 0.38, 0.28)),
                    ((0.10, -0.10, -0.46), (0.40, 0.30, 0.20)), ((0.05, 0.60, 0.10), (0.30, 0.16, 0.26))], 0.65, 1.4)
    # общего купола нет: слабый клочковатый фон и пар, который звезда срывает с вершин
    big = sm(0.0, 1.3, field(174, 1.7, 5.0) + 0.35 * m) * sm(-2.0, 1.2, m)
    fog = big * (0.05 + 1.5 * rmf(173, 2.6, 4) ** 2.2) * np.exp(0.6 * field(108, 3, 3.8))
    flow = np.zeros_like(X)
    for x0, z0, top, r, lean in P:
        a0 = np.array([x0 + lean * top, top, z0]); b0 = np.array(star) + 0.0; ab = b0 - a0; L2 = float(ab @ ab)
        q = np.clip(((X - a0[0]) * ab[0] + (Y - a0[1]) * ab[1] + (Z - a0[2]) * ab[2]) / L2, 0, 1)
        dl = np.sqrt((X - a0[0] - q * ab[0]) ** 2 + (Y - a0[1] - q * ab[1]) ** 2 + (Z - a0[2] - q * ab[2]) ** 2) + 0.02 * f
        flow += np.exp(-(dl / (r * (0.9 + 1.6 * q))) ** 2) * np.exp(-q * np.sqrt(L2) / 0.20) * (0.1 + 2.2 * rmf(175, 5.0, 4) ** 1.8)
    gas = 0.55 * fog + 0.9 * flow + 0.30 * np.exp(-np.maximum(s, 0) / 0.030) * sm(-0.6, 0.1, Y)
    t, _ = tau_from(star, d * 60)
    lit = np.exp(-t)
    em = mix((gas * (0.4 + 0.6 * lit), [0.05, 0.36, 0.44]), (gas * 0.10 * sm(0.3, -0.5, Y), [0.34, 0.20, 0.16]))
    return em, gas * 0.3, [s, (lit * 2 - 1) * PHI, sheets(113, 3.0)]


def horse():
    f = field(131, 4, 3.6); f2 = 2.6 * (rmf(134, 6.0, 3, 0.03) - 0.45)
    # голова немного повёрнута к зрителю: профиль читается и спереди, и сбоку
    B = [(0.16, -0.60, 0.02, 0.24), (0.15, -0.42, 0.02, 0.19), (0.14, -0.24, 0.01, 0.165), (0.13, -0.06, 0.0, 0.160), (0.09, 0.11, -0.02, 0.165),
         (-0.03, 0.18, -0.05, 0.130), (-0.13, 0.13, -0.09, 0.100), (-0.23, 0.06, -0.13, 0.080), (-0.32, -0.02, -0.17, 0.066), (0.11, 0.29, 0.0, 0.055), (0.05, 0.32, -0.03, 0.040),
         (0.24, 0.06, 0.07, 0.09), (0.26, -0.12, 0.10, 0.10), (0.24, -0.30, 0.10, 0.11),
         # выступы той же гряды по сторонам и в глубине
         (-0.44, -0.44, -0.30, 0.14), (-0.47, -0.30, -0.33, 0.09), (0.02, -0.46, -0.46, 0.15), (0.0, -0.32, -0.50, 0.08), (0.50, -0.42, 0.02, 0.14), (0.53, -0.27, -0.02, 0.08)]
    m = np.zeros_like(X)
    for x, y, z, r in B:
        m += np.exp(-1.6 * (((X - x) ** 2 + (Y - y) ** 2 + (Z - z) ** 2) / r ** 2 - 1))
    s = -dist(np.maximum(np.log(m + 1e-6), -6) + 0.30 * f + 0.10 * f2)
    H = -0.44 + 0.11 * f + 0.05 * f2 + 0.10 * X - 0.22 * sm(0.0, 0.5, Z)
    ext = lobes(137, [((-0.30, -0.58, -0.12), (0.44, 0.26, 0.34)), ((0.30, -0.56, -0.05), (0.42, 0.30, 0.34)), ((0.05, -0.62, -0.42), (0.40, 0.20, 0.26))], 0.3, 0.8)
    s = ragged(np.minimum(s, terrain(137, H, ext)), 181)
    d = sm(0.012, -0.012, s)
    # водород - занавес ПОЗАДИ гряды, с вертикальными струями вдоль поля
    m = lobes(141, [((-0.05, 0.16, 0.32), (0.42, 0.36, 0.22)), ((-0.40, -0.06, 0.20), (0.26, 0.34, 0.26)), ((0.40, 0.10, 0.30), (0.26, 0.34, 0.24)), ((0.10, -0.26, 0.22), (0.46, 0.24, 0.30)), ((0.22, 0.40, 0.18), (0.22, 0.18, 0.24))], 0.65, 1.6)
    c = np.indices((N, N, N), np.float32); c[1] *= 0.30
    st = ndimage.map_coordinates(field(138, 9, 2.8), c, order=1, mode="wrap")
    gas = sm(-2.4, 1.6, m) * (0.35 + 1.4 * rmf(183, 2.4, 4) ** 1.4) * np.exp(0.75 * field(139, 2.2, 4.2) + 0.16 * st)
    t, _ = tau_from((0.15, 0.75, 0.1), d * 50)
    lit = np.exp(-t)
    c3 = dist(ndimage.map_coordinates(field(143, 7, 8.0, 24), c, order=1, mode="wrap") + 0.3 * field(144, 3, 5.0))
    return mix((gas, [1.0, 0.22, 0.27]), (gas * 0.10, HB)), gas * 0.3, [s, (lit * 2 - 1) * PHI, c3]


def cat():
    em = np.zeros((N, N, N, 3), np.float32); du = np.zeros_like(X); ph = []
    # три оболочки повёрнуты в разные стороны, поэтому спереди и сбоку рисунок разный
    for i, (ax, tilt, yaw, c) in enumerate((((0.25, 0.42, 0.22), 0.55, 0.0, 1.0), ((0.44, 0.22, 0.26), 0.35, 0.8, 0.8), ((0.13, 0.13, 0.24), 0.2, 0.5, 1.3))):
        ct, st = np.cos(tilt), np.sin(tilt); cy, sy = np.cos(yaw), np.sin(yaw)
        xx, zz = X * cy - Z * sy, X * sy + Z * cy
        x, y = xx * ct - Y * st, xx * st + Y * ct
        rr = np.sqrt((x / ax[0]) ** 2 + (y / ax[1]) ** 2 + (zz / ax[2]) ** 2) * (1 + 0.035 * field(150 + i, 4, 4.0))
        p = dist(rr - 1); ph.append(p)
        n = np.exp(-(p / 0.035) ** 2) * (0.25 + 1.8 * rmf(155 + i * 10, 4.0, 3, 0.03)) * c
        em += mix((n, [0.32, 0.46, 0.95]), (n * sm(0.0, 0.02, p) * 1.6, [1.0, 0.34, 0.16]), (sm(1.0, 0.3, rr) * 0.30 * rmf(157 + i * 10, 2.8, 4) ** 2.0, [0.10, 0.42, 0.75]))
        du += n * 0.2
    r = np.sqrt(X * X + (Y * 1.05) ** 2 + (Z * 0.95) ** 2) + 0.012 * field(162, 3, 4.0)
    ring = 0.5 + 0.5 * np.cos(r * 62)
    jx = X * np.cos(0.9) + Y * np.sin(0.9); jl = np.sqrt((X * np.sin(0.9) - Y * np.cos(0.9)) ** 2 + (Z - 0.25 * jx) ** 2)
    jet = np.exp(-(jl / 0.022) ** 2) * sm(0.34, 0.42, np.abs(jx)) * sm(0.60, 0.48, np.abs(jx)) * np.exp(0.6 * field(163, 8, 3.0))
    em += mix((jet * 14, [1.0, 0.32, 0.12]))
    halo = sm(0.36, 0.42, r) * sm(0.78, 0.42, r) * (0.2 + ring ** 4) * np.exp(0.8 * field(160, 5, 3.4)) * sm(-1.4, 0.8, field(164, 1.8, 5.0))
    return em + mix((halo * 1.1, [0.25, 0.5, 0.75]), (halo * ridge(field(161, 5, 3.0), 0.3) * 0.5, HA)), du, ph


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
        return mix((body * 0.05, WARM)), body * 0      # струю рисует шейдер (JetLight)
    body = np.minimum(ell(0.022, 0.8), 60)
    s = np.abs(X); lat = np.sqrt((Y + 0.03 * f) ** 2 + (Z + 0.03 * field(207, 4, 3.4)) ** 2)
    jet = np.exp(-(lat / (0.012 + 0.02 * s)) ** 2) * sm(0.55, 0.35, s)
    lr = np.sqrt(((s - 0.50) / 0.24) ** 2 + (lat / 0.19) ** 2)
# лопасти - не комки, а пустые пузыри: тонкая оболочка, внутри волокна и кольца вокруг струи
    lobe = np.exp(-((lr - 0.90 - 0.10 * f) / 0.06) ** 2) * (0.05 + 2.0 * rmf(212, 4.0, 4) ** 2.5) + sm(1.0, 0.5, lr + 0.1 * f) * (0.01 + 0.9 * filaments(208, 6, 0.12)[1])
    for s0, r0 in ((0.34, 0.07), (0.43, 0.115), (0.52, 0.15), (0.60, 0.13)):
        lobe += 1.1 * np.exp(-((s - s0 - 0.30 * lat - 0.012 * f) / 0.013) ** 2) * sm(r0 * 1.1, r0 * 0.9, lat) * sm(r0 * 0.35, r0 * 0.95, lat) * np.exp(0.6 * f)
    return mix((body * 0.07, WARM), (jet * 0.12, [1.0, 0.45, 0.62]), (lobe * 0.20, [0.95, 0.22, 0.34])), body * 0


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
        skin = np.exp(-(depth / 0.065) ** 2) * e * np.exp(0.7 * f2 * 0.8) * (0.15 + 3.2 * rmf(304, 3.0) ** 1.6)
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
        m43 = np.sqrt((X + 0.20) ** 2 + (Y - 0.52) ** 2 + (Z - 0.02) ** 2) / 0.12 + 0.18 * f
        em += mix((sm(1.0, 0.3, m43) * np.exp(0.4 * f2) * 0.05, [0.95, 0.24, 0.42]))
        return em, wall * 11 * sm(0.0, 0.12, depth), [dist(depth + 0.03 * f2), np.maximum(-dist(bm + 0.1), -0.22 * (m + 0.9)), sheets(315, 3.2)]
    if name == "carina":
        em, d = hii(331, [(0.12, 0.16, 0.05), (-0.22, -0.12, -0.08), (0.16, -0.24, 0.14)], [0.20, 0.17, 0.15],
                    sm(-2.6, 1.3, cm := lobes(331, [((0.0, 0.38, 0.05), (0.36, 0.28, 0.28)), ((-0.38, -0.26, 0.12), (0.30, 0.32, 0.30)), ((0.34, -0.36, -0.10), (0.28, 0.28, 0.30)), ((0.10, 0.06, 0.16), (0.22, 0.20, 0.20)),
                                          ((0.48, 0.14, 0.06), (0.20, 0.20, 0.22)), ((-0.46, 0.26, -0.22), (0.20, 0.18, 0.20)), ((0.10, -0.10, -0.42), (0.28, 0.32, 0.20)), ((-0.12, -0.12, 0.50), (0.22, 0.24, 0.16))], 0.45, 1.0)), 0.80, 6.0, 2.0)
        ln = np.abs(dist(warp(field(340, 2.0, 5.0, 14), 345, 0.05) + 0.10 * field(341, 9, 3.4))) - 0.020 * sm(-0.6, 1.0, field(346, 1.8, 5.0))
        # тёмная развилка «V» посередине
        v = np.minimum(np.abs(X - 0.55 * (Y + 0.25)), np.abs(X + 0.75 * (Y + 0.25))) + 0.03 * field(342, 4, 3.6) - 0.055
        v = np.maximum(v, np.maximum(-0.30 - Y, np.abs(Z) - 0.40))
        ln = np.maximum(np.minimum(ln, v), -0.16 * (cm + 1.2))         # пыль не выходит за край облака
        lum = em @ np.array([0.35, 0.45, 0.2], np.float32)
        t = sm(-0.8, 0.9, 0.7 * field(343, 1.8, 5.0) - 1.3 * X - 0.5 * Y)
        em = em * (0.55 + 0.45 * t)[..., None] + mix((lum * (1 - t) * 1.1, [0.45, 0.62, 0.85]), (lum * t * 1.1, [1.0, 0.28, 0.42]))
        return em, d, [sheets(351, 2.6), ln, sheets(361, 3.6)]
    if name == "helix":
        return shell_nebula(401, 0.39, 0.095, 0.13, 0.30, 1.35, 0.0, 0.95)
    if name == "ring":
        return shell_nebula(431, 0.29, 0.120, 0.30, 0.55, 0.45, 0.05, 0.0, 1.42, (0.03, 0.42, 0.36), 0.16)
    if name == "n4449":
        return irregular(501, (0.60, 0.44, 0.48), 1)
    if name == "n1427a":
        return irregular(541, (0.66, 0.34, 0.42), 1)
    if name in ("cena", "herca", "qso", "m87"):
        return radio(name)
    return {"crab": crab, "veil": veil, "butterfly": butterfly, "dumbbell": dumbbell, "rosette": rosette, "crescent": crescent, "jelly": jelly, "trunk": trunk, "pillars": pillars, "horse": horse, "cat": cat}[name]()


NAMES = ["crab", "horse", "carina", "pillars", "orion", "helix", "ring", "cat", "veil", "cena", "herca", "qso", "m87", "n4449", "n1427a",
         "butterfly", "dumbbell", "rosette", "crescent", "jelly", "trunk"]


def look(em, du, axis):
    """Вид вдоль оси: 0 спереди, 2 сбоку, 1 сверху."""
    e = np.moveaxis(em, axis, 0); d = np.moveaxis(du, axis, 0)
    T = np.exp(-np.cumsum(d, 0)[..., None] * STEP * np.array([0.85, 1.0, 1.2]))
    im = (e * T).sum(0) * STEP
    return np.moveaxis(im, 0, 1) if axis == 2 else im


# Средний цвет на экране у настоящих туманностей (измерен): к нему подтягиваем каналы
TONE = {"crab": (.62, .53, .42), "orion": (.45, .29, .29), "carina": (.53, .40, .46), "pillars": (.30, .33, .37),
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
        out = build(name); em, du = out[:2]; ph = out[2] if len(out) > 2 else None
        # за край куба и шара отрисовки вещество не выходит; сам край рваный
        w = 0.05 * np.abs(field(990, 4, 3.4))
        edge = sm(0.83, 0.74, np.maximum(np.maximum(np.abs(X), np.abs(Y)), np.abs(Z)) + w) * sm(0.99, 0.86, np.sqrt(X * X + Y * Y + Z * Z) + w)
        em = np.maximum(em, 0) * edge[..., None]; du = np.maximum(du, 0) * edge
        # одинаковая экспозиция со всех сторон: по яркости трёх видов
        ce, cd = compose(name, em, du, ph)
        V = [look(ce, cd, a) for a in (0, 1, 2)]
        if name in TONE:
            for _ in range(2):
                P = np.concatenate([v.reshape(-1, 3) for v in V]); l = P.sum(-1); a, b = np.percentile(l[l > l.max() * 0.01], (35, 93))
                cur = P[(l > a) & (l < b)].mean(0); tgt = np.asarray(TONE[name]) ** 2.2
                q = np.clip((tgt / tgt.sum()) / (cur / cur.sum()), 0.4, 2.5) ** 0.7
                em = em * (q.astype(np.float32) if name != 'veil' else 1); ce = ce * q.astype(np.float32); V = [v * q for v in V]
        p = np.mean([np.percentile(v.max(-1), 98.5) for v in V])
        k = {"orion": 0.75, "carina": 1.0, "horse": 0.6, "pillars": 0.30, "helix": 1.1, "ring": 1.2, "crab": 1.0, "veil": 1.3, "cat": 1.1, "n4449": 0.9, "n1427a": 0.9, "cena": 1.6, "m87": 1.6, "qso": 1.8, "herca": 0.30, "trunk": 0.6, "rosette": 1.0, "crescent": 1.2, "jelly": 1.2, "butterfly": 1.1, "dumbbell": 1.0}.get(name, 1.25) / p
        em *= k
        if prev:
            im = np.concatenate([V[0] * k, quarter(ce * k, cd), V[2] * k, V[1] * k], 1)
            mx = im.max(-1, keepdims=True)
            im = 0.45 * (1 - np.exp(-im * 0.85)) + 0.55 * im / np.maximum(mx, 1e-5) * (1 - np.exp(-mx * 0.85))
            im = im ** (1 / 2.2) * 0.86
            Image.fromarray((np.clip(im, 0, 1) * 255).astype(np.uint8)).resize((1280, 320), 3).save(os.path.join(prev, name + ".png"))
        m = min(float(np.percentile(em.max(-1), 99.97)), 45.0)
        E = np.clip(em / m, 0, 1) ** (1 / 3)
        Dm = np.clip(du / 60.0, 0, 1) ** 0.5
        C = 15
        for tag, A in (("", E), ("_d", Dm)) + ((("_s", np.clip(np.stack(ph, -1) / PHI, -1, 1) * 0.5 + 0.5),) if ph else ()):
            big = np.zeros((C * N, C * N) + A.shape[3:], np.uint8)
            for q in range(N):
                big[q // C * N:(q // C + 1) * N, q % C * N:(q % C + 1) * N] = A[q] * 255 + 0.5
            Image.fromarray(big).save(os.path.join(OUT, name + tag + ".jpg"), quality=96 if tag == "_s" else 92, **({"subsampling": 0} if tag != "_d" else {}))
        print(f"{name} {m:.4f}", flush=True)


if __name__ == "__main__":
    main()
