# Карты настоящих спутников и карликовых планет -> assets/planets/moons/*.jpg (4096x2048).
# Источники: USGS Astrogeology (WMS, simple cylindrical) и карты П. Шенка для спутников
# Сатурна (NASA/JPL, PIA18434-18439). Сами поверхности не рисуем: только сводим к одной
# сетке долгот (0 в середине, восток вправо), гасим усиленный цвет и закрываем места,
# которые ни один аппарат не снимал, отражением соседней широты.
# Запуск: python make_moon_maps.py ПАПКА_WMS ПАПКА_JPL ВЫХОД
import sys, os
import numpy as np
from concurrent.futures import ThreadPoolExecutor
from PIL import Image
from scipy.ndimage import gaussian_filter
Image.MAX_IMAGE_PIXELS = None
W, H = 4096, 2048

def load(p):
    im = Image.open(p)
    im.draft('RGB', (W, H))
    return np.asarray(im.convert('RGB').resize((W, H), Image.LANCZOS), np.float32) / 255

def lum(a): return a @ np.array([0.3, 0.55, 0.15], np.float32)

def fill(a, bad):
    # столбец за столбцом: за границей снятого - зеркало снятого, шов размыт
    from scipy.ndimage import binary_dilation, binary_opening
    bad = binary_dilation(binary_opening(bad, iterations=2), iterations=6)
    if not bad.any(): return a
    ok = ~bad
    y = np.arange(H)[:, None]
    has = ok.any(0)
    top = np.where(has, ok.argmax(0), 0)
    bot = np.where(has, H - 1 - ok[::-1].argmax(0), H - 1)
    yy = np.where(y > bot, 2 * bot - y, np.where(y < top, 2 * top - y, y))
    span = np.maximum(bot - top, 1)
    yy = top + np.abs((yy - top) % (2 * span))
    yy = np.where(yy > bot, 2 * bot - yy, yy)
    out = np.take_along_axis(a, np.clip(yy, 0, H - 1)[..., None], 0)
    # дырки внутри снятого - размытым соседом
    inner = bad & (y >= top) & (y <= bot)
    if inner.any():
        w = gaussian_filter(ok.astype(np.float32), 25, mode=('nearest', 'wrap'))
        for c in range(3):
            b = gaussian_filter(np.where(ok, a[..., c], 0), 25, mode=('nearest', 'wrap')) / np.maximum(w, 1e-3)
            out[..., c] = np.where(inner, b, out[..., c])
    return out

def cap(a, bad):
    # Большие неснятые области (полярная ночь при пролёте): ровный средний тон тела и
    # поверх - только мелкая фактура соседней широты. Крупные пятна не выдумываем.
    from scipy.ndimage import binary_dilation, binary_opening
    b = binary_dilation(binary_opening(bad, iterations=2), iterations=10)
    m = fill(a, bad)
    low = np.stack([gaussian_filter(m[..., c], 45, mode=('nearest', 'wrap')) for c in range(3)], -1)
    w = gaussian_filter((~b).astype(np.float32), 90, mode=('nearest', 'wrap'))[..., None]
    k = np.clip(w * 2.2, 0, 1); k = k * k * (3 - 2 * k)
    mean = np.median(a[~b], 0)
    det = np.clip((m - low) * 0.7, -0.12, 0.12)
    f = low * k + mean * (1 - k) + det
    s = np.clip(gaussian_filter((~b).astype(np.float32), 8, mode=('nearest', 'wrap')) * 2 - 1, 0, 1)[..., None]
    return m * s + f * (1 - s)

def flat(a, k, s=170):
    # куски мозаики сняты разными камерами: выравниваем крупные пятна яркости
    l = lum(a)
    b = gaussian_filter(l, s, mode=('nearest', 'wrap'))
    return a * ((l.mean() / np.maximum(b, 0.02)) ** k)[..., None]

def ramp(a, stops, lo=1, hi=99):
    l = lum(a)
    p0, p1 = np.percentile(l, [lo, hi])
    t = np.clip((l - p0) / (p1 - p0), 0, 1)
    xs = np.linspace(0, 1, len(stops))
    return np.stack([np.interp(t, xs, [s[c] for s in stops]) for c in range(3)], -1).astype(np.float32)

def sat(a, k, tint=(1, 1, 1)):
    l = lum(a)[..., None]
    return (l + (a - l) * k) * np.array(tint, np.float32)

def poles(a):
    # у самых полюсов строка карты - одна точка: сводим к среднему
    y = np.arange(H)
    for r in range(24):
        for row in (r, H - 1 - r):
            k = 1 - r / 24
            a[row] = a[row] * (1 - k) + a[row].mean(0) * k
    return a

white = lambda a: a.min(-1) > 0.975
black = lambda a: a.max(-1) < 0.02
def saturn(tint, k, gain, g=1.0):
    def f(a):
        a = np.roll(a, W // 2, 1)
        # стык карты: у краёв листа чёрная полоска в пару пикселей
        m = W // 2; u = np.linspace(0, 1, 12)[None, :, None]
        a[:, m - 6:m + 6] = a[:, m - 8:m - 7] * (1 - u) + a[:, m + 7:m + 8] * u
        return np.clip(sat(a, k, tint) * gain, 0, 1) ** g
    return f

JOBS = {
 'io':       ('w', lambda a: sat(a, 0.8, (1.08, 1.0, 0.82)) * 1.12),
 'europa':   ('w', lambda a: ramp(flat(fill(a, black(a)), .35), [(.42,.27,.18), (.70,.58,.46), (.88,.84,.77), (.97,.96,.94)], .3)),
 'ganymede': ('w', lambda a: ramp(flat(fill(a, black(a)), .35), [(.25,.21,.18), (.45,.40,.35), (.66,.62,.57), (.93,.92,.90)], .5, 99.8)),
 'callisto': ('w', lambda a: ramp(flat(fill(a, black(a)), .7), [(.15,.12,.10), (.32,.27,.23), (.52,.47,.42), (.93,.92,.90)], .5, 99.9)),
 'titan':    ('w', lambda a: ramp(flat(cap(a, white(a)), .3), [(.22,.13,.06), (.50,.33,.16), (.74,.55,.30)])),
 'triton':   ('w', lambda a: np.clip(sat(cap(a, white(a)), .28, (1.06, .98, .95)) * 1.15 + .06, 0, 1)),
 'pluto':    ('w', lambda a: ramp(cap(a, white(a)), [(.20,.10,.06), (.46,.29,.19), (.76,.63,.50), (.94,.89,.82), (.97,.95,.92)], .5)),
 'charon':   ('w', lambda a: ramp(cap(a, white(a)), [(.27,.23,.22), (.47,.44,.43), (.63,.61,.60), (.85,.84,.83)], .5, 99.7)),
 'ceres':    ('w', lambda a: ramp(fill(a, black(a)), [(.13,.12,.115), (.30,.29,.28), (.44,.43,.42), (.95,.95,.96)], .3, 99.97)),
 'vesta':    ('w', lambda a: ramp(flat(fill(a, black(a)), .6), [(.20,.18,.16), (.42,.39,.35), (.62,.59,.54), (.88,.86,.82)], .3, 99.8)),
 'enceladus':('j', saturn((1.0, 1.0, 1.02), .16, 1.45, .8)),
 'rhea':     ('j', saturn((1.02, 1.0, .97), .16, 1.2)),
 'dione':    ('j', saturn((1.02, 1.0, .97), .14, 1.2)),
 'tethys':   ('j', saturn((1.02, 1.0, .98), .14, 1.25)),
 'mimas':    ('j', saturn((1.01, 1.0, .98), .14, 1.2)),
 'iapetus':  ('j', saturn((1.06, .98, .88), .5, 1.15)),
}

def run(name):
    src, f = JOBS[name]
    p = os.path.join(sys.argv[1 if src == 'w' else 2], name + '.jpg')
    if not os.path.exists(p): return name + ' нет файла'
    a = poles(np.clip(f(load(p)), 0, 1))
    Image.fromarray((a * 255 + .5).astype(np.uint8)).save(os.path.join(sys.argv[3], name + '.jpg'), quality=92, subsampling=0)
    return name + ' ok'

if __name__ == '__main__':
    os.makedirs(sys.argv[3], exist_ok=True)
    with ThreadPoolExecutor(3) as ex:
        for r in ex.map(run, sys.argv[4].split(',') if len(sys.argv) > 4 else JOBS): print(r, flush=True)
