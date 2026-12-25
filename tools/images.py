# The program's code images: the executable and the 13 overlays of A_FILE.BIN,
# with the function starts of each one.
import os, struct, glob, bisect
from mips import *

LOW, HIGH = 0x800B7E20, 0x8012DDE8
MAIN_CODE = (0x80011270, 0x80048B0C)
EXTRA_STARTS = {0: [0x80037470]}    # entered by a jump from the function before it
OVERLAYS = {8: LOW, 10: LOW, 11: LOW, 15: HIGH, 17: LOW, 19: LOW, 21: LOW, 23: LOW, 25: LOW, 27: LOW, 28: LOW,
            30: HIGH, 31: LOW}


class Image:
    """key 0 is the executable, otherwise the member number in A_FILE.BIN"""
    def __init__(self, key, base, data, entry=None):
        self.key = key; self.base = base; self.data = data
        self.ins, self.words = decode_all(base, data)
        self.end = base + len(self.words) * 4
        self.entry = entry
        if key == 0: self.lo, self.hi = MAIN_CODE
        else: self.lo, self.hi = self.text_range()

    def at(self, a): return self.ins[(a - self.base) // 4]
    def word(self, a): return self.words[(a - self.base) // 4]
    def has(self, a): return self.base <= a < self.end

    def text_range(self):
        ras = [i.addr for i in self.ins if i.word == 0x03E00008]
        # data after the code can hold a stray 03e00008; none does in this game
        hi = ras[-1] + 8
        k = (ras[0] - self.base) // 4
        while k > 0 and self.ins[k - 1].op != 'ill': k -= 1
        # rodata before the code: jump tables point into the code, strings and
        # floats decode as nonsense. The first function is the lowest address
        # that a jump table's function can start at: after the last word that
        # is a pointer or text.
        lo = self.ins[k].addr
        ptrs = [self.base + n * 4 for n, w in enumerate(self.words[:(ras[0] - self.base) // 4]) if self.base <= w < self.end and w % 4 == 0]
        if ptrs: lo = max(lo, ptrs[-1] + 4)
        while self.word(lo) == 0: lo += 4
        return lo, hi

    def sweep(self):
        """walk the code: a function ends at the first `jr ra` (or endless jump)
        that no earlier branch or jump table reaches past"""
        out = []; a = self.lo
        while a < self.hi:
            if self.word(a) == 0: a += 4; continue
            out.append(a); far = a; p = a
            while p < self.hi:
                i = self.at(p)
                if (i.is_branch or i.op == 'j') and i.target is not None and a <= i.target < self.hi:
                    if i.is_branch or i.target - p < 0x4000: far = max(far, i.target)
                if i.op == 'jr' and i.rs != 31:
                    t = self.table(p, a)
                    if t: far = max(far, max(t))
                if i.op == 'jr' and p + 4 >= far and (i.rs == 31 or not self.table(p, a)): p += 8; break
                if i.op == 'j' and p + 4 >= far: p += 8; break
                if i.op == 'beq' and i.rs == i.rt and p + 4 >= far: p += 8; break
                p += 4
            a = p
        return out

    def table(self, jr_addr, start):
        """targets of the switch at jr_addr"""
        n = (jr_addr - self.base) // 4; jr = self.ins[n]
        lo = max((start - self.base) // 4, n - 60)
        regs = {}; count = None; table = None
        for i in self.ins[lo:n]:
            op = i.op
            if op == 'lui': regs[i.rt] = ('c', i.imm << 16)
            elif op in ('addiu', 'addi'):
                r = regs.get(i.rs)
                regs[i.rt] = (r[0], (r[1] + i.simm) & 0xFFFFFFFF) if r else None
            elif op == 'ori':
                r = regs.get(i.rs); regs[i.rt] = ('c', r[1] | i.imm) if r and r[0] == 'c' else None
            elif op == 'addu':
                x, y = regs.get(i.rs), regs.get(i.rt)
                regs[i.rd] = ('b', x[1]) if x and not y else ('b', y[1]) if y and not x else None
            elif op == 'lw':
                r = regs.get(i.rs)
                if i.rt == jr.rs: table = (r[1] + i.simm) & 0xFFFFFFFF if r and r[0] == 'b' else None
                regs[i.rt] = None
            elif op == 'sltiu': count = i.imm; regs[i.rt] = None
            elif op in ('sw', 'sh', 'sb', 'nop', 'jal', 'mtc2', 'ctc2') or i.is_branch or i.op == 'j': pass
            elif op in ('sll', 'srl', 'sra', 'and', 'or', 'subu', 'slt', 'sltu', 'xor', 'nor', 'sllv', 'srlv', 'srav', 'mflo', 'mfhi'): regs[i.rd] = None
            else: regs[i.rt] = None
        if table is None or not self.has(table): return None
        out = []; a = table
        while self.has(a) and (count is None or len(out) < count):
            t = self.word(a)
            if not (self.lo <= t < self.hi) or t % 4 or t < start: break
            out.append(t); a += 4
        if count is not None and len(out) != count:
            raise ValueError('switch at %08x: %d of %d targets at %08x' % (jr_addr, len(out), count, table))
        return out or None


def load_all(game):
    imgs = []
    pc, base, body = load_psexe(os.path.join(game, 'SLUS_011.15'))
    imgs.append(Image(0, base, body, pc))
    for k, b in OVERLAYS.items():
        p = glob.glob(os.path.join(game, 'afile', '%02d_*' % k))[0]
        imgs.append(Image(k, b, open(p, 'rb').read()))
    return imgs
