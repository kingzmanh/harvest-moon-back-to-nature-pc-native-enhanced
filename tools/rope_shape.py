# rope_shape.py <check.png>: the rope that lies on the beach, traced from the game's 64 x 64 picture of it, laid turn over turn
# -> src/port/rope_shape.h: the middle of the rope, point by point (x to the right, z up the picture, height), in units of the game
import sys, numpy as np
R = 10.0                                    # half as thick as the rope is
U = 800 / 64                                # a dot of the picture on the ground
turns = [
 # the long loops from the upper left to the lower right, the outer ones first
 [(5.5,12),(12,8.2),(22,7.8),(28,14),(33,21),(41,26.5),(49,32),(56,39),(58,47.5),(52.5,51.5),(44,49.5),(37,45),(32,38.5),(25,31.5),(14,27.5),(8.5,20)],
 [(8.5,12.6),(15,11.2),(23,13.2),(30.5,20.5),(42,29),(51,35),(55.3,42),(53.5,48.6),(46,47.6),(38,41.5),(31,34),(21,28.2),(12,22.8)],
 [(10.5,14.5),(18,13.4),(26,18.5),(37,28.5),(47.5,35.5),(52,42),(50,46),(43,44.5),(35,37.5),(27,30),(17,22)],
 # over them the short ones from the lower left to the upper right
 [(17,17.5),(24,20),(31,26),(33.6,22),(41,15.6),(49.5,15.4),(53,22),(51,29.5),(43,33.4),(34,37.6),(27,41.6),(18,43),(9.6,41),(7,35),(11,29.4),(20,27.4)],
 [(28,25.6),(35.5,21.6),(43,17.8),(49,19),(49.6,25),(43,30),(34,35.4),(25,39.2),(15.5,39.8),(11,35.6),(14.5,31.6),(23,30.4)],
 [(31,27.4),(38,23.4),(44.5,21),(46.5,24.4),(40,28.6),(31,33.6),(22,36.6),(15,36.8)],
 # and the end, that lies loose
 [(17.5,33.8),(27,33),(37,30.5),(47,29.8),(55,32.6),(59.4,38.5),(59.2,46)],
]
P = np.array([q for t in turns for q in t], float)
def smooth(P, step=0.5):                    # through all points, evenly
    Q = np.vstack([2 * P[0] - P[1], P, 2 * P[-1] - P[-2]]); o = []
    for i in range(1, len(Q) - 2):
        a, b, c, d = Q[i-1:i+3]
        k = [0]; 
        for u, v in ((a, b), (b, c), (c, d)): k.append(k[-1] + max(np.linalg.norm(v - u), 1e-3) ** 0.5)
        for t in np.linspace(k[1], k[2], 40, endpoint=False):
            A1 = (k[1]-t)/(k[1]-k[0])*a + (t-k[0])/(k[1]-k[0])*b; A2 = (k[2]-t)/(k[2]-k[1])*b + (t-k[1])/(k[2]-k[1])*c; A3 = (k[3]-t)/(k[3]-k[2])*c + (t-k[2])/(k[3]-k[2])*d
            B1 = (k[2]-t)/(k[2]-k[0])*A1 + (t-k[0])/(k[2]-k[0])*A2; B2 = (k[3]-t)/(k[3]-k[1])*A2 + (t-k[1])/(k[3]-k[1])*A3
            o.append((k[2]-t)/(k[2]-k[1])*B1 + (t-k[1])/(k[2]-k[1])*B2)
    o = np.array(o + [P[-1]]); l = np.r_[0, np.cumsum(np.linalg.norm(np.diff(o, axis=0), axis=1))]; n = int(l[-1] / step)
    s = np.linspace(0, l[-1], n + 1); return np.c_[np.interp(s, l, o[:, 0]), np.interp(s, l, o[:, 1])]
C = smooth(P, 0.55) * U; C[:, 0] -= 400; C[:, 1] = 400 - C[:, 1]
rng = np.random.default_rng(4); n = len(C)
def drift(size, every):                     # a rope never lies quite even
    k = rng.normal(0, 1, n // every + 4); x = np.arange(n) / every; i = x.astype(int); f = x - i; f = f * f * (3 - 2 * f); return size * (k[i] * (1 - f) + k[i + 1] * f)
C[:, 0] += drift(3.5, 9); C[:, 1] += drift(3.5, 9)
# how high: what comes later lies over what is there already, and the rope bends only slowly
G = 2.0; N = 480; top = np.zeros((N, N)); y = np.zeros(n); g = np.arange(N) * G - N * G / 2; X, Z = np.meshgrid(g, g); back = 12
def stamp(i):
    a, b = int((C[i, 0] + N * G / 2) / G), int((C[i, 1] + N * G / 2) / G); w = int(R / G) + 1; s = np.s_[b - w:b + w + 1, a - w:a + w + 1]; d = R * R - (X[s] - C[i, 0]) ** 2 - (Z[s] - C[i, 1]) ** 2
    top[s] = np.maximum(top[s], np.where(d > 0, y[i] + np.sqrt(np.maximum(d, 0)), 0))
for i in range(n):
    a, b = int((C[i, 0] + N * G / 2) / G), int((C[i, 1] + N * G / 2) / G); w = int(R * 0.75 / G); under = top[b - w:b + w + 1, a - w:a + w + 1].max()
    y[i] = max(R * 0.8, under + R * 0.80); 
    if i:
        fall = 0.16 * np.linalg.norm(C[i] - C[i - 1]); y[i] = max(y[i], y[i - 1] - fall)
        j = i
        while j and y[j - 1] < y[j] - 0.20 * np.linalg.norm(C[j] - C[j - 1]) : y[j - 1] = y[j] - 0.20 * np.linalg.norm(C[j] - C[j - 1]); j -= 1
    if i >= back: stamp(i - back)
k = np.hanning(9); k /= k.sum(); y = np.convolve(np.pad(y, 4, 'edge'), k, 'valid')
print(n, 'points, length', round(np.linalg.norm(np.diff(C, axis=0), axis=1).sum()), 'highest', round(y.max() + R), 'reaches', C.min(0).round(), C.max(0).round())
with open('src/port/rope_shape.h', 'w', newline='\n') as f:
    f.write('/* made by tools/rope_shape.py: the middle of the rope on the beach; x, height, z, in tenths of a unit */\n#define ROPE_THICK %.1ff\nstatic const short rope_at[%d][3] = {\n' % (R, n))
    for i in range(0, n, 8): f.write('    ' + ' '.join('{%d,%d,%d},' % (round(C[j, 0] * 10), round(y[j] * 10), round(C[j, 1] * 10)) for j in range(i, min(n, i + 8))) + '\n')
    f.write('};\n')
if len(sys.argv) > 1:
    import cv2
    old = cv2.imread('build/beach/rope.png'); old = cv2.resize(old, (960, 960), interpolation=cv2.INTER_NEAREST); new = np.full((960, 960, 3), (118, 150, 165), np.uint8)
    for i in np.argsort(y):
        if i + 1 < n:
            q = [tuple(int(v) for v in ((C[j, 0] + 400) * 1.2, (400 - C[j, 1]) * 1.2)) for j in (i, i + 1)]
            for th, col in ((28, (55, 80, 95)), (22, (95, 150, 185)), (10, (120, 185, 220))): cv2.line(new, q[0], q[1], col, th)
    mix = old.copy()
    for i in range(n - 1): cv2.line(mix, *[tuple(int(v) for v in ((C[j, 0] + 400) * 1.2, (400 - C[j, 1]) * 1.2)) for j in (i, i + 1)], (255, 60, 200), 2)
    cv2.imwrite(sys.argv[1], cv2.resize(np.hstack([old, new, mix]), None, fx=.6, fy=.6, interpolation=cv2.INTER_AREA))
