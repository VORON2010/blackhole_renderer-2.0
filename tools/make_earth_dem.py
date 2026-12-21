"""Рельеф суши и дна Земли (ETOPO, NOAA) -> earth_dem.jpg для чужих миров с океанами.
R, G - наклон на восток и север, сжатый t / (1 + |t|); B - высота, 0.5 - уровень моря, шкала корневая.
Запуск: python -I tools/make_earth_dem.py etopo.nc assets/planets/earth_dem.jpg
"""
import sys
import numpy as np, scipy.io
from PIL import Image
W, H = 4096, 2048
f = scipy.io.netcdf_file(sys.argv[1], mmap=False)
h = f.variables['altitude'][:].astype(np.float32)[::-1, :-1]
h = np.asarray(Image.fromarray(h).resize((W, H), Image.BICUBIC))
lat = (0.5 - (np.arange(H) + .5) / H) * np.pi
R = 6371e3
se = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) / (4 * np.pi / W * R * np.maximum(np.cos(lat), .03)[:, None])
sn = np.zeros_like(h); sn[1:-1] = (h[:-2] - h[2:]) / (2 * np.pi / H * R)
enc = lambda t: t / (1 + np.abs(t)) * .5 + .5
b = .5 + .5 * np.sign(h) * np.sqrt(np.minimum(np.abs(h) / 8500., 1))
Image.fromarray((np.clip(np.stack([enc(se * 8), enc(sn * 8), b], -1), 0, 1) * 255 + .5).astype(np.uint8)).save(sys.argv[2], quality=94, subsampling=0)
ys = (np.arcsin(np.linspace(-.9999, .9999, 1500)) / np.pi + .5) * H     # равные площади
print(', '.join('%.3f' % x for x in np.quantile(b[ys.astype(int)], np.linspace(0, 1, 17))))
