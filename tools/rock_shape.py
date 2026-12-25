# The stones and the wood that lie on the field, as models.
#   python tools/rock_shape.py <folder with the seven pictures> <check.png>
# Each model is made so that, seen by the farm's camera, it covers the game's own picture
# of it: the outline of the boulders is taken from the picture, the rest is measured in it.
# Units are dots of the picture. X right, Y up, A away from the camera; what stands at
# (X, Y, A) is seen at the dot  foot_x + X, foot_y - UP * Y - BACK * A.
import sys, glob, struct
import numpy as np
from scipy import ndimage
from skimage import measure
from PIL import Image

UP, BACK = 0.8985, 0.4490
rng = np.random.default_rng(7)
FILES = dict(stone='3fb2_0_32_32_64', big='3ef2_188_91_248_133', rock='3772_128_188_188_228', branch='3f72_72_0_96_23', log='3eb2_72_23_96_47', post='3eb2_72_47_96_64', stump='3f32_104_0_160_48')


def picture(name):
    f = glob.glob(f'{sys.argv[1]}/1_tex_0?_{FILES[name]}.raw')[0].replace('\\', '/')
    u0, v0, u1, v1 = map(int, FILES[name].split('_')[1:])
    return np.array(struct.unpack('<%dH' % ((u1 - u0) * (v1 - v0)), open(f, 'rb').read())).reshape(v1 - v0, u1 - u0)


def smax(a, b, k): h = np.clip(0.5 + 0.5 * (a - b) / k, 0, 1); return b + (a - b) * h + k * h * (1 - h)
def smin(a, b, k): return -smax(-a, -b, k)


def ways(n, jitter):         # directions spread over a ball
    i = np.arange(n) + 0.5; y = 1 - 2 * i / n; r = np.sqrt(1 - y * y); t = i * 2.399963
    d = np.stack([r * np.cos(t), y, r * np.sin(t)], 1) + rng.normal(0, jitter, (n, 3))
    return d / np.linalg.norm(d, axis=1, keepdims=True)


def chip(d, P, inside, n, low, high, k):      # flat faces, as if pieces had broken off
    pts = np.stack([q[inside] for q in P], 1); c = pts.mean(0)
    for w in ways(n, 0.22):
        reach = ((pts - c) @ w).max(); h = reach * rng.uniform(low, high)
        d = smax(d, (P[0] - c[0]) * w[0] + (P[1] - c[1]) * w[1] + (P[2] - c[2]) * w[2] - h, k)
    return d


def outline(name):          # the edge of the picture as a radius for every direction
    s = picture(name) > 0; ys, xs = np.nonzero(s); cx, cy = (xs.min() + xs.max() + 1) / 2, (ys.min() + ys.max() + 1) / 2; rad = []
    for q in range(64):
        t = q * 2 * np.pi / 64; d = 0
        for e in np.arange(0, 45, .1):
            X, Y = int(np.floor(cx + e * np.cos(t))), int(np.floor(cy - e * np.sin(t)))
            if 0 <= X < s.shape[1] and 0 <= Y < s.shape[0] and s[Y, X]: d = e
        rad.append(d)
    return cx, cy, ndimage.gaussian_filter1d(np.array(rad), 1.6, mode='wrap')


def grid(x, y, a, step):
    return np.meshgrid(np.arange(*x, step), np.arange(*y, step), np.arange(*a, step), indexing='ij')


def boulder(name, deep, sunk, faces, low, high, k, step):
    cx, cy, rad = outline(name); hc = rad.mean() * sunk; foot = (cx, cy + UP * hc); r = rad.max() + 3
    P = grid((-r, r), (-2, hc + r), (-deep - 6, deep + 6), step); X, Y, A = P
    V = UP * (Y - hc) + BACK * A; D = -BACK * (Y - hc) + UP * A                    # as the camera sees it
    t = np.arctan2(V, X) % (2 * np.pi) * 64 / (2 * np.pi); i = np.floor(t).astype(int); f = t - i
    R = (rad[i % 64] * (1 - f) + rad[(i + 1) % 64] * f) * 1.055
    d = (np.sqrt((X * X + V * V) / R ** 2 + (D / deep) ** 2) - 1) * rad.mean()
    d = chip(d, P, d < 0, faces, low, high, k)
    return dict(name=name, foot=foot, P=P, d=d, step=step)


def lumps():                # five boulders grown together
    s = picture('rock') > 0; foot = (29.5, 32.5); step = 0.9
    P = grid((-31, 31), (-2, 34), (-24, 26), step); X, Y, A = P; V = UP * Y + BACK * A; D = -BACK * Y + UP * A
    d = np.full(X.shape, 99.)
    for x, y, away, rx, ry, rd in ((22.5, 11, 9, 13.5, 13.5, 13), (9.5, 14.5, 4, 10, 11.5, 11), (23, 25.5, 0, 18.5, 17.5, 17), (35, 19, 4, 12.5, 12.5, 13), (44.5, 25.5, -1, 15, 15.5, 14)):
        q = np.sqrt(((X + foot[0] - x) / rx) ** 2 + ((V - foot[1] + y) / ry) ** 2 + ((D - away) / rd) ** 2)
        e = (q - 1) * (rx + ry + rd) / 3; e = chip(e, P, e < 0, 17, 0.72, 0.97, 0.3); d = smin(d, e, 1.0)
    big = np.kron(np.pad(s, 4), np.ones((4, 4))) > 0; m = ndimage.gaussian_filter((ndimage.distance_transform_edt(~big) - ndimage.distance_transform_edt(big)) / 4, 3)
    edge = ndimage.map_coordinates(m, [(foot[1] - V + 4) * 4, (X + foot[0] + 4) * 4], order=1, mode='nearest')
    return dict(name='rock', foot=foot, P=P, d=smax(d, edge, 1.5), step=step)


def ridges(t, y, n, seed, much):       # bark: long plates with gaps between them
    w = 0
    for j in range(3): w = w + np.sin(t * n * (1 + j) + 2.1 * np.sin(y * (0.17 + 0.11 * j) + seed + j) + seed * j) / (1 + j)
    return much * w


def log():
    foot = (12, 17.8); P = grid((-12, 12), (-1.5, 18), (-12, 12), 0.6); X, Y, A = P; t = np.arctan2(A, X)
    R = 9.0 + ridges(t, Y, 9, 1.0, 0.16) + 0.25 * np.sin(2 * t + 1) - 0.25
    side = np.hypot(X, A) - R; top = Y - 14.9 - 0.02 * X
    return dict(name='log', foot=foot, P=P, d=smax(side, top, 0.9), step=0.6, own=(X, A, Y, top - side))


def post():                 # broken off: a crown of splinters
    foot = (12, 11.3); P = grid((-12, 12), (-1.5, 14), (-12, 12), 0.5); X, Y, A = P; t = np.arctan2(A, X)
    R = 9.0 + ridges(t, Y, 9, 4.0, 0.16) + 0.2 * np.sin(3 * t) - 0.25; r = np.hypot(X, A); side = r - R
    top = np.full(X.shape, 99.); base = 5.2 + 0.7 * np.sin(X * 0.5 + 1) * np.cos(A * 0.6)
    tips = [(rho * np.cos(q), rho * np.sin(q), h, w) for q, rho, h, w in
            [(k * 2 * np.pi / 11 + rng.uniform(-.2, .2), rng.uniform(6.6, 7.8), rng.uniform(7.6, 10.6), rng.uniform(1.8, 2.7)) for k in range(11)] + [(rng.uniform(0, 6.28), rng.uniform(1.5, 4.8), rng.uniform(6.4, 9.2), rng.uniform(1.3, 2.0)) for k in range(7)]]
    d = smax(side, Y - base, 0.4)
    for x, a, h, w in tips:
        q = np.clip((h - Y) / (h - 3.0), 0, 1.2); e = np.hypot(X - x, (A - a) * 1.25) - w * q ** 0.8; e = np.maximum(e, Y - h); d = np.minimum(d, np.maximum(e * 0.8, side))
    return dict(name='post', foot=foot, P=P, d=d, step=0.5, own=(X, A, Y, np.where(Y > base - 0.8, np.maximum(-side - 0.5, -2), -2.)))


def stump():
    foot = (28.0, 30.4); P = grid((-31, 31), (-1.5, 27), (-42, 26), 0.9); X, Y, A = P; t = np.arctan2(A, X); r = np.hypot(X, A)
    tilt = np.deg2rad(19.5); top = (Y - 16.7) * np.cos(tilt) - A * np.sin(tilt)
    R = 19.0 + ridges(t, Y, 13, 2.0, 0.28) + 0.3 * np.sin(3 * t + 1) + 2.2 * np.clip(1 - Y / 12, 0, 1) ** 2 - 0.2
    d = r - R
    for x, a, w, high in ((24.7, 6, 4.6, 12.5), (-24.7, 6, 4.6, 12.5), (19.0, -19, 5.0, 11.0), (-19.0, -19, 5.0, 11.0), (0.3, -30.5, 4.4, 11.5), (8, 24, 4, 8)):       # the roots
        l = np.hypot(x, a); u = (X * x + A * a) / l; s = (X * -a + A * x) / l; q = np.clip(u / l, 0, 1); inner = 13 / l
        fall = np.clip((q - inner) / (1 - inner), 0, 1); h = high * (1 - fall) ** 1.15 + 1.1; wide = w * (1.5 - 0.95 * fall) + 0.5 * np.sin(u * 0.5 + x)
        e = (np.sqrt((s / wide) ** 2 + (np.maximum(Y, 0) / h) ** 2 + (np.maximum(u - l, 0) / 1.5) ** 2) - 1) * np.minimum(wide, h); e = np.maximum(e, -u + 4); d = smin(d, e, 2.2)
    side = d
    return dict(name='stump', foot=foot, P=P, d=smax(side, top, 0.8), step=0.9, own=(X, (Y - 16.7) * np.sin(tilt) + A * np.cos(tilt), Y, top - side))


def branch():
    foot = (12.6, 13.5); P = grid((-13, 10), (-1.5, 10.5), (-24, 27), 0.6); X, Y, A = P
    def limb(p, q, r0, r1, seed, much):          # from p to q on the ground, given as dots of the picture; its middle line is r high
        def place(u, v, r): return np.array([u - foot[0], r, (foot[1] - v - UP * r) / BACK])
        p, q = place(*p, r0), place(*q, r1); n = q - p; l = np.linalg.norm(n); n = n / l
        w = [X - p[0], Y - p[1], A - p[2]]; s = w[0] * n[0] + w[1] * n[1] + w[2] * n[2]
        e1 = np.cross(n, [0, 1, 0]); e1 /= np.linalg.norm(e1); e2 = np.cross(e1, n)
        bend = 0.5 * np.sin(s * 0.16 + seed); a = w[0] * e1[0] + w[1] * e1[1] + w[2] * e1[2] - bend; b = w[0] * e2[0] + w[1] * e2[1] + w[2] * e2[2]
        f = np.clip(s / l, 0, 1); t = np.arctan2(b, a); R = r0 + (r1 - r0) * f + ridges(t, s, 6, seed, much) + 0.3 * np.sin(s * 0.45 + seed) * np.sin(t + 1)
        side = np.hypot(a, b) - R; ends = np.maximum(-s, s - l)
        return smax(side, ends, 0.7), (a, b, s, ends - side)
    main, own = limb((5.5, 4.6), (17.4, 17.9), 4.0, 4.3, 1.3, 0.13); twig, two = limb((7.5, 8.6), (1.4, 10.9), 2.8, 2.1, 2.6, 0.10)
    d = smin(main, twig, 1.1)
    for x, y, a, r in ((9.0, 6.4, 6.5, 1.5),):       # a knot
        d = smin(d, np.sqrt((X - x + foot[0]) ** 2 + (Y - y) ** 2 + (A - a) ** 2) - r, 1.2)
    pick = twig < main
    return dict(name='branch', foot=foot, P=P, d=d, step=0.6, own=tuple(np.where(pick, two[k], own[k]) for k in range(4)))


def mesh(m):
    X, Y, A = m['P']; s = m['step']; v, tri, nrm, _ = measure.marching_cubes(m['d'].astype(np.float32), 0.0, spacing=(s, s, s))
    q = (v / s).T; g = np.stack([ndimage.map_coordinates(c, q, order=1, mode='nearest') for c in np.gradient(ndimage.gaussian_filter(m['d'], 0.45), s)], 1); n = g / (np.linalg.norm(g, axis=1, keepdims=True) + 1e-9)
    p = v + [X[0, 0, 0], Y[0, 0, 0], A[0, 0, 0]]
    open_ = np.zeros(len(p))
    for k in (1.5, 3.5, 7.0):            # how much stands in the way of the light
        w = (p + n * k); inside = ndimage.map_coordinates(m['d'], ((w - [X[0, 0, 0], Y[0, 0, 0], A[0, 0, 0]]) / s).T, order=1, mode='nearest'); open_ += np.clip(np.minimum(inside, np.maximum(w[:, 1], 0) * 1.2 + 0.3 * k) / k, 0, 1) / 3
    if 'own' in m: at = np.stack([ndimage.map_coordinates(c, q, order=1, mode='nearest') for c in m['own']], 1); at[:, 3] = np.clip(at[:, 3] / 0.8 + 0.5, 0, 1)
    else: at = np.zeros((len(p), 4))
    under = np.maximum(-p[:, 1], 0); p[:, 2] -= under * UP / BACK * -1 * -1; p[:, 1] = np.maximum(p[:, 1], 0)      # what is in the ground slides up to it, on the same dot
    keep = ~((v[tri][:, :, 1] + Y[0, 0, 0]) < -0.9).all(1)
    a, b, c = p[tri[:, 0]], p[tri[:, 1]], p[tri[:, 2]]; area = np.linalg.norm(np.cross(b - a, c - a), axis=1); keep &= area > 1e-3
    tri = tri[keep]; used = np.unique(tri); new = np.full(len(p), -1); new[used] = np.arange(len(used))
    m.update(v=p[used], n=n[used], at=at[used], ao=open_[used], tri=new[tri]); return m


def view(m, z, pic=None):          # as the farm's camera sees it
    a = picture(m['name']); H, W = a.shape; pad = 4; im = np.zeros(((H + 2 * pad) * z, (W + 2 * pad) * z)); dep = np.full(im.shape, 1e9)
    sx = (m['foot'][0] + m['v'][:, 0] + pad) * z; sy = (m['foot'][1] - UP * m['v'][:, 1] - BACK * m['v'][:, 2] + pad) * z; d = UP * m['v'][:, 2] - BACK * m['v'][:, 1]
    L = np.array([-0.55, 0.75, -0.35]); L /= np.linalg.norm(L); shade = (0.35 + 0.6 * np.clip(m['n'] @ L, 0, 1)) * (0.4 + 0.6 * m['ao']) + 0.12 * m['at'][:, 3]
    for t in m['tri']:
        x, y = sx[t], sy[t]; x0, x1, y0, y1 = int(max(x.min(), 0)), int(min(x.max() + 1, im.shape[1] - 1)), int(max(y.min(), 0)), int(min(y.max() + 1, im.shape[0] - 1)); area = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0])
        if abs(area) < 1e-6 or x1 < x0 or y1 < y0: continue
        gx, gy = np.meshgrid(np.arange(x0, x1 + 1) + .5, np.arange(y0, y1 + 1) + .5); w1 = ((gx - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (gy - y[0])) / area; w2 = ((x[1] - x[0]) * (gy - y[0]) - (gx - x[0]) * (y[1] - y[0])) / area; w0 = 1 - w1 - w2
        ok = (w0 >= -1e-6) & (w1 >= -1e-6) & (w2 >= -1e-6); dd = w0 * d[t[0]] + w1 * d[t[1]] + w2 * d[t[2]]; s = np.s_[y0:y1 + 1, x0:x1 + 1]; ok &= dd < dep[s]
        dep[s][ok] = dd[ok]; im[s][ok] = (w0 * shade[t[0]] + w1 * shade[t[1]] + w2 * shade[t[2]])[ok]
    old = np.kron(np.pad(a, pad) > 0, np.ones((z, z))) > 0; new = dep < 1e8
    print('%-7s %5d corners %5d triangles; covers %.1f %% of the picture, %.1f %% beside it' % (m['name'], len(m['v']), len(m['tri']), 100 * (old & new).sum() / old.sum(), 100 * (new & ~old).sum() / old.sum()))
    rgb = np.stack([np.where(new, im, 0.72), np.where(new, im, 0.65), np.where(new, im, 0.38)], 2); edge = old ^ ndimage.binary_erosion(old, iterations=1); rgb[edge] = (1, 0, 0)
    o = np.zeros(old.shape + (3,)) + (0.72, 0.65, 0.38); b = np.kron(np.pad(a, pad), np.ones((z, z), int)); [o.__setitem__((old, k), ((b >> 5 * k & 31) / 31)[old]) for k in range(3)]
    return Image.fromarray((np.clip(np.concatenate([o, rgb], 0), 0, 1) * 255).astype(np.uint8))


ORDER = ('stone', 'big', 'rock', 'branch', 'log', 'post', 'stump')
all_ = dict(stone=lambda: boulder('stone', 11.5, 0.76, 34, 0.86, 0.985, 0.35, 0.75), big=lambda: boulder('big', 23, 0.74, 80, 0.91, 0.99, 0.45, 1.1), rock=lumps, branch=branch, log=log, post=post, stump=stump)
M = [mesh(all_[k]()) for k in ORDER]
ims = [view(m, 6) for m in M]; W = sum(i.width for i in ims[:4]) + 30; sheet = Image.new('RGB', (W, max(i.height for i in ims[:4]) + max(i.height for i in ims[4:]) + 10))
x = 0
for i in ims[:4]: sheet.paste(i, (x, 0)); x += i.width + 10
x = 0
for i in ims[4:]: sheet.paste(i, (x, max(q.height for q in ims[:4]) + 10)); x += i.width + 10
sheet.save(sys.argv[2])
with open('src/port/rock_shape.h', 'w', newline='\n') as f:
    f.write('/* made by tools/rock_shape.py: the stones and the wood on the field */\n#define ROCK_KINDS %d\n' % len(M)); f.write('static const struct { int first, corners, index, count; float foot[2]; } rock_model[ROCK_KINDS] = {\n'); fv = fi = 0
    for m in M: f.write('    { %d, %d, %d, %d, { %.2ff, %.2ff } },   /* %s */\n' % (fv, len(m['v']), fi, m['tri'].size, m['foot'][0], m['foot'][1], m['name'])); fv += len(m['v']); fi += m['tri'].size
    f.write('};\nstatic const s16 rock_at[%d][11] = {      /* place, the way it faces, across the wood, along it, a cut face, light */\n' % fv)
    for m in M:
        r = np.concatenate([m['v'] * 100, m['n'] * 1000, m['at'][:, :3] * 100, m['at'][:, 3:] * 1000, m['ao'][:, None] * 1000], 1).round().astype(int)
        f.write(''.join('{%s},%s' % (','.join(map(str, q)), '\n' if k % 6 == 5 else '') for k, q in enumerate(r))); f.write('\n')
    f.write('};\nstatic const u16 rock_index[%d] = {\n' % fi)
    for m in M: t = m['tri'].reshape(-1); f.write(''.join('%d,%s' % (q, '\n' if k % 40 == 39 else '') for k, q in enumerate(t))); f.write('\n')
    f.write('};\n')
