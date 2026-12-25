"""The program's icon, drawn here: a white turnip with its leaves. No picture of the game in it.
usage: python tools/make_icon.py src/port/hmbtn.ico [preview.png]
"""
import sys
import numpy as np
from PIL import Image, ImageDraw, ImageFilter

N = 1024
yy, xx = np.mgrid[0:N, 0:N].astype(float) / N


def leaf(a, b, width, col, rim):
    """a leaf from a to b, lighter on one half, with its rib"""
    a, b = np.array(a), np.array(b); d = b - a; L = np.hypot(*d); d = d / L; q = np.array([-d[1], d[0]])
    u = ((xx - a[0]) * d[0] + (yy - a[1]) * d[1]) / L; v = (xx - a[0]) * q[0] + (yy - a[1]) * q[1]
    w = width * np.sin(np.clip(u, 0, 1) ** 0.75 * np.pi) ** 0.8 * (1 + 0.07 * np.sin(u * 26)); w[(u < 0) | (u > 1)] = 0
    c = np.array(col, float)[None, None] * (1 + 0.22 * np.clip(v / width, -1, 1))[..., None] * (0.86 + 0.28 * u)[..., None]
    c[np.abs(v) < 0.006 * (1.4 - u)] = np.array(col) * 1.35
    put((np.abs(v) < w + 0.014) & (u > -0.02) & (u < 1.03), np.broadcast_to(np.array(rim, float), c.shape)); put(np.abs(v) < w, c); put((np.abs(v) < 0.013) & (u > -0.12) & (u < 0.2), np.broadcast_to(np.array(col, float), c.shape))


pic = np.zeros((N, N, 4))


def put(m, c):
    pic[m, :3] = np.clip(c[m], 0, 255); pic[m, 3] = 255


DARK = (24, 74, 30)
leaf((.50, .42), (.17, .13), .085, (66, 150, 52), DARK)
leaf((.50, .42), (.83, .13), .085, (58, 140, 48), DARK)
leaf((.50, .42), (.50, .02), .100, (92, 180, 62), DARK)

# the root: a wide ball that runs out in a tail
cx, cy = .5, .625
t = np.clip((yy - .37) / .60, 0, 1); half = .355 * np.sqrt(np.clip(1 - ((yy - .60) / .245) ** 2, 0, 1))
tail = np.where(yy > .70, .30 * np.clip((.985 - yy) / .285, 0, 1) ** 1.75, 0); half = np.maximum(half, tail)
inside = np.abs(xx - cx) < half; rim = np.array(Image.fromarray((inside * 255).astype('u1')).filter(ImageFilter.GaussianBlur(14))) > 26
put(rim, np.broadcast_to(np.array([112, 84, 96.]), (N, N, 3)))
nx = np.clip((xx - cx) / np.maximum(half, 1e-4), -1, 1); ny = np.clip((yy - .60) / .25, -1, 1); nz = np.sqrt(np.clip(1 - np.clip(nx * nx + ny * ny * .8, 0, 1), 0, 1))
light = np.clip(-.45 * nx - .55 * ny + .72 * nz, 0, 1); body = np.array([252, 248, 240.])[None, None] * (.66 + .40 * light)[..., None]
top = np.clip((.55 - yy - .05 * nx * nx) / .14, 0, 1)[..., None]; body = body * (1 - top * .8) + np.array([214, 128, 176.]) * (.72 + .42 * light)[..., None] * top * .8
for y0, x0, w in ((.70, -.45, .35), (.77, .25, .30), (.64, .55, .25)):
    body[(np.abs(yy - y0 - .02 * nx) < .0045) & (np.abs(nx - x0) < w / 2)] *= .82
put(inside, body)
glow = np.exp(-(((xx - .37) / .065) ** 2 + ((yy - .53) / .045) ** 2)); pic[..., :3] += (inside * glow * 46)[..., None]

im = Image.fromarray(np.clip(pic, 0, 255).astype('u1'), 'RGBA')
im.save(sys.argv[1], sizes=[(s, s) for s in (16, 20, 24, 32, 40, 48, 64, 128, 256)])
if len(sys.argv) > 2: im.resize((256, 256), Image.LANCZOS).save(sys.argv[2])
