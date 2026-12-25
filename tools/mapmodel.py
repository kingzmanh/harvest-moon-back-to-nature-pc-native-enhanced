# Reads the area model (a TMD with a list of object centres behind it) and its
# textures out of a memory dump (HMBTN_RAM=n writes ram.bin and vram.bin).
# usage: mapmodel.py <folder with ram.bin, vram.bin> [out.obj]   -> map_top.png, a picture from above, and numbers
import sys, struct, os
import numpy as np
from PIL import Image
FARM_MODEL = 0x80128818
d = sys.argv[1] if len(sys.argv) > 1 else '.'
if os.path.exists(os.path.join(d, 'ram.bin')):         # (allmaps.py puts its own memory in)
    ram = open(os.path.join(d, 'ram.bin'), 'rb').read()
    vram = np.frombuffer(open(os.path.join(d, 'vram.bin'), 'rb').read(), '<u2').reshape(512, 1024)
W = lambda a: struct.unpack_from('<I', ram, a & 0x1FFFFF)[0]
S = lambda a: struct.unpack_from('<h', ram, a & 0x1FFFFF)[0]
H = lambda a: struct.unpack_from('<H', ram, a & 0x1FFFFF)[0]
# kind: (corners, textured, gouraud, texture offset, colour offset, vertex offset, size)
FMT = {0x20: (3, 0, 0, 0, 4, 8, 16), 0x30: (3, 0, 1, 0, 4, 16, 24), 0x24: (3, 1, 0, 4, 16, 20, 28), 0x34: (3, 1, 1, 4, 16, 28, 36),
       0x28: (4, 0, 0, 0, 4, 8, 16), 0x38: (4, 0, 1, 0, 4, 20, 28), 0x2C: (4, 1, 0, 4, 20, 24, 32), 0x3C: (4, 1, 1, 4, 20, 36, 44)}

def load(model=FARM_MODEL):
    tmd, cen = W(model), W(model + 4)
    n = W(tmd + 8); base = tmd + 12; polys = []; odd = {}
    for o in range(n):
        vt, nv, nt, nn, pt, np_, sc = struct.unpack_from('<7I', ram, (base + 28 * o) & 0x1FFFFF)
        V = [(S(base + vt + 8 * i), S(base + vt + 8 * i + 2), S(base + vt + 8 * i + 4)) for i in range(nv)]
        p = base + pt
        for _ in range(np_):
            h = W(p); k = (h >> 24) & 0xFD & ~1
            if k not in FMT: odd[hex(h)] = odd.get(hex(h), 0) + 1; break
            c, tex, g, to, co, vo, size = FMT[k]
            q = {'obj': o, 'mode': h >> 24, 'flags': h & 0xFFFF, 'v': [V[H(p + vo + 2 * i)] for i in range(c)],
                 'c': [tuple(ram[((p + co + 4 * (i if g else 0)) & 0x1FFFFF):((p + co + 4 * (i if g else 0)) & 0x1FFFFF) + 3]) for i in range(c)]}
            if tex:
                q['uv'] = [(ram[(p + to + 4 * i) & 0x1FFFFF], ram[(p + to + 4 * i + 1) & 0x1FFFFF]) for i in range(c)]
                q['clut'], q['tpage'] = H(p + to + 2), H(p + to + 6)
            polys.append(q); p += size
    return n, polys, odd, W(cen) if cen else 0

pages = {}
def page(tp, cl):
    if (tp, cl) in pages: return pages[tp, cl]
    x, y, dep = (tp & 15) * 64, (tp >> 4 & 1) * 256, tp >> 7 & 3
    v, u = np.mgrid[0:256, 0:256]
    if dep == 0: w = vram[y + v, (x + (u >> 2)) & 1023]; t = vram[cl >> 6, ((cl & 63) * 16 + (w >> ((u & 3) * 4) & 15)) & 1023]
    elif dep == 1: w = vram[y + v, (x + (u >> 1)) & 1023]; t = vram[cl >> 6, ((cl & 63) * 16 + (w >> ((u & 1) * 8) & 255)) & 1023]
    else: t = vram[y + v, (x + u) & 1023]
    r = np.zeros((256, 256, 4), np.uint8)
    for i in range(3): r[..., i] = (t >> (5 * i) & 31) * 8
    r[..., 3] = np.where(t == 0, 0, 255)
    pages[tp, cl] = r
    return r

if __name__ == '__main__':
    n, polys, odd, clip = load()
    P = np.array([v for q in polys for v in q['v']])
    lo, hi = P.min(0), P.max(0)
    print('objects', n, 'polygons', len(polys), 'clip distance', clip, 'odd', odd, 'x %d..%d y %d..%d z %d..%d' % (lo[0], hi[0], lo[1], hi[1], lo[2], hi[2]))
    kinds = {}
    for q in polys: kinds[hex(q['mode'])] = kinds.get(hex(q['mode']), 0) + 1
    print('kinds', kinds); print('texture pages', len({(q['tpage'], q['clut']) for q in polys if 'uv' in q}))
    N = 1500; s = (N - 1) / max(hi[0] - lo[0], hi[2] - lo[2]); img = np.zeros((N, N, 3), np.uint8); zb = np.full((N, N), 1e9)
    for q in polys:
        for tri in ([0, 1, 2], [2, 1, 3])[:len(q['v']) - 2]:
            v = np.array([q['v'][i] for i in tri], float); x = (v[:, 0] - lo[0]) * s; y = (hi[2] - v[:, 2]) * s
            a = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0])
            if abs(a) < 1e-6: continue
            x0, x1, y0, y1 = int(x.min()), int(x.max()) + 1, int(y.min()), int(y.max()) + 1
            Y, X = np.mgrid[y0:min(y1 + 1, N), x0:min(x1 + 1, N)]
            l1 = ((X - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (Y - y[0])) / a; l2 = ((x[1] - x[0]) * (Y - y[0]) - (X - x[0]) * (y[1] - y[0])) / a; l0 = 1 - l1 - l2
            z = l0 * v[0, 1] + l1 * v[1, 1] + l2 * v[2, 1]
            m = (l0 >= -1e-6) & (l1 >= -1e-6) & (l2 >= -1e-6) & (z < zb[Y, X])
            c = np.array([q['c'][i] for i in tri], float); col = l0[..., None] * c[0] + l1[..., None] * c[1] + l2[..., None] * c[2]
            if 'uv' in q:
                uv = np.array([q['uv'][i] for i in tri], float); U = np.clip(l0 * uv[0, 0] + l1 * uv[1, 0] + l2 * uv[2, 0], 0, 255).astype(int); T = np.clip(l0 * uv[0, 1] + l1 * uv[1, 1] + l2 * uv[2, 1], 0, 255).astype(int)
                t = page(q['tpage'], q['clut'])[T, U]; m &= t[..., 3] > 0; col = t[..., :3] * col / 128
            img[Y[m], X[m]] = np.clip(col[m], 0, 255); zb[Y[m], X[m]] = z[m]
    np.savez(os.path.join(d, 'map_top.npz'), y=zb, lo=lo, hi=hi, s=s)       # height of each dot; x = lo + px / s, z = hi - py / s
    Image.fromarray(img).save(os.path.join(d, 'map_top.png'))
