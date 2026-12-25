# Which plants stand on a map: cards with holes, put together by nearness, with the trunk below them.
#   plants.py list <maps..>     plants.py sheet <out.png> <maps..>
import sys, collections
import numpy as np
from PIL import Image, ImageDraw
import allmaps as a
from scipy.spatial import cKDTree

def cards(n):
    h, (no, P, _, _) = a.load(n); L = []; hole = {}
    for i, q in enumerate(P):
        q['i'] = i; q['V'] = np.array(q['v'], float); q['card'] = False
        if 'uv' not in q: continue
        uv = np.array(q['uv']); u0, v0 = uv.min(0); u1, v1 = uv.max(0); k = (q['tpage'], q['clut'], u0, v0, u1, v1)
        if k not in hole: t = a.mm.page(q['tpage'], q['clut'])[v0:v1 + 1, u0:u1 + 1]; hole[k] = (t[..., 3] == 0).mean() if t.size else 0
        q['uvb'] = k; q['holes'] = hole[k]; q['card'] = 0.10 < hole[k] < 0.96 and max(u1 - u0, v1 - v0) >= 8 and not (q['mode'] & 2)
        if q['card']: L.append(q)
    return h, P, L

def groups(L, reach):
    """cards of one kind of leaf that touch or overlap in the plan"""
    up = list(range(len(L)))
    def root(i):
        while up[i] != i: up[i] = up[up[i]]; i = up[i]
        return i
    c = np.array([q['V'].mean(0) for q in L]); t = cKDTree(c[:, [0, 2]])
    for i, j in t.query_pairs(reach):
        if (L[i]['tpage'], L[i]['clut']) == (L[j]['tpage'], L[j]['clut']): up[root(i)] = root(j)
    G = collections.defaultdict(list)
    for i, q in enumerate(L): G[root(i)].append(q)
    return list(G.values())

def view(Q, N=300, size=None):
    """as the game's camera sees them"""
    V = np.concatenate([q['V'] for q in Q]); m = (V.min(0) + V.max(0)) / 2; s = N / (size or np.ptp(V, axis=0).max() * 1.35); r = np.sqrt(0.5); t = 0.62
    R = np.array([[r, 0, r], [r * np.sin(t), np.cos(t), -r * np.sin(t)], [-r * np.cos(t), np.sin(t), r * np.cos(t)]]); img = np.zeros((N, N, 3)) + [70, 110, 60]; zb = np.full((N, N), 1e9)
    for q in Q:
        W = (q['V'] - m) @ R.T
        for tri in ([0, 1, 2], [2, 1, 3])[:len(W) - 2]:
            v = W[tri]; x = v[:, 0] * s + N / 2; y = v[:, 1] * s + N / 2; d = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0])
            if abs(d) < 1e-6: continue
            Y, X = np.mgrid[max(0, int(y.min())):max(0, min(int(y.max()) + 2, N)), max(0, int(x.min())):max(0, min(int(x.max()) + 2, N))]
            l1 = ((X - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (Y - y[0])) / d; l2 = ((x[1] - x[0]) * (Y - y[0]) - (X - x[0]) * (y[1] - y[0])) / d; l0 = 1 - l1 - l2
            z = l0 * v[0, 2] + l1 * v[1, 2] + l2 * v[2, 2]; k = (l0 >= -1e-6) & (l1 >= -1e-6) & (l2 >= -1e-6) & (z < zb[Y, X]); c = np.array([q['c'][i] for i in tri], float); col = l0[..., None] * c[0] + l1[..., None] * c[1] + l2[..., None] * c[2]
            if 'uv' in q:
                uv = np.array([q['uv'][i] for i in tri], float); U = np.clip(l0 * uv[0, 0] + l1 * uv[1, 0] + l2 * uv[2, 0], 0, 255).astype(int); T = np.clip(l0 * uv[0, 1] + l1 * uv[1, 1] + l2 * uv[2, 1], 0, 255).astype(int)
                p = a.mm.page(q['tpage'], q['clut'])[T, U]; k &= p[..., 3] > 0; col = p[..., :3] * col / 128
            img[Y[k], X[k]] = np.clip(col[k], 0, 255); zb[Y[k], X[k]] = z[k]
    return Image.fromarray(img.astype(np.uint8))

def kinds(n):
    h, P, L = cards(n); by = collections.defaultdict(list)
    for q in L: by[(q['tpage'], q['clut'])].append(q)
    return h, P, by

# ------------------------------------------------------------------ the table for the game: which tree stands where, and which old faces go
KINDS = ['town', 'conifer', 'maple', 'spruce', 'round', 'cherry', 'fir', 'bush', 'bamboo', 'hedge', 'vine']
TOWN, CONIFER, MAPLE, SPRUCE, ROUND, CHERRY, FIR, BUSH, BAMBOO, HEDGE, VINE = range(11)
WHERE = {24: {(8, 0x3e14): TOWN}, 28: {(8, 0x3e14): TOWN}, 32: {(7, 0x3e5b): TOWN, (7, 0x3e1a): CONIFER, (7, 0x3e56): VINE}, 36: {(7, 0x3e57): HEDGE, (6, 0x3e5f): TOWN, (7, 0x3e23): CONIFER}, 40: {(8, 0x3c99): HEDGE, (7, 0x3d18): TOWN, (7, 0x3e1d): CONIFER},
         44: {(5, 0x3e5c): HEDGE, (6, 0x3c9f): TOWN, (5, 0x3d9f): CONIFER}, 48: {(7, 0x3d9d): HEDGE, (7, 0x3e1b): TOWN}, 52: {(6, 0x3e5d): HEDGE, (5, 0x3ea1): TOWN, (6, 0x3edd): CONIFER}, 56: {(9, 0x3d1d): HEDGE, (7, 0x3bdd): TOWN, (7, 0x3c98): CONIFER},
         64: {(5, 0x2a54): MAPLE, (5, 0x2b54): SPRUCE, (6, 0x2a94): BUSH}, 68: {(8, 0x30d4): MAPLE, (136, 0x3f94): ROUND}, 72: {(7, 0x2d94): BAMBOO, (8, 0x2cd4): CHERRY, (135, 0x3f54): ROUND}, 76: {(6, 0x3954): BUSH, (134, 0x3dd4): FIR}}
TRUNK = {FIR: (133, 0x3d94)}
unit = lambda v: v / (np.linalg.norm(v) + 1e-9)
flat = lambda v: np.array([v[0], v[2]])

def join(items, near):
    up = list(range(len(items)))
    def root(i):
        while up[i] != i: i = up[i]
        return i
    for i in range(len(items)):
        for j in range(i):
            if near(items[i], items[j]): up[root(i)] = root(j)
    G = collections.defaultdict(list)
    for i, x in enumerate(items): G[root(i)].append(x)
    return list(G.values())

def frame(q, box):
    """a card tells where its whole picture stands: lower middle, the way across, the way up"""
    uv = np.array(q['uv'], float); M, _, rank, _ = np.linalg.lstsq(np.c_[uv, np.ones(len(uv))], q['V'], rcond=None)
    if rank < 3: return None
    u0, v0, u1, v1 = box; return dict(q=q, foot=np.array([(u0 + u1) / 2, v1, 1]) @ M, side=M[0] * (u1 - u0), up=-M[1] * (v1 - v0))

def standing(P, c, r, top, seen):
    """what stands close around a middle: the trunk"""
    return [q for q in P if q['i'] not in seen and np.ptp(q['V'][:, 1]) > 50 and q['V'][:, 1].min() > top - 60 and (np.hypot(q['V'][:, 0] - c[0], q['V'][:, 2] - c[1]) < r).all()]

def trees(base):
    h, P, by = kinds(base); out = []; count = collections.Counter()
    for q in P:
        k = count[q['obj']]; count[q['obj']] += 1; q['at'] = (q['obj'], k)
    for (tp, cl), kind in WHERE[base].items():
        L = [q for q in P if 'uv' in q and (q['tpage'], q['clut']) == (tp, cl)]; C = [q for q in L if q['card']]
        if kind in (TOWN, CONIFER):
            mid = lambda q: flat((q['V'].min(0) + q['V'].max(0)) / 2)
            if kind == TOWN: G = join([q for q in C if np.ptp(q['V'][:, 1]) < 5], lambda a, b: np.hypot(*(mid(a) - mid(b))) < 120)
            else: G = groups(C, 260)
            for g in G:
                V = np.concatenate([q['V'] for q in g]); c = flat((V.min(0) + V.max(0)) / 2); top = V[:, 1].min(); seen = {q['i'] for q in g}; t = standing(P, c, 260, top, seen); foot = max([q['V'][:, 1].max() for q in t], default=V[:, 1].max())
                out.append(dict(kind=kind, x=c[0], z=c[1], y=foot, high=foot - top, wide=np.mean([np.ptp(V[:, 0]), np.ptp(V[:, 2])]), turn=0.0, mirror=0, faces=g + t, crown=V[:, 1].max(), trunk=len(t)))
            continue
        if kind == HEDGE:
            for g in join(L, lambda a, b: len({tuple(map(int, v)) for v in a['v']} & {tuple(map(int, v)) for v in b['v']}) > 0):
                V = np.concatenate([q['V'] for q in g]); lo, hi = V.min(0), V.max(0); c = flat((lo + hi) / 2); w = np.ptp(V, axis=0)
                if max(w[0], w[2]) < 600:       # cut off where the map ends: the whole block, the rest of it outside
                    A = np.concatenate([q['V'] for q in P]); k = 0 if w[0] < w[2] + 0.5 and w[0] != 400 else 2; c[k // 2] = hi[k] - 352 if lo[k] - A[:, k].min() < A[:, k].max() - hi[k] else lo[k] + 352; w[k] = 704; print('  a cut one', lo, hi, 'now at', c)
                out.append(dict(kind=kind, x=c[0], z=c[1], y=hi[1], high=w[1], wide=max(w[0], w[2]), turn=0.0 if w[0] > w[2] else np.pi / 2, mirror=0, faces=g, crown=hi[1], trunk=0))
            continue
        if kind == VINE:        # the laths, the posts with the stems, the leaves
            for b in L:
                lo, hi = b['V'].min(0), b['V'].max(0); g = [q for q in P if 'uv' in q and (q['tpage'], q['clut']) in ((7, 0x3e56), (7, 0x3994), (7, 0x3914), (6, 0x3e18)) and (q['V'] > lo - [190, 200, 190]).all() and (q['V'] < hi + [190, 600, 190]).all()]
                c = flat((lo + hi) / 2); y = max(q['V'][:, 1].max() for q in g); out.append(dict(kind=kind, x=c[0], z=c[1], y=y, high=640.0, wide=1005.0, turn=np.pi / 2, mirror=0, faces=g, crown=y, trunk=0))
            continue
        if kind == BUSH and base == 76:     # these are boxes, wider above than below
            for g in join(L, lambda a, b: len({tuple(map(int, v)) for v in a['v']} & {tuple(map(int, v)) for v in b['v']}) > 0):
                V = np.concatenate([q['V'] for q in g]); lo, hi = V.min(0), V.max(0); c = flat((lo + hi) / 2); out.append(dict(kind=kind, x=c[0], z=c[1], y=hi[1], high=hi[1] - lo[1], wide=np.ptp(V[:, 0]), turn=0.0, mirror=0, faces=g, crown=hi[1], trunk=0))
            continue
        uv = np.concatenate([np.array(q['uv']) for q in C]); box = (*uv.min(0), *uv.max(0)); F = [f for f in (frame(q, box) for q in L) if f]
        for g in join(F, lambda a, b: np.hypot(*flat(a['foot'] - b['foot'])) < 230 and np.sign(a['side'][0] + a['side'][2]) == np.sign(b['side'][0] + b['side'][2])):
            foot = np.mean([f['foot'] for f in g], 0); side = np.mean([f['side'] for f in g], 0); V = np.concatenate([f['q']['V'] for f in g]); y = foot[1]; top = y + np.mean([f['up'][1] for f in g]); c = flat(foot); t = []; wide = np.hypot(side[0], side[2])
            if kind in TRUNK:       # the crown leans to the camera, so it is as high as it looks above its trunk
                T = [q for q in P if 'uv' in q and (q['tpage'], q['clut']) == TRUNK[kind] and np.ptp(q['V'][:, 1]) > 50]; m = flat((V.min(0) + V.max(0)) / 2); T = join(T, lambda a, b: np.hypot(*flat(a['V'].mean(0) - b['V'].mean(0))) < 260) if 'trunks' not in by else by['trunks']; by['trunks'] = T
                n = [flat(np.mean([q['V'].mean(0) for q in x], 0)) for x in T]; j = int(np.argmin([np.hypot(*(x - m)) for x in n])); t = T[j]; TV = np.concatenate([q['V'] for q in t]); c = flat((TV.min(0) + TV.max(0)) / 2); y = TV[:, 1].max(); up = np.mean([f['up'] for f in g], 0); e = up / np.linalg.norm(up); head = foot + up
                top = y - ((head - np.array([c[0], y, c[1]])) @ e) / -e[1]
            out.append(dict(kind=kind, x=c[0], z=c[1], y=y, high=y - top, wide=wide, turn=np.arctan2(side[2], side[0]) % np.pi, mirror=int(side[0] + side[2] < 0), faces=[f['q'] for f in g] + t, crown=V[:, 1].max(), trunk=len(t)))
    return h, P, out

def number(P):
    count = collections.Counter()
    for q in P: q['at'] = (q['obj'], count[q['obj']]); count[q['obj']] += 1
corners = lambda q: frozenset(tuple(int(c) for c in v) for v in q['v'])

def season(base, T, P0, n):
    """the same trees on another map of the place: the faces with the same corners, and what winter laid on them"""
    h, P, _ = cards(n); number(P); by = collections.defaultdict(list); old = {corners(q) for q in P0}; F = []; lost = 0; extra = 0
    for q in P: by[corners(q)].append(q)
    got = set()
    for t in T:
        k = 0
        for f in t['faces']:
            m = by.get(corners(f), []); k += len(m) > 0
            for q in m: got.add(q['i'])
        lost += len(t['faces']) - k
    new = [q for q in P if q['i'] not in got and corners(q) not in old]
    for t in T:
        s = np.array([np.cos(t['turn']), np.sin(t['turn'])]); r = t['wide'] * 0.62; top = t['y'] - t['high']
        for q in new:
            if q['i'] in got: continue
            d = q['V'][:, [0, 2]] - [t['x'], t['z']]; y = q['V'][:, 1]
            if y.max() > t['y'] + 60 or y.min() < top - 120 or (y.max() > t['y'] - 60 and np.ptp(y) < 60): continue
            if (np.hypot(d[:, 0], d[:, 1]) < r).all() if t['kind'] in (TOWN, CONIFER, BUSH, FIR, HEDGE, VINE) else (abs(d @ s) < r).all() and (abs(d @ [-s[1], s[0]]) < 90).all(): got.add(q['i']); extra += 1
    return h, P, sorted(P[i]['at'] for i in got), lost, extra

def checksum(n):
    import struct
    h, _ = a.load(n); s = h['sec']; k = struct.unpack_from('<I', s, 0x2008)[0]; r = k
    for i in range(k):
        vt, nv, nt, nn, pt, np_, sc = struct.unpack_from('<7I', s, 0x200C + 28 * i); r = (r * 31 + nv + np_ * 7 + vt) & 0xFFFFFFFF
    return r

if __name__ == '__main__':
    if sys.argv[1] == 'table':      # table <out> <base maps..>: one piece for every map of these places
        import struct, pickle
        R = []
        for b in map(int, sys.argv[3:]):
            h, P, T = trees(b); T.sort(key=lambda t: (t['kind'], t['z'], t['x']))
            for t in T:      # our bamboo is wider than the old picture: this clump would stand in the hot spring
                if t['kind'] == BAMBOO and abs(t['x'] + 10374) < 12 and abs(t['z'] - 6030) < 12: t['x'] -= 230; t['z'] -= 230
            for n in [b + i for i in range(4)] + (list(range(222, 229)) if b == 52 else []):
                try: h2, P2, F, lost, extra = season(b, T, P, n)
                except Exception as e: print(n, 'no map', repr(e)[:60]); continue
                print(n, 'place', h2['place'], len(T), 'trees', len(F), 'faces out,', lost, 'not found,', extra, 'more')
                R.append(struct.pack('<IHH', checksum(n), len(T), len(F)) + b''.join(struct.pack('<8h', t['kind'], round(t['x']), round(t['y']), round(t['z']), round(t['high']), round(t['wide']), round(t['turn'] * 10000), t['mirror']) for t in T) + b''.join(struct.pack('<2H', *f) for f in F))
        pickle.dump(R, open(sys.argv[2], 'wb'))
    elif sys.argv[1] == 'join':     # join <out> <pieces..>
        import struct, pickle
        R = [x for p in sys.argv[3:] for x in pickle.load(open(p, 'rb'))]; open(sys.argv[2], 'wb').write(b'HMP1' + struct.pack('<I', len(R)) + b''.join(R)); print(len(R), 'maps', len({x[:4] for x in R}), 'different')
    elif sys.argv[1] == 'trees':
        for n in map(int, sys.argv[2:] or WHERE):
            h, P, T = trees(n); C = collections.Counter(KINDS[t['kind']] for t in T); print(n, dict(C))
            for k in sorted({t['kind'] for t in T}):
                L = [t for t in T if t['kind'] == k]; f = lambda key: '%d..%d' % (min(t[key] for t in L), max(t[key] for t in L)); print('   ', KINDS[k], 'high', f('high'), 'wide', f('wide'), 'foot', f('y'), 'faces', collections.Counter(len(t['faces']) for t in L).most_common(4), 'trunk', collections.Counter(t['trunk'] for t in L).most_common(3))
    elif sys.argv[1] == 'list':
        for n in map(int, sys.argv[2:]):
            h, P, by = kinds(n)
            for k, L in sorted(by.items()):
                lie = np.mean([abs(np.cross(q['V'][1] - q['V'][0], q['V'][2] - q['V'][0])[1]) / (np.linalg.norm(np.cross(q['V'][1] - q['V'][0], q['V'][2] - q['V'][0])) + 1e-9) for q in L]); V = np.concatenate([q['V'] for q in L])
                print(n, k[0], hex(k[1]), 'cards', len(L), 'flat %.2f' % lie, 'size', int(np.median([np.ptp(q['V'], axis=0).max() for q in L])), 'y', int(V[:, 1].min()), int(V[:, 1].max()), 'pictures', len({q['uvb'] for q in L}), 'in', len(groups(L, 260)))
    else:
        S = []
        for n in map(int, sys.argv[3:]):
            h, P, by = kinds(n)
            for k, L in sorted(by.items()):
                G = sorted(groups(L, 260), key=len, reverse=True); g = G[len(G) // 2] if len(G) > 2 else G[0]
                c = np.concatenate([q['V'] for q in g]); lo, hi = c.min(0) - 60, c.max(0) + 60; near = [q for q in P if (q['V'][:, [0, 2]] > lo[[0, 2]]).all() and (q['V'][:, [0, 2]] < hi[[0, 2]]).all() and np.ptp(q['V'][:, 1]) > 30]
                im = view(list({q['i']: q for q in g + near}.values())); d = ImageDraw.Draw(im); s = np.ptp(c, axis=0).astype(int); d.text((4, 4), f'{n}: {k[0]} {k[1]:x}  x{len(G)}', fill=(255, 255, 0)); d.text((4, 284), f'{len(g)} cards {s[0]}x{s[1]}x{s[2]}', fill=(255, 255, 255)); S.append(im)
        W = 8; T = Image.new('RGB', (W * 300, (len(S) + W - 1) // W * 300)); [T.paste(im, (i % W * 300, i // W * 300)) for i, im in enumerate(S)]; T.save(sys.argv[2]); print(len(S), T.size)
