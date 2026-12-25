# Where the windows are that light up at night: python tools/night_lights.py > src/port/night_spots.h
# Looks through every outdoor map of the game's disc for the faces that show a window (by the piece of picture on them).
import sys, os; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); sys.argv = ['x', 'nothing']
import numpy as np, hashlib, allmaps as A, mapmodel as mm
def tile(q):
    uv = np.array(q['uv']); a, b = uv.min(0), uv.max(0); return a, b, mm.page(q['tpage'], q['clut'])[a[1]:b[1] + 1, a[0]:b[0] + 1]
# kind: (a map, its place on the picture, corner of the window on the picture)
SEED = {'SHUTTER': [(40, (80, 88, 110, 118)), (36, (80, 160, 110, 190)), (44, (64, 160, 95, 191)), (32, (32, 216, 62, 246)), (48, (96, 40, 126, 70))],
        'DORMER': [(36, (0, 231, 31, 247)), (36, (0, 232, 31, 247))], 'GABLE': [(40, (96, 166, 126, 184))], 'BROWN': [(28, (64, 188, 103, 215)), (20, (88, 208, 127, 235))],
        'BARN': [(20, (80, 152, 102, 175)), (20, (80, 152, 89, 175)), (20, (89, 152, 100, 175))], 'WHITE': [(20, (104, 152, 126, 174)), (20, (104, 152, 123, 174))], 'STALL': [(28, (32, 208, 47, 223))],
        'LATTICE': [(24, (41, 18, 83, 93)), (24, (38, 17, 76, 93))], 'STAINED': [(44, (74, 161, 96, 238)), (44, (95, 161, 118, 238))], 'CABIN': [(76, (80, 64, 125, 101))]}
names = list(SEED); where = {}; found = {}
for k in names:
    for m, box in SEED[k]:
        h, (n, P, o, c) = A.load(m); hit = 0
        for q in P:
            if 'uv' not in q: continue
            a, b, t = tile(q)
            if (*a, *b) != box: continue
            V = np.array(q['v'], float); f = np.cross(V[1] - V[0], V[2] - V[0]); f /= max(np.linalg.norm(f), 1e-9)
            if abs(f[1]) > 0.3 or np.ptp(V[:, 1]) < 100: continue
            hit += 1; key = tuple(sorted(map(tuple, q['v']))); where.setdefault(m // 4 * 4 if m >= 24 else 'farm', {})[key] = (k, box[:2])
        print('//', k, m, box, hit, file=sys.stderr)
rows = []
for m in list(range(80)) + list(range(222, 230)):
    try: h, (n, P, o, c) = A.load(m)
    except Exception as e: print('// no map', m, file=sys.stderr); continue
    W = where.get(m // 4 * 4 if 24 <= m < 80 else 'farm' if m < 24 else None, {}); cnt = {}
    if m >= 222: W = {k: v for d in where.values() for k, v in d.items() if d is not where['farm']} if h['place'] != 1 else where['farm']
    if m < 24:          # the farm's houses grow: the same pictures at other places
        W = {}; look = {}
        for k in ('BROWN', 'BARN', 'WHITE'):
            for sm, box in SEED[k]:
                if sm == 20: look[box] = (k, box[:2])
    for q in P:
        if 'uv' not in q: continue
        key = tuple(sorted(map(tuple, q['v']))); hit = W.get(key)
        if m < 24:
            a, b, t = tile(q); hit = look.get((*a, *b)); V = np.array(q['v'], float); f = np.cross(V[1] - V[0], V[2] - V[0]); f /= max(np.linalg.norm(f), 1e-9)
            if hit and (abs(f[1]) > 0.3 or np.ptp(V[:, 1]) < 100): hit = None
        if not hit: continue
        cnt[hit[0]] = cnt.get(hit[0], 0) + 1; rows.append((m, hit[0], hit[1], q))
    if cnt or m % 4 == 0: print('//', m, 'place', h['place'], cnt, file=sys.stderr)

last = {}
for m in range(3, 24, 4):           # in winter the farm's windows are painted anew, but at the same places
    P = {tuple(sorted(map(tuple, q['v']))) for q in A.load(m)[1][1] if 'uv' in q}; old = [r for r in rows if r[0] == m - 1]; same = [r for r in old if tuple(sorted(map(tuple, r[3]['v']))) in P]
    print('// winter', m, len(old), len(same), file=sys.stderr); rows += [(m, *r[1:]) for r in same]
# faces to windows: from a place on the wall to a dot of its picture
VIEW = np.array([-0.634, 0.448, 0.634]); out = {}
for m, k, box, q in rows:
    V = np.array(q['v'], float); uv = np.array(q['uv'], float); mid = V.mean(0); n = np.cross(V[1] - V[0], V[2] - V[0]); n /= np.linalg.norm(n); n = -n if n @ VIEW > 0 else n
    if n @ VIEW > -0.05: continue
    side = np.cross([0, 1.0, 0], n); side /= np.linalg.norm(side); down = np.cross(n, side); down = -down if down[1] < 0 else down
    L = out.setdefault(m, []); w = next((w for w in L if w['k'] == k and abs((V[0] - w['o']) @ w['n']) < 4 and n @ w['n'] > 0.99 and np.abs(mid - w['o']).max() < 260), None)
    if not w: w = dict(k=k, n=n, side=side, down=down, o=V[0], pts=[], uv=[], box=box); L.append(w)
    w['pts'] += V.tolist(); w['uv'] += uv.tolist()
ORG = {'BARN': (80, 152), 'WHITE': (104, 152), 'STAINED': (74, 161), 'DORMER': (0, 231), 'LATTICE': (0, 0)}
print('/* made by tools/night_lights.py: the windows that light up at night. a, b: from a place in the map to a dot of the window\'s picture; n: which way it looks, and how far out its wall stands */')
print('enum { ' + ', '.join('W_' + k for k in names) + ' };\ntypedef struct { short map; unsigned char kind; float n[4], a[4], b[4]; } window_t;\nstatic const window_t windows[] = {')
tot = 0
for m in sorted(out):
    for w in out[m]:
        P = np.array(w['pts']); T = np.array(w['uv']); org = ORG.get(w['k'], w['box']); M = np.c_[(P - w['o']) @ w['side'], (P - w['o']) @ w['down'], np.ones(len(P))]; r = []
        for i in (0, 1):
            c, res, rk, _ = np.linalg.lstsq(M, T[:, i], rcond=None); err = np.abs(M @ c - T[:, i]).max(); g = c[0] * w['side'] + c[1] * w['down']; r.append((*g, c[2] - g @ w['o'] - org[i]))
            if err > 1.6: print('// bent', m, w['k'], err, file=sys.stderr)
        f = lambda v: ', '.join('%.6gf' % x if '.' in '%.6g' % x or 'e' in '%.6g' % x else '%.6g.0f' % x for x in np.where(np.abs(np.array(v)) < 1e-6, 0, v) + 0.0)
        print('    { %d, W_%s, { %s }, { %s }, { %s } },' % (m, w['k'], f([*w['n'], w['n'] @ w['o']]), f(r[0]), f(r[1]))); tot += 1
print('};'); print('//', tot, 'windows', file=sys.stderr)
