# Every map of the game, straight from the disc: allmaps.py list | draw <folder> [numbers...]
# A section: 0x2000 bytes of data (place, zones, models), the area's TMD with its centres; then the textures.
import sys, os, re, struct
import numpy as np
from PIL import Image
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import mapmodel as mm
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
T = [int(x, 16) for x in re.findall(r'0x[0-9A-Fa-f]{8}', open(os.path.join(ROOT, 'reference/backtonature-decompiled/include/overlays/shared/farm_section_table.h')).read())]
D = np.memmap(os.path.join(ROOT, 'game/afile/00_gf.bin'), np.uint8, 'r')
def rows(n): return T[n * 4:n * 4 + 5]
def pack(b, vram):
    if b[0] != 0x0D: return 0
    n, p = struct.unpack_from('<H', b, 2)[0], 4
    for _ in range(n):
        sf, x, y, w, h = struct.unpack_from('<IHHHH', b, p); size, fl = sf & 0xFFFFFF, sf >> 24; s = p + 12; need = w * h * 2
        if fl & 12 == 4: o = b[s:s + need]
        else:
            o = bytearray(); e = s + size
            while len(o) < need and s < e:
                r = b[s]; s += 1
                if r > 127: r = 256 - r; o += b[s:s + r]; s += r
                else: o += bytes([b[s]]) * r; s += 1
            o = bytes(o[:need]).ljust(need, b'\0')
        a = np.frombuffer(bytes(o), np.uint8)
        if fl & 8 and fl & 12 != 4: a = a.reshape(w, 2, h).transpose(2, 0, 1).reshape(h, w * 2)
        a = a.reshape(h, w * 2).copy().view('<u2'); vram[y:y + h, x:x + w] = a[:max(0, 512 - y), :max(0, 1024 - x)]
        p += (size + 3) // 4 * 4 + 12
    return n
def load(n):
    """fills mapmodel's ram and vram; gives header, polygons"""
    r = rows(n); sec = bytes(D[r[0]:r[1]]); ram = bytearray(0x200000); base = 0x10000; ram[base:base + len(sec)] = sec
    vram = np.zeros((512, 1024), '<u2'); npic = pack(bytes(D[r[1]:r[2]]), vram)
    tmd = 0x80000000 + base + 0x2000; nobj = struct.unpack_from('<I', sec, 0x2008)[0]
    struct.pack_into('<II', ram, 0x100, tmd, tmd + nobj * 28 + 12)
    mm.ram, mm.vram, mm.pages = bytes(ram), vram, {}
    g = globals(); mm.W = lambda a: struct.unpack_from('<I', mm.ram, a & 0x1FFFFF)[0]; mm.S = lambda a: struct.unpack_from('<h', mm.ram, a & 0x1FFFFF)[0]; mm.H = lambda a: struct.unpack_from('<H', mm.ram, a & 0x1FFFFF)[0]
    v, loc, scene, flags, rset, rid, sid = struct.unpack_from('<hhiHhhh', sec, 0)
    return dict(n=n, value=v, place=loc, scene=scene, flags=flags, sec=sec, pics=npic), mm.load(0x80000100)
def top(polys, N=900, only=None):
    P = np.array([v for q in polys for v in q['v']], float); lo, hi = P.min(0), P.max(0); s = (N - 1) / max(hi[0] - lo[0], hi[2] - lo[2], 1)
    img = np.zeros((N, N, 3), np.uint8); zb = np.full((N, N), 1e9); ids = np.full((N, N), -1, np.int32)
    for k, q in enumerate(polys):
        if only and not only(q): continue
        for tri in ([0, 1, 2], [2, 1, 3])[:len(q['v']) - 2]:
            v = np.array([q['v'][i] for i in tri], float); x = (v[:, 0] - lo[0]) * s; y = (hi[2] - v[:, 2]) * s
            a = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0])
            if abs(a) < 1e-6: continue
            Y, X = np.mgrid[max(0, int(y.min())):min(int(y.max()) + 2, N), max(0, int(x.min())):min(int(x.max()) + 2, N)]
            l1 = ((X - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (Y - y[0])) / a; l2 = ((x[1] - x[0]) * (Y - y[0]) - (X - x[0]) * (y[1] - y[0])) / a; l0 = 1 - l1 - l2
            z = l0 * v[0, 1] + l1 * v[1, 1] + l2 * v[2, 1]; m = (l0 >= -1e-6) & (l1 >= -1e-6) & (l2 >= -1e-6) & (z < zb[Y, X])
            c = np.array([q['c'][i] for i in tri], float); col = l0[..., None] * c[0] + l1[..., None] * c[1] + l2[..., None] * c[2]
            if 'uv' in q:
                uv = np.array([q['uv'][i] for i in tri], float); U = np.clip(l0 * uv[0, 0] + l1 * uv[1, 0] + l2 * uv[2, 0], 0, 255).astype(int); V = np.clip(l0 * uv[0, 1] + l1 * uv[1, 1] + l2 * uv[2, 1], 0, 255).astype(int)
                t = mm.page(q['tpage'], q['clut'])[V, U]; m &= t[..., 3] > 0; col = t[..., :3] * col / 128
            img[Y[m], X[m]] = np.clip(col[m], 0, 255); zb[Y[m], X[m]] = z[m]; ids[Y[m], X[m]] = k
    return img, zb, ids, lo, hi, s
if __name__ == '__main__':
    N = len(T) // 4
    if sys.argv[1] == 'list':
        for n in map(int, sys.argv[2:] or range(N)):
            try:
                h, (nobj, polys, odd, clip) = load(n); P = np.array([v for q in polys for v in q['v']])
                semi = sum(1 for q in polys if q['mode'] & 2); print(n, 'place %d.%d scene %d flags %04x objects %d polygons %d see-through %d x %d..%d y %d..%d z %d..%d' % (h['value'], h['place'], h['scene'], h['flags'], nobj, len(polys), semi, *sum(([P[:, i].min(), P[:, i].max()] for i in range(3)), [])), odd or '')
            except Exception as e: print(n, 'no map:', repr(e)[:80])
    else:
        out = sys.argv[2]; os.makedirs(out, exist_ok=True)
        for n in map(int, sys.argv[3:] or range(N)):
            try: h, (nobj, polys, odd, clip) = load(n); Image.fromarray(top(polys)[0]).save(f'{out}/m{n:03d}.png')
            except Exception as e: print(n, repr(e)[:80])
