# Static recompiler: translates the game's MIPS code into C, for the
# executable and the 13 overlays that share two load addresses.
#
# Every function becomes a C function working on the console's registers
# (cpu.r[]) and RAM: f_ADDRESS for the executable, oNN_ADDRESS for overlay NN
# (its member number in A_FILE.BIN). The port replaces a function by writing
#   HLE_FN(address, name) { ... }          in src/port (no body is generated)
#   OVL_FN(NN, address, name) { ... }      the same for an overlay
#   HOOK_FN(address, name) / OVL_HOOK(...) as above, but the original stays
#                                          callable as f_ADDRESS_orig()
#
# usage: recomp.py <game dir> <symbols.tsv> <port dir> <out dir>
import sys, os, re, glob
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from images import *

NAMES = ['zero', 'AT', 'V0', 'V1', 'A0', 'A1', 'A2', 'A3', 'T0', 'T1', 'T2', 'T3', 'T4', 'T5', 'T6', 'T7',
         'S0', 'S1', 'S2', 'S3', 'S4', 'S5', 'S6', 'S7', 'T8', 'T9', 'K0', 'K1', 'GP', 'SP', 'FP', 'RA']


def R(n): return '0' if n == 0 else NAMES[n]
def ea(i): return '%s + %d' % (R(i.rs), i.simm) if i.simm else R(i.rs)
def last_uncond(i): return i.op in ('j', 'jr') or (i.op == 'beq' and i.rs == i.rt)


BIN = {'and': '&', 'or': '|', 'xor': '^', 'sub': '-', 'subu': '-'}
LOADS = {'lb': '(u32)(s8)RD8(%s)', 'lbu': 'RD8(%s)', 'lh': '(u32)(s16)RD16(%s)', 'lhu': 'RD16(%s)', 'lw': 'RD32(%s)'}
STORES = {'sb': 'WR8(%s, %s);', 'sh': 'WR16(%s, %s);', 'sw': 'WR32(%s, %s);', 'swl': 'op_swl(%s, %s);', 'swr': 'op_swr(%s, %s);'}


def simple(i):
    """C for an instruction that does not change the flow"""
    op = i.op; rs, rt, rd = R(i.rs), R(i.rt), R(i.rd)
    def wr(dst, e): return '' if dst == '0' else '%s = %s;' % (dst, e)
    if op == 'nop': return ''
    if op == 'sll': return wr(rd, '%s << %d' % (rt, i.sa))
    if op == 'srl': return wr(rd, '%s >> %d' % (rt, i.sa))
    if op == 'sra': return wr(rd, '(u32)((s32)%s >> %d)' % (rt, i.sa))
    if op == 'sllv': return wr(rd, '%s << (%s & 31)' % (rt, rs))
    if op == 'srlv': return wr(rd, '%s >> (%s & 31)' % (rt, rs))
    if op == 'srav': return wr(rd, '(u32)((s32)%s >> (%s & 31))' % (rt, rs))
    if op == 'mfhi': return wr(rd, 'HI')
    if op == 'mflo': return wr(rd, 'LO')
    if op == 'mthi': return 'HI = %s;' % rs
    if op == 'mtlo': return 'LO = %s;' % rs
    if op in ('mult', 'multu', 'div', 'divu'): return 'op_%s(%s, %s);' % (op, rs, rt)
    if op in ('add', 'addu'): return wr(rd, rs if i.rt == 0 else rt if i.rs == 0 else '%s + %s' % (rs, rt))
    if op in BIN: return wr(rd, '%s %s %s' % (rs, BIN[op], rt))
    if op == 'nor': return wr(rd, '~(%s | %s)' % (rs, rt))
    if op == 'slt': return wr(rd, '(s32)%s < (s32)%s' % (rs, rt))
    if op == 'sltu': return wr(rd, '%s < %s' % (rs, rt))
    if op in ('addi', 'addiu'):
        return wr(rt, '0x%x' % (i.simm & 0xFFFFFFFF) if i.rs == 0 else '%s + %d' % (rs, i.simm) if i.simm else rs)
    if op == 'slti': return wr(rt, '(s32)%s < %d' % (rs, i.simm))
    if op == 'sltiu': return wr(rt, '%s < 0x%xu' % (rs, i.simm & 0xFFFFFFFF))
    if op == 'andi': return wr(rt, '%s & 0x%x' % (rs, i.imm))
    if op == 'ori': return wr(rt, '%s | 0x%x' % (rs, i.imm) if i.rs else '0x%x' % i.imm)
    if op == 'xori': return wr(rt, '%s ^ 0x%x' % (rs, i.imm))
    if op == 'lui': return wr(rt, '0x%x' % (i.imm << 16))
    if op in LOADS: return wr(rt, LOADS[op] % ea(i))
    if op in ('lwl', 'lwr'): return wr(rt, 'op_%s(%s, %s)' % (op, rt, ea(i)))
    if op in STORES: return STORES[op] % (ea(i), rt)
    if op == 'mfc0': return wr(rt, 'cop0_read(%d)' % i.rd)
    if op == 'mtc0': return 'cop0_write(%d, %s);' % (i.rd, rt)
    if op == 'rfe': return 'op_rfe();'
    if op == 'syscall': return 'op_syscall(0x%08x);' % i.addr
    if op == 'break': return 'op_break(0x%08x, %d);' % (i.addr, (i.word >> 6) & 0xFFFFF)
    if op == 'mfc2': return wr(rt, 'gte_read(%d)' % i.rd)
    if op == 'cfc2': return wr(rt, 'gte_read(%d)' % (i.rd + 32))
    if op == 'mtc2': return 'gte_write(%d, %s);' % (i.rd, rt)
    if op == 'ctc2': return 'gte_write(%d, %s);' % (i.rd + 32, rt)
    if op == 'lwc2': return 'gte_write(%d, RD32(%s));' % (i.rt, ea(i))
    if op == 'swc2' and 12 <= i.rt <= 15: return 'gte_store_xy(%s, %d);' % (ea(i), i.rt)   # a projected corner: its depth is kept
    if op == 'swc2': return 'WR32(%s, gte_read(%d));' % (ea(i), i.rt)
    if op == 'cop2': return 'gte_op(0x%07x);' % i.cop
    if op == 'ill': return 'op_illegal(0x%08x, 0x%08x);' % (i.addr, i.word)
    raise ValueError('no C for %s' % i)


def cond(i):
    rs, rt = R(i.rs), R(i.rt)
    return {'beq': '%s == %s' % (rs, rt), 'bne': '%s != %s' % (rs, rt), 'blez': '(s32)%s <= 0' % rs,
            'bgtz': '(s32)%s > 0' % rs, 'bltz': '(s32)%s < 0' % rs, 'bgez': '(s32)%s >= 0' % rs,
            'bltzal': '(s32)%s < 0' % rs, 'bgezal': '(s32)%s >= 0' % rs}[i.op]


class Gen:
    def __init__(self, im, main, names, repl):
        self.im = im; self.main = main; self.names = names
        self.repl = repl            # address -> 'hle' or 'hook'
        starts = set(im.sweep()) | set(a for a in names if im.lo <= a < im.hi)
        starts |= set(i.target for i in im.ins if i.op == 'jal' and im.lo <= i.addr < im.hi and im.lo <= i.target < im.hi)
        starts |= set(EXTRA_STARTS.get(im.key, []))
        self.starts = sorted(starts); self.sset = starts
        self.problems = []

    def fname(self, a): return 'f_%08x' % a if self.im.key == 0 else 'o%02d_%08x' % (self.im.key, a)

    def call(self, t):
        if t in self.sset: return self.fname(t) + '();'
        if self.main and t in self.main.sset: return self.main.fname(t) + '();'
        return 'call_indirect(0x%08x);' % t     # code of the other overlay

    def jump(self, a, end, i, t):
        if a <= t < end:
            return '{ POLL(); goto L_%08x; }' % t if t <= i.addr else 'goto L_%08x;' % t
        c = self.call(t)
        if c.startswith('call_indirect'): self.problems.append('jump %08x -> %08x outside every function' % (i.addr, t))
        return '{ %s return; }' % c

    def ctrl(self, a, end, i, ds, tables):
        op = i.op
        if i.is_branch:
            if op in ('bltzal', 'bgezal'):
                return '{ int c = %s; %s if (c) { RA = 0x%08x; %s } }' % (cond(i), ds, i.addr + 8, self.call(i.target))
            if last_uncond(i): return '%s %s' % (ds, self.jump(a, end, i, i.target))
            return '{ int c = %s; %s if (c) %s }' % (cond(i), ds, self.jump(a, end, i, i.target))
        if op == 'j': return '%s %s' % (ds, self.jump(a, end, i, i.target))
        if op == 'jal': return '%s RA = 0x%08x; %s' % (ds, i.addr + 8, self.call(i.target))
        if op == 'jr':
            if i.rs == 31: return '%s return;' % ds
            cases = ' '.join('case 0x%08x: goto L_%08x;' % (x, x) for x in sorted(set(tables.get(i.addr) or [])))
            return '{ u32 t = %s; %s switch (t) { %s default: jump_indirect(t, ra_in); return; } }' % (R(i.rs), ds, cases)
        if op == 'jalr':
            link = '%s = 0x%08x; ' % (R(i.rd), i.addr + 8) if i.rd else ''
            return '{ u32 t = %s; %s %scall_indirect(t); }' % (R(i.rs), ds, link)
        raise ValueError(i)

    def func(self, a, end, name):
        im = self.im; ins = [im.at(p) for p in range(a, end, 4)]
        labels = set(); tables = {}
        for i in ins:
            if (i.is_branch or i.op == 'j') and a <= i.target < end: labels.add(i.target)
            if i.op == 'jr' and i.rs != 31:
                try: t = im.table(i.addr, a)
                except ValueError as e: t = None; self.problems.append(str(e))
                if not t: self.problems.append('jr %08x without a table' % i.addr)
                t = [x for x in t or [] if a <= x < end]
                tables[i.addr] = t; labels |= set(t)
        # a delay slot that is also a jump target is written twice
        for k in range(len(ins) - 1):
            if ins[k].has_delay and ins[k + 1].addr in labels and not last_uncond(ins[k]): labels.add(ins[k + 1].addr + 4)
        nm = self.names.get(a, '')
        out = ['/* %08x-%08x %s */' % (a, end, nm), 'void %s(void) {' % name]
        if tables: out.append('  u32 ra_in = RA;')
        out.append('  TRACE_FN(0x%08x);' % a)
        k = 0; done = False
        while k < len(ins):
            i = ins[k]; done = False
            if i.addr in labels: out.append('L_%08x:;' % i.addr)
            if i.has_delay:
                d = ins[k + 1] if k + 1 < len(ins) else (im.at(i.addr + 4) if im.has(i.addr + 4) else None)
                ds = '' if d is None else 'op_illegal(0x%08x, 0);' % d.addr if d.has_delay else simple(d)
                out.append('  ' + self.ctrl(a, end, i, ds, tables)); k += 2
                done = last_uncond(i)
                if d is not None and d.addr in labels and d.addr < end:
                    if not done: out.append('  goto L_%08x;' % (d.addr + 4))
                    out.append('L_%08x:;' % d.addr)
                    if ds: out.append('  ' + ds)
                    done = False
                continue
            s = simple(i)
            if s: out.append('  ' + s)
            k += 1
        if end in labels: out.append('L_%08x:;' % end); done = False
        if not done:
            if end in self.sset: out.append('  %s(); /* runs on into the next function */' % self.fname(end))
            else: out.append('  fall_off(0x%08x);' % end)
        return '\n'.join(out + ['}'])

    def emit(self, outdir):
        key = self.im.key; pre = 'main' if key == 0 else 'ovl%02d' % key
        head = '/* generated by tools/recomp.py: do not edit */\n#include "rec_funcs.h"\n\n'
        chunk = []; size = 0; n = 0; made = 0
        def flush():
            nonlocal chunk, size, n
            if chunk:
                write(os.path.join(outdir, '%s_%02d.c' % (pre, n)), head + '\n\n'.join(chunk) + '\n')
                n += 1; chunk = []; size = 0
        for k, a in enumerate(self.starts):
            end = self.starts[k + 1] if k + 1 < len(self.starts) else self.im.hi
            r = self.repl.get(a)
            if r == 'hle': continue
            t = self.func(a, end, self.fname(a) + ('_orig' if r == 'hook' else ''))
            chunk.append(t); size += len(t); made += 1
            if size > 350000: flush()
        flush()
        print('%s: %d functions, %d translated, %d native' % (pre, len(self.starts), made, len(self.repl)))
        for p in self.problems: print('   ', p)

    def protos(self):
        o = []
        for a in self.starts:
            nm = self.names.get(a); c = ' /* %s */' % nm if nm else ''
            o.append('void %s(void);%s' % (self.fname(a), c))
            if self.repl.get(a) == 'hook': o.append('void %s_orig(void);' % self.fname(a))
        return o

    def table_c(self, hle):
        o = ['static const rec_entry t%02d[] = {' % self.im.key]
        for a in self.starts: o.append('  {0x%08x, %s, "%s"},' % (a, self.fname(a), self.names.get(a, '')))
        return o + ['};']


WRITTEN = set()
def write(p, t):
    """leave unchanged files alone, so make does not compile them again"""
    WRITTEN.add(os.path.basename(p))
    if os.path.exists(p) and open(p).read() == t: return
    open(p, 'w').write(t)


def main():
    game, sym, port, outdir = sys.argv[1:5]
    os.makedirs(outdir, exist_ok=True)
    names = {}
    for l in open(sym):
        k, a, kind, nm = l.rstrip('\n').split('\t')
        if kind == 'func' and nm: names.setdefault(int(k), {})[int(a, 16)] = nm
    repl = {}
    for p in glob.glob(os.path.join(port, '*.c')):
        t = open(p, encoding='utf-8', errors='replace').read()
        for m in re.finditer(r'^(HLE|HOOK)_FN\(\s*([0-9a-f]{8})\s*,', t, re.M): repl.setdefault(0, {})[int(m[2], 16)] = m[1].lower()
        for m in re.finditer(r'^OVL_(FN|HOOK)\(\s*(\d\d)\s*,\s*([0-9a-f]{8})\s*,', t, re.M):
            repl.setdefault(int(m[2]), {})[int(m[3], 16)] = 'hle' if m[1] == 'FN' else 'hook'
    gens = []
    for im in load_all(game):
        g = Gen(im, gens[0] if gens else None, names.get(im.key, {}), repl.get(im.key, {}))
        for a in g.repl:
            if a not in g.sset: sys.exit('native function %08x (image %d) is not a function start' % (a, im.key))
        gens.append(g)
    hdr = ['/* generated by tools/recomp.py: do not edit */', '#pragma once', '#include "recomp_rt.h"']
    for g in gens: hdr += g.protos()
    write(os.path.join(outdir, 'rec_funcs.h'), '\n'.join(hdr) + '\n')
    tab = ['/* generated by tools/recomp.py: every function, for calls through pointers */', '#include "rec_funcs.h"']
    for g in gens: g.emit(outdir); tab += g.table_c(repl)
    tab.append('const rec_image rec_images[] = {')
    for g in gens:
        im = g.im; tab.append('  {%d, 0x%08x, 0x%08x, 0x%08x, 0x%08x, t%02d, %d},' % (
            im.key, im.base, im.lo, im.hi, im.words[0], im.key, len(g.starts)))
    tab += ['};', 'const int rec_image_count = %d;' % len(gens)]
    write(os.path.join(outdir, 'rec_table.c'), '\n'.join(tab) + '\n')
    for f in os.listdir(outdir):
        if f.endswith('.c') and f not in WRITTEN: os.remove(os.path.join(outdir, f))
main()
