# Замеры цвета и яркости туманностей по зонам 40 x 40 (звёзды убраны) для калибровки объёма
# в assets/NebBake.glsl. Рисунка в них нет - только средний цвет зоны.
# python tools/make_zone_targets.py  ->  assets/sky/neb_zones.png (14 плиток друг под другом)
import os
import numpy as np
from PIL import Image
import make_measured_volumes as V

Z = 40
# порядок плиток - как ZoneRow() в NebBake.glsl
ROW = ["crab", "horse", "carina", "pillars", "orion", "helix", "ring", "cat", "veil", "trifid", "bubble", "bug", "cena", "herca"]
out = np.zeros((Z * len(ROW), Z, 3), np.uint8)
for k, name in enumerate(ROW):
    o = V.OBJ[name]
    im = V.remove_stars(V.load(o["src"], k > 8 and o.get("pad", False), o.get("crop")))
    bg = np.percentile(im.reshape(-1, 3), 0.5, axis=0)
    im = np.clip((im - bg) / (1 - bg), 0, 1) ** 2.2
    a = np.stack([np.asarray(Image.fromarray(im[..., c].astype(np.float32), "F").resize((Z, Z), Image.BOX)) for c in range(3)], -1)
    out[k * Z:(k + 1) * Z] = np.clip(a, 0, 1) ** (1 / 3) * 255 + 0.5
Image.fromarray(out).save(os.path.join(V.M.ROOT, "assets", "sky", "neb_zones.png"))
