# MIPS R3000 (PlayStation) instruction decoder shared by the recompiler tools.
import struct

REG = ['zero', 'at', 'v0', 'v1', 'a0', 'a1', 'a2', 'a3',
       't0', 't1', 't2', 't3', 't4', 't5', 't6', 't7',
       's0', 's1', 's2', 's3', 's4', 's5', 's6', 's7',
       't8', 't9', 'k0', 'k1', 'gp', 'sp', 'fp', 'ra']

SPECIAL = {0: 'sll', 2: 'srl', 3: 'sra', 4: 'sllv', 6: 'srlv', 7: 'srav', 8: 'jr', 9: 'jalr',
           12: 'syscall', 13: 'break', 16: 'mfhi', 17: 'mthi', 18: 'mflo', 19: 'mtlo',
           24: 'mult', 25: 'multu', 26: 'div', 27: 'divu', 32: 'add', 33: 'addu', 34: 'sub',
           35: 'subu', 36: 'and', 37: 'or', 38: 'xor', 39: 'nor', 42: 'slt', 43: 'sltu'}
REGIMM = {0: 'bltz', 1: 'bgez', 16: 'bltzal', 17: 'bgezal'}
PRIMARY = {2: 'j', 3: 'jal', 4: 'beq', 5: 'bne', 6: 'blez', 7: 'bgtz', 8: 'addi', 9: 'addiu',
           10: 'slti', 11: 'sltiu', 12: 'andi', 13: 'ori', 14: 'xori', 15: 'lui',
           32: 'lb', 33: 'lh', 34: 'lwl', 35: 'lw', 36: 'lbu', 37: 'lhu', 38: 'lwr',
           40: 'sb', 41: 'sh', 42: 'swl', 43: 'sw', 46: 'swr', 50: 'lwc2', 58: 'swc2'}

BRANCHES = {'beq', 'bne', 'blez', 'bgtz', 'bltz', 'bgez', 'bltzal', 'bgezal'}


class Insn:
    __slots__ = ('addr', 'word', 'op', 'rs', 'rt', 'rd', 'sa', 'imm', 'simm', 'target', 'cop')

    def __init__(self, addr, w):
        self.addr = addr; self.word = w
        o = w >> 26
        self.rs = (w >> 21) & 31; self.rt = (w >> 16) & 31; self.rd = (w >> 11) & 31
        self.sa = (w >> 6) & 31; self.imm = w & 0xFFFF
        self.simm = self.imm - 0x10000 if self.imm & 0x8000 else self.imm
        self.target = None; self.cop = None
        if o == 0:
            self.op = SPECIAL.get(w & 63, 'ill')
        elif o == 1:
            self.op = REGIMM.get(self.rt, 'ill')
        elif o in (2, 3):
            self.op = PRIMARY[o]; self.target = (addr & 0xF0000000) | ((w & 0x3FFFFFF) << 2)
        elif o == 16:
            if self.rs == 0: self.op = 'mfc0'
            elif self.rs == 4: self.op = 'mtc0'
            elif self.rs == 16 and (w & 63) == 16: self.op = 'rfe'
            else: self.op = 'ill'
        elif o == 18:
            if self.rs & 16: self.op = 'cop2'; self.cop = w & 0x1FFFFFF
            elif self.rs == 0: self.op = 'mfc2'
            elif self.rs == 2: self.op = 'cfc2'
            elif self.rs == 4: self.op = 'mtc2'
            elif self.rs == 6: self.op = 'ctc2'
            else: self.op = 'ill'
        else:
            self.op = PRIMARY.get(o, 'ill')
        if self.op in BRANCHES:
            self.target = (addr + 4 + (self.simm << 2)) & 0xFFFFFFFF
        if w == 0: self.op = 'nop'

    def __repr__(self):
        return '%08x %-7s rs=%s rt=%s rd=%s imm=%x' % (self.addr, self.op, REG[self.rs], REG[self.rt], REG[self.rd], self.imm)

    @property
    def is_branch(self): return self.op in BRANCHES
    @property
    def has_delay(self): return self.op in BRANCHES or self.op in ('j', 'jal', 'jr', 'jalr')


def load_psexe(path):
    d = open(path, 'rb').read()
    pc, gp, taddr, tsize = struct.unpack_from('<4I', d, 0x10)
    body = d[0x800:0x800 + tsize]
    return pc, taddr, body


def decode_all(base, body):
    n = len(body) // 4
    words = struct.unpack('<%dI' % n, body[:n * 4])
    return [Insn(base + i * 4, w) for i, w in enumerate(words)], words
