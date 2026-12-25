# Which objects of an area's model are made of cut-out pictures (leaves)? usage: treefind.py <folder with ram.bin, vram.bin>
import sys, struct, os
import numpy as np
from PIL import Image
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import mapmodel as mm
n, polys, odd, clip = mm.load()
place = (mm.H(0x8009F78C), mm.H(0x8009F78E))
print('place', place, 'objects', n, 'polygons', len(polys))
obj = {}
for q in polys: obj.setdefault(q['obj'], []).append(q)
def holes(q):
    u = [a for a, b in q['uv']]; v = [b for a, b in q['uv']]
    t = mm.page(q['tpage'], q['clut'])[min(v):max(v) + 1, min(u):max(u) + 1]
    return (t[..., 3] == 0).mean(), t[t[..., 3] > 0][:, :3].mean(0) if (t[..., 3] > 0).any() else np.zeros(3)
shape = {}
for o, qs in obj.items():
    P = np.array([v for q in qs for v in q['v']]); lo, hi = P.min(0), P.max(0)
    cut = [(q,) + holes(q) for q in qs if 'uv' in q]
    c = [x for x in cut if x[1] > .1]
    if not c or hi[1] - lo[1] < 150: continue
    col = np.mean([x[2] * np.mean(x[0]['c'], 0) / 128 for x in c], 0)
    print('obj %3d polys %3d cut %3d  centre %6d %6d  y %6d..%6d  size %5d %5d %5d  colour %3d %3d %3d  pages %s' % (o, len(qs), len(c), (lo[0] + hi[0]) / 2, (lo[2] + hi[2]) / 2, lo[1], hi[1], *(hi - lo), *col,
          sorted({(hex(x[0]['tpage']), hex(x[0]['clut']), min(a for a, b in x[0]['uv']) // 64 * 64) for x in c})))
pg = sorted({(q['tpage'], q['clut']) for o, qs in obj.items() for q in qs if 'uv' in q and holes(q)[0] > .1})
s = Image.new('RGB', (6 * 262, (len(pg) + 5) // 6 * 262), (255, 0, 255))
for i, k in enumerate(pg): im = Image.fromarray(mm.page(*k)); s.paste(im, (i % 6 * 262, i // 6 * 262), im)
print('cut-out pages', [(i, hex(a), hex(b)) for i, (a, b) in enumerate(pg)]); s.save(os.path.join(sys.argv[1], 'leaves.png'))
