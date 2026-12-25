# Our own apple tree, grown from nothing but this file: no model, picture or scan of anybody else in it.
#
#   python tools/apple_tree.py <out folder>        -> apple_0.hmt spring, _1 summer (blossom), _2 autumn (apples), _3 winter
#
# The seasons are those of the game's own tree on the farm: green, in blossom, full of red apples, green under snow.
# One unit high, its foot at 0, y up. A file: 'HMT2', number of parts, corners and indices; per part six numbers
# (first index, how many, what it is: 0 bark, 1 leaves, 2 blossom and apples, width, height and levels of its picture);
# the corners (12 floats: place 3, facing 3, place in the picture 2, shade, sway, phase, flutter); the indices; the pictures.
import os, struct, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFilter
from scipy.ndimage import gaussian_filter, map_coordinates, zoom
from scipy.spatial import cKDTree
from skimage.measure import marching_cubes

rng = np.random.default_rng(11)
unit = lambda a: a / np.maximum(np.linalg.norm(a, axis=-1, keepdims=True), 1e-9)


def tiled(n, cells, seed, stretch=(1, 1)):
    """soft noise that repeats, -1..1; cells: how many lumps down and across"""
    r = np.random.default_rng(seed).normal(size=(cells * stretch[0], cells * stretch[1]))
    r = np.pad(r, 3, mode='wrap')
    y = np.linspace(3, 3 + cells * stretch[0], n, endpoint=False); x = np.linspace(3, 3 + cells * stretch[1], n, endpoint=False)
    a = map_coordinates(r, np.meshgrid(y, x, indexing='ij'), order=3)
    return np.clip(a / 2.0, -1, 1)


# ------------------------------------------------------------------ the crown: puffs of leaves on a broad dome
AWAY = 2.32         # the way the camera looks, which never turns on the farm
MID = np.array([0.0, 0.628, 0.0])
def crown():
    puffs = []
    for i in range(16):         # evenly round the dome, then pushed about: no garden ball
        y = 1 - (i + 0.5) / 16 * 1.50
        a = i * 2.39996 + rng.uniform(-0.38, 0.38); r = np.sqrt(max(0, 1 - y * y))
        d = np.array([np.cos(a) * r, y, np.sin(a) * r]) * rng.uniform(0.90, 1.12)
        size = rng.uniform(0.066, 0.122) * (1.0 if y > -0.2 else 0.88)
        for side in (1, -1):
            b = AWAY + side * (a % np.pi); e = np.array([np.cos(b), 0, np.sin(b)]) * np.hypot(d[0], d[2]) + [0, d[1], 0] + rng.normal(size=3) * 0.055
            puffs.append(np.r_[MID + e * np.array([0.285, 0.243, 0.285]), size * rng.uniform(0.92, 1.08)])
    for i in range(8):          # an even hem all round
        a = AWAY + i * 0.7854; puffs.append(np.r_[MID + [np.cos(a) * 0.205, -0.098 + 0.008 * (-1) ** i, np.sin(a) * 0.205], 0.084])
    puffs.append(np.r_[MID + [0, 0.0, 0], 0.17])
    puffs = np.array(puffs)
    heavy = puffs[:, 3] ** 2; puffs[:, [0, 2]] -= (puffs[:, [0, 2]] * heavy[:, None]).sum(0) / heavy.sum()        # as heavy on one side as on the other
    puffs[:, 1] += 0.012 * np.sin(np.arctan2(puffs[:, 2], puffs[:, 0]) * 3)
    return puffs


FORK, THICKNESS = 0.27, 0.047         # where the trunk ends, how thick it is


# ------------------------------------------------------------------ the wood: it grows towards places that want leaves
def grow():
    want = []
    for p in puffs:
        q = unit(rng.normal(size=(75, 3))) * (rng.uniform(0.1, 1, (75, 1)) ** 0.5) * p[3] * 0.86
        want.append(p[:3] + q)
    want = np.concatenate(want); STEP = 0.0165
    pts, par = [np.array([0.0, -0.02, 0.0])], [-1]
    way = np.array([0.0, 1.0, 0.0]); top = FORK
    while pts[-1][1] < top:        # the trunk, straight up
        pts.append(pts[-1] + way * STEP); par.append(len(pts) - 2)
    fork = len(pts) - 1
    for k in range(6):          # one straight on, five evenly round it, all alike; seen from the game's camera a pair on either side
        at = fork; a = AWAY + k * 1.2566; d = unit(np.array([np.cos(a), 1.05, np.sin(a)])) if k else way
        for j in range(8):
            pts.append(pts[at] + unit(d + np.array([0, 0.10 * j * (k > 0), 0]) + rng.normal(size=3) * 0.05) * STEP); par.append(at); at = len(pts) - 1
    kids = {}
    for _ in range(140):
        P = np.array(pts); d, i = cKDTree(P[fork - 1:]).query(want); i = i + fork - 1
        keep = d > 0.022; want, d, i = want[keep], d[keep], i[keep]
        if not len(want): break
        pull = np.zeros_like(P); near = d < 0.34
        np.add.at(pull, i[near], unit(want[near] - P[i[near]]))
        grew = 0
        for j in np.unique(i[near]):
            v = unit(unit(pull[j]) + rng.normal(size=3) * 0.16 + np.array([0, 0.05, 0]) + (0.45 * unit(P[j] - P[par[j]]) if par[j] >= 0 else 0))
            if kids.get(j, 0) >= 3: continue
            q = P[j] + v * STEP
            pts.append(q); par.append(int(j)); kids[j] = kids.get(j, 0) + 1; grew += 1
        if not grew: break
    P, par = np.array(pts), np.array(par); n = len(P)
    for _ in range(3):          # rounder bends
        s = np.zeros_like(P); c = np.zeros(n); ok = par >= 0
        np.add.at(s, par[ok], P[ok]); np.add.at(c, par[ok], 1)
        m = ok & (c > 0); Q = P.copy(); Q[m] = 0.5 * P[m] + 0.25 * P[par[m]] + 0.25 * s[m] / c[m][:, None]; P = Q
    load = np.zeros(n); kid = np.zeros(n, int); np.add.at(kid, par[par >= 0], 1); load[kid == 0] = 1
    for j in range(n - 1, 0, -1): load[par[j]] += load[j]
    R = 0.0017 * load ** (1 / 2.35); R *= THICKNESS / R[8]
    R = np.maximum(R, 0.0015); five = fork + 9 + np.arange(40).reshape(5, 8); R[five] = R[five].mean(0)      # none thicker than the other
    h = np.clip(P[:, 1], 0, 1); trunk = np.arange(n) <= fork
    R[trunk] *= 1 + 0.75 * np.exp(-h[trunk] / 0.035)            # the foot
    limb = np.full(n, -1); far = np.zeros(n)                    # which limb it hangs on, and how far out
    for j in range(1, n):
        far[j] = 0 if trunk[j] else far[par[j]] + np.linalg.norm(P[j] - P[par[j]])
        limb[j] = limb[par[j]] if limb[par[j]] >= 0 else (j if not trunk[j] and load[j] > 12 else -1)
    phase = np.where(limb >= 0, (limb * 0.61803) % 1.0, 0.0); sway = np.clip(far / 0.55, 0, 1) ** 1.4
    along = np.zeros(n)
    for j in range(1, n): along[j] = along[par[j]] + np.linalg.norm(P[j] - P[par[j]])
    print('wood: %d pieces, %d twigs, trunk %.3f thick' % (n, (kid == 0).sum(), 2 * R[8]))
    return P, par, R, sway, phase, along, kid


def plant(p):
    """a crown is wanted there: everything below works on this one tree"""
    global puffs, P, par, R, sway, phase, along, kid, twigs, twig_id
    puffs = p; P, par, R, sway, phase, along, kid = grow(); twigs = cKDTree(P[kid == 0]); twig_id = np.flatnonzero(kid == 0)


def wood():
    """thick wood as one skin (a distance field, so that limbs run smoothly into the trunk), thin twigs as tubes"""
    THICK, G = 0.0062, 0.0074
    seg = np.array([j for j in range(1, len(P)) if R[j] > THICK])
    lo = np.minimum(P[seg], P[par[seg]]).min(0) - 0.13; hi = np.maximum(P[seg], P[par[seg]]).max(0) + 0.05
    lo[1] = -0.035; dim = np.ceil((hi - lo) / G).astype(int); f = np.zeros(dim, np.float32); S = 0.0042
    roots = []
    for a in np.arange(5) * 1.2566 + np.array([0.1, -0.08, 0.12, 0.0, -0.1]):      # roots that run out into the grass
        q = [np.array([np.cos(a + t * 0.35) * (0.018 + 0.115 * t), 0.058 * (1 - t) ** 2 - 0.012, np.sin(a + t * 0.35) * (0.018 + 0.115 * t)]) for t in np.linspace(0, 1, 7)]
        roots += [(q[i], q[i + 1], 0.030 * (1 - i / 7) + 0.004, 0.030 * (1 - (i + 1) / 7) + 0.004) for i in range(6)]
    for A, B, ra, rb in [(P[par[j]], P[j], min(R[par[j]], R[j] * 1.5), R[j]) for j in seg] + roots:
        ra, rb = ra - 0.0022, rb - 0.0022; pad = max(ra, rb) + 0.03
        i0 = np.maximum(((np.minimum(A, B) - pad - lo) / G).astype(int), 0); i1 = np.minimum(((np.maximum(A, B) + pad - lo) / G).astype(int) + 2, dim)
        if (i1 <= i0).any(): continue
        g = np.stack(np.meshgrid(*[lo[k] + G * np.arange(i0[k], i1[k]) for k in range(3)], indexing='ij'), -1)
        d = B - A; t = np.clip(((g - A) @ d) / (d @ d), 0, 1)
        f[i0[0]:i1[0], i0[1]:i1[1], i0[2]:i1[2]] += np.exp(-np.clip((np.linalg.norm(g - A - t[..., None] * d, axis=-1) - (ra + (rb - ra) * t)) / S, -30, 30))
    v, tri, _, _ = marching_cubes(np.minimum(np.log(f + 1e-12), 30), 0.0); v = v * G + lo
    # where on which branch: for its bark, its grooves and its sway
    A, B = P[par[seg]], P[seg]; mid = cKDTree((A + B) / 2); _, near = mid.query(v, k=8); best = np.full(len(v), 1e9); who = np.zeros(len(v), int); tt = np.zeros(len(v))
    for k in range(8):
        s = near[:, k]; d = B[s] - A[s]; t = np.clip(((v - A[s]) * d).sum(1) / (d * d).sum(1), 0, 1); e = np.linalg.norm(v - A[s] - t[:, None] * d, axis=1) - R[seg[s]]
        m = e < best; best[m], who[m], tt[m] = e[m], s[m], t[m]
    j = seg[who]

    def around(v, j):
        d = unit(P[j] - P[par[j]]); x = unit(np.cross(d, np.tile([0.31, 0.02, 0.95], (len(d), 1)))); z = np.cross(x, d); q = v - P[par[j]]
        return np.arctan2((q * z).sum(1), (q * x).sum(1)), along[par[j]] + (q * d).sum(1)
    turn, run = around(v, j)
    fn = np.cross(v[tri[:, 1]] - v[tri[:, 0]], v[tri[:, 2]] - v[tri[:, 0]])
    if (fn * (v[tri].mean(1) - P[j[tri[:, 0]]])).sum() < 0: tri = tri[:, ::-1]; fn = -fn
    n = np.zeros_like(v); [np.add.at(n, tri[:, k], fn) for k in range(3)]; n = unit(n)
    ridge = np.sin(turn * 7 + 5 * np.sin(run * 21 + turn) + run * 9) * 0.6 + np.sin(turn * 13 - run * 34 + 2 * np.sin(run * 47)) * 0.4       # muscles and grooves
    knot = sum(np.exp(-((run - a) ** 2 / 0.00022 + (np.angle(np.exp(1j * (turn - b)))) ** 2 / 0.10)) for a, b in ((0.13, 1.2), (0.205, -1.4), (0.075, -2.6)))
    big = np.clip(R[j] / 0.045, 0, 1.3)
    v = v + n * (0.0042 * big * ridge + 0.007 * big * knot)[:, None]
    n = np.zeros_like(v); fn = np.cross(v[tri[:, 1]] - v[tri[:, 0]], v[tri[:, 2]] - v[tri[:, 0]]); [np.add.at(n, tri[:, k], fn) for k in range(3)]; n = unit(n)
    # each triangle belongs to one branch, so its bark never tears
    c = v[tri].reshape(-1, 3); jj = np.repeat(j[tri[:, 0]], 3); turn, run = around(c, jj)
    turn = turn.reshape(-1, 3); turn = turn[:, :1] + np.angle(np.exp(1j * (turn - turn[:, :1]))); round_ = np.maximum(np.round(np.repeat(R[jj].reshape(-1, 3)[:, :1], 3, 1) * 6.283 / 0.16), 1)
    skin = np.concatenate([c, n[tri].reshape(-1, 3), (turn / 6.2832 * round_).reshape(-1, 1), run[:, None] / 0.16, np.ones((len(c), 1)), sway[jj][:, None], phase[jj][:, None], np.zeros((len(c), 1))], 1)
    tubes = []
    for k in [k for k in range(1, len(P)) if R[k] <= THICK * 1.25 and P[k][1] > 0.1]:
        A, B = P[par[k]], P[k]; sides = 5 if R[k] > 0.003 else 3; d0 = unit(B - A); g = par[k]; dA = unit(A - P[par[g]]) if par[g] >= 0 else d0; ring = []
        for q, d, r, m in ((A, unit(dA + d0), min(R[g], R[k] * 1.25), g), (B + d0 * 0.0008, d0, R[k], k)):
            x = unit(np.cross(d, [0.31, 0.02, 0.95])); z = np.cross(x, d); w = np.arange(sides + 1) * 6.2832 / sides; o = np.cos(w)[:, None] * x + np.sin(w)[:, None] * z
            ring.append(np.concatenate([q + o * r, o, (w / 6.2832 * 0.4)[:, None], np.full((sides + 1, 1), along[m] / 0.16), np.ones((sides + 1, 1)), np.full((sides + 1, 1), sway[m]), np.full((sides + 1, 1), phase[k]), np.zeros((sides + 1, 1))], 1))
        a, b = ring
        for i in range(sides): tubes += [a[i], b[i], a[i + 1], a[i + 1], b[i], b[i + 1]]
    print('wood: %d triangles of trunk and limbs, %d of twigs' % (len(skin) // 3, len(tubes) // 3))
    return np.concatenate([skin, np.array(tubes)])


def frame(way, up):
    """length, width and upper side of something that points way, its face to up"""
    way = unit(way); side = unit(np.cross(up, way)); return way, side, np.cross(way, side)


def place(n, seed, depth=(0.70, 1.10)):
    """places on the outside of the puffs that no other puff covers: where, outwards, which puff"""
    g = np.random.default_rng(seed); w = puffs[:, 3] ** 2; k = g.choice(len(puffs), n * 3, p=w / w.sum())
    o = unit(g.normal(size=(n * 3, 3))); o[:, 1] = np.where(o[:, 1] < -0.55, -o[:, 1], o[:, 1])
    lump = 1 + 0.10 * np.sin(o[:, 0] * 6 + k) * np.sin(o[:, 1] * 7 + k * 2) + 0.05 * np.sin(o[:, 2] * 15 + k * 3)
    at = puffs[k, :3] + o * (puffs[k, 3] * lump * g.uniform(*depth, n * 3))[:, None]
    inside = np.zeros(n * 3, bool)
    for i, p in enumerate(puffs): inside |= (np.linalg.norm(at - p[:3], axis=1) < p[3] * 0.70) & (k != i)
    ok = np.flatnonzero(~inside)[:n]
    return at[ok], o[ok], k[ok]


BOX = (-0.62, 0.2, -0.62), (62, 46, 62)        # what the leaves' own shade is worked out in


def shade_of(at, leaves):
    """how much of the sky a place sees through the leaves"""
    G = 0.02; lo, dim = BOX; lo = np.array(lo); i = ((leaves - lo) / G).astype(int); ok = ((i >= 0) & (i < dim)).all(1)
    f = np.zeros(dim, np.float32); np.add.at(f, tuple(i[ok].T), 1.0); f = gaussian_filter(f, 0.8); s = np.zeros(len(at)); w = 0
    for d in [(0, 1, 0)] + [(np.cos(a) * 0.75, 0.66, np.sin(a) * 0.75) for a in np.arange(6) * 1.0472] + [(np.cos(a), 0.15, np.sin(a)) for a in np.arange(6) * 1.0472 + 0.5]:
        d = np.array(d); t = sum(map_coordinates(f, ((at + d * G * q - lo) / G - 0.5).T, order=1) for q in np.arange(1.2, 12, 1.0)); q = 0.35 + d[1]
        s += q * np.exp(-t * 0.031); w += q
    return np.clip((s / w - 0.14) / 0.52, 0, 1) ** 1.6        # deep between the puffs, full light on them


def sways(at):
    _, i = twigs.query(at); i = twig_id[i]; return sway[i], phase[i]


EACH = 12          # leaves on a shoot
WIDE = 0.66        # a leaf's picture: across to along


def shoots(n, seed):
    """young twigs all over the puffs: where they start, the way they grow, how long, which puff"""
    g = np.random.default_rng(seed); at, o, k = place(n, seed, (0.45, 0.98)); n = len(at); hump = np.clip(o[:, 1] * 0.6 + 0.5, 0, 1)        # longer on top of each puff, short between them
    return at, unit(o + np.array([0, 0.42, 0]) + g.normal(size=(n, 3)) * 0.34), g.uniform(0.040, 0.066, n) + 0.040 * hump * g.uniform(size=n), k


def along_shoot(t, S):
    """a place on them, 0 the start, 1 the tip; they bow a little under their leaves"""
    at, d, L, k = S; return at + d * (L * t)[:, None] - np.array([0, 0.16, 0]) * (L * t * t)[:, None]


def shoot_wood(S, L):
    V = []; at, d, _, k = S; s = np.clip(shade_of(at, L), 0, 1); sw, ph = sways(at); x = unit(np.cross(d, [0.31, 0.02, 0.95])); z = np.cross(x, d); n = len(at)
    def pt(t, w, r):
        e = x * np.cos(w) + z * np.sin(w); return np.concatenate([along_shoot(np.full(n, t), S) + e * r, e, np.full((n, 1), w * 0.06), (at[:, :1] + t * 0.4), s[:, None], sw[:, None], ph[:, None], np.full((n, 1), 0.2 * t)], 1)
    for a, b, ra, rb in ((-0.25, 0.5, 0.0016, 0.0012), (0.5, 1.0, 0.0012, 0.0006)):
        for i in range(3):
            w0, w1 = i * 2.0944, (i + 1) * 2.0944; q = [pt(a, w0, ra), pt(b, w0, rb), pt(a, w1, ra), pt(b, w1, rb)]; V += [q[0], q[1], q[2], q[2], q[1], q[3]]
    return np.stack(V, 1).reshape(-1, 12)


def leaves(S, seed, length, old=0.0, thin=1.0, lift=0.30, free=None):
    """in a spiral along every shoot, as an apple grows them: wide ones below, small bright ones round the tip"""
    g = np.random.default_rng(seed); n = len(S[0]); j = np.tile(np.arange(EACH), n); w = np.repeat(np.arange(n), EACH); S = [a[w] for a in S]; n = len(w)
    t = (j + 0.6 + g.uniform(-0.3, 0.3, n)) / EACH; d = S[1]; k = S[3]; x = unit(np.cross(d, [0.31, 0.02, 0.95])); z = np.cross(x, d); a = j * 2.39996 + w * 1.7 + g.normal(size=n) * 0.25
    out_ = x * np.cos(a)[:, None] + z * np.sin(a)[:, None]; T = t[:, None]
    way = unit(out_ + d * (0.15 + 0.95 * T ** 2) + np.array([0, -0.30, 0]) * (1 - T) + g.normal(size=(n, 3)) * 0.16)
    face = d * 0.80 + np.array([0, 0.62, 0]) + g.normal(size=(n, 3)) * 0.30
    W, A, U = frame(way, face); size = length * (0.62 + 0.52 * np.sin(np.pi * np.clip(t, 0, 1) ** 0.85)) * g.uniform(0.82, 1.18, n)
    at = along_shoot(t, S) + out_ * (length * 0.10); s = shade_of(at, at); sw, ph = sways(at)
    fresh = np.clip(0.62 * t ** 1.5 + 0.34 * s + g.normal(size=n) * 0.17, 0, 0.999)          # young bright leaves at the tips, dark ones within
    cell = (fresh * 4).astype(int) * 4 + g.integers(0, 4, n)
    if old: cell = np.where(g.uniform(size=n) < old * (0.25 + 1.3 * (np.sin(w * 2.7) > 0.45)), 12 + g.integers(0, 4, n), np.minimum(cell, 11))
    fold = g.uniform(0.12, 0.42, n)[:, None]; bend = g.uniform(0.1, 0.7, n)[:, None]; L = size[:, None]; o = unit(at - puffs[k, :3])
    def pt(a, b):       # a along, b across -0.5..0.5
        q = at + W * L * (a - 0.10 * bend * a) + A * L * WIDE * b + U * L * (abs(b) * fold - 0.22 * bend * a)
        nn = unit(U + W * bend * (a * 1.3 - 0.3) - A * np.sign(b) * fold); uv = np.stack([(cell % 4 + 0.5 + b * 0.94) / 4, (cell // 4 + 0.03 + 0.94 * a) / 4], 1)
        return np.concatenate([q, unit(nn + o * lift), uv, np.clip(s * (0.86 + 0.14 * a), 0, 1)[:, None], sw[:, None], ph[:, None], np.full((n, 1), 0.25 + 0.75 * a)], 1)
    q = [[pt(a, b) for b in (-0.5, 0.0, 0.5)] for a in (0.0, 1.0)]; V = []
    for i in range(2): V += [q[0][i], q[0][i + 1], q[1][i], q[1][i], q[0][i + 1], q[1][i + 1]]
    V = np.stack(V, 1); keep = g.uniform(size=n) < thin
    if free is not None: keep &= (np.linalg.norm(at[:, None] + W[:, None] * L[:, None] * 0.5 - free[None, :, :3], axis=2) > free[None, :, 3] * 1.35).all(1)      # nothing sticks in an apple
    return V[keep].reshape(-1, 12), at


def blossoms(n, seed, size, L):
    """bunches of five or so open flowers, facing outwards"""
    g = np.random.default_rng(seed); at, o, k = place(n, seed, (1.16, 1.34)); q = []
    for i in range(len(at)):
        m = g.integers(4, 8); e = unit(np.cross(o[i], g.normal(size=(m, 3)))) * g.uniform(0.25, 1.05, (m, 1)) * size
        q.append(np.c_[at[i] + e + o[i] * g.uniform(0, 0.5, (m, 1)) * size, unit(o[i] + e / size * 0.55 + g.normal(size=(m, 3)) * 0.22)])
    q = np.concatenate(q); at, o = q[:, :3], q[:, 3:]; n = len(at); W, S, U = frame(np.cross(o, g.normal(size=(n, 3))), o)
    r = (size * g.uniform(0.42, 0.62, n))[:, None]; s = np.clip(shade_of(at, L) * 1.15, 0, 1); sw, ph = sways(at); cell = g.integers(0, 3, n); V = []
    def pt(a, b):
        h = 0.0 if a == 0 and b == 0 else 0.32
        return np.concatenate([at + (W * a + S * b + U * h) * r, unit(o - (W * a + S * b) * 0.35), np.stack([(cell + 0.5 + a * 0.48) / 4, np.full(n, 0.125) + b * 0.12], 1), s[:, None], sw[:, None], ph[:, None], np.full((n, 1), 0.5)], 1)
    c = pt(0, 0); e = [pt(-1, -1), pt(1, -1), pt(1, 1), pt(-1, 1)]
    for i in range(4): V += [c, e[i], e[(i + 1) % 4]]
    print('blossom: %d flowers' % n)
    return np.stack(V, 1).reshape(-1, 12)


def apples(n, seed, size, L):
    """round, with a dimple and a stalk, hanging singly and in pairs"""
    g = np.random.default_rng(seed); at, o, k = place(n * 8, seed, (1.22, 1.32)); pick = []
    for i in range(len(at)):        # not in heaps, more of them low and on the sides
        if o[i][1] < 0.75 and all(np.linalg.norm(at[i] - at[j]) > size * 1.7 for j in pick): pick.append(i)
        if len(pick) == n: break
    V = []; balls = []; NU, NV = 12, 8; s = np.clip(shade_of(at, L) * 1.2, 0, 1); sw, ph = sways(at)
    for i in pick:
        for t in range(1 + (g.uniform() < 0.35)):
            r = size * g.uniform(0.44, 0.56); lean = unit(np.array([g.normal() * 0.28, 1, g.normal() * 0.28])); x = unit(np.cross(lean, [0.3, 0.1, 0.9])); z = np.cross(x, lean)
            mid = at[i] + o[i] * r * 0.55 + (unit(np.cross(o[i], [0, 1, 0]) * (1 if g.uniform() < 0.5 else -1) - [0, 0.35, 0]) * size * 1.02 if t else 0) - np.array([0, r * 0.4, 0]); balls.append(np.r_[mid, r])
            grid = np.zeros((NV + 1, NU + 1, 12))
            for b in range(NV + 1):
                th = np.pi * b / NV; rad = np.sin(th) * (1 + 0.10 * np.cos(th)); h = np.cos(th) * 0.92 - 0.24 * np.exp(-(rad / 0.30) ** 2) * np.sign(np.cos(th)) * (1 if b < NV / 2 else 0.6)
                for a in range(NU + 1):
                    w = 6.2832 * a / NU; e = x * np.cos(w) + z * np.sin(w); q = mid + (e * rad + lean * h) * r; nn = unit(e * np.sin(th) + lean * np.cos(th))
                    grid[b, a] = np.r_[q, nn, (0.02 + 0.96 * a / NU), 0.27 + 0.46 * b / NV, s[i] * (0.80 + 0.20 * np.cos(th)), sw[i], ph[i], 0.0]
            for b in range(NV):
                for a in range(NU): V += [grid[b, a], grid[b + 1, a], grid[b, a + 1], grid[b, a + 1], grid[b + 1, a], grid[b + 1, a + 1]]
            for a in range(3):      # the stalk
                w = [6.2832 * (a + c) / 3 for c in (0, 1)]; e = [x * np.cos(c) + z * np.sin(c) for c in w]; b0 = mid + lean * r * 0.55; b1 = mid + lean * r * 1.75 + x * r * 0.2
                q = [np.r_[b0 + e[0] * r * 0.09, e[0], 0.85, 0.05, 0.8, sw[i], ph[i], 0.0], np.r_[b1 + e[0] * r * 0.09, e[0], 0.85, 0.2, 0.8, sw[i], ph[i], 0.0], np.r_[b0 + e[1] * r * 0.09, e[1], 0.9, 0.05, 0.8, sw[i], ph[i], 0.0], np.r_[b1 + e[1] * r * 0.09, e[1], 0.9, 0.2, 0.8, sw[i], ph[i], 0.0]]
                V += [q[0], q[1], q[2], q[2], q[1], q[3]]
    print('apples: %d' % (len(V) // (NU * NV * 6 + 18)))
    return np.array(V), np.array(balls)


# ------------------------------------------------------------------ the pictures, painted here
def bark_picture(n=512):
    y, x = np.mgrid[0:n, 0:n] / n
    warp = 0.035 * tiled(n, 4, 1) + 0.012 * tiled(n, 12, 2)
    r = np.random.default_rng(5); q = r.uniform(size=(150, 2)); q = np.concatenate([q + [a, b] for a in (-1, 0, 1) for b in (-1, 0, 1)]); K = np.array([1.0, 2.1])
    d, i = cKDTree(q * K).query(np.stack([(y + warp).ravel(), (x + warp * 0.7).ravel()], 1) * K, k=2)       # flat scales, longer than wide
    gap = (d[:, 1] - d[:, 0]).reshape(n, n); own = r.uniform(size=150)[i[:, 0].reshape(n, n) % 150]
    crack = np.exp(-(gap / 0.012) ** 2); plate = np.clip(gap / 0.05, 0, 1)
    fine = 0.5 * tiled(n, 16, 3, (1, 3)) + 0.5 * tiled(n, 40, 4, (1, 2))
    tone = 0.50 + 0.10 * (own - 0.5) + 0.09 * fine + 0.05 * tiled(n, 5, 6) + 0.05 * plate - 0.23 * crack
    c = tone[..., None] * np.array([1.0, 0.86, 0.72])
    lichen = np.clip((tiled(n, 7, 7) + 0.45 * tiled(n, 28, 8) - 0.42) * 5, 0, 1)[..., None] * 0.42 * (1 - crack[..., None])
    c = c * (1 - lichen) + lichen * np.array([0.60, 0.63, 0.50])
    return np.dstack([c, np.ones((n, n))])


def leaf_picture(tones, n=1024):
    """4 x 4 apple leaves: oval, pointed, saw-edged, with a pale rib and soft veins. Row = how old, column = which form"""
    m = n // 4; a = np.zeros((n, n, 4)); y, x = np.mgrid[0:m, 0:m] / m
    for row in range(4):
        for col in range(4):
            g = np.random.default_rng(row * 4 + col); t = np.clip((y - 0.06) / 0.90, 0, 1); side = (x - 0.5 - 0.02 * np.sin(t * 3 + col))
            wide = 0.40 * np.sin(np.pi * t ** (0.72 + 0.05 * col)) ** 0.80 * (1 - 0.16 * t); saw = 0.016 * (((t * 19 + 0.13 * col) % 1.0)) * (t > 0.08) * (t < 0.96)
            edge = wide + saw - abs(side); blade = np.clip(edge * m / 2.0 + 0.5, 0, 1) * (y > 0.05) * (y < 0.965); stalk = np.clip((0.013 - abs(side)) * m / 1.5, 0, 1) * (y < 0.12)
            v = (t - abs(side) * 1.05) * 8.5; near = abs(v - np.round(v)); vein = np.exp(-(near / 0.075) ** 2) * np.clip(1 - abs(side) / np.maximum(wide, 1e-3), 0, 1) ** 0.6 * (t > 0.05); rib = np.exp(-(side / (0.011 * (1.25 - t))) ** 2)
            base = np.array(tones[row]) * (1 + 0.07 * (g.uniform() - 0.5)); puff = 0.05 * np.cos(np.clip(near, 0, 0.5) * 6.283) * -1
            c = base * (1 + puff + 0.10 * (0.5 - t) + 0.05 * gaussian_filter(g.normal(size=(m, m)), 9) * 9)[..., None] * (1 - 0.13 * np.exp(-edge / 0.02))[..., None]
            c = c * (1 - 0.22 * vein[..., None]) + 0.22 * vein[..., None] * np.minimum(base * 1.35 + 0.05, 1); c = c * (1 - 0.55 * rib[..., None]) + 0.55 * rib[..., None] * np.minimum(base * 1.45 + 0.08, 1)
            a[row * m:(row + 1) * m, col * m:(col + 1) * m] = np.dstack([np.clip(c, 0, 1), np.maximum(blade, stalk)])
    return a


def fruit_picture(n=512):
    """top: three flowers and stalk brown; middle: the skin of an apple, from its dimple to its foot"""
    m = n // 4; a = np.zeros((n, n, 4)); y, x = (np.mgrid[0:m, 0:m] + 0.5) / m * 2 - 1
    for k in range(3):
        r, w = np.hypot(x, y), np.arctan2(y, x) + k * 0.4; c = np.zeros((m, m, 3)); al = np.zeros((m, m)); g = np.random.default_rng(k)
        for p in range(5):
            e = np.angle(np.exp(1j * (w - p * 1.2566 - g.uniform(-0.08, 0.08)))); L = 0.93 + 0.05 * g.uniform(-1, 1); u = r * np.cos(e); v = r * np.sin(e); t = np.clip(u / L, 0, 1)
            wide = 0.37 * np.sin(np.pi * np.clip(t, 0, 1) ** 1.25) ** 0.62 - 0.02 * np.exp(-(v / 0.05) ** 2) * (t > 0.85); q = np.clip((wide - abs(v)) * m / 3 + 0.5, 0, 1) * (u > 0)
            pink = np.clip((t - 0.55) * 1.6, 0, 1) * (0.42 + 0.38 * (k == 1)) + 0.10 * np.exp(-(v / 0.03) ** 2); col = np.array([0.99, 0.965, 0.955]) * (1 - 0.10 * np.clip(1 - (wide - abs(v)) / 0.10, 0, 1) - 0.12 * np.exp(-t * 6))[..., None]
            col = col * (1 - pink[..., None]) + pink[..., None] * np.array([0.99, 0.60, 0.74]); c = c * (1 - q[..., None]) + col * q[..., None]; al = np.maximum(al, q)
        heart = np.clip((0.15 - r) * m / 3, 0, 1); c = c * (1 - heart[..., None]) + heart[..., None] * np.array([0.80, 0.80, 0.35]); al = np.maximum(al, heart)
        for p in range(14):
            w0 = p * 0.4488 + g.uniform(-0.1, 0.1); r0 = g.uniform(0.18, 0.30); q = np.clip((0.042 - np.hypot(x - np.cos(w0) * r0, y - np.sin(w0) * r0)) * m / 3, 0, 1)[..., None]; c = c * (1 - q) + q * np.array([0.96, 0.78, 0.25])
        a[:m, k * m:(k + 1) * m] = np.dstack([c * 0.72, al])
    a[:m, 3 * m:] = [0.40, 0.29, 0.18, 1]
    h, u = np.mgrid[0:2 * m, 0:n]; h = h / (2 * m); u = u / n; streak = tiled(n, 4, 21, (1, 10))[:2 * m] * 0.5 + tiled(n, 4, 22, (1, 24))[:2 * m] * 0.5
    ripe = np.clip(0.97 + 0.22 * np.sin(u * 6.283) + 0.13 * streak - 0.95 * np.exp(-((h - 0.02) / 0.10) ** 2) - 0.35 * np.clip((h - 0.80) / 0.2, 0, 1), 0, 1)[..., None]
    c = np.array([0.62, 0.50, 0.17]) * (1 - ripe) + ripe * (np.array([0.62, 0.060, 0.055]) * (1 + 0.07 * streak[..., None])); dot = np.random.default_rng(9).uniform(size=(2 * m, n)) > 0.9965; dot = gaussian_filter(dot.astype(float), 0.9)[..., None] * 3.2
    c = c * (1 - np.clip(dot, 0, 0.6)) + np.clip(dot, 0, 0.6) * np.array([0.95, 0.72, 0.45]); a[m:3 * m] = np.dstack([np.clip(c, 0, 1), np.ones((2 * m, n))])
    return a


def levels(a, cut):
    """the picture and its smaller levels; what is cut out keeps its covered area, and its colour up to the edge"""
    want = (a[..., 3] > 0.5).mean(); res = []
    while True:
        b = a.copy(); al = a[..., 3]
        if cut:
            if res:
                lo, hi = 0.2, 6.0
                for _ in range(12): t = (lo + hi) / 2; lo, hi = (t, hi) if (al * t > 0.5).mean() < want else (lo, t)
                b[..., 3] = np.clip(al * (lo + hi) / 2, 0, 1)
            rgb = a[..., :3] * al[..., None]; f, w = rgb.copy(), al.copy()
            for r in (1, 2, 4, 8, 16):
                for ax in (0, 1): f = f + 0.25 * (np.roll(f, r, ax) + np.roll(f, -r, ax)); w = w + 0.25 * (np.roll(w, r, ax) + np.roll(w, -r, ax))
            b[..., :3] = np.where((al > 0.35)[..., None], rgb / np.maximum(al, 1e-6)[..., None], f / np.maximum(w, 1e-6)[..., None])
        res.append((np.clip(b, 0, 1) * 255 + 0.5).astype(np.uint8))
        if len(a) == 1: return res
        p = a.copy(); p[..., :3] *= p[..., 3:]; p = (p[0::2, 0::2] + p[1::2, 0::2] + p[0::2, 1::2] + p[1::2, 1::2]) / 4; p[..., :3] /= np.maximum(p[..., 3:], 1e-6); a = p


def write(name, parts, out='.'):
    head, vs, ix, tex, nv, ni = [], [], [], [], 0, 0
    for kind, v, t in parts:
        v = np.ascontiguousarray(v.astype('<f4')); u, inv = np.unique(v.view([('', v.dtype)] * 12), return_inverse=True); u = u.view('<f4').reshape(-1, 12)
        head.append(struct.pack('<6I', ni, len(v), kind, len(t[0]), len(t[0]), len(t))); vs.append(u); ix.append(inv.ravel().astype('<u4') + nv); tex += t; nv += len(u); ni += len(v)
    p = os.path.join(out, name)
    with open(p, 'wb') as f:
        f.write(b'HMT2' + struct.pack('<3I', len(head), nv, ni) + b''.join(head)); [f.write(q.tobytes()) for q in vs + ix + tex]
    print('%s: %d triangles, %.1f MB' % (p, ni // 3, os.path.getsize(p) / 1e6))


if __name__ == '__main__':
    out = sys.argv[1]; os.makedirs(out, exist_ok=True); plant(crown())
    LONG = 0.030
    green = [(0.13, 0.27, 0.07), (0.19, 0.35, 0.08), (0.27, 0.43, 0.09), (0.38, 0.53, 0.12)]
    summer = [(0.11, 0.24, 0.08), (0.155, 0.31, 0.09), (0.215, 0.38, 0.10), (0.31, 0.46, 0.13)]
    autumn = [(0.16, 0.28, 0.06), (0.25, 0.37, 0.07), (0.37, 0.45, 0.08), (0.72, 0.48, 0.07)]
    winter = [(0.13, 0.22, 0.12), (0.155, 0.255, 0.135), (0.18, 0.28, 0.145), (0.215, 0.31, 0.16)]
    S = shoots(4100, 3); w = wood(); full, at = leaves(S, 3, LONG); fruits, balls = apples(75, 12, 0.047, at); aut, _ = leaves(S, 3, LONG, 0.24, free=balls); win, _ = leaves(S, 3, LONG, 0.0, 0.92, lift=1.5)
    s = shade_of(w[:, :3], at); w[:, 8] = np.clip(s * 1.05, 0, 1); w = np.concatenate([w, shoot_wood(S, at)])
    bark, fruit = levels(bark_picture(), False), levels(fruit_picture(), True)
    pic = {k: levels(leaf_picture(t), True) for k, t in (('g', green), ('s', summer), ('a', autumn), ('w', winter))}
    write('apple_0.hmt', [(0, w, bark), (1, full, pic['g'])], out)
    write('apple_1.hmt', [(0, w, bark), (1, full, pic['s']), (2, blossoms(520, 8, 0.025, at), fruit)], out)
    write('apple_2.hmt', [(0, w, bark), (1, aut, pic['a']), (2, fruits, fruit)], out)
    write('apple_3.hmt', [(0, w, bark), (1, win, pic['w'])], out)
