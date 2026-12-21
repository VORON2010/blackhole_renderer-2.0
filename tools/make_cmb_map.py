# Карта реликтового излучения: «Планк», SMICA (ESA / Planck Collaboration), развёртка
# в галактических координатах -> развёртка 4096 x 2048 в экваториальных,
# в тех же осях, что карта звёзд NASA (центр - RA 0, прямое восхождение растёт влево).
#
# python tools/make_cmb_map.py исходник.jpg
import os
import sys
import numpy as np
from PIL import Image
from scipy import ndimage

Image.MAX_IMAGE_PIXELS = None
im = np.asarray(Image.open(sys.argv[1]).convert("RGB"), np.float32)
W, H = 4096, 2048
ra = -((np.arange(W) + 0.5) / W - 0.5) * 2 * np.pi
de = (0.5 - (np.arange(H) + 0.5) / H) * np.pi
RA, DE = np.meshgrid(ra, de)
v = np.stack([np.cos(DE) * np.cos(RA), np.cos(DE) * np.sin(RA), np.sin(DE)], -1)
M = np.array([[-0.0548755604, -0.8734370902, -0.4838350155],
              [0.4941094279, -0.4448296300, 0.7469822445],
              [-0.8676661490, -0.1980763734, 0.4559837762]])
g = v @ M.T
l = np.arctan2(g[..., 1], g[..., 0]); b = np.arcsin(np.clip(g[..., 2], -1, 1))
h0, w0 = im.shape[:2]
# яркость исходника -> отклонение температуры -> привычная палитра «Планка»: синее холоднее
lum = im @ np.array([0.4, 0.5, 0.1], np.float32)
srt = np.sort(lum[::7, ::7].ravel())
q = np.searchsorted(srt, lum).astype(np.float32) / len(srt)
P = np.array([[0, 20, 110], [40, 110, 200], [150, 205, 225], [245, 238, 215], [250, 190, 90], [220, 90, 25], [110, 15, 10]], np.float32)
X = np.array([0.0, 0.12, 0.33, 0.5, 0.67, 0.88, 1.0])
im = np.stack([np.interp(q, X, P[:, k]) for k in range(3)], -1).astype(np.float32)
col = np.mod(0.5 - l / (2 * np.pi), 1) * w0; row = (0.5 - b / np.pi) * h0
out = np.stack([ndimage.map_coordinates(im[..., k], [row, col], order=1, mode="nearest") for k in range(3)], -1)
d = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "assets", "sky", "cmb_planck.jpg")
Image.fromarray(np.clip(out + 0.5, 0, 255).astype(np.uint8)).save(d, quality=92, subsampling=0)
