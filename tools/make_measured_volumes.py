# Туманности по замерам: со снимка (Хаббл, ESO) снимается только грубая раскладка - силуэт,
# толщина и цвет по зонам (сетка около 40 x 40). Сам снимок в объём не кладётся: всё мельче
# зоны - нити, комки, кромки, прожилки пыли - честный трёхмерный шум и свет звезды.
#
#   shell - планетарные (Улитка, Кольцо, Кошачий Глаз): бочка вокруг белого карлика, радиус
#           оболочки замерен по каждому направлению;
#   gas   - облако газа: толщина растёт к середине облака, середина слоя гуляет по глубине;
#   solid - то же плюс непрозрачные тела пыли (Столпы, Конская Голова): силуэт тела замерен,
#           сечение круглое, светится тонкая кожа тела, внутри темно.
#
# Выход: assets/sky/volumes/<имя>.jpg и <имя>_d.jpg (формат как у make_nebula_volumes.py),
# печатает gain -> kVolGain в src/SkyObjects.h. Снимки-образцы - tools/ref_photos (не в git,
# страницы esahubble.org / eso.org: heic0515a eso0202a eso1250a heic1501a heic0601a eso0907a
# heic1310a heic0414a heic1520a eso0930a heic1608a heic0910h eso0903a opo1247a).
#
# python tools/make_measured_volumes.py [имя ...]      NEB_PREVIEW=папка - виды 0/45/90/сверху
import os
import sys
import numpy as np
from PIL import Image
from scipy import ndimage

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import make_nebula_volumes as M          # та же сетка, шум и превью

N, X, Y, Z, STEP, g = M.N, M.X, M.Y, M.Z, M.STEP, M.g
REF = os.path.join(M.ROOT, "tools", "ref_photos")
AT = 1024
ZONE = N / 40 / 2.0                       # размытие замеров: зона ~1/40 кадра
SLOT = {"crab": 0, "horse": 1, "carina": 2, "pillars": 3, "orion": 4, "helix": 5, "ring": 6, "cat": 7, "veil": 8,
        "cena": 9, "herca": 10, "trifid": 23, "bubble": 24, "bug": 25}

# detail: (масштаб нитей, сила, острота) - характер мелочи у каждой своей
OBJ = {
    "crab":    dict(src="heic0515a", mode="gas", depth=0.60, detail=(5.0, 0.9, 1.0), gx=1.1),
    "horse":   dict(src="eso0202a", mode="solid", depth=0.45, body="dark", body_z=-0.20, detail=(3.0, 0.55, 0.4), gx=1.25),
    "carina":  dict(src="eso1250a", mode="gas", depth=0.42, lanes=1.0, detail=(4.0, 0.7, 0.5), gx=1.45),
    "pillars": dict(src="heic1501a", mode="solid", depth=0.40, body="brown", body_z=-0.12, detail=(3.5, 0.55, 0.4), gx=1.25),
    "orion":   dict(src="heic0601a", mode="gas", depth=0.40, lanes=0.7, bowl=0.30, detail=(4.0, 0.75, 0.4), gx=1.6),
    "helix":   dict(src="eso0907a", mode="shell", kz=1.05, wk=0.42, detail=(5.5, 0.75, 0.5), arcs=1.0),
    "ring":    dict(src="heic1310a", mode="shell", kz=1.15, wk=0.30, detail=(6.0, 0.70, 0.6), petals=1.0, gx=1.15),
    "cat":     dict(src="heic0414a", mode="shell", kz=1.00, wk=0.50, detail=(5.0, 0.7, 0.5), gx=1.6),
    "veil":    dict(src="heic1520a", mode="gas", depth=0.12, pad=True, detail=(6.0, 1.1, 1.3), gx=1.3),
    # crop - квадрат снимка (x, y, сторона)
    "cena":    dict(src="eso0903a", mode="gas", depth=0.55, crop=(197, 224, 900), detail=(4.0, 0.3, 0.3)),
    "herca":   dict(src="opo1247a", mode="gas", depth=0.30, pad=True, detail=(4.0, 0.5, 0.5)),
    "trifid":  dict(src="eso0930a", mode="gas", depth=0.50, crop=(0, 800, 1280), lanes=1.0, detail=(4.0, 0.7, 0.5), gx=1.4),
    "bubble":  dict(src="heic1608a", mode="gas", depth=0.55, detail=(4.0, 0.6, 0.5), gx=1.3),
    "bug":     dict(src="heic0910h", mode="gas", depth=0.35, pad=True, detail=(5.0, 0.8, 0.8), gx=1.3),
}


def load(name, pad, crop=None):
    im = np.asarray(Image.open(os.path.join(REF, name + ".jpg")).convert("RGB"), np.float32) / 255
    h, w = im.shape[:2]
    if crop:
        x, y, s = crop; im = im[y:y + s, x:x + s]
    elif pad:
        s = max(h, w); bg = np.percentile(im.reshape(-1, 3), 5, axis=0)
        out = np.empty((s, s, 3), np.float32); out[:] = bg
        out[(s - h) // 2:(s - h) // 2 + h, (s - w) // 2:(s - w) // 2 + w] = im
        im = out
    else:
        s = min(h, w); im = im[(h - s) // 2:(h - s) // 2 + s, (w - s) // 2:(w - s) // 2 + s]
    return np.asarray(Image.fromarray((im * 255 + 0.5).astype(np.uint8)).resize((AT, AT), Image.LANCZOS), np.float32) / 255


def remove_stars(im):
    """Звёзды в замер не идут: их не удерживает раскрытие ни одним отрезком, нити - удерживает."""
    L = im.max(-1)
    mask = np.zeros(L.shape, bool)
    for n, t in ((9, 0.07), (23, 0.12), (45, 0.16)):
        se = [np.ones((1, n), bool), np.ones((n, 1), bool), np.eye(n, dtype=bool), np.eye(n, dtype=bool)[::-1]]
        mask |= L - np.max([ndimage.grey_opening(L, footprint=s) for s in se], 0) > t
    mask = ndimage.binary_dilation(mask, iterations=3)
    w = (~mask).astype(np.float32); out = im.copy()
    for s in (2.0, 5.0, 12.0, 30.0):
        num = np.stack([ndimage.gaussian_filter(out[..., c] * w, s) for c in range(3)], -1)
        den = ndimage.gaussian_filter(w, s)[..., None]
        hole = (w < 0.5) & (den[..., 0] > 0.02)
        out[hole] = (num / np.maximum(den, 1e-4))[hole]
        w = np.maximum(w, hole.astype(np.float32))
    return out


def noise2(seed, k, n):
    f = ndimage.gaussian_filter(np.random.default_rng(seed).standard_normal((n, n)), n / k / 2.5, mode="wrap")
    return (f - f.mean()) / f.std()


def shrink(a):
    return np.stack([np.asarray(Image.fromarray(a[..., c].astype(np.float32), "F").resize((N, N), Image.BOX)) for c in range(a.shape[-1])], -1)


def measure(name):
    """Грубые замеры: цвет зон (линейный свет), силуэт. Мелочи в них нет."""
    o = OBJ[name]
    im = remove_stars(load(o["src"], o.get("pad", False), o.get("crop")))
    bg = np.percentile(im.reshape(-1, 3), 0.5, axis=0)
    im = np.clip((im - bg) / (1 - bg), 0, 1)
    P = shrink(im ** 2.2)
    # край облака рваный, а не рамка снимка
    u = (np.arange(N) + 0.5) / N * 2 - 1
    yy, xx = np.meshgrid(u, u, indexing="ij")
    q = (np.abs(xx) ** 3 + np.abs(yy) ** 3) ** (1 / 3) + 0.09 * noise2(900 + SLOT[name], 5, N) + 0.04 * noise2(901 + SLOT[name], 16, N)
    P *= M.sm(0.92, 0.52, q)[..., None]
    C = np.stack([ndimage.gaussian_filter(P[..., c], ZONE) for c in range(3)], -1)
    return P, C, q


def front(e, du):
    """Проход луча спереди - как в PhotoVol: свет * (1 + пропускание шага) / 2, затем гашение."""
    ab = np.exp(-du[..., None] * STEP * np.array([0.85, 1.0, 1.2], np.float32))
    T = np.cumprod(np.concatenate([np.ones_like(ab[:1]), ab[:-1]], 0), 0)
    return (T * e * (0.5 + 0.5 * ab)).sum(0) * STEP


def inflate(mask, k, cap):
    """Половина толщины по силуэту: у узкого сечение круглое, широкое не толще cap."""
    d = ndimage.distance_transform_edt(mask) / N * 2 / 1.2
    r = ndimage.maximum_filter(d, size=int(N * 0.15) | 1)
    return np.minimum(np.sqrt(np.maximum(d * (2 * r - d), 0)) * k + 0.01 * mask, cap)


def detail(seed, k0, amp, sharp):
    """Мелочь в 3D: гребни (нити, кромки) поверх комков, среднее 1."""
    r = M.rmf(seed, k0, 3, 0.0)
    f = M.field(seed + 30, k0 * 0.6, 3.6); cl = M.field(seed + 40, k0 * 2.5, 2.6)
    if sharp > 0.9:      # нити: тонкие гребни без искривления, между ними почти пусто
        r = np.maximum(M.rmf(seed + 50, k0 * 1.6, 3, 0.0), 0) ** 3.0
        return (lambda D: (D / D.mean()).astype(np.float32))(np.exp(amp * 0.25 * f) * (0.06 + r))
    D = np.exp(amp * ((r - r.mean()) / r.std() * (0.25 + 0.30 * sharp) + 0.40 * f + 0.55 * cl))
    return (D / D.mean()).astype(np.float32)


def build(name):
    o = OBJ[name]; sl = SLOT[name]
    P, C, qv = measure(name)
    Lc = C @ np.array([0.3, 0.5, 0.2], np.float32)
    D = detail(800 + sl * 10, *o["detail"])
    lowz = ndimage.gaussian_filter(np.random.default_rng(720 + sl).standard_normal((N, N)), N / 9, mode="wrap"); lowz /= lowz.std()
    du = np.zeros((N, N, N), np.float32)
    if o["mode"] == "shell":
        yy, xx = np.meshgrid(-g, g, indexing="ij")
        w = Lc / Lc.sum(); cx, cy = (w * xx).sum(), (w * yy).sum()
        th = np.arctan2(yy - cy, xx - cx); rho = np.hypot(xx - cx, yy - cy)
        ang = np.linspace(-np.pi, np.pi, 90, endpoint=False); Rr = np.linspace(0, 0.8, 120)
        prof = np.stack([ndimage.map_coordinates(Lc, [(-(cy + np.sin(a) * Rr) - g[0]) / STEP, (cx + np.cos(a) * Rr - g[0]) / STEP], order=1) for a in ang])
        prof = ndimage.gaussian_filter(prof, (3, 2), mode=("wrap", "nearest"))
        Rs = ndimage.gaussian_filter1d(Rr[np.argmax(prof * (Rr > 0.05), 1)], 4, mode="wrap")
        Rmap = np.interp(th, ang, Rs, period=2 * np.pi)
        r3 = np.sqrt(rho[None] ** 2 + (Z / o["kz"]) ** 2) + 0.04 * M.field(740 + sl, 4, 3.6) * Rmap[None]
        W = np.exp(-((r3 - Rmap[None]) / (o["wk"] * Rmap[None])) ** 2)
        W += 0.06 * np.exp(-(Z / (0.25 * rho[None] + 0.06)) ** 2) * M.sm(0.9, 1.3, rho / np.maximum(Rmap, 1e-3))[None]
        Fw = front(np.repeat(W[..., None], 3, -1), du)
        e = W[..., None] * (C / np.maximum(Fw, 1e-9))[None] * D[..., None]
        Rm = float(np.median(Rs)); ff = M.field(745 + sl, 5, 3.6)
        if o.get("arcs"):
            # внешнее кольцо Улитки наклонено к внутреннему на ~60 градусов: видно двумя дугами
            cb, sb = np.cos(1.0), np.sin(1.0)
            xx3, zz3 = (X - cx) * cb - Z * sb, (X - cx) * sb + Z * cb
            aa = np.sqrt(xx3 ** 2 + ((Y - cy) * 1.1) ** 2)
            ring2 = np.exp(-(((aa - Rm * 1.45 - 0.03 * ff) / (0.16 * Rm)) ** 2 + ((zz3 - 0.03 * ff) / (0.13 * Rm)) ** 2))
            e += ring2[..., None] * np.array([1.0, 0.30, 0.10], np.float32) * float(C.max()) * 0.9 * D[..., None]
        if o.get("petals"):
            # гало Кольца: слабые лепестки старого ветра вокруг яркого кольца
            th3 = np.arctan2(Y - cy, X - cx); L3 = np.sqrt((X - cx) ** 2 + (Y - cy) ** 2 + Z ** 2)
            sh = L3 - Rm * 1.75 * (1 + 0.10 * np.abs(np.sin(5.0 * th3 + 1.5 * np.sin(Z * 6))))
            e += (np.exp(-(sh / (0.05 * Rm)) ** 2) * (0.5 + 0.5 * ff) .clip(0))[..., None] * np.array([1.0, 0.22, 0.12], np.float32) * float(C.max()) * 0.18
        return e, du
    gm = ndimage.gaussian_filter(Lc, 2) > np.percentile(Lc, 30) * 0.6 + 1e-6
    gm = ndimage.binary_fill_holes(ndimage.binary_closing(gm, iterations=3))
    hg = ndimage.gaussian_filter(inflate(gm, o["depth"], 0.55) + 0.05, 3)
    zg = 0.10 * lowz + o.get("bowl", 0.0) * (X[0] ** 2 + Y[0] ** 2 - 0.25)
    Wg = np.exp(-((Z - zg[None]) / hg[None]) ** 2)
    if o.get("lanes"):
        # тёмные прожилки: где зона темнее соседей - пыль перед газом, форма прожилок из 3D-шума
        Lb = ndimage.gaussian_filter(Lc, 8)
        lane = np.clip(1.4 * (1 - Lc / np.maximum(Lb, 1e-6)), 0, 1) * (Lb > np.percentile(Lb, 40))
        streak = np.clip(M.rmf(760 + sl, 4.0, 3, 0.05) * 2.2 - 0.9, 0, 1)
        du += o["lanes"] * 90 * lane[None] * streak * np.exp(-((Z - (zg - 0.45 * hg)[None]) / (0.35 * hg[None])) ** 2)
    if o["mode"] != "solid":
        Fw = front(np.repeat(Wg[..., None], 3, -1), du)           # свет столбика по зоне = замер
        return Wg[..., None] * (C / np.maximum(Fw, 1e-9))[None] * D[..., None], du
    # тело пыли: силуэт по замеру (тёмное на фоне или бурое на бирюзовом), сглажен до зоны
    Ls = ndimage.gaussian_filter(P @ np.array([0.3, 0.5, 0.2], np.float32), 1.5)
    if o["body"] == "dark":
        s = np.clip(1.6 * (1 - Ls / np.maximum(ndimage.gaussian_filter(Ls, 30), 1e-6)) - 0.2, 0, 1)
    else:
        Pc = np.stack([ndimage.gaussian_filter(P[..., c], 1.5) for c in range(3)], -1)
        s = np.clip(((Pc[..., 0] - 0.85 * Pc[..., 2]) / np.maximum(Pc.max(-1), 1e-6) - 0.05) * 3.0, 0, 1)
        # верх колонн не бурый, а темнее бирюзового фона и без его синевы
        dk = np.clip(1.5 * (1 - Ls / np.maximum(ndimage.gaussian_filter(Ls, 25), 1e-6)) - 0.15, 0, 1) * (Pc[..., 2] < 1.15 * Pc[..., 0] + 0.02)
        s = np.maximum(s, dk)
    s *= M.sm(0.86, 0.70, qv)                                    # тёмный край кадра - не тело
    sm_ = ndimage.binary_opening(ndimage.gaussian_filter(s, 1.0) > 0.45, iterations=1)
    lab, n = ndimage.label(sm_)
    if n:
        sz = ndimage.sum(sm_, lab, range(1, n + 1)); sm_ = np.isin(lab, 1 + np.nonzero(sz > N * N * 0.004)[0])
    hs = ndimage.gaussian_filter(inflate(sm_, 1.0, 0.45), 1.0)
    f4 = M.field(710 + sl, 14, 3.0); f5 = M.rmf(770 + sl, 6.0, 3, 0.04)
    zs = o["body_z"] + 0.04 * lowz
    inside = (np.abs(Z - zs[None]) < hs[None] * (1 + 0.08 * f4)) & (hs[None] > 0.012)
    sd = ndimage.distance_transform_edt(~inside) * STEP - ndimage.distance_transform_edt(inside) * STEP
    sd = sd + 0.010 * f4 + 0.012 * (f5 - 0.45)                    # рваная кромка - 3D
    du += 110 * M.sm(0.006, -0.010, sd) + 6 * np.exp(-np.maximum(sd, 0) / 0.012)
    skin = np.exp(-(sd / 0.010) ** 2)
    Wg = Wg * M.sm(-0.004, 0.02, sd)
    # газ позади тела светится, как светился бы без него: цвет зоны берём у соседнего газа
    wgt = 1 - np.clip(ndimage.gaussian_filter(sm_.astype(np.float32), 2) * 1.4, 0, 1)
    Cg = np.stack([ndimage.gaussian_filter(C[..., c] * wgt, 8) for c in range(3)], -1) / np.maximum(ndimage.gaussian_filter(wgt, 8), 1e-3)[..., None]
    Cg = Cg * (1 - wgt[..., None]) + C * wgt[..., None]
    eg = Wg[..., None] * (Cg / np.maximum(Wg.sum(0) * STEP, 1e-9)[..., None])[None]
    Fg = front(eg, du); Fs = front(np.repeat(skin[..., None], 3, -1), du)
    bm = ndimage.gaussian_filter(sm_.astype(np.float32), 1.0)
    Cb = np.stack([ndimage.gaussian_filter(P[..., c] * bm, ZONE) for c in range(3)], -1) / np.maximum(ndimage.gaussian_filter(bm, ZONE), 1e-3)[..., None]
    C = C * (1 - bm[..., None]) + Cb * bm[..., None]
    c = np.where(Fs > 1e-7, np.maximum(C - Fg, 0) / np.maximum(Fs, 1e-9), 0)
    kg = np.where((Fs < 1e-7) | (C < Fg), C / np.maximum(Fg, 1e-9), 1.0)
    return (eg * kg[None] + skin[..., None] * c[None]) * D[..., None], du


def main():
    names = [a for a in sys.argv[1:] if not a.startswith("--")] or list(OBJ)
    prev = os.environ.get("NEB_PREVIEW")
    for name in names:
        e, du = build(name)
        e = e * OBJ[name].get("gx", 1.0)
        # за край куба вещество не выходит, сам край рваный
        w = 0.05 * np.abs(M.field(990, 4, 3.4))
        edge = M.sm(0.82, 0.60, np.maximum(np.maximum(np.abs(X), np.abs(Y)), np.abs(Z)) + w) * M.sm(0.97, 0.74, np.sqrt(X * X + Y * Y + Z * Z) + w)
        e = (np.maximum(e, 0) * edge[..., None]).astype(np.float32); du = (np.maximum(du, 0) * edge).astype(np.float32)
        m = float(np.percentile(e.max(-1), 99.995))
        if prev:
            V = [M.look(e, du, a) for a in (0, 1, 2)]
            img = np.clip(np.concatenate([V[0], M.quarter(e, du), V[2], V[1]], 1), 0, 1) ** (1 / 2.2)
            Image.fromarray((img * 255).astype(np.uint8)).resize((1280, 320), 3).save(os.path.join(prev, name + ".png"))
        E = np.clip(e / m, 0, 1) ** (1 / 3); Dm = np.clip(du / 60.0, 0, 1) ** 0.5
        C = 15
        for tag, A in (("", E), ("_d", Dm)):
            big = np.zeros((C * N, C * N) + A.shape[3:], np.uint8)
            for q in range(N):
                big[q // C * N:(q // C + 1) * N, q % C * N:(q % C + 1) * N] = A[q] * 255 + 0.5
            Image.fromarray(big).save(os.path.join(M.OUT, name + tag + ".jpg"), quality=95, **({"subsampling": 0} if tag != "_d" else {}))
        print(f"{name} {m:.4f}", flush=True)


if __name__ == "__main__":
    main()
