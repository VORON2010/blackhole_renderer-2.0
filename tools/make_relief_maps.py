# Измеренные высоты (USGS) -> карты рельефа для шейдера, 4096x2048.
# R, G - наклон на восток и север, сжатый t / (1 + |t|); B - высота 0..1.
# Запуск: python make_relief_maps.py ПАПКА_TIF ВЫХОД
import sys, os, glob
import numpy as np, rasterio
from rasterio.enums import Resampling
from scipy.ndimage import gaussian_filter
from PIL import Image
W, H = 4096, 2048
B = {'mercury': ('Mercury*DEM*', 2439.4e3), 'ceres': ('Ceres_Dawn*', 470e3), 'vesta': ('Vesta_Dawn*', 262.7e3),
     'charon': ('Charon*DEM*', 606e3), 'pluto': ('Pluto*DEM*', 1188.3e3)}
want = sys.argv[3].split(',') if len(sys.argv) > 3 else B
for name in want:
    pat, R = B[name]
    fs = glob.glob(os.path.join(sys.argv[1], pat))
    if not fs: print(name, 'нет файла'); continue
    with rasterio.open(fs[0]) as d:
        a = d.read(1, out_shape=(H, W), resampling=Resampling.average, masked=True).astype(np.float64)
        sc = 0.5 if name == 'mercury' else (d.scales[0] or 1.0)   # у Меркурия шаг файла 0.5 м
        left = d.bounds.left
        print(name, d.width, d.height, d.dtypes[0], 'nodata', d.nodata, 'scale', sc, 'left %.0f' % left, 'R', d.crs.to_dict().get('R') or d.crs.to_dict().get('a'), 'lon0', d.crs.to_dict().get('lon_0'), flush=True)
    bad = np.ma.getmaskarray(a)
    h = a.filled(np.nan) * sc
    if name == 'vesta' or name == 'ceres' or np.nanmedian(np.abs(h)) > 0.5 * R:
        if np.nanmedian(h) > 0.5 * R: h = h - R
    lon0 = d.crs.to_dict().get('lon_0') or 0.0
    if abs(lon0) > 90: h = np.roll(h, W // 2, 1)     # карта 0..360 -> -180..180
    # нулевой меридиан карты высот чуть не совпадает со снимком: сдвиг найден корреляцией
    h = np.roll(h, {'ceres': 4, 'vesta': 8}.get(name, 0), 1)
    if name in ('ceres', 'vesta'):
        # высоты даны от шара, а тело сплюснуто: убираем сплюснутость, остаются горы и кратеры
        s2 = np.sin((0.5 - (np.arange(H) + .5) / H) * np.pi) ** 2
        c = np.polyfit(s2, np.nanmean(h, 1), 1)
        h = h - np.polyval(c, s2)[:, None]
    bad = ~np.isfinite(h)
    # где не мерили - ровно, на уровне соседей
    w = gaussian_filter((~bad).astype(float), 40, mode=('nearest', 'wrap'))
    f = gaussian_filter(np.where(bad, 0, h), 40, mode=('nearest', 'wrap')) / np.maximum(w, 1e-4)
    m = np.nanmedian(h); k = np.clip(w * 5, 0, 1); k = k * k * (3 - 2 * k)
    f = f * k + m * (1 - k)
    soft = np.clip(gaussian_filter((~bad).astype(float), 6, mode=('nearest', 'wrap')) * 2 - 1, 0, 1)
    h = np.where(bad, f, h * soft + f * (1 - soft))
    lo, hi = np.percentile(h, [0.01, 99.99]); h = np.clip(h, lo, hi)
    lat = (0.5 - (np.arange(H) + .5) / H) * np.pi
    dx = 2 * np.pi / W * R * np.maximum(np.cos(lat), 0.03)[:, None]
    dy = np.pi / H * R
    se = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) / (2 * dx)
    sn = np.zeros_like(h); sn[1:-1] = (h[:-2] - h[2:]) / (2 * dy)
    enc = lambda t: t / (1 + np.abs(t)) * .5 + .5
    o = np.stack([enc(se), enc(sn), (h - lo) / (hi - lo)], -1)
    Image.fromarray((np.clip(o, 0, 1) * 255 + .5).astype(np.uint8)).save(os.path.join(sys.argv[2], name + '_relief.jpg'), quality=95, subsampling=0)
    print('  %s: перепад %.1f км, hr = %.5f, без данных %.0f%%' % (name, (hi - lo) / 1e3, (hi - lo) / R, 100 * bad.mean()), flush=True)
