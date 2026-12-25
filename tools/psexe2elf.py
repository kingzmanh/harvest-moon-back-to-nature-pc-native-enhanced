# Wraps a PS-X EXE in a MIPS32 little-endian ELF so disassemblers (REA/Ghidra) can load it.
# usage: psexe2elf.py in.exe out.elf
import sys, struct
d = open(sys.argv[1], 'rb').read()
pc, gp, taddr, tsize = struct.unpack_from('<4I', d, 0x10)
body = d[0x800:0x800 + tsize]
# layout: ehdr(52) phdr(32) | pad to 0x1000 | body | shstrtab | shdrs
shstr = b'\0.text\0.bss\0.shstrtab\0'
off_body = 0x1000
off_shstr = off_body + len(body)
off_sh = (off_shstr + len(shstr) + 3) & ~3
bss_addr = taddr + tsize; bss_size = 0x80200000 - 0x10000 - bss_addr  # rest of RAM below the stack
ehdr = b'\x7fELF\x01\x01\x01' + b'\0' * 9 + struct.pack('<HHIIIIIHHHHHH', 2, 8, 1, pc, 52, off_sh,
       0x1000, 52, 32, 2, 40, 4, 3)
ph = struct.pack('<8I', 1, off_body, taddr, taddr, len(body), len(body), 7, 0x1000)
ph += struct.pack('<8I', 1, 0, bss_addr, bss_addr, 0, bss_size, 6, 0x1000)
sh = b'\0' * 40
sh += struct.pack('<10I', 1, 1, 7, taddr, off_body, len(body), 0, 0, 16, 0)          # .text (code+data)
sh += struct.pack('<10I', 7, 8, 3, bss_addr, off_shstr, bss_size, 0, 0, 16, 0)        # .bss
sh += struct.pack('<10I', 12, 3, 0, 0, off_shstr, len(shstr), 0, 0, 1, 0)             # .shstrtab
out = bytearray(ehdr + ph)
out += b'\0' * (off_body - len(out)) + body + shstr
out += b'\0' * (off_sh - len(out)) + sh
open(sys.argv[2], 'wb').write(out)
print('pc=%08x text=%08x..%08x' % (pc, taddr, taddr + tsize))
