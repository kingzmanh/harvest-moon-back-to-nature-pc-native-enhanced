# The trees of the village and the mountain, each the same kind, shape and colours as the game's own one that stood
# there, grown like the apple tree (apple_tree.py): no model, picture or scan of anybody else in it.
#
#   python tools/world_trees.py <out folder> <kind>      town conifer maple spruce round cherry fir bush bamboo hedge vine
#
# One unit high, its foot at 0, y up. A file: 'HMT3', number of parts, corners, indices and pictures, how wide the tree is;
# per part five numbers (first index, how many, what it is: 0 bark, 1 leaves, 2 blossom; in which seasons, 1 spring .. 8
# winter; which picture); per picture its width and levels; the corners (20 bytes: place 4 x s16 / 16384, facing 4 x s8,
# place in the picture 2 half floats, shade, sway, phase, flutter 4 x u8); the indices; the pictures.
import os, struct, sys
import numpy as np
from scipy.ndimage import gaussian_filter
import apple_tree as t
from apple_tree import unit, frame, levels, tiled

UP = np.array([0.0, 1.0, 0.0])


def tones(rows, gain, rich=1.12, warm=0.86):
    """the game's own colours of the tree, dark to bright, as those of single leaves"""
    c = np.array(rows, float) / 255 * gain * [1.04, 1.0, warm]; g = c.mean(1, keepdims=True)
    return np.clip(g + (c - g) * rich, 0.01, 0.98)


# ------------------------------------------------------------------ trees with leaves
def crown(n, mid, r, size, seed, hem=8, low=1.50, rough=0.055, hang=-0.098, lean=0.0):
    """puffs of leaves all over an egg: how many pairs, its middle, how wide, high and deep, how big a puff is"""
    g = np.random.default_rng(seed); p = []; mid = np.array([0, mid, 0.0]); r = np.array(r)
    for i in range(n):
        y = 1 - (i + 0.5) / n * low; a = i * 2.39996 + g.uniform(-0.38, 0.38); q = np.sqrt(max(0, 1 - y * y)); d = np.array([np.cos(a) * q, y, np.sin(a) * q]) * g.uniform(0.88, 1.12); s = g.uniform(*size)
        for side in (1, -1):
            b = side * (a % np.pi); e = np.array([np.cos(b), 0, np.sin(b)]) * np.hypot(d[0], d[2]) + [0, d[1], 0] + g.normal(size=3) * rough; p.append(np.r_[mid + e * r, s * g.uniform(0.92, 1.08)])
    for i in range(hem): a = i * 6.2832 / hem; p.append(np.r_[mid + [np.cos(a) * r[0] * 0.72, hang + 0.012 * (-1) ** i, np.sin(a) * r[2] * 0.72], np.mean(size) * 0.9])
    for x in np.linspace(-1, 1, max(1, int(round(r[0] / r[2] * 1.5)))): p.append(np.r_[mid + [x * (r[0] - r[2]) * 0.7, 0, 0], min(r[1], r[2]) * 0.55])
    p = np.array(p); w = p[:, 3] ** 2; p[:, [0, 2]] -= (p[:, [0, 2]] * w[:, None]).sum(0) / w.sum(); return p


def leaf_sheet(form, rows, n=512):
    """4 x 4 leaves; row = how fresh, column = which one"""
    m = n // 4; a = np.zeros((n, n, 4)); y, x = np.mgrid[0:m, 0:m] / m
    for row in range(4):
        for col in range(4):
            g = np.random.default_rng(row * 4 + col); s = np.clip((y - 0.06) / 0.90, 0, 1); side = x - 0.5 - 0.02 * np.sin(s * 3 + col)
            if form == 'maple':         # five long lobes from one point, toothed
                cx, cy = 0.5, 0.34; dx, dy = x - cx, y - cy; w = np.arctan2(dx, dy); r = np.hypot(dx, dy); edge = np.full((m, m), -1.0); rib = np.zeros((m, m)); vein = np.zeros((m, m))
                for b, L, wide in ((0, 0.62, 0.120), (0.86, 0.54, 0.105), (-0.86, 0.54, 0.105), (1.72, 0.38, 0.080), (-1.72, 0.38, 0.080)):
                    b += g.uniform(-0.06, 0.06); u = dx * np.sin(b) + dy * np.cos(b); v = dx * np.cos(b) - dy * np.sin(b); q = np.clip(u / L, 0, 1)
                    e = wide * (0.55 + 1.25 * q) * (1 - q ** 2.2) + 0.030 * ((q * 5 + 0.2 * col) % 1.0) * (q > 0.15) - abs(v); edge = np.maximum(edge, np.where((u > -0.03) & (u < L), e, -1)); rib = np.maximum(rib, np.exp(-(v / (0.012 * (1.2 - q))) ** 2) * (u > 0) * (u < L * 0.95))
                    near = (q - abs(v) * 1.4) * 7; vein = np.maximum(vein, np.exp(-((near - np.round(near)) / 0.09) ** 2) * (e > 0) * (u > 0))
                blade = np.clip(edge * m / 2 + 0.5, 0, 1); stalk = np.clip((0.013 - abs(dx)) * m / 1.5, 0, 1) * (y < cy); wide = 0.3
            else:
                k = {'oval': (0.36, 0.80), 'long': (0.30, 0.85), 'cherry': (0.36, 0.95)}[form]
                wide = k[0] * np.sin(np.pi * s ** (k[1] + 0.05 * col)) ** 0.85 * (1 - 0.12 * s); saw = 0.016 * ((s * 19 + 0.13 * col) % 1.0) * (s > 0.08) * (s < 0.96); edge = wide + saw - abs(side)
                blade = np.clip(edge * m / 2 + 0.5, 0, 1) * (y > 0.05) * (y < 0.965); stalk = np.clip((0.014 - abs(side)) * m / 1.5, 0, 1) * (y < 0.12); near = (s - abs(side) * 1.05) * 8.5
                vein = np.exp(-((near - np.round(near)) / 0.09) ** 2) * (edge > 0) * (s > 0.05); rib = np.exp(-(side / (0.012 * (1.25 - s))) ** 2)
            base = np.array(rows[row]) * (1 + 0.08 * (g.uniform() - 0.5))
            c = base * (1 + 0.10 * (0.5 - s) + 0.05 * gaussian_filter(g.normal(size=(m, m)), 6) * 6)[..., None] * (1 - 0.13 * np.exp(-np.maximum(edge, 0) / 0.02))[..., None]
            for w_, k_, add in ((vein, 0.20, 1.35), (rib, 0.45, 1.45)): c = c * (1 - k_ * w_[..., None]) + k_ * w_[..., None] * np.minimum(base * add + 0.05, 1)
            a[row * m:(row + 1) * m, col * m:(col + 1) * m] = np.dstack([np.clip(c, 0, 1), np.maximum(blade, stalk)])
    return a


def blossom_sheet(n=512):
    """cherry: five petals with a notch, white to pink, deeper towards the heart"""
    m = n // 4; a = np.zeros((n, n, 4)); y, x = (np.mgrid[0:m, 0:m] + 0.5) / m * 2 - 1
    for k in range(3):
        r, w = np.hypot(x, y), np.arctan2(y, x) + k * 0.4; c = np.zeros((m, m, 3)); al = np.zeros((m, m)); g = np.random.default_rng(k)
        for p in range(5):
            e = np.angle(np.exp(1j * (w - p * 1.2566 - g.uniform(-0.08, 0.08)))); u = r * np.cos(e); v = r * np.sin(e); s = np.clip(u / 0.95, 0, 1); wide = 0.42 * np.sin(np.pi * s ** 1.35) ** 0.6 - 0.10 * np.exp(-(v / 0.07) ** 2) * (s > 0.80); q = np.clip((wide - abs(v)) * m / 3 + 0.5, 0, 1) * (u > 0)
            col = np.array([[1.0, 0.82, 0.86], [0.99, 0.68, 0.75], [0.96, 0.52, 0.62]][k]); deep = (0.55 * np.exp(-s * 3.5) + 0.12 * np.exp(-(v / 0.03) ** 2))[..., None]; col = col * (1 - deep) + deep * np.array([0.90, 0.30, 0.45]); c = c * (1 - q[..., None]) + col * q[..., None]; al = np.maximum(al, q)
        for p in range(14):
            w0 = p * 0.4488 + g.uniform(-0.1, 0.1); r0 = g.uniform(0.14, 0.28); q = np.clip((0.045 - np.hypot(x - np.cos(w0) * r0, y - np.sin(w0) * r0)) * m / 3, 0, 1)[..., None]; c = c * (1 - q) + q * np.array([0.95, 0.72, 0.35])
        a[:m, k * m:(k + 1) * m] = np.dstack([c * 0.88, al])
    a[m:] = [0.9, 0.6, 0.7, 0]; return a


def bark_sheet(tint, n=512):
    b = t.bark_picture(n); l = b[..., :3].mean(-1, keepdims=True); b[..., :3] = np.clip(l / 0.44 * np.array(tint), 0, 1); return b


def leafy(puffs, fork, thick, shoots, length, box, seed, wide=0.66, each=12, lift=0.30, thin=1.0):
    t.FORK, t.THICKNESS, t.BOX, t.WIDE, t.EACH = fork, thick, box, wide, each; t.plant(puffs)
    S = t.shoots(shoots, seed); w = t.wood(); full, at = t.leaves(S, seed, length, thin=thin, lift=lift); s = t.shade_of(w[:, :3], at); w[:, 8] = np.clip(s * 1.05, 0, 1); return np.concatenate([w, t.shoot_wood(S, at)]), full, at


# ------------------------------------------------------------------ trees with needles
def needle_sheet(rows, dense, n=512):
    """4 x 4 sprigs: a twig with needles all along, longest in the middle; row = how fresh"""
    m = n // 4; a = np.zeros((n, n, 4)); y, x = np.mgrid[0:m, 0:m] / m
    for row in range(4):
        for col in range(4):
            g = np.random.default_rng(100 + row * 4 + col); c = np.zeros((m, m, 3)) + rows[row]; al = np.clip((0.016 - abs(x - 0.5)) * m / 1.5, 0, 1) * (y < 0.90) * (y > 0.0); base = np.array(rows[row]); c[al > 0.2] = np.array([0.30, 0.22, 0.14]) * 0.8
            for i in range(dense):
                s = (i + g.uniform(0, 0.8)) / dense; side = 1 if i % 2 else -1; L = (0.40 * np.sin(np.pi * min(0.18 + 0.80 * s, 1.0)) ** 0.7 + 0.08) * g.uniform(0.85, 1.12); w = side * g.uniform(0.75, 1.05) * (1 - 0.55 * s); o = np.array([0.5, 0.02 + 0.88 * s]); d = np.array([np.sin(w), np.cos(w)])
                u = (x - o[0]) * d[0] + (y - o[1]) * d[1]; v = (x - o[0]) * d[1] - (y - o[1]) * d[0]; q = np.clip(u / L, 0, 1); k = np.clip(((0.0115 * (1 - 0.65 * q)) - abs(v)) * m / 1.3 + 0.35, 0, 1) * (u > 0) * (u < L)
                tone = base * g.uniform(0.80, 1.22) * (1 + 0.18 * (v[..., None] * side > 0)); c = c * (1 - k[..., None]) + tone * k[..., None]; al = np.maximum(al, k)
            a[row * m:(row + 1) * m, col * m:(col + 1) * m] = np.dstack([np.clip(c, 0, 1), al])
    return a


def needled(low, reach, whorls, boughs, droop, thick, spray, box, seed, rise=0.35, layers=2, step=0.021, shape=1.0, twig=0.30, ragged=0.10):
    """a straight trunk with whorls of boughs that get shorter towards the top; every bough carries twigs to both sides, every twig sprigs of needles"""
    g = np.random.default_rng(seed); pts, par, rad, sway, ph = [np.array([0, -0.02, 0.0])], [-1], [thick], [0.0], [0.0]
    N = 60
    for i in range(1, N): h = -0.02 + (0.985 + 0.02) * i / (N - 1); pts.append(np.array([0, h, 0.0])); par.append(i - 1); rad.append(max(0.0016, thick * (1 - h) ** 0.85 * (1 + 0.75 * np.exp(-max(h, 0) / 0.035)))); sway.append(0.0); ph.append(0.0)
    spr = []        # where a sprig starts, the way it grows, its size, how far out on the bough
    for k in range(whorls):
        q = (k + 0.5) / whorls; h = low + (0.965 - low) * (q ** 0.92); m = max(4, int(round(boughs * (1 - 0.45 * q)))); a0 = k * 1.1 + g.uniform(0, 1)
        for b in range(m):
            a = a0 + b * 6.2832 / m + g.uniform(-0.16, 0.16); hh = h + g.uniform(-0.012, 0.012); Lb = reach * (((1 - hh) / (1 - low)) ** shape * 0.96 + 0.045) * g.uniform(1 - ragged, 1 + ragged); L = Lb * (0.92 if hh < low + 0.03 else 1.0)
            at = int(np.argmin([abs(p[1] - hh) for p in pts[:N]])); d = np.array([np.cos(a), 0, np.sin(a)]); side = np.array([-d[2], 0, d[0]]); phase = g.uniform(); o = pts[at] * [1, 0, 1] + [0, hh, 0]; n = max(3, int(L / step)); prev = at; r0 = 0.0042 + 0.016 * L
            line = lambda s: o + d * L * s + UP * L * (rise * (1 - q * -0.6) * s - (droop + rise) * s ** 1.6 + 0.16 * s ** 4)
            for j in range(1, n + 1):
                s = j / n; p = line(s); pts.append(p); par.append(prev); rad.append(max(0.0012, r0 * (1 - 0.86 * s))); sway.append(min(1, (L * s / 0.42)) ** 1.3); ph.append(phase); prev = len(pts) - 1; way = unit(line(min(s + 0.02, 1.05)) - line(s - 0.02))
                if s < 0.12: continue
                for sd in (1, -1):
                    T = L * twig * (1.25 - s) * g.uniform(0.75, 1.2) + 0.012; w = unit(way * 0.75 + side * sd * 0.80 + UP * g.uniform(-0.12, 0.05)); e = p + w * T - UP * T * 0.12; pts.append(e); par.append(prev); rad.append(0.0011); sway.append(sway[prev]); ph.append(phase); c = max(1, int(np.ceil(T / (spray * 0.52))))
                    for i in range(c): spr.append((p + (e - p) * (i / c), w, spray * g.uniform(0.85, 1.15), sway[prev], phase, s))
                spr.append((p - way * step, way, spray * g.uniform(0.9, 1.15), sway[prev], phase, s))
            spr.append((line(0.985), way, spray * 1.1, 1.0 * sway[prev], phase, 1.0))
    for i in range(7): spr.append((np.array([0, 0.93 + i * 0.008, 0]), unit(np.array([np.cos(i * 2.4) * 0.5 * (i < 6), 1.0, np.sin(i * 2.4) * 0.5 * (i < 6)])), spray * 0.9, 0.0, 0.0, 1.0))
    t.P, t.par, t.R, t.sway, t.phase = np.array(pts), np.array(par), np.array(rad), np.array(sway), np.array(ph); t.BOX = box
    t.along = np.zeros(len(pts)); t.kid = np.zeros(len(pts), int)
    for j in range(1, len(pts)): t.along[j] = t.along[par[j]] + np.linalg.norm(pts[j] - pts[par[j]]); t.kid[par[j]] += 1
    t.puffs = np.array([[0, 0.6, 0, 0.3]]); w = t.wood()
    at = np.array([s[0] for s in spr]); way = np.array([s[1] for s in spr]); size = np.array([s[2] for s in spr]); sw = np.array([s[3] for s in spr]); p_ = np.array([s[4] for s in spr]); far = np.array([s[5] for s in spr]); n = len(at); mid = at + way * size[:, None] * 0.5
    shade = t.shade_of(mid, np.repeat(mid, 5, 0)); w[:, 8] = np.clip(t.shade_of(w[:, :3], np.repeat(mid, 5, 0)) * 1.05, 0, 1); out = unit(mid * [1, 0.25, 1] + [0, 0.02, 0]); V = []
    for lay in range(layers):
        gg = np.random.default_rng(seed + 7 + lay); roll = (gg.uniform(-0.45, 0.45, n) + (0 if lay == 0 else np.where(gg.uniform(size=n) < 0.5, 1.15, -1.15)))[:, None]; d = unit(way + gg.normal(size=(n, 3)) * 0.13); W, A, U = frame(d, np.tile(UP, (n, 1)) + out * 0.25); A2 = A * np.cos(roll) + U * np.sin(roll); U2 = U * np.cos(roll) - A * np.sin(roll)
        fresh = np.clip(0.55 * far ** 2 + 0.35 * shade + gg.normal(size=n) * 0.16, 0, 0.999); cell = (fresh * 4).astype(int) * 4 + gg.integers(0, 4, n); L = size[:, None]
        def pt(a, b):
            q = at + d * L * a + A2 * L * 0.62 * b + U2 * L * (abs(b) * -0.14) - UP * L * 0.10 * a * a; nn = unit(U2 + out * 0.35 + A2 * np.sign(b) * 0.25); uv = np.stack([(cell % 4 + 0.5 + b * 0.94) / 4, (cell // 4 + 0.02 + 0.95 * a) / 4], 1)
            return np.concatenate([q, nn, uv, np.clip(shade * (0.80 + 0.20 * a), 0, 1)[:, None], sw[:, None], p_[:, None], np.full((n, 1), 0.10 + 0.30 * a)], 1)
        q = [[pt(a, b) for b in (-0.5, 0.0, 0.5)] for a in (0.0, 1.0)]; T = []
        for i in range(2): T += [q[0][i], q[0][i + 1], q[1][i], q[1][i], q[0][i + 1], q[1][i + 1]]
        V.append(np.stack(T, 1).reshape(-1, 12))
    print('needles: %d sprigs' % (n * layers)); return w, np.concatenate(V), mid


# ------------------------------------------------------------------ bamboo
def bamboo(seed, wide, deep, stalks, leaf, box):
    """a thick stand of stalks with their joints, thin side twigs high up and bunches of narrow leaves"""
    g = np.random.default_rng(seed); wood, L = [], []; foot = []
    while len(foot) < stalks:
        p = np.array([g.uniform(-0.5, 0.5) * wide, g.uniform(-0.5, 0.5) * deep])
        if all(np.hypot(*(p - q)) > 0.022 for q in foot): foot.append(p)
    for k, f in enumerate(foot):
        H = g.uniform(0.80, 1.0) * (1 - 0.10 * abs(f[0] / wide * 2) ** 3); lean = g.normal(size=2) * 0.022; r = g.uniform(0.0075, 0.0125); ph = g.uniform(); bow = lambda h: np.array([f[0] + lean[0] * (h / H) ** 2 * 1.6, h, f[1] + lean[1] * (h / H) ** 2 * 1.6]); J = max(8, int(H / 0.062)); sides = 7; ring = []
        for j in range(J + 1):
            h = H * j / J; rr = r * (1 - 0.72 * (j / J) ** 1.5)
            for dh, m in ((-0.0035, 1.0), (0.0, 1.22), (0.0035, 1.0)):
                c = bow(np.clip(h + dh, -0.01, H)); w = np.arange(sides + 1) * 6.2832 / sides; o = np.stack([np.cos(w), np.zeros(sides + 1), np.sin(w)], 1); ring.append(np.concatenate([c + o * rr * m, o, (w / 6.2832)[:, None], np.full((sides + 1, 1), j + dh * 12), np.ones((sides + 1, 1)), np.full((sides + 1, 1), 0.55 * (h / H) ** 1.6), np.full((sides + 1, 1), ph), np.zeros((sides + 1, 1))], 1))
        for a, b in zip(ring[:-1], ring[1:]):
            for i in range(sides): wood += [a[i], b[i], a[i + 1], a[i + 1], b[i], b[i + 1]]
        for j in range(2, J + 1):
            h = H * j / J
            if g.uniform() > 0.30 + 0.75 * (h / H): continue
            for _ in range(2 if h > H * 0.45 else 1):
                a = g.uniform(0, 6.2832); d = unit(np.array([np.cos(a), g.uniform(0.35, 0.9), np.sin(a)])); T = g.uniform(0.050, 0.105); c = bow(h); e = c + d * T; x = unit(np.cross(d, [0.31, 0.02, 0.95])); z = np.cross(x, d); sw = 0.55 * (h / H) ** 1.6 + 0.15
                for i in range(3):
                    o0, o1 = [x * np.cos(q) + z * np.sin(q) for q in (i * 2.0944, (i + 1) * 2.0944)]; q = [np.r_[c + o0 * 0.0018, o0, 0.1, 0.2, 1, sw, ph, 0], np.r_[e + o0 * 0.0008, o0, 0.1, 0.8, 1, sw, ph, 0.2], np.r_[c + o1 * 0.0018, o1, 0.2, 0.2, 1, sw, ph, 0], np.r_[e + o1 * 0.0008, o1, 0.2, 0.8, 1, sw, ph, 0.2]]; wood += [q[0], q[1], q[2], q[2], q[1], q[3]]
                for i in range(g.integers(5, 9)): s = g.uniform(0.35, 1.0); L.append(np.r_[c + d * T * s, unit(d * 0.5 + np.array([np.cos(a + g.uniform(-1.4, 1.4)), -0.25, np.sin(a + g.uniform(-1.4, 1.4))]) + g.normal(size=3) * 0.25), sw, ph, h / H])
    L = np.array(L); at, way, n = L[:, :3], unit(L[:, 3:6]), len(L); t.BOX = box; mid = at + way * leaf * 0.5; s = t.shade_of(mid, np.repeat(mid, 2, 0)); wood = np.array(wood); wood[:, 8] = np.clip(t.shade_of(wood[:, :3], np.repeat(mid, 2, 0)), 0, 1)
    W, A, U = frame(way, np.tile(UP, (n, 1)) + g.normal(size=(n, 3)) * 0.55); size = (leaf * g.uniform(0.75, 1.25, n))[:, None]; fresh = np.clip(0.30 * L[:, 8] + 0.45 * s + g.normal(size=n) * 0.18, 0, 0.999); cell = (fresh * 4).astype(int) * 4 + g.integers(0, 4, n)
    def pt(a, b):
        q = at + W * size * a + A * size * 0.24 * b + U * size * (abs(b) * 0.06) - UP * size * 0.22 * a * a; uv = np.stack([(cell % 4 + 0.5 + b * 0.72) / 4, (cell // 4 + 0.03 + 0.94 * a) / 4], 1)
        return np.concatenate([q, unit(U - A * np.sign(b) * 0.2 + W * 0.2 * a), uv, s[:, None], L[:, 6:7], L[:, 7:8], np.full((n, 1), 0.3 + 0.7 * a)], 1)
    q = [[pt(a, b) for b in (-0.5, 0.0, 0.5)] for a in (0.0, 0.5, 1.0)]; V = []
    for k in range(2):
        for i in range(2): V += [q[k][i], q[k][i + 1], q[k + 1][i], q[k + 1][i], q[k][i + 1], q[k + 1][i + 1]]
    print('bamboo: %d leaves' % n); return wood, np.stack(V, 1).reshape(-1, 12), mid


def cane_sheet(rows, n=256):
    """the skin of a stalk: smooth, a pale ring under every joint, a dark one on it"""
    y, x = np.mgrid[0:n, 0:n] / n; c = np.array(rows[2]) * 1.02 * (1 + 0.05 * tiled(n, 5, 3, (1, 6)) + 0.04 * tiled(n, 3, 4))[..., None]; d = np.minimum(y, 1 - y); ring = np.exp(-(d / 0.035) ** 2)[..., None]; pale = np.exp(-((1 - y - 0.10) / 0.05) ** 2)[..., None]
    c = c * (1 - 0.35 * pale) + 0.35 * pale * np.array([0.62, 0.68, 0.48]); c = c * (1 - 0.55 * ring) + 0.55 * ring * np.array([0.16, 0.18, 0.08]); return np.dstack([np.clip(c, 0, 1), np.ones((n, n))])


# ------------------------------------------------------------------ clipped hedges and the vines on their frames
def lay(at, way, face, size, wide, shade, sway, phase, fresh, g):
    """single leaves: folded along the middle, hanging a little"""
    n = len(at); W, A, U = frame(way, face); cell = (np.clip(fresh, 0, 0.999) * 4).astype(int) * 4 + g.integers(0, 4, n); fold = g.uniform(0.10, 0.36, n)[:, None]; bend = g.uniform(0.1, 0.6, n)[:, None]; L = size[:, None]
    def pt(a, b):
        q = at + W * L * a + A * L * wide * b + U * L * (abs(b) * fold - 0.22 * bend * a); nn = unit(U + W * bend * (a * 1.3 - 0.3) - A * np.sign(b) * fold); uv = np.stack([(cell % 4 + 0.5 + b * 0.94) / 4, (cell // 4 + 0.03 + 0.94 * a) / 4], 1)
        return np.concatenate([q, nn, uv, np.clip(shade * (0.86 + 0.14 * a), 0, 1)[:, None], sway[:, None], phase[:, None], np.full((n, 1), 0.15 + 0.45 * a)], 1)
    q = [[pt(a, b) for b in (-0.5, 0.0, 0.5)] for a in (0.0, 1.0)]; V = []
    for i in range(2): V += [q[0][i], q[0][i + 1], q[1][i], q[1][i], q[0][i + 1], q[1][i + 1]]
    return np.stack(V, 1).reshape(-1, 12)


def on_box(n, half, r, g):
    """places all over a box with round edges that stands on the ground, and the way out there"""
    a, b, c = half[0] * 2, half[1], half[2] * 2; w = np.array([a * c, a * b, a * b, b * c, b * c]); k = g.choice(5, n, p=w / w.sum()); u, v = g.uniform(-1, 1, n), g.uniform(0, 1, n)
    p = np.stack([np.where(k < 3, u * half[0], np.where(k == 3, half[0], -half[0])), np.where(k == 0, half[1], v * half[1]), np.where(k == 0, (v * 2 - 1) * half[2], np.where(k == 1, half[2], np.where(k == 2, -half[2], u * half[2])))], 1)
    c = np.clip(p, [-half[0] + r, -1, -half[2] + r], [half[0] - r, half[1] - r, half[2] - r]); o = unit(p - c + 1e-9); return c + o * r, o


def hedge(seed, n=9000):
    g = np.random.default_rng(seed); half = np.array([1.56, 0.95, 0.87]); p, o = on_box(n, half, 0.24, g); deep = np.abs(g.normal(size=n)) * 0.075; soft = 0.018 * np.sin(p[:, 0] * 5.1 + 1) * np.cos(p[:, 2] * 6.3) + 0.014 * np.sin(p[:, 1] * 9 + p[:, 0] * 7)
    at = p - o * (deep - soft - 0.01)[:, None]; way = unit(o * 0.55 + UP * 0.42 + g.normal(size=(n, 3)) * 0.55); s = np.clip((0.42 + 0.58 * np.clip(p[:, 1] / 0.95, 0, 1) ** 1.2) * np.exp(-deep * 7.0) * g.uniform(0.85, 1.1, n), 0, 1)
    v = lay(at, way, unit(o + UP * 0.35 + g.normal(size=(n, 3)) * 0.28), 0.128 * g.uniform(0.7, 1.2, n), 0.62, s, np.full(n, 0.10), g.uniform(size=n), 0.25 + 0.5 * s + g.normal(size=n) * 0.20, g); T = []
    N = 16; half = half - 0.075       # the dark inside
    for f in range(5):
        a, b = np.meshgrid(np.linspace(-1, 1, N + 1), np.linspace(0, 1, N + 1), indexing='ij'); a, b = a.ravel(), b.ravel(); e = np.ones_like(a)
        q = [np.stack([a * half[0], e * half[1], (b * 2 - 1) * half[2]], 1), np.stack([a * half[0], b * half[1], e * half[2]], 1), np.stack([-a * half[0], b * half[1], -e * half[2]], 1), np.stack([e * half[0], b * half[1], -a * half[2]], 1), np.stack([-e * half[0], b * half[1], a * half[2]], 1)][f]
        c = np.clip(q, [-half[0] + 0.2, -1, -half[2] + 0.2], [half[0] - 0.2, half[1] - 0.2, half[2] - 0.2]); o = unit(q - c + 1e-9); q = c + o * 0.2; V = np.concatenate([q, o, np.stack([a * 2, b * 2], 1), np.clip(0.16 + 0.26 * q[:, 1:2], 0, 1), np.zeros((len(q), 3))], 1).reshape(N + 1, N + 1, 12)
        for i in range(N):
            for j in range(N): T += [V[i, j], V[i, j + 1], V[i + 1, j], V[i + 1, j], V[i, j + 1], V[i + 1, j + 1]] if f == 0 else [V[i, j], V[i + 1, j], V[i, j + 1], V[i, j + 1], V[i + 1, j], V[i + 1, j + 1]]
    M = 40; a, b = np.meshgrid(np.linspace(-1, 1, M + 1), np.linspace(-1, 1, M + 1), indexing='ij'); half = np.array([1.60, 1.00, 0.91]); far = np.maximum(abs(a), abs(b)); w = np.arctan2(b, a); C = []         # what lies on it in winter
    hang = 0.30 + 0.10 * np.sin(w * 5 + 1) + 0.07 * np.sin(w * 11 + 2) + 0.05 * np.sin(w * 23); s = np.clip(far / 0.82, 0, 1); e = np.clip((far - 0.82) / 0.18, 0, 1); k = s / np.maximum(far, 1e-6)
    q = np.stack([a * k * half[0], half[1] + 0.05 + 0.030 * np.sin(a * 4 + 1) * np.cos(b * 3) + 0.014 * np.sin(a * 11 + b * 7) - e * hang, b * k * half[2]], -1).reshape(-1, 3); c = np.clip(q, [-half[0] + 0.25, -1, -half[2] + 0.25], [half[0] - 0.25, half[1] - 0.20, half[2] - 0.25]); o = q - c; L = np.linalg.norm(o, axis=1, keepdims=True); q = np.where(L > 0.25, c + o / np.maximum(L, 1e-6) * 0.25, q)
    q -= np.array([a * k, 0 * a, b * k], ).reshape(3, -1).T * [1, 0, 1] * (0.07 * np.clip((e - 0.75) / 0.25, 0, 1)).reshape(-1, 1); q = q.reshape(M + 1, M + 1, 3); du, dv = np.gradient(q, axis=0), np.gradient(q, axis=1); o = unit(np.cross(dv, du).reshape(-1, 3)).reshape(q.shape)
    V = np.concatenate([q, o, np.stack([a, b], -1), np.ones((M + 1, M + 1, 1)), np.zeros((M + 1, M + 1, 3))], -1)
    for i in range(M):
        for j in range(M): C += [V[i, j], V[i, j + 1], V[i + 1, j], V[i + 1, j], V[i, j + 1], V[i + 1, j + 1]]
    print('hedge: %d leaves' % n); return np.array(T), v, np.array(C)


def beam(a, b, w, h, up=UP):
    """a sawn timber from a to b"""
    a, b = np.array(a, float), np.array(b, float); d = unit(b - a); x = unit(np.cross(up, d)); u = np.cross(d, x); L = np.linalg.norm(b - a); V = []; c = [(-1, -1), (1, -1), (1, 1), (-1, 1)]; at = lambda e, k: e + x * w * c[k][0] + u * h * c[k][1]
    for k in range(4):
        m = (k + 1) % 4; n = [-u, x, u, -x][k]; q = [np.r_[at(e, i), n, t, z / 0.5, 1, 0, 0, 0] for e, z in ((a, 0.0), (b, L)) for i, t in ((k, 0.12 * k), (m, 0.12 * k + 0.12))]; V += [q[0], q[1], q[2], q[2], q[1], q[3]]
    for e, n in ((a, -d), (b, d)): q = [np.r_[at(e, i), n, c[i][0] * 0.05, c[i][1] * 0.05, 0.9, 0, 0, 0] for i in range(4)]; V += [q[0], q[1], q[2], q[0], q[2], q[3]]
    return V


def tube(P, R, sides=7):
    """a stem along a line of places"""
    P = np.array(P); D = unit(np.gradient(P, axis=0)); run = np.r_[0, np.cumsum(np.linalg.norm(np.diff(P, axis=0), axis=1))]; ring = []; x = unit(np.cross(D[0], [0.31, 0.02, 0.95])); V = []
    for p, d, r, l in zip(P, D, R, run):
        x = unit(x - d * (x @ d)); z = np.cross(x, d); w = np.arange(sides + 1) * 6.2832 / sides; o = np.cos(w)[:, None] * x + np.sin(w)[:, None] * z; k = 1 + 0.18 * np.sin(w * 3 + l * 25)
        ring.append(np.concatenate([p + o * r * k[:, None], o, (w / 6.2832 * 0.5)[:, None], np.full((sides + 1, 1), l / 0.2), np.ones((sides + 1, 1)), np.zeros((sides + 1, 3))], 1))
    for a, b in zip(ring[:-1], ring[1:]):
        for i in range(sides): V += [a[i], b[i], a[i + 1], a[i + 1], b[i], b[i + 1]]
    return V


def vine(seed, n=5200):
    """four posts with a grid of laths, an old vine up every post, and its roof of leaves"""
    g = np.random.default_rng(seed); X, Z, H = 0.578, 0.3125, 0.75; wood, stem = [], []; lines = []
    for x in (-X, X):
        for z in (-Z, Z): wood += beam((x, -0.02, z), (x, H + 0.02, z), 0.020, 0.020, np.array([1.0, 0, 0]))
    for z in np.linspace(-Z, Z, 4): wood += beam((-X - 0.07, H, z), (X + 0.07, H, z), 0.011, 0.014)
    for x in np.linspace(-X, X, 5): wood += beam((x, H + 0.026, -Z - 0.07), (x, H + 0.026, Z + 0.07), 0.011, 0.012)
    for x in (-X, X):
        for z in (-Z, Z):
            a0 = g.uniform(0, 6.28); s = np.linspace(0, 1, 34); w = a0 + s * 8.5; r = 0.038 + 0.055 * (1 - s) ** 6; P = np.stack([x + np.cos(w) * r, -0.01 + s * (H + 0.03), z + np.sin(w) * r], 1); stem += tube(P, 0.017 * (1 - 0.45 * s) + 0.010 * (1 - s) ** 8)
            for k in range(6):      # over the laths
                aim = np.array([-np.sign(x) * g.uniform(0.25, 1.05), 0, -np.sign(z) * g.uniform(0.05, 0.55)]) if k < 4 else np.array([np.sign(x) * g.uniform(0.0, 0.14), 0, np.sign(z) * g.uniform(0.0, 0.12)]); t = np.linspace(0, 1, 22); q = P[-1] + aim * t[:, None]; q[:, 1] = H + 0.040 + 0.020 * np.sin(t * 9 + k) - 0.10 * (k >= 4) * t ** 2; q[:, 0] += 0.035 * np.sin(t * 7 + k * 2); q[:, 2] += 0.035 * np.sin(t * 6 + k); stem += tube(q, 0.0085 * (1 - 0.75 * t), 5)
    u, v = g.uniform(-1, 1, n), g.uniform(-1, 1, n); edge = np.maximum(np.abs(u) ** 1.0, np.abs(v)); hump = 0.045 * np.sin(u * 5.2 + 0.7) * np.cos(v * 3.9) + 0.022 * np.sin(u * 13 + v * 9); drop = np.clip((edge - 0.86) / 0.14, 0, 1); hang = drop * g.uniform(0, 1, n) ** 1.3 * (0.20 + 0.09 * np.sin(u * 11 + v * 8))
    top = 0.900 + hump - 0.05 * edge ** 3; deep = np.abs(g.normal(size=n)) * 0.055; at = np.stack([u * 0.735, top - deep - hang, v * 0.505], 1); ways = np.stack([u * (np.abs(u) >= np.abs(v) - 0.1), np.zeros(n), v * (np.abs(v) >= np.abs(u) - 0.1)], 1); o = unit(ways * drop[:, None] * 1.4 + UP * (1.05 - 0.65 * drop[:, None]))
    way = unit(np.stack([g.normal(size=n), -0.25 - 0.9 * drop, g.normal(size=n)], 1) + ways * 0.4); s = np.clip(np.exp(-deep * 9) * (1 - 1.7 * hang) * (0.78 + 4.0 * hump) * g.uniform(0.85, 1.1, n), 0.08, 1)
    leaf = lay(at, way, unit(o + g.normal(size=(n, 3)) * 0.30), 0.098 * g.uniform(0.65, 1.2, n), 0.98, s, 0.10 + 0.9 * hang, g.uniform(size=n), 0.15 + 0.6 * s + g.normal(size=n) * 0.18, g); print('vine: %d leaves' % n); return np.array(wood), np.array(stem), leaf


# ------------------------------------------------------------------ the file
def write(name, wide, parts, pics, out):
    head, vs, ix, nv, ni, made = [], [], [], 0, 0, {}
    for kind, v, seasons, pic in parts:
        if id(v) not in made:
            f = np.zeros(len(v), [('p', '<i2', 4), ('n', 'i1', 4), ('uv', '<f2', 2), ('w', 'u1', 4)]); f['p'][:, :3] = np.clip(np.round(v[:, :3] * 16384), -32767, 32767); f['n'][:, :3] = np.round(unit(v[:, 3:6]) * 127); f['uv'] = v[:, 6:8]; f['w'] = np.round(np.clip(v[:, 8:12], 0, 1) * 255)
            u, inv = np.unique(f, return_inverse=True); vs.append(u); ix.append(inv.ravel().astype('<u4') + nv); made[id(v)] = (ni, len(v)); nv += len(u); ni += len(v)
        head.append(struct.pack('<5I', *made[id(v)], kind, seasons, pic))
    p = os.path.join(out, name + '.hmt'); os.makedirs(out, exist_ok=True)
    with open(p, 'wb') as f:
        f.write(b'HMT3' + struct.pack('<4If', len(head), nv, ni, len(pics), wide) + b''.join(head) + b''.join(struct.pack('<2I', len(q[0]), len(q)) for q in pics)); [f.write(q.tobytes()) for q in vs + ix]; [f.write(l.tobytes()) for q in pics for l in q]
    print('%s: %d triangles, %.1f MB' % (p, ni // 3, os.path.getsize(p) / 1e6))


# the game's own colours: for spring, summer and autumn, dark to bright; the winter's are under the snow
SEEN = dict(
    town=[[(47, 58, 48), (56, 86, 56), (66, 97, 64), (82, 114, 80)]] * 3 + [[(40, 52, 44), (48, 72, 52), (56, 84, 60), (66, 96, 70)]],
    conifer=[[(8, 23, 22), (22, 35, 30), (31, 52, 37), (49, 72, 45)]] * 4,
    maple=[[(29, 45, 25), (38, 60, 25), (48, 76, 31), (63, 103, 33)], [(16, 50, 25), (16, 64, 30), (16, 87, 33), (16, 118, 34)], [(49, 32, 25), (64, 33, 25), (76, 39, 31), (114, 52, 38)], [(30, 32, 30), (38, 40, 36), (46, 48, 42), (54, 56, 48)]],
    spruce=[[(22, 41, 19), (29, 54, 20), (36, 72, 29), (46, 89, 38)], [(19, 40, 30), (23, 57, 39), (29, 72, 46), (38, 86, 59)], [(19, 30, 32), (21, 41, 41), (29, 53, 53), (37, 64, 68)], [(20, 30, 32), (24, 40, 42), (30, 50, 52), (38, 60, 62)]],
    bush=[[(46, 53, 35), (52, 69, 37), (52, 82, 37), (63, 111, 39)], [(36, 55, 32), (32, 75, 38), (26, 96, 43), (22, 128, 55)], [(54, 36, 35), (71, 48, 33), (89, 57, 30), (119, 74, 34)], [(34, 38, 32), (42, 48, 40), (50, 56, 46), (58, 66, 54)]],
    round=[[(36, 44, 33), (39, 58, 35), (44, 76, 36), (52, 100, 41)], [(31, 44, 36), (33, 60, 42), (34, 78, 49), (39, 103, 59)], [(51, 46, 36), (69, 60, 35), (86, 71, 38), (110, 89, 43)], [(32, 42, 34), (40, 54, 42), (48, 66, 50), (56, 78, 58)]],
    bamboo=[[(24, 47, 21), (38, 71, 26), (53, 88, 32), (73, 111, 40)], [(21, 47, 30), (26, 67, 38), (30, 89, 42), (41, 110, 51)], [(37, 46, 21), (58, 68, 26), (74, 87, 31), (105, 111, 40)], [(26, 44, 28), (36, 60, 36), (46, 76, 44), (58, 92, 52)]],
    cherry=[[(40, 62, 30), (58, 84, 36), (84, 104, 48), (120, 112, 70)], [(16, 28, 16), (16, 51, 22), (16, 69, 29), (28, 83, 35)], [(28, 23, 15), (49, 27, 15), (64, 34, 15), (83, 37, 20)], [(30, 28, 28), (38, 36, 34), (46, 44, 40), (54, 52, 48)]],
    hedge=[[(45, 83, 19), (60, 103, 27), (77, 125, 34), (107, 161, 52)]] * 3 + [[(48, 78, 30), (62, 96, 38), (78, 114, 48), (100, 140, 66)]],
    vine=[[(65, 100, 37), (79, 121, 45), (102, 142, 53), (125, 172, 64)], [(59, 90, 34), (71, 110, 41), (94, 130, 49), (114, 158, 59)], [(44, 60, 6), (62, 84, 8), (80, 108, 10), (106, 136, 14)]],
    fir=[[(22, 35, 20), (28, 48, 23), (32, 62, 26), (37, 82, 30)], [(15, 36, 24), (15, 49, 28), (15, 63, 33), (15, 84, 46)], [(15, 28, 24), (18, 35, 24), (15, 42, 28), (17, 51, 34)], [(18, 34, 28), (22, 44, 34), (26, 54, 40), (32, 64, 48)]],
)
GAIN = dict(hedge=1.0, vine=0.84, town=0.90, conifer=1.16, maple=1.00, spruce=1.06, bush=0.88, round=1.00, bamboo=1.22, cherry=1.42, fir=1.00)


def grow(kind, out):
    rows = [tones(r, GAIN[kind]) for r in SEEN[kind]]; ALL = 15
    if kind in ('conifer', 'spruce', 'fir'):
        if kind == 'conifer': w, v, _ = needled(0.31, 0.268, 21, 13, 0.42, 0.050, 0.034, ((-0.40, 0.2, -0.40), (40, 46, 40)), 5, rise=0.20, shape=0.62, ragged=0.07, twig=0.34); wide = 0.56
        if kind == 'spruce': w, v, _ = needled(0.19, 0.425, 21, 12, 0.24, 0.033, 0.040, ((-0.52, 0.0, -0.52), (52, 56, 52)), 6, rise=0.12, shape=0.92, ragged=0.13, twig=0.32); wide = 0.855
        if kind == 'fir': w, v, _ = needled(0.31, 0.308, 20, 12, 0.26, 0.046, 0.036, ((-0.42, 0.2, -0.42), (42, 46, 42)), 7, rise=0.14, shape=0.90, ragged=0.12, twig=0.32); wide = 0.625
        write(kind, wide, [(0, w, ALL, 0)] + [(1, v, 1 << i, 1 + i) for i in range(4)], [levels(bark_sheet((0.27, 0.235, 0.21)), False)] + [levels(needle_sheet(r, 60), True) for r in rows], out); return
    if kind == 'bamboo':
        w, v, _ = bamboo(8, 0.72, 0.26, 44, 0.062, ((-0.56, -0.02, -0.40), (56, 58, 40))); wide = 0.70
        write(kind, wide, [(0, w, 1 << i, i) for i in range(4)] + [(1, v, 1 << i, 4 + i) for i in range(4)], [levels(cane_sheet(r), False) for r in rows] + [levels(leaf_sheet('long', r), True) for r in rows], out); return
    if kind == 'hedge':
        w, v, c = hedge(31); white = np.ones((256, 256, 4)); white[..., :3] = np.array([0.90, 0.93, 0.98]) * (1 + 0.03 * tiled(256, 6, 2) + 0.03 * tiled(256, 20, 5))[..., None]
        write(kind, 3.2, [(0, w, ALL, 0), (1, v, 7, 1), (1, v, 8, 2), (0, c, 8, 3)], [levels(np.clip(white, 0, 1), False) if type(i) is int else i for i in [levels(bark_sheet((0.13, 0.22, 0.07)), False), levels(leaf_sheet('oval', rows[0]), True), levels(leaf_sheet('oval', rows[3]), True), 3]], out); return
    if kind == 'vine':
        w, st, v = vine(32); write(kind, 1.57, [(0, w, ALL, 0), (0, st, ALL, 1)] + [(1, v, 1 << i, 2 + i) for i in range(3)], [levels(bark_sheet((0.52, 0.39, 0.25)), False), levels(bark_sheet((0.27, 0.20, 0.13)), False)] + [levels(leaf_sheet('maple', r), True) for r in rows], out); return
    form = 'oval'; blossom = None
    if kind == 'town': p = crown(20, 0.660, (0.352, 0.222, 0.352), (0.076, 0.122), 21, hem=10); a = leafy(p, 0.30, 0.060, 4700, 0.031, ((-0.64, 0.2, -0.64), (64, 46, 64)), 21); wide = 0.90; bark = (0.36, 0.32, 0.29)
    if kind == 'round': p = crown(17, 0.605, (0.262, 0.300, 0.262), (0.082, 0.128), 23, hem=8, hang=-0.20); a = leafy(p, 0.22, 0.046, 4300, 0.026, ((-0.56, 0.1, -0.56), (56, 50, 56)), 23); wide = 0.71; bark = (0.33, 0.29, 0.25)
    if kind == 'maple': form = 'maple'; p = crown(25, 0.560, (0.480, 0.305, 0.300), (0.088, 0.130), 24, hem=11, low=1.55, hang=-0.20); a = leafy(p, 0.17, 0.042, 5600, 0.032, ((-0.80, 0.02, -0.60), (80, 54, 60)), 24, wide=0.98, each=9); wide = 1.17; bark = (0.29, 0.25, 0.22)
    if kind == 'cherry': form = 'cherry'; p = crown(22, 0.560, (0.375, 0.330, 0.320), (0.078, 0.112), 25, hem=9, hang=-0.20); a = leafy(p, 0.15, 0.040, 4400, 0.031, ((-0.66, 0.02, -0.62), (66, 54, 62)), 25); wide = 0.94; bark = (0.33, 0.24, 0.22)
    if kind == 'bush': p = crown(26, 0.560, (0.530, 0.300, 0.500), (0.130, 0.185), 26, hem=12, low=1.45, rough=0.05, hang=-0.16); a = leafy(p, 0.045, 0.036, 4600, 0.047, ((-0.95, -0.02, -0.95), (95, 60, 95)), 26); wide = 1.42; bark = (0.30, 0.25, 0.20)
    w, v, at = a; pics = [levels(bark_sheet(bark), False)] + [levels(leaf_sheet(form, r), True) for r in rows]; parts = [(0, w, ALL, 0)] + [(1, v, 1 << i, 1 + i) for i in range(4)]
    if kind == 'cherry':        # full of blossom in spring, with few and small young leaves
        few = v.reshape(-1, 12, 12); few = few[np.random.default_rng(3).uniform(size=len(few)) < 0.16].reshape(-1, 12); parts[1] = (1, few, 1, 1); b = t.blossoms(5200, 8, 0.030, at); pics.append(levels(blossom_sheet(), True)); parts.append((2, b, 1, 5))
    write(kind, wide, parts, pics, out)


if __name__ == '__main__':
    for k in sys.argv[2:]: grow(k, sys.argv[1])
