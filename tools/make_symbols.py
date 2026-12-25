# Names for the program's functions and data, re/symbols.tsv: image, address,
# kind (func/data), name. Addresses come from our own walk of the code; the
# names from the two public-domain decompilations in reference/ (CC0, Unlicense).
import os, re, json, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from images import *
R1 = 'reference/backtonature-decompiled/'; R2 = 'reference/hmbtn-decomp/src/overlay/'
rows = []; imgs = load_all('game'); names = {}
for l in open(R1 + 'symbols/symbol_addrs.txt'):
    m = re.match(r'(\w+) = 0x([0-9A-Fa-f]+);', l)
    if m: names[int(m[2], 16)] = m[1]
for new, old in json.load(open(R1 + 'docs/retail-symbols.json')).items():
    m = re.match(r'(func|D)_([0-9A-F]{8})$', old)
    if m: names[int(m[2], 16)] = new
for old, new in json.load(open(R1 + 'docs/identifier-renames.json')).items():
    m = re.match(r'(func|D)_([0-9A-F]{8})$', old)
    if m: names[int(m[2], 16)] = new
lo, hi = MAIN_CODE
sw = set(imgs[0].sweep())
named = set(a for a in names if lo <= a < hi)
print('main: swept %d, named %d, named but not swept %d, swept unnamed %d' % (len(sw), len(named), len(named - sw), len(sw - named)))
print('  not swept:', ' '.join('%08x:%s' % (a, names[a]) for a in sorted(named - sw))[:1500])
print('  unnamed:', ' '.join('%08x' % a for a in sorted(sw - named))[:600])
for a in sorted(sw | named): rows.append((0, a, 'func', names.get(a, '')))
for a in sorted(names):
    if not lo <= a < hi: rows.append((0, a, 'data', names[a]))

def align(im, s, fn, d):
    """names when a few functions have no counterpart (copies of inline
    functions): line both lists up by the executable's functions each one calls"""
    mainf = {n: a for a, n in names.items()}
    A = []
    for f in dict.fromkeys(x[1] for x in fn):
        t = open(d + f, encoding='utf-8').read()
        t = re.sub(r'/\*.*?\*/', lambda m: re.sub(r'[^\n]', ' ', m[0]), t, flags=re.S)
        P = []; pos = 0
        for n in [x[0] for x in fn if x[1] == f]:
            m = re.compile(r'^[^\n]*\b' + n + r'\b[^;{}]*\{|^[A-Z_0-9]+\(' + n + r'\b', re.M).search(t, pos)
            P.append(m.start() if m else pos); pos = m.end() if m else pos
        for k, p in enumerate(P):
            A.append(set(re.findall(r'\b(\w+)\s*\(', t[p:P[k + 1] if k + 1 < len(P) else len(t)])) & set(mainf))
    B = []
    for k, a in enumerate(s):
        e = s[k + 1] if k + 1 < len(s) else im.hi
        B.append(set(names[im.at(p).target] for p in range(a, e, 4) if im.at(p).op == 'jal' and im.at(p).target in names))
    n, m = len(A), len(B); W = 30; D = {(0, 0): (0, None)}
    for i in range(n + 1):
        for j in range(max(0, i - W), min(m, i + W) + 1):
            c = []
            if i and j and (i - 1, j - 1) in D:
                x, y = A[i - 1], B[j - 1]
                c.append((D[i - 1, j - 1][0] + (0 if x == y else 1 - len(x & y) / max(1, len(x | y)) * 0.8), (i - 1, j - 1)))
            if i and (i - 1, j) in D: c.append((D[i - 1, j][0] + 0.7, (i - 1, j)))
            if j and (i, j - 1) in D: c.append((D[i, j - 1][0] + 0.7, (i, j - 1)))
            if c: D[i, j] = min(c)
    out = [''] * m; i, j = n, m
    while (i, j) != (0, 0):
        p = D[i, j][1]
        if p == (i - 1, j - 1): out[j - 1] = fn[i - 1][0]
        i, j = p
    return out

def functions(path):
    t = open(path, encoding='utf-8').read()
    t = re.sub(r'/\*.*?\*/', lambda m: re.sub(r'[^\n]', ' ', m[0]), t, flags=re.S)
    t = re.sub(r'//[^\n]*', '', t)
    out = []
    for m in re.finditer(r'^([A-Z][A-Z0-9_]+)\((\w+)[,)]|^(?!#|typedef|extern)[A-Za-z_][\w \t\*]*?\b(\w+)\s*\(([^;{}]*?)\)\s*\n?\{', t, re.M): 
        if m[1]: out.append(m[2]); continue
        if ' inline ' not in ' ' + m[0].split('(')[0] and m[3] not in ('if', 'while', 'for', 'switch'): out.append(m[3])
    return out
for im in imgs[1:]:
    d = [x for x in os.listdir(R2) if x.startswith('%02d_' % im.key)][0]
    cm = open(R2 + d + '/CMakeLists.txt').read()
    src = re.search(r'SOURCES(.*?)(?:SMALL_COMMONS|GAP|COMMONS|#|\))', cm, re.S)[1].split()
    fn = [(f, s) for s in src for f in functions(R2 + d + '/' + s)]
    s = im.sweep()
    # constants before the first function can look like code: skip them
    while len(s) > len(fn) and len(s) - len(fn) < 4 and im.at(s[0]).op != 'addiu': s = s[1:]
    print('%s text %08x..%08x: swept %d functions, source has %d' % (d, im.lo, im.hi, len(s), len(fn)))
    nm = [f[0] for f in fn] if len(fn) == len(s) else align(im, s, fn, R2 + d + '/')
    for k, a in enumerate(s): rows.append((im.key, a, 'func', nm[k]))
os.makedirs('re', exist_ok=True)
open('re/symbols.tsv', 'w').write(''.join('%d\t%08x\t%s\t%s\n' % r for r in rows))
