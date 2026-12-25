"""farmplan.py <out.png>: the finished farm from above (build/fm20 and build/fm0 with map_top.npz from mapmodel.py), with the places where trees can stand"""
import sys, numpy as np
from PIL import Image, ImageDraw, ImageFont
from scipy import ndimage as nd
q = np.load('build/fm20/map_top.npz'); y, lo, hi, s = q['y'], q['lo'], q['hi'], float(q['s'])
top = np.array(Image.open('build/fm20/map_top.png').convert('RGB')); H, W = y.shape
wx = lo[0] + np.arange(W) / s; wz = hi[2] - np.arange(H) / s; X, Z = np.meshgrid(wx, wz)
none = y > 1e8; tree = np.hypot(X + 6800, Z + 780) < 620
box = lambda x0, x1, z0, z1: (X > x0) & (X < x1) & (Z > z0) & (Z < z1)
# name, box (world), colour of the frame; the ones that come with an upgrade are orange
B = [('House', (-7991, -4794, 2010, 5230), 1), ('Greenhouse', (-7991, -6815, 412, 1588), 1), ('Shipping box', (-5230, -4500, 830, 1690), 0), ('Steps', (-7587, -6990, -2660, -1660), 0),
     ('Pond', (-7300, -5560, -5000, -2830), 0), ('Chicken coop', (-8009, -5988, -7700, -5170), 1), ('Shed', (-7110, -6000, -9640, -8770), 0), ('Bridge', (-5198, -4408, -11200, -9600), 0),
     ('Silo', (-2424, -1240, 4454, 5650), 1), ('Dog house', (-2080, -1520, 3370, 3830), 0), ('Barn', (-1230, 2060, 3080, 5650), 1), ('Silo', (2060, 3250, 4391, 5600), 0), ('Fodder hut', (2060, 3190, 3020, 4330), 0), ('Stable', (3920, 5270, 3480, 5330), 0)]
built = np.zeros_like(none)
for n, b, u in B: built |= box(*b)
r, g, b = [top[..., i].astype(int) for i in range(3)]
soil = nd.binary_opening((r > g) & (r > 120), iterations=2); lab, n = nd.label(soil); size = nd.sum(soil, lab, range(1, n + 1)); field = nd.binary_fill_holes(lab == 1 + int(np.argmax(size)))
river = Z < -9750; far = lambda m: nd.distance_transform_edt(~m) / s
doors = [(-4950, 3100), (-6900, 100), (-6000, -6900), (1100, 3000), (4600, 3300), (2650, 2900), (-1800, 3200), (-5000, 1100)]
keep = np.zeros_like(none)
for x, z in doors: keep |= np.hypot(X - x, Z - z) < 520
way = [(-3850, 7900), (-3850, 2300), (-4500, 0), (-4800, -4500), (-4800, -9900)]           # from the village road past the house to the bridge
im = Image.new('L', (W, H)); P = lambda x, z: ((x - lo[0]) * s, (hi[2] - z) * s)
ImageDraw.Draw(im).line([P(*p) for p in way], fill=255, width=int(1100 * s), joint='curve'); ImageDraw.Draw(im).line([P(-3850, 2350), P(5400, 2350)], fill=255, width=int(700 * s)); keep |= np.array(im) > 0
bad = (far(built) < 520) | (far(field) < 330) | river | (far(river) < 350) | keep | (np.hypot(X + 6800, Z + 780) < 1050) | (none & ~built)
edge = (X < lo[0] + 500) | (X > hi[0] - 500) | (Z > hi[2] - 450)
inside = (X > -7950) & (X < 13650) & (Z < 5500)
ok_in, ok_out = ~bad & inside, ~bad & ~edge & ((X < -8750) | (X > 14350) | (Z > 6300))
def area(m):       # without slivers and specks too small for a tree
    m = nd.binary_opening(m, iterations=5); l, n = nd.label(m); z = nd.sum(m, l, range(1, n + 1)); return np.isin(l, 1 + np.flatnonzero(z > 700))
ok_in, ok_out = area(ok_in), area(ok_out)
# roofs without a back side: fill them
top[none & (built | box(-2500, 2300, 2900, 6500))] = (92, 74, 60)
f = top.astype(float); f *= 0.80
def tint(m, c, a): f[m] = f[m] * (1 - a) + np.array(c) * a
tint(ok_in, (60, 255, 60), .42); tint(ok_out, (70, 170, 255), .42)
hat = ((np.indices((H, W)).sum(0)) // 5) % 2 == 0
tint(~(ok_in | ok_out) & ~built & ~none & ~field & hat, (230, 40, 40), .45)
# the picture: left part large, the rest is only field
K = 2; cut = int(P(6900, 0)[0]); img = Image.fromarray(np.clip(f, 0, 255).astype('u1'))
def draw(img, x0, x1, y0, y1, K, step, names):
    a = img.crop((x0, y0, x1, y1)).resize(((x1 - x0) * K, (y1 - y0) * K), Image.LANCZOS); d = ImageDraw.Draw(a)
    ft = lambda n: ImageFont.truetype('C:/Windows/Fonts/segoeuib.ttf', n)
    Q = lambda x, z: ((P(x, z)[0] - x0) * K, (P(x, z)[1] - y0) * K)
    for i, xx in enumerate(range(-11000, 16500, step)):
        X0 = Q(xx, 0)[0]; d.line([(X0, 0), (X0, a.height)], fill=(255, 255, 255, 60), width=1)
        if names and 0 < X0 < a.width: d.text((X0 + step * s * K / 2, 4), chr(65 + i) if i < 26 else 'A' + chr(65 + i - 26), font=ft(22), fill='white', anchor='ma', stroke_width=3, stroke_fill='black')
    for i, zz in enumerate(range(8000, -13000, -step)):
        Y0 = Q(0, zz)[1]; d.line([(0, Y0), (a.width, Y0)], fill=(255, 255, 255, 60), width=1)
        if names and 0 <= Y0 < a.height: d.text((6, Y0 + step * s * K / 2), str(i + 1), font=ft(22), fill='white', anchor='lm', stroke_width=3, stroke_fill='black')
    if names:
        for n, b, u in B:
            p0, p1 = Q(b[0], b[3]), Q(b[1], b[2]); d.rectangle([p0, p1], outline=(255, 160, 0) if u else (255, 255, 255), width=4)
            c = ((p0[0] + p1[0]) / 2, (p0[1] + p1[1]) / 2); d.text(c, n, font=ft(20 if len(n) * 11 > p1[0] - p0[0] else 26), fill='white', anchor='mm', stroke_width=3, stroke_fill='black')
        c = Q(-6800, -780); d.ellipse([c[0] - 50, c[1] - 50, c[0] + 50, c[1] + 50], outline=(255, 255, 0), width=4); d.text(c, 'Our tree', font=ft(20), fill=(255, 255, 0), anchor='mm', stroke_width=3, stroke_fill='black')
        for t, x, z in (('FIELD (crops)', 1000, -3500), ('River', 1500, -10900), ('To village', -3850, 7300), ('To mountain', -3000, -10900)): d.text(Q(x, z), t, font=ft(28), fill='white', anchor='mm', stroke_width=3, stroke_fill='black')
    return a
y1 = int(P(0, -11400)[1]); big = draw(img, 0, W, 0, y1, K, 1000, True)
lg = Image.new('RGB', (big.width, 74), (25, 25, 28)); d = ImageDraw.Draw(lg); ft = ImageFont.truetype('C:/Windows/Fonts/segoeuib.ttf', 30); x = 20
for c, t in (((70, 210, 70), 'trees can go here (inside the farm)'), ((80, 160, 235), 'trees can go here (outside the fence)'), ((215, 60, 60), 'keep free'), ((255, 160, 0), 'building that grows or appears later')):
    d.rectangle([x, 20, x + 36, 54], fill=c); d.text((x + 48, 37), t, font=ft, fill='white', anchor='lm'); x += 90 + int(d.textlength(t, font=ft))
out = Image.new('RGB', (big.width, big.height + 74)); out.paste(big, (0, 0)); out.paste(lg, (0, big.height)); out.save(sys.argv[1]); print(out.size, 'field', int(wx[field.any(0)][0]), int(wx[field.any(0)][-1]), int(wz[field.any(1)][-1]), int(wz[field.any(1)][0]))
Image.fromarray(np.dstack([ok_in * 255, ok_out * 255, built * 255]).astype('u1')).save('build/treeplaces.png')
