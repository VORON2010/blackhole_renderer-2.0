"""Раскладка туманности для неба «Туманности» (assets/SkyBake.glsl).

Со снимка M8 (ESO 0936a) снимаются только числа: где лежат облака газа, какого они цвета,
где пыль. Каждое облако - вытянутое пятно (центр, наклон, два размера), сам снимок в игру
не попадает. Волокна, рваные края и звёздную россыпь шейдер считает сам.

python tools/fit_lagoon.py снимок.jpg   ->  assets/sky/lagoon.txt
Строки: G x y a b c r g b  - газ, D x y a b c k - пыль (exp(-q), q = a dx^2 + 2b dx dy + c dy^2),
S x y яркость r g b - яркие звёзды. Координаты - в ширинах кадра от центра, y вниз.
"""
import sys, time
import numpy as np
from PIL import Image
from scipy import ndimage as nd
import torch
torch.set_num_threads(3); torch.manual_seed(1)
NG, ND, OUT = 110, 70, 'assets/sky/lagoon.txt'
AG, AD = 90, 70                    # сколько пятен добавляет один круг --more
MORE, FIT = '--more' in sys.argv, 'shots/dec22/lagoon.npz'     # --more: продолжить, новые пятна туда, где ошибка больше

im = np.asarray(Image.open(sys.argv[1]).convert('RGB')).astype(np.float32) / 255
H, W = im.shape[:2]; lin = im ** 2.2
lum = lin @ np.array([.3, .55, .15], np.float32)
# звёзды убираем: низкий процентиль в окне, у ярких окно шире
def nostars(a, k): return np.stack([nd.gaussian_filter(nd.percentile_filter(a[..., c], 25, size=k), k * .22) for c in range(3)], -1)
small = lin.reshape(H, W, 3)[:H // 2 * 2, :W // 2 * 2].reshape(H // 2, 2, W // 2, 2, 3).mean((1, 3))
base = nostars(small, 5); wide = nostars(small, 17)
star = np.clip((base - wide).min(-1) / (wide.mean(-1) + .02) * 2 - .6, 0, 1)
star = nd.gaussian_filter(nd.maximum_filter(star, 5), 1.5)[..., None]; base = base * (1 - star) + wide * star

def grid(h, w):
    y, x = torch.meshgrid((torch.arange(h) + .5 - h / 2) / w, (torch.arange(w) + .5 - w / 2) / w, indexing='ij')
    return x.flatten(), y.flatten()
def quad(P, x, y):
    dx = x[None] - P[:, 0:1]; dy = y[None] - P[:, 1:2]
    c, s = torch.cos(P[:, 4:5]), torch.sin(P[:, 4:5])
    u = (dx * c + dy * s) * torch.exp(P[:, 2:3]); v = (dy * c - dx * s) * torch.exp(P[:, 3:4])
    return torch.exp(-(u * u + v * v))
def model(G, C, D, K, x, y):
    return (quad(G, x, y).T @ torch.nn.functional.softplus(C)) * torch.exp(-(quad(D, x, y).T @ torch.nn.functional.softplus(K)) * torch.tensor([[.75, 1., 1.15]]))

def init(n, prob, lo, hi):
    h, w = prob.shape; i = np.random.default_rng(3).choice(h * w, n, p=(prob / prob.sum()).ravel())
    P = torch.zeros(n, 5); P[:, 0] = torch.tensor((i % w + .5 - w / 2) / w); P[:, 1] = torch.tensor((i // w + .5 - h / 2) / w)
    r = torch.rand(n) * (hi - lo) + lo; P[:, 2] = r; P[:, 3] = r + torch.rand(n) * .5; P[:, 4] = torch.rand(n) * 3.14; return P
bl = base @ np.array([.3, .55, .15]); lo = nd.gaussian_filter(bl, 9)
G = init(NG, np.abs(nd.gaussian_gradient_magnitude(base[..., 0], 3)) + .004, 1.6, 3.4).requires_grad_()
D = init(ND, np.clip(lo - bl, 0, None) / (lo + .02) + .01, 2.8, 4.2).requires_grad_()
C = torch.full((NG, 3), -4.5).requires_grad_(); K = torch.full((ND, 1), -2.5).requires_grad_()
opt = torch.optim.Adam([{'params': [G, D], 'lr': .02}, {'params': [C, K], 'lr': .06}])
stages = [(8, 5), (4, 18), (2, 45)]
if MORE:
    with torch.no_grad():
        st = np.load(FIT); G0, D0, C0, K0 = (torch.tensor(st[k]) for k in 'GDCK')
        x, y = grid(H // 4, W // 4); t = nd.zoom(base, (H // 4 / base.shape[0], W // 4 / base.shape[1], 1), order=1)
        m = model(G0, C0, D0, K0, x, y).numpy().reshape(t.shape); e = np.sqrt(t + .004) - np.sqrt(np.clip(m, 0, None) + .004)
        up = nd.gaussian_filter(np.clip(e, 0, None).mean(-1), 1.2) ** 1.5; dn = nd.gaussian_filter(np.clip(-e, 0, None).mean(-1), 1.2) ** 1.5
        torch.manual_seed(len(G0)); r0 = 3.2 + min(len(G0) / 800, .6); G1, D1 = init(AG, up, r0, r0 + 1.1), init(AD, dn, r0 + .2, r0 + 1.3)
        G, D = torch.cat([G0, G1]).requires_grad_(), torch.cat([D0, D1]).requires_grad_()
        C = torch.cat([C0, torch.full((AG, 3), -5.)]).requires_grad_(); K = torch.cat([K0, torch.full((AD, 1), -3.)]).requires_grad_()
    opt = torch.optim.Adam([{'params': [G, D], 'lr': .010}, {'params': [C, K], 'lr': .05}]); stages = [(2, 45)]
t0 = time.time()
for step, (div, T) in enumerate(stages):
    w, h = W // div, H // div
    t = nd.zoom(nd.gaussian_filter(base, (div / 4, div / 4, 0)), (h / base.shape[0], w / base.shape[1], 1), order=1)
    t = torch.tensor(t.reshape(-1, 3), dtype=torch.float32); x, y = grid(h, w); n = 0
    while time.time() - t0 < T:
        sel = torch.randint(0, len(t), (min(len(t), 9000),))
        o = model(G, C, D, K, x[sel], y[sel])
        loss = ((o + .004).sqrt() - (t[sel] + .004).sqrt()).square().mean() * 100
        opt.zero_grad(); loss.backward(); opt.step(); n += 1
        with torch.no_grad(): G[:, 2:4].clamp_(.4, 5.4); D[:, 2:4].clamp_(1.4, 5.8)
        if n % 60 == 0:
            for g in opt.param_groups: g['lr'] *= .96
    print(div, n, 'err', round(loss.item(), 4), round(time.time() - t0, 1), flush=True)

# яркие звёзды: пятна заметно ярче окрестности
bg = nd.zoom(wide, (H / wide.shape[0], W / wide.shape[1], 1), order=1)
ex = np.clip(lin - bg, 0, None); el = nd.gaussian_filter(ex @ np.array([.3, .55, .15]), 2.2)
pk = np.argwhere((el == nd.maximum_filter(el, 15)) & (el > .02)); v = el[tuple(pk.T)]; o = np.argsort(-v)[:120]
with open(OUT, 'w', newline='\n') as f, torch.no_grad():
    def abc(p):
        su, sv = np.exp(p[2]) ** 2, np.exp(p[3]) ** 2; c, s = np.cos(p[4]), np.sin(p[4])
        return su * c * c + sv * s * s, (su - sv) * c * s, su * s * s + sv * c * c
    for p, c in zip(G.numpy(), torch.nn.functional.softplus(C).numpy()): f.write('G ' + ' '.join(f'{q:.4g}' for q in (*p[:2], *abc(p), *c)) + '\n')
    for p, c in zip(D.numpy(), torch.nn.functional.softplus(K).numpy()): f.write('D ' + ' '.join(f'{q:.4g}' for q in (*p[:2], *abc(p), *c)) + '\n')
    for j in o:
        y, x = pk[j]; a = ex[max(y-5,0):y+6, max(x-5,0):x+6].reshape(-1, 3); wgt = a.max(-1) < .8
        c = a[wgt].sum(0) if wgt.sum() > 20 else a.sum(0); c = c / c.max()
        f.write('S ' + ' '.join(f'{q:.4g}' for q in ((x + .5 - W / 2) / W, (y + .5 - H / 2) / W, v[j], *c)) + '\n')
    x, y = grid(H // 2, W // 2); m = model(G, C, D, K, x, y).numpy().reshape(H // 2, W // 2, 3)
    out = np.concatenate([base, m], 1); Image.fromarray((np.clip(out, 0, 1) ** (1 / 2.2) * 255).astype(np.uint8)).save('shots/dec22/fit.jpg', quality=92)
np.savez(FIT, G=G.detach(), D=D.detach(), C=C.detach(), K=K.detach())
print('ready', len(G), len(D), 'stars', len(o))
